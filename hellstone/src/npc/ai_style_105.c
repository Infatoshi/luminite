/* Exact port of the inline aiStyle 105 body (Eternia Crystal).
 * Oracle: NPC.cs 31712-31922. Census ai_styles.json style=105.
 * Type 548 Eternia Crystal. Unknown types fail closed. Win/loss scenes
 * (ai[1] == 2 / 1) stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/item/item.h"
#include "terraria/player/player.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/light.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <float.h>
#include <math.h>
#include <string.h>
#include <stdint.h>

static const int32_t k_style105_types[] = {
    548
};

/* ---- DD2Event (DD2Event.cs): event and wave logic, tiers 1-3. ---- */

static void report_invasion_progress(tr_tick_sim_t *sim, int32_t progress,
                                     int32_t progress_max, int32_t icon, int32_t wave)
{
    /* Main.ReportInvasionProgress Main.cs 41046-41053. */
    sim->world.invasion_progress = progress;
    sim->world.invasion_progress_max = progress_max;
    sim->world.invasion_progress_icon = icon;
    sim->world.invasion_progress_wave = wave;
    sim->world.invasion_progress_display_left = 160;
}

/* DD2Event.GetInvasionStatus DD2Event.cs 395-411 with
 * Difficulty_1_GetRequiredWaveKills DD2Event.cs 824-851. in_check: StartVictoryScene
 * on wave 6 is the caller's job (it returns *victory). */
int tr_dd2_get_invasion_status(tr_tick_sim_t *sim, int32_t *wave, int32_t *required,
                               int32_t *current, int in_check, int *victory)
{
    int32_t d = sim->world.dd2_event_ongoing_difficulty;

    if (victory)
        *victory = 0;
    *wave = sim->world.npc_wave_number;
    *current = (int32_t)sim->world.npc_wave_kills;
    if (d == 2 || d == 3) {
        /* DD2Event.Difficulty_2_GetRequiredWaveKills DD2Event.cs 1020-1050
         * DD2Event.Difficulty_3_GetRequiredWaveKills DD2Event.cs 1315-1349 */
        switch (*wave) {
        case -1: *required = 0; return TR_TICK_OK;
        case 1: *required = 60; return TR_TICK_OK;
        case 2: *required = 80; return TR_TICK_OK;
        case 3: *required = 100; return TR_TICK_OK;
        case 4: *required = 120; return TR_TICK_OK;
        case 5: *required = 140; return TR_TICK_OK;
        case 6: *required = 180; return TR_TICK_OK;
        case 7:
            if (d == 2) {
                if (!sim->world.dd2_event_downed_ogre_t2 && *current > 219)
                    *current = 219;
                *required = 220;
            } else {
                int32_t i, n = sim->npc_count, b = -1;

                if (n > 200)
                    n = 200;
                for (i = 0; i < n; i++)
                    if (sim->npcs[i].active && sim->npcs[i].type == 551) {
                        b = i;
                        break;
                    }
                if (b == -1) {
                    *required = 1;
                } else {
                    *current = 100 - (int32_t)((float)sim->npcs[b].life
                                               / (float)sim->npcs[b].life_max * 100.0f);
                    *required = 100;
                }
            }
            return TR_TICK_OK;
        case 8:
            *wave = 7;
            *current = 1;
            if (in_check && victory)
                *victory = 1;
            *required = 1;
            return TR_TICK_OK;
        default:
            *required = 10;
            return TR_TICK_OK;
        }
    }
    switch (*wave) {
    case -1:
        *required = 0;
        break;
    case 1:
        *required = 60;
        break;
    case 2:
        *required = 80;
        break;
    case 3:
        *required = 100;
        break;
    case 4:
        tr_dd2_clear_dead_goblin_spots(sim);
        *required = 120;
        break;
    case 5:
        if (!sim->world.dd2_event_downed_dark_mage_t1 && *current > 139)
            *current = 139;
        *required = 140;
        break;
    case 6:
        *wave = 5;
        *current = 1;
        if (in_check && victory)
            *victory = 1;
        *required = 1;
        break;
    default:
        *required = 10;
        break;
    }
    return TR_TICK_OK;
}

static tr_ck_value_t *world_list(tr_tick_sim_t *sim, const char *name)
{
    tr_ck_section_t *sec = &sim->ck->bin_section[0];
    int32_t i;

    for (i = 0; i < sec->field_count; i++)
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0) {
            tr_ck_value_t *v = &sec->fields[i].value;

            if (v->kind == TR_CK_KIND_NULL) {
                memset(v, 0, sizeof(*v));
                v->kind = TR_CK_KIND_LIST;
            }
            return v->kind == TR_CK_KIND_LIST ? v : NULL;
        }
    return NULL;
}

#define DEAD_GOBLINS "Terraria.GameContent.Events.DD2Event._deadGoblinSpots"

/* _deadGoblinSpots.Clear(). The count is bound; the elements live in the
 * checkpoint tree. */
void tr_dd2_clear_dead_goblin_spots(tr_tick_sim_t *sim)
{
    tr_ck_value_t *l = world_list(sim, DEAD_GOBLINS);

    if (l)
        l->n = 0;
    sim->world.dd2_event_dead_goblin_spots = 0;
}

/* Per-sim pool 30 (tr_tick_sim_pool; npc-combat id table in npc_shell.c). */
typedef struct {
    tr_ck_value_t goblins[4096];
    tr_ck_value_t lights[4096];
} ai105_pool_t;

/* DD2Event.AnnounceGoblinDeath DD2Event.cs 559-562: add n.Bottom. */
int tr_dd2_announce_goblin_death(tr_tick_sim_t *sim, const tr_tick_npc_t *n)
{
    enum { CAP = 4096 };
    ai105_pool_t *pp = tr_tick_sim_pool(sim, 30, sizeof(ai105_pool_t));
    tr_ck_value_t *pool = pp ? pp->goblins : NULL;
    tr_ck_value_t *l = world_list(sim, DEAD_GOBLINS);
    int32_t i;

    if (!l || l->n >= CAP || !pool)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "DD2Event._deadGoblinSpots DD2Event.cs 561");
    if (l->u.seq.items != pool) {
        for (i = 0; i < l->n; i++)
            pool[i] = l->u.seq.items[i];
        l->u.seq.items = pool;
    }
    memset(&pool[l->n], 0, sizeof(pool[0]));
    pool[l->n].kind = TR_CK_KIND_VEC2;
    pool[l->n].u.vec2.x = n->position.x + (float)(n->width / 2);
    pool[l->n].u.vec2.y = n->position.y + (float)n->height;
    l->n++;
    sim->world.dd2_event_dead_goblin_spots = l->n;
    return TR_TICK_OK;
}

