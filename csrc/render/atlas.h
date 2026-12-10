/*
 * luminite_atlas.h: header-only sprite atlas + software blitter shared by the
 * launch renderers (worldgen_timelapse.c, terraria_render.c).
 *
 * The atlas is written by scripts/pack_sprite_atlas.py from the restored
 * Terraria PNGs (gitignored, never committed): b"LATL", u32 version, u32
 * count, count x {char name[48]; u16 w; u16 h; u8 avg[4]; u64 off}, then
 * RGBA8 pixels. It is mmapped read-only, so many renderer processes share one
 * page-cache copy. Presentation only: nothing here feeds back into the tick.
 */
#ifndef LUMINITE_ATLAS_H
#define LUMINITE_ATLAS_H

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    int w, h;
    uint8_t avg[4];
    const uint8_t *px; /* RGBA8, w*h*4 */
} la_sprite_t;

typedef struct {
    const uint8_t *map;
    size_t map_len;
    uint32_t count;
    const uint8_t *entries;
    const uint8_t *blob;
    uint32_t hcap;
    int32_t *htab;
} la_atlas_t;

#define LA_ENTRY 64

static inline uint32_t la_hash(const char *s)
{
    uint32_t h = 2166136261u;
    while (*s)
        h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}

static inline int la_open(la_atlas_t *a, const char *path)
{
    struct stat st;
    uint32_t i;
    int fd = open(path, O_RDONLY);
    memset(a, 0, sizeof(*a));
    if (fd < 0 || fstat(fd, &st) != 0) {
        fprintf(stderr, "atlas: cannot open %s (run scripts/pack_sprite_atlas.py)\n", path);
        return -1;
    }
    a->map_len = (size_t)st.st_size;
    a->map = (const uint8_t *)mmap(NULL, a->map_len, PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (a->map == MAP_FAILED || a->map_len < 12 || memcmp(a->map, "LATL", 4) != 0) {
        fprintf(stderr, "atlas: bad file %s\n", path);
        return -1;
    }
    memcpy(&a->count, a->map + 8, 4);
    a->entries = a->map + 12;
    a->blob = a->entries + (size_t)a->count * LA_ENTRY;
    a->hcap = 1;
    while (a->hcap < a->count * 2u)
        a->hcap <<= 1;
    a->htab = (int32_t *)malloc(sizeof(int32_t) * a->hcap);
    if (!a->htab)
        return -1;
    for (i = 0; i < a->hcap; i++)
        a->htab[i] = -1;
    for (i = 0; i < a->count; i++) {
        char name[49];
        uint32_t h;
        memcpy(name, a->entries + (size_t)i * LA_ENTRY, 48);
        name[48] = 0;
        h = la_hash(name) & (a->hcap - 1);
        while (a->htab[h] >= 0)
            h = (h + 1) & (a->hcap - 1);
        a->htab[h] = (int32_t)i;
    }
    return 0;
}

/* Lookup by name; returns 0 and fills *s, or -1 when absent. */
static inline int la_get(const la_atlas_t *a, const char *name, la_sprite_t *s)
{
    uint32_t h;
    if (!a->htab)
        return -1;
    h = la_hash(name) & (a->hcap - 1);
    while (a->htab[h] >= 0) {
        const uint8_t *e = a->entries + (size_t)a->htab[h] * LA_ENTRY;
        if (strncmp((const char *)e, name, 48) == 0) {
            uint16_t w, hh;
            uint64_t off;
            memcpy(&w, e + 48, 2);
            memcpy(&hh, e + 50, 2);
            memcpy(s->avg, e + 52, 4);
            memcpy(&off, e + 56, 8);
            s->w = w;
            s->h = hh;
            s->px = a->blob + off;
            return 0;
        }
        h = (h + 1) & (a->hcap - 1);
    }
    return -1;
}

/* ---- framebuffer ------------------------------------------------------- */

typedef struct {
    int w, h;
    uint8_t *px; /* RGBA8 */
} la_fb_t;

static inline void la_blend(uint8_t *d, int r, int g, int b, int a)
{
    if (a <= 0)
        return;
    if (a >= 255) {
        d[0] = (uint8_t)r;
        d[1] = (uint8_t)g;
        d[2] = (uint8_t)b;
        d[3] = 255;
        return;
    }
    d[0] = (uint8_t)((d[0] * (255 - a) + r * a) / 255);
    d[1] = (uint8_t)((d[1] * (255 - a) + g * a) / 255);
    d[2] = (uint8_t)((d[2] * (255 - a) + b * a) / 255);
    d[3] = 255;
}

static inline void la_fill(la_fb_t *fb, int x0, int y0, int w, int h, int r, int g, int b, int a)
{
    int x, y;
    for (y = y0 < 0 ? 0 : y0; y < y0 + h && y < fb->h; y++)
        for (x = x0 < 0 ? 0 : x0; x < x0 + w && x < fb->w; x++)
            la_blend(fb->px + ((size_t)y * fb->w + x) * 4, r, g, b, a);
}

static inline void la_rect(la_fb_t *fb, int x0, int y0, int w, int h, int t, int r, int g, int b, int a)
{
    la_fill(fb, x0, y0, w, t, r, g, b, a);
    la_fill(fb, x0, y0 + h - t, w, t, r, g, b, a);
    la_fill(fb, x0, y0 + t, t, h - 2 * t, r, g, b, a);
    la_fill(fb, x0 + w - t, y0 + t, t, h - 2 * t, r, g, b, a);
}

/* Axis-aligned blit of sprite rect (sx, sy, sw, sh) to (dx, dy), optional
 * flip bitmask (1 = horizontal, 2 = vertical), per-channel tint (255 = unchanged)
 * and global alpha. */
static inline void la_blit(la_fb_t *fb, const la_sprite_t *s, int sx, int sy, int sw, int sh, int dx, int dy,
                    int flip, int tr, int tg, int tb, int alpha)
{
    int x, y;
    int fh = (flip & 1) != 0, fv = (flip & 2) != 0;
    if (!s || !s->px)
        return;
    if (sx < 0) { sw += sx; dx -= sx; sx = 0; }
    if (sy < 0) { sh += sy; dy -= sy; sy = 0; }
    if (sx + sw > s->w) sw = s->w - sx;
    if (sy + sh > s->h) sh = s->h - sy;
    for (y = 0; y < sh; y++) {
        int fy = dy + y;
        const uint8_t *row;
        if (fy < 0 || fy >= fb->h)
            continue;
        row = s->px + ((size_t)(sy + (fv ? sh - 1 - y : y)) * s->w + sx) * 4;
        for (x = 0; x < sw; x++) {
            int fx = dx + x;
            const uint8_t *p;
            int a;
            if (fx < 0 || fx >= fb->w)
                continue;
            p = row + (size_t)(fh ? sw - 1 - x : x) * 4;
            a = p[3] * alpha / 255;
            if (a)
                la_blend(fb->px + ((size_t)fy * fb->w + fx) * 4, p[0] * tr / 255, p[1] * tg / 255,
                         p[2] * tb / 255, a);
        }
    }
}

/* Rotated, scaled blit matching XNA SpriteBatch.Draw semantics: the sprite
 * rect's origin (ox, oy) in post-flip local coordinates lands on (cx, cy) in
 * the framebuffer; rot in radians (clockwise on screen); flip bitmask:
 * 1 = FlipHorizontally, 2 = FlipVertically. */
static inline void la_blit_rot(la_fb_t *fb, const la_sprite_t *s, int sx, int sy, int sw, int sh, float cx,
                        float cy, float ox, float oy, float rot, float scale, int flip, int tr, int tg,
                        int tb, int alpha)
{
    float c = cosf(rot), sn = sinf(rot);
    float corners[4][2] = {{0, 0}, {(float)sw, 0}, {0, (float)sh}, {(float)sw, (float)sh}};
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    int fh = (flip & 1) != 0, fv = (flip & 2) != 0;
    int i, x, y;
    if (!s || !s->px || scale <= 0.0f || sw <= 0 || sh <= 0)
        return;
    if (fabsf(rot) < 1e-4f && fabsf(scale - 1.0f) < 1e-4f) {
        la_blit(fb, s, sx, sy, sw, sh, (int)floorf(cx - ox + 0.5f),
                (int)floorf(cy - oy + 0.5f), flip, tr, tg, tb, alpha);
        return;
    }
    for (i = 0; i < 4; i++) {
        float lx = (corners[i][0] - ox) * scale, ly = (corners[i][1] - oy) * scale;
        float wx = cx + lx * c - ly * sn, wy = cy + lx * sn + ly * c;
        if (wx < minx) minx = wx;
        if (wx > maxx) maxx = wx;
        if (wy < miny) miny = wy;
        if (wy > maxy) maxy = wy;
    }
    for (y = (int)floorf(miny); y <= (int)ceilf(maxy); y++) {
        if (y < 0 || y >= fb->h)
            continue;
        for (x = (int)floorf(minx); x <= (int)ceilf(maxx); x++) {
            float px, py, lx, ly;
            int ix, iy, a;
            const uint8_t *p;
            if (x < 0 || x >= fb->w)
                continue;
            px = (float)x + 0.5f - cx;
            py = (float)y + 0.5f - cy;
            lx = (px * c + py * sn) / scale + ox;
            ly = (-px * sn + py * c) / scale + oy;
            ix = (int)floorf(lx);
            iy = (int)floorf(ly);
            if (ix < 0 || iy < 0 || ix >= sw || iy >= sh)
                continue;
            if (fh)
                ix = sw - 1 - ix;
            if (fv)
                iy = sh - 1 - iy;
            p = s->px + ((size_t)(sy + iy) * s->w + (sx + ix)) * 4;
            a = p[3] * alpha / 255;
            if (a)
                la_blend(fb->px + ((size_t)y * fb->w + x) * 4, p[0] * tr / 255, p[1] * tg / 255,
                         p[2] * tb / 255, a);
        }
    }
}

/* ---- text (DejaVu Sans Bold glyphs packed as glyph<px>_<code>) ---------- */

typedef struct {
    la_sprite_t g[95];
    int ok;
} la_font_t;

static inline int la_font_load(const la_atlas_t *a, la_font_t *f, int px)
{
    int c;
    char name[32];
    memset(f, 0, sizeof(*f));
    for (c = 32; c < 127; c++) {
        snprintf(name, sizeof(name), "glyph%d_%d", px, c);
        if (la_get(a, name, &f->g[c - 32]) != 0)
            return -1;
    }
    f->ok = 1;
    return 0;
}

static inline int la_text_w(const la_font_t *f, const char *s)
{
    int w = 0;
    for (; *s; s++)
        if (*s >= 32 && *s < 127)
            w += f->g[*s - 32].w;
    return w;
}

static inline int la_text(la_fb_t *fb, const la_font_t *f, int x, int y, const char *s, int r, int g, int b,
                   int a)
{
    if (!f->ok)
        return x;
    for (; *s; s++) {
        const la_sprite_t *gl;
        if (*s < 32 || *s >= 127)
            continue;
        gl = &f->g[*s - 32];
        la_blit(fb, gl, 0, 0, gl->w, gl->h, x, y, 0, r, g, b, a);
        x += gl->w;
    }
    return x;
}

/* Text with a 1px dark outline (readable over any frame). */
static inline int la_text_o(la_fb_t *fb, const la_font_t *f, int x, int y, const char *s, int r, int g, int b,
                     int a)
{
    int dx, dy;
    for (dy = -1; dy <= 1; dy++)
        for (dx = -1; dx <= 1; dx++)
            if (dx || dy)
                la_text(fb, f, x + dx, y + dy, s, 0, 0, 0, a * 3 / 4);
    return la_text(fb, f, x, y, s, r, g, b, a);
}

/* ---- ffmpeg pipe -------------------------------------------------------- */

/* Raw RGBA frames in, H.264 yuv420p out; scale > 1 upsamples nearest-neighbour. */
static inline FILE *la_ffmpeg_open(const char *out, int w, int h, int scale, int fps)
{
    char cmd[8400];
    if (scale > 1)
        snprintf(cmd, sizeof(cmd),
                 "/usr/bin/ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -r %d -i - "
                 "-vf scale=%d:%d:flags=neighbor -c:v libx264 -preset medium -crf 16 "
                 "-pix_fmt yuv420p -movflags +faststart '%s'",
                 w, h, fps, w * scale, h * scale, out);
    else
        snprintf(cmd, sizeof(cmd),
                 "/usr/bin/ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -r %d -i - "
                 "-c:v libx264 -preset medium -crf 16 -pix_fmt yuv420p -movflags +faststart '%s'",
                 w, h, fps, out);
    return popen(cmd, "w");
}

#endif
