/* bench_env.cu: env-only throughput of the terraria GPU env (no policy).
 *
 *   bench_env [--no-pack] [--px-every N] [--skip-obs] BLOB [steps] [n1 n2 ...]
 * (--px-every: TG_LIGHT_OBS builds, the pixel observation every Nth step)
 *
 * For each env count n: reset, then `steps` env steps with hashed random
 * actions generated on the device, timed with CUDA events. Prints env
 * steps/s, game ticks/s (x frame_skip), unported-error rate, kills per
 * 1000 steps, and bytes of env state. Built in the PufferLib tree by
 * stardust/puffer/build_bench.sh (same flags as the trainer).
 */
#include "terraria.cu"

#include <vector>

static int g_skip_obs;
static int g_px_every = 1; /* --px-every N: the pixel observation every Nth step */

__global__ void tg_k_random_actions(float* act, int n, uint32_t step)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
    uint32_t h = tg_hash((uint32_t)i * 2654435761u ^ tg_hash(step + 0x1234567u));
    act[(size_t)i * NUM_ATNS + 0] = (float)(h % 3u);
    act[(size_t)i * NUM_ATNS + 1] = (float)((h >> 4) % 2u);
    act[(size_t)i * NUM_ATNS + 2] = (float)((h >> 8) % 2u);
    act[(size_t)i * NUM_ATNS + 3] = (float)((h >> 12) % 9u);
}

