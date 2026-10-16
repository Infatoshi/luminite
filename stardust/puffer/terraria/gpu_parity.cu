/* gpu_parity.cu: the slim arena tick on the GPU against the same code on
 * the host, from the same init state, seeds and actions.
 *
 *   gpu_parity BLOB [envs] [ticks]
 *
 * Each env gets seed 1000 + i and hashed random actions (a hunt-biased mix
 * so combat paths run). After every tick the GPU state is not visible, so
 * the check compares the whole tg_sim_t byte for byte at the end, plus the
 * tick at which each env stopped (unported site). The host side is the
 * code the parity harness verifies against the real CPU tick, so a clean
 * result here closes the chain real tick = host slim = GPU slim.
 */
#include "terraria.cu"

#include <vector>

__host__ __device__ static void gp_action(const tg_sim_t* sim, uint32_t env, uint32_t step, int32_t* a)
{
    uint32_t h = (uint32_t)env * 2654435761u ^ (step * 0x9e3779b9u + 0x7f4a7c15u);
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    a[0] = (int32_t)(h % 3u);
    a[1] = (int32_t)((h >> 4) % 2u);
    a[2] = (int32_t)((h >> 8) % 4u != 0u);
    a[3] = (h >> 12) % 3u == 0u ? (int32_t)((h >> 16) % 8u) : 8;
    a[4] = 0;
    a[5] = 0;
    (void)sim;
}

__global__ void gp_head_tail(const Env* envs, int n, obs_t* obs)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n)
        tg_write_head_tail(&envs[i].sim, obs + (size_t)i * TG_OBS);
}

__global__ void gp_run(tg_sim_t* sims, int n, int ticks, int32_t* stop_tick)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
    tg_sim_t* s = &sims[i];
    int32_t a[6];
    stop_tick[i] = ticks;
    for (int t = 0; t < ticks; t++) {
        gp_action(s, (uint32_t)i, (uint32_t)(t / 4), a);
        if (tg_tick(s, a)) {
            stop_tick[i] = t;
            return;
        }
    }
}

