/* Exact port of NPC.AI_003_Fighters for type 3 (Zombie) and the default
 * walk/jump path other census style-3 types share. Unreached type-specific
 * branches stay fail-closed. Oracle: NPC.cs 42405-45796. */

#include "terraria/rotate.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/combat.h"

#include "terraria/npc/npc.h"
#include "terraria/world.h"
#include "terraria/light.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/collision_tile.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/collision_query.h"
#include "terraria/tick_worldgen.h"
#include "terraria/world/door.h"
#include "terraria/world/dust_update.h"

#include <math.h>
#include <string.h>

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_003_Fighters NPC.cs %d", line);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state) return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_actuated(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTUATED) != 0;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    return tile_active(w, x, y) && !tile_actuated(w, x, y);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->tile_type[tid(w, x, y)];
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (int)((w->state[tid(w, x, y)].bits & TR_STATE_SLOPE_MASK)
                 >> TR_STATE_SLOPE_SHIFT);
}

static int tile_top_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s = tile_slope(w, x, y);
    return s == 1 || s == 2;
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}

static int main_tile_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid_top[type] != 0;
}

static int nactive_solid(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int sol;
    const tr_world_t *w = &sim->ck->world;
    if (!tile_in(w, x, y) || !tile_nactive(w, x, y))
        return 0;
    sol = main_tile_solid(sim, (int32_t)tile_type_at(w, x, y));
    if (sol < 0)
        return -1;
    return sol;
}

static int is_it_day(const tr_tick_sim_t *sim)
{
    /* Main.IsItDay. Main.cs 54525. remixWorld is always night. */
    if (sim->world.remix_world)
        return 0;
    return sim->world.day_time ? 1 : 0;
}

static int bits_get(tr_tick_bits_byte_t b, int bit)
{
    return (b.value & (uint8_t)(1u << bit)) != 0;
}

static int zone_graveyard(const tr_tick_player_t *pl)
{
    /* Player.ZoneGraveyard is zone4 bit 6. Player.cs UpdateBiomes. */
    return bits_get(pl->zone4, 6);
}

static int expert_mode(const tr_tick_sim_t *sim);

static int32_t attack_damage_for_projectiles(tr_tick_sim_t *sim, float normal,
                                             float expert)
{
    /* NPC.GetAttackDamage_ForProjectiles. NPC.cs 1188-1195. */
    float amount = expert_mode(sim) ? 1.0f : 0.0f;

    return tr_f32_to_i32(normal + (expert - normal) * amount);
}
static void v2_normalize(float *x, float *y);
static int vx_grow(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done);
static int vx_chase(float cx, float cy, float speed, float rx, float ry, float rvx, float rvy,
                    float *ovx, float *ovy, float *otime);

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_bottom_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)npc->height;
}

static float pl_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float pl_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static int hitbox_intersects(const tr_tick_npc_t *npc, const tr_tick_player_t *pl)
{
    /* Entity.Hitbox is (int)position, width, height. Rectangle.Intersects. */
    int32_t ax = tr_f32_to_i32(npc->position.x);
    int32_t ay = tr_f32_to_i32(npc->position.y);
    int32_t bx = tr_f32_to_i32(pl->position.x);
    int32_t by = tr_f32_to_i32(pl->position.y);
    return bx < ax + npc->width && ax < bx + pl->width
        && by < ay + npc->height && ay < by + pl->height;
}

static int closed_door(const tr_world_t *w, int32_t x, int32_t y)
{
    /* TileLoader.IsClosedDoor: vanilla type 10. TileLoader.cs 435. */
    return tile_type_at(w, x, y) == 10;
}

static int flag8_false(int32_t type)
{
    /* NPC.cs 43414. Types that do not break doors. */
    if (type == 343 || type == 47 || type == 67 || type == 109 || type == 110
        || type == 111 || type == 120 || type == 163 || type == 164
        || type == 239 || type == 168 || type == 199 || type == 206
        || type == 214 || type == 215 || type == 216 || type == 217
        || type == 218 || type == 219 || type == 220 || type == 226
        || type == 243 || type == 251 || type == 257 || type == 258
        || type == 290 || type == 291 || type == 292 || type == 293
        || type == 305 || type == 306 || type == 307 || type == 308
        || type == 309 || type == 348 || type == 349 || type == 350
        || type == 351 || type == 379 || (type >= 430 && type <= 436)
        || type == 591 || type == 380 || type == 381 || type == 382
        || type == 383 || type == 386 || type == 391
        || (type >= 449 && type <= 452) || type == 466 || type == 464
        || type == 166 || type == 469 || type == 468 || type == 471
        || type == 470 || type == 480 || type == 481 || type == 482
        || type == 411 || type == 424 || type == 409
        || (type >= 494 && type <= 506) || type == 425 || type == 427
        || type == 426 || type == 428 || type == 580 || type == 508
        || type == 415 || type == 419 || type == 520
        || (type >= 524 && type <= 527) || type == 528 || type == 529
        || type == 530 || type == 532 || type == 582 || type == 624
        || type == 631)
        return 1;
    return 0;
}

static int busy_with_action(int32_t id)
{
    /* DespawnEncouragement_AIStyle3_Fighters_CanBeBusyWithAction. NPC.cs 45827. */
    if (id != 110 && id != 111 && id != 206 && id != 216 && id != 214
        && id != 215 && id != 291 && id != 292 && id != 293 && id != 350
        && id != 381 && id != 382 && id != 383 && id != 385 && id != 386
        && id != 389 && id != 391 && id != 469 && id != 166 && id != 466
        && id != 471 && id != 411 && id != 409 && id != 424 && id != 425
        && id != 426 && id != 415 && id != 419)
        return id == 520;
    return 1;
}

static int not_discouraged(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* DespawnEncouragement_AIStyle3_Fighters_NotDiscouraged. NPC.cs 45798. */
    int32_t id = npc->type;
    const tr_tick_player_t *pl;
    int grave = 0;

    pl = player_at(sim, npc->target);
    if (pl)
        grave = zone_graveyard(pl);

    if (!sim->world.eclipse && is_it_day(sim) && !npc->spawned_from_statue
        && !((double)npc->position.y > sim->world.world_surface * 16.0)
        && !grave
        && (!sim->world.snow_moon || (id != 343 && id != 350))
        && (sim->world.invasion_type != 1
            || (id != 26 && id != 27 && id != 28 && id != 111 && id != 471))
        && (!sim->world.dont_starve_world || (id != 164 && id != 163))
        && id != 73 && id != 624
        && (id != 631 || !(npc->ai[2] > 0.0f))
        && (sim->world.invasion_type != 3 || id < 212 || id > 216)
        && (sim->world.invasion_type != 4
            || (id != 381 && id != 382 && id != 383 && id != 385 && id != 386
                && id != 389 && id != 391 && id != 520))
        && id != 31 && id != 294 && id != 295 && id != 296 && id != 47
        && id != 67 && id != 77 && id != 78 && id != 79 && id != 80
        && id != 630 && id != 110 && id != 120 && id != 168 && id != 181
        && id != 185 && id != 198 && id != 199 && id != 206 && id != 217
        && id != 218 && id != 219 && id != 220 && id != 239 && id != 243
        && id != 254 && id != 255 && id != 257 && id != 258 && id != 291
        && id != 292 && id != 293 && id != 379 && id != 380 && id != 464
        && id != 470 && id != 424
        && (id != 411 || (!(npc->ai[1] >= 180.0f) && !(npc->ai[1] < 90.0f)))) {
        switch (id) {
        case 409:
        case 415:
        case 419:
        case 425:
        case 427:
        case 428:
        case 429:
        case 508:
        case 524:
        case 525:
        case 526:
        case 527:
        case 580:
        case 582:
            break;
        default:
            if (id != 528 && id != 529 && id != 530)
                return id == 532;
            break;
        }
    }
    return 1;
}

static int groan_type(int32_t type)
{
    /* NPC.cs 43637 sound roll. */
    return type == 3 || type == 591 || type == 590 || type == 331
        || type == 332 || type == 21 || (type >= 449 && type <= 452)
        || type == 31 || type == 294 || type == 295 || type == 296
        || type == 77 || type == 110 || type == 132 || type == 167
        || type == 161 || type == 162 || type == 186 || type == 187
        || type == 188 || type == 189 || type == 197 || type == 200
        || type == 201 || type == 202 || type == 203 || type == 223
        || type == 291 || type == 292 || type == 293 || type == 320
        || type == 321 || type == 319 || type == 481 || type == 632
        || type == 635;
}

static uint8_t tile_liquid_safe(const tr_world_t *w, int32_t x, int32_t y)
{
    /* Framing.GetTileSafely: out of world is a new Tile (liquid 0). */
    if (!tile_in(w, x, y) || !w->liquid)
        return 0;
    return w->liquid[tid(w, x, y)].amount;
}

static int torch_zombie(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* Torch Zombie light and dust. NPC.cs 43323-43347. */
    const tr_world_t *w = &sim->ck->world;
    float px = npc->position.x + npc->net_offset.x;
    float py = npc->position.y + npc->net_offset.y;
    float cx = px + (float)(npc->width / 2);
    int32_t ty = tr_f32_to_i32(py + 6.0f) / 16;
    int32_t tx;
    int32_t tx2;
    float dx;
    int32_t dslot = 6000;

    if (npc->sprite_direction < 0) {
        tx = tr_f32_to_i32(cx - 22.0f) / 16;
        tx2 = tx + 1;
        dx = cx - 22.0f;
    } else {
        tx = tr_f32_to_i32(cx + 14.0f) / 16;
        tx2 = tx - 1;
        dx = cx + 14.0f;
    }
    if (!tr_worldgen_in_world(tx, ty, 0, sim->world.max_tiles_x,
                              sim->world.max_tiles_y)
        || tile_liquid_safe(w, tx2, ty) != 0 || tile_liquid_safe(w, tx, ty) != 0)
        return TR_TICK_OK;
    {
        int rcl = tr_light_add(sim, tx, ty, 1.0f, 0.95f, 0.8f);
        if (rcl != TR_TICK_OK)
            return rcl;
    }
    if (tr_rng_next_max(&sim->main_rand, 30, npc->sprite_direction < 0 ? 43332u
                                                                       : 43342u) != 0)
        return TR_TICK_OK;
    return tr_npc_dust_new(sim, dx, py + 6.0f, 1, 1, 6, 0.0f, 0.0f, 0, 0, 0, 0,
                           0, 1.0f, &dslot);
}

static void medusa_cq(const tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int medusa_dust(tr_tick_sim_t *sim, float ox, float oy, float radius,
                       float vmul, float scale_rand, uint32_t site)
{
    /* One gaze dust. NPC.cs 42883-42889 / 42917-42923: RotatedByRandom (two
     * NextDouble), length NextFloat, culled NewDust(228), then the dummy
     * slot takes position, noGravity, velocity and scale (one NextFloat). */
    tr_tick_vec2_t u = tr_rotated_by_random(sim, 0.0f, 1.0f, 6.2831854820251465, site);
    float len = (float)tr_rng_next_double(&sim->main_rand, site) * 0.5f + 0.5f;
    float vx = u.x * len;
    float vy = u.y * len;
    int32_t ds = 6000;
    int rc;

    rc = tr_npc_dust_new(sim, ox, oy, 0, 0, 228, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                         1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", ox + vx * radius,
                                  oy + vy * radius);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * vmul, vy * vmul);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                 0.5f + (float)tr_rng_next_double(&sim->main_rand, site)
                                 * scale_rand);
    return rc;
}

/* Bone thrower 631. NPC.cs 42786-42841. */
static int skeleton_archer_631(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    const tr_tick_player_t *pl;
    tr_collision_query_t cq;
    float cx, cy, pcx, pcy, dx, dy;
    int flag2, rc;
    const int32_t num17 = 100, num18 = 32;

    pl = player_at(sim, npc->target);
    if (npc->target < 0 || npc->target == 255 || !pl || pl->dead || !pl->active) {
        rc = tr_npc_target_closest(sim, npc, npc->ai[2] > 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
    }
    if (!pl)
        return fail_line(sim, 42790);
    cx = npc->position.x + (float)(npc->width / 2);
    cy = npc->position.y + (float)(npc->height / 2);
    pcx = pl->position.x + (float)(pl->width / 2);
    pcy = pl->position.y + (float)(pl->height / 2);
    dx = cx - pcx;
    dy = cy - pcy;
    flag2 = !pl->dead && pl->active && (float)sqrt((double)(dx * dx + dy * dy)) < 320.0f;
    medusa_cq(sim, &cq);
#define CANHIT_PL_NPC tr_collision_can_hit(&cq, pl->position.x, pl->position.y, pl->width, \
                                            pl->height, npc->position.x, npc->position.y, \
                                            npc->width, npc->height)
#define HITBOX_HIT (tr_f32_to_i32(pl->position.x) < tr_f32_to_i32(npc->position.x) + npc->width \
                    && tr_f32_to_i32(npc->position.x) < tr_f32_to_i32(pl->position.x) + pl->width \
                    && tr_f32_to_i32(pl->position.y) < tr_f32_to_i32(npc->position.y) + npc->height \
                    && tr_f32_to_i32(npc->position.y) < tr_f32_to_i32(pl->position.y) + pl->height)
    if (npc->ai[2] == 0.0f) {
        npc->ai[3] = 65.0f;
        if (flag2 && CANHIT_PL_NPC) {
            npc->ai[2] = (float)num17;
            npc->ai[3] = 0.0f;
            npc->velocity.x = (float)npc->direction * 0.01f;
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }
    if (npc->ai[2] < (float)num17) {
        npc->ai[2] += 1.0f;
        npc->velocity.x *= 0.9f;
        if ((double)fabsf(npc->velocity.x) < 0.001)
            npc->velocity.x = 0.0f;
        if (fabsf(npc->velocity.y) > 1.0f)
            npc->ai[2] = 0.0f;
        if (npc->ai[2] == (float)(num17 - num18 / 2) && sim->world.net_mode != 1 && !HITBOX_HIT
            && CANHIT_PL_NPC) {
            /* DirectionTo(target) * 8 plus RandomVector2(-0.8, 0.8),
             * SafeNormalize * 8, Projectile 909. NPC.cs 42812-42822. */
            float num19 = 8.0f, vx = pcx - cx, vy = pcy - cy, rx, ry, len;
            int32_t slot = -1;
            v2_normalize(&vx, &vy);
            vx *= num19;
            vy *= num19;
            if (vx != vx || vy != vy) {
                vx = (float)npc->direction * num19;
                vy = 0.0f;
            }
            rx = 1.6f * (float)tr_rng_next_double(&sim->main_rand, 42818u) + -0.8f;
            ry = 1.6f * (float)tr_rng_next_double(&sim->main_rand, 42818u) + -0.8f;
            vx += rx;
            vy += ry;
            len = (float)sqrt((double)(vx * vx + vy * vy));
            if (len == 0.0f || len != len) {
                vx = 0.0f;
                vy = 0.0f;
            } else {
                vx *= 1.0f / len;
                vy *= 1.0f / len;
            }
            vx *= num19;
            vy *= num19;
            rc = tr_projectile_new(sim, cx, cy, vx, vy, 909, 20, 1.0f, sim->world.my_player, 0.0f,
                                   0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
                sim->projectiles[slot].original_damage = sim->projectiles[slot].damage;
                sim->projectiles[slot].banner_id_to_respond_to =
                    tr_item_npc_to_banner(npc->net_id >= -10 ? npc->net_id : npc->type);
            }
        }
        if (npc->ai[2] >= (float)num17) {
            npc->ai[2] = (float)num17;
            npc->ai[3] = 0.0f;
            npc->velocity.x = (float)npc->direction * 0.01f;
            npc->net_update = 1;
        }
        *ai_done = 1;
        return TR_TICK_OK;
    }
    if (npc->velocity.y == 0.0f && flag2 && (HITBOX_HIT || CANHIT_PL_NPC)) {
        npc->ai[2] = (float)(num17 - num18);
        npc->net_update = 1;
    }
#undef CANHIT_PL_NPC
#undef HITBOX_HIT
    return TR_TICK_OK;
}

static int blood_dust(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, float px, float py,
                      float vmul, int third)
{
    /* Dust.NewDustDirect(position, w, h, 5) with the 586 tweaks. NPC.cs
     * 42584-42613. */
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, px, py, npc->width, npc->height, 5, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                             1.0f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    if (third) {
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_i32(sim, ds, "alpha", 120);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                     0.7f + (float)tr_rng_next_double(&sim->main_rand, 42611u) * 0.5f);
    } else {
        rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f, 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                     1.0f + (float)tr_rng_next_double(&sim->main_rand, 42587u) * 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                     1.5f + (float)tr_rng_next_double(&sim->main_rand, 42588u) * 0.5f);
    }
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * vmul, npc->velocity.y * vmul);
    return rc;
}

