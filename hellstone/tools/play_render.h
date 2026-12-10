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

#include "luminite_atlas.h"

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

static void pr_draw_char_5x7(la_fb_t *fb, int x, int y, char ch, int r, int g, int b, int a)
{
    /* Compact 3x5 fallback glyph set for digits/uppercase/punctuation when no atlas. */
    static const uint16_t k_glyphs[96] = {
        0x0000, 0x2492, 0x5500, 0x5f5f, 0x3e6f, 0x524a, 0x252d, 0x2400, /*  !"#$%&' */
        0x1249, 0x4924, 0x052a, 0x04e4, 0x0012, 0x00e0, 0x0002, 0x1248, /* ()*+,-./ */
        0x7b6f, 0x2627, 0x73e7, 0x73cf, 0x5be9, 0x79cf, 0x79ef, 0x7249, /* 01234567 */
        0x7bef, 0x7bcf, 0x0404, 0x0412, 0x1241, 0x0e0e, 0x4214, 0x7252, /* 89:;<=>? */
        0x7b67, 0x2bed, 0x6beb, 0x7927, 0x6b6e, 0x79e7, 0x79e4, 0x796f, /* @ABCDEFG */
        0x5bed, 0x7497, 0x124e, 0x5aed, 0x4927, 0x5fed, 0x7b6d, 0x7b6f, /* HIJKLMNO */
        0x7be4, 0x7b6b, 0x7bed, 0x79cf, 0x7492, 0x5b6f, 0x5b6a, 0x5b7d, /* PQRSTUVW */
        0x5a5d, 0x5a92, 0x72c7, 0x6926, 0x4911, 0x6496, 0x2500, 0x0007, /* XYZ[\]^_ */
        0x4200, 0x07ef, 0x4bef, 0x0797, 0x176f, 0x07f7, 0x34e4, 0x07df, /* `abcdefg */
        0x4bed, 0x2092, 0x1096, 0x4aed, 0x2492, 0x0fed, 0x0fed, 0x076f, /* hijklmno */
        0x07ec, 0x07d9, 0x0724, 0x07cf, 0x2e43, 0x0b6f, 0x0b6a, 0x0b7d, /* pqrstuvw */
        0x0a5d, 0x0b57, 0x07c7, 0x34c3, 0x2492, 0x6236, 0x0520, 0x0000  /* xyz{|}~  */
    };
    int idx = (int)(unsigned char)ch - 32;
    uint16_t bits;
    int gx, gy;
    if (idx < 0 || idx >= 96)
        return;
    bits = k_glyphs[idx];
    for (gy = 0; gy < 5; gy++) {
        for (gx = 0; gx < 3; gx++) {
            int shift = (4 - gy) * 3 + (2 - gx);
            if ((bits >> shift) & 1u)
                la_fill(fb, x + gx * 2, y + gy * 2, 2, 2, r, g, b, a);
        }
    }
}

static int pr_text_w(const pr_state_t *pr, const la_font_t *f, const char *s)
{
    if (f && f->ok)
        return la_text_w(f, s);
    return (int)strlen(s) * 8;
}

static int pr_text_o(pr_state_t *pr, const la_font_t *f, int x, int y,
                     const char *s, int r, int g, int b, int a)
{
    if (f && f->ok)
        return la_text_o(&pr->fb, f, x, y, s, r, g, b, a);
    for (; *s; s++) {
        pr_draw_char_5x7(&pr->fb, x + 1, y + 1, *s, 0, 0, 0, a * 3 / 4);
        pr_draw_char_5x7(&pr->fb, x, y, *s, r, g, b, a);
        x += 8;
    }
    return x;
}

/* ---- init / free / sprite cache ---------------------------------------- */

static int pr_init(pr_state_t *pr, int w, int h, const char *atlas_path)
{
    memset(pr, 0, sizeof(*pr));
    pr->fb.w = w;
    pr->fb.h = h;
    pr->fb.px = (uint8_t *)calloc((size_t)w * (size_t)h * 4u, 1);
    if (!pr->fb.px)
        return -1;
    if (atlas_path && atlas_path[0] && la_open(&pr->atlas, atlas_path) == 0) {
        pr->has_atlas = 1;
        (void)la_font_load(&pr->atlas, &pr->f9, 9);
        (void)la_font_load(&pr->atlas, &pr->f10, 10);
        (void)la_font_load(&pr->atlas, &pr->f16, 16);
    }
    return 0;
}

static void pr_destroy(pr_state_t *pr)
{
    if (!pr)
        return;
    free(pr->fb.px);
    pr->fb.px = NULL;
    if (pr->has_atlas) {
        free(pr->atlas.htab);
        if (pr->atlas.map && pr->atlas.map != MAP_FAILED)
            munmap((void *)(uintptr_t)pr->atlas.map, pr->atlas.map_len);
        pr->has_atlas = 0;
    }
}

static const la_sprite_t *pr_spr(pr_state_t *pr, const char *fmt, int id)
{
    uint32_t h, k, idx;
    if (!pr->has_atlas)
        return NULL;
    h = ((uint32_t)(uintptr_t)fmt * 2654435761u) ^ ((uint32_t)id * 40503u);
    for (k = 0; k < 16; k++) {
        pr_spr_entry_t *e;
        idx = (h + k) & (PR_SPR_CACHE_N - 1);
        e = &pr->cache[idx];
        if (e->fmt == fmt && e->id == id)
            return e->ok ? &e->spr : NULL;
        if (!e->fmt) {
            char name[64];
            snprintf(name, sizeof(name), fmt, id);
            e->fmt = fmt;
            e->id = id;
            e->ok = (uint8_t)(la_get(&pr->atlas, name, &e->spr) == 0);
            return e->ok ? &e->spr : NULL;
        }
    }
    return NULL;
}

static void pr_light_at(const tr_tick_sim_t *sim, float wx, float wy,
                        int *lr, int *lg, int *lb)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t tx = (int32_t)(wx / 16.0f);
    int32_t ty = (int32_t)(wy / 16.0f);
    uint8_t r = 180, g = 180, b = 180;
    if (sim->client.on && tx >= 0 && ty >= 0 && tx < w->width && ty < w->height)
        tr_light_get_color_rgb(sim, tx, ty, &r, &g, &b);
    *lr = (int)r;
    *lg = (int)g;
    *lb = (int)b;
}

/* ---- camera & world layers --------------------------------------------- */

static void pr_update_camera(pr_state_t *pr, const tr_tick_sim_t *sim, int instant)
{
    if (pr->cam_locked)
        return;
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    float tx = p->position.x + (float)p->width * 0.5f - (float)pr->fb.w * 0.5f;
    float ty = p->position.y + (float)p->height * 0.5f - (float)pr->fb.h * 0.5f;
    float minx = 41.0f * 16.0f;
    float miny = 41.0f * 16.0f;
    float maxx = (float)(w->width - 42) * 16.0f - (float)pr->fb.w;
    float maxy = (float)(w->height - 42) * 16.0f - (float)pr->fb.h;
    if (tx < minx) tx = minx;
    if (ty < miny) ty = miny;
    if (tx > maxx) tx = maxx;
    if (ty > maxy) ty = maxy;
    if (!pr->cam_init || instant) {
        pr->cam_x = tx;
        pr->cam_y = ty;
        pr->cam_init = 1;
    } else {
        pr->cam_x += (tx - pr->cam_x) * 0.25f;
        pr->cam_y += (ty - pr->cam_y) * 0.25f;
    }
}

static int pr_lerp_i(int a, int b, float t)
{
    return a + (int)((float)(b - a) * t + 0.5f);
}

