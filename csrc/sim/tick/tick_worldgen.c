/* Tick adapter for worldgen_tile_core.c. Bind checkpoint tiles, RNG, and
 * liquid queues onto a process-lifetime worldgen sim. No heap in the phase. */

#include "terraria/tick_worldgen.h"

#include "world_update_priv.h"
#include "terraria/tick_profile.h"

#include "terraria/item/item.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/numeric.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/collision_query.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world/wiring.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_pass_085_dye_plants.h"
#include "terraria/worldgen_pass_089_jungle_plants.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_minecart.h"
#include "terraria/world/game_mode.h"
#include "terraria/worldgen_convert.h"
#include "terraria/wall_frame.h"
#include "terraria/worldgen_place_wall.h"
#include "terraria/world/orb_smash.h"
#include "terraria/world/wiring.h"
#include "terraria/world/tile_drops.h"
#include "terraria/world/tile_dust.h"
#include "terraria/world/pylon_system.h"
#include "terraria/player/player.h"

#include <math.h>
#include <string.h>

/* Per thread: the worldgen view of one sim, rebuilt by every
 * tr_tick_wg_attach and dropped by tr_tick_wg_detach around each call, so
 * nothing carries from one sim or call to the next (and threads stepping
 * different sims each attach their own). Its liquid lists are the sim's
 * own (sim->liquid_state), updated in place as Liquid.cs updates
 * Main.liquid and Main.liquidBuffer. */
static _Thread_local tr_worldgen_sim_t s_wg;
static _Thread_local tr_tick_sim_t *s_tick;
static _Thread_local int s_attached;
static _Thread_local tr_tick_checkpoint_t *s_dirty_ck;

/* Bindings nest: tr_tick_run_in_world binds for the whole tick, and the
 * world updaters that bind around their own writes (meteor, hardmode,
 * UpdateWorld, AI 155) restore the outer binding when they unbind instead
 * of dropping it. An unbound tick lost the dirty marks of every tile write
 * outside those updaters (wiring from a player's lever, for one), so the
 * cached chunk digests and the state log went stale. */
enum { TR_DIRTY_STACK = 16 };
/* Per thread: part of the tr_tick_wg_attach bracket above. */
static _Thread_local tr_tick_checkpoint_t *s_dirty_stack[TR_DIRTY_STACK];
static _Thread_local int s_dirty_depth;

void tr_tick_dirty_bind(tr_tick_sim_t *sim)
{
    if (s_dirty_depth < TR_DIRTY_STACK)
        s_dirty_stack[s_dirty_depth] = s_dirty_ck;
    s_dirty_depth++;
    s_dirty_ck = (sim && sim->ck) ? sim->ck : NULL;
}

void tr_tick_dirty_unbind(void)
{
    if (s_dirty_depth > 0)
        s_dirty_depth--;
    s_dirty_ck = (s_dirty_depth > 0 && s_dirty_depth <= TR_DIRTY_STACK)
                     ? s_dirty_stack[s_dirty_depth] : NULL;
}

void tr_tick_dirty_xy(int32_t x, int32_t y)
{
    if (s_dirty_ck)
        tr_tick_mark_tile_dirty(s_dirty_ck, x, y);
}

int tr_tick_wg_copy_players(tr_cq_entity_t *dst, int32_t cap)
{
    int32_t i;
    int32_t n;

    /* Collision.EmptyTile player loop Collision.cs 960. */
    n = 0;
    if (!dst || cap <= 0 || !s_tick)
        return 0;
    for (i = 0; i < s_tick->player_count && i < TR_TICK_SIM_PLAYER_CAP
         && n < cap; i++) {
        const tr_tick_player_t *p = &s_tick->players[i];

        dst[n].active = p->active ? 1 : 0;
        dst[n].dead = p->dead ? 1 : 0;
        dst[n].ghost = p->ghost ? 1 : 0;
        dst[n].x = tr_f32_to_i32(p->position.x);
        dst[n].y = tr_f32_to_i32(p->position.y);
        dst[n].width = p->width;
        dst[n].height = p->height;
        n++;
    }
    return n;
}

int tr_tick_wg_copy_npcs(tr_cq_entity_t *dst, int32_t cap)
{
    int32_t i;
    int32_t n;

    /* Collision.EmptyTile NPC loop Collision.cs 971-974 over Main.npc. */
    if (!dst || cap <= 0 || !s_tick)
        return -1;
    n = 0;
    for (i = 0; i < s_tick->npc_count && i < 200 && n < cap; i++) {
        const tr_tick_npc_t *o = &s_tick->npcs[i];

        if (!o->active)
            continue;
        dst[n].active = 1;
        dst[n].dead = 0;
        dst[n].ghost = 0;
        dst[n].x = tr_f32_to_i32(o->position.x);
        dst[n].y = tr_f32_to_i32(o->position.y);
        dst[n].width = o->width;
        dst[n].height = o->height;
        n++;
    }
    return n;
}

static void mark_radius(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t r)
{
    int32_t dx, dy;
    if (!sim || !sim->ck)
        return;
    for (dx = -r; dx <= r; dx++) {
        for (dy = -r; dy <= r; dy++)
            tr_tick_mark_tile_dirty(sim->ck, x + dx, y + dy);
    }
}

static int map_rc(tr_tick_sim_t *tick, int rc, int line, const char *what,
                  int32_t x, int32_t y)
{
    if (rc == TR_WG_OK)
        return TR_TICK_OK;
    if (rc == TR_WG_CS_EXCEPTION)
        return tr_tick_sim_fail(tick, TR_TICK_ERR_STATE,
                                "WorldGen.cs:%d %s C# exception at %d,%d",
                                line, what, x, y);
    if (rc == TR_WG_ERR_UNIMPLEMENTED)
        return tr_tick_sim_fail(tick, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED WorldGen.cs:%d %s at %d,%d",
                                line, what, x, y);
    return tr_tick_sim_fail(tick, TR_TICK_ERR_STATE,
                            "WorldGen.cs:%d %s rc=%d at %d,%d",
                            line, what, rc, x, y);
}

static int copy_liquids_in(tr_tick_sim_t *sim)
{
    int32_t n;
    int32_t i;
    int32_t cap;

    n = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID);
    if (n < 0)
        n = 0;
    cap = (int32_t)TR_WG_LIQUID_CAP;
    if (n > cap)
        n = cap;
    s_wg.liquid.num_liquid = n;
    s_wg.liquid.cur_max_liquid = wu_work_i32(sim, TR_WU_FLD_CUR_MAX);
    if (s_wg.liquid.cur_max_liquid <= 0)
        s_wg.liquid.cur_max_liquid = n + 1;
    s_wg.liquid.max_liquid = s_wg.liquid.cur_max_liquid;
    s_wg.liquid.skip_count = wu_work_i32(sim, TR_WU_FLD_SKIP_COUNT);
    s_wg.liquid.stuck = wu_work_bool(sim, TR_WU_FLD_STUCK) ? true : false;
    s_wg.liquid.stuck_count = wu_work_i32(sim, TR_WU_FLD_STUCK_COUNT);
    s_wg.liquid.stuck_amount = wu_work_i32(sim, TR_WU_FLD_STUCK_AMOUNT);
    s_wg.liquid.cycles = wu_work_i32(sim, TR_WU_FLD_CYCLES);
    s_wg.liquid.quick_fall = wu_work_bool(sim, TR_WU_FLD_QUICK_FALL) ? true : false;
    s_wg.liquid.quick_settle = wu_work_bool(sim, TR_WU_FLD_QUICK_SETTLE) ? true : false;
    s_wg.liquid.wet_counter = wu_work_i32(sim, TR_WU_FLD_WET_COUNTER);
    s_wg.liquid.panic_counter = wu_work_i32(sim, TR_WU_FLD_PANIC_COUNTER);
    s_wg.liquid.panic_mode = wu_work_bool(sim, TR_WU_FLD_PANIC_MODE) ? true : false;
    s_wg.liquid.panic_y = wu_work_i32(sim, TR_WU_FLD_PANIC_Y);
    s_wg.num_liquid_buffer = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER);
    if (s_wg.num_liquid_buffer < 0)
        s_wg.num_liquid_buffer = 0;
    if (s_wg.num_liquid_buffer > TR_WG_LIQUID_BUFFER_CAP)
        s_wg.num_liquid_buffer = TR_WG_LIQUID_BUFFER_CAP;
    /* Only [0, num_liquid_buffer) is read: AddBuffer writes slot num
     * before counting it and the settle loop reads below the count. The
     * 400 KB clear per attach is not needed. */
    /* Slots at or past the loaded tree length read as zeroes, as the by-name
     * tree fetch did (wu_liq_field of a missing element). */
    if (s_wg.num_liquid_buffer > TR_TICK_LIQUID_BUFFER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED numLiquidBuffer %d past the sim's %d",
                                (int)s_wg.num_liquid_buffer, (int)TR_TICK_LIQUID_BUFFER_CAP);
    for (i = sim->liquid_state.buf_n; i < s_wg.num_liquid_buffer; i++) {
        sim->liquid_state.buf[i].x = 0;
        sim->liquid_state.buf[i].y = 0;
    }
    for (i = sim->liquid_state.n; i < n; i++) {
        sim->liquid_state.arr[i].delay = 0;
        sim->liquid_state.arr[i].kill = 0;
        sim->liquid_state.arr[i].x = 0;
        sim->liquid_state.arr[i].y = 0;
    }
    return TR_TICK_OK;
}

static int copy_liquids_out(tr_tick_sim_t *sim)
{
    int32_t n = s_wg.liquid.num_liquid;
    tr_ck_section_t *sec;

    if (n < 0)
        n = 0;
    /* Projectile/item phases skip work.bin when the after digest matches.
     * AddWater is then a no-op on an empty queue; do not fail-close a
     * missing Liquid.numLiquid field. */
    sec = (sim && sim->ck) ? &sim->ck->bin_section[TR_WU_WORK_SEC] : NULL;
    if (!sec || sec->field_count <= TR_WU_FLD_NUM_LIQUID)
        return TR_TICK_OK;
    if (wu_set_work_i32(sim, TR_WU_FLD_NUM_LIQUID, n) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "numLiquid store");
    wu_set_work_i32(sim, TR_WU_FLD_CUR_MAX, s_wg.liquid.cur_max_liquid);
    wu_set_work_i32(sim, TR_WU_FLD_SKIP_COUNT, s_wg.liquid.skip_count);
    wu_set_work_bool(sim, TR_WU_FLD_STUCK, s_wg.liquid.stuck ? 1 : 0);
    wu_set_work_i32(sim, TR_WU_FLD_STUCK_COUNT, s_wg.liquid.stuck_count);
    wu_set_work_i32(sim, TR_WU_FLD_STUCK_AMOUNT, s_wg.liquid.stuck_amount);
    wu_set_work_i32(sim, TR_WU_FLD_CYCLES, s_wg.liquid.cycles);
    wu_set_work_bool(sim, TR_WU_FLD_QUICK_FALL, s_wg.liquid.quick_fall ? 1 : 0);
    wu_set_work_bool(sim, TR_WU_FLD_QUICK_SETTLE, s_wg.liquid.quick_settle ? 1 : 0);
    wu_set_work_i32(sim, TR_WU_FLD_WET_COUNTER, s_wg.liquid.wet_counter);
    wu_set_work_i32(sim, TR_WU_FLD_PANIC_COUNTER, s_wg.liquid.panic_counter);
    wu_set_work_bool(sim, TR_WU_FLD_PANIC_MODE, s_wg.liquid.panic_mode ? 1 : 0);
    wu_set_work_i32(sim, TR_WU_FLD_PANIC_Y, s_wg.liquid.panic_y);
    wu_set_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER, s_wg.num_liquid_buffer);
    /* The lists were updated in place; counts past the loaded tree arrays
     * have no tree element to store into. */
    if (s_wg.num_liquid_buffer > sim->liquid_state.buf_n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.liquidBuffer[%d] missing",
                                sim->liquid_state.buf_n);
    if (n > sim->liquid_state.n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.liquid[%d] missing", sim->liquid_state.n);
    return TR_TICK_OK;
}

int tr_tick_wg_is_attached(const tr_tick_sim_t *sim)
{
    return (s_attached && s_tick == sim) ? 1 : 0;
}

int tr_tick_wg_attach(tr_tick_sim_t *sim)
{
    if (!sim || !sim->ck)
        return TR_TICK_ERR_ARG;
    if (s_attached && s_tick == sim)
        return TR_TICK_OK;
    if (s_attached)
        tr_tick_wg_detach(s_tick);

    memset(&s_wg, 0, sizeof(s_wg));
    s_wg.world = &sim->ck->world;
    s_wg.identity.max_tiles_x = sim->world.max_tiles_x;
    s_wg.identity.max_tiles_y = sim->world.max_tiles_y;
    s_wg.identity.dedicated_server = true;
    s_wg.identity.remix = sim->world.remix_world ? true : false;
    s_wg.identity.drunk = sim->world.drunk_world ? true : false;
    s_wg.identity.dont_starve = sim->world.dont_starve_world ? true : false;
    s_wg.identity.tenth_anniversary = sim->world.tenth_anniversary_world ? true : false;
    s_wg.identity.not_the_bees = sim->world.not_the_bees_world ? true : false;
    s_wg.identity.for_the_worthy = sim->world.get_good_world ? true : false;
    s_wg.identity.zenith = sim->world.zenith_world ? true : false;
    s_wg.gen = sim->world.world_gen_gen ? true : false;
    s_wg.no_tile_actions = sim->world.world_gen_no_tile_actions ? true : false;
    s_wg.main_hard_mode = sim->world.hard_mode ? true : false;
    s_wg.main_halloween = sim->world.halloween ? true : false;
    s_wg.generating_world = sim->world.world_gen_generating_world ? true : false;
    s_wg.skip_framing_during_gen = sim->world.world_gen_skip_framing_during_gen ? true : false;
    s_wg.destroy_object = sim->world.world_gen_destroy_object ? true : false;
    s_wg.merge_up = sim->world.world_gen_merge_up ? true : false;
    s_wg.merge_down = sim->world.world_gen_merge_down ? true : false;
    s_wg.merge_left = sim->world.world_gen_merge_left ? true : false;
    s_wg.merge_right = sim->world.world_gen_merge_right ? true : false;
    s_wg.crimson = sim->world.world_gen_crimson ? true : false;
    s_wg.main_world_surface = sim->world.world_surface;
    s_wg.main_rock_layer = sim->world.rock_layer;
    s_wg.tile_solid = sim->world.tile_solid;
    s_wg.tile_solid_len = 699;
    s_wg.tile_solid_top = sim->world.tile_solid_top;
    s_wg.tile_solid_top_len = 699;
    s_wg.tile_lava_death = sim->world.tile_lava_death;
    s_wg.tile_lava_death_len = 699;
    s_wg.tile_water_death = sim->world.tile_water_death;
    s_wg.tile_water_death_len = 699;
    s_wg.liquids = sim->liquid_state.arr;
    s_wg.liquid_cap = TR_WG_LIQUID_CAP;
    s_wg.liquid_buffer = sim->liquid_state.buf;
    s_wg.liquid_buffer_cap = TR_TICK_LIQUID_BUFFER_CAP;
    if (copy_liquids_in(sim) != TR_TICK_OK)
        return TR_TICK_ERR_UNIMPLEMENTED;
    s_tick = sim;
    s_attached = 1;
    return TR_TICK_OK;
}

tr_tick_sim_t *tr_tick_wg_current(void)
{
    return s_attached ? s_tick : NULL;
}

void tr_tick_wg_detach(tr_tick_sim_t *sim)
{
    if (!s_attached || !sim)
        return;
    sim->world.world_gen_destroy_object = s_wg.destroy_object ? 1u : 0u;
    sim->world.world_gen_no_tile_actions = s_wg.no_tile_actions ? 1u : 0u;
    sim->world.world_gen_merge_up = s_wg.merge_up ? 1u : 0u;
    sim->world.world_gen_merge_down = s_wg.merge_down ? 1u : 0u;
    sim->world.world_gen_merge_left = s_wg.merge_left ? 1u : 0u;
    sim->world.world_gen_merge_right = s_wg.merge_right ? 1u : 0u;
    copy_liquids_out(sim);
    s_attached = 0;
    s_tick = NULL;
}

static void sync_rng_in(tr_tick_sim_t *sim)
{
    s_wg.gen_rand = sim->gen_rand;
    s_wg.main_rand = sim->main_rand;
    s_wg.destroy_object = sim->world.world_gen_destroy_object ? true : false;
    s_wg.no_tile_actions = sim->world.world_gen_no_tile_actions ? true : false;
    s_wg.main_hard_mode = sim->world.hard_mode ? true : false;
    s_wg.main_halloween = sim->world.halloween ? true : false;
    s_wg.merge_up = sim->world.world_gen_merge_up ? true : false;
    s_wg.merge_down = sim->world.world_gen_merge_down ? true : false;
    s_wg.merge_left = sim->world.world_gen_merge_left ? true : false;
    s_wg.merge_right = sim->world.world_gen_merge_right ? true : false;
}

static void sync_rng_out(tr_tick_sim_t *sim)
{
    sim->gen_rand = s_wg.gen_rand;
    sim->main_rand = s_wg.main_rand;
    sim->world.world_gen_destroy_object = s_wg.destroy_object ? 1u : 0u;
    sim->world.world_gen_no_tile_actions = s_wg.no_tile_actions ? 1u : 0u;
    sim->world.world_gen_merge_up = s_wg.merge_up ? 1u : 0u;
    sim->world.world_gen_merge_down = s_wg.merge_down ? 1u : 0u;
    sim->world.world_gen_merge_left = s_wg.merge_left ? 1u : 0u;
    sim->world.world_gen_merge_right = s_wg.merge_right ? 1u : 0u;
}

int tr_tick_square_tile_frame_reset(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                    int reset_frame)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    /* SquareTileFrame is a 3x3 of TileFrame. Radius 2 covers the 5x5
     * neighborhood TileFrame can write for merge/large frames. */
    mark_radius(sim, i, j, 2);
    tprof_begin(TPROF_SQFRAME);
    rc = tr_worldgen_square_tile_frame(&s_wg, i, j, reset_frame ? 1 : 0);
    tprof_end(TPROF_SQFRAME);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 59379, "SquareTileFrame", i, j);
}

int tr_tick_square_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    return tr_tick_square_tile_frame_reset(sim, i, j, 1);
}

int tr_tick_tile_frame_ex(tr_tick_sim_t *sim, int32_t i, int32_t j,
                          int reset_frame)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, i, j, 2);
    tprof_begin(TPROF_TILEFRAME);
    rc = tr_worldgen_tile_frame(&s_wg, i, j, reset_frame);
    tprof_end(TPROF_TILEFRAME);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 60252, "TileFrame", i, j);
}

int tr_tick_smooth_slope(tr_tick_sim_t *sim, int32_t i, int32_t j, int apply_to_neighbors)
{
    /* Tile.SmoothSlope Tile.cs 669-736 (sync is a netMode 0 no-op). */
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, i, j, 2);
    rc = tr_worldgen_smooth_slope(&s_wg, i, j, apply_to_neighbors);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 669, "Tile.SmoothSlope", i, j);
}

int tr_tick_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    return tr_tick_tile_frame_ex(sim, i, j, 1);
}

int tr_tick_wall_frame(tr_tick_sim_t *sim, int32_t i, int32_t j,
                       int reset_frame)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, i, j, 1);
    rc = tr_worldgen_wall_frame(&s_wg, i, j, reset_frame != 0);
    if (rc == TR_WG_ERR_RANGE)
        rc = TR_WG_OK;
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 320, "WallFrame", i, j);
}

int tr_tick_square_wall_frame(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, i, j, 1);
    rc = tr_worldgen_square_wall_frame(&s_wg, i, j, true);
    if (rc == TR_WG_ERR_RANGE)
        rc = TR_WG_OK;
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 59392, "SquareWallFrame", i, j);
}

int tr_tick_square_wall_frame_reset(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                    int reset_frame)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, i, j, 1);
    rc = tr_worldgen_square_wall_frame(&s_wg, i, j, reset_frame ? true : false);
    if (rc == TR_WG_ERR_RANGE)
        rc = TR_WG_OK;
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 59392, "SquareWallFrame", i, j);
}

int tr_tick_range_frame(tr_tick_sim_t *sim, int32_t start_x, int32_t start_y,
                        int32_t end_x, int32_t end_y)
{
    int rc;
    int attached_here = 0;
    int32_t x;
    int32_t y;
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    x0 = start_x < end_x ? start_x : end_x;
    x1 = start_x > end_x ? start_x : end_x;
    y0 = start_y < end_y ? start_y : end_y;
    y1 = start_y > end_y ? start_y : end_y;
    for (x = x0 - 1; x <= x1 + 1; x++) {
        for (y = y0 - 1; y <= y1 + 1; y++)
            tr_tick_mark_tile_dirty(sim->ck, x, y);
    }
    rc = tr_worldgen_range_frame(&s_wg, start_x, start_y, end_x, end_y);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 59551, "RangeFrame", start_x, start_y);
}

int tr_tick_kill_tile_noitem(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, x, y, 8);
    /* PlaceJunglePlant uses noItem true. kill_tile_basic skips drops, matching
     * noItem and the worldgen gen=true path. WorldGen.cs:46207 / 33115. */
    rc = tr_worldgen_kill_tile_basic(&s_wg, x, y);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 46207, "KillTile", x, y);
}

static int count_npc_type(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int n = 0;
    int32_t cap = sim->npc_count;
    if (cap > TR_TICK_SIM_NPC_CAP)
        cap = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < cap; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            n++;
    }
    return n;
}

static int32_t player_for_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Player.FindClosest Player.cs:3342. Manhattan from tile center. */
    int32_t result = 0;
    int32_t i;
    float best = -1.0f;
    float cx = (float)(x * 16 + 8);
    float cy = (float)(y * 16 + 8);

    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        if (sim->players[i].active) {
            result = i;
            break;
        }
    }
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        float d;
        if (!p->active || p->dead)
            continue;
        d = (p->position.x + (float)(p->width / 2) - cx);
        if (d < 0.0f)
            d = -d;
        {
            float dy = p->position.y + (float)(p->height / 2) - cy;
            if (dy < 0.0f)
                dy = -dy;
            d += dy;
        }
        if (best < 0.0f || d < best) {
            best = d;
            result = i;
        }
    }
    return result;
}

static int drop_bait_spawn(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type)
{
    int32_t slot;
    int rc;
    tr_tick_npc_t *n;

    /* KillTile_DropBait NPC.NewNPC WorldGen.cs 48871 / 48884. */
    rc = tr_npc_new(sim, x * 16 + 10, y * 16, type, 0, 0.0f, 0.0f, 0.0f, 0.0f,
                    255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP)
        return TR_TICK_OK;
    n = &sim->npcs[slot];
    rc = tr_npc_target_closest(sim, n, 1);
    if (rc != TR_TICK_OK)
        return rc;
    n->velocity.y = (float)wu_gen_range(sim, -50, -21, 48873u) * 0.1f;
    n->velocity.x = (float)wu_gen_range(sim, 0, 26, 48874u) * 0.1f
        * (float)(-n->direction);
    n->direction = -n->direction;
    n->net_update = 1;
    return TR_TICK_OK;
}

static int32_t shake_closest_roll_luck(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                       int32_t range, uint32_t site);

