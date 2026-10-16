/* Exact port of Projectile.VanillaAI aiStyle 127 (sandnado 657, from the
 * Sand Elemental's 658; Lihzahrd power sphere 656's style) and aiStyle 128
 * (658, the Sand Elemental's sandnado marker). Oracle: Projectile.cs
 * 28206-28376 (critters lane). Supported types: 656 and 657 (style 127),
 * 658 (style 128). Sound is skipped under dedServ. */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/light.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/rotate.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world/dust_update.h"

#include <math.h>

int tr_projectile_style127_supported_type(int32_t type)
{
    return type == 656 || type == 657;
}

int tr_projectile_style128_supported_type(int32_t type)
{
    return type == 658;
}

static float nextf(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site); /* Utils.NextFloat */
}

static float lerpf(float a, float b, float t)
{
    return a + (b - a) * t; /* MathHelper.Lerp */
}

static float cx_of(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static float cy_of(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static int solid_tile3(const tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile3. WorldGen.cs 52112-52128. */
    uint32_t bits;
    int32_t type;
    if (!tr_worldgen_in_world(x, y, 1, sim->world.max_tiles_x, sim->world.max_tiles_y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    if (!(bits & TR_STATE_ACTIVE) || (bits & TR_STATE_ACTUATED))
        return 0;
    type = (int32_t)w->tile_type[tr_tile_id(w, x, y)];
    return tr_tile_sets_main_tile_solid(type) && !tr_tile_sets_main_tile_solid_top(type);
}

static void expand_vertically(const tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t up,
                              int32_t down, int32_t *top, int32_t *bot)
{
    /* Collision.ExpandVertically. Collision.cs 2946-2983. */
    const tr_world_t *w = &sim->ck->world;
    int32_t i;
    *top = y;
    *bot = y;
    if (!tr_worldgen_in_world(x, y, 10, sim->world.max_tiles_x, sim->world.max_tiles_y))
        return;
    for (i = 0; i < up; i++) {
        if (*top <= 0 || *top < 10)
            break;
        if (solid_tile3(sim, w, x, *top))
            break;
        (*top)--;
    }
    for (i = 0; i < down; i++) {
        if (*bot >= sim->world.max_tiles_y - 10 || *bot > sim->world.max_tiles_y - 10)
            break;
        if (solid_tile3(sim, w, x, *bot))
            break;
        (*bot)++;
    }
}

static int sand_dust(tr_tick_sim_t *sim, float c_x, float c_y, float sx, float sy, float off_x,
                     float off_y, uint32_t site)
{
    /* The swirl dust 269 of both styles. Projectile.cs 28263-28280, 28292-28310. */
    float amount = nextf(sim, site);
    float vx = lerpf(0.1f, 1.0f, nextf(sim, site));
    float vy = lerpf(-0.5f, 0.9f, amount);
    float px, py;
    int32_t ds = 6000;
    int rc;
    vx *= lerpf(2.2f, 0.6f, amount);
    vx *= -1.0f;
    px = c_x + sx * vx * 0.5f + off_x;
    py = c_y + sy * vy * 0.5f + off_y;
    rc = tr_npc_dust_new(sim, px, py, 0, 0, 269, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
    if (rc != TR_TICK_OK)
        return rc;
    tr_world_dust_custom_set_vec2(sim, ds, c_x + off_x, c_y + off_y);
    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.3f);
    if (rc != TR_TICK_OK)
        return rc;
    {
        float dvx = 0.0f, dvy = 0.0f;
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
        if (rc != TR_TICK_OK)
            return rc;
        if (vx > -1.2f)
            dvx = 1.0f + nextf(sim, site);
        dvy = nextf(sim, site) * -0.5f - 1.0f;
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dvx, dvy);
    }
    return rc;
}

int tr_projectile_ai_style_127(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 28206-28283. */
    float num1041;
    int32_t tx, ty, top, bot;
    float v20x, v20y, v21x, v21y, c_x, c_y, sx, sy;
    int rc;

    if (!tr_projectile_style127_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=127 type=%d Projectile.cs 28206",
                                (int)proj->type);
    num1041 = 900.0f;
    if (proj->type == 657)
        num1041 = 300.0f;
    if (proj->sound_delay == 0)
        proj->sound_delay = -1;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= num1041) {
        rc = tr_projectile_kill(sim, proj); /* the body runs on after Kill */
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 656 && proj->local_ai[0] >= 30.0f) {
        /* Projectile.cs 28220-28226. */
        proj->damage = 0;
        if (proj->ai[0] < num1041 - 120.0f) {
            proj->ai[0] = num1041 - 120.0f + fmodf(proj->ai[0], 60.0f);
            proj->net_update = 1;
        }
    }
    tx = tr_f32_to_i32(cx_of(proj)) >> 4;
    ty = tr_f32_to_i32(cy_of(proj)) >> 4;
    expand_vertically(sim, tx, ty, 15, 15, &top, &bot);
    top++;
    bot--;
    v20x = (float)tx * 16.0f + 8.0f;
    v20y = (float)top * 16.0f + 8.0f;
    v21x = (float)tx * 16.0f + 8.0f;
    v21y = (float)bot * 16.0f + 8.0f;
    c_x = v20x + (v21x - v20x) * 0.5f;
    c_y = v20y + (v21y - v20y) * 0.5f;
    sy = v21y - v20y;
    sx = sy * 0.2f;
    proj->width = tr_f32_to_i32(sx * 0.65f);
    proj->height = tr_f32_to_i32(sy);
    proj->position.x = c_x - (float)(proj->width / 2);
    proj->position.y = c_y - (float)(proj->height / 2);
    if (proj->type == 656 && proj->owner == sim->world.my_player) {
        /* Projectile.cs 28243-28267: drop the swirl onto the player unless
         * some point of the column can see them. */
        const tr_tick_player_t *pl = &sim->players[sim->world.my_player];
        tr_collision_query_t cq;
        float pcx = pl->position.x + (float)(pl->width / 2);
        float pcy = pl->position.y + (float)(pl->height / 2);
        int flag70 = 0;
        float t;

        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        cq.tile_solid = sim->world.tile_solid;
        cq.tile_solid_len = 699;
        cq.tile_solid_top = sim->world.tile_solid_top;
        cq.tile_solid_top_len = 699;
        for (t = 0.0f; t < 1.0f; t += 0.05f) {
            float lx = v20x + (v21x - v20x) * t;
            float ly = v20y + (v21y - v20y) * t;
            if (tr_collision_can_hit_line(&cq, lx, ly, 0, 0, pcx, pcy, 0, 0)
                || tr_collision_can_hit_line(&cq, lx, ly, 0, 0, pcx,
                                             pl->position.y, 0, 0)) {
                flag70 = 1;
                break;
            }
        }
        if (!flag70 && proj->ai[0] < num1041 - 120.0f) {
            proj->ai[0] = num1041 - 120.0f + fmodf(proj->ai[0], 60.0f);
            proj->net_update = 1;
        }
    }
    if (!(proj->ai[0] < num1041 - 120.0f))
        return TR_TICK_OK;
    return sand_dust(sim, c_x, c_y, sx, sy, 6.0f, 10.0f, 28265u);
}

int tr_projectile_ai_style_128(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 28285-28376. */
    int32_t k;
    int rc;
    float opacity;

    if (!tr_projectile_style128_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=128 type=%d Projectile.cs 28285",
                                (int)proj->type);
    if (proj->sound_delay == 0)
        proj->sound_delay = -1;
    if (proj->local_ai[1] < 30.0f) {
        rc = sand_dust(sim, cx_of(proj), cy_of(proj), 60.0f, 200.0f, 2.0f, 10.0f, 28294u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->local_ai[0] == 0.0f) {
        int32_t px, py;
        proj->local_ai[0] = 0.8f;
        proj->direction = 1;
        px = tr_f32_to_i32(cx_of(proj)) >> 4;
        py = tr_f32_to_i32(cy_of(proj)) >> 4;
        proj->position.x = (float)(px * 16 + 8) - (float)(proj->width / 2);
        proj->position.y = (float)(py * 16 + 8) - (float)(proj->height / 2);
    }
    proj->rotation = proj->local_ai[1] / 40.0f * 6.28318548f * (float)proj->direction;
    if (proj->local_ai[1] < 33.0f) {
        if (proj->alpha > 0)
            proj->alpha -= 8;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    if (proj->local_ai[1] > 103.0f) {
        if (proj->alpha < 255)
            proj->alpha += 16;
        if (proj->alpha > 255)
            proj->alpha = 255;
    }
    if (proj->alpha == 0) {
        rc = tr_light_add_pos(sim, cx_of(proj), cy_of(proj), 0.5f, 0.5f, 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    opacity = 1.0f - (float)proj->alpha / 255.0f;
    for (k = 0; k < 4; k++) {
        /* Two loops of two: the first rotated by rotation. Projectile.cs 28340-28362. */
        if (tr_rng_next_max(&sim->main_rand, 10, k < 2 ? 28342u : 28353u) == 0) {
            int32_t ds = 6000;
            float ang = (float)(k % 2) * 3.14159274f;
            tr_tick_vec2_t v = tr_rotated_by(0.0f, 1.0f, (double)ang);
            if (k < 2)
                v = tr_rotated_by(v.x, v.y, (double)proj->rotation);
            rc = tr_npc_dust_new(sim, cx_of(proj), cy_of(proj), 0, 0, 267, 0.0f, 0.0f, 225,
                                 255, 255, 255, 255, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", opacity * proj->local_ai[0]);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx_of(proj), cy_of(proj));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", v.x * 2.5f, v.y * 2.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->local_ai[1] < 33.0f || proj->local_ai[1] > 87.0f)
        proj->scale = opacity / 2.0f * proj->local_ai[0];
    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    proj->local_ai[1] += 1.0f;
    if (proj->local_ai[1] == 60.0f && proj->owner == sim->world.my_player) {
        int32_t slot = -1;
        int32_t dmg = tr_npc_expert_mode(sim) ? 22 : 30;
        rc = tr_projectile_new(sim, cx_of(proj), cy_of(proj), 0.0f, 0.0f, 657, dmg, 3.0f,
                               proj->owner, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
            /* EntitySource_Parent(this): FindBannerToAssociateTo (Projectile.cs
             * 9381-9388) and ApplyStatsFromSource (Projectile.TML.cs 119-160). */
            tr_tick_projectile_t *c = &sim->projectiles[slot];
            c->banner_id_to_respond_to = proj->banner_id_to_respond_to;
            c->original_damage = c->damage;
            c->crit += proj->crit;
            c->armor_penetration += proj->armor_penetration;
        }
    }
    if (proj->local_ai[1] >= 120.0f)
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}
