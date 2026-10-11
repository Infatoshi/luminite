/* Exact port of Projectile.VanillaAI aiStyle 99 (ProjAIStyleID.Yoyo).
 * Oracle: Projectile.cs 25380-25384 dispatch, AI_099_2 48749-48997,
 * OnTileCollide 14428-14451. Census ai_styles.json projectile style=99.
 *
 * Supported AI_099_2 types: 534, 541-555, 562-564, 603, 999. Counterweights
 * 556-561 take AI_099_1 and fail closed. Type 603's companion spawn and
 * types with extra NewProjectile stay fail closed. Dust.NewDust is
 * presentation; Main.rand draws that sit before it still run. SoundEngine
 * is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>
#include <string.h>

static const int32_t k_style99_types[] = {
    534,
    541, 542, 543, 544, 545, 546, 547, 548, 549, 550, 551, 552, 553, 554, 555,
    562, 563, 564,
    603, 999,
    /* Counterweights (AI_099_1). */
    556, 557, 558, 559, 560, 561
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
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 99 collide has no sim");
    if (proj->type >= 556 && proj->type <= 561) {
        /* Counterweight bounce. Projectile.cs 14429-14450. */
        const tr_tick_player_t *pl;
        int flag10 = 0;

        if (proj->owner < 0 || proj->owner >= sim->player_count)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "counterweight owner Projectile.cs 14441");
        pl = &sim->players[proj->owner];
        if (proj->velocity.x != last.x) {
            flag10 = 1;
            proj->velocity.x = last.x * -1.0f;
        }
        if (proj->velocity.y != last.y) {
            flag10 = 1;
            proj->velocity.y = last.y * -1.0f;
        }
        if (flag10) {
            float vx = player_center_x(pl) - proj_center_x(proj);
            float vy = player_center_y(pl) - proj_center_y(proj);
            float sp;

            vec_normalize(&vx, &vy);
            sp = vec_len(proj->velocity.x, proj->velocity.y);
            vx *= sp;
            vy *= sp;
            vx *= 0.25f;
            vy *= 0.25f;
            proj->velocity.x *= 0.75f;
            proj->velocity.y *= 0.75f;
            proj->velocity.x += vx;
            proj->velocity.y += vy;
            if (vec_len(proj->velocity.x, proj->velocity.y) > 6.0f) {
                proj->velocity.x *= 0.5f;
                proj->velocity.y *= 0.5f;
            }
        }
    }
    return TR_TICK_OK;
}

