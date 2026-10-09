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

static int custom_place(int32_t type)
{
    /* TileObjectData.CustomPlace. StyleTorch UsesCustomCanPlace is false. */
    switch (type) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 19:
    case 30:
    case 51:
    case 191:
    case 213:
    case 373:
    case 374:
    case 375:
    case 461:
    case 314: /* Minecart track: no TileObjectData */
        return 0;
    default:
        return -1;
    }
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
            (void)tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            (void)tr_npc_dust_scale_mul(sim, ds, 1.2f);
        } else {
            (void)tr_npc_dust_scale_mul(sim, ds, 0.5f);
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

static tr_ck_value_t s_coating_items[2];

static int set_coating_colors(tr_tick_sim_t *sim, const uint8_t old[2][3], int nold)
{
    /* WorldGen._coatingColors is a static List<Color> the checkpoint keeps
     * (WorldGen.cs 29777-29790): Clear, then the tile's coatings. */
    tr_ck_field_t *f = NULL;
    tr_ck_value_t *list;
    int k;

    for (k = 0; k < TR_TICK_BIN_SECTION_COUNT && !f; k++)
        f = tr_ck_section_field_fast(&sim->ck->bin_section[k], "WorldGen._coatingColors");
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "WorldGen._coatingColors missing");
    list = &f->value;
    if (list->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "WorldGen._coatingColors kind %d",
                                (int)list->kind);
    for (k = 0; k < nold; k++) {
        memset(&s_coating_items[k], 0, sizeof(s_coating_items[k]));
        s_coating_items[k].kind = TR_CK_KIND_COLOR;
        s_coating_items[k].u.color.r = old[k][0];
        s_coating_items[k].u.color.g = old[k][1];
        s_coating_items[k].u.color.b = old[k][2];
        s_coating_items[k].u.color.a = 255;
    }
    list->n = nold;
    list->u.seq.items = nold > 0 ? s_coating_items : NULL;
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
            (void)tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            (void)tr_npc_dust_scale_mul(sim, ds, 1.2f);
        } else {
            (void)tr_npc_dust_scale_mul(sim, ds, 0.5f);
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

static int try_painting(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x,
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
        rc = try_painting(sim, p, tx, ty, 0, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->auto_actuator && p->builder_acc_status[2] == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AutoPaintAndActuate actuator Player.cs:33502");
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

static void reset_object_preview(tr_tick_sim_t *sim)
{
    /* TileObject.objectPreview.Reset TileObjectPreviewData.cs 138. */
    sim->world.tile_object_object_preview.active = 0;
    sim->world.tile_object_object_preview.coordinates.x = 0;
    sim->world.tile_object_object_preview.coordinates.y = 0;
    sim->world.tile_object_object_preview.object_start.x = 0;
    sim->world.tile_object_object_preview.object_start.y = 0;
    sim->world.tile_object_object_preview.percent_valid = 0.0f;
    sim->world.tile_object_object_preview.type = 0;
    sim->world.tile_object_object_preview.style = 0;
    sim->world.tile_object_object_preview.alternate = -1;
    sim->world.tile_object_object_preview.random = -1;
    sim->world.tile_object_object_preview.size.x = 0;
    sim->world.tile_object_object_preview.size.y = 0;
}

static int replace_tile_is_valid_solid(const tr_tick_sim_t *sim, int32_t type)
{
    /* WorldGen.ReplaceTile_IsValidSolid WorldGen.cs 45524. */
    if (type_solid(sim, type) && !type_solid_top(sim, type)) {
        if (!type_rope(sim, type))
            return type_frame_important(sim, type) ? 0 : 1;
        return 1;
    }
    return 0;
}

static int would_tile_replacement_work(const tr_tick_sim_t *sim,
                                       int32_t attempting, int32_t occ)
{
    int flag;
    int flag2;
    int flag3;
    int num;
    int flag4;
    int flag5;
    int flag6;

    /* WorldGen.WouldTileReplacementWork WorldGen.cs 45494. */
    if (attempting < 0 || attempting >= TR_TILE_TABLE_CAP)
        return 0;
    if (tr_tile_sets_conversion_grass(attempting) || attempting == 633)
        return 0;
    flag = (!replace_tile_is_valid_solid(sim, attempting)
            || !replace_tile_is_valid_solid(sim, occ)) ? 1 : 0;
    flag2 = (!tr_tile_sets_torch(attempting) || !tr_tile_sets_torch(occ)) ? 1 : 0;
    flag3 = (!tr_tile_sets_campfire(attempting)
             || !tr_tile_sets_campfire(occ)) ? 1 : 0;
    num = (!tr_tile_sets_platforms(attempting)
           || !tr_tile_sets_platforms(occ)) ? 1 : 0;
    flag4 = ((!replace_tile_is_valid_solid(sim, attempting)
              && !tr_tile_sets_platforms(attempting))
             || (!replace_tile_is_valid_solid(sim, occ)
                 && !tr_tile_sets_platforms(occ))) ? 1 : 0;
    flag5 = (!tr_tile_sets_basic_chest(attempting)
             || !tr_tile_sets_basic_chest(occ)) ? 1 : 0;
    flag6 = (!tr_tile_sets_basic_dresser(attempting)
             || !tr_tile_sets_basic_dresser(occ)) ? 1 : 0;
    return !(num && flag2 && flag3 && flag && flag4 && flag5 && flag6);
}

static int check_specific_block_swap(const tr_tick_sim_t *sim, int32_t placing,
                                     int32_t occ)
{
    int flag2;

    /* PlaceThing_CheckSpecificValidtyCaseForBlockSwap Player.cs 33092. */
    flag2 = (tr_tile_sets_falling(occ) && !tr_tile_sets_falling(placing)) ? 1 : 0;
    if (flag2) {
        /* GetBestPickaxe pick>=110 clears flag2. Loadout pickaxes are copper. */
        flag2 = 1;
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
    if (using_biome_torches(p) && create == 215)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BiomeCampfirePlaceStyle Player.cs:33007");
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
    if (!check_specific_block_swap(sim, create, occ))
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
    if (!would_tile_replacement_work(sim, create, occ))
        return TR_TICK_OK;
    *out = 1;
    return TR_TICK_OK;
}

static int try_replacing_tiles(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               const tr_tick_item_t *it, int can_use, int *out)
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
        reset_object_preview(sim);
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (p->control_use_item && can_use && tile_active(sim, tx, ty)
        && p->item_animation > 0 && p->item_time == 0 && valid)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TryReplacingTiles pickaxe Player.cs:32937");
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
        return try_painting(sim, p, tx, ty, 1, 0);
    return TR_TICK_OK;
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BlockPlacement createTile %d Player.cs:33886",
                                (int)create);
    } else if (create == 227) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BlockPlacement createTile 227 Player.cs:33894");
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BlockPlacement createTile %d Player.cs:33909",
                                (int)create);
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BlockPlacement createTile %d Player.cs:33979",
                                (int)create);
    } else if (create == 419) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BlockPlacement createTile 419 Player.cs:33983");
    } else if (create == 13 || create == 29 || create == 33 || create == 49
               || create == 50 || create == 103) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BlockPlacement createTile %d Player.cs:33987",
                                (int)create);
    } else if (create == 275 || create == 276 || create == 277) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BlockPlacement createTile %d Player.cs:33991",
                                (int)create);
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
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Staff of Regrowth herb Player.cs:34031");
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
            if (sim->world.tile_alch[(int32_t)tile_type(sim, tx, ty)])
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED IsHarvestableHerbWithSeed Player.cs:34063");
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
    int32_t cache;

    /* PlaceThing_Tiles_PlaceIt Player.cs 33131. newObjectType false. */
    style = it->place_style;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (it->create_tile == 36 || it->create_tile == 212
        || it->create_tile == 141 || it->create_tile == 128
        || it->create_tile == 269 || it->create_tile == 334
        || it->create_tile == 241 || it->create_tile == 35 || it->create_tile == 129)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED GetLegacyTileStyle Player.cs:33385");
    /* GetLegacyTileStyle Player.cs:33410. */
    if (it->create_tile == 314 && style == 2 && p->direction == 1)
        style++;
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
    if (tile_to_create == 15)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SpinChairs/Beds Player.cs:33163");
    if (tile_to_create == 79 || tile_to_create == 90) {
        /* PlaceThing_Tiles_PlaceIt_SpinBedsAndBaths Player.cs 33701.
         * netMode 0: SendTileSquare is a no-op. */
    }
    if (it->create_tile == 3) {
        if (it->type == 4041) {
            static const int32_t k_styles[3] = { 9, 16, 20 };
            int32_t pick;

            pick = tr_rng_next_max(&sim->main_rand, 3, TR_PLACE_FLOWER_STYLE);
            sim->ck->world.state[tile_id(sim, tx, ty)].frame_x =
                (int16_t)(k_styles[pick] * 18);
            tr_tick_mark_tile_dirty(sim->ck, tx, ty);
        } else if ((it->type >= 4041 && it->type <= 4047) || it->type == 4241) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AdjustPlants Player.cs:33731");
        }
    }
    if (it->create_tile == 137)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SpinTraps Player.cs:33721");
    if (it->create_tile == 419)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TriggerLogicLamp Player.cs:33691");
    /* PlaceThing_Tiles_PlaceIt_SpinSmartPlatform Player.cs 33526.
     * Main.SmartCursorIsUsed is false on the dedicated step. */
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

