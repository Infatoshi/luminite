/* Exact port of Projectile.VanillaAI aiStyle 77 (Electrosphere).
 * Oracle: Projectile.cs 23410-23493 inline body. Census ai_styles.json
 * projectile style=77 type 443.
 *
 * SoundEngine.GetActiveSound returns null under Main.dedServ, so localAI[0]
 * is always SlotId.Invalid.ToFloat(). Dust.NewDust is real.
 * Other types fail closed.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static const int32_t k_style77_types[] = { 443 };

static const float k_pi = (float)3.14159265358979323846;

int tr_projectile_style77_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style77_types) / sizeof(k_style77_types[0]); i++) {
        if (k_style77_types[i] == type)
            return 1;
    }
    return 0;
}

static float slot_id_invalid_float(void)
{
    union {
        uint32_t u;
        float f;
    } conv;
    /* SlotId.Invalid = new SlotId(65535u). SlotId.cs 5, 60. */
    conv.u = 65535u;
    return conv.f;
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. Vector2.cs 712-716. Multiply by 1/Length. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * inv;
    *oy = y * inv;
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 965. */
    tr_tick_vec2_t r;
    r.x = (float)cos((double)f);
    r.y = (float)sin((double)f);
    return r;
}

static int style77_dust_one(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            float num640, float num641, float num642, float scale,
                            float vel_mul, uint32_t pos_site)
{
    tr_tick_vec2_t rot;
    float ang;
    float radius;
    float cx;
    float cy;
    float px;
    float py;
    float vx;
    float vy;
    float nx;
    float ny;
    int32_t ds;
    int rc;

    /* Projectile.cs 23469-23474 and the 23477 / 23486 copies. */
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                         226, 0.0f, 0.0f, 100, 0, 0, 0, 0, scale, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, vel_mul, vel_mul);
    if (rc != TR_TICK_OK)
        return rc;
    ang = (float)tr_rng_next_double(&sim->main_rand, pos_site) * (k_pi * 2.0f);
    radius = num641 + num642 * (float)tr_rng_next_double(&sim->main_rand, pos_site)
        * num640;
    rot = to_rotation_vector2(ang);
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    px = rot.x * radius + cx;
    py = rot.y * radius + cy;
    rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc != TR_TICK_OK)
        return rc;
    /* Vector2.Divide by 2f is *= (1/2f). Then + Normalize(pos-Center). */
    vec2_normalize(px - cx, py - cy, &nx, &ny);
    return tr_npc_dust_set_vec2(sim, ds, "velocity", vx * (1.0f / 2.0f) + nx,
                                vy * (1.0f / 2.0f) + ny);
}

static int style77_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                        float num638)
{
    float num640;
    float num641;
    float num642;
    int rc;

    /* Projectile.cs 23465-23492. Loop bound is 1. */
    num640 = 55.0f * num638;
    num641 = 11.0f * num638;
    num642 = 0.5f;
    rc = style77_dust_one(sim, proj, num640, num641, num642, 0.5f, 2.0f, 23473u);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_rng_next_max(&sim->main_rand, 2, 23475u) == 0) {
        rc = style77_dust_one(sim, proj, num640, num641, num642, 0.9f, 1.2f, 23480u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 4, 23484u) == 0) {
        rc = style77_dust_one(sim, proj, num640, num641, num642, 0.7f, 1.2f, 23489u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_077(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num636;
    float num637;
    float ang;
    double radians;
    float c;
    float val;
    float val2;
    float num638;
    float half_w;
    float half_h;
    int32_t nw;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 77 has no sim");
    if (!tr_projectile_style77_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 77 type=%d Projectile.cs 23411",
                                (int)proj->type);
    }

    /* Projectile.cs 23412-23423. GetActiveSound is null under Main.dedServ. */
    if (!sim->world.ded_serv) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SoundEngine.GetActiveSound Projectile.cs 23412");
    }
    proj->local_ai[0] = slot_id_invalid_float();

    /* Projectile.cs 23425-23442. */
    if (proj->ai[1] == 1.0f) {
        proj->friendly = 0;
        if (proj->alpha < 255)
            proj->alpha += 51;
        if (proj->alpha >= 255) {
            proj->alpha = 255;
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
    } else {
        if (proj->alpha > 0)
            proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }

    /* Projectile.cs 23444-23463. Pulse hitbox about Center using float / 2f,
     * not Projectile.Resize integer half-width. */
    num636 = 30.0f;
    num637 = num636 * 4.0f;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > num637)
        proj->ai[0] = 0.0f;

    ang = k_pi * 2.0f * proj->ai[0] / num636;
    radians = (double)ang;
    c = (float)cos(radians);
    /* -UnitY.RotatedBy: Y = -cos. Utils.cs 966-974. */
    val = 0.75f + (-c) * 0.25f;
    val2 = 0.8f - (-c) * 0.2f;
    num638 = (val > val2) ? val : val2;

    half_w = (float)proj->width * (1.0f / 2.0f);
    half_h = (float)proj->height * (1.0f / 2.0f);
    proj->position.x += half_w;
    proj->position.y += half_h;
    nw = tr_f32_to_i32(80.0f * num638);
    proj->width = nw;
    proj->height = nw;
    proj->position.x -= (float)nw * (1.0f / 2.0f);
    proj->position.y -= (float)nw * (1.0f / 2.0f);

    proj->frame_counter++;
    if (proj->frame_counter >= 3) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame >= 4)
            proj->frame = 0;
    }

    return style77_dust(sim, proj, num638);
}