/* Blood Eel spawn 586 (Blood Moon fishing fiend). NPC.cs 42578-42687. */
static int blood_fish(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    int rc;
    int32_t j;
    float cx, cy;

    if (npc->alpha == 255) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->sprite_direction = npc->direction;
        npc->velocity.y = -6.0f;
        npc->net_update = 1;
        for (j = 0; j < 35; j++) {
            rc = blood_dust(sim, npc, npc->position.x, npc->position.y, 0.5f, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    npc->alpha -= 15;
    if (npc->alpha < 0)
        npc->alpha = 0;
    {
        float px = npc->position.x + npc->net_offset.x, py = npc->position.y + npc->net_offset.y;
        if (npc->alpha != 0) {
            for (j = 0; j < 2; j++) {
                rc = blood_dust(sim, npc, px, py, 0.3f, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 42608u) == 0) {
            rc = blood_dust(sim, npc, px, py, 0.3f, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (npc->wet) {
        const tr_tick_player_t *pl;
        tr_collision_query_t cq;
        float pcx, pcy;

        npc->knock_back_resist = 0.0f;
        npc->ai[3] = -0.10101f;
        npc->no_gravity = 1;
        cx = npc->position.x + (float)(npc->width / 2);
        cy = npc->position.y + (float)(npc->height / 2);
        npc->position.x = cx - (float)(npc->width / 2);
        npc->position.y = cy - (float)(npc->height / 2);
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->collide_x)
            npc->velocity.x = 0.0f - npc->old_velocity.x;
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        pl = player_at(sim, npc->target);
        if (!pl)
            return fail_line(sim, 42632);
        pcx = pl->position.x + (float)(pl->width / 2);
        pcy = pl->position.y + (float)(pl->height / 2);
        medusa_cq(sim, &cq);
        *ai_done = 1;
        if (tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width, npc->height,
                                 pcx, pcy, 1, 1)) {
            float vx = pcx - (npc->position.x + (float)(npc->width / 2));
            float vy = pcy - (npc->position.y + (float)(npc->height / 2));
            float num8;
            v2_normalize(&vx, &vy);
            num8 = 1.0f + fabsf(npc->position.y + (float)(npc->height / 2) - pcy) / 40.0f;
            num8 = num8 < 5.0f ? 5.0f : num8 > 20.0f ? 20.0f : num8;
            vx *= num8;
            vy *= num8;
            if (npc->velocity.y > 0.0f) {
                npc->velocity.x = (npc->velocity.x * 29.0f + vx) / 30.0f;
                npc->velocity.y = (npc->velocity.y * 29.0f + vy) / 30.0f;
            } else {
                npc->velocity.x = (npc->velocity.x * 4.0f + vx) / 5.0f;
                npc->velocity.y = (npc->velocity.y * 4.0f + vy) / 5.0f;
            }
            return TR_TICK_OK;
        }
        {
            float num9 = 5.0f, vx = (float)npc->direction, vy = -1.0f;
            if (npc->velocity.y > 0.0f)
                num9 = 3.0f;
            if (npc->velocity.y < 0.0f)
                num9 = 8.0f;
            v2_normalize(&vx, &vy);
            vx *= num9;
            vy *= num9;
            if (num9 < 5.0f) {
                npc->velocity.x = (npc->velocity.x * 24.0f + vx) / 25.0f;
                npc->velocity.y = (npc->velocity.y * 24.0f + vy) / 25.0f;
            } else {
                npc->velocity.x = (npc->velocity.x * 9.0f + vx) / 10.0f;
                npc->velocity.y = (npc->velocity.y * 9.0f + vy) / 10.0f;
            }
        }
        return TR_TICK_OK;
    }
    npc->no_gravity = 0;
    cx = npc->position.x + (float)(npc->width / 2);
    cy = npc->position.y + (float)(npc->height / 2);
    npc->position.x = cx - (float)(npc->width / 2);
    npc->position.y = cy - (float)(npc->height / 2);
    if (npc->ai[3] == -0.10101f) {
        float num10, vx = npc->velocity.x, vy = npc->velocity.y;
        npc->ai[3] = 0.0f;
        num10 = (float)sqrt((double)(vx * vx + vy * vy)) * 2.0f;
        if (num10 > 15.0f)
            num10 = 15.0f;
        v2_normalize(&vx, &vy);
        npc->velocity.x = vx * num10;
        npc->velocity.y = vy * num10;
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
    }
    return TR_TICK_OK;
}

static int cultist_archer(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    /* Cultist Archers 379/380 in the ritual. NPC.cs 42690-42724 (critters lane). */
    if (npc->ai[3] < 0.0f) {
        int32_t num11 = (int32_t)(0.0f - npc->ai[3] - 1.0f);
        tr_tick_npc_t *p;
        int32_t num12;
        npc->direction_y = -1;
        npc->damage = 0;
        npc->velocity.x *= 0.93f;
        if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
            npc->velocity.x = 0.0f;
        if (num11 < 0 || num11 >= sim->npc_count || num11 >= TR_TICK_SIM_NPC_CAP)
            return fail_line(sim, 42700);
        p = &sim->npcs[num11];
        {
            float pcx = p->position.x + (float)(p->width / 2);
            float cx = npc->position.x + (float)(npc->width / 2);
            num12 = pcx - cx < 0.0f ? -1 : (pcx - cx > 0.0f ? 1 : 0);
        }
        if (num12 != npc->direction) {
            npc->velocity.x = 0.0f;
            npc->direction = num12;
            npc->net_update = 1;
        }
        if (npc->just_hit && sim->world.net_mode != 1 && p->local_ai[0] == 0.0f)
            p->local_ai[0] = 1.0f;
        if (npc->ai[0] < 1000.0f)
            npc->ai[0] = 1000.0f;
        if ((npc->ai[0] += 1.0f) >= 1300.0f) {
            npc->ai[0] = 1000.0f;
            npc->net_update = 1;
        }
        *ai_done = 1;
        return TR_TICK_OK;
    }
    if (npc->ai[0] >= 1000.0f)
        npc->ai[0] = 0.0f;
    npc->damage = npc->def_damage;
    return TR_TICK_OK;
}

static int selenian(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    /* Selenian 419: the rolling dash. NPC.cs 43152-43209 (critters lane). */
    const int32_t num40 = 6, num41 = 10;
    const float num42 = 16.0f;
    npc->reflects_projectiles = 0;
    npc->taken_damage_multiplier = 1.0f;
    if (npc->ai[2] > 0.0f)
        npc->ai[2] -= 1.0f;
    if (npc->ai[2] == 0.0f) {
        tr_tick_player_t *pl = player_at(sim, npc->target);
        float cx = npc->position.x + (float)(npc->width / 2);
        float cy = npc->position.y + (float)(npc->height / 2);
        float pcx, pcy;
        tr_collision_query_t cq;
        if (!pl)
            return fail_line(sim, 43161);
        pcx = pl->position.x + (float)(pl->width / 2);
        pcy = pl->position.y + (float)(pl->height / 2);
        medusa_cq(sim, &cq);
        if (((pcx < cx && npc->direction < 0) || (pcx > cx && npc->direction > 0))
            && tr_collision_can_hit(&cq, cx, cy, 1, 1, pcx, pcy, 1, 1)) {
            npc->ai[2] = -1.0f;
            npc->net_update = 1;
            return tr_npc_target_closest(sim, npc, 1);
        }
        return TR_TICK_OK;
    }
    if (npc->ai[2] < 0.0f && npc->ai[2] > (float)(-num40)) {
        npc->ai[2] -= 1.0f;
        npc->velocity.x *= 0.9f;
        *ai_done = 1;
        return TR_TICK_OK;
    }
    if (npc->ai[2] == (float)(-num40)) {
        tr_tick_player_t *pl;
        float tx, ty, dx, dy, inv;
        int rc;
        npc->ai[2] -= 1.0f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return fail_line(sim, 43180);
        /* DirectionTo(Player.Top + (0, -30)). */
        tx = pl->position.x + (float)(pl->width / 2) + 0.0f;
        ty = pl->position.y + -30.0f;
        dx = tx - (npc->position.x + (float)(npc->width / 2));
        dy = ty - (npc->position.y + (float)(npc->height / 2));
        inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
        dx *= inv;
        dy *= inv;
        if (dx != dx || dy != dy) {
            float sx = (float)npc->sprite_direction, sy = -1.0f;
            inv = 1.0f / (float)sqrt((double)(sx * sx + sy * sy));
            dx = sx * inv;
            dy = sy * inv;
        }
        npc->velocity.x = dx * num42;
        npc->velocity.y = dy * num42;
        npc->net_update = 1;
        *ai_done = 1;
        return TR_TICK_OK;
    }
    if (npc->ai[2] < (float)(-num40)) {
        npc->ai[2] -= 1.0f;
        if (npc->velocity.y == 0.0f) {
            npc->ai[2] = 60.0f;
        } else if (npc->ai[2] < (float)(-num40 - num41)) {
            npc->velocity.y += 0.15f;
            if (npc->velocity.y > 24.0f)
                npc->velocity.y = 24.0f;
        }
        npc->reflects_projectiles = 1;
        npc->taken_damage_multiplier = 3.0f;
        if (npc->just_hit) {
            npc->ai[2] = 60.0f;
            npc->net_update = 1;
        }
        *ai_done = 1;
    }
    return TR_TICK_OK;
}

static int drakomire(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    /* Drakomire 415: fire breath that spawns Solar Flares (516).
     * NPC.cs 43209-43263 (critters lane). */
    const int32_t num43 = 42, num44 = 18;
    if (npc->just_hit) {
        npc->ai[2] = 120.0f;
        npc->net_update = 1;
    }
    if (npc->ai[2] > 0.0f)
        npc->ai[2] -= 1.0f;
    if (npc->ai[2] == 0.0f) {
        int32_t num45 = 0, n;
        for (n = 0; n < 200 && n < sim->npc_count; n++)
            if (sim->npcs[n].active && sim->npcs[n].type == 516)
                num45++;
        if (num45 > 6) {
            npc->ai[2] = 90.0f;
        } else {
            tr_tick_player_t *pl = player_at(sim, npc->target);
            float cx = npc->position.x + (float)(npc->width / 2);
            float cy = npc->position.y + (float)(npc->height / 2);
            float pcx, pcy;
            tr_collision_query_t cq;
            if (!pl)
                return fail_line(sim, 43227);
            pcx = pl->position.x + (float)(pl->width / 2);
            pcy = pl->position.y + (float)(pl->height / 2);
            medusa_cq(sim, &cq);
            if (((pcx < cx && npc->direction < 0) || (pcx > cx && npc->direction > 0))
                && tr_collision_can_hit(&cq, cx, cy, 1, 1, pcx, pcy, 1, 1)) {
                npc->ai[2] = -1.0f;
                npc->net_update = 1;
                return tr_npc_target_closest(sim, npc, 1);
            }
        }
        return TR_TICK_OK;
    }
    if (npc->ai[2] < 0.0f && npc->ai[2] > (float)(-num43)) {
        npc->ai[2] -= 1.0f;
        if (npc->ai[2] == (float)(-num43))
            npc->ai[2] = (float)(180 + 30 * tr_rng_next_max(&sim->main_rand, 10, 43237u));
        npc->velocity.x *= 0.8f;
        if (npc->ai[2] == (float)(-num44) || npc->ai[2] == (float)(-num44 - 8)
            || npc->ai[2] == (float)(-num44 - 16)) {
            int32_t k, slot = -1;
            int rc;
            npc->position.x += npc->net_offset.x;
            npc->position.y += npc->net_offset.y;
            for (k = 0; k < 20; k++) {
                float sd = (float)npc->sprite_direction;
                float v17x = npc->position.x + (float)(npc->width / 2) + 1.0f * sd * 40.0f;
                float v17y = npc->position.y + (float)(npc->height / 2) + 0.0f * sd * 40.0f;
                int32_t ds = 6000;
                double a, b;
                float c, sn, ux, uy, f;
                rc = tr_npc_dust_new(sim, v17x, v17y, 0, 0, 259, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                                     &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                a = tr_rng_next_double(&sim->main_rand, 43245u) * 6.2831854820251465;
                b = tr_rng_next_double(&sim->main_rand, 43245u) * 6.2831854820251465;
                c = (float)cos(a - b);
                sn = (float)sin(a - b);
                ux = 0.0f + (0.0f * c - 1.0f * sn);
                uy = 0.0f + (0.0f * sn + 1.0f * c);
                rc = tr_npc_dust_set_vec2(sim, ds, "position", v17x + ux * 4.0f, v17y + uy * 4.0f);
                f = (float)tr_rng_next_double(&sim->main_rand, 43247u);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                              ux * 2.0f + 1.0f * f * sd * 3.0f,
                                              uy * 2.0f + 0.0f * f * sd * 3.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.3f + ux * (float)(-npc->sprite_direction));
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.7f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            if (npc->velocity.x > -0.5f && npc->velocity.x < 0.5f)
                npc->velocity.x = 0.0f;
            if (sim->world.net_mode != 1) {
                rc = tr_npc_new(sim,
                                (int32_t)(npc->position.x + (float)(npc->width / 2))
                                    + npc->sprite_direction * 45,
                                (int32_t)(npc->position.y + (float)(npc->height / 2)) + 8, 516, 0,
                                0.0f, 0.0f, 0.0f, 0.0f, npc->target, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        *ai_done = 1;
    }
    return TR_TICK_OK;
}

static int granite_golem(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    /* Granite Golem curl-up. NPC.cs 42752-42784. */
    (void)sim;
    npc->dont_take_damage = 0;
    if (npc->ai[2] < 0.0f) {
        npc->dont_take_damage = 1;
        npc->ai[2] += 1.0f;
        npc->velocity.x *= 0.9f;
        if ((double)fabsf(npc->velocity.x) < 0.001)
            npc->velocity.x = 0.001f * (float)npc->direction;
        if (fabsf(npc->velocity.y) > 1.0f)
            npc->ai[2] += 10.0f;
        if (npc->ai[2] >= 0.0f) {
            npc->net_update = 1;
            npc->velocity.x += (float)npc->direction * 0.3f;
        }
        *ai_done = 1;
        return TR_TICK_OK;
    }
    if (npc->ai[2] < 300.0f) {
        if (npc->just_hit)
            npc->ai[2] += 15.0f;
        npc->ai[2] += 1.0f;
    } else if (npc->velocity.y == 0.0f) {
        npc->ai[2] = -120.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int nailhead_nails(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Nailhead throws 3-5 nails when struck. NPC.cs 43480-43538. The
     * spread loop reads Main.npc[array[i]] with player indices, as written. */
    int32_t arr[8];
    int32_t num65, num66 = 0, i, k;
    float ncx, ncy, v20x = -1.0f, v20y = -1.0f;
    tr_collision_query_t cq;
    int rc;

    if (npc->local_ai[3] > 0.0f)
        npc->local_ai[3] -= 1.0f;
    if (!(npc->just_hit && npc->local_ai[3] <= 0.0f
          && tr_rng_next_max(&sim->main_rand, 3, 43484u) == 0))
        return TR_TICK_OK;
    npc->local_ai[3] = 30.0f;
    num65 = tr_rng_next_range(&sim->main_rand, 3, 6, 43486u);
    medusa_cq(sim, &cq);
    for (i = 0; i < 255 && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        const tr_tick_player_t *p = &sim->players[i];

        if (p->active && !p->dead
            && tr_collision_can_hit_line(&cq, npc->position.x, npc->position.y,
                                         npc->width, npc->height, p->position.x,
                                         p->position.y, p->width, p->height)) {
            arr[num66++] = i;
            if (num66 == num65)
                break;
        }
    }
    if (num66 > 1) {
        for (k = 0; k < 100; k++) {
            int32_t a = tr_rng_next_max(&sim->main_rand, num66, 43500u);
            int32_t b = a;
            int32_t t;

            while (b == a)
                b = tr_rng_next_max(&sim->main_rand, num66, 43502u);
            t = arr[a];
            arr[a] = arr[b];
            arr[b] = t;
        }
    }
    ncx = npc->position.x + (float)(npc->width / 2);
    ncy = npc->position.y + (float)(npc->height / 2);
    for (k = 0; k < num66; k++) {
        const tr_tick_npc_t *o = arr[k] < sim->npc_count ? &sim->npcs[arr[k]] : NULL;
        float vx, vy;

        if (!o)
            return fail_line(sim, 43513);
        vx = o->position.x + (float)(o->width / 2) - ncx;
        vy = o->position.y + (float)(o->height / 2) - ncy;
        v2_normalize(&vx, &vy);
        v20x += vx;
        v20y += vy;
    }
    v2_normalize(&v20x, &v20y);
    for (k = 0; k < num65; k++) {
        float num74 = (float)tr_rng_next_range(&sim->main_rand, 8, 13, 43520u);
        float vx = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 43521u);
        float vy = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 43521u);
        int32_t slot = -1;

        v2_normalize(&vx, &vy);
        if (num66 > 0) {
            vx += v20x;
            vy += v20y;
            v2_normalize(&vx, &vy);
        }
        vx *= num74;
        vy *= num74;
        if (num66 > 0) {
            const tr_tick_player_t *tp;

            num66--;
            tp = &sim->players[arr[num66]];
            vx = pl_center_x(tp) - ncx;
            vy = pl_center_y(tp) - ncy;
            v2_normalize(&vx, &vy);
            vx *= num74;
            vy *= num74;
        }
        rc = tr_projectile_new(sim, ncx, npc->position.y + (float)(npc->width / 4), vx, vy,
                               498, (int32_t)((double)npc->damage * 0.15), 1.0f,
                               sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_projectile_from_npc(sim, npc, slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int psycho(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    /* Psycho fades in. NPC.cs 42445-42476. */
    if (npc->ai[2] == 0.0f) {
        const tr_tick_player_t *tp;
        int rc;

        npc->alpha = 200;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        tp = player_at(sim, npc->target);
        if (!tp)
            return fail_line(sim, 42450);
        if (!tp->dead) {
            float dx = pl_center_x(tp) - (npc->position.x + (float)(npc->width / 2));
            float dy = pl_center_y(tp) - (npc->position.y + (float)(npc->height / 2));

            if (sqrtf(dx * dx + dy * dy) < 170.0f)
                npc->ai[2] = -16.0f;
        }
        if (npc->velocity.x != 0.0f || npc->velocity.y < 0.0f
            || npc->velocity.y > 2.0f || npc->just_hit)
            npc->ai[2] = -16.0f;
        *ai_done = 1;
        return TR_TICK_OK;
    }
    if (npc->ai[2] < 0.0f) {
        if (npc->alpha > 0) {
            npc->alpha -= 200 / 16;
            if (npc->alpha < 0)
                npc->alpha = 0;
        }
        npc->ai[2] += 1.0f;
        if (npc->ai[2] == 0.0f) {
            npc->ai[2] = 1.0f;
            npc->velocity.x = (float)(npc->direction * 2);
        }
        *ai_done = 1;
        return TR_TICK_OK;
    }
    npc->alpha = 0;
    return TR_TICK_OK;
}

static int swamp_thing(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    /* Swamp Thing pauses. NPC.cs 42478-42504. */
    int rc;

    if (sim->world.net_mode != 1
        && tr_rng_next_max(&sim->main_rand, 240, 42479u) == 0) {
        npc->ai[2] = (float)tr_rng_next_range(&sim->main_rand, -480, -60, 42480u);
        npc->net_update = 1;
    }
    if (npc->ai[2] < 0.0f) {
        const tr_tick_player_t *tp;
        tr_collision_query_t cq;

        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->just_hit)
            npc->ai[2] = 0.0f;
        tp = player_at(sim, npc->target);
        if (!tp)
            return fail_line(sim, 42490);
        medusa_cq(sim, &cq);
        if (tr_collision_can_hit(&cq, npc->position.x + (float)(npc->width / 2),
                                 npc->position.y + (float)(npc->height / 2), 1, 1,
                                 pl_center_x(tp), pl_center_y(tp), 1, 1))
            npc->ai[2] = 0.0f;
    }
    if (npc->ai[2] < 0.0f) {
        npc->velocity.x *= 0.9f;
        if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
            npc->velocity.x = 0.0f;
        npc->ai[2] += 1.0f;
        if (npc->ai[2] == 0.0f)
            npc->velocity.x = (float)npc->direction * 0.1f;
        *ai_done = 1;
    }
    return TR_TICK_OK;
}

static int creature_from_deep(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    /* Creature from the Deep swims when wet. NPC.cs 42506-42571. */
    float cx = npc->position.x + (float)(npc->width / 2);
    float cy = npc->position.y + (float)(npc->height / 2);
    int rc;

    if (npc->wet) {
        const tr_tick_player_t *tp;
        tr_collision_query_t cq;
        float vx, vy, num6;

        npc->knock_back_resist = 0.0f;
        npc->ai[3] = -0.10101f;
        npc->no_gravity = 1;
        npc->width = 34;
        npc->height = 24;
        npc->position.x = cx - (float)(npc->width / 2);
        npc->position.y = cy - (float)(npc->height / 2);
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->collide_x)
            npc->velocity.x = 0.0f - npc->old_velocity.x;
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        tp = player_at(sim, npc->target);
        if (!tp)
            return fail_line(sim, 42524);
        medusa_cq(sim, &cq);
        if (tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                 npc->height, pl_center_x(tp), pl_center_y(tp), 1, 1)) {
            vx = pl_center_x(tp) - (npc->position.x + (float)(npc->width / 2));
            vy = pl_center_y(tp) - (npc->position.y + (float)(npc->height / 2));
            v2_normalize(&vx, &vy);
            vx *= 5.0f;
            vy *= 5.0f;
            npc->velocity.x = (npc->velocity.x * 19.0f + vx) / 20.0f;
            npc->velocity.y = (npc->velocity.y * 19.0f + vy) / 20.0f;
            *ai_done = 1;
            return TR_TICK_OK;
        }
        num6 = 5.0f;
        if (npc->velocity.y > 0.0f)
            num6 = 3.0f;
        if (npc->velocity.y < 0.0f)
            num6 = 8.0f;
        vx = (float)npc->direction;
        vy = -1.0f;
        v2_normalize(&vx, &vy);
        vx *= num6;
        vy *= num6;
        if (num6 < 5.0f) {
            npc->velocity.x = (npc->velocity.x * 24.0f + vx) / 25.0f;
            npc->velocity.y = (npc->velocity.y * 24.0f + vy) / 25.0f;
        } else {
            npc->velocity.x = (npc->velocity.x * 9.0f + vx) / 10.0f;
            npc->velocity.y = (npc->velocity.y * 9.0f + vy) / 10.0f;
        }
        *ai_done = 1;
        return TR_TICK_OK;
    }
    /* NPC.cs 42552-42553: 0.4f * GameModeInfo.KnockbackToEnemiesMultiplier. */
    npc->knock_back_resist = 0.4f * tr_npc_knockback_to_enemies_multiplier(sim);
    npc->no_gravity = 0;
    npc->width = 18;
    npc->height = 40;
    npc->position.x = cx - (float)(npc->width / 2);
    npc->position.y = cy - (float)(npc->height / 2);
    if (npc->ai[3] == -0.10101f) {
        float num7 = sqrtf(npc->velocity.x * npc->velocity.x
                           + npc->velocity.y * npc->velocity.y);

        npc->ai[3] = 0.0f;
        num7 *= 2.0f;
        if (num7 > 10.0f)
            num7 = 10.0f;
        v2_normalize(&npc->velocity.x, &npc->velocity.y);
        npc->velocity.x *= num7;
        npc->velocity.y *= num7;
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
    }
    return TR_TICK_OK;
}

static int medusa(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    /* Medusa gaze. NPC.cs 42844-42955. Sound is presentation. */
    int32_t num21 = 180;
    int32_t num22 = 300;
    int32_t num23 = 180;
    int32_t num24 = 60;
    int32_t num25 = 20;
    float cx;
    float cy;
    const tr_tick_player_t *pl;
    tr_collision_query_t cq;
    int rc;

    if (npc->life < npc->life_max / 3) {
        num21 = 120;
        num22 = 240;
        num23 = 240;
        num24 = 90;
    }
    if (npc->ai[2] > 0.0f) {
        npc->ai[2] -= 1.0f;
        return TR_TICK_OK;
    }
    cx = npc->position.x + (float)(npc->width / 2);
    cy = npc->position.y + (float)(npc->height / 2);
    if (npc->ai[2] == 0.0f) {
        float pcx;
        float pcy;
        float dx;
        float dy;

        pl = player_at(sim, npc->target);
        if (!pl)
            return fail_line(sim, 42859);
        pcx = pl->position.x + (float)(pl->width / 2);
        pcy = pl->position.y + (float)(pl->height / 2);
        dx = pcx - cx;
        dy = pcy - cy;
        if (!(((pcx < cx && npc->direction < 0) || (pcx > cx && npc->direction > 0))
              && npc->velocity.y == 0.0f && sqrtf(dx * dx + dy * dy) < 900.0f))
            return TR_TICK_OK;
        medusa_cq(sim, &cq);
        if (tr_collision_can_hit(&cq, cx, cy, 1, 1, pcx, pcy, 1, 1)) {
            npc->ai[2] = (float)(-num23 - num25);
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }
    *ai_done = 1;
    if (npc->ai[2] < (float)(-num23)) {
        float num26;

        npc->velocity.x *= 0.9f;
        if (npc->velocity.y < -2.0f || npc->velocity.y > 4.0f || npc->just_hit) {
            npc->ai[2] = (float)num21;
        } else {
            npc->ai[2] += 1.0f;
            if (npc->ai[2] == 0.0f)
                npc->ai[2] = (float)num22;
        }
        num26 = npc->ai[2] + (float)num23 + (float)num25;
        if (num26 < (float)num25) {
            /* Top + (spriteDirection * 6, 6), netOffset added. */
            float ox = npc->position.x + npc->net_offset.x + (float)(npc->width / 2)
                + (float)(npc->sprite_direction * 6);
            float oy = npc->position.y + npc->net_offset.y + 6.0f;
            float num27 = 20.0f + 10.0f * ((num26 * 3.0f + 50.0f) / 182.0f);
            int k;

            (void)tr_rng_next_double(&sim->main_rand, 42886u);
            for (k = 0; k < 2; k++) {
                rc = medusa_dust(sim, ox, oy, num27, 2.0f, 0.5f, 42888u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        /* NPC.cs 42897, at the netOffset position. */
        return tr_light_add_center(sim, npc->position.x + npc->net_offset.x,
                                   npc->position.y + npc->net_offset.y, npc->width, npc->height,
                                   0.9f, 0.75f, 0.1f);
    }
    {
        float num29;

        /* NPC.cs 42904, at the netOffset position. */
        rc = tr_light_add_center(sim, npc->position.x + npc->net_offset.x,
                                 npc->position.y + npc->net_offset.y, npc->width, npc->height,
                                 0.9f, 0.75f, 0.1f);
        if (rc != TR_TICK_OK)
            return rc;

        npc->velocity.x *= 0.9f;
        if (npc->velocity.y < -2.0f || npc->velocity.y > 4.0f || npc->just_hit) {
            npc->ai[2] = (float)num21;
        } else {
            npc->ai[2] += 1.0f;
            if (npc->ai[2] == 0.0f)
                npc->ai[2] = (float)num22;
        }
        num29 = npc->ai[2] + (float)num23;
        if (num29 < 180.0f
            && (tr_rng_next_max(&sim->main_rand, 3, 42916u) == 0
                || fmodf(npc->ai[2], 3.0f) == 0.0f)) {
            float ox = npc->position.x + npc->net_offset.x + (float)(npc->width / 2)
                + (float)(npc->sprite_direction * 10);
            float oy = npc->position.y + npc->net_offset.y + 10.0f;
            float num30 = 20.0f + 10.0f * ((num29 * 3.0f + 50.0f) / 182.0f);

            (void)tr_rng_next_double(&sim->main_rand, 42919u);
            rc = medusa_dust(sim, ox, oy, num30, 4.0f, 1.0f, 42921u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.net_mode == 2)
            return TR_TICK_OK;
        {
            const tr_tick_player_t *p2c = player_at(sim, sim->world.my_player);
            tr_tick_player_t *p2;
            float pcx;
            float pcy;
            float dx;
            float dy;
            float dl;
            int flag3;
            int32_t bi;
            int has = 0;

            if (!p2c)
                return fail_line(sim, 42929);
            p2 = &sim->players[sim->world.my_player];
            if (p2->dead || !p2->active)
                return TR_TICK_OK;
            /* FindBuffIndex(156) Player.cs 3690-3700. */
            if (!p2->buff_immune[156]) {
                for (bi = 0; bi < 44; bi++) {
                    if (p2->buff_time[bi] >= 1 && p2->buff_type[bi] == 156)
                        has = 1;
                }
            }
            if (has)
                return TR_TICK_OK;
            pcx = p2->position.x + (float)(p2->width / 2);
            pcy = p2->position.y + (float)(p2->height / 2);
            dx = pcx - cx;
            dy = pcy - cy;
            dl = sqrtf(dx * dx + dy * dy);
            if (!(dl < 700.0f))
                return TR_TICK_OK;
            flag3 = dl < 30.0f;
            if (!flag3) {
                /* (PI/4).ToRotationVector2().X; Vector2.Normalize. */
                float x = (float)cos((double)(3.14159274f / 4.0f));
                float inv = 1.0f / dl;
                float nx = dx * inv;

                if (nx > x || nx < 0.0f - x)
                    flag3 = 1;
            }
            if (!(((pcx < cx && npc->direction < 0 && p2->direction > 0)
                   || (pcx > cx && npc->direction > 0 && p2->direction < 0))
                  && flag3))
                return TR_TICK_OK;
            medusa_cq(sim, &cq);
            if (!(tr_collision_can_hit_line(&cq, cx, cy, 1, 1, pcx, pcy, 1, 1)
                  || tr_collision_can_hit_line(&cq, cx, cy - 16.0f, 1, 1, pcx, pcy,
                                               1, 1)
                  || tr_collision_can_hit_line(&cq, cx, cy + 8.0f, 1, 1, pcx, pcy,
                                               1, 1))
                || p2->creative_god_mode)
                return TR_TICK_OK;
            return tr_player_add_buff(sim, p2, 156,
                                      num24 + (int32_t)npc->ai[2] * -1, 0);
        }
    }
}

static void v2_normalize(float *x, float *y)
{
    /* Vector2.Normalize: multiply by 1 / length. */
    float inv = 1.0f / sqrtf(*x * *x + *y * *y);

    *x *= inv;
    *y *= inv;
}

static int count_npcs_type(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.CountNPCS. */
    int32_t i;
    int n = 0;

    for (i = 0; i < TR_TICK_SIM_NPC_CAP && i < 200; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            n++;
    }
    return n;
}

static tr_vec2_t npc_pos(const tr_tick_npc_t *npc)
{
    tr_vec2_t p;

    p.x = npc->position.x;
    p.y = npc->position.y;
    return p;
}

static void summoner_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int goblin_summoner(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    /* Goblin Summoner. NPC.cs 42959-43147. Every early return in the C#
     * returns from AI_003. */
    const tr_tick_player_t *pl;
    float cx;
    float cy;
    float pcx;
    float pcy;
    int rc;

    if (npc->ai[3] < 0.0f) {
        npc->knock_back_resist = 0.0f;
        npc->defense = (int32_t)((double)npc->def_defense * 1.1);
        npc->no_gravity = 1;
        npc->no_tile_collide = 1;
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        npc->rotation = npc->velocity.x * 0.1f;
        if (sim->world.net_mode != 1) {
            npc->local_ai[3] += 1.0f;
            if (npc->local_ai[3]
                > (float)tr_rng_next_range(&sim->main_rand, 20, 180, 42973u)) {
                int32_t slot = -1;

                npc->local_ai[3] = 0.0f;
                rc = tr_npc_new(sim,
                                tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)
                                              + npc->velocity.x),
                                tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)
                                              + npc->velocity.y),
                                30, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else {
        /* KnockbackToEnemiesMultiplier is 1 in NormalMode. */
        npc->local_ai[3] = 0.0f;
        npc->knock_back_resist = 0.35f * 1.0f;
        npc->rotation *= 0.9f;
        npc->defense = npc->def_defense;
        npc->no_gravity = 0;
        npc->no_tile_collide = 0;
    }
    if (npc->ai[3] == 1.0f) {
        npc->knock_back_resist = 0.0f;
        npc->defense += 10;
    }
    cx = npc->position.x + (float)(npc->width / 2);
    cy = npc->position.y + (float)(npc->height / 2);
    if (npc->ai[3] == -1.0f) {
        float num32 = 8.0f;
        float vx;
        float vy;
        float num34;

        *ai_done = 1;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return fail_line(sim, 42998);
        vx = pl->position.x + (float)(pl->width / 2) - cx;
        vy = pl->position.y + (float)(pl->height / 2) - cy;
        num34 = sqrtf(vx * vx + vy * vy);
        num32 += num34 / 200.0f;
        v2_normalize(&vx, &vy);
        vx *= num32;
        vy *= num32;
        /* Vector2 / float multiplies by 1 / divider (FNA). */
        npc->velocity.x = (npc->velocity.x * 39.0f + vx) * (1.0f / 40.0f);
        npc->velocity.y = (npc->velocity.y * 39.0f + vy) * (1.0f / 40.0f);
        if (num34 < 500.0f) {
            tr_collision_ctx_t ctx;

            summoner_ctx(sim, &ctx);
            if (!tr_collision_solid_collision(&ctx, npc_pos(npc), npc->width,
                                              npc->height)) {
                npc->ai[3] = 0.0f;
                npc->ai[2] = 0.0f;
            }
        }
        return TR_TICK_OK;
    }
    pl = player_at(sim, npc->target);
    if (!pl)
        return fail_line(sim, 43013);
    pcx = pl->position.x + (float)(pl->width / 2);
    pcy = pl->position.y + (float)(pl->height / 2);
    if (npc->ai[3] == -2.0f) {
        *ai_done = 1;
        npc->velocity.y -= 0.2f;
        if (npc->velocity.y < -10.0f)
            npc->velocity.y = -10.0f;
        if (pcy - cy > 200.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                return fail_line(sim, 43018);
            npc->ai[3] = -3.0f;
            npc->ai[2] = pl->position.x + (float)(pl->width / 2) > cx ? 1.0f : -1.0f;
        }
        npc->velocity.x *= 0.99f;
        return TR_TICK_OK;
    }
    if (npc->ai[3] == -3.0f) {
        float num35;

        *ai_done = 1;
        if (npc->direction == 0) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                return fail_line(sim, 43033);
            pcx = pl->position.x + (float)(pl->width / 2);
        }
        if (npc->ai[2] == 0.0f)
            npc->ai[2] = (float)npc->direction;
        npc->velocity.y *= 0.9f;
        npc->velocity.x += npc->ai[2] * 0.3f;
        if (npc->velocity.x > 10.0f)
            npc->velocity.x = 10.0f;
        if (npc->velocity.x < -10.0f)
            npc->velocity.x = -10.0f;
        num35 = pcx - cx;
        if ((npc->ai[2] < 0.0f && num35 > 300.0f) || (npc->ai[2] > 0.0f && num35 < -300.0f)) {
            npc->ai[3] = -4.0f;
            npc->ai[2] = 0.0f;
        } else if (fabsf(num35) > 800.0f) {
            npc->ai[3] = -1.0f;
            npc->ai[2] = 0.0f;
        }
        return TR_TICK_OK;
    }
    if (npc->ai[3] == -4.0f) {
        const tr_world_t *w = &sim->ck->world;
        int32_t num36 = tr_f32_to_i32(cx) / 16;
        int32_t num37 = tr_f32_to_i32(npc->position.y + (float)npc->height + 12.0f) / 16;
        int flag4 = 0;
        int32_t l;
        int solid = 0;

        npc->ai[2] += 1.0f;
        npc->velocity.y += 0.1f;
        if (sqrtf(npc->velocity.x * npc->velocity.x + npc->velocity.y * npc->velocity.y)
            > 4.0f) {
            npc->velocity.x *= 0.9f;
            npc->velocity.y *= 0.9f;
        }
        for (l = num36 - 1; l <= num36 + 1; l++) {
            if (!tile_in(w, l, num37))
                return fail_line(sim, 43068);
            if (tile_active(w, l, num37) && main_tile_solid(sim, tile_type_at(w, l, num37)))
                flag4 = 1;
        }
        if (flag4) {
            tr_collision_ctx_t ctx;

            summoner_ctx(sim, &ctx);
            solid = tr_collision_solid_collision(&ctx, npc_pos(npc), npc->width,
                                                 npc->height);
        }
        if (flag4 && !solid) {
            npc->ai[3] = 0.0f;
            npc->ai[2] = 0.0f;
        } else if (npc->ai[2] > 300.0f || cy > pcy + 200.0f) {
            npc->ai[3] = -1.0f;
            npc->ai[2] = 0.0f;
        }
    } else {
        int32_t num39 = 10;

        if (npc->ai[3] == 1.0f) {
            float c7x = cx;
            float c7y = cy - 70.0f;
            int m;

            *ai_done = 1;
            npc->velocity.x *= 0.8f;
            npc->ai[2] += 1.0f;
            if (npc->ai[2] == 60.0f) {
                if (sim->world.net_mode != 1) {
                    int32_t slot = -1;

                    rc = tr_npc_new(sim, tr_f32_to_i32(c7x),
                                    tr_f32_to_i32(c7y) + 18, 472, 0, 0.0f, 0.0f,
                                    0.0f, 0.0f, 255, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (npc->ai[2] >= 90.0f) {
                npc->ai[3] = -2.0f;
                npc->ai[2] = 0.0f;
            }
            for (m = 0; m < 2; m++) {
                float vx = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 43102u);
                float vy = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 43102u);
                float px;
                float py;
                float k;
                int32_t ds = 6000;

                v2_normalize(&vx, &vy);
                k = (float)tr_rng_next_range(&sim->main_rand, 0, 100, 43104u) * 0.1f;
                vx *= k;
                vy *= k;
                px = c7x + vx;
                py = c7y + vy;
                v2_normalize(&vx, &vy);
                k = (float)tr_rng_next_range(&sim->main_rand, 50, 90, 43107u) * 0.1f;
                vx *= k;
                vy *= k;
                rc = tr_npc_dust_new(sim, px, py, 1, 1, 27, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                                     1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", -vx * 0.3f,
                                              -vy * 0.3f);
                if (rc == TR_TICK_OK) /* NPC.cs 43110. */
                    rc = tr_npc_dust_set_i32(sim, ds, "alpha", 100);
                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 2, 43111u) == 0) {
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = tr_npc_dust_scale_plus(sim, ds, 0.3f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            return TR_TICK_OK;
        }
        npc->ai[2] += 1.0f;
        if (npc->velocity.y == 0.0f && count_npcs_type(sim, 472) < num39) {
            if (npc->ai[2] >= 180.0f) {
                npc->ai[2] = 0.0f;
                npc->ai[3] = 1.0f;
            }
        } else {
            if (count_npcs_type(sim, 472) >= num39)
                npc->ai[2] += 1.0f;
            if (npc->ai[2] >= 360.0f) {
                npc->ai[2] = 0.0f;
                npc->ai[3] = -2.0f;
                npc->velocity.y -= 3.0f;
            }
        }
        if (npc->target >= 0 && !pl->dead) {
            float dx = pcx - cx;
            float dy = pcy - cy;

            if (sqrtf(dx * dx + dy * dy) > 800.0f) {
                npc->ai[3] = -1.0f;
                npc->ai[2] = 0.0f;
            }
        }
    }
    if (pl->dead) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (pl && pl->dead) {
            /* EncourageDespawn(1). NPC.cs 1439-1445. */
            if (npc->time_left > 1)
                npc->time_left = 1;
            npc->despawn_encouraged = 1;
        }
    }
    return TR_TICK_OK;
}

/* WorldGen.InAPlaceWithWind(position, width, height) WorldGen.cs 65117-65149
 * (ToTileCoordinates is (int)v >> 4). */
static int in_a_place_with_wind(const tr_tick_sim_t *sim, float px, float py, int32_t w, int32_t h)
{
    const tr_world_t *wd = &sim->ck->world;
    int32_t x = tr_f32_to_i32(px) >> 4, y = tr_f32_to_i32(py) >> 4;
    int32_t x2 = tr_f32_to_i32(px + (float)w) >> 4, y2 = tr_f32_to_i32(py + (float)h) >> 4;
    int32_t i, j;
    int blows = (double)y < sim->world.world_surface; /* DoesWindBlowAtThisHeight */

    if (sim->world.remix_world)
        blows = !blows;
    if (!blows)
        return 0;
    for (i = 0; i < 1 + x2 - x; i++) {
        for (j = 0; j < 1 + y2 - y; j++) {
            size_t id;
            if (x + i < 0 || y + j < 0 || x + i >= wd->width || y + j >= wd->height)
                return 0;
            id = tr_tile_id(wd, x + i, y + j);
            if (wd->liquid[id].amount > 0
                || (wd->wall_type[id] > 0 && !tr_wall_sets_allows_wind(wd->wall_type[id])))
                return 0;
        }
    }
    return 1;
}

static int prefix_special(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    int32_t t = npc->type;
    if (t == 624) {
        /* AI_003_Gnomes_ShouldTurnToStone NPC.cs 42394-42403. */
        int turn;
        if (sim->world.remix_world)
            turn = npc->position.y / 16.0f > (float)(sim->world.max_tiles_y - 350);
        else if (sim->world.day_time)
            turn = in_a_place_with_wind(sim, npc->position.x, npc->position.y, npc->width,
                                        npc->height);
        else
            turn = 0;
        if (turn)
            return fail_line(sim, 42411);
        return TR_TICK_OK;
    }
    if (t == 466) {
        int grc = psycho(sim, npc, ai_done);

        if (grc != TR_TICK_OK || *ai_done)
            return grc;
    }
    if (t == 166) {
        int grc = swamp_thing(sim, npc, ai_done);

        if (grc != TR_TICK_OK || *ai_done)
            return grc;
    }
    if (t == 461) {
        int grc = creature_from_deep(sim, npc, ai_done);

        if (grc != TR_TICK_OK || *ai_done)
            return grc;
    }
    if (t == 586) {
        int grc = blood_fish(sim, npc, ai_done);
        if (grc != TR_TICK_OK || *ai_done)
            return grc;
    }
    if (t == 379 || t == 380) {
        int grc = cultist_archer(sim, npc, ai_done);

        if (grc != TR_TICK_OK || *ai_done)
            return grc;
    }
    if (t == 383) {
        /* Martian Officer and its shield 384. NPC.cs 42727-42749. */
        if (npc->ai[2] == 0.0f && npc->local_ai[0] == 0.0f && sim->world.net_mode != 1) {
            int32_t slot = -1;
            int rc2 = tr_npc_new(sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)),
                                 tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)), 384,
                                 npc->who_am_i, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
            if (rc2 != TR_TICK_OK)
                return rc2;
            npc->ai[2] = (float)(slot + 1);
            npc->local_ai[0] = -1.0f;
            npc->net_update = 1;
            if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
                sim->npcs[slot].ai[0] = (float)npc->who_am_i;
                sim->npcs[slot].net_update = 1;
            }
        }
        {
            int32_t num14 = (int32_t)npc->ai[2] - 1;
            if (num14 >= 0 && num14 < TR_TICK_SIM_NPC_CAP && sim->npcs[num14].active
                && sim->npcs[num14].type == 384) {
                npc->dont_take_damage = 1;
            } else {
                npc->dont_take_damage = 0;
                npc->ai[2] = 0.0f;
                if (npc->local_ai[0] == -1.0f)
                    npc->local_ai[0] = 180.0f;
                if (npc->local_ai[0] > 0.0f)
                    npc->local_ai[0] -= 1.0f;
            }
        }
    }
    if (t == 482) {
        int grc = granite_golem(sim, npc, ai_done);

        if (grc != TR_TICK_OK || *ai_done)
            return grc;
    }
    if (t == 631) {
        int grc = skeleton_archer_631(sim, npc, ai_done);
        if (grc != TR_TICK_OK || *ai_done)
            return grc;
    }
    if (t == 480) return medusa(sim, npc, ai_done);
    if (t == 471) return goblin_summoner(sim, npc, ai_done);
    if (t == 419) {
        int grc = selenian(sim, npc, ai_done);

        if (grc != TR_TICK_OK || *ai_done)
            return grc;
    }
    if (t == 415) {
        int grc = drakomire(sim, npc, ai_done);

        if (grc != TR_TICK_OK || *ai_done)
            return grc;
    }
    if (t == 428 || t == 427) {
        int grc = vx_grow(sim, npc, ai_done);

        if (grc != TR_TICK_OK || *ai_done)
            return grc;
    }
    if (t == 590) return torch_zombie(sim, npc);
    if (t == 591) {
        /* Maggot Zombie lamp. NPC.cs 43349-43365 (light and dust on the
         * netOffset position, dry only). */
        if (!npc->wet) {
            float px = npc->position.x + npc->net_offset.x;
            float py = npc->position.y + npc->net_offset.y;
            float cx = px + (float)(npc->width / 2);
            float lx = npc->sprite_direction < 0 ? cx - 36.0f : cx + 28.0f;
            int32_t ds = 6000;
            int lrc = tr_light_add_pos(sim, lx, py + 24.0f, 1.0f, 0.95f, 0.8f);
            if (lrc != TR_TICK_OK)
                return lrc;
            if (npc->ai[2] == 0.0f
                && tr_rng_next_max(&sim->main_rand, 30, npc->sprite_direction < 0 ? 43355u
                                                                                  : 43360u) == 0)
                return tr_npc_dust_new(sim, lx, py + 24.0f, 1, 1, 6, 0.0f, 0.0f, 0, 0, 0, 0,
                                       0, 1.0f, &ds);
        }
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int walk_accel(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *flag)
{
    int32_t type = npc->type;
    float num104;

    if (type == 159 || type == 349) {
        /* NPC.cs 43685-43709. */
        if (type == 159 && ((npc->velocity.x > 0.0f && npc->direction < 0)
                            || (npc->velocity.x < 0.0f && npc->direction > 0)))
            npc->velocity.x *= 0.95f;
        if (npc->velocity.x < -6.0f || npc->velocity.x > 6.0f) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.8f;
                npc->velocity.y *= 0.8f;
            }
        } else if (npc->velocity.x < 6.0f && npc->direction == 1) {
            if (npc->velocity.y == 0.0f && npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.99f;
            npc->velocity.x += 0.07f;
            if (npc->velocity.x > 6.0f)
                npc->velocity.x = 6.0f;
        } else if (npc->velocity.x > -6.0f && npc->direction == -1) {
            if (npc->velocity.y == 0.0f && npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.99f;
            npc->velocity.x -= 0.07f;
            if (npc->velocity.x < -6.0f)
                npc->velocity.x = -6.0f;
        }
        return TR_TICK_OK;
    }
    if (type == 199) {
        /* NPC.cs 43710-43730. */
        if (npc->velocity.x < -4.0f || npc->velocity.x > 4.0f) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.8f;
                npc->velocity.y *= 0.8f;
            }
        } else if (npc->velocity.x < 4.0f && npc->direction == 1) {
            if (npc->velocity.y == 0.0f && npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.8f;
            npc->velocity.x += 0.1f;
            if (npc->velocity.x > 4.0f)
                npc->velocity.x = 4.0f;
        } else if (npc->velocity.x > -4.0f && npc->direction == -1) {
            if (npc->velocity.y == 0.0f && npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.8f;
            npc->velocity.x -= 0.1f;
            if (npc->velocity.x < -4.0f)
                npc->velocity.x = -4.0f;
        }
        return TR_TICK_OK;
    }
    if (type == 120 || type == 166 || type == 213 || type == 258
        || type == 528 || type == 529) {
        /* NPC.cs 43732-43752. */
        if (npc->velocity.x < -3.0f || npc->velocity.x > 3.0f) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.8f;
                npc->velocity.y *= 0.8f;
            }
        } else if (npc->velocity.x < 3.0f && npc->direction == 1) {
            if (npc->velocity.y == 0.0f && npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.99f;
            npc->velocity.x += 0.07f;
            if (npc->velocity.x > 3.0f)
                npc->velocity.x = 3.0f;
        } else if (npc->velocity.x > -3.0f && npc->direction == -1) {
            if (npc->velocity.y == 0.0f && npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.99f;
            npc->velocity.x -= 0.07f;
            if (npc->velocity.x < -3.0f)
                npc->velocity.x = -3.0f;
        }
        return TR_TICK_OK;
    }
    if (type == 461 || type == 27 || type == 77 || type == 104 || type == 163
        || type == 162 || type == 196 || type == 197 || type == 212
        || type == 257 || type == 326 || type == 343 || type == 348
        || type == 351 || (type >= 524 && type <= 527) || type == 530
        || type == 236 || type == 109) {
        /* NPC.cs 43754-43785. Type 109 accelerates 0.04, the rest 0.07. */
        float acc = type == 109 ? 0.04f : 0.07f;

        if (npc->velocity.x < -2.0f || npc->velocity.x > 2.0f) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.8f;
                npc->velocity.y *= 0.8f;
            }
        } else if (npc->velocity.x < 2.0f && npc->direction == 1) {
            npc->velocity.x += acc;
            if (npc->velocity.x > 2.0f)
                npc->velocity.x = 2.0f;
        } else if (npc->velocity.x > -2.0f && npc->direction == -1) {
            npc->velocity.x -= acc;
            if (npc->velocity.x < -2.0f)
                npc->velocity.x = -2.0f;
        }
        return TR_TICK_OK;
    }
    if (type == 21 || type == 26 || type == 31 || type == 294 || type == 295
        || type == 296 || type == 47 || type == 73 || type == 140 || type == 164
        || type == 239 || type == 167 || type == 168 || type == 185
        || type == 198 || type == 201 || type == 202 || type == 203
        || type == 217 || type == 218 || type == 219 || type == 226
        || type == 181 || type == 254 || type == 338 || type == 339
        || type == 340 || type == 342 || type == 385 || type == 389
        || type == 462 || type == 463 || type == 466 || type == 464
        || type == 469 || type == 470 || type == 480 || type == 482
        || type == 425 || type == 429 || type == 586 || type == 631
        || type == 635) {
        /* NPC.cs 43786-43859. */
        float num80 = 1.5f;

        if (type == 181 && sim->world.remix_world)
            num80 = 3.75f;
        else if (type == 294)
            num80 = 2.0f;
        else if (type == 295)
            num80 = 1.75f;
        else if (type == 296)
            num80 = 1.25f;
        else if (type == 201)
            num80 = 1.1f;
        else if (type == 202)
            num80 = 0.9f;
        else if (type == 203)
            num80 = 1.2f;
        else if (type == 338)
            num80 = 1.75f;
        else if (type == 339)
            num80 = 1.25f;
        else if (type == 340)
            num80 = 2.0f;
        else if (type == 385)
            num80 = 1.8f;
        else if (type == 389)
            num80 = 2.25f;
        else if (type == 462)
            num80 = 4.0f;
        else if (type == 463)
            num80 = 0.75f;
        else if (type == 466)
            num80 = 3.75f;
        else if (type == 469)
            num80 = 3.25f;
        else if (type == 480)
            num80 = 1.5f + (1.0f - (float)npc->life / (float)npc->life_max) * 2.0f;
        else if (type == 425)
            num80 = 6.0f;
        else if (type == 429)
            num80 = 4.0f;
        else if (type == 631)
            num80 = 0.9f;
        else if (type == 586)
            num80 = 1.5f + (1.0f - (float)npc->life / (float)npc->life_max) * 3.5f;
        if (type == 21 || type == 201 || type == 202 || type == 203
            || type == 342 || type == 635)
            num80 *= 1.0f + (1.0f - npc->scale);
        if (npc->velocity.x < 0.0f - num80 || npc->velocity.x > num80) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.8f;
                npc->velocity.y *= 0.8f;
            }
        } else if (npc->velocity.x < num80 && npc->direction == 1) {
            if (type == 466 && npc->velocity.x < -2.0f)
                npc->velocity.x *= 0.9f;
            if (type == 586 && npc->velocity.y == 0.0f && npc->velocity.x < -1.0f)
                npc->velocity.x *= 0.9f;
            npc->velocity.x += 0.07f;
            if (npc->velocity.x > num80)
                npc->velocity.x = num80;
        } else if (npc->velocity.x > 0.0f - num80 && npc->direction == -1) {
            if (type == 466 && npc->velocity.x > 2.0f)
                npc->velocity.x *= 0.9f;
            if (type == 586 && npc->velocity.y == 0.0f && npc->velocity.x > 1.0f)
                npc->velocity.x *= 0.9f;
            npc->velocity.x -= 0.07f;
            if (npc->velocity.x < 0.0f - num80)
                npc->velocity.x = 0.0f - num80;
        }
        if (npc->velocity.y == 0.0f && type == 462
            && ((npc->direction > 0 && npc->velocity.x < 0.0f)
                || (npc->direction < 0 && npc->velocity.x > 0.0f)))
            npc->velocity.x *= 0.9f;
        return TR_TICK_OK;
    }
    if (type >= 269 && type <= 280) {
        /* Armored bones and friends. NPC.cs 43864-43916. */
        static const float k_speed[12] = { 2.0f, 1.0f, 1.5f, 3.0f, 1.25f, 3.0f,
                                           3.25f, 2.0f, 2.75f, 1.8f, 1.3f, 2.5f };
        float num81 = k_speed[type - 269];

        num81 *= 1.0f + (1.0f - npc->scale);
        if (npc->velocity.x < 0.0f - num81 || npc->velocity.x > num81) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.8f;
                npc->velocity.y *= 0.8f;
            }
        } else if (npc->velocity.x < num81 && npc->direction == 1) {
            npc->velocity.x += 0.07f;
            if (npc->velocity.x > num81)
                npc->velocity.x = num81;
        } else if (npc->velocity.x > 0.0f - num81 && npc->direction == -1) {
            npc->velocity.x -= 0.07f;
            if (npc->velocity.x < 0.0f - num81)
                npc->velocity.x = 0.0f - num81;
        }
        return TR_TICK_OK;
    }
    if (type >= 305 && type <= 314) {
        /* Scarecrows. NPC.cs 43918-43961. */
        float num82 = 1.5f;

        if (type == 305 || type == 310)
            num82 = 2.0f;
        if (type == 306 || type == 311)
            num82 = 1.25f;
        if (type == 307 || type == 312)
            num82 = 2.25f;
        if (type == 308 || type == 313)
            num82 = 1.5f;
        if (type == 309 || type == 314)
            num82 = 1.0f;
        if (type < 310) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.85f;
                if ((double)npc->velocity.x > -0.3 && (double)npc->velocity.x < 0.3) {
                    *flag = 1;
                    npc->velocity.y = -7.0f;
                    npc->velocity.x = num82 * (float)npc->direction;
                }
            } else if (npc->sprite_direction == npc->direction) {
                npc->velocity.x = (npc->velocity.x * 10.0f + num82 * (float)npc->direction) / 11.0f;
            }
        } else if (npc->velocity.x < 0.0f - num82 || npc->velocity.x > num82) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.8f;
                npc->velocity.y *= 0.8f;
            }
        } else if (npc->velocity.x < num82 && npc->direction == 1) {
            npc->velocity.x += 0.07f;
            if (npc->velocity.x > num82)
                npc->velocity.x = num82;
        } else if (npc->velocity.x > 0.0f - num82 && npc->direction == -1) {
            npc->velocity.x -= 0.07f;
            if (npc->velocity.x < 0.0f - num82)
                npc->velocity.x = 0.0f - num82;
        }
        return TR_TICK_OK;
    }
    if (type == 67 || type == 220 || type == 428) {
        /* Crabs. NPC.cs 43963-43978. */
        if (npc->velocity.x < -0.5f || npc->velocity.x > 0.5f) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.7f;
                npc->velocity.y *= 0.7f;
            }
        } else if (npc->velocity.x < 0.5f && npc->direction == 1) {
            npc->velocity.x += 0.03f;
            if (npc->velocity.x > 0.5f)
                npc->velocity.x = 0.5f;
        } else if (npc->velocity.x > -0.5f && npc->direction == -1) {
            npc->velocity.x -= 0.03f;
            if (npc->velocity.x < -0.5f)
                npc->velocity.x = -0.5f;
        }
        return TR_TICK_OK;
    }
    if (type == 78 || type == 79 || type == 80 || type == 630) {
        /* Mummies. NPC.cs 43979-44003. */
        float num83 = 1.0f, num84 = 0.05f;

        if (npc->life < npc->life_max / 2) {
            num83 = 2.0f;
            num84 = 0.1f;
        }
        if (type == 79 || type == 630)
            num83 *= 1.5f;
        if (npc->velocity.x < 0.0f - num83 || npc->velocity.x > num83) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.7f;
                npc->velocity.y *= 0.7f;
            }
        } else if (npc->velocity.x < num83 && npc->direction == 1) {
            npc->velocity.x += num84;
            if (npc->velocity.x > num83)
                npc->velocity.x = num83;
        } else if (npc->velocity.x > 0.0f - num83 && npc->direction == -1) {
            npc->velocity.x -= num84;
            if (npc->velocity.x < 0.0f - num83)
                npc->velocity.x = 0.0f - num83;
        }
        return TR_TICK_OK;
    }
    if (type == 287) {
        /* NPC.cs 44005-44021. */
        if (npc->velocity.x < 0.0f - 5.0f || npc->velocity.x > 5.0f) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.7f;
                npc->velocity.y *= 0.7f;
            }
        } else if (npc->velocity.x < 5.0f && npc->direction == 1) {
            npc->velocity.x += 0.2f;
            if (npc->velocity.x > 5.0f)
                npc->velocity.x = 5.0f;
        } else if (npc->velocity.x > 0.0f - 5.0f && npc->direction == -1) {
            npc->velocity.x -= 0.2f;
            if (npc->velocity.x < 0.0f - 5.0f)
                npc->velocity.x = 0.0f - 5.0f;
        }
        return TR_TICK_OK;
    }
    if (type == 243) {
        /* NPC.cs 44023-44042. Speeds up as life drops. */
        float num87 = 1.0f;
        float num88 = 0.07f;

        num87 += (1.0f - (float)npc->life / (float)npc->life_max) * 1.5f;
        num88 += (1.0f - (float)npc->life / (float)npc->life_max) * 0.15f;
        if (npc->velocity.x < 0.0f - num87 || npc->velocity.x > num87) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.7f;
                npc->velocity.y *= 0.7f;
            }
        } else if (npc->velocity.x < num87 && npc->direction == 1) {
            npc->velocity.x += num88;
            if (npc->velocity.x > num87)
                npc->velocity.x = num87;
        } else if (npc->velocity.x > 0.0f - num87 && npc->direction == -1) {
            npc->velocity.x -= num88;
            if (npc->velocity.x < 0.0f - num87)
                npc->velocity.x = 0.0f - num87;
        }
        return TR_TICK_OK;
    }
    if (type == 251) {
        /* NPC.cs 44043-44062. Speeds up as life drops. */
        float num87 = 1.0f;
        float num88 = 0.08f;

        num87 += (1.0f - (float)npc->life / (float)npc->life_max) * 2.0f;
        num88 += (1.0f - (float)npc->life / (float)npc->life_max) * 0.2f;
        if (npc->velocity.x < 0.0f - num87 || npc->velocity.x > num87) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.7f;
                npc->velocity.y *= 0.7f;
            }
        } else if (npc->velocity.x < num87 && npc->direction == 1) {
            npc->velocity.x += num88;
            if (npc->velocity.x > num87)
                npc->velocity.x = num87;
        } else if (npc->velocity.x > 0.0f - num87 && npc->direction == -1) {
            npc->velocity.x -= num88;
            if (npc->velocity.x < 0.0f - num87)
                npc->velocity.x = 0.0f - num87;
        }
        return TR_TICK_OK;
    }
    if (type == 386) {
        /* NPC.cs 44063-44085. */
        if (npc->ai[2] > 0.0f) {
            if (npc->velocity.y == 0.0f)
                npc->velocity.x *= 0.8f;
        } else {
            if (npc->velocity.x < 0.0f - 1.5f || npc->velocity.x > 1.5f) {
                if (npc->velocity.y == 0.0f) {
                    npc->velocity.x *= 0.7f;
                    npc->velocity.y *= 0.7f;
                }
            } else if (npc->velocity.x < 1.5f && npc->direction == 1) {
                npc->velocity.x += 0.15f;
                if (npc->velocity.x > 1.5f)
                    npc->velocity.x = 1.5f;
            } else if (npc->velocity.x > 0.0f - 1.5f && npc->direction == -1) {
                npc->velocity.x -= 0.15f;
                if (npc->velocity.x < 0.0f - 1.5f)
                    npc->velocity.x = 0.0f - 1.5f;
            }
        }
        return TR_TICK_OK;
    }
    if (type == 460) {
        /* Butcher walk, faster when hurt. NPC.cs 44087-44134. */
        float num93 = 3.0f;
        float num94 = 0.1f;
        float ax = fabsf(npc->velocity.x);

        if (ax > 2.0f) num94 *= 0.8f;
        if ((double)ax > 2.5) num94 *= 0.8f;
        if (ax > 3.0f) num94 *= 0.8f;
        if ((double)ax > 3.5) num94 *= 0.8f;
        if (ax > 4.0f) num94 *= 0.8f;
        if ((double)ax > 4.5) num94 *= 0.8f;
        if (ax > 5.0f) num94 *= 0.8f;
        if ((double)ax > 5.5) num94 *= 0.8f;
        num93 += (1.0f - (float)npc->life / (float)npc->life_max) * 3.0f;
        if (npc->velocity.x < 0.0f - num93 || npc->velocity.x > num93) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.7f;
                npc->velocity.y *= 0.7f;
            }
        } else if (npc->velocity.x < num93 && npc->direction == 1) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.93f;
            npc->velocity.x += num94;
            if (npc->velocity.x > num93)
                npc->velocity.x = num93;
        } else if (npc->velocity.x > 0.0f - num93 && npc->direction == -1) {
            if (npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.93f;
            npc->velocity.x -= num94;
            if (npc->velocity.x < 0.0f - num93)
                npc->velocity.x = 0.0f - num93;
        }
        return TR_TICK_OK;
    }
    if (type == 508 || type == 580 || type == 582) {
        /* Antlion chargers. NPC.cs 44135-44182. gravity is the value
         * UpdateNPC_UpdateGravity set this tick. */
        float num95 = 2.5f;
        float num96 = 10.0f;
        float num97 = fabsf(npc->velocity.x);
        float grav = npc->vanilla_gravity;

        if (type == 582) {
            num95 = 2.25f;
            num96 = 7.0f;
            if (num97 > 2.5f) {
                num95 = 3.0f;
                num96 += 75.0f;
            } else if (num97 > 2.0f) {
                num95 = 2.75f;
                num96 += 55.0f;
            }
        } else if (num97 > 2.75f) {
            num95 = 3.5f;
            num96 += 80.0f;
        } else if ((double)num97 > 2.25) {
            num95 = 3.0f;
            num96 += 60.0f;
        }
        if ((double)fabsf(npc->velocity.y) < 0.5) {
            if (npc->velocity.x > 0.0f && npc->direction < 0) {
                npc->velocity.x *= 0.95f;
                npc->velocity.y *= 0.95f;
            }
            if (npc->velocity.x < 0.0f && npc->direction > 0) {
                npc->velocity.x *= 0.95f;
                npc->velocity.y *= 0.95f;
            }
        }
        if (fabsf(npc->velocity.y) > grav)
            num96 *= type == 582 ? 2.0f : 3.0f;
        if (npc->velocity.x <= 0.0f && npc->direction < 0) {
            npc->velocity.x = (npc->velocity.x * num96 - num95) / (num96 + 1.0f);
        } else if (npc->velocity.x >= 0.0f && npc->direction > 0) {
            npc->velocity.x = (npc->velocity.x * num96 + num95) / (num96 + 1.0f);
        } else {
            const tr_tick_player_t *tp;

            if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
                return fail_line(sim, 44178);
            tp = &sim->players[npc->target];
            if (fabsf(npc_center_x(npc) - pl_center_x(tp)) > 20.0f
                && fabsf(npc->velocity.y) <= grav) {
                npc->velocity.x *= 0.99f;
                npc->velocity.x += (float)npc->direction * 0.025f;
            }
        }
        return TR_TICK_OK;
    }
    if (type == 391 || type == 427 || type == 415 || type == 419
        || type == 518 || type == 532) {
        /* NPC.cs 44188-44229 (critters lane). */
        float num99 = 5.0f, num100 = 0.25f, num101 = 0.7f;
        if (type == 427) {
            num99 = 6.0f; num100 = 0.2f; num101 = 0.8f;
        } else if (type == 415) {
            num99 = 4.0f; num100 = 0.1f; num101 = 0.95f;
        } else if (type == 419) {
            num99 = 6.0f; num100 = 0.15f; num101 = 0.85f;
        } else if (type == 518) {
            num99 = 5.0f; num100 = 0.1f; num101 = 0.95f;
        } else if (type == 532) {
            num99 = 5.0f; num100 = 0.15f; num101 = 0.98f;
        }
        if (npc->velocity.x < 0.0f - num99 || npc->velocity.x > num99) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= num101;
                npc->velocity.y *= num101;
            }
        } else if (npc->velocity.x < num99 && npc->direction == 1) {
            npc->velocity.x += num100;
            if (npc->velocity.x > num99)
                npc->velocity.x = num99;
        } else if (npc->velocity.x > 0.0f - num99 && npc->direction == -1) {
            npc->velocity.x -= num100;
            if (npc->velocity.x < 0.0f - num99)
                npc->velocity.x = 0.0f - num99;
        }
        return TR_TICK_OK;
    }
    if ((type >= 430 && type <= 436) || type == 494 || type == 495
        || type == 591) {
        /* Arm-swinging zombies and skeletons. NPC.cs 44233-44274. */
        if (npc->ai[2] == 0.0f) {
            float num102 = 1.0f;
            tr_tick_player_t *pl;

            npc->damage = npc->def_damage;
            num102 *= 1.0f + (1.0f - npc->scale);
            if (npc->velocity.x < 0.0f - num102 || npc->velocity.x > num102) {
                if (npc->velocity.y == 0.0f) {
                    npc->velocity.x *= 0.8f;
                    npc->velocity.y *= 0.8f;
                }
            } else if (npc->velocity.x < num102 && npc->direction == 1) {
                npc->velocity.x += 0.07f;
                if (npc->velocity.x > num102)
                    npc->velocity.x = num102;
            } else if (npc->velocity.x > 0.0f - num102 && npc->direction == -1) {
                npc->velocity.x -= 0.07f;
                if (npc->velocity.x < 0.0f - num102)
                    npc->velocity.x = 0.0f - num102;
            }
            pl = player_at(sim, npc->target);
            if (!pl)
                return fail_line(sim, 44252);
            if (npc->velocity.y == 0.0f
                && (!is_it_day(sim) || (double)npc->position.y > sim->world.world_surface * 16.0)
                && !pl->dead) {
                float cx = npc->position.x + (float)(npc->width / 2);
                float cy = npc->position.y + (float)(npc->height / 2);
                float pcx = pl->position.x + (float)(pl->width / 2);
                float pcy = pl->position.y + (float)(pl->height / 2);
                float dx = cx - pcx, dy = cy - pcy;
                int32_t num103 = (type >= 494 && type <= 495) ? 42 : 50;
                tr_collision_query_t cq;

                medusa_cq(sim, &cq);
                if ((float)sqrt((double)(dx * dx + dy * dy)) < (float)num103
                    && tr_collision_can_hit(&cq, cx, cy, 1, 1, pcx, pcy, 1, 1)) {
                    npc->velocity.x *= 0.7f;
                    npc->ai[2] = 1.0f;
                }
            }
        } else {
            npc->damage = (int32_t)((double)npc->def_damage * 1.5);
            npc->ai[3] = 1.0f;
            npc->velocity.x *= 0.9f;
            if ((double)fabsf(npc->velocity.x) < 0.1)
                npc->velocity.x = 0.0f;
            npc->ai[2] += 1.0f;
            if (npc->ai[2] >= 20.0f || npc->velocity.y != 0.0f
                || (is_it_day(sim) && (double)npc->position.y < sim->world.world_surface * 16.0))
                npc->ai[2] = 0.0f;
        }
        return TR_TICK_OK;
    }
    if (type == 110 || type == 111 || type == 206 || type == 214
        || type == 215 || type == 216 || type == 290 || type == 291
        || type == 292 || type == 293 || type == 350 || type == 379
        || type == 380 || type == 381 || type == 382
        || (type >= 449 && type <= 452) || type == 468 || type == 481
        || type == 411 || type == 409 || (type >= 498 && type <= 506)
        || type == 424 || type == 426 || type == 520)
        return TR_TICK_OK; /* ranged fighters walk at NPC.cs 45332 */

    /* Default walk. NPC.cs 44277-44333. */
    num104 = 1.0f;
    if (type == 624)
        num104 = 2.5f;
    if (type == 186)
        num104 = 1.1f;
    if (type == 187)
        num104 = 0.9f;
    if (type == 188)
        num104 = 1.2f;
    if (type == 189)
        num104 = 0.8f;
    if (type == 132)
        num104 = 0.95f;
    if (type == 200)
        num104 = 0.87f;
    if (type == 223)
        num104 = 1.05f;
    if (type == 632)
        num104 = 0.8f;
    if (type == 489) {
        /* Blood Zombie speeds up as it closes in. NPC.cs 44306-44313. */
        int32_t bt = npc->target;
        const tr_tick_player_t *bp;
        float bx, by, num105;

        if (bt < 0 || bt >= TR_TICK_SIM_PLAYER_CAP)
            return fail_line(sim, 44307);
        bp = &sim->players[bt];
        bx = pl_center_x(bp) - npc_center_x(npc);
        by = pl_center_y(bp) - (npc->position.y + (float)(npc->height / 2));
        num105 = (float)sqrt((double)(bx * bx + by * by));
        num105 *= 0.0025f;
        if ((double)num105 > 1.5)
            num105 = 1.5f;
        num104 = !expert_mode(sim) ? (2.5f - num105) : (3.0f - num105);
        num104 *= 0.8f;
    }
    if (type == 489 || type == 3 || type == 132 || type == 186 || type == 187
        || type == 188 || type == 189 || type == 200 || type == 223
        || type == 331 || type == 332)
        num104 *= 1.0f + (1.0f - npc->scale);

    if (npc->velocity.x < 0.0f - num104 || npc->velocity.x > num104) {
        if (npc->velocity.y == 0.0f) {
            npc->velocity.x *= 0.8f;
            npc->velocity.y *= 0.8f;
        }
    } else if (npc->velocity.x < num104 && npc->direction == 1) {
        npc->velocity.x += 0.07f;
        if (npc->velocity.x > num104)
            npc->velocity.x = num104;
    } else if (npc->velocity.x > 0.0f - num104 && npc->direction == -1) {
        npc->velocity.x -= 0.07f;
        if (npc->velocity.x < 0.0f - num104)
            npc->velocity.x = 0.0f - num104;
    }
    return TR_TICK_OK;
}

