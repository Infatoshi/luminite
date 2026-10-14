#ifndef TERRARIA_WORLD_UPDATE_PRIV_H
#define TERRARIA_WORLD_UPDATE_PRIV_H

#include "terraria/world/update_world.h"

#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/world.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
    TR_WU_OCEAN_DISTANCE = 250, /* WorldGen.cs:785 */
    TR_WU_BEACH_DISTANCE = 380, /* WorldGen.cs:786 */
    TR_WU_WORK_SEC = 4,
    TR_WU_FLD_CUR_MAX = 2,
    TR_WU_FLD_CYCLES = 3,
    TR_WU_FLD_MAX_LIQUID = 4,
    TR_WU_FLD_NUM_LIQUID = 5,
    TR_WU_FLD_PANIC_COUNTER = 6,
    TR_WU_FLD_PANIC_MODE = 7,
    TR_WU_FLD_PANIC_Y = 8,
    TR_WU_FLD_QUICK_FALL = 9,
    TR_WU_FLD_QUICK_SETTLE = 10,
    TR_WU_FLD_SKIP_COUNT = 11,
    TR_WU_FLD_STUCK = 12,
    TR_WU_FLD_STUCK_AMOUNT = 13,
    TR_WU_FLD_STUCK_COUNT = 14,
    TR_WU_FLD_WET_COUNTER = 15,
    TR_WU_FLD_NUM_LIQUID_BUFFER = 16,
    TR_WU_FLD_MAIN_LIQUID = 17,
    TR_WU_FLD_MAIN_LIQUID_BUFFER = 18,
    TR_WU_LIQ_DELAY = 0,
    TR_WU_LIQ_KILL = 1,
    TR_WU_LIQ_X = 2,
    TR_WU_LIQ_Y = 3,
    TR_WU_BUF_X = 0,
    TR_WU_BUF_Y = 1
};

/* tr_tick_sim_pool ids for the world lane (8-23, tick_sim.h): blocks that
 * checkpoint values point into after a call returns. */
enum {
    TR_WPOOL_CELEBRATING = 8, /* time_events.c BirthdayParty.CelebratingNPCs */
    TR_WPOOL_STUMPS = 9,      /* time_events.c mysticLogsEvent._stumpCoords */
    TR_WPOOL_PYLONS = 10,     /* pylon_system.c TeleportPylonsSystem._pylons */
    TR_WPOOL_LOGIC_PB = 11,   /* update_world.c TELogicSensor.playerBox */
    TR_WPOOL_TD_PB = 12       /* update_world.c TETrainingDummy.playerBox */
};

#define TR_STATE_COLOR_SHIFT 3
#define TR_STATE_COLOR_MASK UINT32_C(0x000000f8)
#define TR_STATE_HALF_BLOCK UINT32_C(0x01000000)
#define TR_STATE_SLOPE_SHIFT 25
#define TR_STATE_SLOPE_MASK UINT32_C(0x0e000000)
#define TR_STATE_WIRE_RED    UINT32_C(0x10000000)
#define TR_STATE_WIRE_BLUE   UINT32_C(0x20000000)
#define TR_STATE_WIRE_GREEN  UINT32_C(0x40000000)
#define TR_STATE_WIRE_YELLOW UINT32_C(0x80000000)

static inline int wu_unimp(tr_tick_sim_t *sim, int line, const char *fmt, ...)
{
    char buf[480];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED WorldGen.cs:%d %s", line, buf);
}

static inline int wu_unimp_liq(tr_tick_sim_t *sim, int line, const char *fmt, ...)
{
    char buf[480];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Liquid.cs:%d %s", line, buf);
}

#define WU_UNIMP wu_unimp
#define WU_UNIMP_LIQ wu_unimp_liq

static inline tr_world_t *wu_w(tr_tick_sim_t *sim)
{
    return &sim->ck->world;
}

static inline const tr_world_t *wu_wc(const tr_tick_sim_t *sim)
{
    return &sim->ck->world;
}

static inline int wu_in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return w && x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static inline int wu_in_world(const tr_world_t *w, int32_t x, int32_t y, int32_t fluff)
{
    if (!w) return 0;
    if (x < fluff || y < fluff) return 0;
    if (x >= w->width - fluff || y >= w->height - fluff) return 0;
    return 1;
}

