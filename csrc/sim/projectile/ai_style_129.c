/* Exact port of Projectile.VanillaAI aiStyle 129 (Spirit Flame).
 * Oracle: Projectile.cs 28381-28467. Census ai_styles.json projectile
 * style=129 type 659.
 *
 * Supported type: 659. It picks the nearest chaseable NPC in line of sight
 * every 5 ticks while ai[0] < 0, homes on it, and drops to timeLeft 2 in
 * solid tiles. Kill (52220-52256) is in projectile_update.c.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/rotate.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

int tr_projectile_style129_supported_type(int32_t type)
{
    return type == 659;
}

static float dist(float ax, float ay, float bx, float by)
{
    float dx = ax - bx, dy = ay - by;

    return (float)sqrt((double)(dx * dx + dy * dy));
}

static int solid_collision(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    return tr_collision_solid_collision(&ctx, pos, proj->width, proj->height);
}

int tr_projectile_ai_style_129(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const float num1052 = 3.0f, num1053 = 7.5f, num1054 = 1.0f;
    const int32_t num1055 = 420, num1056 = 240;
    float cx, cy, num1058, num1060;
    int32_t num1061;
    int rc;

    if (!tr_projectile_style129_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 129 type=%d Projectile.cs 28381",
                                (int)proj->type);
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    if (proj->local_ai[0] > 0.0f)
        proj->local_ai[0] -= 1.0f;
    if (proj->local_ai[0] == 0.0f && proj->ai[0] < 0.0f
        && proj->owner == sim->world.my_player) {
        /* Projectile.cs 28396-28410. */
        tr_collision_query_t cq;
        int32_t k, n = sim->npc_count < 200 ? sim->npc_count : 200;

        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        cq.tile_solid = sim->world.tile_solid;
        cq.tile_solid_len = 699;
        cq.tile_solid_top = sim->world.tile_solid_top;
        cq.tile_solid_top_len = 699;
        proj->local_ai[0] = 5.0f;
        for (k = 0; k < n; k++) {
            const tr_tick_npc_t *o = &sim->npcs[k];
            float ox, oy, d;
            int flag71;

            /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
            if (!(o->active && o->chaseable && o->life_max > 5 && !o->dont_take_damage
                  && !o->friendly && !o->immortal))
                continue;
            ox = o->position.x + (float)(o->width / 2);
            oy = o->position.y + (float)(o->height / 2);
            d = dist(ox, oy, cx, cy);
            flag71 = proj->ai[0] < 0.0f;
            if (!flag71) {
                int32_t a = (int32_t)proj->ai[0];
                const tr_tick_npc_t *cur;

                if (a < 0 || a >= 200)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "aiStyle 129 Main.npc[%d] Projectile.cs 28401",
                                            (int)a);
                cur = &sim->npcs[a];
                flag71 = dist(cur->position.x + (float)(cur->width / 2),
                              cur->position.y + (float)(cur->height / 2), cx, cy)
                    > d;
            }
            if (flag71 && d < 400.0f
                && (tr_collision_can_hit_line(&cq, cx, cy, 0, 0, ox, oy, 0, 0)
                    || tr_collision_can_hit_line(&cq, cx, cy, 0, 0, ox, o->position.y, 0,
                                                 0)))
                proj->ai[0] = (float)k;
        }
        if (proj->ai[0] >= 0.0f) {
            proj->time_left = num1055;
            proj->net_update = 1;
        }
    }
    /* Projectile.cs 28412-28425. */
    if (proj->time_left > 30 && proj->alpha > 0)
        proj->alpha -= 12;
    if (proj->time_left > 30 && proj->alpha < 128 && solid_collision(sim, proj))
        proj->alpha = 128;
    if (proj->alpha < 0)
        proj->alpha = 0;
    if (++proj->frame_counter > 4) {
        proj->frame_counter = 0;
        if (++proj->frame >= 4)
            proj->frame = 0;
    }
    num1058 = 0.5f;
    if (proj->time_left < 120)
        num1058 = 1.1f;
    if (proj->time_left < 60)
        num1058 = 1.6f;
    proj->ai[1] += 1.0f;
    for (num1060 = 0.0f; num1060 < 3.0f; num1060 += 1.0f) {
        /* Projectile.cs 28436-28446. */
        if (tr_rng_next_max(&sim->main_rand, 3, 28437u) == 0) {
            int32_t ds = 6000;
            tr_tick_vec2_t r = tr_rotated_by(0.0f, 1.0f,
                                             (double)(num1060 * 6.28318548f / 3.0f + proj->ai[1]));
            float px = cx + r.x * 10.0f, py = cy + r.y * 10.0f;
            float vx = cx - px, vy = cy - py;
            float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));

            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 27, 0.0f, -2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            /* DirectionFrom: Vector2.Normalize(Center - position). */
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * inv, vy * inv);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", num1058);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha", 200);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* Projectile.cs 28449-28467. */
    if (proj->time_left > 2 && solid_collision(sim, proj))
        proj->time_left = 2;
    num1061 = (int32_t)proj->ai[0];
    if (num1061 >= 200)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "aiStyle 129 Main.npc[%d] Projectile.cs 28453", (int)num1061);
    if (num1061 >= 0 && sim->npcs[num1061].active) {
        const tr_tick_npc_t *o = &sim->npcs[num1061];
        float ox = o->position.x + (float)(o->width / 2);
        float oy = o->position.y + (float)(o->height / 2);

        if (dist(cx, cy, ox, oy) > num1054) {
            /* DirectionTo: Vector2.Normalize(target - Center); NaN -> UnitY.
             * Vector2 / float multiplies by the reciprocal. */
            float dx = ox - cx, dy = oy - cy;
            float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
            float r = 1.0f / num1052;

            dx *= inv;
            dy *= inv;
            if (dx != dx || dy != dy) {
                dx = 0.0f;
                dy = 1.0f;
            }
            proj->velocity.x = (proj->velocity.x * (num1052 - 1.0f) + dx * num1053) * r;
            proj->velocity.y = (proj->velocity.y * (num1052 - 1.0f) + dy * num1053) * r;
        }
        return TR_TICK_OK;
    }
    if (proj->ai[0] == -1.0f && proj->time_left > 5)
        proj->time_left = 5;
    if (proj->ai[0] == -2.0f && proj->time_left > num1056)
        proj->time_left = num1056;
    if (proj->ai[0] >= 0.0f) {
        proj->ai[0] = -1.0f;
        proj->net_update = 1;
    }
    return TR_TICK_OK;
}