static void ranged_ai2_from_dir(tr_tick_npc_t *npc, float x, float y)
{
    /* Aim frame. NPC.cs 45246-45259 / 45297-45310. */
    if (fabsf(y) > fabsf(x) * 2.0f)
        npc->ai[2] = y > 0.0f ? 1.0f : 5.0f;
    else if (fabsf(x) > fabsf(y) * 2.0f)
        npc->ai[2] = 3.0f;
    else if (y > 0.0f)
        npc->ai[2] = 2.0f;
    else
        npc->ai[2] = 4.0f;
}

static int ranged_fighter(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Ranged fighters: Skeleton Archer 110, Goblin Archer 111, Icy Merman
     * 206, Greek Skeleton 481, Salamanders, Stardust Soldier 411 and the
 * Cultist Archers 379/380 (critters lane).
     * NPC.cs 44852-45375. flag17 is false for all of them; flag16 (keep
     * walking between shots) and the 120..240 aim window are 411's. */
    int32_t type = npc->type;
    int sal = type >= 498 && type <= 506; /* Salamanders (critters lane). */
    int32_t num157 = type == 381 || type == 382 ? 80 : type == 520 ? 15 : type == 291 ? 200
        : type == 292 ? 120 : type == 293 ? 90 : type == 290 ? 30
        : type == 111 ? 180 : (type == 481 ? 100 : (type == 206 ? 50
                     : (type == 214 ? 40 : (type == 215 ? 80
                        : (type == 411 ? 330
                           : (type == 379 || type == 380 ? 80
                              : (type == 424 ? 180 : (type == 426 || type == 409 ? 60 : (type == 350 ? 110 : 70)))))))));
    int32_t num158;
    int flag16 = type == 381 || type == 382 || type == 520; /* NPC.cs 44853. */
    int flag17 = type == 426; /* NPC.cs 44854 (critters lane). */
    int mart = type == 381 || type == 382 || type == 520;
    int sk449 = type >= 449 && type <= 452;
    int flag18 = 1;
    int32_t num155 = -1;
    int32_t num156 = -1;
    int flag19 = 0;
    const tr_tick_player_t *pl;
    int rc;

    if (type == 411) {
        /* NPC.cs 44858-44864: flag18 reads ai[1] before the decrement. */
        flag16 = 1;
        num155 = 120;
        num156 = 120;
        if (npc->ai[1] <= 220.0f)
            flag18 = 0;
    }
    if (npc->ai[1] > 0.0f)
        npc->ai[1] -= 1.0f;
    if (npc->just_hit) {
        npc->ai[1] = 30.0f;
        npc->ai[2] = 0.0f;
    }
    if (type == 216) {
        /* Pirate Captain: every 20th shot is a cannonball. NPC.cs 44927-44932. */
        if (npc->local_ai[2] >= 20.0f)
            flag19 = 1;
        num157 = flag19 ? 60 : 8;
    }
    num158 = type == 411 ? 220 : (type == 424 || type == 426 ? num157 - 1 : num157 / 2);
    if (npc->confused)
        npc->ai[2] = 0.0f;
    if (npc->ai[2] > 0.0f) {
        if (flag18) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[1] == (float)num158) {
            /* NPC.cs 44955-44996. */
            if (type == 216)
                npc->local_ai[2] += 1.0f;
            float num159 = type == 111 ? 9.0f : (sal || type == 206 ? 7.0f
                                                  : (type == 481 ? 8.0f
                                                     : (type == 468 ? 7.5f
                                                        : (type == 214 ? 14.0f
                                                           : (type == 215 ? 16.0f
                                                              : (type == 411 ? 1.0f
                                                                 : 11.0f))))));
            float chx = npc->position.x + (float)npc->width * 0.5f;
            float chy = npc->position.y + (float)npc->height * 0.5f;
            float num160;
            float num161;
            float num162;
            float num163;
            /* NPC.cs 45086-45158. */
            int32_t num164 = type == 111 ? 11 : (sal ? 14 : (type == 481 ? 18
                                                 : (type == 206 ? 37
                                                    : (type == 468 ? 50
                                                       : (type == 214 ? 25
                                                          : (type == 215 ? 40
                                                             : (type == 216 ? (flag19 ? 100 : 30)
                                                                : (type == 379 || type == 380 ? 40
                                                                   : (type == 350 ? 45 : 35)))))))));
            int32_t num165 = type == 111 ? 81 : (sal ? 572 : (type == 481 ? 508
                                                 : (type == 206 ? 177
                                                    : (type == 468 ? 501
                                                       : (type == 214 ? 180
                                                          : (type == 215 ? 82
                                                             : (type == 216 ? (flag19 ? 240 : 180)
                                                                : (type == 379 || type == 380 ? 81
                                                                   : 82))))))));
            float ai1_new = 0.0f;

            /* Martians 381 / 382 / 520, skeleton commandos 290-293, 449-452:
             * NPC.cs 44955-45190. */
            if (type == 290)
                num159 = 9.0f;
            if (type == 293)
                num159 = 4.0f;
            if (type == 382 || sk449)
                num159 = 7.0f;
            if (type == 520)
                num159 = 8.0f;
            if (type == 381) {
                num165 = 436;
                num164 = 24;
            }
            if (type == 382) {
                num165 = 438;
                num164 = 30;
            }
            if (type == 520) {
                num165 = 592;
                num164 = 35;
            }
            if (sk449) {
                num165 = 471;
                num164 = 15;
            }
            if (type == 291) {
                num165 = 302;
                num164 = 100;
            }
            if (type == 290) {
                num165 = 300;
                num164 = 60;
            }
            if (type == 293) {
                num165 = 303;
                num164 = 60;
            }
            if (type == 292) {
                num164 = 50;
                num165 = 180;
            }

            if (type == 426) {
                /* Alien Queen spit. NPC.cs 45156-45159 (critters lane). */
                num165 = 581;
                num164 = attack_damage_for_projectiles(sim, 60.0f, 45.0f);
            }
            if (type == 424) {
                /* Nebula Soldier. NPC.cs 45150-45153 (critters lane). */
                num165 = 573;
                num164 = attack_damage_for_projectiles(sim, 60.0f, 45.0f);
            }
            if (type == 411) {
                /* NPC.cs 45146-45149: StardustSoldierLaser, ai1 = whoAmI. */
                num165 = 537;
                num164 = attack_damage_for_projectiles(sim, 60.0f, 45.0f);
                ai1_new = (float)npc->who_am_i;
            }

            pl = player_at(sim, npc->target);
            if (!pl)
                return fail_line(sim, 45022);
            if (type == 481)
                chy -= 14.0f;
            if (type == 206)
                chy -= 10.0f;
            if (sal)
                chy -= 8.0f;
            if (type == 290)
                chy -= 10.0f;
            if (type == 381 || type == 382)
                chy += 6.0f;
            if (type == 520)
                chy = npc->position.y + 20.0f;
            if (type == 409)
                num159 = 4.0f; /* Twinkle Popper. NPC.cs 44980 (critters lane). */
            if (type == 426) {
                /* NPC.cs 45017-45020 (critters lane). */
                chx += (float)(npc->sprite_direction * 2);
                chy += -12.0f;
                num159 = 7.0f;
            }
            num160 = pl->position.x + (float)pl->width * 0.5f - chx;
            if (type == 481)
                num161 = fabsf(num160)
                    * (float)tr_rng_next_range(&sim->main_rand, -10, 11, 45043u)
                    * 0.0035f;
            else if (sal)
                num161 = fabsf(num160)
                    * (float)tr_rng_next_range(&sim->main_rand, 1, 11, 45046u)
                    * 0.0025f;
            else if (type == 468)
                num161 = fabsf(num160)
                    * (float)tr_rng_next_range(&sim->main_rand, 10, 50, 45040u)
                    * 0.01f;
            else if (sk449)
                num161 = fabsf(num160)
                    * (float)tr_rng_next_range(&sim->main_rand, 10, 50, 45037u)
                    * 0.01f;
            else if (type == 215)
                num161 = fabsf(num160) * 0.08f;
            else if (type == 214 || (type == 216 && !flag19) || type == 291 || type == 292
                     || mart)
                num161 = 0.0f;
            else
                num161 = fabsf(num160) * 0.1f;
            num162 = pl->position.y + (float)pl->height * 0.5f - chy - num161;
            if (type == 291) {
                num160 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45050u) * 0.2f;
                num162 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45051u) * 0.2f;
            } else if (mart) {
                /* NPC.cs 45053-45063. */
                num160 += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 45054u) * 0.4f;
                num162 += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 45055u) * 0.4f;
                num160 *= (float)tr_rng_next_range(&sim->main_rand, 85, 116, 45056u) * 0.01f;
                num162 *= (float)tr_rng_next_range(&sim->main_rand, 85, 116, 45057u) * 0.01f;
                if (type == 520) {
                    num160 += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 45059u) * 0.6f;
                    num162 += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 45060u) * 0.6f;
                    num160 *= (float)tr_rng_next_range(&sim->main_rand, 85, 116, 45061u) * 0.015f;
                    num162 *= (float)tr_rng_next_range(&sim->main_rand, 85, 116, 45062u) * 0.015f;
                }
            } else if (type == 292) {
                /* No jitter here. NPC.cs 45077. */
            } else if (sal) {
                num160 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45070u)
                    * 0.3f;
                num162 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45071u)
                    * 0.3f;
            } else if (type == 481) {
                num160 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45066u)
                    * 0.4f;
                num162 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45067u)
                    * 0.4f;
            } else if (type == 426) {
                num160 += (float)tr_rng_next_range(&sim->main_rand, -30, 31, 45074u) * 0.3f;
                num162 += (float)tr_rng_next_range(&sim->main_rand, -30, 31, 45075u) * 0.3f;
            } else {
                num160 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45078u);
                num162 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45079u);
            }
            if (type == 216 && flag19)
                npc->local_ai[2] = 0.0f; /* NPC.cs 45191-45196 */
            num163 = sqrtf(num160 * num160 + num162 * num162);
            npc->net_update = 1;
            num163 = num159 / num163;
            num160 *= num163;
            num162 *= num163;
            if (type == 426) {
                /* Lead the target. NPC.cs 45201-45213 (critters lane). */
                float rx = (float)tr_f32_to_i32(pl->position.x)
                    + (float)tr_rng_next_double(&sim->main_rand, 45204u) * (float)pl->width;
                float ry = (float)tr_f32_to_i32(pl->position.y)
                    + (float)tr_rng_next_double(&sim->main_rand, 45204u) * (float)pl->height;
                float ivx, ivy, t = 0.0f;
                if (vx_chase(chx, chy, num159, rx, ry, pl->velocity.x, pl->velocity.y, &ivx,
                             &ivy, &t)) {
                    /* Utils.FactorAcceleration. Utils.cs 279-284. */
                    float n = t - 15.0f > 0.0f ? t - 15.0f : 0.0f;
                    num160 = ivx - 0.0f * (n * n) * (1.0f / 2.0f) * (1.0f / t);
                    num162 = ivy - 0.1f * (n * n) * (1.0f / 2.0f) * (1.0f / t);
                }
            }
            chx += num160;
            chy += num162;
            if (type == 290) /* NPC.cs 45217-45218. */
                num164 = attack_damage_for_projectiles(sim, (float)num164, (float)num164 * 0.75f);
            if (type >= 381 && type <= 392) /* NPC.cs 45220-45221. */
                num164 = attack_damage_for_projectiles(sim, (float)num164, (float)num164 * 0.8f);
            if (sim->world.net_mode != 1 && type == 292) {
                /* Four shots. NPC.cs 45224-45234. */
                int32_t k;

                for (k = 0; k < 4; k++) {
                    int32_t slot = -1;
                    float dx = pl->position.x + (float)pl->width * 0.5f - chx;
                    float dy = pl->position.y + (float)pl->height * 0.5f - chy;
                    float m = sqrtf(dx * dx + dy * dy);

                    m = 12.0f / m;
                    dx += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45229u);
                    dy += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45230u);
                    num160 = dx * m;
                    num162 = dy * m;
                    rc = tr_projectile_new(sim, chx, chy, num160, num162, num165, num164, 0.0f,
                                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_projectile_from_npc(sim, npc, slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (sim->world.net_mode != 1 && type == 409) {
                /* A Twinkle hops out. NPC.cs 45245-45248 (critters lane). */
                int32_t slot = -1;
                rc = tr_npc_new(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)),
                                (int32_t)(npc->position.y + (float)(npc->height / 2)), 410,
                                npc->who_am_i, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot >= 0 && slot < 200) {
                    sim->npcs[slot].velocity.x = num160;
                    sim->npcs[slot].velocity.y = -6.0f + num162;
                }
            } else if (sim->world.net_mode != 1 && type == 424) {
                /* Four shots in a fan. NPC.cs 45240-45244 (critters lane). */
                int32_t k;
                for (k = 0; k < 4; k++) {
                    int32_t slot = -1;
                    float vy = (float)(-tr_rng_next_range(&sim->main_rand, 0, 3, 45242u)) * 0.2f - 0.1f;
                    rc = tr_projectile_new(sim,
                                           npc->position.x + (float)(npc->width / 2)
                                               - (float)(npc->sprite_direction * 4),
                                           npc->position.y + (float)(npc->height / 2) + 6.0f,
                                           (float)(-3 + 2 * k) * 0.15f, vy, num165, num164, 0.0f,
                                           sim->world.my_player, 0.0f, (float)npc->who_am_i, 0.0f,
                                           &slot);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_projectile_from_npc(sim, npc, slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (sim->world.net_mode != 1) {
                int32_t slot = -1;

                rc = tr_projectile_new(sim, chx, chy, num160, num162, num165,
                                       num164, 0.0f, sim->world.my_player,
                                       0.0f, ai1_new, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = tr_npc_projectile_from_npc(sim, npc, slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            ranged_ai2_from_dir(npc, num160, num162);
        }
        if ((npc->velocity.y != 0.0f && !flag17) || npc->ai[1] <= 0.0f) {
            npc->ai[2] = 0.0f;
            npc->ai[1] = 0.0f;
        } else if (!flag16 || (num155 != -1 && npc->ai[1] >= (float)num155
                               && npc->ai[1] < (float)(num155 + num156)
                               && (!flag17 || npc->velocity.y == 0.0f))) {
            npc->velocity.x *= 0.9f;
            npc->sprite_direction = npc->direction;
        }
    }
    pl = player_at(sim, npc->target);
    if (!pl)
        return fail_line(sim, 45277);
    if (type == 468 && !sim->world.eclipse) {
        /* NPC.cs 45281-45282: outside an eclipse Dr. Man Fly only walks
         * (flag16 with num155 -1 keeps the walk arm at 45347 open). */
    } else if ((npc->ai[2] <= 0.0f || flag16) && (npc->velocity.y == 0.0f || flag17)
               && npc->ai[1] <= 0.0f && !pl->dead) {
        tr_collision_query_t cq;
        int flag20;

        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        cq.tile_solid = sim->world.tile_solid;
        cq.tile_solid_len = 699;
        cq.tile_solid_top = sim->world.tile_solid_top;
        cq.tile_solid_top_len = 699;
        flag20 = tr_collision_can_hit(&cq, npc->position.x, npc->position.y,
                                      npc->width, npc->height, pl->position.x,
                                      pl->position.y, pl->width, pl->height);
        if (type == 520) /* CanHitLine(Top + (0, 20)). NPC.cs 45287-45288. */
            flag20 = tr_collision_can_hit_line(&cq,
                                               npc->position.x + (float)(npc->width / 2),
                                               npc->position.y + 20.0f, 0, 0, pl->position.x,
                                               pl->position.y, pl->width, pl->height);
        if (pl->stealth == 0.0f && pl->item_animation == 0)
            flag20 = 0;
        if (flag20) {
            float vx = npc->position.x + (float)npc->width * 0.5f;
            float vy = npc->position.y + (float)npc->height * 0.5f;
            float num170 = pl->position.x + (float)pl->width * 0.5f - vx;
            float num171 = fabsf(num170) * 0.1f;
            float num172 = pl->position.y + (float)pl->height * 0.5f - vy - num171;
            float num173;
            float num174 = sk449 ? 200.0f : type == 481 || type == 468 ? 400.0f
                : (sal ? 190.0f : (type == 214 ? 550.0f : (type == 215 ? 800.0f : 700.0f)));

            num170 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45298u);
            num172 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 45299u);
            num173 = sqrtf(num170 * num170 + num172 * num172);
            if (num173 < num174) {
                npc->net_update = 1;
                npc->velocity.x *= 0.5f;
                num173 = 10.0f / num173;
                num170 *= num173;
                num172 *= num173;
                npc->ai[2] = 3.0f;
                npc->ai[1] = (float)num157;
                ranged_ai2_from_dir(npc, num170, num172);
            }
        }
    }
    if (type == 468 && !sim->world.eclipse)
        flag16 = 1; /* NPC.cs 45281-45282 */
    if (npc->ai[2] <= 0.0f
        || (flag16 && (num155 == -1 || !(npc->ai[1] >= (float)num155)
                       || !(npc->ai[1] < (float)(num155 + num156))))) {
        /* NPC.cs 45347-45375. */
        float num175 = type == 214 ? 2.0f : (type == 215 ? 1.5f
                       : (type == 381 || type == 382 || type == 411 || type == 409 ? 2.0f
                       : (type == 426 || type == 520 ? 4.0f : 1.0f)));
        float num176 = type == 214 ? 0.09f : (type == 215 ? 0.08f
                       : (type == 381 || type == 382 || type == 411 || type == 409 ? 0.5f
                       : (type == 426 ? 0.6f : type == 520 ? 1.0f : 0.07f)));
        float num177 = type == 426 ? 0.95f : type == 520 ? 0.7f : 0.8f;
        int flag21 = 0;

        if (type == 381 || type == 382 || type == 520) {
            /* NPC.cs 45382-45391: close martians with line of sight stop. */
            const tr_tick_player_t *tp = player_at(sim, npc->target);
            float ncx = npc->position.x + (float)(npc->width / 2);
            float ncy = npc->position.y + (float)(npc->height / 2);
            float pcx, pcy, d;
            tr_collision_query_t cq2;

            if (!tp)
                return fail_line(sim, 45383);
            pcx = tp->position.x + (float)(tp->width / 2);
            pcy = tp->position.y + (float)(tp->height / 2);
            d = sqrtf((ncx - pcx) * (ncx - pcx) + (ncy - pcy) * (ncy - pcy));
            tr_collision_query_init(&cq2, &sim->ck->world);
            cq2.max_tiles_x = sim->world.max_tiles_x;
            cq2.max_tiles_y = sim->world.max_tiles_y;
            cq2.tile_solid = sim->world.tile_solid;
            cq2.tile_solid_len = 699;
            cq2.tile_solid_top = sim->world.tile_solid_top;
            cq2.tile_solid_top_len = 699;
            if (d < (type == 520 ? 400.0f : 300.0f)
                && tr_collision_can_hit_line(&cq2, ncx, ncy, 0, 0, pcx, pcy, 0, 0)) {
                flag21 = 1;
                npc->ai[3] = 0.0f;
            }
        }
        if (npc->velocity.x < 0.0f - num175 || npc->velocity.x > num175 || flag21) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= num177;
                npc->velocity.y *= num177;
            }
        } else if (npc->velocity.x < num175 && npc->direction == 1) {
            npc->velocity.x += num176;
            if (npc->velocity.x > num175)
                npc->velocity.x = num175;
        } else if (npc->velocity.x > 0.0f - num175 && npc->direction == -1) {
            npc->velocity.x -= num176;
            if (npc->velocity.x < 0.0f - num175)
                npc->velocity.x = 0.0f - num175;
        }
    }
    if (type == 520) {
        /* Walker head aim. NPC.cs 45408-45414. */
        npc->local_ai[2] += 1.0f;
        if (npc->local_ai[2] >= 6.0f) {
            const tr_tick_player_t *tp = player_at(sim, npc->target);
            float dx, dy, inv;

            if (!tp)
                return fail_line(sim, 45411);
            npc->local_ai[2] = 0.0f;
            dx = tp->position.x + (float)(tp->width / 2)
                - (npc->position.x + (float)(npc->width / 2));
            dy = tp->position.y + (float)(tp->height / 2) - (npc->position.y + 20.0f);
            inv = 1.0f / sqrtf(dx * dx + dy * dy);
            npc->local_ai[3] = (float)atan2((double)(dy * inv), (double)(dx * inv));
        }
    }
    return TR_TICK_OK;
}