static inline size_t wu_id(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

/* One tile's five fields, read once for a scan (light, waterfalls). The
 * device build reads them through one lookup in the env's changed tiles
 * (stardust/world/tg_tiles.h) instead of one per field. */
typedef struct {
    uint16_t type, wall;
    tr_liquid_t liq;
    uint8_t vis;
    tr_tile_state_t st;
} wu_tile_t;

static inline void wu_load(const tr_world_t *w, size_t id, wu_tile_t *t)
{
#ifdef TG_TILE_LOAD
    TG_TILE_LOAD(w, id, t);
#else
    t->type = w->tile_type[id];
    t->wall = w->wall_type[id];
    t->liq = w->liquid[id];
    t->vis = w->visibility[id];
    t->st = w->state[id];
#endif
}

/* Tiles id0 .. id0 + n - 1 (n <= 64) into o: a scan reads a run of a
 * column ahead of use, so the device has all its loads in flight at once. */
static inline void wu_load_run(const tr_world_t *w, size_t id0, int32_t n, wu_tile_t *o)
{
#ifdef TG_TILE_LOAD_RUN
    TG_TILE_LOAD_RUN(w, id0, n, o);
#else
    int32_t k;
    for (k = 0; k < n; k++)
        wu_load(w, id0 + (size_t)k, &o[k]);
#endif
}

static inline int wu_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!wu_in_array(w, x, y)) return 0;
    return (w->state[wu_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static inline int wu_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!wu_in_array(w, x, y)) return 0;
    bits = w->state[wu_id(w, x, y)].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static inline int wu_inactive(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!wu_in_array(w, x, y)) return 0;
    return (w->state[wu_id(w, x, y)].bits & TR_STATE_ACTUATED) != 0;
}

static inline uint16_t wu_type(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!wu_in_array(w, x, y)) return 0;
    return w->tile_type[wu_id(w, x, y)];
}

static inline uint16_t wu_wall(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!wu_in_array(w, x, y)) return 0;
    return w->wall_type[wu_id(w, x, y)];
}

static inline uint8_t wu_liq(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!wu_in_array(w, x, y)) return 0;
    return w->liquid[wu_id(w, x, y)].amount;
}

static inline uint8_t wu_liq_flags(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!wu_in_array(w, x, y)) return 0;
    return w->liquid[wu_id(w, x, y)].flags;
}

static inline int wu_liq_type(const tr_world_t *w, int32_t x, int32_t y)
{
    return (int)(wu_liq_flags(w, x, y) & TR_LIQUID_TYPE_MASK);
}

static inline int wu_skip_liq(const tr_world_t *w, int32_t x, int32_t y)
{
    return (wu_liq_flags(w, x, y) & TR_LIQUID_SKIP) != 0;
}

static inline int wu_checking(const tr_world_t *w, int32_t x, int32_t y)
{
    return (wu_liq_flags(w, x, y) & TR_LIQUID_CHECKING) != 0;
}

static inline int wu_lava(const tr_world_t *w, int32_t x, int32_t y)
{
    return wu_liq_type(w, x, y) == 1;
}

static inline int wu_honey(const tr_world_t *w, int32_t x, int32_t y)
{
    return wu_liq_type(w, x, y) == 2;
}

static inline int wu_shimmer(const tr_world_t *w, int32_t x, int32_t y)
{
    return wu_liq_type(w, x, y) == 3;
}

static inline void wu_set_liq(tr_world_t *w, int32_t x, int32_t y, uint8_t amt)
{
    w->liquid[wu_id(w, x, y)].amount = amt;
    tr_tick_dirty_xy(x, y);
}

static inline void wu_set_liq_type(tr_world_t *w, int32_t x, int32_t y, int t)
{
    /* By value, not through a pointer: the device build's tile store then
     * copies the tile only when the value changes (tg_tiles.h). */
    size_t id = wu_id(w, x, y);
    uint8_t f = w->liquid[id].flags;
    w->liquid[id].flags = (uint8_t)((f & (uint8_t)~TR_LIQUID_TYPE_MASK) | (uint8_t)(t & (int)TR_LIQUID_TYPE_MASK));
    tr_tick_dirty_xy(x, y);
}

