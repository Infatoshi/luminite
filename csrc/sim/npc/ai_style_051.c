/* Exact port of the inline aiStyle 51 body (Plantera).
 * Oracle: NPC.cs 22571-22883. Census ai_styles.json style=51 type 262.
 * Hooks (type 263, style 52) and tentacles (type 264, style 53) are other
 * lanes; this body only NewNPC-spawns them when a fixture reaches that
 * site. Phase 2, player-dead despawn, and unreached spawns stay fail-closed.
 * FindFrame: NPC.cs 55137-55153. IdleSounds has no type-262 roll. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style51_types[] = {
    262
};

int tr_npc_style51_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style51_types) / sizeof(k_style51_types[0]); i++) {
        if (k_style51_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center.X. Entity.cs 75-78. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static int zone_jungle(const tr_tick_player_t *pl)
{
    /* Player.ZoneJungle. Player.cs 2383-2389. zone1 bit 4. */
    return (pl->zone1.value & (uint8_t)(1u << 4)) != 0;
}

static int32_t underworld_layer(const tr_tick_sim_t *sim)
{
    return sim->world.max_tiles_y - 200;
}

static float vec2_distance(float ax, float ay, float bx, float by)
{
    /* Vector2.Distance. FNA Vector2.cs 247-251. */
    float dx = ax - bx;
    float dy = ay - by;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int32_t npc_to_banner(int32_t id)
{
    /* Item.NPCtoBanner. Item.cs 1897-2640. Type 262 has no case. */
    (void)id;
    return 0;
}

static void fill_can_hit(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int style51_can_hit_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                  const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

static int attack_damage_scaled(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc, float normal)
{
    /* NPC.GetAttackDamage_ScaledByStrength. NPC.cs 1168. Classic worlds
     * run NormalMode (EnemyDamageMultiplier 1; oracle patch 0081). */
    return tr_f32_to_i32(normal * tr_npc_enemy_damage_multiplier(sim) * npc->strength_multiplier);
}

static int attack_damage_for_projectiles(tr_tick_sim_t *sim, float normal,
                                         float expert)
{
    /* NPC.GetAttackDamage_ForProjectiles. NPC.cs 1188-1195.
     * Classic amount is 0, so the result is (int)normalDamage. */
    float amount = expert_mode(sim) ? 1.0f : 0.0f;
    float v = normal + (expert - normal) * amount;
    return tr_f32_to_i32(v);
}

static int spawn_hook(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t nx;
    int32_t ny;
    int32_t slot;
    int rc;

    /* NPC.NewNPC type 263, start = whoAmI. NPC.cs 22589-22591. */
    nx = tr_f32_to_i32(npc_center_x(npc));
    ny = tr_f32_to_i32(npc_center_y(npc));
    rc = tr_npc_new(sim, nx, ny, 263, npc->who_am_i,
                    0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_051 NewNPC hook slot %d NPC.cs 22589",
                                (int)slot);
    return TR_TICK_OK;
}

static int fire_seed(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                     const tr_tick_player_t *pl, int flag39)
{
    tr_tick_projectile_t *proj;
    float num788;
    float num789;
    float num790;
    float num791;
    float ox;
    float oy;
    int32_t num792;
    int32_t num793;
    int32_t max_value2;
    int32_t max_value3;
    int32_t slot;
    int32_t banner;
    int rc;

    /* NPC.cs 22751-22791. */
    ox = npc_center_x(npc);
    oy = npc_center_y(npc);
    num788 = 15.0f;
    if (expert_mode(sim))
        num788 = 17.0f;
    num789 = pl->position.x + (float)pl->width * 0.5f - ox;
    num790 = pl->position.y + (float)pl->height * 0.5f - oy;
    num791 = (float)sqrt((double)(num789 * num789 + num790 * num790));
    num791 = num788 / num791;
    num789 *= num791;
    num790 *= num791;
    num792 = 22;
    num793 = 275;
    max_value2 = 4;
    max_value3 = 8;
    if (expert_mode(sim)) {
        max_value2 = 2;
        max_value3 = 6;
    }
    if ((double)npc->life < (double)npc->life_max * 0.8
        && tr_rng_next_max(&sim->main_rand, max_value2, 22772u) == 0) {
        num792 = 27;
        npc->local_ai[1] = -30.0f;
        num793 = 276;
    } else if ((double)npc->life < (double)npc->life_max * 0.8
               && tr_rng_next_max(&sim->main_rand, max_value3, 22777u) == 0) {
        num792 = 31;
        npc->local_ai[1] = -120.0f;
        num793 = 277;
    }
    if (flag39)
        num792 *= 2;
    num792 = attack_damage_for_projectiles(sim, (float)num792,
                                           (float)num792 * 0.9f);
    ox += num789 * 3.0f;
    oy += num790 * 3.0f;
    rc = tr_projectile_new(sim, ox, oy, num789, num790, num793, num792, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_051 NewProjectile slot %d NPC.cs 22789",
                                (int)slot);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource. Projectile.TML.cs 121. */
    proj->original_damage = proj->damage;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9388. */
    banner = npc_to_banner(npc_banner_id(npc));
    proj->banner_id_to_respond_to = banner;
    if (num793 != 277)
        proj->time_left = 300;
    return TR_TICK_OK;
}

int tr_npc_ai_style_051(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag39;
    int flag40;
    int rc;
    int32_t ti;
    tr_tick_player_t *pl;
    float num775;
    float num776;
    int32_t num777;
    int32_t num778;
    int32_t n;
    float num779;
    float num780;
    float num781;
    float num782;
    float num783;
    int32_t num784;
    float cx;
    float cy;
    int32_t num787;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_051 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_051 has no checkpoint");
    if (!tr_npc_style51_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=51 NPC.cs 22571",
                                (int)npc->type);

    /* NPC.cs 22573-22575. */
    flag39 = 0;
    flag40 = 0;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_051 missing player NPC.cs 22576");

    /* NPC.cs 22576-22584. Player-dead despawn stays fail-closed. */
    if (pl->dead) {
        /* NPC.cs 22576-22579 (critters lane). */
        flag40 = 1;
        flag39 = 1;
    } else if (sim->world.net_mode != 1 && npc->target >= 0 && npc->target < 255) {
        int32_t num773 = 4800;
        if (npc->time_left < sim->world.npc_active_time
            && vec2_distance(npc_center_x(npc), npc_center_y(npc),
                             player_center_x(pl), player_center_y(pl))
               < (float)num773)
            npc->time_left = sim->world.npc_active_time;
    }

    /* NPC.cs 22586. */
    sim->world.npc_plant_boss = npc->who_am_i;

    /* NPC.cs 22587-22592. First tick spawns three type-263 hooks. */
    if (npc->local_ai[0] == 0.0f && sim->world.net_mode != 1) {
        npc->local_ai[0] = 1.0f;
        rc = spawn_hook(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spawn_hook(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spawn_hook(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 22594-22610. */
    num775 = 0.0f;
    num776 = 0.0f;
    num777 = 0;
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (num778 = 0; num778 < 200 && num778 < n; num778++) {
        tr_tick_npc_t *other = &sim->npcs[num778];
        if (other->active && other->ai_style == 52) {
            num775 += npc_center_x(other);
            num776 += npc_center_y(other);
            num777++;
            if (num777 > 2)
                break;
        }
    }
    if (num777 <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_051 no hooks NPC.cs 22609");
    num775 /= (float)num777;
    num776 /= (float)num777;

    /* NPC.cs 22611-22637. */
    num779 = 2.5f;
    num780 = 0.025f;
    if (npc->life < npc->life_max / 2) {
        num779 = 5.0f;
        num780 = 0.05f;
    }
    if (npc->life < npc->life_max / 4)
        num779 = 7.0f;
    if (!zone_jungle(pl)
        || (double)pl->position.y < sim->world.world_surface * 16.0
        || pl->position.y > (float)(underworld_layer(sim) * 16)) {
        flag39 = 1;
        num779 += 8.0f;
        num780 = 0.15f;
    }
    if (expert_mode(sim)) {
        num779 += 1.0f;
        num779 *= 1.1f;
        num780 += 0.01f;
        num780 *= 1.1f;
    }
    if (sim->world.get_good_world) {
        num779 *= 1.15f;
        num780 *= 1.15f;
    }

    /* NPC.cs 22639-22666. */
    num781 = player_center_x(pl) - num775;
    num782 = player_center_y(pl) - num776;
    if (flag40) {
        num782 *= -1.0f;
        num781 *= -1.0f;
        num779 += 8.0f;
    }
    num783 = (float)sqrt((double)(num781 * num781 + num782 * num782));
    num784 = 500;
    if (flag39)
        num784 += 350;
    if (expert_mode(sim))
        num784 += 150;
    if (num783 >= (float)num784) {
        num783 = (float)num784 / num783;
        num781 *= num783;
        num782 *= num783;
    }
    num775 += num781;
    num776 += num782;
    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    num781 = num775 - cx;
    num782 = num776 - cy;
    num783 = (float)sqrt((double)(num781 * num781 + num782 * num782));
    if (num783 < num779) {
        num781 = npc->velocity.x;
        num782 = npc->velocity.y;
    } else {
        num783 = num779 / num783;
        num781 *= num783;
        num782 *= num783;
    }

    /* NPC.cs 22678-22698. Velocity writes stay in X-then-Y oracle order. */
    if (npc->velocity.x < num781) {
        npc->velocity.x += num780;
        if (npc->velocity.x < 0.0f && num781 > 0.0f)
            npc->velocity.x += num780 * 2.0f;
    } else if (npc->velocity.x > num781) {
        npc->velocity.x -= num780;
        if (npc->velocity.x > 0.0f && num781 < 0.0f)
            npc->velocity.x -= num780 * 2.0f;
    }
    if (npc->velocity.y < num782) {
        npc->velocity.y += num780;
        if (npc->velocity.y < 0.0f && num782 > 0.0f)
            npc->velocity.y += num780 * 2.0f;
    } else if (npc->velocity.y > num782) {
        npc->velocity.y -= num780;
        if (npc->velocity.y > 0.0f && num782 < 0.0f)
            npc->velocity.y -= num780 * 2.0f;
    }

    /* NPC.cs 22700-22703. */
    num781 = player_center_x(pl) - npc_center_x(npc);
    num782 = player_center_y(pl) - npc_center_y(npc);
    npc->rotation = (float)atan2((double)num782, (double)num781) + 1.57f;

    if (npc->life > npc->life_max / 2) {
        /* NPC.cs 22705-22794. Phase 1. */
        npc->defense = 36;
        num787 = 50;
        if (flag39) {
            npc->defense *= 2;
            num787 *= 2;
        }
        npc->damage = attack_damage_scaled(sim, npc, (float)num787);
        if (sim->world.net_mode == 1)
            return TR_TICK_OK;
        npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.9)
            npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.8)
            npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.7)
            npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.6)
            npc->local_ai[1] += 1.0f;
        if (flag39)
            npc->local_ai[1] += 3.0f;
        if (expert_mode(sim))
            npc->local_ai[1] += 1.0f;
        if (expert_mode(sim) && npc->just_hit) {
            if (tr_rng_next_max(&sim->main_rand, 2, 22735u) == 0)
                npc->local_ai[3] = 1.0f;
        }
        if (sim->world.get_good_world)
            npc->local_ai[1] += 1.0f;
        if (!(npc->local_ai[1] > 80.0f))
            return TR_TICK_OK;
        npc->local_ai[1] = 0.0f;
        {
            int flag41 = style51_can_hit_player(sim, npc, pl);
            if (npc->local_ai[3] > 0.0f) {
                flag41 = 1;
                npc->local_ai[3] = 0.0f;
            }
            if (flag41) {
                rc = fire_seed(sim, npc, pl, flag39);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }

    /* Phase 2. NPC.cs 22797-22882 (critters lane). */
    {
        int32_t num795 = 70;
        int32_t k, slot;
        npc->defense = 10;
        if (flag39) {
            npc->defense *= 4;
            num795 *= 2;
        }
        npc->damage = attack_damage_scaled(sim, npc, (float)num795);
        if (sim->world.net_mode != 1) {
            if (npc->local_ai[0] == 1.0f) {
                int32_t num796 = 8;
                npc->local_ai[0] = 2.0f;
                if (sim->world.get_good_world)
                    num796 += 6;
                for (k = 0; k < num796; k++) {
                    rc = tr_npc_new(sim, tr_f32_to_i32(npc_center_x(npc)),
                                    tr_f32_to_i32(npc_center_y(npc)), 264, npc->who_am_i,
                                    0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                if (expert_mode(sim)) {
                    /* NPC.cs 22816-22825: expert hook tentacles. */
                    int32_t num799;
                    int32_t num800;
                    for (num799 = 0; num799 < 200; num799++) {
                        if (num799 < sim->npc_count && sim->npcs[num799].active
                            && sim->npcs[num799].ai_style == 52) {
                            for (num800 = 0; num800 < num796 / 2 - 1; num800++) {
                                rc = tr_npc_new(sim, tr_f32_to_i32(npc_center_x(npc)),
                                                tr_f32_to_i32(npc_center_y(npc)), 264,
                                                npc->who_am_i, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                                                &slot);
                                if (rc != TR_TICK_OK)
                                    return rc;
                                if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP)
                                    sim->npcs[slot].ai[3] = (float)(num799 + 1);
                            }
                        }
                    }
                }
            } else if (expert_mode(sim)
                       && tr_rng_next_max(&sim->main_rand, 60, 22827u) == 0) {
                /* NPC.cs 22827-22837: expert tentacle regrow. */
                int32_t num802 = 0;
                int32_t num803;
                for (num803 = 0; num803 < 200; num803++) {
                    if (num803 < sim->npc_count && sim->npcs[num803].active
                        && sim->npcs[num803].type == 264 && sim->npcs[num803].ai[3] == 0.0f)
                        num802++;
                }
                if (num802 < 8
                    && tr_rng_next_max(&sim->main_rand, (num802 + 1) * 10, 22834u) <= 1) {
                    rc = tr_npc_new(sim, tr_f32_to_i32(npc_center_x(npc)),
                                    tr_f32_to_i32(npc_center_y(npc)), 264, npc->who_am_i,
                                    0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        if (npc->local_ai[2] == 0.0f) {
            static const int32_t k_gore[3] = { 378, 379, 380 };
            for (k = 0; k < 3; k++) {
                float gx = npc->position.x
                    + (float)tr_rng_next_max(&sim->main_rand, npc->width, 22844u);
                float gy = npc->position.y
                    + (float)tr_rng_next_max(&sim->main_rand, npc->height, 22844u);
                rc = tr_npc_gore_new(sim, gx, gy, npc->velocity.x, npc->velocity.y,
                                     k_gore[k], npc->scale, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            npc->local_ai[2] = 1.0f;
        }
        if (sim->world.net_mode == 1)
            return TR_TICK_OK;
        npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.4) npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.3) npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.2) npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.1) npc->local_ai[1] += 1.0f;
        if (npc->local_ai[1] >= 350.0f) {
            float vx = npc->position.x + (float)npc->width * 0.5f;
            float vy = npc->position.y + (float)npc->height * 0.5f;
            float dx = pl->position.x + (float)pl->width * 0.5f - vx
                + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 22870u);
            float lift = fabsf(dx * 0.2f);
            float dy = pl->position.y + (float)pl->height * 0.5f - vy
                + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 22872u);
            float len;
            if (dy > 0.0f)
                lift = 0.0f;
            dy -= lift;
            len = (float)sqrt((double)(dx * dx + dy * dy));
            len = 8.0f / len;
            dx *= len;
            dy *= len;
            rc = tr_npc_new(sim, tr_f32_to_i32(npc_center_x(npc)),
                            tr_f32_to_i32(npc_center_y(npc)), 265, 0, 0.0f, 0.0f, 0.0f,
                            0.0f, 255, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
                sim->npcs[slot].velocity.x = dx;
                sim->npcs[slot].velocity.y = dy;
                sim->npcs[slot].net_update = 1;
            }
            npc->local_ai[1] = 0.0f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style51(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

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
    if (!tr_npc_style51_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-51 type NPC.cs 55137");
    }
    /* VanillaFindFrame type 262. NPC.cs 55137-55153. */
    npc->frame_counter += 1.0;
    if (npc->frame_counter > 6.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
    }
    if (npc->life > npc->life_max / 2) {
        if (npc->frame.y > num * 3)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (npc->frame.y < num * 4)
        npc->frame.y = num * 4;
    if (npc->frame.y > num * 7)
        npc->frame.y = num * 4;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
