/* Exact port of Projectile.VanillaAI aiStyle 35 (ProjAIStyleID.RopeCoil).
 * Oracle: Projectile.cs 20233-20319 inline body. Kill visuals 54148-54248
 * and owner drops 57315-57356.
 *
 * Supported types: 171 Rope Coil, 475 Web Rope Coil, 505 Silk Rope Coil,
 * 506 Vine Rope Coil. Other types fail closed. Dust.NewDust is real;
 * SoundEngine and NetMessage are skipped under dedServ / netMode 0.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style35_types[] = { 171, 475, 505, 506 };

int tr_projectile_style35_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style35_types) / sizeof(k_style35_types[0]); i++) {
        if (k_style35_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_bottom_slope_at(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    int32_t sl;

    /* Tile.bottomSlope. slope 3 or 4. Tile.cs. */
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    sl = (int32_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
    return sl == 3 || sl == 4;
}

static int worldgen_is_rope(const tr_world_t *w, int32_t x, int32_t y)
{
    uint16_t t;

    /* WorldGen.IsRope. WorldGen.cs 51897-51908. */
    if (!tile_in_world(w, x, y) || !tile_active_at(w, x, y))
        return 0;
    t = tile_type_at(w, x, y);
    if (tr_tile_sets_main_tile_rope((int32_t)t))
        return 1;
    if (t == 314 || tr_tile_sets_platforms((int32_t)t)) {
        if (!tile_in_world(w, x, y - 1) || !tile_in_world(w, x, y + 1))
            return 0;
        if (!tile_active_at(w, x, y - 1) || !tile_active_at(w, x, y + 1))
            return 0;
        if (tr_tile_sets_main_tile_rope((int32_t)tile_type_at(w, x, y - 1))
            && tr_tile_sets_main_tile_rope((int32_t)tile_type_at(w, x, y + 1)))
            return 1;
    }
    return 0;
}

static int rope_tile_for_type(int32_t type)
{
    /* Projectile.cs 20265-20273. */
    if (type == 475)
        return 353;
    if (type == 506)
        return 366;
    if (type == 505)
        return 365;
    return 213;
}

