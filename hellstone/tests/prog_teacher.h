/*
 * prog_teacher.h: the legal scripted progression teacher shared by
 * test_prog_actions and prog_record. It reads only the actor observation
 * (tile codes, hotbar, material totals, craftable mask, NPC and item
 * features) plus the player's own position, milestone bits and tick count,
 * and emits prog_env actions: no teleports, no item injection, no world
 * edits. Every placement and dig uses the feet-anchored aim table
 * (tr_prog_aim_offset), so no jump-place timing is needed.
 *
 * Plan: chop 48+ wood in daylight -> craft and place a surface Work Bench,
 * craft a sword (a bow and a Wood Helmet only while 18 wood stay kept for
 * an underground Work Bench, Furnace and torches) -> staircase-dig down for
 * stone and ore, steering toward the nearest visible ore (Iron/Lead first
 * until the Anvil exists), killing hostiles for gel -> underground mini-base
 * in a flat tunnel as soon as 20 stone and a few ore are in hand: Work
 * Bench, torches, Furnace, bars -> pack it up, dig down and out for
 * Iron/Lead -> second base once 5 Iron/Lead bars are in reach (bars +
 * ore / 3) or 15 ore: bars, Anvil, metal pickaxe, armor.
 */
#ifndef HELLSTONE_TESTS_PROG_TEACHER_H
#define HELLSTONE_TESTS_PROG_TEACHER_H

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/prog_env.h"

enum {
    PT_OBS_PSTATE = TR_PROG_OBS_PSTATE,
    PT_OBS_NPC = TR_PROG_OBS_NPC,
    PT_OBS_ITEM = TR_PROG_OBS_ITEM,
    PT_OBS_HOTBAR = TR_PROG_OBS_HOTBAR,
    PT_OBS_MAT = TR_PROG_OBS_MAT,
    PT_OBS_CRAFT = TR_PROG_OBS_CRAFT,
    PT_OBS_MEM = TR_PROG_OBS_MEM,
    PT_OBS_CRAFT_EXT = TR_PROG_OBS_CRAFT_EXT,
    PT_OBS_IRON = TR_PROG_OBS_IRON /* iron ore, iron bars, memory (dx, dy, valid) */
};

enum {
    PT_CHOP = 0,
    PT_SURFACE = 1,
    PT_DIG = 2,
    PT_BASE = 3,
    PT_PACK = 4
};

/* Hotbar categories (prog_env.c pg_hotbar_category). */
#define PT_CAT_WEAPON 0.1f
#define PT_CAT_PICK 0.2f
#define PT_CAT_AXE 0.3f
#define PT_CAT_BENCH 0.8f
#define PT_CAT_FURNACE 0.9f
#define PT_CAT_ANVIL 0.95f

/* Dropped-item categories (pg_item_drop_category). */
#define PT_DROP_WOOD 0.2f
#define PT_DROP_ORE 0.4f
#define PT_DROP_GEL 0.8f

typedef struct {
    uint32_t milestones;
    float cx;          /* player center, pixels */
    float cy;
    int32_t ticks;
    int32_t max_ticks;
    int32_t stall_ticks; /* env stall horizon in ticks, 0 = off */
} pt_view_t;

typedef struct {
    int mode;
    int dir;           /* +1 right, -1 left */
    int32_t step;
    int stuck;         /* consecutive steps without x progress */
    float last_cx;
    int chop_steps;
    int idle_steps;    /* steps in the current mode with nothing to do */
    int place_fail;    /* placement attempts without a station appearing */
    int place_aim_rot;
    int base_done;
    int base_steps;
    int flip_cooldown;
    int fetch_steps;
    int wood_target;
    int flips_recent;
    int commit;
    int shaft_block;
    int base_visits;   /* mini-bases built so far */
    int place_total;
    int pack_steps;
    /* Stall clock: tick of the last new milestone bit. */
    uint32_t last_ms;
    int32_t ms_tick;
    /* Weapon rotation: a target that takes no damage switches weapons. */
    int weapon_skip;
    int fight_steps;
    float fight_life;
    /* Dig-loop escape: steps spent inside one small box. */
    float box_x;
    float box_y;
    int box_steps;
    int escape;
    /* Remembered special tile (chest / life crystal / altar) being mined. */
    int32_t sp_x;
    int32_t sp_y;
    int sp_steps;
    int sp_swing;      /* swings at the special tile while in reach */
    int n_black;
    int32_t black_x[8];
    int32_t black_y[8];
} pt_teacher_t;

static inline void pt_reset(pt_teacher_t *tc, int dir, int wood_target)
{
    memset(tc, 0, sizeof(*tc));
    tc->mode = PT_CHOP;
    tc->dir = dir >= 0 ? 1 : -1;
    tc->last_cx = -1.0f;
    tc->wood_target = wood_target >= 48 ? wood_target : 48;
    tc->sp_x = -1;
}

/* Time pressure in [0, 1+]: the larger of the episode fraction used and the
 * stall-window fraction used since the last new milestone. */
static inline float pt_pressure(const pt_teacher_t *tc, const pt_view_t *v)
{
    float frac = v->max_ticks > 0 ? (float)v->ticks / (float)v->max_ticks : 0.0f;
    if (v->stall_ticks > 0) {
        float s = (float)(v->ticks - tc->ms_tick) / (float)v->stall_ticks;
        if (s > frac)
            frac = s;
    }
    return frac;
}

static inline int pt_feq(float a, float b) { return fabsf(a - b) < 0.02f; }

/* Tile code at a feet-anchored offset (dx, dy) from (px, floor_y). */
static inline float pt_tile(const float *obs, const pt_view_t *v, int dx, int dy)
{
    int32_t ty = (int32_t)floorf(v->cy / 16.0f);
    int32_t fy = (int32_t)floorf((v->cy + 21.0f) / 16.0f);
    int gx = TR_PROG_GRID_W / 2 + dx;
    int gy = TR_PROG_GRID_H / 2 + (fy - ty) + dy;
    if (gx < 0 || gx >= TR_PROG_GRID_W || gy < 0 || gy >= TR_PROG_GRID_H)
        return TR_PROG_TILE_SOLID;
    return obs[gy * TR_PROG_GRID_W + gx];
}

static inline int pt_is_air(float c)
{
    return pt_feq(c, TR_PROG_TILE_AIR) || pt_feq(c, TR_PROG_TILE_FOLIAGE);
}

static inline int pt_is_empty(float c) { return pt_feq(c, TR_PROG_TILE_AIR); }

static inline int pt_is_liquid(float c) { return c < -0.1f; }

/* Any metal ore tile: the 0.65 class or Iron/Lead (0.70). */
static inline int pt_is_ore(float c)
{
    return pt_feq(c, TR_PROG_TILE_ORE) || pt_feq(c, TR_PROG_TILE_IRON_ORE);
}

/* Solid ground a station can stand on. */
static inline int pt_is_floor(float c)
{
    return pt_feq(c, TR_PROG_TILE_SOFT) || pt_feq(c, TR_PROG_TILE_STONE)
        || pt_is_ore(c) || pt_feq(c, TR_PROG_TILE_SOLID);
}