static int drop_bait_or_unimp(tr_tick_sim_t *sim, int32_t x, int32_t y,
                              int32_t type)
{
    /* KillTile_DropBait WorldGen.cs 48789-48920. TileLoader.DropCritterChance
     * is a no-op without mods. Gold critters use Player.GetClosestRollLuck. */
    int32_t num = -1;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int32_t num6;
    int32_t closest;
    int32_t frame_x = 0;
    int32_t frame_y = 0;
    int flower;
    int n_grub;
    int rc;
    const tr_world_t *w = wu_wc(sim);
    const tr_tick_player_t *pl;

    switch (type) {
    case 3: case 61: case 62: case 73: case 74: case 185: case 186: case 187:
    case 233: case 637:
        break;
    default:
        return TR_TICK_OK;
    }
    if (wu_in_array(w, x, y)) {
        frame_x = wu_frame_x(w, x, y);
        frame_y = wu_frame_y(w, x, y);
    }
    closest = player_for_tile(sim, x, y);
    if (closest < 0 || closest >= TR_TICK_SIM_PLAYER_CAP)
        closest = 0;
    pl = &sim->players[closest];
    flower = pl->flower_boots && frame_x >= 108;
    if (type == 3) {
        num = 400;
        num2 = 100;
        if (flower) { num *= 10000; num2 *= 10000; }
    }
    if (type == 73) {
        num = 200;
        num2 = 50;
        if (flower) { num *= 10000; num2 *= 10000; }
    }
    if (type == 637) {
        num4 = 100;
        if (flower) num4 *= 10000;
    }
    if (type == 61) {
        num3 = 80;
        if (flower) num3 *= 10000;
    }
    if (type == 74) {
        num3 = 40;
        if (flower) num3 *= 10000;
    }
    if (type == 62)
        num3 = 250;
    if (type == 185) {
        if (frame_y == 0 && frame_x < 214)
            num = 6;
        if (frame_y == 18 && (frame_x < 214 || frame_x >= 1368))
            num = 6;
    } else if (type == 186) {
        if (frame_x >= 378 && frame_x <= 700)
            num = 6;
    } else if (type == 187) {
        if (frame_x >= 756 && frame_x <= 916)
            num = 6;
        if (frame_x <= 322)
            num = 6;
    } else if (type == 233) {
        num3 = 10;
    }
    num6 = 357;
    if ((pl->zone4.value & (uint8_t)(1u << 6)) != 0)
        num6 = 606; /* ZoneGraveyard */
    if (num > 0 && count_npc_type(sim, num6) < 5
        && wu_gen(sim, num, 48866u) == 0) {
        int32_t spawn = num6;
        if (num6 == 357
            && shake_closest_roll_luck(sim, x, y, sim->world.npc_gold_critter_chance,
                                       48868u) == 0)
            spawn = 448;
        rc = drop_bait_spawn(sim, x, y, spawn);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (num2 > 0 && count_npc_type(sim, 377) < 5
        && wu_gen(sim, num2, 48879u) == 0) {
        int32_t spawn = 377;
        if (shake_closest_roll_luck(sim, x, y, sim->world.npc_gold_critter_chance,
                                    48881u) == 0)
            spawn = 446;
        rc = drop_bait_spawn(sim, x, y, spawn);
        if (rc != TR_TICK_OK)
            return rc;
    }
    n_grub = count_npc_type(sim, 485) + count_npc_type(sim, 486)
        + count_npc_type(sim, 487);
    if (num3 > 0 && n_grub < 8 && wu_gen(sim, num3, 48892u) == 0) {
        int32_t spawn = 485;
        if (wu_gen(sim, 4, 48894u) == 0)
            spawn = 486;
        if (wu_gen(sim, 12, 48897u) == 0)
            spawn = 487;
        rc = drop_bait_spawn(sim, x, y, spawn);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (num4 > 0 && count_npc_type(sim, 654) + count_npc_type(sim, 653) < 8
        && wu_gen(sim, num4, 48908u) == 0) {
        int32_t spawn = 653;
        if (wu_gen(sim, 2, 48910u) == 0)
            spawn = 654;
        rc = drop_bait_spawn(sim, x, y, spawn);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int get_item_drops(tr_tick_sim_t *sim, int32_t x, int32_t y,
                          int32_t type, int32_t frame_x, int32_t frame_y,
                          int32_t *drop_item, int32_t *drop_stack,
                          int32_t *secondary_item, int32_t *secondary_stack)
{
    /* KillTile_GetItemDrops WorldGen.cs 46605. Body in tile_drops.c. */
    return tr_world_kill_tile_get_item_drops(sim, x, y, type, frame_x, frame_y,
                                             drop_item, drop_stack,
                                             secondary_item, secondary_stack);
}

static int drop_kill_item(tr_tick_sim_t *sim, int32_t x, int32_t y,
                          int32_t type, int32_t stack)
{
    int rc;
    int32_t slot;

    if (type <= 0)
        return TR_TICK_OK;
    rc = tr_item_new_item(sim, x * 16, y * 16, 16, 16, type, stack, -1, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot >= 0 && slot < TR_TICK_SIM_ITEM_CAP) {
        rc = tr_item_try_combining_into_nearby(sim, slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* NewItem used sim->main_rand; keep the worldgen copy in step. */
    s_wg.main_rand = sim->main_rand;
    return TR_TICK_OK;
}

/* WorldGen.KillWall_DropItems WorldGen.cs 43731-43736: a bare Item.NewItem. Unlike the
 * KillTile drops (WorldGen.cs:46594) it does not TryCombiningIntoNearbyItems
 * at spawn; the item merges on its own UpdateItem. */
static int drop_wall_item(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type)
{
    int rc;
    int32_t slot;

    if (type <= 0)
        return TR_TICK_OK;
    rc = tr_item_new_item(sim, x * 16, y * 16, 16, 16, type, 1, -1, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    s_wg.main_rand = sim->main_rand;
    return TR_TICK_OK;
}

static int kill_tile_weapon_rack(tr_tick_sim_t *sim, int32_t i, int32_t j);
static int kill_tile_mannequin(tr_tick_sim_t *sim, int32_t i, int32_t j);

int tr_tick_kill_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int no_item;
    int fossil_done;
    int dust_ran = 0;
    int rc;
    int attached_here = 0;
    const tr_world_t *w;
    int32_t type = -1;
    int32_t drop_item;
    int32_t drop_stack;
    int32_t secondary_item;
    int32_t secondary_stack;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
        sync_rng_in(sim);
    } else {
        /* TileFrame already owns s_wg RNG; copy it onto the tick sim so
         * DropBait/GetItemDrops continue the same stream. */
        sim->gen_rand = s_wg.gen_rand;
        sim->main_rand = s_wg.main_rand;
    }
    w = wu_wc(sim);
    if (wu_in_array(w, x, y) && wu_active(w, x, y) && y >= 1) {
        /* CheckTileBreakability before any drop. WorldGen.cs 46224-46229:
         * 1 turns the call into fail:true, 2 returns. */
        int32_t br = 0;
        s_wg.gen_rand = sim->gen_rand;
        s_wg.main_rand = sim->main_rand;
        rc = tr_worldgen_check_tile_breakability(&s_wg, x, y, &br);
        if (rc < 0 || br != 0) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            if (rc < 0)
                return map_rc(sim, rc, 46224, "CheckTileBreakability", x, y);
            if (br == 2)
                return TR_TICK_OK;
            return tr_tick_kill_tile_fail(sim, x, y);
        }
    }
    rc = kill_tile_mannequin(sim, x, y);
    if (rc == TR_TICK_OK)
        rc = kill_tile_weapon_rack(sim, x, y);
    if (rc == TR_TICK_OK && wu_in_array(w, x, y) && wu_active(w, x, y)
        && wu_type(w, x, y) == 520) {
        /* WorldGen.cs 46371-46379: a platter holding food drops it and
         * KillTile returns. */
        int frc = tr_worldgen_food_platter_te(&s_wg, x, y, 0);
        if (frc < 0)
            rc = TR_TICK_ERR_UNIMPLEMENTED;
        else if (frc > 0) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return TR_TICK_OK;
        }
    }
    if (rc != TR_TICK_OK) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return rc;
    }
    if (wu_in_array(w, x, y) && wu_active(w, x, y) && !sim->world.world_gen_gen) {
        /* KillTile dust (WorldGen.cs 46377-46380) comes before DropBait and
         * DropItems (46521); kill_tile_basic then skips its own loop. */
        int drc;
        s_wg.gen_rand = sim->gen_rand;
        s_wg.main_rand = sim->main_rand;
        drc = tr_worldgen_kill_tile_dust_rolls(&s_wg, x, y, 0);
        sim->gen_rand = s_wg.gen_rand;
        sim->main_rand = s_wg.main_rand;
        if (drc < 0) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return map_rc(sim, drc, 46380, "KillTile_MakeTileDust", x, y);
        }
        dust_ran = 1;
    }
    /* WorldGen.cs 46386: AttemptFossilShattering runs before the drops
     * (46521); kill_tile_basic below must not run it again. */
    fossil_done = 0;
    if (wu_in_array(w, x, y) && wu_active(w, x, y) && wu_type(w, x, y) == 404) {
        int frc;
        s_wg.gen_rand = sim->gen_rand;
        s_wg.main_rand = sim->main_rand;
        mark_radius(sim, x, y, 9);
        frc = tr_worldgen_attempt_fossil_shattering(&s_wg, x, y, 0);
        sim->gen_rand = s_wg.gen_rand;
        sim->main_rand = s_wg.main_rand;
        if (frc < 0) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return map_rc(sim, frc, 46386, "AttemptFossilShattering", x, y);
        }
        fossil_done = 1;
    }
    /* WorldGen.CheckTileBreakability2_ShouldTileSurvive WorldGen.cs 45305-45342
     * (called at 46524): a chest or dresser that still holds items stays.
     * The 470/475 arms already returned at the 46383 test above. */
    if (wu_in_array(w, x, y) && wu_active(w, x, y)
        && (tr_tile_sets_basic_chest((int32_t)wu_type(w, x, y))
            || tr_tile_sets_basic_dresser((int32_t)wu_type(w, x, y)))
        && sim->world.net_mode != 1) {
        int32_t fx = wu_frame_x(w, x, y), fy = wu_frame_y(w, x, y);
        int32_t ox = tr_tile_sets_basic_chest((int32_t)wu_type(w, x, y))
            ? x - (fx / 18) % 2 : x - (fx / 18) % 3;
        int survive = 0;
        rc = tr_player_chest_destroy(sim, ox, y - fy / 18, &survive);
        if (rc != TR_TICK_OK || survive) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
    }
    /* WorldGen.cs 46519-46520: a cobweb on a spider wall drops nothing
     * three times in four. kill_tile_basic below draws that genRand.Next(4)
     * (pass_015_support.c); a cobweb's drops draw no genRand, so peeking a
     * copy of the stream here gives the same value in the same order. */
    no_item = 0;
    if (wu_in_array(w, x, y) && wu_active(w, x, y) && wu_type(w, x, y) == 51
        && wu_wall(w, x, y) == 62) {
        tr_unified_random_t peek = sim->gen_rand.u;
        if (tr_urand_next_max(&peek, 4) != 0)
            no_item = 1;
    }
    if (!no_item && wu_in_array(w, x, y) && wu_active(w, x, y)
        && !sim->world.world_gen_gen && !sim->world.world_gen_stop_drops
        && sim->world.net_mode != 1) {
        type = (int32_t)wu_type(w, x, y);
        rc = drop_bait_or_unimp(sim, x, y, type);
        if (rc != TR_TICK_OK) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
        rc = get_item_drops(sim, x, y, type, wu_frame_x(w, x, y),
                            wu_frame_y(w, x, y), &drop_item, &drop_stack,
                            &secondary_item, &secondary_stack);
        if (rc != TR_TICK_OK) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
        /* DropItems before the tile is cleared. WorldGen.cs 46522 / 46581. */
        rc = drop_kill_item(sim, x, y, drop_item, drop_stack);
        if (rc != TR_TICK_OK) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
        rc = drop_kill_item(sim, x, y, secondary_item, secondary_stack);
        if (rc != TR_TICK_OK) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
    }
    /* DropBait/GetItemDrops used sim streams; SquareTileFrame uses s_wg. */
    s_wg.gen_rand = sim->gen_rand;
    s_wg.main_rand = sim->main_rand;
    mark_radius(sim, x, y, 8);
    /* The dust loop above stands in for kill_tile_basic's own; set the
     * one-shot skip only now, after any shattered neighbours ran theirs. */
    if (dust_ran)
        tr_worldgen_kill_dust_done();
    if (fossil_done)
        tr_worldgen_set_fossil_break(1);
    rc = tr_worldgen_kill_tile_basic(&s_wg, x, y);
    if (fossil_done)
        tr_worldgen_set_fossil_break(0);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 46207, "KillTile", x, y);
}

/* WorldGen.TreeTypes for GetTreeType. WorldGen.cs 45791-45829. */
enum {
    TT_NONE, TT_FOREST, TT_CORRUPT, TT_MUSHROOM, TT_CRIMSON, TT_JUNGLE,
    TT_SNOW, TT_HALLOWED, TT_PALM, TT_PALM_CORRUPT, TT_PALM_CRIMSON,
    TT_PALM_HALLOWED, TT_ASH
};

static int tree_type_of(int32_t t)
{
    switch (t) {
    case 2: case 477: return TT_FOREST;
    case 23: return TT_CORRUPT;
    case 70: return TT_MUSHROOM;
    case 199: return TT_CRIMSON;
    case 60: return TT_JUNGLE;
    case 147: return TT_SNOW;
    case 109: case 492: return TT_HALLOWED;
    case 53: return TT_PALM;
    case 112: return TT_PALM_CORRUPT;
    case 234: return TT_PALM_CRIMSON;
    case 116: return TT_PALM_HALLOWED;
    case 633: return TT_ASH;
    default: return TT_NONE;
    }
}

static int shake_fail(tr_tick_sim_t *sim, const char *what, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented ShakeTree %s WorldGen.cs:%d", what, (int)line);
}

/* Item.NewItem(source, x*16, y*16, 16, 16, type, stack). No combining. */
static int shake_item(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type,
                      int32_t stack)
{
    int32_t slot = -1;
    return tr_item_new_item(sim, x * 16, y * 16, 16, 16, type, stack, -1, &slot);
}

static int shake_npc(tr_tick_sim_t *sim, int32_t px, int32_t py, int32_t type,
                     int32_t *out_slot)
{
    int32_t slot = -1;
    int rc = tr_npc_new(sim, px, py, type, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (out_slot)
        *out_slot = slot;
    return rc;
}

/* Player.GetClosestRollLuck(x, y, range): FindClosest(new Vector2(x*16, y*16),
 * 1, 1).RollLuck(range). Player.cs 15513, 3342, 15501. */
static int32_t shake_closest_roll_luck(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                       int32_t range, uint32_t site)
{
    int32_t result = 0;
    int32_t i;
    float best = -1.0f;
    float cx = (float)(x * 16);
    float cy = (float)(y * 16);
    const tr_tick_player_t *p;
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        if (sim->players[i].active) {
            result = i;
            break;
        }
    }
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        const tr_tick_player_t *q = &sim->players[i];
        float d;
        if (!q->active || q->dead)
            continue;
        d = fabsf(q->position.x + (float)(q->width / 2) - cx)
            + fabsf(q->position.y + (float)(q->height / 2) - cy);
        if (best == -1.0f || d < best) {
            best = d;
            result = i;
        }
    }
    p = &sim->players[result];
    if (p->luck > 0.0f
        && (float)tr_rng_next_double(&sim->main_rand, site) < p->luck)
        return tr_rng_next_max(&sim->main_rand,
                               tr_rng_next_range(&sim->main_rand, range / 2, range, site),
                               site);
    if (p->luck < 0.0f
        && (float)tr_rng_next_double(&sim->main_rand, site) < 0.0f - p->luck)
        return tr_rng_next_max(&sim->main_rand,
                               tr_rng_next_range(&sim->main_rand, range, range * 2, site),
                               site);
    return tr_rng_next_max(&sim->main_rand, range, site);
}

/* Utils.NextVector2Circular(hw, hh) Utils.cs 762-763: NextVector2Unit (one
 * NextFloat) times (hw, hh) times NextFloat. */
static void ash_circular(tr_tick_sim_t *sim, float hw, float hh, uint32_t site,
                         float *ox, float *oy)
{
    float a = 0.0f + 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, site);
    float ux = (float)cos((double)a) * hw;
    float uy = (float)sin((double)a) * hh;
    float f = (float)tr_rng_next_double(&sim->main_rand, site);
    *ox = ux * f;
    *oy = uy * f;
}

