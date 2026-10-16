/* full_gpu: the whole hellstone tick (gen_full.py units) on the GPU, one
 * env per thread, from full_cpu's blob.
 *
 *   full_gpu BLOB RESULTS [envs] [ticks] [seed0]
 *
 * Each env gets its own copy of the sim and a table of the tiles it changes
 * over one shared base world (tg_tiles.h), seed seed0 + i
 * and fp_action.h's scripted actions. Pass 1 runs up to `ticks` ticks and
 * finds where each env stops (a cold site: code the GPU does not run, or a
 * fail-closed site). Pass 2 reruns every env from the blob for exactly its
 * complete ticks and writes the sims and world hashes to RESULTS for
 * `full_cpu cmp`. Prints the stop sites by count.
 *
 * FP_DEVRESET=N: after the upload, run N scripted ticks, then put every env
 * back with the training env's device reset (fg_reset_launch) before the
 * run, so `full_cpu cmp` checks that reset byte for byte. FG_NO_MAIN
 * leaves out main (fg_env.cu includes this file).
 */
#include "tg_full_pre.h"
#include <cuda.h>
#include "terraria/tick_sim.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/client_frame.h"
#include "terraria/collision_tile.h"
#include "terraria/item/item.h"
#include "terraria/tick_profile.h"
#include "fp_action.h"
#include "fp_liq.h"
#include "world_update_priv.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <type_traits>
#include <map>
#include <string>
#include <vector>

__device__ int *tg_cold_site;
/* Per env: its changed tiles over the shared base world (tg_tiles.h). */
__constant__ tg_tiles_c_t tg_tc;
__device__ int *tg_fail_site;
/* Census mode: hits per cold site (open addressing on the site number). */
#define TG_CENSUS_CAP 8192
__device__ unsigned tg_census_key[TG_CENSUS_CAP];
__device__ unsigned long long tg_census_hits[TG_CENSUS_CAP];
__device__ int tg_census_on;
__device__ int tg_dbg[8];

__host__ __device__ void tg_cold(unsigned site)
{
#ifdef __CUDA_ARCH__
    int t = blockIdx.x * blockDim.x + threadIdx.x;
    if (!tg_cold_site[t])
        tg_cold_site[t] = (int)site;
    /* The env goes to the CPU from the start of this tick: end the thread
     * here, so no caller acts on the stub's return value (k_run stores the
     * env's progress before every tick). */
    __threadfence();
    asm volatile("exit;");
    if (tg_census_on) {
        unsigned h = (site * 2654435761u) % TG_CENSUS_CAP;
        for (int probe = 0; probe < TG_CENSUS_CAP; probe++, h = (h + 1) % TG_CENSUS_CAP) {
            unsigned k = atomicCAS(&tg_census_key[h], 0u, site);
            if (k == 0u || k == site) {
                atomicAdd(&tg_census_hits[h], 1ull);
                break;
            }
        }
    }
#else
    (void)site;
    abort(); /* the host never runs the units */
#endif
}

__device__ int tg_dev_fail(const void *sim, int code, unsigned site)
{
    int t = blockIdx.x * blockDim.x + threadIdx.x;
    (void)sim;
    if (!tg_fail_site[t])
        tg_fail_site[t] = (int)site;
    return code;
}

/* The device snprintf (tg_full_post.h): glibc's output for the integer,
 * character and string conversions; anything else ends the env (cold
 * site 5). Returns the length the whole output would have. */
struct tg_pout {
    char *buf;
    size_t n, pos;
};
__device__ static void tg_put(tg_pout *o, char c)
{
    if (o->n && o->pos + 1 < o->n)
        o->buf[o->pos] = c;
    o->pos++;
}
__device__ static void tg_pad(tg_pout *o, char c, int k)
{
    for (; k > 0; k--)
        tg_put(o, c);
}

__device__ int tg_vsnprintf(char *buf, size_t n, const char *fmt, const tg_parg *args, int nargs)
{
    tg_pout o = {buf, n, 0};
    int ai = 0;
    for (const char *f = fmt; *f; f++) {
        if (*f != '%') {
            tg_put(&o, *f);
            continue;
        }
        f++;
        if (*f == '%') {
            tg_put(&o, '%');
            continue;
        }
        int left = 0, plus = 0, space = 0, zero = 0, alt = 0;
        for (;; f++) {
            if (*f == '-') left = 1;
            else if (*f == '+') plus = 1;
            else if (*f == ' ') space = 1;
            else if (*f == '0') zero = 1;
            else if (*f == '#') alt = 1;
            else break;
        }
        int width = 0, prec = -1;
        if (*f == '*') {
            width = ai < nargs ? (int)args[ai++].i : 0;
            if (width < 0) {
                left = 1;
                width = -width;
            }
            f++;
        } else {
            while (*f >= '0' && *f <= '9')
                width = width * 10 + (*f++ - '0');
        }
        if (*f == '.') {
            f++;
            prec = 0;
            if (*f == '*') {
                prec = ai < nargs ? (int)args[ai++].i : 0;
                if (prec < 0)
                    prec = -1;
                f++;
            } else {
                while (*f >= '0' && *f <= '9')
                    prec = prec * 10 + (*f++ - '0');
            }
        }
        int len = 0; /* 1 hh, 2 h, 3 l / ll / z / j / t */
        if (*f == 'h') {
            len = 2;
            f++;
            if (*f == 'h') {
                len = 1;
                f++;
            }
        } else if (*f == 'l' || *f == 'z' || *f == 'j' || *f == 't') {
            len = 3;
            if (*f == 'l' && f[1] == 'l')
                f++;
            f++;
        }
        char c = *f;
        if (!c)
            break;
        tg_parg a = ai < nargs ? args[ai] : tg_parg{0, 0, 0, 0};
        ai++;
        if (c == 'c') {
            tg_pad(&o, ' ', left ? 0 : width - 1);
            tg_put(&o, (char)a.i);
            tg_pad(&o, ' ', left ? width - 1 : 0);
            continue;
        }
        if (c == 's') {
            const char *str = a.s;
            int sl = 0;
            if (!str)
                str = (prec < 0 || prec >= 6) ? "(null)" : "";
            while (str[sl] && (prec < 0 || sl < prec))
                sl++;
            tg_pad(&o, ' ', left ? 0 : width - sl);
            for (int k = 0; k < sl; k++)
                tg_put(&o, str[k]);
            tg_pad(&o, ' ', left ? width - sl : 0);
            continue;
        }
        if (c == 'd' || c == 'i' || c == 'u' || c == 'x' || c == 'X' || c == 'o') {
            int sgn = c == 'd' || c == 'i';
            unsigned long long mag;
            int neg = 0;
            if (sgn) {
                long long v = a.i;
                if (len == 1) v = (signed char)v;
                else if (len == 2) v = (short)v;
                else if (len == 0) v = (int)v;
                neg = v < 0;
                mag = neg ? 0ull - (unsigned long long)v : (unsigned long long)v;
            } else {
                unsigned long long v = a.u;
                if (len == 1) v = (unsigned char)v;
                else if (len == 2) v = (unsigned short)v;
                else if (len == 0) v = (unsigned)v;
                mag = v;
            }
            unsigned base = (c == 'x' || c == 'X') ? 16u : c == 'o' ? 8u : 10u;
            const char *dig = c == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            char tmp[24];
            int nd = 0;
            if (!(prec == 0 && mag == 0)) {
                do {
                    tmp[nd++] = dig[mag % base];
                    mag /= base;
                } while (mag);
            }
            int zeros = prec > nd ? prec - nd : 0;
            if (c == 'o' && alt && zeros == 0 && (nd == 0 || tmp[nd - 1] != '0'))
                zeros = 1;
            const char *pre = "";
            if (sgn)
                pre = neg ? "-" : plus ? "+" : space ? " " : "";
            else if (alt && (c == 'x' || c == 'X') && nd > 0 && !(nd == 1 && tmp[0] == '0'))
                pre = c == 'x' ? "0x" : "0X";
            int pl = 0;
            while (pre[pl])
                pl++;
            int body = pl + zeros + nd;
            if (zero && !left && prec < 0) {
                zeros += width > body ? width - body : 0;
                body = pl + zeros + nd;
            }
            tg_pad(&o, ' ', left ? 0 : width - body);
            for (int k = 0; k < pl; k++)
                tg_put(&o, pre[k]);
            tg_pad(&o, '0', zeros);
            while (nd)
                tg_put(&o, tmp[--nd]);
            tg_pad(&o, ' ', left ? width - body : 0);
            continue;
        }
        tg_cold(5u); /* floating, %p, %n or an unknown conversion */
    }
    if (n)
        buf[o.pos < n ? o.pos : n - 1] = 0;
    return (int)o.pos;
}

__device__ int tg_d_strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

__device__ int tg_d_strncmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) {
        if (*a != *b || !*a)
            return (int)(unsigned char)*a - (int)(unsigned char)*b;
    }
    return 0;
}

__device__ size_t tg_d_strlen(const char *a)
{
    size_t n = 0;
    while (a[n])
        n++;
    return n;
}

__device__ int tg_d_memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
    for (; n; n--, x++, y++)
        if (*x != *y)
            return (int)*x - (int)*y;
    return 0;
}

__device__ long tg_d_strtol(const char *s, char **end, int base)
{
    /* Base 10 (the tick's phase names: "npc[12]"). */
    long v = 0;
    int neg = 0;
    const char *p = s;
    (void)base;
    while (*p == ' ' || *p == '\t')
        p++;
    if (*p == '-' || *p == '+')
        neg = *p++ == '-';
    const char *d = p;
    while (*p >= '0' && *p <= '9')
        v = v * 10 + (*p++ - '0');
    if (end)
        *end = (char *)(p == d ? s : p);
    return neg ? -v : v;
}

__device__ int tg_d_atoi(const char *s)
{
    return (int)tg_d_strtol(s, nullptr, 10);
}

__device__ void *tg_d_memmove(void *d, const void *s, size_t n)
{
    unsigned char *a = (unsigned char *)d;
    const unsigned char *b = (const unsigned char *)s;
    if (a < b)
        for (size_t k = 0; k < n; k++)
            a[k] = b[k];
    else
        for (size_t k = n; k > 0; k--)
            a[k - 1] = b[k - 1];
    return d;
}

__device__ char *tg_d_strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c)
            return (char *)s;
        if (!*s)
            return nullptr;
    }
}

__device__ char *tg_d_strrchr(const char *s, int c)
{
    const char *r = nullptr;
    for (;; s++) {
        if (*s == (char)c)
            r = s;
        if (!*s)
            return (char *)r;
    }
}

__device__ char *tg_d_strncpy(char *d, const char *s, size_t n)
{
    size_t k = 0;
    for (; k < n && s[k]; k++)
        d[k] = s[k];
    for (; k < n; k++)
        d[k] = 0;
    return d;
}

__device__ char *tg_d_strcpy(char *d, const char *s)
{
    size_t k = 0;
    for (; s[k]; k++)
        d[k] = s[k];
    d[k] = 0;
    return d;
}

/* The CUDA device heap (cudaLimitMallocHeapSize). The CPU's malloc does
 * not fail, so a NULL here ends the env (cold site 3) instead of letting
 * the tick take its NULL path. */
__device__ void *tg_d_malloc(size_t sz)
{
    void *p = malloc(sz);
    if (!p && sz)
        tg_cold(3u);
    return p;
}

__device__ void *tg_d_calloc(size_t n, size_t sz)
{
    void *p = tg_d_malloc(n * sz);
    if (p)
        memset(p, 0, n * sz);
    return p;
}

__device__ char *tg_d_strstr(const char *h, const char *n)
{
    if (!*n)
        return (char *)h;
    for (; *h; h++) {
        const char *a = h, *b = n;
        while (*a && *b && *a == *b) {
            a++;
            b++;
        }
        if (!*b)
            return (char *)h;
    }
    return nullptr;
}

__device__ void tg_d_abort(void)
{
    tg_cold(2u);
}

/* Shared liquid (fp_liq.h): the records, and per env whether it still
 * follows the reference and how many steps it has taken. */
__device__ fp_lq_t tg_lq;

#ifdef __CUDA_ARCH__
__device__ static inline const fp_lref_hdr_t *lq_rec(int32_t s)
{
    return (const fp_lref_hdr_t *)(tg_lq.buf + tg_lq.off[s]);
}

/* Env e stops following: its liquid list and buffer become the
 * reference's after the last step it applied (before any, the loaded ones
 * it holds). */
__device__ static void lq_leave(tr_tick_sim_t *sim, uint32_t e)
{
    int32_t s = tg_lq.step[e];
    tg_lq.sync[e] = 0;
    if (s <= 0)
        return;
    const fp_lref_hdr_t *h = lq_rec(s - 1);
    const uint8_t *lp = (const uint8_t *)h + h->bytes - h->nb * sizeof(tr_worldgen_liquid_buffer_t)
                        - h->nl * sizeof(tr_worldgen_liquid_t);
    memcpy(sim->liquid_state.arr, lp, h->nl * sizeof(tr_worldgen_liquid_t));
    memcpy(sim->liquid_state.buf, lp + h->nl * sizeof(tr_worldgen_liquid_t),
           h->nb * sizeof(tr_worldgen_liquid_buffer_t));
}

#endif

/* Liquid.UpdateLiquid for a following env: if its inputs still equal the
 * reference's (no tile changed, the same work fields and genRand), apply
 * the reference's step and return 1; else leave and return 0 (the env runs
 * the step itself from now on). */
__device__ int tg_liq_follow(tr_tick_sim_t *sim, int *rc)
{
#ifndef __CUDA_ARCH__
    (void)sim;
    (void)rc;
    return 0;
#else
    uint32_t e = tg_env();
    if (!tg_lq.sync || !tg_lq.sync[e])
        return 0;
    int32_t s = tg_lq.step[e];
    const fp_lref_hdr_t *h = s < tg_lq.nt ? lq_rec(s) : nullptr;
    int ok = h && (h->flags & 1) && !tg_tc.lq_dirty[e];
    for (int k = 0; ok && k < FP_LREF_NW; k++)
        if (wu_work_i32(sim, k) != h->wi_pre[k] || wu_work_bool(sim, k) != h->wb_pre[k])
            ok = 0;
    if (ok) {
        const uint8_t *x = (const uint8_t *)&sim->gen_rand, *y = (const uint8_t *)&h->gen_pre;
        for (size_t k = 0; k < offsetof(tr_rng_stream_t, calls); k++)
            if (x[k] != y[k]) {
                ok = 0;
                break;
            }
    }
    if (!ok) {
        lq_leave(sim, e);
        return 0;
    }
    const fp_lref_wr_t *wr = (const fp_lref_wr_t *)(h + 1);
    for (uint32_t k = 0; k < h->nw; k++) {
        uint32_t id = wr[k].id;
        uint64_t v = wr[k].val;
        switch (wr[k].layer) {
        case 0: *tg_wr<uint16_t, 0>((uint16_t *)tg_tc.b_tt, id) = (uint16_t)v; break;
        case 1: *tg_wr<uint16_t, 1>((uint16_t *)tg_tc.b_wt, id) = (uint16_t)v; break;
        case 2: memcpy(tg_wr<tr_liquid_t, 2>((tr_liquid_t *)tg_tc.b_liq, id), &v, sizeof(tr_liquid_t)); break;
        case 3: *tg_wr<uint8_t, 3>((uint8_t *)tg_tc.b_vis, id) = (uint8_t)v; break;
        default: memcpy(tg_wr<tr_tile_state_t, 4>((tr_tile_state_t *)tg_tc.b_st, id), &v, sizeof(tr_tile_state_t)); break;
        }
    }
    const uint8_t *q = (const uint8_t *)(wr + h->nw);
    for (uint32_t k = 0; k < h->nd; k++) {
        const fp_lref_run_t *r = (const fp_lref_run_t *)q;
        memcpy((uint8_t *)sim + r->off, q + sizeof(*r), r->len);
        q += sizeof(*r) + ((r->len + 7u) & ~7u);
    }
    for (int k = 0; k < FP_LREF_NW; k++) {
        wu_set_work_i32(sim, k, h->wi_post[k]);
        wu_set_work_bool(sim, k, h->wb_post[k]);
    }
    {
        tr_rng_stream_t g = h->gen_post;
        g.calls = sim->gen_rand.calls;
        g.blocks = sim->gen_rand.blocks;
        sim->gen_rand = g;
    }
    tg_lq.step[e] = s + 1;
    *rc = TR_TICK_OK;
    return 1;
#endif
}

/* Liquid list or buffer access outside a step (or a worldgen attach): a
 * following env takes its own list first. */
__device__ void tg_liq_touch(tr_tick_sim_t *sim)
{
#ifdef __CUDA_ARCH__
    uint32_t e = tg_env();
    if (tg_lq.sync && tg_lq.sync[e])
        lq_leave(sim, e);
#else
    (void)sim;
#endif
}

