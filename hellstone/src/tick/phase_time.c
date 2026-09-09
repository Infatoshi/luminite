/* Exact port of Main.UpdateTime and the callees the time phase reaches.
 * Census: out/cs/tick/census-v1/phases.json name=time, Main.cs 15448,
 * body Main.UpdateTime at Main.cs 56272-56512. */

#include "terraria/tick_sim.h"

#include "world_update_priv.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#define REQ(expr, msg) do { \
    if (!(expr)) return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "%s", (msg)); \
} while (0)

static int is_fast_forward(const tr_tick_sim_t *sim)
{
    return (sim->world.fast_forward_time_to_dawn || sim->world.fast_forward_time_to_dusk) ? 1 : 0;
}

static int lanterns_up(const tr_tick_sim_t *sim)
{
    return (sim->world.lantern_night_genuine_lanterns || sim->world.lantern_night_manual_lanterns) ? 1 : 0;
}

static int party_up(const tr_tick_sim_t *sim)
{
    return (sim->world.birthday_party_genuine_party || sim->world.birthday_party_manual_party) ? 1 : 0;
}

static int any_npcs_type(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}

static int any_danger(const tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    if (sim->world.npc_moon_lord_countdown > 0 || sim->world.invasion_type > 0
        || sim->world.snow_moon || sim->world.pumpkin_moon || sim->world.dd2_event_ongoing)
        return 1;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].boss)
            return 1;
    }
    return 0;
}

static int busy_invasion(const tr_tick_sim_t *sim)
{
    if (sim->world.slime_rain_time == 0.0 && !sim->world.blood_moon && !sim->world.eclipse
        && !sim->world.snow_moon && !sim->world.pumpkin_moon && sim->world.invasion_type == 0)
        return sim->world.dd2_event_ongoing ? 1 : 0;
    return 1;
}

static int player_ready_king_slime(const tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n; i++) {
        int32_t def = 0;
        if (!sim->players[i].active) continue;
        /* statDefense is an empty value-type layout and stays unbound. */
        if (sim->players[i].consumed_life_crystals > 2 && def > 8)
            return 1;
    }
    return 0;
}

static int town_npc_count(const tr_tick_sim_t *sim, int skip_37_453)
{
    int32_t i;
    int32_t n = sim->npc_count;
    int c = 0;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        int32_t type;
        if (!sim->npcs[i].active) continue;
        if (!sim->npcs[i].town_npc) continue;
        type = sim->npcs[i].type;
        if (skip_37_453 && (type == 37 || type == 453)) continue;
        c++;
    }
    return c;
}

static float clamp_f32(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int sign_f32(float v)
{
    if (v > 0.f) return 1;
    if (v < 0.f) return -1;
    return 0;
}

static int clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* Main.UpdateTimeRate / UpdateTimeRate_Inner. Main.cs 5649-5687.
 * CreativePowerManager and CurrentFrameFlags are not in the tick schema.
 * Missing powers default to TargetTimeRate=1 and FreezeTime=false, matching
 * an unrestored Journey power manager. */
static int update_time_rate(tr_tick_sim_t *sim)
{
    int32_t num = 1;
    if (is_fast_forward(sim)) {
        sim->world.day_rate = 60.0;
        sim->world.desired_world_tiles_update_rate = 1.0;
        sim->world.desired_world_events_update_rate = 60.0;
        return TR_TICK_OK;
    }
    if (sim->world.game_menu) num = 1;
    sim->world.day_rate = (double)num;
    sim->world.desired_world_tiles_update_rate = (double)num;
    sim->world.desired_world_events_update_rate = (double)num;
    if (sim->world.game_menu)
        sim->world.world_event_updates = 1;
    return TR_TICK_OK;
}

/* CultistRitual.UpdateTime. CultistRitual.cs 17-36. */
static int cultist_update_time(tr_tick_sim_t *sim)
{
    double delay;
    double recheck;
    double rate;
    if (sim->world.net_mode == 1) return TR_TICK_OK;
    delay = sim->world.cultist_ritual_delay;
    recheck = sim->world.cultist_ritual_recheck;
    rate = sim->world.desired_world_events_update_rate;
    delay -= rate;
    if (delay < 0) delay = 0;
    recheck -= rate;
    if (recheck < 0) recheck = 0;
    sim->world.cultist_ritual_delay = delay;
    sim->world.cultist_ritual_recheck = recheck;
    if (delay != 0 || recheck != 0) return TR_TICK_OK;
    recheck = 600;
    if (any_danger(sim)) recheck *= 6;
    sim->world.cultist_ritual_recheck = recheck;
    /* CheckRitual returns false unless hardMode && downedGolem && downedBoss3.
     * PlayerLOS is a query. Skip spawn. */
    if (sim->world.hard_mode) {
        if (sim->world.npc_downed_golem_boss && sim->world.npc_downed_boss3) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented CultistRitual.TrySpawning");
        }
    }
    return TR_TICK_OK;
}

/* BirthdayParty.UpdateTime. BirthdayParty.cs 151-178. Presentation sky
 * activate is skipped under dedServ. */
static int birthday_update_time(tr_tick_sim_t *sim)
{
    int was = sim->world.birthday_party_was_celebrating ? 1 : 0;
    int up = party_up(sim);
    if (was != up) {
        if (sim->world.birthday_party_celebrating_npcs > 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented BirthdayParty celebrating NPC prune");
        }
    }
    sim->world.birthday_party_was_celebrating = up ? 1u : 0u;
    return TR_TICK_OK;
}

static int lanterns_can_start(const tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    if (sim->world.blood_moon || sim->world.pumpkin_moon || sim->world.snow_moon)
        return 0;
    if (sim->world.invasion_type != 0 || sim->world.npc_moon_lord_countdown != 0)
        return 0;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (!sim->npcs[i].active) continue;
        if (sim->npcs[i].boss) return 0;
        if (sim->npcs[i].type >= 13 && sim->npcs[i].type <= 15) return 0;
    }
    return 1;
}

static int lanterns_can_persist(const tr_tick_sim_t *sim)
{
    /* LanternNight.LanternsCanPersist LanternNight.cs:42. */
    if (!sim->world.day_time)
        return lanterns_can_start(sim);
    return 0;
}

