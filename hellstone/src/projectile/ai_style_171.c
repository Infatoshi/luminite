/* Exact port of Projectile.VanillaAI aiStyle 171
 * (ProjAIStyleID.HallowBossRainbowStreak).
 * Oracle: Projectile.cs 28746-28748 dispatch and
 * AI_171_HallowBossRainbowStreak at 32416-32504. Kill visuals at
 * 50926-50964 (type 931) and 51205-51232 (type 873).
 * Census ai_styles.json projectile style=171 types 873, 931.
 *
 * Unknown types fail closed. Dust.NewDust screen-culls before its own RNG;
 * argument NextFloat / NextVector2CircularEdge still run. PlaySound and
 * Lighting.AddLight are skipped under Main.dedServ. TrailingMode 2 is
 * handled in Projectile.Update. Type 931 OnTileCollide bounce is in
 * projectile_update.c.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style171_types[] = { 873, 931 };

int tr_projectile_style171_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style171_types) / sizeof(k_style171_types[0]); i++) {
        if (k_style171_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    return (float)3.14159265358979323846;
}

static float k_two_pi(void)
{
    return (float)3.14159265358979323846 * 2.0f;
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

static tr_tick_vec2_t center_of(const tr_tick_projectile_t *proj)
{
    /* Entity.Center getter. Entity.cs 75-78. Integer half-size. */
    return vec2(proj->position.x + (float)(proj->width / 2),
                proj->position.y + (float)(proj->height / 2));
}

static tr_tick_vec2_t player_center(const tr_tick_player_t *pl)
{
    return vec2(pl->position.x + (float)(pl->width / 2),
                pl->position.y + (float)(pl->height / 2));
}

static tr_tick_vec2_t npc_center(const tr_tick_npc_t *npc)
{
    return vec2(npc->position.x + (float)(npc->width / 2),
                npc->position.y + (float)(npc->height / 2));
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center default is zero. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = p.x * c - p.y * s;
    r.y = p.x * s + p.y * c;
    return r;
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 965. */
    return vec2((float)cos((double)f), (float)sin((double)f));
}

static float to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 964. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* Vector2.Normalize. FNA Vector2.cs 712-717. Zero becomes NaN. */
    float val = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    v.x *= val;
    v.y *= val;
    return v;
}

static tr_tick_vec2_t direction_to(tr_tick_vec2_t from, tr_tick_vec2_t dest)
{
    /* Entity.DirectionTo. Entity.cs 181. */
    return vec_normalize(vec2(dest.x - from.x, dest.y - from.y));
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue. Utils.cs 198-216. */
    if (clamped) {
        if (from < to) {
            if (t < from)
                return 0.0f;
            if (t > to)
                return 1.0f;
        } else {
            if (t < to)
                return 1.0f;
            if (t > from)
                return 0.0f;
        }
    }
    return (t - from) / (to - from);
}

static float math_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 235-238. */
    return a + (b - a) * t;
}

static float math_clamp(float v, float lo, float hi)
{
    /* MathHelper.Clamp. FNA MathHelper.cs 150-160. max first, then min. */
    if (v > hi)
        v = hi;
    if (v < lo)
        v = lo;
    return v;
}

static float math_hermite(float v1, float t1, float v2, float t2, float amount)
{
    /* MathHelper.Hermite. FNA MathHelper.cs 182-217. Tangents 0 in SmoothStep. */
    double dv1 = (double)v1;
    double dv2 = (double)v2;
    double dt1 = (double)t1;
    double dt2 = (double)t2;
    double s = (double)amount;
    double s2 = s * s;
    double s3 = s2 * s;
    double result;

    result = ((2.0 * dv1 - 2.0 * dv2 + dt2 + dt1) * s3)
        + ((3.0 * dv2 - 3.0 * dv1 - 2.0 * dt1 - dt2) * s2)
        + (dt1 * s) + dv1;
    return (float)result;
}

