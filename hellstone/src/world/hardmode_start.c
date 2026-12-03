/* Exact port of WorldGen.StartHardmode / smCallBack / GERunner.
 * WorldGen.cs 19601-19792, 56225-56472. HardmodeWallsTask 19734-19765.
 * tML Disable() XOR: remix OR the two GERunner V stripes, then walls.
 * SmashAltar / OreRunner / TriggerLunarApocalypse are not in this method. */

#include "world_update_priv.h"

#include "terraria/tables/item_sets.h"
#include "terraria/world/hardmode_start.h"

#include <math.h>

enum {
    SITE_SM_NUM = 19645,
    SITE_SM_NUM2 = 19646,
    SITE_SM_DIR = 19650,
    SITE_GE_WIDTH = 56239,
    SITE_GE_VX = 56247,
    SITE_GE_VY = 56248,
    SITE_GE_JITTER = 56275,
    SITE_GE_DRIFT = 56462,
    SITE_REMIX_Y = 19679,
    SITE_WALL_X = 19744,
    SITE_WALL_Y = 19744,
    SITE_WALL_KIND = 19749,
    HM_QCAP = 8192,
    HM_SHAPE_CAP = 1024,
    HM_HASH = 4096,
    HM_FLOOD = 1000
};

static const int32_t k_outline_off[16] = {
    1, 0, -1, 0, 0, 1, 0, -1, 1, 1, 1, -1, -1, 1, -1, -1
};

/* TileLoader/WallLoader.InitializeConversionFallbacks. Unused except = 255. */
struct hm_fb {
    uint16_t from;
    uint16_t to;
    uint8_t ex0;
    uint8_t ex1;
    uint8_t ex2;
};

static const struct hm_fb k_tile_fb[] = {
    { 25, 1, 1, 255, 255 },
    { 203, 1, 4, 255, 255 },
    { 117, 1, 2, 255, 255 },
    { 23, 2, 1, 255, 255 },
    { 199, 2, 4, 255, 255 },
    { 109, 2, 2, 255, 255 },
    { 492, 477, 2, 255, 255 },
    { 477, 2, 0, 8, 7 },
    { 661, 60, 1, 3, 255 },
    { 662, 60, 4, 3, 255 },
    { 163, 161, 1, 255, 255 },
    { 200, 161, 4, 255, 255 },
    { 164, 161, 2, 255, 255 },
    { 112, 53, 1, 255, 255 },
    { 234, 53, 4, 255, 255 },
    { 116, 53, 2, 255, 255 },
    { 398, 397, 1, 255, 255 },
    { 399, 397, 4, 255, 255 },
    { 402, 397, 2, 255, 255 },
    { 400, 396, 1, 255, 255 },
    { 401, 396, 4, 255, 255 },
    { 403, 396, 2, 255, 255 }
};

