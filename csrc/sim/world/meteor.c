/* Exact port of Main.HandleMeteorFall, WorldGen.dropMeteor, WorldGen.meteor.
 * Main.cs:56790-56811, WorldGen.cs:2249-2468.
 * NetMessage.SendTileSquare on netMode 0 still runs RangeFrame (NetMessage.cs:2507).
 * Main.NewText / ChatHelper are presentation. Dust.NewDust is off-screen for
 * these fixtures (no Main.rand). */

#include "terraria/world/meteor.h"

#include "world_update_priv.h"

#include "terraria/tick_worldgen.h"
#include "terraria/tables/tile_sets.h"

#include <math.h>
#include <stdint.h>

enum { TR_TILE_METEORITE = 37 };

static int rects_overlap(int ax, int ay, int aw, int ah,
                         int bx, int by, int bw, int bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

/* WorldGen.SolidTile WorldGen.cs:51917. OOB catch returns false. */
static int meteor_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    if (!wu_in_array(w, x, y))
        return 0;
    return wu_solid_tile(sim, x, y);
}

static int meteor_avoided(uint16_t type)
{
    if (tr_tile_sets_basic_chest((int32_t)type))
        return 1;
    if (tr_tile_sets_avoided_by_meteor_landing((int32_t)type))
        return 1;
    return 0;
}

