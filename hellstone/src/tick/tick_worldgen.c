/* Tick adapter for worldgen_tile_core.c. Bind checkpoint tiles, RNG, and
 * liquid queues onto a process-lifetime worldgen sim. No heap in the phase. */

#include "terraria/tick_worldgen.h"

#include "world_update_priv.h"
#include "terraria/tick_profile.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/npc/npc.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_pass_085_dye_plants.h"
#include "terraria/worldgen_pass_089_jungle_plants.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_convert.h"
#include "terraria/wall_frame.h"
#include "terraria/worldgen_place_wall.h"
#include "terraria/world/orb_smash.h"

#include <string.h>

static tr_worldgen_sim_t s_wg;
static tr_worldgen_liquid_t s_liquids[TR_WG_LIQUID_CAP];
static tr_worldgen_liquid_buffer_t s_lbuf[TR_WG_LIQUID_BUFFER_CAP];
static tr_tick_sim_t *s_tick;
static int s_attached;
static tr_tick_checkpoint_t *s_dirty_ck;

void tr_tick_dirty_bind(tr_tick_sim_t *sim)
{
    s_dirty_ck = (sim && sim->ck) ? sim->ck : NULL;
}

void tr_tick_dirty_unbind(void)
{
    s_dirty_ck = NULL;
}

void tr_tick_dirty_xy(int32_t x, int32_t y)
{
    if (s_dirty_ck)
        tr_tick_mark_tile_dirty(s_dirty_ck, x, y);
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

static void copy_liquids_in(tr_tick_sim_t *sim)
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
    memset(s_lbuf, 0, sizeof(s_lbuf));
    for (i = 0; i < s_wg.num_liquid_buffer; i++) {
        tr_ck_value_t *obj = wu_lbuf_obj(sim, i);
        s_lbuf[i].x = wu_liq_field(obj, TR_WU_BUF_X);
        s_lbuf[i].y = wu_liq_field(obj, TR_WU_BUF_Y);
    }
    for (i = 0; i < n; i++) {
        tr_ck_value_t *obj = wu_liq_obj(sim, i);
        s_liquids[i].delay = wu_liq_field(obj, TR_WU_LIQ_DELAY);
        s_liquids[i].kill = wu_liq_field(obj, TR_WU_LIQ_KILL);
        s_liquids[i].x = wu_liq_field(obj, TR_WU_LIQ_X);
        s_liquids[i].y = wu_liq_field(obj, TR_WU_LIQ_Y);
    }
}

