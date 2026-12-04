/*
 * Legal Terraria Boss Gauntlet RL ABI implementation (see boss_env.h).
 *
 * The tick path is prog_env's (tr_client_frame_before_tick,
 * tr_tick_apply_action, tr_client_frame_after_action, tr_tick_run_in_world)
 * with zero teleports, zero auto-aim and zero mid-episode item injection.
 * The only state writes outside the verified tick are the scenario build
 * (tr_boss_prepare_scenario, before the episode) and the optional
 * training-only boss life scale at spawn (hp_pct < 100, refused in eval).
 */

#include "terraria/boss_env.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "terraria/client_frame.h"
#include "terraria/item/item.h"
#include "terraria/npc/npc.h"
#include "terraria/player/defense.h"
#include "terraria/player/player.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_worldgen.h"

/* Item IDs (verified against src/tables/item_defaults.c / the oracle's
 * dump_entities/item_defaults.jsonl: damage, useTime, shoot, ammo,
 * defense, slots). */
enum {
    BE_IT_LESSER_HEAL = 28,   /* healLife 50 */
    BE_IT_FLAMING_ARROW = 41, /* ammo 40, shoot 2 */
    BE_IT_EYE = 43,           /* Suspicious Looking Eye */
    BE_IT_LIGHTS_BANE = 46,   /* damage 16, shoot 974 */
    BE_IT_BAND_REGEN = 49,
    BE_IT_CLOUD = 53,         /* Cloud in a Bottle */
    BE_IT_HERMES = 54,
    BE_IT_WORM_FOOD = 70,
    BE_IT_GOLD_GREAVES = 79,  /* defense 4, legSlot 4 */
    BE_IT_GOLD_CHAIN = 83,    /* defense 5, bodySlot 4 */
    BE_IT_HOOK = 84,          /* Grappling Hook, shoot 13 */
    BE_IT_GOLD_HELMET = 92,   /* defense 4, headSlot 4 */
    BE_IT_PLATFORM = 94,
    BE_IT_MUSKET_BALL = 97,   /* ammo 97, shoot 14 */
    BE_IT_MINISHARK = 98,     /* damage 6, useTime 8, autoReuse, useAmmo 97 */
    BE_IT_SHADOW_GREAVES = 100,
    BE_IT_SHADOW_SCALE = 101,
    BE_IT_SHADOW_HELMET = 102,
    BE_IT_MOLTEN_FURY = 120,  /* damage 31, useAmmo 40 */
    BE_IT_HEAL = 188,         /* healLife 100 */
    BE_IT_METEOR_SHOT = 234,  /* ammo 97, shoot 36 */
    BE_IT_HELLFIRE_ARROW = 265, /* ammo 40, shoot 41 */
    BE_IT_VOODOO = 267,       /* Guide Voodoo Doll */
    BE_IT_SLIME_CROWN = 560,
    BE_IT_FROSTBURN_ARROW = 988, /* ammo 40, shoot 172 */
    BE_IT_ABEEMINATION = 1133,
    BE_IT_PLAT_BOW = 3480,    /* damage 13, useTime 25, useAmmo 40 */
    BE_IT_GOLD_BOW = 3516     /* damage 11, useTime 26, useAmmo 40 */
};

enum {
    BE_TL_TORCH = 4,
    BE_TL_TREE = 5,
    BE_TL_PLATFORM = 19,
    BE_TL_MUD = 59,
    BE_TL_JUNGLE_GRASS = 60,
    BE_TL_ASH = 57,
    BE_TL_MUSHROOM_TREE = 72,
    BE_TL_CACTUS = 80,
    BE_TL_CAMPFIRE = 215,
    BE_TL_PALM = 323
};

enum {
    BE_NPC_GUIDE = 22,
    BE_ARENA_HALF = 35,       /* 71-tile arena: [cx-35, cx+35] */
    BE_WOF_BRIDGE_DEFAULT = 1600,
    BE_WOF_CORRIDOR = 24,
    BE_INV = 58
};

/* Hotbar and backpack slots of the loadout. */
enum {
    BE_SLOT_W0 = 0, BE_SLOT_W1 = 1, BE_SLOT_PLAT = 2, BE_SLOT_SUMMON = 3,
    BE_SLOT_POTION = 4, BE_SLOT_HOOK = 9, BE_SLOT_AMMO0 = 54, BE_SLOT_AMMO1 = 55
};

static float be_clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static float be_soft(float v, float s)
{
    return v / (fabsf(v) + s);
}

int32_t tr_boss_type_from_name(const char *name)
{
    if (!name)
        return -1;
    if (strcmp(name, "king_slime") == 0 || strcmp(name, "ks") == 0)
        return TR_BOSS_KING_SLIME;
    if (strcmp(name, "eoc") == 0)
        return TR_BOSS_EOC;
    if (strcmp(name, "queen_bee") == 0 || strcmp(name, "qb") == 0)
        return TR_BOSS_QUEEN_BEE;
    if (strcmp(name, "eow") == 0)
        return TR_BOSS_EOW;
    if (strcmp(name, "wof") == 0)
        return TR_BOSS_WOF;
    return -1;
}

const char *tr_boss_name(int32_t boss_type)
{
    switch (boss_type) {
    case TR_BOSS_KING_SLIME: return "king_slime";
    case TR_BOSS_EOC: return "eoc";
    case TR_BOSS_QUEEN_BEE: return "queen_bee";
    case TR_BOSS_EOW: return "eow";
    case TR_BOSS_WOF: return "wof";
    default: return "?";
    }
}

int32_t tr_boss_summon_item(int32_t boss_type)
{
    switch (boss_type) {
    case TR_BOSS_KING_SLIME: return BE_IT_SLIME_CROWN;
    case TR_BOSS_EOC: return BE_IT_EYE;
    case TR_BOSS_QUEEN_BEE: return BE_IT_ABEEMINATION;
    case TR_BOSS_EOW: return BE_IT_WORM_FOOD;
    case TR_BOSS_WOF: return BE_IT_VOODOO;
    default: return 0;
    }
}

int tr_boss_is_part(int32_t boss_type, int32_t t)
{
    if (boss_type == TR_BOSS_EOW)
        return t >= 13 && t <= 15;
    if (boss_type == TR_BOSS_WOF)
        return t == 113 || t == 114;
    return t == boss_type;
}

int tr_boss_downed(const tr_tick_sim_t *sim, int32_t boss_type)
{
    switch (boss_type) {
    case TR_BOSS_KING_SLIME: return sim->world.npc_downed_slime_king ? 1 : 0;
    case TR_BOSS_EOC: return sim->world.npc_downed_boss1 ? 1 : 0;
    case TR_BOSS_EOW: return sim->world.npc_downed_boss2 ? 1 : 0;
    case TR_BOSS_QUEEN_BEE: return sim->world.npc_downed_queen_bee ? 1 : 0;
    case TR_BOSS_WOF: return sim->world.hard_mode ? 1 : 0;
    default: return 0;
    }
}

static int32_t be_npc_n(const tr_tick_sim_t *sim)
{
    int32_t n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    return n;
}

