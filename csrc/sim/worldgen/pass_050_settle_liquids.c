/* Settle Liquids worldgen pass (pass 50).
 *
 * WorldGen.cs 9685-9733: GenPass "Settle Liquids"
 * WorldGen.cs 59563-59618: WorldGen.WaterCheck
 * Liquid.cs 45-58: tilesIgnoreWater / worldGenTilesIgnoreWater
 * Liquid.cs 324-747: Liquid.Update
 * Liquid.cs 763-906: Liquid.UpdateLiquid
 * Liquid.cs 1183-1276: Liquid.DelWater
 * LiquidBuffer.cs 20-24: LiquidBuffer.DelBuffer
 *
 * QuickWater, LavaCheck, HoneyCheck, and ShimmerCheck live in
 * underworld_helpers.c. AddWater is tr_worldgen_add_water.
 */

#include "terraria/worldgen_pass_050_settle_liquids.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_underworld_helpers.h"

enum {
    SITE_LIQ_AVG3 = 50030,
    TR_LIQ_WATER = 0,
    TR_LIQ_LAVA = 1,
    TR_LIQ_HONEY = 2,
    TR_LIQ_SHIMMER = 3
};

static int32_t max_x(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.max_tiles_x > 0)
        return sim->identity.max_tiles_x;
    return sim->world->width;
}

static int32_t max_y(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.max_tiles_y > 0)
        return sim->identity.max_tiles_y;
    return sim->world->height;
}

