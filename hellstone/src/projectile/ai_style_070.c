/* Exact port of Projectile.VanillaAI aiStyle 70 (ProjAIStyleID.FlaironBubble).
 * Oracle: Projectile.cs 23063-23106 inline body. Census ai_styles.json
 * projectile style=70. Kill visuals at Projectile.cs 52555-52573.
 *
 * Supported types: 405 Flairon Bubble. Unknown types fail closed.
 * Dust.NewDust screen-culls before RNG; PlaySound is skipped under
 * Main.dedServ. Main.rand draws after a culled NewDust still run and
 * land on Main.dust[6000].
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style70_types[] = { 405 };

int tr_projectile_style70_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style70_types) / sizeof(k_style70_types[0]); i++) {
        if (k_style70_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* FNA Vector2.Normalize. Vector2.cs 712-716. Zero becomes NaN. */
    float inv;
    tr_tick_vec2_t o;

    inv = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    o.x = v.x * inv;
    o.y = v.y * inv;
    return o;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    /* Entity.Center. Entity.cs 75-77. Integer half-size. */
    tr_tick_vec2_t c;

    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. attacker unused,
     * ignoreDontTakeDamage false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage)
        return 0;
    if (npc->friendly)
        return 0;
    return !npc->immortal;
}

static int style70_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                               const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;

    /* Collision.CanHit(position, width, height, npc.position, ...).
     * Projectile.cs 23071. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq,
                                proj->position.x, proj->position.y,
                                proj->width, proj->height,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height);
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
    /* System.Math.Round MidpointRounding.ToEven. */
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

static void hsl_to_rgb(float hue, float saturation, float luminosity,
                       uint8_t *r, uint8_t *g, uint8_t *b)
{
    /* Main.hslToRgb. Main.cs 41242-41267. a is unused (byte.MaxValue). */
    int32_t ir;
    int32_t ig;
    int32_t ib;

    if (saturation == 0.0f) {
        ir = cs_math_round((double)luminosity * 255.0);
        ig = ir;
        ib = ir;
    } else {
        double num = (double)hue;
        double num2;
        double t;
        double c;
        double c2;
        double num3;

        if (!((double)luminosity < 0.5))
            num2 = (double)(luminosity + saturation - luminosity * saturation);
        else
            num2 = (double)luminosity * (1.0 + (double)saturation);
        t = 2.0 * (double)luminosity - num2;
        c = num + 1.0 / 3.0;
        c2 = num;
        num3 = hue2rgb(num - 1.0 / 3.0, t, num2);
        c = hue2rgb(c, t, num2);
        c2 = hue2rgb(c2, t, num2);
        ir = cs_math_round(c * 255.0);
        ig = cs_math_round(c2 * 255.0);
        ib = cs_math_round(num3 * 255.0);
    }
    if (ir < 0)
        ir = 0;
    if (ir > 255)
        ir = 255;
    if (ig < 0)
        ig = 0;
    if (ig > 255)
        ig = 255;
    if (ib < 0)
        ib = 0;
    if (ib > 255)
        ib = 255;
    *r = (uint8_t)ir;
    *g = (uint8_t)ig;
    *b = (uint8_t)ib;
}

static uint8_t color_lerp_channel(uint8_t a, uint8_t b, float amount)
{
    /* FNA Color.Lerp then Color(int,...) clamp. Color.cs 1716-1724, 1638-1645. */
    float v;
    int32_t n;

    if (amount < 0.0f)
        amount = 0.0f;
    if (amount > 1.0f)
        amount = 1.0f;
    v = (float)a + ((float)b - (float)a) * amount;
    n = (int32_t)v;
    if (n < 0)
        n = 0;
    if (n > 255)
        n = 255;
    return (uint8_t)n;
}