static int ai_099_1(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Counterweights. Projectile.AI_099_1, Projectile.cs 48512-48747. flag is
     * the constant true, so the held-item block at 48545 never runs. */
    tr_tick_player_t *pl;
    float num = 250.0f, num2 = 0.1f, num3 = 15.0f, num4 = 12.0f;
    int32_t i;
    int rc;

    if (proj->owner < 0 || proj->owner >= sim->player_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "AI_099_1 owner=%d Projectile.cs 48523",
                                (int)proj->owner);
    pl = &sim->players[proj->owner];
    proj->time_left = 6;
    num *= 0.5f;
    num3 *= 0.8f;
    num4 *= 1.5f;
    if (proj->owner == sim->world.my_player) {
        int flag2 = 0;

        for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
            const tr_tick_projectile_t *o = &sim->projectiles[i];

            if (o->active && o->owner == proj->owner && o->ai_style == 99
                && (o->type < 556 || o->type > 561))
                flag2 = 1;
        }
        if (!flag2) {
            proj->ai[0] = -1.0f;
            proj->net_update = 1;
        }
    }
    if (pl->yoyo_string)
        num += num * 0.25f + 10.0f;
    proj->rotation += 0.5f;
    if (pl->dead)
        return tr_projectile_kill(sim, proj);

    if (proj->ai[0] == 0.0f || proj->ai[0] == 1.0f) {
        int flag3 = 0;
        float vx, vy, len;

        if (proj->ai[0] == 1.0f)
            num *= 0.75f;
        num4 *= 0.5f;
        vx = player_center_x(pl) - proj_center_x(proj);
        vy = player_center_y(pl) - proj_center_y(proj);
        if ((double)vec_len(vx, vy) > (double)num * 0.9)
            flag3 = 1;
        len = vec_len(vx, vy);
        if (len > num) {
            /* Projectile.cs 48567-48621. */
            float num5 = vec_len(vx, vy) - num, num6, v2x = vy, v2y = vx, sp;
            float c3x, c3y, c4x, c4y;

            vec_normalize(&vx, &vy);
            vx *= num;
            vy *= num;
            proj->position.x = player_center_x(pl) - vx;
            proj->position.y = player_center_y(pl) - vy;
            proj->position.x -= (float)(proj->width / 2);
            proj->position.y -= (float)(proj->height / 2);
            num6 = vec_len(proj->velocity.x, proj->velocity.y);
            vec_normalize(&proj->velocity.x, &proj->velocity.y);
            if (num5 > num6 - 1.0f)
                num5 = num6 - 1.0f;
            proj->velocity.x *= num6 - num5;
            proj->velocity.y *= num6 - num5;
            c3x = proj_center_x(proj);
            c3y = proj_center_y(proj);
            c4x = player_center_x(pl);
            c4y = player_center_y(pl);
            if (c3y < c4y)
                v2y = fabsf(v2y);
            else if (c3y > c4y)
                v2y = tr_zero_minus_abs_f(v2y);
            if (c3x < c4x)
                v2x = fabsf(v2x);
            else if (c3x > c4x)
                v2x = tr_zero_minus_abs_f(v2x);
            vec_normalize(&v2x, &v2y);
            sp = vec_len(proj->velocity.x, proj->velocity.y);
            v2x *= sp;
            v2y *= sp;
            if (fabsf(proj->velocity.x) > fabsf(proj->velocity.y)) {
                float v5x = proj->velocity.x, v5y = proj->velocity.y + v2y, l5;

                vec_normalize(&v5x, &v5y);
                l5 = vec_len(proj->velocity.x, proj->velocity.y);
                v5x *= l5;
                v5y *= l5;
                if ((double)fabsf(v2x) < 0.1 || (double)fabsf(v2y) < 0.1) {
                    proj->velocity.x = v5x;
                    proj->velocity.y = v5y;
                } else {
                    proj->velocity.x = (v5x + proj->velocity.x * 2.0f) * (1.0f / 3.0f);
                    proj->velocity.y = (v5y + proj->velocity.y * 2.0f) * (1.0f / 3.0f);
                }
            } else {
                float v6x = proj->velocity.x + v2x, v6y = proj->velocity.y, l6;

                vec_normalize(&v6x, &v6y);
                l6 = vec_len(proj->velocity.x, proj->velocity.y);
                v6x *= l6;
                v6y *= l6;
                if ((double)fabsf(v2x) < 0.2 || (double)fabsf(v2y) < 0.2) {
                    proj->velocity.x = v6x;
                    proj->velocity.y = v6y;
                } else {
                    proj->velocity.x = (v6x + proj->velocity.x * 2.0f) * (1.0f / 3.0f);
                    proj->velocity.y = (v6y + proj->velocity.y * 2.0f) * (1.0f / 3.0f);
                }
            }
        }
        if (sim->world.my_player == proj->owner) {
            /* Projectile.cs 48624-48650. */
            if (pl->channel) {
                float m7x = (float)(sim->world.mouse_x - sim->world.last_mouse_x);
                float m7y = (float)(sim->world.mouse_y - sim->world.last_mouse_y);

                if (proj->velocity.x != 0.0f || proj->velocity.y != 0.0f) {
                    float pcx = player_center_x(pl), pcy = player_center_y(pl);
                    float ccx = proj_center_x(proj), ccy = proj_center_y(proj);

                    m7x *= -1.0f;
                    m7y *= -1.0f;
                    if (flag3) {
                        if (ccx < pcx && m7x < 0.0f)
                            m7x = 0.0f;
                        if (ccx > pcx && m7x > 0.0f)
                            m7x = 0.0f;
                        if (ccy < pcy && m7y < 0.0f)
                            m7y = 0.0f;
                        if (ccy > pcy && m7y > 0.0f)
                            m7y = 0.0f;
                    }
                    proj->velocity.x += m7x * num2;
                    proj->velocity.y += m7y * num2;
                    proj->net_update = 1;
                }
            } else {
                proj->ai[0] = -1.0f;
                proj->net_update = 1;
            }
        }
        {
            /* Projectile.cs 48652-48709: flag is true, so the counterweight homes. */
            float num7 = 800.0f, v8x = 0.0f, v8y = 0.0f;
            int flag4 = 0;
            int32_t j;
            tr_collision_query_t cq;

            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            cq.tile_solid = sim->world.tile_solid;
            cq.tile_solid_len = 699;
            cq.tile_solid_top = sim->world.tile_solid_top;
            cq.tile_solid_top_len = 699;
            for (j = 0; j < 200 && j < sim->npc_count; j++) {
                const tr_tick_npc_t *n = &sim->npcs[j];
                float num8, num9, num10;

                if (!(n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
                      && !n->friendly && !n->immortal))
                    continue;
                num8 = n->position.x + (float)(n->width / 2);
                num9 = n->position.y + (float)(n->height / 2);
                num10 = fabsf(proj->position.x + (float)(proj->width / 2) - num8)
                    + fabsf(proj->position.y + (float)(proj->height / 2) - num9);
                if (num10 < num7
                    && tr_collision_can_hit(&cq, proj->position.x, proj->position.y, proj->width,
                                            proj->height, n->position.x, n->position.y, n->width,
                                            n->height)
                    && (double)vec_len(num8 - player_center_x(pl), num9 - player_center_y(pl))
                        < (double)num * 0.9) {
                    num7 = num10;
                    v8x = num8;
                    v8y = num9;
                    flag4 = 1;
                }
            }
            if (flag4) {
                v8x -= proj_center_x(proj);
                v8y -= proj_center_y(proj);
                vec_normalize(&v8x, &v8y);
                v8x *= 6.0f;
                v8y *= 6.0f;
                proj->velocity.x = (proj->velocity.x * 7.0f + v8x) * (1.0f / 8.0f);
                proj->velocity.y = (proj->velocity.y * 7.0f + v8y) * (1.0f / 8.0f);
            }
        }
        if (vec_len(proj->velocity.x, proj->velocity.y) > num3) {
            vec_normalize(&proj->velocity.x, &proj->velocity.y);
            proj->velocity.x *= num3;
            proj->velocity.y *= num3;
        }
        if (vec_len(proj->velocity.x, proj->velocity.y) < num4) {
            vec_normalize(&proj->velocity.x, &proj->velocity.y);
            proj->velocity.x *= num4;
            proj->velocity.y *= num4;
        }
        return TR_TICK_OK;
    }
    {
        /* Projectile.cs 48720-48746: reel back to the owner. */
        float vx = player_center_x(pl) - proj_center_x(proj);
        float vy = player_center_y(pl) - proj_center_y(proj);
        float num11 = vec_len(vx, vy);
        float num12 = num3 * 1.5f, num13 = 12.0f;

        proj->tile_collide = 0;
        if (num11 < 40.0f || vec_has_nans(vx, vy) || num11 > 2000.0f)
            return tr_projectile_kill(sim, proj);
        vec_normalize(&vx, &vy);
        vx *= num12;
        vy *= num12;
        proj->velocity.x = (proj->velocity.x * (num13 - 1.0f) + vx) * (1.0f / num13);
        proj->velocity.y = (proj->velocity.y * (num13 - 1.0f) + vy) * (1.0f / num13);
        rc = TR_TICK_OK;
    }
    return rc;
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
    if (proj->type >= 556 && proj->type <= 561)
        return ai_099_1(sim, proj);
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
        inv = tr_player_inverse_melee_speed(sim, pl); /* Player.cs 1658 */
        num /= (1.0f + inv) / 2.0f;
        num2 = f32_from_bits(tr_proj_sets_yoyos_life_time_multiplier_bits(proj->type));
        if (num2 != -1.0f && num > num2)
            proj->ai[0] = -1.0f;
    }

    /* Projectile.cs 48773-48806. Terrarian (603) companion projectile. */
    if (proj->type == 603 && proj->owner == sim->world.my_player) {
        proj->local_ai[1] += 1.0f;
        if (proj->local_ai[1] >= 6.0f) {
            float n3 = 400.0f, vx = proj->velocity.x, vy = proj->velocity.y;
            float v2x = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 48778u);
            float v2y = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 48778u);
            float iv = 1.0f / (float)sqrt((double)(v2x * v2x + v2y * v2y)), m;
            float pcx = proj->position.x + (float)(proj->width / 2);
            float pcy = proj->position.y + (float)(proj->height / 2);
            int32_t j, ps = -1, pk = (int32_t)(proj - sim->projectiles);
            tr_collision_query_t cq;
            int rc3;

            v2x *= iv;
            v2y *= iv;
            m = (float)tr_rng_next_range(&sim->main_rand, 10, 41, 48780u) * 0.1f;
            v2x *= m;
            v2y *= m;
            if (tr_rng_next_max(&sim->main_rand, 3, 48781u) == 0) {
                v2x *= 2.0f;
                v2y *= 2.0f;
            }
            vx *= 0.25f;
            vy *= 0.25f;
            vx += v2x;
            vy += v2y;
            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            cq.tile_solid = sim->world.tile_solid;
            cq.tile_solid_len = 699;
            cq.tile_solid_top = sim->world.tile_solid_top;
            cq.tile_solid_top_len = 699;
            for (j = 0; j < 200 && j < sim->npc_count; j++) {
                const tr_tick_npc_t *n = &sim->npcs[j];
                float num4, num5, num6;

                if (!(n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
                      && !n->friendly && !n->immortal))
                    continue;
                num4 = n->position.x + (float)(n->width / 2);
                num5 = n->position.y + (float)(n->height / 2);
                num6 = fabsf(proj->position.x + (float)(proj->width / 2) - num4)
                    + fabsf(proj->position.y + (float)(proj->height / 2) - num5);
                if (num6 < n3
                    && tr_collision_can_hit(&cq, proj->position.x, proj->position.y, proj->width,
                                            proj->height, n->position.x, n->position.y,
                                            n->width, n->height)) {
                    float i2;

                    n3 = num6;
                    vx = num4 - pcx;
                    vy = num5 - pcy;
                    i2 = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                    vx = vx * i2 * 8.0f;
                    vy = vy * i2 * 8.0f;
                }
            }
            vx *= 0.8f;
            vy *= 0.8f;
            rc3 = tr_projectile_new(sim, pcx - vx, pcy - vy, vx, vy, 604, proj->damage,
                                    proj->knock_back, proj->owner, 0.0f, 0.0f, 0.0f, &ps);
            if (rc3 != TR_TICK_OK)
                return rc3;
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                sim->projectiles[ps].crit += proj->crit;
                sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
            }
            proj->local_ai[1] = 0.0f;
        }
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

    /* Projectile.cs 48840-48850: Cascade 545 / Amarok 553 fire dust (real
     * Dust.NewDust; it culls off screen). */
    if ((proj->type == 545 && tr_rng_next_max(&sim->main_rand, 6, 48841u) == 0)
        || (proj->type == 553 && tr_rng_next_max(&sim->main_rand, 2, 48846u) == 0)) {
        int32_t ds = 6000;
        int drc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                  proj->height, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

        if (drc == TR_TICK_OK)
            drc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (drc == TR_TICK_OK && proj->type == 553)
            drc = tr_npc_dust_set_f32(sim, ds, "scale", 1.6f);
        if (drc != TR_TICK_OK)
            return drc;
    }

    /* Projectile.cs 48852-48853. */
    if (pl->yoyo_string)
        num10 = num10 * 1.25f + 30.0f;

    /* Projectile.cs 48859-48870. */
    inv = tr_player_inverse_melee_speed(sim, pl); /* Player.cs 1658 */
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