/* WorldGen.TreeGrowFX_AshShake WorldGen.cs 17999-18027 */
static int tree_grow_fx_ash(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t height,
                            int hit_tree)
{
    float vx0 = (float)(x * 16) + 8.0f;
    float vy0 = (float)(y * 16) + 8.0f;
    int32_t num, i;
    int rc;

    for (num = 0; num > -height; num--) {
        if (num >= -height / 2 && tr_rng_next_max(&sim->main_rand, 3, 18003u) != 0) {
            int32_t num2 = hit_tree ? 10 : 5;
            for (i = 0; i < num2; i++) {
                int32_t slot = -1;
                float rx = (float)tr_rng_next_double(&sim->main_rand, 18006u) * 60.0f + -30.0f;
                float ry = (float)tr_rng_next_double(&sim->main_rand, 18006u) * 60.0f + -30.0f;
                float px = vx0 + -16.0f + rx;
                float py = vy0 + (float)(num * 16) + ry;
                float cx, cy;
                rc = tr_npc_dust_new(sim, px, py, 4, 4, 31, 0.0f, -3.0f, 100, 0, 0, 0, 0, 1.0f,
                                     &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                ash_circular(sim, 2.0f, 2.0f, 18006u, &cx, &cy);
                rc = tr_npc_dust_set_vec2(sim, slot, "velocity", cx + 0.0f, cy + -0.6f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if ((float)num >= (float)(-height) * 0.7f
            && tr_rng_next_max(&sim->main_rand, 3, 18010u) != 0) {
            int32_t num3 = hit_tree ? 16 : 10;
            for (i = 0; i < num3; i++) {
                int32_t slot = -1;
                float rx = (float)tr_rng_next_double(&sim->main_rand, 18013u) * 60.0f + -30.0f;
                float ry = (float)tr_rng_next_double(&sim->main_rand, 18013u) * 60.0f + -30.0f;
                float px = vx0 + -16.0f + rx;
                float py = vy0 + (float)(num * 16) + ry;
                float sc = 1.0f + 0.7f * (float)tr_rng_next_double(&sim->main_rand, 18013u);
                float vx, vy;
                rc = tr_npc_dust_new(sim, px, py, 4, 4, 6, 0.0f, -4.0f, 0, 0, 0, 0, 0, sc, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                ash_circular(sim, 2.0f, 2.0f, 18014u, &vx, &vy);
                vx = vx + 0.0f;
                vy = vy + -0.6f;
                if (tr_rng_next_max(&sim->main_rand, 2, 18015u) == 0) {
                    vx *= 2.0f;
                    vy *= 2.0f;
                    rc = tr_npc_dust_set_bool(sim, slot, "noGravity", 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                vx = vx + 0.0f;
                vy = vy + (hit_tree ? -1.0f : -2.0f);
                rc = tr_npc_dust_set_vec2(sim, slot, "velocity", vx, vy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (!hit_tree) {
            float rx = (float)tr_rng_next_double(&sim->main_rand, 18025u) * 80.0f + -40.0f;
            float ry = (float)tr_rng_next_double(&sim->main_rand, 18025u) * 80.0f + -40.0f;
            float px = vx0 + -16.0f + rx * 0.5f;
            float py = vy0 + (float)(num * 16 - 40) + ry * 1.0f;
            int32_t type = 61 + tr_rng_next_max(&sim->main_rand, 3, 18025u);
            rc = tr_npc_gore_new_scaled_vel(sim, px, py, 0.0f, 0.0f, type, 1.0f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

/* WorldGen.TreeGrowFX(x, y, 1, treeGore, hitTree: true). WorldGen.cs 17965-17989:
 * three leaves on the row, then 5 more around the top. */
static int tree_grow_fx_hit(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t gore)
{
    float vx0 = (float)(x * 16) + 8.0f;
    float vy0 = (float)(y * 16) + 8.0f;
    int k;
    int rc;
    if (gore == 1278)
        return tree_grow_fx_ash(sim, x, y, 1, 1);
    for (k = -1; k <= 1; k++) {
        float gx = vx0 + (float)(16 * k) - 5.0f;
        float gy = vy0 + 0.0f - 7.0f;
        /* Utils.RandomVector2(Main.rand, -10, 10). Utils.cs 1422. */
        float rvx = 20.0f * (float)tr_rng_next_double(&sim->main_rand, 17976u) + -10.0f;
        float rvy = 20.0f * (float)tr_rng_next_double(&sim->main_rand, 17976u) + -10.0f;
        float sc = 0.7f + (float)tr_rng_next_double(&sim->main_rand, 17976u) * 0.6f;
        rc = tr_npc_gore_new(sim, gx, gy, rvx, rvy, gore, sc, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < 5; k++) {
        float ox = 80.0f * (float)tr_rng_next_double(&sim->main_rand, 17984u) + -40.0f;
        float oy = 80.0f * (float)tr_rng_next_double(&sim->main_rand, 17984u) + -40.0f;
        float gx = vx0 + 0.0f + ox - 5.0f;
        float gy = vy0 + (float)(0 - 40) + oy - 7.0f;
        float rvx = 20.0f * (float)tr_rng_next_double(&sim->main_rand, 17984u) + -10.0f;
        float rvy = 20.0f * (float)tr_rng_next_double(&sim->main_rand, 17984u) + -10.0f;
        float sc = 0.7f + (float)tr_rng_next_double(&sim->main_rand, 17984u) * 0.6f;
        rc = tr_npc_gore_new(sim, gx, gy, rvx, rvy, gore, sc, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* WorldGen.GetTreeLeaf WorldGen.cs 17776-17971 (passStyle, treeFrame, treeHeight). */
static int tree_leaf_style(tr_tick_sim_t *sim, int32_t x, int32_t top_type, int32_t top_fx,
                           int32_t top_fy, int32_t ground_type, int32_t *pass,
                           int32_t *tree_height)
{
    int32_t tree_frame = 0;
    *pass = -1;
    /* WorldGen.cs 17779-17791: treeFrame from the top tile's frame. */
    if ((top_fx == 22 || top_fx == 44 || top_fx == 66) && top_fy == 220)
        tree_frame = 1;
    else if ((top_fx == 22 || top_fx == 44 || top_fx == 66) && top_fy == 242)
        tree_frame = 2;
    if (top_type == 596) { *pass = 1248; return TR_TICK_OK; }
    if (top_type == 616) { *pass = 1257; return TR_TICK_OK; }
    if (top_type == 634) { *pass = 1278; return TR_TICK_OK; }
    if (top_type >= 583 && top_type <= 589) {
        *pass = 1249 + (top_type - 583);
        return TR_TICK_OK;
    }
    switch (ground_type) {
    case 2: case 477: *pass = 910; break;
    case 60: *pass = 914; break;
    case 70: *pass = 912; break;
    case 23: case 112: *pass = 915; break;
    case 199: case 234: *pass = 916; break;
    case 53: *pass = 911; break;
    case 116: *pass = 919; break;
    case 147: *pass = 913; break;
    case 633: *pass = 1278; break;
    case 109: case 492: {
        /* WorldGen.cs 17849-17962 with WorldGen.GetHollowTreeFoliageStyle
         * WorldGen.cs 45774-45786 (TreeTops.GetTreeStyle(7) is a read). */
        static const int32_t k_hallow[9] = { 2, 1, 7, 4, 5, 6, 3, 8, 0 };
        static const int32_t k_hallow20[18] = { 0, 0, 0, 1, 2, 1, 3, 4, 5,
                                                6, 6, 6, 7, 7, 7, 8, 8, 8 };
        int32_t hbg = sim->world.world_gen_hallow_bg;
        int32_t style = hbg == 4 ? 19 : (hbg == 2 || hbg == 3) ? 20 : 3;
        int32_t ps = -1;
        if (style != 20) {
            if (x % 3 == 1)
                tree_frame += 3;
            if (x % 3 == 2)
                tree_frame += 6;
            if (tree_frame >= 0 && tree_frame < 9)
                ps = k_hallow[tree_frame];
        } else {
            int32_t m = x % 6;
            tree_frame += m * 3;
            if (tree_frame >= 0 && tree_frame < 18)
                ps = 196 + k_hallow20[tree_frame];
        }
        *pass = ps + 917;
        if (tree_height)
            *tree_height += 5;
        break;
    }
    default: break;
    }
    return TR_TICK_OK;
}

static int leaf_checked(uint16_t t)
{
    /* TileID.Sets.GetsCheckedForLeaves. TileID.cs 159. */
    return t == 5 || t == 323 || t == 72 || (t >= 583 && t <= 589) || t == 596 || t == 616
        || t == 634;
}

/* WorldGen.TreeGrowFX WorldGen.cs 17973-17997 */
static int tree_grow_fx(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t height, int32_t gore)
{
    float vx0 = (float)(x * 16) + 8.0f, vy0 = (float)(y * 16) + 8.0f;
    int32_t num, k;
    int rc;
    if (gore == 1278)
        return tree_grow_fx_ash(sim, x, y, height, 0);
    for (num = 0; num > -height; num--) {
        for (k = -1; k <= 1; k++) {
            float gx = vx0 + (float)(16 * k) - 5.0f;
            float gy = vy0 + (float)(num * 16) - 7.0f;
            float rvx = 20.0f * (float)tr_rng_next_double(&sim->main_rand, 17976u) + -10.0f;
            float rvy = 20.0f * (float)tr_rng_next_double(&sim->main_rand, 17976u) + -10.0f;
            float sc = 0.7f + (float)tr_rng_next_double(&sim->main_rand, 17976u) * 0.6f;
            rc = tr_npc_gore_new(sim, gx, gy, rvx, rvy, gore, sc, NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (num == -height + 1) {
            for (k = 0; k < 20; k++) {
                float ox = 80.0f * (float)tr_rng_next_double(&sim->main_rand, 17985u) + -40.0f;
                float oy = 80.0f * (float)tr_rng_next_double(&sim->main_rand, 17985u) + -40.0f;
                float gx = vx0 + 0.0f + ox - 5.0f;
                float gy = vy0 + (float)(num * 16 - 40) + oy - 7.0f;
                float rvx = 20.0f * (float)tr_rng_next_double(&sim->main_rand, 17985u) + -10.0f;
                float rvy = 20.0f * (float)tr_rng_next_double(&sim->main_rand, 17985u) + -10.0f;
                float sc = 0.7f + (float)tr_rng_next_double(&sim->main_rand, 17985u) * 0.6f;
                rc = tr_npc_gore_new(sim, gx, gy, rvx, rvy, gore, sc, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

/* WorldGen.TreeGrowFXCheck WorldGen.cs 17742-17774 (critters lane). */
int tr_tick_tree_grow_fx_check(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t height = 1, pass = -1, num, i;
    int32_t top_fx = 0, top_fy = 0;
    uint16_t top = 0;
    int rc;
    for (num = -1; num > -100; num--) {
        if (!wu_active(w, x, y + num) || !leaf_checked(wu_type(w, x, y + num)))
            break;
        top = wu_type(w, x, y + num);
        top_fx = wu_frame_x(w, x, y + num);
        top_fy = wu_frame_y(w, x, y + num);
        height++;
    }
    for (i = 1; i < 5; i++) {
        if (wu_active(w, x, y + i) && leaf_checked(wu_type(w, x, y + i))) {
            height++;
            continue;
        }
        rc = tree_leaf_style(sim, x, (int32_t)top, top_fx, top_fy, (int32_t)wu_type(w, x, y + i),
                             &pass, &height);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    }
    if (height > 0 && pass > 0 && sim->world.net_mode == 0)
        return tree_grow_fx(sim, x, y, height, pass);
    return TR_TICK_OK;
}

/* WorldGen.IsPalmOasisTree WorldGen.cs 15731-15737 (beachDistance 380,
 * WorldGen.cs 786). */
static int palm_oasis_tree(const tr_tick_sim_t *sim, int32_t x)
{
    if (x >= 380)
        return x <= sim->world.max_tiles_x - 380;
    return 0;
}

/* WorldGen.ShakeTree. WorldGen.cs 45843-46118. */
static int shake_tree_or_unimp(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t x = i;
    int32_t y = j;
    int32_t num;
    int32_t fx;
    int32_t fy;
    int32_t k;
    int tt;
    int solid = 0;
    int rc;
    tr_collision_query_t cq;
    int32_t pass = -1;

    if (sim->world.world_gen_num_tree_shakes == sim->world.world_gen_max_tree_shakes)
        return TR_TICK_OK;
    /* GetTreeBottom. WorldGen.cs 46137-46168. */
    if (wu_type(w, x, y) == 323) {
        /* WorldGen.cs 46147-46153: a palm walks down past its own trunk. */
        while (y < sim->world.max_tiles_y - 50 && (!wu_active(w, x, y) || wu_type(w, x, y) == 323))
            y++;
        goto palm_bottom;
    }
    fx = wu_frame_x(w, x, y) / 22;
    fy = wu_frame_y(w, x, y) / 22;
    if (fx == 3 && fy <= 2)
        x++;
    else if (fx == 4 && fy >= 3 && fy <= 5)
        x--;
    else if (fx == 1 && fy >= 6 && fy <= 8)
        x--;
    else if (fx == 2 && fy >= 6 && fy <= 8)
        x++;
    else if (fx == 2 && fy >= 9)
        x++;
    else if (fx == 3 && fy >= 9)
        x--;
    while (y < sim->world.max_tiles_y - 50
           && (!wu_active(w, x, y)
               || tr_tile_sets_is_atree_trunk((int32_t)wu_type(w, x, y))
               || wu_type(w, x, y) == 72))
        y++;
palm_bottom:
    num = y;
    tt = tree_type_of((int32_t)wu_type(w, x, y));
    if (tt == TT_NONE)
        return TR_TICK_OK;
    for (k = 0; k < sim->world.world_gen_num_tree_shakes && k < 500; k++) {
        if (sim->world.world_gen_tree_shake_x[k] == x
            && sim->world.world_gen_tree_shake_y[k] == y)
            return TR_TICK_OK;
    }
    k = sim->world.world_gen_num_tree_shakes;
    if (k < 0)
        return shake_fail(sim, "treeShake slot", 45859);
    /* numTreeShakes == maxTreeShakes (500) is a plain silent return. */
    if (k >= 500)
        return TR_TICK_OK; /* WorldGen.cs 45853-45854 */
    sim->world.world_gen_tree_shake_x[k] = x;
    sim->world.world_gen_tree_shake_y[k] = y;
    sim->world.world_gen_num_tree_shakes++;
    y--;
    while (y > 10 && wu_active(w, x, y)
           && tr_tile_sets_is_shakeable((int32_t)wu_type(w, x, y)))
        y--;
    y++;
    /* IsTileALeafyTreeTop. WorldGen.cs 18021-18033. */
    {
        int leafy = 0;
        if (wu_active(w, x, y)
            && tr_tile_sets_gets_checked_for_leaves((int32_t)wu_type(w, x, y))) {
            if (wu_type(w, x, y) == 323 && wu_frame_x(w, x, y) >= 88)
                leafy = 1;
            if (wu_frame_x(w, x, y) == 22 && wu_frame_y(w, x, y) >= 198
                && wu_frame_y(w, x, y) <= 242)
                leafy = 1;
        }
        if (!leafy)
            return TR_TICK_OK;
    }
    tr_collision_query_init(&cq, w);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    if (tr_collision_solid_tiles(&cq, x - 2, x + 2, y - 2, y + 2, &solid) != TR_CQ_OK)
        return shake_fail(sim, "SolidTiles threw", 45868);
    if (solid)
        return TR_TICK_OK;

    /* The drop chain. Each genRand roll runs before its tree type test. */
    if (sim->world.get_good_world && wu_gen(sim, 17, 45874u) == 0) {
        /* Projectile.NewProjectile(GetProjectileSource_ShakeTree(x, y),
         * x * 16, y * 16, Main.rand.Next(-100, 101) * 0.002f, 0f, 28, 0,
         * 0f, Main.myPlayer, 16f, 16f). WorldGen.cs 45875-45877. */
        int32_t slot = -1;
        float vx = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 45876u)
                   * 0.002f;
        rc = tr_projectile_new(sim, (float)(x * 16), (float)(y * 16), vx, 0.0f,
                               28, 0, 0.0f, sim->world.my_player, 16.0f, 16.0f,
                               0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (wu_gen(sim, 300, 45878u) == 0 && tt == TT_FOREST) {
        rc = shake_item(sim, x, y, 832, 1);
    } else if (wu_gen(sim, 300, 45881u) == 0 && tt == TT_FOREST) {
        rc = shake_item(sim, x, y, 933, 1);
    } else if (wu_gen(sim, 200, 45884u) == 0 && tt == TT_JUNGLE) {
        rc = shake_item(sim, x, y, 3360, 1);
    } else if (wu_gen(sim, 200, 45887u) == 0 && tt == TT_JUNGLE) {
        rc = shake_item(sim, x, y, 3361, 1);
    } else if (wu_gen(sim, 1000, 45890u) == 0 && tt == TT_FOREST) {
        rc = shake_item(sim, x, y, 4366, 1);
    } else if (wu_gen(sim, 7, 45893u) == 0
               && (tt == TT_FOREST || tt == TT_SNOW || tt == TT_HALLOWED || tt == TT_ASH)) {
        rc = shake_item(sim, x, y, 27, wu_gen_range(sim, 1, 3, 45894u));
    } else if (wu_gen(sim, 8, 45896u) == 0 && tt == TT_MUSHROOM) {
        rc = shake_item(sim, x, y, 194, wu_gen_range(sim, 1, 2, 45897u));
    } else if (wu_gen(sim, 35, 45899u) == 0 && sim->world.halloween) {
        rc = shake_item(sim, x, y, 1809, wu_gen_range(sim, 1, 3, 45900u));
    } else if (wu_gen(sim, 12, 45902u) == 0) {
        /* KillTile_GetItemDrops(i, j, ...) on the hit tile. */
        int32_t d1 = 0, s1 = 0, d2 = 0, s2 = 0;
        rc = get_item_drops(sim, i, j, (int32_t)wu_type(w, i, j), wu_frame_x(w, i, j),
                            wu_frame_y(w, i, j), &d1, &s1, &d2, &s2);
        if (rc != TR_TICK_OK)
            return rc;
        rc = shake_item(sim, x, y, d1, wu_gen_range(sim, 1, 4, 45905u));
    } else if (wu_gen(sim, 20, 45907u) == 0) {
        int32_t type = 71;
        int32_t n2 = wu_gen_range(sim, 50, 100, 45909u);
        if (wu_gen(sim, 30, 45910u) == 0) {
            type = 73;
            n2 = 1;
            if (wu_gen(sim, 5, 45913u) == 0)
                n2++;
            if (wu_gen(sim, 10, 45916u) == 0)
                n2++;
        } else if (wu_gen(sim, 10, 45919u) == 0) {
            type = 72;
            n2 = wu_gen_range(sim, 1, 21, 45921u);
            if (wu_gen(sim, 3, 45922u) == 0)
                n2 += wu_gen_range(sim, 1, 21, 45923u);
            if (wu_gen(sim, 4, 45925u) == 0)
                n2 += wu_gen_range(sim, 1, 21, 45926u);
        }
        rc = shake_item(sim, x, y, type, n2);
    } else if (wu_gen(sim, 15, 45931u) == 0 && (tt == TT_FOREST || tt == TT_HALLOWED)) {
        static const int32_t k_critter[5] = { 74, 297, 298, 299, 538 };
        int32_t t2 = k_critter[wu_gen(sim, 5, 45933u)];
        if (shake_closest_roll_luck(sim, x, y, sim->world.npc_gold_critter_chance, 15513u) == 0)
            t2 = (wu_gen(sim, 2, 45952u) != 0) ? 539 : 442;
        rc = shake_npc(sim, x * 16, y * 16, t2, NULL);
    } else if (wu_gen(sim, 50, 45956u) == 0 && tt == TT_HALLOWED && !sim->world.day_time) {
        /* WorldGen.cs 45964-45974: a fairy, NextFromList(583, 584, 585) on
         * Main.rand; 3 in 4 are 583 on a tenthAnniversaryWorld. */
        static const int32_t k_fairy[3] = { 583, 584, 585 };
        int32_t t3 = k_fairy[tr_rng_next_max(&sim->main_rand, 3, 45965u)];
        if (sim->world.tenth_anniversary_world && tr_rng_next_max(&sim->main_rand, 4, 45971u) != 0)
            t3 = 583;
        rc = shake_npc(sim, x * 16, y * 16, t3, NULL);
    } else if (wu_gen(sim, 50, 45967u) == 0 && tt == TT_FOREST && !sim->world.day_time) {
        int32_t slot = -1;
        rc = shake_npc(sim, x * 16, y * 16, 611, &slot);
        if (rc == TR_TICK_OK && slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
            sim->npcs[slot].velocity.y = 1.0f;
            sim->npcs[slot].net_update = 1;
        }
    } else if (wu_gen(sim, 50, 45972u) == 0 && tt == TT_JUNGLE && sim->world.day_time) {
        /* WorldGen.cs 45981-45991: a dragonfly, NextFromList(671..675) on
         * Main.rand, velocity.Y = 1. */
        static const int32_t k_fly[5] = { 671, 672, 673, 674, 675 };
        int32_t slot = -1;
        rc = shake_npc(sim, x * 16, y * 16, k_fly[tr_rng_next_max(&sim->main_rand, 5, 45982u)],
                       &slot);
        if (rc == TR_TICK_OK && slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
            sim->npcs[slot].velocity.y = 1.0f;
            sim->npcs[slot].net_update = 1;
        }
    } else if (wu_gen(sim, 40, 45984u) == 0 && tt == TT_FOREST && !sim->world.day_time
               && sim->world.halloween) {
        rc = shake_npc(sim, x * 16, y * 16, 301, NULL);
    } else if (wu_gen(sim, 50, 45987u) == 0 && (tt == TT_FOREST || tt == TT_HALLOWED)) {
        /* WorldGen.cs 45987-45999: five birds round the treetop. Each draws
         * Main.rand.Next(-2, 2) for X then Y, GetClosestRollLuck, then
         * NextFromList(74, 297, 298) on a nonzero roll (else Gold Bird 442),
         * and leaves NewNPC with NextVector2CircularEdge(3, 3) (Utils.cs
         * 762-765: NextVector2Unit is (2pi * NextFloat()).ToRotationVector2()). */
        static const int32_t k_birds[3] = { 74, 297, 298 };
        int32_t l;
        rc = TR_TICK_OK;
        for (l = 0; l < 5 && rc == TR_TICK_OK; l++) {
            int32_t slot = -1;
            int32_t px = x + tr_rng_next_range(&sim->main_rand, -2, 2, 45990u);
            int32_t py = y - 1 + tr_rng_next_range(&sim->main_rand, -2, 2, 45990u);
            int32_t t4 = 442;
            if (shake_closest_roll_luck(sim, x, y, sim->world.npc_gold_critter_chance, 15513u) != 0)
                t4 = k_birds[tr_rng_next_max(&sim->main_rand, 3, 45991u)];
            rc = shake_npc(sim, px * 16, py * 16, t4, &slot);
            if (rc == TR_TICK_OK) {
                /* Drawn even when NewNPC returned 200 (the write lands on the
                 * dummy Main.npc[200]). */
                float ang = (float)3.14159265358979323846 * 2.0f
                    * (float)tr_rng_next_double(&sim->main_rand, 45997u);
                if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
                    sim->npcs[slot].velocity.x = (float)cos((double)ang) * 3.0f;
                    sim->npcs[slot].velocity.y = (float)sin((double)ang) * 3.0f;
                    sim->npcs[slot].net_update = 1;
                }
            }
        }
    } else if (wu_gen(sim, 40, 46001u) == 0 && tt == TT_JUNGLE) {
        /* WorldGen.cs 46001-46012: five bees round the treetop, Main.rand
         * Next(-2, 2) for X then Y, NextFromList(210, 211), ai[1] = 65. */
        static const int32_t k_bee[2] = { 210, 211 };
        int32_t m;
        rc = TR_TICK_OK;
        for (m = 0; m < 5 && rc == TR_TICK_OK; m++) {
            int32_t slot = -1;
            int32_t px = x + tr_rng_next_range(&sim->main_rand, -2, 2, 46003u);
            int32_t py = y - 1 + tr_rng_next_range(&sim->main_rand, -2, 2, 46003u);
            int32_t bt = k_bee[tr_rng_next_max(&sim->main_rand, 2, 46004u)];
            rc = shake_npc(sim, px * 16, py * 16, bt, &slot);
            if (rc == TR_TICK_OK && slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
                sim->npcs[slot].ai[1] = 65.0f;
                sim->npcs[slot].net_update = 1;
            }
        }
    } else if (wu_gen(sim, 20, 46014u) == 0
               && (tt == TT_PALM || tt == TT_PALM_CORRUPT || tt == TT_PALM_CRIMSON
                   || tt == TT_PALM_HALLOWED)
               && !palm_oasis_tree(sim, x)) {
        /* WorldGen.cs 46022-46024: a seagull 603 off a beach palm. */
        rc = shake_npc(sim, x * 16, y * 16, 603, NULL);
    } else if (wu_gen(sim, 30, 46017u) == 0 && (tt == TT_CRIMSON || tt == TT_PALM_CRIMSON)) {
        rc = shake_npc(sim, x * 16 + 8, (y - 1) * 16, -22, NULL);
    } else if (wu_gen(sim, 30, 46020u) == 0 && (tt == TT_CORRUPT || tt == TT_PALM_CORRUPT)) {
        rc = shake_npc(sim, x * 16 + 8, (y - 1) * 16, -11, NULL);
    } else if (wu_gen(sim, 30, 46023u) == 0 && tt == TT_JUNGLE && !sim->world.day_time) {
        rc = shake_npc(sim, x * 16, y * 16, 51, NULL);
    } else if (wu_gen(sim, 40, 46026u) == 0 && tt == TT_JUNGLE) {
        /* WorldGen.cs 46026-46028: projectile 655 at the treetop. */
        int32_t ps = -1;
        rc = tr_projectile_new(sim, (float)(x * 16 + 8), (float)((y - 1) * 16), 0.0f, 0.0f, 655, 0,
                               0.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &ps);
    } else if (wu_gen(sim, 20, 46029u) == 0 && (tt == TT_FOREST || tt == TT_HALLOWED)
               && !sim->world.raining && !(fabsf(sim->world.wind_speed_target) >= 0.4f)
               && sim->world.day_time) {
        int32_t t5 = 356;
        if (shake_closest_roll_luck(sim, x, y, sim->world.npc_gold_critter_chance, 15513u) == 0)
            t5 = 444;
        rc = shake_npc(sim, x * 16, y * 16, t5, NULL);
    } else if (wu_gen(sim, 20, 46036u) == 0 && tt == TT_ASH
               && y > sim->world.max_tiles_y - 250) {
        /* WorldGen.cs 46037-46050: genRand.Next(3) picks 654, 653 or 655. */
        int32_t g = wu_gen(sim, 3, 46045u);
        rc = shake_npc(sim, x * 16, y * 16, g == 0 ? 654 : g == 1 ? 653 : 655, NULL);
    } else if (sim->world.remix_world && wu_gen(sim, 20, 46052u) == 0 && tt == TT_ASH
               && y > sim->world.max_tiles_y - 250) {
        /* WorldGen.cs 46052-46054: 965 x genRand.Next(20, 41). */
        rc = shake_item(sim, x, y, 965, wu_gen_range(sim, 20, 41, 46053u));
    } else if (wu_gen(sim, 12, 46055u) == 0 && tt == TT_FOREST) {
        static const int32_t k_fruit[5] = { 4009, 4293, 4282, 4290, 4291 };
        rc = shake_item(sim, x, y, k_fruit[wu_gen(sim, 5, 46057u)], 1);
    } else if (wu_gen(sim, 12, 46077u) == 0 && tt == TT_SNOW) {
        rc = shake_item(sim, x, y, (wu_gen(sim, 2, 46078u) != 0) ? 4295 : 4286, 1);
    } else if (wu_gen(sim, 12, 46080u) == 0 && tt == TT_JUNGLE) {
        rc = shake_item(sim, x, y, (wu_gen(sim, 2, 46081u) != 0) ? 4292 : 4294, 1);
    } else if (wu_gen(sim, 12, 46083u) == 0
               && (tt == TT_PALM || tt == TT_PALM_CORRUPT || tt == TT_PALM_CRIMSON
                   || tt == TT_PALM_HALLOWED)
               && !palm_oasis_tree(sim, x)) {
        /* WorldGen.cs 46091-46093: coconut 4287 or banana 4283. */
        rc = shake_item(sim, x, y, (wu_gen(sim, 2, 46092u) != 0) ? 4287 : 4283, 1);
    } else if (wu_gen(sim, 12, 46086u) == 0 && (tt == TT_CORRUPT || tt == TT_PALM_CORRUPT)) {
        rc = shake_item(sim, x, y, (wu_gen(sim, 2, 46087u) != 0) ? 4289 : 4284, 1);
    } else if (wu_gen(sim, 12, 46089u) == 0 && (tt == TT_HALLOWED || tt == TT_PALM_HALLOWED)) {
        rc = shake_item(sim, x, y, (wu_gen(sim, 2, 46090u) != 0) ? 4288 : 4297, 1);
    } else if (wu_gen(sim, 12, 46092u) == 0 && (tt == TT_CRIMSON || tt == TT_PALM_CRIMSON)) {
        rc = shake_item(sim, x, y, (wu_gen(sim, 2, 46093u) != 0) ? 4285 : 4296, 1);
    } else if (wu_gen(sim, 12, 46095u) == 0 && tt == TT_ASH) {
        rc = shake_item(sim, x, y, (wu_gen(sim, 2, 46096u) != 0) ? 5278 : 5277, 1);
    } else {
        rc = TR_TICK_OK;
    }
    if (rc != TR_TICK_OK)
        return rc;

    /* createLeaves: GetTreeLeaf(x, tile[x, y], tile[x, num]) then
     * TreeGrowFX(x, y, 1, passStyle, hitTree: true). WorldGen.cs 46103-46117. */
    rc = tree_leaf_style(sim, x, (int32_t)wu_type(w, x, y), wu_frame_x(w, x, y), wu_frame_y(w, x, y),
                         (int32_t)wu_type(w, x, num), &pass, NULL);
    if (rc != TR_TICK_OK)
        return rc;
    if (pass > 0 && sim->world.net_mode == 0)
        return tree_grow_fx_hit(sim, x, y, pass);
    if (pass > 0 && sim->world.net_mode != 0)
        return shake_fail(sim, "TreeGrowFX netMode", 46113);
    return TR_TICK_OK;
}

/* Port-only probe (tick_tape probe.shake): the first tree trunk 5 standing
 * on GROUND that passes ShakeTree's gates is shaken N times, the
 * WorldGen.treeShake list cleared before each shake. out_x and out_y get the
 * trunk tile, -1 when none qualifies. */
int tr_tick_shake_tree_probe(tr_tick_sim_t *sim, int32_t ground, int32_t n, int32_t *out_x,
                             int32_t *out_y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t x, y, k;
    int rc;

    *out_x = *out_y = -1;
    for (x = 50; x < w->width - 50; x++)
        for (y = 50; y < w->height - 50; y++) {
            tr_rng_stream_t before;
            if (!wu_active(w, x, y) || wu_type(w, x, y) != 5 || !wu_active(w, x, y + 1)
                || (int32_t)wu_type(w, x, y + 1) != ground)
                continue;
            before = sim->gen_rand;
            sim->world.world_gen_num_tree_shakes = 0;
            rc = shake_tree_or_unimp(sim, x, y);
            if (rc != TR_TICK_OK)
                return rc;
            if (memcmp(&before, &sim->gen_rand, sizeof(before)) == 0)
                continue;
            *out_x = x;
            *out_y = y;
            for (k = 1; k < n; k++) {
                sim->world.world_gen_num_tree_shakes = 0;
                rc = shake_tree_or_unimp(sim, x, y);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
    return TR_TICK_OK;
}

static int kill_tile_fail_ex(tr_tick_sim_t *sim, int32_t x, int32_t y, int effect_only);

/* KillTile's legacy weapon rack branch (tile 334). WorldGen.cs 46287-46323.
 * It runs on every KillTile of a 334 tile, fail and effectOnly included.
 * A rack row holding an item stores netID + 5100 (+ 20000 when flipped) in
 * its left frameX and prefix + 10000 (+ 25000) in its middle one; the kill
 * drops a new Item() with netDefaults and Prefix in place of the NewItem
 * entity and clears the encoding. */
/* Item.headType / bodyType / legType (Main.Initialize_Items, Main.cs 6071-6083):
 * the last item id whose slot matches. */
static int32_t armor_type_for_slot(int which, int32_t slot)
{
    int32_t id;
    for (id = (int32_t)TR_ITEM_DEFAULTS_COUNT - 1; id >= 0; id--) {
        int32_t s = which == 0 ? tr_item_defaults_head_slot((uint32_t)id)
                  : which == 1 ? tr_item_defaults_body_slot((uint32_t)id)
                               : tr_item_defaults_leg_slot((uint32_t)id);
        if (s == slot)
            return id;
    }
    return 0;
}

/* WorldGen.KillTile mannequin (128/269) armour drop, WorldGen.cs 46247-46276.
 * Runs for every KillTile of a mannequin cell, fail or not, before the dust. */
static int kill_tile_mannequin(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = wu_w(sim);
    int32_t num2 = i, num3, num4;
    uint16_t t;

    if (!wu_in_array(w, i, j) || !wu_active(w, i, j))
        return TR_TICK_OK;
    t = wu_type(w, i, j);
    if (t != 128 && t != 269)
        return TR_TICK_OK;
    num3 = wu_frame_x(w, i, j);
    for (num4 = num3; num4 >= 100; num4 -= 100)
        ;
    while (num4 >= 36)
        num4 -= 36;
    if (num4 == 18) {
        if (!wu_in_array(w, i - 1, j))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "KillTile mannequin outside the world WorldGen.cs:46259");
        num3 = wu_frame_x(w, i - 1, j);
        num2--;
    }
    if (num3 >= 100) {
        int32_t num5 = 0, num6, item, slot = -1;
        int rc;
        while (num3 >= 100) {
            num3 -= 100;
            num5++;
        }
        num6 = wu_frame_y(w, num2, j) / 18;
        item = num6 <= 2 ? armor_type_for_slot(num6, num5) : -1;
        if (num6 <= 2) {
            rc = tr_item_new_item(sim, i * 16, j * 16, 16, 16, item, 1, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            s_wg.main_rand = sim->main_rand;
        }
        for (num3 = wu_frame_x(w, num2, j); num3 >= 100; num3 -= 100)
            ;
        wu_set_frame_x(w, num2, j, (int16_t)num3);
    }
    return TR_TICK_OK;
}

static int kill_tile_weapon_rack(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = wu_w(sim);
    int32_t num7 = i;
    int32_t frame_x;
    int32_t num8;
    int32_t num9 = 0;

    if (!wu_in_array(w, i, j) || !wu_active(w, i, j) || wu_type(w, i, j) != 334)
        return TR_TICK_OK;
    frame_x = num8 = wu_frame_x(w, i, j);
    while (num8 >= 5000) {
        num8 -= 5000;
        num9++;
    }
    if (num9 != 0)
        num8 = (num9 - 1) * 18;
    num8 %= 54;
    if (num8 == 18 || num8 == 36) {
        num7 -= num8 / 18;
        if (!wu_in_array(w, num7, j))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "KillTile 334 left column outside the world WorldGen.cs:46303");
        frame_x = wu_frame_x(w, num7, j);
    }
    if (frame_x >= 5000) {
        int32_t num10 = frame_x % 5000 - 100;
        int32_t frame_x2;
        int32_t num12 = 0;
        int rc;

        if (!wu_in_array(w, num7 + 1, j))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "KillTile 334 middle column outside the world WorldGen.cs:46310");
        frame_x2 = wu_frame_x(w, num7 + 1, j);
        frame_x2 = frame_x2 < 25000 ? frame_x2 - 10000 : frame_x2 - 25000;
        if (sim->world.net_mode != 1) {
            tr_tick_item_t item;
            int32_t slot = -1;

            /* Item item = new Item(); netDefaults(num10); Prefix(frameX2). */
            if (num10 <= 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented KillTile 334 rack netID %d WorldGen.cs:46313",
                                        (int)num10);
            tr_item_construct_new(&item);
            rc = tr_item_net_defaults(sim,&item, num10);
            if (rc != TR_TICK_OK)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "KillTile 334 rack netDefaults %d Item.cs:1686", (int)num10);
            rc = tr_item_prefix(sim, &item, frame_x2);
            if (rc != TR_TICK_OK)
                return rc;
            /* Item.NewItem(..., i * 16, j * 16, 16, 16, num10, 1, noBroadcast)
             * then Main.item[num11] = item at the spawned position. */
            rc = tr_item_new_item(sim, i * 16, j * 16, 16, 16, num10, 1, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot < 0 || slot >= TR_TICK_SIM_ITEM_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "KillTile 334 rack NewItem slot %d WorldGen.cs:46316",
                                        (int)slot);
            item.position = sim->items[slot].position;
            sim->items[slot] = item;
            s_wg.main_rand = sim->main_rand;
        }
        frame_x = wu_frame_x(w, num7, j);
        while (frame_x >= 5000) {
            frame_x -= 5000;
            num12++;
        }
        if (num12 != 0)
            frame_x = (num12 - 1) * 18;
        wu_set_frame_x(w, num7, j, (int16_t)frame_x);
        wu_set_frame_x(w, num7 + 1, j, (int16_t)(frame_x + 18));
    }
    return TR_TICK_OK;
}

int tr_tick_kill_tile_fail(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return kill_tile_fail_ex(sim, x, y, 0);
}

/* WorldGen.KillTile(fail: true, effectOnly: true): CheckTileBreakability,
 * the 470/475 survive test, the dust loop, then return (WorldGen.cs 46207-46385).
 * Collision.HitTiles (Collision.cs 2100-2136). */
int tr_tick_kill_tile_effect_only(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return kill_tile_fail_ex(sim, x, y, 1);
}

static int kill_tile_fail_ex(tr_tick_sim_t *sim, int32_t x, int32_t y, int effect_only)
{
    int rc;
    int attached_here = 0;
    const tr_world_t *w;
    int32_t type;
    int on_screen = 0;

    /* WorldGen.KillTile fail:true WorldGen.cs 46387-46407. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
        sync_rng_in(sim);
    } else {
        sim->gen_rand = s_wg.gen_rand;
        sim->main_rand = s_wg.main_rand;
    }
    w = wu_wc(sim);
    if (!wu_in_array(w, x, y) || !wu_active(w, x, y)) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    if (y >= 1) {
        /* CheckTileBreakability WorldGen.cs 46224-46229: 2 leaves the tile
         * (a tree or chest on top). */
        int32_t br = 0;
        s_wg.gen_rand = sim->gen_rand;
        s_wg.main_rand = sim->main_rand;
        rc = tr_worldgen_check_tile_breakability(&s_wg, x, y, &br);
        if (rc < 0) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return map_rc(sim, rc, 46224, "CheckTileBreakability", x, y);
        }
        if (br == 2) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return TR_TICK_OK;
        }
    }
    rc = kill_tile_mannequin(sim, x, y);
    if (rc == TR_TICK_OK)
        rc = kill_tile_weapon_rack(sim, x, y);
    if (rc == TR_TICK_OK && wu_in_array(w, x, y) && wu_active(w, x, y)
        && wu_type(w, x, y) == 520) {
        /* WorldGen.cs 46371-46379: a platter holding food drops it and
         * KillTile returns. */
        int frc = tr_worldgen_food_platter_te(&s_wg, x, y, 0);
        if (frc < 0)
            rc = TR_TICK_ERR_UNIMPLEMENTED;
        else if (frc > 0) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return TR_TICK_OK;
        }
    }
    if (rc != TR_TICK_OK) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return rc;
    }
    type = (int32_t)wu_type(w, x, y);
    /* 128/269: the head/body branches (WorldGen.cs 46256-46291) already ran
     * in kill_tile_mannequin above and run for effectOnly kills too; the
     * 470/475 survive test (46373) does not apply, so the flow below reaches
     * the dust rolls and the effectOnly return (46377-46383) unchanged. */
    if (type == 395 || type == 471) {
        /* WorldGen.cs 46341-46363: a held item drops and KillTile returns. */
        int handled = 0;
        sim->gen_rand = s_wg.gen_rand;
        sim->main_rand = s_wg.main_rand;
        rc = tr_player_te_kill_tile_drop(sim, x, y, &handled);
        s_wg.gen_rand = sim->gen_rand;
        s_wg.main_rand = sim->main_rand;
        if (rc != TR_TICK_OK || handled) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
    }
    if (type == 470 || type == 475) {
        /* WorldGen.cs 46375-46376: a display doll or hat rack hit with fail
         * returns before the dust. */
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    if (type == 31) {
        rc = tr_tick_orb_kill_tile_dust(sim, x, y, 1);
        if (rc != TR_TICK_OK) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
    } else {
        /* KillTile_MakeTileDust x GetTileDustAmount(fail). WorldGen.cs 46377-46380;
         * NewDust culls off screen inside. */
        int drc;
        (void)on_screen;
        s_wg.gen_rand = sim->gen_rand;
        s_wg.main_rand = sim->main_rand;
        drc = tr_worldgen_kill_tile_dust_rolls(&s_wg, x, y, 1);
        sim->gen_rand = s_wg.gen_rand;
        sim->main_rand = s_wg.main_rand;
        if (drc < 0) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return map_rc(sim, drc, 46380, "KillTile_MakeTileDust", x, y);
        }
    }
    if (effect_only) {
        /* WorldGen.cs 46382-46383. */
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    if (type == 404) {
        /* AttemptFossilShattering(fail: true) WorldGen.cs 46386, 46171-46194:
         * neighbouring fossils break through KillTile(noItem). */
        int frc;
        s_wg.gen_rand = sim->gen_rand;
        s_wg.main_rand = sim->main_rand;
        mark_radius(sim, x, y, 9);
        frc = tr_worldgen_attempt_fossil_shattering(&s_wg, x, y, 1);
        sim->gen_rand = s_wg.gen_rand;
        sim->main_rand = s_wg.main_rand;
        if (frc < 0) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return map_rc(sim, frc, 46386, "AttemptFossilShattering", x, y);
        }
    }
    if (tr_tile_sets_is_shakeable(type)) {
        rc = shake_tree_or_unimp(sim, x, y);
        if (rc != TR_TICK_OK) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
    }
    /* WorldGen.cs 46390-46404: the hit converts grass and moss in place,
     * each check reading the type the previous one wrote. */
    {
        int32_t t = type;
        if (t == 2 || t == 23 || t == 109 || t == 199 || t == 477 || t == 492)
            t = 0;
        if (t == 633)
            t = 57;
        if (t == 60 || t == 661 || t == 662 || t == 70)
            t = 59;
        if (t >= 0 && t < 699 && sim->world.tile_moss[t])
            t = 1;
        if (tr_tile_sets_tile_moss_brick(t))
            t = 38;
        if (t != type) {
            tr_world_t *ww = &sim->ck->world;
            ww->tile_type[tr_tile_id(ww, x, y)] = (uint16_t)t;
            tr_tick_mark_tile_dirty(sim->ck, x, y);
        }
    }
    s_wg.gen_rand = sim->gen_rand;
    s_wg.main_rand = sim->main_rand;
    mark_radius(sim, x, y, 2);
    rc = tr_worldgen_square_tile_frame(&s_wg, x, y, 1);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 46406, "KillTile fail SquareTileFrame", x, y);
}

/* Main.expertMode. Main.cs 2661-2673 (world/game_mode.c). */
static int pot_expert(const tr_tick_sim_t *sim)
{
    return tr_main_expert_mode(sim);
}

static int pot_fail(tr_tick_sim_t *sim, const char *what, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented SpawnThingsFromPot %s WorldGen.cs:%d",
                            what, (int)line);
}

static int pot_item(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t type, int32_t stack)
{
    int32_t slot = -1;
    return tr_item_new_item(sim, i * 16, j * 16, 16, 16, type, stack, -1, &slot);
}

/* Player.FindClosest(new Vector2(i*16, j*16), 16, 16). Player.cs 3342. */
static int32_t pot_closest_player(const tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    int32_t result = 0;
    int32_t k;
    float best = -1.0f;
    float cx = (float)(i * 16) + 8.0f;
    float cy = (float)(j * 16) + 8.0f;
    for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
        if (sim->players[k].active) {
            result = k;
            break;
        }
    }
    for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
        const tr_tick_player_t *q = &sim->players[k];
        float d;
        if (!q->active || q->dead)
            continue;
        d = fabsf(q->position.x + (float)(q->width / 2) - cx)
            + fabsf(q->position.y + (float)(q->height / 2) - cy);
        if (best == -1.0f || d < best) {
            best = d;
            result = k;
        }
    }
    return result;
}

/* Player.RollLuck. Player.cs 15501-15509. */
static int32_t pot_roll_luck(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t range)
{
    if (p->luck > 0.0f
        && (float)tr_rng_next_double(&sim->main_rand, 15503u) < p->luck)
        return tr_rng_next_max(&sim->main_rand,
                               tr_rng_next_range(&sim->main_rand, range / 2, range, 15504u),
                               15504u);
    if (p->luck < 0.0f
        && (float)tr_rng_next_double(&sim->main_rand, 15506u) < 0.0f - p->luck)
        return tr_rng_next_max(&sim->main_rand,
                               tr_rng_next_range(&sim->main_rand, range, range * 2, 15507u),
                               15507u);
    return tr_rng_next_max(&sim->main_rand, range, 15509u);
}

/* WorldGen.SpawnThingsFromPot. WorldGen.cs 41079-41615. */
static int spawn_things_from_pot(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                 int32_t style)
{
    const tr_world_t *w = wu_wc(sim);
    int flag = (double)j < sim->world.rock_layer;
    int flag2 = j < wu_underworld_layer(sim);
    int flag3 = style >= 34 && style <= 36;
    int expert = pot_expert(sim);
    float num = 1.0f;
    int32_t range;
    int32_t pl_i;
    const tr_tick_player_t *pl;
    int32_t num9;
    int rc;

    if (sim->world.remix_world)
        return pot_fail(sim, "remixWorld", 41083);
    if (style >= 4 && style <= 6)
        num = 1.25f;
    else if (style >= 7 && style <= 9)
        num = 1.75f;
    else if (style >= 10 && style <= 12)
        num = 1.9f;
    else if (style >= 13 && style <= 15)
        num = 2.1f;
    else if (style >= 16 && style <= 18)
        num = 1.6f;
    else if (style >= 19 && style <= 21)
        num = 3.5f;
    else if (style >= 22 && style <= 24)
        num = 1.6f;
    else if (style >= 25 && style <= 27)
        num = 10.0f;
    else if (style >= 28 && style <= 30) {
        if (sim->world.hard_mode)
            num = 4.0f;
    } else if (style >= 31 && style <= 33)
        num = 2.0f;
    else if (style >= 34 && style <= 36)
        num = 1.25f;
    num = (num * 2.0f + 1.0f) / 3.0f;
    range = (int32_t)(500.0f / ((num + 1.0f) / 2.0f));

    /* Player.GetClosestRollLuck(i, j, range): FindClosest(Vector2(i*16, j*16), 1, 1). */
    {
        int32_t k;
        int32_t best_i = 0;
        float best = -1.0f;
        for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
            if (sim->players[k].active) {
                best_i = k;
                break;
            }
        }
        for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
            const tr_tick_player_t *q = &sim->players[k];
            float d;
            if (!q->active || q->dead)
                continue;
            d = fabsf(q->position.x + (float)(q->width / 2) - (float)(i * 16))
                + fabsf(q->position.y + (float)(q->height / 2) - (float)(j * 16));
            if (best == -1.0f || d < best) {
                best = d;
                best_i = k;
            }
        }
        if (pot_roll_luck(sim, &sim->players[best_i], range) == 0) {
            /* Coin portal. WorldGen.cs 41140-41143. */
            int32_t slot = -1;
            if (sim->world.net_mode != 1)
                return tr_projectile_new(sim, (float)(i * 16 + 16), (float)(j * 16 + 16),
                                         0.0f, -12.0f, 518, 0, 0.0f, sim->world.my_player,
                                         0.0f, 0.0f, 0.0f, &slot);
            return TR_TICK_OK;
        }
    }
    if (wu_gen(sim, 35, 41146u) == 0 && wu_wall(w, i, j) < 348
        && sim->world.wall_dungeon[wu_wall(w, i, j)] && (double)j > sim->world.world_surface)
        return pot_item(sim, i, j, 327, 1);
    if (sim->world.get_good_world && wu_gen(sim, 6, 41151u) == 0) {
        /* GetGoodWorld pot bomb. WorldGen.cs 41161-41164. */
        int32_t slot = -1;
        return tr_projectile_new(sim, (float)(i * 16 + 16), (float)(j * 16 + 8),
                                 (float)tr_rng_next_range(&sim->main_rand, -100, 101,
                                                          41162u) * 0.002f,
                                 0.0f, 28, 0, 0.0f, sim->world.my_player,
                                 16.0f, 16.0f, 0.0f, &slot);
    }

    if (wu_gen(sim, 45, 41201u) == 0 || (wu_main(sim, 45, 41201u) == 0 && expert)) {
        if ((double)j < sim->world.world_surface) {
            static const int32_t k_surf[7] = { 292, 298, 299, 290, 2322, 2324, 2325 };
            int32_t n5 = wu_gen(sim, 10, 41203u);
            if (n5 <= 6)
                rc = pot_item(sim, i, j, k_surf[n5], 1);
            else
                rc = pot_item(sim, i, j, 2350, wu_gen_range(sim, 1, 3, 41225u));
        } else if (flag) {
            static const int32_t k_rock[9] = { 289, 298, 299, 290, 303, 291, 304, 2322, 2329 };
            int32_t n6 = wu_gen(sim, 11, 41228u);
            rc = TR_TICK_OK;
            if (n6 <= 8)
                rc = pot_item(sim, i, j, k_rock[n6], 1);
            if (rc == TR_TICK_OK && n6 >= 7)
                rc = pot_item(sim, i, j, 2350, wu_gen_range(sim, 1, 3, 41256u));
        } else if (flag2) {
            static const int32_t k_cave[14] = { 296, 295, 299, 302, 303, 305, 301, 302,
                                                297, 304, 2322, 2323, 2327, 2329 };
            int32_t n7 = wu_gen(sim, 15, 41259u);
            rc = TR_TICK_OK;
            if (n7 <= 13)
                rc = pot_item(sim, i, j, k_cave[n7], 1);
            if (rc == TR_TICK_OK && n7 >= 7)
                rc = pot_item(sim, i, j, 2350, wu_gen_range(sim, 1, 3, 41302u));
        } else {
            static const int32_t k_hell[14] = { 296, 295, 293, 288, 294, 297, 304, 305,
                                                301, 302, 288, 300, 2323, 2326 };
            int32_t n8 = wu_gen(sim, 14, 41305u);
            rc = pot_item(sim, i, j, k_hell[n8], 1);
            if (rc == TR_TICK_OK && wu_gen(sim, 5, 41348u) == 0)
                rc = pot_item(sim, i, j, 4870, 1);
        }
        return rc;
    }
    if (sim->world.net_mode == 2 && wu_main(sim, 30, 41355u) == 0)
        return pot_item(sim, i, j, 2997, 1);

    num9 = wu_main(sim, 7, 41360u);
    if (expert)
        num9--;
    pl_i = pot_closest_player(sim, i, j);
    pl = &sim->players[pl_i];
    {
        int32_t num10 = 0;
        int32_t k;
        int flag4;
        for (k = 0; k < 50; k++) {
            const tr_tick_item_t *it = &pl->inventory[k];
            if (!(it->type <= 0 || it->stack <= 0) && it->create_tile == 4) {
                num10 += it->stack;
                if (num10 >= 20)
                    break;
            }
        }
        flag4 = num10 < 20;
        if (num9 == 0 && pl->stat_life < pl->stat_life_max2) {
            rc = pot_item(sim, i, j, 58, 1);
            if (rc != TR_TICK_OK) return rc;
            if (wu_main(sim, 2, 41378u) == 0) {
                rc = pot_item(sim, i, j, 58, 1);
                if (rc != TR_TICK_OK) return rc;
            }
            if (expert) {
                if (wu_main(sim, 2, 41382u) == 0) {
                    rc = pot_item(sim, i, j, 58, 1);
                    if (rc != TR_TICK_OK) return rc;
                }
                if (wu_main(sim, 2, 41385u) == 0) {
                    rc = pot_item(sim, i, j, 58, 1);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
            return TR_TICK_OK;
        }
        if (num9 == 1 || (num9 == 0 && flag4)) {
            int32_t num12 = wu_main_range(sim, 2, 7, 41392u);
            int32_t type = 8;
            int32_t type2 = 282;
            if (expert)
                num12 += wu_main_range(sim, 1, 7, 41394u);
            if (pl->zone1.value & (1u << 2)) {
                num12 += wu_main_range(sim, 2, 7, 41399u);
                type = 4387;
            } else if ((style >= 22 && style <= 24) || (pl->zone1.value & (1u << 6))) {
                num12 += wu_main_range(sim, 2, 7, 41403u);
                type = 4386;
            } else if ((style >= 16 && style <= 18) || (pl->zone1.value & (1u << 1))) {
                num12 += wu_main_range(sim, 2, 7, 41407u);
                type = 4385;
            } else if (style >= 7 && style <= 9) {
                num12 += wu_main_range(sim, 2, 7, 41411u);
                num12 = (int32_t)((float)num12 * 1.5f);
                type = 4388;
            } else if (style >= 4 && style <= 6) {
                type = 974;
                type2 = 286;
            } else if (style >= 34 && style <= 36) {
                num12 += wu_main_range(sim, 2, 7, 41420u);
                type = 4383;
            } else if (pl->zone2.value & (1u << 6)) {
                num12 += wu_main_range(sim, 2, 7, 41424u);
                type = 5293;
            }
            if (wu_liq(w, i, j) > 0)
                return pot_item(sim, i, j, type2, num12);
            return pot_item(sim, i, j, type, num12);
        }
    }
    if (num9 == 2) {
        int32_t stack2 = wu_main_range(sim, 10, 21, 41437u);
        int32_t type4 = 40;
        if (flag && wu_gen(sim, 2, 41439u) == 0)
            type4 = sim->world.hard_mode ? 168 : 42;
        if (j > wu_underworld_layer(sim))
            type4 = 265;
        else if (sim->world.hard_mode)
            /* WorldGen.cs 41444: unholy or silver/tungsten bullets. */
            type4 = wu_main(sim, 2, 41444u) != 0 ? 47
                : (sim->world.world_gen_saved_ore_tiers_silver != 168 ? 278 : 4915);
        return pot_item(sim, i, j, type4, stack2);
    }
    if (num9 == 3) {
        int32_t type5 = 28;
        int32_t num14 = 1;
        if (j > wu_underworld_layer(sim) || sim->world.hard_mode)
            type5 = 188;
        if (expert && wu_main(sim, 3, 41455u) != 0)
            num14++;
        return pot_item(sim, i, j, type5, num14);
    }
    if (num9 == 4 && (flag3 || flag2)) {
        int32_t type3 = flag3 ? 4423 : 166;
        int32_t num13 = wu_main(sim, 4, 41466u) + 1;
        if (expert)
            num13 += wu_main(sim, 4, 41468u);
        return pot_item(sim, i, j, type3, num13);
    }
    if ((num9 == 4 || num9 == 5) && j < wu_underworld_layer(sim) && !sim->world.hard_mode)
        return pot_item(sim, i, j, 965, wu_main_range(sim, 20, 41, 41477u));

    {
        float num15 = (float)(200 + wu_gen_range(sim, -100, 101, 41481u));
        if ((double)j < sim->world.world_surface)
            num15 *= 0.5f;
        else if (flag)
            num15 *= 0.75f;
        else if (j > sim->world.max_tiles_y - 250)
            num15 *= 1.25f;
        num15 *= 1.0f + (float)wu_main_range(sim, -20, 21, 41489u) * 0.01f;
        if (wu_main(sim, 4, 41490u) == 0)
            num15 *= 1.0f + (float)wu_main_range(sim, 5, 11, 41491u) * 0.01f;
        if (wu_main(sim, 8, 41493u) == 0)
            num15 *= 1.0f + (float)wu_main_range(sim, 10, 21, 41494u) * 0.01f;
        if (wu_main(sim, 12, 41496u) == 0)
            num15 *= 1.0f + (float)wu_main_range(sim, 20, 41, 41497u) * 0.01f;
        if (wu_main(sim, 16, 41499u) == 0)
            num15 *= 1.0f + (float)wu_main_range(sim, 40, 81, 41500u) * 0.01f;
        if (wu_main(sim, 20, 41502u) == 0)
            num15 *= 1.0f + (float)wu_main_range(sim, 50, 101, 41503u) * 0.01f;
        if (expert)
            num15 *= 2.5f;
        if (expert && wu_main(sim, 2, 41508u) == 0)
            num15 *= 1.25f;
        if (expert && wu_main(sim, 3, 41511u) == 0)
            num15 *= 1.5f;
        if (expert && wu_main(sim, 4, 41514u) == 0)
            num15 *= 1.75f;
        num15 *= num;
        if (sim->world.npc_downed_boss1) num15 *= 1.1f;
        if (sim->world.npc_downed_boss2) num15 *= 1.1f;
        if (sim->world.npc_downed_boss3) num15 *= 1.1f;
        if (sim->world.npc_downed_mech_boss1) num15 *= 1.1f;
        if (sim->world.npc_downed_mech_boss2) num15 *= 1.1f;
        if (sim->world.npc_downed_mech_boss3) num15 *= 1.1f;
        if (sim->world.npc_downed_plant_boss) num15 *= 1.1f;
        if (sim->world.npc_downed_queen_bee) num15 *= 1.1f;
        if (sim->world.npc_downed_golem_boss) num15 *= 1.1f;
        if (sim->world.npc_downed_pirates) num15 *= 1.1f;
        if (sim->world.npc_downed_goblins) num15 *= 1.1f;
        if (sim->world.npc_downed_frost) num15 *= 1.1f;
        while (tr_f32_to_i32(num15) > 0) {
            static const float k_unit[3] = { 1000000.0f, 10000.0f, 100.0f };
            static const int32_t k_coin[3] = { 74, 73, 72 };
            int t;
            int done = 0;
            for (t = 0; t < 3; t++) {
                if (num15 > k_unit[t]) {
                    int32_t n = tr_f32_to_i32(num15 / k_unit[t]);
                    if (n > 50 && wu_main(sim, 2, 41562u) == 0)
                        n /= wu_main(sim, 3, 41563u) + 1;
                    if (wu_main(sim, 2, 41565u) == 0)
                        n /= wu_main(sim, 3, 41566u) + 1;
                    num15 -= (float)((int32_t)k_unit[t] * n);
                    rc = pot_item(sim, i, j, k_coin[t], n);
                    if (rc != TR_TICK_OK) return rc;
                    done = 1;
                    break;
                }
            }
            if (done)
                continue;
            {
                int32_t n19 = tr_f32_to_i32(num15);
                if (n19 > 50 && wu_main(sim, 2, 41601u) == 0)
                    n19 /= wu_main(sim, 3, 41602u) + 1;
                if (wu_main(sim, 2, 41604u) == 0)
                    n19 /= wu_main(sim, 4, 41605u) + 1;
                if (n19 < 1)
                    n19 = 1;
                num15 -= (float)n19;
                rc = pot_item(sim, i, j, 71, n19);
                if (rc != TR_TICK_OK) return rc;
            }
        }
    }
    return TR_TICK_OK;
}

/* CheckPot gores (WorldGen.cs 41000-41071) and SpawnThingsFromPot, after
 * the pot cells were killed. */
int tr_worldgen_pot_break(tr_worldgen_sim_t *wg, int32_t i, int32_t j, int32_t x2,
                          int32_t y2, int32_t style, int32_t type)
{
    tr_tick_sim_t *sim = s_tick;
    float gx = (float)(i * 16);
    float gy = (float)(j * 16);
    int32_t g[6];
    int32_t ng = 0;
    int32_t k;
    int rc = TR_TICK_OK;

    (void)wg;
    (void)x2;
    (void)y2;
    if (!sim)
        return TR_WG_ERR_UNIMPLEMENTED;
    sim->gen_rand = s_wg.gen_rand;
    sim->main_rand = s_wg.main_rand;
    if (style == 0) { g[0] = 51; g[1] = 52; g[2] = 53; ng = 3; }
    else if (style == 1) { g[0] = 166; g[1] = 167; g[2] = 168; ng = 3; }
    else if (style == 2) { g[0] = 169; g[1] = 170; g[2] = 171; ng = 3; }
    else if (style == 3) { g[0] = 172; g[1] = 173; g[2] = 174; ng = 3; }
    else if (style >= 4 && style <= 6) { g[0] = 197; g[1] = 198; ng = 2; }
    else if (style >= 7 && style <= 9) { g[0] = 199; g[1] = 200; ng = 2; }
    else if (style >= 10 && style <= 12) { g[0] = 201; g[1] = 202; ng = 2; }
    else if (style >= 13 && style <= 15) { g[0] = 203; g[1] = 204; ng = 2; }
    else if (style >= 16 && style <= 24) { ng = 0; }
    else if (style >= 25 && style <= 27) {
        /* Gore type rolls run before each NewGore (argument order). */
        for (k = 0; k < 2 && rc == TR_TICK_OK; k++)
            rc = tr_npc_gore_new(sim, gx, gy, 0.0f, 0.0f,
                                 wu_gen_range(sim, 217, 220, 41047u), 1.0f, NULL);
    } else if (style >= 28 && style <= 30) {
        for (k = 0; k < 2 && rc == TR_TICK_OK; k++)
            rc = tr_npc_gore_new(sim, gx, gy, 0.0f, 0.0f,
                                 wu_gen_range(sim, 315, 317, 41051u), 1.0f, NULL);
    } else if (style >= 31 && style <= 33) {
        int32_t num6 = wu_gen_range(sim, 2, 5, 41054u);
        for (k = 0; k < num6 && rc == TR_TICK_OK; k++)
            rc = tr_npc_gore_new(sim, gx, gy, 0.0f, 0.0f,
                                 698 + wu_gen(sim, 6, 41056u), 1.0f, NULL);
    } else if (style >= 34 && style <= 36) {
        g[0] = 1122; g[1] = 1123; g[2] = 1124; ng = 3;
    }
    for (k = 0; k < ng && rc == TR_TICK_OK; k++)
        rc = tr_npc_gore_new(sim, gx, gy, 0.0f, 0.0f, g[k], 1.0f, NULL);
    if (rc == TR_TICK_OK && sim->world.net_mode != 1 && type != 653)
        rc = spawn_things_from_pot(sim, i, j, style);
    s_wg.gen_rand = sim->gen_rand;
    s_wg.main_rand = sim->main_rand;
    if (rc == TR_TICK_OK)
        return TR_WG_OK;
    if (rc == TR_TICK_ERR_UNIMPLEMENTED)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_ERR_INVAL;
}

int tr_worldgen_tile_break_item(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                int32_t width, int32_t height, int32_t type)
{
    int rc;
    int32_t slot = -1;

    (void)sim;
    if (!s_tick || type <= 0)
        return TR_WG_OK;
    /* Item.NewItem(GetItemSource_FromTileBreak, ...). NewItem writes the
     * tick streams; copy them back onto the worldgen view. */
    s_tick->gen_rand = s_wg.gen_rand;
    s_tick->main_rand = s_wg.main_rand;
    rc = tr_item_new_item(s_tick, x, y, width, height, type, 1, -1, &slot);
    s_wg.gen_rand = s_tick->gen_rand;
    s_wg.main_rand = s_tick->main_rand;
    if (rc == TR_TICK_OK)
        return TR_WG_OK;
    if (rc == TR_TICK_ERR_UNIMPLEMENTED)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_ERR_INVAL;
}

/* WorldGen.PlaceObject / PlaceChest / Chest.CreateChest reached from
 * WorldGen.PlaceTile on the worldgen view. op 0 PlaceObject, 1 PlaceChest,
 * 2 CreateChest(x, y). Streams cross like tr_worldgen_tile_break_item. */
int tr_worldgen_tile_object_hook(tr_worldgen_sim_t *sim, int op, int32_t x, int32_t y,
                                 int32_t type, int32_t style, int32_t dir,
                                 int32_t random, int32_t *result)
{
    int rc;

    (void)sim;
    if (!s_tick)
        return TR_WG_ERR_UNIMPLEMENTED;
    s_tick->gen_rand = s_wg.gen_rand;
    s_tick->main_rand = s_wg.main_rand;
    if (op == 2)
        rc = tr_world_chest_create_find(s_tick, x, y, result);
    else
        rc = tr_tile_object_place_world(s_tick, op == 1, x, y, type, style, dir, random,
                                        result);
    s_wg.gen_rand = s_tick->gen_rand;
    s_wg.main_rand = s_tick->main_rand;
    if (rc == TR_TICK_OK)
        return TR_WG_OK;
    if (rc == TR_TICK_ERR_UNIMPLEMENTED)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_ERR_INVAL;
}

/* WorldGen.PlaceTile 529 (WorldGen.cs 43121-43122) on the worldgen view. */
int tr_worldgen_place_tile_sea_oat(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                   int *planted)
{
    int rc;

    (void)sim;
    *planted = 0;
    if (!s_tick)
        return TR_WG_ERR_UNIMPLEMENTED;
    s_tick->gen_rand = s_wg.gen_rand;
    s_tick->main_rand = s_wg.main_rand;
    rc = tr_tick_plant_sea_oat(s_tick, x, y, planted);
    s_wg.gen_rand = s_tick->gen_rand;
    s_wg.main_rand = s_tick->main_rand;
    if (rc == TR_TICK_OK)
        return TR_WG_OK;
    if (rc == TR_TICK_ERR_UNIMPLEMENTED)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_ERR_INVAL;
}

static int wg_new_item_32(int32_t x, int32_t y, int32_t item)
{
    int32_t slot;
    int rc;
    s_tick->gen_rand = s_wg.gen_rand;
    s_tick->main_rand = s_wg.main_rand;
    rc = tr_item_new_item(s_tick, x * 16, y * 16, 32, 32, item, 1, 0, &slot);
    s_wg.gen_rand = s_tick->gen_rand;
    s_wg.main_rand = s_tick->main_rand;
    if (rc == TR_TICK_OK)
        return TR_WG_OK;
    if (rc == TR_TICK_ERR_UNIMPLEMENTED)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_ERR_INVAL;
}

/* Check3x3Wall drops, WorldGen.cs 30017-30197 (paintings 240, 440).
 * Other wall multitiles fail closed. */
int tr_worldgen_wall_multitile_drop(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                    int32_t type, int32_t num, int32_t num2,
                                    int32_t width, int32_t height)
{
    int32_t item;
    (void)sim;
    if (!s_tick)
        return TR_WG_OK;
    if (width == 2 && height == 3) {
        /* Check2x3Wall, WorldGen.cs 30268-30312; style from frameX. */
        if (type != 245)
            return TR_WG_OK;
        if (num >= 19 && num <= 28) item = 5248 + num - 19;
        else if (num >= 15 && num <= 18) item = 5247;
        else if (num == 14) item = 5246;
        else if (num == 13) item = 5086;
        else if (num == 12) item = 4728;
        else if (num == 11) item = 4727;
        else if (num == 10) item = 4726;
        else if (num == 9) item = 4659;
        else if (num == 8) item = 4639;
        else if (num == 7) item = 4638;
        else if (num == 6) item = 1577;
        else if (num == 5) item = 1495;
        else item = 1474 + num;
        return wg_new_item_32(x, y, item);
    }
    if (width == 3 && height == 2) {
        /* Check3x2Wall, WorldGen.cs 30384-30423; style from frameY. */
        if (type != 246)
            return TR_WG_OK;
        num = num2;
        if (num == 16) item = 1541;
        else if (num == 17) item = 1542;
        else if (num == 18) item = 1908;
        else if (num == 19) item = 4661;
        else if (num == 20) item = 4729;
        else if (num >= 21 && num <= 36) item = 5258 + num - 21;
        else item = 1479 + num;
        return wg_new_item_32(x, y, item);
    }
    if (width == 4 && height == 3) {
        /* Check4x3Wall, WorldGen.cs 30496-30497. */
        if (type != 241)
            return TR_WG_OK;
        return wg_new_item_32(x, y, 1417);
    }
    if (width == 6 && height == 4) {
        /* Check6x4Wall, WorldGen.cs 30571-30650. */
        if (type != 242)
            return TR_WG_OK;
        num = 27 * num + num2;
        if (num == 30) item = 2995;
        else if (num == 65) item = 5389;
        else if (num == 64) item = 5310;
        else if (num == 63) item = 5308;
        else if (num == 62) item = 5274;
        else if (num >= 50 && num <= 61) item = 5234 + num - 50;
        else if (num >= 46 && num <= 49) item = 5121 + num - 46;
        else if (num == 45) item = 5085;
        else if (num == 44) item = 4725;
        else if (num == 43) item = 4658;
        else if (num >= 37 && num <= 42) item = 4632 + num - 37;
        else if (num >= 31 && num <= 35) item = 3055 + num - 31;
        else if (num >= 27 && num <= 29) item = 2865 + num - 27;
        else if (num == 36) item = 3596;
        else if (num == 26) item = 2497;
        else if (num == 25) item = 2495;
        else if (num >= 22) item = 2281 + num - 22;
        else if (num >= 17) item = 1846 + num - 17;
        else if (num == 16) item = 1573;
        else if (num >= 13) item = 1500 + num - 13;
        else if (num >= 6) item = 1433 + num - 6;
        else item = 1421 + num;
        return wg_new_item_32(x, y, item);
    }
    if (width != 3 || height != 3) {
        tr_tick_sim_fail(s_tick, TR_TICK_ERR_UNIMPLEMENTED,
                         "unimplemented Check%dx%dWall item drop type=%d WorldGen.cs 30229",
                         (int)width, (int)height, (int)type);
        return TR_WG_ERR_UNIMPLEMENTED;
    }
    if (type == 240) {
        num += num2 * 36;
        switch (num) {
        case 37: item = 1856; break;
        case 36: item = 1855; break;
        case 38: item = 1960; break;
        case 39: item = 1961; break;
        case 40: item = 1962; break;
        case 33: item = 1574; break;
        case 34: item = 1575; break;
        case 35: item = 1576; break;
        case 18: item = 1419; break;
        case 19: item = 1420; break;
        case 20: item = 1427; break;
        case 21: item = 1428; break;
        case 54: item = 2489; break;
        case 55: item = 2589; break;
        case 56: item = 3357; break;
        case 57: item = 3358; break;
        case 58: item = 3359; break;
        case 59: item = 3595; break;
        case 60: item = 3867; break;
        case 61: item = 3866; break;
        case 62: item = 3868; break;
        case 69: item = 4660; break;
        case 70: item = 4723; break;
        case 71: item = 4724; break;
        case 72: item = 4783; break;
        case 73: item = 4958; break;
        case 74: item = 5087; break;
        case 75: item = 5108; break;
        case 92: item = 5388; break;
        default:
            if (num >= 76 && num <= 91) item = 5218 + num - 76;
            else if (num >= 63 && num <= 68) item = 4626 + num - 63;
            else if (num >= 41 && num <= 45) item = 2114 + num - 41;
            else if (num >= 46 && num <= 53) item = 2442 + num - 46;
            else if (num >= 22 && num <= 25) item = 1440 + num - 22;
            else if (num >= 26 && num <= 29) item = 1496 + num - 26;
            else if (num >= 30 && num <= 32) item = 1538 + num - 30;
            else item = 1360 + num;
            break;
        }
        return wg_new_item_32(x, y, item);
    }
    if (type == 440) {
        static const int32_t a[7] = { 3644, 3645, 3646, 3647, 3648, 3649, 3650 };
        static const int32_t b[7] = { 1526, 1524, 1525, 1523, 1522, 1527, 3643 };
        int rc;
        if (num < 0 || num > 6)
            return TR_WG_OK;
        rc = wg_new_item_32(x, y, a[num]);
        if (rc < 0 || num2 != 1)
            return rc;
        return wg_new_item_32(x, y, b[num]);
    }
    return TR_WG_OK;
}

/* WorldGen.DropDoorItem WorldGen.cs 51118-51239. */
int tr_worldgen_drop_door_item(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                               int32_t door_style)
{
    static const int32_t k_door_items[49] = {
        25, 650, 651, 652, 816, 817, 818, 819, 820, 837, 912, 0, 1137, 1138, 1139,
        1140, 1411, 1412, 1413, 1458, 1709, 1710, 1711, 1712, 1793, 1815, 1924,
        2044, 2265, 2528, 2561, 2576, 2815, 3129, 3131, 3130, 3888, 3941, 3967,
        4155, 4176, 4197, 4218, 4307, 4415, 4576, 5158, 5179, 5200
    };
    int32_t num;
    int32_t slot;
    int rc;

    (void)sim;
    if (!s_tick)
        return TR_WG_OK;
    if (door_style >= 0 && door_style < 49)
        num = k_door_items[door_style];
    else
        num = 649 + door_style;
    if (num == 0)
        return TR_WG_OK;
    s_tick->gen_rand = s_wg.gen_rand;
    s_tick->main_rand = s_wg.main_rand;
    rc = tr_item_new_item(s_tick, x * 16, y * 16, 16, 16, num, 1, 0, &slot);
    s_wg.gen_rand = s_tick->gen_rand;
    s_wg.main_rand = s_tick->main_rand;
    if (rc == TR_TICK_OK)
        return TR_WG_OK;
    if (rc == TR_TICK_ERR_UNIMPLEMENTED)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_ERR_INVAL;
}

/* Sign.KillSign (Sign.cs 15-21) and the CheckSign drop (WorldGen.cs 29476-29512). */
/* Remove entry k from a checkpoint dictionary (keys/vals shift down). */
static void ck_dict_remove(tr_ck_value_t *d, int32_t k)
{
    int32_t m;
    for (m = k; m + 1 < d->n; m++) {
        d->u.dict.keys[m] = d->u.dict.keys[m + 1];
        d->u.dict.vals[m] = d->u.dict.vals[m + 1];
    }
    d->n--;
}

static tr_ck_value_t *ck_obj_get(tr_ck_value_t *o, const char *name)
{
    int32_t f;
    if (!o || o->kind != TR_CK_KIND_OBJECT)
        return NULL;
    for (f = 0; f < o->n; f++)
        if (o->u.object.names[f] && strcmp(o->u.object.names[f], name) == 0)
            return &o->u.object.fields[f];
    return NULL;
}

static tr_ck_value_t *ck_section3(const char *a, const char *b)
{
    tr_ck_section_t *sec = &s_tick->ck->bin_section[3];
    int32_t q;
    for (q = 0; q < sec->field_count; q++)
        if (sec->fields[q].name
            && (strcmp(sec->fields[q].name, a) == 0 || strcmp(sec->fields[q].name, b) == 0))
            return &sec->fields[q].value;
    return NULL;
}

static tr_ck_value_t *ck_section3_of(tr_tick_sim_t *sim, const char *a, const char *b)
{
    tr_ck_section_t *sec = &sim->ck->bin_section[3];
    int32_t q;
    for (q = 0; q < sec->field_count; q++)
        if (sec->fields[q].name
            && (strcmp(sec->fields[q].name, a) == 0 || strcmp(sec->fields[q].name, b) == 0))
            return &sec->fields[q].value;
    return NULL;
}

static int ck_te_int(tr_ck_value_t *v, int32_t *out)
{
    if (v && v->kind == TR_CK_KIND_U8) { *out = v->u8v; return 1; }
    if (v && v->kind == TR_CK_KIND_I32) { *out = v->u.i32; return 1; }
    return 0;
}

/* TileEntity.ByPosition[(x, y)] of TE type te_type: its ID, else -1 (the
 * static Find of each TE class, e.g. TEDisplayDoll.Find
 * GameContent/Tile_Entities/TEDisplayDoll.cs 90-96). */
int tr_tick_te_find(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t te_type, int32_t *id)
{
    tr_ck_value_t *bypos;
    int32_t k, t;

    *id = -1;
    bypos = ck_section3_of(sim, "TileEntity.ByPosition", "Terraria.DataStructures.TileEntity.ByPosition");
    if (!bypos || bypos->kind != TR_CK_KIND_DICT)
        return TR_TICK_OK;
    for (k = 0; k < bypos->n; k++) {
        tr_ck_value_t *key = &bypos->u.dict.keys[k];
        tr_ck_value_t *te = &bypos->u.dict.vals[k];
        if (key->kind != TR_CK_KIND_POINT16 || key->u.point16.x != x || key->u.point16.y != y)
            continue;
        if (!ck_te_int(ck_obj_get(te, "type"), &t) || t != te_type)
            return TR_TICK_OK;
        if (!ck_te_int(ck_obj_get(te, "ID"), id))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TileEntity.ID missing at %d,%d",
                                    (int)x, (int)y);
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

/* TEFoodPlatter.Find(x, y) and its item.type: *found 0 when absent. */
int tr_tick_te_food_platter_item(tr_tick_sim_t *sim, int32_t x, int32_t y, int *found,
                                 int32_t *item_type)
{
    tr_ck_value_t *bypos;
    int32_t k, t;

    *found = 0;
    *item_type = 0;
    bypos = ck_section3_of(sim, "TileEntity.ByPosition", "Terraria.DataStructures.TileEntity.ByPosition");
    if (!bypos || bypos->kind != TR_CK_KIND_DICT)
        return TR_TICK_OK;
    for (k = 0; k < bypos->n; k++) {
        tr_ck_value_t *key = &bypos->u.dict.keys[k];
        tr_ck_value_t *te = &bypos->u.dict.vals[k];
        if (key->kind != TR_CK_KIND_POINT16 || key->u.point16.x != x || key->u.point16.y != y)
            continue;
        if (!ck_te_int(ck_obj_get(te, "type"), &t)
            || t != (int32_t)sim->world.tile_entities_te_food_platter_my_entity_id)
            return TR_TICK_OK;
        if (!ck_te_int(ck_obj_get(ck_obj_get(te, "item"), "type"), item_type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TEFoodPlatter.item.type missing");
        *found = 1;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

/* TileEntity.ByID[id].type, or -1 when ByID has no such key
 * (PlayerInteractionAnchor.IsInValidUseTileEntity / GetTileEntity,
 * DataStructures/PlayerInteractionAnchor.cs 32-46). */
int tr_tick_te_type_by_id(tr_tick_sim_t *sim, int32_t id, int32_t *te_type)
{
    tr_ck_value_t *byid;
    int32_t q;

    *te_type = -1;
    byid = ck_section3_of(sim, "TileEntity.ByID", "Terraria.DataStructures.TileEntity.ByID");
    if (!byid || byid->kind != TR_CK_KIND_DICT)
        return TR_TICK_OK;
    for (q = 0; q < byid->n; q++)
        if (byid->u.dict.keys[q].kind == TR_CK_KIND_I32 && byid->u.dict.keys[q].u.i32 == id) {
            if (!ck_te_int(ck_obj_get(&byid->u.dict.vals[q], "type"), te_type))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TileEntity.type missing id %d", (int)id);
            return TR_TICK_OK;
        }
    return TR_TICK_OK;
}

/* TEFoodPlatter at (x, y) (TEFoodPlatter.Find / Kill). mode 0: the
 * KillTile and CheckFoodPlatter test, a platter holding food fails closed
 * (DropItem, WorldGen.cs 46365 / 60232); mode 1: TEFoodPlatter.Kill.
 * TEFoodPlatter.Find GameContent/Tile_Entities/TEFoodPlatter.cs 75-81
 * TEFoodPlatter.Kill GameContent/Tile_Entities/TEFoodPlatter.cs 65-73 */
int tr_worldgen_food_platter_te(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int mode)
{
    tr_ck_value_t *bypos, *byid;
    int32_t k;

    (void)sim;
    if (!s_tick)
        return TR_WG_OK;
    bypos = ck_section3("TileEntity.ByPosition", "Terraria.DataStructures.TileEntity.ByPosition");
    byid = ck_section3("TileEntity.ByID", "Terraria.DataStructures.TileEntity.ByID");
    if (!bypos || bypos->kind == TR_CK_KIND_NULL)
        return TR_WG_OK;
    if (bypos->kind != TR_CK_KIND_DICT) {
        if (bypos->n == 0)
            return TR_WG_OK;
        tr_tick_sim_fail(s_tick, TR_TICK_ERR_STATE, "TileEntity.ByPosition kind");
        return TR_WG_ERR_INVAL;
    }
    for (k = 0; k < bypos->n; k++) {
        tr_ck_value_t *key = &bypos->u.dict.keys[k];
        tr_ck_value_t *te = &bypos->u.dict.vals[k];
        tr_ck_value_t *tv = ck_obj_get(te, "type");
        tr_ck_value_t *iv = ck_obj_get(te, "ID");
        int32_t t = -1, id, q;

        if (key->kind != TR_CK_KIND_POINT16 || key->u.point16.x != x || key->u.point16.y != y)
            continue;
        if (tv && tv->kind == TR_CK_KIND_U8)
            t = tv->u8v;
        else if (tv && tv->kind == TR_CK_KIND_I32)
            t = tv->u.i32;
        if (t != (int32_t)s_tick->world.tile_entities_te_food_platter_my_entity_id)
            return TR_WG_OK;
        if (mode == 2) {
            /* Found: the held item's type (mouse-over icon). */
            tr_ck_value_t *it = ck_obj_get(ck_obj_get(te, "item"), "type");
            if (!it || it->kind != TR_CK_KIND_I32) {
                tr_tick_sim_fail(s_tick, TR_TICK_ERR_STATE, "TEFoodPlatter.item.type missing");
                return TR_WG_ERR_INVAL;
            }
            return 1 + it->u.i32;
        }
        if (mode == 0) {
            tr_ck_value_t *st = ck_obj_get(ck_obj_get(te, "item"), "stack");
            if (!st || st->kind != TR_CK_KIND_I32) {
                tr_tick_sim_fail(s_tick, TR_TICK_ERR_STATE, "TEFoodPlatter.item missing");
                return TR_WG_ERR_INVAL;
            }
            if (st->u.i32 > 0) {
                /* TEFoodPlatter.DropItem (WorldGen.cs 46371-46379, 60242-60247)
                 * and InterruptItemUsageIfOverTile(520). Returns 1. */
                int handled = 0;
                int drc;
                s_tick->gen_rand = s_wg.gen_rand;
                s_tick->main_rand = s_wg.main_rand;
                drc = tr_player_te_kill_tile_drop(s_tick, x, y, &handled);
                s_wg.gen_rand = s_tick->gen_rand;
                s_wg.main_rand = s_tick->main_rand;
                if (drc != TR_TICK_OK)
                    return drc == TR_TICK_ERR_UNIMPLEMENTED ? TR_WG_ERR_UNIMPLEMENTED : TR_WG_ERR_INVAL;
                return handled ? 1 : TR_WG_OK;
            }
            return TR_WG_OK;
        }
        id = (iv && iv->kind == TR_CK_KIND_I32) ? iv->u.i32 : -1;
        tr_tick_collections_touch(s_tick->ck, "TileEntity.ByID");
        tr_tick_collections_touch(s_tick->ck, "TileEntity.ByPosition");
        ck_dict_remove(bypos, k);
        if (byid && byid->kind == TR_CK_KIND_DICT)
            for (q = 0; q < byid->n; q++)
                if (byid->u.dict.keys[q].kind == TR_CK_KIND_I32 && byid->u.dict.keys[q].u.i32 == id) {
                    ck_dict_remove(byid, q);
                    break;
                }
        return TR_WG_OK;
    }
    return TR_WG_OK;
}

/* CheckWeaponsRack's TEWeaponsRack.Find(x, y) (WorldGen.cs 31549,
 * TEWeaponsRack.cs). A legacy 334 rack has none; one that has fails closed
 * (DropItem and Kill belong to the 471 rack port). */
int tr_worldgen_weapons_rack_te(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_ck_value_t *bypos;
    int32_t k;

    (void)sim;
    if (!s_tick)
        return TR_WG_OK;
    bypos = ck_section3("TileEntity.ByPosition", "Terraria.DataStructures.TileEntity.ByPosition");
    if (!bypos || bypos->kind == TR_CK_KIND_NULL)
        return TR_WG_OK;
    if (bypos->kind != TR_CK_KIND_DICT) {
        if (bypos->n == 0)
            return TR_WG_OK;
        tr_tick_sim_fail(s_tick, TR_TICK_ERR_STATE, "TileEntity.ByPosition kind");
        return TR_WG_ERR_INVAL;
    }
    for (k = 0; k < bypos->n; k++) {
        tr_ck_value_t *key = &bypos->u.dict.keys[k];
        tr_ck_value_t *tv = ck_obj_get(&bypos->u.dict.vals[k], "type");
        int32_t t = -1;

        if (key->kind != TR_CK_KIND_POINT16 || key->u.point16.x != x || key->u.point16.y != y)
            continue;
        if (tv && tv->kind == TR_CK_KIND_U8)
            t = tv->u8v;
        else if (tv && tv->kind == TR_CK_KIND_I32)
            t = tv->u.i32;
        if (t != (int32_t)s_tick->world.tile_entities_te_weapons_rack_my_entity_id)
            return TR_WG_OK;
        tr_tick_sim_fail(s_tick, TR_TICK_ERR_UNIMPLEMENTED,
                         "unimplemented CheckWeaponsRack TEWeaponsRack at a 334 rack WorldGen.cs:31549");
        return TR_WG_ERR_UNIMPLEMENTED;
    }
    return TR_WG_OK;
}

/* Item frame break (CheckSign type 395): TEItemFrame.Find + DropItem
 * (WorldGen.cs 29457-29463, TEItemFrame.cs 75-114), the 3270 frame item,
 * TEItemFrame.Kill (TEItemFrame.cs 65-73). A framed item fails closed. */
static int item_frame_broken(int32_t fx, int32_t fy)
{
    tr_ck_value_t *bypos = ck_section3("TileEntity.ByPosition",
                                       "Terraria.DataStructures.TileEntity.ByPosition");
    tr_ck_value_t *byid = ck_section3("TileEntity.ByID", "Terraria.DataStructures.TileEntity.ByID");
    int32_t k, id = -1, pk = -1;
    int rc;

    if (bypos && bypos->kind == TR_CK_KIND_DICT) {
        for (k = 0; k < bypos->n; k++) {
            tr_ck_value_t *key = &bypos->u.dict.keys[k];
            tr_ck_value_t *te = &bypos->u.dict.vals[k];
            tr_ck_value_t *tv = ck_obj_get(te, "type");
            tr_ck_value_t *iv = ck_obj_get(te, "ID");
            int32_t t = -1;
            if (key->kind != TR_CK_KIND_POINT16 || key->u.point16.x != fx || key->u.point16.y != fy)
                continue;
            if (tv && tv->kind == TR_CK_KIND_U8) t = tv->u8v;
            else if (tv && tv->kind == TR_CK_KIND_I32) t = tv->u.i32;
            if (t != (int32_t)s_tick->world.tile_entities_te_item_frame_my_entity_id)
                break;
            pk = k;
            id = (iv && iv->kind == TR_CK_KIND_I32) ? iv->u.i32 : -1;
            {
                tr_ck_value_t *item = ck_obj_get(te, "item");
                tr_ck_value_t *st = ck_obj_get(item, "stack");
                if (!st || st->kind != TR_CK_KIND_I32) {
                    tr_tick_sim_fail(s_tick, TR_TICK_ERR_STATE, "TEItemFrame.item missing TEItemFrame.cs 108");
                    return TR_WG_ERR_INVAL;
                }
                if (st->u.i32 > 0) {
                    /* TEItemFrame.DropItem (TEItemFrame.cs 108-114) and
                     * Main.LocalPlayer.InterruptItemUsageIfOverTile(395)
                     * (Player.cs 3191-3196), the same drop the KillTile 395
                     * arm takes (WorldGen.cs 29461-29463, 46341-46363). */
                    int handled = 0;
                    int drc;
                    s_tick->gen_rand = s_wg.gen_rand;
                    s_tick->main_rand = s_wg.main_rand;
                    drc = tr_player_te_kill_tile_drop(s_tick, fx, fy, &handled);
                    s_wg.gen_rand = s_tick->gen_rand;
                    s_wg.main_rand = s_tick->main_rand;
                    if (drc != TR_TICK_OK)
                        return drc == TR_TICK_ERR_UNIMPLEMENTED ? TR_WG_ERR_UNIMPLEMENTED
                                                                : TR_WG_ERR_INVAL;
                    (void)handled;
                }
            }
            break;
        }
    } else if (bypos && bypos->kind != TR_CK_KIND_NULL && bypos->n != 0) {
        tr_tick_sim_fail(s_tick, TR_TICK_ERR_STATE, "TileEntity.ByPosition kind");
        return TR_WG_ERR_INVAL;
    }
    rc = wg_new_item_32(fx, fy, 3270);
    if (rc < 0)
        return rc;
    if (pk >= 0) {
        tr_tick_collections_touch(s_tick->ck, "TileEntity.ByID");
        tr_tick_collections_touch(s_tick->ck, "TileEntity.ByPosition");
        ck_dict_remove(bypos, pk);
        if (byid && byid->kind == TR_CK_KIND_DICT) {
            for (k = 0; k < byid->n; k++) {
                tr_ck_value_t *key = &byid->u.dict.keys[k];
                if (key->kind == TR_CK_KIND_I32 && key->u.i32 == id) {
                    ck_dict_remove(byid, k);
                    break;
                }
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_sign_broken(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t sign_x,
                            int32_t sign_y, int32_t type, int32_t style)
{
    int rc;
    (void)sim;
    if (!s_tick)
        return TR_WG_OK;
    if (type != 395) {
        tr_ck_value_t *arr = NULL;
        {
            tr_ck_section_t *sec = &s_tick->ck->bin_section[3];
            int32_t q;
            for (q = 0; q < sec->field_count; q++)
                if (sec->fields[q].name && strcmp(sec->fields[q].name, "Main.sign") == 0)
                    arr = &sec->fields[q].value;
        }
        if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)) {
            tr_tick_sim_fail(s_tick, TR_TICK_ERR_STATE, "Main.sign missing Sign.cs 17");
            return TR_WG_ERR_INVAL;
        }
        {
            int32_t k, f;
            for (k = 0; k < arr->n && k < 1000; k++) {
                tr_ck_value_t *o = &arr->u.seq.items[k];
                int32_t sx = -1, sy = -1;
                if (o->kind != TR_CK_KIND_OBJECT)
                    continue;
                for (f = 0; f < o->n; f++) {
                    const char *nm = o->u.object.names[f];
                    if (!nm || o->u.object.fields[f].kind != TR_CK_KIND_I32)
                        continue;
                    if (strcmp(nm, "x") == 0) sx = o->u.object.fields[f].u.i32;
                    else if (strcmp(nm, "y") == 0) sy = o->u.object.fields[f].u.i32;
                }
                if (sx == sign_x && sy == sign_y)
                    o->kind = TR_CK_KIND_NULL;
            }
        }
    }
    if (type == 395)
        return item_frame_broken(sign_x, sign_y);
    switch (type) {
    case 85: {
        int32_t item = 321;
        if (style >= 6 && style <= 10)
            item = 3229 + style - 6;
        else if (style >= 1 && style <= 5)
            item = 1173 + style - 1;
        rc = wg_new_item_32(x, y, item);
        if (rc < 0)
            return rc;
        if (s_tick->world.net_mode != 1 && tr_rng_next_max(&s_wg.gen_rand, 2, 29485u) == 0
            && count_npc_type(s_tick, 316) < 2) {
            int32_t plr = player_for_tile(s_tick, x, y);
            const tr_tick_player_t *pl;
            if (plr < 0 || plr >= TR_TICK_SIM_PLAYER_CAP)
                plr = 0;
            pl = &s_tick->players[plr];
            if ((pl->zone4.value & (uint8_t)(1u << 6)) != 0 || !s_tick->world.day_time
                || (double)y > s_tick->world.world_surface) {
                s_tick->gen_rand = s_wg.gen_rand;
                s_tick->main_rand = s_wg.main_rand;
                rc = tr_npc_spawn_on_player(s_tick, plr, 316);
                s_wg.gen_rand = s_tick->gen_rand;
                s_wg.main_rand = s_tick->main_rand;
                if (rc != TR_TICK_OK)
                    return rc == TR_TICK_ERR_UNIMPLEMENTED ? TR_WG_ERR_UNIMPLEMENTED : TR_WG_ERR_INVAL;
            }
        }
        return TR_WG_OK;
    }
    case 425: return wg_new_item_32(sign_x, sign_y, 3617);
    case 573: return wg_new_item_32(sign_x, sign_y, 4710);
    case 511: return wg_new_item_32(sign_x, sign_y, 4320);
    case 510: return wg_new_item_32(sign_x, sign_y, 4319);
    default: return wg_new_item_32(x, y, 171);
    }
}

int tr_worldgen_tile_dust(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type,
                          int32_t frame_x, int32_t frame_y, int32_t liquid)
{
    int rc;
    (void)sim;
    if (!s_tick)
        return 1;
    s_tick->gen_rand = s_wg.gen_rand;
    s_tick->main_rand = s_wg.main_rand;
    rc = tr_world_make_tile_dust(s_tick, x, y, type, frame_x, frame_y, liquid);
    s_wg.gen_rand = s_tick->gen_rand;
    s_wg.main_rand = s_tick->main_rand;
    if (rc == TR_TICK_OK)
        return 0;
    if (rc == TR_TICK_ERR_UNIMPLEMENTED)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_ERR_INVAL;
}

int tr_worldgen_new_item_stack(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t w,
                               int32_t h, int32_t type, int32_t stack)
{
    int rc;
    int32_t slot = -1;

    (void)sim;
    if (!s_tick)
        return TR_WG_OK;
    s_tick->gen_rand = s_wg.gen_rand;
    s_tick->main_rand = s_wg.main_rand;
    rc = tr_item_new_item(s_tick, x, y, w, h, type, stack, 0, &slot);
    s_wg.gen_rand = s_tick->gen_rand;
    s_wg.main_rand = s_tick->main_rand;
    if (rc == TR_TICK_OK)
        return TR_WG_OK;
    return rc == TR_TICK_ERR_UNIMPLEMENTED ? TR_WG_ERR_UNIMPLEMENTED : TR_WG_ERR_INVAL;
}

int tr_worldgen_chest_can_destroy(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int ok = 1;
    int rc;

    (void)sim;
    if (!s_tick)
        return TR_WG_ERR_UNIMPLEMENTED;
    rc = tr_player_chest_can_destroy(s_tick, x, y, &ok);
    if (rc != TR_TICK_OK)
        return rc == TR_TICK_ERR_UNIMPLEMENTED ? TR_WG_ERR_UNIMPLEMENTED : TR_WG_ERR_INVAL;
    return ok ? 1 : 0;
}

int tr_worldgen_chest_item_drop(tr_worldgen_sim_t *sim, int32_t type, int32_t frame_x,
                                int32_t *out)
{
    /* WorldGen.GetChestItemDrop WorldGen.cs 41799-41806: Chest.chestItemSpawn
     * (chestItemSpawn2 for 467) at frameX / 36, read from the checkpoint. */
    const char *name = type == 467 ? "Terraria.Chest.chestItemSpawn2"
                                   : "Terraria.Chest.chestItemSpawn";
    tr_ck_section_t *sec;
    int32_t f;
    int32_t idx = frame_x / 36;

    (void)sim;
    *out = 0;
    if (!s_tick || !s_tick->ck)
        return TR_WG_ERR_UNIMPLEMENTED;
    sec = &s_tick->ck->bin_section[0];
    for (f = 0; f < sec->field_count; f++) {
        const tr_ck_value_t *v = &sec->fields[f].value;

        if (!sec->fields[f].name || strcmp(sec->fields[f].name, name) != 0)
            continue;
        if (v->kind != TR_CK_KIND_ARRAY || idx < 0 || idx >= v->n
            || v->u.seq.items[idx].kind != TR_CK_KIND_I32)
            return TR_WG_ERR_INVAL;
        *out = v->u.seq.items[idx].u.i32;
        return TR_WG_OK;
    }
    return TR_WG_ERR_UNIMPLEMENTED;
}

int tr_worldgen_orb_smash_drops(tr_worldgen_sim_t *sim, int32_t origin_x,
                                int32_t origin_y, int crimson)
{
    int rc;

    (void)sim;
    if (!s_tick)
        return TR_WG_OK;
    /* Drops write sim streams. KillTile then copies s_wg back onto sim. */
    s_tick->gen_rand = s_wg.gen_rand;
    s_tick->main_rand = s_wg.main_rand;
    rc = tr_tick_orb_smash_drops(s_tick, origin_x, origin_y, crimson);
    s_wg.gen_rand = s_tick->gen_rand;
    s_wg.main_rand = s_tick->main_rand;
    if (rc == TR_TICK_OK)
        return TR_WG_OK;
    if (rc == TR_TICK_ERR_UNIMPLEMENTED)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_ERR_INVAL;
}

/* WorldGen.OreRunner WorldGen.cs 34068-34126 on s_wg. SquareTileFrame runs
 * nested in Check3x2 (destroyObject still set), as in C#. */
static int smash_ore_runner(int32_t i, int32_t j, double strength, int32_t steps,
                            uint16_t type)
{
    tr_world_t *w = &s_tick->ck->world;
    double num = strength;
    double num2 = (double)steps;
    double vx = (double)i, vy = (double)j;
    double dx, dy;
    int rc;

    dx = (double)tr_rng_next_range(&s_wg.gen_rand, -10, 11, 34076u) * 0.1;
    dy = (double)tr_rng_next_range(&s_wg.gen_rand, -10, 11, 34077u) * 0.1;
    while (num > 0.0 && num2 > 0.0) {
        int32_t num3, num4, num5, num6, k, l;
        if (vy < 0.0 && num2 > 0.0 && type == 59)
            num2 = 0.0;
        num = strength * (num2 / (double)steps);
        num2 -= 1.0;
        num3 = (int32_t)(vx - num * 0.5);
        num4 = (int32_t)(vx + num * 0.5);
        num5 = (int32_t)(vy - num * 0.5);
        num6 = (int32_t)(vy + num * 0.5);
        if (num3 < 0) num3 = 0;
        if (num4 > s_tick->world.max_tiles_x) num4 = s_tick->world.max_tiles_x;
        if (num5 < 0) num5 = 0;
        if (num6 > s_tick->world.max_tiles_y) num6 = s_tick->world.max_tiles_y;
        for (k = num3; k < num4; k++) {
            for (l = num5; l < num6; l++) {
                double lim = strength * 0.5
                    * (1.0 + (double)tr_rng_next_range(&s_wg.gen_rand, -10, 11, 34108u) * 0.015);
                size_t id;
                uint16_t t;
                if (!(fabs((double)k - vx) + fabs((double)l - vy) < lim))
                    continue;
                if (!wu_in_array(w, k, l) || !wu_active(w, k, l))
                    continue;
                id = wu_id(w, k, l);
                t = w->tile_type[id];
                if (!(tr_tile_sets_can_be_cleared_during_ore_runner((int32_t)t)
                      || (s_tick->world.remix_world && t == 230)
                      || (t == 225 && w->wall_type[id] != 108)))
                    continue;
                w->tile_type[id] = type;
                /* Tile.ClearBlockPaintAndCoating Tile.cs 793-798. */
                w->state[id].bits &= ~TR_STATE_COLOR_MASK;
                w->visibility[id] &= (uint8_t)~(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT);
                mark_radius(s_tick, k, l, 2);
                rc = tr_worldgen_square_tile_frame(&s_wg, k, l, 1);
                if (rc < 0)
                    return rc;
            }
        }
        vx += dx;
        vy += dy;
        dx += (double)tr_rng_next_range(&s_wg.gen_rand, -10, 11, 34119u) * 0.05;
        if (dx > 1.0) dx = 1.0;
        if (dx < -1.0) dx = -1.0;
    }
    return TR_WG_OK;
}

/* WorldGen.SmashAltar WorldGen.cs 34128-34268. Main.NewText and the
 * achievement are presentation. */
int tr_worldgen_tile_break_projectile(tr_worldgen_sim_t *sim, float x, float y,
                                      int32_t type, int32_t damage, float knock_back)
{
    int32_t slot = -1;
    int rc;

    if (!s_tick || !sim || sim->gen)
        return TR_WG_OK;
    s_tick->gen_rand = s_wg.gen_rand;
    s_tick->main_rand = s_wg.main_rand;
    rc = tr_projectile_new(s_tick, x, y, 0.0f, 0.0f, type, damage, knock_back,
                           s_tick->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    s_wg.gen_rand = s_tick->gen_rand;
    s_wg.main_rand = s_tick->main_rand;
    if (rc == TR_TICK_OK)
        return TR_WG_OK;
    return rc == TR_TICK_ERR_UNIMPLEMENTED ? TR_WG_ERR_UNIMPLEMENTED : TR_WG_ERR_INVAL;
}

int tr_worldgen_smash_altar(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_tick_sim_t *t = s_tick;
    int32_t num, num2, num4, k, num10, l, plr;
    double num3;
    int32_t *tier;
    int rc;

    if (!t || !sim || sim->gen)
        return TR_WG_OK;
    if (t->world.net_mode == 1 || !t->world.hard_mode || sim->no_tile_actions)
        return TR_WG_OK;
    num = t->world.world_gen_altar_count % 3;
    num2 = t->world.world_gen_altar_count / 3 + 1;
    num3 = (double)t->world.max_tiles_x / 4200.0;
    num4 = 1 - num;
    num3 = num3 * 310.0 - (double)(85 * num);
    num3 *= 0.85;
    num3 /= (double)num2;
    /* Drunk worlds re-roll tiers before each -1 check. WorldGen.cs 34141-34145
     * (adamantite), 34168-34173 (mythril), 34194-34199 (cobalt). */
    tier = &t->world.world_gen_saved_ore_tiers_adamantite;
    if (t->world.drunk_world) {
        if (*tier == 111)
            *tier = 223;
        else if (*tier == 223)
            *tier = 111;
    }
    if (num == 0) {
        tier = &t->world.world_gen_saved_ore_tiers_cobalt;
        if (*tier == -1) {
            *tier = 107;
            if (tr_rng_next_max(&s_wg.gen_rand, 2, 34160u) == 0)
                *tier = 221;
        }
        if (*tier == 221)
            num3 *= 0.8999999761581421;
        num3 *= 1.0499999523162842;
    } else if (num == 1) {
        tier = &t->world.world_gen_saved_ore_tiers_mythril;
        if (t->world.drunk_world) {
            if (*tier == 108)
                *tier = 222;
            else if (*tier == 222)
                *tier = 108;
        }
        if (*tier == -1) {
            *tier = 108;
            if (tr_rng_next_max(&s_wg.gen_rand, 2, 34191u) == 0)
                *tier = 222;
        }
        if (*tier == 222)
            num3 *= 0.8999999761581421;
    } else {
        if (t->world.drunk_world) {
            tier = &t->world.world_gen_saved_ore_tiers_cobalt;
            if (*tier == 107)
                *tier = 221;
            else if (*tier == 221)
                *tier = 107;
        }
        tier = &t->world.world_gen_saved_ore_tiers_adamantite;
        if (*tier == -1) {
            *tier = 111;
            if (tr_rng_next_max(&s_wg.gen_rand, 2, 34220u) == 0)
                *tier = 223;
        }
        if (*tier == 223)
            num3 *= 0.8999999761581421;
    }
    num = *tier;
    /* NetMessage.SendData(7) on flag is netMode 0 no-op. */
    for (k = 0; (double)k < num3; k++) {
        int32_t i2 = tr_rng_next_range(&s_wg.gen_rand, 100, t->world.max_tiles_x - 100, 34237u);
        double num8 = t->world.world_surface;
        double num9;
        int32_t j2, sa, sb;
        if (num == 108 || num == 222)
            num8 = t->world.rock_layer;
        if (num == 111 || num == 223)
            num8 = (t->world.rock_layer + t->world.rock_layer + (double)t->world.max_tiles_y) / 3.0;
        j2 = tr_rng_next_range(&s_wg.gen_rand, (int32_t)num8, t->world.max_tiles_y - 150, 34243u);
        if (t->world.remix_world) {
            /* Remix worlds draw j2 from the underworld band. WorldGen.cs 34244-34252. */
            num9 = (double)t->world.max_tiles_x - 350.0;
            if (num == 108 || num == 222)
                num9 = (t->world.rock_layer + t->world.rock_layer
                        + (double)t->world.max_tiles_y - 350.0) / 3.0;
            if (num == 111 || num == 223)
                num9 = t->world.rock_layer - 25.0;
            j2 = tr_rng_next_range(&s_wg.gen_rand, (int32_t)t->world.world_surface + 15,
                                   (int32_t)num9, 34251u);
        }
        if (t->world.tenth_anniversary_world) {
            sa = tr_rng_next_range(&s_wg.gen_rand, 5, 11 + num4, 34258u);
            sb = tr_rng_next_range(&s_wg.gen_rand, 5, 11 + num4, 34258u);
        } else {
            sa = tr_rng_next_range(&s_wg.gen_rand, 5, 9 + num4, 34258u);
            sb = tr_rng_next_range(&s_wg.gen_rand, 5, 9 + num4, 34258u);
        }
        rc = smash_ore_runner(i2, j2, (double)sa, sb, (uint16_t)num);
        if (rc < 0)
            return rc;
    }
    /* Wraiths. WorldGen.cs 34261-34266. */
    num10 = tr_rng_next_max(&s_wg.main_rand, 2, 34262u) + 1;
    plr = pot_closest_player(t, i, j);
    for (l = 0; l < num10; l++) {
        t->gen_rand = s_wg.gen_rand;
        t->main_rand = s_wg.main_rand;
        rc = tr_npc_spawn_on_player(t, plr, 82);
        s_wg.gen_rand = t->gen_rand;
        s_wg.main_rand = t->main_rand;
        if (rc == TR_TICK_ERR_UNIMPLEMENTED)
            return TR_WG_ERR_UNIMPLEMENTED;
        if (rc != TR_TICK_OK)
            return TR_WG_ERR_INVAL;
    }
    t->world.world_gen_altar_count++;
    return TR_WG_OK;
}

int tr_worldgen_plantera_bulb_spawn(tr_worldgen_sim_t *sim, int32_t i,
                                    int32_t j)
{
    float num6;
    float num7;
    float num8;
    float num9;
    int32_t plr;
    int32_t m;
    int32_t n;
    int rc;

    /* WorldGen.CheckJunglePlant type 238 NPC.SpawnOnPlayer WorldGen.cs 33244. */
    (void)sim;
    if (!s_tick)
        return TR_WG_OK;
    s_tick->gen_rand = s_wg.gen_rand;
    s_tick->main_rand = s_wg.main_rand;
    num6 = (float)(i * 16);
    num7 = (float)(j * 16);
    num8 = -1.0f;
    plr = 0;
    n = s_tick->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    if (n > 255)
        n = 255;
    for (m = 0; m < 255; m++) {
        const tr_tick_player_t *p;
        float px;
        float py;

        if (m >= n)
            continue;
        p = &s_tick->players[m];
        px = p->position.x;
        py = p->position.y;
        num9 = fabsf(px - num6) + fabsf(py - num7);
        if (num9 < num8 || num8 == -1.0f) {
            plr = m;
            num8 = num9;
        }
    }
    if (num8 / 16.0f < 50.0f) {
        rc = tr_npc_spawn_on_player(s_tick, plr, 262);
        s_wg.gen_rand = s_tick->gen_rand;
        s_wg.main_rand = s_tick->main_rand;
        if (rc == TR_TICK_OK)
            return TR_WG_OK;
        if (rc == TR_TICK_ERR_UNIMPLEMENTED)
            return TR_WG_ERR_UNIMPLEMENTED;
        return TR_WG_ERR_INVAL;
    }
    s_wg.gen_rand = s_tick->gen_rand;
    s_wg.main_rand = s_tick->main_rand;
    return TR_WG_OK;
}

static int wall_drop_item(int32_t wall)
{
    /* KillWall_GetItemDrops WorldGen.cs 43730-44388. Body in tile_drops.c. */
    return (int)tr_world_kill_wall_get_item_drops(wall);
}

#define TR_KILL_WALL_COLOR_MASK UINT32_C(0x00001f00)

/* KillWall_MakeWallDust dust type, WorldGen.cs 44390-45015. Some walls
 * roll genRand for the type; that happens on and off screen. */
static int32_t wall_dust_type(tr_tick_sim_t *sim, int32_t wall)
{
    static const int16_t k_switch[][2] = {
        {316, 36}, {317, 36},
        {7, 275}, {17, 275}, {94, 275}, {95, 275}, {100, 275}, {101, 275}, {331, 275},
        {8, 276}, {18, 276}, {98, 276}, {99, 276}, {104, 276}, {105, 276}, {332, 276},
        {9, 277}, {19, 277}, {96, 277}, {97, 277}, {102, 277}, {103, 277}, {333, 277},
        {232, 82}, {231, 8}, {233, 18}, {237, 6}, {238, 61}, {239, 242}, {240, 135},
        {15, 38}, {247, 38}, {22, 51}, {28, 51}, {248, 51}, {40, 51}, {249, 51},
        {48, 1}, {49, 1}, {50, 1}, {51, 1}, {52, 1}, {53, 1}, {54, 1}, {55, 1},
        {56, 1}, {57, 1}, {58, 1}, {185, 1}, {250, 1}, {251, 1}, {252, 1},
        {253, 1}, {254, 1}, {255, 1}, {256, 1}, {257, 1}, {258, 1}, {259, 1},
        {260, 1}, {274, 1}, {314, 1},
        {70, 47}, {265, 47}, {71, 80}, {266, 80}, {79, 37}, {267, 37},
        {81, 123}, {268, 123},
        {188, 37}, {189, 37}, {190, 37}, {191, 37}, {276, 37}, {277, 37}, {278, 37}, {279, 37},
        {192, 117}, {193, 117}, {194, 117}, {195, 117}, {280, 117}, {281, 117}, {282, 117}, {283, 117},
        {201, 17}, {289, 17}, {206, 1}, {294, 1},
        {212, 1}, {213, 1}, {214, 1}, {215, 1}, {300, 1}, {301, 1}, {302, 1}, {303, 1},
        {217, 37}, {305, 37}, {218, 155}, {306, 155}, {219, 17}, {307, 17},
        {220, 37}, {308, 37}, {221, 155}, {309, 155}, {222, 37}, {310, 37},
        {312, -1}, {313, -1}, {315, -1}
    };
    /* Later single-wall assignments, WorldGen.cs 44622-45000, in order. */
    static const int16_t k_after[][2] = {
        {148, -1}, {1, 1}, {5, 1}, {6, 1}, {107, 1}, {35, 37}, {4, 7}, {106, 7},
        {12, 9}, {336, 9}, {10, 10}, {334, 10}, {11, 11}, {335, 11}, {21, 13},
        {34, 32}, {225, 1}, {145, 8}, {23, 38}, {24, 36}, {25, 48}, {339, 48},
        {179, 236}, {178, 236}, {183, 236}, {181, 240}, {180, 240}, {184, 240},
        {113, 189}, {114, 190}, {115, 191}, {177, 25}, {13, 25}, {338, 25}
    };
    static const int16_t k_after2[][2] = {
        {319, 171}, {321, 308}, {322, 308}, {318, 226}, {142, 210}, {143, 210},
        {224, 265}, {323, 314}, {324, 315}, {325, 316}, {326, 317}, {327, 318},
        {328, 319}, {329, 320}, {330, 321}, {320, 0}, {341, 258}, {342, 301},
        {343, 299}, {344, 300}, {345, 305}, {173, 128}, {174, 117}, {175, 42},
        {176, 226}
    };
    static const int16_t k_after3[][2] = {
        {26, 49}, {30, 49}, {340, 49}, {29, 50}, {32, 50}, {31, 51}, {14, 109},
        {20, 109}, {337, 109}, {241, 286}
    };
    static const int16_t k_after4[][2] = {
        {33, 14}, {41, 77}, {42, 78}, {43, 78}, {36, 26}, {37, 32}, {38, 2},
        {39, 1}, {45, 81}, {46, 83}, {47, 84}, {85, 126}, {63, 3}, {65, 3},
        {66, 3}, {68, 3}, {64, 40}, {67, 40}, {84, 80}, {60, 3}, {167, 81},
        {147, 51}, {146, 9}, {109, 144}, {110, 145}, {111, 146}, {86, 147},
        {108, 147}, {87, 148}, {136, 13}, {137, 13}, {168, 13}, {169, 13},
        {172, 13}, {226, 13}, {227, 13}, {242, 13}, {243, 13}, {72, 40},
        {73, 16}, {74, 26}, {80, 26}
    };
    static const int16_t k_after5[][2] = {
        {75, 26}, {76, 4}, {77, 5}, {81, 5}, {78, 7}, {244, 7}, {82, 36}
    };
    static const int16_t k_after6[][2] = {
        {138, 77}, {139, 78}, {140, 79}, {141, 126}, {149, 214}, {150, 214},
        {151, 215}, {152, 215}, {245, 195}
    };
    int32_t num = 0;
    size_t n;
    tr_rng_stream_t *g = &sim->gen_rand;

    for (n = 0; n < sizeof(k_switch) / sizeof(k_switch[0]); n++)
        if (k_switch[n][0] == wall)
            num = k_switch[n][1];
    switch (wall) {
    case 3: case 246:
        num = tr_rng_next_max(g, 2, 44438u) != 0 ? 1 : 14;
        break;
    case 69: case 264:
        num = tr_rng_next_max(g, 2, 44475u) != 0 ? 17 : 14;
        break;
    case 83: case 234: case 269:
        num = tr_rng_next_max(g, 2, 44494u) == 0 ? 1 : 117;
        break;
    case 200: case 202: case 288: case 290:
        num = tr_rng_next_max(g, 2, 44528u) != 0 ? 70 : 69;
        break;
    case 203: case 291:
        num = tr_rng_next_max(g, 2, 44535u) != 0 ? 68 : 69;
        break;
    case 208: case 209: case 210: case 211: case 296: case 297: case 298: case 299:
        num = tr_rng_next_max(g, 2, 44554u) != 0 ? 125 : 155;
        break;
    default:
        break;
    }
    for (n = 0; n < sizeof(k_after) / sizeof(k_after[0]); n++)
        if (k_after[n][0] == wall)
            num = k_after[n][1];
    if (wall == 186)
        num = tr_rng_next_range(g, 68, 71, 44690u);
    for (n = 0; n < sizeof(k_after2) / sizeof(k_after2[0]); n++)
        if (k_after2[n][0] == wall)
            num = k_after2[n][1];
    if (wall == 182)
        num = tr_rng_next_max(g, 2, 44766u) != 0 ? 23 : 6;
    if (wall >= 153 && wall <= 166) {
        switch (wall) {
        case 154: case 158: num = 86; break;
        case 163: case 166: num = 87; break;
        case 162: case 165: num = 88; break;
        case 156: case 160: num = 89; break;
        case 161: case 164: num = 90; break;
        case 155: case 159: num = 91; break;
        case 153: case 157: num = 138; break;
        default: break;
        }
    }
    for (n = 0; n < sizeof(k_after3) / sizeof(k_after3[0]); n++)
        if (k_after3[n][0] == wall)
            num = k_after3[n][1];
    if (wall >= 88 && wall <= 93) {
        num = 86 + wall - 88;
        if (wall == 93)
            num = tr_rng_next_range(g, 88, 94, 44825u);
    }
    for (n = 0; n < sizeof(k_after4) / sizeof(k_after4[0]); n++)
        if (k_after4[n][0] == wall)
            num = k_after4[n][1];
    if (wall == 144)
        num = tr_rng_next_max(g, 2, 44943u) != 0 ? 118 : 10;
    for (n = 0; n < sizeof(k_after5) / sizeof(k_after5[0]); n++)
        if (k_after5[n][0] == wall)
            num = k_after5[n][1];
    if (wall == 27)
        num = tr_rng_next_max(g, 2, 44962u) != 0 ? 1 : 7;
    for (n = 0; n < sizeof(k_after6) / sizeof(k_after6[0]); n++)
        if (k_after6[n][0] == wall)
            num = k_after6[n][1];
    return num;
}

/* n calls of KillWall_MakeWallDust (WorldGen.cs 44390-45031) through
 * Dust.NewDust, which culls off screen before its Main.rand draws. */
static int make_wall_dust(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t wall, int32_t n)
{
    int32_t k;
    int rc;

    for (k = 0; k < n; k++) {
        int32_t ds = 6000;
        int32_t num = wall_dust_type(sim, wall);

        if (wall == 44 || wall == 346) {
            rc = tr_npc_dust_new(sim, (float)(x * 16), (float)(y * 16), 16, 16, 66,
                                 0.0f, 0.0f, 100, (uint8_t)sim->world.disco_r,
                                 (uint8_t)sim->world.disco_g, (uint8_t)sim->world.disco_b,
                                 255, 0.75f, &ds);
            if (rc == TR_TICK_OK && ds >= 0 && ds < 6000)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        } else if ((wall < 133 || wall > 135) && (wall < 116 || wall > 125)
                   && (wall < 126 || wall > 132)) {
            if (wall == 76)
                rc = tr_npc_dust_new(sim, (float)(x * 16), (float)(y * 16), 16, 16, num,
                                     0.0f, 0.0f, 75, 0, 80, 255, 100, 0.75f, &ds);
            else if (num >= 0)
                rc = tr_npc_dust_new(sim, (float)(x * 16), (float)(y * 16), 16, 16, num,
                                     0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            else
                rc = TR_TICK_OK;
        } else {
            rc = TR_TICK_OK;
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    s_wg.main_rand = sim->main_rand;
    s_wg.gen_rand = sim->gen_rand;
    return TR_TICK_OK;
}

int tr_tick_kill_wall(tr_tick_sim_t *sim, int32_t x, int32_t y, int fail)
{
    int rc;
    int attached_here = 0;
    tr_world_t *w;
    size_t id;
    int32_t wall;
    int32_t drop;
    int32_t t;

    /* WorldGen.KillWall WorldGen.cs 43656-43696.
     * PlaySound skipped under Main.dedServ. make_wall_dust is the full
     * KillWall_MakeWallDust. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
        sync_rng_in(sim);
    } else {
        sim->gen_rand = s_wg.gen_rand;
        sim->main_rand = s_wg.main_rand;
    }
    w = wu_w(sim);
    if (!wu_in_array(w, x, y) || wu_wall(w, x, y) <= 0) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    id = wu_id(w, x, y);
    wall = (int32_t)wu_wall(w, x, y);
    /* WorldGen.KillWall_CheckFailure WorldGen.cs 43706-43715. */
    if (tr_wall_sets_main_wall_dungeon(wall) && !sim->world.npc_downed_boss3)
        fail = 1;
    if (wall == 87 && !sim->world.npc_downed_golem_boss)
        fail = 1;
    /* WorldGen.cs 43675-43681: 10 calls, 3 on fail. */
    rc = make_wall_dust(sim, x, y, wall, fail ? 3 : 10);
    if (rc != TR_TICK_OK) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return rc;
    }
    if (fail) {
        mark_radius(sim, x, y, 2);
        rc = tr_worldgen_square_wall_frame(&s_wg, x, y, 1);
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return map_rc(sim, rc, 43686, "KillWall fail SquareWallFrame", x, y);
    }
    /* KillWall_GetItemDrops is total (0 = no drop, KillWall_DropItems num > 0
     * WorldGen.cs 43726-43729); drop_wall_item culls 0. */
    drop = wall_drop_item(wall);
    rc = drop_wall_item(sim, x, y, drop);
    if (rc != TR_TICK_OK) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return rc;
    }
    s_wg.main_rand = sim->main_rand;
    wu_set_wall(w, x, y, 0);
    w->state[id].bits &= ~TR_KILL_WALL_COLOR_MASK;
    w->visibility[id] = (uint8_t)(w->visibility[id]
        & (uint8_t)~(TR_VIS_WALL_FULLBRIGHT | TR_VIS_WALL_INVISIBLE));
    mark_radius(sim, x, y, 2);
    s_wg.gen_rand = sim->gen_rand;
    s_wg.main_rand = sim->main_rand;
    rc = tr_worldgen_square_wall_frame(&s_wg, x, y, true);
    sync_rng_out(sim);
    if (rc != TR_WG_OK) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return map_rc(sim, rc, 43693, "KillWall SquareWallFrame", x, y);
    }
    t = (int32_t)wu_type(w, x, y);
    if (tr_tile_sets_frames_on_kill_wall(t) && wu_active(w, x, y)) {
        rc = tr_worldgen_tile_frame(&s_wg, x, y, 1);
        sync_rng_out(sim);
        if (rc != TR_WG_OK) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return map_rc(sim, rc, 60252, "TileFrame", x, y);
        }
    }
    if (attached_here)
        tr_tick_wg_detach(sim);
    return TR_TICK_OK;
}

int tr_tick_replace_wall(tr_tick_sim_t *sim, int32_t x, int32_t y,
                         uint16_t target_wall, int *replaced)
{
    int rc;
    int attached_here = 0;
    tr_world_t *w;
    size_t id;
    int32_t wall;
    int32_t drop;

    /* WorldGen.ReplaceWall WorldGen.cs 45336-45359. */
    if (replaced)
        *replaced = 0;
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (target_wall == 0)
        return TR_TICK_OK;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
        sync_rng_in(sim);
    } else {
        sim->gen_rand = s_wg.gen_rand;
        sim->main_rand = s_wg.main_rand;
    }
    w = wu_w(sim);
    if (!wu_in_array(w, x, y) || wu_wall(w, x, y) == 0) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    id = wu_id(w, x, y);
    wall = (int32_t)wu_wall(w, x, y);
    if (tr_wall_sets_main_wall_dungeon(wall) && !sim->world.npc_downed_boss3) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    if (wall == 87 && !sim->world.npc_downed_golem_boss) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    /* WorldGen.cs 45348-45351: 10 calls. */
    rc = make_wall_dust(sim, x, y, wall, 10);
    if (rc != TR_TICK_OK) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return rc;
    }
    /* KillWall_GetItemDrops is total (0 = no drop, KillWall_DropItems num > 0
     * WorldGen.cs 43726-43729); drop_wall_item culls 0. */
    drop = wall_drop_item(wall);
    rc = drop_wall_item(sim, x, y, drop);
    if (rc != TR_TICK_OK) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return rc;
    }
    wu_set_wall(w, x, y, (uint16_t)target_wall);
    w->state[id].bits &= ~TR_KILL_WALL_COLOR_MASK;
    w->visibility[id] = (uint8_t)(w->visibility[id]
        & (uint8_t)~(TR_VIS_WALL_FULLBRIGHT | TR_VIS_WALL_INVISIBLE));
    mark_radius(sim, x, y, 2);
    s_wg.gen_rand = sim->gen_rand;
    s_wg.main_rand = sim->main_rand;
    rc = tr_worldgen_square_wall_frame(&s_wg, x, y, true);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    if (rc != TR_WG_OK)
        return map_rc(sim, rc, 45357, "ReplaceWall SquareWallFrame", x, y);
    if (replaced)
        *replaced = 1;
    return TR_TICK_OK;
}

int tr_worldgen_kill_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int rc;

    if (!sim)
        return TR_WG_ERR_INVAL;
    if (sim->gen || !s_tick)
        return tr_worldgen_kill_tile_basic(sim, x, y);
    rc = tr_tick_kill_tile(s_tick, x, y);
    if (rc == TR_TICK_OK)
        return TR_WG_OK;
    if (rc == TR_TICK_ERR_UNIMPLEMENTED)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_ERR_INVAL;
}

static int slope_or_pound(tr_tick_sim_t *sim, int32_t i, int32_t j, int pound,
                          int32_t slope)
{
    int push;
    int rc;
    int can;
    int attached_here = 0;
    tr_world_t *w;
    size_t id;
    int32_t k;
    int32_t rx;
    int32_t ry;

    /* WorldGen.SlopeTile WorldGen.cs 59808-59833 (slope).
     * WorldGen.PoundTile WorldGen.cs 59843-59869 (pound: toggle halfBrick).
     * SoundEngine is presentation. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    can = tr_worldgen_can_pound_tile(&s_wg, i, j);
    if (can < 0) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return map_rc(sim, can, 59808, "SlopeTile", i, j);
    }
    if (!can) {
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    w = wu_w(sim);
    if (!wu_in_array(w, i, j)) {
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "SlopeTile out of world WorldGen.cs:59808");
    }
    id = wu_id(w, i, j);
    if (pound) {
        w->state[id].bits ^= TR_STATE_HALF_BLOCK;
    } else {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
        w->state[id].bits |= ((uint32_t)slope << TR_STATE_SLOPE_SHIFT) & TR_STATE_SLOPE_MASK;
    }
    tr_tick_dirty_xy(i, j);
    mark_radius(sim, i, j, 2);
    if (!sim->world.world_gen_gen) {
        /* KillTile(i, j, fail: true, effectOnly: true) WorldGen.cs:59817:
         * the on-screen dust and its Main.rand draws. */
        sync_rng_out(sim);
        rc = tr_tick_kill_tile_effect_only(sim, i, j);
        if (rc != TR_TICK_OK) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
        sync_rng_in(sim);
    }
    rc = tr_worldgen_square_tile_frame(&s_wg, i, j, 1);
    sync_rng_out(sim);
    if (rc != TR_WG_OK) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return map_rc(sim, rc, 59820, "SlopeTile SquareTileFrame", i, j);
    }
    /* The player push only runs when the tile ends flat (slope 0) or, for
     * PoundTile, not half. */
    push = pound ? !(w->state[id].bits & TR_STATE_HALF_BLOCK)
                 : ((w->state[id].bits & TR_STATE_SLOPE_MASK) == 0);
    rx = i * 16;
    ry = j * 16;
    for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
        tr_tick_player_t *pl = &sim->players[k];
        int32_t px;
        int32_t py;

        if (!push || !pl->active || pl->dead)
            continue;
        px = tr_f32_to_i32(pl->position.x);
        py = tr_f32_to_i32(pl->position.y);
        if (px >= rx + 16 || rx >= px + pl->width
            || py >= ry + 16 || ry >= py + pl->height)
            continue;
        pl->gfx_off_y += pl->position.y + (float)pl->height - (float)ry;
        pl->position.y = (float)ry - (float)pl->height;
    }
    if (attached_here)
        tr_tick_wg_detach(sim);
    return TR_TICK_OK;
}

int tr_tick_slope_tile(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    return slope_or_pound(sim, i, j, 0, 0);
}

int tr_tick_slope_tile_to(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t slope)
{
    return slope_or_pound(sim, i, j, 0, slope);
}

/* WorldGen.PoundTile WorldGen.cs 59843-59869 */
int tr_tick_pound_tile(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    return slope_or_pound(sim, i, j, 1, 0);
}

int tr_tick_minecart_pound_track(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    int rc;
    int attached_here = 0;
    tr_world_t *w;
    size_t id;
    int16_t fx;
    int16_t fy;

    /* Minecart.FrameTrack(i, j, pound: true) Minecart.cs 840-1019. The
     * worldgen port runs muted (type is 314 here, so mute only drops the
     * trailing KillTile); flag4 is "frameX or frameY changed", and the
     * KillTile(fail: true) at Minecart.cs 1015-1016 runs on the tick side. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    w = wu_w(sim);
    if (!wu_in_array(w, i, j))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "FrameTrack out of world Minecart.cs:840");
    id = wu_id(w, i, j);
    fx = w->state[id].frame_x;
    fy = w->state[id].frame_y;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    rc = tr_worldgen_minecart_frame_track(&s_wg, i, j, 1, 1);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    if (rc < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Minecart.cs:840 FrameTrack rc=%d at %d,%d",
                                rc, i, j);
    if (w->state[id].frame_x != fx || w->state[id].frame_y != fy) {
        tr_tick_dirty_xy(i, j);
        if (rc == 1)
            return tr_tick_kill_tile_fail(sim, i, j);
    }
    return TR_TICK_OK;
}

/* Minecart.FlipSwitchTrack Minecart.cs 1136-1156: FrontTrack is frameX and
 * BackTrack frameY (Tile.cs). Type 0 swaps them when BackTrack is set; type
 * 2 runs FrameTrack(pound: true, mute: true), which never KillTiles.
 * SendTileSquare is a netMode 0 no-op. */
int tr_tick_minecart_flip_switch_track(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    size_t id;
    int16_t front, back;
    int tt, rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    w = wu_w(sim);
    if (!wu_in_array(w, i, j))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "FlipSwitchTrack out of world Minecart.cs:1138");
    id = wu_id(w, i, j);
    front = w->state[id].frame_x;
    if (front == -1)
        return TR_TICK_OK;
    tt = tr_worldgen_minecart_track_type(front);
    if (tt < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "FlipSwitchTrack frame %d Minecart.cs:1143", (int)front);
    if (tt == 0) {
        back = w->state[id].frame_y;
        if (back != -1) {
            w->state[id].frame_x = back;
            w->state[id].frame_y = front;
            tr_tick_dirty_xy(i, j);
        }
        return TR_TICK_OK;
    }
    if (tt != 2)
        return TR_TICK_OK;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    rc = tr_worldgen_minecart_frame_track(&s_wg, i, j, 1, 1);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    if (rc < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Minecart.cs:1151 FrameTrack rc=%d at %d,%d", rc, i, j);
    tr_tick_dirty_xy(i, j);
    return TR_TICK_OK;
}

int tr_tick_place_jungle_plant(tr_tick_sim_t *sim, int32_t x2, int32_t y2,
                               uint16_t type, int32_t style_x, int32_t style_y)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, x2, y2, 4);
    rc = tr_worldgen_place_jungle_plant(&s_wg, x2, y2, type, style_x, style_y);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 33078, "PlaceJunglePlant", x2, y2);
}

int tr_tick_plant_dye(tr_tick_sim_t *sim, int32_t i, int32_t j, int exotic)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, i, j, 2);
    mark_radius(sim, i, j - 1, 2);
    mark_radius(sim, i, j + 1, 2);
    rc = tr_worldgen_plant_dye(&s_wg, i, j, exotic ? true : false);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 52799, "plantDye", i, j);
}

int tr_tick_place_tile_result(tr_tick_sim_t *sim, int32_t i, int32_t j,
                              int32_t type, int mute, int forced, int32_t plr,
                              int32_t style, int *placed)
{
    int rc;
    int attached_here = 0;

    if (placed)
        *placed = 0;
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, i, j, 4);
    s_wg.place_player_direction = (plr >= 0 && plr < sim->player_count && plr < TR_TICK_SIM_PLAYER_CAP)
                                      ? sim->players[plr].direction : 0;
    rc = tr_worldgen_place_tile(&s_wg, i, j, type, mute ? true : false,
                                forced ? true : false, plr, style);
    s_wg.place_player_direction = 0;
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    if (rc < 0)
        return map_rc(sim, rc, 42916, "PlaceTile", i, j);
    if (placed)
        *placed = rc ? 1 : 0;
    if (rc > 0 && !mute && !sim->world.world_gen_generating_world
        && (type == 22 || type == 140)) {
        /* WorldGen.cs 43652-43655: demonite / demonite brick placement
         * puffs three dust 14 (sounds are presentation). */
        int k;
        for (k = 0; k < 3; k++) {
            int32_t ds = -1;
            int drc = tr_npc_dust_new(sim, (float)(i * 16), (float)(j * 16), 16, 16, 14, 0.0f,
                                      0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (drc != TR_TICK_OK)
                return drc;
        }
    }
    return TR_TICK_OK;
}

int tr_tick_place_tile(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t type,
                       int mute, int forced, int32_t plr, int32_t style)
{
    return tr_tick_place_tile_result(sim, i, j, type, mute, forced, plr, style,
                                     NULL);
}

int tr_tick_place_wall(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t type,
                       int mute)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, i, j, 2);
    rc = tr_worldgen_place_wall(&s_wg, i, j, type, mute ? true : false);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    if (rc < 0)
        return map_rc(sim, rc, 55437, "PlaceWall", i, j);
    return TR_TICK_OK;
}

static int oasis_plant_water_check(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;
    int32_t num = 45;
    int32_t num2 = 20;
    int32_t num3 = 20;
    int32_t num4 = 0;
    int32_t i;
    int32_t max_x = sim->identity.max_tiles_x;

    for (i = x - num; i <= x + num; i++) {
        int32_t j;
        if (x <= TR_WU_BEACH_DISTANCE || x >= max_x - TR_WU_BEACH_DISTANCE)
            continue;
        for (j = y - num2; j <= y + num2; j++) {
            int solid;
            if (!tr_worldgen_in_world_sim(sim, i, j, 0) || !wu_in_array(w, i, j))
                continue;
            solid = tr_worldgen_solid_tile(sim, i, j, 0);
            if (solid < 0)
                return solid;
            if (!solid)
                num4 += (int32_t)w->liquid[tr_tile_id(w, i, j)].amount;
        }
    }
    return (num4 / 255 >= num3) ? 1 : 0;
}

/* WorldGen.SeaOatWaterCheck WorldGen.cs 41973-42011 */
static int sea_oat_water_check(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;
    int32_t num = 45;
    int32_t num2 = 20;
    int32_t num3 = 20;
    int32_t num5;
    int32_t num6 = 0;
    int flag = 0;
    int32_t i;
    int32_t max_x = sim->identity.max_tiles_x;

    num5 = num + 1;
    if (x <= TR_WU_BEACH_DISTANCE || x >= max_x - TR_WU_BEACH_DISTANCE) {
        flag = 1;
        num = 65;
        num2 += 5;
    }
    for (i = x - num; i <= x + num; i++) {
        int32_t j;
        for (j = y - num2; j <= y + num2; j++) {
            int solid;
            if (!tr_worldgen_in_world_sim(sim, i, j, 0) || !wu_in_array(w, i, j))
                continue;
            solid = tr_worldgen_solid_tile(sim, i, j, 0);
            if (solid < 0)
                return solid;
            if (!solid && w->liquid[tr_tile_id(w, i, j)].amount > 0) {
                int32_t num7 = i - x;
                num6 += (int32_t)w->liquid[tr_tile_id(w, i, j)].amount;
                if (num7 < 0)
                    num7 = -num7;
                if (num7 < num5)
                    num5 = num7;
            }
        }
    }
    if (num6 / 255 >= num3)
        return flag ? 0 : 1;
    return flag ? 1 : 0;
}

static void write_oasis_cell(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                             int16_t fx, int16_t fy)
{
    size_t id = tr_tile_id(w, x, y);
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->state[id].frame_x = fx;
    w->state[id].frame_y = fy;
    w->tile_type[id] = type;
}

/* WorldGen.PlaceOasisPlant WorldGen.cs 32891-32945 */
int tr_tick_place_oasis_plant(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int rc;
    int attached_here = 0;
    int32_t num;
    int32_t num2 = 0;
    int32_t i;
    int flag = 1;
    int water;
    int16_t num3;
    int16_t num4;
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    w = s_wg.world;
    max_x = s_wg.identity.max_tiles_x;
    max_y = s_wg.identity.max_tiles_y;
    num = tr_rng_next_max(&s_wg.gen_rand, 9, 32883u);
    if (x < TR_WU_BEACH_DISTANCE || x > max_x - TR_WU_BEACH_DISTANCE
        || y < 5 || y > max_y - 5) {
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    for (i = x - 1; i < x + 2; i++) {
        int32_t j;
        int solid;
        for (j = y - 1; j < y + 1; j++) {
            size_t id;
            if (!wu_in_array(w, i, j)) {
                sync_rng_out(sim);
                if (attached_here)
                    tr_tick_wg_detach(sim);
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "PlaceOasisPlant OOB %d,%d", i, j);
            }
            id = tr_tile_id(w, i, j);
            if ((w->state[id].bits & TR_STATE_ACTIVE)
                && w->tile_type[id] != 529)
                flag = 0;
            if (w->liquid[id].amount > 0)
                flag = 0;
        }
        solid = tr_worldgen_solid_tile(&s_wg, i, y + 1, 0);
        if (solid < 0) {
            sync_rng_out(sim);
            if (attached_here)
                tr_tick_wg_detach(sim);
            return map_rc(sim, solid, 32883, "PlaceOasisPlant", x, y);
        }
        if (!solid
            || !tr_tile_sets_conversion_sand(
                    (int32_t)w->tile_type[tr_tile_id(w, i, y + 1)]))
            flag = 0;
    }
    water = oasis_plant_water_check(&s_wg, x, y);
    if (water < 0) {
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return map_rc(sim, water, 32856, "OasisPlantWaterCheck", x, y);
    }
    if (flag && water) {
        num3 = (int16_t)(54 * num);
        num4 = (int16_t)(36 * num2);
        write_oasis_cell(w, x - 1, y - 1, 530, num3, num4);
        write_oasis_cell(w, x, y - 1, 530, (int16_t)(num3 + 18), num4);
        write_oasis_cell(w, x + 1, y - 1, 530, (int16_t)(num3 + 36), num4);
        write_oasis_cell(w, x - 1, y, 530, num3, (int16_t)(num4 + 18));
        write_oasis_cell(w, x, y, 530, (int16_t)(num3 + 18),
                         (int16_t)(num4 + 18));
        write_oasis_cell(w, x + 1, y, 530, (int16_t)(num3 + 36),
                         (int16_t)(num4 + 18));
        mark_radius(sim, x, y, 2);
    }
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return TR_TICK_OK;
}

/* WorldGen.PlantSeaOat WorldGen.cs 42013-42032 */
int tr_tick_plant_sea_oat(tr_tick_sim_t *sim, int32_t x, int32_t y, int *planted)
{
    int rc;
    int attached_here = 0;
    int allow;
    int water;
    tr_world_t *w;
    size_t id;
    size_t below;

    if (planted)
        *planted = 0;
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    w = s_wg.world;
    if (!wu_in_array(w, x, y) || !wu_in_array(w, x, y + 1)) {
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    id = tr_tile_id(w, x, y);
    below = tr_tile_id(w, x, y + 1);
    if (w->wall_type[id] > 0 || (w->state[id].bits & TR_STATE_ACTIVE)
        || w->liquid[id].amount > 0) {
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    allow = tr_worldgen_solid_tile_allow_bottom_slope(&s_wg, x, y + 1);
    if (allow < 0) {
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return map_rc(sim, allow, 42005, "PlantSeaOat", x, y);
    }
    if (!allow || !tr_tile_sets_conversion_sand((int32_t)w->tile_type[below])) {
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    water = sea_oat_water_check(&s_wg, x, y);
    if (water < 0) {
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return map_rc(sim, water, 41965, "SeaOatWaterCheck", x, y);
    }
    if (!water) {
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return TR_TICK_OK;
    }
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->tile_type[id] = 529;
    w->state[id].frame_x = (int16_t)(tr_rng_next_max(&s_wg.gen_rand, 5, 42017u)
                                     * 18);
    w->state[id].frame_y = 0;
    mark_radius(sim, x, y, 2);
    if (planted)
        *planted = 1;
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return TR_TICK_OK;
}

/* WorldGen.SpawnPlanteraThorns. WorldGen.cs 56190-56237. Main.rand draws;
 * PlaceTile defaults (mute false, forced false, plr -1, style 0). The
 * netMode == 2 SendTileSquare is presentation only. */
int tr_tick_spawn_plantera_thorns(tr_tick_sim_t *sim, float pos_x, float pos_y)
{
    int32_t num, i;
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    num = (int32_t)tr_rng_next_max(&sim->main_rand, 3, 56193u) + 3;
    for (i = 0; i < num; i++) {
        int32_t num2 = (int32_t)tr_rng_next_max(&sim->main_rand, 16, 56196u)
            + 15;
        int32_t num3 = (int32_t)(pos_x / 16.0f);
        int32_t num4 = (int32_t)(pos_y / 16.0f);
        int32_t num5 = 0;
        int32_t num6 = 0;

        if (tr_rng_next_max(&sim->main_rand, 2, 56199u) != 0)
            num6 = tr_rng_next_max(&sim->main_rand, 2, 56199u) == 0 ? 1 : -1;
        else
            num5 = tr_rng_next_max(&sim->main_rand, 2, 56199u) == 0 ? 1 : -1;
        while (num2 > 0) {
            size_t id;

            num2--;
            id = tr_tile_id(&sim->ck->world, num3, num4);
            if (num3 >= 0 && num4 >= 0 && num3 < sim->world.max_tiles_x
                && num4 < sim->world.max_tiles_y
                && !(sim->ck->world.state[id].bits & TR_STATE_ACTIVE)) {
                rc = tr_tick_place_tile(sim, num3, num4, 655, 0, 0, -1, 0);
                if (rc != TR_TICK_OK) {
                    if (attached_here)
                        tr_tick_wg_detach(sim);
                    return rc;
                }
                id = tr_tile_id(&sim->ck->world, num3, num4);
                /* Main.tile active check + netMode == 2 SendTileSquare. */
                (void)id;
            }
            num3 += num5;
            num4 += num6;
            if (!tr_worldgen_in_world(num3, num4, 0, sim->world.max_tiles_x,
                                      sim->world.max_tiles_y)) {
                if (attached_here)
                    tr_tick_wg_detach(sim);
                return TR_TICK_OK;
            }
            if (tr_rng_next_max(&sim->main_rand, 5, 56223u) == 0) {
                if (num6 == 0) {
                    num5 = 0;
                    num6 = tr_rng_next_max(&sim->main_rand, 2, 56199u) == 0
                        ? 1 : -1;
                } else {
                    num6 = 0;
                    num5 = tr_rng_next_max(&sim->main_rand, 2, 56199u) == 0
                        ? 1 : -1;
                }
            }
        }
    }
    if (attached_here)
        tr_tick_wg_detach(sim);
    return TR_TICK_OK;
}

/* WorldGen.CheckSeaOat WorldGen.cs 42034-42045 */
int tr_tick_check_sea_oat(tr_tick_sim_t *sim, int32_t x, int32_t y, int *ok)
{
    int rc;
    int attached_here = 0;
    int water;

    if (ok)
        *ok = 0;
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
        sync_rng_in(sim);
    } else {
        sim->gen_rand = s_wg.gen_rand;
        sim->main_rand = s_wg.main_rand;
    }
    water = sea_oat_water_check(&s_wg, x, y);
    if (water < 0) {
        s_wg.gen_rand = sim->gen_rand;
        s_wg.main_rand = sim->main_rand;
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return map_rc(sim, water, 41965, "SeaOatWaterCheck", x, y);
    }
    if (!water) {
        /* WorldGen.cs 42028. CheckSeaOat KillTile is full drops. */
        rc = tr_tick_kill_tile(sim, x, y);
        s_wg.gen_rand = sim->gen_rand;
        s_wg.main_rand = sim->main_rand;
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return rc;
    }
    if (ok)
        *ok = 1;
    s_wg.gen_rand = sim->gen_rand;
    s_wg.main_rand = sim->main_rand;
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return TR_TICK_OK;
}

int tr_tick_grow_sea_oat(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    int16_t fx;

    /* WorldGen.GrowSeaOat WorldGen.cs 42039. netMode 2 SendTileSquare skipped. */
    if (!sim || !sim->ck)
        return TR_TICK_ERR_ARG;
    w = wu_w(sim);
    if (!wu_in_array(w, x, y))
        return TR_TICK_OK;
    fx = (int16_t)wu_frame_x(w, x, y);
    if (fx < 180) {
        wu_set_frame_x(w, x, y, (int16_t)(fx + 90));
        mark_radius(sim, x, y, 1);
    }
    return TR_TICK_OK;
}

int tr_tick_place_tight(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, x, y, 4);
    rc = tr_worldgen_place_tight(&s_wg, x, y);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 31513, "PlaceTight", x, y);
}

int tr_tick_place_bamboo(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, x, y, 4);
    rc = tr_worldgen_place_bamboo(&s_wg, x, y);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    if (rc == 0 || rc == 1)
        return TR_TICK_OK;
    return map_rc(sim, rc, 42081, "PlaceBamboo", x, y);
}

int tr_tick_grow_tree(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int rc;
    int attached_here = 0;
    int grown = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, x, y, 24);
    rc = tr_worldgen_grow_tree(&s_wg, x, y, &grown);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    sim->tree_grown = grown;
    return map_rc(sim, rc, 18059, "GrowTree", x, y);
}

int tr_tick_grow_palm_tree(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int rc;
    int attached_here = 0;
    int grown = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, x, y, 24);
    rc = tr_worldgen_grow_palm_tree(&s_wg, x, y, &grown);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    sim->tree_grown = grown;
    return map_rc(sim, rc, 15639, "GrowPalmTree", x, y);
}

int tr_tick_try_growing_tree_by_type(tr_tick_sim_t *sim, int32_t tree_tile_type,
                                     int32_t x, int32_t y)
{
    int rc;
    int attached_here = 0;
    int grown = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, x, y, 24);
    rc = tr_worldgen_try_growing_tree_by_type(&s_wg, tree_tile_type, x, y,
                                              &grown);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    sim->tree_grown = grown;
    return map_rc(sim, rc, 18547, "TryGrowingTreeByType", x, y);
}

int tr_tick_place_cat_tail(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int rc;
    int attached_here = 0;
    int32_t px;
    int32_t py;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, x, y, 4);
    rc = tr_worldgen_place_cat_tail(&s_wg, x, y, &px, &py);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    if (rc < 0)
        return map_rc(sim, rc, 42273, "PlaceCatTail", x, y);
    return TR_TICK_OK;
}

static int call_wg_xy(tr_tick_sim_t *sim, int32_t x, int32_t y, int line,
                      const char *what,
                      int (*fn)(tr_worldgen_sim_t *, int32_t, int32_t))
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    mark_radius(sim, x, y, 4);
    rc = fn(&s_wg, x, y);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    if (rc < 0)
        return map_rc(sim, rc, line, what, x, y);
    return TR_TICK_OK;
}

int tr_tick_check_cat_tail(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return call_wg_xy(sim, x, y, 42390, "CheckCatTail",
                      tr_worldgen_check_cat_tail);
}

int tr_tick_grow_cat_tail(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return call_wg_xy(sim, x, y, 42480, "GrowCatTail",
                      tr_worldgen_grow_cat_tail);
}

int tr_tick_grow_check_seaweed(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return call_wg_xy(sim, x, y, 42800, "GrowCheckSeaweed",
                      tr_worldgen_grow_check_seaweed);
}

int tr_tick_check_lily_pad(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return call_wg_xy(sim, x, y, 42100, "CheckLilyPad",
                      tr_worldgen_check_lily_pad);
}

int tr_tick_check_alch(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return call_wg_xy(sim, x, y, 31213, "CheckAlch",
                      tr_worldgen_check_alch);
}

int tr_tick_worldgen_convert_flags(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                   int32_t conversion_type, int32_t size,
                                   int tiles, int walls)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    /* Convert size N is a (2N+1) square plus SquareTileFrame 3x3 and
     * TileFrame merge. Radius size+4 covers the writes. */
    mark_radius(sim, i, j, size + 4);
    rc = tr_worldgen_convert(&s_wg, i, j, conversion_type, size, tiles, walls);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 39908, "Convert", i, j);
}

