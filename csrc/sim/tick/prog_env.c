/*
 * Legal Terraria Progression RL ABI implementation.
 * Drives the client-faithful tick (client_frame + tr_tick_apply_action +
 * tr_tick_run_in_world + tr_tick_player_craft) with zero teleports,
 * zero auto-aim, and zero item injection.
 */

#include "terraria/prog_env.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/client_frame.h"
#include "terraria/item/item.h"
#include "terraria/player/player.h"
#include "terraria/tables/recipes.h"
#include "terraria/tick_driver.h"

enum {
    PG_DUMMY_CRAFT_ID = 999999
};

/* Item IDs (Terraria/ID/ItemID.cs) */
enum {
    PG_IT_IRON_PICK = 1,            /* ItemID.IronPickaxe, ItemID.cs:1651 */
    PG_IT_DIRT = 2,                 /* ItemID.DirtBlock, ItemID.cs:1652 */
    PG_IT_STONE = 3,                /* ItemID.StoneBlock, ItemID.cs:1653 */
    PG_IT_TORCH = 8,                /* ItemID.Torch, ItemID.cs:1658 */
    PG_IT_WOOD = 9,                 /* ItemID.Wood, ItemID.cs:1659 */
    PG_IT_IRON_ORE = 11,            /* ItemID.IronOre, ItemID.cs:1661 */
    PG_IT_COPPER_ORE = 12,          /* ItemID.CopperOre, ItemID.cs:1662 */
    PG_IT_GOLD_ORE = 13,            /* ItemID.GoldOre, ItemID.cs:1663 */
    PG_IT_SILVER_ORE = 14,          /* ItemID.SilverOre, ItemID.cs:1664 */
    PG_IT_GOLD_BAR = 19,            /* ItemID.GoldBar, ItemID.cs:1669 */
    PG_IT_COPPER_BAR = 20,          /* ItemID.CopperBar, ItemID.cs:1670 */
    PG_IT_SILVER_BAR = 21,          /* ItemID.SilverBar, ItemID.cs:1671 */
    PG_IT_IRON_BAR = 22,            /* ItemID.IronBar, ItemID.cs:1672 */
    PG_IT_GEL = 23,                 /* ItemID.Gel, ItemID.cs:1673 */
    PG_IT_WOOD_SWORD = 24,          /* ItemID.WoodenSword, ItemID.cs:1674 */
    PG_IT_LIFE_CRYSTAL = 29,        /* ItemID.LifeCrystal, ItemID.cs:1679 */
    PG_IT_FURNACE = 33,             /* ItemID.Furnace, ItemID.cs:1683 */
    PG_IT_IRON_ANVIL = 35,          /* ItemID.IronAnvil, ItemID.cs:1685 */
    PG_IT_WORKBENCH = 36,           /* ItemID.WorkBench, ItemID.cs:1686 */
    PG_IT_WOOD_BOW = 39,            /* ItemID.WoodenBow, ItemID.cs:1689 */
    PG_IT_WOOD_ARROW = 40,          /* ItemID.WoodenArrow, ItemID.cs:1690 */
    PG_IT_EYE_SUMMON = 43,          /* ItemID.SuspiciousLookingEye, ItemID.cs:1693 */
    PG_IT_DEMON_BOW = 44,           /* ItemID.DemonBow, ItemID.cs:1694 */
    PG_IT_WORM_FOOD = 70,           /* ItemID.WormFood, ItemID.cs:1720 */
    PG_IT_COPPER_COIN = 71,         /* ItemID.CopperCoin, ItemID.cs:1721 */
    PG_IT_SILVER_COIN = 72,         /* ItemID.SilverCoin, ItemID.cs:1722 */
    PG_IT_GOLD_COIN = 73,           /* ItemID.GoldCoin, ItemID.cs:1723 */
    PG_IT_PLAT_COIN = 74,           /* ItemID.PlatinumCoin, ItemID.cs:1724 */
    PG_IT_PLATFORM = 94,            /* ItemID.WoodPlatform, ItemID.cs:1744 */
    PG_IT_IRON_BOW = 99,            /* ItemID.IronBow, ItemID.cs:1749 */
    PG_IT_NIGHTMARE_PICK = 103,     /* ItemID.NightmarePickaxe, ItemID.cs:1753 */
    PG_IT_SLIME_CROWN = 560,        /* ItemID.SlimeCrown, ItemID.cs:2210 */
    PG_IT_EBONWOOD_BOW = 655,       /* ItemID.EbonwoodBow, ItemID.cs:2305 */
    PG_IT_MAHOGANY_BOW = 658,       /* ItemID.RichMahoganyBow, ItemID.cs:2308 */
    PG_IT_PEARLWOOD_BOW = 661,      /* ItemID.PearlwoodBow, ItemID.cs:2311 */
    PG_IT_TIN_ORE = 699,            /* ItemID.TinOre, ItemID.cs:2349 */
    PG_IT_LEAD_ORE = 700,           /* ItemID.LeadOre, ItemID.cs:2350 */
    PG_IT_TUNGSTEN_ORE = 701,       /* ItemID.TungstenOre, ItemID.cs:2351 */
    PG_IT_PLAT_ORE = 702,           /* ItemID.PlatinumOre, ItemID.cs:2352 */
    PG_IT_TIN_BAR = 703,            /* ItemID.TinBar, ItemID.cs:2353 */
    PG_IT_LEAD_BAR = 704,           /* ItemID.LeadBar, ItemID.cs:2354 */
    PG_IT_TUNGSTEN_BAR = 705,       /* ItemID.TungstenBar, ItemID.cs:2355 */
    PG_IT_PLAT_BAR = 706,           /* ItemID.PlatinumBar, ItemID.cs:2356 */
    PG_IT_LEAD_ANVIL = 716,         /* ItemID.LeadAnvil, ItemID.cs:2366 */
    PG_IT_TENDON_BOW = 796,         /* ItemID.TendonBow, ItemID.cs:2446 */
    PG_IT_DEATHBRINGER_PICK = 798,  /* ItemID.DeathbringerPickaxe, ItemID.cs:2448 */
    PG_IT_SHADEWOOD_BOW = 923,      /* ItemID.ShadewoodBow, ItemID.cs:2573 */
    PG_IT_ABEEMINATION = 1133,      /* ItemID.Abeemination, ItemID.cs:2783 */
    PG_IT_BLOODY_SPINE = 1331,      /* ItemID.BloodySpine, ItemID.cs:2981 */
    PG_IT_PALMWOOD_BOW = 2515,      /* ItemID.PalmWoodBow, ItemID.cs:4165 */
    PG_IT_BOREALWOOD_BOW = 2747,    /* ItemID.BorealWoodBow, ItemID.cs:4397 */
    PG_IT_PLAT_BOW = 3480,          /* ItemID.PlatinumBow, ItemID.cs:5130 */
    PG_IT_PLAT_PICK = 3485,         /* ItemID.PlatinumPickaxe, ItemID.cs:5135 */
    PG_IT_TUNGSTEN_BOW = 3486,      /* ItemID.TungstenBow, ItemID.cs:5136 */
    PG_IT_TUNGSTEN_PICK = 3491,     /* ItemID.TungstenPickaxe, ItemID.cs:5141 */
    PG_IT_LEAD_BOW = 3492,          /* ItemID.LeadBow, ItemID.cs:5142 */
    PG_IT_LEAD_PICK = 3497,         /* ItemID.LeadPickaxe, ItemID.cs:5147 */
    PG_IT_TIN_BOW = 3498,           /* ItemID.TinBow, ItemID.cs:5148 */
    PG_IT_COPPER_BOW = 3504,        /* ItemID.CopperBow, ItemID.cs:5154 */
    PG_IT_COPPER_AXE = 3506,        /* ItemID.CopperAxe, ItemID.cs:5156 */
    PG_IT_COPPER_SHORTSWORD = 3507, /* ItemID.CopperShortsword, ItemID.cs:5157 */
    PG_IT_COPPER_PICK = 3509,       /* ItemID.CopperPickaxe, ItemID.cs:5159 */
    PG_IT_SILVER_BOW = 3510,        /* ItemID.SilverBow, ItemID.cs:5160 */
    PG_IT_SILVER_PICK = 3515,       /* ItemID.SilverPickaxe, ItemID.cs:5165 */
    PG_IT_GOLD_BOW = 3516,          /* ItemID.GoldBow, ItemID.cs:5166 */
    PG_IT_GOLD_PICK = 3521,         /* ItemID.GoldPickaxe, ItemID.cs:5171 */
    PG_IT_ASHWOOD_BOW = 5282        /* ItemID.AshWoodBow, ItemID.cs:6932 */
};

/* Tile IDs (Terraria/ID/TileID.cs) */
enum {
    PG_TL_STONE = 1,       /* TileID.Stone, TileID.cs:458 */
    PG_TL_TREE = 5,        /* TileID.Trees, TileID.cs:462 */
    PG_TL_IRON = 6,        /* TileID.Iron, TileID.cs:463 */
    PG_TL_COPPER = 7,      /* TileID.Copper, TileID.cs:464 */
    PG_TL_GOLD = 8,        /* TileID.Gold, TileID.cs:465 */
    PG_TL_SILVER = 9,      /* TileID.Silver, TileID.cs:466 */
    PG_TL_ANVIL = 16,      /* TileID.Anvils, TileID.cs:473 */
    PG_TL_FURNACE = 17,    /* TileID.Furnaces, TileID.cs:474 */
    PG_TL_WORKBENCH = 18,  /* TileID.WorkBenches, TileID.cs:475 */
    PG_TL_TIN = 166,       /* TileID.Tin, TileID.cs:623 */
    PG_TL_LEAD = 167,      /* TileID.Lead, TileID.cs:624 */
    PG_TL_TUNGSTEN = 168,  /* TileID.Tungsten, TileID.cs:625 */
    PG_TL_PLATINUM = 169   /* TileID.Platinum, TileID.cs:626 */
};

static float pg_clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static int pg_is_hostile(const tr_tick_npc_t *n)
{
    return n->active && !n->town_npc && !n->friendly && n->catch_item == 0
        && n->life_max > 1;
}

static int pg_is_ore_tile(uint16_t t)
{
    return t == PG_TL_IRON || t == PG_TL_COPPER || t == PG_TL_GOLD
        || t == PG_TL_SILVER || t == PG_TL_TIN || t == PG_TL_LEAD
        || t == PG_TL_TUNGSTEN || t == PG_TL_PLATINUM;
}

static int pg_is_ore_item(int32_t t)
{
    return t == PG_IT_IRON_ORE || t == PG_IT_COPPER_ORE || t == PG_IT_GOLD_ORE
        || t == PG_IT_SILVER_ORE || t == PG_IT_TIN_ORE || t == PG_IT_LEAD_ORE
        || t == PG_IT_TUNGSTEN_ORE || t == PG_IT_PLAT_ORE;
}

