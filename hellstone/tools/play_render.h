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
#include "terraria/tables/proj_sets.h"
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
    float walk_acc;
    pr_spr_entry_t cache[PR_SPR_CACHE_N];
} pr_state_t;

typedef struct {
    int tick;
    double fps;
    double tick_us;
    int show_f3;
    int mouse_sx;
    int mouse_sy;
    int client_on;
    const tr_tick_profile_t *prof;
    const char *next_craft_name;
    const char *toast_msg;
    int toast_ttl;
    int wood;
    int stone;
    int ore;
    int bars;
    int has_wb;
    int has_furnace;
    int has_anvil;
    int armor_pieces;
} pr_hud_info_t;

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

    top_r = pr_lerp_i(56, 10, night);
    top_g = pr_lerp_i(118, 15, night);
    top_b = pr_lerp_i(242, 40, night);
    mid_r = pr_lerp_i(108, 16, night);
    mid_g = pr_lerp_i(176, 25, night);
    mid_b = pr_lerp_i(252, 58, night);
    bot_r = pr_lerp_i(178, 28, night);
    bot_g = pr_lerp_i(228, 42, night);
    bot_b = pr_lerp_i(255, 84, night);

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
                float bw = 0.25f * (1.0f - night) * (1.0f - dawn * 0.6f) * (1.0f - dusk * 0.6f);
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
        float sx = (float)(f * (double)(fb->w + 120)) - 60.0f;
        float sy = (float)((double)fb->h * 0.44 - sin(f * 3.14159265) * (double)fb->h * 0.35);
        if (sy < (float)surf_clip + 40.0f) {
            if (sim->world.day_time) {
                const la_sprite_t *s = pr_spr(pr, "Sun", 0);
                if (s)
                    la_blit_rot(fb, s, 0, 0, s->w, s->h, sx, sy,
                                (float)s->w * 0.5f, (float)s->h * 0.5f,
                                0.0f, 0.72f, 0, 255, 255, 245, 255);
            } else {
                const la_sprite_t *s = pr_spr(pr, "Moon_%d", 0);
                if (s) {
                    int ph = sim->world.moon_phase & 7;
                    la_blit_rot(fb, s, 0, ph * 50, 50, 50, sx, sy,
                                25.0f, 25.0f, 0.0f, 1.0f, 0, 240, 245, 255, 255);
                }
            }
        }
    }

    /* Parallax mountain & forest layers anchored to surface horizon */
    if (surf_clip > 0) {
        float h0 = (float)fb->h * 0.56f;
        float horizon_y = (float)(grass_y - (double)pr->cam_y);
        float bg_scale_h = (float)fb->h / 540.0f;
        const la_sprite_t *mtn = pr_spr(pr, "Background_%d", 7);
        if (mtn) {
            float msc = 0.78f * (bg_scale_h < 0.75f ? 0.75f : bg_scale_h);
            int mtop = (int)(h0 + (horizon_y - h0) * 0.24f - 210.0f * msc);
            int mr = pr_lerp_i(175, 42, night);
            int mg = pr_lerp_i(205, 56, night);
            int mb = pr_lerp_i(235, 92, night);
            pr_draw_bg_layer(fb, mtn, mtop, (int)(pr->cam_x * 0.14f), msc, surf_clip, mr, mg, mb, 1);
        }
        const la_sprite_t *forest = pr_spr(pr, "Background_%d", 55);
        if (forest) {
            float fsc = 0.64f * (bg_scale_h < 0.72f ? 0.72f : bg_scale_h);
            int ftop = (int)(h0 + (horizon_y - h0) * 0.42f - 332.0f * fsc);
            int fr = pr_lerp_i(212, 34, night);
            int fg = pr_lerp_i(230, 46, night);
            int fb_c = pr_lerp_i(220, 70, night);
            pr_draw_bg_layer(fb, forest, ftop, (int)(pr->cam_x * 0.30f), fsc, surf_clip, fr, fg, fb_c, 1);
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

    /* Underground backdrop */
    for (tx = tx0; tx <= tx1; tx++) {
        for (ty = ty0; ty <= ty1; ty++) {
            uint8_t lr = 160, lg = 160, lb = 160;
            if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height || ty < surf)
                continue;
            if (sim->client.on)
                tr_light_get_color_rgb(sim, tx, ty, &lr, &lg, &lb);
            la_fill(fb, (int)floorf((float)tx * 16.0f - pr->cam_x),
                    (int)floorf((float)ty * 16.0f - pr->cam_y), 16, 16,
                    74 * (int)lr / 255, 54 * (int)lg / 255, 40 * (int)lb / 255, 255);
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
                if (t < 699 && sim->world.tile_frame[t] > 0) {
                    if (t == 17 || t == 77 || t == 133)
                        fy += 38 * sim->world.tile_frame[t];
                    else if (t == 215 || t == 31 || t == 12)
                        fy += 36 * sim->world.tile_frame[t];
                }
                if (s) {
                    pr_blit_tile(fb, s, fx, fy, dx, dy,
                                 (int)((bits >> 24) & 1u),
                                 (int)((bits >> 25) & 7u),
                                 (int)lr, (int)lg, (int)lb);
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

    /* Liquids */
    for (tx = tx0; tx <= tx1; tx++) {
        for (ty = ty0; ty <= ty1; ty++) {
            size_t id;
            int amt, lt, hpx, dx, dy, a;
            uint8_t lr = 200, lg = 200, lb = 200;
            const la_sprite_t *s;
            if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
                continue;
            id = tr_tile_id(w, tx, ty);
            amt = (int)w->liquid[id].amount;
            if (!amt)
                continue;
            if ((w->state[id].bits & TR_STATE_ACTIVE) && w->tile_type[id] < 699
                && sim->world.tile_solid[w->tile_type[id]])
                continue;
            lt = (int)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
            hpx = (amt * 16 + 254) / 255;
            dx = (int)floorf((float)tx * 16.0f - pr->cam_x);
            dy = (int)floorf((float)ty * 16.0f - pr->cam_y) + 16 - hpx;
            if (sim->client.on)
                tr_light_get_color_rgb(sim, tx, ty, &lr, &lg, &lb);
            s = pr_spr(pr, "Liquid_%d", lt == 1 ? 1 : (lt == 2 ? 11 : 0));
            if (!s)
                s = pr_spr(pr, "Liquid_%d", 0);
            if (lt == 1) {
                lr = 255; lg = 255; lb = 255;
                a = 235;
            } else {
                a = 170;
            }
            if (s)
                la_blit(fb, s, 0, 0, 16, hpx, dx, dy, 0, (int)lr, (int)lg, (int)lb, a);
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

/* ---- HUD & F3 debug overlay -------------------------------------------- */

static void pr_draw_hud(pr_state_t *pr, const tr_tick_sim_t *sim, const pr_hud_info_t *h)
{
    la_fb_t *fb = &pr->fb;
    const tr_tick_player_t *p = &sim->players[0];
    const la_sprite_t *back = pr_spr(pr, "Inventory_Back", 0);
    char buf[256];
    int i, k;

    /* Hovered tile highlight + crosshair */
    if (h->mouse_sx >= 0 && h->mouse_sx < fb->w && h->mouse_sy >= 0 && h->mouse_sy < fb->h) {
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

    /* Hotbar (slots 0..9 -> keys 1..9, 0) */
    for (i = 0; i < 10; i++) {
        int x = 10 + i * 34;
        int y = 20;
        const tr_tick_item_t *it = &p->inventory[i];
        int sel = (i == p->selected_item);
        if (back) {
            la_blit_rot(fb, back, 0, 0, back->w, back->h,
                        (float)x + 15.0f, (float)y + 15.0f,
                        (float)back->w * 0.5f, (float)back->h * 0.5f,
                        0.0f, sel ? 0.64f : 0.56f, 0, 255, 255, 255, sel ? 255 : 200);
        } else {
            la_fill(fb, x, y, 30, 30, sel ? 70 : 35, sel ? 95 : 50, sel ? 140 : 85, 210);
        }
        if (sel)
            la_rect(fb, x - 1, y - 1, 32, 32, 1, 255, 225, 90, 255);
        snprintf(buf, sizeof(buf), "%d", (i + 1) % 10);
        pr_text_o(pr, &pr->f9, x + 2, y + 1, buf, 200, 215, 240, 210);
        if (it->type > 0 && it->stack > 0) {
            const la_sprite_t *s = pr_spr(pr, "Item_%d", it->type);
            if (s) {
                int m = s->w > s->h ? s->w : s->h;
                float sc = m > 22 ? 22.0f / (float)m : 1.0f;
                la_blit_rot(fb, s, 0, 0, s->w, s->h,
                            (float)x + 15.0f, (float)y + 15.0f,
                            (float)s->w * 0.5f, (float)s->h * 0.5f,
                            0.0f, sc, 0, 255, 255, 255, 255);
            } else {
                la_fill(fb, x + 8, y + 8, 14, 14, 230, 210, 120, 255);
            }
            if (it->stack > 1) {
                snprintf(buf, sizeof(buf), "%d", it->stack);
                pr_text_o(pr, &pr->f9, x + 4, y + 18, buf, 255, 255, 255, 255);
            }
        }
    }
    snprintf(buf, sizeof(buf), "Luminite C Terraria 1.4.4.9  |  Slot %d (id=%d)",
             (p->selected_item + 1) % 10,
             (p->selected_item >= 0 && p->selected_item < 58)
                 ? p->inventory[p->selected_item].type : 0);
    pr_text_o(pr, &pr->f10, 10, 4, buf, 240, 245, 255, 255);

    /* Hearts + Mana */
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
                la_fill(fb, hx, hy, 12, 12, 220, 40, 50,
                        fr > 0.0f ? 255 : 60);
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

    /* Quick-craft toast */
    if (h->toast_msg && h->toast_msg[0] && h->toast_ttl > 0) {
        int tw = pr_text_w(pr, &pr->f10, h->toast_msg);
        int tx = (fb->w - tw) / 2;
        int ty = 62;
        int ta = h->toast_ttl > 30 ? 255 : h->toast_ttl * 8;
        la_fill(fb, tx - 8, ty - 3, tw + 16, 18, 15, 35, 20, ta * 3 / 4);
        la_rect(fb, tx - 8, ty - 3, tw + 16, 18, 1, 120, 235, 140, ta);
        pr_text_o(pr, &pr->f10, tx, ty, h->toast_msg, 180, 255, 190, ta);
    }

    /* Toggleable F3 Debug / Parity HUD */
    if (h->show_f3) {
        int px = 10, py = 62, pw = 330, ph = 152;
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

        snprintf(buf, sizeof(buf), "Main.rand draws: %llu  |  Life: %d/%d",
                 (unsigned long long)sim->main_rand.draw_count,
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
        const char *bar = "WASD/Space: Move  LMB: Use  RMB: Interact  1-0/Wheel: Hotbar  C: Quick-Craft  F3: HUD  R: Reset  Esc: Quit";
        la_fill(fb, 0, fb->h - 18, fb->w, 18, 0, 0, 0, 165);
        pr_text_o(pr, &pr->f9, 8, fb->h - 14, bar, 215, 225, 235, 255);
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
    pr_draw_projectiles(pr, sim);
    pr_draw_dust(pr, sim);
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