static uint32_t pr_sky_hash(uint32_t x, uint32_t y)
{
    uint32_t h = x * 374761393u + y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static void pr_draw_bg_layer(la_fb_t *fb, const la_sprite_t *s, int top_y, int scroll_x,
                             float scale, int clip_y, int tr, int tg, int tb, int extend_bottom)
{
    int sw, sh, y, y_end, x, x_off;
    if (!s || !s->px || scale <= 0.0f || clip_y <= 0)
        return;
    sw = (int)floorf((float)s->w * scale + 0.5f);
    sh = (int)floorf((float)s->h * scale + 0.5f);
    if (sw <= 0 || sh <= 0)
        return;
    if (clip_y > fb->h)
        clip_y = fb->h;
    x_off = scroll_x % sw;
    if (x_off < 0)
        x_off += sw;
    y_end = top_y + sh;
    if (y_end > clip_y)
        y_end = clip_y;
    for (y = top_y < 0 ? 0 : top_y; y < y_end; y++) {
        int sy = (int)((float)(y - top_y) / scale);
        const uint8_t *row;
        uint8_t *dst = fb->px + (size_t)y * (size_t)fb->w * 4u;
        if (sy < 0) sy = 0;
        if (sy >= s->h) sy = s->h - 1;
        row = s->px + (size_t)sy * (size_t)s->w * 4u;
        for (x = 0; x < fb->w; x++) {
            int dx = x + x_off;
            int sx;
            const uint8_t *p;
            if (dx >= sw)
                dx %= sw;
            sx = (int)((float)dx / scale);
            if (sx >= s->w)
                sx = s->w - 1;
            p = row + (size_t)sx * 4u;
            if (p[3])
                la_blend(dst + (size_t)x * 4u, p[0] * tr / 255, p[1] * tg / 255,
                         p[2] * tb / 255, p[3]);
        }
    }
    if (extend_bottom && top_y + sh < clip_y && top_y + sh > 0) {
        const uint8_t *bot = s->px + (size_t)(s->h - 1) * (size_t)s->w * 4u;
        int br = bot[0] * tr / 255;
        int bg = bot[1] * tg / 255;
        int bb = bot[2] * tb / 255;
        if (bot[3] > 200)
            la_fill(fb, 0, top_y + sh, fb->w, clip_y - (top_y + sh), br, bg, bb, 255);
    }
}

static void pr_draw_sky(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    la_fb_t *fb = &pr->fb;
    const la_sprite_t *bg0 = pr_spr(pr, "Background_%d", 0);
    double surf_px = sim->world.world_surface * 16.0;
    double grass_y = (sim->world.spawn_tile_y > 20 ? (double)sim->world.spawn_tile_y
                                                   : sim->world.world_surface * 0.62) * 16.0;
    int surf_clip = (int)floor(surf_px - (double)pr->cam_y);
    float dawn = 0.0f, dusk = 0.0f, night = 0.0f;
    int top_r, top_g, top_b, mid_r, mid_g, mid_b, bot_r, bot_g, bot_b;
    int x, y;

    /* Underworld parallax background when camera is in Hell (bottom 230 tiles) */
    if ((pr->cam_y + (float)fb->h * 0.5f) / 16.0f > (float)(sim->world.max_tiles_y - 230)) {
        static const int k_uw_layers[] = { 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 };
        size_t li;
        for (y = 0; y < fb->h; y++) {
            float t = (float)y / (float)fb->h;
            la_fill(fb, 0, y, fb->w, 1,
                    pr_lerp_i(18, 145, t), pr_lerp_i(6, 38, t), pr_lerp_i(10, 14, t), 255);
        }
        for (li = 0; li < sizeof(k_uw_layers) / sizeof(k_uw_layers[0]); li++) {
            const la_sprite_t *uw = pr_spr(pr, "Underworld_%d", k_uw_layers[li]);
            if (uw) {
                float par = 0.05f + 0.04f * (float)li;
                int top_y = (fb->h / 2) - (uw->h / 2) + 24;
                if (k_uw_layers[li] <= 2)
                    top_y = fb->h - uw->h;
                pr_draw_bg_layer(fb, uw, top_y, (int)(pr->cam_x * par), 1.0f, fb->h, 255, 255, 255, 0);
            }
        }
        return;
    }

    if (sim->world.day_time) {
        if (sim->world.time < 7200.0)
            dawn = (float)(1.0 - sim->world.time / 7200.0);
        else if (sim->world.time > 46800.0)
            dusk = (float)((sim->world.time - 46800.0) / 7200.0);
    } else {
        night = 1.0f;
        if (sim->world.time < 2700.0) {
            dusk = (float)(1.0 - sim->world.time / 2700.0) * 0.55f;
            night = 1.0f - dusk * 0.6f;
        } else if (sim->world.time > 29700.0) {
            dawn = (float)((sim->world.time - 29700.0) / 2700.0) * 0.55f;
            night = 1.0f - dawn * 0.6f;
        }
    }

    top_r = pr_lerp_i(74, 8, night);
    top_g = pr_lerp_i(102, 11, night);
    top_b = pr_lerp_i(252, 28, night);
    mid_r = pr_lerp_i(118, 12, night);
    mid_g = pr_lerp_i(158, 17, night);
    mid_b = pr_lerp_i(255, 40, night);
    bot_r = pr_lerp_i(170, 18, night);
    bot_g = pr_lerp_i(208, 25, night);
    bot_b = pr_lerp_i(255, 56, night);

    if (dawn > 0.0f) {
        top_r = pr_lerp_i(top_r, 64, dawn * 0.7f);
        top_g = pr_lerp_i(top_g, 82, dawn * 0.7f);
        top_b = pr_lerp_i(top_b, 178, dawn * 0.7f);
        mid_r = pr_lerp_i(mid_r, 198, dawn * 0.75f);
        mid_g = pr_lerp_i(mid_g, 146, dawn * 0.75f);
        mid_b = pr_lerp_i(mid_b, 182, dawn * 0.75f);
        bot_r = pr_lerp_i(bot_r, 250, dawn * 0.85f);
        bot_g = pr_lerp_i(bot_g, 186, dawn * 0.85f);
        bot_b = pr_lerp_i(bot_b, 128, dawn * 0.85f);
    }
    if (dusk > 0.0f) {
        top_r = pr_lerp_i(top_r, 44, dusk * 0.8f);
        top_g = pr_lerp_i(top_g, 48, dusk * 0.8f);
        top_b = pr_lerp_i(top_b, 128, dusk * 0.8f);
        mid_r = pr_lerp_i(mid_r, 172, dusk * 0.8f);
        mid_g = pr_lerp_i(mid_g, 96, dusk * 0.8f);
        mid_b = pr_lerp_i(mid_b, 146, dusk * 0.8f);
        bot_r = pr_lerp_i(bot_r, 244, dusk * 0.9f);
        bot_g = pr_lerp_i(bot_g, 134, dusk * 0.9f);
        bot_b = pr_lerp_i(bot_b, 92, dusk * 0.9f);
    }

    for (y = 0; y < fb->h; y++) {
        double wy = (double)pr->cam_y + (double)y;
        int cr, cg, cb;
        if (wy < surf_px) {
            float f = (float)y / (float)(fb->h > 1 ? fb->h - 1 : 1);
            if (f < 0.5f) {
                float u = f * 2.0f;
                cr = pr_lerp_i(top_r, mid_r, u);
                cg = pr_lerp_i(top_g, mid_g, u);
                cb = pr_lerp_i(top_b, mid_b, u);
            } else {
                float u = (f - 0.5f) * 2.0f;
                cr = pr_lerp_i(mid_r, bot_r, u);
                cg = pr_lerp_i(mid_g, bot_g, u);
                cb = pr_lerp_i(mid_b, bot_b, u);
            }
            if (bg0 && bg0->px && night < 0.4f) {
                int sy0 = (int)(f * (float)(bg0->h - 1));
                const uint8_t *sp = bg0->px + ((size_t)sy0 * (size_t)bg0->w + (size_t)(bg0->w / 2)) * 4u;
                float bw = 0.85f * (1.0f - night) * (1.0f - dawn * 0.7f) * (1.0f - dusk * 0.7f);
                cr = pr_lerp_i(cr, sp[0], bw);
                cg = pr_lerp_i(cg, sp[1], bw);
                cb = pr_lerp_i(cb, sp[2], bw);
            }
            cr = pr_clamp_i(cr, 0, 255);
            cg = pr_clamp_i(cg, 0, 255);
            cb = pr_clamp_i(cb, 0, 255);
        } else {
            cr = 14; cg = 10; cb = 9;
        }
        for (x = 0; x < fb->w; x++) {
            uint8_t *px = fb->px + ((size_t)y * (size_t)fb->w + (size_t)x) * 4u;
            px[0] = (uint8_t)cr;
            px[1] = (uint8_t)cg;
            px[2] = (uint8_t)cb;
            px[3] = 255;
        }
    }

    /* Subtle starry night sky */
    if (night > 0.2f && surf_clip > 0) {
        int cell_sz = 26;
        int max_y = surf_clip < fb->h ? surf_clip : fb->h;
        int par_x = (int)(pr->cam_x * 0.04f);
        int par_y = (int)(pr->cam_y * 0.02f);
        int gx0 = par_x / cell_sz - 1, gx1 = (par_x + fb->w) / cell_sz + 1;
        int gy0 = par_y / cell_sz - 1, gy1 = (par_y + max_y) / cell_sz + 1;
        int gx, gy;
        for (gy = gy0; gy <= gy1; gy++) {
            for (gx = gx0; gx <= gx1; gx++) {
                uint32_t h = pr_sky_hash((uint32_t)(gx + 4096), (uint32_t)(gy + 4096));
                int sx, sy, sr, sg, sb, sa;
                float alt, tw;
                if ((h & 7u) != 0u)
                    continue;
                sx = gx * cell_sz + (int)((h >> 4) % (uint32_t)cell_sz) - par_x;
                sy = gy * cell_sz + (int)((h >> 12) % (uint32_t)cell_sz) - par_y;
                if (sx < 1 || sx >= fb->w - 1 || sy < 1 || sy >= max_y - 1)
                    continue;
                alt = 1.0f - (float)sy / (float)fb->h;
                if (alt < 0.15f)
                    continue;
                tw = 0.65f + 0.35f * sinf((float)sim->world.time * 0.025f + (float)(h & 1023u));
                sa = (int)(night * alt * tw * 220.0f);
                if (sa < 20)
                    continue;
                sr = 215 + (int)((h >> 20) & 31u);
                sg = 225 + (int)((h >> 24) & 31u);
                sb = 240 + (int)((h >> 28) & 15u);
                la_blend(fb->px + ((size_t)sy * (size_t)fb->w + (size_t)sx) * 4u, sr, sg, sb, sa);
            }
        }
    }

    /* Sun / Moon arc */
    if (surf_clip > 0) {
        double len = sim->world.day_time ? 54000.0 : 32400.0;
        double f = sim->world.time / len;
        float sx = (float)(f * (double)(fb->w + 160)) - 80.0f;
        float sy = (float)((double)fb->h * 0.34 - sin(f * 3.14159265) * (double)fb->h * 0.24);
        if (sy < (float)surf_clip + 40.0f) {
            if (sim->world.day_time) {
                const la_sprite_t *s = pr_spr(pr, "Sun", 0);
                if (s)
                    la_blit_rot(fb, s, 0, 0, s->w, s->h, sx, sy,
                                (float)s->w * 0.5f, (float)s->h * 0.5f,
                                0.0f, 1.0f, 0, 255, 255, 245, 255);
            } else {
                const la_sprite_t *s = pr_spr(pr, "Moon_%d", sim->world.moon_type);
                if (!s) s = pr_spr(pr, "Moon_%d", 0);
                if (s) {
                    int ph = sim->world.moon_phase & 7;
                    la_blit_rot(fb, s, 0, ph * 50, 50, 50, sx, sy,
                                25.0f, 25.0f, 0.0f, 1.0f, 0, 240, 245, 255, 255);
                }
            }
        }
    }

    /* Biome-driven parallax mountain & hill layers anchored to surface horizon */
    if (surf_clip > 0) {
        float h0 = (float)fb->h * 0.56f;
        float horizon_y = (float)(grass_y - (double)pr->cam_y);
        float bg_scale_h = (float)fb->h / 540.0f;
        int far_id = 7, mid_id = 8, near_id = 9;
        switch (sim->world.bg_style) {
        case 1: far_id = 14; mid_id = 15; near_id = 16; break; /* Corruption */
        case 2: far_id = 21; mid_id = 22; near_id = 23; break; /* Desert */
        case 3: far_id = 24; mid_id = 25; near_id = 26; break; /* Jungle */
        case 6: far_id = 38; mid_id = 39; near_id = 40; break; /* Hallow */
        case 7: far_id = 32; mid_id = 33; near_id = 34; break; /* Snow */
        case 8: far_id = 17; mid_id = 18; near_id = 19; break; /* Crimson */
        default: {
            static const int k_far[] = { 7, 174, 177, 180, 183, 186, 189, 192 };
            static const int k_mid[] = { 8, 175, 178, 181, 184, 187, 190, 193 };
            static const int k_near[] = { 9, 176, 179, 182, 185, 188, 191, 194 };
            int st = sim->world.world_gen_tree_bg1;
            if (st < 0 || st >= 8) st = 0;
            far_id = k_far[st];
            mid_id = k_mid[st];
            near_id = k_near[st];
            break;
        }
        }
        {
            const la_sprite_t *mtn = pr_spr(pr, "Background_%d", far_id);
            if (!mtn) mtn = pr_spr(pr, "Background_%d", 7);
            if (mtn) {
                float msc = 0.85f * (bg_scale_h < 0.75f ? 0.75f : bg_scale_h);
                int mtop = (int)(h0 + (horizon_y - h0) * 0.22f - 180.0f * msc);
                int mr = pr_lerp_i(185, 14, night);
                int mg = pr_lerp_i(210, 18, night);
                int mb = pr_lerp_i(242, 30, night);
                pr_draw_bg_layer(fb, mtn, mtop, (int)(pr->cam_x * 0.12f), msc, surf_clip, mr, mg, mb, 1);
            }
        }
        {
            const la_sprite_t *mid = pr_spr(pr, "Background_%d", mid_id);
            if (!mid) mid = pr_spr(pr, "Background_%d", 8);
            if (mid) {
                float msc = 0.82f * (bg_scale_h < 0.75f ? 0.75f : bg_scale_h);
                int mtop = (int)(h0 + (horizon_y - h0) * 0.36f - 110.0f * msc);
                int mr = pr_lerp_i(205, 14, night);
                int mg = pr_lerp_i(225, 18, night);
                int mb = pr_lerp_i(238, 28, night);
                pr_draw_bg_layer(fb, mid, mtop, (int)(pr->cam_x * 0.22f), msc, surf_clip, mr, mg, mb, 1);
            }
        }
        {
            const la_sprite_t *near_bg = pr_spr(pr, "Background_%d", near_id);
            if (near_bg) {
                float msc = 0.80f * (bg_scale_h < 0.75f ? 0.75f : bg_scale_h);
                int mtop = (int)(h0 + (horizon_y - h0) * 0.50f - 40.0f * msc);
                int mr = pr_lerp_i(215, 12, night);
                int mg = pr_lerp_i(232, 16, night);
                int mb = pr_lerp_i(228, 26, night);
                pr_draw_bg_layer(fb, near_bg, mtop, (int)(pr->cam_x * 0.34f), msc, surf_clip, mr, mg, mb, 1);
            }
        }
    }
}

static int pr_slope_keep(int slope, int px, int py)
{
    switch (slope) {
    case 1: return py >= px;
    case 2: return py >= 15 - px;
    case 3: return py <= 15 - px;
    case 4: return py <= px;
    default: return 1;
    }
}

static inline uint8_t pr_max4_u8(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    uint8_t m = a > b ? a : b;
    if (c > m) m = c;
    if (d > m) m = d;
    return m;
}

/* Smooth 4-corner tile lighting matching Terraria's Lighting.GetCornerColors:
 * each corner takes the peak light from the 4 tiles meeting at that vertex so
 * exposed surface tiles receive full sunlight instead of solid-decay dimming. */
static void pr_tile_corner_light(const tr_tick_sim_t *sim, int32_t tx, int32_t ty,
                                 uint8_t out_r[4], uint8_t out_g[4], uint8_t out_b[4])
{
    uint8_t cr[9], cg[9], cb[9];
    int dx, dy, k = 0;
    if (!sim->client.on) {
        for (k = 0; k < 4; k++) { out_r[k] = 200; out_g[k] = 200; out_b[k] = 200; }
        return;
    }
    for (dy = -1; dy <= 1; dy++) {
        for (dx = -1; dx <= 1; dx++) {
            tr_light_get_color_rgb(sim, tx + dx, ty + dy, &cr[k], &cg[k], &cb[k]);
            k++;
        }
    }
    /* Grid indices: 0=UL 1=U 2=UR / 3=L 4=C 5=R / 6=DL 7=D 8=DR */
    out_r[0] = pr_max4_u8(cr[4], cr[3], cr[1], cr[0]);
    out_g[0] = pr_max4_u8(cg[4], cg[3], cg[1], cg[0]);
    out_b[0] = pr_max4_u8(cb[4], cb[3], cb[1], cb[0]);

    out_r[1] = pr_max4_u8(cr[4], cr[5], cr[1], cr[2]);
    out_g[1] = pr_max4_u8(cg[4], cg[5], cg[1], cg[2]);
    out_b[1] = pr_max4_u8(cb[4], cb[5], cb[1], cb[2]);

    out_r[2] = pr_max4_u8(cr[4], cr[3], cr[7], cr[6]);
    out_g[2] = pr_max4_u8(cg[4], cg[3], cg[7], cg[6]);
    out_b[2] = pr_max4_u8(cb[4], cb[3], cb[7], cb[6]);

    out_r[3] = pr_max4_u8(cr[4], cr[5], cr[7], cr[8]);
    out_g[3] = pr_max4_u8(cg[4], cg[5], cg[7], cg[8]);
    out_b[3] = pr_max4_u8(cb[4], cb[5], cb[7], cb[8]);
}

static void pr_blit_tile_4c(la_fb_t *fb, const la_sprite_t *s, int fx, int fy,
                            int dx, int dy, int half, int slope,
                            const uint8_t lr[4], const uint8_t lg[4], const uint8_t lb[4])
{
    int x, y;
    if (!s)
        return;
    for (y = 0; y < 16; y++) {
        int sy = fy + y, oy = dy + y;
        int wy0 = 15 - y, wy1 = y;
        int rl = ((int)lr[0] * wy0 + (int)lr[2] * wy1) / 15;
        int gl = ((int)lg[0] * wy0 + (int)lg[2] * wy1) / 15;
        int bl = ((int)lb[0] * wy0 + (int)lb[2] * wy1) / 15;
        int rr = ((int)lr[1] * wy0 + (int)lr[3] * wy1) / 15;
        int gr = ((int)lg[1] * wy0 + (int)lg[3] * wy1) / 15;
        int br = ((int)lb[1] * wy0 + (int)lb[3] * wy1) / 15;
        if (half) {
            if (y < 8) continue;
            sy = fy + y - 8;
        }
        if (oy < 0 || oy >= fb->h || sy < 0 || sy >= s->h)
            continue;
        for (x = 0; x < 16; x++) {
            int sx = fx + x, ox = dx + x;
            const uint8_t *p;
            if (ox < 0 || ox >= fb->w || sx < 0 || sx >= s->w)
                continue;
            if (slope && !pr_slope_keep(slope, x, y))
                continue;
            p = s->px + ((size_t)sy * (size_t)s->w + (size_t)sx) * 4u;
            if (p[3]) {
                int wx0 = 15 - x, wx1 = x;
                int cr = (rl * wx0 + rr * wx1) / 15;
                int cg = (gl * wx0 + gr * wx1) / 15;
                int cb = (bl * wx0 + br * wx1) / 15;
                la_blend(fb->px + ((size_t)oy * (size_t)fb->w + (size_t)ox) * 4u,
                         p[0] * cr / 255, p[1] * cg / 255, p[2] * cb / 255, p[3]);
            }
        }
    }
}

static void pr_blit_tile(la_fb_t *fb, const la_sprite_t *s, int fx, int fy,
                         int dx, int dy, int half, int slope, int lr, int lg, int lb)
{
    int x, y;
    if (!s)
        return;
    for (y = 0; y < 16; y++) {
        int sy = fy + y, oy = dy + y;
        if (half) {
            if (y < 8) continue;
            sy = fy + y - 8;
        }
        if (oy < 0 || oy >= fb->h || sy < 0 || sy >= s->h)
            continue;
        for (x = 0; x < 16; x++) {
            int sx = fx + x, ox = dx + x;
            const uint8_t *p;
            if (ox < 0 || ox >= fb->w || sx < 0 || sx >= s->w)
                continue;
            if (slope && !pr_slope_keep(slope, x, y))
                continue;
            p = s->px + ((size_t)sy * (size_t)s->w + (size_t)sx) * 4u;
            if (p[3])
                la_blend(fb->px + ((size_t)oy * (size_t)fb->w + (size_t)ox) * 4u,
                         p[0] * lr / 255, p[1] * lg / 255, p[2] * lb / 255, p[3]);
        }
    }
}

static void pr_fallback_tile_color(uint16_t t, int *r, int *g, int *b)
{
    switch (t) {
    case 0: *r = 151; *g = 107; *b = 75; break;  /* Dirt */
    case 1: *r = 128; *g = 128; *b = 128; break; /* Stone */
    case 2: *r = 56;  *g = 168; *b = 64; break;  /* Grass */
    case 4: *r = 255; *g = 210; *b = 80; break;  /* Torch */
    case 5: *r = 115; *g = 80;  *b = 50; break;  /* Tree */
    case 6: *r = 175; *g = 148; *b = 128; break; /* Iron */
    case 7: *r = 196; *g = 116; *b = 64; break;  /* Copper */
    case 8: *r = 235; *g = 200; *b = 60; break;  /* Gold */
    case 9: *r = 195; *g = 205; *b = 215; break; /* Silver */
    default: *r = 130; *g = 120; *b = 110; break;
    }
}

static int pr_tile_is_solid_at(const tr_world_t *w, const tr_tick_sim_t *sim,
                               int32_t tx, int32_t ty)
{
    size_t id;
    uint32_t bits;
    uint16_t t;
    if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
        return 1;
    id = tr_tile_id(w, tx, ty);
    bits = w->state[id].bits;
    if (!(bits & TR_STATE_ACTIVE) || (bits & TR_STATE_ACTUATED))
        return 0;
    t = w->tile_type[id];
    return (t < 699 && sim->world.tile_solid[t]) ? 1 : 0;
}

/* Standard Terraria 16-neighbor autotile coordinates (18px stride, 3 variants)
 * for non-frameImportant terrain tiles whose checkpoint frame_x/frame_y is -1. */
static void pr_autotile_frame(const tr_world_t *w, const tr_tick_sim_t *sim,
                              int32_t tx, int32_t ty, int *out_fx, int *out_fy)
{
    int u = pr_tile_is_solid_at(w, sim, tx, ty - 1);
    int d = pr_tile_is_solid_at(w, sim, tx, ty + 1);
    int l = pr_tile_is_solid_at(w, sim, tx - 1, ty);
    int r = pr_tile_is_solid_at(w, sim, tx + 1, ty);
    int v = (int)(((uint32_t)tx * 7u + (uint32_t)ty * 13u) % 3u);
    int fx = 18 + v * 18, fy = 18;

    if (u && d && l && r) {
        fx = 18 + v * 18; fy = 18;
    } else if (!u && d && l && r) {
        fx = 18 + v * 18; fy = 0;
    } else if (u && !d && l && r) {
        fx = 18 + v * 18; fy = 36;
    } else if (u && d && !l && r) {
        fx = 0; fy = v * 18;
    } else if (u && d && l && !r) {
        fx = 72; fy = v * 18;
    } else if (!u && d && !l && r) {
        fx = v * 36; fy = 54;
    } else if (!u && d && l && !r) {
        fx = 18 + v * 36; fy = 54;
    } else if (u && !d && !l && r) {
        fx = v * 36; fy = 72;
    } else if (u && !d && l && !r) {
        fx = 18 + v * 36; fy = 72;
    } else if (!u && !d && l && r) {
        fx = 108 + v * 18; fy = 72;
    } else if (u && d && !l && !r) {
        fx = 90; fy = v * 18;
    } else if (!u && d && !l && !r) {
        fx = 108 + v * 18; fy = 0;
    } else if (u && !d && !l && !r) {
        fx = 108 + v * 18; fy = 54;
    } else if (!u && !d && !l && r) {
        fx = 162; fy = v * 18;
    } else if (!u && !d && l && !r) {
        fx = 216; fy = v * 18;
    } else {
        fx = 162 + v * 18; fy = 54;
    }
    *out_fx = fx;
    *out_fy = fy;
}

static void pr_blit_liquid(la_fb_t *fb, const la_sprite_t *s, int dx, int dy,
                           int hpx, int is_surface, int solid_slope,
                           int lr, int lg, int lb, int a)
{
    int x, y;
    int top_off = 16 - hpx;
    for (y = 0; y < hpx; y++) {
        int oy = dy + y;
        int ty_px = top_off + y;
        int sy;
        if (oy < 0 || oy >= fb->h)
            continue;
        if (is_surface)
            sy = y < s->h ? y : (s->h - 1);
        else
            sy = (s->h >= 16) ? (4 + (y % 12)) : (y % s->h);
        for (x = 0; x < 16; x++) {
            int ox = dx + x;
            int sx = x < s->w ? x : (x % s->w);
            const uint8_t *p;
            if (ox < 0 || ox >= fb->w)
                continue;
            if (solid_slope && pr_slope_keep(solid_slope, x, ty_px))
                continue;
            p = s->px + ((size_t)sy * (size_t)s->w + (size_t)sx) * 4u;
            if (p[3])
                la_blend(fb->px + ((size_t)oy * (size_t)fb->w + (size_t)ox) * 4u,
                         p[0] * lr / 255, p[1] * lg / 255, p[2] * lb / 255,
                         p[3] * a / 255);
        }
    }
}

static void pr_draw_world(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    const tr_world_t *w = &sim->ck->world;
    la_fb_t *fb = &pr->fb;
    int32_t tx0 = (int32_t)floorf(pr->cam_x / 16.0f) - 2;
    int32_t ty0 = (int32_t)floorf(pr->cam_y / 16.0f) - 2;
    int32_t tx1 = tx0 + fb->w / 16 + 5;
    int32_t ty1 = ty0 + fb->h / 16 + 5;
    int32_t tx, ty;
    int pass;
    int32_t surf = (int32_t)sim->world.world_surface;

    /* Underground cave wall backdrop (seamless dirt/rock fill, not Underworld) */
    {
        const la_sprite_t *ug_dirt = pr_spr(pr, "Background_%d", 1);
        const la_sprite_t *ug_rock = pr_spr(pr, "Background_%d", 3);
        int32_t rock_y = (int32_t)sim->world.rock_layer;
        for (tx = tx0; tx <= tx1; tx++) {
            for (ty = ty0; ty <= ty1; ty++) {
                uint8_t lr = 160, lg = 160, lb = 160;
                const la_sprite_t *bg;
                int dx, dy;
                if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height
                    || ty < surf || ty >= sim->world.max_tiles_y - 200)
                    continue;
                if (sim->client.on)
                    tr_light_get_color_rgb(sim, tx, ty, &lr, &lg, &lb);
                if (lr == 0 && lg == 0 && lb == 0)
                    continue;
                dx = (int)floorf((float)tx * 16.0f - pr->cam_x);
                dy = (int)floorf((float)ty * 16.0f - pr->cam_y);
                bg = (ty < rock_y) ? ug_dirt : ug_rock;
                if (bg && bg->w >= 32 && bg->h >= 32 && (bg->w % 16) == 0 && (bg->h % 16) == 0) {
                    int sx = ((tx * 16) % bg->w + bg->w) % bg->w;
                    int sy = ((ty * 16) % bg->h + bg->h) % bg->h;
                    la_blit(fb, bg, sx, sy, 16, 16, dx, dy, 0, (int)lr, (int)lg, (int)lb, 255);
                } else {
                    int br = (ty < rock_y) ? 74 : 52;
                    int bgc = (ty < rock_y) ? 54 : 52;
                    int bb = (ty < rock_y) ? 40 : 58;
                    la_fill(fb, dx, dy, 16, 16,
                            br * (int)lr / 255, bgc * (int)lg / 255, bb * (int)lb / 255, 255);
                }
            }
        }
    }

    /* Walls */
    for (tx = tx0; tx <= tx1; tx++) {
        for (ty = ty0; ty <= ty1; ty++) {
            size_t id;
            uint16_t wt;
            uint8_t lr = 160, lg = 160, lb = 160;
            const la_sprite_t *s;
            uint32_t bits;
            int fx, fy;
            if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
                continue;
            id = tr_tile_id(w, tx, ty);
            wt = w->wall_type[id];
            if (!wt || (w->visibility && (w->visibility[id] & TR_VIS_WALL_INVISIBLE)))
                continue;
            if (sim->client.on)
                tr_light_get_color_rgb(sim, tx, ty, &lr, &lg, &lb);
            s = pr_spr(pr, "Wall_%d", (int)wt);
            if (s) {
                bits = w->state[id].bits;
                fx = (int)((bits >> 17) & 15u) * 36;
                fy = (int)((bits >> 21) & 7u) * 36 + (int)((bits >> 15) & 3u) * 180;
                if (fx == 0 && fy == 0) {
                    fx = 36;
                    fy = 36;
                }
                la_blit(fb, s, fx, fy, 32, 32,
                        (int)floorf((float)tx * 16.0f - 8.0f - pr->cam_x),
                        (int)floorf((float)ty * 16.0f - 8.0f - pr->cam_y),
                        0, (int)lr, (int)lg, (int)lb, 255);
            } else {
                la_fill(fb, (int)floorf((float)tx * 16.0f - pr->cam_x),
                        (int)floorf((float)ty * 16.0f - pr->cam_y), 16, 16,
                        60 * (int)lr / 255, 46 * (int)lg / 255, 36 * (int)lb / 255, 255);
            }
        }
    }

    /* Tiles: pass 0 non-solid decor (trees, torches, plants), pass 1 solids */
    for (pass = 0; pass < 2; pass++) {
        for (tx = tx0; tx <= tx1; tx++) {
            for (ty = ty0; ty <= ty1; ty++) {
                size_t id;
                uint16_t t;
                uint32_t bits;
                uint8_t lr = 200, lg = 200, lb = 200;
                const la_sprite_t *s;
                int fx, fy, dx, dy, is_tree;
                if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
                    continue;
                id = tr_tile_id(w, tx, ty);
                bits = w->state[id].bits;
                if (!(bits & TR_STATE_ACTIVE) || (bits & TR_STATE_ACTUATED))
                    continue;
                if (w->visibility && (w->visibility[id] & TR_VIS_TILE_INVISIBLE))
                    continue;
                t = w->tile_type[id];
                is_tree = (t == 5 || t == 323 || t == 72);
                if ((pass == 0) != (is_tree || (t < 699 && !sim->world.tile_solid[t])))
                    continue;
                dx = (int)floorf((float)tx * 16.0f - pr->cam_x);
                dy = (int)floorf((float)ty * 16.0f - pr->cam_y);
                if (sim->client.on)
                    tr_light_get_color_rgb(sim, tx, ty, &lr, &lg, &lb);
                if (w->visibility && (w->visibility[id] & TR_VIS_TILE_FULLBRIGHT)) {
                    lr = 255; lg = 255; lb = 255;
                }
                if (t == 4 || t == 215 || t == 17 || t == 77) {
                    lr = (uint8_t)pr_lit_floor((int)lr, 235);
                    lg = (uint8_t)pr_lit_floor((int)lg, 220);
                    lb = (uint8_t)pr_lit_floor((int)lb, 200);
                }
                s = pr_spr(pr, "Tiles_%d", (int)t);
                fx = (int)w->state[id].frame_x;
                fy = (int)w->state[id].frame_y;
                if (fx < 0 || fy < 0
                    || (fx == 0 && fy == 0 && t < 699
                        && sim->world.tile_solid[t] && !sim->world.tile_frame_important[t]))
                    pr_autotile_frame(w, sim, tx, ty, &fx, &fy);
                if (t < 699 && sim->world.tile_frame[t] > 0) {
                    if (t == 17 || t == 77 || t == 133)
                        fy += 38 * sim->world.tile_frame[t];
                    else if (t == 215 || t == 31 || t == 12)
                        fy += 36 * sim->world.tile_frame[t];
                }
                if (s) {
                    if (pass == 1) {
                        uint8_t clr[4], clg[4], clb[4];
                        pr_tile_corner_light(sim, tx, ty, clr, clg, clb);
                        if (w->visibility && (w->visibility[id] & TR_VIS_TILE_FULLBRIGHT)) {
                            int ci;
                            for (ci = 0; ci < 4; ci++) { clr[ci] = 255; clg[ci] = 255; clb[ci] = 255; }
                        }
                        pr_blit_tile_4c(fb, s, fx, fy, dx, dy,
                                        (int)((bits >> 24) & 1u),
                                        (int)((bits >> 25) & 7u),
                                        clr, clg, clb);
                    } else {
                        pr_blit_tile(fb, s, fx, fy, dx, dy,
                                     (int)((bits >> 24) & 1u),
                                     (int)((bits >> 25) & 7u),
                                     (int)lr, (int)lg, (int)lb);
                    }
                    if (t == 5 && fy >= 198) {
                        int style = (fy - 198) / 22;
                        const la_sprite_t *tp;
                        if (fx == 22) {
                            tp = pr_spr(pr, "Tree_Tops_%d", 0);
                            if (tp)
                                la_blit(fb, tp, (style % 3) * 82, 0, 80, 80,
                                        dx - 32, dy - 64, 0, (int)lr, (int)lg, (int)lb, 255);
                        } else if (fx == 44) {
                            tp = pr_spr(pr, "Tree_Branches_%d", 0);
                            if (tp)
                                la_blit(fb, tp, 0, (style % 3) * 42, 40, 40,
                                        dx - 24, dy - 12, 0, (int)lr, (int)lg, (int)lb, 255);
                        } else if (fx == 66) {
                            tp = pr_spr(pr, "Tree_Branches_%d", 0);
                            if (tp)
                                la_blit(fb, tp, 42, (style % 3) * 42, 40, 40,
                                        dx, dy - 12, 0, (int)lr, (int)lg, (int)lb, 255);
                        }
                    }
                } else {
                    int fr, fg, fbb;
                    pr_fallback_tile_color(t, &fr, &fg, &fbb);
                    la_fill(fb, dx, dy, 16, 16,
                            fr * (int)lr / 255, fg * (int)lg / 255, fbb * (int)lb / 255, 255);
                }
            }
        }
    }
}

