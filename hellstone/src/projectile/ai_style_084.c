/* Exact port of Projectile.VanillaAI aiStyle 84 (ProjAIStyleID.ThickLaser).
 * Oracle: Projectile.cs 23963-24321 inline body.
 * Census ai_styles.json projectile style=84 types 455, 461, 537, 632, 642.
 *
 * Parent anchors: 455 -> NPC 396/400, 537 -> NPC 411, 461 -> projectile 460,
 * 632 -> projectile 633, 642 -> projectile 641. Unknown types fail closed.
 * Dust.NewDust screen-culls before its own RNG (Dust.cs 161-165); callers
 * still write Main.dust[6000]. Sound is skipped under Main.dedServ; the
 * beam CastLight lines are ported. Type 632's GetLastPrismHue / WaterShaderData tail
 * (Projectile.cs 24268-24320) is fail-closed if scale and localAI[1] enter
 * it; fixtures keep parent 633 at ai[0]=0 so scale stays 0 and the tail
 * does not run.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style84_types[] = { 455, 461, 537, 632, 642 };

int tr_projectile_style84_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style84_types) / sizeof(k_style84_types[0]); i++) {
        if (k_style84_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 23963. */
    return (float)3.14159265358979323846;
}

static int vec2_has_nans(float x, float y)
{
    /* Vector2.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static float vec2_len(float x, float y)
{
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * inv;
    *oy = y * inv;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static void to_rotation_vector2(float f, float *ox, float *oy)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    *ox = (float)cos((double)f);
    *oy = (float)sin((double)f);
}

static void vec2_rotated_by(float x, float y, double radians, float *ox, float *oy)
{
    /* FNA Vector2.RotatedBy(double). */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = x * c - y * s;
    *oy = x * s + y * c;
}

static float math_helper_lerp(float a, float b, float amount)
{
    return a + (b - a) * amount;
}

static float math_helper_clamp(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_helper_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static float ent_cx(const tr_tick_projectile_t *p)
{
    /* Entity.Center X: int half width. */
    return p->position.x + (float)(p->width / 2);
}

static float ent_cy(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static float center_x(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)p->width * 0.5f;
}

static float center_y(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)p->height * 0.5f;
}

static float npc_center_x(const tr_tick_npc_t *n)
{
    return n->position.x + (float)n->width * 0.5f;
}

static float npc_center_y(const tr_tick_npc_t *n)
{
    return n->position.y + (float)n->height * 0.5f;
}

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    p->position.x = cx - (float)p->width * 0.5f;
    p->position.y = cy - (float)p->height * 0.5f;
}

static void vec2_from_elipse(float ang_x, float ang_y, float sz_x, float sz_y,
                             float *ox, float *oy)
{
    /* Utils.Vector2FromElipse. Utils.cs 561-575. */
    float nx;
    float ny;
    float vx;
    float vy;

    if (sz_x == 0.0f && sz_y == 0.0f) {
        *ox = 0.0f;
        *oy = 0.0f;
        return;
    }
    if (ang_x == 0.0f && ang_y == 0.0f) {
        *ox = 0.0f;
        *oy = 0.0f;
        return;
    }
    vec2_normalize(ang_x, ang_y, &ang_x, &ang_y);
    vec2_normalize(sz_x, sz_y, &vx, &vy);
    vx = 1.0f / vx;
    vy = 1.0f / vy;
    ang_x *= vx;
    ang_y *= vy;
    vec2_normalize(ang_x, ang_y, &nx, &ny);
    *ox = nx * sz_x / 2.0f;
    *oy = ny * sz_y / 2.0f;
}

