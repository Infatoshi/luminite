/* Town NPC arrival inside WorldGen.UpdateWorld / Main.UpdateTime.
 * Oracle: WorldGen.TrySpawningTownNPC 55294, SpawnTownNPC 1559,
 * StartRoomCheck 2111, RoomNeeds 1774, ScoreRoom 1945,
 * CheckSpecialTownNPCSpawningConditions 1375, Main.UpdateTime_SpawnTownNPCs
 * 56862. Dedicated-server: NewText is presentation and is skipped. */

#include "world_update_priv.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/tile_sets.h"

#include <math.h>
#include <stdlib.h>

enum {
    TR_TOWN_NPC_S_WIDTH = 1920, /* NPC.cs 159 */
    TR_TOWN_NPC_S_HEIGHT = 1080, /* NPC.cs 160 */
    TR_TOWN_NPC_SAFE_X = 62, /* NPC.cs 163 (int)((sWidth/16)*0.52) */
    TR_TOWN_NPC_SAFE_Y = 35, /* NPC.cs 164 */
    TR_TOWN_NPC_COUNT = 688,
    TR_TOWN_GUIDE = 22
};

static const int32_t k_counts_as_chair[] = { 15, 79, 89, 102, 487, 497 };
static const int32_t k_counts_as_table[] = {
    14, 18, 87, 88, 90, 101, 354, 355, 464, 469, 487
};
static const int32_t k_counts_as_torch[] = {
    4, 33, 34, 35, 42, 49, 93, 95, 98, 100, 149, 173, 174, 270, 271, 316, 317,
    318, 92, 372, 646, 405, 592, 572, 581, 660
};
static const int32_t k_counts_as_door[] = {
    10, 11, 19, 387, 386, 388, 389, 436, 435, 438, 427, 439, 437
};

static int town_any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name) return NULL;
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

static tr_ck_value_t *town_manager(tr_tick_sim_t *sim)
{
    if (!sim || !sim->ck) return NULL;
    return ck_named(&sim->ck->bin_section[0], "WorldGen.TownManager");
}

static int has_room_quick(tr_tick_sim_t *sim, int32_t npc_id)
{
    tr_ck_value_t *tm = town_manager(sim);
    tr_ck_value_t *arr;
    tr_ck_value_t *item;
    if (!tm || tm->kind != TR_CK_KIND_OBJECT) return 0;
    arr = obj_field(tm, "_hasRoom");
    if (!arr || arr->kind != TR_CK_KIND_ARRAY) return 0;
    if (npc_id < 0 || npc_id >= arr->n) return 0;
    item = &arr->u.seq.items[npc_id];
    if (item->kind != TR_CK_KIND_BOOL) return 0;
    return item->b ? 1 : 0;
}

static int has_room(tr_tick_sim_t *sim, int32_t npc_id, int32_t *out_x, int32_t *out_y)
{
    tr_ck_value_t *tm;
    tr_ck_value_t *list;
    int32_t i;
    *out_x = 0;
    *out_y = 0;
    if (!has_room_quick(sim, npc_id)) return 0;
    tm = town_manager(sim);
    list = obj_field(tm, "_roomLocationPairs");
    if (!list || (list->kind != TR_CK_KIND_LIST && list->kind != TR_CK_KIND_ARRAY))
        return 0;
    for (i = 0; i < list->n; i++) {
        tr_ck_value_t *tup = &list->u.seq.items[i];
        tr_ck_value_t *idv;
        tr_ck_value_t *pt;
        int32_t id;
        if (tup->kind != TR_CK_KIND_TUPLE2) continue;
        if (tup->n < 2 || !tup->u.seq.items) continue;
        idv = &tup->u.seq.items[0];
        pt = &tup->u.seq.items[1];
        if (idv->kind == TR_CK_KIND_I32) id = idv->u.i32;
        else if (idv->kind == TR_CK_KIND_I64) id = (int32_t)idv->u.i64;
        else continue;
        if (id != npc_id) continue;
        if (pt->kind == TR_CK_KIND_POINT) {
            *out_x = pt->u.point.x;
            *out_y = pt->u.point.y;
            return 1;
        }
        return 0;
    }
    return 0;
}

static int occupants_at(tr_tick_sim_t *sim, int32_t x, int32_t y,
                        int32_t *out, int32_t cap, int32_t *n_out)
{
    tr_ck_value_t *tm = town_manager(sim);
    tr_ck_value_t *list;
    int32_t i;
    int32_t n = 0;
    *n_out = 0;
    if (!tm || tm->kind != TR_CK_KIND_OBJECT) return TR_TICK_OK;
    list = obj_field(tm, "_roomLocationPairs");
    if (!list) return TR_TICK_OK;
    if (list->kind != TR_CK_KIND_LIST && list->kind != TR_CK_KIND_ARRAY)
        return TR_TICK_OK;
    for (i = 0; i < list->n; i++) {
        tr_ck_value_t *tup = &list->u.seq.items[i];
        tr_ck_value_t *idv;
        tr_ck_value_t *pt;
        int32_t id, px, py;
        if (tup->kind != TR_CK_KIND_TUPLE2) continue;
        if (tup->n < 2 || !tup->u.seq.items) continue;
        idv = &tup->u.seq.items[0];
        pt = &tup->u.seq.items[1];
        if (idv->kind == TR_CK_KIND_I32) id = idv->u.i32;
        else if (idv->kind == TR_CK_KIND_I64) id = (int32_t)idv->u.i64;
        else continue;
        if (pt->kind != TR_CK_KIND_POINT) continue;
        px = pt->u.point.x;
        py = pt->u.point.y;
        if (px == x && py == y) {
            if (n >= cap)
                return WU_UNIMP(sim, 1299, "TownManager occupants overflow");
            out[n++] = id;
        }
    }
    *n_out = n;
    return TR_TICK_OK;
}

static int wall_house(const tr_tick_sim_t *sim, uint16_t wall)
{
    if (wall >= 348) return 0;
    return sim->world.wall_house[wall] != 0;
}

static void housing_tested_bounds(const tr_tick_sim_t *sim, int32_t *sx,
                                  int32_t *ex, int32_t *sy, int32_t *ey);

static int check_special(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPCLoader.CheckConditions is a no-op without mods. WorldGen.cs 1377. */
    if (type == 160) {
        /* Truffle, WorldGen.cs 1380-1398: a surface room needs
         * unlockedTruffleSpawn; then at least SceneMetrics.MushroomTileThreshold
         * (100, SceneMetrics.cs 24) mushroom tiles in the tested bounds. */
        int32_t sx, ex, sy, ey, i, j, num = 0;
        const tr_world_t *w = wu_wc(sim);
        if (!sim->world.npc_unlocked_truffle_spawn
            && (double)sim->world.world_gen_room_y2 > sim->world.world_surface)
            return 0;
        housing_tested_bounds(sim, &sx, &ex, &sy, &ey);
        for (i = sx + 1; i < ex; i++) {
            for (j = sy + 2; j < ey + 2; j++) {
                uint16_t t;
                if (!wu_active(w, i, j))
                    continue;
                t = wu_type(w, i, j);
                if (t == 70 || t == 71 || t == 72 || t == 528)
                    num++;
            }
        }
        return num >= 100;
    }
    return 1;
}

