#ifndef TERRARIA_TICK_PROFILE_H
#define TERRARIA_TICK_PROFILE_H

#include <stdio.h>
#include <stdint.h>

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

#if defined(TG_TPROF_BEGIN)
/* GPU builds (stardust full_gpu.cu, TG_TPROF): per-world cycle counters. */
#define tprof_begin(id) TG_TPROF_BEGIN(id)
#define tprof_end(id) TG_TPROF_END(id)
#define tprof_count(id, n) ((void)0)
#define tprof_dump(f) ((void)0)
#elif defined(TICK_PROFILE)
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
