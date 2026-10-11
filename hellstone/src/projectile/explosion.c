/* Projectile.Kill explode-tile / explode-wall arm.
 * Oracle: Projectile.cs 57066-57138, CanExplodeTile 57513-57560,
 * ShouldWallExplode 57490-57505, ExplodeTiles 57566-57606,
 * ExplodeCrackedTiles 57608-57623. KillTile WorldGen.cs 46207.
 * KillWall WorldGen.cs 43656. CanKillTile WorldGen.cs 45087.
 *
 * NetMessage is culled at netMode 0. Dust / SoundEngine are skipped under
 * Main.dedServ before RNG. Unknown tile or wall types fail closed.
 */

#include "terraria/projectile/explosion.h"

#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/world.h"

#include <math.h>

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_wall_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y) || !w->wall_type)
        return 0;
    return w->wall_type[tr_tile_id(w, x, y)];
}

static int16_t tile_frame_x_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_x;
}

static int16_t tile_frame_y_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_y;
}

static int underworld_layer(const tr_tick_sim_t *sim)
{
    /* Main.UnderworldLayer. Main.maxTilesY - 200. */
    return sim->world.max_tiles_y - 200;
}

static int is_container_above(int32_t type)
{
    /* WorldGen.CanKillTile above-tile switch. WorldGen.cs 45117-45133. */
    if (type == 21 || type == 26 || type == 72 || type == 77 || type == 88
        || type == 467 || type == 488)
        return 1;
    if (tr_tile_sets_basic_chest(type) || tr_tile_sets_basic_dresser(type))
        return 1;
    return 0;
}

int tr_projectile_can_kill_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    int32_t t;
    int32_t above_t;
    int16_t fx;
    int16_t fy;

    /* WorldGen.CanKillTile. WorldGen.cs 45087-45186. TileLoader is empty. */
    if (!sim || !sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y) || !tile_active_at(w, x, y))
        return 0;
    t = (int32_t)tile_type_at(w, x, y);
    if (y >= 1 && tile_active_at(w, x, y - 1)) {
        above_t = (int32_t)tile_type_at(w, x, y - 1);
        fx = tile_frame_x_at(w, x, y - 1);
        fy = tile_frame_y_at(w, x, y - 1);
        if (tr_tile_sets_is_atree_trunk(above_t) && t != above_t
            && (fx != 66 || fy < 0 || fy > 44)
            && (fx != 88 || fy < 66 || fy > 110) && fy < 198)
            return 0;
        if (above_t == 323 && t != above_t && (fx == 66 || fx == 220))
            return 0;
        if (is_container_above(above_t) && t != above_t)
            return 0;
        if (above_t == 80 && t != above_t) {
            int32_t num = fx / 18;
            if ((uint32_t)num <= 1u || (uint32_t)(num - 4) <= 1u)
                return 0;
        }
    }
    if (tr_tile_sets_boulders(t))
        return 0;
    if (t == 10)
        return 0;
    if (t == 235)
        return 0;
    if (tr_tile_sets_basic_chest(t) || tr_tile_sets_basic_dresser(t))
        return 0;
    return 1;
}

int tr_projectile_can_explode_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t t;

    /* Projectile.CanExplodeTile. Projectile.cs 57513-57560.
     * TileLoader.CanExplode is a no-op without mods. */
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y) || !tile_active_at(w, x, y))
        return 1;
    t = tile_type_at(w, x, y);
    if (t < 699 && sim->world.tile_dungeon[t])
        return 0;
    if (tr_tile_sets_basic_chest((int32_t)t))
        return 0;
    switch (t) {
    case 26:
    case 88:
    case 107:
    case 108:
    case 111:
    case 211:
    case 221:
    case 222:
    case 223:
    case 226:
    case 237:
    case 470:
    case 475:
        return 0;
    case 37:
    case 58:
        if (!sim->world.hard_mode)
            return 0;
        break;
    case 77:
        if (!sim->world.hard_mode && y >= underworld_layer(sim))
            return 0;
        break;
    case 48:
    case 232:
        if (sim->world.get_good_world)
            return 0;
        break;
    case 137:
        if (!sim->world.npc_downed_golem_boss) {
            int32_t num = tile_frame_y_at(w, x, y) / 18;
            if ((uint32_t)(num - 1) <= 3u)
                return 0;
        }
        break;
    default:
        break;
    }
    return 1;
}

