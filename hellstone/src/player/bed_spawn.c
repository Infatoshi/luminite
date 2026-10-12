/* Player.LookForTileInteractions bed arm, Player.ChangeSpawn / RemoveSpawn /
 * FindSpawn, and Player.CheckSpawn (StartRoomCheck / CheckRoom).
 * Oracle: Player.cs 25773-25816, 25901-25909, 25979-26426, 26945-26954,
 * 27167-27311, 44964-45078; WorldGen.cs 2111-2247.
 *
 * Overlap with world-doors/door.c and player-chest-open/chest.c: all three
 * define tr_tick_player_look_for_tile_interactions and the
 * TileInteractionsUse else-if dispatch. This file ports tile 79 (bed)
 * ChangeSpawn / CheckSpawn. Door and chest arms stay fail-closed here.
 * Integrator should keep the arms in one dispatch.
 *
 * Overlap with world-housing-check/housing.c: CheckSpawn calls
 * WorldGen.StartRoomCheck / CheckRoom. The room flood is the same body;
 * RoomNeeds / ScoreRoom stay in that lane.
 *
 * Sleeping (PlayerSleepingHelper.StartSleeping) stays fail-closed.
 * Main.NewText is presentation and is skipped under dedServ.
 */

#include "terraria/player/player.h"

#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "world_update_priv.h"

#include <math.h>
#include <string.h>

enum {
    TR_TILE_BED = 79,
    TR_TILE_TENT_SOLID = 379, /* CheckSpawn forces tileSolid[379]. Player.cs:44966 */
    TR_HOUSING_TILE_COUNT = 699,
    TR_HOUSING_ROOM_CAP = 750,
    TR_PROJ_WIRE_KITE = 651
};

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tid(w, x, y)];
}

static int16_t tile_frame_x(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tid(w, x, y)].frame_x;
}

static int16_t tile_frame_y(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tid(w, x, y)].frame_y;
}

static int intern_eq(const tr_tick_sim_t *sim, int32_t a, int32_t b)
{
    int32_t la;
    int32_t lb;

    if (a < 0 && b < 0)
        return 1;
    if (a < 0 || b < 0)
        return 0;
    if (a >= sim->str_n || b >= sim->str_n)
        return 0;
    la = sim->str_len[a];
    lb = sim->str_len[b];
    if (la != lb)
        return 0;
    if (la <= 0)
        return 1;
    return memcmp(sim->str_buf + sim->str_off[a],
                  sim->str_buf + sim->str_off[b], (size_t)la) == 0;
}

static int last_max_y(const tr_tick_sim_t *sim)
{
    int32_t y = sim->world.world_gen_last_max_tiles_y;
    if (y <= 0)
        y = sim->world.max_tiles_y;
    return y;
}

static int wall_house(const tr_tick_sim_t *sim, uint16_t wall)
{
    if (wall >= 348)
        return 0;
    return sim->world.wall_house[wall] != 0;
}

/* WorldGen.CheckRoom WorldGen.cs:2149. Recursive flood fill.
 * Overlap: world-housing-check/housing.c. */
