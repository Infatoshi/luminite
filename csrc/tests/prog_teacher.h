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

/* Iron/Lead hunt: shaft depth (tiles below world_surface) after the first
 * base, then branch-mine there. */
#ifndef PT_HUNT_DEPTH
#define PT_HUNT_DEPTH 120
#endif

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
    /* A target out of reach (behind a wall, a passive tank): 150 fight
     * steps without its life dropping turn fighting off for 300 steps. */
    int fight_stale;
    int fight_off;
    /* Low-life rest: below 35% life the dig stands still (natural regen)
     * until 70% or 500 steps, so a trap dart (20 damage) does not kill. */
    int rest;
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
    /* Dig watchdog: steps without new ore or a new depth record (wd_y,
     * tiles below world_surface); past 500 the dig roams (committed
     * horizontal tunnel, no ore memory steering) for `roam` steps. */
    int32_t wd_y;
    int wd_steps;
    int wd_ore;
    int roam;
    int branch;        /* branch-mine phase counter at hunting depth */
    /* Planned base room (pt_base_room): Furnace side room_s (+-1), 0 =
     * not planned yet, 2 = no plan fits (old walk-and-place); anchored at
     * the feet tile (room_px, room_fy). */
    int room_s;
    int32_t room_px;
    int32_t room_fy;
    int room_fail;
    /* Ore steering target (absolute tiles) and the targets the watchdog
     * gave up on (out of reach above, behind liquid). */
    int tgt_valid;
    int32_t tgt_x;
    int32_t tgt_y;
    int n_ore_black;
    int32_t ore_black_x[16];
    int32_t ore_black_y[16];
} pt_teacher_t;

static inline int pt_ore_blacklisted(const pt_teacher_t *tc, int32_t x, int32_t y)
{
    int k;
    for (k = 0; k < tc->n_ore_black && k < 16; k++) {
        if (abs(tc->ore_black_x[k] - x) <= 2 && abs(tc->ore_black_y[k] - y) <= 2)
            return 1;
    }
    return 0;
}

