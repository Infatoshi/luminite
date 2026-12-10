/* Player.PlaceThing tile and wall arm.
 * Oracle: Player.cs PlaceThing 32716, PlaceThing_Tiles 32830,
 * PlaceThing_Walls 32734, PlaceThing_Tiles_PlaceIt 33131,
 * PlaceThing_Tiles_BlockPlacementForAssortedThings 33875,
 * paint tools 34432-34529, LockChest 34255, TryPainting 34546.
 * WorldGen.PlaceTile 42857 via tr_tick_place_tile_result.
 * Dedicated-server netMode 0: NetMessage and SoundEngine are culled.
 */

#include "terraria/player/player.h"

#include "terraria/npc/combat.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_worldgen.h"
#include "terraria/world.h"
#include "terraria/world/tile_drops.h"
#include "terraria/world/wiring.h"

#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_TILE_DIRT = 0,
    TR_TILE_TORCH = 4,
    TR_TILE_TABLE_CAP = 699,
    TR_STATE_WALL_COLOR_SHIFT = 8,
    TR_PLACE_PAINT_EFFECT = 29792u,
    TR_PLACE_FLOWER_STYLE = 33742u
};

#define TR_PLACE_WALL_COLOR_MASK UINT32_C(0x00001f00)

static int zone_bit(tr_tick_bits_byte_t b, int bit)
{
    return (b.value & (uint8_t)(1u << bit)) != 0;
}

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

static uint8_t tile_color(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return (uint8_t)((sim->ck->world.state[tile_id(sim, x, y)].bits
                      >> TR_STATE_TILE_COLOR_SHIFT) & 0x1fu);
}

static uint8_t wall_color(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return (uint8_t)((sim->ck->world.state[tile_id(sim, x, y)].bits
                      >> TR_STATE_WALL_COLOR_SHIFT) & 0x1fu);
}

static void set_tile_color(tr_tick_sim_t *sim, int32_t x, int32_t y, uint8_t c)
{
    size_t id;
    uint32_t bits;

    if (!tile_in(sim, x, y))
        return;
    id = tile_id(sim, x, y);
    bits = sim->ck->world.state[id].bits;
    bits &= ~TR_STATE_TILE_COLOR_MASK;
    bits |= ((uint32_t)(c & 0x1fu) << TR_STATE_TILE_COLOR_SHIFT);
    sim->ck->world.state[id].bits = bits;
    tr_tick_mark_tile_dirty(sim->ck, x, y);
}

static void set_wall_color(tr_tick_sim_t *sim, int32_t x, int32_t y, uint8_t c)
{
    size_t id;
    uint32_t bits;

    if (!tile_in(sim, x, y))
        return;
    id = tile_id(sim, x, y);
    bits = sim->ck->world.state[id].bits;
    bits &= ~TR_PLACE_WALL_COLOR_MASK;
    bits |= ((uint32_t)(c & 0x1fu) << TR_STATE_WALL_COLOR_SHIFT);
    sim->ck->world.state[id].bits = bits;
    tr_tick_mark_tile_dirty(sim->ck, x, y);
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
    if (sim->world.tile_rope[type] || tr_tile_sets_main_tile_rope(type))
        return 1;
    return 0;
}

static int type_frame_important(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= TR_TILE_TABLE_CAP)
        return 0;
    return sim->world.tile_frame_important[type] ? 1 : 0;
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

static int solid_tile_no_attach(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t t;

    /* WorldGen.SolidTileNoAttach WorldGen.cs 52146. OOB try/catch is false. */
    if (!tile_in(sim, x, y))
        return 0;
    if (!tile_nactive(sim, x, y))
        return 0;
    t = (int32_t)tile_type(sim, x, y);
    if (!type_solid(sim, t) || type_no_attach(sim, t))
        return 0;
    if (tile_slope(sim, x, y) != 0 || tile_half(sim, x, y))
        return 0;
    return 1;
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

static int is_fit_flower(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                         int32_t type)
{
    int32_t t;

    /* WorldGen.IsFitToPlaceFlowerIn WorldGen.cs 41945. */
    if (y < 1 || y > sim->world.max_tiles_y - 1)
        return 0;
    if (!tile_in(sim, x, y + 1) || !tile_active(sim, x, y + 1)
        || tile_slope(sim, x, y + 1) != 0 || tile_half(sim, x, y + 1))
        return 0;
    t = (int32_t)tile_type(sim, x, y + 1);
    if ((t == 2 || t == 78 || t == 380 || t == 477 || t == 579) && type == 3)
        return 1;
    if ((t == 23 || t == 661) && type == 24)
        return 1;
    if ((t == 109 || t == 492) && type == 110)
        return 1;
    if ((t == 199 || t == 662) && type == 201)
        return 1;
    if (t == 633)
        return type == 637 ? 1 : 0;
    return 0;
}

static int using_biome_torches(const tr_tick_player_t *p)
{
    /* Player.UsingBiomeTorches Player.cs 2760. */
    if (!p->unlocked_biome_torches)
        return 0;
    return p->builder_acc_status[11] == 0 ? 1 : 0;
}

static int biome_torch_place_style(const tr_tick_sim_t *sim,
                                   const tr_tick_player_t *p, int32_t *type,
                                   int32_t *style)
{
    int32_t underworld;

    /* Player.BiomeTorchPlaceStyle Player.cs 33199. SceneEffect default -1. */
    (void)type;
    if (!using_biome_torches(p) || *style != 0)
        return TR_TICK_OK;
    underworld = sim->world.max_tiles_y - 200;
    if (zone_bit(p->zone5, 0))
        *style = 23;
    else if (zone_bit(p->zone4, 5))
        *style = 21;
    else if (zone_bit(p->zone1, 0))
        *style = 13;
    else if (p->position.y > (float)(underworld * 16))
        *style = 7;
    else if (zone_bit(p->zone1, 2))
        *style = 20;
    else if (zone_bit(p->zone1, 1))
        *style = 18;
    else if (zone_bit(p->zone1, 6))
        *style = 19;
    else if (zone_bit(p->zone1, 5))
        *style = 9;
    else if (zone_bit(p->zone2, 6))
        *style = 22;
    else if (zone_bit(p->zone1, 4))
        *style = 21;
    else if ((zone_bit(p->zone2, 5)
              && (double)p->position.y < sim->world.world_surface * 16.0)
             || zone_bit(p->zone2, 7))
        *style = 16;
    else if (zone_bit(p->zone2, 5) && sim->world.remix_world)
        *style = 16;
    return TR_TICK_OK;
}




int tr_player_biome_campfire_place_style(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                         int32_t *type, int32_t *style)
{
    /* Player.BiomeCampfirePlaceStyle Player.cs 33282-33319. Zone bits as in
     * biome_torch_place_style; CurrentSceneEffect.biomeCampfireItemType is
     * -1 with no mods. */
    int32_t underworld;

    (void)type;
    if (!using_biome_torches(p) || *style != 0)
        return TR_TICK_OK;
    underworld = sim->world.max_tiles_y - 200;
    if (zone_bit(p->zone5, 0))
        *style = 15;
    else if (zone_bit(p->zone4, 5))
        *style = 13;
    else if (zone_bit(p->zone1, 0))
        *style = 7;
    else if (p->position.y > (float)(underworld * 16))
        *style = 2;
    else if (zone_bit(p->zone1, 2))
        *style = 12;
    else if (zone_bit(p->zone1, 1))
        *style = 10;
    else if (zone_bit(p->zone1, 6))
        *style = 11;
    else if (zone_bit(p->zone1, 5))
        *style = 3;
    else if (zone_bit(p->zone2, 6))
        *style = 14;
    else if (zone_bit(p->zone1, 4))
        *style = 13;
    else if ((zone_bit(p->zone2, 5)
              && (double)p->position.y < sim->world.world_surface * 16.0)
             || zone_bit(p->zone2, 7))
        *style = 8;
    else if (zone_bit(p->zone2, 5) && sim->world.remix_world)
        *style = 8;
    return TR_TICK_OK;
}

static void paint_color(int32_t c, uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a)
{
    /* WorldGen.paintColor WorldGen.cs 29650-29757. */
    static const uint8_t k[13][3] = {
        { 255, 255, 255 }, { 255, 0, 0 }, { 255, 127, 0 }, { 255, 255, 0 }, { 127, 255, 0 },
        { 0, 255, 0 }, { 0, 255, 127 }, { 0, 255, 255 }, { 0, 127, 255 }, { 0, 0, 255 },
        { 127, 0, 255 }, { 255, 0, 255 }, { 255, 0, 127 }
    };
    *a = 255;
    if (c >= 1 && c <= 24) {
        int32_t m = c > 12 ? c - 12 : c;
        *r = k[m][0];
        *g = k[m][1];
        *b = k[m][2];
        return;
    }
    switch (c) {
    case 25: *r = 75; *g = 75; *b = 75; return;
    case 27: *r = 175; *g = 175; *b = 175; return;
    case 28: *r = 255; *g = 178; *b = 125; return;
    case 29: *r = 25; *g = 25; *b = 25; return;
    case 30: *r = 200; *g = 200; *b = 200; *a = 150; return;
    default: *r = 255; *g = 255; *b = 255; return;
    }
}

static int paint_effect(tr_tick_sim_t *sim, int32_t x, int32_t y, uint8_t color, uint8_t old)
{
    /* WorldGen.paintEffect WorldGen.cs 29792-29807 (genRand). */
    int i;
    int rc;
    uint8_t r, g, b, a;

    paint_color(color == 0 ? old : color, &r, &g, &b, &a);
    for (i = 0; i < 10; i++) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, (float)(x * 16), (float)(y * 16), 16, 16, 143, 0.0f, 0.0f, 50,
                             r, g, b, a, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->gen_rand, 2, TR_PLACE_PAINT_EFFECT) == 0) {
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_scale_mul(sim, ds, 1.2f));
        } else {
            TR_TRY(tr_npc_dust_scale_mul(sim, ds, 0.5f));
        }
    }
    return TR_TICK_OK;
}

static int paint_tile(tr_tick_sim_t *sim, int32_t x, int32_t y, uint8_t color,
                      int *ok)
{
    uint8_t old;
    int rc;

    /* WorldGen.paintTile WorldGen.cs 29830. NetMessage culled. */
    *ok = 0;
    if (!tile_in(sim, x, y) || !tile_active(sim, x, y))
        return TR_TICK_OK;
    old = tile_color(sim, x, y);
    if (old == color)
        return TR_TICK_OK;
    rc = paint_effect(sim, x, y, color, old);
    if (rc != TR_TICK_OK)
        return rc;
    set_tile_color(sim, x, y, color);
    *ok = 1;
    return TR_TICK_OK;
}

static int paint_wall(tr_tick_sim_t *sim, int32_t x, int32_t y, uint8_t color,
                      int *ok)
{
    uint8_t old;
    int rc;

    /* WorldGen.paintWall WorldGen.cs 29922. */
    *ok = 0;
    if (!tile_in(sim, x, y) || tile_wall(sim, x, y) == 0)
        return TR_TICK_OK;
    old = wall_color(sim, x, y);
    if (old == color)
        return TR_TICK_OK;
    set_wall_color(sim, x, y, color);
    rc = paint_effect(sim, x, y, color, old);
    if (rc != TR_TICK_OK)
        return rc;
    *ok = 1;
    return TR_TICK_OK;
}

