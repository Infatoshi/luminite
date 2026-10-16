/* Exact port of the inline aiStyle 83 body (lunatic devotee / tablet).
 * Oracle: NPC.cs 28371-28520. Census ai_styles.json style=83.
 * Types 437 Mysterious Tablet and 438 Lunatic Devotee. Unknown types
 * fail closed. FindFrame: NPC.cs 54707-54732. Lighting.AddLight is
 * presentation and has no RNG. CultistRitual.CheckFloor is
 * CultistRitual.cs 74-100. HitEffect death burst / NewProjectile 526
 * and Lunatic Cultist spawn stay fail-closed until a fixture reaches
 * them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/light.h"
#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style83_types[] = {
    437, 438
};

int tr_npc_style83_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style83_types) / sizeof(k_style83_types[0]); i++) {
        if (k_style83_types[i] == type)
            return 1;
    }
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static int32_t to_tile(float v)
{
    /* Vector2.ToTileCoordinates. Utils.cs: (int)vec.X >> 4. */
    return tr_f32_to_i32(v) >> 4;
}

static int32_t math_sign_f(float v)
{
    /* System.Math.Sign(float). */
    if (v > 0.0f)
        return 1;
    if (v < 0.0f)
        return -1;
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

static int worldgen_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. OOB/null catch is false. */
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;
    size_t id;

    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)w->tile_type[id];
    if (type < 0 || type >= 699)
        return -1;
    if (!sim->world.tile_solid[type])
        return 0;
    if (sim->world.tile_solid_top[type])
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static int tile_is_platform(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Framing.GetTileSafely then TileID.Sets.Platforms[type]. CultistRitual.cs 86.
     * OOB is an empty tile (type 0). Framing.cs 411-422. */
    const tr_world_t *w;
    int32_t type;
    size_t id;

    w = &sim->ck->world;
    if (!tr_worldgen_in_world(x, y, 0, sim->world.max_tiles_x, sim->world.max_tiles_y))
        return 0;
    if (!tile_in_world(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    type = (int32_t)w->tile_type[id];
    if (type < 0 || type >= 699)
        return -1;
    (void)sim;
    return tr_tile_sets_platforms(type) ? 1 : 0;
}

static int collision_solid_tiles(tr_tick_sim_t *sim, int32_t x0, int32_t x1,
                                 int32_t y0, int32_t y1, int *out)
{
    /* Collision.SolidTiles. Collision.cs 2472-2496. */
    tr_collision_query_t cq;
    int rc;

    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    rc = tr_collision_solid_tiles(&cq, x0, x1, y0, y1, out);
    if (rc != TR_CQ_OK)
        return -1;
    return 0;
}

static int cultist_check_floor_at(tr_tick_sim_t *sim, float cx, float cy,
                                  int32_t spawn_x[4], int32_t spawn_y[4])
{
    /* CultistRitual.CheckFloor. CultistRitual.cs 74-100. */
    int32_t point_x;
    int32_t point_y;
    int32_t i;
    int32_t n = 0;

    point_x = to_tile(cx);
    point_y = to_tile(cy);
    for (i = -5; i <= 5; i += 2) {
        int32_t j;
        if (i == -1 || i == 1)
            continue;
        for (j = -5; j < 12; j++) {
            int32_t num2 = point_x + i * 2;
            int32_t num3 = point_y + j;
            int solid;
            int platform;
            int blocked;
            int alt_a;
            int alt_b;
            int alt_c;

            solid = worldgen_solid_tile(sim, num2, num3);
            if (solid < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented SolidTile type CultistRitual.cs 86");
            platform = tile_is_platform(sim, num2, num3);
            if (platform < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Platforms type CultistRitual.cs 86");
            if (!solid && !platform)
                continue;
            if (collision_solid_tiles(sim, num2 - 1, num2 + 1, num3 - 3, num3 - 1,
                                      &blocked) < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "SolidTiles CheckFloor CultistRitual.cs 86");
            if (blocked) {
                if (collision_solid_tiles(sim, num2, num2, num3 - 3, num3 - 1,
                                          &alt_a) < 0
                    || collision_solid_tiles(sim, num2 + 1, num2 + 1, num3 - 3,
                                             num3 - 2, &alt_b) < 0
                    || collision_solid_tiles(sim, num2 - 1, num2 - 1, num3 - 3,
                                             num3 - 2, &alt_c) < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "SolidTiles alt CheckFloor CultistRitual.cs 86");
                if (alt_a || alt_b || alt_c)
                    continue;
            }
            if (n >= 4)
                break;
            spawn_x[n] = num2;
            spawn_y[n] = num3;
            n++;
            break;
        }
    }
    return n == 4 ? 1 : 0;
}

static int cultist_check_floor(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                               int32_t spawn_x[4], int32_t spawn_y[4])
{
    return cultist_check_floor_at(sim, npc_center_x(npc), npc_center_y(npc), spawn_x, spawn_y);
}

int tr_npc_cultist_check_floor_at(tr_tick_sim_t *sim, float cx, float cy, int *ok)
{
    int32_t sx[4], sy[4];
    /* 0 or 1, else the sim already failed with that error code. */
    int r = cultist_check_floor_at(sim, cx, cy, sx, sy);
    if (r != 0 && r != 1)
        return r;
    *ok = r;
    return TR_TICK_OK;
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP || i >= sim->npc_count)
        return NULL;
    return &sim->npcs[i];
}

static int hit_effect_style83(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t type_line)
{
    /* VanillaHitEffect. NPC.cs 66064. HitEffect() is dmg=10, instantKill false.
     * Type 437 has no default body (instantKill gore is NPC.cs 66978).
     * Type 438 death dust/gore is NPC.cs 68227. */
    if (!npc->active)
        return TR_TICK_OK;
    if (npc->town_npc && npc->life <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented townNPC HitEffect NPC.cs 66069");
    if (npc->daybreak && npc->life <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect daybreak NPC.cs 66142");
    (void)type_line;
    if (npc->type == 438)
        return tr_npc_combat_hit_effect(sim, npc);
    return TR_TICK_OK;
}

static int spawn_ritual_npcs(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                             const int32_t spawn_x[4], const int32_t spawn_y[4])
{
    /* NPC.cs 28385-28402. */
    int32_t num1333 = 0;
    int32_t num1334 = 1;
    int32_t num1335;
    int rc;

    for (num1335 = 0; num1335 < 4; num1335++) {
        int flag81 = (num1335 == 1 || num1335 == 2);
        int32_t num1336 = flag81 ? 438 : 379;
        int32_t num1337;
        tr_tick_npc_t *child;
        int32_t nx = spawn_x[num1335] * 16 + 8;
        int32_t ny = spawn_y[num1335] * 16 - 48;

        rc = tr_npc_new(sim, nx, ny, num1336, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                        &num1337);
        if (rc != TR_TICK_OK)
            return rc;
        if (num1337 < 0 || num1337 >= 200 || num1337 >= TR_TICK_SIM_NPC_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_83 NewNPC slot %d NPC.cs 28391",
                                    (int)num1337);
        child = npc_at(sim, num1337);
        if (!child)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_83 NewNPC child NPC.cs 28391");
        if (flag81) {
            npc->local_ai[num1334] = (float)(num1337 + 1);
            num1334++;
        } else {
            npc->ai[num1333] = (float)(num1337 + 1);
            num1333++;
        }
        child->ai[3] = -(float)(npc->who_am_i + 1);
        child->net_update = 1;
    }
    return TR_TICK_OK;
}

static int ritual_npcs_alive(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, int *alive)
{
    /* NPC.cs 28418-28424. */
    int32_t num1339;
    int flag82 = 1;

    for (num1339 = 0; num1339 < 2; num1339++) {
        int32_t devotee_i = tr_f32_to_i32(npc->local_ai[num1339 + 1]) - 1;
        int32_t archer_i = tr_f32_to_i32(npc->ai[num1339]) - 1;
        tr_tick_npc_t *devotee;
        tr_tick_npc_t *archer;

        devotee = npc_at(sim, devotee_i);
        archer = npc_at(sim, archer_i);
        if (!devotee || !archer)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented ritual NPC index NPC.cs 28419");
        if (devotee->active && devotee->type == 438)
            flag82 = 0;
        if (archer->active && archer->type == 379)
            flag82 = 0;
    }
    *alive = flag82 ? 0 : 1;
    return TR_TICK_OK;
}

/* Tablet sparks (526) toward a point. ai = the target point. */
static int tablet_spark(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float rad, int up,
                        float tx, float ty, int use_target, uint32_t site)
{
    float num = 3.0f + (float)tr_rng_next_double(&sim->main_rand, site) * 6.0f;
    double a = tr_rng_next_double(&sim->main_rand, site) * 6.2831854820251465;
    double b = tr_rng_next_double(&sim->main_rand, site) * 6.2831854820251465;
    float c = (float)cos(a - b), sn = (float)sin(a - b);
    float ux = 0.0f + (0.0f * c - 1.0f * sn), uy = 0.0f + (0.0f * sn + 1.0f * c);
    float cx = npc_center_x(npc) + ux * rad, cy = npc_center_y(npc) + uy * rad;
    int32_t slot = -1;
    int rc;
    if (!use_target) {
        float m = (float)tr_rng_next_double(&sim->main_rand, site) * 45.0f + 45.0f;
        tx = npc_center_x(npc) + ux * m + 0.0f * 20.0f;
        ty = npc_center_y(npc) + uy * m + 1.0f * 20.0f;
    }
    rc = tr_projectile_new(sim, cx, cy, ux * num, up ? -20.0f : uy * num, 526, 0, 0.0f,
                           sim->world.my_player, tx, ty, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_projectile_from_npc(sim, npc, slot);
}

int tr_npc_ai_style_083(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_83 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_83 has no checkpoint");
    if (!tr_npc_style83_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=83 NPC.cs 28371",
                                (int)npc->type);

    if (npc->type == 437) {
        if (npc->local_ai[3] == 0.0f && sim->world.net_mode != 1) {
            int32_t spawn_x[4];
            int32_t spawn_y[4];
            int floor_ok;

            npc->local_ai[3] = 1.0f;
            npc->net_update = 1;
            floor_ok = cultist_check_floor(sim, npc, spawn_x, spawn_y);
            if (floor_ok != 0 && floor_ok != 1)
                return floor_ok;
            if (!floor_ok) {
                npc->life = 0;
                rc = hit_effect_style83(sim, npc, 28380);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->active = 0;
                return TR_TICK_OK;
            }
            rc = spawn_ritual_npcs(sim, npc, spawn_x, spawn_y);
            if (rc != TR_TICK_OK)
                return rc;
        }

        if (npc->local_ai[0] == 1.0f && sim->world.net_mode != 1) {
            /* Wake the ritual group. NPC.cs 28405-28415 (critters lane). */
            int32_t k;
            npc->local_ai[0] = 2.0f;
            for (k = 0; k < 2; k++) {
                tr_tick_npc_t *dv = npc_at(sim, tr_f32_to_i32(npc->local_ai[k + 1]) - 1);
                tr_tick_npc_t *ar = npc_at(sim, tr_f32_to_i32(npc->ai[k]) - 1);
                if (!dv || !ar)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented ritual NPC index NPC.cs 28408");
                dv->ai[1] = 1.0f;
                dv->net_update = 1;
                ar->ai[3] = 0.0f;
                rc = tr_npc_target_closest(sim, ar, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                ar->net_update = 1;
            }
        }

        if (npc->ai[0] != -1.0f && sim->world.net_mode != 1) {
            int alive = 0;
            rc = ritual_npcs_alive(sim, npc, &alive);
            if (rc != TR_TICK_OK)
                return rc;
            if (!alive) {
                /* The Lunatic Cultist rises. NPC.cs 28426-28452 (critters lane). */
                int32_t num1340, num1341 = 0, num1342, slot = -1;
                npc->ai[0] = -1.0f;
                npc->ai[1] = 0.0f;
                npc->ai[3] = 0.0f;
                num1340 = (int32_t)npc_center_x(npc) / 16
                    + 11 * (tr_rng_next_max(&sim->main_rand, 2, 28430u) == 0 ? 1 : -1);
                for (num1342 = -5; num1342 < 12; num1342++) {
                    int32_t num1344 = (int32_t)npc_center_y(npc) / 16 + num1342;
                    int solid = 0;
                    if (worldgen_solid_tile(sim, num1340, num1344)) {
                        rc = collision_solid_tiles(sim, num1340 - 1, num1340 + 1, num1344 - 3,
                                                   num1344 - 1, &solid);
                        if (rc != TR_TICK_OK)
                            return rc;
                        if (!solid) {
                            num1341 = num1344;
                            break;
                        }
                    }
                    if (num1342 == 11)
                        num1341 = num1344;
                }
                rc = tr_npc_new(sim, num1340 * 16 + 10, num1341 * 16 - 2, 439, 0, 0.0f, 0.0f, 0.0f,
                                0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot < 0 || slot >= 200)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                            "AI_83 NewNPC 439 slot NPC.cs 28444");
                sim->npcs[slot].direction = math_sign_f(npc_center_x(npc)
                                                        - (float)(num1340 * 16) - 10.0f);
                sim->npcs[slot].sprite_direction = sim->npcs[slot].direction;
                npc->ai[2] = (float)slot;
                npc->net_update = 1;
                sim->world.cultist_ritual_delay = 43200.0;
            }
        }

        if (npc->ai[0] == -1.0f) {
            npc->ai[3] += 1.0f;
            tr_tick_npc_t *boss = npc_at(sim, (int32_t)npc->ai[2]);
            if (!boss)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_83 cultist index NPC.cs 28465");
            if (npc->ai[3] > 300.0f) {
                /* Tablet shatters. NPC.cs 28453-28477 (critters lane). */
                int32_t k;
                float bx = npc_center_x(boss), by = npc_center_y(boss);
                npc->life = 0;
                rc = tr_npc_combat_hit_effect_dmg(sim, npc, 0, 9999.0);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->active = 0;
                for (k = 0; k < 6; k++) {
                    rc = tablet_spark(sim, npc, 30.0f, 0, bx, by, 1, 28464u);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                for (k = 0; k < 20; k++) {
                    if (tr_rng_next_max(&sim->main_rand, 2, 28469u) != 0) {
                        rc = tablet_spark(sim, npc, 30.0f, 1, 0.0f, 0.0f, 0, 28470u);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            } else if (fmodf(npc->ai[3], 10.0f) == 1.0f && npc->ai[3] > 120.0f
                       && sim->world.net_mode != 1) {
                rc = tablet_spark(sim, npc, 25.0f, 0, npc_center_x(boss), npc_center_y(boss), 1,
                                  28480u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    if (npc->type == 438) {
        int32_t num1351;
        int32_t num1352;
        tr_tick_npc_t *parent;

        npc->velocity.x *= 0.93f;
        if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
            npc->velocity.x = 0.0f;

        num1351 = tr_f32_to_i32(0.0f - npc->ai[3] - 1.0f);
        if (num1351 == -1) {
            npc->life = 0;
            rc = hit_effect_style83(sim, npc, 28497);
            if (rc != TR_TICK_OK)
                return rc;
            npc->active = 0;
            return TR_TICK_OK;
        }
        parent = npc_at(sim, num1351);
        if (!parent)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_83 devotee parent NPC.cs 28501");
        num1352 = math_sign_f(npc_center_x(parent) - npc_center_x(npc));
        if (num1352 != npc->direction) {
            npc->velocity.x = 0.0f;
            npc->direction = num1352;
            npc->sprite_direction = num1352;
            npc->net_update = 1;
        }
        if (npc->just_hit && sim->world.net_mode != 1 && parent->local_ai[0] == 0.0f)
            parent->local_ai[0] = 1.0f;
        npc->ai[0] += 1.0f;
        if (npc->ai[0] >= 300.0f) {
            npc->ai[0] = 0.0f;
            npc->net_update = 1;
        }
    }

    /* Lighting.AddLight. NPC.cs 28518-28519. */
    if (npc->type == 437)
        return tr_light_add_pos(sim, npc_center_x(npc), npc_center_y(npc), 0.8f, 0.75f, 0.55f);
    return TR_TICK_OK;
}

int tr_npc_find_frame_style83(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    type = npc->type;
    if (!tr_npc_style83_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-83 type NPC.cs 54707");
    }
    if (type == 437) {
        /* VanillaFindFrame type 437. NPC.cs 54707-54715. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 20.0)
            npc->frame_counter = 0.0;
        {
            int32_t num42 = tr_f64_to_i32(npc->frame_counter) % 20;
            num42 /= 5;
            npc->frame.y = num * num42;
        }
    } else {
        /* VanillaFindFrame type 438. NPC.cs 54717-54731. */
        npc->frame_counter += 1.0;
        if (npc->ai[1] == 1.0f)
            npc->frame_counter += 1.0;
        if (npc->frame_counter >= 49.0)
            npc->frame_counter = 0.0;
        {
            int32_t num235 = tr_f64_to_i32(npc->frame_counter) % 49;
            num235 /= 7;
            if (num235 >= 4)
                num235 = 6 - num235;
            npc->frame.y = num * num235;
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
