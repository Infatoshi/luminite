/* Exact port of Projectile.VanillaAI aiStyle 68 (MolotovCocktail).
 * Oracle: Projectile.cs 22938-23004 inline body. OnTileCollide 15110-15115.
 * Kill: type 669 at 51682-51700, type 399 at 53566-53596.
 * Census ai_styles.json projectile style=68 types 399 and 669.
 *
 * Supported types: Molotov Cocktail 399 and type 669. Other types fail
 * closed. Dust.NewDust screen-culls before its own RNG (Dust.cs 161-165);
 * writes after a culled call land on Main.dust[6000]. SoundEngine is
 * skipped under Main.dedServ. Type 399 Kill spawns six fire fragments
 * (400-402) through Projectile.NewProjectile.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style68_types[] = { 399, 669 };

int tr_projectile_style68_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style68_types) / sizeof(k_style68_types[0]); i++) {
        if (k_style68_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    return (float)3.14159265358979323846;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static tr_tick_vec2_t vec2(float x, float y)
{
    tr_tick_vec2_t v;
    v.x = x;
    v.y = y;
    return v;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Cos/Sin of double, then float. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = 0.0f + (p.x * c - p.y * s); /* result = center (0, 0) + ... */
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* XNA Vector2.Normalize. 1 / Sqrt then multiply. */
    float len;
    float inv;
    tr_tick_vec2_t o;

    len = (float)sqrt((double)(v.x * v.x + v.y * v.y));
    inv = 1.0f / len;
    o.x = v.x * inv;
    o.y = v.y * inv;
    return o;
}

static int flame_vel(tr_tick_sim_t *sim, int32_t ds, tr_tick_vec2_t spin, int32_t direction)
{
    /* velocity = velocity * 0.25 + Normalize(spin) * 1, then RotatedBy(-pi/2 * dir). */
    float vx = 0.0f, vy = 0.0f;
    tr_tick_vec2_t n, r;
    int rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);

    if (rc != TR_TICK_OK)
        return rc;
    n = vec_normalize(spin);
    vx = vx * 0.25f + n.x * 1.0f;
    vy = vy * 0.25f + n.y * 1.0f;
    r = vec_rotated_by(vec2(vx, vy), (double)(-(pi_f() / 2.0f) * (float)direction));
    return tr_npc_dust_set_vec2(sim, ds, "velocity", r.x, r.y);
}

static int style68_alpha_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 22958-22987 (real Dust.NewDust; off-screen the dummy
     * 6000 takes the writes). */
    tr_tick_vec2_t spin;
    int32_t ds;
    int n, rc;

    if (proj->type == 399) {
        spin = vec2(4.0f, -8.0f);
        if (proj->direction == -1)
            spin.x = -4.0f;
        spin = vec_rotated_by(spin, (double)proj->rotation);
        ds = 6000;
        rc = tr_npc_dust_new(sim, center_x(proj) + spin.x - 1.0f * 5.0f,
                             center_y(proj) + spin.y - 1.0f * 5.0f, 4, 4, 6, 0.0f, 0.0f, 0, 0,
                             0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = flame_vel(sim, ds, spin, proj->direction);
        return rc;
    }
    if (proj->type != 669)
        return TR_TICK_OK;
    for (n = 0; n < 2; n++) {
        float t = rng_next_float(sim, 22977u);
        int32_t pick;

        spin = vec2(-8.0f + (8.0f - -8.0f) * t, -4.0f);
        spin = vec_rotated_by(spin, (double)proj->rotation);
        ds = 6000;
        rc = tr_npc_dust_new(sim, center_x(proj) + spin.x - 1.0f * 5.0f,
                             center_y(proj) + spin.y - 1.0f * 5.0f, 4, 4, 4, 0.0f, 0.0f, 0, 0,
                             0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f - rng_next_float(sim, 22981u) * 0.2f);
        if (rc == TR_TICK_OK)
            rc = flame_vel(sim, ds, spin, proj->direction);
        if (rc != TR_TICK_OK)
            return rc;
        /* Utils.SelectRandom<Color>(Main.rand, white, gold). Utils.cs 1441. */
        pick = tr_rng_next_max(&sim->main_rand, 2, 22984u);
        rc = pick == 0 ? tr_npc_dust_set_color(sim, ds, "color", 255, 255, 255, 110)
                       : tr_npc_dust_set_color(sim, ds, "color", 245, 200, 30, 110);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_dust(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t type,
                     int32_t alpha, uint8_t r, uint8_t g, uint8_t b, uint8_t a, float scale,
                     float mul, int nogravity)
{
    /* NewDust(Center - (20, 20) / 2, 20, 20, ...). */
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, center_x(proj) - 20.0f / 2.0f, center_y(proj) - 20.0f / 2.0f,
                             20, 20, type, 0.0f, 0.0f, alpha, r, g, b, a, scale, &ds);

    if (rc == TR_TICK_OK && nogravity)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK && mul != 1.0f)
        rc = tr_npc_dust_scale_velocity(sim, ds, mul, mul);
    return rc;
}

