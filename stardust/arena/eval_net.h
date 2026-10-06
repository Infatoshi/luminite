/* eval_net.h: CPU forward of PufferLib 5's default policy (src/algo.cu
 * build_arch without a custom encoder): Linear encoder obs -> H, L MinGRU
 * layers (bias-free H -> 3H projection, gate, highway), Linear decoder
 * H -> sum(act_sizes) + 1 with the value as the last output. No biases, no
 * observation scaling.
 *
 * Checkpoint (pufferl.cu puf_save_weights): the trainer's fp32 master
 * weights, a flat little-endian float32 array of params_alloc.total_elems.
 * The params allocator places each tensor at a 16-byte boundary of the
 * precision_t buffer (8 elements in the default bf16 build, 4 in a
 * --float build), and the master copy is that padded buffer cast element
 * by element, truncated to the unpadded element count. Tensor order:
 * encoder (H x obs), decoder ((A+1) x H), decoder logstd (1 x n_heads, only
 * if continuous), then MinGRU layer weights (3H x H) each. Row-major,
 * out x in.
 *
 * Precision modes:
 *   EN_FP32  exactly src/puffercpu.c forward_puffernet (fp32 everything).
 *   EN_BF16  the default bf16 trainer's rollout forward: params rounded to
 *            bf16 (the cast master -> param), obs rounded to bf16, every
 *            GEMM output, MinGRU output and next state stored as bf16, the
 *            gate math in fp32 with algo.cu's sigmoid and lerp.
 */
#ifndef EVAL_NET_H
#define EVAL_NET_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { EN_FP32 = 0, EN_BF16 = 1, EN_MAX_HEADS = 16 };

typedef struct {
    int obs, hidden, layers, n_heads, atn_sum, align, precision;
    int act_sizes[EN_MAX_HEADS];
    float *w;         /* file contents, zero padded to the aligned size */
    float *enc;       /* hidden x obs */
    float *dec;       /* (atn_sum + 1) x hidden */
    float **gru;      /* [layers] 3H x H */
    long file_floats; /* floats in the file */
    long need_floats; /* aligned layout size */
} en_net;

typedef struct {
    float *state;   /* layers x hidden */
    float *x;       /* obs or layer input, max(obs, hidden) */
    float *h;       /* hidden */
    float *comb;    /* 3 hidden */
    float *out;     /* atn_sum + 1: logits then value */
} en_ctx;

static float en_bf16(float f)
{
    uint32_t u;
    memcpy(&u, &f, 4);
    if ((u & 0x7f800000u) == 0x7f800000u) {
        if (u & 0x007fffffu)
            u |= 0x00400000u; /* quiet NaN */
    } else {
        u += 0x7fffu + ((u >> 16) & 1u);
    }
    u &= 0xffff0000u;
    memcpy(&f, &u, 4);
    return f;
}

static long en_align(long n, int a) { return (n + a - 1) / a * a; }

static long en_layout(int obs, int hidden, int layers, int atn_sum, int align)
{
    long n = 0;
    int l;
    n = en_align(n + (long)hidden * obs, align);
    n = en_align(n + (long)(atn_sum + 1) * hidden, align);
    for (l = 0; l < layers; l++)
        n = en_align(n + 3L * hidden * hidden, align);
    return n;
}

/* The trainer saves total_elems (unpadded) floats: the aligned layout
 * minus the padding that no tensor follows. */
static long en_saved_floats(int obs, int hidden, int layers, int atn_sum)
{
    return (long)hidden * obs + (long)(atn_sum + 1) * hidden
        + (long)layers * 3L * hidden * hidden;
}

static long en_file_floats(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fclose(f);
    return n < 0 || n % 4 ? -1 : n / 4;
}

/* Find (hidden, layers) whose saved size is the file size. hidden/layers
 * > 0 pin that value. Returns the number of matches (the first is kept). */
