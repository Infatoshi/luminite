#include "terraria/cave_house.h"

#include <string.h>

#include "terraria/gen_action.h"
#include "terraria/gen_shape.h"
#include "terraria/rng_stream.h"
#include "terraria/shape_data.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_structure_map.h"
#include "terraria/worldgen_tile_core.h"

#define TR_STATE_WIRE_RED UINT32_C(0x10000000)

enum {
    TR_HOUSE_WOOD = 0,
    TR_HOUSE_ICE = 1,
    TR_HOUSE_DESERT = 2,
    TR_HOUSE_JUNGLE = 3,
    TR_HOUSE_MUSHROOM = 4,
    TR_HOUSE_GRANITE = 5,
    TR_HOUSE_MARBLE = 6,
    TR_HOUSE_TYPE_COUNT = 7,
    TR_HOUSE_SCANNER_TYPES = 12,
    TR_HOUSE_BLACKLIST_LEN = 693,
    TR_HOUSE_STAIR_SLOT = 0,
    TR_HOUSE_ROOM_CAP = 3,
    SITE_HOUSE_TENTH_TILE = 6001,
    SITE_HOUSE_TENTH_RAINBOW = 6002
};

typedef struct {
    int32_t type;
    uint16_t tile_type;
    uint16_t wall_type;
    uint16_t beam_type;
    int32_t platform_style;
    int32_t door_style;
    int32_t table_style;
    int uses_tables2;
    int32_t workbench_style;
    int32_t piano_style;
    int32_t bookcase_style;
    int32_t chair_style;
    int32_t chest_style;
    int uses_containers2;
    double chest_chance;
} tr_house_builder_t;

typedef struct {
    uint16_t tile_type;
    int32_t style;
} tr_painting_entry_t;

static const uint16_t k_skip_wall_aging[5] = { 245, 246, 240, 241, 242 };
static const uint16_t k_wood_clear_tiles[3] = { 30, 321, 158 };
static const int32_t k_house_pick_order[TR_HOUSE_TYPE_COUNT] = {
    TR_HOUSE_WOOD, TR_HOUSE_JUNGLE, TR_HOUSE_MUSHROOM, TR_HOUSE_ICE,
    TR_HOUSE_DESERT, TR_HOUSE_GRANITE, TR_HOUSE_MARBLE
};
static const uint16_t k_scanner_ids[TR_HOUSE_SCANNER_TYPES] = {
    0, 59, 147, 1, 161, 53, 396, 397, 368, 367, 60, 70
};
static const int32_t k_statue_traps[4] = { 4, 7, 10, 18 };

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int cond_is_solid(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int solid;

    if (!tr_worldgen_in_world_sim(sim, x, y, 10))
        return 0;
    if (!in_array(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id))
        return 0;
    solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[id]);
    if (solid < 0)
        solid = tr_worldgen_tbl_solid((int32_t)w->tile_type[id]);
    return solid ? 1 : 0;
}

static int search_down_solid(const tr_worldgen_sim_t *sim, tr_point_i32_t origin,
                             int32_t max_dist, tr_point_i32_t *out)
{
    int32_t i;
    int32_t y;

    for (i = 0; i < max_dist; i++) {
        y = origin.y + i;
        if (y >= sim->identity.max_tiles_y)
            break;
        if (cond_is_solid(sim, origin.x, y)) {
            out->x = origin.x;
            out->y = y;
            return 1;
        }
    }
    return 0;
}

static int search_left_solid(const tr_worldgen_sim_t *sim, tr_point_i32_t origin,
                             int32_t max_dist, tr_point_i32_t *out)
{
    int32_t i;

    for (i = 0; i < max_dist; i++) {
        if (cond_is_solid(sim, origin.x - i, origin.y)) {
            out->x = origin.x - i;
            out->y = origin.y;
            return 1;
        }
    }
    return 0;
}

static int search_right_solid(const tr_worldgen_sim_t *sim, tr_point_i32_t origin,
                              int32_t max_dist, tr_point_i32_t *out)
{
    int32_t i;

    for (i = 0; i < max_dist; i++) {
        if (cond_is_solid(sim, origin.x + i, origin.y)) {
            out->x = origin.x + i;
            out->y = origin.y;
            return 1;
        }
    }
    return 0;
}

static int search_up_solid(const tr_worldgen_sim_t *sim, tr_point_i32_t origin,
                           int32_t max_dist, tr_point_i32_t *out)
{
    int32_t i;

    for (i = 0; i < max_dist; i++) {
        if (cond_is_solid(sim, origin.x, origin.y - i)) {
            out->x = origin.x;
            out->y = origin.y - i;
            return 1;
        }
    }
    return 0;
}

static int area_or_not_solid(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             int32_t width, int32_t height)
{
    int32_t i;
    int32_t j;

    for (i = x; i < x + width; i++) {
        for (j = y; j < y + height; j++) {
            if (cond_is_solid(sim, i, j))
                return 0;
        }
    }
    return 1;
}

static int find_vertical_exit(tr_worldgen_sim_t *sim, tr_rect_i32_t wall,
                              int is_up, int32_t *exit_x)
{
    int32_t max_dist = wall.width - 3;
    int32_t start_x = wall.x + wall.width - 3;
    int32_t base_y = wall.y + (is_up ? -5 : 0);
    int32_t s;

    for (s = 0; s < max_dist; s++) {
        if (area_or_not_solid(sim, start_x - s, base_y, 3, 5)) {
            *exit_x = start_x - s;
            return 1;
        }
    }
    return 0;
}

static int find_side_exit(tr_worldgen_sim_t *sim, tr_rect_i32_t wall, int is_left,
                          int32_t *exit_y)
{
    int32_t max_dist = wall.height - 3;
    int32_t start_y = wall.y + wall.height - 3;
    int32_t base_x = wall.x + (is_left ? -4 : 0);
    int32_t s;

    for (s = 0; s < max_dist; s++) {
        if (area_or_not_solid(sim, base_x, start_y - s, 4, 3)) {
            *exit_y = start_y - s;
            return 1;
        }
    }
    return 0;
}

static void find_room(const tr_worldgen_sim_t *sim, tr_point_i32_t origin,
                      tr_rect_i32_t *out)
{
    tr_point_i32_t left;
    tr_point_i32_t right;
    tr_point_i32_t up_l;
    tr_point_i32_t up_r;
    int32_t width;
    int32_t height;
    int32_t max_h;

    if (!search_left_solid(sim, origin, 25, &left)) {
        left.x = origin.x - 25;
        left.y = origin.y;
    }
    if (!search_right_solid(sim, origin, 25, &right)) {
        right.x = origin.x + 25;
        right.y = origin.y;
    }
    width = clamp_i32(right.x - left.x, 15, 30);
    if (origin.x - left.x > right.x - origin.x) {
        out->x = left.x;
        out->width = width;
    } else {
        out->width = width;
        out->x = right.x - width;
    }
    if (!search_up_solid(sim, left, 10, &up_l)) {
        up_l.x = origin.x;
        up_l.y = origin.y - 10;
    }
    if (!search_up_solid(sim, right, 10, &up_r)) {
        up_r.x = origin.x;
        up_r.y = origin.y - 10;
    }
    max_h = origin.y - up_l.y;
    if (origin.y - up_r.y > max_h)
        max_h = origin.y - up_r.y;
    height = clamp_i32(max_h, 8, 12);
    out->height = height;
    out->y = origin.y - height;
}