static inline void wu_set_skip(tr_world_t *w, int32_t x, int32_t y, int v)
{
    size_t id = wu_id(w, x, y);
    uint8_t f = w->liquid[id].flags;
    w->liquid[id].flags = v ? (uint8_t)(f | TR_LIQUID_SKIP) : (uint8_t)(f & (uint8_t)~TR_LIQUID_SKIP);
    tr_tick_dirty_xy(x, y);
}

static inline void wu_set_checking(tr_world_t *w, int32_t x, int32_t y, int v)
{
    size_t id = wu_id(w, x, y);
    uint8_t f = w->liquid[id].flags;
    w->liquid[id].flags = v ? (uint8_t)(f | TR_LIQUID_CHECKING) : (uint8_t)(f & (uint8_t)~TR_LIQUID_CHECKING);
    tr_tick_dirty_xy(x, y);
}

static inline void wu_set_active(tr_world_t *w, int32_t x, int32_t y, int v)
{
    size_t id = wu_id(w, x, y);
    uint32_t b = w->state[id].bits;
    w->state[id].bits = v ? (b | TR_STATE_ACTIVE) : (b & ~TR_STATE_ACTIVE);
    tr_tick_dirty_xy(x, y);
}

static inline void wu_set_type(tr_world_t *w, int32_t x, int32_t y, uint16_t t)
{
    w->tile_type[wu_id(w, x, y)] = t;
    tr_tick_dirty_xy(x, y);
}

static inline void wu_set_wall(tr_world_t *w, int32_t x, int32_t y, uint16_t t)
{
    w->wall_type[wu_id(w, x, y)] = t;
    tr_tick_dirty_xy(x, y);
}

static inline int32_t wu_frame_x(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[wu_id(w, x, y)].frame_x;
}

static inline int32_t wu_frame_y(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[wu_id(w, x, y)].frame_y;
}

static inline void wu_set_frame_x(tr_world_t *w, int32_t x, int32_t y, int16_t v)
{
    w->state[wu_id(w, x, y)].frame_x = v;
    tr_tick_dirty_xy(x, y);
}

static inline void wu_set_frame_y(tr_world_t *w, int32_t x, int32_t y, int16_t v)
{
    w->state[wu_id(w, x, y)].frame_y = v;
    tr_tick_dirty_xy(x, y);
}

static inline int wu_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits = w->state[wu_id(w, x, y)].bits;
    return (int)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static inline int wu_half(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[wu_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static inline int wu_top_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s = wu_slope(w, x, y);
    return s == 1 || s == 2;
}

static inline int wu_bottom_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s = wu_slope(w, x, y);
    return s == 3 || s == 4;
}

static inline int wu_solid(const tr_tick_sim_t *sim, uint16_t t)
{
    if (t >= 699) return 0;
    return sim->world.tile_solid[t] != 0;
}

static inline int wu_solid_top(const tr_tick_sim_t *sim, uint16_t t)
{
    if (t >= 699) return 0;
    return sim->world.tile_solid_top[t] != 0;
}

/* WorldGen.SolidTile WorldGen.cs:51917. */
static inline int wu_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    uint16_t t;
    if (!wu_in_array(w, x, y)) return 1;
    if (!wu_active(w, x, y)) return 0;
    t = wu_type(w, x, y);
    if (!wu_solid(sim, t) || wu_solid_top(sim, t)) return 0;
    if (wu_half(w, x, y) || wu_slope(w, x, y) != 0) return 0;
    if (wu_inactive(w, x, y)) return 0;
    return 1;
}

static inline int wu_alch(const tr_tick_sim_t *sim, uint16_t t)
{
    if (t >= 699) return 0;
    return sim->world.tile_alch[t] != 0;
}

static inline int wu_moss(const tr_tick_sim_t *sim, uint16_t t)
{
    if (t >= 699) return 0;
    return sim->world.tile_moss[t] != 0;
}

static inline int wu_cut(const tr_tick_sim_t *sim, uint16_t t)
{
    if (t >= 699) return 0;
    return sim->world.tile_cut[t] != 0;
}