int tr_tick_worldgen_convert(tr_tick_sim_t *sim, int32_t i, int32_t j,
                             int32_t conversion_type, int32_t size)
{
    return tr_tick_worldgen_convert_flags(sim, i, j, conversion_type, size, 1, 1);
}

int tr_tick_worldgen_convert_parts(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                   int32_t conversion_type, int32_t size,
                                   int tiles, int walls)
{
    return tr_tick_worldgen_convert_flags(sim, i, j, conversion_type, size,
                                          tiles, walls);
}

int tr_tick_te_item_type_at(int32_t x, int32_t y, uint8_t te_type, int32_t *item_type)
{
    /* TEItemFrame.Find / TEWeaponsRack.Find (ByPosition + type) then
     * ((TE)TileEntity.ByID[id]).item.type for the mouse-over icons
     * (Player.cs 28533-28585). Returns 1 found, 0 not found. */
    tr_ck_value_t *bypos;
    int32_t k;

    if (!s_tick)
        return 0;
    bypos = ck_section3("TileEntity.ByPosition", "Terraria.DataStructures.TileEntity.ByPosition");
    if (!bypos || bypos->kind != TR_CK_KIND_DICT)
        return 0;
    for (k = 0; k < bypos->n; k++) {
        tr_ck_value_t *key = &bypos->u.dict.keys[k];
        tr_ck_value_t *te = &bypos->u.dict.vals[k];
        tr_ck_value_t *tv;
        tr_ck_value_t *it;
        int32_t t = -1;

        if (key->kind != TR_CK_KIND_POINT16 || key->u.point16.x != x || key->u.point16.y != y)
            continue;
        tv = ck_obj_get(te, "type");
        if (tv && tv->kind == TR_CK_KIND_U8)
            t = tv->u8v;
        else if (tv && tv->kind == TR_CK_KIND_I32)
            t = tv->u.i32;
        if (t != (int32_t)te_type)
            return 0;
        it = ck_obj_get(ck_obj_get(te, "item"), "type");
        if (!it || it->kind != TR_CK_KIND_I32)
            {
            tr_tick_sim_fail(s_tick, TR_TICK_ERR_STATE, "TE item.type missing");
            return -1;
        }
        *item_type = it->u.i32;
        return 1;
    }
    return 0;
}

