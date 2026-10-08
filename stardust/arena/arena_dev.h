/* arena_dev.h: host+device support for the slim arena sim.
 *
 * Every function here and in the arena_*.h phase files is TG_HD: the same
 * text runs in the GPU env (one thread per environment) and in the host
 * parity harness, which steps it beside the real CPU tick and compares
 * every slim field after every tick. Generated code (arena_state.h,
 * arena_dev_gen.inc) comes from the hellstone sources; see gen_slim.py and
 * gen_device.py.
 *
 * Floating point: build with -fmad=false (nvcc) and -ffp-contract=off
 * (host) so float expressions round like the CPU tick.
 */
#ifndef TG_ARENA_DEV_H
#define TG_ARENA_DEV_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#ifdef __CUDACC__
#define TG_HD __host__ __device__
#else
#define TG_HD
#endif
#ifdef __CUDA_ARCH__
#define TG_T(n) n##_d
#else
#define TG_T(n) n
#endif

#include "arena_state.h"

/* terraria/collision_tile.h types (the prototypes there are host-only). */
typedef struct {
    float x;
    float y;
} tr_vec2_t;

typedef struct {
    float x;
    float y;
    float z;
    float w;
} tr_vec4_t;

typedef struct tr_collision_ctx {
    tr_world_t *world;
    int32_t max_tiles_x;
    int32_t max_tiles_y;
    int up;
    int down;
    int stair;
    int stair_fall;
    int sloping;
    int honey;
    int shimmer;
} tr_collision_ctx_t;

/* terraria/numeric.h */
TG_HD static inline int32_t tr_f32_to_i32(float x)
{
    if (isnan(x) || x >= 2147483648.0f || x < -2147483648.0f)
        return INT32_MIN;
    return (int32_t)x;
}

TG_HD static inline int32_t tr_f64_to_i32(double x)
{
    if (isnan(x) || x >= 2147483648.0 || x < -2147483648.0)
        return INT32_MIN;
    return (int32_t)x;
}

#ifndef TERRARIA_WORLD_H
TG_HD static inline size_t tr_tile_id(const tr_world_t *w, int32_t x, int32_t y)
{
    return (size_t)y + (size_t)x * (size_t)w->height;
}
#endif

/* Extra attribute on every SIM_LIFT function body (gen_device.py); a
 * build can pass -DTG_LIFT_ATTR=__noinline__ to keep them out of line. */
#ifndef TG_LIFT_ATTR
#define TG_LIFT_ATTR
#endif
/* Attribute on every non-inline hand-written slim function; dev builds
 * pass -DTG_FN=__noinline__ (much faster ptxas, see build_rdc.sh). */
#ifndef TG_FN
#define TG_FN
#endif
/* Linkage of a lifted public function: static in single-unit builds,
 * external in -rdc builds (TG_RDC: one unit per lift, see build_rdc.sh). */
#ifdef TG_RDC
#define TG_LIFT_PUB
#else
#define TG_LIFT_PUB static
#endif

/* abort() in lifted table code (unreachable: callers check the id first). */
TG_HD static inline void tg_abort(void)
{
#ifdef __CUDA_ARCH__
    __trap();
#else
    abort();
#endif
}

/* Tile access through the env's overlay (arena_state.h tg_tiles_t).
 * gen_device.py rewrites every lifted `W->arr[I]` into these; hand-written
 * slim code calls them directly. W must be &sim->tiles.world. */
TG_HD static inline const tg_tiles_t *tg_tiles_of(const tr_world_t *w)
{
    return (const tg_tiles_t *)w;
}

/* The env's edit count, read on every tile access. Envs sit in global
 * memory one after another, so a warp reading its 32 counts touches 32
 * lines; during tg_tick the device keeps a copy in shared memory, keyed by
 * the env's world (tg_ov_mirror), and reads that instead. */
#if defined(__CUDA_ARCH__) && !defined(TG_RDC)
#define TG_OV_MIRROR 1
enum { TG_OVM_THREADS = 256 };
__shared__ const void *g_tg_ovw_s[TG_OVM_THREADS];
__shared__ int32_t g_tg_ovn_s[TG_OVM_THREADS];
#endif