static int en_infer(long file_floats, int obs, int atn_sum, int *hidden, int *layers)
{
    int found = 0;
    int h;
    int l;
    int bh = 0;
    int bl = 0;
    for (l = 1; l <= 16; l++) {
        if (*layers > 0 && l != *layers)
            continue;
        for (h = 1; h <= 8192; h++) {
            long n;
            if (*hidden > 0 && h != *hidden)
                continue;
            n = en_saved_floats(obs, h, l, atn_sum);
            if (n > file_floats)
                break;
            if (n == file_floats) {
                if (!found) {
                    bh = h;
                    bl = l;
                }
                found++;
            }
        }
    }
    if (found) {
        *hidden = bh;
        *layers = bl;
    }
    return found;
}

static int en_load(en_net *net, const char *path, int obs, const int *act_sizes,
                   int n_heads, int hidden, int layers, int align, int precision,
                   char *err, size_t errn)
{
    FILE *f;
    long need;
    long saved;
    long off = 0;
    long i;
    int l;
    memset(net, 0, sizeof(*net));
    net->obs = obs;
    net->n_heads = n_heads;
    for (l = 0; l < n_heads; l++) {
        net->act_sizes[l] = act_sizes[l];
        net->atn_sum += act_sizes[l];
    }
    net->align = align;
    net->precision = precision;
    net->file_floats = en_file_floats(path);
    if (net->file_floats < 0) {
        snprintf(err, errn, "cannot read %s", path);
        return 1;
    }
    if (hidden <= 0 || layers <= 0) {
        int n = en_infer(net->file_floats, obs, net->atn_sum, &hidden, &layers);
        if (n != 1) {
            snprintf(err, errn, "%s: %ld floats match %d (hidden, layers) pairs for "
                     "obs %d, %d logits; pass --hidden and --layers",
                     path, net->file_floats, n, obs, net->atn_sum);
            return 1;
        }
    }
    net->hidden = hidden;
    net->layers = layers;
    need = en_layout(obs, hidden, layers, net->atn_sum, align);
    saved = en_saved_floats(obs, hidden, layers, net->atn_sum);
    net->need_floats = need;
    if (net->file_floats != saved) {
        snprintf(err, errn, "%s has %ld floats, hidden %d layers %d obs %d logits %d "
                 "needs %ld", path, net->file_floats, hidden, layers, obs,
                 net->atn_sum, saved);
        return 1;
    }
    net->w = (float *)calloc((size_t)need + 8, sizeof(float));
    net->gru = (float **)calloc((size_t)layers, sizeof(float *));
    if (!net->w || !net->gru)
        return 1;
    f = fopen(path, "rb");
    if (!f || fread(net->w, 4, (size_t)net->file_floats, f) != (size_t)net->file_floats) {
        if (f)
            fclose(f);
        snprintf(err, errn, "short read %s", path);
        return 1;
    }
    fclose(f);
    if (precision == EN_BF16)
        for (i = 0; i < need; i++)
            net->w[i] = en_bf16(net->w[i]);
    net->enc = net->w + off;
    off = en_align(off + (long)hidden * obs, align);
    net->dec = net->w + off;
    off = en_align(off + (long)(net->atn_sum + 1) * hidden, align);
    for (l = 0; l < layers; l++) {
        net->gru[l] = net->w + off;
        off = en_align(off + 3L * hidden * hidden, align);
    }
    return 0;
}

static int en_ctx_init(const en_net *net, en_ctx *c)
{
    int m = net->obs > net->hidden ? net->obs : net->hidden;
    c->state = (float *)calloc((size_t)net->layers * net->hidden, sizeof(float));
    c->x = (float *)calloc((size_t)m, sizeof(float));
    c->h = (float *)calloc((size_t)net->hidden, sizeof(float));
    c->comb = (float *)calloc((size_t)net->hidden * 3, sizeof(float));
    c->out = (float *)calloc((size_t)net->atn_sum + 1, sizeof(float));
    return c->state && c->x && c->h && c->comb && c->out ? 0 : 1;
}

/* Episode start: the trainer zeroes the carry of a terminated agent before
 * encoding its next (first) observation (zero_term_state). */
static void en_reset(const en_net *net, en_ctx *c)
{
    memset(c->state, 0, sizeof(float) * (size_t)net->layers * (size_t)net->hidden);
}

