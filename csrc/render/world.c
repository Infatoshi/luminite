#include "render.h"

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

void pr_fallback_tile_color(uint16_t t, int *r, int *g, int *b)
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

void pr_draw_world(pr_state_t *pr, const tr_tick_sim_t *sim)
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

void pr_draw_liquids(pr_state_t *pr, const tr_tick_sim_t *sim)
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

