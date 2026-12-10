/*
 * worldgen_timelapse: Demo 3. Runs hellstone's native 107-pass Terraria
 * 1.4.4.9 worldgen on one seed, one pass at a time
 * (tr_worldgen_run_range(wg, p, p + 1)), renders the whole 4,200 x 1,200
 * world after every pass into a 1920 x 1080 canvas and pipes the frames to
 * ffmpeg (H.264, 60 fps).
 *
 *   worldgen_timelapse --atlas /tmp/luminite_renders/sprites.atlas
 *                      --out /tmp/luminite_renders/worldgen_107.mp4
 *                      [--seed 12345] [--match 1] [--png-dir DIR]
 *                      [--frames-per-pass 5] [--final-hold 120]
 *
 * Map colours are the mean opaque colour of each Tiles_<id>.png /
 * Wall_<id>.png sprite (from the atlas), with Terraria-map-like overrides
 * for the grasses so biomes read at a glance. --match 1 (seed 12345 only)
 * compares the port's world after each pass with the oracle's recorded
 * boundary b<p+1> (tr_worldgen_match_boundary, the accept-exact matcher) and
 * the HUD shows the verdict; the match time is excluded from the C wall time.
 * --png-dir writes pass_<id>.png keyframes via ffmpeg for inspection.
 * Presentation only: nothing here changes worldgen.
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "terraria/unified_random.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_sim.h"

#include "luminite_atlas.h"

#ifndef LUMINITE_ROOT
#define LUMINITE_ROOT "."
#endif

enum { CW = 1920, CH = 1080, MAP_Y = 178, NPASS = 107 };

typedef struct {
    char atlas[4096];
    char out[4096];
    char png_dir[4096];
    char boundary_root[4096];
    int32_t seed;
    int match;
    int fpp;
    int final_hold;
} wt_cfg_t;

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static uint8_t g_tile_rgb[700][3];
static uint8_t g_wall_rgb[400][3];
static uint8_t g_tile_have[700];

static void set_rgb(uint8_t *d, int r, int g, int b)
{
    d[0] = (uint8_t)r;
    d[1] = (uint8_t)g;
    d[2] = (uint8_t)b;
}

static void build_palette(const la_atlas_t *a)
{
    int i;
    char name[64];
    la_sprite_t s;
    for (i = 0; i < 700; i++) {
        snprintf(name, sizeof(name), "Tiles_%d", i);
        if (la_get(a, name, &s) == 0) {
            set_rgb(g_tile_rgb[i], s.avg[0], s.avg[1], s.avg[2]);
            g_tile_have[i] = 1;
        } else {
            set_rgb(g_tile_rgb[i], 200, 0, 200);
        }
    }
    for (i = 0; i < 400; i++) {
        snprintf(name, sizeof(name), "Wall_%d", i);
        if (la_get(a, name, &s) == 0)
            set_rgb(g_wall_rgb[i], s.avg[0] * 55 / 100, s.avg[1] * 55 / 100, s.avg[2] * 55 / 100);
        else
            set_rgb(g_wall_rgb[i], 40, 32, 28);
    }
    /* Grass tops dominate the surface read; their sheets average to mud, so
     * use the colours the in-game map draws (MapHelper tile colours). */
    set_rgb(g_tile_rgb[2], 28, 216, 94);     /* grass */
    set_rgb(g_tile_rgb[23], 141, 137, 223);  /* corrupt grass */
    set_rgb(g_tile_rgb[60], 143, 215, 29);   /* jungle grass */
    set_rgb(g_tile_rgb[70], 93, 127, 255);   /* mushroom grass */
    set_rgb(g_tile_rgb[109], 78, 193, 227);  /* hallowed grass */
    set_rgb(g_tile_rgb[199], 208, 80, 80);   /* crimson grass */
    set_rgb(g_tile_rgb[3], 27, 197, 109);    /* plants */
    set_rgb(g_tile_rgb[5], 151, 107, 75);    /* tree trunk */
    set_rgb(g_tile_rgb[192], 26, 196, 84);   /* leaf block */
}

