/* Exact port of Projectile.AI_007_GrapplingHooks.
 * Oracle: Projectile.cs 18027-18029 dispatch, body 36931-37241.
 * Census types: 13, 32, 73, 74, 165, 230-235, 256, 315, 322, 331, 332, 372,
 * 396, 403, 446, 486-489, 646-649, 652, 753, 865, 935.
 *
 * Lighting.AddLight, PlotTileLine, and SoundEngine are presentation.
 * WorldGen.KillTile(fail, effectOnly) is dust; Dust.NewDust is culled
 * off-screen before RNG. Furniture and genRand dust types fail closed.
 * ProjectileLoader hook methods are no-ops without mods.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style7_types[] = {
    13, 32, 73, 74, 165, 230, 231, 232, 233, 234, 235, 256, 315, 322, 331,
    332, 372, 396, 403, 446, 486, 487, 488, 489, 646, 647, 648, 649, 652,
    753, 865, 935
};

int tr_projectile_style7_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style7_types) / sizeof(k_style7_types[0]); i++) {
        if (k_style7_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int16_t tile_frame_y(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_y;
}

static int32_t to_tile_coord(float v)
{
    /* Utils.ToTileCoordinates. Utils.cs 1035. */
    return tr_f32_to_i32(v) >> 4;
}

static int point_in(const int32_t *xs, const int32_t *ys, int32_t n,
                    int32_t x, int32_t y)
{
    int32_t i;
    for (i = 0; i < n; i++) {
        if (xs[i] == x && ys[i] == y)
            return 1;
    }
    return 0;
}

static int can_latch(const tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                     int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t t;
    int vanilla;

    /* Projectile.cs 37228-37240. GrappleCanLatchOnTo is null without mods. */
    w = &sim->ck->world;
    t = tile_type_at(w, x, y);
    vanilla = tr_tile_sets_main_tile_solid((int32_t)t) || t == 314
        || (proj->type == 865 && tr_tile_sets_is_atree_trunk((int32_t)t))
        || (proj->type == 865 && t == 323);
    return vanilla && tile_nactive(w, x, y);
}

static int kill_tile_latch_fx(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t t;

    /* WorldGen.KillTile fail:true effectOnly:true. WorldGen.cs 46207-46384.
     * Sounds skipped under dedServ. Dust.NewDust is culled off-screen.
     * Furniture mutates before the effectOnly return; those types fail closed.
     * Types that draw genRand before NewDust also fail closed. */
    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return TR_TICK_OK;
    if ((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) == 0)
        return TR_TICK_OK;
    t = tile_type_at(w, x, y);
    if (t == 128 || t == 269 || t == 334 || t == 395 || t == 471 || t == 520
        || t == 470 || t == 475) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 KillTile type=%d Projectile.cs 37132",
                                (int)t);
    }
    if (t == 34 || t == 42 || t == 171 || t == 314 || t == 370 || t == 583
        || t == 584 || t == 641) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 KillTile genRand type=%d Projectile.cs 37132",
                                (int)t);
    }
    return TR_TICK_OK;
}

static int apply_visual_hitbox(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               int32_t x, int32_t y)
{
    const tr_world_t *w;
    int32_t rx, ry, rw, rh;
    uint16_t t;

    /* WorldGen.GetTileVisualHitbox. WorldGen.cs 49045-49061. */
    w = &sim->ck->world;
    if (!tile_nactive(w, x, y))
        return TR_TICK_OK;
    rx = x * 16;
    ry = y * 16;
    rw = 16;
    rh = 16;
    t = tile_type_at(w, x, y);
    if (t == 323)
        rx += (int32_t)tile_frame_y(w, x, y);
    if (tile_half(w, x, y)) {
        ry += 8;
        rh = 8;
    }
    /* Rectangle.Center then Entity.Center setter. */
    proj->position.x = (float)(rx + rw / 2) - (float)(proj->width / 2);
    proj->position.y = (float)(ry + rh / 2) - (float)(proj->height / 2);
    return TR_TICK_OK;
}