static int spray_dust_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           float tip_x, float tip_y, int times, float dbl_mul,
                           float dbl_add, float dust_scale, uint32_t site)
{
    int i;
    int rc;
    /* 455 / 642 spray dust 229; 461 / 537 spray dust 226. */
    int32_t dtype = (proj->type == 455 || proj->type == 642) ? 229 : 226;

    for (i = 0; i < times; i++) {
        /* Projectile.cs 24175-24180 / 24196-24201 / 24219-24225 / 24246-24251. */
        float rot = vec2_to_rotation(proj->velocity.x, proj->velocity.y);
        float mag;
        int32_t ds = 6000;

        rot += (tr_rng_next_max(&sim->main_rand, 2, site) == 1 ? -1.0f : 1.0f)
            * (k_pi() / 2.0f);
        mag = (float)tr_rng_next_double(&sim->main_rand, site) * dbl_mul + dbl_add;
        rc = tr_npc_dust_new(sim, tip_x, tip_y, 0, 0, dtype, (float)cos((double)rot) * mag,
                             (float)sin((double)rot) * mag, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", dust_scale);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int smoke_dust_maybe(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            float tip_x, float tip_y, int32_t max_exclusive,
                            uint32_t site)
{
    int rc;
    float t;
    float rx;
    float ry;
    float vx;
    float vy;
    int32_t ds = 6000;

    if (tr_rng_next_max(&sim->main_rand, max_exclusive, site) != 0)
        return TR_TICK_OK;
    t = (float)tr_rng_next_double(&sim->main_rand, site) - 0.5f;
    vec2_rotated_by(proj->velocity.x, proj->velocity.y, 1.5707963705062866,
                    &rx, &ry);
    rx *= t * (float)proj->width;
    ry *= t * (float)proj->width;
    rc = tr_npc_dust_new(sim, tip_x + rx - 4.0f, tip_y + ry - 4.0f, 8, 8, 31, 0.0f, 0.0f, 100,
                         0, 0, 0, 0, 1.5f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, tr_zero_minus_abs_f(vy));
    return rc;
}

static const char *const k_prism_names[] = {
    "Cenx", "Crowno", "Tsuki", "Yoraiz0r", "Lazure", "Jaxrud", "Ghostar", "Devalaous",
    "Leinfors", "Aeroblop", "Doylee", "Darkhalis", "Arkhalis", "Nike Leon", "Suweeka", "W1K",
    "Grox The Great", "Acamaeda", "Alchemystics", "Antithesis", "Aurora3500", "Bame", "Criddle",
    "Darthkitten", "darthmorf", "Discipile", "Jenosis", "Kazzymodus", "Khaios", "Loki",
    "ManaUser", "Mid", "Nimbus", "ppowersteef", "RBrandon", "Redigit", "Serenity", "Sigma",
    "teiull", "Unit One", "Vulpes Inculta", "Waze3174", "Xman101", "Zoomo", "Random",
    "bluemagic123", "blushiemagic"
};

static int prism_special_name(const tr_tick_sim_t *sim, const tr_tick_player_t *pl)
{
    int32_t n = pl->name;
    size_t k;

    if (n < 0 || n >= sim->str_n)
        return 0;
    for (k = 0; k < sizeof(k_prism_names) / sizeof(k_prism_names[0]); k++) {
        size_t len = strlen(k_prism_names[k]);

        if ((size_t)sim->str_len[n] == len
            && memcmp(sim->str_buf + sim->str_off[n], k_prism_names[k], len) == 0)
            return 1;
    }
    return 0;
}

static void rgb_to_hsl_h(uint8_t r8, uint8_t g8, uint8_t b8, float *h)
{
    /* Main.rgbToHsl X. Main.cs 41290-41324. */
    float r = (float)(int)r8 / 255.0f, g = (float)(int)g8 / 255.0f, b = (float)(int)b8 / 255.0f;
    float mx = r > g ? r : g, mn = r < g ? r : g, d, num4 = 0.0f;

    mx = mx > b ? mx : b;
    mn = mn < b ? mn : b;
    if (mx == mn) {
        *h = 0.0f;
        return;
    }
    d = mx - mn;
    if (mx == r)
        num4 = (g - b) / d + (float)(g < b ? 6 : 0);
    if (mx == g)
        num4 = (b - r) / d + 2.0f;
    if (mx == b)
        num4 = (r - g) / d + 4.0f;
    *h = num4 / 6.0f;
}

static uint8_t lerp_u8(uint8_t a, uint8_t b, float t)
{
    /* Color.Lerp: (int)MathHelper.Lerp(a, b, clamp(t)). */
    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;
    return (uint8_t)(int)((float)a + ((float)b - (float)a) * t);
}

/* Last Prism beam tip. Projectile.cs 24268-24318; the WaterDistortion ripple
 * (24312) is presentation. */
static int last_prism_tip(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_tick_player_t *pl;
    float lum = 0.5f, amul = 0.0f, hue, x5, tx, ty;
    uint8_t cr, cg, cb, ca;
    int32_t k;
    int rc;

    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "632 owner Projectile.cs 16222");
    pl = &sim->players[proj->owner];
    /* GetLastPrismHue. Projectile.cs 16220-16359. */
    if (pl->active && prism_special_name(sim, pl))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GetLastPrismHue player name Projectile.cs 16224");
    hue = (float)(int32_t)proj->ai[0] / 6.0f;
    tr_projectile_hsl_to_rgb(hue, 1.0f, lum, &cr, &cg, &cb);
    ca = (uint8_t)(int32_t)((float)(int)255 * amul);
    tx = ent_cx(proj) + proj->velocity.x * (proj->local_ai[1] - 14.5f * proj->scale);
    ty = ent_cy(proj) + proj->velocity.y * (proj->local_ai[1] - 14.5f * proj->scale);
    rgb_to_hsl_h((uint8_t)sim->world.disco_r, (uint8_t)sim->world.disco_g,
                 (uint8_t)sim->world.disco_b, &x5);
    for (k = 0; k < 2; k++) {
        float rot = vec2_to_rotation(proj->velocity.x, proj->velocity.y), mag, h2, t;
        int32_t ds = 6000;
        uint8_t hr, hg, hb;

        rot += (tr_rng_next_max(&sim->main_rand, 2, 24280u) == 1 ? -1.0f : 1.0f) * (k_pi() / 2.0f);
        mag = (float)tr_rng_next_double(&sim->main_rand, 24281u) * 0.8f + 1.0f;
        rc = tr_npc_dust_new(sim, tx, ty, 0, 0, 267, (float)cos((double)rot) * mag,
                             (float)sin((double)rot) * mag, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_color(sim, ds, "color", cr, cg, cb, ca);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
        if (rc == TR_TICK_OK && proj->scale > 1.0f) {
            rc = tr_npc_dust_scale_velocity(sim, ds, proj->scale, proj->scale);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f * proj->scale);
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK && proj->scale != 1.4f && ds != 6000) {
            int32_t d2 = 6000;
            float sc = 0.0f;
            tr_ck_value_t *o;

            rc = tr_npc_dust_clone(sim, ds, &d2);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_color(sim, d2, "color", 255, 255, 255, 255);
            o = rc == TR_TICK_OK ? tr_npc_dust_obj(sim, d2) : NULL;
            if (o) {
                tr_ck_value_t *f = tr_ck_obj_field_fast(o, "scale");

                if (f && f->kind == TR_CK_KIND_F32)
                    sc = f->u.f32;
                rc = tr_npc_dust_set_f32(sim, d2, "scale", sc / 2.0f);
            }
        }
        if (rc != TR_TICK_OK)
            return rc;
        h2 = x5 + (float)tr_rng_next_double(&sim->main_rand, 24305u) * 0.4f;
        h2 = fmodf(h2, 1.0f);
        tr_projectile_hsl_to_rgb(h2, 1.0f, 0.75f, &hr, &hg, &hb);
        t = proj->scale / 1.4f;
        rc = tr_npc_dust_set_color(sim, ds, "color", lerp_u8(cr, hr, t), lerp_u8(cg, hg, t),
                                   lerp_u8(cb, hb, t), lerp_u8(ca, 255, t));
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = smoke_dust_maybe(sim, proj, tx, ty, 5, 24308u);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_cast_light_line(sim, ent_cx(proj), ent_cy(proj),
                              ent_cx(proj) + proj->velocity.x * proj->local_ai[1],
                              ent_cy(proj) + proj->velocity.y * proj->local_ai[1],
                              (float)proj->width * proj->scale, (float)cr / 255.0f * 0.3f,
                              (float)cg / 255.0f * 0.3f, (float)cb / 255.0f * 0.3f, 0);
}

static int beam_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                     float tip_x, float tip_y, int times, float dbl_mul,
                     float dbl_add, float dust_scale, uint32_t site)
{
    int rc;

    rc = spray_dust_loop(sim, proj, tip_x, tip_y, times, dbl_mul, dbl_add,
                         dust_scale, site);
    if (rc != TR_TICK_OK)
        return rc;
    return smoke_dust_maybe(sim, proj, tip_x, tip_y, 5, site);
}

static void fill_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int parent_idx(float ai1)
{
    return tr_f32_to_i32(ai1);
}

static int style84_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    return tr_projectile_kill(sim, proj);
}