/* Blocks a pickaxe should clear (never stations, chests, trees). */
static inline int pt_is_diggable(float c)
{
    return pt_feq(c, TR_PROG_TILE_SOFT) || pt_feq(c, TR_PROG_TILE_STONE)
        || pt_is_ore(c) || pt_feq(c, TR_PROG_TILE_SOLID)
        || pt_feq(c, TR_PROG_TILE_PLATFORM);
}

static inline int pt_is_station(float c)
{
    return pt_feq(c, TR_PROG_TILE_BENCH) || pt_feq(c, TR_PROG_TILE_FURNACE)
        || pt_feq(c, TR_PROG_TILE_ANVIL);
}

/* Diggable and not holding up a station (mining it would break the
 * station loose). */
static inline int pt_can_dig(const float *obs, const pt_view_t *v, int dx, int dy)
{
    float above = pt_tile(obs, v, dx, dy - 1);
    /* WorldGen.CanKillTile refuses a tile under a tree, chest or altar. */
    return pt_is_diggable(pt_tile(obs, v, dx, dy)) && !pt_is_station(above)
        && !pt_feq(above, TR_PROG_TILE_TREE) && !pt_feq(above, TR_PROG_TILE_SPECIAL);
}

static inline int pt_hotbar(const float *obs, float cat)
{
    int k;
    for (k = 0; k < TR_PROG_HOTBAR; k++) {
        float c = obs[PT_OBS_HOTBAR + k * TR_PROG_HOTBAR_FEAT];
        float s = obs[PT_OBS_HOTBAR + k * TR_PROG_HOTBAR_FEAT + 1];
        if (s > 0.0f && fabsf(c - cat) < 0.02f)
            return k;
    }
    return -1;
}

/* Material totals are stored as n / (n + scale). */
static inline int pt_mat(const float *obs, int idx)
{
    static const float k_scale[TR_PROG_MAT_TOTALS] = {
        50.0f, 50.0f, 50.0f, 20.0f, 20.0f, 10.0f, 20.0f, 2.0f, 2.0f
    };
    float v = obs[PT_OBS_MAT + idx];
    if (v <= 0.0f)
        return 0;
    if (v >= 0.9999f)
        return 9999;
    return (int)lroundf(k_scale[idx] * v / (1.0f - v));
}

enum { PT_WOOD, PT_STONE, PT_DIRT, PT_GEL, PT_ORE, PT_BARS, PT_TORCH, PT_BENCH, PT_FURNACE };

/* Iron/Lead block counts (obs[453] ore n/(n+15), obs[454] bars n/(n+10)). */
static inline int pt_count(float v, float scale)
{
    if (v <= 0.0f)
        return 0;
    if (v >= 0.9999f)
        return 9999;
    return (int)lroundf(scale * v / (1.0f - v));
}

static inline int pt_iron_ore(const float *obs) { return pt_count(obs[PT_OBS_IRON], 15.0f); }

static inline int pt_iron_bars(const float *obs) { return pt_count(obs[PT_OBS_IRON + 1], 10.0f); }

static inline int pt_craftable(const float *obs, int slot)
{
    if (slot > TR_PROG_CRAFT_BASE)
        return obs[PT_OBS_CRAFT_EXT + slot - TR_PROG_CRAFT_BASE - 1] > 0.5f;
    return obs[PT_OBS_CRAFT + slot - 1] > 0.5f;
}

static inline int pt_grounded(const float *obs) { return obs[PT_OBS_PSTATE + 4] > 0.5f; }

static inline int pt_aim_for(int dx, int dy)
{
    int a;
    int best = 0;
    int best_d = 1 << 30;
    for (a = 0; a < TR_PROG_AIM_COUNT; a++) {
        int32_t ax;
        int32_t ay;
        int d;
        tr_prog_aim_offset(a, &ax, &ay);
        d = (ax - dx) * (ax - dx) + (ay - dy) * (ay - dy);
        if (d < best_d) {
            best_d = d;
            best = a;
        }
    }
    return best;
}

/* Station code within crafting reach (Player.AdjTiles box: 4 columns either
 * side, rows floor_y - 3 .. floor_y + 1). */
static inline int pt_near(const float *obs, const pt_view_t *v, float code)
{
    int dx;
    int dy;
    for (dy = -3; dy <= 1; dy++) {
        for (dx = -4; dx <= 4; dx++) {
            if (pt_feq(pt_tile(obs, v, dx, dy), code))
                return 1;
        }
    }
    return 0;
}

static inline int pt_seen(const float *obs, float code)
{
    int k;
    for (k = 0; k < TR_PROG_GRID_CELLS; k++) {
        if (pt_feq(obs[k], code))
            return 1;
    }
    return 0;
}

/* Find a dy = -1 aim whose footprint (w x h, origin column ox, origin row
 * at the bottom) is empty and rests on solid floor. Returns aim or -1. */
static inline int pt_place_aim(const float *obs, const pt_view_t *v, int w, int h,
                               int ox, int rot)
{
    static const int k_aims[6] = {0, 2, 1, 3, 14, 15};
    int i;
    for (i = 0; i < 6; i++) {
        int a = k_aims[(i + rot) % 6];
        int32_t ax;
        int32_t ay;
        int x;
        int y;
        int ok = 1;
        tr_prog_aim_offset(a, &ax, &ay);
        for (x = ax - ox; x < ax - ox + w && ok; x++) {
            if (!pt_is_floor(pt_tile(obs, v, x, 0)))
                ok = 0;
            for (y = -1; y >= -h && ok; y--) {
                if (!pt_is_empty(pt_tile(obs, v, x, y)))
                    ok = 0;
            }
        }
        if (ok)
            return a;
    }
    return -1;
}

/* Nearest dropped item of a category within (rx, ry) tiles: dx in tiles. */
static inline int pt_drop_dx(const float *obs, float cat, float rx, float ry, int *out_dx)
{
    int k;
    float best = 1e9f;
    int found = 0;
    for (k = 0; k < TR_PROG_ITEMS; k++) {
        const float *it = &obs[PT_OBS_ITEM + k * TR_PROG_ITEM_FEAT];
        float dx = it[0] * 50.0f;
        float dy = it[1] * 50.0f;
        if (it[2] <= 0.0f || fabsf(it[2] - cat) > 0.02f)
            continue;
        if (fabsf(dx) > rx || fabsf(dy) > ry)
            continue;
        if (fabsf(dx) < best) {
            best = fabsf(dx);
            *out_dx = (int)lroundf(dx);
            found = 1;
        }
    }
    return found;
}

/* Walk in direction d, jumping over a 1-2 tile step or when stuck. */
static inline void pt_walk(pt_teacher_t *tc, const float *obs, const pt_view_t *v,
                           int d, int32_t act[TR_PROG_ACT])
{
    act[0] = d > 0 ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
    if (!pt_is_air(pt_tile(obs, v, d, -1)) || !pt_is_air(pt_tile(obs, v, d, -2))
        || tc->stuck > 3)
        act[1] = TR_PROG_VERT_JUMP;
}

/* Mine the first diggable tile among the listed offsets. */
static inline int pt_dig_first(const float *obs, const pt_view_t *v, const int (*offs)[2],
                               int n, int pick, int32_t act[TR_PROG_ACT])
{
    int i;
    for (i = 0; i < n; i++) {
        if (pt_can_dig(obs, v, offs[i][0], offs[i][1])) {
            act[4] = pick;
            act[3] = pt_aim_for(offs[i][0], offs[i][1]);
            act[2] = TR_PROG_USE_LEFT;
            return 1;
        }
    }
    return 0;
}