static float math_smoothstep(float a, float b, float amount)
{
    /* MathHelper.SmoothStep. FNA MathHelper.cs 269-278. */
    float t = math_clamp(amount, 0.0f, 1.0f);
    return math_hermite(a, 0.0f, b, 0.0f, t);
}

static tr_tick_vec2_t vec_smoothstep(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    /* Vector2.SmoothStep. FNA Vector2.cs. Component-wise. */
    return vec2(math_smoothstep(a.x, b.x, t), math_smoothstep(a.y, b.y, t));
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static float get_opacity(const tr_tick_projectile_t *proj)
{
    /* Projectile.Opacity getter. Projectile.cs 456-458. */
    return 1.0f - (float)proj->alpha / 255.0f;
}

static int32_t round_even_to_i32(double x)
{
    /* Math.Round(double) MidpointRounding.ToEven. Main.cs 41248. */
    double fl;
    double frac;
    int32_t n;

    if (x < 0.0)
        return -round_even_to_i32(-x);
    fl = floor(x);
    frac = x - fl;
    n = (int32_t)fl;
    if (frac > 0.5)
        return n + 1;
    if (frac < 0.5)
        return n;
    if ((n & 1) == 0)
        return n;
    return n + 1;
}

static uint8_t clamp_u8_from_i32(int32_t v)
{
    /* MathHelper.Clamp then (byte). Color.cs 1641. */
    if (v < 0)
        return 0;
    if (v > 255)
        return 255;
    return (uint8_t)v;
}

static double hue2rgb(double c, double t1, double t2)
{
    /* Main.hue2rgb. Main.cs 41270-41287. */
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

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} color_t;

static color_t hsl_to_rgb(float hue, float sat, float lum, uint8_t a)
{
    /* Main.hslToRgb. Main.cs 41242-41267. */
    color_t out;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    double num;
    double num2;
    double t;
    double c;
    double c2;
    double num3;

    out.a = a;
    if (sat == 0.0f) {
        r = clamp_u8_from_i32(round_even_to_i32((double)lum * 255.0));
        out.r = r;
        out.g = r;
        out.b = r;
        return out;
    }
    num = (double)hue;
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
    r = clamp_u8_from_i32(round_even_to_i32(c * 255.0));
    g = clamp_u8_from_i32(round_even_to_i32(c2 * 255.0));
    b = clamp_u8_from_i32(round_even_to_i32(num3 * 255.0));
    out.r = r;
    out.g = g;
    out.b = b;
    return out;
}

static color_t color_lerp(color_t a, color_t b, float amount)
{
    /* Color.Lerp. FNA Color.cs 1716-1724. */
    color_t out;
    float t;

    t = math_clamp(amount, 0.0f, 1.0f);
    out.r = clamp_u8_from_i32(tr_f32_to_i32((float)a.r + ((float)b.r - (float)a.r) * t));
    out.g = clamp_u8_from_i32(tr_f32_to_i32((float)a.g + ((float)b.g - (float)a.g) * t));
    out.b = clamp_u8_from_i32(tr_f32_to_i32((float)a.b + ((float)b.b - (float)a.b) * t));
    out.a = clamp_u8_from_i32(tr_f32_to_i32((float)a.a + ((float)b.a - (float)a.a) * t));
    return out;
}

static color_t color_scale(color_t c, float scale)
{
    /* Color operator *. FNA Color.cs 1838-1845. */
    color_t out;
    out.r = clamp_u8_from_i32(tr_f32_to_i32((float)c.r * scale));
    out.g = clamp_u8_from_i32(tr_f32_to_i32((float)c.g * scale));
    out.b = clamp_u8_from_i32(tr_f32_to_i32((float)c.b * scale));
    out.a = clamp_u8_from_i32(tr_f32_to_i32((float)c.a * scale));
    return out;
}

static color_t color_white(void)
{
    color_t c;
    c.r = 255;
    c.g = 255;
    c.b = 255;
    c.a = 255;
    return c;
}

static color_t from_tick_color(tr_tick_color_t c)
{
    color_t o;
    o.r = c.r;
    o.g = c.g;
    o.b = c.b;
    o.a = c.a;
    return o;
}

static int ai_171_get_color(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                            color_t *out)
{
    /* Projectile.AI_171_GetColor. Projectile.cs 32506-32514. */
    float opacity = get_opacity(proj);

    /* NPC.ShouldEmpressBeEnraged. NPC.cs 34040-34064. remixWorld writes
     * empressRageMode; standard worlds return Main.dayTime. */
    if (sim->world.remix_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ShouldEmpressBeEnraged remix Projectile.cs 32508");
    }
    if (sim->world.day_time) {
        float lerp_value = get_lerp_value(0.0f, 60.0f,
                                          (float)((int32_t)sim->world.time), 1);
        *out = color_scale(color_lerp(color_white(),
                                      from_tick_color(sim->world.our_favorite_color),
                                      lerp_value),
                           opacity);
        return TR_TICK_OK;
    }
    {
        float hue = fmodf(proj->ai[1] + 0.5f, 1.0f);
        if (hue < 0.0f)
            hue += 1.0f;
        *out = color_scale(hsl_to_rgb(hue, 1.0f, 0.5f, 255), opacity);
        return TR_TICK_OK;
    }
}

static color_t get_fairy_queen_weapons_color(const tr_tick_sim_t *sim,
                                             const tr_tick_projectile_t *proj)
{
    /* Projectile.GetFairyQueenWeaponsColor defaults. Projectile.cs 15991-16217.
     * Player name "luminite" is not a special case, so the hsl path runs. */
    float num2 = fmodf(proj->ai[1] + 0.5f, 1.0f);
    color_t color4;
    float opacity;

    (void)sim;
    if (num2 < 0.0f)
        num2 += 1.0f;
    color4 = hsl_to_rgb(num2, 1.0f, 0.5f, 255);
    opacity = get_opacity(proj);
    color4 = color_scale(color4, opacity);
    color4.a = clamp_u8_from_i32(tr_f32_to_i32((float)(int32_t)color4.a * 1.0f));
    return color4;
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

static int dust_dummy(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (out)
        *out = NULL;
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
                                "Main.dust missing for dummy write Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    if (out)
        *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int require_culled(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t line)
{
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %d",
                                (int)line);
    }
    return TR_TICK_OK;
}

static int dust_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int dust_mul_f32(tr_ck_value_t *slot, const char *name, float s)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 *= s;
    return 0;
}