static int last_max_y(const tr_tick_sim_t *sim)
{
    int32_t y = sim->world.world_gen_last_max_tiles_y;
    if (y <= 0) y = sim->world.max_tiles_y;
    return y;
}

static int is_open_door_anchor(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t num;
    if (!wu_active(w, x, y) || wu_type(w, x, y) != 11) return 0;
    num = wu_frame_x(w, x, y) % 72;
    if (num >= 18) return num >= 54;
    return 1;
}

static int in_room(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t k;
    int32_t n = sim->world.world_gen_num_room_tiles;
    if (n > 750) n = 750;
    for (k = 0; k < n; k++) {
        if (sim->world.world_gen_room_x[k] == x
            && sim->world.world_gen_room_y[k] == y)
            return 1;
    }
    return 0;
}

static int is_ceiling(const tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    int32_t k;
    int32_t n = sim->world.world_gen_room_ceilings_count;
    if (n > 750) n = 750;
    for (k = 0; k < n; k++) {
        if (sim->world.world_gen_room_ceiling_x[k] == i) {
            if (sim->world.world_gen_room_ceiling_y[k] == j) return 1;
            return 0;
        }
    }
    return 0;
}

static void check_room(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t i, j, k, l, m;
    int32_t nrt;
    int32_t max_rt;
    uint16_t type;
    int flag;
    int flag2;
    int flag3;
    int32_t fx;

    if (!sim->world.world_gen_can_spawn) return;
    if (x < 10 || y < 10 || x >= sim->world.max_tiles_x - 10
        || y >= last_max_y(sim) - 10) {
        sim->world.world_gen_room_check_failure_reason = 1; /* TooCloseToWorldEdge */
        sim->world.world_gen_can_spawn = 0;
        return;
    }
    nrt = sim->world.world_gen_num_room_tiles;
    if (nrt > 750) nrt = 750;
    for (i = 0; i < nrt; i++) {
        if (sim->world.world_gen_room_x[i] == x
            && sim->world.world_gen_room_y[i] == y)
            return;
    }
    if (nrt >= 750) {
        sim->world.world_gen_room_check_failure_reason = 2; /* RoomIsTooBig */
        sim->world.world_gen_can_spawn = 0;
        return;
    }
    sim->world.world_gen_room_x[nrt] = x;
    sim->world.world_gen_room_y[nrt] = y;
    flag = 0;
    for (j = 0; j < sim->world.world_gen_room_ceilings_count && j < 750; j++) {
        if (sim->world.world_gen_room_ceiling_x[j] == x) {
            flag = 1;
            if (sim->world.world_gen_room_ceiling_y[j] > y)
                sim->world.world_gen_room_ceiling_y[j] = y;
            break;
        }
    }
    if (!flag) {
        int32_t c = sim->world.world_gen_room_ceilings_count;
        if (c < 750) {
            sim->world.world_gen_room_ceiling_x[c] = x;
            sim->world.world_gen_room_ceiling_y[c] = y;
            sim->world.world_gen_room_ceilings_count = c + 1;
        }
    }
    nrt++;
    sim->world.world_gen_num_room_tiles = nrt;
    max_rt = sim->world.world_gen_max_room_tiles;
    if (max_rt <= 0) max_rt = 750;
    if (nrt >= max_rt) {
        sim->world.world_gen_room_check_failure_reason = 2;
        sim->world.world_gen_can_spawn = 0;
        return;
    }
    if (wu_nactive(w, x, y)) {
        type = wu_type(w, x, y);
        if (type < 699)
            sim->world.world_gen_house_tile[type] = 1;
        fx = wu_frame_x(w, x, y);
        if (wu_solid(sim, type)
            || (type == 11 && (fx == 0 || fx == 54 || fx == 72 || fx == 126))
            || type == 389
            || (type == 386 && ((fx < 36 && wu_frame_y(w, x, y) == 18)
                                || (fx >= 36 && wu_frame_y(w, x, y) == 0))))
            return;
        /* TileLoader.CloseDoorID is -1 without mods. */
    }
    if (x < sim->world.world_gen_room_x1) sim->world.world_gen_room_x1 = x;
    if (x > sim->world.world_gen_room_x2) sim->world.world_gen_room_x2 = x;
    if (y < sim->world.world_gen_room_y1) sim->world.world_gen_room_y1 = y;
    if (y > sim->world.world_gen_room_y2) sim->world.world_gen_room_y2 = y;
    if (wu_type(w, x, y) == 630) sim->world.world_gen_room_has_stinkbug = 1;
    if (wu_type(w, x, y) == 631) sim->world.world_gen_room_has_echo_stinkbug = 1;
    flag2 = 0;
    flag3 = 0;
    for (k = -2; k < 3; k++) {
        if (wall_house(sim, wu_wall(w, x + k, y))) flag2 = 1;
        if (wu_nactive(w, x + k, y)
            && (wu_solid(sim, wu_type(w, x + k, y))
                || tr_tile_sets_housing_walls((int32_t)wu_type(w, x + k, y))))
            flag2 = 1;
        if (wall_house(sim, wu_wall(w, x, y + k))) flag3 = 1;
        if (wu_nactive(w, x, y + k)
            && (wu_solid(sim, wu_type(w, x, y + k))
                || tr_tile_sets_housing_walls((int32_t)wu_type(w, x, y + k))))
            flag3 = 1;
    }
    if (!flag2 || !flag3) {
        sim->world.world_gen_room_check_failure_reason = 4; /* HoleInWallIsTooBig */
        sim->world.world_gen_can_spawn = 0;
        return;
    }
    for (l = x - 1; l < x + 2; l++) {
        for (m = y - 1; m < y + 2; m++) {
            if ((l != x || m != y) && sim->world.world_gen_can_spawn)
                check_room(sim, l, m);
        }
    }
}

static int start_room_check(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t i;
    const tr_world_t *w = wu_wc(sim);
    sim->world.world_gen_room_has_stinkbug = 0;
    sim->world.world_gen_room_has_echo_stinkbug = 0;
    sim->world.world_gen_room_x1 = x;
    sim->world.world_gen_room_x2 = x;
    sim->world.world_gen_room_y1 = y;
    sim->world.world_gen_room_y2 = y;
    sim->world.world_gen_num_room_tiles = 0;
    sim->world.world_gen_room_ceilings_count = 0;
    for (i = 0; i < 699; i++)
        sim->world.world_gen_house_tile[i] = 0;
    sim->world.world_gen_can_spawn = 1;
    if (wu_nactive(w, x, y) && wu_solid(sim, wu_type(w, x, y))) {
        sim->world.world_gen_room_check_failure_reason = 5; /* RoomCheckStartedInASolidTile */
        sim->world.world_gen_can_spawn = 0;
        return 0;
    }
    sim->world.world_gen_room_check_failure_reason = 0;
    check_room(sim, x, y);
    if (!sim->world.world_gen_can_spawn) return 0;
    if (sim->world.world_gen_num_room_tiles < 60) {
        sim->world.world_gen_room_check_failure_reason = 3; /* RoomIsTooSmall */
        sim->world.world_gen_can_spawn = 0;
        return 0;
    }
    if (sim->world.world_gen_can_spawn) return 1;
    return 0;
}