int tr_worldgen_te_kill(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int kind)
{
    /* TEDisplayDoll / TEHatRack / TEWeaponsRack / TEItemFrame /
     * TETeleportationPylon .Kill (e.g. TEDisplayDoll.cs 80-88): the TE at
     * ByPosition[(x, y)] of this TE type leaves ByID and ByPosition; a pylon
     * then runs PylonSystem.RequestImmediateUpdate (TETeleportationPylon.cs 61-71).
     * kind: 0 doll, 1 hat rack, 2 weapons rack, 3 item frame,
     * 4 pylon, 5 training dummy (TETrainingDummy.Kill TETrainingDummy.cs 119-127). The Find (ByPosition lookup, type check) is inline.
     * TEDisplayDoll.Kill GameContent/Tile_Entities/TEDisplayDoll.cs 80-88
     * TEDisplayDoll.Find GameContent/Tile_Entities/TEDisplayDoll.cs 90-96
     * TEHatRack.Kill GameContent/Tile_Entities/TEHatRack.cs 79-87
     * TEHatRack.Find GameContent/Tile_Entities/TEHatRack.cs 89-95
     * TEWeaponsRack.Kill GameContent/Tile_Entities/TEWeaponsRack.cs 74-82
     * TEWeaponsRack.Find GameContent/Tile_Entities/TEWeaponsRack.cs 84-90
     * TEItemFrame.Kill GameContent/Tile_Entities/TEItemFrame.cs 65-73
     * TETeleportationPylon.Kill GameContent/Tile_Entities/TETeleportationPylon.cs 61-71 */
    tr_ck_value_t *bypos, *byid;
    int32_t want;
    int32_t k;

    (void)sim;
    if (!s_tick)
        return TR_WG_OK;
    /* kind | 0x100: only report whether the TE holds an item (1) or not. */
    int probe = (kind & 0x100) != 0;
    kind &= 0xff;
    switch (kind) {
    case 0: want = s_tick->world.tile_entities_te_display_doll_my_entity_id; break;
    case 1: want = s_tick->world.tile_entities_te_hat_rack_my_entity_id; break;
    case 2: want = s_tick->world.tile_entities_te_weapons_rack_my_entity_id; break;
    case 3: want = s_tick->world.tile_entities_te_item_frame_my_entity_id; break;
    case 5: want = s_tick->world.tile_entities_te_training_dummy_my_entity_id; break;
    default: want = s_tick->world.tile_entities_te_teleportation_pylon_my_entity_id; break;
    }
    bypos = ck_section3("TileEntity.ByPosition", "Terraria.DataStructures.TileEntity.ByPosition");
    byid = ck_section3("TileEntity.ByID", "Terraria.DataStructures.TileEntity.ByID");
    if (!bypos || bypos->kind != TR_CK_KIND_DICT)
        return TR_WG_OK;
    for (k = 0; k < bypos->n; k++) {
        tr_ck_value_t *key = &bypos->u.dict.keys[k];
        tr_ck_value_t *te = &bypos->u.dict.vals[k];
        tr_ck_value_t *tv;
        tr_ck_value_t *iv;
        int32_t t = -1, id, q;

        if (key->kind != TR_CK_KIND_POINT16 || key->u.point16.x != x || key->u.point16.y != y)
            continue;
        tv = ck_obj_get(te, "type");
        iv = ck_obj_get(te, "ID");
        if (tv && tv->kind == TR_CK_KIND_U8)
            t = tv->u8v;
        else if (tv && tv->kind == TR_CK_KIND_I32)
            t = tv->u.i32;
        if (t != want)
            return TR_WG_OK;
        if (probe) {
            /* TEDisplayDoll.ContainsItems GameContent/Tile_Entities/TEDisplayDoll.cs 543-551
             * TEHatRack.ContainsItems GameContent/Tile_Entities/TEHatRack.cs 463-471
             * Doll / hat rack: ContainsItems,
             * any non-air _items or _dyes; others: item.stack > 0. */
            if (kind <= 1) {
                static const char *k_arr[2] = { "_items", "_dyes" };
                int a2;
                for (a2 = 0; a2 < 2; a2++) {
                    tr_ck_value_t *arr = ck_obj_get(te, k_arr[a2]);
                    int32_t q2;
                    if (!arr || arr->kind != TR_CK_KIND_ARRAY)
                        continue;
                    for (q2 = 0; q2 < arr->n; q2++) {
                        tr_ck_value_t *it = &arr->u.seq.items[q2];
                        tr_ck_value_t *ty = ck_obj_get(it->kind == TR_CK_KIND_NULLABLE ? it->u.inner : it, "type");
                        tr_ck_value_t *sk = ck_obj_get(it->kind == TR_CK_KIND_NULLABLE ? it->u.inner : it, "stack");
                        if (ty && ty->kind == TR_CK_KIND_I32 && ty->u.i32 > 0
                            && sk && sk->kind == TR_CK_KIND_I32 && sk->u.i32 > 0)
                            return 1;
                    }
                }
                return 0;
            }
            {
                tr_ck_value_t *st = ck_obj_get(ck_obj_get(te, "item"), "stack");
                return (st && st->kind == TR_CK_KIND_I32 && st->u.i32 > 0) ? 1 : 0;
            }
        }
        id = (iv && iv->kind == TR_CK_KIND_I32) ? iv->u.i32 : -1;
        tr_tick_collections_touch(s_tick->ck, "TileEntity.ByID");
        tr_tick_collections_touch(s_tick->ck, "TileEntity.ByPosition");
        ck_dict_remove(bypos, k);
        if (byid && byid->kind == TR_CK_KIND_DICT)
            for (q = 0; q < byid->n; q++)
                if (byid->u.dict.keys[q].kind == TR_CK_KIND_I32 && byid->u.dict.keys[q].u.i32 == id) {
                    ck_dict_remove(byid, q);
                    break;
                }
        if (kind == 4) {
            int rc = tr_pylon_system_request_immediate_update(s_tick);
            if (rc != TR_TICK_OK)
                return rc == TR_TICK_ERR_UNIMPLEMENTED ? TR_WG_ERR_UNIMPLEMENTED : TR_WG_ERR_INVAL;
        }
        return TR_WG_OK;
    }
    return TR_WG_OK;
}