static double room_solid_pct(tr_worldgen_sim_t *sim, tr_rect_i32_t room)
{
    int32_t solid = 0;
    int32_t total = room.width * room.height;
    int32_t x;
    int32_t y;
    int sloped;

    if (total <= 0)
        return 0.0;
    for (x = room.x; x < room.x + room.width; x++) {
        for (y = room.y; y < room.y + room.height; y++) {
            if (!in_array(sim->world, x, y))
                continue;
            sloped = tr_worldgen_solid_or_sloped_tile(sim, x, y);
            if (sloped > 0)
                solid++;
        }
    }
    return (double)solid / (double)total;
}

static void init_blacklist(uint8_t *tiles)
{
    memset(tiles, 1, TR_HOUSE_BLACKLIST_LEN);
    tiles[225] = 0;
    tiles[41] = 0;
    tiles[43] = 0;
    tiles[44] = 0;
    tiles[226] = 0;
    tiles[203] = 0;
    tiles[112] = 0;
    tiles[25] = 0;
    tiles[151] = 0;
    tiles[21] = 0;
    tiles[467] = 0;
}

static int room_has_lava(const tr_worldgen_sim_t *sim, tr_rect_i32_t room)
{
    const tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;

    for (i = 0; i < room.width + 4; i++) {
        for (j = 0; j < room.height + 4; j++) {
            int32_t x = room.x - 2 + i;
            int32_t y = room.y - 2 + j;
            size_t id;

            if (!in_array(w, x, y))
                continue;
            id = tr_tile_id(w, x, y);
            if (w->liquid[id].amount > 0
                && (w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == TR_LIQUID_LAVA)
                return 1;
        }
    }
    return 0;
}

static tr_house_builder_t builder_for(tr_worldgen_sim_t *sim, int32_t type)
{
    tr_house_builder_t b;

    memset(&b, 0, sizeof(b));
    b.type = type;
    b.chest_chance = 1.0;
    switch (type) {
    case TR_HOUSE_WOOD:
        b.tile_type = 30;
        b.wall_type = 27;
        b.beam_type = 124;
        b.chest_style = 1;
        /* WoodHouseBuilder.cs 15-25. getGoodWorld is fail-closed. */
        if (sim->identity.tenth_anniversary
            && tr_rng_next_max(&sim->gen_rand, 2, SITE_HOUSE_TENTH_TILE) == 0) {
            b.tile_type = 160;
            b.wall_type = 44;
        }
        break;
    case TR_HOUSE_ICE:
        b.tile_type = 321;
        b.wall_type = 149;
        b.beam_type = 574;
        b.platform_style = 19;
        b.door_style = 30;
        b.table_style = 28;
        b.workbench_style = 23;
        b.piano_style = 23;
        b.bookcase_style = 25;
        b.chair_style = 30;
        b.chest_style = 11;
        break;
    case TR_HOUSE_DESERT:
        b.tile_type = 396;
        b.wall_type = 187;
        b.beam_type = 577;
        b.platform_style = 42;
        b.door_style = 43;
        b.table_style = 7;
        b.uses_tables2 = 1;
        b.workbench_style = 39;
        b.piano_style = 38;
        b.bookcase_style = 39;
        b.chair_style = 43;
        b.chest_style = 10;
        b.uses_containers2 = 1;
        break;
    case TR_HOUSE_JUNGLE:
        b.tile_type = 158;
        b.wall_type = 42;
        b.beam_type = 575;
        b.platform_style = 2;
        b.door_style = 2;
        b.table_style = 2;
        b.workbench_style = 2;
        b.piano_style = 2;
        b.bookcase_style = 12;
        b.chair_style = 3;
        b.chest_style = 8;
        break;
    case TR_HOUSE_MUSHROOM:
        b.tile_type = 190;
        b.wall_type = 74;
        b.beam_type = 578;
        b.platform_style = 18;
        b.door_style = 6;
        b.table_style = 27;
        b.workbench_style = 7;
        b.piano_style = 22;
        b.bookcase_style = 24;
        b.chair_style = 9;
        b.chest_style = 32;
        break;
    case TR_HOUSE_GRANITE:
        b.tile_type = 369;
        b.wall_type = 181;
        b.beam_type = 576;
        b.platform_style = 28;
        b.door_style = 34;
        b.table_style = 33;
        b.workbench_style = 29;
        b.piano_style = 28;
        b.bookcase_style = 30;
        b.chair_style = 34;
        b.chest_style = 50;
        break;
    case TR_HOUSE_MARBLE:
        b.tile_type = 357;
        b.wall_type = 179;
        b.beam_type = 561;
        b.platform_style = 29;
        b.door_style = 35;
        b.table_style = 34;
        b.workbench_style = 30;
        b.piano_style = 29;
        b.bookcase_style = 31;
        b.chair_style = 35;
        b.chest_style = 51;
        break;
    default:
        break;
    }
    return b;
}

static int gen_rect(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t w,
                    int32_t h, const tr_gen_action_t *action)
{
    tr_gen_shape_t shape;
    int rc;

    rc = tr_gen_shape_rectangle(&shape, w, h);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_world_utils_gen(sim, x, y, &shape, action);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

static int chain_idx(int idx)
{
    return idx;
}

static tr_painting_entry_t rand_house_picture_desert(tr_worldgen_sim_t *sim)
{
    int32_t num = tr_rng_next_max(&sim->gen_rand, 4, 0);
    tr_painting_entry_t e;

    if (num <= 1) {
        e.tile_type = 240;
        e.style = 63 + tr_rng_next_max(&sim->gen_rand, 6, 0);
    } else if (num == 2) {
        e.tile_type = 245;
        e.style = 7 + tr_rng_next_max(&sim->gen_rand, 2, 0);
    } else {
        e.tile_type = 242;
        e.style = 37 + tr_rng_next_max(&sim->gen_rand, 6, 0);
    }
    return e;
}

static tr_painting_entry_t rand_house_picture(tr_worldgen_sim_t *sim)
{
    int32_t num = tr_rng_next_max(&sim->gen_rand, 4, 0);
    int32_t style = 0;
    tr_painting_entry_t e;

    if (num >= 3 && tr_rng_next_max(&sim->gen_rand, 2, 0) != 0)
        num = tr_rng_next_max(&sim->gen_rand, 3, 0);
    if (num <= 1) {
        e.tile_type = 240;
        style = tr_rng_next_max(&sim->gen_rand, 15, 0);
        switch (style) {
        case 0: e.style = 26; break;
        case 1: e.style = 28; break;
        case 2: e.style = 20; break;
        case 3: e.style = 21; break;
        case 4: e.style = 22; break;
        case 5: e.style = 24; break;
        case 6: e.style = 25; break;
        case 7: e.style = 33; break;
        case 8: e.style = 34; break;
        case 9: e.style = 35; break;
        case 10: e.style = 76; break;
        case 11: e.style = 77; break;
        case 12: e.style = 78; break;
        case 13: e.style = 79; break;
        case 14: e.style = 82; break;
        default: e.style = style; break;
        }
        return e;
    }
    if (num == 2) {
        e.tile_type = 245;
        style = tr_rng_next_max(&sim->gen_rand, 9, 0);
        if (style == 0 && tr_rng_next_max(&sim->gen_rand, 3, 0) != 0)
            style = tr_rng_next_max(&sim->gen_rand, 9, 0);
        switch (style) {
        case 0: e.style = 0; break;
        case 1: e.style = 3; break;
        case 2: e.style = 5; break;
        case 3: e.style = 6; break;
        case 4: e.style = 14; break;
        case 5: {
            int32_t num3 = tr_rng_next_max(&sim->gen_rand, 4, 0);

            if (num3 == 0)
                e.style = 15;
            if (num3 == 1)
                e.style = 16;
            if (num3 == 2)
                e.style = 17;
            if (num3 == 3)
                e.style = 18;
            break;
        }
        case 6: e.style = 19; break;
        case 7: e.style = 20; break;
        case 8: e.style = 21; break;
        default: e.style = style; break;
        }
        return e;
    }
    e.tile_type = 246;
    style = tr_rng_next_max(&sim->gen_rand, 8, 0);
    switch (style) {
    case 0: e.style = 1; break;
    case 1: e.style = 30; break;
    case 2: e.style = 31; break;
    case 3: e.style = 32; break;
    case 4: e.style = 33; break;
    case 5: e.style = 34; break;
    case 6: e.style = 35; break;
    case 7: e.style = 36; break;
    default: e.style = style; break;
    }
    return e;
}

static void setup_statue_list(tr_worldgen_sim_t *sim)
{
    int32_t i;
    int32_t n = 0;

    for (i = 0; i < 44 && n < TR_WG_STATUE_LIST_MAX; i++) {
        sim->statue_list[n].x = 105;
        sim->statue_list[n].y = (int16_t)i;
        n++;
    }
    if (n > 34) {
        sim->statue_list[34].x = 349;
        sim->statue_list[34].y = 0;
    }
    if (n > 43)
        sim->statue_list[43].y = 50;
    {
        static const int16_t extra[] = {
            63, 64, 65, 66, 68, 69, 70, 71, 72, 73, 75, 51, 52, 53, 54, 55,
            56, 57, 58, 59, 60, 61, 62, 77, 78, 67, 74, 37, 2
        };

        for (i = 0; i < (int32_t)(sizeof(extra) / sizeof(extra[0]))
             && n < TR_WG_STATUE_LIST_MAX; i++) {
            sim->statue_list[n].x = 105;
            sim->statue_list[n].y = extra[i];
            n++;
        }
    }
    sim->statue_count = n;
}

static int statue_has_trap(int32_t idx)
{
    int32_t i;

    for (i = 0; i < 4; i++) {
        if (k_statue_traps[i] == idx)
            return 1;
    }
    return 0;
}

static void place_wire(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;

    if (!in_array(w, x, y))
        return;
    id = tr_tile_id(w, x, y);
    w->state[id].bits |= TR_STATE_WIRE_RED;
}

static void wire_line(tr_world_t *w, int32_t x1, int32_t y1, int32_t x2,
                      int32_t y2)
{
    int32_t sx = x1;
    int32_t ex = x2;
    int32_t sy = y1;
    int32_t ey = y2;
    int32_t x;
    int32_t y;

    if (ex < sx) {
        int32_t t = sx;

        sx = ex;
        ex = t;
    }
    if (ey < sy) {
        int32_t t = sy;

        sy = ey;
        ey = t;
    }
    for (x = sx; x <= ex; x++)
        place_wire(w, x, y1);
    for (y = sy; y <= ey; y++)
        place_wire(w, x2, y);
}

static int place_statue_trap(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int rc;
    int st;

    for (i = -10; i <= 10; i++) {
        for (j = -10; j <= 10; j++) {
            int32_t tx = x + i;
            int32_t ty = y + j;
            size_t id2;

            if (!in_array(w, tx, ty) || !in_array(w, tx, ty + 1))
                continue;
            id2 = tr_tile_id(w, tx, ty);
            st = tr_worldgen_solid_tile2(sim, tx, ty + 1);
            if (st < 0)
                return st;
            if (!active_at(w, id2) && st
                && w->tile_type[tr_tile_id(w, tx, ty + 1)] != 162) {
                rc = tr_worldgen_place_tile(sim, tx, ty, 135, true, false, -1,
                                            0);
                if (rc < 0)
                    return rc;
                if (active_at(w, id2) && w->tile_type[id2] == 135) {
                    wire_line(w, x, y, tx, ty);
                    return TR_WG_OK;
                }
            }
        }
    }
    return TR_WG_OK;
}

static int age_room(tr_worldgen_sim_t *sim, const tr_house_builder_t *b,
                    tr_rect_i32_t rm)
{
    tr_gen_action_t a;
    int rc;
    uint16_t only[2];
    int above_surface = ((double)rm.y > sim->main_world_surface);

    switch (b->type) {
    case TR_HOUSE_WOOD: {
        int32_t cob;
        int32_t ncob = rm.width * rm.height / 16;

        for (cob = 0; cob < ncob; cob++) {
            int32_t x = tr_rng_next_range(&sim->gen_rand, 1, rm.width - 1, 0)
                + rm.x;
            int32_t y = tr_rng_next_range(&sim->gen_rand, 1, rm.height - 1, 0)
                + rm.y;

            tr_gen_action_init(&a);
            if (chain_idx(tr_gen_action_dither_default(&a)) < 0)
                return TR_WG_ERR_INVAL;
            if (chain_idx(tr_gen_action_blotches_xy(&a, 2, 2, 0.3)) < 0)
                return TR_WG_ERR_INVAL;
            if (chain_idx(tr_gen_action_is_empty(&a)) < 0)
                return TR_WG_ERR_INVAL;
            if (chain_idx(tr_gen_action_set_tile(&a, 51, 1, 1)) < 0)
                return TR_WG_ERR_INVAL;
            rc = gen_rect(sim, x, y, 2, 2, &a);
            if (rc < 0)
                return rc;
        }
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.85)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_wall(&a, b->wall_type)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_skip_tiles(&a, k_skip_wall_aging, 5)) < 0)
            return TR_WG_ERR_INVAL;
        if (above_surface) {
            if (chain_idx(tr_gen_action_clear_wall(&a, 1)) < 0)
                return TR_WG_ERR_INVAL;
        } else if (chain_idx(tr_gen_action_place_wall(&a, 2, 1)) < 0) {
            return TR_WG_ERR_INVAL;
        }
        rc = gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.95)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tiles(&a, k_wood_clear_tiles, 3)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_clear_tile(&a, 1)) < 0)
            return TR_WG_ERR_INVAL;
        return gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
    }
    case TR_HOUSE_ICE:
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.6)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches(&a, 2, 0.6)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, b->tile_type)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_tile_keep_wall(&a, 161, 1, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_dither(&a, 0.8)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_tile_keep_wall(&a, 147, 1, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, 161)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_stalagtite(&a)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, 161)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_stalagtite(&a)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y + rm.height - 1, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.85)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches(&a, 2, 0.8)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_skip_tiles(&a, k_skip_wall_aging, 5)) < 0)
            return TR_WG_ERR_INVAL;
        if (above_surface) {
            if (chain_idx(tr_gen_action_clear_wall(&a, 1)) < 0)
                return TR_WG_ERR_INVAL;
        } else if (chain_idx(tr_gen_action_place_wall(&a, 40, 1)) < 0) {
            return TR_WG_ERR_INVAL;
        }
        return gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
    case TR_HOUSE_DESERT:
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.8)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches(&a, 2, 0.2)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, b->tile_type)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_tile_keep_wall(&a, 396, 1, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_dither_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_tile_keep_wall(&a, 397, 1, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
        if (rc < 0)
            return rc;
        only[0] = 397;
        only[1] = 396;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tiles(&a, only, 2)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_stalagtite(&a)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tiles(&a, only, 2)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_stalagtite(&a)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y + rm.height - 1, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.8)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_wall(&a, b->wall_type)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_place_wall(&a, 216, 1)) < 0)
            return TR_WG_ERR_INVAL;
        return gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
    case TR_HOUSE_JUNGLE:
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.6)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches(&a, 2, 0.6)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, b->tile_type)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_tile_keep_wall(&a, 60, 1, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_dither(&a, 0.8)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_tile_keep_wall(&a, 59, 1, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, 60)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_is_empty(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_vines(&a, 3, rm.height, 62)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, 60)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_is_empty(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_vines(&a, 3, rm.height, 62)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y + rm.height - 1, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.85)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_place_wall(&a, 64, 1)) < 0)
            return TR_WG_ERR_INVAL;
        return gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
    case TR_HOUSE_GRANITE:
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.6)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches(&a, 2, 0.6)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, b->tile_type)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_tile_keep_wall(&a, 368, 1, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.8)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, 368)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_stalagtite(&a)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.8)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, 368)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_stalagtite(&a)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y + rm.height - 1, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.85)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_place_wall(&a, 180, 1)) < 0)
            return TR_WG_ERR_INVAL;
        return gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
    case TR_HOUSE_MARBLE:
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.6)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches(&a, 2, 0.6)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, b->tile_type)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_tile_keep_wall(&a, 367, 1, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.8)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, 367)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_stalagtite(&a)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.8)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, 367)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_stalagtite(&a)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y + rm.height - 1, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.85)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_place_wall(&a, 178, 1)) < 0)
            return TR_WG_ERR_INVAL;
        return gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
    case TR_HOUSE_MUSHROOM:
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.7)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches(&a, 2, 0.5)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, b->tile_type)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_tile_keep_wall(&a, 70, 1, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.6)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, 70)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, -1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_is_empty(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_tile(&a, 71, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.6)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_only_tile(&a, 70)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_offset(&a, 0, -1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_is_empty(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_tile(&a, 71, 0, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y + rm.height - 1, rm.width - 2, 1, &a);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&a);
        if (chain_idx(tr_gen_action_dither(&a, 0.85)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_blotches_default(&a)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_clear_wall(&a, 0)) < 0)
            return TR_WG_ERR_INVAL;
        return gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &a);
    default:
        return TR_WG_ERR_UNIMPLEMENTED;
    }
}