static void pr_draw_liquids(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    const tr_world_t *w = &sim->ck->world;
    la_fb_t *fb = &pr->fb;
    int32_t tx0 = (int32_t)floorf(pr->cam_x / 16.0f) - 2;
    int32_t ty0 = (int32_t)floorf(pr->cam_y / 16.0f) - 2;
    int32_t tx1 = tx0 + fb->w / 16 + 5;
    int32_t ty1 = ty0 + fb->h / 16 + 5;
    int32_t tx, ty;

    for (tx = tx0; tx <= tx1; tx++) {
        for (ty = ty0; ty <= ty1; ty++) {
            size_t id;
            int amt, lt, hpx, dx, dy, a;
            int has_liq_above = 0, solid_above = 0, is_surface, solid_slope = 0;
            uint8_t lr = 200, lg = 200, lb = 200;
            const la_sprite_t *s;
            if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
                continue;
            id = tr_tile_id(w, tx, ty);
            amt = (int)w->liquid[id].amount;
            if (!amt)
                continue;
            if ((w->state[id].bits & TR_STATE_ACTIVE) && !(w->state[id].bits & TR_STATE_ACTUATED)
                && w->tile_type[id] < 699 && sim->world.tile_solid[w->tile_type[id]]) {
                int half = (int)((w->state[id].bits >> 24) & 1u);
                solid_slope = (int)((w->state[id].bits >> 25) & 7u);
                if (!half && !solid_slope)
                    continue;
            }
            if (ty > 0) {
                size_t id_up = tr_tile_id(w, tx, ty - 1);
                has_liq_above = (w->liquid[id_up].amount > 0) ? 1 : 0;
                solid_above = pr_tile_is_solid_at(w, sim, tx, ty - 1);
            }
            is_surface = (!has_liq_above && !solid_above) ? 1 : 0;
            lt = (int)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
            hpx = has_liq_above ? 16 : ((amt * 16 + 254) / 255);
            if (hpx < 1) hpx = 1;
            if (hpx > 16) hpx = 16;
            dx = (int)floorf((float)tx * 16.0f - pr->cam_x);
            dy = (int)floorf((float)ty * 16.0f - pr->cam_y) + 16 - hpx;
            if (sim->client.on)
                tr_light_get_color_rgb(sim, tx, ty, &lr, &lg, &lb);
            s = pr_spr(pr, "Liquid_%d", lt == 1 ? 1 : (lt == 2 ? 11 : (lt == 3 ? 14 : 0)));
            if (!s)
                s = pr_spr(pr, "Liquid_%d", 0);
            if (lt == 1) {
                lr = 255; lg = 255; lb = 255;
                a = 240;
            } else if (lt == 2) {
                a = 235;
            } else if (lt == 3) {
                /* Shimmer: smooth horizontal iridescent lavender-violet band */
                float ph = sinf((float)tx * 0.25f) * 0.5f + 0.5f;
                lr = (uint8_t)(185 + (int)(50.0f * ph));
                lg = (uint8_t)(140 + (int)(45.0f * ph));
                lb = 255;
                a = 185;
            } else {
                a = (w->wall_type[id] > 0) ? 135 : 205;
            }
            if (lt == 3 && (!s || s == pr_spr(pr, "Liquid_%d", 0))) {
                la_fill(fb, dx, dy, 16, hpx, lr, lg, lb, a);
                if (is_surface)
                    la_fill(fb, dx, dy, 16, hpx < 3 ? hpx : 3, 240, 215, 255, 235);
            } else if (s)
                pr_blit_liquid(fb, s, dx, dy, hpx, is_surface, solid_slope, (int)lr, (int)lg, (int)lb, a);
            else if (lt == 1)
                la_fill(fb, dx, dy, 16, hpx, 240, 90, 20, a);
            else
                la_fill(fb, dx, dy, 16, hpx, 40 * (int)lr / 255, 110 * (int)lg / 255,
                        220 * (int)lb / 255, a);
        }
    }
}