static inline int pt_liquid_ahead(const float *obs, const pt_view_t *v, int d)
{
    int y;
    for (y = -3; y <= 2; y++) {
        if (pt_is_liquid(pt_tile(obs, v, d, y)) || pt_is_liquid(pt_tile(obs, v, 2 * d, y)))
            return 1;
    }
    return 0;
}

/* Liquid in the two rows under column dx's floor tile: mining that floor
 * would open the pocket. */
static inline int pt_liquid_below(const float *obs, const pt_view_t *v, int dx)
{
    return pt_is_liquid(pt_tile(obs, v, dx, 1)) || pt_is_liquid(pt_tile(obs, v, dx, 2));
}

/* A tile with liquid beside, above or below it: mining it opens the pool
 * (and a large pool overflows the sim's LiquidBuffer, liquid.c). */
static inline int pt_wet(const float *obs, const pt_view_t *v, int dx, int dy)
{
    return pt_is_liquid(pt_tile(obs, v, dx - 1, dy)) || pt_is_liquid(pt_tile(obs, v, dx + 1, dy))
        || pt_is_liquid(pt_tile(obs, v, dx, dy - 1)) || pt_is_liquid(pt_tile(obs, v, dx, dy + 1));
}

/* pt_dig_first over dry tiles only. */
static inline int pt_dig_dry(const float *obs, const pt_view_t *v, const int (*offs)[2], int n,
                             int pick, int32_t act[TR_PROG_ACT])
{
    int i;
    for (i = 0; i < n; i++) {
        if (pt_can_dig(obs, v, offs[i][0], offs[i][1]) && !pt_wet(obs, v, offs[i][0], offs[i][1])) {
            act[4] = pick;
            act[3] = pt_aim_for(offs[i][0], offs[i][1]);
            act[2] = TR_PROG_USE_LEFT;
            return 1;
        }
    }
    return 0;
}

/* One crafting decision, layered on top of any movement. */
static inline int pt_craft_choice(const pt_teacher_t *tc, const float *obs,
                                  const pt_view_t *v)
{
    uint32_t ms = v->milestones;
    int wood = pt_mat(obs, PT_WOOD);
    int have_bench = pt_mat(obs, PT_BENCH) > 0;
    int furnace_done = (ms & TR_PROG_M_CRAFT_FURNACE) != 0;
    /* Wood kept until the Furnace is crafted: the underground Work Bench
     * (10, unless carried), the Furnace (4) and torches / pickaxe (4).
     * Afterwards only the bench (unless carried) and a pickaxe (3). */
    int reserve = furnace_done ? (have_bench ? 0 : 10) + 3 : (have_bench ? 0 : 10) + 4 + 4;

    if (pt_craftable(obs, TR_PROG_CRAFT_METAL_PICK) && !(ms & TR_PROG_M_METAL_PICK))
        return TR_PROG_CRAFT_METAL_PICK;
    if (pt_craftable(obs, TR_PROG_CRAFT_ANVIL) && !(ms & TR_PROG_M_CRAFT_ANVIL))
        return TR_PROG_CRAFT_ANVIL;
    if (pt_craftable(obs, TR_PROG_CRAFT_METAL_BAR) && tc->mode == PT_BASE)
        return TR_PROG_CRAFT_METAL_BAR;
    /* Furnace before torches: a 1-wood torch must not take the Furnace's
     * last 4 wood. Torches restock below 3 whatever the reserve. */
    if (pt_craftable(obs, TR_PROG_CRAFT_FURNACE) && !furnace_done)
        return TR_PROG_CRAFT_FURNACE;
    if (pt_craftable(obs, TR_PROG_CRAFT_TORCH)
        && (pt_mat(obs, PT_TORCH) < 3 || (pt_mat(obs, PT_TORCH) < 9 && wood > reserve)))
        return TR_PROG_CRAFT_TORCH;
    if (pt_craftable(obs, TR_PROG_CRAFT_WOOD_SWORD) && !(ms & TR_PROG_M_CRAFT_SWORD)
        && wood >= 7 + reserve)
        return TR_PROG_CRAFT_WOOD_SWORD;
    if (pt_craftable(obs, TR_PROG_CRAFT_WOOD_BOW) && !(ms & TR_PROG_M_CRAFT_BOW)
        && wood >= 10 + reserve)
        return TR_PROG_CRAFT_WOOD_BOW;
    /* A Wood Helmet (20) once the sword is done, on the surface too, but
     * only while the reserve stays kept (before the Furnace: 20 + 18 = 38
     * wood without a carried bench), so the underground Bench, Furnace and
     * torches never starve; metal pieces from spare bars once the metal
     * pickaxe exists. */
    if (pt_craftable(obs, TR_PROG_CRAFT_ARMOR)
        && ((!(ms & TR_PROG_M_ARMOR_PIECE) && (ms & TR_PROG_M_CRAFT_SWORD)
             && wood >= 20 + reserve)
            || ((ms & TR_PROG_M_METAL_PICK) && tc->mode == PT_BASE)))
        return TR_PROG_CRAFT_ARMOR;
    if (pt_craftable(obs, TR_PROG_CRAFT_SUMMON) && !(ms & TR_PROG_M_BOSS_SUMMON))
        return TR_PROG_CRAFT_SUMMON;
    if (pt_craftable(obs, TR_PROG_CRAFT_WORKBENCH) && !have_bench
        && !pt_near(obs, v, TR_PROG_TILE_BENCH)
        && ((tc->mode == PT_SURFACE && !(ms & TR_PROG_M_PLACE_BENCH))
            || tc->mode == PT_BASE))
        return TR_PROG_CRAFT_WORKBENCH;
    return TR_PROG_CRAFT_NONE;
}

/* Attack the nearest hostile within ~4 tiles. Weapons (Copper Shortsword,
 * Wooden Sword, Wooden Bow) share one hotbar category, and a bow without
 * arrows deals nothing: start with the second weapon (usually the Wooden
 * Sword) and move to the next one whenever 24 fight steps leave the
 * target's life fraction unchanged. */
