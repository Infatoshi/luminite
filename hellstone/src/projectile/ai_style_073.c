/* Exact port of Projectile.VanillaAI aiStyle 73 (firework fountain).
 * Oracle: Projectile.cs 23223-23356. Census types 419, 420, 421, 422.
 * Unknown types fail closed. Dust.NewDust screen-culls before its own RNG
 * (Dust.cs 161-165); later writes still land on Main.dust[6000]. Sound and
 * Lighting are absent. Kill has no type-419..422 visual arm.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style73_types[] = { 419, 420, 421, 422 };

int tr_projectile_style73_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style73_types) / sizeof(k_style73_types[0]); i++) {
        if (k_style73_types[i] == type)
            return 1;
    }
    return 0;
}






static tr_tick_vec2_t rotated_by(tr_tick_vec2_t v, double radians)
{
    /* Utils.RotatedBy, center default (0,0). Utils.cs 966-974. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = v.x * c - v.y * s;
    r.y = v.x * s + v.y * c;
    return r;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int fountain_alive(const tr_tick_sim_t *sim, int32_t tx, int32_t ty)
{
    /* Projectile.cs 23227. null tile or inactive or type != 338 kills. */
    const tr_world_t *w;
    uint32_t bits;
    uint16_t t;

    w = &sim->ck->world;
    if (!tile_in(w, tx, ty))
        return 0;
    bits = w->state[tr_tile_id(w, tx, ty)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, tx, ty)];
    return t == 338;
}

/* Dust.NewDust(position, width, height, type, 0, 0, 100) then the shared
 * fountain shaping. Projectile.cs 23237-23355. A culled dust writes the
 * Main.dust[6000] dummy. */
static int fountain_one(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t dtype,
                        float vel_mul, int halve_x, float y_mul, float addx, float addy,
                        float scale_mul, float scale_add, uint32_t site)
{
    int32_t ds = 6000, dx;
    float vx = 0.0f, vy = 0.0f, px = 0.0f, py = 0.0f, sc;
    int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             dtype, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);

    if (rc != TR_TICK_OK)
        return rc;
    sc = scale_add + (float)tr_rng_next_double(&sim->main_rand, site) * scale_mul;
    rc = tr_npc_dust_set_f32(sim, ds, "scale", sc);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc != TR_TICK_OK)
        return rc;
    vx *= vel_mul;
    vy *= vel_mul;
    if (vy > 0.0f)
        vy *= -1.0f;
    dx = tr_rng_next_range(&sim->main_rand, -2, 3, site + 7u);
    rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
    if (rc != TR_TICK_OK)
        return rc;
    px -= (float)(2 + dx);
    vx += addx;
    vy += addy;
    if (halve_x)
        vx *= 0.5f;
    vy *= y_mul;
    rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.6f + 0.2f);
    return rc;
}

static int fountain_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         float num622, double rot_span, float vel_mul,
                         float y_mul, int type_arm)
{
    /* One of the two-iteration dust arms. type_arm: 419, 420, 421, 422. */
    int n;
    int rc;
    tr_tick_vec2_t spin;
    double nd;

    for (n = 0; n < 2; n++) {
        int32_t dtype = type_arm == 419 ? 222 : type_arm == 421 ? 221 : 219;

        spin.x = 0.0f;
        spin.y = 0.0f - num622;
        nd = tr_rng_next_double(&sim->main_rand, 23240u);
        spin.x *= 0.85f + (float)nd * 0.2f;
        spin.y *= 0.85f + (float)nd * 0.2f;
        nd = tr_rng_next_double(&sim->main_rand, 23241u);
        spin = rotated_by(spin, (nd - 0.5) * rot_span);
        if (type_arm == 420) {
            if (tr_rng_next_max(&sim->main_rand, 5, 23266u) == 0)
                dtype = 222;
        } else if (type_arm == 422) {
            dtype = 219 + tr_rng_next_max(&sim->main_rand, 5, 23340u);
        }
        rc = fountain_one(sim, proj, dtype, vel_mul, type_arm == 420, y_mul, spin.x, spin.y,
                          0.3f, 1.0f, 23244u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int type421_burst(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         float num622)
{
    /* Projectile.cs 23310-23330. timeLeft % 10 == 0. */
    float num631 = 0.85f + (float)tr_rng_next_double(&sim->main_rand, 23311u) * 0.2f;
    int num632;

    for (num632 = 0; num632 < 9; num632++) {
        int rc = fountain_one(sim, proj, 222, 0.0f, 0, 2.0f, (float)(num632 - 4) / 5.0f,
                              (0.0f - num622) * num631, 0.3f, 0.7f, 23317u);

        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_073(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num620;
    int32_t num621;
    float num622;
    float num623;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 73 has no sim");
    if (!tr_projectile_style73_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=73 type=%d Projectile.cs 23223",
                                (int)proj->type);
    }

    /* Projectile.cs 23224-23230. */
    num620 = tr_f32_to_i32(proj->ai[0]);
    num621 = tr_f32_to_i32(proj->ai[1]);
    if (!fountain_alive(sim, num620, num621))
        return tr_projectile_kill(sim, proj);

    num622 = 2.0f;
    num623 = (float)proj->time_left / 60.0f;
    if (num623 < 1.0f)
        num622 *= num623;

    if (proj->type == 419) {
        rc = fountain_dust(sim, proj, num622, 1.5707963705062866, 0.5f, 2.0f,
                           419);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 420) {
        rc = fountain_dust(sim, proj, num622, 1.5707963705062866, 0.5f, 2.0f,
                           420);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 421) {
        rc = fountain_dust(sim, proj, num622, 0.7853981852531433, 0.1f, 2.5f,
                           421);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->time_left % 10 == 0) {
            rc = type421_burst(sim, proj, num622);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type != 422)
        return TR_TICK_OK;
    return fountain_dust(sim, proj, num622, 1.5707963705062866, 0.5f, 2.0f,
                         422);
}
