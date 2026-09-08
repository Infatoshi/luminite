/* Tick adapter for worldgen_tile_core.c. Bind checkpoint tiles, RNG, and
 * liquid queues onto a process-lifetime worldgen sim. No heap in the phase. */

#include "terraria/tick_worldgen.h"

#include "world_update_priv.h"

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_pass_085_dye_plants.h"
#include "terraria/worldgen_pass_089_jungle_plants.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_convert.h"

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

    if (n < 0)
        n = 0;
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

void tr_tick_wg_detach(tr_tick_sim_t *sim)
{
    if (!s_attached || !sim)
        return;
    sim->world.world_gen_destroy_object = s_wg.destroy_object ? 1u : 0u;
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
    sim->world.world_gen_merge_up = s_wg.merge_up ? 1u : 0u;
    sim->world.world_gen_merge_down = s_wg.merge_down ? 1u : 0u;
    sim->world.world_gen_merge_left = s_wg.merge_left ? 1u : 0u;
    sim->world.world_gen_merge_right = s_wg.merge_right ? 1u : 0u;
}

int tr_tick_square_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j)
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
    rc = tr_worldgen_square_tile_frame(&s_wg, i, j, 1);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 59379, "SquareTileFrame", i, j);
}

int tr_tick_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j)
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
    rc = tr_worldgen_tile_frame(&s_wg, i, j, 1);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 60252, "TileFrame", i, j);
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

int tr_tick_worldgen_convert(tr_tick_sim_t *sim, int32_t i, int32_t j,
                             int32_t conversion_type, int32_t size)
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
    rc = tr_worldgen_convert(&s_wg, i, j, conversion_type, size, 1, 1);
    sync_rng_out(sim);
    if (attached_here)
        tr_tick_wg_detach(sim);
    return map_rc(sim, rc, 39908, "Convert", i, j);
}
