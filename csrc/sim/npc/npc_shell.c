/* Remaining NPC.UpdateNPC shell arms outside AI styles.
 * Oracle: IdleSounds NPC.cs 73522-73590, CheckDrowning 77773-77813,
 * BloodMoonTransformations 74981-75014, GetHurtByOtherNPCs / BeHurtByOtherNPC
 * 75350-75431, extraValue dust 73794-73816, Collision.SwitchTiles 73868 /
 * Collision.cs 2250-2373, TryPortalJumping 77816-77819, tankPet targeting
 * stays in tr_npc_target_closest (NPC.cs 59061-59072).
 *
 * Presentation on the dedicated-server identity (Main.dedServ, netMode 0):
 * UpdateNPC_TeleportVisuals NPC.cs 75153-75192 is a true no-op when
 * teleportTime == 0 (default). UpdateNPC_CastLights 75273-75348 is
 * Lighting.AddLight presentation; type 627 GetColor is zero off-screen so
 * Next(300) does not run. UpdateNPC_UpdateTrails 74022-74108 writes
 * oldPos/oldRot (simulation, already in npc_update.c). TrailingMode < 0 is
 * a no-op set lookup. SoundEngine.PlaySound is skipped under dedServ after
 * argument Next draws. Dust.NewDust screen-culls before RNG (Dust.cs 161-165).
 *
 * Collision.SwitchTiles for NPCs calls Wiring.HitSwitch through wiring.c
 * the same way pressure_plate.c does. */

/* npc-combat per-sim pool ids (tr_tick_sim_pool, tick_sim.h; range 24-39
 * shared with critters, which keeps 32-39):
 *   24 whip control points (ai_style_165.c)    25 NPC edge tiles (npc_collision.c)
 *   26 medusa target list (ai_style_100.c)     27 sign fields (ai_style_017.c)
 *   28 NPC trail arrays (npc_update.c)         29 projectile trails (projectile_new.c)
 *   30 DD2 goblin spots / lights (ai_style_105.c)
 *   31 Moonlord death drama lists (ai_style_077.c) */
#include "terraria/projectile/projectile_ai.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_worldgen.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world/wiring.h"

#include <math.h>
#include <string.h>

static int32_t cs_math_round(double x)
{
    double floor_v;
    double diff;
    int64_t n;

    floor_v = floor(x);
    diff = x - floor_v;
    if (diff > 0.5)
        return (int32_t)(floor_v + 1.0);
    if (diff < 0.5)
        return (int32_t)floor_v;
    n = (int64_t)floor_v;
    if ((n % 2) == 0)
        return (int32_t)n;
    return (int32_t)(n + 1);
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}


int tr_npc_shell_supported_type(int32_t type)
{
    /* Bunny 46 uses aiStyle 7. BloodMoonTransformations runs before AI and
     * SetDefaults to Corrupt/Crimson Bunny (aiStyle 3), which style 3 owns. */
    return type == 46;
}