static void check_room(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t i;
    int32_t j;
    int32_t k;
    int32_t l;
    int32_t m;
    int32_t nrt;
    int32_t max_rt;
    uint16_t type;
    int flag;
    int flag2;
    int flag3;
    int32_t fx;

    if (!sim->world.world_gen_can_spawn)
        return;
    if (x < 10 || y < 10 || x >= sim->world.max_tiles_x - 10
        || y >= last_max_y(sim) - 10) {
        sim->world.world_gen_room_check_failure_reason = 1;
        sim->world.world_gen_can_spawn = 0;
        return;
    }
    nrt = sim->world.world_gen_num_room_tiles;
    if (nrt > TR_HOUSING_ROOM_CAP)
        nrt = TR_HOUSING_ROOM_CAP;
    for (i = 0; i < nrt; i++) {
        if (sim->world.world_gen_room_x[i] == x
            && sim->world.world_gen_room_y[i] == y)
            return;
    }
    if (nrt >= TR_HOUSING_ROOM_CAP) {
        sim->world.world_gen_room_check_failure_reason = 2;
        sim->world.world_gen_can_spawn = 0;
        return;
    }
    sim->world.world_gen_room_x[nrt] = x;
    sim->world.world_gen_room_y[nrt] = y;
    flag = 0;
    for (j = 0; j < sim->world.world_gen_room_ceilings_count
         && j < TR_HOUSING_ROOM_CAP; j++) {
        if (sim->world.world_gen_room_ceiling_x[j] == x) {
            flag = 1;
            if (sim->world.world_gen_room_ceiling_y[j] > y)
                sim->world.world_gen_room_ceiling_y[j] = y;
            break;
        }
    }
    if (!flag) {
        int32_t c = sim->world.world_gen_room_ceilings_count;
        if (c < TR_HOUSING_ROOM_CAP) {
            sim->world.world_gen_room_ceiling_x[c] = x;
            sim->world.world_gen_room_ceiling_y[c] = y;
            sim->world.world_gen_room_ceilings_count = c + 1;
        }
    }
    nrt++;
    sim->world.world_gen_num_room_tiles = nrt;
    max_rt = sim->world.world_gen_max_room_tiles;
    if (max_rt <= 0)
        max_rt = TR_HOUSING_ROOM_CAP;
    if (nrt >= max_rt) {
        sim->world.world_gen_room_check_failure_reason = 2;
        sim->world.world_gen_can_spawn = 0;
        return;
    }
    if (wu_nactive(w, x, y)) {
        type = wu_type(w, x, y);
        if (type >= (uint16_t)TR_HOUSING_TILE_COUNT) {
            sim->world.world_gen_can_spawn = 0;
            return;
        }
        sim->world.world_gen_house_tile[type] = 1;
        fx = wu_frame_x(w, x, y);
        if (wu_solid(sim, type)
            || (type == 11 && (fx == 0 || fx == 54 || fx == 72 || fx == 126))
            || type == 389
            || (type == 386 && ((fx < 36 && wu_frame_y(w, x, y) == 18)
                                || (fx >= 36 && wu_frame_y(w, x, y) == 0))))
            return;
        /* TileLoader.CloseDoorID is -1 without mods. WorldGen.cs:2197. */
    }
    if (x < sim->world.world_gen_room_x1)
        sim->world.world_gen_room_x1 = x;
    if (x > sim->world.world_gen_room_x2)
        sim->world.world_gen_room_x2 = x;
    if (y < sim->world.world_gen_room_y1)
        sim->world.world_gen_room_y1 = y;
    if (y > sim->world.world_gen_room_y2)
        sim->world.world_gen_room_y2 = y;
    if (wu_type(w, x, y) == 630)
        sim->world.world_gen_room_has_stinkbug = 1;
    if (wu_type(w, x, y) == 631)
        sim->world.world_gen_room_has_echo_stinkbug = 1;
    flag2 = 0;
    flag3 = 0;
    for (k = -2; k < 3; k++) {
        if (wall_house(sim, wu_wall(w, x + k, y)))
            flag2 = 1;
        if (wu_nactive(w, x + k, y)
            && (wu_solid(sim, wu_type(w, x + k, y))
                || tr_tile_sets_housing_walls((int32_t)wu_type(w, x + k, y))))
            flag2 = 1;
        if (wall_house(sim, wu_wall(w, x, y + k)))
            flag3 = 1;
        if (wu_nactive(w, x, y + k)
            && (wu_solid(sim, wu_type(w, x, y + k))
                || tr_tile_sets_housing_walls((int32_t)wu_type(w, x, y + k))))
            flag3 = 1;
    }
    if (!flag2 || !flag3) {
        sim->world.world_gen_room_check_failure_reason = 4;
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

/* WorldGen.StartRoomCheck WorldGen.cs:2111.
 * Overlap: world-housing-check/housing.c. */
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
    for (i = 0; i < TR_HOUSING_TILE_COUNT; i++)
        sim->world.world_gen_house_tile[i] = 0;
    sim->world.world_gen_can_spawn = 1;
    if (wu_nactive(w, x, y) && wu_solid(sim, wu_type(w, x, y))) {
        sim->world.world_gen_room_check_failure_reason = 5;
        sim->world.world_gen_can_spawn = 0;
        return 0;
    }
    sim->world.world_gen_room_check_failure_reason = 0;
    check_room(sim, x, y);
    if (!sim->world.world_gen_can_spawn)
        return 0;
    if (sim->world.world_gen_num_room_tiles < 60) {
        sim->world.world_gen_room_check_failure_reason = 3;
        sim->world.world_gen_can_spawn = 0;
        return 0;
    }
    if (sim->world.world_gen_can_spawn)
        return 1;
    return 0;
}

/* Player.CheckSpawn_Internal Player.cs:44973. */
static int check_spawn_internal(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t i;
    int32_t j;
    uint16_t type;

    /* y is compared to maxTilesX, not maxTilesY. Player.cs:44975. */
    if (x < 10 || x > sim->world.max_tiles_x - 10 || y < 10
        || y > sim->world.max_tiles_x - 10)
        return 0;
    if (!tile_in(w, x, y - 1))
        return 0;
    if (!tile_active(w, x, y - 1)
        || !tr_tile_sets_is_valid_spawn_point((int32_t)tile_type_at(w, x, y - 1)))
        return 0;
    for (i = x - 1; i <= x + 1; i++) {
        for (j = y - 3; j < y; j++) {
            if (!tile_in(w, i, j))
                return 0;
            type = tile_type_at(w, i, j);
            if (wu_nactive(w, i, j) && wu_solid(sim, type)
                && !wu_solid_top(sim, type)) {
                /* Main.NewText "BedObstructed" Player.cs:44993. dedServ no-op. */
                return 0;
            }
        }
    }
    if (!start_room_check(sim, x, y - 1))
        return 0;
    return 1;
}

/* Player.CheckSpawn Player.cs:44964. */
/* Player.CheckSpawn Player.cs:44964. Shared with death.c / recall.c Spawn. */
int tr_player_check_spawn(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint8_t flag;
    int result;

    flag = sim->world.tile_solid[TR_TILE_TENT_SOLID];
    sim->world.tile_solid[TR_TILE_TENT_SOLID] = 1;
    result = check_spawn_internal(sim, x, y);
    sim->world.tile_solid[TR_TILE_TENT_SOLID] = flag;
    return result;
}

/* Player.FindSpawn Player.cs:45005. */
static void find_spawn(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;

    for (i = 0; i < 200; i++) {
        if (p->sp_n[i] < 0) {
            p->spawn_x = -1;
            p->spawn_y = -1;
            break;
        }
        if (intern_eq(sim, p->sp_n[i], sim->world.world_name)
            && p->sp_i[i] == sim->world.world_id) {
            p->spawn_x = p->sp_x[i];
            p->spawn_y = p->sp_y[i];
            break;
        }
    }
}

static tr_ck_value_t *player_named(tr_tick_sim_t *sim, int32_t slot, const char *name)
{
    tr_ck_value_t *obj;
    int32_t i;

    if (!sim || !sim->ck || !name)
        return NULL;
    if (slot < 0 || slot >= sim->ck->players.count)
        return NULL;
    obj = &sim->ck->players.objects[slot];
    if (obj->kind != TR_CK_KIND_OBJECT)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

/* scalar_out leaves STRING values in place when intern idx is -1 (projectile
 * miscText). RemoveSpawn needs a real C# null, so patch the checkpoint array. */
static void store_sp_n_null(tr_tick_sim_t *sim, int32_t slot, int32_t index)
{
    tr_ck_value_t *arr;

    arr = player_named(sim, slot, "spN");
    if (!arr || arr->kind != TR_CK_KIND_ARRAY)
        return;
    if (index < 0 || index >= arr->n)
        return;
    arr->u.seq.items[index].kind = TR_CK_KIND_NULL;
}

/* Player.RemoveSpawn Player.cs:45022. */
static void remove_spawn(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot)
{
    int32_t i;
    int32_t j;

    p->spawn_x = -1;
    p->spawn_y = -1;
    for (i = 0; i < 200 && p->sp_n[i] >= 0; i++) {
        if (intern_eq(sim, p->sp_n[i], sim->world.world_name)
            && p->sp_i[i] == sim->world.world_id) {
            for (j = i; j < 199; j++) {
                p->sp_n[j] = p->sp_n[j + 1];
                p->sp_i[j] = p->sp_i[j + 1];
                p->sp_x[j] = p->sp_x[j + 1];
                p->sp_y[j] = p->sp_y[j + 1];
            }
            p->sp_n[199] = -1;
            p->sp_i[199] = 0;
            p->sp_x[199] = 0;
            p->sp_y[199] = 0;
            for (j = i; j < 200; j++) {
                if (p->sp_n[j] < 0)
                    store_sp_n_null(sim, slot, j);
            }
            break;
        }
    }
}

/* Player.ChangeSpawn Player.cs 45051-45085. */
static void change_spawn(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x,
                         int32_t y)
{
    int32_t i;
    int32_t num;
    int32_t num2;

    for (i = 0; i < 200 && p->sp_n[i] >= 0; i++) {
        if (intern_eq(sim, p->sp_n[i], sim->world.world_name)
            && p->sp_i[i] == sim->world.world_id) {
            for (num = i; num > 0; num--) {
                p->sp_n[num] = p->sp_n[num - 1];
                p->sp_i[num] = p->sp_i[num - 1];
                p->sp_x[num] = p->sp_x[num - 1];
                p->sp_y[num] = p->sp_y[num - 1];
            }
            p->sp_n[0] = sim->world.world_name;
            p->sp_i[0] = sim->world.world_id;
            p->sp_x[0] = x;
            p->sp_y[0] = y;
            find_spawn(sim, p);
            return;
        }
    }
    for (num2 = 199; num2 > 0; num2--) {
        if (p->sp_n[num2 - 1] >= 0) {
            p->sp_n[num2] = p->sp_n[num2 - 1];
            p->sp_i[num2] = p->sp_i[num2 - 1];
            p->sp_x[num2] = p->sp_x[num2 - 1];
            p->sp_y[num2] = p->sp_y[num2 - 1];
        }
    }
    p->sp_n[0] = sim->world.world_name;
    p->sp_i[0] = sim->world.world_id;
    p->sp_x[0] = x;
    p->sp_y[0] = y;
    find_spawn(sim, p);
}

/* Player.IsHoveringOverABottomSideOfABed Player.cs:26945. */
static int hovering_bottom_side(const tr_world_t *w, int32_t my_x, int32_t my_y)
{
    int16_t frame_x;
    int flag;
    int flag2;

    frame_x = tile_frame_x(w, my_x, my_y);
    flag = frame_x / 72 == 1;
    flag2 = frame_x % 72 < 36;
    if (flag)
        flag2 = !flag2;
    return flag2;
}

/* Player.IsWithinSnappngRangeToTile Player.cs:14754. */
static int within_snapping(const tr_tick_player_t *p, int32_t x, int32_t y,
                           int32_t distance)
{
    float dx;
    float dy;
    float cx;
    float by;

    cx = p->position.x + (float)p->width * 0.5f;
    by = p->position.y + (float)p->height;
    dx = (float)(x * 16 + 8) - cx;
    dy = (float)(y * 16 + 8) - (by - 16.0f);
    return sqrtf(dx * dx + dy * dy) <= (float)distance;
}

/* Player.cs:27184-27307 bed cursor item. */
static int32_t bed_cursor_icon(int32_t num)
{
    static const int32_t k_icon[] = {
        224, 644, 645, 646, 920, 1470, 1471, 1472, 1473, 1719, 1720, 1721, 1722,
        2066, 2067, 2068, 2069, 2070, 2071, 2139, 2140, 2231, 2520, 2538, 2553,
        2568, 2669, 2811, 3162, 3164, 3163, 3897, 3932, 3959, 4146, 4167, 4188,
        4209, 4299, 4567, 5149, 5170, 5191
    };
    if (num >= 0 && num < (int32_t)(sizeof(k_icon) / sizeof(k_icon[0])))
        return k_icon[num];
    return 646;
}

static int mouse_over_bed(tr_tick_sim_t *sim, tr_tick_player_t *p,
                          int32_t my_x, int32_t my_y)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t num;

    if (!hovering_bottom_side(w, my_x, my_y)) {
        if (within_snapping(p, my_x, my_y, 96)) {
            p->no_throw = 2;
            p->cursor_item_icon_enabled = 1;
            p->cursor_item_icon_id = 5013;
        }
        return TR_TICK_OK;
    }
    p->no_throw = 2;
    p->cursor_item_icon_enabled = 1;
    num = (int32_t)tile_frame_y(w, my_x, my_y) / 36;
    p->cursor_item_icon_id = bed_cursor_icon(num);
    return TR_TICK_OK;
}

int tr_player_bed_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t my_x, int32_t my_y)
{
    const tr_world_t *w;
    uint16_t type;

    if (my_x != sim->world.player_tile_target_x
        || my_y != sim->world.player_tile_target_y)
        return TR_TICK_OK;
    w = &sim->ck->world;
    if (!tile_in(w, my_x, my_y) || !tile_active(w, my_x, my_y))
        return TR_TICK_OK;
    type = tile_type_at(w, my_x, my_y);
    if (type == TR_TILE_BED)
        return mouse_over_bed(sim, p, my_x, my_y);
    return TR_TICK_OK;
}

