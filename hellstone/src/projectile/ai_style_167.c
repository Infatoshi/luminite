/* Exact port of Projectile.VanillaAI aiStyle 167 (Stellar Tune).
 * Oracle: Projectile.cs 28734-28736 dispatch and AI_167_SparkleGuitar at
 * 33330-33350. Kill dust and particle RNG at 51315-51345. Census
 * ai_styles.json projectile style=167 type 856. Unknown types fail closed.
 * Lighting.AddLight is presentation. Dust.NewDust screen-culls before RNG.
 * SoundEngine is skipped under Main.dedServ. Particle systems are
 * presentation; Spawn_StellarTune still draws Main.rand.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>
#include <string.h>

static const int32_t k_style167_types[] = { 856 };

int tr_projectile_style167_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style167_types) / sizeof(k_style167_types[0]); i++) {
        if (k_style167_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 33348. */
    return (float)3.14159265358979323846;
}

static float catmull_rom(float value1, float value2, float value3, float value4,
                         float amount)
{
    /* FNA MathHelper.CatmullRom. MathHelper.cs 115-134. amount*amount is
     * float then widened; the rest of the polynomial is double. */
    double amount_squared = (double)(amount * amount);
    double amount_cubed = amount_squared * (double)amount;
    double a = 2.0 * (double)value2 + (double)((value3 - value1) * amount);
    double b = (2.0 * (double)value1 - 5.0 * (double)value2
                + 4.0 * (double)value3 - (double)value4)
        * amount_squared;
    double c = (3.0 * (double)value2 - (double)value1 - 3.0 * (double)value3
                + (double)value4)
        * amount_cubed;
    return (float)(0.5 * ((a + b) + c));
}

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-80. Integer half-size. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int gore_screen_intersects(const tr_tick_sim_t *sim,
                                  const tr_tick_projectile_t *proj)
{
    /* Projectile.cs 51328-51329. Utils.CenteredRectangle of
     * screenPosition + (screenWidth,screenHeight)/2 and size
     * (screenWidth,screenHeight)+(400,400). */
    float cx;
    float cy;
    float sx;
    float sy;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t hx;
    int32_t hy;

    cx = sim->world.screen_position.x + (float)sim->world.screen_width * 0.5f;
    cy = sim->world.screen_position.y + (float)sim->world.screen_height * 0.5f;
    sx = (float)sim->world.screen_width + 400.0f;
    sy = (float)sim->world.screen_height + 400.0f;
    rx = tr_f32_to_i32(cx - sx / 2.0f);
    ry = tr_f32_to_i32(cy - sy / 2.0f);
    rw = tr_f32_to_i32(sx);
    rh = tr_f32_to_i32(sy);
    hx = tr_f32_to_i32(proj->position.x);
    hy = tr_f32_to_i32(proj->position.y);
    return rect_intersects(hx, hy, proj->width, proj->height, rx, ry, rw, rh);
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static int new_dust_perfect_stellar(tr_tick_sim_t *sim, tr_tick_vec2_t center,
                                    float turns, float mag0, float mag_span,
                                    uint32_t site)
{
    /* Projectile.cs 51320-51326. UnitY.RotatedBy(turns*2pi + NextFloat*2pi*0.5)
     * * (mag0 + NextFloat*mag_span), then Color.Lerp(..., NextFloat*0.5+0.5).
     * Utils.cs 966-974. Color is an argument only; culled NewDust does not
     * keep it. */
    float two_pi;
    float ang;
    float mag;
    double rad;
    float c;
    float s;
    tr_tick_vec2_t vel;
    int rc;

    two_pi = k_pi() * 2.0f;
    ang = turns * two_pi + rng_next_float(sim, site) * two_pi * 0.5f;
    mag = mag0 + rng_next_float(sim, site) * mag_span;
    rad = (double)ang;
    c = (float)cos(rad);
    s = (float)sin(rad);
    /* UnitY.RotatedBy: (0 - s, c). */
    vel.x = (0.0f * c - 1.0f * s) * mag;
    vel.y = (0.0f * s + 1.0f * c) * mag;
    {
        /* Color.Lerp(White, HotPink (ring 1) / Orange (ring 2), NextFloat * 0.5 + 0.5). */
        float t = rng_next_float(sim, site) * 0.5f + 0.5f;
        int ring2 = site == 51325u;
        uint8_t eg = ring2 ? 165 : 105, eb = ring2 ? 0 : 180;
        uint8_t cg = (uint8_t)tr_f32_to_i32(255.0f + ((float)eg - 255.0f) * t);
        uint8_t cb = (uint8_t)tr_f32_to_i32(255.0f + ((float)eb - 255.0f) * t);
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, center.x, center.y, 0, 0, 278, 0.0f, 0.0f, 150, 255, cg, cb,
                             255, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", center.x, center.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vel.x, vel.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    }
    return rc;
}

static void spawn_stellar_tune_rng(tr_tick_sim_t *sim)
{
    /* Dedicated server skips SpawnParticlesDirect (ParticleOrchestrator.cs 59). */
    if (tr_tick_particle_server(sim))
        return;
    /* ParticleOrchestrator.Spawn_StellarTune. ParticleOrchestrator.cs 1339-1364.
     * netMode is 0 so SpawnParticlesDirect runs. ParticleSystem is
     * presentation and skipped in the tick schema; Main.rand still draws. */
    float num2;
    float num3;
    int32_t r;

    (void)rng_next_float(sim, 1340u);
    num2 = 5.0f;
    for (num3 = 0.0f; num3 < 1.0f; num3 += 1.0f / num2) {
        (void)rng_next_float(sim, 1345u);
        (void)rng_next_float(sim, 1348u);
        (void)rng_next_float(sim, 1348u);
        (void)rng_next_float(sim, 1349u);
        r = tr_rng_next_max(&sim->main_rand, 2, 1350u);
        if (r == 0)
            (void)rng_next_float(sim, 1351u);
        (void)rng_next_float(sim, 1359u);
    }
}

int tr_projectile_ai_style_167(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num;
    float num2;
    tr_tick_player_t *pl;
    int32_t owner;
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t vector2;
    tr_tick_vec2_t value;
    tr_tick_vec2_t value2;
    float t;
    float cx;
    float cy;

    if (!tr_projectile_style167_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_167 type=%d Projectile.cs 33330",
                                (int)proj->type);
    }

    /* Projectile.cs 33332-33336. */
    num = 90.0f;
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= num - 1.0f)
        return tr_projectile_kill(sim, proj);

    num2 = proj->local_ai[0] / num;
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_167 owner=%d Projectile.cs 33339",
                                (int)owner);
    }
    pl = &sim->players[owner];
    /* Entity.Center getter. Entity.cs 76-77. */
    center.x = pl->position.x + (float)(pl->width / 2);
    center.y = pl->position.y + (float)(pl->height / 2);
    vector.x = proj->ai[0];
    vector.y = proj->ai[1];
    vector2.x = -proj->velocity.x;
    vector2.y = -proj->velocity.y;
    t = 1.0f - num2 * 3.0f;
    value.x = center.x + vector2.x * 2.0f;
    value.y = center.y + vector2.y * 2.0f;
    value2.x = vector.x + vector2.x * t;
    value2.y = vector.y + vector2.y * t;
    cx = catmull_rom(value.x, center.x, vector.x, value2.x, num2);
    cy = catmull_rom(value.y, center.y, vector.y, value2.y, num2);
    set_center(proj, cx, cy);
    if (proj->type == 856) {
        /* Lighting.AddLight(Center, Color.HotPink.ToVector3() * 0.3).
         * Projectile.cs 33347. */
        int lrc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 255.0f / 255.0f * 0.3f, 105.0f / 255.0f * 0.3f,
                                      180.0f / 255.0f * 0.3f);
        if (lrc != TR_TICK_OK)
            return lrc;
        proj->rotation = k_pi() * 2.0f * num2 * 1.0f;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_167_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    float num68;
    float num69;
    tr_tick_vec2_t center;
    int rc;

    /* Projectile.cs 51315-51337. Six NewDust type 58, two NewDustPerfect
     * rings, optional Gore, then Spawn_StellarTune. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_167 Kill has no sim");
    if (!tr_projectile_style167_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=%d Projectile.cs 51315",
                                (int)proj->type);
    }

    {
        int k;

        for (k = 0; k < 6; k++) { /* Projectile.cs 51316-51318. */
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 58, 0.0f, 0.0f, 150, 0, 0, 0, 0, 0.8f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    center.x = proj->position.x + (float)(proj->width / 2);
    center.y = proj->position.y + (float)(proj->height / 2);
    for (num68 = 0.0f; num68 < 1.0f; num68 += 0.34f) {
        rc = new_dust_perfect_stellar(sim, center, num68, 4.0f, 2.0f, 51321u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (num69 = 0.0f; num69 < 1.0f; num69 += 0.34f) {
        rc = new_dust_perfect_stellar(sim, center, num69, 2.0f, 1.0f, 51325u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (gore_screen_intersects(sim, proj)) {
        /* Gore.NewGore(position, NextVector2CircularEdge(0.5, 0.5) * 3,
         * SelectRandom(16)). Projectile.cs 51331-51333. */
        float a = 0.0f + 6.2831855f * rng_next_float(sim, 51332u);
        float gx = (float)cos((double)a) * 0.5f * 3.0f, gy = (float)sin((double)a) * 0.5f * 3.0f;

        (void)tr_rng_next_max(&sim->main_rand, 1, 51332u);
        rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y, gx, gy, 16, 1.0f, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }

    spawn_stellar_tune_rng(sim);
    return TR_TICK_OK;
}
