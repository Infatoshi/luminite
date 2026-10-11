/* Exact port of Projectile.VanillaAI aiStyle 90 (Magic Lantern light pet).
 * Oracle: Projectile.cs 24849-24940 inline body; SetDefaults type 492 at
 * 5305. Projectile.Kill and HandleMovement have no type-492 arm.
 *
 * Supported type: 492. Spelunker sparkles run the real Dust.NewDust
 * (off-screen the dummy 6000 takes the writes). Lighting.AddLight goes
 * through tr_light_add_pos.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/light.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

int tr_projectile_style90_supported_type(int32_t type)
{
    return type == 492;
}

static int tile_spelunkable(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Main.IsTileSpelunkable Main.cs 18698-18713. No mods. */
    const tr_world_t *w = &sim->ck->world;
    size_t id = tr_tile_id(w, x, y);
    uint16_t t = w->tile_type[id];
    int16_t fx = w->state[id].frame_x;
    int16_t fy = w->state[id].frame_y;

    if (t < 699 && sim->world.tile_spelunker[t])
        return 1;
    if (t == 185 && fy == 18 && fx >= 576 && fx <= 882)
        return 1;
    if (t == 186 && fx >= 864 && fx <= 1170)
        return 1;
    return 0;
}

static int sparkles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 24866-24886. */
    const tr_world_t *w = &sim->ck->world;
    const tr_tick_player_t *me;
    const int32_t num797 = 17;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    float dx, dy;
    int32_t num798, num799, x, y;
    int rc;

    if (sim->world.my_player < 0 || sim->world.my_player >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "AI_090 myPlayer Projectile.cs 24869");
    me = &sim->players[sim->world.my_player];
    dx = cx - (me->position.x + (float)(me->width / 2));
    dy = cy - (me->position.y + (float)(me->height / 2));
    if (!((float)sqrt((double)(dx * dx + dy * dy))
          < (float)(sim->world.screen_width + num797 * 16)))
        return TR_TICK_OK;
    if (!w->state || !w->tile_type)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_090 has no tiles");
    num798 = tr_f32_to_i32(cx) / 16;
    num799 = tr_f32_to_i32(cy) / 16;
    for (x = num798 - num797; x <= num798 + num797; x++) {
        for (y = num799 - num797; y <= num799 + num797; y++) {
            float lx = (float)(num798 - x), ly = (float)(num799 - y);
            int32_t ds = 6000;

            if (tr_rng_next_max(&sim->main_rand, 4, 24873u) != 0)
                continue;
            if (!((float)sqrt((double)(lx * lx + ly * ly)) < (float)num797))
                continue;
            if (!(x > 0 && x < sim->world.max_tiles_x - 1 && y > 0
                  && y < sim->world.max_tiles_y - 1))
                continue;
            if (x >= w->width || y >= w->height)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_090 tile out of range");
            if ((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) == 0
                || !tile_spelunkable(sim, x, y))
                continue;
            rc = tr_npc_dust_new(sim, (float)(x * 16), (float)(y * 16), 16, 16, 204, 0.0f, 0.0f,
                                 150, 0, 0, 0, 0, 0.3f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.75f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_090(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    tr_collision_query_t cq;
    tr_collision_ctx_t ctx;
    float pcx, pcy, vx, vy, num803, num804 = 3.0f, num805 = 4.0f;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 90 has no sim");
    if (!tr_projectile_style90_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 90 type=%d Projectile.cs 24849",
                                (int)proj->type);
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "AI_090 owner=%d Projectile.cs 24850",
                                (int)proj->owner);
    pl = &sim->players[proj->owner];

    /* Projectile.cs 24850-24854. Kill() does not return here. */
    if (pl->dead) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (pl->magic_lantern)
        proj->time_left = 2;

    pcx = pl->position.x + (float)(pl->width / 2);
    pcy = pl->position.y + (float)(pl->height / 2);
    if (proj->tile_collide) {
        /* Projectile.cs 24856-24861. */
        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        cq.tile_solid = sim->world.tile_solid;
        cq.tile_solid_len = 699;
        cq.tile_solid_top = sim->world.tile_solid_top;
        cq.tile_solid_top_len = 699;
        if (!tr_collision_can_hit(&cq, proj->position.x, proj->position.y, proj->width,
                                  proj->height, pcx, pcy, 1, 1)) {
            proj->tile_collide = 0;
        } else {
            tr_vec2_t pos;

            memset(&ctx, 0, sizeof(ctx));
            ctx.world = &sim->ck->world;
            ctx.max_tiles_x = sim->world.max_tiles_x;
            ctx.max_tiles_y = sim->world.max_tiles_y;
            pos.x = proj->position.x;
            pos.y = proj->position.y;
            if (!tr_collision_solid_collision(&ctx, pos, proj->width, proj->height)
                && tr_collision_can_hit_line(&cq, proj->position.x, proj->position.y,
                                             proj->width, proj->height, pcx, pcy, 1, 1))
                proj->tile_collide = 1;
        }
    }

    proj->direction = pl->direction;
    proj->sprite_direction = proj->direction;
    rc = tr_light_add_pos(sim, proj->position.x, proj->position.y, 0.35f, 0.35f, 0.1f); /* Projectile.cs 24865 */
    if (rc != TR_TICK_OK)
        return rc;
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= 10.0f) {
        proj->local_ai[0] = 0.0f;
        rc = sparkles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 24889-24912. */
    vx = pcx - (proj->position.x + (float)(proj->width / 2));
    vy = pcy - (proj->position.y + (float)(proj->height / 2));
    vx += (float)(40 * proj->direction);
    vy -= 40.0f;
    num803 = (float)sqrt((double)(vx * vx + vy * vy));
    if (num803 > 1000.0f) {
        proj->position.x = pcx - (float)(proj->width / 2);
        proj->position.y = pcy - (float)(proj->height / 2);
    }
    if (num803 > 200.0f) {
        num805 += (num803 - 200.0f) * 0.1f;
        proj->tile_collide = 0;
    }
    if (num803 < num805) {
        proj->velocity.x *= 0.25f;
        proj->velocity.y *= 0.25f;
        num805 = num803;
    }
    if (vx != 0.0f || vy != 0.0f) {
        float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));

        vx *= inv;
        vy *= inv;
        vx *= num805;
        vy *= num805;
    }
    {
        /* (velocity * (num804 - 1) + v) / num804; FNA divides by multiplying
         * with 1 / divider. */
        float f = 1.0f / num804;

        proj->velocity.x = (proj->velocity.x * (num804 - 1.0f) + vx) * f;
        proj->velocity.y = (proj->velocity.y * (num804 - 1.0f) + vy) * f;
    }
    if ((float)sqrt((double)(proj->velocity.x * proj->velocity.x
                             + proj->velocity.y * proj->velocity.y)) > 6.0f) {
        /* Projectile.cs 24913-24932. */
        float num806 = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x) + 1.57f;

        if ((double)fabsf(proj->rotation - num806) >= 3.14) {
            if (num806 < proj->rotation)
                proj->rotation -= 6.28f;
            else
                proj->rotation += 6.28f;
        }
        proj->rotation = (proj->rotation * 4.0f + num806) / 5.0f;
        proj->frame_counter++;
        if (proj->frame_counter > 4) {
            proj->frame_counter = 0;
            proj->frame++;
            if (proj->frame > 7)
                proj->frame = 4;
        }
        if (proj->frame < 4)
            proj->frame = 7;
        return TR_TICK_OK;
    }
    /* Projectile.cs 24934-24948. */
    if ((double)proj->rotation > 3.14)
        proj->rotation -= 6.28f;
    if ((double)proj->rotation > -0.01 && (double)proj->rotation < 0.01)
        proj->rotation = 0.0f;
    else
        proj->rotation *= 0.9f;
    proj->frame_counter++;
    if (proj->frame_counter > 6) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame > 3)
            proj->frame = 0;
    }
    return TR_TICK_OK;
}
