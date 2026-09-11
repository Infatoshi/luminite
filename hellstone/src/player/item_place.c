/* Player.PlaceThing tile and wall arm.
 * Oracle: Player.cs PlaceThing 32716, PlaceThing_Tiles 32830,
 * PlaceThing_Walls 32734, PlaceThing_Tiles_PlaceIt 33131,
 * PlaceThing_Tiles_BlockPlacementForAssortedThings 33875.
 * WorldGen.PlaceTile 42857 (dirt 0, torch 4), PlaceWall 55437.
 * Dedicated-server netMode 0: NetMessage and SoundEngine are culled.
 * TileObject.CustomPlace is false for dirt 0 and torch 4 (StyleTorch).
 */

#include "terraria/player/player.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_worldgen.h"
#include "terraria/world.h"

#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_TILE_DIRT = 0,
    TR_TILE_TORCH = 4,
    TR_TILE_TABLE_CAP = 699
};

static int tile_in(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;

    if (!sim || !sim->ck || !sim->ck->world_owned)
        return 0;
    w = &sim->ck->world;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tile_id(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return tr_tile_id(&sim->ck->world, x, y);
}

static int tile_active(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return (sim->ck->world.state[tile_id(sim, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_nactive(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint32_t bits;

    if (!tile_in(sim, x, y))
        return 0;
    bits = sim->ck->world.state[tile_id(sim, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0)
        ? 1 : 0;
}

static uint16_t tile_type(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return sim->ck->world.tile_type[tile_id(sim, x, y)];
}

static uint16_t tile_wall(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return sim->ck->world.wall_type[tile_id(sim, x, y)];
}

static int32_t tile_slope(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return (int32_t)((sim->ck->world.state[tile_id(sim, x, y)].bits
                      & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static int tile_half(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return (sim->ck->world.state[tile_id(sim, x, y)].bits
            & TR_STATE_HALF_BLOCK) != 0;
}

static uint8_t tile_liquid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return sim->ck->world.liquid[tile_id(sim, x, y)].amount;
}

static int tile_lava(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint8_t flags;

    if (!tile_in(sim, x, y))
        return 0;
    flags = sim->ck->world.liquid[tile_id(sim, x, y)].flags;
    return ((flags & TR_LIQUID_TYPE_MASK) == 1) ? 1 : 0;
}

static int type_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= TR_TILE_TABLE_CAP)
        return 0;
    return sim->world.tile_solid[type] ? 1 : 0;
}

static int type_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= TR_TILE_TABLE_CAP)
        return 0;
    return sim->world.tile_solid_top[type] ? 1 : 0;
}

static int type_no_attach(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= TR_TILE_TABLE_CAP)
        return 0;
    return sim->world.tile_no_attach[type] ? 1 : 0;
}

static int type_rope(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= TR_TILE_TABLE_CAP)
        return 0;
    return sim->world.tile_rope[type] ? 1 : 0;
}

static int type_cut(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= TR_TILE_TABLE_CAP)
        return 0;
    return sim->world.tile_cut[type] ? 1 : 0;
}

static int in_place_range(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                          const tr_tick_item_t *it)
{
    float tx;
    float ty;
    int32_t boost;
    int32_t range_x;
    int32_t range_y;
    int32_t block;

    tx = (float)sim->world.player_tile_target_x;
    ty = (float)sim->world.player_tile_target_y;
    boost = it->tile_boost;
    block = p->block_range;
    range_x = sim->world.player_tile_range_x;
    range_y = sim->world.player_tile_range_y;
    if (!(p->position.x / 16.0f - (float)range_x - (float)boost - (float)block
          <= tx))
        return 0;
    if (!((p->position.x + (float)p->width) / 16.0f + (float)range_x
          + (float)boost - 1.0f + (float)block >= tx))
        return 0;
    if (!(p->position.y / 16.0f - (float)range_y - (float)boost - (float)block
          <= ty))
        return 0;
    if (!((p->position.y + (float)p->height) / 16.0f + (float)range_y
          + (float)boost - 2.0f + (float)block >= ty))
        return 0;
    return 1;
}

static int empty_tile(tr_tick_sim_t *sim, int32_t i, int32_t j, int *out)
{
    tr_collision_query_t cq;
    tr_cq_entity_t players[TR_CQ_MAX_PLAYERS];
    tr_cq_entity_t npcs[TR_CQ_MAX_NPCS];
    int32_t n;
    int32_t k;
    int32_t cap;
    int rc;

    /* Collision.EmptyTile Collision.cs 960. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    n = 0;
    cap = sim->player_count;
    if (cap > TR_TICK_SIM_PLAYER_CAP)
        cap = TR_TICK_SIM_PLAYER_CAP;
    if (cap > TR_CQ_MAX_PLAYERS)
        cap = TR_CQ_MAX_PLAYERS;
    for (k = 0; k < cap && n < TR_CQ_MAX_PLAYERS; k++) {
        const tr_tick_player_t *pl = &sim->players[k];
        if (!pl->active)
            continue;
        players[n].active = 1;
        players[n].dead = pl->dead ? 1 : 0;
        players[n].ghost = pl->ghost ? 1 : 0;
        players[n].x = tr_f32_to_i32(pl->position.x);
        players[n].y = tr_f32_to_i32(pl->position.y);
        players[n].width = pl->width;
        players[n].height = pl->height;
        n++;
    }
    cq.players = players;
    cq.player_count = n;
    n = 0;
    cap = sim->npc_count;
    if (cap > TR_TICK_SIM_NPC_CAP)
        cap = TR_TICK_SIM_NPC_CAP;
    if (cap > TR_CQ_MAX_NPCS)
        cap = TR_CQ_MAX_NPCS;
    for (k = 0; k < cap && n < TR_CQ_MAX_NPCS; k++) {
        const tr_tick_npc_t *npc = &sim->npcs[k];
        if (!npc->active)
            continue;
        npcs[n].active = 1;
        npcs[n].dead = 0;
        npcs[n].ghost = 0;
        npcs[n].x = tr_f32_to_i32(npc->position.x);
        npcs[n].y = tr_f32_to_i32(npc->position.y);
        npcs[n].width = npc->width;
        npcs[n].height = npc->height;
        n++;
    }
    cq.npcs = npcs;
    cq.npc_count = n;
    rc = tr_collision_empty_tile(&cq, i, j, 0, out);
    if (rc != TR_CQ_OK)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Collision.EmptyTile Collision.cs:960 at %d,%d",
                                i, j);
    return TR_TICK_OK;
}

static void reset_half_brick(tr_tick_sim_t *sim, int32_t x, int32_t y,
                             int32_t num)
{
    size_t id;
    uint32_t bits;
    int32_t occ;

    /* TileID.Sets.ResetsHalfBrickPlacementAttempt default true; listed
     * indexes are false. Type 0 and 4 are not listed. WorldGen.cs 42988. */
    switch (num) {
    case 2:
    case 23:
    case 60:
    case 70:
    case 109:
    case 179:
    case 180:
    case 181:
    case 182:
    case 183:
    case 199:
    case 381:
    case 477:
    case 492:
    case 512:
    case 513:
    case 514:
    case 515:
    case 516:
    case 517:
    case 534:
    case 535:
    case 536:
    case 537:
    case 539:
    case 540:
    case 625:
    case 626:
    case 627:
    case 628:
    case 633:
    case 661:
    case 662:
        return;
    default:
        break;
    }
    id = tile_id(sim, x, y);
    bits = sim->ck->world.state[id].bits;
    if ((bits & TR_STATE_ACTIVE) != 0) {
        occ = (int32_t)sim->ck->world.tile_type[id];
        if (tr_worldgen_tbl_frame_important(occ))
            return;
    }
    sim->ck->world.state[id].bits = bits & ~TR_STATE_HALF_BLOCK;
    sim->ck->world.state[id].frame_x = 0;
    sim->ck->world.state[id].frame_y = 0;
}

static int apply_item_time_mul(tr_tick_player_t *p, const tr_tick_item_t *it,
                               float multiplier)
{
    int32_t t;
    float use;

    /* Player.ApplyItemTime Player.cs 3082. ItemLoader.UseItem is true. */
    use = (float)it->use_time * multiplier;
    t = tr_f32_to_i32(use);
    if (t < 1)
        t = 1;
    p->item_time = t;
    p->item_time_max = t;
    return TR_TICK_OK;
}

static int place_tile_dirt_or_torch(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                    int32_t type, int32_t style, int *placed)
{
    int empty;
    int rc;
    int solid_num;
    size_t id;
    tr_world_t *w;
    int ok;

    /* WorldGen.PlaceTile WorldGen.cs 42857. mute false, forced false. */
    *placed = 0;
    if (!tile_in(sim, i, j))
        return TR_TICK_OK;
    w = &sim->ck->world;
    id = tile_id(sim, i, j);
    solid_num = type_solid(sim, type);
    rc = empty_tile(sim, i, j, &empty);
    if (rc != TR_TICK_OK)
        return rc;
    if (!(empty || !solid_num))
        return TR_TICK_OK;
    if (type != TR_TILE_DIRT && type != TR_TILE_TORCH)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlaceTile type %d WorldGen.cs:42857",
                                (int)type);
    if (tile_liquid(sim, i, j) > 0) {
        if (type == TR_TILE_TORCH && style != 8 && style != 11 && style != 17)
            return TR_TICK_OK;
    }
    reset_half_brick(sim, i, j, type);
    if (type == TR_TILE_DIRT) {
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = TR_TILE_DIRT;
        tr_tick_mark_tile_dirty(sim->ck, i, j);
    } else {
        /* TileID.Sets.Torch WorldGen.cs 43237. */
        ok = 0;
        if (w->wall_type[id] > 0)
            ok = 1;
        if (!ok && tile_active(sim, i - 1, j)
            && (tile_slope(sim, i - 1, j) == 0
                || (tile_slope(sim, i - 1, j) % 2) != 1)
            && ((type_solid(sim, (int32_t)tile_type(sim, i - 1, j))
                 && !type_solid_top(sim, (int32_t)tile_type(sim, i - 1, j))
                 && !tr_tile_sets_not_really_solid((int32_t)tile_type(sim, i - 1, j)))
                || tr_tile_sets_is_beam((int32_t)tile_type(sim, i - 1, j))
                || (tr_tile_sets_is_atree_trunk((int32_t)tile_type(sim, i - 1, j))
                    && tr_tile_sets_is_atree_trunk((int32_t)tile_type(sim, i - 1, j - 1))
                    && tr_tile_sets_is_atree_trunk((int32_t)tile_type(sim, i - 1, j + 1)))))
            ok = 1;
        if (!ok && tile_active(sim, i + 1, j)
            && (tile_slope(sim, i + 1, j) == 0
                || (tile_slope(sim, i + 1, j) % 2) != 0)
            && ((type_solid(sim, (int32_t)tile_type(sim, i + 1, j))
                 && !type_solid_top(sim, (int32_t)tile_type(sim, i + 1, j))
                 && !tr_tile_sets_not_really_solid((int32_t)tile_type(sim, i + 1, j)))
                || tr_tile_sets_is_beam((int32_t)tile_type(sim, i + 1, j))
                || (tr_tile_sets_is_atree_trunk((int32_t)tile_type(sim, i + 1, j))
                    && tr_tile_sets_is_atree_trunk((int32_t)tile_type(sim, i + 1, j - 1))
                    && tr_tile_sets_is_atree_trunk((int32_t)tile_type(sim, i + 1, j + 1)))))
            ok = 1;
        if (!ok && tile_active(sim, i, j + 1)
            && type_solid(sim, (int32_t)tile_type(sim, i, j + 1))) {
            int32_t below = (int32_t)tile_type(sim, i, j + 1);
            if ((tr_tile_sets_platforms(below))
                || ((!type_solid_top(sim, below) || (below == 380
                                                     && tile_slope(sim, i, j + 1) == 0))
                    && !tr_tile_sets_not_really_solid(below)
                    && !tile_half(sim, i, j + 1)
                    && tile_slope(sim, i, j + 1) == 0))
                ok = 1;
        }
        if (ok) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)type;
            w->state[id].frame_y = (int16_t)(22 * style);
            tr_tick_mark_tile_dirty(sim->ck, i, j);
            rc = tr_tick_square_tile_frame(sim, i, j);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
        rc = tr_tick_square_tile_frame(sim, i, j);
        if (rc != TR_TICK_OK)
            return rc;
        *placed = 1;
    }
    return TR_TICK_OK;
}