TG_HD static inline int32_t tg_ov_count(const tr_world_t *w)
{
#ifdef TG_OV_MIRROR
    unsigned t = threadIdx.x;
    if (t < TG_OVM_THREADS && g_tg_ovw_s[t] == (const void *)w)
        return g_tg_ovn_s[t];
#endif
    return tg_tiles_of(w)->n;
}

/* Start (on) or end the shared copy for the env of w (device only). */
TG_HD static inline void tg_ov_mirror(const tr_world_t *w, int on)
{
#ifdef TG_OV_MIRROR
    unsigned t = threadIdx.x;
    if (t < TG_OVM_THREADS) {
        g_tg_ovw_s[t] = on ? (const void *)w : NULL;
        g_tg_ovn_s[t] = on ? tg_tiles_of(w)->n : 0;
    }
#else
    (void)w; (void)on;
#endif
}

/* After the env's count changes. */
TG_HD static inline void tg_ov_mirror_update(const tr_world_t *w)
{
#ifdef TG_OV_MIRROR
    unsigned t = threadIdx.x;
    if (t < TG_OVM_THREADS && g_tg_ovw_s[t] == (const void *)w)
        g_tg_ovn_s[t] = tg_tiles_of(w)->n;
#else
    (void)w;
#endif
}

TG_HD static inline const tg_tile_ov_t *tg_ov_find(const tr_world_t *w, size_t id)
{
    const tg_tiles_t *t = tg_tiles_of(w);
    int32_t k;
    for (k = 0; k < t->n; k++)
        if (t->e[k].id == (uint32_t)id)
            return &t->e[k];
    return NULL;
}

/* The overlay record of tile id, copied in from the shared world on first
 * write. A full overlay drops the records that equal the shared tile; if
 * none do, overflow is set and the write goes to spill (tg_tick fails). */
TG_HD static inline int tg_ov_same(const tr_world_t *w, const tg_tile_ov_t *o)
{
    size_t id = o->id;
    return o->tile_type == w->tile_type[id] && o->wall_type == w->wall_type[id]
        && o->liquid.amount == w->liquid[id].amount && o->liquid.flags == w->liquid[id].flags
        && o->visibility == (w->visibility ? w->visibility[id] : 0)
        && o->state.frame_x == w->state[id].frame_x && o->state.frame_y == w->state[id].frame_y
        && o->state.bits == w->state[id].bits;
}

TG_HD static inline void tg_ov_compact(tr_world_t *w)
{
    tg_tiles_t *t = (tg_tiles_t *)w;
    int32_t k, n = 0;
    for (k = 0; k < t->n; k++)
        if (!tg_ov_same(w, &t->e[k]))
            t->e[n++] = t->e[k];
    for (k = n; k < t->n; k++)
        memset(&t->e[k], 0, sizeof(t->e[k]));
    t->n = n;
    tg_ov_mirror_update(w);
}

TG_HD static inline tg_tile_ov_t *tg_ov_get(tr_world_t *w, size_t id)
{
    tg_tiles_t *t = (tg_tiles_t *)w;
    tg_tile_ov_t *o;
    int32_t k;
    for (k = 0; k < t->n; k++)
        if (t->e[k].id == (uint32_t)id)
            return &t->e[k];
    if (t->n == TG_TILE_OV_CAP)
        tg_ov_compact(w);
    if (t->n == TG_TILE_OV_CAP) {
        t->overflow = 1;
        return &t->spill;
    }
    o = &t->e[t->n++];
    tg_ov_mirror_update(w);
    o->id = (uint32_t)id;
    o->tile_type = w->tile_type[id];
    o->wall_type = w->wall_type[id];
    o->liquid = w->liquid[id];
    o->visibility = w->visibility ? w->visibility[id] : 0;
    o->pad_ = 0;
    o->state = w->state[id];
    return o;
}

