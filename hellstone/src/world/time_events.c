/* Exact port of Main.UpdateTime event arms.
 * Main.cs: StartSlimeRain 56211, StopSlimeRain 56242,
 * UpdateTime_StartNight 56552, UpdateTime_StartDay 56701,
 * HandleMeteorFall 56790, night event block 56438-56494.
 * Overlap with world-time-transitions: Star.NightSetup, NPC.setFireFlyChance,
 * AnglerQuestSwap, MysticLogFairiesEvent.StartNight, and the StartDay/StartNight
 * shells. This file owns the blood-moon, eclipse, and slime-rain arms.
 * spawnEye / spawnHardBoss / Deerclops live in boss_night_spawn.c. */

#include "terraria/world/time_events.h"
#include "terraria/world/boss_night_spawn.h"
#include "terraria/world/meteor.h"
#include "terraria/world/invasion_start.h"
#include "terraria/npc/npc.h"
#include "terraria/tables/npc_sets.h"

#include "world_update_priv.h"

#include <stdint.h>
#include <string.h>

enum { TR_STUMP_CAP = 256 };


static int is_fast_forward(const tr_tick_sim_t *sim)
{
    return (sim->world.fast_forward_time_to_dawn || sim->world.fast_forward_time_to_dusk) ? 1 : 0;
}

static int update_time_rate(tr_tick_sim_t *sim)
{
    int32_t num = 1;
    if (is_fast_forward(sim)) {
        sim->world.day_rate = 60.0;
        sim->world.desired_world_tiles_update_rate = 1.0;
        sim->world.desired_world_events_update_rate = 60.0;
        return TR_TICK_OK;
    }
    /* Main.cs 5671-5674: everyone fully asleep speeds time up 5x. */
    if (!sim->world.game_menu && sim->frame_sleeping_players == sim->frame_active_players
        && sim->frame_sleeping_players > 0)
        num *= 5;
    if (sim->world.game_menu) num = 1;
    sim->world.day_rate = (double)num;
    sim->world.desired_world_tiles_update_rate = (double)num;
    sim->world.desired_world_events_update_rate = (double)num;
    if (sim->world.game_menu)
        sim->world.world_event_updates = 1;
    return TR_TICK_OK;
}