static int room_needs(tr_tick_sim_t *sim, int32_t npc_type)
{
    int32_t i;
    (void)npc_type;
    sim->world.world_gen_room_chair = 0;
    sim->world.world_gen_room_door = 0;
    sim->world.world_gen_room_table = 0;
    sim->world.world_gen_room_torch = 0;
    for (i = 0; i < (int32_t)(sizeof(k_counts_as_chair) / sizeof(k_counts_as_chair[0])); i++) {
        int32_t t = k_counts_as_chair[i];
        if (t >= 0 && t < 699 && sim->world.world_gen_house_tile[t]) {
            sim->world.world_gen_room_chair = 1;
            break;
        }
    }
    for (i = 0; i < (int32_t)(sizeof(k_counts_as_table) / sizeof(k_counts_as_table[0])); i++) {
        int32_t t = k_counts_as_table[i];
        if (t >= 0 && t < 699 && sim->world.world_gen_house_tile[t]) {
            sim->world.world_gen_room_table = 1;
            break;
        }
    }
    for (i = 0; i < (int32_t)(sizeof(k_counts_as_torch) / sizeof(k_counts_as_torch[0])); i++) {
        int32_t t = k_counts_as_torch[i];
        if (t >= 0 && t < 699 && sim->world.world_gen_house_tile[t]) {
            sim->world.world_gen_room_torch = 1;
            break;
        }
    }
    for (i = 0; i < (int32_t)(sizeof(k_counts_as_door) / sizeof(k_counts_as_door[0])); i++) {
        int32_t t = k_counts_as_door[i];
        if (t >= 0 && t < 699 && sim->world.world_gen_house_tile[t]) {
            sim->world.world_gen_room_door = 1;
            break;
        }
    }
    if (sim->world.world_gen_room_chair && sim->world.world_gen_room_table
        && sim->world.world_gen_room_door && sim->world.world_gen_room_torch)
        sim->world.world_gen_can_spawn = 1;
    else
        sim->world.world_gen_can_spawn = 0;
    return sim->world.world_gen_can_spawn ? 1 : 0;
}

static int find_homeless(const tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n = sim->npc_count;
    int32_t prio = sim->world.world_gen_prioritized_town_npc_type;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *npc = &sim->npcs[i];
        if (npc->active && npc->homeless && npc->type == prio) {
            /* FindAHomelessNPC WorldGen.cs 1736. */
            if (!check_special(sim, npc->type)) continue;
            return i;
        }
    }
    return -1;
}

/* TownRoomManager.CanNPCsLiveWithEachOther (TownRoomManager.cs 140-148):
 * housingCategory differs. Town pets (NPCID.Sets.IsTownPet: 637, 638, 656,
 * 670, 678-684) set housingCategory 1 (NPC.cs 10928-11284), every other NPC
 * 0, so the test is "exactly one is a pet". A type with no ContentSamples
 * entry counts as category 0 here (no vanilla pet is negative). */
static int can_npcs_live_together(int32_t type1, int32_t type2)
{
    int a = type1 > 0 && tr_npc_sets_is_town_pet(type1);
    int b = type2 > 0 && tr_npc_sets_is_town_pet(type2);
    return a != b;
}

static int room_occupied_by_someone(tr_tick_sim_t *sim, int32_t ignore_npc,
                                    int32_t npc_type_asking)
{
    int32_t i, j, k;
    int32_t n = sim->npc_count;
    int32_t nrt = sim->world.world_gen_num_room_tiles;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;
    if (nrt > 750) nrt = 750;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *npc = &sim->npcs[i];
        if (!npc->active || !npc->town_npc || ignore_npc == i || npc->homeless)
            continue;
        for (j = 0; j < nrt; j++) {
            if (npc->home_tile_x != sim->world.world_gen_room_x[j]
                || npc->home_tile_y != sim->world.world_gen_room_y[j])
                continue;
            {
                /* WorldGen.cs 1891-1903. */
                int flag = 0;
                for (k = 0; k < nrt; k++) {
                    if (npc->home_tile_x == sim->world.world_gen_room_x[k]
                        && npc->home_tile_y - 1 == sim->world.world_gen_room_y[k]) {
                        if (!can_npcs_live_together(npc_type_asking, npc->type)) {
                            flag = 1;
                            break;
                        }
                        sim->world.world_gen_shared_room_x = npc->home_tile_x;
                    }
                }
                if (flag)
                    return 1;
            }
        }
    }
    return 0;
}

static void housing_tested_bounds(const tr_tick_sim_t *sim, int32_t *sx,
                                  int32_t *ex, int32_t *sy, int32_t *ey)
{
    int32_t num = 40;
    int32_t num2 = 5;
    int32_t num3 = 3;
    *sx = sim->world.world_gen_room_x1 - num2 - 1 - num;
    *ex = sim->world.world_gen_room_x2 + num2 + 1 + num;
    *sy = sim->world.world_gen_room_y1 - num3 - 1 - num;
    *ey = sim->world.world_gen_room_y2 + num3 + 1 + num;
    if (*sx < 5) *sx = 5;
    if (*ex >= sim->world.max_tiles_x - 5) *ex = sim->world.max_tiles_x - 6;
    if (*sy < 5) *sy = 5;
    if (*ey >= sim->world.max_tiles_y - 5) *ey = sim->world.max_tiles_y - 6;
}

static int tile_count_by_category(const int32_t *c, int group)
{
    int hallow, corr, crim, num, num2;
    switch (group) {
    case 0: return 0;
    case 1:
        return c[23] + c[24] + c[25] + c[32] + c[112] + c[163] + c[400]
            + c[398] + -5 * c[27];
    case 2:
        return c[199] + c[203] + c[200] + c[401] + c[399] + c[234] + c[352]
            - 5 * c[27];
    case 3:
        return c[109] + c[110] + c[113] + c[117] + c[116] + c[164] + c[403]
            + c[402];
    case 4:
        hallow = tile_count_by_category(c, 3);
        corr = tile_count_by_category(c, 1);
        crim = tile_count_by_category(c, 2);
        num = 5 * c[27];
        num2 = corr + crim + num;
        return hallow - num2;
    default:
        return 0;
    }
}