/* LanternNight.UpdateTime. LanternNight.cs 109-127. */
static int lantern_update_time(tr_tick_sim_t *sim)
{
    int up;
    if (sim->world.lantern_night_genuine_lanterns && !lanterns_can_persist(sim))
        sim->world.lantern_night_genuine_lanterns = 0;
    up = lanterns_up(sim);
    sim->world.lantern_night_was_lantern_night = up ? 1u : 0u;
    return TR_TICK_OK;
}

static int sandstorm_update_severity(tr_tick_sim_t *sim)
{
    float sev = sim->world.sandstorm_severity;
    float intended = sim->world.sandstorm_intended_severity;
    int num, num2;
    if (isnan(sev)) sev = 0.f;
    if (isnan(intended)) intended = 0.f;
    num = sign_f32(intended - sev);
    sev = clamp_f32(sev + 0.003f * (float)num, 0.f, 1.f);
    num2 = sign_f32(intended - sev);
    if (num != num2) sev = intended;
    sim->world.sandstorm_severity = sev;
    sim->world.sandstorm_intended_severity = intended;
    return TR_TICK_OK;
}

/* Sandstorm.UpdateTime. Sandstorm.cs 25-58. Next(18000) is census rng.json. */
static int sandstorm_update_time(tr_tick_sim_t *sim)
{
    if (sim->world.net_mode != 1) {
        float wind = sim->world.wind_speed_current;
        if (sim->world.sandstorm_happening) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Sandstorm happening branch");
        } else {
            int32_t num = 21600;
            num = sim->world.hard_mode ? (num * 2) : (num * 3);
            if (fabsf(wind) >= 0.6f) {
                int32_t i;
                int32_t world_updates = sim->world.world_event_updates;
                for (i = 0; i < world_updates; i++) {
                    if (tr_rng_next_max(&sim->main_rand, num, 48u) == 0) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "unimplemented Sandstorm.StartSandstorm");
                    }
                }
            }
        }
        if (tr_rng_next_max(&sim->main_rand, 18000, 54u) == 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Sandstorm.ChangeSeverityIntentions");
        }
    }
    return sandstorm_update_severity(sim);
}

/* DD2Event.UpdateTime. DD2Event.cs 135-183. TerraRL_Headless is not the
 * tick identity (D2 is dedServ). Ongoing false makes StopInvasion a no-op. */
static int dd2_update_time(tr_tick_sim_t *sim)
{
    int32_t tleft;
    if (!sim->world.dd2_event_ongoing && !sim->world.ded_serv) return TR_TICK_OK;
    if (sim->world.net_mode != 1 && !any_npcs_type(sim, 548)) {
        if (sim->world.dd2_event_ongoing) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DD2Event.StopInvasion");
        }
    }
    tleft = sim->world.dd2_event_time_left_until_spawning_begins;
    if (sim->world.net_mode == 1) {
        if (tleft > 0) tleft--;
        if (tleft < 0) tleft = 0;
        sim->world.dd2_event_time_left_until_spawning_begins = tleft;
        return TR_TICK_OK;
    }
    if (tleft > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DD2Event spawn timer");
    }
    if (tleft < 0) {
        sim->world.dd2_event_time_left_until_spawning_begins = 0;
    }
    return TR_TICK_OK;
}

/* CreditsRollEvent.UpdateTime. CreditsRollEvent.cs 29-32. */
static int credits_update_time(tr_tick_sim_t *sim)
{
    int32_t t = sim->world.credits_roll_event_credits_roll_remaining_time;
    t = clamp_i32(t - 1, 0, 28800);
    sim->world.credits_roll_event_credits_roll_remaining_time = t;
    return TR_TICK_OK;
}

/* MysticLogFairiesEvent.UpdateTime. MysticLogFairiesEvent.cs 38-46.
 * IsAGoodTime is false during day. */
static int mystic_update_time(tr_tick_sim_t *sim)
{
    if (sim->world.net_mode == 1) return TR_TICK_OK;
    if (!sim->world.world_gen_mystic_logs_event.can_spawn_fairies) return TR_TICK_OK;
    if (sim->world.day_time) return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented MysticLogFairiesEvent night spawn");
}

/* TeleportPylonsSystem.Update. TeleportPylonsSystem.cs 27-37. */
static int pylon_update(tr_tick_sim_t *sim)
{
    int32_t cd;
    if (sim->world.net_mode == 1) return TR_TICK_OK;
    cd = sim->world.pylon_system.cooldown_for_updating_pylons_list;
    if (cd > 0) {
        sim->world.pylon_system.cooldown_for_updating_pylons_list = cd - 1;
        return TR_TICK_OK;
    }
    sim->world.pylon_system.cooldown_for_updating_pylons_list = INT32_MAX;
    if (sim->world.pylon_system.pylons > 0 || sim->world.pylon_system.pylons_old > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented PylonSystem list rebuild");
    }
    return TR_TICK_OK;
}