static int lanterns_up(const tr_tick_sim_t *sim)
{
    return (sim->world.lantern_night_genuine_lanterns || sim->world.lantern_night_manual_lanterns) ? 1 : 0;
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

static int lanterns_can_start(const tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    /* LanternNight.LanternsCanStart LanternNight.cs:50. */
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

static tr_ck_value_t *section_field(tr_tick_sim_t *sim, int32_t sec_i, const char *name)
{
    tr_ck_section_t *sec;
    int32_t i;
    if (!sim || !sim->ck || !name) return NULL;
    if (sec_i < 0 || sec_i >= TR_TICK_BIN_SECTION_COUNT) return NULL;
    sec = &sim->ck->bin_section[sec_i];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *world_field(tr_tick_sim_t *sim, const char *name)
{
    tr_ck_value_t *v = section_field(sim, 0, name);
    if (v) return v;
    return section_field(sim, 1, name);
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

static int stop_moon_event(tr_tick_sim_t *sim)
{
    /* Main.stopMoonEvent Main.cs:10003. */
    if (sim->world.pumpkin_moon) {
        sim->world.pumpkin_moon = 0;
        if (sim->world.net_mode != 1) {
            sim->world.npc_total_invasion_points = 0.0f;
            sim->world.npc_wave_kills = 0.0f;
            sim->world.npc_wave_number = 0;
        }
    }
    if (sim->world.snow_moon) {
        sim->world.snow_moon = 0;
        if (sim->world.net_mode != 1) {
            sim->world.npc_total_invasion_points = 0.0f;
            sim->world.npc_wave_kills = 0.0f;
            sim->world.npc_wave_number = 0;
        }
    }
    return TR_TICK_OK;
}

/* Main.StartSlimeRain Main.cs:56211. SkyManager is presentation. */
int tr_tick_time_start_slime_rain(tr_tick_sim_t *sim, int *sky_threw)
{
    *sky_threw = 0;
    if (sim->world.remix_world || sim->world.slime_rain)
        return TR_TICK_OK;
    if (sim->world.net_mode == 1) {
        sim->world.slime_rain_time = 54000.0;
        sim->world.slime_rain = 1;
        *sky_threw = !sim->player_update_full; /* SkyManager.Activate("Slime") Main.cs 56219 */
        return TR_TICK_OK;
    }
    if (sim->world.raining)
        return TR_TICK_OK;
    if (sim->world.slime_rain_time <= 0.0)
        sim->world.slime_rain_time = (double)tr_rng_next_range(&sim->main_rand, 32400, 54000, 56226u);
    sim->world.slime_rain = 1;
    sim->world.slime_rain_kill_count = 0;
    if (sim->world.net_mode == 0) {
        *sky_threw = !sim->player_update_full; /* SkyManager.Activate("Slime") Main.cs 56231, before slimeWarningTime */
        return TR_TICK_OK;
    }
    sim->world.slime_warning_time = sim->world.slime_warning_delay;
    return TR_TICK_OK;
}

/* Main.StopSlimeRain Main.cs:56242. SkyManager is presentation. */
int tr_tick_time_stop_slime_rain(tr_tick_sim_t *sim, int *sky_threw)
{
    int32_t num;
    *sky_threw = 0;
    if (!sim->world.slime_rain)
        return TR_TICK_OK;
    if (sim->world.net_mode == 1) {
        sim->world.slime_rain_time = 0.0;
        sim->world.slime_rain = 0;
        *sky_threw = !sim->player_update_full; /* SkyManager.Deactivate("Slime") Main.cs 56250 */
        return TR_TICK_OK;
    }
    num = 86400 * 7;
    if (sim->world.hard_mode)
        num *= 2;
    (void)num;
    sim->world.slime_rain_time = -(double)tr_rng_next_range(&sim->main_rand, 3024, 6048, 56258u) * 100.0;
    sim->world.slime_rain = 0;
    if (sim->world.net_mode == 0) {
        sim->world.slime_warning_time = sim->world.slime_warning_delay;
        *sky_threw = !sim->player_update_full; /* SkyManager.Deactivate("Slime") Main.cs 56264 */
        return TR_TICK_OK;
    }
    sim->world.slime_warning_time = sim->world.slime_warning_delay;
    return TR_TICK_OK;
}

static int star_night_setup(tr_tick_sim_t *sim)
{
    int32_t max_value = 10;
    int32_t max_value2 = 3;
    /* Star.NightSetup Star.cs:25. starfallBoost lives on the sim. */
    if (sim->world.tenth_anniversary_world) {
        max_value = 5;
        max_value2 = 2;
    }
    sim->starfall_boost = 1.0f;
    if (tr_rng_next_max(&sim->main_rand, max_value, 35u) == 0)
        sim->starfall_boost = (float)tr_rng_next_range(&sim->main_rand, 300, 501, 36u) * 0.01f;
    else if (tr_rng_next_max(&sim->main_rand, max_value2, 37u) == 0)
        sim->starfall_boost = (float)tr_rng_next_range(&sim->main_rand, 100, 151, 38u) * 0.01f;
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


/* BirthdayParty.CelebratingNPCs: Clear(), then Add each whoAmI. */
static int set_celebrating(tr_tick_sim_t *sim, const int32_t *who, int32_t n)
{
    tr_ck_value_t *list = world_field(sim, "Terraria.GameContent.Events.BirthdayParty.CelebratingNPCs");
    /* The list points into this per-sim block after the call. */
    tr_ck_value_t *s_celebrating = (tr_ck_value_t *)tr_tick_sim_pool(
        sim, TR_WPOOL_CELEBRATING, 3 * sizeof(tr_ck_value_t));
    int32_t i;
    if (!s_celebrating)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "CelebratingNPCs pool");
    if (n > 3)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "CelebratingNPCs over 3");
    if (!list || (list->kind != TR_CK_KIND_LIST && list->kind != TR_CK_KIND_ARRAY))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "BirthdayParty.CelebratingNPCs missing BirthdayParty.cs:14");
    for (i = 0; i < n; i++) {
        memset(&s_celebrating[i], 0, sizeof(s_celebrating[i]));
        s_celebrating[i].kind = TR_CK_KIND_I32;
        s_celebrating[i].u.i32 = who[i];
    }
    list->n = n;
    if (n > 0)
        list->u.seq.items = s_celebrating;
    sim->world.birthday_party_celebrating_npcs = n;
    return TR_TICK_OK;
}

static int birthday_check_night(tr_tick_sim_t *sim)
{
    int rc;
    /* BirthdayParty.CheckNight BirthdayParty.cs:33. BroadcastText is presentation. */
    if (sim->world.birthday_party_genuine_party) {
        sim->world.birthday_party_genuine_party = 0;
        rc = set_celebrating(sim, NULL, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.birthday_party_manual_party)
        sim->world.birthday_party_manual_party = 0;
    return TR_TICK_OK;
}

static int birthday_check_morning(tr_tick_sim_t *sim)
{
    /* BirthdayParty.CheckMorning -> NaturalAttempt BirthdayParty.cs:62. */
    if (sim->world.net_mode == 1) return TR_TICK_OK;
    if (!any_npcs_type(sim, 208)) return TR_TICK_OK;
    if (sim->world.birthday_party_party_days_on_cooldown > 0) {
        sim->world.birthday_party_party_days_on_cooldown--;
        return TR_TICK_OK;
    }
    if (tr_rng_next_max(&sim->main_rand, sim->world.tenth_anniversary_world ? 7 : 10, 72u) != 0)
        return TR_TICK_OK;
    {
        /* list: CanNPCParty in slot order (BirthdayParty.cs 48-55). */
        int32_t list[200], keys[200], n = 0, i, j, num = 1, who[3];
        int32_t cnt = sim->npc_count < 200 ? sim->npc_count : 200;
        if (cnt > TR_TICK_SIM_NPC_CAP) cnt = TR_TICK_SIM_NPC_CAP;
        for (i = 0; i < cnt; i++) {
            const tr_tick_npc_t *np = &sim->npcs[i];
            if (!np->active || !np->town_npc || np->ai_style == 0 || np->type == 37
                || np->type == 453 || np->type == 441)
                continue;
            if (np->type >= 0 && tr_npc_sets_is_town_pet(np->type))
                continue;
            list[n++] = i;
        }
        if (n < 5)
            return TR_TICK_OK;
        sim->world.birthday_party_genuine_party = 1;
        sim->world.birthday_party_party_days_on_cooldown =
            tr_rng_next_range(&sim->main_rand, 5, 11, 85u);
        sim->world.npc_free_cake = 1;
        if (tr_rng_next_max(&sim->main_rand, 5, 90u) == 0 && n > 12)
            num = 3;
        else if (tr_rng_next_max(&sim->main_rand, 3, 92u) == 0)
            num = 2;
        /* list.OrderBy(i => Main.rand.Next()): every key drawn in list order,
         * then a stable sort (BirthdayParty.cs 98). */
        for (i = 0; i < n; i++)
            keys[i] = tr_rng_next(&sim->main_rand, 98u);
        for (i = 1; i < n; i++) {
            int32_t kk = keys[i], vv = list[i];
            for (j = i - 1; j >= 0 && keys[j] > kk; j--) {
                keys[j + 1] = keys[j];
                list[j + 1] = list[j];
            }
            keys[j + 1] = kk;
            list[j + 1] = vv;
        }
        for (i = 0; i < num; i++)
            who[i] = list[i];
        /* BroadcastText, SendData(7) and the achievement are presentation. */
        return set_celebrating(sim, who, num);
    }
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

static int mystic_start_night(tr_tick_sim_t *sim)
{
    tr_ck_value_t *s_stump_pts;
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
    /* _stumpCoords points into this per-sim block after the call. */
    s_stump_pts = (tr_ck_value_t *)tr_tick_sim_pool(sim, TR_WPOOL_STUMPS,
                                                     TR_STUMP_CAP * sizeof(tr_ck_value_t));
    if (!s_stump_pts)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "mysticLogsEvent stump pool");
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

int tr_tick_time_handle_meteor_fall(tr_tick_sim_t *sim)
{
    /* Main.HandleMeteorFall Main.cs:56790. dropMeteor lives in meteor.c. */
    return tr_tick_world_handle_meteor_fall(sim);
}

int tr_tick_time_night_event_spawns(tr_tick_sim_t *sim, double num4, double time)
{
    /* Main.UpdateTime night event block Main.cs:56438-56494.
     * Body lives in boss_night_spawn.c (this lane). */
    return tr_tick_boss_night_event_spawns(sim, num4, time);
}

int tr_tick_time_start_night(tr_tick_sim_t *sim, int *stop_events)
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
        rc = tr_tick_boss_night_start_night_rolls(sim);
        if (rc != TR_TICK_OK) return rc;
        max_value = sim->world.tenth_anniversary_world ? 6 : 9;
        if (!sim->world.world_gen_spawn_eye && sim->world.moon_phase != 4
            && tr_rng_next_max(&sim->main_rand, max_value, 56672u) == 0
            && sim->world.net_mode != 1) {
            n = sim->player_count;
            if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
            for (i = 0; i < n; i++) {
                if (!sim->players[i].active) continue;
                if (sim->players[i].consumed_life_crystals > 1) {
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

int tr_tick_time_start_day(tr_tick_sim_t *sim, int *stop_events)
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
    /* CheckForMoonEventsScoreDisplay Main.cs:9988-9997 is a broadcast only. */
    if (sim->world.net_mode != 1) {
        /* CheckForMoonEventsStartingTemporarySeasons Main.cs:9966-9985;
         * the broadcasts are presentation. */
        sim->world.force_x_mas_for_today = 0;
        sim->world.force_halloween_for_today = 0;
        if (sim->world.pumpkin_moon && sim->world.npc_wave_number >= 15)
            sim->world.force_halloween_for_today = 1;
        if (sim->world.snow_moon && sim->world.npc_wave_number >= 15)
            sim->world.force_x_mas_for_today = 1;
    }
    /* checkXMas / checkHalloween Main.cs 11746-11774: the calendar date is
     * neither holiday; forceXMasForToday / forceHalloweenForToday still win. */
    sim->world.x_mas = sim->world.force_x_mas_for_today ? 1 : 0;
    sim->world.halloween = sim->world.force_halloween_for_today ? 1 : 0;
    rc = stop_moon_event(sim);
    if (rc != TR_TICK_OK) return rc;
    sim->world.day_time = 1;
    if (sim->world.sundial_cooldown > 0)
        sim->world.sundial_cooldown--;
    sim->world.moon_phase++;
    if (sim->world.moon_phase >= 8)
        sim->world.moon_phase = 0;
    if (sim->world.drunk_world && sim->world.net_mode != 1)
        /* Main.cs 56735: a drunk world alternates its evil each day. */
        sim->world.world_gen_crimson = sim->world.world_gen_crimson ? 0 : 1;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (*stop_events)
        return TR_TICK_OK;
    if (sim->world.hard_mode && sim->world.npc_downed_mech_boss_any
        && tr_rng_next_max(&sim->main_rand, 20, 56748u) == 0) {
        sim->world.sundial_cooldown = 0;
        sim->world.moondial_cooldown = 0;
        sim->world.eclipse = 1;
        return TR_TICK_OK;
    }
    if (sim->world.snow_moon || sim->world.pumpkin_moon || sim->world.dd2_event_ongoing)
        return TR_TICK_OK;
    rc = tr_tick_update_time_start_day_invasions(sim);
    if (rc != TR_TICK_OK) return rc;
    return TR_TICK_OK;
}

/* MysticLogFairiesEvent.UpdateTime and TrySpawningFairies.
 * MysticLogFairiesEvent.cs 38-116. */
int tr_tick_time_mystic_update(tr_tick_sim_t *sim)
{
    tr_ck_value_t *ev;
    tr_ck_value_t *stump;
    double delay;
    int32_t count, chance, i, index, num, num2, j, phase;
    int32_t px, py;
    float vx, vy;
    int flag = 0;
    int rc;

    if (sim->world.net_mode == 1 || !sim->world.world_gen_mystic_logs_event.can_spawn_fairies)
        return TR_TICK_OK;
    /* IsAGoodTime. MysticLogFairiesEvent.cs 49-63. */
    if (sim->world.day_time)
        return TR_TICK_OK;
    if (!sim->world.remix_world
        && (sim->world.time < 6480.0000965595245 || sim->world.time > 25920.000386238098))
        return TR_TICK_OK;
    delay = sim->world.world_gen_mystic_logs_event.delay_until_next_attempt
        - sim->world.desired_world_events_update_rate;
    if (delay < 0.0)
        delay = 0.0;
    sim->world.world_gen_mystic_logs_event.delay_until_next_attempt = delay;
    if (delay != 0.0)
        return TR_TICK_OK;
    sim->world.world_gen_mystic_logs_event.delay_until_next_attempt = 60.0;
    count = sim->world.world_gen_mystic_logs_event.stump_coords;
    if (sim->world.max_raining > 0.0f || sim->world.blood_moon
        || sim->world.npc_moon_lord_countdown > 0 || sim->world.snow_moon
        || sim->world.pumpkin_moon || sim->world.invasion_type > 0 || count == 0)
        return TR_TICK_OK;
    phase = sim->world.moon_phase;
    chance = ((phase != 0 && phase != 4) ? 10800 : 3600) / 60;
    for (i = 0; i < sim->world.world_event_updates; i++) {
        if (wu_main(sim, chance, 74u) == 0) {
            flag = 1;
            break;
        }
    }
    if (!flag)
        return TR_TICK_OK;
    index = wu_main(sim, count, 83u);
    ev = world_field(sim, "WorldGen.mysticLogsEvent");
    stump = ev ? obj_field(ev, "_stumpCoords") : NULL;
    if (!stump || stump->n != count || index < 0 || index >= stump->n
        || stump->u.seq.items[index].kind != TR_CK_KIND_POINT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "mysticLogsEvent._stumpCoords index MysticLogFairiesEvent.cs:80");
    px = stump->u.seq.items[index].u.point.x;
    py = stump->u.seq.items[index].u.point.y;
    vx = (float)px * 16.0f + 24.0f; /* Point.ToWorldCoordinates(24f) */
    vy = (float)py * 16.0f + 8.0f;
    vy -= 50.0f;
    if (tr_world_player_los(sim, px, py))
        return TR_TICK_OK;
    num = wu_main_range(sim, 1, 4, 90u);
    if (wu_main(sim, 7, 91u) == 0)
        num++;
    (void)wu_main(sim, 3, 1441u); /* Utils.SelectRandom, MysticLogFairiesEvent.cs 94 */
    for (j = 0; j < num; j++) {
        static const int32_t k_fairies[3] = { 585, 584, 583 };
        int32_t slot;
        num2 = k_fairies[wu_main(sim, 3, 1441u)];
        if (sim->world.tenth_anniversary_world && wu_main(sim, 4, 107u) != 0)
            num2 = 583;
        rc = tr_npc_new(sim, tr_f32_to_i32(vx), tr_f32_to_i32(vy), num2, 0,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    sim->world.world_gen_mystic_logs_event.can_spawn_fairies = 0;
    return TR_TICK_OK;
}