static int score_room(tr_tick_sim_t *sim, int32_t ignore_npc, int32_t npc_type)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t counts[699];
    int32_t start_x, end_x, start_y, end_y;
    int32_t i, j, k, l, m, n;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int occ;
    tr_collision_query_t cq;

    sim->world.world_gen_room_occupied = 0;
    sim->world.world_gen_room_evil = 0;
    sim->world.world_gen_shared_room_x = -1;
    occ = room_occupied_by_someone(sim, ignore_npc, npc_type);
    if (occ != 0 && occ != 1) return occ;
    if (occ) {
        sim->world.world_gen_room_occupied = 1;
        sim->world.world_gen_hi_score = -1;
        return TR_TICK_OK;
    }
    sim->world.world_gen_hi_score = 0;
    num = 0;
    num2 = 50;
    housing_tested_bounds(sim, &start_x, &end_x, &start_y, &end_y);
    memset(counts, 0, sizeof(counts));
    for (i = start_x + 1; i <= end_x - 1; i++) {
        for (j = start_y + 2; j <= end_y + 1; j++) {
            if (wu_active(w, i, j)) {
                uint16_t t = wu_type(w, i, j);
                if (t < 699) counts[t]++;
            }
        }
    }
    num3 = -tile_count_by_category(counts, 4);
    if (num3 < 50) num3 = 0;
    num2 -= num3;
    if (num3 > 0) sim->world.world_gen_room_evil = 1;
    if (num2 <= -250) {
        sim->world.world_gen_hi_score = num2;
        return TR_TICK_OK;
    }
    start_x = sim->world.world_gen_room_x1;
    end_x = sim->world.world_gen_room_x2;
    start_y = sim->world.world_gen_room_y1;
    end_y = sim->world.world_gen_room_y2;
    tr_collision_query_init(&cq, wu_w(sim));
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    for (i = start_x + 1; i < end_x; i++) {
        for (j = start_y + 2; j < end_y + 2; j++) {
            int solid_above;
            int cqrc;
            uint16_t t;
            int32_t num4, num5;
            int flag;
            uint8_t above[3];
            if (!wu_nactive(w, i, j)) continue;
            t = wu_type(w, i, j);
            if (t == 379) continue;
            num = num2;
            cqrc = tr_collision_solid_tiles(&cq, i - 1, i + 1, j - 3, j - 1,
                                            &solid_above);
            if (cqrc != 0)
                return WU_UNIMP(sim, 1986, "ScoreRoom SolidTiles threw");
            if (!wu_solid(sim, t) || wu_solid_top(sim, t) || solid_above
                || !wu_nactive(w, i - 1, j) || !wu_solid(sim, wu_type(w, i - 1, j))
                || !wu_nactive(w, i + 1, j) || !wu_solid(sim, wu_type(w, i + 1, j)))
                continue;
            num4 = 0;
            num5 = 0;
            for (k = i - 2; k < i + 3; k++) {
                for (l = j - 4; l < j; l++) {
                    if (!wu_nactive(w, k, l)) continue;
                    t = wu_type(w, k, l);
                    if (tr_tile_sets_ignored_in_house_score((int32_t)t)) continue;
                    if (t == 11 && !is_open_door_anchor(sim, k, l)) continue;
                    if (k == i) num4++;
                    else if (tr_tile_sets_basic_chest((int32_t)t)) num5++;
                    else if (t == 10 || t == 388) num -= 20;
                    else if (is_open_door_anchor(sim, k, l) || t == 389) num -= 20;
                    else if (!wu_solid(sim, t)) num += 5;
                    else num -= 5;
                }
            }
            if (sim->world.world_gen_shared_room_x >= 0 && num >= 1
                && abs(sim->world.world_gen_shared_room_x - i) < 3)
                num = 1;
            if (num > 0 && num5 > 0) {
                num -= 30 * num5;
                if (num < 1) num = 1;
            }
            if (num > 0 && num4 > 0) {
                num -= 15 * num4;
                if (num <= 0) num = 0;
            }
            if (num <= sim->world.world_gen_hi_score) continue;
            flag = in_room(sim, i, j);
            above[0] = above[1] = above[2] = 0;
            for (m = 1; m <= 3; m++) {
                if (!wu_active(w, i, j - m) || !wu_solid(sim, wu_type(w, i, j - m)))
                    above[m - 1] = 1;
                if (!in_room(sim, i, j - m))
                    above[m - 1] = 0;
            }
            for (n = 0; n < 3; n++) {
                if (!above[n]) {
                    flag = 0;
                    break;
                }
            }
            if (flag && !is_ceiling(sim, i, j)) {
                sim->world.world_gen_hi_score = num;
                sim->world.world_gen_best_x = i;
                sim->world.world_gen_best_y = j;
            }
        }
    }
    return TR_TICK_OK;
}

static int is_spawnable_prio(tr_tick_sim_t *sim, int32_t x, int32_t y,
                             int *can_spawn_new)
{
    int32_t prio = sim->world.world_gen_prioritized_town_npc_type;
    int32_t occ[16];
    int32_t nocc = 0;
    int32_t i, j;
    int rc;
    int spec;
    (void)y;
    spec = check_special(sim, prio);
    if (spec && town_any_npcs(sim, prio)) {
        *can_spawn_new = 0;
        return 1;
    }
    rc = occupants_at(sim, x, y, occ, 16, &nocc);
    if (rc != TR_TICK_OK) return rc;
    for (i = 0; i < nocc; i++) {
        int32_t num = occ[i];
        int ok;
        if (num < 0 || num >= TR_TOWN_NPC_COUNT) continue;
        if (!sim->world.town_npc_can_spawn[num]) continue;
        ok = check_special(sim, num);
        if (ok && !town_any_npcs(sim, num)) {
            sim->world.world_gen_prioritized_town_npc_type = num;
            *can_spawn_new = 1;
            return 1;
        }
    }
    for (j = 0; j < TR_TOWN_NPC_COUNT; j++) {
        int ok;
        if (!sim->world.town_npc_can_spawn[j]) continue;
        ok = check_special(sim, j);
        if (ok != 1 && ok != 0) return ok;
        if (!ok) continue;
        if (town_any_npcs(sim, j)) {
            sim->world.town_npc_can_spawn[j] = 0;
            continue;
        }
        if (has_room_quick(sim, j)) {
            sim->world.world_gen_prioritized_town_npc_type = j;
            *can_spawn_new = 1;
            return 1;
        }
        prio = sim->world.world_gen_prioritized_town_npc_type;
        if (!tr_npc_sets_is_town_pet(prio) || tr_npc_sets_is_town_pet(j)) {
            sim->world.world_gen_prioritized_town_npc_type = j;
            *can_spawn_new = 1;
            return 1;
        }
    }
    return 0;
}

static int already_occupied(tr_tick_sim_t *sim, int32_t spawn_x, int32_t spawn_y,
                            int32_t npc_type)
{
    int32_t i;
    int32_t n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *npc = &sim->npcs[i];
        if (npc->active && npc->town_npc && !npc->homeless
            && npc->home_tile_x == spawn_x && npc->home_tile_y == spawn_y) {
            /* WorldGen.cs 1750. */
            if (!can_npcs_live_together(npc_type, npc->type))
                return 1;
        }
    }
    return 0;
}