static int can_stick_to_walls(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.NPCCanStickToWalls. NPC.cs 42375-42392. GetTileSafely: out of
     * world is an empty tile. */
    const tr_world_t *w = &sim->ck->world;
    int32_t num = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
    int32_t num2 = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) / 16;
    int32_t num3 = 0;
    int32_t i;
    int32_t j;

    for (i = num - 1; i <= num + 1; i++) {
        for (j = num2 - 1; j <= num2 + 1; j++) {
            uint16_t ty;
            uint16_t wall;

            if (!tile_in(w, i, j))
                continue;
            wall = w->wall_type ? w->wall_type[tid(w, i, j)] : 0;
            ty = tile_type_at(w, i, j);
            if ((!tile_active(w, i, j) || !main_tile_solid(sim, ty)
                 || tr_tile_sets_platforms(ty))
                && wall > 0) {
                num3++;
                if (num3 > 4)
                    return 1;
            }
        }
    }
    return 0;
}

static int shooter_243_251(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Ice Golem 243 (NPC.cs 44714-44747, Frost Beam 257) and Eyezor 251
     * (44749-44782, Death Laser 83). */
    int golem = npc->type == 243;
    const tr_tick_player_t *pl;
    float num132;
    float cx;
    float pcx;
    tr_collision_query_t cq;

    if (golem) {
        if (npc->just_hit && tr_rng_next_max(&sim->main_rand, 3, 44715u) == 0)
            npc->ai[2] -= (float)tr_rng_next_max(&sim->main_rand, 30, 44716u);
    } else if (npc->just_hit) {
        npc->ai[2] -= (float)tr_rng_next_max(&sim->main_rand, 30, 44751u);
    }
    if (npc->ai[2] < 0.0f)
        npc->ai[2] = 0.0f;
    if (npc->confused)
        npc->ai[2] = 0.0f;
    npc->ai[2] += 1.0f;
    num132 = golem ? (float)tr_rng_next_range(&sim->main_rand, 30, 900, 44725u)
                   : (float)tr_rng_next_range(&sim->main_rand, 60, 1800, 44760u);
    num132 *= (float)npc->life / (float)npc->life_max;
    num132 += golem ? 30.0f : 15.0f;
    if (sim->world.net_mode == 1 || !(npc->ai[2] >= num132) || npc->velocity.y != 0.0f)
        return TR_TICK_OK;
    pl = player_at(sim, npc->target);
    if (!pl)
        return fail_line(sim, golem ? 44728 : 44763);
    if (pl->dead || pl->frozen)
        return TR_TICK_OK;
    cx = npc->position.x + (float)(npc->width / 2);
    pcx = pl->position.x + (float)(pl->width / 2);
    if (!((npc->direction > 0 && cx < pcx) || (npc->direction < 0 && cx > pcx)))
        return TR_TICK_OK;
    medusa_cq(sim, &cq);
    if (!tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                              npc->height, pl->position.x, pl->position.y,
                              pl->width, pl->height))
        return TR_TICK_OK;
    {
        float vx = npc->position.x + (float)npc->width * 0.5f;
        float vy = npc->position.y + (golem ? 20.0f : 12.0f);
        float dx;
        float dy;
        float len;
        int32_t slot = -1;
        int rc;

        vx += (float)((golem ? 10 : 6) * npc->direction);
        dx = pl->position.x + (float)pl->width * 0.5f - vx;
        dy = pl->position.y + (float)pl->height * 0.5f - vy;
        dx += (float)tr_rng_next_range(&sim->main_rand, -40, 41, golem ? 44733u : 44768u);
        if (golem)
            dy += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 44734u);
        else
            dy += (float)tr_rng_next_range(&sim->main_rand, -30, 0, 44769u);
        len = (float)sqrt((double)(dx * dx + dy * dy));
        npc->net_update = 1;
        len = 15.0f / len;
        dx *= len;
        dy *= len;
        vx += dx * 3.0f;
        vy += dy * 3.0f;
        rc = tr_projectile_new(sim, vx, vy, dx, dy, golem ? 257 : 83,
                               golem ? 32 : 30, 0.0f, sim->world.my_player,
                               0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_projectile_from_npc(sim, npc, slot);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[2] = 0.0f;
    }
    return TR_TICK_OK;
}

