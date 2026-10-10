/* Exact port of Liquid.UpdateLiquid / Update / AddWater / DelWater /
 * LiquidCheck / SettleWaterAt. Census: Liquid.cs 324-1277. */

#include "world_update_priv.h"

#include <math.h>
#include <stdio.h>

static int work_ok(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    if (!sim || !sim->ck) return 0;
    sec = &sim->ck->bin_section[TR_WU_WORK_SEC];
    if (sec->field_count < 19) return 0;
    if (!sec->fields[TR_WU_FLD_NUM_LIQUID].name
        || strcmp(sec->fields[TR_WU_FLD_NUM_LIQUID].name, "Liquid.numLiquid") != 0)
        return 0;
    if (!sec->fields[TR_WU_FLD_SKIP_COUNT].name
        || strcmp(sec->fields[TR_WU_FLD_SKIP_COUNT].name, "Liquid.skipCount") != 0)
        return 0;
    if (!sec->fields[TR_WU_FLD_MAIN_LIQUID].name
        || strcmp(sec->fields[TR_WU_FLD_MAIN_LIQUID].name, "Main.liquid") != 0)
        return 0;
    return 1;
}

static void tiles_ignore_water(tr_tick_sim_t *sim, int ignore)
{
    sim->world.tile_solid[138] = ignore ? 0 : 1;
    sim->world.tile_solid[484] = ignore ? 0 : 1;
    sim->world.tile_solid[546] = ignore ? 0 : 1;
}

static int blocked_down(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    uint16_t t;
    if (!wu_nactive(w, x, y)) return 0;
    t = wu_type(w, x, y);
    return wu_solid(sim, t) && !wu_solid_top(sim, t);
}

static uint8_t round_u8(float v)
{
    float r = nearbyintf(v);
    int32_t i = tr_f32_to_i32(r);
    if (i < 0) return 0;
    if (i > 255) return 255;
    return (uint8_t)i;
}

/* GenVars.waterLine lives in a bound section; find it by name. */
static tr_ck_value_t *genvars_water_line(tr_tick_sim_t *sim)
{
    int32_t s, i;
    if (!sim || !sim->ck) return NULL;
    for (s = 0; s < TR_TICK_BIN_SECTION_COUNT; s++) {
        tr_ck_section_t *sec = &sim->ck->bin_section[s];
        for (i = 0; i < sec->field_count; i++) {
            if (sec->fields[i].name
                && strcmp(sec->fields[i].name, "GenVars.waterLine") == 0
                && sec->fields[i].value.kind == TR_CK_KIND_I32)
                return &sec->fields[i].value;
        }
    }
    return NULL;
}

/* Liquid.StartPanic. Liquid.cs 749-761. The dedServ console line is
 * presentation. */
static int start_panic(tr_tick_sim_t *sim)
{
    tr_ck_value_t *wl;
    if (wu_work_bool(sim, TR_WU_FLD_PANIC_MODE))
        return TR_TICK_OK;
    wl = genvars_water_line(sim);
    if (!wl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GenVars.waterLine missing (Liquid.cs:752)");
    wl->u.i32 = sim->world.max_tiles_y;
    wu_set_work_i32(sim, TR_WU_FLD_NUM_LIQUID, 0);
    wu_set_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER, 0);
    wu_set_work_i32(sim, TR_WU_FLD_PANIC_COUNTER, 0);
    wu_set_work_bool(sim, TR_WU_FLD_PANIC_MODE, 1);
    wu_set_work_i32(sim, TR_WU_FLD_PANIC_Y, sim->world.max_tiles_y - 3);
    return TR_TICK_OK;
}

/* TileObjectData.CheckLavaDeath Liquid.cs:933 / TileObjectData.cs:4954.
 * StyleAlch sets LavaDeath true; only 82 has the fireblossom style-5
 * subtile with LavaDeath false (TileObjectData.cs 4582-4584). 83 and 84
 * FullCopyFrom GetTileData(82/83, 0), the style-0 data with no subtiles
 * (TileObjectData.cs 1517-1519, 4600-4602), so every style dies in lava. */
static int check_lava_death(const tr_tick_sim_t *sim, const tr_world_t *w,
                            int32_t x, int32_t y)
{
    uint16_t t;
    int32_t style;

    if (!wu_active(w, x, y))
        return 0;
    t = wu_type(w, x, y);
    if (t == 82 || t == 83 || t == 84) {
        style = wu_frame_x(w, x, y) / 18;
        if (t == 82 && style == 5)
            return 0;
        return 1;
    }
    if (t < 699 && sim->world.tile_lava_death[t])
        return 1;
    return 0;
}

/* TileObjectData.CheckWaterDeath Liquid.cs:937 / TileObjectData.cs:4946.
 * StyleAlch WaterDeath is false; other types use Main.tileWaterDeath. */
static int check_water_death(const tr_tick_sim_t *sim, const tr_world_t *w,
                             int32_t x, int32_t y)
{
    uint16_t t;

    if (!wu_active(w, x, y))
        return 0;
    t = wu_type(w, x, y);
    if (t == 82 || t == 83 || t == 84)
        return 0;
    if (t < 699 && sim->world.tile_water_death[t])
        return 1;
    return 0;
}

static tr_ck_value_t *lbuf_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT) return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0
            && obj->u.object.fields[i].kind == TR_CK_KIND_I32)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static int wu_lbuf_set_xy(tr_ck_value_t *obj, int32_t x, int32_t y)
{
    tr_ck_value_t *fx = lbuf_field(obj, "x");
    tr_ck_value_t *fy = lbuf_field(obj, "y");
    if (!fx || !fy) return -1;
    fx->u.i32 = x;
    fy->u.i32 = y;
    return 0;
}

static int wu_lbuf_get_xy(tr_ck_value_t *obj, int32_t *x, int32_t *y)
{
    tr_ck_value_t *fx = lbuf_field(obj, "x");
    tr_ck_value_t *fy = lbuf_field(obj, "y");
    if (!fx || !fy) return -1;
    *x = fx->u.i32;
    *y = fy->u.i32;
    return 0;
}

