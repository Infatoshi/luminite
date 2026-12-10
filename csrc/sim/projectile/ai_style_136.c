/* Exact port of Projectile.VanillaAI aiStyle 136 (AI_136_BetsyBreath).
 * Oracle: Projectile.cs 28642-28644 dispatch, body 49529-49593.
 *
 * Supported type: 687 (Betsy's flame breath). The three PlotTileLine
 * CastLight lines are ported (tr_cast_light_line).
 */

#include "terraria/rotate.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

int tr_projectile_style136_supported_type(int32_t type)
{
    return type == 687;
}

static float rnd_f(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

/* rotation.ToRotationVector2().RotatedBy(NextFloatDirection() * (pi / 12f))
 * * (0.5f + NextFloat() * 2.5f) * 15f. Utils.cs 755, 965, 966-974. */
static void breath_velocity(tr_tick_sim_t *sim, float rot, uint32_t site, float *vx, float *vy)
{
    float ux = (float)cos((double)rot), uy = (float)sin((double)rot);
    float a = (rnd_f(sim, site) * 2.0f - 1.0f) * (3.14159274f / 12.0f);
    float c = (float)cos((double)a), s = (float)sin((double)a);
    float rx = ux * c - uy * s, ry = ux * s + uy * c;
    float m = 0.5f + rnd_f(sim, site) * 2.5f;

    *vx = rx * m * 15.0f;
    *vy = ry * m * 15.0f;
}

int tr_projectile_ai_style_136(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_tick_npc_t *n;
    float ncx, ncy, ox, oy, c, s, cx, cy, dx, dy, inv, num2, num3, ux, uy;
    int32_t ni, k;
    int rc;

    if (!tr_projectile_style136_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_136 type=%d Projectile.cs 49529",
                                (int)proj->type);
    if (proj->ai[1] < 0.0f || proj->ai[1] > 200.0f)
        return tr_projectile_kill(sim, proj);
    ni = tr_f32_to_i32(proj->ai[1]);
    if (ni < 0 || ni >= sim->npc_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_136 npc slot %d Projectile.cs 49536", (int)ni);
    n = &sim->npcs[ni];
    /* Center = nPC.Center + (102 * spriteDirection, 30).RotatedBy(nPC.rotation). */
    ncx = n->position.x + (float)(n->width / 2);
    ncy = n->position.y + (float)(n->height / 2);
    ox = (110.0f + -8.0f) * (float)n->sprite_direction;
    oy = 30.0f;
    c = (float)cos((double)n->rotation);
    s = (float)sin((double)n->rotation);
    cx = ncx + (ox * c - oy * s);
    cy = ncy + (ox * s + oy * c);
    proj->position.x = cx - (float)(proj->width / 2);
    proj->position.y = cy - (float)(proj->height / 2);
    /* rotation = nPC.DirectionTo(Center).ToRotation(): FNA Normalize. */
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    dx = cx - ncx;
    dy = cy - ncy;
    inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
    proj->rotation = (float)atan2((double)(dy * inv), (double)(dx * inv));
    num2 = proj->ai[0] / 40.0f;
    if (num2 > 1.0f)
        num2 = 1.0f;
    num3 = (proj->ai[0] - 38.0f) / 40.0f;
    if (num3 < 0.0f)
        num3 = 0.0f;
    ux = (float)cos((double)proj->rotation);
    uy = (float)sin((double)proj->rotation);
    {
        /* Projectile.cs 49541-49552: v3_1 = (1.2, 1, 0.3), three CastLight
         * lines along the breath, centre and +-0.19634954631328583 rad. */
        static const double k_rot[3] = { 0.0, 0.19634954631328583, -0.19634954631328583 };
        float bcx = proj->position.x + (float)(proj->width / 2);
        float bcy = proj->position.y + (float)(proj->height / 2);
        int q;

        for (q = 0; q < 3; q++) {
            tr_tick_vec2_t d = q == 0 ? (tr_tick_vec2_t){ ux, uy } : tr_rotated_by(ux, uy, k_rot[q]);
            rc = tr_cast_light_line(sim, bcx + d.x * 400.0f * num3, bcy + d.y * 400.0f * num3,
                                    bcx + d.x * 400.0f * num2, bcy + d.y * 400.0f * num2, 16.0f,
                                    1.2f, 1.0f, 0.3f, 0);

            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (num3 == 0.0f && num2 > 0.1f) {
        /* Projectile.cs 49553-49563. */
        for (k = 0; k < 3; k++) {
            int32_t ds = 6000;
            float vx, vy;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
            breath_velocity(sim, proj->rotation, 49557u, &vx, &vy);
            vx += n->velocity.x * 2.0f;
            vy += n->velocity.y * 2.0f;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha", 200);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 5, 49566u) == 0 && proj->ai[0] >= 15.0f) {
        /* Projectile.cs 49566-49570. Utils.RandomVector2 (Utils.cs 1422). */
        float rx = (20.0f - -20.0f) * rnd_f(sim, 49567u) + -20.0f;
        float ry = (20.0f - -20.0f) * rnd_f(sim, 49567u) + -20.0f;
        int32_t gs = 600;
        int32_t gt = 61 + tr_rng_next_max(&sim->main_rand, 3, 49567u);
        float gvx = 0.0f, gvy = 0.0f;

        rc = tr_npc_gore_new_slot(sim, cx + ux * 300.0f - rx, cy + uy * 300.0f - ry, 0.0f, 0.0f,
                                  gt, 0.5f, &gs);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx * 0.3f + ux * 4.0f,
                                      gvy * 0.3f + uy * 4.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    {
        /* Projectile.cs 49572-49585. */
        int32_t ds = 6000;
        float vx, vy, num4, ax, ay, bx, by, px, py, rpx, rpy, m;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             31, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.4f);
        if (rc != TR_TICK_OK)
            return rc;
        breath_velocity(sim, proj->rotation, 49576u, &vx, &vy);
        vx += n->velocity.x * 2.0f;
        vy += n->velocity.y * 2.0f;
        vx *= 0.3f;
        vy *= 0.3f;
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        num4 = rnd_f(sim, 49582u);
        ax = cx + ux * 400.0f * num3;
        ay = cy + uy * 400.0f * num3;
        bx = cx + ux * 400.0f * num2;
        by = cy + uy * 400.0f * num2;
        /* Vector2.Lerp, then += rv.RotatedBy(pi / 2) * (20 + 100 * (num4 - 0.5)). */
        px = ax + (bx - ax) * num4;
        py = ay + (by - ay) * num4;
        c = (float)cos(1.5707963705062866);
        s = (float)sin(1.5707963705062866);
        rpx = ux * c - uy * s;
        rpy = ux * s + uy * c;
        m = 20.0f + 100.0f * (num4 - 0.5f);
        rc = tr_npc_dust_set_vec2(sim, ds, "position", px + rpx * m, py + rpy * m);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->frame_counter++;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 78.0f)
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}
