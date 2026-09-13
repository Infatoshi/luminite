/* Projectile.FishingCheck and the bobber AI / ItemCheck reel-in that drive it.
 * Oracle: Projectile.cs FishingCheck 15272, GetFishingPondState 15937,
 * FishingCheck_RollDropLevels 15886, FishingCheck_RollItemDrop 15484,
 * FishingCheck_ProbeForQuestFish 15873, FishingCheck_RollEnemySpawns 15450,
 * AI_061_FishingBobber 37913, OnTileCollide 15015, Kill bobber 51702,
 * Player.cs GetFishingConditions 35173, Fishing_GetPowerMultiplier 35211,
 * ItemCheck_CheckFishingBobbers 42903, PickAndConsumeBait 42968,
 * PullBobber 42930, HackHoldStyles 43210, fishing cursor 35571.
 */

#include "terraria/player/fishing.h"

#include "terraria/item/item.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/numeric.h"
#include "terraria/npc/npc.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/npc_defaults.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_PLAYER_BUFFS = 44,
    TR_NPC_SLOTS = 200,
    TR_PROJ_SLOTS = 1000,
    TR_LIQUID_HONEY = 2
};

typedef struct {
    int32_t pole_power;
    int32_t pole_item_type;
    int32_t bait_power;
    int32_t bait_item_type;
    int32_t final_fishing_level;
    const tr_tick_item_t *pole;
    const tr_tick_item_t *bait;
} tr_fishing_conditions_t;

typedef struct {
    tr_fishing_conditions_t player_fishing_conditions;
    int32_t x;
    int32_t y;
    int32_t bobber_type;
    int common;
    int uncommon;
    int rare;
    int veryrare;
    int legendary;
    int crate;
    int in_lava;
    int in_honey;
    int32_t water_tiles_count;
    int32_t water_needed_to_fish;
    float water_quality;
    int32_t chums_in_water;
    int32_t fishing_level;
    int can_fish_in_lava;
    float atmo;
    int32_t quest_fish;
    int32_t height_level;
    int32_t rolled_item_drop;
    int32_t rolled_enemy_spawn;
} tr_fishing_attempt_t;

static int zone_bit(tr_tick_bits_byte_t b, int bit)
{
    return (b.value & (uint8_t)(1u << bit)) != 0;
}

