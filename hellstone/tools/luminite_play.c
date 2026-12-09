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

#ifdef LUMINITE_HAVE_SDL2
#include <SDL.h>
#endif

#include "terraria/client_frame.h"
#include "terraria/player/player.h"
#include "terraria/tables/recipes.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_profile.h"
#include "terraria/tick_sim.h"
#include "terraria/world/ambient_wind.h"

#include "play_render.h"

#define PLAY_ARENA_BYTES ((size_t)2 * 1024 * 1024 * 1024)
#define PLAY_DUMMY_CRAFT_ID 999999

typedef struct {
    const char *scenario;
    const char *atlas;
    const char *dump_png;
    int width;
    int height;
    int scale;
    int client;
    int show_f3;
    int headless_frames;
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

static void usage(void)
{
    fprintf(stderr,
            "usage: luminite_play [--scenario PATH] [--atlas PATH]\n"
            "                     [--width 960] [--height 540] [--scale 1|2]\n"
            "                     [--client 1|0] [--hud 1|0]\n"
            "                     [--headless-frames N] [--dump-png PATH]\n");
}

static int run_headless(const play_cfg_t *cfg, play_world_t *pw, pr_state_t *pr)
{
    int f;
    double t0 = play_now_s();
    pr_hud_info_t hud;
    memset(&hud, 0, sizeof(hud));

    pr_update_camera(pr, pw->sim, 1);
    for (f = 0; f < cfg->headless_frames; f++) {
        tr_tick_action_t act;
        int rc;
        tr_tick_action_idle(&act);
        act.selected_item = pw->sim->players[0].selected_item;
        /* Brief gentle walk right for 20 ticks so animation & lighting update. */
        if (f >= 10 && f < 30)
            act.right = 1;
        if (f == 20)
            act.jump = 1;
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

    refresh_recipes(pw->sim);
    {
        double elapsed = play_now_s() - t0;
        double tick_us = pw->prof.ticks > 0
            ? (double)pw->prof.total_ns / (double)pw->prof.ticks / 1000.0 : 0.0;
        hud.tick = pw->tick;
        hud.fps = elapsed > 0.0 ? (double)cfg->headless_frames / elapsed : 60.0;
        hud.tick_us = tick_us;
        hud.show_f3 = cfg->show_f3;
        hud.mouse_sx = cfg->width / 2 + 48;
        hud.mouse_sy = cfg->height / 2;
        hud.client_on = cfg->client;
        hud.prof = &pw->prof;
        fill_hud_milestones(pw->sim, &hud);
        pr_render_frame(pr, pw->sim, &hud);

        printf("luminite_play headless OK | frames=%d | wall=%.4fs | sim=%.2f us/tick | "
               "pos=(%.1f, %.1f) | atlas=%s | rand_draws=%llu\n",
               cfg->headless_frames, elapsed, tick_us,
               (double)pw->sim->players[0].position.x,
               (double)pw->sim->players[0].position.y,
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

#ifdef LUMINITE_HAVE_SDL2
static int run_interactive_sdl(const play_cfg_t *cfg, play_world_t *pw, pr_state_t *pr)
{
    SDL_Window *win = NULL;
    SDL_Renderer *ren = NULL;
    SDL_Texture *tex = NULL;
    int running = 1;
    int show_f3 = cfg->show_f3;
    int selected_slot = 0;
    int mouse_sx = cfg->width / 2;
    int mouse_sy = cfg->height / 2;
    int mouse_left = 0;
    int mouse_right = 0;
    int prev_left = 0;
    int prev_right = 0;
    char toast[256] = "";
    int toast_ttl = 0;
    double fps_ema = 60.0;
    double prev_frame_s;
    int rc = 0;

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
        double frame_t0 = play_now_s();
        int step_rc;

        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                running = 0;
            } else if (ev.type == SDL_MOUSEMOTION) {
                mouse_sx = ev.motion.x;
                mouse_sy = ev.motion.y;
            } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                mouse_sx = ev.button.x;
                mouse_sy = ev.button.y;
                if (ev.button.button == SDL_BUTTON_LEFT) mouse_left = 1;
                if (ev.button.button == SDL_BUTTON_RIGHT) mouse_right = 1;
            } else if (ev.type == SDL_MOUSEBUTTONUP) {
                mouse_sx = ev.button.x;
                mouse_sy = ev.button.y;
                if (ev.button.button == SDL_BUTTON_LEFT) mouse_left = 0;
                if (ev.button.button == SDL_BUTTON_RIGHT) mouse_right = 0;
            } else if (ev.type == SDL_MOUSEWHEEL) {
                if (ev.wheel.y > 0)
                    selected_slot = (selected_slot + 9) % 10;
                else if (ev.wheel.y < 0)
                    selected_slot = (selected_slot + 1) % 10;
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                SDL_Keycode sym = ev.key.keysym.sym;
                if (sym == SDLK_ESCAPE) {
                    running = 0;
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
        hud.show_f3 = show_f3;
        hud.mouse_sx = mouse_sx;
        hud.mouse_sy = mouse_sy;
        hud.client_on = cfg->client;
        hud.prof = &pw->prof;
        hud.toast_msg = toast;
        hud.toast_ttl = toast_ttl;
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
    cfg.show_f3 = 1;
    cfg.headless_frames = 0;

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
        } else if (strcmp(argv[i], "--hud") == 0 && i + 1 < argc) {
            cfg.show_f3 = atoi(argv[++i]) ? 1 : 0;
        } else if (strcmp(argv[i], "--headless-frames") == 0 && i + 1 < argc) {
            cfg.headless_frames = atoi(argv[++i]);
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
#ifdef LUMINITE_HAVE_SDL2
        rc = run_interactive_sdl(&cfg, &pw, pr);
#else
        fprintf(stderr,
                "luminite_play: built without SDL2 dev headers; pass --headless-frames N\n");
        rc = 2;
#endif
    }

    world_destroy(&pw);
    pr_destroy(pr);
    free(pr);
    return rc;
}