static int rect_hit(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int player_in_safe(const tr_tick_sim_t *sim, int32_t tile_x, int32_t tile_y)
{
    int32_t rx = tile_x * 16 + 8 - TR_TOWN_NPC_S_WIDTH / 2 - TR_TOWN_NPC_SAFE_X;
    int32_t ry = tile_y * 16 + 8 - TR_TOWN_NPC_S_HEIGHT / 2 - TR_TOWN_NPC_SAFE_Y;
    int32_t rw = TR_TOWN_NPC_S_WIDTH + TR_TOWN_NPC_SAFE_X * 2;
    int32_t rh = TR_TOWN_NPC_S_HEIGHT + TR_TOWN_NPC_SAFE_Y * 2;
    int32_t i;
    int32_t n = sim->player_count;
    if (n > TR_TICK_CS_MAX_PLAYERS) n = TR_TICK_CS_MAX_PLAYERS;
    for (i = 0; i < n; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        int px, py;
        if (!p->active) continue;
        px = (int)p->position.x;
        py = (int)p->position.y;
        if (rect_hit(px, py, p->width, p->height, rx, ry, rw, rh))
            return 1;
    }
    return 0;
}

static int spawn_town_npc(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    int num;
    int32_t type;
    int flag;
    int can_new;
    int spawnable;
    int rc;
    int occupied;
    int32_t num4, num5;
    int32_t npc_type_to_spawn;
    int flag2;
    int32_t slot;
    tr_tick_npc_t *npc;

    if (wall_house(sim, wu_wall(w, x, y)))
        sim->world.world_gen_can_spawn = 1;
    if (!sim->world.world_gen_can_spawn)
        return TR_TICK_OK; /* TownNPCSpawnResult.Blocked */
    if (!start_room_check(sim, x, y))
        return TR_TICK_OK;
    if (!room_needs(sim, sim->world.world_gen_prioritized_town_npc_type))
        return TR_TICK_OK;
    num = find_homeless(sim);
    type = sim->world.world_gen_prioritized_town_npc_type;
    if (num != -1) type = sim->npcs[num].type;
    /* WorldGen.cs 1578: a town pet ignores stinkbugs when it has a room. */
    {
        int32_t prx, pry;
        flag = tr_npc_sets_is_town_pet(type) && has_room(sim, type, &prx, &pry);
    }
    if ((sim->world.world_gen_room_has_stinkbug
         || sim->world.world_gen_room_has_echo_stinkbug) && !flag)
        return TR_TICK_OK;
    rc = score_room(sim, -1, type);
    if (rc != TR_TICK_OK) return rc;
    if (sim->world.world_gen_hi_score <= 0)
        return TR_TICK_OK;
    can_new = 1;
    spawnable = is_spawnable_prio(sim, sim->world.world_gen_best_x,
                                  sim->world.world_gen_best_y, &can_new);
    if (spawnable != 0 && spawnable != 1) return spawnable;
    if (!spawnable) return TR_TICK_OK;
    type = sim->world.world_gen_prioritized_town_npc_type;
    if (num != -1) {
        if (type < 0 || type >= TR_TOWN_NPC_COUNT)
            return WU_UNIMP(sim, 1593, "relocate townNPCCanSpawn type %d", type);
        sim->world.town_npc_can_spawn[type] = 0;
        sim->npcs[num].home_tile_x = sim->world.world_gen_best_x;
        sim->npcs[num].home_tile_y = sim->world.world_gen_best_y;
        sim->npcs[num].homeless = 0;
        sim->world.world_gen_prioritized_town_npc_type = 0;
        return TR_TICK_OK;
    }
    if (can_new && num == -1) {
        int32_t room_x, room_y;
        if (has_room(sim, type, &room_x, &room_y)
            && !sim->world.world_gen_currently_trying_to_use_alternate_housing_spot) {
            int32_t save_x = sim->world.world_gen_best_x;
            int32_t save_y = sim->world.world_gen_best_y;
            sim->world.world_gen_currently_trying_to_use_alternate_housing_spot = 1;
            rc = spawn_town_npc(sim, room_x, room_y - 2);
            sim->world.world_gen_currently_trying_to_use_alternate_housing_spot = 0;
            sim->world.world_gen_best_x = save_x;
            sim->world.world_gen_best_y = save_y;
            if (rc != TR_TICK_OK) return rc;
            /* Recursive Successful returns after NewNPC; if it spawned, prio is 0. */
            if (sim->world.world_gen_prioritized_town_npc_type == 0)
                return TR_TICK_OK;
        }
        num4 = sim->world.world_gen_best_x;
        num5 = sim->world.world_gen_best_y;
        npc_type_to_spawn = sim->world.world_gen_prioritized_town_npc_type;
        occupied = already_occupied(sim, num4, num5, npc_type_to_spawn);
        if (occupied != 0 && occupied != 1) return occupied;
        if (occupied) return TR_TICK_OK;
        flag2 = 0;
        if (!flag2) {
            flag2 = 1;
            if (player_in_safe(sim, num4, num5))
                flag2 = 0;
        }
        if (!flag2 && !((double)num5 > sim->world.world_surface)) {
            int32_t j, k, l;
            tr_collision_query_t cq;
            tr_collision_query_init(&cq, wu_w(sim));
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            cq.tile_solid = sim->world.tile_solid;
            cq.tile_solid_len = 699;
            cq.tile_solid_top = sim->world.tile_solid_top;
            cq.tile_solid_top_len = 699;
            for (j = 1; j < 500; j++) {
                for (k = 0; k < 2; k++) {
                    int32_t num6;
                    double num7;
                    num4 = (k != 0) ? (sim->world.world_gen_best_x - j)
                                    : (sim->world.world_gen_best_x + j);
                    if (num4 > 10 && num4 < sim->world.max_tiles_x - 10) {
                        num6 = sim->world.world_gen_best_y - j;
                        num7 = (double)sim->world.world_gen_best_y + (double)j;
                        if (num6 < 10) num6 = 10;
                        if (num7 > sim->world.world_surface)
                            num7 = sim->world.world_surface;
                        for (l = num6; (double)l < num7; l++) {
                            int solid;
                            int cqrc;
                            num5 = l;
                            if (!wu_nactive(w, num4, num5)
                                || !wu_solid(sim, wu_type(w, num4, num5)))
                                continue;
                            cqrc = tr_collision_solid_tiles(&cq, num4 - 1, num4 + 1,
                                                            num5 - 3, num5 - 1, &solid);
                            if (cqrc != 0)
                                return WU_UNIMP(sim, 1651, "spawn search SolidTiles");
                            if (solid) break;
                            flag2 = 1;
                            if (player_in_safe(sim, num4, num5))
                                flag2 = 0;
                            break;
                        }
                    }
                    if (flag2) break;
                }
                if (flag2) break;
            }
        }
        rc = tr_npc_new(sim, num4 * 16, num5 * 16, type, 1,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK) return rc;
        if (slot < 0 || slot >= 200)
            return WU_UNIMP(sim, 1676, "SpawnTownNPC NewNPC slot %d", slot);
        if (type >= 0 && type < TR_TOWN_NPC_COUNT)
            sim->world.town_npc_can_spawn[type] = 0;
        npc = &sim->npcs[slot];
        npc->home_tile_x = sim->world.world_gen_best_x;
        npc->home_tile_y = sim->world.world_gen_best_y;
        if (num4 < sim->world.world_gen_best_x)
            npc->direction = 1;
        else if (num4 > sim->world.world_gen_best_x)
            npc->direction = -1;
        npc->net_update = 1;
        /* Main.NewText / BroadcastChatMessage are presentation. netMode 0. */
        /* WorldGen.cs 1686-1718. Achievements and SendData are no-ops. */
        switch (npc->type) {
        case 160: sim->world.npc_unlocked_truffle_spawn = 1; break;
        case 17: sim->world.npc_unlocked_merchant_spawn = 1; break;
        case 207: sim->world.npc_unlocked_dye_trader_spawn = 1; break;
        case 18: sim->world.npc_unlocked_nurse_spawn = 1; break;
        case 19: sim->world.npc_unlocked_arms_dealer_spawn = 1; break;
        case 38: sim->world.npc_unlocked_demolitionist_spawn = 1; break;
        case 208: sim->world.npc_unlocked_party_girl_spawn = 1; break;
        case 663: sim->world.npc_unlocked_princess_spawn = 1; break;
        case 678: sim->world.npc_unlocked_slime_green_spawn = 1; break;
        default: break;
        }
        sim->world.world_gen_prioritized_town_npc_type = 0;
    }
    return TR_TICK_OK;
}

int tr_world_try_spawning_town_npc(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint8_t flag;
    int32_t prio;
    int rc;

    flag = sim->world.tile_solid[379];
    sim->world.tile_solid[379] = 1;
    prio = sim->world.world_gen_prioritized_town_npc_type;
    if (prio > 0) {
        if (wu_wall(wu_w(sim), x, y) == 34) {
            if (wu_main(sim, 4, 55300u) == 0) {
                rc = spawn_town_npc(sim, x, y);
                sim->world.tile_solid[379] = flag;
                return rc;
            }
        } else {
            rc = spawn_town_npc(sim, x, y);
            sim->world.tile_solid[379] = flag;
            return rc;
        }
    }
    sim->world.tile_solid[379] = flag;
    return TR_TICK_OK;
}

static int spawn_allowed_merchant(const tr_tick_sim_t *sim)
{
    /* NPC.SpawnAllowed_Merchant NPC.cs 1297-1329: 50 silver of coins across
     * the 58 inventory slots of any active player. num2 is a C# int. */
    int32_t i, j, n;
    uint32_t num2 = 0;
    if (sim->world.npc_unlocked_merchant_spawn) return 1;
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n && i < 255; i++) {
        const tr_tick_player_t *pl = &sim->players[i];
        if (!pl->active)
            continue;
        for (j = 0; j < 58; j++) {
            const tr_tick_item_t *it = &pl->inventory[j];
            if (it->stack <= 0)
                continue;
            if (it->type == 71)
                num2 += (uint32_t)it->stack;
            if (it->type == 72)
                num2 += (uint32_t)it->stack * 100u;
            if (it->type == 73)
                num2 += (uint32_t)it->stack * 10000u;
            if (it->type == 74)
                num2 += (uint32_t)it->stack * 1000000u;
            if ((double)(int32_t)num2 >= 5000.0)
                return 1;
        }
    }
    return 0;
}

