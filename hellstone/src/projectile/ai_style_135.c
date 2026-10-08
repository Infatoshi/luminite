/* Exact port of Projectile.VanillaAI aiStyle 135 (AI_135_OgreStomp).
 * Oracle: Projectile.cs 28638-28640 dispatch, body 49428-49526.
 *
 * Supported types: 922 (Queen Slime stomp, critters lane) and 683 (Etherian
 * Ogre stomp); other types fail closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world/tile_dust.h"
#include "terraria/worldgen_pass_015_support.h"

#include <math.h>
#include <stdlib.h>

int tr_projectile_style135_supported_type(int32_t type)
{
    return type == 922 || type == 683;
}

static float rnd_f(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

/* Utils.NextFloatDirection. Utils.cs 755. */
static float rnd_dir(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site) * 2.0f - 1.0f;
}

/* Framing.GetTileSafely(x, y).active() && Main.tileSolid && !tileSolidTop. */
static int tile_solid_full(tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y,
                           int32_t *type)
{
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

/* Dust.velocity *= 0.5f and noGravity = true on Next(3) != 0. */
static int maybe_settle(tr_tick_sim_t *sim, int32_t ds, uint32_t site)
{
    int rc = TR_TICK_OK;
    if (tr_rng_next_max(&sim->main_rand, 3, site) != 0) {
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    }
    return rc;
}

/* velocity.Y -= sub; velocity.Y *= NextFloat(); velocity.X *= NextFloatDirection() * 3f. */
static int kick(tr_tick_sim_t *sim, int32_t ds, float sub, uint32_t site)
{
    float vx, vy, f, d;
    int rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc != TR_TICK_OK)
        return rc;
    vy -= sub;
    f = rnd_f(sim, site);
    vy *= f;
    d = rnd_dir(sim, site);
    vx *= d * 3.0f;
    return tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
}