/* Per-tile map colour (Terraria map layering: tile, liquid, wall, background). */
static void tile_color(const tr_world_t *w, int32_t x, int32_t y, double surf, double rock,
                       uint8_t out[3])
{
    size_t id = tr_tile_id(w, x, y);
    uint32_t bits = w->state[id].bits;
    if (bits & TR_STATE_ACTIVE) {
        uint16_t t = w->tile_type[id];
        const uint8_t *c = t < 700 ? g_tile_rgb[t] : g_tile_rgb[0];
        memcpy(out, c, 3);
        return;
    }
    if (w->liquid[id].amount > 0) {
        int lt = w->liquid[id].flags & TR_LIQUID_TYPE_MASK;
        if (lt == 1)
            set_rgb(out, 253, 72, 3);
        else if (lt == 2)
            set_rgb(out, 254, 194, 20);
        else if (lt == 3)
            set_rgb(out, 190, 150, 255);
        else
            set_rgb(out, 9, 61, 191);
        return;
    }
    if (w->wall_type[id] > 0 && w->wall_type[id] < 400) {
        memcpy(out, g_wall_rgb[w->wall_type[id]], 3);
        return;
    }
    if (y >= w->height - 200) {
        set_rgb(out, 38, 8, 8);
    } else if (surf > 1.0 && (double)y < surf) {
        double f = (double)y / surf;
        set_rgb(out, (int)(70 + 62 * f), (int)(112 + 58 * f), (int)(200 + 48 * f));
    } else if (surf <= 1.0) {
        set_rgb(out, 22, 26, 38);
    } else if ((double)y < rock) {
        set_rgb(out, 74, 52, 40);
    } else {
        double f = ((double)y - rock) / ((double)(w->height - 200) - rock + 1.0);
        set_rgb(out, (int)(64 - 24 * f), (int)(58 - 22 * f), (int)(54 - 20 * f));
    }
}

/* Box-filter the world into a mw x mh RGB map. */
static void render_map(const tr_world_t *w, double surf, double rock, uint8_t *map, int mw, int mh,
                       uint8_t *tilebuf)
{
    int32_t x, y;
    int mx, my;
    for (x = 0; x < w->width; x++)
        for (y = 0; y < w->height; y++)
            tile_color(w, x, y, surf, rock, tilebuf + ((size_t)y * w->width + x) * 3);
    for (my = 0; my < mh; my++) {
        int y0 = (int)((int64_t)my * w->height / mh), y1 = (int)((int64_t)(my + 1) * w->height / mh);
        for (mx = 0; mx < mw; mx++) {
            int x0 = (int)((int64_t)mx * w->width / mw), x1 = (int)((int64_t)(mx + 1) * w->width / mw);
            int sr = 0, sg = 0, sb = 0, n = 0, yy, xx;
            if (y1 <= y0) y1 = y0 + 1;
            if (x1 <= x0) x1 = x0 + 1;
            for (yy = y0; yy < y1; yy++)
                for (xx = x0; xx < x1; xx++) {
                    const uint8_t *c = tilebuf + ((size_t)yy * w->width + xx) * 3;
                    sr += c[0];
                    sg += c[1];
                    sb += c[2];
                    n++;
                }
            map[((size_t)my * mw + mx) * 3 + 0] = (uint8_t)(sr / n);
            map[((size_t)my * mw + mx) * 3 + 1] = (uint8_t)(sg / n);
            map[((size_t)my * mw + mx) * 3 + 2] = (uint8_t)(sb / n);
        }
    }
}

static int key_pass(const char *name)
{
    static const char *keys[] = {"Terrain", "Corruption", "Jungle", "Dungeon", "Underworld",
                                 "Settle Liquids", "Smooth World", "Shinies", "Living Trees",
                                 "Floating Islands", "Mushroom Patches", "Granite", "Marble",
                                 "Wet Jungle", "Lakes", "Beaches", "Pyramids", "Grass", "Hives",
                                 "Spreading Grass", "Glowing Mushrooms and Jungle Plants",
                                 "Dunes", "Ocean Sand", "Spider Caves", "Larva",
                                 "Final Cleanup", NULL};
    int i;
    for (i = 0; keys[i]; i++)
        if (strcmp(name, keys[i]) == 0)
            return 1;
    return 0;
}