static inline int pt_fight(pt_teacher_t *tc, const float *obs, const pt_view_t *v,
                           int32_t act[TR_PROG_ACT])
{
    int slots[TR_PROG_HOTBAR];
    int n_w = 0;
    int weapon;
    int w2;
    int k;
    for (w2 = 0; w2 < TR_PROG_HOTBAR; w2++) {
        const float *h = &obs[PT_OBS_HOTBAR + w2 * TR_PROG_HOTBAR_FEAT];
        if (h[1] > 0.0f && fabsf(h[0] - PT_CAT_WEAPON) < 0.02f)
            slots[n_w++] = w2;
    }
    if (n_w == 0)
        return 0;
    weapon = slots[(1 + tc->weapon_skip) % n_w];
    for (k = 0; k < TR_PROG_NPCS; k++) {
        const float *n = &obs[PT_OBS_NPC + k * TR_PROG_NPC_FEAT];
        float ndx;
        float ndy;
        if (n[4] <= 0.0f)
            continue;
        ndx = n[0] * 800.0f;
        ndy = n[1] * 800.0f;
        if (ndx * ndx + ndy * ndy < 64.0f * 64.0f) {
            /* Target tile of the NPC center relative to (px, floor_y). */
            float tx = (v->cx + ndx) / 16.0f;
            float ty = (v->cy + ndy) / 16.0f;
            int32_t px = (int32_t)floorf(v->cx / 16.0f);
            int32_t fy = (int32_t)floorf((v->cy + 21.0f) / 16.0f);
            act[4] = weapon;
            act[3] = pt_aim_for((int)floorf(tx) - px, (int)floorf(ty) - fy);
            act[2] = (tc->step % 2 == 0) ? TR_PROG_USE_LEFT : TR_PROG_USE_NONE;
            act[0] = ndx > 0.0f ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
            if (fabsf(ndx) < 24.0f)
                act[0] = TR_PROG_MOVE_NONE;
            if (tc->fight_steps == 0 || n[4] < tc->fight_life - 0.001f) {
                tc->fight_life = n[4];
                tc->fight_steps = 1;
            } else if (++tc->fight_steps > 24) {
                tc->weapon_skip++;
                tc->fight_steps = 0;
            }
            return 1;
        }
    }
    tc->fight_steps = 0;
    return 0;
}

/* Use a carried Life Crystal (hotbar category 0.65). */
static inline int pt_use_crystal(const pt_teacher_t *tc, const float *obs,
                                 int32_t act[TR_PROG_ACT])
{
    int slot = pt_hotbar(obs, 0.65f);
    if (slot < 0)
        return 0;
    act[4] = slot;
    act[2] = (tc->step % 2 == 0) ? TR_PROG_USE_LEFT : TR_PROG_USE_NONE;
    return 1;
}

static inline void pt_flip(pt_teacher_t *tc)
{
    if (tc->flip_cooldown > 0)
        return;
    tc->dir = -tc->dir;
    tc->stuck = 0;
    tc->flip_cooldown = 25;
}

static inline int pt_in_liquid(const float *obs, const pt_view_t *v)
{
    return pt_is_liquid(pt_tile(obs, v, 0, -1)) || pt_is_liquid(pt_tile(obs, v, 0, -2));
}

/* Surface exploration step: walk dir, swim (jump) through water instead of
 * turning inside it, dig through a wall with the pickaxe when stuck, and
 * commit to one direction after repeated turns so pits cannot trap it. */
static void pt_explore(pt_teacher_t *tc, const float *obs, const pt_view_t *v,
                       int32_t act[TR_PROG_ACT])
{
    int pick = pt_hotbar(obs, PT_CAT_PICK);
    if (tc->step % 200 == 0)
        tc->flips_recent = 0;
    if (tc->commit > 0) {
        tc->commit--;
    } else if (!pt_in_liquid(obs, v) && pt_liquid_ahead(obs, v, tc->dir)) {
        pt_flip(tc);
        if (++tc->flips_recent >= 4)
            tc->commit = 150;
    }
    if (pt_in_liquid(obs, v)) {
        /* Swim: re-press jump (a held jump does not repeat strokes); when
         * pinned against a wall, dig through it or rise straight up. */
        act[1] = (tc->step % 3 != 2) ? TR_PROG_VERT_JUMP : TR_PROG_VERT_NONE;
        if (tc->stuck > 10 && pick >= 0) {
            int offs[3][2] = {{tc->dir, -1}, {tc->dir, -2}, {tc->dir, -3}};
            if (pt_dig_first(obs, v, (const int (*)[2])offs, 3, pick, act))
                return;
        }
        if (tc->stuck < 20 || tc->stuck > 40)
            act[0] = tc->dir > 0 ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
        if (tc->stuck > 60) {
            pt_flip(tc);
            tc->stuck = 0;
        }
        return;
    }
    if (tc->stuck > 12 && pick >= 0) {
        int offs[3][2] = {{tc->dir, -1}, {tc->dir, -2}, {tc->dir, -3}};
        if (pt_dig_first(obs, v, (const int (*)[2])offs, 3, pick, act)) {
            act[0] = tc->dir > 0 ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
            /* A stone hill takes a copper pickaxe many swings per tile:
             * keep tunneling instead of turning back and forth. */
            if (tc->stuck > 240) {
                pt_flip(tc);
                tc->stuck = 0;
            }
            return;
        }
    }
    if (tc->stuck > 40) {
        pt_flip(tc);
        if (++tc->flips_recent >= 4)
            tc->commit = 150;
    }
    pt_walk(tc, obs, v, tc->dir, act);
}

static void pt_chop(pt_teacher_t *tc, const float *obs, const pt_view_t *v,
                    int32_t act[TR_PROG_ACT])
{
    int axe = pt_hotbar(obs, PT_CAT_AXE);
    int a;
    int best_a = -1;
    int best_s = 1 << 30;
    int dx;
    int dy;
    int tree_dx = 0;
    int tree_found = 0;
    int drop_dx = 0;

    /* Chop any trunk tile in reach; prefer the base (dy = -1). */
    for (a = 0; a < TR_PROG_AIM_COUNT && axe >= 0; a++) {
        int32_t ax;
        int32_t ay;
        tr_prog_aim_offset(a, &ax, &ay);
        if (pt_feq(pt_tile(obs, v, ax, ay), TR_PROG_TILE_TREE)) {
            int s = (ay == -1 ? 0 : 10) + ax * ax;
            if (s < best_s) {
                best_s = s;
                best_a = a;
            }
        }
    }
    if (best_a >= 0 && tc->chop_steps < 120) {
        act[4] = axe;
        act[3] = best_a;
        act[2] = TR_PROG_USE_LEFT;
        tc->chop_steps++;
        return;
    }
    if (best_a < 0)
        tc->chop_steps = 0;

    /* Collect wood drops close by. */
    if (tc->fetch_steps < 40 && pt_drop_dx(obs, PT_DROP_WOOD, 10.0f, 5.0f, &drop_dx)
        && (drop_dx > 1 || drop_dx < -1)) {
        tc->fetch_steps++;
        pt_walk(tc, obs, v, drop_dx > 0 ? 1 : -1, act);
        return;
    }
    if (tc->fetch_steps >= 40 && tc->step % 100 == 0)
        tc->fetch_steps = 0;

    /* Walk toward the nearest trunk near the feet rows. */
    for (dy = -4; dy <= 0; dy++) {
        for (dx = -10; dx <= 10; dx++) {
            if (pt_feq(pt_tile(obs, v, dx, dy), TR_PROG_TILE_TREE)) {
                if (!tree_found || abs(dx) < abs(tree_dx)) {
                    tree_dx = dx;
                    tree_found = 1;
                }
            }
        }
    }
    if (tc->chop_steps >= 120) {
        /* A tree that does not fall (out of reach, wrong tile): move on. */
        tree_found = 0;
        if (tc->chop_steps++ > 160)
            tc->chop_steps = 0;
    }
    if (tree_found && tree_dx != 0) {
        tc->dir = tree_dx > 0 ? 1 : -1;
        pt_walk(tc, obs, v, tc->dir, act);
        return;
    }
    pt_explore(tc, obs, v, act);
}

