/* merge_lbc.c: Streaming LBC1 dataset merger (replaces csrc/nn/scripts/merge_lbc.py).
 * Handles multi-GB LBC1 trajectory files with constant 16 MB RAM.
 *
 * Usage: merge_lbc --out OUT.lbc IN1.lbc [IN2.lbc ...]
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    char magic[4];
    uint32_t version;
    uint32_t num_eps;
    uint32_t obs_dim;
    uint32_t num_atns;
    uint32_t act_sizes[8];
    uint32_t pad;
    uint64_t total_frames;
} lbc1_hdr_t;

typedef struct {
    const char *path;
    lbc1_hdr_t hdr;
    int64_t *offs;
    uint64_t obs_off;
    uint64_t obs_bytes;
    uint64_t act_off;
    uint64_t act_bytes;
} lbc1_meta_t;

static void die(const char *msg)
{
    fprintf(stderr, "merge_lbc: %s\n", msg);
    exit(1);
}

static void read_meta(const char *path, lbc1_meta_t *m)
{
    memset(m, 0, sizeof(*m));
    m->path = path;
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "merge_lbc: cannot open %s: %s\n", path, strerror(errno));
        exit(1);
    }
    if (fread(&m->hdr, 1, sizeof(m->hdr), f) != sizeof(m->hdr))
        die("truncated LBC1 header");
    if (memcmp(m->hdr.magic, "LBC1", 4) != 0 || m->hdr.version != 1u)
        die("bad LBC1 magic or version");
    size_t noffs = (size_t)m->hdr.num_eps + 1;
    m->offs = malloc(noffs * sizeof(int64_t));
    if (!m->offs) die("out of memory");
    if (fread(m->offs, sizeof(int64_t), noffs, f) != noffs)
        die("truncated LBC1 episode offsets");
    if ((uint64_t)m->offs[m->hdr.num_eps] != m->hdr.total_frames)
        die("offset end != total_frames");
    fclose(f);
    m->obs_off = (uint64_t)sizeof(lbc1_hdr_t) + (uint64_t)noffs * 8ULL;
    m->obs_bytes = m->hdr.total_frames * (uint64_t)m->hdr.obs_dim * 4ULL;
    m->act_off = m->obs_off + m->obs_bytes;
    m->act_bytes = m->hdr.total_frames * (uint64_t)m->hdr.num_atns;
}

static void copy_range(const char *src_path, uint64_t offset, uint64_t nbytes, FILE *dst, unsigned char *buf, size_t bsz)
{
    FILE *sf = fopen(src_path, "rb");
    if (!sf) die("cannot reopen input");
    if (fseeko(sf, (off_t)offset, SEEK_SET) != 0) die("fseeko");
    uint64_t rem = nbytes;
    while (rem > 0) {
        size_t chunk = rem < (uint64_t)bsz ? (size_t)rem : bsz;
        size_t got = fread(buf, 1, chunk, sf);
        if (got != chunk) die("unexpected EOF while streaming LBC1");
        if (fwrite(buf, 1, got, dst) != got) die("fwrite failed");
        rem -= (uint64_t)got;
    }
    fclose(sf);
}

int main(int argc, char **argv)
{
    const char *out_path = NULL;
    const char **inputs = malloc((size_t)argc * sizeof(char *));
    int nin = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (argv[i][0] != '-') {
            inputs[nin++] = argv[i];
        } else {
            fprintf(stderr, "usage: merge_lbc --out OUT.lbc IN1.lbc [IN2.lbc ...]\n");
            return 2;
        }
    }
    if (!out_path || nin < 1) {
        fprintf(stderr, "usage: merge_lbc --out OUT.lbc IN1.lbc [IN2.lbc ...]\n");
        return 2;
    }

    lbc1_meta_t *metas = calloc((size_t)nin, sizeof(lbc1_meta_t));
    for (int i = 0; i < nin; i++) read_meta(inputs[i], &metas[i]);

    const lbc1_hdr_t *ref = &metas[0].hdr;
    uint32_t total_eps = 0;
    uint64_t total_frames = 0;
    for (int i = 0; i < nin; i++) {
        const lbc1_hdr_t *h = &metas[i].hdr;
        if (h->obs_dim != ref->obs_dim || h->num_atns != ref->num_atns ||
            memcmp(h->act_sizes, ref->act_sizes, sizeof(h->act_sizes)) != 0)
            die("header mismatch between input LBC1 files");
        total_eps += h->num_eps;
        total_frames += h->total_frames;
    }

    int64_t *merged_offs = malloc(((size_t)total_eps + 1) * sizeof(int64_t));
    if (!merged_offs) die("out of memory");
    merged_offs[0] = 0;
    size_t idx = 1;
    int64_t base = 0;
    for (int i = 0; i < nin; i++) {
        for (uint32_t e = 1; e <= metas[i].hdr.num_eps; e++)
            merged_offs[idx++] = base + metas[i].offs[e];
        base += (int64_t)metas[i].hdr.total_frames;
    }

    char tmp_path[1024];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%ld", out_path, (long)getpid());
    FILE *out = fopen(tmp_path, "wb");
    if (!out) {
        fprintf(stderr, "merge_lbc: cannot create %s: %s\n", tmp_path, strerror(errno));
        return 1;
    }
    lbc1_hdr_t oh = *ref;
    oh.num_eps = total_eps;
    oh.pad = 0;
    oh.total_frames = total_frames;
    if (fwrite(&oh, 1, sizeof(oh), out) != sizeof(oh)) die("write header");
    if (fwrite(merged_offs, sizeof(int64_t), (size_t)total_eps + 1, out) != (size_t)total_eps + 1)
        die("write offsets");

    size_t bsz = 16u * 1024u * 1024u;
    unsigned char *buf = malloc(bsz);
    if (!buf) die("out of memory");
    for (int i = 0; i < nin; i++)
        copy_range(metas[i].path, metas[i].obs_off, metas[i].obs_bytes, out, buf, bsz);
    for (int i = 0; i < nin; i++)
        copy_range(metas[i].path, metas[i].act_off, metas[i].act_bytes, out, buf, bsz);

    off_t sz = ftello(out);
    if (fclose(out) != 0) die("fclose");
    if (rename(tmp_path, out_path) != 0) die("rename");

    printf("[merge_lbc] wrote %s: inputs=%d eps=%u frames=%llu size_mb=%.1f\n",
           out_path, nin, total_eps, (unsigned long long)total_frames, (double)sz / (1024.0 * 1024.0));

    free(buf);
    free(merged_offs);
    for (int i = 0; i < nin; i++) free(metas[i].offs);
    free(metas);
    free(inputs);
    return 0;
}
