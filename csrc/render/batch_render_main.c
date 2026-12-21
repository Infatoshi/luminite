/*
 * batch_render_main.c: Standalone driver for Luminite's two parallel modes:
 *   1. Fused batched CUDA sprite renderer (default): steps B live Terraria
 *      worlds in parallel via libluminite_env.so, packs [B, ...] contiguous
 *      scenes across CPU threads, uploads in one H2D memcpy, runs one fused
 *      CUDA render kernel into [B, H, W, 4] RGBA8 + [B, 3, H, W] NCHW GPU
 *      tensors, prints exact timing breakdown, and optionally writes a grid PNG.
 *   2. Symbolic Puffer benchmark (--puffer-bench): steps the exact same B live
 *      worlds with zero pixel rendering to measure raw symbolic Puffer-mode SPS.
 */
#define _POSIX_C_SOURCE 200809L

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "terraria/mt_env.h"
#include "cuda_batch_render.h"

/* Minimal standalone RGBA8 PNG writer (same zero-dep deflate store as render/png.c). */
static uint32_t br_crc32(uint32_t crc, const uint8_t *buf, size_t len) {
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)buf[i];
        for (int b = 0; b < 8; b++) {
            uint32_t m = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & m);
        }
    }
    return ~crc;
}

static void br_put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFu);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

static int br_png_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len) {
    uint8_t hdr[8], crc_be[4];
    br_put_be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    uint32_t crc = br_crc32(0, hdr + 4, 4);
    if (len > 0) crc = br_crc32(crc, data, len);
    br_put_be32(crc_be, crc);
    if (fwrite(hdr, 1, 8, f) != 8) return -1;
    if (len > 0 && fwrite(data, 1, len, f) != len) return -1;
    if (fwrite(crc_be, 1, 4, f) != 4) return -1;
    return 0;
}

static int br_write_png_rgba(const uint8_t *px, int w, int h, const char *path) {
    static const uint8_t k_sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    size_t row_bytes = 1u + (size_t)w * 4u;
    size_t raw_len = row_bytes * (size_t)h;
    size_t max_blk = 65535u;
    size_t n_blks = (raw_len + max_blk - 1u) / max_blk;
    size_t zlen = 2u + raw_len + n_blks * 5u + 4u;
    uint8_t *raw = (uint8_t *)malloc(raw_len);
    uint8_t *zbuf = (uint8_t *)malloc(zlen);
    if (!raw || !zbuf) { free(raw); free(zbuf); return -1; }

    for (int y = 0; y < h; y++) {
        raw[(size_t)y * row_bytes] = 0;
        memcpy(raw + (size_t)y * row_bytes + 1u, px + (size_t)y * (size_t)w * 4u, (size_t)w * 4u);
    }
    uint32_t s1 = 1u, s2 = 0u;
    for (size_t i = 0; i < raw_len; i++) {
        s1 = (s1 + (uint32_t)raw[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    size_t off = 0, zoff = 0;
    zbuf[zoff++] = 0x78u;
    zbuf[zoff++] = 0x01u;
    while (off < raw_len) {
        size_t rem = raw_len - off;
        uint16_t blen = (uint16_t)(rem > max_blk ? max_blk : rem);
        uint16_t nlen = (uint16_t)(~blen);
        zbuf[zoff++] = (off + blen >= raw_len) ? 1u : 0u;
        zbuf[zoff++] = (uint8_t)(blen & 0xFFu);
        zbuf[zoff++] = (uint8_t)((blen >> 8) & 0xFFu);
        zbuf[zoff++] = (uint8_t)(nlen & 0xFFu);
        zbuf[zoff++] = (uint8_t)((nlen >> 8) & 0xFFu);
        memcpy(zbuf + zoff, raw + off, blen);
        zoff += blen;
        off += blen;
    }
    br_put_be32(zbuf + zoff, (s2 << 16) | s1);
    zoff += 4u;

    FILE *f = fopen(path, "wb");
    int rc = -1;
    if (f) {
        uint8_t ihdr[13];
        br_put_be32(ihdr, (uint32_t)w);
        br_put_be32(ihdr + 4, (uint32_t)h);
        ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
        if (fwrite(k_sig, 1, 8, f) == 8 &&
            br_png_chunk(f, "IHDR", ihdr, 13) == 0 &&
            br_png_chunk(f, "IDAT", zbuf, (uint32_t)zoff) == 0 &&
            br_png_chunk(f, "IEND", NULL, 0) == 0) {
            rc = 0;
        }
        fclose(f);
    }
    free(zbuf);
    free(raw);
    return rc;
}

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static int load_scenarios_file(const char *path, char ***out_paths, int *out_n) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    int cap = 64, n = 0;
    char **arr = (char **)malloc((size_t)cap * sizeof(char *));
    char line[4096];
    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' '))
            line[--len] = '\0';
        if (len == 0 || line[0] == '#') continue;
        if (n >= TR_MT_MAX_SCENARIOS) break;
        if (n == cap) {
            cap *= 2;
            arr = (char **)realloc(arr, (size_t)cap * sizeof(char *));
        }
        arr[n++] = strdup(line);
    }
    fclose(f);
    *out_paths = arr;
    *out_n = n;
    return n > 0 ? 0 : -1;
}

