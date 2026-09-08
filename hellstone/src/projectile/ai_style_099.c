/* Exact port of Projectile.VanillaAI aiStyle 99 (ProjAIStyleID.Yoyo).
 * Oracle: Projectile.cs 25380-25384 dispatch, AI_099_2 48749-48997,
 * OnTileCollide 14428-14451. Census ai_styles.json projectile style=99.
 *
 * Supported AI_099_2 types: 534, 541-555, 562-564, 603, 999. Counterweights
 * 556-561 take AI_099_1 and fail closed. Type 603's companion spawn and
 * types with extra NewProjectile stay fail closed. Dust.NewDust is
 * presentation; Main.rand draws that sit before it still run. SoundEngine
 * is skipped under Main.dedServ. inverseMeleeSpeed is 1 after step restore
 * ResetDamageClassData (LuminiteTickStep.cs 104-116).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>
#include <string.h>

static const int32_t k_style99_types[] = {
    534,
    541, 542, 543, 544, 545, 546, 547, 548, 549, 550, 551, 552, 553, 554, 555,
    562, 563, 564,
    603, 999
};

int tr_projectile_style99_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style99_types) / sizeof(k_style99_types[0]); i++) {
        if (k_style99_types[i] == type)
            return 1;
    }
    return 0;
}

static float f32_from_bits(uint32_t bits)
{
    float v;
    memcpy(&v, &bits, sizeof(v));
    return v;
}

static float vec_len(float x, float y)
{
    return (float)sqrt((double)(x * x + y * y));
}

static int vec_has_nans(float x, float y)
{
    /* Utils.HasNaNs / Vector2.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static void vec_normalize(float *x, float *y)
{
    /* FNA Vector2.Normalize. */
    float inv;
    inv = 1.0f / vec_len(*x, *y);
    *x *= inv;
    *y *= inv;
}