static int neighbor_can_place(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t t;

    if (tile_wall(sim, x, y) > 0)
        return 1;
    if (!tile_active(sim, x, y))
        return 0;
    t = (int32_t)tile_type(sim, x, y);
    if (type_solid(sim, t) || tr_tile_sets_is_beam(t) || type_rope(sim, t)
        || t == 314)
        return 1;
    return 0;
}

static int block_placement_assorted(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                    const tr_tick_item_t *it, int can_place,
                                    int *out)
{
    int32_t tx;
    int32_t ty;
    int32_t create;
    int32_t t;

    /* PlaceThing_Tiles_BlockPlacementForAssortedThings Player.cs 33875. */
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    create = it->create_tile;
    if (it->type == 213 || it->type == 5295)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Staff of Regrowth Player.cs:33873");
    if (create == 2 || create == 109 || create == 23 || create == 199
        || create == 227 || create == 60 || create == 70 || create == 661
        || create == 662 || create == 78 || create == 98 || create == 100
        || create == 173 || create == 174 || create == 324 || create == 419
        || create == 13 || create == 29 || create == 33 || create == 49
        || create == 50 || create == 103 || create == 275 || create == 276
        || create == 277 || create == 314 || create == 3)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BlockPlacement createTile %d Player.cs:33882",
                                (int)create);
    if (create >= 373 && create <= 375)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BlockPlacement drip Player.cs:33897");
    if (create == 461)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BlockPlacement 461 Player.cs:33903");
    if (tr_tile_sets_torch(create) || create == 136) {
        if (tile_wall(sim, tx, ty) > 0) {
            can_place = 1;
        } else {
            if (!tile_in(sim, tx, ty + 1) || !tile_in(sim, tx - 1, ty)
                || !tile_in(sim, tx + 1, ty))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED torch slope OOB Player.cs:33918");
            if (tile_half(sim, tx, ty + 1) || tile_slope(sim, tx, ty + 1) != 0
                || tile_half(sim, tx - 1, ty) || tile_slope(sim, tx - 1, ty) != 0
                || tile_half(sim, tx + 1, ty) || tile_slope(sim, tx + 1, ty) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED torch SlopeTile Player.cs:33919");
            t = tile_nactive(sim, tx, ty + 1)
                ? (int32_t)tile_type(sim, tx, ty + 1) : -1;
            if (tile_half(sim, tx, ty))
                t = -1;
            if (t >= 0 && type_solid(sim, t)
                && (!type_no_attach(sim, t)
                    || (t >= 0 && tr_tile_sets_platforms(t))))
                can_place = 1;
            else {
                int32_t left = tile_nactive(sim, tx - 1, ty)
                    ? (int32_t)tile_type(sim, tx - 1, ty) : -1;
                int32_t right = tile_nactive(sim, tx + 1, ty)
                    ? (int32_t)tile_type(sim, tx + 1, ty) : -1;
                if ((left >= 0 && type_solid(sim, left)
                     && !type_no_attach(sim, left))
                    || (left >= 0 && tr_tile_sets_is_beam(left)))
                    can_place = 1;
                else if ((right >= 0 && type_solid(sim, right)
                          && !type_no_attach(sim, right))
                         || (right >= 0 && tr_tile_sets_is_beam(right)))
                    can_place = 1;
            }
        }
    } else if (tr_tile_sets_can_place_next_to_non_solid_tile(create)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CanPlaceNextToNonSolidTile Player.cs:33997");
    } else {
        if (neighbor_can_place(sim, tx + 1, ty)
            || neighbor_can_place(sim, tx - 1, ty)
            || neighbor_can_place(sim, tx, ty + 1)
            || neighbor_can_place(sim, tx, ty - 1)
            || tile_wall(sim, tx, ty) > 0)
            can_place = 1;
    }
    if (tile_active(sim, tx, ty)
        && (type_cut(sim, (int32_t)tile_type(sim, tx, ty))
            || tr_tile_sets_breakable_when_placing((int32_t)tile_type(sim, tx, ty))))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED KillTile cut occupant Player.cs:34059");
    (void)p;
    *out = can_place;
    return TR_TICK_OK;
}