/* Vortex fighters (critters lane). */
static void vx_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int vx_can_hit_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                              const tr_tick_player_t *tp)
{
    /* Collision.CanHit(Center, 0, 0, player.Center, 0, 0). */
    tr_collision_query_t cq;
    vx_cq(sim, &cq);
    return tr_collision_can_hit(&cq, npc_center_x(npc),
                                npc->position.y + (float)(npc->height / 2), 0, 0,
                                pl_center_x(tp), pl_center_y(tp), 0, 0);
}

static int vx_can_hit_boxes(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                            const tr_tick_player_t *tp)
{
    tr_collision_query_t cq;
    vx_cq(sim, &cq);
    return tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width, npc->height,
                                tp->position.x, tp->position.y, tp->width, tp->height);
}

static void vx_separate(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float push)
{
    int32_t k;
    for (k = 0; k < 200 && k < sim->npc_count; k++) {
        const tr_tick_npc_t *o = &sim->npcs[k];
        if (k == npc->who_am_i || !o->active || o->type != npc->type)
            continue;
        if (fabsf(npc->position.x - o->position.x) + fabsf(npc->position.y - o->position.y)
            < (float)npc->width) {
            if (npc->position.x < o->position.x)
                npc->velocity.x -= push;
            else
                npc->velocity.x += push;
            if (npc->position.y < o->position.y)
                npc->velocity.y -= push;
            else
                npc->velocity.y += push;
        }
    }
}