static int copy_liquids_out(tr_tick_sim_t *sim)
{
    int32_t n = s_wg.liquid.num_liquid;
    int32_t i;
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
    for (i = 0; i < s_wg.num_liquid_buffer; i++) {
        tr_ck_value_t *obj = wu_lbuf_obj(sim, i);
        if (!obj)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.liquidBuffer[%d] missing", i);
        wu_set_liq_field(obj, TR_WU_BUF_X, s_lbuf[i].x);
        wu_set_liq_field(obj, TR_WU_BUF_Y, s_lbuf[i].y);
    }
    for (i = 0; i < n; i++) {
        tr_ck_value_t *obj = wu_liq_obj(sim, i);
        if (!obj)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.liquid[%d] missing", i);
        wu_set_liq_field(obj, TR_WU_LIQ_DELAY, s_liquids[i].delay);
        wu_set_liq_field(obj, TR_WU_LIQ_KILL, s_liquids[i].kill);
        wu_set_liq_field(obj, TR_WU_LIQ_X, s_liquids[i].x);
        wu_set_liq_field(obj, TR_WU_LIQ_Y, s_liquids[i].y);
    }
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
    s_wg.liquids = s_liquids;
    s_wg.liquid_cap = TR_WG_LIQUID_CAP;
    s_wg.liquid_buffer = s_lbuf;
    s_wg.liquid_buffer_cap = TR_WG_LIQUID_BUFFER_CAP;
    copy_liquids_in(sim);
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

static int player_has_drop_seed_item(const tr_tick_sim_t *sim, int32_t slot)
{
    int32_t i;
    const tr_tick_player_t *p;

    /* Player.HasItem(ItemID.Sets.DropSeedsIfInInventory) Player.TML.cs 683. */
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    p = &sim->players[slot];
    for (i = 0; i < 58; i++) {
        if (p->inventory[i].stack > 0
            && tr_item_sets_drop_seeds_if_in_inventory(p->inventory[i].type))
            return 1;
    }
    return 0;
}

static int drop_bait_or_unimp(tr_tick_sim_t *sim, int32_t x, int32_t y,
                              int32_t type)
{
    /* KillTile_DropBait WorldGen.cs 48789. Type 62 sets num3=250 then
     * genRand.Next(num3) for jungle grub. Type 3 grass draws worm and
     * grasshopper chances. Other bait types stay closed. */
    int32_t num = -1;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num6;
    int32_t closest;
    int n_grub;
    int rc;
    const tr_world_t *w;
    int32_t frame_x;

    switch (type) {
    case 62:
        num3 = 250;
        break;
    case 3:
        num = 400;
        num2 = 100;
        break;
    case 61:
    case 73:
    case 74:
    case 185:
    case 186:
    case 187:
    case 233:
    case 637:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED KillTile_DropBait type=%d WorldGen.cs:48789",
                                (int)type);
    } else {
        return TR_TICK_OK;
    }
    closest = player_for_tile(sim, x, y);
    if (closest < 0)
        closest = 0;
    if (closest < TR_TICK_SIM_PLAYER_CAP
        && sim->players[closest].flower_boots) {
        w = wu_wc(sim);
        frame_x = wu_in_array(w, x, y) ? wu_frame_x(w, x, y) : 0;
        if (frame_x >= 108)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED KillTile_DropBait flowerBoots WorldGen.cs:48799");
    }
    if (closest < TR_TICK_SIM_PLAYER_CAP
        && (sim->players[closest].zone4.value & (uint8_t)(1u << 6)) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED KillTile_DropBait ZoneGraveyard WorldGen.cs:48861");
    num6 = 357;
    if (num > 0 && count_npc_type(sim, num6) < 5
        && wu_gen(sim, num, 48866u) == 0) {
        int32_t spawn = num6;
        if (sim->players[closest < TR_TICK_SIM_PLAYER_CAP ? closest : 0].luck != 0.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED KillTile_DropBait RollLuck WorldGen.cs:48868");
        if (wu_main(sim, sim->world.npc_gold_critter_chance, 48868u) == 0)
            spawn = 448;
        rc = drop_bait_spawn(sim, x, y, spawn);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (num2 > 0 && count_npc_type(sim, 377) < 5
        && wu_gen(sim, num2, 48879u) == 0) {
        int32_t spawn = 377;
        if (sim->players[closest < TR_TICK_SIM_PLAYER_CAP ? closest : 0].luck != 0.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED KillTile_DropBait RollLuck WorldGen.cs:48881");
        if (wu_main(sim, sim->world.npc_gold_critter_chance, 48881u) == 0)
            spawn = 446;
        rc = drop_bait_spawn(sim, x, y, spawn);
        if (rc != TR_TICK_OK)
            return rc;
    }
    n_grub = count_npc_type(sim, 485) + count_npc_type(sim, 486)
        + count_npc_type(sim, 487);
    if (num3 > 0 && n_grub < 8 && wu_gen(sim, num3, 48892u) == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED KillTile_DropBait jungle grub NPC WorldGen.cs:48892");
    return TR_TICK_OK;
}

static int harvestable_herb_with_seed(const tr_tick_sim_t *sim, int32_t type,
                                      int32_t style)
{
    /* WorldGen.IsHarvestableHerbWithSeed WorldGen.cs 48662-48691. */
    int result = 0;

    if (type != 83 && type != 84)
        return 0;
    if (type == 84)
        result = 1;
    if (style == 0 && sim->world.day_time)
        result = 1;
    if (style == 1 && !sim->world.day_time)
        result = 1;
    if (style == 3 && !sim->world.day_time
        && (sim->world.blood_moon || sim->world.moon_phase == 0))
        result = 1;
    if (style == 4 && (sim->world.raining || sim->world.cloud_alpha > 0.0f))
        result = 1;
    if (style == 5 && !sim->world.raining && sim->world.day_time
        && sim->world.time > 40500.0)
        result = 1;
    return result;
}

static int get_item_drops(tr_tick_sim_t *sim, int32_t x, int32_t y,
                          int32_t type, int32_t frame_x, int32_t frame_y,
                          int32_t *drop_item, int32_t *drop_stack,
                          int32_t *secondary_item, int32_t *secondary_stack)
{
    int32_t num;

    /* KillTile_GetItemDrops WorldGen.cs 46605. Water-death 1x1 tiles the
     * idle tape reaches; unknown drop types fail closed. */
    *drop_item = 0;
    *drop_stack = 1;
    *secondary_item = 0;
    *secondary_stack = 1;
    switch (type) {
    case 0:
    case 2:
    case 109:
    case 199:
    case 477:
    case 492:
        *drop_item = 2;
        return TR_TICK_OK;
    case 1:
        *drop_item = 3;
        return TR_TICK_OK;
    case 5:
    case 596:
    case 616:
    case 634: {
        /* KillTile_GetTreeDrops WorldGen.cs 48710. */
        int32_t bx = x;
        int32_t by = y;
        int32_t fx = frame_x / 22;
        int32_t fy = frame_y / 22;
        int32_t axe;
        int32_t slot;
        int bonus = 0;
        uint16_t gtype;

        if (frame_x >= 22 && frame_y >= 198) {
            if (sim->world.net_mode != 1) {
                if (wu_gen(sim, 2, 48715u) == 0) {
                    int32_t k;

                    for (k = y; wu_in_array(wu_wc(sim), x, k)
                         && (!wu_active(wu_wc(sim), x, k)
                             || !sim->world.tile_solid[wu_type(wu_wc(sim), x, k)]
                             || sim->world.tile_solid_top[wu_type(wu_wc(sim), x, k)]);
                         k++)
                        ;
                    *drop_item = 9;
                    if (wu_in_array(wu_wc(sim), x, k) && wu_active(wu_wc(sim), x, k)) {
                        gtype = wu_type(wu_wc(sim), x, k);
                        if (gtype == 2 || gtype == 109 || gtype == 477
                            || gtype == 492 || gtype == 147 || gtype == 199
                            || gtype == 23 || gtype == 633)
                            *secondary_item = 27;
                    }
                } else {
                    *drop_item = 9;
                }
            }
        } else {
            *drop_item = 9;
        }
        if (*drop_item != 9)
            return TR_TICK_OK;
        if (fx == 3 && fy <= 2)
            bx++;
        else if (fx == 4 && fy >= 3 && fy <= 5)
            bx--;
        else if (fx == 1 && fy >= 6 && fy <= 8)
            bx--;
        else if (fx == 2 && fy >= 6 && fy <= 8)
            bx++;
        else if (fx == 2 && fy >= 9)
            bx++;
        else if (fx == 3 && fy >= 9)
            bx--;
        while (by < sim->world.max_tiles_y - 50
               && (!wu_active(wu_wc(sim), bx, by)
                   || tr_tile_sets_is_atree_trunk((int32_t)wu_type(wu_wc(sim), bx, by))
                   || wu_type(wu_wc(sim), bx, by) == 72))
            by++;
        if (wu_active(wu_wc(sim), bx, by)) {
            gtype = wu_type(wu_wc(sim), bx, by);
            switch (gtype) {
            case 633:
                *drop_item = 5215;
                break;
            case 23:
            case 661:
                *drop_item = 619;
                break;
            case 199:
            case 662:
                *drop_item = 911;
                break;
            case 60:
                *drop_item = 620;
                break;
            case 109:
            case 492:
                *drop_item = 621;
                break;
            case 70:
                if (wu_gen(sim, 2, 48769u) == 0)
                    *drop_item = 183;
                else
                    *drop_item = 0;
                break;
            case 147:
                *drop_item = 2503;
                break;
            default:
                break;
            }
        }
        slot = player_for_tile(sim, bx, by);
        axe = 0;
        if (slot >= 0 && slot < sim->player_count
            && slot < TR_TICK_SIM_PLAYER_CAP) {
            int32_t sel = sim->players[slot].selected_item;

            if (sel >= 0 && sel < 59)
                axe = sim->players[slot].inventory[sel].axe;
        }
        if (wu_gen(sim, 100, 48785u) < axe || wu_main(sim, 3, 48785u) == 0)
            bonus = 1;
        if (bonus)
            (*drop_stack)++;
        return TR_TICK_OK;
    }
    case 4:
        num = frame_y / 22;
        switch (num) {
        case 0:
            *drop_item = 8;
            break;
        case 8:
            *drop_item = 523;
            break;
        case 9:
            *drop_item = 974;
            break;
        case 10:
            *drop_item = 1245;
            break;
        case 11:
            *drop_item = 1333;
            break;
        case 12:
            *drop_item = 2274;
            break;
        case 13:
            *drop_item = 3004;
            break;
        case 14:
            *drop_item = 3045;
            break;
        case 15:
            *drop_item = 3114;
            break;
        case 16:
            *drop_item = 4383;
            break;
        case 17:
            *drop_item = 4384;
            break;
        case 18:
            *drop_item = 4385;
            break;
        case 19:
            *drop_item = 4386;
            break;
        case 20:
            *drop_item = 4387;
            break;
        case 21:
            *drop_item = 4388;
            break;
        case 22:
            *drop_item = 5293;
            break;
        case 23:
            *drop_item = 5353;
            break;
        default:
            *drop_item = 426 + num;
            break;
        }
        return TR_TICK_OK;
    case 51:
        *drop_item = 150;
        return TR_TICK_OK;
    case 372:
        *drop_item = 3117;
        return TR_TICK_OK;
    case 646:
        *drop_item = 5322;
        return TR_TICK_OK;
    case 31:
    case 42:
    case 55:
    case 69:
    case 77:
    case 79:
    case 82:
    case 85:
    case 86:
    case 87:
    case 88:
    case 89:
    case 90:
    case 91:
    case 92:
    case 93:
    case 94:
    case 95:
    case 96:
    case 97:
    case 98:
    case 99:
    case 100:
    case 101:
    case 102:
    case 103:
    case 104:
    case 105:
    case 106:
    case 113:
    case 114:
    case 115:
    case 125:
    case 126:
    case 127:
    case 128:
    case 132:
    case 133:
    case 134:
    case 138:
    case 139:
    case 142:
    case 143:
    case 162:
    case 165:
    case 172:
    case 173:
    case 184:
    case 185:
    case 186:
    case 187:
    case 192:
    case 205:
    case 207:
    case 209:
    case 212:
    case 215:
    case 216:
    case 217:
    case 218:
    case 219:
    case 220:
    case 228:
    case 231:
    case 233:
    case 235:
    case 236:
    case 237:
    case 238:
    case 240:
    case 241:
    case 242:
    case 243:
    case 244:
    case 245:
    case 246:
    case 247:
    case 254:
    case 269:
    case 270:
    case 271:
    case 275:
    case 276:
    case 277:
    case 278:
    case 279:
    case 280:
    case 281:
    case 282:
    case 283:
    case 285:
    case 286:
    case 287:
    case 288:
    case 289:
    case 290:
    case 291:
    case 292:
    case 293:
    case 294:
    case 295:
    case 296:
    case 297:
    case 298:
    case 299:
    case 300:
    case 301:
    case 302:
    case 303:
    case 304:
    case 305:
    case 306:
    case 307:
    case 308:
    case 309:
    case 310:
    case 316:
    case 317:
    case 318:
    case 319:
    case 320:
    case 334:
    case 335:
    case 337:
    case 338:
    case 339:
    case 349:
    case 352:
    case 354:
    case 355:
    case 356:
    case 358:
    case 359:
    case 360:
    case 361:
    case 362:
    case 363:
    case 364:
    case 373:
    case 374:
    case 375:
    case 376:
    case 377:
    case 378:
    case 384:
    case 386:
    case 387:
    case 388:
    case 389:
    case 390:
    case 391:
    case 392:
    case 393:
    case 394:
    case 395:
    case 405:
    case 406:
    case 410:
    case 411:
    case 412:
    case 413:
    case 414:
    case 425:
    case 440:
    case 441:
    case 443:
    case 444:
    case 452:
    case 453:
    case 454:
    case 455:
    case 456:
    case 457:
    case 461:
    case 462:
    case 463:
    case 464:
    case 465:
    case 466:
    case 467:
    case 468:
    case 469:
    case 470:
    case 471:
    case 475:
    case 480:
    case 481:
    case 482:
    case 483:
    case 484:
    case 485:
    case 486:
    case 487:
    case 488:
    case 489:
    case 490:
    case 491:
    case 493:
    case 497:
    case 499:
    case 504:
    case 505:
    case 506:
    case 509:
    case 510:
    case 511:
    case 518:
    case 521:
    case 522:
    case 523:
    case 524:
    case 525:
    case 526:
    case 527:
    case 529:
    case 530:
    case 531:
    case 532:
    case 533:
    case 538:
    case 542:
    case 543:
    case 544:
    case 545:
    case 547:
    case 548:
    case 549:
    case 550:
    case 551:
    case 552:
    case 553:
    case 554:
    case 555:
    case 556:
    case 558:
    case 559:
    case 560:
    case 564:
    case 565:
    case 567:
    case 568:
    case 569:
    case 570:
    case 572:
    case 573:
    case 580:
    case 581:
    case 582:
    case 590:
    case 591:
    case 592:
    case 594:
    case 595:
    case 597:
    case 598:
    case 599:
    case 600:
    case 601:
    case 602:
    case 603:
    case 604:
    case 605:
    case 606:
    case 607:
    case 608:
    case 609:
    case 610:
    case 611:
    case 612:
    case 613:
    case 614:
    case 615:
    case 617:
    case 619:
    case 620:
    case 621:
    case 622:
    case 623:
    case 629:
    case 632:
    case 636:
    case 638:
    case 639:
    case 640:
    case 642:
    case 643:
    case 644:
    case 645:
    case 647:
    case 648:
    case 649:
    case 651:
    case 652:
    case 653:
    case 654:
    case 655:
    case 657:
    case 658:
    case 660:
    case 663:
    case 664:
    case 665:
        /* 1x1 KillTile drops nothing. WorldGen.cs 48340-48641. */
        return TR_TICK_OK;
    case 3:
        /* WorldGen.cs 47509-47514. Mushroom on bloom frame, else seeds. */
        (void)y;
        if (frame_x == 144) {
            *drop_item = 5;
            return TR_TICK_OK;
        }
        if (wu_main(sim, 2, 48697u) == 0) {
            int32_t slot = player_for_tile(sim, x, y);
            if (player_has_drop_seed_item(sim, slot))
                *drop_item = 283;
        }
        return TR_TICK_OK;
    case 52:
    case 62:
    case 382: {
        /* WorldGen.cs 47540-47544. Next(2) is always drawn. */
        int32_t slot;
        if (wu_main(sim, 2, 47543u) != 0)
            return TR_TICK_OK;
        slot = player_for_tile(sim, x, y);
        if (slot >= 0 && slot < sim->player_count
            && slot < TR_TICK_SIM_PLAYER_CAP
            && sim->players[slot].cordage)
            *drop_item = 2996;
        return TR_TICK_OK;
    }
    case 519:
        /* WorldGen.cs 47516-47518. Glowing mushroom from mushroom-biome cattail. */
        (void)x;
        (void)y;
        (void)frame_x;
        if (frame_y == 90 && wu_gen(sim, 2, 47517u) == 0)
            *drop_item = 183;
        return TR_TICK_OK;
    case 528:
        /* WorldGen.cs 47519-47521. */
        (void)x;
        (void)y;
        (void)frame_x;
        (void)frame_y;
        if (wu_gen(sim, 2, 47520u) == 0)
            *drop_item = 183;
        return TR_TICK_OK;
    case 83:
    case 84: {
        /* WorldGen.cs 48263-48283. Primary herb plus optional seed stack. */
        int32_t style = frame_x / 18;
        int32_t seed = 307 + style;
        (void)x;
        (void)y;
        *drop_item = 313 + style;
        if (style == 6) {
            *drop_item = 2358;
            seed = 2357;
        }
        /* Player.inventory is unbound. Copper loadout HeldItem is not
         * staff of regrowth 213/5295; that branch stays closed.
         * WorldGen.cs 48275. */
        if (harvestable_herb_with_seed(sim, type, style)) {
            *secondary_item = seed;
            *secondary_stack = wu_main_range(sim, 1, 4, 48282u);
        }
        return TR_TICK_OK;
    }
    case 63:
    case 64:
    case 65:
    case 66:
    case 67:
    case 68:
        *drop_item = type - 63 + 177;
        return TR_TICK_OK;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED KillTile_GetItemDrops type=%d WorldGen.cs:46605",
                                (int)type);
    }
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

int tr_tick_kill_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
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
    if (wu_in_array(w, x, y) && wu_active(w, x, y)
        && !sim->world.world_gen_gen && !sim->world.world_gen_stop_drops
        && sim->world.net_mode != 1) {
        type = (int32_t)wu_type(w, x, y);
        if (type == 51 && wu_wall(w, x, y) == 62) {
            rc = tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                  "UNIMPLEMENTED KillTile cobweb spider wall WorldGen.cs:46519");
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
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
    rc = tr_worldgen_kill_tile_basic(&s_wg, x, y);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 46207, "KillTile", x, y);
}

static int dust_on_screen(tr_tick_sim_t *sim, int32_t x, int32_t y, int *hit)
{
    int32_t pad;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t px;
    int32_t py;

    /* Dust.NewDust Dust.cs 144-165. Screen cull before any RNG. */
    *hit = 0;
    if (sim->world.game_menu || sim->world.game_paused
        || sim->world.world_gen_gen || sim->world.net_mode == 2)
        return TR_TICK_OK;
    pad = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x) - pad;
    ry = tr_f32_to_i32(sim->world.screen_position.y) - pad;
    rw = sim->world.screen_width + pad * 2;
    rh = sim->world.screen_height + pad * 2;
    px = x * 16;
    py = y * 16;
    if (px + 10 <= rx || py + 10 <= ry || px >= rx + rw || py >= ry + rh)
        return TR_TICK_OK;
    *hit = 1;
    return TR_TICK_OK;
}

static int shake_tree_or_unimp(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    int32_t x = i;
    int32_t y = j;
    int32_t fx;
    int32_t fy;
    uint16_t gtype;
    const tr_world_t *w = wu_wc(sim);

    /* WorldGen.ShakeTree WorldGen.cs 45843. Isolated trunks sit on dirt
     * so GetTreeType is None and the method returns before any RNG. */
    if (!wu_in_array(w, x, y))
        return TR_TICK_OK;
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
    gtype = wu_active(w, x, y) ? wu_type(w, x, y) : 0;
    switch (gtype) {
    case 2:
    case 23:
    case 60:
    case 70:
    case 109:
    case 147:
    case 199:
    case 477:
    case 492:
    case 633:
    case 661:
    case 662:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ShakeTree treeType WorldGen.cs:45850");
    default:
        /* GetTreeType None. WorldGen.cs 45851. */
        return TR_TICK_OK;
    }
}

int tr_tick_kill_tile_fail(tr_tick_sim_t *sim, int32_t x, int32_t y)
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
    type = (int32_t)wu_type(w, x, y);
    if (type == 31) {
        rc = tr_tick_orb_kill_tile_dust(sim, x, y, 1);
        if (rc != TR_TICK_OK) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
    } else {
        rc = dust_on_screen(sim, x, y, &on_screen);
        if (rc != TR_TICK_OK) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
        if (on_screen) {
            rc = tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                  "UNIMPLEMENTED KillTile fail Dust.NewDust WorldGen.cs:46380");
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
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
    if (type == 2 || type == 23 || type == 109 || type == 199 || type == 477
        || type == 492 || type == 633 || type == 60 || type == 661
        || type == 662 || type == 70 || sim->world.tile_moss[type]
        || tr_tile_sets_tile_moss_brick(type)) {
        rc = tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                              "UNIMPLEMENTED KillTile fail convert type=%d WorldGen.cs:46391",
                              (int)type);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return rc;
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

static int wall_drop_item(int32_t wall)
{
    /* KillWall_GetItemDrops WorldGen.cs 43730 / 43872-44385.
     * Wall 1 stone -> item 26. Wall 2 dirt drops nothing. Wall 16 dirt -> 30. */
    if (wall == 1)
        return 26;
    if (wall == 2)
        return 0;
    if (wall == 16)
        return 30;
    return -1;
}

#define TR_KILL_WALL_COLOR_MASK UINT32_C(0x00001f00)

int tr_tick_kill_wall(tr_tick_sim_t *sim, int32_t x, int32_t y, int fail)
{
    int rc;
    int attached_here = 0;
    tr_world_t *w;
    size_t id;
    int32_t wall;
    int32_t drop;
    int32_t t;
    int on_screen = 0;

    /* WorldGen.KillWall WorldGen.cs 43656-43696.
     * PlaySound skipped under Main.dedServ. KillWall_MakeWallDust for walls
     * 1 and 2 draws no genRand; 10 NewDust calls are culled. Other walls
     * whose dust arm draws genRand stay fail-closed when on-screen. */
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
    if (tr_wall_sets_main_wall_dungeon(wall) && !sim->world.npc_downed_boss3)
        fail = 1;
    if (wall == 87 && !sim->world.npc_downed_golem_boss)
        fail = 1;
    if (wall != 1 && wall != 2) {
        rc = dust_on_screen(sim, x, y, &on_screen);
        if (rc != TR_TICK_OK) {
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
        if (on_screen) {
            rc = tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                  "UNIMPLEMENTED KillWall Dust.NewDust WorldGen.cs:43681");
            if (attached_here)
                tr_tick_wg_detach(sim);
            return rc;
        }
    }
    if (fail) {
        mark_radius(sim, x, y, 2);
        rc = tr_worldgen_square_wall_frame(&s_wg, x, y, 1);
        sync_rng_out(sim);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return map_rc(sim, rc, 43686, "KillWall fail SquareWallFrame", x, y);
    }
    drop = wall_drop_item(wall);
    if (drop < 0) {
        rc = tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                              "UNIMPLEMENTED KillWall_GetItemDrops wall=%d WorldGen.cs:43730",
                              (int)wall);
        if (attached_here)
            tr_tick_wg_detach(sim);
        return rc;
    }
    rc = drop_kill_item(sim, x, y, drop, 1);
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

int tr_tick_slope_tile(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    int rc;
    int can;
    int attached_here = 0;
    tr_world_t *w;
    size_t id;
    int32_t k;
    int32_t rx;
    int32_t ry;

    /* WorldGen.SlopeTile. WorldGen.cs 59808-59833. Default slope 0.
     * KillTile fail+effectOnly is dust; Dust.NewDust culls off-screen
     * before RNG. SoundEngine is skipped under Main.dedServ. */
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
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    tr_tick_dirty_xy(i, j);
    mark_radius(sim, i, j, 2);
    rc = tr_worldgen_square_tile_frame(&s_wg, i, j, 1);
    sync_rng_out(sim);
    if (rc != TR_WG_OK) {
        if (attached_here)
            tr_tick_wg_detach(sim);
        return map_rc(sim, rc, 59820, "SlopeTile SquareTileFrame", i, j);
    }
    rx = i * 16;
    ry = j * 16;
    for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
        tr_tick_player_t *pl = &sim->players[k];
        int32_t px;
        int32_t py;

        if (!pl->active || pl->dead)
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
    rc = tr_worldgen_place_tile(&s_wg, i, j, type, mute ? true : false,
                                forced ? true : false, plr, style);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    if (rc < 0)
        return map_rc(sim, rc, 42916, "PlaceTile", i, j);
    if (placed)
        *placed = rc ? 1 : 0;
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
    (void)grown;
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
    (void)grown;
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
    (void)grown;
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