static float fmin_f(float a, float b)
{
    return a < b ? a : b;
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float proj_center_x(const tr_tick_projectile_t *proj)
{
    return proj->position.x + (float)(proj->width / 2);
}

static float proj_center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static float inverse_melee_speed(void)
{
    /* Player.inverseMeleeSpeed => 1 / GetTotalAttackSpeed(Melee).
     * Step restore calls ResetDamageClassData, so melee attackSpeed is 1.
     * Player.cs 1658, Player.TML.cs 334-345, LuminiteTickStep.cs 104-116. */
    return 1.0f;
}

static int change_dir(tr_tick_sim_t *sim, tr_tick_player_t *pl, int32_t dir)
{
    float mounted_x;

    /* Player.ChangeDir. Player.cs 35069-35101. */
    if (dir == pl->direction)
        return TR_TICK_OK;
    if (pl->pulley && pl->pulley_dir == 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ChangeDir pulleyDir=2 Player.cs 35078");
    }
    pl->direction = dir;
    pl->composite_back_arm.rotation *= -1.0f;
    pl->composite_front_arm.rotation *= -1.0f;
    pl->item_rotation *= -1.0f;
    /* MountedCenter.X: position.X + (float)(width / 2). Player.cs 2304-2306.
     * HeightOffsetHitboxCenter is 0 with an inactive mount. */
    mounted_x = pl->position.x + (float)(pl->width / 2);
    pl->item_location.x = mounted_x + (mounted_x - pl->item_location.x);
    return TR_TICK_OK;
}

static int set_dummy_item_time(tr_tick_player_t *pl, int32_t frames)
{
    /* Player.SetDummyItemTime. Player.cs 3096-3100. */
    pl->item_animation = frames;
    pl->item_time = frames;
    pl->item_time_max = frames + 1;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_099_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    /* Projectile.cs 14428-14451. Regular yoyos no-op; counterweights bounce. */
    (void)last;
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 99 collide has no sim");
    if (proj->type >= 556 && proj->type <= 561) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide counterweight type=%d Projectile.cs 14429",
                                (int)proj->type);
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_099(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int flag;
    int flag2;
    int flag3;
    int flag4;
    int rc;
    int32_t i;
    float num;
    float num2;
    float num7;
    float num8;
    float num9;
    float num10;
    float inv;
    float scale;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 99 has no sim");

    /* Projectile.cs 25380-25384. Counterweights use AI_099_1. */
    if (proj->type >= 556 && proj->type <= 561) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_099_1 type=%d Projectile.cs 25381",
                                (int)proj->type);
    }
    if (!tr_projectile_style99_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 99 type=%d Projectile.cs 25383",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 99 owner=%d Projectile.cs 48757",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];

    /* Projectile.cs 48751-48755. */
    flag = 0;
    for (i = 0; i < proj->who_am_i; i++) {
        if (i >= sim->projectile_count)
            break;
        if (sim->projectiles[i].active
            && sim->projectiles[i].owner == proj->owner
            && sim->projectiles[i].type == proj->type)
            flag = 1;
    }

    /* Projectile.cs 48757-48770. */
    if (proj->owner == sim->world.my_player) {
        proj->local_ai[0] += 1.0f;
        if (flag)
            proj->local_ai[0] += (float)tr_rng_next_range(&sim->main_rand, 10, 31,
                                                          48760u)
                * 0.1f;
        num = proj->local_ai[0] / 60.0f;
        inv = inverse_melee_speed();
        num /= (1.0f + inv) / 2.0f;
        num2 = f32_from_bits(tr_proj_sets_yoyos_life_time_multiplier_bits(proj->type));
        if (num2 != -1.0f && num > num2)
            proj->ai[0] = -1.0f;
    }

    /* Projectile.cs 48773-48806. Terrarian (603) companion projectile. */
    if (proj->type == 603 && proj->owner == sim->world.my_player) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_099_2 type=603 NewProjectile Projectile.cs 48773");
    }

    /* Projectile.cs 48808-48810. */
    flag2 = 0;
    if (proj->type >= 556 && proj->type <= 561)
        flag2 = 1;

    /* Projectile.cs 48812-48815. */
    if (pl->dead) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 48817-48828. */
    if (!flag2 && !flag) {
        pl->held_proj = proj->who_am_i;
        set_dummy_item_time(pl, 2);
        if (proj->position.x + (float)(proj->width / 2)
            > pl->position.x + (float)(pl->width / 2)) {
            rc = change_dir(sim, pl, 1);
            if (rc != TR_TICK_OK)
                return rc;
            proj->direction = 1;
        } else {
            rc = change_dir(sim, pl, -1);
            if (rc != TR_TICK_OK)
                return rc;
            proj->direction = -1;
        }
    }

    /* Projectile.cs 48830-48831. Kill does not return. */
    if (vec_has_nans(proj->velocity.x, proj->velocity.y)) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 48833-48839. */
    proj->time_left = 6;
    num7 = 10.0f;
    num8 = 10.0f;
    num9 = 3.0f;
    num10 = 200.0f;
    num10 = f32_from_bits(tr_proj_sets_yoyos_maximum_range_bits(proj->type));
    num8 = f32_from_bits(tr_proj_sets_yoyos_top_speed_bits(proj->type));

    /* Projectile.cs 48840-48850. Next sits before NewDust. */
    if (proj->type == 545) {
        (void)tr_rng_next_max(&sim->main_rand, 6, 48841u);
    } else if (proj->type == 553) {
        (void)tr_rng_next_max(&sim->main_rand, 2, 48846u);
    }

    /* Projectile.cs 48852-48853. */
    if (pl->yoyo_string)
        num10 = num10 * 1.25f + 30.0f;

    /* Projectile.cs 48859-48870. */
    inv = inverse_melee_speed();
    scale = (1.0f + inv * 3.0f) / 4.0f;
    num10 /= scale;
    num8 /= scale;
    num7 = 14.0f - num8 / 2.0f;
    if (num7 < 1.0f)
        num7 = 1.0f;
    if (num7 < 1.01f)
        num7 = 1.01f;
    num9 = 5.0f + num8 / 2.0f;
    if (flag)
        num9 += 20.0f;

    if (proj->ai[0] >= 0.0f) {
        float vx;
        float vy;
        float dx;
        float dy;
        float dist;

        /* Projectile.cs 48877-48878. */
        if (vec_len(proj->velocity.x, proj->velocity.y) > num8) {
            proj->velocity.x *= 0.98f;
            proj->velocity.y *= 0.98f;
        }

        flag3 = 0;
        flag4 = 0;
        dx = player_center_x(pl) - proj_center_x(proj);
        dy = player_center_y(pl) - proj_center_y(proj);
        dist = vec_len(dx, dy);
        if (dist > num10) {
            flag3 = 1;
            if ((double)dist > (double)num10 * 1.3)
                flag4 = 1;
        }

        /* Projectile.cs 48889-48922. */
        if (proj->owner == sim->world.my_player) {
            if (!pl->channel || pl->stoned || pl->frozen) {
                proj->ai[0] = -1.0f;
                proj->ai[1] = 0.0f;
                proj->net_update = 1;
            } else {
                float x;
                float y;
                float mx;
                float my;
                float mlen;

                mx = (float)sim->world.mouse_x;
                my = (float)sim->world.mouse_y;
                /* ReverseGravitySupport. Main.cs 2900-2904. */
                if (sim->players[sim->world.my_player].grav_dir == -1.0f)
                    my = (float)sim->world.screen_height - my;
                x = mx + sim->world.screen_position.x;
                y = my + sim->world.screen_position.y;
                vx = x - player_center_x(pl);
                vy = y - player_center_y(pl);
                mlen = vec_len(vx, vy);
                if (mlen > num10) {
                    vec_normalize(&vx, &vy);
                    vx *= num10;
                    vy *= num10;
                    x = player_center_x(pl) + vx;
                    y = player_center_y(pl) + vy;
                }
                if (proj->ai[0] != x || proj->ai[1] != y) {
                    vx = x - player_center_x(pl);
                    vy = y - player_center_y(pl);
                    mlen = vec_len(vx, vy);
                    if (mlen > num10 - 1.0f) {
                        vec_normalize(&vx, &vy);
                        vx *= num10 - 1.0f;
                        vy *= num10 - 1.0f;
                        x = player_center_x(pl) + vx;
                        y = player_center_y(pl) + vy;
                    }
                    proj->ai[0] = x;
                    proj->ai[1] = y;
                    proj->net_update = 1;
                }
            }
        }

        /* Projectile.cs 48925-48928. */
        if (flag4 && proj->owner == sim->world.my_player) {
            proj->ai[0] = -1.0f;
            proj->net_update = 1;
        }

        /* Projectile.cs 48930-48978. */
        if (proj->ai[0] >= 0.0f) {
            float tx;
            float ty;
            float n13;
            float n14;

            if (flag3) {
                num7 /= 2.0f;
                num8 *= 2.0f;
                if (proj_center_x(proj) > player_center_x(pl) && proj->velocity.x > 0.0f)
                    proj->velocity.x *= 0.5f;
                if (proj_center_y(proj) > player_center_y(pl) && proj->velocity.y > 0.0f)
                    proj->velocity.y *= 0.5f;
                if (proj_center_x(proj) < player_center_x(pl) && proj->velocity.x < 0.0f)
                    proj->velocity.x *= 0.5f;
                if (proj_center_y(proj) < player_center_y(pl) && proj->velocity.y < 0.0f)
                    proj->velocity.y *= 0.5f;
            }

            tx = proj->ai[0] - proj_center_x(proj);
            ty = proj->ai[1] - proj_center_y(proj);
            if (flag3)
                num7 = 1.0f;
            (void)vec_len(proj->velocity.x, proj->velocity.y);
            n13 = vec_len(tx, ty);
            if (n13 > num9) {
                vec_normalize(&tx, &ty);
                n14 = fmin_f(n13 / 2.0f, num8);
                if (flag3)
                    n14 = fmin_f(n14, num8 / 2.0f);
                tx *= n14;
                ty *= n14;
                /* FNA Vector2 / float is *(1f/divider). */
                {
                    float inv7 = 1.0f / num7;
                    proj->velocity.x = (proj->velocity.x * (num7 - 1.0f) + tx) * inv7;
                    proj->velocity.y = (proj->velocity.y * (num7 - 1.0f) + ty) * inv7;
                }
            } else if (flag) {
                if ((double)vec_len(proj->velocity.x, proj->velocity.y)
                    < (double)num8 * 0.6) {
                    float inv7;
                    tx = proj->velocity.x;
                    ty = proj->velocity.y;
                    vec_normalize(&tx, &ty);
                    tx *= num8 * 0.6f;
                    ty *= num8 * 0.6f;
                    inv7 = 1.0f / num7;
                    proj->velocity.x = (proj->velocity.x * (num7 - 1.0f) + tx) * inv7;
                    proj->velocity.y = (proj->velocity.y * (num7 - 1.0f) + ty) * inv7;
                }
            } else {
                proj->velocity.x *= 0.8f;
                proj->velocity.y *= 0.8f;
            }

            if (flag && !flag3
                && (double)vec_len(proj->velocity.x, proj->velocity.y)
                    < (double)num8 * 0.6) {
                vec_normalize(&proj->velocity.x, &proj->velocity.y);
                proj->velocity.x *= num8 * 0.6f;
                proj->velocity.y *= num8 * 0.6f;
            }
        }
    } else {
        float vx;
        float vy;
        float num15;

        /* Projectile.cs 48980-48993. */
        num7 = (float)tr_f64_to_i32((double)num7 * 0.8);
        num8 *= 1.5f;
        proj->tile_collide = 0;
        vx = player_center_x(pl) - proj_center_x(proj);
        vy = player_center_y(pl) - proj_center_y(proj);
        num15 = vec_len(vx, vy);
        if (num15 < num8 + 10.0f || num15 == 0.0f || num15 > 2000.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            vec_normalize(&vx, &vy);
            vx *= num8;
            vy *= num8;
            {
                float inv7 = 1.0f / num7;
                proj->velocity.x = (proj->velocity.x * (num7 - 1.0f) + vx) * inv7;
                proj->velocity.y = (proj->velocity.y * (num7 - 1.0f) + vy) * inv7;
            }
        }
    }

    /* Projectile.cs 48996. */
    proj->rotation += 0.45f;
    return TR_TICK_OK;
}