/* The shared world's arrays. Device code reads them from one __constant__
 * copy (terraria.cu tg_load_blob sets it), a uniform load for every env,
 * instead of each env's copy of the pointers in sim->tiles. */
#ifdef __CUDACC__
#if defined(TG_RDC) && !defined(TG_RDC_MAIN)
extern __constant__ tr_world_t g_tg_world_c;
extern __constant__ const uint32_t *g_tg_pack_c;
#else
__constant__ tr_world_t g_tg_world_c;
__constant__ const uint32_t *g_tg_pack_c; /* packed records, NULL without a pack */
#endif
#endif
#ifdef __CUDA_ARCH__
#define TG_SHARED_W(w) (&g_tg_world_c)
#else
#define TG_SHARED_W(w) (w)
#endif

#ifdef __CUDA_ARCH__
#define TG_NOINLINE __noinline__
#else
#define TG_NOINLINE __attribute__((noinline))
#endif
/* The edited-tile lookup is out of line: the hot path (no edits) stays one
 * load of tiles.n and the shared array read. */
#define TG_TILE_ACCESS(arr, T)                                                  \
    TG_HD static TG_NOINLINE const T *tg_ov_rd_##arr(const tr_world_t *w, size_t id) \
    {                                                                           \
        const tg_tile_ov_t *o = tg_ov_find(w, id);                              \
        return o ? &o->arr : &TG_SHARED_W(w)->arr[id];                          \
    }                                                                           \
    TG_HD static inline const T &tg_rd_##arr(const tr_world_t *w, size_t id)    \
    {                                                                           \
        if (tg_ov_count(w))                                                     \
            return *tg_ov_rd_##arr(w, id);                                      \
        return TG_SHARED_W(w)->arr[id];                                         \
    }                                                                           \
    TG_HD static inline T &tg_wr_##arr(tr_world_t *w, size_t id)                \
    {                                                                           \
        return tg_ov_get(w, id)->arr;                                           \
    }
TG_TILE_ACCESS(tile_type, uint16_t)
TG_TILE_ACCESS(wall_type, uint16_t)
TG_TILE_ACCESS(liquid, tr_liquid_t)
TG_TILE_ACCESS(visibility, uint8_t)
TG_TILE_ACCESS(state, tr_tile_state_t)
#undef TG_TILE_ACCESS

/* Point the env's tiles at ck's world with an empty overlay. */
TG_HD static inline void tg_bind_tiles(tg_sim_t *sim, const tg_ck_t *ck)
{
    memset(&sim->tiles, 0, sizeof(sim->tiles));
    if (ck) {
        sim->tiles.world = ck->world;
        sim->tiles.tile_pack = ck->tile_pack;
    }
}

/* terraria/tile_query.h constants used by lifted code. */
#ifndef TR_STATE_HALF_BLOCK
#define TR_STATE_HALF_BLOCK UINT32_C(0x01000000)
#define TR_STATE_SLOPE_SHIFT 25
#define TR_STATE_SLOPE_MASK  UINT32_C(0x0e000000)
#endif
#ifndef TERRARIA_TILE_QUERY_H
enum { TR_LIQUID_LAVA = 1, TR_LIQUID_HONEY = 2, TR_LIQUID_SHIMMER = 3, TR_TILE_ID_COUNT_QUERY = 693 };
#endif

/* terraria/world.h and tables/*_sets.h constants used by lifted code. */
#ifndef TR_LIQUID_TYPE_MASK
#define TR_LIQUID_TYPE_MASK UINT8_C(0x3f)
#endif
#ifndef TERRARIA_TABLES_TILE_SETS_H
enum { TR_TILE_SETS_COUNT = 693 };
#endif
#ifndef TERRARIA_TABLES_WALL_SETS_H
enum { TR_WALL_SETS_COUNT = 347 };
#endif
#ifndef TERRARIA_TABLES_NPC_SETS_H
enum { TR_NPC_SETS_COUNT = 688 };
#endif
#ifndef TR_PROJECTILE_DEFAULTS_COUNT
#define TR_PROJECTILE_DEFAULTS_COUNT 1022 /* terraria/tables/projectile_defaults.h */
#endif
#ifndef TERRARIA_TABLES_PROJ_SETS_H
enum { TR_PROJ_SETS_COUNT = 1022 };
#endif
#ifndef TERRARIA_TABLES_ITEM_SETS_H
enum { TR_ITEM_SETS_COUNT = 5456 };
enum { TR_ITEM_DEFAULTS_COUNT = 5456 }; /* terraria/tables/item_defaults.h */
#ifndef TR_VIS_TILE_INVISIBLE
#define TR_VIS_TILE_INVISIBLE UINT8_C(0x01) /* terraria/world.h */
#define TR_VIS_WALL_INVISIBLE UINT8_C(0x02)
#endif
#endif