static int cced(const tr_tick_player_t *p)
{
    /* Player.CCed Player.cs 2321. */
    if (!p->frozen && !p->webbed)
        return p->stoned ? 1 : 0;
    return 1;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->liquid || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile WorldGen.cs 51917. noDoors false. */
    const tr_world_t *w;
    uint16_t t;
    uint32_t bits;
    int32_t slope;

    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if (t >= 699)
        return 0;
    if (!sim->world.tile_solid[t] || sim->world.tile_solid_top[t])
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    slope = (int32_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
    if (slope != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static uint8_t tile_liquid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static uint8_t tile_liquid_type(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    return (uint8_t)(w->liquid[tr_tile_id(w, x, y)].flags & 3u);
}

static int32_t next_from_list(tr_tick_sim_t *sim, const int32_t *ids, int32_t n,
                              uint32_t site)
{
    /* Utils.NextFromList / SelectRandom: objs[Next(Length)]. Utils.cs 757, 1441. */
    int32_t i;

    i = tr_rng_next_max(&sim->main_rand, n, site);
    if (i < 0 || i >= n)
        return ids[0];
    return ids[i];
}

static int32_t tile_coords_x(float world_x)
{
    return (int32_t)(world_x / 16.0f);
}

static int32_t tile_coords_y(float world_y)
{
    return (int32_t)(world_y / 16.0f);
}

static int chum_counts_at(const tr_tick_sim_t *sim, int32_t tx, int32_t ty)
{
    int32_t i;
    int32_t n;
    int32_t count;
    float cx;
    float cy;

    /* ChumBucketProjectileHelper.GetChumsInLocation Projectile.cs 15957.
     * Helper dict is not in the tick schema. Reconstruct last-frame counts
     * from type-820 projectiles the way AI_163 AddChumLocation would have
     * recorded them: Center + (0, 16), ai[0] < 10, timeLeft > 60. */
    count = 0;
    n = sim->projectile_count;
    if (n > TR_PROJ_SLOTS)
        n = TR_PROJ_SLOTS;
    for (i = 0; i < n; i++) {
        const tr_tick_projectile_t *p = &sim->projectiles[i];
        if (!p->active || p->type != 820)
            continue;
        if (p->ai[0] >= 10.0f || p->time_left <= 60)
            continue;
        cx = p->position.x + (float)p->width * 0.5f;
        cy = p->position.y + (float)p->height * 0.5f + 16.0f;
        if (tile_coords_x(cx) == tx && tile_coords_y(cy) == ty)
            count++;
    }
    return count;
}

static int try_get_sitting_block(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t tx;
    int32_t ty;
    const tr_world_t *w;
    uint16_t t;
    uint32_t bits;

    /* PlayerSittingHelper.TryGetSittingBlock PlayerSittingHelper.cs 30. */
    if (!p->sitting.is_sitting)
        return 0;
    tx = tile_coords_x(p->position.x + (float)(p->width / 2));
    ty = tile_coords_y(p->position.y + (float)p->height - 2.0f);
    w = &sim->ck->world;
    if (!tile_in_world(w, tx, ty))
        return 0;
    bits = w->state[tr_tile_id(w, tx, ty)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, tx, ty)];
    if (!tr_tile_sets_can_be_sat_on_for_players((int32_t)t))
        return 0;
    return 1;
}

static int find_buff(const tr_tick_player_t *p, int32_t type)
{
    int32_t i;

    /* Player.FindBuffIndex Player.cs 3690. */
    for (i = 0; i < TR_PLAYER_BUFFS; i++) {
        if (p->buff_time[i] >= 1 && p->buff_type[i] == type)
            return i;
    }
    return -1;
}

static int has_item(const tr_tick_player_t *p, int32_t type)
{
    int32_t i;

    for (i = 0; i < 58; i++) {
        if (p->inventory[i].type == type && p->inventory[i].stack > 0)
            return 1;
    }
    return 0;
}

static int any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n;

    n = sim->npc_count;
    if (n > TR_NPC_SLOTS)
        n = TR_NPC_SLOTS;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}

static const tr_tick_item_t *fishing_get_bait(const tr_tick_player_t *p)
{
    int32_t i;

    /* Player.Fishing_GetBait Player.cs 35251. */
    for (i = 54; i < 58; i++) {
        if (p->inventory[i].stack > 0 && p->inventory[i].bait > 0)
            return &p->inventory[i];
    }
    for (i = 0; i < 50; i++) {
        if (p->inventory[i].stack > 0 && p->inventory[i].bait > 0)
            return &p->inventory[i];
    }
    return NULL;
}

static const tr_tick_item_t *fishing_get_pole(const tr_tick_player_t *p)
{
    const tr_tick_item_t *pole;
    int32_t i;

    /* Player.Fishing_GetBestFishingPole Player.cs 35275. */
    if (p->selected_item < 0 || p->selected_item >= TR_PLAYER_INVENTORY)
        return &p->inventory[0];
    pole = &p->inventory[p->selected_item];
    if (pole->fishing_pole != 0)
        return pole;
    for (i = 0; i < 58; i++) {
        if (p->inventory[i].fishing_pole > pole->fishing_pole)
            pole = &p->inventory[i];
    }
    return pole;
}

static int fishing_get_power_multiplier(tr_tick_sim_t *sim, float *out)
{
    float num;

    /* Player.Fishing_GetPowerMultiplier Player.cs 35211. */
    num = 1.0f;
    if (sim->world.raining)
        num *= 1.2f;
    /* Main.cloudBGAlpha is not in the tick schema. Dedicated restore leaves 0. */
    if (sim->world.day_time && (sim->world.time < 5400.0 || sim->world.time > 48600.0))
        num *= 1.3f;
    if (sim->world.day_time && sim->world.time > 16200.0 && sim->world.time < 37800.0)
        num *= 0.8f;
    if (!sim->world.day_time && sim->world.time > 6480.0 && sim->world.time < 25920.0)
        num *= 0.8f;
    if (sim->world.moon_phase == 0)
        num *= 1.1f;
    if (sim->world.moon_phase == 1 || sim->world.moon_phase == 7)
        num *= 1.05f;
    if (sim->world.moon_phase == 3 || sim->world.moon_phase == 5)
        num *= 0.95f;
    if (sim->world.moon_phase == 4)
        num *= 0.9f;
    if (sim->world.blood_moon)
        num *= 1.1f;
    *out = num;
    return TR_TICK_OK;
}

static int get_fishing_conditions(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                  tr_fishing_conditions_t *out)
{
    int32_t num;
    int32_t num2;
    float mult;
    int rc;

    /* Player.GetFishingConditions Player.cs 35173. */
    memset(out, 0, sizeof(*out));
    out->pole = fishing_get_pole(p);
    out->bait = fishing_get_bait(p);
    out->pole_power = out->pole ? out->pole->fishing_pole : 0;
    out->pole_item_type = out->pole ? out->pole->type : 0;
    out->bait_power = out->bait ? out->bait->bait : 0;
    out->bait_item_type = out->bait ? out->bait->type : 0;
    if (out->bait_item_type == 2673)
        return TR_TICK_OK;
    if (out->bait_power == 0 || out->pole_power == 0)
        return TR_TICK_OK;
    num = 0;
    if (find_buff(p, 25) != -1)
        num += 5;
    if (p->can_float_in_water && p->wet)
        num += 5;
    /* Player.cs 35199. tML: TryGetSittingBlock && details.IsAToilet. */
    if (try_get_sitting_block(sim, p) && p->sitting.details.is_a_toilet)
        num += 5;
    num2 = out->bait_power + out->pole_power + p->fishing_skill + num;
    rc = fishing_get_power_multiplier(sim, &mult);
    if (rc != TR_TICK_OK)
        return rc;
    out->final_fishing_level = (int32_t)((float)num2 * mult);
    return TR_TICK_OK;
}

static void get_fishing_pond_width(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                   int32_t *min_x, int32_t *max_x)
{
    /* Projectile.GetFishingPondWidth Projectile.cs 15965. */
    *min_x = x;
    *max_x = x;
    while (*min_x > 10 && tile_liquid(sim, *min_x, y) > 0
           && !solid_tile(sim, *min_x, y))
        (*min_x)--;
    while (*max_x < sim->world.max_tiles_x - 10
           && tile_liquid(sim, *max_x, y) > 0
           && !solid_tile(sim, *max_x, y))
        (*max_x)++;
}

static int get_fishing_pond_state(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                  tr_fishing_attempt_t *fisher)
{
    int32_t min_x;
    int32_t max_x;
    int32_t i;
    int32_t n;

    /* Projectile.GetFishingPondState Projectile.cs 15937. */
    fisher->in_lava = 0;
    fisher->in_honey = 0;
    fisher->water_tiles_count = 0;
    fisher->chums_in_water = 0;
    get_fishing_pond_width(sim, x, y, &min_x, &max_x);
    for (i = min_x; i <= max_x; i++) {
        n = y;
        while (tile_liquid(sim, i, n) > 0 && !solid_tile(sim, i, n)
               && n < sim->world.max_tiles_y - 10) {
            fisher->water_tiles_count++;
            n++;
            if (tile_liquid_type(sim, i, n) == (uint8_t)TR_LIQUID_LAVA)
                fisher->in_lava = 1;
            else if (tile_liquid_type(sim, i, n) == (uint8_t)TR_LIQUID_HONEY)
                fisher->in_honey = 1;
            /* Projectile.cs 15955-15957. */
            fisher->chums_in_water += chum_counts_at(sim, i, n);
        }
    }
    if (fisher->in_honey)
        fisher->water_tiles_count = (int32_t)((double)fisher->water_tiles_count * 1.5);
    return TR_TICK_OK;
}

static int set_fishing_info(tr_tick_sim_t *sim, tr_tick_player_t *pl, const char *s)
{
    return tr_tick_sim_intern(sim, s, (int32_t)strlen(s), &pl->displayed_fishing_info);
}

static int32_t cs_round_even(double x)
{
    /* System.Math.Round MidpointRounding.ToEven. */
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

static int roll_drop_levels(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                            tr_fishing_attempt_t *fisher)
{
    int32_t fishing_level;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;

    /* Projectile.FishingCheck_RollDropLevels Projectile.cs 15886. */
    fishing_level = fisher->fishing_level;
    if (fishing_level == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED RollDropLevels fishingLevel 0 Projectile.cs:15888");
    num = 150 / fishing_level;
    num2 = 150 * 2 / fishing_level;
    num3 = 150 * 7 / fishing_level;
    num4 = 150 * 15 / fishing_level;
    num5 = 150 * 30 / fishing_level;
    num6 = 10;
    if (pl->crate_potion)
        num6 += 15;
    if (num < 2)
        num = 2;
    if (num2 < 3)
        num2 = 3;
    if (num3 < 4)
        num3 = 4;
    if (num4 < 5)
        num4 = 5;
    if (num5 < 6)
        num5 = 6;
    fisher->common = 0;
    fisher->uncommon = 0;
    fisher->rare = 0;
    fisher->veryrare = 0;
    fisher->legendary = 0;
    fisher->crate = 0;
    if (tr_rng_next_max(&sim->main_rand, num, 15918u) == 0)
        fisher->common = 1;
    if (tr_rng_next_max(&sim->main_rand, num2, 15921u) == 0)
        fisher->uncommon = 1;
    if (tr_rng_next_max(&sim->main_rand, num3, 15924u) == 0)
        fisher->rare = 1;
    if (tr_rng_next_max(&sim->main_rand, num4, 15927u) == 0)
        fisher->veryrare = 1;
    if (tr_rng_next_max(&sim->main_rand, num5, 15930u) == 0)
        fisher->legendary = 1;
    if (tr_rng_next_max(&sim->main_rand, 100, 15933u) < num6)
        fisher->crate = 1;
    return TR_TICK_OK;
}

static int probe_quest_fish(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                            tr_fishing_attempt_t *fisher)
{
    int32_t q;

    /* Projectile.FishingCheck_ProbeForQuestFish Projectile.cs 15873. */
    q = sim->world.angler_quest;
    if (q < 0 || q >= 41)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED anglerQuest index Projectile.cs:15875");
    fisher->quest_fish = sim->world.angler_quest_item_net_ids[q];
    if (has_item(pl, fisher->quest_fish))
        fisher->quest_fish = -1;
    if (!any_npcs(sim, 369))
        fisher->quest_fish = -1;
    if (sim->world.angler_quest_finished)
        fisher->quest_fish = -1;
    return TR_TICK_OK;
}

static int roll_enemy_spawns(tr_tick_sim_t *sim, tr_fishing_attempt_t *fisher)
{
    int32_t max_value;
    static const int32_t hard_ids[] = { 620, 621, 586, 587 };
    static const int32_t pre_ids[] = { 586, 587 };

    /* Projectile.FishingCheck_RollEnemySpawns Projectile.cs 15450. */
    if (fisher->in_lava || fisher->in_honey || !sim->world.blood_moon
        || sim->world.day_time)
        return TR_TICK_OK;
    max_value = 6;
    if (fisher->player_fishing_conditions.pole_item_type == 4325)
        max_value = 3;
    if (tr_rng_next_max(&sim->main_rand, max_value, 15459u) != 0)
        return TR_TICK_OK;
    if (!sim->world.npc_unlocked_slime_red_spawn
        && tr_rng_next_max(&sim->main_rand, 5, 15462u) == 0) {
        fisher->rolled_enemy_spawn = 682;
    } else if (sim->world.hard_mode) {
        fisher->rolled_enemy_spawn = next_from_list(sim, hard_ids, 4, 15466u);
        if (tr_rng_next_max(&sim->main_rand, 10, 15473u) == 0)
            fisher->rolled_enemy_spawn = 618;
    } else {
        fisher->rolled_enemy_spawn = next_from_list(sim, pre_ids, 2, 15477u);
    }
    return TR_TICK_OK;
}

static int roll_item_drop(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                          tr_fishing_attempt_t *fisher)
{
    int flag;
    int flag2;
    int flag3;
    int flag4;
    int flag5;
    int flag6;
    int hard_mode;
    static const int32_t lava_hm[] = { 4819, 4820, 4872, 2331 };
    static const int32_t lava_pre[] = { 4819, 4820, 4872 };

    /* Projectile.FishingCheck_RollItemDrop Projectile.cs 15484. */
    flag = zone_bit(pl->zone1, 1);
    flag2 = zone_bit(pl->zone1, 6);
    flag3 = zone_bit(pl->zone1, 4);
    flag4 = zone_bit(pl->zone1, 5);
    flag5 = zone_bit(pl->zone1, 0);
    if (!sim->world.npc_downed_boss3)
        flag5 = 0;
    if (sim->world.not_the_bees_world && !sim->world.remix_world) {
        if (tr_rng_next_max(&sim->main_rand, 2, 15494u) == 0)
            flag3 = 0;
    }
    if (sim->world.remix_world && fisher->height_level == 0) {
        flag = 0;
        flag2 = 0;
    } else if (flag && flag2) {
        if (tr_rng_next_max(&sim->main_rand, 2, 15502u) == 0)
            flag2 = 0;
        else
            flag = 0;
    }
    if (fisher->rolled_enemy_spawn > 0)
        return TR_TICK_OK;
    if (fisher->in_lava) {
        /* Projectile.cs 15511-15539. */
        if (fisher->can_fish_in_lava) {
            if (fisher->crate && tr_rng_next_max(&sim->main_rand, 6, 15513u) == 0)
                fisher->rolled_item_drop = sim->world.hard_mode ? 4878 : 4877;
            else if (fisher->legendary && sim->world.hard_mode
                     && tr_rng_next_max(&sim->main_rand, 3, 15516u) == 0)
                fisher->rolled_item_drop = next_from_list(sim, lava_hm, 4, 15517u);
            else if (fisher->legendary && !sim->world.hard_mode
                     && tr_rng_next_max(&sim->main_rand, 3, 15524u) == 0)
                fisher->rolled_item_drop = next_from_list(sim, lava_pre, 3, 15525u);
            else if (fisher->veryrare)
                fisher->rolled_item_drop = 2312;
            else if (fisher->rare)
                fisher->rolled_item_drop = 2315;
        }
        return TR_TICK_OK;
    }
    if (fisher->in_honey) {
        /* Projectile.cs 15542-15548. */
        if (fisher->rare
            || (fisher->uncommon && tr_rng_next_max(&sim->main_rand, 2, 15543u) == 0))
            fisher->rolled_item_drop = 2314;
        else if (fisher->uncommon && fisher->quest_fish == 2451)
            fisher->rolled_item_drop = 2451;
        return TR_TICK_OK;
    }
    if (tr_rng_next_max(&sim->main_rand, 50, 15551u) > fisher->fishing_level
        && tr_rng_next_max(&sim->main_rand, 50, 15551u) > fisher->fishing_level
        && fisher->water_tiles_count < fisher->water_needed_to_fish) {
        fisher->rolled_item_drop = tr_rng_next_range(&sim->main_rand, 2337, 2340, 15552u);
        if (tr_rng_next_max(&sim->main_rand, 8, 15553u) == 0)
            fisher->rolled_item_drop = 5275;
        return TR_TICK_OK;
    }
    if (fisher->crate) {
        hard_mode = sim->world.hard_mode ? 1 : 0;
        if (fisher->rare && flag5)
            fisher->rolled_item_drop = hard_mode ? 3984 : 3205;
        else if (fisher->rare && (zone_bit(pl->zone3, 5)
                                  || (sim->world.remix_world && fisher->height_level == 1
                                      && (double)fisher->y >= sim->world.rock_layer
                                      && tr_rng_next_max(&sim->main_rand, 2, 15563u) == 0)))
            fisher->rolled_item_drop = hard_mode ? 5003 : 5002;
        else if (fisher->rare && flag)
            fisher->rolled_item_drop = hard_mode ? 3982 : 3203;
        else if (fisher->rare && flag2)
            fisher->rolled_item_drop = hard_mode ? 3983 : 3204;
        else if (fisher->rare && zone_bit(pl->zone1, 2))
            fisher->rolled_item_drop = hard_mode ? 3986 : 3207;
        else if (fisher->rare && flag3)
            fisher->rolled_item_drop = hard_mode ? 3987 : 3208;
        else if (fisher->rare && zone_bit(pl->zone1, 5))
            fisher->rolled_item_drop = hard_mode ? 4406 : 4405;
        else if (fisher->rare && zone_bit(pl->zone2, 5))
            fisher->rolled_item_drop = hard_mode ? 4408 : 4407;
        else if (fisher->rare && fisher->height_level == 0)
            fisher->rolled_item_drop = hard_mode ? 3985 : 3206;
        else if (fisher->veryrare || fisher->legendary)
            fisher->rolled_item_drop = hard_mode ? 3981 : 2336;
        else if (fisher->uncommon)
            fisher->rolled_item_drop = hard_mode ? 3980 : 2335;
        else
            fisher->rolled_item_drop = hard_mode ? 3979 : 2334;
        return TR_TICK_OK;
    }
    if (!sim->world.npc_combat_book_was_used && sim->world.blood_moon
        && fisher->legendary) {
        if (tr_rng_next_max(&sim->main_rand, 3, 15589u) == 0) {
            fisher->rolled_item_drop = 4382;
            return TR_TICK_OK;
        }
    }
    if (sim->world.blood_moon && fisher->legendary) {
        if (tr_rng_next_max(&sim->main_rand, 2, 15594u) == 0) {
            fisher->rolled_item_drop = 5240;
            return TR_TICK_OK;
        }
    }
    if (fisher->legendary && tr_rng_next_max(&sim->main_rand, 5, 15599u) == 0) {
        fisher->rolled_item_drop = 2423;
        return TR_TICK_OK;
    }
    if (fisher->legendary && tr_rng_next_max(&sim->main_rand, 5, 15604u) == 0) {
        fisher->rolled_item_drop = 3225;
        return TR_TICK_OK;
    }
    if (fisher->legendary && tr_rng_next_max(&sim->main_rand, 10, 15609u) == 0) {
        fisher->rolled_item_drop = 2420;
        return TR_TICK_OK;
    }
    if (!fisher->legendary && !fisher->veryrare && fisher->uncommon
        && tr_rng_next_max(&sim->main_rand, 5, 15614u) == 0) {
        fisher->rolled_item_drop = 3196;
        return TR_TICK_OK;
    }
    flag6 = zone_bit(pl->zone2, 5);
    if (flag5) {
        flag6 = 0;
        if (fisher->rolled_item_drop == 0 && fisher->veryrare
            && tr_rng_next_max(&sim->main_rand, 7, 15622u) == 0)
            fisher->rolled_item_drop = 3000;
    } else {
        if (flag) {
            /* Projectile.cs 15626-15640. */
            if (fisher->legendary && sim->world.hard_mode
                && zone_bit(pl->zone1, 5) && fisher->height_level == 3
                && tr_rng_next_max(&sim->main_rand, 3, 15627u) != 0)
                fisher->rolled_item_drop = 2429;
            else if (fisher->legendary && sim->world.hard_mode
                     && tr_rng_next_max(&sim->main_rand, 2, 15629u) == 0)
                fisher->rolled_item_drop = 3210;
            else if (fisher->rare)
                fisher->rolled_item_drop = 2330;
            else if (fisher->uncommon && fisher->quest_fish == 2454)
                fisher->rolled_item_drop = 2454;
            else if (fisher->uncommon && fisher->quest_fish == 2485)
                fisher->rolled_item_drop = 2485;
            else if (fisher->uncommon && fisher->quest_fish == 2457)
                fisher->rolled_item_drop = 2457;
            else if (fisher->uncommon)
                fisher->rolled_item_drop = 2318;
        } else if (flag2) {
            /* Projectile.cs 15642-15654. */
            if (fisher->legendary && sim->world.hard_mode
                && zone_bit(pl->zone1, 5) && fisher->height_level == 3
                && tr_rng_next_max(&sim->main_rand, 3, 15643u) != 0)
                fisher->rolled_item_drop = 2429;
            else if (fisher->legendary && sim->world.hard_mode
                     && tr_rng_next_max(&sim->main_rand, 2, 15645u) == 0)
                fisher->rolled_item_drop = 3211;
            else if (fisher->uncommon && fisher->quest_fish == 2477)
                fisher->rolled_item_drop = 2477;
            else if (fisher->uncommon && fisher->quest_fish == 2463)
                fisher->rolled_item_drop = 2463;
            else if (fisher->uncommon)
                fisher->rolled_item_drop = 2319;
            else if (fisher->common)
                fisher->rolled_item_drop = 2305;
        } else if (zone_bit(pl->zone1, 2)) {
            /* Projectile.cs 15656-15695. */
            if (flag6 && tr_rng_next_max(&sim->main_rand, 2, 15657u) == 0) {
                if (fisher->uncommon && fisher->quest_fish == 4393)
                    fisher->rolled_item_drop = 4393;
                else if (fisher->uncommon && fisher->quest_fish == 4394)
                    fisher->rolled_item_drop = 4394;
                else if (fisher->uncommon)
                    fisher->rolled_item_drop = 4410;
                else if (tr_rng_next_max(&sim->main_rand, 3, 15664u) == 0)
                    fisher->rolled_item_drop = 4402;
                else
                    fisher->rolled_item_drop = 4401;
            } else if (fisher->legendary && sim->world.hard_mode
                       && zone_bit(pl->zone1, 5) && fisher->height_level == 3
                       && tr_rng_next_max(&sim->main_rand, 3, 15669u) != 0) {
                fisher->rolled_item_drop = 2429;
            } else if (fisher->legendary && sim->world.hard_mode
                       && tr_rng_next_max(&sim->main_rand, 2, 15672u) == 0) {
                fisher->rolled_item_drop = 3209;
            } else if (fisher->legendary && sim->world.hard_mode
                       && tr_rng_next_max(&sim->main_rand, 3, 15675u) != 0) {
                fisher->rolled_item_drop = 5274;
            } else if (fisher->height_level > 1 && fisher->veryrare) {
                fisher->rolled_item_drop = 2317;
            } else if (fisher->height_level > 1 && fisher->uncommon
                       && fisher->quest_fish == 2465) {
                fisher->rolled_item_drop = 2465;
            } else if (fisher->height_level < 2 && fisher->uncommon
                       && fisher->quest_fish == 2468) {
                fisher->rolled_item_drop = 2468;
            } else if (fisher->rare) {
                fisher->rolled_item_drop = 2310;
            } else if (fisher->uncommon && fisher->quest_fish == 2471) {
                fisher->rolled_item_drop = 2471;
            } else if (fisher->uncommon) {
                fisher->rolled_item_drop = 2307;
            }
        }
        if (fisher->rolled_item_drop == 0 && zone_bit(pl->zone2, 6)
            && fisher->uncommon && fisher->quest_fish == 2475)
            fisher->rolled_item_drop = 2475;
        if (flag4 && flag3) {
            if (tr_rng_next_max(&sim->main_rand, 2, 15701u) == 0)
                flag4 = 0;
        }
        if (fisher->rolled_item_drop == 0 && flag4) {
            /* Projectile.cs 15704-15720. */
            if (fisher->height_level < 2 && fisher->uncommon
                && fisher->quest_fish == 2467)
                fisher->rolled_item_drop = 2467;
            else if (fisher->height_level == 1 && fisher->uncommon
                     && fisher->quest_fish == 2470)
                fisher->rolled_item_drop = 2470;
            else if (fisher->height_level >= 2 && fisher->uncommon
                     && fisher->quest_fish == 2484)
                fisher->rolled_item_drop = 2484;
            else if (fisher->height_level > 1 && fisher->uncommon
                     && fisher->quest_fish == 2466)
                fisher->rolled_item_drop = 2466;
            else if ((fisher->common && tr_rng_next_max(&sim->main_rand, 12, 15713u) == 0)
                     || (fisher->uncommon
                         && tr_rng_next_max(&sim->main_rand, 6, 15713u) == 0))
                fisher->rolled_item_drop = 3197;
            else if (fisher->uncommon)
                fisher->rolled_item_drop = 2306;
            else if (fisher->common)
                fisher->rolled_item_drop = 2299;
            else if (fisher->height_level > 1
                     && tr_rng_next_max(&sim->main_rand, 3, 15719u) == 0)
                fisher->rolled_item_drop = 2309;
        }
        if (fisher->rolled_item_drop == 0 && flag3) {
            /* Projectile.cs 15723-15737. */
            if (fisher->height_level == 1 && fisher->uncommon
                && fisher->quest_fish == 2452)
                fisher->rolled_item_drop = 2452;
            else if (fisher->height_level == 1 && fisher->uncommon
                     && fisher->quest_fish == 2483)
                fisher->rolled_item_drop = 2483;
            else if (fisher->height_level == 1 && fisher->uncommon
                     && fisher->quest_fish == 2488)
                fisher->rolled_item_drop = 2488;
            else if (fisher->height_level >= 1 && fisher->uncommon
                     && fisher->quest_fish == 2486)
                fisher->rolled_item_drop = 2486;
            else if (fisher->height_level > 1 && fisher->uncommon)
                fisher->rolled_item_drop = 2311;
            else if (fisher->uncommon)
                fisher->rolled_item_drop = 2313;
            else if (fisher->common)
                fisher->rolled_item_drop = 2302;
        }
    }
    if (fisher->rolled_item_drop == 0) {
        if ((sim->world.remix_world && fisher->height_level == 1
             && (double)fisher->y >= sim->world.rock_layer
             && tr_rng_next_max(&sim->main_rand, 3, 15742u) == 0)
            || (fisher->height_level <= 1
                && (fisher->x < 380
                    || fisher->x > sim->world.max_tiles_x - 380)
                && fisher->water_tiles_count > 1000)) {
            /* Projectile.cs 15742-15762. */
            if (fisher->veryrare && tr_rng_next_max(&sim->main_rand, 2, 15743u) == 0)
                fisher->rolled_item_drop = 2341;
            else if (fisher->veryrare)
                fisher->rolled_item_drop = 2342;
            else if (fisher->rare && tr_rng_next_max(&sim->main_rand, 5, 15747u) == 0)
                fisher->rolled_item_drop = 2438;
            else if (fisher->rare && tr_rng_next_max(&sim->main_rand, 3, 15749u) == 0)
                fisher->rolled_item_drop = 2332;
            else if (fisher->uncommon && fisher->quest_fish == 2480)
                fisher->rolled_item_drop = 2480;
            else if (fisher->uncommon && fisher->quest_fish == 2481)
                fisher->rolled_item_drop = 2481;
            else if (fisher->uncommon)
                fisher->rolled_item_drop = 2316;
            else if (fisher->common && tr_rng_next_max(&sim->main_rand, 2, 15757u) == 0)
                fisher->rolled_item_drop = 2301;
            else if (fisher->common)
                fisher->rolled_item_drop = 2300;
            else
                fisher->rolled_item_drop = 2297;
        } else if (flag6) {
            /* Projectile.cs 15764-15774. */
            if (fisher->uncommon && fisher->quest_fish == 4393)
                fisher->rolled_item_drop = 4393;
            else if (fisher->uncommon && fisher->quest_fish == 4394)
                fisher->rolled_item_drop = 4394;
            else if (fisher->uncommon)
                fisher->rolled_item_drop = 4410;
            else if (tr_rng_next_max(&sim->main_rand, 3, 15771u) == 0)
                fisher->rolled_item_drop = 4402;
            else
                fisher->rolled_item_drop = 4401;
        }
    }
    if (fisher->rolled_item_drop != 0)
        return TR_TICK_OK;
    /* Forest surface / generic height table. Projectile.cs 15781-15870. */
    if (fisher->height_level < 2 && fisher->uncommon && fisher->quest_fish == 2461)
        fisher->rolled_item_drop = 2461;
    else if (fisher->height_level == 0 && fisher->uncommon && fisher->quest_fish == 2453)
        fisher->rolled_item_drop = 2453;
    else if (fisher->height_level == 0 && fisher->uncommon && fisher->quest_fish == 2473)
        fisher->rolled_item_drop = 2473;
    else if (fisher->height_level == 0 && fisher->uncommon && fisher->quest_fish == 2476)
        fisher->rolled_item_drop = 2476;
    else if (fisher->height_level < 2 && fisher->uncommon && fisher->quest_fish == 2458)
        fisher->rolled_item_drop = 2458;
    else if (fisher->height_level < 2 && fisher->uncommon && fisher->quest_fish == 2459)
        fisher->rolled_item_drop = 2459;
    else if (fisher->height_level == 0 && fisher->uncommon)
        fisher->rolled_item_drop = 2304;
    else if (fisher->height_level > 0 && fisher->height_level < 3
             && fisher->uncommon && fisher->quest_fish == 2455)
        fisher->rolled_item_drop = 2455;
    else if (fisher->height_level == 1 && fisher->uncommon && fisher->quest_fish == 2479)
        fisher->rolled_item_drop = 2479;
    else if (fisher->height_level == 1 && fisher->uncommon && fisher->quest_fish == 2456)
        fisher->rolled_item_drop = 2456;
    else if (fisher->height_level == 1 && fisher->uncommon && fisher->quest_fish == 2474)
        fisher->rolled_item_drop = 2474;
    else if (fisher->height_level > 1 && fisher->rare
             && tr_rng_next_max(&sim->main_rand, 5, 15814u) == 0) {
        if (sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 2, 15815u) == 0)
            fisher->rolled_item_drop = 2437;
        else
            fisher->rolled_item_drop = 2436;
    } else if (fisher->height_level > 1 && fisher->legendary
               && tr_rng_next_max(&sim->main_rand, 3, 15820u) != 0) {
        fisher->rolled_item_drop = 2308;
    } else if (fisher->height_level > 1 && fisher->veryrare
               && tr_rng_next_max(&sim->main_rand, 2, 15823u) == 0) {
        fisher->rolled_item_drop = 2320;
    } else if (fisher->height_level > 1 && fisher->rare) {
        fisher->rolled_item_drop = 2321;
    } else if (fisher->height_level > 1 && fisher->uncommon && fisher->quest_fish == 2478)
        fisher->rolled_item_drop = 2478;
    else if (fisher->height_level > 1 && fisher->uncommon && fisher->quest_fish == 2450)
        fisher->rolled_item_drop = 2450;
    else if (fisher->height_level > 1 && fisher->uncommon && fisher->quest_fish == 2464)
        fisher->rolled_item_drop = 2464;
    else if (fisher->height_level > 1 && fisher->uncommon && fisher->quest_fish == 2469)
        fisher->rolled_item_drop = 2469;
    else if (fisher->height_level > 2 && fisher->uncommon && fisher->quest_fish == 2462)
        fisher->rolled_item_drop = 2462;
    else if (fisher->height_level > 2 && fisher->uncommon && fisher->quest_fish == 2482)
        fisher->rolled_item_drop = 2482;
    else if (fisher->height_level > 2 && fisher->uncommon && fisher->quest_fish == 2472)
        fisher->rolled_item_drop = 2472;
    else if (fisher->height_level > 2 && fisher->uncommon && fisher->quest_fish == 2460)
        fisher->rolled_item_drop = 2460;
    else if (fisher->height_level > 1 && fisher->uncommon
             && tr_rng_next_max(&sim->main_rand, 4, 15853u) != 0) {
        fisher->rolled_item_drop = 2303;
    } else if (fisher->height_level > 1
               && (fisher->uncommon || fisher->common
                   || tr_rng_next_max(&sim->main_rand, 4, 15856u) == 0)) {
        if (tr_rng_next_max(&sim->main_rand, 4, 15857u) == 0)
            fisher->rolled_item_drop = 2303;
        else
            fisher->rolled_item_drop = 2309;
    } else if (fisher->uncommon && fisher->quest_fish == 2487) {
        fisher->rolled_item_drop = 2487;
    } else if (fisher->water_tiles_count > 1000 && fisher->common) {
        fisher->rolled_item_drop = 2298;
    } else {
        fisher->rolled_item_drop = 2290;
    }
    return TR_TICK_OK;
}

int tr_player_fishing_check(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    tr_fishing_attempt_t fisher;
    tr_fishing_conditions_t cond;
    float center_x;
    float center_y;
    float num;
    int32_t num2;
    int rc;
    int flag;
    char buf[96];
    int32_t rounded;

    /* Projectile.FishingCheck Projectile.cs 15272. */
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "FishingCheck owner %d Projectile.cs:15274",
                                (int)proj->owner);
    pl = &sim->players[proj->owner];
    center_x = proj->position.x + (float)proj->width * 0.5f;
    center_y = proj->position.y + (float)proj->height * 0.5f;
    if (pl->wet && !(center_y >= pl->position.y + (float)pl->height * 0.5f))
        return TR_TICK_OK;
    memset(&fisher, 0, sizeof(fisher));
    fisher.x = (int32_t)(center_x / 16.0f);
    fisher.y = (int32_t)(center_y / 16.0f);
    fisher.bobber_type = proj->type;
    rc = get_fishing_pond_state(sim, fisher.x, fisher.y, &fisher);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.not_the_bees_world
        && tr_rng_next_max(&sim->main_rand, 2, 15282u) == 0)
        fisher.in_honey = 0;
    if (fisher.water_tiles_count < 75) {
        return set_fishing_info(sim, pl, "Not Enough Water!");
    }
    rc = get_fishing_conditions(sim, pl, &cond);
    if (rc != TR_TICK_OK)
        return rc;
    fisher.player_fishing_conditions = cond;
    if (cond.bait_item_type == 2673) {
        rc = set_fishing_info(sim, pl, "Warning!");
        if (rc != TR_TICK_OK)
            return rc;
        if ((fisher.x < 380 || fisher.x > sim->world.max_tiles_x - 380)
            && fisher.water_tiles_count > 1000 && !any_npcs(sim, 370)) {
            proj->ai[1] = (float)tr_rng_next_range(&sim->main_rand, -180, -60, 15296u)
                - 100.0f;
            proj->local_ai[1] = 1.0f;
            proj->net_update = 1;
        }
        return TR_TICK_OK;
    }
    fisher.fishing_level = cond.final_fishing_level;
    if (fisher.fishing_level == 0)
        return TR_TICK_OK;
    fisher.can_fish_in_lava = 0;
    if (tr_item_sets_can_fish_in_lava(cond.pole_item_type)
        || tr_item_sets_is_lava_bait(cond.bait_item_type)
        || pl->acc_lava_fishing)
        fisher.can_fish_in_lava = 1;
    if (fisher.chums_in_water > 0)
        fisher.fishing_level += 11;
    if (fisher.chums_in_water > 1)
        fisher.fishing_level += 6;
    if (fisher.chums_in_water > 2)
        fisher.fishing_level += 3;
    {
        int n = snprintf(buf, sizeof(buf), "%d Fishing Power",
                         (int)fisher.fishing_level);
        if (n < 0 || n >= (int)sizeof(buf))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "FishingPower format Projectile.cs:15317");
        rc = set_fishing_info(sim, pl, buf);
        if (rc != TR_TICK_OK)
            return rc;
    }
    fisher.water_needed_to_fish = 300;
    num = (float)sim->world.max_tiles_x / 4200.0f;
    num *= num;
    fisher.atmo = (float)((double)(proj->position.y / 16.0f
                                   - (60.0f + 10.0f * num))
                          / (sim->world.world_surface / 6.0));
    if ((double)fisher.atmo < 0.25)
        fisher.atmo = 0.25f;
    if (fisher.atmo > 1.0f)
        fisher.atmo = 1.0f;
    fisher.water_needed_to_fish = (int32_t)((float)fisher.water_needed_to_fish
                                            * fisher.atmo);
    fisher.water_quality = (float)fisher.water_tiles_count
        / (float)fisher.water_needed_to_fish;
    if (fisher.water_quality < 1.0f)
        fisher.fishing_level = (int32_t)((float)fisher.fishing_level
                                         * fisher.water_quality);
    fisher.water_quality = 1.0f - fisher.water_quality;
    if (fisher.water_tiles_count < fisher.water_needed_to_fish) {
        rounded = cs_round_even((double)(fisher.water_quality * 100.0f));
        {
            int n = snprintf(buf, sizeof(buf), "%d (%d%%) Fishing Power",
                             (int)fisher.fishing_level, (int)(0 - rounded));
            if (n < 0 || n >= (int)sizeof(buf))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "FullFishingPower format Projectile.cs:15335");
            rc = set_fishing_info(sim, pl, buf);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (pl->luck < 0.0f) {
        if ((float)tr_rng_next_double(&sim->main_rand, 15338u) < 0.0f - pl->luck)
            fisher.fishing_level = (int32_t)((double)fisher.fishing_level
                * (0.9 - (double)(float)tr_rng_next_double(&sim->main_rand, 15339u) * 0.3));
    } else if ((float)tr_rng_next_double(&sim->main_rand, 15341u) < pl->luck) {
        fisher.fishing_level = (int32_t)((double)fisher.fishing_level
            * (1.1 + (double)(float)tr_rng_next_double(&sim->main_rand, 15342u) * 0.3));
    }
    num2 = (fisher.fishing_level + 75) / 2;
    if (tr_rng_next_max(&sim->main_rand, 100, 15346u) > num2)
        return TR_TICK_OK;
    fisher.height_level = 0;
    if (sim->world.remix_world) {
        /* Projectile.cs 15350-15363. */
        if ((double)fisher.y < sim->world.world_surface * 0.5)
            fisher.height_level = 0;
        else if ((double)fisher.y < sim->world.world_surface)
            fisher.height_level = 1;
        else if ((double)fisher.y < sim->world.rock_layer)
            fisher.height_level = 3;
        else if (fisher.y < sim->world.max_tiles_y - 300)
            fisher.height_level = 2;
        else
            fisher.height_level = 4;
        if (fisher.height_level == 2 && tr_rng_next_max(&sim->main_rand, 2, 15362u) == 0)
            fisher.height_level = 1;
    } else if ((double)fisher.y < sim->world.world_surface * 0.5) {
        fisher.height_level = 0;
    } else if ((double)fisher.y < sim->world.world_surface) {
        fisher.height_level = 1;
    } else if ((double)fisher.y < sim->world.rock_layer) {
        fisher.height_level = 2;
    } else if (fisher.y < sim->world.max_tiles_y - 300) {
        fisher.height_level = 3;
    } else {
        fisher.height_level = 4;
    }
    rc = roll_drop_levels(sim, pl, &fisher);
    if (rc != TR_TICK_OK)
        return rc;
    rc = probe_quest_fish(sim, pl, &fisher);
    if (rc != TR_TICK_OK)
        return rc;
    rc = roll_enemy_spawns(sim, &fisher);
    if (rc != TR_TICK_OK)
        return rc;
    rc = roll_item_drop(sim, pl, &fisher);
    if (rc != TR_TICK_OK)
        return rc;
    flag = 0;
    /* PlayerLoader.CatchFish is a no-op without mods. sonar.Text stays null.
     * PopupText is schema-skipped; FindNextItemTextSlot sees all inactive
     * slots after restore and returns 0. Projectile.cs 15394-15410. */
    if (fisher.rolled_item_drop > 0) {
        if (pl->sonar_potion && sim->world.net_mode != 2 && sim->world.show_item_text)
            proj->local_ai[2] = 1.0f;
        num = (float)fisher.fishing_level;
        proj->ai[1] = (float)tr_rng_next_range(&sim->main_rand, -240, -90, 15414u)
            - num;
        proj->local_ai[1] = (float)fisher.rolled_item_drop;
        proj->net_update = 1;
        flag = 1;
    }
    if (fisher.rolled_enemy_spawn > 0) {
        /* Projectile.cs 15420-15428. */
        if (pl->sonar_potion && sim->world.net_mode != 2 && sim->world.show_item_text)
            proj->local_ai[2] = 1.0f;
        num = (float)fisher.fishing_level;
        proj->ai[1] = (float)tr_rng_next_range(&sim->main_rand, -240, -90, 15425u)
            - num;
        proj->local_ai[1] = (float)(-fisher.rolled_enemy_spawn);
        proj->net_update = 1;
        flag = 1;
    }
    if (!flag && fisher.in_lava) {
        /* Projectile.cs 15431-15443. */
        int32_t num5 = 0;
        if (tr_item_sets_is_lava_bait(cond.bait_item_type))
            num5++;
        if (tr_item_sets_can_fish_in_lava(cond.pole_item_type))
            num5++;
        if (pl->acc_lava_fishing)
            num5++;
        if (num5 >= 2)
            proj->local_ai[1] += 240.0f;
    }
    return TR_TICK_OK;
}