/* Place the station in hotbar slot `slot`; walk on when no spot fits. */
static void pt_place(pt_teacher_t *tc, const float *obs, const pt_view_t *v, int slot,
                     int w, int h, int ox, int32_t act[TR_PROG_ACT], int tunnel)
{
    int pick = pt_hotbar(obs, PT_CAT_PICK);
    int a = pt_grounded(obs) && !pt_in_liquid(obs, v)
        ? pt_place_aim(obs, v, w, h, ox, tc->place_aim_rot) : -1;
    /* After 60 failed tries at one spot, move on for 20 steps. */
    if (a >= 0 && (tc->place_total++ % 80) >= 60)
        a = -1;
    if (a >= 0) {
        act[4] = slot;
        act[3] = a;
        act[2] = (tc->step % 2 == 0) ? TR_PROG_USE_LEFT : TR_PROG_USE_NONE;
        if (++tc->place_fail > 12) {
            tc->place_fail = 0;
            tc->place_aim_rot++;
        }
        return;
    }
    if (tunnel && pick >= 0) {
        static const int k_tun[3][2] = {{1, -1}, {1, -2}, {1, -3}};
        int offs[3][2];
        int i;
        for (i = 0; i < 3; i++) {
            offs[i][0] = k_tun[i][0] * tc->dir;
            offs[i][1] = k_tun[i][1];
        }
        if (pt_dig_first(obs, v, (const int (*)[2])offs, 3, pick, act)) {
            if (tc->stuck > 40)
                pt_flip(tc);
            return;
        }
    }
    if (pt_liquid_ahead(obs, v, tc->dir) || tc->stuck > 40)
        pt_flip(tc);
    pt_walk(tc, obs, v, tc->dir, act);
}

/* Go mine the remembered special tile (explored-map memory slot 5: chest,
 * Life Crystal or altar; the code does not say which). A target that does
 * not break within 200 steps (an altar, a full chest, out of reach) is
 * blacklisted. Returns 1 when it chose the action. */
static int pt_special(pt_teacher_t *tc, const float *obs, const pt_view_t *v, int pick,
                      int32_t act[TR_PROG_ACT])
{
    const float *m = &obs[PT_OBS_MEM + 14]; /* special (dx, dy), (0, 0) = none */
    int32_t tx = (int32_t)(v->cx / 16.0f);
    int32_t ty = (int32_t)(v->cy / 16.0f);
    int32_t px = (int32_t)floorf(v->cx / 16.0f);
    int32_t fy = (int32_t)floorf((v->cy + 21.0f) / 16.0f);
    int32_t sx;
    int32_t sy;
    int a;
    int k;
    int d;

    if (pick < 0 || (v->milestones & TR_PROG_M_LIFE_CRYSTAL) || (m[0] == 0.0f && m[1] == 0.0f))
        return 0;
    sx = tx + (int32_t)lroundf(m[0] * 100.0f);
    sy = ty + (int32_t)lroundf(m[1] * 100.0f);
    for (k = 0; k < tc->n_black; k++) {
        if (abs(tc->black_x[k] - sx) <= 1 && abs(tc->black_y[k] - sy) <= 1)
            return 0;
    }
    if (abs(sx - px) > 14 || sy - fy < -3 || sy - fy > 12)
        return 0;
    if (sx != tc->sp_x || sy != tc->sp_y) {
        tc->sp_x = sx;
        tc->sp_y = sy;
        tc->sp_steps = 0;
        tc->sp_swing = 0;
    }
    /* A Life Crystal breaks in a few swings; a chest holding loot never
     * does, and every step aimed at it risks a stray right click opening it
     * (a chest left open fails the next craft closed): 40 swings, then it
     * is blacklisted. */
    if (++tc->sp_steps > 200 || tc->sp_swing > 40) {
        if (tc->n_black < 8) {
            tc->black_x[tc->n_black] = sx;
            tc->black_y[tc->n_black] = sy;
            tc->n_black++;
        } else {
            tc->black_x[tc->sp_steps % 8] = sx;
            tc->black_y[tc->sp_steps % 8] = sy;
        }
        return 0;
    }
    /* A special tile in reach: mine it. */
    for (a = 0; a < TR_PROG_AIM_COUNT; a++) {
        int32_t ax;
        int32_t ay;
        tr_prog_aim_offset(a, &ax, &ay);
        if (pt_feq(pt_tile(obs, v, ax, ay), TR_PROG_TILE_SPECIAL)) {
            act[4] = pick;
            act[3] = a;
            act[2] = TR_PROG_USE_LEFT;
            tc->sp_swing++;
            return 1;
        }
    }
    /* Otherwise tunnel toward it: down when it is below and close in x,
     * else sideways (stepping down a row when it lies lower). */
    d = sx > px ? 1 : -1;
    if (abs(sx - px) <= 1 && sy - fy > 0) {
        if (pt_can_dig(obs, v, 0, 0)) {
            act[4] = pick;
            act[3] = pt_aim_for(0, 0);
            act[2] = TR_PROG_USE_LEFT;
            return 1;
        }
        return 0;
    }
    {
        int offs[4][2] = {{d, -1}, {d, -2}, {d, -3}, {d, 0}};
        if (pt_dig_first(obs, v, (const int (*)[2])offs, sy - fy > 0 ? 4 : 3, pick, act)) {
            act[0] = d > 0 ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
            return 1;
        }
    }
    tc->dir = d;
    pt_walk(tc, obs, v, d, act);
    return 1;
}