static int pg_count_item(const tr_tick_player_t *p, int32_t type)
{
    int i;
    int n = 0;
    for (i = 0; i < 58; i++) {
        if (p->inventory[i].type == type && p->inventory[i].stack > 0)
            n += p->inventory[i].stack;
    }
    return n;
}

static int pg_count_ore(const tr_tick_player_t *p)
{
    return pg_count_item(p, PG_IT_COPPER_ORE)
        + pg_count_item(p, PG_IT_TIN_ORE)
        + pg_count_item(p, PG_IT_IRON_ORE)
        + pg_count_item(p, PG_IT_LEAD_ORE)
        + pg_count_item(p, PG_IT_SILVER_ORE)
        + pg_count_item(p, PG_IT_TUNGSTEN_ORE)
        + pg_count_item(p, PG_IT_GOLD_ORE)
        + pg_count_item(p, PG_IT_PLAT_ORE);
}

static int pg_is_bar_item(int32_t t)
{
    return t == PG_IT_COPPER_BAR || t == PG_IT_TIN_BAR
        || t == PG_IT_IRON_BAR || t == PG_IT_LEAD_BAR
        || t == PG_IT_SILVER_BAR || t == PG_IT_TUNGSTEN_BAR
        || t == PG_IT_GOLD_BAR || t == PG_IT_PLAT_BAR;
}

static int pg_count_bars(const tr_tick_player_t *p)
{
    return pg_count_item(p, PG_IT_COPPER_BAR)
        + pg_count_item(p, PG_IT_TIN_BAR)
        + pg_count_item(p, PG_IT_IRON_BAR)
        + pg_count_item(p, PG_IT_LEAD_BAR)
        + pg_count_item(p, PG_IT_SILVER_BAR)
        + pg_count_item(p, PG_IT_TUNGSTEN_BAR)
        + pg_count_item(p, PG_IT_GOLD_BAR)
        + pg_count_item(p, PG_IT_PLAT_BAR);
}

static int pg_is_metal_pick_item(int32_t t)
{
    return t == PG_IT_IRON_PICK || t == PG_IT_LEAD_PICK
        || t == PG_IT_SILVER_PICK || t == PG_IT_TUNGSTEN_PICK
        || t == PG_IT_GOLD_PICK || t == PG_IT_PLAT_PICK
        || t == PG_IT_NIGHTMARE_PICK || t == PG_IT_DEATHBRINGER_PICK;
}

/* Pre-hardmode craftable bows: Wood/biome wood, all 8 ore tiers, and
 * Demon/Tendon (ItemID.cs:1689, 1694, 1749, 2305-2311, 2446, 2573,
 * 4165, 4397, 5130-5166, 6932). */
static int pg_is_bow_item(int32_t t)
{
    return t == PG_IT_WOOD_BOW || t == PG_IT_COPPER_BOW || t == PG_IT_TIN_BOW
        || t == PG_IT_IRON_BOW || t == PG_IT_LEAD_BOW || t == PG_IT_SILVER_BOW
        || t == PG_IT_TUNGSTEN_BOW || t == PG_IT_GOLD_BOW || t == PG_IT_PLAT_BOW
        || t == PG_IT_DEMON_BOW || t == PG_IT_TENDON_BOW
        || t == PG_IT_EBONWOOD_BOW || t == PG_IT_MAHOGANY_BOW
        || t == PG_IT_PEARLWOOD_BOW || t == PG_IT_SHADEWOOD_BOW
        || t == PG_IT_PALMWOOD_BOW || t == PG_IT_BOREALWOOD_BOW
        || t == PG_IT_ASHWOOD_BOW;
}

static int pg_is_boss_summon_item(int32_t t)
{
    return t == PG_IT_SLIME_CROWN || t == PG_IT_EYE_SUMMON
        || t == PG_IT_WORM_FOOD || t == PG_IT_BLOODY_SPINE
        || t == PG_IT_ABEEMINATION;
}

static int pg_armor_slot(int32_t t);

/* Functional armor check: worn in Player.armor[0..2] (Player.cs:1671) or
 * carried non-vanity armor in inventory. WoodGreaves (729) has defense == 0
 * and legSlot == 31 with vanity == false (Item.cs:12356-12361), so craftable
 * armor items are accepted even when defense == 0. */
static int pg_has_armor_piece(const tr_tick_player_t *p)
{
    int i;
    for (i = 0; i < 3; i++) {
        if (p->armor_type[i] > 0 && p->armor_stack[i] > 0)
            return 1;
    }
    if (p->armor_head_slot[0] > 0 || p->armor_body_slot[1] > 0
        || p->armor_leg_slot[2] > 0) {
        return 1;
    }
    for (i = 0; i < 58; i++) {
        const tr_tick_item_t *it = &p->inventory[i];
        if (it->type > 0 && it->stack > 0 && !it->vanity
            && (it->defense > 0 || pg_armor_slot(it->type) >= 0)
            && (it->head_slot > 0 || it->body_slot > 0 || it->leg_slot > 0)) {
            return 1;
        }
    }
    return 0;
}

/* Eater of Worlds segments (NPCID.cs:11095-11097): in Terraria, segments
 * spawn with boss == false and only the final dying segment sets boss = true
 * once no other segment remains active (NPC.cs:59748-59761). */
static int pg_is_eow_segment(int32_t type)
{
    return type == 13 || type == 14 || type == 15;
}

static int pg_any_eow_active(const tr_tick_sim_t *sim)
{
    int32_t i;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (sim->npcs[i].active && pg_is_eow_segment(sim->npcs[i].type))
            return 1;
    }
    return 0;
}

/* Single-entity pre-hardmode bosses (NPCID.cs:11086, 11117, 11132, 11195,
 * 11304, 11348, 11750; NPC.cs:2960, 3381, 3608, 4508, 5918, 6467, 11147).
 * Hardmode bosses and the final Eater of Worlds segment also set NPC.boss. */
static int pg_is_boss_type(int32_t type)
{
    return type == 4 || type == 35 || type == 50 || type == 113
        || type == 222 || type == 266 || type == 668;
}

static int pg_tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int pg_tile_near(const tr_tick_sim_t *sim, uint16_t type, int32_t radius)
{
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    int32_t px = (int32_t)((p->position.x + (float)p->width * 0.5f) / 16.0f);
    int32_t py = (int32_t)((p->position.y + (float)p->height) / 16.0f);
    int32_t dx;
    int32_t dy;

    for (dy = -radius; dy <= radius; dy++) {
        for (dx = -radius; dx <= radius; dx++) {
            int32_t x = px + dx;
            int32_t y = py + dy;
            if (pg_tile_active(w, x, y) && w->tile_type[tr_tile_id(w, x, y)] == type)
                return 1;
        }
    }
    return 0;
}

/* A solid, non-platform tile (floor a station can rest on). */
static int pg_tile_solid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    uint16_t t;
    if (!pg_tile_active(w, x, y))
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    return t < 699 && sim->world.tile_solid[t] && !sim->world.tile_solid_top[t];
}

/* Non-solid and dry (out-of-world counts as blocked). */
static int pg_tile_open(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    uint16_t t;
    size_t id;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    if (w->liquid && w->liquid[id].amount > 0)
        return 0;
    if (!(w->state[id].bits & TR_STATE_ACTIVE))
        return 1;
    t = w->tile_type[id];
    return !(t < 699 && sim->world.tile_solid[t]);
}

/* A 3-wide solid floor at feet_y with a clear 3x2 space above it, base
 * column in px - 3 .. px + 1 (so the room spans dx -3 .. +3). */
static int pg_flat_room_near(const tr_tick_sim_t *sim, int32_t px, int32_t feet_y)
{
    int32_t bx;
    for (bx = px - 3; bx <= px + 1; bx++) {
        int ok = 1;
        int32_t x;
        for (x = bx; x < bx + 3 && ok; x++) {
            if (!pg_tile_solid(sim, x, feet_y) || !pg_tile_open(sim, x, feet_y - 1)
                || !pg_tile_open(sim, x, feet_y - 2))
                ok = 0;
        }
        if (ok)
            return 1;
    }
    return 0;
}

enum {
    PG_CAND_MAX = 32
};

/* Armor recipes, cheapest first: Wood (Work Bench), then Copper, Tin, Iron,
 * Lead, Silver, Tungsten, Gold, Platinum (Anvil). Each row: head, body,
 * legs (recipes.c rows 1520-1522, 2058-2170). */
static const int32_t k_pg_armor[9][3] = {
    {727, 728, 729}, {89, 80, 76}, {687, 688, 689}, {90, 81, 77}, {690, 691, 692},
    {91, 82, 78}, {693, 694, 695}, {92, 83, 79}, {696, 697, 698}
};

/* Armor slot (0 head, 1 body, 2 legs) of a craftable armor item, -1 none. */
static int pg_armor_slot(int32_t t)
{
    int r;
    int s;
    for (r = 0; r < 9; r++) {
        for (s = 0; s < 3; s++) {
            if (k_pg_armor[r][s] == t)
                return s;
        }
    }
    return -1;
}

/* 1 when armor slot s is worn or a non-vanity armor item for it is carried. */
static int pg_armor_slot_covered(const tr_tick_player_t *p, int s)
{
    int i;
    if (p->armor_type[s] > 0 && p->armor_stack[s] > 0)
        return 1;
    for (i = 0; i < 58; i++) {
        const tr_tick_item_t *it = &p->inventory[i];
        if (it->type <= 0 || it->stack <= 0 || it->vanity)
            continue;
        if (!(it->defense > 0 || pg_armor_slot(it->type) >= 0))
            continue;
        if ((s == 0 && it->head_slot > 0) || (s == 1 && it->body_slot > 0)
            || (s == 2 && it->leg_slot > 0))
            return 1;
    }
    return 0;
}

/* Map discrete recipe slot 1..12 to up to PG_CAND_MAX candidate created
 * item IDs, in preference order. */