/* After a pass: every env still following takes its own list, so its sim
 * is the CPU's byte for byte. */
__global__ void k_lq_final(tr_tick_sim_t *const *sims, int n)
{
#ifdef __CUDA_ARCH__
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n && tg_lq.sync && tg_lq.sync[i])
        lq_leave(sims[i], (uint32_t)i);
#endif
}

#ifdef TG_FPROF_ON
#include "gen/fprof.h"
/* Per world: TG_FPROF_N (cycles, calls) pairs, one per timed function. */
__device__ unsigned long long *tg_fp;
__device__ int tg_fp_n; /* worlds: other kernels' threads past it are not counted */
__device__ void tg_fprof_add(int id, unsigned long long dt)
{
    unsigned e = blockIdx.x * blockDim.x + threadIdx.x;
    if (!tg_fp || e >= (unsigned)tg_fp_n)
        return;
    unsigned long long *p = tg_fp + ((size_t)e * TG_FPROF_N + id) * 2;
    p[0] += dt;
    p[1]++;
}
#endif
#ifdef TG_TPROF
/* Per world: TG_TPROF_SLOTS (start, total) cycle pairs; slot TPROF_N is the
 * whole tick, TPROF_N + 1 the action. */
enum { TG_TPROF_SLOTS = TPROF_N + 2 };
__device__ unsigned long long *tg_tp;
__device__ void tg_tprof(int id, int end)
{
    unsigned long long *p = tg_tp + ((size_t)(blockIdx.x * blockDim.x + threadIdx.x) * TG_TPROF_SLOTS + id) * 2;
    unsigned long long now = (unsigned long long)clock64();
    if (!end)
        p[0] = now;
    else
        p[1] += now - p[0];
}
#endif

/* FP_SNAPTEST: world i plays world tg_act_src[i]'s scripted actions from
 * tick tg_tick0 on (an archive restore moved that world's state into i). */
__device__ int tg_tick0;
__device__ const int32_t *tg_act_src;

__global__ void k_run(tr_tick_sim_t *const *sims, int n, int ticks, const int32_t *limit, int32_t *done,
                      int32_t *stop_rc)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
    tr_tick_sim_t *s = sims[i];
    int lim = limit ? limit[i] : ticks;
    if (i == 0 && tg_census_on > 1) {
        tg_dbg[0] = s->player_count;
        tg_dbg[1] = s->world.my_player;
        tg_dbg[2] = s->player_update_full;
        tg_dbg[3] = (int)offsetof(tr_tick_sim_t, player_count);
    }
    int t;
    int rc = 0;
    for (t = 0; t < lim; t++) {
        tr_tick_action_t act;
        done[i] = t;
        stop_rc[i] = 0;
        tr_tick_action_idle(&act);
        FP_SET_ACTION(&act, tg_act_src ? tg_act_src[i] : i, t + tg_tick0);
#ifdef TG_TPROF
        tg_tprof(TPROF_N, 0);
#endif
        rc = tr_client_frame_before_tick(s, 0);
#ifdef TG_TPROF
        tg_tprof(TPROF_N + 1, 0);
#endif
        if (rc == TR_TICK_OK)
            rc = tr_tick_apply_action(s, &act);
#ifdef TG_TPROF
        tg_tprof(TPROF_N + 1, 1);
#endif
        if (rc == TR_TICK_OK) {
            tr_client_frame_after_action(s, act.mouse_left || act.use, act.mouse_right || act.interact);
            rc = tr_tick_run_in_world(s);
        }
#ifdef TG_TPROF
        tg_tprof(TPROF_N, 1);
#endif
        if (rc != TR_TICK_OK || (tg_cold_site[i] && !tg_census_on))
            break;
    }
    done[i] = t;
    stop_rc[i] = rc;
    if (i == 0 && tg_census_on > 1) {
        tg_dbg[4] = s->player_count;
        tg_dbg[5] = s->world.my_player;
        tg_dbg[6] = rc;
        tg_dbg[7] = (int)s->players[0].active;
    }
}

#define CK(x) do { cudaError_t e_ = (x); if (e_ != cudaSuccess) { \
    fprintf(stderr, "%s:%d %s\n", __FILE__, __LINE__, cudaGetErrorString(e_)); exit(1); } } while (0)

/* FP_LEDGER=1: every device allocation and host<->device copy by tag and
 * phase, printed at exit (the memory and transfer footprint). */
static int g_led_on = -1;
static const char *g_phase = "setup";
static std::map<std::string, std::pair<unsigned long long, unsigned long long>> g_led_alloc_m; /* bytes, count */
static std::map<std::string, std::pair<unsigned long long, unsigned long long>> g_led_copy_m;
static int led_on(void)
{
    if (g_led_on < 0)
        g_led_on = getenv("FP_LEDGER") != nullptr;
    return g_led_on;
}
static void led_alloc(const char *tag, size_t bytes)
{
    if (!led_on())
        return;
    auto &e = g_led_alloc_m[tag];
    e.first += bytes;
    e.second++;
}
static cudaError_t led_malloc(void **p, size_t bytes, const char *tag)
{
    led_alloc(tag, bytes);
    return cudaMalloc(p, bytes);
}
static cudaError_t led_memcpy(void *dst, const void *src, size_t bytes, cudaMemcpyKind k, const char *tag)
{
    if (led_on()) {
        std::string key = std::string(g_phase) + (k == cudaMemcpyHostToDevice ? " H->D " : k == cudaMemcpyDeviceToHost ? " D->H " : " D->D ") + tag;
        auto &e = g_led_copy_m[key];
        e.first += bytes;
        e.second++;
    }
    return cudaMemcpy(dst, src, bytes, k);
}
static void led_print(int n)
{
    if (!led_on())
        return;
    unsigned long long tot = 0;
    printf("LEDGER device memory by allocation (%d envs):\n", n);
    for (auto &e : g_led_alloc_m) {
        tot += e.second.first;
        printf("LEDGER alloc %10.1f MB %6llu x  %9.1f KB/env  %s\n", e.second.first / 1048576.0, e.second.second,
               e.second.first / 1024.0 / n, e.first.c_str());
    }
    printf("LEDGER alloc total %.1f MB\n", tot / 1048576.0);
    for (auto &e : g_led_copy_m)
        printf("LEDGER copy %10.1f MB %8llu x  %s\n", e.second.first / 1048576.0, e.second.second, e.first.c_str());
}

struct Blob {
    fp_blob_t b;
    std::vector<uint8_t> sim;
    std::vector<uint8_t> arr[5];
    std::vector<std::pair<int32_t, std::vector<uint8_t>>> pools; /* side pools after setup */
    fp_tree_t tree;                /* the relocatable checkpoint */
    std::vector<uint8_t> ck;       /* the checkpoint struct */
    std::vector<uint8_t> bin;      /* the binary's static data */
    std::vector<uint8_t> arena;    /* the tree arena */
    uint64_t touch_lo = 0;         /* page-aligned host address of touch[0] */
    std::vector<uint8_t> touch;    /* arena pages the tick touches (empty: all) */
    std::vector<uint8_t> sim_changed; /* per 2 MB sim granule: 1 if its bytes change (empty: no sharing) */
    std::vector<int64_t> priv;     /* shared tree: [lo, hi) arena offsets of the blocks each env owns (empty: no sharing) */
    std::vector<uint8_t> lref;     /* shared liquid reference records (fp_liq.h; empty: none) */
    int32_t lref_nt = 0;
};

/* Fidelity: liquids frozen (sim->arena_liquid_off, the oracle's arena.liquid
 * = 0: WorldGen.UpdateWorld skips Liquid.UpdateLiquid). Set on the save's sim
 * before upload, so every world, template and archive restore carries it;
 * full_cpu's FC_LIQUID=0 is the same switch for export and cmp. */
static void blob_liquid_off(Blob &bl)
{
    ((tr_tick_sim_t *)bl.sim.data())->arena_liquid_off = 1;
}

static void load_blob(const char *path, Blob &bl)
{
    FILE *f = fopen(path, "rb");
    if (!f || fread(&bl.b, sizeof(bl.b), 1, f) != 1 || bl.b.magic != FP_MAGIC) {
        fprintf(stderr, "bad blob %s\n", path);
        exit(1);
    }
    if (bl.b.sim_bytes != sizeof(tr_tick_sim_t)) {
        fprintf(stderr, "sim size: blob %u, units %zu\n", bl.b.sim_bytes, sizeof(tr_tick_sim_t));
        exit(1);
    }
    bl.sim.resize(bl.b.sim_bytes);
    if (fread(bl.sim.data(), 1, bl.sim.size(), f) != bl.sim.size())
        exit(1);
    size_t n = (size_t)bl.b.width * (size_t)bl.b.height;
    for (int k = 0; k < 5; k++) {
        bl.arr[k].resize(n * bl.b.tile_bytes[k]);
        if (fread(bl.arr[k].data(), 1, bl.arr[k].size(), f) != bl.arr[k].size())
            exit(1);
    }
    int32_t np = 0;
    if (fread(&np, sizeof(np), 1, f) != 1)
        exit(1);
    for (int q = 0; q < np; q++) {
        int32_t id;
        uint64_t sz;
        if (fread(&id, sizeof(id), 1, f) != 1 || fread(&sz, sizeof(sz), 1, f) != 1)
            exit(1);
        bl.pools.emplace_back(id, std::vector<uint8_t>(sz));
        if (fread(bl.pools.back().second.data(), 1, sz, f) != sz)
            exit(1);
    }
    if (fread(&bl.tree, sizeof(bl.tree), 1, f) != 1) {
        fprintf(stderr, "blob has no checkpoint tree (old full_cpu export)\n");
        exit(1);
    }
    if (bl.tree.ck_bytes != sizeof(tr_tick_checkpoint_t)) {
        fprintf(stderr, "checkpoint size: blob %llu, units %zu\n", (unsigned long long)bl.tree.ck_bytes,
                sizeof(tr_tick_checkpoint_t));
        exit(1);
    }
    bl.ck.resize(bl.tree.ck_bytes);
    bl.bin.resize(bl.tree.bin_hi - bl.tree.bin_lo);
    bl.arena.resize(bl.tree.arena_used);
    if (fread(bl.ck.data(), 1, bl.ck.size(), f) != bl.ck.size()
        || fread(bl.bin.data(), 1, bl.bin.size(), f) != bl.bin.size()
        || fread(bl.arena.data(), 1, bl.arena.size(), f) != bl.arena.size())
        exit(1);
    {
        /* tr_tick_ck_bin_field's memo holds host string addresses. */
        tr_tick_checkpoint_t *ck = (tr_tick_checkpoint_t *)bl.ck.data();
        memset(ck->bin_memo, 0, sizeof(ck->bin_memo));
        ck->bin_memo_n = 0;
    }
    /* Optional sections: the arena touch set ("TOCH"), the shared tree's
     * private blocks ("PBLK"), the sim granules that change ("SIMG"), the
     * shared liquid reference ("LREF"). */
    uint32_t magic = 0;
    while (fread(&magic, sizeof(magic), 1, f) == 1) {
        uint64_t np = 0;
        if (magic == 0x48434f54u) {
            if (fread(&bl.touch_lo, 8, 1, f) != 1 || fread(&np, 8, 1, f) != 1)
                exit(1);
            bl.touch.resize(np);
            if (fread(bl.touch.data(), 1, np, f) != np)
                exit(1);
        } else if (magic == 0x4b4c4250u) {
            if (fread(&np, 8, 1, f) != 1)
                exit(1);
            bl.priv.resize(2 * np);
            if (fread(bl.priv.data(), sizeof(int64_t), 2 * np, f) != 2 * np)
                exit(1);
        } else if (magic == 0x474d4953u) {
            if (fread(&np, 8, 1, f) != 1)
                exit(1);
            bl.sim_changed.resize(np);
            if (fread(bl.sim_changed.data(), 1, np, f) != np)
                exit(1);
        } else if (magic == 0x4645524cu) {
            if (fread(&bl.lref_nt, 4, 1, f) != 1 || fread(&np, 8, 1, f) != 1)
                exit(1);
            bl.lref.resize(np);
            if (fread(bl.lref.data(), 1, np, f) != np)
                exit(1);
        } else {
            fprintf(stderr, "blob: unknown section %08x\n", magic);
            exit(1);
        }
    }
    fclose(f);
}

/* Where an env's host pointers go on the device. */
struct Reloc {
    uint64_t arena_lo, arena_hi, bin_lo, bin_hi, ck_lo, ck_hi, sim;
    uint64_t world[5];
    uint64_t d_arena, d_bin, d_ck, d_sim;
    uint64_t d_world[5];
    /* Shared tree: the env's own blocks, sorted [lo, hi) arena offsets
     * and their offsets in the env's private buffer at d_priv; any other
     * arena address is in the shared copy at d_arena. Host or device
     * arrays, for the caller. */
    const int64_t *pb;   /* lo0, hi0, lo1, hi1, ... */
    const int64_t *pdst;
    int32_t npb;
    uint64_t d_priv;
};

struct Dev {
    tr_tick_sim_t **sims = nullptr;      /* device table of the envs' sims */
    std::vector<tr_tick_sim_t *> simp;   /* the same, on the host */
    std::vector<std::pair<size_t, size_t>> sim_shared; /* shared [lo, hi) sim offsets */
    tr_tick_checkpoint_t *cks = nullptr;
    void *base[5] = {};            /* the shared base world's tile arrays */
    std::vector<tg_tiles_t> tiles; /* per env tile tables (host copy of the device structs) */
    tg_tiles_t *d_tiles = nullptr;
    uint32_t tile_cap = 0, liq_cap = 0;
    std::vector<uint8_t *> arenas; /* per env tree arena */
    std::vector<Reloc> relocs;     /* per env: host ranges to device copies */
    uint8_t *bin = nullptr;        /* the binary's static data, shared */
    uint8_t *shared = nullptr;     /* shared tree: the one relocated arena copy */
    std::vector<uint8_t> shared_pristine;
    uint8_t *lq_dirty = nullptr;   /* per env: a tile changed (tg_tiles.h) */
    fp_lq_t lq = {};               /* shared liquid (fp_liq.h); lq.sync null: off */
    std::vector<void *> pool_dev;  /* per env, per blob pool: its device copy (env-major) */
};

/* Shared tree: each private block's offset in an env's private buffer,
 * the buffer size, and device copies of the block list. */
static std::vector<int64_t> g_pdst;
static uint64_t g_priv_bytes;
static int64_t *g_pb_dev, *g_pdst_dev;
/* Each world's private buffer size: the largest block layout of every
 * start (the save and fg_starts_setup's other saves). */
static uint64_t g_priv_stride;

/* A blob's private blocks packed (offsets mod 16 kept): each block's
 * offset in the buffer, and the buffer size. */
static uint64_t priv_layout(const Blob &bl, std::vector<int64_t> &pdst)
{
    size_t nb = bl.priv.size() / 2;
    uint64_t at = 0;
    pdst.clear();
    for (size_t k = 0; k < nb; k++) {
        at = (at + 15) & ~(uint64_t)15;
        at += (uint64_t)(bl.priv[2 * k] & 15);
        pdst.push_back((int64_t)at);
        at += (uint64_t)(bl.priv[2 * k + 1] - bl.priv[2 * k]);
    }
    return (at + 15) & ~(uint64_t)15;
}

/* The inverse: a device copy's address back to the host address it
 * stands for (a dumped pool compares with the CPU's). */
static inline uint64_t unreloc_word(const Reloc &r, uint64_t v, uint64_t arena_bytes, uint64_t bin_bytes,
                                    const std::vector<int64_t> &pdst, uint64_t priv_bytes)
{
    if (v >= r.d_ck && v < r.d_ck + (r.ck_hi - r.ck_lo))
        return v - r.d_ck + r.ck_lo;
    if (v >= r.d_arena && v < r.d_arena + arena_bytes)
        return v - r.d_arena + r.arena_lo;
    if (r.npb && v >= r.d_priv && v < r.d_priv + priv_bytes) {
        int64_t o = (int64_t)(v - r.d_priv);
        int32_t k = (int32_t)(std::upper_bound(pdst.begin(), pdst.end(), o) - pdst.begin()) - 1;
        return r.arena_lo + (uint64_t)(r.pb[2 * k] + (o - g_pdst[k]));
    }
    if (v >= r.d_bin && v < r.d_bin + bin_bytes)
        return v - r.d_bin + r.bin_lo;
    for (int k = 0; k < 5; k++)
        if (v == r.d_world[k])
            return r.world[k];
    if (v == r.d_sim)
        return r.sim;
    return v;
}

