/*
 * play_render.h: self-contained software renderer, HUD, and portable PNG
 * writer for luminite_play (interactive playable C Terraria client).
 *
 * Uses luminite_atlas.h to draw real Terraria sprites (tiles, walls, sky,
 * lighting via tr_light_get_color_rgb, player, held tool/weapon, NPCs,
 * projectiles, items, dust, liquids, hotbar, hearts, F3 debug HUD) and
 * falls back cleanly if sprites.atlas is absent. Presentation only: nothing
 * here feeds back into the simulation.
 */
#ifndef LUMINITE_PLAY_RENDER_H
#define LUMINITE_PLAY_RENDER_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/light.h"
#include "terraria/player/defense.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/recipes.h"
#include "terraria/tick_profile.h"
#include "terraria/tick_sim.h"
#include "terraria/world.h"

#include "atlas.h"

enum { PR_SPR_CACHE_N = 4096 };

typedef struct {
    const char *fmt;
    int id;
    la_sprite_t spr;
    uint8_t ok;
} pr_spr_entry_t;

typedef struct {
    la_atlas_t atlas;
    int has_atlas;
    la_font_t f9;
    la_font_t f10;
    la_font_t f16;
    la_fb_t fb;
    float cam_x;
    float cam_y;
    int cam_init;
    int cam_locked;
    float walk_acc;
    pr_spr_entry_t cache[PR_SPR_CACHE_N];
} pr_state_t;

typedef struct {
    int tick;
    double fps;
    double tick_us;
    int ui_enabled;
    int show_f3;
    int inv_open;
    int show_minimap;
    int craft_scroll;
    int mouse_sx;
    int mouse_sy;
    int client_on;
    const tr_tick_profile_t *prof;
    const char *next_craft_name;
    const char *toast_msg;
    int toast_ttl;
    const tr_tick_item_t *cursor_item;
    const tr_tick_item_t *trash_item;
    const char *npc_talk_name;
    const char *npc_talk_text;
    int wood;
    int stone;
    int ore;
    int bars;
    int has_wb;
    int has_furnace;
    int has_anvil;
    int armor_pieces;
} pr_hud_info_t;

/* Shared UI layout coordinates (used by both play_render.h and luminite_play.c
 * so mouse hit-testing and rendering stay 100% pixel-identical). */
typedef struct {
    int inv_x, inv_y, inv_sz, inv_pitch;       /* 10x5 main inventory 0..49 */
    int coin_x, coin_y, small_sz, small_pitch; /* 1x4 coins 50..53 */
    int ammo_x, ammo_y;                        /* 1x4 ammo 54..57 */
    int trash_x, trash_y, trash_sz;            /* trash slot */
    int craft_x, craft_y, craft_cols, craft_rows, craft_sz, craft_pitch;
    int craft_up_x, craft_up_y, craft_dn_x, craft_dn_y, craft_btn_w, craft_btn_h;
    int eq_x, eq_y, eq_sz, eq_pitch;           /* armor 0..2 (col 0), acc 3..7 (col 1) */
    int chest_x, chest_y, chest_sz, chest_pitch; /* 10x4 chest slots 0..39 */
    int chest_loot_x, chest_loot_y, chest_dep_x, chest_dep_y, chest_cls_x, chest_cls_y;
    int chest_btn_w, chest_btn_h;
    int map_x, map_y, map_w, map_h;            /* top-right minimap */
    int npc_x, npc_y, npc_w, npc_h;            /* Town NPC dialog */
} pr_ui_layout_t;

