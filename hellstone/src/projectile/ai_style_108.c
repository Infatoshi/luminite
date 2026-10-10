/* Exact port of Projectile.VanillaAI aiStyle 108.
 * Oracle: Projectile.cs 25934-26247. Census: VortexVortexLightning 578,
 * VortexVortexPortal 579, BloodNautilusTears 813.
 *
 * Lighting and SoundEngine are skipped under Main.dedServ. Real dust
 * (critters lane). NPC.NewNPC 619 and the 813 NewDustPerfect stay
 * fail-closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/world/dust_update.h"

#include <math.h>
#include <string.h>

static const int32_t k_style108_types[] = { 578, 579, 813 };

int tr_projectile_style108_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style108_types) / sizeof(k_style108_types[0]); i++) {
        if (k_style108_types[i] == type)
            return 1;
    }
    return 0;
}

/* (float)Math.PI / 2 as the double RotatedBy takes. Projectile.cs 25974. */
#define K_HALF_PI 1.5707963705062866
#define K_TWO_PI 6.2831854820251465

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static tr_tick_vec2_t rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c = (float)cos(radians), s = (float)sin(radians);
    tr_tick_vec2_t r;
    r.x = 0.0f + (p.x * c - p.y * s);
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
}

static tr_tick_vec2_t unit_y_rbr(tr_tick_sim_t *sim, uint32_t site)
{
    /* Vector2.UnitY.RotatedByRandom(2pi). Utils.cs 988. */
    tr_tick_vec2_t u;
    double a = tr_rng_next_double(&sim->main_rand, site) * K_TWO_PI;
    double b = tr_rng_next_double(&sim->main_rand, site) * K_TWO_PI;
    u.x = 0.0f;
    u.y = 1.0f;
    return rotated_by(u, a - b);
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    tr_tick_vec2_t v;
    v.x = (float)cos((double)f);
    v.y = (float)sin((double)f);
    return v;
}

static uint8_t player_find_closest(const tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                   int32_t width, int32_t height)
{
    /* Player.FindClosest. Player.cs 3342-3363. */
    uint8_t result = 0;
    int32_t i;
    float num = -1.0f, num2;
    const tr_tick_player_t *pl;

    for (i = 0; i < 255; i++) {
        pl = &sim->players[i];
        if (pl->active) {
            result = (uint8_t)i;
            break;
        }
    }
    for (i = 0; i < 255; i++) {
        pl = &sim->players[i];
        if (!pl->active || pl->dead)
            continue;
        num2 = fabsf(pl->position.x + (float)(pl->width / 2) - (pos.x + (float)(width / 2)))
            + fabsf(pl->position.y + (float)(pl->height / 2) - (pos.y + (float)(height / 2)));
        if (num == -1.0f || num2 < num) {
            num = num2;
            result = (uint8_t)i;
        }
    }
    return result;
}

/* One orbit dust. inner: position Center - v * Next(10, 21), velocity
 * v.RotatedBy(pi/2) * vmul; else position Center - v * 30, velocity
 * v.RotatedBy(-pi/2) * vmul. scale 0.5 + NextFloat, fadeIn 0.5, optional
 * customData = Center. Projectile.cs 25969-26232. */
static int orbit_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t type, int inner,
                      float vmul, float rscale, int custom, uint32_t site)
{
    tr_tick_vec2_t c = entity_center(proj->position, proj->width, proj->height);
    tr_tick_vec2_t v = unit_y_rbr(sim, site), r;
    int32_t ds = 6000;
    float d;
    int rc;

    v.x *= rscale;
    v.y *= rscale;
    rc = tr_npc_dust_new(sim, c.x - v.x * 30.0f, c.y - v.y * 30.0f, 0, 0, type, 0.0f, 0.0f, 0, 0,
                         0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc != TR_TICK_OK)
        return rc;
    d = inner ? (float)tr_rng_next_range(&sim->main_rand, 10, 21, site + 2u) : 30.0f;
    rc = tr_npc_dust_set_vec2(sim, ds, "position", c.x - v.x * d, c.y - v.y * d);
    r = rotated_by(v, inner ? K_HALF_PI : -K_HALF_PI);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", r.x * vmul, r.y * vmul);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                 0.5f + (float)tr_rng_next_double(&sim->main_rand, site + 4u));
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
    if (rc == TR_TICK_OK && custom)
        tr_world_dust_custom_set_vec2(sim, ds, c.x, c.y);
    return rc;
}