__host__ __device__ static inline uint64_t reloc_word(const Reloc &r, uint64_t v)
{
    if (v >= r.ck_lo && v < r.ck_hi)
        return v - r.ck_lo + r.d_ck;
    if (v >= r.arena_lo && v < r.arena_hi) {
        int64_t off = (int64_t)(v - r.arena_lo);
        int32_t a = 0, b = r.npb;
        while (a < b) { /* the first block with hi > off */
            int32_t m = (a + b) / 2;
            if (r.pb[2 * m + 1] <= off)
                a = m + 1;
            else
                b = m;
        }
        if (a < r.npb && r.pb[2 * a] <= off)
            return r.d_priv + (uint64_t)(r.pdst[a] + (off - r.pb[2 * a]));
        return v - r.arena_lo + r.d_arena;
    }
    if (v >= r.bin_lo && v < r.bin_hi)
        return v - r.bin_lo + r.d_bin;
    for (int k = 0; k < 5; k++)
        if (v == r.world[k])
            return r.d_world[k];
    if (v == r.sim)
        return r.d_sim;
    return v;
}

/* Rebase every 8-byte word of a relocated block (the tree arena, the
 * checkpoint struct) that points into a host range. */
__global__ void k_reloc(uint64_t *w, size_t n, Reloc r)
{
    for (size_t k = (size_t)blockIdx.x * blockDim.x + threadIdx.x; k < n; k += (size_t)gridDim.x * blockDim.x)
        w[k] = reloc_word(r, w[k]);
}

#define CU(x) do { CUresult e_ = (x); if (e_ != CUDA_SUCCESS) { const char *m_ = ""; \
    cuGetErrorString(e_, &m_); fprintf(stderr, "%s:%d %s\n", __FILE__, __LINE__, m_); exit(1); } } while (0)

/* The env's tree arena with only its touched 2 MB granules backed (CUDA
 * virtual memory): the arena's offsets are kept, so pointers rebase as one
 * range; a granule outside the touch set is unmapped and faults. The host
 * arena's 2 MB alignment is kept so host granules are device granules. */
static size_t g_gran;
static std::vector<std::pair<size_t, size_t>> g_spans; /* mapped [lo, hi) arena offsets */

static uint8_t *vmm_arena(const Blob &bl, Dev &d, int i)
{
    (void)d;
    if (!g_gran) {
        CUmemAllocationProp prop = {};
        prop.type = CU_MEM_ALLOCATION_TYPE_PINNED;
        prop.location.type = CU_MEM_LOCATION_TYPE_DEVICE;
        prop.location.id = 0;
        CU(cuMemGetAllocationGranularity(&g_gran, &prop, CU_MEM_ALLOC_GRANULARITY_MINIMUM));
    }
    uint64_t lo = bl.tree.arena_lo, used = bl.tree.arena_used;
    uint64_t glo = lo / g_gran * g_gran;                       /* host granule start */
    uint64_t span = ((lo + used + g_gran - 1) / g_gran * g_gran) - glo;
    std::vector<uint8_t> need(span / g_gran, 0);
    for (size_t pg = 0; pg < bl.touch.size(); pg++)
        if (bl.touch[pg]) {
            uint64_t a = bl.touch_lo + pg * 4096;
            need[(a - glo) / g_gran] = 1;
            need[(a + 4095 - glo) / g_gran] = 1;
        }
    CUdeviceptr va;
    CU(cuMemAddressReserve(&va, span, g_gran, 0, 0));
    CUmemAllocationProp prop = {};
    prop.type = CU_MEM_ALLOCATION_TYPE_PINNED;
    prop.location.type = CU_MEM_LOCATION_TYPE_DEVICE;
    prop.location.id = 0;
    CUmemAccessDesc acc = {};
    acc.location = prop.location;
    acc.flags = CU_MEM_ACCESS_FLAGS_PROT_READWRITE;
    size_t mapped = 0;
    bool first = g_spans.empty();
    for (size_t g = 0; g < need.size(); g++) {
        if (!need[g])
            continue;
        CUmemGenericAllocationHandle h;
        CU(cuMemCreate(&h, g_gran, &prop, 0));
        led_alloc("tree arena VMM granules (touched)", g_gran);
        CU(cuMemMap(va + g * g_gran, g_gran, 0, h, 0));
        CU(cuMemSetAccess(va + g * g_gran, g_gran, &acc, 1));
        CU(cuMemRelease(h));
        mapped++;
        if (first) {
            /* arena offsets this granule covers (for copy and relocation) */
            int64_t a = (int64_t)(glo + g * g_gran) - (int64_t)lo;
            int64_t b = a + (int64_t)g_gran;
            if (a < 0)
                a = 0;
            if (b > (int64_t)used)
                b = (int64_t)used;
            if (b > a)
                g_spans.push_back({(size_t)a, (size_t)b});
        }
    }
    if (i == 0)
        printf("arena: %zu of %zu %zu MB granules backed per env (%zu MB instead of %zu MB)\n", mapped,
               need.size(), g_gran >> 20, mapped * g_gran >> 20, (size_t)(used >> 20));
    return (uint8_t *)(va + (lo - glo));
}

/* The envs' sims. With the blob's SIMG section each sim is a 2 MB aligned
 * virtual range: the granules whose bytes change are the env's own, every
 * other granule maps one physical copy shared by all envs (the tick only
 * writes the values already there; main checks it after every run).
 * Granules holding what upload() or k_seed set per env are kept private. */
static void alloc_sims(const Blob &bl, Dev &d, int n)
{
    size_t bytes = sizeof(tr_tick_sim_t);
    d.simp.resize((size_t)n);
    if (bl.sim_changed.empty()) {
        tr_tick_sim_t *all;
        CK(led_malloc((void **)&all, bytes * (size_t)n, "all"));
        for (int i = 0; i < n; i++)
            d.simp[i] = all + i;
    } else {
        size_t G = (size_t)2 << 20, ng = (bytes + G - 1) / G;
        std::vector<uint8_t> own(bl.sim_changed);
        if (own.size() != ng) {
            fprintf(stderr, "blob: %zu sim granules, units need %zu\n", own.size(), ng);
            exit(1);
        }
        auto keep = [&](size_t off, size_t len) {
            for (size_t g = off / G; g <= (off + len - 1) / G; g++)
                own[g] = 1;
        };
        keep(offsetof(tr_tick_sim_t, ck), sizeof(((tr_tick_sim_t *)0)->ck));
        keep(offsetof(tr_tick_sim_t, world_bind_fp), sizeof(((tr_tick_sim_t *)0)->world_bind_fp));
        keep(offsetof(tr_tick_sim_t, pool_ptr), sizeof(((tr_tick_sim_t *)0)->pool_ptr));
        keep(offsetof(tr_tick_sim_t, main_rand), sizeof(((tr_tick_sim_t *)0)->main_rand));
        keep(offsetof(tr_tick_sim_t, scene_scan_cache), sizeof(((tr_tick_sim_t *)0)->scene_scan_cache));
        /* Only pieces wholly past players[0] (the empty player slots and
         * the draw logs, tick_sim.h) are shared: what the scripted export
         * run left unchanged elsewhere, a policy may still write, and one
         * write to a shared piece voids the whole run. FP_SIM_SHARE_DATA=1
         * shares every piece the export run left unchanged (parity runs
         * with the export's own actions). */
        if (!getenv("FP_SIM_SHARE_DATA"))
            keep(0, offsetof(tr_tick_sim_t, players) + sizeof(((tr_tick_sim_t *)0)->players[0]));
        CUmemAllocationProp prop = {};
        prop.type = CU_MEM_ALLOCATION_TYPE_PINNED;
        prop.location.type = CU_MEM_LOCATION_TYPE_DEVICE;
        prop.location.id = 0;
        CUmemAccessDesc acc = {};
        acc.location = prop.location;
        acc.flags = CU_MEM_ACCESS_FLAGS_PROT_READWRITE;
        std::vector<CUmemGenericAllocationHandle> shared(ng);
        size_t nshared = 0;
        for (size_t g = 0; g < ng; g++)
            if (!own[g]) {
                CU(cuMemCreate(&shared[g], G, &prop, 0));
                led_alloc("sim VMM granules shared by all envs", G);
                nshared++;
                size_t lo = g * G, hi = std::min(bytes, lo + G);
                d.sim_shared.push_back({lo, hi});
            }
        for (int i = 0; i < n; i++) {
            CUdeviceptr va;
            CU(cuMemAddressReserve(&va, ng * G, G, 0, 0));
            for (size_t g = 0; g < ng; g++) {
                CUmemGenericAllocationHandle h = shared[g];
                if (own[g]) {
                    CU(cuMemCreate(&h, G, &prop, 0));
                    led_alloc("sim VMM granules per env", G);
                }
                CU(cuMemMap(va + g * G, G, 0, h, 0));
                CU(cuMemSetAccess(va + g * G, G, &acc, 1));
                if (own[g])
                    CU(cuMemRelease(h));
            }
            d.simp[i] = (tr_tick_sim_t *)va;
        }
        printf("sim: %zu of %zu 2 MB granules shared (%zu MB per env instead of %zu MB)\n", nshared, ng,
               (ng - nshared) * 2, ng * 2);
    }
    CK(led_malloc((void **)&d.sims, sizeof(tr_tick_sim_t *) * (size_t)n, "d.sims"));
    CK(led_memcpy(d.sims, d.simp.data(), sizeof(tr_tick_sim_t *) * (size_t)n, cudaMemcpyHostToDevice, "d.sims"));
}

/* Fresh device state for n envs: the blob's sim seeded per env, each env's
 * own checkpoint holding only the world (every other checkpoint member is
 * cold on the GPU) and its own tile arrays. lazy: env 0 in full (it writes
 * the shared sim granules and the shared tree), the others only their
 * buffers and Relocs; the caller fills them with the device reset
 * (fg_create: about 23 MB of host copies per world saved). */
static void upload(const Blob &bl, int n, int seed0, Dev &d, int lazy = 0)
{
    size_t tiles = (size_t)bl.b.width * (size_t)bl.b.height;
    std::vector<uint8_t> host(sizeof(tr_tick_sim_t));
    tr_tick_checkpoint_t *hck = (tr_tick_checkpoint_t *)calloc(1, sizeof(tr_tick_checkpoint_t));
    if (!d.sims) {
        alloc_sims(bl, d, n);
        CK(led_malloc((void **)&d.cks, sizeof(tr_tick_checkpoint_t) * (size_t)n, "d.cks"));
        d.arenas.resize((size_t)n);
        d.relocs.resize((size_t)n);
        /* The base world once; each env a table of its changed tiles
         * (FP_TILE_CAP slots, a power of two, at most half used). */
        for (int k = 0; k < 5; k++) {
            CK(led_malloc((void **)&d.base[k], bl.arr[k].size(), "d.base[k]"));
            CK(led_memcpy(d.base[k], bl.arr[k].data(), bl.arr[k].size(), cudaMemcpyHostToDevice, "d.base[k]"));
        }
        /* Records: tiles with a changed field other than liquid; liquid
         * slots: tiles whose only change is liquid (tg_tiles.h). */
        d.tile_cap = getenv("FP_TILE_CAP") ? (uint32_t)atoi(getenv("FP_TILE_CAP")) : (1u << 14);
        d.liq_cap = getenv("FP_LIQ_CAP") ? (uint32_t)atoi(getenv("FP_LIQ_CAP")) : (1u << 15);
        d.tiles.resize((size_t)n);
        /* All envs' slots in one array and all run bits in another, env e
         * at e * cap and e * chunk_n bytes (tg_tiles.h tg_tc). */
        tg_tiles_c_t tc;
        memset(&tc, 0, sizeof(tc));
        tc.b_tt = (const uint16_t *)d.base[0];
        tc.b_wt = (const uint16_t *)d.base[1];
        tc.b_liq = (const tr_liquid_t *)d.base[2];
        tc.b_vis = (const uint8_t *)d.base[3];
        tc.b_st = (const tr_tile_state_t *)d.base[4];
        tc.cap = d.tile_cap;
        tc.chunk_n = (uint32_t)((tiles / 64 + 1 + 15) / 16 * 4); /* 2 bits per run */
        CK(led_malloc((void **)&tc.slots, sizeof(tg_tile_slot_t) * tc.cap * (size_t)n, "tc.slots"));
        CK(led_malloc((void **)&tc.chunk, (size_t)tc.chunk_n * (size_t)n, "tc.chunk"));
        tc.lcap = d.liq_cap;
        CK(led_malloc((void **)&tc.lslots, sizeof(tg_liq_slot_t) * tc.lcap * (size_t)n, "tc.lslots"));
        for (int i = 0; i < n; i++) {
            tg_tiles_t &T = d.tiles[i];
            memset(&T, 0, sizeof(T));
            T.cap = d.tile_cap;
            T.slots = tc.slots + (size_t)i * tc.cap;
            T.chunk = tc.chunk + (size_t)i * tc.chunk_n;
            T.lcap = d.liq_cap;
            T.lslots = tc.lslots + (size_t)i * tc.lcap;
        }
        CK(led_malloc((void **)&d.d_tiles, sizeof(tg_tiles_t) * (size_t)n, "d.d_tiles"));
        tc.tables = d.d_tiles;
        CK(led_malloc((void **)&tc.lq_dirty, (size_t)n, "tc.lq_dirty"));
        d.lq_dirty = tc.lq_dirty;
        CK(cudaMemcpyToSymbol(tg_tc, &tc, sizeof(tc)));
        printf("tiles: base world %zu MB once, %zu KB per env (%u record slots, %u liquid slots)\n",
               (bl.arr[0].size() + bl.arr[1].size() + bl.arr[2].size() + bl.arr[3].size() + bl.arr[4].size()) >> 20,
               ((size_t)d.tile_cap * sizeof(tg_tile_slot_t) + (size_t)d.liq_cap * sizeof(tg_liq_slot_t) + tiles / 256) >> 10,
               d.tile_cap, d.liq_cap);
        if (!bl.priv.empty()) {
            /* Shared tree: one arena copy, each env only its own blocks,
             * packed with their offsets mod 16 kept. */
            size_t nb = bl.priv.size() / 2;
            g_priv_bytes = priv_layout(bl, g_pdst);
            g_priv_stride = std::max(g_priv_stride, g_priv_bytes);
            CK(led_malloc((void **)&g_pb_dev, sizeof(int64_t) * bl.priv.size(), "g_pb_dev"));
            CK(led_memcpy(g_pb_dev, bl.priv.data(), sizeof(int64_t) * bl.priv.size(), cudaMemcpyHostToDevice, "g_pb_dev"));
            CK(led_malloc((void **)&g_pdst_dev, sizeof(int64_t) * nb, "g_pdst_dev"));
            CK(led_memcpy(g_pdst_dev, g_pdst.data(), sizeof(int64_t) * nb, cudaMemcpyHostToDevice, "g_pdst_dev"));
            CK(led_malloc((void **)&d.shared, bl.arena.size(), "d.shared"));
            {
                /* One allocation for every env's blocks: cudaMalloc rounds
                 * each large allocation to 2 MB. */
                uint8_t *all;
                CK(led_malloc((void **)&all, g_priv_stride * (size_t)n, "all"));
                for (int i = 0; i < n; i++)
                    d.arenas[i] = all + g_priv_stride * (size_t)i;
            }
            printf("tree: shared %zu MB once, %zu private blocks per env (%llu KB)\n", bl.arena.size() >> 20, nb,
                   (unsigned long long)(g_priv_bytes >> 10));
        } else {
            for (int i = 0; i < n; i++) {
                if (bl.touch.empty())
                    CK(led_malloc((void **)&d.arenas[i], bl.arena.size(), "d.arenas[i]"));
                else
                    d.arenas[i] = vmm_arena(bl, d, i);
            }
        }
        CK(led_malloc((void **)&d.bin, bl.bin.size(), "d.bin"));
        CK(led_memcpy(d.bin, bl.bin.data(), bl.bin.size(), cudaMemcpyHostToDevice, "d.bin"));
    }
    for (int i = 0; i < n; i++) {
        tr_tick_sim_t *s = (tr_tick_sim_t *)host.data();
        memcpy(host.data(), bl.sim.data(), host.size());
        /* The scene scan cache (biomes.c) is a CPU speed cache kept in the
         * checkpoint's chunk generations; the uncached scan gives the same
         * metrics. */
        s->scene_scan_cache = 0;
        /* The side pools that exist after setup, in device memory (pools
         * made later come from the device heap, tr_tick_sim_pool). */
        for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++)
            s->pool_ptr[k] = nullptr;
        /* The env's checkpoint: the CPU's struct and tree arena, every pointer
         * into them, the static data or the world rebased to this env's
         * device copies. */
        Reloc r;
        r.arena_lo = bl.tree.arena_lo;
        r.arena_hi = bl.tree.arena_lo + bl.tree.arena_used;
        r.bin_lo = bl.tree.bin_lo;
        r.bin_hi = bl.tree.bin_hi;
        r.ck_lo = bl.tree.ck_addr;
        r.ck_hi = bl.tree.ck_addr + bl.tree.ck_bytes;
        r.sim = bl.tree.sim_addr;
        for (int k = 0; k < 5; k++) {
            r.world[k] = bl.tree.world[k];
            r.d_world[k] = (uint64_t)d.base[k];
        }
        r.d_arena = (uint64_t)d.arenas[i];
        r.d_bin = (uint64_t)d.bin;
        r.d_ck = (uint64_t)&d.cks[i];
        r.d_sim = (uint64_t)d.simp[i];
        r.pb = r.pdst = nullptr;
        r.npb = 0;
        r.d_priv = 0;
        if (d.shared) {
            r.d_arena = (uint64_t)d.shared;
            r.d_priv = (uint64_t)d.arenas[i];
            if (i == 0) {
                /* The shared copy: its pointers lead only to shared pages
                 * (full_cpu's closure), so env 0's mapping rebases it. */
                CK(led_memcpy(d.shared, bl.arena.data(), bl.arena.size(), cudaMemcpyHostToDevice, "d.shared"));
                k_reloc<<<1024, 256>>>((uint64_t *)d.shared, bl.arena.size() / 8, r);
                CK(cudaDeviceSynchronize());
                if (d.shared_pristine.empty()) {
                    d.shared_pristine.resize(bl.arena.size());
                    CK(led_memcpy(d.shared_pristine.data(), d.shared, bl.arena.size(), cudaMemcpyDeviceToHost, "d.shared"));
                }
            }
        }
        Reloc rd = r;
        if (d.shared) {
            r.npb = rd.npb = (int32_t)(bl.priv.size() / 2);
            r.pb = bl.priv.data();
            r.pdst = g_pdst.data();
            rd.pb = g_pb_dev;
            rd.pdst = g_pdst_dev;
        }
        d.relocs[i] = r;
        if (lazy && i > 0) {
            /* Buffers only: the side pools' device copies. */
            if (d.pool_dev.size() < (size_t)n * bl.pools.size())
                d.pool_dev.resize((size_t)n * bl.pools.size());
            for (size_t q = 0; q < bl.pools.size(); q++) {
                void *dp;
                CK(led_malloc((void **)&dp, bl.pools[q].second.size(), "dp"));
                d.pool_dev[(size_t)i * bl.pools.size() + q] = dp;
            }
            continue;
        }
        CK(led_memcpy(&d.cks[i], bl.ck.data(), bl.ck.size(), cudaMemcpyHostToDevice, "&d.cks[i]"));
        if (d.shared) {
            /* The env's own blocks: copied and rebased with the block map. */
            std::vector<uint8_t> pp(g_priv_stride, 0);
            for (size_t q = 0; q < g_pdst.size(); q++)
                memcpy(pp.data() + g_pdst[q], bl.arena.data() + bl.priv[2 * q],
                       (size_t)(bl.priv[2 * q + 1] - bl.priv[2 * q]));
            CK(led_memcpy(d.arenas[i], pp.data(), pp.size(), cudaMemcpyHostToDevice, "d.arenas[i]"));
            k_reloc<<<256, 256>>>((uint64_t *)d.arenas[i], pp.size() / 8, rd);
        } else if (bl.touch.empty()) {
            CK(led_memcpy(d.arenas[i], bl.arena.data(), bl.arena.size(), cudaMemcpyHostToDevice, "d.arenas[i]"));
            k_reloc<<<1024, 256>>>((uint64_t *)d.arenas[i], bl.arena.size() / 8, r);
        } else {
            for (auto &sp : g_spans) {
                size_t a = sp.first & ~(size_t)7, b = sp.second & ~(size_t)7;
                CK(led_memcpy(d.arenas[i] + a, bl.arena.data() + a, b - a, cudaMemcpyHostToDevice, "d.arenas[i] + a"));
                k_reloc<<<256, 256>>>((uint64_t *)(d.arenas[i] + a), (b - a) / 8, r);
            }
        }
        k_reloc<<<64, 256>>>((uint64_t *)&d.cks[i], bl.ck.size() / 8, rd);
        CK(cudaGetLastError());
        /* Side pools may hold tree pointers too (rebased the same way). */
        if (d.pool_dev.size() < (size_t)n * bl.pools.size())
            d.pool_dev.resize((size_t)n * bl.pools.size());
        for (size_t q = 0; q < bl.pools.size(); q++) {
            auto &pl = bl.pools[q];
            void *dp;
            CK(led_malloc((void **)&dp, pl.second.size(), "dp"));
            d.pool_dev[(size_t)i * bl.pools.size() + q] = dp;
            CK(led_memcpy(dp, pl.second.data(), pl.second.size(), cudaMemcpyHostToDevice, "dp"));
            k_reloc<<<64, 256>>>((uint64_t *)dp, pl.second.size() / 8, rd);
            s->pool_ptr[pl.first] = dp;
        }
        /* The sim's pointers into the checkpoint, rebased on the host. */
        s->ck = (tr_tick_checkpoint_t *)reloc_word(r, (uint64_t)s->ck);
        for (size_t q = 0; q < sizeof(s->world_bind_fp) / sizeof(s->world_bind_fp[0]); q++)
            s->world_bind_fp[q] = (tr_ck_field_t *)reloc_word(r, (uint64_t)s->world_bind_fp[q]);
        {
            /* Shared sim granules must get the same bytes from every env. */
            static std::vector<uint8_t> first;
            if (i == 0)
                first = host;
            for (auto &sp : d.sim_shared)
                if (memcmp(host.data() + sp.first, first.data() + sp.first, sp.second - sp.first) != 0) {
                    fprintf(stderr, "sim: env %d differs from env 0 in shared granule at %zu\n", i, sp.first);
                    exit(1);
                }
        }
        CK(led_memcpy(d.simp[i], host.data(), host.size(), cudaMemcpyHostToDevice, "d.simp[i]"));
        /* An empty tile table: the env's world is the base. */
        tg_tiles_t &T = d.tiles[i];
        T.n = 0;
        T.ln = 0;
        CK(cudaMemset(T.slots, 0, sizeof(tg_tile_slot_t) * T.cap));
        CK(cudaMemset(T.chunk, 0, (tiles / 64 + 1 + 15) / 16 * 4));
        CK(cudaMemset(T.lslots, 0, sizeof(tg_liq_slot_t) * T.lcap));
    }
    CK(led_memcpy(d.d_tiles, d.tiles.data(), sizeof(tg_tiles_t) * (size_t)n, cudaMemcpyHostToDevice, "d.d_tiles"));
    (void)tiles;
    (void)seed0;
    free(hck);
}