int tr_worldgen_te_held_drop(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    /* KillTile 46341-46363 from the worldgen-side KillTile (not fail). */
    int handled = 0;
    int rc;

    (void)sim;
    if (!s_tick)
        return 0;
    s_tick->gen_rand = s_wg.gen_rand;
    s_tick->main_rand = s_wg.main_rand;
    rc = tr_player_te_kill_tile_drop(s_tick, x, y, &handled);
    s_wg.gen_rand = s_tick->gen_rand;
    s_wg.main_rand = s_tick->main_rand;
    if (rc != TR_TICK_OK)
        return rc == TR_TICK_ERR_UNIMPLEMENTED ? TR_WG_ERR_UNIMPLEMENTED : TR_WG_ERR_INVAL;
    return handled;
}

/* WorldGen.ReplaceTile and its helpers (block swap), WorldGen.cs 45197-45233
 * and 45369-45545. */

static int rt_flag(const uint8_t *tab, int32_t t)
{
    return t >= 0 && t < 693 && tab[t] != 0;
}

/* ReplaceTile_IsValidSolid WorldGen.cs 45531-45540. */
static int rt_valid_solid(const tr_tick_sim_t *sim, int32_t t)
{
    if (rt_flag(sim->world.tile_solid, t) && !rt_flag(sim->world.tile_solid_top, t)) {
        if (!rt_flag(sim->world.tile_rope, t))
            return !rt_flag(sim->world.tile_frame_important, t);
        return 1;
    }
    return 0;
}