/* Packed tile record for the device collision fast path:
 * bits 0-15 tile type, 16 active, 17 actuated, 18 half block,
 * 19-21 slope, 22-23 liquid type (flags & 3), 24-31 liquid amount.
 * Built once from the read-only world (tg_tile_pack_build). Returns 0
 * (use the original accessor) when there is no pack; outside the world it
 * returns 1 with p = 0, which every accessor maps to its tile_in false
 * result. */
TG_HD static inline uint32_t tg_tile_pack_one(const tr_world_t *w, size_t id)
{
    uint32_t bits = w->state[id].bits;
    return (uint32_t)w->tile_type[id]
        | ((bits & TR_STATE_ACTIVE) ? 1u << 16 : 0u)
        | ((bits & TR_STATE_ACTUATED) ? 1u << 17 : 0u)
        | ((bits & TR_STATE_HALF_BLOCK) ? 1u << 18 : 0u)
        | (((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT) << 19)
        | ((uint32_t)(w->liquid[id].flags & 3u) << 22)
        | ((uint32_t)w->liquid[id].amount << 24);
}

TG_HD static inline int tg_tile_pack_get(const tr_collision_ctx_t *ctx, int32_t x, int32_t y,
                                         uint32_t *p)
{
#ifdef __CUDA_ARCH__
    /* The world's size and the pack are uniform (__constant__); only the
     * env's edit count is per env. */
    if (!g_tg_pack_c || tg_ov_count(ctx->world)) /* edited tiles: the overlay-aware accessors */
        return 0;
    if (x < 0 || y < 0 || x >= g_tg_world_c.width || y >= g_tg_world_c.height) {
        *p = 0;
        return 1;
    }
    *p = g_tg_pack_c[(size_t)y + (size_t)x * (size_t)g_tg_world_c.height];
    return 1;
#else
    const tg_tiles_t *t = tg_tiles_of(ctx->world); /* ctx->world is &sim->tiles.world */
    const tr_world_t *w = ctx->world;
    if (!t->tile_pack || t->n) /* edited tiles: the overlay-aware accessors */
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) {
        *p = 0;
        return 1;
    }
    *p = t->tile_pack[(size_t)y + (size_t)x * (size_t)w->height];
    return 1;
#endif
}

/* collision_tile.c tile_in on the device: the shared world's size from
 * __constant__ (its arrays are never NULL on the device). */
TG_HD static inline int tg_tile_in_dev(int32_t x, int32_t y)
{
#ifdef __CUDA_ARCH__
    return !(x < 0 || y < 0 || x >= g_tg_world_c.width || y >= g_tg_world_c.height);
#else
    (void)x; (void)y;
    return 0;
#endif
}

#ifndef TERRARIA_COLLISION_QUERY_H
/* terraria/collision_query.h, same layout (lifted collision_query.c). */
enum {
    TR_CQ_OK = 0,
    TR_CQ_THREW = 1,
    TR_CQ_TILE_COUNT = 693,
    TR_CQ_MAX_PLAYERS = 255,
    TR_CQ_MAX_NPCS = 200
};
typedef struct tr_cq_entity {
    int active;
    int dead;
    int ghost;
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
} tr_cq_entity_t;
typedef struct tr_collision_query {
    const tr_world_t *world;
    int32_t max_tiles_x;
    int32_t max_tiles_y;
    int up;
    int down;
    const tr_cq_entity_t *players;
    int32_t player_count;
    const tr_cq_entity_t *npcs;
    int32_t npc_count;
    const uint8_t *tile_solid;
    int32_t tile_solid_len;
    const uint8_t *tile_solid_top;
    int32_t tile_solid_top_len;
} tr_collision_query_t;
#endif