static inline void wu_copy_paint(tr_world_t *w, int32_t dx, int32_t dy,
                                 int32_t sx, int32_t sy)
{
    size_t di = wu_id(w, dx, dy);
    size_t si = wu_id(w, sx, sy);
    uint32_t db = w->state[di].bits;
    uint32_t sb = w->state[si].bits;
    db = (db & ~TR_STATE_COLOR_MASK) | (sb & TR_STATE_COLOR_MASK);
    w->state[di].bits = db;
    w->visibility[di] = (uint8_t)((w->visibility[di] & (uint8_t)~(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT))
        | (w->visibility[si] & (uint8_t)(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT)));
    tr_tick_dirty_xy(dx, dy);
}

static inline tr_ck_value_t *wu_work(tr_tick_sim_t *sim, int idx)
{
    tr_ck_section_t *sec;
    if (!sim || !sim->ck) return NULL;
    sec = &sim->ck->bin_section[TR_WU_WORK_SEC];
    if (idx < 0 || idx >= sec->field_count) return NULL;
    return &sec->fields[idx].value;
}

static inline int32_t wu_work_i32(tr_tick_sim_t *sim, int idx)
{
    tr_ck_value_t *v = wu_work(sim, idx);
    if (!v || v->kind != TR_CK_KIND_I32) return 0;
    return v->u.i32;
}

static inline int wu_work_bool(tr_tick_sim_t *sim, int idx)
{
    tr_ck_value_t *v = wu_work(sim, idx);
    if (!v || v->kind != TR_CK_KIND_BOOL) return 0;
    return v->b ? 1 : 0;
}

static inline int wu_set_work_i32(tr_tick_sim_t *sim, int idx, int32_t x)
{
    tr_ck_value_t *v = wu_work(sim, idx);
    if (!v || v->kind != TR_CK_KIND_I32) return -1;
    v->u.i32 = x;
    return 0;
}

static inline int wu_set_work_bool(tr_tick_sim_t *sim, int idx, int x)
{
    tr_ck_value_t *v = wu_work(sim, idx);
    if (!v || v->kind != TR_CK_KIND_BOOL) return -1;
    v->b = x ? 1u : 0u;
    return 0;
}

/* Main.liquid / Main.liquidBuffer live as typed copies in the sim
 * (tr_tick_sim_load, tr_tick_sim_store); the tick never touches the tree
 * arrays. Bounds follow the tree array lengths recorded at load, so a slot
 * the tree could not serve fails exactly as before. */
static inline tr_worldgen_liquid_t *wu_liq_obj(tr_tick_sim_t *sim, int32_t slot)
{
#ifdef TG_LIQ_TOUCH
    TG_LIQ_TOUCH(sim); /* GPU builds: a following world takes its own list first */
#endif
    if (!sim || slot < 0 || slot >= sim->liquid_state.n) return NULL;
    return &sim->liquid_state.arr[slot];
}

static inline tr_worldgen_liquid_buffer_t *wu_lbuf_obj(tr_tick_sim_t *sim, int32_t slot)
{
#ifdef TG_LIQ_TOUCH
    TG_LIQ_TOUCH(sim);
#endif
    if (!sim || slot < 0 || slot >= sim->liquid_state.buf_n) return NULL;
    return &sim->liquid_state.buf[slot];
}

static inline int32_t wu_main(tr_tick_sim_t *sim, int32_t maxv, uint32_t site)
{
    return tr_rng_next_max(&sim->main_rand, maxv, site);
}

static inline int32_t wu_main_range(tr_tick_sim_t *sim, int32_t lo, int32_t hi, uint32_t site)
{
    return tr_rng_next_range(&sim->main_rand, lo, hi, site);
}

static inline int32_t wu_gen(tr_tick_sim_t *sim, int32_t maxv, uint32_t site)
{
    return tr_rng_next_max(&sim->gen_rand, maxv, site);
}

static inline int32_t wu_gen_range(tr_tick_sim_t *sim, int32_t lo, int32_t hi, uint32_t site)
{
    return tr_rng_next_range(&sim->gen_rand, lo, hi, site);
}

static inline double wu_gen_double(tr_tick_sim_t *sim, uint32_t site)
{
    return tr_rng_next_double(&sim->gen_rand, site);
}

static inline int32_t wu_underworld_layer(const tr_tick_sim_t *sim)
{
    return sim->world.max_tiles_y - 200;
}

/* WorldGen.PlayerLOS WorldGen.cs:51261 (tile_growth.c). */
int tr_world_player_los(const tr_tick_sim_t *sim, int32_t i, int32_t j);

#endif
