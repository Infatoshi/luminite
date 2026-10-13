/* TileObject placement for multi-tile objects (PlaceThing newObjectType).
 * Oracle: Player.cs 32869-32888 (CanPlace branch), 33135-33183
 * (PlaceThing_Tiles_PlaceIt), 34140-34180 (BlockPlacementIfOverPlayers);
 * TileObject.cs 24-144 (Place) and 145-685 (CanPlace); TileObjectData.cs
 * GetTileData TileObjectData.cs 5005-5060, CalculatePlacementStyle 1781,
 * LiquidPlace 1658,
 * CallPostPlacementPlayerHook 5068; TETrainingDummy.cs 93-114 and
 * TELogicSensor.cs 151-320 (placement hooks).
 *
 * TileObjectData comes from the oracle dump (strip 0101) through
 * src/tables/tile_object_data.c. Unported hooks (pressure pad and pylon
 * checks, item frame / doll / rack / platter / pylon post hooks, the
 * Christmas tree place override) fail closed where they run.
 */

#include "terraria/player/player.h"
#include "terraria/rng_stream.h"

#include "terraria/item/item.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/tile_object_data.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world/pylon_system.h"
#include "terraria/world/update_world.h"
#include "terraria/world.h"

#include <stdio.h>
#include <string.h>

/* TE kinds for te_add. */
enum { HOOK_TRAINING_DUMMY = 1, HOOK_LOGIC_SENSOR = 2, HOOK_ITEM_FRAME = 3,
       HOOK_WEAPONS_RACK = 4, HOOK_FOOD_PLATTER = 5, HOOK_HAT_RACK = 6,
       HOOK_DISPLAY_DOLL = 7, HOOK_PYLON = 8 };

typedef tr_tod_t tod_t;
typedef tr_tod_anchor_t tod_anchor_t;

int tr_tile_object_has_data(int32_t type)
{
    return tr_tod_has(type);
}

int tr_tile_object_custom_place(int32_t type, int32_t style)
{
    return tr_tod_custom_place(type, style);
}

static const tod_t *tod_get(int32_t type, int32_t style, int32_t alternate)
{
    return tr_tod_get(type, style, alternate);
}