static int place_it(tr_tick_sim_t *sim, tr_tick_player_t *p,
                    const tr_tick_item_t *it, int32_t tile_to_create)
{
    int32_t style;
    int32_t tx;
    int32_t ty;
    int placed;
    int rc;
    int32_t x;
    int32_t y;
    int32_t t;

    /* PlaceThing_Tiles_PlaceIt Player.cs 33131. newObjectType false. */
    style = it->place_style;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (p->unlocked_biome_torches && tile_to_create == 4 && style == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BiomeTorchPlaceStyle Player.cs:33148");
    rc = place_tile_dirt_or_torch(sim, tx, ty, tile_to_create, style, &placed);
    if (rc != TR_TICK_OK)
        return rc;
    if (!placed)
        return TR_TICK_OK;
    rc = apply_item_time_mul(p, it, p->tile_speed);
    if (rc != TR_TICK_OK)
        return rc;
    /* netMode 0: SendData culled. SpinChairs/Beds miss for dirt/torch. */
    if (tile_to_create == 15 || tile_to_create == 79 || tile_to_create == 90)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SpinChairs/Beds Player.cs:33163");
    if (it->create_tile == 3)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AdjustPlants Player.cs:33731");
    /* UnslopeForSolids Player.cs 33415. */
    if (type_solid(sim, it->create_tile)
        && !tr_tile_sets_platforms(it->create_tile)) {
        x = tx;
        y = ty + 1;
        if (tile_in(sim, x, y) && !tr_tile_sets_platforms((int32_t)tile_type(sim, x, y))
            && (tile_slope(sim, x, y) == 1 || tile_slope(sim, x, y) == 2
                || tile_half(sim, x, y)))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED SlopeTile below Player.cs:33423");
        y = ty - 1;
        if (tile_in(sim, x, y) && !tr_tile_sets_platforms((int32_t)tile_type(sim, x, y))
            && (tile_slope(sim, x, y) == 3 || tile_slope(sim, x, y) == 4))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED SlopeTile above Player.cs:33431");
    }
    /* KillGrassForSolids Player.cs 33437. tape-e3 dirt place tick 506. */
    if (type_solid(sim, it->create_tile)) {
        for (x = tx - 1; x <= tx + 1; x++) {
            for (y = ty - 1; y <= ty + 1; y++) {
                int32_t k;
                int32_t l;
                int flag;
                if (!tile_in(sim, x, y) || !tile_active(sim, x, y))
                    continue;
                t = (int32_t)tile_type(sim, x, y);
                if (it->create_tile == t)
                    continue;
                if (t != 2 && t != 23 && t != 60 && t != 70 && t != 109
                    && t != 199 && t != 477 && t != 492 && t != 633)
                    continue;
                flag = 1;
                for (k = x - 1; k <= x + 1; k++) {
                    for (l = y - 1; l <= y + 1; l++) {
                        /* WorldGen.SolidTile WorldGen.cs 51917. */
                        if (!tile_in(sim, k, l) || !tile_nactive(sim, k, l)
                            || !type_solid(sim, (int32_t)tile_type(sim, k, l))
                            || type_solid_top(sim, (int32_t)tile_type(sim, k, l))
                            || tile_half(sim, k, l)
                            || tile_slope(sim, k, l) != 0)
                            flag = 0;
                    }
                }
                if (flag) {
                    rc = tr_tick_kill_tile_fail(sim, x, y);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    if (p->auto_paint || p->auto_actuator)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AutoPaintAndActuate Player.cs:33465");
    return TR_TICK_OK;
}

static int place_tiles(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_item_t *item;
    int32_t tile_to_create;
    int lava;
    int can_use;
    int can_place;
    int32_t tx;
    int32_t ty;
    int rc;

    /* PlaceThing_Tiles Player.cs 32830. */
    if (p->selected_item < 0 || p->selected_item >= TR_PLAYER_INVENTORY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "selectedItem out of range Player.cs:32832");
    item = &p->inventory[p->selected_item];
    tile_to_create = item->create_tile;
    if (tile_to_create < 0 || !in_place_range(sim, p, item))
        return TR_TICK_OK;
    p->cursor_item_icon_enabled = 1;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    lava = 0;
    if (tile_liquid(sim, tx, ty) > 0 && tile_lava(sim, tx, ty)) {
        if (type_solid(sim, item->create_tile))
            lava = 1;
        else
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED CheckLiquidPlacement Player.cs:34195");
    }
    can_use = 1;
    /* CheckGamepadTorchUsability: UsingGamepad is false. */
    if (item->tile_wand > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckWandUsability Player.cs:34231");
    if (type_rope(sim, item->create_tile))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckRopeUsability Player.cs:34202");
    /* GetFlexibleTileWand is null for dirt/torch/wall. */
    if (p->builder_acc_status[10] == 0 && tile_active(sim, tx, ty)
        && item->create_tile != (int32_t)tile_type(sim, tx, ty))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TryReplacingTiles Player.cs:32931");
    if (can_use
        && ((!tile_active(sim, tx, ty) && !lava)
            || (type_cut(sim, (int32_t)tile_type(sim, tx, ty))
                && tile_type(sim, tx, ty) != 484)
            || tr_tile_sets_breakable_when_placing((int32_t)tile_type(sim, tx, ty)))
        && p->item_time == 0 && p->item_animation > 0 && p->control_use_item) {
        can_place = 0;
        if (tile_to_create != 0 && tile_to_create != 4)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED CustomPlace/PlaceTile type %d Player.cs:32871",
                                    (int)tile_to_create);
        /* CustomPlace is false for 0 and 4. Player.cs 32871. */
        rc = block_placement_assorted(sim, p, item, can_place, &can_place);
        if (rc != TR_TICK_OK)
            return rc;
        if (can_place) {
            rc = place_it(sim, p, item, tile_to_create);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int walls_fill_empty(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    int32_t create;
    int32_t i;
    int32_t j;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int rc;

    /* PlaceThing_Walls_FillEmptySpace Player.cs 32766. */
    if (it->stack <= 1)
        return TR_TICK_OK;
    create = it->create_wall;
    for (i = 0; i < 4; i++) {
        num = sim->world.player_tile_target_x;
        num2 = sim->world.player_tile_target_y;
        if (i == 0)
            num--;
        if (i == 1)
            num++;
        if (i == 2)
            num2--;
        if (i == 3)
            num2++;
        if (!tile_in(sim, num, num2) || tile_wall(sim, num, num2) != 0)
            continue;
        num3 = 0;
        for (j = 0; j < 4; j++) {
            num4 = num;
            num5 = num2;
            if (j == 0)
                num4--;
            if (j == 1)
                num4++;
            if (j == 2)
                num5--;
            if (j == 3)
                num5++;
            if (tile_in(sim, num4, num5)
                && tile_wall(sim, num4, num5) == (uint16_t)create)
                num3++;
        }
        if (num3 != 4)
            continue;
        rc = tr_tick_place_wall(sim, num, num2, create, 0);
        if (rc != TR_TICK_OK)
            return rc;
        if (tile_wall(sim, num, num2) == (uint16_t)create) {
            it->stack--;
            if (it->stack == 0)
                memset(it, 0, sizeof(*it));
            if (p->auto_paint && p->builder_acc_status[3] == 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED TryPainting fill Player.cs:32824");
        }
    }
    return TR_TICK_OK;
}

static int place_walls(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_item_t *it;
    int32_t tx;
    int32_t ty;
    int rc;

    /* PlaceThing_Walls Player.cs 32734. */
    if (p->selected_item < 0 || p->selected_item >= TR_PLAYER_INVENTORY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "selectedItem out of range Player.cs:32736");
    it = &p->inventory[p->selected_item];
    if (it->create_wall < 0 || !in_place_range(sim, p, it))
        return TR_TICK_OK;
    p->cursor_item_icon_enabled = 1;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (p->item_time != 0 || p->item_animation <= 0 || !p->control_use_item)
        return TR_TICK_OK;
    if (!tile_active(sim, tx + 1, ty) && tile_wall(sim, tx + 1, ty) <= 0
        && !tile_active(sim, tx - 1, ty) && tile_wall(sim, tx - 1, ty) <= 0
        && !tile_active(sim, tx, ty + 1) && tile_wall(sim, tx, ty + 1) <= 0
        && !tile_active(sim, tx, ty - 1) && tile_wall(sim, tx, ty - 1) <= 0)
        return TR_TICK_OK;
    if (tile_wall(sim, tx, ty) == (uint16_t)it->create_wall)
        return TR_TICK_OK;
    /* WallLoader.CanPlace is true. TileReplacementEnabled: empty wall
     * PlaceThing_ValidWallForReplacement is wall > 0. */
    if (p->builder_acc_status[10] == 0 && tile_wall(sim, tx, ty) > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TryReplacingWalls Player.cs:32747");
    rc = tr_tick_place_wall(sim, tx, ty, it->create_wall, 0);
    if (rc != TR_TICK_OK)
        return rc;
    if (tile_wall(sim, tx, ty) == (uint16_t)it->create_wall) {
        rc = apply_item_time_mul(p, it, p->wall_speed);
        if (rc != TR_TICK_OK)
            return rc;
        rc = walls_fill_empty(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->auto_paint && p->builder_acc_status[3] == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED TryPainting wall Player.cs:32761");
    }
    return TR_TICK_OK;
}

int tr_player_place_thing(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int rc;
    tr_tick_item_t *it;

    /* Player.PlaceThing Player.cs 32716. */
    if (p->item_time == 0)
        p->dont_consume_wand = 0;
    if (p->selected_item < 0 || p->selected_item >= TR_PLAYER_INVENTORY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "selectedItem out of range Player.cs:32721");
    it = &p->inventory[p->selected_item];
    if (it->type == 1071 || it->type == 1543)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlaceThing_Paintbrush Player.cs:34517");
    if (it->type == 1072 || it->type == 1544)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlaceThing_PaintRoller Player.cs:34503");
    if (it->type == 1100 || it->type == 1545)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlaceThing_PaintScrapper Player.cs:34432");
    if (it->type == 5328)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlaceThing_LockChest Player.cs:34255");
    if (p->no_building)
        return TR_TICK_OK;
    rc = place_tiles(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    return place_walls(sim, p);
}
