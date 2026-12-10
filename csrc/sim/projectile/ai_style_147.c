/* Exact port of Projectile.VanillaAI aiStyle 147 (Celeb2Rocket).
 * Oracle: Projectile.cs 28674-28676 dispatch, AI_147_Celeb2Rocket 37243-37416,
 * AI_147_Explosion 37447-37702, CreateGroundExplosion 37705-37759, Kill
 * 53344-53354. Census ai_styles.json projectile style=147 types 715-718.
 *
 * Celebration Mk2 rockets: ai[0] picks one of seven rocket kinds. Lighting
 * and sound are presentation. Dust.NewDust screen-culls inside
 * tr_npc_dust_new; later writes land on the Main.dust[6000] dummy.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world/tile_dust.h"
#include "terraria/worldgen_pass_015_support.h"

#include <math.h>
#include <stdlib.h>

static const int32_t k_style147_types[] = { 715, 716, 717, 718 };

int tr_projectile_style147_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style147_types) / sizeof(k_style147_types[0]); i++) {
        if (k_style147_types[i] == type)
            return 1;
    }
    return 0;
}

typedef struct {
    uint8_t r, g, b, a;
} c147_t;

static c147_t celeb2_color(const tr_tick_projectile_t *proj)
{
    /* Projectile.GetCeleb2Color. Projectile.cs 36909-36929. */
    static const c147_t k[7] = {
        { 255, 0, 0, 255 },     /* Red */
        { 255, 140, 0, 255 },   /* DarkOrange */
        { 255, 215, 0, 255 },   /* Gold */
        { 50, 205, 50, 255 },   /* LimeGreen */
        { 65, 105, 225, 255 },  /* RoyalBlue */
        { 80, 20, 180, 255 },
        { 255, 105, 180, 255 }, /* HotPink */
    };
    int32_t kind = (int32_t)proj->ai[0];
    c147_t z = { 0, 0, 0, 0 };

    return kind >= 0 && kind < 7 ? k[kind] : z;
}

static uint8_t lerp_u8(uint8_t a, uint8_t b, float t)
{
    /* Color.Lerp: (int)MathHelper.Lerp per channel. FNA Color.cs 1716. */
    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;
    return (uint8_t)(int32_t)((float)a + ((float)b - (float)a) * t);
}

static c147_t lerp_white(c147_t c, float t)
{
    c147_t r;

    r.r = lerp_u8(c.r, 255, t);
    r.g = lerp_u8(c.g, 255, t);
    r.b = lerp_u8(c.b, 255, t);
    r.a = lerp_u8(c.a, 255, t);
    return r;
}