static inline void pr_ui_layout_compute(int w, int h, pr_ui_layout_t *L)
{
    memset(L, 0, sizeof(*L));
    L->inv_x = 12;
    L->inv_y = 22;
    L->inv_sz = 30;
    L->inv_pitch = 34;

    L->coin_x = L->inv_x + 10 * L->inv_pitch + 8; /* 360 */
    L->coin_y = 36;
    L->small_sz = 26;
    L->small_pitch = 30;

    L->ammo_x = L->coin_x + L->small_pitch + 4;   /* 394 */
    L->ammo_y = L->coin_y;

    L->trash_x = L->coin_x;
    L->trash_y = L->coin_y + 4 * L->small_pitch + 6; /* 162 */
    L->trash_sz = 30;

    L->craft_x = 12;
    L->craft_y = 220;
    L->craft_cols = 9;
    L->craft_rows = 4;
    L->craft_sz = 30;
    L->craft_pitch = 34;
    L->craft_btn_w = 24;
    L->craft_btn_h = 14;
    L->craft_up_x = L->craft_x + L->craft_cols * L->craft_pitch - 54;
    L->craft_up_y = L->craft_y - 18;
    L->craft_dn_x = L->craft_up_x + 28;
    L->craft_dn_y = L->craft_up_y;

    L->map_w = 140;
    L->map_h = 92;
    L->map_x = w - L->map_w - 10;
    L->map_y = 66;

    L->eq_sz = 30;
    L->eq_pitch = 34;
    L->eq_x = w - 2 * L->eq_pitch - 16;
    L->eq_y = 186;

    L->chest_x = 346;
    L->chest_y = 220;
    L->chest_sz = 28;
    L->chest_pitch = 31;
    L->chest_btn_w = 62;
    L->chest_btn_h = 15;
    L->chest_loot_x = L->chest_x + 80;
    L->chest_loot_y = L->chest_y - 19;
    L->chest_dep_x = L->chest_loot_x + L->chest_btn_w + 6;
    L->chest_dep_y = L->chest_loot_y;
    L->chest_cls_x = L->chest_dep_x + L->chest_btn_w + 6;
    L->chest_cls_y = L->chest_loot_y;

    L->npc_w = 340;
    L->npc_h = 74;
    L->npc_x = (w - L->npc_w) / 2;
    L->npc_y = h - L->npc_h - 34;
}

typedef enum {
    PR_HIT_NONE = 0,
    PR_HIT_INV,        /* index 0..57 */
    PR_HIT_TRASH,
    PR_HIT_ARMOR,      /* index 0..7 (0..2 armor, 3..7 accessory) */
    PR_HIT_CRAFT,      /* index into available_recipe[] */
    PR_HIT_CRAFT_UP,
    PR_HIT_CRAFT_DN,
    PR_HIT_CHEST,      /* index 0..39 */
    PR_HIT_CHEST_LOOT,
    PR_HIT_CHEST_DEP,
    PR_HIT_CHEST_CLOSE,
    PR_HIT_PANEL_BG    /* clicked inside a UI panel background */
} pr_ui_hit_kind_t;

typedef struct {
    pr_ui_hit_kind_t kind;
    int index;
} pr_ui_hit_t;

static inline int pr_in_rect(int px, int py, int x, int y, int w, int h)
{
    return px >= x && px < x + w && py >= y && py < y + h;
}

