/*
 * luminite_play: live interactive playable C Terraria 1.4.4.9 client
 * powered directly by the bit-exact hellstone C tick + real Terraria
 * sprite atlas (sprites.atlas).
 *
 * Compiles cleanly on Linux and macOS Apple Silicon (SDL2 / sdl2-compat),
 * and supports --headless-frames N --dump-png PATH for automated smoke
 * tests without creating a window.
 *
 * Controls:
 *   A / D (Arrows)   Move left / right
 *   W / Space (Up)   Jump
 *   S (Down)         Drop through platforms
 *   Mouse            Aim in world pixels
 *   Left-click hold  Use held item (chop / mine / attack / place)
 *   Right-click      Interact (door / chest / tile)
 *   1..9, 0 / Wheel  Select hotbar slot 0..9
 *   C                Quick-craft next available progression recipe
 *   F3               Toggle debug/parity HUD
 *   R                Reset world
 *   Esc              Quit cleanly
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#if LUMINITE_WITH_SDL
#include <SDL.h>
#endif

#include "terraria/client_frame.h"
#include "terraria/item/item.h"
#include "terraria/player/player.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/recipes.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_profile.h"
#include "terraria/tick_sim.h"
#include "terraria/world/ambient_wind.h"

#include "render.h"

#define PLAY_ARENA_BYTES ((size_t)2 * 1024 * 1024 * 1024)
#define PLAY_DUMMY_CRAFT_ID 999999

typedef struct {
    const char *scenario;
    const char *atlas;
    const char *dump_png;
    const char *headless_ui;
    int width;
    int height;
    int scale;
    int client;
    int ui_enabled;
    int show_f3;
    int show_minimap;
    int audio_enabled;
    int headless_frames;
    int headless_static;
    int has_cam_override;
    float cam_x_override;
    float cam_y_override;
} play_cfg_t;

typedef struct {
    void *mem;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t *ck;
    tr_tick_sim_t *sim;
    tr_tick_profile_t prof;
    int tick;
} play_world_t;

typedef struct {
    int32_t item_id;
    const char *name;
    int is_armor;
    int armor_slot; /* 0 head, 1 body, 2 legs */
    int want_max;   /* skip if player already carries >= want_max (0 = always) */
} craft_entry_t;

/* Progression recipe order:
 * Work Bench -> Torch -> Sword -> Bow -> Furnace -> Metal Bar -> Anvil
 * -> Pickaxe -> Armor (plus Arrows/Platforms fallback). */
static const craft_entry_t k_craft_chain[] = {
    {36,   "Work Bench",          0, -1, 1},
    {8,    "Torch",               0, -1, 20},
    {24,   "Wooden Sword",        0, -1, 1},
    {39,   "Wooden Bow",          0, -1, 1},
    {33,   "Furnace",             0, -1, 1},
    {22,   "Iron Bar",            0, -1, 0},
    {704,  "Lead Bar",            0, -1, 0},
    {21,   "Silver Bar",          0, -1, 0},
    {705,  "Tungsten Bar",        0, -1, 0},
    {19,   "Gold Bar",            0, -1, 0},
    {706,  "Platinum Bar",        0, -1, 0},
    {20,   "Copper Bar",          0, -1, 0},
    {703,  "Tin Bar",             0, -1, 0},
    {35,   "Iron Anvil",          0, -1, 1},
    {716,  "Lead Anvil",          0, -1, 1},
    {1,    "Iron Pickaxe",        0, -1, 1},
    {3497, "Lead Pickaxe",        0, -1, 1},
    {3515, "Silver Pickaxe",      0, -1, 1},
    {3491, "Tungsten Pickaxe",    0, -1, 1},
    {3521, "Gold Pickaxe",        0, -1, 1},
    {3485, "Platinum Pickaxe",    0, -1, 1},
    /* Wood & metal armor (head=0, body=1, legs=2) */
    {727,  "Wood Helmet",         1, 0, 1},
    {728,  "Wood Breastplate",    1, 1, 1},
    {729,  "Wood Greaves",        1, 2, 1},
    {89,   "Copper Helmet",       1, 0, 1},
    {80,   "Copper Chainmail",    1, 1, 1},
    {76,   "Copper Greaves",      1, 2, 1},
    {687,  "Tin Helmet",          1, 0, 1},
    {688,  "Tin Chainmail",       1, 1, 1},
    {689,  "Tin Greaves",         1, 2, 1},
    {90,   "Iron Helmet",         1, 0, 1},
    {81,   "Iron Chainmail",      1, 1, 1},
    {77,   "Iron Greaves",        1, 2, 1},
    {690,  "Lead Helmet",         1, 0, 1},
    {691,  "Lead Chainmail",      1, 1, 1},
    {692,  "Lead Greaves",        1, 2, 1},
    {91,   "Silver Helmet",       1, 0, 1},
    {82,   "Silver Chainmail",    1, 1, 1},
    {78,   "Silver Greaves",      1, 2, 1},
    {693,  "Tungsten Helmet",     1, 0, 1},
    {694,  "Tungsten Chainmail",  1, 1, 1},
    {695,  "Tungsten Greaves",    1, 2, 1},
    {92,   "Gold Helmet",         1, 0, 1},
    {83,   "Gold Chainmail",      1, 1, 1},
    {79,   "Gold Greaves",        1, 2, 1},
    {696,  "Platinum Helmet",     1, 0, 1},
    {697,  "Platinum Chainmail",  1, 1, 1},
    {698,  "Platinum Greaves",    1, 2, 1},
    {40,   "Wooden Arrow",        0, -1, 0},
    {94,   "Wood Platform",       0, -1, 0}
};