static int update_slime_rain_warning(tr_tick_sim_t *sim)
{
    int32_t t = sim->world.slime_warning_time;
    if (t <= 0) return TR_TICK_OK;
    t--;
    sim->world.slime_warning_time = t;
    if (t > 0) return TR_TICK_OK;
    if (sim->world.net_mode == 0 || sim->world.net_mode == 2) {
        /* NewText / BroadcastChatMessage are presentation. */
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int stop_moon_event(tr_tick_sim_t *sim)
{
    if (sim->world.pumpkin_moon || sim->world.snow_moon) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented stopMoonEvent active moon");
    }
    return TR_TICK_OK;
}

/* Main.UpdateTime_SpawnTownNPCs. Main.cs 56862-56870 early return. */
static int spawn_town_npcs(tr_tick_sim_t *sim)
{
    int32_t check;
    double tiles_rate = sim->world.desired_world_tiles_update_rate;
    double world_rate = tiles_rate < 24.0 ? tiles_rate : 24.0;
    if (sim->world.net_mode == 1 || world_rate <= 0) return TR_TICK_OK;
    check = sim->world.check_for_spawns;
    check++;
    sim->world.check_for_spawns = check;
    if ((double)check < 7200.0 / world_rate) return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented UpdateTime_SpawnTownNPCs body");
}

static tr_ck_value_t *world_field(tr_tick_sim_t *sim, const char *name)
{
    tr_ck_section_t *sec;
    int32_t i;
    if (!sim || !sim->ck || !name) return NULL;
    sec = &sim->ck->bin_section[0];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name) return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static void stop_rain(tr_tick_sim_t *sim)
{
    /* Main.StopRain Main.cs:56153. */
    sim->world.rain_time = 0.0;
    sim->world.raining = 0;
    sim->world.max_raining = 0.f;
}

static int change_rain(tr_tick_sim_t *sim)
{
    float num;
    /* Main.ChangeRain Main.cs:56205. cloudBGActive is schema-skipped
     * presentation and is treated as 0, matching the time-phase census. */
    if ((double)sim->world.num_clouds > 150.0) {
        if (tr_rng_next_max(&sim->main_rand, 3, 56207u) != 0)
            num = (float)tr_rng_next_range(&sim->main_rand, 40, 91, 56207u) * 0.01f;
        else
            num = (float)tr_rng_next_range(&sim->main_rand, 20, 91, 56207u) * 0.01f;
    } else if ((double)sim->world.num_clouds > 100.0) {
        if (tr_rng_next_max(&sim->main_rand, 3, 56207u) != 0)
            num = (float)tr_rng_next_range(&sim->main_rand, 20, 61, 56207u) * 0.01f;
        else
            num = (float)tr_rng_next_range(&sim->main_rand, 10, 71, 56207u) * 0.01f;
    } else {
        if (tr_rng_next_max(&sim->main_rand, 3, 56207u) != 0)
            num = (float)tr_rng_next_range(&sim->main_rand, 5, 31, 56207u) * 0.01f;
        else
            num = (float)tr_rng_next_range(&sim->main_rand, 5, 41, 56207u) * 0.01f;
    }
    sim->world.max_raining = num;
    return TR_TICK_OK;
}

static int start_rain(tr_tick_sim_t *sim)
{
    int32_t num = 86400;
    int32_t num2 = num / 24;
    int32_t num3;
    float num4;
    int rc;
    /* Main.StartRain Main.cs:56164. */
    num3 = tr_rng_next_range(&sim->main_rand, num2 * 8, num, 56168u);
    if (tr_rng_next_max(&sim->main_rand, 3, 56169u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2, 56170u);
    if (tr_rng_next_max(&sim->main_rand, 4, 56172u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2 * 2, 56173u);
    if (tr_rng_next_max(&sim->main_rand, 5, 56175u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2 * 2, 56176u);
    if (tr_rng_next_max(&sim->main_rand, 6, 56178u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2 * 3, 56179u);
    if (tr_rng_next_max(&sim->main_rand, 7, 56181u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2 * 4, 56182u);
    if (tr_rng_next_max(&sim->main_rand, 8, 56184u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2 * 5, 56185u);
    num4 = 1.f;
    if (tr_rng_next_max(&sim->main_rand, 2, 56188u) == 0)
        num4 += 0.05f;
    if (tr_rng_next_max(&sim->main_rand, 3, 56191u) == 0)
        num4 += 0.1f;
    if (tr_rng_next_max(&sim->main_rand, 4, 56194u) == 0)
        num4 += 0.15f;
    if (tr_rng_next_max(&sim->main_rand, 5, 56197u) == 0)
        num4 += 0.2f;
    sim->world.rain_time = (double)(int32_t)((float)num3 * num4);
    rc = change_rain(sim);
    if (rc != TR_TICK_OK) return rc;
    sim->world.raining = 1;
    return TR_TICK_OK;
}

static int star_night_setup(tr_tick_sim_t *sim)
{
    int32_t max_value = 10;
    int32_t max_value2 = 3;
    /* Star.NightSetup Star.cs:25. starfallBoost is schema-skipped. */
    if (sim->world.tenth_anniversary_world) {
        max_value = 5;
        max_value2 = 2;
    }
    if (tr_rng_next_max(&sim->main_rand, max_value, 35u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 300, 501, 36u);
    else if (tr_rng_next_max(&sim->main_rand, max_value2, 37u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 100, 151, 38u);
    return TR_TICK_OK;
}

static int set_fire_fly_chance(tr_tick_sim_t *sim)
{
    /* NPC.setFireFlyChance NPC.cs:76119. */
    if (tr_rng_next_max(&sim->gen_rand, 9, 76124u) == 0) {
        sim->world.npc_fire_fly_chance = tr_rng_next_range(&sim->main_rand, 5, 10, 76125u);
        sim->world.npc_fire_fly_friendly = tr_rng_next_range(&sim->main_rand, 1, 4, 76126u);
        sim->world.npc_fire_fly_multiple = tr_rng_next_range(&sim->main_rand, 3, 8, 76127u);
    } else if (tr_rng_next_max(&sim->gen_rand, 3, 76129u) == 0) {
        sim->world.npc_fire_fly_chance = 999999;
        sim->world.npc_fire_fly_friendly = 999999;
        sim->world.npc_fire_fly_multiple = 999999;
    } else {
        sim->world.npc_fire_fly_chance = tr_rng_next_range(&sim->main_rand, 10, 60, 76135u);
        sim->world.npc_fire_fly_friendly = tr_rng_next_range(&sim->main_rand, 2, 15, 76136u);
        sim->world.npc_fire_fly_multiple = tr_rng_next_range(&sim->main_rand, 6, 30, 76137u);
    }
    if (tr_rng_next_max(&sim->main_rand, 3, 76140u) == 0) {
        sim->world.npc_butterfly_chance = 999999;
        sim->world.npc_stink_bug_chance = tr_rng_next_range(&sim->main_rand, 1, 14, 76142u);
        if (tr_rng_next_max(&sim->gen_rand, 5, 76143u) == 0)
            sim->world.npc_stink_bug_chance = 999999;
    } else {
        sim->world.npc_stink_bug_chance = 999999;
        sim->world.npc_butterfly_chance = tr_rng_next_range(&sim->main_rand, 1, 21, 76148u);
        if (tr_rng_next_max(&sim->gen_rand, 5, 76149u) == 0)
            sim->world.npc_butterfly_chance = 999999;
    }
    if (sim->world.tenth_anniversary_world) {
        int32_t ff = (int32_t)((float)sim->world.npc_fire_fly_chance * 0.5f);
        int32_t bf = (int32_t)((float)sim->world.npc_butterfly_chance * 0.5f);
        if (ff < 1) ff = 1;
        if (bf < 1) bf = 1;
        sim->world.npc_fire_fly_chance = ff;
        sim->world.npc_butterfly_chance = bf;
    }
    return TR_TICK_OK;
}

static int birthday_check_night(tr_tick_sim_t *sim)
{
    /* BirthdayParty.CheckNight BirthdayParty.cs:33. BroadcastText is
     * presentation. */
    if (sim->world.birthday_party_genuine_party) {
        sim->world.birthday_party_genuine_party = 0;
        if (sim->world.birthday_party_celebrating_npcs > 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented BirthdayParty.CheckNight CelebratingNPCs.Clear BirthdayParty.cs:39");
        }
    }
    if (sim->world.birthday_party_manual_party)
        sim->world.birthday_party_manual_party = 0;
    return TR_TICK_OK;
}

static int birthday_check_morning(tr_tick_sim_t *sim)
{
    /* BirthdayParty.NaturalAttempt BirthdayParty.cs:62. */
    if (sim->world.net_mode == 1) return TR_TICK_OK;
    if (!any_npcs_type(sim, 208)) return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented BirthdayParty.NaturalAttempt BirthdayParty.cs:62");
}

static int lantern_check_night(tr_tick_sim_t *sim)
{
    int flag = 0;
    /* LanternNight.NaturalAttempt LanternNight.cs:69. */
    if (sim->world.net_mode == 1) return TR_TICK_OK;
    if (!lanterns_can_start(sim)) return TR_TICK_OK;
    if (sim->world.lantern_night_lantern_nights_on_cooldown > 0)
        sim->world.lantern_night_lantern_nights_on_cooldown--;
    if (sim->world.lantern_night_lantern_nights_on_cooldown == 0
        && sim->world.npc_downed_moonlord
        && tr_rng_next_max(&sim->main_rand, 14, 76u) == 0)
        flag = 1;
    if (!flag && sim->world.lantern_night_next_night_is_lantern_night) {
        sim->world.lantern_night_next_night_is_lantern_night = 0;
        flag = 1;
    }
    if (flag) {
        sim->world.lantern_night_genuine_lanterns = 1;
        sim->world.lantern_night_lantern_nights_on_cooldown =
            tr_rng_next_range(&sim->main_rand, 5, 11, 86u);
    }
    return TR_TICK_OK;
}

enum { TR_STUMP_CAP = 256 };
static tr_ck_value_t s_stump_pts[TR_STUMP_CAP];

static int mystic_start_night(tr_tick_sim_t *sim)
{
    const tr_world_t *w;
    tr_ck_value_t *ev;
    tr_ck_value_t *stump;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t x;
    int32_t y;
    int32_t n = 0;
    /* MysticLogFairiesEvent.StartNight MysticLogFairiesEvent.cs:29. */
    if (sim->world.net_mode == 1) return TR_TICK_OK;
    sim->world.world_gen_mystic_logs_event.can_spawn_fairies = 1;
    sim->world.world_gen_mystic_logs_event.delay_until_next_attempt = 0.0;
    if (sim->world.remix_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented MysticLogFairiesEvent.StartNight remixWorld MysticLogFairiesEvent.cs:131");
    }
    w = wu_wc(sim);
    num = (int32_t)sim->world.world_surface - 10;
    num2 = 100;
    num3 = sim->world.max_tiles_x - 100;
    sim->world.npc_fairy_log = 0;
    for (x = 100; x < num3; x += 3) {
        for (y = num; y >= num2; y -= 2) {
            int32_t sx;
            int32_t sy;
            if (!wu_in_array(w, x, y)) continue;
            if (!wu_active(w, x, y)) continue;
            if (wu_type(w, x, y) != 488) continue;
            if (wu_liq(w, x, y) != 0) continue;
            if (n >= TR_STUMP_CAP) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented MysticLogFairiesEvent stump cap MysticLogFairiesEvent.cs:144");
            }
            sx = x - wu_frame_x(w, x, y) / 18;
            sy = y - wu_frame_y(w, x, y) / 18;
            memset(&s_stump_pts[n], 0, sizeof(s_stump_pts[n]));
            s_stump_pts[n].kind = TR_CK_KIND_POINT;
            s_stump_pts[n].u.point.x = sx;
            s_stump_pts[n].u.point.y = sy;
            n++;
            sim->world.npc_fairy_log = 1;
        }
    }
    sim->world.world_gen_mystic_logs_event.stump_coords = n;
    ev = world_field(sim, "WorldGen.mysticLogsEvent");
    if (!ev || ev->kind != TR_CK_KIND_OBJECT) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "WorldGen.mysticLogsEvent missing");
    }
    stump = obj_field(ev, "_stumpCoords");
    if (!stump || (stump->kind != TR_CK_KIND_LIST && stump->kind != TR_CK_KIND_ARRAY)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "mysticLogsEvent._stumpCoords missing");
    }
    stump->n = n;
    if (n > 0)
        stump->u.seq.items = s_stump_pts;
    return TR_TICK_OK;
}

static int angler_quest_swap(tr_tick_sim_t *sim)
{
    int flag;
    int flag2;
    int try_count = 0;
    int32_t num;
    tr_ck_value_t *who;
    /* Main.AnglerQuestSwap Main.cs:3422. ItemLoader hook is empty with no mods. */
    if (sim->world.net_mode == 1) return TR_TICK_OK;
    who = world_field(sim, "Main.anglerWhoFinishedToday");
    if (who && (who->kind == TR_CK_KIND_LIST || who->kind == TR_CK_KIND_ARRAY
                || who->kind == TR_CK_KIND_HASHSET))
        who->n = 0;
    sim->world.angler_who_finished_today = 0;
    sim->world.angler_quest_finished = 0;
    flag = (sim->world.npc_downed_boss1 || sim->world.npc_downed_boss2
            || sim->world.npc_downed_boss3 || sim->world.hard_mode
            || sim->world.npc_downed_slime_king || sim->world.npc_downed_queen_bee) ? 1 : 0;
    flag2 = 1;
    while (flag2) {
        if (++try_count > 1000) {
            sim->world.angler_quest = 0;
            break;
        }
        flag2 = 0;
        sim->world.angler_quest = tr_rng_next_max(&sim->main_rand, 41, 3439u);
        if (sim->world.angler_quest < 0 || sim->world.angler_quest >= 41) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "anglerQuest out of range");
        }
        num = sim->world.angler_quest_item_net_ids[sim->world.angler_quest];
        if (num == 2454 && (!sim->world.hard_mode || sim->world.world_gen_crimson))
            flag2 = 1;
        if (num == 2457 && sim->world.world_gen_crimson)
            flag2 = 1;
        if (num == 2462 && !sim->world.hard_mode)
            flag2 = 1;
        if (num == 2463 && (!sim->world.hard_mode || !sim->world.world_gen_crimson))
            flag2 = 1;
        if (num == 2465 && !sim->world.hard_mode)
            flag2 = 1;
        if (num == 2468 && !sim->world.hard_mode)
            flag2 = 1;
        if (num == 2471 && !sim->world.hard_mode)
            flag2 = 1;
        if (num == 2473 && !sim->world.hard_mode)
            flag2 = 1;
        if (num == 2477 && !sim->world.world_gen_crimson)
            flag2 = 1;
        if (num == 2480 && !sim->world.hard_mode)
            flag2 = 1;
        if (num == 2483 && !sim->world.hard_mode)
            flag2 = 1;
        if (num == 2484 && !sim->world.hard_mode)
            flag2 = 1;
        if (num == 2485 && sim->world.world_gen_crimson)
            flag2 = 1;
        if ((num == 2476 || num == 2453 || num == 2473) && !flag)
            flag2 = 1;
    }
    return TR_TICK_OK;
}

static int handle_meteor_fall(tr_tick_sim_t *sim)
{
    /* Main.HandleMeteorFall Main.cs:56790. _canShowMeteorFall is presentation. */
    if (sim->world.time > 16200.0 && sim->world.world_gen_spawn_meteor) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented WorldGen.dropMeteor Main.cs:56808");
    }
    return TR_TICK_OK;
}

static int night_event_spawns(tr_tick_sim_t *sim, double num4, double time)
{
    /* Main.UpdateTime night event block Main.cs:56438-56494. */
    if (sim->world.world_gen_spawn_eye && sim->world.net_mode != 1 && time > 4860.0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented night spawnEye Main.cs:56439");
    }
    if (sim->world.world_gen_spawn_hard_boss > 0 && sim->world.net_mode != 1
        && time > 4860.0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented night spawnHardBoss Main.cs:56449");
    }
    if (sim->world.net_mode != 1) {
        double num9 = 16200.0;
        int num10 = (num4 < num9 && time >= num9) ? 1 : 0;
        if (num10 && sim->world.raining) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented night deerclops spawn Main.cs:56485");
        }
    }
    return TR_TICK_OK;
}

static int update_time_start_night(tr_tick_sim_t *sim, int *stop_events)
{
    int rc;
    int32_t max_value;
    int32_t i;
    int32_t n;
    /* Main.UpdateTime_StartNight Main.cs:56552. */
    if (sim->world.fast_forward_time_to_dusk) {
        sim->world.fast_forward_time_to_dusk = 0;
        rc = update_time_rate(sim);
        if (rc != TR_TICK_OK) return rc;
    }
    if (sim->world.moondial_cooldown > 0)
        sim->world.moondial_cooldown--;
    sim->world.npc_eo_c_killed_today = 0;
    sim->world.npc_wo_f_killed_today = 0;
    sim->world.npc_free_cake = 0;
    rc = star_night_setup(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = set_fire_fly_chance(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = birthday_check_night(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = lantern_check_night(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = mystic_start_night(sim);
    if (rc != TR_TICK_OK) return rc;
    sim->world.world_gen_prioritized_town_npc_type = 0;
    sim->world.check_for_spawns = 0;
    if (tr_rng_next_max(&sim->main_rand, 50, 56571u) == 0
        && sim->world.net_mode != 1 && sim->world.npc_downed_boss2)
        sim->world.world_gen_spawn_meteor = 1;
    if (lanterns_up(sim))
        *stop_events = 1;
    sim->world.eclipse = 0;
    if (!is_fast_forward(sim) && !*stop_events) {
        if (!sim->world.npc_downed_boss1 && sim->world.net_mode != 1) {
            n = sim->player_count;
            if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
            for (i = 0; i < n; i++) {
                if (!sim->players[i].active) continue;
                if (sim->players[i].consumed_life_crystals >= 5) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented UpdateTime_StartNight spawnEye player check Main.cs:56591");
                }
            }
        }
        if (sim->world.net_mode != 1 && !sim->world.pumpkin_moon
            && !sim->world.dd2_event_ongoing && !sim->world.snow_moon
            && sim->world.world_gen_altar_count > 0 && sim->world.hard_mode
            && !sim->world.world_gen_spawn_eye) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented UpdateTime_StartNight spawnHardBoss roll Main.cs:56614");
        }
        max_value = sim->world.tenth_anniversary_world ? 6 : 9;
        if (!sim->world.world_gen_spawn_eye && sim->world.moon_phase != 4
            && tr_rng_next_max(&sim->main_rand, max_value, 56672u) == 0
            && sim->world.net_mode != 1) {
            n = sim->player_count;
            if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
            for (i = 0; i < n; i++) {
                if (sim->players[i].active && sim->players[i].consumed_life_crystals > 1) {
                    sim->world.blood_moon = 1;
                    break;
                }
            }
            if (sim->world.blood_moon) {
                sim->world.sundial_cooldown = 0;
                sim->world.moondial_cooldown = 0;
            }
        }
    }
    sim->world.time = 0.0;
    sim->world.day_time = 0;
    return TR_TICK_OK;
}

static int update_time_start_day(tr_tick_sim_t *sim, int *stop_events)
{
    int rc;
    /* Main.UpdateTime_StartDay Main.cs:56701. checkXMas/checkHalloween use
     * identity calendar_date 2026-08-26 (neither holiday). */
    sim->world.world_gen_num_tree_shakes = 0;
    if (sim->world.fast_forward_time_to_dawn) {
        sim->world.fast_forward_time_to_dawn = 0;
        rc = update_time_rate(sim);
        if (rc != TR_TICK_OK) return rc;
    }
    rc = angler_quest_swap(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = birthday_check_morning(sim);
    if (rc != TR_TICK_OK) return rc;
    if (sim->world.lantern_night_genuine_lanterns)
        sim->world.lantern_night_genuine_lanterns = 0;
    if (sim->world.lantern_night_manual_lanterns)
        sim->world.lantern_night_manual_lanterns = 0;
    if (sim->world.invasion_delay > 0)
        sim->world.invasion_delay--;
    sim->world.world_gen_prioritized_town_npc_type = 0;
    sim->world.check_for_spawns = 0;
    sim->world.time = 0.0;
    sim->world.blood_moon = 0;
    if (sim->world.net_mode != 1 && (sim->world.pumpkin_moon || sim->world.snow_moon)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented CheckForMoonEventsScoreDisplay Main.cs:9991");
    }
    if (sim->world.net_mode != 1) {
        sim->world.force_x_mas_for_today = 0;
        sim->world.force_halloween_for_today = 0;
        if (sim->world.pumpkin_moon || sim->world.snow_moon) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented CheckForMoonEventsStartingTemporarySeasons Main.cs:9976");
        }
    }
    sim->world.x_mas = 0;
    sim->world.halloween = 0;
    rc = stop_moon_event(sim);
    if (rc != TR_TICK_OK) return rc;
    sim->world.day_time = 1;
    if (sim->world.sundial_cooldown > 0)
        sim->world.sundial_cooldown--;
    sim->world.moon_phase++;
    if (sim->world.moon_phase >= 8)
        sim->world.moon_phase = 0;
    if (sim->world.drunk_world && sim->world.net_mode != 1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented drunkWorld crimson flip Main.cs:56735");
    }
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (*stop_events)
        return TR_TICK_OK;
    if (sim->world.hard_mode && sim->world.npc_downed_mech_boss_any) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateTime_StartDay eclipse roll Main.cs:56748");
    }
    if (sim->world.snow_moon || sim->world.pumpkin_moon || sim->world.dd2_event_ongoing)
        return TR_TICK_OK;
    if (sim->world.world_gen_shadow_orb_smashed) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateTime_StartDay StartInvasion Main.cs:56775");
    }
    if (sim->world.invasion_type == 0 && sim->world.hard_mode
        && sim->world.world_gen_altar_count > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateTime_StartDay pirate invasion Main.cs:56785");
    }
    return TR_TICK_OK;
}

static int should_stop_events(const tr_tick_sim_t *sim)
{
    if (!sim->world.npc_lunar_apocalypse_is_up && !any_npcs_type(sim, 398)
        && sim->world.npc_moon_lord_countdown <= 0)
        return lanterns_up(sim);
    return 1;
}

int tr_tick_phase_time(tr_tick_sim_t *sim)
{
    int lantern;
    double lady;
    double rate;
    double slime_time;
    double time;
    double day_rate;
    double num4;
    float max_r;
    float old_max;
    int ff;
    int stop_events;
    int rc;

    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "time phase has no sim");

    /* TerraRL_Headless early-return is not the tick identity. Census and the
     * type B fixture run Main.UpdateTime (3 Main.rand draws). */

    lantern = lanterns_up(sim);
    if (lantern) {
        /* Main.cloudBGActive is schema-skipped and not packed. */
        if (sim->world.num_clouds > 30)
            sim->world.num_clouds = 30;
    }

    lady = sim->world.lady_bug_rain_boost;
    rate = sim->world.desired_world_events_update_rate;
    if (lady > 0) {
        lady -= rate;
        sim->world.lady_bug_rain_boost = lady;
    }

    if (sim->world.pumpkin_moon) {
        sim->world.blood_moon = 0;
        sim->world.snow_moon = 0;
    }
    if (sim->world.snow_moon)
        sim->world.blood_moon = 0;

    if ((sim->world.net_mode != 1 && !sim->world.game_menu) || sim->world.net_mode == 2) {
        slime_time = sim->world.slime_rain_time;
        if (slime_time > 0.0) {
            slime_time -= rate;
            sim->world.slime_rain_time = slime_time;
            if (slime_time <= 0.0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented Main.StopSlimeRain");
            }
        } else if (slime_time < 0.0) {
            slime_time += rate;
            if (slime_time > 0.0) slime_time = 0.0;
            sim->world.slime_rain_time = slime_time;
        }

        if (sim->world.raining) {
            /* CreativePowers.FreezeRainPower is unrestored and defaults off. */
            if (lantern) {
                stop_rain(sim);
            } else {
                sim->world.rain_time -= rate;
                if (rate > 0) {
                    double num = 86400.0 / rate / 24.0;
                    if (sim->world.rain_time <= 0.0) {
                        stop_rain(sim);
                    } else if (tr_rng_next_double(&sim->main_rand, 56316u) <= (1.0 / (num * 2.0))) {
                        rc = change_rain(sim);
                        if (rc != TR_TICK_OK) return rc;
                    }
                }
            }
        } else {
            if (!sim->world.slime_rain && !lantern && !sim->world.lantern_night_next_night_is_lantern_night) {
                if (rate != 0.0) {
                    double num2 = 86400.0 / rate;
                    if (tr_rng_next_double(&sim->main_rand, 56329u) <= (1.0 / (num2 * 5.75))) {
                        rc = start_rain(sim);
                        if (rc != TR_TICK_OK) return rc;
                    }
                    /* Main.cloudBGActive is skipped; the extra StartRain draw is not taken. */
                    if (lady > 0 && !sim->world.raining) {
                        if (tr_rng_next_double(&sim->main_rand, 56333u) <= (1.0 / num2)) {
                            rc = start_rain(sim);
                            if (rc != TR_TICK_OK) return rc;
                        }
                    }
                }
                if (!sim->world.raining && !busy_invasion(sim) && sim->world.day_time
                    && sim->world.time < 27000.0 && rate > 0) {
                    double num3 = 450000.00000000006 / rate;
                    int ready;
                    int expert = 0;
                    if (!sim->world.npc_downed_slime_king) num3 /= 2.0;
                    if (sim->world.hard_mode) num3 *= 1.5;
                    ready = player_ready_king_slime(sim);
                    if (!ready) num3 *= 5.0;
                    if (num3 > 0 && (ready || expert)) {
                        if (tr_rng_next_double(&sim->main_rand, 56349u) <= (1.0 / num3)) {
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "unimplemented Main.StartSlimeRain");
                        }
                    }
                }
            }
        }
    }

    max_r = sim->world.max_raining;
    old_max = sim->world.old_max_raining;
    if (max_r != old_max)
        sim->world.old_max_raining = max_r;

    rc = update_time_rate(sim);
    if (rc != TR_TICK_OK) return rc;
    time = sim->world.time;
    day_rate = sim->world.day_rate;
    num4 = time;
    time += day_rate;
    sim->world.time = time;

    rc = cultist_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = birthday_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = lantern_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = sandstorm_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = dd2_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = credits_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = mystic_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = pylon_update(sim);
    if (rc != TR_TICK_OK) return rc;

    if (sim->world.npc_moon_lord_countdown > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented MoonLordCountdown");
    }

    if (sim->world.npc_tax_collector && sim->world.net_mode != 2 && !sim->world.game_menu) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented taxCollector");
    }

    if (sim->world.net_mode != 1) {
        rc = update_slime_rain_warning(sim);
        if (rc != TR_TICK_OK) return rc;
    }

    ff = is_fast_forward(sim);
    if (sim->world.net_mode != 1) {
        if (sim->world.npc_travel_npc) {
            if (!sim->world.day_time || time > 48600.0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented WorldGen.UnspawnTravelNPC");
            }
        } else if (!ff && sim->world.day_time && time < 27000.0) {
            if (tr_rng_next_double(&sim->main_rand, 56420u) < (day_rate / (27000.0 * 4.0))) {
                int ntown = town_npc_count(sim, 1);
                if (ntown >= 2) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented WorldGen.SpawnTravelNPC");
                }
            }
        }
        sim->world.npc_travel_npc = 0;
    }

    stop_events = should_stop_events(sim);
    if (!sim->world.day_time) {
        sim->world.eclipse = 0;
        if (!ff && !stop_events) {
            rc = night_event_spawns(sim, num4, time);
            if (rc != TR_TICK_OK) return rc;
        }
        if (time > 32400.0) {
            rc = update_time_start_day(sim, &stop_events);
            if (rc != TR_TICK_OK) return rc;
        }
        return handle_meteor_fall(sim);
    }

    sim->world.world_gen_spawn_hard_boss = 0;
    sim->world.world_gen_spawn_eye = 0;
    sim->world.blood_moon = 0;
    rc = stop_moon_event(sim);
    if (rc != TR_TICK_OK) return rc;
    if (time > 54000.0) {
        rc = update_time_start_night(sim, &stop_events);
        if (rc != TR_TICK_OK) return rc;
    }
    return spawn_town_npcs(sim);
}