static int fill_rooms(tr_worldgen_sim_t *sim, const tr_house_builder_t *b,
                      const tr_rect_i32_t *rooms, int32_t nrooms)
{
    tr_world_t *w = sim->world;
    tr_point_i32_t choices[7];
    int32_t r;
    int rc;

    choices[0].x = b->uses_tables2 ? 469 : 14;
    choices[0].y = b->table_style;
    choices[1].x = 16;
    choices[1].y = 0;
    choices[2].x = 18;
    choices[2].y = b->workbench_style;
    choices[3].x = 86;
    choices[3].y = 0;
    choices[4].x = 87;
    choices[4].y = b->piano_style;
    choices[5].x = 94;
    choices[5].y = 0;
    choices[6].x = 101;
    choices[6].y = b->bookcase_style;

    for (r = 0; r < nrooms; r++) {
        tr_rect_i32_t rm = rooms[r];
        int32_t num = rm.width / 8;
        int32_t num2 = rm.width / (num + 1);
        int32_t num3 = tr_rng_next_max(&sim->gen_rand, 2, 0);
        int32_t f;
        int32_t num6;

        for (f = 0; f < num; f++) {
            int32_t num4 = (f + 1) * num2 + rm.x;

            switch (f + num3 % 2) {
            case 0: {
                int32_t min_h = rm.height / 2;
                int32_t num5;
                tr_painting_entry_t pe;

                if (rm.height - 5 < min_h)
                    min_h = rm.height - 5;
                num5 = rm.y + min_h;
                pe = (b->type == TR_HOUSE_DESERT)
                    ? rand_house_picture_desert(sim)
                    : rand_house_picture(sim);
                rc = tr_worldgen_place_tile(sim, num4, num5, pe.tile_type, true,
                                            false, -1, pe.style);
                if (rc < 0) {
                    return rc;
                }
                break;
            }
            case 1: {
                int32_t num5 = rm.y + 1;
                int32_t ch_style = tr_rng_next_max(&sim->gen_rand, 6, 0);
                int32_t j_off;
                int32_t k_off;

                rc = tr_worldgen_place_tile(sim, num4, num5, 34, true, false, -1,
                                            ch_style);
                if (rc < 0) {
                    return rc;
                }
                for (j_off = -1; j_off < 2; j_off++) {
                    for (k_off = 0; k_off < 3; k_off++) {
                        if (in_array(w, j_off + num4, k_off + num5)) {
                            size_t cid = tr_tile_id(w, j_off + num4,
                                                    k_off + num5);

                            w->state[cid].frame_x = (int16_t)(
                                w->state[cid].frame_x + 54);
                        }
                    }
                }
                break;
            }
            default:
                break;
            }
        }
        num6 = rm.width / 8 + 3;
        setup_statue_list(sim);
        while (num6 > 0) {
            int32_t num7 = tr_rng_next_max(&sim->gen_rand, rm.width - 3, 0) + 1
                + rm.x;
            int32_t num8 = rm.y + rm.height - 2;
            int32_t pick = tr_rng_next_max(&sim->gen_rand, 4, 0);

            switch (pick) {
            case 0:
                rc = tr_worldgen_place_small_pile(
                    sim, num7, num8,
                    tr_rng_next_range(&sim->gen_rand, 31, 34, 0), 1, 185);
                if (rc < 0) {
                    return rc;
                }
                break;
            case 1:
                rc = tr_worldgen_place_tile(
                    sim, num7, num8, 186, true, false, -1,
                    tr_rng_next_range(&sim->gen_rand, 22, 26, 0));
                if (rc < 0) {
                    return rc;
                }
                break;
            case 2: {
                int32_t num9 = tr_rng_next_range(&sim->gen_rand, 2,
                                                 sim->statue_count, 0);

                if (num9 < 0 || num9 >= sim->statue_count)
                    return TR_WG_ERR_RANGE;
                rc = tr_worldgen_place_tile(
                    sim, num7, num8, sim->statue_list[num9].x, true, false, -1,
                    sim->statue_list[num9].y);
                if (rc < 0) {
                    return rc;
                }
                if (statue_has_trap(num9)) {
                    rc = place_statue_trap(sim, num7, num8);
                    if (rc < 0)
                        return rc;
                }
                break;
            }
            case 3: {
                int32_t cidx = tr_rng_next_max(&sim->gen_rand, 7, 0);

                rc = tr_worldgen_place_tile(sim, num7, num8,
                                            (uint16_t)choices[cidx].x, true,
                                            false, -1, choices[cidx].y);
                if (rc < 0) {
                    return rc;
                }
                break;
            }
            default:
                break;
            }
            num6--;
        }
    }
    return TR_WG_OK;
}

