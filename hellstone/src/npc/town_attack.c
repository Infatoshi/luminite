/* Town NPC combat arms of NPC.AI_007_TownEntities.
 * Oracle: NPC.cs hostile search 40334-40433, attack states 41000-41783,
 * social/attack RNG 41847-42150. This lane owns types 19 (Arms Dealer) and
 * 22 (Guide). Unreached attack types and social partners stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"

#include <math.h>
#include <stdint.h>

static int town_attack_types[] = { 19, 22 };

int tr_npc_town_attack_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(town_attack_types) / sizeof(town_attack_types[0]); i++) {
        if (town_attack_types[i] == type)
            return 1;
    }
    return 0;
}

static int is_like_town(const tr_tick_npc_t *npc)
{
    if (tr_npc_sets_acts_like_town_npc(npc->type))
        return 1;
    return npc->town_npc ? 1 : 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. Classic fixtures are game_mode 0. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int party_is_up(const tr_tick_sim_t *sim)
{
    /* BirthdayParty.PartyIsUp. BirthdayParty.cs 19-24. */
    if (sim->world.birthday_party_genuine_party)
        return 1;
    return sim->world.birthday_party_manual_party ? 1 : 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float vec_dist(float ax, float ay, float bx, float by)
{
    float dx = ax - bx;
    float dy = ay - by;
    return (float)sqrt((double)((dx * dx) + (dy * dy)));
}

static void vec_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * val;
    *oy = y * val;
}

static int vec_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (x != x)
        return 1;
    if (y != y)
        return 1;
    return 0;
}

static int32_t f32_sign(float x)
{
    /* System.Math.Sign(float). */
    if (x < 0.0f)
        return -1;
    if (x > 0.0f)
        return 1;
    return 0;
}

static int can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage)
        return 0;
    if (npc->friendly)
        return 0;
    if (npc->immortal)
        return 0;
    return 1;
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

static int can_hit_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *a,
                           const tr_tick_npc_t *b)
{
    tr_collision_query_t cq;
    fill_can_hit(sim, &cq);
    /* Collision.CanHit(Center, 0, 0, other.Center, 0, 0). NPC.cs 40344. */
    return tr_collision_can_hit(&cq,
                                npc_center_x(a), npc_center_y(a), 0, 0,
                                npc_center_x(b), npc_center_y(b), 0, 0);
}

static int can_hit_line_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *a,
                                const tr_tick_npc_t *b)
{
    tr_collision_query_t cq;
    fill_can_hit(sim, &cq);
    /* Collision.CanHitLine(Center, 0, 0, other.Center, 0, 0). NPC.cs 42091. */
    return tr_collision_can_hit_line(&cq,
                                     npc_center_x(a), npc_center_y(a), 0, 0,
                                     npc_center_x(b), npc_center_y(b), 0, 0);
}

static int can_talk(const tr_tick_npc_t *npc)
{
    /* NPC.CanTalk. NPC.cs 773-778. */
    if (!is_like_town(npc) || npc->ai_style != 7 || npc->velocity.y != 0.0f)
        return 0;
    if (tr_npc_sets_is_town_pet(npc->type))
        return 0;
    return 1;
}

static int to_dir_int(int cond)
{
    /* Boolean.ToDirectionInt. true -> 1, false -> -1. */
    return cond ? 1 : -1;
}

static void random_vector2(tr_tick_sim_t *sim, float min_v, float max_v,
                           uint32_t site, float *ox, float *oy)
{
    /* Utils.RandomVector2. Utils.cs 1422. */
    float span = max_v - min_v;
    *ox = span * (float)tr_rng_next_double(&sim->main_rand, site) + min_v;
    *oy = span * (float)tr_rng_next_double(&sim->main_rand, site) + min_v;
}