static float bobber_water_line(const tr_tick_projectile_t *proj,
                               const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Projectile.AI_061_FishingBobber_GetWaterLine Projectile.cs 38080. */
    float result;
    uint8_t liq;

    result = proj->position.y + (float)proj->height;
    liq = tile_liquid(sim, x, y - 1);
    if (liq > 0) {
        result = (float)(y * 16);
        result -= (float)((int)liq / 16);
        return result;
    }
    liq = tile_liquid(sim, x, y);
    if (liq > 0) {
        result = (float)((y + 1) * 16);
        result -= (float)((int)liq / 16);
        return result;
    }
    liq = tile_liquid(sim, x, y + 1);
    if (liq > 0) {
        result = (float)((y + 2) * 16);
        result -= (float)((int)liq / 16);
    }
    return result;
}

int tr_player_fishing_bobber_on_tile_collide(tr_tick_sim_t *sim,
                                             tr_tick_projectile_t *proj,
                                             tr_tick_vec2_t last_velocity)
{
    /* Projectile.cs 15015-15020. Owned by ai_style_061.c. */
    return tr_projectile_ai_style_061_on_tile_collide(sim, proj, last_velocity);
}

static int give_item_to_player(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               tr_tick_player_t *the_player, int32_t item_type)
{
    tr_tick_item_t item;
    int32_t final_level;
    int32_t min_value;
    int32_t num;
    int32_t stack;
    int rc;
    int32_t slot;
    tr_fishing_conditions_t cond;

    /* Projectile.AI_061_FishingBobber_GiveItemToPlayer Projectile.cs 38122. */
    memset(&item, 0, sizeof(item));
    rc = tr_item_set_defaults(&item, item_type);
    if (rc != TR_TICK_OK)
        return rc;
    /* SetDefaults netMode 0 writes Main.myPlayer. Item.cs 48332-48335.
     * The dump table is the netMode 1/2 255 value. */
    item.player_index_the_item_is_reserved_for = sim->world.my_player;
    if (item_type == 3196) {
        rc = get_fishing_conditions(sim, the_player, &cond);
        if (rc != TR_TICK_OK)
            return rc;
        final_level = cond.final_fishing_level;
        min_value = (final_level / 20 + 3) / 2;
        num = (final_level / 10 + 6) / 2;
        if (tr_rng_next_max(&sim->main_rand, 50, 38130u) < final_level)
            num++;
        if (tr_rng_next_max(&sim->main_rand, 100, 38133u) < final_level)
            num++;
        if (tr_rng_next_max(&sim->main_rand, 150, 38136u) < final_level)
            num++;
        if (tr_rng_next_max(&sim->main_rand, 200, 38139u) < final_level)
            num++;
        stack = tr_rng_next_range(&sim->main_rand, min_value, num + 1, 38142u);
        item.stack = stack;
    }
    if (item_type == 3197) {
        rc = get_fishing_conditions(sim, the_player, &cond);
        if (rc != TR_TICK_OK)
            return rc;
        final_level = cond.final_fishing_level;
        min_value = (final_level / 4 + 15) / 2;
        num = (final_level / 2 + 40) / 2;
        if (tr_rng_next_max(&sim->main_rand, 50, 38150u) < final_level)
            num += 6;
        if (tr_rng_next_max(&sim->main_rand, 100, 38153u) < final_level)
            num += 6;
        if (tr_rng_next_max(&sim->main_rand, 150, 38156u) < final_level)
            num += 6;
        if (tr_rng_next_max(&sim->main_rand, 200, 38159u) < final_level)
            num += 6;
        stack = tr_rng_next_range(&sim->main_rand, min_value, num + 1, 38162u);
        item.stack = stack;
    }
    item.new_and_shiny = 1;
    rc = tr_player_get_item(sim, proj->owner, &item);
    if (rc != TR_TICK_OK)
        return rc;
    if (item.stack > 0) {
        rc = tr_item_new_item(sim, (int32_t)proj->position.x, (int32_t)proj->position.y,
                              proj->width, proj->height, item_type, item.stack, 0,
                              &slot);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        /* C# GetItem stores the same Item object in inventory, then this
         * else writes Center onto it. Projectile.cs 38177-38180. PopupText
         * is presentation. */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t i;

        for (i = 0; i < 58; i++) {
            tr_tick_item_t *inv = &the_player->inventory[i];
            if (inv->type != item_type || !inv->new_and_shiny)
                continue;
            inv->position.x = cx - (float)(inv->width / 2);
            inv->position.y = cy - (float)(inv->height / 2);
            inv->active = 1;
            break;
        }
    }
    return TR_TICK_OK;
}

