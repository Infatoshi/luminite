#include "terraria/worldgen_tile_core.h"

#include <stdio.h>
#include <string.h>

#include "terraria/collision_query.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_pass_089_jungle_plants.h"
#include "terraria/worldgen_check_3x2.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_minecart.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_rules.h"

int tr_worldgen_tile_break_item(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                int32_t width, int32_t height, int32_t type);
int tr_worldgen_weapons_rack_te(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
int tr_worldgen_pot_break(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t x2,
                          int32_t y2, int32_t style, int32_t type);
int tr_worldgen_orb_smash_drops(tr_worldgen_sim_t *sim, int32_t origin_x,
                                int32_t origin_y, int crimson);
int tr_worldgen_plantera_bulb_spawn(tr_worldgen_sim_t *sim, int32_t i,
                                    int32_t j);

/* Strong definition is tick_worldgen.c. Worldgen-only links use the weak
 * stub in pass_015_support.c. */
void tr_tick_dirty_xy(int32_t x, int32_t y);

/* Strong definition is tick_worldgen.c (TileObject and Main.chest live on
 * the tick sim). Worldgen-only links fail closed. */
__attribute__((weak))
int tr_worldgen_tile_object_hook(tr_worldgen_sim_t *sim, int op, int32_t x, int32_t y,
                                 int32_t type, int32_t style, int32_t dir,
                                 int32_t random, int32_t *result)
{
    (void)sim; (void)op; (void)x; (void)y; (void)type; (void)style; (void)dir;
    (void)random;
    *result = -1;
    return TR_WG_ERR_UNIMPLEMENTED;
}

/* WorldGen.PlantSeaOat for PlaceTile 529. Strong definition is
 * tick_worldgen.c (tr_tick_plant_sea_oat); pass 99 plants with its own
 * copy, so worldgen-only links fail closed here. */
__attribute__((weak))
int tr_worldgen_place_tile_sea_oat(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                   int *planted)
{
    (void)sim; (void)x; (void)y;
    *planted = 0;
    return TR_WG_ERR_UNIMPLEMENTED;
}

/* Strong definition is tick_worldgen.c. Worldgen has no players. */
__attribute__((weak))
int tr_tick_wg_copy_players(tr_cq_entity_t *dst, int32_t cap)
{
    (void)dst;
    (void)cap;
    return 0;
}

/* Strong definition is tick_worldgen.c: the tick sim's NPCs, or -1 when no
 * tick sim is attached (worldgen uses its own NPC table). */
__attribute__((weak))
int tr_tick_wg_copy_npcs(tr_cq_entity_t *dst, int32_t cap)
{
    (void)dst;
    (void)cap;
    return -1;
}

static void dirty_id(const tr_world_t *w, size_t id)
{
    int32_t h;

    if (!w)
        return;
    h = w->height;
    if (h <= 0)
        return;
    tr_tick_dirty_xy((int32_t)(id / (size_t)h), (int32_t)(id % (size_t)h));
}

enum {
    SITE_TF_FRAME_NUMBER = 5720,
    SITE_PT_TIGHT_SMALL = 5721,
    SITE_PT_TIGHT_VAR = 5722,
    SITE_PO_485_MAIN = 5723,
    SITE_PT_DOOR = 5724,
    SITE_PT_EXPOSED_GEM_FRAME_Y = 5725,
    SITE_TF_EXPOSED_GEM_VAR = 5726,
    SITE_PT_POT_FRAME = 5727,
    SITE_PT_SUNFLOWER_STYLE = 5728,
    SITE_PT_SUNFLOWER_RAND = 5729,
    SITE_TF_MOSS_VAR = 5730,
    SITE_CP_POT_GORE = 5731,
    SITE_PT_FLOWER_VINE = 5732,
    SITE_PT_FLOWER_TALL = 5733,
    SITE_PT_FLOWER_TALL_EVIL = 5734,
    SITE_PT_FLOWER_MED = 5735,
    SITE_PT_FLOWER_PLANTER = 5736,
    SITE_PT_FLOWER_PLANTER_EXTRA = 5737,
    SITE_PT_FLOWER_SHORT = 5738,
    SITE_PT_FLOWER_MED_LIST = 5739,
    SITE_PT_FLOWER_MED_201 = 5740,
    SITE_PT_FLOWER_MED_637 = 5741,
    SITE_PT_CHECK2X1_DROP = 5742,
    SITE_PT_JUNGLE_THORN = 5743,
    SITE_PT_JUNGLE_RARE1 = 5744,
    SITE_PT_JUNGLE_RARE2 = 5745,
    SITE_PT_JUNGLE_STYLE = 5746,
    SITE_PT_JUNGLE_STYLE_SUB = 5747,
    SITE_PT_JUNGLE_STYLE_2 = 5748,
    SITE_PT_JUNGLE_STYLE_13 = 5749,
    SITE_PT_JUNGLE_BASIC = 5750,
    SITE_PT_MUSHROOM_FRAME = 5751,
    SITE_PT_CATTAIL_SLOPE = 5752,
    SITE_PT_CATTAIL_GROW = 5753,
    SITE_PT_CATTAIL_GROW_FX = 5754,
    SITE_PT_CATTAIL_GROW_3 = 5755,
    SITE_PT_CHECK_CATTAIL = 5756,
    SITE_PT_MOSS_PLANT_FRAME_Y = 5757,
    SITE_PT_CORAL_FRAME = 5758,
    SITE_PT_SEASHELL_FRAME = 5759,
    SITE_TF_MUSHROOM_STEM = 5760,
    SITE_TF_SELF_FRAME_8WAY = 5799,
    TR_TILE_CLOSED_DOOR = 10,
    /* WorldGen.cs 924: private static int catTailDistance = 8. Invariant. */
    TR_WG_CAT_TAIL_DISTANCE = 8,
    TR_TILE_JUNGLE_PLANTS = 61,
    TR_TILE_JUNGLE_THORNS = 69,
    TR_TILE_GLOWING_MUSHROOM = 71,
    TR_TILE_CATTAIL = 519,
    TR_TILE_CLAY = 40,
    TR_TILE_MUD = 59,
    TR_TILE_JUNGLE_GRASS = 60,
    TR_TILE_SNOW = 147,
    TR_TILE_ICE = 161,
    TR_TILE_HIVE = 225,
    TR_TILE_LIHZARD = 226,
    TR_TILE_HONEY = 229,
    TR_TILE_EBONSTONE = 25,
    TR_TILE_PEARLSTONE = 117,
    TR_TILE_CRIMSTONE = 203,
    TR_TILE_GRANITE = 368,
    TR_TILE_MARBLE = 367,
    TR_TILE_FOSSIL_ORE = 407,
    TR_TILE_SNOW_CLOUD = 460
};

typedef struct tr_tile_frame_ctx {
    bool merge_up;
    bool merge_down;
    bool merge_left;
    bool merge_right;
    /* WorldGen.cs 61529: generic centers assign the statics. Inactive and
     * frameImportant returns leave them untouched, including leftover from
     * nested Check* KillTile SquareTileFrame. */
    int merge_assigned;
    int32_t reframe_count;
} tr_tile_frame_ctx_t;

static inline int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static inline int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int require_sim(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int32_t max_x(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.max_tiles_x > 0)
        return sim->identity.max_tiles_x;
    return sim->world->width;
}

static int32_t max_y(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.max_tiles_y > 0)
        return sim->identity.max_tiles_y;
    return sim->world->height;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int actuated_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTUATED) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    return active_at(w, id) && !actuated_at(w, id);
}

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int32_t frame_number_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_FRAME_NUMBER_MASK)
                     >> TR_STATE_FRAME_NUMBER_SHIFT);
}

static void set_frame_number(tr_world_t *w, size_t id, int32_t n)
{
    w->state[id].bits &= ~TR_STATE_FRAME_NUMBER_MASK;
    w->state[id].bits |= ((uint32_t)n & 3u) << TR_STATE_FRAME_NUMBER_SHIFT;
    dirty_id(w, id);
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    dirty_id(w, id);
}

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits;

    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
    dirty_id(w, id);
}

static int block_type_at(const tr_world_t *w, size_t id)
{
    int32_t sl;

    if (half_at(w, id))
        return 1;
    sl = slope_at(w, id);
    if (sl > 0)
        return sl + 1;
    return 0;
}

static void clear_block_paint(tr_world_t *w, size_t id)
{
    tr_tile_color_cache_t c;

    c.color = 0;
    c.fullbright = 0;
    c.invisible = 0;
    tr_worldgen_use_block_colors(w, id, c);
}

static int liquid_type_at(const tr_world_t *w, size_t id)
{
    return (int)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
}

static int is_dirt_set(int32_t type)
{
    return type == 0 || type == 668;
}

static int is_mud(int32_t type)
{
    return type == 59;
}

static int is_snow(int32_t type)
{
    return type == 147;
}

static int is_grass(int32_t type)
{
    return type == 2 || type == 23 || type == 109 || type == 199
        || type == 477 || type == 492 || type == 633;
}

static int is_grass_special(int32_t type)
{
    return type == 70 || type == 60 || type == 661 || type == 662;
}

static int is_conversion_grass(int32_t type)
{
    return type == 2 || type == 23 || type == 109 || type == 199
        || type == 477 || type == 492;
}

static int is_merges_dirt_special(int32_t type)
{
    return type == 2 || type == 23 || type == 109 || type == 199
        || type == 477 || type == 492;
}

static int is_tile_brick(int32_t type)
{
    return tr_worldgen_tbl_brick(type);
}

/* TileID.Sets.Platforms. */
static int is_platform(int32_t type)
{
    switch (type) {
    case 19:
    case 427:
    case 435:
    case 436:
    case 437:
    case 438:
    case 439:
        return 1;
    default:
        return 0;
    }
}

/* WorldGen.IsRope. WorldGen.cs 51897-51908. */
static int worldgen_is_rope(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    int32_t t;

    if (!in_array(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id))
        return 0;
    t = (int32_t)w->tile_type[id];
    if (tr_tile_sets_main_tile_rope(t))
        return 1;
    if (t == 314 || is_platform(t) || tr_tile_sets_platforms(t)) {
        if (!in_array(w, x, y - 1) || !in_array(w, x, y + 1))
            return 0;
        if (!active_at(w, tr_tile_id(w, x, y - 1)))
            return 0;
        if (!active_at(w, tr_tile_id(w, x, y + 1)))
            return 0;
        if (tr_tile_sets_main_tile_rope((int32_t)w->tile_type[tr_tile_id(w, x, y - 1)])
            && tr_tile_sets_main_tile_rope((int32_t)w->tile_type[tr_tile_id(w, x, y + 1)]))
            return 1;
    }
    return 0;
}

/* TileID.Sets.Ices. */
static int is_ice(int32_t type)
{
    return type == 161 || type == 163 || type == 164 || type == 200;
}

static int is_tile_merge_dirt(int32_t type)
{
    return tr_worldgen_tbl_merge_dirt(type);
}

static int is_moss(int32_t type)
{
    return tr_worldgen_tbl_moss(type);
}

static int is_moss_brick(int32_t type)
{
    switch (type) {
    case 512:
    case 513:
    case 514:
    case 515:
    case 516:
    case 517:
    case 535:
    case 537:
    case 540:
    case 626:
    case 628:
        return 1;
    default:
        return 0;
    }
}

/* WorldGen.cs 64893-64911 BlockBelowMakesSandFall. */
static int block_below_makes_sand_fall(const tr_worldgen_sim_t *sim,
                                       int32_t i, int32_t j)
{
    const tr_world_t *w = sim->world;
    int32_t my = max_y(sim);
    size_t id1;
    int nactive2;
    int solid;

    if (j >= my - 1)
        return 0;
    if (!in_array(w, i, j + 1))
        return 0;
    id1 = tr_tile_id(w, i, j + 1);
    if (!nactive_at(w, id1))
        return 1;
    if (in_array(w, i, j + 2))
        nactive2 = nactive_at(w, tr_tile_id(w, i, j + 2));
    else
        nactive2 = 0;
    solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[id1]);
    if (solid < 0)
        solid = tr_worldgen_tbl_solid((int32_t)w->tile_type[id1]);
    if (!nactive2 && (!active_at(w, id1) || !solid))
        return 1;
    if (active_at(w, id1) && w->tile_type[id1] == 165)
        return 1;
    return 0;
}

/* WorldGen.cs 64913-64921 AllowsSandfall(tile at i, j-1). */
static int allows_sandfall(const tr_world_t *w, int32_t i, int32_t j)
{
    size_t id;
    int32_t t;

    if (!in_array(w, i, j - 1))
        return 0;
    id = tr_tile_id(w, i, j - 1);
    if (!active_at(w, id))
        return 1;
    t = (int32_t)w->tile_type[id];
    if (tr_tile_sets_basic_chest(t) || tr_tile_sets_basic_chest_fake(t)
        || tr_tile_sets_basic_dresser(t) || tr_tile_sets_prevents_sandfall(t))
        return 0;
    return 1;
}

/* WorldGen.cs 64430. Strong definition in src/world/tile_fall.c. */
int tr_worldgen_spawn_falling_block_projectile(tr_worldgen_sim_t *sim,
                                               int32_t i, int32_t j,
                                               int32_t type);

__attribute__((weak))
int tr_worldgen_cracked_brick_projectile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                         int32_t proj_type)
{
    /* Worldgen tools: the projectile is not world state (the tick build
     * spawns it, src/world/tile_fall.c). */
    (void)sim;
    (void)i;
    (void)j;
    (void)proj_type;
    return TR_WG_OK;
}

__attribute__((weak))
int tr_worldgen_spawn_falling_block_projectile(tr_worldgen_sim_t *sim,
                                               int32_t i, int32_t j,
                                               int32_t type)
{
    (void)sim;
    (void)i;
    (void)j;
    (void)type;
    return TR_WG_ERR_UNIMPLEMENTED;
}

static int is_vine(int32_t type)
{
    return type == 52 || type == 382 || type == 62 || type == 115
        || type == 205 || type == 528 || type == 636 || type == 638;
}

static int is_checks_for_merge(int32_t type)
{
    switch (type) {
    case 0:
    case 668:
    case 2:
    case 661:
    case 60:
    case 70:
    case 199:
    case 662:
    case 109:
    case 477:
    case 492:
    case 633:
    case 57:
    case 58:
    case 75:
    case 76:
    case 684:
    case 147:
    case 161:
    case 164:
    case 163:
    case 200:
    case 162:
    case 189:
    case 196:
    case 460:
    case 224:
    case 191:
    case 383:
    case 211:
    case 225:
    case 59:
    case 226:
    case 396:
    case 397:
    case 398:
    case 399:
    case 402:
    case 400:
    case 401:
    case 403:
    case 404:
    case 234:
    case 112:
    case 407:
        return 1;
    default:
        return 0;
    }
}

static int is_desert_frame_type(int32_t type)
{
    switch (type) {
    case 0:
    case 1:
    case 2:
    case 40:
    case 53:
    case 59:
    case 60:
    case 70:
    case 63:
    case 64:
    case 65:
    case 66:
    case 67:
    case 68:
    case 147:
    case 161:
    case 165:
    case 186:
    case 187:
    case 189:
    case 196:
    case 460:
    case 396:
    case 397:
    case 398:
    case 399:
    case 400:
    case 401:
    case 402:
    case 403:
    case 404:
    case 112:
    case 116:
    case 234:
    case 484:
    case 485:
        return 1;
    default:
        return 0;
    }
}

/* Blocks that WorldGen.TileFrame (WorldGen.cs 60261-64431) never names:
 * not frameImportant and no merge rule of their own, so they take only the
 * generic merge path (bricks, gemstone/coloured blocks, 1.4.4 blocks). */
static int frame_center_plain_block(int32_t t)
{
    switch (t) {
    case 170: case 194: case 248: case 272: case 273: case 274: case 284: case 312:
    case 313: case 325: case 326: case 327: case 329: case 336: case 340: case 341:
    case 342: case 343: case 344: case 345: case 351: case 379: case 409: case 415:
    case 416: case 417: case 418: case 426: case 430: case 431: case 432: case 433:
    case 434: case 435: case 436: case 437: case 438: case 439: case 458: case 507:
    case 508: case 618: case 667: case 669: case 670: case 671: case 672: case 673:
    case 674: case 675: case 676: case 687: case 688: case 689: case 690: case 691:
    case 692:
        return !tr_worldgen_tbl_frame_important(t);
    default:
        return 0;
    }
}

static int is_supported_frame_center(int32_t type)
{
    /* WorldGen.cs 60252 TileFrame and 59551 RangeFrame. Types 56 (obsidian)
     * and 57 (ash) take the merge-tile path; 56 is tileMergeDirt, 57 is the
     * ash/HellSpecial/ash-grass branch at 61762. Listed extra centers:
     * cobweb 51, HellSpecial 58/75/76 (61759), silt 123, thin ice 162
     * (61818), IcesSlush 163/164/200/224 (61815), living wood 191 / leaves
     * 192 (61840-61845), living mahogany 383 / leaves 384 (61848-61852).
     * Snow 147 and ice 161 are already desert-frame.
     * Hive 225 / lihzard 226 / honey 229: WorldGen.cs 61784-61787 and the
     * generic merge path for 229 (HoneyPatchBiome SetTile). Moss blocks
     * and moss brick take the merge path when SquareTileFrame visits them
     * as neighbors of PlaceTile 227. Type 5 trees are frameImportant and
     * dispatch to CheckTree.
     * All Main.tileFrameImportant centers (furniture, multitiles, torches,
     * platforms, pots) exit at WorldGen.cs 61305 without block framing.
     * Pass 89 SquareTileFrame of PlaceJunglePlant kills frames vines
     * (WorldGen.cs 64300) and Conversion.Thorn 32/69/352/655 (61821-61836). */
    return is_desert_frame_type(type) || tr_tile_is_stone(type)
        || is_moss(type) || is_moss_brick(type)
        || tr_tile_is_ore(type) || type == 668 || type == TR_TILE_MARBLE
        || type == TR_TILE_GRANITE || type == 56 || type == 57
        || type == 633 || type == 51 || type == 127 || type == 58
        || type == 75 || type == 76 || type == 123 || type == 162
        || type == 163 || type == 164 || type == 191 || type == 192
        || type == 383 || type == 384
        || type == 200 || type == 224
        || type == TR_TILE_HIVE || type == TR_TILE_LIHZARD
        || type == TR_TILE_HONEY || type == 48
        || type == 232 || type == 659 /* ShimmerBlock (critters lane) */
        || (type >= 255 && type <= 268) || type == 385
        || (type >= 446 && type <= 448) || type == 407
        || type == 30 || type == 124 || type == 158 || type == 190
        /* Jungle hut bricks that are not tileMergeDirt: red brick 45 and
         * chlorophyte brick 175. Iridescent 119 / mudstone 120 merge dirt
         * already. Pass 49 PlaceTile torch SquareTileFrames the hut shell
         * (WorldGen.cs 9628 / 43254). */
        || type == 45 || type == 119 || type == 120 || type == 175
        /* BlocksWaterDrawingBehindSelf blocks (glass 54, 328, 459, 541): no
         * TileFrame arm of their own, the generic merge path. */
        || type == 54 || type == 328 || type == 459 || type == 541
        || type == 321 || type == 357 || type == 369
        || type == 561 || type == 574 || type == 575 || type == 576
        || type == 577 || type == 578
        || type == 52 || type == 62 || type == 115 || type == 205
        || type == 382 || type == 528 || type == 636 || type == 638
        || type == 32 || type == 352
        /* Pass 78 SquareTileFrame of piles visits dungeon brick 41/43/44
         * and cracked 481/482/483 (WorldGen.cs generic merge), beams, and
         * cactus 80 (CactusFrame at 61524). */
        || type == 41 || type == 43 || type == 44
        || type == 481 || type == 482 || type == 483
        || tr_tile_sets_is_beam(type)
        || type == 80
        || tr_worldgen_tbl_frame_important(type)
        || is_tile_merge_dirt(type)
        /* Pass 83 RangeFrame (WorldGen.cs 59551) frames grass beside trees.
         * Type 2/60/70 are desert-frame; 23/109/199/477/492/661/662 take the
         * grass merge at WorldGen.cs 61920 / tile_core is_grass. */
        || is_grass(type) || is_grass_special(type)
        || is_vine(type)
        || type == 69 || type == 655
        /* Pass 99 SquareTileFrame of GrowCactus visits cactus 80
         * (WorldGen.cs 61523-61525 CactusFrame). */
        || type == 80
        || type == 314
        /* WorldGen.cs 64378 TileID.Sets.Falling coin piles and shell pile.
         * CampsiteBiome PlaceTile 332 (GoldCoinPile) SquareTileFrames them. */
        || type == 330 || type == 331 || type == 332 || type == 333
        || type == 495
        /* Wiring.cs HitWireSingle ActiveStoneBlock 130 / Inactive 131
         * SquareTileFrame. Generic merge path, not frameImportant. */
        || type == 130 || type == 131
        /* Conveyor belts 421/422 (Wiring.cs 880 swaps them): generic merge
         * path plus the HasSlopeFrames branch at WorldGen.cs 63807. */
        || type == 421 || type == 422
        /* Grate 546 / closed grate 557 (Wiring.cs 2279 swaps them):
         * generic block framing. */
        || type == 546 || type == 557
        /* Rope coil PlaceTile SquareTileFrame. WorldGen.cs 61701 tileRope. */
        || tr_tile_sets_main_tile_rope(type)
        || frame_center_plain_block(type);
}

static int dirt_cardinal_needs_frame(int32_t slot)
{
    return slot > -1 && (is_tile_merge_dirt(slot) || is_snow(slot));
}

static int is_tile_table(int32_t type)
{
    return type == 14 || type == 18 || type == 87 || type == 88
        || type == 90 || type == 101 || type == 114 || type == 469;
}

static void var3(int32_t n, int32_t *rx, int32_t *ry, int32_t x0, int32_t y0,
                 int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    if (n == 0) {
        *rx = x0;
        *ry = y0;
    } else if (n == 1) {
        *rx = x1;
        *ry = y1;
    } else {
        *rx = x2;
        *ry = y2;
    }
}

static void merge_lookfor_dirt(int32_t my_type, int32_t *v)
{
    if (*v > -1 && is_dirt_set(*v))
        *v = my_type;
}

typedef enum tr_brick_merge_exclude {
    TR_BRICK_EXCLUDE_NONE = 0,
    TR_BRICK_EXCLUDE_ICE,
    TR_BRICK_EXCLUDE_SNOW,
    TR_BRICK_EXCLUDE_ICES_SNOW,
    TR_BRICK_EXCLUDE_MUD,
    TR_BRICK_EXCLUDE_ASH
} tr_brick_merge_exclude_t;

static int is_ash(int32_t type)
{
    return type == 57;
}

static int brick_exclude_matches(tr_brick_merge_exclude_t exclude, int32_t type)
{
    switch (exclude) {
    case TR_BRICK_EXCLUDE_NONE:
        return 0;
    case TR_BRICK_EXCLUDE_ICE:
        return is_ice(type);
    case TR_BRICK_EXCLUDE_SNOW:
        return is_snow(type);
    case TR_BRICK_EXCLUDE_ICES_SNOW:
        return is_ice(type) || is_snow(type);
    case TR_BRICK_EXCLUDE_MUD:
        return is_mud(type);
    case TR_BRICK_EXCLUDE_ASH:
        return is_ash(type);
    default:
        return 0;
    }
}

/* TileMergeAttempt(myType, tileBrick, exclude): brick neighbors stay when
 * exclude matches. Grass-special keeps Mud; ash-grass keeps Ash. */
static void merge_lookfor_brick_exclude(int32_t my_type, int32_t *v,
                                        tr_brick_merge_exclude_t exclude)
{
    if (*v > -1 && is_tile_brick(*v) && !brick_exclude_matches(exclude, *v))
        *v = my_type;
}

static void merge_eight_dirt(int32_t my_type, int32_t *up, int32_t *down,
                             int32_t *left, int32_t *right, int32_t *up_left,
                             int32_t *up_right, int32_t *down_left,
                             int32_t *down_right)
{
    merge_lookfor_dirt(my_type, up);
    merge_lookfor_dirt(my_type, down);
    merge_lookfor_dirt(my_type, left);
    merge_lookfor_dirt(my_type, right);
    merge_lookfor_dirt(my_type, up_left);
    merge_lookfor_dirt(my_type, up_right);
    merge_lookfor_dirt(my_type, down_left);
    merge_lookfor_dirt(my_type, down_right);
}

/* WorldGen.TileMergeAttempt(bool[] lookfor, bool[] exclude) WorldGen.cs 60141-60166 */
static void merge_eight_brick_exclude(int32_t my_type,
                                      tr_brick_merge_exclude_t exclude,
                                      int32_t *up, int32_t *down, int32_t *left,
                                      int32_t *right, int32_t *up_left,
                                      int32_t *up_right, int32_t *down_left,
                                      int32_t *down_right)
{
    merge_lookfor_brick_exclude(my_type, up, exclude);
    merge_lookfor_brick_exclude(my_type, down, exclude);
    merge_lookfor_brick_exclude(my_type, left, exclude);
    merge_lookfor_brick_exclude(my_type, right, exclude);
    merge_lookfor_brick_exclude(my_type, up_left, exclude);
    merge_lookfor_brick_exclude(my_type, up_right, exclude);
    merge_lookfor_brick_exclude(my_type, down_left, exclude);
    merge_lookfor_brick_exclude(my_type, down_right, exclude);
}

static void merge_eight_brick(int32_t my_type, int32_t *up, int32_t *down,
                              int32_t *left, int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_eight_brick_exclude(my_type, TR_BRICK_EXCLUDE_NONE, up, down, left,
                              right, up_left, up_right, down_left, down_right);
}

/* WorldGen.TileFrame brick merge switch after Dirt attempt. */
static void merge_brick_for_frame(int32_t num, int32_t *up, int32_t *down,
                                  int32_t *left, int32_t *right,
                                  int32_t *up_left, int32_t *up_right,
                                  int32_t *down_left, int32_t *down_right)
{
    if (num == 147) {
        merge_eight_brick_exclude(num, TR_BRICK_EXCLUDE_ICE, up, down, left,
                                  right, up_left, up_right, down_left,
                                  down_right);
        return;
    }
    if (num == 161 || num == 163 || num == 164 || num == 200) {
        merge_eight_brick_exclude(num, TR_BRICK_EXCLUDE_SNOW, up, down, left,
                                  right, up_left, up_right, down_left,
                                  down_right);
        return;
    }
    if (num == 162) {
        merge_eight_brick_exclude(num, TR_BRICK_EXCLUDE_ICES_SNOW, up, down,
                                  left, right, up_left, up_right, down_left,
                                  down_right);
        return;
    }
    if (!is_tile_brick(num))
        return;
    if (num == 60 || num == 70 || num == 661 || num == 662) {
        merge_eight_brick_exclude(num, TR_BRICK_EXCLUDE_MUD, up, down, left,
                                  right, up_left, up_right, down_left,
                                  down_right);
        return;
    }
    if (num == 633) {
        merge_eight_brick_exclude(num, TR_BRICK_EXCLUDE_ASH, up, down, left,
                                  right, up_left, up_right, down_left,
                                  down_right);
        return;
    }
    merge_eight_brick(num, up, down, left, right, up_left, up_right, down_left,
                      down_right);
}

static void merge_weird_nonsolid(const tr_worldgen_sim_t *sim, int32_t my_type,
                                 int32_t *v)
{
    int solid;

    if (*v <= -1 || *v == my_type)
        return;
    solid = tr_worldgen_tile_solid(sim, *v);
    if (solid < 0) {
        if (sim->tile_solid == NULL)
            solid = tr_worldgen_tbl_solid(*v);
        else
            return;
    }
    if (!solid)
        *v = -1;
}

/* WorldGen.TileMergeAttemptWeird(changeTo -1, Main.tileSolid) WorldGen.cs 60168-60193 */
static void merge_weird_eight(const tr_worldgen_sim_t *sim, int32_t my_type,
                              int32_t *up, int32_t *down, int32_t *left,
                              int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_weird_nonsolid(sim, my_type, up);
    merge_weird_nonsolid(sim, my_type, down);
    merge_weird_nonsolid(sim, my_type, left);
    merge_weird_nonsolid(sim, my_type, right);
    merge_weird_nonsolid(sim, my_type, up_left);
    merge_weird_nonsolid(sim, my_type, up_right);
    merge_weird_nonsolid(sim, my_type, down_left);
    merge_weird_nonsolid(sim, my_type, down_right);
}

static void drop_non_num(int32_t num, int32_t *v)
{
    if (*v > -1 && *v != num)
        *v = -1;
}

static void merge_lookfor(int32_t my_type, int32_t lookfor, int32_t *v)
{
    if (*v == lookfor)
        *v = my_type;
}

typedef enum tr_tile_core_merge_predicate {
    TR_TILE_CORE_MERGE_PRED_MUD = 0,
    TR_TILE_CORE_MERGE_PRED_GRASS_SPECIAL,
    TR_TILE_CORE_MERGE_PRED_DIRT_SET,
    TR_TILE_CORE_MERGE_PRED_ORE,
    TR_TILE_CORE_MERGE_PRED_CONVERSION_GRASS,
    TR_TILE_CORE_MERGE_PRED_MOSS,
    TR_TILE_CORE_MERGE_PRED_MOSS_BRICK,
    TR_TILE_CORE_MERGE_PRED_ASH,
    TR_TILE_CORE_MERGE_PRED_ORE_MERGES_WITH_MUD
} tr_tile_core_merge_predicate_t;

static int tile_core_merge_predicate_matches(tr_tile_core_merge_predicate_t pred,
                                             int32_t value)
{
    switch (pred) {
    case TR_TILE_CORE_MERGE_PRED_MUD:
        return is_mud(value);
    case TR_TILE_CORE_MERGE_PRED_GRASS_SPECIAL:
        return is_grass_special(value);
    case TR_TILE_CORE_MERGE_PRED_DIRT_SET:
        return is_dirt_set(value);
    case TR_TILE_CORE_MERGE_PRED_ORE:
        return tr_tile_is_ore(value);
    case TR_TILE_CORE_MERGE_PRED_CONVERSION_GRASS:
        return is_conversion_grass(value);
    case TR_TILE_CORE_MERGE_PRED_MOSS:
        return is_moss(value);
    case TR_TILE_CORE_MERGE_PRED_MOSS_BRICK:
        return is_moss_brick(value);
    case TR_TILE_CORE_MERGE_PRED_ASH:
        return tr_tile_sets_ash(value);
    case TR_TILE_CORE_MERGE_PRED_ORE_MERGES_WITH_MUD:
        return tr_tile_sets_ore_merges_with_mud(value);
    default:
        return 0;
    }
}

static void tile_core_merge_lookfor_set(int32_t my_type,
                                        tr_tile_core_merge_predicate_t pred,
                                        int32_t *v)
{
    if (*v > -1 && tile_core_merge_predicate_matches(pred, *v))
        *v = my_type;
}

/* WorldGen.TileMergeAttempt(bool[] lookfor, 8 refs) WorldGen.cs 60113-60139 */
static void tile_core_merge_eight_pred(int32_t my_type,
                                       tr_tile_core_merge_predicate_t pred,
                             int32_t *up, int32_t *down, int32_t *left,
                             int32_t *right, int32_t *up_left,
                             int32_t *up_right, int32_t *down_left,
                             int32_t *down_right)
{
    tile_core_merge_lookfor_set(my_type, pred, up);
    tile_core_merge_lookfor_set(my_type, pred, down);
    tile_core_merge_lookfor_set(my_type, pred, left);
    tile_core_merge_lookfor_set(my_type, pred, right);
    tile_core_merge_lookfor_set(my_type, pred, up_left);
    tile_core_merge_lookfor_set(my_type, pred, up_right);
    tile_core_merge_lookfor_set(my_type, pred, down_left);
    tile_core_merge_lookfor_set(my_type, pred, down_right);
}

/* WorldGen.TileMergeAttempt(int lookfor, 8 refs) WorldGen.cs 60086-60111 */
static void merge_eight_val(int32_t my_type, int32_t lookfor, int32_t *up,
                            int32_t *down, int32_t *left, int32_t *right,
                            int32_t *up_left, int32_t *up_right,
                            int32_t *down_left, int32_t *down_right)
{
    merge_lookfor(my_type, lookfor, up);
    merge_lookfor(my_type, lookfor, down);
    merge_lookfor(my_type, lookfor, left);
    merge_lookfor(my_type, lookfor, right);
    merge_lookfor(my_type, lookfor, up_left);
    merge_lookfor(my_type, lookfor, up_right);
    merge_lookfor(my_type, lookfor, down_left);
    merge_lookfor(my_type, lookfor, down_right);
}

static void merge_lookfor_tile_merge(int32_t my_type, int32_t *v)
{
    if (*v > -1 && tr_tile_merges(my_type, *v))
        *v = my_type;
}

static void merge_eight_tile_merge(int32_t my_type, int32_t *up, int32_t *down,
                                  int32_t *left, int32_t *right,
                                  int32_t *up_left, int32_t *up_right,
                                  int32_t *down_left, int32_t *down_right)
{
    merge_lookfor_tile_merge(my_type, up);
    merge_lookfor_tile_merge(my_type, down);
    merge_lookfor_tile_merge(my_type, left);
    merge_lookfor_tile_merge(my_type, right);
    merge_lookfor_tile_merge(my_type, up_left);
    merge_lookfor_tile_merge(my_type, up_right);
    merge_lookfor_tile_merge(my_type, down_left);
    merge_lookfor_tile_merge(my_type, down_right);
}

/* TileMergeAttempt(myType, bool[] lookfor) for generated TileID.Sets. */
static void merge_lookfor_set(int32_t my_type, int (*pred)(int32_t), int32_t *v)
{
    if (*v > -1 && pred(*v))
        *v = my_type;
}

/* WorldGen.TileMergeAttempt(bool[] lookfor, 8 refs) WorldGen.cs 60113-60139 */
static void merge_eight_set(int32_t my_type, int (*pred)(int32_t), int32_t *up,
                            int32_t *down, int32_t *left, int32_t *right,
                            int32_t *up_left, int32_t *up_right,
                            int32_t *down_left, int32_t *down_right)
{
    merge_lookfor_set(my_type, pred, up);
    merge_lookfor_set(my_type, pred, down);
    merge_lookfor_set(my_type, pred, left);
    merge_lookfor_set(my_type, pred, right);
    merge_lookfor_set(my_type, pred, up_left);
    merge_lookfor_set(my_type, pred, up_right);
    merge_lookfor_set(my_type, pred, down_left);
    merge_lookfor_set(my_type, pred, down_right);
}

/* WorldGen.cs 61838 TileMergeAttempt(51, AllTiles, tileNoAttach). */
static void merge_lookfor_cobweb(int32_t *v)
{
    if (*v > -1 && tr_tile_sets_all_tiles(*v)
        && !tr_tile_sets_main_tile_no_attach(*v))
        *v = 51;
}

static void merge_eight_cobweb(int32_t *up, int32_t *down, int32_t *left,
                               int32_t *right, int32_t *up_left,
                               int32_t *up_right, int32_t *down_left,
                               int32_t *down_right)
{
    merge_lookfor_cobweb(up);
    merge_lookfor_cobweb(down);
    merge_lookfor_cobweb(left);
    merge_lookfor_cobweb(right);
    merge_lookfor_cobweb(up_left);
    merge_lookfor_cobweb(up_right);
    merge_lookfor_cobweb(down_left);
    merge_lookfor_cobweb(down_right);
}

static int neighbor_id(const tr_world_t *w, int32_t x, int32_t y, int32_t *out)
{
    size_t id;
    int32_t type;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id)) {
        *out = -1;
        return TR_WG_OK;
    }
    type = (int32_t)w->tile_type[id];
    if (tr_tile_is_stone(type))
        type = TR_TILE_CORE_STONE;
    *out = type;
    return TR_WG_OK;
}

static int32_t slope_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return slope_at(w, tr_tile_id(w, x, y));
}

static int half_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return half_at(w, tr_tile_id(w, x, y));
}

static int16_t frame_y_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_y;
}

static int invis_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return (w->visibility[tr_tile_id(w, x, y)] & TR_VIS_TILE_INVISIBLE) != 0;
}

/* WorldGen.cs 63807-63933 HasSlopeFrames branch of TileFrame. The
 * neighbor values are the merged ones (up == num only for a same-type,
 * active neighbor); slopes are read from the tiles. */
static int32_t nb_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    return in_array(w, x, y) ? slope_at(w, tr_tile_id(w, x, y)) : 0;
}

static void slope_frames(const tr_world_t *w, int32_t i, int32_t j, int32_t num,
                         int32_t num33, int32_t up, int32_t down, int32_t left,
                         int32_t right, int32_t up_left, int32_t up_right,
                         int32_t down_left, int32_t down_right, int32_t *rx,
                         int32_t *ry)
{
    int32_t s_up = nb_slope(w, i, j - 1);
    int32_t s_down = nb_slope(w, i, j + 1);
    int32_t s_left = nb_slope(w, i - 1, j);
    int32_t s_right = nb_slope(w, i + 1, j);

    if (num33 == 0) {
        int flag3 = num == up && (s_up == 1 || s_up == 2);
        int flag4 = num == left && (s_left == 2 || s_left == 4);
        int flag5 = num == right && (s_right == 1 || s_right == 3);
        int flag6 = num == down && (s_down == 3 || s_down == 4);
        int32_t num34 = 0;
        int32_t num35 = 0;
        if (flag3 + flag4 + flag5 + flag6 > 2) {
            int32_t num36 = (s_up == 1) + (s_right == 1) + (s_down == 4) + (s_left == 4);
            int32_t num37 = (s_up == 2) + (s_right == 3) + (s_down == 3) + (s_left == 2);
            if (num36 == num37) {
                num34 = 2;
                num35 = 4;
            } else if (num36 > num37) {
                int a = num == up_left && nb_slope(w, i - 1, j - 1) == 0;
                int b = num == down_right && nb_slope(w, i + 1, j + 1) == 0;
                if (a && b) {
                    num35 = 4;
                } else if (b) {
                    num34 = 6;
                } else {
                    num34 = 7;
                    num35 = 1;
                }
            } else {
                int a = num == up_right && nb_slope(w, i + 1, j - 1) == 0;
                int b = num == down_left && nb_slope(w, i - 1, j + 1) == 0;
                if (a && b) {
                    num35 = 4;
                    num34 = 1;
                } else if (b) {
                    num34 = 7;
                } else {
                    num34 = 6;
                    num35 = 1;
                }
            }
            *rx = (18 + num34) * 18;
            *ry = num35 * 18;
        } else {
            if (flag3 && flag4 && num == down && num == right) {
                num35 = 2;
            } else if (flag3 && flag5 && num == down && num == left) {
                num34 = 1;
                num35 = 2;
            } else if (flag5 && flag6 && num == up && num == left) {
                num34 = 1;
                num35 = 3;
            } else if (flag6 && flag4 && num == up && num == right) {
                num35 = 3;
            }
            if (num34 != 0 || num35 != 0) {
                *rx = (18 + num34) * 18;
                *ry = num35 * 18;
            }
        }
    }
    if (num33 >= 2 && (*rx < 0 || *ry < 0)) {
        int32_t num40 = -1;
        int32_t num41 = -1;
        int32_t num42 = -1;
        int32_t num43 = 0;
        int32_t num44 = 0;
        switch (num33) {
        case 2:
            num40 = left;
            num41 = down;
            num42 = down_left;
            num43++;
            break;
        case 3:
            num40 = right;
            num41 = down;
            num42 = down_right;
            break;
        case 4:
            num40 = left;
            num41 = up;
            num42 = up_left;
            num43++;
            num44++;
            break;
        case 5:
            num40 = right;
            num41 = up;
            num42 = up_right;
            num44++;
            break;
        default:
            break;
        }
        if (num != num40 || num != num41 || num != num42) {
            if (num == num40 && num == num41) {
                num43 += 2;
            } else if (num == num40) {
                num43 += 4;
            } else if (num == num41) {
                num43 += 4;
                num44 += 2;
            } else {
                num43 += 2;
                num44 += 2;
            }
        }
        *rx = (18 + num43) * 18;
        *ry = num44 * 18;
    }
}

/* WorldGen.cs 61937-62998 grass / GrassSpecial / moss rectangle tables. */
static void grass_special_frames(int32_t i, int32_t j, int32_t num, int32_t n,
                               int32_t num32, int32_t up, int32_t down,
                               int32_t left, int32_t right, int32_t up_left,
                               int32_t up_right, int32_t down_left,
                               int32_t down_right, int32_t *rx, int32_t *ry)
{
    if (up != num && up != num32 && (down == num || down == num32)) {
        if (left == num32 && right == num) {
            var3(n, rx, ry, 0, 198, 18, 198, 36, 198);
        }
        else if (left == num && right == num32) {
            var3(n, rx, ry, 54, 198, 72, 198, 90, 198);
        }
    }
    else if (down != num && down != num32 && (up == num || up == num32)) {
        if (left == num32 && right == num) {
            var3(n, rx, ry, 0, 216, 18, 216, 36, 216);
        }
        else if (left == num && right == num32) {
            var3(n, rx, ry, 54, 216, 72, 216, 90, 216);
        }
    }
    else if (left != num && left != num32 && (right == num || right == num32)) {
        if (up == num32 && down == num) {
            var3(n, rx, ry, 72, 144, 72, 162, 72, 180);
        }
        else if (down == num && up == num32) {
            var3(n, rx, ry, 72, 90, 72, 108, 72, 126);
        }
    }
    else if (right != num && right != num32 && (left == num || left == num32)) {
        if (up == num32 && down == num) {
            var3(n, rx, ry, 90, 144, 90, 162, 90, 180);
        }
        else if (down == num && right == up) {
            var3(n, rx, ry, 90, 90, 90, 108, 90, 126);
        }
    }
    else if (up == num && down == num && left == num && right == num) {
        if (up_left != num && up_right != num && down_left != num && down_right != num) {
            if (down_right == num32) {
                var3(n, rx, ry, 108, 324, 126, 324, 144, 324);
            }
            else if (up_right == num32) {
                var3(n, rx, ry, 108, 342, 126, 342, 144, 342);
            }
            else if (down_left == num32) {
                var3(n, rx, ry, 108, 360, 126, 360, 144, 360);
            }
            else if (up_left == num32) {
                var3(n, rx, ry, 108, 378, 126, 378, 144, 378);
            }
            else {
                var3(n, rx, ry, 144, 234, 198, 234, 252, 234);
            }
        }
        else if (up_left != num && down_right != num) {
            var3(n, rx, ry, 36, 306, 54, 306, 72, 306);
        }
        else if (up_right != num && down_left != num) {
            var3(n, rx, ry, 90, 306, 108, 306, 126, 306);
        }
        else if (up_left != num && up_right == num && down_left == num && down_right == num) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
        }
        else if (up_left == num && up_right != num && down_left == num && down_right == num) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
        }
        else if (up_left == num && up_right == num && down_left != num && down_right == num) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
        }
        else if (up_left == num && up_right == num && down_left == num && down_right != num) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
        }
    }
    else if (up == num && down == num32 && left == num && right == num && up_left == -1 && up_right == -1) {
        var3(n, rx, ry, 108, 18, 126, 18, 144, 18);
    }
    else if (up == num32 && down == num && left == num && right == num && down_left == -1 && down_right == -1) {
        var3(n, rx, ry, 108, 36, 126, 36, 144, 36);
    }
    else if (up == num && down == num && left == num32 && right == num && up_right == -1 && down_right == -1) {
        var3(n, rx, ry, 198, 0, 198, 18, 198, 36);
    }
    else if (up == num && down == num && left == num && right == num32 && up_left == -1 && down_left == -1) {
        var3(n, rx, ry, 180, 0, 180, 18, 180, 36);
    }
    else if (up == num && down == num32 && left == num && right == num) {
        if (up_right != -1) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
        }
        else if (up_left != -1) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
        }
    }
    else if (up == num32 && down == num && left == num && right == num) {
        if (down_right != -1) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
        }
        else if (down_left != -1) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
        }
    }
    else if (up == num && down == num && left == num && right == num32) {
        if (up_left != -1) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
        }
        else if (down_left != -1) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
        }
    }
    else if (up == num && down == num && left == num32 && right == num) {
        if (up_right != -1) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
        }
        else if (down_right != -1) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
        }
    }
    else if ((up == num32 && down == num && left == num && right == num) || (up == num && down == num32 && left == num && right == num) || (up == num && down == num && left == num32 && right == num) || (up == num && down == num && left == num && right == num32)) {
        var3(n, rx, ry, 18, 18, 36, 18, 54, 18);
    }

    if ((up == num || up == num32) && (down == num || down == num32) && (left == num || left == num32) && (right == num || right == num32)) {
        if (up_left != num && up_left != num32 && (up_right == num || up_right == num32) && (down_left == num || down_left == num32) && (down_right == num || down_right == num32)) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
        }
        else if (up_right != num && up_right != num32 && (up_left == num || up_left == num32) && (down_left == num || down_left == num32) && (down_right == num || down_right == num32)) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
        }
        else if (down_left != num && down_left != num32 && (up_left == num || up_left == num32) && (up_right == num || up_right == num32) && (down_right == num || down_right == num32)) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
        }
        else if (down_right != num && down_right != num32 && (up_left == num || up_left == num32) && (down_left == num || down_left == num32) && (up_right == num || up_right == num32)) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
        }
    }

    if (up != num32 && up != num && down == num && left != num32 && left != num && right == num && down_right != num32 && down_right != num) {
        var3(n, rx, ry, 90, 270, 108, 270, 126, 270);
    }
    else if (up != num32 && up != num && down == num && left == num && right != num32 && right != num && down_left != num32 && down_left != num) {
        var3(n, rx, ry, 144, 270, 162, 270, 180, 270);
    }
    else if (down != num32 && down != num && up == num && left != num32 && left != num && right == num && up_right != num32 && up_right != num) {
        var3(n, rx, ry, 90, 288, 108, 288, 126, 288);
    }
    else if (down != num32 && down != num && up == num && left == num && right != num32 && right != num && up_left != num32 && up_left != num) {
        var3(n, rx, ry, 144, 288, 162, 288, 180, 288);
    }
    else if (up != num && up != num32 && down == num && left == num && right == num && down_left != num && down_left != num32 && down_right != num && down_right != num32) {
        var3(n, rx, ry, 144, 216, 198, 216, 252, 216);
    }
    else if (down != num && down != num32 && up == num && left == num && right == num && up_left != num && up_left != num32 && up_right != num && up_right != num32) {
        var3(n, rx, ry, 144, 252, 198, 252, 252, 252);
    }
    else if (left != num && left != num32 && down == num && up == num && right == num && up_right != num && up_right != num32 && down_right != num && down_right != num32) {
        var3(n, rx, ry, 126, 234, 180, 234, 234, 234);
    }
    else if (right != num && right != num32 && down == num && up == num && left == num && up_left != num && up_left != num32 && down_left != num && down_left != num32) {
        var3(n, rx, ry, 162, 234, 216, 234, 270, 234);
    }
    else if (up != num32 && up != num && (down == num32 || down == num) && left == num32 && right == num32) {
        var3(n, rx, ry, 36, 270, 54, 270, 72, 270);
    }
    else if (down != num32 && down != num && (up == num32 || up == num) && left == num32 && right == num32) {
        var3(n, rx, ry, 36, 288, 54, 288, 72, 288);
    }
    else if (left != num32 && left != num && (right == num32 || right == num) && up == num32 && down == num32) {
        var3(n, rx, ry, 0, 270, 0, 288, 0, 306);
    }
    else if (right != num32 && right != num && (left == num32 || left == num) && up == num32 && down == num32) {
        var3(n, rx, ry, 18, 270, 18, 288, 18, 306);
    }
    else if (up == num && down == num32 && left == num32 && right == num32) {
        var3(n, rx, ry, 198, 288, 216, 288, 234, 288);
    }
    else if (up == num32 && down == num && left == num32 && right == num32) {
        var3(n, rx, ry, 198, 270, 216, 270, 234, 270);
    }
    else if (up == num32 && down == num32 && left == num && right == num32) {
        var3(n, rx, ry, 198, 306, 216, 306, 234, 306);
    }
    else if (up == num32 && down == num32 && left == num32 && right == num) {
        var3(n, rx, ry, 144, 306, 162, 306, 180, 306);
    }

    if (up != num && up != num32 && down == num && left == num && right == num) {
        if ((down_left == num32 || down_left == num) && down_right != num32 && down_right != num) {
            var3(n, rx, ry, 0, 324, 18, 324, 36, 324);
        }
        else if ((down_right == num32 || down_right == num) && down_left != num32 && down_left != num) {
            var3(n, rx, ry, 54, 324, 72, 324, 90, 324);
        }
    }
    else if (down != num && down != num32 && up == num && left == num && right == num) {
        if ((up_left == num32 || up_left == num) && up_right != num32 && up_right != num) {
            var3(n, rx, ry, 0, 342, 18, 342, 36, 342);
        }
        else if ((up_right == num32 || up_right == num) && up_left != num32 && up_left != num) {
            var3(n, rx, ry, 54, 342, 72, 342, 90, 342);
        }
    }
    else if (left != num && left != num32 && up == num && down == num && right == num) {
        if ((up_right == num32 || up_right == num) && down_right != num32 && down_right != num) {
            var3(n, rx, ry, 54, 360, 72, 360, 90, 360);
        }
        else if ((down_right == num32 || down_right == num) && up_right != num32 && up_right != num) {
            var3(n, rx, ry, 0, 360, 18, 360, 36, 360);
        }
    }
    else if (right != num && right != num32 && up == num && down == num && left == num) {
        if ((up_left == num32 || up_left == num) && down_left != num32 && down_left != num) {
            var3(n, rx, ry, 0, 378, 18, 378, 36, 378);
        }
        else if ((down_left == num32 || down_left == num) && up_left != num32 && up_left != num) {
            var3(n, rx, ry, 54, 378, 72, 378, 90, 378);
        }
    }

    if ((up == num || up == num32) && (down == num || down == num32) && (left == num || left == num32) && (right == num || right == num32) && up_left != -1 && up_right != -1 && down_left != -1 && down_right != -1) {
        if ((i + j) % 2 == 1) {
            var3(n, rx, ry, 108, 198, 126, 198, 144, 198);
        }
        else {
            var3(n, rx, ry, 18, 18, 36, 18, 54, 18);
        }
    }
}

/* WorldGen.cs 63010-63805 TileMergeDirt / ChecksForMerge rectangle tables. */
static void dirt_merge_frames(tr_tile_frame_ctx_t *ctx, int32_t num, int32_t n,
                              int32_t up, int32_t down, int32_t left,
                              int32_t right, int32_t up_left, int32_t up_right,
                              int32_t down_left, int32_t down_right,
                              int32_t *rx, int32_t *ry)
{
    if (up != -1 && down != -1 && left != -1 && right != -1) {
        if (up == -2 && down == num && left == num && right == num) {
            var3(n, rx, ry, 144, 108, 162, 108, 180, 108);
            ctx->merge_up = true;
        } else if (up == num && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 144, 90, 162, 90, 180, 90);
            ctx->merge_down = true;
        } else if (up == num && down == num && left == -2 && right == num) {
            var3(n, rx, ry, 162, 126, 162, 144, 162, 162);
            ctx->merge_left = true;
        } else if (up == num && down == num && left == num && right == -2) {
            var3(n, rx, ry, 144, 126, 144, 144, 144, 162);
            ctx->merge_right = true;
        } else if (up == -2 && down == num && left == -2 && right == num) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
            ctx->merge_up = true;
            ctx->merge_left = true;
        } else if (up == -2 && down == num && left == num && right == -2) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
            ctx->merge_up = true;
            ctx->merge_right = true;
        } else if (up == num && down == -2 && left == -2 && right == num) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
            ctx->merge_down = true;
            ctx->merge_left = true;
        } else if (up == num && down == -2 && left == num && right == -2) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
            ctx->merge_down = true;
            ctx->merge_right = true;
        } else if (up == num && down == num && left == -2 && right == -2) {
            var3(n, rx, ry, 180, 126, 180, 144, 180, 162);
            ctx->merge_left = true;
            ctx->merge_right = true;
        } else if (up == -2 && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 144, 180, 162, 180, 180, 180);
            ctx->merge_up = true;
            ctx->merge_down = true;
        } else if (up == -2 && down == num && left == -2 && right == -2) {
            var3(n, rx, ry, 198, 90, 198, 108, 198, 126);
            ctx->merge_up = true;
            ctx->merge_left = true;
            ctx->merge_right = true;
        } else if (up == num && down == -2 && left == -2 && right == -2) {
            var3(n, rx, ry, 198, 144, 198, 162, 198, 180);
            ctx->merge_down = true;
            ctx->merge_left = true;
            ctx->merge_right = true;
        } else if (up == -2 && down == -2 && left == num && right == -2) {
            var3(n, rx, ry, 216, 144, 216, 162, 216, 180);
            ctx->merge_up = true;
            ctx->merge_down = true;
            ctx->merge_right = true;
        } else if (up == -2 && down == -2 && left == -2 && right == num) {
            var3(n, rx, ry, 216, 90, 216, 108, 216, 126);
            ctx->merge_up = true;
            ctx->merge_down = true;
            ctx->merge_left = true;
        } else if (up == -2 && down == -2 && left == -2 && right == -2) {
            var3(n, rx, ry, 108, 198, 126, 198, 144, 198);
            ctx->merge_up = true;
            ctx->merge_down = true;
            ctx->merge_left = true;
            ctx->merge_right = true;
        } else if (up == num && down == num && left == num && right == num) {
            if (up_left == -2)
                var3(n, rx, ry, 18, 108, 18, 144, 18, 180);
            if (up_right == -2)
                var3(n, rx, ry, 0, 108, 0, 144, 0, 180);
            if (down_left == -2)
                var3(n, rx, ry, 18, 90, 18, 126, 18, 162);
            if (down_right == -2)
                var3(n, rx, ry, 0, 90, 0, 126, 0, 162);
        }
        return;
    }

    if (!is_grass(num) && !is_grass_special(num)) {
        if (up == -1 && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 234, 0, 252, 0, 270, 0);
            ctx->merge_down = true;
        } else if (up == -2 && down == -1 && left == num && right == num) {
            var3(n, rx, ry, 234, 18, 252, 18, 270, 18);
            ctx->merge_up = true;
        } else if (up == num && down == num && left == -1 && right == -2) {
            var3(n, rx, ry, 234, 36, 252, 36, 270, 36);
            ctx->merge_right = true;
        } else if (up == num && down == num && left == -2 && right == -1) {
            var3(n, rx, ry, 234, 54, 252, 54, 270, 54);
            ctx->merge_left = true;
        }
    }

    if (up != -1 && down != -1 && left == -1 && right == num) {

        if (up == -2 && down == num) {
            var3(n, rx, ry, 72, 144, 72, 162, 72, 180);
            ctx->merge_up = true;
        } else if (down == -2 && up == num) {
            var3(n, rx, ry, 72, 90, 72, 108, 72, 126);
            ctx->merge_down = true;
        }
    } else if (up != -1 && down != -1 && left == num && right == -1) {
        if (up == -2 && down == num) {
            var3(n, rx, ry, 90, 144, 90, 162, 90, 180);
            ctx->merge_up = true;
        } else if (down == -2 && up == num) {
            var3(n, rx, ry, 90, 90, 90, 108, 90, 126);
            ctx->merge_down = true;
        }
    } else if (up == -1 && down == num && left != -1 && right != -1) {
        if (left == -2 && right == num) {
            var3(n, rx, ry, 0, 198, 18, 198, 36, 198);
            ctx->merge_left = true;
        } else if (right == -2 && left == num) {
            var3(n, rx, ry, 54, 198, 72, 198, 90, 198);
            ctx->merge_right = true;
        }
    } else if (up == num && down == -1 && left != -1 && right != -1) {
        if (left == -2 && right == num) {
            var3(n, rx, ry, 0, 216, 18, 216, 36, 216);
            ctx->merge_left = true;
        } else if (right == -2 && left == num) {
            var3(n, rx, ry, 54, 216, 72, 216, 90, 216);
            ctx->merge_right = true;
        }
    } else if (up != -1 && down != -1 && left == -1 && right == -1) {
        if (up == -2 && down == -2) {
            var3(n, rx, ry, 108, 216, 108, 234, 108, 252);
            ctx->merge_up = true;
            ctx->merge_down = true;
        } else if (up == -2) {
            var3(n, rx, ry, 126, 144, 126, 162, 126, 180);
            ctx->merge_up = true;
        } else if (down == -2) {
            var3(n, rx, ry, 126, 90, 126, 108, 126, 126);
            ctx->merge_down = true;
        }
    } else if (up == -1 && down == -1 && left != -1 && right != -1) {
        if (left == -2 && right == -2) {
            var3(n, rx, ry, 162, 198, 180, 198, 198, 198);
            ctx->merge_left = true;
            ctx->merge_right = true;
        } else if (left == -2) {
            var3(n, rx, ry, 0, 252, 18, 252, 36, 252);
            ctx->merge_left = true;
        } else if (right == -2) {
            var3(n, rx, ry, 54, 252, 72, 252, 90, 252);
            ctx->merge_right = true;
        }
    } else if (up == -2 && down == -1 && left == -1 && right == -1) {
        var3(n, rx, ry, 108, 144, 108, 162, 108, 180);
        ctx->merge_up = true;
    } else if (up == -1 && down == -2 && left == -1 && right == -1) {
        var3(n, rx, ry, 108, 90, 108, 108, 108, 126);
        ctx->merge_down = true;
    } else if (up == -1 && down == -1 && left == -2 && right == -1) {
        var3(n, rx, ry, 0, 234, 18, 234, 36, 234);
        ctx->merge_left = true;
    } else if (up == -1 && down == -1 && left == -1 && right == -2) {
        var3(n, rx, ry, 54, 234, 72, 234, 90, 234);
        ctx->merge_right = true;
    }
}

/* WorldGen.cs 63949-64272: TileFrame's generic eight-neighbour rectangle
 * table once no merge rule set a frame. */
static void generic_frames(int32_t num, int32_t n, int32_t up, int32_t down,
                           int32_t left, int32_t right, int32_t up_left,
                           int32_t up_right, int32_t down_left,
                           int32_t down_right, int32_t *rx, int32_t *ry)
{
    if (up == num && down == num && left == num && right == num) {
        if (up_left != num && up_right != num)
            var3(n, rx, ry, 108, 18, 126, 18, 144, 18);
        else if (down_left != num && down_right != num)
            var3(n, rx, ry, 108, 36, 126, 36, 144, 36);
        else if (up_left != num && down_left != num)
            var3(n, rx, ry, 180, 0, 180, 18, 180, 36);
        else if (up_right != num && down_right != num)
            var3(n, rx, ry, 198, 0, 198, 18, 198, 36);
        else
            var3(n, rx, ry, 18, 18, 36, 18, 54, 18);
    } else if (up != num && down == num && left == num && right == num) {
        var3(n, rx, ry, 18, 0, 36, 0, 54, 0);
    } else if (up == num && down != num && left == num && right == num) {
        var3(n, rx, ry, 18, 36, 36, 36, 54, 36);
    } else if (up == num && down == num && left != num && right == num) {
        var3(n, rx, ry, 0, 0, 0, 18, 0, 36);
    } else if (up == num && down == num && left == num && right != num) {
        var3(n, rx, ry, 72, 0, 72, 18, 72, 36);
    } else if (up != num && down == num && left != num && right == num) {
        var3(n, rx, ry, 0, 54, 36, 54, 72, 54);
    } else if (up != num && down == num && left == num && right != num) {
        var3(n, rx, ry, 18, 54, 54, 54, 90, 54);
    } else if (up == num && down != num && left != num && right == num) {
        var3(n, rx, ry, 0, 72, 36, 72, 72, 72);
    } else if (up == num && down != num && left == num && right != num) {
        var3(n, rx, ry, 18, 72, 54, 72, 90, 72);
    } else if (up == num && down == num && left != num && right != num) {
        var3(n, rx, ry, 90, 0, 90, 18, 90, 36);
    } else if (up != num && down != num && left == num && right == num) {
        var3(n, rx, ry, 108, 72, 126, 72, 144, 72);
    } else if (up != num && down == num && left != num && right != num) {
        var3(n, rx, ry, 108, 0, 126, 0, 144, 0);
    } else if (up == num && down != num && left != num && right != num) {
        var3(n, rx, ry, 108, 54, 126, 54, 144, 54);
    } else if (up != num && down != num && left != num && right == num) {
        var3(n, rx, ry, 162, 0, 162, 18, 162, 36);
    } else if (up != num && down != num && left == num && right != num) {
        var3(n, rx, ry, 216, 0, 216, 18, 216, 36);
    } else if (up != num && down != num && left != num && right != num) {
        var3(n, rx, ry, 162, 54, 180, 54, 198, 54);
    }
}


static int tile_frame(tr_worldgen_sim_t *sim, tr_tile_frame_ctx_t *ctx,
                      int32_t i, int32_t j, int reset_frame);

/* WorldGen.cs tileReframeCount. Shared across nested TileFrame. */
static _Thread_local int32_t s_tile_reframe_count;

/* WorldGen.tileReframeCount recursion depth; cleared on sim load. */
void tr_worldgen_tile_core_reset_process_state(void)
{
    s_tile_reframe_count = 0;
}
static int maybe_reframe_cardinals(tr_worldgen_sim_t *sim,
                                   tr_tile_frame_ctx_t *ctx, int32_t i,
                                   int32_t j, int16_t old_x, int16_t old_y,
                                   int16_t new_x, int16_t new_y)
{
    int rc;

    if (!((new_x != old_x && new_y != old_y && old_x >= 0 && old_y >= 0)))
        return TR_WG_OK;
    s_tile_reframe_count++;
    if (s_tile_reframe_count < 25) {
        bool mu = ctx->merge_up;
        bool md = ctx->merge_down;
        bool ml = ctx->merge_left;
        bool mr = ctx->merge_right;

        /* WorldGen.cs 64381-64391 cardinal reframe. Unported neighbors
         * must not fail the center after resetFrame Next(0, 3) at 61534;
         * the 9-cell visit still frames them via core-then-extra. */
        rc = tile_frame(sim, ctx, i - 1, j, 0);
        if (rc < 0 && rc != TR_WG_ERR_UNIMPLEMENTED) {
            s_tile_reframe_count--;
            return rc;
        }
        rc = tile_frame(sim, ctx, i + 1, j, 0);
        if (rc < 0 && rc != TR_WG_ERR_UNIMPLEMENTED) {
            s_tile_reframe_count--;
            return rc;
        }
        rc = tile_frame(sim, ctx, i, j - 1, 0);
        if (rc < 0 && rc != TR_WG_ERR_UNIMPLEMENTED) {
            s_tile_reframe_count--;
            return rc;
        }
        rc = tile_frame(sim, ctx, i, j + 1, 0);
        if (rc < 0 && rc != TR_WG_ERR_UNIMPLEMENTED) {
            s_tile_reframe_count--;
            return rc;
        }
        ctx->merge_up = mu;
        ctx->merge_down = md;
        ctx->merge_left = ml;
        ctx->merge_right = mr;
    }
    s_tile_reframe_count--;
    return TR_WG_OK;
}

static int frame_dirt_cardinal(tr_worldgen_sim_t *sim, tr_tile_frame_ctx_t *ctx,
                               int32_t x, int32_t y, int32_t *slot,
                               bool *merge_flag)
{
    int rc;

    if (*slot <= -1 || (!is_tile_merge_dirt(*slot) && !is_snow(*slot)))
        return TR_WG_OK;
    rc = tile_frame(sim, ctx, x, y, 0);
    if (rc < 0)
        return rc;
    if (*merge_flag)
        *slot = TR_TILE_CORE_DIRT;
    return TR_WG_OK;
}

/* WorldGen.TileMergeAttemptFrametest(int lookfor) WorldGen.cs 59978-60015 */
static int merge_frametest(tr_worldgen_sim_t *sim, tr_tile_frame_ctx_t *ctx,
                           int32_t i, int32_t j, int32_t my, int32_t look,
                           int32_t *up, int32_t *down, int32_t *left,
                           int32_t *right, int32_t *up_left, int32_t *up_right,
                           int32_t *down_left, int32_t *down_right)
{
    int rc;

    if (*up == look) {
        rc = tile_frame(sim, ctx, i, j - 1, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_down)
            *up = my;
    }
    if (*down == look) {
        rc = tile_frame(sim, ctx, i, j + 1, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_up)
            *down = my;
    }
    if (*left == look) {
        rc = tile_frame(sim, ctx, i - 1, j, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_right)
            *left = my;
    }
    if (*right == look) {
        rc = tile_frame(sim, ctx, i + 1, j, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_left)
            *right = my;
    }
    if (*up_left == look)
        *up_left = my;
    if (*up_right == look)
        *up_right = my;
    if (*down_left == look)
        *down_left = my;
    if (*down_right == look)
        *down_right = my;
    return TR_WG_OK;
}

/* WorldGen.TileMergeAttemptFrametest(bool[] lookfor) WorldGen.cs 60017-60054 */
static int merge_frametest_set(tr_worldgen_sim_t *sim, tr_tile_frame_ctx_t *ctx,
                               int32_t i, int32_t j, int32_t my,
                               int (*lookfor)(int32_t), int32_t *up,
                               int32_t *down, int32_t *left, int32_t *right,
                               int32_t *up_left, int32_t *up_right,
                               int32_t *down_left, int32_t *down_right)
{
    int rc;

    if (*up > -1 && lookfor(*up)) {
        rc = tile_frame(sim, ctx, i, j - 1, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_down)
            *up = my;
    }
    if (*down > -1 && lookfor(*down)) {
        rc = tile_frame(sim, ctx, i, j + 1, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_up)
            *down = my;
    }
    if (*left > -1 && lookfor(*left)) {
        rc = tile_frame(sim, ctx, i - 1, j, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_right)
            *left = my;
    }
    if (*right > -1 && lookfor(*right)) {
        rc = tile_frame(sim, ctx, i + 1, j, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_left)
            *right = my;
    }
    if (*up_left > -1 && lookfor(*up_left))
        *up_left = my;
    if (*up_right > -1 && lookfor(*up_right))
        *up_right = my;
    if (*down_left > -1 && lookfor(*down_left))
        *down_left = my;
    if (*down_right > -1 && lookfor(*down_right))
        *down_right = my;
    return TR_WG_OK;
}

/*
 * TileID.Sets.MergesWithClouds is {196, 460}. Type 189 frametests those
 * neighbors. WorldGen.cs 61792.
 */
static int merge_frametest_clouds(tr_worldgen_sim_t *sim,
                                  tr_tile_frame_ctx_t *ctx, int32_t i,
                                  int32_t j, int32_t my, int32_t *up,
                                  int32_t *down, int32_t *left, int32_t *right,
                                  int32_t *up_left, int32_t *up_right,
                                  int32_t *down_left, int32_t *down_right)
{
    int rc;

    rc = merge_frametest(sim, ctx, i, j, my, TR_TILE_CORE_RAIN_CLOUD, up, down,
                         left, right, up_left, up_right, down_left,
                         down_right);
    if (rc < 0)
        return rc;
    return merge_frametest(sim, ctx, i, j, my, TR_TILE_SNOW_CLOUD, up, down,
                           left, right, up_left, up_right, down_left,
                           down_right);
}

/*
 * WorldGen.cs 60009-60046 TileMergeAttemptFrametest(bool[] HellSpecial).
 * HellSpecial is 58/75/76. Type 58 is already a supported ore center. 75 and
 * 76 are not this owner; recursive TileFrame of those IDs is skipped so the
 * ash center can still finish.
 */
static int merge_frametest_hell(tr_worldgen_sim_t *sim, tr_tile_frame_ctx_t *ctx,
                                int32_t i, int32_t j, int32_t my, int32_t *up,
                                int32_t *down, int32_t *left, int32_t *right,
                                int32_t *up_left, int32_t *up_right,
                                int32_t *down_left, int32_t *down_right)
{
    int rc;

    if (*up > -1 && tr_tile_sets_hell_special(*up)) {
        rc = tile_frame(sim, ctx, i, j - 1, 0);
        if (rc == TR_WG_ERR_UNIMPLEMENTED)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
        if (ctx->merge_down)
            *up = my;
    }
    if (*down > -1 && tr_tile_sets_hell_special(*down)) {
        rc = tile_frame(sim, ctx, i, j + 1, 0);
        if (rc == TR_WG_ERR_UNIMPLEMENTED)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
        if (ctx->merge_up)
            *down = my;
    }
    if (*left > -1 && tr_tile_sets_hell_special(*left)) {
        rc = tile_frame(sim, ctx, i - 1, j, 0);
        if (rc == TR_WG_ERR_UNIMPLEMENTED)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
        if (ctx->merge_right)
            *left = my;
    }
    if (*right > -1 && tr_tile_sets_hell_special(*right)) {
        rc = tile_frame(sim, ctx, i + 1, j, 0);
        if (rc == TR_WG_ERR_UNIMPLEMENTED)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
        if (ctx->merge_left)
            *right = my;
    }
    if (*up_left > -1 && tr_tile_sets_hell_special(*up_left))
        *up_left = my;
    if (*up_right > -1 && tr_tile_sets_hell_special(*up_right))
        *up_right = my;
    if (*down_left > -1 && tr_tile_sets_hell_special(*down_left))
        *down_left = my;
    if (*down_right > -1 && tr_tile_sets_hell_special(*down_right))
        *down_right = my;
    return TR_WG_OK;
}

static int can_kill_tile_basic(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    size_t above;
    int32_t type;
    int32_t atype;

    w = sim->world;
    if (!in_array(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id))
        return 0;
    type = (int32_t)w->tile_type[id];
    if (type == 10)
        return TR_WG_ERR_UNIMPLEMENTED;
    if (type == 138 || type == 484 || type == 664 || type == 665)
        return 1;
    if (y >= 1 && in_array(w, x, y - 1)) {
        above = tr_tile_id(w, x, y - 1);
        if (active_at(w, above)) {
            atype = (int32_t)w->tile_type[above];
            switch (atype) {
            case 5:
            case 21:
            case 26:
            case 72:
            case 77:
            case 88:
            case 323:
            case 467:
            case 488:
            case 470:
            case 475:
            case 441:
            case 468:
                if (atype != type)
                    return 0;
                break;
            default:
                break;
            }
        }
    }
    return 1;
}

/* WorldGen.CanPoundTile WorldGen.cs 59757-59814 */
int tr_worldgen_can_pound_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int32_t type;
    int ck;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!in_array(w, x, y) || !in_array(w, x, y - 1) || !in_array(w, x, y + 1))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    type = (int32_t)w->tile_type[id];
    switch (type) {
    case 10:
    case 48:
    case 137:
    case 138:
    case 232:
    case 380:
    case 387:
    case 388:
    case 476:
    case 484:
    case 664:
    case 665:
        return 0;
    default:
        break;
    }
    if (sim->gen && (type == 190 || type == 30))
        return 0;
    if (active_at(w, tr_tile_id(w, x, y - 1))) {
        switch (w->tile_type[tr_tile_id(w, x, y - 1)]) {
        case 21:
        case 26:
        case 77:
        case 88:
        case 235:
        case 237:
        case 441:
        case 467:
        case 468:
        case 470:
        case 475:
        case 488:
        case 597:
            return 0;
        default:
            break;
        }
    }
    ck = can_kill_tile_basic(sim, x, y);
    if (ck < 0)
        return ck;
    return ck;
}

int tr_worldgen_smooth_slope(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             int apply_to_neighbors)
{
    tr_world_t *w;
    size_t id;
    int rc;
    int pound;
    int sloped;
    int flag;
    int flag2;
    int flag3;
    int flag4;
    int flag5;
    int packed;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (apply_to_neighbors) {
        rc = tr_worldgen_smooth_slope(sim, x + 1, y, 0);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_smooth_slope(sim, x - 1, y, 0);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_smooth_slope(sim, x, y + 1, 0);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_smooth_slope(sim, x, y - 1, 0);
        if (rc < 0)
            return rc;
    }
    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    pound = tr_worldgen_can_pound_tile(sim, x, y);
    if (pound < 0)
        return pound;
    sloped = tr_worldgen_solid_or_sloped_tile(sim, x, y);
    if (sloped < 0)
        return sloped;
    if (!pound || !sloped)
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    flag = !tr_worldgen_tile_empty(sim, x, y - 1);
    sloped = tr_worldgen_solid_or_sloped_tile(sim, x, y - 1);
    if (sloped < 0)
        return sloped;
    flag2 = !sloped && flag;
    sloped = tr_worldgen_solid_or_sloped_tile(sim, x, y + 1);
    if (sloped < 0)
        return sloped;
    flag3 = sloped;
    sloped = tr_worldgen_solid_or_sloped_tile(sim, x - 1, y);
    if (sloped < 0)
        return sloped;
    flag4 = sloped;
    sloped = tr_worldgen_solid_or_sloped_tile(sim, x + 1, y);
    if (sloped < 0)
        return sloped;
    flag5 = sloped;
    packed = ((flag ? 1 : 0) << 3) | ((flag3 ? 1 : 0) << 2)
        | ((flag4 ? 1 : 0) << 1) | (flag5 ? 1 : 0);
    switch (packed) {
    case 10:
        if (!flag2) {
            set_half(w, id, 0);
            set_slope(w, id, 3);
        }
        break;
    case 9:
        if (!flag2) {
            set_half(w, id, 0);
            set_slope(w, id, 4);
        }
        break;
    case 6:
        set_half(w, id, 0);
        set_slope(w, id, 1);
        break;
    case 5:
        set_half(w, id, 0);
        set_slope(w, id, 2);
        break;
    case 4:
        set_slope(w, id, 0);
        set_half(w, id, 1);
        break;
    default:
        set_half(w, id, 0);
        set_slope(w, id, 0);
        break;
    }
    return TR_WG_OK;
}

/* WorldGen.GetStalagtiteStyle WorldGen.cs 28316-28358. */
static int get_stalagtite_style(const tr_world_t *w, int32_t x, int32_t y,
                                int32_t *style)
{
    int32_t fx;
    int32_t bucket;

    fx = w->state[tr_tile_id(w, x, y)].frame_x;
    bucket = fx / 54;
    switch (bucket) {
    case 0:
        *style = 7;
        return 1;
    case 1:
        *style = 0;
        return 1;
    case 4:
        *style = 1;
        return 1;
    case 5:
        *style = 2;
        return 1;
    case 6:
        *style = 3;
        return 1;
    case 7:
        *style = 4;
        return 1;
    case 8:
        *style = 5;
        return 1;
    case 9:
        *style = 6;
        return 1;
    case 10:
        *style = 8;
        return 1;
    case 11:
        *style = 9;
        return 1;
    case 12:
        *style = 10;
        return 1;
    default:
        return 0;
    }
}

/* WorldGen.GetDesiredStalagtiteStyle WorldGen.cs 28263-28314. */
static int get_desired_stalagtite_style(const tr_worldgen_sim_t *sim, int32_t x,
                                        int32_t j, int32_t *desired,
                                        int32_t *height, int32_t *y_out)
{
    const tr_world_t *w = sim->world;
    int32_t y = j;
    int32_t fy;
    int32_t host;
    size_t id;

    fy = w->state[tr_tile_id(w, x, y)].frame_y;
    *height = 1;
    if (fy == 72) {
        if (!in_array(w, x, y - 1))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)];
    } else if (fy == 90) {
        if (!in_array(w, x, y + 1))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y + 1)];
    } else if (fy >= 36) {
        if (fy == 54)
            y--;
        *height = 2;
        if (!in_array(w, x, y + 2))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y + 2)];
    } else {
        if (fy == 18)
            y--;
        *height = 2;
        if (!in_array(w, x, y - 1))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)];
    }
    *y_out = y;
    if (host == 1 || tr_worldgen_tbl_moss(host))
        *desired = 0;
    else if (host == 200)
        *desired = 10;
    else if (host == 164)
        *desired = 8;
    else if (host == 163)
        *desired = 9;
    else if (host == 117 || host == 402 || host == 403)
        *desired = 1;
    else if (host == 25 || host == 398 || host == 400)
        *desired = 2;
    else if (host == 203 || host == 399 || host == 401)
        *desired = 3;
    else if (host == 396 || host == 397)
        *desired = 4;
    else if (host == 367)
        *desired = 6;
    else if (host == 368)
        *desired = 5;
    else if (host == 161 || host == 147)
        *desired = 7;
    else
        return 0;
    (void)id;
    return 1;
}

/* WorldGen.UpdateStalagtiteStyle WorldGen.cs 28198-28261. */
static int update_stalagtite_style(tr_worldgen_sim_t *sim, int32_t x, int32_t j)
{
    tr_world_t *w = sim->world;
    int32_t style;
    int32_t desired;
    int32_t height;
    int32_t y;
    int32_t num;
    int32_t i;

    if (!in_array(w, x, j))
        return 1;
    if (!get_stalagtite_style(w, x, j, &style))
        return 0;
    if (!get_desired_stalagtite_style(sim, x, j, &desired, &height, &y))
        return 0;
    if (style != desired) {
        /* WorldGen.cs 28207 genRand.Next(3). */
        num = tr_rng_next_max(&sim->gen_rand, 3, SITE_TF_FRAME_NUMBER) * 18;
        switch (desired) {
        case 0:
            num += 54;
            break;
        case 1:
            num += 216;
            break;
        case 2:
            num += 270;
            break;
        case 3:
            num += 324;
            break;
        case 4:
            num += 378;
            break;
        case 5:
            num += 432;
            break;
        case 6:
            num += 486;
            break;
        case 7:
            break;
        case 8:
            num += 540;
            break;
        case 9:
            num += 594;
            break;
        case 10:
            num += 648;
            break;
        default:
            return 0;
        }
        for (i = y; i < y + height; i++) {
            if (!in_array(w, x, i))
                return TR_WG_ERR_RANGE;
            w->state[tr_tile_id(w, x, i)].frame_x = (int16_t)num;
            tr_tick_dirty_xy(x, i);
        }
    }
    return 1;
}

static int kill_invalid_tight(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              uint16_t type)
{
    tr_world_t *w = sim->world;
    size_t id;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id) || w->tile_type[id] != type)
        return TR_WG_OK;
    return tr_worldgen_kill_tile(sim, x, y);
}

static int restore_destroy_object(tr_worldgen_sim_t *sim, int rc)
{
    sim->destroy_object = false;
    return rc;
}

static int kill_type_cell(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          int32_t type)
{
    const tr_world_t *w = sim->world;
    size_t id;

    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id) || (int32_t)w->tile_type[id] != type)
        return TR_WG_OK;
    return tr_worldgen_kill_tile(sim, x, y);
}

static int reframe_rect(tr_worldgen_sim_t *sim, int32_t x0, int32_t y0,
                        int32_t x1, int32_t y1)
{
    int32_t x;
    int32_t y;
    int rc;

    for (x = x0; x < x1; x++) {
        for (y = y0; y < y1; y++) {
            rc = tr_worldgen_tile_frame(sim, x, y, 0);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 38961-39116 CheckOrb for life crystal 12, shadow orb 31,
 * aether crystal 639. Item/NPC drops skip when noTileActions. */
static int check_orb(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t fx;
    int32_t fy;
    int32_t num;
    int32_t num2;
    int32_t k;
    int32_t l;
    int broken = 0;
    int crimson = 0;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    fx = (int32_t)w->state[id].frame_x;
    fy = (int32_t)w->state[id].frame_y;
    /* WorldGen.cs 38967-38969. */
    if (fx >= 36)
        crimson = 1;
    num = (fx != 0 && fx != 36) ? (i - 1) : i;
    num2 = (fy != 0) ? (j - 1) : j;
    for (k = 0; k < 2; k++) {
        for (l = 0; l < 2; l++) {
            if (!in_array(w, num + k, num2 + l)) {
                broken = 1;
                break;
            }
            id = tr_tile_id(w, num + k, num2 + l);
            if (!nactive_at(w, id) || (int32_t)w->tile_type[id] != type) {
                broken = 1;
                break;
            }
        }
        if (broken)
            break;
        if (type == 12 || type == 639) {
            if (!tr_worldgen_solid_tile_allow_bottom_slope(sim, num + k,
                                                           num2 + 2)) {
                broken = 1;
                break;
            }
        }
    }
    if (!broken)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num; k < num + 2; k++) {
        for (l = num2; l < num2 + 2; l++) {
            int krc;

            /* WorldGen.cs 39003-39007. Full KillTile so type 31 dust RNG
             * (MakeTileDust genRand.Next(2)) runs on the remaining cells;
             * 12/639 take the same KillTile (WorldGen.cs 39011-39016).
             * Worldgen gen=true keeps the noItem basic path. */
            if (!sim->gen) {
                if (!in_array(w, k, l))
                    continue;
                id = tr_tile_id(w, k, l);
                if (!active_at(w, id) || (int32_t)w->tile_type[id] != type)
                    continue;
                krc = tr_worldgen_kill_tile(sim, k, l);
            } else {
                krc = kill_type_cell(sim, k, l, type);
            }
            if (krc < 0)
                return restore_destroy_object(sim, krc);
        }
    }
    /* WorldGen.cs 39011-39106. Drops run while destroyObject is still true. */
    if (!sim->gen && !sim->no_tile_actions) {
        int drc;

        /* WorldGen.cs 39021-39026: heart 29, aether crystal 109. */
        if (type == 12 || type == 639) {
            drc = tr_worldgen_tile_break_item(sim, num * 16, num2 * 16, 32, 32,
                                              type == 12 ? 29 : 109);
            if (drc < 0)
                return restore_destroy_object(sim, drc);
        }
        if (type == 31) {
            drc = tr_worldgen_orb_smash_drops(sim, num, num2, crimson);
            if (drc < 0)
                return restore_destroy_object(sim, drc);
        }
    }
    sim->destroy_object = false;
    return TR_WG_OK;
}

/* WorldGen.CheckTight WorldGen.cs 28360-28497 */
static int check_tight(tr_worldgen_sim_t *sim, int32_t x, int32_t j)
{
    tr_world_t *w = sim->world;
    int32_t num = j;
    int32_t fy;
    int flag;
    int upd;
    size_t id;
    uint16_t type;
    int rc;

    if (!in_array(w, x, j))
        return TR_WG_OK;
    id = tr_tile_id(w, x, j);
    fy = w->state[id].frame_y;
    if (fy == 72) {
        flag = tr_worldgen_solid_tile(sim, x, num - 1, 0);
        if (flag < 0)
            return flag;
        flag = flag ? 0 : 1;
        if (!flag) {
            upd = update_stalagtite_style(sim, x, num);
            if (upd < 0)
                return upd;
            if (!upd)
                flag = 1;
        }
        if (flag) {
            type = w->tile_type[id];
            sim->destroy_object = true;
            rc = kill_invalid_tight(sim, x, num, type);
            return restore_destroy_object(sim, rc);
        }
        return TR_WG_OK;
    }
    if (fy == 90) {
        flag = tr_worldgen_solid_tile(sim, x, num + 1, 0);
        if (flag < 0)
            return flag;
        flag = flag ? 0 : 1;
        if (!flag) {
            upd = update_stalagtite_style(sim, x, num);
            if (upd < 0)
                return upd;
            if (!upd)
                flag = 1;
        }
        if (flag) {
            type = w->tile_type[id];
            sim->destroy_object = true;
            rc = kill_invalid_tight(sim, x, num, type);
            return restore_destroy_object(sim, rc);
        }
        return TR_WG_OK;
    }
    if (fy >= 36) {
        if (fy == 54)
            num--;
        flag = tr_worldgen_solid_tile(sim, x, num + 2, 0);
        if (flag < 0)
            return flag;
        flag = flag ? 0 : 1;
        if (!in_array(w, x, num + 1) || !in_array(w, x, num))
            return TR_WG_ERR_UNIMPLEMENTED;
        if (w->tile_type[tr_tile_id(w, x, num + 1)] != w->tile_type[tr_tile_id(w, x, num)])
            flag = 1;
        if (w->state[tr_tile_id(w, x, num + 1)].frame_x
            != w->state[tr_tile_id(w, x, num)].frame_x)
            flag = 1;
        if (!flag) {
            upd = update_stalagtite_style(sim, x, num);
            if (upd < 0)
                return upd;
            if (!upd)
                flag = 1;
        }
        if (flag) {
            type = w->tile_type[id];
            sim->destroy_object = true;
            rc = kill_invalid_tight(sim, x, num, type);
            if (rc < 0 || rc == TR_WG_CS_EXCEPTION)
                return restore_destroy_object(sim, rc);
            rc = kill_invalid_tight(sim, x, num + 1, type);
            if (rc < 0 || rc == TR_WG_CS_EXCEPTION)
                return restore_destroy_object(sim, rc);
            return restore_destroy_object(sim, TR_WG_OK);
        }
        return TR_WG_OK;
    }
    if (fy == 18)
        num--;
    flag = tr_worldgen_solid_tile(sim, x, num - 1, 0);
    if (flag < 0)
        return flag;
    flag = flag ? 0 : 1;
    if (!in_array(w, x, num + 1) || !in_array(w, x, num))
        return TR_WG_ERR_UNIMPLEMENTED;
    if (w->tile_type[tr_tile_id(w, x, num + 1)] != w->tile_type[tr_tile_id(w, x, num)])
        flag = 1;
    if (w->state[tr_tile_id(w, x, num + 1)].frame_x
        != w->state[tr_tile_id(w, x, num)].frame_x)
        flag = 1;
    if (!flag) {
        upd = update_stalagtite_style(sim, x, num);
        if (upd < 0)
            return upd;
        if (!upd)
            flag = 1;
    }
    if (flag) {
        type = w->tile_type[id];
        sim->destroy_object = true;
        rc = kill_invalid_tight(sim, x, num, type);
        if (rc < 0 || rc == TR_WG_CS_EXCEPTION)
            return restore_destroy_object(sim, rc);
        rc = kill_invalid_tight(sim, x, num + 1, type);
        if (rc < 0 || rc == TR_WG_CS_EXCEPTION)
            return restore_destroy_object(sim, rc);
        return restore_destroy_object(sim, TR_WG_OK);
    }
    return TR_WG_OK;
}

/* Check2x2 drop. WorldGen.cs 33709-33914. */
static int32_t check_2x2_item(int32_t type, int32_t num5, int32_t num7)
{
    static const int16_t k_simple[][2] = {
        {521, 4327}, {522, 4328}, {523, 4329}, {524, 4330}, {525, 4331},
        {526, 4332}, {527, 4333}, {564, 4553}, {565, 4552}, {594, 4869},
        {621, 3750}, {622, 5008}, {598, 4880}, {360, 3072}, {580, 4846},
        {620, 4964}, {505, 4275}, {543, 4398}, {568, 4655}, {569, 4656},
        {570, 4657}, {85, 321}, {94, 352}, {95, 344}, {96, 345}, {97, 346},
        {98, 347}, {99, 348}, {335, 2700}, {411, 3545}, {173, 714},
        {125, 487}, {287, 2177}, {126, 488}, {132, 513}, {142, 581},
        {143, 582}, {282, 250}, {319, 2490}, {490, 4075}
    };
    static const int16_t k_100[] = {
        2227, 2522, 2541, 2555, 2570, 2664, 2665, 2666, 2667, 2668, 2825, 3168,
        3170, 3169, 3893, 3935, 3961, 4149, 4170, 4191, 4212, 4302, 4570, 5152,
        5173, 5194
    };
    static const int16_t k_172[] = {
        3147, 3149, 3148, 3896, 3946, 3972, 4160, 4181, 4202, 4223, 4312, 4581,
        5163, 5184, 5205
    };
    int32_t num14 = 0;
    size_t n;

    for (n = 0; n < sizeof(k_simple) / sizeof(k_simple[0]); n++)
        if (k_simple[n][0] == type)
            num14 = k_simple[n][1];
    if (type >= 288 && type <= 295)
        num14 = 2178 + type - 288;
    if (type >= 316 && type <= 318)
        num14 = 2439 + type - 316;
    if (type == 652)
        num14 = num7 < 3 ? 195 : (num7 >= 6 ? 331 : 62);
    if (type == 100) {
        /* Bathtubs... candelabras. */
        if (num5 == 0)
            num14 = 349;
        else if (num5 >= 1 && num5 <= 12)
            num14 = 2092 + num5 - 1;
        else if (num5 >= 13 && num5 <= 16)
            num14 = 2149 + num5 - 13;
        else if (num5 >= 17 && num5 <= 42)
            num14 = k_100[num5 - 17];
    }
    if (type == 172) {
        num14 = 2827 + num5;
        if (num5 >= 29 && num5 <= 43)
            num14 = k_172[num5 - 29];
    }
    return num14;
}

static int check_2x2(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num = 0;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7 = 0;
    int32_t k;
    int32_t l;
    int32_t item;
    size_t id;
    int flag = 0;
    int rc;

    /* WorldGen.Check2x2 WorldGen.cs 33573-34030. */
    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    num2 = (int32_t)w->state[id].frame_x / 18 * -1;
    if (num2 < -1) {
        num2 += 2;
        num = 36;
    }
    num2 += i;
    num3 = (type == 172) ? 38 : 36;
    num4 = (int32_t)w->state[id].frame_y;
    num5 = 0;
    while (num4 >= num3) {
        num4 -= num3;
        num5++;
    }
    num6 = j - num4 / 18;
    if (type == 652) {
        num7 = (int32_t)w->state[id].frame_x / 36;
        num2 = (int32_t)w->state[id].frame_x % 36 / 18 * -1 + i;
        num = num7 * 36;
    }
    for (k = num2; k < num2 + 2; k++) {
        for (l = num6; l < num6 + 2; l++) {
            /* Framing.GetTileSafely: out of the array reads an empty tile. */
            if (!in_array(w, k, l)) {
                flag = 1;
                break;
            }
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || w->state[id].frame_x != (int16_t)((k - num2) * 18 + num)
                || w->state[id].frame_y
                    != (int16_t)((l - num6) * 18 + num5 * num3)) {
                flag = 1;
                break;
            }
        }
        if (type == 95 || type == 126) {
            if (!in_array(w, k, num6 - 1))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, k, num6 - 1);
            if (!active_at(w, id) || !tr_worldgen_tbl_solid((int32_t)w->tile_type[id])
                || tr_worldgen_tbl_solid_top((int32_t)w->tile_type[id]))
                flag = 1;
        } else if (!tr_tile_sets_boulders(type) && type != 132) {
            if (!in_array(w, k, num6 + 2)) {
                flag = 1;
                continue;
            }
            id = tr_tile_id(w, k, num6 + 2);
            if (!active_at(w, id)
                || (!tr_worldgen_tbl_solid((int32_t)w->tile_type[id])
                    && !is_tile_table((int32_t)w->tile_type[id])))
                flag = 1;
            if (half_at(w, id))
                flag = 1;
        }
    }
    if (tr_tile_sets_boulders(type)) {
        int32_t t_left = 0;
        int32_t t_right = 0;
        int s0, s1;

        if (in_array(w, num2, num6 - 1))
            t_left = (int32_t)w->tile_type[tr_tile_id(w, num2, num6 - 1)];
        if (in_array(w, num2 + 1, num6 - 1))
            t_right = (int32_t)w->tile_type[tr_tile_id(w, num2 + 1, num6 - 1)];
        s0 = tr_worldgen_solid_tile_allow_bottom_slope(sim, num2, num6 + 2);
        s1 = tr_worldgen_solid_tile_allow_bottom_slope(sim, num2 + 1, num6 + 2);
        if (s0 < 0 || s1 < 0)
            return TR_WG_ERR_INVAL;
        /* WorldGen.cs 33625-33634. Chest/dresser above keeps the boulder. */
        if (!tr_tile_sets_basic_chest(t_left) && !tr_tile_sets_basic_chest(t_right)
            && !tr_tile_sets_basic_dresser(t_left)
            && !tr_tile_sets_basic_dresser(t_right)
            && !tr_tile_sets_basic_chest_fake(t_left)
            && !tr_tile_sets_basic_chest_fake(t_right)
            && t_left != 470 && t_right != 470 && t_left != 475 && t_right != 475
            && !s0 && !s1)
            flag = 1;
    } else if (type == 132) {
        /* Lever on a wall or floor. WorldGen.cs 33636-33694. */
        int flag2 = 0;
        int32_t m, n2;
        flag = 0;
        id = tr_tile_id(w, i, j);
        num6 = (int32_t)w->state[id].frame_y / 18 * -1;
        num6 += j;
        num = 0;
        num2 = (int32_t)w->state[id].frame_x / 18 * -1;
        while (num2 < -1) {
            num2 += 2;
            num += 36;
        }
        num2 += i;
        if (!in_array(w, num2, num6) || !in_array(w, num2 + 1, num6 + 2))
            return TR_WG_CS_EXCEPTION;
        for (m = num2; m < num2 + 2; m++) {
            for (n2 = num6; n2 < num6 + 2; n2++) {
                id = tr_tile_id(w, m, n2);
                if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                    || w->state[id].frame_x != (int16_t)((m - num2) * 18 + num)
                    || w->state[id].frame_y != (int16_t)((n2 - num6) * 18))
                    flag = 1;
            }
        }
        for (m = num2; m < num2 + 2; m++) {
            size_t bid = tr_tile_id(w, m, num6 + 2);
            int32_t bt = (int32_t)w->tile_type[bid];
            int32_t sl = slope_at(w, bid);
            if (!active_at(w, bid)
                || (!tr_worldgen_tbl_solid(bt) && !tr_worldgen_tbl_solid_top(bt))
                || half_at(w, bid) || (sl != 0 && sl != 3 && sl != 4))
                flag2 = 1;
        }
        if (flag2) {
            if (w->wall_type[tr_tile_id(w, num2, num6)] < 1
                || w->wall_type[tr_tile_id(w, num2 + 1, num6)] < 1
                || w->wall_type[tr_tile_id(w, num2, num6 + 1)] < 1
                || w->wall_type[tr_tile_id(w, num2 + 1, num6 + 1)] < 1) {
                flag = 1;
            } else if (num < 72) {
                for (m = num2; m < num2 + 2; m++)
                    for (n2 = num6; n2 < num6 + 2; n2++)
                        w->state[tr_tile_id(w, m, n2)].frame_x += 72;
            }
        } else if (num >= 72) {
            for (m = num2; m < num2 + 2; m++)
                for (n2 = num6; n2 < num6 + 2; n2++)
                    w->state[tr_tile_id(w, m, n2)].frame_x -= 72;
        }
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num2; k < num2 + 2; k++) {
        for (l = num6; l < num6 + 2; l++) {
            if (!in_array(w, k, l))
                continue;
            id = tr_tile_id(w, k, l);
            if ((int32_t)w->tile_type[id] == type && active_at(w, id)) {
                rc = tr_worldgen_kill_tile(sim, k, l);
                if (rc < 0)
                    return restore_destroy_object(sim, rc);
            }
        }
    }
    if (!sim->gen) {
        item = check_2x2_item(type, num5, num7);
        if (item != 0) {
            rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, item);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
        /* Boulder projectiles WorldGen.cs 33916-33935. */
        if (type == 138 || type == 484 || type == 654 || type == 664 || type == 665) {
            float px = (float)(num2 * 16) + 15.5f;
            float py = (float)(num6 * 16 + 16);
            int32_t ptype = 99, dmg = 70;
            if (type == 484) { ptype = 727; dmg = 35; }
            if (type == 664) ptype = 1013;
            if (type == 665) ptype = 1014;
            if (type == 654) {
                px = (float)(num2 * 16 + 8);
                py = (float)(num6 * 16 + 8);
                ptype = 1002;
                dmg = 400;
            }
            rc = tr_worldgen_tile_break_projectile(sim, px, py, ptype, dmg, 10.0f);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    }
    sim->destroy_object = false;
    for (k = num2 - 1; k < num2 + 3; k++) {
        for (l = num6 - 1; l < num6 + 3; l++) {
            rc = tr_worldgen_tile_frame(sim, k, l, 0);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}

static int check_super_485(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.cs 33329-33571 CheckSuper for type 485 (AntlionEggs). */
    tr_world_t *w = sim->world;
    size_t id;
    int32_t width = 2;
    int32_t height = 2;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    int32_t fx;
    int32_t fy;
    int flag5 = 0;
    int flag10 = 1;
    int solid;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    fx = (int32_t)w->state[id].frame_x;
    fy = (int32_t)w->state[id].frame_y;
    num2 = x - (fx / 18 % width);
    num3 = y - (fy / 18 % height);
    num4 = fx / 36;
    for (i = 0; i < width; i++) {
        for (j = 0; j < height; j++) {
            if (!in_array(w, num2 + i, num3 + j)) {
                flag5 = 1;
                continue;
            }
            id = tr_tile_id(w, num2 + i, num3 + j);
            if (!active_at(w, id)
                || w->tile_type[id] != (uint16_t)TR_TILE_CORE_ANTLION_EGGS
                || w->state[id].frame_x
                    != (int16_t)(num4 * 36 + i * 18)
                || w->state[id].frame_y != (int16_t)(j * 18))
                flag5 = 1;
        }
    }
    for (i = 0; i < width; i++) {
        if (!in_array(w, num2 + i, num3 + height)) {
            flag10 = 0;
            break;
        }
        id = tr_tile_id(w, num2 + i, num3 + height);
        solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[id]);
        if (solid < 0)
            solid = tr_worldgen_tbl_solid((int32_t)w->tile_type[id]);
        if (!nactive_at(w, id) || !solid
            || tr_worldgen_tbl_solid_top((int32_t)w->tile_type[id])
            || tr_tile_sets_main_tile_no_attach((int32_t)w->tile_type[id])
            || block_type_at(w, id) != 0)
            flag10 = 0;
    }
    if (!flag10)
        flag5 = 1;
    if (flag5) {
        /* WorldGen.CheckSuper 33328 destroy loop; NPC spawn skipped while gen. */
        sim->destroy_object = true;
        for (i = 0; i < width; i++) {
            for (j = 0; j < height; j++) {
                if (!in_array(w, num2 + i, num3 + j))
                    continue;
                id = tr_tile_id(w, num2 + i, num3 + j);
                if (active_at(w, id)
                    && w->tile_type[id] == (uint16_t)TR_TILE_CORE_ANTLION_EGGS) {
                    rc = tr_worldgen_kill_tile(sim, num2 + i, num3 + j);
                    if (rc < 0 || rc == TR_WG_CS_EXCEPTION)
                        return restore_destroy_object(sim, rc);
                }
            }
        }
        /* WorldGen.cs 33565-33570: TileFrame the (width+2)x(height+2)
         * neighborhood after destroyObject is cleared. KillTile's 3x3
         * does not cover the far corner of this 2x2. */
        sim->destroy_object = false;
        for (i = -1; i < width + 1; i++) {
            for (j = -1; j < height + 1; j++) {
                rc = tr_worldgen_tile_frame(sim, num2 + i, num3 + j, 0);
                if (rc < 0)
                    return rc;
            }
        }
        return TR_WG_OK;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 33328-33571 CheckSuper for type 444 (bee hive 2x2). */
static int check_super_444(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t width = 2;
    int32_t height = 2;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int32_t j;
    int32_t fx;
    int32_t fy;
    int flag5 = 0;
    int flag6 = 0;
    int flag9 = 1;
    int solid;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    fx = (int32_t)w->state[id].frame_x;
    fy = (int32_t)w->state[id].frame_y;
    num2 = x - (fx / 18 % width);
    num3 = y - (fy / 18 % height);
    for (i = 0; i < width; i++) {
        for (j = 0; j < height; j++) {
            if (!in_array(w, num2 + i, num3 + j)) {
                flag5 = 1;
                continue;
            }
            id = tr_tile_id(w, num2 + i, num3 + j);
            if (!active_at(w, id) || w->tile_type[id] != 444u
                || w->state[id].frame_x != (int16_t)(i * 18)
                || w->state[id].frame_y != (int16_t)(j * 18))
                flag5 = 1;
        }
    }
    for (i = 0; i < width; i++) {
        if (!in_array(w, num2 + i, num3 - 1)) {
            flag9 = 0;
            break;
        }
        id = tr_tile_id(w, num2 + i, num3 - 1);
        solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[id]);
        if (solid < 0)
            solid = tr_worldgen_tbl_solid((int32_t)w->tile_type[id]);
        if (!nactive_at(w, id) || !solid
            || tr_worldgen_tbl_solid_top((int32_t)w->tile_type[id])
            || tr_tile_sets_main_tile_no_attach((int32_t)w->tile_type[id])
            || block_type_at(w, id) != 0)
            flag9 = 0;
    }
    if (!flag9)
        flag5 = 1;
    for (i = 0; i < width; i++) {
        for (j = 0; j < height; j++) {
            if (!in_array(w, num2 + i, num3 + j))
                continue;
            id = tr_tile_id(w, num2 + i, num3 + j);
            if (w->liquid[id].amount > 0) {
                flag5 = 1;
                flag6 = 1;
            }
        }
    }
    if (!flag5)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (i = 0; i < width; i++) {
        for (j = 0; j < height; j++) {
            if (!in_array(w, num2 + i, num3 + j))
                continue;
            id = tr_tile_id(w, num2 + i, num3 + j);
            if (active_at(w, id) && w->tile_type[id] == 444u) {
                rc = tr_worldgen_kill_tile(sim, num2 + i, num3 + j);
                if (rc < 0 || rc == TR_WG_CS_EXCEPTION)
                    return restore_destroy_object(sim, rc);
            }
        }
    }
    /* WorldGen.cs 33559-33560: projectile 655 skipped while gen, and when
     * liquid (flag6) caused the break. Item drops skipped while gen. */
    (void)flag6;
    rc = restore_destroy_object(sim, TR_WG_OK);
    if (rc != TR_WG_OK)
        return rc;
    return reframe_rect(sim, num2 - 1, num3 - 1, num2 + width + 1,
                        num3 + height + 1);
}

static int clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static void write_tile_frame(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                             int16_t fx, int16_t fy)
{
    size_t id;

    id = tr_tile_id(w, x, y);
    w->tile_type[id] = type;
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->state[id].frame_x = fx;
    w->state[id].frame_y = fy;
}

/* WorldGen.PlaceUncheckedStalactite WorldGen.cs 27961-28188. */
static int place_unchecked_stalactite(tr_worldgen_sim_t *sim, int32_t x,
                                      int32_t y, int prefer_small,
                                      int32_t variation)
{
    tr_world_t *w = sim->world;
    int32_t host;
    int32_t num;
    int solid;
    int active_here;
    int active_below;
    int active_above;

    variation = clamp_i32(variation, 0, 2);
    if (!in_array(w, x, y) || !in_array(w, x, y - 1) || !in_array(w, x, y + 1))
        return TR_WG_OK;
    solid = tr_worldgen_solid_tile(sim, x, y - 1, 0);
    active_here = active_at(w, tr_tile_id(w, x, y));
    active_below = active_at(w, tr_tile_id(w, x, y + 1));
    if (solid && !active_here && !active_below) {
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)];
        if (host == 147 || host == 161 || host == 163 || host == 164
            || host == 200) {
            num = variation * 18;
            if (prefer_small)
                write_tile_frame(w, x, y, 165, (int16_t)num, 72);
            else {
                write_tile_frame(w, x, y, 165, (int16_t)num, 0);
                write_tile_frame(w, x, y + 1, 165, (int16_t)num, 18);
            }
        }
        if (host == 1 || tr_worldgen_tbl_moss(host) || host == 117
            || host == 25 || host == 203) {
            num = 54 + variation * 18;
            if (prefer_small)
                write_tile_frame(w, x, y, 165, (int16_t)num, 72);
            else {
                write_tile_frame(w, x, y, 165, (int16_t)num, 0);
                write_tile_frame(w, x, y + 1, 165, (int16_t)num, 18);
            }
        }
        if (host == 225) {
            num = 162 + variation * 18;
            write_tile_frame(w, x, y, 165, (int16_t)num, 72);
        }
        if (host == 396 || host == 397) {
            num = 378 + variation * 18;
            if (prefer_small)
                write_tile_frame(w, x, y, 165, (int16_t)num, 72);
            else {
                write_tile_frame(w, x, y, 165, (int16_t)num, 0);
                write_tile_frame(w, x, y + 1, 165, (int16_t)num, 18);
            }
        }
        if (host == 368) {
            num = 432 + variation * 18;
            if (prefer_small)
                write_tile_frame(w, x, y, 165, (int16_t)num, 72);
            else {
                write_tile_frame(w, x, y, 165, (int16_t)num, 0);
                write_tile_frame(w, x, y + 1, 165, (int16_t)num, 18);
            }
        }
        if (host == 367) {
            num = 486 + variation * 18;
            if (prefer_small)
                write_tile_frame(w, x, y, 165, (int16_t)num, 72);
            else {
                write_tile_frame(w, x, y, 165, (int16_t)num, 0);
                write_tile_frame(w, x, y + 1, 165, (int16_t)num, 18);
            }
        }
        return TR_WG_OK;
    }
    solid = tr_worldgen_solid_tile(sim, x, y + 1, 0);
    active_above = active_at(w, tr_tile_id(w, x, y - 1));
    if (!solid || active_here || active_above)
        return TR_WG_OK;
    host = (int32_t)w->tile_type[tr_tile_id(w, x, y + 1)];
    if (host == 1 || tr_worldgen_tbl_moss(host)
        || (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)] == 117
        || (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)] == 25
        || (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)] == 203) {
        num = 54 + variation * 18;
        if (prefer_small)
            write_tile_frame(w, x, y, 165, (int16_t)num, 90);
        else {
            write_tile_frame(w, x, y - 1, 165, (int16_t)num, 36);
            write_tile_frame(w, x, y, 165, (int16_t)num, 54);
        }
    }
    if (host == 225) {
        num = 162 + variation * 18;
        write_tile_frame(w, x, y, 165, (int16_t)num, 90);
    }
    if (host == 396 || host == 397) {
        num = 378 + variation * 18;
        if (prefer_small)
            write_tile_frame(w, x, y, 165, (int16_t)num, 90);
        else {
            write_tile_frame(w, x, y - 1, 165, (int16_t)num, 36);
            write_tile_frame(w, x, y, 165, (int16_t)num, 54);
        }
    }
    if (host == 368) {
        num = 432 + variation * 18;
        if (prefer_small)
            write_tile_frame(w, x, y, 165, (int16_t)num, 90);
        else {
            write_tile_frame(w, x, y - 1, 165, (int16_t)num, 36);
            write_tile_frame(w, x, y, 165, (int16_t)num, 54);
        }
    }
    if (host == 367) {
        num = 486 + variation * 18;
        if (prefer_small)
            write_tile_frame(w, x, y, 165, (int16_t)num, 90);
        else {
            write_tile_frame(w, x, y - 1, 165, (int16_t)num, 36);
            write_tile_frame(w, x, y, 165, (int16_t)num, 54);
        }
    }
    return TR_WG_OK;
}

static int place_tight(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int prefer;
    int32_t variation;
    int rc;

    if (!in_array(sim->world, x, y))
        return TR_WG_OK;
    if (liquid_type_at(sim->world, tr_tile_id(sim->world, x, y))
        == TR_LIQUID_SHIMMER)
        return TR_WG_OK;
    prefer = tr_rng_next_max(&sim->gen_rand, 2, SITE_PT_TIGHT_SMALL) == 0;
    variation = tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_TIGHT_VAR);
    rc = place_unchecked_stalactite(sim, x, y, prefer, variation);
    if (rc != TR_WG_OK)
        return rc;
    /* WorldGen.cs 27956: if (Main.tile[x, y].type == 165) CheckTight.
     * Does not require active (leftover type 165 still frames). */
    if (in_array(sim->world, x, y)
        && sim->world->tile_type[tr_tile_id(sim->world, x, y)] == 165u)
        return check_tight(sim, x, y);
    return TR_WG_OK;
}

static int runtime_tile_solid(const tr_worldgen_sim_t *sim, int32_t type);
static int runtime_tile_solid_top(const tr_worldgen_sim_t *sim, int32_t type);

/* WorldGen.CanPlaceSink WorldGen.cs 36888-36910 */
static int can_place_sink(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    int result = 1;
    int32_t i, j;
    if (x < 5 || x > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return 0;
    x--;
    y--;
    for (i = 0; i < 2; i++) {
        int st;
        for (j = 0; j < 2; j++)
            if (in_array(w, x + i, y + j) && active_at(w, tr_tile_id(w, x + i, y + j)))
                result = 0;
        if (!in_array(w, x + i, y + 2) || !nactive_at(w, tr_tile_id(w, x + i, y + 2))) {
            result = 0;
            continue;
        }
        st = tr_worldgen_solid_tile(sim, x + i, y + 2, 0);
        if (st < 0)
            return st;
        if (!st)
            result = 0;
    }
    return result;
}

/* WorldGen.Place6x3 WorldGen.cs 35627-35665 (direction and style unused
 * by PlaceTile's call). */
static int place_6x3(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i, j, num = 0;
    if (x < 5 || x > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return TR_WG_OK;
    for (i = x - 3; i < x + 3; i++) {
        size_t bid;
        int st;
        for (j = y - 2; j <= y; j++) {
            if (!in_array(w, i, j))
                return TR_WG_CS_EXCEPTION;
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        if (!in_array(w, i, y + 1))
            return TR_WG_CS_EXCEPTION;
        bid = tr_tile_id(w, i, y + 1);
        st = tr_worldgen_solid_tile2(sim, i, y + 1);
        if (st < 0)
            return st;
        if (!st && (!nactive_at(w, bid)
                    || !runtime_tile_solid_top(sim, (int32_t)w->tile_type[bid])
                    || w->state[bid].frame_y != 0))
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    for (i = x - 3; i < x + 3; i++) {
        int32_t num2 = 0;
        for (j = y - 2; j <= y; j++) {
            write_tile_frame(w, i, j, type, (int16_t)num, (int16_t)num2);
            num2 += 18;
        }
        num += 18;
    }
    return TR_WG_OK;
}

/* WorldGen.PlaceOnTable1x1 WorldGen.cs 30798-30828 */
static int place_on_table_1x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type,
                              int32_t style)
{
    tr_world_t *w = sim->world;
    size_t id, bid;
    int32_t bt;
    int flag = 0;
    if (!in_array(w, x, y) || !in_array(w, x, y + 1))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    bid = tr_tile_id(w, x, y + 1);
    bt = (int32_t)w->tile_type[bid];
    if (!active_at(w, id) && nactive_at(w, bid) && is_tile_table(bt))
        flag = 1;
    if (type == 78 && !active_at(w, id) && nactive_at(w, bid) && runtime_tile_solid(sim, bt)
        && !half_at(w, bid) && slope_at(w, bid) == 0)
        flag = 1;
    if (!flag)
        return TR_WG_OK;
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = (uint16_t)type;
    if (type == 33) {
        w->state[id].frame_x = 0;
        w->state[id].frame_y = (int16_t)(style * 22);
    } else {
        w->state[id].frame_x = (int16_t)(style * 18);
        w->state[id].frame_y = 0;
    }
    if (type == 50)
        w->state[id].frame_x = (int16_t)(18 * tr_rng_next_max(&sim->gen_rand, 5, 30826u));
    dirty_id(w, id);
    return TR_WG_OK;
}

#define PT_IN(x, y) do { if (!in_array(w, (x), (y))) return TR_WG_CS_EXCEPTION; } while (0)

static int pt_solid_block(const tr_worldgen_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    /* nactive && tileSolid && !tileSolidTop */
    size_t id = tr_tile_id(w, x, y);
    int32_t t = (int32_t)w->tile_type[id];
    return nactive_at(w, id) && runtime_tile_solid(sim, t) && !runtime_tile_solid_top(sim, t);
}

/* WorldGen.PlaceLogicTiles WorldGen.cs 30771-30796 */
static int place_logic_tiles(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type,
                             int32_t style)
{
    tr_world_t *w = sim->world;
    size_t id;
    PT_IN(x, y);
    PT_IN(x, y + 1);
    id = tr_tile_id(w, x, y);
    if (type == 419) {
        size_t b = tr_tile_id(w, x, y + 1);
        if (active_at(w, b) && (w->tile_type[b] == 419 || w->tile_type[b] == 420))
            write_tile_frame(w, x, y, (uint16_t)type, (int16_t)(style * 18), 0);
    } else if (!active_at(w, id)) {
        write_tile_frame(w, x, y, (uint16_t)type, 0, (int16_t)(18 * style));
    }
    return TR_WG_OK;
}

/* WorldGen.PlaceSign WorldGen.cs 29542-29607 */
static int place_sign(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type)
{
    tr_world_t *w = sim->world;
    int32_t num5 = x, num6 = y, num7 = 0, k, l;
    int st0, st1;
    if (x - 2 < 0 || x + 3 > max_x(sim) || y - 2 < 0 || y + 3 > max_y(sim))
        return TR_WG_OK;
    PT_IN(x - 1, y - 1);
    PT_IN(x + 1, y + 1);
    st0 = tr_worldgen_solid_tile2(sim, x, y + 1);
    if (st0 < 0)
        return st0;
    st1 = st0 ? tr_worldgen_solid_tile2(sim, x + 1, y + 1) : 0;
    if (st1 < 0)
        return st1;
    if (st0 && st1) {
        num6--;
        num7 = 0;
    } else if (pt_solid_block(sim, w, x, y - 1) && pt_solid_block(sim, w, x + 1, y - 1)) {
        num7 = 1;
    } else if (pt_solid_block(sim, w, x - 1, y)
               && !tr_tile_sets_main_tile_no_attach((int32_t)w->tile_type[tr_tile_id(w, x - 1, y)])
               && pt_solid_block(sim, w, x - 1, y + 1)
               && !tr_tile_sets_main_tile_no_attach((int32_t)w->tile_type[tr_tile_id(w, x - 1, y + 1)])) {
        num7 = 2;
    } else if (pt_solid_block(sim, w, x + 1, y)
               && !tr_tile_sets_main_tile_no_attach((int32_t)w->tile_type[tr_tile_id(w, x + 1, y)])
               && pt_solid_block(sim, w, x + 1, y + 1)
               && !tr_tile_sets_main_tile_no_attach((int32_t)w->tile_type[tr_tile_id(w, x + 1, y + 1)])) {
        num5--;
        num7 = 3;
    } else {
        if (w->wall_type[tr_tile_id(w, num5, num6)] <= 0
            || w->wall_type[tr_tile_id(w, num5 + 1, num6)] <= 0
            || w->wall_type[tr_tile_id(w, num5, num6 + 1)] <= 0
            || w->wall_type[tr_tile_id(w, num5 + 1, num6 + 1)] <= 0)
            return TR_WG_OK;
        num7 = 4;
    }
    PT_IN(num5, num6);
    PT_IN(num5 + 1, num6 + 1);
    if (active_at(w, tr_tile_id(w, num5, num6)) || active_at(w, tr_tile_id(w, num5 + 1, num6))
        || active_at(w, tr_tile_id(w, num5, num6 + 1))
        || active_at(w, tr_tile_id(w, num5 + 1, num6 + 1)))
        return TR_WG_OK;
    for (k = 0; k < 2; k++)
        for (l = 0; l < 2; l++)
            write_tile_frame(w, num5 + k, num6 + l, type, (int16_t)(36 * num7 + 18 * k),
                             (int16_t)(18 * l));
    return TR_WG_OK;
}

/* WorldGen.Place1x2Top WorldGen.cs 31770-31790 */
static int place_1x2_top(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                         int32_t style)
{
    tr_world_t *w = sim->world;
    PT_IN(x, y - 1);
    PT_IN(x, y + 1);
    if (pt_solid_block(sim, w, x, y - 1) && !active_at(w, tr_tile_id(w, x, y + 1))) {
        int16_t num = (int16_t)(style * 36);
        write_tile_frame(w, x, y, type, 0, num);
        write_tile_frame(w, x, y + 1, type, 0, (int16_t)(num + 18));
    }
    return TR_WG_OK;
}

/* WorldGen.Place2x2Horizontal WorldGen.cs 29609-29656 */
static int place_2x2_horizontal(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                                int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num5 = y, k, l;
    int st;
    if (x - 2 < 0 || x + 3 > max_x(sim) || y - 2 < 0 || y + 3 > max_y(sim))
        return TR_WG_OK;
    st = tr_worldgen_solid_tile2(sim, x, y + 1);
    if (st < 0)
        return st;
    if (st) {
        st = tr_worldgen_solid_tile2(sim, x + 1, y + 1);
        if (st < 0)
            return st;
    }
    if (!st)
        return TR_WG_OK;
    num5--;
    PT_IN(x, num5);
    PT_IN(x + 1, num5 + 1);
    if (active_at(w, tr_tile_id(w, x, num5)) || active_at(w, tr_tile_id(w, x + 1, num5))
        || active_at(w, tr_tile_id(w, x, num5 + 1)) || active_at(w, tr_tile_id(w, x + 1, num5 + 1)))
        return TR_WG_OK;
    for (k = 0; k < 2; k++)
        for (l = 0; l < 2; l++)
            write_tile_frame(w, x + k, num5 + l, type, (int16_t)(36 * style + 18 * k),
                             (int16_t)(18 * l));
    return TR_WG_OK;
}

/* WorldGen.Place1xX WorldGen.cs 28499-28526 */
static int place_1x_x(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                      int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = style * 18, num2 = type == 92 ? 6 : 3, i, j;
    int flag = 1;
    int st;
    for (i = y - num2 + 1; i < y + 1; i++) {
        PT_IN(x, i);
        if (active_at(w, tr_tile_id(w, x, i)))
            flag = 0;
        if (type == 93 && w->liquid[tr_tile_id(w, x, i)].amount > 0)
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    st = tr_worldgen_solid_tile2(sim, x, y + 1);
    if (st < 0)
        return st;
    if (!st)
        return TR_WG_OK;
    for (j = 0; j < num2; j++)
        write_tile_frame(w, x, y - num2 + 1 + j, type, 0, (int16_t)(j * 18 + num2 * num));
    return TR_WG_OK;
}

/* WorldGen.PlaceMB WorldGen.cs 36387-36428 */
static int place_mb(tr_worldgen_sim_t *sim, int32_t x0, int32_t y, uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = x0 + 1, i, j;
    int flag = 1;
    if (num < 5 || num > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return TR_WG_OK;
    for (i = num - 1; i < num + 1; i++) {
        size_t b;
        int32_t bt;
        for (j = y - 1; j < y + 1; j++) {
            PT_IN(i, j);
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        PT_IN(i, y + 1);
        b = tr_tile_id(w, i, y + 1);
        bt = (int32_t)w->tile_type[b];
        if (!active_at(w, b) || half_at(w, b)
            || (!runtime_tile_solid(sim, bt) && !is_tile_table(bt)))
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    write_tile_frame(w, num - 1, y - 1, type, 0, (int16_t)(style * 36));
    write_tile_frame(w, num, y - 1, type, 18, (int16_t)(style * 36));
    write_tile_frame(w, num - 1, y, type, 0, (int16_t)(style * 36 + 18));
    write_tile_frame(w, num, y, type, 18, (int16_t)(style * 36 + 18));
    return TR_WG_OK;
}

/* WorldGen.Place4x2 WorldGen.cs 35667-35728 */
static int place_4x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t direction, int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i, j;
    int16_t num;
    int32_t num2;
    if (x < 5 || x > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return TR_WG_OK;
    for (i = x - 1; i < x + 3; i++) {
        int st;
        for (j = y - 1; j < y + 1; j++) {
            PT_IN(i, j);
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        st = tr_worldgen_solid_tile2(sim, i, y + 1);
        if (st < 0)
            return st;
        if (!st)
            flag = 0;
    }
    num = direction == 1 ? 72 : 0;
    num2 = 36 * style;
    if (!flag)
        return TR_WG_OK;
    for (i = 0; i < 4; i++) {
        write_tile_frame(w, x - 1 + i, y - 1, type, (int16_t)(18 * i + num), (int16_t)num2);
        write_tile_frame(w, x - 1 + i, y, type, (int16_t)(18 * i + num), (int16_t)(num2 + 18));
    }
    return TR_WG_OK;
}

/* WorldGen.Place2x2Style WorldGen.cs 37149-37199 */
static int place_2x2_style(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                           int32_t style)
{
    tr_world_t *w = sim->world;
    int16_t num = 0, num2;
    int flag = 1;
    int32_t i, j;
    if (x < 5 || x > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return TR_WG_OK;
    if (type == 254)
        num = (int16_t)((x % 12 / 2) * 36);
    for (i = x - 1; i < x + 1; i++) {
        int st;
        int32_t bt;
        for (j = y - 1; j < y + 1; j++) {
            PT_IN(i, j);
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        PT_IN(i, y + 1);
        st = tr_worldgen_solid_tile(sim, i, y + 1, 0);
        if (st < 0)
            return st;
        if (!st)
            flag = 0;
        bt = (int32_t)w->tile_type[tr_tile_id(w, i, y + 1)];
        if (type == 254 && bt != 2 && bt != 477 && bt != 492 && bt != 109)
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    num2 = (int16_t)(36 * style);
    write_tile_frame(w, x - 1, y - 1, type, num2, num);
    write_tile_frame(w, x, y - 1, type, (int16_t)(num2 + 18), num);
    write_tile_frame(w, x - 1, y, type, num2, (int16_t)(num + 18));
    write_tile_frame(w, x, y, type, (int16_t)(num2 + 18), (int16_t)(num + 18));
    return TR_WG_OK;
}

/* WorldGen.Place5x4 WorldGen.cs 36954-37002. The C# writes column x + 1
 * twice (num + 18, then num + 36) and never column x + 2. */
static int place_5x4(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i, j, k, num;
    if (x < 5 || x > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return TR_WG_OK;
    for (i = x - 2; i < x + 3; i++) {
        int st;
        for (j = y - 3; j < y + 1; j++) {
            PT_IN(i, j);
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        st = tr_worldgen_solid_tile2(sim, i, y + 1);
        if (st < 0)
            return st;
        if (!st)
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    num = style * 54;
    for (k = -3; k <= 0; k++) {
        int16_t fy = (int16_t)((3 + k) * 18);
        write_tile_frame(w, x - 2, y + k, type, (int16_t)(num - 36), fy);
        write_tile_frame(w, x - 1, y + k, type, (int16_t)(num - 18), fy);
        write_tile_frame(w, x, y + k, type, (int16_t)num, fy);
        write_tile_frame(w, x + 1, y + k, type, (int16_t)(num + 18), fy);
        write_tile_frame(w, x + 1, y + k, type, (int16_t)(num + 36), fy);
    }
    return TR_WG_OK;
}

/* WorldGen.Place3x1 WorldGen.cs 37004-37039 */
static int place_3x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i;
    int16_t num;
    if (x < 5 || x > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return TR_WG_OK;
    for (i = x - 1; i < x + 2; i++) {
        int st;
        PT_IN(i, y);
        if (active_at(w, tr_tile_id(w, i, y)))
            flag = 0;
        st = tr_worldgen_solid_tile2(sim, i, y + 1);
        if (st < 0)
            return st;
        if (!st)
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    num = (int16_t)(54 * style);
    write_tile_frame(w, x - 1, y, type, num, 0);
    write_tile_frame(w, x, y, type, (int16_t)(num + 18), 0);
    write_tile_frame(w, x + 1, y, type, (int16_t)(num + 36), 0);
    return TR_WG_OK;
}

/* WorldGen.Place4x3Wall WorldGen.cs 30436-30463 */
static int place_4x3_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                          int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = x - 1, num2 = y - 1, i, j;
    for (i = num; i < num + 4; i++)
        for (j = num2; j < num2 + 3; j++) {
            PT_IN(i, j);
            if (active_at(w, tr_tile_id(w, i, j)) || w->wall_type[tr_tile_id(w, i, j)] == 0)
                return TR_WG_OK;
        }
    for (i = num; i < num + 4; i++)
        for (j = num2; j < num2 + 3; j++)
            write_tile_frame(w, i, j, type, (int16_t)(18 * (i - num)),
                             (int16_t)(style * 54 + 18 * (j - num2)));
    return TR_WG_OK;
}

/* WorldGen.PlaceMan / PlaceWoman WorldGen.cs 31436-31516 (dir is PlaceTile's
 * style argument). */
static int place_mannequin(tr_worldgen_sim_t *sim, int32_t i, int32_t j, uint16_t type,
                           int32_t dir)
{
    tr_world_t *w = sim->world;
    int32_t k, l;
    int st;
    int16_t b;
    for (k = i; k <= i + 1; k++)
        for (l = j - 2; l <= j; l++) {
            PT_IN(k, l);
            if (active_at(w, tr_tile_id(w, k, l)))
                return TR_WG_OK;
        }
    st = tr_worldgen_solid_tile2(sim, i, j + 1);
    if (st < 0)
        return st;
    if (st) {
        st = tr_worldgen_solid_tile2(sim, i + 1, j + 1);
        if (st < 0)
            return st;
    }
    if (!st)
        return TR_WG_OK;
    b = dir == 1 ? 36 : 0;
    for (l = 0; l < 3; l++) {
        write_tile_frame(w, i, j - 2 + l, type, b, (int16_t)(18 * l));
        write_tile_frame(w, i + 1, j - 2 + l, type, (int16_t)(18 + b), (int16_t)(18 * l));
    }
    return TR_WG_OK;
}

/* WorldGen.PlaceCannon WorldGen.cs 35974-36048 */
static int place_cannon(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i, j, num = 72 * style;
    if (x < 5 || x > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return TR_WG_OK;
    for (i = x - 1; i < x + 3; i++) {
        int st;
        for (j = y - 2; j < y + 1; j++) {
            PT_IN(i, j);
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        st = tr_worldgen_solid_tile2(sim, i, y + 1);
        if (st < 0)
            return st;
        if (!st && i != x - 1 && i != x + 2)
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    for (j = 0; j < 3; j++)
        for (i = 0; i < 4; i++)
            write_tile_frame(w, x - 1 + i, y - 2 + j, type, (int16_t)(18 * i + num),
                             (int16_t)(18 * j));
    return TR_WG_OK;
}

/* WorldGen.PlaceXmasTree WorldGen.cs 28784-28823 */
static int place_xmas_tree(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type)
{
    tr_world_t *w = sim->world;
    int32_t num = x - 1, num2 = y - 7, i, j;
    int flag = 1;
    for (i = num; i < num + 4; i++) {
        for (j = num2; j < num2 + 8; j++) {
            PT_IN(i, j);
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        if (i > num && i < num + 3) {
            int st = tr_worldgen_solid_tile(sim, i, num2 + 8, 0);
            if (st < 0)
                return st;
            if (!st)
                flag = 0;
        }
    }
    if (!flag)
        return TR_WG_OK;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 8; j++) {
            if (i == 0 && j == 0)
                write_tile_frame(w, num + i, num2 + j, type, 10, 0);
            else
                write_tile_frame(w, num + i, num2 + j, type, (int16_t)i, (int16_t)j);
        }
    return TR_WG_OK;
}

#undef PT_IN

/* WorldGen.Place2x2 WorldGen.cs 36430-36502 */
static int place_2x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int32_t ox;
    int32_t oy;
    int32_t num;
    size_t id;
    int st;

    if (type == 95 || type == 126)
        y++;
    if (x < 5 || x > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return TR_WG_OK;
    if (type == 172) {
        st = can_place_sink(sim, x, y);
        if (st < 0)
            return st;
        if (!st)
            return TR_WG_OK;
    } else {
        for (i = x - 1; i < x + 1; i++) {
            for (j = y - 1; j < y + 1; j++) {
                if (!in_array(w, i, j))
                    return TR_WG_OK;
                if (active_at(w, tr_tile_id(w, i, j)))
                    return TR_WG_OK;
                if (type == 98 && w->liquid[tr_tile_id(w, i, j)].amount > 0)
                    return TR_WG_OK;
            }
            if (type == 132)
                continue;
            if (type == 95 || type == 126) {
                int32_t t2;
                if (!in_array(w, i, y - 2))
                    return TR_WG_OK;
                id = tr_tile_id(w, i, y - 2);
                t2 = (int32_t)w->tile_type[id];
                if (!nactive_at(w, id) || !runtime_tile_solid(sim, t2)
                    || runtime_tile_solid_top(sim, t2))
                    return TR_WG_OK;
                continue;
            }
            if (!in_array(w, i, y + 1))
                return TR_WG_OK;
            id = tr_tile_id(w, i, y + 1);
            st = tr_worldgen_solid_tile2(sim, i, y + 1);
            if (st < 0)
                return st;
            if (!nactive_at(w, id)
                || (!st && !is_tile_table((int32_t)w->tile_type[id])))
                return TR_WG_OK;
        }
    }
    if (type == 132) {
        int flag = 1;
        int32_t k;
        for (k = x - 1; k <= x; k++) {
            if (!in_array(w, k, y + 1))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, k, y + 1);
            st = tr_worldgen_solid_tile2(sim, k, y + 1);
            if (st < 0)
                return st;
            if (!nactive_at(w, id) || (!st && !is_tile_table((int32_t)w->tile_type[id])))
                flag = 0;
        }
        /* The C# tests tile[x - 1, y].wall twice and never tile[x, y]. */
        if (!flag
            && (w->wall_type[tr_tile_id(w, x - 1, y - 1)] < 1
                || w->wall_type[tr_tile_id(w, x, y - 1)] < 1
                || w->wall_type[tr_tile_id(w, x - 1, y)] < 1))
            return TR_WG_OK;
    }
    ox = x - 1;
    oy = y - 1;
    num = type == 172 ? 38 : 36;
    for (i = 0; i < 2; i++) {
        for (j = 0; j < 2; j++) {
            write_tile_frame(w, ox + i, oy + j, type, (int16_t)(i * 18),
                             (int16_t)(style * num + j * 18));
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 28867-28920 Place2xX */
static int place_2x_x(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                      uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = style * 36;
    int32_t num2 = 0;
    int32_t num3 = 3;
    int flag = 1;
    int32_t i;
    uint16_t t = type;

    if (t == 105 && style == 34) {
        t = 349;
        style = 0;
        num = 0;
    }
    if (t == 105) {
        int32_t num4 = style / 55;

        num -= 1980 * num4;
        num2 += 54 * num4;
    }
    if (t == 104)
        num3 = 5;
    if (t == 207)
        num3 = 4;
    for (i = y - num3 + 1; i < y + 1; i++) {
        if (!in_array(w, x, i) || !in_array(w, x + 1, i))
            return TR_WG_CS_EXCEPTION;
        if (active_at(w, tr_tile_id(w, x, i)))
            flag = 0;
        if (active_at(w, tr_tile_id(w, x + 1, i)))
            flag = 0;
    }
    if (flag && tr_worldgen_solid_tile2(sim, x, y + 1)
        && tr_worldgen_solid_tile2(sim, x + 1, y + 1)) {
        int32_t j;

        for (j = 0; j < num3; j++) {
            int32_t ty = y - num3 + 1 + j;

            write_tile_frame(w, x, ty, t, (int16_t)num,
                             (int16_t)(num2 + j * 18));
            write_tile_frame(w, x + 1, ty, t, (int16_t)(num + 18),
                             (int16_t)(num2 + j * 18));
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 30672-30710 Place1x1 */
static int place_1x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t below;
    int table;

    if (!in_array(w, x, y) || !in_array(w, x, y + 1))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    /* WorldGen.cs 30683-30689 type 324 before the generic !active path. */
    if (type == 324) {
        int solid2;

        below = tr_tile_id(w, x, y + 1);
        table = nactive_at(w, below)
            && tr_tile_sets_main_tile_table((int32_t)w->tile_type[below]);
        solid2 = tr_worldgen_solid_tile2(sim, x, y + 1);
        if (solid2 || table) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)type;
            w->state[id].frame_x = (int16_t)(22 * tr_rng_next_max(
                &sim->gen_rand, 3, SITE_PT_SEASHELL_FRAME));
            w->state[id].frame_y = (int16_t)(22 * style);
        }
        return TR_WG_OK;
    }
    if (tr_worldgen_solid_tile2(sim, x, y + 1) && !active_at(w, id)) {
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)type;
        if (type == 36 || type == 144 || type == 239) {
            w->state[id].frame_x = (int16_t)(style * 18);
            w->state[id].frame_y = 0;
        } else {
            w->state[id].frame_y = (int16_t)(style * 18);
            w->state[id].frame_x = 0;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 30712-30722 Check1x1. KillTile when the floor is gone. */
/* WorldGen.HasValidGroundForAbigailsFlowerBelowSpot WorldGen.cs 53950-53967. */
static int abigail_ground(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    int32_t t;
    if (x < 2 || y < 2 || x >= max_x(sim) - 2 || y >= max_y(sim) - 2) /* InWorld(x, y, 2) */
        return 0;
    if (!in_array(w, x, y + 1) || !active_at(w, tr_tile_id(w, x, y + 1)))
        return 0;
    t = (int32_t)w->tile_type[tr_tile_id(w, x, y + 1)];
    if (t != 70 && t != 633 && !tr_tile_sets_conversion_grass(t))
        return 0;
    return tr_worldgen_solid_tile_allow_bottom_slope(sim, x, y + 1);
}

static int check_1x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type)
{
    tr_world_t *w = sim->world;
    int allow;
    int rc;

    /* WorldGen.cs 30712-30721 Check1x1, with the Abigail's flower (624)
     * ground test. */
    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, y + 1))
        return TR_WG_OK;
    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, x, y + 1);
    if (allow < 0)
        return allow;
    if (!allow) {
        rc = tr_worldgen_kill_tile(sim, x, y);
        if (rc < 0)
            return rc;
        return TR_WG_OK;
    }
    if (type == 624) {
        allow = abigail_ground(sim, x, y);
        if (allow < 0)
            return allow;
        if (!allow) {
            rc = tr_worldgen_kill_tile(sim, x, y);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.CheckLogicTiles WorldGen.cs:30741: 419 needs a 419/420 below; any tile off the
 * 18-px grid is killed. */
static int check_logic_tiles(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;

    if (type == 419 && in_array(w, x, y + 1)) {
        size_t below = tr_tile_id(w, x, y + 1);
        if (!(w->state[below].bits & TR_STATE_ACTIVE)
            || (w->tile_type[below] != 420 && w->tile_type[below] != 419)) {
            rc = tr_worldgen_kill_tile(sim, x, y);
            return rc < 0 ? rc : TR_WG_OK;
        }
    }
    id = tr_tile_id(w, x, y);
    if (w->state[id].frame_x % 18 != 0 || w->state[id].frame_y % 18 != 0) {
        rc = tr_worldgen_kill_tile(sim, x, y);
        return rc < 0 ? rc : TR_WG_OK;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 30822-30883 PlaceAlch */
int tr_worldgen_place_alch(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           int32_t style)
{
    tr_world_t *w;
    size_t id;
    size_t id_below;
    int32_t below_type;
    int flag = 0;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!in_array(w, x, y) || !in_array(w, x, y + 1))
        return 0;

    id = tr_tile_id(w, x, y);
    id_below = tr_tile_id(w, x, y + 1);

    if (!active_at(w, id) && nactive_at(w, id_below)
        && !half_at(w, id_below) && slope_at(w, id_below) == 0) {
        below_type = (int32_t)w->tile_type[id_below];

        switch (style) {
        case 0:
            if (below_type != 2 && below_type != 477 && below_type != 492
                && below_type != 78 && below_type != 380 && below_type != 109)
                flag = 1;
            if (w->liquid[id].amount > 0)
                flag = 1;
            break;
        case 1:
            if (below_type != 60 && below_type != 78 && below_type != 380)
                flag = 1;
            if (w->liquid[id].amount > 0)
                flag = 1;
            break;
        case 2:
            if (below_type != 0 && below_type != 59 && below_type != 78
                && below_type != 380)
                flag = 1;
            if (w->liquid[id].amount > 0)
                flag = 1;
            break;
        case 3:
            if (below_type != 661 && below_type != 662 && below_type != 203
                && below_type != 199 && below_type != 23 && below_type != 25
                && below_type != 78 && below_type != 380)
                flag = 1;
            if (w->liquid[id].amount > 0)
                flag = 1;
            break;
        case 4:
            if (below_type != 53 && below_type != 78 && below_type != 380
                && below_type != 116)
                flag = 1;
            if (w->liquid[id].amount > 0 && tr_worldgen_tile_lava(w, id))
                flag = 1;
            break;
        case 5:
            if (below_type != 57 && below_type != 633 && below_type != 78
                && below_type != 380)
                flag = 1;
            if (w->liquid[id].amount > 0 && !tr_worldgen_tile_lava(w, id))
                flag = 1;
            break;
        case 6:
            if (below_type != 78 && below_type != 380 && below_type != 147
                && below_type != 161 && below_type != 163 && below_type != 164
                && below_type != 200)
                flag = 1;
            if (w->liquid[id].amount > 0 && tr_worldgen_tile_lava(w, id))
                flag = 1;
            break;
        default:
            flag = 1;
            break;
        }

        if (!flag) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = 82;
            w->state[id].frame_x = (int16_t)(18 * style);
            w->state[id].frame_y = 0;
            return 1;
        }
    }

    return 0;
}

/* WorldGen.cs 31213-31291 CheckAlch */
static int check_alch(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t id_below;
    int32_t num;
    int32_t below_type;
    int flag = 0;
    int rc;

    /* WorldGen.CheckAlch has no destroyObject guard. */
    if (!in_array(w, x, y) || !in_array(w, x, y + 1))
        return TR_WG_CS_EXCEPTION;

    id = tr_tile_id(w, x, y);
    id_below = tr_tile_id(w, x, y + 1);

    if (!nactive_at(w, id_below))
        flag = 1;

    if (half_at(w, id_below))
        flag = 1;

    num = (int32_t)w->state[id].frame_x / 18;
    w->state[id].frame_y = 0;

    if (!flag) {
        below_type = (int32_t)w->tile_type[id_below];

        switch (num) {
        case 0:
            if (below_type != 109 && below_type != 2 && below_type != 477
                && below_type != 492 && below_type != 78 && below_type != 380)
                flag = 1;
            if (w->liquid[id].amount > 0 && tr_worldgen_tile_lava(w, id))
                flag = 1;
            break;
        case 1:
            if (below_type != 60 && below_type != 78 && below_type != 380)
                flag = 1;
            if (w->liquid[id].amount > 0 && tr_worldgen_tile_lava(w, id))
                flag = 1;
            break;
        case 2:
            if (below_type != 0 && below_type != 59 && below_type != 78
                && below_type != 380)
                flag = 1;
            if (w->liquid[id].amount > 0 && tr_worldgen_tile_lava(w, id))
                flag = 1;
            break;
        case 3:
            if (below_type != 661 && below_type != 662 && below_type != 199
                && below_type != 203 && below_type != 23 && below_type != 25
                && below_type != 78 && below_type != 380)
                flag = 1;
            if (w->liquid[id].amount > 0 && tr_worldgen_tile_lava(w, id))
                flag = 1;
            break;
        case 4:
            if (below_type != 53 && below_type != 78 && below_type != 380
                && below_type != 116)
                flag = 1;
            if (w->liquid[id].amount > 0 && tr_worldgen_tile_lava(w, id))
                flag = 1;
            break;
        case 5:
            if (below_type != 57 && below_type != 633 && below_type != 78
                && below_type != 380)
                flag = 1;
            if (w->tile_type[id] == 82 || !tr_worldgen_tile_lava(w, id))
                break;
            if (w->liquid[id].amount > 16) {
                if (w->tile_type[id] == 83)
                    w->tile_type[id] = 84;
            } else if (w->tile_type[id] == 84) {
                w->tile_type[id] = 83;
            }
            break;
        case 6:
            if (below_type != 78 && below_type != 380 && below_type != 147
                && below_type != 161 && below_type != 163 && below_type != 164
                && below_type != 200)
                flag = 1;
            if (w->liquid[id].amount > 0 && tr_worldgen_tile_lava(w, id))
                flag = 1;
            break;
        default:
            flag = 1;
            break;
        }
    }

    if (flag) {
        /* WorldGen.cs 31289. CheckAlch KillTile is full drops, not noItem.
         * GetItemDrops of 83/84 draws Next(1, 4) for the seed stack. */
        rc = tr_worldgen_kill_tile(sim, x, y);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

int tr_worldgen_check_alch(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    return check_alch(sim, x, y);
}

/* WorldGen.cs 33328-33420 CheckSuper for geyser 443 (Style2x1, width 2 height 1). */
static int check_super_443(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t fx;
    int32_t fy;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t col;
    int flag5 = 0;
    int flag7 = 1;
    int flag8 = 1;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    fx = (int32_t)w->state[id].frame_x;
    fy = (int32_t)w->state[id].frame_y;
    num = fx / 36;
    num2 = x - (fx / 18 % 2);
    num3 = y - (fy / 18 % 1);
    for (col = 0; col < 2; col++) {
        int32_t tx = num2 + col;

        if (!in_array(w, tx, num3)) {
            flag5 = 1;
            continue;
        }
        id = tr_tile_id(w, tx, num3);
        if (!active_at(w, id) || w->tile_type[id] != 443u
            || w->state[id].frame_x != (int16_t)(num * 36 + col * 18)
            || w->state[id].frame_y != 0)
            flag5 = 1;
    }
    for (col = 0; col < 2; col++) {
        int32_t tx = num2 + col;
        int32_t t;
        int bt;

        if (!in_array(w, tx, num3 + 1))
            flag8 = 0;
        else {
            id = tr_tile_id(w, tx, num3 + 1);
            t = (int32_t)w->tile_type[id];
            bt = block_type_at(w, id);
            if (!nactive_at(w, id)
                || !((tr_worldgen_tbl_solid(t) && !tr_worldgen_tbl_solid_top(t)
                      && !tr_tile_sets_main_tile_no_attach(t) && bt == 0)
                     || (tr_worldgen_tbl_solid(t) && tr_worldgen_tbl_solid_top(t))
                     || (tr_worldgen_tbl_solid(t) && !tr_worldgen_tbl_solid_top(t)
                         && (bt == 4 || bt == 5))))
                flag8 = 0;
        }
        if (!in_array(w, tx, num3 - 1))
            flag7 = 0;
        else {
            int half;
            int32_t sl;

            id = tr_tile_id(w, tx, num3 - 1);
            t = (int32_t)w->tile_type[id];
            half = half_at(w, id);
            sl = slope_at(w, id);
            if (!nactive_at(w, id))
                flag7 = 0;
            else if (tr_tile_sets_not_really_solid(t) || sl == 3 || sl == 4)
                flag7 = 0;
            else if (!((tr_worldgen_tbl_solid(t)
                        && (!tr_worldgen_tbl_solid_top(t)
                            || (is_platform(t) && (half || sl == 1 || sl == 2))))
                       || sl == 1 || sl == 2 || half))
                flag7 = 0;
        }
    }
    if (!flag7 && !flag8)
        flag5 = 1;
    if (!flag5) {
        if (flag8) {
            for (col = 0; col < 2; col++) {
                if (!in_array(w, num2 + col, num3))
                    continue;
                id = tr_tile_id(w, num2 + col, num3);
                w->state[id].frame_x = (int16_t)(col * 18 + num / 2 * 36);
            }
        } else {
            for (col = 0; col < 2; col++) {
                if (!in_array(w, num2 + col, num3))
                    continue;
                id = tr_tile_id(w, num2 + col, num3);
                w->state[id].frame_x
                    = (int16_t)(col * 18 + (num - 2) / 2 * 36 + 72);
            }
        }
        return TR_WG_OK;
    }
    sim->destroy_object = true;
    for (col = 0; col < 2; col++) {
        if (!in_array(w, num2 + col, num3))
            continue;
        id = tr_tile_id(w, num2 + col, num3);
        if (active_at(w, id) && w->tile_type[id] == 443u) {
            rc = tr_worldgen_kill_tile(sim, num2 + col, num3);
            if (rc < 0) {
                sim->destroy_object = false;
                return rc;
            }
        }
    }
    sim->destroy_object = false;
    return TR_WG_OK;
}


/* WorldGen.CheckSign. WorldGen.cs 29372-29530. Tombstones (85) anchor on
 * the two tiles below; the other sign types use the edge attach tests,
 * which fail closed here. Outside worldgen the break goes through
 * tr_worldgen_sign_broken (KillSign, the item, the Ghost roll). */
static int top_edge_attach(const tr_worldgen_sim_t *sim, int32_t i, int32_t j);
static int side_edge_attach(const tr_worldgen_sim_t *sim, int32_t i, int32_t j, int edge);

static int check_sign(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t mx = max_x(sim), my = max_y(sim);
    int32_t num5, num6, num7, num8, num9, num10, num11, num12;
    int32_t k, l, m, n;
    int flag = 0;
    size_t id;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (x - 2 < 0 || x + 3 > mx || y - 2 < 0 || y + 3 > my)
        return TR_WG_OK;
    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    num5 = (w->state[id].frame_x / 18) % 2;
    num6 = (w->state[id].frame_y / 18) % 2;
    num7 = x - num5;
    num8 = y - num6;
    if (!in_array(w, num7, num8))
        return TR_WG_CS_EXCEPTION;
    num9 = w->state[tr_tile_id(w, num7, num8)].frame_x / 18 / 2;
    num10 = w->state[tr_tile_id(w, num7, num8)].frame_y / 18 / 2;
    num11 = w->state[id].frame_x / 18;
    num12 = 0;
    while (num11 > 1) {
        num11 -= 2;
        num12++;
    }
    for (k = num7, num5 = 0; k < num7 + 2 && !flag; k++, num5++) {
        for (l = num8, num6 = 0; l < num8 + 2; l++, num6++) {
            size_t t = tr_tile_id(w, k, l);
            if (!active_at(w, t) || (int32_t)w->tile_type[t] != type) {
                flag = 1;
                break;
            }
            if (w->state[t].frame_x / 18 != num5 + num9 * 2
                || w->state[t].frame_y / 18 != num6 + num10 * 2) {
                flag = 1;
                break;
            }
        }
    }
    if (!flag) {
        if (type == 85) {
            if (tr_worldgen_solid_tile_allow_bottom_slope(sim, num7, num8 + 2)
                && tr_worldgen_solid_tile_allow_bottom_slope(sim, num7 + 1, num8 + 2))
                num9 = num12;
            else
                flag = 1;
        } else if (top_edge_attach(sim, num7, num8 + 2)
                   && top_edge_attach(sim, num7 + 1, num8 + 2)) {
            num9 = 0; /* WorldGen.cs 29437-29452 */
        } else if (side_edge_attach(sim, num7, num8 - 1, 2)
                   && side_edge_attach(sim, num7 + 1, num8 - 1, 2)) {
            num9 = 1;
        } else if (side_edge_attach(sim, num7 - 1, num8, 0)
                   && side_edge_attach(sim, num7 - 1, num8 + 1, 0)) {
            num9 = 2;
        } else if (side_edge_attach(sim, num7 + 2, num8, 1)
                   && side_edge_attach(sim, num7 + 2, num8 + 1, 1)) {
            num9 = 3;
        } else if (in_array(w, num7 + 1, num8 + 1)
                   && w->wall_type[tr_tile_id(w, num7, num8)] > 0
                   && w->wall_type[tr_tile_id(w, num7 + 1, num8)] > 0
                   && w->wall_type[tr_tile_id(w, num7, num8 + 1)] > 0
                   && w->wall_type[tr_tile_id(w, num7 + 1, num8 + 1)] > 0) {
            num9 = 4;
        } else {
            flag = 1;
        }
    }
    if (flag) {
        /* 395: TEItemFrame Find/DropItem (WorldGen.cs 29457-29463) and
         * TEItemFrame.Kill run in the tick's tr_worldgen_sign_broken. */
        sim->destroy_object = true;
        for (m = num7; m < num7 + 2; m++) {
            for (n = num8; n < num8 + 2; n++) {
                if (in_array(w, m, n) && (int32_t)w->tile_type[tr_tile_id(w, m, n)] == type) {
                    rc = tr_worldgen_kill_tile(sim, m, n);
                    if (rc < 0)
                        return restore_destroy_object(sim, rc);
                }
            }
        }
        if (!sim->gen) {
            rc = tr_worldgen_sign_broken(sim, x, y, num7, num8, type, num12);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
        return restore_destroy_object(sim, TR_WG_OK);
    }
    /* Reframe in place. WorldGen.cs 29518-29527. */
    for (k = 0; k < 2; k++) {
        for (l = 0; l < 2; l++) {
            size_t t = tr_tile_id(w, num7 + k, num8 + l);
            w->state[t].bits |= TR_STATE_ACTIVE;
            w->tile_type[t] = (uint16_t)type;
            w->state[t].frame_x = (int16_t)(36 * num9 + 18 * k);
            w->state[t].frame_y = (int16_t)(18 * l + num10 * 36);
        }
    }
    return TR_WG_OK;
}

/* WorldGen.AnchorValid (WorldGen.cs 36849-36886). AnchorType bits
 * (Enums/AnchorType.cs): SolidTile 1, SolidWithTop 2, Table 4, SolidSide 8,
 * EmptyTile 0x40, SolidBottom 0x80. An out-of-world GetTileSafely is an
 * empty tile. */
#define AG_SOLID_TILE    0x1
#define AG_SOLID_WITH_TOP 0x2
#define AG_TABLE         0x4
#define AG_SOLID_SIDE    0x8
#define AG_EMPTY_TILE    0x40
#define AG_SOLID_BOTTOM  0x80

static int anchor_valid(const tr_world_t *w, int32_t x, int32_t y, int anchor)
{
    size_t id;
    int32_t t, num;
    int flag = 0;

    if (in_array(w, x, y)) {
        id = tr_tile_id(w, x, y);
        if (nactive_at(w, id)) {
            t = (int32_t)w->tile_type[id];
            if ((anchor & AG_SOLID_TILE) && tr_worldgen_tbl_solid(t)
                && !tr_worldgen_tbl_solid_top(t)
                && !tr_tile_sets_main_tile_no_attach(t)
                && block_type_at(w, id) == 0)
                flag = 1;
            if ((anchor & AG_SOLID_BOTTOM)
                && ((tr_worldgen_tbl_solid(t)
                     && (!tr_worldgen_tbl_solid_top(t)
                         || (tr_tile_sets_platforms(t)
                             && (!half_at(w, id)
                                 || (slope_at(w, id) == 1 || slope_at(w, id) == 2)))))
                    || slope_at(w, id) == 1 || slope_at(w, id) == 2
                    || half_at(w, id))
                && !tr_tile_sets_not_really_solid(t)
                && !(slope_at(w, id) == 3 || slope_at(w, id) == 4))
                flag = 1;
            if (!flag && ((anchor & AG_SOLID_WITH_TOP) || (anchor & AG_TABLE))) {
                if (tr_tile_sets_platforms(t)) {
                    /* TileObjectData.PlatformFrameWidth 18 (tile 19:
                     * CoordinateWidth 16 + padding 2, TileObjectData.cs
                     * 4964, 1914). */
                    num = (int32_t)w->state[id].frame_x / 18;
                    if ((!half_at(w, id) && num >= 0 && num <= 7)
                        || (num >= 12 && num <= 16) || (num >= 25 && num <= 26))
                        flag = 1;
                } else if (tr_worldgen_tbl_solid(t)
                           && tr_worldgen_tbl_solid_top(t)) {
                    flag = 1;
                }
            }
            if (!flag && (anchor & AG_TABLE) && !tr_tile_sets_platforms(t)
                && tr_tile_sets_main_tile_table(t)
                && block_type_at(w, id) == 0)
                flag = 1;
            if (!flag && (anchor & AG_SOLID_SIDE) && tr_worldgen_tbl_solid(t)
                && !tr_worldgen_tbl_solid_top(t)
                && (block_type_at(w, id) == 4 || block_type_at(w, id) == 5))
                flag = 1;
            return flag;
        }
        return (anchor & AG_EMPTY_TILE) != 0;
    }
    return (anchor & AG_EMPTY_TILE) != 0;
}

/* WorldGen.CheckTrapDoor WorldGen.cs 36637-36688 (386 closed 2x2, 387
 * open 2x1; drop Trap Door item 3239). */

/* WorldGen.CheckTallGate WorldGen.cs 36690-36744 (tiles 388/389: 1x5,
 * CoordinateHeights {18,16,16,16,18}, padding 2, TileObjectData.cs 2101-2140).
 * CheckTileAnchors mode 2 SolidTile (WorldGen.cs 36803). */
static int check_tall_gate(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type)
{
    static const int32_t k_heights[5] = { 18, 16, 16, 16, 18 };
    const int32_t full_h = 94, full_w = 18, height = 5;
    tr_world_t *w = sim->world;
    int32_t px, py, num, i, j, num2, k, l;
    int flag = 0;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, y))
        return TR_WG_OK;
    px = (int32_t)w->state[tr_tile_id(w, x, y)].frame_x / 18;
    py = (int32_t)w->state[tr_tile_id(w, x, y)].frame_y / full_h;
    num = (int32_t)w->state[tr_tile_id(w, x, y)].frame_y % full_h;
    for (i = 0; i < height && num - k_heights[i] >= 0; i++)
        num -= k_heights[i];
    y -= i;
    num2 = py * full_h;
    for (j = 0; j < height; j++) {
        size_t id;
        if (!in_array(w, x, y + j)) {
            flag = 1;
            break;
        }
        id = tr_tile_id(w, x, y + j);
        if ((int32_t)w->state[id].frame_x != px * full_w
            || (int32_t)w->state[id].frame_y != num2) {
            flag = 1;
            break;
        }
        num2 += k_heights[j] + 2;
    }
    if (!flag && anchor_valid(w, x, y - 1, AG_SOLID_TILE)
        && anchor_valid(w, x, y + height, AG_SOLID_TILE))
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = x; k < x + 1; k++) {
        for (l = y; l < y + height; l++) {
            if (!in_array(w, k, l))
                continue;
            rc = tr_worldgen_kill_tile(sim, k, l);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    }
    if (!sim->gen) {
        rc = tr_worldgen_new_item_stack(sim, x * 16, y * 16, 16, height * 16, 3240, 1);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    for (k = x - 1; k < x + 2; k++) {
        for (l = y - 1; l < y + height + 1; l++) {
            rc = tr_worldgen_tile_frame(sim, k, l, 0);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    }
    (void)type;
    return restore_destroy_object(sim, TR_WG_OK);
}

/* WorldGen.cs 29871-29930 CheckWallMultitile (paintings 240, 241, 242, 245, 246, 440) */
static int check_wall_multitile(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                int32_t width, int32_t height)
{
    /* WorldGen.cs 29975-30199 Check3x3Wall, 30229 Check2x3Wall,
     * 30345 Check3x2Wall, 30457 Check4x3Wall, 30532 Check6x4Wall. */
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int16_t fx, fy;
    int32_t num = 0, num2 = 0, num3, num4, num5, num6;
    int flag = 0;
    int i, j;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    type = (int32_t)w->tile_type[id];
    fx = w->state[id].frame_x;
    fy = w->state[id].frame_y;

    num3 = fx / 18;
    while (num3 >= width) {
        num3 -= width;
        num++;
    }
    num4 = x - num3;

    num5 = fy / 18;
    while (num5 >= height) {
        num5 -= height;
        num2++;
    }
    num6 = y - num5;

    num5 = num2 * (height * 18);
    num3 = num * (width * 18);

    for (i = num4; i < num4 + width; i++) {
        for (j = num6; j < num6 + height; j++) {
            size_t tid;
            if (!in_array(w, i, j)) {
                flag = 1;
                break;
            }
            tid = tr_tile_id(w, i, j);
            if ((int32_t)w->tile_type[tid] != type || !active_at(w, tid)
                || w->wall_type[tid] == 0
                || w->state[tid].frame_x != (int16_t)(num3 + (i - num4) * 18)
                || w->state[tid].frame_y != (int16_t)(num5 + (j - num6) * 18)) {
                flag = 1;
                break;
            }
        }
        if (flag)
            break;
    }

    if (!flag)
        return TR_WG_OK;

    sim->destroy_object = true;
    for (i = num4; i < num4 + width; i++) {
        for (j = num6; j < num6 + height; j++) {
            size_t tid;

            if (!in_array(w, i, j))
                continue;
            tid = tr_tile_id(w, i, j);
            if ((int32_t)w->tile_type[tid] == type && active_at(w, tid)) {
                rc = tr_worldgen_kill_tile(sim, i, j);
                if (rc < 0) {
                    sim->destroy_object = false;
                    return rc;
                }
            }
        }
    }
    /* The per-style Item.NewItem drop (no-op while gen). */
    if (!sim->gen) {
        rc = tr_worldgen_wall_multitile_drop(sim, x, y, type, num, num2, width, height);
        if (rc < 0) {
            sim->destroy_object = false;
            return rc;
        }
    }
    sim->destroy_object = false;
    return TR_WG_OK;
}

/* WorldGen.Place3x2 WorldGen.cs 37041-37147 */
static int place_3x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int32_t num;
    int flag = 0;
    int flag2 = 1;
    int st;
    int16_t num2;

    if (x < 5 || x > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return TR_WG_OK;
    if (type == 14 && style == 25)
        flag = 1;
    num = flag ? y : y - 1;
    for (i = x - 1; i < x + 2; i++) {
        size_t bid;
        int32_t below;
        for (j = num; j < y + 1; j++) {
            if (!in_array(w, i, j))
                return TR_WG_CS_EXCEPTION;
            if (active_at(w, tr_tile_id(w, i, j)))
                flag2 = 0;
            if (type == 215 && w->liquid[tr_tile_id(w, i, j)].amount > 0)
                flag2 = 0;
        }
        if (!in_array(w, i, y + 1))
            return TR_WG_CS_EXCEPTION;
        bid = tr_tile_id(w, i, y + 1);
        below = (int32_t)w->tile_type[bid];
        st = tr_worldgen_solid_tile2(sim, i, y + 1);
        if (st < 0)
            return st;
        switch (type) {
        case 285: case 286: case 298: case 299: case 310: case 361: case 362: case 363:
        case 364: case 582: case 619:
            /* WorldGen.cs 37075-37086: a solid-top platform row 0 holds it too. */
            if (!st && (!nactive_at(w, bid) || !runtime_tile_solid_top(sim, below)
                        || w->state[bid].frame_y != 0))
                flag2 = 0;
            break;
        default:
            if (type == 26 && tr_tile_sets_boulders(below))
                flag2 = 0;
            if (!st)
                flag2 = 0;
            break;
        }
    }
    if (tr_tile_sets_basic_dresser((int32_t)type)) {
        /* WorldGen.cs 37097-37101: Chest.CreateChest(x - 1, y - 1). */
        int32_t ci = -1;
        int crc = tr_worldgen_tile_object_hook(sim, 2, x - 1, y - 1, 0, 0, 0, 0, &ci);
        if (crc < 0)
            return crc;
        if (ci == -1)
            flag2 = 0;
    }
    if (!flag2)
        return TR_WG_OK;
    num2 = (int16_t)(54 * style);
    if (flag) {
        write_tile_frame(w, x - 1, y, type, num2, 0);
        write_tile_frame(w, x, y, type, (int16_t)(num2 + 18), 0);
        write_tile_frame(w, x + 1, y, type, (int16_t)(num2 + 36), 0);
        return TR_WG_OK;
    }
    write_tile_frame(w, x - 1, y - 1, type, num2, 0);
    write_tile_frame(w, x, y - 1, type, (int16_t)(num2 + 18), 0);
    write_tile_frame(w, x + 1, y - 1, type, (int16_t)(num2 + 36), 0);
    write_tile_frame(w, x - 1, y, type, num2, 18);
    write_tile_frame(w, x, y, type, (int16_t)(num2 + 18), 18);
    write_tile_frame(w, x + 1, y, type, (int16_t)(num2 + 36), 18);
    return TR_WG_OK;
}

/* WorldGen.cs 32533-32563 Place2x1. */
static int place_2x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 0;
    int st0, st1;

    if (!in_array(w, x, y) || !in_array(w, x + 1, y)
        || !in_array(w, x, y + 1) || !in_array(w, x + 1, y + 1))
        return TR_WG_OK;

    if (type != 29 && type != 103) {
        st0 = tr_worldgen_solid_tile2(sim, x, y + 1);
        if (st0 < 0)
            return st0;
        st1 = tr_worldgen_solid_tile2(sim, x + 1, y + 1);
        if (st1 < 0)
            return st1;
        if (st0 && st1 && !active_at(w, tr_tile_id(w, x, y))
            && !active_at(w, tr_tile_id(w, x + 1, y)))
            flag = 1;
    } else {
        if (active_at(w, tr_tile_id(w, x, y + 1))
            && active_at(w, tr_tile_id(w, x + 1, y + 1))
            && is_tile_table((int32_t)w->tile_type[tr_tile_id(w, x, y + 1)])
            && is_tile_table((int32_t)w->tile_type[tr_tile_id(w, x + 1, y + 1)])
            && !active_at(w, tr_tile_id(w, x, y))
            && !active_at(w, tr_tile_id(w, x + 1, y)))
            flag = 1;
    }

    if (flag) {
        write_tile_frame(w, x, y, type, (int16_t)(36 * style), 0);
        write_tile_frame(w, x + 1, y, type, (int16_t)(36 * style + 18), 0);
    }
    return TR_WG_OK;
}

/* WorldGen.cs 29940-29973 Place3x3Wall. */
static int place_3x3_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = x - 1;
    int32_t num2 = y - 1;
    int32_t i, j, k, l;
    int flag = 1;
    int32_t num3 = 0;
    int32_t num4, num5;

    for (i = num; i < num + 3; i++) {
        for (j = num2; j < num2 + 3; j++) {
            if (!in_array(w, i, j)) {
                flag = 0;
                break;
            }
            if (active_at(w, tr_tile_id(w, i, j))
                || w->wall_type[tr_tile_id(w, i, j)] == 0) {
                flag = 0;
                break;
            }
        }
        if (!flag)
            break;
    }
    if (!flag)
        return TR_WG_OK;

    while (style > 35) {
        num3++;
        style -= 36;
    }
    num4 = style * 54;
    num5 = num3 * 54;
    for (k = num; k < num + 3; k++) {
        for (l = num2; l < num2 + 3; l++) {
            write_tile_frame(w, k, l, type,
                             (int16_t)(num4 + 18 * (k - num)),
                             (int16_t)(num5 + 18 * (l - num2)));
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 38573-38612 PlaceSunflower. */
static int place_sunflower(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           uint16_t type)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i, j, k, l;
    int32_t num;

    if ((double)y > sim->main_world_surface - 1.0 && !sim->identity.remix)
        return TR_WG_OK;

    if (x < 0 || x + 1 >= max_x(sim) || y - 3 < 0 || y + 1 >= max_y(sim))
        return TR_WG_OK;

    for (i = x; i < x + 2; i++) {
        for (j = y - 3; j < y + 1; j++) {
            size_t id = tr_tile_id(w, i, j);
            if (active_at(w, id) || w->wall_type[id] > 0)
                flag = 0;
        }

        size_t ground_id = tr_tile_id(w, i, y + 1);
        if (!nactive_at(w, ground_id) || half_at(w, ground_id)
            || slope_at(w, ground_id) != 0
            || (w->tile_type[ground_id] != 2 && w->tile_type[ground_id] != 109))
            flag = 0;
    }

    if (!flag)
        return TR_WG_OK;

    num = tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_SUNFLOWER_STYLE);
    for (k = 0; k < 2; k++) {
        for (l = -3; l < 1; l++) {
            int32_t rand_val = tr_rng_next_max(&sim->gen_rand, 3,
                                               SITE_PT_SUNFLOWER_RAND);
            int32_t num2 = k * 18 + rand_val * 36;
            if (l <= -2)
                num2 = k * 18 + num * 36;

            int32_t num3 = (l + 3) * 18;
            write_tile_frame(w, x + k, y + l, type, (int16_t)num2,
                             (int16_t)num3);
        }
    }
    return TR_WG_OK;
}

static int runtime_tile_solid(const tr_worldgen_sim_t *sim, int32_t type)
{
    int s;

    s = tr_worldgen_tile_solid(sim, type);
    if (s < 0)
        s = tr_worldgen_tbl_solid(type);
    return s;
}

/* WorldGen.cs 19794-19821 PlaceDoor. try/catch becomes an in-array miss. */
static int place_door(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = style / 36;
    int32_t num2 = style % 36;
    int32_t num3 = 54 * num;
    int32_t num4 = 54 * num2;
    int solid_dn;
    size_t id;
    int32_t draw;

    if (!in_array(w, i, j - 2) || !in_array(w, i, j + 2))
        return 0;
    id = tr_tile_id(w, i, j - 2);
    if (!(nactive_at(w, id)
          && runtime_tile_solid(sim, (int32_t)w->tile_type[id])))
        return 0;
    solid_dn = tr_worldgen_solid_tile(sim, i, j + 2, 0);
    if (solid_dn < 0)
        return solid_dn;
    if (!solid_dn)
        return 0;
    draw = tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_DOOR);
    write_tile_frame(w, i, j - 1, 10, (int16_t)(num3 + draw * 18),
                     (int16_t)num4);
    draw = tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_DOOR);
    write_tile_frame(w, i, j, 10, (int16_t)(num3 + draw * 18),
                     (int16_t)(num4 + 18));
    draw = tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_DOOR);
    write_tile_frame(w, i, j + 1, 10, (int16_t)(num3 + draw * 18),
                     (int16_t)(num4 + 36));
    return 1;
}

/* WorldGen.cs 31737-31759 Place1x2. Tree saplings draw extra RNG; not this
 * owner. */
static int place_1x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int st;
    int16_t frame_x = 0;
    int16_t num;

    /* WorldGen.Place1x2 WorldGen.cs 31745-31768 */
    if (tr_tile_sets_tree_sapling((int32_t)type))
        frame_x = (int16_t)(tr_rng_next_max(&sim->gen_rand, 3, 31750u) * 18);
    if (!in_array(w, x, y - 1) || !in_array(w, x, y + 1))
        return TR_WG_OK;
    st = tr_worldgen_solid_tile2(sim, x, y + 1);
    if (st < 0)
        return st;
    if (!(st && !active_at(w, tr_tile_id(w, x, y - 1))))
        return TR_WG_OK;
    num = (int16_t)(style * 40);
    write_tile_frame(w, x, y - 1, type, frame_x, num);
    write_tile_frame(w, x, y, type, frame_x, (int16_t)((int32_t)num + 18));
    return TR_WG_OK;
}

static int place_3x3_floor_type(int32_t type)
{
    if (type == 106 || type == 212 || type == 219 || type == 220
        || type == 228 || type == 231 || type == 243 || type == 247
        || type == 283 || (type >= 300 && type <= 308) || type == 354
        || type == 355 || type == 642)
        return 1;
    return 0;
}

/* WorldGen.cs 38488-38567 Place3x3 floor-anchored branch (num = -2). */
static int place_3x3(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i;
    int32_t j;
    int32_t num = -2;
    int st;
    int16_t num2;

    /* WorldGen.Place3x3 WorldGen.cs 38496-38579 */
    if (!place_3x3_floor_type((int32_t)type)) {
        /* Ceiling-hung (WorldGen.cs 38522-38536): the 3x3 below the cursor
         * is empty and the tile above is a solid, non-solid-top block. */
        size_t aid;
        int32_t at;
        for (i = x - 1; i < x + 2; i++)
            for (j = y; j < y + 3; j++) {
                if (!in_array(w, i, j))
                    return TR_WG_CS_EXCEPTION;
                if (active_at(w, tr_tile_id(w, i, j)))
                    flag = 0;
            }
        if (!in_array(w, x, y - 1))
            return TR_WG_CS_EXCEPTION;
        aid = tr_tile_id(w, x, y - 1);
        at = (int32_t)w->tile_type[aid];
        if (!nactive_at(w, aid) || !runtime_tile_solid(sim, at) || runtime_tile_solid_top(sim, at))
            flag = 0;
        num = 0;
        if (!flag)
            return TR_WG_OK;
        num2 = (int16_t)(style * 18 * 3);
        for (j = 0; j < 3; j++)
            for (i = 0; i < 3; i++)
                write_tile_frame(w, x - 1 + i, y + num + j, type,
                                 (int16_t)((int32_t)num2 + i * 18), (int16_t)(j * 18));
        return TR_WG_OK;
    }
    for (i = x - 1; i < x + 2; i++) {
        for (j = y + num; j < y + 1; j++) {
            if (!in_array(w, i, j))
                return TR_WG_OK;
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        if (!in_array(w, i, y + 1))
            return TR_WG_OK;
        st = tr_worldgen_solid_tile2(sim, i, y + 1);
        if (st < 0)
            return st;
        if (!st)
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    num2 = (int16_t)(style * 18 * 3);
    for (j = 0; j < 3; j++) {
        for (i = 0; i < 3; i++) {
            write_tile_frame(w, x - 1 + i, y + num + j,
                             type, (int16_t)((int32_t)num2 + i * 18),
                             (int16_t)(j * 18));
        }
    }
    return TR_WG_OK;
}



/* WorldGen.cs 37749-37809 PlaceChand. */
static int place_chand(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                       uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i;
    int32_t j;
    int32_t num2;
    int32_t num3;
    size_t id;

    for (i = x - 1; i < x + 2; i++) {
        for (j = y; j < y + 3; j++) {
            if (!in_array(w, i, j) || active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
    }
    if (!in_array(w, x, y - 1))
        flag = 0;
    else {
        id = tr_tile_id(w, x, y - 1);
        if (!nactive_at(w, id) || !runtime_tile_solid(sim, (int32_t)w->tile_type[id])
            || tr_worldgen_tbl_solid_top((int32_t)w->tile_type[id]))
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    num2 = style / 36 * 18 * 6;
    num3 = style * 18 * 3;
    write_tile_frame(w, x - 1, y, type, (int16_t)num2, (int16_t)num3);
    write_tile_frame(w, x, y, type, (int16_t)(num2 + 18), (int16_t)num3);
    write_tile_frame(w, x + 1, y, type, (int16_t)(num2 + 36), (int16_t)num3);
    write_tile_frame(w, x - 1, y + 1, type, (int16_t)num2, (int16_t)(num3 + 18));
    write_tile_frame(w, x, y + 1, type, (int16_t)(num2 + 18),
                     (int16_t)(num3 + 18));
    write_tile_frame(w, x + 1, y + 1, type, (int16_t)(num2 + 36),
                     (int16_t)(num3 + 18));
    write_tile_frame(w, x - 1, y + 2, type, (int16_t)num2, (int16_t)(num3 + 36));
    write_tile_frame(w, x, y + 2, type, (int16_t)(num2 + 18),
                     (int16_t)(num3 + 36));
    write_tile_frame(w, x + 1, y + 2, type, (int16_t)(num2 + 36),
                     (int16_t)(num3 + 36));
    return TR_WG_OK;
}

/* WorldGen.cs 36904-36944 Place3x4. */
static int place_3x4(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i;
    int32_t j;
    int st;
    int32_t num;
    int32_t k;
    int16_t frame_y;

    if (x < 5 || x > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return TR_WG_OK;
    for (i = x - 1; i < x + 2; i++) {
        for (j = y - 3; j < y + 1; j++) {
            if (!in_array(w, i, j) || active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        if (!in_array(w, i, y + 1))
            flag = 0;
        else {
            st = tr_worldgen_solid_tile2(sim, i, y + 1);
            if (st < 0)
                return st;
            if (!st)
                flag = 0;
        }
    }
    if (!flag)
        return TR_WG_OK;
    num = style * 54;
    for (k = -3; k <= 0; k++) {
        frame_y = (int16_t)((3 + k) * 18);
        write_tile_frame(w, x - 1, y + k, type, (int16_t)num, frame_y);
        write_tile_frame(w, x, y + k, type, (int16_t)(num + 18), frame_y);
        write_tile_frame(w, x + 1, y + k, type, (int16_t)(num + 36), frame_y);
    }
    return TR_WG_OK;
}



/* WorldGen.cs 30201-30227 Place2x3Wall. */
static int place_2x3_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = y - 1;
    int flag = 1;
    int32_t i;
    int32_t j;
    int32_t num2;
    size_t id;

    for (i = x; i < x + 2; i++) {
        for (j = num; j < num + 3; j++) {
            if (!in_array(w, i, j)) {
                flag = 0;
                break;
            }
            id = tr_tile_id(w, i, j);
            if (active_at(w, id) || w->wall_type[id] == 0)
                flag = 0;
        }
    }
    if (!flag)
        return TR_WG_OK;
    num2 = style * 36;
    for (i = x; i < x + 2; i++) {
        for (j = num; j < num + 3; j++)
            write_tile_frame(w, i, j, type, (int16_t)(num2 + 18 * (i - x)),
                             (int16_t)(18 * (j - num)));
    }
    return TR_WG_OK;
}

/* WorldGen.cs 30317-30343 Place3x2Wall. */
static int place_3x2_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = x - 1;
    int flag = 1;
    int32_t i;
    int32_t j;
    int32_t num3;
    size_t id;

    for (i = num; i < num + 3; i++) {
        for (j = y; j < y + 2; j++) {
            if (!in_array(w, i, j)) {
                flag = 0;
                break;
            }
            id = tr_tile_id(w, i, j);
            if (active_at(w, id) || w->wall_type[id] == 0)
                flag = 0;
        }
    }
    if (!flag)
        return TR_WG_OK;
    num3 = style * 36;
    for (i = num; i < num + 3; i++) {
        for (j = y; j < y + 2; j++)
            write_tile_frame(w, i, j, type, (int16_t)(18 * (i - num)),
                             (int16_t)(num3 + 18 * (j - y)));
    }
    return TR_WG_OK;
}

/* WorldGen.cs 30502-30530 Place6x4Wall. */
static int place_6x4_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = x - 2;
    int32_t num2 = y - 2;
    int flag = 1;
    int32_t i;
    int32_t j;
    int32_t num3 = 27;
    int32_t num4;
    int32_t num5;
    size_t id;

    for (i = num; i < num + 6; i++) {
        for (j = num2; j < num2 + 4; j++) {
            if (!in_array(w, i, j)) {
                flag = 0;
                break;
            }
            id = tr_tile_id(w, i, j);
            if (active_at(w, id) || w->wall_type[id] == 0)
                flag = 0;
        }
    }
    if (!flag)
        return TR_WG_OK;
    num4 = style / num3 * 108;
    num5 = style % num3 * 72;
    for (i = num; i < num + 6; i++) {
        for (j = num2; j < num2 + 4; j++)
            write_tile_frame(w, i, j, type,
                             (int16_t)(num4 + 18 * (i - num)),
                             (int16_t)(num5 + 18 * (j - num2)));
    }
    return TR_WG_OK;
}

static int place_object_485(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                            int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num8;
    int32_t num9;
    int32_t i;
    int32_t j;
    size_t id;
    int solid;
    int ok_cells = 1;
    int ok_anchor = 1;
    int16_t base_x;

    if (style < 0)
        style = 0;
    num8 = x;
    num9 = y - 1;
    if (num8 < 0 || num8 + 2 >= max_x(sim) || num9 < 0
        || num9 + 2 >= max_y(sim))
        return 0;
    if (num8 < 5 || num8 + 2 > max_x(sim) - 5 || num9 < 5
        || num9 + 2 > max_y(sim) - 5)
        return 0;
    (void)tr_rng_next_max(&sim->main_rand, 4, SITE_PO_485_MAIN);
    for (i = 0; i < 2; i++) {
        for (j = 0; j < 2; j++) {
            if (!in_array(w, num8 + i, num9 + j))
                return 0;
            id = tr_tile_id(w, num8 + i, num9 + j);
            /* TileObject.CanPlace TileObject.cs 300: cut and
             * BreakableWhenPlacing tiles do not block (484/654 do). */
            if (active_at(w, id)) {
                int32_t ct = (int32_t)w->tile_type[id];
                if ((!tr_tile_sets_main_tile_cut(ct) || ct == 484 || ct == 654)
                    && !tr_tile_sets_breakable_when_placing(ct))
                    ok_cells = 0;
            }
            if (w->liquid[id].amount > 0 && liquid_type_at(w, id) == TR_LIQUID_LAVA)
                ok_cells = 0;
        }
    }
    for (i = 0; i < 2; i++) {
        if (!in_array(w, num8 + i, num9 + 2)) {
            ok_anchor = 0;
            break;
        }
        id = tr_tile_id(w, num8 + i, num9 + 2);
        solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[id]);
        if (solid < 0)
            solid = tr_worldgen_tbl_solid((int32_t)w->tile_type[id]);
        if (!nactive_at(w, id) || !solid
            || tr_worldgen_tbl_solid_top((int32_t)w->tile_type[id])
            || block_type_at(w, id) != 0)
            ok_anchor = 0;
    }
    if (!ok_cells || !ok_anchor)
        return 0;
    base_x = (int16_t)(36 * (style % 4));
    /* TileObject.Place TileObject.cs 66-75: KillTile the cut cells. */
    for (i = 0; i < 2; i++) {
        for (j = 0; j < 2; j++) {
            int32_t ct;
            id = tr_tile_id(w, num8 + i, num9 + j);
            ct = (int32_t)w->tile_type[id];
            if (active_at(w, id) && ct != 484
                && (tr_tile_sets_main_tile_cut(ct) || tr_tile_sets_breakable_when_placing(ct))) {
                int krc = tr_worldgen_kill_tile(sim, num8 + i, num9 + j);
                if (krc < 0)
                    return krc;
            }
        }
    }
    for (i = 0; i < 2; i++) {
        for (j = 0; j < 2; j++) {
            id = tr_tile_id(w, num8 + i, num9 + j);
            if (!active_at(w, id))
                write_tile_frame(w, num8 + i, num9 + j, 485,
                                 (int16_t)(base_x + i * 18),
                                 (int16_t)(j * 18));
        }
    }
    return 1;
}

/* WorldGen.PlatformProperTopFrame WorldGen.cs 51959-51970 (PlatformFrameWidth 18). */
static int platform_proper_top(int16_t frame_x)
{
    int num = (int)frame_x / 18;

    if ((num < 0 || num > 7) && (num < 12 || num > 16)) {
        if (num >= 25)
            return num <= 26;
        return 0;
    }
    return 1;
}

/* WorldGen.TopEdgeCanBeAttachedTo WorldGen.cs 52056-52070 */
static int top_edge_attach(const tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int32_t sl;

    if (!in_array(w, i, j))
        return 1;
    id = tr_tile_id(w, i, j);
    if (!active_at(w, id))
        return 0;
    type = (int32_t)w->tile_type[id];
    if (!(tr_worldgen_tbl_solid(type) || tr_worldgen_tbl_solid_top(type)))
        return 0;
    sl = slope_at(w, id);
    if ((sl == 1 || sl == 2)
        && !(is_platform(type) && platform_proper_top(w->state[id].frame_x)))
        return 0;
    if (half_at(w, id) || actuated_at(w, id))
        return 0;
    return 1;
}

/* WorldGen.cs 52064-52110 Right/Left/BottomEdgeCanBeAttachedTo; edge
 * 0 right, 1 left, 2 bottom. Out of the array the C# index throws into the
 * catch: false. */
static int side_edge_attach(const tr_worldgen_sim_t *sim, int32_t i, int32_t j, int edge)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int32_t sl;

    if (!in_array(w, i, j))
        return 0;
    id = tr_tile_id(w, i, j);
    if (!active_at(w, id))
        return 0;
    type = (int32_t)w->tile_type[id];
    if (!tr_worldgen_tbl_solid(type) || tr_worldgen_tbl_solid_top(type))
        return 0;
    sl = slope_at(w, id);
    if (edge == 0 && (sl == 1 || sl == 3))
        return 0;
    if (edge == 1 && (sl == 2 || sl == 4))
        return 0;
    if (edge == 2 && (sl == 3 || sl == 4))
        return 0;
    if (edge != 2 && half_at(w, id))
        return 0;
    if (actuated_at(w, id) || tr_tile_sets_main_tile_no_attach(type))
        return 0;
    return 1;
}

/* WorldGen.cs 64477-64539 CheckTorch. */
static int check_torch(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    int16_t num = 0;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int32_t tree = -1;
    int32_t tree2 = -1;
    int32_t tree3 = -1;
    int32_t tree4 = -1;
    int rc;

    if (!in_array(w, x - 1, y - 1) || !in_array(w, x + 1, y + 1))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    if (w->state[id].frame_x >= 66)
        num = 66;
    if (active_at(w, tr_tile_id(w, x, y + 1))
        && ((is_platform((int32_t)w->tile_type[tr_tile_id(w, x, y + 1)])
             && top_edge_attach(sim, x, y + 1))
            || (!half_at(w, tr_tile_id(w, x, y + 1))
                && slope_at(w, tr_tile_id(w, x, y + 1)) != 1
                && slope_at(w, tr_tile_id(w, x, y + 1)) != 2)))
        num2 = (int32_t)w->tile_type[tr_tile_id(w, x, y + 1)];
    if (active_at(w, tr_tile_id(w, x - 1, y))
        && (slope_at(w, tr_tile_id(w, x - 1, y)) == 0
            || (slope_at(w, tr_tile_id(w, x - 1, y)) % 2) != 1))
        num3 = (int32_t)w->tile_type[tr_tile_id(w, x - 1, y)];
    if (active_at(w, tr_tile_id(w, x + 1, y))
        && (slope_at(w, tr_tile_id(w, x + 1, y)) == 0
            || (slope_at(w, tr_tile_id(w, x + 1, y)) % 2) != 0))
        num4 = (int32_t)w->tile_type[tr_tile_id(w, x + 1, y)];
    if (active_at(w, tr_tile_id(w, x - 1, y + 1)))
        tree = (int32_t)w->tile_type[tr_tile_id(w, x - 1, y + 1)];
    if (active_at(w, tr_tile_id(w, x + 1, y + 1)))
        tree2 = (int32_t)w->tile_type[tr_tile_id(w, x + 1, y + 1)];
    if (active_at(w, tr_tile_id(w, x - 1, y - 1)))
        tree3 = (int32_t)w->tile_type[tr_tile_id(w, x - 1, y - 1)];
    if (active_at(w, tr_tile_id(w, x + 1, y - 1)))
        tree4 = (int32_t)w->tile_type[tr_tile_id(w, x + 1, y - 1)];

    if (num2 >= 0 && tr_worldgen_tbl_solid(num2)
        && (!tr_tile_sets_main_tile_no_attach(num2) || is_platform(num2)))
        w->state[id].frame_x = num;
    else if ((num3 >= 0 && tr_worldgen_tbl_solid(num3) && !tr_tile_sets_main_tile_no_attach(num3))
             || (num3 >= 0 && tr_tile_sets_is_beam(num3))
             || (tr_tile_sets_is_atree_trunk(num3) && tr_tile_sets_is_atree_trunk(tree3)
                 && tr_tile_sets_is_atree_trunk(tree)))
        w->state[id].frame_x = (int16_t)(22 + num);
    else if ((num4 >= 0 && tr_worldgen_tbl_solid(num4) && !tr_tile_sets_main_tile_no_attach(num4))
             || (num4 >= 0 && tr_tile_sets_is_beam(num4))
             || (tr_tile_sets_is_atree_trunk(num4) && tr_tile_sets_is_atree_trunk(tree4)
                 && tr_tile_sets_is_atree_trunk(tree2)))
        w->state[id].frame_x = (int16_t)(44 + num);
    else if (w->wall_type[id] > 0)
        w->state[id].frame_x = num;
    else {
        rc = tr_worldgen_kill_tile(sim, x, y);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 60625-60767 Platform TileFrame. */
static int frame_platform_neighbor_id(int32_t num, int32_t type)
{
    if (tr_tile_is_stone(type))
        return 1;
    if (is_platform(type))
        return num;
    return type;
}

/* WorldGen.cs 60625-60767 platform TileFrame. */
static int frame_platform(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t id_l;
    size_t id_r;
    size_t id_dl;
    size_t id_dr;
    size_t id_ul;
    size_t id_ur;
    int32_t num;
    int32_t num4 = -1;
    int32_t num5 = -1;
    int32_t sl;
    int32_t rx = 90;

    if (!in_array(w, i, j) || !in_array(w, i - 1, j)
        || !in_array(w, i + 1, j)
        || !in_array(w, i - 1, j + 1)
        || !in_array(w, i + 1, j + 1)
        || !in_array(w, i - 1, j - 1)
        || !in_array(w, i + 1, j - 1))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    id_l = tr_tile_id(w, i - 1, j);
    id_r = tr_tile_id(w, i + 1, j);
    id_dl = tr_tile_id(w, i - 1, j + 1);
    id_dr = tr_tile_id(w, i + 1, j + 1);
    id_ul = tr_tile_id(w, i - 1, j - 1);
    id_ur = tr_tile_id(w, i + 1, j - 1);
    num = (int32_t)w->tile_type[id];
    if (tr_tile_is_stone(num))
        num = 1;
    if (active_at(w, id_l))
        num5 = frame_platform_neighbor_id(num, (int32_t)w->tile_type[id_l]);
    if (active_at(w, id_r))
        num4 = frame_platform_neighbor_id(num, (int32_t)w->tile_type[id_r]);
    /* WorldGen.cs 60658-60662 use Main.tileSolid, not the default table.
     * Pass 54 leaves tileSolid[190]/[192] false through this pass. */
    {
        int solid;

        if (num4 >= 0) {
            solid = tr_worldgen_tile_solid(sim, num4);
            if (solid < 0)
                return TR_WG_ERR_UNIMPLEMENTED;
            if (!solid)
                num4 = -1;
        }
        if (num5 >= 0) {
            solid = tr_worldgen_tile_solid(sim, num5);
            if (solid < 0)
                return TR_WG_ERR_UNIMPLEMENTED;
            if (!solid)
                num5 = -1;
        }
    }
    if (num5 == num && half_at(w, id_l) != half_at(w, id))
        num5 = -1;
    if (num4 == num && half_at(w, id_r) != half_at(w, id))
        num4 = -1;
    if (num5 != -1 && num5 != num && half_at(w, id))
        num5 = -1;
    if (num4 != -1 && num4 != num && half_at(w, id))
        num4 = -1;
    if (num5 == -1 && active_at(w, id_ul)
        && w->tile_type[id_ul] == (uint16_t)num && slope_at(w, id_ul) == 1)
        num5 = num;
    if (num4 == -1 && active_at(w, id_ur)
        && w->tile_type[id_ur] == (uint16_t)num && slope_at(w, id_ur) == 2)
        num4 = num;
    if (num5 == num && slope_at(w, id_l) == 2 && num4 != num)
        num4 = -1;
    if (num4 == num && slope_at(w, id_r) == 1 && num5 != num)
        num5 = -1;
    sl = slope_at(w, id);
    if (sl == 1) {
        if (is_platform((int32_t)w->tile_type[id_r]) && slope_at(w, id_r) == 0
            && !half_at(w, id_r))
            rx = 468;
        else if (!active_at(w, id_dr)
                 && (!is_platform((int32_t)w->tile_type[id_dr])
                     || slope_at(w, id_dr) == 2)) {
            if (!active_at(w, id_l)
                && (!is_platform((int32_t)w->tile_type[id_ul])
                    || slope_at(w, id_ul) != 1))
                rx = 432;
            else
                rx = 360;
        } else if (!active_at(w, id_l)
                   && (!is_platform((int32_t)w->tile_type[id_ul])
                       || slope_at(w, id_ul) != 1))
            rx = 396;
        else
            rx = 180;
    } else if (sl == 2) {
        if (is_platform((int32_t)w->tile_type[id_l]) && slope_at(w, id_l) == 0
            && !half_at(w, id_l))
            rx = 450;
        else if (!active_at(w, id_dl)
                 && (!is_platform((int32_t)w->tile_type[id_dl])
                     || slope_at(w, id_dl) == 1)) {
            if (!active_at(w, id_r)
                && (!is_platform((int32_t)w->tile_type[id_ur])
                    || slope_at(w, id_ur) != 2))
                rx = 414;
            else
                rx = 342;
        } else if (!active_at(w, id_r)
                   && (!is_platform((int32_t)w->tile_type[id_ur])
                       || slope_at(w, id_ur) != 2))
            rx = 378;
        else
            rx = 144;
    } else if (num5 == num && num4 == num) {
        if (slope_at(w, id_l) == 2 && slope_at(w, id_r) == 1)
            rx = 252;
        else if (slope_at(w, id_l) == 2)
            rx = 216;
        else if (slope_at(w, id_r) == 1)
            rx = 234;
        else
            rx = 0;
    } else if (num5 == num && num4 == -1) {
        rx = (slope_at(w, id_l) == 2) ? 270 : 18;
    } else if (num5 == -1 && num4 == num) {
        rx = (slope_at(w, id_r) == 1) ? 288 : 36;
    } else if (num5 != num && num4 == num)
        rx = 54;
    else if (num5 == num && num4 != num)
        rx = 72;
    else if (num5 != num && num5 != -1 && num4 == -1)
        rx = 108;
    else if (num5 == -1 && num4 != num && num4 != -1)
        rx = 126;
    else
        rx = 90;
    w->state[id].frame_x = (int16_t)rx;
    return TR_WG_OK;
}

/* WorldGen.cs 32375-32445 type-185 Check2x1 drops. Stack Next only. */
/* One Check2x1 small-pile (185) drop: the stack is drawn first (genRand,
 * an argument), then Item.NewItem outside worldgen. WorldGen.cs 32287-32323. */
static int pile_coin(tr_worldgen_sim_t *sim, int32_t num, int32_t y, int32_t type,
                     int32_t stack)
{
    if (sim->gen)
        return TR_WG_OK;
    return tr_worldgen_new_item_stack(sim, num * 16, y * 16, 32, 32, type, stack);
}

#define RET(x) do { rc = (x); if (rc < 0) return rc; } while (0)
static int check_2x1_drop_185(tr_worldgen_sim_t *sim, int32_t num, int32_t y, int32_t frame_x)
{
    int rc;
    if (frame_x >= 576 && frame_x <= 610) {
        RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 10, 100, SITE_PT_CHECK2X1_DROP)));
        RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 20, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_CHECK2X1_DROP) != 0)
            RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 10, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_CHECK2X1_DROP) != 0)
            RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 20, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 2, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 10, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 2, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 20, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 10, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 20, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 4, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 10, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 4, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 20, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 5, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 10, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 5, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 71, tr_rng_next_range(&sim->gen_rand, 20, 100, SITE_PT_CHECK2X1_DROP)));
    }
    if (frame_x >= 612 && frame_x <= 646) {
        RET(pile_coin(sim, num, y, 72, tr_rng_next_range(&sim->gen_rand, 10, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 2, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 72, tr_rng_next_range(&sim->gen_rand, 20, 100, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 72, tr_rng_next_range(&sim->gen_rand, 30, 100, SITE_PT_CHECK2X1_DROP)));
    }
    if (frame_x >= 648 && frame_x <= 682) {
        RET(pile_coin(sim, num, y, 73, tr_rng_next_range(&sim->gen_rand, 1, 6, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 2, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 73, tr_rng_next_range(&sim->gen_rand, 2, 6, SITE_PT_CHECK2X1_DROP)));
        if (tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_CHECK2X1_DROP) == 0)
            RET(pile_coin(sim, num, y, 73, tr_rng_next_range(&sim->gen_rand, 3, 6, SITE_PT_CHECK2X1_DROP)));
    }
    if (frame_x >= 684 && frame_x <= 718)
        RET(pile_coin(sim, num, y, 181, tr_rng_next_range(&sim->gen_rand, 1, 4, SITE_PT_CHECK2X1_DROP)));
    if (frame_x >= 720 && frame_x <= 754)
        RET(pile_coin(sim, num, y, 180, tr_rng_next_range(&sim->gen_rand, 1, 4, SITE_PT_CHECK2X1_DROP)));
    if (frame_x >= 756 && frame_x <= 790)
        RET(pile_coin(sim, num, y, 177, tr_rng_next_range(&sim->gen_rand, 1, 4, SITE_PT_CHECK2X1_DROP)));
    if (frame_x >= 792 && frame_x <= 826)
        RET(pile_coin(sim, num, y, 179, tr_rng_next_range(&sim->gen_rand, 1, 4, SITE_PT_CHECK2X1_DROP)));
    if (frame_x >= 828 && frame_x <= 862)
        RET(pile_coin(sim, num, y, 178, tr_rng_next_range(&sim->gen_rand, 1, 4, SITE_PT_CHECK2X1_DROP)));
    if (frame_x >= 864 && frame_x <= 898)
        RET(pile_coin(sim, num, y, 182, tr_rng_next_range(&sim->gen_rand, 1, 4, SITE_PT_CHECK2X1_DROP)));
    return TR_WG_OK;
}
#undef RET

/* WorldGen.cs 32145-32531 Check2x1. */
/* Check2x1 drops other than 185. WorldGen.cs 32246-32529. */
static int check_2x1_drops(tr_worldgen_sim_t *sim, int32_t num, int32_t y,
                           int32_t type, int32_t num3, int32_t num4)
{
    static const int16_t k_bench[] = {
        916, 1145, 1398, 1401, 1404, 1461, 1511, 1795, 1817, 2229, 2251, 2252,
        2253, 2534, 673, 2631, 2632, 2633, 2826, 3156, 3158, 3157, 3909, 3910,
        3949, 3975, 4163, 4184, 4205, 4226, 4315, 4584, 5166, 5187, 5208
    };
    static const int16_t k_649[][2] = {
        {6, 3}, {16, 154}, {17, 71}, {18, 72}, {19, 73}, {20, 181}, {21, 180},
        {22, 177}, {23, 179}, {24, 178}, {25, 182}, {31, 593}, {34, 9},
        {38, 150}, {41, 3}, {47, 3271}, {53, 3086}, {59, 3081}, {62, 62},
        {65, 169}
    };
    int32_t item = 0;
    size_t n;

    if (type == 16)
        item = num3 == 1 ? 716 : 35;
    if (type == 18) {
        /* Work benches. */
        item = 36;
        if (num3 >= 1 && num3 <= 3)
            item = 634 + num3;
        else if (num3 >= 4 && num3 <= 8)
            item = 807 + num3;
        else if (num3 >= 9 && num3 <= 43)
            item = k_bench[num3 - 9];
    }
    if (type == 462)
        item = 3795;
    if (type == 29)
        item = 87;
    if (type == 103) {
        item = 356;
        if (num3 == 1) item = 2235;
        if (num3 == 2) item = 2242;
        if (num3 == 3) item = 2243;
    }
    if (type == 134)
        item = num3 == 1 ? 1220 : 525;
    if (type == 649) {
        int32_t v = num3 + num4 * 53;
        for (n = 0; n < sizeof(k_649) / sizeof(k_649[0]); n++)
            if (v < k_649[n][0]) {
                item = k_649[n][1];
                break;
            }
    }
    if (item <= 0)
        return TR_WG_OK;
    return tr_worldgen_tile_break_item(sim, num * 16, y * 16, 32, 32, item);
}

static int check_2x1(tr_worldgen_sim_t *sim, int32_t i, int32_t y, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id0, id1;
    int32_t num = i;
    int32_t num2;
    int32_t num5;
    int32_t num3d, num4d;
    int32_t frame_x;
    int32_t j;
    int flag = 1;
    int allow;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, y))
        return TR_WG_OK;

    id0 = tr_tile_id(w, num, y);
    num2 = (int32_t)w->state[id0].frame_x / 18;
    num3d = num2 >> 1;
    num4d = (int32_t)w->state[id0].frame_y / 18;
    num2 %= 2;
    num -= num2;

    if (!in_array(w, num, y) || !in_array(w, num + 1, y)
        || !in_array(w, num, y + 1) || !in_array(w, num + 1, y + 1))
        return TR_WG_CS_EXCEPTION;

    id0 = tr_tile_id(w, num, y);
    id1 = tr_tile_id(w, num + 1, y);

    /* WorldGen.cs 32172. Pair match does not require active. */
    if ((int32_t)w->state[id1].frame_x == (int32_t)w->state[id0].frame_x + 18
        && (int32_t)w->tile_type[id0] == type
        && (int32_t)w->tile_type[id1] == type)
        flag = 0;

    if (type == 29 || type == 103 || type == 462) {
        size_t b0 = tr_tile_id(w, num, y + 1);
        size_t b1 = tr_tile_id(w, num + 1, y + 1);
        int32_t sl0 = slope_at(w, b0);
        int32_t sl1 = slope_at(w, b1);
        if (!active_at(w, b0) || !tr_tile_sets_main_tile_table((int32_t)w->tile_type[b0])
            || half_at(w, b0) || sl0 == 1 || sl0 == 2)
            flag = 1;
        if (!active_at(w, b1) || !tr_tile_sets_main_tile_table((int32_t)w->tile_type[b1])
            || half_at(w, b1) || sl1 == 1 || sl1 == 2)
            flag = 1;
    } else {
        allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, num, y + 1);
        if (allow < 0)
            return allow;
        if (!allow)
            flag = 1;
        allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, num + 1, y + 1);
        if (allow < 0)
            return allow;
        if (!allow)
            flag = 1;
    }

    if (type == 185) {
        int32_t fx = (int32_t)w->state[id0].frame_x;
        int32_t t0 = (int32_t)w->tile_type[tr_tile_id(w, num, y + 1)];
        int32_t t1 = (int32_t)w->tile_type[tr_tile_id(w, num + 1, y + 1)];

        if (fx >= 1368 && fx <= 1458 && t0 != 2 && t1 != 2 && t0 != 477
            && t1 != 477 && t0 != 492 && t1 != 492) {
            w->state[id0].frame_x = (int16_t)(fx - 1368);
            w->state[id1].frame_x = (int16_t)((int32_t)w->state[id1].frame_x
                                              - 1368);
        }
        num5 = (int32_t)w->state[id0].frame_x / 36;
        num5 += ((int32_t)w->state[id0].frame_y / 18 - 1) * 52;
        for (j = num; j < num + 2; j = cs_add(j, 1)) {
            size_t below = tr_tile_id(w, j, y + 1);
            uint16_t type2;

            if (!active_at(w, below))
                continue;
            type2 = w->tile_type[below];
            switch (num5) {
            case 25:
            case 26:
            case 27:
            case 28:
            case 29:
            case 30:
                if (!tr_tile_sets_snow((int32_t)type2)
                    && !tr_tile_sets_conversion_ice((int32_t)type2)
                    && type2 != 162 && type2 != 224)
                    flag = 1;
                break;
            case 41:
            case 42:
            case 43:
            case 44:
            case 45:
            case 46:
            case 62:
            case 63:
            case 64:
                if (!tr_tile_sets_conversion_sand((int32_t)type2)
                    && !tr_tile_sets_conversion_hardened_sand((int32_t)type2)
                    && !tr_tile_sets_conversion_sandstone((int32_t)type2))
                    flag = 1;
                break;
            default:
                break;
            }
        }
    }

    if (!flag)
        return TR_WG_OK;
    /* WorldGen.cs 32231-32530. Item drops skipped (worldgen) except 185. */
    frame_x = (int32_t)w->state[id0].frame_x;
    if (!active_at(w, id0))
        frame_x = (int32_t)w->state[id1].frame_x;
    sim->destroy_object = true;
    /* WorldGen.cs:32240-32244 KillTile(num, y) / KillTile(num + 1, y): in the
     * tick these are full KillTile calls (DropBait, drops, framing);
     * worldgen keeps the basic kill. */
    if (active_at(w, id0) && (int32_t)w->tile_type[id0] == type) {
        rc = tr_worldgen_kill_tile(sim, num, y);
        if (rc < 0) {
            sim->destroy_object = false;
            return rc;
        }
    }
    if (in_array(w, num + 1, y)) {
        id1 = tr_tile_id(w, num + 1, y);
        if (active_at(w, id1) && (int32_t)w->tile_type[id1] == type) {
            rc = tr_worldgen_kill_tile(sim, num + 1, y);
            if (rc < 0) {
                sim->destroy_object = false;
                return rc;
            }
        }
    }
    if (type == 185) {
        rc = check_2x1_drop_185(sim, num, y, frame_x);
        if (rc < 0) {
            sim->destroy_object = false;
            return rc;
        }
    }
    if (!sim->gen) {
        rc = check_2x1_drops(sim, num, y, type, num3d, num4d);
        if (rc < 0) {
            sim->destroy_object = false;
            return rc;
        }
    }
    sim->destroy_object = false;
    rc = tr_worldgen_square_tile_frame(sim, num, y, 1);
    if (rc < 0)
        return rc;
    return tr_worldgen_square_tile_frame(sim, num + 1, y, 1);
}

/* WorldGen.cs 29344-29375 CheckOnTable1x1 */
static int check_on_table_1x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id_below;
    int32_t below_type;
    int32_t sl;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, y) || !in_array(w, x, y + 1))
        return TR_WG_OK;

    id_below = tr_tile_id(w, x, y + 1);
    below_type = (int32_t)w->tile_type[id_below];
    sl = slope_at(w, id_below);

    if (sl == 1 || sl == 2) {
        if (is_platform(below_type)) {
            int32_t bt = block_type_at(w, id_below);
            int ok = 0;
            if (bt == 3 && in_array(w, x - 1, y + 1)) {
                size_t id_left = tr_tile_id(w, x - 1, y + 1);
                if (active_at(w, id_left) && block_type_at(w, id_left) == 0
                    && is_platform((int32_t)w->tile_type[id_left]))
                    ok = 1;
            }
            if (bt == 2 && in_array(w, x + 1, y + 1)) {
                size_t id_right = tr_tile_id(w, x + 1, y + 1);
                if (active_at(w, id_right) && block_type_at(w, id_right) == 0
                    && is_platform((int32_t)w->tile_type[id_right]))
                    ok = 1;
            }
            if (!ok)
                return tr_worldgen_kill_tile(sim, x, y);
            return TR_WG_OK;
        }
        return tr_worldgen_kill_tile(sim, x, y);
    }

    if (active_at(w, id_below) && tr_tile_sets_main_tile_table(below_type) && !half_at(w, id_below))
        return TR_WG_OK;

    if (type == 78) {
        if (tr_worldgen_solid_tile_allow_bottom_slope(sim, x, y + 1))
            return TR_WG_OK;
    }

    return tr_worldgen_kill_tile(sim, x, y);
}

/* Chest.CanDestroyChest: true if no chest or the slot has no items. */
static int chest_slot_empty(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int32_t ci;
    int32_t it;

    if (sim->chests == NULL)
        return 1;
    for (ci = 0; ci < TR_WG_CHEST_CAP; ci++) {
        const tr_worldgen_chest_slot_t *ch = &sim->chests->chests[ci];

        if (!ch->occupied || ch->x != x || ch->y != y)
            continue;
        for (it = 0; it < TR_WG_CHEST_ITEMS; it++) {
            if (ch->item[it].type > 0 && ch->item[it].stack > 0)
                return 0;
        }
        return 1;
    }
    return 1;
}

/* Chest.CanDestroyChest and GetChestItemDrop outside worldgen (the tick's
 * Main.chest and Chest.chestItemSpawn). Strong definitions in
 * src/tick/tick_worldgen.c. */
__attribute__((weak)) int tr_worldgen_chest_can_destroy(tr_worldgen_sim_t *sim, int32_t x,
                                                        int32_t y)
{
    (void)sim;
    (void)x;
    (void)y;
    return TR_WG_ERR_UNIMPLEMENTED;
}

__attribute__((weak)) int tr_worldgen_chest_item_drop(tr_worldgen_sim_t *sim, int32_t type,
                                                      int32_t frame_x, int32_t *out)
{
    (void)sim;
    (void)type;
    (void)frame_x;
    *out = 0;
    return TR_WG_ERR_UNIMPLEMENTED;
}

/* WorldGen.cs 41735-41775 CheckChest */
static int check_chest(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num = 0;
    int32_t num2 = j;
    int flag = 0;
    int32_t k, l;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;

    id = tr_tile_id(w, i, j);
    num += (int32_t)w->state[id].frame_x / 18;
    num2 += (int32_t)w->state[id].frame_y / 18 * -1;
    while (num > 1)
        num -= 2;

    num *= -1;
    num += i;

    for (k = num; k < num + 2; k++) {
        for (l = num2; l < num2 + 2; l++) {
            int32_t num3;
            if (!in_array(w, k, l))
                return TR_WG_ERR_UNIMPLEMENTED;
            id = tr_tile_id(w, k, l);
            for (num3 = (int32_t)w->state[id].frame_x / 18; num3 > 1; num3 -= 2) {
            }
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || num3 != k - num
                || (int32_t)w->state[id].frame_y != (l - num2) * 18)
                flag = 1;
        }

        if (!in_array(w, k, num2 + 2))
            return TR_WG_ERR_UNIMPLEMENTED;
        id = tr_tile_id(w, k, num2 + 2);
        /* WorldGen.cs 41767: floor failure is gated on Chest.CanDestroyChest. */
        if (!active_at(w, id) || !tr_worldgen_tbl_solid((int32_t)w->tile_type[id])) {
            int can = sim->gen ? chest_slot_empty(sim, num, num2)
                               : tr_worldgen_chest_can_destroy(sim, num, num2);
            if (can < 0)
                return can;
            if (can)
                flag = 1;
        }
    }

    if (!flag)
        return TR_WG_OK;
    if (!sim->gen) {
        /* WorldGen.cs 41773-41787 outside worldgen: GetChestItemDrop, then
         * DestroyChest and KillTile per cell (KillTile's
         * CheckTileBreakability2_ShouldTileSurvive keeps a filled chest's
         * tiles, tr_worldgen_chest_tile_survives), then Item.NewItem. */
        int32_t drop = 0;
        int rc = tr_worldgen_chest_item_drop(sim, type,
                                             (int32_t)w->state[tr_tile_id(w, i, j)].frame_x,
                                             &drop);
        if (rc < 0)
            return rc;
        sim->destroy_object = true;
        for (k = num; k < num + 2; k++) {
            for (l = num2; l < num2 + 3; l++) {
                rc = kill_type_cell(sim, k, l, type);
                if (rc < 0)
                    return restore_destroy_object(sim, rc);
            }
        }
        rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, drop);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
        sim->destroy_object = false;
        return TR_WG_OK;
    }
    /* WorldGen.cs 41775-41788 plus KillTile 46516-46518
     * CheckTileBreakability2_ShouldTileSurvive: a filled chest keeps its
     * tiles. DestroyChest only clears an empty slot. */
    sim->destroy_object = true;
    {
        int empty = chest_slot_empty(sim, num, num2);

        if (sim->chests != NULL && empty) {
            int32_t ci;

            for (ci = 0; ci < TR_WG_CHEST_CAP; ci++) {
                tr_worldgen_chest_slot_t *ch = &sim->chests->chests[ci];

                if (!ch->occupied || ch->x != num || ch->y != num2)
                    continue;
                memset(ch, 0, sizeof(*ch));
                ch->occupied = 0;
                break;
            }
        }
        if (empty) {
            for (k = num; k < num + 2; k++) {
                for (l = num2; l < num2 + 3; l++) {
                    int krc = kill_type_cell(sim, k, l, type);

                    if (krc < 0)
                        return restore_destroy_object(sim, krc);
                }
            }
        }
    }
    sim->destroy_object = false;
    return TR_WG_OK;
}

/* WorldGen.cs 34331-34475 Check3x2 validity for tables (14), dressers (88), etc. */
/* WorldGen.cs 34368: 3x2 types that may also stand on platforms. */
static int check_3x2_platform_type(int32_t type)
{
    return type == 285 || type == 286 || type == 298 || type == 299
        || type == 310 || type == 339 || type == 538
        || (type >= 361 && type <= 364) || type == 532 || type == 544
        || type == 533 || type == 555 || type == 556 || type == 582
        || type == 619 || type == 629;
}

/* WorldGen.GetItemDrop_Benches WorldGen.cs 28919. */
static int32_t bench_item(int32_t style)
{
    static const int16_t k[] = {
        335, 2397, 2398, 2399, 2400, 2401, 2402, 2403, 2404, 2405, 2406, 2407,
        2408, 2409, 2410, 2411, 2412, 2413, 2414, 2415, 2416, 2521, 2527, 2539,
        858, 2582, 2634, 2635, 2636, 2823, 3150, 3152, 3151, 3918, 3919, 3947,
        3973, 4161, 4182, 4203, 4224, 4313, 4582, 4993, 5164, 5185, 5206
    };
    if (style >= 0 && style < (int32_t)(sizeof(k) / sizeof(k[0])))
        return k[style];
    return 335;
}

/* WorldGen.GetDresserItemDrop WorldGen.cs 35063-35143. */
static int32_t dresser_item(int32_t style)
{
    static const int16_t k[] = {
        2529, 2545, 2562, 2577, 2637, 2638, 2639, 2640, 2816, 3132, 3134,
        3133, 3911, 3912, 3913, 3914, 3934, 3968, 4148, 4169, 4190, 4211,
        4301, 4569, 5151, 5172, 5193
    };
    if (style >= 1 && style <= 3)
        return 646 + style;
    if (style == 4)
        return 918;
    if (style >= 5 && style <= 15)
        return 2386 + style - 5;
    if (style >= 16 && style <= 42)
        return k[style - 16];
    return 334;
}

/* WorldGen.GetCampfireItemDrop WorldGen.cs 35145-35180. */
static int32_t campfire_item(int32_t style)
{
    if (style >= 1 && style <= 5)
        return 3046 + style - 1;
    if (style == 6)
        return 3723;
    if (style == 7)
        return 3724;
    if (style >= 8 && style <= 13)
        return 4689 + style - 8;
    if (style == 14)
        return 5299;
    if (style == 15)
        return 5357;
    return 966;
}

/* KillTile_GetItemDrops includeLargeObjectDrops arms for the dresser 88
 * and campfire 215 (WorldGen.cs 46620-46629): style frameX / 54. */
int32_t tr_worldgen_large_object_item(int32_t type, int32_t frame_x)
{
    if (type == 88)
        return dresser_item(frame_x / 54);
    if (type == 215)
        return campfire_item(frame_x / 54);
    return 0;
}

/* Check3x2 table (14) drop. WorldGen.cs 34527-34611. */
static int32_t table_item(int32_t num6)
{
    static const int16_t k[][2] = {
        {8, 917}, {9, 1144}, {10, 1397}, {11, 1400}, {12, 1403}, {13, 1460},
        {14, 1510}, {23, 1926}, {21, 1794}, {22, 1816}, {24, 2248},
        {25, 2259}, {26, 2532}, {27, 2550}, {28, 677}, {29, 2583},
        {30, 2743}, {31, 2824}, {32, 3153}, {33, 3155}, {34, 3154}
    };
    size_t n;
    if (num6 >= 1 && num6 <= 3)
        return 637 + num6;
    if (num6 >= 15 && num6 <= 20)
        return 1698 + num6;
    if (num6 >= 4 && num6 <= 7)
        return 823 + num6;
    for (n = 0; n < sizeof(k) / sizeof(k[0]); n++)
        if (k[n][0] == num6)
            return k[n][1];
    return 32;
}

/* Check3x2 piano (87) drop. WorldGen.cs 34839-34928. */
static int32_t piano_item(int32_t num6)
{
    static const int16_t k[] = {
        2531, 2548, 2565, 2580, 2671, 2821, 3141, 3143, 3142, 3915, 3916,
        3944, 3971, 4158, 4179, 4200, 4221, 4310, 4579, 5161, 5182, 5203
    };
    if (num6 >= 1 && num6 <= 3)
        return 640 + num6;
    if (num6 == 4)
        return 919;
    if (num6 >= 5 && num6 <= 7)
        return 2245 + num6 - 5;
    if (num6 >= 8 && num6 <= 10)
        return 2254 + num6 - 8;
    if (num6 >= 11 && num6 <= 20)
        return 2376 + num6 - 11;
    if (num6 >= 21 && num6 <= 42)
        return k[num6 - 21];
    return 333;
}

/* WorldGen.Check3x2 drop switch for the types check_3x2_general owns.
 * WorldGen.cs 34527-34960. 26 (SmashAltar) is the caller's. */
static int check_3x2_general_drop(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                  int32_t type, int32_t num6, int32_t frame_x)
{
    static const int16_t k_plain[][2] = {
        {114, 398}, {298, 2190}, {299, 2191}, {285, 2174}, {286, 2175},
        {310, 2207}, {339, 2741}, {538, 4380}, {217, 995}, {218, 996},
        {377, 3198}, {244, 1449}, {17, 33}, {86, 332}
    };
    static const int16_t k_469[] = {
        3920, 3948, 3974, 4162, 4183, 4204, 4225, 4314, 4583, 5165, 5186, 5207
    };
    int32_t item = 0;
    size_t n;

    if (type == 14) {
        item = table_item(num6);
    } else if (type == 469) {
        item = (num6 >= 1 && num6 <= 11) ? k_469[num6] : 3920;
    } else if (type >= 361 && type <= 364) {
        item = 3073 + type - 361;
    } else if (type == 215) {
        item = campfire_item(num6);
    } else if (type == 87) {
        item = piano_item(num6);
    } else if (type == 88) {
        item = dresser_item(num6);
    } else if (type == 89) {
        item = bench_item(num6);
    } else if (type == 133) {
        item = frame_x >= 54 ? 1221 : 524;
    } else {
        for (n = 0; n < sizeof(k_plain) / sizeof(k_plain[0]); n++)
            if (k_plain[n][0] == type)
                item = k_plain[n][1];
    }
    if (type >= 391 && type <= 394)
        /* WorldGen.cs 34680-34682: the 48-wide drop rectangle. */
        return tr_worldgen_tile_break_item(sim, i * 16, j * 16, 48, 32, 3254 + type - 391);
    if (type == 405)
        item = 3364;
    else if (type == 555)
        item = 4475;
    else if (type == 556)
        item = 4476;
    if (item <= 0)
        return TR_WG_OK;
    return tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, item);
}

static int check_3x2_general(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num = j;
    int32_t num2 = 36;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6 = 0;
    int32_t num7;
    int32_t num8;
    int32_t k, l;
    int flag = 0;
    int flag2 = 0;
    int32_t frame_x0;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;

    id = tr_tile_id(w, i, j);
    num3 = (int32_t)w->state[id].frame_y / num2;
    num4 = (int32_t)w->state[id].frame_y % num2;
    num -= num4 / 18;
    num5 = (int32_t)w->state[id].frame_x / 18;
    while (num5 > 2) {
        num5 -= 3;
        num6++;
    }
    num5 = i - num5;
    num7 = num6 * 54;
    if (type == 14 && num6 == 25)
        flag2 = 1;

    num8 = num + 2;
    if (flag2)
        num8--;

    if (!in_array(w, num5, num) || !in_array(w, num5 + 2, num8))
        return TR_WG_ERR_UNIMPLEMENTED;

    for (k = num5; k < num5 + 3; k++) {
        for (l = num; l < num8; l++) {
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || (int32_t)w->state[id].frame_x != (k - num5) * 18 + num7
                || (int32_t)w->state[id].frame_y != (l - num) * 18 + num3 * 36)
                flag = 1;
        }
        if (check_3x2_platform_type(type)) {
            /* WorldGen.cs 34368-34371: platform or solid-top support too. */
            size_t bid = tr_tile_id(w, k, num8);
            int allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num8);
            if (allow < 0)
                return allow;
            if (!allow
                && (!nactive_at(w, bid)
                    || !tr_worldgen_tbl_solid_top((int32_t)w->tile_type[bid])
                    || w->state[bid].frame_y != 0)
                && (!active_at(w, bid)
                    || !tr_tile_sets_platforms((int32_t)w->tile_type[bid])))
                flag = 1;
            continue;
        }
        if (type == 26) {
            /* WorldGen.cs 34391-34396: no altar on a boulder. */
            size_t bid = tr_tile_id(w, k, num8);
            if (active_at(w, bid) && tr_tile_sets_boulders((int32_t)w->tile_type[bid]))
                flag = 1;
        }
        if (!tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num8))
            flag = 1;
    }

    if (!flag)
        return TR_WG_OK;
    frame_x0 = (int32_t)w->state[tr_tile_id(w, i, j)].frame_x;
    /* WorldGen.Check3x2 destroy: KillTile the 3x2 then SquareTileFrame. */
    sim->destroy_object = true;
    for (k = num5; k < num5 + 3; k++) {
        for (l = num; l < num8; l++) {
            if (!in_array(w, k, l))
                continue;
            id = tr_tile_id(w, k, l);
            if (active_at(w, id) && (int32_t)w->tile_type[id] == type) {
                int krc = tr_worldgen_kill_tile(sim, k, l);

                if (krc < 0) {
                    sim->destroy_object = false;
                    return krc;
                }
            }
        }
    }
    if (!sim->gen) {
        int drc = check_3x2_general_drop(sim, i, j, type, num6, frame_x0);
        if (drc < 0) {
            sim->destroy_object = false;
            return drc;
        }
    }
    /* WorldGen.cs 34655-34657: case 26 SmashAltar under destroyObject.
     * IsGeneratingHardMode is false on the tick. */
    if (type == 26 && !sim->no_tile_actions) {
        int src = tr_worldgen_smash_altar(sim, i, j);
        if (src < 0) {
            sim->destroy_object = false;
            return src;
        }
    }
    sim->destroy_object = false;
    /* WorldGen.cs 35041-35045: always TileFrame the 5x5 around the 3x2
     * origin (num-1 .. num+3), not the 3x1-shortened num8. */
    for (k = num5 - 1; k < num5 + 4; k++) {
        for (l = num - 1; l < num + 4; l++) {
            int frc = tr_worldgen_tile_frame(sim, k, l, 0);

            if (frc < 0)
                return frc;
        }
    }
    return TR_WG_OK;
}

/* Check4x2 bed (79) / bathtub (90) / picnic table (487) drops,
 * WorldGen.cs 32626-32847. Check3x4 101/102/463/617, 35369-35383. */
static int32_t check_4x2_item(int32_t type, int32_t num3)
{
    static const int16_t k_bed[] = {
        2139, 2140, 2231, 2520, 2538, 2553, 2568, 2669, 2811, 3162, 3164, 3163,
        3897, 3932, 3959, 4146, 4167, 4188, 4209, 4299, 4567, 5149, 5170, 5191
    };
    static const int16_t k_tub[] = {
        2232, 2519, 2537, 2552, 2567, 2658, 2659, 2660, 2661, 2662, 2663, 2810,
        3159, 3161, 3160, 3895, 3931, 3958, 4145, 4166, 4187, 4208, 4298, 4566,
        5148, 5169, 5190
    };
    if (type == 79) {
        if (num3 == 0) return 224;
        if (num3 == 4) return 920;
        if (num3 >= 9 && num3 <= 12) return 1710 + num3;
        if (num3 >= 5 && num3 <= 8) return 1465 + num3;
        if (num3 >= 13 && num3 <= 18) return 2066 + num3 - 13;
        if (num3 >= 19 && num3 <= 42) return k_bed[num3 - 19];
        return num3 + 643;
    }
    if (type == 487)
        return num3 == 1 ? 4065 : 4064;
    if (type == 90) {
        if (num3 == 0) return 336;
        if (num3 >= 1 && num3 <= 10) return 2072 + num3 - 1;
        if (num3 >= 11 && num3 <= 15) return 2124 + num3 - 11;
        if (num3 >= 16 && num3 <= 42) return k_tub[num3 - 16];
        return 0;
    }
    return 0;
}

static int32_t check_3x4_item(int32_t type, int32_t num3)
{
    static const int16_t k_case[] = {
        2233, 2536, 2540, 2554, 2569, 2670, 2817, 3165, 3167, 3166, 3917, 3933,
        3960, 4147, 4168, 4189, 4210, 4300, 4568, 5150, 5171, 5192
    };
    if (type == 101) {
        if (num3 >= 1 && num3 <= 3) return 1413 + num3;
        if (num3 == 4) return 1463;
        if (num3 == 5) return 1512;
        if (num3 >= 6 && num3 <= 17) return 2014 + num3;
        if (num3 >= 18 && num3 <= 21) return 2135 + num3 - 18;
        if (num3 >= 22 && num3 <= 43) return k_case[num3 - 22];
        return 354;
    }
    if (type == 102) return 355;
    if (type == 463) return 3813;
    if (type == 617) return num3 == 27 ? 5110 : 4924 + num3;
    return 0;
}

/* Legacy rack frameX: a column holding an item's netID or prefix stores
 * 5000 * n + data; (n - 1) * 18 is its plain frameX. WorldGen.cs 31518. */
static int32_t weapons_rack_plain_frame_x(int32_t fx)
{
    int32_t n = 0;

    while (fx >= 5000) {
        fx -= 5000;
        n++;
    }
    if (n != 0)
        fx = (n - 1) * 18;
    return fx;
}

/* WorldGen.CheckWeaponsRack WorldGen.cs 31510-31571 (legacy rack 334, 3x3
 * on walls). A broken rack drops Weapon Rack 2699 and KillTiles every 334
 * tile; KillTile drops a held item (tick_worldgen.c kill_tile_weapon_rack). */
static int check_weapons_rack(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t k, l;
    int flag = 0;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    num2 = j - (int32_t)w->state[id].frame_y / 18;
    num3 = weapons_rack_plain_frame_x((int32_t)w->state[id].frame_x) % 54;
    num = i - num3 / 18;
    if (!in_array(w, num, num2) || !in_array(w, num + 2, num2 + 2))
        return TR_WG_ERR_UNIMPLEMENTED; /* Main.tile index out of range */
    for (k = 0; k < 3; k++) {
        for (l = 0; l < 3; l++) {
            int32_t fx;

            id = tr_tile_id(w, num + k, num2 + l);
            fx = weapons_rack_plain_frame_x((int32_t)w->state[id].frame_x) % 54;
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != 334 || w->wall_type[id] <= 0
                || (int32_t)w->state[id].frame_y != l * 18 || fx != k * 18)
                flag = 1;
        }
    }
    if (!flag)
        return TR_WG_OK;
    rc = tr_worldgen_weapons_rack_te(sim, num, num2);
    if (rc < 0)
        return rc;
    sim->destroy_object = true;
    rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 48, 48, 2699);
    if (rc < 0) {
        sim->destroy_object = false;
        return rc;
    }
    /* TEWeaponsRack.Kill(num, num2): no entity here (checked above). */
    for (k = 0; k < 3; k++) {
        for (l = 0; l < 3; l++) {
            id = tr_tile_id(w, num + k, num2 + l);
            if (active_at(w, id) && (int32_t)w->tile_type[id] == 334) {
                int krc = tr_worldgen_kill_tile(sim, num + k, num2 + l);

                if (krc < 0) {
                    sim->destroy_object = false;
                    return krc;
                }
            }
        }
    }
    sim->destroy_object = false;
    return TR_WG_OK;
}

/* WorldGen.cs 32565-32620 Check4x2 validity for beds (79), bathtubs (90), etc. */
static int check_4x2(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num = i;
    int32_t num2;
    int32_t num3 = 0;
    int32_t k, l;
    int flag = 0;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;

    id = tr_tile_id(w, i, j);
    {
        int32_t origin_fx = (int32_t)w->state[id].frame_x;

        num = (type != 487) ? (num + origin_fx / 18 * -1)
                            : (num + origin_fx / 18 % 4 * -1);
        /* WorldGen.cs 32139 and 32157: Main.tile[i, j].frameX, not the loop cell. */
        if ((type == 79 || type == 90) && origin_fx >= 72)
            num += 4;

        num2 = (int32_t)w->state[id].frame_y / 18;
        while (num2 > 1) {
            num2 -= 2;
            num3++;
        }
        num2 = j - num2;
        if (type == 487)
            num3 = origin_fx / 72;

        if (!in_array(w, num, num2) || !in_array(w, num + 3, num2 + 2))
            return TR_WG_ERR_UNIMPLEMENTED;

        for (k = num; k < num + 4; k++) {
            for (l = num2; l < num2 + 2; l++) {
                int32_t num4 = (k - num) * 18;
                int32_t num5 = (l - num2) * 18;
                if ((type == 79 || type == 90) && origin_fx >= 72)
                    num4 = (k - num + 4) * 18;
                if (type == 487)
                    num4 += num3 * 72;
                else
                    num5 += num3 * 36;

                id = tr_tile_id(w, k, l);
                if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                    || (int32_t)w->state[id].frame_x != num4
                    || (int32_t)w->state[id].frame_y != num5)
                    flag = 1;
            }

            id = tr_tile_id(w, k, num2 + 2);
            if (!tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num2 + 2)
                && (!active_at(w, id) || !is_platform((int32_t)w->tile_type[id])))
                flag = 1;
        }
    }

    if (!flag)
        return TR_WG_OK;
    /* WorldGen.cs 32613-32853 Check4x2 destroy and drops. */
    sim->destroy_object = true;
    for (k = num; k < num + 4; k++) {
        for (l = num2; l < num2 + 3; l++) {
            int krc = kill_type_cell(sim, k, l, type);

            if (krc < 0)
                return restore_destroy_object(sim, krc);
        }
    }
    if (!sim->gen) {
        int32_t item = check_4x2_item(type, num3);
        if (item > 0) {
            int irc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, item);
            if (irc < 0)
                return restore_destroy_object(sim, irc);
        }
    }
    sim->destroy_object = false;
    return reframe_rect(sim, num - 1, num2 - 1, num + 4, num2 + 4);
}

/* WorldGen.cs 35174-35220 Check3x4 validity for bookcases (101), etc. */
static int check_3x4(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num = i;
    int32_t num2 = j;
    int32_t num3 = 0;
    int32_t num4 = 0;
    int32_t num5;
    int32_t num6;
    int32_t k, l;
    int flag = 0;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;

    id = tr_tile_id(w, i, j);
    num5 = (int32_t)w->state[id].frame_x / 18;
    num6 = (int32_t)w->state[id].frame_y / 18;
    while (num5 >= 3) {
        num3++;
        num5 -= 3;
    }
    while (num6 >= 4) {
        num4++;
        num6 -= 4;
    }
    num -= num5;
    num2 -= num6;

    if (!in_array(w, num, num2) || !in_array(w, num + 2, num2 + 4))
        return TR_WG_ERR_UNIMPLEMENTED;

    for (k = num; k < num + 3; k++) {
        for (l = num2; l < num2 + 4; l++) {
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || (int32_t)w->state[id].frame_x != num3 * 54 + (k - num) * 18
                || (int32_t)w->state[id].frame_y != num4 * 72 + (l - num2) * 18)
                flag = 1;
        }
        if (!tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num2 + 4))
            flag = 1;
    }

    if (!flag)
        return TR_WG_OK;
    /* WorldGen.cs 35352-35389 Check3x4 destroy and drops. */
    sim->destroy_object = true;
    for (k = num; k < num + 3; k++) {
        for (l = num2; l < num2 + 4; l++) {
            int krc = kill_type_cell(sim, k, l, type);

            if (krc < 0)
                return restore_destroy_object(sim, krc);
        }
    }
    if (!sim->gen) {
        int32_t item = check_3x4_item(type, num3);
        if (item > 0) {
            int irc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, item);
            if (irc < 0)
                return restore_destroy_object(sim, irc);
        }
    }
    sim->destroy_object = false;
    return reframe_rect(sim, num - 1, num2 - 1, num + 4, num2 + 4);
}

/* WorldGen.cs 38650-38714 CheckSunflower validity for sunflowers (27). */
static int check_sunflower(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num = 0;
    int32_t num2 = j;
    int32_t k, l;
    int flag = 0;
    size_t id;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;

    id = tr_tile_id(w, i, j);
    num += (int32_t)w->state[id].frame_x / 18;
    num2 += ((int32_t)w->state[id].frame_y / 18) * -1;
    while (num > 1)
        num -= 2;
    num *= -1;
    num += i;

    if (!in_array(w, num, num2) || !in_array(w, num + 1, num2 + 4))
        return TR_WG_ERR_RANGE;

    for (k = num; k < num + 2; k++) {
        for (l = num2; l < num2 + 4; l++) {
            int32_t num3;

            if (!in_array(w, k, l))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, k, l);
            for (num3 = (int32_t)w->state[id].frame_x / 18; num3 > 1; num3 -= 2) {
            }
            if (!nactive_at(w, id) || (int32_t)w->tile_type[id] != type
                || num3 != k - num
                || (int32_t)w->state[id].frame_y != (l - num2) * 18)
                flag = 1;
        }

        if (!in_array(w, k, num2 + 4))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, k, num2 + 4);
        if (!nactive_at(w, id)) {
            flag = 1;
        } else {
            int32_t anchor_type = (int32_t)w->tile_type[id];
            /* TileObjectData.AnchorValidTiles for 27: 2, 477, 109, 60, 492, 633 */
            if (anchor_type != 2 && anchor_type != 477 && anchor_type != 109
                && anchor_type != 60 && anchor_type != 492
                && anchor_type != 633)
                flag = 1;
        }

        {
            int st = tr_worldgen_solid_tile(sim, k, num2 + 4, 0);

            if (st < 0)
                return st;
            if (st == 0)
                flag = 1;
        }
    }

    if (!flag)
        return TR_WG_OK;

    /* WorldGen.cs 38692-38706: destroy the 2x4 sunflower; Item.NewItem
     * outside worldgen. */
    sim->destroy_object = true;
    for (k = num; k < num + 2; k++) {
        for (l = num2; l < num2 + 4; l++) {
            int rc;

            if (!in_array(w, k, l))
                return restore_destroy_object(sim, TR_WG_ERR_RANGE);
            id = tr_tile_id(w, k, l);
            if ((int32_t)w->tile_type[id] == type && active_at(w, id)) {
                rc = tr_worldgen_kill_tile(sim, k, l);
                if (rc < 0)
                    return restore_destroy_object(sim, rc);
            }
        }
    }
    if (!sim->gen) {
        /* WorldGen.cs 38707: Item.NewItem(i * 16, j * 16, 32, 32, 63). */
        int rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, 63);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    sim->destroy_object = false;
    return TR_WG_OK;
}

/* WorldGen.cs 27519-27635 Check2xX validity for statues (105), clocks (104), etc. */
/* Grandfather clock item by style (Check2xX WorldGen.cs 27633-27707;
 * Player.TileInteractionsMouseOver uses the same styles, Player.cs 27677). */
int32_t tr_clock_item(int32_t num7)
{
    static const int16_t k_clock[] = {
        2809, 3126, 3128, 3127, 3898, 3899, 3900, 3901, 3902, 3940, 3966, 4154,
        4175, 4196, 4217, 4306, 4575, 5157, 5178, 5199
    };
    if (num7 >= 1 && num7 <= 5) return 2237 + num7 - 1;
    if (num7 == 6) return 2560;
    if (num7 == 7) return 2575;
    if (num7 >= 8 && num7 <= 23) return 2591 + num7 - 8;
    if (num7 >= 24 && num7 <= 43) return k_clock[num7 - 24];
    return 359;
}

/* Check2xX drops. WorldGen.cs 27519-27929. 378 (training dummy) also
 * kills its tile entity. */
static int check_2xX_drop(tr_worldgen_sim_t *sim, int32_t num, int32_t j, int32_t num6,
                          int32_t type, int32_t frame_x, int32_t frame_y)
{
    static const int16_t k_statue[][2] = {
        {0, 360}, {1, 52}, {43, 1152}, {44, 1153}, {45, 1154}, {46, 1408},
        {47, 1409}, {48, 1410}, {49, 1462}, {50, 2672}, {76, 4397},
        {77, 4360}, {78, 4342}, {79, 4466}, {80, 5317}, {81, 5318}, {82, 5319}
    };
    static const int16_t k_plain[][2] = {
        {356, 3064}, {663, 5381}, {456, 3748}, {480, 4054}, {509, 4318},
        {657, 5345}, {658, 5347}, {489, 4074}, {320, 2496}, {349, 470},
        {506, 4276}, {545, 4420}, {465, 3815}, {531, 4355}, {592, 4867}
    };
    int32_t item = 0;
    size_t n;

    if (type == 378) {
        /* WorldGen.cs 27918-27921: the dummy item in a 32x48 box, then
         * TETrainingDummy.Kill(num, num6) (TETrainingDummy.cs 119-127). */
        int rc = tr_worldgen_tile_break_item(sim, num * 16, j * 16, 32, 48, 3202);
        if (rc < 0)
            return rc;
        return tr_worldgen_te_kill(sim, num, num6, 5);
    }
    if (type == 104) {
        item = tr_clock_item(frame_x / 36);
    } else if (type == 105) {
        int32_t num9 = frame_x / 36 + (frame_y / 54 % 3) * 55;
        int found = 0;
        for (n = 0; n < sizeof(k_statue) / sizeof(k_statue[0]); n++)
            if (k_statue[n][0] == num9) {
                item = k_statue[n][1];
                found = 1;
            }
        if (!found) {
            if (num9 >= 51 && num9 <= 62) item = 3651 + num9 - 51;
            else if (num9 >= 63 && num9 <= 75) item = 3708 + num9 - 63;
            else item = 438 + num9 - 2;
        }
    } else if (type == 337) {
        item = 2702 + frame_x / 36;
    } else if (type == 207) {
        int32_t num12 = frame_x / 36;
        if (num12 == 0) item = 909;
        else if (num12 == 1) item = 910;
        else if (num12 >= 2 && num12 <= 7) item = 938 + num12;
        else if (num12 == 8) item = 4922;
        else if (num12 == 9) item = 4417;
        else item = num12;
    } else if (type == 410) {
        item = frame_x / 36 + 3536;
    } else if (type == 560) {
        item = frame_x / 36 + 4599;
    } else if (type == 591) {
        item = frame_x / 36 + 4858;
    } else {
        for (n = 0; n < sizeof(k_plain) / sizeof(k_plain[0]); n++)
            if (k_plain[n][0] == type)
                item = k_plain[n][1];
    }
    if (item == 0)
        return TR_WG_OK;
    return tr_worldgen_tile_break_item(sim, num * 16, j * 16, 32, 32, item);
}

/* WorldGen.IsBelowANonHammeredPlatform WorldGen.cs 27931-27941. */
static int below_non_hammered_platform(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;

    if (y < 1 || !in_array(w, x, y - 1))
        return 0;
    id = tr_tile_id(w, x, y - 1);
    return active_at(w, id) && tr_tile_sets_platforms((int32_t)w->tile_type[id])
        && !half_at(w, id) && slope_at(w, id) == 0;
}

/* WorldGen.SolidTileAllowTopSlope WorldGen.cs 52000-52014. Off the array the
 * index throws inside the try: false. */
static int solid_tile_allow_top_slope(const tr_world_t *w, int32_t i, int32_t j)
{
    size_t id;
    int32_t t;
    int32_t sl;

    if (!in_array(w, i, j))
        return 0;
    id = tr_tile_id(w, i, j);
    t = (int32_t)w->tile_type[id];
    sl = slope_at(w, id);
    return active_at(w, id) && (tr_worldgen_tbl_solid(t) || t == 380)
        && (!(sl == 3 || sl == 4) || (tr_tile_sets_platforms(t) && half_at(w, id)))
        && !actuated_at(w, id);
}

static int check_2xX(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num = i;
    int32_t num2;
    int32_t num3;
    int32_t num4 = 3;
    int32_t num5 = 0;
    int32_t num6;
    int32_t frame_x;
    int32_t frame_y0;
    int flag = 0;
    int32_t k;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;

    id = tr_tile_id(w, i, j);
    for (num2 = (int32_t)w->state[id].frame_x; num2 >= 36; num2 -= 36) {
    }
    if (num2 == 18)
        num--;

    if (!in_array(w, num, j))
        return TR_WG_ERR_UNIMPLEMENTED;

    id = tr_tile_id(w, num, j);
    num3 = (int32_t)w->state[id].frame_y / 18;
    if (type == 104)
        num4 = 5;
    if (type == 207)
        num4 = 4;

    while (num3 >= num4) {
        num3 -= num4;
        num5 += num4 * 18;
    }
    num6 = j - num3;
    if (type == 410 && num5 != 0)
        num5 += 2;

    if (!in_array(w, num, num6) || !in_array(w, num + 1, num6 + num4))
        return TR_WG_ERR_UNIMPLEMENTED;

    frame_x = (int32_t)w->state[tr_tile_id(w, num, j)].frame_x;
    frame_y0 = (int32_t)w->state[tr_tile_id(w, num, j)].frame_y;

    for (k = 0; k < num4; k++) {
        size_t id_left = tr_tile_id(w, num, num6 + k);
        size_t id_right = tr_tile_id(w, num + 1, num6 + k);

        if (!active_at(w, id_left) || (int32_t)w->tile_type[id_left] != type
            || (int32_t)w->state[id_left].frame_y != k * 18 + num5
            || (int32_t)w->state[id_left].frame_x != frame_x)
            flag = 1;

        if (!active_at(w, id_right) || (int32_t)w->tile_type[id_right] != type
            || (int32_t)w->state[id_right].frame_y != k * 18 + num5
            || (int32_t)w->state[id_right].frame_x != frame_x + 18)
            flag = 1;
    }

    if (type == 465 || type == 531 || type == 591 || type == 592) {
        /* WorldGen.cs 27584-27610: these hang from the tile above. A planter
         * box (380) or platform reads the type of Framing.GetTileSafely
         * without an active check (an off-array tile is type 0). */
        int flag2 = 0;
        int32_t l;

        for (l = 0; l < 2; l++) {
            int flag3 = 0;
            int32_t above = in_array(w, num + l, num6 - 1)
                ? (int32_t)w->tile_type[tr_tile_id(w, num + l, num6 - 1)] : 0;

            if (type != 531 && above == 380) {
                flag3 = 1;
            } else if (type != 531 && tr_tile_sets_platforms(above)) {
                if (l == 0) {
                    flag2 = below_non_hammered_platform(w, num + l, num6);
                    flag3 = 1;
                } else if (flag2 == below_non_hammered_platform(w, num + l, num6)) {
                    flag3 = 1;
                }
            } else {
                flag3 = solid_tile_allow_top_slope(w, num + l, num6 - 1);
            }
            if (!flag3) {
                flag = 1;
                break;
            }
        }
    } else {
        /* WorldGen.cs 27612-27618. */
        if (!tr_worldgen_solid_tile_allow_bottom_slope(sim, num, num6 + num4))
            flag = 1;
        if (!tr_worldgen_solid_tile_allow_bottom_slope(sim, num + 1, num6 + num4))
            flag = 1;
    }

    if (!flag)
        return TR_WG_OK;
    /* WorldGen.cs 27623-27631. NewItem is a no-op while WorldGen.gen. */
    sim->destroy_object = true;
    for (k = 0; k < num4; k++) {
        if (in_array(w, num, num6 + k)
            && (int32_t)w->tile_type[tr_tile_id(w, num, num6 + k)] == type) {
            rc = tr_worldgen_kill_tile(sim, num, num6 + k);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
        if (in_array(w, num + 1, num6 + k)
            && (int32_t)w->tile_type[tr_tile_id(w, num + 1, num6 + k)] == type) {
            rc = tr_worldgen_kill_tile(sim, num + 1, num6 + k);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    }
    if (!sim->gen) {
        rc = check_2xX_drop(sim, num, j, num6, type, frame_x, frame_y0);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    return restore_destroy_object(sim, TR_WG_OK);
}

/* WorldGen.cs 31293-31350 CheckBanner */
static int check_banner(tr_worldgen_sim_t *sim, int32_t x, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t id_up;
    int32_t num;
    int32_t num2 = 0;
    int32_t frame_x;
    int32_t up_type;
    int32_t up_slope;
    int flag = 0;
    int num3, flag2, flag3;
    int i;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, j))
        return TR_WG_OK;

    id = tr_tile_id(w, x, j);
    num = (int32_t)w->state[id].frame_y / 18;
    while (num >= 3) {
        num -= 3;
        num2++;
    }
    num = j - num;
    frame_x = (int32_t)w->state[id].frame_x;

    if (!in_array(w, x, num - 1) || !in_array(w, x, num + 2))
        return TR_WG_ERR_UNIMPLEMENTED;

    for (i = 0; i < 3; i++) {
        id = tr_tile_id(w, x, num + i);
        if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
            || (int32_t)w->state[id].frame_y != i * 18 + num2 * 18 * 3
            || (int32_t)w->state[id].frame_x != frame_x) {
            flag = 1;
            break;
        }
    }

    id_up = tr_tile_id(w, x, num - 1);
    if (!nactive_at(w, id_up)) {
        flag = 1;
    } else {
        up_type = (int32_t)w->tile_type[id_up];
        up_slope = slope_at(w, id_up);
        num3 = (up_slope == 1 || up_slope == 2) || half_at(w, id_up)
            || tr_worldgen_tbl_solid(up_type);
        flag2 = !tr_worldgen_tbl_solid_top(up_type)
            || (is_platform(up_type) && (half_at(w, id_up) || up_slope == 1 || up_slope == 2));
        flag3 = num3 && flag2 && !(up_slope == 3 || up_slope == 4);
        if (is_platform(up_type) || up_type == 380)
            flag3 = 1;
        if (!flag3)
            flag = 1;
    }

    if (!flag)
        return TR_WG_OK;
    {
        int rc;
        int32_t k;

        /* WorldGen.cs 31341-31388. */
        sim->destroy_object = true;
        for (k = 0; k < 3; k++) {
            if (in_array(w, x, num + k)
                && (int32_t)w->tile_type[tr_tile_id(w, x, num + k)] == type) {
                rc = tr_worldgen_kill_tile(sim, x, num + k);
                if (rc < 0)
                    return restore_destroy_object(sim, rc);
            }
        }
        if (!sim->gen && type == 91) {
            int32_t n4 = frame_x / 18 + num2 * 111;
            int32_t item;
            if (n4 == 310) item = 5352;
            else if (n4 >= 297) item = 4668 + n4;
            else if (n4 >= 295) item = 4392 + n4;
            else if (n4 >= 294) item = 4602;
            else if (n4 >= 288) item = 4253 + n4;
            else if (n4 >= 278) item = 3559 + n4;
            else if (n4 >= 273) item = 3516 + n4;
            else if (n4 >= 272) item = 3780;
            else if (n4 >= 270) item = 3323 + n4;
            else if (n4 >= 207) item = 3183 + n4;
            else if (n4 >= 109) item = 2788 + n4;
            else if (n4 >= 22) item = 1593 + n4;
            else if (n4 >= 10 && n4 <= 15) item = 1441 + n4;
            else if (n4 >= 16 && n4 <= 21) item = 1448 + n4;
            else if (n4 >= 7 && n4 <= 9) item = 838 + n4;
            else if (n4 >= 4 && n4 <= 6) item = 785 + n4;
            else item = 337 + n4;
            rc = tr_worldgen_tile_break_item(sim, x * 16, (num + 1) * 16, 32, 32, item);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
        return restore_destroy_object(sim, TR_WG_OK);
    }
}

/* Pigronata (454) break loot, WorldGen.cs 37883-37960: Main.rand picks
 * the case; coins (72) and party items come out in random stacks. */
static int coin_stacks(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t w, int32_t h,
                       int32_t item, int32_t total, int32_t lo, int32_t hi, uint32_t site)
{
    while (total > 0) {
        int32_t n = tr_rng_next_range(&sim->main_rand, lo, hi, site);
        int rc;
        if (n > total)
            n = total;
        total -= n;
        rc = tr_worldgen_new_item_stack(sim, x, y, w, h, item, n);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

static int pigronata_loot(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    int rc;
    int32_t bx = i * 16 - 10, by = j * 16 - 10;
    switch (tr_rng_next_max(&sim->main_rand, 9, 37884u)) {
    case 2:
    case 3:
    case 4:
        return coin_stacks(sim, i * 16, j * 16, 32, 32, 72,
                           tr_rng_next_range(&sim->main_rand, 10, 31, 37888u), 2, 11, 37890u);
    case 5:
    case 6:
        rc = coin_stacks(sim, bx, by, 52, 52, 72,
                         tr_rng_next_range(&sim->main_rand, 60, 80, 37902u), 3, 16, 37904u);
        if (rc < 0)
            return rc;
        return tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, 1358, 1);
    case 7:
        rc = coin_stacks(sim, bx, by, 52, 52, 72,
                         tr_rng_next_range(&sim->main_rand, 10, 31, 37916u), 2, 9, 37918u);
        if (rc < 0)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 8, 37926u) == 0) {
            rc = tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, 3532, 1);
            if (rc < 0)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 8, 37929u) == 0) {
            rc = tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, 3532, 1);
            if (rc < 0)
                return rc;
        }
        return tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, 73, 1);
    case 8:
        rc = coin_stacks(sim, bx, by, 52, 52, 72, 100, 3, 16, 37938u);
        if (rc < 0)
            return rc;
        rc = coin_stacks(sim, bx, by, 52, 52, 1349,
                         tr_rng_next_range(&sim->main_rand, 30, 91, 37946u), 7, 14, 37948u);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, 1358, 1);
        if (rc < 0)
            return rc;
        return tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, 73, 1);
    default:
        return TR_WG_OK;
    }
}


/* WorldGen.cs 37811-38100 CheckChand */
static int check_chand(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num;
    int32_t num2;
    int32_t num3 = (type == 454) ? 4 : 3;
    int32_t num4 = 0;
    int32_t num5;
    int32_t num6;
    int32_t num7 = 0;
    int32_t num8;
    int32_t k, l;
    int flag = 0;
    size_t id_ceil;
    int32_t ceil_type;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;

    id = tr_tile_id(w, i, j);
    num = (int32_t)w->state[id].frame_x / 18;
    while (num >= num3) {
        num4++;
        num -= num3;
    }
    num5 = i - num;
    num6 = 18 * num3 * num4;
    if (num >= num3)
        num -= num3;
    num = i - num;

    num2 = (int32_t)w->state[id].frame_y / 18;
    while (num2 >= 3) {
        num7++;
        num2 -= 3;
    }
    if (num6 >= 108)
        num7 += 37 * (num6 / 108);
    num8 = 54 * num7;
    if (num6 >= 108)
        num8 -= 54 * (num6 / 108) * 37;
    if (num2 >= 3)
        num2 -= 3;
    num2 = j - num2;

    if (!in_array(w, num, num2 - 1) || !in_array(w, num + num3 - 1, num2 + 2))
        return TR_WG_ERR_UNIMPLEMENTED;

    for (k = num; k < num + num3; k++) {
        for (l = num2; l < num2 + 3; l++) {
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || (int32_t)w->state[id].frame_x != (k - num5) * 18 + num6
                || (int32_t)w->state[id].frame_y != (l - num2) * 18 + num8)
                flag = 1;
        }
    }

    id_ceil = tr_tile_id(w, num + 1, num2 - 1);
    ceil_type = (int32_t)w->tile_type[id_ceil];
    if (!nactive_at(w, id_ceil) || !tr_worldgen_tbl_solid(ceil_type)
        || tr_worldgen_tbl_solid_top(ceil_type))
        flag = 1;

    if (!flag)
        return TR_WG_OK;
    /* WorldGen.cs 37873-38099. In worldgen a 454's Main.rand loot would
     * still draw; no worldgen pass places one, so that stays closed. */
    if (type == 454 && sim->gen)
        return TR_WG_ERR_UNIMPLEMENTED;
    sim->destroy_object = true;
    for (k = num; k < num + num3; k++) {
        for (l = num2; l < num2 + 3; l++) {
            if (!in_array(w, k, l))
                continue;
            id = tr_tile_id(w, k, l);
            if ((int32_t)w->tile_type[id] == type && active_at(w, id)) {
                rc = tr_worldgen_kill_tile(sim, k, l);
                if (rc < 0)
                    return restore_destroy_object(sim, rc);
            }
        }
    }
    if (!sim->gen && type == 454) {
        rc = pigronata_loot(sim, i, j);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    if (!sim->gen && type == 34) {
        /* WorldGen.cs 37963-38095: chandelier item by style num7. The
         * 18-21 arm's 2141 + n is overwritten by the inner switch's
         * default (106), as in the C#. */
        static const int16_t k_chand_22[] = {
            2224, 2525, 2543, 2558, 2573, 2652, 2653, 2654, 2655, 2656, 2657, 2813,
            3177, 3179, 3178, 3894, 3938, 3964, 4152, 4173, 4194, 4215, 4305, 4573,
            5155, 5176, 5197
        };
        static const int16_t k_chand_1[] = { 107, 108, 710, 711, 712, 1812 };
        int32_t item = 106;

        if (num7 >= 1 && num7 <= 6)
            item = k_chand_1[num7 - 1];
        else if (num7 >= 7 && num7 <= 17)
            item = 2055 + num7 - 7;
        else if (num7 >= 22 && num7 <= 48)
            item = k_chand_22[num7 - 22];
        rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, item);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    sim->destroy_object = false;
    for (k = num - 1; k < num + num3 + 1; k++) {
        for (l = num2 - 1; l < num2 + 4; l++) {
            rc = tr_worldgen_tile_frame(sim, k, l, 0);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 27347-27517 Check1xX. */
static int check_1xX(tr_worldgen_sim_t *sim, int32_t x, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t frame_x;
    int32_t num = (type == 92) ? 6 : 3;
    int32_t num2;
    int32_t num3 = 0;
    int32_t num5;
    int flag = 0;
    int32_t i;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, j))
        return TR_WG_OK;

    id = tr_tile_id(w, x, j);
    frame_x = (int32_t)w->state[id].frame_x;
    num2 = (int32_t)w->state[id].frame_y;
    while (num2 >= 18 * num) {
        num2 -= 18 * num;
        num3++;
    }

    num5 = j - num2 / 18;

    if (!in_array(w, x, num5) || !in_array(w, x, num5 + num))
        return TR_WG_ERR_UNIMPLEMENTED;

    for (i = 0; i < num; i++) {
        id = tr_tile_id(w, x, num5 + i);
        if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
            || (int32_t)w->state[id].frame_y != i * 18 + num3 * num * 18
            || (int32_t)w->state[id].frame_x != frame_x) {
            flag = 1;
            break;
        }
    }

    if (!tr_worldgen_solid_tile_allow_bottom_slope(sim, x, num5 + num))
        flag = 1;

    if (!flag)
        return TR_WG_OK;
    /* WorldGen.cs 27390-27516. NewItem is a no-op while WorldGen.gen. */
    sim->destroy_object = true;
    for (i = 0; i < num; i++) {
        if (in_array(w, x, num5 + i)
            && (int32_t)w->tile_type[tr_tile_id(w, x, num5 + i)] == type) {
            rc = tr_worldgen_kill_tile(sim, x, num5 + i);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    }
    if (!sim->gen) {
        /* Item drops. WorldGen.cs 27398-27512 (critters lane). */
        int32_t drop = 0;
        if (type == 92)
            drop = 341;
        if (type == 453)
            return restore_destroy_object(sim, TR_WG_ERR_UNIMPLEMENTED);
        if (type == 93) {
            static const int32_t k_lamp[43] = {
                342, 2082, 2083, 2084, 2085, 2086, 2087, 2088, 2089, 2090,
                2091, 2129, 2130, 2131, 2132, 2133, 2134, 2225, 2533, 2547,
                2563, 2578, 2643, 2644, 2645, 2646, 2647, 2819, 3135, 3137,
                3136, 3892, 3942, 3969, 4156, 4177, 4198, 4219, 4308, 4577,
                5159, 5180, 5201
            };
            drop = (num3 >= 0 && num3 < 43) ? k_lamp[num3] : 0;
        }
        if (type == 92 || type == 93) {
            rc = tr_worldgen_tile_break_item(sim, x * 16, j * 16, 32, 32, drop);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    }
    return restore_destroy_object(sim, TR_WG_OK);
}

static int is_door_anchor_solid(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    if (tr_worldgen_solid_tile(sim, x, y, 0))
        return 1;
    if (in_array(w, x, y)) {
        size_t id = tr_tile_id(w, x, y);
        if (active_at(w, id) && (int32_t)w->tile_type[id] == 226)
            return 1;
    }
    return 0;
}

/* WorldGen.cs 64754-64800 CheckDoorClosed */
static int check_door_closed(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num;
    int32_t frame_y;
    int flag = 0;
    int32_t k;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;

    id = tr_tile_id(w, i, j);
    frame_y = (int32_t)w->state[id].frame_y;
    num = j - (frame_y % 54) / 18;

    if (!in_array(w, i, num - 1) || !in_array(w, i, num + 3))
        return TR_WG_ERR_UNIMPLEMENTED;

    if (!is_door_anchor_solid(sim, i, num - 1))
        flag = 1;
    if (!is_door_anchor_solid(sim, i, num + 3))
        flag = 1;

    for (k = num; k <= num + 2; k++) {
        id = tr_tile_id(w, i, k);
        if (!active_at(w, id) || (int32_t)w->tile_type[id] != type)
            flag = 1;
    }

    if (!flag)
        return TR_WG_OK;
    /* WorldGen.cs 64808-64818. KillTile with drops outside worldgen, then
     * DropDoorItem (style frameY/54 + frameX/54*36 of the framed tile). */
    {
        size_t cid = tr_tile_id(w, i, j);
        int32_t style = (int32_t)w->state[cid].frame_y / 54
            + (int32_t)w->state[cid].frame_x / 54 * 36;
        sim->destroy_object = true;
        rc = tr_worldgen_kill_tile(sim, i, num);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
        rc = tr_worldgen_kill_tile(sim, i, num + 1);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
        rc = tr_worldgen_kill_tile(sim, i, num + 2);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
        if (!sim->gen) {
            rc = tr_worldgen_drop_door_item(sim, i, j, style);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    }
    return restore_destroy_object(sim, TR_WG_OK);
}

/* WorldGen.cs 64676-64752 CheckDoorOpen */
static int check_door_open(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num = 0;
    int32_t num2 = i;
    int32_t num3;
    int32_t frame_x;
    int32_t frame_y;
    int32_t num5;
    int flag = 0;
    int32_t k, l;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;

    id = tr_tile_id(w, i, j);
    frame_x = (int32_t)w->state[id].frame_x;
    frame_y = (int32_t)w->state[id].frame_y;
    num3 = j - (frame_y % 54) / 18;

    switch (frame_x % 72) {
    case 0:
        num2 = i;
        num = 1;
        break;
    case 18:
        num2 = i - 1;
        num = 1;
        break;
    case 36:
        num2 = i + 1;
        num = -1;
        break;
    case 54:
        num2 = i;
        num = -1;
        break;
    default:
        return TR_WG_ERR_UNIMPLEMENTED;
    }

    if (!in_array(w, num2, num3 - 1) || !in_array(w, num2, num3 + 3))
        return TR_WG_ERR_UNIMPLEMENTED;

    if (!tr_worldgen_solid_tile(sim, num2, num3 - 1, 0)
        || !tr_worldgen_solid_tile(sim, num2, num3 + 3, 0))
        flag = 1;

    num5 = num2;
    if (num == -1)
        num5 = num2 - 1;

    for (k = num5; k < num5 + 2; k++) {
        for (l = num3; l < num3 + 3; l++) {
            if (!in_array(w, k, l)) {
                flag = 1;
                break;
            }
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != 11)
                flag = 1;
        }
    }

    if (!flag)
        return TR_WG_OK;
    {
        int rc;

        /* WorldGen.cs 64721-64751. DropDoorItem is NewItem, no-op while gen. */
        sim->destroy_object = true;
        for (k = num5; k < num5 + 2; k++) {
            for (l = num3; l < num3 + 3; l++) {
                rc = tr_worldgen_kill_tile(sim, k, l);
                if (rc < 0)
                    return restore_destroy_object(sim, rc);
            }
        }
        return restore_destroy_object(sim, TR_WG_OK);
    }
}

/* WorldGen.GetItemDrop_Chair WorldGen.cs 29027. */
static int32_t chair_item(int32_t style)
{
    static const int16_t k[] = {
        34, 358, 628, 629, 630, 806, 807, 808, 809, 810, 826, 915, 1143, 1396,
        1399, 1402, 1459, 1509, 1703, 1704, 1705, 1706, 1707, 1708, 1792, 1814,
        1925, 2228, 2288, 2524, 2557, 2572, 2812, 3174, 3176, 3175, 3889, 3937,
        3963, 4151, 4172, 4193, 4214, 4304, 4572, 5154, 5175, 5196
    };
    if (style >= 0 && style < (int32_t)(sizeof(k) / sizeof(k[0])))
        return k[style];
    return 34;
}

int32_t tr_worldgen_get_item_drop_chair(int32_t style)
{
    return chair_item(style);
}

/* WorldGen.GetItemDrop_Toilet WorldGen.cs 29124. */
static int32_t toilet_item(int32_t style)
{
    static const int16_t k[] = {
        4141, 4165, 4186, 4207, 4228, 4316, 4586, 4731, 5168, 5189, 5210
    };
    if (style >= 32 && style <= 42)
        return k[style - 32];
    return 4096 + style;
}

/* WorldGen.Check1x2 WorldGen.cs 29169-29332: chairs, saplings, toilets and
 * other 1x2s. Saplings restyle to their ground (genRand.Next(3)). */
static int check_1x2(tr_worldgen_sim_t *sim, int32_t x, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t id_low;
    size_t id_bot;
    int32_t num = j;
    int32_t num2;
    int32_t num3 = 0;
    int32_t num4;
    int32_t bot_type;
    int32_t item = 0;
    int flag = 1;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, j))
        return TR_WG_OK;

    id = tr_tile_id(w, x, num);
    num2 = (int32_t)w->state[id].frame_y;
    while (num2 >= 40) {
        num2 -= 40;
        num3++;
    }
    if (num2 == 18)
        num--;

    if (!in_array(w, x, num) || !in_array(w, x, num + 1) || !in_array(w, x, num + 2))
        return TR_WG_CS_EXCEPTION;

    id = tr_tile_id(w, x, num);
    id_low = tr_tile_id(w, x, num + 1);
    num4 = w->state[id].frame_x / 18;
    if (w->state[id].frame_x == -1)
        num4 = w->state[id_low].frame_x / 18;
    if ((int32_t)w->state[id].frame_y == 40 * num3
        && (int32_t)w->state[id_low].frame_y == 40 * num3 + 18
        && (int32_t)w->tile_type[id] == type
        && (int32_t)w->tile_type[id_low] == type)
        flag = 0;

    id_bot = tr_tile_id(w, x, num + 2);
    bot_type = (int32_t)w->tile_type[id_bot];
    if (!tr_worldgen_solid_tile_allow_bottom_slope(sim, x, num + 2)
        && !is_platform(bot_type))
        flag = 1;

    if (tr_tile_sets_tree_sapling((int32_t)w->tile_type[id])) {
        /* WorldGen.cs 29197-29268. SaplingGrowthType is vanilla false. */
        int32_t original = (int32_t)w->tile_type[id];
        int32_t num5 = w->state[id].frame_x / 54;
        int32_t num6 = -1;
        switch (bot_type) {
        case 2: case 477: num6 = 0; break;
        case 147: num6 = 1; break;
        case 60: num6 = 2; break;
        case 23: case 661: num6 = 3; break;
        case 199: case 662: num6 = 4; break;
        case 109: case 492: num6 = 5; break;
        case 53: num6 = 6; break;
        case 116: num6 = 7; break;
        case 234: num6 = 8; break;
        case 112: num6 = 9; break;
        case 633: num6 = 10; break;
        default: flag = 1; break;
        }
        if (!flag && (original != 20 || num5 != num6)) {
            int32_t num7 = 54 * num6;
            w->tile_type[id] = 20;
            w->tile_type[id_low] = 20;
            num7 += tr_rng_next_max(&sim->gen_rand, 3, 29262u) * 18;
            w->state[id].frame_x = (int16_t)num7;
            w->state[id_low].frame_x = (int16_t)num7;
        }
    }

    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    if ((int32_t)w->tile_type[id] == type) {
        rc = tr_worldgen_kill_tile(sim, x, num);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    if ((int32_t)w->tile_type[id_low] == type) {
        rc = tr_worldgen_kill_tile(sim, x, num + 1);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    /* WorldGen.cs 29285-29329 drops. */
    if (type == 216)
        item = 970 + num3;
    if (type == 338)
        item = 2738;
    if (type == 390) {
        rc = tr_worldgen_tile_break_item(sim, x * 16, num * 16, 16, 32, 3253);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    if (type == 493 && num4 >= 0 && num4 <= 5)
        item = 4083 + num4;
    if (type == 15)
        item = chair_item(num3);
    if (type == 497)
        item = toilet_item(num3);
    if (type == 134)
        item = num3 == 1 ? 1220 : 525;
    if (item > 0) {
        rc = tr_worldgen_tile_break_item(sim, x * 16, num * 16, 32, 32, item);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    return restore_destroy_object(sim, TR_WG_OK);
}

/* WorldGen.cs 31784-31829 Check1x2Top validity for hanging 1x2 objects
 * (lanterns 42, 270, 271, 572, 581, 660 hang from platforms or 380 too).
 * A valid object is a no-op. The destroy branch at 31833 (KillTile of both
 * cells plus the item drop) is not ported: fail closed. */
static int check_1x2_top(tr_worldgen_sim_t *sim, int32_t x, int32_t j,
                         int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t id_low;
    size_t id_up;
    int32_t num = j;
    int32_t num2;
    int32_t num3 = 0;
    int32_t up_type;
    int flag = 1;
    int flag2 = 0;
    int flag3;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, j))
        return TR_WG_OK;
    num2 = (int32_t)w->state[tr_tile_id(w, x, j)].frame_y / 18;
    while (num2 >= 2) {
        num2 -= 2;
        num3++;
    }
    num -= num2;
    num2 = num3 * 36;
    if (!in_array(w, x, num - 1) || !in_array(w, x, num + 1))
        return TR_WG_ERR_UNIMPLEMENTED;
    id = tr_tile_id(w, x, num);
    id_low = tr_tile_id(w, x, num + 1);
    id_up = tr_tile_id(w, x, num - 1);
    if ((int32_t)w->state[id].frame_y == num2
        && (int32_t)w->state[id_low].frame_y == num2 + 18
        && (int32_t)w->tile_type[id] == type
        && (int32_t)w->tile_type[id_low] == type)
        flag = 0;
    switch (type) {
    case 42:
    case 270:
    case 271:
    case 572:
    case 581:
    case 660:
        flag2 = 1;
        break;
    default:
        break;
    }
    up_type = (int32_t)w->tile_type[id_up];
    flag3 = active_at(w, id_up) && (is_platform(up_type) || up_type == 380);
    if ((!flag2 || !flag3)
        && (!nactive_at(w, id_up) || !tr_worldgen_tbl_solid(up_type)
            || tr_worldgen_tbl_solid_top(up_type)))
        flag = 1;
    if (!flag)
        return TR_WG_OK;
    /* WorldGen.cs 31834-32001. NewItem is a no-op while WorldGen.gen. */
    sim->destroy_object = true;
    if ((int32_t)w->tile_type[id] == type) {
        rc = tr_worldgen_kill_tile(sim, x, num);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    if ((int32_t)w->tile_type[id_low] == type) {
        rc = tr_worldgen_kill_tile(sim, x, num + 1);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    if (!sim->gen) {
        /* WorldGen.cs 31843-31998 drops: lanterns and 270/271/572/581/660. */
        static const int16_t k_lantern[] = {
            2226, 2530, 2546, 2564, 2579, 2641, 2642, 2820, 3138, 3140, 3139,
            3891, 3943, 3970, 4157, 4178, 4199, 4220, 4309, 4578, 5160, 5181,
            5202
        };
        int32_t item = 0;
        if (type == 42) {
            if (num3 == 0) item = 136;
            else if (num3 == 7) item = 1431;
            else if (num3 == 8) item = 1808;
            else if (num3 == 9) item = 1859;
            else if (num3 < 10) item = 1389 + num3;
            else if (num3 >= 10 && num3 <= 21) item = 2032 + num3 - 10;
            else if (num3 >= 22 && num3 <= 25) item = 2145 + num3 - 22;
            else if (num3 >= 26 && num3 <= 48) item = k_lantern[num3 - 26];
        }
        if (type == 270) item = 1993;
        if (type == 271) item = 2005;
        if (type == 581) item = 4848;
        if (type == 660) item = 5351;
        if (type == 572) item = 4695 + num3;
        if (item != 0) {
            rc = tr_worldgen_tile_break_item(sim, x * 16, num * 16, 32, 32, item);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    }
    return restore_destroy_object(sim, TR_WG_OK);
}

/* WorldGen.cs 40945-40974 CheckPot. */
static int check_pot(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int flag = 0;
    int32_t num = 0;
    int32_t num2 = j;
    int32_t num3;
    int32_t num4 = 0;
    int32_t k, l;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    for (num += (int32_t)w->state[id].frame_x / 18; num > 1; num -= 2) {
    }
    num *= -1;
    num += i;
    num3 = (int32_t)w->state[id].frame_y / 18;
    while (num3 > 1) {
        num3 -= 2;
        num4++;
    }
    num2 -= num3;
    for (k = num; k < num + 2; k++) {
        for (l = num2; l < num2 + 2; l++) {
            int32_t num5;
            if (!in_array(w, k, l))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, k, l);
            for (num5 = (int32_t)w->state[id].frame_x / 18; num5 > 1; num5 -= 2) {
            }
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || num5 != k - num
                || (int32_t)w->state[id].frame_y != (l - num2) * 18 + num4 * 36)
                flag = 1;
        }
        if (!tr_worldgen_solid_tile2(sim, k, num2 + 2))
            flag = 1;
    }
    if (!flag)
        return TR_WG_OK;
    if (!sim->gen) {
        /* Outside worldgen: full KillTile on each cell, real Gore.NewGore
         * and SpawnThingsFromPot. WorldGen.cs 40988-41076 (critters lane). */
        int prc;
        sim->destroy_object = true;
        for (k = num; k < num + 2; k++) {
            for (l = num2; l < num2 + 2; l++) {
                size_t id_kl;
                if (!in_array(w, k, l)) {
                    sim->destroy_object = false;
                    return TR_WG_CS_EXCEPTION;
                }
                id_kl = tr_tile_id(w, k, l);
                if ((int32_t)w->tile_type[id_kl] == type && active_at(w, id_kl)) {
                    prc = tr_worldgen_kill_tile(sim, k, l);
                    if (prc < 0) {
                        sim->destroy_object = false;
                        return prc;
                    }
                }
            }
        }
        prc = tr_worldgen_pot_break(sim, i, j, num, num2, num4, type);
        sim->destroy_object = false;
        return prc;
    }
    sim->destroy_object = true;
    for (k = num; k < num + 2; k++) {
        for (l = num2; l < num2 + 2; l++) {
            size_t id_kl;
            if (!in_array(w, k, l)) {
                sim->destroy_object = false;
                return TR_WG_CS_EXCEPTION;
            }
            id_kl = tr_tile_id(w, k, l);
            if ((int32_t)w->tile_type[id_kl] == type && active_at(w, id_kl)) {
                int rc = tr_worldgen_kill_tile(sim, k, l);
                if (rc < 0) {
                    sim->destroy_object = false;
                    return rc;
                }
            }
        }
    }
    /* WorldGen.cs 41050-41062 Gore.NewGore type draws; NewGore itself
     * returns immediately under WorldGen.gen. SpawnThingsFromPot no-ops. */
    if (num4 >= 25 && num4 <= 27) {
        (void)tr_rng_next_range(&sim->gen_rand, 217, 220, SITE_CP_POT_GORE);
        (void)tr_rng_next_range(&sim->gen_rand, 217, 220, SITE_CP_POT_GORE);
    } else if (num4 >= 28 && num4 <= 30) {
        (void)tr_rng_next_range(&sim->gen_rand, 315, 317, SITE_CP_POT_GORE);
        (void)tr_rng_next_range(&sim->gen_rand, 315, 317, SITE_CP_POT_GORE);
    } else if (num4 >= 31 && num4 <= 33) {
        int32_t pot_rolls = tr_rng_next_range(&sim->gen_rand, 2, 5,
                                             SITE_CP_POT_GORE);
        int32_t pot_iter;

        for (pot_iter = 0; pot_iter < pot_rolls; pot_iter++)
            (void)tr_rng_next_max(&sim->gen_rand, 6, SITE_CP_POT_GORE);
    }
    sim->destroy_object = false;
    return TR_WG_OK;
}


/* WorldGen.cs 38102-38270 Check3x3. Floor-anchored types only; hanging
 * 3x3 is not this owner. Item drops are skipped (dedicated-server
 * worldgen). Destroy then TileFrames the 5x5 neighborhood. */
static int check_3x3(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num;
    int32_t num2;
    int32_t num3 = 0;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t k;
    int32_t l;
    int flag = 0;
    int allow;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    /* WorldGen.cs 38144: Check3x3's floor list is Place3x3's plus
     * 455, 499, 406, 412, 452 and 491. The ceiling arm stays fail-closed. */
    if (!place_3x3_floor_type(type) && type != 455 && type != 499 && type != 406
        && type != 412 && type != 452 && type != 491)
        return TR_WG_ERR_UNIMPLEMENTED;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    num = (int32_t)w->state[tr_tile_id(w, i, j)].frame_x / 18;
    while (num >= 3) {
        num3++;
        num -= 3;
    }
    num4 = i - num;
    num5 = 54 * num3;
    num6 = (int32_t)w->state[tr_tile_id(w, i, j)].frame_y / 54;
    num7 = ((int32_t)w->state[tr_tile_id(w, i, j)].frame_y % 54) / 18;
    if (num >= 3)
        num -= 3;
    num = i - num;
    num2 = j - num7;
    for (k = num; k < num + 3; k++) {
        for (l = num2; l < num2 + 3; l++) {
            size_t id;

            if (!in_array(w, k, l))
                return TR_WG_OK;
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || w->state[id].frame_x != (int16_t)((k - num4) * 18 + num5)
                || w->state[id].frame_y
                    != (int16_t)((l - num2) * 18 + num6 * 54))
                flag = 1;
        }
    }
    for (k = num; k < num + 3; k++) {
        allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num2 + 3);
        if (allow < 0)
            return allow;
        if (!allow) {
            flag = 1;
            break;
        }
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num; k < num + 3; k++) {
        for (l = num2; l < num2 + 3; l++) {
            if (!in_array(w, k, l)) {
                sim->destroy_object = false;
                return TR_WG_CS_EXCEPTION;
            }
            if ((int32_t)w->tile_type[tr_tile_id(w, k, l)] == type
                && active_at(w, tr_tile_id(w, k, l))) {
                rc = tr_worldgen_kill_tile(sim, k, l);
                if (rc < 0) {
                    sim->destroy_object = false;
                    return rc;
                }
            }
        }
    }
    if (!sim->gen) {
        /* WorldGen.cs 38162-38243 drops. 231 (larva) spawns the Queen Bee. */
        static const int16_t k_drop[][2] = {
            {106, 363}, {243, 1430}, {212, 951}, {219, 997}, {642, 5296},
            {220, 998}, {228, 1120}, {247, 1551}, {283, 2172}, {307, 2203},
            {308, 2204}, {406, 3365}, {452, 3742}, {354, 2999}, {355, 3000},
            {499, 4142}, {412, 3549}, {455, 3747}, {491, 4076}
        };
        int32_t item = 0;
        size_t n;
        if (type == 231) {
            sim->destroy_object = false;
            return TR_WG_ERR_UNIMPLEMENTED; /* larva gore + SpawnOnPlayer 222, 38214 */
        }
        if (type >= 300 && type <= 306)
            item = 2192 + type - 300;
        for (n = 0; n < sizeof(k_drop) / sizeof(k_drop[0]); n++)
            if (k_drop[n][0] == type)
                item = k_drop[n][1];
        if (item > 0) {
            rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, item);
            if (rc < 0) {
                sim->destroy_object = false;
                return rc;
            }
        }
    }
    sim->destroy_object = false;
    for (k = num - 1; k < num + 4; k++) {
        for (l = num2 - 1; l < num2 + 4; l++) {
            rc = tr_worldgen_tile_frame(sim, k, l, 0);
            if (rc < 0 || rc == TR_WG_CS_EXCEPTION)
                return rc;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 61291-61298 TileFrame of WaterDrip 373 / LavaDrip 374 /
 * HoneyDrip 375, plus 461 via the 60399 goto. Null ceiling KillTile, not
 * exception. Live Main.tileSolid, not the snapshot table. */
static int check_drip(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t up;
    int32_t t;
    int32_t sl;
    int st;
    int rc;

    if (!in_array(w, i, j))
        return TR_WG_OK;
    if (!in_array(w, i, j - 1))
        return tr_worldgen_kill_tile(sim, i, j);
    up = tr_tile_id(w, i, j - 1);
    t = (int32_t)w->tile_type[up];
    sl = slope_at(w, up);
    st = tr_worldgen_tile_solid(sim, t);
    if (st < 0)
        return TR_WG_CS_EXCEPTION;
    if (!active_at(w, up) || sl == 3 || sl == 4 || !st
        || tr_worldgen_tbl_solid_top(t)) {
        rc = tr_worldgen_kill_tile(sim, i, j);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 32061-32142 CheckPile. */
static int check_pile(tr_worldgen_sim_t *sim, int32_t i, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int32_t num;
    int allow;
    int32_t below;

    if (!in_array(w, i, y) || !in_array(w, i + 1, y)
        || !in_array(w, i, y + 1) || !in_array(w, i + 1, y + 1))
        return TR_WG_OK;
    id = tr_tile_id(w, i, y);
    type = (int32_t)w->tile_type[id];
    if (w->state[id].frame_y == 18 || type == 649)
        return check_2x1(sim, i, y, type);
    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, i, y + 1);
    if (allow < 0)
        return allow;
    if (!allow)
        return tr_worldgen_kill_tile(sim, i, y);
    if (type != 185)
        return TR_WG_OK;
    num = (int32_t)w->state[id].frame_x / 18;
    if (!active_at(w, tr_tile_id(w, i, y + 1)))
        return TR_WG_OK;
    below = (int32_t)w->tile_type[tr_tile_id(w, i, y + 1)];
    switch (num) {
    case 36:
    case 37:
    case 38:
    case 39:
    case 40:
    case 41:
    case 42:
    case 43:
    case 44:
    case 45:
    case 46:
    case 47:
        if (!tr_tile_sets_snow(below) && !tr_tile_sets_conversion_ice(below)
            && below != 162 && below != 224)
            return tr_worldgen_kill_tile(sim, i, y);
        break;
    case 54:
    case 55:
    case 56:
    case 57:
    case 58:
    case 59:
    case 73:
    case 74:
    case 75:
    case 76:
        if (!tr_tile_sets_conversion_sand(below)
            && !tr_tile_sets_conversion_hardened_sand(below)
            && !tr_tile_sets_conversion_sandstone(below))
            return tr_worldgen_kill_tile(sim, i, y);
        break;
    default:
        break;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 60425-60443: Main.tileSolid[type] && !Main.tileSolidTop[type]. */
static int is_tile_solid_not_top(const tr_worldgen_sim_t *sim, int32_t type)
{
    int s;

    s = tr_worldgen_tile_solid(sim, type);
    if (s < 0)
        s = tr_worldgen_tbl_solid(type);
    if (!s)
        return 0;
    if (sim->tile_solid_top != NULL && type >= 0 && type < sim->tile_solid_top_len)
        return !sim->tile_solid_top[type];
    return !tr_worldgen_tbl_solid_top(type);
}

/* WorldGen.cs 38709-38725 CheckDye */
static int check_dye(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t style;
    int solid;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    style = (int32_t)w->state[id].frame_x / 34;
    switch (style) {
    case 7:
        solid = tr_worldgen_solid_tile(sim, x, y - 1, 0);
        if (solid < 0)
            return solid;
        if (!solid)
            return tr_worldgen_kill_tile(sim, x, y);
        break;
    case 6:
        if (!in_array(w, x, y + 1))
            return tr_worldgen_kill_tile(sim, x, y);
        {
            size_t down = tr_tile_id(w, x, y + 1);
            if (!nactive_at(w, down) || w->tile_type[down] != 80u)
                return tr_worldgen_kill_tile(sim, x, y);
        }
        break;
    default:
        solid = tr_worldgen_solid_tile(sim, x, y + 1, 0);
        if (solid < 0)
            return solid;
        if (!solid)
            return tr_worldgen_kill_tile(sim, x, y);
        break;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 59641-59747 PlantCheck */
static int plant_check(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    int32_t mx = max_x(sim);
    int32_t my = max_y(sim);
    int32_t i, j;
    int32_t num = -1;
    int32_t num2;
    size_t id;
    int flag;

    x = clamp_i32(x, 1, mx - 2);
    y = clamp_i32(y, 1, my - 2);
    for (i = x - 1; i <= x + 1; i++) {
        for (j = y - 1; j <= y + 1; j++) {
            if (!in_array(w, i, j))
                return TR_WG_OK;
        }
    }

    id = tr_tile_id(w, x, y);
    num2 = (int32_t)w->tile_type[id];
    if (y + 1 >= my)
        num = num2;

    if (y + 1 < my && in_array(w, x, y + 1)) {
        size_t down = tr_tile_id(w, x, y + 1);

        if (nactive_at(w, down) && !half_at(w, down) && slope_at(w, down) == 0)
            num = (int32_t)w->tile_type[down];
    }

    /* WorldGen.cs 59687: return when each plant type sits on a listed
     * soil. Type 61 over jungle grass 60 is valid, so a bloom at
     * frameX 144 is left untouched. The case-60 while (frameX > 126)
     * only runs for a plant that is being converted onto 60. */
    if ((num2 != 3 || num == 2 || num == 477 || num == 78 || num == 380
         || num == 579)
        && (num2 != 73 || num == 2 || num == 477 || num == 78 || num == 380
            || num == 579)
        && (num2 != 24 || num == 23 || num == 661)
        && (num2 != 61 || num == 60)
        && (num2 != 74 || num == 60)
        && (num2 != 71 || num == 70)
        && (num2 != 110 || num == 109 || num == 492)
        && (num2 != 113 || num == 109 || num == 492)
        && (num2 != 201 || num == 199 || num == 662)
        && (num2 != 637 || num == 633))
        return TR_WG_OK;

    flag = 0;
    if (num2 == 3 || num2 == 110 || num2 == 24)
        flag = (w->state[id].frame_x == 144);
    if (num2 == 201)
        flag = (w->state[id].frame_x == 270);

    if ((num2 == 3 || num2 == 73) && num != 2 && num != 477
        && w->state[id].frame_x >= 162)
        w->state[id].frame_x = 126;
    if (num2 == 74 && num != 60 && w->state[id].frame_x >= 162)
        w->state[id].frame_x = 126;

    switch (num) {
    case 23:
    case 661:
        num2 = 24;
        if (w->state[id].frame_x >= 162)
            w->state[id].frame_x = 126;
        break;
    case 2:
    case 477:
        num2 = (num2 != 113) ? 3 : 73;
        break;
    case 109:
    case 492:
        num2 = (num2 != 73) ? 110 : 113;
        break;
    case 199:
    case 662:
        num2 = 201;
        break;
    case 60:
        num2 = 61;
        while (w->state[id].frame_x > 126)
            w->state[id].frame_x = (int16_t)(w->state[id].frame_x - 126);
        break;
    case 70:
        num2 = 71;
        while (w->state[id].frame_x > 72)
            w->state[id].frame_x = (int16_t)(w->state[id].frame_x - 72);
        break;
    default:
        break;
    }

    if (num2 != (int32_t)w->tile_type[id]) {
        w->tile_type[id] = (uint16_t)num2;
        if (flag) {
            w->state[id].frame_x = 144;
            if (num2 == 201)
                w->state[id].frame_x = 270;
        }
        return TR_WG_OK;
    }
    /* KillTile with drops outside worldgen (WorldGen.cs 59745). */
    return tr_worldgen_kill_tile(sim, x, y);
}

/* WorldGen.cs 33200-33326 CheckJunglePlant. */
static int check_jungle_plant(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                              int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t fx;
    int32_t fy;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    fx = (int32_t)w->state[id].frame_x;
    fy = (int32_t)w->state[id].frame_y;

    /* WorldGen.cs 33205: frameY >= 36 || type == 236 || type == 238 -> 2x2. */
    if (fy >= 36 || type == 236 || type == 238) {
        int flag = 0;
        int32_t num = fx / 18;
        int32_t num2 = 0;
        int32_t num3 = 36;
        int32_t num4;
        int32_t num5;
        int32_t k;
        int32_t l;

        while (num > 1) {
            num -= 2;
            num2++;
        }
        num = i - num;
        if (type == 236 || type == 238)
            num3 = 0;
        num4 = fy / 18;
        while (num4 > 1)
            num4 -= 2;
        num4 = j - num4;
        num5 = num2 * 36;
        for (k = num; k < num + 2; k++) {
            for (l = num4; l < num4 + 2; l++) {
                size_t tid;
                int32_t want_x;
                int32_t want_y;

                if (!in_array(w, k, l)) {
                    flag = 1;
                    break;
                }
                tid = tr_tile_id(w, k, l);
                want_x = (k - num) * 18 + num5;
                want_y = (l - num4) * 18 + num3;
                if (!active_at(w, tid) || (int32_t)w->tile_type[tid] != type
                    || w->state[tid].frame_x != (int16_t)want_x
                    || w->state[tid].frame_y != (int16_t)want_y)
                    flag = 1;
            }
            if (flag)
                break;
            {
                int solid;

                solid = tr_worldgen_solid_tile(sim, k, num4 + 2, 0);
                if (solid < 0)
                    return solid;
                if (!in_array(w, k, num4 + 2))
                    flag = 1;
                else {
                    size_t below = tr_tile_id(w, k, num4 + 2);

                    if (!solid
                        || w->tile_type[below] != (uint16_t)TR_TILE_JUNGLE_GRASS)
                        flag = 1;
                }
            }
        }

        if (!flag)
            return TR_WG_OK;

        /* WorldGen.cs 33244-33264: type 238 NPC.SpawnOnPlayer, type 236
         * Item.NewItem. Worldgen gen=true stays fail-closed (pass 89 only
         * places type 233). Tick KillTile uses the spawn hook. */
        if (type == 238) {
            if (sim->gen)
                return TR_WG_ERR_UNIMPLEMENTED;
            rc = tr_worldgen_plantera_bulb_spawn(sim, i, j);
            if (rc < 0)
                return rc;
        } else if (type == 236) {
            return TR_WG_ERR_UNIMPLEMENTED;
        }

        sim->destroy_object = true;
        for (k = num; k < num + 2; k++) {
            for (l = num4; l < num4 + 2; l++) {
                size_t tid;

                if (!in_array(w, k, l))
                    continue;
                tid = tr_tile_id(w, k, l);
                if (w->tile_type[tid] == (uint16_t)type && active_at(w, tid)) {
                    rc = tr_worldgen_kill_tile(sim, k, l);
                    if (rc < 0)
                        return restore_destroy_object(sim, rc);
                }
            }
        }
        sim->destroy_object = false;
        return TR_WG_OK;
    }

    {
        int flag2 = 0;
        int32_t num11 = j + fy / 18 * -1;
        int32_t num12 = fx / 18;
        int32_t num13 = 0;
        int32_t num14;
        int32_t num15;
        int32_t num16;

        while (num12 > 2) {
            num12 -= 3;
            num13++;
        }
        num12 = i - num12;
        num14 = num13 * 54;
        for (num15 = num12; num15 < num12 + 3; num15++) {
            for (num16 = num11; num16 < num11 + 2; num16++) {
                size_t tid;
                int32_t want_x;
                int32_t want_y;

                if (!in_array(w, num15, num16)) {
                    flag2 = 1;
                    break;
                }
                tid = tr_tile_id(w, num15, num16);
                want_x = (num15 - num12) * 18 + num14;
                want_y = (num16 - num11) * 18;
                if (!active_at(w, tid) || (int32_t)w->tile_type[tid] != type
                    || w->state[tid].frame_x != (int16_t)want_x
                    || w->state[tid].frame_y != (int16_t)want_y)
                    flag2 = 1;
            }
            if (flag2)
                break;
            {
                int solid;

                solid = tr_worldgen_solid_tile(sim, num15, num11 + 2, 0);
                if (solid < 0)
                    return solid;
                if (!in_array(w, num15, num11 + 2))
                    flag2 = 1;
                else {
                    size_t below = tr_tile_id(w, num15, num11 + 2);

                    if (!solid
                        || w->tile_type[below] != (uint16_t)TR_TILE_JUNGLE_GRASS)
                        flag2 = 1;
                }
            }
        }

        if (!flag2)
            return TR_WG_OK;

        sim->destroy_object = true;
        /* WorldGen.cs 33315-33322: y loop is num11 + 3, not + 2. */
        for (num15 = num12; num15 < num12 + 3; num15++) {
            for (num16 = num11; num16 < num11 + 3; num16++) {
                size_t tid;

                if (!in_array(w, num15, num16))
                    continue;
                tid = tr_tile_id(w, num15, num16);
                if (w->tile_type[tid] == (uint16_t)type && active_at(w, tid)) {
                    rc = tr_worldgen_kill_tile(sim, num15, num16);
                    if (rc < 0)
                        return restore_destroy_object(sim, rc);
                }
            }
        }
        sim->destroy_object = false;
        return TR_WG_OK;
    }
}

static int top_slope_at(const tr_world_t *w, size_t id)
{
    int32_t b;

    b = slope_at(w, id);
    return b == 1 || b == 2;
}

static tr_tile_color_cache_t block_paint(const tr_world_t *w, size_t id)
{
    tr_tile_color_cache_t c;

    c.color = (uint8_t)((w->state[id].bits & TR_STATE_TILE_COLOR_MASK)
                        >> TR_STATE_TILE_COLOR_SHIFT);
    c.fullbright = (w->visibility[id] & TR_VIS_TILE_FULLBRIGHT) != 0;
    c.invisible = (w->visibility[id] & TR_VIS_TILE_INVISIBLE) != 0;
    return c;
}

/* Tile.CopyPaintAndCoating. WorldGen.cs / Tile.cs 739-744. */
static void copy_paint_and_coating(tr_world_t *w, size_t dst, size_t src)
{
    tr_worldgen_use_block_colors(w, dst, block_paint(w, src));
}

static int runtime_tile_solid_top(const tr_worldgen_sim_t *sim, int32_t type)
{
    if (sim->tile_solid_top != NULL && type >= 0
        && type < sim->tile_solid_top_len)
        return sim->tile_solid_top[type] != 0;
    return tr_worldgen_tbl_solid_top(type);
}

static int cattail_walk_open(const tr_worldgen_sim_t *sim, size_t id)
{
    const tr_world_t *w = sim->world;
    int32_t t;

    if (!active_at(w, id))
        return 1;
    t = (int32_t)w->tile_type[id];
    if (!runtime_tile_solid(sim, t))
        return 1;
    if (runtime_tile_solid_top(sim, t))
        return 1;
    return 0;
}

static void write_cattail_cell(tr_world_t *w, int32_t x, int32_t y, int16_t fx,
                               int16_t fy, size_t paint_src)
{
    size_t id;

    id = tr_tile_id(w, x, y);
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = (uint16_t)TR_TILE_CATTAIL;
    w->state[id].frame_x = fx;
    w->state[id].frame_y = fy;
    set_half(w, id, 0);
    set_slope(w, id, 0);
    copy_paint_and_coating(w, id, paint_src);
}

static int32_t cattail_style_for_ground(int32_t type)
{
    switch (type) {
    case 2:
    case 477:
        return 0;
    case 53:
        return 18;
    case 199:
    case 234:
    case 662:
        return 54;
    case 23:
    case 112:
    case 661:
        return 72;
    case 70:
        return 90;
    default:
        return -1;
    }
}

static int check_switch_136(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num20 = -1;
    int32_t num21 = -1;
    int32_t num22 = -1;
    int32_t tree = -1;
    int32_t tree2 = -1;
    int32_t tree3 = -1;
    int32_t tree4 = -1;
    int32_t sl;
    int rc;

    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);

    if (in_array(w, i, j + 1)) {
        size_t down = tr_tile_id(w, i, j + 1);

        sl = slope_at(w, down);
        if (nactive_at(w, down) && !half_at(w, down) && sl != 1 && sl != 2)
            num20 = (int32_t)w->tile_type[down];
    }
    if (in_array(w, i - 1, j)) {
        size_t left = tr_tile_id(w, i - 1, j);

        if (nactive_at(w, left))
            num21 = (int32_t)w->tile_type[left];
    }
    if (in_array(w, i + 1, j)) {
        size_t right = tr_tile_id(w, i + 1, j);

        if (nactive_at(w, right))
            num22 = (int32_t)w->tile_type[right];
    }
    if (in_array(w, i - 1, j + 1) && nactive_at(w, tr_tile_id(w, i - 1, j + 1)))
        tree = (int32_t)w->tile_type[tr_tile_id(w, i - 1, j + 1)];
    if (in_array(w, i + 1, j + 1) && nactive_at(w, tr_tile_id(w, i + 1, j + 1)))
        tree2 = (int32_t)w->tile_type[tr_tile_id(w, i + 1, j + 1)];
    if (in_array(w, i - 1, j - 1) && nactive_at(w, tr_tile_id(w, i - 1, j - 1)))
        tree3 = (int32_t)w->tile_type[tr_tile_id(w, i - 1, j - 1)];
    if (in_array(w, i + 1, j - 1) && nactive_at(w, tr_tile_id(w, i + 1, j - 1)))
        tree4 = (int32_t)w->tile_type[tr_tile_id(w, i + 1, j - 1)];

    if (num20 >= 0 && runtime_tile_solid(sim, num20)
        && !tr_tile_sets_main_tile_no_attach(num20) && in_array(w, i, j + 1)
        && !half_at(w, tr_tile_id(w, i, j + 1))
        && (slope_at(w, tr_tile_id(w, i, j + 1)) == 0
            || slope_at(w, tr_tile_id(w, i, j + 1)) == 3
            || slope_at(w, tr_tile_id(w, i, j + 1)) == 4)) {
        w->state[id].frame_x = 0;
    } else if ((num21 >= 0 && runtime_tile_solid(sim, num21)
                && !tr_tile_sets_main_tile_no_attach(num21)
                && in_array(w, i - 1, j)
                && (slope_at(w, tr_tile_id(w, i - 1, j)) == 2
                    || slope_at(w, tr_tile_id(w, i - 1, j)) == 4
                    || slope_at(w, tr_tile_id(w, i - 1, j)) == 0)
                && !half_at(w, tr_tile_id(w, i - 1, j)))
               || (num21 >= 0 && tr_tile_sets_is_beam(num21))
               || (tr_tile_sets_is_atree_trunk(num21)
                   && tr_tile_sets_is_atree_trunk(tree3)
                   && tr_tile_sets_is_atree_trunk(tree))) {
        w->state[id].frame_x = 18;
    } else if ((num22 >= 0 && runtime_tile_solid(sim, num22)
                && !tr_tile_sets_main_tile_no_attach(num22)
                && in_array(w, i + 1, j)
                && (slope_at(w, tr_tile_id(w, i + 1, j)) == 1
                    || slope_at(w, tr_tile_id(w, i + 1, j)) == 3
                    || slope_at(w, tr_tile_id(w, i + 1, j)) == 0)
                && !half_at(w, tr_tile_id(w, i + 1, j)))
               || (num22 >= 0 && tr_tile_sets_is_beam(num22))
               || (tr_tile_sets_is_atree_trunk(num22)
                   && tr_tile_sets_is_atree_trunk(tree4)
                   && tr_tile_sets_is_atree_trunk(tree2))) {
        w->state[id].frame_x = 36;
    } else if (w->wall_type[id] > 0) {
        w->state[id].frame_x = 54;
    } else {
        rc = tr_worldgen_kill_tile(sim, i, j);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 60363-60396 TileFrame types 129 and 149. */
static int check_crystal_129(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num23 = -1;
    int32_t num24 = -1;
    int32_t num25 = -1;
    int32_t num26 = -1;
    int rc;

    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);

    if (in_array(w, i, j - 1)) {
        size_t up = tr_tile_id(w, i, j - 1);

        if (nactive_at(w, up) && slope_at(w, up) != 3 && slope_at(w, up) != 4)
            num24 = (int32_t)w->tile_type[up];
    }
    if (in_array(w, i, j + 1)) {
        size_t down = tr_tile_id(w, i, j + 1);

        if (nactive_at(w, down) && !half_at(w, down)
            && slope_at(w, down) != 1 && slope_at(w, down) != 2)
            num23 = (int32_t)w->tile_type[down];
    }
    if (in_array(w, i - 1, j) && in_array(w, i + 1, j)) {
        size_t left = tr_tile_id(w, i - 1, j);
        size_t right = tr_tile_id(w, i + 1, j);

        /* WorldGen.cs 60379 uses tile5 (right) slope for the left-neighbor
         * nactive test. */
        if (nactive_at(w, left)
            && slope_at(w, right) != 1 && slope_at(w, right) != 3)
            num25 = (int32_t)w->tile_type[left];
        if (nactive_at(w, right)
            && slope_at(w, right) != 2 && slope_at(w, right) != 4)
            num26 = (int32_t)w->tile_type[right];
    }

    if (num23 >= 0 && runtime_tile_solid(sim, num23)
        && !tr_worldgen_tbl_solid_top(num23))
        w->state[id].frame_y = 0;
    else if (num25 >= 0 && runtime_tile_solid(sim, num25)
             && !tr_worldgen_tbl_solid_top(num25))
        w->state[id].frame_y = 54;
    else if (num26 >= 0 && runtime_tile_solid(sim, num26)
             && !tr_worldgen_tbl_solid_top(num26))
        w->state[id].frame_y = 36;
    else if (num24 >= 0 && runtime_tile_solid(sim, num24)
             && !tr_worldgen_tbl_solid_top(num24))
        w->state[id].frame_y = 18;
    else {
        rc = tr_worldgen_kill_tile(sim, i, j);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 60187-60226 GetTileMossColor */
static int32_t get_tile_moss_color(int32_t tile_type)
{
    switch (tile_type) {
    case 179:
    case 512:
        return 0;
    case 180:
    case 513:
        return 1;
    case 181:
    case 514:
        return 2;
    case 182:
    case 515:
        return 3;
    case 183:
    case 516:
        return 4;
    case 381:
    case 517:
        return 5;
    case 534:
    case 535:
        return 6;
    case 536:
    case 537:
        return 7;
    case 539:
    case 540:
        return 8;
    case 625:
    case 626:
        return 9;
    case 627:
    case 628:
        return 10;
    default:
        return -1;
    }
}

/* WorldGen.cs 60451-60497 TileFrame case 184 (hanging moss). */
static int frame_moss_184(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num10 = -1;
    int32_t num11 = -1;
    int32_t num12 = -1;
    int32_t num13 = -1;
    int16_t num14;
    int32_t color;

    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);

    if (in_array(w, i, j - 1)) {
        size_t up = tr_tile_id(w, i, j - 1);
        int32_t sl = slope_at(w, up);

        if (active_at(w, up) && !(sl == 3 || sl == 4))
            num11 = (int32_t)w->tile_type[up];
    }
    if (in_array(w, i, j + 1)) {
        size_t down = tr_tile_id(w, i, j + 1);
        int32_t sl = slope_at(w, down);

        if (active_at(w, down) && !half_at(w, down) && !(sl == 1 || sl == 2))
            num10 = (int32_t)w->tile_type[down];
    }
    if (in_array(w, i - 1, j)) {
        size_t left = tr_tile_id(w, i - 1, j);

        if (active_at(w, left))
            num12 = (int32_t)w->tile_type[left];
    }
    if (in_array(w, i + 1, j)) {
        size_t right = tr_tile_id(w, i + 1, j);

        if (active_at(w, right))
            num13 = (int32_t)w->tile_type[right];
    }

    num14 = (int16_t)(tr_rng_next_max(&sim->gen_rand, 3, SITE_TF_MOSS_VAR) * 18);
    color = (num10 >= 0) ? get_tile_moss_color(num10) : -1;
    if (num10 >= 0 && color != -1) {
        w->state[id].frame_x = (int16_t)(22 * color);
        if (w->state[id].frame_y < 0 || w->state[id].frame_y > 36)
            w->state[id].frame_y = num14;
    } else {
        color = (num11 >= 0) ? get_tile_moss_color(num11) : -1;
        if (num11 >= 0 && color != -1) {
            w->state[id].frame_x = (int16_t)(22 * color);
            if (w->state[id].frame_y < 54 || w->state[id].frame_y > 90)
                w->state[id].frame_y = (int16_t)(54 + num14);
        } else {
            color = (num12 >= 0) ? get_tile_moss_color(num12) : -1;
            if (num12 >= 0 && color != -1) {
                w->state[id].frame_x = (int16_t)(22 * color);
                if (w->state[id].frame_y < 108 || w->state[id].frame_y > 144)
                    w->state[id].frame_y = (int16_t)(108 + num14);
            } else {
                color = (num13 >= 0) ? get_tile_moss_color(num13) : -1;
                if (num13 >= 0 && color != -1) {
                    w->state[id].frame_x = (int16_t)(22 * color);
                    if (w->state[id].frame_y < 162 || w->state[id].frame_y > 198)
                        w->state[id].frame_y = (int16_t)(162 + num14);
                } else {
                    return tr_worldgen_kill_tile(sim, i, j);
                }
            }
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs TileFrame 60401-60449, case 178. */
static int check_exposed_gem(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num15 = -1;
    int32_t num16 = -1;
    int32_t num17 = -1;
    int32_t num18 = -1;
    int16_t num19;
    int32_t roll;
    int rc;

    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);

    if (in_array(w, i, j - 1)) {
        size_t up = tr_tile_id(w, i, j - 1);
        int32_t sl = slope_at(w, up);

        if (nactive_at(w, up) && !(sl == 3 || sl == 4))
            num16 = (int32_t)w->tile_type[up];
    }

    if (in_array(w, i, j + 1)) {
        size_t down = tr_tile_id(w, i, j + 1);
        int32_t sl = slope_at(w, down);

        if (nactive_at(w, down) && !half_at(w, down) && !(sl == 1 || sl == 2))
            num15 = (int32_t)w->tile_type[down];
    }

    if (in_array(w, i - 1, j)) {
        size_t left = tr_tile_id(w, i - 1, j);
        int32_t sl = slope_at(w, left);

        if (nactive_at(w, left) && !half_at(w, left) && !(sl == 1 || sl == 3))
            num17 = (int32_t)w->tile_type[left];
    }

    if (in_array(w, i + 1, j)) {
        size_t right = tr_tile_id(w, i + 1, j);
        int32_t sl = slope_at(w, right);

        if (nactive_at(w, right) && !half_at(w, right) && !(sl == 2 || sl == 4))
            num18 = (int32_t)w->tile_type[right];
    }

    if (num17 == 10)
        num17 = -1;
    if (num18 == 10)
        num18 = -1;

    roll = tr_rng_next_max(&sim->gen_rand, 3, SITE_TF_EXPOSED_GEM_VAR);
    num19 = (int16_t)(roll * 18);

    if (num15 >= 0 && is_tile_solid_not_top(sim, num15)) {
        if (w->state[id].frame_y < 0 || w->state[id].frame_y > 36)
            w->state[id].frame_y = num19;
    } else if (num17 >= 0 && is_tile_solid_not_top(sim, num17)) {
        if (w->state[id].frame_y < 108 || w->state[id].frame_y > 144)
            w->state[id].frame_y = (int16_t)(108 + num19);
    } else if (num18 >= 0 && is_tile_solid_not_top(sim, num18)) {
        if (w->state[id].frame_y < 162 || w->state[id].frame_y > 198)
            w->state[id].frame_y = (int16_t)(162 + num19);
    } else if (num16 >= 0 && is_tile_solid_not_top(sim, num16)) {
        if (w->state[id].frame_y < 54 || w->state[id].frame_y > 90)
            w->state[id].frame_y = (int16_t)(54 + num19);
    } else {
        rc = tr_worldgen_kill_tile(sim, i, j);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

static void set_tree_frame_num(tr_world_t *w, size_t id, int32_t fn, int16_t x0,
                               int16_t y0, int16_t y1, int16_t y2)
{
    w->state[id].frame_x = x0;
    if (fn == 0)
        w->state[id].frame_y = y0;
    else if (fn == 1)
        w->state[id].frame_y = y1;
    else
        w->state[id].frame_y = y2;
}

static int check_tree(tr_worldgen_sim_t *sim, tr_tile_frame_ctx_t *ctx,
                      int32_t x, int32_t y, int vanity)
{
    /* WorldGen.cs 39474-39816 CheckTree, or 39165-39472 CheckTreeWithSettings
     * when vanity is set (VanityTreeGroundTest). */
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int32_t frame_x;
    int32_t frame_y;
    int32_t num = -1;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int flag;
    int flag2;
    int flag3;
    int32_t fn;
    int rc;

    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    type = (int32_t)w->tile_type[id];
    frame_x = (int32_t)w->state[id].frame_x;
    frame_y = (int32_t)w->state[id].frame_y;
    fn = frame_number_at(w, id);
    if (in_array(w, x - 1, y) && active_at(w, tr_tile_id(w, x - 1, y)))
        num2 = (int32_t)w->tile_type[tr_tile_id(w, x - 1, y)];
    if (in_array(w, x + 1, y) && active_at(w, tr_tile_id(w, x + 1, y)))
        num3 = (int32_t)w->tile_type[tr_tile_id(w, x + 1, y)];
    if (in_array(w, x, y - 1) && active_at(w, tr_tile_id(w, x, y - 1)))
        num = (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)];
    if (in_array(w, x, y + 1) && active_at(w, tr_tile_id(w, x, y + 1)))
        num4 = (int32_t)w->tile_type[tr_tile_id(w, x, y + 1)];

    if (!vanity) {
        if (num4 == 23 || num4 == 661 || num4 == 477 || num4 == 60 || num4 == 70
            || num4 == 109 || num4 == 147 || num4 == 199 || num4 == 662
            || num4 == 492)
            num4 = 2;
        flag = (num4 == 2);
    } else {
        /* WorldGen.cs 18525-18533 VanityTreeGroundTest. */
        flag = (num4 >= 0 && tr_tile_sets_conversion_grass(num4));
    }
    flag2 = (num3 == type);
    flag3 = (num2 == type);

    if (!flag && num4 != type
        && ((frame_x == 0 && frame_y <= 130) || (frame_x == 22 && frame_y <= 130)
            || (frame_x == 44 && frame_y <= 130))) {
        rc = tr_worldgen_kill_tile(sim, x, y);
        if (rc < 0)
            return rc;
    }
    if (w->state[id].frame_x >= 22 && w->state[id].frame_x <= 44
        && w->state[id].frame_y >= 132 && w->state[id].frame_y <= 176) {
        if (!flag) {
            rc = tr_worldgen_kill_tile(sim, x, y);
            if (rc < 0)
                return rc;
        } else if (!(w->state[id].frame_x == 22 && flag3)
                   && !(w->state[id].frame_x == 44 && flag2)) {
            rc = tr_worldgen_kill_tile(sim, x, y);
            if (rc < 0)
                return rc;
        }
    } else if ((w->state[id].frame_x == 88 && w->state[id].frame_y >= 0
                && w->state[id].frame_y <= 44)
               || (w->state[id].frame_x == 66 && w->state[id].frame_y >= 66
                   && w->state[id].frame_y <= 130)
               || (w->state[id].frame_x == 110 && w->state[id].frame_y >= 66
                   && w->state[id].frame_y <= 110)
               || (w->state[id].frame_x == 132 && w->state[id].frame_y >= 0
                   && w->state[id].frame_y <= 176)) {
        if (flag3 && flag2)
            set_tree_frame_num(w, id, fn, 110, 66, 88, 110);
        else if (flag3)
            set_tree_frame_num(w, id, fn, 88, 0, 22, 44);
        else if (flag2)
            set_tree_frame_num(w, id, fn, 66, 66, 88, 110);
        else
            set_tree_frame_num(w, id, fn, 0, 0, 22, 44);
    }
    if (w->state[id].frame_y >= 132 && w->state[id].frame_y <= 176
        && (w->state[id].frame_x == 0 || w->state[id].frame_x == 66
            || w->state[id].frame_x == 88)) {
        if (!flag) {
            rc = tr_worldgen_kill_tile(sim, x, y);
            if (rc < 0)
                return rc;
        }
        /* WorldGen.cs 39610-39677 reads frameNumber after the KillTile
         * above, which zeros it. */
        fn = frame_number_at(w, id);
        if (!flag3 && !flag2)
            set_tree_frame_num(w, id, fn, 0, 0, 22, 44);
        else if (!flag3)
            set_tree_frame_num(w, id, fn, 0, 132, 154, 176);
        else if (!flag2)
            set_tree_frame_num(w, id, fn, 66, 132, 154, 176);
        else
            set_tree_frame_num(w, id, fn, 88, 132, 154, 176);
    }
    {
        int16_t fx = w->state[id].frame_x;
        int16_t fy = w->state[id].frame_y;

        if ((fx == 66 && (fy == 0 || fy == 22 || fy == 44))
            || (fx == 44 && (fy == 198 || fy == 220 || fy == 242))) {
            if (!flag2) {
                rc = tr_worldgen_kill_tile(sim, x, y);
                if (rc < 0)
                    return rc;
            }
        } else if ((fx == 88 && (fy == 66 || fy == 88 || fy == 110))
                   || (fx == 66 && (fy == 198 || fy == 220 || fy == 242))) {
            if (!flag3) {
                rc = tr_worldgen_kill_tile(sim, x, y);
                if (rc < 0)
                    return rc;
            }
        } else if (num4 == -1 || (!vanity && num4 == 23)) {
            rc = tr_worldgen_kill_tile(sim, x, y);
            if (rc < 0)
                return rc;
        } else if (num != type && fy < 198
                   && ((fx != 22 && fx != 44) || fy < 132)) {
            if (flag3 || flag2) {
                if (num4 == type) {
                    if (flag3 && flag2)
                        set_tree_frame_num(w, id, fn, 132, 132, 154, 176);
                    else if (flag3)
                        set_tree_frame_num(w, id, fn, 132, 0, 22, 44);
                    else if (flag2)
                        set_tree_frame_num(w, id, fn, 132, 66, 88, 110);
                } else if (flag3 && flag2) {
                    set_tree_frame_num(w, id, fn, 154, 132, 154, 176);
                } else if (flag3) {
                    set_tree_frame_num(w, id, fn, 154, 0, 22, 44);
                } else if (flag2) {
                    set_tree_frame_num(w, id, fn, 154, 66, 88, 110);
                }
            } else {
                set_tree_frame_num(w, id, fn, 110, 0, 22, 44);
            }
        }
    }
    if ((w->state[id].frame_x != (int16_t)frame_x
         && w->state[id].frame_y != (int16_t)frame_y)
        && frame_x >= 0 && frame_y >= 0) {
        rc = tr_worldgen_tile_frame(sim, x - 1, y, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_worldgen_tile_frame(sim, x + 1, y, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_worldgen_tile_frame(sim, x, y - 1, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_worldgen_tile_frame(sim, x, y + 1, 0);
        if (rc != TR_WG_OK)
            return rc;
    }
    (void)ctx;
    return TR_WG_OK;
}

/* WorldGen.cs 64300-64374 TileID.Sets.IsVine convert/kill after merge frames.
 * *converted is 1 when SquareTileFrame already ran on a converted type.
 * Pass 90 vine body: KillTile error is returned. Out-of-array above is
 * CS_EXCEPTION. Conversion table matches WorldGen.cs 64308-64340. */
static int vine_post_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int32_t num, int *converted)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t id_up;
    int32_t up;
    uint16_t num49;
    int flag13;
    int rc;

    *converted = 0;
    if (!is_vine(num))
        return TR_WG_OK;
    if (!in_array(w, i, j - 1))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    id_up = tr_tile_id(w, i, j - 1);
    if (!nactive_at(w, id_up))
        up = -1;
    else if (slope_at(w, id_up) == 3 || slope_at(w, id_up) == 4)
        up = -1;
    else
        up = (int32_t)w->tile_type[id_up];

    if (num != up) {
        num49 = 0;
        if (up == 633 || up == 638)
            num49 = 638;
        if (up == 70 || up == 528)
            num49 = 528;
        if (up == 109 || up == 115)
            num49 = 115;
        if (up == 60 || up == 62)
            num49 = 62;
        if (up == 23 || up == 636 || up == 661)
            num49 = 636;
        if (up == 199 || up == 205 || up == 662)
            num49 = 205;
        if ((up == 2 || up == 52) && num != 382)
            num49 = 52;
        if (up == 382)
            num49 = 382;
        if (num49 != 0 && (int32_t)num49 != num) {
            w->tile_type[id] = num49;
            *converted = 1;
            return tr_worldgen_square_tile_frame(sim, i, j, 1);
        }
    }

    if (up != num) {
        flag13 = 0;
        if (up == -1)
            flag13 = 1;
        if (num == 52 && up != 2 && up != 192)
            flag13 = 1;
        if (num == 382 && up != 2 && up != 192)
            flag13 = 1;
        if (num == 62 && up != 60)
            flag13 = 1;
        if (num == 115 && up != 109)
            flag13 = 1;
        if (num == 528 && up != 70)
            flag13 = 1;
        if (num == 636 && up != 23 && up != 661)
            flag13 = 1;
        if (num == 205 && up != 199 && up != 662)
            flag13 = 1;
        if (num == 638 && up != 633)
            flag13 = 1;
        if (flag13) {
            /* WorldGen.cs 64343-64360. TileFrame vine break is full KillTile,
             * not noItem; DropBait of type 62 draws Next(250). */
            rc = tr_worldgen_kill_tile(sim, i, j);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}

static int tile_frame_inner(tr_worldgen_sim_t *sim, tr_tile_frame_ctx_t *ctx,
                            int32_t i, int32_t j, int reset_frame,
                            int no_break);

static int tile_frame(tr_worldgen_sim_t *sim, tr_tile_frame_ctx_t *ctx,
                      int32_t i, int32_t j, int reset_frame)
{
    int rc;

    /* WorldGen.cs 59381 SquareTileFrame: TileFrame(..., noBreak: false). */
    rc = tile_frame_inner(sim, ctx, i, j, reset_frame, 0);
    if (rc == TR_WG_CS_EXCEPTION)
        return TR_WG_OK;
    return rc;
}

static int cactus_sand_type(uint16_t type)
{
    return type == 53 || type == 112 || type == 116 || type == 234;
}

static int cactus_active80(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;

    if (!in_array(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    return active_at(w, id) && w->tile_type[id] == 80u;
}

/* WorldGen.cs 40614-40626 and 38918-38929 branch follow. */
static void cactus_follow_base(const tr_world_t *w, int32_t i, int32_t *num2,
                               int32_t num)
{
    if (!in_array(w, *num2, num))
        return;
    if (!cactus_active80(w, *num2, num)) {
        if (cactus_active80(w, cs_sub(*num2, 1), num)
            && cactus_active80(w, cs_sub(*num2, 1), cs_sub(num, 1))
            && *num2 >= i)
            *num2 = cs_sub(*num2, 1);
        if (cactus_active80(w, cs_add(*num2, 1), num)
            && cactus_active80(w, cs_add(*num2, 1), cs_sub(num, 1))
            && *num2 <= i)
            *num2 = cs_add(*num2, 1);
    }
}

/* WorldGen.cs 59371-59376 DiamondTileFrame. */
static int diamond_tile_frame(tr_worldgen_sim_t *sim, tr_tile_frame_ctx_t *ctx,
                              int32_t i, int32_t j)
{
    int rc;

    rc = tile_frame(sim, ctx, i - 1, j, 0);
    if (rc < 0)
        return rc;
    rc = tile_frame(sim, ctx, i, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = tile_frame(sim, ctx, i, j + 1, 0);
    if (rc < 0)
        return rc;
    return tile_frame(sim, ctx, i + 1, j, 0);
}

/* WorldGen.cs 38914-38949 CheckCactus. *killed is the oracle bool. */
static int check_cactus(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                        int *killed)
{
    tr_world_t *w = sim->world;
    int32_t num = j;
    int32_t num2 = i;
    size_t base_id;
    int rc;

    *killed = 0;
    while (in_array(w, num2, num) && cactus_active80(w, num2, num)) {
        num = cs_add(num, 1);
        if (!in_array(w, num2, num))
            return TR_WG_OK;
        cactus_follow_base(w, i, &num2, num);
    }
    if (!in_array(w, num2, num))
        return TR_WG_OK;
    base_id = tr_tile_id(w, num2, num);
    if (!nactive_at(w, base_id) || half_at(w, base_id)
        || slope_at(w, base_id) != 0
        || !cactus_sand_type(w->tile_type[base_id])) {
        rc = tr_worldgen_kill_tile(sim, i, j);
        if (rc < 0)
            return rc;
        *killed = 1;
        return TR_WG_OK;
    }
    if (i != num2) {
        if (!cactus_active80(w, i, cs_add(j, 1))
            && !cactus_active80(w, cs_sub(i, 1), j)
            && !cactus_active80(w, cs_add(i, 1), j)) {
            rc = tr_worldgen_kill_tile(sim, i, j);
            if (rc < 0)
                return rc;
            *killed = 1;
            return TR_WG_OK;
        }
    } else if (!in_array(w, i, cs_add(j, 1))) {
        return TR_WG_CS_EXCEPTION;
    } else {
        size_t down = tr_tile_id(w, i, cs_add(j, 1));

        if (!active_at(w, down)
            || (w->tile_type[down] != 80u && !cactus_sand_type(w->tile_type[down]))) {
            rc = tr_worldgen_kill_tile(sim, i, j);
            if (rc < 0)
                return rc;
            *killed = 1;
            return TR_WG_OK;
        }
    }
    return TR_WG_OK;
}

static int cactus_neighbor_type(const tr_world_t *w, int32_t x, int32_t y,
                                int32_t *out)
{
    size_t id;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    *out = (int32_t)w->tile_type[id];
    if (!active_at(w, id))
        *out = -1;
    return TR_WG_OK;
}

/* WorldGen.cs 40606-40783 CactusFrame. Catch sets frameX/Y to 0. */
static int cactus_frame(tr_worldgen_sim_t *sim, tr_tile_frame_ctx_t *ctx,
                        int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    int killed = 0;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t type;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int16_t num10;
    int16_t num11;
    int rc;

    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    rc = check_cactus(sim, i, j, &killed);
    if (rc == TR_WG_CS_EXCEPTION)
        goto cactus_catch;
    if (rc < 0)
        return rc;
    if (killed)
        return TR_WG_OK;

    num = j;
    num2 = i;
    while (in_array(w, num2, num) && cactus_active80(w, num2, num)) {
        num = cs_add(num, 1);
        if (!in_array(w, num2, num))
            return TR_WG_OK;
        cactus_follow_base(w, i, &num2, num);
    }
    num = cs_sub(num, 1);
    num3 = cs_sub(i, num2);
    num2 = i;
    num = j;
    if (!in_array(w, cs_sub(i, 2), j) || !in_array(w, cs_sub(i, 1), j)
        || !in_array(w, cs_add(i, 1), j) || !in_array(w, i, cs_sub(j, 1)))
        return TR_WG_OK;
    type = (int32_t)w->tile_type[tr_tile_id(w, cs_sub(i, 2), j)];
    rc = cactus_neighbor_type(w, cs_sub(i, 1), j, &num4);
    if (rc == TR_WG_CS_EXCEPTION)
        goto cactus_catch;
    if (rc < 0)
        return rc;
    rc = cactus_neighbor_type(w, cs_add(i, 1), j, &num5);
    if (rc == TR_WG_CS_EXCEPTION)
        goto cactus_catch;
    if (rc < 0)
        return rc;
    rc = cactus_neighbor_type(w, i, cs_sub(j, 1), &num6);
    if (rc == TR_WG_CS_EXCEPTION)
        goto cactus_catch;
    if (rc < 0)
        return rc;
    if (num6 == 227)
        num6 = 80;
    rc = cactus_neighbor_type(w, i, cs_add(j, 1), &num7);
    if (rc == TR_WG_CS_EXCEPTION)
        goto cactus_catch;
    if (rc < 0)
        return rc;
    rc = cactus_neighbor_type(w, cs_sub(i, 1), cs_add(j, 1), &num8);
    if (rc == TR_WG_CS_EXCEPTION)
        goto cactus_catch;
    if (rc < 0)
        return rc;
    rc = cactus_neighbor_type(w, cs_add(i, 1), cs_add(j, 1), &num9);
    if (rc == TR_WG_CS_EXCEPTION)
        goto cactus_catch;
    if (rc < 0)
        return rc;

    num10 = w->state[id].frame_x;
    num11 = w->state[id].frame_y;
    switch (num3) {
    case 0:
        if (num6 != 80) {
            if (num4 == 80 && num5 == 80 && num8 != 80 && num9 != 80
                && type != 80) {
                num10 = 90;
                num11 = 0;
            } else if (num4 == 80 && num8 != 80 && type != 80) {
                num10 = 72;
                num11 = 0;
            } else if (num5 == 80 && num9 != 80) {
                num10 = 18;
                num11 = 0;
            } else {
                num10 = 0;
                num11 = 0;
            }
        } else if (num4 == 80 && num5 == 80 && num8 != 80 && num9 != 80
                   && type != 80) {
            num10 = 90;
            num11 = 36;
        } else if (num4 == 80 && num8 != 80 && type != 80) {
            num10 = 72;
            num11 = 36;
        } else if (num5 == 80 && num9 != 80) {
            num10 = 18;
            num11 = 36;
        } else {
            int solid = 0;

            if (num7 >= 0) {
                solid = tr_worldgen_tile_solid(sim, num7);
                if (solid < 0)
                    solid = tr_worldgen_tbl_solid(num7);
            }
            if (num7 >= 0 && solid) {
                num10 = 0;
                num11 = 36;
            } else {
                num10 = 0;
                num11 = 18;
            }
        }
        break;
    case -1:
        if (num5 == 80) {
            if (num6 != 80 && num7 != 80) {
                num10 = 108;
                num11 = 36;
            } else if (num7 != 80) {
                num10 = 54;
                num11 = 36;
            } else if (num6 != 80) {
                num10 = 54;
                num11 = 0;
            } else {
                num10 = 54;
                num11 = 18;
            }
        } else if (num6 != 80) {
            num10 = 54;
            num11 = 0;
        } else {
            num10 = 54;
            num11 = 18;
        }
        break;
    case 1:
        if (num4 == 80) {
            if (num6 != 80 && num7 != 80) {
                num10 = 108;
                num11 = 18;
            } else if (num7 != 80) {
                num10 = 36;
                num11 = 36;
            } else if (num6 != 80) {
                num10 = 36;
                num11 = 0;
            } else {
                num10 = 36;
                num11 = 18;
            }
        } else if (num6 != 80) {
            num10 = 36;
            num11 = 0;
        } else {
            num10 = 36;
            num11 = 18;
        }
        break;
    default:
        break;
    }
    if (num10 != w->state[id].frame_x || num11 != w->state[id].frame_y) {
        w->state[id].frame_x = num10;
        w->state[id].frame_y = num11;
        rc = diamond_tile_frame(sim, ctx, i, j);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;

cactus_catch:
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    return TR_WG_OK;
}

/* WorldGen.cs 61075-61093 type 81. */
static int check_coral(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    int32_t num8 = -1;
    int32_t num9 = -1;
    int solid;
    int rc;

    if (!in_array(w, i, cs_sub(j, 1)) || !in_array(w, i, cs_add(j, 1)))
        return TR_WG_OK;
    if (active_at(w, tr_tile_id(w, i, cs_sub(j, 1))))
        num9 = (int32_t)w->tile_type[tr_tile_id(w, i, cs_sub(j, 1))];
    if (active_at(w, tr_tile_id(w, i, cs_add(j, 1))))
        num8 = (int32_t)w->tile_type[tr_tile_id(w, i, cs_add(j, 1))];
    if (num9 != -1)
        return tr_worldgen_kill_tile(sim, i, j);
    solid = 0;
    if (num8 >= 0) {
        solid = tr_worldgen_tile_solid(sim, num8);
        if (solid < 0)
            solid = tr_worldgen_tbl_solid(num8);
    }
    if (num8 < 0 || !solid
        || half_at(w, tr_tile_id(w, i, cs_add(j, 1)))
        || top_slope_at(w, tr_tile_id(w, i, cs_add(j, 1)))) {
        rc = tr_worldgen_kill_tile(sim, i, j);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 60538-60541 type 324. */
static int check_seashell(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    int allow;

    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, i, j + 1);
    if (allow < 0)
        return allow;
    if (!allow)
        return tr_worldgen_kill_tile(sim, i, j);
    return TR_WG_OK;
}

/* WorldGen.cs 60499-60510 type 529. */
static int check_sea_oat_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t below;
    int allow;

    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, i, j + 1);
    if (allow < 0)
        return allow;
    if (!allow)
        return tr_worldgen_kill_tile(sim, i, j);
    if (!in_array(w, i, j + 1))
        return tr_worldgen_kill_tile(sim, i, j);
    below = tr_tile_id(w, i, j + 1);
    (void)(w->state[tr_tile_id(w, i, j)].frame_y / 34);
    if (!active_at(w, below)
        || !tr_tile_sets_conversion_sand((int32_t)w->tile_type[below]))
        return tr_worldgen_kill_tile(sim, i, j);
    return TR_WG_OK;
}

static size_t tile_safely_id(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;

    if (!tr_worldgen_in_world_sim(sim, x, y, 0) || !in_array(w, x, y))
        return tr_tile_id(w, 0, 0);
    return tr_tile_id(w, x, y);
}

/* WorldGen.cs 32940-32997 CheckOasisPlant. */
static int check_oasis_plant(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4 = 0;
    int32_t num5;
    int32_t k;
    int flag = 0;
    int rc;
    int32_t type = 530;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tile_safely_id(sim, i, j);
    num = j;
    num2 = (int32_t)w->state[id].frame_y % 36;
    num = cs_add(num, (num2 / 18) * -1);
    num3 = (int32_t)w->state[id].frame_x / 18;
    (void)tile_safely_id(sim, num3, num);
    while (num3 > 2) {
        num3 = cs_sub(num3, 3);
        num4 = cs_add(num4, 1);
    }
    num3 = cs_sub(i, num3);
    num5 = num4 * 54;
    for (k = num3; k < cs_add(num3, 3); k = cs_add(k, 1)) {
        int32_t l;
        int solid;

        for (l = num; l < cs_add(num, 2); l = cs_add(l, 1)) {
            size_t cid;

            if (!in_array(w, k, l)) {
                flag = 1;
                continue;
            }
            cid = tr_tile_id(w, k, l);
            if (!active_at(w, cid) || (int32_t)w->tile_type[cid] != type
                || w->state[cid].frame_x
                    != (int16_t)((k - num3) * 18 + num5)
                || w->state[cid].frame_y != (int16_t)((l - num) * 18))
                flag = 1;
        }
        if (!in_array(w, k, cs_add(num, 2))) {
            flag = 1;
            continue;
        }
        solid = tr_worldgen_solid_tile(sim, k, cs_add(num, 2), 0);
        if (solid < 0)
            return solid;
        if (!solid
            || !tr_tile_sets_conversion_sand(
                (int32_t)w->tile_type[tr_tile_id(w, k, cs_add(num, 2))]))
            flag = 1;
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num3; k < cs_add(num3, 3); k = cs_add(k, 1)) {
        int32_t n;

        for (n = num; n < cs_add(num, 2); n = cs_add(n, 1)) {
            size_t cid;

            if (!in_array(w, k, n))
                continue;
            cid = tr_tile_id(w, k, n);
            if ((int32_t)w->tile_type[cid] == type && active_at(w, cid)) {
                rc = tr_worldgen_kill_tile(sim, k, n);
                if (rc < 0) {
                    sim->destroy_object = false;
                    return rc;
                }
            }
        }
    }
    sim->destroy_object = false;
    for (k = cs_sub(num3, 1); k < cs_add(num3, 4); k = cs_add(k, 1)) {
        int32_t num7;

        for (num7 = cs_sub(num, 1); num7 < cs_add(num, 3);
             num7 = cs_add(num7, 1)) {
            rc = tr_worldgen_tile_frame(sim, k, num7, 0);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.CheckMB WorldGen.cs 36192-36378 (music boxes 35, 139). The
 * neighbourhood is reframed before destroyObject clears. */
int32_t tr_music_box_item(int32_t type, int32_t num3)
{
    static const int16_t k_mb[][2] = {
        {28, 1963}, {29, 1964}, {30, 1965}, {31, 2742}, {32, 3044},
        {33, 3235}, {34, 3236}, {35, 3237}, {36, 3370}, {37, 3371},
        {38, 3796}, {39, 3869}, {40, 4082}, {41, 4078}, {42, 4079},
        {43, 4077}, {44, 4080}, {45, 4081}, {46, 4237}, {47, 4356},
        {48, 4357}, {49, 4358}, {50, 4421}, {51, 4606}, {52, 4979},
        {53, 4985}, {54, 4990}, {55, 4991}, {56, 4992}, {57, 5006},
        {85, 5044}, {86, 5112}, {87, 5362}
    };
    size_t k;
    if (type == 35)
        return 1813;
    for (k = 0; k < sizeof(k_mb) / sizeof(k_mb[0]); k++)
        if (k_mb[k][0] == num3)
            return k_mb[k][1];
    if (num3 >= 58 && num3 <= 84)
        return 5014 + (num3 - 58);
    if (num3 >= 13)
        return 1596 + num3 - 13;
    return 562 + num3;
}

static int check_mb(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num, num2, num3 = 0, num4, num5, num6 = 0, k, l;
    int flag = 0;
    int rc;
    size_t id;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    for (num4 = w->state[id].frame_y / 18; num4 >= 2; num4 -= 2)
        num3++;
    num5 = w->state[id].frame_x / 18;
    if (num5 >= 2) {
        num5 -= 2;
        num6++;
    }
    num = i - num5;
    num2 = j - num4;
    for (k = num; k < num + 2; k++) {
        size_t bid;
        for (l = num2; l < num2 + 2; l++) {
            size_t cid;
            if (!in_array(w, k, l))
                return TR_WG_CS_EXCEPTION;
            cid = tr_tile_id(w, k, l);
            if (!active_at(w, cid) || (int32_t)w->tile_type[cid] != type
                || w->state[cid].frame_x != (k - num) * 18 + num6 * 36
                || w->state[cid].frame_y != (l - num2) * 18 + num3 * 36)
                flag = 1;
        }
        if (!in_array(w, k, num2 + 2))
            return TR_WG_CS_EXCEPTION;
        bid = tr_tile_id(w, k, num2 + 2);
        if (!nactive_at(w, bid))
            flag = 1;
        else if (!tr_worldgen_tbl_solid((int32_t)w->tile_type[bid])
                 && !tr_tile_sets_main_tile_table((int32_t)w->tile_type[bid]))
            flag = 1;
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num; k < num + 2; k++) {
        for (l = num2; l < num2 + 3; l++) {
            size_t cid;
            if (!in_array(w, k, l))
                continue;
            cid = tr_tile_id(w, k, l);
            if ((int32_t)w->tile_type[cid] == type && active_at(w, cid)) {
                rc = tr_worldgen_kill_tile(sim, k, l);
                if (rc < 0) {
                    sim->destroy_object = false;
                    return rc;
                }
            }
        }
    }
    rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, tr_music_box_item(type, num3));
    if (rc < 0) {
        sim->destroy_object = false;
        return rc;
    }
    for (k = num - 1; k < num + 3; k++) {
        for (l = num2 - 1; l < num2 + 3; l++) {
            rc = tr_worldgen_tile_frame(sim, k, l, 0);
            if (rc < 0) {
                sim->destroy_object = false;
                return rc;
            }
        }
    }
    sim->destroy_object = false;
    return TR_WG_OK;
}

/* WorldGen.Check6x3 WorldGen.cs 35451-35618 (critter cages). */
static int32_t cage_item(int32_t type)
{
    static const int16_t k_cage[][2] = {
        {275, 2162}, {413, 3565}, {414, 3566}, {276, 2163}, {277, 2164},
        {278, 2165}, {279, 2166}, {280, 2167}, {281, 2168}, {296, 2186},
        {297, 2187}, {309, 2206}, {358, 3070}, {359, 3071}, {542, 4396},
        {550, 4461}, {551, 4462}, {553, 4473}, {554, 4474}, {558, 4481},
        {559, 4483}, {599, 4882}, {600, 4883}, {601, 4884}, {602, 4885},
        {603, 4886}, {604, 4887}, {605, 4888}, {606, 4889}, {607, 4890},
        {608, 4891}, {609, 4892}, {610, 4893}, {611, 4894}, {612, 4895},
        {632, 5213}, {640, 5301}, {643, 5314}, {644, 5315}, {645, 5316}
    };
    size_t k;
    for (k = 0; k < sizeof(k_cage) / sizeof(k_cage[0]); k++)
        if (k_cage[k][0] == type)
            return k_cage[k][1];
    return 0;
}

static int check_6x3(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num, num2, k, l, item;
    int flag = 0;
    int rc;
    size_t id;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    num = i + w->state[id].frame_x / 18 * -1;
    num2 = j + w->state[id].frame_y / 18 * -1;
    for (k = num; k < num + 6; k++) {
        size_t bid;
        int allow;
        for (l = num2; l < num2 + 3; l++) {
            size_t cid;
            if (!in_array(w, k, l))
                return TR_WG_CS_EXCEPTION;
            cid = tr_tile_id(w, k, l);
            if (!active_at(w, cid) || (int32_t)w->tile_type[cid] != type
                || w->state[cid].frame_x != (k - num) * 18
                || w->state[cid].frame_y != (l - num2) * 18)
                flag = 1;
        }
        if (!in_array(w, k, num2 + 3))
            return TR_WG_CS_EXCEPTION;
        bid = tr_tile_id(w, k, num2 + 3);
        allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num2 + 3);
        if (allow < 0)
            return allow;
        if (!allow && (!nactive_at(w, bid)
                       || !tr_worldgen_tbl_solid_top((int32_t)w->tile_type[bid])
                       || w->state[bid].frame_y != 0))
            flag = 1;
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num; k < num + 6; k++) {
        for (l = num2; l < num2 + 3; l++) {
            size_t cid;
            if (!in_array(w, k, l))
                continue;
            cid = tr_tile_id(w, k, l);
            if ((int32_t)w->tile_type[cid] == type && active_at(w, cid)) {
                rc = tr_worldgen_kill_tile(sim, k, l);
                if (rc < 0) {
                    sim->destroy_object = false;
                    return rc;
                }
            }
        }
    }
    item = cage_item(type);
    if (item > 0) {
        rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, item);
        if (rc < 0) {
            sim->destroy_object = false;
            return rc;
        }
    }
    sim->destroy_object = false;
    for (k = num - 1; k < num + 7; k++) {
        for (l = num2 - 1; l < num2 + 4; l++) {
            rc = tr_worldgen_tile_frame(sim, k, l, 0);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.Check3x1 WorldGen.cs 34273-34329 (teleporter 235). A container
 * resting on any of its cells keeps it. */
static int check_3x1(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num, num2 = 0, k;
    int flag = 0;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    num = w->state[tr_tile_id(w, i, j)].frame_x / 18;
    while (num > 2) {
        num -= 3;
        num2++;
    }
    num = i - num;
    for (k = num; k < num + 3; k++) {
        size_t id, up;
        int32_t ut;
        int allow;
        if (!in_array(w, k, j) || !in_array(w, k, j - 1))
            return TR_WG_CS_EXCEPTION;
        id = tr_tile_id(w, k, j);
        if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
            || w->state[id].frame_x != (k - num) * 18 + num2 * 54
            || w->state[id].frame_y != 0)
            flag = 1;
        up = tr_tile_id(w, k, j - 1);
        ut = (int32_t)w->tile_type[up];
        if (active_at(w, up) && (tr_tile_sets_basic_chest(ut) || tr_tile_sets_basic_chest_fake(ut)
                                 || tr_tile_sets_basic_dresser(ut) || ut == 470 || ut == 475
                                 || ut == 597))
            return TR_WG_OK;
        allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, j + 1);
        if (allow < 0)
            return allow;
        if (!allow)
            flag = 1;
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    if (!sim->gen && type == 235) {
        rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, 1263);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    for (k = num; k < num + 3; k++) {
        rc = kill_type_cell(sim, k, j, type);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    sim->destroy_object = false;
    for (k = num - 1; k < num + 4; k++) {
        rc = tr_worldgen_tile_frame(sim, k, j, 0);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.Check5x4 WorldGen.cs 35392-35449 (464, 466). */
static int check_5x4(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num = i, num2 = j, num3 = 0, num4, k, l;
    int flag = 0;
    int rc;
    size_t id;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    for (num4 = w->state[id].frame_x / 18; num4 >= 5; num4 -= 5)
        num3++;
    num -= num4;
    num2 += w->state[id].frame_y / 18 * -1;
    for (k = num; k < num + 5; k++) {
        int allow;
        for (l = num2; l < num2 + 4; l++) {
            if (!in_array(w, k, l))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || w->state[id].frame_x != num3 * 90 + (k - num) * 18
                || w->state[id].frame_y != (l - num2) * 18)
                flag = 1;
        }
        allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num2 + 4);
        if (allow < 0)
            return allow;
        if (!allow)
            flag = 1;
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num; k < num + 5; k++)
        for (l = num2; l < num2 + 4; l++) {
            rc = kill_type_cell(sim, k, l, type);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    if (!sim->gen && (type == 464 || type == 466)) {
        rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, type == 464 ? 3814 : 3816);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    sim->destroy_object = false;
    for (k = num - 1; k < num + 6; k++)
        for (l = num2 - 1; l < num2 + 5; l++) {
            rc = tr_worldgen_tile_frame(sim, k, l, 0);
            if (rc < 0)
                return rc;
        }
    return TR_WG_OK;
}

/* WorldGen.Check2x5 / Check3x5 / Check3x6 WorldGen.cs 38274-38486: wd
 * columns, ht rows, styles across frameX; frameY taken modulo ymod. */
static int check_tall(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type,
                      int32_t wd, int32_t ht, int32_t ymod)
{
    tr_world_t *w = sim->world;
    int32_t num, num2 = j, num3 = 0, num4, num5, num6, k, l, item = 0;
    int flag = 0;
    int rc;
    size_t id;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    num = w->state[id].frame_x / 18;
    while (num >= wd) {
        num3++;
        num -= wd;
    }
    num4 = i - num;
    num5 = wd * 18 * num3;
    num6 = w->state[id].frame_y % ymod / 18;
    if (num >= wd + 1)
        num -= wd;
    num = i - num;
    num2 -= num6;
    for (k = num; k < num + wd; k++)
        for (l = num2; l < num2 + ht; l++) {
            if (!in_array(w, k, l))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || w->state[id].frame_x != (k - num4) * 18 + num5
                || w->state[id].frame_y != (l - num2) * 18)
                flag = 1;
        }
    for (k = num; k < num + wd; k++) {
        int allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num2 + ht);
        if (allow < 0)
            return allow;
        if (!allow) {
            flag = 1;
            break;
        }
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num; k < num + wd; k++)
        for (l = num2; l < num2 + ht; l++) {
            rc = kill_type_cell(sim, k, l, type);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    if (type == 547) item = 4430 + num3;
    if (type == 623) item = 5081 + num3;
    if (type == 613) item = 4904 + num3;
    if (type == 548) item = num3 >= 7 ? 4902 + num3 - 7 : 4435 + num3;
    if (type == 614) item = 4906;
    if (!sim->gen && item > 0) {
        rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, item);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    sim->destroy_object = false;
    for (k = num - 1; k < num + wd + 1; k++)
        for (l = num2 - 1; l < num2 + ht + 1; l++) {
            rc = tr_worldgen_tile_frame(sim, k, l, 0);
            if (rc < 0)
                return rc;
        }
    return TR_WG_OK;
}

/* WorldGen.CheckRockGolemHead WorldGen.cs 38727-38731 (579). */
static int check_rock_golem_head(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, x, y + 1);
    if (allow < 0)
        return allow;
    if (!allow)
        return tr_worldgen_kill_tile(sim, x, y);
    return TR_WG_OK;
}

/* WorldGen.CheckGolf1x1 WorldGen.cs 30724-30738 (476, 494). */
static int check_golf_1x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    int flag = 0;
    int allow;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if (w->state[id].frame_x % 18 != 0)
        flag = 1;
    if (w->state[id].frame_y % 18 != 0)
        flag = 1;
    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, x, y + 1);
    if (allow < 0)
        return allow;
    if (!allow)
        flag = 1;
    if (flag)
        return tr_worldgen_kill_tile(sim, x, y);
    return TR_WG_OK;
}

/* WorldGen.CheckGnome WorldGen.cs 38768-38807 (567). Framing.GetTileSafely
 * reads an empty tile outside the array. */
static int check_gnome(tr_worldgen_sim_t *sim, int32_t x, int32_t j)
{
    tr_world_t *w = sim->world;
    int32_t num2 = j;
    int32_t t0 = 0, t1 = 0, fy0 = 0, fy1 = 0, bt;
    int flag = 1;
    int allow;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (in_array(w, x, num2) && w->state[tr_tile_id(w, x, num2)].frame_y > 0)
        num2--;
    if (in_array(w, x, num2)) {
        t0 = (int32_t)w->tile_type[tr_tile_id(w, x, num2)];
        fy0 = w->state[tr_tile_id(w, x, num2)].frame_y;
    }
    if (in_array(w, x, num2 + 1)) {
        t1 = (int32_t)w->tile_type[tr_tile_id(w, x, num2 + 1)];
        fy1 = w->state[tr_tile_id(w, x, num2 + 1)].frame_y;
    }
    if (fy0 == 0 && fy1 == 20 && t0 == 567 && t1 == 567)
        flag = 0;
    if (!in_array(w, x, num2 + 2))
        return TR_WG_CS_EXCEPTION;
    bt = (int32_t)w->tile_type[tr_tile_id(w, x, num2 + 2)];
    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, x, num2 + 2);
    if (allow < 0)
        return allow;
    if (!allow && !is_platform(bt))
        flag = 1;
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    if (t0 == 567) {
        rc = tr_worldgen_kill_tile(sim, x, num2);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    if (t1 == 567) {
        rc = tr_worldgen_kill_tile(sim, x, num2 + 1);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    if (!sim->gen) {
        rc = tr_worldgen_tile_break_item(sim, x * 16, num2 * 16, 16, 32, 4609);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    return restore_destroy_object(sim, TR_WG_OK);
}

/* WorldGen.CheckXmasTree WorldGen.cs 28817-28864 (171). */
static int check_xmas_tree(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    int32_t num = x, num2 = y, num3 = 0, i, j;
    int flag = 0;
    int rc;
    size_t id;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if (w->state[id].frame_x < 10) {
        num -= w->state[id].frame_x;
        num2 -= w->state[id].frame_y;
    }
    for (i = num; i < num + 4; i++) {
        int32_t num4 = 0;
        for (j = num2; j < num2 + 8; j++) {
            if (!in_array(w, i, j))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, i, j);
            if (active_at(w, id) && w->tile_type[id] == 171) {
                if (num3 != 0 && num4 != 0 && w->state[id].frame_x != num3
                    && w->state[id].frame_y != num4)
                    flag = 1;
            } else {
                flag = 1;
            }
            num4++;
        }
        num3++;
        if (i > num && i < num + 3) {
            int st = tr_worldgen_solid_tile2(sim, i, num2 + 8);
            if (st < 0)
                return st;
            if (!st)
                flag = 1;
        }
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (i = num; i < num + 4; i++)
        for (j = num2; j < num2 + 8; j++) {
            if (w->tile_type[tr_tile_id(w, i, j)] == 171) {
                rc = tr_worldgen_kill_tile(sim, i, j);
                if (rc < 0)
                    return restore_destroy_object(sim, rc);
            }
        }
    if (!sim->gen) {
        rc = tr_worldgen_tile_break_item(sim, x * 16, y * 16, 32, 32, 1873);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    return restore_destroy_object(sim, TR_WG_OK);
}

/* WorldGen.CheckCannon WorldGen.cs 35886-35963 (209). */
static int check_cannon(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num, num2 = 0, num3, num4 = 0, num5, k, l, item;
    int flag = 0;
    int rc;
    size_t id;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    num = w->state[id].frame_x / 18;
    while (num >= 4) {
        num2++;
        num -= 4;
    }
    num = i - num;
    num3 = w->state[id].frame_y / 18;
    while (num3 >= 3) {
        num4 += 54;
        num3 -= 3;
    }
    num3 = j - num3;
    num5 = 72 * num2;
    for (k = num; k < num + 4; k++) {
        int32_t num6 = num4;
        int allow;
        for (l = num3; l < num3 + 3; l++) {
            if (!in_array(w, k, l))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || w->state[id].frame_x != num5 || w->state[id].frame_y != num6)
                flag = 1;
            num6 += 18;
        }
        allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num3 + 3);
        if (allow < 0)
            return allow;
        if (!allow && k != num && k != num + 3)
            flag = 1;
        num5 += 18;
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num; k < num + 4; k++)
        for (l = num3; l < num3 + 3; l++) {
            rc = kill_type_cell(sim, k, l, type);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    item = 928;
    if (num2 == 1) item = 1337;
    if (num2 == 2) item = 3369;
    if (num2 == 3 || num2 == 4) item = 3664;
    if (!sim->gen) {
        rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, item);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    sim->destroy_object = false;
    for (k = num; k < num + 4; k++)
        for (l = num3; l < num3 + 3; l++) {
            rc = tr_worldgen_tile_frame(sim, k, l, 0);
            if (rc < 0)
                return rc;
        }
    return TR_WG_OK;
}

/* WorldGen.Check2x2Style WorldGen.cs 37220-37508 for the TileFrame
 * types 96 (cooking pot) and 254 (pumpkin). */
static int check_2x2_style(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num = j, num2, num3, num4 = 0, num5, k, l, frame_x;
    int flag = 0;
    int rc;
    size_t id;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    for (num2 = w->state[id].frame_y / 18; num2 > 1; num2 -= 2)
        ;
    num -= num2;
    num3 = w->state[id].frame_x / 18;
    while (num3 > 1) {
        num3 -= 2;
        num4++;
    }
    num3 = i - num3;
    num5 = num4 * 36;
    for (k = num3; k < num3 + 2; k++) {
        int allow;
        for (l = num; l < num + 2; l++) {
            if (!in_array(w, k, l))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || w->state[id].frame_x != (k - num3) * 18 + num5)
                flag = 1;
        }
        allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num + 2);
        if (allow < 0)
            return allow;
        if (!allow) {
            flag = 1;
        } else if (type == 254) {
            size_t bid = tr_tile_id(w, k, num + 2);
            if (active_at(w, bid)) {
                int32_t t2 = (int32_t)w->tile_type[bid];
                if (t2 != 2 && t2 != 109 && t2 != 477 && t2 != 492)
                    flag = 1;
            }
        }
    }
    if (!flag)
        return TR_WG_OK;
    frame_x = w->state[tr_tile_id(w, i, j)].frame_x;
    sim->destroy_object = true;
    for (k = num3; k < num3 + 2; k++)
        for (l = num; l < num + 2; l++) {
            rc = kill_type_cell(sim, k, l, type);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    if (!sim->gen) {
        rc = TR_WG_OK;
        if (type == 254 && frame_x >= 72) {
            if (frame_x < 108) {
                if (tr_rng_next_max(&sim->gen_rand, 2, 37288u) == 0)
                    rc = tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, 1725,
                                                    tr_rng_next_range(&sim->gen_rand, 1, 3, 37289u));
            } else if (frame_x < 144) {
                rc = tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, 1725,
                                                tr_rng_next_range(&sim->gen_rand, 2, 6, 37293u));
            } else {
                rc = tr_worldgen_new_item_stack(sim, i * 16, j * 16, 32, 32, 1725,
                                                tr_rng_next_range(&sim->gen_rand, 5, 11, 37296u));
                if (rc >= 0 && sim->main_halloween
                    && tr_rng_next_max(&sim->gen_rand, 200, 37297u) == 0)
                    rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, 1799);
            }
        }
        if (type == 96 && (num4 == 0 || num4 == 1))
            rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, num4 == 0 ? 345 : 1791);
        /* WorldGen.cs 37309-37310 (457), 37318-37446 (441), 37448-37506 (468). */
        if (type == 457)
            rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, 3749);
        if (type == 441 || type == 468) {
            static const int16_t k441[52] = {
                3665, 3666, -1, 3667, -1, -1, -1, 3668, 3669, 3670, 3671, 3672, 3673,
                3674, 3675, 3676, 3677, 3678, 3679, 3680, 3681, 3682, 3683, -1, -1, -1,
                -1, -1, 3684, 3685, 3686, 3687, 3688, 3689, 3690, 3691, -1, 3692, -1,
                3693, -1, 3694, 3695, 3696, 3697, 3698, 3699, 3700, 3701, 3702, 3703,
                3704,
            };
            static const int16_t k468[17] = {
                3886, 3887, 3950, 3976, -1, 4164, 4185, 4206, 4227, 4266, 4268, 4585,
                4713, -1, 5167, 5188, 5209,
            };
            int32_t it = -1;
            if (type == 441 && num4 >= 0 && num4 < 52)
                it = k441[num4];
            else if (type == 468 && num4 >= 0 && num4 < 17)
                it = k468[num4];
            if (it != -1)
                rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, it);
        }
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    sim->destroy_object = false;
    for (k = num3 - 1; k < num3 + 3; k++)
        for (l = num - 1; l < num + 3; l++) {
            rc = tr_worldgen_tile_frame(sim, k, l, 0);
            if (rc < 0)
                return rc;
        }
    return TR_WG_OK;
}

/* WorldGen.CheckStinkbugBlocker / AttemptReorientingStinkbugBlocker
 * WorldGen.cs 38733-38766 (630, 631). Framing.GetTileSafely. */
static int check_stinkbug_blocker(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    static const int8_t k_off[4][2] = { {0, 1}, {0, -1}, {1, 0}, {-1, 0} };
    int32_t style = -1, num, k;
    size_t id;

    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    num = w->state[id].frame_x / 18;
    for (k = 0; k < 4 && style == -1; k++) {
        int allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, x + k_off[k][0], y + k_off[k][1]);
        if (allow < 0)
            return allow;
        if (allow)
            style = k;
    }
    if (style == -1 && w->wall_type[id] > 0)
        style = 4;
    if (style > -1) {
        if (style != num)
            w->state[id].frame_x = (int16_t)(style * 18);
        return TR_WG_OK;
    }
    return tr_worldgen_kill_tile(sim, x, y);
}

/* WorldGen.CheckTrapDoor WorldGen.cs 36637-36687 (closed 387 2x1, open
 * 386 2x2) with GetTopLeftAndStyles / CheckTileFrames / CheckTileAnchors
 * (AnchorType.SolidTile). The neighbourhood reframes before destroyObject
 * clears. */
/* WorldGen.CheckTileFrames WorldGen.cs 36813-36824 (frameInc 18). */
static int trapdoor_frames_ok(const tr_world_t *w, int32_t type, int32_t sx, int32_t sy,
                              int32_t wd, int32_t ht, int32_t px, int32_t py)
{
    int32_t a, b;
    for (a = 0; a < wd; a++)
        for (b = 0; b < ht; b++) {
            size_t id;
            if (!in_array(w, sx + a, sy + b))
                return 0;
            id = tr_tile_id(w, sx + a, sy + b);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || w->state[id].frame_x != px * wd * 18 + a * 18
                || w->state[id].frame_y != py * ht * 18 + b * 18)
                return 0;
        }
    return 1;
}

static int trapdoor_anchors_ok(const tr_world_t *w, int32_t sx, int32_t sy, int32_t wd)
{
    /* WorldGen.CheckTileAnchors WorldGen.cs 36826-36849 with (sx, sy, wd, 1,
     * mode 1, SolidTile): left and right. */
    return anchor_valid(w, sx - 1, sy, AG_SOLID_TILE)
        && anchor_valid(w, sx + wd, sy, AG_SOLID_TILE);
}

static int check_trap_door(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num = 0, num2 = 0, px = 0, py = 0, i, j;
    int flag = 0;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (type == 387 || type == 386) {
        int16_t fx = 0, fy = 0;
        num = 2;
        num2 = type == 387 ? 1 : 2;
        if (in_array(w, x, y)) {
            fx = w->state[tr_tile_id(w, x, y)].frame_x;
            fy = w->state[tr_tile_id(w, x, y)].frame_y;
        }
        px = fx / (num * 18);
        py = fy / (num2 * 18);
        x -= fx / 18 % num;
        y -= fy / 18 % num2;
        flag = !trapdoor_frames_ok(w, type, x, y, num, num2, px, py);
        if (type == 387)
            flag = flag || !trapdoor_anchors_ok(w, x, y, num);
        else if (px == 0)
            flag = flag || !trapdoor_anchors_ok(w, x, y + 1, num);
        else if (px == 1)
            flag = flag || !trapdoor_anchors_ok(w, x, y, num);
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (i = x; i < x + num; i++)
        for (j = y; j < y + num2; j++) {
            rc = tr_worldgen_kill_tile(sim, i, j);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    if (!sim->gen) {
        rc = tr_worldgen_tile_break_item(sim, x * 16, y * 16, num * 16, num2 * 16, 3239);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    for (i = x - 1; i < x + num + 1; i++)
        for (j = y - 1; j < y + num2 + 1; j++) {
            rc = tr_worldgen_tile_frame(sim, i, j, 0);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
        }
    return restore_destroy_object(sim, TR_WG_OK);
}

/* WorldGen.CheckProjectilePressurePad + GetPossiblePlacementDirections
 * WorldGen.cs 64542-64627 (442). */
static int ppad_type(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!in_array(w, x, y))
        return -2;
    *id = tr_tile_id(w, x, y);
    return nactive_at(w, *id) ? (int32_t)w->tile_type[*id] : -1;
}

static int ppad_tree(int32_t t)
{
    return t >= 0 && tr_tile_sets_is_atree_trunk(t);
}

static int check_projectile_pressure_pad(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t iu = 0, id_ = 0, il = 0, ir = 0, x0 = 0;
    int32_t up, dn, lf, rt, t5, t6, t7, t8, num, su, sd, sl, sr;
    int can_up = 0, can_left = 0, can_right = 0, can_down = 0, flag;
    size_t me;

    up = ppad_type(w, i, j - 1, &iu);
    dn = ppad_type(w, i, j + 1, &id_);
    lf = ppad_type(w, i - 1, j, &il);
    rt = ppad_type(w, i + 1, j, &ir);
    t5 = ppad_type(w, i - 1, j + 1, &x0);
    t6 = ppad_type(w, i + 1, j + 1, &x0);
    t7 = ppad_type(w, i - 1, j - 1, &x0);
    t8 = ppad_type(w, i + 1, j - 1, &x0);
    if (up == -2 || dn == -2 || lf == -2 || rt == -2 || t5 == -2 || t6 == -2
        || t7 == -2 || t8 == -2 || !in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    su = up >= 0 ? slope_at(w, iu) : 0;
    sd = dn >= 0 ? slope_at(w, id_) : 0;
    sl = lf >= 0 ? slope_at(w, il) : 0;
    sr = rt >= 0 ? slope_at(w, ir) : 0;
    /* Tile.bottomSlope 3/4, topSlope 1/2, leftSlope 2/4, rightSlope 1/3. */
    if (up >= 0 && (su == 3 || su == 4)) up = -1;
    if (dn >= 0 && (half_at(w, id_) || sd == 1 || sd == 2)) dn = -1;
    if (lf >= 0 && !(sl == 0 || sl % 2 != 1)) lf = -1;
    if (rt >= 0 && !(sr == 0 || sr % 2 != 0)) rt = -1;
    if (dn >= 0 && tr_worldgen_tbl_solid(dn)
        && (!tr_tile_sets_main_tile_no_attach(dn) || is_platform(dn))
        && (sd == 3 || sd == 4 || sd == 0) && !half_at(w, id_))
        can_down = 1;
    if (up >= 0 && tr_worldgen_tbl_solid(up)
        && (!tr_tile_sets_main_tile_no_attach(up) || (is_platform(up) && half_at(w, iu)))
        && (su == 1 || su == 2 || su == 0 || half_at(w, iu)))
        can_up = 1;
    if ((lf >= 0 && tr_worldgen_tbl_solid(lf) && !tr_tile_sets_main_tile_no_attach(lf)
         && (sl == 2 || sl == 4 || sl == 0) && !half_at(w, il))
        || (lf >= 0 && tr_tile_sets_is_beam(lf))
        || (ppad_tree(lf) && ppad_tree(t7) && ppad_tree(t5)))
        can_left = 1;
    if ((rt >= 0 && tr_worldgen_tbl_solid(rt) && !tr_tile_sets_main_tile_no_attach(rt)
         && (sr == 1 || sr == 3 || sr == 0) && !half_at(w, ir))
        || (rt >= 0 && tr_tile_sets_is_beam(rt))
        || (ppad_tree(rt) && ppad_tree(t8) && ppad_tree(t6)))
        can_right = 1;
    me = tr_tile_id(w, i, j);
    num = w->state[me].frame_x / 22;
    switch (num) {
    case 0: flag = !can_down; break;
    case 1: flag = !can_up; break;
    case 2: flag = !can_left; break;
    case 3: flag = !can_right; break;
    default: flag = 1; break;
    }
    if (!flag)
        return TR_WG_OK;
    if (can_down) w->state[me].frame_x = 0;
    else if (can_up) w->state[me].frame_x = 22;
    else if (can_left) w->state[me].frame_x = 44;
    else if (can_right) w->state[me].frame_x = 66;
    else return tr_worldgen_kill_tile(sim, i, j);
    return TR_WG_OK;
}

/* WorldGen.CheckMan / CheckWoman WorldGen.cs 31629-31734 (128 drops 498,
 * 269 drops 1989). frameX carries the worn armour slot in hundreds. */
static int check_mannequin(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num, num2, num3, k, l;
    int flag = 0;
    int allow;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    num = i;
    num2 = j - w->state[tr_tile_id(w, i, j)].frame_y / 18;
    for (num3 = w->state[tr_tile_id(w, i, j)].frame_x; num3 >= 100; num3 -= 100)
        ;
    while (num3 >= 36)
        num3 -= 36;
    num -= num3 / 18;
    for (k = 0; k <= 1; k++)
        for (l = 0; l <= 2; l++) {
            int32_t num6;
            size_t id;
            if (!in_array(w, num + k, num2 + l))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, num + k, num2 + l);
            for (num6 = w->state[id].frame_x; num6 >= 100; num6 -= 100)
                ;
            if (num6 >= 36)
                num6 -= 36;
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || w->state[id].frame_y != l * 18 || num6 != k * 18)
                flag = 1;
        }
    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, num, num2 + 3);
    if (allow < 0)
        return allow;
    if (allow) {
        allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, num + 1, num2 + 3);
        if (allow < 0)
            return allow;
    }
    if (!allow)
        flag = 1;
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    if (!sim->gen) {
        rc = tr_worldgen_tile_break_item(sim, i * 16, j * 16, 32, 32, type == 128 ? 498 : 1989);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    for (k = 0; k <= 1; k++)
        for (l = 0; l <= 2; l++) {
            size_t id = tr_tile_id(w, num + k, num2 + l);
            if (active_at(w, id) && (int32_t)w->tile_type[id] == type) {
                rc = tr_worldgen_kill_tile(sim, num + k, num2 + l);
                if (rc < 0)
                    return restore_destroy_object(sim, rc);
            }
        }
    return restore_destroy_object(sim, TR_WG_OK);
}

/* WorldGen.CheckFoodPlatter WorldGen.cs 60228-60250 (520). */
static int check_food_platter(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int allow;
    int rc;

    if (!in_array(sim->world, x, y) || sim->destroy_object)
        return TR_WG_OK;
    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, x, y + 1);
    if (allow < 0)
        return allow;
    if (allow)
        return TR_WG_OK;
    rc = tr_worldgen_food_platter_te(sim, x, y, 0);
    if (rc < 0)
        return rc;
    sim->destroy_object = true;
    if (active_at(sim->world, tr_tile_id(sim->world, x, y))
        && sim->world->tile_type[tr_tile_id(sim->world, x, y)] == 520) {
        rc = tr_worldgen_kill_tile(sim, x, y);
        if (rc < 0)
            return restore_destroy_object(sim, rc);
    }
    rc = tr_worldgen_food_platter_te(sim, x, y, 1);
    return restore_destroy_object(sim, rc < 0 ? rc : TR_WG_OK);
}

/* Framing.SelfFrame8Way Framing.cs 221-317 (gemsparks 255-268). The
 * lookup tables are Framing.Initialize (Framing.cs 40-96): blockType ->
 * BlockStyle (top, bottom, left, right) and the 8-way mask -> three
 * (frameX, frameY) cells in 18 px units ({-1} where Initialize sets none). */
static const uint8_t k_block_style[6][4] = {
    { 1, 1, 1, 1 }, { 0, 1, 1, 1 }, { 0, 1, 1, 0 },
    { 0, 1, 0, 1 }, { 1, 0, 1, 0 }, { 1, 0, 0, 1 },
};

static int sf8_lookup(int32_t mask, int32_t fn, int32_t *fx, int32_t *fy)
{
    static const int16_t k[][7] = {
        { 0, 9, 3, 10, 3, 11, 3 }, { 1, 6, 3, 7, 3, 8, 3 }, { 2, 12, 0, 12, 1, 12, 2 },
        { 3, 15, 2, 15, 2, 15, 2 }, { 4, 9, 0, 9, 1, 9, 2 }, { 5, 13, 2, 13, 2, 13, 2 },
        { 6, 6, 4, 7, 4, 8, 4 }, { 7, 14, 2, 14, 2, 14, 2 }, { 8, 6, 0, 7, 0, 8, 0 },
        { 9, 5, 0, 5, 1, 5, 2 }, { 10, 15, 0, 15, 0, 15, 0 }, { 11, 15, 1, 15, 1, 15, 1 },
        { 12, 13, 0, 13, 0, 13, 0 }, { 13, 13, 1, 13, 1, 13, 1 }, { 14, 14, 0, 14, 0, 14, 0 },
        { 15, 14, 1, 14, 1, 14, 1 }, { 19, 1, 4, 3, 4, 5, 4 }, { 23, 16, 3, 16, 3, 16, 3 },
        { 27, 17, 0, 17, 0, 17, 0 }, { 31, 13, 4, 13, 4, 13, 4 }, { 37, 0, 4, 2, 4, 4, 4 },
        { 39, 17, 3, 17, 3, 17, 3 }, { 45, 16, 0, 16, 0, 16, 0 }, { 47, 12, 4, 12, 4, 12, 4 },
        { 55, 1, 2, 2, 2, 3, 2 }, { 63, 6, 2, 7, 2, 8, 2 }, { 74, 1, 3, 3, 3, 5, 3 },
        { 75, 17, 1, 17, 1, 17, 1 }, { 78, 16, 2, 16, 2, 16, 2 }, { 79, 13, 3, 13, 3, 13, 3 },
        { 91, 4, 0, 4, 1, 4, 2 }, { 95, 11, 0, 11, 1, 11, 2 }, { 111, 17, 4, 17, 4, 17, 4 },
        { 127, 14, 3, 14, 3, 14, 3 }, { 140, 0, 3, 2, 3, 4, 3 }, { 141, 16, 1, 16, 1, 16, 1 },
        { 142, 17, 2, 17, 2, 17, 2 }, { 143, 12, 3, 12, 3, 12, 3 }, { 159, 16, 4, 16, 4, 16, 4 },
        { 173, 0, 0, 0, 1, 0, 2 }, { 175, 10, 0, 10, 1, 10, 2 }, { 191, 15, 3, 15, 3, 15, 3 },
        { 206, 1, 0, 2, 0, 3, 0 }, { 207, 6, 1, 7, 1, 8, 1 }, { 223, 14, 4, 14, 4, 14, 4 },
        { 239, 15, 4, 15, 4, 15, 4 }, { 255, 1, 1, 2, 1, 3, 1 },
    };
    size_t n;

    for (n = 0; n < sizeof(k) / sizeof(k[0]); n++) {
        if (k[n][0] != mask)
            continue;
        if (fn < 0 || fn > 2)
            return 0;
        *fx = k[n][1 + 2 * fn] * 18;
        *fy = k[n][2 + 2 * fn] * 18;
        return 1;
    }
    return 0;
}

static int sf8_blend(int32_t my, int32_t other)
{
    /* Framing.WillItBlend Framing.cs 203-212. */
    if (tr_tile_sets_forced_dirt_merging(my) && other == 0)
        return 1;
    if (tr_tile_sets_main_tile_brick(my) && tr_tile_sets_main_tile_brick(other))
        return 1;
    return tr_tile_sets_gemspark_framing_types(other) == tr_tile_sets_gemspark_framing_types(my);
}

/* GetTileSafely + active + WillItBlend; returns the neighbour's style or
 * NULL. Out-of-world reads a fresh (inactive) tile. */
static const uint8_t *sf8_neighbor(const tr_world_t *w, int32_t my, int32_t x, int32_t y)
{
    size_t nid;

    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return NULL;
    nid = tr_tile_id(w, x, y);
    if (!(w->state[nid].bits & TR_STATE_ACTIVE) || !sf8_blend(my, (int32_t)w->tile_type[nid]))
        return NULL;
    return k_block_style[block_type_at(w, nid)];
}

static int self_frame_8way(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int reset_frame)
{
    tr_world_t *w = sim->world;
    size_t id = tr_tile_id(w, i, j);
    int32_t my = (int32_t)w->tile_type[id];
    const uint8_t *c = k_block_style[block_type_at(w, id)];
    static const uint8_t k_none[4] = { 0, 0, 0, 0 };
    const uint8_t *s2 = k_none, *s3 = k_none, *s4 = k_none, *s5 = k_none;
    const uint8_t *d;
    int32_t num = 0;
    int32_t fx;
    int32_t fy;
    enum { T = 0, B = 1, L = 2, R = 3 };

    if (!(w->state[id].bits & TR_STATE_ACTIVE))
        return TR_WG_OK;
    if (c[T] && (d = sf8_neighbor(w, my, i, j - 1)) != NULL && d[B]) {
        num |= 1;
        s2 = d;
    }
    if (c[L] && (d = sf8_neighbor(w, my, i - 1, j)) != NULL && d[R]) {
        num |= 2;
        s3 = d;
    }
    if (c[R] && (d = sf8_neighbor(w, my, i + 1, j)) != NULL && d[L]) {
        num |= 4;
        s4 = d;
    }
    if (c[B] && (d = sf8_neighbor(w, my, i, j + 1)) != NULL && d[T]) {
        num |= 8;
        s5 = d;
    }
    if (s2[L] && s3[T] && (d = sf8_neighbor(w, my, i - 1, j - 1)) != NULL && d[R] && d[B])
        num |= 0x10;
    if (s2[R] && s4[T] && (d = sf8_neighbor(w, my, i + 1, j - 1)) != NULL && d[L] && d[B])
        num |= 0x20;
    if (s5[L] && s3[B] && (d = sf8_neighbor(w, my, i - 1, j + 1)) != NULL && d[R] && d[T])
        num |= 0x40;
    if (s5[R] && s4[B] && (d = sf8_neighbor(w, my, i + 1, j + 1)) != NULL && d[L] && d[T])
        num |= 0x80;
    if (reset_frame)
        set_frame_number(w, id, tr_rng_next_range(&sim->gen_rand, 0, 3, SITE_TF_SELF_FRAME_8WAY));
    /* selfFrame8WayLookup[num] is null for masks Initialize skips: C#
     * throws NullReferenceException there. */
    if (!sf8_lookup(num, frame_number_at(w, id), &fx, &fy))
        return TR_WG_CS_EXCEPTION;
    w->state[id].frame_x = (int16_t)fx;
    w->state[id].frame_y = (int16_t)fy;
    dirty_id(w, id);
    return TR_WG_OK;
}

/* TEDisplayDoll / TEHatRack / TEWeaponsRack / TETeleportationPylon
 * .Framing_CheckTile (TEDisplayDoll.cs 166-209, TEHatRack.cs 150-187,
 * TEWeaponsRack.cs 109-153, TETeleportationPylon.cs 75-114): the intact
 * check. Breaking one (TE Kill, the item drop, KillTile of the rest) is
 * not ported and fails closed. */
static int check_te_object(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t wd = type == 470 ? 2 : 3;
    int32_t ht = type == 470 ? 3 : (type == 471 ? 3 : 4);
    int32_t x0;
    int32_t y0;
    int32_t a;
    int32_t b;
    int broken = 0;
    size_t id;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_ERR_UNIMPLEMENTED;
    id = tr_tile_id(w, i, j);
    x0 = i - w->state[id].frame_x / 18 % wd;
    y0 = j - w->state[id].frame_y / 18 % ht;
    for (a = x0; a < x0 + wd; a++) {
        for (b = y0; b < y0 + ht; b++) {
            size_t q;
            if (!in_array(w, a, b))
                return TR_WG_CS_EXCEPTION;
            q = tr_tile_id(w, a, b);
            if (!active_at(w, q) || w->tile_type[q] != type
                || (type == 471 && w->wall_type[q] == 0))
                broken = 1;
        }
    }
    if (type != 471)
        for (a = x0; a < x0 + wd; a++)
            if (!tr_worldgen_solid_tile_allow_bottom_slope(sim, a, y0 + ht))
                broken = 1;
    if (!broken)
        return TR_WG_OK;
    {
        int32_t item;
        int32_t call_fx = w->state[tr_tile_id(w, i, j)].frame_x;
        int rc;

        if (type == 471) {
            /* TEWeaponsRack.Framing_CheckTile 133-152: a held item is
             * dropped first (not ported), then KillTile, the rack item, Kill. */
            int held = tr_worldgen_te_kill(sim, x0, y0, 2 | 0x100);
            if (held < 0)
                return held;
            if (held > 0) {
                fprintf(stderr, "UNIMP TEWeaponsRack.DropItem x=%d y=%d\n", (int)x0, (int)y0);
                fflush(stderr);
                return TR_WG_ERR_UNIMPLEMENTED;
            }
            sim->destroy_object = true;
            for (a = x0; a < x0 + wd; a++)
                for (b = y0; b < y0 + ht; b++)
                    if (in_array(w, a, b) && active_at(w, tr_tile_id(w, a, b))
                        && w->tile_type[tr_tile_id(w, a, b)] == 471) {
                        rc = tr_worldgen_kill_tile(sim, a, b);
                        if (rc < 0)
                            return restore_destroy_object(sim, rc);
                    }
            rc = tr_worldgen_new_item_stack(sim, x0 * 16, y0 * 16, 48, 48, 2699, 1);
            if (rc < 0)
                return restore_destroy_object(sim, rc);
            rc = tr_worldgen_te_kill(sim, x0, y0, 2);
            return restore_destroy_object(sim, rc);
        }
        /* TEDisplayDoll 191-208 / TEHatRack 175-186 / TETeleportationPylon
         * 101-113: Kill, the item, then KillTile of the rest. */
        rc = tr_worldgen_te_kill(sim, x0, y0, type == 470 ? 0 : (type == 475 ? 1 : 4));
        if (rc < 0)
            return rc;
        if (type == 470)
            item = call_fx / 72 != 1 ? 498 : 1989;
        else if (type == 475)
            item = 3977;
        else {
            static const int16_t k_pylon_item[9] = { 4876, 4875, 4916, 4917, 4918, 4919,
                                                      4920, 4921, 4951 };
            int32_t st = call_fx / 54;
            item = (st >= 0 && st < 9) ? k_pylon_item[st] : 4876;
        }
        rc = tr_worldgen_new_item_stack(sim, x0 * 16, y0 * 16, wd * 16, ht * 16, item, 1);
        if (rc < 0)
            return rc;
        sim->destroy_object = true;
        for (a = x0; a < x0 + wd; a++)
            for (b = y0; b < y0 + ht; b++)
                if (in_array(w, a, b) && active_at(w, tr_tile_id(w, a, b))
                    && w->tile_type[tr_tile_id(w, a, b)] == type) {
                    rc = tr_worldgen_kill_tile(sim, a, b);
                    if (rc < 0)
                        return restore_destroy_object(sim, rc);
                }
        return restore_destroy_object(sim, TR_WG_OK);
    }
}

static int tile_frame_inner(tr_worldgen_sim_t *sim, tr_tile_frame_ctx_t *ctx,
                            int32_t i, int32_t j, int reset_frame,
                            int no_break)
{
    tr_world_t *w;
    size_t id;
    int rc;
    int32_t num;
    int32_t n;
    int32_t up_left = -1, up = -1, up_right = -1, left = -1, right = -1;
    int32_t down_left = -1, down = -1, down_right = -1;
    int32_t rx = -1, ry = -1;
    int16_t old_x, old_y;
    int flag = 0;
    int32_t sl;
    int center_invis;
    int mx;
    int my;

    w = sim->world;
    mx = max_x(sim);
    my = max_y(sim);
    /* WorldGen.cs 60258: Main.tile[i, j] != null is in_array. */
    if (!(i > 5 && j > 5 && i < mx - 5 && j < my - 5))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    /* WorldGen.cs 60259 SkipFramingBecauseOfGen. Frame-important plants
     * and moss 184 still enter their Check* while generatingWorld. */
    /* Nested TileFrame/KillTile write through this body, not the tick
     * wrapper, so mark the center here for incremental tile digests. */
    tr_tick_dirty_xy(i, j);
    if (tr_worldgen_skip_framing_because_of_gen(sim)
        && !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))
        return TR_WG_OK;

    if (!active_at(w, id)) {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        clear_block_paint(w, id);
        w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    }

    /* WorldGen.cs 60270. noLiquidCheck is false during registered passes. */
    if (w->liquid[id].amount > 0) {
        rc = tr_worldgen_add_water(sim, i, j);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
    }

    if (!active_at(w, id))
        return TR_WG_OK;

    /* WorldGen.cs 60277. SquareTileFrame leaves noBreak false so plants
     * and moss 184 run their Check*. WorldGen.Reframe passes true. */
    if (no_break && tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id])
        && !tr_tile_sets_torch((int32_t)w->tile_type[id]))
        return TR_WG_OK;

    num = (int32_t)w->tile_type[id];
    if (!is_supported_frame_center(num)) {
        fprintf(stderr, "UNIMP frame-center type=%d x=%d y=%d\n", (int)num,
                (int)i, (int)j);
        fflush(stderr);
        return TR_WG_ERR_UNIMPLEMENTED;
    }

    if (tr_tile_is_stone(num))
        num = TR_TILE_CORE_STONE;
    if (num == 668)
        num = 0;

    /* WorldGen.cs 60281-60317: frame-important tiles dispatch to their
     * Check* (lily pad, cattail, underwater plant, bamboo, torch, pressure
     * pad, ...) below. */
    if (tr_worldgen_tbl_frame_important(num)) {
        if (is_platform(num))
            return frame_platform(sim, i, j);
        switch (num) {
        case 380: {
            /* Planter box. WorldGen.cs 60573-60622: left/right neighbours,
             * stone reads as 1, non-solid as none. */
            int32_t n2 = -1, n3 = -1, fx;
            if (!in_array(w, i - 1, j - 1) || !in_array(w, i + 1, j + 1))
                return TR_WG_OK;
            if (active_at(w, tr_tile_id(w, i - 1, j))) {
                int32_t t = (int32_t)w->tile_type[tr_tile_id(w, i - 1, j)];
                n3 = tr_tile_is_stone(t) ? 1 : t;
            }
            if (active_at(w, tr_tile_id(w, i + 1, j))) {
                int32_t t = (int32_t)w->tile_type[tr_tile_id(w, i + 1, j)];
                n2 = tr_tile_is_stone(t) ? 1 : t;
            }
            if (n2 >= 0 && !tr_worldgen_tbl_solid(n2))
                n2 = -1;
            if (n3 >= 0 && !tr_worldgen_tbl_solid(n3))
                n3 = -1;
            if (n3 == num && n2 == num)
                fx = 18;
            else if (n3 == num && n2 != num)
                fx = 36;
            else if (n3 != num && n2 == num)
                fx = 0;
            else
                fx = 54;
            w->state[id].frame_x = (int16_t)fx;
            return TR_WG_OK;
        }
        case 5:
            return check_tree(sim, ctx, i, j, 0);
        case 72: {
            /* WorldGen.cs 61101-61134 mushroom stem. */
            int32_t num6 = -1;
            int32_t num7 = -1;
            int32_t fn;

            if (in_array(w, i, j - 1) && active_at(w, tr_tile_id(w, i, j - 1)))
                num7 = (int32_t)w->tile_type[tr_tile_id(w, i, j - 1)];
            if (in_array(w, i, j + 1) && active_at(w, tr_tile_id(w, i, j + 1)))
                num6 = (int32_t)w->tile_type[tr_tile_id(w, i, j + 1)];
            if (num6 != num && num6 != 70) {
                rc = tr_worldgen_kill_tile(sim, i, j);
                if (rc < 0)
                    return rc;
            } else if (num7 != num && w->state[id].frame_x == 0) {
                fn = tr_rng_next_max(&sim->gen_rand, 3, SITE_TF_MUSHROOM_STEM);
                set_frame_number(w, id, fn);
                if (fn == 0) {
                    w->state[id].frame_x = 18;
                    w->state[id].frame_y = 0;
                }
                if (fn == 1) {
                    w->state[id].frame_x = 18;
                    w->state[id].frame_y = 18;
                }
                if (fn == 2) {
                    w->state[id].frame_x = 18;
                    w->state[id].frame_y = 36;
                }
            }
            return TR_WG_OK;
        }
        case 323:
            return tr_worldgen_check_palm_tree(sim, i, j);
        case 583:
        case 584:
        case 585:
        case 586:
        case 587:
        case 588:
        case 589:
            return tr_worldgen_check_tree_with_settings(sim, i, j,
                                                        TR_WG_TREE_GROUND_GEM);
        case 596:
        case 616:
            return tr_worldgen_check_tree_with_settings(
                sim, i, j, TR_WG_TREE_GROUND_VANITY);
        case 634:
            return tr_worldgen_check_tree_with_settings(sim, i, j,
                                                        TR_WG_TREE_GROUND_ASH);
        case 3:
        case 24:
        case 61:
        case 71:
        case 73:
        case 74:
        case 110:
        case 113:
        case 201:
        case 637:
            return plant_check(sim, i, j);
        case 184:
            return frame_moss_184(sim, i, j);
        case 4:
            return check_torch(sim, i, j);
        case 136:
            return check_switch_136(sim, i, j);
        case 129:
        case 149:
            return check_crystal_129(sim, i, j);
        case 10:
            return check_door_closed(sim, i, j, num);
        case 11:
            return check_door_open(sim, i, j, num);
        case 13:
        case 33:
        case 49:
        case 50:
        case 78:
        case 174:
        case 372:
        case 646:
            return check_on_table_1x1(sim, i, j, num);
        case 14:
        case 17:
        case 26:
        case 86:
        case 87:
        case 88:
        case 89:
        case 114:
        case 133:
        case 215:
        case 217:
        case 218:
        case 244:
        case 285:
        case 286:
        case 298:
        case 299:
        case 310:
        case 339:
        case 361:
        case 362:
        case 363:
        case 364:
        case 377:
        case 469:
        case 538:
        case 391: case 392: case 393: case 394: case 405: case 552: case 555: case 556:
            /* WorldGen.cs 60848-60865 then 61223 goto case 14, Check3x2 at
             * 61254: 391-394 and the 405 group. */
            return check_3x2_general(sim, i, j, num);
        case 15:
        case 20:
        case 216:
        case 338:
        case 390:
        case 493:
        case 497:
        case 590:
        case 595:
        case 615:
            /* WorldGen.cs 60822-60836 (20 via TileID.Sets.TreeSapling). */
            return check_1x2(sim, i, j, num);
        case 16:
        case 18:
        case 29:
        case 103:
        case 134:
        case 462:
        case 649:
            return check_2x1(sim, i, j, num);
        case 21:
        case 467:
            return check_chest(sim, i, j, num);
        case 27:
            return check_sunflower(sim, i, j, num);
        case 28:
        case 653:
            return check_pot(sim, i, j, num);
        case 233:
        case 236:
        case 238:
            return check_jungle_plant(sim, i, j, num);
        case 34:
        case 454:
            return check_chand(sim, i, j, num);
        case 42:
        case 270:
        case 271:
        case 572:
        case 581:
        case 660:
            return check_1x2_top(sim, i, j, num);
        case 77:
        case 186:
        case 187:
        case 488:
        /* Rubblemaker fakes 647 / 648 / 651 share the 488 arm (WorldGen.cs 60853-60856
         * break to Check3x2). */
        case 647:
        case 648:
        case 651:
            return tr_worldgen_check_3x2(sim, i, j, num);
        case 185:
            return check_pile(sim, i, j);
        case 106:
        case 212:
        case 219:
        case 220:
        case 228:
        case 231:
        case 243:
        case 247:
        case 283:
        case 300:
        case 301:
        case 302:
        case 303:
        case 304:
        case 305:
        case 306:
        case 307:
        case 308:
        case 354:
        case 355:
        case 455:
        case 642:
        case 406:
        case 412:
        case 452:
        case 491:
        case 499:
            /* WorldGen.cs 60821 and 61252-61270 TileFrame Check3x3.
             * 354/355/406/412/452/455/491/499/642 goto case 106. */
            return check_3x3(sim, i, j, num);
        case 373:
        case 374:
        case 375:
        case 461:
            /* WorldGen.cs 60399 skips 461 into 61290-61298 with 373-375. */
            return check_drip(sim, i, j);
        case 79:
        case 90:
        case 487:
            return check_4x2(sim, i, j, num);
        case 91:
            return check_banner(sim, i, j, num);
        case 92:
        case 93:
        case 453:
            return check_1xX(sim, i, j, num);
        case 94:
        case 95:
        case 97:
        case 98:
        case 99:
        case 100:
        case 125:
        case 126:
        case 132:
        case 138:
        case 142:
        case 143:
        case 173:
        case 282:
        case 287:
        case 288:
        case 289:
        case 290:
        case 291:
        case 292:
        case 293:
        case 294:
        case 295:
        case 319:
        case 335:
        case 411:
        case 484:
        case 490:
        case 564:
        case 565:
        case 594:
        case 621:
        case 622:
        case 664:
        case 665:
        case 360: case 505: case 521: case 522: case 523: case 524: case 525: case 526:
        case 527: case 543: case 568: case 569: case 570: case 580: case 598: case 620:
        case 652: case 654:
            /* WorldGen.cs 60961-60980: this group breaks out to goto case 132
             * (61193), Check2x2 at 61209. */
            return check_2x2(sim, i, j, num);
        case 101:
        case 102:
        case 463:
        case 617:
            return check_3x4(sim, i, j, num);
        case 104:
        case 105:
        case 207:
        case 320:
        case 337:
        case 349:
        case 356:
        case 378:
        case 410:
        case 456:
        case 465:
        case 480:
        case 489:
        case 506:
        case 509:
        case 531:
        case 545:
        case 560:
        case 591:
        case 592:
        case 657:
        case 658:
        case 663:
            return check_2xX(sim, i, j, num);
        case 165:
            return check_tight(sim, i, j);
        case 178:
            return check_exposed_gem(sim, i, j);
        case 237:
            return tr_worldgen_check_3x2(sim, i, j, num);
        case 485:
            return check_super_485(sim, i, j);
        case 35:
        case 139:
            return check_mb(sim, i, j, num);
        case 235:
            return check_3x1(sim, i, j, num);
        case 579:
            return check_rock_golem_head(sim, i, j);
        case 476:
        case 494:
            return check_golf_1x1(sim, i, j);
        case 567:
            return check_gnome(sim, i, j);
        case 171:
            return check_xmas_tree(sim, i, j);
        case 209:
            return check_cannon(sim, i, j, num);
        case 96:
        case 254:
        case 441: /* BasicChestFake and 457: WorldGen.cs 60947 goto case 254 */
        case 457:
        case 468:
            return check_2x2_style(sim, i, j, num);
        case 630:
        case 631:
            return check_stinkbug_blocker(sim, i, j);
        case 386:
        case 387:
            return check_trap_door(sim, i, j, num);
        case 442:
            return check_projectile_pressure_pad(sim, i, j);
        case 128:
        case 269:
            return check_mannequin(sim, i, j, num);
        case 520:
            return check_food_platter(sim, i, j);
        case 464:
        case 466:
            return check_5x4(sim, i, j, num);
        case 547:
        case 623:
            return check_tall(sim, i, j, num, 2, 5, 80);
        case 613:
            return check_tall(sim, i, j, num, 3, 5, 90);
        case 548:
        case 614:
            return check_tall(sim, i, j, num, 3, 6, 96);
        case 275: case 276: case 277: case 278: case 279: case 280: case 281:
        case 296: case 297: case 309: case 358: case 359: case 413: case 414:
        case 542: case 550: case 551: case 553: case 554: case 558: case 559:
        case 599: case 600: case 601: case 602: case 603: case 604: case 605:
        case 606: case 607: case 608: case 609: case 610: case 611: case 612:
        case 632: case 640: case 643: case 644: case 645:
            /* Critter cages. Check6x3's drop list names every 6x3 type. */
            return check_6x3(sim, i, j, num);
        case 36:
        case 135:
        case 141:
        case 144:
        case 210:
        case 239:
        case 428:
        case 593:
        case 624:
        case 650:
        case 656:
            /* WorldGen.cs 60856-60869. */
            return check_1x1(sim, i, j, num);
        case 419:
        case 420:
        case 423:
        case 424:
        case 429:
        case 445:
            /* WorldGen.cs TileFrame -> CheckLogicTiles. */
            return check_logic_tiles(sim, i, j, num);
        case 137:
            /* WorldGen.cs TileFrame has no Check* for dart traps 137. */
            return TR_WG_OK;
        case 443:
            return check_super_443(sim, i, j);
        case 444:
            return check_super_444(sim, i, j);
        case 12:
        case 31:
        case 639:
            return check_orb(sim, i, j, num);
        case 240:
        case 440:
            return check_wall_multitile(sim, i, j, 3, 3);
        case 245:
            return check_wall_multitile(sim, i, j, 2, 3);
        case 246:
            return check_wall_multitile(sim, i, j, 3, 2);
        case 241:
            return check_wall_multitile(sim, i, j, 4, 3);
        case 242:
            return check_wall_multitile(sim, i, j, 6, 4);
        case 82:
        case 83:
        case 84:
            return check_alch(sim, i, j);
        case 388:
        case 389:
            return check_tall_gate(sim, i, j, num);
        case 518:
            return tr_worldgen_check_lily_pad(sim, i, j);
        case 519:
            return tr_worldgen_check_cat_tail(sim, i, j);
        case 549:
            return tr_worldgen_check_underwater_plant(sim, 549, i, j);
        case 571:
            return tr_worldgen_check_bamboo(sim, i, j);
        case 227:
            return check_dye(sim, i, j);
        case 314: {
            int frc;
            size_t nid;

            /* WorldGen.cs 60560-60570 Minecart.FrameTrack then rope neighbors. */
            frc = tr_worldgen_minecart_frame_track(sim, i, j, 0, 0);
            if (frc < 0)
                return frc;
            if (in_array(w, i, j - 1)) {
                nid = tr_tile_id(w, i, j - 1);
                if (tr_tile_sets_main_tile_rope((int32_t)w->tile_type[nid])) {
                    frc = tr_worldgen_tile_frame(sim, i, j - 1, 0);
                    if (frc < 0)
                        return frc;
                }
            }
            if (in_array(w, i, j + 1)) {
                nid = tr_tile_id(w, i, j + 1);
                if (tr_tile_sets_main_tile_rope((int32_t)w->tile_type[nid])) {
                    frc = tr_worldgen_tile_frame(sim, i, j + 1, 0);
                    if (frc < 0)
                        return frc;
                }
            }
            return TR_WG_OK;
        }
        case 55:
        case 85:
        case 395:
        case 425:
        case 510:
        case 511:
        case 573:
            return check_sign(sim, i, j, num);
        case 334:
            return check_weapons_rack(sim, i, j);
        case 470:
        case 471:
        case 475:
        case 597:
            return check_te_object(sim, i, j, num);
        case 529:
            return check_sea_oat_frame(sim, i, j);
        case 324:
            return check_seashell(sim, i, j);
        case 530:
            return check_oasis_plant(sim, i, j);
        case 81:
            return check_coral(sim, i, j);
        default:
            /* WorldGen.cs 61096-61098: Main.tileAlch types CheckAlch. */
            if (tr_tile_sets_main_tile_alch(num))
                return check_alch(sim, i, j);
            /* WorldGen.cs 60300-61305 dispatch the other frameImportant
             * types to their Check* helpers (trees, doors, chests, signs,
             * 3x3, 6x3, ...). Those are not ported yet: fail closed. */
            fprintf(stderr, "UNIMP TileFrame type=%d x=%d y=%d\n", (int)num,
                    (int)i, (int)j);
            fflush(stderr);
            return TR_WG_ERR_UNIMPLEMENTED;
        }
    }
    /* WorldGen.cs 61305 / 64406: 255-268 (gemsparks) frame with
     * Framing.SelfFrame8Way and return; 385/446/447/448 break out of the
     * merge switch at 61314-61320 to the same call (SelfFrame8Way 64415). */
    if ((num >= 255 && num <= 268) || num == 385 || (num >= 446 && num <= 448))
        return self_frame_8way(sim, i, j, reset_frame);
    /* WorldGen.cs 61517-61526: non-solid cactus 80 is CactusFrame. */
    if (num == 80)
        return cactus_frame(sim, ctx, i, j);
    if (num == 49)
        return TR_WG_ERR_UNIMPLEMENTED;
    /* Vines (52/62/115/205/382/528/636/638) take the merge-tile path, then
     * vine_post_frame (WorldGen.cs 64300-64374). */
    old_x = w->state[id].frame_x;
    old_y = w->state[id].frame_y;

    /* WorldGen.cs 61313-61415: read the eight neighbours (tileStone maps
     * to 1) and set up the merge tests for a non-frame-important tile. */
    rc = neighbor_id(w, i, j - 1, &up);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i, j + 1, &down);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i - 1, j, &left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i + 1, j, &right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i - 1, j - 1, &up_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i + 1, j - 1, &up_right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i - 1, j + 1, &down_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i + 1, j + 1, &down_right);
    if (rc != TR_WG_OK)
        return rc;

    sl = slope_xy(w, i - 1, j);
    if (sl == 1 || sl == 3)
        left = -1;
    sl = slope_xy(w, i + 1, j);
    if (sl == 2 || sl == 4)
        right = -1;
    sl = slope_xy(w, i, j - 1);
    if (sl == 3 || sl == 4)
        up = -1;
    sl = slope_xy(w, i, j + 1);
    if (sl == 1 || sl == 2)
        down = -1;

    sl = slope_at(w, id);
    if (sl == 2) {
        up = -1;
        left = -1;
    }
    if (sl == 1) {
        up = -1;
        right = -1;
    }
    if (sl == 4) {
        down = -1;
        left = -1;
    }
    if (sl == 3) {
        down = -1;
        right = -1;
    }

    /* WorldGen.cs 61388-61432: Dirt then brick TileMergeAttempt before 165
     * and half-brick masking, so a half ice/snow/162 still merges brick
     * neighbors as num. */
    merge_eight_dirt(0, &up, &down, &left, &right, &up_left, &up_right,
                     &down_left, &down_right);
    merge_brick_for_frame(num, &up, &down, &left, &right, &up_left, &up_right,
                          &down_left, &down_right);

    /* WorldGen.cs 61437-61451. TileID.Sets.Stone includes ebonstone 25,
     * pearlstone 117, and crimstone 203, not only type 1. */
    if ((tr_tile_sets_stone(num) || is_moss(num)) && down == 165) {
        int16_t fy_down = frame_y_xy(w, i, j + 1);

        if (fy_down == 72 || fy_down == 0)
            down = num;
    }
    if ((tr_tile_sets_stone(num) || is_moss(num)) && up == 165) {
        int16_t fy_up = frame_y_xy(w, i, j - 1);

        if (fy_up == 90 || fy_up == 54)
            up = num;
    }
    if (num == TR_TILE_HIVE) {
        if (down == 165)
            down = num;
        if (up == 165)
            up = num;
    }
    if ((is_ice(num) || num == TR_TILE_SNOW) && down == 165)
        down = num;

    if ((sl == 1 || sl == 2) && down > -1 && !is_platform(down))
        down = num;
    if (up > -1 && (slope_xy(w, i, j - 1) == 1 || slope_xy(w, i, j - 1) == 2)
        && !is_platform(up))
        up = num;
    if ((sl == 3 || sl == 4) && up > -1 && !is_platform(up))
        up = num;
    if (down > -1 && (slope_xy(w, i, j + 1) == 3 || slope_xy(w, i, j + 1) == 4)
        && !is_platform(down))
        down = num;

    /* WorldGen.cs 61480-61486: wooden beam 124 treats solid non-platform
     * neighbors above/below as the same type so the beam connects. */
    if (num == 124) {
        int solid;

        if (up > -1 && !is_platform(up)) {
            solid = tr_worldgen_tile_solid(sim, up);
            if (solid < 0) {
                fprintf(stderr, "UNIMP solid-up type=%d up=%d x=%d y=%d\n",
                        (int)num, (int)up, (int)i, (int)j);
                fflush(stderr);
                return TR_WG_ERR_UNIMPLEMENTED;
            }
            if (solid)
                up = num;
        }
        if (down > -1 && !is_platform(down)) {
            solid = tr_worldgen_tile_solid(sim, down);
            if (solid < 0) {
                fprintf(stderr, "UNIMP solid-down type=%d down=%d x=%d y=%d\n",
                        (int)num, (int)down, (int)i, (int)j);
                fflush(stderr);
                return TR_WG_ERR_UNIMPLEMENTED;
            }
            if (solid)
                down = num;
        }    }

    if (half_xy(w, i, j - 1) && up > -1 && !is_platform(up))
        up = num;
    if (half_xy(w, i - 1, j) && left > -1) {
        if (half_at(w, id))
            left = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, i - 1, j)] != num)
            left = -1;
    }
    if (half_xy(w, i + 1, j) && right > -1) {
        if (half_at(w, id))
            right = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, i + 1, j)] != num)
            right = -1;
    }
    if (half_at(w, id)) {
        if (left != num)
            left = -1;
        if (right != num)
            right = -1;
        up = -1;
    }
    if (half_xy(w, i, j + 1))
        down = -1;

    if (is_dirt_set(num)) {
        if ((dirt_cardinal_needs_frame(up) && !is_supported_frame_center(up))
            || (dirt_cardinal_needs_frame(down)
                && !is_supported_frame_center(down))
            || (dirt_cardinal_needs_frame(left)
                && !is_supported_frame_center(left))
            || (dirt_cardinal_needs_frame(right)
                && !is_supported_frame_center(right))) {
            fprintf(stderr,
                    "UNIMP dirt-cardinal type=%d u=%d d=%d l=%d r=%d x=%d y=%d\n",
                    (int)num, (int)up, (int)down, (int)left, (int)right,
                    (int)i, (int)j);
            fflush(stderr);
            return TR_WG_ERR_UNIMPLEMENTED;
        }
    }

    ctx->merge_up = false;
    ctx->merge_down = false;
    ctx->merge_left = false;
    ctx->merge_right = false;
    ctx->merge_assigned = 1;
    if (reset_frame) {
        n = tr_rng_next_range(&sim->gen_rand, 0, 3, SITE_TF_FRAME_NUMBER);
        set_frame_number(w, id, n);
    } else {
        n = frame_number_at(w, id);
    }

    /* WorldGen.cs 61542-61566. tileLargeFrames==1 overwrites the local
     * num27 from (j%4, i%3); the Next(0,3) draw and stored frameNumber
     * stay. Smooth marble 357 uses this table. */
    if (tr_tile_sets_main_tile_large_frames(num) == 1) {
        static const int32_t k_large1[4][3] = {
            {2, 4, 2},
            {1, 3, 1},
            {2, 2, 4},
            {1, 1, 3}
        };

        n = k_large1[(uint32_t)j % 4u][(uint32_t)i % 3u] - 1;
    }
    /* WorldGen.cs 61569-61572. */
    if (tr_tile_sets_main_tile_large_frames(num) == 2)
        n = (int32_t)((uint32_t)i % 2u) + (int32_t)((uint32_t)j % 2u) * 2;

    /* WorldGen.cs 61575-61579 BlendAll <-> BlockMergesWithMergeAllBlock.
     * 357 is BlendAll; 367 is a solid merge-all neighbor. Without this,
     * a marble cave house frames 357 against leftover 367. */
    if (!tr_tile_sets_main_tile_rope(num)
        && tr_tile_sets_block_merges_with_merge_all_block(num))
        merge_eight_set(num, tr_tile_sets_main_tile_blend_all, &up, &down,
                        &left, &right, &up_left, &up_right, &down_left,
                        &down_right);
    if (tr_tile_sets_main_tile_blend_all(num))
        merge_eight_set(num, tr_tile_sets_block_merges_with_merge_all_block,
                        &up, &down, &left, &right, &up_left, &up_right,
                        &down_left, &down_right);

    /* WorldGen.cs 61581 ForcedDirtMerging TileMergeAttempt(num, Dirt). */
    if (tr_tile_sets_forced_dirt_merging(num))
        merge_eight_dirt(num, &up, &down, &left, &right, &up_left, &up_right,
                         &down_left, &down_right);

    if (is_dirt_set(num)) {
        rc = frame_dirt_cardinal(sim, ctx, i, j - 1, &up, &ctx->merge_down);
        if (rc < 0)
            return rc;
        rc = frame_dirt_cardinal(sim, ctx, i, j + 1, &down, &ctx->merge_up);
        if (rc < 0)
            return rc;
        rc = frame_dirt_cardinal(sim, ctx, i - 1, j, &left, &ctx->merge_right);
        if (rc < 0)
            return rc;
        rc = frame_dirt_cardinal(sim, ctx, i + 1, j, &right, &ctx->merge_left);
        if (rc < 0)
            return rc;
        if (up_left > -1 && (is_tile_merge_dirt(up_left)
                             || is_merges_dirt_special(up_left)))
            up_left = num;
        if (up_right > -1 && (is_tile_merge_dirt(up_right)
                              || is_merges_dirt_special(up_right)))
            up_right = num;
        if (down_left > -1 && (is_tile_merge_dirt(down_left)
                               || is_merges_dirt_special(down_left)))
            down_left = num;
        if (down_right > -1 && (is_tile_merge_dirt(down_right)
                                || is_merges_dirt_special(down_right)))
            down_right = num;
        if (up > -1 && is_merges_dirt_special(up))
            up = num;
        if (down > -1 && is_merges_dirt_special(down))
            down = num;
        if (left > -1 && is_merges_dirt_special(left))
            left = num;
        if (right > -1 && is_merges_dirt_special(right))
            right = num;
        merge_eight_dirt(0, &up, &down, &left, &right, &up_left, &up_right,
                         &down_left, &down_right);
        tile_core_merge_eight_pred(-2, TR_TILE_CORE_MERGE_PRED_MUD, &up, &down, &left, &right, &up_left,
                         &up_right, &down_left, &down_right);
        merge_eight_val(0, 191, &up, &down, &left, &right, &up_left, &up_right,
                        &down_left, &down_right);
        /* WorldGen.cs 61677-61698 ForcedDirtMerging neighbors become dirt. */
        merge_eight_set(num, tr_tile_sets_forced_dirt_merging, &up, &down,
                        &left, &right, &up_left, &up_right, &down_left,
                        &down_right);
    } else if (tr_tile_sets_main_tile_rope(num)) {
        /* WorldGen.cs 61701-61720 Main.tileRope neighbor rewrite. */
        if (num != 504 && up != num && worldgen_is_rope(w, i, j - 1))
            up = num;
        if (down != num && worldgen_is_rope(w, i, j + 1))
            down = num;
        if (num != 504 && up > -1 && runtime_tile_solid(sim, up)
            && !runtime_tile_solid_top(sim, up))
            up = num;
        if (down > -1 && runtime_tile_solid(sim, down))
            down = num;
        if (num != 504 && up != num) {
            if (left > -1 && runtime_tile_solid(sim, left))
                left = num;
            if (right > -1 && runtime_tile_solid(sim, right))
                right = num;
        }
    } else if (num == TR_TILE_CORE_SAND) {
        rc = merge_frametest(sim, ctx, i, j, num, 397, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
        rc = merge_frametest(sim, ctx, i, j, num, 396, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
    } else if (num == 234) {
        /* WorldGen.cs 61729-61730. */
        rc = merge_frametest(sim, ctx, i, j, num, 399, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
        rc = merge_frametest(sim, ctx, i, j, num, 401, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
    } else if (num == 112) {
        /* WorldGen.cs 61732-61734. */
        rc = merge_frametest(sim, ctx, i, j, num, 398, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
        rc = merge_frametest(sim, ctx, i, j, num, 400, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
    } else if (num == 116) {
        /* WorldGen.cs 61737-61738. */
        rc = merge_frametest(sim, ctx, i, j, num, 402, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
        rc = merge_frametest(sim, ctx, i, j, num, 403, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
    } else if (is_mud(num)) {
        /* case 59: stone/-2, GrassSpecial, JungleSpecial frametest, then
         * Dirt frametest above rock or 4-neighbor Dirt merge at/below rock. */
        if ((double)j > sim->main_rock_layer)
            merge_eight_val(-2, TR_TILE_CORE_STONE, &up, &down, &left, &right,
                            &up_left, &up_right, &down_left, &down_right);
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_GRASS_SPECIAL, &up, &down, &left, &right,
                         &up_left, &up_right, &down_left, &down_right);
        rc = merge_frametest(sim, ctx, i, j, num, 226, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
        rc = merge_frametest(sim, ctx, i, j, num, 225, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
        rc = merge_frametest(sim, ctx, i, j, num, 211, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
        if ((double)j < sim->main_rock_layer) {
            rc = merge_frametest(sim, ctx, i, j, num, 0, &up, &down, &left, &right,
                                 &up_left, &up_right, &down_left, &down_right);
            if (rc < 0)
                return rc;
            rc = merge_frametest(sim, ctx, i, j, num, 668, &up, &down, &left, &right,
                                 &up_left, &up_right, &down_left, &down_right);
            if (rc < 0)
                return rc;
        } else {
            /* WorldGen.TileMergeAttempt(int lookfor, 4 refs) WorldGen.cs 60057-60070:
             * (num, Dirt, ref up, down, left, right), cardinals only. Corners
             * stay distinct so generic 108/126/144,18 can fire. */
            merge_lookfor_dirt(num, &up);
            merge_lookfor_dirt(num, &down);
            merge_lookfor_dirt(num, &left);
            merge_lookfor_dirt(num, &right);
        }
    }

    if (is_tile_merge_dirt(num)) {
        merge_eight_dirt(-2, &up, &down, &left, &right, &up_left, &up_right,
                         &down_left, &down_right);
        if (num == TR_TILE_CORE_STONE) {
            if ((double)j > sim->main_rock_layer) {
                rc = merge_frametest(sim, ctx, i, j, num, TR_TILE_MUD, &up,
                                     &down, &left, &right, &up_left, &up_right,
                                     &down_left, &down_right);
                if (rc < 0)
                    return rc;
            }
            rc = merge_frametest(sim, ctx, i, j, num, 57, &up, &down, &left,
                                 &right, &up_left, &up_right, &down_left,
                                 &down_right);
            if (rc < 0)
                return rc;
        }
    } else if (num == TR_TILE_CORE_DESERT_FOSSIL) {
        merge_eight_val(-2, TR_TILE_CORE_SANDSTONE, &up, &down, &left, &right,
                        &up_left, &up_right, &down_left, &down_right);
        rc = merge_frametest(sim, ctx, i, j, num, TR_TILE_FOSSIL_ORE, &up,
                             &down, &left, &right, &up_left, &up_right,
                             &down_left, &down_right);
        if (rc < 0)
            return rc;
    } else if (num == TR_TILE_CORE_HARDENED_SAND) {
        merge_eight_val(-2, TR_TILE_CORE_SAND, &up, &down, &left, &right,
                        &up_left, &up_right, &down_left, &down_right);
        rc = merge_frametest(sim, ctx, i, j, num, TR_TILE_CORE_SANDSTONE, &up,
                             &down, &left, &right, &up_left, &up_right,
                             &down_left, &down_right);
        if (rc < 0)
            return rc;
    } else if (num == TR_TILE_CORE_SANDSTONE) {
        merge_eight_val(-2, TR_TILE_CORE_HARDENED_SAND, &up, &down, &left,
                        &right, &up_left, &up_right, &down_left, &down_right);
        merge_eight_val(-2, TR_TILE_CORE_SAND, &up, &down, &left, &right,
                        &up_left, &up_right, &down_left, &down_right);
        rc = merge_frametest(sim, ctx, i, j, num, TR_TILE_CORE_DESERT_FOSSIL,
                             &up, &down, &left, &right, &up_left, &up_right,
                             &down_left, &down_right);
        if (rc < 0)
            return rc;
    } else if (num == 398) {
        /* WorldGen.cs 61870-61872 corrupt hardened sand. */
        merge_eight_val(-2, 112, &up, &down, &left, &right, &up_left,
                        &up_right, &down_left, &down_right);
        rc = merge_frametest(sim, ctx, i, j, num, 400, &up, &down, &left,
                             &right, &up_left, &up_right, &down_left,
                             &down_right);
        if (rc < 0)
            return rc;
    } else if (num == 400) {
        /* WorldGen.cs 61874-61876 corrupt sandstone. */
        merge_eight_val(-2, 398, &up, &down, &left, &right, &up_left,
                        &up_right, &down_left, &down_right);
        merge_eight_val(-2, 112, &up, &down, &left, &right, &up_left,
                        &up_right, &down_left, &down_right);
    } else if (num == 399) {
        /* WorldGen.cs 61878-61880 crimson hardened sand. */
        merge_eight_val(-2, 234, &up, &down, &left, &right, &up_left,
                        &up_right, &down_left, &down_right);
        rc = merge_frametest(sim, ctx, i, j, num, 401, &up, &down, &left,
                             &right, &up_left, &up_right, &down_left,
                             &down_right);
        if (rc < 0)
            return rc;
    } else if (num == 401) {
        /* WorldGen.cs 61882-61884 crimson sandstone. */
        merge_eight_val(-2, 399, &up, &down, &left, &right, &up_left,
                        &up_right, &down_left, &down_right);
        merge_eight_val(-2, 234, &up, &down, &left, &right, &up_left,
                        &up_right, &down_left, &down_right);
    } else if (num == 402) {
        /* WorldGen.cs 61886-61888 hallowed hardened sand. */
        merge_eight_val(-2, 116, &up, &down, &left, &right, &up_left,
                        &up_right, &down_left, &down_right);
        rc = merge_frametest(sim, ctx, i, j, num, 403, &up, &down, &left,
                             &right, &up_left, &up_right, &down_left,
                             &down_right);
        if (rc < 0)
            return rc;
    } else if (num == 403) {
        /* WorldGen.cs 61890-61892 hallowed sandstone. */
        merge_eight_val(-2, 402, &up, &down, &left, &right, &up_left,
                        &up_right, &down_left, &down_right);
        merge_eight_val(-2, 116, &up, &down, &left, &right, &up_left,
                        &up_right, &down_left, &down_right);
    } else if (num == TR_TILE_CORE_CLOUD) {
        rc = merge_frametest_clouds(sim, ctx, i, j, num, &up, &down, &left,
                                    &right, &up_left, &up_right, &down_left,
                                    &down_right);
        if (rc < 0)
            return rc;
    } else if (num == TR_TILE_CORE_RAIN_CLOUD) {
        merge_eight_val(-2, TR_TILE_CORE_CLOUD, &up, &down, &left, &right,
                        &up_left, &up_right, &down_left, &down_right);
        merge_eight_val(num, TR_TILE_SNOW_CLOUD, &up, &down, &left, &right,
                        &up_left, &up_right, &down_left, &down_right);
    } else if (num == TR_TILE_SNOW_CLOUD) {
        /* WorldGen.cs 61799-61800. */
        merge_eight_val(-2, TR_TILE_CORE_CLOUD, &up, &down, &left, &right,
                        &up_left, &up_right, &down_left, &down_right);
        merge_eight_val(num, TR_TILE_CORE_RAIN_CLOUD, &up, &down, &left,
                        &right, &up_left, &up_right, &down_left, &down_right);
    } else if (num == 56 || num == 57) {
        /* WorldGen.cs 61743-61766. 56 is tileMergeDirt and uses the block
         * above. 57 is ash: stone/-2, ash-grass 633, HellSpecial frametest. */
        if (num == 57) {
            merge_eight_val(-2, 1, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
            merge_eight_val(num, 633, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
            rc = merge_frametest_hell(sim, ctx, i, j, num, &up, &down, &left,
                                      &right, &up_left, &up_right, &down_left,
                                      &down_right);
            if (rc < 0)
                return rc;
        }
    } else if (tr_tile_sets_hell_special(num)) {
        /* WorldGen.cs 61758-61761 TileMergeAttempt(-2, Ash). 75/76 are
         * HellFort bricks; SquareTileFrame after PlaceTile visits them. */
        tile_core_merge_eight_pred(-2, TR_TILE_CORE_MERGE_PRED_ASH, &up, &down,
                                   &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
    } else if (num == TR_TILE_HIVE || num == TR_TILE_LIHZARD) {
        /* WorldGen.cs 61784-61787 TileMergeAttempt(-2, TileID.Sets.Mud). */
        tile_core_merge_eight_pred(-2, TR_TILE_CORE_MERGE_PRED_MUD, &up, &down,
                                   &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
    } else if (is_snow(num)) {
        /* WorldGen.cs 61805-61806 Snow TileMergeAttemptFrametest IcesSlush. */
        rc = merge_frametest_set(sim, ctx, i, j, num, tr_tile_sets_ices_slush,
                                 &up, &down, &left, &right, &up_left,
                                 &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
    } else if (tr_tile_sets_ices_slush(num)) {
        /* WorldGen.cs 61815-61817 IcesSlush TileMergeAttempt(-2, 147). */
        merge_eight_val(-2, TR_TILE_SNOW, &up, &down, &left, &right, &up_left,
                        &up_right, &down_left, &down_right);
    } else if (num == 162) {
        /* WorldGen.cs 61818-61819 thin ice TileMergeAttempt(-2, IcesSnow). */
        merge_eight_set(-2, tr_tile_sets_ices_snow, &up, &down, &left, &right,
                        &up_left, &up_right, &down_left, &down_right);
    } else if (num == 32) {
        /* WorldGen.cs 61821-61823 corruption thorns merge with ebonstone. */
        if (down == 23)
            down = num;
    } else if (num == 352) {
        /* WorldGen.cs 61825-61827 crimson thorns merge with crimstone. */
        if (down == 199)
            down = num;
    } else if (num == 69 || num == 655) {
        /* WorldGen.cs 61829-61836 jungle / Plantera thorns merge with 60. */
        if (down == 60)
            down = num;
    } else if (num == 51) {
        /* WorldGen.cs 61838 cobweb TileMergeAttempt(51, AllTiles, NoAttach). */
        merge_eight_cobweb(&up, &down, &left, &right, &up_left, &up_right,
                           &down_left, &down_right);
    } else if (num == 192) {
        /* WorldGen.cs 61840-61841 leaves TileMergeAttemptFrametest 191. */
        rc = merge_frametest(sim, ctx, i, j, num, 191, &up, &down, &left,
                             &right, &up_left, &up_right, &down_left,
                             &down_right);
        if (rc < 0)
            return rc;
    } else if (num == 191) {
        /* WorldGen.cs 61843-61845 living wood merge leaves as -2 and Dirt. */
        merge_eight_val(-2, 192, &up, &down, &left, &right, &up_left, &up_right,
                        &down_left, &down_right);
        merge_eight_dirt(num, &up, &down, &left, &right, &up_left, &up_right,
                         &down_left, &down_right);
    } else if (num == 384) {
        /* WorldGen.cs 61848 living mahogany leaves TileMergeAttemptFrametest 383. */
        rc = merge_frametest(sim, ctx, i, j, num, 383, &up, &down, &left,
                             &right, &up_left, &up_right, &down_left,
                             &down_right);
        if (rc < 0)
            return rc;
    } else if (num == 383) {
        /* WorldGen.cs 61850-61852 living mahogany merge leaves as -2 and Mud. */
        merge_eight_val(-2, 384, &up, &down, &left, &right, &up_left, &up_right,
                        &down_left, &down_right);
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_MUD, &up, &down,
                                   &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
    } else if (num == 407) {
        /* WorldGen.cs 61863-61864 desert fossil: TileMergeAttempt(-2, 404). */
        merge_eight_val(-2, 404, &up, &down, &left, &right, &up_left, &up_right,
                        &down_left, &down_right);
    } else if (num == 211) {
        /* Chlorophyte. WorldGen.cs 61780-61782 (critters lane). */
        merge_lookfor(59, 60, &up);
        merge_lookfor(59, 60, &down);
        merge_lookfor(59, 60, &left);
        merge_lookfor(59, 60, &right);
        tile_core_merge_eight_pred(-2, TR_TILE_CORE_MERGE_PRED_MUD, &up, &down,
                                   &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
    } else if (num == 60) {
        /* Jungle grass treats chlorophyte as mud. WorldGen.cs 61788-61790. */
        merge_lookfor(59, 211, &up);
        merge_lookfor(59, 211, &down);
        merge_lookfor(59, 211, &left);
        merge_lookfor(59, 211, &right);
    } else if (num == 225 || num == 226) {
        /* WorldGen.cs 61784-61788 Hive and Lihzahrd Brick TileMergeAttempt(-2, Mud). */
        tile_core_merge_eight_pred(-2, TR_TILE_CORE_MERGE_PRED_MUD, &up, &down,
                                   &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
    }

    if (num == TR_TILE_CORE_DIRT) {
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_MOSS, &up,
                                   &down, &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_MOSS_BRICK, &up,
                                   &down, &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
    } else if (is_moss(num) || is_moss_brick(num)) {
        /* WorldGen.cs 61901-61903 moss / moss-brick TileMergeAttempt Dirt. */
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_DIRT_SET, &up,
                                   &down, &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
    }

    if (is_conversion_grass(num))
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_ORE, &up, &down, &left, &right,
                         &up_left, &up_right, &down_left, &down_right);
    else if (tr_tile_is_ore(num))
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_CONVERSION_GRASS, &up, &down, &left, &right,
                         &up_left, &up_right, &down_left, &down_right);

    /* WorldGen.cs 61916-61919 Mud <-> OreMergesWithMud (7/166/6/167/...). */
    if (num >= 0 && is_mud(num))
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_ORE_MERGES_WITH_MUD,
                                   &up, &down, &left, &right, &up_left,
                                   &up_right, &down_left, &down_right);
    else if (tr_tile_sets_ore_merges_with_mud(num))
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_MUD, &up, &down,
                                   &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);

    /* WorldGen.cs 61581 TileMergeAttempt(num, Dirt) when ForcedDirtMerging.
     * Hell bricks 75/76 blend with dirt 0 so a roof over dirt uses 18,36
     * instead of generic 108,72. */
    if (tr_tile_sets_forced_dirt_merging(num))
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_DIRT_SET, &up,
                                   &down, &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);

    /* WorldGen.cs 61898-61909 moss/dirt/stone blend before grass framing. */
    if (num == 0) {
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_MOSS, &up, &down,
                                   &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_MOSS_BRICK, &up,
                                   &down, &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
    } else if (is_moss(num) || is_moss_brick(num))
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_DIRT_SET, &up,
                                   &down, &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
    else if (tr_tile_is_stone(num) || num == 1)
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_MOSS, &up, &down,
                                   &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);
    else if (num == 38)
        tile_core_merge_eight_pred(num, TR_TILE_CORE_MERGE_PRED_MOSS_BRICK, &up,
                                   &down, &left, &right, &up_left, &up_right,
                                   &down_left, &down_right);

    center_invis = (w->visibility[id] & TR_VIS_TILE_INVISIBLE) != 0;
    if (up > -1 && invis_xy(w, i, j - 1) != center_invis)
        up = -1;
    if (down > -1 && invis_xy(w, i, j + 1) != center_invis)
        down = -1;
    if (left > -1 && invis_xy(w, i - 1, j) != center_invis)
        left = -1;
    if (right > -1 && invis_xy(w, i + 1, j) != center_invis)
        right = -1;
    if (up_left > -1 && invis_xy(w, i - 1, j - 1) != center_invis)
        up_left = -1;
    if (up_right > -1 && invis_xy(w, i + 1, j - 1) != center_invis)
        up_right = -1;
    if (down_left > -1 && invis_xy(w, i - 1, j + 1) != center_invis)
        down_left = -1;
    if (down_right > -1 && invis_xy(w, i + 1, j + 1) != center_invis)
        down_right = -1;

    if (is_grass(num) || is_grass_special(num) || is_moss(num)
        || is_moss_brick(num)) {
        int32_t num32 = 0;

        flag = 1;
        merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left,
                          &up_right, &down_left, &down_right);
        if (num == 633)
            num32 = 57;
        if (is_grass_special(num))
            num32 = 59;
        else if (is_moss(num))
            num32 = 1;
        else if (is_moss_brick(num))
            num32 = 38;
        else if (num == 2 || num == 477)
            merge_eight_val(num32, 23, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
        else if (num == 23)
            merge_eight_val(num32, 2, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
        grass_special_frames(i, j, num, n, num32, up, down, left, right,
                             up_left, up_right, down_left, down_right, &rx,
                             &ry);
        if (num32 >= 0 && is_dirt_set(num32))
            merge_eight_dirt(-2, &up, &down, &left, &right, &up_left, &up_right,
                             &down_left, &down_right);
        else if (num32 >= 0 && is_mud(num32))
            tile_core_merge_eight_pred(-2, TR_TILE_CORE_MERGE_PRED_MUD, &up, &down, &left, &right, &up_left,
                             &up_right, &down_left, &down_right);
        else
            merge_eight_val(-2, num32, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
    }

    merge_eight_tile_merge(num, &up, &down, &left, &right, &up_left, &up_right,
                           &down_left, &down_right);
    if (rx < 0 && ry < 0
        && (is_tile_merge_dirt(num) || is_checks_for_merge(num))) {
        if (!flag) {
            flag = 1;
            merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left,
                              &up_right, &down_left, &down_right);
        }
        drop_non_num(num, &up);
        drop_non_num(num, &down);
        drop_non_num(num, &left);
        drop_non_num(num, &right);
        dirt_merge_frames(ctx, num, n, up, down, left, right, up_left, up_right,
                          down_left, down_right, &rx, &ry);
    }

    /* WorldGen.cs 63807-63933: TileID.Sets.HasSlopeFrames (conveyor belts
     * 421/422) frame from their neighbors' slopes. */
    if (tr_tile_sets_has_slope_frames(num))
        slope_frames(w, i, j, num, block_type_at(w, id), up, down, left, right,
                     up_left, up_right, down_left, down_right, &rx, &ry);

    /* WorldGen.TileFrame generic fallback WorldGen.cs 63942-63956 */
    if (rx < 0 || ry < 0) {
        if (!flag) {
            flag = 1;
            merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left,
                              &up_right, &down_left, &down_right);
        }
        if (is_grass(num) || is_grass_special(num) || is_moss(num)
            || is_moss_brick(num))
            merge_eight_val(num, -2, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
        generic_frames(num, n, up, down, left, right, up_left, up_right,
                       down_left, down_right, &rx, &ry);
    }

    if (rx <= -1 || ry <= -1) {
        if (n <= 0) {
            rx = 18;
            ry = 18;
        } else if (n == 1) {
            rx = 36;
            ry = 18;
        }
        if (n >= 2) {
            rx = 54;
            ry = 18;
        }
    }

    /* WorldGen.cs 64289-64293. */
    if ((tr_tile_sets_main_tile_large_frames(num) == 1
         || tr_tile_sets_main_tile_large_frames(num) == 2)
        && n == 3)
        ry += 90;

    w->state[id].frame_x = (int16_t)rx;
    w->state[id].frame_y = (int16_t)ry;
    if (is_vine(num)) {
        int converted = 0;

        rc = vine_post_frame(sim, i, j, num, &converted);
        if (rc < 0)
            return rc;
        if (converted)
            return rc;
        /* WorldGen.cs 64381 reads tile.frameX/Y after vine KillTile.
         * KillTile (46538-46539) sets both to -1, which trips the
         * cardinal reframe even when merge frames matched the old
         * pair. */
        rx = (int32_t)w->state[id].frame_x;
        ry = (int32_t)w->state[id].frame_y;
    }
    /* WorldGen.cs 64377-64379: SpawnFallingBlockProjectile then still
     * maybe_reframe_cardinals at 64381. The inner BlockBelowMakesSandFall /
     * AllowsSandfall no-op is inlined here so worldgen tests that do not
     * link tile_fall.c still reframe when the tile would not fall. */
    if (!sim->no_tile_actions && active_at(w, id) && tr_tile_sets_falling(num)
        && block_below_makes_sand_fall(sim, i, j)
        && allows_sandfall(w, i, j)) {
        rc = tr_worldgen_spawn_falling_block_projectile(sim, i, j, num);
        if (rc < 0)
            return rc;
    }
    if ((num >= 255 && num <= 268) || num == 385
        || (num >= 446 && num <= 448))
        return TR_WG_OK;
    return maybe_reframe_cardinals(sim, ctx, i, j, old_x, old_y, (int16_t)rx,
                                   (int16_t)ry);
}

int tr_worldgen_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int reset_frame)
{
    tr_wg_rng_scope("TileFrame");
    tr_tile_frame_ctx_t ctx;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    memset(&ctx, 0, sizeof(ctx));
    /* WorldGen.cs mergeUp/Down/Left/Right are statics. TileFrame only
     * clears them at 61529 after the frameImportant early returns, so an
     * inactive or Check* exit keeps the previous call's leftover. Seed
     * from sim the same way SquareTileFrame does. */
    ctx.merge_up = sim->merge_up;
    ctx.merge_down = sim->merge_down;
    ctx.merge_left = sim->merge_left;
    ctx.merge_right = sim->merge_right;
    rc = tile_frame(sim, &ctx, i, j, reset_frame);
    if (rc == TR_WG_ERR_UNIMPLEMENTED && sim->world != NULL
        && tr_worldgen_tile_in_array(sim->world, i, j)) {
        size_t id = tr_tile_id(sim->world, i, j);
        fprintf(stderr, "UNIMP TileFrame type=%d x=%d y=%d active=%d\n",
                (int)sim->world->tile_type[id], (int)i, (int)j,
                (int)((sim->world->state[id].bits & TR_STATE_ACTIVE) != 0));
        fflush(stderr);
    }
    if (rc == TR_WG_OK && ctx.merge_assigned) {
        sim->merge_up = ctx.merge_up;
        sim->merge_down = ctx.merge_down;
        sim->merge_left = ctx.merge_left;
        sim->merge_right = ctx.merge_right;
    }
    return rc;
}

int tr_worldgen_tile_frame_neighbors(tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y)
{
    int rc;

    rc = tr_worldgen_tile_frame(sim, x, y, 1);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, (int32_t)((uint32_t)x + 1u), y, 1);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, (int32_t)((uint32_t)x - 1u), y, 1);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, x, (int32_t)((uint32_t)y + 1u), 1);
    if (rc < 0)
        return rc;
    return tr_worldgen_tile_frame(sim, x, (int32_t)((uint32_t)y - 1u), 1);
}

int tr_worldgen_reset_to_type(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              uint16_t type)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (!in_array(sim->world, x, y))
        return TR_WG_ERR_RANGE;
    tr_tile_reset_to_type(sim->world, tr_tile_id(sim->world, x, y), type);
    return TR_WG_OK;
}

int tr_worldgen_reset_to_type_preserve_ore(tr_worldgen_sim_t *sim, int32_t x,
                                           int32_t y, uint16_t replacement)
{
    size_t id;
    uint16_t type;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (!in_array(sim->world, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(sim->world, x, y);
    type = sim->world->tile_type[id];
    if (tr_tile_is_ore((int32_t)type))
        replacement = type;
    tr_tile_reset_to_type(sim->world, id, replacement);
    return TR_WG_OK;
}

/* WorldGen.cs 59379-59390. Nine TileFrame calls on the same static
 * mergeUp/Down/Left/Right. Nested Check* KillTile SquareTileFrame must
 * see those statics; a local ctx snapshot would clobber nested leftover.
 * Every cell of the 9-neighborhood stays fail-closed: an unsupported
 * frame center is an error, not a skip. */
static int square_cell(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                       int reset_frame)
{
    int rc;

    rc = tr_worldgen_tile_frame(sim, x, y, reset_frame);
    if (rc == TR_WG_ERR_UNIMPLEMENTED && sim->world != NULL
        && tr_worldgen_tile_in_array(sim->world, x, y)) {
        size_t id = tr_tile_id(sim->world, x, y);
        fprintf(stderr, "UNIMP sqFrame type=%d x=%d y=%d active=%d\n",
                (int)sim->world->tile_type[id], (int)x, (int)y,
                (int)((sim->world->state[id].bits & TR_STATE_ACTIVE) != 0));
        fflush(stderr);
    }
    return rc;
}

int tr_worldgen_square_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                  int reset_frame)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = square_cell(sim, i - 1, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = square_cell(sim, i - 1, j, 0);
    if (rc < 0)
        return rc;
    rc = square_cell(sim, i - 1, j + 1, 0);
    if (rc < 0)
        return rc;
    rc = square_cell(sim, i, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = square_cell(sim, i, j, reset_frame);
    if (rc < 0)
        return rc;
    rc = square_cell(sim, i, j + 1, 0);
    if (rc < 0)
        return rc;
    rc = square_cell(sim, i + 1, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = square_cell(sim, i + 1, j, 0);
    if (rc < 0)
        return rc;
    return square_cell(sim, i + 1, j + 1, 0);
}

/* WorldGen.cs 59551-59561 RangeFrame */
int tr_worldgen_range_frame(tr_worldgen_sim_t *sim, int32_t start_x,
                            int32_t start_y, int32_t end_x, int32_t end_y)
{
    int32_t num = cs_add(end_x, 1);
    int32_t num2 = cs_add(end_y, 1);
    int32_t i;
    int32_t j;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;

    for (i = cs_sub(start_x, 1); i < cs_add(num, 1); i = cs_add(i, 1)) {
        for (j = cs_sub(start_y, 1); j < cs_add(num2, 1); j = cs_add(j, 1)) {
            rc = tr_worldgen_tile_frame(sim, i, j, 0);
            if (rc < 0 && rc != TR_WG_ERR_UNIMPLEMENTED)
                return rc;
            rc = tr_worldgen_wall_frame(sim, i, j, false);
            if (rc < 0 && rc != TR_WG_ERR_RANGE)
                return rc;
        }
    }
    return TR_WG_OK;
}

static int place_tile_empty(const tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_collision_query_t cq;
    tr_cq_entity_t npcs[TR_CQ_MAX_NPCS];
    tr_cq_entity_t players[TR_CQ_MAX_PLAYERS];
    int32_t n;
    int32_t k;
    int32_t np;
    int empty;
    int rc;

    /* Collision.EmptyTile: inactive tile, then player and NPC hitboxes.
     * WorldGen.cs 42884 / Collision.cs 960-977. DungeonEnt spawns the Old
     * Man before GrowDungeonTree PlaceTile. */
    tr_collision_query_init(&cq, sim->world);
    cq.max_tiles_x = sim->identity.max_tiles_x;
    cq.max_tiles_y = sim->identity.max_tiles_y;
    np = tr_tick_wg_copy_players(players, TR_CQ_MAX_PLAYERS);
    if (np > 0) {
        cq.players = players;
        cq.player_count = np;
    }
    /* In the tick, Main.npc is the tick sim's NPC table. */
    n = tr_tick_wg_copy_npcs(npcs, TR_CQ_MAX_NPCS);
    k = 0;
    if (n >= 0)
        k = TR_WG_NPC_CAP; /* the tick table replaces the worldgen one */
    else
        n = 0;
    for (; k < TR_WG_NPC_CAP && n < TR_CQ_MAX_NPCS; k++) {
        if (!sim->npcs[k].active)
            continue;
        npcs[n].active = 1;
        npcs[n].dead = 0;
        npcs[n].ghost = 0;
        npcs[n].x = (int32_t)sim->npcs[k].pos_x;
        npcs[n].y = (int32_t)sim->npcs[k].pos_y;
        npcs[n].width = sim->npcs[k].width;
        npcs[n].height = sim->npcs[k].height;
        n++;
    }
    cq.npcs = npcs;
    cq.npc_count = n;
    rc = tr_collision_empty_tile(&cq, i, j, 0, &empty);
    if (rc != TR_CQ_OK)
        return 0;
    return empty;
}

/*
 * TileID.Sets.ResetsHalfBrickPlacementAttempt.
 * SetFactory.CreateBoolSet(true, 2, 23, 661, 60, 70, 199, 662, 109, 477, 492,
 * 179, 512, 180, 513, 181, 514, 182, 515, 183, 516, 381, 517, 534, 535, 536,
 * 537, 539, 540, 625, 626, 627, 628, 633): default true, listed indexes false.
 */
static int resets_half_brick_placement_attempt(int32_t num)
{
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
        return 0;
    default:
        return 1;
    }
}

/* WorldGen.cs 31391-31425 PlaceBanner */
static int place_banner(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                        uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = style * 18;
    int32_t num2 = 0;
    size_t id_up;
    size_t id0, id1, id2;
    int32_t up_type;

    if (style >= 90) {
        num -= 1620;
        num2 += 54;
    }

    if (!in_array(w, x, y - 1) || !in_array(w, x, y + 2))
        return TR_WG_OK;

    id_up = tr_tile_id(w, x, y - 1);
    if (!nactive_at(w, id_up))
        return TR_WG_OK;

    up_type = (int32_t)w->tile_type[id_up];
    if (!is_tile_solid_not_top(sim, up_type))
        return TR_WG_OK;

    id0 = tr_tile_id(w, x, y);
    id1 = tr_tile_id(w, x, y + 1);
    id2 = tr_tile_id(w, x, y + 2);

    if (active_at(w, id0) || active_at(w, id1) || active_at(w, id2))
        return TR_WG_OK;

    write_tile_frame(w, x, y, type, (int16_t)num, (int16_t)num2);
    write_tile_frame(w, x, y + 1, type, (int16_t)num, (int16_t)(num2 + 18));
    write_tile_frame(w, x, y + 2, type, (int16_t)num, (int16_t)(num2 + 36));
    return TR_WG_OK;
}

static int has_valid_ground_for_glow_tulip_below_spot(tr_worldgen_sim_t *sim,
                                                     int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    size_t id_dn;
    int32_t type;

    if (x < 2 || x >= max_x - 2 || y < 2 || y >= max_y - 2)
        return 0;
    if (!in_array(w, x, y + 1))
        return 0;
    id_dn = tr_tile_id(w, x, y + 1);
    if (!active_at(w, id_dn))
        return 0;
    type = (int32_t)w->tile_type[id_dn];
    if (type < 0 || type >= TR_TILE_ID_COUNT)
        return 0;
    if (type != 0 && type != 70 && type != 633 && type != 59 && type != 225
        && !tr_tile_sets_conversion_grass(type)
        && !tr_tile_sets_conversion_stone(type)
        && !is_moss(type))
        return 0;
    return tr_worldgen_solid_tile_allow_bottom_slope(sim, x, y + 1) > 0;
}

/* Every type that WorldGen.PlaceTile (WorldGen.cs 42865-43662) sends to a
 * dedicated arm rather than the generic `tile.active(true); tile.type = num`
 * default (WorldGen.cs 43613-43618). Types not listed here take the default. */
static int place_tile_special_arm(int32_t n)
{
    if ((n >= 275 && n <= 281) || (n >= 288 && n <= 295) || (n >= 300 && n <= 308)
        || (n >= 316 && n <= 318) || (n >= 361 && n <= 364))
        return 1;
    switch (n) {
    case 3: case 4: case 10: case 13: case 14: case 15: case 16: case 17: case 18:
    case 19: case 20: case 21: case 24: case 26: case 27: case 28: case 29: case 33:
    case 34: case 35: case 36: case 42: case 49: case 50: case 55: case 61: case 71:
    case 77: case 78: case 79: case 81: case 82: case 83: case 84: case 85: case 86:
    case 87: case 88: case 89: case 90: case 91: case 92: case 93: case 94: case 95:
    case 96: case 97: case 98: case 99: case 100: case 101: case 102: case 103:
    case 104: case 105: case 106: case 110: case 114: case 125: case 126: case 128:
    case 129: case 132: case 133: case 134: case 135: case 136: case 137: case 138:
    case 139: case 141: case 142: case 143: case 144: case 149: case 165: case 171:
    case 172: case 173: case 174: case 178: case 184: case 186: case 187: case 201:
    case 207: case 209: case 210: case 212: case 215: case 216: case 217: case 218:
    case 219: case 220: case 227: case 228: case 231: case 235: case 236: case 237:
    case 238: case 239: case 240: case 241: case 242: case 243: case 244: case 245:
    case 246: case 247: case 254: case 269: case 270: case 271: case 282: case 283:
    case 285: case 286: case 287: case 296: case 297: case 298: case 299: case 309:
    case 310: case 314: case 319: case 320: case 324: case 334: case 335: case 337:
    case 338: case 339: case 349: case 354: case 355: case 356: case 358: case 359:
    case 372: case 376: case 377: case 378: case 380: case 390: case 410: case 411:
    case 413: case 414: case 419: case 420: case 423: case 424: case 425: case 429:
    case 440: case 442: case 445: case 453: case 456: case 457: case 462: case 463:
    case 464: case 465: case 466: case 467: case 469: case 476: case 480: case 484:
    case 485: case 486: case 488: case 491: case 494: case 506: case 509: case 510:
    case 511: case 518: case 519: case 529: case 531: case 532: case 533: case 538:
    case 542: case 544: case 545: case 549: case 564: case 567: case 571: case 582:
    case 591: case 592: case 594: case 619: case 624: case 629: case 637: case 642:
    case 646: case 654: case 656: case 657: case 658: case 663: case 664:
        return 1;
    default:
        return 0;
    }
}

static int place_tile_type_supported(int32_t num)
{
    switch (num) {
    case TR_TILE_MUD:
    case TR_TILE_CORE_TIGHT:
    case TR_TILE_CORE_LARGE_PILE:
    case TR_TILE_CORE_LARGE_PILE2:
    case TR_TILE_CORE_ROLLING_CACTUS:
    case TR_TILE_CORE_ANTLION_EGGS:
    case 51:
    case 53:
    case 127:
    case 10:
    case 14:
    case 15:
    case 18:
    case 19:
    case 27:
    case 16:
    case 34:
    case 77:
    case 82:
    case 83:
    case 84:
    case 86:
    case 87:
    case 91:
    case 94:
    case 101:
    case 105:
    case 130:
    case 135:
    case 137:
    case 138:
    case 141:
    case 162:
    case 664:
    case 215:
    case 314:
    case 332:
    case 411:
    case 129:
    case 178:
    case 184:
    case 219:
    case 227:
    case 21:
    case 529:
    case 467:
    case 567:
    case 231:
    case 240:
    case 242:
    case 245:
    case 246:
    case 304:
    case 349:
    case 377:
    case 469:
    case 488:
    case 506:
    case 656:
        return 1;
    case 136: case 442: case 149: case 380:
    case 419: case 420: case 423: case 424: case 429: case 445: case 55: case 425:
    case 510: case 511: case 42: case 270: case 271: case 85: case 376: case 457:
    case 92: case 93: case 453: case 35: case 139: case 79: case 90: case 96: case 254:
    case 464: case 466: case 235: case 241: case 128: case 269: case 209: case 171:
    case 236: case 238: case 28:
    case 216: case 338: case 390: case 102: case 463: case 29: case 103: case 134:
    case 462: case 440: case 334: case 20:
    case 275: case 276: case 277: case 278: case 279: case 280: case 281: case 296:
    case 297: case 309: case 358: case 359: case 413: case 414: case 542:
    case 13: case 33: case 49: case 50: case 78: case 174: case 372: case 646:
    case 36: case 144: case 210: case 239: case 476: case 494:
    case 104: case 207: case 320: case 337: case 356: case 378: case 410: case 456:
    case 465: case 480: case 509: case 531: case 545: case 591: case 592: case 657:
    case 658: case 663:
    case 106: case 212: case 220: case 228: case 243: case 247: case 283: case 300:
    case 301: case 302: case 303: case 305: case 306: case 307: case 308: case 354:
    case 355: case 491: case 642:
    case 26: case 88: case 89: case 114: case 133: case 17: case 217: case 218:
    case 237: case 244: case 285: case 286: case 298: case 299: case 310: case 339:
    case 538: case 361: case 362: case 363: case 364: case 532: case 533: case 486:
    case 544: case 582: case 619: case 629:
    case 95: case 97: case 98: case 99: case 100: case 125: case 126: case 172:
    case 173: case 287: case 335: case 564: case 594: case 654: case 319: case 132:
    case 142: case 143: case 282: case 288: case 289: case 290: case 291: case 292:
    case 293: case 294: case 295: case 316: case 317: case 318:
        return 1;
    case 504:
    case 213:
    case 353:
    case 365:
    case 366:
        return 1;
    case 81:
    case 324:
    case 624:
        return 1;
    case 3:
    case 24:
    case 61:
    case 71:
    case 73:
    case 110:
    case 201:
    case 637:
        return 1;
    case 518:
    case 519:
    case 549:
    case 571:
        return 1;
    case 23:
    case 199:
    case 661:
    case 662:
    case 0:
    case 1:
    case 2:
    case 4:
    case 30:
    case 191:
    case 373:
    case 374:
    case 375:
    case 461:
        return 1;
    default:
        /* The generic default arm (WorldGen.cs 43613-43618). */
        return num >= 0 && num < 693 && !place_tile_special_arm(num);
    }
}

/* WorldGen.PlaceTile 42982-42986. Gated on the type being placed, not occupant. */
static void reset_half_brick_placement_attempt(tr_world_t *w, size_t id,
                                               int32_t num)
{
    if (!resets_half_brick_placement_attempt(num))
        return;
    if (active_at(w, id)
        && tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))
        return;
    set_half(w, id, 0);
    w->state[id].frame_y = 0;
    w->state[id].frame_x = 0;
}

/* WorldGen.cs 38814-38870 PlaceDye */
static int place_dye(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t style)
{
    tr_world_t *w = sim->world;
    size_t id;
    int flag = 0;
    int solid;

    if (!in_array(w, x, y) || !in_array(w, x, y + 1) || !in_array(w, x, y - 1))
        return 0;

    id = tr_tile_id(w, x, y);

    if (style == 7) {
        size_t id_dn = tr_tile_id(w, x, y + 1);
        if (active_at(w, id_dn)) {
            uint16_t t = w->tile_type[id_dn];
            if (t != 3 && t != 51 && t != 61 && t != 73 && t != 74 && t != 184)
                return 0;
        }

        solid = tr_worldgen_solid_tile(sim, x, y - 1, 0);
        if (solid < 0)
            return solid;
        if (solid && !active_at(w, id_dn))
            flag = 1;
    } else {
        size_t id_up = tr_tile_id(w, x, y - 1);
        if (active_at(w, id_up)) {
            uint16_t t = w->tile_type[id_up];
            if (t != 3 && t != 51 && t != 61 && t != 73 && t != 74 && t != 184)
                return 0;
        }

        if (style == 6) {
            size_t id_dn = tr_tile_id(w, x, y + 1);
            if (in_array(w, x - 1, y + 1) && in_array(w, x + 1, y + 1)) {
                if (nactive_at(w, id_dn) && w->tile_type[id_dn] == 80
                    && !active_at(w, tr_tile_id(w, x - 1, y + 1))
                    && !active_at(w, tr_tile_id(w, x + 1, y + 1)))
                    flag = 1;
            }
        } else {
            solid = tr_worldgen_solid_tile(sim, x, y + 1, 0);
            if (solid < 0)
                return solid;
            if (solid && !active_at(w, id_up)) {
                switch (style) {
                case 5:
                    if (w->liquid[id].amount == 255
                        && (w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == 0)
                        flag = 1;
                    break;
                case 8:
                case 9:
                case 10:
                case 11:
                    flag = 1;
                    break;
                default:
                    if (w->liquid[id].amount != 0)
                        break;
                    if (style == 3 || style == 4) {
                        if (w->wall_type[id] == 0)
                            flag = 1;
                    } else {
                        flag = 1;
                    }
                    break;
                }
            }
        }
    }

    if (flag) {
        w->tile_type[id] = 227;
        w->state[id].bits |= TR_STATE_ACTIVE;
        set_half(w, id, 0);
        set_slope(w, id, 0);
        w->state[id].frame_y = 0;
        w->state[id].frame_x = (int16_t)(34 * style);
    }
    return 0;
}

static const int32_t k_flower_planter[] = {
    6, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 24, 27, 30,
    33, 36, 39, 42
};
static const int32_t k_flower_med[] = {
    6, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20
};
static const int32_t k_flower_med_201[] = {
    6, 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 18, 19, 20, 21, 22
};
static const int32_t k_flower_med_637[] = { 6, 7, 8, 9, 10 };

static int32_t next_from_list(tr_rng_stream_t *rng, const int32_t *vals,
                              int32_t n, uint32_t site)
{
    int32_t idx;

    idx = tr_rng_next_max(rng, n, site);
    return vals[idx];
}

/* WorldGen.cs 41945-41963 IsFitToPlaceFlowerIn */
static int is_fit_to_place_flower_in(tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y, int32_t type)
{
    const tr_world_t *w = sim->world;
    int32_t my = max_y(sim);
    size_t down;
    uint16_t t;
    if (y < 1 || y > my - 1)
        return 0;
    if (!in_array(w, x, y + 1))
        return TR_WG_CS_EXCEPTION;
    down = tr_tile_id(w, x, y + 1);
    if (!active_at(w, down) || slope_at(w, down) != 0 || half_at(w, down))
        return 0;
    t = w->tile_type[down];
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

/* WorldGen.cs 43014-43073 PlaceTile plants 3/24/110/201/637. */
static int place_flower_tile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int32_t num)
{
    tr_world_t *w = sim->world;
    size_t id = tr_tile_id(w, i, j);
    size_t id_dn;
    int fit;
    int rc;
    uint16_t wall;
    uint16_t wall_dn;
    int32_t num2;
    int32_t num3;
    int32_t below_type;
    int tall;
    fit = is_fit_to_place_flower_in(sim, i, j, num);
    if (fit < 0)
        return fit;
    if (!fit)
        return TR_WG_OK;
    if (!in_array(w, i, j + 1))
        return TR_WG_CS_EXCEPTION;
    id_dn = tr_tile_id(w, i, j + 1);
    below_type = (int32_t)w->tile_type[id_dn];

    if (num == 24
        && tr_rng_next_max(&sim->gen_rand, 13, SITE_PT_FLOWER_VINE) == 0) {
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = 32;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        return TR_WG_OK;
    }
    if (num == 201
        && tr_rng_next_max(&sim->gen_rand, 13, SITE_PT_FLOWER_VINE) == 0) {
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = 352;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        return TR_WG_OK;
    }

    if (below_type == 78 || below_type == 380 || below_type == 579) {
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        num2 = next_from_list(&sim->gen_rand, k_flower_planter,
                              (int32_t)(sizeof(k_flower_planter)
                                        / sizeof(k_flower_planter[0])),
                              SITE_PT_FLOWER_PLANTER);
        switch (num2) {
        case 21:
        case 24:
        case 27:
        case 30:
        case 33:
        case 36:
        case 39:
        case 42:
            num2 = cs_add(num2, tr_rng_next_max(&sim->gen_rand, 3,
                                                SITE_PT_FLOWER_PLANTER_EXTRA));
            break;
        default:
            break;
        }
        w->state[id].frame_x = (int16_t)(num2 * 18);
        return TR_WG_OK;
    }

    wall = w->wall_type[id];
    wall_dn = w->wall_type[id_dn];
    if (tr_wall_sets_allows_plants_to_grow((int32_t)wall)
        && (int32_t)wall_dn < TR_WALL_ID_COUNT
        && tr_wall_sets_allows_plants_to_grow((int32_t)wall_dn)) {
        tall = tr_rng_next_max(&sim->gen_rand, 50, SITE_PT_FLOWER_TALL) == 0;
        if (!tall && (num == 24 || num == 201))
            tall = tr_rng_next_max(&sim->gen_rand, 40,
                                   SITE_PT_FLOWER_TALL_EVIL) == 0;
        if (tall) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            if (num == 201)
                w->state[id].frame_x = 270;
            else
                w->state[id].frame_x = 144;
            return TR_WG_OK;
        }
        if (tr_rng_next_max(&sim->gen_rand, 35, SITE_PT_FLOWER_MED) == 0
            || (wall >= 63u && wall <= 70u)) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            num3 = next_from_list(&sim->gen_rand, k_flower_med,
                                  (int32_t)(sizeof(k_flower_med)
                                            / sizeof(k_flower_med[0])),
                                  SITE_PT_FLOWER_MED_LIST);
            if (num == 201)
                num3 = next_from_list(&sim->gen_rand, k_flower_med_201,
                                      (int32_t)(sizeof(k_flower_med_201)
                                                / sizeof(k_flower_med_201[0])),
                                      SITE_PT_FLOWER_MED_201);
            if (num == 637)
                num3 = next_from_list(&sim->gen_rand, k_flower_med_637,
                                      (int32_t)(sizeof(k_flower_med_637)
                                                / sizeof(k_flower_med_637[0])),
                                      SITE_PT_FLOWER_MED_637);
            w->state[id].frame_x = (int16_t)(num3 * 18);
            return TR_WG_OK;
        }
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        w->state[id].frame_x = (int16_t)(tr_rng_next_max(&sim->gen_rand, 6,
                                                         SITE_PT_FLOWER_SHORT)
                                         * 18);
    }
    return TR_WG_OK;
}

static int place_cat_tail(tr_worldgen_sim_t *sim, int32_t x, int32_t j,
                          int32_t *out_x, int32_t *out_y)
{
    tr_world_t *w = sim->world;
    int32_t mx = max_x(sim);
    int32_t my = max_y(sim);
    int32_t num = j;
    size_t id;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int32_t k;
    int32_t l;
    int32_t type;
    int32_t num5;
    int rc;

    *out_x = -1;
    *out_y = -1;
    if (x < 50 || x > cs_sub(mx, 50) || num < 50 || num > cs_sub(my, 50))
        return TR_WG_OK;
    if (!in_array(w, x, num))
        return TR_WG_OK;

    id = tr_tile_id(w, x, num);
    if ((active_at(w, id) && w->tile_type[id] != (uint16_t)TR_TILE_GLOWING_MUSHROOM)
        || w->liquid[id].amount == 0 || liquid_type_at(w, id) != 0)
        return TR_WG_OK;

    while (w->liquid[tr_tile_id(w, x, num)].amount > 0 && num > 50)
        num = cs_sub(num, 1);
    num = cs_add(num, 1);
    if (!in_array(w, x, num) || !in_array(w, x, cs_sub(num, 1)))
        return TR_WG_OK;
    if (active_at(w, tr_tile_id(w, x, num))
        || active_at(w, tr_tile_id(w, x, cs_sub(num, 1)))
        || w->liquid[tr_tile_id(w, x, num)].amount == 0
        || liquid_type_at(w, tr_tile_id(w, x, num)) != 0)
        return TR_WG_OK;

    {
        uint16_t wall = w->wall_type[tr_tile_id(w, x, num)];

        if (wall != 0 && wall != 80 && wall != 81 && wall != 69
            && (wall < 63 || wall > 68))
            return TR_WG_OK;
    }

    num2 = 7;
    num3 = 0;
    for (i = cs_sub(x, num2); i <= cs_add(x, num2); i = cs_add(i, 1)) {
        for (k = cs_sub(num, num2); k <= cs_add(num, num2); k = cs_add(k, 1)) {
            size_t nid;

            if (!in_array(w, i, k))
                continue;
            nid = tr_tile_id(w, i, k);
            if (active_at(w, nid)
                && w->tile_type[nid] == (uint16_t)TR_TILE_CATTAIL) {
                num3++;
                break;
            }
        }
    }
    if (num3 > 3)
        return TR_WG_OK;

    /* WorldGen.cs 42307-42310: the type!=71 reject is in the body, so a
     * solid mushroom-grass landing (walk condition false) does not reject. */
    for (l = num; l < cs_sub(my, 50) && in_array(w, x, l)
         && cattail_walk_open(sim, tr_tile_id(w, x, l)); l = cs_add(l, 1)) {
        size_t lid = tr_tile_id(w, x, l);

        if (active_at(w, lid)
            && w->tile_type[lid] != (uint16_t)TR_TILE_GLOWING_MUSHROOM)
            return TR_WG_OK;
    }

    if (cs_sub(l, num) > cs_sub(TR_WG_CAT_TAIL_DISTANCE, 1))
        return TR_WG_OK;
    if (cs_sub(l, num) < 2)
        return TR_WG_OK;
    if (!in_array(w, x, l))
        return TR_WG_OK;

    type = (int32_t)w->tile_type[tr_tile_id(w, x, l)];
    if (!nactive_at(w, tr_tile_id(w, x, l)))
        return TR_WG_OK;
    if (type == 53
        && (x < TR_WORLDGEN_BEACH_DISTANCE_QUERY
            || x > cs_sub(mx, TR_WORLDGEN_BEACH_DISTANCE_QUERY)))
        return TR_WG_OK;
    num5 = cattail_style_for_ground(type);
    if (num5 < 0)
        return TR_WG_OK;

    {
        size_t gid = tr_tile_id(w, x, l);

        if (top_slope_at(w, gid) && sim->gen
            && tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_CATTAIL_SLOPE) != 0)
            set_slope(w, gid, 0);
        else if (top_slope_at(w, gid) || half_at(w, gid))
            return TR_WG_OK;
    }

    num = cs_sub(l, 1);
    if (!in_array(w, x, num) || !in_array(w, x, cs_add(num, 1)))
        return TR_WG_OK;
    write_cattail_cell(w, x, num, 0, (int16_t)num5,
                       tr_tile_id(w, x, cs_add(num, 1)));
    rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
    if (rc < 0)
        return rc;
    *out_x = x;
    *out_y = num;
    return TR_WG_OK;
}

/* WorldGen.cs 42551-42642 GrowCatTail */
static int grow_cat_tail(tr_worldgen_sim_t *sim, int32_t x, int32_t j)
{
    tr_world_t *w = sim->world;
    int32_t my = max_y(sim);
    int32_t num = j;
    int32_t i;
    int rc;

    if (!in_array(w, x, num))
        return TR_WG_ERR_RANGE;
    while (w->liquid[tr_tile_id(w, x, num)].amount > 0 && num > 50) {
        num = cs_sub(num, 1);
        if (!in_array(w, x, num))
            return TR_WG_ERR_RANGE;
    }
    num = cs_add(num, 1);
    if (!in_array(w, x, num))
        return TR_WG_ERR_RANGE;

    for (i = num; i < cs_sub(my, 50); i = cs_add(i, 1)) {
        if (!in_array(w, x, i))
            return TR_WG_ERR_RANGE;
        if (!cattail_walk_open(sim, tr_tile_id(w, x, i)))
            break;
    }

    num = cs_sub(i, 1);
    if (!in_array(w, x, num))
        return TR_WG_ERR_RANGE;
    while (in_array(w, x, num) && active_at(w, tr_tile_id(w, x, num))
           && w->tile_type[tr_tile_id(w, x, num)] == (uint16_t)TR_TILE_CATTAIL)
        num = cs_sub(num, 1);
    num = cs_add(num, 1);
    if (!in_array(w, x, num) || !in_array(w, x, cs_sub(num, 1)))
        return TR_WG_ERR_RANGE;

    if (w->state[tr_tile_id(w, x, num)].frame_x == 90
        && active_at(w, tr_tile_id(w, x, cs_sub(num, 1)))
        && tr_tile_sets_main_tile_cut(
            (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(num, 1))])) {
        rc = tr_worldgen_kill_tile(sim, x, cs_sub(num, 1));
        if (rc < 0)
            return rc;
    }

    if (active_at(w, tr_tile_id(w, x, cs_sub(num, 1))))
        return TR_WG_OK;

    if (w->state[tr_tile_id(w, x, num)].frame_x == 0) {
        w->state[tr_tile_id(w, x, num)].frame_x = 18;
        rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
        if (rc < 0)
            return rc;
    } else if (w->state[tr_tile_id(w, x, num)].frame_x == 18) {
        int32_t style = tr_rng_next_range(&sim->gen_rand, 2, 5,
                                          SITE_PT_CATTAIL_GROW_FX);

        w->state[tr_tile_id(w, x, num)].frame_x = (int16_t)(18 * style);
        write_cattail_cell(w, x, cs_sub(num, 1), 90,
                           w->state[tr_tile_id(w, x, num)].frame_y,
                           tr_tile_id(w, x, num));
        rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
        if (rc < 0)
            return rc;
    } else if (w->state[tr_tile_id(w, x, num)].frame_x == 90) {
        if (w->liquid[tr_tile_id(w, x, cs_sub(num, 1))].amount == 0) {
            int liquid_below = 0;

            if (in_array(w, x, num)
                && w->liquid[tr_tile_id(w, x, num)].amount > 0)
                liquid_below = 1;
            if (in_array(w, x, cs_add(num, 1))
                && w->liquid[tr_tile_id(w, x, cs_add(num, 1))].amount > 0)
                liquid_below = 1;
            if (in_array(w, x, cs_add(num, 2))
                && w->liquid[tr_tile_id(w, x, cs_add(num, 2))].amount > 0)
                liquid_below = 1;
            if (!in_array(w, x, cs_sub(num, 2)))
                return TR_WG_ERR_RANGE;
            if (!active_at(w, tr_tile_id(w, x, cs_sub(num, 2)))
                && liquid_below
                && tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_CATTAIL_GROW_3)
                    == 0) {
                w->state[tr_tile_id(w, x, num)].frame_x = 108;
                write_cattail_cell(w, x, cs_sub(num, 1), 90,
                                   w->state[tr_tile_id(w, x, num)].frame_y,
                                   tr_tile_id(w, x, num));
                rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
                if (rc < 0)
                    return rc;
            } else {
                int32_t num2 = tr_rng_next_max(&sim->gen_rand, 3,
                                               SITE_PT_CATTAIL_GROW_3);

                w->state[tr_tile_id(w, x, num)].frame_x =
                    (int16_t)(126 + num2 * 18);
                write_cattail_cell(w, x, cs_sub(num, 1),
                                   (int16_t)(180 + num2 * 18),
                                   w->state[tr_tile_id(w, x, num)].frame_y,
                                   tr_tile_id(w, x, num));
                rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
                if (rc < 0)
                    return rc;
            }
        } else {
            w->state[tr_tile_id(w, x, num)].frame_x = 108;
            write_cattail_cell(w, x, cs_sub(num, 1), 90,
                               w->state[tr_tile_id(w, x, num)].frame_y,
                               tr_tile_id(w, x, num));
            rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
            if (rc < 0)
                return rc;
        }
    }

    rc = tr_worldgen_square_tile_frame(sim, x, cs_sub(num, 1), 0);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

/* WorldGen.cs 43163 / 43171: Main.tileMoss or tileMossBrick plus SolidTile. */
static int moss_plant_neighbor(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                               int brick)
{
    const tr_world_t *w = sim->world;
    int32_t t;
    int solid;

    if (!in_array(w, x, y))
        return 0;
    t = (int32_t)w->tile_type[tr_tile_id(w, x, y)];
    if (brick) {
        if (!tr_tile_sets_tile_moss_brick(t))
            return 0;
    } else if (!tr_tile_sets_main_tile_moss(t)) {
        return 0;
    }
    solid = tr_worldgen_solid_tile(sim, x, y, 0);
    return solid > 0;
}

/* WorldGen.cs 43162-43177 PlaceTile type 184. Both moss and moss-brick
 * branches can fire independently; each draws Next(3) and SquareTileFrame. */
static int place_moss_plant_184(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                int32_t style)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;
    int hit;

    id = tr_tile_id(w, i, j);
    hit = moss_plant_neighbor(sim, i - 1, j, 0)
        || moss_plant_neighbor(sim, i + 1, j, 0)
        || moss_plant_neighbor(sim, i, j - 1, 0)
        || moss_plant_neighbor(sim, i, j + 1, 0);
    if (hit) {
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = 184;
        w->state[id].frame_x = (int16_t)(style * 18);
        w->state[id].frame_y = (int16_t)(tr_rng_next_max(&sim->gen_rand, 3,
                                                         SITE_PT_MOSS_PLANT_FRAME_Y)
                                         * 18);
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
    }

    hit = moss_plant_neighbor(sim, i - 1, j, 1)
        || moss_plant_neighbor(sim, i + 1, j, 1)
        || moss_plant_neighbor(sim, i, j - 1, 1)
        || moss_plant_neighbor(sim, i, j + 1, 1);
    if (hit) {
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = 184;
        w->state[id].frame_x = (int16_t)(style * 18);
        w->state[id].frame_y = (int16_t)(tr_rng_next_max(&sim->gen_rand, 3,
                                                         SITE_PT_MOSS_PLANT_FRAME_Y)
                                         * 18);
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 43237-43256 TileID.Sets.Torch. */
static int place_torch(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                       int32_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    size_t id = tr_tile_id(w, i, j);
    int ok = 0;
    int32_t sl;
    int32_t t;
    int rc;

    if (w->wall_type[id] > 0)
        ok = 1;
    if (!ok && in_array(w, i - 1, j)
        && active_at(w, tr_tile_id(w, i - 1, j))) {
        sl = slope_at(w, tr_tile_id(w, i - 1, j));
        t = (int32_t)w->tile_type[tr_tile_id(w, i - 1, j)];
        if ((sl == 0 || (sl % 2) != 1)
            && ((runtime_tile_solid(sim, t)
                 && !runtime_tile_solid_top(sim, t)
                 && !tr_tile_sets_not_really_solid(t))
                || tr_tile_sets_is_beam(t)
                || (tr_tile_sets_is_atree_trunk(t)
                    && in_array(w, i - 1, j - 1)
                    && in_array(w, i - 1, j + 1)
                    && tr_tile_sets_is_atree_trunk(
                        (int32_t)w->tile_type[tr_tile_id(w, i - 1, j - 1)])
                    && tr_tile_sets_is_atree_trunk(
                        (int32_t)w->tile_type[tr_tile_id(w, i - 1, j + 1)]))))
            ok = 1;
    }
    if (!ok && in_array(w, i + 1, j)
        && active_at(w, tr_tile_id(w, i + 1, j))) {
        sl = slope_at(w, tr_tile_id(w, i + 1, j));
        t = (int32_t)w->tile_type[tr_tile_id(w, i + 1, j)];
        if ((sl == 0 || (sl % 2) != 0)
            && ((runtime_tile_solid(sim, t)
                 && !runtime_tile_solid_top(sim, t)
                 && !tr_tile_sets_not_really_solid(t))
                || tr_tile_sets_is_beam(t)
                || (tr_tile_sets_is_atree_trunk(t)
                    && in_array(w, i + 1, j - 1)
                    && in_array(w, i + 1, j + 1)
                    && tr_tile_sets_is_atree_trunk(
                        (int32_t)w->tile_type[tr_tile_id(w, i + 1, j - 1)])
                    && tr_tile_sets_is_atree_trunk(
                        (int32_t)w->tile_type[tr_tile_id(w, i + 1, j + 1)]))))
            ok = 1;
    }
    if (!ok && in_array(w, i, j + 1)
        && active_at(w, tr_tile_id(w, i, j + 1))
        && runtime_tile_solid(
            sim, (int32_t)w->tile_type[tr_tile_id(w, i, j + 1)])) {
        int32_t below = (int32_t)w->tile_type[tr_tile_id(w, i, j + 1)];

        if (tr_tile_sets_platforms(below)
            || ((!runtime_tile_solid_top(sim, below)
                 || (below == 380
                     && slope_at(w, tr_tile_id(w, i, j + 1)) == 0))
                && !tr_tile_sets_not_really_solid(below)
                && !half_at(w, tr_tile_id(w, i, j + 1))
                && slope_at(w, tr_tile_id(w, i, j + 1)) == 0))
            ok = 1;
    }
    if (!ok)
        return TR_WG_OK;
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = (uint16_t)type;
    w->state[id].frame_y = (int16_t)(22 * style);
    dirty_id(w, id);
    rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
    return rc;
}

int tr_worldgen_place_tile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int32_t type, bool mute, bool forced, int32_t plr,
                           int32_t style)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int32_t occ;
    int32_t sl;
    int rc = TR_WG_OK;
    int placed;
    int solid_num;
    int overwrite;
    int result = 0;

    (void)plr;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    num = type;
    if (sim->gen && in_array(w, i, j)
        && active_at(w, tr_tile_id(w, i, j))
        && w->tile_type[tr_tile_id(w, i, j)] == 488u)
        return 0;
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return 0;
    if (!in_array(w, i, j))
        return TR_WG_ERR_INVAL;
    id = tr_tile_id(w, i, j);
    /* WorldGen.cs 42875-42881: evil seeds on mud become jungle evil grass. */
    if (active_at(w, id) && w->tile_type[id] == 59) {
        if (num == 23)
            num = 661;
        else if (num == 199)
            num = 662;
    }

    solid_num = tr_worldgen_tile_solid(sim, num);
    if (solid_num < 0)
        solid_num = tr_worldgen_tbl_solid(num);

    /* WorldGen.cs 42884: grass/evil/moss overwrite of an occupied cell. */
    overwrite = 0;
    if (active_at(w, id)) {
        occ = (int32_t)w->tile_type[id];
        if ((num == 23 || num == 199 || num == 2 || num == 109) && occ == 0)
            overwrite = 1;
        else if ((num == 60 || num == 661 || num == 662 || num == 70)
                 && occ == 59)
            overwrite = 1;
        else if (num == 633 && occ == 57)
            overwrite = 1;
    }
    if (!(forced || place_tile_empty(sim, i, j) || !solid_num || overwrite))
        return 0;
    if (num == 23 && (!active_at(w, id) || w->tile_type[id] != 0))
        return 0;
    if (num == 199 && (!active_at(w, id) || w->tile_type[id] != 0))
        return 0;
    if (num == 2 && (!active_at(w, id) || w->tile_type[id] != 0))
        return 0;
    if (num == 109 && (!active_at(w, id) || w->tile_type[id] != 0))
        return 0;
    if (num == 60 && (!active_at(w, id) || w->tile_type[id] != 59))
        return 0;
    if (num == 661 && (!active_at(w, id) || w->tile_type[id] != 59))
        return 0;
    if (num == 662 && (!active_at(w, id) || w->tile_type[id] != 59))
        return 0;
    if (num == 70 && (!active_at(w, id) || w->tile_type[id] != 59))
        return 0;
    if (num == 633 && (!active_at(w, id) || w->tile_type[id] != 57))
        return 0;

    /* WorldGen.cs 42957 hanging drips. bottomSlope is slope 3 or 4. */
    if (num == 373 || num == 374 || num == 375 || num == 461) {
        if (!in_array(w, i, j - 1))
            return 0;
        sl = slope_at(w, tr_tile_id(w, i, j - 1));
        if (sl == 3 || sl == 4)
            return 0;
    }

    /* WorldGen.cs 42943-42954. Coral needs empty above and a solid,
     * non-half, slope-0 floor. OOB neighbors are dummy inactive tiles. */
    if (num == 81) {
        size_t below_id;
        int32_t below_type;
        int below_solid;

        if (in_array(w, i, j - 1)
            && active_at(w, tr_tile_id(w, i, j - 1)))
            return 0;
        if (!in_array(w, i, j + 1))
            return 0;
        below_id = tr_tile_id(w, i, j + 1);
        below_type = (int32_t)w->tile_type[below_id];
        below_solid = tr_worldgen_tile_solid(sim, below_type);
        if (below_solid < 0)
            below_solid = tr_worldgen_tbl_solid(below_type);
        if (!active_at(w, below_id) || !below_solid
            || half_at(w, below_id) || slope_at(w, below_id) != 0)
            return 0;
    }

    if (w->liquid[id].amount > 0
        || (w->liquid[id].flags & TR_LIQUID_CHECKING) != 0) {
        switch (num) {
        case 4:
            /* WorldGen.cs 42962. Underwater torch styles only. */
            if (style != 8 && style != 11 && style != 17)
                return 0;
            break;
        case 3:
        case 24:
        case 27:
        case 32:
        case 51:
        case 69:
        case 72:
        case 201:
        case 352:
        case 529:
        case 624:
        case 637:
        case 656:
            return 0;
        default:
            if (tr_tile_sets_torch(num) && num != 4)
                return TR_WG_ERR_UNIMPLEMENTED;
            break;
        }
    }

    if (!place_tile_type_supported(num)) {
        fprintf(stderr, "UNIMP PlaceTile type=%d x=%d y=%d\n", (int)num, (int)i,
                (int)j);
        fflush(stderr);
        return TR_WG_ERR_UNIMPLEMENTED;
    }

    reset_half_brick_placement_attempt(w, id, num);

    switch (num) {
    case 10:
        if (!in_array(w, i, j - 3) || !in_array(w, i, j + 3))
            return 0;
        if (!active_at(w, tr_tile_id(w, i, j - 1))
            && !active_at(w, tr_tile_id(w, i, j - 2))
            && active_at(w, tr_tile_id(w, i, j - 3))
            && runtime_tile_solid(
                sim, (int32_t)w->tile_type[tr_tile_id(w, i, j - 3)])) {
            placed = place_door(sim, i, j - 1, style);
            if (placed < 0)
                return placed;
            rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
            if (rc < 0)
                return rc;
        } else {
            if (active_at(w, tr_tile_id(w, i, j + 1))
                || active_at(w, tr_tile_id(w, i, j + 2))
                || !active_at(w, tr_tile_id(w, i, j + 3))
                || !runtime_tile_solid(
                    sim, (int32_t)w->tile_type[tr_tile_id(w, i, j + 3)]))
                return 0;
            placed = place_door(sim, i, j + 1, style);
            if (placed < 0)
                return placed;
            rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
            if (rc < 0)
                return rc;
        }
        break;
    case 15: case 216: case 338: case 390:
        /* WorldGen.cs 43417-43427 Place1x2, SquareTileFrame. */
        rc = place_1x2(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;

    case 34:
        rc = place_chand(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 94: case 95: case 97: case 98: case 99: case 100: case 125: case 126:
    case 172: case 173: case 287:
        /* WorldGen.cs 43563-43574 Place2x2(num, style). */
        rc = place_2x2(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        break;
    case 101: case 102: case 463:
        /* WorldGen.cs 43522-43527 Place3x4, SquareTileFrame. */
        rc = place_3x4(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 242:
        rc = place_6x4_wall(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        break;
    case 245:
        rc = place_2x3_wall(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        break;
    case 246:
        rc = place_3x2_wall(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        break;
    case 136:
    case 442: {
        /* WorldGen.cs 43214-43245: a switch (136) or dart-trap-style 442
         * sticks to a solid side block (or a beam, or a tree trunk with
         * trunk above and below), a solid floor, or (136 only) a wall. */
        int ok = 0, side;
        if (!in_array(w, i - 1, j - 1) || !in_array(w, i + 1, j + 1))
            return TR_WG_CS_EXCEPTION;
        for (side = -1; side <= 1 && !ok; side += 2) {
            size_t sid = tr_tile_id(w, i + side, j);
            int32_t st_t = (int32_t)w->tile_type[sid];
            int st;
            if (!nactive_at(w, sid) || half_at(w, sid) || tr_tile_sets_not_really_solid(st_t)
                || slope_at(w, sid) != 0)
                continue;
            st = tr_worldgen_solid_tile(sim, i + side, j, 0);
            if (st < 0)
                return st;
            if (st || tr_tile_sets_is_beam(st_t)
                || (st_t == 5 && w->tile_type[tr_tile_id(w, i + side, j - 1)] == 5
                    && w->tile_type[tr_tile_id(w, i + side, j + 1)] == 5))
                ok = 1;
        }
        if (!ok) {
            size_t bid = tr_tile_id(w, i, j + 1);
            if (nactive_at(w, bid) && !half_at(w, bid) && slope_at(w, bid) == 0) {
                int st = tr_worldgen_solid_tile(sim, i, j + 1, 0);
                if (st < 0)
                    return st;
                ok = st;
            }
        }
        if (!ok && num == 136 && w->wall_type[id] > 0)
            ok = 1;
        if (ok) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            dirty_id(w, id);
            rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
            if (rc < 0)
                return rc;
        }
        break;
    }
    case 149: {
        /* WorldGen.cs 43319-43326: SolidTile on any side, frameX 18 * style. */
        int st, k2;
        static const int8_t dx[4] = { -1, 1, 0, 0 }, dy[4] = { 0, 0, -1, 1 };
        int ok = 0;
        for (k2 = 0; k2 < 4 && !ok; k2++) {
            st = tr_worldgen_solid_tile(sim, i + dx[k2], j + dy[k2], 0);
            if (st < 0)
                return st;
            ok = st;
        }
        if (ok) {
            w->state[id].frame_x = (int16_t)(18 * style);
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            dirty_id(w, id);
            rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
            if (rc < 0)
                return rc;
        }
        break;
    }
    case 380:
        /* WorldGen.cs 43601-43604 planter box: frameY 18 * style. */
        w->state[id].frame_y = (int16_t)(18 * style);
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        break;
    case 19:
        /* WorldGen.cs 43587-43590. frameX stays 0 from the half-brick
         * reset; SquareTileFrame of the platform writes it. */
        w->state[id].frame_y = (int16_t)(18 * style);
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        break;
    case 624:
        /* WorldGen.cs 42994-43003 Abigail's flower. */
        if ((!active_at(w, id) || tr_tile_sets_main_tile_cut((int32_t)w->tile_type[id])
             || tr_tile_sets_breakable_when_placing((int32_t)w->tile_type[id]))) {
            int ok = abigail_ground(sim, i, j);
            if (ok < 0)
                return ok;
            if (ok) {
                w->state[id].bits |= TR_STATE_ACTIVE;
                w->tile_type[id] = 624u;
                w->state[id].bits &= ~(uint32_t)(TR_STATE_HALF_BLOCK | TR_STATE_SLOPE_MASK);
                w->state[id].frame_x = 0;
                w->state[id].frame_y = 0;
            }
        }
        break;
    case 81:
        /* WorldGen.cs 43582-43586 after the 42943-42954 floor gate. */
        w->state[id].frame_x = (int16_t)(26 * tr_rng_next_max(
            &sim->gen_rand, 6, SITE_PT_CORAL_FRAME));
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        break;
    case 324:
        /* WorldGen.cs 43507-43511 Place1x1 then SquareTileFrame. The
         * outer PlaceTile SquareTileFrame still runs if active. */
        rc = place_1x1(sim, i, j, num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 27:
        rc = place_sunflower(sim, i, j, (uint16_t)num);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 0:
    case 1:
    case 2:
    case 23:
    case 199:
    case 661:
    case 662:
    case 30:
    case 191:
    case 373:
    case 374:
    case 375:
    case 461:
        /* WorldGen.cs 43604-43609 PlaceTile default branch. Dirt 0, stone 1,
         * grass 2, wood 30, living wood 191, hanging drips 373-375/461. */
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        dirty_id(w, id);
        break;
    case 4:
        rc = place_torch(sim, i, j, num, style);
        if (rc < 0)
            return rc;
        break;
    case 53:
        /* WorldGen.cs 43604-43609 PlaceTile default branch. Sand from
         * Projectile.Kill aiStyle 10. */
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        /* WorldGen.cs 43614-43616: celebrationmk10 sand paint. */
        if (sim->identity.tenth_anniversary && !sim->identity.remix)
            w->state[id].bits = (w->state[id].bits & ~TR_STATE_TILE_COLOR_MASK)
                                | ((uint32_t)7 << TR_STATE_TILE_COLOR_SHIFT);
        break;
    case 59:
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        break;
    case 51:
        /* WorldGen.cs 43604-43609 PlaceTile default branch. Cobweb is not
         * frameImportant; skipFramingDuringGen may leave frameX/Y as stored. */
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        break;
    case 127:
        /* WorldGen.cs 43604-43609 PlaceTile default branch. Ice Rod frost
         * block. ResetsHalfBrickPlacementAttempt already zeroed frames. */
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        break;
    case 213:
    case 353:
    case 365:
    case 366:
    case 504:
        /* WorldGen.cs 43604-43609 PlaceTile default branch. Rope coil
         * tiles 213/353/365/366. Projectile.cs 20265-20305. Mystic Snake
         * rope 504 (AI_155_SpawnRopeIn, Projectile.cs 36611). */
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        break;
    case 130:
    case 162:
        /* WorldGen.cs 43604-43609 PlaceTile default branch. Checkpoint
         * unused tiles store frameX/Y -1; SquareTileFrame maybe_reframe
         * at 64381 needs old frameX/Y >= 0, so reset to 0 first. */
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        w->state[id].frame_x = 0;
        w->state[id].frame_y = 0;
        break;
    case 137:
        /* WorldGen.cs 43285-43288 */
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        w->state[id].frame_y = (int16_t)(18 * style);
        break;
    case 129:
        /* Crystal shard. WorldGen.cs 43145-43151 (critters lane). */
        if (tr_worldgen_solid_tile(sim, i - 1, j, 0) > 0
            || tr_worldgen_solid_tile(sim, i + 1, j, 0) > 0
            || tr_worldgen_solid_tile(sim, i, j - 1, 0) > 0
            || tr_worldgen_solid_tile(sim, i, j + 1, 0) > 0) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            w->state[id].frame_x = (int16_t)(style * 18);
            rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
            if (rc < 0)
                return rc;
        }
        break;
    case 178:
        /* WorldGen.cs 43153-43160 case 178. */
        if (tr_worldgen_solid_tile(sim, i - 1, j, 1) > 0
            || tr_worldgen_solid_tile(sim, i + 1, j, 1) > 0
            || tr_worldgen_solid_tile(sim, i, j - 1, 0) > 0
            || tr_worldgen_solid_tile(sim, i, j + 1, 0) > 0) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            w->state[id].frame_x = (int16_t)(style * 18);
            w->state[id].frame_y = (int16_t)(tr_rng_next_max(&sim->gen_rand, 3,
                                                             SITE_PT_EXPOSED_GEM_FRAME_Y) * 18);
            rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
            if (rc < 0)
                return rc;
        }
        break;
    case 184:
        /* WorldGen.cs 43162-43177. */
        rc = place_moss_plant_184(sim, i, j, style);
        if (rc < 0)
            return rc;
        break;
    case 485:
        placed = place_object_485(sim, i, j, style);
        if (placed < 0)
            return placed;
        if (placed)
            rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 567: {
        /* WorldGen.cs 43431-43433, WorldGen.PlaceGnome WorldGen.cs 38817-38820: PlaceObject(x, y, 567,
         * mute: false, style), then PlaceTile's SquareTileFrame. */
        int32_t res = 0;
        rc = tr_worldgen_tile_object_hook(sim, 0, i, j, 567, style, -1, -1, &res);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    }
    case 21:
    case 467: {
        /* TileID.Sets.BasicChest arm WorldGen.cs 43490-43494: PlaceChest
         * (notNearOtherChests false), SquareTileFrame. */
        int32_t res = -1;
        rc = tr_worldgen_tile_object_hook(sim, 1, i, j, num, style, 1, -1, &res);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    }
    case 227:
        placed = place_dye(sim, i, j, style);
        if (placed < 0)
            return placed;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 3:
    case 24:
    case 110:
    case 201:
    case 637:
        rc = place_flower_tile(sim, i, j, num);
        if (rc < 0)
            return rc;
        break;
    case 656:
        if ((!active_at(w, id) || tr_tile_sets_main_tile_cut((int32_t)w->tile_type[id])
             || tr_tile_sets_breakable_when_placing((int32_t)w->tile_type[id]))
            && has_valid_ground_for_glow_tulip_below_spot(sim, i, j)) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = 656;
            set_half(w, id, 0);
            set_slope(w, id, 0);
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
        }
        break;
    case 61: {
        /* WorldGen.cs 43074-43106. */
        int32_t j1 = cs_add(j, 1);
        size_t down_id;
        int32_t rock_ok;

        if (j1 >= max_y(sim) || !in_array(w, i, j1))
            break;
        down_id = tr_tile_id(w, i, j1);
        if (!active_at(w, down_id) || slope_at(w, down_id) != 0
            || half_at(w, down_id)
            || w->tile_type[down_id] != (uint16_t)TR_TILE_JUNGLE_GRASS)
            break;
        rock_ok = ((double)j > sim->main_rock_layer) || sim->identity.remix;
        if (tr_rng_next_max(&sim->gen_rand, 16, SITE_PT_JUNGLE_THORN) == 0
            && (double)j > sim->main_world_surface) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)TR_TILE_JUNGLE_THORNS;
            rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
            if (rc < 0)
                return rc;
        } else if (tr_rng_next_max(&sim->gen_rand, 60, SITE_PT_JUNGLE_RARE1) == 0
                   && rock_ok) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            w->state[id].frame_x = 144;
        } else if (tr_rng_next_max(&sim->gen_rand, 230, SITE_PT_JUNGLE_RARE2)
                   == 0 && rock_ok) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            w->state[id].frame_x = 162;
        } else if (tr_rng_next_max(&sim->gen_rand, 15, SITE_PT_JUNGLE_STYLE)
                   == 0) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            if (tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_JUNGLE_STYLE_SUB)
                != 0)
                w->state[id].frame_x = (int16_t)(
                    tr_rng_next_max(&sim->gen_rand, 2, SITE_PT_JUNGLE_STYLE_2)
                    * 18 + 108);
            else
                w->state[id].frame_x = (int16_t)(
                    tr_rng_next_max(&sim->gen_rand, 13,
                                    SITE_PT_JUNGLE_STYLE_13)
                    * 18 + 180);
        } else {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            w->state[id].frame_x = (int16_t)(
                tr_rng_next_max(&sim->gen_rand, 6, SITE_PT_JUNGLE_BASIC) * 18);
        }
        break;
    }
    case 71: {
        /* WorldGen.cs 43122-43143. */
        int32_t j1 = cs_add(j, 1);
        size_t down_id;
        int32_t cx = -1;
        int32_t cy = -1;

        if (j1 >= max_y(sim) || !in_array(w, i, j1))
            break;
        down_id = tr_tile_id(w, i, j1);
        if (!active_at(w, down_id) || slope_at(w, down_id) != 0
            || half_at(w, down_id)
            || w->tile_type[down_id] != (uint16_t)TR_TILE_CORE_MUSHROOM_GRASS)
            break;
        if ((double)j > sim->main_world_surface) {
            rc = place_cat_tail(sim, i, j, &cx, &cy);
            if (rc < 0)
                return rc;
        }
        if (tr_worldgen_in_world_sim(sim, cx, cy, 0)) {
            if (sim->gen) {
                int32_t num4 = tr_rng_next_max(&sim->gen_rand, 14,
                                               SITE_PT_CATTAIL_GROW);
                int32_t k;

                for (k = 0; k < num4; k = cs_add(k, 1)) {
                    rc = grow_cat_tail(sim, cx, cy);
                    if (rc < 0)
                        return rc;
                }
                rc = tr_worldgen_square_tile_frame(sim, cx, cy, 1);
                if (rc < 0)
                    return rc;
            }
        } else {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            w->state[id].frame_x = (int16_t)(
                tr_rng_next_max(&sim->gen_rand, 5, SITE_PT_MUSHROOM_FRAME)
                * 18);
        }
        break;
    }
    case 138: case 411: case 484: case 664: case 335: case 564: case 594: case 654:
    case 319: case 132: case 142: case 143: case 282: case 288: case 289: case 290:
    case 291: case 292: case 293: case 294: case 295: case 316: case 317: case 318:
        /* WorldGen.cs 43197-43205 Place2x2(num, 0). */
        rc = place_2x2(sim, i, j, (uint16_t)num, 0);
        if (rc < 0)
            return rc;
        break;
    case 165:
        rc = place_tight(sim, i, j);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 14: case 26: case 77: case 86: case 87: case 88: case 89: case 114: case 133:
    case 17: case 186: case 187: case 215: case 217: case 218: case 377: case 469:
        /* WorldGen.cs 43378-43394 and 43465-43470: Place3x2(num, style),
         * SquareTileFrame. */
        rc = place_3x2(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 488: case 237: case 244: case 285: case 286: case 298: case 299: case 310:
    case 339: case 538: case 361: case 362: case 363: case 364: case 532: case 533:
    case 486: case 544: case 582: case 619: case 629:
        /* WorldGen.cs 43300-43301: Place3x2(num) with style 0 and no
         * SquareTileFrame in the arm (the outer one still runs). */
        rc = place_3x2(sim, i, j, (uint16_t)num, 0);
        if (rc < 0)
            return rc;
        break;
    case 16: case 18: case 29: case 103: case 134: case 462:
        /* WorldGen.cs 43436-43444 Place2x1, SquareTileFrame. */
        rc = place_2x1(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 91:
        rc = place_banner(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 240: case 440:
        /* WorldGen.cs 43339-43344 Place3x3Wall (no SquareTileFrame in the arm). */
        rc = place_3x3_wall(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        break;
    case 334:
        /* WorldGen.cs 43311-43318: Place3x3Wall(334, style == -1 ? 1 : 0),
         * SquareTileFrame. */
        rc = place_3x3_wall(sim, i, j, 334, style == -1 ? 1 : 0);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 20: {
        /* WorldGen.cs 43403-43416 TreeSapling: Place1x2(20, 0) on a grass,
         * sand or snow-type floor (SaplingGrowthType is empty without mods). */
        int32_t bt;
        if (!in_array(w, i, j + 1))
            return TR_WG_CS_EXCEPTION;
        bt = (int32_t)w->tile_type[tr_tile_id(w, i, j + 1)];
        if (active_at(w, tr_tile_id(w, i, j + 1))
            && (bt == 2 || bt == 109 || bt == 147 || bt == 60 || bt == 23 || bt == 199
                || bt == 661 || bt == 662 || bt == 53 || bt == 234 || bt == 116
                || bt == 112)) {
            rc = place_1x2(sim, i, j, 20, 0);
            if (rc < 0)
                return rc;
            rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
            if (rc < 0)
                return rc;
        }
        break;
    }
    case 106: case 212: case 219: case 220: case 228: case 231: case 243: case 247:
    case 283: case 300: case 301: case 302: case 303: case 304: case 305: case 306:
    case 307: case 308: case 354: case 355: case 491: case 642:
        /* WorldGen.cs 43361-43363 Place3x3, SquareTileFrame. */
        rc = place_3x3(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 104: case 105: case 207: case 320: case 337: case 349: case 356: case 378:
    case 410: case 456: case 465: case 480: case 506: case 509: case 531: case 545:
    case 591: case 592: case 657: case 658: case 663:
        /* WorldGen.cs 43451-43489 Place2xX(num, style), SquareTileFrame. */
        rc = place_2x_x(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 419: case 420: case 423: case 424: case 429: case 445:
        /* WorldGen.cs 43501-43509 PlaceLogicTiles, SquareTileFrame. */
        rc = place_logic_tiles(sim, i, j, num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 55: case 425: case 510: case 511:
        /* WorldGen.cs 43547-43551 PlaceSign. */
        rc = place_sign(sim, i, j, (uint16_t)num);
        if (rc < 0)
            return rc;
        break;
    case 42: case 270: case 271:
        /* WorldGen.cs 43541-43546 Place1x2Top, SquareTileFrame. */
        rc = place_1x2_top(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 85: case 376: case 457:
        /* WorldGen.cs 43207-43208 and 43553-43555 Place2x2Horizontal. */
        rc = place_2x2_horizontal(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        break;
    case 92: case 93: case 453:
        /* WorldGen.cs 43445-43450 Place1xX, SquareTileFrame. */
        rc = place_1x_x(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 35: case 139:
        /* WorldGen.cs 43327-43330 PlaceMB, SquareTileFrame. */
        rc = place_mb(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 79: case 90:
        /* WorldGen.cs 43579-43586 Place4x2 with Main.player[plr].direction. */
        if (plr > -1 && sim->place_player_direction == 0)
            return TR_WG_ERR_UNIMPLEMENTED;
        rc = place_4x2(sim, i, j, (uint16_t)num,
                       plr > -1 ? sim->place_player_direction : 1, style);
        if (rc < 0)
            return rc;
        break;
    case 96: case 254:
        /* WorldGen.cs 43194-43195 and 43576-43577 Place2x2Style. */
        rc = place_2x2_style(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        break;
    case 464: case 466:
        /* WorldGen.cs 43528-43532 Place5x4, SquareTileFrame. */
        rc = place_5x4(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 235:
        /* WorldGen.cs 43335-43337 Place3x1, SquareTileFrame. */
        rc = place_3x1(sim, i, j, (uint16_t)num, 0);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 241:
        /* WorldGen.cs 43351-43352 Place4x3Wall. */
        rc = place_4x3_wall(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        break;
    case 128: case 269:
        /* WorldGen.cs 43303-43310 PlaceMan / PlaceWoman, SquareTileFrame. */
        rc = place_mannequin(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 209:
        /* WorldGen.cs 43588-43589 PlaceCannon. */
        rc = place_cannon(sim, i, j, (uint16_t)num, style);
        if (rc < 0)
            return rc;
        break;
    case 171:
        /* WorldGen.cs 43191-43192 PlaceXmasTree. */
        rc = place_xmas_tree(sim, i, j, 171);
        if (rc < 0)
            return rc;
        break;
    case 236: case 238:
        /* WorldGen.cs 43395-43402 PlaceJunglePlant, SquareTileFrame. */
        rc = tr_worldgen_place_jungle_plant(sim, i, j, (uint16_t)num,
                                            num == 236 ? tr_rng_next_max(&sim->gen_rand, 3, 43396u) : 0, 0);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 28:
        /* WorldGen.cs 43537-43540 PlacePot(genRand.Next(4)), SquareTileFrame. */
        rc = tr_worldgen_place_pot(sim, i, j, 28, tr_rng_next_max(&sim->gen_rand, 4, 43538u));
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 275: case 276: case 277: case 278: case 279: case 280: case 281: case 296:
    case 297: case 309: case 358: case 359: case 413: case 414: case 542:
        /* WorldGen.cs 43297-43298 Place6x3 (no SquareTileFrame in the arm). */
        rc = place_6x3(sim, i, j, (uint16_t)num);
        if (rc < 0)
            return rc;
        break;
    case 13: case 33: case 49: case 50: case 78: case 174: case 372: case 646:
        /* WorldGen.cs 43367-43377 PlaceOnTable1x1, SquareTileFrame. */
        rc = place_on_table_1x1(sim, i, j, num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 36: case 135: case 141: case 144: case 210: case 239: case 476: case 494:
        /* WorldGen.cs 43510-43521 Place1x1, SquareTileFrame. */
        rc = place_1x1(sim, i, j, num, style);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        break;
    case 73:
    case 332:
        /* WorldGen.cs 43604-43609 default branch. */
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)num;
        break;
    case 314:
        /* WorldGen.cs 43597-43598 Minecart.PlaceTrack. */
        rc = tr_worldgen_minecart_place_track(sim, i, j, style);
        if (rc < 0)
            return rc;
        break;
    case 82:
    case 83:
    case 84:
        placed = tr_worldgen_place_alch(sim, i, j, style);
        if (placed < 0)
            return placed;
        break;
    case 518:
        /* WorldGen.cs 43107-43108 PlaceLilyPad. */
        placed = tr_worldgen_place_lily_pad(sim, i, j);
        if (placed < 0)
            return placed;
        break;
    case 519: {
        int32_t px;
        int32_t py;

        /* WorldGen.cs 43110-43111 PlaceCatTail. Point is discarded. */
        placed = tr_worldgen_place_cat_tail(sim, i, j, &px, &py);
        if (placed < 0)
            return placed;
        break;
    }
    case 571:
        /* WorldGen.cs 43116-43117 PlaceBamboo. */
        placed = tr_worldgen_place_bamboo(sim, i, j);
        if (placed < 0)
            return placed;
        break;
    case 529: {
        int planted = 0;

        /* WorldGen.cs 43121-43122 PlantSeaOat; the bool is discarded. */
        rc = tr_worldgen_place_tile_sea_oat(sim, i, j, &planted);
        if (rc < 0)
            return rc;
        break;
    }
    case 549:
        /* WorldGen.cs 43119-43120 PlaceUnderwaterPlant. */
        rc = tr_worldgen_place_underwater_plant(sim, 549, i, j);
        if (rc < 0)
            return rc;
        break;
    default:
        if (num >= 0 && num < 693 && !place_tile_special_arm(num)) {
            /* WorldGen.PlaceTile generic default arm WorldGen.cs 43613-43618. */
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)num;
            /* WorldGen.cs 43614-43616: celebrationmk10 sand paint. */
            if ((num == 53 || num == 396 || num == 397)
                && sim->identity.tenth_anniversary && !sim->identity.remix)
                w->state[id].bits = (w->state[id].bits & ~TR_STATE_TILE_COLOR_MASK)
                                    | ((uint32_t)7 << TR_STATE_TILE_COLOR_SHIFT);
            dirty_id(w, id);
            break;
        }
        return TR_WG_ERR_UNIMPLEMENTED;
    }

    if (active_at(w, id)) {
        if (type == 54 || type == 541 || type == 328 || type == 470
            || type == 459) {
            rc = tr_worldgen_square_wall_frame(sim, i, j, true);
            if (rc < 0)
                return rc;
        }
        rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        result = 1;
    }
    (void)mute;
    return result;
}

int tr_worldgen_place_tight(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    return place_tight(sim, x, y);
}

/* WorldGen.cs 32013-32059 PlaceSmallPile. */
int tr_worldgen_place_small_pile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                 int32_t x_style, int32_t y_style,
                                 uint16_t type)
{
    tr_world_t *w;
    int16_t frame_y;
    int16_t frame_x;
    int st0;
    int st1;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!in_array(w, i, j) || !in_array(w, i + 1, j)
        || !in_array(w, i, j + 1) || !in_array(w, i + 1, j + 1))
        return 0;
    /* WorldGen.cs 32029 Tile.lava() is the liquid-type bit, not amount. */
    if (tr_worldgen_tile_lava(w, tr_tile_id(w, i, j)))
        return 0;
    frame_y = (int16_t)(y_style * 18);
    frame_x = (int16_t)(x_style * 18);
    if (y_style == 1) {
        int flag = 0;

        frame_x = (int16_t)(x_style * 36);
        st0 = tr_worldgen_solid_tile2(sim, i, j + 1);
        st1 = tr_worldgen_solid_tile2(sim, i + 1, j + 1);
        if (st0 < 0)
            return st0;
        if (st1 < 0)
            return st1;
        if (st0 && st1 && !active_at(w, tr_tile_id(w, i, j))
            && !active_at(w, tr_tile_id(w, i + 1, j)))
            flag = 1;
        if (flag) {
            write_tile_frame(w, i, j, type, frame_x, frame_y);
            write_tile_frame(w, i + 1, j, type,
                             (int16_t)((int32_t)frame_x + 18), frame_y);
            return 1;
        }
        return 0;
    }
    st0 = tr_worldgen_solid_tile2(sim, i, j + 1);
    if (st0 < 0)
        return st0;
    if (st0 && !active_at(w, tr_tile_id(w, i, j))) {
        write_tile_frame(w, i, j, type, frame_x, frame_y);
        return 1;
    }
    return 0;
}

/* WorldGen.cs 38872-38912 PlacePot. */
int tr_worldgen_place_pot(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style)
{
    tr_world_t *w;
    int flag;
    int32_t i;
    int32_t num;
    int32_t k;
    int32_t l;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    flag = 1;
    if (sim->identity.remix
        && (double)x > (double)max_x(sim) * 0.48
        && (double)x < (double)max_x(sim) * 0.52
        && y > max_y(sim) - 220)
        flag = 0;

    for (i = x; i < x + 2; i++) {
        int32_t j;
        size_t below;
        int solid;

        for (j = y - 1; j < y + 1; j++) {
            if (!in_array(w, i, j))
                return 0;
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        if (!in_array(w, i, y + 1))
            return 0;
        below = tr_tile_id(w, i, y + 1);
        solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[below]);
        if (solid < 0)
            solid = tr_worldgen_tbl_solid((int32_t)w->tile_type[below]);
        if (!nactive_at(w, below) || half_at(w, below) || slope_at(w, below) != 0
            || !solid)
            flag = 0;
    }

    if (flag) {
        num = tr_rng_next_max(&sim->gen_rand, 3, SITE_PT_POT_FRAME) * 36;
        for (k = 0; k < 2; k++) {
            for (l = -1; l < 1; l++) {
                int32_t num2 = k * 18 + num;
                int32_t num3 = (l + 1) * 18;
                int32_t tx = x + k;
                int32_t ty = y + l;
                size_t id;

                if (!in_array(w, tx, ty))
                    return 0;
                id = tr_tile_id(w, tx, ty);
                w->tile_type[id] = type;
                w->state[id].bits |= TR_STATE_ACTIVE;
                w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
                w->state[id].frame_x = (int16_t)num2;
                w->state[id].frame_y = (int16_t)(num3 + style * 36);
            }
        }
        return 1;
    }

    return 0;
}

/* WorldGen.cs 28867-28920 Place2xX */
int tr_worldgen_place_2x_x(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           uint16_t type, int32_t style)
{
    return place_2x_x(sim, x, y, type, style);
}

/* WorldGen.cs 36150-36177 SwitchFountain */
int tr_worldgen_switch_fountain(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    int32_t num3;
    int32_t num4;
    int32_t num;
    int32_t num2;
    int32_t k;
    int32_t l;
    size_t id;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (!in_array(w, i, j))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, i, j);
    for (num3 = (int32_t)w->state[id].frame_x / 18; num3 >= 2; num3 -= 2) {
    }
    num4 = (int32_t)w->state[id].frame_y / 18;
    if (num4 >= 4)
        num4 -= 4;
    num = i - num3;
    num2 = j - num4;
    for (k = num; k < num + 2; k++) {
        for (l = num2; l < num2 + 4; l++) {
            if (!in_array(w, k, l))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, k, l);
            if (active_at(w, id) && (int32_t)w->tile_type[id] == 207) {
                if (w->state[id].frame_y < 72)
                    w->state[id].frame_y = (int16_t)(w->state[id].frame_y + 72);
                else
                    w->state[id].frame_y = (int16_t)(w->state[id].frame_y - 72);
            }
        }
    }
    return TR_WG_OK;
}