static float nf(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void rot(float x, float y, double r, float *ox, float *oy)
{
    /* Utils.RotatedBy around the origin. Utils.cs 966-974. */
    float c = (float)cos(r), s = (float)sin(r);

    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static float pcx(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static float pcy(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static int dust(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type,
                int32_t alpha, c147_t c, float scale, int32_t *ds)
{
    *ds = 6000;
    return tr_npc_dust_new(sim, x, y, w, h, type, 0.0f, 0.0f, alpha, c.r, c.g, c.b, c.a, scale,
                           ds);
}

static int dust_perfect(tr_tick_sim_t *sim, float x, float y, int32_t type, int32_t alpha,
                        c147_t c, float scale, int32_t *ds)
{
    /* Dust.NewDustPerfect. Dust.cs 98-105. Velocity is set by the caller. */
    int rc = dust(sim, x, y, 0, 0, type, alpha, c, scale, ds);

    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, *ds, "position", x, y);
    return rc;
}

static int smoke31(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* 4x Dust.NewDust(position, w, h, 31, 0, 0, 100, default, 1.5f). */
    c147_t z = { 0, 0, 0, 0 };
    int32_t k, ds;
    int rc;

    for (k = 0; k < 4; k++) {
        rc = dust(sim, proj->position.x, proj->position.y, proj->width, proj->height, 31, 100, z,
                  1.5f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int pair_dust(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t type,
                     float m1, float m2)
{
    /* NewDust(type, 200, 2.5 or 1.2) noGravity, vel *= m1; NewDust(type, 200,
     * 1.5 or 0.5) vel *= m2, noGravity. */
    c147_t z = { 0, 0, 0, 0 };
    int32_t ds;
    int rc = dust(sim, proj->position.x, proj->position.y, proj->width, proj->height, type, 200,
                  z, type == 130 ? 1.2f : 2.5f, &ds);

    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, m1, m1);
    if (rc == TR_TICK_OK)
        rc = dust(sim, proj->position.x, proj->position.y, proj->width, proj->height, type, 200,
                  z, type == 130 ? 0.5f : 1.5f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, m2, m2);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    return rc;
}

static int smoke_gore(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t n)
{
    /* Gore.NewGore(position + (w * Next(100) / 100, h * Next(100) / 100) - 10,
     * default, Next(61, 64)); velocity * 0.3 + Next(-10, 11) * 0.05. */
    int32_t k;

    for (k = 0; k < n; k++) {
        int32_t nx = tr_rng_next_max(&sim->main_rand, 100, 37464u);
        int32_t ny = tr_rng_next_max(&sim->main_rand, 100, 37464u);
        int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 37464u);
        int32_t gs = 600;
        float vx = 0.0f, vy = 0.0f;
        int rc = tr_npc_gore_new_slot(sim,
                                      proj->position.x + (float)(proj->width * nx) / 100.0f
                                          - 10.0f,
                                      proj->position.y + (float)(proj->height * ny) / 100.0f
                                          - 10.0f,
                                      0.0f, 0.0f, gt, 1.0f, &gs);

        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        vx *= 0.3f;
        vy *= 0.3f;
        vx += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 37468u) * 0.05f;
        vy += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 37469u) * 0.05f;
        rc = tr_npc_gore_set_vec2(sim, gs, "velocity", vx, vy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int burst(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t type,
                 int32_t alpha, float step, int colored, float lerp_max, float fade)
{
    /* Cases 1 and 4: NewDustPerfect(Center, type, null, alpha[, Lerp]),
     * scale 1.1, velocity *= NextFloat() * 2 + 2, * 0.3 when falling, * 2. */
    c147_t c = celeb2_color(proj), z = { 0, 0, 0, 0 };
    float cx = pcx(proj), cy = pcy(proj), t;
    int rc;

    (void)nf(sim, 37478u);
    for (t = 0.0f; t < 1.0f; t += step) {
        int32_t ds;
        float vx = 0.0f, vy = 0.0f, m;
        c147_t dc = colored ? lerp_white(c, nf(sim, 37480u) * lerp_max) : z;

        rc = dust_perfect(sim, cx, cy, type, alpha, dc, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fade);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        m = nf(sim, 37483u) * 2.0f + 2.0f;
        vx *= m;
        vy *= m;
        if (vy > 0.0f) {
            vx *= 0.3f;
            vy *= 0.3f;
        }
        vx *= 2.0f;
        vy *= 2.0f;
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int solid_full(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *type)
{
    /* GetTileSafely(x, y).active() && tileSolid && !tileSolidTop. */
    const tr_world_t *w = &sim->ck->world;
    size_t id;
    int32_t t;

    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = (int32_t)w->tile_type[id];
    if (type)
        *type = t;
    return sim->world.tile_solid[t] && !sim->world.tile_solid_top[t];
}

int tr_projectile_create_ground_explosion(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                                          float max_spread, int32_t fluff, int32_t dist_fluff,
                                          int32_t layer_start, int32_t layer_end,
                                          int32_t layer_jump)
{
    /* Projectile.CreateGroundExplosion. Projectile.cs 37705-37759. */
    const tr_world_t *w = &sim->ck->world;
    int32_t p1x = (int32_t)proj->position.x >> 4, p1y = (int32_t)proj->position.y >> 4;
    int32_t p2x = (int32_t)(proj->position.x + (float)proj->width) >> 4;
    int32_t p2y = (int32_t)(proj->position.y + (float)proj->height) >> 4;
    int32_t num, num2, i, j, k;
    float cx = pcx(proj), cy = pcy(proj);
    int rc;

    p1x -= fluff;
    p1y -= fluff;
    p2x += fluff;
    p2y += fluff;
    num = p1x / 2 + p2x / 2;
    num2 = proj->width / 2 + dist_fluff;
    for (i = layer_start; i < layer_end; i += layer_jump) {
        int32_t num3 = i;

        for (j = p1x; j <= p2x; j++) {
            for (k = p1y; k <= p2y; k++) {
                float dx, dy;
                int32_t t = 0, num4, l;
                size_t id;

                if (j < 10 || j >= sim->world.max_tiles_x - 10 || k < 10
                    || k >= sim->world.max_tiles_y - 10)
                    return TR_TICK_OK;
                dx = cx - (float)(j * 16);
                dy = cy - (float)(k * 16);
                if ((float)sqrt((double)(dx * dx + dy * dy)) > (float)num2)
                    continue;
                if (!solid_full(sim, j, k, &t) || tr_worldgen_tbl_frame_important(t))
                    continue;
                if (solid_full(sim, j, k - 1, NULL))
                    continue;
                id = tr_tile_id(w, j, k);
                num4 = tr_worldgen_kill_tile_dust_amount(t, w->state[id].frame_x, 1);
                for (l = 0; l < num4; l++) {
                    int32_t ds = 6000;
                    float vx = 0.0f, vy = 0.0f;

                    rc = tr_world_make_tile_dust_slot(sim, j, k, t, w->state[id].frame_x,
                                                      w->state[id].frame_y,
                                                      (int32_t)w->liquid[id].amount, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    vy -= 3.0f + (float)num3 * 1.5f;
                    vy *= nf(sim, 37737u);
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_plus(sim, ds, (float)num3 * 0.03f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                if (num3 >= 2) {
                    for (l = 0; l < num4 - 1; l++) {
                        int32_t ds = 6000;
                        float vx = 0.0f, vy = 0.0f;

                        rc = tr_world_make_tile_dust_slot(sim, j, k, t, w->state[id].frame_x,
                                                          w->state[id].frame_y,
                                                          (int32_t)w->liquid[id].amount, &ds);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                        if (rc != TR_TICK_OK)
                            return rc;
                        vy -= 1.0f + (float)num3;
                        vy *= nf(sim, 37745u);
                        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
                if (num4 > 0 && tr_rng_next_max(&sim->main_rand, 3, 37749u) != 0) {
                    float num5 = (float)abs(num - j) / (max_spread / 2.0f);
                    int32_t gs = 600;
                    int32_t gt = 61 + tr_rng_next_max(&sim->main_rand, 3, 37751u);
                    float gvx = 0.0f, gvy = 0.0f;

                    rc = tr_npc_gore_new_slot(sim, proj->position.x, proj->position.y, 0.0f,
                                              0.0f, gt,
                                              1.0f - (float)num3 * 0.15f + num5 * 0.5f, &gs);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    gvy -= 0.1f + (float)num3 * 0.5f + num5 * (float)num3 * 1.0f;
                    gvy *= nf(sim, 37753u);
                    rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx, gvy);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_gore_set_vec2(sim, gs, "position", (float)(j * 16 + 20),
                                                  (float)(k * 16 + 20));
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    return TR_TICK_OK;
}

static int explosion_star(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* Case 2. Projectile.cs 37503-37570. */
    c147_t c = celeb2_color(proj), z = { 0, 0, 0, 0 };
    float cx = pcx(proj), cy = pcy(proj), num9 = 0.05f, num10 = 0.13f, num11, num12;
    const float seg = 6.28318548f / 5.0f;
    int flag = tr_rng_next_max(&sim->main_rand, 4, 37508u) == 0;
    int32_t k;
    int rc;

    (void)z;
    if (flag) {
        num9 = 0.1f;
        num10 = 0.1f;
    }
    num11 = nf(sim, 37514u) * 2.0f - 1.0f;
    for (num12 = 0.0f; num12 < 5.0f; num12 += 1.0f) {
        float ax, ay, bx, by, mx, my;
        int32_t num13;

        rot(0.0f, -100.0f, (double)(num11 + num12 * seg), &ax, &ay);
        rot(0.0f, -100.0f, (double)(num11 + (num12 + 1.0f) * seg), &bx, &by);
        rot(0.0f, -100.0f, (double)(num11 + (num12 + 0.5f) * seg), &mx, &my);
        ax = cx + ax;
        ay = cy + ay;
        bx = cx + bx;
        by = cy + by;
        mx = cx + mx * 0.4f;
        my = cy + my * 0.4f;
        for (num13 = 0; num13 < 2; num13++) {
            float v1x = num13 == 1 ? mx : ax, v1y = num13 == 1 ? my : ay;
            float v2x = num13 == 1 ? bx : mx, v2y = num13 == 1 ? by : my;
            float num14;

            for (num14 = 0.0f; num14 < 1.0f; num14 += num10) {
                float v7x = v1x + (v2x - v1x) * num14, v7y = v1y + (v2y - v1y) * num14;
                float v8x = v7x + (cx - v7x) * 0.9f, v8y = v7y + (cy - v7y) * 0.9f;
                float dx = v7x - v8x, dy = v7y - v8y, nx = 0.0f, ny = 0.0f, dist;
                int32_t ds;

                /* SafeNormalize(Vector2.Zero). Utils.cs 1024. */
                dist = (float)sqrt((double)(dx * dx + dy * dy));
                if (!(dx == 0.0f && dy == 0.0f)) {
                    float inv = 1.0f / dist;

                    nx = dx * inv;
                    ny = dy * inv;
                }
                rc = dust_perfect(sim, v8x, v8y, 267, 0, c, 0.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.2f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx * dist * num9,
                                              ny * dist * num9);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    rc = smoke31(sim, proj);
    for (k = 0; rc == TR_TICK_OK && k < (flag ? 60 : 40); k++)
        rc = pair_dust(sim, proj, 228, flag ? 8.0f : 4.0f, flag ? 4.2f : 2.2f);
    if (rc == TR_TICK_OK)
        rc = smoke_gore(sim, proj, 1);
    return rc;
}

static int explosion_ring(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* Case 3. Projectile.cs 37572-37600. */
    c147_t c = celeb2_color(proj);
    float cx = pcx(proj), cy = pcy(proj), num28;
    int32_t k;
    int rc = smoke31(sim, proj);

    if (rc != TR_TICK_OK)
        return rc;
    num28 = nf(sim, 37579u) * 6.28318548f;
    for (k = 0; k < 40; k++) {
        int32_t ds;
        float vx = 0.0f, vy = 0.0f, len;
        c147_t dc = lerp_white(c, nf(sim, 37581u) * 0.3f);

        rc = dust_perfect(sim, cx, cy, 278, 100, dc, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        len = (float)sqrt((double)(vx * vx + vy * vy));
        rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.3f * (len / 2.0f));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f * (len / 2.0f));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        vx *= 6.0f;
        vy *= 6.0f;
        if (fabsf(vx) > fabsf(vy))
            vy *= 0.1f;
        else
            vx *= 0.1f;
        rot(vx, vy, (double)num28, &vx, &vy);
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return smoke_gore(sim, proj, 1);
}

static int explosion_fountain(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* Case 6. Projectile.cs 37645-37698. */
    static const float k_step[3] = { 0.015f, 0.025f, 0.07f };
    static const float k_jit[3] = { 0.1f, 0.2f, 0.3f };
    static const float k_spd[3] = { 5.0f, 4.0f, 7.0f };
    c147_t c = celeb2_color(proj);
    float cx = pcx(proj), cy = pcy(proj);
    int32_t pass;
    int rc = smoke31(sim, proj);

    for (pass = 0; rc == TR_TICK_OK && pass < 3; pass++) {
        float t;

        for (t = 0.0f; t < 1.0f; t += k_step[pass]) {
            float ux, uy, m;
            int32_t ds;

            rot(0.0f, 1.0f, (double)(t * 6.28318548f), &ux, &uy);
            m = 1.0f + (nf(sim, 37652u) * 2.0f - 1.0f) * k_jit[pass];
            ux *= m;
            uy *= m;
            rc = dust_perfect(sim, cx + ux, cy + uy, pass == 0 ? 134 : 267, 0, c, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
            if (rc == TR_TICK_OK && pass != 0)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", pass == 0 ? 1.4f : 0.4f);
            if (rc == TR_TICK_OK && pass != 0)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", pass == 1 ? 1.2f : 1.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          ux * k_spd[pass] * 2.0f,
                                          (uy * k_spd[pass] + -3.0f) * 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (rc == TR_TICK_OK)
        rc = smoke_gore(sim, proj, 1);
    return rc;
}

int tr_projectile_ai_style_147_explosion(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    c147_t z = { 0, 0, 0, 0 };
    int32_t kind, k, ds;
    int rc = TR_TICK_OK;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_147_Explosion has no sim");
    kind = (int32_t)proj->ai[0];
    switch (kind) {
    case 0:
        /* Projectile.cs 37450-37471. */
        rc = smoke31(sim, proj);
        for (k = 0; rc == TR_TICK_OK && k < 20; k++)
            rc = pair_dust(sim, proj, 130, 3.0f, 1.2f);
        if (rc == TR_TICK_OK)
            rc = smoke_gore(sim, proj, 1);
        return rc;
    case 1:
        /* Projectile.cs 37473-37501. */
        rc = burst(sim, proj, 278, 200, 0.0125f, 1, 0.6f, 1.3f);
        if (rc == TR_TICK_OK)
            rc = smoke_gore(sim, proj, 3);
        if (rc == TR_TICK_OK)
            rc = tr_projectile_create_ground_explosion(sim, proj, 40.0f, 20, 100, 2, 10, 2);
        return rc;
    case 2:
        return explosion_star(sim, proj);
    case 3:
        return explosion_ring(sim, proj);
    case 4:
        /* Projectile.cs 37602-37623. */
        rc = burst(sim, proj, 132, 200, 0.025f, 0, 0.0f, 1.5f);
        if (rc == TR_TICK_OK)
            rc = smoke_gore(sim, proj, 3);
        return rc;
    case 5: {
        /* Projectile.cs 37625-37643. */
        c147_t c = celeb2_color(proj);

        for (k = 0; k < 20; k++) {
            c147_t dc = lerp_white(c, nf(sim, 37629u) * 0.4f);

            rc = dust(sim, proj->position.x, proj->position.y, proj->width, proj->height, 278,
                      200, dc, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = dust(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                          27, 200, c, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.2f, 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    case 6:
        return explosion_fountain(sim, proj);
    default:
        (void)z;
        return TR_TICK_OK;
    }
}

static int homing(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float num7)
{
    /* Case 3 homing. Projectile.cs 37316-37381. */
    float num9 = proj->position.x, num10 = proj->position.y, num11 = 800.0f;
    float cx = pcx(proj), cy = pcy(proj);
    int flag = 0;
    int32_t num12 = 0, i, n = sim->npc_count < 200 ? sim->npc_count : 200;
    tr_collision_query_t cq;

    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    if (proj->ai[1] == 0.0f) {
        for (i = 0; i < n; i++) {
            const tr_tick_npc_t *o = &sim->npcs[i];
            float ox, oy, d;

            /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
            if (!(o->active && o->chaseable && o->life_max > 5 && !o->dont_take_damage
                  && !o->friendly && !o->immortal))
                continue;
            if (!(proj->ai[1] == 0.0f || proj->ai[1] == (float)(i + 1)))
                continue;
            ox = o->position.x + (float)(o->width / 2);
            oy = o->position.y + (float)(o->height / 2);
            d = fabsf(cx - ox) + fabsf(cy - oy);
            if (d < num11 && tr_collision_can_hit(&cq, cx, cy, 1, 1, o->position.x,
                                                  o->position.y, o->width, o->height)) {
                num11 = d;
                num9 = ox;
                num10 = oy;
                flag = 1;
                num12 = i;
            }
        }
        if (flag)
            proj->ai[1] = (float)(num12 + 1);
        flag = 0;
    }
    if (proj->ai[1] != 0.0f) {
        int32_t num16 = (int32_t)(proj->ai[1] - 1.0f);
        const tr_tick_npc_t *o = &sim->npcs[num16];

        /* CanBeChasedBy(this, ignoreDontTakeDamage: true). */
        if (o->active && o->chaseable && o->life_max > 5 && !o->friendly && !o->immortal) {
            float ox = o->position.x + (float)(o->width / 2);
            float oy = o->position.y + (float)(o->height / 2);

            if (fabsf(cx - ox) + fabsf(cy - oy) < 1000.0f) {
                flag = 1;
                num9 = ox;
                num10 = oy;
            }
        }
    }
    if (!proj->friendly)
        flag = 0;
    if (flag) {
        float vcx = proj->position.x + (float)proj->width * 0.5f;
        float vcy = proj->position.y + (float)proj->height * 0.5f;
        float dx = num9 - vcx, dy = num10 - vcy;
        float num22 = (float)sqrt((double)(dx * dx + dy * dy));

        num22 = num7 / num22;
        dx *= num22;
        dy *= num22;
        proj->velocity.x = (proj->velocity.x * 7.0f + dx) / 8.0f;
        proj->velocity.y = (proj->velocity.y * 7.0f + dy) / 8.0f;
    }
    return TR_TICK_OK;
}

static int sparkle_ring(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Case 1 trail. Projectile.cs 37282-37296. */
    c147_t c = celeb2_color(proj);
    float cx = pcx(proj), cy = pcy(proj), num5;

    for (num5 = 0.0f; num5 < 1.0f; num5 += 0.12f) {
        float sx = 1.0f * -8.0f, sy = 0.0f * -8.0f, ux, uy;
        int32_t ds;
        c147_t dc;
        int rc;

        rot(0.0f, 1.0f, (double)(num5 * 6.28318548f), &ux, &uy);
        sx += -ux * 2.0f;
        sy += -uy * 4.0f;
        rot(sx, sy, (double)(proj->rotation - 1.57079637f), &sx, &sy);
        dc = lerp_white(c, nf(sim, 37287u) * 0.3f);
        rc = dust(sim, cx, cy, 0, 0, 267, 0, dc, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.9f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + sx, cy + sy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                      (-proj->velocity.x * 0.35f + sx * 0.35f) * proj->scale,
                                      (-proj->velocity.y * 0.35f + sy * 0.35f) * proj->scale);
        if (rc == TR_TICK_OK && proj->local_ai[0] == 10.0f) {
            float vr = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
            float rx, ry;

            rot(sx, sy, (double)vr, &rx, &ry);
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", rx * 0.3f, ry * 0.3f);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_147(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t kind;
    float t;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 147 has no sim");
    if (!tr_projectile_style147_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 147 type=%d Projectile.cs 37243",
                                (int)proj->type);
    }

    /* Projectile.cs 37245-37252. */
    proj->local_ai[0] += 1.0f;
    proj->alpha = 0;
    proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
        + 1.57079637f;
    kind = (int32_t)proj->ai[0];
    {
        /* Lighting.AddLight(Center, GetCeleb2Color().ToVector3() * 0.5).
         * Projectile.cs 37252. */
        c147_t lc = celeb2_color(proj);
        int lrc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, (float)lc.r / 255.0f * 0.5f, (float)lc.g / 255.0f * 0.5f,
                                      (float)lc.b / 255.0f * 0.5f);
        if (lrc != TR_TICK_OK)
            return lrc;
    }
    t = proj->local_ai[0];
    switch (kind) {
    case 0:
        /* Projectile.cs 37254-37263. */
        if (t >= 20.0f) {
            proj->velocity.y += 0.12f;
            proj->max_penetrate = -1;
            proj->penetrate = -1;
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        if (t > 20.0f && fmodf(t, 20.0f) == 0.0f)
            return tr_projectile_ai_style_147_explosion(sim, proj);
        return TR_TICK_OK;
    case 1:
        /* Projectile.cs 37264-37298. */
        if (t == 10.0f)
            proj->velocity.y -= 10.0f;
        if (t >= 10.0f)
            proj->velocity.y += 0.25f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        if (!(t >= 10.0f))
            return TR_TICK_OK;
        proj->scale += 0.015f;
        if (proj->scale > 2.5f)
            proj->scale = 2.5f;
        if (fmodf(t, 10.0f) != 0.0f)
            return TR_TICK_OK;
        return sparkle_ring(sim, proj);
    case 2:
        if (t >= 60.0f)
            proj->velocity.y += 0.15f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    case 3: {
        /* Projectile.cs 37305-37383. */
        float num7 = proj->local_ai[1];

        if (num7 == 0.0f) {
            float len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                              + proj->velocity.y * proj->velocity.y));

            proj->local_ai[1] = len;
            num7 = len;
        }
        if (t >= 25.0f && proj->ai[1] == 0.0f) {
            if (t >= 20.0f)
                proj->velocity.y += 0.15f;
            if (proj->velocity.y > 16.0f)
                proj->velocity.y = 16.0f;
        }
        if (!(t >= 20.0f))
            return TR_TICK_OK;
        return homing(sim, proj, num7);
    }
    case 4: {
        /* Projectile.cs 37384-37399. */
        float len, nx = 0.0f, ny = 0.0f, rx, ry, px, py;

        if (t == 1.0f && proj->ai[1] == 1.0f) {
            proj->local_ai[0] += 45.0f;
            t = proj->local_ai[0];
        }
        len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                   + proj->velocity.y * proj->velocity.y));
        /* SafeNormalize(Vector2.Zero). Utils.cs 1024. */
        if (!(proj->velocity.x == 0.0f && proj->velocity.y == 0.0f)
            && !isnan(proj->velocity.x) && !isnan(proj->velocity.y)) {
            float inv = 1.0f / len;

            nx = proj->velocity.x * inv;
            ny = proj->velocity.y * inv;
        }
        rot(nx, ny, (double)(t * (3.14159274f / 45.0f)), &rx, &ry);
        rot(nx, ny, 1.5707963705062866, &px, &py);
        proj->position.x += px * rx * 3.0f;
        proj->position.y += py * rx * 3.0f;
        proj->scale = 2.0f;
        if (t >= 10.0f)
            proj->velocity.y += 0.04f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    case 5:
        if (t >= 40.0f)
            proj->velocity.y += 0.08f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    case 6:
        if (t >= 30.0f)
            proj->velocity.y += 0.1f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    default:
        return TR_TICK_OK;
    }
}