static int t_in(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static size_t t_id(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return tr_tile_id(&sim->ck->world, x, y);
}

static int t_active(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return t_in(sim, x, y)
        && (sim->ck->world.state[t_id(sim, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int t_nactive(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint32_t b;
    if (!t_in(sim, x, y))
        return 0;
    b = sim->ck->world.state[t_id(sim, x, y)].bits;
    return (b & TR_STATE_ACTIVE) && !(b & TR_STATE_ACTUATED);
}

static int32_t t_type(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return t_in(sim, x, y) ? (int32_t)sim->ck->world.tile_type[t_id(sim, x, y)] : 0;
}

static int32_t t_block_type(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Tile.blockType: 1 half brick, slope + 1, else 0. */
    uint32_t b;
    int32_t slope;
    if (!t_in(sim, x, y))
        return 0;
    b = sim->ck->world.state[t_id(sim, x, y)].bits;
    if (b & TR_STATE_HALF_BLOCK)
        return 1;
    slope = (int32_t)((b & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
    return slope > 0 ? slope + 1 : 0;
}

static int m_flag(const uint8_t *tab, int32_t type)
{
    return type >= 0 && type < 699 && tab[type];
}

static int liquid_place(const tr_tick_sim_t *sim, const tod_t *d, int32_t x, int32_t y)
{
    /* TileObjectData.LiquidPlace TileObjectData.cs 1658 (checkStay false). */
    uint8_t amount = 0;
    uint8_t ltype = 0;
    if (t_in(sim, x, y) && sim->ck->world.liquid) {
        amount = sim->ck->world.liquid[t_id(sim, x, y)].amount;
        ltype = (uint8_t)(sim->ck->world.liquid[t_id(sim, x, y)].flags & TR_LIQUID_TYPE_MASK);
    }
    if (amount > 0) {
        if (ltype == 1) {
            if (d->lava_placement == TR_TOD_LP_NOT_ALLOWED)
                return 0;
            if (d->lava_placement == TR_TOD_LP_ONLY_IN_FULL && amount != 255)
                return 0;
        } else {
            if (d->water_placement == TR_TOD_LP_NOT_ALLOWED)
                return 0;
            if (d->water_placement == TR_TOD_LP_ONLY_IN_FULL && amount != 255)
                return 0;
        }
    } else {
        if (ltype == 1) {
            if (d->lava_placement == TR_TOD_LP_ONLY_IN_FULL || d->lava_placement == TR_TOD_LP_ONLY_IN_LIQUID)
                return 0;
        } else if (d->water_placement == TR_TOD_LP_ONLY_IN_FULL
                   || d->water_placement == TR_TOD_LP_ONLY_IN_LIQUID) {
            return 0;
        }
    }
    return 1;
}

typedef struct {
    int32_t x;
    int32_t y;
    int32_t type;
    int32_t style;
    int32_t alternate;
    int32_t random;
} tile_object_t;

/* TileObjectPreviewData (DataStructures/TileObjectPreviewData.cs). The
 * objectPreview scalars are bound in sim->world; _data lives here and is
 * mirrored to the checkpoint's int[,]. */
enum { PV_CAP = 256 };

typedef struct {
    int active;
    int32_t type;
    int32_t style;
    int32_t alternate;
    int32_t random;
    int32_t size_x, size_y;
    int32_t coord_x, coord_y;
    int32_t start_x, start_y;
    float percent_valid;
    int has_data;
    int32_t dsx, dsy;
    int32_t data[PV_CAP];
} preview_t;

/* TileObjectPreviewData.randomCache (TileObject.cs 600-667): a static the
 * checkpoint does not carry. A tape run starts in a fresh process, so it
 * starts null; reset with the preview load. */
typedef struct {
    int has;
    int32_t type;
    int32_t coord_x, coord_y;
    int32_t start_x, start_y;
    int32_t random;
} random_cache_t;

enum { TE_CAP = 64 };
enum { DOLL_CAP = 16, DOLL_FIELDS_CAP = 4096 };

/* Per-sim state (tr_tick_sim_pool id 43). The tile-entity dictionaries,
 * doll players and preview _data array of the checkpoint tree point into
 * it; tr_player_tile_object_sim_reset clears it on load. */
enum { TR_PF_POOL_TILE_OBJECT = 43 };
typedef struct {
    preview_t placement_cache;
    random_cache_t random_cache;
    preview_t preview;
    int preview_loaded;
    tr_ck_value_t byid_keys[TE_CAP];
    tr_ck_value_t byid_vals[TE_CAP];
    tr_ck_value_t bypos_keys[TE_CAP];
    tr_ck_value_t bypos_vals[TE_CAP];
    tr_ck_value_t te_fields[2 * TE_CAP][6];
    tr_ck_value_t pv_items[PV_CAP];
    int32_t pv_lengths[2];
} tobj_pool_t;

/* The doll players (pool id 51, 2.6 MB): made by the first display doll or
 * hat rack, so a sim without one does not carry it. */
enum { TR_PF_POOL_DOLLS = 51 };
typedef struct {
    tr_ck_value_t doll_obj[DOLL_CAP];
    tr_ck_value_t doll_fields[DOLL_CAP][DOLL_FIELDS_CAP];
    tr_ck_value_t doll_wrap[DOLL_CAP];
    int32_t doll_used;
} doll_pool_t;

static tobj_pool_t *tobj_pool(tr_tick_sim_t *sim)
{
    return (tobj_pool_t *)tr_tick_sim_pool(sim, TR_PF_POOL_TILE_OBJECT, sizeof(tobj_pool_t));
}

static void pv_reset(preview_t *v)
{
    /* TileObjectPreviewData.Reset. */
    v->active = 0;
    v->size_x = v->size_y = 0;
    v->coord_x = v->coord_y = 0;
    v->start_x = v->start_y = 0;
    v->percent_valid = 0.0f;
    v->type = 0;
    v->style = 0;
    v->alternate = -1;
    v->random = -1;
    if (v->has_data)
        memset(v->data, 0, sizeof(v->data));
}

static int pv_set_size(tr_tick_sim_t *sim, preview_t *v, int32_t x, int32_t y)
{
    /* Size setter: grows _data to the max of both, keeping [i, j]. */
    if (x > v->dsx || y > v->dsy) {
        int32_t nx = x > v->dsx ? x : v->dsx;
        int32_t ny = y > v->dsy ? y : v->dsy;
        int32_t tmp[PV_CAP];
        int32_t i;
        int32_t j;
        if (nx * ny > PV_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED object preview %dx%d", (int)nx, (int)ny);
        memset(tmp, 0, sizeof(tmp));
        if (v->has_data)
            for (i = 0; i < v->dsx; i++)
                for (j = 0; j < v->dsy; j++)
                    tmp[i * ny + j] = v->data[i * v->dsy + j];
        memcpy(v->data, tmp, sizeof(tmp));
        v->dsx = nx;
        v->dsy = ny;
        v->has_data = 1;
    }
    v->size_x = x;
    v->size_y = y;
    return TR_TICK_OK;
}

static void pv_set(preview_t *v, int32_t x, int32_t y, int32_t val)
{
    if (x >= 0 && y >= 0 && x < v->size_x && y < v->size_y)
        v->data[x * v->dsy + y] = val;
}

static void pv_copy(preview_t *dst, const preview_t *src)
{
    /* TileObjectPreviewData.CopyFrom. */
    int32_t i;
    int32_t j;
    dst->type = src->type;
    dst->style = src->style;
    dst->alternate = src->alternate;
    dst->random = src->random;
    dst->active = src->active;
    dst->size_x = src->size_x;
    dst->size_y = src->size_y;
    dst->coord_x = src->coord_x;
    dst->coord_y = src->coord_y;
    dst->start_x = src->start_x;
    dst->start_y = src->start_y;
    dst->percent_valid = src->percent_valid;
    if (!dst->has_data) {
        dst->dsx = src->dsx;
        dst->dsy = src->dsy;
        dst->has_data = 1;
    }
    memset(dst->data, 0, sizeof(dst->data));
    if (dst->dsx < src->dsx || dst->dsy < src->dsy) {
        dst->dsx = src->dsx > dst->dsx ? src->dsx : dst->dsx;
        dst->dsy = src->dsy > dst->dsy ? src->dsy : dst->dsy;
    }
    for (i = 0; i < src->dsx; i++)
        for (j = 0; j < src->dsy; j++)
            dst->data[i * dst->dsy + j] = src->data[i * src->dsy + j];
}

static int platform_proper_top(int16_t frame_x)
{
    /* WorldGen.PlatformProperTopFrame WorldGen.cs 59899. */
    int num = (int)frame_x / 18;

    if ((num < 0 || num > 7) && (num < 12 || num > 16)) {
        if (num >= 25)
            return num <= 26;
        return 0;
    }
    return 1;
}

static int in_list(const int32_t *v, int32_t n, int32_t t)
{
    int32_t i;

    for (i = 0; i < n; i++)
        if (v[i] == t)
            return 1;
    return 0;
}

static int valid_tile_anchor(const tod_t *d, int32_t t)
{
    /* TileObjectData.isValidTileAnchor TileObjectData.cs 1708-1735. */
    if (d->n_invalid_tiles > 0 && in_list(d->invalid_tiles, d->n_invalid_tiles, t))
        return 0;
    if (d->n_valid_tiles < 0)
        return 1;
    return in_list(d->valid_tiles, d->n_valid_tiles, t);
}

static int valid_wall_anchor(const tod_t *d, int32_t wall)
{
    /* TileObjectData.isValidWallAnchor TileObjectData.cs 1737-1753. */
    if (d->n_valid_walls < 0)
        return wall != 0;
    return in_list(d->valid_walls, d->n_valid_walls, wall);
}

static int valid_alternate_anchor(const tod_t *d, int32_t t)
{
    /* TileObjectData.isValidAlternateAnchor TileObjectData.cs 1758-1775. */
    return d->n_alt_tiles > 0 && in_list(d->alt_tiles, d->n_alt_tiles, t);
}

static uint32_t t_bits(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return t_in(sim, x, y) ? sim->ck->world.state[t_id(sim, x, y)].bits : 0;
}

static int t_half(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return (t_bits(sim, x, y) & TR_STATE_HALF_BLOCK) != 0;
}

static int32_t t_slope(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return (int32_t)((t_bits(sim, x, y) & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static int is_tree_trunk(int32_t t)
{
    return t >= 0 && tr_tile_sets_is_atree_trunk(t);
}

/* side: 0 bottom, 1 top, 2 right, 3 left. TileObject.cs 316-534 (one
 * anchor cell). Returns 0 invalid, 1 valid, 2 valid through AnchorType.Tree
 * (the caller then checks the trunk above / below). */
static int anchor_ok(const tr_tick_sim_t *sim, const tod_t *d, int side, int32_t atype,
                     int32_t x, int32_t y)
{
    int32_t t;
    int32_t bt;
    int ok = 0;

    if (!t_nactive(sim, x, y))
        return (atype & TR_TOD_AT_EMPTY_TILE) ? 1 : 0;
    t = t_type(sim, x, y);
    bt = t_block_type(sim, x, y);
    if ((atype & TR_TOD_AT_SOLID_TILE) && m_flag(sim->world.tile_solid, t)
        && !m_flag(sim->world.tile_solid_top, t) && !m_flag(sim->world.tile_no_attach, t)
        && (d->flatten_anchors || bt == 0))
        ok = valid_tile_anchor(d, t);
    switch (side) {
    case 0:
        if (!ok && (atype & (TR_TOD_AT_SOLID_WITH_TOP | TR_TOD_AT_TABLE))) {
            if (tr_tile_sets_platforms(t)) {
                if (!t_half(sim, x, y)
                    && platform_proper_top(sim->ck->world.state[t_id(sim, x, y)].frame_x))
                    ok = 1;
            } else if (m_flag(sim->world.tile_solid, t) && m_flag(sim->world.tile_solid_top, t)) {
                ok = 1;
            }
        }
        if (!ok && (atype & TR_TOD_AT_TABLE) && !tr_tile_sets_platforms(t)
            && m_flag(sim->world.tile_table, t) && bt == 0)
            ok = 1;
        if (!ok && (atype & TR_TOD_AT_SOLID_SIDE) && m_flag(sim->world.tile_solid, t)
            && !m_flag(sim->world.tile_solid_top, t) && (bt == 4 || bt == 5))
            ok = valid_tile_anchor(d, t);
        break;
    case 1: {
        int32_t sl = t_slope(sim, x, y);
        int top_slope = sl == 1 || sl == 2;
        int bottom_slope = sl == 3 || sl == 4;
        int half = t_half(sim, x, y);

        if (!ok && (atype & TR_TOD_AT_SOLID_BOTTOM)
            && ((m_flag(sim->world.tile_solid, t)
                 && (!m_flag(sim->world.tile_solid_top, t)
                     || (tr_tile_sets_platforms(t) && (half || top_slope))))
                || half || top_slope)
            && !tr_tile_sets_not_really_solid(t) && !bottom_slope)
            ok = valid_tile_anchor(d, t);
        if (!ok && (atype & TR_TOD_AT_PLATFORM) && tr_tile_sets_platforms(t))
            ok = valid_tile_anchor(d, t);
        if (!ok && (atype & TR_TOD_AT_PLATFORM_NON_HAMMERED) && tr_tile_sets_platforms(t)
            && sl == 0 && !half)
            ok = valid_tile_anchor(d, t);
        if (!ok && (atype & TR_TOD_AT_PLANTER_BOX) && t == 380)
            ok = valid_tile_anchor(d, t);
        if (!ok && (atype & TR_TOD_AT_SOLID_SIDE) && m_flag(sim->world.tile_solid, t)
            && !m_flag(sim->world.tile_solid_top, t) && (bt == 2 || bt == 3))
            ok = valid_tile_anchor(d, t);
        break;
    }
    default:
        if (!ok && (atype & TR_TOD_AT_SOLID_SIDE) && m_flag(sim->world.tile_solid, t)
            && !m_flag(sim->world.tile_solid_top, t)
            && (side == 2 ? (bt == 2 || bt == 4) : (bt == 3 || bt == 5)))
            ok = valid_tile_anchor(d, t);
        if (!ok && (atype & TR_TOD_AT_TREE) && is_tree_trunk(t))
            return 2;
        break;
    }
    if (!ok && (atype & TR_TOD_AT_ALTERNATE_TILE) && valid_alternate_anchor(d, t))
        ok = 1;
    return ok;
}

static int pad_directions(const tr_tick_sim_t *sim, int32_t i, int32_t j, int *up, int *left,
                          int *right, int *down)
{
    /* WorldGen.CheckProjectilePressurePad_GetPossiblePlacementDirections
     * (topSlope 1|2, bottomSlope 3|4, leftSlope 2|4, rightSlope 1|3). */
    int32_t n_down = -1, n_up = -1, n_left = -1, n_right = -1;
    int32_t tr1 = -1, tr2 = -1, tr3 = -1, tr4 = -1;
    int32_t su = t_slope(sim, i, j - 1), sd = t_slope(sim, i, j + 1);
    int32_t sl = t_slope(sim, i - 1, j), sr = t_slope(sim, i + 1, j);
    const uint8_t *solid = sim->world.tile_solid;
    const uint8_t *noat = sim->world.tile_no_attach;

    if (t_nactive(sim, i, j - 1) && !(su == 3 || su == 4))
        n_up = t_type(sim, i, j - 1);
    if (t_nactive(sim, i, j + 1) && !t_half(sim, i, j + 1) && !(sd == 1 || sd == 2))
        n_down = t_type(sim, i, j + 1);
    if (t_nactive(sim, i - 1, j) && (sl == 0 || sl % 2 != 1))
        n_left = t_type(sim, i - 1, j);
    if (t_nactive(sim, i + 1, j) && (sr == 0 || sr % 2 != 0))
        n_right = t_type(sim, i + 1, j);
    if (t_nactive(sim, i - 1, j + 1))
        tr1 = t_type(sim, i - 1, j + 1);
    if (t_nactive(sim, i + 1, j + 1))
        tr2 = t_type(sim, i + 1, j + 1);
    if (t_nactive(sim, i - 1, j - 1))
        tr3 = t_type(sim, i - 1, j - 1);
    if (t_nactive(sim, i + 1, j - 1))
        tr4 = t_type(sim, i + 1, j - 1);
    *down = n_down >= 0 && m_flag(solid, n_down)
        && (!m_flag(noat, n_down) || tr_tile_sets_platforms(n_down))
        && (sd == 3 || sd == 4 || sd == 0) && !t_half(sim, i, j + 1);
    *up = n_up >= 0 && m_flag(solid, n_up)
        && (!m_flag(noat, n_up) || (tr_tile_sets_platforms(n_up) && t_half(sim, i, j - 1)))
        && (su == 1 || su == 2 || su == 0 || t_half(sim, i, j - 1));
    *left = (n_left >= 0 && m_flag(solid, n_left) && !m_flag(noat, n_left)
             && (sl == 2 || sl == 4 || sl == 0) && !t_half(sim, i - 1, j))
        || (n_left >= 0 && tr_tile_sets_is_beam(n_left))
        || (is_tree_trunk(n_left) && is_tree_trunk(tr3) && is_tree_trunk(tr1));
    *right = (n_right >= 0 && m_flag(solid, n_right) && !m_flag(noat, n_right)
              && (sr == 1 || sr == 3 || sr == 0) && !t_half(sim, i + 1, j))
        || (n_right >= 0 && tr_tile_sets_is_beam(n_right))
        || (is_tree_trunk(n_right) && is_tree_trunk(tr4) && is_tree_trunk(tr2));
    return TR_TICK_OK;
}

static int32_t can_place_pressure_pad(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                                      int32_t style, int32_t alternate)
{
    /* WorldGen.CanPlaceProjectilePressurePad. */
    int up, left, right, down;

    pad_directions(sim, x, y, &up, &left, &right, &down);
    if (!up && !down && !left && !right)
        return -1;
    switch (alternate) {
    case 0: if (!down) return -1; break;
    case 1: if (!up) return -1; break;
    case 2: if (!left) return -1; break;
    case 3: if (!right) return -1; break;
    default: break;
    }
    return style;
}

static int can_place(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type, int32_t style,
                     int32_t dir, int only_check, tile_object_t *out, int *ok)
{
    /* TileObject.CanPlace TileObject.cs 145 (checkStay false). */
    const tod_t *base = tod_get(type, style, 0);
    int32_t num35 = -1;
    const tod_t *best = NULL;
    int32_t num3 = tr_tod_alternates_count(type, style);
    float num4 = -1.0f;
    float num5 = -1.0f;
    int32_t num6 = 0;
    int32_t num7 = -1;
    tobj_pool_t *tpool = tobj_pool(sim);
    preview_t *op;
    int rc;

    if (!tpool)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "tile object pool");
    op = &tpool->preview;
    *ok = 0;
    memset(out, 0, sizeof(*out));
    if (!base)
        return TR_TICK_OK;
    {
        int32_t num = x - base->origin_x;
        int32_t num2 = y - base->origin_y;
        if (num < 0 || num + base->width >= sim->world.max_tiles_x || num2 < 0
            || num2 + base->height >= sim->world.max_tiles_y)
            return TR_TICK_OK;
    }
    /* placementCache ??= new; Reset() TileObject.cs 158-160. */
    pv_reset(&tpool->placement_cache);
    while (num7 < num3) {
        const tod_t *d;
        int32_t num8;
        int32_t num9;
        int32_t rx = 0;
        int32_t ry = 0;
        int32_t rw;
        int32_t rh;
        int32_t num10 = 0;
        int32_t num11 = 0;
        int32_t i;
        int32_t j;
        int side;
        float num22 = 0.0f;
        float num23;
        float num24 = 0.0f;
        float num25 = 0.0f;
        float num33;
        float num34;

        num7++;
        d = tod_get(type, style, num7);
        if (d->direction != TR_TOD_DIR_NONE
            && ((d->direction == TR_TOD_DIR_PLACE_LEFT && dir == 1)
                || (d->direction == TR_TOD_DIR_PLACE_RIGHT && dir == -1)))
            continue;
        num8 = x - d->origin_x;
        num9 = y - d->origin_y;
        if (num8 < 5 || num8 + d->width > sim->world.max_tiles_x - 5 || num9 < 5
            || num9 + d->height > sim->world.max_tiles_y - 5)
            return TR_TICK_OK;
        /* Preview rectangle TileObject.cs 180-251. */
        rw = d->width;
        rh = d->height;
        if (d->top.count != 0) {
            int32_t cs = d->top.start;
            int32_t e1;
            int32_t e2;
            if (ry == 0) { ry = -1; rh++; num11++; }
            if (cs < rx) { rw += rx - cs; num10 += rx - cs; rx = cs; }
            e1 = cs + d->top.count - 1;
            e2 = rx + rw - 1;
            if (e1 > e2) rw += e1 - e2;
        }
        if (d->bottom.count != 0) {
            int32_t cs = d->bottom.start;
            int32_t e1;
            int32_t e2;
            if (ry + rh == d->height) rh++;
            if (cs < rx) { rw += rx - cs; num10 += rx - cs; rx = cs; }
            e1 = cs + d->bottom.count - 1;
            e2 = rx + rw - 1;
            if (e1 > e2) rw += e1 - e2;
        }
        if (d->left.count != 0) {
            int32_t cs = d->left.start;
            int32_t e1;
            int32_t e2;
            if (rx == 0) { rx = -1; rw++; num10++; }
            if (d->left.type & TR_TOD_AT_TREE)
                cs--;
            if (cs < ry) { rh += ry - cs; num11 += ry - cs; ry = cs; }
            e1 = cs + d->left.count - 1;
            if (d->left.type & TR_TOD_AT_TREE)
                e1 += 2;
            e2 = ry + rh - 1;
            if (e1 > e2) rh += e1 - e2;
        }
        if (d->right.count != 0) {
            int32_t cs = d->right.start;
            int32_t e1;
            int32_t e2;
            if (rx + rw == d->width) rw++;
            if (d->right.type & TR_TOD_AT_TREE)
                cs--;
            if (cs < ry) { rh += ry - cs; num11 += ry - cs; ry = cs; }
            e1 = cs + d->right.count - 1;
            if (d->right.type & TR_TOD_AT_TREE)
                e1 += 2;
            e2 = ry + rh - 1;
            if (e1 > e2) rh += e1 - e2;
        }
        if (only_check) {
            pv_reset(op);
            op->active = 1;
            op->type = type;
            op->style = style;
            op->alternate = num7;
            rc = pv_set_size(sim, op, rw, rh);
            if (rc != TR_TICK_OK)
                return rc;
            op->start_x = num10;
            op->start_y = num11;
            op->coord_x = num8 - num10;
            op->coord_y = num9 - num11;
        }
        num23 = (float)(d->width * d->height);
        for (i = 0; i < d->width; i++) {
            for (j = 0; j < d->height; j++) {
                int32_t tx = num8 + i;
                int32_t ty = num9 + j;
                int flag2 = !liquid_place(sim, d, tx, ty);
                int flag3 = 0;
                int flag4 = 0;
                if (d->anchor_wall) {
                    num25 += 1.0f;
                    /* Framing.GetTileSafely: an out-of-world tile has wall 0. */
                    if (!valid_wall_anchor(d, t_in(sim, tx, ty)
                                                  ? (int32_t)sim->ck->world.wall_type[t_id(sim, tx, ty)]
                                                  : 0))
                        flag3 = 1;
                    else
                        num24 += 1.0f;
                }
                if (t_active(sim, tx, ty)) {
                    int32_t tt = t_type(sim, tx, ty);
                    if ((!m_flag(sim->world.tile_cut, tt) || tt == 484 || tt == 654)
                        && !tr_tile_sets_breakable_when_placing(tt))
                        flag4 = 1;
                }
                if (flag4 || flag2 || flag3) {
                    if (only_check)
                        pv_set(op, i + num10, j + num11, 2);
                    continue;
                }
                if (only_check)
                    pv_set(op, i + num10, j + num11, 1);
                num22 += 1.0f;
            }
        }
        /* Anchors in C# order: bottom, top, right, left. */
        for (side = 0; side < 4; side++) {
            const tod_anchor_t *an = side == 0 ? &d->bottom : side == 1 ? &d->top
                : side == 2 ? &d->right : &d->left;
            int32_t k;
            if (an->count == 0)
                continue;
            num25 += (float)an->count;
            for (k = 0; k < an->count; k++) {
                int32_t c = an->start + k;
                int32_t ax;
                int32_t ay;
                int32_t px;
                int32_t py;
                int good;
                switch (side) {
                case 0: ax = num8 + c; ay = num9 + d->height; px = c; py = d->height; break;
                case 1: ax = num8 + c; ay = num9 - 1; px = c; py = -1; break;
                case 2: ax = num8 + d->width; ay = num9 + c; px = d->width; py = c; break;
                default: ax = num8 - 1; ay = num9 + c; px = -1; py = c; break;
                }
                good = anchor_ok(sim, d, side, an->type, ax, ay);
                if (good == 2) {
                    /* AnchorType.Tree TileObject.cs 441-470 / 509-538: the
                     * first and last cells also check the trunk beyond. */
                    if (k == 0) {
                        num25 += 1.0f;
                        if (t_nactive(sim, ax, ay - 1) && is_tree_trunk(t_type(sim, ax, ay - 1))) {
                            num24 += 1.0f;
                            if (only_check)
                                pv_set(op, px + num10, py + num11 - 1, 1);
                        } else if (only_check) {
                            pv_set(op, px + num10, py + num11 - 1, 2);
                        }
                    }
                    if (k == an->count - 1) {
                        num25 += 1.0f;
                        if (t_nactive(sim, ax, ay + 1) && is_tree_trunk(t_type(sim, ax, ay + 1))) {
                            num24 += 1.0f;
                            if (only_check)
                                pv_set(op, px + num10, py + num11 + 1, 1);
                        } else if (only_check) {
                            pv_set(op, px + num10, py + num11 + 1, 2);
                        }
                    }
                }
                if (only_check)
                    pv_set(op, px + num10, py + num11, good ? 1 : 2);
                if (good)
                    num24 += 1.0f;
            }
        }
        if (d->check_hook != TR_TOD_CHECK_NONE) {
            /* HookCheckIfCanPlace TileObject.cs 558-569, called with the
             * cursor coordinates (processedCoordinates only reads Origin). */
            int32_t empty;
            if (d->check_hook == TR_TOD_CHECK_PYLON) {
                /* TETeleportationPylon.PlacementPreviewHook_CheckIfCanPlace
                 * TETeleportationPylon.cs 161-171 (PylonLoader null). */
                int has;
                rc = tr_pylon_system_has_type(sim, style, &has);
                if (rc != TR_TICK_OK)
                    return rc;
                empty = has ? 1 : 0;
            } else if (d->check_hook == TR_TOD_CHECK_FIND_EMPTY_CHEST) {
                rc = tr_world_find_empty_chest(sim, x, y, &empty);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                empty = can_place_pressure_pad(sim, x, y, style, num7);
            }
            if (empty == d->check_bad_return && d->check_bad_response == 0) {
                num24 = 0.0f;
                num22 = 0.0f;
                if (only_check) {
                    int32_t ii;
                    int32_t jj;
                    for (ii = 0; ii < op->size_x; ii++)
                        for (jj = 0; jj < op->size_y; jj++)
                            if (op->data[ii * op->dsy + jj] != 0)
                                op->data[ii * op->dsy + jj] = 2;
                }
            }
        }
        num33 = num24 / num25;
        if (num25 == 0.0f)
            num33 = 1.0f;
        num34 = num22 / num23;
        if (num34 == 1.0f && num25 == 0.0f) {
            num33 = 1.0f;
            num34 = 1.0f;
        }
        if (num33 == 1.0f && num34 == 1.0f) {
            num4 = 1.0f;
            num5 = 1.0f;
            num6 = num7;
            best = d;
            break;
        }
        if (num33 > num4 || (num33 == num4 && num34 > num5)) {
            pv_copy(&tpool->placement_cache, op);
            num4 = num33;
            num5 = num34;
            best = d;
            num6 = num7;
        }
    }
    if (base && base->random_style_range > 0) {
        /* TileObject.cs 599-631 (forcedRandom is null on this path). */
        int flag9 = 1;
        int32_t num40;
        if (tpool->random_cache.has && tpool->random_cache.type == type) {
            if (!best)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "TileObject randomCache with no tileObjectData TileObject.cs 609");
            flag9 = (tpool->random_cache.coord_x + tpool->random_cache.start_x != x - best->origin_x
                     || tpool->random_cache.coord_y + tpool->random_cache.start_y != y - best->origin_y);
        }
        num40 = tr_rng_next_max(&sim->main_rand, base->random_style_range, 625u);
        num35 = !flag9 ? tpool->random_cache.random : num40;
    }
    if (only_check) {
        /* TileObject.cs 657-666. */
        if (num4 != 1.0f || num5 != 1.0f) {
            pv_copy(op, &tpool->placement_cache);
            num7 = num6;
        }
        op->random = num35;
        if (base && base->random_style_range > 0) {
            tpool->random_cache.has = 1;
            tpool->random_cache.type = op->type;
            tpool->random_cache.coord_x = op->coord_x;
            tpool->random_cache.coord_y = op->coord_y;
            tpool->random_cache.start_x = op->start_x;
            tpool->random_cache.start_y = op->start_y;
            tpool->random_cache.random = op->random;
        }
    }
    if (!best)
        return TR_TICK_OK;
    out->x = x - best->origin_x;
    out->y = y - best->origin_y;
    out->type = type;
    out->style = style;
    out->alternate = num7;
    out->random = num35;
    *ok = (num4 == 1.0f && num5 == 1.0f);
    return TR_TICK_OK;
}

static int place_object(tr_tick_sim_t *sim, const tile_object_t *o, int *placed)
{
    /* TileObject.Place TileObject.cs 24-144. */
    const tod_t *d = tod_get(o->type, o->style, o->alternate);
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5 = 0;
    int32_t i;
    int32_t j;
    int rc;

    *placed = 0;
    if (!d)
        return TR_TICK_OK;
    if (d->place_override) {
        /* HookPlaceOverride (processedCoordinates: the top-left) TileObject.cs
         * 30-44: WorldGen.PlaceXmasTree_Direct, the only vanilla override;
         * it returns 0, never the -1 badReturn. Main.tile is in range here
         * (CanPlace kept the object 5 tiles inside the world). */
        int16_t a;
        int16_t b;
        for (a = 0; a < 4; a++) {
            for (b = 0; b < 8; b++) {
                size_t id = t_id(sim, o->x + a, o->y + b);
                sim->ck->world.state[id].bits |= TR_STATE_ACTIVE;
                sim->ck->world.tile_type[id] = (uint16_t)o->type;
                sim->ck->world.state[id].frame_x = (int16_t)((a == 0 && b == 0) ? 10 : a);
                sim->ck->world.state[id].frame_y = (int16_t)((a == 0 && b == 0) ? 0 : b);
                tr_tick_mark_tile_dirty(sim->ck, o->x + a, o->y + b);
            }
        }
        goto flatten;
    }
    num4 = o->style * d->style_multiplier + d->style + (o->random >= 0 ? o->random : 0);
    if (d->style_wrap_limit > 0) {
        num5 = num4 / d->style_wrap_limit * d->style_line_skip;
        num4 %= d->style_wrap_limit;
    }
    {
        /* CoordinateFullWidth / FullHeight: TileObjectData.Calculate
         * TileObjectData.cs 1609-1623 (all CoordinateHeights entries). */
        int32_t full_w = (d->coord_width + d->coord_padding) * d->width + d->padfix_x;
        int32_t full_h = 0;
        for (j = 0; j < d->n_heights; j++)
            full_h += d->heights[j] + d->coord_padding;
        full_h += d->padfix_y;
        if (d->style_horizontal) {
            num2 = full_w * num4;
            num3 = full_h * num5;
        } else {
            num2 = full_w * num5;
            num3 = full_h * num4;
        }
    }
    for (i = 0; i < d->width; i++) {
        for (j = 0; j < d->height; j++) {
            int32_t tx = o->x + i;
            int32_t ty = o->y + j;
            int32_t tt;
            if (!t_active(sim, tx, ty))
                continue;
            tt = t_type(sim, tx, ty);
            if (tt != 484 && (m_flag(sim->world.tile_cut, tt)
                              || tr_tile_sets_breakable_when_placing(tt))) {
                rc = tr_tick_kill_tile(sim, tx, ty);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    for (i = 0; i < d->width; i++) {
        int32_t num8 = num2 + i * (d->coord_width + d->coord_padding);
        int32_t num9 = num3;
        for (j = 0; j < d->height; j++) {
            int32_t tx = o->x + i;
            int32_t ty = o->y + j;
            if (t_in(sim, tx, ty) && !t_active(sim, tx, ty)) {
                size_t id = t_id(sim, tx, ty);
                sim->ck->world.state[id].bits |= TR_STATE_ACTIVE;
                sim->ck->world.state[id].frame_x = (int16_t)num8;
                sim->ck->world.state[id].frame_y = (int16_t)num9;
                sim->ck->world.tile_type[id] = (uint16_t)o->type;
                tr_tick_mark_tile_dirty(sim->ck, tx, ty);
            }
            num9 += d->heights[j] + d->coord_padding;
        }
    }
flatten:
    if (d->flatten_anchors) {
        /* TileObject.cs 95-141: SlopeTile solid sloped anchors flat. */
        int side;
        for (side = 0; side < 4; side++) {
            const tod_anchor_t *an = side == 0 ? &d->bottom : side == 1 ? &d->top
                : side == 2 ? &d->right : &d->left;
            int32_t k;
            if (an->count == 0 || !(an->type & TR_TOD_AT_SOLID_TILE))
                continue;
            for (k = 0; k < an->count; k++) {
                int32_t ax;
                int32_t ay;
                int32_t at;
                switch (side) {
                case 0: ax = o->x + an->start + k; ay = o->y + d->height; break;
                case 1: ax = o->x + an->start + k; ay = o->y - 1; break;
                case 2: ax = o->x + d->width; ay = o->y + an->start + k; break;
                default: ax = o->x - 1; ay = o->y + an->start + k; break;
                }
                /* Framing.GetTileSafely: type is read even when inactive. */
                at = t_in(sim, ax, ay) ? (int32_t)sim->ck->world.tile_type[t_id(sim, ax, ay)] : 0;
                if (m_flag(sim->world.tile_solid, at) && !m_flag(sim->world.tile_solid_top, at)
                    && t_block_type(sim, ax, ay) != 0) {
                    rc = tr_tick_slope_tile(sim, ax, ay);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    *placed = 1;
    return TR_TICK_OK;
}

/* TileEntity dictionaries ------------------------------------------------ */


static const char k_te_dummy[] = "Terraria.GameContent.Tile_Entities.TETrainingDummy";
static const char k_te_logic[] = "Terraria.GameContent.Tile_Entities.TELogicSensor";
static const char k_te_logic_enum[] =
    "Terraria.GameContent.Tile_Entities.TELogicSensor+LogicCheckType, tModLoader, Version=1.4.4.9, Culture=neutral, PublicKeyToken=null";
static const char *k_te_dummy_names[4] = { "ID", "Position", "type", "npc" };
static const char *k_te_item_names[4] = { "ID", "Position", "type", "item" };
static const char *k_te_doll_names[6] = { "ID", "Position", "type", "_dollPlayer", "_dyes",
                                          "_items" };
static const char *k_te_pylon_names[3] = { "ID", "Position", "type" };
static const struct { int hook; const char *name; } k_te_kinds[] = {
    { HOOK_ITEM_FRAME, "Terraria.GameContent.Tile_Entities.TEItemFrame" },
    { HOOK_WEAPONS_RACK, "Terraria.GameContent.Tile_Entities.TEWeaponsRack" },
    { HOOK_FOOD_PLATTER, "Terraria.GameContent.Tile_Entities.TEFoodPlatter" },
    { HOOK_HAT_RACK, "Terraria.GameContent.Tile_Entities.TEHatRack" },
    { HOOK_DISPLAY_DOLL, "Terraria.GameContent.Tile_Entities.TEDisplayDoll" },
    { HOOK_PYLON, "Terraria.GameContent.Tile_Entities.TETeleportationPylon" },
};
static const char *k_te_logic_names[6] = { "ID", "Position", "type", "CountedData", "On",
                                           "logicCheck" };


/* _dollPlayer = new Player() (TEDisplayDoll.cs 36 / TEHatRack.cs 35): a
 * copy of Main.player[255], which Main.Initialize built with new Player()
 * and whoAmI = 255 (Main.cs 6042-6045) and nothing touches while
 * inactive; the doll's whoAmI is the constructor's 0. Nested values are
 * shared with the source, which neither side writes. */

static int new_doll_player(tr_tick_sim_t *sim, tr_ck_value_t *dst)
{
    const tr_tick_player_pool_t *pool = &sim->ck->players;
    const tr_ck_value_t *elem;
    const tr_ck_value_t *src;
    tr_ck_value_t *obj;
    int32_t c;
    int32_t i;

    doll_pool_t *tpool = (doll_pool_t *)tr_tick_sim_pool(sim, TR_PF_POOL_DOLLS, sizeof(doll_pool_t));

    if (!tpool)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "doll pool");
    if (pool->count < 256 || !pool->objects)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.player[255] missing for new Player()");
    /* Main.player[255] loads as a raw byte range (tr_tick_player_pool_t);
     * nothing binds it while the doll is inactive, so decode it here. */
    if (tr_tick_player_pool_decode(sim->ck, 255) != TR_CK_OK)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.player[255] is not an object");
    elem = &pool->objects[255];
    src = elem->kind == TR_CK_KIND_NULLABLE ? elem->u.inner : elem;
    if (!src || src->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.player[255] is not an object");
    if (tpool->doll_used >= DOLL_CAP || src->n > DOLL_FIELDS_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED more than %d doll players", DOLL_CAP);
    c = tpool->doll_used++;
    obj = &tpool->doll_obj[c];
    *obj = *src;
    memcpy(tpool->doll_fields[c], src->u.object.fields, (size_t)src->n * sizeof(tr_ck_value_t));
    obj->u.object.fields = tpool->doll_fields[c];
    /* Then the TE constructor's hair = 15, skinColor = Color.White,
     * skinVariant = 10 (TEDisplayDoll.cs 37-39, TEHatRack.cs 36-38).
     * releaseUseItem reads true on Main.player[255] (the input pass sets it
     * for every slot); new Player() leaves it false. */
    for (i = 0; i < obj->n; i++) {
        const char *nm = obj->u.object.names[i];
        tr_ck_value_t *v = &tpool->doll_fields[c][i];
        if (!nm)
            continue;
        if (strcmp(nm, "whoAmI") == 0 && v->kind == TR_CK_KIND_I32)
            v->u.i32 = 0;
        else if (strcmp(nm, "hair") == 0 && v->kind == TR_CK_KIND_I32)
            v->u.i32 = 15;
        else if (strcmp(nm, "skinVariant") == 0 && v->kind == TR_CK_KIND_I32)
            v->u.i32 = 10;
        else if (strcmp(nm, "skinColor") == 0 && v->kind == TR_CK_KIND_COLOR)
            v->u.color.r = v->u.color.g = v->u.color.b = v->u.color.a = 255;
        else if (strcmp(nm, "releaseUseItem") == 0 && v->kind == TR_CK_KIND_BOOL)
            v->b = 0;
    }
    if (elem->kind == TR_CK_KIND_NULLABLE) {
        tpool->doll_wrap[c] = *obj;
        *dst = *elem;
        dst->u.inner = &tpool->doll_wrap[c];
    } else {
        *dst = *obj;
    }
    return TR_TICK_OK;
}

static tr_ck_value_t *section_field(tr_tick_sim_t *sim, const char *name)
{
    tr_ck_section_t *sec;
    int32_t i;
    if (!sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[3];
    for (i = 0; i < sec->field_count; i++)
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    return NULL;
}

static int dict_take(tr_tick_sim_t *sim, tr_ck_value_t *dict, tr_ck_value_t *keys,
                     tr_ck_value_t *vals)
{
    /* Move a checkpoint dictionary (or the empty list the loader leaves) onto
     * the static pools so entries can be appended. */
    int32_t n;
    if (dict->kind == TR_CK_KIND_DICT && dict->u.dict.keys == keys)
        return TR_TICK_OK;
    n = (dict->kind == TR_CK_KIND_DICT || dict->kind == TR_CK_KIND_LIST) ? dict->n : -1;
    if (n < 0 || n > TE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TileEntity dictionary kind %d n %d",
                                (int)dict->kind, (int)dict->n);
    if (n > 0 && dict->kind == TR_CK_KIND_DICT) {
        memcpy(keys, dict->u.dict.keys, (size_t)n * sizeof(*keys));
        memcpy(vals, dict->u.dict.vals, (size_t)n * sizeof(*vals));
    } else if (n > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TileEntity dictionary as list n %d",
                                (int)n);
    }
    dict->kind = TR_CK_KIND_DICT;
    dict->u.dict.keys = keys;
    dict->u.dict.vals = vals;
    dict->n = n;
    return TR_TICK_OK;
}

static int te_add(tr_tick_sim_t *sim, int hook, int32_t x, int32_t y, int32_t logic_check,
                  int on, int32_t *out_id)
{
    /* TETrainingDummy.Place TETrainingDummy.cs 93 / TELogicSensor.Place
     * TELogicSensor.cs 293: AssignNewID, then ByID[ID] and ByPosition[pos]
     * (two copies in the checkpoint, as the loader keeps them). */
    tr_ck_value_t *byid = section_field(sim, "TileEntity.ByID");
    tr_ck_value_t *bypos = section_field(sim, "TileEntity.ByPosition");
    tr_ck_value_t *next = section_field(sim, "TileEntity.TileEntitiesNextID");
    tobj_pool_t *tpool = tobj_pool(sim);
    int32_t id;
    int32_t c;
    int rc;

    if (!tpool)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "tile object pool");
    if (!byid || !bypos || !next || next->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TileEntity collections missing");
    rc = dict_take(sim, byid, tpool->byid_keys, tpool->byid_vals);
    if (rc == TR_TICK_OK)
        rc = dict_take(sim, bypos, tpool->bypos_keys, tpool->bypos_vals);
    if (rc != TR_TICK_OK)
        return rc;
    if (byid->n >= TE_CAP || bypos->n >= TE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED more than %d tile entities", TE_CAP);
    id = next->u.i32;
    next->u.i32++;
    for (c = 0; c < 2; c++) {
        tr_ck_value_t *dict = c == 0 ? byid : bypos;
        tr_ck_value_t *key = &dict->u.dict.keys[dict->n];
        tr_ck_value_t *val = &dict->u.dict.vals[dict->n];
        tr_ck_value_t *f = tpool->te_fields[(dict->n) * 2 + c];
        memset(key, 0, sizeof(*key));
        memset(val, 0, sizeof(*val));
        memset(f, 0, sizeof(tpool->te_fields[0]));
        if (c == 0) {
            key->kind = TR_CK_KIND_I32;
            key->u.i32 = id;
        } else {
            key->kind = TR_CK_KIND_POINT16;
            key->u.point16.x = (int16_t)x;
            key->u.point16.y = (int16_t)y;
        }
        val->kind = TR_CK_KIND_OBJECT;
        val->u.object.fields = f;
        f[0].kind = TR_CK_KIND_I32;
        f[0].u.i32 = id;
        f[1].kind = TR_CK_KIND_POINT16;
        f[1].u.point16.x = (int16_t)x;
        f[1].u.point16.y = (int16_t)y;
        f[2].kind = TR_CK_KIND_U8;
        if (hook >= HOOK_ITEM_FRAME) {
            /* TEItemFrame / TEWeaponsRack / TEFoodPlatter (): item = new
             * Item(); TEHatRack (2) / TEDisplayDoll (8): _items and _dyes
             * filled with new Item(); TETeleportationPylon: base fields.
             * The two dictionaries reference one object in C#; the
             * checkpoint keeps two copies (built twice here). */
            size_t q;
            for (q = 0; q < sizeof(k_te_kinds) / sizeof(k_te_kinds[0]); q++)
                if (k_te_kinds[q].hook == hook)
                    break;
            val->u.object.type_name = k_te_kinds[q].name;
            val->u.object.type_len = (int32_t)strlen(k_te_kinds[q].name);
            switch (hook) {
            case HOOK_ITEM_FRAME:
                f[2].u8v = sim->world.tile_entities_te_item_frame_my_entity_id;
                break;
            case HOOK_WEAPONS_RACK:
                f[2].u8v = sim->world.tile_entities_te_weapons_rack_my_entity_id;
                break;
            case HOOK_FOOD_PLATTER:
                f[2].u8v = sim->world.tile_entities_te_food_platter_my_entity_id;
                break;
            case HOOK_HAT_RACK:
                f[2].u8v = sim->world.tile_entities_te_hat_rack_my_entity_id;
                break;
            case HOOK_DISPLAY_DOLL:
                f[2].u8v = sim->world.tile_entities_te_display_doll_my_entity_id;
                break;
            default:
                f[2].u8v = sim->world.tile_entities_te_teleportation_pylon_my_entity_id;
                break;
            }
            if (hook == HOOK_HAT_RACK || hook == HOOK_DISPLAY_DOLL) {
                int32_t len = hook == HOOK_HAT_RACK ? 2 : 8;
                val->u.object.names = k_te_doll_names;
                val->n = 6;
                TR_TRY(new_doll_player(sim, &f[3]));
                TR_TRY(tr_world_new_item_array(sim, len, &f[4]));
                TR_TRY(tr_world_new_item_array(sim, len, &f[5]));
            } else if (hook == HOOK_PYLON) {
                val->u.object.names = k_te_pylon_names;
                val->n = 3;
            } else {
                val->u.object.names = k_te_item_names;
                val->n = 4;
                TR_TRY(tr_world_new_item_value(sim, &f[3]));
            }
        } else if (hook == HOOK_TRAINING_DUMMY) {
            val->u.object.type_name = k_te_dummy;
            val->u.object.type_len = (int32_t)(sizeof(k_te_dummy) - 1);
            val->u.object.names = k_te_dummy_names;
            val->n = 4;
            f[2].u8v = sim->world.tile_entities_te_training_dummy_my_entity_id;
            f[3].kind = TR_CK_KIND_I32;
            f[3].u.i32 = -1; /* TETrainingDummy() npc = -1 */
        } else {
            val->u.object.type_name = k_te_logic;
            val->u.object.type_len = (int32_t)(sizeof(k_te_logic) - 1);
            val->u.object.names = k_te_logic_names;
            val->n = 6;
            f[2].u8v = sim->world.tile_entities_te_logic_sensor_my_entity_id;
            f[3].kind = TR_CK_KIND_I32;
            f[3].u.i32 = 0;
            f[4].kind = TR_CK_KIND_BOOL;
            f[4].b = on ? 1 : 0;
            f[5].kind = TR_CK_KIND_ENUM;
            f[5].u.enumv.type_name = k_te_logic_enum;
            f[5].u.enumv.type_len = (int32_t)(sizeof(k_te_logic_enum) - 1);
            f[5].u.enumv.raw = logic_check;
        }
        dict->n++;
    }
    tr_tick_collections_touch(sim->ck, "TileEntity.ByID");
    tr_tick_collections_touch(sim->ck, "TileEntity.ByPosition");
    tr_tick_collections_touch(sim->ck, "TileEntity.TileEntitiesNextID");
    *out_id = id;
    return TR_TICK_OK;
}

static int logic_figure_check_type(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *check,
                                   int *on)
{
    /* TELogicSensor.FigureCheckType TELogicSensor.cs 151-185 + GetState. */
    int32_t fy;
    *check = 0;
    *on = 0;
    if (!t_in(sim, x, y))
        return TR_TICK_OK;
    fy = sim->ck->world.state[t_id(sim, x, y)].frame_y / 18;
    switch (fy) {
    case 0: *check = 1; break;
    case 1: *check = 2; break;
    case 2: *check = 3; break;
    case 3: *check = 4; break;
    case 4: *check = 5; break;
    case 5: *check = 6; break;
    case 6: *check = 7; break;
    default: *check = 0; break;
    }
    if (*check == 1)
        *on = sim->world.day_time ? 1 : 0;
    else if (*check == 2)
        *on = sim->world.day_time ? 0 : 1;
    else if (*check == 3) {
        /* PlayerAbove reads the static playerBox (TELogicSensor.cs 193-205). */
        int rc = tr_world_logic_sensor_player_above(sim, x, y, on);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Water/Lava/Honey/Liquid with no instance: false (TELogicSensor.cs 210). */
    return TR_TICK_OK;
}

static void logic_get_frame(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t check, int on)
{
    /* TELogicSensor.GetFrame TELogicSensor.cs 252-281. */
    size_t id;
    static const int16_t k_fy[8] = { 0, 0, 18, 36, 54, 72, 90, 108 };
    if (!t_in(sim, x, y))
        return;
    id = t_id(sim, x, y);
    sim->ck->world.state[id].frame_x = (int16_t)(on ? 18 : 0);
    sim->ck->world.state[id].frame_y = (check >= 0 && check < 8) ? k_fy[check] : 0;
    tr_tick_mark_tile_dirty(sim->ck, x, y);
}

static int post_place_hook(tr_tick_sim_t *sim, const tile_object_t *o, int32_t tx, int32_t ty,
                           int32_t type, int32_t style)
{
    /* TileObjectData.CallPostPlacementPlayerHook TileObjectData.cs 5068-5080:
     * GetTileData(type, style, data.alternate) with the item placeStyle. */
    const tod_t *d = style >= 0 ? tod_get(type, style, o->alternate) : NULL;
    int32_t id;
    int rc;
    if (!d || d->post_hook == TR_TOD_POST_NONE)
        return TR_TICK_OK;
    if (d->post_processed) {
        tx -= d->origin_x;
        ty -= d->origin_y;
    }
    if (sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED placement hook netMode 1");
    switch (d->post_hook) {
    case TR_TOD_POST_CHEST: {
        /* Chest.AfterPlacement_Hook Chest.cs 797-815: OriginToTopLeft with
         * GetTileData(type, style), FindEmptyChest, new Chest. */
        const tod_t *bd = tod_get(type, style, 0);
        int32_t num;
        int32_t cx = tx - bd->origin_x;
        int32_t cy = ty - bd->origin_y;
        rc = tr_world_find_empty_chest(sim, cx, cy, &num);
        if (rc != TR_TICK_OK || num == -1)
            return rc;
        return tr_world_chest_create(sim, cx, cy, num);
    }
    case TR_TOD_POST_ITEM_FRAME:
        /* TEItemFrame.Hook_AfterPlacement TEItemFrame.cs 54-63. */
        return te_add(sim, HOOK_ITEM_FRAME, tx, ty, 0, 0, &id);
    case TR_TOD_POST_WEAPONS_RACK:
        /* TEWeaponsRack.Hook_AfterPlacement TEWeaponsRack.cs 63-72. */
        return te_add(sim, HOOK_WEAPONS_RACK, tx, ty, 0, 0, &id);
    case TR_TOD_POST_FOOD_PLATTER:
        /* TEFoodPlatter.Hook_AfterPlacement TEFoodPlatter.cs 54-63. */
        return te_add(sim, HOOK_FOOD_PLATTER, tx, ty, 0, 0, &id);
    case TR_TOD_POST_HAT_RACK:
        /* TEHatRack.Hook_AfterPlacement TEHatRack.cs 68-77. */
        return te_add(sim, HOOK_HAT_RACK, tx - 1, ty - 3, 0, 0, &id);
    case TR_TOD_POST_DISPLAY_DOLL:
        /* TEDisplayDoll.Hook_AfterPlacement TEDisplayDoll.cs 69-78. */
        return te_add(sim, HOOK_DISPLAY_DOLL, tx, ty - 2, 0, 0, &id);
    case TR_TOD_POST_PYLON:
        /* TETeleportationPylon.PlacementPreviewHook_AfterPlacement and Place
         * TETeleportationPylon.cs 46-59, 150-159. */
        rc = te_add(sim, HOOK_PYLON, tx - 1, ty - 3, 0, 0, &id);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_pylon_system_request_immediate_update(sim);
    case TR_TOD_POST_TRAINING_DUMMY:
        /* TETrainingDummy.Hook_AfterPlacement TETrainingDummy.cs 107. */
        return te_add(sim, HOOK_TRAINING_DUMMY, tx - 1, ty - 2, 0, 0, &id);
    case TR_TOD_POST_LOGIC_SENSOR: {
        /* TELogicSensor.Hook_AfterPlacement TELogicSensor.cs 307-320, then
         * FigureCheckState (TELogicSensor.cs 246-250) on the new entity. */
        int32_t check;
        int on;
        rc = logic_figure_check_type(sim, tx, ty, &check, &on);
        if (rc != TR_TICK_OK)
            return rc;
        logic_get_frame(sim, tx, ty, check, on);
        rc = logic_figure_check_type(sim, tx, ty, &check, &on);
        if (rc != TR_TICK_OK)
            return rc;
        logic_get_frame(sim, tx, ty, check, on);
        return te_add(sim, HOOK_LOGIC_SENSOR, tx, ty, check, on, &id);
    }
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED post-placement hook %d type %d TileObjectData.cs:5079",
                                (int)d->post_hook, (int)type);
    }
}

static int block_placement(tr_tick_sim_t *sim, const tile_object_t *o, int *can)
{
    /* Player.cs 34106-34190: BlockPlacementIfOverPlayers, then the repeated
     * pigronata, pumpkin and coral / beach pile blocks (call order at
     * Player.cs 32879-32882). */
    int32_t tx = sim->world.player_tile_target_x;
    int32_t ty = sim->world.player_tile_target_y;
    int32_t w = 0;
    int32_t h = 0;
    int32_t i;

    switch (o->type) {
    case 138: case 664: case 484: w = 32; h = 32; break;
    case 235: w = 48; h = 16; break;
    case 476: w = 16; h = 16; break;
    case 387: w = 32; h = 16; break;
    default: break;
    }
    if (w != 0) {
        int32_t rx = o->x * 16;
        int32_t ry = o->y * 16;
        for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
            const tr_tick_player_t *pl = &sim->players[i];
            int32_t px;
            int32_t py;
            if (!pl->active || pl->dead || pl->ghost)
                continue;
            px = (int32_t)pl->position.x;
            py = (int32_t)pl->position.y;
            if (rx < px + pl->width && px < rx + w && ry < py + pl->height && py < ry + h) {
                *can = 0;
                break;
            }
        }
    }
    if (o->type == 454) {
        for (i = -2; i < 2; i++)
            if (t_active(sim, tx + i, ty) && t_type(sim, tx + i, ty) == 454)
                *can = 0;
    }
    if (o->type == 254) {
        /* WorldGen.CanCutTile (tML, TilePlacement context): the tile below
         * is not 78 / 380 / 579, and a pumpkin cuts only when frameX >= 144
         * (Main.tile types are read even when inactive). */
        int32_t a;
        int32_t b;
        for (a = -1; a < 1; a++) {
            for (b = 0; b < 2; b++) {
                int32_t cx = tx + b;
                int32_t cy = ty + a;
                int32_t below = t_in(sim, cx, cy + 1)
                    ? (int32_t)sim->ck->world.tile_type[t_id(sim, cx, cy + 1)] : 0;
                int cut = 0;
                if (below != 78 && below != 380 && below != 579) {
                    cut = 1;
                    if (t_in(sim, cx, cy) && sim->ck->world.tile_type[t_id(sim, cx, cy)] == 254)
                        cut = sim->ck->world.state[t_id(sim, cx, cy)].frame_x >= 144;
                }
                if (!cut)
                    *can = 0;
            }
        }
    }
    if (o->type == 81 || o->type == 324) {
        if (t_active(sim, tx, ty)) {
            int32_t tt = t_type(sim, tx, ty);
            if (m_flag(sim->world.tile_cut, tt) || tr_tile_sets_breakable_when_placing(tt)
                || (tt >= 373 && tt <= 375) || tt == 461)
                *can = 0;
        }
    }
    return TR_TICK_OK;
}

/* PlaceThing_Tiles_GetAutoAccessoryCache Player.cs:33362-33384: the tile
 * types under the object's top-left, -1 where inactive. Snapshotted before
 * TileObject.Place runs. */
static void snapshot_auto_accessory_cache(tr_tick_sim_t *sim, const tile_object_t *o,
                                          const tr_tod_t *d, int32_t *caches)
{
    int32_t i;
    int32_t j;

    for (i = 0; i < d->width; i++)
        for (j = 0; j < d->height; j++)
            caches[i * d->height + j] = t_active(sim, o->x + i, o->y + j)
                ? (int32_t)t_type(sim, o->x + i, o->y + j) : -1;
}

/* PlaceThing_Tiles_PlaceIt_AutoPaintAndActuate Player.cs:33469-33521 over the
 * object's typeCaches grid. The TML override at 33489-33492 walks the full
 * grid; flag2 still reads the target tile, not topLeft (Player.cs:33473). */
static int auto_paint_actuate_object(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                     const tile_object_t *o, int32_t tile_to_create,
                                     const tr_tod_t *d, const int32_t *caches)
{
    int32_t i;
    int32_t j;
    int flag2;
    int rc;

    if (!p->auto_paint && !p->auto_actuator)
        return TR_TICK_OK;
    if (!d)
        return TR_TICK_OK;
    flag2 = (tr_tile_sets_platforms((int32_t)t_type(sim,
                sim->world.player_tile_target_x, sim->world.player_tile_target_y))
             && tr_tile_sets_platforms(tile_to_create)) ? 1 : 0;
    for (i = 0; i < d->width; i++) {
        for (j = 0; j < d->height; j++) {
            int32_t cx = o->x + i;
            int32_t cy = o->y + j;
            int32_t cache = caches[i * d->height + j];
            int active = t_active(sim, cx, cy);
            int32_t t = active ? (int32_t)t_type(sim, cx, cy) : 0;
            if ((!active && cache == -1)
                || (active && !flag2
                    && (cache == (int32_t)t || t != tile_to_create)))
                continue;
            if (p->auto_paint && p->builder_acc_status[3] == 0) {
                rc = tr_player_try_painting(sim, p, cx, cy, 0, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (!p->auto_actuator || p->builder_acc_status[2] != 0)
                continue;
            rc = tr_player_place_actuator(sim, p, cx, cy);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_player_place_tile_object(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *it, int32_t tile_to_create,
                                int32_t style, int *flag_out)
{
    tile_object_t o;
    const tr_tod_t *pd;
    int32_t caches[PV_CAP];
    int ok = 0;
    int placed = 0;
    int32_t tx = sim->world.player_tile_target_x;
    int32_t ty = sim->world.player_tile_target_y;
    int rc;

    /* Player.cs 32876-32888 newObjectType branch. */
    *flag_out = 0;
    rc = can_place(sim, tx, ty, tile_to_create, style, p->direction, 0, &o, &ok);
    if (rc != TR_TICK_OK)
        return rc;
    rc = block_placement(sim, &o, &ok);
    if (rc != TR_TICK_OK)
        return rc;
    if (!ok)
        return TR_TICK_OK;
    pd = tod_get(o.type, o.style, o.alternate);
    if ((p->auto_paint || p->auto_actuator) && pd) {
        if (pd->width < 0 || pd->height < 0 || pd->width * pd->height > PV_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED auto accessory cache %dx%d",
                                    (int)pd->width, (int)pd->height);
        snapshot_auto_accessory_cache(sim, &o, pd, caches);
    }
    /* PlaceThing_Tiles_PlaceIt Player.cs 33135-33183, newObjectType. */
    rc = place_object(sim, &o, &placed);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_tick_square_tile_frame(sim, tx, ty);
    if (rc != TR_TICK_OK)
        return rc;
    if (!placed)
        return TR_TICK_OK;
    *flag_out = 1;
    rc = post_place_hook(sim, &o, tx, ty, tile_to_create, it->place_style);
    if (rc != TR_TICK_OK)
        return rc;
    /* PlaceThing_Tiles_PlaceIt_AutoPaintAndActuate Player.cs:33181. */
    return auto_paint_actuate_object(sim, p, &o, tile_to_create, pd, caches);
}
int tr_world_chest_create_find(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *index)
{
    int32_t num;
    int rc;

    *index = -1;
    rc = tr_world_find_empty_chest(sim, x, y, &num);
    if (rc != TR_TICK_OK || num == -1)
        return rc;
    rc = tr_world_chest_create(sim, x, y, num);
    if (rc != TR_TICK_OK)
        return rc;
    *index = num;
    return TR_TICK_OK;
}

/* WorldGen.PlaceObject WorldGen.cs 36504-36521 (TileObject.CanPlace,
 * objectData.random = random, TileObject.Place, SquareTileFrame; the
 * sound is client only) and WorldGen.PlaceChest WorldGen.cs 41638-41651
 * (Boulders guard, CanPlace with direction 1, Place, Chest.CreateChest on
 * the object's top-left; notNearOtherChests is false from PlaceTile).
 * chest selects the PlaceChest form; *result is the PlaceObject bool or
 * the chest index. */
int tr_tile_object_place_world(tr_tick_sim_t *sim, int chest, int32_t x, int32_t y,
                               int32_t type, int32_t style, int32_t dir, int32_t random,
                               int32_t *result)
{
    tile_object_t o;
    int ok = 0;
    int placed = 0;
    int rc;

    *result = chest ? -1 : 0;
    if (chest) {
        int32_t t0 = t_in(sim, x, y + 1) ? (int32_t)sim->ck->world.tile_type[t_id(sim, x, y + 1)] : 0;
        int32_t t1 = t_in(sim, x + 1, y + 1)
            ? (int32_t)sim->ck->world.tile_type[t_id(sim, x + 1, y + 1)] : 0;
        if (tr_tile_sets_boulders(t0) || tr_tile_sets_boulders(t1))
            return TR_TICK_OK;
    }
    rc = can_place(sim, x, y, type, style, dir, 0, &o, &ok);
    if (rc != TR_TICK_OK || !ok)
        return rc;
    if (!chest)
        o.random = random;
    rc = place_object(sim, &o, &placed);
    if (rc != TR_TICK_OK)
        return rc;
    if (chest)
        return tr_world_chest_create_find(sim, o.x, o.y, result);
    if (placed) {
        rc = tr_tick_square_tile_frame(sim, x, y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    *result = 1;
    return TR_TICK_OK;
}

/* objectPreview state sync ----------------------------------------------- */

static const char k_int2d[] =
    "System.Int32[,], System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, PublicKeyToken=7cec85d7bea7798e";

static tr_ck_value_t *preview_ck_data(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    int32_t i;
    int32_t f;
    if (!sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[0];
    for (i = 0; i < sec->field_count; i++) {
        tr_ck_value_t *o;
        if (!sec->fields[i].name || strcmp(sec->fields[i].name, "Terraria.TileObject.objectPreview") != 0)
            continue;
        o = &sec->fields[i].value;
        if (o->kind != TR_CK_KIND_OBJECT)
            return NULL;
        for (f = 0; f < o->n; f++)
            if (o->u.object.names[f] && strcmp(o->u.object.names[f], "_data") == 0)
                return &o->u.object.fields[f];
    }
    return NULL;
}

static int preview_load(tr_tick_sim_t *sim)
{
    const tr_tick_tile_object_preview_data_t *w = &sim->world.tile_object_object_preview;
    tobj_pool_t *tpool = tobj_pool(sim);
    tr_ck_value_t *d;
    int32_t i;

    if (!tpool)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "tile object pool");
    if (tpool->preview_loaded)
        return TR_TICK_OK;
    memset(&tpool->preview, 0, sizeof(tpool->preview));
    memset(&tpool->placement_cache, 0, sizeof(tpool->placement_cache));
    tpool->preview.active = w->active;
    tpool->preview.type = w->type;
    tpool->preview.style = w->style;
    tpool->preview.alternate = w->alternate;
    tpool->preview.random = w->random;
    tpool->preview.size_x = w->size.x;
    tpool->preview.size_y = w->size.y;
    tpool->preview.coord_x = w->coordinates.x;
    tpool->preview.coord_y = w->coordinates.y;
    tpool->preview.start_x = w->object_start.x;
    tpool->preview.start_y = w->object_start.y;
    tpool->preview.percent_valid = w->percent_valid;
    d = preview_ck_data(sim);
    if (!d)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TileObject.objectPreview._data missing");
    if (d->kind == TR_CK_KIND_ARRAY) {
        if (d->u.seq.rank != 2 || d->n > PV_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED objectPreview._data rank %d n %d",
                                    (int)d->u.seq.rank, (int)d->n);
        tpool->preview.has_data = 1;
        tpool->preview.dsx = d->u.seq.lengths[0];
        tpool->preview.dsy = d->u.seq.lengths[1];
        for (i = 0; i < d->n; i++)
            tpool->preview.data[i] = d->u.seq.items[i].u.i32;
    } else if (d->kind != TR_CK_KIND_NULL) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "objectPreview._data kind %d", (int)d->kind);
    }
    tpool->preview_loaded = 1;
    memset(&tpool->random_cache, 0, sizeof(tpool->random_cache));
    return TR_TICK_OK;
}

static void preview_store(tr_tick_sim_t *sim)
{
    tr_tick_tile_object_preview_data_t *w = &sim->world.tile_object_object_preview;
    tr_ck_value_t *d = preview_ck_data(sim);
    tobj_pool_t *tpool = (tobj_pool_t *)sim->pool_ptr[TR_PF_POOL_TILE_OBJECT];
    int32_t i;

    if (!tpool)
        return;
    w->active = (uint8_t)(tpool->preview.active ? 1 : 0);
    w->type = (uint16_t)tpool->preview.type;
    w->style = (int16_t)tpool->preview.style;
    w->alternate = tpool->preview.alternate;
    w->random = tpool->preview.random;
    w->size.x = (int16_t)tpool->preview.size_x;
    w->size.y = (int16_t)tpool->preview.size_y;
    w->coordinates.x = (int16_t)tpool->preview.coord_x;
    w->coordinates.y = (int16_t)tpool->preview.coord_y;
    w->object_start.x = (int16_t)tpool->preview.start_x;
    w->object_start.y = (int16_t)tpool->preview.start_y;
    w->percent_valid = tpool->preview.percent_valid;
    w->data_size.x = (int16_t)tpool->preview.dsx;
    w->data_size.y = (int16_t)tpool->preview.dsy;
    if (!d || !tpool->preview.has_data)
        return;
    tpool->pv_lengths[0] = tpool->preview.dsx;
    tpool->pv_lengths[1] = tpool->preview.dsy;
    for (i = 0; i < tpool->preview.dsx * tpool->preview.dsy; i++) {
        memset(&tpool->pv_items[i], 0, sizeof(tpool->pv_items[i]));
        tpool->pv_items[i].kind = TR_CK_KIND_I32;
        tpool->pv_items[i].u.i32 = tpool->preview.data[i];
    }
    d->kind = TR_CK_KIND_ARRAY;
    d->u.seq.type_name = k_int2d;
    d->u.seq.type_len = (int32_t)(sizeof(k_int2d) - 1);
    d->u.seq.rank = 2;
    d->u.seq.lengths = tpool->pv_lengths;
    d->u.seq.items = tpool->pv_items;
    d->n = tpool->preview.dsx * tpool->preview.dsy;
}

int tr_player_update_placement_preview(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_item_t *it)
{
    /* Player.UpdatePlacementPreview Player.cs 36204-36214. */
    int32_t tile_to_create;
    int32_t preview_style;
    int32_t tx = sim->world.player_tile_target_x;
    int32_t ty = sim->world.player_tile_target_y;
    tile_object_t o;
    int ok;
    int rc;

    if (p->who_am_i != sim->world.my_player || p->item_animation != 0)
        return TR_TICK_OK;
    /* FigureOutWhatToPlace Player.cs 36216. */
    tile_to_create = it->create_tile;
    preview_style = it->place_style;
    if (tile_to_create == 215 && it->place_style == 0 && p->unlocked_biome_torches
        && p->builder_acc_status[11] == 0) {
        /* Player.cs 36222-36223. */
        rc = tr_player_biome_campfire_place_style(sim, p, &tile_to_create, &preview_style);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t_active(sim, tx, ty)) {
        int32_t tt = t_type(sim, tx, ty);
        if (tile_to_create == 23 && tt == 59)
            tile_to_create = 661;
        if (tile_to_create == 199 && tt == 59)
            tile_to_create = 662;
    }
    /* FigureOutWhatToPlace's ModifyFlexibleWandPlacementInfo (Player.cs
     * 32892): a false return skips the check (overrideCanPlace false).
     * CustomPlace Player.cs 36211. */
    {
        int block = 0;
        rc = tr_player_flexible_wand_place_info(sim, p, it, &tile_to_create, &preview_style,
                                                &block);
        if (rc != TR_TICK_OK)
            return rc;
        if (block)
            return TR_TICK_OK;
    }
    if (!tr_tod_custom_place(tile_to_create, preview_style))
        return TR_TICK_OK;
    rc = preview_load(sim);
    if (rc != TR_TICK_OK)
        return rc;
    rc = can_place(sim, tx, ty, tile_to_create, preview_style, p->direction, 1, &o, &ok);
    if (rc != TR_TICK_OK)
        return rc;
    preview_store(sim);
    return TR_TICK_OK;
}

size_t tr_player_object_preview_aux_text(tr_tick_sim_t *sim, char *out, size_t cap)
{
    /* Oracle 0134 aux "objectPreview": "<w>x<h>:" then each _data value in
     * row-major order followed by ",". A null _data prints 0x0. */
    const tr_ck_value_t *d = preview_ck_data(sim);
    int32_t w = 0;
    int32_t h = 0;
    int32_t i;
    size_t o;
    int n;

    if (d && d->kind == TR_CK_KIND_ARRAY && d->u.seq.rank == 2) {
        w = d->u.seq.lengths[0];
        h = d->u.seq.lengths[1];
    }
    n = snprintf(out, cap, "%dx%d:", (int)w, (int)h);
    if (n < 0 || (size_t)n >= cap)
        return 0;
    o = (size_t)n;
    for (i = 0; i < w * h; i++) {
        n = snprintf(out + o, cap - o, "%d,", (int)d->u.seq.items[i].u.i32);
        if (n < 0 || (size_t)n >= cap - o)
            return 0;
        o += (size_t)n;
    }
    return o;
}

int tr_player_object_preview_reset(tr_tick_sim_t *sim)
{
    /* TileObject.objectPreview.Reset (Player.Update, Player.cs:20327). */
    int rc = preview_load(sim);
    if (rc != TR_TICK_OK)
        return rc;
    pv_reset(&((tobj_pool_t *)sim->pool_ptr[TR_PF_POOL_TILE_OBJECT])->preview);
    preview_store(sim);
    return TR_TICK_OK;
}

/* Held items of TEItemFrame / TEWeaponsRack -------------------------------- */

static tr_ck_value_t *obj_field_named(tr_ck_value_t *o, const char *name)
{
    int32_t i;

    if (o && o->kind == TR_CK_KIND_NULLABLE)
        o = o->u.inner;
    if (!o || o->kind != TR_CK_KIND_OBJECT)
        return NULL;
    for (i = 0; i < o->n; i++)
        if (o->u.object.names[i] && strcmp(o->u.object.names[i], name) == 0)
            return &o->u.object.fields[i];
    return NULL;
}

/* TE.Find (ByPosition and type) and its 'item' field in both checkpoint
 * copies (ByPosition, ByID). Returns 1 found, 0 not. */
static int te_item_slots(tr_tick_sim_t *sim, int32_t x, int32_t y, int rack,
                         tr_ck_value_t *slots[2])
{
    tr_ck_value_t *bypos = section_field(sim, "TileEntity.ByPosition");
    tr_ck_value_t *byid = section_field(sim, "TileEntity.ByID");
    /* rack: 0 TEItemFrame, 1 TEWeaponsRack, 2 TEFoodPlatter. */
    int32_t want = rack == 2 ? sim->world.tile_entities_te_food_platter_my_entity_id
                   : rack ? sim->world.tile_entities_te_weapons_rack_my_entity_id
                          : sim->world.tile_entities_te_item_frame_my_entity_id;
    int32_t k;

    slots[0] = slots[1] = NULL;
    if (!bypos || bypos->kind != TR_CK_KIND_DICT)
        return 0;
    for (k = 0; k < bypos->n; k++) {
        tr_ck_value_t *key = &bypos->u.dict.keys[k];
        tr_ck_value_t *te = &bypos->u.dict.vals[k];
        tr_ck_value_t *tv;
        tr_ck_value_t *iv;
        int32_t q;

        if (key->kind != TR_CK_KIND_POINT16 || key->u.point16.x != x || key->u.point16.y != y)
            continue;
        tv = obj_field_named(te, "type");
        if (!tv || (tv->kind == TR_CK_KIND_U8 ? (int32_t)tv->u8v : tv->u.i32) != want)
            return 0;
        slots[0] = obj_field_named(te, "item");
        iv = obj_field_named(te, "ID");
        if (byid && byid->kind == TR_CK_KIND_DICT && iv)
            for (q = 0; q < byid->n; q++)
                if (byid->u.dict.keys[q].kind == TR_CK_KIND_I32
                    && byid->u.dict.keys[q].u.i32 == iv->u.i32)
                    slots[1] = obj_field_named(&byid->u.dict.vals[q], "item");
        return slots[0] != NULL;
    }
    return 0;
}

static tr_ck_value_t *item_obj(tr_ck_value_t *v)
{
    return (v && v->kind == TR_CK_KIND_NULLABLE) ? v->u.inner : v;
}

static int te_load_item(tr_tick_sim_t *sim, tr_ck_value_t *slots[2], tr_tick_item_t *it)
{
    return tr_tick_sim_load_item_object(sim, item_obj(slots[0]), it);
}

static int te_store_item(tr_tick_sim_t *sim, tr_ck_value_t *slots[2], const tr_tick_item_t *it)
{
    int k;

    for (k = 0; k < 2; k++)
        if (slots[k])
            TR_TRY(tr_tick_sim_store_item_object(sim, it, item_obj(slots[k])));
    tr_tick_collections_touch(sim->ck, "TileEntity.ByID");
    tr_tick_collections_touch(sim->ck, "TileEntity.ByPosition");
    return TR_TICK_OK;
}

static int te_drop_item(tr_tick_sim_t *sim, int32_t x, int32_t y, tr_ck_value_t *slots[2],
                        int32_t size)
{
    /* TEItemFrame.DropItem TEItemFrame.cs 108-114 / TEWeaponsRack.DropItem
     * TEWeaponsRack.cs 155-161: Item.NewItem(Position * 16, 32, 32, item)
     * (NewItem_Inner with itemToClone, Item.cs 50475: the clone overload
     * skips the spawn cache and Prefix, Item.cs 50513), then
     * item = new Item(). TEFoodPlatter.DropItem
     * GameContent/Tile_Entities/TEFoodPlatter.cs 108-114 drops into 16 x 16. */
    tr_tick_item_t held;
    tr_tick_item_t empty;
    int32_t slot = -1;

    TR_TRY(te_load_item(sim, slots, &held));
    if (sim->world.net_mode != 1 && held.type > 0)
        TR_TRY(tr_item_new_item_clone(sim, x * 16, y * 16, size, size, &held, &slot));
    tr_item_construct_new(&empty);
    return te_store_item(sim, slots, &empty);
}

static void te_origin(const tr_tick_sim_t *sim, int rack, int32_t *x, int32_t *y)
{
    int32_t fx = t_in(sim, *x, *y) ? sim->ck->world.state[t_id(sim, *x, *y)].frame_x : 0;
    int32_t fy = t_in(sim, *x, *y) ? sim->ck->world.state[t_id(sim, *x, *y)].frame_y : 0;

    if (rack == 2)
        return;
    if (rack) {
        *x -= fx % 54 / 18;
        *y -= fy % 54 / 18;
    } else {
        *x -= fx % 36 / 18;
        *y -= fy % 36 / 18;
    }
}

int tr_player_te_kill_tile_drop(tr_tick_sim_t *sim, int32_t i, int32_t j, int *handled)
{
    /* WorldGen.KillTile 46341-46363 (fail or not): an item frame / weapons
     * rack holding an item drops it, Main.LocalPlayer
     * .InterruptItemUsageIfOverTile (Player.cs 3191-3196: Main.blockMouse
     * when the cursor tile is that type), and KillTile returns. */
    int32_t type;
    int32_t x = i;
    int32_t y = j;
    tr_ck_value_t *slots[2];
    tr_tick_item_t held;
    int rack;

    *handled = 0;
    if (!t_active(sim, i, j))
        return TR_TICK_OK;
    type = t_type(sim, i, j);
    if (type != 395 && type != 471 && type != 520)
        return TR_TICK_OK;
    rack = type == 520 ? 2 : type == 471;
    te_origin(sim, rack, &x, &y);
    if (!te_item_slots(sim, x, y, rack, slots))
        return TR_TICK_OK;
    TR_TRY(te_load_item(sim, slots, &held));
    if (held.stack <= 0)
        return TR_TICK_OK;
    TR_TRY(te_drop_item(sim, x, y, slots, rack == 2 ? 16 : 32));
    if (sim->world.net_mode != 2) {
        int32_t tx = sim->world.player_tile_target_x;
        int32_t ty = sim->world.player_tile_target_y;
        if (t_active(sim, tx, ty) && t_type(sim, tx, ty) == type)
            sim->world.block_mouse = 1;
    }
    *handled = 1;
    return TR_TICK_OK;
}

static int fits_weapon_frame(const tr_tick_item_t *it)
{
    /* TEWeaponsRack.FitsWeaponFrame TEWeaponsRack.cs 216-225. */
    if (it->type > 0 && it->stack > 0
        && (it->fishing_pole > 0 || tr_item_sets_can_be_placed_on_weapon_racks(it->type)))
        return 1;
    if (it->damage > 0 && it->use_style != 0)
        return it->stack > 0;
    return 0;
}

int tr_player_te_holder_interaction(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                                    int32_t click_x, int32_t click_y)
{
    /* TEItemFrame.OnPlayerInteraction TEItemFrame.cs 146-170 and
     * TEWeaponsRack.OnPlayerInteraction TEWeaponsRack.cs 194-214, with
     * TEItemFrame.PlaceItemInFrame TEItemFrame.cs 175-218,
     * TEItemFrame.TryPlacing TEItemFrame.cs 116-145,
     * TEWeaponsRack.PlaceItemInFrame TEWeaponsRack.cs 227-266 and
     * TEWeaponsRack.TryPlacing TEWeaponsRack.cs 163-192.
     * GamepadEnableGrappleCooldown (Player.cs 20130-20133) sets
     * _quickGrappleCooldown on every path; NetMessage is netMode 1. */
    int rack = type == 471;
    int32_t sel = p->selected_item;
    tr_tick_item_t *it;
    int32_t x = click_x;
    int32_t y = click_y;
    tr_ck_value_t *slots[2];
    tr_tick_item_t held;
    tr_tick_item_t dest;
    tr_ck_value_t *inv_obj;
    int fits;
    int handled;

    if (sel < 0 || sel >= 59)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "selectedItem %d", (int)sel);
    it = &p->inventory[sel];
    fits = rack ? fits_weapon_frame(it) : it->stack > 0;
    if (!fits || it->favorited) {
        te_origin(sim, rack, &x, &y);
        if (te_item_slots(sim, x, y, rack, slots)) {
            TR_TRY(te_load_item(sim, slots, &held));
            if (held.stack > 0) {
                p->quick_grapple_cooldown = 3; /* GamepadEnableGrappleCooldown */
                /* WorldGen.KillTile(num, num2, fail: true): the drop branch. */
                TR_TRY(tr_player_te_kill_tile_drop(sim, x, y, &handled));
                if (!handled)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "TE held item drop not taken at %d,%d", (int)x, (int)y);
            }
        }
        return TR_TICK_OK;
    }
    p->quick_grapple_cooldown = 3; /* GamepadEnableGrappleCooldown */
    /* PlaceItemInFrame. */
    if (p->item_time != 0)
        return TR_TICK_OK;
    te_origin(sim, rack, &x, &y);
    if (!te_item_slots(sim, x, y, rack, slots))
        return TR_TICK_OK;
    TR_TRY(te_load_item(sim, slots, &held));
    if (held.stack > 0) {
        TR_TRY(tr_player_te_kill_tile_drop(sim, x, y, &handled));
    }
    /* TryPlacing (TEItemFrame.cs 117-141): RangeFrame, then Find; with the
     * TE gone the held item goes back as a drop through the Item.NewItem
     * clone overload and nothing is stored. */
    TR_TRY(tr_tick_range_frame(sim, x, y, x + (rack ? 3 : 2), y + (rack ? 3 : 2)));
    if (te_item_slots(sim, x, y, rack, slots)) {
        TR_TRY(te_load_item(sim, slots, &held));
        if (held.stack > 0)
            TR_TRY(te_drop_item(sim, x, y, slots, rack == 2 ? 16 : 32));
        /* ItemLoader.TransferWithLimit(item, 1) (ItemLoader.cs 1630-1640). */
        dest = *it;
        if (it->stack <= 1) {
            tr_item_construct_new(it);
        } else {
            it->stack -= 1;
            dest.stack = 1;
        }
        TR_TRY(te_store_item(sim, slots, &dest));
        inv_obj = tr_tick_sim_player_inventory_item(sim, p->who_am_i, sel);
        if (inv_obj)
            TR_TRY(tr_tick_sim_store_item_object(sim, it, inv_obj));
    } else {
        /* Find == -1: Item.NewItem(source, new Rectangle(x * 16, y * 16,
         * 16, 16), item), then return (TEItemFrame.cs:128). */
        int32_t drop_slot = 0;
        TR_TRY(tr_item_new_item_clone(sim, x * 16, y * 16, 16, 16, it,
                                      &drop_slot));
    }
    /* if (player.selectedItem == 58) Main.mouseItem =
     * player.inventory[player.selectedItem].Clone() (TEItemFrame.cs:204):
     * the clone keeps the post-drop slot, before PlayDroppedItemAnimation
     * empties it. */
    if (sel == 58)
        sim->world.mouse_item = p->inventory[58];
    p->release_use_item = 0;
    p->mouse_interface = 1;
    /* Player.PlayDroppedItemAnimation(20) Player.cs 3663-3673. */
    p->non_torch = p->selected_item;
    tr_item_construct_new(&p->inventory[58]);
    inv_obj = tr_tick_sim_player_inventory_item(sim, p->who_am_i, 58);
    if (inv_obj)
        TR_TRY(tr_tick_sim_store_item_object(sim, &p->inventory[58], inv_obj));
    p->selected_item = 58;
    p->just_dropped_an_item = 1;
    p->item_animation = 20;
    p->item_animation_max = 20;
    p->item_time = 20;
    p->item_time_max = 20;
    TR_TRY(tr_player_drop_interrupt_animations(sim, p));
    TR_TRY(tr_tick_range_frame(sim, x, y, x + (rack ? 3 : 2), y + (rack ? 3 : 2)));
    return tr_recipe_find_recipes(sim, p);
}

static int16_t t_frame_x(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return sim->ck->world.state[t_id(sim, x, y)].frame_x;
}

static int16_t t_frame_y(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return sim->ck->world.state[t_id(sim, x, y)].frame_y;
}

static int item_air(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    /* Item.SetDefaults() Item.cs 48322-48334. */
    TR_TRY(tr_item_set_defaults_in_place(it, 0));
    it->player_index_the_item_is_reserved_for =
        (sim->world.net_mode == 1 || sim->world.net_mode == 2) ? 255 : sim->world.my_player;
    return TR_TICK_OK;
}

static int item_fits_weapon_rack(const tr_tick_item_t *it)
{
    /* Player.ItemFitsWeaponRack Player.cs 44462-44476. */
    int flag = it->fishing_pole > 0;
    if (it->net_id == 905 || it->net_id == 1326 || it->net_id == 5335)
        flag = 1;
    if ((it->damage > 0 || flag) && it->use_style != 0)
        return it->stack > 0;
    return 0;
}

static int place_weapon(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x, int32_t y)
{
    /* Player.PlaceWeapon Player.cs 44478-44553. NetMessage is netMode 1. */
    int32_t frame_y;
    int32_t num2;
    int32_t num3 = 0;
    int flag = 0;
    int32_t num5 = 5000;
    int32_t num6 = 10000;
    int32_t sel = p->selected_item;
    tr_tick_item_t *it;
    size_t id;

    if (!t_active(sim, x, y) || t_type(sim, x, y) != 334)
        return TR_TICK_OK;
    frame_y = t_frame_y(sim, x, y) / 18;
    while (1 > frame_y) {
        y++;
        if (!t_in(sim, x, y))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED PlaceWeapon row off the map Player.cs:44485");
        frame_y = t_frame_y(sim, x, y) / 18;
    }
    while (1 < frame_y) {
        y--;
        if (!t_in(sim, x, y))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED PlaceWeapon row off the map Player.cs:44491");
        frame_y = t_frame_y(sim, x, y) / 18;
    }
    num2 = t_frame_x(sim, x, y);
    while (num2 >= 5000) {
        num2 -= 5000;
        num3++;
    }
    if (num3 != 0)
        num2 = (num3 - 1) * 18;
    if (num2 >= 54) {
        num2 -= 54;
        flag = 1;
    }
    x -= num2 / 18;
    if (!t_in(sim, x, y) || !t_in(sim, x + 1, y))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlaceWeapon column off the map Player.cs:44513");
    TR_TRY(tr_tick_kill_tile_fail(sim, x, y));
    sim->world.block_mouse = 1;
    if (flag) {
        num5 = 20000;
        num6 = 25000;
    }
    if (sel < 0 || sel >= 59)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "selectedItem %d", (int)sel);
    it = &p->inventory[sel];
    id = t_id(sim, x, y);
    sim->ck->world.state[id].frame_x = (int16_t)(it->net_id + num5 + 100);
    tr_tick_mark_tile_dirty(sim->ck, x, y);
    id = t_id(sim, x + 1, y);
    sim->ck->world.state[id].frame_x = (int16_t)(it->prefix + num6);
    tr_tick_mark_tile_dirty(sim->ck, x + 1, y);
    it->stack--;
    if (it->stack <= 0) {
        TR_TRY(item_air(sim, it));
        TR_TRY(item_air(sim, &sim->world.mouse_item));
    }
    /* Player.cs:44546. */
    if (sel == 58)
        sim->world.mouse_item = *it;
    p->release_use_item = 0;
    p->mouse_interface = 1;
    return TR_TICK_OK;
}

int tr_player_weapon_rack_use(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t my_x,
                              int32_t my_y)
{
    /* Player.TileInteractionsUse tile 334 Player.cs 26232-26275. */
    int32_t sel = p->selected_item;
    int32_t num24 = my_y;
    int32_t frame_x;
    int32_t num25;
    int32_t num26 = 0;

    if (sel < 0 || sel >= 59)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "selectedItem %d", (int)sel);
    if (item_fits_weapon_rack(&p->inventory[sel])) {
        p->quick_grapple_cooldown = 3; /* GamepadEnableGrappleCooldown */
        return place_weapon(sim, p, my_x, my_y);
    }
    if (t_frame_y(sim, my_x, my_y) == 0)
        num24++;
    if (t_frame_y(sim, my_x, my_y) == 36)
        num24--;
    if (!t_in(sim, my_x, num24) || !t_in(sim, my_x - 2, num24))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED weapon rack take off the map Player.cs:26247");
    frame_x = t_frame_x(sim, my_x, num24);
    num25 = frame_x;
    while (num25 >= 5000) {
        num25 -= 5000;
        num26++;
    }
    if (num26 != 0)
        num25 = (num26 - 1) * 18;
    num25 %= 54;
    if (num25 == 18)
        frame_x = t_frame_x(sim, my_x - 1, num24);
    if (num25 == 36)
        frame_x = t_frame_x(sim, my_x - 2, num24);
    if (frame_x >= 5000) {
        p->quick_grapple_cooldown = 3; /* GamepadEnableGrappleCooldown */
        TR_TRY(tr_tick_kill_tile_fail(sim, my_x, num24));
    }
    return TR_TICK_OK;
}

/* TEFoodPlatter.OnPlayerInteraction GameContent/Tile_Entities/TEFoodPlatter.cs 148-164
 * TEFoodPlatter.FitsFoodPlatter GameContent/Tile_Entities/TEFoodPlatter.cs 166-172
 * TEFoodPlatter.PlaceItemInFrame GameContent/Tile_Entities/TEFoodPlatter.cs 174-210
 * TEFoodPlatter.TryPlacing GameContent/Tile_Entities/TEFoodPlatter.cs 116-146 */
int tr_player_te_food_platter_interaction(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                          int32_t x, int32_t y)
{
    int32_t sel = p->selected_item;
    tr_tick_item_t *it;
    tr_ck_value_t *slots[2];
    tr_tick_item_t held;
    tr_tick_item_t dest;
    tr_ck_value_t *inv_obj;
    int handled;

    if (sel < 0 || sel >= 59)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "selectedItem %d", (int)sel);
    it = &p->inventory[sel];
    if (!(it->stack > 0 && tr_item_sets_is_food(it->type)) || it->favorited) {
        if (te_item_slots(sim, x, y, 2, slots)) {
            TR_TRY(te_load_item(sim, slots, &held));
            if (held.stack > 0) {
                p->quick_grapple_cooldown = 3; /* GamepadEnableGrappleCooldown */
                /* WorldGen.KillTile(clickX, clickY, fail: true): the drop branch. */
                TR_TRY(tr_player_te_kill_tile_drop(sim, x, y, &handled));
                if (!handled)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "platter drop not taken at %d,%d", (int)x, (int)y);
            }
        }
        return TR_TICK_OK;
    }
    p->quick_grapple_cooldown = 3; /* GamepadEnableGrappleCooldown */
    /* PlaceItemInFrame. */
    if (p->item_time == 0 && te_item_slots(sim, x, y, 2, slots)) {
        TR_TRY(te_load_item(sim, slots, &held));
        if (held.stack > 0)
            TR_TRY(tr_player_te_kill_tile_drop(sim, x, y, &handled));
        /* TryPlacing (TEFoodPlatter.cs 116-146): RangeFrame, then Find; with
         * the TE gone the held item goes back as a drop through the
         * Item.NewItem clone overload and nothing is stored. */
        TR_TRY(tr_tick_range_frame(sim, x, y, x + 1, y + 1));
        if (te_item_slots(sim, x, y, 2, slots)) {
            TR_TRY(te_load_item(sim, slots, &held));
            if (held.stack > 0)
                TR_TRY(te_drop_item(sim, x, y, slots, 16));
            /* ItemLoader.TransferWithLimit(item, 1)
             * ModLoader/ItemLoader.cs 1630-1640. */
            dest = *it;
            if (it->stack <= 1) {
                /* source.TurnToAir() (Item.cs 50735-50753, fullReset false). */
                it->type = 0;
                it->stack = 0;
                it->prefix = 0;
                it->net_id = 0;
                it->dye = 0;
                it->shoot = 0;
                it->mount_type = -1;
                it->active = 0;
            } else {
                it->stack -= 1;
                dest.stack = 1;
            }
            TR_TRY(te_store_item(sim, slots, &dest));
            inv_obj = tr_tick_sim_player_inventory_item(sim, p->who_am_i, sel);
            if (inv_obj)
                TR_TRY(tr_tick_sim_store_item_object(sim, it, inv_obj));
        } else {
            /* Find == -1: Item.NewItem(source, new Rectangle(x * 16, y * 16,
             * 16, 16), item), then return (TEFoodPlatter.cs:128-131). */
            int32_t drop_slot = 0;
            TR_TRY(tr_item_new_item_clone(sim, x * 16, y * 16, 16, 16, it,
                                          &drop_slot));
        }
        /* if (player.selectedItem == 58) Main.mouseItem =
         * player.inventory[player.selectedItem].Clone()
         * (TEFoodPlatter.cs:203-204): the clone keeps the post-drop slot,
         * before PlayDroppedItemAnimation empties it. */
        if (sel == 58)
            sim->world.mouse_item = p->inventory[58];
        p->release_use_item = 0;
        p->mouse_interface = 1;
        TR_TRY(tr_tick_range_frame(sim, x, y, x + 1, y + 1));
    }
    return tr_recipe_find_recipes(sim, p);
}

void tr_player_tile_object_sim_reset(tr_tick_sim_t *sim)
{
    /* Per-load state (tr_player_sim_reset): the preview, placement and
     * random caches, the doll pool and the tile-entity backing arrays belong
     * to the previous load. The block stays with the sim. */
    if (sim && sim->pool_ptr[TR_PF_POOL_TILE_OBJECT])
        memset(sim->pool_ptr[TR_PF_POOL_TILE_OBJECT], 0, sizeof(tobj_pool_t));
    if (sim && sim->pool_ptr[TR_PF_POOL_DOLLS])
        memset(sim->pool_ptr[TR_PF_POOL_DOLLS], 0, sizeof(doll_pool_t));
}