static int require_pass(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len < 547 || sim->tile_solid_top_len < 547)
        return TR_WG_ERR_INVAL;
    if (sim->liquids == NULL || sim->liquid_buffer == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->identity.remix
        || sim->identity.dont_starve || sim->identity.not_the_bees
        || sim->identity.no_traps || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static void world_gen_tiles_ignore_water(tr_worldgen_sim_t *sim, int ignore)
{
    /* Liquid.cs 52-58. */
    uint8_t v = ignore ? 0 : 1;

    sim->tile_solid[10] = v;
    sim->tile_solid[192] = v;
    sim->tile_solid[191] = v;
    sim->tile_solid[190] = v;
}

static void tiles_ignore_water(tr_worldgen_sim_t *sim, int ignore)
{
    /* Liquid.cs 45-50. */
    uint8_t v = ignore ? 0 : 1;

    sim->tile_solid[138] = v;
    sim->tile_solid[484] = v;
    sim->tile_solid[546] = v;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    return active_at(w, id) && (w->state[id].bits & TR_STATE_ACTUATED) == 0;
}

static int liq_type(const tr_world_t *w, size_t id)
{
    return (int)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
}

static void set_liq_type(tr_world_t *w, size_t id, int t)
{
    w->liquid[id].flags = (uint8_t)((w->liquid[id].flags
                                     & (uint8_t)~TR_LIQUID_TYPE_MASK)
                                    | (uint8_t)(t & (int)TR_LIQUID_TYPE_MASK));
}

static int runtime_solid(const tr_worldgen_sim_t *sim, int32_t type)
{
    int s;

    s = tr_worldgen_tile_solid(sim, type);
    if (s < 0)
        return tr_worldgen_tbl_solid(type);
    return s;
}

static int runtime_solid_top(const tr_worldgen_sim_t *sim, int32_t type)
{
    if (type >= 0 && type < sim->tile_solid_top_len)
        return sim->tile_solid_top[type] != 0;
    return tr_worldgen_tbl_solid_top(type);
}

/* nactive && solid && !solidTop: liquid cannot occupy / flow through. */
static int blocked_cell(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int32_t type;

    if (!in_array(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    if (!nactive_at(w, id))
        return 0;
    type = (int32_t)w->tile_type[id];
    return runtime_solid(sim, type) && !runtime_solid_top(sim, type);
}

static int flowable_cell(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    return !blocked_cell(sim, x, y);
}

static uint8_t round_u8(float v)
{
    float r = nearbyintf(v);
    int32_t i = tr_f32_to_i32(r);

    if (i < 0)
        return 0;
    if (i > 255)
        return 255;
    return (uint8_t)i;
}

static int style_in(int style, const int *list, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        if (style == list[i])
            return 1;
    }
    return 0;
}

/*
 * TileObjectData.CheckLavaDeath / CheckWaterDeath (ObjectData.cs 4946-4961).
 * Terrain (no TOD) uses Main.tileLavaDeath / tileWaterDeath. Furniture uses
 * the TOD LavaDeath/WaterDeath bit, including hell/obsidian immune styles.
 * Unknown frame-important types fail closed.
 */
static int tod_liquid_death(const tr_world_t *w, size_t id, int lava)
{
    int32_t type = (int32_t)w->tile_type[id];
    int16_t fx = w->state[id].frame_x;
    int16_t fy = w->state[id].frame_y;
    int style = 0;
    int base_die;
    const int *immune = NULL;
    int nimm = 0;
    static const int imm_door[] = { 19, 48 };
    static const int imm_chand[] = { 32, 48 };
    static const int imm_torch[] = { 8, 11, 17 };
    static const int imm_platform[] = { 13, 43, 47 };

    if (!active_at(w, id))
        return 0;
    if (!tr_worldgen_tbl_frame_important(type)) {
        if (lava)
            return tr_tile_sets_main_tile_lava_death(type);
        return tr_tile_sets_main_tile_water_death(type);
    }
    base_die = lava ? 1 : 0;
    switch (type) {
    case 4:
        style = (int)fx / 22;
        if (style < 0)
            style = 0;
        immune = imm_torch;
        nimm = 3;
        base_die = 1;
        break;
    case 10:
    case 11:
        style = (int)fy / 54 + (int)fx / 54 * 36;
        immune = imm_door;
        nimm = 2;
        break;
    case 19:
        /* ObjectData.cs 1905-1914: LavaDeath true except styles 13/43/47.
         * StyleMultiplier 27: each sprite row is one material style. */
        style = (int)fy / 18;
        if (style < 0)
            style = 0;
        immune = imm_platform;
        nimm = 3;
        base_die = lava ? 1 : 0;
        break;
    case 82:
    case 83:
    case 84:
        /* StyleAlch LavaDeath true. Fireblossom subtile 5 is LavaDeath false
         * for immature 82 (ObjectData.cs 4581-4583). Grown 83 and blooming 84
         * still die in lava under WaterCheck. */
        style = (int)fx / 18;
        if (style == 5 && type == 82)
            return 0;
        return lava ? 1 : 0;
    case 14:
    case 15:
    case 18:
        /* Hell houses place obsidian styles; TOD LavaDeath is false for those. */
        return 0;
    case 34: {
        int num = (int)fx / 18;
        int num4 = 0;
        int num2;
        int num7 = 0;
        int num6;

        while (num >= 3) {
            num4++;
            num -= 3;
        }
        num6 = 18 * 3 * num4;
        num2 = (int)fy / 18;
        while (num2 >= 3) {
            num7++;
            num2 -= 3;
        }
        if (num6 >= 108)
            num7 += 37 * (num6 / 108);
        style = num7;
        immune = imm_chand;
        nimm = 2;
        base_die = lava ? 1 : 0;
        break;
    }
    case 42:
        /* ObjectData.cs 2330-2344: Style1x2Top LavaDeath true, addSubTile(32, 48)
         * LavaDeath false, plus addAlternate(0) platform hang. CheckLavaDeath(Tile)
         * uses GetTileData (TileObjectData.cs 5005-5060): StyleMultiplier 1 makes
         * num6 always 0, so it returns the Style=0 alternate (LavaDeath true,
         * CopyFrom shares _alternates) after the subtile lookup. addSubTile(32, 48)
         * is not visible to WaterCheck. WaterDeath stays false. */
        return lava ? 1 : 0;
    case 86:
        /* Style3x2 LavaDeath true (TileObjectData.cs 2736, addTile(86) at 2811-2812).
         * Piano has no lava-immune subtile; hell furniture 87-90 stay immune below. */
        return lava ? 1 : 0;
    case 87:
    case 88:
    case 89:
    case 90:
        return 0;
    case 91:
        style = (int)fx / 18;
        base_die = lava ? 1 : 0;
        nimm = 0;
        break;
    case 93:
    case 100:
    case 101:
    case 104:
        return 0;
    case 105:
        /* Style2xX LavaDeath stays false (ObjectData.cs 1566, 2672, 2831). */
        return 0;
    case 3:
    case 5:
    case 24:
    case 61:
    case 62:
    case 71:
    case 72:
    case 73:
    case 74:
    case 80:
    case 110:
    case 113:
    case 184:
    case 201:
    case 233:
    case 236:
    case 238:
    case 323:
    case 637:
        /* No TOD: ObjectData CheckLavaDeath falls back to Main.tileLavaDeath.
         * Trees 5 (Main.cs 7355), jungle vines 62 (7389), mushroom stem 72
         * (7393), cactus 80 (7397), palm 323 (7508). WaterCheck on medium
         * pass 98 KillTile-traces type 5; the default arm treated unknown
         * frame-important tiles as lava-immune. */
        if (lava)
            return tr_tile_sets_main_tile_lava_death(type);
        return tr_tile_sets_main_tile_water_death(type);
    case 28:
        if (lava)
            return tr_tile_sets_main_tile_lava_death(type);
        return tr_tile_sets_main_tile_water_death(type);
    case 653:
        /* Style2x2 LavaDeath true (ObjectData.cs 3523-3527). */
        return lava ? 1 : 0;
    case 227:
        /* StyleDye LavaDeath true (ObjectData.cs 1969, 2004). */
        return lava ? 1 : 0;
    case 444:
        /* ObjectData.cs 3540-3545: Style2x2 LavaDeath stays true. */
        return lava ? 1 : 0;
    case 484:
        return 1;
    case 485:
        return lava ? 1 : 0;
    case 16:
    case 29:
    case 103:
    case 462:
        /* ObjectData.cs 2600-2626: Style2x1 LavaDeath true, inherited by
         * anvil 16, piggy bank 29, bowl 103, and 462. 134/443 set LavaDeath
         * false after CopyFrom. */
        return lava ? 1 : 0;
    case 12:
    case 639:
    case 665:
        /* ObjectData.cs 3938-3943 CopyFrom Style2x2; Style2x2 LavaDeath true
         * at 3388. WaterCheck CheckLavaDeath(Tile) therefore kills life
         * crystals in lava. The default arm treated unknown TOD as immune. */
        return lava ? 1 : 0;
    case 240:
    case 241:
    case 242:
    case 245:
    case 246:
    case 440:
        /* ObjectData.cs 4617-4681: Style3x3Wall LavaDeath true, inherited by
         * wall paintings 240 (3x3), 241 (4x3), 242 (6x4), 245 (2x3), 246
         * (3x2), and 440. WaterDeath stays false. 334/471 set LavaDeath
         * false after CopyFrom and stay in the default immune arm. */
        return lava ? 1 : 0;
    default:
        /* Frame-important TOD types not listed: hell/obsidian furniture is
         * lava-immune. Killing via Main.tileLavaDeath is wrong. */
        return 0;
    }
    if (nimm > 0 && immune != NULL && style_in(style, immune, nimm))
        return 0;
    return base_die;
}

static int water_check(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 59563-59618. */
    tr_world_t *w = sim->world;
    int32_t mx = max_x(sim);
    int32_t my = max_y(sim);
    int32_t i;
    int32_t num;
    int rc;

    tiles_ignore_water(sim, 1);
    sim->liquid.num_liquid = 0;
    sim->num_liquid_buffer = 0;
    for (i = 1; i < mx - 1; i++) {
        for (num = my - 2; num > 0; num--) {
            size_t id = tr_tile_id(w, i, num);
            uint8_t liq;

            w->liquid[id].flags = (uint8_t)(w->liquid[id].flags
                                            & (uint8_t)~TR_LIQUID_CHECKING);
            liq = w->liquid[id].amount;
            if (liq > 0 && nactive_at(w, id)
                && runtime_solid(sim, (int32_t)w->tile_type[id])
                && !runtime_solid_top(sim, (int32_t)w->tile_type[id])) {
                w->liquid[id].amount = 0;
            } else if (liq > 0) {
                size_t id2;
                size_t id3;
                size_t id4;

                if (active_at(w, id)) {
                    int death;

                    death = tod_liquid_death(w, id,
                                             liq_type(w, id) == TR_LIQ_LAVA);
                    if (death < 0)
                        return TR_WG_ERR_UNIMPLEMENTED;
                    if (death) {
                        rc = tr_worldgen_kill_tile_basic(sim, i, num);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
                id2 = tr_tile_id(w, i, num + 1);
                if (flowable_cell(sim, i, num + 1)
                    && w->liquid[id2].amount < 255) {
                    if (w->liquid[id2].amount > 250)
                        w->liquid[id2].amount = 255;
                    else {
                        rc = tr_worldgen_add_water(sim, i, num);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
                id3 = tr_tile_id(w, i - 1, num);
                id4 = tr_tile_id(w, i + 1, num);
                if (flowable_cell(sim, i - 1, num)
                    && w->liquid[id3].amount != w->liquid[id].amount) {
                    rc = tr_worldgen_add_water(sim, i, num);
                    if (rc != TR_WG_OK)
                        return rc;
                } else if (flowable_cell(sim, i + 1, num)
                           && w->liquid[id4].amount != w->liquid[id].amount) {
                    rc = tr_worldgen_add_water(sim, i, num);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                if (liq_type(w, id) == TR_LIQ_LAVA) {
                    size_t id_up = tr_tile_id(w, i, num - 1);

                    if (w->liquid[id3].amount > 0
                        && liq_type(w, id3) != TR_LIQ_LAVA) {
                        rc = tr_worldgen_add_water(sim, i, num);
                        if (rc != TR_WG_OK)
                            return rc;
                    } else if (w->liquid[id4].amount > 0
                               && liq_type(w, id4) != TR_LIQ_LAVA) {
                        rc = tr_worldgen_add_water(sim, i, num);
                        if (rc != TR_WG_OK)
                            return rc;
                    } else if (w->liquid[id_up].amount > 0
                               && liq_type(w, id_up) != TR_LIQ_LAVA) {
                        rc = tr_worldgen_add_water(sim, i, num);
                        if (rc != TR_WG_OK)
                            return rc;
                    } else if (w->liquid[id2].amount > 0
                               && liq_type(w, id2) != TR_LIQ_LAVA) {
                        rc = tr_worldgen_add_water(sim, i, num);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }
        }
    }
    tiles_ignore_water(sim, 0);
    return TR_WG_OK;
}

static int add_if_type(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int want)
{
    size_t id;

    if (!in_array(sim->world, x, y))
        return TR_WG_OK;
    id = tr_tile_id(sim->world, x, y);
    if (liq_type(sim->world, id) != want)
        return TR_WG_OK;
    return tr_worldgen_add_water(sim, x, y);
}

static int add_neighbors_of_type(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                 int want)
{
    int rc;

    rc = add_if_type(sim, x - 1, y, want);
    if (rc != TR_WG_OK)
        return rc;
    rc = add_if_type(sim, x + 1, y, want);
    if (rc != TR_WG_OK)
        return rc;
    rc = add_if_type(sim, x, y - 1, want);
    if (rc != TR_WG_OK)
        return rc;
    return add_if_type(sim, x, y + 1, want);
}

static int liquid_update(tr_worldgen_sim_t *sim, int32_t slot)
{
    /* Liquid.cs 324-747. */
    tr_world_t *w = sim->world;
    tr_worldgen_liquid_t *liq = &sim->liquids[slot];
    int32_t x = liq->x;
    int32_t y = liq->y;
    int32_t mx = max_x(sim);
    int32_t my = max_y(sim);
    size_t id5;
    uint8_t liquid;
    uint8_t stype;
    int quick;
    int rc;

    if (x < 5 || x >= mx - 5 || y < 5 || y >= my - 5) {
        liq->kill = 999;
        return TR_WG_OK;
    }
    if (sim->tile_solid_len > 379)
        sim->tile_solid[379] = 1;
    id5 = tr_tile_id(w, x, y);
    if (nactive_at(w, id5) && runtime_solid(sim, (int32_t)w->tile_type[id5])
        && !runtime_solid_top(sim, (int32_t)w->tile_type[id5])) {
        liq->kill = 999;
        return TR_WG_OK;
    }
    liquid = w->liquid[id5].amount;
    /* Keep `liquid` as the pre-evaporation amount for the final compare
     * (Liquid.cs 339 then 729). */
    if (y > my - 200 && liq_type(w, id5) == TR_LIQ_WATER && liquid > 0) {
        uint8_t b = 2;

        if (w->liquid[id5].amount < b)
            b = w->liquid[id5].amount;
        w->liquid[id5].amount = (uint8_t)(w->liquid[id5].amount - b);
    }
    if (w->liquid[id5].amount == 0) {
        liq->kill = 999;
        return TR_WG_OK;
    }
    quick = sim->liquid.quick_fall;
    if (liq_type(w, id5) == TR_LIQ_LAVA) {
        rc = tr_worldgen_underworld_lava_check(sim, x, y);
        if (rc != TR_WG_OK)
            return rc;
        if (!quick) {
            if (liq->delay < 5) {
                liq->delay++;
                return TR_WG_OK;
            }
            liq->delay = 0;
        }
    } else {
        rc = add_neighbors_of_type(sim, x, y, TR_LIQ_LAVA);
        if (rc != TR_WG_OK)
            return rc;
        if (liq_type(w, id5) == TR_LIQ_HONEY) {
            rc = tr_worldgen_underworld_honey_check(sim, x, y);
            if (rc != TR_WG_OK)
                return rc;
            if (!quick) {
                if (liq->delay < 10) {
                    liq->delay++;
                    return TR_WG_OK;
                }
                liq->delay = 0;
            }
        } else {
            rc = add_neighbors_of_type(sim, x, y, TR_LIQ_HONEY);
            if (rc != TR_WG_OK)
                return rc;
            if (liq_type(w, id5) == TR_LIQ_SHIMMER) {
                rc = tr_worldgen_underworld_shimmer_check(sim, x, y);
                if (rc != TR_WG_OK)
                    return rc;
            } else {
                rc = add_neighbors_of_type(sim, x, y, TR_LIQ_SHIMMER);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    stype = (uint8_t)liq_type(w, id5);
    {
        size_t id_down = tr_tile_id(w, x, y + 1);
        uint8_t below = w->liquid[id_down].amount;
        int btype = liq_type(w, id_down);

        if (flowable_cell(sim, x, y + 1)
            && (below <= 0 || btype == (int)stype) && below < 255) {
            int flag = 0;
            float num = (float)(255 - below);
            uint8_t here = w->liquid[id5].amount;

            if (num > (float)here)
                num = (float)here;
            if (num == 1.f && here == 255)
                flag = 1;
            if (!flag)
                w->liquid[id5].amount = (uint8_t)(here - (uint8_t)num);
            w->liquid[id_down].amount = (uint8_t)(below + (uint8_t)num);
            set_liq_type(w, id_down, (int)stype);
            rc = tr_worldgen_add_water(sim, x, y + 1);
            if (rc != TR_WG_OK)
                return rc;
            w->liquid[id_down].flags |= TR_LIQUID_SKIP;
            w->liquid[id5].flags |= TR_LIQUID_SKIP;
            if (sim->liquid.quick_settle && w->liquid[id5].amount > 250)
                w->liquid[id5].amount = 255;
            else if (!flag) {
                rc = tr_worldgen_add_water(sim, x - 1, y);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_worldgen_add_water(sim, x + 1, y);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    if (w->liquid[id5].amount > 0) {
        int flag2 = 1;
        int flag3 = 1;
        int flag4 = 1;
        int flag5 = 1;
        int32_t num2 = 0;
        float num;
        uint8_t bnum;
        size_t id_l = tr_tile_id(w, x - 1, y);
        size_t id_r = tr_tile_id(w, x + 1, y);
        size_t id_l2 = tr_tile_id(w, x - 2, y);
        size_t id_r2 = tr_tile_id(w, x + 2, y);

        if (blocked_cell(sim, x - 1, y))
            flag2 = 0;
        else if (w->liquid[id_l].amount > 0 && liq_type(w, id_l) != (int)stype)
            flag2 = 0;
        else if (blocked_cell(sim, x - 2, y))
            flag4 = 0;
        else if (w->liquid[id_l2].amount == 0)
            flag4 = 0;
        else if (w->liquid[id_l2].amount > 0
                 && liq_type(w, id_l2) != (int)stype)
            flag4 = 0;

        if (blocked_cell(sim, x + 1, y))
            flag3 = 0;
        else if (w->liquid[id_r].amount > 0 && liq_type(w, id_r) != (int)stype)
            flag3 = 0;
        else if (blocked_cell(sim, x + 2, y))
            flag5 = 0;
        else if (w->liquid[id_r2].amount == 0)
            flag5 = 0;
        else if (w->liquid[id_r2].amount > 0
                 && liq_type(w, id_r2) != (int)stype)
            flag5 = 0;

        if (w->liquid[id5].amount < 3)
            num2 = -1;
        if (w->liquid[id5].amount > 250) {
            flag4 = 0;
            flag5 = 0;
        }
        if (flag2 && flag3) {
            if (flag4 && flag5) {
                int flag6 = 1;
                int flag7 = 1;
                size_t id_l3 = tr_tile_id(w, x - 3, y);
                size_t id_r3 = tr_tile_id(w, x + 3, y);

                if (blocked_cell(sim, x - 3, y))
                    flag6 = 0;
                else if (w->liquid[id_l3].amount == 0)
                    flag6 = 0;
                else if (liq_type(w, id_l3) != (int)stype)
                    flag6 = 0;
                if (blocked_cell(sim, x + 3, y))
                    flag7 = 0;
                else if (w->liquid[id_r3].amount == 0)
                    flag7 = 0;
                else if (liq_type(w, id_r3) != (int)stype)
                    flag7 = 0;
                if (flag6 && flag7) {
                    const int ox[6] = { -1, 1, -2, 2, -3, 3 };
                    int n;
                    int num3 = 0;

                    num = (float)((int32_t)w->liquid[id_l].amount
                                  + (int32_t)w->liquid[id_r].amount
                                  + (int32_t)w->liquid[id_l2].amount
                                  + (int32_t)w->liquid[id_r2].amount
                                  + (int32_t)w->liquid[id_l3].amount
                                  + (int32_t)w->liquid[id_r3].amount
                                  + (int32_t)w->liquid[id5].amount + num2);
                    num = nearbyintf(num / 7.f);
                    bnum = round_u8(num);
                    for (n = 0; n < 6; n++) {
                        int32_t nx = x + ox[n];
                        size_t nid = tr_tile_id(w, nx, y);

                        set_liq_type(w, nid, (int)stype);
                        if (w->liquid[nid].amount != bnum) {
                            w->liquid[nid].amount = bnum;
                            rc = tr_worldgen_add_water(sim, nx, y);
                            if (rc != TR_WG_OK)
                                return rc;
                        } else {
                            num3++;
                        }
                    }
                    for (n = 0; n < 6; n++) {
                        int32_t nx = x + ox[n];
                        size_t nid = tr_tile_id(w, nx, y);

                        if (w->liquid[nid].amount != bnum
                            || w->liquid[id5].amount != bnum) {
                            rc = tr_worldgen_add_water(sim, nx, y);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                    }
                    if (num3 != 6
                        || w->liquid[tr_tile_id(w, x, y - 1)].amount <= 0)
                        w->liquid[id5].amount = bnum;
                } else {
                    const int ox[4] = { -1, 1, -2, 2 };
                    int n;
                    int n4 = 0;

                    num = (float)((int32_t)w->liquid[id_l].amount
                                  + (int32_t)w->liquid[id_r].amount
                                  + (int32_t)w->liquid[id_l2].amount
                                  + (int32_t)w->liquid[id_r2].amount
                                  + (int32_t)w->liquid[id5].amount + num2);
                    num = nearbyintf(num / 5.f);
                    bnum = round_u8(num);
                    for (n = 0; n < 4; n++) {
                        int32_t nx = x + ox[n];
                        size_t nid = tr_tile_id(w, nx, y);

                        set_liq_type(w, nid, (int)stype);
                        if (w->liquid[nid].amount != bnum) {
                            w->liquid[nid].amount = bnum;
                            rc = tr_worldgen_add_water(sim, nx, y);
                            if (rc != TR_WG_OK)
                                return rc;
                        } else {
                            n4++;
                        }
                    }
                    for (n = 0; n < 4; n++) {
                        int32_t nx = x + ox[n];
                        size_t nid = tr_tile_id(w, nx, y);

                        if (w->liquid[nid].amount != bnum
                            || w->liquid[id5].amount != bnum) {
                            rc = tr_worldgen_add_water(sim, nx, y);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                    }
                    if (n4 != 4
                        || w->liquid[tr_tile_id(w, x, y - 1)].amount <= 0)
                        w->liquid[id5].amount = bnum;
                }
            } else if (flag4) {
                num = (float)((int32_t)w->liquid[id_l].amount
                              + (int32_t)w->liquid[id_r].amount
                              + (int32_t)w->liquid[id_l2].amount
                              + (int32_t)w->liquid[id5].amount + num2);
                num = nearbyintf(num / 4.f);
                bnum = round_u8(num);
                set_liq_type(w, id_l, (int)stype);
                if (w->liquid[id_l].amount != bnum
                    || w->liquid[id5].amount != bnum) {
                    w->liquid[id_l].amount = bnum;
                    rc = tr_worldgen_add_water(sim, x - 1, y);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                set_liq_type(w, id_r, (int)stype);
                if (w->liquid[id_r].amount != bnum
                    || w->liquid[id5].amount != bnum) {
                    w->liquid[id_r].amount = bnum;
                    rc = tr_worldgen_add_water(sim, x + 1, y);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                set_liq_type(w, id_l2, (int)stype);
                if (w->liquid[id_l2].amount != bnum
                    || w->liquid[id5].amount != bnum) {
                    w->liquid[id_l2].amount = bnum;
                    rc = tr_worldgen_add_water(sim, x - 2, y);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                w->liquid[id5].amount = bnum;
            } else if (flag5) {
                num = (float)((int32_t)w->liquid[id_l].amount
                              + (int32_t)w->liquid[id_r].amount
                              + (int32_t)w->liquid[id_r2].amount
                              + (int32_t)w->liquid[id5].amount + num2);
                num = nearbyintf(num / 4.f);
                bnum = round_u8(num);
                set_liq_type(w, id_l, (int)stype);
                if (w->liquid[id_l].amount != bnum
                    || w->liquid[id5].amount != bnum) {
                    w->liquid[id_l].amount = bnum;
                    rc = tr_worldgen_add_water(sim, x - 1, y);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                set_liq_type(w, id_r, (int)stype);
                if (w->liquid[id_r].amount != bnum
                    || w->liquid[id5].amount != bnum) {
                    w->liquid[id_r].amount = bnum;
                    rc = tr_worldgen_add_water(sim, x + 1, y);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                set_liq_type(w, id_r2, (int)stype);
                if (w->liquid[id_r2].amount != bnum
                    || w->liquid[id5].amount != bnum) {
                    w->liquid[id_r2].amount = bnum;
                    rc = tr_worldgen_add_water(sim, x + 2, y);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                w->liquid[id5].amount = bnum;
            } else {
                num = (float)((int32_t)w->liquid[id_l].amount
                              + (int32_t)w->liquid[id_r].amount
                              + (int32_t)w->liquid[id5].amount + num2);
                num = nearbyintf(num / 3.f);
                if (num == 254.f
                    && tr_rng_next_max(&sim->gen_rand, 30, SITE_LIQ_AVG3) == 0)
                    num = 255.f;
                bnum = round_u8(num);
                set_liq_type(w, id_l, (int)stype);
                if (w->liquid[id_l].amount != bnum) {
                    w->liquid[id_l].amount = bnum;
                    rc = tr_worldgen_add_water(sim, x - 1, y);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                set_liq_type(w, id_r, (int)stype);
                if (w->liquid[id_r].amount != bnum) {
                    w->liquid[id_r].amount = bnum;
                    rc = tr_worldgen_add_water(sim, x + 1, y);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                w->liquid[id5].amount = bnum;
            }
        } else if (flag2) {
            num = (float)((int32_t)w->liquid[id_l].amount
                          + (int32_t)w->liquid[id5].amount + num2);
            num = nearbyintf(num / 2.f);
            bnum = round_u8(num);
            if (w->liquid[id_l].amount != bnum)
                w->liquid[id_l].amount = bnum;
            set_liq_type(w, id_l, (int)stype);
            if (w->liquid[id5].amount != bnum
                || w->liquid[id_l].amount != bnum) {
                rc = tr_worldgen_add_water(sim, x - 1, y);
                if (rc != TR_WG_OK)
                    return rc;
            }
            w->liquid[id5].amount = bnum;
        } else if (flag3) {
            num = (float)((int32_t)w->liquid[id_r].amount
                          + (int32_t)w->liquid[id5].amount + num2);
            num = nearbyintf(num / 2.f);
            bnum = round_u8(num);
            if (w->liquid[id_r].amount != bnum)
                w->liquid[id_r].amount = bnum;
            set_liq_type(w, id_r, (int)stype);
            if (w->liquid[id5].amount != bnum
                || w->liquid[id_r].amount != bnum) {
                rc = tr_worldgen_add_water(sim, x + 1, y);
                if (rc != TR_WG_OK)
                    return rc;
            }
            w->liquid[id5].amount = bnum;
        }
    }

    if (w->liquid[id5].amount != liquid) {
        if (w->liquid[id5].amount == 254 && liquid == 255) {
            if (sim->liquid.quick_settle)
                w->liquid[id5].amount = 255;
            liq->kill++;
        } else {
            rc = tr_worldgen_add_water(sim, x, y - 1);
            if (rc != TR_WG_OK)
                return rc;
            liq->kill = 0;
        }
    } else {
        liq->kill++;
    }
    return TR_WG_OK;
}

static int del_water(tr_worldgen_sim_t *sim, int32_t l)
{
    /* Liquid.cs 1183-1276. */
    tr_world_t *w = sim->world;
    int32_t num = sim->liquids[l].x;
    int32_t num2 = sim->liquids[l].y;
    size_t id_left;
    size_t id_right;
    size_t id_down;
    size_t id_here;
    size_t id_up;
    uint8_t b = 2;
    int rc;

    if (!in_array(w, num - 1, num2) || !in_array(w, num + 1, num2)
        || !in_array(w, num, num2 - 1) || !in_array(w, num, num2 + 1))
        return TR_WG_ERR_RANGE;
    id_left = tr_tile_id(w, num - 1, num2);
    id_right = tr_tile_id(w, num + 1, num2);
    id_down = tr_tile_id(w, num, num2 + 1);
    id_here = tr_tile_id(w, num, num2);
    id_up = tr_tile_id(w, num, num2 - 1);
    if (w->liquid[id_here].amount < b) {
        w->liquid[id_here].amount = 0;
        if (w->liquid[id_left].amount < b)
            w->liquid[id_left].amount = 0;
        else {
            rc = tr_worldgen_add_water(sim, num - 1, num2);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (w->liquid[id_right].amount < b)
            w->liquid[id_right].amount = 0;
        else {
            rc = tr_worldgen_add_water(sim, num + 1, num2);
            if (rc != TR_WG_OK)
                return rc;
        }
    } else if (w->liquid[id_here].amount < 20) {
        if ((w->liquid[id_left].amount < w->liquid[id_here].amount
             && flowable_cell(sim, num - 1, num2))
            || (w->liquid[id_right].amount < w->liquid[id_here].amount
                && flowable_cell(sim, num + 1, num2))
            || (w->liquid[id_down].amount < 255
                && flowable_cell(sim, num, num2 + 1)))
            w->liquid[id_here].amount = 0;
    } else if (w->liquid[id_down].amount < 255
               && flowable_cell(sim, num, num2 + 1) && !sim->liquid.stuck
               && flowable_cell(sim, num, num2)) {
        sim->liquids[l].kill = 0;
        return TR_WG_OK;
    }

    if (w->liquid[id_here].amount < 250 && w->liquid[id_up].amount > 0) {
        rc = tr_worldgen_add_water(sim, num, num2 - 1);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (w->liquid[id_here].amount == 0) {
        set_liq_type(w, id_here, 0);
    } else {
        if (w->liquid[id_right].amount > 0 && w->liquid[id_right].amount < 250
            && flowable_cell(sim, num + 1, num2)
            && w->liquid[id_here].amount != w->liquid[id_right].amount) {
            rc = tr_worldgen_add_water(sim, num + 1, num2);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (w->liquid[id_left].amount > 0 && w->liquid[id_left].amount < 250
            && flowable_cell(sim, num - 1, num2)
            && w->liquid[id_here].amount != w->liquid[id_left].amount) {
            rc = tr_worldgen_add_water(sim, num - 1, num2);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (liq_type(w, id_here) == TR_LIQ_LAVA) {
            int32_t i;
            int32_t j;

            rc = tr_worldgen_underworld_lava_check(sim, num, num2);
            if (rc != TR_WG_OK)
                return rc;
            for (i = num - 1; i <= num + 1; i++) {
                for (j = num2 - 1; j <= num2 + 1; j++) {
                    size_t id5;
                    uint16_t t5;

                    if (!in_array(w, i, j))
                        continue;
                    id5 = tr_tile_id(w, i, j);
                    if (!active_at(w, id5))
                        continue;
                    t5 = w->tile_type[id5];
                    if (t5 == 2 || t5 == 23 || t5 == 109 || t5 == 199
                        || t5 == 477 || t5 == 492) {
                        w->tile_type[id5] = 0;
                        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
                        if (rc != TR_WG_OK)
                            return rc;
                    } else if (t5 == 60 || t5 == 70 || t5 == 661 || t5 == 662) {
                        w->tile_type[id5] = 59;
                        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }
        } else if (liq_type(w, id_here) == TR_LIQ_HONEY) {
            rc = tr_worldgen_underworld_honey_check(sim, num, num2);
            if (rc != TR_WG_OK)
                return rc;
        } else if (liq_type(w, id_here) == TR_LIQ_SHIMMER) {
            rc = tr_worldgen_underworld_shimmer_check(sim, num, num2);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    sim->liquid.num_liquid--;
    w->liquid[id_here].flags = (uint8_t)(w->liquid[id_here].flags
                                         & (uint8_t)~TR_LIQUID_CHECKING);
    sim->liquids[l].x = sim->liquids[sim->liquid.num_liquid].x;
    sim->liquids[l].y = sim->liquids[sim->liquid.num_liquid].y;
    sim->liquids[l].kill = sim->liquids[sim->liquid.num_liquid].kill;
    if (tr_tile_sets_main_tile_alch((int32_t)w->tile_type[id_here])) {
        /* Liquid.cs 1265-1266. */
        rc = tr_worldgen_check_alch(sim, num, num2);
        if (rc != TR_WG_OK)
            return rc;
    } else if (w->tile_type[id_here] == 518) {
        /* Liquid.cs 1268-1274. */
        if (sim->liquid.quick_fall) {
            rc = tr_worldgen_check_lily_pad(sim, num, num2);
            if (rc != TR_WG_OK)
                return rc;
        } else if (w->liquid[id_down].amount < 255
                   || w->liquid[id_up].amount > 0) {
            rc = tr_worldgen_square_tile_frame(sim, num, num2, 1);
            if (rc != TR_WG_OK)
                return rc;
        } else {
            rc = tr_worldgen_check_lily_pad(sim, num, num2);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}

static int update_liquid(tr_worldgen_sim_t *sim)
{
    /* Liquid.cs 763-906. WorldGen.gen skips panicMode.
     * Headless worldgen sets Main.dedServ (Main.cs 5782-5783) so netMode=2
     * with no active players: cycles stays 10, curMaxLiquid stays 25000,
     * and the DelWater kill threshold is 10 not 8 (Liquid.cs 765-776). */
    tr_world_t *w = sim->world;
    int32_t num = 10;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t m;
    int rc;
    int flag;

    tiles_ignore_water(sim, 1);
    flag = sim->liquid.quick_settle;
    if (sim->identity.use_reduced_max_liquids
        && sim->liquid.num_liquid > 2000)
        flag = 1;
    sim->liquid.quick_fall = flag;
    sim->liquid.wet_counter++;
    if (sim->liquid.cycles == 0) {
        tiles_ignore_water(sim, 0);
        return TR_WG_ERR_RANGE;
    }
    num4 = sim->liquid.cur_max_liquid / sim->liquid.cycles;
    num5 = num4 * (sim->liquid.wet_counter - 1);
    num6 = num4 * sim->liquid.wet_counter;
    if (sim->liquid.wet_counter == sim->liquid.cycles)
        num6 = sim->liquid.num_liquid;
    if (num6 > sim->liquid.num_liquid) {
        num6 = sim->liquid.num_liquid;
        sim->liquid.wet_counter = sim->liquid.cycles;
    }
    if (sim->liquid.quick_fall) {
        for (m = num5; m < num6; m++) {
            size_t mid;

            sim->liquids[m].delay = 10;
            rc = liquid_update(sim, m);
            if (rc != TR_WG_OK) {
                tiles_ignore_water(sim, 0);
                return rc;
            }
            mid = tr_tile_id(w, sim->liquids[m].x, sim->liquids[m].y);
            w->liquid[mid].flags = (uint8_t)(w->liquid[mid].flags
                                             & (uint8_t)~TR_LIQUID_SKIP);
        }
    } else {
        for (m = num5; m < num6; m++) {
            size_t nid = tr_tile_id(w, sim->liquids[m].x, sim->liquids[m].y);

            if ((w->liquid[nid].flags & TR_LIQUID_SKIP) == 0) {
                rc = liquid_update(sim, m);
                if (rc != TR_WG_OK) {
                    tiles_ignore_water(sim, 0);
                    return rc;
                }
            } else {
                w->liquid[nid].flags = (uint8_t)(w->liquid[nid].flags
                                                 & (uint8_t)~TR_LIQUID_SKIP);
            }
        }
    }
    if (sim->liquid.wet_counter >= sim->liquid.cycles) {
        int32_t num7;
        int32_t num8;
        int32_t num9;

        sim->liquid.wet_counter = 0;
        for (num7 = sim->liquid.num_liquid - 1; num7 >= 0; num7--) {
            if (sim->liquids[num7].kill >= num) {
                size_t kid = tr_tile_id(w, sim->liquids[num7].x,
                                        sim->liquids[num7].y);

                if (w->liquid[kid].amount == 254)
                    w->liquid[kid].amount = 255;
                rc = del_water(sim, num7);
                if (rc != TR_WG_OK) {
                    tiles_ignore_water(sim, 0);
                    return rc;
                }
            }
        }
        num8 = sim->liquid.cur_max_liquid
            - (sim->liquid.cur_max_liquid - sim->liquid.num_liquid);
        if (num8 > sim->num_liquid_buffer)
            num8 = sim->num_liquid_buffer;
        for (num9 = 0; num9 < num8; num9++) {
            int32_t bx = sim->liquid_buffer[0].x;
            int32_t by = sim->liquid_buffer[0].y;
            size_t bid = tr_tile_id(w, bx, by);

            w->liquid[bid].flags = (uint8_t)(w->liquid[bid].flags
                                             & (uint8_t)~TR_LIQUID_CHECKING);
            rc = tr_worldgen_add_water(sim, bx, by);
            if (rc != TR_WG_OK) {
                tiles_ignore_water(sim, 0);
                return rc;
            }
            sim->num_liquid_buffer--;
            sim->liquid_buffer[0].x = sim->liquid_buffer[sim->num_liquid_buffer].x;
            sim->liquid_buffer[0].y = sim->liquid_buffer[sim->num_liquid_buffer].y;
        }
        if (sim->liquid.num_liquid > 0
            && sim->liquid.num_liquid > sim->liquid.stuck_amount - 50
            && sim->liquid.num_liquid < sim->liquid.stuck_amount + 50) {
            sim->liquid.stuck_count++;
            if (sim->liquid.stuck_count >= 10000) {
                int32_t num10;

                sim->liquid.stuck = true;
                for (num10 = sim->liquid.num_liquid - 1; num10 >= 0; num10--) {
                    rc = del_water(sim, num10);
                    if (rc != TR_WG_OK) {
                        tiles_ignore_water(sim, 0);
                        return rc;
                    }
                }
                sim->liquid.stuck = false;
                sim->liquid.stuck_count = 0;
            }
        } else {
            sim->liquid.stuck_count = 0;
            sim->liquid.stuck_amount = sim->liquid.num_liquid;
        }
    }
    tiles_ignore_water(sim, 0);
    return TR_WG_OK;
}

int tr_worldgen_settle_liquids(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 9691-9732 / 12931-12968. */
    int rc;
    int32_t num606;
    int32_t num607;

    world_gen_tiles_ignore_water(sim, 1);
    rc = tr_worldgen_underworld_quick_water(sim, 3, -1, -1);
    if (rc != TR_WG_OK)
        return rc;
    rc = water_check(sim);
    if (rc != TR_WG_OK)
        return rc;
    num606 = 0;
    sim->liquid.quick_settle = true;
    num607 = 10;
    while (num606 < num607) {
        int32_t num608 = sim->liquid.num_liquid + sim->num_liquid_buffer;
        int32_t num610;

        num606++;
        num610 = num608 * 5;
        while (sim->liquid.num_liquid > 0) {
            num610--;
            if (num610 < 0)
                break;
            if (sim->liquid.num_liquid + sim->num_liquid_buffer > num608)
                num608 = sim->liquid.num_liquid + sim->num_liquid_buffer;
            rc = update_liquid(sim);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = water_check(sim);
        if (rc != TR_WG_OK)
            return rc;
    }
    sim->liquid.quick_settle = false;
    world_gen_tiles_ignore_water(sim, 0);
    sim->tile_solid[484] = 0;
    return TR_WG_OK;
}

int tr_worldgen_pass_050_settle_liquids(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 9685-9733. */
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    return tr_worldgen_settle_liquids(sim);
}