static double play_now_s(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int count_inv_item(const tr_tick_player_t *p, int32_t item_id)
{
    int i, n = 0;
    for (i = 0; i < 58; i++) {
        if (p->inventory[i].type == item_id && p->inventory[i].stack > 0)
            n += p->inventory[i].stack;
    }
    return n;
}

static int armor_slot_covered(const tr_tick_player_t *p, int slot)
{
    if (slot < 0 || slot >= 3)
        return 0;
    return (p->armor_type[slot] > 0 && p->armor_stack[slot] > 0) ? 1 : 0;
}

static int recipe_is_available(const tr_tick_sim_t *sim, int32_t item_id)
{
    int32_t i;
    for (i = 0; i < sim->world.num_available_recipes; i++) {
        int32_t ri = sim->world.available_recipe[i];
        if (ri >= 0 && ri < TR_RECIPES_COUNT
            && tr_recipes_create_item_type(ri) == item_id)
            return 1;
    }
    return 0;
}

static void refresh_recipes(tr_tick_sim_t *sim)
{
    sim->craft_item_id = PLAY_DUMMY_CRAFT_ID;
    (void)tr_tick_player_craft(sim, 0);
    sim->craft_item_id = 0;
}

static const craft_entry_t *pick_next_craft(const tr_tick_sim_t *sim)
{
    const tr_tick_player_t *p = &sim->players[0];
    size_t k;
    size_t n = sizeof(k_craft_chain) / sizeof(k_craft_chain[0]);
    for (k = 0; k < n; k++) {
        const craft_entry_t *e = &k_craft_chain[k];
        if (e->is_armor && armor_slot_covered(p, e->armor_slot))
            continue;
        if (e->want_max > 0 && count_inv_item(p, e->item_id) >= e->want_max)
            continue;
        if (recipe_is_available(sim, e->item_id))
            return e;
    }
    return NULL;
}

#if LUMINITE_WITH_SDL
static int do_quick_craft(tr_tick_sim_t *sim, char *toast, size_t toast_cap)
{
    const craft_entry_t *e;
    int rc;

    refresh_recipes(sim);
    e = pick_next_craft(sim);
    if (!e) {
        snprintf(toast, toast_cap, "No progression recipe ready yet");
        return 0;
    }
    sim->craft_item_id = e->item_id;
    rc = tr_tick_player_craft(sim, 0);
    sim->craft_item_id = 0;
    if (rc != TR_TICK_OK) {
        snprintf(toast, toast_cap, "Craft failed: %.120s", sim->err);
        return 0;
    }
    /* Refresh available recipes after crafting so HUD reflects new state. */
    refresh_recipes(sim);
    snprintf(toast, toast_cap, "Crafted %s (id=%d) via Recipe.Create!", e->name, (int)e->item_id);
    return 1;
}
#endif

static void fill_hud_milestones(const tr_tick_sim_t *sim, pr_hud_info_t *h)
{
    const tr_tick_player_t *p = &sim->players[0];
    const craft_entry_t *next;
    int k;

    h->wood = count_inv_item(p, 9);
    h->stone = count_inv_item(p, 3);
    h->ore = count_inv_item(p, 11) + count_inv_item(p, 12) + count_inv_item(p, 13)
             + count_inv_item(p, 14) + count_inv_item(p, 699) + count_inv_item(p, 700)
             + count_inv_item(p, 701) + count_inv_item(p, 702);
    h->bars = count_inv_item(p, 19) + count_inv_item(p, 20) + count_inv_item(p, 21)
              + count_inv_item(p, 22) + count_inv_item(p, 703) + count_inv_item(p, 704)
              + count_inv_item(p, 705) + count_inv_item(p, 706);
    h->has_wb = (count_inv_item(p, 36) > 0 || p->adj_tile[18]) ? 1 : 0;
    h->has_furnace = (count_inv_item(p, 33) > 0 || p->adj_tile[17]) ? 1 : 0;
    h->has_anvil = (count_inv_item(p, 35) > 0 || count_inv_item(p, 716) > 0 || p->adj_tile[16]) ? 1 : 0;
    h->armor_pieces = 0;
    for (k = 0; k < 3; k++)
        if (armor_slot_covered(p, k))
            h->armor_pieces++;
    next = pick_next_craft(sim);
    h->next_craft_name = next ? next->name : NULL;
}

static void world_destroy(play_world_t *pw)
{
    if (!pw)
        return;
    if (pw->sim) {
        pw->sim->profile = NULL;
        tr_tick_sim_free_pools(pw->sim);
        free(pw->sim);
        pw->sim = NULL;
    }
    if (pw->ck) {
        tr_tick_checkpoint_release(pw->ck);
        free(pw->ck);
        pw->ck = NULL;
    }
    free(pw->mem);
    pw->mem = NULL;
    pw->tick = 0;
}

static int world_load(play_world_t *pw, const char *scenario, int client)
{
    char err[512];
    int rc;
    int32_t i;

    world_destroy(pw);
    memset(pw, 0, sizeof(*pw));
    tr_tick_profile_reset(&pw->prof);

    pw->mem = malloc(PLAY_ARENA_BYTES);
    pw->ck = (tr_tick_checkpoint_t *)calloc(1, sizeof(*pw->ck));
    pw->sim = (tr_tick_sim_t *)calloc(1, sizeof(*pw->sim));
    if (!pw->mem || !pw->ck || !pw->sim) {
        fprintf(stderr, "luminite_play: out of memory allocating world\n");
        world_destroy(pw);
        return -1;
    }
    tr_ck_arena_init(&pw->arena, pw->mem, PLAY_ARENA_BYTES);
    tr_tick_checkpoint_init(pw->ck);
    tr_tick_sim_init(pw->sim);

    err[0] = '\0';
    rc = tr_tick_checkpoint_load(scenario, &pw->arena, pw->ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "luminite_play: load %s failed rc=%d: %s\n", scenario, rc, err);
        world_destroy(pw);
        return -1;
    }
    if (tr_tick_sim_load(pw->sim, pw->ck) != TR_TICK_OK) {
        fprintf(stderr, "luminite_play: sim load failed: %s\n", pw->sim->err);
        world_destroy(pw);
        return -1;
    }
    tr_tick_sim_repair_projectile_damage_types(pw->sim);
    memset(&pw->sim->bestiary, 0, sizeof(pw->sim->bestiary));
    tr_ambient_wind_start(pw->sim);
    pw->sim->scene_scan_cache = 1;
    pw->sim->waterfall_lights = 1;
    pw->sim->client_skies = 1;
    pw->sim->main_rand.verify = 0;
    pw->sim->gen_rand.verify = 0;
    pw->sim->main_rand.calls = NULL;
    pw->sim->gen_rand.calls = NULL;
    pw->sim->world.ded_serv = client ? 0 : 1;
    pw->sim->world.net_mode = 0;
    pw->sim->world.game_menu = 0;
    pw->sim->world.my_player = 0;
    pw->sim->world.wave_quality = 0;
    pw->sim->world.use_heat_distortion = 0;
    pw->sim->world.use_storm_effects = 0;
    pw->sim->server_cosmetics = client ? 0 : 1;
    pw->sim->player_update_full = 1;
    for (i = 0; i < pw->sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++)
        pw->sim->players[i].release_use_item = 1;
    pw->sim->world.ignore_errors = 0;
    pw->sim->world.show_item_text = 0;
    pw->sim->rl_liquid_radius = 0;
    pw->sim->rl_skip_dust = 0;
    pw->sim->rl_skip_dirty = 0;
    if (client) {
        rc = tr_client_frame_start(pw->sim);
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "luminite_play: client_frame_start failed: %s\n", pw->sim->err);
            world_destroy(pw);
            return -1;
        }
    }
    pw->sim->profile = &pw->prof;
    refresh_recipes(pw->sim);
    return 0;
}