/* Chest.IsLocked(x, y, t) Chest.cs 324-338. */
static int rt_chest_locked(const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t t = (int32_t)wu_type(w, x, y);
    int32_t fx = wu_in_array(w, x, y) ? w->state[wu_id(w, x, y)].frame_x : 0;

    if (t == 21 && ((fx >= 72 && fx <= 106) || (fx >= 144 && fx <= 178)
                    || (fx >= 828 && fx <= 1006) || (fx >= 1296 && fx <= 1330)
                    || (fx >= 1368 && fx <= 1402) || (fx >= 1440 && fx <= 1474)))
        return 1;
    if (t == 467)
        return fx / 36 == 13;
    return 0;
}

/* WorldGen.WouldTileReplacementWork WorldGen.cs 45502-45529. */
int tr_tick_would_tile_replacement_work(const tr_tick_sim_t *sim, int32_t with, int32_t x,
                                        int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t t = (int32_t)wu_type(w, x, y);
    int a, b, c, d, e, f, g;

    if (with < 0 || with >= 693)
        return 0;
    if (tr_tile_sets_conversion_grass(with) || with == 633)
        return 0;
    if (rt_flag(sim->world.tile_rope, t) && wu_in_world(w, x, y, 2)) {
        int la = wu_active(w, x - 1, y), ra = wu_active(w, x + 1, y);
        int32_t lt = (int32_t)wu_type(w, x - 1, y), rtp = (int32_t)wu_type(w, x + 1, y);
        if (with == 314 && ((la && lt == 314) || (ra && rtp == 314)))
            return 1;
        if (tr_tile_sets_platforms(with)
            && ((la && tr_tile_sets_platforms(lt)) || (ra && tr_tile_sets_platforms(rtp))))
            return 1;
    }
    a = !rt_valid_solid(sim, with) || !rt_valid_solid(sim, t);
    b = !tr_tile_sets_torch(with) || !tr_tile_sets_torch(t);
    c = !tr_tile_sets_campfire(with) || !tr_tile_sets_campfire(t);
    d = !tr_tile_sets_platforms(with) || !tr_tile_sets_platforms(t);
    e = (!rt_valid_solid(sim, with) && !tr_tile_sets_platforms(with))
        || (!rt_valid_solid(sim, t) && !tr_tile_sets_platforms(t));
    f = !tr_tile_sets_basic_chest(with) || !tr_tile_sets_basic_chest(t)
        || rt_chest_locked(w, x, y);
    g = !tr_tile_sets_basic_dresser(with) || !tr_tile_sets_basic_dresser(t);
    return !(d && b && c && a && e && f && g);
}