static const struct hm_fb k_wall_fb[] = {
    { 64, 63, 0, 255, 255 },
    { 65, 63, 0, 255, 255 },
    { 66, 63, 0, 255, 255 },
    { 67, 63, 0, 255, 255 },
    { 68, 63, 0, 255, 255 },
    { 69, 63, 1, 255, 255 },
    { 70, 63, 2, 255, 255 },
    { 81, 63, 4, 255, 255 },
    { 264, 63, 1, 255, 255 },
    { 265, 63, 2, 255, 255 },
    { 268, 63, 4, 255, 255 },
    { 61, 1, 0, 255, 255 },
    { 185, 1, 0, 255, 255 },
    { 3, 1, 1, 255, 255 },
    { 28, 1, 2, 255, 255 },
    { 83, 1, 4, 255, 255 },
    { 262, 1, 0, 255, 255 },
    { 274, 1, 0, 255, 255 },
    { 246, 1, 1, 255, 255 },
    { 248, 1, 2, 255, 255 },
    { 269, 1, 4, 255, 255 },
    { 16, 2, 0, 255, 255 },
    { 249, 40, 0, 255, 255 },
    { 266, 71, 0, 255, 255 },
    { 220, 187, 1, 255, 255 },
    { 222, 187, 2, 255, 255 },
    { 221, 187, 4, 255, 255 },
    { 275, 187, 0, 255, 255 },
    { 308, 187, 1, 255, 255 },
    { 310, 187, 2, 255, 255 },
    { 309, 187, 4, 255, 255 },
    { 217, 216, 1, 255, 255 },
    { 219, 216, 2, 255, 255 },
    { 218, 216, 4, 255, 255 },
    { 304, 216, 0, 255, 255 },
    { 305, 216, 1, 255, 255 },
    { 307, 216, 2, 255, 255 },
    { 306, 216, 4, 255, 255 },
    { 188, 212, 1, 255, 255 },
    { 192, 212, 4, 255, 255 },
    { 200, 212, 2, 255, 255 },
    { 204, 212, 0, 255, 255 },
    { 276, 212, 1, 255, 255 },
    { 280, 212, 4, 255, 255 },
    { 288, 212, 2, 255, 255 },
    { 292, 212, 0, 255, 255 },
    { 300, 212, 0, 255, 255 },
    { 189, 213, 1, 255, 255 },
    { 193, 213, 4, 255, 255 },
    { 201, 213, 2, 255, 255 },
    { 205, 213, 0, 255, 255 },
    { 277, 213, 1, 255, 255 },
    { 281, 213, 4, 255, 255 },
    { 289, 213, 2, 255, 255 },
    { 293, 213, 0, 255, 255 },
    { 301, 213, 0, 255, 255 },
    { 190, 214, 1, 255, 255 },
    { 194, 214, 4, 255, 255 },
    { 202, 214, 2, 255, 255 },
    { 206, 214, 0, 255, 255 },
    { 278, 214, 1, 255, 255 },
    { 282, 214, 4, 255, 255 },
    { 290, 214, 2, 255, 255 },
    { 294, 214, 0, 255, 255 },
    { 302, 214, 0, 255, 255 },
    { 191, 215, 1, 255, 255 },
    { 195, 215, 4, 255, 255 },
    { 203, 215, 2, 255, 255 },
    { 207, 215, 0, 255, 255 },
    { 279, 215, 1, 255, 255 },
    { 283, 215, 4, 255, 255 },
    { 291, 215, 2, 255, 255 },
    { 295, 215, 0, 255, 255 },
    { 303, 215, 0, 255, 255 }
};

/* Scratch for one SpreadWall/hardmode shape walk: s_qn, s_sn and s_hused
 * are reset before each use (lines below), so nothing carries between calls.
 * Per thread, so threads stepping different sims never share it. */
static _Thread_local int32_t s_qx[HM_QCAP];
static _Thread_local int32_t s_qy[HM_QCAP];
static _Thread_local int32_t s_qh;
static _Thread_local int32_t s_qt;
static _Thread_local int32_t s_qn;
static _Thread_local int32_t s_sx[HM_SHAPE_CAP];
static _Thread_local int32_t s_sy[HM_SHAPE_CAP];
static _Thread_local int32_t s_sn;
static _Thread_local uint8_t s_hused[HM_HASH];
static _Thread_local int32_t s_hx[HM_HASH];
static _Thread_local int32_t s_hy[HM_HASH];


static int hm_unimp(tr_tick_sim_t *sim, int line, const char *what)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED WorldGen.cs:%d %s", line, what);
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int eligible_spawn_protect(const tr_tick_item_t *it)
{
    /* WorldGen.cs 19618-19623. */
    if (!it->active)
        return 0;
    return tr_item_sets_overflow_protection_time_offset(it->type) == 0;
}

static void try_protecting_spawned_items(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;

    n = sim->item_count;
    if (n > 400)
        n = 400;
    if (n > TR_TICK_SIM_ITEM_CAP)
        n = TR_TICK_SIM_ITEM_CAP;
    for (i = 0; i < n; i++) {
        if (eligible_spawn_protect(&sim->items[i]))
            sim->items[i].time_since_item_spawned -= 18000;
    }
}

static void undo_spawned_item_protection(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;

    n = sim->item_count;
    if (n > 400)
        n = 400;
    if (n > TR_TICK_SIM_ITEM_CAP)
        n = TR_TICK_SIM_ITEM_CAP;
    for (i = 0; i < n; i++) {
        if (eligible_spawn_protect(&sim->items[i])
            && sim->items[i].time_since_item_spawned < 0)
            sim->items[i].time_since_item_spawned += 18000;
    }
}

static int set_type_frame(tr_tick_sim_t *sim, int32_t x, int32_t y, uint16_t t)
{
    wu_set_type(wu_w(sim), x, y, t);
    return tr_tick_square_tile_frame(sim, x, y);
}

