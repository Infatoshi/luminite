#include "terraria/worldgen_check_3x2.h"

#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/tables/tile_sets.h"

enum {
    TR_CHECK3X2_TYPE_186 = 186,
    TR_CHECK3X2_SAND = 53,
    TR_CHECK3X2_EBONSAND = 112,
    TR_CHECK3X2_PEARLSAND = 116,
    TR_CHECK3X2_CRIMSAND = 234,
    TR_CHECK3X2_HARD_EBON = 398,
    TR_CHECK3X2_HARD_CRIM = 399,
    TR_CHECK3X2_SANDSTONE_EBON = 400,
    TR_CHECK3X2_SANDSTONE_CRIM = 401,
    TR_CHECK3X2_HARD_PEARL = 402,
    TR_CHECK3X2_SANDSTONE_PEARL = 403
};

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return w != NULL && x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int is_conv_sand(int32_t type)
{
    return type == TR_CHECK3X2_SAND || type == TR_CHECK3X2_EBONSAND
        || type == TR_CHECK3X2_CRIMSAND || type == TR_CHECK3X2_PEARLSAND;
}

static int is_conv_hardened_sand(int32_t type)
{
    return type == TR_TILE_HARDENED_SAND || type == TR_CHECK3X2_HARD_EBON
        || type == TR_CHECK3X2_HARD_CRIM || type == TR_CHECK3X2_HARD_PEARL;
}

static int is_conv_sandstone(int32_t type)
{
    return type == TR_TILE_SANDSTONE || type == TR_CHECK3X2_SANDSTONE_EBON
        || type == TR_CHECK3X2_SANDSTONE_CRIM
        || type == TR_CHECK3X2_SANDSTONE_PEARL;
}

static int is_mud(int32_t type)
{
    return type == 59;
}

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static int restore_destroy(tr_worldgen_sim_t *sim, int rc)
{
    sim->destroy_object = false;
    return rc;
}

static int kill_rc_fail(int rc)
{
    return rc < 0 || rc == TR_WG_CS_EXCEPTION;
}

enum { SITE_CHECK3X2_186_DROP = 0 };

/* WorldGen.cs 34470-34550 type-186 Check3x2 coin drops. Stack Next only. */
/* Item.NewItem(i*16, j*16, 32, 32, coin, genRand.Next(lo, hi)): the stack
 * draw comes first; NewItem itself is a no-op under gen. */
static int drop_coin(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t coin,
                     int32_t lo, int32_t hi)
{
    int32_t stack = tr_rng_next_range(&sim->gen_rand, lo, hi, SITE_CHECK3X2_186_DROP);
    if (sim->gen)
        return TR_WG_OK;
    return tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, coin, stack);
}