static int place_chests(tr_worldgen_sim_t *sim, const tr_house_builder_t *b,
                        const tr_rect_i32_t *rooms, int32_t nrooms)
{
    int flag = 0;
    int32_t r;
    int rc;
    int pl;

    if (tr_rng_next_double(&sim->gen_rand, 0) > b->chest_chance)
        return TR_WG_OK;
    for (r = 0; r < nrooms; r++) {
        tr_rect_i32_t rm = rooms[r];
        int32_t num = rm.height - 1 + rm.y;
        int below = num > (int32_t)sim->main_world_surface;
        uint16_t chest_type = (uint16_t)((below && b->uses_containers2) ? 467
                                                                       : 21);
        int32_t style = below ? b->chest_style : 0;
        int32_t attempt;
        int32_t col;

        for (attempt = 0; attempt < 10; attempt++) {
            int32_t cx = tr_rng_next_range(&sim->gen_rand, 2, rm.width - 2, 0)
                + rm.x;

            pl = 0;
            rc = tr_worldgen_add_buried_chest(sim, sim->chests, cx, num, 0, 0,
                                              style, 0, chest_type, &pl);
            if (rc != TR_WG_OK) {
                return rc;
            }
            if (pl) {
                flag = 1;
                break;
            }
        }
        if (flag)
            break;
        for (col = rm.x + 2; col <= rm.x + rm.width - 2; col++) {
            pl = 0;
            rc = tr_worldgen_add_buried_chest(sim, sim->chests, col, num, 0, 0,
                                              style, 0, chest_type, &pl);
            if (rc != TR_WG_OK)
                return rc;
            if (pl) {
                flag = 1;
                break;
            }
        }
        if (flag)
            break;
    }
    if (!flag) {
        for (r = 0; r < nrooms; r++) {
            tr_rect_i32_t rm = rooms[r];
            int32_t num3 = rm.y - 1;
            int below = num3 > (int32_t)sim->main_world_surface;
            uint16_t chest_type = (uint16_t)((below && b->uses_containers2)
                                                 ? 467
                                                 : 21);
            int32_t style = below ? b->chest_style : 0;
            int32_t attempt;
            int32_t col;

            for (attempt = 0; attempt < 10; attempt++) {
                int32_t cx = tr_rng_next_range(&sim->gen_rand, 2, rm.width - 2,
                                               0)
                    + rm.x;

                pl = 0;
                rc = tr_worldgen_add_buried_chest(sim, sim->chests, cx, num3, 0,
                                                  0, style, 0, chest_type, &pl);
                if (rc != TR_WG_OK)
                    return rc;
                if (pl) {
                    flag = 1;
                    break;
                }
            }
            if (flag)
                break;
            for (col = rm.x + 2; col <= rm.x + rm.width - 2; col++) {
                pl = 0;
                rc = tr_worldgen_add_buried_chest(sim, sim->chests, col, num3, 0,
                                                  0, style, 0, chest_type, &pl);
                if (rc != TR_WG_OK)
                    return rc;
                if (pl) {
                    flag = 1;
                    break;
                }
            }
            if (flag)
                break;
        }
    }
    if (flag)
        return TR_WG_OK;
    {
        int32_t m;

        for (m = 0; m < 1000; m++) {
            int32_t i2 = tr_rng_next_range(&sim->gen_rand, rooms[0].x - 30,
                                           rooms[0].x + 30, 0);
            int32_t num5 = tr_rng_next_range(&sim->gen_rand, rooms[0].y - 30,
                                             rooms[0].y + 30, 0);
            int below = num5 > (int32_t)sim->main_world_surface;
            uint16_t chest_type = (uint16_t)((below && b->uses_containers2)
                                                 ? 467
                                                 : 21);
            int32_t style = below ? b->chest_style : 0;

            pl = 0;
            rc = tr_worldgen_add_buried_chest(sim, sim->chests, i2, num5, 0, 0,
                                              style, 0, chest_type, &pl);
            if (rc != TR_WG_OK)
                return rc;
            if (pl)
                break;
        }
    }
    return TR_WG_OK;
}