static int pg_recipe_candidates(int32_t slot, int32_t out[PG_CAND_MAX])
{
    int k;
    for (k = 0; k < PG_CAND_MAX; k++)
        out[k] = 0;
    switch (slot) {
    case TR_PROG_CRAFT_WORKBENCH:  out[0] = PG_IT_WORKBENCH; return 1;
    case TR_PROG_CRAFT_TORCH:      out[0] = PG_IT_TORCH; return 1;
    case TR_PROG_CRAFT_FURNACE:    out[0] = PG_IT_FURNACE; return 1;
    case TR_PROG_CRAFT_WOOD_SWORD: out[0] = PG_IT_WOOD_SWORD; return 1;
    case TR_PROG_CRAFT_WOOD_BOW:   out[0] = PG_IT_WOOD_BOW; return 1;
    case TR_PROG_CRAFT_WOOD_ARROW: out[0] = PG_IT_WOOD_ARROW; return 1;
    case TR_PROG_CRAFT_PLATFORM:   out[0] = PG_IT_PLATFORM; return 1;
    case TR_PROG_CRAFT_METAL_BAR:
        out[0] = PG_IT_IRON_BAR;
        out[1] = PG_IT_LEAD_BAR;
        out[2] = PG_IT_SILVER_BAR;
        out[3] = PG_IT_TUNGSTEN_BAR;
        out[4] = PG_IT_GOLD_BAR;
        out[5] = PG_IT_PLAT_BAR;
        out[6] = PG_IT_COPPER_BAR;
        out[7] = PG_IT_TIN_BAR;
        return 8;
    case TR_PROG_CRAFT_ANVIL:
        out[0] = PG_IT_IRON_ANVIL;
        out[1] = PG_IT_LEAD_ANVIL;
        return 2;
    case TR_PROG_CRAFT_METAL_PICK:
        out[0] = PG_IT_IRON_PICK;
        out[1] = PG_IT_LEAD_PICK;
        out[2] = PG_IT_SILVER_PICK;
        out[3] = PG_IT_TUNGSTEN_PICK;
        out[4] = PG_IT_GOLD_PICK;
        out[5] = PG_IT_PLAT_PICK;
        return 6;
    case TR_PROG_CRAFT_ARMOR: {
        int r;
        int s;
        k = 0;
        for (r = 0; r < 9; r++) {
            for (s = 0; s < 3; s++)
                out[k++] = k_pg_armor[r][s];
        }
        return k;
    }
    case TR_PROG_CRAFT_SUMMON:
        out[0] = PG_IT_SLIME_CROWN;
        out[1] = PG_IT_EYE_SUMMON;
        out[2] = PG_IT_WORM_FOOD;
        out[3] = PG_IT_BLOODY_SPINE;
        return 4;
    default:
        return 0;
    }
}

/* First candidate of slot whose recipe Recipe.FindRecipes made available.
 * Armor skips pieces for a slot already worn or carried, so the slot never
 * spends materials on a duplicate. */
static int32_t pg_find_available_candidate(const tr_tick_sim_t *sim, int32_t slot)
{
    int32_t cands[PG_CAND_MAX];
    int n = pg_recipe_candidates(slot, cands);
    int covered[3] = {0, 0, 0};
    int k;
    int32_t i;

    if (slot == TR_PROG_CRAFT_ARMOR) {
        for (k = 0; k < 3; k++)
            covered[k] = pg_armor_slot_covered(&sim->players[0], k);
        if (covered[0] && covered[1] && covered[2])
            return 0;
    }
    for (k = 0; k < n; k++) {
        if (slot == TR_PROG_CRAFT_ARMOR && covered[pg_armor_slot(cands[k])])
            continue;
        for (i = 0; i < sim->world.num_available_recipes; i++) {
            int32_t ri = sim->world.available_recipe[i];
            if (ri >= 0 && ri < TR_RECIPES_COUNT
                && tr_recipes_create_item_type(ri) == cands[k]) {
                return cands[k];
            }
        }
    }
    return 0;
}

static int pg_refresh_recipes(tr_tick_sim_t *sim)
{
    int rc;
    sim->craft_item_id = PG_DUMMY_CRAFT_ID;
    rc = tr_tick_player_craft(sim, 0);
    sim->craft_item_id = 0;
    return rc;
}

static uint64_t pg_mix(uint64_t h, uint64_t v)
{
    h ^= v + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2);
    return h * 0xBF58476D1CE4E5B9ULL;
}

/* Every input of Player.AdjTiles (Player.cs:29396-29491) and of
 * Recipe.FindRecipes (Recipe.cs:443-645): inventory (type/net_id/stack),
 * mouse item, open chest/bank, biome flags (ZoneSnow/ZoneGraveyard), the
 * feet tile and the AdjTiles box (tile active/type and liquid). When the key
 * is unchanged, available_recipe is unchanged, so the refresh is skipped. */
static uint64_t pg_recipe_key(const tr_tick_sim_t *sim)
{
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    int32_t num = p->ate_artisan_bread ? 8 : 4;
    int32_t num2 = p->ate_artisan_bread ? 7 : 3;
    int32_t px = (int32_t)((p->position.x + (float)(p->width / 2)) / 16.0f);
    int32_t py = (int32_t)((p->position.y + (float)p->height) / 16.0f);
    uint64_t h = 0xCBF29CE484222325ULL;
    int32_t i;
    int32_t j;
    int32_t k;

    for (i = 0; i < 58; i++) {
        h = pg_mix(h, ((uint64_t)(uint32_t)p->inventory[i].type << 32)
                   | (uint64_t)(uint32_t)p->inventory[i].stack);
        h = pg_mix(h, (uint64_t)(uint32_t)p->inventory[i].net_id);
    }
    h = pg_mix(h, ((uint64_t)(uint32_t)sim->world.mouse_item.type << 32)
               | (uint64_t)(uint32_t)sim->world.mouse_item.stack);
    h = pg_mix(h, ((uint64_t)(uint32_t)p->chest << 32)
               | ((uint64_t)p->zone1.value << 8) | (uint64_t)p->zone4.value);
    h = pg_mix(h, ((uint64_t)(uint32_t)px << 32) | (uint64_t)(uint32_t)py);
    h = pg_mix(h, (uint64_t)num);
    for (j = px - num; j <= px + num; j++) {
        if (j < 0 || j >= w->width)
            continue;
        for (k = py - num2; k < py + num2; k++) {
            size_t id;
            uint64_t v = 0;
            if (k < 0 || k >= w->height)
                continue;
            id = tr_tile_id(w, j, k);
            if (w->state[id].bits & TR_STATE_ACTIVE)
                v = 0x10000u | (uint64_t)w->tile_type[id];
            if (w->liquid)
                v |= ((uint64_t)w->liquid[id].amount << 24)
                    | ((uint64_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK) << 32);
            h = pg_mix(h, v);
        }
    }
    return h;
}

/* Hotbar eviction priority for the backpack swap: higher evicts first,
 * -1 never (tools, weapons, stations, torches, platforms, life crystals). */
static int pg_evict_score(const tr_tick_item_t *it)
{
    int32_t t = it->type;
    if (t <= 0 || it->stack <= 0)
        return 100;
    if (it->pick > 0 || it->axe > 0 || it->hammer > 0 || it->damage > 0)
        return -1;
    if (t == PG_IT_WORKBENCH || t == PG_IT_FURNACE || t == PG_IT_IRON_ANVIL
        || t == PG_IT_LEAD_ANVIL || t == PG_IT_TORCH || t == PG_IT_PLATFORM
        || t == PG_IT_LIFE_CRYSTAL || pg_is_boss_summon_item(t))
        return -1;
    if (t == PG_IT_GEL || t == 27 /* Acorn */ || t == 5 /* Mushroom */
        || t == 313 /* Daybloom */ || t == 60 /* Vile Mushroom */
        || t == 2887 /* Vicious Mushroom */)
        return 90;
    if (t == PG_IT_DIRT || t == 176 /* Mud */ || t == 169 /* Sand */
        || t == 133 /* Clay */ || t == 593 /* Snow */ || t == 172 /* Ash */)
        return 80;
    if (t == PG_IT_STONE)
        return 70;
    if (pg_is_ore_item(t))
        return 50;
    if (pg_is_bar_item(t))
        return 45;
    if (t == PG_IT_WOOD)
        return 40;
    return 30;
}

/* Legal inventory swap (a player drags the item onto the hotbar): when a
 * crafted station or tool landed in backpack slots 10..49 because hotbar
 * 0..9 was full (Player.GetItem fills 49 down to 10 once 0..9 are taken,
 * crafting.c get_item), swap it with the lowest-priority hotbar slot 3..9
 * so act[4] can always select it. Never moves the item in use. */
static void pg_promote_to_hotbar(tr_tick_sim_t *sim, tr_prog_state_t *st, int32_t item_id)
{
    tr_tick_player_t *p = &sim->players[0];
    int32_t src = -1;
    int32_t best = -1;
    int best_score = -1;
    int32_t k;

    for (k = 0; k < 10; k++) {
        if (p->inventory[k].type == item_id && p->inventory[k].stack > 0)
            return;
    }
    for (k = 10; k < 50; k++) {
        if (p->inventory[k].type == item_id && p->inventory[k].stack > 0) {
            src = k;
            break;
        }
    }
    if (src < 0)
        return;
    for (k = 9; k >= 3; k--) {
        int score;
        if (k == p->selected_item && p->item_animation > 0)
            continue;
        score = pg_evict_score(&p->inventory[k]);
        if (score > best_score) {
            best_score = score;
            best = k;
        }
    }
    if (best < 0 || best_score < 0)
        return;
    {
        tr_tick_item_t tmp = p->inventory[best];
        uint8_t cs = p->inventory_chest_stack[best];
        p->inventory[best] = p->inventory[src];
        p->inventory[src] = tmp;
        p->inventory_chest_stack[best] = p->inventory_chest_stack[src];
        p->inventory_chest_stack[src] = cs;
    }
    st->hotbar_swaps++;
}

/* Stations and tools the agent must be able to select with act[4]. */
static const int32_t k_pg_hotbar_keep[] = {
    PG_IT_WORKBENCH, PG_IT_FURNACE, PG_IT_IRON_ANVIL, PG_IT_LEAD_ANVIL,
    PG_IT_IRON_PICK, PG_IT_LEAD_PICK, PG_IT_SILVER_PICK, PG_IT_TUNGSTEN_PICK,
    PG_IT_GOLD_PICK, PG_IT_PLAT_PICK, PG_IT_NIGHTMARE_PICK,
    PG_IT_DEATHBRINGER_PICK, PG_IT_WOOD_SWORD, PG_IT_WOOD_BOW,
    PG_IT_TORCH, PG_IT_PLATFORM, PG_IT_LIFE_CRYSTAL, PG_IT_SLIME_CROWN,
    PG_IT_EYE_SUMMON, PG_IT_WORM_FOOD, PG_IT_BLOODY_SPINE, PG_IT_ABEEMINATION
};

/* Runs whenever the inventory (part of the recipe key) changed: a crafted
 * station or tool, or one picked back up after its tile was mined, never
 * stays stuck in the backpack. Returns the number of swaps. */
static int pg_promote_carried(tr_tick_sim_t *sim, tr_prog_state_t *st)
{
    int32_t before = st->hotbar_swaps;
    size_t k;
    for (k = 0; k < sizeof(k_pg_hotbar_keep) / sizeof(k_pg_hotbar_keep[0]); k++)
        pg_promote_to_hotbar(sim, st, k_pg_hotbar_keep[k]);
    return st->hotbar_swaps - before;
}

