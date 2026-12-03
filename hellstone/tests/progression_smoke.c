/*
 * progression_smoke: the early progression spine on tick scenarios
 * (base-v2 and worldgen_scen worlds), driven through the same per-tick
 * path as tick_env (client frame, tape action, Main.DoUpdateInWorld,
 * --player-full 1 --client 1, tile updates on, no arena edits).
 *
 *   progression_smoke --scen DIR [--scen DIR ...] [--ticks 512]
 *
 * Rungs, in order (a tick that fails closed stops the world; a rung whose
 * inputs are missing reports FAIL with the counts):
 *   load            tr_tick_checkpoint_load + tr_tick_sim_load
 *   survive_512t    512 idle ticks at spawn, player alive
 *   chop_wood       Copper Axe on surface trees until 25 Wood (item 9)
 *   mine_stone      Copper Pickaxe on stone/dirt until 20 Stone (item 3)
 *   mine_ore        Copper Pickaxe on a copper/tin/iron/lead ore tile
 *   place_block     place a block (Dirt, Stone or Wood) beside the player
 *   craft_workbench Recipe.FindRecipes + Recipe.Create: Work Bench (36)
 *   place_workbench place the Work Bench (tile 18); adjTile[18] is read
 *                   at the next craft (Player.AdjTiles runs in that phase)
 *   craft_torch     Torch (8) from Gel + Wood
 *   craft_furnace   Furnace (33) at the Work Bench
 *   craft_wood_sword Wooden Sword (24) at the Work Bench
 *
 * Test-harness crutches (printed per world, never inside the tick):
 *   - teleport: the player is moved next to a target tree or stone face by a
 *     position write between ticks (no path finding);
 *   - gel: one Gel (23) is written into an empty inventory slot when the
 *     world has no Gel source the script reaches (the slime fight is not
 *     scripted);
 *   - hotbar: an item that lands outside slots 0-9 is swapped into slot 9
 *     (the inventory UI drag is not a tick input);
 *   - craft: crafting runs the oracle's InvokeCraft phase (player.Craft,
 *     tick_accept's crafting fixtures) between ticks, the way the oracle
 *     harness drives Main.CraftItem; it is not a tape key.
 * A tick that fails closed reports the sim error (the UNIMPLEMENTED site
 * with its C# file and line) as BLOCKED.
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "terraria/client_frame.h"
#include "terraria/item/item.h"
#include "terraria/player/player.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_sim.h"

#define PS_ARENA ((size_t)3 * 1024 * 1024 * 1024)
#define PS_MAX_SCEN 32

enum {
    IT_DIRT = 2, IT_STONE = 3, IT_TORCH = 8, IT_WOOD = 9, IT_IRON_ORE = 11,
    IT_COPPER_ORE = 12, IT_GEL = 23, IT_WOOD_SWORD = 24, IT_FURNACE = 33,
    IT_WORKBENCH = 36, IT_TIN_ORE = 699, IT_LEAD_ORE = 700,
    IT_COPPER_AXE = 3506, IT_COPPER_PICK = 3509
};
enum {
    TL_DIRT = 0, TL_STONE = 1, TL_GRASS = 2, TL_TREE = 5, TL_IRON = 6, TL_COPPER = 7,
    TL_WORKBENCH = 18, TL_TIN = 166, TL_LEAD = 167
};
enum { R_PASS = 1, R_FAIL = 0, R_BLOCKED = -1, R_SKIP = -2 };

enum {
    RG_LOAD, RG_SURVIVE, RG_CHOP, RG_MINE, RG_ORE, RG_PLACE_BLOCK, RG_CRAFT_WB, RG_PLACE_WB,
    RG_CRAFT_TORCH, RG_CRAFT_FURNACE, RG_CRAFT_SWORD, RG_COUNT
};
static const char *const k_rung_name[RG_COUNT] = {
    "load", "survive_512t", "chop_wood", "mine_stone", "mine_ore", "place_block",
    "craft_workbench", "place_workbench", "craft_torch", "craft_furnace",
    "craft_wood_sword"
};

typedef struct {
    int status;
    char detail[400];
} rung_t;

typedef struct {
    tr_tick_sim_t *sim;
    tr_tick_checkpoint_t ck;
    tr_ck_arena_t arena;
    int64_t ticks;
    int teleports;
    int gel_injected;
    int hotbar_swaps;
    int crafts;
    int failed;
} ctx_t;

static rung_t g_rung[RG_COUNT];

static void set_rung(int r, int status, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

#include <stdarg.h>
static void set_rung(int r, int status, const char *fmt, ...)
{
    va_list ap;
    g_rung[r].status = status;
    va_start(ap, fmt);
    vsnprintf(g_rung[r].detail, sizeof(g_rung[r].detail), fmt, ap);
    va_end(ap);
}

static tr_tick_player_t *P(ctx_t *c)
{
    return &c->sim->players[0];
}

/* One tick, tick_env's te_tick order (client frame, tape line, the
 * screen-relative mouse, Main.DoUpdateInWorld, the per-tick pins). */
