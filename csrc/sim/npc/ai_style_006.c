/* Exact port of NPC.AI_006_Worms for Giant Worm 7/8/9. Other census
 * style-6 types are registered; unreached branches stay fail-closed.
 * Oracle: NPC.cs 38311-39437. Census ai_styles.json style=6. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style6_types[] = {
    7, 8, 9, 10, 11, 12, 13, 14, 15, 39, 40, 41, 87, 88, 89, 90, 91, 92,
    95, 96, 97, 98, 99, 100, 117, 118, 119, 375, 402, 412, 413, 414, 454,
    455, 456, 457, 458, 459, 510, 511, 512, 513, 514, 515, 621, 622, 623
};

int tr_npc_style6_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style6_types) / sizeof(k_style6_types[0]); i++) {
        if (k_style6_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_006_Worms NPC.cs %d", line);
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    if (i >= sim->npc_count)
        return NULL;
    return &sim->npcs[i];
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float wrap_angle6(float angle)
{
    /* MathHelper.WrapAngle. MathHelper.cs 314-329. */
    const float pi = 3.14159274f, two_pi = 6.28318548f;

    if (angle > -pi && angle <= pi)
        return angle;
    angle = fmodf(angle, two_pi);
    if (angle <= -pi)
        return angle + two_pi;
    if (angle > pi)
        return angle - two_pi;
    return angle;
}

static int zone_corrupt(const tr_tick_player_t *pl)
{
    /* Player.ZoneCorrupt. Player.cs 2356-2358. zone1 bit 1. */
    return (pl->zone1.value & (uint8_t)(1u << 1)) != 0;
}

static int zone_crimson(const tr_tick_player_t *pl)
{
    /* Player.ZoneCrimson. Player.cs 2401-2403. zone1 bit 6. */
    return (pl->zone1.value & (uint8_t)(1u << 6)) != 0;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static int16_t tile_frame_y(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_y;
}

static int tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid[type] != 0;
}

static int tile_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid_top[type] != 0;
}

/* NPC.CopyInteractions NPC.cs 38259-38266. */
static void copy_interactions(tr_tick_npc_t *dst, const tr_tick_npc_t *src)
{
    memcpy(dst->player_interaction, src->player_interaction, sizeof(dst->player_interaction));
    dst->last_interaction = src->last_interaction;
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. */
    return tr_npc_expert_mode(sim);
}

static int is_head_spawn_type(int32_t type)
{
    return type == 7 || type == 10 || type == 13 || type == 39 || type == 95
        || type == 98 || type == 117;
}

static int is_body_spawn_type(int32_t type)
{
    return type == 8 || type == 11 || type == 14 || type == 40 || type == 96
        || type == 99 || type == 118;
}

static int is_chain_spawn_type(int32_t type)
{
    return type == 7 || type == 8 || type == 10 || type == 11 || type == 13
        || type == 14 || type == 39 || type == 40 || type == 95 || type == 96
        || type == 98 || type == 99 || type == 117 || type == 118;
}

static int parent_must_live(int32_t type)
{
    switch (type) {
    case 8:
    case 9:
    case 11:
    case 12:
    case 40:
    case 41:
    case 88:
    case 89:
    case 90:
    case 91:
    case 92:
    case 96:
    case 97:
    case 99:
    case 100:
    case 118:
    case 119:
    case 413:
    case 414:
    case 455:
    case 456:
    case 457:
    case 458:
    case 459:
    case 511:
    case 512:
    case 514:
    case 515:
    case 622:
    case 623:
        return 1;
    default:
        return 0;
    }
}

static int child_must_live(int32_t type)
{
    switch (type) {
    case 7:
    case 8:
    case 10:
    case 11:
    case 39:
    case 40:
    case 87:
    case 88:
    case 89:
    case 90:
    case 91:
    case 95:
    case 96:
    case 98:
    case 99:
    case 117:
    case 118:
    case 412:
    case 413:
    case 454:
    case 455:
    case 456:
    case 457:
    case 458:
    case 510:
    case 511:
    case 513:
    case 514:
    case 621:
    case 622:
        return 1;
    default:
        return 0;
    }
}

static int far_from_player_head(int32_t type)
{
    return type == 7 || type == 10 || type == 13 || type == 39 || type == 95
        || type == 98 || type == 117 || type == 375 || type == 454
        || type == 510 || type == 513 || type == 621;
}

static int netupdate_head(int32_t type)
{
    return type == 7 || type == 10 || type == 13 || type == 39 || type == 95
        || type == 98 || type == 117 || type == 510 || type == 513
        || type == 621;
}