/* Free the side pools a pass made on the device heap (the heap outlives
 * kernels; a replay must start from an empty heap). blob_mask: the pools
 * uploaded from the blob (cudaMalloc, not the heap). */
__global__ void k_free_pools(tr_tick_sim_t *const *sims, int n, unsigned long long blob_mask)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
    for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++) {
        if (sims[i]->pool_ptr[k] && !((blob_mask >> k) & 1ull))
            free(sims[i]->pool_ptr[k]);
        sims[i]->pool_ptr[k] = nullptr;
    }
}

/* The world hash fp_fnv gives the CPU's five arrays, for env i: the base
 * arrays with the env's table applied. *used: the table's record count. */
static std::vector<uint32_t> g_strips; /* per env: 64-tile column strips holding a copied tile */

static uint64_t world_hash(const Blob &bl, const Dev &d, int i, uint32_t *used)
{
    const tg_tiles_t &T = d.tiles[i];
    std::vector<tg_tile_slot_t> slots(T.cap);
    CK(led_memcpy(slots.data(), T.slots, sizeof(tg_tile_slot_t) * T.cap, cudaMemcpyDeviceToHost, "T.slots"));
    std::vector<uint8_t> a[5];
    for (int k = 0; k < 5; k++)
        a[k] = bl.arr[k];
    uint32_t n = 0;
    for (uint32_t h = 0; h < T.cap; h++) {
        if (!slots[h].key)
            continue;
        size_t id = slots[h].key - 1;
        const tg_tile_rec_t &r = slots[h].r;
        n++;
        memcpy(&a[0][id * 2], &r.tt, 2);
        memcpy(&a[1][id * 2], &r.wt, 2);
        memcpy(&a[2][id * 2], &r.liq, 2);
        a[3][id] = r.vis;
        memcpy(&a[4][id * 8], &r.st, 8);
    }
    uint32_t nl = 0;
    {
        /* liquid slots win over records (tg_tiles.h) */
        std::vector<tg_liq_slot_t> ls(T.lcap);
        CK(led_memcpy(ls.data(), T.lslots, sizeof(tg_liq_slot_t) * T.lcap, cudaMemcpyDeviceToHost, "T.lslots"));
        for (uint32_t h = 0; h < T.lcap; h++) {
            if (!ls[h].key)
                continue;
            size_t id = ls[h].key - 1;
            nl++;
            memcpy(&a[2][id * 2], &ls[h].liq, 2);
        }
    }
    *used = n + nl;
    if (i == 0)
        printf("tiles: env 0 records %u (table %u), liquid slots %u (table %u)\n", n, T.cap, nl, T.lcap);
    {
        std::vector<uint32_t> pg;
        for (uint32_t h = 0; h < T.cap; h++)
            if (slots[h].key)
                pg.push_back((slots[h].key - 1) >> 6);
        std::sort(pg.begin(), pg.end());
        if (g_strips.size() <= (size_t)i)
            g_strips.resize((size_t)i + 1);
        g_strips[i] = (uint32_t)(std::unique(pg.begin(), pg.end()) - pg.begin());
    }
    uint64_t hsh = 1469598103934665603ull;
    for (int k = 0; k < 5; k++)
        hsh = fp_fnv(hsh, a[k].data(), a[k].size());
    return hsh;
}

__global__ void k_copy(uint8_t *dst, const uint8_t *src, size_t n)
{
    for (size_t k = (size_t)blockIdx.x * blockDim.x + threadIdx.x; k < n; k += (size_t)gridDim.x * blockDim.x)
        dst[k] = src[k];
}

__device__ void tg_envinit_all(int t);
__device__ size_t tg_envsize_all(void);
__device__ void tg_envbind_all(char *p, int n);

__global__ void k_envsize(size_t *out)
{
    *out = tg_envsize_all();
}

__global__ void k_envbind(char *p, int n)
{
    tg_envbind_all(p, n);
}

__global__ void k_seed(tr_tick_sim_t *const *sims, int n, int seed0, int scene_cache)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
    tg_envinit_all(i);
    /* What tr_tick_sim_load does to process state after binding the sim:
     * the live Main.tileSolid tables (collision_tile.c), and the per-call
     * statics it resets (0, the device copies' start). */
    tr_collision_set_live_tables(sims[i]->world.tile_solid, sims[i]->world.tile_solid_top);
    tr_item_ammo_prop_fresh_reset();
    tr_rng_stream_seed(&sims[i]->main_rand, seed0 + i);
    sims[i]->main_rand.verify = 0;
    sims[i]->main_rand.calls = nullptr;
    /* The biome scan updates its counts by the rows and columns the scan
     * area moved (biomes.c scene_cache_serve), as the CPU tape runs do;
     * FP_SCENE_CACHE=0 scans in full. Not compared state (full_cpu
     * fc_mask). */
    sims[i]->scene_scan_cache = scene_cache;
}

/* Device reset (training mode, stardust/world/fg_env.cu; FP_DEVRESET in
 * main checks it): a world flagged in need[] gets back the state upload()
 * and k_seed give it, from device templates, without the host. The
 * templates are the blob's bytes before relocation (the sim with its pool
 * pointers cleared, the checkpoint struct, the world's packed private
 * tree blocks, the side pools); each world copies them and rebases every
 * pointer word with its own Reloc, as upload() does. Shared pieces (sim
 * granules, the tree, the base world) are never written, so they need
 * nothing. The world's changed tiles, side pools from the device heap,
 * scratch globals and shared-liquid state are cleared. */
__device__ void tg_envzero_all(int t);

/* Starts: other saves of the same world (fg_starts_setup), start 0 the
 * blob's own. Per world, the start its state came from (null: all 0). */
enum { FG_MAX_STARTS = 8 };
__device__ int32_t *tg_start_of;

struct fg_reset_t {
    const uint8_t *sim0;        /* the sim as upload() writes it, before the per-world pointers */
    const uint64_t *spans;      /* the world's own sim bytes: [lo, hi) pairs */
    int nspans;
    const uint8_t *ck0;         /* checkpoint struct (blob bytes) */
    size_t ck_bytes;
    const uint8_t *priv0;       /* the private tree blocks, packed (g_pdst) */
    size_t priv_bytes;
    int npools;
    const int32_t *pool_id;     /* blob pool ids */
    const uint8_t *const *pool0;/* blob pool bytes */
    const uint64_t *pool_bytes;
    void *const *pool_dev;      /* per world, per blob pool: its device copy */
    unsigned long long blob_mask;
    const Reloc *rel;           /* per world, device block map */
    tr_tick_checkpoint_t *cks;
    uint8_t *const *arenas;     /* per world: its private blocks */
    tg_tiles_t *tiles;          /* device tile tables */
    int scene_cache;
    /* Starts 1 .. nstarts - 1 (fg_starts_setup): their templates, and
     * their host ranges and device copies as a Reloc (srel[s], the world
     * fields left 0; srel[0] is the blob's). */
    int nstarts;
    const uint8_t *sim0x[FG_MAX_STARTS], *ck0x[FG_MAX_STARTS], *priv0x[FG_MAX_STARTS];
    const uint8_t *const *pool0x[FG_MAX_STARTS];
    const Reloc *srel;
};

__device__ static void fg_copy8(uint8_t *dst, const uint8_t *src, size_t n)
{
    size_t w = n / 8;
    for (size_t k = threadIdx.x; k < w; k += blockDim.x)
        ((uint64_t *)dst)[k] = ((const uint64_t *)src)[k];
    for (size_t k = w * 8 + threadIdx.x; k < n; k += blockDim.x)
        dst[k] = src[k];
}

__device__ static void fg_reloc8(uint8_t *p, size_t n, const Reloc &r)
{
    for (size_t k = threadIdx.x; k < n / 8; k += blockDim.x)
        ((uint64_t *)p)[k] = reloc_word(r, ((uint64_t *)p)[k]);
}

__device__ static void fg_zero4(void *p, size_t n)
{
    for (size_t k = threadIdx.x; k < n / 4; k += blockDim.x)
        ((uint32_t *)p)[k] = 0u;
}

/* One block per world: the copies. */
__global__ void k_reset_copy(tr_tick_sim_t *const *sims, int n, const uint8_t *need, fg_reset_t R)
{
    int e = blockIdx.x;
    if (e >= n || !need[e])
        return;
    tr_tick_sim_t *s = sims[e];
    int st = tg_start_of ? tg_start_of[e] : 0;
    Reloc r = R.rel[e];
    const uint8_t *sim0 = R.sim0, *ck0 = R.ck0, *priv0 = R.priv0;
    const uint8_t *const *pool0 = R.pool0;
    if (st > 0) {
        /* The start's ranges and copies, this world's own buffers. */
        Reloc t = R.srel[st];
        t.d_ck = r.d_ck;
        t.d_sim = r.d_sim;
        t.d_priv = r.d_priv;
        r = t;
        sim0 = R.sim0x[st];
        ck0 = R.ck0x[st];
        priv0 = R.priv0x[st];
        pool0 = R.pool0x[st];
    }
    if (threadIdx.x == 0)
        for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++) {
            if (s->pool_ptr[k] && !((R.blob_mask >> k) & 1ull))
                free(s->pool_ptr[k]);
            s->pool_ptr[k] = nullptr;
        }
    __syncthreads();
    for (int q = 0; q < R.nspans; q++) {
        size_t lo = R.spans[2 * q], hi = R.spans[2 * q + 1];
        fg_copy8((uint8_t *)s + lo, sim0 + lo, hi - lo);
    }
    fg_copy8((uint8_t *)&R.cks[e], ck0, R.ck_bytes);
    fg_copy8(R.arenas[e], priv0, R.priv_bytes);
    for (int q = 0; q < R.npools; q++)
        fg_copy8((uint8_t *)R.pool_dev[(size_t)e * R.npools + q], pool0[q], R.pool_bytes[q]);
    fg_zero4(tg_tc.slots + (size_t)e * tg_tc.cap, sizeof(tg_tile_slot_t) * tg_tc.cap);
    fg_zero4(tg_tc.chunk + (size_t)e * tg_tc.chunk_n, tg_tc.chunk_n);
    fg_zero4(tg_tc.lslots + (size_t)e * tg_tc.lcap, sizeof(tg_liq_slot_t) * tg_tc.lcap);
    __syncthreads();
    fg_reloc8((uint8_t *)&R.cks[e], R.ck_bytes, r);
    fg_reloc8(R.arenas[e], R.priv_bytes, r);
    for (int q = 0; q < R.npools; q++)
        fg_reloc8((uint8_t *)R.pool_dev[(size_t)e * R.npools + q], R.pool_bytes[q], r);
    if (threadIdx.x == 0) {
        s->ck = (tr_tick_checkpoint_t *)reloc_word(r, (uint64_t)s->ck);
        for (size_t q = 0; q < sizeof(s->world_bind_fp) / sizeof(s->world_bind_fp[0]); q++)
            s->world_bind_fp[q] = (tr_ck_field_t *)reloc_word(r, (uint64_t)s->world_bind_fp[q]);
        for (int q = 0; q < R.npools; q++)
            s->pool_ptr[R.pool_id[q]] = R.pool_dev[(size_t)e * R.npools + q];
        R.tiles[e].n = 0;
        R.tiles[e].ln = 0;
    }
}