int tr_projectile_ai_style_035_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    /* Projectile.cs 54148-54248. SoundEngine skipped under Main.dedServ.
     * Dust.NewDust is real. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 35 kill has no sim");
    if (!tr_projectile_style35_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill visual type=%d Projectile.cs 54148",
                                (int)proj->type);
    }
    if (proj->ai[1] >= 10.0f)
        return TR_TICK_OK;
    {
        /* Projectile.cs 54152-54200 (475/505/506) and 54206-54248 (171). */
        float vx = proj->position.x + (float)proj->width * 0.5f;
        float vy = proj->position.y + (float)proj->height * 0.5f;
        float n524 = 0.0f - proj->velocity.x;
        float n525 = 0.0f - proj->velocity.y;
        float n526 = 1.0f;
        float n528 = 1.0f;
        float n529;
        float n530;
        int32_t n527;
        int32_t i;
        int32_t dtype = 129;

        if (proj->type == 475)
            dtype = 3;
        else if (proj->type == 506)
            dtype = 30;
        else if (proj->type == 505)
            dtype = 239;
        if (proj->ai[0] <= 17.0f)
            n526 = proj->ai[0] / 17.0f;
        n527 = tr_f32_to_i32(30.0f * n526);
        if (proj->ai[0] <= 30.0f)
            n528 = proj->ai[0] / 30.0f;
        n529 = 0.4f * n528;
        n530 = n529;
        n525 += n530;
        for (i = 0; i < n527; i++) {
            float sq = n524 * n524 + n525 * n525;
            float n532 = (float)sqrt((double)sq);
            float n533 = 5.6f;
            float ab = fabsf(n524) + fabsf(n525);

            if (ab < 1.0f)
                n533 *= fabsf(n524) + fabsf(n525) / 1.0f;
            n532 = n533 / n532;
            n524 *= n532;
            n525 *= n532;
            if ((float)i > proj->ai[1]) {
                int32_t k;

                for (k = 0; k < 4; k++) {
                    int32_t ds;
                    int rc = tr_npc_dust_new(sim, vx, vy, proj->width, proj->height, dtype, 0.0f,
                                             0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            vx += n524;
            vy += n525;
            n524 = 0.0f - proj->velocity.x;
            n525 = 0.0f - proj->velocity.y;
            n530 += n529;
            n525 += n530;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_035(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_world_t *w;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t vector25;
    int flag12;
    int32_t num293;
    int32_t num294;
    int32_t num295;
    int32_t num296;
    int32_t num297;
    int32_t num298;
    int flag13;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 35 has no sim");
    if (!tr_projectile_style35_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 35 type=%d Projectile.cs 20233",
                                (int)proj->type);
    }
    w = &sim->ck->world;

    /* Projectile.cs 20235-20243. */
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 30.0f) {
        proj->velocity.y += 0.2f;
        proj->velocity.x *= 0.985f;
        if (proj->velocity.y > 14.0f)
            proj->velocity.y = 14.0f;
    }

    proj->rotation += (fabsf(proj->velocity.x) + fabsf(proj->velocity.y))
        * (float)proj->direction * 0.02f;
    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;

    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    vel.x = proj->velocity.x;
    vel.y = proj->velocity.y;
    /* Collision.TileCollision fallThrough: true, fall2: true. Projectile.cs 20247. */
    vector25 = tr_collision_tile_collision(&ctx, pos, vel, proj->width,
                                           proj->height, 1, 1, 1);
    /* Collision.TileCollision writes static Collision.down/up. Collision.cs 1512. */
    sim->world.collision_down = ctx.down ? 1 : 0;
    sim->world.collision_up = ctx.up ? 1 : 0;
    sim->world.collision_sloping = ctx.sloping ? 1 : 0;
    sim->world.collision_stair = ctx.stair ? 1 : 0;
    sim->world.collision_stair_fall = ctx.stair_fall ? 1 : 0;
    flag12 = 0;
    if (vector25.x != proj->velocity.x || vector25.y != proj->velocity.y) {
        flag12 = 1;
    } else {
        num293 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)
                               + proj->velocity.x)
            / 16;
        num294 = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)
                               + proj->velocity.y)
            / 16;
        if (tile_in_world(w, num293, num294) && tile_active_at(w, num293, num294)
            && tile_bottom_slope_at(w, num293, num294)) {
            flag12 = 1;
            proj->position.y = (float)(num294 * 16 + 16 + 8);
            proj->position.x = (float)(num293 * 16 + 8);
        }
    }

    if (!flag12)
        return TR_TICK_OK;

    num295 = rope_tile_for_type(proj->type);
    num296 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
    num297 = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) / 16;
    proj->position.x += vector25.x;
    proj->position.y += vector25.y;
    num298 = 10;
    /* Projectile.cs 20279. Native tiles always exist in-array; OOB is null. */
    if (!tile_in_world(w, num296, num297))
        return TR_TICK_OK;

    while (worldgen_is_rope(w, num296, num297))
        num297++;

    flag13 = 0;
    tr_tick_dirty_bind(sim);
    while (num298 > 0) {
        int flag14 = 0;
        uint16_t t;

        if (!tile_in_world(w, num296, num297))
            break;

        if (tile_active_at(w, num296, num297)) {
            t = tile_type_at(w, num296, num297);
            if (t == 314 || tr_tile_sets_platforms((int32_t)t)) {
                /* Projectile.cs 20292-20293. */
                flag13 = !flag13;
            } else if (tr_tile_sets_main_tile_cut((int32_t)t) || t == 165) {
                /* Projectile.cs 20295-20299: KillTile with drops. */
                int krc;

                flag13 = 0;
                krc = tr_tick_kill_tile(sim, num296, num297);
                if (krc != TR_TICK_OK) {
                    tr_tick_dirty_unbind();
                    return krc;
                }
            }
        }

        if (!tile_active_at(w, num296, num297)) {
            int placed = 0;

            flag13 = 0;
            flag14 = 1;
            /* PlaceTile mute/forced/plr/style defaults. Projectile.cs 20305. */
            rc = tr_tick_place_tile_result(sim, num296, num297, num295, 0, 0,
                                           -1, 0, &placed);
            if (rc != TR_TICK_OK) {
                tr_tick_dirty_unbind();
                return rc;
            }
            (void)placed;
            /* NetMessage.SendData skipped under netMode 0. */
            proj->ai[1] += 1.0f;
        } else if (!flag13) {
            num298 = 0;
        }

        if (flag14)
            num298--;

        num297++;
    }
    tr_tick_dirty_unbind();

    return tr_projectile_kill(sim, proj);
}
