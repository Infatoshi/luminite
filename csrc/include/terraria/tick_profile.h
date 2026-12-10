#ifndef TERRARIA_TICK_PROFILE_H
#define TERRARIA_TICK_PROFILE_H

#include <stdio.h>
#include <stdint.h>
#include <string.h>

/* Runtime zero-overhead-when-off per-sim tick subsystem profiler.
 * Attached via sim->profile (NULL by default -> single predicted not-taken
 * branch, zero clock_gettime calls in training and parity runs). */
typedef struct tr_tick_profile {
    uint64_t ticks;
    uint64_t client_frame_ns;
    uint64_t time_weather_ns;
    uint64_t player_update_ns;
    uint64_t npc_update_ns;
    uint64_t projectile_update_ns;
    uint64_t item_update_ns;
    uint64_t dust_update_ns;
    uint64_t liquid_update_ns;
    uint64_t world_tile_update_ns;
    uint64_t other_ns;
    uint64_t total_ns;
} tr_tick_profile_t;

/* Monotonic nanosecond clock implemented in tick_in_world.c. */
uint64_t tr_tick_profile_now_ns(void);

static inline void tr_tick_profile_reset(tr_tick_profile_t *p)
{
    if (p)
        memset(p, 0, sizeof(*p));
}

static inline void tr_tick_profile_add(tr_tick_profile_t *dst,
                                       const tr_tick_profile_t *src)
{
    if (!dst || !src)
        return;
    dst->ticks += src->ticks;
    dst->client_frame_ns += src->client_frame_ns;
    dst->time_weather_ns += src->time_weather_ns;
    dst->player_update_ns += src->player_update_ns;
    dst->npc_update_ns += src->npc_update_ns;
    dst->projectile_update_ns += src->projectile_update_ns;
    dst->item_update_ns += src->item_update_ns;
    dst->dust_update_ns += src->dust_update_ns;
    dst->liquid_update_ns += src->liquid_update_ns;
    dst->world_tile_update_ns += src->world_tile_update_ns;
    dst->other_ns += src->other_ns;
    dst->total_ns += src->total_ns;
}

enum {
    TPROF_LOAD = 0,
    TPROF_APPLY,
    TPROF_PLAYER,
    TPROF_SPAWN,
    TPROF_NPC,
    TPROF_GORE,
    TPROF_PROJ,
    TPROF_ITEM,
    TPROF_DUST,
    TPROF_POPUP,
    TPROF_TIME,
    TPROF_WORLD,
    TPROF_INVASION,
    TPROF_INWORLD_OTHER,
    TPROF_STORE,
    TPROF_DIGEST,
    TPROF_DIGEST_TILES,
    TPROF_DIGEST_SECTIONS,
    TPROF_DIGEST_PACK,
    TPROF_DIGEST_HASH,
    TPROF_LIQUID,
    TPROF_COUNT_TILES,
    TPROF_PLANT_ALCH,
    TPROF_OVERGROUND,
    TPROF_UNDERGROUND,
    TPROF_SQFRAME,
    TPROF_TILEFRAME,
    TPROF_GROW_VINES,
    TPROF_GROW_CACTUS,
    TPROF_INFECTION,
    TPROF_GRASS_GROWTH,
    TPROF_DIRTY_CHUNKS,
    TPROF_SLOTS_SPLICED,
    TPROF_RETAIN_INIT,
    TPROF_N
};

#if defined(TICK_PROFILE)
void tprof_begin(int id);
void tprof_end(int id);
void tprof_count(int id, uint64_t n);
void tprof_dump(FILE *f);
#else
#define tprof_begin(id) ((void)0)
#define tprof_end(id) ((void)0)
#define tprof_count(id, n) ((void)0)
#define tprof_dump(f) ((void)0)
#endif

#endif
