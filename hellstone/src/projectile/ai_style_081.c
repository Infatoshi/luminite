/* Exact port of Projectile.VanillaAI aiStyle 81 (Influx Waver blade 451).
 * Oracle: Projectile.cs 23675-23830. The Damage arm (11424-11434), the
 * CanHit gate (10188) and the tile bounce (14225) live in combat.c and
 * projectile_update.c. Type 451 has no Kill visual arm (50708-57042).
 */

#include "terraria/light.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/rng_stream.h"
#include "terraria/rotate.h"

#include <math.h>

int tr_projectile_style081_supported_type(int32_t type)
{
    return type == 451;
}

static float pcx(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static float pcy(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static float to_rotation(const tr_tick_projectile_t *p)
{
    return (float)atan2((double)p->velocity.y, (double)p->velocity.x);
}

/* Dust.NewDust(Center + (-32, 32).RotatedBy(rotation) - (4, 4), 8, 8,
 * SelectRandom(226, 229), 0, 0, 100, default, scale); velocity *= 0.1. */
static int blade_dust(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, float scale,
                      int32_t *out, uint32_t site)
{
    int32_t dt = tr_rng_next_max(&sim->main_rand, 2, site) == 0 ? 226 : 229;
    tr_tick_vec2_t sp = tr_rotated_by(-32.0f, 32.0f, (double)proj->rotation);
    int rc;

    *out = 6000;
    rc = tr_npc_dust_new(sim, (pcx(proj) + sp.x) + -4.0f, (pcy(proj) + sp.y) + -4.0f, 8, 8, dt,
                         0.0f, 0.0f, 100, 0, 0, 0, 0, scale, out);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, *out, 0.1f, 0.1f);
    return rc;
}

/* Closest NPC.CanBeChasedBy(this) within 250 of Center. */
static int32_t closest_target(const tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                              float *tx, float *ty)
{
    int32_t best = -1, i;
    float d = 250.0f;

    *tx = pcx(proj);
    *ty = pcy(proj);
    for (i = 0; i < 200 && i < sim->npc_count; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        float cx, cy, dx, dy, dist;

        /* NPC.CanBeChasedBy. NPC.cs 73489-73495. */
        if (!(n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
              && !n->friendly && !n->immortal))
            continue;
        cx = n->position.x + (float)(n->width / 2);
        cy = n->position.y + (float)(n->height / 2);
        dx = cx - pcx(proj);
        dy = cy - pcy(proj);
        dist = (float)sqrt((double)(dx * dx + dy * dy));
        if (dist < d) {
            d = dist;
            *tx = cx;
            *ty = cy;
            best = i;
        }
    }
    return best;
}

int tr_projectile_ai_style_081(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num673;
    float num698;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_081 has no sim");
    if (!tr_projectile_style081_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_081 type=%d Projectile.cs 23675",
                                (int)proj->type);
    num673 = proj->penetrate;
    if (proj->ai[0] == 0.0f) {
        /* Projectile.cs 23677-23718. */
        proj->tile_collide = 1;
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 7.0f) {
            int32_t ds;

            rc = blade_dust(sim, proj, 1.0f, &ds, 23681u);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 6, 23690u) != 0) {
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (proj->local_ai[1] == 0.0f) {
                proj->scale -= 0.01f;
                proj->alpha += 5;
                if (proj->alpha > 75) {
                    proj->alpha = 75;
                    proj->local_ai[1] = 1.0f;
                }
            } else if (proj->local_ai[1] == 1.0f) {
                proj->scale += 0.01f;
                proj->alpha -= 5;
                if (proj->alpha <= 0) {
                    proj->alpha = 0;
                    proj->local_ai[1] = 0.0f;
                }
            }
        }
        proj->rotation = to_rotation(proj) + (float)3.14159265358979323846 / 4.0f;
    } else if (proj->ai[0] >= 1.0f && proj->ai[0] < (float)(1 + num673)) {
        /* Projectile.cs 23720-23774. */
        float tx, ty;
        int32_t target;

        proj->tile_collide = 0;
        proj->alpha += 15;
        proj->velocity.x *= 0.98f;
        proj->velocity.y *= 0.98f;
        proj->local_ai[0] = 0.0f;
        target = closest_target(sim, proj, &tx, &ty);
        if (proj->alpha >= 255) {
            if (proj->ai[0] == 1.0f)
                return tr_projectile_kill(sim, proj);
            if (target >= 0) {
                float a, rx, ry, nx, ny, inv;

                proj->net_update = 1;
                proj->ai[0] += (float)num673;
                a = (float)tr_rng_next_double(&sim->main_rand, 23751u)
                    * ((float)3.14159265358979323846 * 2.0f);
                rx = (float)cos((double)a) * 100.0f;
                ry = (float)sin((double)a) * 100.0f;
                proj->position.x = tx + rx - (float)proj->width * 0.5f;
                proj->position.y = ty + ry - (float)proj->height * 0.5f;
                nx = tx - pcx(proj);
                ny = ty - pcy(proj);
                inv = 1.0f / (float)sqrt((double)(nx * nx + ny * ny));
                proj->velocity.x = nx * inv * 15.0f;
                proj->velocity.y = ny * inv * 15.0f;
                proj->rotation = to_rotation(proj) + (float)3.14159265358979323846 / 4.0f;
            } else {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->active && target >= 0) {
            proj->position.x += sim->npcs[target].velocity.x;
            proj->position.y += sim->npcs[target].velocity.y;
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 23762u) == 0) {
            int32_t ds;

            rc = blade_dust(sim, proj, 0.6f, &ds, 23763u);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->ai[0] >= (float)(1 + num673) && proj->ai[0] < (float)(1 + num673 * 2)) {
        /* Projectile.cs 23776-23826. */
        float tx, ty;
        int32_t target, ds;

        proj->scale = 0.9f;
        proj->tile_collide = 0;
        proj->rotation = to_rotation(proj) + (float)3.14159265358979323846 / 4.0f;
        proj->ai[1] += 1.0f;
        if (proj->ai[1] >= 15.0f) {
            proj->alpha += 51;
            proj->velocity.x *= 0.8f;
            proj->velocity.y *= 0.8f;
            if (proj->alpha >= 255) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            proj->alpha -= 125;
            if (proj->alpha < 0)
                proj->alpha = 0;
            proj->velocity.x *= 0.98f;
            proj->velocity.y *= 0.98f;
        }
        proj->local_ai[0] += 1.0f;
        target = closest_target(sim, proj, &tx, &ty);
        if (target >= 0) {
            proj->position.x += sim->npcs[target].velocity.x;
            proj->position.y += sim->npcs[target].velocity.y;
        }
        rc = blade_dust(sim, proj, 0.6f, &ds, 23815u);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 23828-23829. */
    num698 = (float)proj->alpha / 255.0f;
    return tr_light_add(sim, (int32_t)pcx(proj) / 16, (int32_t)pcy(proj) / 16, 0.3f * num698,
                        0.4f * num698, 1.0f * num698);
}
