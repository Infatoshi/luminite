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

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any NewDust RNG. */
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    /* Culled NewDust returns 6000; caller writes still land on the dummy. */
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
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
    tr_tick_vec2_t dust_pos;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 72 Kill has no sim");
    if (!tr_projectile_style72_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 72 type=%d Projectile.cs 52624",
                                (int)proj->type);
    }

    /* Projectile.cs 52624-52643. PlaySound skipped under Main.dedServ.
     * 10 NewDust(type 212); off-screen culls before RNG. Dummy writes
     * still run, and hslToRgb(NextDouble) always draws. */
    center = proj_center(proj);
    num270 = tr_f32_to_i32(10.0f * proj->ai[1]);
    dust_pos.x = center.x - (float)num270;
    dust_pos.y = center.y - (float)num270;
    if (dust_on_screen(sim, dust_pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill NewDust on-screen type=410 Projectile.cs 52629");
    }

    for (n = 0; n < 10; n++) {
        tr_ck_value_t *slot;
        tr_ck_value_t *pos;
        tr_ck_value_t *vel;
        tr_ck_value_t *col;
        tr_ck_value_t *ng;
        tr_ck_value_t *sc;
        tr_tick_vec2_t d;
        tr_tick_vec2_t vector35;
        float inv;
        float vlen;
        double hue_d;
        float hue;
        uint8_t hr, hg, hb, ha;
        int32_t lr, lg, lb, la;

        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;

        /* Vector2.Normalize(dust.position - Center). FNA Vector2.cs 712. */
        d.x = 0.0f;
        d.y = 0.0f;
        vlen = 0.0f;
        if (slot) {
            pos = ck_obj_field(slot, "position");
            vel = ck_obj_field(slot, "velocity");
            if (!pos || pos->kind != TR_CK_KIND_VEC2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].position Projectile.cs 52631");
            if (!vel || vel->kind != TR_CK_KIND_VEC2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].velocity Projectile.cs 52634");
            d.x = pos->u.vec2.x - center.x;
            d.y = pos->u.vec2.y - center.y;
            inv = 1.0f / (float)sqrt((double)(d.x * d.x + d.y * d.y));
            vector35.x = d.x * inv;
            vector35.y = d.y * inv;
            pos->u.vec2.x = center.x + vector35.x * (float)num270 * proj->scale;
            pos->u.vec2.y = center.y + vector35.y * (float)num270 * proj->scale;
            /* num269 < 30 is always true for this 10-iteration loop. */
            vlen = (float)sqrt((double)(vel->u.vec2.x * vel->u.vec2.x
                                        + vel->u.vec2.y * vel->u.vec2.y));
            vel->u.vec2.x = vector35.x * vlen;
            vel->u.vec2.y = vector35.y * vlen;
        }

        hue_d = 0.4000000059604645
            + tr_rng_next_double(&sim->main_rand, 52638u) * 0.20000000298023224;
        hue = (float)hue_d;
        hsl_to_rgb(hue, 0.9f, 0.5f, 255, &hr, &hg, &hb, &ha);
        lr = color_lerp_chan(hr, 255, 0.3f);
        lg = color_lerp_chan(hg, 255, 0.3f);
        lb = color_lerp_chan(hb, 255, 0.3f);
        la = color_lerp_chan(ha, 255, 0.3f);
        if (slot) {
            col = ck_obj_field(slot, "color");
            if (!col || col->kind != TR_CK_KIND_COLOR)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].color Projectile.cs 52638");
            col->u.color.r = (uint8_t)lr;
            col->u.color.g = (uint8_t)lg;
            col->u.color.b = (uint8_t)lb;
            col->u.color.a = (uint8_t)la;
            ng = ck_obj_field(slot, "noGravity");
            if (!ng || ng->kind != TR_CK_KIND_BOOL)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].noGravity Projectile.cs 52640");
            ng->b = 1u;
            sc = ck_obj_field(slot, "scale");
            if (!sc || sc->kind != TR_CK_KIND_F32)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].scale Projectile.cs 52641");
            sc->u.f32 = 0.7f;
        }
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
