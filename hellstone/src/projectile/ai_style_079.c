/* Exact port of Projectile.VanillaAI aiStyle 79 (Martian Saucer deathray).
 * Oracle: Projectile.cs 23517-23590. Census ai_styles.json projectile
 * style=79 type 447.
 *
 * Supported type: 447. The ray hangs under its saucer part (ai[0] - 1),
 * reaches down to the first solid tile at or below the target's feet, and
 * Kill()s once the part is gone or (for 395) leaves its firing window.
 * No Kill visual arm (Projectile.cs 50708-57404).
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <math.h>

int tr_projectile_style79_supported_type(int32_t type)
{
    return type == 447;
}

static int solid_nactive(tr_tick_sim_t *sim, int32_t x, int32_t y, int *out)
{
    /* tile.nactive() && tileSolid && !tileSolidTop. Main.tile throws out
     * of range; fail closed there. */
    const tr_world_t *w = &sim->ck->world;
    size_t id;
    uint32_t bits;
    int32_t t;

    if (x < 0 || y < 0 || x >= sim->world.max_tiles_x || y >= sim->world.max_tiles_y)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "aiStyle 79 Main.tile[%d, %d] out of range Projectile.cs 23544",
                                (int)x, (int)y);
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    t = (int32_t)w->tile_type[id];
    *out = (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0 && t < 699
        && sim->world.tile_solid[t] && !sim->world.tile_solid_top[t];
    return TR_TICK_OK;
}

int tr_projectile_ai_style_079(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num647 = (int32_t)proj->ai[0] - 1;
    const tr_tick_npc_t *n8;
    float ncx, ncy, num648, num649;
    int32_t num650, num651, num652 = 0, num654;
    int solid;
    int rc;
    int32_t k;

    if (!tr_projectile_style79_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 79 type=%d Projectile.cs 23517",
                                (int)proj->type);
    /* Projectile.cs 23518-23526. */
    if (proj->ai[0] == 0.0f)
        return tr_projectile_kill(sim, proj);
    if (num647 < 0 || num647 >= 200)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "aiStyle 79 Main.npc[%d] out of range Projectile.cs 23520",
                                (int)num647);
    n8 = &sim->npcs[num647];
    if ((!n8->active || n8->type != 392)
        && (!n8->active || n8->type != 395 || !(fmodf(n8->ai[3], 120.0f) >= 60.0f)
            || n8->ai[0] != 2.0f))
        return tr_projectile_kill(sim, proj);

    ncx = n8->position.x + (float)(n8->width / 2);
    ncy = n8->position.y + (float)(n8->height / 2);
    num648 = ncy + 46.0f;
    num649 = num648;
    {
        /* Projectile.cs 23531-23538. */
        int32_t target = n8->target;
        const tr_tick_player_t *p6;

        if (n8->type == 392) {
            int32_t m = (int32_t)n8->ai[0];

            if (m < 0 || m >= 200)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "aiStyle 79 Main.npc[%d] out of range Projectile.cs 23534",
                                        (int)m);
            target = sim->npcs[m].target;
        }
        if (target < 0 || target > 255)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "aiStyle 79 Main.player[%d] Projectile.cs 23536", (int)target);
        if (target < sim->player_count && target < TR_TICK_SIM_PLAYER_CAP) {
            p6 = &sim->players[target];
            if (p6->active && !p6->dead)
                num649 = p6->position.y + (float)p6->height;
        }
    }
    num649 /= 16.0f;
    num650 = tr_f32_to_i32(ncx) / 16;
    num651 = tr_f32_to_i32(num648) / 16;
    rc = solid_nactive(sim, num650, num651, &solid);
    if (rc != TR_TICK_OK)
        return rc;
    if ((float)num651 >= num649 && solid) {
        num652 = 1;
    } else {
        /* Projectile.cs 23548-23555. */
        for (; num652 < 150 && num651 + num652 < sim->world.max_tiles_y; num652++) {
            int32_t num653 = num651 + num652;

            if ((float)num653 >= num649) {
                rc = solid_nactive(sim, num650, num653, &solid);
                if (rc != TR_TICK_OK)
                    return rc;
                if (solid) {
                    num652--;
                    break;
                }
            }
        }
    }
    proj->position.x = ncx - (float)(proj->width / 2);
    proj->position.y = num648;
    proj->height = (num652 + 1) * 16;
    num654 = tr_f32_to_i32(proj->position.y) + proj->height;
    rc = solid_nactive(sim, num650, num654 / 16, &solid);
    if (rc != TR_TICK_OK)
        return rc;
    if (solid)
        proj->height -= num654 % 16 - 2;

    /* Projectile.cs 23567-23584. */
    for (k = 0; k < 2; k++) {
        int32_t ds = 6000;
        float vx = 0.0f, vy = 0.0f;

        rc = tr_npc_dust_new(sim, proj->position.x,
                             proj->position.y + (float)proj->height - 16.0f, proj->width, 16,
                             228, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK) {
            vx *= 0.5f;
            vy *= 0.5f;
            vx -= (float)k - n8->velocity.x * 2.0f / 3.0f;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 2.8f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 5, 23576u) == 0) {
        int32_t ds = 6000;
        int32_t sgn = n8->velocity.x > 0.0f ? 1 : n8->velocity.x < 0.0f ? -1 : 0;
        float vx = 0.0f, vy = 0.0f;

        if (n8->velocity.x != n8->velocity.x)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "aiStyle 79 Math.Sign(NaN) Projectile.cs 23577");
        rc = tr_npc_dust_new(sim,
                             proj->position.x + (float)(proj->width / 2)
                                 - (float)(proj->width / 2 * sgn) - 4.0f,
                             proj->position.y + (float)proj->height - 16.0f, 4, 16, 31, 0.0f,
                             0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK) {
            vx *= 0.5f;
            vy *= 0.5f;
            vx -= n8->velocity.x / 2.0f;
            /* 0f - Math.Abs(vy): +0 for a zero vy (the compiler folds
             * 0.0f - fabsf(x) to a negation, which gives -0). */
            vy = fabsf(vy);
            vy = vy == 0.0f ? 0.0f : -vy;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Projectile.cs 23586-23590. */
    if (++proj->frame_counter >= 5) {
        proj->frame_counter = 0;
        if (++proj->frame >= 4)
            proj->frame = 0;
    }
    return TR_TICK_OK;
}