static int should_wall_explode(tr_tick_sim_t *sim, float cx, float cy,
                               int32_t radius, int32_t min_i, int32_t max_i,
                               int32_t min_j, int32_t max_j)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t i, j;

    /* Projectile.ShouldWallExplode. Projectile.cs 57490-57505. */
    for (i = min_i; i <= max_i; i++) {
        for (j = min_j; j <= max_j; j++) {
            float num = fabsf((float)i - cx / 16.0f);
            float num2 = fabsf((float)j - cy / 16.0f);
            if (sqrt((double)(num * num + num2 * num2)) < (double)radius
                && tile_in_world(w, i, j) && tile_wall_at(w, i, j) == 0)
                return 1;
        }
    }
    return 0;
}

static int explode_tiles(tr_tick_sim_t *sim, float cx, float cy, int32_t radius,
                         int32_t min_i, int32_t max_i, int32_t min_j, int32_t max_j,
                         int wall_splode)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t i, j;
    int rc;

    /* Projectile.ExplodeTiles. Projectile.cs 57566-57606.
     * AchievementsHelper.CurrentlyMining is presentation.
     * NetMessage.SendData is culled at netMode 0. */
    for (i = min_i; i <= max_i; i++) {
        for (j = min_j; j <= max_j; j++) {
            float num = fabsf((float)i - cx / 16.0f);
            float num2 = fabsf((float)j - cy / 16.0f);
            int flag = 1;
            uint16_t t;
            if (sqrt((double)(num * num + num2 * num2)) >= (double)radius)
                continue;
            if (tile_in_world(w, i, j) && tile_active_at(w, i, j)) {
                flag = tr_projectile_can_explode_tile(sim, i, j);
                if (flag) {
                    t = tile_type_at(w, i, j);
                    if (tr_tile_sets_falling((int32_t)t)) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "unimplemented ExplodeTiles Falling type=%d Projectile.cs 57580",
                                                (int)t);
                    }
                    rc = tr_tick_kill_tile(sim, i, j);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            if (!flag)
                continue;
            if (wall_splode) {
                int32_t k, l;
                for (k = i - 1; k <= i + 1; k++) {
                    for (l = j - 1; l <= j + 1; l++) {
                        if (tile_in_world(w, k, l) && tile_wall_at(w, k, l) > 0) {
                            rc = tr_tick_kill_wall(sim, k, l, 0);
                            if (rc != TR_TICK_OK)
                                return rc;
                        }
                    }
                }
            }
        }
    }
    return TR_TICK_OK;
}

static int explode_cracked_tiles(tr_tick_sim_t *sim, float cx, float cy,
                                 int32_t radius, int32_t min_i, int32_t max_i,
                                 int32_t min_j, int32_t max_j)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t i, j;

    /* Projectile.ExplodeCrackedTiles. Projectile.cs 57608-57623. */
    for (i = min_i; i <= max_i; i++) {
        for (j = min_j; j <= max_j; j++) {
            float num = fabsf((float)i - cx / 16.0f);
            float num2 = fabsf((float)j - cy / 16.0f);
            if (sqrt((double)(num * num + num2 * num2)) >= (double)radius)
                continue;
            if (!tile_in_world(w, i, j) || !tile_active_at(w, i, j))
                continue;
            if (tile_type_at(w, i, j) < 699
                && sim->world.tile_cracked[tile_type_at(w, i, j)]) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented ExplodeCrackedTiles KillTile Projectile.cs 57616");
            }
        }
    }
    return TR_TICK_OK;
}

static void clamp_explode_bounds(tr_tick_sim_t *sim, int32_t *min_i, int32_t *max_i,
                                 int32_t *min_j, int32_t *max_j)
{
    if (*min_i < 0)
        *min_i = 0;
    if (*max_i > sim->world.max_tiles_x)
        *max_i = sim->world.max_tiles_x;
    if (*min_j < 0)
        *min_j = 0;
    if (*max_j > sim->world.max_tiles_y)
        *max_j = sim->world.max_tiles_y;
}