static int dust_set_i32(tr_ck_value_t *slot, const char *name, int32_t v)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int dust_set_pos(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *v;
    if (!slot)
        return 0;
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x = x;
    v->u.vec2.y = y;
    return 0;
}

static int dust_set_vel(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *v;
    if (!slot)
        return 0;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x = x;
    v->u.vec2.y = y;
    return 0;
}

static int dust_add_vel(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *v;
    if (!slot)
        return 0;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
    return 0;
}

static int dust_mul_vel(tr_ck_value_t *slot, float s)
{
    tr_ck_value_t *v;
    if (!slot)
        return 0;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x *= s;
    v->u.vec2.y *= s;
    return 0;
}

static int dust_set_color(tr_ck_value_t *slot, color_t c)
{
    tr_ck_value_t *v;
    if (!slot)
        return 0;
    v = ck_obj_field(slot, "color");
    if (!v || v->kind != TR_CK_KIND_COLOR)
        return -1;
    v->u.color.r = c.r;
    v->u.color.g = c.g;
    v->u.color.b = c.b;
    v->u.color.a = c.a;
    return 0;
}

static tr_tick_vec2_t next_vector2_circular_edge(tr_tick_sim_t *sim, float hw,
                                                 float hh, uint32_t site)
{
    /* Utils.NextVector2CircularEdge via NextVector2Unit. Utils.cs 762-765. */
    float range = k_two_pi();
    float ang = range * rng_next_float(sim, site);
    tr_tick_vec2_t u = to_rotation_vector2(ang);
    return vec2(u.x * hw, u.y * hh);
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
    if (npc->active && npc->chaseable && npc->life_max > 5 && !npc->dont_take_damage
        && !npc->friendly)
        return !npc->immortal;
    return 0;
}