/* DD2Event.CanRaiseGoblinsHere DD2Event.cs 564-576. */
int tr_dd2_can_raise_goblins_here(tr_tick_sim_t *sim, float x, float y)
{
    tr_ck_value_t *l = world_list(sim, DEAD_GOBLINS);
    int32_t i, num = 0;

    if (!l)
        return 0;
    for (i = 0; i < l->n; i++) {
        float dx = l->u.seq.items[i].u.vec2.x - x, dy = l->u.seq.items[i].u.vec2.y - y;

        if (dx * dx + dy * dy <= 640000.0f && ++num >= 3)
            return 1;
    }
    return 0;
}

/* DD2Event.ShouldDropCrystals DD2Event.cs 655-744, tiers 1-3 (and the
 * difficulty-0 fixture case). */
int tr_dd2_should_drop_crystals(tr_tick_sim_t *sim, int *out)
{
    int32_t wave = 0, required = 0, current = 0, d = sim->world.dd2_event_ongoing_difficulty;
    float num;
    int rc;

    *out = 0;
    rc = tr_dd2_get_invasion_status(sim, &wave, &required, &current, 0, NULL);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.dd2_event_crystals_dropping_last_wave < wave) {
        sim->world.dd2_event_crystals_dropping_last_wave++;
        if (sim->world.dd2_event_crystals_dropping_already_dropped > 0)
            sim->world.dd2_event_crystals_dropping_already_dropped
                -= sim->world.dd2_event_crystals_dropping_to_drop;
        if (d == 1) {
            if (wave == 1 || wave == 2)
                sim->world.dd2_event_crystals_dropping_to_drop = 20;
            else if (wave == 3 || wave == 4)
                sim->world.dd2_event_crystals_dropping_to_drop = 30;
            else if (wave == 5)
                sim->world.dd2_event_crystals_dropping_to_drop = 40;
        } else if (d == 2) {
            if (wave >= 1 && wave <= 5)
                sim->world.dd2_event_crystals_dropping_to_drop = 20;
            else if (wave == 6 || wave == 7)
                sim->world.dd2_event_crystals_dropping_to_drop = 30;
        } else if (d == 3) {
            if (wave >= 1 && wave <= 4)
                sim->world.dd2_event_crystals_dropping_to_drop = 20;
            else if (wave >= 5 && wave <= 7)
                sim->world.dd2_event_crystals_dropping_to_drop = 30;
        }
    }
    if (sim->world.net_mode != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ShouldDropCrystals netMode DD2Event.cs 735");
    num = (float)current / (float)required;
    if ((float)sim->world.dd2_event_crystals_dropping_already_dropped
        < (float)sim->world.dd2_event_crystals_dropping_to_drop * num) {
        sim->world.dd2_event_crystals_dropping_already_dropped++;
        *out = 1;
    }
    return TR_TICK_OK;
}

/* DD2Event.ReportLoss DD2Event.cs 389-393. */
void tr_dd2_report_loss(tr_tick_sim_t *sim)
{
    sim->world.dd2_event_lost_this_run = 1;
    sim->world.dd2_event_time_left_until_spawning_begins = 30;
}

static tr_ck_value_t *dd2_unwrap(tr_ck_value_t *v)
{
    if (v && v->kind == TR_CK_KIND_NULLABLE)
        v = v->u.inner;
    return (v && v->kind == TR_CK_KIND_OBJECT) ? v : NULL;
}

static tr_ck_value_t *dd2_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj)
        return NULL;
    for (i = 0; i < obj->n; i++)
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    return NULL;
}

/* DD2Event.ClearAllDD2EnergyCrystalsInChests DD2Event.cs 538-557 over
 * Chest.GetCurrentlyOpenChests Chest.cs 300-309: Etherian Mana 3822 in an
 * open chest turns to air (Item.TurnToAir Item.cs 50735-50752). */