int tr_projectile_ai_style_070_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t dust_pos;
    int num261;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 70 Kill has no sim");
    if (!tr_projectile_style70_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 70 type=%d Projectile.cs 52555",
                                (int)proj->type);
    }

    /* Projectile.cs 52555-52573. PlaySound skipped under Main.dedServ.
     * `_ = base.Center` is discarded. 20 NewDust(212) at Center-(10,10);
     * off-screen culls before NewDust RNG. hslToRgb NextDouble always
     * runs. num261 < 30 is always true in this 20-iteration loop. */
    center = entity_center(proj->position, proj->width, proj->height);
    dust_pos.x = center.x - 10.0f;
    dust_pos.y = center.y - 10.0f;
    if (dust_on_screen(sim, dust_pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 52560");
    }
    for (num261 = 0; num261 < 20; num261++) {
        tr_ck_value_t *slot;
        tr_ck_value_t *v;
        tr_tick_vec2_t vector34;
        tr_tick_vec2_t d;
        float old_len;
        float hue;
        uint8_t r;
        uint8_t g;
        uint8_t b;
        uint8_t a;

        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        v = ck_obj_field(slot, "position");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 52562");
        d.x = v->u.vec2.x - center.x;
        d.y = v->u.vec2.y - center.y;
        vector34 = vec_normalize(d);
        v->u.vec2.x = center.x + vector34.x * 10.0f * proj->scale;
        v->u.vec2.y = center.y + vector34.y * 10.0f * proj->scale;
        v = ck_obj_field(slot, "velocity");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 52565");
        {
            tr_tick_vec2_t oldv;
            oldv.x = v->u.vec2.x;
            oldv.y = v->u.vec2.y;
            old_len = vec_len(oldv);
        }
        /* Projectile.cs 52564: num261 < 30 is true for 0..19. */
        v->u.vec2.x = vector34.x * old_len;
        v->u.vec2.y = vector34.y * old_len;
        /* 0.4f and 0.2f as doubles. Projectile.cs 52569. */
        hue = (float)(0.4000000059604645
                      + tr_rng_next_double(&sim->main_rand, 52569u)
                            * 0.20000000298023224);
        hsl_to_rgb(hue, 0.9f, 0.5f, &r, &g, &b);
        a = 255;
        r = color_lerp_channel(r, 255, 0.3f);
        g = color_lerp_channel(g, 255, 0.3f);
        b = color_lerp_channel(b, 255, 0.3f);
        a = color_lerp_channel(a, 255, 0.3f);
        v = ck_obj_field(slot, "color");
        if (!v || v->kind != TR_CK_KIND_COLOR)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].color Projectile.cs 52569");
        v->u.color.r = r;
        v->u.color.g = g;
        v->u.color.b = b;
        v->u.color.a = a;
        v = ck_obj_field(slot, "noGravity");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 52571");
        v->b = 1;
        v = ck_obj_field(slot, "scale");
        if (!v || v->kind != TR_CK_KIND_F32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 52572");
        v->u.f32 = 0.7f;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_070(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 70 has no sim");
    if (!tr_projectile_style70_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 70 type=%d Projectile.cs 23064",
                                (int)proj->type);
    }

    /* Projectile.cs 23065-23105. */
    if (proj->ai[0] == 0.0f) {
        float num598 = 650.0f;
        int num599 = -1;
        int num600;
        int32_t n;

        n = sim->npc_count;
        if (n > 200)
            n = 200;
        for (num600 = 0; num600 < n; num600++) {
            tr_tick_npc_t *npc = &sim->npcs[num600];
            tr_tick_vec2_t pc;
            tr_tick_vec2_t nc;
            tr_tick_vec2_t d;
            float num601;

            pc = entity_center(proj->position, proj->width, proj->height);
            nc = entity_center(npc->position, npc->width, npc->height);
            d.x = nc.x - pc.x;
            d.y = nc.y - pc.y;
            num601 = vec_len(d);
            if (!(num601 >= num598) && npc_can_be_chased(npc)
                && style70_can_hit_npc(sim, proj, npc)) {
                num599 = num600;
                num598 = num601;
            }
        }

        proj->ai[0] = (float)(num599 + 1);
        if (proj->ai[0] == 0.0f)
            proj->ai[0] = -15.0f;

        if (proj->ai[0] > 0.0f) {
            int32_t idx;
            tr_tick_npc_t *npc;
            tr_tick_vec2_t pc;
            tr_tick_vec2_t nc;
            tr_tick_vec2_t aim;
            tr_tick_vec2_t nrm;
            float num602;
            int32_t ox;
            int32_t oy;

            idx = tr_f32_to_i32(proj->ai[0]) - 1;
            if (idx < 0 || idx >= n) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented aiStyle 70 target idx=%d Projectile.cs 23083",
                                        (int)idx);
            }
            npc = &sim->npcs[idx];
            num602 = (float)tr_rng_next_range(&sim->main_rand, 35, 75, 23082u)
                / 30.0f;
            ox = tr_rng_next_range(&sim->main_rand, -100, 101, 23083u);
            oy = tr_rng_next_range(&sim->main_rand, -100, 101, 23083u);
            pc = entity_center(proj->position, proj->width, proj->height);
            nc = entity_center(npc->position, npc->width, npc->height);
            aim.x = nc.x - pc.x + (float)ox;
            aim.y = nc.y - pc.y + (float)oy;
            nrm = vec_normalize(aim);
            /* FNA Vector2 / float multiplies by (1/divider). Vector2.cs 1171. */
            {
                float factor = 1.0f / 21.0f;
                proj->velocity.x = (proj->velocity.x * 20.0f + nrm.x * num602)
                    * factor;
                proj->velocity.y = (proj->velocity.y * 20.0f + nrm.y * num602)
                    * factor;
            }
            proj->net_update = 1;
        }
    } else if (proj->ai[0] > 0.0f) {
        int32_t idx;
        int32_t n;
        tr_tick_npc_t *npc;
        tr_tick_vec2_t pc;
        tr_tick_vec2_t nc;
        tr_tick_vec2_t d;
        tr_tick_vec2_t vector50;

        n = sim->npc_count;
        if (n > 200)
            n = 200;
        idx = tr_f32_to_i32(proj->ai[0]) - 1;
        if (idx < 0 || idx >= n) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 70 home idx=%d Projectile.cs 23088",
                                    (int)idx);
        }
        npc = &sim->npcs[idx];
        pc = entity_center(proj->position, proj->width, proj->height);
        nc = entity_center(npc->position, npc->width, npc->height);
        d.x = nc.x - pc.x;
        d.y = nc.y - pc.y;
        vector50 = vec_normalize(d);
        /* FNA Vector2 / float multiplies by (1/divider). Vector2.cs 1171. */
        {
            float factor = 1.0f / 41.0f;
            proj->velocity.x = (proj->velocity.x * 40.0f + vector50.x * 12.0f)
                * factor;
            proj->velocity.y = (proj->velocity.y * 40.0f + vector50.y * 12.0f)
                * factor;
        }
    } else {
        proj->ai[0] += 1.0f;
        proj->alpha -= 25;
        if (proj->alpha < 50)
            proj->alpha = 50;
        proj->velocity.x *= 0.95f;
        proj->velocity.y *= 0.95f;
    }

    if (proj->ai[1] == 0.0f) {
        proj->ai[1] = (float)tr_rng_next_range(&sim->main_rand, 80, 121, 23101u)
            / 100.0f;
        proj->net_update = 1;
    }
    proj->scale = proj->ai[1];
    return TR_TICK_OK;
}