static int step(ctx_t *c, const tr_tick_action_t *act)
{
    tr_tick_sim_t *sim = c->sim;
    int rc = tr_client_frame_before_tick(sim, 0);
    if (rc == TR_TICK_OK)
        rc = tr_tick_apply_action(sim, act);
    if (rc == TR_TICK_OK) {
        tr_client_frame_after_action(sim, act->mouse_left || act->use,
                                     act->mouse_right || act->interact);
        rc = tr_tick_run_in_world(sim);
    }
    sim->players[0].is_controlled_by_film = 0;
    sim->world.ded_serv = sim->client.on ? 0 : 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    c->ticks++;
    if (rc != TR_TICK_OK)
        c->failed = 1;
    return rc;
}

static void idle_action(ctx_t *c, tr_tick_action_t *a)
{
    tr_tick_player_t *p = P(c);
    tr_tick_action_idle(a);
    a->selected_item = p->selected_item;
    a->mouse_x = (int32_t)(p->position.x + (float)p->width * 0.5f);
    a->mouse_y = (int32_t)(p->position.y + (float)p->height * 0.5f);
}

static int count_item(ctx_t *c, int32_t type)
{
    tr_tick_player_t *p = P(c);
    int i, n = 0;
    for (i = 0; i < 58; i++)
        if (p->inventory[i].type == type && p->inventory[i].stack > 0)
            n += p->inventory[i].stack;
    return n;
}

static int find_slot(ctx_t *c, int32_t type)
{
    tr_tick_player_t *p = P(c);
    int i;
    for (i = 0; i < 58; i++)
        if (p->inventory[i].type == type && p->inventory[i].stack > 0)
            return i;
    return -1;
}

/* Hotbar crutch: an item past slot 9 is swapped into slot 9. */
static int hotbar_slot(ctx_t *c, int32_t type)
{
    tr_tick_player_t *p = P(c);
    int s = find_slot(c, type);
    if (s < 0)
        return -1;
    if (s >= 10) {
        tr_tick_item_t tmp = p->inventory[9];
        p->inventory[9] = p->inventory[s];
        p->inventory[s] = tmp;
        c->hotbar_swaps++;
        s = 9;
    }
    return s;
}

static const tr_world_t *W(ctx_t *c)
{
    return &c->ck.world;
}