static void pt_dig(pt_teacher_t *tc, const float *obs, const pt_view_t *v,
                   int32_t act[TR_PROG_ACT])
{
    int pick = pt_hotbar(obs, PT_CAT_PICK);
    int a;
    int dx;
    int dy;
    int ore_dx = 0;
    int ore_dy = 0;
    int ore_found = 0;
    int depth = (int)lroundf(obs[PT_OBS_PSTATE + 9] * 100.0f);
    int d;
    int offs[4][2];
    int n_offs = 3;
    int drop_dx = 0;
    int need_iron = !(v->milestones & TR_PROG_M_CRAFT_ANVIL);
    /* Once a bar exists only Iron/Lead unlocks anything (the Anvil): other
     * ore is no longer worth the swings unless it blocks the dig. */
    int iron_only = need_iron && (v->milestones & TR_PROG_M_METAL_BAR);
    int stone_down = 0;

    if (pick < 0) {
        pt_walk(tc, obs, v, tc->dir, act);
        return;
    }
    /* Dig-loop escape: after 150 steps inside a 3x2-tile box, sink a shaft
     * (or tunnel on when the floor will not dig) for 100 steps. */
    if (tc->escape > 0) {
        int esc[4][2] = {{0, 0}, {tc->dir, 0}, {tc->dir, -1}, {tc->dir, -2}};
        tc->escape--;
        if (pt_dig_first(obs, v, (const int (*)[2])esc, 4, pick, act)) {
            if (act[3] != pt_aim_for(0, 0))
                act[0] = tc->dir > 0 ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
            return;
        }
        pt_walk(tc, obs, v, tc->dir, act);
        return;
    }
    if (pt_special(tc, obs, v, pick, act))
        return;
    /* The Furnace needs 20 Stone: short of it with ore in hand, mine stone
     * in reach, else steer toward the remembered stone (memory slot 4)
     * unless it lies above the feet (a staircase cannot climb to it): then
     * dig down, where stone gets denser. */
    if (pt_mat(obs, PT_STONE) < 20 && pt_mat(obs, PT_ORE) >= 3) {
        stone_down = 1;
        for (a = 0; a < TR_PROG_AIM_COUNT; a++) {
            int32_t ax;
            int32_t ay;
            tr_prog_aim_offset(a, &ax, &ay);
            if (pt_feq(pt_tile(obs, v, ax, ay), TR_PROG_TILE_STONE) && pt_can_dig(obs, v, ax, ay)) {
                act[4] = pick;
                act[3] = a;
                act[2] = TR_PROG_USE_LEFT;
                return;
            }
        }
        if (obs[PT_OBS_MEM + 12] != 0.0f || obs[PT_OBS_MEM + 13] != 0.0f) {
            int32_t ty = (int32_t)(v->cy / 16.0f);
            int32_t fy = (int32_t)floorf((v->cy + 21.0f) / 16.0f);
            int sdx = (int)lroundf(obs[PT_OBS_MEM + 12] * 100.0f);
            int sdy = ty + (int)lroundf(obs[PT_OBS_MEM + 13] * 100.0f) - fy;
            if (sdy >= -3 && abs(sdx) <= 30) {
                stone_down = 0;
                if (sdx != 0 && tc->flip_cooldown == 0)
                    tc->dir = sdx > 0 ? 1 : -1;
            }
        }
    }
    /* Ore in reach: mine it, Iron/Lead first while the Anvil is missing. */
    {
        int pass;
        for (pass = need_iron ? 0 : 1; pass < (iron_only ? 1 : 2); pass++) {
            for (a = 0; a < TR_PROG_AIM_COUNT; a++) {
                int32_t ax;
                int32_t ay;
                float c;
                tr_prog_aim_offset(a, &ax, &ay);
                c = pt_tile(obs, v, ax, ay);
                if (pass == 0 ? pt_feq(c, TR_PROG_TILE_IRON_ORE) : pt_is_ore(c)) {
                    act[4] = pick;
                    act[3] = a;
                    act[2] = TR_PROG_USE_LEFT;
                    return;
                }
            }
        }
    }
    /* Collect ore and gel drops. */
    if (tc->fetch_steps < 30
        && (pt_drop_dx(obs, PT_DROP_ORE, 6.0f, 3.0f, &drop_dx)
            || pt_drop_dx(obs, PT_DROP_GEL, 8.0f, 3.0f, &drop_dx))
        && (drop_dx > 1 || drop_dx < -1)) {
        tc->fetch_steps++;
        pt_walk(tc, obs, v, drop_dx > 0 ? 1 : -1, act);
        return;
    }
    if (tc->fetch_steps >= 30 && tc->step % 100 == 0)
        tc->fetch_steps = 0;

    /* Steer toward the nearest visible ore, then the remembered ore
     * (feet-anchored like the grid offsets). While the Anvil is missing the
     * Iron/Lead targets (visible, then memory slot [455..457]) come first;
     * Copper/Tin only when no Iron/Lead is known. */
    {
        int32_t tx = (int32_t)(v->cx / 16.0f);
        int32_t ty = (int32_t)(v->cy / 16.0f);
        int32_t px = (int32_t)floorf(v->cx / 16.0f);
        int32_t fy = (int32_t)floorf((v->cy + 21.0f) / 16.0f);
        int pass;
        for (pass = need_iron ? 0 : 1; pass < (iron_only ? 1 : 2) && !ore_found; pass++) {
            const float *m = pass == 0 ? &obs[PT_OBS_IRON + 2] : &obs[PT_OBS_MEM + 9];
            for (dy = -6; dy <= 6; dy++) {
                for (dx = -10; dx <= 10; dx++) {
                    float c = pt_tile(obs, v, dx, dy);
                    if (pass == 0 ? !pt_feq(c, TR_PROG_TILE_IRON_ORE) : !pt_is_ore(c))
                        continue;
                    if (!ore_found || dx * dx + dy * dy < ore_dx * ore_dx + ore_dy * ore_dy) {
                        ore_dx = dx;
                        ore_dy = dy;
                        ore_found = 1;
                    }
                }
            }
            if (!ore_found && m[2] > 0.5f) {
                int mdx = tx + (int)lroundf(m[0] * 100.0f) - px;
                int mdy = ty + (int)lroundf(m[1] * 100.0f) - fy;
                if (abs(mdx) <= 40 && mdy >= -6 && mdy <= 30) {
                    ore_dx = mdx;
                    ore_dy = mdy;
                    ore_found = 1;
                }
            }
        }
    }
    if (ore_found && ore_dx != 0 && tc->flip_cooldown == 0
        && !(pt_mat(obs, PT_STONE) < 20 && pt_mat(obs, PT_ORE) >= 3))
        tc->dir = ore_dx > 0 ? 1 : -1;
    /* Stone hunt with no reachable stone: the ore target does not steer
     * the dig, it goes down. */
    if (stone_down)
        ore_found = 0;
    d = tc->dir;

    /* Flooded cave: swim up and out sideways (re-pressed jump), tunnel
     * through the wall above the water line when pinned, and never turn
     * back and forth on the liquid test while inside it. */
    if (tc->step % 200 == 0)
        tc->flips_recent = 0;
    if (pt_in_liquid(obs, v)) {
        int up[3][2] = {{d, -2}, {d, -3}, {d, -1}};
        act[1] = (tc->step % 3 != 2) ? TR_PROG_VERT_JUMP : TR_PROG_VERT_NONE;
        if (tc->stuck > 8 && pt_dig_first(obs, v, (const int (*)[2])up, 3, pick, act)) {
            act[0] = d > 0 ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
            return;
        }
        act[0] = d > 0 ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
        if (tc->stuck > 60) {
            pt_flip(tc);
            tc->stuck = 0;
        }
        return;
    }
    if (tc->commit > 0) {
        tc->commit--;
    } else if (pt_liquid_ahead(obs, v, d)) {
        /* Liquid both ways (a pool edge): stop turning and tunnel on. */
        pt_flip(tc);
        if (++tc->flips_recent >= 4)
            tc->commit = 150;
        d = tc->dir;
    }

    /* Vertical shaft while no ore is targeted: down to depth 25 before the
     * first base, and down to 60 on the Iron/Lead hunt after it (each row
     * mined drops the view by a full 21-tile row). A column over liquid is
     * not opened: the shaft steps sideways instead of draining a pool onto
     * the player. */
    if (!ore_found && depth < (tc->base_visits > 0 && need_iron ? 60 : 25)) {
        /* Vertical shaft: mine every column the 20 px wide body overlaps
         * in the floor row, so the player drops straight down. */
        int32_t px = (int32_t)floorf(v->cx / 16.0f);
        float frac = v->cx - (float)px * 16.0f;
        int cols[3];
        int nc = 0;
        int i;
        cols[nc++] = 0;
        if (frac < 10.0f)
            cols[nc++] = -1;
        if (frac > 6.0f)
            cols[nc++] = 1;
        int blocked = 0;
        for (i = 0; i < nc; i++) {
            if (pt_wet(obs, v, cols[i], 0) || pt_liquid_below(obs, v, cols[i])) {
                blocked = 1;
                break;
            }
            if (pt_can_dig(obs, v, cols[i], 0)) {
                act[4] = pick;
                act[3] = pt_aim_for(cols[i], 0);
                act[2] = TR_PROG_USE_LEFT;
                tc->shaft_block = 0;
                return;
            }
            if (!pt_is_air(pt_tile(obs, v, cols[i], 0)))
                blocked = 1; /* under a tree, chest or station; liquid */
        }
        if (blocked) {
            /* Step sideways off the blocked column. */
            if (++tc->shaft_block > 30) {
                pt_flip(tc);
                tc->shaft_block = 0;
            }
            pt_walk(tc, obs, v, tc->dir, act);
            return;
        }
        if (!pt_grounded(obs))
            return; /* falling down the shaft */
    }
    if ((ore_found && ore_dy < 0) || depth > 90 || pt_liquid_below(obs, v, d)) {
        /* Horizontal tunnel, 3 tiles tall (also over liquid below the next
         * column: the stair would break into it). */
        offs[0][0] = d; offs[0][1] = -1;
        offs[1][0] = d; offs[1][1] = -2;
        offs[2][0] = d; offs[2][1] = -3;
    } else {
        /* Down-stair: clear the next column from head height to floor. The
         * 42 px body overlaps row -3 while it stands on row 0, so an
         * uncleared (d, -3) blocks the step across. */
        offs[0][0] = d; offs[0][1] = -3;
        offs[1][0] = d; offs[1][1] = -2;
        offs[2][0] = d; offs[2][1] = -1;
        offs[3][0] = d; offs[3][1] = 0;
        n_offs = 4;
    }
    if (pt_dig_dry(obs, v, (const int (*)[2])offs, n_offs, pick, act)) {
        if (tc->stuck > 60) {
            /* An undiggable block (chest, station, hard ore): turn. */
            pt_flip(tc);
        }
        return;
    }
    if (pt_feq(pt_tile(obs, v, d, -1), TR_PROG_TILE_SPECIAL)
        || pt_feq(pt_tile(obs, v, d, -2), TR_PROG_TILE_SPECIAL) || tc->stuck > 30)
        pt_flip(tc);
    pt_walk(tc, obs, v, tc->dir, act);
}

