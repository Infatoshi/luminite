/* Collision.SwitchTiles for projectiles. Oracle: Collision.cs:2250-2373.
 * Call sites: Projectile.cs:14038 (stepped HandleMovement), 15143
 * (post-UpdatePosition), 13370 (boulder objType 3).
 *
 * Wiring.HitSwitch / TripWire: tr_wiring_hit_switch in wiring.c, not copied.
 * Overlap with wave 45 pressure_plate.c (player objType 1 SwitchTiles plus
 * its own HitSwitch/TripWire). This file is the projectile scan and style
 * gates; integrator unifies the shared scan. */

#include "world_update_priv.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile_switch_tiles.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world/wiring.h"

static int st_unimp(tr_tick_sim_t *sim, int line, const char *fmt, ...)
{
    char buf[480];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Collision.cs:%d %s", line, buf);
}

static int float_intersect(float r1x, float r1y, float r1w, float r1h,
                           float r2x, float r2y, float r2w, float r2h)
{
    /* Utils.FloatIntersect. Collision.cs:2319. */
    return r1x < r2x + r2w && r1x + r1w > r2x && r1y < r2y + r2h
        && r1y + r1h > r2y;
}

int tr_projectile_switch_tiles(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                               int32_t width, int32_t height,
                               tr_tick_vec2_t old_pos, int32_t obj_type)
{
    /* Collision.SwitchTiles Collision.cs:2250. */
    const tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    float fw;
    float fh;
    int rc;

    if (!sim)
        return TR_TICK_ERR_ARG;
    w = wu_wc(sim);
    fw = (float)width;
    fh = (float)height;

    num = tr_f32_to_i32(pos.x / 16.0f) - 1;
    num2 = tr_f32_to_i32((pos.x + fw) / 16.0f) + 2;
    num3 = tr_f32_to_i32(pos.y / 16.0f) - 1;
    num4 = tr_f32_to_i32((pos.y + fh) / 16.0f) + 2;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            int32_t type;
            int32_t plate;
            float vx;
            float vy;
            int flag;
            int32_t num5;
            int flag2;

            if (!wu_in_array(w, i, j))
                continue;
            type = (int32_t)wu_type(w, i, j);
            /* TileLoader.SwitchTiles: vanilla returns false. Collision.cs:2275. */
            plate = tr_tile_sets_pressure_plate(type);
            if (!wu_active(w, i, j)
                || ((plate == -1 || plate == -3) && type != 210 && type != 443))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16 + 12);
            flag = 0;
            if (plate == -4) {
                /* Tile 442 ProjectilePressurePad. Collision.cs:2286-2326. */
                if (obj_type == 4) {
                    float r1x = 0.0f;
                    float r1y = 0.0f;
                    float r1w = 0.0f;
                    float r1h = 0.0f;
                    int32_t fx = wu_frame_x(w, i, j) / 22;

                    switch (fx) {
                    case 0:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16 + 16 - 10);
                        r1w = 16.0f;
                        r1h = 10.0f;
                        break;
                    case 1:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16);
                        r1w = 16.0f;
                        r1h = 10.0f;
                        break;
                    case 2:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16);
                        r1w = 10.0f;
                        r1h = 16.0f;
                        break;
                    case 3:
                        r1x = (float)(i * 16 + 16 - 10);
                        r1y = (float)(j * 16);
                        r1w = 10.0f;
                        r1h = 16.0f;
                        break;
                    default:
                        break;
                    }
                    if (float_intersect(r1x, r1y, r1w, r1h, pos.x, pos.y, fw, fh)
                        && !float_intersect(r1x, r1y, r1w, r1h,
                                            old_pos.x, old_pos.y, fw, fh)) {
                        rc = tr_wiring_hit_switch(sim, i, j);
                        if (rc != TR_TICK_OK)
                            return rc;
                        /* NetMessage.SendData 59: netMode 0 no-op. */
                        return TR_TICK_OK;
                    }
                }
                flag = 1;
            }
            if (flag || !(pos.x + fw > vx) || !(pos.x < vx + 16.0f)
                || !(pos.y + fh > vy)
                || !((double)pos.y < (double)vy + 4.01))
                continue;
            if (type == 210)
                return st_unimp(sim, 2333, "WorldGen.ExplodeMine");
            if (old_pos.x + fw > vx && old_pos.x < vx + 16.0f
                && old_pos.y + fh > vy
                && (double)old_pos.y < (double)vy + 16.01)
                continue;
            if (type == 443) {
                /* Geyser trips only for the player. Collision.cs:2339-2345. */
                if (obj_type == 1) {
                    rc = tr_wiring_hit_switch(sim, i, j);
                    if (rc != TR_TICK_OK)
                        return rc;
                    /* NetMessage.SendData 59: netMode 0 no-op. */
                }
                continue;
            }
            num5 = wu_frame_y(w, i, j) / 18;
            if (plate >= 0)
                num5 = plate;
            flag2 = 1;
            /* Styles 2/3/4/6/7 are player-only. Collision.cs:2351-2352. */
            if ((num5 == 4 || num5 == 2 || num5 == 3 || num5 == 6
                 || num5 == 7)
                && obj_type != 1)
                flag2 = 0;
            /* Style 5 is NPC-only. Collision.cs:2354-2355. */
            if (num5 == 5 && (obj_type == 1 || obj_type == 4))
                flag2 = 0;
            if (!flag2)
                continue;
            rc = tr_wiring_hit_switch(sim, i, j);
            if (rc != TR_TICK_OK)
                return rc;
            /* NetMessage.SendData 59: netMode 0 no-op. Collision.cs:2361. */
            if (num5 == 7)
                return st_unimp(sim, 2363, "WorldGen.KillTile style 7");
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}