/* One thread per world, the launch shape of k_run (the scratch globals
 * and tile tables are found by thread index): what k_seed does, and the
 * per-world run state. seed_hash 0: main_rand seed is seed0 + e (k_seed's);
 * else a hash of (seed0, e, episode[e]). */
__global__ void k_reset_seed(tr_tick_sim_t *const *sims, int n, const uint8_t *need, int seed0, int seed_hash,
                             const uint32_t *episode, int scene_cache)
{
    int e = blockIdx.x * blockDim.x + threadIdx.x;
    if (e >= n || !need[e])
        return;
    tr_tick_sim_t *s = sims[e];
    tg_envzero_all(e);
    tg_envinit_all(e);
    tr_collision_set_live_tables(s->world.tile_solid, s->world.tile_solid_top);
    tr_item_ammo_prop_fresh_reset();
    int32_t seed = seed0 + e;
    if (seed_hash)
        seed = (int32_t)(fp_hash((uint32_t)seed0 * 0x9e3779b9u ^ (uint32_t)e, episode ? episode[e] : 0u) & 0x7fffffffu);
    tr_rng_stream_seed(&s->main_rand, seed);
    s->main_rand.verify = 0;
    s->main_rand.calls = nullptr;
    s->scene_scan_cache = scene_cache;
    if (tg_lq.sync) {
        /* Only the blob's own start follows its liquid reference. */
        tg_lq.sync[e] = tg_start_of && tg_start_of[e] ? 0 : 1;
        tg_lq.step[e] = 0;
    }
    tg_tc.lq_dirty[e] = 0;
    tg_cold_site[e] = 0;
    tg_fail_site[e] = 0;
}

/* The templates on the device (once). Needs the shared tree (PBLK). */
static fg_reset_t fg_reset_setup(const Blob &bl, Dev &d, int n, int scene_cache)
{
    fg_reset_t R;
    memset(&R, 0, sizeof(R));
    if (!d.shared) {
        fprintf(stderr, "device reset needs a shared-tree blob (FP_TREE_SHARED=1 export)\n");
        exit(1);
    }
    std::vector<uint8_t> host(bl.sim);
    tr_tick_sim_t *hs = (tr_tick_sim_t *)host.data();
    hs->scene_scan_cache = 0;
    for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++)
        hs->pool_ptr[k] = nullptr;
    uint8_t *p;
    CK(led_malloc((void **)&p, host.size(), "reset: sim template"));
    CK(led_memcpy(p, host.data(), host.size(), cudaMemcpyHostToDevice, "reset: sim template"));
    R.sim0 = p;
    std::vector<uint64_t> sp;
    size_t at = 0;
    std::vector<std::pair<size_t, size_t>> sh(d.sim_shared);
    std::sort(sh.begin(), sh.end());
    for (auto &x : sh) {
        if (x.first > at) {
            sp.push_back(at);
            sp.push_back(x.first);
        }
        at = std::max(at, x.second);
    }
    if (at < host.size()) {
        sp.push_back(at);
        sp.push_back(host.size());
    }
    uint64_t *dsp;
    CK(led_malloc((void **)&dsp, sizeof(uint64_t) * sp.size(), "reset: sim spans"));
    CK(led_memcpy(dsp, sp.data(), sizeof(uint64_t) * sp.size(), cudaMemcpyHostToDevice, "reset: sim spans"));
    R.spans = dsp;
    R.nspans = (int)(sp.size() / 2);
    CK(led_malloc((void **)&p, bl.ck.size(), "reset: checkpoint template"));
    CK(led_memcpy(p, bl.ck.data(), bl.ck.size(), cudaMemcpyHostToDevice, "reset: checkpoint template"));
    R.ck0 = p;
    R.ck_bytes = bl.ck.size();
    {
        std::vector<uint8_t> pp(g_priv_stride, 0);
        for (size_t q = 0; q < g_pdst.size(); q++)
            memcpy(pp.data() + g_pdst[q], bl.arena.data() + bl.priv[2 * q],
                   (size_t)(bl.priv[2 * q + 1] - bl.priv[2 * q]));
        CK(led_malloc((void **)&p, pp.size(), "reset: private tree template"));
        CK(led_memcpy(p, pp.data(), pp.size(), cudaMemcpyHostToDevice, "reset: private tree template"));
        R.priv0 = p;
        R.priv_bytes = pp.size();
    }
    R.npools = (int)bl.pools.size();
    {
        std::vector<int32_t> ids;
        std::vector<const uint8_t *> pz;
        std::vector<uint64_t> by;
        for (auto &pl : bl.pools) {
            ids.push_back(pl.first);
            CK(led_malloc((void **)&p, pl.second.size(), "reset: pool templates"));
            CK(led_memcpy(p, pl.second.data(), pl.second.size(), cudaMemcpyHostToDevice, "reset: pool templates"));
            pz.push_back(p);
            by.push_back(pl.second.size());
            R.blob_mask |= 1ull << pl.first;
        }
        int32_t *a;
        const uint8_t **b;
        uint64_t *c;
        void **pd;
        size_t m = std::max<size_t>(1, ids.size());
        CK(led_malloc((void **)&a, sizeof(int32_t) * m, "reset: pool table"));
        CK(led_malloc((void **)&b, sizeof(void *) * m, "reset: pool table"));
        CK(led_malloc((void **)&c, sizeof(uint64_t) * m, "reset: pool table"));
        CK(led_malloc((void **)&pd, sizeof(void *) * std::max<size_t>(1, d.pool_dev.size()), "reset: pool table"));
        if (!ids.empty()) {
            CK(led_memcpy(a, ids.data(), sizeof(int32_t) * ids.size(), cudaMemcpyHostToDevice, "reset: pool table"));
            CK(led_memcpy(b, pz.data(), sizeof(void *) * ids.size(), cudaMemcpyHostToDevice, "reset: pool table"));
            CK(led_memcpy(c, by.data(), sizeof(uint64_t) * ids.size(), cudaMemcpyHostToDevice, "reset: pool table"));
            CK(led_memcpy(pd, d.pool_dev.data(), sizeof(void *) * d.pool_dev.size(), cudaMemcpyHostToDevice,
                          "reset: pool table"));
        }
        R.pool_id = a;
        R.pool0 = b;
        R.pool_bytes = c;
        R.pool_dev = pd;
    }
    {
        std::vector<Reloc> rel(d.relocs);
        for (auto &x : rel) {
            x.pb = g_pb_dev;
            x.pdst = g_pdst_dev;
        }
        Reloc *dr;
        CK(led_malloc((void **)&dr, sizeof(Reloc) * (size_t)n, "reset: relocs"));
        CK(led_memcpy(dr, rel.data(), sizeof(Reloc) * (size_t)n, cudaMemcpyHostToDevice, "reset: relocs"));
        R.rel = dr;
        uint8_t **ar;
        CK(led_malloc((void **)&ar, sizeof(uint8_t *) * (size_t)n, "reset: arenas"));
        CK(led_memcpy(ar, d.arenas.data(), sizeof(uint8_t *) * (size_t)n, cudaMemcpyHostToDevice, "reset: arenas"));
        R.arenas = ar;
    }
    R.cks = d.cks;
    R.tiles = d.d_tiles;
    R.scene_cache = scene_cache;
    R.nstarts = 1;
    return R;
}

/* Other saves of the same world as starts 1, 2, ... of the device reset:
 * the same tiles (one base world), the same sim granule split and side
 * pools, each its own shared tree, static data and block map. Every pointer
 * a start's world holds leads into its own buffers or its start's shared
 * copies, so worlds of every start run side by side and the archive moves
 * them between worlds unchanged. The host side, for main's checks. */
struct fg_start_t {
    const Blob *bl;
    uint8_t *shared;
    std::vector<uint8_t> pristine;
    std::vector<int64_t> pdst;
    uint64_t priv_bytes;
    Reloc rel;                     /* host block list (pb), world fields 0 */
};
static std::vector<fg_start_t> g_starts; /* [0]: unused (the blob's own) */

/* Before upload: the largest private block layout of the starts. */
static void fg_starts_stride(const std::vector<Blob> &xs)
{
    for (auto &x : xs) {
        std::vector<int64_t> pd;
        g_priv_stride = std::max(g_priv_stride, priv_layout(x, pd));
    }
}

static void fg_starts_setup(const Blob &bl, Dev &d, fg_reset_t &R, const std::vector<Blob> &xs)
{
    int ns = 1 + (int)xs.size();
    if (ns > FG_MAX_STARTS) {
        fprintf(stderr, "starts: %d, at most %d\n", ns, (int)FG_MAX_STARTS);
        exit(1);
    }
    std::vector<Reloc> srel(ns);
    srel[0] = d.relocs[0];
    srel[0].pb = g_pb_dev;
    srel[0].pdst = g_pdst_dev;
    srel[0].d_ck = srel[0].d_sim = srel[0].d_priv = 0;
    g_starts.resize(ns);
    for (int k = 1; k < ns; k++) {
        const Blob &x = xs[k - 1];
        auto bad = [&](const char *what) {
            fprintf(stderr, "start %d: %s differs from the blob's; it cannot share the batch\n", k, what);
            exit(1);
        };
        if (x.b.width != bl.b.width || x.b.height != bl.b.height)
            bad("world size");
        for (int q = 0; q < 5; q++)
            if (x.arr[q] != bl.arr[q])
                bad("the tiles");
        if (x.sim_changed != bl.sim_changed)
            bad("the sim granule split");
        if (x.priv.empty())
            bad("the shared tree (no private blocks)");
        if (x.pools.size() != bl.pools.size())
            bad("the side pools");
        for (size_t q = 0; q < x.pools.size(); q++)
            if (x.pools[q].first != bl.pools[q].first || x.pools[q].second.size() != bl.pools[q].second.size())
                bad("the side pools");
        for (auto &sp : d.sim_shared)
            if (memcmp(x.sim.data() + sp.first, bl.sim.data() + sp.first, sp.second - sp.first) != 0)
                bad("a shared sim granule");
        fg_start_t &S = g_starts[k];
        S.bl = &x;
        S.priv_bytes = priv_layout(x, S.pdst);
        Reloc r;
        memset(&r, 0, sizeof(r));
        r.arena_lo = x.tree.arena_lo;
        r.arena_hi = x.tree.arena_lo + x.tree.arena_used;
        r.bin_lo = x.tree.bin_lo;
        r.bin_hi = x.tree.bin_hi;
        r.ck_lo = x.tree.ck_addr;
        r.ck_hi = x.tree.ck_addr + x.tree.ck_bytes;
        r.sim = x.tree.sim_addr;
        for (int q = 0; q < 5; q++) {
            r.world[q] = x.tree.world[q];
            r.d_world[q] = (uint64_t)d.base[q];
        }
        uint8_t *bin;
        CK(led_malloc((void **)&bin, x.bin.size(), "start: static data"));
        CK(led_memcpy(bin, x.bin.data(), x.bin.size(), cudaMemcpyHostToDevice, "start: static data"));
        r.d_bin = (uint64_t)bin;
        CK(led_malloc((void **)&S.shared, x.arena.size(), "start: shared tree"));
        CK(led_memcpy(S.shared, x.arena.data(), x.arena.size(), cudaMemcpyHostToDevice, "start: shared tree"));
        r.d_arena = (uint64_t)S.shared;
        k_reloc<<<1024, 256>>>((uint64_t *)S.shared, x.arena.size() / 8, r);
        CK(cudaDeviceSynchronize());
        S.pristine.resize(x.arena.size());
        CK(led_memcpy(S.pristine.data(), S.shared, x.arena.size(), cudaMemcpyDeviceToHost, "start: shared tree"));
        int64_t *pb, *pd;
        CK(led_malloc((void **)&pb, sizeof(int64_t) * x.priv.size(), "start: block map"));
        CK(led_memcpy(pb, x.priv.data(), sizeof(int64_t) * x.priv.size(), cudaMemcpyHostToDevice, "start: block map"));
        CK(led_malloc((void **)&pd, sizeof(int64_t) * S.pdst.size(), "start: block map"));
        CK(led_memcpy(pd, S.pdst.data(), sizeof(int64_t) * S.pdst.size(), cudaMemcpyHostToDevice, "start: block map"));
        r.npb = (int32_t)(x.priv.size() / 2);
        S.rel = r;
        S.rel.pb = x.priv.data();
        S.rel.pdst = S.pdst.data();
        r.pb = pb;
        r.pdst = pd;
        srel[k] = r;
        /* The templates, as fg_reset_setup makes the blob's. */
        uint8_t *p;
        std::vector<uint8_t> host(x.sim);
        tr_tick_sim_t *hs = (tr_tick_sim_t *)host.data();
        hs->scene_scan_cache = 0;
        for (int q = 0; q < TR_TICK_SIM_POOL_IDS; q++)
            hs->pool_ptr[q] = nullptr;
        CK(led_malloc((void **)&p, host.size(), "start: sim template"));
        CK(led_memcpy(p, host.data(), host.size(), cudaMemcpyHostToDevice, "start: sim template"));
        R.sim0x[k] = p;
        CK(led_malloc((void **)&p, x.ck.size(), "start: checkpoint template"));
        CK(led_memcpy(p, x.ck.data(), x.ck.size(), cudaMemcpyHostToDevice, "start: checkpoint template"));
        R.ck0x[k] = p;
        std::vector<uint8_t> pp(g_priv_stride, 0);
        for (size_t q = 0; q < S.pdst.size(); q++)
            memcpy(pp.data() + S.pdst[q], x.arena.data() + x.priv[2 * q], (size_t)(x.priv[2 * q + 1] - x.priv[2 * q]));
        CK(led_malloc((void **)&p, pp.size(), "start: private tree template"));
        CK(led_memcpy(p, pp.data(), pp.size(), cudaMemcpyHostToDevice, "start: private tree template"));
        R.priv0x[k] = p;
        std::vector<const uint8_t *> pz;
        for (auto &pl : x.pools) {
            CK(led_malloc((void **)&p, pl.second.size(), "start: pool templates"));
            CK(led_memcpy(p, pl.second.data(), pl.second.size(), cudaMemcpyHostToDevice, "start: pool templates"));
            pz.push_back(p);
        }
        const uint8_t **pt;
        CK(led_malloc((void **)&pt, sizeof(void *) * std::max<size_t>(1, pz.size()), "start: pool table"));
        if (!pz.empty())
            CK(led_memcpy(pt, pz.data(), sizeof(void *) * pz.size(), cudaMemcpyHostToDevice, "start: pool table"));
        R.pool0x[k] = pt;
        printf("start %d: shared tree %zu MB, %zu private blocks (%llu KB)\n", k, x.arena.size() >> 20,
               x.priv.size() / 2, (unsigned long long)(S.priv_bytes >> 10));
    }
    Reloc *dr;
    CK(led_malloc((void **)&dr, sizeof(Reloc) * (size_t)ns, "start: relocs"));
    CK(led_memcpy(dr, srel.data(), sizeof(Reloc) * (size_t)ns, cudaMemcpyHostToDevice, "start: relocs"));
    R.srel = dr;
    R.nstarts = ns;
}

/* Fail closed: a start's shared tree was written. Returns 0 if none was. */
static int fg_starts_check(FILE *f)
{
    for (size_t k = 1; k < g_starts.size(); k++) {
        fg_start_t &S = g_starts[k];
        std::vector<uint8_t> now(S.pristine.size());
        CK(cudaMemcpy(now.data(), S.shared, now.size(), cudaMemcpyDeviceToHost));
        if (memcmp(now.data(), S.pristine.data(), now.size()) != 0) {
            size_t q = 0;
            while (now[q] == S.pristine[q])
                q++;
            fprintf(f, "SHARED TREE WRITTEN: start %zu at arena offset %zu\n", k, q);
            return 1;
        }
    }
    return 0;
}

/* FP_STARTS / fg_env starts: comma separated blob paths. */
static void load_starts(const char *list, std::vector<Blob> &xs, int liquid_off)
{
    if (!list || !list[0])
        return;
    std::string all(list);
    size_t at = 0;
    while (at <= all.size()) {
        size_t c = all.find(',', at);
        std::string one = all.substr(at, c == std::string::npos ? std::string::npos : c - at);
        if (!one.empty()) {
            xs.emplace_back();
            load_blob(one.c_str(), xs.back());
            if (liquid_off)
                blob_liquid_off(xs.back());
        }
        if (c == std::string::npos)
            break;
        at = c + 1;
    }
}