static int place_bast(tr_worldgen_sim_t *sim, const tr_rect_i32_t *rooms,
                      int32_t nrooms)
{
    tr_world_t *w = sim->world;
    int flag = 0;
    int32_t r;
    int rc;

    if (sim->extra_bast_statue_count >= sim->extra_bast_statue_count_max)
        return TR_WG_OK;
    for (r = 0; r < nrooms; r++) {
        tr_rect_i32_t rm = rooms[r];
        int32_t num = rm.height - 2 + rm.y;
        int32_t attempt;
        int32_t col;

        for (attempt = 0; attempt < 10; attempt++) {
            int32_t num2 = tr_rng_next_range(&sim->gen_rand, 2, rm.width - 2, 0)
                + rm.x;

            rc = tr_worldgen_place_tile(sim, num2, num, 506, true, true, -1, 0);
            if (rc < 0)
                return rc;
            if (in_array(w, num2, num)
                && active_at(w, tr_tile_id(w, num2, num))
                && w->tile_type[tr_tile_id(w, num2, num)] == 506) {
                flag = 1;
                break;
            }
        }
        if (flag)
            break;
        for (col = rm.x + 2; col <= rm.x + rm.width - 2; col++) {
            rc = tr_worldgen_place_tile(sim, col, num, 506, true, true, -1, 0);
            if (rc < 0)
                return rc;
            if (rc > 0) {
                flag = 1;
                break;
            }
        }
        if (flag)
            break;
    }
    if (!flag) {
        for (r = 0; r < nrooms; r++) {
            tr_rect_i32_t rm = rooms[r];
            int32_t num3 = rm.y - 1;
            int32_t attempt;
            int32_t col;

            for (attempt = 0; attempt < 10; attempt++) {
                int32_t num4 = tr_rng_next_range(&sim->gen_rand, 2,
                                                 rm.width - 2, 0)
                    + rm.x;

                rc = tr_worldgen_place_tile(sim, num4, num3, 506, true, true, -1,
                                            0);
                if (rc < 0)
                    return rc;
                if (in_array(w, num4, num3)
                    && active_at(w, tr_tile_id(w, num4, num3))
                    && w->tile_type[tr_tile_id(w, num4, num3)] == 506) {
                    flag = 1;
                    break;
                }
            }
            if (flag)
                break;
            for (col = rm.x + 2; col <= rm.x + rm.width - 2; col++) {
                rc = tr_worldgen_place_tile(sim, col, num3, 506, true, true, -1,
                                            0);
                if (rc < 0)
                    return rc;
                if (rc > 0) {
                    flag = 1;
                    break;
                }
            }
            if (flag)
                break;
        }
    }
    if (flag)
        sim->extra_bast_statue_count++;
    return TR_WG_OK;
}