int tr_player_fishing_bobber_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    /* Projectile.Kill bobber arm Projectile.cs 51702-51715.
     * PopupText is schema-skipped. ClearSonarText / custom sonar slot writes
     * are presentation under dedicated-server restore. */
    if (proj->local_ai[2] >= 1.0f) {
        /* Projectile.cs 51705-51710. popupText[slot].sonar / active culled. */
    }
    if (proj->ai[1] > 0.0f) {
        if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "GiveItemToPlayer owner %d Projectile.cs:51712",
                                    (int)proj->owner);
        rc = give_item_to_player(sim, proj, &sim->players[proj->owner],
                                 (int32_t)proj->ai[1]);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->ai[1] = 0.0f;
    return TR_TICK_OK;
}

static int reduce_remaining_chums_in_pool(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t x;
    int32_t num;
    int32_t min_x;
    int32_t max_x;
    int32_t i;
    int32_t n;
    int32_t j;
    int32_t k;
    int32_t nlist;
    int32_t nout;
    int32_t chum_who[TR_PROJ_SLOTS];
    int32_t chum_tx[TR_PROJ_SLOTS];
    int32_t chum_ty[TR_PROJ_SLOTS];
    int32_t out_who[TR_PROJ_SLOTS];
    float cx;
    float cy;
    int32_t px;
    int32_t py;

    /* Projectile.ReduceRemainingChumsInPool Projectile.cs 37869. */
    cx = proj->position.x + (float)proj->width * 0.5f;
    cy = proj->position.y + (float)proj->height * 0.5f;
    x = (int32_t)(cx / 16.0f);
    num = (int32_t)(cy / 16.0f);
    nlist = 0;
    n = sim->projectile_count;
    if (n > TR_PROJ_SLOTS)
        n = TR_PROJ_SLOTS;
    for (i = 0; i < n; i++) {
        tr_tick_projectile_t *p = &sim->projectiles[i];
        if (!p->active || p->owner != sim->world.my_player || p->time_left <= 60
            || p->type != 820)
            continue;
        cx = p->position.x + (float)p->width * 0.5f;
        cy = p->position.y + (float)p->height * 0.5f + 16.0f;
        chum_who[nlist] = i;
        chum_tx[nlist] = tile_coords_x(cx);
        chum_ty[nlist] = tile_coords_y(cy);
        nlist++;
    }
    if (nlist == 0)
        return TR_TICK_OK;
    get_fishing_pond_width(sim, x, num, &min_x, &max_x);
    nout = 0;
    for (j = min_x; j <= max_x; j++) {
        int32_t num2 = num;
        while (tile_liquid(sim, j, num2) > 0 && !solid_tile(sim, j, num2)
               && num2 < sim->world.max_tiles_y - 10) {
            num2++;
            px = j;
            py = num2;
            for (k = nlist - 1; k >= 0; k--) {
                if (chum_tx[k] == px && chum_ty[k] == py) {
                    out_who[nout++] = chum_who[k];
                    chum_who[k] = chum_who[nlist - 1];
                    chum_tx[k] = chum_tx[nlist - 1];
                    chum_ty[k] = chum_ty[nlist - 1];
                    nlist--;
                }
            }
            if (nlist == 0)
                break;
        }
        if (nlist == 0)
            break;
    }
    for (k = 0; k < nout; k++) {
        tr_tick_projectile_t *obj = &sim->projectiles[out_who[k]];
        obj->ai[0] += 1.0f;
        obj->net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_player_fishing_bobber_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *player;
    int flag;
    int flag2;
    int flag3;
    int rc;
    float cx;
    float cy;
    float num5;
    float num6;
    float dist;
    int32_t num7;
    int32_t num8;
    float num10;
    int32_t final_level;
    tr_fishing_conditions_t cond;

    /* Projectile.AI_061_FishingBobber Projectile.cs 37913. */
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_061 owner %d Projectile.cs:37915",
                                (int)proj->owner);
    player = &sim->players[proj->owner];
    flag = (proj->type >= 986 && proj->type <= 993) ? 1 : 0;
    proj->time_left = 60;
    flag2 = 0;
    if (player->selected_item < 0 || player->selected_item >= TR_PLAYER_INVENTORY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "selectedItem out of range Projectile.cs:37919");
    if (player->inventory[player->selected_item].fishing_pole == 0
        || cced(player) || player->no_items)
        flag2 = 1;
    else if (player->inventory[player->selected_item].shoot != proj->type && !flag)
        flag2 = 1;
    else if (player->pulley)
        flag2 = 1;
    else if (player->dead)
        flag2 = 1;
    if (flag2) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if (proj->ai[1] > 0.0f && proj->local_ai[1] != 0.0f) {
        proj->local_ai[1] = 0.0f;
        if (!proj->lava_wet && !proj->honey_wet) {
            /* AI_061_FishingBobber_DoASplash: Dust + PlaySound. Dust.NewDust
             * screen-culls before RNG; SoundEngine is skipped under dedServ. */
        }
    }
    if (proj->ai[0] >= 1.0f) {
        if (proj->ai[0] == 2.0f) {
            proj->ai[0] += 1.0f;
            /* PlaySound Item17 skipped under Main.dedServ. */
            if (!proj->lava_wet && !proj->honey_wet) {
                /* DoASplash presentation. */
            }
        }
        if (proj->local_ai[0] < 100.0f)
            proj->local_ai[0] += 1.0f;
        if (proj->frame_counter == 0) {
            proj->frame_counter = 1;
            rc = reduce_remaining_chums_in_pool(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->tile_collide = 0;
        {
            int num = 10;
            float vx;
            float vy;
            float n4;
            cx = proj->position.x + (float)proj->width * 0.5f;
            cy = proj->position.y + (float)proj->height * 0.5f;
            vx = player->position.x + (float)(player->width / 2) - cx;
            vy = player->position.y + (float)(player->height / 2) - cy;
            n4 = (float)sqrt((double)(vx * vx + vy * vy));
            if (n4 > 3000.0f) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                return TR_TICK_OK;
            }
            n4 = 15.9f / n4;
            vx *= n4;
            vy *= n4;
            proj->velocity.x = (proj->velocity.x * (float)(num - 1) + vx) / (float)num;
            proj->velocity.y = (proj->velocity.y * (float)(num - 1) + vy) / (float)num;
            proj->rotation = (float)atan2((double)proj->velocity.y,
                                          (double)proj->velocity.x)
                + 1.57f;
            if (sim->world.my_player == proj->owner) {
                int32_t ax = tr_f32_to_i32(proj->position.x);
                int32_t ay = tr_f32_to_i32(proj->position.y);
                int32_t bx = tr_f32_to_i32(player->position.x);
                int32_t by = tr_f32_to_i32(player->position.y);
                if (ax < bx + player->width && bx < ax + proj->width
                    && ay < by + player->height && by < ay + proj->height) {
                    rc = tr_projectile_kill(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        return TR_TICK_OK;
    }
    flag3 = 0;
    cx = proj->position.x + (float)proj->width * 0.5f;
    cy = proj->position.y + (float)proj->height * 0.5f;
    num5 = player->position.x + (float)(player->width / 2) - cx;
    num6 = player->position.y + (float)(player->height / 2) - cy;
    proj->rotation = (float)atan2((double)num6, (double)num5) + 1.57f;
    dist = (float)sqrt((double)(num5 * num5 + num6 * num6));
    if (dist > 900.0f)
        proj->ai[0] = 1.0f;
    if (proj->wet) {
        if (proj->shimmer_wet) {
            /* Projectile.cs 37985-37992. PlaySound skipped under dedServ. */
            if (sim->world.my_player == proj->owner) {
                rc = tr_player_add_buff(sim, player, 353, 60, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (proj->local_ai[2] == 0.0f)
                proj->local_ai[2] = 1.0f;
        }
        proj->rotation = 0.0f;
        proj->velocity.x *= 0.9f;
        if (proj->velocity.y > 0.0f)
            proj->velocity.y *= 0.5f;
        num7 = (int32_t)(cx / 16.0f);
        num8 = (int32_t)(cy / 16.0f);
        num10 = bobber_water_line(proj, sim, num7, num8);
        if (cy > num10) {
            proj->velocity.y -= 0.1f;
            if (proj->velocity.y < -8.0f)
                proj->velocity.y = -8.0f;
            if (cy + proj->velocity.y < num10)
                proj->velocity.y = num10 - cy;
        } else {
            proj->velocity.y = num10 - cy;
        }
        if ((double)proj->velocity.y >= -0.01 && (double)proj->velocity.y <= 0.01)
            flag3 = 1;
    } else {
        if (proj->velocity.y == 0.0f)
            proj->velocity.x *= 0.95f;
        proj->velocity.x *= 0.98f;
        proj->velocity.y += 0.2f;
        if (proj->velocity.y > 15.9f)
            proj->velocity.y = 15.9f;
    }
    if (sim->world.my_player == proj->owner) {
        rc = get_fishing_conditions(sim, player, &cond);
        if (rc != TR_TICK_OK)
            return rc;
        if (cond.bait_item_type == 2673) {
            rc = set_fishing_info(sim, player, "Warning!");
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->ai[1] != 0.0f)
        flag3 = 1;
    if (!flag3)
        return TR_TICK_OK;
    if (proj->ai[1] == 0.0f && sim->world.my_player == proj->owner) {
        rc = get_fishing_conditions(sim, player, &cond);
        if (rc != TR_TICK_OK)
            return rc;
        final_level = cond.final_fishing_level;
        if (tr_rng_next_max(&sim->main_rand, 300, 38049u) < final_level)
            proj->local_ai[1] += (float)tr_rng_next_range(&sim->main_rand, 1, 3, 38050u);
        proj->local_ai[1] += (float)(final_level / 30);
        proj->local_ai[1] += (float)tr_rng_next_range(&sim->main_rand, 1, 3, 38053u);
        if (tr_rng_next_max(&sim->main_rand, 60, 38054u) == 0)
            proj->local_ai[1] += 60.0f;
        if (proj->local_ai[1] > 660.0f) {
            proj->local_ai[1] = 0.0f;
            rc = tr_player_fishing_check(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->ai[1] < 0.0f) {
        if (proj->velocity.y == 0.0f
            || (proj->honey_wet && fabsf(proj->velocity.y) <= 0.01f)) {
            proj->velocity.y = (float)tr_rng_next_range(&sim->main_rand, 100, 500, 38064u)
                * 0.015f;
            proj->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 38065u)
                * 0.015f;
            proj->wet = 0;
            proj->lava_wet = 0;
            proj->honey_wet = 0;
        }
        proj->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 1, 5, 38071u);
        if (proj->ai[1] >= 0.0f) {
            proj->ai[1] = 0.0f;
            proj->local_ai[1] = 0.0f;
            proj->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

static int lady_bug_killed(tr_tick_sim_t *sim, tr_tick_player_t *p, int gold)
{
    tr_tick_player_t *me;
    float vx;
    float vy;
    float len;
    double num2;
    int32_t num3;
    int32_t range = 400;

    /* NPC.LadyBugKilled NPC.cs 65969. */
    sim->world.lady_bug_rain_boost += (double)sim->world.npc_lady_bug_rain_time;
    if (sim->world.lady_bug_rain_boost
        > (double)sim->world.npc_maximum_amount_of_times_lady_bug_rain_can_stack)
        sim->world.lady_bug_rain_boost =
            (double)sim->world.npc_maximum_amount_of_times_lady_bug_rain_can_stack;
    if (sim->world.my_player < 0 || sim->world.my_player >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_OK;
    me = &sim->players[sim->world.my_player];
    if (!me->active || me->dead)
        return TR_TICK_OK;
    vx = (p->position.x + (float)p->width * 0.5f)
        - (me->position.x + (float)me->width * 0.5f);
    vy = (p->position.y + (float)p->height * 0.5f)
        - (me->position.y + (float)me->height * 0.5f);
    len = (float)sqrt((double)(vx * vx + vy * vy));
    if (len < (float)range) {
        if (len < 100.0f) {
            vx = 0.0f;
            vy = 0.0f;
            len = 0.0f;
        }
        num2 = 1.0 - (double)len / (double)range;
        num3 = (int32_t)((double)sim->world.npc_lady_bug_bad_luck_time * num2);
        if (gold)
            num3 *= 2;
        if ((double)num3 < me->lady_bug_luck_time_left) {
            me->lady_bug_luck_time_left = (double)num3;
            me->luck_needs_sync = 1;
        }
    }
    return TR_TICK_OK;
}

static int pick_and_consume_bait(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 tr_tick_projectile_t *bobber, int *pull,
                                 int32_t *bait_type)
{
    int32_t num;
    int32_t i;
    tr_tick_item_t *item;
    int flag;
    float num2;

    /* Player.ItemCheck_CheckFishingBobber_PickAndConsumeBait Player.cs 42968. */
    *pull = 0;
    *bait_type = 0;
    num = -1;
    for (i = 54; i < 58; i++) {
        if (p->inventory[i].stack > 0 && p->inventory[i].bait > 0) {
            num = i;
            break;
        }
    }
    if (num == -1) {
        for (i = 0; i < 50; i++) {
            if (p->inventory[i].stack > 0 && p->inventory[i].bait > 0) {
                num = i;
                break;
            }
        }
    }
    if (num <= -1)
        return TR_TICK_OK;
    item = &p->inventory[num];
    flag = 0;
    num2 = 1.0f + (float)item->bait / 6.0f;
    if (num2 < 1.0f)
        num2 = 1.0f;
    if (p->acc_tackle_box)
        num2 += 1.0f;
    if ((float)tr_rng_next_double(&sim->main_rand, 43001u) * num2 < 1.0f)
        flag = 1;
    if (bobber->local_ai[1] == -1.0f)
        flag = 1;
    if (bobber->local_ai[1] > 0.0f) {
        int32_t drop = (int32_t)bobber->local_ai[1];
        if (drop <= 0 || (uint32_t)drop >= (uint32_t)TR_ITEM_DEFAULTS_COUNT)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED consume-bait drop %d Player.cs:43008",
                                    (int)drop);
        if (tr_item_defaults_rare((uint32_t)drop) < 0)
            flag = 0;
    }
    *bait_type = item->type;
    if (*bait_type == 2895)
        flag = (tr_rng_next_max(&sim->main_rand, 20, 43016u) == 0) ? 1 : 0;
    if (*bait_type == 2673)
        flag = 1;
    if (flag) {
        if (item->type == 4361 || item->type == 4362) {
            int rc2;

            rc2 = lady_bug_killed(sim, p, item->type == 4362);
            if (rc2 != TR_TICK_OK)
                return rc2;
        }
        item->stack--;
        if (item->stack <= 0) {
            int src = tr_item_set_defaults(item, 0);
            if (src != TR_TICK_OK)
                return src;
        }
    }
    *pull = 1;
    return TR_TICK_OK;
}

static int pull_bobber(tr_tick_sim_t *sim, tr_tick_player_t *p,
                       tr_tick_projectile_t *bobber, int32_t bait_type)
{
    /* Player.ItemCheck_CheckFishingBobber_PullBobber Player.cs 42930. */
    if (bait_type == 2673) {
        int rc;

        /* Player.cs 42932-42938. netMode 2 SendData 61 culled. */
        if (sim->world.net_mode != 1) {
            rc = tr_npc_spawn_on_player(sim, p->who_am_i, 370);
            if (rc != TR_TICK_OK)
                return rc;
        }
        bobber->ai[0] = 2.0f;
        bobber->net_update = 1;
        return TR_TICK_OK;
    }
    if (bobber->local_ai[1] < 0.0f) {
        int32_t point_x;
        int32_t point_y;
        int32_t npc_type;
        int32_t slot;
        int rc;

        /* Player.cs 42940-42956. netMode 1 SendData culled. */
        point_x = (int32_t)bobber->position.x;
        point_y = (int32_t)bobber->position.y;
        npc_type = (int32_t)(0.0f - bobber->local_ai[1]);
        if (npc_type == 618)
            point_y += 64;
        if (sim->world.net_mode != 1) {
            if (npc_type == 682)
                sim->world.npc_unlocked_slime_red_spawn = 1;
            rc = tr_npc_new(sim, point_x, point_y, npc_type, 0, 0.0f, 0.0f, 0.0f,
                            0.0f, 255, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            /* NewNPC SetDefaults uses 1x classic ScaleStats. npc_new.c
             * apply_live_scale infers 0x when the world has no sample
             * enemy; restore dump 1x so fished NPCs match. NPC.cs 65256. */
            if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP
                && slot < sim->npc_count) {
                tr_tick_npc_t *n = &sim->npcs[slot];
                int32_t dump_dmg = (int32_t)tr_npc_defaults_damage(npc_type);
                if (n->damage == 0 && dump_dmg > 0) {
                    n->damage = dump_dmg;
                    n->def_damage = dump_dmg;
                    n->life_max = (int32_t)tr_npc_defaults_lifeMax(npc_type);
                    n->life = n->life_max;
                    n->value = tr_npc_defaults_value(npc_type);
                    n->knock_back_resist =
                        tr_npc_defaults_knockBackResist(npc_type);
                }
            }
            bobber->ai[0] = 2.0f;
        }
        bobber->net_update = 1;
        return TR_TICK_OK;
    }
    if (tr_rng_next_max(&sim->main_rand, 7, 42958u) == 0 && !p->acc_fishing_line)
        bobber->ai[0] = 2.0f;
    else
        bobber->ai[1] = bobber->local_ai[1];
    bobber->net_update = 1;
    return TR_TICK_OK;
}

int tr_player_fishing_item_check_bobbers(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                         int can_use, int *out)
{
    int32_t i;
    int32_t n;
    int rc;
    int pull;
    int32_t bait_type;

    /* Player.ItemCheck_CheckFishingBobbers Player.cs 42903. */
    n = sim->projectile_count;
    if (n > TR_PROJ_SLOTS)
        n = TR_PROJ_SLOTS;
    for (i = 0; i < n; i++) {
        tr_tick_projectile_t *projectile = &sim->projectiles[i];
        if (!projectile->active || projectile->owner != p->who_am_i
            || !projectile->bobber)
            continue;
        can_use = 0;
        if (p->who_am_i != sim->world.my_player || projectile->ai[0] != 0.0f)
            continue;
        projectile->ai[0] = 1.0f;
        {
            float num = -10.0f;
            if (projectile->wet && projectile->velocity.y > num)
                projectile->velocity.y = num;
        }
        projectile->net_update2 = 1;
        if (projectile->ai[1] < 0.0f && projectile->local_ai[1] != 0.0f) {
            rc = pick_and_consume_bait(sim, p, projectile, &pull, &bait_type);
            if (rc != TR_TICK_OK)
                return rc;
            if (pull) {
                rc = pull_bobber(sim, p, projectile, bait_type);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    *out = can_use;
    return TR_TICK_OK;
}

int tr_player_fishing_hack_hold_styles(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       tr_tick_item_t *sitem)
{
    int32_t i;
    int32_t n;

    /* Player.ItemCheck_HackHoldStyles Player.cs 43210. */
    if (sitem->fishing_pole > 0) {
        sitem->hold_style = 0;
        if (p->item_time == 0 && p->item_animation == 0) {
            n = sim->projectile_count;
            if (n > TR_PROJ_SLOTS)
                n = TR_PROJ_SLOTS;
            for (i = 0; i < n; i++) {
                if (sim->projectiles[i].active
                    && sim->projectiles[i].owner == p->who_am_i
                    && sim->projectiles[i].bobber)
                    sitem->hold_style = 1;
            }
        }
    }
    if (!tr_item_sets_is_akite(sitem->type))
        return TR_TICK_OK;
    /* Player.cs 43222-43234. netMode 0 ChangeDir runs. */
    sitem->hold_style = 0;
    if (p->item_time != 0 || p->item_animation != 0)
        return TR_TICK_OK;
    n = sim->projectile_count;
    if (n > TR_PROJ_SLOTS)
        n = TR_PROJ_SLOTS;
    for (i = 0; i < n; i++) {
        if (sim->projectiles[i].active
            && sim->projectiles[i].owner == p->who_am_i
            && sim->projectiles[i].type == sitem->shoot) {
            float dx;

            sitem->hold_style = 1;
            dx = (sim->projectiles[i].position.x
                  + (float)sim->projectiles[i].width * 0.5f)
                - (p->position.x + (float)p->width * 0.5f);
            /* Player.ChangeDir Player.cs 23248. pulleyDir != 2 arm. */
            if (!p->pulley || p->pulley_dir != 2)
                p->direction = (dx < 0.0f) ? -1 : 1;
        }
    }
    return TR_TICK_OK;
}

int tr_player_fishing_cursor_icon(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  const tr_tick_item_t *item)
{
    const tr_tick_item_t *bait;

    /* Player.ItemCheck_Inner fishing cursor Player.cs 35571. */
    (void)sim;
    if (!p->cursor_item_icon_enabled && item->stack > 0 && item->fishing_pole > 0) {
        bait = fishing_get_bait(p);
        if (bait) {
            p->cursor_item_icon_enabled = 1;
            p->cursor_item_icon_id = bait->type;
            p->cursor_item_icon_push = 6;
        }
    }
    return TR_TICK_OK;
}

int tr_player_fishing_apply_hold_style(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_item_t *sitem,
                                       float mount_offset)
{
    /* ItemCheck_ApplyHoldStyle_Inner holdStyle 1 under Main.dedServ.
     * Player.cs 41503-41662. */
    if (sitem->hold_style != 1 || p->pulley)
        return TR_TICK_OK;
    if (!sim->world.ded_serv)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyHoldStyle client Player.cs:41507");
    p->item_location.x = p->position.x + (float)p->width * 0.5f
        + 20.0f * (float)p->direction;
    p->item_location.y = p->position.y + 24.0f + mount_offset;
    if (sitem->fishing_pole > 0)
        p->item_location.y += 4.0f;
    p->item_rotation = 0.0f;
    if (p->grav_dir == -1.0f) {
        p->item_rotation = 0.0f - p->item_rotation;
        p->item_location.y = p->position.y + (float)p->height
            + (p->position.y - p->item_location.y) + mount_offset;
    }
    return TR_TICK_OK;
}