static int32_t be_proj_n(const tr_tick_sim_t *sim)
{
    int32_t n = sim->projectile_count;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    return n;
}

int32_t tr_boss_life(const tr_tick_sim_t *sim, int32_t boss_type, int32_t *life_max,
                     int32_t *parts)
{
    int32_t i, n = be_npc_n(sim), life = 0, lmax = 0, cnt = 0;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *q = &sim->npcs[i];
        if (!q->active || !tr_boss_is_part(boss_type, q->type))
            continue;
        cnt++;
        /* realLife followers (WoF eyes) share the head's life. */
        if (q->real_life >= 0 && q->real_life != i)
            continue;
        life += q->life > 0 ? q->life : 0;
        lmax += q->life_max;
    }
    if (life_max)
        *life_max = lmax;
    if (parts)
        *parts = cnt;
    return life;
}

int32_t tr_boss_main_slot(const tr_tick_sim_t *sim, int32_t boss_type)
{
    int32_t i, n = be_npc_n(sim), any = -1;
    int32_t want = boss_type;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *q = &sim->npcs[i];
        if (!q->active || !tr_boss_is_part(boss_type, q->type))
            continue;
        if (q->type == want)
            return i;
        if (any < 0)
            any = i;
    }
    return any;
}

static int be_is_hostile(const tr_tick_npc_t *n)
{
    return n->active && !n->town_npc && !n->friendly && n->catch_item == 0 && n->life_max > 1;
}

static int be_count_potions(const tr_tick_player_t *p)
{
    int i, n = 0;
    for (i = 0; i < BE_INV; i++)
        if (p->inventory[i].stack > 0 && p->inventory[i].heal_life > 0
            && p->inventory[i].potion)
            n += p->inventory[i].stack;
    return n;
}

static int be_count_ammo(const tr_tick_player_t *p, int32_t use_ammo)
{
    int i, n = 0;
    if (use_ammo <= 0)
        return -1;
    for (i = 0; i < BE_INV; i++)
        if (p->inventory[i].stack > 0 && p->inventory[i].ammo == use_ammo)
            n += p->inventory[i].stack;
    return n;
}

/* ---- scenario building --------------------------------------------------- */

