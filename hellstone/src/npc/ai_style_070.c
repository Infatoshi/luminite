/* Exact port of the inline aiStyle 70 body (Detonating Bubble).
 * Oracle: NPC.cs 25248-25314. Census ai_styles.json style=70 type 371.
 * Unknown types fail closed. HitEffect dust is screen-culled under the
 * dedServ fixtures; NewDust returns 6000 with no extra RNG, then the
 * caller still writes Main.dust[6000]. PlaySound is a no-op. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style70_types[] = {
    371
};

int tr_npc_style70_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style70_types) / sizeof(k_style70_types[0]); i++) {
        if (k_style70_types[i] == type)
            return 1;
    }
    return 0;
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-78. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. Vector2.cs 712-717. Zero becomes NaN. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * val;
    *out_y = y * val;
}

static float vec2_length(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    /* FNA Rectangle.Intersects. */
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    if (i >= sim->player_count)
        return NULL;
    return &sim->players[i];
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

static void hsl_to_rgb(float hue, float sat, float lum,
                       uint8_t *r, uint8_t *g, uint8_t *b)
{
    /* Main.hslToRgb. Main.cs 41242-41267. a stays 255. */
    if (sat == 0.0f) {
        int32_t v = cs_math_round((double)lum * 255.0);
        *r = (uint8_t)v;
        *g = (uint8_t)v;
        *b = (uint8_t)v;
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
        *r = (uint8_t)cs_math_round(c * 255.0);
        *g = (uint8_t)cs_math_round(c2 * 255.0);
        *b = (uint8_t)cs_math_round(num3 * 255.0);
    }
}

static float math_helper_lerp(float a, float b, float amount)
{
    /* MathHelper.Lerp. MathHelper.cs 235-237. */
    return a + (b - a) * amount;
}

static uint8_t color_channel_lerp(uint8_t a, uint8_t b, float amount)
{
    /* Color.Lerp channel. Color.cs 1716-1724. (int) truncates toward zero. */
    return (uint8_t)(int32_t)math_helper_lerp((float)a, (float)b, amount);
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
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

static int dust_slot6000(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_value_t *dusts;
    int sec;

    *out = NULL;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "HitEffect dust has no checkpoint");
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "collections section");
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust missing NPC.cs 68347");
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind NPC.cs 68347");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length NPC.cs 68347");
    if (dusts->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] NPC.cs 68347");
    *out = &dusts->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_on_screen(const tr_tick_sim_t *sim, float pos_x, float pos_y)
{
    /* Dust.NewDust. Dust.cs 161-165. Screen cull before any extra RNG. */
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
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y)
{
    /* Dust.NewDust. Dust.cs 145-165. netMode 2, paused, gen, and the
     * screen rectangle return 6000 with no RNG. */
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return 6000;
    if (!dust_on_screen(sim, pos_x, pos_y))
        return 6000;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs 68347");
}