static int check_wand_usability(const tr_tick_player_t *p,
                                const tr_tick_item_t *it, int can_use)
{
    int32_t wand;
    int32_t i;

    /* PlaceThing_Tiles_CheckWandUsability Player.cs 34231. */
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

    /* PlaceThing_Tiles_CheckRopeUsability Player.cs 34202. */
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
    int custom;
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
        if (tr_tile_object_supported(tile_to_create)) {
            /* TileObjectData.CustomPlace newObjectType branch Player.cs 32876. */
            int flag = 0;
            rc = tr_player_place_tile_object(sim, p, item, tile_to_create,
                                             item->place_style, &flag);
            if (rc != TR_TICK_OK)
                return rc;
            if (flag)
                return apply_item_time_mul(p, item, p->tile_speed);
            return TR_TICK_OK;
        }
        custom = custom_place(tile_to_create);
        if (custom < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED CustomPlace/PlaceTile type %d Player.cs:32871",
                                    (int)tile_to_create);
        if (custom && tile_to_create != 82 && tile_to_create != 227)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED CustomPlace/PlaceTile type %d Player.cs:32871",
                                    (int)tile_to_create);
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
                rc = try_painting(sim, p, num, num2, 1, 0);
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
            rc = try_painting(sim, p, tx, ty, 1, 0);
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
        return try_painting(sim, p, tx, ty, 0, 1);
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
        return try_painting(sim, p, tx, ty, 1, 1);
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
    if (type == 21) {
        switch (num) {
        case 1:
        case 3:
        case 18:
        case 19:
        case 20:
        case 21:
        case 22:
        case 35:
        case 37:
        case 39:
            break;
        default:
            return TR_TICK_OK;
        }
        if ((num == 18 || num == 19 || num == 20 || num == 21 || num == 22)
            && !sim->world.npc_downed_plant_boss)
            return TR_TICK_OK;
    } else if (type == 467) {
        if (num != 12)
            return TR_TICK_OK;
        if (!sim->world.npc_downed_plant_boss)
            return TR_TICK_OK;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlaceThing_LockChest type %d Player.cs:34265",
                                (int)type);
    }
    if (it->stack <= 0)
        return TR_TICK_OK;
    num2 = (int32_t)sim->ck->world.state[tile_id(sim, tx, ty)].frame_x / 18;
    while (num2 > 1)
        num2 -= 2;
    num2 = tx - num2;
    num3 = ty - (int32_t)sim->ck->world.state[tile_id(sim, tx, ty)].frame_y / 18;
    if (!tile_in(sim, num2, num3) || !tile_in(sim, num2 + 1, num3 + 1))
        return TR_TICK_OK;
    /* Chest.Lock gold/shadow: frameX += 36. Sound culled. */
    if (type == 21 && (num == 1 || num == 3 || num == 35 || num == 37
                       || num == 39)) {
        for (i = num2; i <= num2 + 1; i++) {
            for (j = num3; j <= num3 + 1; j++) {
                if (!tile_in(sim, i, j))
                    continue;
                id = tile_id(sim, i, j);
                if ((int32_t)sim->ck->world.tile_type[id] == type)
                    sim->ck->world.state[id].frame_x =
                        (int16_t)(sim->ck->world.state[id].frame_x + 36);
                tr_tick_mark_tile_dirty(sim->ck, i, j);
            }
        }
        it->stack--;
        if (it->stack <= 0)
            tr_item_construct_new(it);
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Chest.Lock style %d Chest.cs:628",
                            (int)num);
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