/* Reset the flagged worlds (bs worlds per block, as k_run). */
static void fg_reset_launch(const fg_reset_t &R, Dev &d, int n, const uint8_t *need, int seed0, int seed_hash,
                            const uint32_t *episode, int bs, cudaStream_t st)
{
    k_reset_copy<<<n, 256, 0, st>>>(d.sims, n, need, R);
    k_reset_seed<<<(n + bs - 1) / bs, bs, 0, st>>>(d.sims, n, need, seed0, seed_hash, episode, R.scene_cache);
}

/* State archive (fg_env's branching resets; FP_SNAPTEST in main checks
 * it). A slot holds one world's own state as that world's bytes: its sim
 * spans, checkpoint struct, private tree blocks, side pools (blob and
 * device-heap ones), changed-tile tables and shared-liquid position.
 * Restoring slot s into world f copies them and moves every pointer word
 * that pointed into the source world's memory (sim, checkpoint struct,
 * private blocks, side pools, base-world arrays) to f's: in the sim its
 * known pointer fields, elsewhere every word, as upload() does; shared pieces
 * are never written, so they need nothing. Scratch globals are zeroed, as
 * the device reset does. */
enum { FG_ARCH_HEAP_CAP = 512 << 10 };
struct fg_slot_hdr_t {
    int32_t src;                 /* world the bytes came from, -1 empty */
    int32_t start;               /* the start that world's state came from */
    int32_t ok;                  /* 0: did not fit (heap pools over the cap) */
    uint32_t tiles_n, tiles_ln;
    int32_t lq_step;
    uint8_t lq_sync, lq_dirty, pad[2];
    int32_t nheap;
    int32_t heap_id[TR_TICK_SIM_POOL_IDS];
    uint64_t heap_sz[TR_TICK_SIM_POOL_IDS];
    uint64_t heap_old[TR_TICK_SIM_POOL_IDS];
};

struct fg_arch_t {
    int K;
    size_t sim_b, pools_b, slots_b, chunk_b, lslots_b, slot_bytes;
    uint8_t *buf;                /* K slots of slot_bytes */
    fg_slot_hdr_t *hdr;          /* K headers */
};

/* Slot layout: sim spans | checkpoint | private blocks | blob pools |
 * heap pools (cap) | tile slots | run bits | liquid slots. */
static fg_arch_t fg_arch_setup(const fg_reset_t &R, int K)
{
    fg_arch_t A;
    memset(&A, 0, sizeof(A));
    A.K = K;
    std::vector<uint64_t> sp(2 * (size_t)R.nspans);
    CK(cudaMemcpy(sp.data(), R.spans, sizeof(uint64_t) * sp.size(), cudaMemcpyDeviceToHost));
    for (int q = 0; q < R.nspans; q++)
        A.sim_b += sp[2 * q + 1] - sp[2 * q];
    std::vector<uint64_t> pb(std::max(1, R.npools));
    if (R.npools)
        CK(cudaMemcpy(pb.data(), R.pool_bytes, sizeof(uint64_t) * R.npools, cudaMemcpyDeviceToHost));
    for (int q = 0; q < R.npools; q++)
        A.pools_b += (pb[q] + 7) & ~(uint64_t)7;
    tg_tiles_c_t tc;
    CK(cudaMemcpyFromSymbol(&tc, tg_tc, sizeof(tc)));
    A.slots_b = sizeof(tg_tile_slot_t) * tc.cap;
    A.chunk_b = (tc.chunk_n + 7) & ~(size_t)7;
    A.lslots_b = sizeof(tg_liq_slot_t) * tc.lcap;
    A.slot_bytes = ((A.sim_b + 7) & ~(size_t)7) + ((R.ck_bytes + 7) & ~(size_t)7) + ((R.priv_bytes + 7) & ~(size_t)7)
                   + A.pools_b + FG_ARCH_HEAP_CAP + A.slots_b + A.chunk_b + A.lslots_b;
    A.slot_bytes = (A.slot_bytes + 255) & ~(size_t)255;
    CK(cudaMalloc((void **)&A.buf, A.slot_bytes * (size_t)K));
    CK(cudaMalloc((void **)&A.hdr, sizeof(fg_slot_hdr_t) * (size_t)K));
    std::vector<fg_slot_hdr_t> h(K);
    for (auto &x : h) {
        memset(&x, 0, sizeof(x));
        x.src = -1;
    }
    CK(cudaMemcpy(A.hdr, h.data(), sizeof(fg_slot_hdr_t) * (size_t)K, cudaMemcpyHostToDevice));
    return A;
}

/* Copy one world into slot_of[e] (-1: none). One block per world. */
__global__ void k_arch_save(tr_tick_sim_t *const *sims, int n, const int32_t *slot_of, fg_reset_t R, fg_arch_t A)
{
    int e = blockIdx.x;
    if (e >= n || slot_of[e] < 0)
        return;
    int s = slot_of[e];
    tr_tick_sim_t *sim = sims[e];
    fg_slot_hdr_t *H = &A.hdr[s];
    uint8_t *p = A.buf + (size_t)s * A.slot_bytes;
    __shared__ uint64_t heap_at[TR_TICK_SIM_POOL_IDS];
    __shared__ int ok;
    if (threadIdx.x == 0) {
        uint64_t at = 0;
        int nh = 0;
        ok = 1;
        for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++) {
            if (!sim->pool_ptr[k] || ((R.blob_mask >> k) & 1ull))
                continue;
            uint64_t sz = sim->pool_size[k];
            if (at + ((sz + 7) & ~(uint64_t)7) > FG_ARCH_HEAP_CAP) {
                ok = 0;
                break;
            }
            H->heap_id[nh] = k;
            H->heap_sz[nh] = sz;
            H->heap_old[nh] = (uint64_t)sim->pool_ptr[k];
            heap_at[nh] = at;
            at += (sz + 7) & ~(uint64_t)7;
            nh++;
        }
        H->nheap = nh;
        H->ok = ok;
        H->src = e;
        H->start = tg_start_of ? tg_start_of[e] : 0;
        const tg_tiles_t &T = tg_tc.tables[e];
        H->tiles_n = T.n;
        H->tiles_ln = T.ln;
        H->lq_sync = tg_lq.sync ? tg_lq.sync[e] : 0;
        H->lq_step = tg_lq.step ? tg_lq.step[e] : 0;
        H->lq_dirty = tg_tc.lq_dirty[e];
    }
    __syncthreads();
    if (!ok)
        return;
    for (int q = 0; q < R.nspans; q++) {
        size_t lo = R.spans[2 * q], hi = R.spans[2 * q + 1];
        fg_copy8(p, (const uint8_t *)sim + lo, hi - lo);
        p += hi - lo;
    }
    p = (uint8_t *)(((uintptr_t)p + 7) & ~(uintptr_t)7);
    fg_copy8(p, (const uint8_t *)&R.cks[e], R.ck_bytes);
    p += (R.ck_bytes + 7) & ~(size_t)7;
    fg_copy8(p, R.arenas[e], R.priv_bytes);
    p += (R.priv_bytes + 7) & ~(size_t)7;
    for (int q = 0; q < R.npools; q++) {
        fg_copy8(p, (const uint8_t *)R.pool_dev[(size_t)e * R.npools + q], R.pool_bytes[q]);
        p += (R.pool_bytes[q] + 7) & ~(uint64_t)7;
    }
    for (int h = 0; h < H->nheap; h++)
        fg_copy8(p + heap_at[h], (const uint8_t *)H->heap_old[h], H->heap_sz[h]);
    p += FG_ARCH_HEAP_CAP;
    fg_copy8(p, (const uint8_t *)(tg_tc.slots + (size_t)e * tg_tc.cap), A.slots_b);
    p += A.slots_b;
    fg_copy8(p, tg_tc.chunk + (size_t)e * tg_tc.chunk_n, tg_tc.chunk_n);
    p += A.chunk_b;
    fg_copy8(p, (const uint8_t *)(tg_tc.lslots + (size_t)e * tg_tc.lcap), A.lslots_b);
}

/* A source world's address range and where it lands in the target. */
struct fg_xr {
    uint64_t lo, hi, to;
};
enum { FG_XR_MAX = 8 + 2 * TR_TICK_SIM_POOL_IDS };

__device__ static inline uint64_t fg_xlate(const fg_xr *x, int nx, const Reloc &rs, const Reloc &rf, uint64_t v)
{
    for (int k = 0; k < nx; k++)
        if (v >= x[k].lo && v < x[k].hi)
            return v - x[k].lo + x[k].to;
    for (int k = 0; k < 5; k++)
        if (v == rs.d_world[k])
            return rf.d_world[k];
    return v;
}

__device__ static void fg_xlate8(uint8_t *p, size_t n, const fg_xr *x, int nx, const Reloc &rs, const Reloc &rf)
{
    for (size_t k = threadIdx.x; k < n / 8; k += blockDim.x)
        ((uint64_t *)p)[k] = fg_xlate(x, nx, rs, rf, ((uint64_t *)p)[k]);
}

/* Restore slot slot_for[f] into world f (-1: none). One block per world.
 * A world whose heap pools cannot be allocated gets bad[f] = 1 and is left
 * for the template reset. */
__global__ void k_arch_load(tr_tick_sim_t *const *sims, int n, const int32_t *slot_for, uint8_t *bad, fg_reset_t R,
                            fg_arch_t A)
{
    int f = blockIdx.x;
    if (f >= n || slot_for[f] < 0)
        return;
    int s = slot_for[f];
    const fg_slot_hdr_t *H = &A.hdr[s];
    int e = H->src;
    tr_tick_sim_t *sim = sims[f];
    const uint8_t *p = A.buf + (size_t)s * A.slot_bytes;
    __shared__ fg_xr xr[FG_XR_MAX];
    __shared__ int nx, ok;
    __shared__ uint64_t heap_at[TR_TICK_SIM_POOL_IDS];
    __shared__ void *heap_new[TR_TICK_SIM_POOL_IDS];
    if (threadIdx.x == 0) {
        ok = e >= 0 && H->ok;
        for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++) {
            if (sim->pool_ptr[k] && !((R.blob_mask >> k) & 1ull))
                free(sim->pool_ptr[k]);
            sim->pool_ptr[k] = nullptr;
        }
        uint64_t at = 0;
        for (int h = 0; ok && h < H->nheap; h++) {
            heap_at[h] = at;
            at += (H->heap_sz[h] + 7) & ~(uint64_t)7;
            heap_new[h] = malloc(H->heap_sz[h]);
            if (!heap_new[h])
                ok = 0;
        }
        if (!ok) {
            for (int h = 0; h < H->nheap; h++)
                if (heap_new[h])
                    free(heap_new[h]);
            bad[f] = 1;
        } else {
            int m = 0;
            xr[m++] = {(uint64_t)sims[e], (uint64_t)sims[e] + sizeof(tr_tick_sim_t), (uint64_t)sim};
            xr[m++] = {(uint64_t)&R.cks[e], (uint64_t)&R.cks[e] + sizeof(tr_tick_checkpoint_t), (uint64_t)&R.cks[f]};
            xr[m++] = {(uint64_t)R.arenas[e], (uint64_t)R.arenas[e] + R.priv_bytes, (uint64_t)R.arenas[f]};
            for (int q = 0; q < R.npools; q++) {
                uint64_t a = (uint64_t)R.pool_dev[(size_t)e * R.npools + q];
                xr[m++] = {a, a + R.pool_bytes[q], (uint64_t)R.pool_dev[(size_t)f * R.npools + q]};
            }
            for (int h = 0; h < H->nheap; h++)
                xr[m++] = {H->heap_old[h], H->heap_old[h] + H->heap_sz[h], (uint64_t)heap_new[h]};
            nx = m;
        }
    }
    __syncthreads();
    if (!ok)
        return;
    const Reloc &rs = R.rel[e], &rf = R.rel[f];
    for (int q = 0; q < R.nspans; q++) {
        size_t lo = R.spans[2 * q], hi = R.spans[2 * q + 1];
        fg_copy8((uint8_t *)sim + lo, p, hi - lo);
        p += hi - lo;
    }
    p = (const uint8_t *)(((uintptr_t)p + 7) & ~(uintptr_t)7);
    fg_copy8((uint8_t *)&R.cks[f], p, R.ck_bytes);
    p += (R.ck_bytes + 7) & ~(size_t)7;
    fg_copy8(R.arenas[f], p, R.priv_bytes);
    p += (R.priv_bytes + 7) & ~(size_t)7;
    for (int q = 0; q < R.npools; q++) {
        fg_copy8((uint8_t *)R.pool_dev[(size_t)f * R.npools + q], p, R.pool_bytes[q]);
        p += (R.pool_bytes[q] + 7) & ~(uint64_t)7;
    }
    for (int h = 0; h < H->nheap; h++)
        fg_copy8((uint8_t *)heap_new[h], p + heap_at[h], H->heap_sz[h]);
    p += FG_ARCH_HEAP_CAP;
    fg_copy8((uint8_t *)(tg_tc.slots + (size_t)f * tg_tc.cap), p, A.slots_b);
    p += A.slots_b;
    fg_copy8(tg_tc.chunk + (size_t)f * tg_tc.chunk_n, p, tg_tc.chunk_n);
    p += A.chunk_b;
    fg_copy8((uint8_t *)(tg_tc.lslots + (size_t)f * tg_tc.lcap), p, A.lslots_b);
    __syncthreads();
    /* The sim's pointer words only (full_cpu fc_mask's list: every other
     * sim word equals the CPU's, so it is not a device address; moving
     * every word that looks like one rewrote plain data, FP_SNAPTEST). */
    if (threadIdx.x == 0) {
#define FG_XP(p_) (p_) = (std::remove_reference<decltype(p_)>::type)fg_xlate(xr, nx, rs, rf, (uint64_t)(p_))
        FG_XP(sim->ck);
        FG_XP(sim->par_for);
        FG_XP(sim->par_ud);
        FG_XP(sim->main_rand.calls);
        FG_XP(sim->main_rand.blocks);
        FG_XP(sim->gen_rand.calls);
        FG_XP(sim->gen_rand.blocks);
        for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++)
            FG_XP(sim->pool_ptr[k]);
#undef FG_XP
    }
    for (size_t q = threadIdx.x; q < sizeof(sim->world_bind_fp) / sizeof(sim->world_bind_fp[0]); q += blockDim.x)
        sim->world_bind_fp[q] = (tr_ck_field_t *)fg_xlate(xr, nx, rs, rf, (uint64_t)sim->world_bind_fp[q]);
    fg_xlate8((uint8_t *)&R.cks[f], R.ck_bytes, xr, nx, rs, rf);
    fg_xlate8(R.arenas[f], R.priv_bytes, xr, nx, rs, rf);
    for (int q = 0; q < R.npools; q++)
        fg_xlate8((uint8_t *)R.pool_dev[(size_t)f * R.npools + q], R.pool_bytes[q], xr, nx, rs, rf);
    for (int h = 0; h < H->nheap; h++)
        fg_xlate8((uint8_t *)heap_new[h], H->heap_sz[h], xr, nx, rs, rf);
    if (threadIdx.x == 0) {
        R.tiles[f].n = H->tiles_n;
        R.tiles[f].ln = H->tiles_ln;
        if (tg_lq.sync) {
            tg_lq.sync[f] = H->lq_sync;
            tg_lq.step[f] = H->lq_step;
        }
        tg_tc.lq_dirty[f] = H->lq_dirty;
        if (tg_start_of)
            tg_start_of[f] = H->start;
    }
}

/* After k_arch_load, one thread per world (k_run's launch shape): fresh
 * scratch globals, as k_reset_seed. reseed 0 keeps the slot's main_rand
 * (FP_SNAPTEST), else it is a hash of (seed0, f, episode[f]). */
__global__ void k_arch_seed(tr_tick_sim_t *const *sims, int n, const int32_t *slot_for, const uint8_t *bad,
                            int seed0, int reseed, const uint32_t *episode)
{
    int f = blockIdx.x * blockDim.x + threadIdx.x;
    if (f >= n || slot_for[f] < 0 || bad[f])
        return;
    tr_tick_sim_t *s = sims[f];
    tg_envzero_all(f);
    tg_envinit_all(f);
    tr_collision_set_live_tables(s->world.tile_solid, s->world.tile_solid_top);
    tr_item_ammo_prop_fresh_reset();
    if (reseed) {
        int32_t seed = (int32_t)(fp_hash((uint32_t)seed0 * 0x9e3779b9u ^ (uint32_t)f, episode ? episode[f] : 0u)
                                 & 0x7fffffffu);
        tr_rng_stream_seed(&s->main_rand, seed);
        s->main_rand.verify = 0;
        s->main_rand.calls = nullptr;
    }
    tg_cold_site[f] = 0;
    tg_fail_site[f] = 0;
}

static void fg_arch_save(const fg_reset_t &R, const fg_arch_t &A, Dev &d, int n, const int32_t *slot_of,
                         cudaStream_t st)
{
    k_arch_save<<<n, 256, 0, st>>>(d.sims, n, slot_of, R, A);
}