static void pt_base_finish(pt_teacher_t *tc, const pt_view_t *v)
{
    float frac = pt_pressure(tc, v);
    tc->base_visits++;
    tc->idle_steps = 0;
    tc->pack_steps = 0;
    if (!(v->milestones & TR_PROG_M_METAL_PICK) && frac < 0.85f) {
        tc->mode = PT_PACK;
    } else {
        tc->base_done = 1;
        tc->mode = PT_DIG;
    }
}

static void pt_base(pt_teacher_t *tc, const float *obs, const pt_view_t *v,
                    int32_t act[TR_PROG_ACT])
{
    int bench_near = pt_near(obs, v, TR_PROG_TILE_BENCH);
    int furnace_near = pt_near(obs, v, TR_PROG_TILE_FURNACE);
    int anvil_near = pt_near(obs, v, TR_PROG_TILE_ANVIL);
    int bench_slot = pt_hotbar(obs, PT_CAT_BENCH);
    int furnace_slot = pt_hotbar(obs, PT_CAT_FURNACE);
    int anvil_slot = pt_hotbar(obs, PT_CAT_ANVIL);

    tc->base_steps++;
    /* A carried Furnace goes down first (bars need only the furnace; its
     * 3x2 footprint is the hard one to fit), the 2x1 bench then beside it.
     * Placing a carried Furnace or Anvil never waits on the bench: a placed
     * bench that drifts out of the reach box (a hop, a step) must not leave
     * the station in the pocket. Only a bench still to be crafted from
     * wood comes first, so the Furnace lands beside it. */
    if (!furnace_near && furnace_slot >= 0
        && (bench_slot >= 0 || bench_near || pt_mat(obs, PT_WOOD) < 10)) {
        pt_place(tc, obs, v, furnace_slot, 3, 2, 1, act, 1);
        return;
    }
    if (!bench_near && bench_slot >= 0) {
        pt_place(tc, obs, v, bench_slot, 2, 1, 0, act, 1);
        return;
    }
    if (bench_near && !furnace_near && furnace_slot >= 0) {
        pt_place(tc, obs, v, furnace_slot, 3, 2, 1, act, 1);
        return;
    }
    if (!anvil_near && anvil_slot >= 0) {
        pt_place(tc, obs, v, anvil_slot, 2, 1, 0, act, 1);
        return;
    }
    tc->place_fail = 0;
    /* Walked off the placed Work Bench (looking for a furnace spot): go
     * back to it (explored-map memory slot 0) instead of abandoning it. */
    if (!bench_near && bench_slot < 0 && obs[PT_OBS_MEM + 2] > 0.5f) {
        int bdx = (int)lroundf(obs[PT_OBS_MEM] * 100.0f);
        if (bdx != 0 && abs(bdx) <= 12) {
            pt_walk(tc, obs, v, bdx > 0 ? 1 : -1, act);
            return;
        }
    }
    if (!bench_near && bench_slot < 0 && pt_mat(obs, PT_WOOD) < 10) {
        pt_base_finish(tc, v);
        return;
    }
    /* Nothing to place: wait for the crafts, then pack up or dig on. */
    if (pt_craft_choice(tc, obs, v) == TR_PROG_CRAFT_NONE) {
        if (++tc->idle_steps > 6)
            pt_base_finish(tc, v);
    } else {
        tc->idle_steps = 0;
    }
}

/* Pack the mini-base back up: mine each station in reach (it drops as an
 * item) and pick the drops up, so the next base needs no new wood. */
static void pt_pack(pt_teacher_t *tc, const float *obs, const pt_view_t *v,
                    int32_t act[TR_PROG_ACT])
{
    int pick = pt_hotbar(obs, PT_CAT_PICK);
    int a;
    int drop_dx = 0;
    if (++tc->pack_steps > 150 || pick < 0) {
        tc->mode = PT_DIG;
        return;
    }
    for (a = 0; a < TR_PROG_AIM_COUNT; a++) {
        int32_t ax;
        int32_t ay;
        tr_prog_aim_offset(a, &ax, &ay);
        if (pt_is_station(pt_tile(obs, v, ax, ay))) {
            act[4] = pick;
            act[3] = a;
            act[2] = TR_PROG_USE_LEFT;
            return;
        }
    }
    /* A placed station out of reach: walk back to it (explored-map memory
     * slots 0..2: work bench, furnace, anvil). */
    {
        int32_t tx = (int32_t)(v->cx / 16.0f);
        int32_t ty = (int32_t)(v->cy / 16.0f);
        int32_t px = (int32_t)floorf(v->cx / 16.0f);
        int32_t fy = (int32_t)floorf((v->cy + 21.0f) / 16.0f);
        int k;
        for (k = 0; k < 3 && tc->pack_steps < 120; k++) {
            const float *m = &obs[PT_OBS_MEM + 3 * k];
            int sdx;
            int sdy;
            if (m[2] < 0.5f)
                continue;
            sdx = tx + (int)lroundf(m[0] * 100.0f) - px;
            sdy = ty + (int)lroundf(m[1] * 100.0f) - fy;
            if (abs(sdx) > 12 || sdy < -6 || sdy > 6)
                continue;
            if (sdx != 0) {
                pt_walk(tc, obs, v, sdx > 0 ? 1 : -1, act);
                return;
            }
        }
    }
    if (pt_drop_dx(obs, 1.0f, 5.0f, 3.0f, &drop_dx) && tc->pack_steps < 140) {
        if (drop_dx != 0)
            pt_walk(tc, obs, v, drop_dx > 0 ? 1 : -1, act);
        return;
    }
    tc->mode = PT_DIG;
}