static int parse_args(wt_cfg_t *c, int argc, char **argv)
{
    int i;
    memset(c, 0, sizeof(*c));
    c->seed = 12345;
    c->match = 1;
    c->fpp = 5;
    c->final_hold = 150;
    snprintf(c->atlas, sizeof(c->atlas), "/tmp/luminite_renders/sprites.atlas");
    snprintf(c->out, sizeof(c->out), "/tmp/luminite_renders/worldgen_107.mp4");
    snprintf(c->boundary_root, sizeof(c->boundary_root), "%s",
             LUMINITE_ROOT "/out/cs/schema-v2-20260827/standard/capture-a");
    for (i = 1; i + 1 < argc; i += 2) {
        const char *k = argv[i], *v = argv[i + 1];
        if (strcmp(k, "--atlas") == 0)
            snprintf(c->atlas, sizeof(c->atlas), "%s", v);
        else if (strcmp(k, "--out") == 0)
            snprintf(c->out, sizeof(c->out), "%s", v);
        else if (strcmp(k, "--png-dir") == 0)
            snprintf(c->png_dir, sizeof(c->png_dir), "%s", v);
        else if (strcmp(k, "--boundaries") == 0)
            snprintf(c->boundary_root, sizeof(c->boundary_root), "%s", v);
        else if (strcmp(k, "--seed") == 0)
            c->seed = (int32_t)strtol(v, NULL, 10);
        else if (strcmp(k, "--match") == 0)
            c->match = atoi(v);
        else if (strcmp(k, "--frames-per-pass") == 0)
            c->fpp = atoi(v);
        else if (strcmp(k, "--final-hold") == 0)
            c->final_hold = atoi(v);
        else {
            fprintf(stderr, "unknown argument %s\n", k);
            return 2;
        }
    }
    if (i != argc) {
        fprintf(stderr, "usage: worldgen_timelapse [--atlas F] [--out F.mp4] [--seed N] [--match 0|1] "
                        "[--png-dir DIR] [--frames-per-pass N] [--final-hold N]\n");
        return 2;
    }
    if (c->seed != 12345)
        c->match = 0; /* the oracle boundaries are the seed-12345 capture */
    return 0;
}

/* Same seed swap as tests/worldgen_scen.c run_worldgen. */
static int wg_start(const wt_cfg_t *cfg, tr_worldgen_sim_t *wg)
{
    tr_worldgen_identity_t id;
    tr_unified_random_t r;
    char b0[4200];
    tr_worldgen_identity_default(&id);
    if (tr_worldgen_sim_init(wg, &id) != TR_WG_OK)
        return -1;
    wg->verify = false;
    snprintf(b0, sizeof(b0), "%s/b000", cfg->boundary_root);
    if (tr_worldgen_load_boundary(wg, b0) != TR_WG_OK) {
        fprintf(stderr, "load boundary0 %s failed\n", b0);
        return -1;
    }
    wg->verify = false;
    wg->identity.effective_seed = cfg->seed;
    wg->identity.worldfile_seed = cfg->seed;
    wg->gen_rand_seed = cfg->seed;
    wg->last_seed = cfg->seed;
    tr_urand_init(&r, cfg->seed);
    wg->jungle_hut = (uint16_t)tr_urand_next_max(&r, 5);
    return 0;
}

typedef struct {
    int pass;
    const char *name;
    double pass_s, cum_s;
    int match; /* 1 PASS, 0 FAIL, -1 not checked */
    int matched_n, checked_n;
} hud_t;

