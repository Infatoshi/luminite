/* Exact port of Projectile.VanillaAI aiStyle 167 (Stellar Tune).
 * Oracle: Projectile.cs 28734-28736 dispatch and AI_167_SparkleGuitar at
 * 33330-33350. Kill dust and particle RNG at 51315-51345. Census
 * ai_styles.json projectile style=167 type 856. Unknown types fail closed.
 * Lighting.AddLight is presentation. Dust.NewDust screen-culls before RNG.
 * SoundEngine is skipped under Main.dedServ. Particle systems are
 * presentation; Spawn_StellarTune still draws Main.rand.
 */

#include "terraria/projectile/projectile_ai.h"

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

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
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

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static int dust_dummy_perfect(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                              tr_tick_vec2_t vel)
{
    /* NewDustPerfect writes Main.dust[6000] after a culled NewDust.
     * Dust.cs 98-105. */
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;

    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST)
        || f->value.n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDustPerfect Dust.cs 100");
    arr = &f->value;
    slot = &arr->u.seq.items[6000];
    if (slot->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    v->u.vec2.x = pos.x;
    v->u.vec2.y = pos.y;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x = vel.x;
    v->u.vec2.y = vel.y;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    return TR_TICK_OK;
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
    (void)rng_next_float(sim, site);
    rad = (double)ang;
    c = (float)cos(rad);
    s = (float)sin(rad);
    vel.x = -s * mag;
    vel.y = c * mag;
    rc = dust_dummy_perfect(sim, center, vel);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static void spawn_stellar_tune_rng(tr_tick_sim_t *sim)
{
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
        /* Lighting.AddLight is presentation. Projectile.cs 33347. */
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

    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen Projectile.cs 51317");
    }
    /* Six culled NewDust calls; no RNG and no extra writes. */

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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Gore.NewGore on-screen Projectile.cs 51331");
    }

    spawn_stellar_tune_rng(sim);
    return TR_TICK_OK;
}