static int check_3x2_drop_186(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t frame_x)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    int rc = TR_WG_OK;

    if (frame_x < 864)
        return TR_WG_OK;
    if (frame_x <= 954) {
        if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 20, 100);
        if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 30, 100);
        if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 40, 100);
        if (tr_rng_next_max(rng, 3, SITE_CHECK3X2_186_DROP) != 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 20, 100);
        if (tr_rng_next_max(rng, 3, SITE_CHECK3X2_186_DROP) != 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 30, 100);
        if (tr_rng_next_max(rng, 3, SITE_CHECK3X2_186_DROP) != 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 40, 100);
        if (tr_rng_next_max(rng, 2, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 20, 100);
        if (tr_rng_next_max(rng, 2, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 30, 100);
        if (tr_rng_next_max(rng, 2, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 40, 100);
        if (tr_rng_next_max(rng, 3, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 20, 100);
        if (tr_rng_next_max(rng, 3, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 30, 100);
        if (tr_rng_next_max(rng, 3, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 40, 100);
        if (tr_rng_next_max(rng, 4, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 20, 100);
        if (tr_rng_next_max(rng, 4, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 30, 100);
        if (tr_rng_next_max(rng, 4, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 40, 100);
        if (tr_rng_next_max(rng, 5, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 20, 100);
        if (tr_rng_next_max(rng, 5, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 30, 100);
        if (tr_rng_next_max(rng, 5, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 71, 40, 100);
    } else if (frame_x <= 1062) {
        if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 72, 10, 100);
        if (tr_rng_next_max(rng, 2, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 72, 20, 100);
        if (tr_rng_next_max(rng, 3, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 72, 30, 100);
        if (tr_rng_next_max(rng, 4, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 72, 40, 100);
        if (tr_rng_next_max(rng, 5, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 72, 50, 100);
    } else if (frame_x <= 1170) {
        if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 73, 1, 7);
        if (tr_rng_next_max(rng, 2, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 73, 2, 7);
        if (tr_rng_next_max(rng, 3, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 73, 3, 7);
        if (tr_rng_next_max(rng, 4, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 73, 4, 7);
        if (tr_rng_next_max(rng, 5, SITE_CHECK3X2_186_DROP) == 0)
            if (rc == TR_WG_OK) rc = drop_coin(sim, i, j, 73, 5, 7);
    }
    return rc;
}

__attribute__((weak))
int tr_worldgen_can_pound_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    (void)sim;
    (void)x;
    (void)y;
    return TR_WG_ERR_UNIMPLEMENTED;
}

__attribute__((weak))
int tr_worldgen_smooth_slope(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             int apply_to_neighbors)
{
    (void)sim;
    (void)x;
    (void)y;
    (void)apply_to_neighbors;
    return TR_WG_ERR_UNIMPLEMENTED;
}

__attribute__((weak))
int tr_worldgen_place_tile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int32_t type, bool mute, bool forced, int32_t plr,
                           int32_t style)
{
    (void)sim;
    (void)i;
    (void)j;
    (void)type;
    (void)mute;
    (void)forced;
    (void)plr;
    (void)style;
    return TR_WG_ERR_UNIMPLEMENTED;
}

int tr_worldgen_check_3x2(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int32_t type)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int32_t num2 = 36;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6 = 0;
    int32_t num7;
    int32_t num8;
    int32_t k;
    int32_t l;
    int32_t frame_x;
    int32_t below;
    int flag = 0;
    int allow;
    int rc;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->destroy_object)
        return TR_WG_OK;
    if (type != TR_TILE_LARGE_PILE2 && type != 77 && type != 237 && type != 26
        && type != TR_CHECK3X2_TYPE_186 && type != 488
        && type != 647 && type != 648 && type != 651)
        return TR_WG_ERR_UNIMPLEMENTED;

    w = sim->world;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;

    id = tr_tile_id(w, i, j);
    num = j;
    num3 = (int32_t)w->state[id].frame_y / num2;
    num4 = (int32_t)w->state[id].frame_y % num2;
    num -= num4 / 18;
    num5 = (int32_t)w->state[id].frame_x / 18;
    while (num5 > 2) {
        num5 -= 3;
        num6++;
    }
    num5 = i - num5;
    num7 = num6 * 54;
    num8 = num + 2;

    for (k = num5; k < num5 + 3; k++) {
        for (l = num; l < num8; l++) {
            if (!in_array(w, k, l))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, k, l);
            if (!tile_active(w, id) || (int32_t)w->tile_type[id] != type
                || w->state[id].frame_x != (int16_t)((k - num5) * 18 + num7)
                || w->state[id].frame_y != (int16_t)((l - num) * 18 + num3 * 36))
                flag = 1;
        }

        if (type == 488) {
            int32_t num9 = 0;
            if (!in_array(w, k, num8))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, k, num8);
            if (tile_active(w, id))
                num9 = (int32_t)w->tile_type[id];
            /* WorldGen.cs 34383: AnchorValidTiles: 2 (Grass), 477 (Golf), 109 (Hallowed), 492 (GolfHallowed) */
            if (num9 != 2 && num9 != 477 && num9 != 109 && num9 != 492)
                flag = 1;
            /* The type != 187 else-arm (WorldGen.cs Check3x2) also runs for
             * 488 after its switch case. */
            allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num8);
            if (allow < 0)
                return TR_WG_CS_EXCEPTION;
            if (!allow)
                flag = 1;
        } else {
            allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num8);
            if (allow < 0)
                return TR_WG_CS_EXCEPTION;
            if (!allow) {
                flag = 1;
                continue;
            }
            if (!in_array(w, k, num8))
                continue;
            id = tr_tile_id(w, k, num8);
            if (!tile_active(w, id))
                continue;
            below = (int32_t)w->tile_type[id];
        if (type == 26) {
            if (tr_tile_sets_boulders(below))
                flag = 1;
        } else if (type == TR_CHECK3X2_TYPE_186) {
            switch (num6) {
            case 26:
            case 27:
            case 28:
            case 29:
            case 30:
            case 31:
                if (!tr_tile_sets_snow(below) && !tr_tile_sets_conversion_ice(below)
                    && below != 162 && below != 224)
                    flag = 1;
                break;
            case 32:
            case 33:
            case 34:
                if (!tr_tile_sets_mud(below) && below != 70)
                    flag = 1;
                break;
            default:
                break;
            }
        } else if (type == TR_TILE_LARGE_PILE2) {
            switch (num6) {
            case 0:
            case 1:
            case 2:
            case 3:
            case 4:
            case 5:
                if (!is_mud(below) && below != 60 && below != 226)
                    flag = 1;
                break;
            case 6:
            case 7:
            case 8:
                if (below != 57 && below != 58 && below != 75 && below != 76)
                    flag = 1;
                break;
            case 29:
            case 30:
            case 31:
            case 32:
            case 33:
            case 34:
                if (!is_conv_sand(below) && !is_conv_hardened_sand(below)
                    && !is_conv_sandstone(below))
                    flag = 1;
                break;
            default:
                break;
            }
        }
        }
    }

    if (type == TR_TILE_LARGE_PILE2
        && in_array(w, num5, num) && in_array(w, num5 + 2, num + 1)
        && in_array(w, num5, num + 2) && in_array(w, num5 + 2, num + 2)) {
        int16_t origin_fx = w->state[tr_tile_id(w, num5, num)].frame_x;
        int32_t a = (int32_t)w->tile_type[tr_tile_id(w, num5, num + 2)];
        int32_t b = (int32_t)w->tile_type[tr_tile_id(w, num5 + 1, num + 2)];
        int32_t c = (int32_t)w->tile_type[tr_tile_id(w, num5 + 2, num + 2)];

        if (origin_fx >= 756 && origin_fx <= 900 && a != 2 && b != 2 && c != 2
            && a != 477 && b != 477 && c != 477 && a != 492 && b != 492
            && c != 492) {
            for (k = 0; k < 3; k++) {
                for (l = 0; l < 2; l++) {
                    id = tr_tile_id(w, num5 + k, num + l);
                    w->state[id].frame_x = (int16_t)(w->state[id].frame_x - 378);
                    w->tile_type[id] = (uint16_t)TR_CHECK3X2_TYPE_186;
                }
            }
        }
    }

    /* WorldGen.cs 34489-34505 */
    if (flag && type == 488 && sim->gen) {
        int32_t m;
        int32_t n;

        for (m = num5; m < num5 + 3; m++) {
            for (n = num; n < num + 2; n++) {
                if (!in_array(w, m, n))
                    return TR_WG_CS_EXCEPTION;
                id = tr_tile_id(w, m, n);
                w->state[id].bits |= TR_STATE_ACTIVE;
                w->tile_type[id] = 488;
                w->state[id].frame_x = (int16_t)((m - num5) * 18);
                w->state[id].frame_y = (int16_t)((n - num) * 18);
            }
            if (!in_array(w, m, num + 2))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, m, num + 2);
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = 2;
            set_slope(w, id, 0);
            set_half(w, id, 0);
        }
        flag = 0;
    }

    if (!flag)
        return TR_WG_OK;

    if (type == 77 || type == 488)
        return TR_WG_ERR_UNIMPLEMENTED;

    /* WorldGen.cs 34035: capture frameX before KillTile. Type 186 coin
     * drops at 34470 run after the kill; they use genRand even during gen. */
    frame_x = 0;
    if (type == TR_CHECK3X2_TYPE_186 || type == TR_TILE_LARGE_PILE2) {
        if (!in_array(w, i, j))
            return TR_WG_CS_EXCEPTION;
        frame_x = (int32_t)w->state[tr_tile_id(w, i, j)].frame_x;
    }

    if (type == TR_TILE_LARGE_PILE2 && sim->gen) {
        if (frame_x >= 918 && frame_x <= 970)
            return TR_WG_ERR_UNIMPLEMENTED;
    }

    sim->destroy_object = true;
    for (k = num5; k < num5 + 3; k++) {
        for (l = num; l < num + 3; l++) {
            if (!in_array(w, k, l)) {
                rc = restore_destroy(sim, TR_WG_CS_EXCEPTION);
                return rc;
            }
            id = tr_tile_id(w, k, l);
            if ((int32_t)w->tile_type[id] == type && tile_active(w, id)) {
                /* Outside worldgen KillTile is the full path (dust, bait). */
                rc = tr_worldgen_kill_tile(sim, k, l);
                if (kill_rc_fail(rc))
                    return restore_destroy(sim, rc);
            }
        }
    }

    if (type == TR_CHECK3X2_TYPE_186) {
        rc = check_3x2_drop_186(sim, i, j, frame_x);
        if (rc < 0)
            return restore_destroy(sim, rc);
    }
    if (type == 647 || type == 648 || type == 651) {
        /* Rubblemaker fakes drop their material (WorldGen.cs 34752-34817). */
        int32_t st = num6;
        int32_t item = 0;
        if (type == 647) {
            item = st < 7 ? 154 : st < 16 ? 3 : st < 18 ? 71 : st < 20 ? 72
                : st < 22 ? 73 : st < 26 ? 9 : st < 32 ? 593 : st < 35 ? 183 : 0;
        } else if (type == 648) {
            st += num3 * 35;
            item = st < 6 ? 195 : st < 9 ? 174 : st < 14 ? 150 : st < 17 ? 3 : st < 18 ? 989
                : st < 21 ? 1101 : st < 29 ? 9 : st < 35 ? 3271 : st < 41 ? 3086
                : st < 47 ? 3081 : st < 52 ? 62 : st < 55 ? 154 : 0;
        } else {
            item = st < 3 ? 195 : st >= 6 ? 331 : 62;
        }
        if (item != 0) {
            rc = tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, item, 1);
            if (rc < 0)
                return restore_destroy(sim, rc);
        }
    }
    /* WorldGen.cs 34828-34830, 35028-35033: item drops outside worldgen. */
    if (!sim->gen && type == 237) {
        rc = tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, 1292, 1);
        if (rc < 0)
            return restore_destroy(sim, rc);
    }
    if (!sim->gen && type == TR_TILE_LARGE_PILE2 && frame_x >= 918 && frame_x <= 970) {
        int32_t item = tr_rng_next_max(&sim->main_rand, 50, 35029u) == 0 ? 4144 : 989;
        rc = tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, item, 1);
        if (rc < 0)
            return restore_destroy(sim, rc);
    }

    /* WorldGen.cs 34655-34657: case 26 SmashAltar, still under
     * destroyObject. IsGeneratingHardMode is false on the tick. */
    if (type == 26 && !sim->no_tile_actions) {
        rc = tr_worldgen_smash_altar(sim, i, j);
        if (rc < 0)
            return restore_destroy(sim, rc);
    }

    sim->destroy_object = false;
    for (k = num5 - 1; k < num5 + 4; k++) {
        for (l = num - 1; l < num + 4; l++) {
            rc = tr_worldgen_tile_frame(sim, k, l, 0);
            if (kill_rc_fail(rc))
                return rc;
        }
    }
    return TR_WG_OK;
}
