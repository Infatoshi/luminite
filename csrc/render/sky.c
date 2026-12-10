#include "render.h"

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

void pr_draw_sky(pr_state_t *pr, const tr_tick_sim_t *sim)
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

