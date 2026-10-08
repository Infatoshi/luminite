/* Exact port of the inline aiStyle 106 body (Mysterious Portal).
 * Oracle: NPC.cs 31922-31987. Census ai_styles.json style=106.
 * Type 549 Mysterious Portal. Unknown types fail closed.
 * FindFrame: VanillaFindFrame case 549. NPC.cs 51591-51600.
 * SpawnMonsterFromGate and checkDead stay fail-closed until a fixture
 * reaches them. PlayTrackedSound / GetActiveSound are no-ops on dedServ
 * and always yield SlotId.Invalid.ToFloat(). */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <stdint.h>

static const int32_t k_style106_types[] = {
    549
};

int tr_npc_style106_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style106_types) / sizeof(k_style106_types[0]); i++) {
        if (k_style106_types[i] == type)
            return 1;
    }
    return 0;
}

static float slot_id_invalid_float(void)
{
    union {
        uint32_t u;
        float f;
    } conv;
    /* SlotId.Invalid = new SlotId(65535u). SlotId.cs 5, 60. */
    conv.u = 65535u;
    return conv.f;
}

static int any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n;

    /* NPC.AnyNPCs. NPC.cs 73327-73334. */
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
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

static float mathhelper_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 237. */
    return a + (b - a) * t;
}

static int32_t count_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i, n = sim->npc_count, c = 0;

    /* NPC.CountNPCS. */
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++)
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            c++;
    return c;
}

static int gate_new(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type)
{
    int32_t slot = 200;

    return tr_npc_new(sim, x, y, type, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
}

/* DD2Event.Difficulty_1_SpawnMonsterFromGate. DD2Event.cs 853-919. One
 * active player, so the per-player scaling loop never runs. Tier 2 and 3
 * stay fail-closed until a fixture reaches them. */
static int spawn_monster_from_gate(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t wave = sim->world.npc_wave_number;
    int32_t num = 50, num2 = 6, num3 = 6;
    int32_t goblins;

    if (sim->world.dd2_event_ongoing_difficulty == 2
        || sim->world.dd2_event_ongoing_difficulty == 3)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DD2 tier %d SpawnMonsterFromGate DD2Event.cs 437",
                                (int)sim->world.dd2_event_ongoing_difficulty);
    if (wave > 4)
        num2 = 12;
    else if (wave > 3)
        num2 = 8;
    if (wave > 4)
        num3 = 8;
    goblins = count_npcs(sim, 552) + count_npcs(sim, 555);
    switch (wave) {
    case 1:
        if (goblins < num)
            return gate_new(sim, x, y, 552);
        return TR_TICK_OK;
    case 2:
        if (goblins < num)
            return gate_new(sim, x, y,
                            tr_rng_next_max(&sim->main_rand, 7, 878u) != 0 ? 552 : 555);
        return TR_TICK_OK;
    case 3:
        if (tr_rng_next_max(&sim->main_rand, 6, 881u) == 0 && count_npcs(sim, 561) < num2)
            return gate_new(sim, x, y, 561);
        if (goblins < num)
            return gate_new(sim, x, y,
                            tr_rng_next_max(&sim->main_rand, 5, 884u) != 0 ? 552 : 555);
        return TR_TICK_OK;
    case 4:
        if (tr_rng_next_max(&sim->main_rand, 12, 887u) == 0 && count_npcs(sim, 558) < num3)
            return gate_new(sim, x, y, 558);
        if (tr_rng_next_max(&sim->main_rand, 5, 889u) == 0 && count_npcs(sim, 561) < num2)
            return gate_new(sim, x, y, 561);
        if (goblins < num)
            return gate_new(sim, x, y,
                            tr_rng_next_max(&sim->main_rand, 5, 892u) != 0 ? 552 : 555);
        return TR_TICK_OK;
    case 5: {
        /* GetInvasionStatus: Difficulty_1_GetRequiredWaveKills wave 5. */
        int32_t required = 140;
        int32_t current = (int32_t)sim->world.npc_wave_kills;

        if (!sim->world.dd2_event_downed_dark_mage_t1 && current > 139)
            current = 139;
        if ((float)current > (float)required * 0.5f && count_npcs(sim, 564) == 0) {
            int rc = gate_new(sim, x, y, 564);

            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 10, 901u) == 0 && count_npcs(sim, 558) < num3)
            return gate_new(sim, x, y, 558);
        if (tr_rng_next_max(&sim->main_rand, 4, 903u) == 0 && count_npcs(sim, 561) < num2)
            return gate_new(sim, x, y, 561);
        if (goblins < num)
            return gate_new(sim, x, y,
                            tr_rng_next_max(&sim->main_rand, 4, 906u) != 0 ? 552 : 555);
        return TR_TICK_OK;
    }
    default:
        return gate_new(sim, x, y, 552);
    }
}