static void draw_frame(la_fb_t *fb, const uint8_t *map, const uint8_t *prev_map, int fade_num,
                       int fade_den, int mw, int mh, const hud_t *h, const la_font_t *f16,
                       const la_font_t *f28, const la_font_t *f44, const uint8_t (*seg)[3],
                       int32_t seed)
{
    char buf[256];
    int x, y, i, mx0 = (CW - mw) / 2;
    /* backdrop: dark vertical gradient */
    for (y = 0; y < CH; y++) {
        uint8_t r = (uint8_t)(10 + y * 8 / CH), g = (uint8_t)(12 + y * 8 / CH), b = (uint8_t)(20 + y * 14 / CH);
        uint8_t *row = fb->px + (size_t)y * CW * 4;
        for (x = 0; x < CW; x++) {
            row[x * 4 + 0] = r;
            row[x * 4 + 1] = g;
            row[x * 4 + 2] = b;
            row[x * 4 + 3] = 255;
        }
    }
    /* header */
    la_text(fb, f44, 60, 34, "Terraria 1.4.4.9 Bit-Exact Worldgen", 245, 240, 225, 255);
    snprintf(buf, sizeof(buf), "Seed %d   |   4,200 x 1,200 tiles   |   107 native C passes (hellstone)",
             (int)seed);
    la_text(fb, f28, 62, 100, buf, 170, 180, 200, 255);
    /* oracle badge (top right) */
    if (h->match != -1 || h->checked_n > 0) {
        int ok = h->checked_n > 0 && h->matched_n == h->checked_n;
        const char *l1 = ok ? "ORACLE MATCH" : "ORACLE MISMATCH";
        int bw = 520, bx = CW - 60 - bw, by = 34;
        la_fill(fb, bx, by, bw, 104, ok ? 18 : 60, ok ? 60 : 16, ok ? 32 : 16, 255);
        la_rect(fb, bx, by, bw, 104, 3, ok ? 70 : 220, ok ? 220 : 70, ok ? 120 : 70, 255);
        la_text(fb, f28, bx + 22, by + 12, l1, ok ? 120 : 255, ok ? 255 : 120, ok ? 160 : 120, 255);
        snprintf(buf, sizeof(buf), "%d / %d passes bit-exact", h->matched_n, h->checked_n);
        la_text(fb, f28, bx + 22, by + 56, buf, 225, 235, 225, 255);
    } else {
        int bw = 520, bx = CW - 60 - bw, by = 34;
        la_fill(fb, bx, by, bw, 104, 30, 36, 52, 255);
        la_rect(fb, bx, by, bw, 104, 3, 90, 110, 160, 255);
        la_text(fb, f28, bx + 22, by + 12, "PORT-GENERATED SEED", 200, 210, 240, 255);
        la_text(fb, f28, bx + 22, by + 56, "same verified pass code", 200, 210, 240, 255);
    }
    /* map with frame */
    la_fill(fb, mx0 - 4, MAP_Y - 4, mw + 8, mh + 8, 60, 70, 95, 255);
    for (y = 0; y < mh; y++) {
        uint8_t *row = fb->px + ((size_t)(MAP_Y + y) * CW + mx0) * 4;
        const uint8_t *m = map + (size_t)y * mw * 3;
        const uint8_t *pm = prev_map ? prev_map + (size_t)y * mw * 3 : NULL;
        for (x = 0; x < mw; x++) {
            int r = m[x * 3], g = m[x * 3 + 1], b = m[x * 3 + 2];
            if (pm && fade_num < fade_den) {
                r = (pm[x * 3] * (fade_den - fade_num) + r * fade_num) / fade_den;
                g = (pm[x * 3 + 1] * (fade_den - fade_num) + g * fade_num) / fade_den;
                b = (pm[x * 3 + 2] * (fade_den - fade_num) + b * fade_num) / fade_den;
            }
            row[x * 4 + 0] = (uint8_t)r;
            row[x * 4 + 1] = (uint8_t)g;
            row[x * 4 + 2] = (uint8_t)b;
            row[x * 4 + 3] = 255;
        }
    }
    /* pass title */
    snprintf(buf, sizeof(buf), "Pass %d/107", h->pass + 1);
    x = la_text(fb, f44, 60, MAP_Y + mh + 34, buf, 255, 214, 90, 255);
    snprintf(buf, sizeof(buf), ":  %s", h->name);
    la_text(fb, f44, x, MAP_Y + mh + 34, buf, 245, 240, 225, 255);
    snprintf(buf, sizeof(buf), "C wall time  %.2f s cumulative   (this pass %.0f ms)", h->cum_s,
             h->pass_s * 1000.0);
    la_text(fb, f28, 62, MAP_Y + mh + 104, buf, 170, 200, 235, 255);
    if (h->match >= 0) {
        snprintf(buf, sizeof(buf), "%s oracle boundary b%03d", h->match ? "MATCHES" : "DIFFERS FROM",
                 h->pass + 1);
        i = la_text_w(f28, buf);
        la_text(fb, f28, CW - 60 - i, MAP_Y + mh + 104, buf, h->match ? 120 : 255, h->match ? 240 : 110,
                h->match ? 150 : 110, 255);
    }
    /* 107-segment progress bar */
    {
        int bx = 60, bw = CW - 120, by = MAP_Y + mh + 162, bh = 34;
        la_fill(fb, bx - 3, by - 3, bw + 6, bh + 6, 40, 46, 64, 255);
        for (i = 0; i < NPASS; i++) {
            int sx = bx + i * bw / NPASS, ex = bx + (i + 1) * bw / NPASS - 2;
            if (i <= h->pass)
                la_fill(fb, sx, by, ex - sx, bh, seg[i][0], seg[i][1], seg[i][2], 255);
            else
                la_fill(fb, sx, by, ex - sx, bh, 26, 30, 44, 255);
        }
        la_rect(fb, bx + h->pass * bw / NPASS - 2, by - 5, bw / NPASS + 2, bh + 10, 2, 255, 230, 120, 255);
    }
    la_text(fb, f16, 60, CH - 46,
            "Every frame is the live C world after the named pass: no oracle, no dotnet, single thread. "
            "Colours are the mean of each official tile/wall sprite.",
            120, 130, 150, 255);
}