/* WorldGen.meteor WorldGen.cs:2322. */
int tr_tick_world_meteor(tr_tick_sim_t *sim, int32_t i, int32_t j,
                         int ignore_players, int *placed)
{
    tr_world_t *w;
    int32_t num;
    int32_t k;
    int32_t n;
    int32_t p;
    int32_t npc_n;
    int32_t sw;
    int32_t sh;
    int32_t srx;
    int32_t sry;
    int32_t mx;
    int32_t my;
    int rc;

    if (placed)
        *placed = 0;
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "meteor has no sim");
    w = wu_w(sim);
    mx = sim->world.max_tiles_x;
    my = sim->world.max_tiles_y;
    if (i < 50 || i > mx - 50)
        return TR_TICK_OK;
    if (j < 50 || j > my - 50)
        return TR_TICK_OK;

    num = 35;
    sw = sim->world.npc_s_width;
    sh = sim->world.npc_s_height;
    srx = sim->world.npc_safe_range_x;
    sry = sim->world.npc_safe_range_y;
    p = sim->player_count;
    if (p > TR_TICK_SIM_PLAYER_CAP)
        p = TR_TICK_SIM_PLAYER_CAP;
    for (k = 0; k < p; k++) {
        const tr_tick_player_t *pl = &sim->players[k];
        int px;
        int py;
        int pw;
        int ph;
        if (!pl->active || ignore_players)
            continue;
        /* WorldGen.cs:2334. */
        px = (int)(pl->position.x + (float)(pl->width / 2)
                   - (float)(sw / 2) - (float)srx);
        py = (int)(pl->position.y + (float)(pl->height / 2)
                   - (float)(sh / 2) - (float)sry);
        pw = sw + srx * 2;
        ph = sh + sry * 2;
        if (rects_overlap((i - num) * 16, (j - num) * 16, num * 2 * 16,
                          num * 2 * 16, px, py, pw, ph))
            return TR_TICK_OK;
    }

    npc_n = sim->npc_count;
    if (npc_n > TR_TICK_SIM_NPC_CAP)
        npc_n = TR_TICK_SIM_NPC_CAP;
    for (k = 0; k < npc_n; k++) {
        const tr_tick_npc_t *npc = &sim->npcs[k];
        if (!npc->active)
            continue;
        if (rects_overlap((i - num) * 16, (j - num) * 16, num * 2 * 16,
                          num * 2 * 16,
                          (int)npc->position.x, (int)npc->position.y,
                          npc->width, npc->height))
            return TR_TICK_OK;
    }

    for (k = i - num; k < i + num; k++) {
        for (n = j - num; n < j + num; n++) {
            uint16_t type;
            if (!wu_in_array(w, k, n))
                continue;
            if (!wu_active(w, k, n))
                continue;
            type = wu_type(w, k, n);
            if (meteor_avoided(type))
                return TR_TICK_OK;
            if (type < 699 && sim->world.tile_dungeon[type])
                return TR_TICK_OK;
        }
    }

    sim->world.world_gen_stop_drops = 1;
    num = wu_gen_range(sim, 17, 23, 2370u);
    for (k = i - num; k < i + num; k++) {
        for (n = j - num; n < j + num; n++) {
            double dx;
            double dy;
            int32_t roll;
            if (!wu_in_array(w, k, n))
                continue;
            /* WorldGen.cs:2373. Draw is taken even on continue. */
            roll = wu_main_range(sim, -2, 3, 2373u);
            if (n <= j + roll - 5)
                continue;
            dx = (double)((i > k) ? (i - k) : (k - i));
            dy = (double)((j > n) ? (j - n) : (n - j));
            if (sqrt(dx * dx + dy * dy)
                < (double)num * 0.9
                  + (double)wu_main_range(sim, -4, 5, 2378u)) {
                uint16_t cur = wu_type(w, k, n);
                if (cur >= 699 || !sim->world.tile_solid[cur])
                    wu_set_active(w, k, n, 0);
                wu_set_type(w, k, n, (uint16_t)TR_TILE_METEORITE);
            }
        }
    }

    num = wu_gen_range(sim, 8, 14, 2387u);
    for (k = i - num; k < i + num; k++) {
        for (n = j - num; n < j + num; n++) {
            double dx;
            double dy;
            int32_t roll;
            if (!wu_in_array(w, k, n))
                continue;
            roll = wu_main_range(sim, -2, 3, 2390u);
            if (n <= j + roll - 4)
                continue;
            dx = (double)((i > k) ? (i - k) : (k - i));
            dy = (double)((j > n) ? (j - n) : (n - j));
            if (sqrt(dx * dx + dy * dy)
                < (double)num * 0.8
                  + (double)wu_main_range(sim, -3, 4, 2393u))
                wu_set_active(w, k, n, 0);
        }
    }

    num = wu_gen_range(sim, 25, 35, 2399u);
    for (k = i - num; k < i + num; k++) {
        for (n = j - num; n < j + num; n++) {
            double dx;
            double dy;
            if (!wu_in_array(w, k, n))
                continue;
            dx = (double)((i > k) ? (i - k) : (k - i));
            dy = (double)((j > n) ? (j - n) : (n - j));
            if (sqrt(dx * dx + dy * dy) < (double)num * 0.7) {
                uint16_t type = wu_type(w, k, n);
                if (tr_tile_sets_gets_destroyed_for_meteors((int32_t)type)) {
                    rc = tr_tick_kill_tile(sim, k, n);
                    if (rc != TR_TICK_OK) {
                        sim->world.world_gen_stop_drops = 0;
                        return rc;
                    }
                }
                wu_set_liq(w, k, n, 0);
            }
            if (wu_type(w, k, n) == (uint16_t)TR_TILE_METEORITE) {
                if (!meteor_solid_tile(sim, k - 1, n)
                    && !meteor_solid_tile(sim, k + 1, n)
                    && !meteor_solid_tile(sim, k, n - 1)
                    && !meteor_solid_tile(sim, k, n + 1))
                    wu_set_active(w, k, n, 0);
                else if ((wu_half(w, k, n) || wu_top_slope(w, k - 1, n))
                         && !meteor_solid_tile(sim, k, n + 1))
                    wu_set_active(w, k, n, 0);
            }
            rc = tr_tick_square_tile_frame(sim, k, n);
            if (rc != TR_TICK_OK) {
                sim->world.world_gen_stop_drops = 0;
                return rc;
            }
            rc = tr_tick_square_wall_frame(sim, k, n);
            if (rc != TR_TICK_OK) {
                sim->world.world_gen_stop_drops = 0;
                return rc;
            }
        }
    }

    num = wu_gen_range(sim, 23, 32, 2423u);
    for (k = i - num; k < i + num; k++) {
        for (n = j - num; n < j + num; n++) {
            double dx;
            double dy;
            int32_t yroll;
            if (!wu_in_array(w, k, n))
                continue;
            yroll = wu_gen_range(sim, -3, 4, 2426u);
            if (n <= j + yroll - 3 || !wu_active(w, k, n)
                || wu_main(sim, 10, 2426u) != 0)
                continue;
            dx = (double)((i > k) ? (i - k) : (k - i));
            dy = (double)((j > n) ? (j - n) : (n - j));
            if (sqrt(dx * dx + dy * dy) < (double)num * 0.8) {
                uint16_t type = wu_type(w, k, n);
                if (tr_tile_sets_gets_destroyed_for_meteors((int32_t)type)) {
                    rc = tr_tick_kill_tile(sim, k, n);
                    if (rc != TR_TICK_OK) {
                        sim->world.world_gen_stop_drops = 0;
                        return rc;
                    }
                }
                wu_set_type(w, k, n, (uint16_t)TR_TILE_METEORITE);
                rc = tr_tick_square_tile_frame(sim, k, n);
                if (rc != TR_TICK_OK) {
                    sim->world.world_gen_stop_drops = 0;
                    return rc;
                }
            }
        }
    }

    num = wu_gen_range(sim, 30, 38, 2441u);
    for (k = i - num; k < i + num; k++) {
        for (n = j - num; n < j + num; n++) {
            double dx;
            double dy;
            int32_t yroll;
            if (!wu_in_array(w, k, n))
                continue;
            yroll = wu_gen_range(sim, -2, 3, 2444u);
            if (n <= j + yroll || !wu_active(w, k, n)
                || wu_main(sim, 20, 2444u) != 0)
                continue;
            dx = (double)((i > k) ? (i - k) : (k - i));
            dy = (double)((j > n) ? (j - n) : (n - j));
            if (sqrt(dx * dx + dy * dy) < (double)num * 0.85) {
                uint16_t type = wu_type(w, k, n);
                if (tr_tile_sets_gets_destroyed_for_meteors((int32_t)type)) {
                    rc = tr_tick_kill_tile(sim, k, n);
                    if (rc != TR_TICK_OK) {
                        sim->world.world_gen_stop_drops = 0;
                        return rc;
                    }
                }
                wu_set_type(w, k, n, (uint16_t)TR_TILE_METEORITE);
                rc = tr_tick_square_tile_frame(sim, k, n);
                if (rc != TR_TICK_OK) {
                    sim->world.world_gen_stop_drops = 0;
                    return rc;
                }
            }
        }
    }

    sim->world.world_gen_stop_drops = 0;
    /* Main.NewText / BroadcastChatMessage are presentation. Main.cs / WorldGen.cs:2460. */
    if (sim->world.net_mode != 1) {
        int32_t half = (40 - 1) / 2;
        /* NetMessage.SendTileSquare(-1, i, j, 40). RangeFrame(i-19, j-19, 40, 40). */
        rc = tr_tick_range_frame(sim, i - half, j - half, 40, 40);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (placed)
        *placed = 1;
    return TR_TICK_OK;
}