int tr_projectile_ai_style_084(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int has_sample;
    float sample_x;
    float sample_y;
    int pidx;
    int rc;
    float num715;
    float num716;
    float num717;
    float samples[3];
    float num718;
    float amount;
    tr_collision_query_t cq;
    int i;
    float sampling_point_x;
    float sampling_point_y;
    float tip_x;
    float tip_y;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 84 has no sim");
    if (!tr_projectile_style84_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 84 type=%d Projectile.cs 23963",
                                (int)proj->type);
    }

    has_sample = 0;
    sample_x = 0.0f;
    sample_y = 0.0f;

    /* Projectile.cs 23966-23967. */
    if (vec2_has_nans(proj->velocity.x, proj->velocity.y)
        || (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f)) {
        proj->velocity.x = 0.0f;
        proj->velocity.y = -1.0f;
    }

    pidx = parent_idx(proj->ai[1]);

    if (proj->type == 455) {
        tr_tick_npc_t *npc;
        if (pidx < 0 || pidx >= TR_TICK_SIM_NPC_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 84 type 455 npc index Projectile.cs 23969");
        }
        npc = &sim->npcs[pidx];
        if (npc->active && npc->type == 396) {
            float ang_x;
            float ang_y;
            float vx;
            float vy;
            if (npc->ai[0] == -2.0f)
                return style84_kill(sim, proj);
            to_rotation_vector2(npc->local_ai[0], &ang_x, &ang_y);
            vec2_from_elipse(ang_x, ang_y, 27.0f * npc->local_ai[1],
                             59.0f * npc->local_ai[1], &vx, &vy);
            proj->position.x = npc_center_x(npc) + vx
                - (float)proj->width / 2.0f;
            proj->position.y = npc_center_y(npc) + vy
                - (float)proj->height / 2.0f;
        } else if (npc->active && npc->type == 400) {
            float ang_x;
            float ang_y;
            float vx;
            float vy;
            to_rotation_vector2(npc->local_ai[0], &ang_x, &ang_y);
            vec2_from_elipse(ang_x, ang_y, 30.0f * npc->local_ai[1],
                             30.0f * npc->local_ai[1], &vx, &vy);
            proj->position.x = npc_center_x(npc) + vx
                - (float)proj->width / 2.0f;
            proj->position.y = npc_center_y(npc) + vy
                - (float)proj->height / 2.0f;
        } else {
            return style84_kill(sim, proj);
        }
    } else if (proj->type == 537) {
        tr_tick_npc_t *npc;
        if (pidx < 0 || pidx >= TR_TICK_SIM_NPC_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 84 type 537 npc index Projectile.cs 23982");
        }
        npc = &sim->npcs[pidx];
        if (!(npc->active && npc->type == 411))
            return style84_kill(sim, proj);
        proj->position.x = npc_center_x(npc) + (float)(npc->direction * 6)
            - (float)proj->width / 2.0f;
        proj->position.y = npc_center_y(npc) + -4.0f
            - (float)proj->height / 2.0f + (0.0f - npc->gfx_off_y);
    } else if (proj->type == 461) {
        tr_tick_projectile_t *parent;
        float nx;
        float ny;
        if (pidx < 0 || pidx >= TR_TICK_SIM_PROJECTILE_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 84 type 461 parent index Projectile.cs 23986");
        }
        parent = &sim->projectiles[pidx];
        if (!(parent->active && parent->type == 460))
            return style84_kill(sim, proj);
        vec2_normalize(parent->velocity.x, parent->velocity.y, &nx, &ny);
        proj->position.x = center_x(parent) + nx * 16.0f
            - (float)proj->width / 2.0f;
        proj->position.y = center_y(parent) + ny * 16.0f
            - (float)proj->height / 2.0f + (0.0f - parent->gfx_off_y);
        proj->velocity.x = nx;
        proj->velocity.y = ny;
    } else if (proj->type == 642) {
        tr_tick_projectile_t *parent;
        float vx;
        float vy;
        float rx;
        float ry;
        float ang;
        if (pidx < 0 || pidx >= TR_TICK_SIM_PROJECTILE_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 84 type 642 parent index Projectile.cs 23991");
        }
        parent = &sim->projectiles[pidx];
        if (!(parent->active && parent->type == 641))
            return style84_kill(sim, proj);
        set_center(proj, center_x(parent), center_y(parent));
        to_rotation_vector2(proj->ai[0], &vx, &vy);
        ang = (float)(-parent->direction) * (k_pi() / 3.0f) / 50.0f;
        vec2_rotated_by(vx, vy, (double)ang, &rx, &ry);
        proj->ai[0] = vec2_to_rotation(rx, ry);
        vec2_normalize(rx, ry, &proj->velocity.x, &proj->velocity.y);
    } else {
        tr_tick_projectile_t *parent;
        float num705;
        float nx;
        float ny;
        float num706;
        float num707;
        float zero2x;
        float zero2y;
        float num708;
        float num709;
        float num710;
        float num711;
        float uyx;
        float uyy;
        float zsx;
        float zsy;
        float prot;
        float prx;
        float pry;
        tr_tick_player_t *pl;
        int hit;

        if (proj->type != 632)
            return style84_kill(sim, proj);
        if (pidx < 0 || pidx >= TR_TICK_SIM_PROJECTILE_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 84 type 632 parent index Projectile.cs 23999");
        }
        parent = &sim->projectiles[pidx];
        if (!(parent->active && parent->type == 633))
            return style84_kill(sim, proj);

        /* Projectile.cs 24004-24053. */
        num705 = (float)tr_f32_to_i32(proj->ai[0]) - 2.5f;
        vec2_normalize(parent->velocity.x, parent->velocity.y, &nx, &ny);
        num706 = num705 * (k_pi() / 6.0f);
        num707 = 20.0f;
        zero2x = 0.0f;
        zero2y = 0.0f;
        num708 = 1.0f;
        num709 = 15.0f;
        num710 = -2.0f;
        if (parent->ai[0] < 180.0f) {
            num708 = 1.0f - parent->ai[0] / 180.0f;
            num709 = 20.0f - parent->ai[0] / 180.0f * 14.0f;
            if (parent->ai[0] < 120.0f) {
                num707 = 20.0f - 4.0f * (parent->ai[0] / 120.0f);
                set_opacity(proj, parent->ai[0] / 120.0f * 0.4f);
            } else {
                num707 = 16.0f - 10.0f * ((parent->ai[0] - 120.0f) / 60.0f);
                set_opacity(proj, 0.4f + (parent->ai[0] - 120.0f) / 60.0f * 0.6f);
            }
            num710 = -22.0f + parent->ai[0] / 180.0f * 20.0f;
        } else {
            num708 = 0.0f;
            num707 = 1.75f;
            num709 = 6.0f;
            set_opacity(proj, 1.0f);
            num710 = -2.0f;
        }
        num711 = (parent->ai[0] + num705 * num707) / (num707 * 6.0f)
            * (k_pi() * 2.0f);
        vec2_rotated_by(0.0f, 1.0f, (double)num711, &uyx, &uyy);
        num706 = uyy * (k_pi() / 6.0f) * num708;
        zsx = uyx * 4.0f;
        zsy = uyy * num709;
        prot = vec2_to_rotation(parent->velocity.x, parent->velocity.y);
        vec2_rotated_by(zsx, zsy, (double)prot, &zero2x, &zero2y);
        proj->position.x = center_x(parent) + nx * 16.0f
            - (float)proj->width / 2.0f;
        proj->position.y = center_y(parent) + ny * 16.0f
            - (float)proj->height / 2.0f + (0.0f - parent->gfx_off_y);
        to_rotation_vector2(prot, &prx, &pry);
        proj->position.x += prx * num710;
        proj->position.y += pry * num710;
        proj->position.x += zero2x;
        proj->position.y += zero2y;
        vec2_rotated_by(nx, ny, (double)num706, &proj->velocity.x,
                        &proj->velocity.y);
        proj->scale = 1.4f * (1.0f - num708);
        proj->damage = parent->damage;
        if (parent->ai[0] >= 180.0f) {
            proj->damage *= 3;
            has_sample = 1;
            sample_x = center_x(parent);
            sample_y = center_y(parent);
        }
        if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented type 632 owner Projectile.cs 24049");
        }
        pl = &sim->players[proj->owner];
        fill_cq(sim, &cq);
        hit = tr_collision_can_hit_line(&cq,
                                        pl->position.x + (float)pl->width * 0.5f,
                                        pl->position.y + (float)pl->height * 0.5f,
                                        0, 0,
                                        center_x(parent), center_y(parent),
                                        0, 0);
        if (!hit) {
            has_sample = 1;
            sample_x = pl->position.x + (float)pl->width * 0.5f;
            sample_y = pl->position.y + (float)pl->height * 0.5f;
        }
        proj->friendly = parent->ai[0] > 30.0f ? 1u : 0u;
    }

    /* Projectile.cs 24055-24056. */
    if (vec2_has_nans(proj->velocity.x, proj->velocity.y)
        || (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f)) {
        proj->velocity.x = 0.0f;
        proj->velocity.y = -1.0f;
    }

    if (proj->type == 461) {
        float s;
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 300.0f)
            return style84_kill(sim, proj);
        s = (float)sin((double)(proj->ai[0] * k_pi() / 300.0f)) * 10.0f;
        proj->scale = s;
        if (proj->scale > 1.0f)
            proj->scale = 1.0f;
    }

    if (proj->type == 455) {
        float num712;
        float s;
        if (proj->local_ai[0] == 0.0f) {
            /* SoundEngine.PlaySound skipped under Main.dedServ. */
        }
        num712 = 1.0f;
        pidx = parent_idx(proj->ai[1]);
        if (pidx >= 0 && pidx < TR_TICK_SIM_NPC_CAP
            && sim->npcs[pidx].type == 400)
            num712 = 0.4f;
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 180.0f)
            return style84_kill(sim, proj);
        s = (float)sin((double)(proj->local_ai[0] * k_pi() / 180.0f)) * 10.0f
            * num712;
        proj->scale = s;
        if (proj->scale > num712)
            proj->scale = num712;
    }

    if (proj->type == 642) {
        float s;
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 50.0f)
            return style84_kill(sim, proj);
        s = (float)sin((double)(proj->local_ai[0] * k_pi() / 50.0f)) * 10.0f
            * 1.0f;
        proj->scale = s;
        if (proj->scale > 1.0f)
            proj->scale = 1.0f;
    }

    if (proj->type == 537) {
        float s;
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 90.0f)
            return style84_kill(sim, proj);
        s = (float)sin((double)(proj->local_ai[0] * k_pi() / 90.0f)) * 10.0f
            * 0.8f;
        proj->scale = s;
        if (proj->scale > 0.8f)
            proj->scale = 0.8f;
    }

    /* Projectile.cs 24115-24120. */
    num715 = vec2_to_rotation(proj->velocity.x, proj->velocity.y);
    if (proj->type == 455)
        num715 += proj->ai[0];
    proj->rotation = num715 - k_pi() / 2.0f;
    to_rotation_vector2(num715, &proj->velocity.x, &proj->velocity.y);

    num716 = 0.0f;
    num717 = 0.0f;
    sampling_point_x = center_x(proj);
    sampling_point_y = center_y(proj);
    if (has_sample) {
        sampling_point_x = sample_x;
        sampling_point_y = sample_y;
    }
    if (proj->type == 455) {
        num716 = 3.0f;
        num717 = (float)proj->width;
    } else if (proj->type == 461) {
        num716 = 2.0f;
        num717 = 0.0f;
    } else if (proj->type == 642) {
        num716 = 2.0f;
        num717 = 0.0f;
    } else if (proj->type == 632) {
        num716 = 2.0f;
        num717 = 0.0f;
    } else if (proj->type == 537) {
        num716 = 2.0f;
        num717 = 0.0f;
    }

    /* Collision.LaserScan. Collision.cs 3102. Width 0 makes every sample
     * identical, so the 3-sample helper matches a 2-sample average. */
    samples[0] = 0.0f;
    samples[1] = 0.0f;
    samples[2] = 0.0f;
    fill_cq(sim, &cq);
    if (tr_collision_laser_scan(&cq, sampling_point_x, sampling_point_y,
                                proj->velocity.x, proj->velocity.y,
                                num717 * proj->scale, 2400.0f, samples, 3)
        != TR_CQ_OK) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "LaserScan threw Projectile.cs 24149");
    }
    num718 = 0.0f;
    {
        int32_t nscan = tr_f32_to_i32(num716);
        if (nscan < 1)
            nscan = 1;
        if (nscan > 3)
            nscan = 3;
        for (i = 0; i < nscan; i++)
            num718 += samples[i];
        num718 /= num716;
    }

    amount = 0.5f;
    if (proj->type == 455) {
        tr_tick_npc_t *npc;
        pidx = parent_idx(proj->ai[1]);
        if (pidx >= 0 && pidx < TR_TICK_SIM_NPC_CAP) {
            npc = &sim->npcs[pidx];
            if (npc->type == 396) {
                tr_tick_player_t *pl;
                int32_t t = npc->target;
                int hit;
                if (t < 0 || t >= TR_TICK_SIM_PLAYER_CAP) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented type 455 target Projectile.cs 24160");
                }
                pl = &sim->players[t];
                fill_cq(sim, &cq);
                hit = tr_collision_can_hit_line(&cq, npc->position.x,
                                                npc->position.y, npc->width,
                                                npc->height, pl->position.x,
                                                pl->position.y, pl->width,
                                                pl->height);
                if (!hit) {
                    float dx = npc_center_x(npc)
                        - (pl->position.x + (float)pl->width * 0.5f);
                    float dy = npc_center_y(npc)
                        - (pl->position.y + (float)pl->height * 0.5f);
                    float dist = vec2_len(dx, dy) + 150.0f;
                    if (dist < 2400.0f)
                        num718 = dist;
                    else
                        num718 = 2400.0f;
                    amount = 0.75f;
                }
            }
        }
    }
    if (proj->type == 632)
        amount = 0.75f;

    proj->local_ai[1] = math_helper_lerp(proj->local_ai[1], num718, amount);

    if (proj->type == 455) {
        tip_x = center_x(proj) + proj->velocity.x * (proj->local_ai[1] - 14.0f);
        tip_y = center_y(proj) + proj->velocity.y * (proj->local_ai[1] - 14.0f);
        rc = beam_dust(sim, proj, tip_x, tip_y, 2, 2.0f, 2.0f, 1.7f, 24176u);
        if (rc != TR_TICK_OK)
            return rc;
        /* v3_1 = (0.3, 0.65, 0.7), CastLight along the beam. Projectile.cs 24191-24192. */
        rc = tr_cast_light_line(sim, ent_cx(proj), ent_cy(proj),
                                ent_cx(proj) + proj->velocity.x * proj->local_ai[1],
                                ent_cy(proj) + proj->velocity.y * proj->local_ai[1],
                                (float)proj->width * proj->scale, 0.3f, 0.65f, 0.7f, 0);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 642) {
        tip_x = center_x(proj) + proj->velocity.x * (proj->local_ai[1] - 14.0f);
        tip_y = center_y(proj) + proj->velocity.y * (proj->local_ai[1] - 14.0f);
        rc = beam_dust(sim, proj, tip_x, tip_y, 2, 2.0f, 2.0f, 1.7f, 24197u);
        if (rc != TR_TICK_OK)
            return rc;
        /* Projectile.cs 24213-24214. */
        rc = tr_cast_light_line(sim, ent_cx(proj), ent_cy(proj),
                                ent_cx(proj) + proj->velocity.x * proj->local_ai[1],
                                ent_cy(proj) + proj->velocity.y * proj->local_ai[1],
                                (float)proj->width * proj->scale, 0.3f, 0.65f, 0.7f, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type == 461) {
        tip_x = center_x(proj) + proj->velocity.x * (proj->local_ai[1] - 8.0f);
        tip_y = center_y(proj) + proj->velocity.y * (proj->local_ai[1] - 8.0f);
        rc = beam_dust(sim, proj, tip_x, tip_y, 2, 0.8f, 1.0f, 1.2f, 24220u);
        if (rc != TR_TICK_OK)
            return rc;
        /* Projectile.cs 24236-24237. */
        rc = tr_cast_light_line(sim, ent_cx(proj), ent_cy(proj),
                                ent_cx(proj) + proj->velocity.x * proj->local_ai[1],
                                ent_cy(proj) + proj->velocity.y * proj->local_ai[1],
                                (float)proj->width * proj->scale, 0.4f, 0.85f, 0.9f, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type == 537) {
        float num735;
        int32_t num736;
        int32_t max_value2;
        num735 = math_helper_clamp(math_helper_lerp(0.0f, 1.0f,
                                                    proj->local_ai[0] / 30.0f),
                                   0.0f, 1.0f);
        tip_x = center_x(proj) + proj->velocity.x * (proj->local_ai[1] - 8.0f);
        tip_y = center_y(proj) + proj->velocity.y * (proj->local_ai[1] - 8.0f);
        num736 = tr_f32_to_i32(2.0f * num735);
        if (num736 > 0) {
            rc = spray_dust_loop(sim, proj, tip_x, tip_y, num736, 0.8f, 1.0f,
                                 1.2f, 24247u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        max_value2 = 5 + tr_f32_to_i32((1.0f - num735) * 5.0f);
        rc = smoke_dust_maybe(sim, proj, tip_x, tip_y, max_value2, 24256u);
        if (rc != TR_TICK_OK)
            return rc;
        /* Projectile.cs 24264-24265. */
        rc = tr_cast_light_line(sim, ent_cx(proj), ent_cy(proj),
                                ent_cx(proj) + proj->velocity.x * proj->local_ai[1],
                                ent_cy(proj) + proj->velocity.y * proj->local_ai[1],
                                (float)proj->width * proj->scale, 0.4f, 0.85f, 0.9f, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 24268-24269. Math.Abs(localAI[1] - num718). */
    {
        float ad = proj->local_ai[1] - num718;
        if (ad < 0.0f)
            ad = 0.0f - ad;
        if (proj->type != 632 || !(ad < 100.0f) || !(proj->scale > 0.15f))
            return TR_TICK_OK;
    }

    return last_prism_tip(sim, proj);
}