static int place_biome_tool(tr_worldgen_sim_t *sim, tr_cave_house_context_t *ctx,
                            const tr_house_builder_t *b,
                            const tr_rect_i32_t *rooms, int32_t nrooms)
{
    tr_world_t *w = sim->world;
    int32_t r;
    int rc;

    if (b->type == TR_HOUSE_JUNGLE
        && ctx->sharpener_count < tr_rng_next_range(&sim->gen_rand, 2, 5, 0)) {
        int flag = 0;

        for (r = 0; r < nrooms; r++) {
            tr_rect_i32_t rm = rooms[r];
            int32_t num = rm.height - 2 + rm.y;
            int32_t attempt;
            int32_t col;

            for (attempt = 0; attempt < 10; attempt++) {
                int32_t num2 = tr_rng_next_range(&sim->gen_rand, 2,
                                                 rm.width - 2, 0)
                    + rm.x;

                rc = tr_worldgen_place_tile(sim, num2, num, 377, true, true, -1,
                                            0);
                if (rc < 0)
                    return rc;
                if (in_array(w, num2, num)
                    && active_at(w, tr_tile_id(w, num2, num))
                    && w->tile_type[tr_tile_id(w, num2, num)] == 377) {
                    flag = 1;
                    break;
                }
            }
            if (flag)
                break;
            for (col = rm.x + 2; col <= rm.x + rm.width - 2; col++) {
                rc = tr_worldgen_place_tile(sim, col, num, 377, true, true, -1,
                                            0);
                if (rc < 0)
                    return rc;
                if (rc > 0) {
                    flag = 1;
                    break;
                }
            }
            if (flag)
                break;
        }
        if (flag)
            ctx->sharpener_count++;
    }
    if (b->type != TR_HOUSE_DESERT
        || ctx->extractinator_count
            >= tr_rng_next_range(&sim->gen_rand, 2, 5, 0))
        return TR_WG_OK;
    {
        int flag2 = 0;

        for (r = 0; r < nrooms; r++) {
            tr_rect_i32_t rm = rooms[r];
            int32_t num3 = rm.height - 2 + rm.y;
            int32_t attempt;
            int32_t col;

            for (attempt = 0; attempt < 10; attempt++) {
                int32_t num4 = tr_rng_next_range(&sim->gen_rand, 2,
                                                 rm.width - 2, 0)
                    + rm.x;

                rc = tr_worldgen_place_tile(sim, num4, num3, 219, true, true, -1,
                                            0);
                if (rc < 0)
                    return rc;
                if (in_array(w, num4, num3)
                    && active_at(w, tr_tile_id(w, num4, num3))
                    && w->tile_type[tr_tile_id(w, num4, num3)] == 219) {
                    flag2 = 1;
                    break;
                }
            }
            if (flag2)
                break;
            for (col = rm.x + 2; col <= rm.x + rm.width - 2; col++) {
                rc = tr_worldgen_place_tile(sim, col, num3, 219, true, true, -1,
                                            0);
                if (rc < 0)
                    return rc;
                if (rc > 0) {
                    flag2 = 1;
                    break;
                }
            }
            if (flag2)
                break;
        }
        if (flag2)
            ctx->extractinator_count++;
    }
    return TR_WG_OK;
}