static void print_usage(void) {
    printf("luminite_batch_render - Fused batched CUDA renderer & symbolic Puffer benchmark\n\n"
           "Options:\n"
           "  --envs N           Number of parallel environments (default: 128)\n"
           "  --width W          Per-env render width in pixels (default: 160)\n"
           "  --height H         Per-env render height in pixels (default: 120)\n"
           "  --steps N          Steps to run and time (default: 100)\n"
           "  --warmup N         Warmup steps before timing (default: 10)\n"
           "  --frame-skip N     Sim ticks per RL step (default: 4)\n"
           "  --threads N        CPU worker threads (default: 0 = auto)\n"
           "  --client 0|1       Terraria client lighting (default: 1 for render, 0 for puffer)\n"
           "  --gpu ID           CUDA device index (default: 0)\n"
           "  --atlas PATH       Path to sprites.atlas, or 'none' for procedural fallback\n"
           "  --scenario PATH    Single scenario directory\n"
           "  --scenarios PATH   Text file listing scenario directories (one per line)\n"
           "  --nchw 0|1         Also output contiguous [B, 3, H, W] GPU tensor (default: 1)\n"
           "  --out PATH         Save contact-sheet PNG of rendered envs (e.g. out/batch_grid.png)\n"
           "  --grid-cols N      Contact-sheet columns (default: auto sqrt(envs))\n"
           "  --puffer-bench     Symbolic Puffer mode benchmark (no pixel rendering)\n");
}