static void fg_arch_load(const fg_reset_t &R, const fg_arch_t &A, Dev &d, int n, const int32_t *slot_for,
                         uint8_t *bad, int seed0, int reseed, const uint32_t *episode, int bs, cudaStream_t st)
{
    k_arch_load<<<n, 256, 0, st>>>(d.sims, n, slot_for, bad, R, A);
    k_arch_seed<<<(n + bs - 1) / bs, bs, 0, st>>>(d.sims, n, slot_for, bad, seed0, reseed, episode);
}

/* Every env's copies of the per-call scratch globals (gen_full.py
 * ENV_GLOBALS), one buffer for the launch. */
static void fg_env_pool(int n, char **env_pool, size_t *env_pool_bytes)
{
    size_t *d_sz, sz = 0;
    char *pool;
    CK(led_malloc((void **)&d_sz, sizeof(size_t), "d_sz"));
    k_envsize<<<1, 1>>>(d_sz);
    CK(led_memcpy(&sz, d_sz, sizeof(size_t), cudaMemcpyDeviceToHost, "d_sz"));
    CK(led_malloc((void **)&pool, sz * (size_t)n, "pool"));
    CK(cudaMemset(pool, 0, sz * (size_t)n));
    *env_pool = pool;
    *env_pool_bytes = sz * (size_t)n;
    k_envbind<<<1, 1>>>(pool, n);
    CK(cudaDeviceSynchronize());
    printf("env scratch globals: %zu KB per env\n", sz >> 10);
}

/* Shared liquid (fp_liq.h; FP_LIQ_SHARE=0 turns it off): the reference's
 * records once, and per env its follow state. */
static void fg_liquid_setup(const Blob &bl, Dev &d, int n)
{
    if (bl.lref.empty() || (getenv("FP_LIQ_SHARE") && !atoi(getenv("FP_LIQ_SHARE"))))
        return;
    std::vector<uint64_t> off;
    size_t o = 0;
    for (int32_t st = 0; st < bl.lref_nt && o + sizeof(fp_lref_hdr_t) <= bl.lref.size(); st++) {
        fp_lref_hdr_t h;
        memcpy(&h, bl.lref.data() + o, sizeof(h));
        off.push_back(o);
        o += h.bytes;
    }
    uint8_t *buf;
    uint64_t *doff;
    CK(led_malloc((void **)&buf, bl.lref.size(), "lq.buf"));
    CK(led_memcpy(buf, bl.lref.data(), bl.lref.size(), cudaMemcpyHostToDevice, "lq.buf"));
    CK(led_malloc((void **)&doff, sizeof(uint64_t) * (off.size() + 1), "lq.off"));
    CK(led_memcpy(doff, off.data(), sizeof(uint64_t) * off.size(), cudaMemcpyHostToDevice, "lq.off"));
    d.lq.buf = buf;
    d.lq.off = doff;
    d.lq.nt = (int32_t)off.size();
    CK(led_malloc((void **)&d.lq.sync, (size_t)n, "lq.sync"));
    CK(led_malloc((void **)&d.lq.step, sizeof(int32_t) * (size_t)n, "lq.step"));
    CK(cudaMemcpyToSymbol(tg_lq, &d.lq, sizeof(d.lq)));
    printf("liquid: shared reference of %d steps (%zu KB, once)\n", d.lq.nt, bl.lref.size() >> 10);
}

static std::map<int, std::string> cold_names(const char *path)
{
    std::map<int, std::string> m;
    FILE *f = fopen(path, "r");
    char line[512];
    while (f && fgets(line, sizeof(line), f)) {
        int site;
        char name[256];
        if (sscanf(line, "%d %255s", &site, name) == 2)
            m[site] = std::string(name) + " (" + std::string(strchr(strchr(line, ' ') + 1, ' ') + 1);
    }
    if (f)
        fclose(f);
    for (auto &kv : m)
        if (!kv.second.empty() && kv.second.back() == '\n')
            kv.second.back() = ')';
    return m;
}

#ifndef FG_NO_MAIN
int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: full_gpu BLOB RESULTS|- [envs] [ticks] [seed0]\n");
        return 2;
    }
    int n = argc > 3 ? atoi(argv[3]) : 32;
    int ticks = argc > 4 ? atoi(argv[4]) : 600;
    int seed0 = argc > 5 ? atoi(argv[5]) : 1000;
    /* FP_CENSUS=1: cold sites record a hit and the env keeps running (its
     * state is no longer exact after the first one); prints the sites by
     * hits and stops after pass 1. */
    int census = getenv("FP_CENSUS") ? atoi(getenv("FP_CENSUS")) : 0;
    int devreset = getenv("FP_DEVRESET") ? atoi(getenv("FP_DEVRESET")) : -1;
    /* FP_SNAPTEST=T0: run T0 scripted ticks, save every world to the state
     * archive, restore world n-1-i's slot into world i (other addresses,
     * other tables), then run the measured ticks with world n-1-i's
     * actions from tick T0 on. Results are written in action order, so
     * full_cpu cmp checks T0 + ticks ticks of every env against the CPU. */
    int snaptest = getenv("FP_SNAPTEST") ? atoi(getenv("FP_SNAPTEST")) : 0;
    Blob bl;
    load_blob(argv[1], bl);
    int liquid_off = getenv("FP_LIQUID") && !atoi(getenv("FP_LIQUID"));
    if (liquid_off)
        blob_liquid_off(bl);
    /* FP_STARTS=B1,B2,...: other saves of the world as starts 1, 2, ...;
     * with FP_DEVRESET, FP_START=k resets every world into start k, and
     * FP_START=mix the first half into start 0 and the rest into start 1,
     * each half with its own actions and seeds from 0, results in RESULTS
     * and RESULTS.s1 (full_cpu cmp each against its scenario). */
    std::vector<Blob> xs;
    load_starts(getenv("FP_STARTS"), xs, liquid_off);
    fg_starts_stride(xs);
    const char *start_env = getenv("FP_START");
    int start_mix = start_env && !strcmp(start_env, "mix");
    int start_all = start_env && !start_mix ? atoi(start_env) : 0;
    if ((start_mix && xs.empty()) || start_all < 0 || start_all > (int)xs.size() || ((start_mix || start_all) && devreset < 0)) {
        fprintf(stderr, "FP_START needs FP_DEVRESET and FP_STARTS with that many blobs\n");
        return 2;
    }
    std::vector<int32_t> wstart(n, 0);
    int half = n / 2;
    for (int i = 0; i < n; i++)
        wstart[i] = start_mix ? (i >= half) : start_all;
    if (getenv("FP_DEBUG")) {
        const tr_tick_sim_t *hs = (const tr_tick_sim_t *)bl.sim.data();
        printf("blob: player_count %d my_player %d npc_count %d players[0].active %d off(player_count) %zu\n",
               hs->player_count, hs->world.my_player, hs->npc_count, (int)hs->players[0].active,
               offsetof(tr_tick_sim_t, player_count));
    }
    /* FP_STACK_KB: the per-thread device stack (-O0 builds keep every local
     * on it). CUDA reserves it for every resident thread of the GPU. */
    size_t stack_kb = getenv("FP_STACK_KB") ? (size_t)atoi(getenv("FP_STACK_KB")) : 32;
    size_t led_f0 = 0, led_f1 = 0, led_f2 = 0, led_tot = 0;
    CK(cudaFree(0));
    CK(cudaMemGetInfo(&led_f0, &led_tot));
    CK(cudaDeviceSetLimit(cudaLimitStackSize, stack_kb * 1024));
    CK(cudaMemGetInfo(&led_f1, &led_tot));
    led_alloc("reserved: per-thread stack (limit x every thread the card holds)", led_f0 - led_f1);
    /* FP_HEAP_MB: the device heap (tr_tick_sim_pool's pools and the tick's
     * malloc calls). A NULL from malloc changes the tick's path. */
    /* The side pools a world makes come to about 130 KB: the heap is sized
     * from the world count unless FP_HEAP_MB says otherwise. */
    size_t heap_mb = getenv("FP_HEAP_MB") ? (size_t)atoi(getenv("FP_HEAP_MB")) : 64 + ((size_t)n * 192 >> 10);
    CK(cudaDeviceSetLimit(cudaLimitMallocHeapSize, heap_mb << 20));
    led_alloc("reserved: device malloc heap (FP_HEAP_MB)", heap_mb << 20);
    (void)led_f2;
    Dev d;
    int32_t *d_done, *d_rc, *d_cold, *d_fail, *d_limit;
    CK(led_malloc((void **)&d_done, sizeof(int32_t) * n, "d_done"));
    CK(led_malloc((void **)&d_rc, sizeof(int32_t) * n, "d_rc"));
    CK(led_malloc((void **)&d_cold, sizeof(int32_t) * n, "d_cold"));
    CK(led_malloc((void **)&d_fail, sizeof(int32_t) * n, "d_fail"));
    CK(led_malloc((void **)&d_limit, sizeof(int32_t) * n, "d_limit"));
    CK(cudaMemcpyToSymbol(tg_cold_site, &d_cold, sizeof(d_cold)));
    CK(cudaMemcpyToSymbol(tg_fail_site, &d_fail, sizeof(d_fail)));
    std::vector<int32_t> done(n), rc(n), cold(n), fail(n);
    CK(cudaMemcpyToSymbol(tg_census_on, &census, sizeof(census)));

    char *env_pool = nullptr;
    size_t env_pool_bytes = 0;
    fg_env_pool(n, &env_pool, &env_pool_bytes);
    fg_liquid_setup(bl, d, n);
#ifdef TG_FPROF_ON
    unsigned long long *fp_dev;
    size_t fp_bytes = sizeof(unsigned long long) * 2 * TG_FPROF_N * (size_t)n;
    CK(led_malloc((void **)&fp_dev, fp_bytes, "fprof"));
    CK(cudaMemset(fp_dev, 0, fp_bytes));
    CK(cudaMemcpyToSymbol(tg_fp, &fp_dev, sizeof(fp_dev)));
    CK(cudaMemcpyToSymbol(tg_fp_n, &n, sizeof(n)));
#endif
#ifdef TG_TPROF
    unsigned long long *tp_dev;
    size_t tp_bytes = sizeof(unsigned long long) * 2 * TG_TPROF_SLOTS * (size_t)n;
    CK(led_malloc((void **)&tp_dev, tp_bytes, "tprof"));
    CK(cudaMemset(tp_dev, 0, tp_bytes));
    CK(cudaMemcpyToSymbol(tg_tp, &tp_dev, sizeof(tp_dev)));