static int world_step(play_world_t *pw, int client, const tr_tick_action_t *act,
                      int left_trig, int right_trig)
{
    int rc;
    pw->tick++;
    if (client) {
        rc = tr_client_frame_before_tick(pw->sim, (int32_t)pw->tick);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = tr_tick_apply_action(pw->sim, act);
    if (rc != TR_TICK_OK)
        return rc;
    if (client)
        tr_client_frame_after_action(pw->sim, left_trig, right_trig);
    rc = tr_tick_run_in_world(pw->sim);
    if (rc != TR_TICK_OK)
        return rc;
    pw->sim->players[0].is_controlled_by_film = 0;
    pw->sim->world.ded_serv = client ? 0 : 1;
    pw->sim->world.net_mode = 0;
    pw->sim->world.game_menu = 0;
    pw->sim->world.my_player = 0;
    return TR_TICK_OK;
}

static const char *resolve_default_atlas(const char *explicit_path)
{
    static const char *const k_cands[] = {
        "sprites.atlas",
        "out/sprites.atlas",
        "/tmp/luminite_renders/sprites.atlas",
        "/home/infatoshi/dev/luminite/out/sprites.atlas"
    };
    const char *env_p;
    size_t i;

    if (explicit_path && explicit_path[0])
        return explicit_path;
    env_p = getenv("LUMINITE_ATLAS");
    if (env_p && env_p[0] && access(env_p, R_OK) == 0)
        return env_p;
    for (i = 0; i < sizeof(k_cands) / sizeof(k_cands[0]); i++) {
        if (access(k_cands[i], R_OK) == 0)
            return k_cands[i];
    }
    return NULL;
}

static const char *resolve_default_scenario(const char *explicit_path)
{
    static const char *const k_cands[] = {
        "out/golden/golden/scen/base-v2/scenario",
        "/home/infatoshi/dev/luminite/out/golden/golden/scen/base-v2/scenario"
    };
    const char *env_p;
    size_t i;

    if (explicit_path && explicit_path[0])
        return explicit_path;
    env_p = getenv("LUMINITE_SCENARIO");
    if (env_p && env_p[0] && access(env_p, R_OK) == 0)
        return env_p;
    for (i = 0; i < sizeof(k_cands) / sizeof(k_cands[0]); i++) {
        if (access(k_cands[i], R_OK) == 0)
            return k_cands[i];
    }
    return NULL;
}

#if LUMINITE_WITH_SDL
/* ---- Interactive Inventory / Equip / Craft / Chest / NPC UI logic ------ */

static void ui_item_clear(tr_tick_item_t *it)
{
    memset(it, 0, sizeof(*it));
}

static int32_t ui_max_stack(int32_t type)
{
    if (type <= 0 || type >= (int32_t)tr_item_defaults_count())
        return 1;
    {
        int32_t ms = tr_item_defaults_max_stack((uint32_t)type);
        return ms > 0 ? ms : 1;
    }
}

static void ui_slot_click(tr_tick_item_t *slot, tr_tick_item_t *cursor, int right_click)
{
    if (!right_click) {
        if (cursor->type <= 0 || cursor->stack <= 0) {
            if (slot->type > 0 && slot->stack > 0) {
                *cursor = *slot;
                ui_item_clear(slot);
            }
        } else if (slot->type <= 0 || slot->stack <= 0) {
            *slot = *cursor;
            ui_item_clear(cursor);
        } else if (slot->type == cursor->type) {
            int32_t ms = ui_max_stack(slot->type);
            int32_t space = ms - slot->stack;
            if (space > 0) {
                int32_t move = cursor->stack < space ? cursor->stack : space;
                slot->stack += move;
                cursor->stack -= move;
                if (cursor->stack <= 0)
                    ui_item_clear(cursor);
            } else {
                tr_tick_item_t tmp = *slot;
                *slot = *cursor;
                *cursor = tmp;
            }
        } else {
            tr_tick_item_t tmp = *slot;
            *slot = *cursor;
            *cursor = tmp;
        }
    } else {
        /* Right-click: pick up 1 (or +1 of same type), or place 1 into empty slot. */
        if (slot->type > 0 && slot->stack > 0) {
            if (cursor->type <= 0 || cursor->stack <= 0) {
                *cursor = *slot;
                cursor->stack = 1;
                slot->stack--;
                if (slot->stack <= 0)
                    ui_item_clear(slot);
            } else if (cursor->type == slot->type) {
                int32_t ms = ui_max_stack(cursor->type);
                if (cursor->stack < ms) {
                    cursor->stack++;
                    slot->stack--;
                    if (slot->stack <= 0)
                        ui_item_clear(slot);
                }
            }
        } else if (cursor->type > 0 && cursor->stack > 0) {
            *slot = *cursor;
            slot->stack = 1;
            cursor->stack--;
            if (cursor->stack <= 0)
                ui_item_clear(cursor);
        }
    }
}

static int ui_armor_can_equip(int32_t type, int armor_idx)
{
    if (type <= 0 || type >= (int32_t)tr_item_defaults_count())
        return 0;
    if (armor_idx == 0) return tr_item_defaults_head_slot((uint32_t)type) >= 0;
    if (armor_idx == 1) return tr_item_defaults_body_slot((uint32_t)type) >= 0;
    if (armor_idx == 2) return tr_item_defaults_leg_slot((uint32_t)type) >= 0;
    if (armor_idx >= 3 && armor_idx < 8) return tr_item_defaults_accessory((uint32_t)type) ? 1 : 0;
    return 0;
}

static void ui_armor_click(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           int armor_idx, tr_tick_item_t *cursor)
{
    tr_tick_item_t cur_arm;
    if (armor_idx < 0 || armor_idx >= 8)
        return;
    memset(&cur_arm, 0, sizeof(cur_arm));
    (void)tr_player_armor_load(sim, p, armor_idx, &cur_arm);

    if (cursor->type <= 0 || cursor->stack <= 0) {
        if (cur_arm.type > 0 && cur_arm.stack > 0) {
            *cursor = cur_arm;
            ui_item_clear(&cur_arm);
            (void)tr_player_armor_store(sim, p, armor_idx, &cur_arm);
        }
    } else if (ui_armor_can_equip(cursor->type, armor_idx)) {
        tr_tick_item_t prev = cur_arm;
        tr_tick_item_t eq = *cursor;
        eq.stack = 1;
        (void)tr_player_armor_store(sim, p, armor_idx, &eq);
        cursor->stack--;
        if (cursor->stack <= 0) {
            if (prev.type > 0 && prev.stack > 0)
                *cursor = prev;
            else
                ui_item_clear(cursor);
        } else if (prev.type > 0 && prev.stack > 0) {
            /* Return displaced armor to first empty inventory slot */
            int i;
            for (i = 0; i < 50; i++) {
                if (p->inventory[i].type <= 0 || p->inventory[i].stack <= 0) {
                    p->inventory[i] = prev;
                    break;
                }
            }
        }
    }
}

static int ui_add_to_inv(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type, int32_t stack)
{
    int i;
    int32_t ms = ui_max_stack(type);
    if (type <= 0 || stack <= 0)
        return 0;
    /* Stack onto existing slots first */
    for (i = 0; i < 50 && stack > 0; i++) {
        if (p->inventory[i].type == type && p->inventory[i].stack < ms) {
            int32_t add = ms - p->inventory[i].stack;
            if (add > stack) add = stack;
            p->inventory[i].stack += add;
            stack -= add;
        }
    }
    /* Empty slots next */
    for (i = 0; i < 50 && stack > 0; i++) {
        if (p->inventory[i].type <= 0 || p->inventory[i].stack <= 0) {
            tr_tick_item_t it;
            memset(&it, 0, sizeof(it));
            (void)tr_item_set_defaults(sim, &it, type);
            it.type = type;
            it.stack = stack > ms ? ms : stack;
            p->inventory[i] = it;
            stack -= it.stack;
        }
    }
    return stack; /* remaining unplaced */
}

static void ui_chest_click(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           int slot, tr_tick_item_t *cursor, int right_click)
{
    tr_tick_chest_t *ch = tr_tick_sim_chest_at(sim, p->chest);
    tr_tick_item_t citem;
    if (!ch || slot < 0 || slot >= TR_TICK_SIM_CHEST_SLOTS)
        return;
    memset(&citem, 0, sizeof(citem));
    if (ch->item[slot].present && ch->item[slot].type > 0 && ch->item[slot].stack > 0) {
        (void)tr_item_set_defaults(sim, &citem, ch->item[slot].type);
        citem.type = ch->item[slot].type;
        citem.stack = ch->item[slot].stack;
    }
    ui_slot_click(&citem, cursor, right_click);
    (void)tr_player_chest_set_item(sim, p->chest, slot, citem.type, citem.stack);
}

static void ui_chest_loot_all(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_chest_t *ch = tr_tick_sim_chest_at(sim, p->chest);
    int i;
    if (!ch)
        return;
    for (i = 0; i < TR_TICK_SIM_CHEST_SLOTS; i++) {
        if (ch->item[i].present && ch->item[i].type > 0 && ch->item[i].stack > 0) {
            int32_t rem = ui_add_to_inv(sim, p, ch->item[i].type, ch->item[i].stack);
            (void)tr_player_chest_set_item(sim, p->chest, i, rem > 0 ? ch->item[i].type : 0, rem);
        }
    }
}

static void ui_chest_deposit_all(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_chest_t *ch = tr_tick_sim_chest_at(sim, p->chest);
    int i, j;
    if (!ch)
        return;
    /* Deposit non-hotbar slots 10..49 */
    for (i = 10; i < 50; i++) {
        tr_tick_item_t *it = &p->inventory[i];
        if (it->type <= 0 || it->stack <= 0)
            continue;
        for (j = 0; j < TR_TICK_SIM_CHEST_SLOTS; j++) {
            if (!ch->item[j].present || ch->item[j].type <= 0 || ch->item[j].stack <= 0) {
                (void)tr_player_chest_set_item(sim, p->chest, j, it->type, it->stack);
                ui_item_clear(it);
                break;
            }
        }
    }
}

static void ui_shift_quick_move(tr_tick_sim_t *sim, tr_tick_player_t *p, int inv_idx,
                                tr_tick_item_t *trash_item, char *toast, size_t toast_cap)
{
    tr_tick_item_t *it;
    int ak;
    if (inv_idx < 0 || inv_idx >= 58)
        return;
    it = &p->inventory[inv_idx];
    if (it->type <= 0 || it->stack <= 0)
        return;

    /* 1) If chest open, quick-move to chest */
    if (p->chest >= 0) {
        tr_tick_chest_t *ch = tr_tick_sim_chest_at(sim, p->chest);
        if (ch) {
            int j;
            for (j = 0; j < TR_TICK_SIM_CHEST_SLOTS; j++) {
                if (!ch->item[j].present || ch->item[j].type <= 0 || ch->item[j].stack <= 0) {
                    (void)tr_player_chest_set_item(sim, p->chest, j, it->type, it->stack);
                    ui_item_clear(it);
                    return;
                }
            }
        }
    }

    /* 2) If equipable armor/accessory, quick-equip */
    for (ak = 0; ak < 8; ak++) {
        if (ui_armor_can_equip(it->type, ak)) {
            tr_tick_item_t cur;
            memset(&cur, 0, sizeof(cur));
            (void)tr_player_armor_load(sim, p, ak, &cur);
            if (cur.type <= 0 || cur.stack <= 0 || ak < 3) {
                tr_tick_item_t eq = *it;
                eq.stack = 1;
                (void)tr_player_armor_store(sim, p, ak, &eq);
                it->stack--;
                if (it->stack <= 0) {
                    if (cur.type > 0 && cur.stack > 0) *it = cur;
                    else ui_item_clear(it);
                } else if (cur.type > 0 && cur.stack > 0) {
                    (void)ui_add_to_inv(sim, p, cur.type, cur.stack);
                }
                snprintf(toast, toast_cap, "Equipped item in slot %d", ak + 1);
                return;
            }
        }
    }

    /* 3) Otherwise move to trash */
    *trash_item = *it;
    ui_item_clear(it);
}

static int ui_craft_recipe_at(tr_tick_sim_t *sim, int avail_idx, char *toast, size_t toast_cap)
{
    int32_t ri, ctype;
    char nbuf[48];
    int rc;
    if (avail_idx < 0 || avail_idx >= sim->world.num_available_recipes)
        return 0;
    ri = sim->world.available_recipe[avail_idx];
    if (ri < 0 || ri >= TR_RECIPES_COUNT)
        return 0;
    ctype = tr_recipes_create_item_type(ri);
    if (ctype <= 0)
        return 0;
    sim->craft_item_id = ctype;
    rc = tr_tick_player_craft(sim, 0);
    sim->craft_item_id = 0;
    if (rc != TR_TICK_OK) {
        snprintf(toast, toast_cap, "Craft failed: %.120s", sim->err);
        return 0;
    }
    refresh_recipes(sim);
    snprintf(toast, toast_cap, "Crafted %s!", pr_item_name(ctype, nbuf, sizeof(nbuf)));
    return 1;
}

static int ui_try_talk_npc(const tr_tick_sim_t *sim, float wx, float wy,
                           char *name_out, size_t name_cap,
                           char *text_out, size_t text_cap)
{
    int i;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        float dx, dy;
        if (!n->active || !(n->friendly || n->town_npc))
            continue;
        dx = (n->position.x + (float)n->width * 0.5f) - wx;
        dy = (n->position.y + (float)n->height * 0.5f) - wy;
        if (dx * dx + dy * dy <= 40.0f * 40.0f) {
            const char *nm = (n->type == 22) ? "Guide" : "Town NPC";
            snprintf(name_out, name_cap, "%s  (HP %d/%d)", nm, (int)n->life, (int)n->life_max);
            snprintf(text_out, text_cap,
                     "Chop trees for Wood, press Esc/I to craft a Work Bench, Furnace, and Anvil!");
            return 1;
        }
    }
    return 0;
}
#endif /* LUMINITE_WITH_SDL */