/* ---- entities ---------------------------------------------------------- */

static int pr_is_boss_type(int t)
{
    return t == 4 || t == 13 || t == 14 || t == 15 || t == 35 || t == 50
           || t == 113 || t == 114 || t == 222 || t == 266;
}

static const char *pr_boss_name(int t)
{
    switch (t) {
    case 4: return "Eye of Cthulhu";
    case 13: case 14: case 15: return "Eater of Worlds";
    case 35: return "Skeletron";
    case 50: return "King Slime";
    case 113: case 114: return "Wall of Flesh";
    case 222: return "Queen Bee";
    case 266: return "Brain of Cthulhu";
    default: return "Boss";
    }
}

static void pr_draw_items(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i < sim->item_count && i < TR_TICK_SIM_ITEM_CAP; i++) {
        const tr_tick_item_t *it = &sim->items[i];
        const la_sprite_t *s;
        int lr, lg, lb;
        float cx, by;
        if (!it->active || it->type <= 0)
            continue;
        cx = it->position.x + (float)it->width * 0.5f;
        by = it->position.y + (float)it->height;
        pr_light_at(sim, cx, by - 4.0f, &lr, &lg, &lb);
        lr = pr_lit_floor(lr, 40);
        lg = pr_lit_floor(lg, 40);
        lb = pr_lit_floor(lb, 40);
        s = pr_spr(pr, "Item_%d", it->type);
        if (s) {
            int sh = s->h > 48 ? 48 : s->h;
            la_blit(&pr->fb, s, 0, 0, s->w, sh,
                    (int)(cx - (float)s->w * 0.5f - pr->cam_x),
                    (int)(by - (float)sh - pr->cam_y),
                    0, lr, lg, lb, 255);
        } else {
            la_fill(&pr->fb, (int)(cx - 4.0f - pr->cam_x), (int)(by - 8.0f - pr->cam_y),
                    8, 8, 255 * lr / 255, 220 * lg / 255, 80 * lb / 255, 255);
        }
    }
}

static void pr_draw_gore(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i <= TR_TICK_CS_MAX_GORE; i++) {
        const tr_tick_gore_t *g = &sim->gores[i];
        const la_sprite_t *s;
        int cols, rows, fw, fh, lr, lg, lb;
        if (!g->active || g->type <= 0)
            continue;
        s = pr_spr(pr, "Gore_%d", g->type);
        if (!s)
            continue;
        cols = g->frame_column_count ? (int)g->frame_column_count : 1;
        rows = g->frame_row_count ? (int)g->frame_row_count : 1;
        fw = s->w / cols;
        fh = s->h / rows;
        pr_light_at(sim, g->position[0] + (float)fw * 0.5f,
                    g->position[1] + (float)fh * 0.5f, &lr, &lg, &lb);
        la_blit_rot(&pr->fb, s, (int)g->frame_current_column * fw,
                    (int)g->frame_current_row * fh, fw, fh,
                    g->position[0] + (float)fw * 0.5f - pr->cam_x,
                    g->position[1] + (float)fh * 0.5f - pr->cam_y,
                    (float)fw * 0.5f, (float)fh * 0.5f,
                    g->rotation, g->scale, 0, lr, lg, lb, 255 - g->alpha);
    }
}

static void pr_draw_npcs(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        const la_sprite_t *s;
        int fx, fy, fw, fh, lr, lg, lb, tr_c, tg_c, tb_c, a, boss;
        float cx, cy, sc;
        if (!n->active || n->type <= 0)
            continue;
        sc = n->scale > 0.0f ? n->scale : 1.0f;
        cx = n->position.x + (float)n->width * 0.5f;
        boss = n->boss || pr_is_boss_type(n->type);
        pr_light_at(sim, cx, n->position.y + (float)n->height * 0.5f, &lr, &lg, &lb);
        if (boss) {
            lr = pr_lit_floor(lr, 90);
            lg = pr_lit_floor(lg, 90);
            lb = pr_lit_floor(lb, 90);
        }
        s = pr_spr(pr, "NPC_%d", n->type);
        if (!s) {
            la_fill(&pr->fb, (int)(n->position.x - pr->cam_x),
                    (int)(n->position.y - pr->cam_y), n->width, n->height,
                    n->town_npc ? 80 : 220, n->town_npc ? 190 : 70, 90, 255);
            continue;
        }
        fx = n->frame.x;
        fy = n->frame.y;
        fw = n->frame.w;
        fh = n->frame.h;
        if (fw <= 1 || fh <= 1 || fy + fh > s->h) {
            int nfc = (n->type < 688 && sim->world.npc_frame_count[n->type] > 0)
                          ? sim->world.npc_frame_count[n->type] : 1;
            fh = s->h / nfc;
            fw = s->w;
            fx = 0;
            fy = (n->frame.y >= 0 && n->frame.y < nfc) ? n->frame.y * fh : 0;
        }
        cy = n->position.y + (float)n->height - (float)fh * sc * 0.5f + 4.0f + n->gfx_off_y;
        tr_c = lr; tg_c = lg; tb_c = lb;
        if (n->color.r || n->color.g || n->color.b) {
            tr_c = tr_c * (int)n->color.r / 255;
            tg_c = tg_c * (int)n->color.g / 255;
            tb_c = tb_c * (int)n->color.b / 255;
        }
        a = 255 - n->alpha;
        if (a < 40) a = 40;
        la_blit_rot(&pr->fb, s, fx, fy, fw, fh, cx - pr->cam_x, cy - pr->cam_y,
                    (float)fw * 0.5f, (float)fh * 0.5f, n->rotation, sc,
                    n->sprite_direction == 1, tr_c, tg_c, tb_c, a);
        if (n->type == 50) {
            const la_sprite_t *cr = pr_spr(pr, "Extra_%d", 39);
            if (cr)
                la_blit_rot(&pr->fb, cr, 0, 0, cr->w, cr->h, cx - pr->cam_x,
                            cy - pr->cam_y - (float)fh * sc * 0.42f,
                            (float)cr->w * 0.5f, (float)cr->h * 0.5f,
                            0.0f, sc, 0, lr, lg, lb, 255);
        }
    }
}

static void pr_draw_projectiles(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *p = &sim->projectiles[i];
        const la_sprite_t *s;
        int frames, fh, lr, lg, lb, fl, a;
        float cx, cy;
        if (!p->active || p->type <= 0)
            continue;
        cx = p->position.x + (float)p->width * 0.5f;
        cy = p->position.y + (float)p->height * 0.5f + p->gfx_off_y;
        pr_light_at(sim, cx, cy, &lr, &lg, &lb);
        fl = p->light > 0.0f ? 210 : 90;
        lr = pr_lit_floor(lr, fl);
        lg = pr_lit_floor(lg, fl);
        lb = pr_lit_floor(lb, fl);
        a = 255 - p->alpha;
        if (a < 30) a = 30;
        s = pr_spr(pr, "Projectile_%d", p->type);
        if (!s) {
            la_fill(&pr->fb, (int)(cx - 3.0f - pr->cam_x), (int)(cy - 3.0f - pr->cam_y),
                    6, 6, 255, 240, 120, a);
            continue;
        }
        frames = tr_proj_sets_main_proj_frames(p->type);
        if (frames < 1) frames = 1;
        fh = s->h / frames;
        la_blit_rot(&pr->fb, s, 0, (p->frame % frames) * fh, s->w, fh,
                    cx - pr->cam_x, cy - pr->cam_y,
                    (float)s->w * 0.5f, (float)fh * 0.5f,
                    p->rotation, p->scale > 0.0f ? p->scale : 1.0f,
                    p->sprite_direction == -1, lr, lg, lb, a);
    }
}

static void pr_draw_dust(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    const la_sprite_t *s = pr_spr(pr, "Dust", 0);
    int i;
    if (!s)
        return;
    for (i = 0; i < TR_TICK_DUST_N; i++) {
        const tr_tick_dust_t *d = &sim->dust[i];
        int lr, lg, lb, a, tr_c, tg_c, tb_c;
        float sx, sy;
        if (!d->active || d->frame_w <= 0 || d->frame_h <= 0)
            continue;
        sx = d->position_x - pr->cam_x;
        sy = d->position_y - pr->cam_y;
        if (sx < -16.0f || sy < -16.0f || sx > (float)(pr->fb.w + 16) || sy > (float)(pr->fb.h + 16))
            continue;
        pr_light_at(sim, d->position_x, d->position_y, &lr, &lg, &lb);
        if (d->no_light) {
            lr = 255; lg = 255; lb = 255;
        }
        tr_c = lr; tg_c = lg; tb_c = lb;
        if (d->color_r || d->color_g || d->color_b) {
            tr_c = tr_c * (int)d->color_r / 255;
            tg_c = tg_c * (int)d->color_g / 255;
            tb_c = tb_c * (int)d->color_b / 255;
        }
        a = 255 - d->alpha;
        if (a <= 0) continue;
        la_blit_rot(&pr->fb, s, d->frame_x, d->frame_y, d->frame_w, d->frame_h,
                    sx, sy, (float)d->frame_w * 0.5f, (float)d->frame_h * 0.5f,
                    d->rotation, d->scale, 0, tr_c, tg_c, tb_c, a);
    }
}

static void pr_player_cell(pr_state_t *pr, const la_sprite_t *s, int col, int row,
                           float dx, float dy, int flip, tr_tick_color_t c,
                           int lr, int lg, int lb, int a)
{
    if (!s)
        return;
    if ((row + 1) * 56 > s->h + 2)
        row = 0;
    la_blit(&pr->fb, s, col * 40, row * 56, 40, 56,
            (int)floorf(dx), (int)floorf(dy), flip,
            (int)c.r * lr / 255, (int)c.g * lg / 255, (int)c.b * lb / 255, a);
}

