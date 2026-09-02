/* Exact port of Main.UpdateTime and the callees the time phase reaches.
 * Census: out/cs/tick/census-v1/phases.json name=time, Main.cs 15448,
 * body Main.UpdateTime at Main.cs 56272-56512. */

#include "terraria/tick_sim.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

enum { WG = 0 };

#define REQ(expr, msg) do { \
    if (!(expr)) return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "%s", (msg)); \
} while (0)

static int get_b(tr_tick_sim_t *sim, const char *name, int *out)
{
    if (tr_tick_sim_get_bool(sim, WG, name, out) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "missing bool %s", name);
    return TR_TICK_OK;
}

static int get_i(tr_tick_sim_t *sim, const char *name, int32_t *out)
{
    if (tr_tick_sim_get_i32(sim, WG, name, out) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "missing i32 %s", name);
    return TR_TICK_OK;
}

static int get_n(tr_tick_sim_t *sim, const char *name, double *out)
{
    if (tr_tick_sim_get_number(sim, WG, name, out) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "missing number %s", name);
    return TR_TICK_OK;
}

static int set_n(tr_tick_sim_t *sim, const char *name, double v)
{
    if (tr_tick_sim_set_number(sim, WG, name, v) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot set %s", name);
    return TR_TICK_OK;
}

static int set_b(tr_tick_sim_t *sim, const char *name, int v)
{
    if (tr_tick_sim_set_bool(sim, WG, name, v) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot set %s", name);
    return TR_TICK_OK;
}

static int set_i(tr_tick_sim_t *sim, const char *name, int32_t v)
{
    if (tr_tick_sim_set_i32(sim, WG, name, v) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot set %s", name);
    return TR_TICK_OK;
}

static int is_fast_forward(tr_tick_sim_t *sim, int *out)
{
    int dawn = 0, dusk = 0;
    if (get_b(sim, "Main.fastForwardTimeToDawn", &dawn) != TR_TICK_OK) return sim ? TR_TICK_ERR_STATE : TR_TICK_ERR_ARG;
    if (get_b(sim, "Main.fastForwardTimeToDusk", &dusk) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    *out = (dawn || dusk) ? 1 : 0;
    return TR_TICK_OK;
}

static int lanterns_up(tr_tick_sim_t *sim, int *out)
{
    int genuine = 0, manual = 0;
    if (get_b(sim, "Terraria.GameContent.Events.LanternNight.GenuineLanterns", &genuine) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (get_b(sim, "Terraria.GameContent.Events.LanternNight.ManualLanterns", &manual) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    *out = (genuine || manual) ? 1 : 0;
    return TR_TICK_OK;
}

static int party_up(tr_tick_sim_t *sim, int *out)
{
    int genuine = 0, manual = 0;
    if (get_b(sim, "Terraria.GameContent.Events.BirthdayParty.GenuineParty", &genuine) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (get_b(sim, "Terraria.GameContent.Events.BirthdayParty.ManualParty", &manual) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    *out = (genuine || manual) ? 1 : 0;
    return TR_TICK_OK;
}

static int any_npcs_type(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n = sim->npcs.count;
    if (n > TR_TICK_CS_MAX_NPCS) n = TR_TICK_CS_MAX_NPCS;
    for (i = 0; i < n; i++) {
        size_t idx = tr_tick_entity_index(i, sim->npcs.count);
        if (idx == SIZE_MAX) continue;
        if (sim->npcs.active && sim->npcs.active[idx] && sim->npcs.type && sim->npcs.type[idx] == type)
            return 1;
    }
    return 0;
}

static int any_danger(tr_tick_sim_t *sim, int *out)
{
    int32_t moon = 0, invasion = 0, i;
    int snow = 0, pumpkin = 0, dd2 = 0;
    if (get_i(sim, "NPC.MoonLordCountdown", &moon) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_i(sim, "Main.invasionType", &invasion) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.snowMoon", &snow) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.pumpkinMoon", &pumpkin) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Terraria.GameContent.Events.DD2Event.Ongoing", &dd2) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (moon > 0 || invasion > 0 || snow || pumpkin || dd2) {
        *out = 1;
        return TR_TICK_OK;
    }
    {
        int32_t n = sim->npcs.count;
        if (n > TR_TICK_CS_MAX_NPCS) n = TR_TICK_CS_MAX_NPCS;
        for (i = 0; i < n; i++) {
            size_t idx = tr_tick_entity_index(i, sim->npcs.count);
            if (idx == SIZE_MAX) continue;
            if (!sim->npcs.active || !sim->npcs.active[idx]) continue;
            if (sim->npcs.flags && (sim->npcs.flags[idx] & TR_NPC_BOSS)) {
                *out = 1;
                return TR_TICK_OK;
            }
        }
    }
    *out = 0;
    return TR_TICK_OK;
}

static int busy_invasion(tr_tick_sim_t *sim, int *out)
{
    double slime_time = 0;
    int blood = 0, eclipse = 0, snow = 0, pumpkin = 0, dd2 = 0;
    int32_t invasion = 0;
    if (get_n(sim, "Main.slimeRainTime", &slime_time) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.bloodMoon", &blood) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.eclipse", &eclipse) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.snowMoon", &snow) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.pumpkinMoon", &pumpkin) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_i(sim, "Main.invasionType", &invasion) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Terraria.GameContent.Events.DD2Event.Ongoing", &dd2) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (slime_time == 0.0 && !blood && !eclipse && !snow && !pumpkin && invasion == 0)
        *out = dd2 ? 1 : 0;
    else
        *out = 1;
    return TR_TICK_OK;
}

static int player_ready_king_slime(tr_tick_sim_t *sim, int *out)
{
    int32_t i;
    int32_t n = sim->players.count;
    if (n > TR_TICK_CS_MAX_PLAYERS) n = TR_TICK_CS_MAX_PLAYERS;
    *out = 0;
    for (i = 0; i < n; i++) {
        size_t idx = tr_tick_entity_index(i, sim->players.count);
        const tr_ck_value_t *obj;
        const tr_ck_value_t *life_crystals;
        const tr_ck_value_t *defense;
        int32_t crystals = 0;
        int32_t def = 0;
        if (idx == SIZE_MAX) continue;
        if (!sim->players.active || !sim->players.active[idx]) continue;
        obj = (sim->players.objects && idx < (size_t)sim->players.count)
            ? &sim->players.objects[i] : NULL;
        if (!obj || obj->kind != TR_CK_KIND_OBJECT) continue;
        life_crystals = tr_tick_sim_obj_field((tr_ck_value_t *)obj, "ConsumedLifeCrystals");
        defense = tr_tick_sim_obj_field((tr_ck_value_t *)obj, "statDefense");
        if (life_crystals && life_crystals->kind == TR_CK_KIND_I32)
            crystals = life_crystals->u.i32;
        if (defense && defense->kind == TR_CK_KIND_I32)
            def = defense->u.i32;
        if (crystals > 2 && def > 8) {
            *out = 1;
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

static int town_npc_count(const tr_tick_sim_t *sim, int skip_37_453)
{
    int32_t i;
    int32_t n = sim->npcs.count;
    int c = 0;
    if (n > TR_TICK_CS_MAX_NPCS) n = TR_TICK_CS_MAX_NPCS;
    for (i = 0; i < n; i++) {
        size_t idx = tr_tick_entity_index(i, sim->npcs.count);
        const tr_ck_value_t *obj;
        const tr_ck_value_t *town;
        int32_t type;
        if (idx == SIZE_MAX) continue;
        if (!sim->npcs.active || !sim->npcs.active[idx]) continue;
        type = sim->npcs.type ? sim->npcs.type[idx] : 0;
        obj = sim->npcs.objects ? &sim->npcs.objects[i] : NULL;
        if (!obj || obj->kind != TR_CK_KIND_OBJECT) continue;
        town = tr_tick_sim_obj_field((tr_ck_value_t *)obj, "townNPC");
        if (!town || town->kind != TR_CK_KIND_BOOL || !town->b) continue;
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
    int ff = 0;
    int menu = 0;
    int32_t num = 1;
    if (is_fast_forward(sim, &ff) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.gameMenu", &menu) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (ff) {
        REQ(set_n(sim, "Main.dayRate", 60.0) == TR_TICK_OK, "dayRate");
        REQ(set_n(sim, "Main.desiredWorldTilesUpdateRate", 1.0) == TR_TICK_OK, "tiles rate");
        REQ(set_n(sim, "Main.desiredWorldEventsUpdateRate", 60.0) == TR_TICK_OK, "events rate");
        return TR_TICK_OK;
    }
    if (menu) num = 1;
    REQ(set_n(sim, "Main.dayRate", (double)num) == TR_TICK_OK, "dayRate");
    REQ(set_n(sim, "Main.desiredWorldTilesUpdateRate", (double)num) == TR_TICK_OK, "tiles rate");
    REQ(set_n(sim, "Main.desiredWorldEventsUpdateRate", (double)num) == TR_TICK_OK, "events rate");
    if (menu) {
        REQ(set_i(sim, "Main.worldEventUpdates", 1) == TR_TICK_OK, "worldEventUpdates");
    }
    return TR_TICK_OK;
}

/* CultistRitual.UpdateTime. CultistRitual.cs 17-36. */
static int cultist_update_time(tr_tick_sim_t *sim)
{
    int32_t net = 0;
    double delay = 0, recheck = 0, rate = 0;
    int danger = 0;
    int hard = 0;
    if (get_i(sim, "Main.netMode", &net) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (net == 1) return TR_TICK_OK;
    if (get_n(sim, "Terraria.GameContent.Events.CultistRitual.delay", &delay) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (get_n(sim, "Terraria.GameContent.Events.CultistRitual.recheck", &recheck) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (get_n(sim, "Main.desiredWorldEventsUpdateRate", &rate) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    delay -= rate;
    if (delay < 0) delay = 0;
    recheck -= rate;
    if (recheck < 0) recheck = 0;
    REQ(set_n(sim, "Terraria.GameContent.Events.CultistRitual.delay", delay) == TR_TICK_OK, "delay");
    REQ(set_n(sim, "Terraria.GameContent.Events.CultistRitual.recheck", recheck) == TR_TICK_OK, "recheck");
    if (delay != 0 || recheck != 0) return TR_TICK_OK;
    recheck = 600;
    if (any_danger(sim, &danger) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (danger) recheck *= 6;
    REQ(set_n(sim, "Terraria.GameContent.Events.CultistRitual.recheck", recheck) == TR_TICK_OK, "recheck");
    if (get_b(sim, "Main.hardMode", &hard) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    /* CheckRitual returns false unless hardMode && downedGolem && downedBoss3.
     * PlayerLOS is a query. Skip spawn. */
    if (hard) {
        int downed_golem = 0, downed_boss3 = 0;
        if (get_b(sim, "NPC.downedGolemBoss", &downed_golem) != TR_TICK_OK) return TR_TICK_ERR_STATE;
        if (get_b(sim, "NPC.downedBoss3", &downed_boss3) != TR_TICK_OK) return TR_TICK_ERR_STATE;
        if (downed_golem && downed_boss3) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "unimplemented CultistRitual.TrySpawning");
        }
    }
    return TR_TICK_OK;
}

/* BirthdayParty.UpdateTime. BirthdayParty.cs 151-178. Presentation sky
 * activate is skipped under dedServ. */
static int birthday_update_time(tr_tick_sim_t *sim)
{
    int was = 0, up = 0;
    if (get_b(sim, "Terraria.GameContent.Events.BirthdayParty._wasCelebrating", &was) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (party_up(sim, &up) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (was != up) {
        /* CelebratingNPCs mutation only when netMode != 1 and the list is
         * non-empty. A non-empty celebrating list is fail-closed. */
        tr_ck_value_t *list = tr_tick_sim_field_value(sim, WG,
            "Terraria.GameContent.Events.BirthdayParty.CelebratingNPCs");
        if (list && list->kind != TR_CK_KIND_NULL && list->n > 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "unimplemented BirthdayParty celebrating NPC prune");
        }
    }
    REQ(set_b(sim, "Terraria.GameContent.Events.BirthdayParty._wasCelebrating", up) == TR_TICK_OK,
        "_wasCelebrating");
    return TR_TICK_OK;
}

/* LanternNight.UpdateTime. LanternNight.cs 109-127. */
static int lantern_update_time(tr_tick_sim_t *sim)
{
    int genuine = 0, day = 0, up = 0, was = 0;
    if (get_b(sim, "Terraria.GameContent.Events.LanternNight.GenuineLanterns", &genuine) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.dayTime", &day) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (genuine && day) {
        REQ(set_b(sim, "Terraria.GameContent.Events.LanternNight.GenuineLanterns", 0) == TR_TICK_OK,
            "GenuineLanterns");
    }
    if (lanterns_up(sim, &up) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Terraria.GameContent.Events.LanternNight._wasLanternNight", &was) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    REQ(set_b(sim, "Terraria.GameContent.Events.LanternNight._wasLanternNight", up) == TR_TICK_OK,
        "_wasLanternNight");
    return TR_TICK_OK;
}

static int sandstorm_update_severity(tr_tick_sim_t *sim)
{
    float sev = 0, intended = 0;
    int num, num2;
    if (tr_tick_sim_get_f32(sim, WG, "Terraria.GameContent.Events.Sandstorm.Severity", &sev) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Sandstorm.Severity");
    if (tr_tick_sim_get_f32(sim, WG, "Terraria.GameContent.Events.Sandstorm.IntendedSeverity", &intended) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Sandstorm.IntendedSeverity");
    if (isnan(sev)) sev = 0.f;
    if (isnan(intended)) intended = 0.f;
    num = sign_f32(intended - sev);
    sev = clamp_f32(sev + 0.003f * (float)num, 0.f, 1.f);
    num2 = sign_f32(intended - sev);
    if (num != num2) sev = intended;
    if (tr_tick_sim_set_f32(sim, WG, "Terraria.GameContent.Events.Sandstorm.Severity", sev) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "set Sandstorm.Severity");
    if (tr_tick_sim_set_f32(sim, WG, "Terraria.GameContent.Events.Sandstorm.IntendedSeverity", intended) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "set Sandstorm.IntendedSeverity");
    return TR_TICK_OK;
}

/* Sandstorm.UpdateTime. Sandstorm.cs 25-58. Next(18000) is census rng.json. */
static int sandstorm_update_time(tr_tick_sim_t *sim)
{
    int32_t net = 0;
    int happening = 0;
    float wind = 0;
    int32_t world_updates = 0;
    int hard = 0;
    if (get_i(sim, "Main.netMode", &net) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (net != 1) {
        if (get_b(sim, "Terraria.GameContent.Events.Sandstorm.Happening", &happening) != TR_TICK_OK)
            return TR_TICK_ERR_STATE;
        if (tr_tick_sim_get_f32(sim, WG, "Main.windSpeedCurrent", &wind) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.windSpeedCurrent");
        if (happening) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "unimplemented Sandstorm happening branch");
        } else {
            int32_t num = 21600;
            if (get_b(sim, "Main.hardMode", &hard) != TR_TICK_OK) return TR_TICK_ERR_STATE;
            num = hard ? (num * 2) : (num * 3);
            if (fabsf(wind) >= 0.6f) {
                int32_t i;
                if (get_i(sim, "Main.worldEventUpdates", &world_updates) != TR_TICK_OK)
                    return TR_TICK_ERR_STATE;
                for (i = 0; i < world_updates; i++) {
                    if (tr_rng_next_max(&sim->main_rand, num, 48u) == 0) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                "unimplemented Sandstorm.StartSandstorm");
                    }
                }
            }
        }
        if (tr_rng_next_max(&sim->main_rand, 18000, 54u) == 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "unimplemented Sandstorm.ChangeSeverityIntentions");
        }
    }
    return sandstorm_update_severity(sim);
}

/* DD2Event.UpdateTime. DD2Event.cs 135-183. TerraRL_Headless is not the
 * tick identity (D2 is dedServ). Ongoing false makes StopInvasion a no-op. */
static int dd2_update_time(tr_tick_sim_t *sim)
{
    int ongoing = 0, ded = 0;
    int32_t net = 0;
    int32_t tleft = 0;
    if (get_b(sim, "Terraria.GameContent.Events.DD2Event.Ongoing", &ongoing) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.dedServ", &ded) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (!ongoing && !ded) return TR_TICK_OK;
    if (get_i(sim, "Main.netMode", &net) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (net != 1 && !any_npcs_type(sim, 548)) {
        if (ongoing) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "unimplemented DD2Event.StopInvasion");
        }
    }
    if (net == 1) {
        if (get_i(sim, "Terraria.GameContent.Events.DD2Event._timeLeftUntilSpawningBegins", &tleft) != TR_TICK_OK)
            return TR_TICK_ERR_STATE;
        if (tleft > 0) tleft--;
        if (tleft < 0) tleft = 0;
        return set_i(sim, "Terraria.GameContent.Events.DD2Event._timeLeftUntilSpawningBegins", tleft);
    }
    if (get_i(sim, "Terraria.GameContent.Events.DD2Event._timeLeftUntilSpawningBegins", &tleft) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (tleft > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "unimplemented DD2Event spawn timer");
    }
    if (tleft < 0) {
        tleft = 0;
        if (set_i(sim, "Terraria.GameContent.Events.DD2Event._timeLeftUntilSpawningBegins", tleft) != TR_TICK_OK)
            return TR_TICK_ERR_STATE;
    }
    return TR_TICK_OK;
}

/* CreditsRollEvent.UpdateTime. CreditsRollEvent.cs 29-32. */
static int credits_update_time(tr_tick_sim_t *sim)
{
    int32_t t = 0;
    if (get_i(sim, "Terraria.GameContent.Events.CreditsRollEvent._creditsRollRemainingTime", &t) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    t = clamp_i32(t - 1, 0, 28800);
    return set_i(sim, "Terraria.GameContent.Events.CreditsRollEvent._creditsRollRemainingTime", t);
}

/* MysticLogFairiesEvent.UpdateTime. MysticLogFairiesEvent.cs 38-46.
 * IsAGoodTime is false during day. */
static int mystic_update_time(tr_tick_sim_t *sim)
{
    int32_t net = 0;
    int can = 0, day = 0;
    if (get_i(sim, "Main.netMode", &net) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (net == 1) return TR_TICK_OK;
    if (tr_tick_sim_nested_get_bool(sim, WG, "WorldGen.mysticLogsEvent", "_canSpawnFairies", &can) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "mysticLogsEvent._canSpawnFairies");
    if (get_b(sim, "Main.dayTime", &day) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (!can) return TR_TICK_OK;
    if (day) return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                            "unimplemented MysticLogFairiesEvent night spawn");
}

/* TeleportPylonsSystem.Update. TeleportPylonsSystem.cs 27-37. */
static int pylon_update(tr_tick_sim_t *sim)
{
    int32_t net = 0;
    int32_t cd = 0;
    tr_ck_value_t *ps;
    tr_ck_value_t *pylons;
    tr_ck_value_t *old;
    if (get_i(sim, "Main.netMode", &net) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (net == 1) return TR_TICK_OK;
    if (tr_tick_sim_nested_get_i32(sim, WG, "Main.PylonSystem",
                                   "_cooldownForUpdatingPylonsList", &cd) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "PylonSystem cooldown");
    if (cd > 0) {
        return tr_tick_sim_nested_set_i32(sim, WG, "Main.PylonSystem",
                                          "_cooldownForUpdatingPylonsList", cd - 1) == 0
            ? TR_TICK_OK
            : tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "set pylon cooldown");
    }
    if (tr_tick_sim_nested_set_i32(sim, WG, "Main.PylonSystem",
                                   "_cooldownForUpdatingPylonsList", INT32_MAX) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "set pylon cooldown max");
    ps = tr_tick_sim_field_value(sim, WG, "Main.PylonSystem");
    pylons = tr_tick_sim_obj_field(ps, "_pylons");
    old = tr_tick_sim_obj_field(ps, "_pylonsOld");
    if ((pylons && pylons->kind != TR_CK_KIND_NULL && pylons->n > 0)
        || (old && old->kind != TR_CK_KIND_NULL && old->n > 0)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "unimplemented PylonSystem list rebuild");
    }
    return TR_TICK_OK;
}

static int update_slime_rain_warning(tr_tick_sim_t *sim)
{
    int32_t t = 0;
    int32_t net = 0;
    if (get_i(sim, "Main.slimeWarningTime", &t) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (t <= 0) return TR_TICK_OK;
    if (get_i(sim, "Main.netMode", &net) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    t--;
    REQ(set_i(sim, "Main.slimeWarningTime", t) == TR_TICK_OK, "slimeWarningTime");
    if (t > 0) return TR_TICK_OK;
    if (net == 0 || net == 2) {
        /* NewText / BroadcastChatMessage are presentation. */
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int stop_moon_event(tr_tick_sim_t *sim)
{
    int pumpkin = 0, snow = 0;
    if (get_b(sim, "Main.pumpkinMoon", &pumpkin) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.snowMoon", &snow) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (pumpkin || snow) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented stopMoonEvent active moon");
    }
    return TR_TICK_OK;
}

/* Main.UpdateTime_SpawnTownNPCs. Main.cs 56862-56870 early return. */
static int spawn_town_npcs(tr_tick_sim_t *sim)
{
    int32_t net = 0;
    int32_t check = 0;
    double tiles_rate = 0;
    double world_rate;
    if (get_i(sim, "Main.netMode", &net) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_n(sim, "Main.desiredWorldTilesUpdateRate", &tiles_rate) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    world_rate = tiles_rate < 24.0 ? tiles_rate : 24.0;
    if (net == 1 || world_rate <= 0) return TR_TICK_OK;
    if (get_i(sim, "Main.checkForSpawns", &check) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    check++;
    REQ(set_i(sim, "Main.checkForSpawns", check) == TR_TICK_OK, "checkForSpawns");
    if ((double)check < 7200.0 / world_rate) return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                            "unimplemented UpdateTime_SpawnTownNPCs body");
}

static int should_stop_events(tr_tick_sim_t *sim, int *out)
{
    int lunar = 0;
    int32_t moon = 0;
    int up = 0;
    if (get_b(sim, "NPC.LunarApocalypseIsUp", &lunar) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_i(sim, "NPC.MoonLordCountdown", &moon) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (lanterns_up(sim, &up) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (!lunar && !any_npcs_type(sim, 398) && moon <= 0) {
        *out = up;
        return TR_TICK_OK;
    }
    *out = 1;
    return TR_TICK_OK;
}

int tr_tick_phase_time(tr_tick_sim_t *sim)
{
    int lantern = 0;
    double lady = 0;
    int pumpkin = 0, snow = 0;
    int32_t net = 0;
    int menu = 0;
    double slime_time = 0;
    int raining = 0, slime_rain = 0, next_lantern = 0;
    double rate = 0;
    double cloud = 0;
    int busy = 0, day = 0;
    double time = 0, day_rate = 0;
    float max_r = 0, old_max = 0;
    int32_t moon = 0;
    int tax = 0, travel = 0, ff = 0;
    int stop_events = 0;
    double num4;
    int rc;

    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "time phase has no sim");

    /* TerraRL_Headless early-return is not the tick identity. Census and the
     * type B fixture run Main.UpdateTime (3 Main.rand draws). */

    if (lanterns_up(sim, &lantern) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (lantern) {
        if (tr_tick_sim_field_value(sim, WG, "Main.cloudBGActive")) {
            REQ(set_n(sim, "Main.cloudBGActive", 0.0) == TR_TICK_OK, "cloudBGActive");
        }
        {
            int32_t clouds = 0;
            if (get_i(sim, "Main.numClouds", &clouds) == TR_TICK_OK && clouds > 30)
                REQ(set_i(sim, "Main.numClouds", 30) == TR_TICK_OK, "numClouds");
        }
    }

    if (get_n(sim, "Main.ladyBugRainBoost", &lady) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_n(sim, "Main.desiredWorldEventsUpdateRate", &rate) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (lady > 0) {
        lady -= rate;
        REQ(set_n(sim, "Main.ladyBugRainBoost", lady) == TR_TICK_OK, "ladyBugRainBoost");
    }

    if (get_b(sim, "Main.pumpkinMoon", &pumpkin) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (pumpkin) {
        REQ(set_b(sim, "Main.bloodMoon", 0) == TR_TICK_OK, "bloodMoon");
        REQ(set_b(sim, "Main.snowMoon", 0) == TR_TICK_OK, "snowMoon");
    }
    if (get_b(sim, "Main.snowMoon", &snow) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (snow)
        REQ(set_b(sim, "Main.bloodMoon", 0) == TR_TICK_OK, "bloodMoon");

    if (get_i(sim, "Main.netMode", &net) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.gameMenu", &menu) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if ((net != 1 && !menu) || net == 2) {
        if (get_n(sim, "Main.slimeRainTime", &slime_time) != TR_TICK_OK) return TR_TICK_ERR_STATE;
        if (slime_time > 0.0) {
            slime_time -= rate;
            REQ(set_n(sim, "Main.slimeRainTime", slime_time) == TR_TICK_OK, "slimeRainTime");
            if (slime_time <= 0.0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented Main.StopSlimeRain");
            }
        } else if (slime_time < 0.0) {
            slime_time += rate;
            if (slime_time > 0.0) slime_time = 0.0;
            REQ(set_n(sim, "Main.slimeRainTime", slime_time) == TR_TICK_OK, "slimeRainTime");
        }

        if (get_b(sim, "Main.raining", &raining) != TR_TICK_OK) return TR_TICK_ERR_STATE;
        if (raining) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented raining UpdateTime branch");
        } else {
            if (get_b(sim, "Main.slimeRain", &slime_rain) != TR_TICK_OK) return TR_TICK_ERR_STATE;
            if (get_b(sim, "Terraria.GameContent.Events.LanternNight.NextNightIsLanternNight",
                      &next_lantern) != TR_TICK_OK)
                return TR_TICK_ERR_STATE;
            if (!slime_rain && !lantern && !next_lantern) {
                double num2;
                if (rate == 0.0) {
                    /* skip rain start draws */
                } else {
                    num2 = 86400.0 / rate;
                    if (tr_rng_next_double(&sim->main_rand, 56329u) <= (1.0 / (num2 * 5.75))) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented Main.StartRain");
                    }
                    if (tr_tick_sim_get_number(sim, WG, "Main.cloudBGActive", &cloud) == 0
                        && cloud >= 1.0) {
                        if (tr_rng_next_double(&sim->main_rand, 56331u) <= (1.0 / (num2 * 4.25))) {
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented Main.StartRain");
                        }
                    }
                    if (lady > 0) {
                        if (tr_rng_next_double(&sim->main_rand, 56333u) <= (1.0 / num2)) {
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented Main.StartRain");
                        }
                    }
                }
                if (get_b(sim, "Main.raining", &raining) != TR_TICK_OK) return TR_TICK_ERR_STATE;
                if (busy_invasion(sim, &busy) != TR_TICK_OK) return TR_TICK_ERR_STATE;
                if (get_b(sim, "Main.dayTime", &day) != TR_TICK_OK) return TR_TICK_ERR_STATE;
                if (get_n(sim, "Main.time", &time) != TR_TICK_OK) return TR_TICK_ERR_STATE;
                if (!raining && !busy && day && time < 27000.0 && rate > 0) {
                    double num3 = 450000.00000000006 / rate;
                    int downed_king = 0, hard = 0, ready = 0, expert = 0;
                    if (get_b(sim, "NPC.downedSlimeKing", &downed_king) != TR_TICK_OK)
                        return TR_TICK_ERR_STATE;
                    if (!downed_king) num3 /= 2.0;
                    if (get_b(sim, "Main.hardMode", &hard) != TR_TICK_OK) return TR_TICK_ERR_STATE;
                    if (hard) num3 *= 1.5;
                    if (player_ready_king_slime(sim, &ready) != TR_TICK_OK) return TR_TICK_ERR_STATE;
                    if (!ready) num3 *= 5.0;
                    if (tr_tick_sim_get_bool(sim, WG, "Main.expertMode", &expert) != 0)
                        expert = 0;
                    if (num3 > 0 && (ready || expert)) {
                        if (tr_rng_next_double(&sim->main_rand, 56349u) <= (1.0 / num3)) {
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                    "unimplemented Main.StartSlimeRain");
                        }
                    }
                }
            }
        }
    }

    if (tr_tick_sim_get_f32(sim, WG, "Main.maxRaining", &max_r) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.maxRaining");
    if (tr_tick_sim_get_f32(sim, WG, "Main.oldMaxRaining", &old_max) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.oldMaxRaining");
    if (max_r != old_max) {
        if (tr_tick_sim_set_f32(sim, WG, "Main.oldMaxRaining", max_r) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "set oldMaxRaining");
    }

    rc = update_time_rate(sim);
    if (rc != TR_TICK_OK) return rc;
    if (get_n(sim, "Main.time", &time) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_n(sim, "Main.dayRate", &day_rate) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    num4 = time;
    time += day_rate;
    REQ(set_n(sim, "Main.time", time) == TR_TICK_OK, "Main.time");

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

    if (get_i(sim, "NPC.MoonLordCountdown", &moon) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (moon > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented MoonLordCountdown");
    }

    if (get_b(sim, "NPC.taxCollector", &tax) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (tax && net != 2 && !menu) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented taxCollector");
    }

    if (net != 1) {
        rc = update_slime_rain_warning(sim);
        if (rc != TR_TICK_OK) return rc;
    }

    if (net != 1) {
        if (get_b(sim, "NPC.travelNPC", &travel) != TR_TICK_OK) return TR_TICK_ERR_STATE;
        if (is_fast_forward(sim, &ff) != TR_TICK_OK) return TR_TICK_ERR_STATE;
        if (get_b(sim, "Main.dayTime", &day) != TR_TICK_OK) return TR_TICK_ERR_STATE;
        if (travel) {
            if (!day || time > 48600.0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "unimplemented WorldGen.UnspawnTravelNPC");
            }
        } else if (!ff && day && time < 27000.0) {
            if (tr_rng_next_double(&sim->main_rand, 56420u) < (day_rate / (27000.0 * 4.0))) {
                int ntown = town_npc_count(sim, 1);
                if (ntown >= 2) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "unimplemented WorldGen.SpawnTravelNPC");
                }
            }
        }
        REQ(set_b(sim, "NPC.travelNPC", 0) == TR_TICK_OK, "NPC.travelNPC");
    }

    if (should_stop_events(sim, &stop_events) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (get_b(sim, "Main.dayTime", &day) != TR_TICK_OK) return TR_TICK_ERR_STATE;
    if (!day) {
        REQ(set_b(sim, "Main.eclipse", 0) == TR_TICK_OK, "eclipse");
        if (!ff && !stop_events) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented night event spawns");
        }
        if (time > 32400.0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented UpdateTime_StartDay");
        }
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented HandleMeteorFall");
    }

    REQ(set_i(sim, "WorldGen.spawnHardBoss", 0) == TR_TICK_OK, "spawnHardBoss");
    REQ(set_b(sim, "WorldGen.spawnEye", 0) == TR_TICK_OK, "spawnEye");
    REQ(set_b(sim, "Main.bloodMoon", 0) == TR_TICK_OK, "bloodMoon");
    rc = stop_moon_event(sim);
    if (rc != TR_TICK_OK) return rc;
    if (time > 54000.0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "unimplemented UpdateTime_StartNight");
    }
    (void)num4;
    return spawn_town_npcs(sim);
}