/* NPC.SpawnAllowed_Demolitionist / ArmsDealer / DyeTrader NPC.cs 1208-1278:
 * an inventory scan of the first 58 slots of every active player. */
static int spawn_allowed_by_inventory(const tr_tick_sim_t *sim, int which)
{
    int32_t i, j, n;
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n && i < 255; i++) {
        const tr_tick_player_t *pl = &sim->players[i];
        if (!pl->active)
            continue;
        for (j = 0; j < 58; j++) {
            const tr_tick_item_t *it = &pl->inventory[j];
            if (it->stack <= 0)
                continue;
            if (which == 0 && it->type >= 0
                && tr_item_sets_items_that_count_as_bombs_for_demolitionist_to_spawn(it->type))
                return 1;
            if (which == 1 && (it->ammo == 97 || it->use_ammo == 97))
                return 1;
            if (which == 2 && (it->dye > 0 || (it->type >= 1107 && it->type <= 1120)
                               || (it->type >= 3385 && it->type <= 3388)))
                return 1;
        }
        if (which == 2) {
            for (j = 0; j < 10; j++)
                if (pl->dye_stack[j] > 0 && pl->dye_dye[j] > 0)
                    return 1;
            for (j = 0; j < 5; j++)
                if (pl->misc_dyes_stack[j] > 0 && pl->misc_dyes_dye[j] > 0)
                    return 1;
        }
    }
    return 0;
}

/* NPC.SpawnAllowed_Nurse NPC.cs 1280-1295. */
static int spawn_allowed_nurse(const tr_tick_sim_t *sim)
{
    int32_t i, n;
    if (sim->world.npc_unlocked_nurse_spawn) return 1;
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n; i++) {
        if (sim->players[i].active && sim->players[i].consumed_life_crystals > 0)
            return 1;
    }
    return 0;
}