static void pr_draw_player(pr_state_t *pr, const tr_tick_sim_t *sim, int pi)
{
    const tr_tick_player_t *p = &sim->players[pi];
    const tr_tick_color_t white = {255, 255, 255, 255};
    int row, flip, lr, lg, lb, a, arm_col = 2, bob = 0;
    float dx, dy;
    const tr_tick_item_t *held;

    if (!p->active || p->dead)
        return;
    if (p->velocity.y != 0.0f) {
        row = 5;
    } else if (fabsf(p->velocity.x) > 0.1f) {
        pr->walk_acc += fabsf(p->velocity.x) * 1.3f;
        row = 6 + ((int)(pr->walk_acc / 8.0f)) % 14;
        if ((row >= 7 && row <= 9) || (row >= 14 && row <= 16))
            bob = -2;
    } else {
        row = 0;
        pr->walk_acc = 0.0f;
    }
    flip = (p->direction == -1);
    dx = p->position.x + (float)p->width * 0.5f - 20.0f - pr->cam_x;
    dy = p->position.y + (float)p->height - 56.0f + 4.0f + p->gfx_off_y - pr->cam_y;
    pr_light_at(sim, p->position.x + (float)p->width * 0.5f,
                p->position.y + (float)p->height * 0.5f, &lr, &lg, &lb);
    lr = pr_lit_floor(lr, 60);
    lg = pr_lit_floor(lg, 60);
    lb = pr_lit_floor(lb, 60);
    a = p->immune ? 255 - p->immune_alpha : 255;
    if (a < 60) a = 60;

    if (!pr->has_atlas) {
        la_fill(&pr->fb, (int)(p->position.x - pr->cam_x),
                (int)(p->position.y - pr->cam_y), p->width, p->height,
                60, 180, 255, a);
        return;
    }

    held = (p->selected_item >= 0 && p->selected_item < 59)
           ? &p->inventory[p->selected_item] : NULL;
    if (p->item_animation > 0 && held && held->type > 0 && p->item_animation_max > 0) {
        float f = (float)p->item_animation / (float)p->item_animation_max;
        if (held->use_style == 1)
            arm_col = f > 0.666f ? 3 : (f > 0.333f ? 4 : 6);
        else
            arm_col = 5;
    } else if (row == 5) {
        arm_col = 3;
    }

    /* Legs */
    if (p->legs > 0 && pr_spr(pr, "Armor_Legs_%d", p->legs)) {
        pr_player_cell(pr, pr_spr(pr, "Armor_Legs_%d", p->legs), 0, row, dx, dy, flip, white, lr, lg, lb, a);
    } else {
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 10), 0, row, dx, dy, flip, p->skin_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 11), 0, row, dx, dy, flip, p->pants_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 12), 0, row, dx, dy, flip, p->shoe_color, lr, lg, lb, a);
    }
    /* Torso */
    pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 3), 0, 0, dx, dy + (float)bob, flip, p->skin_color, lr, lg, lb, a);
    if (p->body > 0 && pr_spr(pr, "Armor_Body_%d", p->body)) {
        pr_player_cell(pr, pr_spr(pr, "Armor_Body_%d", p->body), 0, 0, dx, dy + (float)bob, flip, white, lr, lg, lb, a);
    } else {
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 4), 0, 0, dx, dy + (float)bob, flip, p->under_shirt_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 6), 0, 0, dx, dy + (float)bob, flip, p->shirt_color, lr, lg, lb, a);
    }
    /* Head / hair / helmet */
    pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 0), 0, row, dx, dy + (float)bob, flip, p->skin_color, lr, lg, lb, a);
    pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 1), 0, row, dx, dy + (float)bob, flip, white, lr, lg, lb, a);
    pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 2), 0, row, dx, dy + (float)bob, flip, p->eye_color, lr, lg, lb, a);
    if (p->head > 0 && pr_spr(pr, "Armor_Head_%d", p->head))
        pr_player_cell(pr, pr_spr(pr, "Armor_Head_%d", p->head), 0, row, dx, dy + (float)bob, flip, white, lr, lg, lb, a);
    else
        pr_player_cell(pr, pr_spr(pr, "Player_Hair_%d", p->hair + 1), 0, 0, dx, dy + (float)bob, flip, p->hair_color, lr, lg, lb, a);

    /* Swung or held tool/weapon */
    if (held && held->type > 0) {
        const la_sprite_t *s = pr_spr(pr, "Item_%d", held->type);
        if (s && p->item_animation > 0) {
            float ix = p->item_location.x - pr->cam_x;
            float iy = p->item_location.y - pr->cam_y;
            float sc = held->scale > 0.0f ? held->scale : 1.0f;
            if (held->use_style == 1 || held->use_style == 3)
                la_blit_rot(&pr->fb, s, 0, 0, s->w, s->h, ix, iy,
                            flip ? (float)s->w : 0.0f, (float)s->h,
                            p->item_rotation, sc, flip, lr, lg, lb, 255);
            else
                la_blit_rot(&pr->fb, s, 0, 0, s->w, s->h,
                            ix + (flip ? -(float)s->w * 0.5f : (float)s->w * 0.5f), iy,
                            (float)s->w * 0.5f, (float)s->h * 0.5f,
                            p->item_rotation, sc, flip, lr, lg, lb, 255);
        } else if (s && held->hold_style == 1) {
            /* Held torch glow in hand */
            float hx = dx + (flip ? 10.0f : 30.0f);
            float hy = dy + 28.0f + (float)bob;
            la_blit_rot(&pr->fb, s, 0, 0, s->w, s->h, hx, hy,
                        (float)s->w * 0.5f, (float)s->h * 0.7f,
                        0.0f, 1.0f, flip, 255, 240, 200, 255);
        }
    }

    /* Front arm */
    if (p->body > 0 && pr_spr(pr, "Armor_Body_%d", p->body)) {
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 7), arm_col, 0, dx, dy + (float)bob, flip, p->skin_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Armor_Body_%d", p->body), arm_col, 0, dx, dy + (float)bob, flip, white, lr, lg, lb, a);
    } else {
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 7), arm_col, 0, dx, dy + (float)bob, flip, p->skin_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 8), arm_col, 0, dx, dy + (float)bob, flip, p->under_shirt_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 13), arm_col, 0, dx, dy + (float)bob, flip, p->shirt_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 9), arm_col, 0, dx, dy + (float)bob, flip, p->skin_color, lr, lg, lb, a);
    }
}

/* ---- Full Terraria UI helpers (gated behind --ui 1|0) ------------------ */

static const char *pr_item_name(int32_t id, char *buf, size_t cap)
{
    switch (id) {
    case 1:    return "Iron Pickaxe";
    case 2:    return "Dirt Block";
    case 3:    return "Stone Block";
    case 4:    return "Iron Broadsword";
    case 5:    return "Mushroom";
    case 6:    return "Iron Shortsword";
    case 7:    return "Iron Hammer";
    case 8:    return "Torch";
    case 9:    return "Wood";
    case 10:   return "Iron Axe";
    case 11:   return "Iron Ore";
    case 12:   return "Copper Ore";
    case 13:   return "Gold Ore";
    case 14:   return "Silver Ore";
    case 19:   return "Gold Bar";
    case 20:   return "Copper Bar";
    case 21:   return "Silver Bar";
    case 22:   return "Iron Bar";
    case 23:   return "Gel";
    case 24:   return "Wooden Sword";
    case 25:   return "Wooden Door";
    case 26:   return "Stone Wall";
    case 27:   return "Acorn";
    case 28:   return "Lesser Healing Potion";
    case 29:   return "Life Crystal";
    case 30:   return "Dirt Wall";
    case 31:   return "Bottle";
    case 32:   return "Wooden Table";
    case 33:   return "Furnace";
    case 34:   return "Wooden Chair";
    case 35:   return "Iron Anvil";
    case 36:   return "Work Bench";
    case 39:   return "Wooden Bow";
    case 40:   return "Wooden Arrow";
    case 41:   return "Flaming Arrow";
    case 42:   return "Shuriken";
    case 43:   return "Suspicious Looking Eye";
    case 48:   return "Chest";
    case 49:   return "Band of Regeneration";
    case 50:   return "Magic Mirror";
    case 54:   return "Hermes Boots";
    case 55:   return "Enchanted Boomerang";
    case 71:   return "Copper Coin";
    case 72:   return "Silver Coin";
    case 73:   return "Gold Coin";
    case 74:   return "Platinum Coin";
    case 75:   return "Fallen Star";
    case 76:   return "Copper Greaves";
    case 77:   return "Iron Greaves";
    case 78:   return "Silver Greaves";
    case 79:   return "Gold Greaves";
    case 80:   return "Copper Chainmail";
    case 81:   return "Iron Chainmail";
    case 82:   return "Silver Chainmail";
    case 83:   return "Gold Chainmail";
    case 89:   return "Copper Helmet";
    case 90:   return "Iron Helmet";
    case 91:   return "Silver Helmet";
    case 92:   return "Gold Helmet";
    case 93:   return "Wood Wall";
    case 94:   return "Wood Platform";
    case 95:   return "Flintlock Pistol";
    case 96:   return "Musket";
    case 97:   return "Musket Ball";
    case 98:   return "Minishark";
    case 99:   return "Iron Bow";
    case 109:  return "Mana Crystal";
    case 110:  return "Lesser Mana Potion";
    case 133:  return "Clay Block";
    case 150:  return "Cobweb";
    case 154:  return "Bone";
    case 166:  return "Bomb";
    case 167:  return "Dynamite";
    case 168:  return "Grenade";
    case 169:  return "Sand Block";
    case 170:  return "Glass";
    case 172:  return "Ash Block";
    case 176:  return "Mud Block";
    case 188:  return "Healing Potion";
    case 216:  return "Shackle";
    case 274:  return "Dark Lance";
    case 282:  return "Glowstick";
    case 285:  return "Aglet";
    case 289:  return "Regeneration Potion";
    case 290:  return "Swiftness Potion";
    case 292:  return "Ironskin Potion";
    case 306:  return "Gold Chest";
    case 364:  return "Cobalt Ore";
    case 687:  return "Tin Helmet";
    case 688:  return "Tin Chainmail";
    case 689:  return "Tin Greaves";
    case 690:  return "Lead Helmet";
    case 691:  return "Lead Chainmail";
    case 692:  return "Lead Greaves";
    case 693:  return "Tungsten Helmet";
    case 694:  return "Tungsten Chainmail";
    case 695:  return "Tungsten Greaves";
    case 696:  return "Platinum Helmet";
    case 697:  return "Platinum Chainmail";
    case 698:  return "Platinum Greaves";
    case 699:  return "Tin Ore";
    case 700:  return "Lead Ore";
    case 701:  return "Tungsten Ore";
    case 702:  return "Platinum Ore";
    case 703:  return "Tin Bar";
    case 704:  return "Lead Bar";
    case 705:  return "Tungsten Bar";
    case 706:  return "Platinum Bar";
    case 716:  return "Lead Anvil";
    case 727:  return "Wood Helmet";
    case 728:  return "Wood Breastplate";
    case 729:  return "Wood Greaves";
    case 965:  return "Rope";
    case 966:  return "Campfire";
    case 2350: return "Recall Potion";
    case 3485: return "Platinum Pickaxe";
    case 3491: return "Tungsten Pickaxe";
    case 3497: return "Lead Pickaxe";
    case 3505: return "Copper Hammer";
    case 3506: return "Copper Axe";
    case 3507: return "Copper Shortsword";
    case 3508: return "Copper Broadsword";
    case 3509: return "Copper Pickaxe";
    case 3515: return "Silver Pickaxe";
    case 3521: return "Gold Pickaxe";
    default:
        snprintf(buf, cap, "Item #%d", (int)id);
        return buf;
    }
}

static const char *pr_tile_station_name(int32_t tile_id)
{
    switch (tile_id) {
    case 13:  return "Placed Bottle";
    case 14:  return "Table";
    case 15:  return "Chair";
    case 16:  return "Anvil";
    case 17:  return "Furnace";
    case 18:  return "Work Bench";
    case 26:  return "Demon/Crimson Altar";
    case 77:  return "Hellforge";
    case 86:  return "Loom";
    case 94:  return "Keg";
    case 96:  return "Cooking Pot";
    case 101: return "Bookcase";
    case 106: return "Sawmill";
    case 114: return "Tinkerer's Workshop";
    case 133: return "Adamantite/Titanium Forge";
    case 134: return "Mythril/Orichalcum Anvil";
    case 215: return "Campfire";
    case 220: return "Solidifier";
    case 283: return "Heavy Work Bench";
    default:  return "Crafting Station";
    }
}

static void pr_rarity_color(int32_t rare, int *r, int *g, int *b)
{
    switch (rare) {
    case -1: *r = 150; *g = 150; *b = 150; break;
    case 1:  *r = 150; *g = 150; *b = 255; break;
    case 2:  *r = 150; *g = 255; *b = 150; break;
    case 3:  *r = 255; *g = 200; *b = 150; break;
    case 4:  *r = 255; *g = 150; *b = 150; break;
    case 5:  *r = 255; *g = 150; *b = 255; break;
    case 6:  *r = 210; *g = 160; *b = 255; break;
    case 7:  *r = 150; *g = 255; *b = 10;  break;
    case 8:  *r = 255; *g = 255; *b = 10;  break;
    default: *r = 245; *g = 248; *b = 255; break;
    }
}

static const tr_tick_chest_t *pr_find_chest(const tr_tick_sim_t *sim, int32_t chest_idx)
{
    int32_t i;
    if (chest_idx < 0)
        return NULL;
    for (i = 0; i < sim->chest.used && i < TR_TICK_SIM_CHEST_CAP; i++) {
        if (sim->chest.slot[i].index == chest_idx)
            return &sim->chest.slot[i];
    }
    return NULL;
}

static void pr_draw_item_icon(pr_state_t *pr, int32_t item_type, int32_t stack,
                              int cx, int cy, int max_dim)
{
    la_fb_t *fb = &pr->fb;
    char buf[32];
    if (item_type <= 0 || stack <= 0)
        return;
    {
        const la_sprite_t *s = pr_spr(pr, "Item_%d", item_type);
        if (s) {
            int m = s->w > s->h ? s->w : s->h;
            float sc = m > max_dim ? (float)max_dim / (float)m : 1.0f;
            la_blit_rot(fb, s, 0, 0, s->w, s->h,
                        (float)cx, (float)cy,
                        (float)s->w * 0.5f, (float)s->h * 0.5f,
                        0.0f, sc, 0, 255, 255, 255, 255);
        } else {
            int hs = max_dim / 3;
            la_fill(fb, cx - hs, cy - hs, hs * 2, hs * 2, 230, 210, 120, 255);
        }
    }
    if (stack > 1) {
        snprintf(buf, sizeof(buf), "%d", (int)stack);
        pr_text_o(pr, &pr->f9, cx - max_dim / 2, cy + max_dim / 2 - 9, buf, 255, 255, 255, 255);
    }
}