/* WorldGen._coatingColors backing storage, per sim (tr_tick_sim_pool id 47). */
enum { TR_PF_POOL_COATING = 47 };
typedef struct {
    tr_ck_value_t items[2];
} coating_pool_t;

static int set_coating_colors(tr_tick_sim_t *sim, const uint8_t old[2][3], int nold)
{
    /* WorldGen._coatingColors is a static List<Color> the checkpoint keeps
     * (WorldGen.coatingColors WorldGen.cs 29785-29798): Clear, then the
     * tile's coatings, colors from WorldGen.coatingColor WorldGen.cs 29773-29783. */
    tr_ck_field_t *f = NULL;
    tr_ck_value_t *list;
    coating_pool_t *cp = (coating_pool_t *)tr_tick_sim_pool(sim, TR_PF_POOL_COATING,
                                                           sizeof(coating_pool_t));
    int k;

    if (!cp)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "coating colors pool");

    for (k = 0; k < TR_TICK_BIN_SECTION_COUNT && !f; k++)
        f = tr_ck_section_field_fast(&sim->ck->bin_section[k], "WorldGen._coatingColors");
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "WorldGen._coatingColors missing");
    list = &f->value;
    if (list->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "WorldGen._coatingColors kind %d",
                                (int)list->kind);
    for (k = 0; k < nold; k++) {
        memset(&cp->items[k], 0, sizeof(cp->items[k]));
        cp->items[k].kind = TR_CK_KIND_COLOR;
        cp->items[k].u.color.r = old[k][0];
        cp->items[k].u.color.g = old[k][1];
        cp->items[k].u.color.b = old[k][2];
        cp->items[k].u.color.a = 255;
    }
    list->n = nold;
    list->u.seq.items = nold > 0 ? cp->items : NULL;
    sim->world.world_gen_coating_colors = nold;
    return TR_TICK_OK;
}

static int coat_effect(tr_tick_sim_t *sim, int32_t x, int32_t y, uint8_t id,
                       const uint8_t old[2][3], int nold)
{
    /* WorldGen.paintCoatEffect WorldGen.cs 29811-29828; coatingColor 29764
     * (1: 235,170,255; 2: 180,245,255; else Transparent). */
    int i;
    int rc;

    for (i = 0; i < 10; i++) {
        int32_t ds = 6000;
        uint8_t r = 0, g = 0, b = 0, a = 0;
        if (id == 1) {
            r = 235; g = 170; b = 255; a = 255;
        } else if (id == 2) {
            r = 180; g = 245; b = 255; a = 255;
        }
        if (id == 0 && nold > 0) {
            int32_t k = tr_rng_next_max(&sim->main_rand, nold, 29816u);
            r = old[k][0]; g = old[k][1]; b = old[k][2]; a = 255;
        }
        rc = tr_npc_dust_new(sim, (float)(x * 16), (float)(y * 16), 16, 16, 143, 0.0f, 0.0f, 50,
                             r, g, b, a, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->gen_rand, 2, TR_PLACE_PAINT_EFFECT) == 0) {
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_scale_mul(sim, ds, 1.2f));
        } else {
            TR_TRY(tr_npc_dust_scale_mul(sim, ds, 0.5f));
        }
    }
    return TR_TICK_OK;
}