#include "arena_dev_gen.inc"

/* Host-only draw-site trace for the parity harness (tg_host_trace):
 * when on, every draw appends its site; device builds compile it out. */
#if !defined(__CUDA_ARCH__) && defined(__cplusplus)
struct tg_rng_trace_t {
    int on;
    int n;
    uint32_t site[4096];
};
inline tg_rng_trace_t g_tg_rng_trace;
#define TG_RNG_NOTE(site_) \
    do { \
        if (g_tg_rng_trace.on && g_tg_rng_trace.n < 4096) \
            g_tg_rng_trace.site[g_tg_rng_trace.n++] = (site_); \
    } while (0)
#else
#define TG_RNG_NOTE(site_) ((void)(site_))
#endif

/* terraria/rng_stream.h draws on the slim stream: same arithmetic, same
 * draw counting, no call log. site is kept for the signature. */
TG_HD static inline int32_t tr_rng_next(tg_rng_t *s, uint32_t site)
{
    TG_RNG_NOTE(site);
    s->draw_count++;
    return tr_random_sample_fast(&s->r);
}

TG_HD static inline int32_t tr_rng_next_max(tg_rng_t *s, int32_t max_exclusive, uint32_t site)
{
    TG_RNG_NOTE(site);
    s->draw_count++;
    return tr_random_next_max_fast(&s->r, max_exclusive);
}

TG_HD static inline int32_t tr_rng_next_range(tg_rng_t *s, int32_t min_inclusive,
                                              int32_t max_exclusive, uint32_t site)
{
    TG_RNG_NOTE(site);
    s->draw_count += ((int64_t)max_exclusive - (int64_t)min_inclusive > INT32_MAX) ? 2u : 1u;
    return tr_random_next_range_fast(&s->r, min_inclusive, max_exclusive);
}

TG_HD static inline double tr_rng_next_double(tg_rng_t *s, uint32_t site)
{
    TG_RNG_NOTE(site);
    s->draw_count++;
    return tr_random_next_double_fast(&s->r);
}

TG_HD static inline void tr_rng_stream_seed(tg_rng_t *s, int32_t seed)
{
    tr_random_init(&s->r, seed);
    s->draw_count = 0;
}

/* tr_tick_sim_fail: record the first unported site and stop the episode.
 * Callers return the code like the CPU tick does. */
TG_HD static inline int tg_fail(tg_sim_t *sim, int code, uint32_t site)
{
    /* After KillMe (arena_player_full.h tr_player_kill_me) nothing of the
     * tick reaches the policy: stop without an error. */
    if (sim->players[0].dead)
        return TG_DIED;
    if (!sim->err) {
        sim->err = code;
        sim->err_site = (int32_t)site;
    }
    return code;
}

#define TG_UNPORTED(sim, site) tg_fail((sim), TG_ERR_UNPORTED, (site))

/* find_frame.c tr_npc_frame_height: NPC.FindFrame NPC.cs 50539-50544, the
 * frame height TextureAssets.Npc[type].Height() / Main.npcFrameCount[type]
 * on a client (texture_sizes.c), 1 under dedServ. */
TG_HD static int tg_npc_frame_height(tg_sim_t *sim, int32_t type, int32_t *num)
{
    int32_t w;
    int32_t h;
    int32_t count;
    *num = 1;
    if (sim->world.ded_serv)
        return TG_OK;
    if (type < 0 || type >= 688 || !tr_npc_texture_size(type, &w, &h))
        return TG_UNPORTED(sim, 50540);
    count = sim->world.npc_frame_count[type];
    if (count <= 0)
        return TG_UNPORTED(sim, 50543);
    *num = h / count;
    return TG_OK;
}

#include "arena_dust.h"

#endif