int tr_world_update_time_spawn_town_npcs(tr_tick_sim_t *sim)
{
    int32_t check;
    double tiles_rate = sim->world.desired_world_tiles_update_rate;
    double world_rate = tiles_rate < 24.0 ? tiles_rate : 24.0;
    int32_t num, k;
    int32_t counts[40];
    int32_t n;
    int32_t num40;
    int32_t num42;
    int flag, flag2, flag3, flag4, flag5, flag6, flag7, flag8, flag9;

    if (sim->world.net_mode == 1 || world_rate <= 0) return TR_TICK_OK;
    check = sim->world.check_for_spawns;
    check++;
    sim->world.check_for_spawns = check;
    if ((double)check < 7200.0 / world_rate) return TR_TICK_OK;
    sim->world.check_for_spawns = 0;
    num = 0;
    n = sim->player_count;
    if (n > TR_TICK_CS_MAX_PLAYERS) n = TR_TICK_CS_MAX_PLAYERS;
    for (k = 0; k < n; k++) {
        if (sim->players[k].active) num++;
    }
    (void)num;
    for (k = 0; k < TR_TOWN_NPC_COUNT; k++)
        sim->world.town_npc_can_spawn[k] = 0;
    sim->world.world_gen_prioritized_town_npc_type = 0;
    memset(counts, 0, sizeof(counts));
    num40 = 0;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;
    /* Main.UpdateTime_SpawnTownNPCs town NPC count loop Main.cs 56928-57051 */
    for (k = 0; k < n; k++) {
        const tr_tick_npc_t *npc = &sim->npcs[k];
        if (!npc->active || !npc->town_npc) continue;
        if (npc->type != 368 && npc->type != 37 && npc->type != 453
            && !npc->homeless) {
            /* Main.cs 56925-56926. */
            int qrc = tr_world_quick_find_home(sim, k);
            if (qrc != TR_TICK_OK)
                return qrc;
        }
        switch (npc->type) {
        case 37: counts[7]++; break;
        case 17: counts[2]++; break;
        case 18: counts[3]++; break;
        case 19: counts[5]++; break;
        case 20: counts[4]++; break;
        case 22: counts[6]++; break;
        case 38: counts[8]++; break;
        case 54: counts[9]++; break;
        case 107: counts[11]++; break;
        case 108: counts[10]++; break;
        case 124: counts[12]++; break;
        case 142: counts[13]++; break;
        case 160: counts[14]++; break;
        case 178: counts[15]++; break;
        case 207: counts[16]++; break;
        case 208: counts[17]++; break;
        case 209: counts[18]++; break;
        case 227: counts[19]++; break;
        case 228: counts[20]++; break;
        case 229: counts[21]++; break;
        case 353: counts[22]++; break;
        case 369: counts[23]++; break;
        case 441: counts[24]++; break;
        case 550: counts[25]++; break;
        case 588: counts[26]++; break;
        case 633: counts[27]++; break;
        case 637: counts[28]++; break;
        case 638: counts[29]++; break;
        case 656: counts[30]++; break;
        case 670: counts[31]++; break;
        case 678: counts[32]++; break;
        case 679: counts[33]++; break;
        case 680: counts[34]++; break;
        case 681: counts[35]++; break;
        case 682: counts[36]++; break;
        case 683: counts[37]++; break;
        case 684: counts[38]++; break;
        case 663: counts[39]++; break;
        default: break;
        }
        num40++;
    }
    if (sim->world.world_gen_prioritized_town_npc_type == 0) {
        flag = spawn_allowed_merchant(sim);
        flag2 = sim->world.npc_unlocked_arms_dealer_spawn ? 1 : spawn_allowed_by_inventory(sim, 1);
        flag3 = spawn_allowed_nurse(sim);
        flag4 = sim->world.npc_unlocked_dye_trader_spawn ? 1 : spawn_allowed_by_inventory(sim, 2);
        flag5 = sim->world.npc_unlocked_demolitionist_spawn ? 1 : spawn_allowed_by_inventory(sim, 0);
        /* GetBestiaryProgressReport: fresh world completion is 0. Zoologist
         * needs >= 0.1; leave townNPCCanSpawn[633] false. */
        /* Main.cs 57054-57058: Old Man at the dungeon entrance. */
        if (!sim->world.npc_downed_boss3 && counts[7] == 0) {
            int32_t slot41;
            int rc41 = tr_npc_new(sim, sim->world.dungeon_x * 16 + 8,
                                  sim->world.dungeon_y * 16, 37, 0,
                                  0.0f, 0.0f, 0.0f, 0.0f, 255, &slot41);
            if (rc41 != TR_TICK_OK) return rc41;
            if (slot41 < 0 || slot41 >= 200)
                return WU_UNIMP(sim, 57055, "Old Man NewNPC slot %d", slot41);
            sim->npcs[slot41].homeless = 0;
            sim->npcs[slot41].home_tile_x = sim->world.dungeon_x;
            sim->npcs[slot41].home_tile_y = sim->world.dungeon_y;
        }
        flag6 = 0;
        if (wu_main(sim, 40, 57062u) == 0)
            flag6 = 1;
        flag7 = flag6 && num40 >= 14;
        if (sim->world.npc_unlocked_party_girl_spawn)
            flag7 = 1;
        flag8 = sim->world.birthday_party_genuine_party ? 1 : 0;
        if (sim->world.npc_unlocked_slime_green_spawn)
            flag8 = 1;
        if (counts[6] < 1)
            sim->world.town_npc_can_spawn[22] = 1;
        if (flag && counts[2] < 1)
            sim->world.town_npc_can_spawn[17] = 1;
        if (flag3 && counts[3] < 1 && counts[2] > 0)
            sim->world.town_npc_can_spawn[18] = 1;
        if (flag2 && counts[5] < 1)
            sim->world.town_npc_can_spawn[19] = 1;
        if ((sim->world.npc_downed_boss1 || sim->world.npc_downed_boss2
             || sim->world.npc_downed_boss3) && counts[4] < 1)
            sim->world.town_npc_can_spawn[20] = 1;
        if (flag5 && counts[2] > 0 && counts[8] < 1)
            sim->world.town_npc_can_spawn[38] = 1;
        if (sim->world.npc_saved_stylist && counts[22] < 1)
            sim->world.town_npc_can_spawn[353] = 1;
        if (sim->world.npc_saved_angler && counts[23] < 1)
            sim->world.town_npc_can_spawn[369] = 1;
        if (sim->world.npc_downed_boss3 && counts[9] < 1)
            sim->world.town_npc_can_spawn[54] = 1;
        if (sim->world.npc_saved_goblin && counts[11] < 1)
            sim->world.town_npc_can_spawn[107] = 1;
        if (sim->world.npc_saved_tax_collector && counts[24] < 1)
            sim->world.town_npc_can_spawn[441] = 1;
        if (sim->world.npc_saved_wizard && counts[10] < 1)
            sim->world.town_npc_can_spawn[108] = 1;
        if (sim->world.npc_saved_mech && counts[12] < 1)
            sim->world.town_npc_can_spawn[124] = 1;
        if (sim->world.npc_downed_frost && counts[13] < 1 && sim->world.x_mas)
            sim->world.town_npc_can_spawn[142] = 1;
        if (((sim->world.tenth_anniversary_world && !sim->world.remix_world)
             || sim->world.npc_downed_mech_boss_any) && counts[15] < 1)
            sim->world.town_npc_can_spawn[178] = 1;
        if (flag4 && counts[16] < 1 && num40 >= 4)
            sim->world.town_npc_can_spawn[207] = 1;
        if (sim->world.npc_downed_queen_bee && counts[20] < 1)
            sim->world.town_npc_can_spawn[228] = 1;
        if (sim->world.npc_downed_pirates && counts[21] < 1)
            sim->world.town_npc_can_spawn[229] = 1;
        if (counts[14] < 1 && sim->world.hard_mode)
            sim->world.town_npc_can_spawn[160] = 1;
        if (sim->world.hard_mode && sim->world.npc_downed_plant_boss
            && counts[18] < 1)
            sim->world.town_npc_can_spawn[209] = 1;
        if (num40 >= 8 && counts[19] < 1)
            sim->world.town_npc_can_spawn[227] = 1;
        if (flag7 && counts[17] < 1)
            sim->world.town_npc_can_spawn[208] = 1;
        if (sim->world.npc_saved_bartender && counts[25] < 1)
            sim->world.town_npc_can_spawn[550] = 1;
        if (sim->world.npc_saved_golfer && counts[26] < 1)
            sim->world.town_npc_can_spawn[588] = 1;
        /* bestiary CompletionPercent assumed 0: skip 633. */
        if (sim->world.npc_bought_cat && counts[28] < 1)
            sim->world.town_npc_can_spawn[637] = 1;
        if (sim->world.npc_bought_dog && counts[29] < 1)
            sim->world.town_npc_can_spawn[638] = 1;
        if (sim->world.npc_bought_bunny && counts[30] < 1)
            sim->world.town_npc_can_spawn[656] = 1;
        if (sim->world.npc_unlocked_slime_blue_spawn && counts[31] < 1)
            sim->world.town_npc_can_spawn[670] = 1;
        if (flag8 && counts[32] < 1)
            sim->world.town_npc_can_spawn[678] = 1;
        if (sim->world.npc_unlocked_slime_old_spawn && counts[33] < 1)
            sim->world.town_npc_can_spawn[679] = 1;
        if (sim->world.npc_unlocked_slime_purple_spawn && counts[34] < 1)
            sim->world.town_npc_can_spawn[680] = 1;
        if (sim->world.npc_unlocked_slime_rainbow_spawn && counts[35] < 1)
            sim->world.town_npc_can_spawn[681] = 1;
        if (sim->world.npc_unlocked_slime_red_spawn && counts[36] < 1)
            sim->world.town_npc_can_spawn[682] = 1;
        if (sim->world.npc_unlocked_slime_yellow_spawn && counts[37] < 1)
            sim->world.town_npc_can_spawn[683] = 1;
        if (sim->world.npc_unlocked_slime_copper_spawn && counts[38] < 1)
            sim->world.town_npc_can_spawn[684] = 1;
        flag9 = counts[2] > 0 && counts[3] > 0 && counts[4] > 0 && counts[5] > 0
            && counts[6] > 0 && counts[8] > 0 && counts[9] > 0 && counts[10] > 0
            && counts[11] > 0 && counts[12] > 0 && counts[14] > 0
            && counts[15] > 0 && counts[16] > 0 && counts[17] > 0
            && counts[18] > 0 && counts[19] > 0 && counts[20] > 0
            && counts[21] > 0 && counts[22] > 0 && counts[23] > 0
            && counts[24] > 0 && counts[25] > 0 && counts[26] > 0
            && counts[27] > 0;
        if (sim->world.tenth_anniversary_world && !sim->world.remix_world)
            flag9 = 1;
        if (sim->world.npc_unlocked_princess_spawn)
            flag9 = 1;
        if (flag9 && counts[39] < 1)
            sim->world.town_npc_can_spawn[663] = 1;
        num42 = sim->world.world_gen_prioritized_town_npc_type;
        if (num42 == 0 && sim->world.npc_bought_cat && counts[28] < 1)
            num42 = 637;
        if (num42 == 0 && sim->world.npc_bought_dog && counts[29] < 1)
            num42 = 638;
        if (num42 == 0 && sim->world.npc_bought_bunny && counts[30] < 1)
            num42 = 656;
        if (num42 == 0 && sim->world.npc_unlocked_slime_blue_spawn && counts[31] < 1)
            num42 = 670;
        if (num42 == 0 && flag8 && counts[32] < 1)
            num42 = 678;
        if (num42 == 0 && sim->world.npc_unlocked_slime_old_spawn && counts[33] < 1)
            num42 = 679;
        if (num42 == 0 && sim->world.npc_unlocked_slime_purple_spawn && counts[34] < 1)
            num42 = 680;
        if (num42 == 0 && sim->world.npc_unlocked_slime_rainbow_spawn && counts[35] < 1)
            num42 = 681;
        if (num42 == 0 && sim->world.npc_unlocked_slime_red_spawn && counts[36] < 1)
            num42 = 682;
        if (num42 == 0 && sim->world.npc_unlocked_slime_yellow_spawn && counts[37] < 1)
            num42 = 683;
        if (num42 == 0 && sim->world.npc_unlocked_slime_copper_spawn && counts[38] < 1)
            num42 = 684;
        if (num42 == 0 && counts[6] < 1)
            num42 = 22;
        if (num42 == 0 && flag && counts[2] < 1)
            num42 = 17;
        if (num42 == 0 && flag3 && counts[3] < 1 && counts[2] > 0)
            num42 = 18;
        if (num42 == 0 && flag2 && counts[5] < 1)
            num42 = 19;
        if (num42 == 0 && sim->world.npc_saved_goblin && counts[11] < 1)
            num42 = 107;
        if (num42 == 0 && sim->world.npc_saved_tax_collector && counts[24] < 1)
            num42 = 441;
        if (num42 == 0 && sim->world.npc_saved_wizard && counts[10] < 1)
            num42 = 108;
        if (num42 == 0 && sim->world.hard_mode && counts[14] < 1)
            num42 = 160;
        if (num42 == 0 && (sim->world.npc_downed_boss1 || sim->world.npc_downed_boss2
                           || sim->world.npc_downed_boss3) && counts[4] < 1)
            num42 = 20;
        if (num42 == 0 && flag5 && counts[2] > 0 && counts[8] < 1)
            num42 = 38;
        if (num42 == 0 && sim->world.npc_downed_queen_bee && counts[20] < 1)
            num42 = 228;
        if (num42 == 0 && sim->world.npc_downed_mech_boss_any && counts[15] < 1)
            num42 = 178;
        if (num42 == 0 && sim->world.npc_saved_mech && counts[12] < 1)
            num42 = 124;
        if (num42 == 0 && sim->world.npc_saved_angler && counts[23] < 1)
            num42 = 369;
        if (num42 == 0 && sim->world.hard_mode && sim->world.npc_downed_plant_boss
            && counts[18] < 1)
            num42 = 209;
        if (num42 == 0 && sim->world.npc_downed_pirates && counts[21] < 1)
            num42 = 229;
        if (num42 == 0 && sim->world.npc_downed_boss3 && counts[9] < 1)
            num42 = 54;
        if (num42 == 0 && sim->world.npc_saved_stylist && counts[22] < 1)
            num42 = 353;
        if (num42 == 0 && num40 >= 4 && flag4 && counts[16] < 1)
            num42 = 207;
        if (num42 == 0 && num40 >= 8 && counts[19] < 1)
            num42 = 227;
        if (num42 == 0 && flag7 && counts[17] < 1)
            num42 = 208;
        if (num42 == 0 && sim->world.npc_downed_frost && counts[13] < 1
            && sim->world.x_mas)
            num42 = 142;
        if (num42 == 0 && sim->world.npc_saved_bartender && counts[25] < 1)
            num42 = 550;
        if (num42 == 0 && sim->world.npc_saved_golfer && counts[26] < 1)
            num42 = 588;
        if (num42 == 0 && flag9 && counts[39] < 1)
            num42 = 663;
        sim->world.world_gen_prioritized_town_npc_type = num42;
    }
    /* NPCLoader.CanTownNPCSpawn is a no-op without mods. */
    return TR_TICK_OK;
}

/* libhellstone packs src/world sources without npc_new.c. The strong
 * definition in npc_new.c wins when the tick driver is linked. */
__attribute__((weak)) int tr_npc_new(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                     int32_t type, int32_t start,
                                     float ai0, float ai1, float ai2, float ai3,
                                     int32_t target, int32_t *out_slot)
{
    (void)x;
    (void)y;
    (void)type;
    (void)start;
    (void)ai0;
    (void)ai1;
    (void)ai2;
    (void)ai3;
    (void)target;
    if (out_slot)
        *out_slot = 200;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED NPC.NewNPC not linked NPC.cs 65240");
}