/* A lightning streak dust for 578. Projectile.cs 25990-26011, 26075-26085. */
static int streak_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t type,
                       tr_tick_vec2_t off, tr_tick_vec2_t vel, float base_scale, int fade,
                       uint32_t site)
{
    tr_tick_vec2_t c = entity_center(proj->position, proj->width, proj->height);
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, c.x, c.y, 0, 0, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", c.x + off.x, c.y + off.y);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vel.x, vel.y);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                 base_scale + (float)tr_rng_next_double(&sim->main_rand, site));
    if (rc == TR_TICK_OK && fade)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
    return rc;
}

static tr_tick_vec2_t side_offset(tr_tick_sim_t *sim, tr_tick_vec2_t dir, uint32_t site)
{
    /* dir.RotatedBy(pi/2) * (Next(2) == 0).ToDirectionInt() * Next(10, 21). */
    tr_tick_vec2_t r = rotated_by(dir, K_HALF_PI);
    float s = tr_rng_next_max(&sim->main_rand, 2, site) == 0 ? 1.0f : -1.0f;
    float n = (float)tr_rng_next_range(&sim->main_rand, 10, 21, site);
    r.x = r.x * s * n;
    r.y = r.y * s * n;
    return r;
}

static int style578_early_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t v112, v113, v114, v115, h;
    float n;
    int rc;

    /* Projectile.cs 25990-26011. */
    if (tr_rng_next_max(&sim->main_rand, 2, 25990u) != 0)
        return TR_TICK_OK;
    v112 = to_rotation_vector2(proj->ai[1]);
    v113 = side_offset(sim, v112, 25992u);
    n = (float)tr_rng_next_range(&sim->main_rand, -80, 81, 25993u);
    v114.x = v112.x * n;
    v114.y = v112.y * n;
    /* FNA Vector2 / float multiplies by 1 / divider. */
    v115.x = (v114.x - v113.x) * (1.0f / 10.0f);
    v115.y = (v114.y - v113.y) * (1.0f / 10.0f);
    rc = streak_dust(sim, proj, 229, v113, v115, 0.5f, 1, 26001u);
    if (rc != TR_TICK_OK)
        return rc;
    n = (float)tr_rng_next_range(&sim->main_rand, 40, 121, 26003u);
    v114.x = v112.x * n;
    v114.y = v112.y * n;
    h.x = v113.x * (1.0f / 2.0f);
    h.y = v113.y * (1.0f / 2.0f);
    v115.x = (v114.x - h.x) * (1.0f / 10.0f);
    v115.y = (v114.y - h.y) * (1.0f / 10.0f);
    return streak_dust(sim, proj, 229, h, v115, 1.0f, 0, 26010u);
}