static int vx_solve_quadratic(float a, float b, float c, float *r1, float *r2)
{
    /* Utils.SolveQuadratic. Utils.cs 287-303. */
    float num = b * b - 4.0f * a * c;
    *r1 = 0.0f;
    *r2 = 0.0f;
    if (num > 0.0f) {
        *r1 = (0.0f - b + (float)sqrt((double)num)) / (2.0f * a);
        *r2 = (0.0f - b - (float)sqrt((double)num)) / (2.0f * a);
        return 1;
    }
    if (num < 0.0f)
        return 0;
    *r1 = *r2 = (0.0f - b + (float)sqrt((double)num)) / (2.0f * a);
    return 1;
}

static int vx_chase(float cx, float cy, float speed, float rx, float ry, float rvx, float rvy,
                    float *ovx, float *ovy, float *otime)
{
    /* Utils.GetChaseResults. Utils.cs 235-277. Returns InterceptionHappens. */
    float vx, vy, num, num2, t, ix, iy, inv;
    if (cx == rx && cy == ry) {
        *ovx = 0.0f;
        *ovy = 0.0f;
        *otime = 0.0f;
        return 1;
    }
    if (speed <= 0.0f)
        return 0;
    vx = cx - rx;
    vy = cy - ry;
    num = (float)sqrt((double)(vx * vx + vy * vy));
    num2 = (float)sqrt((double)(rvx * rvx + rvy * rvy));
    if (num2 == 0.0f) {
        t = num / speed;
        ix = rx;
        iy = ry;
    } else {
        float r3, r4;
        if (!vx_solve_quadratic(speed * speed - num2 * num2, 2.0f * (vx * rvx + vy * rvy),
                                (0.0f - num) * num, &r3, &r4))
            return 0;
        if (r3 < 0.0f && r4 < 0.0f)
            return 0;
        if (r3 > 0.0f && r4 > 0.0f)
            t = r3 < r4 ? r3 : r4;
        else
            t = r3 > r4 ? r3 : r4;
        ix = rx + rvx * t;
        iy = ry + rvy * t;
    }
    /* FNA Vector2 / float multiplies by 1 / divider. */
    *otime = t; /* InterceptionTime. */
    inv = 1.0f / t;
    *ovx = (ix - cx) * inv;
    *ovy = (iy - cy) * inv;
    return 1;
}

