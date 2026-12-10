#include "render.h"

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

int pr_text_w(const pr_state_t *pr, const la_font_t *f, const char *s)
{
    if (f && f->ok)
        return la_text_w(f, s);
    return (int)strlen(s) * 8;
}

int pr_text_o(pr_state_t *pr, const la_font_t *f, int x, int y,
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

int pr_init(pr_state_t *pr, int w, int h, const char *atlas_path)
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

void pr_destroy(pr_state_t *pr)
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

const la_sprite_t *pr_spr(pr_state_t *pr, const char *fmt, int id)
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

void pr_light_at(const tr_tick_sim_t *sim, float wx, float wy,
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

void pr_update_camera(pr_state_t *pr, const tr_tick_sim_t *sim, int instant)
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


void pr_render_frame(pr_state_t *pr, const tr_tick_sim_t *sim, const pr_hud_info_t *h)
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
#if LUMINITE_WITH_UI
    if (h && h->ui_enabled)
        pr_draw_hud(pr, sim, h);
#endif
}

/* ---- portable zero-dependency RGBA PNG writer -------------------------- */