static int npc_index_in_range(int32_t index)
{
    /* Utils.IndexInRange. Utils.cs 1425-1430. Main.npc length 201. */
    if (index >= 0)
        return index < TR_TICK_SIM_NPC_CAP;
    return 0;
}

static int player_index_in_range(int32_t index)
{
    if (index >= 0)
        return index < TR_TICK_SIM_PLAYER_CAP;
    return 0;
}

static int find_target_los(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           int32_t *out)
{
    int32_t i;

    /* Projectile.FindTargetWithLineOfSight. Projectile.cs 32574-32593.
     * The loop is always 200. A chaseable NPC needs Collision.CanHit. */
    *out = -1;
    for (i = 0; i < 200; i++) {
        int flag;
        if (i >= sim->npc_count || !sim->npcs[i].active)
            continue;
        flag = npc_can_be_chased(&sim->npcs[i]);
        if (proj->local_npc_immunity[i] != 0)
            flag = 0;
        if (!flag)
            continue;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindTargetWithLineOfSight NPC Projectile.cs 32586");
    }
    return TR_TICK_OK;
}

static int type931_spawn_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t saved_alpha;
    color_t col;
    int i;
    int rc;
    tr_tick_vec2_t c;

    /* Projectile.cs 32433-32442. Argument RNG always runs; NewDustPerfect
     * screen-culls before Dust.NewDust RNG. */
    saved_alpha = proj->alpha;
    proj->alpha = 0;
    col = get_fairy_queen_weapons_color(sim, proj);
    proj->alpha = saved_alpha;
    c = center_of(proj);
    for (i = 0; i < 3; i++) {
        tr_tick_vec2_t edge;
        float mag;
        tr_ck_value_t *slot;

        edge = next_vector2_circular_edge(sim, 3.0f, 3.0f, 32439u);
        mag = rng_next_float(sim, 32439u) * 0.5f + 0.5f;
        edge.x *= mag;
        edge.y *= mag;
        rc = require_culled(sim, c, 32439);
        if (rc != TR_TICK_OK)
            return rc;
        slot = NULL;
        rc = dust_dummy(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        /* NewDust is culled, so newColor is not applied. NewDustPerfect
         * still writes position and velocity onto the dummy. */
        (void)col;
        if (dust_set_pos(slot, c.x, c.y) != 0
            || dust_set_vel(slot, edge.x, edge.y) != 0
            || dust_mul_f32(slot, "scale", 1.2f) != 0
            || dust_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] Projectile.cs 32439");
    }
    return TR_TICK_OK;
}