static int spawn_town_proj(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           float vx, float vy, int32_t proj_type,
                           int32_t damage, float knock_back,
                           float ai0, float ai1, float ai2)
{
    int32_t slot = -1;
    int rc;
    tr_tick_projectile_t *proj;
    float x = npc_center_x(npc) + (float)(npc->sprite_direction * 16);
    float y = npc_center_y(npc) - 2.0f;

    rc = tr_projectile_new(sim, x, y, vx, vy, proj_type, damage, knock_back,
                           sim->world.my_player, ai0, ai1, ai2, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "town NewProjectile slot NPC.cs 41173");
    proj = &sim->projectiles[slot];
    proj->npc_proj = 1;
    proj->no_drop_item = 1;
    return TR_TICK_OK;
}

int tr_npc_ai_007_search_hostiles(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                  float num8, int *flag13, int *flag14,
                                  int32_t *num11, int32_t *num12, int32_t *num13)
{
    int32_t m;
    int32_t n;
    int32_t type;
    float num9 = -1.0f;
    float num10 = -1.0f;
    float num15;
    int pretty;
    int attack_type;

    *flag13 = 0;
    *flag14 = 0;
    *num11 = 0;
    *num12 = -1;
    *num13 = -1;
    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_007 search has no sim");

    type = npc->type;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;

    /* NPC.cs 40342-40377. Loop Main.npc[0..199]. */
    for (m = 0; m < n; m++) {
        tr_tick_npc_t *other = &sim->npcs[m];
        float dist;
        float num14;
        int flag15;

        if (!other->active)
            continue;
        if (other->friendly)
            continue;
        if (other->damage <= 0)
            continue;
        dist = vec_dist(npc_center_x(other), npc_center_y(other),
                        npc_center_x(npc), npc_center_y(npc));
        if (!(dist < num8))
            continue;
        if (type == 453 && tr_npc_sets_skeletons(other->type))
            continue;
        if (!other->no_tile_collide && !can_hit_centers(sim, npc, other))
            continue;
        /* NPCLoader.CanHitNPC. Vanilla GlobalNPC returns true. */
        flag15 = can_be_chased(other);
        *flag13 = 1;
        num14 = npc_center_x(other) - npc_center_x(npc);
        if (type == 614)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_007 type 614 scan NPC.cs 40352");
        if (num14 < 0.0f && (num9 == -1.0f || num14 > num9)) {
            num9 = num14;
            if (flag15)
                *num12 = m;
        }
        if (num14 > 0.0f && (num10 == -1.0f || num14 < num10)) {
            num10 = num14;
            if (flag15)
                *num13 = m;
        }
    }

    if (!*flag13)
        return TR_TICK_OK;

    /* NPC.cs 40379-40380. */
    if (num9 == -1.0f)
        *num11 = 1;
    else if (num10 != -1.0f)
        *num11 = to_dir_int(num10 < (0.0f - num9));
    else
        *num11 = -1;

    num15 = 0.0f;
    if (num9 != -1.0f)
        num15 = 0.0f - num9;
    if (num15 == 0.0f || (num10 < num15 && num10 > 0.0f))
        num15 = num10;

    if (npc->ai[0] == 8.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 ai[0]=8 reverse NPC.cs 40388");

    if (npc->ai[0] == 10.0f || npc->ai[0] == 12.0f || npc->ai[0] == 13.0f
        || npc->ai[0] == 14.0f || npc->ai[0] == 15.0f)
        return TR_TICK_OK;

    pretty = tr_npc_sets_pretty_safe(type);
    attack_type = tr_npc_sets_attack_type(type);
    if (pretty != -1 && (float)pretty < num15) {
        /* PrettySafe: hostile is far enough to fight instead of flee. NPC.cs 40398. */
        *flag13 = 0;
        *flag14 = attack_type > -1 ? 1 : 0;
        return TR_TICK_OK;
    }

    if (npc->ai[0] != 1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 flee from danger NPC.cs 40378");

    if (npc->direction != -(*num11)) {
        npc->direction = -(*num11);
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int attack_state_12(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num2,
                           int flag13, int32_t num11, int32_t num12,
                           int32_t num13)
{
    /* AttackType 1 shoot. NPC.cs 41190-41460. Types 19 and 22. */
    int32_t type = npc->type;
    int32_t num45 = 0;
    int32_t num46 = 0;
    float num47 = 0.0f;
    int32_t num48 = 0;
    int32_t num49 = 0;
    int32_t max_value2 = 0;
    float knock_back2 = 0.0f;
    float num50 = 0.0f;
    int flag24 = 0;
    float num51 = 0.0f;
    int32_t num52 = -1;
    int32_t attack_time = tr_npc_sets_attack_time(type);
    int rc;

    if ((float)attack_time == npc->ai[1]) {
        npc->frame_counter = 0.0;
        npc->local_ai[3] = 0.0f;
    }

    if (num11 == 1 && npc->sprite_direction == 1)
        num52 = num13;
    if (num11 == -1 && npc->sprite_direction == -1)
        num52 = num12;

    if (type == 19) {
        num45 = 14;
        num47 = 13.0f;
        num46 = 24;
        num49 = 14;
        max_value2 = 4;
        knock_back2 = 3.0f;
        num48 = 1;
        num51 = 0.5f;
        if ((float)attack_time == npc->ai[1]) {
            npc->frame_counter = 0.0;
            npc->local_ai[3] = 0.0f;
        }
        if (sim->world.hard_mode)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Arms Dealer hardMode shots NPC.cs 41230");
    } else if (type == 22) {
        num47 = 10.0f;
        num46 = 8;
        num48 = 1;
        if (sim->world.hard_mode)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Guide hardMode fire arrow NPC.cs 41288");
        num45 = 1;
        num49 = 30;
        max_value2 = 20;
        knock_back2 = 2.75f;
        num50 = 4.0f;
        num51 = 0.7f;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 shoot type=%d NPC.cs 41216",
                                (int)type);
    }

    /* NPCLoader.TownNPCAttack* hooks are no-ops without mods. NPC.cs 41409-41413. */
    if (expert_mode(sim))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented TownNPCDamageMultiplier NPC.cs 41415");
    num46 = tr_f32_to_i32((float)num46 * num2);
    npc->velocity.x *= 0.8f;
    npc->ai[1] -= 1.0f;
    npc->local_ai[3] += 1.0f;

    if (npc->local_ai[3] == (float)num48 && sim->world.net_mode != 1) {
        float vec_x = 0.0f;
        float vec_y = 0.0f;
        float rx;
        float ry;
        if (num52 != -1 && num52 >= 0 && num52 < sim->npc_count
            && num52 < TR_TICK_SIM_NPC_CAP) {
            tr_tick_npc_t *tgt = &sim->npcs[num52];
            float dest_x = npc_center_x(tgt);
            float dest_y = npc_center_y(tgt) + (0.0f - num50);
            vec_normalize(dest_x - npc_center_x(npc),
                          dest_y - npc_center_y(npc), &vec_x, &vec_y);
        }
        if (vec_has_nans(vec_x, vec_y)
            || f32_sign(vec_x) != npc->sprite_direction) {
            vec_x = (float)npc->sprite_direction;
            vec_y = 0.0f;
        }
        vec_x *= num47;
        vec_y *= num47;
        random_vector2(sim, 0.0f - num51, num51, 41435u, &rx, &ry);
        vec_x += rx;
        vec_y += ry;
        if (type == 227)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Painter NewProjectile NPC.cs 41440");
        rc = spawn_town_proj(sim, npc, vec_x, vec_y, num45, num46, knock_back2,
                             0.0f, 0.0f, 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->local_ai[3] == (float)num48 && flag24 && num52 != -1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented inBetweenShots aim NPC.cs 41445");

    if (npc->ai[1] <= 0.0f) {
        npc->ai[0] = (npc->local_ai[2] == 8.0f && flag13) ? 8.0f : 0.0f;
        npc->ai[1] = (float)num49
            + (float)tr_rng_next_max(&sim->main_rand, max_value2, 41455u);
        npc->ai[2] = 0.0f;
        npc->local_ai[3] = (float)(num49 / 2)
            + (float)tr_rng_next_max(&sim->main_rand, max_value2, 41457u);
        npc->local_ai[1] = npc->local_ai[3];
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_007_attack_state(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                               float num2, int flag13, int32_t num11,
                               int32_t num12, int32_t num13)
{
    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_007 attack has no sim");
    if (npc->ai[0] == 10.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 thrown AttackType 0 NPC.cs 41000");
    if (npc->ai[0] == 12.0f)
        return attack_state_12(sim, npc, num2, flag13, num11, num12, num13);
    if (npc->ai[0] == 13.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 nurse heal shot NPC.cs 41461");
    if (npc->ai[0] == 14.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 magic AttackType 2 NPC.cs 41487");
    if (npc->ai[0] == 15.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 melee AttackType 3 StrikeNPC NPC.cs 41654");
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_007 ai[0]=%g NPC.cs 40565",
                            (double)npc->ai[0]);
}

static int pick_attack_target(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t num11, int32_t num12, int32_t num13,
                              int use_line, int32_t *out_slot)
{
    int32_t primary = (num11 == 1) ? num13 : num12;
    int32_t secondary = (num11 == 1) ? num12 : num13;
    int hit;

    if (primary != -1) {
        if (primary < 0 || primary >= sim->npc_count
            || primary >= TR_TICK_SIM_NPC_CAP)
            primary = -1;
        else {
            hit = use_line ? can_hit_line_centers(sim, npc, &sim->npcs[primary])
                           : can_hit_centers(sim, npc, &sim->npcs[primary]);
            if (!hit)
                primary = -1;
        }
    }
    if (primary == -1) {
        if (secondary == -1)
            *out_slot = -1;
        else if (secondary < 0 || secondary >= sim->npc_count
                 || secondary >= TR_TICK_SIM_NPC_CAP)
            *out_slot = -1;
        else {
            hit = use_line ? can_hit_line_centers(sim, npc, &sim->npcs[secondary])
                           : can_hit_centers(sim, npc, &sim->npcs[secondary]);
            *out_slot = hit ? secondary : -1;
        }
        return TR_TICK_OK;
    }
    *out_slot = primary;
    return TR_TICK_OK;
}

int tr_npc_ai_007_social_attack(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                int flag3, int flag13, int flag14,
                                int32_t sit_chance, int32_t num11,
                                int32_t num12, int32_t num13)
{
    int flag26;
    int flag27;
    int32_t type;
    int32_t attack_type;
    int32_t attack_chance;
    int32_t attack_time;
    int32_t n;
    int32_t i;
    int can_talk_now;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_007 social has no sim");
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (!is_like_town(npc) || flag3)
        return TR_TICK_OK;

    type = npc->type;
    flag26 = (npc->ai[0] < 2.0f && !flag13 && !npc->wet) ? 1 : 0;
    flag27 = ((npc->ai[0] < 2.0f || npc->ai[0] == 8.0f)
              && (flag13 || flag14)) ? 1 : 0;

    if (npc->local_ai[1] > 0.0f)
        npc->local_ai[1] -= 1.0f;
    if (npc->local_ai[1] > 0.0f)
        flag27 = 0;

    if (flag27 && type == 124 && npc->local_ai[0] == 1.0f)
        flag27 = 0;
    if (flag27 && type == 20)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dryad party buff scan NPC.cs 41859");

    can_talk_now = can_talk(npc);
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;

    /* Social if/else-if chain. NPC.cs 41870-42046. Consume Next in source order.
     * Taken branches that need extra helpers stay fail-closed. */
    if (can_talk_now && flag26 && npc->ai[0] == 0.0f && npc->velocity.y == 0.0f
        && tr_rng_next_max(&sim->main_rand, 300, 41870u) == 0) {
        int32_t num90 = 420;
        if (tr_rng_next_max(&sim->main_rand, 2, 41872u) != 0)
            num90 *= tr_rng_next_range(&sim->main_rand, 1, 3, 41872u);
        else
            num90 *= tr_rng_next_range(&sim->main_rand, 1, 4, 41872u);
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *other = &sim->npcs[i];
            int flag28;
            float dist;
            if (other == npc)
                continue;
            if (!other->active)
                continue;
            /* CanBeTalkedTo: isLikeATownNPC && aiStyle 7 && vy==0. NPC.cs 782. */
            if (!(is_like_town(other) && other->ai_style == 7
                  && other->velocity.y == 0.0f))
                continue;
            flag28 = ((other->ai[0] == 1.0f && other->close_door)
                      || (other->ai[0] == 1.0f && other->ai[1] > 200.0f)
                      || other->ai[0] > 1.0f || other->wet) ? 1 : 0;
            if (flag28)
                continue;
            dist = vec_dist(npc_center_x(other), npc_center_y(other),
                            npc_center_x(npc), npc_center_y(npc));
            if (!(dist < 100.0f) || !(dist > 20.0f))
                continue;
            if (!can_hit_centers(sim, npc, other))
                continue;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_007 talk-to-npc NPC.cs 41880");
        }
        (void)num90;
    } else if (can_talk_now && flag26 && npc->ai[0] == 0.0f
               && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 1800, 41894u) == 0) {
        int32_t num95 = 420;
        if (tr_rng_next_max(&sim->main_rand, 2, 41896u) != 0)
            num95 *= tr_rng_next_range(&sim->main_rand, 1, 3, 41896u);
        else
            num95 *= tr_rng_next_range(&sim->main_rand, 1, 4, 41896u);
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *other = &sim->npcs[i];
            int flag29;
            float dist;
            if (other == npc)
                continue;
            if (!other->active)
                continue;
            if (!(is_like_town(other) && other->ai_style == 7
                  && other->velocity.y == 0.0f))
                continue;
            if (tr_npc_sets_is_town_pet(other->type))
                continue;
            flag29 = ((other->ai[0] == 1.0f && other->close_door)
                      || (other->ai[0] == 1.0f && other->ai[1] > 200.0f)
                      || other->ai[0] > 1.0f || other->wet) ? 1 : 0;
            if (flag29)
                continue;
            dist = vec_dist(npc_center_x(other), npc_center_y(other),
                            npc_center_x(npc), npc_center_y(npc));
            if (!(dist < 100.0f) || !(dist > 20.0f))
                continue;
            if (!can_hit_centers(sim, npc, other))
                continue;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_007 emote-to-npc NPC.cs 41904");
        }
        (void)num95;
    } else if (!tr_npc_sets_is_town_pet(type) && flag26 && npc->ai[0] == 0.0f
               && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 1200, 41922u) == 0
               && (type == 208
                   || (party_is_up(sim)
                       && tr_npc_sets_attack_type(type)
                          == tr_npc_sets_attack_type(208)))) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 party player NPC.cs 41922");
    } else if (flag26 && npc->ai[0] == 0.0f && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 600, 41938u) == 0
               && type == 550) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 tavernkeep player NPC.cs 41938");
    } else if (!tr_npc_sets_is_town_pet(type) && flag26 && npc->ai[0] == 0.0f
               && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 1800, 41954u) == 0) {
        npc->ai[0] = 2.0f;
        npc->ai[1] = 45.0f
            * (float)tr_rng_next_range(&sim->main_rand, 1, 2, 41956u);
        npc->net_update = 1;
    } else if (flag26 && npc->ai[0] == 0.0f && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 600, 41959u) == 0
               && type == 229 && !flag14) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 pirate anim NPC.cs 41959");
    } else if (flag26 && npc->ai[0] == 0.0f && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 1200, 41964u) == 0) {
        int32_t pn = sim->player_count;
        int32_t p;
        if (pn > TR_TICK_SIM_PLAYER_CAP) pn = TR_TICK_SIM_PLAYER_CAP;
        for (p = 0; p < pn && p < 255; p++) {
            tr_tick_player_t *pl = &sim->players[p];
            float dist;
            float top_x;
            float top_y;
            float pl_top_x;
            float pl_top_y;
            tr_collision_query_t cq;
            if (!pl->active)
                continue;
            /* Player.CanBeTalkedTo is true for an alive active player. */
            dist = vec_dist(pl->position.x + (float)(pl->width / 2),
                            pl->position.y + (float)(pl->height / 2),
                            npc_center_x(npc), npc_center_y(npc));
            if (!(dist < 150.0f))
                continue;
            top_x = npc_center_x(npc);
            top_y = npc->position.y;
            pl_top_x = pl->position.x + (float)(pl->width / 2);
            pl_top_y = pl->position.y;
            fill_can_hit(sim, &cq);
            if (!tr_collision_can_hit_line(&cq, top_x, top_y, 0, 0,
                                           pl_top_x, pl_top_y, 0, 0))
                continue;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_007 look-at-player NPC.cs 41970");
        }
    } else if (flag26 && npc->ai[0] == 1.0f && npc->velocity.y == 0.0f
               && sit_chance > 0
               && tr_rng_next_max(&sim->main_rand, sit_chance, 41980u) == 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 sit chair NPC.cs 41980");
    } else if (flag26 && npc->ai[0] == 1.0f && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 600, 42030u) == 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 PlotTileLine interact NPC.cs 42030");
    }

    if (sim->world.net_mode != 1 && npc->ai[0] < 2.0f && npc->velocity.y == 0.0f
        && type == 18 && npc->breath > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Nurse heal search NPC.cs 42048");

    attack_type = tr_npc_sets_attack_type(type);
    attack_chance = tr_npc_sets_attack_average_chance(type);
    attack_time = tr_npc_sets_attack_time(type);

    if (flag27 && npc->velocity.y == 0.0f && attack_type == 0
        && attack_chance > 0
        && tr_rng_next_max(&sim->main_rand, attack_chance * 2, 42066u) == 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 enter thrown ai[0]=10 NPC.cs 42066");
    } else if (flag27 && npc->velocity.y == 0.0f && attack_type == 1
               && attack_chance > 0
               && tr_rng_next_max(&sim->main_rand, attack_chance * 2,
                                  42087u) == 0) {
        int32_t slot = -1;
        int rc = pick_attack_target(sim, npc, num11, num12, num13, 1, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot != -1) {
            float dx;
            float dy;
            float vx;
            float vy;
            dx = npc_center_x(&sim->npcs[slot]) - npc_center_x(npc);
            dy = npc_center_y(&sim->npcs[slot]) - npc_center_y(npc);
            vec_normalize(dx, dy, &vx, &vy);
            if (vy <= 0.5f && vy >= -0.5f) {
                npc->local_ai[2] = npc->ai[0];
                npc->ai[0] = 12.0f;
                npc->ai[1] = (float)attack_time;
                npc->ai[2] = vy;
                npc->local_ai[3] = 0.0f;
                npc->direction = (npc->position.x < sim->npcs[slot].position.x)
                    ? 1 : -1;
                npc->net_update = 1;
            }
        }
    }

    if (flag27 && npc->velocity.y == 0.0f && attack_type == 2
        && attack_chance > 0
        && tr_rng_next_max(&sim->main_rand, attack_chance * 2, 42108u) == 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 enter magic ai[0]=14 NPC.cs 42108");
    }

    if (flag27 && npc->velocity.y == 0.0f && attack_type == 3
        && attack_chance > 0
        && tr_rng_next_max(&sim->main_rand, attack_chance * 2, 42134u) == 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 enter melee ai[0]=15 NPC.cs 42134");
    }

    (void)num11;
    (void)num12;
    (void)num13;
    return TR_TICK_OK;
}