static int vx_storm_diver(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *flag)
{
    /* Storm Diver. NPC.cs 44381-44498. */
    const tr_tick_player_t *tp;
    float cx = npc_center_x(npc), cy = npc->position.y + (float)(npc->height / 2);
    int rc;
    if (npc->local_ai[3] == 0.0f) {
        npc->local_ai[3] = 1.0f;
        npc->ai[3] = -120.0f;
    }
    if (npc->velocity.y == 0.0f)
        npc->ai[2] = 0.0f;
    if (npc->velocity.y != 0.0f && npc->ai[2] == 1.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->sprite_direction = -npc->direction;
        if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
            return fail_line(sim, 44391);
        tp = &sim->players[npc->target];
        if (vx_can_hit_centers(sim, npc, tp)) {
            float num107 = 0.3f, num108 = 8.0f, num109 = 0.3f, num110 = 7.0f;
            float num111 = pl_center_x(tp) - (float)(npc->direction * 300) - cx;
            float num112 = tp->position.y + (float)tp->height - npc_bottom_y(npc);
            if (num111 < 0.0f && npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.9f;
            else if (num111 > 0.0f && npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.9f;
            if (num111 < 0.0f && npc->velocity.x > 0.0f - num110)
                npc->velocity.x -= num109;
            else if (num111 > 0.0f && npc->velocity.x < num110)
                npc->velocity.x += num109;
            if (npc->velocity.x > num110)
                npc->velocity.x = num110;
            if (npc->velocity.x < 0.0f - num110)
                npc->velocity.x = 0.0f - num110;
            if (num112 < -20.0f && npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.8f;
            else if (num112 > 20.0f && npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.8f;
            if (num112 < -20.0f && npc->velocity.y > 0.0f - num108)
                npc->velocity.y -= num107;
            else if (num112 > 20.0f && npc->velocity.y < num108)
                npc->velocity.y += num107;
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 44427u) == 0) {
            /* Jetpack flame. NPC.cs 44427-44436. customData = this NPC. */
            float px = cx + (float)(npc->direction * -14) - 1.0f * 4.0f;
            float py = cy + -8.0f - 1.0f * 4.0f;
            float rvx = (1.0f - -1.0f) * (float)tr_rng_next_double(&sim->main_rand, 44430u) + -1.0f;
            float rvy = (1.0f - -1.0f) * (float)tr_rng_next_double(&sim->main_rand, 44430u) + -1.0f;
            float v26x = (float)(npc->direction * -6) * 0.2f + rvx * 0.1f;
            float v26y = 12.0f * 0.2f + rvy * 0.1f;
            float sc = 1.0f + (float)tr_rng_next_double(&sim->main_rand, 44431u) * 0.5f;
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, px, py, 8, 8, 229, v26x, v26y, 100, 0, 0, 0, 0, sc, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", v26x, v26y);
            if (rc != TR_TICK_OK)
                return rc;
            tr_world_dust_custom_set_npc(sim, ds, npc->who_am_i);
        }
        vx_separate(sim, npc, 0.15f);
    } else {
        if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
            return fail_line(sim, 44453);
        tp = &sim->players[npc->target];
        if (pl_center_y(tp) + 100.0f < npc->position.y && vx_can_hit_boxes(sim, npc, tp)) {
            *flag = 1;
            npc->velocity.y = -5.0f;
            npc->ai[2] = 1.0f;
        }
    }
    if (npc->ai[3] < 0.0f)
        npc->ai[3] += 1.0f;
    if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
        return fail_line(sim, 44465);
    tp = &sim->players[npc->target];
    {
        const int32_t num114 = 30, num115 = 10, num116 = 180;
        float pcx = pl_center_x(tp), pcy = pl_center_y(tp);
        if (npc->ai[3] >= 0.0f && npc->ai[3] <= (float)num114) {
            float dx = pcx - cx, dy = pcy - cy, dist;
            int flag12, flag13 = 0;
            dist = (float)sqrt((double)(dx * dx + dy * dy));
            v2_normalize(&dx, &dy);
            flag12 = fabsf(dy) <= fabsf(dx);
            if (dist < 800.0f && flag12) {
                tr_collision_query_t cq;
                vx_cq(sim, &cq);
                flag13 = tr_collision_can_hit_line(&cq, cx, cy, 0, 0, pcx, pcy, 0, 0);
            }
            {
                float v = npc->ai[3] + (float)(flag13 ? 1 : -1);
                npc->ai[3] = v > (float)num114 ? (float)num114 : (v < 0.0f ? 0.0f : v);
            }
        }
        if (npc->ai[3] >= (float)(num114 + 1) && (npc->ai[3] += 1.0f) >= (float)(num114 + num115)) {
            npc->ai[3] = (float)(num114 - num116);
            npc->net_update = 1;
        }
        if (sim->world.net_mode != 1 && npc->ai[3] == (float)num114) {
            const int32_t num117 = 20, num118 = 2;
            float chx = cx + (float)(npc->direction * 30), chy = cy + 2.0f;
            float v28x = pcx - cx, v28y = pcy - cy, ivx, ivy, ivt = 0.0f;
            int32_t dmg, k;
            npc->ai[3] += 1.0f;
            npc->net_update = 1;
            v2_normalize(&v28x, &v28y);
            v28x *= (float)num117;
            v28y *= (float)num117;
            if (v28x != v28x || v28y != v28y) {
                v28x = (float)(npc->direction * num117);
                v28y = 0.0f;
            }
            if (vx_chase(chx, chy, (float)num117, pcx, pcy,
                         tp->velocity.x * 0.5f * (1.0f / (float)num118),
                         tp->velocity.y * 0.5f * (1.0f / (float)num118), &ivx, &ivy,
                         &ivt)) {
                v28x = ivx * (1.0f / (float)num118);
                v28y = ivy * (1.0f / (float)num118);
            }
            dmg = attack_damage_for_projectiles(sim, 75.0f, 50.0f);
            for (k = 0; k < 4; k++) {
                float r = k != 0 ? 1.0f : 0.0f;
                float rx = (0.8f - -0.8f) * (float)tr_rng_next_double(&sim->main_rand, 44491u) + -0.8f;
                float ry = (0.8f - -0.8f) * (float)tr_rng_next_double(&sim->main_rand, 44491u) + -0.8f;
                int32_t slot = -1;
                rc = tr_projectile_new(sim, chx, chy, v28x + rx * r, v28y + ry * r, 577, dmg,
                                       1.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_projectile_from_npc(sim, npc, slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

static int vx_hornet(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *flag)
{
    /* Alien Hornet. NPC.cs 44500-44560. */
    const tr_tick_player_t *tp;
    int rc;
    if (npc->velocity.y == 0.0f) {
        npc->ai[2] = 0.0f;
        npc->rotation = 0.0f;
    } else {
        npc->rotation = npc->velocity.x * 0.1f;
    }
    if (npc->velocity.y != 0.0f && npc->ai[2] == 1.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->sprite_direction = -npc->direction;
        if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
            return fail_line(sim, 44511);
        tp = &sim->players[npc->target];
        if (vx_can_hit_centers(sim, npc, tp)) {
            float num120 = pl_center_x(tp) - npc_center_x(npc);
            float num121 = pl_center_y(tp) - (npc->position.y + (float)(npc->height / 2));
            if (num120 < 0.0f && npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.98f;
            else if (num120 > 0.0f && npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.98f;
            if (num120 < -20.0f && npc->velocity.x > -6.0f)
                npc->velocity.x -= 0.015f;
            else if (num120 > 20.0f && npc->velocity.x < 6.0f)
                npc->velocity.x += 0.015f;
            if (npc->velocity.x > 6.0f)
                npc->velocity.x = 6.0f;
            if (npc->velocity.x < -6.0f)
                npc->velocity.x = -6.0f;
            if (num121 < -20.0f && npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.98f;
            else if (num121 > 20.0f && npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.98f;
            if (num121 < -20.0f && npc->velocity.y > -6.0f)
                npc->velocity.y -= 0.15f;
            else if (num121 > 20.0f && npc->velocity.y < 6.0f)
                npc->velocity.y += 0.15f;
        }
        vx_separate(sim, npc, 0.05f);
    } else {
        if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
            return fail_line(sim, 44554);
        tp = &sim->players[npc->target];
        if (pl_center_y(tp) + 100.0f < npc->position.y && vx_can_hit_boxes(sim, npc, tp)) {
            *flag = 1;
            npc->velocity.y = -5.0f;
            npc->ai[2] = 1.0f;
        }
    }
    return TR_TICK_OK;
}

static int vx_queen(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *flag)
{
    /* Alien Queen. NPC.cs 44562-44645. */
    const tr_tick_player_t *tp;
    float num123 = 6.0f, num124 = 0.2f, num125 = 6.0f;
    float cx = npc_center_x(npc), cy = npc->position.y + (float)(npc->height / 2);
    int rc;
    if (npc->ai[1] > 0.0f && npc->velocity.y > 0.0f) {
        npc->velocity.y *= 0.85f;
        if (npc->velocity.y == 0.0f)
            npc->velocity.y = -0.4f;
    }
    if (npc->velocity.y != 0.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->sprite_direction = npc->direction;
        if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
            return fail_line(sim, 44575);
        tp = &sim->players[npc->target];
        if (vx_can_hit_centers(sim, npc, tp)) {
            float num126 = pl_center_x(tp) - (float)(npc->direction * 300) - cx;
            if (num126 < 40.0f && npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.98f;
            else if (num126 > 40.0f && npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.98f;
            if (num126 < 40.0f && npc->velocity.x > 0.0f - num123)
                npc->velocity.x -= num124;
            else if (num126 > 40.0f && npc->velocity.x < num123)
                npc->velocity.x += num124;
            if (npc->velocity.x > num123)
                npc->velocity.x = num123;
            if (npc->velocity.x < 0.0f - num123)
                npc->velocity.x = 0.0f - num123;
        }
    } else {
        if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
            return fail_line(sim, 44593);
        tp = &sim->players[npc->target];
        if (pl_center_y(tp) + 100.0f < npc->position.y && vx_can_hit_boxes(sim, npc, tp)) {
            *flag = 1;
            npc->velocity.y = 0.0f - num125;
        }
    }
    vx_separate(sim, npc, 0.1f);
    if (tr_rng_next_max(&sim->main_rand, 6, 44612u) == 0 && npc->ai[1] <= 20.0f) {
        int32_t ds = 6000;
        float vx, vy;
        rc = tr_npc_dust_new(sim, cx + (float)(npc->sprite_direction == 1 ? 8 : -20), cy + -20.0f,
                             8, 8, 229, npc->velocity.x, npc->velocity.y, 100, 0, 0, 0, 0, 1.0f,
                             &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        /* FNA Vector2 / float multiplies by 1 / divider. */
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                      vx * (1.0f / 4.0f) + npc->velocity.x * (1.0f / 2.0f),
                                      vy * (1.0f / 4.0f) + npc->velocity.y * (1.0f / 2.0f));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->ai[1] >= 57.0f) {
        int32_t ds = 6000, t = tr_rng_next_max(&sim->main_rand, 2, 44624u) == 0 ? 161 : 229;
        float vx, vy, dx, dy;
        if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
            return fail_line(sim, 44626);
        tp = &sim->players[npc->target];
        rc = tr_npc_dust_new(sim, cx + (float)(npc->sprite_direction == 1 ? 8 : -20), cy + -20.0f,
                             8, 8, t, npc->velocity.x, npc->velocity.y, 100, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        dx = pl_center_x(tp) - cx;
        dy = tp->position.y - cy;
        v2_normalize(&dx, &dy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * (1.0f / 4.0f) + dx,
                                      vy * (1.0f / 4.0f) + dy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 6, 44632u) == 0) {
        int32_t ds = 6000;
        float vx, vy;
        rc = tr_npc_dust_new(sim, cx, cy, 2, 2, 229, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      cx + (float)(npc->sprite_direction == 1 ? 26 : -26), cy + 24.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, vy < 0.0f ? 0.0f : vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int vx_grow(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *ai_done)
{
    /* Alien Larva 428 and Alien Hornet 427 grow up. NPC.cs 43268-43320
     * (critters lane). */
    int32_t t = npc->type, cx = tr_f32_to_i32(npc_center_x(npc));
    int32_t cy = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2));
    tr_collision_query_t cq;
    int solid = 0, rc;
    int32_t chance;
    float lim = t == 428 ? 300.0f : 1200.0f;

    npc->local_ai[0] += 1.0f;
    if (t == 427)
        npc->local_ai[0] += fabsf(npc->velocity.x) / 2.0f;
    if (npc->local_ai[0] >= lim && (t == 428 || sim->world.net_mode != 1)) {
        int32_t x0 = cx / 16 - (t == 428 ? 1 : 2), y0 = cy / 16 - (t == 428 ? 1 : 3);
        vx_cq(sim, &cq);
        if (tr_collision_solid_tiles(&cq, x0, x0 + (t == 428 ? 2 : 4), y0,
                                     y0 + (t == 428 ? 1 : 4), &solid) != 0)
            return fail_line(sim, t == 428 ? 43272 : 43301);
        if (!solid && sim->world.net_mode != 1) {
            rc = tr_npc_transform(sim, npc, t == 428 ? 427 : 426);
            if (rc != TR_TICK_OK)
                return rc;
            npc->life = npc->life_max;
            npc->local_ai[0] = 0.0f;
            *ai_done = 1;
            return TR_TICK_OK;
        }
    }
    if (t == 428) {
        float l = npc->local_ai[0];
        chance = l < 60.0f ? 16 : (l < 120.0f ? 8 : (l < 180.0f ? 4 : (l < 240.0f ? 2 : 1)));
    } else {
        float l = npc->local_ai[0];
        chance = l < 360.0f ? 32 : (l < 720.0f ? 16 : (l < 1080.0f ? 6 : (l < 1440.0f ? 2 : 1)));
    }
    if (tr_rng_next_max(&sim->main_rand, chance, t == 428 ? 43283u : 43312u) == 0) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 229,
                             0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK && t == 428) {
            /* NPC.cs 43289-43292. */
            float px, py, vx, vy, len, dx, dy;
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK) {
                len = (float)sqrt((double)(vx * vx + vy * vy));
                dx = npc_center_x(npc) - px;
                dy = npc->position.y + (float)(npc->height / 2) - py;
                v2_normalize(&dx, &dy);
                vx = dx * len;
                vy = dy * len;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                          px - vx * 5.0f + (float)(npc->direction * 6),
                                          py - vy * 5.0f + 4.0f);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int mid_specials(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *flag)
{
    int32_t t = npc->type;
    /* The light arms do not end the AI; the ranged block (44852) and the
     * rest still run. NPC.cs 44334-44351. */
    if (t >= 277 && t <= 280) {
        int lrc = tr_light_add(sim, (int32_t)npc_center_x(npc) / 16,
                               (int32_t)(npc->position.y + (float)(npc->height / 2)) / 16,
                               0.2f, 0.1f, 0.0f);

        if (lrc != TR_TICK_OK)
            return lrc;
    } else if (t == 520) {
        /* Top + (0, 20). */
        int lrc = tr_light_add_pos(sim, npc_center_x(npc), npc->position.y + 20.0f, 0.3f, 0.3f,
                                   0.7f);

        if (lrc != TR_TICK_OK)
            return lrc;
    } else if (t == 525 || t == 526 || t == 527) {
        /* Top + (0, 15), rgb * scale. */
        float r = t == 525 ? 0.7f * 0.5f : t == 526 ? 1.0f * 0.4f : 0.6f * 0.4f;
        float g = t == 525 ? 1.0f * 0.5f : t == 526 ? 1.0f * 0.4f : 0.3f * 0.4f;
        float b = t == 525 ? 0.2f * 0.5f : t == 526 ? 0.5f * 0.4f : 1.0f * 0.4f;
        int lrc = tr_light_add_pos(sim, npc_center_x(npc), npc->position.y + 15.0f, r, g, b);

        if (lrc != TR_TICK_OK)
            return lrc;
    }
    if (t == 415) {
        /* Hidden while its rider (416) is mounted. NPC.cs 44353-44361 (critters lane). */
        int32_t n;
        npc->hide = 0;
        for (n = 0; n < 200 && n < sim->npc_count; n++) {
            if (sim->npcs[n].active && sim->npcs[n].type == 416
                && sim->npcs[n].ai[0] == (float)npc->who_am_i) {
                npc->hide = 1;
                break;
            }
        }
        return TR_TICK_OK;
    }
    if (t == 258) {
        /* Mushi Ladybug hop. NPC.cs 44362-44379. */
        const tr_tick_player_t *tp;
        float pcx;

        if (npc->velocity.y != 0.0f) {
            int rc = tr_npc_target_closest(sim, npc, 1);

            if (rc != TR_TICK_OK)
                return rc;
            npc->sprite_direction = npc->direction;
            if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
                return fail_line(sim, 44365);
            tp = &sim->players[npc->target];
            pcx = pl_center_x(tp);
            if (pcx < npc->position.x && npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.95f;
            else if (pcx > npc->position.x + (float)npc->width && npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.95f;
            if (pcx < npc->position.x && npc->velocity.x > -5.0f)
                npc->velocity.x -= 0.1f;
            else if (pcx > npc->position.x + (float)npc->width && npc->velocity.x < 5.0f)
                npc->velocity.x += 0.1f;
        } else {
            tr_collision_query_t cq;

            if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
                return fail_line(sim, 44374);
            tp = &sim->players[npc->target];
            if (pl_center_y(tp) + 50.0f < npc->position.y) {
                tr_collision_query_init(&cq, &sim->ck->world);
                cq.max_tiles_x = sim->world.max_tiles_x;
                cq.max_tiles_y = sim->world.max_tiles_y;
                cq.tile_solid = sim->world.tile_solid;
                cq.tile_solid_len = 699;
                cq.tile_solid_top = sim->world.tile_solid_top;
                cq.tile_solid_top_len = 699;
                if (tr_collision_can_hit(&cq, npc->position.x, npc->position.y,
                                         npc->width, npc->height, tp->position.x,
                                         tp->position.y, tp->width, tp->height)) {
                    *flag = 1;
                    npc->velocity.y = -7.0f;
                }
            }
        }
        return TR_TICK_OK;
    }
    if (t == 425)
        return vx_storm_diver(sim, npc, flag);
    if (t == 427)
        return vx_hornet(sim, npc, flag);
    if (t == 426) {
        /* Falls through to the ranged block at NPC.cs 44852. */
        int qrc = vx_queen(sim, npc, flag);
        if (qrc != TR_TICK_OK)
            return qrc;
    }
    if (t == 185) {
        /* Snow Flinx roll. NPC.cs 44646-44653. */
        if (npc->velocity.y == 0.0f) {
            npc->rotation = 0.0f;
            npc->local_ai[0] = 0.0f;
        } else if (npc->local_ai[0] == 1.0f) {
            npc->rotation += npc->velocity.x * 0.05f;
        }
    } else if (t == 428) {
        /* NPC.cs 44655-44660. */
        if (npc->velocity.y == 0.0f)
            npc->rotation = 0.0f;
        else
            npc->rotation += npc->velocity.x * 0.08f;
    }
    if (t == 159 && sim->world.net_mode != 1) {
        /* Vampire flies off as a bat. NPC.cs 44662-44668. */
        const tr_tick_player_t *vp = player_at(sim, npc->target);
        float dx;
        float dy;

        if (!vp)
            return fail_line(sim, 44664);
        dx = vp->position.x + (float)vp->width * 0.5f
            - (npc->position.x + (float)npc->width * 0.5f);
        dy = vp->position.y + (float)vp->height * 0.5f
            - (npc->position.y + (float)npc->height * 0.5f);
        if ((float)sqrt((double)(dx * dx + dy * dy)) > 300.0f) {
            int trc = tr_npc_transform(sim, npc, 158);

            if (trc != TR_TICK_OK)
                return trc;
        }
    }
    if (sim->world.net_mode != 1) {
        int32_t num131 = -1;

        /* NPC.cs 44670-44712: the expert Corite (163) / Giant Corite (238) /
         * Featherfall (236, 237) spit. */
        if (expert_mode(sim) && npc->target >= 0
            && (t == 163 || t == 238 || t == 236 || t == 237)) {
            tr_tick_player_t *vp = player_at(sim, npc->target);
            tr_collision_query_t cq;
            float cx = npc_center_x(npc);
            float cy = npc->position.y + (float)(npc->height / 2);
            float pcx, pcy;

            if (!vp)
                return fail_line(sim, 44671);
            pcx = pl_center_x(vp);
            pcy = pl_center_y(vp);
            medusa_cq(sim, &cq);
            if (tr_collision_can_hit(&cq, cx, cy, 1, 1, pcx, pcy, 1, 1)) {
                npc->local_ai[0] += 1.0f;
                if (npc->just_hit) {
                    /* NPC.cs 44674. */
                    npc->local_ai[0] -= (float)tr_rng_next_range(&sim->main_rand, 20, 60,
                                                                 44674u);
                    if (npc->local_ai[0] < 0.0f)
                        npc->local_ai[0] = 0.0f;
                }
                /* NPC.cs 44679. */
                if (npc->local_ai[0] > (float)tr_rng_next_range(&sim->main_rand, 180, 900,
                                                                44679u)) {
                    int32_t slot = -1;
                    int rc;
                    float vx = pcx - cx, vy = pcy - cy;

                    npc->local_ai[0] = 0.0f;
                    v2_normalize(&vx, &vy);
                    vx *= 8.0f;
                    vy *= 8.0f;
                    rc = tr_projectile_new(sim, cx, cy, vx, vy, 472,
                                           attack_damage_for_projectiles(sim, 18.0f, 18.0f),
                                           0.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                           &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        if (npc->velocity.y == 0.0f) {
            switch (t) {
            case 164: num131 = 165; break;
            case 236: num131 = 237; break;
            case 163: num131 = 238; break;
            case 239: num131 = 240; break;
            case 530: num131 = 531; break;
            default: break;
            }
            if (num131 != -1 && can_stick_to_walls(sim, npc)) {
                int rc = tr_npc_transform(sim, npc, num131);

                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (t == 243 || t == 251) {
        int src = shooter_243_251(sim, npc);

        if (src != TR_TICK_OK)
            return src;
    }
    if (t == 386) {
        /* Martian Engineer builds Tesla Turrets (387). NPC.cs 44784-44831. */
        if (npc->confused) {
            npc->ai[2] = -60.0f;
        } else {
            int32_t c386 = 0, c387 = 0, k;
            if (npc->ai[2] < 60.0f)
                npc->ai[2] += 1.0f;
            for (k = 0; k < sim->npc_count && k < 200; k++) {
                if (!sim->npcs[k].active)
                    continue;
                if (sim->npcs[k].type == 386) c386++;
                if (sim->npcs[k].type == 387) c387++;
            }
            if (npc->ai[2] > 0.0f && c387 >= 4 * c386)
                npc->ai[2] = 0.0f;
            if (npc->just_hit)
                npc->ai[2] = -30.0f;
            if (npc->ai[2] == 30.0f) {
                const tr_world_t *w = &sim->ck->world;
                int32_t n144 = (int32_t)npc->position.x / 16, n145 = (int32_t)npc->position.y / 16;
                int32_t n146 = n144, n147 = n145, n148 = 5, n149 = 0, n150 = 2, n151 = 0;
                int flag14 = 0;
                tr_collision_query_t cq;

                medusa_cq(sim, &cq);
                while (!flag14 && n149 < 100) {
                    int32_t n152, n153;
                    n149++;
                    n152 = tr_rng_next_range(&sim->main_rand, n144 - n148, n144 + n148, 44810u);
                    for (n153 = tr_rng_next_range(&sim->main_rand, n145 - n148, n145 + n148, 44811u);
                         n153 < n145 + n148; n153++) {
                        size_t id;
                        int solid = 0;
                        if (!((n153 < n145 - n150 || n153 > n145 + n150 || n152 < n144 - n150
                               || n152 > n144 + n150)
                              && (n153 < n147 - n151 || n153 > n147 + n151 || n152 < n146 - n151
                                  || n152 > n146 + n151)))
                            continue;
                        if (!tr_worldgen_in_world(n152, n153 - 1, 0, sim->world.max_tiles_x,
                                                  sim->world.max_tiles_y))
                            return fail_line(sim, 44812);
                        id = tr_tile_id(w, n152, n153);
                        if (!((w->state[id].bits & TR_STATE_ACTIVE)
                              && !(w->state[id].bits & TR_STATE_ACTUATED)))
                            continue;
                        {
                            size_t up = tr_tile_id(w, n152, n153 - 1);
                            /* Tile.lava() is the liquid type bits only. Tile.cs 400. */
                            int flag15 = !(w->liquid
                                           && (w->liquid[up].flags & 3u) == (uint8_t)TR_LIQUID_LAVA);
                            uint16_t tt = w->tile_type[id];
                            if (!flag15 || tt >= 699 || !sim->world.tile_solid[tt])
                                continue;
                            if (tr_collision_solid_tiles(&cq, n152 - 1, n152 + 1, n153 - 4, n153 - 1,
                                                         &solid) != TR_CQ_OK)
                                return fail_line(sim, 44817);
                            if (solid)
                                continue;
                        }
                        {
                            int32_t slot = -1;
                            int rc2 = tr_npc_new(sim, n152 * 16 - npc->width / 2, n153 * 16, 387, 0,
                                                 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                            if (rc2 != TR_TICK_OK)
                                return rc2;
                            if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP)
                                sim->npcs[slot].position.y =
                                    (float)(n153 * 16 - sim->npcs[slot].height);
                        }
                        flag14 = 1;
                        npc->net_update = 1;
                        break;
                    }
                }
            }
            if (npc->ai[2] == 60.0f)
                npc->ai[2] = -120.0f;
        }
    }
    if (t == 389) {
        /* Gigazapper. NPC.cs 44834-44850. */
        if (npc->confused) {
            npc->ai[2] = -60.0f;
        } else {
            if (npc->ai[2] < 20.0f)
                npc->ai[2] += 1.0f;
            if (npc->just_hit)
                npc->ai[2] = -30.0f;
            if (npc->ai[2] == 20.0f && sim->world.net_mode != 1) {
                int32_t slot = -1;
                int rc2;
                npc->ai[2] = (float)(-10 + tr_rng_next_max(&sim->main_rand, 3, 44846u) * -10);
                rc2 = tr_projectile_new(sim, npc->position.x + (float)(npc->width / 2),
                                        npc->position.y + (float)(npc->height / 2) + 8.0f,
                                        (float)(npc->direction * 6), 0.0f, 437, 25, 1.0f,
                                        sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
                    sim->projectiles[slot].original_damage = sim->projectiles[slot].damage;
                    sim->projectiles[slot].banner_id_to_respond_to =
                        tr_item_npc_to_banner(npc->net_id >= -10 ? npc->net_id : npc->type);
                }
            }
        }
    }
    if (t == 110 || t == 111 || t == 206 || (t >= 214 && t <= 216) || t == 468
        || t == 481 || (t >= 498 && t <= 506) || t == 411 || t == 379 || t == 380
        || t == 424 || t == 426 || t == 409
        /* Martians and skeleton commandos (npc-combat lane). */
        || (t >= 290 && t <= 293) || t == 381 || t == 382 || (t >= 449 && t <= 452)
        || t == 520
        /* Elf Archer: num157 110 (NPC.cs 44884), num164 45 (45098). */
        || t == 350)
        return ranged_fighter(sim, npc);
    if (t == 110 || t == 111 || t == 206 || t == 214 || t == 215 || t == 216
        || t == 290 || t == 291 || t == 292 || t == 293 || t == 350
        || t == 379 || t == 380 || t == 381 || t == 382
        || (t >= 449 && t <= 452) || t == 468 || t == 481 || t == 411
        || t == 409 || (t >= 498 && t <= 506) || t == 424 || t == 426
        || t == 520)
        return fail_line(sim, 44852);
    if (t == 109) {
        /* Clown bombs. NPC.cs 45418-45438. */
        const tr_tick_player_t *tp = player_at(sim, npc->target);
        if (!tp)
            return fail_line(sim, 45418);
        if (sim->world.net_mode != 1 && !tp->dead) {
            if (npc->just_hit)
                npc->ai[2] = 0.0f;
            npc->ai[2] += 1.0f;
            if (npc->ai[2] > 60.0f) {
                float vx = npc->position.x + (float)npc->width * 0.5f
                    - (float)(npc->direction * 24);
                float vy = npc->position.y + 4.0f;
                int any378 = 0;
                int32_t k, slot = -1;
                int rc2;

                for (k = 0; k < sim->npc_count && k < TR_TICK_SIM_NPC_CAP; k++)
                    if (sim->npcs[k].active && sim->npcs[k].type == 378)
                        any378 = 1;
                if (tr_rng_next_max(&sim->main_rand, 5, 45425u) != 0 || any378) {
                    int32_t n178 = tr_rng_next_range(&sim->main_rand, 3, 8, 45426u) * npc->direction;
                    int32_t n179 = tr_rng_next_range(&sim->main_rand, -8, -5, 45427u);
                    rc2 = tr_projectile_new(sim, vx, vy, (float)n178, (float)n179, 75, 80, 0.0f,
                                            sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                    if (rc2 != TR_TICK_OK)
                        return rc2;
                    if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
                        sim->projectiles[slot].original_damage = sim->projectiles[slot].damage;
                        sim->projectiles[slot].banner_id_to_respond_to =
                            tr_item_npc_to_banner(npc->net_id >= -10 ? npc->net_id : npc->type);
                        sim->projectiles[slot].time_left = 300;
                    }
                    npc->ai[2] = 0.0f;
                } else {
                    npc->ai[2] = -120.0f;
                    rc2 = tr_npc_new(sim, tr_f32_to_i32(vx), tr_f32_to_i32(vy), 378, 0, 0.0f, 0.0f,
                                     0.0f, 0.0f, 255, &slot);
                    if (rc2 != TR_TICK_OK)
                        return rc2;
                }
            }
        }
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static int bash_door(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t tx,
                     int32_t ty, int32_t num56)
{
    /* Fighter at a closed door or tall gate. NPC.cs 45565-45631. */
    const tr_world_t *w = &sim->ck->world;
    int32_t type = npc->type;
    int flag23;
    int flag24 = 0;
    int flag25 = 0;
    int32_t num196 = 5;
    int rc;

    npc->ai[2] += 1.0f;
    npc->ai[3] = 0.0f;
    if (npc->ai[2] < 60.0f)
        return TR_TICK_OK;
    flag23 = type == 3 || type == 430 || type == 590 || type == 331
        || type == 332 || type == 132 || type == 161 || type == 186
        || type == 187 || type == 188 || type == 189 || type == 200
        || type == 223 || type == 320 || type == 321 || type == 319
        || type == 21 || type == 324 || type == 323 || type == 322
        || type == 44 || type == 196 || type == 167 || type == 77
        || type == 197 || type == 202 || type == 203 || type == 449
        || type == 450 || type == 451 || type == 452 || type == 481
        || type == 201 || type == 635;
    {
        const tr_tick_player_t *pl = player_at(sim, npc->target);

        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented door target NPC.cs 45570");
        if (zone_graveyard(pl)
            && tr_rng_next_max(&sim->main_rand, 60, 45570u) == 0)
            flag24 = 1;
    }
    if ((!sim->world.blood_moon || sim->world.get_good_world) && !flag24 && flag23)
        npc->ai[1] = 0.0f;
    npc->velocity.x = 0.5f * (float)(-npc->direction);
    if (tile_type_at(w, tx, ty) == 388)
        num196 = 2;
    npc->ai[1] += (float)num196;
    if (type == 27)
        npc->ai[1] += 1.0f;
    if (type == 31 || type == 294 || type == 295 || type == 296)
        npc->ai[1] += 6.0f;
    npc->ai[2] = 0.0f;
    if (npc->ai[1] >= 10.0f) {
        flag25 = 1;
        npc->ai[1] = 10.0f;
    }
    if (type == 460)
        flag25 = 1;
    rc = tr_tick_kill_tile_fail(sim, tx, ty);
    if (rc != TR_TICK_OK)
        return rc;
    if (!flag25 || sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (type == 26)
        return tr_tick_kill_tile(sim, tx, ty);
    if (closed_door(w, tx, ty)) {
        int opened = 0;

        rc = tr_world_open_door(sim, tx, ty, npc->direction, &opened);
        if (rc != TR_TICK_OK)
            return rc;
        if (!opened) {
            npc->ai[3] = (float)num56;
            npc->net_update = 1;
        }
    }
    if (tile_type_at(w, tx, ty) == 388) {
        /* NPC.cs 45615-45620: WorldGen.ShiftTallGate(closing: false). */
        int shifted = 0;

        rc = tr_world_shift_tall_gate(sim, tx, ty, 0, 0, &shifted);
        if (rc != TR_TICK_OK)
            return rc;
        if (!shifted) {
            npc->ai[3] = (float)num56;
            npc->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

static int jump_and_step(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int flag,
                         int flag5, int flag6, int flag8, int32_t num56)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t type = npc->type;
    int32_t num181, num182, num183, num184, num185, num186, num187;
    int flag22;
    int ns;
    int32_t num188;
    tr_tick_vec2_t vector39;
    int32_t num189, num190;
    int32_t num194, num195;
    int32_t num197;
    tr_tick_player_t *pl;

    /* Ground probe. NPC.cs 45440-45468. Integer divide after conv.i4. */
    if (npc->velocity.y == 0.0f || flag) {
        num181 = tr_f32_to_i32(npc->position.y + (float)npc->height + 7.0f) / 16;
        num182 = tr_f32_to_i32(npc->position.y - 9.0f) / 16;
        num183 = tr_f32_to_i32(npc->position.x) / 16;
        num184 = tr_f32_to_i32(npc->position.x + (float)npc->width) / 16;
        num185 = tr_f32_to_i32(npc->position.x + 8.0f) / 16;
        num186 = tr_f32_to_i32(npc->position.x + (float)npc->width - 8.0f) / 16;
        flag22 = 0;
        for (num187 = num185; num187 <= num186; num187++) {
            if (num187 >= num183 && num187 <= num184 && !tile_in(w, num187, num181)) {
                flag22 = 1;
                continue;
            }
            ns = nactive_solid(sim, num187, num182);
            if (ns < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented tileSolid OOB NPC.cs 45454");
            if (ns) {
                flag5 = 0;
                break;
            }
            ns = nactive_solid(sim, num187, num181);
            if (ns < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented tileSolid OOB NPC.cs 45459");
            if (!flag22 && num187 >= num183 && num187 <= num184 && ns)
                flag5 = 1;
        }
        if (!flag5 && npc->velocity.y < 0.0f)
            npc->velocity.y = 0.0f;
        if (flag22)
            return TR_TICK_OK;
    }

    if (type == 428)
        flag5 = 0;

    /* Step up. NPC.cs 45473-45529. */
    if (npc->velocity.y >= 0.0f && (type != 580 || npc->direction_y != 1)) {
        num188 = 0;
        if (npc->velocity.x < 0.0f)
            num188 = -1;
        if (npc->velocity.x > 0.0f)
            num188 = 1;
        vector39 = npc->position;
        vector39.x += npc->velocity.x;
        num189 = tr_f32_to_i32((vector39.x + (float)(npc->width / 2)
                                + (float)((npc->width / 2 + 1) * num188)) / 16.0f);
        num190 = tr_f32_to_i32((vector39.y + (float)npc->height - 1.0f) / 16.0f);
        if (tr_worldgen_in_world(num189, num190, 4, sim->world.max_tiles_x,
                                 sim->world.max_tiles_y)) {
            int a0, a1, a2, a3, a4, aside;
            int s0, s1, s2, s3, s4, sside;
            int st0, st1, st2, st3, st4;
            int ts0, ts1;
            int hb0, hb1;
            if (!tile_in(w, num189, num190) || !tile_in(w, num189, num190 - 1)
                || !tile_in(w, num189, num190 - 2)
                || !tile_in(w, num189, num190 - 3)
                || !tile_in(w, num189, num190 + 1)
                || !tile_in(w, num189 - num188, num190 - 3)
                || !tile_in(w, num189, num190 - 4)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented step-up tile OOB NPC.cs 45486");
            }
            a0 = tile_nactive(w, num189, num190);
            a1 = tile_nactive(w, num189, num190 - 1);
            a2 = tile_nactive(w, num189, num190 - 2);
            a3 = tile_nactive(w, num189, num190 - 3);
            a4 = tile_nactive(w, num189, num190 - 4);
            aside = tile_nactive(w, num189 - num188, num190 - 3);
            s0 = main_tile_solid(sim, (int32_t)tile_type_at(w, num189, num190));
            s1 = main_tile_solid(sim, (int32_t)tile_type_at(w, num189, num190 - 1));
            s2 = main_tile_solid(sim, (int32_t)tile_type_at(w, num189, num190 - 2));
            s3 = main_tile_solid(sim, (int32_t)tile_type_at(w, num189, num190 - 3));
            s4 = main_tile_solid(sim, (int32_t)tile_type_at(w, num189, num190 - 4));
            sside = main_tile_solid(sim, (int32_t)tile_type_at(w, num189 - num188, num190 - 3));
            st0 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num189, num190));
            st1 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num189, num190 - 1));
            st2 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num189, num190 - 2));
            st3 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num189, num190 - 3));
            st4 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num189, num190 - 4));
            ts0 = tile_top_slope(w, num189, num190);
            ts1 = tile_top_slope(w, num189, num190 - 1);
            hb0 = tile_half(w, num189, num190);
            hb1 = tile_half(w, num189, num190 - 1);
            if (s0 < 0 || s1 < 0 || s2 < 0 || s3 < 0 || s4 < 0 || sside < 0
                || st0 < 0 || st1 < 0 || st2 < 0 || st3 < 0 || st4 < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented tileSolid OOB NPC.cs 45504");
            if ((float)(num189 * 16) < vector39.x + (float)npc->width
                && (float)(num189 * 16 + 16) > vector39.x
                && ((a0 && !ts0 && !ts1 && s0 && !st0) || (hb1 && a1))
                && (!a1 || !s1 || st1 || (hb1 && (!a4 || !s4 || st4)))
                && (!a2 || !s2 || st2)
                && (!a3 || !s3 || st3)
                && (!aside || !sside)) {
                float num191 = (float)(num190 * 16);
                if (hb0)
                    num191 += 8.0f;
                if (hb1)
                    num191 -= 8.0f;
                if (num191 < vector39.y + (float)npc->height) {
                    float num192 = vector39.y + (float)npc->height - num191;
                    float num193 = 16.1f;
                    if (type == 163 || type == 164 || type == 236
                        || type == 239 || type == 530)
                        num193 += 8.0f;
                    if (num192 <= num193) {
                        npc->gfx_off_y += npc->position.y + (float)npc->height - num191;
                        npc->position.y = num191 - (float)npc->height;
                        if (num192 < 9.0f)
                            npc->step_speed = 1.0f;
                        else
                            npc->step_speed = 2.0f;
                    }
                }
            }
        }
    }

    if (!flag5)
        goto not_ground;

    num194 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)
                            + (float)(15 * npc->direction)) / 16.0f);
    num195 = tr_f32_to_i32((npc->position.y + (float)npc->height - 15.0f) / 16.0f);
    if (type == 109 || type == 163 || type == 164 || type == 199 || type == 236
        || type == 239 || type == 257 || type == 258 || type == 290
        || type == 391 || type == 425 || type == 427 || type == 426
        || type == 580 || type == 508 || type == 415 || type == 530
        || type == 532 || type == 582)
        num194 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)
                                + (float)((npc->width / 2 + 16) * npc->direction))
                               / 16.0f);

    if (!tile_in(w, num194, num195) || !tile_in(w, num194, num195 - 1)
        || !tile_in(w, num194, num195 - 2) || !tile_in(w, num194, num195 - 3)
        || !tile_in(w, num194, num195 + 1)
        || !tile_in(w, num194 + npc->direction, num195 - 1)
        || !tile_in(w, num194 + npc->direction, num195 + 1)
        || !tile_in(w, num194 - npc->direction, num195 + 1))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented jump tile OOB NPC.cs 45537");

    /* halfBrick() on (num194, num195+1) is a discarded call. NPC.cs 45561. */

    if (tile_nactive(w, num194, num195 - 1)
        && (closed_door(w, num194, num195 - 1)
            || tile_type_at(w, num194, num195 - 1) == 388)
        && flag8) {
        int rc;

        rc = bash_door(sim, npc, num194, num195 - 1, num56);
        if (rc != TR_TICK_OK)
            return rc;
        goto door_done;
    }

    num197 = npc->sprite_direction;
    if (type == 425)
        num197 *= -1;

    if ((npc->velocity.x < 0.0f && num197 == -1)
        || (npc->velocity.x > 0.0f && num197 == 1)) {
        int s_m2, s_m3, s_m1, s0, s_p1, s_dir_p1;
        s_m2 = nactive_solid(sim, num194, num195 - 2);
        s_m3 = nactive_solid(sim, num194, num195 - 3);
        s_m1 = nactive_solid(sim, num194, num195 - 1);
        s0 = nactive_solid(sim, num194, num195);
        s_p1 = nactive_solid(sim, num194, num195 + 1);
        s_dir_p1 = nactive_solid(sim, num194 + npc->direction, num195 + 1);
        if (s_m2 < 0 || s_m3 < 0 || s_m1 < 0 || s0 < 0 || s_p1 < 0 || s_dir_p1 < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented tileSolid OOB NPC.cs 45636");
        if (npc->height >= 32 && s_m2) {
            if (s_m3) {
                npc->velocity.y = -8.0f;
                npc->net_update = 1;
            } else {
                npc->velocity.y = -7.0f;
                npc->net_update = 1;
            }
        } else if (s_m1) {
            if (type == 624) {
                /* NPC.cs 45647-45655. */
                int32_t num198 = (int32_t)(npc->position.y + (float)npc->height) / 16;
                int32_t sx = (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16;
                int32_t sy = num198 - 8;
                npc->velocity.y = -8.0f;
                if (tr_worldgen_in_world(sx, sy, 0, sim->world.max_tiles_x, sim->world.max_tiles_y)) {
                    size_t id = tr_tile_id(w, sx, sy);
                    uint32_t bits = w->state[id].bits;
                    uint16_t tt = w->tile_type[id];
                    if ((bits & TR_STATE_ACTIVE) && tt < 699 && sim->world.tile_solid[tt]
                        && !sim->world.tile_solid_top[tt] && !(bits & TR_STATE_HALF_BLOCK)
                        && !(bits & TR_STATE_SLOPE_MASK) && !(bits & TR_STATE_ACTUATED)) {
                        npc->direction *= -1;
                        npc->sprite_direction = npc->direction;
                        npc->velocity.x = (float)(3 * npc->direction);
                    }
                }
                npc->net_update = 1;
            } else
            npc->velocity.y = -6.0f;
            npc->net_update = 1;
        } else if (npc->position.y + (float)npc->height - (float)(num195 * 16) > 20.0f
                   && s0 && !tile_top_slope(w, num194, num195)) {
            npc->velocity.y = -5.0f;
            npc->net_update = 1;
        } else if (npc->direction_y < 0 && type != 67
                   && (!s_p1) && (!s_dir_p1)) {
            npc->velocity.y = -8.0f;
            npc->velocity.x *= 1.5f;
            npc->net_update = 1;
        } else if (flag8) {
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
        }

        if (npc->velocity.y == 0.0f && flag6 && npc->ai[3] == 1.0f)
            npc->velocity.y = -5.0f;

        if (npc->velocity.y == 0.0f && (expert_mode(sim) || type == 586)) {
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented expert jump player NPC.cs 45679");
            if (pl->position.y + (float)pl->height < npc->position.y
                && fabsf(npc_center_x(npc) - pl_center_x(pl))
                   < (float)(pl->width * 3)) {
                /* NPC.cs 45679-45713: expert hop up to a player above. */
                tr_collision_query_t cqx;

                medusa_cq(sim, &cqx);
                if (tr_collision_can_hit(&cqx, npc->position.x, npc->position.y, npc->width,
                                         npc->height, pl->position.x, pl->position.y,
                                         pl->width, pl->height)) {
                    if (type == 586) {
                        /* NPC.cs 45681-45693: jump strength by gap in tiles.
                         * The inner Collision.CanHit repeat (45682) is the
                         * same query evaluated above. */
                        int32_t num199 = (int32_t)(((npc->position.y + (float)npc->height)
                                                    - 16.0f
                                                    - (pl->position.y + (float)pl->height))
                                                   / 16.0f);
                        if (num199 < 14) {
                            if (num199 < 7)
                                npc->velocity.y = -8.8f;
                            else if (num199 < 8)
                                npc->velocity.y = -9.2f;
                            else if (num199 < 9)
                                npc->velocity.y = -9.7f;
                            else if (num199 < 10)
                                npc->velocity.y = -10.3f;
                            else if (num199 < 11)
                                npc->velocity.y = -10.6f;
                            else
                                npc->velocity.y = -11.0f;
                        }
                    }
                    if (npc->velocity.y == 0.0f) {
                        int32_t num200 = 6;

                        if (pl->position.y + (float)pl->height
                            > npc->position.y - (float)(num200 * 16)) {
                            npc->velocity.y = -7.9f;
                        } else {
                            int32_t num201 = (int32_t)(npc_center_x(npc) / 16.0f);
                            int32_t num202 = (int32_t)((npc->position.y + (float)npc->height) / 16.0f) - 1;
                            int32_t num203;

                            for (num203 = num202; num203 > num202 - num200; num203--) {
                                if (tile_nactive(w, num201, num203)
                                    && tr_tile_sets_platforms(tile_type_at(w, num201, num203))) {
                                    npc->velocity.y = -7.9f;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

door_done:
    if ((type == 31 || type == 294 || type == 295 || type == 296 || type == 47
         || type == 77 || type == 104 || type == 168 || type == 196
         || type == 385 || type == 389 || type == 464 || type == 470
         || (type >= 524 && type <= 527))
        && npc->velocity.y == 0.0f) {
        /* NPC.cs 45717-45757. Hop when close to the player and |vx| >= 1.
         * The type 586 arm inside is unreachable from this list. */
        int32_t num204 = 100;
        int32_t num205 = 50;
        float dx;
        float dy;

        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented hop player NPC.cs 45725");
        dx = fabsf(npc->position.x + (float)(npc->width / 2)
                   - (pl->position.x + (float)(pl->width / 2)));
        dy = fabsf(npc->position.y + (float)(npc->height / 2)
                   - (pl->position.y + (float)(pl->height / 2)));
        if (dx < (float)num204 && dy < (float)num205
            && ((npc->direction > 0 && npc->velocity.x >= 1.0f)
                || (npc->direction < 0 && npc->velocity.x <= -1.0f))) {
            npc->velocity.x *= 2.0f;
            if (npc->velocity.x > 3.0f)
                npc->velocity.x = 3.0f;
            if (npc->velocity.x < -3.0f)
                npc->velocity.x = -3.0f;
            npc->velocity.y = -4.0f;
            npc->net_update = 1;
        }
    }
    if (type == 120 && npc->velocity.y < 0.0f)
        npc->velocity.y *= 1.1f; /* NPC.cs 45760-45761 */
    if (type == 287) {
        /* NPC.cs 45763-45772. */
        const tr_tick_player_t *tp = player_at(sim, npc->target);
        if (!tp)
            return fail_line(sim, 45763);
        if (npc->velocity.y == 0.0f
            && fabsf(npc->position.x + (float)(npc->width / 2)
                     - (tp->position.x + (float)(tp->width / 2))) < 150.0f
            && fabsf(npc->position.y + (float)(npc->height / 2)
                     - (tp->position.y + (float)(tp->height / 2))) < 50.0f
            && ((npc->direction > 0 && npc->velocity.x >= 1.0f)
                || (npc->direction < 0 && npc->velocity.x <= -1.0f))) {
            npc->velocity.x = (float)(8 * npc->direction);
            npc->velocity.y = -4.0f;
            npc->net_update = 1;
        }
        if (npc->velocity.y < 0.0f) {
            npc->velocity.x *= 1.2f;
            npc->velocity.y *= 1.1f;
        }
    }
    if (type == 460 && npc->velocity.y < 0.0f) {
        npc->velocity.x *= 1.3f; /* NPC.cs 45774-45777 */
        npc->velocity.y *= 1.1f;
    }
    return TR_TICK_OK;

not_ground:
    if (flag8) {
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_003(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    int32_t type;
    int flag = 0;
    int flag5 = 0;
    int flag6 = 0;
    int flag7 = 0;
    int flag8;
    int flag9;
    int flag10 = 1;
    int32_t num56 = 60;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_003 has no sim");

    type = npc->type;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_003 target slot NPC.cs 42408");

    /* NPC.cs 42408. */
    if (pl->position.y + (float)pl->height
        == npc->position.y + (float)npc->height)
        npc->direction_y = -1;

    {
        int ai_done = 0;

        rc = prefix_special(sim, npc, &ai_done);
        if (rc != TR_TICK_OK) return rc;
        if (ai_done) return TR_TICK_OK;
    }

    if (npc->velocity.x == 0.0f)
        flag6 = 1;
    if (npc->just_hit)
        flag6 = 0;

    /* Lihzahrd 198 -> 199, Nutcracker 348 -> 349 at 55% life. NPC.cs 43375-43379.
     * Transform changes this.type; the rest of the AI reads the new type. */
    if (sim->world.net_mode != 1 && type == 198
        && (double)npc->life <= (double)npc->life_max * 0.55) {
        rc = tr_npc_transform(sim, npc, 199);
        if (rc != TR_TICK_OK)
            return rc;
        type = npc->type;
    }
    if (sim->world.net_mode != 1 && type == 348
        && (double)npc->life <= (double)npc->life_max * 0.55) {
        rc = tr_npc_transform(sim, npc, 349);
        if (rc != TR_TICK_OK)
            return rc;
        type = npc->type;
    }
    if (type == 120) {
        /* Chaos Elemental arrival. NPC.cs 43382-43410 (critters lane). */
        num56 = 180;
        if (npc->ai[3] == -120.0f) {
            float px, py, cx, cy, n57, n58, n59;
            int k;
            npc->velocity.x *= 0.0f;
            npc->velocity.y *= 0.0f;
            npc->ai[3] = 0.0f;
            px = npc->position.x + npc->net_offset.x;
            py = npc->position.y + npc->net_offset.y;
            cx = px + (float)npc->width * 0.5f;
            cy = py + (float)npc->height * 0.5f;
            n57 = npc->old_pos[2].x + (float)npc->width * 0.5f - cx;
            n58 = npc->old_pos[2].y + (float)npc->height * 0.5f - cy;
            n59 = (float)sqrt((double)(n57 * n57 + n58 * n58));
            n59 = 2.0f / n59;
            n57 *= n59;
            n58 *= n59;
            for (k = 0; k < 40; k++) {
                int32_t ds = 6000;
                int rc2 = k < 20
                    ? tr_npc_dust_new(sim, px, py, npc->width, npc->height, 71, n57, n58,
                                      200, 0, 0, 0, 0, 2.0f, &ds)
                    : tr_npc_dust_new(sim, npc->old_pos[2].x, npc->old_pos[2].y,
                                      npc->width, npc->height, 71, -n57, -n58, 200, 0, 0,
                                      0, 0, 2.0f, &ds);
                if (rc2 == TR_TICK_OK)
                    rc2 = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc2 == TR_TICK_OK)
                    rc2 = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 1.0f);
                if (rc2 != TR_TICK_OK)
                    return rc2;
            }
        }
    }

    flag8 = flag8_false(type) ? 0 : 1;
    flag9 = (type == 425 || type == 471) ? 1 : 0;
    switch (type) {
    case 110:
    case 111:
    case 206:
    case 214:
    case 215:
    case 216:
    case 291:
    case 292:
    case 293:
    case 350:
    case 379:
    case 380:
    case 381:
    case 382:
    case 409:
    case 411:
    case 424:
    case 426:
    case 466:
    case 498:
    case 499:
    case 500:
    case 501:
    case 502:
    case 503:
    case 504:
    case 505:
    case 506:
    case 520:
        if (npc->ai[2] > 0.0f)
            flag10 = 0;
        break;
    default:
        break;
    }

    if (!flag9 && flag10) {
        if (npc->velocity.y == 0.0f
            && ((npc->velocity.x > 0.0f && npc->direction < 0)
                || (npc->velocity.x < 0.0f && npc->direction > 0)))
            flag7 = 1;
        if (npc->position.x == npc->old_position.x
            || npc->ai[3] >= (float)num56 || flag7)
            npc->ai[3] += 1.0f;
        else if ((double)fabsf(npc->velocity.x) > 0.9 && npc->ai[3] > 0.0f)
            npc->ai[3] -= 1.0f;
        if (npc->ai[3] > (float)(num56 * 10))
            npc->ai[3] = 0.0f;
        if (npc->just_hit)
            npc->ai[3] = 0.0f;
        if (npc->ai[3] == (float)num56)
            npc->net_update = 1;
        if (hitbox_intersects(npc, pl))
            npc->ai[3] = 0.0f;
    }

    if (type == 463 && sim->world.net_mode != 1) {
        int nrc = nailhead_nails(sim, npc);

        if (nrc != TR_TICK_OK)
            return nrc;
    }
    if (type == 460) {
        /* Butcher: no knockback mid-air. NPC.cs 43540-43545: 0.25f *
         * GameModeInfo.KnockbackToEnemiesMultiplier. */
        float g = npc->vanilla_gravity;

        if (npc->velocity.y < 0.0f - g || npc->velocity.y > g)
            npc->knock_back_resist = 0.0f;
        else
            npc->knock_back_resist = 0.25f * tr_npc_knockback_to_enemies_multiplier(sim);
    }
    if (type == 469) {
        /* The Possessed climbs walls toward the target. NPC.cs 43547-43590:
         * 0.45f * GameModeInfo.KnockbackToEnemiesMultiplier. */
        const tr_world_t *w = &sim->ck->world;
        const tr_tick_player_t *tp;
        int flag11 = 0;
        int32_t cxi = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
        int32_t cyi = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) / 16;
        int32_t ix, iy;

        npc->knock_back_resist = 0.45f * tr_npc_knockback_to_enemies_multiplier(sim);
        if (npc->ai[2] == 1.0f)
            npc->knock_back_resist = 0.0f;
        for (ix = cxi - 1; ix <= cxi + 1 && !flag11; ix++) {
            for (iy = cyi - 1; iy <= cyi + 1; iy++) {
                if (tile_in(w, ix, iy) && w->wall_type[tr_tile_id(w, ix, iy)] > 0) {
                    flag11 = 1;
                    break;
                }
            }
        }
        tp = player_at(sim, npc->target);
        if (!tp)
            return fail_line(sim, 43573);
        if (npc->ai[2] == 0.0f && flag11) {
            if (npc->velocity.y == 0.0f) {
                flag = 1;
                npc->velocity.y = -4.6f;
                npc->velocity.x *= 1.3f;
            } else if (npc->velocity.y > 0.0f && !tp->dead) {
                npc->ai[2] = 1.0f;
            }
        }
        if (flag11 && npc->ai[2] == 1.0f && !tp->dead) {
            tr_collision_query_t pcq;
            float ncx = npc->position.x + (float)(npc->width / 2);
            float ncy = npc->position.y + (float)(npc->height / 2);
            float pcx = pl_center_x(tp), pcy = pl_center_y(tp);

            medusa_cq(sim, &pcq);
            if (tr_collision_can_hit(&pcq, ncx, ncy, 1, 1, pcx, pcy, 1, 1)) {
                float vx = pcx - ncx, vy = pcy - ncy;
                float len = sqrtf(vx * vx + vy * vy);

                v2_normalize(&vx, &vy);
                vx *= 4.5f + len / 300.0f;
                vy *= 4.5f + len / 300.0f;
                npc->velocity.x = (npc->velocity.x * 29.0f + vx) / 30.0f;
                npc->velocity.y = (npc->velocity.y * 29.0f + vy) / 30.0f;
                npc->no_gravity = 1;
                npc->ai[2] = 1.0f;
                return TR_TICK_OK;
            }
        }
        npc->no_gravity = 0;
        npc->ai[2] = 0.0f;
    }
    if (type == 462 && npc->velocity.y == 0.0f) {
        /* Fritz pounce. NPC.cs 43594-43615. */
        const tr_tick_player_t *tp = player_at(sim, npc->target);
        float ncx = npc->position.x + (float)(npc->width / 2);
        float ncy = npc->position.y + (float)(npc->height / 2);
        float dx, dy;

        if (!tp)
            return fail_line(sim, 43594);
        dx = pl_center_x(tp) - ncx;
        dy = pl_center_y(tp) - ncy;
        if (sqrtf(dx * dx + dy * dy) < 150.0f && fabsf(npc->velocity.x) > 3.0f
            && ((npc->velocity.x < 0.0f && ncx > pl_center_x(tp))
                || (npc->velocity.x > 0.0f && ncx < pl_center_x(tp)))) {
            float dyc = ncy - pl_center_y(tp);

            flag = 1;
            npc->velocity.x *= 1.75f;
            npc->velocity.y -= 4.5f;
            if (dyc > 20.0f)
                npc->velocity.y -= 0.5f;
            if (dyc > 40.0f)
                npc->velocity.y -= 1.0f;
            if (dyc > 80.0f)
                npc->velocity.y -= 1.5f;
            if (dyc > 100.0f)
                npc->velocity.y -= 1.5f;
            if (fabsf(npc->velocity.x) > 7.0f) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x = -7.0f;
                else
                    npc->velocity.x = 7.0f;
            }
        }
    }
    if (type == 624 && npc->target < 255) {
        /* Gnomes NPC.cs 43618-43633. */
        const tr_tick_player_t *tp = player_at(sim, npc->target);
        tr_collision_query_t gcq;
        float ncx = npc->position.x + (float)(npc->width / 2);
        float ncy = npc->position.y + (float)(npc->height / 2);
        float tcx, tcy;

        if (!tp)
            return fail_line(sim, 43618);
        tcx = tp->position.x + (float)(tp->width / 2);
        tcy = tp->position.y + (float)(tp->height / 2);
        medusa_cq(sim, &gcq);
        if (!sim->world.remix_world
            && !tr_collision_can_hit(&gcq, npc->position.x, npc->position.y, npc->width,
                                     npc->height, tp->position.x, tp->position.y, tp->width,
                                     tp->height)) {
            float dx = ncx - tcx, dy = ncy - tcy;
            int turn = sim->world.day_time
                && in_a_place_with_wind(sim, npc->position.x, npc->position.y, npc->width,
                                        npc->height);
            npc->ai[3] = (float)num56;
            npc->direction_y = -1;
            if (!turn && (float)sqrt((double)(dx * dx + dy * dy)) > 500.0f) {
                npc->velocity.x *= 0.95f;
                if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
                    npc->velocity.x = 0.0f;
                return TR_TICK_OK;
            }
        } else if (tcy > ncy - 128.0f) {
            npc->ai[3] = 0.0f;
        }
    }

    if (npc->ai[3] < (float)num56 && not_discouraged(sim, npc)) {
        if (npc->shimmer_transparency < 1.0f) {
            if (groan_type(type))
                (void)tr_rng_next_max(&sim->main_rand, 1000, 43637u);
            if ((type == 489 || type == 586))
                (void)tr_rng_next_max(&sim->main_rand, 800, 43640u);
            if ((type == 78 || type == 79 || type == 80 || type == 630))
                (void)tr_rng_next_max(&sim->main_rand, 500, 43643u);
            if (type == 159)
                (void)tr_rng_next_max(&sim->main_rand, 500, 43646u);
            if (type == 162)
                (void)tr_rng_next_max(&sim->main_rand, 500, 43649u);
            if (type == 181)
                (void)tr_rng_next_max(&sim->main_rand, 500, 43652u);
            if (type >= 269 && type <= 280)
                (void)tr_rng_next_max(&sim->main_rand, 1000, 43655u);
        }
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_003 retarget NPC.cs 43659");
        if (npc->direction_y > 0 && pl_center_y(pl) <= npc_bottom_y(npc))
            npc->direction_y = -1;
    } else if (!(npc->ai[2] > 0.0f) || !busy_with_action(type)) {
        if (is_it_day(sim)
            && (double)(npc->position.y / 16.0f) < sim->world.world_surface
            && type != 624 && type != 631) {
            if (npc->time_left > 10)
                npc->time_left = 10;
            npc->despawn_encouraged = 1;
        }
        if (npc->velocity.x == 0.0f) {
            if (npc->velocity.y == 0.0f) {
                npc->ai[0] += 1.0f;
                if (npc->ai[0] >= 2.0f) {
                    npc->direction *= -1;
                    npc->sprite_direction = npc->direction;
                    npc->ai[0] = 0.0f;
                }
            }
        } else {
            npc->ai[0] = 0.0f;
        }
        if (npc->direction == 0)
            npc->direction = 1;
    }

    rc = walk_accel(sim, npc, &flag);
    if (rc != TR_TICK_OK) return rc;
    rc = mid_specials(sim, npc, &flag);
    if (rc != TR_TICK_OK) return rc;

    rc = jump_and_step(sim, npc, flag, flag5, flag6, flag8, num56);
    if (rc != TR_TICK_OK) return rc;

    if (sim->world.net_mode != 1 && type == 120 && npc->ai[3] >= (float)num56) {
        /* Chaos Elemental teleport. NPC.cs 45785-45795 (critters lane). */
        int32_t ti = npc->target;
        const tr_tick_player_t *tp;
        float chx = 0.0f, chy = 0.0f;
        int found = 0;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        tp = &sim->players[ti];
        rc = tr_npc_attempt_teleport_spot(
            sim, npc, tr_f32_to_i32(tp->position.x + (float)(tp->width / 2)) / 16,
            tr_f32_to_i32(tp->position.y + (float)(tp->height / 2)) / 16, 20, 9,
            &chx, &chy, &found);
        if (rc != TR_TICK_OK)
            return rc;
        if (found) {
            npc->position.x = chx * 16.0f - (float)(npc->width / 2);
            npc->position.y = chy * 16.0f - (float)npc->height;
            npc->ai[3] = -120.0f;
            npc->net_update = 1;
        }
    }

    return TR_TICK_OK;
}