static void usage(void)
{
    fprintf(stderr,
            "usage: luminite_play [--scenario PATH] [--atlas PATH]\n"
            "                     [--width 960] [--height 540] [--scale 1|2]\n"
            "                     [--client 1|0] [--ui 1|0] [--hud 0|1]\n"
            "                     [--minimap 1|0] [--audio 0|1]\n"
            "                     [--headless-frames N] [--headless-ui none|inv|map]\n"
            "                     [--dump-png PATH]\n");
}

static int run_headless(const play_cfg_t *cfg, play_world_t *pw, pr_state_t *pr)
{
    int f;
    double t0 = play_now_s();
    pr_hud_info_t hud;
    pr_ui_layout_t L;
    int inv_open = (cfg->headless_ui && strcmp(cfg->headless_ui, "inv") == 0) ? 1 : 0;
    int show_map = cfg->show_minimap
        || (cfg->headless_ui && strcmp(cfg->headless_ui, "map") == 0);
    memset(&hud, 0, sizeof(hud));

    pr_update_camera(pr, pw->sim, 1);
    for (f = 0; f < cfg->headless_frames; f++) {
        tr_tick_action_t act;
        int rc;
        tr_tick_action_idle(&act);
        act.selected_item = pw->sim->players[0].selected_item;
        /* Brief gentle walk right for 20 ticks so animation & lighting update. */
        if (!cfg->headless_static) {
            if (f >= 10 && f < 30)
                act.right = 1;
            if (f == 20)
                act.jump = 1;
        }
        act.mouse_x = (int32_t)floorf(pw->sim->players[0].position.x + 48.0f);
        act.mouse_y = (int32_t)floorf(pw->sim->players[0].position.y + 16.0f);
        rc = world_step(pw, cfg->client, &act, 0, 0);
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "luminite_play: headless tick %d failed rc=%d: %s\n",
                    f + 1, rc, pw->sim->err);
            return 1;
        }
        pr_update_camera(pr, pw->sim, 0);
    }

    if (cfg->has_cam_override) {
        pr->cam_x = cfg->cam_x_override;
        pr->cam_y = cfg->cam_y_override;
        pr->cam_init = 1;
        pr->cam_locked = 1;
    }

    refresh_recipes(pw->sim);
    pr_ui_layout_compute(cfg->width, cfg->height, &L);
    {
        double elapsed = play_now_s() - t0;
        double tick_us = pw->prof.ticks > 0
            ? (double)pw->prof.total_ns / (double)pw->prof.ticks / 1000.0 : 0.0;
        hud.tick = pw->tick;
        hud.fps = elapsed > 0.0 ? (double)cfg->headless_frames / elapsed : 60.0;
        hud.tick_us = tick_us;
        hud.ui_enabled = cfg->ui_enabled;
        hud.show_f3 = cfg->show_f3;
        hud.inv_open = inv_open;
        hud.show_minimap = show_map;
        hud.mouse_sx = inv_open ? (L.inv_x + 15) : (cfg->width / 2 + 48);
        hud.mouse_sy = inv_open ? (L.inv_y + 15) : (cfg->height / 2);
        hud.client_on = cfg->client;
        hud.prof = &pw->prof;
        fill_hud_milestones(pw->sim, &hud);
        pr_render_frame(pr, pw->sim, &hud);

        printf("luminite_play headless OK | frames=%d | wall=%.4fs | sim=%.2f us/tick | "
               "pos=(%.1f, %.1f) | ui=%d inv=%d map=%d | atlas=%s | rand_draws=%llu\n",
               cfg->headless_frames, elapsed, tick_us,
               (double)pw->sim->players[0].position.x,
               (double)pw->sim->players[0].position.y,
               cfg->ui_enabled, inv_open, show_map,
               pr->has_atlas ? "loaded" : "fallback",
               (unsigned long long)pw->sim->main_rand.draw_count);
    }

    if (cfg->dump_png && cfg->dump_png[0]) {
        if (pr_write_png(&pr->fb, cfg->dump_png) != 0) {
            fprintf(stderr, "luminite_play: failed writing PNG %s\n", cfg->dump_png);
            return 1;
        }
        printf("luminite_play dumped PNG -> %s (%dx%d RGBA)\n",
               cfg->dump_png, pr->fb.w, pr->fb.h);
    }
    return 0;
}