static inline pr_ui_hit_t pr_ui_hit_test(const pr_ui_layout_t *L,
                                         const tr_tick_sim_t *sim,
                                         int inv_open, int craft_scroll,
                                         int mx, int my)
{
    pr_ui_hit_t res = { PR_HIT_NONE, -1 };
    int r, c;

    if (!inv_open) {
        /* Hotbar slots 0..9 are clickable even when inventory is closed. */
        for (c = 0; c < 10; c++) {
            int sx = L->inv_x + c * L->inv_pitch;
            if (pr_in_rect(mx, my, sx, L->inv_y, L->inv_sz, L->inv_sz)) {
                res.kind = PR_HIT_INV;
                res.index = c;
                return res;
            }
        }
        return res;
    }

    /* Main 10x5 inventory (0..49) */
    for (r = 0; r < 5; r++) {
        for (c = 0; c < 10; c++) {
            int sx = L->inv_x + c * L->inv_pitch;
            int sy = L->inv_y + r * L->inv_pitch;
            if (pr_in_rect(mx, my, sx, sy, L->inv_sz, L->inv_sz)) {
                res.kind = PR_HIT_INV;
                res.index = r * 10 + c;
                return res;
            }
        }
    }

    /* Coins (50..53) & Ammo (54..57) */
    for (r = 0; r < 4; r++) {
        if (pr_in_rect(mx, my, L->coin_x, L->coin_y + r * L->small_pitch,
                       L->small_sz, L->small_sz)) {
            res.kind = PR_HIT_INV;
            res.index = 50 + r;
            return res;
        }
        if (pr_in_rect(mx, my, L->ammo_x, L->ammo_y + r * L->small_pitch,
                       L->small_sz, L->small_sz)) {
            res.kind = PR_HIT_INV;
            res.index = 54 + r;
            return res;
        }
    }

    /* Trash */
    if (pr_in_rect(mx, my, L->trash_x, L->trash_y, L->trash_sz, L->trash_sz)) {
        res.kind = PR_HIT_TRASH;
        res.index = 0;
        return res;
    }

    /* Equipment: armor 0..2 (left col) and accessories 3..7 (right col) */
    for (r = 0; r < 3; r++) {
        if (pr_in_rect(mx, my, L->eq_x, L->eq_y + r * L->eq_pitch, L->eq_sz, L->eq_sz)) {
            res.kind = PR_HIT_ARMOR;
            res.index = r;
            return res;
        }
    }
    for (r = 0; r < 5; r++) {
        if (pr_in_rect(mx, my, L->eq_x + L->eq_pitch, L->eq_y + r * L->eq_pitch,
                       L->eq_sz, L->eq_sz)) {
            res.kind = PR_HIT_ARMOR;
            res.index = 3 + r;
            return res;
        }
    }

    /* Crafting scroll buttons & grid */
    if (pr_in_rect(mx, my, L->craft_up_x, L->craft_up_y, L->craft_btn_w, L->craft_btn_h)) {
        res.kind = PR_HIT_CRAFT_UP;
        return res;
    }
    if (pr_in_rect(mx, my, L->craft_dn_x, L->craft_dn_y, L->craft_btn_w, L->craft_btn_h)) {
        res.kind = PR_HIT_CRAFT_DN;
        return res;
    }
    for (r = 0; r < L->craft_rows; r++) {
        for (c = 0; c < L->craft_cols; c++) {
            int idx = (craft_scroll + r) * L->craft_cols + c;
            int sx = L->craft_x + c * L->craft_pitch;
            int sy = L->craft_y + r * L->craft_pitch;
            if (idx < sim->world.num_available_recipes
                && pr_in_rect(mx, my, sx, sy, L->craft_sz, L->craft_sz)) {
                res.kind = PR_HIT_CRAFT;
                res.index = idx;
                return res;
            }
        }
    }

    /* Open chest (if any) */
    if (sim->players[0].chest >= 0) {
        if (pr_in_rect(mx, my, L->chest_loot_x, L->chest_loot_y, L->chest_btn_w, L->chest_btn_h)) {
            res.kind = PR_HIT_CHEST_LOOT;
            return res;
        }
        if (pr_in_rect(mx, my, L->chest_dep_x, L->chest_dep_y, L->chest_btn_w, L->chest_btn_h)) {
            res.kind = PR_HIT_CHEST_DEP;
            return res;
        }
        if (pr_in_rect(mx, my, L->chest_cls_x, L->chest_cls_y, 44, L->chest_btn_h)) {
            res.kind = PR_HIT_CHEST_CLOSE;
            return res;
        }
        for (r = 0; r < 4; r++) {
            for (c = 0; c < 10; c++) {
                int sx = L->chest_x + c * L->chest_pitch;
                int sy = L->chest_y + r * L->chest_pitch;
                if (pr_in_rect(mx, my, sx, sy, L->chest_sz, L->chest_sz)) {
                    res.kind = PR_HIT_CHEST;
                    res.index = r * 10 + c;
                    return res;
                }
            }
        }
        if (pr_in_rect(mx, my, L->chest_x - 6, L->chest_y - 22,
                       10 * L->chest_pitch + 12, 4 * L->chest_pitch + 28)) {
            res.kind = PR_HIT_PANEL_BG;
            return res;
        }
    }

    /* Panel backgrounds (prevent clicks on panel padding from swinging tools) */
    if (pr_in_rect(mx, my, L->inv_x - 6, L->inv_y - 18,
                   10 * L->inv_pitch + 96, 5 * L->inv_pitch + 24)
        || pr_in_rect(mx, my, L->craft_x - 6, L->craft_y - 22,
                      L->craft_cols * L->craft_pitch + 12,
                      L->craft_rows * L->craft_pitch + 28)
        || pr_in_rect(mx, my, L->eq_x - 6, L->eq_y - 22,
                      2 * L->eq_pitch + 12, 5 * L->eq_pitch + 28)) {
        res.kind = PR_HIT_PANEL_BG;
        return res;
    }

    return res;
}

