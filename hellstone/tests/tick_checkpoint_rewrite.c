#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "terraria/tick_checkpoint.h"

#define FIXTURE_ROOT "/home/infatoshi/dev/luminite/out/cs/tick/selftest-tick_codec"
#define ARENA_BYTES ((size_t)3 * 1024 * 1024 * 1024)

static const char *const k_letters[] = { "a", "b", "c", "d" };

static int mkdir_p(const char *path)
{
    char tmp[4096];
    size_t i;
    size_t n = strlen(path);
    if (n >= sizeof(tmp)) return -1;
    memcpy(tmp, path, n + 1);
    for (i = 1; i < n; i++) {
        if (tmp[i] == '/') {
            tmp[i] = 0;
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
            tmp[i] = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

static int read_all(const char *path, uint8_t **out, size_t *n)
{
    FILE *f = fopen(path, "rb");
    long sz;
    uint8_t *buf;
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(f);
        return -1;
    }
    if ((size_t)sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    buf[sz] = 0;
    *out = buf;
    *n = (size_t)sz;
    return 0;
}

static int cmp_file(const char *want_path, const char *got_path, const char *label,
                    char *mismatch, size_t cap)
{
    uint8_t *a = NULL, *b = NULL;
    size_t na = 0, nb = 0;
    size_t i;
    if (read_all(want_path, &a, &na) != 0) {
        snprintf(mismatch, cap, "cannot read expected %s", label);
        return -1;
    }
    if (read_all(got_path, &b, &nb) != 0) {
        snprintf(mismatch, cap, "cannot read actual %s", label);
        free(a);
        return -1;
    }
    if (na != nb) {
        snprintf(mismatch, cap, "%s size expected %zu actual %zu", label, na, nb);
        free(a);
        free(b);
        return -1;
    }
    for (i = 0; i < na; i++) {
        if (a[i] != b[i]) {
            snprintf(mismatch, cap, "%s first byte mismatch at %zu expected 0x%02x actual 0x%02x",
                     label, i, a[i], b[i]);
            free(a);
            free(b);
            return -1;
        }
    }
    free(a);
    free(b);
    return 0;
}

static int cmp_tree(const char *want_dir, const char *got_dir, char *mismatch, size_t cap)
{
    static const char *const files[] = {
        "manifest.json",
        "sections/identity.json",
        "sections/world_globals.bin",
        "sections/generation_globals.bin",
        "sections/structures.bin",
        "sections/collections.bin",
        "sections/work.bin",
        "sections/random.bin"
    };
    size_t i;
    for (i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        char want[4096];
        char got[4096];
        int n1 = snprintf(want, sizeof(want), "%s/%s", want_dir, files[i]);
        int n2 = snprintf(got, sizeof(got), "%s/%s", got_dir, files[i]);
        if (n1 < 0 || n2 < 0 || (size_t)n1 >= sizeof(want) || (size_t)n2 >= sizeof(got)) {
            snprintf(mismatch, cap, "path too long");
            return -1;
        }
        if (cmp_file(want, got, files[i], mismatch, cap) != 0)
            return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *out_root = NULL;
    void *mem;
    tr_ck_arena_t arena;
    char err[1024];
    char mismatch[1024];
    int i;
    int rewritten = 0;
    size_t values = 0;
    int32_t fields = 0;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out_root = argv[++i];
            continue;
        }
        fprintf(stderr, "unknown argument %s\n", argv[i]);
        return 2;
    }
    if (!out_root) {
        fprintf(stderr, "usage: tick_checkpoint_rewrite --out DIR\n");
        return 2;
    }
    if (mkdir_p(out_root) != 0) {
        fprintf(stderr, "cannot create %s\n", out_root);
        return 1;
    }
    mem = malloc(ARENA_BYTES);
    if (!mem) {
        fprintf(stderr, "FAIL arena malloc\n");
        return 1;
    }
    for (i = 0; i < 4; i++) {
        char src[4096];
        char dest[4096];
        tr_tick_checkpoint_t ck;
        int rc;
        snprintf(src, sizeof(src), "%s/%s", FIXTURE_ROOT, k_letters[i]);
        snprintf(dest, sizeof(dest), "%s/%s", out_root, k_letters[i]);
        tr_ck_arena_init(&arena, mem, ARENA_BYTES);
        tr_tick_checkpoint_init(&ck);
        err[0] = 0;
        rc = tr_tick_checkpoint_load(src, &arena, &ck, err, sizeof(err));
        if (rc != TR_CK_OK) {
            fprintf(stderr, "FAIL load %s rc=%d %s\n", k_letters[i], rc, err);
            tr_tick_checkpoint_release(&ck);
            free(mem);
            return 1;
        }
        fields = ck.field_count;
        values = ck.value_count;
        rc = tr_tick_checkpoint_rewrite(&ck, dest, &arena, err, sizeof(err));
        if (rc != TR_CK_OK) {
            fprintf(stderr, "FAIL rewrite %s rc=%d %s\n", k_letters[i], rc, err);
            tr_tick_checkpoint_release(&ck);
            free(mem);
            return 1;
        }
        mismatch[0] = 0;
        if (cmp_tree(src, dest, mismatch, sizeof(mismatch)) != 0) {
            fprintf(stderr, "FAIL rewrite identity %s %s\n", k_letters[i], mismatch);
            tr_tick_checkpoint_release(&ck);
            free(mem);
            return 1;
        }
        printf("PASS rewrite %s fields=%d values=%zu\n", k_letters[i], ck.field_count, ck.value_count);
        tr_tick_checkpoint_release(&ck);
        rewritten++;
    }
    free(mem);
    printf("PASS tick-rewrite-check checkpoints=%d fields=%d values=%zu\n",
           rewritten, fields, values);
    return 0;
}