/* y[o] = sum_i x[i] * W[o, i], puffercpu.c linear() order. */
static void en_mm(const float *x, const float *W, float *y, int in, int out, int bf)
{
    int o;
    int i;
    for (o = 0; o < out; o++) {
        const float *w = W + (size_t)o * (size_t)in;
        float s = 0.0f;
        for (i = 0; i < in; i++)
            s += x[i] * w[i];
        y[o] = bf ? en_bf16(s) : s;
    }
}

static float en_sigmoid_cpu(float x) { return 1.0f / (1.0f + expf(-x)); }

static float en_sigmoid_gpu(float x)
{
    float z = expf(-fabsf(x));
    return x >= 0.0f ? 1.0f / (1.0f + z) : z / (1.0f + z);
}

static float en_lerp_gpu(float a, float b, float w)
{
    float d = b - a;
    return fabsf(w) < 0.5f ? a + w * d : b - d * (1.0f - w);
}

/* One step. Writes logits (atn_sum) and the value (last) to c->out. */
static void en_forward(const en_net *net, en_ctx *c, const float *obs)
{
    int H = net->hidden;
    int bf = net->precision == EN_BF16;
    int l;
    int h;
    float *x = c->x;
    for (h = 0; h < net->obs; h++)
        x[h] = bf ? en_bf16(obs[h]) : obs[h];
    en_mm(x, net->enc, c->h, net->obs, H, bf);
    memcpy(x, c->h, sizeof(float) * (size_t)H);
    for (l = 0; l < net->layers; l++) {
        float *s = c->state + (size_t)l * (size_t)H;
        en_mm(x, net->gru[l], c->comb, H, 3 * H, bf);
        for (h = 0; h < H; h++) {
            float hidden = c->comb[h];
            float gate = c->comb[H + h];
            float hw = c->comb[2 * H + h];
            float st = s[h];
            float z;
            float ht;
            float o;
            float hs;
            if (bf) {
                z = en_sigmoid_gpu(gate);
                ht = hidden >= 0.0f ? hidden + 0.5f : en_sigmoid_gpu(hidden);
                o = en_lerp_gpu(st, ht, z);
                hs = en_sigmoid_gpu(hw);
                c->h[h] = en_bf16(hs * o + (1.0f - hs) * x[h]);
                s[h] = en_bf16(o);
            } else {
                z = en_sigmoid_cpu(gate);
                ht = hidden >= 0.0f ? hidden + 0.5f : en_sigmoid_cpu(hidden);
                o = st + z * (ht - st);
                hs = en_sigmoid_cpu(hw);
                c->h[h] = hs * o + (1.0f - hs) * x[h];
                s[h] = o;
            }
        }
        memcpy(x, c->h, sizeof(float) * (size_t)H);
    }
    en_mm(x, net->dec, c->out, H, net->atn_sum + 1, bf);
}

/* xorshift64* stream for sampling. */
static uint64_t en_rng_next(uint64_t *s)
{
    uint64_t x = *s;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    *s = x;
    return x * 0x2545F4914F6CDD1DULL;
}

static float en_uniform(uint64_t *s)
{
    return (float)(en_rng_next(s) >> 40) * (1.0f / 16777216.0f);
}

/* Per head: argmax (greedy) or the trainer's inverse-CDF sample
 * (sample_logits: softmax in fp32 from the stored logits, fall-through
 * lands on the last action). */
static void en_act(const en_net *net, const float *logits, int greedy, uint64_t *rng,
                   int32_t *act)
{
    int off = 0;
    int k;
    int a;
    for (k = 0; k < net->n_heads; k++) {
        int A = net->act_sizes[k];
        const float *lg = logits + off;
        float mx = lg[0];
        int best = 0;
        for (a = 1; a < A; a++)
            if (lg[a] > mx) {
                mx = lg[a];
                best = a;
            }
        if (greedy) {
            act[k] = best;
        } else {
            float sum = 0.0f;
            float u = en_uniform(rng);
            float cum = 0.0f;
            float lse;
            int pick = A - 1;
            for (a = 0; a < A; a++)
                sum += expf(lg[a] - mx);
            lse = mx + logf(sum);
            for (a = 0; a < A; a++) {
                cum += expf(lg[a] - lse);
                if (u < cum) {
                    pick = a;
                    break;
                }
            }
            act[k] = pick;
        }
        off += A;
    }
}

#endif