static int active(ctx_t *c, int32_t x, int32_t y)
{
    const tr_world_t *w = W(c);
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int type_at(ctx_t *c, int32_t x, int32_t y)
{
    const tr_world_t *w = W(c);
    if (!active(c, x, y))
        return -1;
    return (int)w->tile_type[tr_tile_id(w, x, y)];
}

static int solid(ctx_t *c, int32_t x, int32_t y)
{
    int t = type_at(c, x, y);
    if (t < 0 || t >= 699)
        return 0;
    return c->sim->world.tile_solid[t] && !c->sim->world.tile_solid_top[t];
}

static int liquid(ctx_t *c, int32_t x, int32_t y)
{
    const tr_world_t *w = W(c);
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 1;
    return w->liquid[tr_tile_id(w, x, y)].amount > 0;
}

/* A column where a player can stand with feet on row y (tile y solid, the
 * three rows above free of solid tiles and liquid, two columns wide). */
static int standable(ctx_t *c, int32_t x, int32_t y)
{
    int32_t dx, dy;
    for (dx = 0; dx < 2; dx++) {
        if (!solid(c, x + dx, y))
            return 0;
        for (dy = 1; dy <= 3; dy++)
            if (solid(c, x + dx, y - dy) || liquid(c, x + dx, y - dy))
                return 0;
    }
    return 1;
}

/* Teleport crutch: feet on tile row y at column x (Player.Spawn_SetPosition
 * geometry), velocity zero. */
static void teleport(ctx_t *c, int32_t x, int32_t y)
{
    tr_tick_player_t *p = P(c);
    p->position.x = (float)(x * 16 + 8 - p->width / 2);
    p->position.y = (float)(y * 16 - p->height);
    p->old_position = p->position;
    p->velocity.x = 0.0f;
    p->velocity.y = 0.0f;
    p->fall_start = (int32_t)(p->position.y / 16.0f);
    p->fall_start2 = p->fall_start;
    c->teleports++;
}

static int run_idle(ctx_t *c, int n)
{
    tr_tick_action_t a;
    int i;
    for (i = 0; i < n; i++) {
        idle_action(c, &a);
        if (step(c, &a) != TR_TICK_OK)
            return -1;
    }
    return 0;
}

static int player_tile_x(ctx_t *c)
{
    tr_tick_player_t *p = P(c);
    return (int)((p->position.x + (float)p->width * 0.5f) / 16.0f);
}

static int player_feet_y(ctx_t *c)
{
    tr_tick_player_t *p = P(c);
    return (int)((p->position.y + (float)p->height) / 16.0f);
}

/* Hold use with the item in hotbar slot `slot` aimed at tile (tx, ty) until
 * done() or the budget runs out. Returns ticks used, -1 on a tick error. */
static int use_on_tile(ctx_t *c, int slot, int32_t tx, int32_t ty, int budget,
                       int (*done)(ctx_t *, int32_t, int32_t))
{
    tr_tick_action_t a;
    int i;
    for (i = 0; i < budget; i++) {
        if (done(c, tx, ty))
            return i;
        idle_action(c, &a);
        a.selected_item = slot;
        a.use = 1;
        a.mouse_x = tx * 16 + 8;
        a.mouse_y = ty * 16 + 8;
        if (step(c, &a) != TR_TICK_OK)
            return -1;
    }
    return i;
}

static int tree_gone(ctx_t *c, int32_t x, int32_t y)
{
    return type_at(c, x, y) != TL_TREE;
}

static int tile_gone(ctx_t *c, int32_t x, int32_t y)
{
    return !active(c, x, y);
}

/* Walk toward pixel x for up to n ticks to collect drops, then back. */
static int sweep_pickup(ctx_t *c, int n)
{
    tr_tick_action_t a;
    int i;
    for (i = 0; i < n; i++) {
        idle_action(c, &a);
        a.right = (i / 20) % 2 == 0;
        a.left = !a.right;
        if (step(c, &a) != TR_TICK_OK)
            return -1;
    }
    return run_idle(c, 30);
}

/* The base tile of a tree trunk: type 5 with a non-tree solid tile below. */
static int find_tree(ctx_t *c, int32_t cx, int32_t *bx, int32_t *by, int32_t *stand_x,
                     int32_t *stand_y, const int32_t *skip, int nskip)
{
    int32_t d, y, s;
    const tr_world_t *w = W(c);
    int32_t top = (int32_t)(c->sim->world.world_surface * 0.35);
    int32_t bottom = (int32_t)c->sim->world.world_surface + 20;
    for (d = 0; d < 600; d++) {
        int32_t side;
        for (side = 0; side < 2; side++) {
            int32_t x = side ? cx + d : cx - d;
            int k, skipped = 0;
            if (x < 50 || x >= w->width - 50)
                continue;
            for (k = 0; k < nskip; k++)
                if (skip[k] == x)
                    skipped = 1;
            if (skipped)
                continue;
            for (y = top; y < bottom && y < w->height - 1; y++) {
                if (type_at(c, x, y) != TL_TREE || type_at(c, x, y + 1) == TL_TREE
                    || !solid(c, x, y + 1))
                    continue;
                /* Trunk tiles only (roots and branches have frameX >= 66
                 * or frameY >= 132 in some styles; require a tree above). */
                if (type_at(c, x, y - 1) != TL_TREE)
                    continue;
                for (s = 2; s <= 4; s++) {
                    int32_t sx;
                    for (sx = x - s; sx <= x + s; sx += 2 * s) {
                        int32_t yy;
                        for (yy = y - 2; yy <= y + 3; yy++) {
                            if (standable(c, sx, yy)) {
                                *bx = x;
                                *by = y;
                                *stand_x = sx;
                                *stand_y = yy;
                                return 1;
                            }
                        }
                    }
                }
            }
        }
    }
    return 0;
}

static int is_mine_target(int t)
{
    return t == TL_STONE || t == TL_DIRT || t == TL_GRASS || t == TL_COPPER || t == TL_TIN
        || t == TL_IRON || t == TL_LEAD;
}

/* Tiles the pickaxe could not remove (out of reach, under a tree, ...). */
typedef struct {
    int32_t x[256];
    int32_t y[256];
    int n;
} skip_t;

static int skipped(const skip_t *s, int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < s->n; i++)
        if (s->x[i] == x && s->y[i] == y)
            return 1;
    return 0;
}

/* Nearest mineable tile in a reach box around the player, stone and ore
 * first. */
static int pick_mine_target(ctx_t *c, const skip_t *skip, int32_t *tx, int32_t *ty)
{
    int32_t px = player_tile_x(c), fy = player_feet_y(c);
    int32_t dx, dy;
    int best = 1 << 30, pass;
    for (pass = 0; pass < 2; pass++) {
        for (dx = -3; dx <= 3; dx++) {
            for (dy = -3; dy <= 3; dy++) {
                int32_t x = px + dx, y = fy - 1 + dy;
                int t = type_at(c, x, y);
                int pref = t == TL_STONE || t == TL_COPPER || t == TL_TIN || t == TL_IRON
                    || t == TL_LEAD;
                int d = dx * dx + dy * dy;
                if (!is_mine_target(t) || (pass == 0 && !pref) || skipped(skip, x, y))
                    continue;
                if (d < best) {
                    best = d;
                    *tx = x;
                    *ty = y;
                }
            }
        }
        if (best < (1 << 30))
            return 1;
    }
    return 0;
}