/* WorldGen.IsTileReplacable WorldGen.cs 45197-45233. */
int tr_tick_is_tile_replacable(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t t2;
    int32_t fx, fy;

    if (y < 1 || !wu_active(w, x, y - 1))
        return 1;
    t2 = (int32_t)wu_type(w, x, y - 1);
    if (t2 == 80 || t2 == 488)
        return 0;
    if (tr_tile_sets_prevents_tile_replace_if_on_top_of_it(t2)
        && (int32_t)wu_type(w, x, y) != t2) {
        fx = w->state[wu_id(w, x, y - 1)].frame_x;
        fy = w->state[wu_id(w, x, y - 1)].frame_y;
        if (tr_tile_sets_is_atree_trunk(t2))
            return (fx == 66 && fy >= 0 && fy <= 44) || (fx == 88 && fy >= 66 && fy <= 110)
                || fy >= 198;
        if (t2 == 323)
            return !(fx == 66 || fx == 220);
        return 0;
    }
    return 1;
}

/* ClearBlockPaintAndCoating Tile.cs 793-798. */
static void rt_clear_paint(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_COLOR_MASK;
    w->visibility[id] &= (uint8_t)~(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT);
}

static int rt_square(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int rc;

    sync_rng_in(sim);
    mark_radius(sim, x, y, 2);
    rc = tr_worldgen_square_tile_frame(&s_wg, x, y, 1);
    sync_rng_out(sim);
    return map_rc(sim, rc, 45467, "ReplaceTile SquareTileFrame", x, y);
}

/* ReplaceTile_DoActualReplacement_Area WorldGen.cs 45453-45470. */
static int rt_area(tr_tick_sim_t *sim, uint16_t target, int32_t style, int32_t x, int32_t y,
                   int32_t sx, int32_t sy)
{
    tr_world_t *w = wu_w(sim);
    int32_t i, j;
    int rc;

    for (i = 0; i < sx; i++) {
        for (j = 0; j < sy; j++) {
            size_t id;
            if (!wu_in_array(w, x + i, y + j))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "ReplaceTile area outside the world WorldGen.cs:45457");
            id = wu_id(w, x + i, y + j);
            w->tile_type[id] = target;
            w->state[id].frame_x = (int16_t)(style * (sx * 18) + i * 18);
            w->state[id].frame_y = (int16_t)(j * 18);
            rt_clear_paint(w, id);
        }
    }
    for (i = 0; i < sx; i++) {
        for (j = 0; j < sy; j++) {
            rc = rt_square(sim, x + i, y + j);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

/* ReplaceTile_DoActualReplacement_Single WorldGen.cs 45414-45440 with
 * ReplaceTile_EliminateNaturalExtras WorldGen.cs 45442-45451. */
static int rt_single(tr_tick_sim_t *sim, uint16_t target, int32_t style, int32_t x, int32_t y)
{
    tr_world_t *w = wu_w(sim);
    size_t id;
    int32_t old;
    int flag;
    int rc;

    if (wu_in_world(w, x, y, 2)) {
        if (wu_active(w, x, y - 1)) {
            int32_t ut = (int32_t)wu_type(w, x, y - 1);
            int32_t ufy = w->state[wu_id(w, x, y - 1)].frame_y;
            if (tr_tile_sets_replace_tile_break_up(ut)
                || (ut == 165 && (ufy == 36 || ufy == 54 || ufy == 90))) {
                rc = tr_tick_kill_tile(sim, x, y - 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (wu_active(w, x, y + 1)) {
            int32_t dt = (int32_t)wu_type(w, x, y + 1);
            int32_t dfy = w->state[wu_id(w, x, y + 1)].frame_y;
            if (tr_tile_sets_replace_tile_break_down(dt)
                || (dt == 165 && (dfy == 0 || dfy == 18 || dfy == 72))) {
                rc = tr_tick_kill_tile(sim, x, y + 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    id = wu_id(w, x, y);
    old = (int32_t)w->tile_type[id];
    w->tile_type[id] = target;
    if (tr_tile_sets_platforms((int32_t)target))
        w->state[id].frame_y = (int16_t)(style * 18);
    if (tr_tile_sets_torch((int32_t)target))
        w->state[id].frame_y = (int16_t)(style * 22);
    rt_clear_paint(w, id);
    sync_rng_in(sim);
    flag = !tr_worldgen_can_pound_tile(&s_wg, x, y);
    if (tr_tile_sets_platforms(old) && tr_tile_sets_platforms((int32_t)target))
        flag = 0;
    if (flag) {
        w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    }
    if (sim->world.tenth_anniversary_world && !sim->world.remix_world
        && (target == 53 || target == 396 || target == 397)) {
        w->state[id].bits &= ~TR_STATE_COLOR_MASK;
        w->state[id].bits |= (uint32_t)7 << 3;
    }
    /* WorldGen.cs 45438-45439: TileFrame, then SquareTileFrame. */
    mark_radius(sim, x, y, 2);
    rc = tr_worldgen_tile_frame(&s_wg, x, y, 0);
    if (rc >= 0)
        rc = tr_worldgen_square_tile_frame(&s_wg, x, y, 1);
    sync_rng_out(sim);
    return map_rc(sim, rc, 45438, "ReplaceTile TileFrame", x, y);
}

/* WorldGen.ReplaceTile WorldGen.cs 45369-45389. *ok is the bool. */
int tr_tick_replace_tile(tr_tick_sim_t *sim, int32_t x, int32_t y, uint16_t target,
                         int32_t style, int *ok)
{
    tr_world_t *w;
    int32_t ox = x, oy = y;
    int32_t t, fx, fy;
    int32_t drop = 0, drop_stack = 1, sec = 0, sec_stack = 1;
    int attached_here = 0;
    int rc;

    *ok = 0;
    if (!sim)
        return TR_TICK_ERR_ARG;
    w = wu_w(sim);
    if (!wu_in_array(w, x, y))
        return TR_TICK_OK;
    if (!tr_tick_would_tile_replacement_work(sim, (int32_t)target, x, y))
        return TR_TICK_OK;
    if (!tr_tick_is_tile_replacable(sim, x, y))
        return TR_TICK_OK;
    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    t = (int32_t)wu_type(w, ox, oy);
    fx = w->state[wu_id(w, ox, oy)].frame_x;
    fy = w->state[wu_id(w, ox, oy)].frame_y;
    /* MoveReplaceTileAnchor WorldGen.cs 45472-45490. */
    if (tr_tile_sets_basic_chest(t)) {
        x -= fx % 36 / 18;
        y -= fy % 36 / 18;
    }
    if (tr_tile_sets_basic_dresser(t) || tr_tile_sets_campfire(t)) {
        x -= fx % 54 / 18;
        y -= fy % 36 / 18;
    }
    /* KillTile_MakeTileDust x KillTile_GetTileDustAmount(fail: false)
     * WorldGen.cs 45379-45382; sounds are client only. */
    sync_rng_in(sim);
    rc = tr_worldgen_kill_tile_dust_rolls(&s_wg, x, y, 0);
    sync_rng_out(sim);
    if (rc < 0) {
        rc = map_rc(sim, rc, 45380, "KillTile_MakeTileDust", x, y);
        goto out;
    }
    /* KillTile_DropItems(includeLargeObjectDrops: true) WorldGen.cs 45385,
     * 46589-46610. */
    if (t == 21 || t == 467) {
        int32_t it = 0;
        sync_rng_in(sim);
        rc = tr_worldgen_chest_item_drop(&s_wg, t, wu_in_array(w, x, y)
                                         ? w->state[wu_id(w, x, y)].frame_x : 0, &it);
        sync_rng_out(sim);
        if (rc < 0) {
            rc = map_rc(sim, rc, 46622, "GetChestItemDrop", x, y);
            goto out;
        }
        drop = it;
    } else if (t == 88 || t == 215) {
        drop = tr_worldgen_large_object_item(t, fx);
    } else {
        rc = get_item_drops(sim, x, y, t, fx, fy, &drop, &drop_stack, &sec, &sec_stack);
        if (rc != TR_TICK_OK)
            goto out;
    }
    rc = drop_kill_item(sim, x, y, drop, drop_stack);
    if (rc == TR_TICK_OK)
        rc = drop_kill_item(sim, x, y, sec, sec_stack);
    if (rc != TR_TICK_OK)
        goto out;
    /* AttemptFossilShattering WorldGen.cs 45386 (type 404 only). */
    if (t == 404) {
        int frc;
        sync_rng_in(sim);
        mark_radius(sim, x, y, 9);
        frc = tr_worldgen_attempt_fossil_shattering(&s_wg, x, y, 0);
        sync_rng_out(sim);
        if (frc < 0) {
            rc = map_rc(sim, frc, 45386, "AttemptFossilShattering", x, y);
            goto out;
        }
    }
    /* ReplaceTIle_DoActualReplacement WorldGen.cs 45391-45412. */
    if (tr_tile_sets_basic_chest((int32_t)target)) {
        /* IsChestRigged WorldGen.cs 25914-25918: a wired trap chest trips.
         * NetMessage.SendData(59) is a netMode-0/2 no-op
         * (NetMessage.cs:88-90). */
        if ((int32_t)wu_type(w, x, y) == 467 && w->state[wu_id(w, x, y)].frame_x / 36 == 4
            && sim->world.net_mode != 1) {
            rc = tr_wiring_hit_switch(sim, x, y);
            if (rc != TR_TICK_OK)
                goto out;
        }
        rc = rt_area(sim, target, style, x, y, 2, 2);
    } else if (tr_tile_sets_basic_dresser((int32_t)target)
               || tr_tile_sets_campfire((int32_t)target)) {
        rc = rt_area(sim, target, style, x, y, 3, 2);
    } else {
        rc = rt_single(sim, target, style, x, y);
    }
    if (rc == TR_TICK_OK)
        *ok = 1;
out:
    if (attached_here)
        tr_tick_wg_detach(sim);
    return rc;
}

/* KillTile_GetTileDustAmount + KillTile_MakeTileDust alone (Player.cs 32967-32970,
 * the unfinished block swap). */
int tr_tick_tile_dust_rolls(tr_tick_sim_t *sim, int32_t x, int32_t y, int fail)
{
    int attached_here = 0;
    int rc;

    if (!s_attached) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    sync_rng_in(sim);
    rc = tr_worldgen_kill_tile_dust_rolls(&s_wg, x, y, fail);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    if (rc >= 0)
        return TR_TICK_OK;
    return map_rc(sim, rc, 32969, "KillTile_MakeTileDust", x, y);
}