static int be_in(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int be_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return be_in(w, x, y) && (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int be_solid_ground(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    uint16_t t;
    if (!be_active(w, x, y))
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    return t < 699 && sim->world.tile_solid[t] && !sim->world.tile_solid_top[t];
}

/* First full solid tile from the top of column x (trees, plants and
 * platforms are not ground). */
static int32_t be_ground_y(const tr_tick_sim_t *sim, int32_t x)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t y;
    for (y = 10; y < w->height - 10; y++)
        if (be_solid_ground(sim, x, y))
            return y;
    return w->height - 10;
}

/* A player mining or cutting the tile away: tile gone, wall kept. */
static int be_clear_tile(tr_tick_sim_t *sim, int32_t x, int32_t y, int clear_liquid)
{
    tr_world_t *w = &sim->ck->world;
    size_t id;
    int changed = 0;
    if (!be_in(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    if (w->state[id].bits & TR_STATE_ACTIVE) {
        w->state[id].bits &= ~(TR_STATE_ACTIVE | UINT32_C(0x0f000000)); /* active, half, slope */
        w->tile_type[id] = 0;
        w->state[id].frame_x = 0;
        w->state[id].frame_y = 0;
        changed = 1;
    }
    if (clear_liquid && w->liquid[id].amount) {
        w->liquid[id].amount = 0;
        w->liquid[id].flags = 0;
        changed = 1;
    }
    if (changed)
        tr_tick_mark_tile_dirty(sim->ck, x, y);
    return changed;
}

/* Remove a whole multi-tile object (furniture, plants, pots): flood over
 * the 4-connected frame-important tiles of the same type, so no broken
 * half object (that TileFrame would have to break) is left behind. Plain
 * tiles clear alone. */
static int be_clear_obj(tr_tick_sim_t *sim, int32_t x, int32_t y, int clear_liquid)
{
    static int32_t stack[4096][2];
    tr_world_t *w = &sim->ck->world;
    int32_t sp = 0, n = 0;
    uint16_t t;
    if (!be_active(w, x, y))
        return be_clear_tile(sim, x, y, clear_liquid);
    t = w->tile_type[tr_tile_id(w, x, y)];
    if (t >= 699 || !sim->world.tile_frame_important[t])
        return be_clear_tile(sim, x, y, clear_liquid);
    stack[sp][0] = x;
    stack[sp][1] = y;
    sp++;
    while (sp > 0) {
        int32_t cx, cy, d;
        static const int32_t dd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        sp--;
        cx = stack[sp][0];
        cy = stack[sp][1];
        if (!be_active(w, cx, cy) || w->tile_type[tr_tile_id(w, cx, cy)] != t)
            continue;
        n += be_clear_tile(sim, cx, cy, clear_liquid);
        for (d = 0; d < 4 && sp < 4096; d++) {
            stack[sp][0] = cx + dd[d][0];
            stack[sp][1] = cy + dd[d][1];
            sp++;
        }
    }
    return n;
}

static int be_frame_important_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    uint16_t t;
    if (!be_active(w, x, y))
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    return t < 699 && sim->world.tile_frame_important[t];
}

static void be_set_block(tr_tick_sim_t *sim, int32_t x, int32_t y, uint16_t type)
{
    tr_world_t *w = &sim->ck->world;
    size_t id;
    if (!be_in(w, x, y))
        return;
    id = tr_tile_id(w, x, y);
    tr_tile_reset_to_type(w, id, type);
    tr_tick_mark_tile_dirty(sim->ck, x, y);
}

static void be_set_lava(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = &sim->ck->world;
    size_t id;
    if (!be_in(w, x, y))
        return;
    be_clear_tile(sim, x, y, 1);
    id = tr_tile_id(w, x, y);
    w->liquid[id].amount = 255;
    w->liquid[id].flags = 1; /* LiquidID.Lava */
    tr_tick_mark_tile_dirty(sim->ck, x, y);
}

static int be_place(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type, int32_t style,
                    int *placed)
{
    int rc = tr_tick_place_tile_result(sim, x, y, type, 1, 0, 0, style, placed);
    if (rc == TR_TICK_OK && placed && *placed) {
        const tr_world_t *w = &sim->ck->world;
        *placed = be_active(w, x, y) && w->tile_type[tr_tile_id(w, x, y)] == (uint16_t)type;
    }
    return rc;
}

static int be_is_tree_like(uint16_t t)
{
    return t == BE_TL_TREE || t == BE_TL_PALM || t == BE_TL_MUSHROOM_TREE || t == BE_TL_CACTUS;
}

/* Centre of the flattest 71-column surface window that is at least 70%
 * Jungle (Jungle Grass 60 or Mud 59 on top), -1 when none. The Abeemination
 * needs the player in the Jungle (Player.cs 42816-42853, item_consume.c:
 * ZoneJungle, SceneMetrics JungleTileThreshold 140); a flat window keeps
 * the platform tiers within hook range of the ground. */
static int32_t be_find_jungle(const tr_tick_sim_t *sim)
{
    enum { BE_MAXW = 8400 };
    static int32_t g[BE_MAXW];
    static uint8_t jg[BE_MAXW];
    const tr_world_t *w = &sim->ck->world;
    int32_t maxx = sim->world.max_tiles_x < BE_MAXW ? sim->world.max_tiles_x : BE_MAXW;
    int32_t x, c, best_c = -1, best_range = 1 << 30, best_j = 0;
    for (x = 0; x < maxx; x++) {
        uint16_t t;
        g[x] = be_ground_y(sim, x);
        t = w->tile_type[tr_tile_id(w, x, g[x])];
        jg[x] = (uint8_t)(g[x] < (int32_t)sim->world.world_surface + 40
                          && (t == BE_TL_JUNGLE_GRASS || t == BE_TL_MUD));
    }
    for (c = 200 + BE_ARENA_HALF; c < maxx - 200 - BE_ARENA_HALF; c++) {
        int32_t lo = 1 << 30, hi = -1, nj = 0, range;
        if (!jg[c])
            continue;
        for (x = c - BE_ARENA_HALF; x <= c + BE_ARENA_HALF; x++) {
            nj += jg[x];
            if (g[x] < lo)
                lo = g[x];
            if (g[x] > hi)
                hi = g[x];
        }
        if (nj * 10 < (2 * BE_ARENA_HALF + 1) * 7)
            continue;
        range = hi - lo;
        if (range < best_range || (range == best_range && nj > best_j)) {
            best_range = range;
            best_j = nj;
            best_c = c;
        }
    }
    return best_c;
}

static int be_surface_arena(tr_tick_sim_t *sim, int32_t cx, tr_boss_arena_t *info)
{
    tr_world_t *w = &sim->ck->world;
    int32_t x0 = cx - BE_ARENA_HALF, x1 = cx + BE_ARENA_HALF;
    int32_t gmin = w->height, top, x, y;
    int rc;

    for (x = x0; x <= x1; x++) {
        int32_t g = be_ground_y(sim, x);
        if (g < gmin)
            gmin = g;
    }
    info->center_x = cx;
    info->ground_y = gmin;
    info->tier1_y = gmin - 6;
    info->tier2_y = gmin - 12;
    info->x0 = x0;
    info->x1 = x1;
    top = info->tier2_y - 12;
    if (top < 5)
        top = 5;

    /* Clear the arena column range above the ground; trees (and cacti)
     * reaching into a 4-tile margin go too, whole, so no half tree is left. */
    for (x = x0 - 4; x <= x1 + 4; x++) {
        int32_t g = be_ground_y(sim, x);
        int inside = x >= x0 && x <= x1;
        for (y = top - 30; y < g; y++) {
            size_t id;
            if (!be_in(w, x, y))
                continue;
            id = tr_tile_id(w, x, y);
            if (!(w->state[id].bits & TR_STATE_ACTIVE)) {
                if (inside && y >= top && w->liquid[id].amount)
                    info->cleared += be_clear_tile(sim, x, y, 1);
                continue;
            }
            if ((inside && y >= top) || be_is_tree_like(w->tile_type[id]))
                info->cleared += be_clear_obj(sim, x, y, inside);
        }
    }
    /* Reframe the ground row (grass edges under the removed plants). */
    for (x = x0 - 5; x <= x1 + 5; x++) {
        rc = tr_tick_square_tile_frame(sim, x, be_ground_y(sim, x));
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Two tiers of Wooden Platforms (tile 19, item 94's createTile). */
    for (x = x0; x <= x1; x++) {
        int32_t row;
        for (row = 0; row < 2; row++) {
            int32_t yy = row ? info->tier2_y : info->tier1_y;
            int placed = 0;
            if (be_active(w, x, yy))
                continue;
            rc = be_place(sim, x, yy, BE_TL_PLATFORM, 0, &placed);
            if (rc != TR_TICK_OK)
                return rc;
            info->platforms += placed;
        }
    }
    /* Torches every 10 tiles standing on the lower tier (ground fallback). */
    for (x = x0 + 5; x <= x1; x += 10) {
        int placed = 0;
        rc = be_place(sim, x, info->tier1_y - 1, BE_TL_TORCH, 0, &placed);
        if (rc != TR_TICK_OK)
            return rc;
        if (!placed) {
            int32_t g = be_ground_y(sim, x);
            if (!be_active(w, x, g - 1)) {
                rc = be_place(sim, x, g - 1, BE_TL_TORCH, 0, &placed);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        info->torches += placed;
    }
    /* One Campfire (3x2) on flat ground near the centre, off the spawn
     * column so the player does not stand inside it. */
    {
        int32_t d;
        for (d = 6; d <= 30 && !info->campfires; d++) {
            int32_t s;
            for (s = -1; s <= 1 && !info->campfires; s += 2) {
                int32_t xc = cx + s * d;
                int32_t g = be_ground_y(sim, xc);
                int placed = 0;
                if (be_ground_y(sim, xc - 1) != g || be_ground_y(sim, xc + 1) != g)
                    continue;
                if (be_active(w, xc - 1, g - 1) || be_active(w, xc, g - 1)
                    || be_active(w, xc + 1, g - 1) || be_active(w, xc - 1, g - 2)
                    || be_active(w, xc, g - 2) || be_active(w, xc + 1, g - 2))
                    continue;
                rc = be_place(sim, xc, g - 1, BE_TL_CAMPFIRE, 0, &placed);
                if (rc != TR_TICK_OK)
                    return rc;
                if (!placed) {
                    const tr_world_t *ww = &sim->ck->world;
                    placed = be_active(ww, xc, g - 1)
                        && ww->tile_type[tr_tile_id(ww, xc, g - 1)] == BE_TL_CAMPFIRE;
                }
                info->campfires += placed;
            }
        }
    }
    return TR_TICK_OK;
}

static int be_wof_bridge(tr_tick_sim_t *sim, int32_t width, tr_boss_arena_t *info)
{
    tr_world_t *w = &sim->ck->world;
    int32_t maxx = sim->world.max_tiles_x;
    int32_t yb = sim->world.max_tiles_y - 135;
    /* Start in the west third: NPC.SpawnWOF (NPC.cs 64764) spawns the wall
     * on the doll's world-edge side and AI_027 walks it toward the far
     * side, so the bridge runs east from the start. */
    int32_t px = maxx / 3;
    int32_t x0 = px - 150, x1, x, y;
    int rc;

    if (width <= 0)
        width = BE_WOF_BRIDGE_DEFAULT;
    if (x0 < 60)
        x0 = 60;
    x1 = x0 + width - 1;
    if (x1 > maxx - 60)
        x1 = maxx - 60;
    info->center_x = px;
    info->ground_y = yb;
    info->tier1_y = yb - 6;
    info->tier2_y = yb - 12;
    info->x0 = x0;
    info->x1 = x1;

    /* Hell houses in the path go whole: furniture touching the band from
     * above the corridor to just under the bridge. */
    for (x = x0 - 2; x <= x1 + 2; x++)
        for (y = yb - BE_WOF_CORRIDOR - 3; y <= yb + 3; y++)
            if (be_frame_important_at(sim, x, y))
                info->cleared += be_clear_obj(sim, x, y, 0);
    for (x = x0; x <= x1; x++) {
        for (y = yb - BE_WOF_CORRIDOR; y <= yb; y++)
            info->cleared += be_clear_obj(sim, x, y, 1);
        be_set_block(sim, x, yb, BE_TL_ASH);
        info->blocks++;
    }
    /* The doll pit: 9 tiles of lava flush with the bridge west of the
     * start, an ash floor under it. */
    info->lava_pit_x0 = px - 12;
    info->lava_pit_x1 = px - 4;
    for (x = info->lava_pit_x0; x <= info->lava_pit_x1; x++) {
        be_set_lava(sim, x, yb);
        be_set_block(sim, x, yb + 1, BE_TL_ASH);
    }
    rc = tr_tick_range_frame(sim, x0 - 1, yb - 1, x1 + 1, yb + 1);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_tick_range_frame(sim, x0 - 1, yb - BE_WOF_CORRIDOR - 1, x1 + 1,
                             yb - BE_WOF_CORRIDOR);
    if (rc != TR_TICK_OK)
        return rc;
    /* Platform tiers over the first stretch of the bridge, torches on it. */
    for (x = px - 2; x <= px + 70 && x <= x1; x++) {
        int32_t row;
        for (row = 0; row < 2; row++) {
            int placed = 0;
            int32_t yy = row ? info->tier2_y : info->tier1_y;
            if (be_active(w, x, yy))
                continue;
            rc = be_place(sim, x, yy, BE_TL_PLATFORM, 0, &placed);
            if (rc != TR_TICK_OK)
                return rc;
            info->platforms += placed;
        }
    }
    for (x = px + 3; x <= x1; x += 10) {
        int placed = 0;
        if (x >= info->lava_pit_x0 - 1 && x <= info->lava_pit_x1 + 1)
            continue;
        rc = be_place(sim, x, yb - 1, BE_TL_TORCH, 0, &placed);
        if (rc != TR_TICK_OK)
            return rc;
        info->torches += placed;
    }
    return TR_TICK_OK;
}

static int be_give(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot, int32_t type,
                   int32_t stack)
{
    tr_tick_item_t it;
    int rc;
    tr_item_construct_new(&it);
    rc = tr_item_set_defaults(sim, &it, type);
    if (rc == TR_TICK_OK)
        rc = tr_item_prefix(sim, &it, 0);
    if (rc != TR_TICK_OK)
        return rc;
    it.stack = stack;
    p->inventory[slot] = it;
    return TR_TICK_OK;
}

static int be_wear(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t k, int32_t type)
{
    tr_tick_item_t it;
    int rc;
    tr_item_construct_new(&it);
    if (type > 0) {
        rc = tr_item_set_defaults(sim, &it, type);
        if (rc != TR_TICK_OK)
            return rc;
        it.stack = 1;
    }
    return tr_player_armor_store(sim, p, k, &it);
}

static int be_loadout(tr_tick_sim_t *sim, int32_t boss_type)
{
    tr_tick_player_t *p = &sim->players[0];
    int wof = boss_type == TR_BOSS_WOF;
    int32_t armor[6];
    int32_t i;
    int rc;

    for (i = 0; i < (int32_t)(sizeof(p->inventory) / sizeof(p->inventory[0])); i++)
        tr_item_construct_new(&p->inventory[i]);
    if (wof) {
        armor[0] = BE_IT_SHADOW_HELMET;
        armor[1] = BE_IT_SHADOW_SCALE;
        armor[2] = BE_IT_SHADOW_GREAVES;
        armor[3] = BE_IT_HERMES;
        armor[4] = BE_IT_CLOUD;
        armor[5] = 0;
    } else {
        armor[0] = BE_IT_GOLD_HELMET;
        armor[1] = BE_IT_GOLD_CHAIN;
        armor[2] = BE_IT_GOLD_GREAVES;
        armor[3] = BE_IT_HERMES;
        armor[4] = BE_IT_CLOUD;
        armor[5] = BE_IT_BAND_REGEN;
    }
    for (i = 0; i < 6; i++) {
        rc = be_wear(sim, p, i, armor[i]);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Clear the rest of the equipment slots (vanity, social). */
    for (i = 6; i < 20; i++) {
        if (p->armor_type[i] != 0) {
            rc = be_wear(sim, p, i, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    rc = be_give(sim, p, BE_SLOT_W0, BE_IT_MINISHARK, 1);
    if (rc == TR_TICK_OK) {
        int32_t w1 = boss_type == TR_BOSS_KING_SLIME ? BE_IT_LIGHTS_BANE
                   : wof ? BE_IT_MOLTEN_FURY : BE_IT_PLAT_BOW;
        rc = be_give(sim, p, BE_SLOT_W1, w1, 1);
    }
    if (rc == TR_TICK_OK)
        rc = be_give(sim, p, BE_SLOT_PLAT, BE_IT_PLATFORM, 99);
    if (rc == TR_TICK_OK)
        rc = be_give(sim, p, BE_SLOT_SUMMON, tr_boss_summon_item(boss_type), 1);
    if (rc == TR_TICK_OK)
        rc = be_give(sim, p, BE_SLOT_POTION, wof ? BE_IT_HEAL : BE_IT_LESSER_HEAL, 10);
    if (rc == TR_TICK_OK)
        rc = be_give(sim, p, BE_SLOT_HOOK, BE_IT_HOOK, 1);
    if (rc == TR_TICK_OK) {
        int32_t a0 = boss_type == TR_BOSS_KING_SLIME ? BE_IT_MUSKET_BALL : BE_IT_METEOR_SHOT;
        rc = be_give(sim, p, BE_SLOT_AMMO0, a0, 999);
    }
    if (rc == TR_TICK_OK) {
        int32_t a1 = boss_type == TR_BOSS_KING_SLIME ? BE_IT_FLAMING_ARROW
                   : wof ? BE_IT_HELLFIRE_ARROW : BE_IT_FROSTBURN_ARROW;
        rc = be_give(sim, p, BE_SLOT_AMMO1, a1, 999);
    }
    if (rc != TR_TICK_OK)
        return rc;

    p->consumed_life_crystals = wof ? 15 : 5;
    p->stat_life_max = 100 + 20 * p->consumed_life_crystals;
    p->stat_life_max2 = p->stat_life_max;
    p->stat_life = p->stat_life_max;
    p->selected_item = 0;
    p->potion_delay = 0;
    for (i = 0; i < (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0])); i++) {
        p->buff_type[i] = 0;
        p->buff_time[i] = 0;
    }
    return TR_TICK_OK;
}

int tr_boss_prepare_scenario(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                             int32_t boss_type, int32_t bridge_width,
                             tr_boss_arena_t *info)
{
    tr_tick_player_t *p;
    int32_t i, n;
    int rc;

    if (!sim || !ck || !info || sim->ck != ck)
        return TR_TICK_ERR_ARG;
    if (sim->player_count < 1 || !sim->players[0].active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "boss scenario: no local player");
    memset(info, 0, sizeof(*info));
    info->lava_pit_x0 = info->lava_pit_x1 = -1;
    info->guide_slot = -1;

    /* The template's stray hostiles and critters (base-v2's Blue Slime). */
    n = be_npc_n(sim);
    for (i = 0; i < n; i++) {
        tr_tick_npc_t *q = &sim->npcs[i];
        if (q->active && !q->town_npc) {
            q->active = 0;
            info->npcs_removed++;
        }
    }

    if (boss_type == TR_BOSS_WOF)
        rc = be_wof_bridge(sim, bridge_width, info);
    else if (boss_type == TR_BOSS_QUEEN_BEE) {
        int32_t jx = be_find_jungle(sim);
        if (jx < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "boss scenario: no surface jungle for queen_bee");
        rc = be_surface_arena(sim, jx, info);
    } else
        rc = be_surface_arena(sim, sim->world.spawn_tile_x, info);
    if (rc != TR_TICK_OK)
        return rc;

    rc = be_loadout(sim, boss_type);
    if (rc != TR_TICK_OK)
        return rc;

    /* Time of day: midday for King Slime / Queen Bee / the Wall, early
     * night (torch light) for the Eye. No events. */
    sim->world.day_time = boss_type == TR_BOSS_EOC ? 0 : 1;
    sim->world.time = boss_type == TR_BOSS_EOC ? 600.0 : 13500.0;
    sim->world.blood_moon = 0;
    sim->world.eclipse = 0;
    sim->world.pumpkin_moon = 0;
    sim->world.snow_moon = 0;
    sim->world.slime_rain = 0;
    sim->world.invasion_type = 0;

    p = &sim->players[0];
    if (boss_type == TR_BOSS_WOF) {
        int32_t slot = -1;
        int32_t gx = sim->world.spawn_tile_x, gy = sim->world.spawn_tile_y;
        /* The Guide (WorldGen.cs 12088 Guide pass: NewNPC at spawn, home at
         * spawn, homeless). */
        rc = tr_npc_new(sim, gx * 16, gy * 16, BE_NPC_GUIDE, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                        &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
            sim->npcs[slot].home_tile_x = gx;
            sim->npcs[slot].home_tile_y = gy;
            sim->npcs[slot].homeless = 1;
            sim->npcs[slot].direction = 1;
        }
        info->guide_slot = slot;
        p->position.x = (float)(info->center_x * 16 + 8) - (float)p->width * 0.5f;
        p->position.y = (float)(info->ground_y * 16) - (float)p->height;
    } else if (info->center_x != sim->world.spawn_tile_x) {
        /* Away from spawn (the jungle arena): stand on the arena ground. */
        p->position.x = (float)(info->center_x * 16 + 8) - (float)p->width * 0.5f;
        p->position.y = (float)(be_ground_y(sim, info->center_x) * 16) - (float)p->height;
    } else {
        rc = tr_player_place_at_world_spawn(sim, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->old_position = p->position;
    p->velocity.x = 0.0f;
    p->velocity.y = 0.0f;
    p->fall_start = (int32_t)(p->position.y / 16.0f);
    p->fall_start2 = p->fall_start;
    return TR_TICK_OK;
}

/* ---- episode ------------------------------------------------------------- */

static void be_snapshot(const tr_tick_sim_t *sim, tr_boss_state_t *st)
{
    int32_t i, n = be_npc_n(sim), np = be_proj_n(sim);
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *q = &sim->npcs[i];
        st->npc_live[i] = q->active ? 1u : 0u;
        st->npc_life[i] = q->life;
        st->npc_type[i] = q->type;
        st->npc_boss[i] = (q->boss || tr_boss_is_part(st->boss_type, q->type)) ? 1u : 0u;
    }
    for (i = 0; i < np; i++)
        st->proj_live[i] = sim->projectiles[i].active ? 1u : 0u;
}

int tr_boss_spawn(tr_tick_sim_t *sim, tr_boss_state_t *st)
{
    tr_tick_player_t *p = &sim->players[0];
    int rc;
    int32_t i, n;

    if (st->boss_type == TR_BOSS_WOF) {
        /* NPC.SpawnWOF at the player (the doll's lava contact point). */
        rc = tr_npc_spawn_wof(sim, p->position.x, p->position.y + (float)p->height);
    } else {
        rc = tr_npc_spawn_on_player(sim, 0, st->boss_type);
    }
    if (rc != TR_TICK_OK)
        return rc;
    if (st->hp_pct > 0 && st->hp_pct < 100) {
        n = be_npc_n(sim);
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *q = &sim->npcs[i];
            if (q->active && tr_boss_is_part(st->boss_type, q->type)
                && (q->real_life < 0 || q->real_life == i)) {
                int32_t l = (int32_t)((int64_t)q->life_max * st->hp_pct / 100);
                q->life = l > 0 ? l : 1;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_boss_setup_ex(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                     tr_boss_state_t *st, int32_t boss_npc_type,
                     int32_t hp_pct, int32_t max_ticks, uint32_t flags)
{
    int32_t pi, fi;
    int rc;

    if (!sim || !ck || !st)
        return TR_TICK_ERR_ARG;
    if (tr_boss_summon_item(boss_npc_type) == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "boss_env: unsupported boss %d",
                                (int)boss_npc_type);
    if (hp_pct <= 0)
        hp_pct = 100;
    if ((flags & TR_BOSS_F_EVAL) && hp_pct != 100)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "boss_env: eval_mode requires hp_pct 100 (got %d)",
                                (int)hp_pct);
    if (hp_pct > 100)
        hp_pct = 100;

    /* tick_env pin_identity / prog_env setup. */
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
    /* Boss arena: real terrain (no tick_env fence or critter despawn),
     * frozen random tile updates, no natural spawns (NPC.NewNPC from the
     * boss AIs is untouched), the quick-key path for QuickHeal. */
    sim->arena_despawn_critters = 0;
    sim->arena_liquid_off = 0;
    sim->tile_updates_frozen = 1;
    sim->arena_no_spawns = 1;
    sim->film_quick_keys = 1;

    if (!(flags & TR_BOSS_F_NO_CLIENT)) {
        rc = tr_client_frame_start(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }

    memset(st, 0, sizeof(*st));
    st->boss_type = boss_npc_type;
    st->flags = (int32_t)flags;
    st->hp_pct = hp_pct;
    st->max_ticks = max_ticks > 0 ? max_ticks : 1;
    st->downed_before = (uint8_t)tr_boss_downed(sim, boss_npc_type);
    if (!(flags & TR_BOSS_F_NO_SPAWN)) {
        rc = tr_boss_spawn(sim, st);
        if (rc != TR_TICK_OK)
            return rc;
    }
    st->prev_life = sim->players[0].stat_life;
    st->prev_potions = be_count_potions(&sim->players[0]);
    st->boss_life_prev = tr_boss_life(sim, boss_npc_type, &st->boss_life_max, NULL);
    if (st->boss_life_max > 0)
        st->boss_seen = 1;
    be_snapshot(sim, st);
    return TR_TICK_OK;
}

int tr_boss_setup(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                  tr_boss_state_t *st, int32_t boss_npc_type,
                  int32_t hp_pct, int32_t max_ticks)
{
    return tr_boss_setup_ex(sim, ck, st, boss_npc_type, hp_pct, max_ticks, 0u);
}

void tr_boss_build_action(const tr_tick_sim_t *sim, const int32_t act[TR_BOSS_ACT],
                          tr_tick_action_t *ta)
{
    const tr_tick_player_t *p = &sim->players[0];
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    int32_t aim = act[3];
    int32_t slot = act[4];
    double ang;

    if (aim < 0)
        aim = 0;
    if (aim >= TR_BOSS_AIM_DIRS)
        aim = TR_BOSS_AIM_DIRS - 1;
    if (slot < 0)
        slot = 0;
    if (slot >= TR_BOSS_HOTBAR)
        slot = TR_BOSS_HOTBAR - 1;
    ang = (double)aim * (3.14159265358979323846 / 8.0);

    tr_tick_action_idle(ta);
    ta->left = (uint8_t)(act[0] == TR_BOSS_MOVE_LEFT);
    ta->right = (uint8_t)(act[0] == TR_BOSS_MOVE_RIGHT);
    ta->jump = (uint8_t)(act[1] == TR_BOSS_VERT_JUMP);
    ta->down = (uint8_t)(act[1] == TR_BOSS_VERT_DOWN);
    if (act[2] == TR_BOSS_USE_LEFT) {
        ta->use = 1;
        ta->mouse_left = 1;
    }
    /* The cursor 10 tiles from the player centre (world coordinates; the
     * client frame makes them screen-relative). */
    ta->mouse_x = (int32_t)(cx + (float)cos(ang) * 160.0f);
    ta->mouse_y = (int32_t)(cy + (float)sin(ang) * 160.0f);
    /* Hotbar keys do nothing mid-swing (Player.cs hotbar block runs only
     * while itemAnimation == 0). */
    ta->selected_item = p->item_animation == 0 ? slot : p->selected_item;
    ta->quickheal = (uint8_t)(act[5] == TR_BOSS_UTIL_QUICKHEAL);
    ta->grapple = (uint8_t)(act[5] == TR_BOSS_UTIL_QUICKGRAPPLE);
}

int tr_boss_step(tr_tick_sim_t *sim, tr_boss_state_t *st, const int32_t act[TR_BOSS_ACT])
{
    tr_tick_action_t ta;
    int rc;
    int k;

    if (!sim || !st || !act)
        return TR_TICK_ERR_ARG;
    tr_boss_build_action(sim, act, &ta);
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
    for (k = 0; k < TR_BOSS_ACT; k++)
        st->prev_act[k] = act[k];
    return rc;
}

/* ---- observations -------------------------------------------------------- */

static float be_encode_tile(const tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    if (!be_in(w, x, y))
        return 1.0f;
    id = tr_tile_id(w, x, y);
    if (w->state[id].bits & TR_STATE_ACTIVE) {
        uint16_t t = w->tile_type[id];
        if (t < 699 && sim->world.tile_solid[t] && !(w->state[id].bits & TR_STATE_ACTUATED))
            return sim->world.tile_solid_top[t] ? 0.20f : 1.0f;
    }
    if (w->liquid && w->liquid[id].amount > 0)
        return (w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == 1 ? -0.80f : -0.40f;
    return 0.0f;
}

static int32_t be_hook_slot(const tr_tick_sim_t *sim)
{
    int32_t i, n = be_proj_n(sim);
    for (i = 0; i < n; i++) {
        const tr_tick_projectile_t *q = &sim->projectiles[i];
        if (q->active && q->owner == 0 && q->type >= 0 && q->type < 1022
            && sim->world.proj_hook[q->type])
            return i;
    }
    return -1;
}

static int be_extra_jump_ready(const tr_tick_player_t *p)
{
    int k;
    for (k = 0; k < 10; k++)
        if (p->extra_jumps[k].enabled && p->extra_jumps[k].available
            && !p->extra_jumps[k].disabled)
            return 1;
    return 0;
}

void tr_boss_observe_actor(const tr_tick_sim_t *sim, const tr_boss_state_t *st,
                           float obs[TR_BOSS_OBS])
{
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    int32_t tx = (int32_t)(cx / 16.0f), ty = (int32_t)(cy / 16.0f);
    int32_t boss_type = st ? st->boss_type : 0;
    int32_t main = boss_type ? tr_boss_main_slot(sim, boss_type) : -1;
    int o = 0;
    int32_t i, j, k, n = be_npc_n(sim), np = be_proj_n(sim);
    float best_d[TR_BOSS_NPCS];
    int32_t best_i[TR_BOSS_NPCS];
    int visible_minions = 0;

    /* [0..314] 15x21 tile grid, row-major. */
    for (j = 0; j < TR_BOSS_GRID_H; j++)
        for (i = 0; i < TR_BOSS_GRID_W; i++)
            obs[o++] = be_encode_tile(sim, w, tx - TR_BOSS_GRID_W / 2 + i,
                                      ty - TR_BOSS_GRID_H / 2 + j);

    /* [315..329] player state. */
    {
        int32_t hs = be_hook_slot(sim);
        double day_len = sim->world.day_time ? 54000.0 : 32400.0;
        obs[o++] = be_clampf(p->velocity.x / 12.0f, -2.0f, 2.0f);
        obs[o++] = be_clampf(p->velocity.y / 16.0f, -2.0f, 2.0f);
        obs[o++] = p->stat_life_max2 > 0 ? (float)p->stat_life / (float)p->stat_life_max2 : 0.0f;
        obs[o++] = p->velocity.y == 0.0f ? 1.0f : 0.0f;
        obs[o++] = be_extra_jump_ready(p) ? 1.0f : 0.0f;
        obs[o++] = p->immune ? 1.0f : 0.0f;
        obs[o++] = be_clampf((float)p->potion_delay / 3600.0f, 0.0f, 1.0f);
        obs[o++] = be_clampf((float)p->item_animation / 30.0f, 0.0f, 1.0f);
        obs[o++] = (float)p->direction;
        obs[o++] = be_clampf((float)p->selected_item / 3.0f, 0.0f, 3.0f);
        obs[o++] = p->grap_count > 0 ? 1.0f : 0.0f;
        if (hs >= 0) {
            const tr_tick_projectile_t *q = &sim->projectiles[hs];
            obs[o++] = be_clampf((q->position.x + (float)q->width * 0.5f - cx) / 400.0f, -2.0f, 2.0f);
            obs[o++] = be_clampf((q->position.y + (float)q->height * 0.5f - cy) / 400.0f, -2.0f, 2.0f);
        } else {
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
        }
        obs[o++] = be_clampf(((cy / 16.0f) - (float)sim->world.world_surface) / 100.0f, -2.0f, 10.0f);
        obs[o++] = (float)(sim->world.time / day_len);
    }

    /* [330..377] 8 NPCs within 1000 px; the main boss part always slot 0. */
    for (k = 0; k < TR_BOSS_NPCS; k++) {
        best_d[k] = 1e9f;
        best_i[k] = -1;
    }
    k = 0;
    if (main >= 0) {
        const tr_tick_npc_t *q = &sim->npcs[main];
        float dx = q->position.x + (float)q->width * 0.5f - cx;
        float dy = q->position.y + (float)q->height * 0.5f - cy;
        if (sqrtf(dx * dx + dy * dy) < 1000.0f) {
            best_i[0] = main;
            best_d[0] = -1.0f;
        }
    }
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *q = &sim->npcs[i];
        float dx, dy, d;
        int m, start = best_i[0] == main && main >= 0 ? 1 : 0;
        if (!q->active || i == main || q->town_npc || q->friendly)
            continue;
        dx = q->position.x + (float)q->width * 0.5f - cx;
        dy = q->position.y + (float)q->height * 0.5f - cy;
        d = sqrtf(dx * dx + dy * dy);
        if (d >= 1000.0f)
            continue;
        if (!tr_boss_is_part(boss_type, q->type))
            visible_minions++;
        for (k = start; k < TR_BOSS_NPCS; k++) {
            if (d < best_d[k]) {
                for (m = TR_BOSS_NPCS - 1; m > k; m--) {
                    best_d[m] = best_d[m - 1];
                    best_i[m] = best_i[m - 1];
                }
                best_d[k] = d;
                best_i[k] = i;
                break;
            }
        }
    }
    for (k = 0; k < TR_BOSS_NPCS; k++) {
        if (best_i[k] >= 0) {
            const tr_tick_npc_t *q = &sim->npcs[best_i[k]];
            int32_t life = q->life, lmax = q->life_max;
            if (q->real_life >= 0 && q->real_life < n && sim->npcs[q->real_life].active) {
                life = sim->npcs[q->real_life].life;
                lmax = sim->npcs[q->real_life].life_max;
            }
            obs[o++] = (q->position.x + (float)q->width * 0.5f - cx) / 1000.0f;
            obs[o++] = (q->position.y + (float)q->height * 0.5f - cy) / 1000.0f;
            obs[o++] = be_clampf(q->velocity.x / 16.0f, -2.0f, 2.0f);
            obs[o++] = be_clampf(q->velocity.y / 16.0f, -2.0f, 2.0f);
            obs[o++] = lmax > 0 ? be_clampf((float)life / (float)lmax, 0.0f, 1.0f) : 0.0f;
            obs[o++] = (q->boss || tr_boss_is_part(boss_type, q->type)) ? 1.0f : 0.0f;
        } else {
            for (j = 0; j < TR_BOSS_NPC_FEAT; j++)
                obs[o++] = 0.0f;
        }
    }

    /* [378..401] 6 nearest hostile projectiles within 800 px. */
    {
        float pd[TR_BOSS_PROJS];
        int32_t pidx[TR_BOSS_PROJS];
        for (k = 0; k < TR_BOSS_PROJS; k++) {
            pd[k] = 1e9f;
            pidx[k] = -1;
        }
        for (i = 0; i < np; i++) {
            const tr_tick_projectile_t *q = &sim->projectiles[i];
            float dx, dy, d;
            int m;
            if (!q->active || !q->hostile)
                continue;
            dx = q->position.x + (float)q->width * 0.5f - cx;
            dy = q->position.y + (float)q->height * 0.5f - cy;
            d = sqrtf(dx * dx + dy * dy);
            if (d >= 800.0f)
                continue;
            for (k = 0; k < TR_BOSS_PROJS; k++) {
                if (d < pd[k]) {
                    for (m = TR_BOSS_PROJS - 1; m > k; m--) {
                        pd[m] = pd[m - 1];
                        pidx[m] = pidx[m - 1];
                    }
                    pd[k] = d;
                    pidx[k] = i;
                    break;
                }
            }
        }
        for (k = 0; k < TR_BOSS_PROJS; k++) {
            if (pidx[k] >= 0) {
                const tr_tick_projectile_t *q = &sim->projectiles[pidx[k]];
                obs[o++] = (q->position.x + (float)q->width * 0.5f - cx) / 800.0f;
                obs[o++] = (q->position.y + (float)q->height * 0.5f - cy) / 800.0f;
                obs[o++] = be_clampf(q->velocity.x / 16.0f, -2.0f, 2.0f);
                obs[o++] = be_clampf(q->velocity.y / 16.0f, -2.0f, 2.0f);
            } else {
                obs[o++] = 0.0f;
                obs[o++] = 0.0f;
                obs[o++] = 0.0f;
                obs[o++] = 0.0f;
            }
        }
    }

    /* [402..414] boss bar / visual cues, consumables, previous action. */
    {
        const tr_tick_item_t *held = &p->inventory[p->selected_item >= 0 && p->selected_item < BE_INV
                                                   ? p->selected_item : 0];
        int ammo = be_count_ammo(p, held->use_ammo);
        int visible = best_i[0] >= 0 && best_i[0] == main;
        const tr_tick_npc_t *b = main >= 0 ? &sim->npcs[main] : NULL;
        obs[o++] = main >= 0 ? 1.0f : 0.0f; /* boss bar on screen */
        obs[o++] = visible ? be_clampf((float)b->frame.y / 1000.0f, 0.0f, 4.0f) : 0.0f;
        obs[o++] = visible ? be_clampf(b->scale, 0.0f, 3.0f) : 0.0f;
        obs[o++] = visible ? sinf(b->rotation) : 0.0f;
        obs[o++] = visible ? cosf(b->rotation) : 0.0f;
        obs[o++] = be_clampf((float)be_count_potions(p) / 10.0f, 0.0f, 2.0f);
        obs[o++] = ammo < 0 ? 1.0f : be_clampf((float)ammo / 999.0f, 0.0f, 1.0f);
        obs[o++] = be_clampf((float)visible_minions / 10.0f, 0.0f, 2.0f);
        if (st) {
            obs[o++] = (float)st->prev_act[0] / 2.0f;
            obs[o++] = (float)st->prev_act[1] / 2.0f;
            obs[o++] = (float)st->prev_act[2];
            obs[o++] = (float)st->prev_act[3] / 15.0f;
            obs[o++] = (float)st->prev_act[5] / 2.0f;
        } else {
            for (k = 0; k < 5; k++)
                obs[o++] = 0.0f;
        }
    }
}

void tr_boss_observe_critic(const tr_tick_sim_t *sim, const tr_boss_state_t *st,
                            float c[TR_BOSS_CRITIC_OBS])
{
    const tr_tick_player_t *p = &sim->players[0];
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    int32_t main = tr_boss_main_slot(sim, st->boss_type);
    int32_t lmax = 0, parts = 0, life, i, n = be_npc_n(sim), minions = 0;
    int o = 0;
    double day_len = sim->world.day_time ? 54000.0 : 32400.0;

    life = tr_boss_life(sim, st->boss_type, &lmax, &parts);
    for (i = 0; i < n; i++)
        if (be_is_hostile(&sim->npcs[i]) && !tr_boss_is_part(st->boss_type, sim->npcs[i].type))
            minions++;
    memset(c, 0, sizeof(float) * TR_BOSS_CRITIC_OBS);
    if (main >= 0) {
        const tr_tick_npc_t *b = &sim->npcs[main];
        int32_t k;
        c[o++] = b->life_max > 0 ? (float)b->life / (float)b->life_max : 0.0f;
        c[o++] = st->boss_life_max > 0 ? (float)life / (float)st->boss_life_max : 0.0f;
        for (k = 0; k < 4; k++)
            c[o++] = be_soft(b->ai[k], 10.0f);
        for (k = 0; k < 2; k++)
            c[o++] = be_soft(b->local_ai[k], 10.0f);
        c[o++] = be_clampf((b->position.x + (float)b->width * 0.5f - cx) / 2000.0f, -4.0f, 4.0f);
        c[o++] = be_clampf((b->position.y + (float)b->height * 0.5f - cy) / 2000.0f, -4.0f, 4.0f);
        c[o++] = be_clampf(b->velocity.x / 16.0f, -2.0f, 2.0f);
        c[o++] = be_clampf(b->velocity.y / 16.0f, -2.0f, 2.0f);
        c[o++] = be_clampf((float)b->time_left / 750.0f, 0.0f, 4.0f);
        c[o++] = b->target == 0 ? 1.0f : 0.0f;
        c[o++] = (float)b->damage / 100.0f;
        c[o++] = (float)b->defense / 50.0f;
    } else {
        o = 16;
    }
    c[o++] = 1.0f * (main >= 0);
    c[o++] = be_clampf((float)parts / 50.0f, 0.0f, 2.0f);
    c[o++] = be_clampf((float)minions / 20.0f, 0.0f, 2.0f);
    c[o++] = (float)p->stat_life / 400.0f;
    c[o++] = (float)tr_player_stat_defense(sim, p) / 50.0f;
    c[o++] = be_clampf((float)p->life_regen / 20.0f, -2.0f, 2.0f);
    c[o++] = (float)((day_len - sim->world.time) / day_len);
    c[o++] = sim->world.day_time ? 1.0f : 0.0f;
    c[o++] = (float)st->ticks / (float)(st->max_ticks > 0 ? st->max_ticks : 1);
    c[o++] = st->boss_life_max > 0 ? (float)st->dmg_dealt / (float)st->boss_life_max : 0.0f;
    c[o++] = be_clampf((float)st->dmg_taken / 400.0f, 0.0f, 4.0f);
    c[o++] = be_clampf((cx / 16.0f - (float)sim->world.spawn_tile_x) / 100.0f, -10.0f, 10.0f);
    c[o++] = be_clampf(((cy / 16.0f) - (float)sim->world.world_surface) / 100.0f, -2.0f, 10.0f);
    c[o++] = (float)p->potion_delay / 3600.0f;
    c[o++] = (float)st->hp_pct / 100.0f;
    c[o++] = (float)st->minion_kills / 20.0f;
    (void)o;
}

/* ---- reward -------------------------------------------------------------- */

float tr_boss_reward(const tr_tick_sim_t *sim, tr_boss_state_t *st)
{
    const tr_tick_player_t *p = &sim->players[0];
    float r = 0.0f;
    int32_t lmax = 0, parts = 0, life, i, n = be_npc_n(sim), np = be_proj_n(sim);
    int potions;

    life = tr_boss_life(sim, st->boss_type, &lmax, &parts);
    if (parts > 0 && !st->boss_seen) {
        st->boss_seen = 1;
        st->boss_life_max = lmax;
        st->boss_life_prev = life;
    }
    /* EoW splits create new heads with their own life: count only HP
     * removed (life drops), never the split's re-distribution upward. */
    if (st->boss_seen) {
        int32_t dealt = 0;
        for (i = 0; i < n; i++) {
            const tr_tick_npc_t *q = &sim->npcs[i];
            if (!st->npc_live[i] || !st->npc_boss[i])
                continue;
            if (q->real_life >= 0 && q->real_life != i)
                continue;
            if (q->active && q->type == st->npc_type[i] && q->life < st->npc_life[i])
                dealt += st->npc_life[i] - (q->life > 0 ? q->life : 0);
            else if (!q->active && q->life <= 0 && st->npc_life[i] > 0)
                dealt += st->npc_life[i];
        }
        st->dmg_dealt += dealt;
        r += TR_BOSS_R_DMG * (float)dealt;
        st->boss_life_prev = life;
    }
    /* Minion kills (hostile non-boss NPCs that died, despawns excluded). */
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *q = &sim->npcs[i];
        if (st->npc_live[i] && !st->npc_boss[i] && !q->active && q->life <= 0
            && st->npc_life[i] > 0 && !q->town_npc && !q->friendly && q->catch_item == 0) {
            st->minion_kills++;
            r += TR_BOSS_R_MINION;
        }
    }
    /* Damage taken. */
    if (p->stat_life < st->prev_life) {
        int32_t lost = st->prev_life - p->stat_life;
        st->dmg_taken += lost;
        r -= TR_BOSS_R_HURT * (float)lost;
    }
    st->prev_life = p->stat_life;
    potions = be_count_potions(p);
    if (potions < st->prev_potions)
        st->heals += st->prev_potions - potions;
    st->prev_potions = potions;
    for (i = 0; i < np; i++) {
        const tr_tick_projectile_t *q = &sim->projectiles[i];
        if (q->active && !st->proj_live[i] && q->owner == 0 && q->type >= 0 && q->type < 1022
            && sim->world.proj_hook[q->type])
            st->grapples++;
    }

    if (st->outcome == TR_BOSS_RUNNING) {
        if (p->dead || p->stat_life <= 0) {
            st->outcome = TR_BOSS_OUT_DEATH;
            r -= TR_BOSS_R_FAIL;
        } else if (st->boss_seen && parts == 0) {
            int killed = tr_boss_downed(sim, st->boss_type) && !st->downed_before;
            if (!killed) {
                /* Downed flag already set before the fight: a kill is the
                 * last part dying with life <= 0. */
                for (i = 0; i < n; i++)
                    if (st->npc_live[i] && st->npc_boss[i] && !sim->npcs[i].active
                        && sim->npcs[i].life <= 0)
                        killed = 1;
            }
            if (killed) {
                float hr = p->stat_life_max2 > 0
                    ? (float)p->stat_life / (float)p->stat_life_max2 : 0.0f;
                st->outcome = TR_BOSS_OUT_KILL;
                r += TR_BOSS_R_KILL + TR_BOSS_R_KILL_HP * hr;
            } else {
                st->outcome = TR_BOSS_OUT_DESPAWN;
                r -= TR_BOSS_R_FAIL;
            }
        } else if (st->ticks >= st->max_ticks) {
            /* Surviving the clock without the kill is a failure too:
             * otherwise kiting away for the whole horizon out-scores a
             * fight that trades HP for damage. */
            st->outcome = TR_BOSS_OUT_TIMEOUT;
            r -= TR_BOSS_R_FAIL;
        }
    }
    be_snapshot(sim, st);
    return r;
}