static void pr_draw_slot_box(pr_state_t *pr, int x, int y, int sz,
                             int tint_r, int tint_g, int tint_b, int alpha,
                             int selected, int hovered,
                             const char *corner_lbl,
                             int32_t item_type, int32_t stack)
{
    la_fb_t *fb = &pr->fb;
    const la_sprite_t *back = pr_spr(pr, "Inventory_Back", 0);
    if (back) {
        float sc = (float)sz / (float)(back->w > 0 ? back->w : 52);
        la_blit_rot(fb, back, 0, 0, back->w, back->h,
                    (float)x + (float)sz * 0.5f, (float)y + (float)sz * 0.5f,
                    (float)back->w * 0.5f, (float)back->h * 0.5f,
                    0.0f, sc, 0, tint_r, tint_g, tint_b, alpha);
    } else {
        la_fill(fb, x, y, sz, sz,
                (tint_r * 55) / 255, (tint_g * 75) / 255, (tint_b * 125) / 255, alpha);
        la_rect(fb, x, y, sz, sz, 1, 95, 130, 185, alpha);
    }
    if (selected)
        la_rect(fb, x - 1, y - 1, sz + 2, sz + 2, 1, 255, 225, 90, 255);
    else if (hovered)
        la_rect(fb, x - 1, y - 1, sz + 2, sz + 2, 1, 160, 235, 255, 255);
    if (corner_lbl && corner_lbl[0])
        pr_text_o(pr, &pr->f9, x + 2, y + 1, corner_lbl, 200, 215, 240, 205);
    if (item_type > 0 && stack > 0)
        pr_draw_item_icon(pr, item_type, stack, x + sz / 2, y + sz / 2, sz - 8);
}

static void pr_draw_minimap(pr_state_t *pr, const tr_tick_sim_t *sim,
                            const pr_ui_layout_t *L)
{
    la_fb_t *fb = &pr->fb;
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    int mw = L->map_w, mh = L->map_h;
    int mx0 = L->map_x, my0 = L->map_y;
    int ptx = (int)(p->position.x / 16.0f);
    int pty = (int)(p->position.y / 16.0f);
    int px, py, i;

    la_fill(fb, mx0 - 2, my0 - 2, mw + 4, mh + 4, 10, 14, 24, 210);
    for (py = 0; py < mh; py++) {
        int ty = pty + (py - mh / 2) * 2;
        for (px = 0; px < mw; px++) {
            int tx = ptx + (px - mw / 2) * 2;
            int r = 18, g = 22, b = 34;
            if (tx >= 0 && tx < w->width && ty >= 0 && ty < w->height) {
                size_t id = tr_tile_id(w, tx, ty);
                uint32_t bits = w->state[id].bits;
                if ((bits & TR_STATE_ACTIVE) && !(bits & TR_STATE_ACTUATED)) {
                    pr_fallback_tile_color(w->tile_type[id], &r, &g, &b);
                } else if (w->liquid[id].amount > 32) {
                    int lt = (int)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
                    if (lt == 1) { r = 235; g = 90; b = 25; }
                    else if (lt == 2) { r = 235; g = 185; b = 40; }
                    else { r = 35; g = 110; b = 215; }
                } else if (w->wall_type[id] > 0) {
                    r = 46; g = 38; b = 34;
                } else if ((double)ty < sim->world.world_surface) {
                    r = sim->world.day_time ? 95 : 18;
                    g = sim->world.day_time ? 155 : 24;
                    b = sim->world.day_time ? 225 : 52;
                } else {
                    r = 20; g = 20; b = 28;
                }
            }
            {
                int sx = mx0 + px, sy = my0 + py;
                if (sx >= 0 && sx < fb->w && sy >= 0 && sy < fb->h) {
                    uint8_t *dst = fb->px + ((size_t)sy * (size_t)fb->w + (size_t)sx) * 4u;
                    dst[0] = (uint8_t)r;
                    dst[1] = (uint8_t)g;
                    dst[2] = (uint8_t)b;
                    dst[3] = 230;
                }
            }
        }
    }

    /* NPC dots on minimap */
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        int dx, dy;
        if (!n->active)
            continue;
        dx = ((int)(n->position.x / 16.0f) - ptx) / 2 + mw / 2;
        dy = ((int)(n->position.y / 16.0f) - pty) / 2 + mh / 2;
        if (dx >= 1 && dx < mw - 1 && dy >= 1 && dy < mh - 1) {
            if (n->boss || pr_is_boss_type(n->type))
                la_fill(fb, mx0 + dx - 1, my0 + dy - 1, 4, 4, 255, 60, 220, 255);
            else if (n->friendly || n->town_npc)
                la_fill(fb, mx0 + dx - 1, my0 + dy - 1, 3, 3, 90, 245, 130, 255);
            else
                la_fill(fb, mx0 + dx, my0 + dy, 2, 2, 245, 70, 70, 240);
        }
    }

    /* Player center marker */
    la_fill(fb, mx0 + mw / 2 - 2, my0 + mh / 2 - 2, 5, 5, 255, 245, 110, 255);
    la_rect(fb, mx0 + mw / 2 - 2, my0 + mh / 2 - 2, 5, 5, 1, 20, 20, 25, 255);
    la_rect(fb, mx0 - 2, my0 - 2, mw + 4, mh + 4, 1, 185, 160, 105, 240);
    pr_text_o(pr, &pr->f9, mx0 + 4, my0 + 2, "Map [M]", 220, 230, 245, 220);
}

static void pr_draw_tooltip(pr_state_t *pr, int mx, int my,
                            int32_t item_type, int32_t recipe_idx)
{
    la_fb_t *fb = &pr->fb;
    char lines[12][96];
    int lr[12], lg[12], lb[12];
    int nlines = 0;
    char nbuf[48];
    int max_w = 0, i, bx, by, bw, bh;

    if (item_type <= 0 || item_type >= (int32_t)tr_item_defaults_count())
        return;

    /* Line 0: Item name with rarity color */
    snprintf(lines[nlines], sizeof(lines[0]), "%s", pr_item_name(item_type, nbuf, sizeof(nbuf)));
    pr_rarity_color(tr_item_defaults_rare((uint32_t)item_type), &lr[nlines], &lg[nlines], &lb[nlines]);
    nlines++;

    {
        int32_t dmg = tr_item_defaults_damage((uint32_t)item_type);
        int32_t pick = tr_item_defaults_pick((uint32_t)item_type);
        int32_t axe = tr_item_defaults_axe((uint32_t)item_type);
        int32_t ham = tr_item_defaults_hammer((uint32_t)item_type);
        int32_t def = tr_item_defaults_defense((uint32_t)item_type);
        int32_t hlife = tr_item_defaults_heal_life((uint32_t)item_type);
        int32_t hmana = tr_item_defaults_heal_mana((uint32_t)item_type);
        int acc = tr_item_defaults_accessory((uint32_t)item_type) ? 1 : 0;
        int equip = acc
            || tr_item_defaults_head_slot((uint32_t)item_type) >= 0
            || tr_item_defaults_body_slot((uint32_t)item_type) >= 0
            || tr_item_defaults_leg_slot((uint32_t)item_type) >= 0;

        if (dmg > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%d damage", (int)dmg);
            lr[nlines] = 240; lg[nlines] = 240; lb[nlines] = 240; nlines++;
        }
        if (pick > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%d%% pickaxe power", (int)pick);
            lr[nlines] = 215; lg[nlines] = 235; lb[nlines] = 255; nlines++;
        }
        if (axe > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%d%% axe power", (int)(axe * 5));
            lr[nlines] = 215; lg[nlines] = 235; lb[nlines] = 255; nlines++;
        }
        if (ham > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%d%% hammer power", (int)ham);
            lr[nlines] = 215; lg[nlines] = 235; lb[nlines] = 255; nlines++;
        }
        if (def > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%d defense", (int)def);
            lr[nlines] = 175; lg[nlines] = 240; lb[nlines] = 185; nlines++;
        }
        if (hlife > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "Restores %d life", (int)hlife);
            lr[nlines] = 255; lg[nlines] = 165; lb[nlines] = 165; nlines++;
        }
        if (hmana > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "Restores %d mana", (int)hmana);
            lr[nlines] = 150; lg[nlines] = 190; lb[nlines] = 255; nlines++;
        }
        if (equip && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%s", acc ? "Equipable (Accessory)" : "Equipable (Armor)");
            lr[nlines] = 200; lg[nlines] = 225; lb[nlines] = 255; nlines++;
        }
        if (tr_item_defaults_create_tile((uint32_t)item_type) >= 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "Placeable");
            lr[nlines] = 210; lg[nlines] = 210; lb[nlines] = 210; nlines++;
        }
    }

    /* Recipe ingredients & station */
    if (recipe_idx >= 0 && recipe_idx < TR_RECIPES_COUNT) {
        int32_t req_n = tr_recipes_required_item_count(recipe_idx);
        int32_t tile_n = tr_recipes_required_tile_count(recipe_idx);
        if (nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "Click to craft (%dx):",
                     (int)tr_recipes_create_item_stack(recipe_idx));
            lr[nlines] = 255; lg[nlines] = 230; lb[nlines] = 120; nlines++;
        }
        for (i = 0; i < req_n && nlines < 11; i++) {
            int32_t rt = tr_recipes_required_item_type(recipe_idx, i);
            int32_t rs = tr_recipes_required_item_stack(recipe_idx, i);
            char ibuf[48];
            if (rt <= 0 || rs <= 0) continue;
            snprintf(lines[nlines], sizeof(lines[0]), "  %dx %s",
                     (int)rs, pr_item_name(rt, ibuf, sizeof(ibuf)));
            lr[nlines] = 200; lg[nlines] = 235; lb[nlines] = 200; nlines++;
        }
        if (tile_n > 0 && nlines < 12) {
            int32_t tid = tr_recipes_required_tile_at(recipe_idx, 0);
            snprintf(lines[nlines], sizeof(lines[0]), "Station: %s", pr_tile_station_name(tid));
            lr[nlines] = 165; lg[nlines] = 205; lb[nlines] = 255; nlines++;
        }
    }

    for (i = 0; i < nlines; i++) {
        int w = pr_text_w(pr, i == 0 ? &pr->f10 : &pr->f9, lines[i]);
        if (w > max_w) max_w = w;
    }
    bw = max_w + 16;
    bh = 12 + nlines * 13;
    bx = mx + 14;
    by = my + 14;
    if (bx + bw > fb->w - 6) bx = mx - bw - 10;
    if (by + bh > fb->h - 22) by = fb->h - bh - 22;
    if (bx < 6) bx = 6;
    if (by < 6) by = 6;

    la_fill(fb, bx, by, bw, bh, 16, 22, 40, 232);
    la_rect(fb, bx, by, bw, bh, 1, 110, 155, 225, 240);
    for (i = 0; i < nlines; i++) {
        pr_text_o(pr, i == 0 ? &pr->f10 : &pr->f9,
                  bx + 8, by + 6 + i * 13, lines[i], lr[i], lg[i], lb[i], 255);
    }
}

/* ---- HUD, Full Inventory UI & F3 debug overlay ------------------------- */