static int hm_lookup_fb(const struct hm_fb *rows, int n, uint16_t type,
                        int conv, int *fb)
{
    int i;

    for (i = 0; i < n; i++) {
        if (rows[i].from != type)
            continue;
        if (conv == (int)rows[i].ex0 || conv == (int)rows[i].ex1
            || conv == (int)rows[i].ex2)
            return 0;
        *fb = (int)rows[i].to;
        return 1;
    }
    return 0;
}

static int wall_loader_convert(tr_tick_sim_t *sim, int32_t x, int32_t y,
                               int conv)
{
    /* WallLoader.Convert WallLoader.cs 480-504. Vanilla hooks empty.
     * Fallback temporarily becomes purity, then Convert size 0 tiles:false. */
    tr_world_t *w = wu_w(sim);
    uint16_t wall;
    uint16_t orig;
    int fb;
    int rc;

    wall = wu_wall(w, x, y);
    orig = wall;
    if (!hm_lookup_fb(k_wall_fb, (int)(sizeof(k_wall_fb) / sizeof(k_wall_fb[0])),
                      wall, conv, &fb))
        return TR_TICK_OK;
    wu_set_wall(w, x, y, (uint16_t)fb);
    rc = tr_tick_worldgen_convert_parts(sim, x, y, conv, 0, 0, 1);
    if (rc != TR_TICK_OK)
        return rc;
    if (wu_wall(w, x, y) == (uint16_t)fb)
        wu_set_wall(w, x, y, orig);
    return TR_TICK_OK;
}

static int tile_loader_convert(tr_tick_sim_t *sim, int32_t x, int32_t y,
                               int conv)
{
    /* TileLoader.Convert TileLoader.cs 861-884. Does not require HasTile. */
    tr_world_t *w = wu_w(sim);
    uint16_t type;
    uint16_t orig;
    int fb;
    int rc;

    type = wu_type(w, x, y);
    orig = type;
    if (!hm_lookup_fb(k_tile_fb, (int)(sizeof(k_tile_fb) / sizeof(k_tile_fb[0])),
                      type, conv, &fb))
        return TR_TICK_OK;
    wu_set_type(w, x, y, (uint16_t)fb);
    rc = tr_tick_worldgen_convert_parts(sim, x, y, conv, 0, 1, 0);
    if (rc != TR_TICK_OK)
        return rc;
    if (wu_type(w, x, y) == (uint16_t)fb)
        wu_set_type(w, x, y, orig);
    return TR_TICK_OK;
}