int tr_npc_ai_style_106(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t rate;
    int on_hold;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_106 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_106 has no checkpoint");
    if (!tr_npc_style106_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=106 NPC.cs 31922",
                                (int)npc->type);

    /* Lighting.AddLight is presentation. NPC.cs 31924-31925. */

    if (npc->ai[1] == 0.0f) {
        if (npc->local_ai[0] == 0.0f) {
            /* PlayTrackedSound is a no-op. NPC.cs 31929. */
            npc->local_ai[3] = slot_id_invalid_float();
        }
        if (npc->local_ai[0] > 150.0f) {
            /* GetActiveSound returns null on dedServ. NPC.cs 31934-31936. */
            npc->local_ai[3] = slot_id_invalid_float();
        }
        on_hold = (sim->world.dd2_event_time_left_until_spawning_begins != 0)
            ? 1 : 0;
        /* DD2Event.EnemySpawningIsOnHold. DD2Event.cs 60. */
        if (!on_hold)
            npc->ai[0] += 1.0f;
        rate = sim->world.dd2_event_lane_spawn_rate;
        if (npc->ai[0] >= (float)rate) {
            if (npc->ai[0] >= (float)(rate * 3))
                npc->ai[0] = 0.0f;
            npc->net_update = 1;
            if (sim->world.net_mode != 1) {
                if (rate == 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented LaneSpawnRate 0 NPC.cs 31947");
                if ((int32_t)npc->ai[0] % rate == 0) {
                    /* DD2Event.SpawnMonsterFromGate(base.Bottom). NPC.cs 31948. */
                    int rc = spawn_monster_from_gate(
                        sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)),
                        tr_f32_to_i32(npc->position.y + (float)npc->height));

                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        npc->local_ai[0] += 1.0f;
        if (npc->local_ai[0] > 180.0f)
            npc->local_ai[0] = 180.0f;
        if (sim->world.net_mode != 1 && npc->local_ai[0] >= 180.0f) {
            if (any_npcs(sim, 548)) {
                npc->dont_take_damage = 1;
                return TR_TICK_OK;
            }
            npc->ai[1] = 1.0f;
            npc->ai[0] = 0.0f;
            npc->dont_take_damage = 1;
        }
    } else if (npc->ai[1] == 1.0f) {
        npc->ai[0] += 1.0f;
        npc->scale = mathhelper_lerp(1.0f, 0.05f,
                                     get_lerp_value(500.0f, 600.0f, npc->ai[0]));
        /* GetActiveSound is null; PlayTrackedSound returns Invalid.
         * Volume write and Stop are skipped. NPC.cs 31972-31978 / 31985. */
        npc->local_ai[3] = slot_id_invalid_float();
        if (npc->ai[0] >= 550.0f) {
            npc->dont_take_damage = 0;
            npc->life = 0;
            /* NPC.checkDead. NPC.cs 31982 / 59362. */
            {
                int rc = tr_npc_check_dead(sim, npc);

                if (rc != TR_TICK_OK)
                    return rc;
            }
            npc->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style106(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t frames;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 549. NPC.cs 51591-51600. */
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
    if (npc->type != 549) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-106 type NPC.cs 51591");
    }
    npc->sprite_direction = 1;
    npc->rotation = 0.0f;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 6.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
        frames = 0;
        if (npc->type >= 0 && npc->type < 688)
            frames = sim->world.npc_frame_count[npc->type];
        if (npc->frame.y >= num * frames)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