/* A chest / Life Crystal / altar tile inside the chest-open range
 * (Player.tileRangeX 5, tileRangeY 4, plus a tile of slack). With
 * hidden != 0 liquid and foliage count too: the grid shows a submerged
 * chest as liquid, and a Chest2 (tile 467) or dresser as foliage. */
static inline int pt_special_near(const float *obs, const pt_view_t *v, int hidden)
{
    int dx;
    int dy;
    for (dy = -7; dy <= 4; dy++) {
        for (dx = -6; dx <= 6; dx++) {
            float c = pt_tile(obs, v, dx, dy);
            if (pt_feq(c, TR_PROG_TILE_SPECIAL)
                || (hidden && (pt_is_liquid(c) || pt_feq(c, TR_PROG_TILE_FOLIAGE))))
                return 1;
        }
    }
    return 0;
}

/* One teacher decision. noise in [0, 1): probability that one action head
 * is replaced by a uniform draw from rng (any 64-bit xorshift state). */
static void pt_act(pt_teacher_t *tc, const float *obs, const pt_view_t *v,
                   int32_t act[TR_PROG_ACT])
{
    uint32_t ms = v->milestones;
    int wood = pt_mat(obs, PT_WOOD);
    int stone = pt_mat(obs, PT_STONE);
    int ore = pt_mat(obs, PT_ORE);
    int torch = pt_mat(obs, PT_TORCH);
    int gel = pt_mat(obs, PT_GEL);
    float frac;

    memset(act, 0, sizeof(int32_t) * TR_PROG_ACT);
    if (v->milestones != tc->last_ms) {
        tc->last_ms = v->milestones;
        tc->ms_tick = v->ticks;
    }
    frac = pt_pressure(tc, v);
    if (fabsf(v->cx - tc->last_cx) < 0.5f)
        tc->stuck++;
    else
        tc->stuck = 0;
    tc->last_cx = v->cx;
    if (tc->flip_cooldown > 0)
        tc->flip_cooldown--;
    if (fabsf(v->cx - tc->box_x) > 48.0f || fabsf(v->cy - tc->box_y) > 32.0f) {
        tc->box_x = v->cx;
        tc->box_y = v->cy;
        tc->box_steps = 0;
    } else if (tc->mode == PT_DIG && ++tc->box_steps > 150) {
        tc->box_steps = 0;
        tc->escape = 100;
        pt_flip(tc);
    }

    switch (tc->mode) {
    case PT_CHOP:
        /* Trees nearby keep the chop going; only time pressure cuts it
         * short (the 10-wood floor is a last resort for treeless spawns). */
        if (wood >= tc->wood_target
            || (wood >= 48 && frac > 0.30f) || (wood >= 24 && frac > 0.45f)
            || (wood >= 10 && frac > 0.55f)) {
            tc->mode = PT_SURFACE;
            tc->idle_steps = 0;
            break;
        }
        pt_chop(tc, obs, v, act);
        break;
    case PT_SURFACE: {
        int bench_slot = pt_hotbar(obs, PT_CAT_BENCH);
        if (!(ms & TR_PROG_M_PLACE_BENCH) && bench_slot >= 0) {
            pt_place(tc, obs, v, bench_slot, 2, 1, 0, act, 0);
            break;
        }
        if ((ms & TR_PROG_M_PLACE_BENCH) || tc->idle_steps > 40) {
            if (pt_craft_choice(tc, obs, v) == TR_PROG_CRAFT_NONE
                || !pt_near(obs, v, TR_PROG_TILE_BENCH)) {
                if (++tc->idle_steps > 8) {
                    /* Leave the surface Work Bench and dig straight down: the
                     * kept wood (>= 18) buys a fresh underground bench, which
                     * is easier to imitate than mining this one and chasing
                     * its drop. */
                    tc->mode = PT_DIG;
                    tc->idle_steps = 0;
                }
            }
        } else {
            tc->idle_steps++;
        }
        break;
    }
    case PT_DIG: {
        int can_torch = torch >= 3 || gel >= 1;
        int bench = pt_mat(obs, PT_BENCH) > 0 || wood >= 10;
        int ready;
        if (tc->base_visits == 0) {
            ready = stone >= 20 && can_torch && bench && wood >= 4 + (pt_mat(obs, PT_BENCH) > 0 ? 0 : 10)
                && (ore >= 3 || frac > 0.65f);
        } else {
            /* Rebuild with the carried stations once enough Iron/Lead is in
             * hand for the Anvil (5 bars, 3 ore each), or 15 ore of any
             * kind for the bars and then the pickaxe. */
            int iron = pt_iron_bars(obs) + pt_iron_ore(obs) / 3;
            ready = bench && pt_mat(obs, PT_FURNACE) > 0
                && (ore >= 15
                    || (!(ms & TR_PROG_M_CRAFT_ANVIL) && iron >= 5)
                    || ((ms & TR_PROG_M_CRAFT_ANVIL) && frac > 0.72f && ore >= 6));
        }
        /* A base is never built in chest range of liquid or a chest-class
         * tile (see the craft guard below): dig on to a dry spot. */
        if (!tc->base_done && ready && pt_grounded(obs) && !pt_special_near(obs, v, 1)) {
            tc->mode = PT_BASE;
            tc->place_aim_rot = 0;
            tc->place_total = 0;
            tc->idle_steps = 0;
            tc->base_steps = 0;
            break;
        }
        pt_dig(tc, obs, v, act);
        break;
    }
    case PT_BASE:
        if (tc->base_steps > 600) {
            pt_base_finish(tc, v);
            break;
        }
        pt_base(tc, obs, v, act);
        break;
    case PT_PACK:
        pt_pack(tc, obs, v, act);
        break;
    default:
        break;
    }

    /* Hostiles in reach take priority over movement and tools; a carried
     * Life Crystal is used as soon as nothing needs fighting. */
    if (tc->mode != PT_BASE || act[2] == TR_PROG_USE_NONE) {
        if (!pt_fight(tc, obs, v, act))
            (void)pt_use_crystal(tc, obs, act);
    }

    /* No craft while a chest may be open in range: a stray right click can
     * open one, and crafting with a chest open is an unported path
     * (Recipe.cs:213). Walking off closes it. Below the surface, liquid in
     * range counts as a hidden (submerged) water chest. */
    act[5] = pt_special_near(obs, v, tc->mode != PT_SURFACE)
        ? TR_PROG_CRAFT_NONE : pt_craft_choice(tc, obs, v);
    (void)pt_seen;
    tc->step++;
}

#endif