static int burst_25(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 25937-25947 (critters lane). */
    static const int32_t pick[3] = { 229, 229, 161 };
    int k, rc;
    for (k = 0; k < 25; k++) {
        int32_t ds = 6000, t = pick[tr_rng_next_max(&sim->main_rand, 3, 25939u)];
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             t, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                     1.75f + (float)tr_rng_next_double(&sim->main_rand, 25942u)
                                                 * 1.25f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.25f);
        if (rc == TR_TICK_OK) {
            float m = 3.5f + (float)tr_rng_next_double(&sim->main_rand, 25945u) * 0.5f;
            rc = tr_npc_dust_scale_velocity(sim, ds, m, m);
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int phase_spawn(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 26044-26108: ai[0] in (50, 90]. */
    tr_tick_vec2_t c = entity_center(proj->position, proj->width, proj->height);
    int rc, k;

    proj->scale = (proj->ai[0] - 50.0f) / 40.0f;
    proj->alpha = 255 - (int32_t)(255.0f * proj->scale);
    proj->rotation -= 3.1415927f / 20.0f;
    if (proj->type == 579 || proj->type == 813) {
        int32_t inner_t = proj->type == 579 ? 229 : 5;
        if (tr_rng_next_max(&sim->main_rand, 2, 26054u) == 0) {
            rc = orbit_dust(sim, proj, inner_t, 1, 6.0f, 1.0f, 1, 26055u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 2, 26065u) == 0) {
            rc = orbit_dust(sim, proj, 240, 0, 3.0f, 1.0f, 1, 26066u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 578) {
        tr_tick_vec2_t v120 = to_rotation_vector2(proj->ai[1]), v121, v122;
        float n;
        int32_t t;
        v121 = side_offset(sim, v120, 26077u);
        n = (float)tr_rng_next_range(&sim->main_rand, -80, 81, 26078u);
        v120.x *= n;
        v120.y *= n;
        v122.x = (v120.x - v121.x) * (1.0f / 10.0f);
        v122.y = (v120.y - v121.y) * (1.0f / 10.0f);
        /* Utils.SelectRandom(229, 229) still draws Next(2). */
        t = tr_rng_next_max(&sim->main_rand, 2, 26081u) == 0 ? 229 : 229;
        rc = streak_dust(sim, proj, t, v121, v122, 0.5f, 1, 26086u);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->ai[0] == 90.0f && sim->world.net_mode != 1) {
            tr_tick_vec2_t v123 = to_rotation_vector2(proj->ai[1]);
            float ai2;
            int32_t slot = -1;
            v123.x *= 8.0f;
            v123.y *= 8.0f;
            ai2 = (float)tr_rng_next_max(&sim->main_rand, 80, 26090u);
            rc = tr_projectile_new(sim, c.x - v123.x, c.y - v123.y, v123.x, v123.y, 580, 50,
                                   1.0f, sim->world.my_player, proj->ai[1], ai2, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
                /* Parent projectile source. Projectile.TML.cs 119-150,
                 * Projectile.cs 9381-9388. */
                tr_tick_projectile_t *child = &sim->projectiles[slot];
                child->crit += proj->crit;
                child->armor_penetration += proj->armor_penetration;
                child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
            }
        }
    } else if (proj->type == 579) {
        if (proj->ai[0] == 90.0f && sim->world.net_mode != 1) {
            /* NPC.cs-side spawn from the portal. Projectile.cs 26093-26101. */
            proj->ai[1] = 1.0f;
            proj->net_update = 1;
            for (k = 0; k < 2; k++) {
                int32_t slot = -1;
                tr_tick_vec2_t v;
                float n;
                rc = tr_npc_new(sim, (int32_t)c.x, (int32_t)c.y, 427, proj->who_am_i, 0.0f, 0.0f,
                                0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                v = unit_y_rbr(sim, 26098u);
                n = (float)tr_rng_next_range(&sim->main_rand, 4, 9, 26098u);
                if (slot >= 0 && slot < 200) {
                    sim->npcs[slot].velocity.x = -v.x * n - 0.0f * 2.0f;
                    sim->npcs[slot].velocity.y = -v.y * n - 1.0f * 2.0f;
                    sim->npcs[slot].net_update = 1;
                }
            }
        }
    } else if (proj->type == 813) {
        if (proj->ai[0] == 90.0f && sim->world.net_mode != 1) {
            /* NPC.NewNPC(Center, 619, Start: whoAmI). Projectile.cs 26123-26126. */
            int32_t slot = -1;
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);
            int rcn = tr_npc_new(sim, (int32_t)cx, (int32_t)cy, 619, proj->who_am_i, 0.0f, 0.0f,
                                0.0f, 0.0f, 255, &slot);

            if (rcn != TR_TICK_OK)
                return rcn;
            if (slot >= 0 && slot < 200)
                sim->npcs[slot].net_update = 1;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_108(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag48, rc, k;
    int32_t num869, inner_t;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 108 has no sim");
    if (!tr_projectile_style108_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 108 type=%d Projectile.cs 25934",
                                (int)proj->type);
    inner_t = proj->type == 813 ? 5 : 229;

    /* Projectile.cs 25935-25948. */
    flag48 = proj->type == 579 || proj->type == 578;
    if (flag48 && proj->ai[1] == 1.0f && sim->world.net_mode != 2) {
        proj->ai[1] = 0.0f;
        rc = burst_25(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Projectile.cs 25950-25953. PlaySound skipped under Main.dedServ. */
    if (flag48 && proj->local_ai[1] == 0.0f)
        proj->local_ai[1] = 1.0f;

    /* Projectile.cs 25955-25963. */
    if (proj->type == 578 && proj->local_ai[0] == 0.0f) {
        tr_tick_vec2_t c = entity_center(proj->position, proj->width, proj->height), pc, d;
        proj->local_ai[0] = 1.0f;
        num869 = (int32_t)player_find_closest(sim, c, 0, 0);
        if (num869 < 0 || num869 >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "aiStyle 108 FindClosest Projectile.cs 25957");
        pc = entity_center(sim->players[num869].position, sim->players[num869].width,
                           sim->players[num869].height);
        d.x = pc.x - c.x;
        d.y = pc.y - c.y;
        if (d.x == 0.0f && d.y == 0.0f) {
            d.x = 0.0f;
            d.y = 1.0f;
        }
        proj->ai[1] = (float)atan2((double)d.y, (double)d.x);
        proj->net_update = 1;
    }

    proj->ai[0] += 1.0f;
    if (proj->ai[0] <= 50.0f) {
        /* Projectile.cs 25966-26034. */
        if (proj->type == 579 || proj->type == 813) {
            if (tr_rng_next_max(&sim->main_rand, 4, 25969u) == 0) {
                rc = orbit_dust(sim, proj, inner_t, 1, 4.0f, 1.0f, 0, 25970u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tr_rng_next_max(&sim->main_rand, 4, 25979u) == 0) {
                rc = orbit_dust(sim, proj, 240, 0, 2.0f, 1.0f, 0, 25980u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->type == 578) {
            rc = style578_early_dust(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->ai[0] <= 90.0f) {
        rc = phase_spawn(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->ai[0] <= 120.0f) {
        /* Projectile.cs 26129-26176. */
        proj->scale = 1.0f;
        proj->alpha = 0;
        proj->rotation -= 3.1415927f / 60.0f;
        if (tr_rng_next_max(&sim->main_rand, 2, 26133u) == 0)
            rc = orbit_dust(sim, proj, inner_t, 1, 6.0f, 1.0f, 1, 26134u);
        else
            rc = orbit_dust(sim, proj, 240, 0, 3.0f, 1.0f, 1, 26144u);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        /* Projectile.cs 26177-26239. Kill() does not return. */
        proj->scale = 1.0f - (proj->ai[0] - 120.0f) / 60.0f;
        proj->alpha = 255 - (int32_t)(255.0f * proj->scale);
        proj->rotation -= 3.1415927f / 30.0f;
        if (proj->alpha >= 255) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 2; k++) {
            int32_t pick = tr_rng_next_max(&sim->main_rand, 3, 26184u);
            if (pick == 0)
                rc = orbit_dust(sim, proj, inner_t, 1, 6.0f, proj->scale, 1, 26186u);
            else if (pick == 1)
                rc = orbit_dust(sim, proj, 240, 0, 3.0f, proj->scale, 1, 26197u);
            else
                rc = TR_TICK_OK;
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 26241-26246. NextFloat still runs at alpha==255. */
    if (proj->type == 813) {
        float opacity = 1.0f - (float)proj->alpha / 255.0f;
        if ((float)tr_rng_next_double(&sim->main_rand, 26241u) < opacity) {
            /* NewDustPerfect(Center + NextVector2Circular(3, 20), 90).
             * Projectile.cs 26242-26245. */
            float a = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 26242u);
            float m = (float)tr_rng_next_double(&sim->main_rand, 26242u);
            float px = proj->position.x + (float)(proj->width / 2)
                + (float)cos((double)a) * 3.0f * m;
            float py = proj->position.y + (float)(proj->height / 2)
                + (float)sin((double)a) * 20.0f * m;
            int32_t ds = 6000;
            int rcd = tr_npc_dust_new(sim, px, py, 0, 0, 90, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

            if (rcd == TR_TICK_OK)
                rcd = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
            if (rcd == TR_TICK_OK)
                rcd = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 1.0f);
            if (rcd == TR_TICK_OK)
                rcd = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rcd == TR_TICK_OK)
                rcd = tr_npc_dust_set_f32(sim, ds, "scale", proj->scale);
            if (rcd != TR_TICK_OK)
                return rcd;
        }
    }
    return TR_TICK_OK;
}
