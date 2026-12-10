/* Exact port of Projectile.VanillaAI aiStyle 72 (ProjAIStyleID.Bubble).
 * Oracle: Projectile.cs 23200-23222 inline body. Census ai_styles.json
 * projectile style=72. Kill visuals at Projectile.cs 52624-52643.
 *
 * Supported type: 410 (Bubble). Other types fail closed. Dust.NewDust
 * screen-culls before RNG; writes after a culled NewDust still land on
 * Main.dust[6000], including hslToRgb(NextDouble). PlaySound is skipped
 * under Main.dedServ. Tile collide and timeLeft Kill live in the Update
 * shell default OnTileCollide / timeLeft path.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style72_types[] = { 410 };

int tr_projectile_style72_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style72_types) / sizeof(k_style72_types[0]); i++) {
        if (k_style72_types[i] == type)
            return 1;
    }
    return 0;
}

static int32_t cs_math_round(double x)
{
    /* System.Math.Round MidpointRounding.ToEven. Main.cs 41248. */
    double floor_v;
    double diff;
    int64_t n;

    floor_v = floor(x);
    diff = x - floor_v;
    if (diff > 0.5)
        return (int32_t)(floor_v + 1.0);
    if (diff < 0.5)
        return (int32_t)floor_v;
    n = (int64_t)floor_v;
    if ((n % 2) == 0)
        return (int32_t)n;
    return (int32_t)(n + 1);
}

static double hue2rgb(double c, double t1, double t2)
{
    /* Main.hue2rgb Main.cs 41270-41287. */
    if (c < 0.0)
        c += 1.0;
    if (c > 1.0)
        c -= 1.0;
    if (6.0 * c < 1.0)
        return t1 + (t2 - t1) * 6.0 * c;
    if (2.0 * c < 1.0)
        return t2;
    if (3.0 * c < 2.0)
        return t1 + (t2 - t1) * (2.0 / 3.0 - c) * 6.0;
    return t1;
}

static void hsl_to_rgb(float hue, float sat, float lum, uint8_t a,
                       uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *out_a)
{
    /* Main.hslToRgb Main.cs 41242-41268. */
    int32_t ri;
    int32_t gi;
    int32_t bi;

    if (sat == 0.0f) {
        ri = cs_math_round((double)lum * 255.0);
        gi = ri;
        bi = ri;
    } else {
        double num = (double)hue;
        double num2;
        double t;
        double c;
        double c2;
        double num3;

        if (!((double)lum < 0.5))
            num2 = (double)(lum + sat - lum * sat);
        else
            num2 = (double)lum * (1.0 + (double)sat);
        t = 2.0 * (double)lum - num2;
        c = num + 1.0 / 3.0;
        c2 = num;
        num3 = num - 1.0 / 3.0;
        c = hue2rgb(c, t, num2);
        c2 = hue2rgb(c2, t, num2);
        num3 = hue2rgb(num3, t, num2);
        ri = cs_math_round(c * 255.0);
        gi = cs_math_round(c2 * 255.0);
        bi = cs_math_round(num3 * 255.0);
    }
    if (ri < 0)
        ri = 0;
    if (ri > 255)
        ri = 255;
    if (gi < 0)
        gi = 0;
    if (gi > 255)
        gi = 255;
    if (bi < 0)
        bi = 0;
    if (bi > 255)
        bi = 255;
    *r = (uint8_t)ri;
    *g = (uint8_t)gi;
    *b = (uint8_t)bi;
    *out_a = a;
}

static int32_t color_lerp_chan(uint8_t a, uint8_t b, float amount)
{
    /* Color.Lerp FNA Color.cs 1716-1724 then Color(int,...) Clamp. */
    float v;
    int32_t n;

    if (amount < 0.0f)
        amount = 0.0f;
    if (amount > 1.0f)
        amount = 1.0f;
    v = (float)a + ((float)b - (float)a) * amount;
    n = tr_f32_to_i32(v);
    if (n < 0)
        n = 0;
    if (n > 255)
        n = 255;
    return n;
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

int tr_projectile_ai_style_072_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int n;
    int rc;
    tr_tick_vec2_t center;
    int32_t num270;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 72 Kill has no sim");
    if (!tr_projectile_style72_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 72 type=%d Projectile.cs 52624",
                                (int)proj->type);
    }

    /* Projectile.cs 52624-52643. PlaySound skipped under Main.dedServ. */
    center = proj_center(proj);
    for (n = 0; n < 10; n++) {
        int32_t ds = 6000;
        float px = 0.0f, py = 0.0f, vx = 0.0f, vy = 0.0f, inv, vlen, v35x, v35y;
        uint8_t hr, hg, hb, ha;
        float hue;

        num270 = tr_f32_to_i32(10.0f * proj->ai[1]);
        rc = tr_npc_dust_new(sim, center.x - (float)num270, center.y - (float)num270,
                             num270 * 2, num270 * 2, 212, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                             &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        /* Vector2.Normalize(dust.position - Center). FNA Vector2.cs 712. */
        inv = 1.0f / (float)sqrt((double)((px - center.x) * (px - center.x)
                                          + (py - center.y) * (py - center.y)));
        v35x = (px - center.x) * inv;
        v35y = (py - center.y) * inv;
        /* num269 < 30 is always true for this 10-iteration loop. */
        vlen = (float)sqrt((double)(vx * vx + vy * vy));
        rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                  center.x + v35x * (float)num270 * proj->scale,
                                  center.y + v35y * (float)num270 * proj->scale);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", v35x * vlen, v35y * vlen);
        if (rc != TR_TICK_OK)
            return rc;
        hue = (float)(0.4000000059604645
                      + tr_rng_next_double(&sim->main_rand, 52638u) * 0.20000000298023224);
        hsl_to_rgb(hue, 0.9f, 0.5f, 255, &hr, &hg, &hb, &ha);
        rc = tr_npc_dust_set_color(sim, ds, "color", (uint8_t)color_lerp_chan(hr, 255, 0.3f),
                                   (uint8_t)color_lerp_chan(hg, 255, 0.3f),
                                   (uint8_t)color_lerp_chan(hb, 255, 0.3f),
                                   (uint8_t)color_lerp_chan(ha, 255, 0.3f));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.7f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_072(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t nw;
    int32_t nh;
    float cx;
    float cy;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 72 has no sim");
    if (!tr_projectile_style72_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 72 type=%d Projectile.cs 23201",
                                (int)proj->type);
    }

    /* Projectile.cs 23202-23221. */
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] > 3.0f) {
        proj->alpha -= 25;
        if (proj->alpha < 50)
            proj->alpha = 50;
    }

    proj->velocity.x *= 0.96f;
    proj->velocity.y *= 0.96f;
    if (proj->ai[1] == 0.0f) {
        proj->ai[1] = (float)tr_rng_next_range(&sim->main_rand, 60, 121, 23211u)
            / 100.0f;
        proj->net_update = 1;
    }

    proj->scale = proj->ai[1];
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    proj->position.x = cx;
    proj->position.y = cy;
    nw = tr_f32_to_i32((float)14 * proj->ai[1]);
    nh = tr_f32_to_i32((float)14 * proj->ai[1]);
    proj->width = nw;
    proj->height = nh;
    proj->position.x -= (float)(nw / 2);
    proj->position.y -= (float)(nh / 2);
    return TR_TICK_OK;
}