static int range_exceeded(const tr_tick_projectile_t *proj, float dist)
{
    int32_t t = proj->type;

    /* Projectile.cs 37006-37021. GrappleOutOfRange is false without mods. */
    if ((dist > 300.0f && t == 13) || (dist > 400.0f && t == 32)
        || (dist > 440.0f && t == 73) || (dist > 440.0f && t == 74)
        || (dist > 375.0f && t == 165) || (dist > 350.0f && t == 256)
        || (dist > 500.0f && t == 315) || (dist > 550.0f && t == 322)
        || (dist > 400.0f && t == 331) || (dist > 550.0f && t == 332)
        || (dist > 400.0f && t == 372) || (dist > 300.0f && t == 396)
        || (dist > 550.0f && t >= 646 && t <= 649)
        || (dist > 600.0f && t == 652) || (dist > 300.0f && t == 865)
        || (dist > 500.0f && t == 935)
        || (dist > 480.0f && t >= 486 && t <= 489)
        || (dist > 500.0f && t == 446))
        return 1;
    if (t >= 230 && t <= 235) {
        int32_t num8 = 300 + (t - 230) * 30;
        if (dist > (float)num8)
            return 1;
        return 0;
    }
    if (t == 753) {
        if (dist > 420.0f)
            return 1;
        return 0;
    }
    return 0;
}

static float retreat_speed(const tr_tick_projectile_t *proj)
{
    int32_t t = proj->type;
    float num19 = 11.0f;

    /* Projectile.cs 37160-37194. GrappleRetreatSpeed is a no-op without mods. */
    if (t == 32)
        num19 = 15.0f;
    if (t == 73 || t == 74)
        num19 = 17.0f;
    if (t == 315)
        num19 = 20.0f;
    if (t == 322)
        num19 = 22.0f;
    if (t >= 230 && t <= 235)
        num19 = 11.0f + (float)(t - 230) * 0.75f;
    if (t == 753)
        num19 = 15.0f;
    if (t == 446)
        num19 = 20.0f;
    if (t >= 486 && t <= 489)
        num19 = 18.0f;
    if (t >= 646 && t <= 649)
        num19 = 24.0f;
    if (t == 652)
        num19 = 24.0f;
    if (t == 332)
        num19 = 17.0f;
    return num19;
}

static int hook_limit(int32_t type)
{
    int32_t num17 = 3;

    /* Projectile.cs 37099-37113. NumGrappleHooks is a no-op without mods. */
    if (type == 165)
        num17 = 8;
    if (type == 256)
        num17 = 2;
    if (type == 372)
        num17 = 2;
    if (type == 652)
        num17 = 1;
    if (type >= 646 && type <= 649)
        num17 = 4;
    return num17;
}