static inline int pr_clamp_i(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline int pr_lit_floor(int v, int lo)
{
    return v < lo ? lo : v;
}

/* ---- minimal 5x7 bitmap fallback font (used only if atlas glyphs absent) */


/* Compile-time feature gates (default 0 for headless/RL builds). */
#ifndef LUMINITE_WITH_UI
#define LUMINITE_WITH_UI 0
#endif
#ifndef LUMINITE_WITH_F3
#define LUMINITE_WITH_F3 0
#endif
#ifndef LUMINITE_WITH_SDL
#define LUMINITE_WITH_SDL 0
#endif
#ifndef LUMINITE_WITH_PROFILE
#define LUMINITE_WITH_PROFILE 0
#endif
#ifndef LUMINITE_WITH_VERIFY
#define LUMINITE_WITH_VERIFY 0
#endif

int pr_init(pr_state_t *pr, int w, int h, const char *atlas_path);
void pr_destroy(pr_state_t *pr);
const la_sprite_t *pr_spr(pr_state_t *pr, const char *fmt, int id);
void pr_light_at(const tr_tick_sim_t *sim, float wx, float wy, int *lr, int *lg, int *lb);
void pr_update_camera(pr_state_t *pr, const tr_tick_sim_t *sim, int instant);
int pr_text_w(const pr_state_t *pr, const la_font_t *f, const char *s);
int pr_text_o(pr_state_t *pr, const la_font_t *f, int x, int y,
              const char *s, int r, int g, int b, int a);
void pr_render_frame(pr_state_t *pr, const tr_tick_sim_t *sim, const pr_hud_info_t *h);

void pr_draw_sky(pr_state_t *pr, const tr_tick_sim_t *sim);
void pr_fallback_tile_color(uint16_t t, int *r, int *g, int *b);
void pr_draw_world(pr_state_t *pr, const tr_tick_sim_t *sim);
void pr_draw_liquids(pr_state_t *pr, const tr_tick_sim_t *sim);
int pr_is_boss_type(int t);
const char *pr_boss_name(int t);
void pr_draw_items(pr_state_t *pr, const tr_tick_sim_t *sim);
void pr_draw_gore(pr_state_t *pr, const tr_tick_sim_t *sim);
void pr_draw_npcs(pr_state_t *pr, const tr_tick_sim_t *sim);
void pr_draw_projectiles(pr_state_t *pr, const tr_tick_sim_t *sim);
void pr_draw_dust(pr_state_t *pr, const tr_tick_sim_t *sim);
void pr_draw_player(pr_state_t *pr, const tr_tick_sim_t *sim, int pi);
void pr_draw_hud(pr_state_t *pr, const tr_tick_sim_t *sim, const pr_hud_info_t *h);
const char *pr_item_name(int32_t id, char *buf, size_t cap);
int pr_write_png(const la_fb_t *fb, const char *path);

#endif