int tr_projectile_kill_explode_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t radius;
    int32_t min_i, max_i, min_j, max_j;
    float cx, cy;
    int wall;

    /* Projectile.cs 57066-57138. Owner-only. NetMessage 29 is netMode != 0. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "explode tiles has no sim");
    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;
    if (proj->type == 102 && sim->world.get_good_world && !sim->world.remix_world)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ExplodeTiles type 102 getGoodWorld Projectile.cs 57089");
    if (proj->type == 30 || proj->type == 517 || proj->type == 397
        || proj->type == 588) {
        radius = 4;
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        min_i = tr_f32_to_i32(cx / 16.0f - (float)radius);
        max_i = tr_f32_to_i32(cx / 16.0f + (float)radius);
        min_j = tr_f32_to_i32(cy / 16.0f - (float)radius);
        max_j = tr_f32_to_i32(cy / 16.0f + (float)radius);
        clamp_explode_bounds(sim, &min_i, &max_i, &min_j, &max_j);
        return explode_cracked_tiles(sim, cx, cy, radius, min_i, max_i, min_j,
                                     max_j);
    }
    if (proj->type == 28 || proj->type == 29 || proj->type == 37
        || proj->type == 108 || proj->type == 470 || proj->type == 516
        || proj->type == 519 || proj->type == 637 || proj->type == 716
        || proj->type == 718 || (proj->type >= 136 && proj->type <= 138)
        || (proj->type >= 142 && proj->type <= 144) || proj->type == 339
        || proj->type == 341 || proj->type == 780 || proj->type == 781 || proj->type == 782
        || proj->type == 804 || proj->type == 783 || proj->type == 863 || proj->type == 796
        || proj->type == 797 || proj->type == 798 || proj->type == 809) {
        radius = 3;
        if ((proj->type >= 142 && proj->type <= 144) || proj->type == 341)
            radius = 5;
        if (proj->type == 28 || proj->type == 37 || proj->type == 516
            || proj->type == 519)
            radius = 4;
        if (proj->type == 29 || proj->type == 470 || proj->type == 637 || proj->type == 796
            || proj->type == 797 || proj->type == 798 || proj->type == 809)
            radius = 7;
        if (proj->type == 108)
            radius = 10;
        if (proj->type == 716)
            radius = 3;
        if (proj->type == 718)
            radius = 5;
        /* center3 = position, or Center for 716 / 718. Projectile.cs 57119-57121. */
        cx = proj->position.x;
        cy = proj->position.y;
        if (proj->type == 716 || proj->type == 718) {
            cx = proj->position.x + (float)(proj->width / 2);
            cy = proj->position.y + (float)(proj->height / 2);
        }
        min_i = tr_f32_to_i32(cx / 16.0f - (float)radius);
        max_i = tr_f32_to_i32(cx / 16.0f + (float)radius);
        min_j = tr_f32_to_i32(cy / 16.0f - (float)radius);
        max_j = tr_f32_to_i32(cy / 16.0f + (float)radius);
        clamp_explode_bounds(sim, &min_i, &max_i, &min_j, &max_j);
        wall = should_wall_explode(sim, cx, cy, radius, min_i, max_i, min_j,
                                   max_j);
        rc = explode_tiles(sim, cx, cy, radius, min_i, max_i, min_j, max_j,
                           wall);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

int tr_projectile_scarab_explode(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t sx,
                                 int32_t sy)
{
    /* Scarab Bomb dig. Projectile.cs 56719-56741 (owner only). */
    int32_t px, py, num947, k;
    float wx, wy;
    int wall = 0;
    int rc;

    px = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) >> 4;
    py = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) >> 4;
    wx = (float)(px * 16 + 8);
    wy = (float)(py * 16 + 8);
    num947 = 15;
    if (sx == 0 || sy == 0)
        num947 = (int32_t)(15.0 * sqrt(2.0));
    for (k = 0; k < num947; k++) {
        int32_t qx = tr_f32_to_i32(wx + (float)sx * 16.0f * (float)k * 1.0f) >> 4;
        int32_t qy = tr_f32_to_i32(wy + (float)sy * 16.0f * (float)k * 1.0f) >> 4;

        if (should_wall_explode(sim, (float)(qx * 16 + 8), (float)(qy * 16 + 8), 9999,
                                qx - 1, qx + 1, qy - 1, qy + 1)) {
            wall = 1;
            break;
        }
    }
    for (k = 0; k < num947; k++) {
        int32_t qx = tr_f32_to_i32(wx + (float)sx * 16.0f * (float)k * 1.0f) >> 4;
        int32_t qy = tr_f32_to_i32(wy + (float)sy * 16.0f * (float)k * 1.0f) >> 4;

        rc = explode_tiles(sim, (float)(qx * 16 + 8), (float)(qy * 16 + 8), 9999, qx - 1,
                           qx + 1, qy - 1, qy + 1, wall);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