static int coat_tile_or_wall(tr_tick_sim_t *sim, int32_t x, int32_t y, uint8_t id,
                             int wall, int *ok)
{
    /* WorldGen.paintCoatTile / paintCoatWall WorldGen.cs 29849-29921;
     * coatingColors 29777-29790. */
    uint8_t *vis;
    uint8_t fb = wall ? TR_VIS_WALL_FULLBRIGHT : TR_VIS_TILE_FULLBRIGHT;
    uint8_t inv = wall ? TR_VIS_WALL_INVISIBLE : TR_VIS_TILE_INVISIBLE;
    uint8_t old[2][3];
    int nold = 0;
    int reframe = 0;
    int rc;

    *ok = 0;
    if (!tile_in(sim, x, y))
        return TR_TICK_OK;
    if (wall ? tile_wall(sim, x, y) == 0 : !tile_active(sim, x, y))
        return TR_TICK_OK;
    vis = &sim->ck->world.visibility[tile_id(sim, x, y)];
    if (*vis & fb) {
        old[nold][0] = 235; old[nold][1] = 170; old[nold][2] = 255;
        nold++;
    }
    if (*vis & inv) {
        old[nold][0] = 180; old[nold][1] = 245; old[nold][2] = 255;
        nold++;
    }
    rc = set_coating_colors(sim, (const uint8_t (*)[3])old, nold);
    if (rc != TR_TICK_OK)
        return rc;
    switch (id) {
    case 0:
        if (!(*vis & fb) && !(*vis & inv))
            return TR_TICK_OK;
        *vis = (uint8_t)(*vis & ~(fb | inv));
        reframe = 1;
        break;
    case 1:
        if (*vis & fb)
            return TR_TICK_OK;
        *vis = (uint8_t)(*vis | fb);
        break;
    case 2:
        if (*vis & inv)
            return TR_TICK_OK;
        *vis = (uint8_t)(*vis | inv);
        reframe = 1;
        break;
    default:
        return TR_TICK_OK;
    }
    tr_tick_mark_tile_dirty(sim->ck, x, y);
    if (reframe) {
        rc = wall ? tr_tick_square_wall_frame_reset(sim, x, y, 0)
                  : tr_tick_square_tile_frame_reset(sim, x, y, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = coat_effect(sim, x, y, id, (const uint8_t (*)[3])old, nold);
    if (rc != TR_TICK_OK)
        return rc;
    *ok = 1;
    return TR_TICK_OK;
}

static tr_tick_item_t *find_paint_or_coating(tr_tick_player_t *p)
{
    int32_t i;

    /* Player.FindPaintOrCoating Player.cs 34531. */
    for (i = 54; i < 58; i++) {
        if (p->inventory[i].stack > 0
            && (p->inventory[i].paint != 0 || p->inventory[i].paint_coating != 0))
            return &p->inventory[i];
    }
    for (i = 0; i < 58; i++) {
        if (p->inventory[i].stack > 0
            && (p->inventory[i].paint != 0 || p->inventory[i].paint_coating != 0))
            return &p->inventory[i];
    }
    return NULL;
}

static int consume_paint_item(tr_tick_item_t *it)
{
    it->stack--;
    if (it->stack <= 0)
        tr_item_construct_new(it);
    return TR_TICK_OK;
}

int tr_player_try_painting(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x,
                           int32_t y, int painting_a_wall, int apply_anim)
{
    tr_tick_item_t *paint;
    tr_tick_item_t *held;
    int ok;
    int rc;

    /* Player.TryPainting Player.cs 34546. */
    paint = find_paint_or_coating(p);
    if (!paint)
        return TR_TICK_OK;
    if (p->selected_item < 0 || p->selected_item >= TR_PLAYER_INVENTORY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "selectedItem out of range Player.cs:34546");
    held = &p->inventory[p->selected_item];
    if (paint->paint_coating != 0) {
        /* Player.ApplyCoating Player.cs 34562-34583. */
        rc = coat_tile_or_wall(sim, x, y, paint->paint_coating, painting_a_wall, &ok);
        if (rc != TR_TICK_OK)
            return rc;
        if (ok) {
            consume_paint_item(paint);
            if (apply_anim) {
                rc = apply_item_time_mul(p, held, painting_a_wall ? p->wall_speed
                                                                  : p->tile_speed);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (paint->paint == 0)
        return TR_TICK_OK;
    /* Player.ApplyPaint Player.cs 34588-34613. ItemLoader.ConsumeItem is
     * true without mods. */
    if (painting_a_wall) {
        if (wall_color(sim, x, y) == paint->paint)
            return TR_TICK_OK;
        rc = paint_wall(sim, x, y, paint->paint, &ok);
        if (rc != TR_TICK_OK)
            return rc;
        if (!ok)
            return TR_TICK_OK;
        consume_paint_item(paint);
        if (apply_anim)
            return apply_item_time_mul(p, held, p->wall_speed);
        return TR_TICK_OK;
    }
    if (tile_color(sim, x, y) == paint->paint)
        return TR_TICK_OK;
    rc = paint_tile(sim, x, y, paint->paint, &ok);
    if (rc != TR_TICK_OK)
        return rc;
    if (!ok)
        return TR_TICK_OK;
    consume_paint_item(paint);
    if (apply_anim)
        return apply_item_time_mul(p, held, p->tile_speed);
    return TR_TICK_OK;
}

static int auto_paint_and_actuate(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  int32_t tile_to_create, int32_t cache)
{
    int32_t tx;
    int32_t ty;
    int flag2;
    int rc;

    /* PlaceThing_Tiles_PlaceIt_AutoPaintAndActuate Player.cs 33465. 1x1. */
    if (!p->auto_paint && !p->auto_actuator)
        return TR_TICK_OK;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    flag2 = (tr_tile_sets_platforms((int32_t)tile_type(sim, tx, ty))
             && tr_tile_sets_platforms(tile_to_create)) ? 1 : 0;
    if ((!tile_active(sim, tx, ty) && cache == -1)
        || (tile_active(sim, tx, ty) && !flag2
            && (cache == (int32_t)tile_type(sim, tx, ty)
                || (int32_t)tile_type(sim, tx, ty) != tile_to_create)))
        return TR_TICK_OK;
    if (p->auto_paint && p->builder_acc_status[3] == 0) {
        rc = tr_player_try_painting(sim, p, tx, ty, 0, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->auto_actuator && p->builder_acc_status[2] == 0) {
        rc = tr_player_place_actuator(sim, p, tx, ty);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* Player.cs 33502-33521: an actuator from the inventory on a really solid
 * tile (not tracks 314 or trapdoors/tall gates 386-389). */
int tr_player_place_actuator(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t tx, int32_t ty)
{
    int32_t t = (int32_t)tile_type(sim, tx, ty);
    int flag3 = t < TR_TILE_TABLE_CAP && sim->world.tile_solid[t]
        && !tr_tile_sets_not_really_solid(t);
    int32_t num7;
    int rc;

    if (t == 314 || (t >= 386 && t <= 389))
        flag3 = 0;
    if (!flag3)
        return TR_TICK_OK;
    /* Player.FindItem(849) Player.cs:46276-46284. */
    for (num7 = 0; num7 < 58; num7++)
        if (p->inventory[num7].net_id == 849 && p->inventory[num7].stack > 0)
            break;
    if (num7 < 58) {
        tr_world_t *w = &sim->ck->world;
        uint32_t *bits = &w->state[tr_tile_id(w, tx, ty)].bits;
        if ((*bits & TR_STATE_ACTUATOR) == 0) {
            /* WorldGen.PlaceActuator WorldGen.cs 41800-41809. */
            *bits |= TR_STATE_ACTUATOR;
            tr_tick_dirty_xy(tx, ty);
            p->inventory[num7].stack--;
            if (p->inventory[num7].stack <= 0) {
                rc = tr_item_set_defaults_in_place(sim,&p->inventory[num7], 0);
                if (rc != TR_TICK_OK)
                    return rc;
                p->inventory[num7].player_index_the_item_is_reserved_for =
                    (sim->world.net_mode == 1 || sim->world.net_mode == 2)
                        ? 255 : sim->world.my_player;
            }
        }
    }
    return TR_TICK_OK;
}

static int check_liquid_placement(const tr_tick_sim_t *sim, int32_t type,
                                  int32_t style)
{
    /* TileObjectData.CheckLiquidPlacement Player.cs 34195 / 4919.
     * Torch TOD: styles 8, 11, 17 allow lava. Else LiquidPlace. */
    if (type == 4)
        return (style == 8 || style == 11 || style == 17) ? 1 : 0;
    if (tr_tile_sets_torch(type) && type != 4)
        return -1;
    if (type < 0 || type >= TR_TILE_TABLE_CAP)
        return 0;
    if (sim->world.tile_lava_death[type])
        return 0;
    return 1;
}


static int check_specific_block_swap(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                     int32_t placing, int32_t occ)
{
    int flag2;

    /* PlaceThing_CheckSpecificValidtyCaseForBlockSwap Player.cs 33092. */
    flag2 = (tr_tile_sets_falling(occ) && !tr_tile_sets_falling(placing)) ? 1 : 0;
    if (flag2) {
        /* Player.cs 33096-33099: GetBestPickaxe pick >= 110 clears flag2. */
        const tr_tick_item_t *best = tr_player_best_pickaxe(p);
        if (best != NULL && best->pick >= 110)
            flag2 = 0;
    }
    if (flag2 && sim->world.player_tile_target_y > 0) {
        int32_t ax = sim->world.player_tile_target_x;
        int32_t ay = sim->world.player_tile_target_y - 1;
        int flag3 = 0;

        if (tile_in(sim, ax, ay)) {
            if (!tile_active(sim, ax, ay))
                flag3 = 1;
            else if (!tr_tile_sets_falling((int32_t)tile_type(sim, ax, ay)))
                flag3 = 1;
        }
        if (flag3)
            flag2 = 0;
    }
    if (flag2)
        return 0;
    return 1;
}

static int valid_tile_for_replacement(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                      const tr_tick_item_t *it, int *out)
{
    int32_t create;
    int32_t style;
    int32_t tx;
    int32_t ty;
    int32_t occ;
    int32_t drop;
    int32_t drop_stack;
    int32_t secondary;
    int32_t secondary_stack;
    int32_t frame_x;
    int32_t frame_y;
    int rc;
    int rope_occ;
    size_t id;

    /* PlaceThing_ValidTileForReplacement Player.cs 33000. */
    *out = 0;
    create = it->create_tile;
    style = it->place_style;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (using_biome_torches(p) && create == 4) {
        rc = biome_torch_place_style(sim, p, &create, &style);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (using_biome_torches(p) && create == 215) {
        /* Player.cs 33010-33011. */
        rc = tr_player_biome_campfire_place_style(sim, p, &create, &style);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if ((tile_in(sim, tx - 1, ty) && tile_liquid(sim, tx - 1, ty) > 0
         && tile_lava(sim, tx - 1, ty))
        || (tile_in(sim, tx + 1, ty) && tile_liquid(sim, tx + 1, ty) > 0
            && tile_lava(sim, tx + 1, ty))
        || (tile_in(sim, tx, ty - 1) && tile_liquid(sim, tx, ty - 1) > 0
            && tile_lava(sim, tx, ty - 1))) {
        *out = 0;
        return TR_TICK_OK;
    }
    if (tr_item_sets_sorting_priority_ropes(it->type) != -1)
        return TR_TICK_OK;
    if (create >= 0 && create < TR_TILE_TABLE_CAP && sim->world.tile_moss[create])
        return TR_TICK_OK;
    if (tr_tile_sets_doesnt_place_with_tile_replacement(create))
        return TR_TICK_OK;
    occ = tile_in(sim, tx, ty) ? (int32_t)tile_type(sim, tx, ty) : 0;
    if (tr_tile_sets_doesnt_get_replaced_with_tile_replacement(occ))
        return TR_TICK_OK;
    if (!check_specific_block_swap(sim, p, create, occ))
        return TR_TICK_OK;
    if (type_cut(sim, occ))
        return TR_TICK_OK;
    {
        /* Player.cs 33035-33058: same-kind replacement by style. */
        int32_t ofx = 0;
        int32_t ofy = 0;
        if (tile_in(sim, tx, ty)) {
            size_t oid = tile_id(sim, tx, ty);
            ofx = (int32_t)sim->ck->world.state[oid].frame_x;
            ofy = (int32_t)sim->ck->world.state[oid].frame_y;
        }
        if (tr_tile_sets_platforms(occ) && occ == create) {
            *out = ofy != style * 18;
            return TR_TICK_OK;
        }
        if (tr_tile_sets_torch(occ) && tr_tile_sets_torch(create)) {
            *out = occ != create || ofy != style * 22;
            return TR_TICK_OK;
        }
        if (tr_tile_sets_campfire(occ) && tr_tile_sets_campfire(create)) {
            *out = occ != create || ofx / 54 != style;
            return TR_TICK_OK;
        }
        if (tr_tile_sets_basic_chest(occ) && tr_tile_sets_basic_chest(create)) {
            *out = ofx / 36 == style ? occ != create : 1;
            return TR_TICK_OK;
        }
        if (tr_tile_sets_basic_dresser(occ) && tr_tile_sets_basic_dresser(create)) {
            *out = ofx / 54 == style ? occ != create : 1;
            return TR_TICK_OK;
        }
    }
    rope_occ = 0;
    if (type_rope(sim, occ)) {
        if (create != 314 && !tr_tile_sets_platforms(create))
            return TR_TICK_OK;
        rope_occ = 1;
    }
    if (!rope_occ && type_frame_important(sim, create)
        && !tr_tile_sets_platforms(create))
        return TR_TICK_OK;
    if (occ == create)
        return TR_TICK_OK;
    if (occ == 230 && sim->world.get_good_world)
        return TR_TICK_OK;
    if (!tr_tile_sets_ignores_tile_replacement_drop_check_when_being_placed(
            create)) {
        if (!tile_in(sim, tx, ty))
            return TR_TICK_OK;
        id = tile_id(sim, tx, ty);
        frame_x = (int32_t)sim->ck->world.state[id].frame_x;
        frame_y = (int32_t)sim->ck->world.state[id].frame_y;
        rc = tr_world_kill_tile_get_item_drops(sim, tx, ty, occ, frame_x,
                                               frame_y, &drop, &drop_stack,
                                               &secondary, &secondary_stack);
        if (rc != TR_TICK_OK)
            return rc;
        if (drop == it->type)
            return TR_TICK_OK;
    }
    /* WorldGen.WouldTileReplacementWork WorldGen.cs 45502 (rope and locked
     * chest arms included). */
    if (!tr_tick_would_tile_replacement_work(sim, create, sim->world.player_tile_target_x,
                                             sim->world.player_tile_target_y))
        return TR_TICK_OK;
    *out = 1;
    return TR_TICK_OK;
}

static int try_replacing_tiles(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               tr_tick_item_t *it, int can_use, int *out)
{
    int valid;
    int rc;
    int32_t tx;
    int32_t ty;

    /* PlaceThing_TryReplacingTiles Player.cs 32931. */
    *out = can_use;
    rc = valid_tile_for_replacement(sim, p, it, &valid);
    if (rc != TR_TICK_OK)
        return rc;
    if (valid)
    {
        /* TileObject.objectPreview.Reset clears _data too
         * (TileObjectPreviewData.cs 138-150); go through the tile_object.c
         * preview so its cached copy stays in step. */
        int prc = tr_player_object_preview_reset(sim);
        if (prc != TR_TICK_OK)
            return prc;
    }
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (p->control_use_item && can_use && tile_active(sim, tx, ty)
        && p->item_animation > 0 && p->item_time == 0 && valid) {
        int proceed = 0;
        int ok = 0;
        int32_t num3 = it->create_tile;
        int32_t num4 = it->place_style;
        int32_t cache;

        rc = tr_player_replace_hit(sim, p, it, &proceed);
        if (rc != TR_TICK_OK)
            return rc;
        if (!proceed) {
            *out = 0;
            return TR_TICK_OK;
        }
        /* Player.cs 32985-32993: the auto-accessory cache (1x1 for blocks)
         * and the biome torch / campfire styles. */
        if ((p->auto_paint || p->auto_actuator)
            && (tr_tile_sets_basic_chest(num3) || tr_tile_sets_basic_dresser(num3)
                || tr_tile_sets_campfire(num3)))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED block swap auto-accessory cache multitile Player.cs:32986");
        cache = tile_active(sim, tx, ty) ? (int32_t)tile_type(sim, tx, ty) : -1;
        if (using_biome_torches(p) && num3 == 4) {
            rc = biome_torch_place_style(sim, p, &num3, &num4);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (using_biome_torches(p) && num3 == 215) {
            rc = tr_player_biome_campfire_place_style(sim, p, &num3, &num4);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* WorldGen.ReplaceTile Player.cs 32994-32999. */
        rc = tr_tick_replace_tile(sim, tx, ty, (uint16_t)num3, num4, &ok);
        if (rc != TR_TICK_OK)
            return rc;
        if (ok) {
            *out = 0;
            rc = tr_player_replace_done(sim, p, it);
            if (rc != TR_TICK_OK)
                return rc;
            rc = auto_paint_and_actuate(sim, p, num3, cache);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int near_friendly_wall(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t max_x;
    int32_t max_y;

    /* WorldGen.NearFriendlyWall WorldGen.cs 37193. */
    max_x = sim->world.max_tiles_x;
    max_y = sim->world.max_tiles_y;
    if (x < 2 || x >= max_x - 2 || y < 2 || y >= max_y - 2)
        return 1;
    if (tile_wall(sim, x, y) == 0
        || tr_wall_sets_main_wall_house((int32_t)tile_wall(sim, x, y)))
        return 1;
    if (tile_wall(sim, x - 1, y) == 0
        || tr_wall_sets_main_wall_house((int32_t)tile_wall(sim, x - 1, y)))
        return 1;
    if (tile_wall(sim, x + 1, y) == 0
        || tr_wall_sets_main_wall_house((int32_t)tile_wall(sim, x + 1, y)))
        return 1;
    if (tile_wall(sim, x, y - 1) == 0
        || tr_wall_sets_main_wall_house((int32_t)tile_wall(sim, x, y - 1)))
        return 1;
    if (tile_wall(sim, x, y + 1) == 0
        || tr_wall_sets_main_wall_house((int32_t)tile_wall(sim, x, y + 1)))
        return 1;
    return 0;
}

static int try_replacing_walls(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               tr_tick_item_t *it, int can_use, int *out)
{
    int32_t tx;
    int32_t ty;
    int replaced;
    int rc;

    /* PlaceThing_TryReplacingWalls Player.cs 32912. */
    *out = can_use;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (!(can_use && p->item_animation > 0 && p->item_time == 0
          && p->control_use_item && tile_wall(sim, tx, ty) > 0
          && near_friendly_wall(sim, tx, ty)))
        return TR_TICK_OK;
    rc = tr_tick_replace_wall(sim, tx, ty, (uint16_t)it->create_wall, &replaced);
    if (rc != TR_TICK_OK)
        return rc;
    if (!replaced)
        return TR_TICK_OK;
    *out = 0;
    rc = apply_item_time_mul(p, it, p->wall_speed);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->auto_paint && p->builder_acc_status[3] == 0)
        return tr_player_try_painting(sim, p, tx, ty, 1, 0);
    return TR_TICK_OK;
}

static int is_harvestable_herb_with_seed(const tr_tick_sim_t *sim, int32_t type,
                                         int32_t style)
{
    /* WorldGen.IsHarvestableHerbWithSeed WorldGen.cs 48662-48691. */
    int result = 0;

    if (type != 83 && type != 84)
        return 0;
    if (type == 84)
        result = 1;
    if (style == 0 && sim->world.day_time)
        result = 1;
    if (style == 1 && !sim->world.day_time)
        result = 1;
    if (style == 3 && !sim->world.day_time
        && (sim->world.blood_moon || sim->world.moon_phase == 0))
        result = 1;
    if (style == 4 && (sim->world.raining || sim->world.cloud_alpha > 0.0f))
        result = 1;
    if (style == 5 && !sim->world.raining && sim->world.day_time
        && sim->world.time > 40500.0)
        result = 1;
    return result;
}

static int block_placement_assorted(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                    const tr_tick_item_t *it, int can_place,
                                    int *out)
{
    int32_t tx;
    int32_t ty;
    int32_t create;
    int32_t t;
    int32_t occ;
    int flag;
    int rc;

    /* PlaceThing_Tiles_BlockPlacementForAssortedThings Player.cs 33875. */
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    create = it->create_tile;
    flag = (it->type == 213 || it->type == 5295) ? 1 : 0;
    if (flag) {
        occ = tile_active(sim, tx, ty) ? (int32_t)tile_type(sim, tx, ty) : -1;
        if (occ == 0 || occ == 1 || occ == 38)
            can_place = 1;
    } else if (create == 2 || create == 109) {
        if (tile_nactive(sim, tx, ty) && tile_type(sim, tx, ty) == 0)
            can_place = 1;
    } else if (create == 23 || create == 199) {
        /* Player.cs 33886-33893: corrupt / crimson seeds on dirt or mud. */
        if (tile_nactive(sim, tx, ty)
            && (tile_type(sim, tx, ty) == 0 || tile_type(sim, tx, ty) == 59))
            can_place = 1;
    } else if (create == 227) {
        /* Player.cs 33894-33896: dye plants. */
        can_place = 1;
    } else if (create >= 373 && create <= 375) {
        if (tile_nactive(sim, tx, ty - 1)
            && type_solid(sim, (int32_t)tile_type(sim, tx, ty - 1))
            && !type_solid_top(sim, (int32_t)tile_type(sim, tx, ty - 1)))
            can_place = 1;
    } else if (create == 461) {
        if (tile_nactive(sim, tx, ty - 1)
            && type_solid(sim, (int32_t)tile_type(sim, tx, ty - 1))
            && !type_solid_top(sim, (int32_t)tile_type(sim, tx, ty - 1)))
            can_place = 1;
    } else if (create == 60 || create == 70 || create == 661 || create == 662) {
        /* Jungle plants / mushroom grass / ocean coral: only on jungle grass
         * Player.cs 33909-33912. */
        if (tile_nactive(sim, tx, ty) && tile_type(sim, tx, ty) == 59)
            can_place = 1;
    } else if (tr_tile_sets_torch(create) || create == 136) {
        if (tile_wall(sim, tx, ty) > 0) {
            can_place = 1;
        } else {
            if (!solid_tile_no_attach(sim, tx, ty + 1)
                && !solid_tile_no_attach(sim, tx - 1, ty)
                && !solid_tile_no_attach(sim, tx + 1, ty)) {
                if (!solid_tile_no_attach(sim, tx, ty + 1)
                    && (tile_half(sim, tx, ty + 1)
                        || tile_slope(sim, tx, ty + 1) != 0)) {
                    if (!tr_tile_sets_platforms((int32_t)tile_type(sim, tx, ty + 1))) {
                        rc = tr_tick_slope_tile(sim, tx, ty + 1);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                } else if (!solid_tile_no_attach(sim, tx, ty + 1)
                           && !solid_tile_no_attach(sim, tx - 1, ty)
                           && (tile_half(sim, tx - 1, ty)
                               || tile_slope(sim, tx - 1, ty) != 0)) {
                    if (!tr_tile_sets_platforms((int32_t)tile_type(sim, tx - 1, ty))) {
                        rc = tr_tick_slope_tile(sim, tx - 1, ty);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                } else if (!solid_tile_no_attach(sim, tx, ty + 1)
                           && !solid_tile_no_attach(sim, tx + 1, ty)
                           && (tile_half(sim, tx + 1, ty)
                               || tile_slope(sim, tx + 1, ty) != 0)
                           && !tr_tile_sets_platforms(
                               (int32_t)tile_type(sim, tx + 1, ty))) {
                    rc = tr_tick_slope_tile(sim, tx + 1, ty);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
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
                int32_t tree = tile_nactive(sim, tx - 1, ty - 1)
                    ? (int32_t)tile_type(sim, tx - 1, ty - 1) : -1;
                int32_t tree2 = tile_nactive(sim, tx + 1, ty - 1)
                    ? (int32_t)tile_type(sim, tx + 1, ty - 1) : -1;
                int32_t tree3 = tile_nactive(sim, tx - 1, ty + 1)
                    ? (int32_t)tile_type(sim, tx - 1, ty + 1) : -1;
                int32_t tree4 = tile_nactive(sim, tx + 1, ty + 1)
                    ? (int32_t)tile_type(sim, tx + 1, ty + 1) : -1;

                if ((left >= 0 && type_solid(sim, left)
                     && !type_no_attach(sim, left))
                    || (tr_tile_sets_is_atree_trunk(left)
                        && tr_tile_sets_is_atree_trunk(tree)
                        && tr_tile_sets_is_atree_trunk(tree3))
                    || (left >= 0 && tr_tile_sets_is_beam(left)))
                    can_place = 1;
                else if ((right >= 0 && type_solid(sim, right)
                          && !type_no_attach(sim, right))
                         || (tr_tile_sets_is_atree_trunk(right)
                             && tr_tile_sets_is_atree_trunk(tree2)
                             && tr_tile_sets_is_atree_trunk(tree4))
                         || (right >= 0 && tr_tile_sets_is_beam(right)))
                    can_place = 1;
            }
        }
    } else if (create == 78 || create == 98 || create == 100 || create == 173
               || create == 174 || create == 324) {
        /* On solid ground or a table Player.cs 33979-33982. */
        if (tile_nactive(sim, tx, ty + 1)
            && (type_solid(sim, (int32_t)tile_type(sim, tx, ty + 1))
                || tr_tile_sets_main_tile_table(
                    (int32_t)tile_type(sim, tx, ty + 1))))
            can_place = 1;
    } else if (create == 419) {
        /* Bamboo stacks on bamboo (419) or, off placeStyle 2, on large
         * bamboo (420) Player.cs 33983-33987. */
        if (tile_active(sim, tx, ty + 1)
            && ((int32_t)tile_type(sim, tx, ty + 1) == 419
                || (it->place_style != 2
                    && (int32_t)tile_type(sim, tx, ty + 1) == 420)))
            can_place = 1;
    } else if (create == 13 || create == 29 || create == 33 || create == 49
               || create == 50 || create == 103) {
        /* Chairs, bowls of soup, chandeliers and friends on a table
         * Player.cs 33988-33991. */
        if (tile_nactive(sim, tx, ty + 1)
            && tr_tile_sets_main_tile_table(
                (int32_t)tile_type(sim, tx, ty + 1)))
            can_place = 1;
    } else if (create == 275 || create == 276 || create == 277) {
        /* Compound stairs parts place anywhere Player.cs 33992-33994. */
        can_place = 1;
    } else if (tr_tile_sets_can_place_next_to_non_solid_tile(create)) {
        if (tile_active(sim, tx + 1, ty) || tile_wall(sim, tx + 1, ty) > 0
            || tile_active(sim, tx - 1, ty) || tile_wall(sim, tx - 1, ty) > 0
            || tile_active(sim, tx, ty + 1) || tile_wall(sim, tx, ty + 1) > 0
            || tile_active(sim, tx, ty - 1) || tile_wall(sim, tx, ty - 1) > 0)
            can_place = 1;
    } else if (create == 314) {
        /* Player.cs 34005-34014: any active tile or wall in the 3x3 around the target. */
        int32_t ii;
        int32_t jj;
        for (ii = tx - 1; ii <= tx + 1; ii++)
            for (jj = ty - 1; jj <= ty + 1; jj++)
                if (tile_active(sim, ii, jj) || tile_wall(sim, ii, jj) > 0)
                    can_place = 1;
    } else {
        if (neighbor_can_place(sim, tx + 1, ty)
            || neighbor_can_place(sim, tx - 1, ty)
            || neighbor_can_place(sim, tx, ty + 1)
            || neighbor_can_place(sim, tx, ty - 1)
            || tile_wall(sim, tx, ty) > 0)
            can_place = 1;
    }
    if (flag && tile_active(sim, tx, ty)) {
        occ = (int32_t)tile_type(sim, tx, ty);
        if (occ == 3 || occ == 73 || occ == 84) {
            rc = tr_tick_kill_tile(sim, tx, ty);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (occ == 83) {
            /* Staff of Regrowth harvests mature herbs by maturity stage
             * (frameX / 18), time of day and weather Player.cs 34031-34060. */
            int num10 = (int32_t)sim->ck->world.state[tile_id(sim, tx, ty)].frame_x / 18;
            int flag2 = 0;
            if (num10 == 0 && sim->world.day_time)
                flag2 = 1;
            if (num10 == 1 && !sim->world.day_time)
                flag2 = 1;
            if (num10 == 3 && !sim->world.day_time
                && (sim->world.blood_moon || sim->world.moon_phase == 0))
                flag2 = 1;
            if (num10 == 4
                && (sim->world.raining || sim->world.cloud_alpha > 0.0f))
                flag2 = 1;
            if (num10 == 5 && !sim->world.raining && sim->world.day_time
                && sim->world.time > 40500.0)
                flag2 = 1;
            if (flag2) {
                rc = tr_tick_kill_tile(sim, tx, ty);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (create >= 0 && create < TR_TILE_TABLE_CAP
        && sim->world.tile_alch[create])
        can_place = 1;
    if (tile_active(sim, tx, ty)
        && (type_cut(sim, (int32_t)tile_type(sim, tx, ty))
            || tr_tile_sets_breakable_when_placing((int32_t)tile_type(sim, tx, ty))
            || ((int32_t)tile_type(sim, tx, ty) >= 373
                && (int32_t)tile_type(sim, tx, ty) <= 375)
            || (int32_t)tile_type(sim, tx, ty) == 461)) {
        if ((int32_t)tile_type(sim, tx, ty) != create) {
            int num11;
            int flag3;
            int flag4;
            int flag5;

            num11 = (tile_type(sim, tx, ty + 1) != 78
                     && tile_type(sim, tx, ty + 1) != 380
                     && tile_type(sim, tx, ty + 1) != 579) ? 1 : 0;
            flag3 = (tile_type(sim, tx, ty) == 3
                     || tile_type(sim, tx, ty) == 73) ? 1 : 0;
            flag4 = 0;
            /* flag4 = tileAlch[type] && IsHarvestableHerbWithSeed(type,
             * frameX / 18) Player.cs 34063. */
            if (sim->world.tile_alch[(int32_t)tile_type(sim, tx, ty)]
                && is_harvestable_herb_with_seed(
                    sim, (int32_t)tile_type(sim, tx, ty),
                    (int32_t)sim->ck->world.state[tile_id(sim, tx, ty)].frame_x
                        / 18))
                flag4 = 1;
            flag5 = (create >= 0 && create < TR_TILE_TABLE_CAP
                     && sim->world.tile_alch[create]) ? 1 : 0;
            if (num11 || ((flag3 || flag4) && flag5)) {
                rc = tr_tick_kill_tile(sim, tx, ty);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                can_place = 0;
            }
        } else {
            can_place = 0;
        }
    }
    if (!can_place && create >= 0 && tr_tile_sets_platforms(create)) {
        /* Player.cs 34079-34088: any active tile in the 3x3 around. The
         * break only leaves the inner loop. */
        int32_t k;
        int32_t l;
        for (k = tx - 1; k <= tx + 1; k++) {
            for (l = ty - 1; l <= ty + 1; l++) {
                if (tile_active(sim, k, l)) {
                    can_place = 1;
                    break;
                }
            }
        }
    }
    if (create == 3) {
        can_place = is_fit_flower(sim, tx, ty, 3);
        if (can_place) {
            rc = tr_tick_kill_tile(sim, tx, ty);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    (void)p;
    *out = can_place;
    return TR_TICK_OK;
}

/* FlexibleTileWand rubble placers (FlexibleTileWand.cs 93-180): per
 * wand, buckets keyed by the material item, options appended in
 * AddVariations order (a repeated item extends its bucket). Rows are
 * { material, tile, style }. */
static const int16_t k_rubble_large[][3] = {
    {154,647,0},{154,647,1},{154,647,2},{154,647,3},{154,647,4},{154,647,5},{154,647,6},
    {3,647,7},{3,647,8},{3,647,9},{3,647,10},{3,647,11},{3,647,12},{3,647,13},{3,647,14},{3,647,15},
    {71,647,16},{71,647,17},{72,647,18},{72,647,19},{73,647,20},{73,647,21},
    {9,647,22},{9,647,23},{9,647,24},{9,647,25},
    {593,647,26},{593,647,27},{593,647,28},{593,647,29},{593,647,30},{593,647,31},
    {183,647,32},{183,647,33},{183,647,34},
    {195,648,0},{195,648,1},{195,648,2},{195,648,3},{195,648,4},{195,648,5},
    {174,648,6},{174,648,7},{174,648,8},
    {150,648,9},{150,648,10},{150,648,11},{150,648,12},{150,648,13},
    {3,648,14},{3,648,15},{3,648,16},{989,648,17},{1101,648,18},{1101,648,19},{1101,648,20},
    {9,648,21},{9,648,22},{9,648,23},{9,648,24},{9,648,25},{9,648,26},{9,648,27},{9,648,28},
    {3271,648,29},{3271,648,30},{3271,648,31},{3271,648,32},{3271,648,33},{3271,648,34},
    {3086,648,35},{3086,648,36},{3086,648,37},{3086,648,38},{3086,648,39},{3086,648,40},
    {3081,648,41},{3081,648,42},{3081,648,43},{3081,648,44},{3081,648,45},{3081,648,46},
    {62,648,47},{62,648,48},{62,648,49},{62,648,50},{62,648,51},
    {154,648,52},{154,648,53},{154,648,54},
    {195,651,0},{195,651,1},{195,651,2},{62,651,3},{62,651,4},{62,651,5},
    {331,651,6},{331,651,7},{331,651,8},
};
static const int16_t k_rubble_medium[][3] = {
    {195,652,0},{195,652,1},{195,652,2},{62,652,3},{62,652,4},{62,652,5},
    {331,652,6},{331,652,7},{331,652,8},{331,652,9},{331,652,10},{331,652,11},
    {3,649,0},{3,649,1},{3,649,2},{3,649,3},{3,649,4},{3,649,5},
    {154,649,6},{154,649,7},{154,649,8},{154,649,9},{154,649,10},
    {154,649,11},{154,649,12},{154,649,13},{154,649,14},{154,649,15},
    {71,649,16},{72,649,17},{73,649,18},{181,649,19},{180,649,20},{177,649,21},
    {179,649,22},{178,649,23},{182,649,24},
    {593,649,25},{593,649,26},{593,649,27},{593,649,28},{593,649,29},{593,649,30},
    {9,649,31},{9,649,32},{9,649,33},{150,649,34},{150,649,35},{150,649,36},{150,649,37},
    {3,649,38},{3,649,39},{3,649,40},
    {3271,649,41},{3271,649,42},{3271,649,43},{3271,649,44},{3271,649,45},{3271,649,46},
    {3086,649,47},{3086,649,48},{3086,649,49},{3086,649,50},{3086,649,51},{3086,649,52},
    {3081,649,53},{3081,649,54},{3081,649,55},{3081,649,56},{3081,649,57},{3081,649,58},
    {62,649,59},{62,649,60},{62,649,61},{169,649,62},{169,649,63},{169,649,64},
};
static const int16_t k_rubble_small[][3] = {
    {3,650,0},{3,650,1},{3,650,2},{3,650,3},{3,650,4},{3,650,5},
    {2,650,6},{2,650,7},{2,650,8},{2,650,9},{2,650,10},{2,650,11},
    {154,650,12},{154,650,13},{154,650,14},{154,650,15},{154,650,16},{154,650,17},{154,650,18},{154,650,19},
    {154,650,20},{154,650,21},{154,650,22},{154,650,23},{154,650,24},{154,650,25},{154,650,26},{154,650,27},
    {9,650,28},{9,650,29},{9,650,30},{9,650,31},{9,650,32},{9,650,33},{9,650,34},{9,650,35},
    {593,650,36},{593,650,37},{593,650,38},{593,650,39},{593,650,40},{593,650,41},
    {664,650,42},{664,650,43},{664,650,44},{664,650,45},{664,650,46},{664,650,47},
    {150,650,48},{150,650,49},{150,650,50},{150,650,51},{150,650,52},{150,650,53},
    {3271,650,54},{3271,650,55},{3271,650,56},{3271,650,57},{3271,650,58},{3271,650,59},
    {3086,650,60},{3086,650,61},{3086,650,62},{3086,650,63},{3086,650,64},{3086,650,65},
    {3081,650,66},{3081,650,67},{3081,650,68},{3081,650,69},{3081,650,70},{3081,650,71},
    {62,650,72},{169,650,73},{169,650,74},{169,650,75},{169,650,76},
};

static int rubble_wand_option(const tr_tick_player_t *p, int32_t wand_item, int32_t cycle,
                              int32_t *tile, int32_t *style, int32_t *slot)
{
    /* Item.GetFlexibleTileWand Item.cs 49538-49549 and
     * FlexibleTileWand.TryGetPlacementOption (FlexibleTileWand.cs 72-90):
     * the first non-air inventory item (0-49, 54-57) with a bucket, then
     * GetOptionWithCycling. _random.SetSeed is never read. */
    const int16_t (*tab)[3];
    size_t n;
    int32_t i;

    switch (wand_item) {
    case 5324: tab = k_rubble_small; n = sizeof(k_rubble_small) / sizeof(k_rubble_small[0]); break;
    case 5329: tab = k_rubble_medium; n = sizeof(k_rubble_medium) / sizeof(k_rubble_medium[0]); break;
    case 5330: tab = k_rubble_large; n = sizeof(k_rubble_large) / sizeof(k_rubble_large[0]); break;
    default: return 0;
    }
    for (i = 0; i < 58; i++) {
        const tr_tick_item_t *it;
        int32_t count = 0;
        int32_t idx;
        int32_t k;
        size_t q;
        if (i >= 50 && i < 54)
            continue;
        it = &p->inventory[i];
        if (it->type <= 0 || it->stack <= 0)
            continue;
        for (q = 0; q < n; q++)
            if (tab[q][0] == it->type)
                count++;
        if (count == 0)
            continue;
        idx = (cycle % count + count) % count;
        for (q = 0, k = 0; q < n; q++) {
            if (tab[q][0] != it->type)
                continue;
            if (k++ == idx) {
                *tile = tab[q][1];
                *style = tab[q][2];
                *slot = i;
                return 1;
            }
        }
    }
    return 0;
}

int tr_player_flexible_wand_place_info(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_item_t *held, int32_t *tile,
                                       int32_t *style, int *block)
{
    /* Player.ModifyFlexibleWandPlacementInfo Player.cs 32892-32914. A false
     * return is overrideCanPlace = false. forcedRandom only matters for
     * RandomStyleRange data; the rubble tiles 647-652 have none. */
    int32_t slot;
    int32_t tx = sim->world.player_tile_target_x;
    int32_t ty = sim->world.player_tile_target_y;

    *block = 0;
    if (held->type != 5324 && held->type != 5329 && held->type != 5330)
        return TR_TICK_OK;
    if (p->who_am_i == sim->world.my_player
        && (sim->world.player_flexible_wand_last_position.x != tx
            || sim->world.player_flexible_wand_last_position.y != ty)) {
        sim->world.player_flexible_wand_last_position.x = tx;
        sim->world.player_flexible_wand_last_position.y = ty;
        sim->world.player_flexible_wand_random_seed = tr_rng_next(&sim->main_rand, 32901u);
    }
    if (!rubble_wand_option(p, held->type, sim->world.player_flexible_wand_cycle_offset,
                            tile, style, &slot))
        *block = 1;
    return TR_TICK_OK;
}

static int place_it_after(tr_tick_sim_t *sim, tr_tick_player_t *p,
                          const tr_tick_item_t *it, int32_t tile_to_create,
                          int32_t cache)
{
    int32_t tx = sim->world.player_tile_target_x;
    int32_t ty = sim->world.player_tile_target_y;
    int32_t x;
    int32_t y;
    int32_t t;
    int rc;

    /* PlaceThing_Tiles_PlaceIt Player.cs 33169-33176: shared by the
     * newObjectType and PlaceTile arms. */
    if (it->create_tile == 3) {
        /* PlaceThing_Tiles_PlaceIt_AdjustPlants Player.cs 33735-33751;
         * ItemID.Sets.flowerPacketInfo ItemID.cs 376-503. */
        int32_t pk[39];
        int32_t n = 0;
        int32_t k;

        switch (it->type) {
        case 4041: pk[0] = 9; pk[1] = 16; pk[2] = 20; n = 3; break;
        case 4042: pk[0] = 6; pk[1] = 30; pk[2] = 31; pk[3] = 32; n = 4; break;
        case 4043: pk[0] = 7; pk[1] = 17; pk[2] = 33; pk[3] = 34; pk[4] = 35; n = 5; break;
        case 4044:
            pk[0] = 19; pk[1] = 21; pk[2] = 22; pk[3] = 23; pk[4] = 39; pk[5] = 40; pk[6] = 41;
            n = 7;
            break;
        case 4045:
            pk[0] = 10; pk[1] = 11; pk[2] = 13; pk[3] = 18; pk[4] = 24; pk[5] = 25; pk[6] = 26;
            n = 7;
            break;
        case 4046: pk[0] = 12; pk[1] = 42; pk[2] = 43; pk[3] = 44; n = 4; break;
        case 4047:
            pk[0] = 14; pk[1] = 15; pk[2] = 27; pk[3] = 28; pk[4] = 29; pk[5] = 36; pk[6] = 37;
            pk[7] = 38;
            n = 8;
            break;
        case 4241:
            /* 6, 7, then 9..44 (no 8). */
            pk[0] = 6;
            pk[1] = 7;
            for (k = 2; k < 38; k++)
                pk[k] = 7 + k;
            n = 38;
            break;
        case 4048:
            for (k = 0; k < 6; k++)
                pk[k] = k;
            n = 6;
            break;
        default:
            break;
        }
        if (n > 0) {
            int32_t pick = tr_rng_next_max(&sim->main_rand, n, TR_PLACE_FLOWER_STYLE);
            sim->ck->world.state[tile_id(sim, tx, ty)].frame_x = (int16_t)(pk[pick] * 18);
            tr_tick_mark_tile_dirty(sim->ck, tx, ty);
        }
    }
    if (it->create_tile == 137 && p->direction == 1 && tile_in(sim, tx, ty)) {
        /* PlaceThing_Tiles_PlaceIt_SpinTraps Player.cs 33724-33733. */
        sim->ck->world.state[tile_id(sim, tx, ty)].frame_x += 18;
        tr_tick_mark_tile_dirty(sim->ck, tx, ty);
    }
    if (it->create_tile == 419) {
        /* PlaceThing_Tiles_PlaceIt_TriggerLogicLamp Player.cs 33695-33703. */
        rc = tr_wiring_poke_logic_gate(sim, tx, ty);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* PlaceThing_Tiles_PlaceIt_SpinSmartPlatform Player.cs 33530-33693.
     * Main.SmartCursorIsUsed is false on the dedicated step. */
    {
        /* PlaceThing_Tiles_PlaceIt_ConsumeFlexibleWandMaterial Player.cs
         * 33193-33201 (the held item is inventory[selectedItem]). */
        int32_t wt;
        int32_t ws;
        int32_t slot;
        if (rubble_wand_option(p, it->type, sim->world.player_flexible_wand_cycle_offset,
                               &wt, &ws, &slot)) {
            p->inventory[slot].stack--;
            if (p->inventory[slot].stack <= 0)
                memset(&p->inventory[slot], 0, sizeof(p->inventory[slot]));
        }
    }
    /* UnslopeForSolids Player.cs 33415. */
    if (type_solid(sim, it->create_tile)
        && !tr_tile_sets_platforms(it->create_tile)) {
        x = tx;
        y = ty + 1;
        if (tile_in(sim, x, y) && !tr_tile_sets_platforms((int32_t)tile_type(sim, x, y))
            && (tile_slope(sim, x, y) == 1 || tile_slope(sim, x, y) == 2
                || tile_half(sim, x, y))) {
            rc = tr_tick_slope_tile(sim, x, y);
            if (rc != TR_TICK_OK)
                return rc;
        }
        y = ty - 1;
        if (tile_in(sim, x, y) && !tr_tile_sets_platforms((int32_t)tile_type(sim, x, y))
            && (tile_slope(sim, x, y) == 3 || tile_slope(sim, x, y) == 4)) {
            rc = tr_tick_slope_tile(sim, x, y);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* KillGrassForSolids Player.cs 33437. */
    if (type_solid(sim, it->create_tile)) {
        for (x = tx - 1; x <= tx + 1; x++) {
            for (y = ty - 1; y <= ty + 1; y++) {
                int32_t k;
                int32_t l;
                int flagg;
                if (!tile_in(sim, x, y) || !tile_active(sim, x, y))
                    continue;
                t = (int32_t)tile_type(sim, x, y);
                if (it->create_tile == t)
                    continue;
                if (t != 2 && t != 23 && t != 60 && t != 70 && t != 109
                    && t != 199 && t != 477 && t != 492 && t != 633)
                    continue;
                flagg = 1;
                for (k = x - 1; k <= x + 1; k++) {
                    for (l = y - 1; l <= y + 1; l++) {
                        if (!tile_in(sim, k, l) || !tile_nactive(sim, k, l)
                            || !type_solid(sim, (int32_t)tile_type(sim, k, l))
                            || type_solid_top(sim, (int32_t)tile_type(sim, k, l))
                            || tile_half(sim, k, l)
                            || tile_slope(sim, k, l) != 0)
                            flagg = 0;
                    }
                }
                if (flagg) {
                    rc = tr_tick_kill_tile_fail(sim, x, y);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    return auto_paint_and_actuate(sim, p, tile_to_create, cache);
}

static int place_it(tr_tick_sim_t *sim, tr_tick_player_t *p,
                    const tr_tick_item_t *it, int32_t tile_to_create)
{
    int32_t style;
    int32_t tx;
    int32_t ty;
    int placed;
    int rc;
    int32_t cache;

    /* PlaceThing_Tiles_PlaceIt Player.cs 33131. newObjectType false. */
    style = it->place_style;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    /* PlaceThing_Tiles_PlaceIt_GetLegacyTileStyle Player.cs 33388-33418. */
    if (it->create_tile == 36)
        style = tr_rng_next_max(&sim->main_rand, 7, 33392u);
    if (it->create_tile == 212 && p->direction > 0)
        style = 1;
    if (it->create_tile == 141)
        style = tr_rng_next_max(&sim->main_rand, 2, 33398u);
    if (it->create_tile == 128 || it->create_tile == 269 || it->create_tile == 334)
        style = p->direction >= 0 ? 1 : -1;
    if (it->create_tile == 241 && it->place_style == 0)
        style = tr_rng_next_range(&sim->main_rand, 0, 9, 33404u);
    if (it->create_tile == 35 && it->place_style == 0)
        style = tr_rng_next_max(&sim->main_rand, 9, 33407u);
    if (it->create_tile == 314 && style == 2 && p->direction == 1)
        style++;
    if (it->create_tile == 129)
        style = (int32_t)(int16_t)tr_rng_next_max(&sim->main_rand, 18, 33413u);
    cache = -1;
    if (p->auto_paint || p->auto_actuator)
        cache = tile_active(sim, tx, ty) ? (int32_t)tile_type(sim, tx, ty) : -1;
    if (using_biome_torches(p) && tile_to_create == 4 && style == 0) {
        rc = biome_torch_place_style(sim, p, &tile_to_create, &style);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = tr_tick_place_tile_result(sim, tx, ty, tile_to_create, 0, 0,
                                   p->who_am_i, style, &placed);
    if (rc != TR_TICK_OK)
        return rc;
    if (!placed)
        return TR_TICK_OK;
    rc = apply_item_time_mul(p, it, p->tile_speed);
    if (rc != TR_TICK_OK)
        return rc;
    if (it->create_tile == 15 && p->direction == 1) {
        /* PlaceThing_Tiles_PlaceIt_SpinChairs Player.cs 33711-33722. */
        if (tile_in(sim, tx, ty)) {
            sim->ck->world.state[tile_id(sim, tx, ty)].frame_x += 18;
            tr_tick_mark_tile_dirty(sim->ck, tx, ty);
        }
        if (tile_in(sim, tx, ty - 1)) {
            sim->ck->world.state[tile_id(sim, tx, ty - 1)].frame_x += 18;
            tr_tick_mark_tile_dirty(sim->ck, tx, ty - 1);
        }
    }
    if (tile_to_create == 79 || tile_to_create == 90) {
        /* PlaceThing_Tiles_PlaceIt_SpinBedsAndBaths Player.cs 33708-33712.
         * netMode 0: SendTileSquare is a no-op. */
    }
    return place_it_after(sim, p, it, tile_to_create, cache);
}

static int check_wand_usability(const tr_tick_player_t *p,
                                const tr_tick_item_t *it, int can_use)
{
    int32_t wand;
    int32_t i;

    /* PlaceThing_Tiles_CheckWandUsability Player.cs 34235-34249. */
    if (it->tile_wand <= 0)
        return can_use;
    wand = it->tile_wand;
    can_use = 0;
    for (i = 0; i < 58; i++) {
        if (wand == p->inventory[i].type && p->inventory[i].stack > 0) {
            can_use = 1;
            break;
        }
    }
    return can_use;
}

static int check_rope_usability(tr_tick_sim_t *sim, const tr_tick_item_t *it,
                                int can_use)
{
    int32_t num;
    int32_t num2;
    int flag;

    /* PlaceThing_Tiles_CheckRopeUsability Player.cs 34206-34226. */
    if (!type_rope(sim, it->create_tile) || !can_use)
        return can_use;
    if (!tile_active(sim, sim->world.player_tile_target_x,
                     sim->world.player_tile_target_y)
        || !type_rope(sim, (int32_t)tile_type(sim,
                                              sim->world.player_tile_target_x,
                                              sim->world.player_tile_target_y)))
        return can_use;
    num = sim->world.player_tile_target_y;
    num2 = sim->world.player_tile_target_x;
    flag = (it->create_tile == 214) ? 1 : 0;
    while (tile_in(sim, num2, num) && tile_active(sim, num2, num)
           && (type_rope(sim, (int32_t)tile_type(sim, num2, num))
               || tile_type(sim, num2, num) == 314
               || tr_tile_sets_platforms((int32_t)tile_type(sim, num2, num)))
           && num < sim->world.max_tiles_y - 5
           && tile_in(sim, num2, num + 2)
           && (flag || !tile_lava(sim, num2, num + 1))) {
        num++;
        if (!tile_in(sim, num2, num)) {
            can_use = 0;
            num = sim->world.player_tile_target_y;
            break;
        }
    }
    if (tile_in(sim, num2, num) && !tile_active(sim, num2, num))
        sim->world.player_tile_target_y = num;
    return can_use;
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
    int liq;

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
        else {
            liq = check_liquid_placement(sim, item->create_tile,
                                         item->place_style);
            if (liq < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED CheckLiquidPlacement Player.cs:34195");
            if (!liq)
                lava = 1;
        }
    }
    can_use = 1;
    can_use = check_wand_usability(p, item, can_use);
    can_use = check_rope_usability(sim, item, can_use);
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (p->builder_acc_status[10] == 0) {
        rc = try_replacing_tiles(sim, p, item, can_use, &can_use);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tile_active(sim, tx, ty)) {
        if (tile_to_create == 23 && tile_type(sim, tx, ty) == 59)
            tile_to_create = 661;
        if (tile_to_create == 199 && tile_type(sim, tx, ty) == 59)
            tile_to_create = 662;
    }
    if (can_use
        && ((!tile_active(sim, tx, ty) && !lava)
            || (type_cut(sim, (int32_t)tile_type(sim, tx, ty))
                && tile_type(sim, tx, ty) != 484)
            || ((int32_t)tile_type(sim, tx, ty) >= 373
                && (int32_t)tile_type(sim, tx, ty) <= 375)
            || tile_type(sim, tx, ty) == 461
            || tile_to_create == 199 || tile_to_create == 23
            || tile_to_create == 662 || tile_to_create == 661
            || tile_to_create == 2 || tile_to_create == 109
            || tile_to_create == 60 || tile_to_create == 70
            || tile_to_create == 633
            || (tile_to_create >= 0 && tile_to_create < TR_TILE_TABLE_CAP
                && sim->world.tile_moss[tile_to_create])
            || tr_tile_sets_breakable_when_placing((int32_t)tile_type(sim, tx, ty)))
        && p->item_time == 0 && p->item_animation > 0 && p->control_use_item) {
        can_place = 0;
        int32_t preview_style = item->place_style;

        /* FigureOutWhatToPlace Player.cs 36216-36234: biome campfires;
         * ModifyFlexibleWandPlacementInfo (32892) for the rubble wands. */
        int wand_block = 0;

        if (using_biome_torches(p) && tile_to_create == 215 && preview_style == 0) {
            rc = tr_player_biome_campfire_place_style(sim, p, &tile_to_create, &preview_style);
            if (rc != TR_TICK_OK)
                return rc;
        }
        TR_TRY(tr_player_flexible_wand_place_info(sim, p, item, &tile_to_create,
                                                  &preview_style, &wand_block));
        if (wand_block)
            return TR_TICK_OK;
        if (tr_tile_object_custom_place(tile_to_create, preview_style)
            && tile_to_create != 82 && tile_to_create != 227) {
            /* TileObjectData.CustomPlace newObjectType branch Player.cs 32876,
             * then PlaceThing_Tiles_PlaceIt 33141-33176. */
            int flag = 0;
            rc = tr_player_place_tile_object(sim, p, item, tile_to_create,
                                             preview_style, &flag);
            if (rc != TR_TICK_OK)
                return rc;
            if (!flag)
                return TR_TICK_OK;
            rc = apply_item_time_mul(p, item, p->tile_speed);
            if (rc != TR_TICK_OK)
                return rc;
            return place_it_after(sim, p, item, tile_to_create, -1);
        }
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
            if (p->auto_paint && p->builder_acc_status[3] == 0) {
                rc = tr_player_try_painting(sim, p, num, num2, 1, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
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
    int can_use;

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
    can_use = 1;
    if (p->builder_acc_status[10] == 0 && tile_wall(sim, tx, ty) > 0) {
        rc = try_replacing_walls(sim, p, it, can_use, &can_use);
        if (rc != TR_TICK_OK)
            return rc;
        if (!can_use)
            return TR_TICK_OK;
    }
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
        if (p->auto_paint && p->builder_acc_status[3] == 0) {
            rc = tr_player_try_painting(sim, p, tx, ty, 1, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int place_paintbrush(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            const tr_tick_item_t *it)
{
    int32_t tx;
    int32_t ty;

    /* PlaceThing_Paintbrush Player.cs 34517. */
    if ((it->type != 1071 && it->type != 1543)
        || !in_place_range(sim, p, it))
        return TR_TICK_OK;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (!tile_in(sim, tx, ty) || !tile_active(sim, tx, ty))
        return TR_TICK_OK;
    p->cursor_item_icon_enabled = 1;
    if (p->item_time == 0 && p->item_animation > 0 && p->control_use_item)
        return tr_player_try_painting(sim, p, tx, ty, 0, 1);
    return TR_TICK_OK;
}

static int place_paint_roller(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              const tr_tick_item_t *it)
{
    int32_t tx;
    int32_t ty;

    /* PlaceThing_PaintRoller Player.cs 34503. */
    if ((it->type != 1072 && it->type != 1544)
        || !in_place_range(sim, p, it))
        return TR_TICK_OK;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (!tile_in(sim, tx, ty) || tile_wall(sim, tx, ty) <= 0)
        return TR_TICK_OK;
    p->cursor_item_icon_enabled = 1;
    if (p->item_time == 0 && p->item_animation > 0 && p->control_use_item)
        return tr_player_try_painting(sim, p, tx, ty, 1, 1);
    return TR_TICK_OK;
}

static int scraper_long_moss(tr_tick_sim_t *sim, tr_tick_player_t *p, const tr_tick_item_t *it,
                             int32_t x, int32_t y)
{
    /* Player.PlaceThing_PaintScrapper_LongMoss Player.cs 34448-34490. */
    int32_t frame_x;
    int32_t slot = 0;
    int rc;

    if (tile_type(sim, x, y) != 184)
        return TR_TICK_OK;
    p->cursor_item_icon_enabled = 1;
    if (!(p->item_time == 0 && p->item_animation > 0 && p->control_use_item))
        return TR_TICK_OK;
    frame_x = (int32_t)sim->ck->world.state[tile_id(sim, x, y)].frame_x;
    rc = tr_tick_kill_tile(sim, x, y);
    if (rc != TR_TICK_OK)
        return rc;
    if (tile_active(sim, x, y))
        return TR_TICK_OK;
    rc = apply_item_time_mul(p, it, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_rng_next_max(&sim->main_rand, 9, 34465u) == 0) {
        int32_t type = 4349 + frame_x / 22;
        switch (frame_x / 22) {
        case 6: type = 4377; break;
        case 7: type = 4378; break;
        case 8: type = 4389; break;
        case 9: type = 5127; break;
        case 10: type = 5128; break;
        default: break;
        }
        rc = tr_item_new_item(sim, x * 16, y * 16, 16, 16, type, 1, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int place_paint_scrapper(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *it)
{
    int32_t tx;
    int32_t ty;
    int vis_tile;
    int vis_wall;
    int hit;
    int rc;
    uint8_t vis;

    /* PlaceThing_PaintScrapper Player.cs 34432. */
    if (!tr_item_sets_is_paint_scraper(it->type)
        || !in_place_range(sim, p, it))
        return TR_TICK_OK;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (!tile_in(sim, tx, ty))
        return TR_TICK_OK;
    vis = sim->ck->world.visibility[tile_id(sim, tx, ty)];
    vis_tile = ((vis & TR_VIS_TILE_INVISIBLE) || (vis & TR_VIS_TILE_FULLBRIGHT))
        ? 1 : 0;
    vis_wall = ((vis & TR_VIS_WALL_INVISIBLE) || (vis & TR_VIS_WALL_FULLBRIGHT))
        ? 1 : 0;
    /* TryScrapping (34492-34505), then LongMoss (34444). */
    if (!((tile_wall(sim, tx, ty) > 0
           && (wall_color(sim, tx, ty) > 0 || vis_wall))
          || (tile_active(sim, tx, ty)
              && (tile_color(sim, tx, ty) > 0 || vis_tile))))
        return scraper_long_moss(sim, p, it, tx, ty);
    p->cursor_item_icon_enabled = 1;
    if (!(p->item_time == 0 && p->item_animation > 0 && p->control_use_item))
        return scraper_long_moss(sim, p, it, tx, ty);
    /* Player.cs 34496-34499. */
    rc = paint_tile(sim, tx, ty, 0, &hit);
    if (rc != TR_TICK_OK)
        return rc;
    if (!hit) {
        rc = coat_tile_or_wall(sim, tx, ty, 0, 0, &hit);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (hit) {
        rc = apply_item_time_mul(p, it, p->tile_speed);
        if (rc != TR_TICK_OK)
            return rc;
        return scraper_long_moss(sim, p, it, tx, ty);
    }
    rc = paint_wall(sim, tx, ty, 0, &hit);
    if (rc != TR_TICK_OK)
        return rc;
    if (!hit) {
        rc = coat_tile_or_wall(sim, tx, ty, 0, 1, &hit);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (hit) {
        rc = apply_item_time_mul(p, it, p->wall_speed);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return scraper_long_moss(sim, p, it, tx, ty);
}

static int place_lock_chest(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    int32_t tx;
    int32_t ty;
    int32_t type;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int32_t j;
    size_t id;

    /* PlaceThing_LockChest Player.cs 34255. Chest.Lock Chest.cs 604. */
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (!tile_active(sim, tx, ty) || it->type != 5328)
        return TR_TICK_OK;
    type = (int32_t)tile_type(sim, tx, ty);
    if (!tr_tile_sets_is_acontainer(type) || !in_place_range(sim, p, it))
        return TR_TICK_OK;
    if (p->item_time != 0 || p->item_animation <= 0 || !p->control_use_item)
        return TR_TICK_OK;
    num = (int32_t)sim->ck->world.state[tile_id(sim, tx, ty)].frame_x / 36;
    /* Player.cs 34266-34289: other container types fall through. */
    if (type == 21) {
        switch (num) {
        case 1: case 3: case 18: case 19: case 20: case 21: case 22:
        case 35: case 37: case 39:
            break;
        default:
            return TR_TICK_OK;
        }
    } else if (type == 467 && num != 12) {
        return TR_TICK_OK;
    }
    if (it->stack <= 0)
        return TR_TICK_OK;
    num2 = (int32_t)sim->ck->world.state[tile_id(sim, tx, ty)].frame_x / 18;
    while (num2 > 1)
        num2 -= 2;
    num2 = tx - num2;
    num3 = ty - (int32_t)sim->ck->world.state[tile_id(sim, tx, ty)].frame_y / 18;
    /* Chest.Lock Chest.cs 604-678. A missing Main.tile is false. */
    if (!tile_in(sim, num2, num3) || !tile_in(sim, num2 + 1, num3 + 1))
        return TR_TICK_OK;
    {
        int32_t ltype = (int32_t)tile_type(sim, num2, num3);
        int32_t lnum = (int32_t)sim->ck->world.state[tile_id(sim, num2, num3)].frame_x / 36;
        int32_t add = 0;

        if (ltype == 21) {
            switch (lnum) {
            case 1: case 3: case 35: case 37: case 39:
                add = 36;
                break;
            case 18: case 19: case 20: case 21: case 22:
                if (!sim->world.npc_downed_plant_boss)
                    return TR_TICK_OK;
                add = 180;
                break;
            default:
                return TR_TICK_OK;
            }
        } else if (ltype == 467) {
            if (lnum != 12 || !sim->world.npc_downed_plant_boss)
                return TR_TICK_OK;
            /* AchievementsHelper.NotifyProgressionEvent is client-side. */
            add = 36;
        }
        /* Sound culled under dedServ. */
        for (i = num2; i <= num2 + 1; i++) {
            for (j = num3; j <= num3 + 1; j++) {
                if (!tile_in(sim, i, j))
                    continue;
                id = tile_id(sim, i, j);
                if ((int32_t)sim->ck->world.tile_type[id] == ltype && add != 0) {
                    sim->ck->world.state[id].frame_x =
                        (int16_t)(sim->ck->world.state[id].frame_x + add);
                    tr_tick_mark_tile_dirty(sim->ck, i, j);
                }
            }
        }
    }
    it->stack--;
    if (it->stack <= 0)
        tr_item_construct_new(it);
    return TR_TICK_OK;
}

static int place_cannon_ball(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_tick_item_t *it)
{
    /* PlaceThing_CannonBall Player.cs 34426-34434; ShootFromCannon Player.cs 34615-34650. */
    int32_t x = sim->world.player_tile_target_x;
    int32_t y = sim->world.player_tile_target_y;
    int32_t num = 0;
    int32_t num2;
    int32_t num3;
    int32_t num4 = 0;
    int32_t num5 = 0;
    int32_t num6;
    int rc;

    if ((it->type != 929 && it->type != 1338 && it->type != 1345) || !in_place_range(sim, p, it))
        return TR_TICK_OK;
    if (!tile_in(sim, x, y) || !tile_active(sim, x, y) || tile_type(sim, x, y) != 209)
        return TR_TICK_OK;
    num2 = (int32_t)sim->ck->world.state[tile_id(sim, x, y)].frame_x / 72;
    if (num2 == 0 && it->type == 929)
        num = 1;
    else if (num2 == 1 && it->type == 1338)
        num = 2;
    else if (num2 == 2 && it->type == 1345)
        num = 3;
    if (num <= 0 || (num == 2 && !tr_world_bunny_cannon_can_fire(sim)))
        return TR_TICK_OK;
    p->cursor_item_icon_enabled = 1;
    if (!(p->item_time == 0 && p->item_animation > 0 && p->control_use_item))
        return TR_TICK_OK;
    num3 = (int32_t)sim->ck->world.state[tile_id(sim, x, y)].frame_x / 18;
    while (num3 >= 4) {
        num4++;
        num3 -= 4;
    }
    num3 = x - num3;
    for (num6 = (int32_t)sim->ck->world.state[tile_id(sim, x, y)].frame_y / 18; num6 >= 3;
         num6 -= 3)
        num5++;
    num6 = y - num6;
    rc = apply_item_time_mul(p, it, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_world_shoot_from_cannon(sim, num3, num6, num5, num, it->damage, 8.0f,
                                      sim->world.my_player);
}

static void xmas_field(int32_t obj, int32_t *shift, int32_t *width)
{
    /* WorldGen.checkXmasTreeDrop / setXmasTree WorldGen.cs 28520-28740: the
     * top-left frameY packs star (bits 0-2), garland (3-5), bulb (6-9) and
     * light (10-13). */
    static const int32_t k_shift[4] = { 0, 3, 6, 10 };
    static const int32_t k_width[4] = { 3, 3, 4, 4 };
    *shift = k_shift[obj];
    *width = k_width[obj];
}

static int place_xmas_tree_tops(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_tick_item_t *it)
{
    /* PlaceThing_XMasTreeTops Player.cs 34351-34424. */
    int32_t tx = sim->world.player_tile_target_x;
    int32_t ty = sim->world.player_tile_target_y;
    int32_t type = it->type;
    int32_t obj;
    int32_t base;
    int32_t ox;
    int32_t oy;
    int32_t shift;
    int32_t width;
    int32_t cur;
    int16_t fy;
    int32_t slot = 0;
    int rc;

    if (type < 1874 || type > 1905 || !tile_in(sim, tx, ty) || !tile_active(sim, tx, ty)
        || tile_type(sim, tx, ty) != 171 || !in_place_range(sim, p, it)
        || p->item_time != 0 || p->item_animation <= 0 || !p->control_use_item)
        return TR_TICK_OK;
    if (type <= 1877) {
        obj = 0; base = 1874;
    } else if (type <= 1883) {
        obj = 1; base = 1878;
    } else if (type <= 1894) {
        obj = 2; base = 1884;
    } else {
        obj = 3; base = 1895;
    }
    type -= base - 1;
    ox = tx;
    oy = ty;
    if (sim->ck->world.state[tile_id(sim, tx, ty)].frame_x < 10) {
        ox -= sim->ck->world.state[tile_id(sim, tx, ty)].frame_x;
        oy -= sim->ck->world.state[tile_id(sim, tx, ty)].frame_y;
    }
    if (!tile_in(sim, ox, oy))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "xmas tree origin Player.cs 34358");
    xmas_field(obj, &shift, &width);
    fy = sim->ck->world.state[tile_id(sim, ox, oy)].frame_y;
    cur = ((int32_t)fy >> shift) & ((1 << width) - 1);
    if ((cur > 0 ? cur : -1) == type)
        return TR_TICK_OK;
    rc = apply_item_time_mul(p, it, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    /* dropXmasTree WorldGen.cs 28590-28665. */
    if (cur > 0) {
        rc = tr_item_new_item(sim, tx * 16, ty * 16, 16, 16, base + cur - 1, 1, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* setXmasTree WorldGen.cs 28667-28740. */
    fy = (int16_t)(((int32_t)fy & ~(((1 << width) - 1) << shift))
                   | ((type & ((1 << width) - 1)) << shift));
    sim->ck->world.state[tile_id(sim, ox, oy)].frame_y = fy;
    tr_tick_mark_tile_dirty(sim->ck, ox, oy);
    return TR_TICK_OK;
}

static int32_t ex_rand(tr_tick_sim_t *sim, int32_t n, uint32_t site)
{
    return tr_rng_next_max(&sim->main_rand, n, site);
}

static int32_t ex_range(tr_tick_sim_t *sim, int32_t lo, int32_t hi, uint32_t site)
{
    return tr_rng_next_range(&sim->main_rand, lo, hi, site);
}

static void ex_bonus(tr_tick_sim_t *sim, int32_t *num9)
{
    /* The shared 20/30/40/50/60 bonus tail. Player.cs 34851-34864. */
    static const int32_t k_den[5] = { 20, 30, 40, 50, 60 };
    int32_t k;
    for (k = 0; k < 5; k++) {
        if (ex_rand(sim, k_den[k], 34851u) == 0)
            *num9 += ex_range(sim, 0, k + 2, 34852u);
    }
}

static void ex_coins(tr_tick_sim_t *sim, int32_t plat, int32_t gold, int32_t silver,
                     int32_t pc, int32_t gc, int32_t sc, int32_t cc, int32_t *num8,
                     int32_t *num9)
{
    /* The coin ladders Player.cs 34714-34780 / 34881-34950. plat/gold/silver
     * are the odds, pc..cc the per-roll denominators. */
    int32_t k;
    if (ex_rand(sim, plat, 34714u) == 0) {
        *num8 = 74;
        for (k = 0; k < (pc == 14 ? 3 : 5); k++) {
            if (ex_rand(sim, pc, 34716u) == 0)
                *num9 += ex_range(sim, 0, pc == 14 ? 2 : 3, 34717u);
        }
    } else if (ex_rand(sim, gold, 34726u) == 0) {
        *num8 = 73;
        for (k = 0; k < 5; k++) {
            if (ex_rand(sim, gc, 34728u) == 0)
                *num9 += ex_range(sim, 1, k == 4 ? 20 : 21, 34729u);
        }
    } else if (ex_rand(sim, silver, 34744u) == 0) {
        *num8 = 72;
        for (k = 0; k < 4; k++) {
            if (ex_rand(sim, sc, 34746u) == 0)
                *num9 += ex_range(sim, 5, k == 3 ? 25 : 26, 34747u);
        }
    } else {
        *num8 = 71;
        for (k = 0; k < 4; k++) {
            if (ex_rand(sim, cc, 34759u) == 0)
                *num9 += ex_range(sim, 10, k == 3 ? 25 : 26, 34760u);
        }
    }
}

static int extractinator_use(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t extract_type,
                             int32_t block_type)
{
    /* Player.ExtractinatorUse Player.cs 34649-35056; DropItemFromExtractinator
     * 35058-35068 (Main.SmartCursorIsUsed and gamepad are false). */
    static const int32_t k_moss[5] = { 4349, 4350, 4351, 4352, 4353 };
    static const int32_t k_rare_moss[5] = { 4354, 4389, 4377, 5127, 4378 };
    static const int32_t k_gems[6] = { 181, 180, 177, 179, 178, 182 };
    static const int32_t k_ore14[14] = { 12, 11, 14, 13, 699, 700, 701, 702, 364, 1104, 365,
                                         1105, 366, 1106 };
    int32_t num = 5000;
    int32_t num2 = 25;
    int32_t num3 = 50;
    int32_t num4 = -1;
    int32_t num5 = -1;
    int32_t num6 = -1;
    int32_t num7 = 1;
    int32_t num8 = -1;
    int32_t num9 = 1;
    float mx;
    float my;
    int32_t slot = 0;

    switch (extract_type) {
    case 3347:
        num /= 3;
        num2 *= 2;
        num3 = 20;
        num4 = 10;
        break;
    case 2337:
        num = num2 = num3 = num4 = -1;
        num5 = 1;
        num7 = -1;
        break;
    case 4354:
        num = num2 = num3 = num4 = num5 = num7 = -1;
        num6 = 1;
        break;
    default:
        break;
    }
    if (num4 != -1 && ex_rand(sim, num4, 34694u) == 0) {
        num8 = 3380;
        if (ex_rand(sim, 5, 34696u) == 0)
            num9 += ex_rand(sim, 2, 34697u);
        if (ex_rand(sim, 10, 34699u) == 0)
            num9 += ex_rand(sim, 3, 34700u);
        if (ex_rand(sim, 15, 34702u) == 0)
            num9 += ex_rand(sim, 4, 34703u);
    } else if (num7 != -1 && ex_rand(sim, 2, 34705u) == 0) {
        ex_coins(sim, 12000, 800, 60, 14, 6, 4, 3, &num8, &num9);
    } else if (num != -1 && ex_rand(sim, num, 34769u) == 0) {
        num8 = 1242;
    } else if (num5 != -1) {
        if (ex_rand(sim, 4, 34773u) != 1)
            num8 = 2674;
        else if (ex_rand(sim, 3, 34773u) != 1)
            num8 = 2006;
        else
            num8 = ex_rand(sim, 3, 34773u) == 1 ? 2675 : 2002;
    } else if (num6 != -1 && block_type == 642) {
        if (ex_rand(sim, 10, 34776u) == 1)
            num8 = k_rare_moss[ex_rand(sim, 5, 34777u)];
        else
            num8 = k_moss[ex_rand(sim, 5, 34796u)];
    } else if (num6 != -1) {
        num8 = k_moss[ex_rand(sim, 5, 34817u)];
    } else if (num2 != -1 && ex_rand(sim, num2, 34834u) == 0) {
        num8 = k_gems[ex_rand(sim, 6, 34835u)];
        ex_bonus(sim, &num9);
    } else if (num3 != -1 && ex_rand(sim, num3, 34871u) == 0) {
        num8 = 999;
        ex_bonus(sim, &num9);
    } else if (ex_rand(sim, 3, 34888u) == 0) {
        ex_coins(sim, 5000, 400, 30, 10, 5, 3, 2, &num8, &num9);
    } else if (block_type == 642) {
        num8 = k_ore14[ex_rand(sim, 14, 34953u)];
        ex_bonus(sim, &num9);
    } else {
        num8 = k_ore14[ex_rand(sim, 8, 35014u)];
        ex_bonus(sim, &num9);
    }
    /* ItemLoader.ExtractinatorUse: no mods. */
    if (num8 <= 0)
        return TR_TICK_OK;
    mx = (float)sim->world.mouse_x;
    my = (float)sim->world.mouse_y;
    if (sim->world.my_player >= 0 && sim->world.my_player < TR_TICK_SIM_PLAYER_CAP
        && sim->players[sim->world.my_player].grav_dir == -1.0f)
        my = (float)sim->world.screen_height - my;
    mx += sim->world.screen_position.x;
    my += sim->world.screen_position.y;
    (void)p;
    return tr_item_new_item(sim, (int32_t)mx, (int32_t)my, 1, 1, num8, num9, -1, &slot);
}

static int place_item_in_extractinator(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       tr_tick_item_t *it)
{
    /* PlaceThing_ItemInExtractinator Player.cs 34312-34340. */
    int32_t tx = sim->world.player_tile_target_x;
    int32_t ty = sim->world.player_tile_target_y;
    int32_t t;
    int32_t mode;
    int rc;

    if (!tile_in(sim, tx, ty) || !tile_active(sim, tx, ty) || !in_place_range(sim, p, it)
        || p->item_time != 0 || p->item_animation <= 0 || !p->control_use_item)
        return TR_TICK_OK;
    t = (int32_t)tile_type(sim, tx, ty);
    if (t == 642)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Chlorophyte Extractinator ItemTrader Player.cs:34322");
    mode = tr_item_sets_extractinator_mode(it->type);
    if (mode < 0 || t != 219)
        return TR_TICK_OK;
    rc = apply_item_time_mul(p, it, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    return extractinator_use(sim, p, mode, t);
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
    rc = place_paintbrush(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = place_paint_roller(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = place_paint_scrapper(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = place_cannon_ball(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = place_xmas_tree_tops(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = place_item_in_extractinator(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = place_lock_chest(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->no_building)
        return TR_TICK_OK;
    rc = place_tiles(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    return place_walls(sim, p);
}