static int hit_effect_type371(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int num267;
    int rc;
    tr_ck_value_t *slot;
    float cx;
    float cy;
    float scale;

    /* VanillaHitEffect type 371. NPC.cs 68340-68361.
     * PlaySound is a no-op under the TML stub / dedServ. */
    if (npc->life > 0)
        return TR_TICK_OK;

    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    scale = npc->scale;
    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;

    for (num267 = 0; num267 < 60; num267++) {
        int32_t num268 = 25;
        float dust_x;
        float dust_y;
        tr_ck_value_t *f;
        float px;
        float py;
        float vx;
        float vy;
        float nx;
        float ny;
        uint8_t cr;
        uint8_t cg;
        uint8_t cb;
        float hue;

        /* vector24 is unused. NextDouble then Next(24, 41) still run. */
        (void)tr_rng_next_double(&sim->main_rand, 68346u);
        (void)tr_rng_next_range(&sim->main_rand, 24, 41, 68346u);

        dust_x = cx - (float)num268;
        dust_y = cy - (float)num268;
        rc = dust_new_culled(sim, dust_x, dust_y);
        if (rc != TR_TICK_OK && rc != 6000)
            return rc;

        px = 0.0f;
        py = 0.0f;
        vx = 0.0f;
        vy = 0.0f;
        f = ck_obj_field(slot, "position");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            px = f->u.vec2.x;
            py = f->u.vec2.y;
        }
        f = ck_obj_field(slot, "velocity");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            vx = f->u.vec2.x;
            vy = f->u.vec2.y;
        }
        vec2_normalize(px - cx, py - cy, &nx, &ny);
        /* Center + vector25 * 25f * scale. NPC.cs 68350. */
        px = cx + (nx * 25.0f) * scale;
        py = cy + (ny * 25.0f) * scale;
        if (num267 < 30) {
            float len = vec2_length(vx, vy);
            vx = nx * len;
            vy = ny * len;
        } else {
            /* vector25 * Next(45, 91) / 10f. NPC.cs 68354. */
            float mag = (float)tr_rng_next_range(&sim->main_rand, 45, 91, 68354u);
            /* FNA Vector2 / float multiplies by 1 / divider. */
            vx = (nx * mag) * (1.0f / 10.0f);
            vy = (ny * mag) * (1.0f / 10.0f);
        }
        f = ck_obj_field(slot, "position");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            f->u.vec2.x = px;
            f->u.vec2.y = py;
        }
        f = ck_obj_field(slot, "velocity");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            f->u.vec2.x = vx;
            f->u.vec2.y = vy;
        }

        hue = (float)(0.4000000059604645 + tr_rng_next_double(&sim->main_rand, 68356u)
                      * 0.20000000298023224);
        hsl_to_rgb(hue, 0.9f, 0.5f, &cr, &cg, &cb);
        /* Color.Lerp(..., Color.White, 0.3f). Color.cs 1716-1724. */
        cr = color_channel_lerp(cr, 255, 0.3f);
        cg = color_channel_lerp(cg, 255, 0.3f);
        cb = color_channel_lerp(cb, 255, 0.3f);
        f = ck_obj_field(slot, "color");
        if (f && f->kind == TR_CK_KIND_COLOR) {
            f->u.color.r = cr;
            f->u.color.g = cg;
            f->u.color.b = cb;
            f->u.color.a = 255;
        }
        f = ck_obj_field(slot, "noGravity");
        if (f && f->kind == TR_CK_KIND_BOOL)
            f->b = 1u;
        f = ck_obj_field(slot, "scale");
        if (f && f->kind == TR_CK_KIND_F32)
            f->u.f32 = 0.7f;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_070(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    float nx;
    float ny;
    int32_t ti;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_070 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_070 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style70_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=70 NPC.cs 25248",
                                (int)type);

    /* NPC.cs 25250-25256. NewNPC leaves target=255. */
    if (npc->target == 255) {
        float num1060;
        float ox;
        float oy;
        float dx;
        float dy;

        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[3] = (float)tr_rng_next_range(&sim->main_rand, 80, 121, 25252u) / 100.0f;
        num1060 = (float)tr_rng_next_range(&sim->main_rand, 165, 265, 25253u) / 15.0f;
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            pl = player_at(sim, 0);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_070 missing player NPC.cs 25254");
        ox = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 25254u);
        oy = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 25254u);
        dx = player_center_x(pl) - npc_center_x(npc) + ox;
        dy = player_center_y(pl) - npc_center_y(npc) + oy;
        vec2_normalize(dx, dy, &nx, &ny);
        npc->velocity.x = nx * num1060;
        npc->velocity.y = ny * num1060;
        npc->net_update = 1;
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_070 missing player NPC.cs 25258");

    /* NPC.cs 25258-25259. Vector2 / float is *(1/divider). Vector2.cs 1171-1176. */
    {
        float factor = 1.0f / 41.0f;
        vec2_normalize(player_center_x(pl) - npc_center_x(npc),
                       player_center_y(pl) - npc_center_y(npc), &nx, &ny);
        npc->velocity.x = (npc->velocity.x * 40.0f + nx * 20.0f) * factor;
        npc->velocity.y = (npc->velocity.y * 40.0f + ny * 20.0f) * factor;
    }
    /* NPC.cs 25260-25265. Final alpha is always 50. */
    npc->scale = npc->ai[3];
    npc->alpha -= 30;
    if (npc->alpha < 50)
        npc->alpha = 50;
    npc->alpha = 50;
    npc->velocity.x = (npc->velocity.x * 50.0f
                       + sim->world.wind_speed_current * 2.0f
                       + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 25266u) * 0.1f)
                      / 51.0f;
    npc->velocity.y = (npc->velocity.y * 50.0f
                       + -0.25f
                       + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 25267u) * 0.2f)
                      / 51.0f;
    if (npc->velocity.y > 0.0f)
        npc->velocity.y -= 0.04f;

    /* NPC.cs 25271-25287. Proximity box around the bubble. */
    if (npc->ai[0] == 0.0f) {
        int32_t num1061 = 40;
        int32_t rx;
        int32_t ry;
        int32_t rw;
        int32_t rh;
        int32_t i;
        int32_t n;

        rx = tr_f32_to_i32(npc->position.x);
        ry = tr_f32_to_i32(npc->position.y);
        rw = npc->width;
        rh = npc->height;
        rx -= num1061 + npc->width / 2;
        ry -= num1061 + npc->height / 2;
        rw += num1061 * 2;
        rh += num1061 * 2;
        n = sim->player_count;
        if (n > TR_TICK_SIM_PLAYER_CAP)
            n = TR_TICK_SIM_PLAYER_CAP;
        for (i = 0; i < n && i < 255; i++) {
            tr_tick_player_t *p = &sim->players[i];
            int32_t px;
            int32_t py;

            if (!p->active || p->dead)
                continue;
            px = tr_f32_to_i32(p->position.x);
            py = tr_f32_to_i32(p->position.y);
            if (rect_intersects(rx, ry, rw, rh, px, py, p->width, p->height)) {
                npc->ai[0] = 1.0f;
                npc->ai[1] = 4.0f;
                npc->net_update = 1;
                break;
            }
        }
    }

    /* NPC.cs 25289-25295. Idle timer. */
    if (npc->ai[0] == 0.0f) {
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 150.0f) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 4.0f;
        }
    }

    /* NPC.cs 25297-25304. Countdown then life=0 / HitEffect / deactivate. */
    if (npc->ai[0] == 1.0f) {
        npc->ai[1] -= 1.0f;
        if (npc->ai[1] <= 0.0f) {
            npc->life = 0;
            rc = hit_effect_type371(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
            npc->active = 0;
            return TR_TICK_OK;
        }
    }

    /* NPC.cs 25307-25313. Expand hitbox and EncourageDespawn(3). */
    if (npc->just_hit || npc->ai[0] == 1.0f) {
        float cx;
        float cy;

        npc->dont_take_damage = 1;
        cx = npc_center_x(npc);
        cy = npc_center_y(npc);
        npc->position.x = cx;
        npc->position.y = cy;
        npc->width = 100;
        npc->height = 100;
        npc->position.x = cx - (float)(npc->width / 2);
        npc->position.y = cy - (float)(npc->height / 2);
        encourage_despawn(npc, 3);
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style70(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 371. NPC.cs 54823-54826. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style70_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-70 type NPC.cs 54823");
    }
    npc->frame.y = num;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