int tr_projectile_ai_style_135(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_world_t *w;
    float num = 40.0f, l, cx, cy;
    int32_t p1x, p1y, p2x, p2y, num2, num3, num4, i, j;
    int rc;

    if (!tr_projectile_style135_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_135 type=%d Projectile.cs 49428",
                                (int)proj->type);
    if (proj->type == 922)
        num = 30.0f;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 9.0f)
        return tr_projectile_kill(sim, proj);

    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    /* position = Center; Size = 16 * Lerp(5, num, GetLerpValue(0, 9, ai0));
     * Center = position. */
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    l = (proj->ai[0] - 0.0f) / (9.0f - 0.0f);
    l = 5.0f + (num - 5.0f) * l;
    proj->width = (int32_t)(16.0f * l);
    proj->height = (int32_t)(16.0f * l);
    proj->position.x = cx - (float)(proj->width / 2);
    proj->position.y = cy - (float)(proj->height / 2);

    /* TopLeft and BottomRight ToTileCoordinates. */
    p1x = (int32_t)proj->position.x >> 4;
    p1y = (int32_t)proj->position.y >> 4;
    p2x = (int32_t)(proj->position.x + (float)proj->width) >> 4;
    p2y = (int32_t)(proj->position.y + (float)proj->height) >> 4;
    num2 = p1x / 2 + p2x / 2;
    num3 = proj->width / 2;
    if ((int32_t)proj->ai[0] % 3 != 0)
        return TR_TICK_OK;
    num4 = (int32_t)proj->ai[0] / 3;
    w = &sim->ck->world;
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    for (i = p1x; i <= p2x; i++) {
        for (j = p1y; j <= p2y; j++) {
            float dx = cx - (float)(i * 16), dy = cy - (float)(j * 16);
            int32_t t = 0, num5, k;
            uint8_t cr2, cg2, cb2;
            size_t id;
            float num7;
            if ((float)sqrt((double)(dx * dx + dy * dy)) > (float)num3)
                continue;
            if (!tile_solid_full(sim, w, i, j, &t) || tr_worldgen_tbl_frame_important(t))
                continue;
            if (tile_solid_full(sim, w, i, j - 1, NULL))
                continue;
            id = tr_tile_id(w, i, j);
            num5 = tr_worldgen_kill_tile_dust_amount(t, w->state[id].frame_x, 1);
            for (k = 0; k < num5; k++) {
                int32_t ds = 6000;
                float vx, vy;
                rc = tr_world_make_tile_dust_slot(sim, i, j, t, w->state[id].frame_x,
                                                  w->state[id].frame_y,
                                                  (int32_t)w->liquid[id].amount, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc != TR_TICK_OK)
                    return rc;
                vy -= 3.0f + (float)num4 * 1.5f;
                vy *= rnd_f(sim, 49467u);
                vy *= 0.75f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_plus(sim, ds, (float)num4 * 0.03f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (num4 >= 2 && proj->type != 922) {
                /* Projectile.cs 49490-49497. */
                for (k = 0; k < num5 - 1; k++) {
                    int32_t ds = 6000;
                    float vx, vy;
                    rc = tr_world_make_tile_dust_slot(sim, i, j, t, w->state[id].frame_x,
                                                      w->state[id].frame_y,
                                                      (int32_t)w->liquid[id].amount, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    vy -= 1.0f + (float)num4;
                    vy *= rnd_f(sim, 49494u);
                    vy *= 0.75f;
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (num4 >= 2) {
                /* Type 922. Projectile.cs 49475-49488: one color per tile. */
                uint8_t cr, cg, cb;
                tr_npc_queen_slime_dust_color(sim, &cr, &cg, &cb);
                for (k = 0; k < num5 - 1; k++) {
                    int32_t ds = 6000;
                    int32_t ox, oy;
                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, 12, 12, 4,
                                         0.0f, 0.0f, 50, cr, cg, cb, 150, 1.5f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = kick(sim, ds, 0.1f + (float)num4 * 0.5f, 49480u);
                    if (rc != TR_TICK_OK)
                        return rc;
                    ox = tr_rng_next_max(&sim->main_rand, 16, 49482u);
                    oy = tr_rng_next_max(&sim->main_rand, 16, 49482u);
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", (float)(i * 16 + ox),
                                              (float)(j * 16 + oy));
                    if (rc == TR_TICK_OK)
                        rc = maybe_settle(sim, ds, 49483u);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            if (num5 <= 0 || tr_rng_next_max(&sim->main_rand, 3, 49501u) == 0)
                continue;
            num7 = (float)abs(num2 - i) / (num / 2.0f);
            if (proj->type != 922) {
                /* Projectile.cs 49519-49524. Gore.NewGoreDirect writes the
                 * 600 dummy when the pool is full. */
                int32_t gs = 600;
                int32_t gt = 61 + tr_rng_next_max(&sim->main_rand, 3, 49520u);
                float gvx, gvy;
                rc = tr_npc_gore_new_slot(sim, proj->position.x, proj->position.y, 0.0f, 0.0f,
                                          gt, 1.0f - (float)num4 * 0.15f + num7 * 0.5f, &gs);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
                if (rc != TR_TICK_OK)
                    return rc;
                gvy -= 0.1f + (float)num4 * 0.5f + num7 * (float)num4 * 1.0f;
                gvy *= rnd_f(sim, 49522u);
                rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx, gvy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_gore_set_vec2(sim, gs, "position", (float)(i * 16 + 20),
                                              (float)(j * 16 + 20));
                if (rc != TR_TICK_OK)
                    return rc;
                continue;
            }
            /* Type 922. Projectile.cs 49504-49517: one color per tile. */
            tr_npc_queen_slime_dust_color(sim, &cr2, &cg2, &cb2);
            for (k = 0; k < 3; k++) {
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 31, 0.0f, 0.0f, 50, cr2, cg2, cb2, 150,
                                     2.0f - (float)num4 * 0.15f + num7 * 0.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = kick(sim, ds,
                              0.1f + (float)num4 * 0.5f + num7 * (float)num4 * 1.0f, 49509u);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", (float)(i * 16 + 20),
                                              (float)(j * 16 + 20));
                if (rc == TR_TICK_OK)
                    rc = maybe_settle(sim, ds, 49513u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}