int main(int argc, char** argv)
{
    const char* blob = argc > 1 ? argv[1] : "arena_init.bin";
    int n = argc > 2 ? atoi(argv[2]) : 256;
    int ticks = argc > 3 ? atoi(argv[3]) : 4000;
    FILE* f = fopen(blob, "rb");
    std::vector<unsigned char> buf;
    int32_t hdr[8];
    long size;
    tg_sim_t init_host;
    tg_ck_t ck_host;
    if (!f) {
        fprintf(stderr, "no blob %s\n", blob);
        return 1;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf.resize((size_t)size);
    if (fread(buf.data(), 1, (size_t)size, f) != (size_t)size)
        return 1;
    fclose(f);
    memcpy(hdr, buf.data(), sizeof(hdr));
    if (hdr[2] != (int32_t)sizeof(tg_sim_t)) {
        fprintf(stderr, "blob sim size %d != %zu\n", hdr[2], sizeof(tg_sim_t));
        return 1;
    }
    if (hdr[5] != 0x5354504f) {
        fprintf(stderr, "blob %s has no arena options (fence, fence_x, god); re-export it with parity --export\n",
                blob);
        return 1;
    }
    /* Host copy of the init state bound to host tables. */
    memcpy(&init_host, buf.data() + sizeof(hdr), sizeof(tg_sim_t));
    {
        size_t off = sizeof(hdr) + sizeof(tg_sim_t);
        size_t cells = (size_t)hdr[3] * (size_t)hdr[4];
        off += tg_bind_shared(&init_host.world, buf.data() + off);
        memset(&ck_host, 0, sizeof(ck_host));
        ck_host.world_owned = 1;
        ck_host.world.width = hdr[3];
        ck_host.world.height = hdr[4];
        ck_host.world.tile_type = (uint16_t*)(buf.data() + off);
        off += cells * 2;
        ck_host.world.wall_type = (uint16_t*)(buf.data() + off);
        off += cells * 2;
        ck_host.world.liquid = (tr_liquid_t*)(buf.data() + off);
        off += cells * sizeof(tr_liquid_t);
        ck_host.world.state = (tr_tile_state_t*)(buf.data() + off);
        /* Zero visibility, as the GPU env's (terraria.cu). */
        static std::vector<uint8_t> vis;
        vis.assign((size_t)hdr[3] * (size_t)hdr[4], 0);
        ck_host.world.visibility = vis.data();
        off += cells * sizeof(tr_tile_state_t);
        tg_blob_item_section(hdr[1], buf.data(), buf.data(), off, &ck_host);
        {
            /* Waterfall sources, as terraria.cu's loader builds them. */
            static std::vector<int32_t> wf;
            int32_t wn = tg_wf_src_build(&ck_host.world, NULL);
            wf.assign((size_t)(wn > 0 ? wn : 1), 0);
            tg_wf_src_build(&ck_host.world, wf.data());
            ck_host.wf_src = wf.data();
            ck_host.wf_src_n = wn;
        }
        init_host.ck = &ck_host;
        tg_bind_tiles(&init_host, &ck_host);
    }
    if (getenv("GP_HOST_ONLY")) {
        /* The host half alone (no device memory): where the scripted
         * policy stops, for a GPU another process has filled. */
        int stopped = 0;
        for (int i = 0; i < n; i++) {
            int32_t a[6];
            tg_sim_t* s = (tg_sim_t*)malloc(sizeof(tg_sim_t));
            *s = init_host;
            tr_rng_stream_seed(&s->main_rand, 1000 + i);
            for (int t = 0; t < ticks; t++) {
                gp_action(s, (uint32_t)i, (uint32_t)(t / 4), a);
                if (tg_tick(s, a)) {
                    printf("env %d stopped at tick %d: err %d site %d (player tile %d,%d)\n", i, t,
                           (int)s->err, (int)s->err_site, (int)(s->players[0].position.x / 16.0f),
                           (int)(s->players[0].position.y / 16.0f));
                    stopped++;
                    break;
                }
            }
            free(s);
        }
        printf("GP_HOST envs %d ticks %d stopped %d\n", n, ticks, stopped);
        return 0;
    }
    /* Device init from the env loader, with the blob's own fence (the
     * trainer takes its fence from the env keys instead). */
    g_tg_fence = init_host.fence_tiles;
    g_tg_fence_x = init_host.fence_x;
    tg_load_blob(blob);
    tg_sim_t init_dev;
    TG_CU(cudaMemcpy(&init_dev, g_tg.init, sizeof(tg_sim_t), cudaMemcpyDeviceToHost));

    std::vector<tg_sim_t> host(n), dev(n);
    std::vector<int32_t> host_stop(n), dev_stop(n);
    for (int i = 0; i < n; i++) {
        dev[i] = init_dev;
        tr_rng_stream_seed(&dev[i].main_rand, 1000 + i);
    }
    tg_sim_t* d_sims;
    int32_t* d_stop;
    TG_CU(cudaMalloc(&d_sims, (size_t)n * sizeof(tg_sim_t)));
    TG_CU(cudaMalloc(&d_stop, (size_t)n * sizeof(int32_t)));
    TG_CU(cudaMemcpy(d_sims, dev.data(), (size_t)n * sizeof(tg_sim_t), cudaMemcpyHostToDevice));
    gp_run<<<(n + 63) / 64, 64>>>(d_sims, n, ticks, d_stop);
    TG_CU(cudaGetLastError());
    TG_CU(cudaDeviceSynchronize());
    TG_CU(cudaMemcpy(dev.data(), d_sims, (size_t)n * sizeof(tg_sim_t), cudaMemcpyDeviceToHost));
    TG_CU(cudaMemcpy(dev_stop.data(), d_stop, (size_t)n * sizeof(int32_t), cudaMemcpyDeviceToHost));

    int same = 0, stopped = 0;
    for (int i = 0; i < n; i++) {
        int32_t a[6];
        tg_sim_t* s = &host[i];
        *s = init_host;
        tr_rng_stream_seed(&s->main_rand, 1000 + i);
        host_stop[i] = ticks;
        for (int t = 0; t < ticks; t++) {
            gp_action(s, (uint32_t)i, (uint32_t)(t / 4), a);
            if (tg_tick(s, a)) {
                host_stop[i] = t;
                break;
            }
        }
        if (host_stop[i] < ticks) {
            /* Name the site: a stop is an error, never an episode end. */
            if (stopped < 16)
                printf("env %d stopped at tick %d: err %d site %d (player tile %d,%d)\n", i, host_stop[i],
                       (int)s->err, (int)s->err_site, (int)(s->players[0].position.x / 16.0f),
                       (int)(s->players[0].position.y / 16.0f));
            stopped++;
        }
        /* Pointers differ (device vs host tables); compare everything else. */
        {
            /* Clear every shared pointer the same way on both sides. */
            tg_sim_t a2 = host[i], b2 = dev[i];
            unsigned char zero_blob[1] = {0};
            a2.ck = NULL;
            b2.ck = NULL;
            memset(&a2.tiles.world, 0, sizeof(a2.tiles.world));
            memset(&b2.tiles.world, 0, sizeof(b2.tiles.world));
            a2.tiles.tile_pack = NULL;
            b2.tiles.tile_pack = NULL;
#ifdef TG_LIGHT_OBS
            for (int q = 0; q < 2; q++) {
                memset(&a2.light.scan[q].tiles.world, 0, sizeof(a2.light.scan[q].tiles.world));
                memset(&b2.light.scan[q].tiles.world, 0, sizeof(b2.light.scan[q].tiles.world));
            }
#endif
            tg_bind_shared(&a2.world, zero_blob);
            tg_bind_shared(&b2.world, zero_blob);
            int eq = host_stop[i] == dev_stop[i] && memcmp(&a2, &b2, sizeof(a2)) == 0;
            if (eq) {
                same++;
            } else if (i - same < 5) {
                const unsigned char* x = (const unsigned char*)&a2;
                const unsigned char* y = (const unsigned char*)&b2;
                size_t off = 0;
                while (off < sizeof(a2) && x[off] == y[off])
                    off++;
                printf("env %d differs: stop host %d gpu %d, first byte %zu of %zu\n", i,
                       host_stop[i], dev_stop[i], off, sizeof(a2));
            }
        }
    }
    /* Observation: warp kernel on the GPU states vs tg_observe on the host. */
    int obs_same = 0;
    {
        std::vector<Env> he(n);
        Env* d_env;
        obs_t* d_obs;
        std::vector<obs_t> gobs((size_t)n * TG_OBS);
        TG_CU(cudaMemcpy(dev.data(), d_sims, (size_t)n * sizeof(tg_sim_t), cudaMemcpyDeviceToHost));
        for (int i = 0; i < n; i++)
            he[i].sim = dev[i];
        TG_CU(cudaMalloc(&d_env, (size_t)n * sizeof(Env)));
        TG_CU(cudaMalloc(&d_obs, (size_t)n * TG_OBS * sizeof(obs_t)));
        TG_CU(cudaMemcpy(d_env, he.data(), (size_t)n * sizeof(Env), cudaMemcpyHostToDevice));
        tg_k_obs_grid<<<(unsigned)(((size_t)n * 315 + 255) / 256), 256>>>(d_env, n, d_obs);
        gp_head_tail<<<(n + 63) / 64, 64>>>(d_env, n, d_obs);
        TG_CU(cudaGetLastError());
        TG_CU(cudaDeviceSynchronize());
        TG_CU(cudaMemcpy(gobs.data(), d_obs, gobs.size() * sizeof(obs_t), cudaMemcpyDeviceToHost));
        for (int i = 0; i < n; i++) {
            float ho[TG_OBS];
            tg_observe(&host[i], ho, NULL, 0, 0, 0);
            int eq = 1;
            for (int k = 0; k < TG_OBS; k++)
                if (memcmp(&ho[k], &gobs[(size_t)i * TG_OBS + k], sizeof(float))) {
                    static int shown;
                    if (shown++ < 8)
                        printf("env %d obs[%d] host %.9g gpu %.9g\n", i, k, ho[k], (float)gobs[(size_t)i * TG_OBS + k]);
                    eq = 0;
                }
            obs_same += eq;
        }
    }
    printf("GPU_PARITY obs identical %d/%d\n", obs_same, n);
#ifdef TG_LIGHT_OBS
    /* Pixel observation: the block kernel on the GPU states vs tg_obs_px
     * (one thread) on the host. */
    {
        int px_same = 0, blocks = n < 1024 ? n : 1024;
        std::vector<Env> he(n);
        Env* d_env;
        float* d_px;
        tr_light_vec3_t* d_colors;
        uint8_t* d_mask;
        std::vector<float> gpx((size_t)n * TG_PX_N), hpx(TG_PX_N);
        static tr_light_vec3_t hcolors[TR_LIGHT_CAP_CELLS];
        static uint8_t hmask[TR_LIGHT_CAP_CELLS];
        TG_CU(cudaMemcpy(dev.data(), d_sims, (size_t)n * sizeof(tg_sim_t), cudaMemcpyDeviceToHost));
        for (int i = 0; i < n; i++)
            he[i].sim = dev[i];
        TG_CU(cudaMalloc(&d_env, (size_t)n * sizeof(Env)));
        TG_CU(cudaMalloc(&d_px, gpx.size() * sizeof(float)));
        TG_CU(cudaMalloc(&d_colors, (size_t)blocks * TR_LIGHT_CAP_CELLS * sizeof(tr_light_vec3_t)));
        TG_CU(cudaMalloc(&d_mask, (size_t)blocks * TR_LIGHT_CAP_CELLS));
        TG_CU(cudaMemcpy(d_env, he.data(), (size_t)n * sizeof(Env), cudaMemcpyHostToDevice));
        tg_k_obs_px<<<blocks, TG_PX_THREADS>>>(d_env, n, d_px, d_colors, d_mask, TG_PX_N, 0, 0);
        TG_CU(cudaGetLastError());
        TG_CU(cudaDeviceSynchronize());
        TG_CU(cudaMemcpy(gpx.data(), d_px, gpx.size() * sizeof(float), cudaMemcpyDeviceToHost));
        int lit = 0;
        for (int i = 0; i < n; i++) {
            int eq = 1;
            tg_obs_px(&host[i], hcolors, hmask, hpx.data());
            lit += host[i].light.presented;
            for (int k = 0; k < TG_PX_N; k++)
                if (memcmp(&hpx[k], &gpx[(size_t)i * TG_PX_N + k], sizeof(float))) {
                    static int shown;
                    if (shown++ < 8)
                        printf("env %d px[%d] host %.9g gpu %.9g\n", i, k, hpx[k], gpx[(size_t)i * TG_PX_N + k]);
                    eq = 0;
                }
            px_same += eq;
        }
        printf("GPU_PARITY obs_px identical %d/%d (light presented in %d)\n", px_same, n, lit);
    }
#endif
    printf("GPU_PARITY envs %d ticks %d identical %d/%d (envs stopped on unported %d)\n", n, ticks,
           same, n, stopped);
    return same == n ? 0 : 1;
}