static int spawn_molotov_fires(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int n;
    int rc;
    int32_t slot;
    int32_t fire_type;
    int32_t fire_dmg;
    float num439;
    float num440;
    tr_tick_projectile_t *child;

    /* Projectile.cs 53589-53595. Main.myPlayer == owner. */
    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;
    fire_dmg = tr_f64_to_i32((double)proj->damage * 0.5);
    for (n = 0; n < 6; n++) {
        {
            /* One draw per statement: C leaves operand order unspecified. */
            int32_t r1 = tr_rng_next_range(&sim->main_rand, 20, 50, 53591u);
            int32_t r2 = tr_rng_next_range(&sim->main_rand, -20, 21, 53591u);
            int32_t r3, r4;

            num439 = (0.0f - proj->velocity.x) * (float)r1 * 0.01f + (float)r2 * 0.4f;
            r3 = tr_rng_next_range(&sim->main_rand, 30, 50, 53592u);
            r4 = tr_rng_next_range(&sim->main_rand, -20, 5, 53592u);
            num440 = tr_zero_minus_abs_f(proj->velocity.y) * (float)r3 * 0.01f
                + (float)r4 * 0.4f;
        }
        fire_type = 400 + tr_rng_next_max(&sim->main_rand, 3, 53593u);
        rc = tr_projectile_new(sim, center_x(proj) + num439,
                               center_y(proj) + num440, num439, num440,
                               fire_type, fire_dmg, 0.0f, proj->owner,
                               0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "style 68 NewProjectile slot %d Projectile.cs 53593",
                                    (int)slot);
        child = &sim->projectiles[slot];
        /* ApplyStatsFromSource parent projectile. Projectile.TML.cs 145-159.
         * FindBannerToAssociateTo copies bannerIdToRespondTo. Projectile.cs 9381. */
        child->crit += proj->crit;
        child->armor_penetration += proj->armor_penetration;
        child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_068_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int n;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "style 68 Kill has no sim");
    if (!tr_projectile_style68_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 68 type=%d Projectile.cs 51682",
                                (int)proj->type);
    }

    if (proj->type == 669) {
        /* Projectile.cs 51682-51700. Sound skipped under dedServ. */
        for (n = 0; n < 10; n++) {
            rc = kill_dust(sim, proj, 4, 100, 255, 255, 255, 110, 1.1f, 1.4f, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 40; n++) {
            rc = kill_dust(sim, proj, 4, 50, 245, 200, 30, 155, 1.2f, 4.0f, 1);
            if (rc == TR_TICK_OK)
                rc = kill_dust(sim, proj, 4, 50, 245, 200, 30, 155, 0.8f, 2.0f, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    /* type == 399. Projectile.cs 53566-53596. Sound skipped under dedServ. */
    for (n = 0; n < 5; n++) {
        rc = kill_dust(sim, proj, 12, 0, 255, 0, 0, 255, 1.0f, 1.0f, 0); /* Color.Red */
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 10; n++) {
        rc = kill_dust(sim, proj, 31, 100, 0, 0, 0, 0, 1.5f, 1.4f, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 20; n++) {
        rc = kill_dust(sim, proj, 6, 100, 0, 0, 0, 0, 2.5f, 5.0f, 1);
        if (rc == TR_TICK_OK)
            rc = kill_dust(sim, proj, 6, 100, 0, 0, 0, 0, 1.5f, 3.0f, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return spawn_molotov_fires(sim, proj);
}

int tr_projectile_ai_style_068(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 68 has no sim");
    if (!tr_projectile_style68_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 68 type=%d Projectile.cs 22938",
                                (int)proj->type);
    }

    /* Projectile.cs 22940-23003. */
    proj->rotation += 0.25f * (float)proj->direction;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 3.0f) {
        proj->alpha -= 40;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    if (proj->ai[0] >= 15.0f) {
        proj->velocity.y += 0.2f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        proj->velocity.x *= 0.99f;
    }
    if (proj->alpha == 0) {
        rc = style68_alpha_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->sprite_direction = proj->direction;
    if (proj->time_left <= 3) {
        proj->tile_collide = 0;
        proj->alpha = 255;
        tr_projectile_resize(proj, 80, 80);
        proj->knock_back = 8.0f;
    }
    if (proj->wet && proj->time_left > 3)
        proj->time_left = 3;
    return TR_TICK_OK;
}