static void pr_draw_hud(pr_state_t *pr, const tr_tick_sim_t *sim, const pr_hud_info_t *h)
{
    la_fb_t *fb = &pr->fb;
    const tr_tick_player_t *p = &sim->players[0];
    pr_ui_layout_t L;
    pr_ui_hit_t hov;
    char buf[256];
    char nbuf[48];
    int i, k, r, c;

    if (!h->ui_enabled)
        return;

    pr_ui_layout_compute(fb->w, fb->h, &L);
    hov = pr_ui_hit_test(&L, sim, h->inv_open, h->craft_scroll, h->mouse_sx, h->mouse_sy);

    /* Hovered tile highlight + crosshair (only when cursor is in world) */
    if (hov.kind == PR_HIT_NONE
        && h->mouse_sx >= 0 && h->mouse_sx < fb->w
        && h->mouse_sy >= 0 && h->mouse_sy < fb->h) {
        int32_t htx = (int32_t)floorf((pr->cam_x + (float)h->mouse_sx) / 16.0f);
        int32_t hty = (int32_t)floorf((pr->cam_y + (float)h->mouse_sy) / 16.0f);
        int bx = (int)floorf((float)htx * 16.0f - pr->cam_x);
        int by = (int)floorf((float)hty * 16.0f - pr->cam_y);
        la_rect(fb, bx, by, 16, 16, 1, 255, 240, 140, 110);
        la_fill(fb, h->mouse_sx - 6, h->mouse_sy, 5, 1, 255, 255, 255, 210);
        la_fill(fb, h->mouse_sx + 2, h->mouse_sy, 5, 1, 255, 255, 255, 210);
        la_fill(fb, h->mouse_sx, h->mouse_sy - 6, 1, 5, 255, 255, 255, 210);
        la_fill(fb, h->mouse_sx, h->mouse_sy + 2, 1, 5, 255, 255, 255, 210);
    }

    /* Hotbar (closed) OR Full 5x10 Inventory + Coins/Ammo/Trash + Crafting + Equip + Chest */
    if (!h->inv_open) {
        int32_t sel_type = (p->selected_item >= 0 && p->selected_item < 58)
            ? p->inventory[p->selected_item].type : 0;
        for (i = 0; i < 10; i++) {
            const tr_tick_item_t *it = &p->inventory[i];
            int sel = (i == p->selected_item);
            int is_hov = (hov.kind == PR_HIT_INV && hov.index == i);
            char clbl[4];
            snprintf(clbl, sizeof(clbl), "%d", (i + 1) % 10);
            pr_draw_slot_box(pr, L.inv_x + i * L.inv_pitch, L.inv_y, L.inv_sz,
                             255, 255, 255, sel ? 245 : 195, sel, is_hov,
                             clbl, it->type, it->stack);
        }
        if (sel_type > 0)
            snprintf(buf, sizeof(buf), "%s", pr_item_name(sel_type, nbuf, sizeof(nbuf)));
        else
            snprintf(buf, sizeof(buf), "Empty Hand");
        pr_text_o(pr, &pr->f10, L.inv_x, 5, buf, 245, 248, 255, 255);
    } else {
        /* Inventory panel backdrop */
        la_fill(fb, L.inv_x - 6, L.inv_y - 18,
                10 * L.inv_pitch + 96, 5 * L.inv_pitch + 24, 14, 20, 38, 170);
        la_rect(fb, L.inv_x - 6, L.inv_y - 18,
                10 * L.inv_pitch + 96, 5 * L.inv_pitch + 24, 1, 80, 120, 195, 200);
        pr_text_o(pr, &pr->f10, L.inv_x, L.inv_y - 15, "Inventory", 240, 245, 255, 255);

        /* 5x10 Main inventory (0..49) */
        for (r = 0; r < 5; r++) {
            for (c = 0; c < 10; c++) {
                int idx = r * 10 + c;
                const tr_tick_item_t *it = &p->inventory[idx];
                int sel = (idx == p->selected_item);
                int is_hov = (hov.kind == PR_HIT_INV && hov.index == idx);
                char clbl[4] = "";
                if (r == 0) snprintf(clbl, sizeof(clbl), "%d", (c + 1) % 10);
                pr_draw_slot_box(pr, L.inv_x + c * L.inv_pitch, L.inv_y + r * L.inv_pitch,
                                 L.inv_sz, 235, 240, 255, sel ? 245 : 210, sel, is_hov,
                                 clbl, it->type, it->stack);
            }
        }

        /* Coins (50..53) & Ammo (54..57) */
        pr_text_o(pr, &pr->f9, L.coin_x, L.coin_y - 12, "Coins", 255, 225, 130, 240);
        pr_text_o(pr, &pr->f9, L.ammo_x, L.ammo_y - 12, "Ammo", 165, 220, 255, 240);
        for (r = 0; r < 4; r++) {
            const tr_tick_item_t *ci = &p->inventory[50 + r];
            const tr_tick_item_t *ai = &p->inventory[54 + r];
            pr_draw_slot_box(pr, L.coin_x, L.coin_y + r * L.small_pitch, L.small_sz,
                             255, 230, 165, 205, 0,
                             hov.kind == PR_HIT_INV && hov.index == 50 + r,
                             NULL, ci->type, ci->stack);
            pr_draw_slot_box(pr, L.ammo_x, L.ammo_y + r * L.small_pitch, L.small_sz,
                             195, 225, 255, 205, 0,
                             hov.kind == PR_HIT_INV && hov.index == 54 + r,
                             NULL, ai->type, ai->stack);
        }

        /* Trash slot */
        pr_draw_slot_box(pr, L.trash_x, L.trash_y, L.trash_sz,
                         245, 140, 140, 215, 0, hov.kind == PR_HIT_TRASH,
                         "X",
                         h->trash_item ? h->trash_item->type : 0,
                         h->trash_item ? h->trash_item->stack : 0);
        pr_text_o(pr, &pr->f9, L.trash_x + L.trash_sz + 4, L.trash_y + 10, "Trash",
                  235, 165, 165, 220);

        /* Crafting panel (Bottom-Left) */
        {
            int cw = L.craft_cols * L.craft_pitch + 12;
            int ch = L.craft_rows * L.craft_pitch + 28;
            la_fill(fb, L.craft_x - 6, L.craft_y - 22, cw, ch, 14, 20, 38, 175);
            la_rect(fb, L.craft_x - 6, L.craft_y - 22, cw, ch, 1, 80, 120, 195, 210);
            snprintf(buf, sizeof(buf), "Crafting (%d available)", (int)sim->world.num_available_recipes);
            pr_text_o(pr, &pr->f10, L.craft_x, L.craft_y - 18, buf, 255, 235, 145, 255);

            /* Scroll Up / Down buttons */
            la_fill(fb, L.craft_up_x, L.craft_up_y, L.craft_btn_w, L.craft_btn_h,
                    hov.kind == PR_HIT_CRAFT_UP ? 75 : 42, 65, 110, 230);
            la_rect(fb, L.craft_up_x, L.craft_up_y, L.craft_btn_w, L.craft_btn_h, 1, 130, 170, 230, 230);
            pr_text_o(pr, &pr->f9, L.craft_up_x + 5, L.craft_up_y + 2, "Up", 235, 240, 255, 255);

            la_fill(fb, L.craft_dn_x, L.craft_dn_y, L.craft_btn_w, L.craft_btn_h,
                    hov.kind == PR_HIT_CRAFT_DN ? 75 : 42, 65, 110, 230);
            la_rect(fb, L.craft_dn_x, L.craft_dn_y, L.craft_btn_w, L.craft_btn_h, 1, 130, 170, 230, 230);
            pr_text_o(pr, &pr->f9, L.craft_dn_x + 5, L.craft_dn_y + 2, "Dn", 235, 240, 255, 255);

            if (sim->world.num_available_recipes == 0) {
                pr_text_o(pr, &pr->f9, L.craft_x + 6, L.craft_y + 12,
                          "Gather Wood, Gel, Stone, or Ore to unlock recipes.",
                          185, 200, 225, 220);
            } else {
                for (r = 0; r < L.craft_rows; r++) {
                    for (c = 0; c < L.craft_cols; c++) {
                        int idx = (h->craft_scroll + r) * L.craft_cols + c;
                        int sx = L.craft_x + c * L.craft_pitch;
                        int sy = L.craft_y + r * L.craft_pitch;
                        int32_t ctype = 0, cstack = 0;
                        if (idx >= 0 && idx < sim->world.num_available_recipes) {
                            int32_t ri = sim->world.available_recipe[idx];
                            if (ri >= 0 && ri < TR_RECIPES_COUNT) {
                                ctype = tr_recipes_create_item_type(ri);
                                cstack = tr_recipes_create_item_stack(ri);
                            }
                        }
                        if (ctype > 0) {
                            pr_draw_slot_box(pr, sx, sy, L.craft_sz,
                                             185, 235, 205, 220, 0,
                                             hov.kind == PR_HIT_CRAFT && hov.index == idx,
                                             NULL, ctype, cstack);
                        }
                    }
                }
            }
        }

        /* Equipment panel (Right side: Armor 0..2, Accessories 3..7 + Defense badge) */
        {
            static const char *const k_arm_lbl[3] = { "H", "B", "L" };
            int32_t def = tr_player_stat_defense(sim, p);
            int ew = 2 * L.eq_pitch + 12;
            int eh = 5 * L.eq_pitch + 28;
            la_fill(fb, L.eq_x - 6, L.eq_y - 22, ew, eh, 14, 20, 38, 175);
            la_rect(fb, L.eq_x - 6, L.eq_y - 22, ew, eh, 1, 80, 120, 195, 210);
            pr_text_o(pr, &pr->f9, L.eq_x, L.eq_y - 17, "Equip", 230, 240, 255, 255);

            for (r = 0; r < 3; r++) {
                pr_draw_slot_box(pr, L.eq_x, L.eq_y + r * L.eq_pitch, L.eq_sz,
                                 190, 245, 205, 215, 0,
                                 hov.kind == PR_HIT_ARMOR && hov.index == r,
                                 k_arm_lbl[r], p->armor_type[r], p->armor_stack[r]);
            }
            /* Defense shield badge under armor column */
            la_fill(fb, L.eq_x, L.eq_y + 3 * L.eq_pitch + 4, L.eq_sz, 36, 42, 56, 82, 230);
            la_rect(fb, L.eq_x, L.eq_y + 3 * L.eq_pitch + 4, L.eq_sz, 36, 1, 165, 195, 235, 240);
            pr_text_o(pr, &pr->f9, L.eq_x + 4, L.eq_y + 3 * L.eq_pitch + 8, "DEF", 180, 220, 255, 255);
            snprintf(buf, sizeof(buf), "%d", (int)def);
            pr_text_o(pr, &pr->f10, L.eq_x + 8, L.eq_y + 3 * L.eq_pitch + 21, buf, 255, 245, 170, 255);

            for (r = 0; r < 5; r++) {
                int ak = 3 + r;
                pr_draw_slot_box(pr, L.eq_x + L.eq_pitch, L.eq_y + r * L.eq_pitch, L.eq_sz,
                                 195, 220, 255, 215, 0,
                                 hov.kind == PR_HIT_ARMOR && hov.index == ak,
                                 "A", p->armor_type[ak], p->armor_stack[ak]);
            }
        }

        /* Open Chest panel (4x10) */
        if (p->chest >= 0) {
            const tr_tick_chest_t *ch = pr_find_chest(sim, p->chest);
            if (ch) {
                int cw = 10 * L.chest_pitch + 12;
                int chh = 4 * L.chest_pitch + 28;
                la_fill(fb, L.chest_x - 6, L.chest_y - 22, cw, chh, 24, 20, 14, 190);
                la_rect(fb, L.chest_x - 6, L.chest_y - 22, cw, chh, 1, 205, 170, 105, 225);
                pr_text_o(pr, &pr->f10, L.chest_x, L.chest_y - 18,
                          (ch->has_name && ch->name[0]) ? ch->name : "Chest",
                          255, 230, 155, 255);

                la_fill(fb, L.chest_loot_x, L.chest_loot_y, L.chest_btn_w, L.chest_btn_h,
                        hov.kind == PR_HIT_CHEST_LOOT ? 95 : 58, 72, 48, 235);
                la_rect(fb, L.chest_loot_x, L.chest_loot_y, L.chest_btn_w, L.chest_btn_h, 1, 195, 175, 115, 235);
                pr_text_o(pr, &pr->f9, L.chest_loot_x + 6, L.chest_loot_y + 3, "Loot All", 240, 250, 215, 255);

                la_fill(fb, L.chest_dep_x, L.chest_dep_y, L.chest_btn_w, L.chest_btn_h,
                        hov.kind == PR_HIT_CHEST_DEP ? 95 : 58, 65, 90, 235);
                la_rect(fb, L.chest_dep_x, L.chest_dep_y, L.chest_btn_w, L.chest_btn_h, 1, 165, 185, 230, 235);
                pr_text_o(pr, &pr->f9, L.chest_dep_x + 4, L.chest_dep_y + 3, "Deposit", 225, 235, 255, 255);

                la_fill(fb, L.chest_cls_x, L.chest_cls_y, 44, L.chest_btn_h,
                        hov.kind == PR_HIT_CHEST_CLOSE ? 120 : 85, 42, 42, 235);
                la_rect(fb, L.chest_cls_x, L.chest_cls_y, 44, L.chest_btn_h, 1, 220, 130, 130, 235);
                pr_text_o(pr, &pr->f9, L.chest_cls_x + 6, L.chest_cls_y + 3, "Close", 255, 225, 225, 255);

                for (r = 0; r < 4; r++) {
                    for (c = 0; c < 10; c++) {
                        int idx = r * 10 + c;
                        const tr_tick_chest_item_t *ci = &ch->item[idx];
                        pr_draw_slot_box(pr, L.chest_x + c * L.chest_pitch,
                                         L.chest_y + r * L.chest_pitch, L.chest_sz,
                                         255, 225, 170, 215, 0,
                                         hov.kind == PR_HIT_CHEST && hov.index == idx,
                                         NULL,
                                         ci->present ? ci->type : 0,
                                         ci->present ? ci->stack : 0);
                    }
                }
            }
        }
    }

    /* Hearts + Mana (top-right) */
    {
        const la_sprite_t *heart = pr_spr(pr, "Heart", 0);
        const la_sprite_t *mana = pr_spr(pr, "Mana", 0);
        int maxh = p->stat_life_max2 / 20;
        int life = p->stat_life;
        int x0 = fb->w - 28 - 10 * 16;
        snprintf(buf, sizeof(buf), "Life: %d/%d", p->stat_life, p->stat_life_max2);
        pr_text_o(pr, &pr->f10, x0, 4, buf, 255, 240, 240, 255);
        for (k = 0; k < maxh; k++) {
            int hx = x0 + (k % 10) * 16;
            int hy = 20 + (k / 10) * 16;
            int hp = life - k * 20;
            float fr = hp >= 20 ? 1.0f : (hp <= 0 ? 0.0f : (float)hp / 20.0f);
            if (heart) {
                la_blit_rot(fb, heart, 0, 0, heart->w, heart->h,
                            (float)hx + 7.0f, (float)hy + 7.0f,
                            (float)heart->w * 0.5f, (float)heart->h * 0.5f,
                            0.0f, 0.68f, 0, 255, 255, 255,
                            fr > 0.0f ? 110 + (int)(145.0f * fr) : 50);
            } else {
                la_fill(fb, hx, hy, 12, 12, 220, 40, 50, fr > 0.0f ? 255 : 60);
            }
        }
        if (p->stat_mana_max2 > 0) {
            int ns = p->stat_mana_max2 / 20;
            for (k = 0; k < ns; k++) {
                int mp = p->stat_mana - k * 20;
                if (mana) {
                    la_blit_rot(fb, mana, 0, 0, mana->w, mana->h,
                                (float)(fb->w - 14), 26.0f + (float)k * 16.0f,
                                (float)mana->w * 0.5f, (float)mana->h * 0.5f,
                                0.0f, 0.65f, 0, 255, 255, 255, mp > 0 ? 255 : 70);
                }
            }
        }
    }

    /* Minimap (top-right, M toggle) */
    if (h->show_minimap)
        pr_draw_minimap(pr, sim, &L);

    /* Boss HP bar */
    {
        int bi = -1, blife = 0, blmax = 0;
        for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
            const tr_tick_npc_t *n = &sim->npcs[i];
            if (n->active && (n->boss || pr_is_boss_type(n->type)) && n->life_max > 0) {
                if (bi < 0) bi = i;
                if (n->type == sim->npcs[bi].type || (n->type >= 13 && n->type <= 15)) {
                    blife += n->life;
                    blmax += n->life_max;
                }
            }
        }
        if (bi >= 0 && blmax > 0) {
            int bw = fb->w * 3 / 8;
            int bx = (fb->w - bw) / 2;
            int by = fb->h - 42;
            int fill = (int)((int64_t)bw * blife / blmax);
            la_fill(fb, bx - 2, by - 2, bw + 4, 14, 20, 12, 12, 230);
            la_fill(fb, bx, by, bw, 10, 70, 20, 20, 255);
            la_fill(fb, bx, by, fill, 10, 220, 40, 40, 255);
            la_fill(fb, bx, by, fill, 2, 255, 130, 120, 255);
            la_rect(fb, bx - 2, by - 2, bw + 4, 14, 1, 200, 170, 120, 255);
            snprintf(buf, sizeof(buf), "%s  %d/%d", pr_boss_name(sim->npcs[bi].type), blife, blmax);
            pr_text_o(pr, &pr->f10, (fb->w - pr_text_w(pr, &pr->f10, buf)) / 2, by - 16,
                      buf, 255, 235, 200, 255);
        }
    }

    /* Town NPC dialogue box */
    if (h->npc_talk_name && h->npc_talk_name[0] && h->npc_talk_text && h->npc_talk_text[0]) {
        la_fill(fb, L.npc_x, L.npc_y, L.npc_w, L.npc_h, 16, 22, 42, 225);
        la_rect(fb, L.npc_x, L.npc_y, L.npc_w, L.npc_h, 1, 130, 170, 235, 240);
        pr_text_o(pr, &pr->f10, L.npc_x + 10, L.npc_y + 8, h->npc_talk_name, 255, 230, 140, 255);
        pr_text_o(pr, &pr->f9, L.npc_x + 10, L.npc_y + 26, h->npc_talk_text, 235, 240, 250, 255);
        pr_text_o(pr, &pr->f9, L.npc_x + 10, L.npc_y + L.npc_h - 16,
                  "Press Esc or right-click away to close", 160, 185, 220, 220);
    }

    /* Quick-craft / action toast */
    if (h->toast_msg && h->toast_msg[0] && h->toast_ttl > 0) {
        int tw = pr_text_w(pr, &pr->f10, h->toast_msg);
        int tx = (fb->w - tw) / 2;
        int ty = h->inv_open ? 4 : 62;
        int ta = h->toast_ttl > 30 ? 255 : h->toast_ttl * 8;
        la_fill(fb, tx - 8, ty - 3, tw + 16, 18, 15, 35, 20, ta * 3 / 4);
        la_rect(fb, tx - 8, ty - 3, tw + 16, 18, 1, 120, 235, 140, ta);
        pr_text_o(pr, &pr->f10, tx, ty, h->toast_msg, 180, 255, 190, ta);
    }

    /* Toggleable F3 Debug / Parity HUD */
    if (h->show_f3) {
        int px = h->inv_open ? 444 : 10;
        int py = h->inv_open ? 22 : 62;
        int pw = 330, ph = 152;
        int active_npcs = 0, active_projs = 0, active_items = 0, active_dust = 0;
        int tx = (int)(p->position.x / 16.0f);
        int ty = (int)(p->position.y / 16.0f);
        const char *depth = (double)ty < sim->world.world_surface ? "Surface"
                            : ((double)ty < sim->world.rock_layer ? "Underground"
                            : (ty < sim->world.max_tiles_y - 200 ? "Cavern" : "Underworld"));
        for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++)
            if (sim->npcs[i].active) active_npcs++;
        for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++)
            if (sim->projectiles[i].active) active_projs++;
        for (i = 0; i < sim->item_count && i < TR_TICK_SIM_ITEM_CAP; i++)
            if (sim->items[i].active) active_items++;
        for (i = 0; i < TR_TICK_DUST_N; i++)
            if (sim->dust[i].active) active_dust++;

        la_fill(fb, px, py, pw, ph, 10, 14, 22, 195);
        la_rect(fb, px, py, pw, ph, 1, 90, 150, 220, 210);

        snprintf(buf, sizeof(buf), "F3 LUMINITE PARITY HUD  (client=%d)", h->client_on);
        pr_text_o(pr, &pr->f10, px + 8, py + 6, buf, 130, 220, 255, 255);

        snprintf(buf, sizeof(buf), "FPS: %.1f  |  Tick: %d  |  Sim: %.1f us/tick",
                 h->fps, h->tick, h->tick_us);
        pr_text_o(pr, &pr->f9, px + 8, py + 24, buf, 235, 240, 245, 255);

        snprintf(buf, sizeof(buf), "Pos: tile (%d, %d)  vel (%.2f, %.2f)  [%s]",
                 tx, ty, (double)p->velocity.x, (double)p->velocity.y, depth);
        pr_text_o(pr, &pr->f9, px + 8, py + 38, buf, 220, 235, 220, 255);

        snprintf(buf, sizeof(buf), "Time: %s %.0f  |  Entities: NPC %d Proj %d Item %d Dust %d",
                 sim->world.day_time ? "Day" : "Night", sim->world.time,
                 active_npcs, active_projs, active_items, active_dust);
        pr_text_o(pr, &pr->f9, px + 8, py + 52, buf, 225, 225, 200, 255);

        snprintf(buf, sizeof(buf), "Main.rand draws: %llu  |  Def: %d  Life: %d/%d",
                 (unsigned long long)sim->main_rand.draw_count,
                 (int)tr_player_stat_defense(sim, p),
                 p->stat_life, p->stat_life_max2);
        pr_text_o(pr, &pr->f9, px + 8, py + 66, buf, 200, 220, 255, 255);

        snprintf(buf, sizeof(buf), "Mats: Wood %d  Stone %d  Ore %d  Bars %d  Armor %d/3",
                 h->wood, h->stone, h->ore, h->bars, h->armor_pieces);
        pr_text_o(pr, &pr->f9, px + 8, py + 82, buf, 240, 220, 175, 255);

        snprintf(buf, sizeof(buf), "Stations: WB[%c] Furnace[%c] Anvil[%c]",
                 h->has_wb ? 'X' : ' ', h->has_furnace ? 'X' : ' ',
                 h->has_anvil ? 'X' : ' ');
        pr_text_o(pr, &pr->f9, px + 8, py + 96, buf, 200, 245, 190, 255);

        snprintf(buf, sizeof(buf), "Quick-Craft [C]: %s",
                 (h->next_craft_name && h->next_craft_name[0])
                     ? h->next_craft_name : "(gather wood/gel/stone/ore)");
        pr_text_o(pr, &pr->f9, px + 8, py + 112, buf, 255, 235, 130, 255);

        if (h->prof && h->prof->ticks > 0) {
            double dt = (double)h->prof->ticks * 1000.0;
            snprintf(buf, sizeof(buf), "Prof us: cli %.1f plr %.1f npc %.1f wrd %.1f liq %.1f",
                     (double)h->prof->client_frame_ns / dt,
                     (double)h->prof->player_update_ns / dt,
                     (double)h->prof->npc_update_ns / dt,
                     (double)h->prof->world_tile_update_ns / dt,
                     (double)h->prof->liquid_update_ns / dt);
            pr_text_o(pr, &pr->f9, px + 8, py + 128, buf, 180, 215, 245, 255);
        }
    }

    /* Bottom controls bar */
    {
        const char *bar = h->inv_open
            ? "LMB: Pick/Place/Craft  RMB: Split 1  Shift+LMB: Quick-Equip/Trash  Esc/I: Close Inv  M: Map  F3: HUD  F10/Cmd+Q: Quit"
            : "WASD/Space: Move  LMB: Use  RMB: Interact  1-0/Wheel: Hotbar  Esc/I: Inventory  M: Map  C: Quick-Craft  F3: HUD  R: Reset";
        la_fill(fb, 0, fb->h - 18, fb->w, 18, 0, 0, 0, 165);
        pr_text_o(pr, &pr->f9, 8, fb->h - 14, bar, 215, 225, 235, 255);
    }

    /* Hover Tooltip (drawn on top of panels) */
    if (!h->cursor_item || h->cursor_item->type <= 0) {
        if (hov.kind == PR_HIT_INV && hov.index >= 0 && hov.index < 58) {
            const tr_tick_item_t *it = &p->inventory[hov.index];
            if (it->type > 0 && it->stack > 0)
                pr_draw_tooltip(pr, h->mouse_sx, h->mouse_sy, it->type, -1);
        } else if (hov.kind == PR_HIT_ARMOR && hov.index >= 0 && hov.index < 8) {
            if (p->armor_type[hov.index] > 0 && p->armor_stack[hov.index] > 0)
                pr_draw_tooltip(pr, h->mouse_sx, h->mouse_sy, p->armor_type[hov.index], -1);
        } else if (hov.kind == PR_HIT_CRAFT && hov.index >= 0
                   && hov.index < sim->world.num_available_recipes) {
            int32_t ri = sim->world.available_recipe[hov.index];
            if (ri >= 0 && ri < TR_RECIPES_COUNT)
                pr_draw_tooltip(pr, h->mouse_sx, h->mouse_sy,
                                tr_recipes_create_item_type(ri), ri);
        } else if (hov.kind == PR_HIT_CHEST && p->chest >= 0) {
            const tr_tick_chest_t *ch = pr_find_chest(sim, p->chest);
            if (ch && hov.index >= 0 && hov.index < TR_TICK_SIM_CHEST_SLOTS
                && ch->item[hov.index].present && ch->item[hov.index].type > 0) {
                pr_draw_tooltip(pr, h->mouse_sx, h->mouse_sy, ch->item[hov.index].type, -1);
            }
        }
    }

    /* Held cursor item (drawn very last, right under mouse cursor) */
    if (h->cursor_item && h->cursor_item->type > 0 && h->cursor_item->stack > 0) {
        pr_draw_item_icon(pr, h->cursor_item->type, h->cursor_item->stack,
                          h->mouse_sx + 10, h->mouse_sy + 10, 26);
    }
}