static inline void pt_reset(pt_teacher_t *tc, int dir, int wood_target)
{
    memset(tc, 0, sizeof(*tc));
    tc->mode = PT_CHOP;
    tc->dir = dir >= 0 ? 1 : -1;
    tc->last_cx = -1.0f;
    tc->wood_target = wood_target >= 50 ? wood_target : 50;
    tc->sp_x = -1;
    tc->wd_y = -1000;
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
/* A hard tile in a lone 2x2 hard block with open air on at least four of
 * the eight tiles around it: the shape of a Boulder (tile 138), which rolls
 * when mined and kills a low-armor player (Projectile 99). Granite, marble
 * and other hard layers have hard neighbors and stay diggable. */
static inline int pt_boulder_like(const float *obs, const pt_view_t *v, int dx, int dy)
{
    int ox;
    int oy;
    if (!pt_feq(pt_tile(obs, v, dx, dy), TR_PROG_TILE_SOLID))
        return 0;
    for (ox = dx - 1; ox <= dx; ox++) {
        for (oy = dy - 1; oy <= dy; oy++) {
            static const int ring[8][2] = {{-1, 0}, {-1, 1}, {2, 0}, {2, 1},
                                           {0, -1}, {1, -1}, {0, 2}, {1, 2}};
            int k;
            int open = 0;
            if (!pt_feq(pt_tile(obs, v, ox, oy), TR_PROG_TILE_SOLID)
                || !pt_feq(pt_tile(obs, v, ox + 1, oy), TR_PROG_TILE_SOLID)
                || !pt_feq(pt_tile(obs, v, ox, oy + 1), TR_PROG_TILE_SOLID)
                || !pt_feq(pt_tile(obs, v, ox + 1, oy + 1), TR_PROG_TILE_SOLID))
                continue;
            for (k = 0; k < 8; k++)
                open += pt_is_empty(pt_tile(obs, v, ox + ring[k][0], oy + ring[k][1]));
            if (open >= 4)
                return 1;
        }
    }
    return 0;
}

static inline int pt_can_dig(const float *obs, const pt_view_t *v, int dx, int dy)
{
    float above = pt_tile(obs, v, dx, dy - 1);
    /* WorldGen.CanKillTile refuses a tile under a tree, chest or altar. */
    return pt_is_diggable(pt_tile(obs, v, dx, dy)) && !pt_is_station(above)
        && !pt_feq(above, TR_PROG_TILE_TREE) && !pt_feq(above, TR_PROG_TILE_SPECIAL)
        && !pt_boulder_like(obs, v, dx, dy) && !pt_boulder_like(obs, v, dx, dy - 1);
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

/* A placed Work Bench in explored-map memory slot 0 within 12 columns and
 * 6 rows. */
static inline int pt_bench_mem_near(const float *obs)
{
    return obs[PT_OBS_MEM + 2] > 0.5f && fabsf(obs[PT_OBS_MEM] * 100.0f) <= 12.0f
        && fabsf(obs[PT_OBS_MEM + 1] * 100.0f) <= 6.0f;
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
     * Afterwards only the bench (unless carried) and a metal pickaxe (3 for
     * Iron / Lead, 4 for Silver and up). */
    int reserve = furnace_done ? (have_bench ? 0 : 10) + 4 : (have_bench ? 0 : 10) + 4 + 4;
    /* A placed Work Bench remembered within 12 tiles is walked back to,
     * never replaced by a duplicate. */
    int bench_mem = pt_bench_mem_near(obs);

    if (pt_craftable(obs, TR_PROG_CRAFT_METAL_PICK) && !(ms & TR_PROG_M_METAL_PICK))
        return TR_PROG_CRAFT_METAL_PICK;
    if (pt_craftable(obs, TR_PROG_CRAFT_ANVIL) && !(ms & TR_PROG_M_CRAFT_ANVIL))
        return TR_PROG_CRAFT_ANVIL;
    if (pt_craftable(obs, TR_PROG_CRAFT_METAL_BAR)
        && (tc->mode == PT_BASE || (ms & TR_PROG_M_PLACE_FURNACE)))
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
        && (!bench_mem || (tc->mode == PT_BASE && pt_iron_bars(obs) >= 5
                           && !(ms & TR_PROG_M_CRAFT_ANVIL)))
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
    if (tc->fight_off > 0) {
        tc->fight_off--;
        return 0;
    }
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
            if (tc->fight_steps > 0 && n[4] < tc->fight_life - 0.001f)
                tc->fight_stale = 0;
            else if (++tc->fight_stale > 150) {
                tc->fight_stale = 0;
                tc->fight_off = 300;
            }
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
    tc->fight_stale = 0;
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

/* Room clearing for an underground station: the footprint columns s, 2s
 * (s = +-1, side `dir` first) over solid floor, rows -1 .. -h, are mined
 * clear (plants and pots too), so a w-wide station fits at aim (s, -1)
 * (the Furnace's 3 columns include the player's own, already clear) or
 * (2s, -1). A side with a floor gap, liquid or an unminable tile (station,
 * tree, chest) is skipped. With neither side usable the room sinks one
 * row: the floor under the body is mined when solid ground lies right
 * below it, so the next floor row is the old one's solid bed. Returns 1
 * when it chose a dig. */
static int pt_sink_dig(const float *obs, const pt_view_t *v, int pick, int32_t act[TR_PROG_ACT]);

static int pt_room_dig(const pt_teacher_t *tc, const float *obs, const pt_view_t *v, int w,
                       int h, int pick, int32_t act[TR_PROG_ACT])
{
    int side;
    for (side = 0; side < 2; side++) {
        int s = side == 0 ? tc->dir : -tc->dir;
        int ok = 1;
        int k;
        int y;
        if (w >= 3 && !pt_is_floor(pt_tile(obs, v, 0, 0)))
            ok = 0;
        for (k = 1; k <= 2 && ok; k++) {
            if (!pt_is_floor(pt_tile(obs, v, k * s, 0)) || pt_liquid_below(obs, v, k * s))
                ok = 0;
        }
        for (y = -1; y >= -h && ok; y--) {
            for (k = 1; k <= 2 && ok; k++) {
                float c = pt_tile(obs, v, k * s, y);
                if (pt_is_empty(c))
                    continue;
                if (pt_wet(obs, v, k * s, y)
                    || !(pt_can_dig(obs, v, k * s, y) || pt_feq(c, TR_PROG_TILE_FOLIAGE))) {
                    ok = 0;
                    break;
                }
                act[4] = pick;
                act[3] = pt_aim_for(k * s, y);
                act[2] = TR_PROG_USE_LEFT;
                return 1;
            }
        }
    }
    return pt_sink_dig(obs, v, pick, act);
}

/* Sink the room one row: mine every floor column under the 20 px body when
 * solid dry ground lies right below. */
static int pt_sink_dig(const float *obs, const pt_view_t *v, int pick, int32_t act[TR_PROG_ACT])
{
    if (pt_is_floor(pt_tile(obs, v, 0, 1)) && !pt_liquid_below(obs, v, 0)) {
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
        for (i = 0; i < nc; i++) {
            if (pt_wet(obs, v, cols[i], 0))
                return 0;
        }
        for (i = 0; i < nc; i++) {
            if (pt_can_dig(obs, v, cols[i], 0)) {
                act[4] = pick;
                act[3] = pt_aim_for(cols[i], 0);
                act[2] = TR_PROG_USE_LEFT;
                return 1;
            }
        }
    }
    return 0;
}

/* Open drop ahead: no floor in the next column's floor row or the two
 * rows below it. */
static inline int pt_ledge_ahead(const float *obs, const pt_view_t *v, int d)
{
    return pt_is_air(pt_tile(obs, v, d, 0)) && pt_is_air(pt_tile(obs, v, d, 1))
        && pt_is_air(pt_tile(obs, v, d, 2));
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
    /* Underground: clear a flat room in place before walking anywhere. */
    if (tunnel && pick >= 0 && pt_grounded(obs) && !pt_in_liquid(obs, v)
        && (tc->place_total % 80) < 60 && pt_room_dig(tc, obs, v, w, h, pick, act))
        return;
    if (tunnel && pt_grounded(obs) && pt_ledge_ahead(obs, v, tc->dir)) {
        /* Never walk off a ledge into an open cave while building; with a
         * drop both ways (standing on a station or a pillar) walk off
         * anyway rather than freeze. */
        pt_flip(tc);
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
    /* Iron/Lead first until the metal pickaxe exists (the Anvil, then the
     * pickaxe's 10 bars); other ore still counts after the Anvil (Silver
     * and Gold pickaxes, Tin bars). */
    int need_iron = !(v->milestones & TR_PROG_M_METAL_PICK);
    /* Once a bar exists only Iron/Lead unlocks anything (the Anvil): other
     * ore is no longer worth the swings unless it blocks the dig. */
    int iron_only = !(v->milestones & TR_PROG_M_CRAFT_ANVIL)
        && (v->milestones & TR_PROG_M_METAL_BAR);
    int hunting = tc->base_visits > 0 && need_iron;
    int roam = tc->roam > 0;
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
    if (roam)
        tc->roam--;
    if (!roam && pt_special(tc, obs, v, pick, act))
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
                    if (pt_ore_blacklisted(tc, px + dx, fy + dy))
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
                if (abs(mdx) <= 40 && mdy >= -6 && mdy <= 30
                    && !pt_ore_blacklisted(tc, px + mdx, fy + mdy)) {
                    ore_dx = mdx;
                    ore_dy = mdy;
                    ore_found = 1;
                }
            }
        }
        tc->tgt_valid = ore_found;
        tc->tgt_x = px + ore_dx;
        tc->tgt_y = fy + ore_dy;
    }
    /* Roaming out of a stuck region: no target steers the dig. */
    if (roam)
        ore_found = 0;
    /* Ore overhead (4..8 rows up, within a column): jump and swing at it;
     * the in-reach scan above mines it once the jump brings it in range. */
    if (ore_found && ore_dy <= -4 && ore_dy >= -8 && abs(ore_dx) <= 1 && !pt_in_liquid(obs, v)) {
        act[4] = pick;
        act[3] = pt_aim_for(ore_dx, ore_dy);
        act[2] = TR_PROG_USE_LEFT;
        act[1] = TR_PROG_VERT_JUMP;
        return;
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
    } else if (!roam && pt_liquid_ahead(obs, v, d)) {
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
    if (!roam && !ore_found && depth < (hunting ? PT_HUNT_DEPTH : 25)) {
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
    if ((ore_found && ore_dy < 0) || depth > 90 || pt_liquid_below(obs, v, d) || roam
        || (hunting && !ore_found && depth >= PT_HUNT_DEPTH && (tc->branch++ % 200) < 150)) {
        /* Horizontal tunnel, 3 tiles tall (also over liquid below the next
         * column: the stair would break into it; and as the Iron/Lead
         * branch mine at hunting depth, 150 of every 200 steps, the rest
         * stepping down). */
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

/* Columns c0..c1 can hold a station h rows tall: solid dry floor, and
 * every footprint tile empty or a dry tile the pickaxe clears (plants and
 * pots too). */
static int pt_cols_ok(const float *obs, const pt_view_t *v, int c0, int c1, int h)
{
    int x;
    int y;
    for (x = c0; x <= c1; x++) {
        if (!pt_is_floor(pt_tile(obs, v, x, 0)) || pt_liquid_below(obs, v, x))
            return 0;
        for (y = -1; y >= -h; y--) {
            float c = pt_tile(obs, v, x, y);
            if (pt_is_empty(c))
                continue;
            if (pt_wet(obs, v, x, y)
                || !(pt_can_dig(obs, v, x, y) || pt_feq(c, TR_PROG_TILE_FOLIAGE)))
                return 0;
        }
    }
    return 1;
}

/* Mine the first non-empty footprint tile of columns c0..c1. */
static int pt_cols_dig(const float *obs, const pt_view_t *v, int c0, int c1, int h, int pick,
                       int32_t act[TR_PROG_ACT])
{
    int x;
    int y;
    for (y = -1; y >= -h; y--) {
        for (x = c0; x <= c1; x++) {
            if (pt_is_empty(pt_tile(obs, v, x, y)))
                continue;
            act[4] = pick;
            act[3] = pt_aim_for(x, y);
            act[2] = TR_PROG_USE_LEFT;
            return 1;
        }
    }
    return 0;
}

/* Footprint of a w x h station at aim (ax, -1), origin column offset ox:
 * empty above solid floor. */
static int pt_fits_at(const float *obs, const pt_view_t *v, int ax, int w, int h, int ox)
{
    int x;
    int y;
    for (x = ax - ox; x < ax - ox + w; x++) {
        if (!pt_is_floor(pt_tile(obs, v, x, 0)))
            return 0;
        for (y = -1; y >= -h; y--) {
            if (!pt_is_empty(pt_tile(obs, v, x, y)))
                return 0;
        }
    }
    return 1;
}

/* One placement swing at aim (ax, -1) (alternating use so a failed
 * placement's swing ends and the hotbar can switch). */
static void pt_place_swing(pt_teacher_t *tc, int slot, int ax, int32_t act[TR_PROG_ACT])
{
    act[4] = slot;
    act[3] = pt_aim_for(ax, -1);
    act[2] = (tc->step % 2 == 0) ? TR_PROG_USE_LEFT : TR_PROG_USE_NONE;
}

/* Planned underground base room, anchored at the feet tile: the Furnace
 * (3x2) on columns 0..2s, the Work Bench (2x1) on -s..-2s, both cleared
 * flat first (rows -1..-2 / -1). The Anvil (2x1) takes the bench's spot:
 * once the Anvil is crafted the bench is mined (its drop is picked up)
 * and the Anvil placed there. A spot with no room on either side sinks
 * the room one row into solid ground. Returns 1 when it chose the action;
 * 0 leaves the old walk-and-place logic to run (no plan fits, or too many
 * failed swings). */
static int pt_base_room(pt_teacher_t *tc, const float *obs, const pt_view_t *v,
                        int32_t act[TR_PROG_ACT])
{
    int pick = pt_hotbar(obs, PT_CAT_PICK);
    int bench_near = pt_near(obs, v, TR_PROG_TILE_BENCH);
    int furnace_near = pt_near(obs, v, TR_PROG_TILE_FURNACE);
    int anvil_near = pt_near(obs, v, TR_PROG_TILE_ANVIL);
    int bench_slot = pt_hotbar(obs, PT_CAT_BENCH);
    int furnace_slot = pt_hotbar(obs, PT_CAT_FURNACE);
    int anvil_slot = pt_hotbar(obs, PT_CAT_ANVIL);
    int32_t px = (int32_t)floorf(v->cx / 16.0f);
    int32_t fy = (int32_t)floorf((v->cy + 21.0f) / 16.0f);
    int s;
    int f0;
    int f1;
    int b0;
    int b1;
    int need_f;
    int need_b;
    int need_a;

    if (tc->room_s == 2 || pick < 0)
        return 0;
    need_f = !furnace_near && furnace_slot >= 0;
    /* The bench is only needed until the Anvil exists (it crafts the
     * Furnace and the Anvil); afterwards its spot is the Anvil's. */
    need_b = !bench_near && bench_slot >= 0 && anvil_slot < 0 && !anvil_near;
    need_a = !anvil_near && anvil_slot >= 0;
    /* The Furnace still to be crafted at this bench keeps its room free. */
    if (!need_f && !need_b && !need_a)
        return 0;
    if (!pt_grounded(obs) || pt_in_liquid(obs, v))
        return 1; /* settle first */
    if (tc->room_s != 0 && (px != tc->room_px || fy != tc->room_fy)) {
        /* Moved off the anchor (a hop, a knockback): plan again here. */
        tc->room_s = 0;
    }
    if (tc->room_s == 0) {
        int k;
        int best = 0;
        for (k = 0; k < 2 && best == 0; k++) {
            int ss = k == 0 ? tc->dir : -tc->dir;
            int fl = ss > 0 ? 0 : 2 * ss;
            int fr = ss > 0 ? 2 * ss : 0;
            int bl = ss > 0 ? -2 * ss : -ss;
            int br = ss > 0 ? -ss : -2 * ss;
            /* Room on both sides, or the Furnace side alone when the bench
             * is already standing. */
            if ((furnace_near || pt_cols_ok(obs, v, fl, fr, 2))
                && (bench_near || pt_cols_ok(obs, v, bl, br, 1)))
                best = ss;
        }
        if (best == 0) {
            /* Sink: no room either side; mine the floor under the body when
             * solid dry ground lies right below it (only before anything
             * stands here). */
            if (!bench_near && !furnace_near && !anvil_near && pt_sink_dig(obs, v, pick, act))
                return 1;
            tc->room_s = 2;
            return 0;
        }
        tc->room_s = best;
        tc->room_px = px;
        tc->room_fy = fy;
        tc->room_fail = 0;
    }
    s = tc->room_s;
    f0 = s > 0 ? 0 : 2 * s;
    f1 = s > 0 ? 2 * s : 0;
    b0 = s > 0 ? -2 * s : -s;
    b1 = s > 0 ? -s : -2 * s;
    /* Smelting first: the Furnace stays in reach while bars come. */
    if (furnace_near && pt_craftable(obs, TR_PROG_CRAFT_METAL_BAR))
        return 1;
    if (++tc->room_fail > 160) {
        tc->room_s = 2;
        return 0;
    }
    /* Clear the Furnace room while the Furnace is still to come. */
    if (!furnace_near && pt_cols_dig(obs, v, f0, f1, 2, pick, act))
        return 1;
    if (need_f) {
        if (pt_fits_at(obs, v, s, 3, 2, 1)) {
            pt_place_swing(tc, furnace_slot, s, act);
            return 1;
        }
        tc->room_s = 2;
        return 0;
    }
    if (need_b) {
        if (pt_cols_dig(obs, v, b0, b1, 1, pick, act))
            return 1;
        if (pt_fits_at(obs, v, b0, 2, 1, 0)) {
            pt_place_swing(tc, bench_slot, b0, act);
            return 1;
        }
        tc->room_s = 2;
        return 0;
    }
    if (need_a) {
        if (pt_feq(pt_tile(obs, v, b0, -1), TR_PROG_TILE_BENCH)
            || pt_feq(pt_tile(obs, v, b1, -1), TR_PROG_TILE_BENCH)) {
            /* The Anvil is crafted: the bench gives up its spot. */
            int x = pt_feq(pt_tile(obs, v, b0, -1), TR_PROG_TILE_BENCH) ? b0 : b1;
            act[4] = pick;
            act[3] = pt_aim_for(x, -1);
            act[2] = TR_PROG_USE_LEFT;
            return 1;
        }
        if (pt_cols_dig(obs, v, b0, b1, 1, pick, act))
            return 1;
        if (pt_fits_at(obs, v, b0, 2, 1, 0)) {
            pt_place_swing(tc, anvil_slot, b0, act);
            return 1;
        }
        tc->room_s = 2;
        return 0;
    }
    return 0;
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
    if (pt_base_room(tc, obs, v, act))
        return;
    if (!furnace_near && furnace_slot >= 0
        && (bench_slot >= 0 || bench_near || pt_mat(obs, PT_WOOD) < 10
            || pt_bench_mem_near(obs))) {
        pt_place(tc, obs, v, furnace_slot, 3, 2, 1, act, 1);
        return;
    }
    if (!bench_near && bench_slot >= 0 && anvil_slot < 0 && !anvil_near) {
        pt_place(tc, obs, v, bench_slot, 2, 1, 0, act, 1);
        return;
    }
    if (bench_near && !furnace_near && furnace_slot >= 0) {
        pt_place(tc, obs, v, furnace_slot, 3, 2, 1, act, 1);
        return;
    }
    /* Smelt every bar the carried ore makes before anything moves the
     * player off the Furnace (the craft head does one bar per decision). */
    if (furnace_near && pt_craftable(obs, TR_PROG_CRAFT_METAL_BAR)) {
        tc->idle_steps = 0;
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
    /* Stay anchored at the Furnace/Work Bench while 5+ Iron/Lead Bars are
     * held so we finish crafting & placing the Anvil instead of wandering off. */
    if (!(v->milestones & TR_PROG_M_CRAFT_ANVIL) && pt_iron_bars(obs) >= 5
        && (bench_near || bench_slot >= 0 || pt_mat(obs, PT_WOOD) >= 10)
        && tc->base_steps < 520) {
        tc->idle_steps = 0;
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
 * hidden != 0 a 2x2 block of foliage counts too: the grid shows a Chest2
 * (tile 467) or dresser as foliage (an active chest tile encodes as
 * special even under water, prog_env.c pg_encode_tile, so liquid hides
 * none; single plants and vines never form a 2x2 block). */
static inline int pt_special_near(const float *obs, const pt_view_t *v, int hidden)
{
    int dx;
    int dy;
    for (dy = -7; dy <= 4; dy++) {
        for (dx = -6; dx <= 6; dx++) {
            float c = pt_tile(obs, v, dx, dy);
            if (pt_feq(c, TR_PROG_TILE_SPECIAL))
                return 1;
            if (hidden && dx < 6 && dy > -7 && pt_feq(c, TR_PROG_TILE_FOLIAGE)
                && pt_feq(pt_tile(obs, v, dx + 1, dy), TR_PROG_TILE_FOLIAGE)
                && pt_feq(pt_tile(obs, v, dx, dy - 1), TR_PROG_TILE_FOLIAGE)
                && pt_feq(pt_tile(obs, v, dx + 1, dy - 1), TR_PROG_TILE_FOLIAGE))
                return 1;
        }
    }
    return 0;
}

/* Liquid in the base room box (dx -4..4, dy -3..1): a station placed there
 * could flood or sit in a pool. */
static inline int pt_liquid_near(const float *obs, const pt_view_t *v)
{
    int dx;
    int dy;
    for (dy = -3; dy <= 1; dy++) {
        for (dx = -4; dx <= 4; dx++) {
            if (pt_is_liquid(pt_tile(obs, v, dx, dy)))
                return 1;
        }
    }
    return 0;
}

/* The side (+1 / -1) with less liquid in view, 10 columns each way. */
static inline int pt_dry_side(const float *obs, const pt_view_t *v)
{
    int dx;
    int dy;
    int n[2] = {0, 0};
    for (dy = -6; dy <= 2; dy++) {
        for (dx = 1; dx <= 10; dx++) {
            n[0] += pt_is_liquid(pt_tile(obs, v, -dx, dy));
            n[1] += pt_is_liquid(pt_tile(obs, v, dx, dy));
        }
    }
    return n[1] <= n[0] ? 1 : -1;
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
    /* Dig watchdog: 500 steps with no new ore and no new depth record (a
     * lake over the shaft, a target out of reach, back-and-forth turns)
     * start a 400-step roam: a committed horizontal tunnel. */
    if (tc->mode == PT_DIG) {
        int32_t depth = (int32_t)lroundf(obs[PT_OBS_PSTATE + 9] * 100.0f);
        if (ore > tc->wd_ore || depth > tc->wd_y + 2) {
            tc->wd_y = depth > tc->wd_y ? depth : tc->wd_y;
            tc->wd_steps = 0;
        } else if (++tc->wd_steps > 500 && tc->roam == 0) {
            /* The ore target steering the stuck dig is given up. */
            if (tc->tgt_valid) {
                tc->ore_black_x[tc->n_ore_black % 16] = tc->tgt_x;
                tc->ore_black_y[tc->n_ore_black % 16] = tc->tgt_y;
                tc->n_ore_black++;
            }
            tc->wd_steps = 0;
            tc->roam = 400;
            tc->commit = 0;
            tc->flip_cooldown = 0;
            pt_flip(tc);
        }
        tc->wd_ore = ore;
    }

    switch (tc->mode) {
    case PT_CHOP: {
        int32_t depth = (int32_t)lroundf(obs[PT_OBS_PSTATE + 9] * 100.0f);
        /* Online DAgger phase sync: if a student already placed a Work Bench
         * or dug underground before hitting wood_target, never label their
         * underground ticks with surface tree-chopping actions. */
        if ((ms & TR_PROG_M_PLACE_BENCH) || depth >= 8 || stone >= 15) {
            tc->mode = PT_DIG;
            tc->idle_steps = 0;
            break;
        }
        /* Trees nearby keep the chop going; only time pressure cuts it
         * short (the 10-wood floor is a last resort for treeless spawns). */
        if (wood >= tc->wood_target
            || (wood >= 50 && frac > 0.30f) || (wood >= 24 && frac > 0.45f)
            || (wood >= 10 && frac > 0.55f)) {
            tc->mode = PT_SURFACE;
            tc->idle_steps = 0;
            break;
        }
        pt_chop(tc, obs, v, act);
        break;
    }
    case PT_SURFACE: {
        int32_t depth = (int32_t)lroundf(obs[PT_OBS_PSTATE + 9] * 100.0f);
        if (depth >= 8 || stone >= 15) {
            tc->mode = PT_DIG;
            tc->idle_steps = 0;
            break;
        }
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
        int bench_near = pt_near(obs, v, TR_PROG_TILE_BENCH);
        int furn_near = pt_near(obs, v, TR_PROG_TILE_FURNACE);
        int bench = pt_mat(obs, PT_BENCH) > 0 || wood >= 10 || bench_near;
        int carried_furn_unplaced = !(ms & TR_PROG_M_PLACE_FURNACE)
            && pt_mat(obs, PT_FURNACE) > 0;
        int ready;
        if (carried_furn_unplaced) {
            /* Student/DAgger state carrying a Furnace (even with 0 wood/bench):
             * clear a 3x2 flat spot and place it immediately to smelt bars. */
            ready = 1;
        } else if (tc->base_visits == 0 && !(ms & TR_PROG_M_CRAFT_FURNACE)) {
            ready = stone >= 20 && can_torch && bench
                && wood >= 4 + ((pt_mat(obs, PT_BENCH) > 0 || bench_near) ? 0 : 10)
                && (ore >= 3 || (pt_mat(obs, PT_BENCH) > 0 && stone >= 70) || frac > 0.65f);
        } else {
            /* Rebuild with the carried/nearby stations once enough Iron/Lead is
             * in hand for the Anvil (5 bars, 3 ore each), or 15 ore of any kind
             * for bars and then the pickaxe. */
            int iron = pt_iron_bars(obs) + pt_iron_ore(obs) / 3;
            int have_anvil_bars = !(ms & TR_PROG_M_CRAFT_ANVIL) && pt_iron_bars(obs) >= 5;
            int have_furn = pt_mat(obs, PT_FURNACE) > 0 || furn_near;
            ready = bench && (have_furn || have_anvil_bars)
                && ((!(ms & TR_PROG_M_CRAFT_ANVIL) && (have_anvil_bars || iron >= 5 || ore >= 15))
                    || ((ms & TR_PROG_M_CRAFT_ANVIL)
                        && (iron >= 10 || ore >= 40 || (frac > 0.80f && iron >= 7))));
        }
        /* A base is never built in chest range of liquid or a chest-class
         * tile (see the craft guard below): dig on to a dry spot. */
        if (!tc->base_done && ready && pt_grounded(obs) && !pt_special_near(obs, v, 1)
            && !pt_liquid_near(obs, v)) {
            tc->mode = PT_BASE;
            tc->room_s = 0;
            tc->place_aim_rot = 0;
            tc->place_total = 0;
            tc->idle_steps = 0;
            tc->base_steps = 0;
            break;
        }
        {
            float life = obs[PT_OBS_PSTATE + 2];
            if (tc->rest < 0)
                tc->rest++; /* cooldown after a rest that timed out */
            else if (tc->rest == 0 && life < 0.35f && pt_grounded(obs) && !pt_in_liquid(obs, v))
                tc->rest = 500;
            if (tc->rest > 0) {
                if (life >= 0.70f || pt_in_liquid(obs, v))
                    tc->rest = 0;
                else if (--tc->rest > 0)
                    break;
                else
                    tc->rest = -300;
            }
        }
        /* Ready but beside liquid (a flooded cave): tunnel away from the
         * wetter side to a dry spot for the base. */
        if (!tc->base_done && ready && tc->roam == 0 && pt_grounded(obs)
            && !pt_in_liquid(obs, v) && pt_liquid_near(obs, v)) {
            tc->dir = pt_dry_side(obs, v);
            tc->roam = 40;
            tc->commit = 0;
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

    /* The hotbar key does nothing mid-swing, and a held use re-swings the
     * old item (a Furnace or Iron Bar placement retried forever, the
     * pickaxe never selected): release use until the swing ends and the
     * wanted slot is the selected one (obs selected slot, swing flag). */
    if (act[2] != TR_PROG_USE_NONE && obs[PT_OBS_PSTATE + 5] > 0.5f
        && (int)lroundf(obs[PT_OBS_PSTATE + 8] * 9.0f) != act[4])
        act[2] = TR_PROG_USE_NONE;
    (void)pt_seen;
    tc->step++;
}

#endif