static int ge_convert_one(tr_tick_sim_t *sim, int32_t m, int32_t n, int good,
                          int crimson, int hive)
{
    /* WorldGen.GERunner body WorldGen.cs 56283-56449. TileLoader/WallLoader
     * Convert vanilla hooks return true; fallbacks call Convert size 0. */
    const tr_world_t *wc = wu_wc(sim);
    tr_world_t *w = wu_w(sim);
    uint16_t wall;
    uint16_t type;
    int conv;
    int rc;

    conv = good ? 2 : (crimson ? 4 : 1);
    rc = wall_loader_convert(sim, m, n, conv);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tile_loader_convert(sim, m, n, conv);
    if (rc != TR_TICK_OK)
        return rc;
    wall = wu_wall(wc, m, n);
    type = wu_type(wc, m, n);
    if (good) {
        if (wall == 63 || wall == 65 || wall == 66 || wall == 68
            || wall == 69 || wall == 81)
            wu_set_wall(w, m, n, 70);
        else if (wall == 216)
            wu_set_wall(w, m, n, 219);
        else if (wall == 187)
            wu_set_wall(w, m, n, 222);
        else if (wall == 3 || wall == 83)
            wu_set_wall(w, m, n, 28);
        if (hive && type == 225)
            return set_type_frame(sim, m, n, 117);
        if (hive && type == 230)
            return set_type_frame(sim, m, n, 402);
        if (type == 2)
            return set_type_frame(sim, m, n, 109);
        if (type == 1 || type == 25 || type == 203)
            return set_type_frame(sim, m, n, 117);
        if (type == 53 || type == 123 || type == 112 || type == 234)
            return set_type_frame(sim, m, n, 116);
        if (type == 661 || type == 662)
            return set_type_frame(sim, m, n, 60);
        if (type == 23 || type == 199)
            return set_type_frame(sim, m, n, 109);
        if (type == 161 || type == 163 || type == 200)
            return set_type_frame(sim, m, n, 164);
        if (type == 396)
            return set_type_frame(sim, m, n, 403);
        if (type == 397)
            return set_type_frame(sim, m, n, 402);
        return TR_TICK_OK;
    }
    if (crimson) {
        if (wall == 63 || wall == 65 || wall == 66 || wall == 68)
            wu_set_wall(w, m, n, 81);
        else if (wall == 216)
            wu_set_wall(w, m, n, 218);
        else if (wall == 187)
            wu_set_wall(w, m, n, 221);
        if (hive && type == 225)
            return set_type_frame(sim, m, n, 203);
        if (hive && type == 230)
            return set_type_frame(sim, m, n, 399);
        if (type == 60 || type == 661)
            return set_type_frame(sim, m, n, 662);
        if (type == 2 || type == 109)
            return set_type_frame(sim, m, n, 199);
        if (type == 1 || type == 117)
            return set_type_frame(sim, m, n, 203);
        if (type == 53 || type == 123 || type == 116)
            return set_type_frame(sim, m, n, 234);
        if (type == 161 || type == 164)
            return set_type_frame(sim, m, n, 200);
        if (type == 396)
            return set_type_frame(sim, m, n, 401);
        if (type == 397)
            return set_type_frame(sim, m, n, 399);
        return TR_TICK_OK;
    }
    if (wall == 63 || wall == 65 || wall == 66 || wall == 68)
        wu_set_wall(w, m, n, 69);
    else if (wall == 216)
        wu_set_wall(w, m, n, 217);
    else if (wall == 187)
        wu_set_wall(w, m, n, 220);
    if (hive && type == 225)
        return set_type_frame(sim, m, n, 25);
    if (hive && type == 230)
        return set_type_frame(sim, m, n, 398);
    if (type == 60 || type == 662)
        return set_type_frame(sim, m, n, 661);
    if (type == 2 || type == 109)
        return set_type_frame(sim, m, n, 23);
    if (type == 1 || type == 117)
        return set_type_frame(sim, m, n, 25);
    if (type == 53 || type == 123 || type == 116)
        return set_type_frame(sim, m, n, 112);
    if (type == 161 || type == 164)
        return set_type_frame(sim, m, n, 163);
    if (type == 396)
        return set_type_frame(sim, m, n, 400);
    if (type == 397)
        return set_type_frame(sim, m, n, 398);
    return TR_TICK_OK;
}

