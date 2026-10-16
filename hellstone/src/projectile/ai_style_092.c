/* Exact port of Projectile.VanillaAI aiStyle 92 (toxic cloud / gas trap).
 * Oracle: Projectile.cs 24991-25103. Census types 511, 512, 513, 1007.
 * Unknown types fail closed. ParticleOrchestrator.Spawn_GasTrap consumes
 * Main.rand under netMode 0; particles are presentation. Dust and sound
 * are absent from this body. Lighting is absent.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/npc/npc.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style92_types[] = { 511, 512, 513, 1007 };

int tr_projectile_style92_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style92_types) / sizeof(k_style92_types[0]); i++) {
        if (k_style92_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    /* (float)Math.PI. */
    return 3.14159274f;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float math_helper_clamp(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static float get_lerp_value(float from, float to, float t)
{
    /* Utils.GetLerpValue clamped: true. Utils.cs 198-218. */
    if (from < to) {
        if (t < from)
            return 0.0f;
        if (t > to)
            return 1.0f;
    } else {
        if (t < to)
            return 1.0f;
        if (t > from)
            return 0.0f;
    }
    return (t - from) / (to - from);
}

static float math_helper_lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

static float remap(float v, float from_min, float from_max, float to_min,
                   float to_max)
{
    /* Utils.Remap(..., clamped: true). Utils.cs 224. */
    return math_helper_lerp(to_min, to_max, get_lerp_value(from_min, from_max, v));
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_helper_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static void set_center(tr_tick_projectile_t *proj, tr_tick_vec2_t c)
{
    proj->position.x = c.x - (float)(proj->width / 2);
    proj->position.y = c.y - (float)(proj->height / 2);
}

static tr_tick_vec2_t player_center(const tr_tick_player_t *pl)
{
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + (float)(pl->height / 2);
    return c;
}

static tr_tick_vec2_t npc_center(const tr_tick_npc_t *npc)
{
    tr_tick_vec2_t c;
    c.x = npc->position.x + (float)(npc->width / 2);
    c.y = npc->position.y + (float)(npc->height / 2);
    return c;
}

static float vec_length(tr_tick_vec2_t v)
{
    return sqrtf(v.x * v.x + v.y * v.y);
}

static float vec_distance(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    tr_tick_vec2_t d;
    d.x = a.x - b.x;
    d.y = a.y - b.y;
    return vec_length(d);
}

static tr_tick_vec2_t safe_normalize(tr_tick_vec2_t v, tr_tick_vec2_t def)
{
    /* Utils.SafeNormalize. Utils.cs 1047-1051. */
    float len;
    if ((v.x == 0.0f && v.y == 0.0f) || v.x != v.x || v.y != v.y)
        return def;
    len = vec_length(v);
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    v.x *= 1.0f / len;
    v.y *= 1.0f / len;
    return v;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int in_world_fluff(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                          int32_t fluff)
{
    /* WorldGen.InWorld. WorldGen.cs. */
    if (x < fluff || y < fluff)
        return 0;
    if (x >= sim->world.max_tiles_x - fluff)
        return 0;
    if (y >= sim->world.max_tiles_y - fluff)
        return 0;
    return 1;
}

static int is_world_point_solid(tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Collision.IsWorldPointSolid treatPlatformsAsNonSolid: true.
     * Collision.cs 1024-1071. */
    int32_t px;
    int32_t py;
    const tr_world_t *w;
    uint32_t bits;
    uint16_t t;
    int32_t block;

    px = tr_f32_to_i32(pos.x) >> 4;
    py = tr_f32_to_i32(pos.y) >> 4;
    if (!in_world_fluff(sim, px, py, 1))
        return 0;
    w = &sim->ck->world;
    if (!tile_in(w, px, py))
        return 0;
    bits = w->state[tr_tile_id(w, px, py)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, px, py)];
    if (!tr_tile_sets_main_tile_solid((int32_t)t))
        return 0;
    if (t > 0 && (tr_tile_sets_platforms((int32_t)t) || t == 380))
        return 0;
    /* Tile.blockType: halfBrick 1, else slope + 1 when sloped. */
    if ((bits & (UINT32_C(1) << 24)) != 0) {
        block = 1;
    } else {
        block = (int32_t)((bits >> 25) & 7u);
        if (block > 0)
            block++;
    }
    if (block == 0) {
        if (pos.x >= (float)(px * 16) && pos.x <= (float)(px * 16 + 16)
            && pos.y >= (float)(py * 16) && pos.y <= (float)(py * 16 + 16))
            return 1;
        return 0;
    }
    if (block == 1) {
        if (pos.x >= (float)(px * 16) && pos.x <= (float)(px * 16 + 16)
            && pos.y >= (float)(py * 16 + 8) && pos.y <= (float)(py * 16 + 16))
            return 1;
        return 0;
    }
    if (block >= 2 && block <= 5) {
        /* The X/Y bounds test with && never rejects (Collision.cs 1050). */
        float n2 = fmodf(pos.x, 16.0f), n3 = fmodf(pos.y, 16.0f);

        switch (block) {
        case 3: return n2 + n3 >= 16.0f;
        case 2: return n3 >= n2;
        case 5: return n3 <= n2;
        default: return n2 + n3 <= 16.0f;
        }
    }
    return 0;
}

static int spawn_gas_trap_rng(tr_tick_sim_t *sim)
{
    /* Dedicated server skips SpawnParticlesDirect (ParticleOrchestrator.cs 59). */
    if (tr_tick_particle_server(sim))
        return TR_TICK_OK;
    /* ParticleOrchestrator.Spawn_GasTrap. ParticleOrchestrator.cs 646-688.
     * PlaySound skipped under dedServ. Particles are presentation. */
    int i;
    int j;

    for (i = 0; i < 12; i++) {
        (void)rng_next_float(sim, 24999u);
        (void)tr_rng_next_double(&sim->main_rand, 24999u);
        (void)tr_rng_next_double(&sim->main_rand, 24999u);
        /* GasParticle.FetchFromPool. GasParticle.cs 34. */
        (void)tr_rng_next_max(&sim->main_rand, 255, 24999u);
        (void)tr_rng_next_max(&sim->main_rand, 20, 24999u);
        (void)rng_next_float(sim, 24999u);
    }
    for (j = 0; j < 10; j++) {
        (void)rng_next_float(sim, 24999u);
        (void)tr_rng_next_double(&sim->main_rand, 24999u);
        (void)tr_rng_next_double(&sim->main_rand, 24999u);
        (void)tr_rng_next_max(&sim->main_rand, 255, 24999u);
        (void)tr_rng_next_max(&sim->main_rand, 30, 24999u);
        (void)rng_next_float(sim, 24999u);
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_092(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag40;
    int flag41;
    float num809;
    float from_value;
    int rc;
    int32_t i;
    tr_tick_vec2_t center;
    tr_tick_vec2_t nrm;
    tr_tick_vec2_t pos;
    int solid;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 92 has no sim");
    if (!tr_projectile_style92_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=92 type=%d Projectile.cs 24991",
                                (int)proj->type);
    }

    /* Projectile.cs 24992-25017. */
    flag40 = proj->type == 1007;
    flag41 = proj->type >= 511 && proj->type <= 513;
    proj->tile_collide = 0;
    if (sim->world.net_mode != 1 && flag40 && proj->local_ai[0] == 0.0f) {
        if (proj->direction == 0)
            proj->direction = 1;
        rc = spawn_gas_trap_rng(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }

    proj->ai[0] += 1.0f;
    if (proj->ai[1] >= 1.0f)
        proj->ai[0] += 2.0f;

    num809 = 260.0f;
    if (flag40)
        num809 = 80.0f;
    if (proj->ai[0] > num809) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        proj->ai[0] = num809;
        return TR_TICK_OK;
    }

    from_value = proj->ai[0] / num809;
    if (flag40) {
        tr_tick_vec2_t c;
        proj->scale = remap(from_value, 0.0f, 0.95f, 1.0f, 6.0f);
        c = proj_center(proj);
        proj->width = tr_f32_to_i32(50.0f * proj->scale);
        proj->height = tr_f32_to_i32(50.0f * proj->scale);
        set_center(proj, c);
        set_opacity(proj, math_helper_clamp(
            remap(from_value, 0.0f, 0.25f, 0.0f, 1.0f)
            * remap(from_value, 0.75f, 1.0f, 1.0f, 0.0f),
            0.0f, 1.0f) * 0.85f);
    } else {
        set_opacity(proj, remap(from_value, 0.0f, 0.3f, 0.0f, 1.0f)
                    * remap(from_value, 0.3f, 1.0f, 1.0f, 0.0f) * 0.7f);
    }

    proj->local_ai[0] += (float)proj->direction;
    proj->rotation = (float)proj->who_am_i * 0.4002029f
        + proj->local_ai[0] * (pi_f() * 2.0f) / 480.0f;
    if (flag40) {
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
    } else {
        proj->velocity.x *= 0.96f;
        proj->velocity.y *= 0.96f;
    }

    if (flag41) {
        int32_t ax = tr_f32_to_i32(proj->position.x);
        int32_t ay = tr_f32_to_i32(proj->position.y);
        for (i = 0; i < 1000; i++) {
            tr_tick_projectile_t *other;
            int32_t bx;
            int32_t by;
            tr_tick_vec2_t d;
            tr_tick_vec2_t push;
            if (i == proj->who_am_i)
                continue;
            if (i < 0 || i >= TR_TICK_SIM_PROJECTILE_CAP)
                continue;
            other = &sim->projectiles[i];
            if (!other->active || other->type < 511 || other->type > 513)
                continue;
            bx = tr_f32_to_i32(other->position.x);
            by = tr_f32_to_i32(other->position.y);
            if (!rect_intersects(ax, ay, proj->width, proj->height,
                                 bx, by, other->width, other->height))
                continue;
            d.x = (other->position.x + (float)(other->width / 2))
                - (proj->position.x + (float)(proj->width / 2));
            d.y = (other->position.y + (float)(other->height / 2))
                - (proj->position.y + (float)(proj->height / 2));
            if (d.x == 0.0f && d.y == 0.0f) {
                if (i < proj->who_am_i) {
                    d.x = -1.0f;
                    d.y = 1.0f;
                } else {
                    d.x = 1.0f;
                    d.y = -1.0f;
                }
            }
            {
                tr_tick_vec2_t unitx;
                unitx.x = 1.0f;
                unitx.y = 0.0f;
                push = safe_normalize(d, unitx);
                push.x *= 0.005f;
                push.y *= 0.005f;
            }
            proj->velocity.x = math_helper_lerp(proj->velocity.x,
                                                proj->velocity.x - push.x, 0.6f);
            proj->velocity.y = math_helper_lerp(proj->velocity.y,
                                                proj->velocity.y - push.y, 0.6f);
            other->velocity.x = math_helper_lerp(other->velocity.x,
                                                 other->velocity.x + push.x, 0.6f);
            other->velocity.y = math_helper_lerp(other->velocity.y,
                                                 other->velocity.y + push.y, 0.6f);
        }
    }

    {
        tr_tick_vec2_t z;
        z.x = 0.0f;
        z.y = 0.0f;
        nrm = safe_normalize(proj->velocity, z);
    }
    center = proj_center(proj);
    pos.x = center.x + nrm.x * 16.0f;
    pos.y = center.y + nrm.y * 16.0f;
    if (!flag40) {
        solid = is_world_point_solid(sim, pos);
        if (solid < 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented IsWorldPointSolid slope Collision.cs 1038");
        }
        if (solid) {
            proj->velocity.x = math_helper_lerp(proj->velocity.x,
                                                proj->velocity.x - nrm.x * 1.0f,
                                                0.5f);
            proj->velocity.y = math_helper_lerp(proj->velocity.y,
                                                proj->velocity.y - nrm.y * 1.0f,
                                                0.5f);
        }
    }

    if (!flag40)
        return TR_TICK_OK;

    /* Projectile.cs 25079-25102. Buff 20 Poisoned for 2940 ticks. */
    {
        float num813;
        int32_t owner;
        tr_tick_player_t *pl;

        num813 = math_helper_clamp(remap(from_value, 0.0f, 0.2f, 0.0f, 1.0f),
                                   0.0f, 1.0f) * 180.0f;
        if (proj->local_ai[1] > 0.0f)
            proj->local_ai[1] -= 1.0f;
        if (!(proj->local_ai[1] <= 0.0f))
            return TR_TICK_OK;
        proj->local_ai[1] = 15.0f;
        if (sim->world.net_mode != 2) {
            owner = sim->world.my_player;
            if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "LocalPlayer myPlayer=%d Projectile.cs 25090",
                                        (int)owner);
            pl = &sim->players[owner];
            if (pl->active && !pl->dead && !pl->ghost) {
                if (vec_distance(player_center(pl), proj_center(proj)) <= num813) {
                    rc = tr_player_add_buff(sim, pl, 20, 2940, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        if (sim->world.net_mode == 1)
            return TR_TICK_OK;
        for (i = 0; i < 200; i++) {
            tr_tick_npc_t *npc = &sim->npcs[i];
            if (!npc->active)
                continue;
            if (npc->buff_immune[20])
                continue;
            if (vec_distance(npc_center(npc), proj_center(proj)) <= num813) {
                rc = tr_npc_add_buff(sim, npc, 20, 2940, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}