#if LUMINITE_WITH_SDL
static int run_interactive_sdl(const play_cfg_t *cfg, play_world_t *pw, pr_state_t *pr)
{
    SDL_Window *win = NULL;
    SDL_Renderer *ren = NULL;
    SDL_Texture *tex = NULL;
    int running = 1;
    int ui_enabled = cfg->ui_enabled;
    int show_f3 = cfg->show_f3;
    int inv_open = 0;
    int show_minimap = cfg->show_minimap;
    int craft_scroll = 0;
    int selected_slot = 0;
    int mouse_sx = cfg->width / 2;
    int mouse_sy = cfg->height / 2;
    int mouse_left = 0;
    int mouse_right = 0;
    int prev_left = 0;
    int prev_right = 0;
    int prev_chest = -1;
    tr_tick_item_t cursor_item;
    tr_tick_item_t trash_item;
    char npc_talk_name[96] = "";
    char npc_talk_text[192] = "";
    char toast[256] = "";
    int toast_ttl = 0;
    double fps_ema = 60.0;
    double prev_frame_s;
    int rc = 0;

    memset(&cursor_item, 0, sizeof(cursor_item));
    memset(&trash_item, 0, sizeof(trash_item));

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "luminite_play: SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    win = SDL_CreateWindow("Luminite - Bit-Exact C Terraria 1.4.4.9",
                           SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           cfg->width * cfg->scale, cfg->height * cfg->scale,
                           SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!win) {
        fprintf(stderr, "luminite_play: SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren)
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) {
        fprintf(stderr, "luminite_play: SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    SDL_RenderSetLogicalSize(ren, cfg->width, cfg->height);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888,
                            SDL_TEXTUREACCESS_STREAMING, cfg->width, cfg->height);
    if (!tex) {
        fprintf(stderr, "luminite_play: SDL_CreateTexture failed: %s\n", SDL_GetError());
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    selected_slot = pw->sim->players[0].selected_item;
    if (selected_slot < 0 || selected_slot > 9)
        selected_slot = 0;
    pr_update_camera(pr, pw->sim, 1);
    prev_frame_s = play_now_s();

    while (running) {
        SDL_Event ev;
        const Uint8 *ks;
        tr_tick_action_t act;
        pr_hud_info_t hud;
        pr_ui_layout_t L;
        double frame_t0 = play_now_s();
        int step_rc;
        int ui_consumed_click = 0;

        pr_ui_layout_compute(cfg->width, cfg->height, &L);

        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                running = 0;
            } else if (ev.type == SDL_MOUSEMOTION) {
                mouse_sx = ev.motion.x;
                mouse_sy = ev.motion.y;
            } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                int is_left = (ev.button.button == SDL_BUTTON_LEFT);
                int is_right = (ev.button.button == SDL_BUTTON_RIGHT);
                mouse_sx = ev.button.x;
                mouse_sy = ev.button.y;

                if (ui_enabled && (is_left || is_right)) {
                    pr_ui_hit_t hit = pr_ui_hit_test(&L, pw->sim, inv_open, craft_scroll,
                                                     mouse_sx, mouse_sy);
                    SDL_Keymod mods = SDL_GetModState();
                    int shift = (mods & KMOD_SHIFT) ? 1 : 0;

                    if (hit.kind != PR_HIT_NONE) {
                        ui_consumed_click = 1;
                        if (hit.kind == PR_HIT_INV) {
                            if (!inv_open) {
                                selected_slot = hit.index;
                            } else if (shift && is_left) {
                                ui_shift_quick_move(pw->sim, &pw->sim->players[0], hit.index,
                                                    &trash_item, toast, sizeof(toast));
                                if (toast[0]) toast_ttl = 120;
                                refresh_recipes(pw->sim);
                            } else {
                                ui_slot_click(&pw->sim->players[0].inventory[hit.index],
                                              &cursor_item, is_right);
                                refresh_recipes(pw->sim);
                            }
                        } else if (hit.kind == PR_HIT_TRASH) {
                            if (cursor_item.type > 0 && cursor_item.stack > 0) {
                                trash_item = cursor_item;
                                ui_item_clear(&cursor_item);
                            } else if (trash_item.type > 0 && trash_item.stack > 0) {
                                cursor_item = trash_item;
                                ui_item_clear(&trash_item);
                            }
                        } else if (hit.kind == PR_HIT_ARMOR && is_left) {
                            ui_armor_click(pw->sim, &pw->sim->players[0], hit.index, &cursor_item);
                        } else if (hit.kind == PR_HIT_CRAFT && is_left) {
                            if (ui_craft_recipe_at(pw->sim, hit.index, toast, sizeof(toast)))
                                toast_ttl = 150;
                        } else if (hit.kind == PR_HIT_CRAFT_UP && is_left) {
                            if (craft_scroll > 0) craft_scroll--;
                        } else if (hit.kind == PR_HIT_CRAFT_DN && is_left) {
                            int max_rows = (pw->sim->world.num_available_recipes + L.craft_cols - 1)
                                           / L.craft_cols;
                            if (craft_scroll + L.craft_rows < max_rows) craft_scroll++;
                        } else if (hit.kind == PR_HIT_CHEST) {
                            ui_chest_click(pw->sim, &pw->sim->players[0], hit.index,
                                           &cursor_item, is_right);
                            refresh_recipes(pw->sim);
                        } else if (hit.kind == PR_HIT_CHEST_LOOT && is_left) {
                            ui_chest_loot_all(pw->sim, &pw->sim->players[0]);
                            refresh_recipes(pw->sim);
                            snprintf(toast, sizeof(toast), "Looted chest!");
                            toast_ttl = 90;
                        } else if (hit.kind == PR_HIT_CHEST_DEP && is_left) {
                            ui_chest_deposit_all(pw->sim, &pw->sim->players[0]);
                            refresh_recipes(pw->sim);
                            snprintf(toast, sizeof(toast), "Deposited inventory!");
                            toast_ttl = 90;
                        } else if (hit.kind == PR_HIT_CHEST_CLOSE && is_left) {
                            pw->sim->players[0].chest = -1;
                        }
                    } else if (is_right) {
                        /* Right-click in world: check friendly Town NPC dialogue first */
                        float wx = pr->cam_x + (float)mouse_sx;
                        float wy = pr->cam_y + (float)mouse_sy;
                        if (ui_try_talk_npc(pw->sim, wx, wy,
                                            npc_talk_name, sizeof(npc_talk_name),
                                            npc_talk_text, sizeof(npc_talk_text))) {
                            ui_consumed_click = 1;
                        } else {
                            npc_talk_name[0] = '\0';
                            npc_talk_text[0] = '\0';
                        }
                    }
                }

                if (!ui_consumed_click) {
                    if (is_left && cursor_item.type <= 0) mouse_left = 1;
                    if (is_right) mouse_right = 1;
                }
            } else if (ev.type == SDL_MOUSEBUTTONUP) {
                mouse_sx = ev.button.x;
                mouse_sy = ev.button.y;
                if (ev.button.button == SDL_BUTTON_LEFT) mouse_left = 0;
                if (ev.button.button == SDL_BUTTON_RIGHT) mouse_right = 0;
            } else if (ev.type == SDL_MOUSEWHEEL) {
                if (ui_enabled && inv_open
                    && pr_in_rect(mouse_sx, mouse_sy, L.craft_x - 6, L.craft_y - 22,
                                  L.craft_cols * L.craft_pitch + 12,
                                  L.craft_rows * L.craft_pitch + 28)) {
                    int max_rows = (pw->sim->world.num_available_recipes + L.craft_cols - 1)
                                   / L.craft_cols;
                    if (ev.wheel.y > 0 && craft_scroll > 0)
                        craft_scroll--;
                    else if (ev.wheel.y < 0 && craft_scroll + L.craft_rows < max_rows)
                        craft_scroll++;
                } else {
                    if (ev.wheel.y > 0)
                        selected_slot = (selected_slot + 9) % 10;
                    else if (ev.wheel.y < 0)
                        selected_slot = (selected_slot + 1) % 10;
                }
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                SDL_Keycode sym = ev.key.keysym.sym;
                SDL_Keymod mods = ev.key.keysym.mod;
                if (sym == SDLK_F10
                    || (sym == SDLK_q && (mods & (KMOD_GUI | KMOD_CTRL)))) {
                    running = 0;
                } else if (sym == SDLK_ESCAPE || sym == SDLK_i || sym == SDLK_TAB) {
                    if (!ui_enabled) {
                        if (sym == SDLK_ESCAPE) running = 0;
                    } else if (npc_talk_name[0]) {
                        npc_talk_name[0] = '\0';
                        npc_talk_text[0] = '\0';
                    } else {
                        inv_open = !inv_open;
                        if (inv_open) {
                            refresh_recipes(pw->sim);
                            craft_scroll = 0;
                        } else {
                            /* Return held cursor item to inventory on close */
                            if (cursor_item.type > 0 && cursor_item.stack > 0) {
                                int32_t rem = ui_add_to_inv(pw->sim, &pw->sim->players[0],
                                                            cursor_item.type, cursor_item.stack);
                                if (rem <= 0) ui_item_clear(&cursor_item);
                                else cursor_item.stack = rem;
                            }
                            pw->sim->players[0].chest = -1;
                        }
                    }
                } else if (sym == SDLK_m && ui_enabled) {
                    show_minimap = !show_minimap;
                } else if (sym == SDLK_F3) {
                    show_f3 = !show_f3;
                } else if (sym >= SDLK_1 && sym <= SDLK_9) {
                    selected_slot = (int)(sym - SDLK_1);
                } else if (sym == SDLK_0) {
                    selected_slot = 9;
                } else if (sym == SDLK_c) {
                    (void)do_quick_craft(pw->sim, toast, sizeof(toast));
                    toast_ttl = 180;
                } else if (sym == SDLK_r) {
                    if (world_load(pw, cfg->scenario, cfg->client) != 0) {
                        running = 0;
                        rc = 1;
                        break;
                    }
                    selected_slot = pw->sim->players[0].selected_item;
                    if (selected_slot < 0 || selected_slot > 9)
                        selected_slot = 0;
                    ui_item_clear(&cursor_item);
                    ui_item_clear(&trash_item);
                    inv_open = 0;
                    npc_talk_name[0] = '\0';
                    npc_talk_text[0] = '\0';
                    pr->cam_init = 0;
                    pr_update_camera(pr, pw->sim, 1);
                    snprintf(toast, sizeof(toast), "World Reset!");
                    toast_ttl = 120;
                }
            }
        }
        if (!running)
            break;

        ks = SDL_GetKeyboardState(NULL);
        tr_tick_action_idle(&act);
        act.left = (ks[SDL_SCANCODE_A] || ks[SDL_SCANCODE_LEFT]) ? 1 : 0;
        act.right = (ks[SDL_SCANCODE_D] || ks[SDL_SCANCODE_RIGHT]) ? 1 : 0;
        act.up = (ks[SDL_SCANCODE_W] || ks[SDL_SCANCODE_UP]) ? 1 : 0;
        act.jump = (ks[SDL_SCANCODE_W] || ks[SDL_SCANCODE_SPACE] || ks[SDL_SCANCODE_UP]) ? 1 : 0;
        act.down = (ks[SDL_SCANCODE_S] || ks[SDL_SCANCODE_DOWN]) ? 1 : 0;
        act.use = mouse_left;
        act.mouse_left = mouse_left;
        act.interact = mouse_right;
        act.mouse_right = mouse_right;
        act.selected_item = (int32_t)selected_slot;
        act.mouse_x = (int32_t)floorf(pr->cam_x + (float)mouse_sx);
        act.mouse_y = (int32_t)floorf(pr->cam_y + (float)mouse_sy);

        step_rc = world_step(pw, cfg->client, &act,
                             mouse_left && !prev_left,
                             mouse_right && !prev_right);
        prev_left = mouse_left;
        prev_right = mouse_right;
        if (step_rc != TR_TICK_OK) {
            fprintf(stderr, "luminite_play: tick %d failed rc=%d: %s\n",
                    pw->tick, step_rc, pw->sim->err);
            rc = 1;
            break;
        }

        /* Auto-open inventory when player interacts with a world chest */
        if (ui_enabled && pw->sim->players[0].chest >= 0 && prev_chest < 0) {
            inv_open = 1;
            refresh_recipes(pw->sim);
        }
        prev_chest = pw->sim->players[0].chest;

        if ((pw->tick % 15) == 0)
            refresh_recipes(pw->sim);
        if (toast_ttl > 0)
            toast_ttl--;

        {
            double now_s = play_now_s();
            double dt = now_s - prev_frame_s;
            prev_frame_s = now_s;
            if (dt > 0.0001 && dt < 1.0)
                fps_ema = fps_ema * 0.9 + (1.0 / dt) * 0.1;
        }

        memset(&hud, 0, sizeof(hud));
        hud.tick = pw->tick;
        hud.fps = fps_ema;
        hud.tick_us = pw->prof.ticks > 0
            ? (double)pw->prof.total_ns / (double)pw->prof.ticks / 1000.0 : 0.0;
        hud.ui_enabled = ui_enabled;
        hud.show_f3 = show_f3;
        hud.inv_open = inv_open;
        hud.show_minimap = show_minimap;
        hud.craft_scroll = craft_scroll;
        hud.mouse_sx = mouse_sx;
        hud.mouse_sy = mouse_sy;
        hud.client_on = cfg->client;
        hud.prof = &pw->prof;
        hud.toast_msg = toast;
        hud.toast_ttl = toast_ttl;
        hud.cursor_item = &cursor_item;
        hud.trash_item = &trash_item;
        hud.npc_talk_name = npc_talk_name;
        hud.npc_talk_text = npc_talk_text;
        fill_hud_milestones(pw->sim, &hud);

        pr_render_frame(pr, pw->sim, &hud);

        SDL_UpdateTexture(tex, NULL, pr->fb.px, pr->fb.w * 4);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);

        /* Pace cleanly to 60 fps when VSync is absent. */
        {
            double frame_elapsed = play_now_s() - frame_t0;
            double target = 1.0 / 60.0;
            if (frame_elapsed < target - 0.001) {
                uint32_t ms = (uint32_t)((target - frame_elapsed) * 1000.0);
                if (ms > 0 && ms <= 16)
                    SDL_Delay(ms);
            }
        }
    }

    if (cfg->dump_png && cfg->dump_png[0])
        (void)pr_write_png(&pr->fb, cfg->dump_png);

    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return rc;
}
#endif