static int ge_runner(tr_tick_sim_t *sim, int32_t i, int32_t j, double speed_x,
                     double speed_y, int good)
{
    /* WorldGen.GERunner WorldGen.cs 56225-56472. */
    const tr_world_t *w = wu_wc(sim);
    int32_t k;
    int32_t l;
    int32_t num = 0;
    int hive;
    int32_t num2;
    double num3;
    double num4;
    double vx;
    double vy;
    double sx;
    double sy;
    int flag2;
    int crimson;
    int32_t max_x;
    int32_t max_y;

    max_x = sim->world.max_tiles_x;
    max_y = sim->world.max_tiles_y;
    crimson = sim->world.world_gen_crimson ? 1 : 0;
    for (k = 20; k < max_x - 20; k++) {
        for (l = 20; l < max_y - 20; l++) {
            if (wu_in_array(w, k, l) && wu_active(w, k, l)
                && wu_type(w, k, l) == 225)
                num++;
        }
    }
    hive = num > 200000;
    num2 = wu_gen_range(sim, 200, 250, SITE_GE_WIDTH);
    num3 = (double)max_x / 4200.0;
    num2 = (int32_t)((double)num2 * num3);
    num4 = (double)num2;
    vx = (double)i;
    vy = (double)j;
    sx = (double)wu_gen_range(sim, -10, 11, SITE_GE_VX) * 0.1;
    sy = (double)wu_gen_range(sim, -10, 11, SITE_GE_VY) * 0.1;
    if (speed_x != 0.0 || speed_y != 0.0) {
        sx = speed_x;
        sy = speed_y;
    }
    flag2 = 1;
    while (flag2) {
        int32_t num5;
        int32_t num6;
        int32_t num7;
        int32_t num8;
        int32_t m;
        int32_t n;

        num5 = (int32_t)(vx - num4 * 0.5);
        num6 = (int32_t)(vx + num4 * 0.5);
        num7 = (int32_t)(vy - num4 * 0.5);
        num8 = (int32_t)(vy + num4 * 0.5);
        if (num5 < 0)
            num5 = 0;
        if (num6 > max_x)
            num6 = max_x;
        if (num7 < 0)
            num7 = 0;
        if (num8 > max_y - 5)
            num8 = max_y - 5;
        for (m = num5; m < num6; m++) {
            for (n = num7; n < num8; n++) {
                int32_t jitter;
                double thresh;
                int rc;

                jitter = wu_gen_range(sim, -10, 11, SITE_GE_JITTER);
                thresh = (double)num2 * 0.5
                    * (1.0 + (double)jitter * 0.015);
                if (!(fabs((double)m - vx) + fabs((double)n - vy) < thresh))
                    continue;
                if (!wu_in_array(w, m, n))
                    continue;
                rc = ge_convert_one(sim, m, n, good, crimson, hive);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        vx += sx;
        vy += sy;
        sx += (double)wu_gen_range(sim, -10, 11, SITE_GE_DRIFT) * 0.05;
        if (sx > speed_x + 1.0)
            sx = speed_x + 1.0;
        if (sx < speed_x - 1.0)
            sx = speed_x - 1.0;
        if (vx < (double)(-num2) || vy < (double)(-num2)
            || vx > (double)(max_x + num2) || vy > (double)(max_y + num2))
            flag2 = 0;
    }
    return TR_TICK_OK;
}

static int hardmode_good_remix(tr_tick_sim_t *sim)
{
    /* WorldGen.cs 19673-19697. Convert(..., 2, 1) is hallow size 1. */
    int32_t num7;
    int32_t num8;
    int32_t max_x;
    int32_t max_y;
    int32_t i;
    int32_t j;
    int rc;
    const tr_world_t *w = wu_wc(sim);

    max_x = sim->world.max_tiles_x;
    max_y = sim->world.max_tiles_y;
    num7 = max_x / 7;
    num8 = max_x / 14;
    if (sim->world.dungeon_x < max_x / 2) {
        for (i = max_x - num7 - num8; i < max_x; i++) {
            j = (int32_t)sim->world.world_surface
                + wu_gen_range(sim, -1, 2, SITE_REMIX_Y);
            for (; j < max_y - 10; j++) {
                if (!wu_in_array(w, i, j))
                    continue;
                if (i > max_x - num7) {
                    rc = tr_tick_worldgen_convert(sim, i, j, 2, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                } else if (tr_tile_sets_crimson((int32_t)wu_type(w, i, j))
                           || tr_tile_sets_corrupt((int32_t)wu_type(w, i, j))) {
                    rc = tr_tick_worldgen_convert(sim, i, j, 2, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    } else {
        for (i = 0; i < num7 + num8; i++) {
            j = (int32_t)sim->world.world_surface
                + wu_gen_range(sim, -1, 2, SITE_REMIX_Y);
            for (; j < max_y - 10; j++) {
                if (!wu_in_array(w, i, j))
                    continue;
                if (i < num7) {
                    rc = tr_tick_worldgen_convert(sim, i, j, 2, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                } else if (tr_tile_sets_crimson((int32_t)wu_type(w, i, j))
                           || tr_tile_sets_corrupt((int32_t)wu_type(w, i, j))) {
                    rc = tr_tick_worldgen_convert(sim, i, j, 2, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    return TR_TICK_OK;
}

static int wall_allowed(uint16_t wall)
{
    switch (wall) {
    case 0:
    case 2:
    case 15:
    case 40:
    case 54:
    case 55:
    case 56:
    case 57:
    case 58:
    case 59:
    case 61:
    case 64:
    case 71:
    case 185:
    case 196:
    case 197:
    case 198:
    case 199:
    case 204:
    case 205:
    case 206:
    case 207:
    case 208:
    case 209:
    case 210:
    case 211:
    case 212:
    case 213:
    case 214:
    case 215:
        return 1;
    default:
        return 0;
    }
}

static int keep_cell(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* IsNotSolid then OnlyWalls. Modifiers.cs 461-469 / 209-216. */
    const tr_world_t *w = wu_wc(sim);
    uint16_t t;

    if (!wu_in_array(w, x, y))
        return 0;
    if (wu_active(w, x, y)) {
        t = wu_type(w, x, y);
        if (wu_solid(sim, t) && !wu_solid_top(sim, t) && !wu_inactive(w, x, y))
            return 0;
    }
    return wall_allowed(wu_wall(w, x, y));
}

static uint32_t hm_hash(int32_t x, int32_t y)
{
    return ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u) & (HM_HASH - 1);
}

static void hash_clear(void)
{
    memset(s_hused, 0, sizeof(s_hused));
}

static int hash_has(int32_t x, int32_t y)
{
    uint32_t h = hm_hash(x, y);
    uint32_t i;

    for (i = 0; i < HM_HASH; i++) {
        uint32_t idx = (h + i) & (HM_HASH - 1);
        if (!s_hused[idx])
            return 0;
        if (s_hx[idx] == x && s_hy[idx] == y)
            return 1;
    }
    return 0;
}

static int hash_add(int32_t x, int32_t y)
{
    uint32_t h = hm_hash(x, y);
    uint32_t i;

    for (i = 0; i < HM_HASH; i++) {
        uint32_t idx = (h + i) & (HM_HASH - 1);
        if (!s_hused[idx]) {
            s_hused[idx] = 1;
            s_hx[idx] = x;
            s_hy[idx] = y;
            return 0;
        }
        if (s_hx[idx] == x && s_hy[idx] == y)
            return 0;
    }
    return -1;
}

static int q_push(int32_t x, int32_t y)
{
    if (s_qn >= HM_QCAP)
        return -1;
    s_qx[s_qt] = x;
    s_qy[s_qt] = y;
    s_qt = cs_add(s_qt, 1);
    if (s_qt >= HM_QCAP)
        s_qt = 0;
    s_qn = cs_add(s_qn, 1);
    return 0;
}

static int q_pop(int32_t *x, int32_t *y)
{
    if (s_qn <= 0)
        return -1;
    *x = s_qx[s_qh];
    *y = s_qy[s_qh];
    s_qh = cs_add(s_qh, 1);
    if (s_qh >= HM_QCAP)
        s_qh = 0;
    s_qn = cs_sub(s_qn, 1);
    return 0;
}

static int enqueue_neighbors(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t max_x = sim->world.max_tiles_x;
    int32_t max_y = sim->world.max_tiles_y;

    if (cs_add(x, 1) < cs_sub(max_x, 1) && q_push(cs_add(x, 1), y) != 0)
        return -1;
    if (cs_sub(x, 1) >= 1 && q_push(cs_sub(x, 1), y) != 0)
        return -1;
    if (cs_add(y, 1) < cs_sub(max_y, 1) && q_push(x, cs_add(y, 1)) != 0)
        return -1;
    if (cs_sub(y, 1) >= 1 && q_push(x, cs_sub(y, 1)) != 0)
        return -1;
    return 0;
}

static int shape_has(int32_t rx, int32_t ry)
{
    int32_t i;

    for (i = 0; i < s_sn; i++) {
        if (s_sx[i] == rx && s_sy[i] == ry)
            return 1;
    }
    return 0;
}

static int flood_fill(tr_tick_sim_t *sim, int32_t ox, int32_t oy, int *completed)
{
    /* ShapeFloodFill.Perform 1000. ShapeFloodFill.cs 17-51. */
    int32_t num;
    int32_t x;
    int32_t y;

    *completed = 0;
    s_qh = 0;
    s_qt = 0;
    s_qn = 0;
    s_sn = 0;
    hash_clear();
    if (q_push(ox, oy) != 0)
        return hm_unimp(sim, 19756, "ShapeFloodFill queue");
    num = HM_FLOOD;
    while (s_qn > 0 && num > 0) {
        if (q_pop(&x, &y) != 0)
            return hm_unimp(sim, 19756, "ShapeFloodFill pop");
        if (hash_has(x, y))
            continue;
        if (!keep_cell(sim, x, y))
            continue;
        if (hash_add(x, y) != 0)
            return hm_unimp(sim, 19756, "ShapeFloodFill hash");
        if (s_sn >= HM_SHAPE_CAP)
            return hm_unimp(sim, 19756, "ShapeFloodFill shape");
        s_sx[s_sn] = cs_sub(x, ox);
        s_sy[s_sn] = cs_sub(y, oy);
        s_sn++;
        num = cs_sub(num, 1);
        if (enqueue_neighbors(sim, x, y) != 0)
            return hm_unimp(sim, 19756, "ShapeFloodFill neighbors");
    }
    while (s_qn > 0) {
        if (q_pop(&x, &y) != 0)
            return hm_unimp(sim, 19756, "ShapeFloodFill leftover");
        if (!hash_has(x, y)) {
            if (q_push(x, y) != 0)
                return hm_unimp(sim, 19756, "ShapeFloodFill requeue");
            break;
        }
    }
    *completed = (s_qn == 0) ? 1 : 0;
    return TR_TICK_OK;
}

static int place_wall_at(tr_tick_sim_t *sim, int32_t x, int32_t y, uint16_t wall)
{
    /* Actions.PlaceWall neighbors true. Actions.cs 357-368. */
    tr_world_t *w = wu_w(sim);
    int rc;

    if (!wu_in_array(w, x, y))
        return TR_TICK_OK;
    wu_set_wall(w, x, y, wall);
    rc = tr_tick_square_wall_frame(sim, x, y);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_tick_square_wall_frame(sim, cs_add(x, 1), y);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_tick_square_wall_frame(sim, cs_sub(x, 1), y);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_tick_square_wall_frame(sim, x, cs_sub(y, 1));
    if (rc != TR_TICK_OK)
        return rc;
    return tr_tick_square_wall_frame(sim, x, cs_add(y, 1));
}

static int outer_outline_place(tr_tick_sim_t *sim, int32_t origin_x,
                               int32_t origin_y, uint16_t wall)
{
    /* ModShapes.OuterOutline useDiagonals true, useInterior true. */
    int32_t i;
    int32_t k;
    int rc;

    for (i = 0; i < s_sn; i++) {
        int32_t dx = s_sx[i];
        int32_t dy = s_sy[i];

        rc = place_wall_at(sim, cs_add(origin_x, dx), cs_add(origin_y, dy),
                           wall);
        if (rc != TR_TICK_OK)
            return rc;
        for (k = 0; k < 16; k = cs_add(k, 2)) {
            int32_t ox = k_outline_off[k];
            int32_t oy = k_outline_off[cs_add(k, 1)];
            if (shape_has(cs_add(dx, ox), cs_add(dy, oy)))
                continue;
            rc = place_wall_at(sim, cs_add(cs_add(origin_x, dx), ox),
                               cs_add(cs_add(origin_y, dy), oy), wall);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int hardmode_walls(tr_tick_sim_t *sim)
{
    /* WorldGen.cs 19734-19765. */
    double num9;
    int32_t num10;
    int32_t num11;
    int32_t max_x;
    int32_t max_y;
    int32_t top;
    int32_t x_hi;
    int32_t y_hi;
    const tr_world_t *w = wu_wc(sim);

    max_x = sim->world.max_tiles_x;
    max_y = sim->world.max_tiles_y;
    num9 = (double)max_x / 4200.0;
    num10 = (int32_t)(25.0 * num9);
    num11 = 0;
    top = (int32_t)sim->world.world_surface - 100;
    x_hi = cs_sub(max_x, 1);
    y_hi = cs_sub(max_y, 190);
    if (top >= y_hi)
        return hm_unimp(sim, 19744, "RandomWorldPoint empty Y range");
    if (1 >= x_hi)
        return hm_unimp(sim, 19744, "RandomWorldPoint empty X range");
    while (num10 > 0) {
        int32_t px;
        int32_t py;
        uint16_t num12;
        int completed;
        int rc;

        num11 = cs_add(num11, 1);
        if (num11 % 15000 == 0)
            num10 = cs_sub(num10, 1);
        px = wu_gen_range(sim, 1, x_hi, SITE_WALL_X);
        py = wu_gen_range(sim, top, y_hi, SITE_WALL_Y);
        num12 = 0;
        if (wu_in_array(w, px, py)) {
            uint16_t t = wu_type(w, px, py);
            if (tr_tile_sets_crimson((int32_t)t))
                num12 = (uint16_t)(192 + wu_gen(sim, 4, SITE_WALL_KIND));
            else if (tr_tile_sets_corrupt((int32_t)t))
                num12 = (uint16_t)(188 + wu_gen(sim, 4, SITE_WALL_KIND));
            else if (tr_tile_sets_hallow((int32_t)t))
                num12 = (uint16_t)(200 + wu_gen(sim, 4, SITE_WALL_KIND));
        }
        if (wu_in_array(w, px, py) && wu_active(w, px, py) && num12 != 0
            && wu_in_array(w, px, py - 1) && !wu_active(w, px, py - 1)) {
            rc = flood_fill(sim, px, py - 1, &completed);
            if (rc != TR_TICK_OK)
                return rc;
            if (s_sn > 50 && completed) {
                rc = outer_outline_place(sim, px, py, num12);
                if (rc != TR_TICK_OK)
                    return rc;
                num10 = cs_sub(num10, 1);
            }
            s_sn = 0;
        }
    }
    return TR_TICK_OK;
}

static int sm_callback(tr_tick_sim_t *sim)
{
    /* WorldGen.smCallBack WorldGen.cs 19635-19731 then smCallback_End
     * 19779-19792. DateTime.Now.Ticks reseeding stays fail-closed. */
    double num;
    double num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t max_x;
    int rc;

    if (sim->world.world_gen_is_generating_hard_mode)
        return hm_unimp(sim, 19640, "IsGeneratingHardMode already true");
    sim->world.world_gen_is_generating_hard_mode = 1;
    try_protecting_spawned_items(sim);
    num = (double)wu_gen_range(sim, 300, 400, SITE_SM_NUM) * 0.001;
    num2 = (double)wu_gen_range(sim, 200, 300, SITE_SM_NUM2) * 0.001;
    max_x = sim->world.max_tiles_x;
    num3 = (int32_t)((double)max_x * num);
    num4 = (int32_t)((double)max_x * (1.0 - num));
    num5 = 1;
    if (wu_gen(sim, 2, SITE_SM_DIR) == 0) {
        num4 = (int32_t)((double)max_x * num);
        num3 = (int32_t)((double)max_x * (1.0 - num));
        num5 = -1;
    }
    num6 = 1;
    if (sim->world.dungeon_x < max_x / 2)
        num6 = -1;
    if (num6 < 0) {
        if (num4 < num3)
            num4 = (int32_t)((double)max_x * num2);
        else
            num3 = (int32_t)((double)max_x * num2);
    } else if (num4 > num3) {
        num4 = (int32_t)((double)max_x * (1.0 - num2));
    } else {
        num3 = (int32_t)((double)max_x * (1.0 - num2));
    }

    /* WorldGen.cs 19717-19724 Disable(): remix XOR the V stripes.
     * Sidecar of the standard seed starts GERunner Next(200,250) after the
     * three smCallBack setup draws, so Disabled passes do not Apply. */
    if (sim->world.remix_world) {
        rc = hardmode_good_remix(sim);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        rc = ge_runner(sim, num3, 0, (double)(3 * num5), 5.0, 1);
        if (rc != TR_TICK_OK)
            return rc;
        rc = ge_runner(sim, num4, 0, (double)(3 * -num5), 5.0, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = hardmode_walls(sim);
    if (rc != TR_TICK_OK)
        return rc;
    /* HardmodeAnnouncementTask: NewText / Broadcast / NotifyProgressionEvent
     * are presentation. netMode 2 ResetSections skipped. WorldGen.cs 19770. */
    undo_spawned_item_protection(sim);
    sim->world.world_gen_is_generating_hard_mode = 0;
    return TR_TICK_OK;
}

int tr_world_start_hardmode(tr_tick_sim_t *sim)
{
    int rc;
    int attached = 0;

    if (!sim || !sim->ck)
        return TR_TICK_ERR_ARG;
    /* WorldGen.StartHardmode WorldGen.cs 19601-19606. */
    if (sim->world.net_mode == 1 || sim->world.hard_mode)
        return TR_TICK_OK;
    sim->world.hard_mode = 1;
    tr_tick_dirty_bind(sim);
    rc = tr_tick_wg_attach(sim);
    if (rc != TR_TICK_OK) {
        tr_tick_dirty_unbind();
        return rc;
    }
    attached = 1;
    rc = sm_callback(sim);
    tr_tick_wg_detach(sim);
    tr_tick_dirty_unbind();
    (void)attached;
    return rc;
}

int tr_tick_phase_world_start_hardmode(tr_tick_sim_t *sim)
{
    return tr_world_start_hardmode(sim);
}