int main(int argc, char** argv)
{
    const char* blob = argc > 1 ? argv[1] : "arena_init.bin";
    if (argc > 1 && !strcmp(argv[1], "--no-pack")) {
        g_tg_no_pack = 1;
        argv++;
        argc--;
        blob = argc > 1 ? argv[1] : "arena_init.bin";
    }
    if (argc > 2 && !strcmp(argv[1], "--px-every")) {
        g_px_every = atoi(argv[2]);
        argv += 2;
        argc -= 2;
        blob = argc > 1 ? argv[1] : "arena_init.bin";
    }
    if (argc > 1 && !strcmp(argv[1], "--skip-obs")) {
        g_skip_obs = 1;
        argv++;
        argc--;
        blob = argc > 1 ? argv[1] : "arena_init.bin";
    }
    int steps = argc > 2 ? atoi(argv[2]) : 200;
    std::vector<int> counts;
    for (int i = 3; i < argc; i++)
        counts.push_back(atoi(argv[i]));
    if (counts.empty())
        counts = {1024, 4096, 16384, 65536};
    tg_load_blob(blob);
    g_tg.cfg.max_steps = 1000;
    g_tg.cfg.frame_skip = 4;
    g_tg.cfg.seed = 1;
    g_tg.cfg.r_kill = 1.0f;
    g_tg.cfg.r_dealt = 0.1f;
    g_tg.cfg.r_hit = 0.3f;
    g_tg.cfg.r_approach = 0.1f;
    g_tg.cfg.r_err = 1.0f;
    g_tg.cfg.r_gel = 0.0f;
    printf("Env %zu B (sim %zu B)\n", sizeof(Env), sizeof(tg_sim_t));
    for (int n : counts) {
        Env* envs;
        float *obs, *info, *rew, *term, *act;
        cudaEvent_t e0, e1;
        float ms = 0.0f;
        Log total;
        std::vector<Env> host(1);
        /* The sweep stops at the first env count that does not fit; any
         * later allocation or kernel failure exits (TG_CU). */
        if (cudaMalloc(&envs, (size_t)n * sizeof(Env)) != cudaSuccess) {
            size_t fr = 0, tot = 0;
            cudaGetLastError();
            cudaMemGetInfo(&fr, &tot);
            printf("n=%d: out of GPU memory (%zu MB free of %zu MB); sweep stops\n", n, fr >> 20, tot >> 20);
            break;
        }
        TG_CU(cudaMalloc(&obs, (size_t)n * TG_OBS * sizeof(float)));
        TG_CU(cudaMalloc(&info, (size_t)n * TG_INFO * sizeof(float)));
        TG_CU(cudaMalloc(&rew, (size_t)n * sizeof(float)));
        TG_CU(cudaMalloc(&term, (size_t)n * sizeof(float)));
        TG_CU(cudaMalloc(&act, (size_t)n * NUM_ATNS * sizeof(float)));
#ifdef TG_LIGHT_OBS
        float* px;
        tr_light_vec3_t* px_colors;
        uint8_t* px_mask;
        int px_blocks = n < 2048 ? n : 2048;
        TG_CU(cudaMalloc(&px, (size_t)n * TG_PX_N * sizeof(float)));
        TG_CU(cudaMalloc(&px_colors, (size_t)px_blocks * TR_LIGHT_CAP_CELLS * sizeof(tr_light_vec3_t)));
        TG_CU(cudaMalloc(&px_mask, (size_t)px_blocks * TR_LIGHT_CAP_CELLS));
#endif
        TG_CU(cudaEventCreate(&e0));
        TG_CU(cudaEventCreate(&e1));
        tg_k_reset<<<(n + TG_BLOCK - 1) / TG_BLOCK, TG_BLOCK>>>(envs, n, g_tg.init, g_tg.cfg, rew, term, (obs_t*)obs);
        for (int s = 0; s < 10; s++) {
            tg_k_random_actions<<<(n + 255) / 256, 256>>>(act, n, (uint32_t)s);
            tg_k_step<<<(n + TG_BLOCK - 1) / TG_BLOCK, TG_BLOCK>>>(envs, n, g_tg.init, g_tg.cfg,
                                                                   act, rew, term, (obs_t*)obs);
            if (!g_skip_obs)
                tg_k_obs_grid<<<(unsigned)(((size_t)n * 315 + 255) / 256), 256>>>(envs, n, (obs_t*)obs);
#ifdef TG_LIGHT_OBS
            if (!g_skip_obs && s % g_px_every == 0)
                tg_k_obs_px<<<px_blocks, TG_PX_THREADS>>>(envs, n, px, px_colors, px_mask, TG_PX_N, 0, 0);
#endif
        }
        TG_CU(cudaDeviceSynchronize());
        TG_CU(cudaEventRecord(e0));
        for (int s = 0; s < steps; s++) {
            tg_k_random_actions<<<(n + 255) / 256, 256>>>(act, n, (uint32_t)(s + 10));
            tg_k_step<<<(n + TG_BLOCK - 1) / TG_BLOCK, TG_BLOCK>>>(envs, n, g_tg.init, g_tg.cfg,
                                                                   act, rew, term, (obs_t*)obs);
            if (!g_skip_obs)
                tg_k_obs_grid<<<(unsigned)(((size_t)n * 315 + 255) / 256), 256>>>(envs, n, (obs_t*)obs);
#ifdef TG_LIGHT_OBS
            if (!g_skip_obs && s % g_px_every == 0)
                tg_k_obs_px<<<px_blocks, TG_PX_THREADS>>>(envs, n, px, px_colors, px_mask, TG_PX_N, 0, 0);
#endif
        }
        TG_CU(cudaEventRecord(e1));
        TG_CU(cudaEventSynchronize(e1));
        TG_CU(cudaEventElapsedTime(&ms, e0, e1));
        tg_check("bench kernels");
        memset(&total, 0, sizeof(total));
        {
            std::vector<Env> all(n);
            TG_CU(cudaMemcpy(all.data(), envs, (size_t)n * sizeof(Env), cudaMemcpyDeviceToHost));
            for (int i = 0; i < n; i++) {
                const float* src = (const float*)&all[i].log;
                float* dst = (float*)&total;
                for (size_t j = 0; j < sizeof(Log) / sizeof(float); j++)
                    dst[j] += src[j];
            }
        }
        double sps = (double)n * steps / (ms / 1e3);
        printf("n=%7d steps/s %10.3fM ticks/s %10.3fM us/step %8.3f episodes %6.0f err %.4f "
               "kills/1k %.3f state %.2f GB\n",
               n, sps / 1e6, sps * g_tg.cfg.frame_skip / 1e6, ms * 1e3 / steps, total.n,
               total.n > 0 ? total.err_rate / total.n : 0.0,
               total.n > 0 ? total.perf / total.n : 0.0, (double)n * sizeof(Env) / 1e9);
        cudaFree(envs);
        cudaFree(obs);
        cudaFree(info);
        cudaFree(rew);
        cudaFree(term);
        cudaFree(act);
#ifdef TG_LIGHT_OBS
        cudaFree(px);
        cudaFree(px_colors);
        cudaFree(px_mask);
#endif
    }
    {
        static int hist[TG_ERR_HIST], site[TG_ERR_HIST];
        TG_CU(cudaMemcpyFromSymbol(hist, g_tg_err_hist, sizeof(hist)));
        TG_CU(cudaMemcpyFromSymbol(site, g_tg_err_site, sizeof(site)));
        for (int i = 0; i < TG_ERR_HIST; i++)
            if (hist[i])
                printf("unported site %d x%d\n", site[i], hist[i]);
    }
    return 0;
}