static int pg_refresh_recipes_if_dirty(tr_tick_sim_t *sim, tr_prog_state_t *st)
{
    uint64_t key = pg_recipe_key(sim);
    int rc;
    if (st->recipe_key_valid && st->recipe_key == key)
        return TR_TICK_OK;
    if (pg_promote_carried(sim, st) > 0)
        key = pg_recipe_key(sim);
    rc = pg_refresh_recipes(sim);
    if (rc != TR_TICK_OK)
        return rc;
    st->recipe_key = key;
    st->recipe_key_valid = 1;
    return TR_TICK_OK;
}

int tr_prog_setup(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                  tr_prog_state_t *st, int32_t max_ticks)
{
    int32_t pi;
    int32_t fi;
    int32_t i;
    const tr_tick_player_t *p;

    if (!sim || !ck || !st)
        return TR_TICK_ERR_ARG;

    sim->main_rand.verify = 0;
    sim->gen_rand.verify = 0;
    sim->main_rand.calls = NULL;
    sim->gen_rand.calls = NULL;
    sim->world.ded_serv = 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    sim->world.wave_quality = 0;
    sim->world.use_heat_distortion = 0;
    sim->world.use_storm_effects = 0;
    sim->player_update_abort = 0;

    for (pi = 0; pi < sim->player_count && pi < TR_TICK_SIM_PLAYER_CAP; pi++)
        sim->players[pi].release_use_item = 1;

    for (pi = 0; pi < ck->players.count; pi++) {
        tr_ck_value_t *obj;
        if (tr_tick_player_pool_decode(ck, pi) != TR_CK_OK)
            return TR_TICK_ERR_STATE;
        obj = &ck->players.objects[pi];
        if (obj->kind != TR_CK_KIND_OBJECT)
            continue;
        for (fi = 0; fi < obj->n; fi++) {
            if (obj->u.object.names[fi]
                && strcmp(obj->u.object.names[fi], "releaseUseItem") == 0
                && obj->u.object.fields[fi].kind == TR_CK_KIND_BOOL
                && !obj->u.object.fields[fi].b) {
                obj->u.object.fields[fi].b = 1;
                ck->player_tree_edited[pi] = 1;
            }
        }
    }

    sim->scene_scan_cache = 1;
    sim->player_update_full = 1;
    sim->world.ignore_errors = 1;
    sim->world.show_item_text = 0;
    sim->waterfall_lights = 1;
    sim->client_skies = 1;

    if (tr_client_frame_start(sim) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (pg_refresh_recipes(sim) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;

    memset(st, 0, sizeof(*st));
    st->max_ticks = max_ticks > 0 ? max_ticks : 1;
    st->recipe_key = pg_recipe_key(sim);
    st->recipe_key_valid = 1;
    p = &sim->players[0];
    st->prev_life = p->stat_life;
    st->prev_wood = pg_count_item(p, PG_IT_WOOD);
    st->prev_stone = pg_count_item(p, PG_IT_STONE);
    st->prev_ore = pg_count_ore(p);
    st->prev_iron_ore = pg_count_item(p, PG_IT_IRON_ORE) + pg_count_item(p, PG_IT_LEAD_ORE);
    st->spawn_y = (int32_t)((p->position.y + (float)p->height) / 16.0f);
    st->prev_iron_bars = pg_count_item(p, PG_IT_IRON_BAR) + pg_count_item(p, PG_IT_LEAD_BAR);
    st->ug_bench_flags = 0;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        st->npc_live[i] = n->active ? 1u : 0u;
        st->npc_life[i] = n->life;
        st->npc_type[i] = n->type;
        st->npc_boss[i] = n->boss ? 1u : 0u;
    }
    return TR_TICK_OK;
}

/* Feet-anchored reach table: (dx, dy) tile offsets from (px, floor_y), where
 * floor_y is the tile row under the feet. Standing on flat ground the player
 * occupies rows floor_y-3..floor_y-1, so dy = -1 is the empty tile resting
 * on the floor (furniture placement, tunnel foot, tree base), dy = 0 is the
 * floor itself, and dy = -4 is the ceiling above the head (dy = -3 overlaps
 * the head and is always air while standing). Every entry but (+3, -1) is
 * inside Copper Pickaxe/Axe reach (Player.tileRange 5x4, tileBoost -1,
 * ItemCheck tile range test); (+3, -1) is inside block-placement reach. */
static const int8_t k_pg_aim[TR_PROG_AIM_COUNT][2] = {
    { 1, -1}, { 2, -1}, {-1, -1}, {-2, -1},
    { 0,  0}, { 1,  0}, {-1,  0},
    { 1, -2}, {-1, -2}, { 2, -2}, {-2, -2},
    { 0, -4}, { 1, -3}, {-1, -3},
    { 3, -1}, {-3, -1}
};

void tr_prog_aim_offset(int32_t aim, int32_t *dx, int32_t *dy)
{
    if (aim < 0)
        aim = 0;
    if (aim >= TR_PROG_AIM_COUNT)
        aim = TR_PROG_AIM_COUNT - 1;
    if (dx)
        *dx = k_pg_aim[aim][0];
    if (dy)
        *dy = k_pg_aim[aim][1];
}

static void pg_feet_tile(const tr_tick_player_t *p, int32_t *px, int32_t *floor_y)
{
    *px = (int32_t)floorf((p->position.x + (float)p->width * 0.5f) / 16.0f);
    *floor_y = (int32_t)floorf((p->position.y + (float)p->height) / 16.0f);
}

static void pg_build_tick_action(const tr_tick_sim_t *sim,
                                 const int32_t act[TR_PROG_ACT],
                                 tr_tick_action_t *ta)
{
    const tr_tick_player_t *p = &sim->players[0];
    int32_t px;
    int32_t floor_y;
    int32_t adx;
    int32_t ady;
    int32_t slot = act[4];

    pg_feet_tile(p, &px, &floor_y);
    tr_prog_aim_offset(act[3], &adx, &ady);

    if (slot < 0)
        slot = 0;
    if (slot >= TR_PROG_HOTBAR)
        slot = TR_PROG_HOTBAR - 1;

    tr_tick_action_idle(ta);
    ta->left = (uint8_t)(act[0] == TR_PROG_MOVE_LEFT ? 1 : 0);
    ta->right = (uint8_t)(act[0] == TR_PROG_MOVE_RIGHT ? 1 : 0);
    ta->jump = (uint8_t)(act[1] == TR_PROG_VERT_JUMP ? 1 : 0);
    ta->down = (uint8_t)(act[1] == TR_PROG_VERT_DOWN ? 1 : 0);
    if (act[2] == TR_PROG_USE_LEFT) {
        ta->use = 1;
        ta->mouse_left = 1;
    } else if (act[2] == TR_PROG_USE_RIGHT) {
        ta->interact = 1;
        ta->mouse_right = 1;
    }
    ta->mouse_x = (px + adx) * 16 + 8;
    ta->mouse_y = (floor_y + ady) * 16 + 8;
    /* Hotbar keys do nothing mid-swing (Player.cs hotbar block runs only
     * while itemAnimation == 0); otherwise a placement finishing after the
     * switch consumes the newly selected stack. */
    ta->selected_item = p->item_animation == 0 ? slot : p->selected_item;
}

/* Legal inventory move (a player drags the piece onto its equipment slot):
 * a crafted armor piece goes from the inventory into the empty armor slot
 * 0 / 1 / 2 it fits (Player.armor[k], equips.c tr_player_armor_store).
 * A worn slot leaves the piece in the inventory. */
static int pg_equip_crafted_armor(tr_tick_sim_t *sim, tr_prog_state_t *st, int32_t item_id)
{
    tr_tick_player_t *p = &sim->players[0];
    int s = pg_armor_slot(item_id);
    int32_t i;
    int rc;

    if (s < 0 || (p->armor_type[s] > 0 && p->armor_stack[s] > 0))
        return TR_TICK_OK;
    for (i = 0; i < 58; i++) {
        if (p->inventory[i].type == item_id && p->inventory[i].stack > 0)
            break;
    }
    if (i >= 58)
        return TR_TICK_OK;
    rc = tr_player_armor_store(sim, p, s, &p->inventory[i]);
    if (rc != TR_TICK_OK)
        return rc;
    tr_item_construct_new(&p->inventory[i]);
    p->inventory_chest_stack[i] = 0;
    st->armor_equips++;
    return TR_TICK_OK;
}

int tr_prog_step(tr_tick_sim_t *sim, tr_prog_state_t *st,
                 const int32_t act[TR_PROG_ACT])
{
    tr_tick_action_t ta;
    int rc;
    int32_t i;

    if (!sim || !st || !act)
        return TR_TICK_ERR_ARG;

    pg_build_tick_action(sim, act, &ta);

    rc = tr_client_frame_before_tick(sim, 0);
    if (rc == TR_TICK_OK)
        rc = tr_tick_apply_action(sim, &ta);
    if (rc == TR_TICK_OK) {
        tr_client_frame_after_action(sim, ta.mouse_left || ta.use,
                                     ta.mouse_right || ta.interact);
        rc = tr_tick_run_in_world(sim);
    }

    sim->players[0].is_controlled_by_film = 0;
    sim->world.ded_serv = sim->client.on ? 0 : 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    st->ticks++;

    if (rc != TR_TICK_OK)
        return rc;

    /* Track hostile NPC kills since previous tick (NPC.cs:59748-59761 for
     * Eater of Worlds final-segment boss flag). */
    {
        int eow_boss_credited = 0;
        for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
            const tr_tick_npc_t *n = &sim->npcs[i];
            if (st->npc_live[i] && !n->town_npc && !n->friendly && n->catch_item == 0
                && n->life_max > 1) {
                if (!n->active && st->npc_life[i] > 0 && n->life <= 0) {
                    st->kills++;
                    if (pg_is_eow_segment(st->npc_type[i])) {
                        if (n->boss || (!pg_any_eow_active(sim) && !eow_boss_credited)) {
                            st->boss_kills++;
                            eow_boss_credited = 1;
                        }
                    } else if (n->boss || st->npc_boss[i] || pg_is_boss_type(st->npc_type[i])) {
                        st->boss_kills++;
                    }
                }
            }
            st->npc_live[i] = n->active ? 1u : 0u;
            st->npc_life[i] = n->life;
            st->npc_type[i] = n->type;
            st->npc_boss[i] = n->boss ? 1u : 0u;
        }
    }

    /* Attempt the discrete recipe if requested, then keep available_recipe
     * (and the actor's craftable mask) current. FindRecipes over all 2,940
     * recipes runs only when its inputs changed (pg_recipe_key). */
    st->last_craft_rc = TR_TICK_OK;
    st->last_craft_item = 0;
    if (act[5] >= 1 && act[5] <= TR_PROG_CRAFT_COUNT) {
        int32_t item_id;
        rc = pg_refresh_recipes_if_dirty(sim, st);
        if (rc != TR_TICK_OK)
            return rc;
        item_id = pg_find_available_candidate(sim, act[5]);
        if (item_id > 0) {
            sim->craft_item_id = item_id;
            rc = tr_tick_player_craft(sim, 0);
            sim->craft_item_id = 0;
            st->last_craft_rc = rc;
            st->last_craft_item = item_id;
            st->recipe_key_valid = 0;
            if (rc != TR_TICK_OK)
                return rc;
            if (act[5] == TR_PROG_CRAFT_ARMOR) {
                rc = pg_equip_crafted_armor(sim, st, item_id);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return pg_refresh_recipes_if_dirty(sim, st);
}

/* Diggable soft solids: dirt, grasses, clay, mud, sand, wood block, snow. */
static int pg_is_soft_tile(uint16_t t)
{
    switch (t) {
    case 0:   /* Dirt */
    case 2:   /* Grass */
    case 23:  /* Corrupt Grass */
    case 30:  /* Wood */
    case 40:  /* Clay */
    case 53:  /* Sand */
    case 59:  /* Mud */
    case 60:  /* Jungle Grass */
    case 70:  /* Mushroom Grass */
    case 109: /* Hallowed Grass */
    case 147: /* Snow */
    case 199: /* Crimson Grass */
    case 477: /* Mowed Grass */
    case 492: /* Mowed Hallowed Grass */
        return 1;
    default:
        return 0;
    }
}

static float pg_encode_tile(const tr_tick_sim_t *sim, const tr_world_t *w,
                            int32_t x, int32_t y)
{
    size_t id;
    uint16_t t;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return TR_PROG_TILE_SOLID;
    id = tr_tile_id(w, x, y);
    if (w->state[id].bits & TR_STATE_ACTIVE) {
        t = w->tile_type[id];
        if (t == PG_TL_STONE)
            return TR_PROG_TILE_STONE;
        if (t == PG_TL_TREE)
            return TR_PROG_TILE_TREE;
        if (t == 21 || t == 12 || t == 26) /* Chest, Life Crystal, Altar */
            return TR_PROG_TILE_SPECIAL;
        if (t == PG_TL_IRON || t == PG_TL_LEAD)
            return TR_PROG_TILE_IRON_ORE;
        if (pg_is_ore_tile(t))
            return TR_PROG_TILE_ORE;
        if (t == PG_TL_WORKBENCH)
            return TR_PROG_TILE_BENCH;
        if (t == PG_TL_FURNACE)
            return TR_PROG_TILE_FURNACE;
        if (t == PG_TL_ANVIL)
            return TR_PROG_TILE_ANVIL;
        if (t < 699 && sim->world.tile_solid[t]) {
            if (sim->world.tile_solid_top[t])
                return TR_PROG_TILE_PLATFORM;
            return pg_is_soft_tile(t) ? TR_PROG_TILE_SOFT : TR_PROG_TILE_SOLID;
        }
        return TR_PROG_TILE_FOLIAGE;
    }
    if (w->liquid && w->liquid[id].amount > 0) {
        return (w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == 1
            ? TR_PROG_TILE_LAVA : TR_PROG_TILE_WATER;
    }
    return TR_PROG_TILE_AIR;
}

static float pg_item_drop_category(int32_t t)
{
    if (t == PG_IT_WOOD)
        return 0.2f;
    if (pg_is_ore_item(t))
        return 0.4f;
    if (t == PG_IT_STONE)
        return 0.6f;
    if (t == PG_IT_GEL)
        return 0.8f;
    if (t >= PG_IT_COPPER_COIN && t <= PG_IT_PLAT_COIN)
        return 0.9f;
    return 1.0f;
}

static float pg_hotbar_category(const tr_tick_item_t *it)
{
    int32_t t = it->type;
    if (t <= 0 || it->stack <= 0)
        return 0.0f;
    if (it->pick > 0)
        return 0.2f;
    if (it->axe > 0)
        return 0.3f;
    if (t == PG_IT_WOOD)
        return 0.4f;
    if (it->head_slot > 0 || it->body_slot > 0 || it->leg_slot > 0)
        return 0.45f;
    if (t == PG_IT_STONE)
        return 0.5f;
    if (pg_is_boss_summon_item(t))
        return 0.55f;
    if (t == PG_IT_DIRT)
        return 0.6f;
    if (t == PG_IT_LIFE_CRYSTAL)
        return 0.65f;
    if (t == PG_IT_TORCH)
        return 0.7f;
    if (t == PG_IT_WORKBENCH)
        return 0.8f;
    if (t == PG_IT_FURNACE)
        return 0.9f;
    if (t == PG_IT_IRON_ANVIL || t == PG_IT_LEAD_ANVIL)
        return 0.95f;
    if (it->damage > 0)
        return 0.1f;
    return 1.0f;
}

/* Primary explored-map memory slot of a grid tile code, -1 for none. Iron
 * and lead ore map to the metal ore slot here and also feed
 * TR_PROG_MEM_IRON (pg_mem_match). */
static int pg_mem_slot(float code)
{
    if (code == TR_PROG_TILE_BENCH)
        return TR_PROG_MEM_BENCH;
    if (code == TR_PROG_TILE_FURNACE)
        return TR_PROG_MEM_FURNACE;
    if (code == TR_PROG_TILE_ANVIL)
        return TR_PROG_MEM_ANVIL;
    if (code == TR_PROG_TILE_ORE || code == TR_PROG_TILE_IRON_ORE)
        return TR_PROG_MEM_ORE;
    if (code == TR_PROG_TILE_STONE)
        return TR_PROG_MEM_STONE;
    if (code == TR_PROG_TILE_SPECIAL)
        return TR_PROG_MEM_SPECIAL;
    return -1;
}

/* 1 when a grid tile code belongs to memory slot k. */
static int pg_mem_match(float code, int k)
{
    if (k == TR_PROG_MEM_IRON)
        return code == TR_PROG_TILE_IRON_ORE;
    return pg_mem_slot(code) == k;
}

static float pg_mem_rel(int32_t d)
{
    return pg_clampf((float)d / 100.0f, -1.0f, 1.0f);
}

void tr_prog_set_stall_ticks(tr_prog_state_t *st, int32_t stall_ticks)
{
    if (!st)
        return;
    st->stall_ticks = stall_ticks > 0 ? stall_ticks : 0;
    st->ticks_since_milestone = 0;
}

int tr_prog_done(const tr_tick_sim_t *sim, const tr_prog_state_t *st)
{
    const tr_tick_player_t *p = &sim->players[0];
    if (p->dead || p->stat_life <= 0)
        return 1;
    return st->stall_ticks > 0 && st->ticks_since_milestone >= st->stall_ticks;
}

void tr_prog_observe_actor(const tr_tick_sim_t *sim, tr_prog_state_t *st,
                           float obs[TR_PROG_OBS])
{
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    int32_t tx = (int32_t)(cx / 16.0f);
    int32_t ty = (int32_t)(cy / 16.0f);
    int o = 0;
    int32_t i;
    int32_t j;
    int k;
    float best_d[TR_PROG_NPCS];
    int32_t best_i[TR_PROG_NPCS];
    float ibest_d[TR_PROG_ITEMS];
    int32_t ibest_i[TR_PROG_ITEMS];
    int32_t view_d2[TR_PROG_MEM_SLOTS];
    int32_t view_x[TR_PROG_MEM_SLOTS];
    int32_t view_y[TR_PROG_MEM_SLOTS];

    for (k = 0; k < TR_PROG_MEM_SLOTS; k++)
        view_d2[k] = -1;

    /* [0..314]: 15x21 material-encoded tile grid (row-major for Conv2D).
     * The same pass finds the nearest in-view tile of each memory kind. */
    for (j = 0; j < TR_PROG_GRID_H; j++) {
        for (i = 0; i < TR_PROG_GRID_W; i++) {
            int32_t gx = tx - TR_PROG_GRID_W / 2 + i;
            int32_t gy = ty - TR_PROG_GRID_H / 2 + j;
            float code = pg_encode_tile(sim, w, gx, gy);
            int ms = pg_mem_slot(code);
            obs[o++] = code;
            if (ms >= 0 && gx >= 0 && gy >= 0 && gx < w->width && gy < w->height) {
                int32_t d2 = (gx - tx) * (gx - tx) + (gy - ty) * (gy - ty);
                if (view_d2[ms] < 0 || d2 < view_d2[ms]) {
                    view_d2[ms] = d2;
                    view_x[ms] = gx;
                    view_y[ms] = gy;
                }
                if (code == TR_PROG_TILE_IRON_ORE
                    && (view_d2[TR_PROG_MEM_IRON] < 0 || d2 < view_d2[TR_PROG_MEM_IRON])) {
                    view_d2[TR_PROG_MEM_IRON] = d2;
                    view_x[TR_PROG_MEM_IRON] = gx;
                    view_y[TR_PROG_MEM_IRON] = gy;
                }
            }
        }
    }

    /* Explored-map memory: drop remembered tiles that are no longer of
     * their kind, then keep the nearer of the remembered and the nearest
     * in-view tile (both measured from the current grid center). */
    for (k = 0; k < TR_PROG_MEM_SLOTS; k++) {
        if (st->mem_valid[k]
            && !pg_mem_match(pg_encode_tile(sim, w, st->mem_x[k], st->mem_y[k]), k))
            st->mem_valid[k] = 0;
        if (view_d2[k] >= 0) {
            int32_t mdx = st->mem_x[k] - tx;
            int32_t mdy = st->mem_y[k] - ty;
            if (!st->mem_valid[k] || view_d2[k] < mdx * mdx + mdy * mdy) {
                st->mem_x[k] = view_x[k];
                st->mem_y[k] = view_y[k];
                st->mem_valid[k] = 1;
            }
        }
    }

    /* Player state (13 floats). */
    obs[o++] = pg_clampf(p->velocity.x / 8.0f, -2.0f, 2.0f);
    obs[o++] = pg_clampf(p->velocity.y / 8.0f, -2.0f, 2.0f);
    obs[o++] = p->stat_life_max2 > 0 ? (float)p->stat_life / (float)p->stat_life_max2 : 0.0f;
    obs[o++] = (float)p->direction;
    obs[o++] = p->velocity.y == 0.0f ? 1.0f : 0.0f;
    obs[o++] = p->item_animation > 0 ? 1.0f : 0.0f;
    obs[o++] = pg_clampf((float)p->item_animation / 30.0f, 0.0f, 1.0f);
    obs[o++] = p->release_use_item ? 1.0f : 0.0f;
    obs[o++] = (float)p->selected_item / 9.0f;
    obs[o++] = pg_clampf(((cy / 16.0f) - (float)sim->world.world_surface) / 100.0f, -2.0f, 4.0f);
    obs[o++] = sim->world.day_time ? 1.0f : 0.0f;
    obs[o++] = (float)sin(sim->world.time / 54000.0 * 3.14159265358979323846);
    obs[o++] = (float)cos(sim->world.time / 54000.0 * 3.14159265358979323846);

    /* 6 nearest visible/local NPCs. */
    for (k = 0; k < TR_PROG_NPCS; k++) {
        best_d[k] = 1e9f;
        best_i[k] = -1;
    }
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        float dx;
        float dy;
        float d;
        if (!n->active)
            continue;
        dx = n->position.x + (float)n->width * 0.5f - cx;
        dy = n->position.y + (float)n->height * 0.5f - cy;
        d = sqrtf(dx * dx + dy * dy);
        for (k = 0; k < TR_PROG_NPCS; k++) {
            if (d < best_d[k]) {
                int m;
                for (m = TR_PROG_NPCS - 1; m > k; m--) {
                    best_d[m] = best_d[m - 1];
                    best_i[m] = best_i[m - 1];
                }
                best_d[k] = d;
                best_i[k] = i;
                break;
            }
        }
    }
    for (k = 0; k < TR_PROG_NPCS; k++) {
        if (best_i[k] >= 0 && best_d[k] < 800.0f) {
            const tr_tick_npc_t *n = &sim->npcs[best_i[k]];
            obs[o++] = (n->position.x + (float)n->width * 0.5f - cx) / 800.0f;
            obs[o++] = (n->position.y + (float)n->height * 0.5f - cy) / 800.0f;
            obs[o++] = pg_clampf(n->velocity.x / 8.0f, -2.0f, 2.0f);
            obs[o++] = pg_clampf(n->velocity.y / 8.0f, -2.0f, 2.0f);
            if (pg_is_hostile(n)) {
                obs[o++] = n->life_max > 0 ? (float)n->life / (float)n->life_max : 1.0f;
            } else {
                obs[o++] = -0.5f;
            }
        } else {
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
        }
    }

    /* 6 nearest dropped items. */
    for (k = 0; k < TR_PROG_ITEMS; k++) {
        ibest_d[k] = 1e9f;
        ibest_i[k] = -1;
    }
    for (i = 0; i < sim->item_count && i < TR_TICK_SIM_ITEM_CAP; i++) {
        const tr_tick_item_t *it = &sim->items[i];
        float dx;
        float dy;
        float d;
        if (!it->active)
            continue;
        dx = it->position.x - cx;
        dy = it->position.y - cy;
        d = sqrtf(dx * dx + dy * dy);
        for (k = 0; k < TR_PROG_ITEMS; k++) {
            if (d < ibest_d[k]) {
                int m;
                for (m = TR_PROG_ITEMS - 1; m > k; m--) {
                    ibest_d[m] = ibest_d[m - 1];
                    ibest_i[m] = ibest_i[m - 1];
                }
                ibest_d[k] = d;
                ibest_i[k] = i;
                break;
            }
        }
    }
    for (k = 0; k < TR_PROG_ITEMS; k++) {
        if (ibest_i[k] >= 0 && ibest_d[k] < 800.0f) {
            const tr_tick_item_t *it = &sim->items[ibest_i[k]];
            obs[o++] = (it->position.x - cx) / 800.0f;
            obs[o++] = (it->position.y - cy) / 800.0f;
            obs[o++] = pg_item_drop_category(it->type);
        } else {
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
        }
    }

    /* Hotbar 10 slots: category + normalized stack count. */
    for (k = 0; k < TR_PROG_HOTBAR; k++) {
        const tr_tick_item_t *it = &p->inventory[k];
        obs[o++] = pg_hotbar_category(it);
        obs[o++] = (it->type > 0 && it->stack > 0)
            ? pg_clampf((float)it->stack / 99.0f, 0.0f, 1.0f) : 0.0f;
    }

    /* Key material totals (9 floats). */
    {
        float wood = (float)pg_count_item(p, PG_IT_WOOD);
        float stone = (float)pg_count_item(p, PG_IT_STONE);
        float dirt = (float)pg_count_item(p, PG_IT_DIRT);
        float gel = (float)pg_count_item(p, PG_IT_GEL);
        float ore = (float)pg_count_ore(p);
        float bars = (float)pg_count_bars(p);
        float torches = (float)pg_count_item(p, PG_IT_TORCH);
        float bench = (float)pg_count_item(p, PG_IT_WORKBENCH);
        float furnace = (float)pg_count_item(p, PG_IT_FURNACE);
        obs[o++] = wood / (wood + 50.0f);
        obs[o++] = stone / (stone + 50.0f);
        obs[o++] = dirt / (dirt + 50.0f);
        obs[o++] = gel / (gel + 20.0f);
        obs[o++] = ore / (ore + 20.0f);
        obs[o++] = bars / (bars + 10.0f);
        obs[o++] = torches / (torches + 20.0f);
        obs[o++] = bench / (bench + 2.0f);
        obs[o++] = furnace / (furnace + 2.0f);
    }

    /* Craftable-recipe bitmask of recipes 1..10 (10 floats). */
    for (k = 1; k <= TR_PROG_CRAFT_BASE; k++)
        obs[o++] = pg_find_available_candidate(sim, k) > 0 ? 1.0f : 0.0f;

    /* Explored-map memory (16 floats): slots 0..5; the Iron/Lead slot is
     * written in its own block at TR_PROG_OBS_IRON. */
    for (k = 0; k < TR_PROG_MEM_IRON; k++) {
        int v = st->mem_valid[k];
        obs[o++] = v ? pg_mem_rel(st->mem_x[k] - tx) : 0.0f;
        obs[o++] = v ? pg_mem_rel(st->mem_y[k] - ty) : 0.0f;
        if (k < TR_PROG_MEM_STONE)
            obs[o++] = v ? 1.0f : 0.0f;
    }

    /* Craftable-recipe bitmask of recipes 11..12 (2 floats). */
    for (k = TR_PROG_CRAFT_BASE + 1; k <= TR_PROG_CRAFT_COUNT; k++)
        obs[o++] = pg_find_available_candidate(sim, k) > 0 ? 1.0f : 0.0f;

    /* Episode self-history (20 floats): the milestone bits this player has
     * already earned this episode (0 at t=0). Past events of the agent's own
     * episode only; no world state beyond what it did. */
    for (k = 0; k < TR_PROG_SELF_HIST; k++)
        obs[o++] = (st->milestones >> k) & 1u ? 1.0f : 0.0f;

    /* Iron/Lead block (5 floats): held anvil-metal ore and bars, and the
     * nearest player-seen iron/lead ore tile. */
    {
        float iron_ore = (float)(pg_count_item(p, PG_IT_IRON_ORE)
                                 + pg_count_item(p, PG_IT_LEAD_ORE));
        float iron_bars = (float)(pg_count_item(p, PG_IT_IRON_BAR)
                                  + pg_count_item(p, PG_IT_LEAD_BAR));
        int v = st->mem_valid[TR_PROG_MEM_IRON];
        obs[o++] = iron_ore / (iron_ore + 15.0f);
        obs[o++] = iron_bars / (iron_bars + 10.0f);
        obs[o++] = v ? pg_mem_rel(st->mem_x[TR_PROG_MEM_IRON] - tx) : 0.0f;
        obs[o++] = v ? pg_mem_rel(st->mem_y[TR_PROG_MEM_IRON] - ty) : 0.0f;
        obs[o++] = v ? 1.0f : 0.0f;
    }
}

_Static_assert(TR_PROG_MEM_FEAT == 4 * 3 + 2 * 2, "memory layout");
_Static_assert(TR_PROG_MEM_IRON == 6 && TR_PROG_MEM_SLOTS == 7, "iron memory slot");
_Static_assert((int)TR_PROG_SELF_HIST == (int)TR_PROG_MILESTONE_COUNT,
               "self-history covers every milestone");
_Static_assert(TR_PROG_OBS_SELF_HIST == 433, "TR_PROG_OBS_SELF_HIST");
_Static_assert(TR_PROG_OBS_IRON == 453, "TR_PROG_OBS_IRON");
_Static_assert(TR_PROG_OBS == 458, "TR_PROG_OBS");

enum {
    PG_NEAR_RX = 96,
    PG_NEAR_RY = 64,
    PG_NEAR_MAX_AGE = 4,
    PG_NEAR_MOVE = 2
};

/* Critic nearest-tile kind of an active tile: 0 surface tree trunk, 1 stone,
 * 2 metal ore, 3 work bench, 4 furnace, -1 none. */
static int pg_near_kind(const tr_tick_sim_t *sim, uint16_t t, int32_t y)
{
    if (t == PG_TL_STONE)
        return 1;
    if (t == PG_TL_TREE)
        return y <= (int32_t)sim->world.world_surface + 20 ? 0 : -1;
    if (pg_is_ore_tile(t))
        return 2;
    if (t == PG_TL_WORKBENCH)
        return 3;
    if (t == PG_TL_FURNACE)
        return 4;
    return -1;
}

/* One fused column-major pass over [-96..+96] x [-64..+64] around (px, py):
 * tr_tile_id is y + x * height, so the inner y loop walks memory with
 * stride 1. Writes the nearest absolute tile per kind (-1 = none). */
static void pg_scan_nearest(const tr_tick_sim_t *sim, int32_t px, int32_t py,
                            int32_t nx[TR_PROG_NEAR_KINDS],
                            int32_t ny[TR_PROG_NEAR_KINDS])
{
    const tr_world_t *w = &sim->ck->world;
    int32_t x0 = px - PG_NEAR_RX < 1 ? 1 : px - PG_NEAR_RX;
    int32_t x1 = px + PG_NEAR_RX >= w->width ? w->width - 1 : px + PG_NEAR_RX;
    int32_t y0 = py - PG_NEAR_RY < 1 ? 1 : py - PG_NEAR_RY;
    int32_t y1 = py + PG_NEAR_RY >= w->height ? w->height - 1 : py + PG_NEAR_RY;
    int32_t best[TR_PROG_NEAR_KINDS];
    int32_t x;
    int32_t y;
    int k;

    for (k = 0; k < TR_PROG_NEAR_KINDS; k++) {
        best[k] = 1 << 30;
        nx[k] = -1;
        ny[k] = -1;
    }
    for (x = x0; x <= x1; x++) {
        int32_t dx = x - px;
        int32_t dx2 = dx * dx;
        size_t base = tr_tile_id(w, x, 0);
        const tr_tile_state_t *col = &w->state[base];
        const uint16_t *types = &w->tile_type[base];
        for (y = y0; y <= y1; y++) {
            int32_t dy;
            int32_t d2;
            int kind;
            if (!(col[y].bits & TR_STATE_ACTIVE))
                continue;
            kind = pg_near_kind(sim, types[y], y);
            if (kind < 0)
                continue;
            dy = y - py;
            d2 = dx2 + dy * dy;
            if (d2 < best[kind]) {
                best[kind] = d2;
                nx[kind] = x;
                ny[kind] = y;
            }
        }
    }
}

static int pg_inventory_total(const tr_tick_player_t *p)
{
    int i;
    int n = 0;
    for (i = 0; i < 58; i++) {
        if (p->inventory[i].type > 0 && p->inventory[i].stack > 0)
            n += p->inventory[i].stack;
    }
    return n;
}

/* Refresh the nearest-tile cache unless it is younger than 4 observations,
 * the player moved at most 2 tiles, no milestone or inventory decrease
 * (a placement or craft) happened, and every cached target still exists. */
static void pg_update_near_cache(const tr_tick_sim_t *sim, tr_prog_state_t *st,
                                 int32_t px, int32_t py)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t inv = pg_inventory_total(&sim->players[0]);
    int fresh = st->near_valid
        && st->near_age < PG_NEAR_MAX_AGE
        && abs(px - st->near_px) <= PG_NEAR_MOVE
        && abs(py - st->near_py) <= PG_NEAR_MOVE
        && st->near_ms == st->milestones
        && inv >= st->near_inv;
    int k;

    for (k = 0; fresh && k < TR_PROG_NEAR_KINDS; k++) {
        size_t id;
        if (st->near_x[k] < 0)
            continue;
        id = tr_tile_id(w, st->near_x[k], st->near_y[k]);
        if (!(w->state[id].bits & TR_STATE_ACTIVE)
            || pg_near_kind(sim, w->tile_type[id], st->near_y[k]) != k)
            fresh = 0;
    }
    if (fresh) {
        st->near_age++;
        st->near_inv = inv;
        return;
    }
    pg_scan_nearest(sim, px, py, st->near_x, st->near_y);
    st->near_valid = 1;
    st->near_age = 1;
    st->near_px = px;
    st->near_py = py;
    st->near_ms = st->milestones;
    st->near_inv = inv;
}

void tr_prog_observe_critic(const tr_tick_sim_t *sim,
                            const tr_prog_state_t *st_in,
                            float critic_obs[TR_PROG_CRITIC_OBS])
{
    /* The nearest-tile cache lives in the episode state; every caller owns
     * a mutable tr_prog_state_t (the const in the ABI predates the cache). */
    tr_prog_state_t *st = (tr_prog_state_t *)st_in;
    const tr_tick_player_t *p = &sim->players[0];
    int32_t px = (int32_t)((p->position.x + (float)p->width * 0.5f) / 16.0f);
    int32_t py = (int32_t)((p->position.y + (float)p->height * 0.5f) / 16.0f);
    int o = 0;
    int32_t i;
    int k;
    int32_t hostiles = 0;

    pg_update_near_cache(sim, st, px, py);
    for (k = 0; k < 3; k++) {
        if (st->near_x[k] >= 0) {
            critic_obs[o++] = pg_clampf((float)(st->near_x[k] - px) / 100.0f, -2.0f, 2.0f);
            critic_obs[o++] = pg_clampf((float)(st->near_y[k] - py) / 100.0f, -2.0f, 2.0f);
        } else {
            critic_obs[o++] = 0.0f;
            critic_obs[o++] = 0.0f;
        }
    }
    for (k = 3; k < 5; k++) {
        if (st->near_x[k] >= 0) {
            float dx = (float)(st->near_x[k] - px);
            float dy = (float)(st->near_y[k] - py);
            critic_obs[o++] = pg_clampf(sqrtf(dx * dx + dy * dy) / 100.0f, 0.0f, 1.5f);
        } else {
            critic_obs[o++] = 1.5f;
        }
    }

    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (pg_is_hostile(&sim->npcs[i]))
            hostiles++;
    }
    critic_obs[o++] = pg_clampf((float)hostiles / 10.0f, 0.0f, 2.0f);
    {
        float left = st->max_ticks > 0
            ? pg_clampf((float)(st->max_ticks - st->ticks) / (float)st->max_ticks, 0.0f, 1.0f)
            : 0.0f;
        if (st->stall_ticks > 0) {
            float stall_left = pg_clampf((float)(st->stall_ticks - st->ticks_since_milestone)
                                         / (float)st->stall_ticks, 0.0f, 1.0f);
            if (stall_left < left)
                left = stall_left;
        }
        critic_obs[o++] = left;
    }
    critic_obs[o++] = p->stat_life_max2 > 0
        ? (float)p->stat_life / (float)p->stat_life_max2 : 0.0f;
    critic_obs[o++] = (float)__builtin_popcount(st->milestones)
        / (float)TR_PROG_MILESTONE_COUNT;

    /* All 20 milestone bits. */
    for (k = 0; k < TR_PROG_MILESTONE_COUNT; k++)
        critic_obs[o++] = (st->milestones & (1u << k)) ? 1.0f : 0.0f;
}

float tr_prog_reward(const tr_tick_sim_t *sim, tr_prog_state_t *st,
                     int enable_shaping)
{
    /* Milestone ladder: underground smelting and metal-tier milestones
     * dominate the surface crafts, so the deepest step outweighs every
     * wood-tier craft. Every single-step reward (max KILL_BOSS 8.0) fits
     * inside reward_clip = 10. */
    static const float k_m_rew[TR_PROG_MILESTONE_COUNT] = {
        0.25f,  /* 0: WOOD_1 */
        0.50f,  /* 1: WOOD_10 */
        0.75f,  /* 2: CRAFT_BENCH */
        1.00f,  /* 3: PLACE_BENCH */
        1.00f,  /* 4: STONE_20 */
        1.25f,  /* 5: MINE_ORE */
        0.50f,  /* 6: CRAFT_TORCH */
        2.50f,  /* 7: CRAFT_FURNACE */
        0.75f,  /* 8: CRAFT_SWORD */
        0.75f,  /* 9: KILL_HOSTILE */
        2.75f,  /* 10: PLACE_FURNACE */
        3.50f,  /* 11: METAL_BAR */
        4.50f,  /* 12: CRAFT_ANVIL */
        4.50f,  /* 13: PLACE_ANVIL */
        5.00f,  /* 14: METAL_PICK */
        0.50f,  /* 15: CRAFT_BOW */
        0.60f,  /* 16: ARMOR_PIECE */
        5.00f,  /* 17: LIFE_CRYSTAL */
        5.50f,  /* 18: BOSS_SUMMON */
        8.00f   /* 19: KILL_BOSS */
    };
    static const int32_t k_subgoal_slots[5] = {
        TR_PROG_CRAFT_WORKBENCH,
        TR_PROG_CRAFT_FURNACE,
        TR_PROG_CRAFT_METAL_BAR,
        TR_PROG_CRAFT_ANVIL,
        TR_PROG_CRAFT_METAL_PICK
    };
    static const float k_subgoal_rew[5] = { 0.125f, 0.75f, 1.00f, 1.50f, 1.50f };
    const tr_tick_player_t *p = &sim->players[0];
    int32_t wood = pg_count_item(p, PG_IT_WOOD);
    int32_t stone = pg_count_item(p, PG_IT_STONE);
    int32_t ore = pg_count_ore(p);
    int32_t iron_ore = pg_count_item(p, PG_IT_IRON_ORE) + pg_count_item(p, PG_IT_LEAD_ORE);
    int32_t iron_bars = pg_count_item(p, PG_IT_IRON_BAR) + pg_count_item(p, PG_IT_LEAD_BAR);
    int32_t bars = pg_count_bars(p);
    int32_t wb = pg_count_item(p, PG_IT_WORKBENCH);
    int32_t torch = pg_count_item(p, PG_IT_TORCH);
    int32_t furnace = pg_count_item(p, PG_IT_FURNACE);
    int32_t sword = pg_count_item(p, PG_IT_WOOD_SWORD);
    int32_t anvil = pg_count_item(p, PG_IT_IRON_ANVIL) + pg_count_item(p, PG_IT_LEAD_ANVIL);
    int has_metal_pick = pg_is_metal_pick_item(st->last_craft_item);
    int has_bow = pg_is_bow_item(st->last_craft_item);
    int has_boss_summon = pg_is_boss_summon_item(st->last_craft_item);
    uint32_t hit = 0;
    uint32_t new_bits = 0;
    float rew = 0.0f;
    int k;
    int i;

    for (i = 0; i < 58; i++) {
        const tr_tick_item_t *it = &p->inventory[i];
        if (it->type <= 0 || it->stack <= 0)
            continue;
        if (pg_is_metal_pick_item(it->type))
            has_metal_pick = 1;
        if (pg_is_bow_item(it->type))
            has_bow = 1;
        if (pg_is_boss_summon_item(it->type))
            has_boss_summon = 1;
    }

    if (wood >= 1)
        hit |= TR_PROG_M_WOOD_1;
    if (wood >= 10)
        hit |= TR_PROG_M_WOOD_10;
    if (wb >= 1 || st->last_craft_item == PG_IT_WORKBENCH)
        hit |= TR_PROG_M_CRAFT_BENCH;
    if (pg_tile_near(sim, PG_TL_WORKBENCH, 8))
        hit |= TR_PROG_M_PLACE_BENCH;
    if (stone >= 20)
        hit |= TR_PROG_M_STONE_20;
    if (ore >= 1)
        hit |= TR_PROG_M_MINE_ORE;
    if (torch >= 1 || st->last_craft_item == PG_IT_TORCH)
        hit |= TR_PROG_M_CRAFT_TORCH;
    if (furnace >= 1 || st->last_craft_item == PG_IT_FURNACE)
        hit |= TR_PROG_M_CRAFT_FURNACE;
    if (sword >= 1 || st->last_craft_item == PG_IT_WOOD_SWORD)
        hit |= TR_PROG_M_CRAFT_SWORD;
    if (st->kills >= 1)
        hit |= TR_PROG_M_KILL_HOSTILE;
    if (pg_tile_near(sim, PG_TL_FURNACE, 8))
        hit |= TR_PROG_M_PLACE_FURNACE;
    if (bars >= 1 || pg_is_bar_item(st->last_craft_item))
        hit |= TR_PROG_M_METAL_BAR;
    if (anvil >= 1 || st->last_craft_item == PG_IT_IRON_ANVIL
        || st->last_craft_item == PG_IT_LEAD_ANVIL)
        hit |= TR_PROG_M_CRAFT_ANVIL;
    if (pg_tile_near(sim, PG_TL_ANVIL, 8))
        hit |= TR_PROG_M_PLACE_ANVIL;
    if (has_metal_pick)
        hit |= TR_PROG_M_METAL_PICK;
    if (has_bow)
        hit |= TR_PROG_M_CRAFT_BOW;
    if (pg_has_armor_piece(p))
        hit |= TR_PROG_M_ARMOR_PIECE;
    if (p->stat_life_max > 100)
        hit |= TR_PROG_M_LIFE_CRYSTAL;
    if (has_boss_summon)
        hit |= TR_PROG_M_BOSS_SUMMON;
    if (st->boss_kills >= 1)
        hit |= TR_PROG_M_KILL_BOSS;

    uint32_t prev_ms = st->milestones;
    for (k = 0; k < TR_PROG_MILESTONE_COUNT; k++) {
        uint32_t bit = 1u << k;
        if ((hit & bit) && !(st->milestones & bit)) {
            st->milestones |= bit;
            new_bits |= bit;
            rew += k_m_rew[k];
        }
    }
    /* Stall horizon clock: one call per tick. */
    if (new_bits != 0)
        st->ticks_since_milestone = 0;
    else
        st->ticks_since_milestone++;

    if (enable_shaping) {
        /* Capped raw resource delta shaping (anti-rut), scaled 0.25x with
         * the milestone ladder so the shaping-to-milestone ratio holds. */
        int32_t w_old = st->prev_wood < 50 ? st->prev_wood : 50;
        int32_t w_new = wood < 50 ? wood : 50;
        int32_t s_old = st->prev_stone < 40 ? st->prev_stone : 40;
        int32_t s_new = stone < 40 ? stone : 40;
        int32_t o_old = st->prev_ore < 24 ? st->prev_ore : 24;
        int32_t o_new = ore < 24 ? ore : 24;
        int32_t ptx = (int32_t)((p->position.x + (float)p->width * 0.5f) / 16.0f);
        int32_t pty = (int32_t)((p->position.y + (float)p->height * 0.5f) / 16.0f);
        int32_t feet_y = (int32_t)((p->position.y + (float)p->height) / 16.0f);
        int32_t surface = (int32_t)sim->world.world_surface;

        if (w_new > w_old)
            rew += 0.0125f * (float)(w_new - w_old);
        if (s_new > s_old)
            rew += 0.0075f * (float)(s_new - s_old);
        if (o_new > o_old)
            rew += 0.025f * (float)(o_new - o_old);
        /* Iron/Lead pickup bonus: +0.05 per newly held ore up to 15 total
         * (+0.75 max), on top of the generic ore delta, so the anvil metal
         * outranks copper/tin veins. */
        {
            int32_t i_old = st->prev_iron_ore < 15 ? st->prev_iron_ore : 15;
            int32_t i_new = iron_ore < 15 ? iron_ore : 15;
            if (i_new > i_old)
                rew += 0.05f * (float)(i_new - i_old);
        }
        /* Iron/Lead bar bonus: +0.35 per newly held bar up to 5 total
         * (+1.75 max), the anvil's input. */
        {
            int32_t ib_old = st->prev_iron_bars < 5 ? st->prev_iron_bars : 5;
            int32_t ib_new = iron_bars < 5 ? iron_bars : 5;
            if (ib_new > ib_old)
                rew += 0.35f * (float)(ib_new - ib_old);
        }

        /* One-time craft-readiness subgoal bonuses, progressive along the
         * metal ladder: Work Bench +0.125, Furnace +0.75, bar +1.00, Anvil
         * +1.50, metal pickaxe +1.50. */
        for (k = 0; k < 5; k++) {
            uint32_t sbit = 1u << k;
            if (!(st->subgoals & sbit)
                && pg_find_available_candidate(sim, k_subgoal_slots[k]) > 0) {
                st->subgoals |= sbit;
                rew += k_subgoal_rew[k];
            }
        }

        /* Furnace-room bonus: a one-time +0.75 (ug_bench_flags bit 2) while
         * a Furnace is carried and not yet placed, for standing next to a
         * 3-wide solid floor at the feet row with a clear, dry 3x2 space
         * above it, base column within px - 3 .. px + 1. */
        if (!(st->ug_bench_flags & 4u) && furnace >= 1
            && !(st->milestones & TR_PROG_M_PLACE_FURNACE)
            && pg_flat_room_near(sim, ptx, feet_y)) {
            st->ug_bench_flags |= 4u;
            rew += 0.75f;
        }

        /* Coarse (tx / 8, ty / 8) exploration novelty bonus, +0.05 per new
         * cell, at most 64 cells of which at most 4 lie on the surface
         * (ty <= world_surface), so surface wandering pays at most +0.20. */
        if (st->explore_count < 64) {
            int32_t cx = ptx / 8;
            int32_t cy = pty / 8;
            uint32_t key = ((uint32_t)(cx & 0xFFFF) << 16) | (uint32_t)(cy & 0xFFFF);
            int on_surface = pty <= surface;
            int seen = 0;
            for (k = 0; k < st->explore_count; k++) {
                if (st->explore_cells[k] == key) {
                    seen = 1;
                    break;
                }
            }
            if (!seen && (!on_surface || st->explore_surface < 4)) {
                st->explore_cells[st->explore_count++] = key;
                if (on_surface)
                    st->explore_surface++;
                rew += 0.05f;
            }
        }

        /* Post-workbench monotonic depth shaping: once the bench is placed,
         * +0.10 per new 3 tiles of feet depth below the episode's spawn
         * feet tile, capped at 60 tiles (+2.00). */
        if ((st->milestones & TR_PROG_M_PLACE_BENCH) != 0 && feet_y > st->spawn_y) {
            int32_t depth = feet_y - st->spawn_y;
            int32_t buckets = (depth < 60 ? depth : 60) / 3;
            if (buckets > st->depth_buckets) {
                rew += 0.10f * (float)(buckets - st->depth_buckets);
                st->depth_buckets = buckets;
            }
        }

        /* Underground workbench shaping: after STONE_20 and before
         * CRAFT_FURNACE, with feet at least 16 tiles below spawn_y, a
         * one-time +0.50 for holding a Work Bench and a one-time +1.25 for
         * a placed Work Bench within 8 tiles. */
        if ((st->milestones & TR_PROG_M_STONE_20) != 0
            && (st->milestones & TR_PROG_M_CRAFT_FURNACE) == 0
            && feet_y >= st->spawn_y + 16) {
            if (!(st->ug_bench_flags & 1u) && wb >= 1) {
                st->ug_bench_flags |= 1u;
                rew += 0.50f;
            }
            if (!(st->ug_bench_flags & 2u) && pg_tile_near(sim, PG_TL_WORKBENCH, 8)) {
                st->ug_bench_flags |= 2u;
                rew += 1.25f;
            }
        }
        /* Anvil-station cue: once 5+ Iron/Lead Bars are smelted, reward standing
         * beside a placed Work Bench (within 8 tiles) so bar-rich runs convert
         * directly into Crafted Anvil instead of wandering away with wb=1 held. */
        if (!(st->ug_bench_flags & 8u) && iron_bars >= 5
            && (st->milestones & TR_PROG_M_CRAFT_ANVIL) == 0
            && pg_tile_near(sim, PG_TL_WORKBENCH, 8)) {
            st->ug_bench_flags |= 8u;
            rew += 1.00f;
        }

        if (p->stat_life < st->prev_life)
            rew -= 0.005f * (float)(st->prev_life - p->stat_life);
        if (p->dead || p->stat_life <= 0)
            rew -= 1.5f;

        /* Duplicate wood-craft penalty: burning 10-30 Wood on extra Wood Armor
         * (before Anvil), duplicate Bows/Swords, or stacked Work Benches
         * (wb >= 2) starves the underground Work Bench + Furnace reserve. */
        if (st->last_craft_rc == TR_TICK_OK && st->last_craft_item > 0) {
            int32_t ci = st->last_craft_item;
            if (ci == PG_IT_WORKBENCH && st->wb_crafts < 255)
                st->wb_crafts++;
            if ((ci == PG_IT_WOOD_SWORD && (prev_ms & TR_PROG_M_CRAFT_SWORD))
                || (ci == PG_IT_WOOD_BOW && (prev_ms & TR_PROG_M_CRAFT_BOW))
                || (ci == PG_IT_WORKBENCH && wb >= 2)) {
                rew -= 0.50f;
            } else if ((ci == k_pg_armor[0][0] || ci == k_pg_armor[0][1]
                        || ci == k_pg_armor[0][2])
                       && (prev_ms & TR_PROG_M_ARMOR_PIECE)
                       && !(prev_ms & TR_PROG_M_CRAFT_ANVIL)) {
                rew -= 0.75f;
            }
        }
    }

    st->prev_wood = wood;
    st->prev_stone = stone;
    st->prev_ore = ore;
    st->prev_iron_ore = iron_ore;
    st->prev_iron_bars = iron_bars;
    st->prev_life = p->stat_life;
    return rew;
}

int32_t tr_prog_sub_bucket(const tr_tick_sim_t *sim, const tr_prog_state_t *st)
{
    const tr_tick_player_t *p;
    int32_t wood;
    int32_t stone;
    int32_t ore;
    int32_t bars;
    int has_wb;
    int has_furnace;
    int has_anvil;
    int has_summon = 0;
    int i;

    if (!sim || !st)
        return 0;

    p = &sim->players[0];
    wood = pg_count_item(p, PG_IT_WOOD);
    stone = pg_count_item(p, PG_IT_STONE);
    ore = pg_count_ore(p);
    bars = pg_count_bars(p);
    has_wb = (pg_count_item(p, PG_IT_WORKBENCH) > 0)
        || ((st->milestones & TR_PROG_M_PLACE_BENCH) != 0);
    has_furnace = (pg_count_item(p, PG_IT_FURNACE) > 0)
        || ((st->milestones & TR_PROG_M_PLACE_FURNACE) != 0);
    has_anvil = (pg_count_item(p, PG_IT_IRON_ANVIL) + pg_count_item(p, PG_IT_LEAD_ANVIL) > 0)
        || ((st->milestones & TR_PROG_M_PLACE_ANVIL) != 0);

    for (i = 0; i < 58; i++) {
        if (p->inventory[i].stack > 0 && pg_is_boss_summon_item(p->inventory[i].type)) {
            has_summon = 1;
            break;
        }
    }

    if (bars >= 3 || (has_anvil && bars >= 1) || has_summon)
        return 3;
    if ((stone >= 20 && ore >= 3) || (has_furnace && ore >= 1))
        return 2;
    if (has_wb || (wood >= 10 && stone >= 10))
        return 1;
    return 0;
}