#endif
    unsigned long long blob_mask = 0;
    for (auto &pl : bl.pools)
        blob_mask |= 1ull << pl.first;
    for (int pass = 1; pass <= 2; pass++) {
        if (pass == 2) {
            k_free_pools<<<(n + 31) / 32, 32>>>(d.sims, n, blob_mask);
            CK(cudaDeviceSynchronize());
        }
        g_phase = pass == 1 ? "pass1 upload" : "pass2 upload";
        upload(bl, n, seed0, d);
        g_phase = pass == 1 ? "pass1 run" : "pass2 run";
        if (pass == 1) {
            size_t fr = 0, tot = 0;
            CK(cudaMemGetInfo(&fr, &tot));
            printf("device memory after upload: %zu MB used of %zu MB (heap %zu MB, stack %zu KB per thread reserved)\n",
                   (tot - fr) >> 20, tot >> 20, heap_mb, stack_kb);
            if (led_on())
                printf("LEDGER context before any allocation %zu MB; used after upload %zu MB\n",
                       (tot - led_f0) >> 20, (tot - fr) >> 20);
        }
        CK(cudaMemset(d_cold, 0, sizeof(int32_t) * n));
        CK(cudaMemset(d_fail, 0, sizeof(int32_t) * n));
        /* Envs per block (one warp): fewer than 32 spreads the envs over more
         * SMs and leaves fewer divergent envs per warp. 4 measured best at
         * 2,560 worlds (77,097 world-ticks/s against 68,590 at 16; 2 makes
         * more warps than the registers let an SM hold). */
        int bs = getenv("FP_BS") ? atoi(getenv("FP_BS")) : 4;
        /* Scratch globals start from zero every pass: an env that went
         * cold mid-tick leaves them mid-call (a worldgen attach, say). */
        CK(cudaMemset(env_pool, 0, env_pool_bytes));
        /* Every env starts on the shared liquid reference, no tile changed. */
        CK(cudaMemset(d.lq_dirty, 0, (size_t)n));
        if (d.lq.sync) {
            CK(cudaMemset(d.lq.sync, 1, (size_t)n));
            CK(cudaMemset(d.lq.step, 0, sizeof(int32_t) * (size_t)n));
        }
        k_seed<<<(n + bs - 1) / bs, bs>>>(d.sims, n, seed0, getenv("FP_SCENE_CACHE") ? atoi(getenv("FP_SCENE_CACHE")) : 1);
        CK(cudaGetLastError());
        if (devreset >= 0) {
            /* FP_DEVRESET=N: run N scripted ticks, then put every env back
             * with the device reset (fg_reset_launch) before the measured
             * run, so the parity check covers the training env's reset. */
            if (devreset > 0) {
                const int32_t *no_src = nullptr;
                CK(cudaMemcpyToSymbol(tg_act_src, &no_src, sizeof(no_src)));
                k_run<<<(n + bs - 1) / bs, bs>>>(d.sims, n, devreset, nullptr, d_done, d_rc);
                CK(cudaGetLastError());
                CK(cudaDeviceSynchronize());
            }
            fg_reset_t R = fg_reset_setup(bl, d, n, getenv("FP_SCENE_CACHE") ? atoi(getenv("FP_SCENE_CACHE")) : 1);
            if (!xs.empty()) {
                static int32_t *d_start, *d_act;
                static fg_reset_t Rs; /* pass 1's start templates */
                if (!d_start) {
                    fg_starts_setup(bl, d, R, xs);
                    Rs = R;
                    CK(cudaMalloc((void **)&d_start, sizeof(int32_t) * n));
                    CK(cudaMalloc((void **)&d_act, sizeof(int32_t) * n));
                    std::vector<int32_t> act(n);
                    for (int i = 0; i < n; i++)
                        act[i] = start_mix && i >= half ? i - half : i;
                    CK(cudaMemcpy(d_act, act.data(), sizeof(int32_t) * n, cudaMemcpyHostToDevice));
                } else {
                    R.nstarts = Rs.nstarts;
                    R.srel = Rs.srel;
                    for (int k = 0; k < FG_MAX_STARTS; k++) {
                        R.sim0x[k] = Rs.sim0x[k];
                        R.ck0x[k] = Rs.ck0x[k];
                        R.priv0x[k] = Rs.priv0x[k];
                        R.pool0x[k] = Rs.pool0x[k];
                    }
                }
                CK(cudaMemcpy(d_start, wstart.data(), sizeof(int32_t) * n, cudaMemcpyHostToDevice));
                CK(cudaMemcpyToSymbol(tg_start_of, &d_start, sizeof(d_start)));
                CK(cudaMemcpyToSymbol(tg_act_src, &d_act, sizeof(d_act)));
            }
            uint8_t *need;
            CK(cudaMalloc((void **)&need, (size_t)n));
            CK(cudaMemset(need, 1, (size_t)n));
            fg_reset_launch(R, d, n, need, seed0, 0, nullptr, bs, 0);
            CK(cudaGetLastError());
            CK(cudaDeviceSynchronize());
            CK(cudaFree(need));
            if (pass == 1)
                printf("device reset: every env reset after %d scripted ticks\n", devreset);
        }
        if (snaptest > 0) {
            const int32_t *no_src = nullptr;
            int zero = 0;
            CK(cudaMemcpyToSymbol(tg_act_src, &no_src, sizeof(no_src)));
            CK(cudaMemcpyToSymbol(tg_tick0, &zero, sizeof(zero)));
            k_run<<<(n + bs - 1) / bs, bs>>>(d.sims, n, snaptest, nullptr, d_done, d_rc);
            CK(cudaGetLastError());
            CK(cudaDeviceSynchronize());
            fg_reset_t R = fg_reset_setup(bl, d, n, getenv("FP_SCENE_CACHE") ? atoi(getenv("FP_SCENE_CACHE")) : 1);
            fg_arch_t A = fg_arch_setup(R, n);
            std::vector<int32_t> self(n), rev(n);
            /* FP_SNAPMAP=id restores every world from its own slot (the
             * copy without moving pointers between worlds). */
            int snap_id = getenv("FP_SNAPMAP") && !strcmp(getenv("FP_SNAPMAP"), "id");
            for (int i = 0; i < n; i++) {
                self[i] = i;
                rev[i] = snap_id ? i : n - 1 - i;
            }
            int32_t *d_self, *d_rev;
            uint8_t *bad;
            CK(cudaMalloc((void **)&d_self, sizeof(int32_t) * n));
            CK(cudaMalloc((void **)&d_rev, sizeof(int32_t) * n));
            CK(cudaMalloc((void **)&bad, (size_t)n));
            CK(cudaMemset(bad, 0, (size_t)n));
            CK(cudaMemcpy(d_self, self.data(), sizeof(int32_t) * n, cudaMemcpyHostToDevice));
            CK(cudaMemcpy(d_rev, rev.data(), sizeof(int32_t) * n, cudaMemcpyHostToDevice));
            fg_arch_save(R, A, d, n, d_self, 0);
            CK(cudaGetLastError());
            CK(cudaDeviceSynchronize());
            fg_arch_load(R, A, d, n, d_rev, bad, seed0, 0, nullptr, bs, 0);
            CK(cudaGetLastError());
            CK(cudaDeviceSynchronize());
            std::vector<uint8_t> hb(n);
            std::vector<fg_slot_hdr_t> hh(n);
            CK(cudaMemcpy(hb.data(), bad, (size_t)n, cudaMemcpyDeviceToHost));
            CK(cudaMemcpy(hh.data(), A.hdr, sizeof(fg_slot_hdr_t) * n, cudaMemcpyDeviceToHost));
            int nbad = 0, nheap = 0;
            for (int i = 0; i < n; i++) {
                nbad += hb[i] || !hh[i].ok;
                nheap = std::max(nheap, hh[i].nheap);
            }
            if (nbad) {
                printf("SNAPTEST: %d worlds not saved or restored\n", nbad);
                return 3;
            }
            CK(cudaMemcpyToSymbol(tg_act_src, &d_rev, sizeof(d_rev)));
            CK(cudaMemcpyToSymbol(tg_tick0, &snaptest, sizeof(snaptest)));
            if (pass == 1)
                printf("snaptest: %d worlds saved after %d ticks and restored reversed (slot %zu KB, up to %d heap "
                       "pools)\n", n, snaptest, A.slot_bytes >> 10, nheap);
            CK(cudaFree(A.buf));
            CK(cudaFree(A.hdr));
        }
        std::vector<uint8_t> sim_pristine;
        for (auto &sp : d.sim_shared) {
            size_t o = sim_pristine.size();
            sim_pristine.resize(o + sp.second - sp.first);
            CK(led_memcpy(sim_pristine.data() + o, (uint8_t *)d.simp[0] + sp.first, sp.second - sp.first,
                          cudaMemcpyDeviceToHost, "shared sim pieces (pristine copy)"));
        }
        if (pass == 2)
            CK(led_memcpy(d_limit, done.data(), sizeof(int32_t) * n, cudaMemcpyHostToDevice, "d_limit"));
        cudaEvent_t e0, e1;
        cudaEventCreate(&e0);
        cudaEventCreate(&e1);
        cudaEventRecord(e0);
        k_run<<<(n + bs - 1) / bs, bs>>>(d.sims, n, ticks, pass == 2 ? d_limit : nullptr, d_done, d_rc);
        CK(cudaGetLastError());
        cudaEventRecord(e1);
        CK(cudaDeviceSynchronize());
        float ms = 0;
        cudaEventElapsedTime(&ms, e0, e1);
        if (d.lq.sync) {
            std::vector<uint8_t> sy(n);
            std::vector<int32_t> st(n);
            CK(led_memcpy(sy.data(), d.lq.sync, (size_t)n, cudaMemcpyDeviceToHost, "lq.sync"));
            CK(led_memcpy(st.data(), d.lq.step, sizeof(int32_t) * (size_t)n, cudaMemcpyDeviceToHost, "lq.step"));
            k_lq_final<<<(n + bs - 1) / bs, bs>>>(d.sims, n);
            CK(cudaDeviceSynchronize());
            if (pass == 1) {
                long fol = 0, steps = 0;
                for (int i = 0; i < n; i++) {
                    fol += sy[i];
                    steps += st[i];
                }
                printf("liquid: %ld of %d envs still follow the reference; %.1f steps applied per env\n", fol, n,
                       (double)steps / n);
            }
        }
        {
            /* Fail closed: a changed byte in a shared sim granule. */
            size_t o = 0;
            for (auto &sp : d.sim_shared) {
                std::vector<uint8_t> now(sp.second - sp.first);
                CK(led_memcpy(now.data(), (uint8_t *)d.simp[0] + sp.first, now.size(), cudaMemcpyDeviceToHost, "(uint8_t *)d.simp[0] + sp.first"));
                if (memcmp(now.data(), sim_pristine.data() + o, now.size()) != 0) {
                    size_t k = 0;
                    while (now[k] == sim_pristine[o + k])
                        k++;
                    printf("SHARED SIM CHANGED at sim offset %zu: results invalid\n", sp.first + k);
                    return 3;
                }
                o += now.size();
            }
        }
        if (d.shared) {
            /* Fail closed: a write to the shared tree (a page outside the
             * exported write set) would leak between envs. */
            std::vector<uint8_t> now(bl.arena.size());
            CK(led_memcpy(now.data(), d.shared, now.size(), cudaMemcpyDeviceToHost, "d.shared"));
            if (memcmp(now.data(), d.shared_pristine.data(), now.size()) != 0) {
                size_t k = 0;
                while (now[k] == d.shared_pristine[k])
                    k++;
                printf("SHARED TREE WRITTEN at arena offset %zu (page %zu): results invalid\n", k, k >> 12);
                return 3;
            }
        }
        if (fg_starts_check(stdout))
            return 3;
        if (pass == 1) {
            CK(led_memcpy(done.data(), d_done, sizeof(int32_t) * n, cudaMemcpyDeviceToHost, "d_done"));
            CK(led_memcpy(rc.data(), d_rc, sizeof(int32_t) * n, cudaMemcpyDeviceToHost, "d_rc"));
            CK(led_memcpy(cold.data(), d_cold, sizeof(int32_t) * n, cudaMemcpyDeviceToHost, "d_cold"));
            CK(led_memcpy(fail.data(), d_fail, sizeof(int32_t) * n, cudaMemcpyDeviceToHost, "d_fail"));
            long total = 0;
            for (int i = 0; i < n; i++)
                total += done[i];
            printf("pass 1: %d envs, %ld env-ticks in %.1f ms (%.0f env-ticks/s)\n", n, total, ms,
                   total / (ms / 1000.0));
            std::map<int, int> cold_count, fail_count;
            int ran_all = 0;
            for (int i = 0; i < n; i++) {
                if (cold[i])
                    cold_count[cold[i]]++;
                else if (rc[i])
                    fail_count[fail[i]]++;
                else
                    ran_all++;
            }
            auto names = cold_names(argc > 6 ? argv[6] : "gen/cold_sites.txt");
            printf("ran all %d ticks: %d envs\n", ticks, ran_all);
            for (auto &kv : cold_count)
                printf("cold %5d envs  site %d %s\n", kv.second, kv.first, names[kv.first].c_str());
            for (auto &kv : fail_count)
                printf("fail %5d envs  site %d (unit %d line %d)\n", kv.second, kv.first, kv.first / 100000,
                       kv.first % 100000);
            if (census > 1) {
                int dbg[8];
                CK(cudaMemcpyFromSymbol(dbg, tg_dbg, sizeof(dbg)));
                printf("device env0 at start: player_count %d my_player %d player_update_full %d off %d\n",
                       dbg[0], dbg[1], dbg[2], dbg[3]);
                printf("device env0 at stop: player_count %d my_player %d rc %d active %d\n", dbg[4], dbg[5],
                       dbg[6], dbg[7]);
            }
            if (census) {
                std::vector<unsigned> keys(TG_CENSUS_CAP);
                std::vector<unsigned long long> hits(TG_CENSUS_CAP);
                CK(cudaMemcpyFromSymbol(keys.data(), tg_census_key, sizeof(unsigned) * TG_CENSUS_CAP));
                CK(cudaMemcpyFromSymbol(hits.data(), tg_census_hits, sizeof(unsigned long long) * TG_CENSUS_CAP));
                std::vector<std::pair<unsigned long long, unsigned>> v;
                for (int k = 0; k < TG_CENSUS_CAP; k++)
                    if (keys[k])
                        v.push_back({hits[k], keys[k]});
                std::sort(v.rbegin(), v.rend());
                printf("census: %zu cold sites hit\n", v.size());
                for (auto &e : v)
                    printf("census %10llu  %s\n", e.first, names[(int)e.second].c_str());
                return 0;
            }
#ifdef TG_TPROF
            {
                /* Cycles per phase over all worlds, as a share of the whole tick. */
                static const char *names[TG_TPROF_SLOTS] = {
                    "load", "apply", "player", "spawn", "npc", "gore", "projectile", "item", "dust", "popup",
                    "time", "world", "invasion", "inworld_other", "store", "digest", "digest_tiles",
                    "digest_sections", "digest_pack", "digest_hash", "liquid", "count_tiles", "plant_alch",
                    "overground", "underground", "sqframe", "tileframe", "grow_vines", "grow_cactus",
                    "infection", "grass_growth", "dirty_chunks", "slots_spliced", "retain_init", "TICK", "action"};
                std::vector<unsigned long long> h(2 * TG_TPROF_SLOTS * (size_t)n);
                CK(led_memcpy(h.data(), tp_dev, tp_bytes, cudaMemcpyDeviceToHost, "tprof"));
                std::vector<double> tot(TG_TPROF_SLOTS, 0.0);
                for (int i = 0; i < n; i++)
                    for (int k = 0; k < TG_TPROF_SLOTS; k++)
                        tot[k] += (double)h[((size_t)i * TG_TPROF_SLOTS + k) * 2 + 1];
                for (int k = 0; k < TG_TPROF_SLOTS; k++)
                    if (tot[k] > 0)
                        printf("tprof %-16s %6.2f%%  %.0f cycles per world-tick\n", names[k],
                               100.0 * tot[k] / tot[TPROF_N], tot[k] / (double)total);
            }
#endif
#ifdef TG_FPROF_ON
            {
                /* Inclusive cycles per timed function over all worlds, per
                 * world-tick (gen/fprof_names.txt names the ids). */
                std::vector<unsigned long long> h(2 * TG_FPROF_N * (size_t)n);
                std::vector<std::pair<double, int>> v;
                std::vector<double> calls(TG_FPROF_N, 0.0);
                std::vector<std::string> nm(TG_FPROF_N);
                CK(led_memcpy(h.data(), fp_dev, fp_bytes, cudaMemcpyDeviceToHost, "fprof"));
                FILE *nf = fopen("gen/fprof_names.txt", "r");
                char line[512];
                while (nf && fgets(line, sizeof(line), nf)) {
                    int id;
                    char name[480];
                    if (sscanf(line, "%d %479s", &id, name) == 2 && id >= 0 && id < TG_FPROF_N)
                        nm[id] = name;
                }
                if (nf)
                    fclose(nf);
                for (int k = 0; k < TG_FPROF_N; k++) {
                    double c = 0;
                    for (int i = 0; i < n; i++) {
                        c += (double)h[((size_t)i * TG_FPROF_N + k) * 2];
                        calls[k] += (double)h[((size_t)i * TG_FPROF_N + k) * 2 + 1];
                    }
                    if (c > 0)
                        v.push_back({c, k});
                }
                std::sort(v.rbegin(), v.rend());
                for (size_t j = 0; j < v.size() && j < 60; j++)
                    printf("fprof %12.0f cycles/world-tick %8.2f calls/world-tick  %s\n", v[j].first / (double)total,
                           calls[v[j].second] / (double)total, nm[v[j].second].c_str());
            }
#endif
            /* RESULTS "-": timing only, no replay and no results file. */
            if (!strcmp(argv[2], "-"))
                return 0;
        }
    }
    /* Pass 2 results: sims and world hashes. FP_START=mix: one file per
     * half (seeds and actions from its first world). */
    g_phase = "results";
    std::vector<uint8_t> sim(sizeof(tr_tick_sim_t));
    std::vector<int32_t> done2(n), cold2(n);
    CK(led_memcpy(done2.data(), d_done, sizeof(int32_t) * n, cudaMemcpyDeviceToHost, "d_done"));
    CK(led_memcpy(cold2.data(), d_cold, sizeof(int32_t) * n, cudaMemcpyDeviceToHost, "d_cold"));
    int replay_bad = 0;
    std::vector<uint32_t> tiles_used(n);
    std::vector<uint64_t> heap_used(n);
    FILE *f = nullptr;
    std::string res1 = std::string(argv[2]) + ".s1";
    for (int j = 0; j < n; j++) {
        if (j == 0 || (start_mix && j == half)) {
            if (f)
                fclose(f);
            int lo = j, cnt = start_mix ? (j == 0 ? half : n - half) : n;
            f = fopen(j == 0 ? argv[2] : res1.c_str(), "wb");
            int32_t hdr[4] = {cnt, ticks, seed0 + lo, (int32_t)sizeof(tr_tick_sim_t)};
            fwrite(hdr, sizeof(hdr), 1, f);
        }
        int snap_id = getenv("FP_SNAPMAP") && !strcmp(getenv("FP_SNAPMAP"), "id");
        int i = snaptest > 0 && !snap_id ? n - 1 - j : j; /* the world holding env j's run */
        fp_result_t r;
        memset(&r, 0, sizeof(r));
        r.ticks = done[i] + std::max(snaptest, 0);
        r.stop_rc = rc[i];
        r.cold_site = cold[i];
        r.fail_site = fail[i];
        if (done2[i] != done[i] || cold2[i])
            replay_bad++;
        /* The env's world: the base with its changed tiles applied. */
        r.world_hash = world_hash(bl, d, i, &tiles_used[i]);
        CK(led_memcpy(sim.data(), d.simp[i], sim.size(), cudaMemcpyDeviceToHost, "d.simp[i]"));
        fwrite(&r, sizeof(r), 1, f);
        fwrite(sim.data(), 1, sim.size(), f);
        /* The env's side pools (device heap memory: copied by a kernel). */
        const tr_tick_sim_t *hs = (const tr_tick_sim_t *)sim.data();
        int32_t np = 0;
        for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++) {
            np += hs->pool_ptr[k] != nullptr;
            if (hs->pool_ptr[k] && !((blob_mask >> k) & 1ull))
                heap_used[i] += hs->pool_size[k];
        }
        if (i == 0) {
            printf("heap: env 0 pools made on the device (id:KB):");
            for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++)
                if (hs->pool_ptr[k] && !((blob_mask >> k) & 1ull))
                    printf(" %d:%llu", k, (unsigned long long)(hs->pool_size[k] >> 10));
            printf("\n");
        }
        fwrite(&np, sizeof(np), 1, f);
        for (int32_t k = 0; k < TR_TICK_SIM_POOL_IDS; k++) {
            if (!hs->pool_ptr[k])
                continue;
            uint64_t sz = hs->pool_size[k];
            uint8_t *stage;
            std::vector<uint8_t> hp(sz);
            CK(led_malloc((void **)&stage, sz, "stage"));
            k_copy<<<64, 256>>>(stage, (const uint8_t *)hs->pool_ptr[k], sz);
            CK(led_memcpy(hp.data(), stage, sz, cudaMemcpyDeviceToHost, "stage"));
            CK(cudaFree(stage));
            for (size_t q = 0; q + 8 <= sz; q += 8) {
                uint64_t v;
                memcpy(&v, hp.data() + q, 8);
                if (wstart[i] > 0) {
                    const fg_start_t &S = g_starts[wstart[i]];
                    Reloc r = S.rel;
                    r.d_ck = d.relocs[i].d_ck;
                    r.d_sim = d.relocs[i].d_sim;
                    r.d_priv = d.relocs[i].d_priv;
                    v = unreloc_word(r, v, S.bl->arena.size(), S.bl->bin.size(), S.pdst, S.priv_bytes);
                } else {
                    v = unreloc_word(d.relocs[i], v, bl.arena.size(), bl.bin.size(), g_pdst, g_priv_bytes);
                }
                memcpy(hp.data() + q, &v, 8);
            }
            fwrite(&k, sizeof(k), 1, f);
            fwrite(&sz, sizeof(sz), 1, f);
            fwrite(hp.data(), 1, sz, f);
        }
    }
    fclose(f);
    printf("pass 2: wrote %s (%d envs replayed differently)\n", argv[2], replay_bad);
    {
        uint64_t sum = 0;
        uint32_t mx = 0;
        for (int i = 0; i < n; i++) {
            sum += tiles_used[i];
            mx = std::max(mx, tiles_used[i]);
        }
        printf("tiles: in 64-tile strips per env max %u\n", *std::max_element(g_strips.begin(), g_strips.end()));
        printf("tiles: changed or addressed per env mean %.0f, max %u (table %u slots)\n", (double)sum / n, mx,
               d.tile_cap);
        printf("heap: side pools per env max %llu KB\n",
               (unsigned long long)(*std::max_element(heap_used.begin(), heap_used.end()) >> 10));
    }
    led_print(n);
    return 0;
}
#endif /* FG_NO_MAIN */
