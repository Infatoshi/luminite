/* Exact port of Projectile.VanillaAI aiStyle 25 (ProjAIStyleID.Boulder).
 * Oracle: Projectile.cs 19340-19441 inline body, OnTileCollide 14766-14888.
 * Census ai_styles.json projectile style=25.
 *
 * Supported types: 99 (Boulder), 655, 727, 1005, 1013, 1014, 1021.
 * Other Boulder types fail closed. Dust, lighting, and sound are
 * presentation; dedServ plus the Dust.NewDust screen cull skip them
 * before RNG. Type 727's extra boulder-shard NewProjectile calls fail
 * closed until that spawn is ported.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style25_types[] = { 99, 655, 727, 1005, 1013, 1014, 1021 };

int tr_projectile_style25_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style25_types) / sizeof(k_style25_types[0]); i++) {
        if (k_style25_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. OOB/null catch is
     * false. A present tile that is inactive, non-solid, solid-top,
     * half-brick, sloped, or actuated is false. */
    const tr_world_t *w;
    uint32_t bits;
    uint16_t t;

    if (!sim || !sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if (t >= 699)
        return 0;
    if (!sim->world.tile_solid[t])
        return 0;
    if (sim->world.tile_solid_top[t])
        return 0;
    if (bits & TR_STATE_ACTUATED)
        return 0;
    if (bits & TR_STATE_HALF_BLOCK)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    return 1;
}

static void start_roll(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 19348-19410. Pushes a stopped boulder sideways. */
    float num218;
    int32_t i2;
    int32_t num219;
    int flag9;
    int flag10;
    int32_t cx;

    num218 = 0.5f;
    i2 = tr_f32_to_i32((proj->position.x - 8.0f) / 16.0f);
    num219 = tr_f32_to_i32(proj->position.y / 16.0f);
    flag9 = 0;
    flag10 = 0;
    if (solid_tile(sim, i2, num219) || solid_tile(sim, i2, num219 + 1))
        flag9 = 1;

    i2 = tr_f32_to_i32((proj->position.x + (float)proj->width + 8.0f) / 16.0f);
    if (solid_tile(sim, i2, num219) || solid_tile(sim, i2, num219 + 1))
        flag10 = 1;

    if (flag9) {
        proj->velocity.x = num218;
        return;
    }
    if (flag10) {
        proj->velocity.x = 0.0f - num218;
        return;
    }

    i2 = tr_f32_to_i32((proj->position.x - 8.0f - 16.0f) / 16.0f);
    num219 = tr_f32_to_i32(proj->position.y / 16.0f);
    flag9 = 0;
    flag10 = 0;
    if (solid_tile(sim, i2, num219) || solid_tile(sim, i2, num219 + 1))
        flag9 = 1;

    i2 = tr_f32_to_i32((proj->position.x + (float)proj->width + 8.0f + 16.0f)
                       / 16.0f);
    if (solid_tile(sim, i2, num219) || solid_tile(sim, i2, num219 + 1))
        flag10 = 1;

    if (flag9) {
        proj->velocity.x = num218;
        return;
    }
    if (flag10) {
        proj->velocity.x = 0.0f - num218;
        return;
    }

    i2 = tr_f32_to_i32((proj->position.x - 8.0f - 32.0f) / 16.0f);
    num219 = tr_f32_to_i32(proj->position.y / 16.0f);
    flag9 = 0;
    flag10 = 0;
    if (solid_tile(sim, i2, num219) || solid_tile(sim, i2, num219 + 1))
        flag9 = 1;

    i2 = tr_f32_to_i32((proj->position.x + (float)proj->width + 8.0f + 32.0f)
                       / 16.0f);
    if (solid_tile(sim, i2, num219) || solid_tile(sim, i2, num219 + 1))
        flag10 = 1;

    if (!flag9 && !flag10) {
        cx = tr_f32_to_i32((proj->position.x + (float)(proj->width / 2))
                           / 16.0f);
        if (cx % 2 == 0)
            flag9 = 1;
        else
            flag10 = 1;
    }
    if (flag9)
        proj->velocity.x = num218;
    else if (flag10)
        proj->velocity.x = 0.0f - num218;
}