static int worm_die(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t line)
{
    /* life = 0; HitEffect(); checkDead(); active = false. NPC.cs 38717-38781
     * (critters lane, EoW splits). */
    int rc;
    (void)line;
    npc->life = 0;
    rc = tr_npc_combat_hit_effect(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_check_dead(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    npc->active = 0;
    return TR_TICK_OK;
}

static int worm_retype(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t new_type, int keep_ai0)
{
    /* EoW body becomes a head (keep ai[0]) or a tail (keep ai[1]).
     * NPC.cs 38797-38823: SetDefaultsKeepPlayerInteraction, life scaled. */
    uint8_t keep[sizeof(npc->player_interaction)];
    float frac = (float)npc->life / (float)npc->life_max;
    float keep_ai = keep_ai0 ? npc->ai[0] : npc->ai[1];
    int32_t who = npc->who_am_i;
    int rc;
    tr_tick_npc_t before = *npc;
    memcpy(keep, npc->player_interaction, sizeof(keep));
    rc = tr_npc_set_defaults_keep_place(sim, npc, new_type);
    if (rc != TR_TICK_OK)
        return rc;
    memcpy(npc->player_interaction, keep, sizeof(keep));
    /* Fields NPC.SetDefaults leaves alone (NPC.cs 2700-2900). */
    npc->velocity = before.velocity;
    npc->old_velocity = before.old_velocity;
    npc->old_position = before.old_position;
    npc->direction_y = before.direction_y;
    npc->old_direction_y = before.old_direction_y;
    npc->frame = before.frame;
    npc->last_interaction = before.last_interaction;
    memcpy(npc->immune, before.immune, sizeof(npc->immune));
    npc->life = (int32_t)((float)npc->life_max * frac);
    if (keep_ai0)
        npc->ai[0] = keep_ai;
    else
        npc->ai[1] = keep_ai;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    npc->net_update = 1;
    npc->who_am_i = who;
    npc->alpha = 0;
    return TR_TICK_OK;
}

/* WorldGen.SolidTile2. WorldGen.cs 52131-52144 (critters lane). */
static int solid_tile2(const tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    const tr_world_t *w = &sim->ck->world;
    uint32_t b;
    int32_t t, slope;
    int half;
    if (i < 0 || j < 0 || i >= w->width || j >= w->height)
        return 0;
    b = w->state[tr_tile_id(w, i, j)].bits;
    t = (int32_t)w->tile_type[tr_tile_id(w, i, j)];
    half = (b >> 24) & 1u;
    slope = (int32_t)((b >> 25) & 7u);
    return (b & TR_STATE_ACTIVE) && sim->world.tile_solid[t]
        && ((tr_tile_sets_platforms(t) && (half || slope == 1 || slope == 2)) || slope == 0)
        && !half && !(b & TR_STATE_ACTUATED);
}

static int worm_412_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Crawltipede head flames. NPC.cs 38924-38943 (critters lane). */
    float cx, cy, r = npc->rotation - 3.1415927f / 2.0f, v3x, v3y, v4x, v4y;
    int k, rc;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    cx = npc->position.x + (float)(npc->width / 2);
    cy = npc->position.y + (float)(npc->height / 2);
    v3x = cx + (float)cos((double)r) * 8.0f;
    v3y = cy + (float)sin((double)r) * 8.0f;
    v4x = (float)cos((double)npc->rotation) * 16.0f;
    v4y = (float)sin((double)npc->rotation) * 16.0f;
    for (k = 0; k < 2; k++) {
        float sgn = k == 0 ? 1.0f : -1.0f;
        float sc = 1.0f + (float)tr_rng_next_double(&sim->main_rand, 38929u) * 3.0f;
        int32_t ds = 6000;
        float px, py;
        rc = tr_npc_dust_new(sim, v3x + sgn * v4x, v3y + sgn * v4y, 0, 0, 6, npc->velocity.x,
                             npc->velocity.y, 100, 0, 0, 0, 0, sc, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", px - 4.0f, py - 4.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

static int weaver_head(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Milkyway Weaver. NPC.cs 38367-38404 (critters lane). */
    const float num3 = 600.0f, num4 = num3 - 30.0f;
    float len;
    int k, rc;
    npc->ai[2] += 1.0f;
    len = (float)sqrt((double)(npc->velocity.x * npc->velocity.x
                               + npc->velocity.y * npc->velocity.y));
    if (len >= 1.0f && npc->ai[2] <= num4) {
        /* Utils.Remap(ai[2], num4 * 0.5, num4, 1, 0.5): Lerp of the clamped
         * GetLerpValue. Utils.cs 198-224. */
        float from = num4 * 0.5f, to = num4, t = npc->ai[2], lv, m;
        lv = t < from ? 0.0f : (t > to ? 1.0f : (t - from) / (to - from));
        m = 1.0f + (0.5f - 1.0f) * lv;
        npc->velocity.x *= m;
        npc->velocity.y *= m;
    }
    if (npc->ai[2] == num4) {
        for (k = 0; k < 50; k++) {
            float rot = 0.0f + 3.1415927f * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 38375u);
            float f, vx, vy;
            int32_t ds;
            vx = (float)cos((double)rot) * 8.0f;
            vy = (float)sin((double)rot) * 8.0f;
            f = (float)tr_rng_next_double(&sim->main_rand, 38375u);
            vx *= f;
            vy *= f;
            if (tr_rng_next_max(&sim->main_rand, 2, 38376u) == 0) {
                ds = 6000;
                rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                     npc->height, 180, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_plus(sim, ds,
                                                (float)tr_rng_next_max(&sim->main_rand, 50, 38378u) * 0.04f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                             (float)tr_rng_next_double(&sim->main_rand, 38381u) * 1.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tr_rng_next_max(&sim->main_rand, 2, 38384u) == 0) {
                ds = 6000;
                rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                     npc->height, 176, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_plus(sim, ds,
                                                0.3f + (float)tr_rng_next_max(&sim->main_rand, 50, 38386u) * 0.01f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                             (float)tr_rng_next_double(&sim->main_rand, 38389u) * 1.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (sim->world.net_mode != 1) {
            float l2;
            rc = tr_npc_stardust_mark(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            l2 = (float)sqrt((double)(npc->velocity.x * npc->velocity.x
                                      + npc->velocity.y * npc->velocity.y));
            /* SafeNormalize(Vector2.Zero) * 6. Utils.cs 1046-1052. */
            if ((npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) || l2 != l2) {
                npc->velocity.x = 0.0f;
                npc->velocity.y = 0.0f;
            } else {
                float inv = 1.0f / l2;
                npc->velocity.x = npc->velocity.x * inv * 6.0f;
                npc->velocity.y = npc->velocity.y * inv * 6.0f;
            }
            npc->net_update = 1;
        }
    }
    if (npc->ai[2] >= num3 && sim->world.net_mode != 1) {
        npc->ai[2] = 0.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int spawn_segment(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t spawn_type)
{
    int32_t nx;
    int32_t ny;
    int32_t slot;
    int rc;
    tr_tick_npc_t *child;

    nx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2));
    ny = tr_f32_to_i32(npc->position.y + (float)npc->height);
    rc = tr_npc_new(sim, nx, ny, spawn_type, npc->who_am_i,
                    0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    npc->ai[0] = (float)slot;
    child = npc_at(sim, slot);
    if (!child)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_006 NewNPC slot %d NPC.cs 38642", slot);
    copy_interactions(child, npc);
    return TR_TICK_OK;
}

static int spawn_chain(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type = npc->type;
    int rc;
    tr_tick_npc_t *child;
    int32_t child_i;

    if (is_head_spawn_type(type)) {
        if (type < 13 || type > 15) {
            npc->ai[3] = (float)npc->who_am_i;
            npc->real_life = npc->who_am_i;
        }
        npc->ai[2] = (float)tr_rng_next_range(&sim->main_rand, 8, 13, 38614u);
        if (type == 10) /* Giant Worm. NPC.cs 38616 (critters lane). */
            npc->ai[2] = (float)tr_rng_next_range(&sim->main_rand, 4, 7, 38616u);
        if (type == 13) /* GetEaterOfWorldsSegmentsCount. NPC.cs 38268-38274. */
            npc->ai[2] = expert_mode(sim) ? 70.0f : 65.0f;
        if (type == 39) {
            /* Bone Serpent. NPC.cs 38621-38627 (critters lane). */
            npc->ai[2] = (float)tr_rng_next_range(&sim->main_rand, 14, 23, 38622u);
            if (sim->world.get_good_world) {
                npc->ai[2] += 3.0f;
                if (sim->world.remix_world)
                    npc->ai[2] += 4.0f;
            }
        }
        if (type == 95) /* Digger. NPC.cs 38630 (critters lane). */
            npc->ai[2] = (float)tr_rng_next_range(&sim->main_rand, 6, 12, 38630u);
        if (type == 98) /* World Feeder. NPC.cs 38633 (critters lane). */
            npc->ai[2] = (float)tr_rng_next_range(&sim->main_rand, 20, 26, 38633u);
        if (type == 117) /* Leech. NPC.cs 38636-38637. */
            npc->ai[2] = (float)tr_rng_next_range(&sim->main_rand, 3, 6, 38637u);
        if (type == 7 && sim->world.remix_world)
            npc->ai[2] *= 2.0f;
        rc = spawn_segment(sim, npc, type + 1);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (is_body_spawn_type(type) && npc->ai[2] > 0.0f) {
        rc = spawn_segment(sim, npc, type);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        rc = spawn_segment(sim, npc, type + 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    child_i = tr_f32_to_i32(npc->ai[0]);
    child = npc_at(sim, child_i);
    if (!child)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_006 child slot NPC.cs 38654");
    if (type < 13 || type > 15) {
        child->ai[3] = npc->ai[3];
        child->real_life = npc->real_life;
    }
    child->ai[1] = (float)npc->who_am_i;
    child->ai[2] = npc->ai[2] - 1.0f;
    npc->net_update = 1;
    return TR_TICK_OK;
}

static int eow_vile_spit(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Expert Eater of Worlds vile spit 666. NPC.cs 38407-38430: body
     * segments above the surface (or getGoodWorld) with no wall behind,
     * and the head scaled by its life. */
    int32_t type = npc->type;
    int32_t chance;
    float cx = npc->position.x + (float)(npc->width / 2);
    float cy = npc->position.y + (float)(npc->height / 2);
    tr_collision_query_t cq;
    tr_tick_player_t *pl;
    int32_t slot = -1;
    int rc;

    if (type == 14
        && ((double)(npc->position.y / 16.0f) < sim->world.world_surface
            || sim->world.get_good_world)) {
        const tr_world_t *w = &sim->ck->world;
        int32_t num7 = tr_f32_to_i32(cx / 16.0f);
        int32_t num8 = tr_f32_to_i32(cy / 16.0f);

        if (num7 < 0 || num8 < 0 || num7 >= w->width || num8 >= w->height)
            return TR_TICK_OK;
        if (w->wall_type[tr_tile_id(w, num7, num8)] != 0)
            return TR_TICK_OK;
        chance = 900;
        if (sim->world.get_good_world)
            chance /= 2;
    } else if (type == 13) {
        chance = 90 + (int32_t)((float)npc->life / (float)npc->life_max * 60.0f * 5.0f);
    } else {
        return TR_TICK_OK;
    }
    if (tr_rng_next_max(&sim->main_rand, chance, type == 13 ? 38425u : 38416u) != 0)
        return TR_TICK_OK;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_006 vile spit target NPC.cs 38418");
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    if (!tr_collision_can_hit_line(&cq, cx, cy, 1, 1, pl->position.x + (float)(pl->width / 2),
                                   pl->position.y + (float)(pl->height / 2), 1, 1))
        return TR_TICK_OK;
    return tr_npc_new(sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2) + npc->velocity.x),
                      tr_f32_to_i32(npc->position.y + (float)(npc->height / 2) + npc->velocity.y),
                      666, 0, 0.0f, 1.0f, 0.0f, 0.0f, 255, &slot);
}

int tr_npc_ai_style_006(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t ti;
    tr_tick_player_t *pl;
    int flag;
    float num11;
    int flag2;
    int32_t num44;
    int32_t num45;
    int32_t num46;
    int32_t num47;
    int32_t tx;
    int32_t ty;
    float num52;
    float num53;
    float num55;
    float num56;
    float num68;
    tr_tick_vec2_t vector5;
    int rc;
    const tr_world_t *w;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_006 has no sim");
    type = npc->type;
    if (!tr_npc_style6_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=6 NPC.cs 13781",
                                (int)type);

    /* NPC.cs 38313-38405. Unreached worm families stay fail-closed. */
    if (type == 117 && npc->local_ai[1] == 0.0f) {
        /* Leech burst. NPC.cs 38313-38322. Sound skipped. */
        int32_t num = npc->velocity.x < 0.0f ? -1 : 1, k;

        npc->local_ai[1] = 1.0f;
        for (k = 0; k < 20; k++) {
            int32_t ds = 6000;
            int drc = tr_npc_dust_new(sim, npc->position.x - 20.0f, npc->position.y - 20.0f,
                                      npc->width + 40, npc->height + 40, 5,
                                      (float)(num * 8), -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

            if (drc != TR_TICK_OK)
                return drc;
        }
    }
    if (type == 454 && npc->local_ai[3] == 0.0f)
        npc->local_ai[3] = 1.0f; /* NPC.cs 38325-38328; sound skipped. */
    if (type >= 454 && type <= 459) {
        /* Phantasm Dragon fade-in. NPC.cs 38330-38345. */
        npc->dont_take_damage = npc->alpha > 0;
        const tr_tick_npc_t *head = type == 454 ? npc : npc_at(sim, (int32_t)npc->ai[1]);

        if (!head)
            return fail_line(sim, 38331);
        if (type == 454 || head->alpha < 85) {
            if (npc->dont_take_damage) {
                int32_t k;

                for (k = 0; k < 2; k++) {
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                         npc->height, 228, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f,
                                         &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            npc->alpha -= 42;
            if (npc->alpha < 0)
                npc->alpha = 0;
        }
    }
    if (type >= 621 && type <= 623) {
        /* Blood Eel fade-in. NPC.cs 38347-38366. */
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        npc->dont_take_damage = npc->alpha > 0;
        const tr_tick_npc_t *head = type == 621 ? npc : npc_at(sim, (int32_t)npc->ai[1]);

        if (!head)
            return fail_line(sim, 38350);
        if (type == 621 || head->alpha < 85) {
            if (npc->dont_take_damage) {
                int32_t k;

                for (k = 0; k < 2; k++) {
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                         npc->height, 5, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f,
                                         &ds);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            npc->alpha -= 42;
            if (npc->alpha < 0)
                npc->alpha = 0;
        }
        if (npc->alpha == 0 && tr_rng_next_max(&sim->main_rand, 5, 38362u) == 0) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 5, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    }
    if (type == 402) {
        rc = weaver_head(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (sim->world.net_mode != 1 && tr_npc_expert_mode(sim)) {
        rc = eow_vile_spit(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    flag = 0;
    num11 = 0.2f;
    switch (type) {
    case 513: {
        /* NPC.cs 38437-38440: Player.ZoneUndergroundDesert is zone2[7]
         * (Player.cs 2482-2486). */
        const tr_tick_player_t *tp;

        if (npc->target < 0 || npc->target > 255)
            return fail_line(sim, 38438);
        tp = player_at(sim, npc->target);
        flag = !(tp && (tp->zone2.value & (uint8_t)(1u << 7)) != 0);
        num11 = 0.1f;
        break;
    }
    case 10:
    case 39:
    case 95:
    case 117:
    case 510:
        flag = 1;
        break;
    case 621:
        flag = 0;
        break;
    default:
        break;
    }

    if (type >= 13 && type <= 15)
        npc->real_life = -1;
    else if (npc->ai[3] > 0.0f)
        npc->real_life = tr_f32_to_i32(npc->ai[3]);

    ti = npc->target;
    pl = player_at(sim, ti);
    if (ti < 0 || ti == 255 || !pl || pl->dead
        || (flag && (double)pl->position.y < sim->world.world_surface * 16.0)) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        ti = npc->target;
        pl = player_at(sim, ti);
    }
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_006 missing player NPC.cs 38461");

    if (pl->dead
        || (flag && (double)pl->position.y < sim->world.world_surface * 16.0)) {
        encourage_despawn(npc, 300);
        if (flag)
            npc->velocity.y += num11;
    }
    if (type == 621 && sim->world.day_time) {
        /* NPC.cs 38466-38469. */
        encourage_despawn(npc, 60);
        npc->velocity.y += 1.0f;
    }

    if (sim->world.net_mode != 1) {
        if (type == 87 && npc->ai[0] == 0.0f) {
            /* Wyvern body: 14 segments in one pass. NPC.cs 38473-38504
             * (critters lane). */
            int32_t num13 = npc->who_am_i;
            int m;
            npc->ai[3] = (float)npc->who_am_i;
            npc->real_life = npc->who_am_i;
            for (m = 0; m < 14; m++) {
                int32_t num14 = (m == 1 || m == 8) ? 88
                    : (m == 11 ? 90 : (m == 12 ? 91 : (m == 13 ? 92 : 89)));
                int32_t slot;
                tr_tick_npc_t *seg;
                tr_tick_npc_t *prev;
                rc = tr_npc_new(sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)),
                                tr_f32_to_i32(npc->position.y + (float)npc->height),
                                num14, npc->who_am_i, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                seg = npc_at(sim, slot);
                prev = npc_at(sim, num13);
                if (!seg || !prev)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                            "AI_006 Wyvern NewNPC slot %d NPC.cs 38495", slot);
                seg->ai[3] = (float)npc->who_am_i;
                seg->real_life = npc->who_am_i;
                seg->ai[1] = (float)num13;
                copy_interactions(seg, npc);
                prev->ai[0] = (float)slot;
                num13 = slot;
            }
        }
        if ((type == 454 || type == 513 || type == 510 || type == 621) && npc->ai[0] == 0.0f) {
            /* Phantasm Dragon 30 parts (NPC.cs 38507-38538), Tomb Crawler
             * Next(6, 10) (38540-38560), Dune Splicer Next(12, 21)
             * (38562-38582), Blood Eel 16 (38584-38604). */
            int32_t num = type == 454 ? 30
                : type == 513 ? tr_rng_next_range(&sim->main_rand, 6, 10, 38545u)
                : type == 510 ? tr_rng_next_range(&sim->main_rand, 12, 21, 38567u) : 16;
            int32_t prev_i = npc->who_am_i, k;

            npc->ai[3] = (float)npc->who_am_i;
            npc->real_life = npc->who_am_i;
            for (k = 0; k < num; k++) {
                int32_t st, slot = -1;
                tr_tick_npc_t *seg, *prev;

                if (type == 454) {
                    st = 456;
                    if ((k - 2) % 4 == 0 && k < 26)
                        st = 455;
                    else if (k == 27)
                        st = 457;
                    else if (k == 28)
                        st = 458;
                    else if (k == 29)
                        st = 459;
                } else if (type == 513) {
                    st = k == num - 1 ? 515 : 514;
                } else if (type == 510) {
                    st = k == num - 1 ? 512 : 511;
                } else {
                    st = k == num - 1 ? 623 : 622;
                }
                rc = tr_npc_new(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)),
                                (int32_t)(npc->position.y + (float)npc->height), st,
                                npc->who_am_i, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                seg = npc_at(sim, slot);
                prev = npc_at(sim, prev_i);
                if (!seg || !prev)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                            "AI_006 NewNPC slot %d NPC.cs 38526", slot);
                seg->ai[3] = (float)npc->who_am_i;
                seg->real_life = npc->who_am_i;
                seg->ai[1] = (float)prev_i;
                copy_interactions(seg, npc);
                prev->ai[0] = (float)slot;
                prev_i = slot;
            }
        }
        if (is_chain_spawn_type(type) && npc->ai[0] == 0.0f) {
            rc = spawn_chain(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (type == 412 && npc->ai[0] == 0.0f) {
            /* Crawltipede body of 30. NPC.cs 38664-38684 (critters lane). */
            int32_t k, num34 = npc->who_am_i;
            npc->ai[3] = (float)npc->who_am_i;
            npc->real_life = npc->who_am_i;
            for (k = 0; k < 30; k++) {
                int32_t num37 = k == 29 ? 414 : 413, slot = -1;
                tr_tick_npc_t *seg, *prev;
                rc = tr_npc_new(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)),
                                (int32_t)(npc->position.y + (float)npc->height), num37,
                                npc->who_am_i, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                seg = npc_at(sim, slot);
                prev = npc_at(sim, num34);
                if (!seg || !prev)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                            "AI_006 NewNPC slot %d NPC.cs 38675", slot);
                seg->ai[3] = (float)npc->who_am_i;
                seg->real_life = npc->who_am_i;
                seg->ai[1] = (float)num34;
                copy_interactions(seg, npc);
                prev->ai[0] = (float)slot;
                num34 = slot;
            }
        }

        if (parent_must_live(type)) {
            int32_t pi = tr_f32_to_i32(npc->ai[1]);
            tr_tick_npc_t *parent = npc_at(sim, pi);
            if (!parent || !parent->active || parent->ai_style != npc->ai_style)
                return worm_die(sim, npc, 38717);
        }
        if (child_must_live(type)) {
            int32_t ci = tr_f32_to_i32(npc->ai[0]);
            tr_tick_npc_t *child = npc_at(sim, ci);
            if (!child || !child->active || child->ai_style != npc->ai_style)
                return worm_die(sim, npc, 38759);
        }
        if (type == 13 || type == 14 || type == 15) {
            tr_tick_npc_t *n0 = npc_at(sim, tr_f32_to_i32(npc->ai[0]));
            tr_tick_npc_t *n1 = npc_at(sim, tr_f32_to_i32(npc->ai[1]));
            int n0_active = (n0 && n0->active) ? 1 : 0;
            int n1_active = (n1 && n1->active) ? 1 : 0;
            /* EoW segment liveness. NPC.cs 38770-38824. */
            if (!n1_active && !n0_active)
                return worm_die(sim, npc, 38771);
            if (type == 13 && !n0_active)
                return worm_die(sim, npc, 38780);
            if (type == 15 && !n1_active)
                return worm_die(sim, npc, 38789);
            if (type == 14 && (!n1_active || n1->ai_style != npc->ai_style)) {
                int rc3 = worm_retype(sim, npc, 13, 1);
                if (rc3 != TR_TICK_OK)
                    return rc3;
                type = 13;
            }
            if (type == 14 && (!n0_active || n0->ai_style != npc->ai_style)) {
                int rc3 = worm_retype(sim, npc, 15, 0);
                if (rc3 != TR_TICK_OK)
                    return rc3;
                type = 15;
            }
        }
    }

    w = sim->ck ? &sim->ck->world : NULL;
    num44 = tr_f32_to_i32(npc->position.x / 16.0f) - 1;
    num45 = tr_f32_to_i32((npc->position.x + (float)npc->width) / 16.0f) + 2;
    num46 = tr_f32_to_i32(npc->position.y / 16.0f) - 1;
    num47 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f) + 2;
    if (num44 < 0)
        num44 = 0;
    if (num45 > sim->world.max_tiles_x)
        num45 = sim->world.max_tiles_x;
    if (num46 < 0)
        num46 = 0;
    if (num47 > sim->world.max_tiles_y)
        num47 = sim->world.max_tiles_y;

    flag2 = 0;
    if (type >= 87 && type <= 92)
        flag2 = 1;
    if (type >= 454 && type <= 459)
        flag2 = 1;
    if (type >= 621 && type <= 623)
        flag2 = 1;
    if (type >= 412 && type <= 414)
        flag2 = 1;
    if (type == 402)
        flag2 = 1;

    if (!flag2) {
        for (tx = num44; tx < num45; tx++) {
            for (ty = num46; ty < num47; ty++) {
                int nact;
                int32_t tt;
                int solid;
                int solid_top;
                float vx;
                float vy;

                if (!tile_in(w, tx, ty))
                    continue;
                nact = tile_nactive(w, tx, ty);
                tt = (int32_t)tile_type_at(w, tx, ty);
                solid = tile_solid(sim, tt);
                solid_top = tile_solid_top(sim, tt);
                if ((!nact || (!solid && (!solid_top || tile_frame_y(w, tx, ty) != 0)))
                    && tile_liquid(w, tx, ty) <= 64)
                    continue;
                vx = (float)(tx * 16);
                vy = (float)(ty * 16);
                if (npc->position.x + (float)npc->width > vx
                    && npc->position.x < vx + 16.0f
                    && npc->position.y + (float)npc->height > vy
                    && npc->position.y < vy + 16.0f) {
                    flag2 = 1;
                    /* Next(100) always runs on overlap. KillTile(fail,
                     * effectOnly) still rolls genRand for its culled dust.
                     * NPC.cs 38874-38875. */
                    if (tr_rng_next_max(&sim->main_rand, 100, 38874u) == 0
                        && type != 117 && nact && solid) {
                        int rc2 = tr_tick_kill_tile_effect_only(sim, tx, ty);
                        if (rc2 != TR_TICK_OK)
                            return rc2;
                    }
                }
            }
        }
    }

    if (!flag2 && far_from_player_head(type)) {
        int32_t rx = tr_f32_to_i32(npc->position.x);
        int32_t ry = tr_f32_to_i32(npc->position.y);
        int32_t num50 = 1000;
        int flag3 = 1;
        int32_t pi;
        int32_t npl;

        npl = sim->player_count;
        if (npl > TR_TICK_SIM_PLAYER_CAP)
            npl = TR_TICK_SIM_PLAYER_CAP;
        for (pi = 0; pi < npl && pi < 255; pi++) {
            tr_tick_player_t *p2 = &sim->players[pi];
            int32_t p2x;
            int32_t p2y;
            if (!p2->active)
                continue;
            p2x = tr_f32_to_i32(p2->position.x) - num50;
            p2y = tr_f32_to_i32(p2->position.y) - num50;
            if (rx < p2x + num50 * 2 && p2x < rx + npc->width
                && ry < p2y + num50 * 2 && p2y < ry + npc->height) {
                flag3 = 0;
                break;
            }
        }
        if (flag3)
            flag2 = 1;
    }

    if ((type >= 87 && type <= 92) || (type >= 454 && type <= 459)
        || (type >= 621 && type <= 623)) {
        if (npc->velocity.x < 0.0f)
            npc->sprite_direction = 1;
        else if (npc->velocity.x > 0.0f)
            npc->sprite_direction = -1;
    }
    if (type == 414) {
        /* Crawltipede tail. NPC.cs 38906-38922 (critters lane). */
        if (npc->just_hit)
            npc->local_ai[3] = 3.0f;
        if (npc->local_ai[2] > 0.0f) {
            npc->local_ai[2] -= 16.0f;
            if (npc->local_ai[2] == 0.0f)
                npc->local_ai[2] = -128.0f;
        } else if (npc->local_ai[2] < 0.0f) {
            npc->local_ai[2] += 16.0f;
        } else if (npc->local_ai[3] > 0.0f) {
            npc->local_ai[2] = 128.0f;
            npc->local_ai[3] -= 1.0f;
        }
    }
    if (type == 412) {
        rc = worm_412_dust(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    num52 = 8.0f;
    num53 = 0.07f;
    if (type == 95) {
        num52 = 5.5f;
        num53 = 0.045f;
    }
    if (type == 10) {
        num52 = 6.0f;
        num53 = 0.05f;
    }
    if (type == 513) {
        num52 = 7.0f;
        num53 = 0.1f;
    }
    if (type == 7) {
        num52 = 9.0f;
        num53 = 0.1f;
    }
    if (type == 13) {
        /* NPC.cs 38965-38977. Overlap: style-6 lane owns this speed table. */
        num52 = 10.0f;
        num53 = 0.07f;
        if (tr_npc_expert_mode(sim)) {
            num52 = 12.0f;
            num53 = 0.15f;
        }
        if (sim->world.get_good_world) {
            num52 += 4.0f;
            num53 += 0.05f;
        }
    }
    if (type == 510) {
        /* NPC.cs 38979-38988: Player.ZoneSandstorm is zone3[7] (Player.cs 2570). */
        if (!pl->dead && (pl->zone3.value & (uint8_t)(1u << 7)) != 0) {
            num52 = 16.0f;
            num53 = 0.35f;
        } else {
            num52 = 10.0f;
            num53 = 0.25f;
        }
    }
    if (type == 87) {
        num52 = 11.0f;
        num53 = 0.25f;
    }
    if (type == 621) {
        num52 = 15.0f;
        num53 = 0.45f;
    }
    if (type == 375) {
        num52 = 6.0f;
        num53 = 0.15f;
    }
    if (type == 454) {
        num52 = 20.0f;
        num53 = 0.55f;
    }
    if (type == 402) {
        num52 = 9.0f;
        num53 = 0.3f;
    }
    if (type == 117 && sim->world.wof_npc_index >= 0) {
        /* Leech speeds up as the Wall of Flesh weakens. NPC.cs 39015-39031. */
        const tr_tick_npc_t *wof = &sim->npcs[sim->world.wof_npc_index];
        float num54 = (float)wof->life / (float)wof->life_max;

        if ((double)num54 < 0.5) {
            num52 += 1.0f;
            num53 += 0.1f;
        }
        if ((double)num54 < 0.25) {
            num52 += 1.0f;
            num53 += 0.1f;
        }
        if ((double)num54 < 0.1) {
            num52 += 2.0f;
            num53 += 0.1f;
        }
    }
    if (type == 39) {
        num52 = 9.0f;
        num53 = 0.1f;
        if (sim->world.get_good_world) {
            num52 = 10.0f; /* NPC.cs 39036-39039. */
            num53 = 0.12f;
        }
    }

    vector5.x = npc->position.x + (float)npc->width * 0.5f;
    vector5.y = npc->position.y + (float)npc->height * 0.5f;
    num55 = pl->position.x + (float)(pl->width / 2);
    num56 = pl->position.y + (float)(pl->height / 2);
    if (type == 412) {
        /* Crawltipede targeting. NPC.cs 39045-39121 (critters lane). */
        int32_t num57 = -1, num58, num59, x, y, k;
        float pcx = pl->position.x + (float)(pl->width / 2), pcy = pl->position.y + (float)(pl->height / 2);
        float cx = npc->position.x + (float)(npc->width / 2), cy = npc->position.y + (float)(npc->height / 2);
        float num63, num64, num65;
        num52 = 10.0f;
        num53 = 0.3f;
        num58 = (int32_t)(pcx / 16.0f);
        num59 = (int32_t)(pcy / 16.0f);
        for (x = num58 - 2; x <= num58 + 2; x++) {
            for (y = num59; y <= num59 + 15; y++) {
                if (solid_tile2(sim, x, y)) {
                    num57 = y;
                    break;
                }
            }
            if (num57 > 0)
                break;
        }
        if (num57 > 0) {
            float num62;
            num57 *= 16;
            num62 = (float)(num57 - 800);
            if (pl->position.y > num62) {
                num56 = num62;
                if (fabsf(cx - pcx) < 500.0f)
                    num55 = !(npc->velocity.x > 0.0f) ? pcx - 600.0f : pcx + 600.0f;
            }
        } else {
            num52 = 14.0f;
            num53 = 0.5f;
        }
        num63 = num52 * 1.3f;
        num64 = num52 * 0.7f;
        num65 = (float)sqrt((double)(npc->velocity.x * npc->velocity.x
                                     + npc->velocity.y * npc->velocity.y));
        if (num65 > 0.0f && (num65 > num63 || num65 < num64)) {
            float inv = 1.0f / num65, m = num65 > num63 ? num63 : num64;
            npc->velocity.x = npc->velocity.x * inv * m;
            npc->velocity.y = npc->velocity.y * inv * m;
        }
        for (k = 0; k < 200 && k < sim->npc_count; k++) {
            tr_tick_npc_t *o = &sim->npcs[k];
            float vx, vy, len, lim = num57 > 0 ? 400.0f : 60.0f, push = num57 > 0 ? 1000.0f : 200.0f;
            if (!o->active || o->type != type || k == npc->who_am_i)
                continue;
            vx = o->position.x + (float)(o->width / 2) - cx;
            vy = o->position.y + (float)(o->height / 2) - cy;
            len = (float)sqrt((double)(vx * vx + vy * vy));
            if (len < lim) {
                float inv = 1.0f / len;
                num55 -= vx * inv * push;
                num56 -= vy * inv * push;
            }
        }
    }

    num55 = (float)(tr_f32_to_i32(num55 / 16.0f) * 16);
    num56 = (float)(tr_f32_to_i32(num56 / 16.0f) * 16);
    vector5.x = (float)(tr_f32_to_i32(vector5.x / 16.0f) * 16);
    vector5.y = (float)(tr_f32_to_i32(vector5.y / 16.0f) * 16);
    num55 -= vector5.x;
    num56 -= vector5.y;
    if (type == 375) {
        num55 *= -1.0f;
        num56 *= -1.0f;
    }
    num68 = (float)sqrt((double)(num55 * num55 + num56 * num56));

    if (npc->ai[1] > 0.0f && npc->ai[1] < (float)TR_TICK_CS_MAX_NPCS + 1.0f) {
        int32_t pi = tr_f32_to_i32(npc->ai[1]);
        tr_tick_npc_t *parent = npc_at(sim, pi);
        int32_t num69;
        if (parent) {
            vector5.x = npc->position.x + (float)npc->width * 0.5f;
            vector5.y = npc->position.y + (float)npc->height * 0.5f;
            num55 = parent->position.x + (float)(parent->width / 2) - vector5.x;
            num56 = parent->position.y + (float)(parent->height / 2) - vector5.y;
        }
        npc->rotation = (float)atan2((double)num56, (double)num55) + 1.57f;
        num68 = (float)sqrt((double)(num55 * num55 + num56 * num56));
        num69 = npc->width;
        if (type >= 87 && type <= 92)
            num69 = 42;
        if (type >= 454 && type <= 459)
            num69 = 36;
        if (type >= 13 && type <= 15)
            num69 = (int32_t)((float)num69 * npc->scale);
        if (type >= 513 && type <= 515)
            num69 -= 6;
        if (type >= 412 && type <= 414)
            num69 += 6;
        if (type >= 621 && type <= 623)
            num69 = 24;
        if (sim->world.get_good_world && type >= 13 && type <= 15)
            num69 = 62;
        num68 = (num68 - (float)num69) / num68;
        num55 *= num68;
        num56 *= num68;
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->position.x += num55;
        npc->position.y += num56;
        if (type >= 87 && type <= 92) {
            if (num55 < 0.0f)
                npc->sprite_direction = 1;
            else if (num55 > 0.0f)
                npc->sprite_direction = -1;
        }
        if (type >= 454 && type <= 459) {
            if (num55 < 0.0f)
                npc->sprite_direction = 1;
            else if (num55 > 0.0f)
                npc->sprite_direction = -1;
        }
        if (type >= 621 && type <= 623) {
            if (num55 < 0.0f)
                npc->sprite_direction = 1;
            else if (num55 > 0.0f)
                npc->sprite_direction = -1;
        }
    } else {
        if (!flag2) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            if (type == 39 && npc->velocity.y < 0.0f)
                npc->velocity.y += 0.08f;
            else
                npc->velocity.y += 0.11f;
            if (npc->velocity.y > num52)
                npc->velocity.y = num52;
            if ((double)(fabsf(npc->velocity.x) + fabsf(npc->velocity.y))
                < (double)num52 * 0.4) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x -= num53 * 1.1f;
                else
                    npc->velocity.x += num53 * 1.1f;
            } else if (npc->velocity.y == num52) {
                if (npc->velocity.x < num55)
                    npc->velocity.x += num53;
                else if (npc->velocity.x > num55)
                    npc->velocity.x -= num53;
            } else if (npc->velocity.y > 4.0f) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x += num53 * 0.9f;
                else
                    npc->velocity.x -= num53 * 0.9f;
            }
        } else {
            if (type != 621 && type != 87 && type != 117 && type != 454
                && type != 412 && npc->sound_delay == 0) {
                float num70 = num68 / 40.0f;
                if (num70 < 10.0f)
                    num70 = 10.0f;
                if (num70 > 20.0f)
                    num70 = 20.0f;
                npc->sound_delay = tr_f32_to_i32(num70);
                /* SoundEngine.PlaySound skipped under dedServ. NPC.cs 39231. */
            }
            num68 = (float)sqrt((double)(num55 * num55 + num56 * num56));
            {
                float num71 = fabsf(num55);
                float num72 = fabsf(num56);
                float num73 = num52 / num68;
                int flag4 = 0;
                int flag6 = 0;

                num55 *= num73;
                num56 *= num73;
                if ((type == 7 || type == 13)
                    && ((!zone_corrupt(pl) && !zone_crimson(pl)) || pl->dead))
                    flag4 = 1;
                if ((type == 513 && (double)pl->position.y < sim->world.world_surface * 16.0
                     && 0) || pl->dead)
                    flag4 = 1;
                if ((type == 510 && (double)pl->position.y < sim->world.world_surface * 16.0
                     && 0) || pl->dead)
                    flag4 = 1;
                /* Type 513/510 sandstorm/desert checks are unreached here. */

                if (flag4) {
                    int flag5 = 1;
                    int32_t pi;
                    int32_t npl = sim->player_count;
                    if (npl > TR_TICK_SIM_PLAYER_CAP)
                        npl = TR_TICK_SIM_PLAYER_CAP;
                    for (pi = 0; pi < npl && pi < 255; pi++) {
                        tr_tick_player_t *p2 = &sim->players[pi];
                        if (p2->active && !p2->dead && zone_corrupt(p2))
                            flag5 = 0;
                    }
                    if (flag5) {
                        if (sim->world.net_mode != 1
                            && (double)(npc->position.y / 16.0f)
                                > (sim->world.rock_layer
                                   + (double)sim->world.max_tiles_y)
                                    / 2.0) {
                            int32_t num75;
                            npc->active = 0;
                            num75 = tr_f32_to_i32(npc->ai[0]);
                            while (num75 > 0 && num75 < 200) {
                                tr_tick_npc_t *seg = npc_at(sim, num75);
                                int32_t num76;
                                if (!seg || !seg->active || seg->ai_style != npc->ai_style)
                                    break;
                                num76 = tr_f32_to_i32(seg->ai[0]);
                                seg->active = 0;
                                npc->life = 0;
                                num75 = num76;
                            }
                        }
                        num55 = 0.0f;
                        num56 = num52;
                    }
                }

                if (type == 87) {
                    /* Wyvern dive and climb. NPC.cs 39280-39299 (critters lane). */
                    const tr_tick_player_t *tp = player_at(sim, npc->target);
                    if (!tp)
                        return fail_line(sim, 39287);
                    if (((npc->velocity.x > 0.0f && num55 < 0.0f)
                         || (npc->velocity.x < 0.0f && num55 > 0.0f)
                         || (npc->velocity.y > 0.0f && num56 < 0.0f)
                         || (npc->velocity.y < 0.0f && num56 > 0.0f))
                        && fabsf(npc->velocity.x) + fabsf(npc->velocity.y) > num53 / 2.0f
                        && num68 < 300.0f) {
                        flag6 = 1;
                        if (fabsf(npc->velocity.x) + fabsf(npc->velocity.y) < num52) {
                            npc->velocity.x *= 1.1f;
                            npc->velocity.y *= 1.1f;
                        }
                    }
                    if (npc->position.y > tp->position.y
                        || (double)(tp->position.y / 16.0f) > sim->world.world_surface
                        || tp->dead) {
                        flag6 = 1;
                        if (fabsf(npc->velocity.x) < num52 / 2.0f) {
                            if (npc->velocity.x == 0.0f)
                                npc->velocity.x -= (float)npc->direction;
                            npc->velocity.x *= 1.1f;
                        } else if (npc->velocity.y > 0.0f - num52) {
                            npc->velocity.y -= num53;
                        }
                    }
                }
                if (type == 454 || type == 621) {
                    /* Phantasm Dragon / Blood Eel dive. NPC.cs 39302-39323. */
                    const tr_tick_player_t *tp = player_at(sim, npc->target);
                    float num77 = type == 621 ? 120.0f : 300.0f;

                    if (!tp)
                        return fail_line(sim, 39313);
                    if (((npc->velocity.x > 0.0f && num55 < 0.0f)
                         || (npc->velocity.x < 0.0f && num55 > 0.0f)
                         || (npc->velocity.y > 0.0f && num56 < 0.0f)
                         || (npc->velocity.y < 0.0f && num56 > 0.0f))
                        && fabsf(npc->velocity.x) + fabsf(npc->velocity.y) > num53 / 2.0f
                        && num68 < num77) {
                        flag6 = 1;
                        if (fabsf(npc->velocity.x) + fabsf(npc->velocity.y) < num52) {
                            npc->velocity.x *= 1.1f;
                            npc->velocity.y *= 1.1f;
                        }
                    }
                    if (npc->position.y > tp->position.y || tp->dead) {
                        flag6 = 1;
                        if (fabsf(npc->velocity.x) < num52 / 2.0f) {
                            if (npc->velocity.x == 0.0f)
                                npc->velocity.x -= (float)npc->direction;
                            npc->velocity.x *= 1.1f;
                        } else if (npc->velocity.y > 0.0f - num52) {
                            npc->velocity.y -= num53;
                        }
                    }
                }

                if (!flag6) {
                    if ((npc->velocity.x > 0.0f && num55 > 0.0f)
                        || (npc->velocity.x < 0.0f && num55 < 0.0f)
                        || (npc->velocity.y > 0.0f && num56 > 0.0f)
                        || (npc->velocity.y < 0.0f && num56 < 0.0f)) {
                        if (npc->velocity.x < num55)
                            npc->velocity.x += num53;
                        else if (npc->velocity.x > num55)
                            npc->velocity.x -= num53;
                        if (npc->velocity.y < num56)
                            npc->velocity.y += num53;
                        else if (npc->velocity.y > num56)
                            npc->velocity.y -= num53;
                        if ((double)fabsf(num56) < (double)num52 * 0.2
                            && ((npc->velocity.x > 0.0f && num55 < 0.0f)
                                || (npc->velocity.x < 0.0f && num55 > 0.0f))) {
                            if (npc->velocity.y > 0.0f)
                                npc->velocity.y += num53 * 2.0f;
                            else
                                npc->velocity.y -= num53 * 2.0f;
                        }
                        if ((double)fabsf(num55) < (double)num52 * 0.2
                            && ((npc->velocity.y > 0.0f && num56 < 0.0f)
                                || (npc->velocity.y < 0.0f && num56 > 0.0f))) {
                            if (npc->velocity.x > 0.0f)
                                npc->velocity.x += num53 * 2.0f;
                            else
                                npc->velocity.x -= num53 * 2.0f;
                        }
                    } else if (num71 > num72) {
                        if (npc->velocity.x < num55)
                            npc->velocity.x += num53 * 1.1f;
                        else if (npc->velocity.x > num55)
                            npc->velocity.x -= num53 * 1.1f;
                        if ((double)(fabsf(npc->velocity.x) + fabsf(npc->velocity.y))
                            < (double)num52 * 0.5) {
                            if (npc->velocity.y > 0.0f)
                                npc->velocity.y += num53;
                            else
                                npc->velocity.y -= num53;
                        }
                    } else {
                        if (npc->velocity.y < num56)
                            npc->velocity.y += num53 * 1.1f;
                        else if (npc->velocity.y > num56)
                            npc->velocity.y -= num53 * 1.1f;
                        if ((double)(fabsf(npc->velocity.x) + fabsf(npc->velocity.y))
                            < (double)num52 * 0.5) {
                            if (npc->velocity.x > 0.0f)
                                npc->velocity.x += num53;
                            else
                                npc->velocity.x -= num53;
                        }
                    }
                }
            }
        }
        npc->rotation = (float)atan2((double)npc->velocity.y, (double)npc->velocity.x)
            + 1.57f;
        if (netupdate_head(type)) {
            if (flag2) {
                if (npc->local_ai[0] != 1.0f)
                    npc->net_update = 1;
                npc->local_ai[0] = 1.0f;
            } else {
                if (npc->local_ai[0] != 0.0f)
                    npc->net_update = 1;
                npc->local_ai[0] = 0.0f;
            }
            if (((npc->velocity.x > 0.0f && npc->old_velocity.x < 0.0f)
                 || (npc->velocity.x < 0.0f && npc->old_velocity.x > 0.0f)
                 || (npc->velocity.y > 0.0f && npc->old_velocity.y < 0.0f)
                 || (npc->velocity.y < 0.0f && npc->old_velocity.y > 0.0f))
                && !npc->just_hit)
                npc->net_update = 1;
        }
        if (type == 454) {
            /* Phantasm Dragon mouth frames. NPC.cs 39401-39418. */
            const tr_tick_player_t *tp = player_at(sim, npc->target);
            const float pi = 3.14159274f, two_pi = 6.28318548f;
            float pcx, pcy, cx, cy, dx, dy, inv, num78, cur, tgt, vrot;
            int32_t num79 = 0;

            if (!tp)
                return fail_line(sim, 39402);
            pcx = tp->position.x + (float)(tp->width / 2);
            pcy = tp->position.y + (float)(tp->height / 2);
            cx = npc->position.x + (float)(npc->width / 2);
            cy = npc->position.y + (float)(npc->height / 2);
            dx = pcx - cx;
            dy = pcy - cy;
            num78 = (float)sqrt((double)(dx * dx + dy * dy));
            inv = 1.0f / num78;
            dx *= inv;
            dy *= inv;
            vrot = (float)atan2((double)npc->velocity.y, (double)npc->velocity.x);
            /* Utils.AngleTowards(cur, target, pi / 2). Utils.cs 1162-1176. */
            cur = wrap_angle6((float)atan2((double)dy, (double)dx));
            tgt = wrap_angle6(vrot);
            if (cur < tgt) {
                if (tgt - cur > pi)
                    cur += two_pi;
            } else if (cur - tgt > pi) {
                cur -= two_pi;
            }
            {
                float d = tgt - cur, m = pi / 2.0f;

                cur += d > m ? m : d < -m ? -m : d;
            }
            if (wrap_angle6(cur) == vrot && num78 < 350.0f)
                num79 = 4;
            if ((double)num79 > npc->frame_counter)
                npc->frame_counter += 1.0;
            if ((double)num79 < npc->frame_counter)
                npc->frame_counter -= 1.0;
            if (npc->frame_counter < 0.0)
                npc->frame_counter = 0.0;
            if (npc->frame_counter > 4.0)
                npc->frame_counter = 4.0;
        }
    }

    if (type < 13 || type > 15
        || (type != 13
            && (type == 13
                || npc_at(sim, tr_f32_to_i32(npc->ai[1])) == NULL
                || npc_at(sim, tr_f32_to_i32(npc->ai[1]))->alpha >= 85)))
        return TR_TICK_OK;
    /* NPC.cs 39424-39436. Fade-in dust; culled dusts write the dummy slot. */
    if (npc->alpha > 0 && npc->life > 0) {
        int k;
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                 npc->height, 14, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    {
        float dx = npc->position.x - npc->old_position.x;
        float dy = npc->position.y - npc->old_position.y;
        if (sqrtf(dx * dx + dy * dy) > 2.0f) {
            npc->alpha -= 42;
            if (npc->alpha < 0)
                npc->alpha = 0;
        }
    }
    return TR_TICK_OK;
}