/* WorldGen.dropMeteor WorldGen.cs:2249. */
int tr_tick_world_drop_meteor(tr_tick_sim_t *sim)
{
    int flag;
    int32_t num;
    double num2;
    int32_t num3;
    int32_t x;
    int32_t y;
    int32_t p;
    int32_t mx;
    int32_t my;
    double surface;
    double num4;
    int32_t num5;
    int rc;
    int attached_here = 0;

    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "dropMeteor has no sim");
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    flag = 1;
    p = sim->player_count;
    if (p > TR_TICK_SIM_PLAYER_CAP)
        p = TR_TICK_SIM_PLAYER_CAP;
    for (x = 0; x < p; x++) {
        if (sim->players[x].active) {
            flag = 0;
            break;
        }
    }

    mx = sim->world.max_tiles_x;
    my = sim->world.max_tiles_y;
    surface = sim->world.world_surface;
    num = 0;
    num2 = (double)mx / 4200.0;
    num3 = (int32_t)(400.0 * num2);
    for (x = 5; x < mx - 5; x++) {
        for (y = 5; (double)y < surface; y++) {
            const tr_world_t *w = wu_wc(sim);
            if (!wu_in_array(w, x, y))
                continue;
            if (wu_active(w, x, y) && wu_type(w, x, y) == (uint16_t)TR_TILE_METEORITE) {
                num++;
                if (num > num3)
                    return TR_TICK_OK;
            }
        }
    }

    num4 = 600.0;
    num5 = 0;
    rc = tr_tick_wg_attach(sim);
    if (rc != TR_TICK_OK)
        return rc;
    attached_here = 1;
    tr_tick_dirty_bind(sim);
    while (!flag) {
        double num6 = (double)mx * 0.08;
        int32_t num7 = wu_main_range(sim, 150, mx - 150, 2279u);
        while ((double)num7 > (double)sim->world.spawn_tile_x - num6
               && (double)num7 < (double)sim->world.spawn_tile_x + num6)
            num7 = wu_main_range(sim, 150, mx - 150, 2281u);
        for (y = (int32_t)(surface * 0.3); y < my; y++) {
            const tr_world_t *w = wu_wc(sim);
            uint16_t type;
            int32_t num8;
            int32_t num9;
            int32_t m;
            int32_t n;
            int placed;
            if (!wu_in_array(w, num7, y))
                continue;
            if (!wu_active(w, num7, y))
                continue;
            type = wu_type(w, num7, y);
            if (type >= 699 || !sim->world.tile_solid[type]
                || tr_tile_sets_platforms((int32_t)type))
                continue;

            num8 = 0;
            num9 = 15;
            for (m = num7 - num9; m < num7 + num9; m++) {
                for (n = y - num9; n < y + num9; n++) {
                    if (meteor_solid_tile(sim, m, n)) {
                        num8++;
                        if (wu_in_array(w, m, n)) {
                            uint16_t t = wu_type(w, m, n);
                            if (t == 189 || t == 202)
                                num8 -= 100;
                        }
                    } else if (wu_in_array(w, m, n) && wu_liq(w, m, n) > 0) {
                        num8--;
                    }
                }
            }

            if ((double)num8 >= num4) {
                rc = tr_tick_world_meteor(sim, num7, y, 0, &placed);
                if (rc != TR_TICK_OK) {
                    tr_tick_dirty_unbind();
                    if (attached_here)
                        tr_tick_wg_detach(sim);
                    return rc;
                }
                flag = placed ? 1 : 0;
            } else {
                num4 -= 0.5;
            }
            break;
        }

        num5++;
        if (num4 < 100.0 || num5 >= mx * 5)
            break;
    }
    tr_tick_dirty_unbind();
    if (attached_here)
        tr_tick_wg_detach(sim);
    return TR_TICK_OK;
}