static int bed_use_arm(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot,
                       int32_t my_x, int32_t my_y, int *flag2)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t num30;
    int32_t num31;
    int32_t num32;
    int32_t num33;

    *flag2 = 1;
    num30 = my_x;
    num31 = my_y;
    num30 += (int32_t)tile_frame_x(w, my_x, my_y) / 18 * -1;
    if ((int32_t)tile_frame_x(w, my_x, my_y) >= 72) {
        num30 += 4;
        num30++;
    } else {
        num30 += 2;
    }
    num32 = (int32_t)tile_frame_y(w, my_x, my_y) / 18;
    num33 = 0;
    while (num32 > 1) {
        num32 -= 2;
        num33++;
    }
    num31 -= num32;
    num31 += 2;
    (void)num33;
    if (!hovering_bottom_side(w, my_x, my_y)) {
        if (within_snapping(p, my_x, my_y, 96)) {
            *flag2 = 1;
            /* GamepadEnableGrappleCooldown, sleeping.StartSleeping
             * Player.cs 26411-26412. */
            p->quick_grapple_cooldown = 3;
            return tr_player_start_sleeping(sim, p, my_x, my_y);
        }
        return TR_TICK_OK;
    }
    find_spawn(sim, p);
    if (p->spawn_x == num30 && p->spawn_y == num31) {
        remove_spawn(sim, p, slot);
        /* Main.NewText SpawnPointRemoved Player.cs:26419. dedServ no-op. */
    } else if (tr_player_check_spawn(sim, num30, num31)) {
        change_spawn(sim, p, num30, num31);
        /* Main.NewText SpawnPointSet Player.cs:26423. dedServ no-op. */
    }
    return TR_TICK_OK;
}

int tr_player_bed_tile_use(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot,
                           int32_t my_x, int32_t my_y, int *flag2)
{
    const tr_world_t *w;
    uint16_t type;

    w = &sim->ck->world;
    if (!tile_in(w, my_x, my_y) || !tile_active(w, my_x, my_y))
        return TR_TICK_OK;
    type = tile_type_at(w, my_x, my_y);
    if (type != TR_TILE_BED)
        return TR_TICK_OK;
    return bed_use_arm(sim, p, slot, my_x, my_y, flag2);
}