/* LiquidBuffer.AddBuffer. LiquidBuffer.cs 9-17. */
static int liquid_add_buffer(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = wu_w(sim);
    int32_t nb = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER);
    tr_ck_value_t *obj;
    if (nb >= 49998 || wu_checking(w, x, y))
        return TR_TICK_OK;
    obj = wu_lbuf_obj(sim, nb);
    if (!obj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.liquidBuffer[%d] missing", nb);
    wu_set_checking(w, x, y, 1);
    /* LiquidBuffer fields: x, y (alphabetical schema order is checked). */
    if (wu_lbuf_set_xy(obj, x, y) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.liquidBuffer layout");
    if (wu_set_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER, nb + 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "numLiquidBuffer store");
    return TR_TICK_OK;
}

int tr_liquid_add_water(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    int32_t num;
    int32_t cur;
    tr_ck_value_t *obj;
    if (!sim) return TR_TICK_ERR_ARG;
    w = wu_w(sim);
    if (!wu_in_array(w, x, y)) return TR_TICK_OK;
    if (wu_checking(w, x, y)) return TR_TICK_OK;
    if (x >= sim->world.max_tiles_x - 5 || y >= sim->world.max_tiles_y - 5
        || x < 5 || y < 5)
        return TR_TICK_OK;
    if (wu_liq(w, x, y) == 0) return TR_TICK_OK;
    if (wu_nactive(w, x, y) && wu_solid(sim, wu_type(w, x, y))
        && wu_type(w, x, y) != 546 && !wu_solid_top(sim, wu_type(w, x, y)))
        return TR_TICK_OK;
    num = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID);
    cur = wu_work_i32(sim, TR_WU_FLD_CUR_MAX);
    if (num >= cur - 1)
        return liquid_add_buffer(sim, x, y);
    wu_set_checking(w, x, y, 1);
    wu_set_skip(w, x, y, 0);
    obj = wu_liq_obj(sim, num);
    if (!obj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.liquid[%d] missing", num);
    wu_set_liq_field(obj, TR_WU_LIQ_KILL, 0);
    wu_set_liq_field(obj, TR_WU_LIQ_X, x);
    wu_set_liq_field(obj, TR_WU_LIQ_Y, y);
    wu_set_liq_field(obj, TR_WU_LIQ_DELAY, 0);
    if (wu_set_work_i32(sim, TR_WU_FLD_NUM_LIQUID, num + 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "numLiquid store");
    if (sim->world.net_mode == 2) {
        /* NetSendLiquid is a no-op under netMode 0. */
    }
    if (!wu_active(w, x, y) || sim->world.world_gen_gen)
        return TR_TICK_OK;
    if (wu_lava(w, x, y)) {
        if (check_lava_death(sim, w, x, y)) {
            int rc = tr_tick_kill_tile(sim, x, y);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (check_water_death(sim, w, x, y)) {
        int rc = tr_tick_kill_tile(sim, x, y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static void liquid_merge_types(int this_type, int water_n, int lava_n, int honey_n,
                               int shimmer_n, int *merge_tile, int *merge_type)
{
    *merge_tile = 56;
    *merge_type = this_type;
    if (this_type != 0 && water_n) {
        if (this_type == 1) *merge_tile = 56;
        else if (this_type == 2) *merge_tile = 229;
        else if (this_type == 3) *merge_tile = 659;
        *merge_type = 0;
    }
    if (this_type != 1 && lava_n) {
        if (this_type == 0) *merge_tile = 56;
        else if (this_type == 2) *merge_tile = 230;
        else if (this_type == 3) *merge_tile = 659;
        *merge_type = 1;
    }
    if (this_type != 2 && honey_n) {
        if (this_type == 0) *merge_tile = 229;
        else if (this_type == 1) *merge_tile = 230;
        else if (this_type == 3) *merge_tile = 659;
        *merge_type = 2;
    }
    if (this_type != 3 && shimmer_n) {
        *merge_tile = 659;
        *merge_type = 3;
    }
}

/* PlaceTile default WorldGen.cs:43604-43609 for merge tiles 56/229/230/659
 * (forced, mute), including ResetsHalfBrickPlacementAttempt frame/half
 * reset, then PlaceTile's SquareTileFrame at 43621. LiquidCheck calls
 * SquareTileFrame again at 1023 / 1085. Sound is culled under dedServ. */
static int place_liquid_merge_tile(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                   int merge_tile)
{
    tr_world_t *w = wu_w(sim);
    size_t id;
    int rc;

    if (merge_tile != 56 && merge_tile != 229 && merge_tile != 230
        && merge_tile != 659)
        return WU_UNIMP_LIQ(sim, 1022, "PlaceTile merge type %d at %d,%d",
                            merge_tile, x, y);
    id = wu_id(w, x, y);
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    w->tile_type[id] = (uint16_t)merge_tile;
    tr_tick_dirty_xy(x, y);
    rc = tr_tick_square_tile_frame(sim, x, y);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_tick_square_tile_frame(sim, x, y);
}

int tr_liquid_liquid_check(tr_tick_sim_t *sim, int32_t x, int32_t y, int this_type)
{
    tr_world_t *w;
    int left, right, up, down;
    int num, merge_tile, merge_type;
    int water_n, lava_n, honey_n, shimmer_n;
    int tL, tR, tU;
    int rc;
    if (!sim) return TR_TICK_ERR_ARG;
    w = wu_w(sim);
    if (wu_solid_tile(sim, x, y))
        return TR_TICK_OK;
    left = wu_liq(w, x - 1, y) > 0 && wu_liq_type(w, x - 1, y) != this_type;
    right = wu_liq(w, x + 1, y) > 0 && wu_liq_type(w, x + 1, y) != this_type;
    up = wu_liq(w, x, y - 1) > 0 && wu_liq_type(w, x, y - 1) != this_type;
    down = wu_liq(w, x, y + 1) > 0 && wu_liq_type(w, x, y + 1) != this_type;
    tL = wu_liq_type(w, x - 1, y);
    tR = wu_liq_type(w, x + 1, y);
    tU = wu_liq_type(w, x, y - 1);
    if (left || right || up) {
        num = 0;
        if (tL != this_type) {
            num += wu_liq(w, x - 1, y);
            wu_set_liq(w, x - 1, y, 0);
        }
        if (tR != this_type) {
            num += wu_liq(w, x + 1, y);
            wu_set_liq(w, x + 1, y, 0);
        }
        if (tU != this_type) {
            num += wu_liq(w, x, y - 1);
            wu_set_liq(w, x, y - 1, 0);
        }
        water_n = (tL == 0 || tR == 0 || tU == 0);
        lava_n = (tL == 1 || tR == 1 || tU == 1);
        honey_n = (tL == 2 || tR == 2 || tU == 2);
        shimmer_n = (tL == 3 || tR == 3 || tU == 3);
        liquid_merge_types(this_type, water_n, lava_n, honey_n, shimmer_n,
                           &merge_tile, &merge_type);
        if (num < 24 || merge_type == this_type)
            return TR_TICK_OK;
        if (wu_active(w, x, y) && wu_type(w, x, y) < 699
            && sim->world.tile_obsidian_kill[wu_type(w, x, y)]) {
            /* KillTile WorldGen.cs:999. Dust/gore skipped under dedServ. */
            rc = tr_tick_kill_tile(sim, x, y);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (wu_active(w, x, y))
            return TR_TICK_OK;
        wu_set_liq(w, x, y, 0);
        if (this_type == 1 || this_type == 2 || this_type == 3)
            wu_set_liq_type(w, x, y, 0);
        /* PlayLiquidChangeSound is presentation; skipped under dedServ. */
        return place_liquid_merge_tile(sim, x, y, merge_tile);
    }
    if (down) {
        int flag = 0;
        uint16_t below_t = wu_type(w, x, y + 1);
        uint16_t here_t = wu_type(w, x, y);
        int tB = wu_liq_type(w, x, y + 1);
        if (wu_active(w, x, y) && tr_tile_sets_is_acontainer((int32_t)here_t)
            && !tr_tile_sets_is_acontainer((int32_t)below_t))
            flag = 1;
        if (this_type != 0 && wu_cut(sim, below_t)) {
            /* Liquid.cs:1036. Lava/honey/shimmer cuts plants with full KillTile. */
            rc = tr_tick_kill_tile(sim, x, y + 1);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (wu_active(w, x, y + 1) && below_t < 699
                   && sim->world.tile_obsidian_kill[below_t]) {
            rc = tr_tick_kill_tile(sim, x, y + 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (wu_active(w, x, y + 1) && !flag)
            return TR_TICK_OK;
        if (wu_liq(w, x, y) < 24) {
            wu_set_liq(w, x, y, 0);
            wu_set_liq_type(w, x, y, 0);
            return TR_TICK_OK;
        }
        water_n = (tB == 0);
        lava_n = (tB == 1);
        honey_n = (tB == 2);
        shimmer_n = (tB == 3);
        liquid_merge_types(this_type, water_n, lava_n, honey_n, shimmer_n,
                           &merge_tile, &merge_type);
        wu_set_liq(w, x, y, 0);
        if (this_type == 1 || this_type == 2 || this_type == 3)
            wu_set_liq_type(w, x, y, 0);
        wu_set_liq(w, x, y + 1, 0);
        /* PlayLiquidChangeSound is presentation; skipped under dedServ. */
        return place_liquid_merge_tile(sim, x, y + 1, merge_tile);
    }
    return TR_TICK_OK;
}

/* Liquid.LavaCheck Liquid.cs 1160-1171. The UndergroundDesertCheck
 * branch needs generatingWorld. */
static int lava_check(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!sim->world.world_gen_remix_world_gen && sim->world.world_gen_generating_world)
        return WU_UNIMP_LIQ(sim, 1162, "LavaCheck generatingWorld %d,%d", x, y);
    return tr_liquid_liquid_check(sim, x, y, 1);
}

static int liquid_type_check(tr_tick_sim_t *sim, int32_t x, int32_t y, int t)
{
    if (t == 1) return lava_check(sim, x, y);
    /* HoneyCheck 1173, ShimmerCheck 1178. */
    return tr_liquid_liquid_check(sim, x, y, t);
}

/* AttemptToMoveLava/Honey/Shimmer Liquid.cs 226-301: the first of left,
 * right, up, down whose liquid differs in kind runs the check on the
 * moved tile (if it has the kind) or on that neighbour. */
static int attempt_to_move(tr_tick_sim_t *sim, int32_t x, int32_t y, int t, int has)
{
    static const int32_t dx[4] = { -1, 1, 0, 0 };
    static const int32_t dy[4] = { 0, 0, -1, 1 };
    const tr_world_t *w = wu_wc(sim);
    int k;
    for (k = 0; k < 4; k++) {
        int32_t nx = x + dx[k], ny = y + dy[k];
        if (wu_liq(w, nx, ny) > 0 && (wu_liq_type(w, nx, ny) == t) != (has != 0)) {
            if (has)
                return liquid_type_check(sim, x, y, t);
            return liquid_type_check(sim, nx, ny, t);
        }
    }
    return TR_TICK_OK;
}

static int settle_open(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    uint16_t t;
    if (!wu_nactive(w, x, y)) return 1;
    t = wu_type(w, x, y);
    return !wu_solid(sim, t) || wu_solid_top(sim, t);
}

/* Liquid.SettleWaterAt. Liquid.cs 111-224. WorldGen.gen is false at
 * runtime, so the waterLine/lavaLine retype at 132-137 does not run. */
int tr_liquid_settle_water_at(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = wu_w(sim);
    int32_t max_x = sim->world.max_tiles_x, max_y = sim->world.max_tiles_y;
    int32_t num = x, num2 = y, num3;
    int has_lava, has_honey, has_shimmer, flag3 = 1;
    int b;
    int rc;

    tiles_ignore_water(sim, 1);
    if (wu_liq(w, x, y) == 0)
        return TR_TICK_OK;
    if (sim->world.world_gen_gen)
        return WU_UNIMP_LIQ(sim, 132, "SettleWaterAt WorldGen.gen");
    has_lava = wu_lava(w, x, y);
    has_honey = wu_honey(w, x, y);
    has_shimmer = wu_shimmer(w, x, y);
    num3 = wu_liq(w, x, y);
    b = wu_liq_type(w, x, y);
    wu_set_liq(w, x, y, 0);
    for (;;) {
        int32_t num4 = -1, num5 = 0, num6 = -1, num7 = 0;
        int flag5 = 0, flag6 = 0, flag7 = 0;
        while (num2 < max_y - 5 && wu_liq(w, num, num2 + 1) == 0
               && settle_open(sim, num, num2 + 1)) {
            num2++;
            flag3 = 0;
        }
        for (;;) {
            int32_t cx = num + num5 * num4;
            int32_t nx = num + (num5 + 1) * num4;
            uint8_t l2;
            if (wu_liq(w, cx, num2) == 0) {
                num6 = num4;
                num7 = num5;
            }
            if (num4 == -1 && cx < 5)
                flag6 = 1;
            else if (num4 == 1 && cx > max_x - 5)
                flag5 = 1;
            l2 = wu_liq(w, cx, num2 + 1);
            if (l2 != 0 && l2 != 255 && wu_liq_type(w, cx, num2 + 1) == b) {
                int32_t num8 = 255 - l2;
                if (num8 > num3) num8 = num3;
                wu_set_liq(w, cx, num2 + 1, (uint8_t)(l2 + num8));
                num3 -= num8;
                if (num3 == 0) break;
            }
            if (num2 < max_y - 5 && wu_liq(w, cx, num2 + 1) == 0
                && settle_open(sim, cx, num2 + 1)) {
                flag7 = 1;
                break;
            }
            if ((wu_liq(w, nx, num2) != 0 && (!flag3 || num4 != 1))
                || !settle_open(sim, nx, num2)) {
                if (num4 == 1) flag5 = 1;
                else flag6 = 1;
            }
            if (flag6 && flag5) break;
            if (flag5) {
                num4 = -1;
                num5++;
            } else if (flag6) {
                if (num4 == 1) num5++;
                num4 = 1;
            } else {
                if (num4 == 1) num5++;
                num4 = -num4;
            }
        }
        num += num7 * num6;
        if (num3 == 0 || !flag7)
            break;
        num2++;
    }
    wu_set_liq(w, num, num2, (uint8_t)num3);
    wu_set_liq_type(w, num, num2, b);
    if (wu_liq(w, num, num2) > 0) {
        rc = attempt_to_move(sim, num, num2, 1, has_lava);
        if (rc != TR_TICK_OK) return rc;
        rc = attempt_to_move(sim, num, num2, 2, has_honey);
        if (rc != TR_TICK_OK) return rc;
        rc = attempt_to_move(sim, num, num2, 3, has_shimmer);
        if (rc != TR_TICK_OK) return rc;
    }
    tiles_ignore_water(sim, 0);
    return TR_TICK_OK;
}

/* Liquid.QuickWater Liquid.cs 79-109 with WorldGen.gen false. */
static int quick_water(tr_tick_sim_t *sim, int32_t min_y, int32_t max_y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t i, j;
    int rc;
    sim->world.tile_solid[379] = 1;
    tiles_ignore_water(sim, 1);
    if (min_y == -1) min_y = 3;
    if (max_y == -1) max_y = sim->world.max_tiles_y - 3;
    for (j = max_y; j >= min_y; j--) {
        for (i = 4; i < sim->world.max_tiles_x - 4; i++) {
            if (wu_liq(w, i, j) != 0) {
                rc = tr_liquid_settle_water_at(sim, i, j);
                if (rc != TR_TICK_OK) return rc;
            }
        }
    }
    tiles_ignore_water(sim, 0);
    return TR_TICK_OK;
}

static int open_cell(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return settle_open(sim, x, y);
}

/* WorldGen.WaterCheck WorldGen.cs 59563-59616 at runtime (KillTile is the
 * full runtime KillTile; AddWater runs its non-gen death checks). */
static int water_check(tr_tick_sim_t *sim)
{
    tr_world_t *w = wu_w(sim);
    int32_t i, j;
    int rc;
    tiles_ignore_water(sim, 1);
    wu_set_work_i32(sim, TR_WU_FLD_NUM_LIQUID, 0);
    wu_set_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER, 0);
    for (i = 1; i < sim->world.max_tiles_x - 1; i++) {
        for (j = sim->world.max_tiles_y - 2; j > 0; j--) {
            uint8_t l;
            wu_set_checking(w, i, j, 0);
            l = wu_liq(w, i, j);
            if (l > 0 && !open_cell(sim, i, j)) {
                wu_set_liq(w, i, j, 0);
                continue;
            }
            if (l == 0)
                continue;
            if (wu_active(w, i, j)) {
                int die = wu_lava(w, i, j) ? check_lava_death(sim, w, i, j)
                                           : check_water_death(sim, w, i, j);
                if (die) {
                    rc = tr_tick_kill_tile(sim, i, j);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
            if (open_cell(sim, i, j + 1) && wu_liq(w, i, j + 1) < 255) {
                if (wu_liq(w, i, j + 1) > 250) {
                    wu_set_liq(w, i, j + 1, 255);
                } else {
                    rc = tr_liquid_add_water(sim, i, j);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
            if ((open_cell(sim, i - 1, j) && wu_liq(w, i - 1, j) != wu_liq(w, i, j))
                || (open_cell(sim, i + 1, j) && wu_liq(w, i + 1, j) != wu_liq(w, i, j))) {
                rc = tr_liquid_add_water(sim, i, j);
                if (rc != TR_TICK_OK) return rc;
            }
            if (wu_lava(w, i, j)) {
                if ((wu_liq(w, i - 1, j) > 0 && !wu_lava(w, i - 1, j))
                    || (wu_liq(w, i + 1, j) > 0 && !wu_lava(w, i + 1, j))
                    || (wu_liq(w, i, j - 1) > 0 && !wu_lava(w, i, j - 1))
                    || (wu_liq(w, i, j + 1) > 0 && !wu_lava(w, i, j + 1))) {
                    rc = tr_liquid_add_water(sim, i, j);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
        }
    }
    tiles_ignore_water(sim, 0);
    return TR_TICK_OK;
}

static int add_if_liq_type(tr_tick_sim_t *sim, int32_t x, int32_t y, int want)
{
    const tr_world_t *w = wu_wc(sim);
    if (wu_liq(w, x, y) == 0) return TR_TICK_OK;
    if (wu_liq_type(w, x, y) != want) return TR_TICK_OK;
    return tr_liquid_add_water(sim, x, y);
}

static int add_neighbors_of_type(tr_tick_sim_t *sim, int32_t x, int32_t y, int want)
{
    int rc;
    rc = add_if_liq_type(sim, x - 1, y, want);
    if (rc != TR_TICK_OK) return rc;
    rc = add_if_liq_type(sim, x + 1, y, want);
    if (rc != TR_TICK_OK) return rc;
    rc = add_if_liq_type(sim, x, y - 1, want);
    if (rc != TR_TICK_OK) return rc;
    return add_if_liq_type(sim, x, y + 1, want);
}

int tr_liquid_update(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_value_t *obj;
    tr_world_t *w;
    int32_t x, y, kill, delay;
    int quick;
    uint8_t liquid;
    int rc;
    if (!sim) return TR_TICK_ERR_ARG;
    obj = wu_liq_obj(sim, slot);
    if (!obj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "liquid slot %d", slot);
    x = wu_liq_field(obj, TR_WU_LIQ_X);
    y = wu_liq_field(obj, TR_WU_LIQ_Y);
    kill = wu_liq_field(obj, TR_WU_LIQ_KILL);
    delay = wu_liq_field(obj, TR_WU_LIQ_DELAY);
    w = wu_w(sim);
    sim->world.tile_solid[379] = 1;
    if (!wu_in_world(w, x, y, 5)) {
        wu_set_liq_field(obj, TR_WU_LIQ_KILL, 999);
        return TR_TICK_OK;
    }
    if (wu_nactive(w, x, y) && wu_solid(sim, wu_type(w, x, y))
        && !wu_solid_top(sim, wu_type(w, x, y))) {
        wu_set_liq_field(obj, TR_WU_LIQ_KILL, 999);
        return TR_TICK_OK;
    }
    /* Liquid.cs 339: `liquid` keeps the amount from before evaporation; the
     * settle test at the end (Liquid.cs 727) compares against it. */
    liquid = wu_liq(w, x, y);
    if (y > wu_underworld_layer(sim) && wu_liq_type(w, x, y) == 0 && liquid > 0) {
        uint8_t b = 2;
        if (liquid < b) b = liquid;
        wu_set_liq(w, x, y, (uint8_t)(liquid - b));
    }
    if (wu_liq(w, x, y) == 0) {
        wu_set_liq_field(obj, TR_WU_LIQ_KILL, 999);
        return TR_TICK_OK;
    }
    quick = wu_work_bool(sim, TR_WU_FLD_QUICK_FALL);
    if (wu_lava(w, x, y)) {
        rc = tr_liquid_liquid_check(sim, x, y, 1);
        if (rc != TR_TICK_OK) return rc;
        if (!quick) {
            if (delay < 5) {
                wu_set_liq_field(obj, TR_WU_LIQ_DELAY, delay + 1);
                return TR_TICK_OK;
            }
            wu_set_liq_field(obj, TR_WU_LIQ_DELAY, 0);
        }
    } else {
        rc = add_neighbors_of_type(sim, x, y, 1);
        if (rc != TR_TICK_OK) return rc;
        if (wu_honey(w, x, y)) {
            rc = tr_liquid_liquid_check(sim, x, y, 2);
            if (rc != TR_TICK_OK) return rc;
            if (!quick) {
                if (delay < 10) {
                    wu_set_liq_field(obj, TR_WU_LIQ_DELAY, delay + 1);
                    return TR_TICK_OK;
                }
                wu_set_liq_field(obj, TR_WU_LIQ_DELAY, 0);
            }
        } else {
            rc = add_neighbors_of_type(sim, x, y, 2);
            if (rc != TR_TICK_OK) return rc;
            if (wu_shimmer(w, x, y)) {
                rc = tr_liquid_liquid_check(sim, x, y, 3);
                if (rc != TR_TICK_OK) return rc;
            } else {
                rc = add_neighbors_of_type(sim, x, y, 3);
                if (rc != TR_TICK_OK) return rc;
            }
        }
    }

    {
        uint8_t below = wu_liq(w, x, y + 1);
        int btype = wu_liq_type(w, x, y + 1);
        int stype = wu_liq_type(w, x, y);
        if ((!blocked_down(sim, x, y + 1))
            && (below <= 0 || btype == stype) && below < 255) {
            int flag = 0;
            float num = (float)(255 - below);
            uint8_t here = wu_liq(w, x, y);
            if (num > (float)here) num = (float)here;
            if (num == 1.f && here == 255) flag = 1;
            if (!flag)
                wu_set_liq(w, x, y, (uint8_t)(here - (uint8_t)num));
            wu_set_liq(w, x, y + 1, (uint8_t)(below + (uint8_t)num));
            wu_set_liq_type(w, x, y + 1, stype);
            rc = tr_liquid_add_water(sim, x, y + 1);
            if (rc != TR_TICK_OK) return rc;
            wu_set_skip(w, x, y + 1, 1);
            wu_set_skip(w, x, y, 1);
            if (wu_work_bool(sim, TR_WU_FLD_QUICK_SETTLE) && wu_liq(w, x, y) > 250)
                wu_set_liq(w, x, y, 255);
            else if (!flag) {
                rc = tr_liquid_add_water(sim, x - 1, y);
                if (rc != TR_TICK_OK) return rc;
                rc = tr_liquid_add_water(sim, x + 1, y);
                if (rc != TR_TICK_OK) return rc;
            }
        }
    }

    if (wu_liq(w, x, y) > 0) {
        int flag2 = 1, flag3 = 1, flag4 = 1, flag5 = 1;
        int stype = wu_liq_type(w, x, y);
        int num2 = 0;
        float num;
        uint8_t bnum;
        if (blocked_down(sim, x - 1, y)) flag2 = 0;
        else if (wu_liq(w, x - 1, y) > 0 && wu_liq_type(w, x - 1, y) != stype)
            flag2 = 0;
        else if (blocked_down(sim, x - 2, y)) flag4 = 0;
        else if (wu_liq(w, x - 2, y) == 0) flag4 = 0;
        else if (wu_liq(w, x - 2, y) > 0 && wu_liq_type(w, x - 2, y) != stype)
            flag4 = 0;

        if (blocked_down(sim, x + 1, y)) flag3 = 0;
        else if (wu_liq(w, x + 1, y) > 0 && wu_liq_type(w, x + 1, y) != stype)
            flag3 = 0;
        else if (blocked_down(sim, x + 2, y)) flag5 = 0;
        else if (wu_liq(w, x + 2, y) == 0) flag5 = 0;
        else if (wu_liq(w, x + 2, y) > 0 && wu_liq_type(w, x + 2, y) != stype)
            flag5 = 0;

        if (wu_liq(w, x, y) < 3) num2 = -1;
        if (wu_liq(w, x, y) > 250) {
            flag4 = 0;
            flag5 = 0;
        }
        if (flag2 && flag3) {
            if (flag4 && flag5) {
                int flag6 = 1, flag7 = 1;
                if (blocked_down(sim, x - 3, y)) flag6 = 0;
                else if (wu_liq(w, x - 3, y) == 0) flag6 = 0;
                else if (wu_liq_type(w, x - 3, y) != stype) flag6 = 0;
                if (blocked_down(sim, x + 3, y)) flag7 = 0;
                else if (wu_liq(w, x + 3, y) == 0) flag7 = 0;
                else if (wu_liq_type(w, x + 3, y) != stype) flag7 = 0;
                if (flag6 && flag7) {
                    num = (float)(wu_liq(w, x - 1, y) + wu_liq(w, x + 1, y)
                        + wu_liq(w, x - 2, y) + wu_liq(w, x + 2, y)
                        + wu_liq(w, x - 3, y) + wu_liq(w, x + 3, y)
                        + wu_liq(w, x, y) + num2);
                    num = nearbyintf(num / 7.f);
                    bnum = round_u8(num);
                    {
                        int n;
                        const int ox[6] = { -1, 1, -2, 2, -3, 3 };
                        int num3 = 0;
                        for (n = 0; n < 6; n++) {
                            int32_t nx = x + ox[n];
                            wu_set_liq_type(w, nx, y, stype);
                            if (wu_liq(w, nx, y) != bnum) {
                                wu_set_liq(w, nx, y, bnum);
                                rc = tr_liquid_add_water(sim, nx, y);
                                if (rc != TR_TICK_OK) return rc;
                            } else {
                                num3++;
                            }
                        }
                        for (n = 0; n < 6; n++) {
                            int32_t nx = x + ox[n];
                            if (wu_liq(w, nx, y) != bnum || wu_liq(w, x, y) != bnum) {
                                rc = tr_liquid_add_water(sim, nx, y);
                                if (rc != TR_TICK_OK) return rc;
                            }
                        }
                        if (num3 != 6 || wu_liq(w, x, y - 1) <= 0)
                            wu_set_liq(w, x, y, bnum);
                    }
                } else {
                    int n4 = 0;
                    const int ox[4] = { -1, 1, -2, 2 };
                    int n;
                    num = (float)(wu_liq(w, x - 1, y) + wu_liq(w, x + 1, y)
                        + wu_liq(w, x - 2, y) + wu_liq(w, x + 2, y)
                        + wu_liq(w, x, y) + num2);
                    num = nearbyintf(num / 5.f);
                    bnum = round_u8(num);
                    for (n = 0; n < 4; n++) {
                        int32_t nx = x + ox[n];
                        wu_set_liq_type(w, nx, y, stype);
                        if (wu_liq(w, nx, y) != bnum) {
                            wu_set_liq(w, nx, y, bnum);
                            rc = tr_liquid_add_water(sim, nx, y);
                            if (rc != TR_TICK_OK) return rc;
                        } else {
                            n4++;
                        }
                    }
                    for (n = 0; n < 4; n++) {
                        int32_t nx = x + ox[n];
                        if (wu_liq(w, nx, y) != bnum || wu_liq(w, x, y) != bnum) {
                            rc = tr_liquid_add_water(sim, nx, y);
                            if (rc != TR_TICK_OK) return rc;
                        }
                    }
                    if (n4 != 4 || wu_liq(w, x, y - 1) <= 0)
                        wu_set_liq(w, x, y, bnum);
                }
            } else if (flag4) {
                num = (float)(wu_liq(w, x - 1, y) + wu_liq(w, x + 1, y)
                    + wu_liq(w, x - 2, y) + wu_liq(w, x, y) + num2);
                num = nearbyintf(num / 4.f);
                bnum = round_u8(num);
                wu_set_liq_type(w, x - 1, y, stype);
                if (wu_liq(w, x - 1, y) != bnum || wu_liq(w, x, y) != bnum) {
                    wu_set_liq(w, x - 1, y, bnum);
                    rc = tr_liquid_add_water(sim, x - 1, y);
                    if (rc != TR_TICK_OK) return rc;
                }
                wu_set_liq_type(w, x + 1, y, stype);
                if (wu_liq(w, x + 1, y) != bnum || wu_liq(w, x, y) != bnum) {
                    wu_set_liq(w, x + 1, y, bnum);
                    rc = tr_liquid_add_water(sim, x + 1, y);
                    if (rc != TR_TICK_OK) return rc;
                }
                wu_set_liq_type(w, x - 2, y, stype);
                if (wu_liq(w, x - 2, y) != bnum || wu_liq(w, x, y) != bnum) {
                    wu_set_liq(w, x - 2, y, bnum);
                    rc = tr_liquid_add_water(sim, x - 2, y);
                    if (rc != TR_TICK_OK) return rc;
                }
                wu_set_liq(w, x, y, bnum);
            } else if (flag5) {
                num = (float)(wu_liq(w, x - 1, y) + wu_liq(w, x + 1, y)
                    + wu_liq(w, x + 2, y) + wu_liq(w, x, y) + num2);
                num = nearbyintf(num / 4.f);
                bnum = round_u8(num);
                wu_set_liq_type(w, x - 1, y, stype);
                if (wu_liq(w, x - 1, y) != bnum || wu_liq(w, x, y) != bnum) {
                    wu_set_liq(w, x - 1, y, bnum);
                    rc = tr_liquid_add_water(sim, x - 1, y);
                    if (rc != TR_TICK_OK) return rc;
                }
                wu_set_liq_type(w, x + 1, y, stype);
                if (wu_liq(w, x + 1, y) != bnum || wu_liq(w, x, y) != bnum) {
                    wu_set_liq(w, x + 1, y, bnum);
                    rc = tr_liquid_add_water(sim, x + 1, y);
                    if (rc != TR_TICK_OK) return rc;
                }
                wu_set_liq_type(w, x + 2, y, stype);
                if (wu_liq(w, x + 2, y) != bnum || wu_liq(w, x, y) != bnum) {
                    wu_set_liq(w, x + 2, y, bnum);
                    rc = tr_liquid_add_water(sim, x + 2, y);
                    if (rc != TR_TICK_OK) return rc;
                }
                wu_set_liq(w, x, y, bnum);
            } else {
                num = (float)(wu_liq(w, x - 1, y) + wu_liq(w, x + 1, y)
                    + wu_liq(w, x, y) + num2);
                num = nearbyintf(num / 3.f);
                if (num == 254.f && wu_gen(sim, 30, 685u) == 0)
                    num = 255.f;
                bnum = round_u8(num);
                wu_set_liq_type(w, x - 1, y, stype);
                if (wu_liq(w, x - 1, y) != bnum) {
                    wu_set_liq(w, x - 1, y, bnum);
                    rc = tr_liquid_add_water(sim, x - 1, y);
                    if (rc != TR_TICK_OK) return rc;
                }
                wu_set_liq_type(w, x + 1, y, stype);
                if (wu_liq(w, x + 1, y) != bnum) {
                    wu_set_liq(w, x + 1, y, bnum);
                    rc = tr_liquid_add_water(sim, x + 1, y);
                    if (rc != TR_TICK_OK) return rc;
                }
                wu_set_liq(w, x, y, bnum);
            }
        } else if (flag2) {
            num = (float)(wu_liq(w, x - 1, y) + wu_liq(w, x, y) + num2);
            num = nearbyintf(num / 2.f);
            bnum = round_u8(num);
            if (wu_liq(w, x - 1, y) != bnum)
                wu_set_liq(w, x - 1, y, bnum);
            wu_set_liq_type(w, x - 1, y, stype);
            if (wu_liq(w, x, y) != bnum || wu_liq(w, x - 1, y) != bnum) {
                rc = tr_liquid_add_water(sim, x - 1, y);
                if (rc != TR_TICK_OK) return rc;
            }
            wu_set_liq(w, x, y, bnum);
        } else if (flag3) {
            num = (float)(wu_liq(w, x + 1, y) + wu_liq(w, x, y) + num2);
            num = nearbyintf(num / 2.f);
            bnum = round_u8(num);
            if (wu_liq(w, x + 1, y) != bnum)
                wu_set_liq(w, x + 1, y, bnum);
            wu_set_liq_type(w, x + 1, y, stype);
            if (wu_liq(w, x, y) != bnum || wu_liq(w, x + 1, y) != bnum) {
                rc = tr_liquid_add_water(sim, x + 1, y);
                if (rc != TR_TICK_OK) return rc;
            }
            wu_set_liq(w, x, y, bnum);
        }
    }
    if (wu_liq(w, x, y) != liquid) {
        if (wu_liq(w, x, y) == 254 && liquid == 255) {
            kill++;
            if (wu_work_bool(sim, TR_WU_FLD_QUICK_SETTLE))
                wu_set_liq(w, x, y, 255);
        } else {
            rc = tr_liquid_add_water(sim, x, y - 1);
            if (rc != TR_TICK_OK) return rc;
            kill = 0;
        }
    } else {
        kill++;
    }
    wu_set_liq_field(obj, TR_WU_LIQ_KILL, kill);
    return TR_TICK_OK;
}

int tr_liquid_del_water(tr_tick_sim_t *sim, int32_t l)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *last;
    tr_world_t *w;
    int32_t x, y, num;
    uint8_t here;
    if (!sim) return TR_TICK_ERR_ARG;
    obj = wu_liq_obj(sim, l);
    if (!obj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "DelWater slot %d", l);
    x = wu_liq_field(obj, TR_WU_LIQ_X);
    y = wu_liq_field(obj, TR_WU_LIQ_Y);
    w = wu_w(sim);
    here = wu_liq(w, x, y);
    if (here < 2) {
        wu_set_liq(w, x, y, 0);
        if (wu_liq(w, x - 1, y) < 2) wu_set_liq(w, x - 1, y, 0);
        else {
            int rc = tr_liquid_add_water(sim, x - 1, y);
            if (rc != TR_TICK_OK) return rc;
        }
        if (wu_liq(w, x + 1, y) < 2) wu_set_liq(w, x + 1, y, 0);
        else {
            int rc = tr_liquid_add_water(sim, x + 1, y);
            if (rc != TR_TICK_OK) return rc;
        }
    } else if (here < 20) {
        int left_open = wu_liq(w, x - 1, y) < here
            && (!wu_nactive(w, x - 1, y) || !wu_solid(sim, wu_type(w, x - 1, y))
                || wu_solid_top(sim, wu_type(w, x - 1, y)));
        int right_open = wu_liq(w, x + 1, y) < here
            && (!wu_nactive(w, x + 1, y) || !wu_solid(sim, wu_type(w, x + 1, y))
                || wu_solid_top(sim, wu_type(w, x + 1, y)));
        int down_open = wu_liq(w, x, y + 1) < 255
            && (!wu_nactive(w, x, y + 1) || !wu_solid(sim, wu_type(w, x, y + 1))
                || wu_solid_top(sim, wu_type(w, x, y + 1)));
        if (left_open || right_open || down_open)
            wu_set_liq(w, x, y, 0);
    } else {
        int down_open = wu_liq(w, x, y + 1) < 255
            && (!wu_nactive(w, x, y + 1) || !wu_solid(sim, wu_type(w, x, y + 1))
                || wu_solid_top(sim, wu_type(w, x, y + 1)))
            && !wu_work_bool(sim, TR_WU_FLD_STUCK)
            && (!wu_nactive(w, x, y) || !wu_solid(sim, wu_type(w, x, y))
                || wu_solid_top(sim, wu_type(w, x, y)));
        if (down_open) {
            wu_set_liq_field(obj, TR_WU_LIQ_KILL, 0);
            return TR_TICK_OK;
        }
    }
    if (wu_liq(w, x, y) < 250 && wu_liq(w, x, y - 1) > 0) {
        int rc = tr_liquid_add_water(sim, x, y - 1);
        if (rc != TR_TICK_OK) return rc;
    }
    if (wu_liq(w, x, y) == 0)
        wu_set_liq_type(w, x, y, 0);
    else {
        uint8_t here2 = wu_liq(w, x, y);
        uint8_t right = wu_liq(w, x + 1, y);
        uint8_t left = wu_liq(w, x - 1, y);
        int rc;
        /* Liquid.cs:1220-1224. Re-queue neighbors that still need to settle. */
        if (right > 0 && right < 250
            && (!wu_nactive(w, x + 1, y) || !wu_solid(sim, wu_type(w, x + 1, y))
                || wu_solid_top(sim, wu_type(w, x + 1, y)))
            && here2 != right) {
            rc = tr_liquid_add_water(sim, x + 1, y);
            if (rc != TR_TICK_OK) return rc;
        }
        if (left > 0 && left < 250
            && (!wu_nactive(w, x - 1, y) || !wu_solid(sim, wu_type(w, x - 1, y))
                || wu_solid_top(sim, wu_type(w, x - 1, y)))
            && here2 != left) {
            rc = tr_liquid_add_water(sim, x - 1, y);
            if (rc != TR_TICK_OK) return rc;
        }
        if (wu_lava(w, x, y)) {
            int32_t ii, jj;
            /* Liquid.LavaCheck Liquid.cs:1160. generatingWorld is false. */
            rc = tr_liquid_liquid_check(sim, x, y, 1);
            if (rc != TR_TICK_OK) return rc;
            for (ii = x - 1; ii <= x + 1; ii++) {
                for (jj = y - 1; jj <= y + 1; jj++) {
                    uint16_t t5;
                    if (!wu_active(w, ii, jj))
                        continue;
                    t5 = wu_type(w, ii, jj);
                    if (t5 == 2 || t5 == 23 || t5 == 109 || t5 == 199
                        || t5 == 477 || t5 == 492) {
                        wu_set_type(w, ii, jj, 0);
                        rc = tr_tick_square_tile_frame(sim, ii, jj);
                        if (rc != TR_TICK_OK) return rc;
                    } else if (t5 == 60 || t5 == 70 || t5 == 661 || t5 == 662) {
                        wu_set_type(w, ii, jj, 59);
                        rc = tr_tick_square_tile_frame(sim, ii, jj);
                        if (rc != TR_TICK_OK) return rc;
                    }
                }
            }
        } else if (wu_honey(w, x, y)) {
            rc = tr_liquid_liquid_check(sim, x, y, 2);
            if (rc != TR_TICK_OK) return rc;
        } else if (wu_shimmer(w, x, y)) {
            rc = tr_liquid_liquid_check(sim, x, y, 3);
            if (rc != TR_TICK_OK) return rc;
        }
    }
    num = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID);
    num--;
    wu_set_checking(w, x, y, 0);
    last = wu_liq_obj(sim, num);
    if (!last)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "DelWater last");
    wu_set_liq_field(obj, TR_WU_LIQ_X, wu_liq_field(last, TR_WU_LIQ_X));
    wu_set_liq_field(obj, TR_WU_LIQ_Y, wu_liq_field(last, TR_WU_LIQ_Y));
    wu_set_liq_field(obj, TR_WU_LIQ_KILL, wu_liq_field(last, TR_WU_LIQ_KILL));
    if (wu_set_work_i32(sim, TR_WU_FLD_NUM_LIQUID, num) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "DelWater numLiquid");
    if (wu_alch(sim, wu_type(w, x, y)))
        return tr_tick_check_alch(sim, x, y);
    if (wu_type(w, x, y) == 518) {
        /* Liquid.cs:1268. CheckLilyPad or SquareTileFrame. */
        if (wu_work_bool(sim, TR_WU_FLD_QUICK_FALL)
            || !(wu_liq(w, x, y + 1) < 255 || wu_liq(w, x, y - 1) > 0))
            return tr_tick_check_lily_pad(sim, x, y);
        return tr_tick_square_tile_frame(sim, x, y);
    }
    (void)round_u8;
    return TR_TICK_OK;
}

int tr_liquid_update_liquid(tr_tick_sim_t *sim)
{
    int32_t num = 8;
    int32_t cycles, cur, wet, num_liquid;
    int32_t num4, num5, num6;
    int quick;
    int32_t m;
    int rc;
    if (!work_ok(sim))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "liquid work section missing");
    /* Liquid.tilesIgnoreWater Liquid.cs 45-50 (inlined above). */
    tiles_ignore_water(sim, 1);
    if (sim->world.net_mode == 2)
        return WU_UNIMP_LIQ(sim, 765, "UpdateLiquid netMode 2");
    if (!sim->world.world_gen_gen) {
        if (!wu_work_bool(sim, TR_WU_FLD_PANIC_MODE)) {
            if ((double)wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER) >= 45000.0) {
                int32_t pc = wu_work_i32(sim, TR_WU_FLD_PANIC_COUNTER) + 1;
                wu_set_work_i32(sim, TR_WU_FLD_PANIC_COUNTER, pc);
                if (pc > 3600) {
                    rc = start_panic(sim);
                    if (rc != TR_TICK_OK) return rc;
                }
            } else {
                wu_set_work_i32(sim, TR_WU_FLD_PANIC_COUNTER, 0);
            }
        }
        if (wu_work_bool(sim, TR_WU_FLD_PANIC_MODE)) {
            /* Liquid.cs 793-818: settle five rows a tick, then WaterCheck.
             * netMode 2 already failed closed above. */
            int32_t num3 = 0;
            while (wu_work_i32(sim, TR_WU_FLD_PANIC_Y) >= 3 && num3 < 5) {
                int32_t py = wu_work_i32(sim, TR_WU_FLD_PANIC_Y);
                num3++;
                rc = quick_water(sim, py, py);
                if (rc != TR_TICK_OK) return rc;
                py--;
                wu_set_work_i32(sim, TR_WU_FLD_PANIC_Y, py);
                if (py >= 3)
                    continue;
                wu_set_work_i32(sim, TR_WU_FLD_PANIC_COUNTER, 0);
                wu_set_work_bool(sim, TR_WU_FLD_PANIC_MODE, 0);
                rc = water_check(sim);
                if (rc != TR_TICK_OK) return rc;
            }
            return TR_TICK_OK;
        }
    }
    quick = wu_work_bool(sim, TR_WU_FLD_QUICK_SETTLE);
    if (sim->world.setting_use_reduced_max_liquids
        && wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID) > 2000)
        quick = 1;
    wu_set_work_bool(sim, TR_WU_FLD_QUICK_FALL, quick);
    wet = wu_work_i32(sim, TR_WU_FLD_WET_COUNTER) + 1;
    wu_set_work_i32(sim, TR_WU_FLD_WET_COUNTER, wet);
    cycles = wu_work_i32(sim, TR_WU_FLD_CYCLES);
    cur = wu_work_i32(sim, TR_WU_FLD_CUR_MAX);
    num_liquid = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID);
    num4 = cur / cycles;
    num5 = num4 * (wet - 1);
    num6 = num4 * wet;
    if (wet == cycles) num6 = num_liquid;
    if (num6 > num_liquid) {
        num6 = num_liquid;
        wu_set_work_i32(sim, TR_WU_FLD_WET_COUNTER, cycles);
        wet = cycles;
    }
    if (wu_work_bool(sim, TR_WU_FLD_QUICK_FALL)) {
        for (m = num5; m < num6; m++) {
            tr_ck_value_t *obj = wu_liq_obj(sim, m);
            int32_t lx, ly;
            if (!obj)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "liquid[%d]", m);
            wu_set_liq_field(obj, TR_WU_LIQ_DELAY, 10);
            rc = tr_liquid_update(sim, m);
            if (rc != TR_TICK_OK) return rc;
            lx = wu_liq_field(obj, TR_WU_LIQ_X);
            ly = wu_liq_field(obj, TR_WU_LIQ_Y);
            wu_set_skip(wu_w(sim), lx, ly, 0);
        }
    } else {
        for (m = num5; m < num6; m++) {
            tr_ck_value_t *obj = wu_liq_obj(sim, m);
            int32_t lx, ly;
            if (!obj)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "liquid[%d]", m);
            lx = wu_liq_field(obj, TR_WU_LIQ_X);
            ly = wu_liq_field(obj, TR_WU_LIQ_Y);
            if (!wu_skip_liq(wu_w(sim), lx, ly)) {
                rc = tr_liquid_update(sim, m);
                if (rc != TR_TICK_OK) return rc;
            } else {
                wu_set_skip(wu_w(sim), lx, ly, 0);
            }
        }
    }
    wet = wu_work_i32(sim, TR_WU_FLD_WET_COUNTER);
    if (wet >= cycles) {
        wu_set_work_i32(sim, TR_WU_FLD_WET_COUNTER, 0);
        num_liquid = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID);
        for (m = num_liquid - 1; m >= 0; m--) {
            tr_ck_value_t *obj = wu_liq_obj(sim, m);
            int32_t lx, ly, k;
            if (!obj)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "liquid[%d]", m);
            k = wu_liq_field(obj, TR_WU_LIQ_KILL);
            if (k >= num) {
                lx = wu_liq_field(obj, TR_WU_LIQ_X);
                ly = wu_liq_field(obj, TR_WU_LIQ_Y);
                if (wu_liq(wu_w(sim), lx, ly) == 254)
                    wu_set_liq(wu_w(sim), lx, ly, 255);
                rc = tr_liquid_del_water(sim, m);
                if (rc != TR_TICK_OK) return rc;
            }
        }
        {
            int32_t nbuf = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER);
            int32_t n8 = wu_work_i32(sim, TR_WU_FLD_CUR_MAX)
                - (wu_work_i32(sim, TR_WU_FLD_CUR_MAX)
                   - wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID));
            if (n8 > nbuf) n8 = nbuf;
            /* Liquid.cs 874-878: re-queue from the front of the buffer. */
            for (m = 0; m < n8; m++) {
                tr_ck_value_t *b0 = wu_lbuf_obj(sim, 0);
                tr_ck_value_t *bl;
                int32_t bx, by, nb;
                if (!b0 || wu_lbuf_get_xy(b0, &bx, &by) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "liquidBuffer[0]");
                wu_set_checking(wu_w(sim), bx, by, 0);
                rc = tr_liquid_add_water(sim, bx, by);
                if (rc != TR_TICK_OK) return rc;
                /* LiquidBuffer.DelBuffer(0). LiquidBuffer.cs 19-24. */
                nb = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER) - 1;
                wu_set_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER, nb);
                bl = wu_lbuf_obj(sim, nb);
                if (!bl || wu_lbuf_get_xy(bl, &bx, &by) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "liquidBuffer[%d]", nb);
                b0 = wu_lbuf_obj(sim, 0);
                if (wu_lbuf_set_xy(b0, bx, by) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "liquidBuffer[0] store");
            }
        }
        num_liquid = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID);
        {
            int32_t stuck_amt = wu_work_i32(sim, TR_WU_FLD_STUCK_AMOUNT);
            if (num_liquid > 0 && num_liquid > stuck_amt - 50 && num_liquid < stuck_amt + 50) {
                int32_t sc = wu_work_i32(sim, TR_WU_FLD_STUCK_COUNT) + 1;
                wu_set_work_i32(sim, TR_WU_FLD_STUCK_COUNT, sc);
                if (sc >= 10000) {
                    /* Liquid.cs 884-891. */
                    int32_t n10;
                    wu_set_work_bool(sim, TR_WU_FLD_STUCK, 1);
                    for (n10 = num_liquid - 1; n10 >= 0; n10--) {
                        rc = tr_liquid_del_water(sim, n10);
                        if (rc != TR_TICK_OK) return rc;
                    }
                    wu_set_work_bool(sim, TR_WU_FLD_STUCK, 0);
                    wu_set_work_i32(sim, TR_WU_FLD_STUCK_COUNT, 0);
                }
            } else {
                wu_set_work_i32(sim, TR_WU_FLD_STUCK_COUNT, 0);
                wu_set_work_i32(sim, TR_WU_FLD_STUCK_AMOUNT, num_liquid);
            }
        }
    }
    tiles_ignore_water(sim, 0);
    return TR_TICK_OK;
}