static int kill_type873_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num52 = 20;
    float num53;
    float num54;
    color_t value6;
    int num55;
    int rc;
    tr_tick_vec2_t c;

    /* Projectile.cs 51205-51232. PlaySound is absent. 20 NewDustPerfect
     * calls; off-screen culls before NewDust RNG. Each body still draws
     * two NextFloat values onto the dummy slot. */
    num53 = k_two_pi() / (float)num52;
    num54 = to_rotation(proj->velocity);
    rc = ai_171_get_color(sim, proj, &value6);
    if (rc != TR_TICK_OK)
        return rc;
    c = center_of(proj);
    for (num55 = 0; num55 < num52; num55++) {
        tr_ck_value_t *slot;
        tr_tick_vec2_t arm;
        float nf;
        color_t dust_col;
        float scale;

        rc = require_culled(sim, c, 51211);
        if (rc != TR_TICK_OK)
            return rc;
        slot = NULL;
        rc = dust_dummy(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        nf = rng_next_float(sim, 51216u);
        dust_col = color_lerp(value6, color_white(), nf * 0.4f);
        arm = to_rotation_vector2(num54);
        if (num55 % 4 == 0) {
            arm.x *= 3.2f;
            arm.y *= 3.2f;
            scale = 2.3f;
        } else if (num55 % 2 == 0) {
            arm.x *= 1.8f;
            arm.y *= 1.8f;
            scale = 1.9f;
        } else {
            scale = 1.6f;
        }
        if (dust_set_pos(slot, c.x, c.y) != 0
            || dust_set_f32(slot, "fadeIn", 1.0f) != 0
            || dust_set_bool(slot, "noGravity", 1) != 0
            || dust_set_i32(slot, "alpha", 100) != 0
            || dust_set_color(slot, dust_col) != 0
            || dust_set_vel(slot, arm.x, arm.y) != 0
            || dust_set_f32(slot, "scale", scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] Projectile.cs 51211");
        num54 += num53;
        nf = rng_next_float(sim, 51231u);
        if (dust_add_vel(slot, proj->velocity.x * nf * 0.5f,
                         proj->velocity.y * nf * 0.5f)
            != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] velocity Projectile.cs 51231");
    }
    return TR_TICK_OK;
}

static int kill_type931_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    color_t col;
    tr_tick_vec2_t target2;
    int32_t trail_len;
    int32_t num26;
    int rc;

    /* Projectile.cs 50926-50964. PlaySound skipped under dedServ.
     * NextFloat always runs. oldPos.Length is TrailCacheLength (20);
     * the typed bind stores 10 prefix slots. */
    col = get_fairy_queen_weapons_color(sim, proj);
    (void)col;
    target2 = center_of(proj);
    (void)rng_next_float(sim, 50930u);
    trail_len = tr_proj_sets_trail_cache_length(proj->type);
    if (trail_len <= 0)
        trail_len = 10;
    for (num26 = 0; num26 < trail_len; num26++) {
        tr_tick_vec2_t vector6;
        int32_t num27;
        float num28;
        float num29;

        if (num26 < 10)
            vector6 = proj->old_pos[num26];
        else {
            vector6.x = 0.0f;
            vector6.y = 0.0f;
        }
        if (vector6.x == 0.0f && vector6.y == 0.0f)
            break;
        num27 = tr_rng_next_range(&sim->main_rand, 1, 3, 50936u);
        num28 = math_lerp(0.3f, 1.0f,
                          get_lerp_value((float)trail_len, 0.0f, (float)num26, 1));
        if ((float)num26 >= (float)trail_len * 0.3f)
            num27--;
        if ((float)num26 >= (float)trail_len * 0.75f)
            num27 -= 2;
        /* vector6.DirectionTo(target2).SafeNormalize is unused. */
        target2 = vector6;
        (void)target2;
        for (num29 = 0.0f; num29 < (float)num27; num29 += 1.0f) {
            tr_ck_value_t *slot;
            rc = require_culled(sim, vector6, 50947);
            if (rc != TR_TICK_OK)
                return rc;
            slot = NULL;
            rc = dust_dummy(sim, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (dust_mul_vel(slot, rng_next_float(sim, 50949u) * 0.8f) != 0
                || dust_set_bool(slot, "noGravity", 1) != 0
                || dust_set_f32(slot, "scale",
                                0.9f + rng_next_float(sim, 50951u) * 1.2f)
                    != 0
                || dust_set_f32(slot, "fadeIn",
                                rng_next_float(sim, 50952u) * 1.2f * num28)
                    != 0
                || dust_mul_f32(slot, "scale", num28) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000] Projectile.cs 50947");
            /* num30 == 6000 under the cull, so CloneDust is skipped. */
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_171_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 171 Kill has no sim");
    if (proj->type == 873)
        return kill_type873_visuals(sim, proj);
    if (proj->type == 931)
        return kill_type931_visuals(sim, proj);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Kill aiStyle 171 type=%d Projectile.cs 50708",
                            (int)proj->type);
}

int tr_projectile_ai_style_171(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag = 0;
    int flag2 = 0;
    float num = 140.0f;
    float num2 = 30.0f;
    float num3 = 0.98f;
    float value = 0.05f;
    float value2 = 0.1f;
    float num4 = 30.0f;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 171 has no sim");
    if (!tr_projectile_style171_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_171 type=%d Projectile.cs 32416",
                                (int)proj->type);
    }

    /* Projectile.cs 32426-32444. */
    if (proj->type == 931) {
        num = 180.0f;
        num2 = 20.0f;
        num4 = 30.0f;
        num3 = 0.97f;
        value = 0.075f;
        value2 = 0.125f;
        if (proj->time_left == 238) {
            rc = type931_spawn_dust(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 32446-32449. */
    if ((float)proj->time_left > num)
        flag = 1;
    else if ((float)proj->time_left > num2)
        flag2 = 1;

    /* Projectile.cs 32451-32455. Curve velocity writes keep the oracle
     * float order: scale, then RotatedBy of the Cos argument. */
    if (flag) {
        float who = (float)proj->who_am_i;
        float num6 = (float)cos((double)(fmodf(who, 6.0f) / 6.0f
                                         + proj->position.x / 320.0f
                                         + proj->position.y / 160.0f));
        float ang;
        proj->velocity.x *= num3;
        proj->velocity.y *= num3;
        ang = num6 * k_two_pi() * 0.125f * 1.0f / 30.0f;
        proj->velocity = vec_rotated_by(proj->velocity, (double)ang);
    }

    /* Projectile.cs 32457-32473. */
    if (proj->friendly) {
        int32_t num7 = tr_f32_to_i32(proj->ai[0]);
        int chased = 0;
        if (npc_index_in_range(num7)) {
            if (num7 < sim->npc_count)
                chased = npc_can_be_chased(&sim->npcs[num7]);
            if (!chased) {
                num7 = -1;
                proj->ai[0] = -1.0f;
                proj->net_update = 1;
            }
        }
        if (num7 == -1) {
            int32_t num8 = -1;
            rc = find_target_los(sim, proj, &num8);
            if (rc != TR_TICK_OK)
                return rc;
            if (num8 != -1) {
                num7 = num8;
                proj->ai[0] = (float)num8;
                proj->net_update = 1;
            }
        }
    }

    /* Projectile.cs 32475-32500. */
    if (flag2) {
        int32_t num9 = tr_f32_to_i32(proj->ai[0]);
        tr_tick_vec2_t value3 = proj->velocity;
        if (proj->hostile && player_index_in_range(num9)) {
            tr_tick_player_t *pl;
            tr_tick_vec2_t dir;
            if (num9 >= sim->player_count) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_171 player slot Projectile.cs 32479");
            }
            pl = &sim->players[num9];
            dir = direction_to(center_of(proj), player_center(pl));
            value3.x = dir.x * num4;
            value3.y = dir.y * num4;
        }
        if (proj->friendly) {
            if (npc_index_in_range(num9)) {
                tr_tick_vec2_t dir;
                if (proj->time_left < 10)
                    proj->time_left = 10;
                if (num9 >= sim->npc_count) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_171 npc slot Projectile.cs 32488");
                }
                dir = direction_to(center_of(proj), npc_center(&sim->npcs[num9]));
                value3.x = dir.x * num4;
                value3.y = dir.y * num4;
            } else {
                proj->time_left--;
            }
        }
        {
            float amount = math_lerp(value, value2,
                                     get_lerp_value(num, 30.0f, (float)proj->time_left, 1));
            proj->velocity = vec_smoothstep(proj->velocity, value3, amount);
            if (proj->type == 931) {
                float damp = math_lerp(0.85f, 1.0f,
                                       get_lerp_value(0.0f, 90.0f, (float)proj->time_left, 1));
                proj->velocity.x *= damp;
                proj->velocity.y *= damp;
            }
        }
    }

    /* Projectile.cs 32502-32503. */
    set_opacity(proj, get_lerp_value(240.0f, 220.0f, (float)proj->time_left, 1));
    proj->rotation = to_rotation(proj->velocity) + k_pi() / 2.0f;
    return TR_TICK_OK;
}