int main(int argc, char **argv)
{
    wt_cfg_t cfg;
    static tr_worldgen_sim_t wg;
    la_atlas_t atlas;
    la_font_t f16, f28, f44;
    la_fb_t fb;
    FILE *ff, *devnull;
    uint8_t *map, *prev, *tilebuf;
    uint8_t seg[NPASS][3];
    int mw = CW, mh, pass, rc, matched = 0, checked = 0;
    double cum = 0.0, t_all = now_s(), match_s = 0.0;
    long frames = 0;

    if ((rc = parse_args(&cfg, argc, argv)) != 0)
        return rc;
    if (la_open(&atlas, cfg.atlas) != 0)
        return 1;
    if (la_font_load(&atlas, &f16, 16) || la_font_load(&atlas, &f28, 28) || la_font_load(&atlas, &f44, 44)) {
        fprintf(stderr, "atlas has no glyphs\n");
        return 1;
    }
    build_palette(&atlas);
    if (wg_start(&cfg, &wg) != 0)
        return 1;
    mh = (int)((int64_t)CW * wg.world->height / wg.world->width);
    fb.w = CW;
    fb.h = CH;
    fb.px = (uint8_t *)malloc((size_t)CW * CH * 4);
    map = (uint8_t *)malloc((size_t)mw * mh * 3);
    prev = (uint8_t *)calloc((size_t)mw * mh, 3);
    tilebuf = (uint8_t *)malloc((size_t)wg.world->width * wg.world->height * 3);
    devnull = fopen("/dev/null", "w");
    if (!fb.px || !map || !prev || !tilebuf || !devnull)
        return 1;
    render_map(wg.world, wg.main_world_surface, wg.main_rock_layer, prev, mw, mh, tilebuf);
    ff = la_ffmpeg_open(cfg.out, CW, CH, 1, 60);
    if (!ff) {
        fprintf(stderr, "ffmpeg pipe failed\n");
        return 1;
    }
    printf("worldgen_timelapse seed=%d world=%dx%d map=%dx%d match=%d\n", (int)cfg.seed,
           (int)wg.world->width, (int)wg.world->height, mw, mh, cfg.match);
    for (pass = 0; pass < NPASS; pass++) {
        const tr_worldgen_pass_info_t *pi = tr_worldgen_pass_info(pass);
        hud_t h;
        double t0 = now_s();
        int hold, k, fade = 4;
        rc = tr_worldgen_run_range(&wg, pass, pass + 1);
        h.pass_s = now_s() - t0;
        cum += h.pass_s;
        if (rc != TR_WG_OK) {
            fprintf(stderr, "FAIL pass %d (%s) rc=%d\n", pass, pi ? pi->name : "?", rc);
            pclose(ff);
            return 1;
        }
        h.pass = pass;
        h.name = pi ? pi->name : "?";
        h.cum_s = cum;
        h.match = -1;
        if (cfg.match) {
            char bp[4200];
            double m0 = now_s();
            snprintf(bp, sizeof(bp), "%s/b%03d", cfg.boundary_root, pass + 1);
            h.match = tr_worldgen_match_boundary(&wg, bp, devnull) == TR_WG_OK ? 1 : 0;
            match_s += now_s() - m0;
            checked++;
            matched += h.match;
        }
        h.matched_n = matched;
        h.checked_n = checked;
        render_map(wg.world, wg.main_world_surface, wg.main_rock_layer, map, mw, mh, tilebuf);
        /* segment colour: hue walk so the bar reads as a timeline */
        {
            float hue = (float)pass / NPASS * 5.5f;
            int sector = (int)hue;
            float fr = hue - (float)sector;
            int up = (int)(90 + 150 * fr), dn = (int)(240 - 150 * fr);
            switch (sector % 6) {
            case 0: set_rgb(seg[pass], 240, up, 90); break;
            case 1: set_rgb(seg[pass], dn, 240, 90); break;
            case 2: set_rgb(seg[pass], 90, 240, up); break;
            case 3: set_rgb(seg[pass], 90, dn, 240); break;
            case 4: set_rgb(seg[pass], up, 90, 240); break;
            default: set_rgb(seg[pass], 240, 90, dn); break;
            }
        }
        hold = cfg.fpp + (key_pass(h.name) ? 8 : 0);
        if (pass == NPASS - 1)
            hold = cfg.final_hold;
        for (k = 0; k < hold; k++) {
            draw_frame(&fb, map, prev, k + 1, fade, mw, mh, &h, &f16, &f28, &f44,
                       (const uint8_t(*)[3])seg, cfg.seed);
            if (fwrite(fb.px, 1, (size_t)CW * CH * 4, ff) != (size_t)CW * CH * 4) {
                fprintf(stderr, "ffmpeg write failed\n");
                return 1;
            }
            frames++;
            if (cfg.png_dir[0] && k == hold - 1) {
                char cmd[8600];
                FILE *pf;
                snprintf(cmd, sizeof(cmd),
                         "/usr/bin/ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -i - "
                         "-frames:v 1 '%s/wg_pass%d.png'",
                         CW, CH, cfg.png_dir, pass);
                pf = popen(cmd, "w");
                if (pf) {
                    fwrite(fb.px, 1, (size_t)CW * CH * 4, pf);
                    pclose(pf);
                }
            }
        }
        memcpy(prev, map, (size_t)mw * mh * 3);
        printf("pass %3d %-40s %7.1f ms cum %6.2f s%s\n", pass, h.name, h.pass_s * 1000.0, cum,
               h.match < 0 ? "" : (h.match ? "  oracle=PASS" : "  oracle=FAIL"));
        fflush(stdout);
    }
    rc = pclose(ff);
    printf("done worldgen_c_s=%.2f match_s=%.2f total_s=%.2f frames=%ld seconds=%.2f matched=%d/%d "
           "ffmpeg_rc=%d out=%s\n",
           cum, match_s, now_s() - t_all, frames, (double)frames / 60.0, matched, checked, rc, cfg.out);
    return rc == 0 ? 0 : 1;
}