/* A stone floor near the spawn the player can stand on. */
static int find_stone_face(ctx_t *c, int32_t cx, int32_t *sx, int32_t *sy)
{
    const tr_world_t *w = W(c);
    int32_t d, y;
    int32_t top = (int32_t)(c->sim->world.world_surface * 0.35);
    int32_t bottom = (int32_t)c->sim->world.rock_layer + 40;
    for (d = 0; d < 1500; d++) {
        int32_t side;
        for (side = 0; side < 2; side++) {
            int32_t x = side ? cx + d : cx - d;
            if (x < 50 || x >= w->width - 50)
                continue;
            for (y = top; y < bottom && y < w->height - 5; y++) {
                if (type_at(c, x, y) == TL_STONE && type_at(c, x + 1, y) == TL_STONE
                    && type_at(c, x, y + 1) == TL_STONE && standable(c, x, y)) {
                    *sx = x;
                    *sy = y;
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int craft(ctx_t *c, int32_t item, int *gained)
{
    int before = count_item(c, item);
    int rc;
    c->sim->craft_item_id = item;
    rc = tr_tick_phase_run(c->sim, "player.Craft", 0);
    c->sim->craft_item_id = 0;
    c->crafts++;
    *gained = count_item(c, item) - before;
    if (rc != TR_TICK_OK)
        c->failed = 1;
    return rc;
}

static int find_tile_near(ctx_t *c, int type, int r, int32_t *ox, int32_t *oy)
{
    int32_t px = player_tile_x(c), fy = player_feet_y(c);
    int32_t dx, dy;
    for (dy = -r; dy <= r; dy++)
        for (dx = -r; dx <= r; dx++)
            if (type_at(c, px + dx, fy + dy) == type) {
                *ox = px + dx;
                *oy = fy + dy;
                return 1;
            }
    return 0;
}

static int workbench_present(ctx_t *c, int32_t x, int32_t y)
{
    int32_t ox, oy;
    (void)x;
    (void)y;
    return find_tile_near(c, TL_WORKBENCH, 8, &ox, &oy);
}

static int placed_block(ctx_t *c, int32_t x, int32_t y)
{
    return active(c, x, y);
}

static void blocked(ctx_t *c, int r)
{
    set_rung(r, R_BLOCKED, "tick rc after %lld ticks: %s", (long long)c->ticks,
             c->sim->err[0] ? c->sim->err : "(no message)");
}

static int rung_chop(ctx_t *c)
{
    int32_t skip[16];
    int nskip = 0, trees = 0, ticks = 0;
    int wood0 = count_item(c, IT_WOOD);
    int slot = hotbar_slot(c, IT_COPPER_AXE);
    int32_t home = player_tile_x(c);
    if (slot < 0) {
        set_rung(RG_CHOP, R_FAIL, "no Copper Axe (3506) in inventory");
        return -1;
    }
    while (count_item(c, IT_WOOD) < 25 && nskip < 12) {
        int32_t bx, by, sx, sy;
        int used;
        if (!find_tree(c, home, &bx, &by, &sx, &sy, skip, nskip))
            break;
        skip[nskip++] = bx;
        teleport(c, sx, sy);
        if (run_idle(c, 10) != 0) { blocked(c, RG_CHOP); return -1; }
        used = use_on_tile(c, slot, bx, by, 900, tree_gone);
        if (used < 0) { blocked(c, RG_CHOP); return -1; }
        ticks += used;
        if (!tree_gone(c, bx, by))
            continue;
        trees++;
        if (sweep_pickup(c, 160) != 0) { blocked(c, RG_CHOP); return -1; }
    }
    if (count_item(c, IT_WOOD) > wood0)
        set_rung(RG_CHOP, count_item(c, IT_WOOD) >= 25 ? R_PASS : R_FAIL,
                 "wood %d -> %d from %d trees (%d tries), %d use ticks", wood0,
                 count_item(c, IT_WOOD), trees, nskip, ticks);
    else
        set_rung(RG_CHOP, R_FAIL, "no wood picked up (%d trees cut, %d tries)", trees, nskip);
    return g_rung[RG_CHOP].status == R_PASS ? 0 : -1;
}

static int rung_mine(ctx_t *c, int *ore_out)
{
    int32_t sx, sy;
    int stone0 = count_item(c, IT_STONE), dirt0 = count_item(c, IT_DIRT);
    int ore0 = count_item(c, IT_COPPER_ORE) + count_item(c, IT_TIN_ORE)
        + count_item(c, IT_IRON_ORE) + count_item(c, IT_LEAD_ORE);
    int slot = hotbar_slot(c, IT_COPPER_PICK);
    int tiles = 0, budget = 8000, used_total = 0, relocs = 0;
    static skip_t skip;
    skip.n = 0;
    if (slot < 0) {
        set_rung(RG_MINE, R_FAIL, "no Copper Pickaxe (3509) in inventory");
        return -1;
    }
    if (!find_stone_face(c, player_tile_x(c), &sx, &sy)) {
        set_rung(RG_MINE, R_FAIL, "no standable stone floor found");
        return -1;
    }
    teleport(c, sx, sy);
    if (run_idle(c, 10) != 0) { blocked(c, RG_MINE); return -1; }
    while (count_item(c, IT_STONE) < 20 && used_total < budget && relocs < 8) {
        int32_t tx, ty;
        int used;
        if (!pick_mine_target(c, &skip, &tx, &ty)) {
            relocs++;
            if (!find_stone_face(c, sx + 12 * relocs, &sx, &sy))
                break;
            teleport(c, sx, sy);
            if (run_idle(c, 10) != 0) { blocked(c, RG_MINE); return -1; }
            continue;
        }
        used = use_on_tile(c, slot, tx, ty, 300, tile_gone);
        if (used < 0) { blocked(c, RG_MINE); return -1; }
        used_total += used + 1;
        if (tile_gone(c, tx, ty)) {
            tiles++;
        } else if (skip.n < 256) {
            skip.x[skip.n] = tx;
            skip.y[skip.n] = ty;
            skip.n++;
        }
        if (run_idle(c, 4) != 0) { blocked(c, RG_MINE); return -1; }
    }
    if (run_idle(c, 60) != 0) { blocked(c, RG_MINE); return -1; }
    *ore_out = count_item(c, IT_COPPER_ORE) + count_item(c, IT_TIN_ORE)
        + count_item(c, IT_IRON_ORE) + count_item(c, IT_LEAD_ORE) - ore0;
    set_rung(RG_MINE, count_item(c, IT_STONE) >= 20 ? R_PASS : R_FAIL,
             "stone %d -> %d, dirt %d -> %d, ore +%d, %d tiles mined in %d use ticks",
             stone0, count_item(c, IT_STONE), dirt0, count_item(c, IT_DIRT), *ore_out, tiles,
             used_total);
    return g_rung[RG_MINE].status == R_PASS ? 0 : -1;
}

static int ore_count(ctx_t *c)
{
    return count_item(c, IT_COPPER_ORE) + count_item(c, IT_TIN_ORE)
        + count_item(c, IT_IRON_ORE) + count_item(c, IT_LEAD_ORE);
}

/* The nearest copper/tin/iron/lead ore tile above rockLayer + 150 with a
 * standable spot within three tiles: teleport there and mine it. */
static int rung_ore(ctx_t *c)
{
    const tr_world_t *w = W(c);
    int32_t cx = (int32_t)c->sim->world.spawn_tile_x;
    int32_t top = (int32_t)(c->sim->world.world_surface * 0.35);
    int32_t bottom = (int32_t)c->sim->world.rock_layer + 150;
    int slot = hotbar_slot(c, IT_COPPER_PICK);
    int32_t d, y, tries = 0;
    int ore0 = ore_count(c);
    if (slot < 0) {
        set_rung(RG_ORE, R_FAIL, "no Copper Pickaxe");
        return -1;
    }
    for (d = 0; d < 1200 && tries < 6; d++) {
        int32_t side;
        for (side = 0; side < 2 && tries < 6; side++) {
            int32_t x = side ? cx + d : cx - d;
            if (x < 60 || x >= w->width - 60)
                continue;
            for (y = top; y < bottom && y < w->height - 5 && tries < 6; y++) {
                int t = type_at(c, x, y);
                int32_t sx, sy;
                int found = 0, used;
                if (t != TL_COPPER && t != TL_TIN && t != TL_IRON && t != TL_LEAD)
                    continue;
                for (sx = x - 3; sx <= x + 3 && !found; sx++)
                    for (sy = y - 1; sy <= y + 3 && !found; sy++)
                        if (standable(c, sx, sy))
                            found = 1;
                if (!found)
                    continue;
                sx--;
                sy--;
                tries++;
                teleport(c, sx, sy);
                if (run_idle(c, 10) != 0) { blocked(c, RG_ORE); return -1; }
                used = use_on_tile(c, slot, x, y, 400, tile_gone);
                if (used < 0) { blocked(c, RG_ORE); return -1; }
                if (run_idle(c, 60) != 0) { blocked(c, RG_ORE); return -1; }
                if (ore_count(c) > ore0) {
                    set_rung(RG_ORE, R_PASS, "ore tile %d at (%d,%d) mined in %d ticks, ore items %d -> %d",
                             t, (int)x, (int)y, used, ore0, ore_count(c));
                    return 0;
                }
            }
        }
    }
    set_rung(RG_ORE, R_FAIL, "%d ore tiles tried, ore items %d -> %d", (int)tries, ore0,
             ore_count(c));
    return -1;
}

/* The nth empty spot beside the player with solid tiles under it. */
static int place_spot_nth(ctx_t *c, int width, int nth, int32_t *ox, int32_t *oy)
{
    static const int32_t offs[] = { 2, -3, 3, -4, 4, -5 };
    int32_t px = player_tile_x(c), fy = player_feet_y(c);
    size_t i;
    int32_t dy;
    for (dy = 0; dy <= 1; dy++) {
        for (i = 0; i < sizeof(offs) / sizeof(offs[0]); i++) {
            int32_t x = px + offs[i], y = fy - 1 + dy, k, ok = 1;
            for (k = 0; k < width; k++)
                if (active(c, x + k, y) || !solid(c, x + k, y + 1) || liquid(c, x + k, y))
                    ok = 0;
            if (ok && nth-- == 0) {
                *ox = x;
                *oy = y;
                return 1;
            }
        }
    }
    return 0;
}

static int place_spot(ctx_t *c, int width, int32_t *ox, int32_t *oy)
{
    return place_spot_nth(c, width, 0, ox, oy);
}

/* A flat surface spot near the spawn: the player stands at (x, y) and the
 * floor continues two to five tiles to the right, free above. */
static int find_build_site(ctx_t *c, int32_t cx, int32_t *sx, int32_t *sy)
{
    const tr_world_t *w = W(c);
    int32_t d, y;
    int32_t top = (int32_t)(c->sim->world.world_surface * 0.35);
    int32_t bottom = (int32_t)c->sim->world.world_surface + 10;
    for (d = 0; d < 800; d++) {
        int32_t side;
        for (side = 0; side < 2; side++) {
            int32_t x = side ? cx + d : cx - d, k;
            int ok;
            if (x < 50 || x >= w->width - 60)
                continue;
            for (y = top; y < bottom && y < w->height - 5; y++) {
                if (!standable(c, x, y))
                    continue;
                ok = 1;
                for (k = 2; k <= 5 && ok; k++)
                    if (active(c, x + k, y - 1) || active(c, x + k, y - 2)
                        || !solid(c, x + k, y) || liquid(c, x + k, y - 1))
                        ok = 0;
                if (ok) {
                    *sx = x;
                    *sy = y;
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int rung_place_block(ctx_t *c)
{
    int32_t item = count_item(c, IT_DIRT) > 0 ? IT_DIRT
        : count_item(c, IT_STONE) > 20 ? IT_STONE : IT_WOOD;
    int slot = hotbar_slot(c, item);
    int32_t x, y;
    int used, before;
    if (slot < 0) {
        set_rung(RG_PLACE_BLOCK, R_FAIL, "no block item to place");
        return -1;
    }
    if (!place_spot(c, 1, &x, &y)) {
        set_rung(RG_PLACE_BLOCK, R_FAIL, "no free spot beside the player");
        return -1;
    }
    before = count_item(c, item);
    used = use_on_tile(c, slot, x, y, 120, placed_block);
    if (used < 0) { blocked(c, RG_PLACE_BLOCK); return -1; }
    if (run_idle(c, 20) != 0) { blocked(c, RG_PLACE_BLOCK); return -1; }
    set_rung(RG_PLACE_BLOCK, active(c, x, y) && count_item(c, item) == before - 1 ? R_PASS : R_FAIL,
             "item %d at (%d,%d): tile %d, stack %d -> %d", (int)item, (int)x, (int)y,
             type_at(c, x, y), before, count_item(c, item));
    return g_rung[RG_PLACE_BLOCK].status == R_PASS ? 0 : -1;
}

static int rung_craft(ctx_t *c, int r, int32_t item, int want)
{
    int gained = 0;
    int rc = craft(c, item, &gained);
    if (rc != TR_TICK_OK) {
        set_rung(r, R_BLOCKED, "player.Craft item %d: %s", (int)item, c->sim->err);
        return -1;
    }
    {
        int s = find_slot(c, item);
        set_rung(r, gained >= want ? R_PASS : R_FAIL,
                 "item %d +%d prefix %d (wood %d stone %d gel %d torch %d, adjTile[18]=%d)",
                 (int)item, gained, s >= 0 ? (int)P(c)->inventory[s].prefix : -1,
                 count_item(c, IT_WOOD), count_item(c, IT_STONE), count_item(c, IT_GEL),
                 count_item(c, IT_TORCH), (int)P(c)->adj_tile[TL_WORKBENCH]);
    }
    return gained >= want ? 0 : -1;
}

static int rung_place_workbench(ctx_t *c)
{
    int slot = hotbar_slot(c, IT_WORKBENCH);
    int32_t x, y, wx = 0, wy = 0;
    int used, nth, tries = 0;
    if (slot < 0) {
        set_rung(RG_PLACE_WB, R_FAIL, "no Work Bench in inventory");
        return -1;
    }
    for (nth = 0; nth < 8 && !find_tile_near(c, TL_WORKBENCH, 8, &wx, &wy); nth++) {
        if (!place_spot_nth(c, 2, nth, &x, &y))
            break;
        tries++;
        used = use_on_tile(c, slot, x, y, 60, workbench_present);
        if (used < 0) { blocked(c, RG_PLACE_WB); return -1; }
        if (run_idle(c, 20) != 0) { blocked(c, RG_PLACE_WB); return -1; }
    }
    if (!find_tile_near(c, TL_WORKBENCH, 8, &wx, &wy)) {
        set_rung(RG_PLACE_WB, R_FAIL, "%d spots tried, no tile 18 placed", tries);
        return -1;
    }
    /* Player.AdjTiles runs inside the craft phase (InvokeCraft), so
     * adjTile[18] is proven by the next craft, not here. */
    set_rung(RG_PLACE_WB, count_item(c, IT_WORKBENCH) == 0 ? R_PASS : R_FAIL,
             "tile 18 at (%d,%d), workbench items left %d", (int)wx, (int)wy,
             count_item(c, IT_WORKBENCH));
    return g_rung[RG_PLACE_WB].status == R_PASS ? 0 : -1;
}

static void inject_gel(ctx_t *c)
{
    tr_tick_player_t *p = P(c);
    int i;
    for (i = 10; i < 50; i++) {
        if (p->inventory[i].type == 0 || p->inventory[i].stack <= 0) {
            tr_tick_item_t it;
            if (tr_item_set_defaults(c->sim, &it, IT_GEL) != TR_TICK_OK)
                return;
            it.stack = 1;
            p->inventory[i] = it;
            c->gel_injected = 1;
            return;
        }
    }
}

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* tick_env pin_identity + te_setup with --player-full 1 --client 1. */
static int setup(ctx_t *c)
{
    tr_tick_sim_t *sim = c->sim;
    int32_t pi, fi;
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
    for (pi = 0; pi < c->ck.players.count; pi++) {
        tr_ck_value_t *obj;
        if (tr_tick_player_pool_decode(&c->ck, pi) != TR_CK_OK)
            return -1;
        obj = &c->ck.players.objects[pi];
        if (obj->kind != TR_CK_KIND_OBJECT)
            continue;
        for (fi = 0; fi < obj->n; fi++) {
            if (obj->u.object.names[fi]
                && strcmp(obj->u.object.names[fi], "releaseUseItem") == 0
                && obj->u.object.fields[fi].kind == TR_CK_KIND_BOOL
                && !obj->u.object.fields[fi].b) {
                obj->u.object.fields[fi].b = 1;
                c->ck.player_tree_edited[pi] = 1;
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
        return -1;
    return 0;
}

static int run_world(const char *scen, int idle_ticks)
{
    static ctx_t cx;
    ctx_t *c = &cx;
    void *mem;
    char err[512];
    int rc, r, ore = 0;
    double t0 = now_s(), t_load;
    tr_tick_player_t *p;

    memset(g_rung, 0, sizeof(g_rung));
    for (r = 0; r < RG_COUNT; r++)
        set_rung(r, R_SKIP, "not reached");
    mem = malloc(PS_ARENA);
    c->sim = (tr_tick_sim_t *)calloc(1, sizeof(*c->sim));
    if (!mem || !c->sim)
        return 2;
    tr_ck_arena_init(&c->arena, mem, PS_ARENA);
    tr_tick_checkpoint_init(&c->ck);
    tr_tick_sim_init(c->sim);
    err[0] = 0;
    rc = tr_tick_checkpoint_load(scen, &c->arena, &c->ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        set_rung(RG_LOAD, R_FAIL, "checkpoint load rc=%d %s", rc, err);
        goto report;
    }
    rc = tr_tick_sim_load(c->sim, &c->ck);
    if (rc != TR_TICK_OK) {
        set_rung(RG_LOAD, R_FAIL, "sim load %s", c->sim->err);
        goto report;
    }
    if (c->sim->player_count < 1 || !c->sim->players[0].active || setup(c) != 0) {
        set_rung(RG_LOAD, R_FAIL, "no local player or setup failed: %s", c->sim->err);
        goto report;
    }
    p = P(c);
    t_load = now_s() - t0;
    set_rung(RG_LOAD, R_PASS,
             "spawn (%d,%d) player (%.0f,%.0f) surface %.0f rock %.0f chests %d tiles %.12s "
             "load %.2fs",
             (int)c->sim->world.spawn_tile_x, (int)c->sim->world.spawn_tile_y,
             (double)p->position.x, (double)p->position.y, c->sim->world.world_surface,
             c->sim->world.rock_layer, (int)c->sim->chest.used,
             c->ck.section_hex[TR_TICK_SEC_TILES], t_load);

    {
        double ts = now_s();
        if (run_idle(c, idle_ticks) != 0) {
            blocked(c, RG_SURVIVE);
            goto report;
        }
        set_rung(RG_SURVIVE, !p->dead && p->stat_life > 0 ? R_PASS : R_FAIL,
                 "%d ticks, life %d/%d, %.0f ticks/s", idle_ticks, (int)p->stat_life,
                 (int)p->stat_life_max2, (double)idle_ticks / (now_s() - ts));
        if (g_rung[RG_SURVIVE].status != R_PASS)
            goto report;
    }
    if (rung_chop(c) != 0 && c->failed)
        goto report;
    if (rung_mine(c, &ore) != 0 && c->failed)
        goto report;
    if (rung_ore(c) != 0 && c->failed)
        goto report;
    {
        int32_t bx, by;
        if (find_build_site(c, (int32_t)c->sim->world.spawn_tile_x, &bx, &by)) {
            teleport(c, bx, by);
            if (run_idle(c, 10) != 0) {
                blocked(c, RG_PLACE_BLOCK);
                goto report;
            }
        }
    }
    if (rung_place_block(c) != 0 && c->failed)
        goto report;
    if (count_item(c, IT_WOOD) >= 10) {
        if (rung_craft(c, RG_CRAFT_WB, IT_WORKBENCH, 1) != 0 && c->failed)
            goto report;
    } else {
        set_rung(RG_CRAFT_WB, R_FAIL, "wood %d < 10", count_item(c, IT_WOOD));
    }
    if (g_rung[RG_CRAFT_WB].status == R_PASS && rung_place_workbench(c) != 0 && c->failed)
        goto report;
    if (count_item(c, IT_GEL) <= 0)
        inject_gel(c);
    if (count_item(c, IT_WOOD) >= 1 && count_item(c, IT_GEL) >= 1) {
        if (rung_craft(c, RG_CRAFT_TORCH, IT_TORCH, 3) != 0 && c->failed)
            goto report;
    } else {
        set_rung(RG_CRAFT_TORCH, R_FAIL, "wood %d gel %d", count_item(c, IT_WOOD),
                 count_item(c, IT_GEL));
    }
    if (g_rung[RG_PLACE_WB].status == R_PASS) {
        if (count_item(c, IT_STONE) >= 20 && count_item(c, IT_WOOD) >= 4
            && count_item(c, IT_TORCH) >= 3) {
            if (rung_craft(c, RG_CRAFT_FURNACE, IT_FURNACE, 1) != 0 && c->failed)
                goto report;
        } else {
            set_rung(RG_CRAFT_FURNACE, R_FAIL, "needs stone 20 wood 4 torch 3, has %d %d %d",
                     count_item(c, IT_STONE), count_item(c, IT_WOOD), count_item(c, IT_TORCH));
        }
        if (count_item(c, IT_WOOD) >= 7)
            (void)rung_craft(c, RG_CRAFT_SWORD, IT_WOOD_SWORD, 1);
        else
            set_rung(RG_CRAFT_SWORD, R_FAIL, "wood %d < 7", count_item(c, IT_WOOD));
    }

report:
    printf("WORLD %s ticks=%lld wall_s=%.1f crutches: teleports=%d gel_injected=%d "
           "hotbar_swaps=%d craft_phase_calls=%d\n",
           scen, (long long)c->ticks, now_s() - t0, c->teleports, c->gel_injected,
           c->hotbar_swaps, c->crafts);
    for (r = 0; r < RG_COUNT; r++) {
        const char *s = g_rung[r].status == R_PASS ? "PASS"
            : g_rung[r].status == R_FAIL ? "FAIL"
            : g_rung[r].status == R_BLOCKED ? "BLOCKED" : "SKIP";
        printf("  %-17s %-7s %s\n", k_rung_name[r], s, g_rung[r].detail);
    }
    {
        int code = 0;
        printf("FUNNEL %s", scen);
        for (r = 0; r < RG_COUNT; r++) {
            printf(" %s=%s", k_rung_name[r],
                   g_rung[r].status == R_PASS ? "P" : g_rung[r].status == R_FAIL ? "F"
                   : g_rung[r].status == R_BLOCKED ? "B" : "-");
            if (g_rung[r].status != R_PASS)
                code = 1;
        }
        printf("\n");
        fflush(stdout);
        return code;
    }
}

int main(int argc, char **argv)
{
    const char *scen[PS_MAX_SCEN];
    int n = 0, i, ticks = 512, worst = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--scen") == 0 && i + 1 < argc && n < PS_MAX_SCEN) {
            scen[n++] = argv[++i];
        } else if (strcmp(argv[i], "--ticks") == 0 && i + 1 < argc) {
            ticks = atoi(argv[++i]);
        } else {
            fprintf(stderr, "usage: progression_smoke --scen DIR [--scen DIR ...] "
                            "[--ticks N]\n");
            return 2;
        }
    }
    if (n == 0) {
        fprintf(stderr, "progression_smoke: give at least one --scen DIR\n");
        return 2;
    }
    /* One forked child per world, all at once: each loads its own
     * checkpoint, so no state crosses worlds. */
    {
        pid_t pids[PS_MAX_SCEN];
        for (i = 0; i < n; i++) {
            pids[i] = fork();
            if (pids[i] == 0) {
                char path[64];
                FILE *f;
                snprintf(path, sizeof(path), "/tmp/progression_smoke.%d.%d", (int)getppid(), i);
                f = freopen(path, "w", stdout);
                if (!f)
                    _exit(2);
                _exit(run_world(scen[i], ticks));
            }
        }
        for (i = 0; i < n; i++) {
            int st = 0;
            char path[64];
            char line[1024];
            FILE *f;
            waitpid(pids[i], &st, 0);
            snprintf(path, sizeof(path), "/tmp/progression_smoke.%d.%d", (int)getpid(), i);
            f = fopen(path, "r");
            if (f) {
                while (fgets(line, sizeof(line), f))
                    fputs(line, stdout);
                fclose(f);
                remove(path);
            }
            if (!WIFEXITED(st))
                worst = 2;
            else if (WEXITSTATUS(st) > worst)
                worst = WEXITSTATUS(st);
        }
    }
    return worst;
}