int tr_projectile_ai_style_025(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 25 has no sim");
    if (!tr_projectile_style25_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 25 type=%d Projectile.cs 19340",
                                (int)proj->type);
    }

    /* Projectile.cs 19342-19343. */
    if (proj->type == 1013)
        proj->local_ai[0] += 1.0f;

    /* Projectile.cs 19345-19346. */
    if (proj->type == 1014)
        proj->frame = sim->world.tile_frame[665];

    /* Projectile.cs 19348-19410. */
    if (proj->ai[0] != 0.0f && proj->velocity.y <= 0.0f
        && proj->velocity.x == 0.0f)
        start_roll(sim, proj);

    /* Projectile.cs 19412-19415. */
    proj->rotation += proj->velocity.x * 0.06f;
    proj->ai[0] = 1.0f;
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;

    /* Projectile.cs 19417-19432. */
    if (proj->type == 1021) {
        if (fabsf(proj->velocity.y) <= 1.0f) {
            if (proj->velocity.x > 0.0f && (double)proj->velocity.x < 3.5)
                proj->velocity.x += 0.025f;
            if (proj->velocity.x < 0.0f && (double)proj->velocity.x > -3.5)
                proj->velocity.x -= 0.025f;
        }
    } else if (proj->velocity.y <= 6.0f) {
        if (proj->velocity.x > 0.0f && proj->velocity.x < 7.0f)
            proj->velocity.x += 0.05f;
        if (proj->velocity.x < 0.0f && proj->velocity.x > -7.0f)
            proj->velocity.x -= 0.05f;
    }

    /* Projectile.cs 19434-19437. */
    if (proj->type == 1021)
        proj->velocity.y += 0.06f;
    else
        proj->velocity.y += 0.3f;

    /* Projectile.cs 19439-19440. */
    if (proj->type == 655 && proj->wet) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int cactus_spikes(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 14853-14861 / 14868-14876: Next(3, 6) spikes 763 at
     * NextFloat-offset even angles, speed 2, damage 30, knockback 2;
     * downward ones flip to * -0.7. GetProjectileSource_FromThis stacks
     * crit / armor pen (Projectile.TML.cs 143-159). */
    int32_t num43 = tr_rng_next_range(&sim->main_rand, 3, 6, 14853u);
    float num44 = (float)tr_rng_next_double(&sim->main_rand, 14854u);
    float num45;
    size_t pk = (size_t)(proj - sim->projectiles);
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);

    for (num45 = 0.0f; num45 < 1.0f; num45 += 1.0f / (float)num43) {
        float a = (num44 + num45) * 6.28318548f;
        float vx = (float)cos((double)a) * 2.0f;
        float vy = (float)sin((double)a) * 2.0f;
        int32_t ps = 1000;
        int rc;

        if (vy > 0.0f) {
            vx *= -0.7f;
            vy *= -0.7f;
        }
        rc = tr_projectile_new(sim, cx, cy, vx, vy, 763, 30, 2.0f, sim->world.my_player, 0.0f,
                               0.0f, 0.0f, &ps);
        if (rc != TR_TICK_OK)
            return rc;
        if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
            sim->projectiles[ps].crit += proj->crit;
            sim->projectiles[ps].armor_penetration += proj->armor_penetration;
            sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
            sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_025_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int rc;
    float num36;
    float num37;
    float num38;
    float num39;
    int flag12;
    float len;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "aiStyle 25 collide has no sim");
    if (!tr_projectile_style25_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 25 type=%d Projectile.cs 14766",
                                (int)proj->type);
    }

    if (proj->type == 99 || proj->type == 1005 || proj->type == 1014) {
        /* Projectile.cs 14766-14775. Sound skipped under dedServ. */
        if (proj->velocity.y != last.y && last.y > 5.0f) {
            rc = tr_projectile_hit_tiles(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            proj->velocity.y = (0.0f - last.y) * 0.2f;
        }
        if (proj->velocity.x != last.x) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    if (proj->type == 1021) {
        /* Projectile.cs 14776-14796. */
        if (proj->velocity.y != last.y) {
            if (last.y > 4.0f) {
                rc = tr_projectile_hit_tiles(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                proj->velocity.y = (0.0f - last.y) * 0.9f;
            } else if (last.y > 0.0f) {
                proj->local_ai[1] = 999.0f;
            }
        }
        if (proj->velocity.x != last.x) {
            if (proj->local_ai[1] <= 3.0f) {
                proj->velocity.x = last.x * -0.75f;
                proj->local_ai[1] += 1.0f;
            } else {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }

    if (proj->type == 1013) {
        /* Projectile.cs 14798-14842. */
        num36 = fabsf(last.x);
        num37 = fabsf(last.y);
        num38 = 0.95f;
        num39 = 0.95f;
        if (num36 < 0.5f)
            num38 = 0.1f;
        else if (num36 < 0.75f)
            num38 = 0.25f;
        else if (num36 < 1.0f)
            num38 = 0.5f;
        if (num37 < 0.5f)
            num39 = 0.1f;
        else if (num37 < 0.75f)
            num39 = 0.25f;
        else if (num37 < 1.0f)
            num39 = 0.5f;
        flag12 = 0;
        if (proj->velocity.y != last.y) {
            if (fabsf(last.y) > 5.0f)
                flag12 = 1;
            proj->velocity.y = (0.0f - last.y) * num39;
        }
        if (proj->velocity.x != last.x) {
            if (fabsf(last.x) > 5.0f)
                flag12 = 1;
            proj->velocity.x = (0.0f - last.x) * num38;
        }
        if (flag12) {
            proj->local_ai[1] += 1.0f;
            rc = tr_projectile_hit_tiles(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                   + proj->velocity.y * proj->velocity.y));
        if (len < 0.1f && proj->local_ai[0] > 50.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->local_ai[1] > 20.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    if (proj->type == 727) {
        /* Rolling cactus. Projectile.cs 14844-14878. Sound skipped. */
        if (proj->velocity.y != last.y && last.y > 5.0f) {
            rc = tr_projectile_hit_tiles(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            proj->velocity.y = (0.0f - last.y) * 0.65f;
            if (proj->owner == sim->world.my_player) {
                rc = cactus_spikes(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->velocity.x != last.x) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            if (proj->owner == sim->world.my_player) {
                rc = cactus_spikes(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }

    if (proj->type == 655) {
        /* Projectile.cs 14880-14888. */
        if (proj->velocity.y != last.y && last.y > 5.0f) {
            rc = tr_projectile_hit_tiles(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            proj->velocity.y = (0.0f - last.y) * 0.2f;
        }
        if (proj->velocity.x != last.x) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented OnTileCollide aiStyle 25 type=%d Projectile.cs 14766",
                            (int)proj->type);
}