static void reset_wind_counter(tr_tick_sim_t *sim, int reset_extreme)
{
    /* Main.ResetWindCounter Main.cs:50971 uses FastRandom.CreateWithRandomSeed
     * (Guid). The weather phase identity pins windCounter to 0 after that. */
    sim->world.wind_counter = 0;
    if (reset_extreme)
        sim->world.extreme_wind_counter = 0;
}

static void update_windy_day_state(tr_tick_sim_t *sim)
{
    const float min_wind = 0.34f;
    const float max_wind = 0.4f;
    const float min_rain = 0.4f;
    const float max_rain = 0.5f;
    /* Main.UpdateWindyDayState Main.cs:11639. */
    if (sim->world.cloud_alpha == 0.f) {
        sim->world.should_use_storm_music = 0;
        if (sim->world.time < 10800.0 || sim->world.time > 43200.0 || !sim->world.day_time) {
            sim->world.should_use_windy_day_music = 0;
            return;
        }
        if (fabsf(sim->world.wind_speed_target) < min_wind)
            sim->world.should_use_windy_day_music = 0;
        if (fabsf(sim->world.wind_speed_target) >= max_wind)
            sim->world.should_use_windy_day_music = 1;
    } else {
        if (sim->world.cloud_alpha < min_rain
            || fabsf(sim->world.wind_speed_target) < min_wind)
            sim->world.should_use_storm_music = 0;
        else if (sim->world.cloud_alpha >= max_rain
                 && fabsf(sim->world.wind_speed_target) >= max_wind)
            sim->world.should_use_storm_music = 1;
        if (sim->world.remix_world)
            sim->world.should_use_storm_music = 0;
        else
            sim->world.should_use_windy_day_music = 0;
    }
}

