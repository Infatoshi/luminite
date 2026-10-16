/* devcheck.cu: compile the whole arena tick for the GPU (build.sh runs it).
 * A kernel that calls tg_tick and tg_observe forces device code for every
 * phase, so host-only calls or tables fail the build here. */
#include "arena_core.h"

__global__ void tg_devcheck(tg_sim_t *sims, const int32_t *act, float *obs, int n)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) {
        tg_tick(&sims[i], act + 6 * i);
        tg_observe(&sims[i], obs + (size_t)TG_OBS * i, 0, 0, 0, 0);
    }
}