int main(int argc, char **argv) {
    int n_envs = 128;
    int width = 160;
    int height = 120;
    int steps = 100;
    int warmup = 10;
    int frame_skip = 4;
    int n_threads = 0;
    int client = -1;
    int gpu_id = 0;
    int want_nchw = 1;
    int grid_cols = 0;
    int puffer_bench = 0;
    const char *atlas_path = "out/sprites.atlas";
    const char *scenario = NULL;
    const char *scenarios_file = NULL;
    const char *out_png = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage();
            return 0;
        } else if (strcmp(argv[i], "--envs") == 0 && i + 1 < argc) n_envs = atoi(argv[++i]);
        else if (strcmp(argv[i], "--width") == 0 && i + 1 < argc) width = atoi(argv[++i]);
        else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc) height = atoi(argv[++i]);
        else if (strcmp(argv[i], "--steps") == 0 && i + 1 < argc) steps = atoi(argv[++i]);
        else if (strcmp(argv[i], "--warmup") == 0 && i + 1 < argc) warmup = atoi(argv[++i]);
        else if (strcmp(argv[i], "--frame-skip") == 0 && i + 1 < argc) frame_skip = atoi(argv[++i]);
        else if (strcmp(argv[i], "--threads") == 0 && i + 1 < argc) n_threads = atoi(argv[++i]);
        else if (strcmp(argv[i], "--client") == 0 && i + 1 < argc) client = atoi(argv[++i]);
        else if (strcmp(argv[i], "--gpu") == 0 && i + 1 < argc) gpu_id = atoi(argv[++i]);
        else if (strcmp(argv[i], "--nchw") == 0 && i + 1 < argc) want_nchw = atoi(argv[++i]);
        else if (strcmp(argv[i], "--grid-cols") == 0 && i + 1 < argc) grid_cols = atoi(argv[++i]);
        else if (strcmp(argv[i], "--atlas") == 0 && i + 1 < argc) atlas_path = argv[++i];
        else if (strcmp(argv[i], "--scenario") == 0 && i + 1 < argc) scenario = argv[++i];
        else if (strcmp(argv[i], "--scenarios") == 0 && i + 1 < argc) scenarios_file = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_png = argv[++i];
        else if (strcmp(argv[i], "--puffer-bench") == 0) puffer_bench = 1;
        else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return 2;
        }
    }
    if (client < 0) client = puffer_bench ? 0 : 1;

    char **scen_list = NULL;
    int n_scens = 0;
    if (scenarios_file && scenarios_file[0]) {
        if (load_scenarios_file(scenarios_file, &scen_list, &n_scens) != 0) {
            fprintf(stderr, "Failed to load scenarios file: %s\n", scenarios_file);
            return 1;
        }
    } else if (scenario && scenario[0]) {
        scen_list = (char **)malloc(sizeof(char *));
        scen_list[0] = strdup(scenario);
        n_scens = 1;
    }

    tr_mt_cfg_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.scenarios = (const char *const *)scen_list;
    cfg.n_scenarios = n_scens;
    cfg.n_envs = n_envs;
    cfg.n_groups = 1;
    cfg.n_threads = n_threads;
    cfg.frame_skip = frame_skip;
    cfg.max_steps = 4000;
    cfg.client = client;
    cfg.tile_updates = 0;
    cfg.arena = 1;
    cfg.player_full = 1;
    cfg.seed = 42;
    cfg.env_mode = TR_MT_MODE_PROGRESSION;
    cfg.skip_dust = 1;
    cfg.skip_dirty = 1;
    cfg.skip_light = client ? 0 : 1;

    double t_init0 = now_sec();
    tr_mt_pool_t *pool = tr_mt_create(&cfg);
    if (!pool) {
        fprintf(stderr, "tr_mt_create failed: %s\n", tr_mt_last_error());
        return 1;
    }
    float *obs = (float *)calloc((size_t)n_envs * TR_MT_PROG_OBS, sizeof(float));
    int32_t *acts = (int32_t *)calloc((size_t)n_envs * TR_MT_ACT, sizeof(int32_t));
    if (tr_mt_reset_all(pool, obs, NULL) != 0) {
        fprintf(stderr, "tr_mt_reset_all failed: %s\n", tr_mt_last_error());
        return 1;
    }
    double t_pool_s = now_sec() - t_init0;

    lum_br_ctx_t *br = NULL;
    if (!puffer_bench) {
        double t_br0 = now_sec();
        br = lum_br_create(n_envs, width, height, atlas_path, gpu_id, want_nchw);
        if (!br) {
            fprintf(stderr, "lum_br_create failed\n");
            tr_mt_destroy(pool);
            return 1;
        }
        size_t ab = 0;
        int aspr = 0, gw = 0, gh = 0, ha = 0;
        lum_br_stats(br, &ab, &aspr, &gw, &gh, &ha);
        printf("[batch-render] pool=%d envs (%d scenarios, client=%d) in %.2fs | "
               "atlas=%s (%d sprites, %.1f MiB VRAM) | view=%dx%d grid=%dx%d nchw=%d\n",
               n_envs, n_scens > 0 ? n_scens : 1, client, t_pool_s,
               ha ? atlas_path : "procedural", aspr, (double)ab / (1024.0 * 1024.0),
               width, height, gw, gh, want_nchw);
        fflush(stdout);
        (void)t_br0;
    } else {
        printf("[puffer-bench] pool=%d envs (%d scenarios, symbolic obs=%d, client=%d, frame_skip=%d) in %.2fs\n",
               n_envs, n_scens > 0 ? n_scens : 1, TR_MT_PROG_OBS, client, frame_skip, t_pool_s);
        fflush(stdout);
    }

    /* Warmup + timed loop with diverse per-env actions so each world diverges visually */
    double sum_sim_ms = 0.0, sum_pack_ms = 0.0, sum_h2d_ms = 0.0, sum_kern_ms = 0.0;
    double t_bench_start = 0.0;
    int total_iters = warmup + steps;

    for (int it = 0; it < total_iters; it++) {
        if (it == warmup) t_bench_start = now_sec();

        /* Diverse exploration actions across envs (walk left/right, jump, swing) */
        for (int e = 0; e < n_envs; e++) {
            uint32_t h = (uint32_t)(e * 2654435761u) ^ (uint32_t)((it / 12) * 2246822519u);
            acts[e * TR_MT_ACT + 0] = (int32_t)(1 + (h % 2u));       /* move left or right */
            acts[e * TR_MT_ACT + 1] = ((it + e) % 9 == 0) ? 1 : 0;   /* periodic jump */
            acts[e * TR_MT_ACT + 2] = ((it + e) % 5 < 2) ? 1 : 0;    /* use item (chop/mine) */
            acts[e * TR_MT_ACT + 3] = (int32_t)((e + it) % 16);      /* aim direction */
            acts[e * TR_MT_ACT + 4] = (e % 3);                       /* hotbar slot */
            acts[e * TR_MT_ACT + 5] = 0;
        }

        double ts0 = now_sec();
        if (tr_mt_step_range(pool, 0, n_envs, acts, NULL, obs, NULL, NULL, NULL, NULL) != 0) {
            fprintf(stderr, "tr_mt_step_range failed: %s\n", tr_mt_last_error());
            return 1;
        }
        double ts1 = now_sec();

        if (!puffer_bench) {
            double tp0 = now_sec();
#ifdef _OPENMP
#pragma omp parallel for schedule(static) num_threads(16) if(client)
#endif
            for (int e = 0; e < n_envs; e++) {
                lum_br_pack_env(br, e, tr_mt_env_sim(pool, e));
            }
            double tp1 = now_sec();

            float h2d_ms = 0.0f, kern_ms = 0.0f;
            if (lum_br_render(br, n_envs, &h2d_ms, &kern_ms) != 0) {
                fprintf(stderr, "lum_br_render failed\n");
                return 1;
            }
            if (it >= warmup) {
                sum_sim_ms += (ts1 - ts0) * 1000.0;
                sum_pack_ms += (tp1 - tp0) * 1000.0;
                sum_h2d_ms += (double)h2d_ms;
                sum_kern_ms += (double)kern_ms;
            }
        } else if (it >= warmup) {
            sum_sim_ms += (ts1 - ts0) * 1000.0;
        }
    }

    double wall_s = now_sec() - t_bench_start;
    double total_env_steps = (double)steps * (double)n_envs;
    double total_ticks = total_env_steps * (double)frame_skip;

    if (!puffer_bench) {
        double avg_sim = sum_sim_ms / (double)steps;
        double avg_pack = sum_pack_ms / (double)steps;
        double avg_h2d = sum_h2d_ms / (double)steps;
        double avg_kern = sum_kern_ms / (double)steps;
        double avg_gpu = avg_h2d + avg_kern;
        double gpu_fps = (avg_gpu > 0.0) ? ((double)n_envs * 1000.0 / avg_gpu) : 0.0;
        double kern_fps = (avg_kern > 0.0) ? ((double)n_envs * 1000.0 / avg_kern) : 0.0;
        double e2e_sps = total_env_steps / wall_s;
        printf("[batch-render] %d steps x %d envs (%dx%d) in %.3fs:\n"
               "  sim=%.3f ms | pack=%.3f ms | h2d=%.3f ms | kernel=%.3f ms\n"
               "  kernel_only=%.0f env-fps | gpu_render(h2d+kern)=%.0f env-fps | end_to_end=%.0f env-sps (%.0f ticks/s)\n",
               steps, n_envs, width, height, wall_s,
               avg_sim, avg_pack, avg_h2d, avg_kern,
               kern_fps, gpu_fps, e2e_sps, total_ticks / wall_s);

        if (out_png && out_png[0]) {
            size_t fb_bytes = (size_t)n_envs * (size_t)width * (size_t)height * 4u;
            uint8_t *host_rgba = (uint8_t *)malloc(fb_bytes);
            if (!host_rgba || lum_br_download_rgba(br, n_envs, host_rgba) != 0) {
                fprintf(stderr, "Failed to download rendered RGBA frames\n");
                return 1;
            }
            int cols = grid_cols > 0 ? grid_cols : (int)ceil(sqrt((double)n_envs));
            if (cols == 12 && n_envs == 128) cols = 16; /* 16x8 clean layout for 128 envs */
            if (grid_cols <= 0 && n_envs == 128) cols = 16;
            if (grid_cols <= 0 && n_envs == 64) cols = 8;
            if (grid_cols <= 0 && n_envs == 32) cols = 8;
            if (grid_cols <= 0 && n_envs == 16) cols = 4;
            int rows = (n_envs + cols - 1) / cols;
            int pad = 2;
            int sheet_w = cols * width + (cols + 1) * pad;
            int sheet_h = rows * height + (rows + 1) * pad;
            uint8_t *sheet = (uint8_t *)calloc((size_t)sheet_w * (size_t)sheet_h * 4u, 1);
            /* Dark border fill */
            for (int i = 0; i < sheet_w * sheet_h; i++) {
                sheet[i * 4 + 0] = 16;
                sheet[i * 4 + 1] = 18;
                sheet[i * 4 + 2] = 24;
                sheet[i * 4 + 3] = 255;
            }
            for (int e = 0; e < n_envs; e++) {
                int r = e / cols;
                int c = e % cols;
                int ox = pad + c * (width + pad);
                int oy = pad + r * (height + pad);
                const uint8_t *src = host_rgba + (size_t)e * (size_t)width * (size_t)height * 4u;
                for (int y = 0; y < height; y++) {
                    memcpy(sheet + ((size_t)(oy + y) * (size_t)sheet_w + (size_t)ox) * 4u,
                           src + (size_t)y * (size_t)width * 4u, (size_t)width * 4u);
                }
            }
            if (br_write_png_rgba(sheet, sheet_w, sheet_h, out_png) == 0) {
                printf("[batch-render] wrote %dx%d contact sheet (%dx%d grid) -> %s\n",
                       sheet_w, sheet_h, cols, rows, out_png);
            } else {
                fprintf(stderr, "Failed to write PNG: %s\n", out_png);
            }
            free(sheet);
            free(host_rgba);
        }
    } else {
        double avg_sim = sum_sim_ms / (double)steps;
        printf("[puffer-bench] %d steps x %d envs in %.3fs:\n"
               "  sim=%.3f ms/step | env_sps=%.0f | ticks_per_sec=%.0f\n",
               steps, n_envs, wall_s, avg_sim,
               total_env_steps / wall_s, total_ticks / wall_s);
    }

    if (br) lum_br_destroy(br);
    tr_mt_destroy(pool);
    free(obs);
    free(acts);
    for (int i = 0; i < n_scens; i++) free(scen_list[i]);
    free(scen_list);
    return 0;
}
