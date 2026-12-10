/* Exact port of Projectile.VanillaAI aiStyle 65 (SharknadoBolt).
 * Oracle: Projectile.cs 22410-22472 inline body. Census ai_styles.json
 * projectile style=65. Kill at Projectile.cs 53466-53516.
 *
 * Supported type: Sharknado bolt 385. Unknown types fail closed.
 * Dust.NewDust is real; SoundEngine is skipped under
 * Main.dedServ. Kill with ai[1] < 1 and owner == myPlayer spawns type 384;
 * ai[1] >= 1 spawns type 386 on the ground scan (Projectile.cs 53485-53515).
 */

#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style65_types[] = { 385 };

int tr_projectile_style65_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style65_types) / sizeof(k_style65_types[0]); i++) {
        if (k_style65_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static float center_x(const tr_tick_projectile_t *proj)
{
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float vec_len(tr_tick_vec2_t v)
{
    /* FNA Vector2.Length. Vector2.cs 188-191. */
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. Zero becomes NaN. */
    float val = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    v.x *= val;
    v.y *= val;
    return v;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center default is zero. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = 0.0f + (p.x * c - p.y * s); /* center (0, 0) + ...: -0 becomes +0 */
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 965. */
    tr_tick_vec2_t r;
    r.x = (float)cos((double)f);
    r.y = (float)sin((double)f);
    return r;
}

static void fade_and_spin(tr_tick_projectile_t *proj)
{
    /* Projectile.cs 22430-22435 and 22459-22464. */
    proj->alpha -= 5;
    if (proj->alpha < 100)
        proj->alpha = 100;
    proj->rotation += proj->velocity.x * 0.1f;
    proj->frame = tr_f32_to_i32(proj->local_ai[0] / 3.0f) % 3;
}

static int homing_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num548;
    int32_t num549;
    int rc;
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t nvel;
    tr_tick_vec2_t vector42;
    float ang;
    int32_t mag;
    double rad;
    float px;
    float py;

    /* Projectile.cs 22416-22428. NextDouble and Next(3,8) run before NewDust. */
    num548 = 6;
    nvel = vec_normalize(proj->velocity);
    spinning.x = nvel.x * ((float)proj->width / 2.0f) * 0.75f;
    spinning.y = nvel.y * (float)proj->height * 0.75f;
    for (num549 = 0; num549 < num548; num549++) {
        rad = (double)(num549 - (num548 / 2 - 1)) * 3.14159265358979323846
            / (double)num548;
        nvel = vec_rotated_by(spinning, rad);
        nvel.x += center_x(proj);
        nvel.y += center_y(proj);
        ang = (float)(tr_rng_next_double(&sim->main_rand, 22420u)
                      * 3.1415927410125732)
            - ((float)3.14159265358979323846) / 2.0f;
        vector42 = to_rotation_vector2(ang);
        mag = tr_rng_next_range(&sim->main_rand, 3, 8, 22420u);
        vector42.x *= (float)mag;
        vector42.y *= (float)mag;
        px = nvel.x + vector42.x;
        py = nvel.y + vector42.y;
        {
            int32_t ds;

            rc = tr_npc_dust_new(sim, px, py, 0, 0, 172, vector42.x * 2.0f, vector42.y * 2.0f,
                                 100, 0, 0, 0, 0, 1.4f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            /* Vector2 /= 4f multiplies by 1/4. */
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -proj->velocity.x, -proj->velocity.y);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int kill_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num412;
    int32_t num413;
    int rc;
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t nvel;
    tr_tick_vec2_t vector46;
    double rad;
    float px;
    float py;

    /* Projectile.cs 53468-53476. Sound skipped under Main.dedServ. */
    num412 = 36;
    nvel = vec_normalize(proj->velocity);
    spinning.x = nvel.x * ((float)proj->width / 2.0f) * 0.75f;
    spinning.y = nvel.y * (float)proj->height * 0.75f;
    for (num413 = 0; num413 < num412; num413++) {
        rad = (double)((float)(num413 - (num412 / 2 - 1))
                       * (((float)3.14159265358979323846) * 2.0f)
                       / (float)num412);
        nvel = vec_rotated_by(spinning, rad);
        nvel.x += center_x(proj);
        nvel.y += center_y(proj);
        vector46.x = nvel.x - center_x(proj);
        vector46.y = nvel.y - center_y(proj);
        px = nvel.x + vector46.x;
        py = nvel.y + vector46.y;
        {
            int32_t ds;

            rc = tr_npc_dust_new(sim, px, py, 0, 0, 172, vector46.x * 2.0f, vector46.y * 2.0f,
                                 100, 0, 0, 0, 0, 1.4f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vector46.x, vector46.y);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_style65_kill_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t slot;
    int32_t dmg;
    float sx;
    float sy;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "style 65 Kill has no sim");
    if (!tr_projectile_style65_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 65 type=%d Projectile.cs 53466",
                                (int)proj->type);
    }

    rc = kill_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;

    /* Projectile.cs 53479-53515. */
    if (proj->ai[1] < 1.0f) {
        dmg = expert_mode(sim) ? 25 : 40;
        sx = center_x(proj) - (float)(proj->direction * 30);
        sy = center_y(proj) - 4.0f;
        rc = tr_projectile_new(sim, sx, sy,
                               (float)(-proj->direction) * 0.01f, 0.0f,
                               384, dmg, 4.0f, proj->owner, 16.0f, 15.0f, 0.0f,
                               &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "Kill type 385 NewProjectile slot Projectile.cs 53482");
        sim->projectiles[slot].net_update = 1;
        return TR_TICK_OK;
    }
    else {
        /* Projectile.cs 53485-53515. Cthulhunado: spawn type 386 on the
         * first solid or liquid tile at the kill X, scanning down from
         * Center.Y clamped 10 tiles off every world edge. */
        const tr_world_t *w = &sim->ck->world;
        int32_t num417 = (int32_t)(center_y(proj) / 16.0f);
        int32_t num418 = (int32_t)(center_x(proj) / 16.0f);
        int32_t num419 = 100;
        int32_t num420;
        int32_t num421;
        int32_t num422;
        int32_t num423;

        if (num418 < 10)
            num418 = 10;
        if (num418 > w->width - 10)
            num418 = w->width - 10;
        if (num417 < 10)
            num417 = 10;
        if (num417 > w->height - num419 - 10)
            num417 = w->height - num419 - 10;

        num420 = num417 + num419;
        num421 = num417 + 15;
        for (num422 = num417; num422 < num420; num422++) {
            size_t id = tr_tile_id(w, num418, num422);
            uint16_t tt = w->tile_type[id];

            if ((w->state[id].bits & TR_STATE_ACTIVE)
                && (tr_tile_sets_main_tile_solid(tt) || w->liquid[id].amount != 0)) {
                num421 = num422;
                break;
            }
        }

        num417 = num421;
        num423 = expert_mode(sim) ? 50 : 80;
        rc = tr_projectile_new(sim, (float)(num418 * 16 + 8), (float)(num417 * 16 - 24),
                               0.0f, 0.0f, 386, num423, 4.0f, sim->world.my_player,
                               16.0f, 24.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "Kill type 386 NewProjectile slot Projectile.cs 53513");
        sim->projectiles[slot].net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_065(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    float num552;
    float num553;
    float num554;
    float num551;
    int32_t num547;
    tr_tick_vec2_t value6;
    tr_tick_vec2_t nvel;
    tr_tick_player_t *pl;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 65 has no sim");
    if (!tr_projectile_style65_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 65 type=%d Projectile.cs 22410",
                                (int)proj->type);
    }

    if (proj->ai[1] > 0.0f) {
        /* Projectile.cs 22411-22447. */
        num547 = tr_f32_to_i32(proj->ai[1]) - 1;
        if (num547 < 255) {
            if (num547 < 0 || num547 >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "style 65 player index %d Projectile.cs 22438",
                                        (int)num547);
            proj->local_ai[0] += 1.0f;
            if (proj->local_ai[0] > 10.0f) {
                rc = homing_dust(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                fade_and_spin(proj);
            }
            pl = &sim->players[num547];
            value6.x = player_center_x(pl) - center_x(proj);
            value6.y = player_center_y(pl) - center_y(proj);
            num551 = 4.0f;
            if (proj->ai[2] == 1.0f)
                num551 += 12.0f;
            num551 += proj->local_ai[0] / 20.0f;
            nvel = vec_normalize(value6);
            proj->velocity.x = nvel.x * num551;
            proj->velocity.y = nvel.y * num551;
            if (vec_len(value6) < 50.0f) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else {
        /* Projectile.cs 22449-22465. */
        num552 = ((float)3.14159265358979323846) / 15.0f;
        num553 = 4.0f;
        num554 = (float)(cos((double)(num552 * proj->ai[0])) - 0.5) * num553;
        proj->velocity.y -= num554;
        proj->ai[0] += 1.0f;
        num554 = (float)(cos((double)(num552 * proj->ai[0])) - 0.5) * num553;
        proj->velocity.y += num554;
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 10.0f)
            fade_and_spin(proj);
    }

    if (proj->wet) {
        /* Projectile.cs 22468-22470. */
        proj->position.y -= 16.0f;
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