static int kill_other_latched(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t n;
    int rc;

    /* Projectile.cs 37092-37097. Dual hooks drop every other latched hook. */
    for (n = 0; n < TR_TICK_CS_MAX_PROJECTILES; n++) {
        tr_tick_projectile_t *other;
        if (n >= sim->projectile_count)
            break;
        if (n == proj->who_am_i)
            continue;
        other = &sim->projectiles[n];
        if (other->active && other->owner == proj->owner && other->ai_style == 7
            && other->ai[0] == 2.0f) {
            rc = tr_projectile_kill(sim, other);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int kill_oldest_over_limit(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num14 = 0;
    int32_t num15 = -1;
    int32_t num16 = 100000;
    int32_t num17;
    int32_t n;
    int rc;

    /* Projectile.cs 37098-37129. */
    num17 = hook_limit(proj->type);
    for (n = 0; n < TR_TICK_CS_MAX_PROJECTILES; n++) {
        tr_tick_projectile_t *other;
        if (n >= sim->projectile_count)
            break;
        other = &sim->projectiles[n];
        if (other->active && other->owner == proj->owner
            && other->ai_style == 7) {
            if (other->time_left < num16) {
                num15 = n;
                num16 = other->time_left;
            }
            num14++;
        }
    }
    if (num14 > num17) {
        if (num15 < 0 || num15 >= sim->projectile_count)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_007 oldest hook slot Projectile.cs 37129");
        rc = tr_projectile_kill(sim, &sim->projectiles[num15]);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_007(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    float mcx, mcy;
    float vecx, vecy;
    float num, num2, num3;
    int rc;
    int32_t owner;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 7 has no sim");
    if (!tr_projectile_style7_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 7 type=%d Projectile.cs 36931",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 owner=%d Projectile.cs 36933",
                                (int)owner);
    pl = &sim->players[owner];

    /* Projectile.cs 36933-36936. */
    if (pl->dead || pl->stoned || pl->webbed || pl->frozen) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Player.MountedCenter. Player.cs 2304-2306. HeightOffsetHitboxCenter is
     * 0 when mount and portable stool are unused. */
    mcx = pl->position.x + (float)(pl->width / 2);
    mcy = pl->position.y + 21.0f;
    vecx = proj->position.x + (float)proj->width * 0.5f;
    vecy = proj->position.y + (float)proj->height * 0.5f;
    num = mcx - vecx;
    num2 = mcy - vecy;
    num3 = (float)sqrt((double)(num * num + num2 * num2));
    proj->rotation = (float)atan2((double)num2, (double)num) - 1.57f;
    if (proj->ai[0] == 2.0f && proj->type == 865) {
        float num4 = (float)(3.14159265358979323846 / 2.0);
        int32_t num5 = (int32_t)round((double)(proj->rotation / num4));
        proj->rotation = (float)num5 * num4;
    }

    if (sim->world.my_player == owner) {
        const tr_world_t *w = &sim->ck->world;
        int32_t num6 = tr_f32_to_i32(vecx / 16.0f);
        int32_t num7 = tr_f32_to_i32(vecy / 16.0f);
        if (num6 > 0 && num7 > 0 && num6 < sim->world.max_tiles_x
            && num7 < sim->world.max_tiles_y && tile_nactive(w, num6, num7)
            && tr_tile_sets_cracked_bricks((int32_t)tile_type_at(w, num6, num7))) {
            if (tr_rng_next_max(&sim->main_rand, 16, 36953u) == 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_007 cracked KillTile Projectile.cs 36954");
            }
        }
    }

    if (num3 > 2500.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type == 256)
        proj->rotation = (float)atan2((double)num2, (double)num) + 3.9250002f;

    if (proj->type == 446) {
        /* Lighting.AddLight and PlotTileLine are presentation. Projectile.cs
         * 36967-36973. */
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 28.0f)
            proj->local_ai[0] = 0.0f;
    }

    if (proj->type == 652 && ++proj->frame_counter >= 7) {
        int32_t frames;
        proj->frame_counter = 0;
        frames = 0;
        if (proj->type >= 0 && proj->type < 1022)
            frames = sim->world.proj_frames[proj->type];
        if (++proj->frame >= frames)
            proj->frame = 0;
    }

    /* Types 646-649: Lighting.AddLight and PlotTileLine. Projectile.cs
     * 36982-37003. Presentation. */

    if (proj->ai[0] == 0.0f) {
        int32_t skip_x[256];
        int32_t skip_y[256];
        int32_t skip_n = 0;
        float vector3x, vector3y, vector4x, vector4y;
        int32_t num10, num11, num12, num13;
        int32_t l, m, i;

        if (range_exceeded(proj, num3))
            proj->ai[0] = 1.0f;

        vector3x = vecx - 5.0f;
        vector3y = vecy - 5.0f;
        vector4x = vecx + 5.0f;
        vector4y = vecy + 5.0f;
        num10 = to_tile_coord(vector3x - 16.0f);
        num11 = to_tile_coord(vector4x + 32.0f);
        num12 = to_tile_coord(vector3y - 16.0f);
        num13 = to_tile_coord(vector4y + 32.0f);
        if (num10 < 0)
            num10 = 0;
        if (num11 > sim->world.max_tiles_x)
            num11 = sim->world.max_tiles_x;
        if (num12 < 0)
            num12 = 0;
        if (num13 > sim->world.max_tiles_y)
            num13 = sim->world.max_tiles_y;

        /* Projectile.cs 37045-37063. Platform / minecart skip list. */
        for (i = 0; i < pl->grap_count; i++) {
            int32_t gi;
            tr_tick_projectile_t *gp;
            int32_t ptx, pty;
            uint16_t gt;
            int32_t j, k;

            if (i < 0 || i >= 20)
                break;
            gi = pl->grappling[i];
            if (gi < 0 || gi >= sim->projectile_count)
                continue;
            gp = &sim->projectiles[gi];
            if (gp->ai_style != 7 || gp->ai[0] != 2.0f)
                continue;
            ptx = to_tile_coord(gp->position.x + (float)(gp->width / 2));
            pty = to_tile_coord(gp->position.y + (float)(gp->height / 2));
            gt = tile_type_at(&sim->ck->world, ptx, pty);
            if (gt != 314 && !tr_tile_sets_platforms((int32_t)gt))
                continue;
            for (j = -2; j <= 2; j++) {
                for (k = -2; k <= 2; k++) {
                    int32_t px = ptx + j;
                    int32_t py = pty + k;
                    uint16_t t2 = tile_type_at(&sim->ck->world, px, py);
                    if (t2 == 314 || tr_tile_sets_platforms((int32_t)t2)) {
                        if (skip_n >= 256)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                    "AI_007 skip list Projectile.cs 37060");
                        skip_x[skip_n] = px;
                        skip_y[skip_n] = py;
                        skip_n++;
                    }
                }
            }
        }

        for (l = num10; l < num11; l++) {
            for (m = num12; m < num13; m++) {
                float vector5x = (float)(l * 16);
                float vector5y = (float)(m * 16);
                uint16_t tile_t;

                if (!(vector3x + 10.0f > vector5x) || !(vector3x < vector5x + 16.0f)
                    || !(vector3y + 10.0f > vector5y)
                    || !(vector3y < vector5y + 16.0f))
                    continue;
                if (!can_latch(sim, proj, l, m)
                    || point_in(skip_x, skip_y, skip_n, l, m))
                    continue;
                tile_t = tile_type_at(&sim->ck->world, l, m);
                if (proj->type == 403 && tile_t != 314)
                    continue;
                if (pl->black_listed_tile_coords_for_grappling > 0) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_007 IsBlacklistedForGrappling Projectile.cs 37078");
                }

                if (pl->grap_count < 10) {
                    pl->grappling[pl->grap_count] = proj->who_am_i;
                    pl->grap_count++;
                }

                if (sim->world.my_player != owner)
                    continue;

                if (proj->type == 73 || proj->type == 74) {
                    rc = kill_other_latched(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                } else {
                    rc = kill_oldest_over_limit(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                }

                rc = kill_tile_latch_fx(sim, l, m);
                if (rc != TR_TICK_OK)
                    return rc;
                /* SoundEngine.PlaySound skipped under dedServ. Projectile.cs 37133. */
                proj->velocity.x = 0.0f;
                proj->velocity.y = 0.0f;
                proj->ai[0] = 2.0f;
                proj->position.x = (float)(l * 16 + 8 - proj->width / 2);
                proj->position.y = (float)(m * 16 + 8 - proj->height / 2);
                rc = apply_visual_hitbox(sim, proj, l, m);
                if (rc != TR_TICK_OK)
                    return rc;
                proj->damage = 0;
                proj->net_update = 1;
                if (sim->world.my_player == owner) {
                    if (proj->type == 935) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "unimplemented AI_007 DoQueenSlimeHookTeleport Projectile.cs 37147");
                    }
                    /* NetMessage.SendData is net-only. Projectile.cs 37149. */
                }
                break;
            }
            if (proj->ai[0] == 2.0f)
                break;
        }
    } else if (proj->ai[0] == 1.0f) {
        float num19 = retreat_speed(proj);

        if (num3 < 24.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }

        num3 = num19 / num3;
        num *= num3;
        num2 *= num3;
        proj->velocity.x = num;
        proj->velocity.y = num2;
    } else if (proj->ai[0] == 2.0f) {
        int32_t px = to_tile_coord(proj->position.x + (float)(proj->width / 2));
        int32_t py = to_tile_coord(proj->position.y + (float)(proj->height / 2));
        int flag = 1;

        if (can_latch(sim, proj, px, py))
            flag = 0;
        if (flag) {
            proj->ai[0] = 1.0f;
        } else if (pl->grap_count < 10) {
            pl->grappling[pl->grap_count] = proj->who_am_i;
            pl->grap_count++;
        }
    }
    return TR_TICK_OK;
}
