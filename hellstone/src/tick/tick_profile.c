#define _POSIX_C_SOURCE 200809L

#include "terraria/tick_profile.h"

#include <string.h>
#include <time.h>

#ifdef TICK_PROFILE

/* Process-wide by design: TICK_PROFILE timing counters. */
static uint64_t g_acc[TPROF_N];
static uint64_t g_cnt[TPROF_N];
static uint64_t g_start[TPROF_N];

static const char *const g_names[TPROF_N] = {
    "load",
    "apply_action",
    "player",
    "spawn_npc",
    "npc",
    "gore",
    "projectile",
    "item",
    "dust",
    "popup",
    "time",
    "world",
    "invasion",
    "inworld_other",
    "store",
    "digest",
    "digest_tiles",
    "digest_sections",
    "digest_pack",
    "digest_hash",
    "liquid",
    "count_tiles",
    "plant_alch",
    "overground",
    "underground",
    "square_tile_frame",
    "tile_frame",
    "grow_more_vines",
    "grow_cactus",
    "infection_wall",
    "grass_growth",
    "dirty_chunks",
    "slots_spliced",
    "retain_init"
};

static uint64_t ns_now(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

void tprof_begin(int id)
{
    if (id < 0 || id >= TPROF_N)
        return;
    g_start[id] = ns_now();
}

void tprof_end(int id)
{
    uint64_t t;
    if (id < 0 || id >= TPROF_N)
        return;
    t = ns_now();
    if (t >= g_start[id])
        g_acc[id] += t - g_start[id];
    g_cnt[id] += 1;
}

void tprof_count(int id, uint64_t n)
{
    if (id < 0 || id >= TPROF_N)
        return;
    g_cnt[id] += n;
}

void tprof_dump(FILE *f)
{
    int i;
    uint64_t total = 0;
    if (!f)
        f = stderr;
    for (i = 0; i < TPROF_N; i++)
        total += g_acc[i];
    fprintf(f, "profile total_accounted_s=%.4f\n",
            (double)total / 1e9);
    for (i = 0; i < TPROF_N; i++) {
        if (g_acc[i] == 0 && g_cnt[i] == 0)
            continue;
        fprintf(f,
                "profile %-20s s=%.4f ms=%.3f cnt=%llu avg_us=%.1f pct=%.1f\n",
                g_names[i],
                (double)g_acc[i] / 1e9,
                (double)g_acc[i] / 1e6,
                (unsigned long long)g_cnt[i],
                g_cnt[i] ? (double)g_acc[i] / 1e3 / (double)g_cnt[i] : 0.0,
                total ? 100.0 * (double)g_acc[i] / (double)total : 0.0);
    }
}

#endif