static int dd2_clear_crystals_in_chests(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr = NULL;
    int32_t p, f, j;
    int rc;

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    sec = &sim->ck->bin_section[3];
    for (p = 0; p < sim->player_count && p < TR_TICK_SIM_PLAYER_CAP; p++) {
        int32_t c = sim->players[p].chest;
        tr_ck_value_t *chest, *items;
        int wrote = 0;
        if (c <= -1)
            continue;
        if (!arr) {
            for (f = 0; f < sec->field_count; f++)
                if (sec->fields[f].name && strcmp(sec->fields[f].name, "Main.chest") == 0)
                    arr = &sec->fields[f].value;
            if (!arr || arr->kind != TR_CK_KIND_ARRAY)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.chest missing DD2Event.cs:543");
        }
        if (c >= arr->n)
            continue;
        chest = dd2_unwrap(&arr->u.seq.items[c]);
        items = dd2_obj_field(chest, "item");
        if (items && items->kind == TR_CK_KIND_NULLABLE)
            items = items->u.inner;
        if (!items || items->kind != TR_CK_KIND_ARRAY)
            continue;
        for (j = 0; j < items->n && j < 40; j++) {
            tr_ck_value_t *io = dd2_unwrap(&items->u.seq.items[j]);
            tr_tick_item_t it;
            if (!io)
                continue;
            rc = tr_tick_sim_load_item_object(sim, io, &it);
            if (rc != TR_TICK_OK)
                return rc;
            if (it.type != 3822 || it.stack <= 0)
                continue;
            it.type = 0;
            it.stack = 0;
            it.prefix = 0;
            it.net_id = 0;
            it.dye = 0;
            it.shoot = 0;
            it.mount_type = -1;
            it.active = 0;
            rc = tr_tick_sim_store_item_object(sim, &it, io);
            if (rc != TR_TICK_OK)
                return rc;
            tr_tick_collections_touch(sim->ck, "Main.chest");
            wrote = 1;
        }
        if (wrote) {
            /* Tree write mirrors into the typed copy (chest lane). */
            rc = tr_tick_sim_chest_recapture(sim, c);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

/* DD2Event.WipeEntities DD2Event.cs 498-505. */
static int dd2_wipe_entities(tr_tick_sim_t *sim)
{
    int32_t i, n;

    /* DD2Event.ClearAllTowersInGame DD2Event.cs 507-513: Projectile.Kill. */
    for (i = 0; i < sim->projectile_count && i < 1000; i++) {
        tr_tick_projectile_t *pr = &sim->projectiles[i];

        if (pr->active && pr->type >= 0 && pr->type < TR_PROJ_SETS_COUNT
            && tr_proj_sets_is_add2_turret(pr->type)) {
            int krc = tr_projectile_kill(sim, pr);
            if (krc != TR_TICK_OK)
                return krc;
        }
    }
    /* DD2Event.ClearAllDD2HostilesInGame DD2Event.cs 515-524. */
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        tr_tick_npc_t *o = &sim->npcs[i];

        if (o->active && o->type >= 0 && o->type < 688
            && tr_npc_sets_belongs_to_invasion_old_ones_army(o->type))
            o->active = 0;
    }
    return dd2_clear_crystals_in_chests(sim);
}

/* DD2Event.StopInvasion DD2Event.cs 220-236. */
int tr_dd2_stop_invasion(tr_tick_sim_t *sim, int win)
{
    if (!sim->world.dd2_event_ongoing)
        return TR_TICK_OK;
    if (win) {
        /* WinInvasionInternal DD2Event.cs 238-261. Text is presentation. */
        int32_t d = sim->world.dd2_event_ongoing_difficulty;

        if (d >= 1)
            sim->world.dd2_event_downed_invasion_t1 = 1;
        if (d >= 2)
            sim->world.dd2_event_downed_invasion_t2 = 1;
        if (d >= 3)
            sim->world.dd2_event_downed_invasion_t3 = 1;
        if (d >= 1 && d <= 3) {
            int rc = tr_dd2_drop_medals(sim, d == 1 ? 3 : d == 2 ? 15 : 60);

            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    sim->world.dd2_event_ongoing = 0;
    tr_dd2_clear_dead_goblin_spots(sim);
    if (sim->world.net_mode != 1) {
        sim->world.npc_total_invasion_points = 0.0f;
        sim->world.npc_wave_kills = 0.0f;
        sim->world.npc_wave_number = 0;
        return dd2_wipe_entities(sim);
    }
    return TR_TICK_OK;
}

/* GetEnemiesForWave's side effect on DD2Event.LaneSpawnRate (the enemy
 * list itself only feeds the broadcast text):
 * DD2Event.GetEnemiesForWave DD2Event.cs 413-423
 * DD2Event.Difficulty_1_GetEnemiesForWave DD2Event.cs 779-822
 * DD2Event.Difficulty_2_GetEnemiesForWave DD2Event.cs 945-1018 (wave 3 keeps 60)
 * DD2Event.Difficulty_3_GetEnemiesForWave DD2Event.cs 1235-1313 */
static int any_npc_type(const tr_tick_sim_t *sim, int32_t type);

/* DD2Event.SummonBetsy. DD2Event.cs 746-757. */
static int dd2_summon_betsy(tr_tick_sim_t *sim)
{
    float px = 1.0f, py = 1.0f, num = -1.0f;
    int32_t i, n, plr = 0;
    int rc;

    if (sim->world.dd2_event_spawned_betsy_t3 || any_npc_type(sim, 551))
        return TR_TICK_OK;
    n = sim->npc_count < 200 ? sim->npc_count : 200;
    for (i = 0; i < n; i++) {
        /* NPC.FindFirstNPC(548). */
        if (sim->npcs[i].active && sim->npcs[i].type == 548) {
            px = sim->npcs[i].position.x + (float)(sim->npcs[i].width / 2);
            py = sim->npcs[i].position.y + (float)(sim->npcs[i].height / 2);
            break;
        }
    }
    /* Player.FindClosest(position, 1, 1). Player.cs 3342-3363. */
    n = sim->player_count < 255 ? sim->player_count : 255;
    for (i = 0; i < n; i++)
        if (sim->players[i].active) {
            plr = i;
            break;
        }
    for (i = 0; i < n; i++) {
        const tr_tick_player_t *pl = &sim->players[i];
        float d;

        if (!pl->active || pl->dead)
            continue;
        d = fabsf(pl->position.x + (float)(pl->width / 2) - (px + (float)(1 / 2)))
            + fabsf(pl->position.y + (float)(pl->height / 2) - (py + (float)(1 / 2)));
        if (num == -1.0f || d < num) {
            num = d;
            plr = i;
        }
    }
    rc = tr_npc_spawn_on_player(sim, plr, 551);
    if (rc != TR_TICK_OK)
        return rc;
    sim->world.dd2_event_spawned_betsy_t3 = 1;
    return TR_TICK_OK;
}

static void dd2_set_lane_spawn_rate(tr_tick_sim_t *sim, int32_t wave)
{
    static const int32_t k1[6] = { 60, 90, 60, 55, 50, 40 };
    static const int32_t k2[8] = { 60, 90, 70, 60, 55, 50, 45, 42 };
    static const int32_t k3[8] = { 60, 85, 75, 60, 60, 55, 60, 90 };
    int32_t d = sim->world.dd2_event_ongoing_difficulty;
    int32_t r = 60;

    if (d == 3)
        r = (wave >= 1 && wave <= 7) ? k3[wave] : 60;
    else if (d == 2)
        r = (wave >= 1 && wave <= 7) ? k2[wave] : 60;
    else
        r = (wave >= 1 && wave <= 5) ? k1[wave] : 60;
    sim->world.dd2_event_lane_spawn_rate = r;
}

/* DD2Event.UpdateTime spawn-timer tail, DD2Event.cs 159-181: the countdown
 * reaching zero reports progress (broadcast text is presentation). */
int tr_dd2_spawn_timer_tick(tr_tick_sim_t *sim)
{
    int32_t wave = 0, required = 0, current = 0;
    int rc;

    sim->world.dd2_event_time_left_until_spawning_begins--;
    if (sim->world.dd2_event_time_left_until_spawning_begins != 0)
        return TR_TICK_OK;
    rc = tr_dd2_get_invasion_status(sim, &wave, &required, &current, 0, NULL);
    if (rc != TR_TICK_OK)
        return rc;
    if (!sim->world.dd2_event_lost_this_run) {
        dd2_set_lane_spawn_rate(sim, wave);
        if (wave == 7 && sim->world.dd2_event_ongoing_difficulty == 3) {
            rc = dd2_summon_betsy(sim);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (sim->world.net_mode != 1)
        report_invasion_progress(sim, current, required, 3, wave);
    return TR_TICK_OK;
}

static int any_npc_type(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i, n = sim->npc_count;

    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++)
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    return 0;
}

/* DD2Event.UpdateTime DD2Event.cs 135-183 (dedicated server branch). */
int tr_dd2_update_time(tr_tick_sim_t *sim)
{
    int rc;

    if (sim->world.net_mode != 1 && !any_npc_type(sim, 548)) {
        rc = tr_dd2_stop_invasion(sim, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DD2Event.UpdateTime client DD2Event.cs 150");
    if (sim->world.dd2_event_time_left_until_spawning_begins > 0) {
        rc = tr_dd2_spawn_timer_tick(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.dd2_event_time_left_until_spawning_begins < 0)
        sim->world.dd2_event_time_left_until_spawning_begins = 0;
    return TR_TICK_OK;
}

static float lerp_value_clamped(float from, float to, float t)
{
    /* Utils.GetLerpValue clamped. Utils.cs 198-218. */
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

/* MoonlordDeathDrama.RequestLight. MoonlordDeathDrama.cs 211-218. The
 * dedicated server never runs the drama Update that clears the list, so
 * the spots accumulate. */
static int request_light(tr_tick_sim_t *sim, float light, float sx, float sy)
{
    enum { CAP = 4096 };
    ai105_pool_t *pp = tr_tick_sim_pool(sim, 30, sizeof(ai105_pool_t));
    tr_ck_value_t *pool = pp ? pp->lights : NULL;
    tr_ck_section_t *sec = &sim->ck->bin_section[0];
    tr_ck_value_t *list = NULL;
    int32_t i;

    for (i = 0; i < sec->field_count; i++)
        if (sec->fields[i].name
            && strcmp(sec->fields[i].name,
                      "Terraria.GameContent.Events.MoonlordDeathDrama._lightSources") == 0)
            list = &sec->fields[i].value;
    if (!list)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "missing MoonlordDeathDrama._lightSources NPC.cs 31770");
    if (list->kind == TR_CK_KIND_NULL) {
        memset(list, 0, sizeof(*list));
        list->kind = TR_CK_KIND_LIST;
    }
    if (list->kind != TR_CK_KIND_LIST || list->n >= CAP || !pool)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "MoonlordDeathDrama._lightSources NPC.cs 31770");
    if (list->u.seq.items != pool) {
        for (i = 0; i < list->n; i++)
            pool[i] = list->u.seq.items[i];
        list->u.seq.items = pool;
    }
    memset(&pool[list->n], 0, sizeof(pool[0]));
    pool[list->n].kind = TR_CK_KIND_VEC2;
    pool[list->n].u.vec2.x = sx;
    pool[list->n].u.vec2.y = sy;
    list->n++;
    sim->world.moonlord_death_drama_light_sources = list->n;
    if (light > 1.0f)
        light = 1.0f;
    if (sim->world.moonlord_death_drama_requested_light < light)
        sim->world.moonlord_death_drama_requested_light = light;
    return TR_TICK_OK;
}

static uint8_t color_byte(float v)
{
    /* FNA Color(float) / Color * float: clamp then truncate. */
    if (v < 0.0f)
        v = 0.0f;
    if (v > 255.0f)
        v = 255.0f;
    return (uint8_t)(int32_t)v;
}

static int win_dust(tr_tick_sim_t *sim, float px, float py, float va, float vlen, float b,
                    uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca)
{
    /* Dust.NewDustPerfect(pos, 264, vel) then scale/fadeIn/color/noGravity/noLight. */
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, px, py, 0, 0, 264, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", (float)cos((double)va) * vlen,
                                  (float)sin((double)va) * vlen);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.9f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.15f + b * 0.3f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_color(sim, ds, "color", cr, cg, cb, ca);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
    return rc;
}

/* Crystal win scene. NPC.cs 31739-31832. Sound and light are
 * presentation. */
static int win_scene(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float cx = npc->position.x + (float)(npc->width / 2);
    float cy = npc->position.y + (float)(npc->height / 2);
    float num1591, a0 = npc->ai[0];
    int32_t i;
    int rc;

    npc->dont_take_damage_from_hostiles = 1;
    npc->life = npc->life_max;
    if (npc->ai[0] == 3.0f) {
        int32_t n = sim->npc_count;

        if (n > 200)
            n = 200;
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *o = &sim->npcs[i];

            if (o->active && o->type == 549) {
                o->ai[1] = 1.0f;
                o->ai[0] = 0.0f;
                o->net_update = 1;
            }
        }
        if (sim->world.net_mode != 1) {
            int32_t ps = 1000;

            rc = tr_projectile_new(sim, cx, cy - 40.0f, 0.0f, 0.0f, 713, 0, 0.0f,
                                   sim->world.my_player, 0.0f, 0.0f, 0.0f, &ps);
            if (rc == TR_TICK_OK)
                rc = tr_npc_projectile_from_npc(sim, npc, ps);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    npc->ai[0] += 1.0f;
    npc->no_gravity = 1;
    if (npc->ai[0] <= 120.0f) {
        float t = npc->ai[0] / 120.0f;

        npc->velocity.y = (float)cos((double)(t * (3.14159265358979323846f * 2.0f))) * 0.25f
            - 0.25f;
    } else {
        npc->velocity.y = 0.0f;
    }
    {
        float lv = lerp_value_clamped(480.0f, 570.0f, npc->ai[0]);

        if (lv != 0.0f) {
            rc = request_light(sim, lv, cx, cy);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (npc->ai[0] >= 600.0f) {
        rc = tr_dd2_stop_invasion(sim, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->dont_take_damage = 0;
        npc->life = 0;
        rc = tr_npc_check_dead(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->net_update = 1;
    }
    (void)a0;
    num1591 = 0.99f;
    if (npc->ai[0] >= 60.0f)
        num1591 = 0.79f;
    if (npc->ai[0] >= 120.0f)
        num1591 = 0.58f;
    if (npc->ai[0] >= 180.0f)
        num1591 = 0.43f;
    if (npc->ai[0] >= 240.0f)
        num1591 = 0.33f;
    if (npc->ai[0] >= 540.0f)
        num1591 = 1.0f;
    for (i = 0; i < 9; i++) {
        float a, b, len, va, vlen, s1 = 1.0f - num1591;

        if ((float)tr_rng_next_double(&sim->main_rand, 31791u) < num1591)
            continue;
        a = (float)tr_rng_next_double(&sim->main_rand, 31792u) * (3.14159265358979323846f * 2.0f);
        b = (float)tr_rng_next_double(&sim->main_rand, 31793u);
        len = 110.0f + 600.0f * b;
        va = a - 3.14159265358979323846f;
        vlen = 14.0f + 0.0f * (float)tr_rng_next_double(&sim->main_rand, 31795u) + 8.0f * b;
        rc = win_dust(sim, cx + 0.0f + (float)cos((double)a) * len,
                      cy + -20.0f + (float)sin((double)a) * len, va, vlen, b,
                      color_byte((float)color_byte(255.0f) * s1),
                      color_byte((float)color_byte(255.0f) * s1),
                      color_byte((float)color_byte(255.0f) * s1),
                      color_byte((float)color_byte(num1591 * 255.0f) * s1));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->ai[0] == 100.0f || npc->ai[0] == 160.0f || npc->ai[0] == 220.0f
        || npc->ai[0] == 280.0f || npc->ai[0] == 340.0f || npc->ai[0] == 370.0f
        || npc->ai[0] == 400.0f || npc->ai[0] == 430.0f || npc->ai[0] == 460.0f
        || npc->ai[0] == 500.0f || npc->ai[0] == 520.0f || npc->ai[0] == 540.0f) {
        float num1596 = 120.0f;

        (void)tr_rng_next_double(&sim->main_rand, 31807u);
        for (i = 0; (float)i < num1596; i++) {
            float ang = (float)i / num1596 * (3.14159265358979323846f * 2.0f);
            float b = (float)tr_rng_next_double(&sim->main_rand, 31811u);
            float len = 810.0f - npc->ai[0];
            float vlen = 14.0f + 5.0f * (npc->ai[0] / 600.0f) + 8.0f * b;

            rc = win_dust(sim, cx + 0.0f + (float)cos((double)ang) * len,
                          cy + -20.0f + (float)sin((double)ang) * len,
                          ang - 3.14159265358979323846f, vlen, b, 255, 255, 255, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

/* Crystal loss scene. NPC.cs 31830-31917. Lighting, filters and sound are
 * presentation. */
static int loss_scene(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float cx = npc->position.x + (float)(npc->width / 2);
    float cy = npc->position.y + (float)(npc->height / 2);
    float num1601 = 96.0f, num1602, oy;
    int32_t i;
    int rc;

    npc->dont_take_damage_from_hostiles = 1;
    npc->life = npc->life_max;
    if (npc->ai[0] == 0.0f) {
        int32_t n = sim->npc_count;

        if (n > 200)
            n = 200;
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *o = &sim->npcs[i];

            if (o->active && o->type == 549) {
                o->ai[1] = 1.0f;
                o->ai[0] = 0.0f;
                o->net_update = 1;
            }
        }
        if (sim->world.net_mode != 1) {
            int32_t ps = 1000;

            tr_dd2_report_loss(sim);
            rc = tr_projectile_new(sim, cx, cy - 40.0f, 0.0f, 0.0f, 672, 0, 0.0f,
                                   sim->world.my_player, 0.0f, 0.0f, 0.0f, &ps);
            if (rc == TR_TICK_OK)
                rc = tr_npc_projectile_from_npc(sim, npc, ps);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    npc->ai[0] += 1.0f;
    {
        float lv = lerp_value_clamped(480.0f, 600.0f, npc->ai[0]);

        if (lv != 0.0f) {
            rc = request_light(sim, lv, cx, cy);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (npc->ai[0] < num1601)
        npc->velocity.y = 0.0f + (-1.0f - 0.0f) * (npc->ai[0] / num1601);
    if (npc->ai[0] >= num1601) {
        npc->alpha += 50;
        if (npc->alpha > 255)
            npc->alpha = 255;
    }
    oy = 0.0f + (-70.0f - 0.0f) * lerp_value_clamped(0.0f, 300.0f, npc->ai[0]);
    num1602 = 0.99f;
    if (npc->ai[0] >= 60.0f)
        num1602 = 0.79f;
    if (npc->ai[0] >= 120.0f)
        num1602 = 0.58f;
    if (npc->ai[0] >= 180.0f)
        num1602 = 0.23f;
    if (npc->ai[0] >= 240.0f)
        num1602 = 0.35f;
    if (npc->ai[0] >= 300.0f)
        num1602 = 0.6f;
    if (npc->ai[0] >= 360.0f)
        num1602 = 0.98f;
    if (npc->ai[0] >= 420.0f)
        num1602 = 0.995f;
    if (npc->ai[0] >= 450.0f)
        num1602 = 1.0f;
    for (i = 0; i < 12; i++) {
        float a, b, len, va, vlen, px, py;
        int32_t ds = 6000;

        if ((float)tr_rng_next_double(&sim->main_rand, 31889u) < num1602)
            continue;
        a = (float)tr_rng_next_double(&sim->main_rand, 31890u) * (3.14159265358979323846f * 2.0f);
        b = (float)tr_rng_next_double(&sim->main_rand, 31891u);
        len = 70.0f + 600.0f * b;
        px = cx + 0.0f + (float)cos((double)a) * len;
        py = cy + oy + (float)sin((double)a) * len;
        va = a - 3.14159265358979323846f / 2.0f - 3.14159265358979323846f / 8.0f;
        vlen = 12.0f + 9.0f * (float)tr_rng_next_double(&sim->main_rand, 31893u) + 4.0f * b;
        rc = tr_npc_dust_new(sim, px, py, 0, 0, 240, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", (float)cos((double)va) * vlen,
                                      (float)sin((double)va) * vlen);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.95f + b * 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->ai[0] >= 600.0f) {
        rc = tr_dd2_stop_invasion(sim, 0);
        if (rc != TR_TICK_OK)
            return rc;
        npc->dont_take_damage = 0;
        npc->life = 0;
        rc = tr_npc_check_dead(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_npc_style105_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style105_types) / sizeof(k_style105_types[0]); i++) {
        if (k_style105_types[i] == type)
            return 1;
    }
    return 0;
}

static int32_t i32_abs(int32_t v)
{
    if (v < 0)
        return -v;
    return v;
}

static int32_t to_tile(float v)
{
    /* Utils.ToTileCoordinates. Utils.cs 1035: (int)x >> 4. */
    return tr_f32_to_i32(v) >> 4;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

/* WorldGen.SolidTile3. WorldGen.cs 52112-52128. */
static int solid_tile3(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;

    if (!sim || !sim->ck)
        return 0;
    if (!tr_worldgen_in_world(x, y, 1, sim->world.max_tiles_x, sim->world.max_tiles_y))
        return 0;
    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    type = (int32_t)w->tile_type[tr_tile_id(w, x, y)];
    if (type < 0 || type >= 699)
        return 0;
    if (!sim->world.tile_solid[type])
        return 0;
    if (sim->world.tile_solid_top[type])
        return 0;
    return 1;
}

/* WorldUtils.Find(origin, Searches.Down(50) + Conditions.IsSolid).
 * Searches.cs 56-64, Conditions.cs 45-53. */
static int find_solid_down(const tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *out_y)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t i;

    for (i = 0; i < 50 && y + i < sim->world.max_tiles_y; i++) {
        int32_t ty = y + i, t;

        if (!tr_worldgen_in_world(x, ty, 10, sim->world.max_tiles_x, sim->world.max_tiles_y)
            || !tile_in(w, x, ty))
            continue;
        if ((w->state[tr_tile_id(w, x, ty)].bits & TR_STATE_ACTIVE) == 0)
            continue;
        t = (int32_t)w->tile_type[tr_tile_id(w, x, ty)];
        if (t >= 0 && t < 699 && sim->world.tile_solid[t]) {
            *out_y = ty;
            return 1;
        }
    }
    return 0;
}

/* DD2Event.RaiseGoblins. DD2Event.cs 578-604. */
int tr_dd2_raise_goblins(tr_tick_sim_t *sim, float sx, float sy)
{
    tr_ck_value_t *l = world_list(sim, DEAD_GOBLINS);
    tr_tick_vec2_t near[4096];
    int32_t i, n = 0, keep = 0, num = 0;

    if (!l)
        return TR_TICK_OK;
    /* The near spots go to a list, then each is removed by value: every
     * element within range leaves _deadGoblinSpots, the rest keep order. */
    for (i = 0; i < l->n; i++) {
        float dx = l->u.seq.items[i].u.vec2.x - sx, dy = l->u.seq.items[i].u.vec2.y - sy;

        if (dx * dx + dy * dy <= 722500.0f) {
            if (n < 4096) {
                near[n].x = l->u.seq.items[i].u.vec2.x;
                near[n].y = l->u.seq.items[i].u.vec2.y;
                n++;
            }
        } else {
            l->u.seq.items[keep++] = l->u.seq.items[i];
        }
    }
    l->n = keep;
    sim->world.dd2_event_dead_goblin_spots = keep;
    for (i = 0; i < n; i++) {
        int32_t ox = to_tile(near[i].x), oy = to_tile(near[i].y), ry = 0;

        ox += tr_rng_next_range(&sim->main_rand, -15, 16, 593u);
        if (find_solid_down(sim, ox, oy, &ry)) {
            int32_t slot = 200;
            int rc = tr_npc_new(sim, ox * 16 + 8, ry * 16,
                                sim->world.dd2_event_ongoing_difficulty == 3 ? 567 : 566, 0,
                                0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);

            if (rc != TR_TICK_OK)
                return rc;
            if (++num >= 8)
                break;
        }
    }
    return TR_TICK_OK;
}

/* Collision.ExpandVertically. Collision.cs 2946-2984. */
static void expand_vertically(const tr_tick_sim_t *sim, int32_t start_x,
                              int32_t start_y, int32_t *top_y, int32_t *bottom_y,
                              int32_t max_up, int32_t max_down)
{
    int32_t i;

    *top_y = start_y;
    *bottom_y = start_y;
    if (!tr_worldgen_in_world(start_x, start_y, 10, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return;
    for (i = 0; i < max_up; i++) {
        if (*top_y <= 0)
            break;
        if (*top_y < 10)
            break;
        if (solid_tile3(sim, start_x, *top_y))
            break;
        *top_y -= 1;
    }
    for (i = 0; i < max_down; i++) {
        if (*bottom_y >= sim->world.max_tiles_y - 10)
            break;
        if (*bottom_y > sim->world.max_tiles_y - 10)
            break;
        if (solid_tile3(sim, start_x, *bottom_y))
            break;
        *bottom_y += 1;
    }
}

/* StrayMethods.SendWalker. StrayMethods.cs 95-137. showDebug is false. */
static void send_walker(const tr_tick_sim_t *sim, int32_t start_x, int32_t start_y,
                        int32_t height, int32_t direction, int32_t max_distance,
                        int32_t *last_x, int32_t *last_y)
{
    int32_t distance = 0;
    int32_t i;
    int32_t j;
    int32_t top_y;
    int32_t bottom_y;
    int32_t top_y2;
    int32_t bottom_y2;

    start_y -= 1;
    *last_x = start_x;
    *last_y = start_y;
    for (i = 0; i < max_distance; i++) {
        for (j = 0; j < 3; j++) {
            if (!solid_tile3(sim, start_x, start_y))
                break;
            start_y -= 1;
        }
        expand_vertically(sim, start_x, start_y, &top_y, &bottom_y, height, 2);
        top_y += 1;
        bottom_y -= 1;
        if (!solid_tile3(sim, start_x, bottom_y + 1)) {
            expand_vertically(sim, start_x, bottom_y, &top_y2, &bottom_y2, 0, 6);
            if (!solid_tile3(sim, start_x, bottom_y2))
                break;
        }
        if (bottom_y - top_y < height - 1)
            break;
        distance += direction;
        start_x += direction;
        start_y = bottom_y;
        *last_x = start_x;
        *last_y = start_y;
        if (i32_abs(distance) >= max_distance)
            break;
    }
}

/* StrayMethods.CheckArenaScore. StrayMethods.cs 74-93. flag/debug is false. */
static void check_arena_score_at(const tr_tick_sim_t *sim, float cx, float cy,
                                 int32_t *left_x, int32_t *left_y,
                                 int32_t *right_x, int32_t *right_y)
{
    int32_t point_x = to_tile(cx);
    int32_t point_y = to_tile(cy);
    int32_t unused_top;
    int32_t bottom_y;

    expand_vertically(sim, point_x, point_y, &unused_top, &bottom_y, 0, 4);
    point_y = bottom_y;
    send_walker(sim, point_x, point_y, 10, -1, 120, left_x, left_y);
    send_walker(sim, point_x, point_y, 10, 1, 120, right_x, right_y);
    *left_x += 1;
    *right_x -= 1;
}

static void check_arena_score(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                              int32_t *left_x, int32_t *left_y,
                              int32_t *right_x, int32_t *right_y)
{
    /* Entity.Bottom. Entity.cs 129-131. */
    check_arena_score_at(sim, npc->position.x + (float)(npc->width / 2),
                         npc->position.y + (float)npc->height, left_x, left_y, right_x,
                         right_y);
}

/* DD2Event.StartInvasion DD2Event.cs 185-218. Text and net sends are
 * presentation. */
static int dd2_start_invasion(tr_tick_sim_t *sim)
{
    int32_t i;

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    sim->world.dd2_event_crystals_dropping_to_drop = 0;
    sim->world.dd2_event_crystals_dropping_already_dropped = 0;
    sim->world.dd2_event_crystals_dropping_last_wave = 0;
    sim->world.dd2_event_time_left_until_spawning_begins = 0;
    sim->world.dd2_event_ongoing = 1;
    /* FindProperDifficulty DD2Event.cs 268-276, ReadyForTier2/3 71-87. */
    sim->world.dd2_event_ongoing_difficulty = 1;
    if (sim->world.hard_mode && sim->world.npc_downed_mech_boss_any)
        sim->world.dd2_event_ongoing_difficulty = 2;
    if (sim->world.hard_mode && sim->world.npc_downed_golem_boss)
        sim->world.dd2_event_ongoing_difficulty = 3;
    tr_dd2_clear_dead_goblin_spots(sim);
    sim->world.dd2_event_downed_dark_mage_t1 = 0;
    sim->world.dd2_event_downed_ogre_t2 = 0;
    sim->world.dd2_event_spawned_betsy_t3 = 0;
    sim->world.dd2_event_lost_this_run = 0;
    sim->world.dd2_event_won_this_run = 0;
    sim->world.npc_total_invasion_points = 0.0f;
    sim->world.npc_wave_kills = 0.0f;
    sim->world.npc_wave_number = 1;
    /* ClearAllTowersInGame DD2Event.cs 507-513: Projectile.Kill. */
    for (i = 0; i < sim->projectile_count && i < 1000; i++) {
        tr_tick_projectile_t *pr = &sim->projectiles[i];

        if (pr->active && pr->type >= 0 && pr->type < TR_PROJ_SETS_COUNT
            && tr_proj_sets_is_add2_turret(pr->type)) {
            int krc = tr_projectile_kill(sim, pr);
            if (krc != TR_TICK_OK)
                return krc;
        }
    }
    report_invasion_progress(sim, 0, 1, 3, 1);
    sim->world.dd2_event_time_left_until_spawning_begins = 300;
    return dd2_wipe_entities(sim);
}

/* Player.TileInteractionsUse type 466 (Eternia Crystal Stand), Player.cs
 * 26190-26223, with DD2Event.SummonCrystalDirect DD2Event.cs 460-475 and
 * DD2Event.DropStarterCrystals DD2Event.cs 759-770. Called from world/door.c. */
int tr_player_dd2_stand_tile_use(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t my_x,
                                 int32_t my_y, int *flag2)
{
    const tr_world_t *w = &sim->ck->world;
    size_t id;
    int32_t num22 = my_y, fy, i;
    int ok, rc;

    if (!tile_in(w, my_x, my_y))
        return TR_TICK_OK;
    id = tr_tile_id(w, my_x, my_y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0 || w->tile_type[id] != 466)
        return TR_TICK_OK;
    *flag2 = 1;
    p->quick_grapple_cooldown = 3; /* GamepadEnableGrappleCooldown. */
    fy = (int32_t)w->state[id].frame_y;
    if (fy == 0)
        num22 += 3;
    if (fy == 18)
        num22 += 2;
    if (fy == 36)
        num22++;
    if (sim->world.dd2_event_ongoing) {
        /* DD2Event.RequestToSkipWaitTime DD2Event.cs 1553-1562 with
         * IsStandActive DD2Event.cs 1541-1551 (the first Eternia Crystal's
         * Bottom within 36 px of the stand tile), AttemptToSkipWaitTime
         * DD2Event.cs 1564-1568 and SetEnemySpawningOnHold DD2Event.cs 772-777.
         * The sound is client only. */
        int32_t n = sim->npc_count < 200 ? sim->npc_count : 200;
        if (sim->world.dd2_event_time_left_until_spawning_begins <= 60)
            return TR_TICK_OK;
        for (i = 0; i < n; i++) {
            const tr_tick_npc_t *c = &sim->npcs[i];
            if (c->active && c->type == 548) {
                float dx = c->position.x + (float)(c->width / 2) - (float)(my_x * 16 + 8);
                float dy = c->position.y + (float)c->height - (float)(my_y * 16 + 8);
                if ((float)sqrt((double)(dx * dx + dy * dy)) < 36.0f && sim->world.net_mode == 0
                    && sim->world.dd2_event_time_left_until_spawning_begins > 60)
                    sim->world.dd2_event_time_left_until_spawning_begins = 60;
                break;
            }
        }
        return TR_TICK_OK;
    }
    ok = !any_npc_type(sim, 548) && !sim->world.pumpkin_moon && !sim->world.snow_moon;
    if (ok) {
        ok = 0;
        for (i = 0; i < 58; i++)
            if (p->inventory[i].type == 3828 && p->inventory[i].stack > 0)
                ok = 1;
    }
    if (ok) {
        /* WouldFailSpawningHere DD2Event.cs 477-486. FailureMessage is text. */
        int32_t lx, ly, rx, ry;

        check_arena_score_at(sim, (float)(my_x * 16 + 8), (float)(num22 * 16 + 8), &lx, &ly,
                             &rx, &ry);
        if (rx - my_x < 60 || my_x - lx < 60)
            ok = 0;
    }
    if (ok) {
        /* ConsumeItem(3828, reverseOrder: true) Player.cs 7400-7421. */
        ok = 0;
        for (i = 57; i != -1; i--) {
            tr_tick_item_t *it = &p->inventory[i];

            if (it->stack > 0 && it->type == 3828) {
                it->stack--;
                if (it->stack <= 0) {
                    /* Item.SetDefaults() on the slot (Item.cs 48324): the
                     * Entity size is untouched, the reservation is
                     * Main.myPlayer at netMode 0. */
                    int32_t wd = it->width, ht = it->height;

                    rc = tr_item_set_defaults_in_place(sim,it, 0);
                    if (rc != TR_TICK_OK)
                        return rc;
                    it->width = wd;
                    it->height = ht;
                    it->player_index_the_item_is_reserved_for =
                        (sim->world.net_mode == 1 || sim->world.net_mode == 2)
                            ? 255 : sim->world.my_player;
                }
                ok = 1;
                break;
            }
        }
    }
    if (!ok)
        return TR_TICK_OK;
    if (sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SummonCrystal client DD2Event.cs 455");
    if (any_npc_type(sim, 548) || !tile_in(w, my_x, num22))
        return TR_TICK_OK;
    id = tr_tile_id(w, my_x, num22);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0 || w->tile_type[id] != 466)
        return TR_TICK_OK;
    {
        int32_t px = my_x * 16 - (int32_t)w->state[id].frame_x / 18 * 16 + 40;
        int32_t py = num22 * 16 - (int32_t)w->state[id].frame_y / 18 * 16 + 64;
        int32_t slot = 200, n;

        rc = dd2_start_invasion(sim);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_new(sim, px, py, 548, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        /* DropStarterCrystals: first active crystal, five stacks of 2. */
        n = sim->npc_count;
        if (n > 200)
            n = 200;
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *c = &sim->npcs[i];

            if (c->active && c->type == 548) {
                int32_t k, it = -1;

                for (k = 0; k < 5; k++) {
                    rc = tr_item_new_item(sim, tr_f32_to_i32(c->position.x),
                                          tr_f32_to_i32(c->position.y), c->width, c->height,
                                          3822, 2, 0, &it);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                break;
            }
        }
    }
    return TR_TICK_OK;
}

/* DD2Event.FindArenaHitbox. DD2Event.cs 606-643. */
static void find_arena_hitbox(tr_tick_sim_t *sim);

void tr_dd2_find_arena_hitbox(tr_tick_sim_t *sim)
{
    find_arena_hitbox(sim);
}

static void find_arena_hitbox(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    float min_x;
    float min_y;
    float max_x;
    float max_y;
    float pad;

    if (sim->world.dd2_event_arena_hitboxing_cooldown > 0) {
        sim->world.dd2_event_arena_hitboxing_cooldown--;
        return;
    }
    sim->world.dd2_event_arena_hitboxing_cooldown = 60;
    min_x = FLT_MAX;
    min_y = FLT_MAX;
    max_x = 0.0f;
    max_y = 0.0f;
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        tr_tick_npc_t *other = &sim->npcs[i];
        float tlx;
        float tly;
        float brx;
        float bry;

        if (!other->active)
            continue;
        if (other->type != 549 && other->type != 548)
            continue;
        tlx = other->position.x;
        tly = other->position.y;
        brx = other->position.x + (float)other->width;
        bry = other->position.y + (float)other->height;
        if (min_x > tlx)
            min_x = tlx;
        if (min_y > tly)
            min_y = tly;
        if (max_x < brx)
            max_x = brx;
        if (max_y < bry)
            max_y = bry;
    }
    pad = 16.0f * 50.0f;
    min_x -= pad;
    min_y -= pad;
    max_x += pad;
    max_y += pad;
    sim->world.dd2_event_arena_hitbox.x = tr_f32_to_i32(min_x);
    sim->world.dd2_event_arena_hitbox.y = tr_f32_to_i32(min_y);
    sim->world.dd2_event_arena_hitbox.w = tr_f32_to_i32(max_x - min_x);
    sim->world.dd2_event_arena_hitbox.h = tr_f32_to_i32(max_y - min_y);
}

static int set_npc_bottom_world(tr_tick_npc_t *npc, int32_t tile_x, int32_t tile_y)
{
    float wx;
    float wy;

    /* Point.ToWorldCoordinates(8f, 16f). Utils.cs 1018.
     * Entity.Bottom setter. Entity.cs 133-135. */
    wx = (float)tile_x * 16.0f + 8.0f;
    wy = (float)tile_y * 16.0f + 16.0f;
    npc->position.x = wx - (float)(npc->width / 2);
    npc->position.y = wy - (float)npc->height;
    return TR_TICK_OK;
}

static int spawn_etherian_portals(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t left_x;
    int32_t left_y;
    int32_t right_x;
    int32_t right_y;
    int32_t slot;
    int rc;
    tr_tick_npc_t *spawned;

    /* NPC.cs 31727-31737. */
    check_arena_score(sim, npc, &left_x, &left_y, &right_x, &right_y);
    npc->local_ai[0] = 1.0f;
    left_x += 2;
    right_x -= 2;
    rc = tr_npc_new(sim, left_x, left_y, 549, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                    &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= 200 || slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "NewNPC type 549 slot %d NPC.cs 31731", slot);
    spawned = &sim->npcs[slot];
    set_npc_bottom_world(spawned, left_x, left_y);
    rc = tr_npc_new(sim, right_x, right_y, 549, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                    &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= 200 || slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "NewNPC type 549 slot %d NPC.cs 31733", slot);
    spawned = &sim->npcs[slot];
    set_npc_bottom_world(spawned, right_x, right_y);
    if (sim->world.net_mode != 1)
        find_arena_hitbox(sim);
    return TR_TICK_OK;
}

int tr_npc_ai_style_105(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_105 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_105 has no checkpoint");
    if (!tr_npc_style105_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=105 NPC.cs 31712",
                                (int)npc->type);

    /* NPC.cs 31714-31715. */
    if (npc->alpha == 0) {
        int lrc = tr_light_add_pos(sim, npc->position.x + (float)(npc->width / 2),
                                   npc->position.y + (float)(npc->height / 2), 1.3f, 0.5f, 1.5f);
        if (lrc != TR_TICK_OK)
            return lrc;
    }

    if (npc->ai[1] == 0.0f) {
        /* NPC.cs 31717-31737. */
        if (npc->ai[0] > 0.0f)
            npc->ai[0] -= 1.0f;
        if (npc->ai[0] != 0.0f)
            return TR_TICK_OK;
        npc->ai[0] = 180.0f;
        npc->net_update = 1;
        if (npc->local_ai[0] == 0.0f) {
            rc = spawn_etherian_portals(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->ai[1] == 2.0f)
        return win_scene(sim, npc);
    if (npc->ai[1] != 1.0f)
        return TR_TICK_OK;
    return loss_scene(sim, npc);
}

int tr_npc_find_frame_style105(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 548 has no VanillaFindFrame case. NPC.cs 50557 switch. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style105_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-105 type NPC.cs 50557");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