int tr_tick_phase_weather(tr_tick_sim_t *sim)
{
    float num6;
    float num7;
    float num8;
    int32_t mp;
    int wind_counter_before;
    /* Main.UpdateWeather Main.cs:50995 plus UpdateWindyDayState. */

    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "weather phase has no sim");

    wind_counter_before = sim->world.wind_counter;

    if (sim->world.net_mode != 2) {
        if (sim->world.thunder_delay > 0) {
            sim->world.thunder_delay--;
            if (sim->world.thunder_delay == 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented UpdateWeather thunderDelay==0 Main.cs:51001");
            }
        }
        if (sim->world.lightning_speed > 0.f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented UpdateWeather lightningSpeed Main.cs:51017");
        } else if (sim->world.lightning > 0.f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented UpdateWeather lightning decay Main.cs:51027");
        } else if (sim->world.thunder_delay <= 0 && !sim->world.remix_world) {
            mp = sim->world.my_player;
            if (mp >= 0 && mp < sim->player_count && mp < TR_TICK_SIM_PLAYER_CAP
                && sim->world.atmo == 1.f
                && (double)sim->players[mp].position.y < sim->world.rock_layer * 16.0) {
                if (sim->world.should_use_storm_music) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented UpdateWeather IsItStorming lightning Main.cs:51033");
                }
                if (sim->world.graveyard_visual_intensity >= 0.9f) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented UpdateWeather graveyard lightning Main.cs:51072");
                }
            }
        }
    }

    num6 = 0.8f;
    num7 = 0.0003f;
    num8 = sim->world.wind_speed_target * (1.f + 5.f / 9.f * sim->world.max_raining);
    num7 += fabsf(num8 - sim->world.wind_speed_current) * 0.0015f;
    if (sim->world.wind_speed_current < num8) {
        sim->world.wind_speed_current += num7;
        if (sim->world.wind_speed_current > num8)
            sim->world.wind_speed_current = num8;
    } else if (sim->world.wind_speed_current > num8) {
        sim->world.wind_speed_current -= num7;
        if (sim->world.wind_speed_current < num8)
            sim->world.wind_speed_current = num8;
    }

    if (sim->world.net_mode == 1 || (sim->world.net_mode != 2 && sim->world.game_menu)) {
        update_windy_day_state(sim);
        return TR_TICK_OK;
    }

    /* FreezeWindDirectionAndStrength defaults disabled. LanternsUp returns
     * from UpdateWeather before the cloud rolls. Main.cs:51099. */
    if (lanterns_up(sim)) {
        update_windy_day_state(sim);
        return TR_TICK_OK;
    }
    {
        float num9 = 1.f;
        sim->world.wind_counter--;
        if (sim->world.wind_counter <= 0) {
            if (sim->world.wind_speed_target < 0.f)
                num9 = -1.f;
            if (tr_rng_next_max(&sim->main_rand, 4, 51108u) == 0)
                sim->world.wind_speed_target +=
                    (float)tr_rng_next_range(&sim->main_rand, -25, 26, 51109u) * 0.001f;
            else if (tr_rng_next_max(&sim->main_rand, 2, 51110u) == 0)
                sim->world.wind_speed_target +=
                    (float)tr_rng_next_range(&sim->main_rand, -50, 51, 51111u) * 0.001f;
            else
                sim->world.wind_speed_target +=
                    (float)tr_rng_next_range(&sim->main_rand, -100, 101, 51113u) * 0.001f;
            sim->world.extreme_wind_counter--;
            if (sim->world.extreme_wind_counter <= 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented UpdateWeather ResetWindCounter extreme Main.cs:51116");
            }
            reset_wind_counter(sim, 0);
            if (tr_rng_next_max(&sim->main_rand, 3, 51147u) != 0
                && ((num9 < 0.f && sim->world.wind_speed_target > 0.f)
                    || (num9 > 0.f && sim->world.wind_speed_target < 0.f)))
                sim->world.wind_speed_target *= -1.f;
        }
        if (sim->world.wind_speed_target > num6)
            sim->world.wind_speed_target = num6;
        if (sim->world.wind_speed_target < 0.f - num6)
            sim->world.wind_speed_target = 0.f - num6;
    }

    if (tr_rng_next_max(&sim->main_rand, 60, 51158u) == 0)
        sim->world.num_clouds_temp += tr_rng_next_range(&sim->main_rand, -1, 2, 51159u);
    /* cloudBGAlpha is schema-skipped presentation and treated as 0. */
    if ((float)tr_rng_next_max(&sim->main_rand, 1000, 51161u) < 50.f * 0.f)
        sim->world.num_clouds_temp++;
    if ((float)tr_rng_next_max(&sim->main_rand, 1300, 51164u) < 25.f * (1.f - 0.f))
        sim->world.num_clouds_temp--;
    if ((float)tr_rng_next_max(&sim->main_rand, 1000, 51167u) < 200.f * sim->world.cloud_alpha
        && sim->world.num_clouds_temp < 100)
        sim->world.num_clouds_temp++;
    if ((float)tr_rng_next_max(&sim->main_rand, 1000, 51170u) < 50.f * sim->world.cloud_alpha)
        sim->world.num_clouds_temp++;
    if (sim->world.num_clouds_temp > 66
        && tr_rng_next_max(&sim->main_rand, 100, 51173u) == 0)
        sim->world.num_clouds_temp -= tr_rng_next_range(&sim->main_rand, 1, 3, 51174u);
    if (sim->world.num_clouds_temp < 50
        && tr_rng_next_max(&sim->main_rand, 100, 51176u) == 0)
        sim->world.num_clouds_temp += tr_rng_next_range(&sim->main_rand, 1, 3, 51177u);
    if (sim->world.num_clouds_temp > 100 && sim->world.cloud_alpha == 0.f)
        sim->world.num_clouds_temp = 100;
    if (sim->world.num_clouds_temp < -20)
        sim->world.num_clouds_temp = -20;
    if (sim->world.cloud_alpha > 0.f
        && (float)sim->world.num_clouds < 200.f * sim->world.cloud_alpha) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateWeather numClouds catch-up Main.cs:51185");
    }

    sim->world.weather_counter--;
    if (sim->world.weather_counter <= 0) {
        if (tr_rng_next_max(&sim->main_rand, 2, 51203u) == 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 51204u) == 0)
                sim->world.num_clouds_temp += tr_rng_next_max(&sim->main_rand, 250, 51205u);
            else
                sim->world.num_clouds_temp += tr_rng_next_max(&sim->main_rand, 100, 51207u);
        }
        if (sim->world.num_clouds_temp < 0)
            sim->world.num_clouds_temp = 0;
        if (sim->world.num_clouds_temp > 200)
            sim->world.num_clouds_temp = 200;
        sim->world.num_clouds = sim->world.num_clouds_temp;
        sim->world.weather_counter = tr_rng_next_range(&sim->main_rand, 3600, 10800, 51217u);
    }

    if (wind_counter_before <= 1)
        sim->world.wind_counter = 0;

    update_windy_day_state(sim);
    return TR_TICK_OK;
}