static void pr_render_frame(pr_state_t *pr, const tr_tick_sim_t *sim, const pr_hud_info_t *h)
{
    pr_update_camera(pr, sim, 0);
    pr_draw_sky(pr, sim);
    pr_draw_world(pr, sim);
    pr_draw_items(pr, sim);
    pr_draw_gore(pr, sim);
    pr_draw_npcs(pr, sim);
    pr_draw_player(pr, sim, 0);
    pr_draw_liquids(pr, sim);
    pr_draw_projectiles(pr, sim);
    pr_draw_dust(pr, sim);
    if (h && h->ui_enabled)
        pr_draw_hud(pr, sim, h);
}

/* ---- portable zero-dependency RGBA PNG writer -------------------------- */

static uint32_t pr_crc32_update(uint32_t crc, const uint8_t *buf, size_t len)
{
    size_t i;
    int bit;
    crc = ~crc;
    for (i = 0; i < len; i++) {
        crc ^= (uint32_t)buf[i];
        for (bit = 0; bit < 8; bit++) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static void pr_put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xFFu);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

static int pr_write_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len)
{
    uint8_t hdr[8];
    uint8_t crc_be[4];
    uint32_t crc;
    pr_put_be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    crc = pr_crc32_update(0, hdr + 4, 4);
    if (len > 0)
        crc = pr_crc32_update(crc, data, len);
    pr_put_be32(crc_be, crc);
    if (fwrite(hdr, 1, 8, f) != 8) return -1;
    if (len > 0 && fwrite(data, 1, len, f) != len) return -1;
    if (fwrite(crc_be, 1, 4, f) != 4) return -1;
    return 0;
}

static int pr_write_png(const la_fb_t *fb, const char *path)
{
    static const uint8_t k_sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    uint8_t ihdr[13];
    size_t row_bytes = 1u + (size_t)fb->w * 4u;
    size_t raw_len = row_bytes * (size_t)fb->h;
    size_t max_blk = 65535u;
    size_t n_blks = (raw_len + max_blk - 1u) / max_blk;
    size_t zlen = 2u + raw_len + n_blks * 5u + 4u;
    uint8_t *raw = NULL;
    uint8_t *zbuf = NULL;
    uint32_t s1 = 1u, s2 = 0u;
    size_t y, off = 0, zoff = 0, i;
    FILE *f = NULL;
    int rc = -1;

    raw = (uint8_t *)malloc(raw_len);
    zbuf = (uint8_t *)malloc(zlen);
    if (!raw || !zbuf)
        goto out;

    for (y = 0; y < (size_t)fb->h; y++) {
        raw[y * row_bytes] = 0; /* filter type 0: None */
        memcpy(raw + y * row_bytes + 1u, fb->px + y * (size_t)fb->w * 4u, (size_t)fb->w * 4u);
    }
    for (i = 0; i < raw_len; i++) {
        s1 = (s1 + (uint32_t)raw[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }

    zbuf[zoff++] = 0x78u; /* zlib CMF: deflate, 32K window */
    zbuf[zoff++] = 0x01u; /* zlib FLG: no dict, check bits */
    while (off < raw_len) {
        size_t rem = raw_len - off;
        uint16_t blen = (uint16_t)(rem > max_blk ? max_blk : rem);
        uint16_t nlen = (uint16_t)(~blen);
        uint8_t bfinal = (off + blen >= raw_len) ? 1u : 0u;
        zbuf[zoff++] = bfinal;
        zbuf[zoff++] = (uint8_t)(blen & 0xFFu);
        zbuf[zoff++] = (uint8_t)((blen >> 8) & 0xFFu);
        zbuf[zoff++] = (uint8_t)(nlen & 0xFFu);
        zbuf[zoff++] = (uint8_t)((nlen >> 8) & 0xFFu);
        memcpy(zbuf + zoff, raw + off, blen);
        zoff += blen;
        off += blen;
    }
    pr_put_be32(zbuf + zoff, (s2 << 16) | s1);
    zoff += 4u;

    f = fopen(path, "wb");
    if (!f)
        goto out;
    if (fwrite(k_sig, 1, 8, f) != 8)
        goto out;
    pr_put_be32(ihdr, (uint32_t)fb->w);
    pr_put_be32(ihdr + 4, (uint32_t)fb->h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 6;  /* RGBA */
    ihdr[10] = 0; /* deflate */
    ihdr[11] = 0; /* filter */
    ihdr[12] = 0; /* interlace none */
    if (pr_write_chunk(f, "IHDR", ihdr, 13) != 0)
        goto out;
    if (pr_write_chunk(f, "IDAT", zbuf, (uint32_t)zoff) != 0)
        goto out;
    if (pr_write_chunk(f, "IEND", NULL, 0) != 0)
        goto out;
    rc = 0;

out:
    if (f) fclose(f);
    free(zbuf);
    free(raw);
    return rc;
}

#endif /* LUMINITE_PLAY_RENDER_H */