int tr_npc_idle_sounds(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t t;

    /* IdleSounds. NPC.cs 73522-73590. PlaySound is presentation; Next in
     * the condition and in PlaySound arguments still runs. */
    if (npc->shimmer_transparency > 0.0f)
        return TR_TICK_OK;
    t = npc->type;
    if ((t == 239 || t == 240) && tr_rng_next_max(&sim->main_rand, 900, 73525u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 24, 26, 73526u);
    else if ((t == 62 || t == 156) && tr_rng_next_max(&sim->main_rand, 700, 73527u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 26, 30, 73528u);
    else if (t == 177 && tr_rng_next_max(&sim->main_rand, 600, 73529u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 30, 32, 73530u);
    else if (t == 226 && tr_rng_next_max(&sim->main_rand, 800, 73531u) == 0)
        ; /* PlaySound style 32 is constant. NPC.cs 73531-73532. */
    else if (t == 153)
        (void)tr_rng_next_max(&sim->main_rand, 1000, 73533u);
    else if (npc->wet && (t == 63 || t == 64 || t == 103)
             && tr_rng_next_max(&sim->main_rand, 1000, 73535u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 34, 36, 73536u);
    else if ((t == 198 || t == 199) && tr_rng_next_max(&sim->main_rand, 1000, 73537u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 36, 38, 73538u);
    else if ((t == 170 || t == 180 || t == 171)
             && tr_rng_next_max(&sim->main_rand, 600, 73539u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 38, 41, 73540u);
    else if (t == 250 && tr_rng_next_max(&sim->main_rand, 700, 73541u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 41, 44, 73542u);
    else if (t == 580 && tr_rng_next_max(&sim->main_rand, 800, 73543u) == 0)
        ; /* PlaySound style 44 is constant. NPC.cs 73543-73544. */
    else if (t == 582 && tr_rng_next_max(&sim->main_rand, 800, 73545u) == 0)
        ;
    else if (t == 581 && tr_rng_next_max(&sim->main_rand, 800, 73547u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 44, 47, 73548u);
    else if (t == 508 && tr_rng_next_max(&sim->main_rand, 800, 73549u) == 0)
        ;
    else if (t == 509 && tr_rng_next_max(&sim->main_rand, 800, 73551u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 44, 47, 73552u);
    else if (t == 494 && tr_rng_next_max(&sim->main_rand, 600, 73553u) == 0)
        ;
    else if (t == 467 && tr_rng_next_max(&sim->main_rand, 700, 73555u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 48, 50, 73556u);
    else if (t == 468 && tr_rng_next_max(&sim->main_rand, 700, 73557u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 50, 53, 73558u);
    else if (t == 288 && tr_rng_next_max(&sim->main_rand, 400, 73559u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 53, 55, 73560u);
    else if ((t == 524 || t == 525 || t == 526 || t == 527)
             && tr_rng_next_max(&sim->main_rand, 700, 73561u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 55, 57, 73562u);
    else if ((t == 496 || t == 497) && tr_rng_next_max(&sim->main_rand, 600, 73563u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 57, 59, 73564u);
    else if (t == 389 && tr_rng_next_max(&sim->main_rand, 800, 73565u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 59, 61, 73566u);
    else if (t == 471 && tr_rng_next_max(&sim->main_rand, 600, 73567u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 61, 63, 73568u);
    else if (t == 482 && tr_rng_next_max(&sim->main_rand, 600, 73569u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 63, 66, 73570u);
    else if (t == 388 && tr_rng_next_max(&sim->main_rand, 700, 73571u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 66, 69, 73572u);
    else if (t == 520 && tr_rng_next_max(&sim->main_rand, 800, 73573u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 69, 73, 73574u);
    else if (t == 477)
        (void)tr_rng_next_max(&sim->main_rand, 600, 73575u);
    else if (t == 258 && tr_rng_next_max(&sim->main_rand, 700, 73577u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 74, 78, 73578u);
    else if (t == 252 && tr_rng_next_max(&sim->main_rand, 700, 73579u) == 0)
        ;
    else if (t == 469 && tr_rng_next_max(&sim->main_rand, 700, 73581u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 79, 81, 73582u);
    else if ((t == 253 || t == 82) && tr_rng_next_max(&sim->main_rand, 700, 73583u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 81, 84, 73584u);
    else if (t >= 498 && t <= 506 && tr_rng_next_max(&sim->main_rand, 600, 73585u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 84, 86, 73586u);
    else if (t == 391 && tr_rng_next_max(&sim->main_rand, 700, 73587u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 86, 87, 73588u);
    return TR_TICK_OK;
}

int tr_npc_check_drowning(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;
    int drown;
    int rc;

    /* CheckDrowning. NPC.cs 77773-77813. Dust.NewDust is behind flag and
     * then screen-culled (Dust.cs 161-165). */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    rc = tr_collision_drown_collision(&cq, npc->position.x, npc->position.y,
                                      npc->width, npc->height, 1.0f, 0, &drown);
    if (rc != TR_CQ_OK)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "CheckDrowning DrownCollision NPC.cs 77775");
    if (sim->world.net_mode != 1) {
        if (drown) {
            npc->breath_counter++;
            if (npc->breath_counter >= 7) {
                npc->breath_counter = 0;
                npc->breath--;
                if (npc->breath <= 0) {
                    npc->friendly_regen = 0;
                    npc->breath = 0;
                    npc->life -= 2;
                    if (npc->life % 24 < 2)
                        npc->net_update = 1;
                    if (npc->life <= 0) {
                        npc->life = 1;
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "unimplemented CheckDrowning StrikeNPCNoInteraction NPC.cs 77790");
                    }
                }
            }
        } else {
            npc->breath += 3;
            if (npc->breath > 200)
                npc->breath = 200;
            npc->breath_counter = 0;
        }
    }
    /* NPC.cs 77806-77812: the roll comes before the wet checks. */
    if (drown && tr_rng_next_max(&sim->main_rand, 20, 77806u) == 0
        && !npc->lava_wet && !npc->honey_wet && !npc->shimmer_wet) {
        int32_t ds = 6000;
        int32_t num2 = (npc->type == 369) ? 8 : 0;
        int drc = tr_npc_dust_new(sim, npc->position.x + (float)(10 * npc->direction),
                                 npc->position.y + (float)num2 + 4.0f,
                                 npc->width - 8, 8, 34, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                                 1.2f, &ds);

        if (drc != TR_TICK_OK)
            return drc;
    }
    return TR_TICK_OK;
}

/* TransformVisuals dust for the lunar pairs and the Granite Elemental.
 * NPC.cs 65397-65444 (critters lane). */
static int transform_visuals_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t old_type,
                                  int32_t new_type)
{
    int rc = TR_TICK_OK;
    int k;
    if (old_type == 478 && new_type == 479) {
        for (k = 0; k < 30 && rc == TR_TICK_OK; k++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 238, 0.0f, -2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 65400u) == 0)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        }
        for (k = 0; k < 4 && rc == TR_TICK_OK; k++) {
            int32_t g = k < 3 ? 684 + k : 684 + tr_rng_next_max(&sim->main_rand, 3, 65407u), gs;
            rc = tr_npc_gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                                 npc->velocity.y, g, npc->scale, &gs);
        }
        return rc;
    }
    if (old_type == 406 && new_type == 405) {
        float num3 = (float)tr_rng_next_range(&sim->main_rand, 10, 21, 65410u);
        float num4 = 3.1415927f * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 65411u);
        float cx = npc->position.x + (float)(npc->width / 2);
        float cy = npc->position.y + (float)(npc->height / 2);
        float num5;
        for (num5 = 0.0f; num5 < num3 && rc == TR_TICK_OK; num5 += 1.0f) {
            int32_t ds = 6000;
            double r;
            float vx, vy, sc;
            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 229, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                break;
            r = (double)(num5 * (3.1415927f * 2.0f) / num3 + num4);
            /* Vector2.UnitY.RotatedBy(r). Utils.cs 966-974. */
            vx = 0.0f + (0.0f * (float)cos(r) - 1.0f * (float)sin(r));
            vy = 0.0f + (0.0f * (float)sin(r) + 1.0f * (float)cos(r));
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + vx * 22.0f * (1.0f / 2.0f),
                                      cy + vy * 22.0f * (1.0f / 2.0f));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            sc = 0.6f + (float)tr_rng_next_double(&sim->main_rand, 65418u) * 1.8f;
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", sc);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * sc, vy * sc);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                         (float)tr_rng_next_double(&sim->main_rand, 65420u) * 2.0f);
        }
        return rc;
    }
    if ((old_type == 428 && new_type == 427) || (old_type == 427 && new_type == 426)) {
        int n = old_type == 428 ? 20 : 30;
        for (k = 0; k < n && rc == TR_TICK_OK; k++) {
            int32_t ds = 6000, t;
            float sc;
            if (old_type == 428)
                t = tr_rng_next_max(&sim->main_rand, 2, 65427u) == 0 ? 229 : 240;
            else
                t = tr_rng_next_max(&sim->main_rand, 3, 65437u) == 0 ? 229 : 240;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 t, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            sc = 0.6f + (float)tr_rng_next_double(&sim->main_rand, 65430u) * 1.8f;
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", sc);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.25f);
            if (rc == TR_TICK_OK) {
                /* FNA Vector2 *= float; scale / 2f is a float divide. */
                float m = old_type == 428 ? sc / 2.0f : sc * 0.75f;
                rc = tr_npc_dust_scale_velocity(sim, ds, m, m);
            }
        }
        return rc;
    }
    return TR_TICK_OK;
}

static int npc_transform(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t new_type)
{
    int32_t extra;
    int value_zero;
    int32_t buff_type[20];
    int32_t buff_time[20];
    uint8_t player_interaction[256];
    float shimmer;
    int32_t old_height;
    int32_t old_type;
    int32_t life;
    int32_t life_max;
    tr_tick_vec2_t velocity;
    float px;
    float py;
    int32_t sprite_direction;
    uint8_t spawned_from_statue;
    int32_t who;
    int32_t old_direction_y;
    float gfx_off_y;
    float vanilla_gravity;
    float vanilla_max_fall_speed;
    float step_speed;
    int32_t direction_y;
    int32_t last_interaction;
    uint8_t shimmer_wet, honey_wet;
    tr_tick_vec2_t old_velocity;
    int rc;
    int i;

    /* Transform. NPC.cs 65472-65546. No-op on clients. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    extra = npc->extra_value;
    value_zero = (npc->value == 0.0f) ? 1 : 0;
    memcpy(buff_type, npc->buff_type, sizeof(buff_type));
    memcpy(buff_time, npc->buff_time, sizeof(buff_time));
    memcpy(player_interaction, npc->player_interaction, sizeof(player_interaction));
    shimmer = npc->shimmer_transparency;
    old_height = npc->height;
    old_type = npc->type;
    life = npc->life;
    life_max = npc->life_max;
    velocity = npc->velocity;
    px = npc->position.x;
    py = npc->position.y + (float)old_height;
    sprite_direction = npc->sprite_direction;
    spawned_from_statue = npc->spawned_from_statue;
    who = npc->who_am_i;
    old_direction_y = npc->old_direction_y;
    gfx_off_y = npc->gfx_off_y;
    vanilla_gravity = npc->vanilla_gravity;
    vanilla_max_fall_speed = npc->vanilla_max_fall_speed;
    /* SetDefaults (NPC.cs 2649-2900) writes neither stepSpeed nor
     * directionY; a transform keeps them. */
    step_speed = npc->step_speed;
    direction_y = npc->direction_y;
    /* lastInteraction is a field initializer SetDefaults leaves alone
     * (critters lane). */
    last_interaction = npc->last_interaction;
    /* SetDefaults resets wet, lavaWet, wetCount and shimmering (NPC.cs
     * 2751-2766) but not shimmerWet, honeyWet or oldVelocity (critters lane). */
    shimmer_wet = npc->shimmer_wet;
    honey_wet = npc->honey_wet;
    old_velocity = npc->old_velocity;

    rc = tr_npc_set_defaults_keep_place(sim, npc, new_type);
    if (rc != TR_TICK_OK)
        return rc;
    /* SetDefaultsKeepPlayerInteraction runs ScaleStats. apply_live_scale
     * infers the fixture 0x multipliers (empty world, lifeMax clamp 6). */
    memcpy(npc->player_interaction, player_interaction, sizeof(player_interaction));
    npc->spawned_from_statue = spawned_from_statue;
    npc->sprite_direction = sprite_direction;
    npc->who_am_i = who;
    npc->old_direction_y = old_direction_y;
    npc->gfx_off_y = gfx_off_y;
    npc->vanilla_gravity = vanilla_gravity;
    npc->vanilla_max_fall_speed = vanilla_max_fall_speed;
    npc->step_speed = step_speed;
    npc->direction_y = direction_y;
    npc->last_interaction = last_interaction;
    npc->shimmer_wet = shimmer_wet;
    npc->honey_wet = honey_wet;
    npc->old_velocity = old_velocity;
    npc->position.x = px;
    npc->position.y = py;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    npc->velocity = velocity;
    npc->position.y -= (float)npc->height;
    for (i = 0; i < 20; i++) {
        npc->buff_type[i] = buff_type[i];
        npc->buff_time[i] = buff_time[i];
    }
    if (value_zero)
        npc->value = 0.0f;
    if (npc->life_max == life_max)
        npc->life = life;
    npc->shimmer_transparency = shimmer;

    switch (new_type) {
    case 107:
    case 108:
    case 124:
    case 353:
    case 369:
    case 550:
    case 588:
    case 679:
    case 680:
    case 683:
    case 684:
        npc->homeless = 1;
        npc->home_tile_x = tr_f32_to_i32(npc->position.x
                                         + (float)(npc->width / 2)) / 16;
        npc->home_tile_y = tr_f32_to_i32(npc->position.y
                                         + (float)npc->height) / 16;
        break;
    default:
        break;
    }

    npc->extra_value = extra;

    /* TransformVisuals. NPC.cs 65385-65447. Bound-to-town pairs have no
     * dust/gore; netOffset add/sub is a no-op when the offset is zero. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!((old_type == 158 && new_type == 159)
          || (old_type == 159 && new_type == 158)
          || (old_type == 478 && new_type == 479)
          || (old_type == 406 && new_type == 405)
          || (old_type == 428 && new_type == 427)
          || (old_type == 427 && new_type == 426)
          || (old_type == new_type))) {
        /* No RNG or gore on this pair. */
    } else if ((old_type == 158 && new_type == 159)
               || (old_type == 159 && new_type == 158)) {
        /* Vampire / bat puff. NPC.cs 65388-65396. */
        float gy[3];
        int k;

        gy[0] = npc->position.y - 10.0f;
        gy[1] = npc->position.y + (float)(npc->height / 2) - 10.0f;
        gy[2] = npc->position.y + (float)npc->height - 10.0f;
        for (k = 0; k < 3; k++) {
            int grc = tr_npc_gore_new_scaled_vel(sim, npc->position.x, gy[k],
                                                 npc->velocity.x, npc->velocity.y,
                                                 99, npc->scale, 0.3f);

            if (grc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return grc;
            }
        }
    } else if (old_type != new_type) {
        int vrc = transform_visuals_dust(sim, npc, old_type, new_type);
        if (vrc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return vrc;
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;

    /* GiveTownUniqueDataToNPCsThatNeedIt. NPC.cs 65308-65323. */
    {
        int grc = tr_npc_give_town_unique_data(sim, npc, npc->type);
        if (grc != TR_TICK_OK)
            return grc;
    }
    if (npc->town_npc)
        npc->homeless = 1;
    npc->alt_texture = 0;
    if (sim->world.net_mode == 2)
        npc->net_update = 1;
    return TR_TICK_OK;
}

int tr_npc_transform(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t new_type)
{
    /* NPC.Transform. NPC.cs 65472-65546. */
    return npc_transform(sim, npc, new_type);
}

int tr_npc_blood_moon_transformations(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag;
    int32_t t;
    int32_t new_type;
    int rc;

    /* UpdateNPC_BloodMoonTransformations. NPC.cs 74981-75014. */
    if (sim->world.net_mode == 1 || !sim->world.blood_moon)
        return TR_TICK_OK;
    flag = (npc->value == 0.0f) ? 1 : 0;
    t = npc->type;
    new_type = -1;
    if (t == 46 || t == 303 || t == 337 || t == 443 || t == 540)
        new_type = sim->world.world_gen_crimson ? 464 : 47;
    else if (t == 55 || t == 230 || t == 592 || t == 593)
        new_type = sim->world.world_gen_crimson ? 465 : 57;
    else if (t == 148 || t == 149)
        new_type = sim->world.world_gen_crimson ? 470 : 168;
    if (new_type >= 0) {
        rc = npc_transform(sim, npc, new_type);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (flag)
        npc->value = 0.0f;
    return TR_TICK_OK;
}

static int damage_var(tr_tick_sim_t *sim, float dmg, int32_t percent,
                      float luck, int32_t *out_dmg)
{
    /* Main.DamageVar. Main.cs 57325-57341. */
    int32_t roll;
    float num;

    roll = tr_rng_next_range(&sim->main_rand, -percent, percent + 1, 57327u);
    num = dmg * (1.0f + (float)roll * 0.01f);
    if (luck > 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DamageVar luck>0 Main.cs 57328");
    if (luck < 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DamageVar luck<0 Main.cs 57335");
    *out_dmg = cs_math_round((double)num);
    return TR_TICK_OK;
}

static int get_melee_collision_data(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                    const tr_tick_npc_t *other,
                                    float *damage_mul, int32_t *rx, int32_t *ry,
                                    int32_t *rw, int32_t *rh)
{
    int32_t t;

    /* GetMeleeCollisionData. NPC.cs 77822-77945. Default keeps Hitbox. */
    t = other->type;
    *rx = tr_f32_to_i32(other->position.x);
    *ry = tr_f32_to_i32(other->position.y);
    *rw = other->width;
    *rh = other->height;
    *damage_mul = 1.0f;
    if ((((t >= 430 && t <= 436) || t == 591) || (t >= 494 && t <= 495)) && other->ai[2] > 5.0f) {
        /* Arm reach of the swinging zombies (34) and skeletons (18).
         * NPC.cs 77830-77852. */
        int32_t reach = (t >= 494 && t <= 495) ? 18 : 34;
        if (other->sprite_direction < 0) {
            *rx -= reach;
            *rw += reach;
        } else {
            *rw += reach;
        }
        *damage_mul *= 1.25f;
        (void)sim;
        (void)npc;
        return TR_TICK_OK;
    }
    if (t == 576 || t == 577) {
        /* NPC.cs 77885-77933. The switch reads frame.Y itself (pixels), so
         * only frame.Y 15-18 picks a stomp box. */
        int32_t fy = other->frame.y;
        int32_t bw = 0, bh = 0, num3 = 0, num4 = 0;

        if (fy == 15) {
            bw = 120; bh = 30; num4 = 24;
        } else if (fy == 16) {
            bw = 120; bh = 60; num3 = 10;
        } else if (fy == 17) {
            bw = 100; bh = 90; num3 = 50;
        } else if (fy == 18) {
            bw = 100; bh = 50; num3 = 90; num4 = 10;
        }
        if (bw > 0) {
            int32_t bx = tr_f32_to_i32(other->position.x + (float)(other->width / 2))
                - num3 * other->direction;
            int32_t by = tr_f32_to_i32(other->position.y + (float)(other->height / 2)) - bh + num4;
            int32_t vx = tr_f32_to_i32(npc->position.x), vy = tr_f32_to_i32(npc->position.y);

            if (other->direction < 0)
                bx -= bw;
            if (bx < vx + npc->width && vx < bx + bw && by < vy + npc->height && vy < by + bh) {
                *rx = bx;
                *ry = by;
                *rw = bw;
                *rh = bh;
                *damage_mul = 1.75f;
            }
        }
        return TR_TICK_OK;
    }
    if (t == 417) {
        /* Sroller roll. NPC.cs 77866-77872: CenteredRectangle(Center, 100x100)
         * while ai[0] == 6 and 0 < ai[3] < 4, used only when it touches the
         * victim. */
        if (other->ai[0] == 6.0f && other->ai[3] > 0.0f && other->ai[3] < 4.0f) {
            float cx = other->position.x + (float)(other->width / 2);
            float cy = other->position.y + (float)(other->height / 2);
            int32_t bx = tr_f32_to_i32(cx - 100.0f / 2.0f), by = tr_f32_to_i32(cy - 100.0f / 2.0f);
            int32_t vx = tr_f32_to_i32(npc->position.x), vy = tr_f32_to_i32(npc->position.y);

            if (vx < bx + 100 && bx < vx + npc->width && vy < by + 100 && by < vy + npc->height) {
                *rx = bx;
                *ry = by;
                *rw = 100;
                *rh = 100;
                *damage_mul *= 1.35f;
            }
        }
        return TR_TICK_OK;
    }
    if (t == 668) {
        /* Deerclops. NPC.cs 77946-77978: the body box loses 80 px of height;
         * frame.Y 15 (unless ai[0] == 4) swaps in the 64x180 stomp box when it
         * touches the victim. */
        *rh -= 80;
        if (other->frame.y == 15 && other->ai[0] != 4.0f) {
            int32_t bw = 64, bh = 180, num6 = 80, num5 = -42;
            int32_t bx = tr_f32_to_i32(other->position.x + (float)(other->width / 2))
                - num5 * other->direction;
            int32_t by, vx, vy;

            if (other->direction < 0)
                bx -= bw;
            by = tr_f32_to_i32(other->position.y + (float)(other->height / 2)) - bh + num6;
            vx = tr_f32_to_i32(npc->position.x);
            vy = tr_f32_to_i32(npc->position.y);
            if (vx < bx + bw && bx < vx + npc->width && vy < by + bh && by < vy + npc->height) {
                *rx = bx;
                *ry = by;
                *rw = bw;
                *rh = bh;
            }
        }
        return TR_TICK_OK;
    }
    if (t == 460 || t == 466
        || ((t == 552 || t == 553 || t == 554) && other->ai[0] > 0.0f
            && other->ai[0] < 24.0f)) {
        /* NPC.cs 77854-77884 / 77935-77945: a strike box in front of the
         * attacker, used only when it touches the victim. */
        int32_t bw = t == 460 ? 30 : t == 466 ? 30 : 34;
        int32_t bh = t == 460 ? 14 : t == 466 ? 8 : 14;
        int32_t up = t == 466 ? 32 : 20;
        int32_t bx = tr_f32_to_i32(other->position.x + (float)(other->width / 2));
        int32_t by = tr_f32_to_i32(other->position.y) + other->height - up;
        int32_t vx = tr_f32_to_i32(npc->position.x), vy = tr_f32_to_i32(npc->position.y);

        if (other->direction < 0)
            bx -= bw;
        if (bx < vx + npc->width && vx < bx + bw && by < vy + npc->height && vy < by + bh) {
            *rx = bx;
            *ry = by;
            *rw = bw;
            *rh = bh;
        }
    }
    return TR_TICK_OK;
}

static int be_hurt_by_other_npc(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                int32_t other_index, tr_tick_npc_t *other)
{
    int32_t num;
    int32_t num3;
    int32_t num4;
    int32_t varied;
    int32_t percent;
    float damage;
    float defense;
    float damage_reduction;
    float knockback;
    tr_npc_hit_info_t hit;
    int32_t dealt;
    int rc;
    float cx;
    float ocx;

    /* BeHurtByOtherNPC. NPC.cs 75377-75431. */
    num = 30;
    if (npc->type == 548)
        num = 20;
    num3 = 6;
    cx = npc->position.x + (float)(npc->width / 2);
    ocx = other->position.x + (float)(other->width / 2);
    num4 = (ocx > cx) ? -1 : 1;

    if (npc->ichor || npc->betsys_curse || npc->on_fire2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented strike modifiers debuff NPC.cs 65625");
    if (npc->defense < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented negative defense NPC.cs 65622");

    /* GetIncomingStrikeModifiers + ToHitInfo. NPC.cs 65610-65641 /
     * NPC.TML.Hit.cs 202-251. */
    damage = (float)other->damage;
    percent = cs_math_round(15.0);
    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;
    varied = tr_f32_to_i32(damage);
    if (percent > 0) {
        rc = damage_var(sim, damage, percent, 0.0f, &varied);
        if (rc != TR_TICK_OK)
            return rc;
        damage = (float)varied;
    }
    defense = (float)npc->defense;
    if (defense < 0.0f)
        defense = 0.0f;
    damage_reduction = defense * 0.5f;
    damage = damage - damage_reduction;
    if (damage < 1.0f)
        damage = 1.0f;
    damage *= npc->taken_damage_multiplier;
    varied = tr_f32_to_i32(damage);
    if (varied < 1)
        varied = 1;
    if (npc->knock_back_resist == 0.0f)
        knockback = 0.0f;
    else {
        knockback = (float)num3 * npc->knock_back_resist;
        if (knockback < 0.0f)
            knockback = 0.0f;
    }

    memset(&hit, 0, sizeof(hit));
    hit.source_damage = other->damage < 1 ? 1 : other->damage;
    hit.damage = varied;
    hit.crit = 0;
    hit.knockback = knockback;
    hit.hit_direction = num4;
    rc = tr_npc_strike_npc_hit(sim, npc->who_am_i, &hit, 0, 1, &dealt);
    if (rc != TR_TICK_OK)
        return rc;
    npc->net_update = 1;
    npc->immune[255] = num;
    if (npc->dryad_ward) {
        /* Dryad's Ward thorns. NPC.cs 75408-75418: StrikeNPCNoInteraction
         * ((int)num5 / 3, 6, -num4) on the attacker (legacy strike path,
         * ignoreArmorDebuffs, no variation; NPC.cs 65569-65601, 65610-65641). */
        int32_t num2 = dealt / 3;
        float d2, k2;

        if (num2 == 9999 || other->on_fire2 || other->defense < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented dryadWard strike modifiers NPC.cs 75410");
        d2 = (float)num2 - (float)other->defense * 0.5f;
        if (d2 < 1.0f)
            d2 = 1.0f;
        d2 *= other->taken_damage_multiplier;
        k2 = other->knock_back_resist == 0.0f ? 0.0f : 6.0f * other->knock_back_resist;
        if (k2 < 0.0f)
            k2 = 0.0f;
        memset(&hit, 0, sizeof(hit));
        hit.source_damage = num2;
        hit.damage = tr_f32_to_i32(d2);
        if (hit.damage < 1)
            hit.damage = 1;
        hit.crit = 0;
        hit.knockback = k2;
        num4 *= -1; /* C# mutates num4 in each arm */
        hit.hit_direction = num4;
        rc = tr_npc_strike_npc_hit(sim, other_index, &hit, 0, 1, &dealt);
        if (rc != TR_TICK_OK)
            return rc;
        other->net_update = 1;
        other->immune[255] = num;
    }
    if (other->type >= 0 && tr_npc_sets_hurting_bees(other->type)) {
        /* Bees take this NPC's damage back. NPC.cs 75420-75430:
         * StrikeNPCNoInteraction(damage, 6, -num4), same legacy strike path
         * as the Dryad's Ward arm above (critters lane). */
        int32_t num2 = npc->damage;
        float d2, k2;

        if (num2 == 9999 || other->on_fire2 || other->defense < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HurtingBees strike modifiers NPC.cs 75421");
        d2 = (float)num2 - (float)other->defense * 0.5f;
        if (d2 < 1.0f)
            d2 = 1.0f;
        d2 *= other->taken_damage_multiplier;
        k2 = other->knock_back_resist == 0.0f ? 0.0f : 6.0f * other->knock_back_resist;
        if (k2 < 0.0f)
            k2 = 0.0f;
        memset(&hit, 0, sizeof(hit));
        hit.source_damage = num2;
        hit.damage = tr_f32_to_i32(d2);
        if (hit.damage < 1)
            hit.damage = 1;
        hit.crit = 0;
        hit.knockback = k2;
        num4 *= -1; /* C# mutates num4 in each arm */
        hit.hit_direction = num4;
        rc = tr_npc_strike_npc_hit(sim, other_index, &hit, 0, 1, &dealt);
        if (rc != TR_TICK_OK)
            return rc;
        other->net_update = 1;
        other->immune[255] = num;
    }
    (void)other_index;
    (void)dealt;
    return TR_TICK_OK;
}

int tr_npc_get_hurt_by_other_npcs(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                  int hurting_bees)
{
    int32_t i;
    int32_t n;
    int32_t hx;
    int32_t hy;
    int32_t hw;
    int32_t hh;
    int rc;

    /* GetHurtByOtherNPCs. NPC.cs 75350-75375. */
    if (npc->dont_take_damage || npc->dont_take_damage_from_hostiles || npc->immortal)
        return TR_TICK_OK;
    if (npc->immune[255] != 0)
        return TR_TICK_OK;
    hx = tr_f32_to_i32(npc->position.x);
    hy = tr_f32_to_i32(npc->position.y);
    hw = npc->width;
    hh = npc->height;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n && i < 200; i++) {
        tr_tick_npc_t *other = &sim->npcs[i];
        float damage_mul = 1.0f;
        int32_t rx = 0;
        int32_t ry = 0;
        int32_t rw = 0;
        int32_t rh = 0;

        if (other->type < 0 || other->type >= 688)
            continue;
        if (hurting_bees) {
            if (!tr_npc_sets_hurting_bees(other->type))
                continue;
        } else if (!tr_npc_sets_all_npcs(other->type)) {
            continue;
        }
        if (!other->active || other->friendly || other->damage <= 0)
            continue;
        rc = get_melee_collision_data(sim, npc, other, &damage_mul, &rx, &ry,
                                      &rw, &rh);
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->type == 453 && tr_npc_sets_skeletons(other->type))
            continue;
        if (other->type == 624)
            continue;
        if (!rect_intersects(hx, hy, hw, hh, rx, ry, rw, rh))
            continue;
        return be_hurt_by_other_npc(sim, npc, i, other);
    }
    return TR_TICK_OK;
}

int tr_npc_extra_value_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num7;
    float num8;

    /* extraValue dust. NPC.cs 73794-73816. netMode 2 skips the whole
     * block. Dust.NewDust screen-culls before RNG. */
    if (sim->world.net_mode == 2 || npc->extra_value <= 0)
        return TR_TICK_OK;
    num7 = 244;
    num8 = 30.0f;
    if (npc->extra_value >= 1000000) {
        num7 = 247;
        num8 *= 0.25f;
    } else if (npc->extra_value >= 10000) {
        num7 = 246;
        num8 *= 0.5f;
    } else if (npc->extra_value >= 100) {
        num7 = 245;
        num8 *= 0.75f;
    }
    if (tr_rng_next_max(&sim->main_rand, tr_f32_to_i32(num8), 73810u) == 0) {
        /* NPC.cs 73810-73814. */
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, npc->position.x + npc->net_offset.x,
                                 npc->position.y + npc->net_offset.y, npc->width,
                                 npc->height, num7, 0.0f, 0.0f, 254, 0, 0, 0, 0,
                                 0.25f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int tile_in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;

    if (!sim || !sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

int tr_npc_switch_tiles(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_vec2_t pos;
    tr_vec2_t oldp;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    int32_t obj_type;
    float fw;
    float fh;
    int hit;
    int rc;

    /* Collision.SwitchTiles objType 2. NPC.cs 73868 / Collision.cs 2250. */
    if (sim->world.net_mode == 1 || npc->no_tile_collide || npc->life_max <= 1)
        return TR_TICK_OK;
    obj_type = 2;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    oldp.x = npc->old_position.x;
    oldp.y = npc->old_position.y;
    fw = (float)npc->width;
    fh = (float)npc->height;
    num = tr_f32_to_i32(pos.x / 16.0f) - 1;
    num2 = tr_f32_to_i32((pos.x + fw) / 16.0f) + 2;
    num3 = tr_f32_to_i32(pos.y / 16.0f) - 1;
    num4 = tr_f32_to_i32((pos.y + fh) / 16.0f) + 2;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    hit = 0;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            int32_t type;
            int32_t plate;
            float vx;
            float vy;
            int flag;
            int32_t num5;
            int flag2;
            const tr_world_t *w;

            if (!tile_in_world(sim, i, j))
                continue;
            w = &sim->ck->world;
            if ((w->state[tr_tile_id(w, i, j)].bits & TR_STATE_ACTIVE) == 0)
                continue;
            type = (int32_t)w->tile_type[tr_tile_id(w, i, j)];
            plate = tr_collision_tbl_pressure_plate(type);
            if ((plate == -1 || plate == -3) && type != 210 && type != 443)
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16 + 12);
            flag = 0;
            if (plate == -4) {
                /* Projectile-only pressure pad. objType 2 never trips it. */
                flag = 1;
            }
            if (flag || !(pos.x + fw > vx) || !(pos.x < vx + 16.0f)
                || !(pos.y + fh > vy) || !((double)pos.y < (double)vy + 4.01))
                continue;
            if (type == 210) {
                /* Collision.cs 2332: WorldGen.ExplodeMine(i, j, false).
                 * WorldGen.cs 19513-19519: KillTile noItem, projectile 164
                 * from GetProjectileSource_PlayerOrWires. Same sequence as
                 * the wiring path in wiring.c case 210. */
                int32_t slot = -1;
                int rc2 = tr_tick_kill_tile_noitem(sim, i, j);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                return tr_projectile_new(sim, (float)(i * 16 + 8), (float)(j * 16 + 8), 0.0f,
                                         0.0f, 164, 250, 10.0f, sim->world.my_player,
                                         0.0f, 0.0f, 0.0f, &slot);
            }
            if (oldp.x + fw > vx && oldp.x < vx + 16.0f && oldp.y + fh > vy
                && (double)oldp.y < (double)vy + 16.01)
                continue;
            if (type == 443)
                continue;
            num5 = (int32_t)w->state[tr_tile_id(w, i, j)].frame_y / 18;
            if (plate >= 0)
                num5 = plate;
            flag2 = 1;
            if ((num5 == 4 || num5 == 2 || num5 == 3 || num5 == 6 || num5 == 7)
                && obj_type != 1)
                flag2 = 0;
            if (num5 == 5 && (obj_type == 1 || obj_type == 4))
                flag2 = 0;
            if (!flag2)
                continue;
            rc = tr_wiring_hit_switch(sim, i, j);
            if (rc != TR_TICK_OK)
                return rc;
            if (num5 == 7)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented SwitchTiles KillTile num5==7 Collision.cs 2362");
            hit = 1;
            goto done;
        }
    }
done:
    if (hit) {
        int32_t t = npc->type;
        if (t == 46 || t == 148 || t == 149 || t == 303 || t == 361 || t == 362
            || t == 364 || t == 366 || t == 367
            || (t >= 442 && t <= 448) || t == 602 || t == 608 || t == 614
            || t == 687) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 400.0f;
            npc->ai[2] = 0.0f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_try_portal_jumping(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* TryPortalJumping / PortalHelper.TryGoingThroughPortals. NPC.cs
     * 77816-77819, PortalHelper.cs 84-160. */
    if (!npc->town_npc || sim->world.net_mode == 1)
        return TR_TICK_OK;
    return tr_projectile_portal_try_npc(sim, npc);
}

int tr_npc_soul_drain_debuff(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t i;
    int32_t n;
    float ncx;
    float ncy;

    /* UpdateNPC_SoulDrainDebuff. NPC.cs 74197-74219. No matching player
     * with item 3006 in animation is a no-op. */
    if (!npc->soul_drain)
        return TR_TICK_OK;
    ncx = npc->position.x + (float)(npc->width / 2);
    ncy = npc->position.y + (float)(npc->height / 2);
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n && i < 255; i++) {
        tr_tick_player_t *pl = &sim->players[i];
        float dx;
        float dy;
        int32_t sel;

        if (!pl->active || pl->dead)
            continue;
        dx = ncx - pl->position.x;
        dy = ncy - pl->position.y;
        if (!((float)sqrt((double)(dx * dx + dy * dy)) < 1100.0f))
            continue;
        sel = pl->selected_item;
        if (sel < 0 || sel >= 58)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented SoulDrain selectedItem=%d NPC.cs 74205",
                                    (int)sel);
        if (pl->inventory[sel].type != 3006 || pl->item_animation <= 0)
            continue;
        /* NPC.cs 74206-74217. */
        if (i == sim->world.my_player)
            pl->soul_drain++;
        if (tr_rng_next_max(&sim->main_rand, 3, 74208u) != 0) {
            float cx = ncx, cy = ncy;
            int32_t ds = 6000;
            int rc;

            cx += (float)tr_rng_next_range(&sim->main_rand, -100, 100, 74210u) * 0.05f;
            cy += (float)tr_rng_next_range(&sim->main_rand, -100, 100, 74211u) * 0.05f;
            cx += npc->velocity.x;
            cy += npc->velocity.y;
            rc = tr_npc_dust_new(sim, cx, cy, 1, 1, 235, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         (float)tr_rng_next_range(&sim->main_rand, 70, 85,
                                                                  74215u) * 0.01f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", (float)(i + 1));
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}