int main(int argc, char **argv)
{
    play_cfg_t cfg;
    play_world_t pw;
    pr_state_t *pr;
    int i, rc;

    memset(&cfg, 0, sizeof(cfg));
    memset(&pw, 0, sizeof(pw));
    cfg.width = 960;
    cfg.height = 540;
    cfg.scale = 1;
    cfg.client = 1;
    cfg.ui_enabled = 1;
    cfg.show_f3 = 0;
    cfg.show_minimap = 1;
    cfg.audio_enabled = 0;
    cfg.headless_frames = 0;
    cfg.headless_ui = "none";

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--scenario") == 0 && i + 1 < argc) {
            cfg.scenario = argv[++i];
        } else if (strcmp(argv[i], "--atlas") == 0 && i + 1 < argc) {
            cfg.atlas = argv[++i];
        } else if (strcmp(argv[i], "--dump-png") == 0 && i + 1 < argc) {
            cfg.dump_png = argv[++i];
        } else if (strcmp(argv[i], "--width") == 0 && i + 1 < argc) {
            cfg.width = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc) {
            cfg.height = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
            cfg.scale = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--client") == 0 && i + 1 < argc) {
            cfg.client = atoi(argv[++i]) ? 1 : 0;
        } else if (strcmp(argv[i], "--ui") == 0 && i + 1 < argc) {
            cfg.ui_enabled = atoi(argv[++i]) ? 1 : 0;
        } else if (strcmp(argv[i], "--hud") == 0 && i + 1 < argc) {
            cfg.show_f3 = atoi(argv[++i]) ? 1 : 0;
        } else if (strcmp(argv[i], "--minimap") == 0 && i + 1 < argc) {
            cfg.show_minimap = atoi(argv[++i]) ? 1 : 0;
        } else if (strcmp(argv[i], "--audio") == 0 && i + 1 < argc) {
            cfg.audio_enabled = atoi(argv[++i]) ? 1 : 0;
        } else if (strcmp(argv[i], "--headless-frames") == 0 && i + 1 < argc) {
            cfg.headless_frames = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--headless-ui") == 0 && i + 1 < argc) {
            cfg.headless_ui = argv[++i];
        } else if (strcmp(argv[i], "--headless-static") == 0) {
            cfg.headless_static = 1;
        } else if (strcmp(argv[i], "--cam-x") == 0 && i + 1 < argc) {
            cfg.cam_x_override = (float)atof(argv[++i]);
            cfg.has_cam_override = 1;
        } else if (strcmp(argv[i], "--cam-y") == 0 && i + 1 < argc) {
            cfg.cam_y_override = (float)atof(argv[++i]);
            cfg.has_cam_override = 1;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage();
            return 0;
        } else {
            fprintf(stderr, "luminite_play: unknown argument %s\n", argv[i]);
            usage();
            return 2;
        }
    }

    if (cfg.width < 320 || cfg.height < 180 || cfg.scale < 1 || cfg.scale > 4) {
        fprintf(stderr, "luminite_play: invalid geometry %dx%d scale=%d\n",
                cfg.width, cfg.height, cfg.scale);
        return 2;
    }

    cfg.scenario = resolve_default_scenario(cfg.scenario);
    if (!cfg.scenario) {
        fprintf(stderr, "luminite_play: --scenario PATH is required\n");
        usage();
        return 2;
    }
    cfg.atlas = resolve_default_atlas(cfg.atlas);

    pr = (pr_state_t *)calloc(1, sizeof(*pr));
    if (!pr || pr_init(pr, cfg.width, cfg.height, cfg.atlas) != 0) {
        fprintf(stderr, "luminite_play: renderer init failed\n");
        free(pr);
        return 1;
    }

    if (world_load(&pw, cfg.scenario, cfg.client) != 0) {
        pr_destroy(pr);
        free(pr);
        return 1;
    }

    if (cfg.headless_frames > 0) {
        rc = run_headless(&cfg, &pw, pr);
    } else {
#if LUMINITE_WITH_SDL
        rc = run_interactive_sdl(&cfg, &pw, pr);
#else
        fprintf(stderr,
                "luminite_viewer: built with LUMINITE_WITH_SDL=0; pass --headless-frames N\n");
        rc = 2;
#endif
    }

    world_destroy(&pw);
    pr_destroy(pr);
    free(pr);
    return rc;
}