int tr_worldgen_cave_house_place(tr_worldgen_sim_t *sim,
                                 tr_cave_house_context_t *ctx,
                                 tr_point_i32_t origin, int *placed)
{
    tr_world_t *w;
    int32_t i;
    int32_t j;
    tr_point_i32_t ground;
    tr_rect_i32_t item;
    tr_rect_i32_t top_room;
    tr_rect_i32_t bot_room;
    tr_rect_i32_t rooms[TR_HOUSE_ROOM_CAP];
    int32_t nrooms = 0;
    uint8_t blacklist[TR_HOUSE_BLACKLIST_LEN];
    int32_t counts[TR_HOUSE_SCANNER_TYPES];
    int32_t scores[TR_HOUSE_TYPE_COUNT];
    int32_t best_type;
    int32_t best_score;
    tr_house_builder_t b;
    tr_gen_action_t action;
    int rc;
    int32_t r;

    if (placed == NULL)
        return TR_WG_ERR_INVAL;
    *placed = 0;
    if (sim == NULL || sim->world == NULL || ctx == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (!tr_worldgen_in_world_sim(sim, origin.x, origin.y, 10))
        return TR_WG_OK;

    for (i = origin.x - 25; i <= origin.x + 25; i++) {
        for (j = origin.y - 25; j <= origin.y + 25; j++) {
            size_t id;

            if (!in_array(w, i, j))
                return TR_WG_OK;
            id = tr_tile_id(w, i, j);
            if ((w->state[id].bits & TR_STATE_WIRE_RED) != 0)
                return TR_WG_OK;
            if (tr_tile_sets_basic_chest((int32_t)w->tile_type[id]))
                return TR_WG_OK;
        }
    }

    if (!search_down_solid(sim, origin, 200, &ground)
        || (ground.x == origin.x && ground.y == origin.y))
        return TR_WG_OK;

    find_room(sim, ground, &item);
    find_room(sim,
              (tr_point_i32_t){ item.x + item.width / 2, item.y + 1 },
              &top_room);
    find_room(sim,
              (tr_point_i32_t){ item.x + item.width / 2,
                                item.y + item.height + 10 },
              &bot_room);
    bot_room.y = item.y + item.height - 1;

    {
        double top_pct = room_solid_pct(sim, top_room);
        double bot_pct = room_solid_pct(sim, bot_room);

        item.y += 3;
        top_room.y += 3;
        bot_room.y += 3;
        if (tr_rng_next_double(&sim->gen_rand, 0) > top_pct + 0.2)
            rooms[nrooms++] = top_room;
        rooms[nrooms++] = item;
        if (tr_rng_next_double(&sim->gen_rand, 0) > bot_pct + 0.2)
            rooms[nrooms++] = bot_room;
    }

    for (i = 0; i < nrooms; i++) {
        if (rooms[i].y + rooms[i].height > sim->identity.max_tiles_y - 220)
            return TR_WG_OK;
    }

    memset(counts, 0, sizeof(counts));
    for (r = 0; r < nrooms; r++) {
        for (i = rooms[r].x - 10; i < rooms[r].x + rooms[r].width + 10; i++) {
            for (j = rooms[r].y - 10; j < rooms[r].y + rooms[r].height + 10;
                 j++) {
                size_t id;
                uint16_t tt;
                int32_t s;

                if (!in_array(w, i, j))
                    continue;
                id = tr_tile_id(w, i, j);
                if (!active_at(w, id))
                    continue;
                tt = w->tile_type[id];
                for (s = 0; s < TR_HOUSE_SCANNER_TYPES; s++) {
                    if (tt == k_scanner_ids[s])
                        counts[s]++;
                }
            }
        }
    }
    /* TileScanner ids: 0,59,147,1,161,53,396,397,368,367,60,70 */
    scores[TR_HOUSE_WOOD] = counts[0] + counts[3];
    scores[TR_HOUSE_JUNGLE] = counts[1] + counts[10] * 10;
    scores[TR_HOUSE_MUSHROOM] = counts[1] + counts[11] * 10;
    scores[TR_HOUSE_ICE] = counts[2] + counts[4];
    scores[TR_HOUSE_DESERT] = counts[7] + counts[6] + counts[5];
    scores[TR_HOUSE_GRANITE] = counts[8];
    scores[TR_HOUSE_MARBLE] = counts[9];

    best_type = k_house_pick_order[0];
    best_score = scores[best_type];
    for (i = 1; i < TR_HOUSE_TYPE_COUNT; i++) {
        int32_t t = k_house_pick_order[i];

        if (scores[t] > best_score) {
            best_score = scores[t];
            best_type = t;
        }
    }

    init_blacklist(blacklist);
    for (r = 0; r < nrooms; r++) {
        int can_place = 0;

        if (best_type != TR_HOUSE_GRANITE && room_has_lava(sim, rooms[r]))
            return TR_WG_OK;
        rc = tr_worldgen_structure_can_place(sim, rooms[r], blacklist,
                                             TR_HOUSE_BLACKLIST_LEN, 5,
                                             &can_place);
        if (rc != TR_WG_OK || !can_place)
            return TR_WG_OK;
    }

    for (i = 0; i < nrooms - 1; i++) {
        for (j = i + 1; j < nrooms; j++) {
            if (rooms[i].y > rooms[j].y) {
                tr_rect_i32_t tmp = rooms[i];

                rooms[i] = rooms[j];
                rooms[j] = tmp;
            }
        }
    }

    b = builder_for(sim, best_type);

    for (r = 0; r < nrooms; r++) {
        tr_rect_i32_t rm = rooms[r];

        tr_gen_action_init(&action);
        if (chain_idx(tr_gen_action_set_tile_keep_wall(&action, b.tile_type, 0,
                                                       1))
            < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_frames(&action, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x, rm.y, rm.width, rm.height, &action);
        if (rc < 0)
            return rc;
        tr_gen_action_init(&action);
        if (chain_idx(tr_gen_action_clear_tile(&action, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_place_wall(&action, b.wall_type, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, rm.x + 1, rm.y + 1, rm.width - 2, rm.height - 2,
                      &action);
        if (rc < 0)
            return rc;
    }

    for (r = 0; r < nrooms; r++) {
        rc = tr_worldgen_add_protected_structure(sim, rooms[r], 8);
        if (rc != TR_WG_OK)
            return rc;
    }

    for (r = 1; r < nrooms; r++) {
        tr_rect_i32_t cur = rooms[r];
        tr_rect_i32_t prev = rooms[r - 1];
        int32_t n1 = prev.x - cur.x;
        int32_t n2 = cur.x + cur.width - (prev.x + prev.width);
        tr_point_i32_t p1;
        tr_point_i32_t p2;
        int step;
        int32_t k;
        int32_t cx_start;
        tr_gen_shape_t shape;

        if (n1 > n2) {
            p1 = (tr_point_i32_t){ cur.x + cur.width - 1, cur.y + 1 };
            p2 = (tr_point_i32_t){ cur.x + cur.width - cur.height + 1,
                                   cur.y + cur.height - 1 };
        } else {
            p1 = (tr_point_i32_t){ cur.x, cur.y + 1 };
            p2 = (tr_point_i32_t){ cur.x + cur.height - 1,
                                   cur.y + cur.height - 1 };
        }
        step = (p2.x > p1.x) ? 1 : -1;
        rc = tr_shape_data_reset(sim, TR_HOUSE_STAIR_SLOT);
        if (rc != TR_WG_OK)
            return rc;
        for (k = 0; k < p2.y - p1.y; k++) {
            rc = tr_shape_data_add(sim, TR_HOUSE_STAIR_SLOT, step * (k + 1), k);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = tr_gen_shape_mod_all(&shape, TR_HOUSE_STAIR_SLOT);
        if (rc != TR_WG_OK)
            return rc;
        tr_gen_action_init(&action);
        if (chain_idx(tr_gen_action_place_tile(&action, 19, b.platform_style))
            < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_slope(&action, (step == 1) ? 1 : 2))
            < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_frames(&action, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = tr_world_utils_gen(sim, p1.x, p1.y, &shape, &action);
        if (rc < 0) {
            return rc;
        }
        cx_start = p1.x + ((step == 1) ? 1 : -4);
        tr_gen_action_init(&action);
        if (chain_idx(tr_gen_action_clear(&action)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_place_wall(&action, b.wall_type, 1)) < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_place_tile(&action, 19, b.platform_style))
            < 0)
            return TR_WG_ERR_INVAL;
        if (chain_idx(tr_gen_action_set_frames(&action, 1)) < 0)
            return TR_WG_ERR_INVAL;
        rc = gen_rect(sim, cx_start, p1.y - 1, 4, 1, &action);
        if (rc < 0)
            return rc;
    }

    for (r = 0; r < nrooms; r++) {
        tr_rect_i32_t rm = rooms[r];
        int32_t exit_y;
        tr_rect_i32_t wall;

        wall = (tr_rect_i32_t){ rm.x + rm.width, rm.y + 1, 1, rm.height - 2 };
        if (find_side_exit(sim, wall, 0, &exit_y)) {
            tr_gen_action_init(&action);
            if (chain_idx(tr_gen_action_clear_tile(&action, 1)) < 0)
                return TR_WG_ERR_INVAL;
            rc = gen_rect(sim, rm.x + rm.width - 1, exit_y, 1, 3, &action);
            if (rc < 0)
                return rc;
            rc = tr_worldgen_place_tile(sim, rm.x + rm.width - 1, exit_y, 10,
                                        true, true, -1, b.door_style);
            if (rc < 0) {
                return rc;
            }
        }
        wall = (tr_rect_i32_t){ rm.x, rm.y + 1, 1, rm.height - 2 };
        if (find_side_exit(sim, wall, 1, &exit_y)) {
            tr_gen_action_init(&action);
            if (chain_idx(tr_gen_action_clear_tile(&action, 1)) < 0)
                return TR_WG_ERR_INVAL;
            rc = gen_rect(sim, rm.x, exit_y, 1, 3, &action);
            if (rc < 0)
                return rc;
            rc = tr_worldgen_place_tile(sim, rm.x, exit_y, 10, true, true, -1,
                                        b.door_style);
            if (rc < 0) {
                return rc;
            }
        }
    }

    {
        int32_t exit_x;
        tr_rect_i32_t top = rooms[0];
        tr_rect_i32_t bot = rooms[nrooms - 1];
        tr_rect_i32_t wall;

        wall = (tr_rect_i32_t){ top.x + 2, top.y, top.width - 4, 1 };
        if (find_vertical_exit(sim, wall, 1, &exit_x)) {
            tr_gen_action_init(&action);
            if (chain_idx(tr_gen_action_clear_metadata(&action)) < 0)
                return TR_WG_ERR_INVAL;
            if (chain_idx(tr_gen_action_place_tile(&action, 19, b.platform_style))
                < 0)
                return TR_WG_ERR_INVAL;
            if (chain_idx(tr_gen_action_set_frames(&action, 1)) < 0)
                return TR_WG_ERR_INVAL;
            rc = gen_rect(sim, exit_x, top.y, 3, 1, &action);
            if (rc < 0)
                return rc;
        }
        wall = (tr_rect_i32_t){ bot.x + 2, bot.y + bot.height - 1,
                                bot.width - 4, 1 };
        if (find_vertical_exit(sim, wall, 0, &exit_x)) {
            tr_gen_action_init(&action);
            if (chain_idx(tr_gen_action_clear_metadata(&action)) < 0)
                return TR_WG_ERR_INVAL;
            if (chain_idx(tr_gen_action_place_tile(&action, 19, b.platform_style))
                < 0)
                return TR_WG_ERR_INVAL;
            if (chain_idx(tr_gen_action_set_frames(&action, 1)) < 0)
                return TR_WG_ERR_INVAL;
            rc = gen_rect(sim, exit_x, bot.y + bot.height - 1, 3, 1, &action);
            if (rc < 0)
                return rc;
        }
    }

    {
        int32_t min_x = rooms[0].x;
        int32_t max_x = rooms[0].x + rooms[0].width;
        int32_t num3;
        int32_t col;

        for (r = 1; r < nrooms; r++) {
            if (rooms[r].x < min_x)
                min_x = rooms[r].x;
            if (rooms[r].x + rooms[r].width > max_x)
                max_x = rooms[r].x + rooms[r].width;
        }
        max_x = max_x - 1;
        num3 = 6;
        while (num3 > 4 && (max_x - min_x) % num3 != 0)
            num3--;
        for (col = min_x; col <= max_x; col += num3) {
            int32_t j_rm;

            for (j_rm = 0; j_rm < nrooms; j_rm++) {
                tr_rect_i32_t rm = rooms[j_rm];
                int32_t num4;
                int32_t num5 = 50;
                int32_t k_rm;
                int32_t found_y = -1;
                int32_t d;

                if (col < rm.x || col >= rm.x + rm.width)
                    continue;
                num4 = rm.y + rm.height;
                for (k_rm = j_rm + 1; k_rm < nrooms; k_rm++) {
                    if (col >= rooms[k_rm].x
                        && col < rooms[k_rm].x + rooms[k_rm].width) {
                        int32_t gap = rooms[k_rm].y - num4;

                        if (gap < num5)
                            num5 = gap;
                    }
                }
                if (num5 <= 0)
                    continue;
                for (d = 0; d < num5; d++) {
                    if (cond_is_solid(sim, col, num4 + d)) {
                        found_y = num4 + d;
                        break;
                    }
                }
                if (num5 < 50) {
                    found_y = num4 + num5;
                }
                if (found_y > num4) {
                    int32_t beam_h = found_y - num4;

                    if (beam_h > 1 && in_array(w, col, num4 - 1)
                        && w->tile_type[tr_tile_id(w, col, num4 - 1)] != 19) {
                        tr_gen_action_init(&action);
                        if (chain_idx(tr_gen_action_set_tile_keep_wall(
                                &action, b.beam_type, 0, 1))
                            < 0)
                            return TR_WG_ERR_INVAL;
                        if (chain_idx(tr_gen_action_set_frames(&action, 1)) < 0)
                            return TR_WG_ERR_INVAL;
                        rc = gen_rect(sim, col, num4, 1, beam_h, &action);
                        if (rc < 0)
                            return rc;
                        if (in_array(w, col, found_y)) {
                            size_t idf = tr_tile_id(w, col, found_y);

                            w->state[idf].bits &= ~TR_STATE_SLOPE_MASK;
                            w->state[idf].bits &= ~TR_STATE_HALF_BLOCK;
                        }
                    }
                }
            }
        }
    }

    if (b.type == TR_HOUSE_DESERT) {
        rc = place_bast(sim, rooms, nrooms);
        if (rc != TR_WG_OK)
            return rc;
    }

    rc = fill_rooms(sim, &b, rooms, nrooms);
    if (rc != TR_WG_OK) {
        return rc;
    }

    for (r = 0; r < nrooms; r++) {
        rc = age_room(sim, &b, rooms[r]);
        if (rc < 0) {
            return rc;
        }
    }

    rc = place_chests(sim, &b, rooms, nrooms);
    if (rc != TR_WG_OK) {
        return rc;
    }
    rc = place_biome_tool(sim, ctx, &b, rooms, nrooms);
    if (rc != TR_WG_OK) {
        return rc;
    }

    /* WoodHouseBuilder.cs 56-63 RainbowifyOnTenthAnniversaryWorlds. */
    if (b.type == TR_HOUSE_WOOD && sim->identity.tenth_anniversary) {
        int skip = 0;

        if (b.tile_type == 160
            && tr_rng_next_max(&sim->gen_rand, 2, SITE_HOUSE_TENTH_RAINBOW) == 0)
            skip = 1;
        if (!skip) {
            int32_t rr;

            for (rr = 0; rr < nrooms; rr++) {
                tr_rect_i32_t rm = rooms[rr];
                int32_t x;
                int32_t y;

                for (x = rm.x; x < rm.x + rm.width; x++) {
                    for (y = rm.y; y < rm.y + rm.height; y++) {
                        int32_t num;
                        uint8_t paint;
                        size_t id;

                        if (!in_array(sim->world, x, y))
                            continue;
                        num = x % 52 + y % 52;
                        num %= 26;
                        if (num > 12)
                            num = 12 - (num - 12);
                        if (num < 1)
                            num = 1;
                        if (num > 12)
                            num = 12;
                        paint = (uint8_t)(12 + num);
                        id = tr_tile_id(sim->world, x, y);
                        sim->world->state[id].bits &= ~UINT32_C(0x000000f8);
                        sim->world->state[id].bits |=
                            ((uint32_t)(paint & 0x1f) << 3);
                        sim->world->state[id].bits &= ~UINT32_C(0x00001f00);
                        sim->world->state[id].bits |=
                            ((uint32_t)(paint & 0x1f) << 8);
                    }
                }
            }
        }
    }

    *placed = 1;
    return TR_WG_OK;
}