/* Main.HandleMeteorFall Main.cs:56790. */
int tr_tick_world_handle_meteor_fall(tr_tick_sim_t *sim)
{
    if (!sim)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "HandleMeteorFall has no sim");
    /* _canShowMeteorFall is bound. AmbienceServer.ForceEntitySpawn is not. */
    if (sim->world.net_mode != 1 && sim->world.world_gen_spawn_meteor) {
        if (sim->world.time < 15000.0)
            sim->world.can_show_meteor_fall = 1;
        else {
            if (sim->world.can_show_meteor_fall && sim->world.time <= 16200.0) {
                /* AmbienceServer.ForceEntitySpawn is presentation, no RNG. */
            }
            sim->world.can_show_meteor_fall = 0;
        }
    }
    if (sim->world.time > 16200.0 && sim->world.world_gen_spawn_meteor) {
        sim->world.world_gen_spawn_meteor = 0;
        return tr_tick_world_drop_meteor(sim);
    }
    return TR_TICK_OK;
}

/* World .c files are in libhellstone.a. tick_worldgen.o is not. Weak stubs
 * match update_world.c so dump tools link; tick-accept overrides them. */
static int meteor_wg_unlinked(tr_tick_sim_t *sim)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED tick worldgen adapter not linked");
}

__attribute__((weak)) int tr_tick_square_wall_frame(tr_tick_sim_t *sim,
                                                    int32_t i, int32_t j)
{
    (void)i;
    (void)j;
    return meteor_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_range_frame(tr_tick_sim_t *sim,
                                              int32_t start_x, int32_t start_y,
                                              int32_t end_x, int32_t end_y)
{
    (void)start_x;
    (void)start_y;
    (void)end_x;
    (void)end_y;
    return meteor_wg_unlinked(sim);
}
