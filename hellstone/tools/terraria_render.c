/*
 * terraria_render: real-sprite, real-lighting 60 fps video renderer for the
 * hellstone tick (Terraria 1.4.4.9 port). Every frame is the live C sim after
 * one tick; nothing drawn here feeds back into the simulation.
 *
 *   terraria_render --mode golden --run RUN_DIR            (verify/golden run)
 *   terraria_render --mode golden --scenario CK --tape F.tape [--tape-dir D]
 *   terraria_render --mode trace --trace TRACE             (policy action trace)
 *     common: --atlas F --out F.mp4 --sfx-out F.tsv --width 960 --height 540
 *             --xray 0|1 --label TEXT --ticks N --png-ticks a,b,c
 *             --png-prefix /tmp/luminite_renders/render_f --start-tick N
 *
 * Golden mode replays an oracle tape with tick_tape's full-mode setup and
 * order (client frame before the tape line, ApplyAction, after-action mouse,
 * DoUpdateInWorld) and, when the tape dir has tape.json records, checks every
 * tick's Main.rand draw count and state against the oracle: the HUD and the
 * exit code carry that verdict. Trace mode steps tr_prog_step (env_mode 1)
 * or tr_boss_step (env_mode 2, when built with boss_env) on the trace's
 * actions and renders every tick, frame_skip included.
 *
 * Trace format (text, '#' comments):
 *   scenario = /abs/scenario      env_mode = 1|2      frame_skip = 4
 *   boss = eoc   hp_pct = 100     max_ticks = 3600    seed = 10001
 *   (or boss_type = 4, boss_hp_pct = 100, max_steps = N, client = 0|1)
 *   act a0 a1 a2 a3 a4 a5          (one line per policy step)
 * or JSON {"scenario": ..., "env_mode": ..., "frame_skip": ..., "actions":
 * [[a0..a5], ...]}, including puffer6-luminite eval_full_fidelity.py
 * --record-best-trace output ("boss_type": 50|4|222|113, "boss_hp_pct",
 * "seed", "max_steps", "client" from its eval_summary). An env_mode 2 trace
 * replays the libhellstone_env.so episode exactly (mt_env.c): the image
 * setup (tr_boss_setup_ex NO_SPAWN), main_rand seeded when seed != 0, the
 * episode setup spawning the boss, the trace's client mode (default 1), and
 * the run stops on the tick the env ends the episode (kill, death, despawn).
 *
 * The canvas is WxH RGBA (native 1 px = 1 world px, 16 px tiles), piped to
 * ffmpeg and upscaled nearest-neighbour to 1080p60. sfx-out lists
 * "tick<TAB>sound<TAB>volume<TAB>pan" cues derived from state diffs for
 * scripts/mix_terraria_sfx.py.
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "terraria/client_frame.h"
#include "terraria/light.h"
#include "terraria/prog_env.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_sim.h"
#include "terraria/world.h"
#include "terraria/world/ambient_wind.h"
#ifdef LUMINITE_HAVE_BOSS_ENV
#include "terraria/boss_env.h"
#endif

#include "luminite_atlas.h"

#define TR_ARENA_BYTES ((size_t)3 * 1024 * 1024 * 1024)
#define PI_F 3.14159265f

enum { MODE_GOLDEN = 0, MODE_TRACE = 1 };

typedef struct {
    int mode;
    char atlas[4096], out[4096], sfx_out[4096], label[512];
    char run[4096], scenario[4096], tape[4096], tape_dir[4096], trace[4096];
    char png_prefix[4096];
    int png_ticks[16], n_png;
    int w, h, xray, ticks, start_tick;
} rc_cfg_t;

/* ---- small helpers ----------------------------------------------------- */

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static char *read_file(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    char *b;
    long len;
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = (char *)malloc((size_t)len + 1);
    if (b && fread(b, 1, (size_t)len, f) != (size_t)len) {
        free(b);
        b = NULL;
    }
    fclose(f);
    if (b) {
        b[len] = 0;
        if (n)
            *n = (size_t)len;
    }
    return b;
}

/* First occurrence of "key" used as a key (followed by ':'); returns the
 * text after the colon. */
static const char *json_key(const char *j, const char *k)
{
    const char *p = j;
    while ((p = strstr(p, k)) != NULL) {
        const char *q = p + strlen(k);
        while (*q == ' ')
            q++;
        if (*q == ':')
            return q + 1;
        p = q;
    }
    return NULL;
}

static int json_str(const char *j, const char *key, char *out, size_t cap)
{
    char k[128];
    const char *p;
    size_t n = 0;
    snprintf(k, sizeof(k), "\"%s\"", key);
    p = json_key(j, k);
    if (!p)
        return -1;
    while (*p == ' ')
        p++;
    if (*p != '"')
        return -1;
    p++;
    while (*p && *p != '"' && n + 1 < cap)
        out[n++] = *p++;
    out[n] = 0;
    return 0;
}

static int json_num(const char *j, const char *key, long *v)
{
    char k[128];
    const char *p;
    snprintf(k, sizeof(k), "\"%s\"", key);
    p = json_key(j, k);
    if (!p)
        return -1;
    *v = strtol(p, NULL, 10);
    return 0;
}

static int lit_floor(int v, int fl) { return v < fl ? fl : v; }

/* ---- tape (golden) ------------------------------------------------------ */

typedef struct {
    int64_t draws;
    char state[17];
} rec_t;

static int parse_line(char *text, tr_tick_action_t *a)
{
    char *parts[7];
    int n = 0, i;
    char *p = text;
    memset(a, 0, sizeof(*a));
    while (n < 7) {
        parts[n++] = p;
        while (*p && *p != ',')
            p++;
        if (!*p)
            break;
        *p++ = 0;
    }
    if (n != 7)
        return -1;
    for (i = 0; i < 7; i++) {
        char *s = parts[i], *e;
        while (*s == ' ' || *s == '\t')
            s++;
        e = s + strlen(s);
        while (e > s && (e[-1] == ' ' || e[-1] == '\t'))
            *--e = 0;
        parts[i] = s;
    }
    a->tick = (int32_t)strtol(parts[0], NULL, 10);
    {
        char *tok = parts[1];
        int any_hot = 0;
        while (tok && *tok) {
            char *plus = strchr(tok, '+');
            if (plus)
                *plus = 0;
            while (*tok == ' ')
                tok++;
            if (!strcmp(tok, "left")) a->left = 1;
            else if (!strcmp(tok, "right")) a->right = 1;
            else if (!strcmp(tok, "up")) a->up = 1;
            else if (!strcmp(tok, "down")) a->down = 1;
            else if (!strcmp(tok, "jump")) a->jump = 1;
            else if (!strcmp(tok, "use")) a->use = 1;
            else if (!strcmp(tok, "interact")) a->interact = 1;
            else if (!strcmp(tok, "grapple")) a->grapple = 1;
            else if (!strcmp(tok, "quickheal")) a->quickheal = 1;
            else if (!strcmp(tok, "quickmana")) a->quickmana = 1;
            else if (!strcmp(tok, "quickbuff")) a->quickbuff = 1;
            else if (!strcmp(tok, "throw")) a->throw_key = 1;
            else if (!strcmp(tok, "mount")) a->mount = 1;
            else if (!strcmp(tok, "torch")) a->torch = 1;
            else if (!strncmp(tok, "hotbar", 6)) {
                int slot = !strcmp(tok, "hotbar10") ? 9 : tok[6] - '1';
                if (slot < 0 || slot > 9)
                    return -1;
                a->hotbar[slot] = 1;
                a->selected_item = slot;
                any_hot = 1;
            } else if (*tok) {
                fprintf(stderr, "unknown tape key '%s'\n", tok);
                return -1;
            }
            tok = plus ? plus + 1 : NULL;
        }
        if (!strncmp(parts[2], "npc", 3)) {
            a->aim_npc1 = (int32_t)strtol(parts[2] + 3, NULL, 10) + 1;
        } else {
            a->mouse_x = (int32_t)strtol(parts[2], NULL, 10);
            a->mouse_y = (int32_t)strtol(parts[3], NULL, 10);
        }
        a->mouse_left = (uint8_t)(atoi(parts[4]) != 0);
        a->mouse_right = (uint8_t)(atoi(parts[5]) != 0);
        if (!any_hot)
            a->selected_item = (int32_t)strtol(parts[6], NULL, 10);
    }
    return 0;
}

static tr_tick_action_t *load_tape(const char *path, int ticks)
{
    FILE *f = fopen(path, "r");
    char line[2048];
    tr_tick_action_t *by, *out, prev;
    uint8_t *seen;
    int i;
    if (!f) {
        fprintf(stderr, "tape not found: %s\n", path);
        return NULL;
    }
    by = (tr_tick_action_t *)calloc((size_t)ticks, sizeof(*by));
    out = (tr_tick_action_t *)calloc((size_t)ticks, sizeof(*out));
    seen = (uint8_t *)calloc((size_t)ticks, 1);
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        size_t n;
        tr_tick_action_t a;
        while (*p == ' ' || *p == '\t')
            p++;
        n = strlen(p);
        while (n && (p[n - 1] == '\n' || p[n - 1] == '\r'))
            p[--n] = 0;
        if (!n || p[0] == '#')
            continue;
        if (p[0] == '@') {
            fprintf(stderr, "tape directive '%s' is not supported by the renderer\n", p);
            fclose(f);
            return NULL;
        }
        if (parse_line(p, &a) != 0) {
            fprintf(stderr, "bad tape line '%s'\n", p);
            fclose(f);
            return NULL;
        }
        if (a.tick >= 0 && a.tick < ticks) {
            by[a.tick] = a;
            seen[a.tick] = 1;
        }
    }
    fclose(f);
    tr_tick_action_idle(&prev);
    for (i = 0; i < ticks; i++) {
        if (seen[i])
            prev = by[i];
        out[i] = prev;
        out[i].tick = i;
    }
    free(by);
    free(seen);
    return out;
}

static rec_t *load_records(const char *json, int ticks)
{
    rec_t *r = (rec_t *)calloc((size_t)ticks, sizeof(*r));
    const char *p = strstr(json, "\"records\"");
    int i = 0;
    if (!r || !p)
        return r;
    while (i < ticks && (p = strstr(p, "\"rand_draws\"")) != NULL) {
        const char *s;
        p = strchr(p, ':');
        r[i].draws = strtoll(p + 1, NULL, 10);
        s = strstr(p, "\"rand_state\"");
        if (!s)
            break;
        s = strchr(s, ':');
        s = strchr(s, '"');
        if (s)
            memcpy(r[i].state, s + 1, 16);
        r[i].state[16] = 0;
        p = s ? s : p + 1;
        i++;
    }
    return r;
}

/* Pin releaseUseItem = true in every player tree (LuminiteTickTape
 * PinTickIdentity, full mode; tick_tape.c's same loop). */
static int pin_release_use(tr_tick_checkpoint_t *ck)
{
    int32_t pi, fi;
    for (pi = 0; pi < ck->players.count; pi++) {
        tr_ck_value_t *obj;
        int pr = tr_tick_player_pool_patch_bool(ck, pi, "releaseUseItem", 1, NULL, NULL);
        if (pr < 0)
            return -1;
        if (pr > 0)
            continue;
        if (!(ck->players.shared && ck->players.shared[pi])) {
            if (tr_tick_player_pool_decode(ck, pi) != TR_CK_OK
                || tr_tick_player_pool_materialize(ck, pi) != TR_CK_OK)
                return -1;
        }
        obj = &ck->players.objects[pi];
        if (!obj || obj->kind != TR_CK_KIND_OBJECT)
            continue;
        for (fi = 0; fi < obj->n; fi++)
            if (obj->u.object.names[fi] && !strcmp(obj->u.object.names[fi], "releaseUseItem")
                && obj->u.object.fields[fi].kind == TR_CK_KIND_BOOL && !obj->u.object.fields[fi].b) {
                obj->u.object.fields[fi].b = 1;
                ck->player_tree_edited[pi] = 1;
            }
    }
    return 0;
}

/* ---- trace (policy) ----------------------------------------------------- */

typedef struct {
    char scenario[4096];
    char boss[64];
    int env_mode, frame_skip, hp_pct, max_ticks, max_steps, seed, n, boss_type, client;
    int32_t (*act)[6];
} trace_t;

static int load_trace(const char *path, trace_t *t)
{
    size_t len;
    char *buf = read_file(path, &len);
    int cap = 1024;
    memset(t, 0, sizeof(*t));
    t->env_mode = 1;
    t->frame_skip = 1;
    t->hp_pct = 100;
    t->boss_type = -1;
    t->client = 1;
    t->act = malloc(sizeof(*t->act) * (size_t)cap);
    if (!buf || !t->act) {
        fprintf(stderr, "cannot read trace %s\n", path);
        return -1;
    }
    if (buf[strspn(buf, " \t\r\n")] == '{') {
        long v;
        const char *p;
        json_str(buf, "scenario", t->scenario, sizeof(t->scenario));
        json_str(buf, "boss", t->boss, sizeof(t->boss));
        if (!json_num(buf, "env_mode", &v)) t->env_mode = (int)v;
        if (!json_num(buf, "frame_skip", &v)) t->frame_skip = (int)v;
        if (!json_num(buf, "boss_hp_pct", &v)) t->hp_pct = (int)v;
        if (!json_num(buf, "hp_pct", &v)) t->hp_pct = (int)v;
        if (!json_num(buf, "boss_type", &v)) t->boss_type = (int)v;
        if (!json_num(buf, "max_ticks", &v)) t->max_ticks = (int)v;
        if (!json_num(buf, "max_steps", &v)) t->max_steps = (int)v;
        if (!json_num(buf, "seed", &v)) t->seed = (int)v;
        if (!json_num(buf, "client", &v)) t->client = (int)v; /* eval_summary.client */
        p = json_key(buf, "\"actions\"");
        if (p)
            p += strspn(p, " \t\r\n");
        if (p && *p == '[') {
            p++;
            for (;;) {
                int k;
                char *e;
                /* Next row, or the end of the actions array (the eval JSON
                 * carries more 2-D arrays after it: info, obs). */
                p += strspn(p, " \t\r\n,");
                if (*p != '[')
                    break;
                p++;
                if (t->n == cap) {
                    cap *= 2;
                    t->act = realloc(t->act, sizeof(*t->act) * (size_t)cap);
                }
                for (k = 0; k < 6; k++) {
                    t->act[t->n][k] = (int32_t)strtol(p, &e, 10);
                    p = e;
                    p += strspn(p, " \t\r\n,");
                }
                if (*p != ']') {
                    fprintf(stderr, "trace %s: action row %d is not 6 integers\n", path, t->n);
                    free(buf);
                    return -1;
                }
                p++;
                t->n++;
            }
        }
    } else {
        char *save = NULL, *ln;
        for (ln = strtok_r(buf, "\n", &save); ln; ln = strtok_r(NULL, "\n", &save)) {
            char key[64], val[4096];
            while (*ln == ' ' || *ln == '\t')
                ln++;
            if (!*ln || *ln == '#')
                continue;
            if (!strncmp(ln, "act", 3)) {
                if (t->n == cap) {
                    cap *= 2;
                    t->act = realloc(t->act, sizeof(*t->act) * (size_t)cap);
                }
                if (sscanf(ln + 3, "%d %d %d %d %d %d", &t->act[t->n][0], &t->act[t->n][1],
                           &t->act[t->n][2], &t->act[t->n][3], &t->act[t->n][4],
                           &t->act[t->n][5]) == 6)
                    t->n++;
                continue;
            }
            if (sscanf(ln, "%63s = %4095s", key, val) != 2)
                continue;
            if (!strcmp(key, "scenario")) snprintf(t->scenario, sizeof(t->scenario), "%s", val);
            else if (!strcmp(key, "boss")) snprintf(t->boss, sizeof(t->boss), "%s", val);
            else if (!strcmp(key, "env_mode")) t->env_mode = atoi(val);
            else if (!strcmp(key, "frame_skip")) t->frame_skip = atoi(val);
            else if (!strcmp(key, "hp_pct") || !strcmp(key, "boss_hp_pct")) t->hp_pct = atoi(val);
            else if (!strcmp(key, "boss_type")) t->boss_type = atoi(val);
            else if (!strcmp(key, "max_ticks")) t->max_ticks = atoi(val);
            else if (!strcmp(key, "max_steps")) t->max_steps = atoi(val);
            else if (!strcmp(key, "seed")) t->seed = atoi(val);
            else if (!strcmp(key, "client")) t->client = atoi(val);
        }
    }
    free(buf);
    if (!t->scenario[0] || t->n == 0) {
        fprintf(stderr, "trace %s needs a scenario and at least one action\n", path);
        return -1;
    }
    if (t->frame_skip < 1)
        t->frame_skip = 1;
    /* mt_env passes max_steps * frame_skip as the boss / prog tick budget. */
    if (t->max_ticks <= 0 && t->max_steps > 0)
        t->max_ticks = t->max_steps * t->frame_skip;
    return 0;
}

/* ---- renderer state ----------------------------------------------------- */

typedef struct {
    float x, y, vy;
    int val, ttl, crit;
} popup_t;

enum { POPUP_N = 64 };

typedef struct {
    la_atlas_t atlas;
    la_font_t f8, f10, f16; /* f8 holds the 9 px glyphs */
    la_fb_t fb, xfb;
    float cam_x, cam_y;
    int cam_init;
    float walk_acc;
    /* previous-tick snapshots for animation, popups and sfx */
    int32_t npc_life[TR_TICK_SIM_NPC_CAP];
    uint8_t npc_active[TR_TICK_SIM_NPC_CAP];
    uint8_t npc_boss_seen[TR_TICK_SIM_NPC_CAP];
    uint8_t proj_active[TR_TICK_SIM_PROJECTILE_CAP];
    int32_t player_life, item_anim, inv_total;
    int32_t prev_ai0_boss[TR_TICK_SIM_NPC_CAP];
    int first;
    popup_t pop[POPUP_N];
    FILE *sfx;
    int sfx_n;
    long tiles_view;
} rr_t;

static const la_sprite_t *spr(rr_t *r, const char *fmt, int id)
{
    /* tiny per-name cache keyed by (fmt pointer, id) */
    enum { CN = 8192 };
    static const char *ck_fmt[CN];
    static int ck_id[CN];
    static la_sprite_t ck_s[CN];
    static uint8_t ck_ok[CN];
    uint32_t h = ((uint32_t)(uintptr_t)fmt * 2654435761u) ^ ((uint32_t)id * 40503u);
    uint32_t i, k;
    for (k = 0; k < 16; k++) {
        i = (h + k) & (CN - 1);
        if (ck_fmt[i] == fmt && ck_id[i] == id)
            return ck_ok[i] ? &ck_s[i] : NULL;
        if (!ck_fmt[i]) {
            char name[64];
            snprintf(name, sizeof(name), fmt, id);
            ck_fmt[i] = fmt;
            ck_id[i] = id;
            ck_ok[i] = (uint8_t)(la_get(&r->atlas, name, &ck_s[i]) == 0);
            return ck_ok[i] ? &ck_s[i] : NULL;
        }
    }
    {
        static la_sprite_t tmp;
        char name[64];
        snprintf(name, sizeof(name), fmt, id);
        return la_get(&r->atlas, name, &tmp) == 0 ? &tmp : NULL;
    }
}

static void light_at(const tr_tick_sim_t *sim, float wx, float wy, int *lr, int *lg, int *lb)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t tx = (int32_t)(wx / 16.0f), ty = (int32_t)(wy / 16.0f);
    uint8_t r = 0, g = 0, b = 0;
    if (tx >= 0 && ty >= 0 && tx < w->width && ty < w->height)
        tr_light_get_color_rgb(sim, tx, ty, &r, &g, &b);
    *lr = r;
    *lg = g;
    *lb = b;
}

static void sfx(rr_t *r, int tick, const char *name, float vol, float wx)
{
    float pan;
    if (!r->sfx)
        return;
    pan = (wx - (r->cam_x + (float)r->fb.w / 2.0f)) / ((float)r->fb.w / 2.0f);
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    fprintf(r->sfx, "%d\t%s\t%.2f\t%.2f\n", tick, name, (double)vol, (double)pan);
    r->sfx_n++;
}

/* ---- world layers ------------------------------------------------------- */

static int clamp_u8(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

static int lerp_i(int a, int b, float t)
{
    return a + (int)((float)(b - a) * t);
}

static uint32_t sky_hash(uint32_t x, uint32_t y)
{
    uint32_t h = x * 374761393u + y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* Horizontally tiled, uniformly scaled background layer clipped above clip_y. */
static void draw_bg_layer(la_fb_t *fb, const la_sprite_t *s, int top_y, int scroll_x, float scale,
                          int clip_y, int tr, int tg, int tb, int extend_bottom)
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

static void draw_sky(rr_t *r, const tr_tick_sim_t *sim)
{
    la_fb_t *fb = &r->fb;
    const la_sprite_t *bg0 = spr(r, "Background_%d", 0);
    double surf_px = sim->world.world_surface * 16.0;
    double grass_y = (sim->world.spawn_tile_y > 20 ? (double)sim->world.spawn_tile_y
                                                   : sim->world.world_surface * 0.62) * 16.0;
    int surf_clip = (int)floor(surf_px - (double)r->cam_y);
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

    /* Base vertical sky palette: bright Terraria azure day, warm dawn/dusk, deep indigo night */
    top_r = lerp_i(56, 10, night);
    top_g = lerp_i(118, 15, night);
    top_b = lerp_i(242, 40, night);
    mid_r = lerp_i(108, 16, night);
    mid_g = lerp_i(176, 25, night);
    mid_b = lerp_i(252, 58, night);
    bot_r = lerp_i(178, 28, night);
    bot_g = lerp_i(228, 42, night);
    bot_b = lerp_i(255, 84, night);

    if (dawn > 0.0f) {
        top_r = lerp_i(top_r, 64, dawn * 0.7f);
        top_g = lerp_i(top_g, 82, dawn * 0.7f);
        top_b = lerp_i(top_b, 178, dawn * 0.7f);
        mid_r = lerp_i(mid_r, 198, dawn * 0.75f);
        mid_g = lerp_i(mid_g, 146, dawn * 0.75f);
        mid_b = lerp_i(mid_b, 182, dawn * 0.75f);
        bot_r = lerp_i(bot_r, 250, dawn * 0.85f);
        bot_g = lerp_i(bot_g, 186, dawn * 0.85f);
        bot_b = lerp_i(bot_b, 128, dawn * 0.85f);
    }
    if (dusk > 0.0f) {
        top_r = lerp_i(top_r, 44, dusk * 0.8f);
        top_g = lerp_i(top_g, 48, dusk * 0.8f);
        top_b = lerp_i(top_b, 128, dusk * 0.8f);
        mid_r = lerp_i(mid_r, 172, dusk * 0.8f);
        mid_g = lerp_i(mid_g, 96, dusk * 0.8f);
        mid_b = lerp_i(mid_b, 146, dusk * 0.8f);
        bot_r = lerp_i(bot_r, 244, dusk * 0.9f);
        bot_g = lerp_i(bot_g, 134, dusk * 0.9f);
        bot_b = lerp_i(bot_b, 92, dusk * 0.9f);
    }

    for (y = 0; y < fb->h; y++) {
        double wy = (double)r->cam_y + (double)y;
        int cr, cg, cb;
        if (wy < surf_px) {
            float f = (float)y / (float)(fb->h > 1 ? fb->h - 1 : 1);
            if (f < 0.5f) {
                float u = f * 2.0f;
                cr = lerp_i(top_r, mid_r, u);
                cg = lerp_i(top_g, mid_g, u);
                cb = lerp_i(top_b, mid_b, u);
            } else {
                float u = (f - 0.5f) * 2.0f;
                cr = lerp_i(mid_r, bot_r, u);
                cg = lerp_i(mid_g, bot_g, u);
                cb = lerp_i(mid_b, bot_b, u);
            }
            /* Blend Terraria's Background_0 vertical sky strip during clear daytime */
            if (bg0 && bg0->px && night < 0.4f) {
                int sy0 = (int)(f * (float)(bg0->h - 1));
                const uint8_t *sp = bg0->px + ((size_t)sy0 * (size_t)bg0->w + (size_t)(bg0->w / 2)) * 4u;
                float bw = 0.25f * (1.0f - night) * (1.0f - dawn * 0.6f) * (1.0f - dusk * 0.6f);
                cr = lerp_i(cr, sp[0], bw);
                cg = lerp_i(cg, sp[1], bw);
                cb = lerp_i(cb, sp[2], bw);
            }
            cr = clamp_u8(cr);
            cg = clamp_u8(cg);
            cb = clamp_u8(cb);
        } else {
            cr = 14;
            cg = 10;
            cb = 9;
        }
        for (x = 0; x < fb->w; x++) {
            uint8_t *p = fb->px + ((size_t)y * (size_t)fb->w + (size_t)x) * 4u;
            p[0] = (uint8_t)cr;
            p[1] = (uint8_t)cg;
            p[2] = (uint8_t)cb;
            p[3] = 255;
        }
    }

    /* Subtle starry night sky (deterministic sky-grid stars, zero global flicker) */
    if (night > 0.2f && surf_clip > 0) {
        int cell_sz = 26;
        int max_y = surf_clip < fb->h ? surf_clip : fb->h;
        int par_x = (int)(r->cam_x * 0.04f);
        int par_y = (int)(r->cam_y * 0.02f);
        int gx0 = par_x / cell_sz - 1, gx1 = (par_x + fb->w) / cell_sz + 1;
        int gy0 = par_y / cell_sz - 1, gy1 = (par_y + max_y) / cell_sz + 1;
        int gx, gy;
        for (gy = gy0; gy <= gy1; gy++) {
            for (gx = gx0; gx <= gx1; gx++) {
                uint32_t h = sky_hash((uint32_t)(gx + 4096), (uint32_t)(gy + 4096));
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
                if ((h & 31u) == 0u) {
                    /* Slightly brighter 4-neighbor cross star */
                    int ha = sa / 3;
                    la_blend(fb->px + ((size_t)sy * (size_t)fb->w + (size_t)(sx - 1)) * 4u, sr, sg, sb, ha);
                    la_blend(fb->px + ((size_t)sy * (size_t)fb->w + (size_t)(sx + 1)) * 4u, sr, sg, sb, ha);
                    la_blend(fb->px + ((size_t)(sy - 1) * (size_t)fb->w + (size_t)sx) * 4u, sr, sg, sb, ha);
                    la_blend(fb->px + ((size_t)(sy + 1) * (size_t)fb->w + (size_t)sx) * 4u, sr, sg, sb, ha);
                }
            }
        }
    }

    /* Sun / Moon on the Main.time arc */
    if (surf_clip > 0) {
        double len = sim->world.day_time ? 54000.0 : 32400.0;
        double f = sim->world.time / len;
        float sx = (float)(f * (fb->w + 120)) - 60.0f;
        float sy = (float)(fb->h * 0.44 - sin(f * 3.14159265) * fb->h * 0.35);
        if (sy < (float)surf_clip + 40.0f) {
            if (sim->world.day_time) {
                const la_sprite_t *s = spr(r, "Sun", 0);
                if (s)
                    la_blit_rot(fb, s, 0, 0, s->w, s->h, sx, sy, s->w / 2.0f, s->h / 2.0f, 0, 0.72f, 0,
                                255, 255, 245, 255);
            } else {
                const la_sprite_t *s = spr(r, "Moon_%d", 0);
                if (s) {
                    int ph = sim->world.moon_phase & 7;
                    la_blit_rot(fb, s, 0, ph * 50, 50, 50, sx, sy, 25, 25, 0, 1.0f, 0, 240, 245, 255,
                                255);
                }
            }
        }
    }

    /* Parallax mountain & forest background layers anchored cleanly to the surface line */
    if (surf_clip > 0) {
        float h0 = (float)fb->h * 0.56f;
        float horizon_y = (float)(grass_y - (double)r->cam_y);
        float bg_scale_h = (float)fb->h / 540.0f;
        /* Far mountains (Background_7): peaks rise above mid forest line */
        const la_sprite_t *mtn = spr(r, "Background_%d", 7);
        if (mtn) {
            float msc = 0.78f * (bg_scale_h < 0.75f ? 0.75f : bg_scale_h);
            int mtop = (int)(h0 + (horizon_y - h0) * 0.24f - 210.0f * msc);
            int mr = lerp_i(175, 42, night);
            int mg = lerp_i(205, 56, night);
            int mb = lerp_i(235, 92, night);
            if (dawn > 0.0f) {
                mr = lerp_i(mr, 220, dawn * 0.5f);
                mg = lerp_i(mg, 165, dawn * 0.5f);
                mb = lerp_i(mb, 165, dawn * 0.5f);
            }
            if (dusk > 0.0f) {
                mr = lerp_i(mr, 195, dusk * 0.6f);
                mg = lerp_i(mg, 118, dusk * 0.6f);
                mb = lerp_i(mb, 138, dusk * 0.6f);
            }
            draw_bg_layer(fb, mtn, mtop, (int)(r->cam_x * 0.14f), msc, surf_clip, mr, mg, mb, 1);
        }
        /* Mid forest tree line (Background_55): canopy sits along the grass horizon */
        const la_sprite_t *forest = spr(r, "Background_%d", 55);
        if (forest) {
            float fsc = 0.64f * (bg_scale_h < 0.72f ? 0.72f : bg_scale_h);
            int ftop = (int)(h0 + (horizon_y - h0) * 0.42f - 332.0f * fsc);
            int fr = lerp_i(212, 34, night);
            int fg = lerp_i(230, 46, night);
            int fb_c = lerp_i(220, 70, night);
            if (dawn > 0.0f) {
                fr = lerp_i(fr, 232, dawn * 0.45f);
                fg = lerp_i(fg, 184, dawn * 0.45f);
                fb_c = lerp_i(fb_c, 152, dawn * 0.45f);
            }
            if (dusk > 0.0f) {
                fr = lerp_i(fr, 206, dusk * 0.55f);
                fg = lerp_i(fg, 128, dusk * 0.55f);
                fb_c = lerp_i(fb_c, 120, dusk * 0.55f);
            }
            draw_bg_layer(fb, forest, ftop, (int)(r->cam_x * 0.30f), fsc, surf_clip, fr, fg, fb_c, 1);
        }
    }
}

static int slope_keep(int slope, int px, int py)
{
    switch (slope) {
    case 1: return py >= px;      /* solid lower-left */
    case 2: return py >= 15 - px; /* solid lower-right */
    case 3: return py <= 15 - px; /* solid upper-left */
    case 4: return py <= px;      /* solid upper-right */
    default: return 1;
    }
}

static void blit_tile(la_fb_t *fb, const la_sprite_t *s, int fx, int fy, int dx, int dy, int half,
                      int slope, int lr, int lg, int lb)
{
    int x, y;
    if (!s)
        return;
    for (y = 0; y < 16; y++) {
        int sy = fy + y, oy = dy + y;
        if (half) {
            if (y < 8)
                continue;
            sy = fy + y - 8;
        }
        if (oy < 0 || oy >= fb->h || sy < 0 || sy >= s->h)
            continue;
        for (x = 0; x < 16; x++) {
            int sx = fx + x, ox = dx + x;
            const uint8_t *p;
            if (ox < 0 || ox >= fb->w || sx < 0 || sx >= s->w)
                continue;
            if (slope && !slope_keep(slope, x, y))
                continue;
            p = s->px + ((size_t)sy * s->w + sx) * 4;
            if (p[3])
                la_blend(fb->px + ((size_t)oy * fb->w + ox) * 4, p[0] * lr / 255, p[1] * lg / 255,
                         p[2] * lb / 255, p[3]);
        }
    }
}

static void draw_world(rr_t *r, const tr_tick_sim_t *sim)
{
    const tr_world_t *w = &sim->ck->world;
    la_fb_t *fb = &r->fb;
    int32_t tx0 = (int32_t)floorf(r->cam_x / 16.0f) - 2, ty0 = (int32_t)floorf(r->cam_y / 16.0f) - 2;
    int32_t tx1 = tx0 + fb->w / 16 + 5, ty1 = ty0 + fb->h / 16 + 5;
    int32_t tx, ty, pass;
    long ntiles = 0;
    double surf = sim->world.world_surface;
    /* underground backdrop tinted by light */
    for (tx = tx0; tx <= tx1; tx++)
        for (ty = ty0; ty <= ty1; ty++) {
            uint8_t lr, lg, lb;
            if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height || ty < (int32_t)surf)
                continue;
            tr_light_get_color_rgb(sim, tx, ty, &lr, &lg, &lb);
            la_fill(fb, (int)(tx * 16 - r->cam_x), (int)(ty * 16 - r->cam_y), 16, 16, 74 * lr / 255,
                    54 * lg / 255, 40 * lb / 255, 255);
        }
    /* walls */
    for (tx = tx0; tx <= tx1; tx++)
        for (ty = ty0; ty <= ty1; ty++) {
            size_t id;
            uint16_t wt;
            uint8_t lr, lg, lb;
            const la_sprite_t *s;
            uint32_t bits;
            int fx, fy;
            if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
                continue;
            id = tr_tile_id(w, tx, ty);
            wt = w->wall_type[id];
            if (!wt || (w->visibility && (w->visibility[id] & TR_VIS_WALL_INVISIBLE)))
                continue;
            s = spr(r, "Wall_%d", wt);
            if (!s)
                continue;
            bits = w->state[id].bits;
            fx = (int)((bits >> 17) & 15u) * 36;
            fy = (int)((bits >> 21) & 7u) * 36 + (int)((bits >> 15) & 3u) * 180;
            if (fx == 0 && fy == 0)
                fx = 324 / 9 * 1, fy = 36; /* unframed: a plain interior piece */
            tr_light_get_color_rgb(sim, tx, ty, &lr, &lg, &lb);
            la_blit(fb, s, fx, fy, 32, 32, (int)(tx * 16 - 8 - r->cam_x), (int)(ty * 16 - 8 - r->cam_y),
                    0, lr, lg, lb, 255);
        }
    /* tiles: pass 0 non-solid decor (trees etc.), pass 1 the rest */
    for (pass = 0; pass < 2; pass++)
        for (tx = tx0; tx <= tx1; tx++)
            for (ty = ty0; ty <= ty1; ty++) {
                size_t id;
                uint16_t t;
                uint32_t bits;
                uint8_t lr, lg, lb;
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
                is_tree = t == 5 || t == 323 || t == 72;
                if ((pass == 0) != (is_tree || (t < 699 && !sim->world.tile_solid[t])))
                    continue;
                if (pass == 1)
                    ntiles++;
                s = spr(r, "Tiles_%d", t);
                fx = w->state[id].frame_x;
                fy = w->state[id].frame_y;
                if (t < 699 && sim->world.tile_frame[t] > 0) {
                    if (t == 17 || t == 77 || t == 133)
                        fy += 38 * sim->world.tile_frame[t];
                    else if (t == 215 || t == 31 || t == 12)
                        fy += 36 * sim->world.tile_frame[t];
                }
                dx = (int)floorf((float)tx * 16.0f - r->cam_x);
                dy = (int)floorf((float)ty * 16.0f - r->cam_y);
                tr_light_get_color_rgb(sim, tx, ty, &lr, &lg, &lb);
                if (w->visibility && (w->visibility[id] & TR_VIS_TILE_FULLBRIGHT))
                    lr = lg = lb = 255;
                if (t == 4 || t == 215 || t == 17 || t == 77) { /* torches, fires glow */
                    lr = (uint8_t)lit_floor(lr, 235);
                    lg = (uint8_t)lit_floor(lg, 220);
                    lb = (uint8_t)lit_floor(lb, 200);
                }
                blit_tile(&r->fb, s, fx, fy, dx, dy, (int)((bits >> 24) & 1u), (int)((bits >> 25) & 7u),
                          lr, lg, lb);
                /* forest tree tops and branches (Tiles_5 frames at y >= 198) */
                if (t == 5 && fy >= 198) {
                    int style = (fy - 198) / 22;
                    const la_sprite_t *tp;
                    if (fx == 22) {
                        tp = spr(r, "Tree_Tops_%d", 0);
                        if (tp)
                            la_blit(fb, tp, (style % 3) * 82, 0, 80, 80, dx - 32, dy - 64, 0, lr, lg, lb, 255);
                    } else if (fx == 44) {
                        tp = spr(r, "Tree_Branches_%d", 0);
                        if (tp)
                            la_blit(fb, tp, 0, (style % 3) * 42, 40, 40, dx - 24, dy - 12, 0, lr, lg, lb, 255);
                    } else if (fx == 66) {
                        tp = spr(r, "Tree_Branches_%d", 0);
                        if (tp)
                            la_blit(fb, tp, 42, (style % 3) * 42, 40, 40, dx, dy - 12, 0, lr, lg, lb, 255);
                    }
                }
            }
    /* liquids */
    for (tx = tx0; tx <= tx1; tx++)
        for (ty = ty0; ty <= ty1; ty++) {
            size_t id;
            int amt, lt, hpx, dx, dy, a;
            uint8_t lr, lg, lb;
            const la_sprite_t *s;
            if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
                continue;
            id = tr_tile_id(w, tx, ty);
            amt = w->liquid[id].amount;
            if (!amt)
                continue;
            if ((w->state[id].bits & TR_STATE_ACTIVE) && w->tile_type[id] < 699
                && sim->world.tile_solid[w->tile_type[id]])
                continue;
            lt = w->liquid[id].flags & TR_LIQUID_TYPE_MASK;
            hpx = (amt * 16 + 254) / 255;
            dx = (int)floorf((float)tx * 16.0f - r->cam_x);
            dy = (int)floorf((float)ty * 16.0f - r->cam_y) + 16 - hpx;
            tr_light_get_color_rgb(sim, tx, ty, &lr, &lg, &lb);
            s = spr(r, "Liquid_%d", lt == 1 ? 1 : (lt == 2 ? 11 : 0));
            if (!s)
                s = spr(r, "Liquid_%d", 0);
            if (lt == 1) {
                lr = 255; lg = 255; lb = 255;
                a = 235;
            } else {
                a = 170;
            }
            if (s)
                la_blit(fb, s, 0, 0, 16, hpx, dx, dy, 0, lr, lg, lb, a);
        }
    r->tiles_view = ntiles;
}

/* ---- entities ----------------------------------------------------------- */

static void draw_items(rr_t *r, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i < sim->item_count && i < TR_TICK_SIM_ITEM_CAP; i++) {
        const tr_tick_item_t *it = &sim->items[i];
        const la_sprite_t *s;
        int lr, lg, lb;
        float cx, by;
        if (!it->active || it->type <= 0)
            continue;
        s = spr(r, "Item_%d", it->type);
        if (!s)
            continue;
        cx = it->position.x + (float)it->width / 2.0f;
        by = it->position.y + (float)it->height;
        light_at(sim, cx, by - 4, &lr, &lg, &lb);
        lr = lit_floor(lr, 40);
        lg = lit_floor(lg, 40);
        lb = lit_floor(lb, 40);
        la_blit(&r->fb, s, 0, 0, s->w, s->h > 48 ? 48 : s->h, (int)(cx - s->w / 2.0f - r->cam_x),
                (int)(by - (float)(s->h > 48 ? 48 : s->h) - r->cam_y), 0, lr, lg, lb, 255);
    }
}

static void draw_gore(rr_t *r, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i <= TR_TICK_CS_MAX_GORE; i++) {
        const tr_tick_gore_t *g = &sim->gores[i];
        const la_sprite_t *s;
        int cols, rows, fw, fh, lr, lg, lb;
        if (!g->active || g->type <= 0)
            continue;
        s = spr(r, "Gore_%d", g->type);
        if (!s)
            continue;
        cols = g->frame_column_count ? g->frame_column_count : 1;
        rows = g->frame_row_count ? g->frame_row_count : 1;
        fw = s->w / cols;
        fh = s->h / rows;
        light_at(sim, g->position[0] + fw / 2.0f, g->position[1] + fh / 2.0f, &lr, &lg, &lb);
        la_blit_rot(&r->fb, s, g->frame_current_column * fw, g->frame_current_row * fh, fw, fh,
                    g->position[0] + fw / 2.0f - r->cam_x, g->position[1] + fh / 2.0f - r->cam_y,
                    fw / 2.0f, fh / 2.0f, g->rotation, g->scale, 0, lr, lg, lb, 255 - g->alpha);
    }
}

static int is_boss_type(int t)
{
    return t == 4 || t == 13 || t == 14 || t == 15 || t == 35 || t == 50 || t == 113 || t == 114
           || t == 222 || t == 266;
}

static const char *boss_name(int t)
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

static void draw_npcs(rr_t *r, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        const la_sprite_t *s;
        int fx, fy, fw, fh, lr, lg, lb, tr, tg, tb, a, boss;
        float cx, cy, sc;
        if (!n->active || n->type <= 0)
            continue;
        s = spr(r, "NPC_%d", n->type);
        if (!s)
            continue;
        fx = n->frame.x;
        fy = n->frame.y;
        fw = n->frame.w;
        fh = n->frame.h;
        if (fw <= 1 || fh <= 1 || fy + fh > s->h) {
            int nfc = (n->type < 688 && sim->world.npc_frame_count[n->type] > 0)
                          ? sim->world.npc_frame_count[n->type]
                          : 1;
            fh = s->h / nfc;
            fw = s->w;
            fx = 0;
            fy = (n->frame.y >= 0 && n->frame.y < nfc) ? n->frame.y * fh : 0;
        }
        sc = n->scale > 0.0f ? n->scale : 1.0f;
        cx = n->position.x + (float)n->width / 2.0f;
        cy = n->position.y + (float)n->height - (float)fh * sc / 2.0f + 4.0f + n->gfx_off_y;
        boss = n->boss || is_boss_type(n->type);
        light_at(sim, cx, n->position.y + n->height / 2.0f, &lr, &lg, &lb);
        if (boss) {
            lr = lit_floor(lr, 90);
            lg = lit_floor(lg, 90);
            lb = lit_floor(lb, 90);
        }
        tr = lr;
        tg = lg;
        tb = lb;
        if (n->color.r || n->color.g || n->color.b) {
            tr = tr * n->color.r / 255;
            tg = tg * n->color.g / 255;
            tb = tb * n->color.b / 255;
        }
        a = 255 - n->alpha;
        if (a < 40)
            a = 40;
        la_blit_rot(&r->fb, s, fx, fy, fw, fh, cx - r->cam_x, cy - r->cam_y, fw / 2.0f, fh / 2.0f,
                    n->rotation, sc, n->sprite_direction == 1, tr, tg, tb, a);
        if (n->type == 50) { /* King Slime crown (Extra_39) */
            const la_sprite_t *c = spr(r, "Extra_%d", 39);
            if (c)
                la_blit_rot(&r->fb, c, 0, 0, c->w, c->h, cx - r->cam_x,
                            cy - r->cam_y - (float)fh * sc * 0.42f, c->w / 2.0f, c->h / 2.0f, 0, sc, 0,
                            lr, lg, lb, 255);
        }
    }
}

static void draw_projectiles(rr_t *r, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *p = &sim->projectiles[i];
        const la_sprite_t *s;
        int frames, fh, lr, lg, lb, fl, a, k;
        float cx, cy, sp;
        if (!p->active || p->type <= 0)
            continue;
        s = spr(r, "Projectile_%d", p->type);
        if (!s)
            continue;
        frames = tr_proj_sets_main_proj_frames(p->type);
        if (frames < 1)
            frames = 1;
        fh = s->h / frames;
        cx = p->position.x + (float)p->width / 2.0f;
        cy = p->position.y + (float)p->height / 2.0f + p->gfx_off_y;
        light_at(sim, cx, cy, &lr, &lg, &lb);
        fl = p->light > 0.0f ? 210 : 90;
        lr = lit_floor(lr, fl);
        lg = lit_floor(lg, fl);
        lb = lit_floor(lb, fl);
        a = 255 - p->alpha;
        if (a < 30)
            a = 30;
        /* grapple chain from the owner (aiStyle 7) */
        if (p->ai_style == 7 && p->owner >= 0 && p->owner < sim->player_count) {
            const tr_tick_player_t *o = &sim->players[p->owner];
            const la_sprite_t *ch = spr(r, "Chain", 0);
            float ox = o->position.x + o->width / 2.0f, oy = o->position.y + o->height / 2.0f;
            float dx = cx - ox, dy = cy - oy, d = sqrtf(dx * dx + dy * dy), t;
            float rot = atan2f(dy, dx) - PI_F / 2.0f;
            if (ch)
                for (t = 0; t < d; t += (float)ch->h)
                    la_blit_rot(&r->fb, ch, 0, 0, ch->w, ch->h, ox + dx * t / d - r->cam_x,
                                oy + dy * t / d - r->cam_y, ch->w / 2.0f, ch->h / 2.0f, rot, 1.0f, 0, lr,
                                lg, lb, 255);
        }
        sp = sqrtf(p->velocity.x * p->velocity.x + p->velocity.y * p->velocity.y);
        if (sp > 4.0f)
            for (k = 3; k >= 1; k--) {
                float ox = p->old_pos[k].x, oy = p->old_pos[k].y;
                if (ox == 0.0f && oy == 0.0f)
                    continue;
                la_blit_rot(&r->fb, s, 0, (p->frame % frames) * fh, s->w, fh,
                            ox + p->width / 2.0f - r->cam_x, oy + p->height / 2.0f - r->cam_y,
                            s->w / 2.0f, fh / 2.0f, p->rotation, p->scale > 0 ? p->scale : 1.0f,
                            p->sprite_direction == -1, lr, lg, lb, a * (4 - k) / 6);
            }
        la_blit_rot(&r->fb, s, 0, (p->frame % frames) * fh, s->w, fh, cx - r->cam_x, cy - r->cam_y,
                    s->w / 2.0f, fh / 2.0f, p->rotation, p->scale > 0 ? p->scale : 1.0f,
                    p->sprite_direction == -1, lr, lg, lb, a);
    }
}

static void draw_dust(rr_t *r, const tr_tick_sim_t *sim)
{
    const la_sprite_t *s = spr(r, "Dust", 0);
    int i;
    if (!s)
        return;
    for (i = 0; i < TR_TICK_DUST_N; i++) {
        const tr_tick_dust_t *d = &sim->dust[i];
        int lr, lg, lb, a, tr, tg, tb;
        float sx, sy;
        if (!d->active || d->frame_w <= 0 || d->frame_h <= 0)
            continue;
        sx = d->position_x - r->cam_x;
        sy = d->position_y - r->cam_y;
        if (sx < -16 || sy < -16 || sx > r->fb.w + 16 || sy > r->fb.h + 16)
            continue;
        light_at(sim, d->position_x, d->position_y, &lr, &lg, &lb);
        if (d->no_light) {
            lr = lg = lb = 255;
        }
        tr = lr;
        tg = lg;
        tb = lb;
        if (d->color_r || d->color_g || d->color_b) {
            tr = tr * d->color_r / 255;
            tg = tg * d->color_g / 255;
            tb = tb * d->color_b / 255;
        }
        a = 255 - d->alpha;
        if (a <= 0)
            continue;
        la_blit_rot(&r->fb, s, d->frame_x, d->frame_y, d->frame_w, d->frame_h, sx, sy,
                    d->frame_w / 2.0f, d->frame_h / 2.0f, d->rotation, d->scale, 0, tr, tg, tb, a);
    }
}

/* Player: 1.4 composite sheets. Head/legs/hair are 20-row 40x56 sheets;
 * torso and arms come from the 360x224 composite (9 x 4 cells). PlayerFrame
 * is not ported, so the leg row derives from velocity here. */
static void cell(rr_t *r, const la_sprite_t *s, int col, int row, float dx, float dy, int flip,
                 tr_tick_color_t c, int lr, int lg, int lb, int a)
{
    if (!s)
        return;
    if ((row + 1) * 56 > s->h + 2)
        row = 0;
    la_blit(&r->fb, s, col * 40, row * 56, 40, 56, (int)floorf(dx), (int)floorf(dy), flip,
            c.r * lr / 255, c.g * lg / 255, c.b * lb / 255, a);
}

/* Terraria Main.DrawPlayerItemPos(gravDir, itemType) holdout offsets for useStyle == 5 */
static void draw_player_item_pos(float grav_dir, int item_type, int fh, float *out_x, float *out_y)
{
    float num = 10.0f;
    float ry = (float)fh * 0.5f;
    switch (item_type) {
    case 95:   num = 6.0f;  ry += 2.0f * grav_dir; break; /* Flintlock Pistol */
    case 96:   num = -8.0f; ry += 2.0f * grav_dir; break; /* Musket */
    case 98:   num = -5.0f; ry -= 2.0f * grav_dir; break; /* Minishark */
    case 126:  num = 4.0f;  ry += 4.0f * grav_dir; break; /* Aqua Scepter */
    case 127:  num = 4.0f;  ry += 2.0f * grav_dir; break; /* Space Gun */
    case 164:
    case 219:  num = 0.0f;  ry += 2.0f * grav_dir; break; /* Handgun / Phoenix Blaster */
    case 197:  num = -5.0f; ry += 4.0f * grav_dir; break; /* Star Cannon */
    case 281:  num = 6.0f;  ry -= 6.0f * grav_dir; break; /* Blowpipe */
    case 434:  num = 0.0f;  ry -= 2.0f * grav_dir; break; /* Clockwork Assault Rifle */
    case 435: case 436: case 481: case 578: case 1187: case 1194: case 1201: case 1229:
               num = -2.0f; ry -= 2.0f * grav_dir; break; /* Repeaters */
    case 506:
    case 1910: num = 0.0f;  ry -= 2.0f * grav_dir; break; /* Flamethrower / Elf Melter */
    case 533:  num = -7.0f; ry -= 2.0f * grav_dir; break; /* Megashark */
    case 534:  num = -2.0f; ry += 1.0f * grav_dir; break; /* Shotgun */
    case 679:  num = 0.0f;  ry += 2.0f * grav_dir; break; /* Tactical Shotgun */
    case 758:  num = -10.0f; break;                       /* Grenade Launcher */
    case 759:  num = -8.0f; ry += 2.0f * grav_dir; break; /* Rocket Launcher */
    case 760:  num = -2.0f; ry += 2.0f * grav_dir; break; /* Proximity Mine Launcher */
    case 800:  num = 4.0f;  ry += 2.0f * grav_dir; break; /* The Undertaker */
    case 964:  num = 0.0f;  break;                        /* Boomstick */
    case 986:  num = 6.0f;  ry -= 10.0f * grav_dir; break; /* Blowgun */
    case 1254: num = -6.0f; ry += 2.0f * grav_dir; break; /* Sniper Rifle */
    case 1255: num = 6.0f;  break;                        /* Venus Magnum */
    case 1265: num = -8.0f; break;                        /* Uzi */
    case 1319: num = 0.0f;  break;                        /* Snowball Cannon */
    case 1553: num = -10.0f; ry -= 2.0f * grav_dir; break; /* SDMG */
    case 2269: num = 2.0f;  ry += 2.0f * grav_dir; break; /* Revolver */
    case 2270: num = -4.0f; break;                        /* Gatligator */
    case 3007: num = 4.0f;  ry -= 1.0f * grav_dir; break; /* Dart Pistol */
    case 3008: num = -7.0f; ry += 2.0f * grav_dir; break; /* Dart Rifle */
    case 3018: num = 2.0f;  break;                        /* Phantasm */
    case 3029: num = 4.0f;  break;                        /* Daedalus Stormbow */
    case 3052: num = 4.0f;  break;                        /* Shadowflame Bow */
    case 4060: num = -2.0f; ry += 4.0f * grav_dir; break; /* Super Star Shooter */
    default: break;
    }
    *out_x = num;
    *out_y = ry;
}

/* Map Terraria bodyFrame row (0..19) to 1.4 composite front-arm cell (col, row). */
static void composite_arm_cell(int body_row, int *out_col, int *out_row)
{
    *out_row = 0;
    switch (body_row) {
    case 0:  *out_col = 2; break;
    case 1:  *out_col = 3; break;
    case 2:  *out_col = 4; break;
    case 3:  *out_col = 5; break;
    case 4:  *out_col = 6; break;
    case 5:  *out_col = 2; *out_row = 1; break;
    case 6: case 11: case 12: case 13: case 18: case 19:
             *out_col = 3; *out_row = 1; break;
    case 7: case 8: case 9: case 10:
             *out_col = 4; *out_row = 1; break;
    case 14: case 17:
             *out_col = 5; *out_row = 1; break;
    case 15: case 16:
             *out_col = 6; *out_row = 1; break;
    default: *out_col = 2; break;
    }
}

static void draw_player(rr_t *r, const tr_tick_sim_t *sim, int pi)
{
    const tr_tick_player_t *p = &sim->players[pi];
    const tr_tick_color_t white = {255, 255, 255, 255};
    int row, body_row, draw_dir, flip, item_eff, lr, lg, lb, a;
    int arm_col = 2, arm_row = 0, torso_col = 0, bob = 0;
    float dx, dy, draw_rot;
    const tr_tick_item_t *held;
    if (!p->active || p->dead)
        return;
    if (p->velocity.y != 0.0f) {
        row = 5;
    } else if (fabsf(p->velocity.x) > 0.1f) {
        r->walk_acc += fabsf(p->velocity.x) * 1.3f;
        row = 6 + ((int)(r->walk_acc / 8.0f)) % 14;
        if ((row >= 7 && row <= 9) || (row >= 14 && row <= 16))
            bob = -2;
    } else {
        row = 0;
        r->walk_acc = 0.0f;
    }
    held = (p->selected_item >= 0 && p->selected_item < 59) ? &p->inventory[p->selected_item] : NULL;
    draw_dir = p->direction < 0 ? -1 : 1;
    draw_rot = p->item_rotation;
    /* When kiting/backpedaling while firing a useStyle 5 weapon (gun/bow/staff),
     * cos(item_rotation) < 0 means the aim vector points opposite to p->direction.
     * Orient the visual facing & rotation into [-pi/2, pi/2] so the weapon is
     * never drawn upside-down behind the player's back. */
    if (p->item_animation > 0 && held && held->type > 0 && held->use_style == 5
        && cosf(draw_rot) < -1e-4f) {
        draw_dir = -draw_dir;
        draw_rot = draw_rot > 0.0f ? (draw_rot - PI_F) : (draw_rot + PI_F);
    }
    flip = draw_dir == -1;
    item_eff = (flip ? 1 : 0) | (p->grav_dir < 0.0f ? 2 : 0);
    dx = p->position.x + p->width / 2.0f - 20.0f - r->cam_x;
    dy = p->position.y + (float)p->height - 56.0f + 4.0f + p->gfx_off_y - r->cam_y;
    light_at(sim, p->position.x + p->width / 2.0f, p->position.y + p->height / 2.0f, &lr, &lg, &lb);
    lr = lit_floor(lr, 50);
    lg = lit_floor(lg, 50);
    lb = lit_floor(lb, 50);
    a = p->immune ? 255 - p->immune_alpha : 255;
    if (a < 60)
        a = 60;
    body_row = row;
    if (p->item_animation > 0 && held && held->type > 0 && p->item_animation_max > 0) {
        float f = (float)p->item_animation / (float)p->item_animation_max;
        if (held->use_style == 1) {
            body_row = f > 0.666f ? 1 : (f > 0.333f ? 2 : 4);
        } else if (held->use_style == 5) {
            float aim = draw_rot * (float)draw_dir;
            body_row = 3;
            if (aim < -0.75f)
                body_row = p->grav_dir < 0.0f ? 4 : 2;
            else if (aim > 0.6f)
                body_row = p->grav_dir < 0.0f ? 2 : 4;
        } else if (held->use_style == 4) {
            body_row = 2;
        } else {
            body_row = 3;
        }
    }
    composite_arm_cell(body_row, &arm_col, &arm_row);
    torso_col = (body_row == 5) ? 1 : 0;

    /* back arm (composite row + 2) */
    if (p->body > 0 && spr(r, "Armor_Body_%d", p->body)) {
        cell(r, spr(r, "Player_0_%d", 7), arm_col, arm_row + 2, dx, dy + bob, flip, p->skin_color,
             lr, lg, lb, a);
        cell(r, spr(r, "Armor_Body_%d", p->body), arm_col, arm_row + 2, dx, dy + bob, flip, white,
             lr, lg, lb, a);
    } else {
        cell(r, spr(r, "Player_0_%d", 7), arm_col, arm_row + 2, dx, dy + bob, flip, p->skin_color,
             lr, lg, lb, a);
        cell(r, spr(r, "Player_0_%d", 8), arm_col, arm_row + 2, dx, dy + bob, flip,
             p->under_shirt_color, lr, lg, lb, a);
        cell(r, spr(r, "Player_0_%d", 13), arm_col, arm_row + 2, dx, dy + bob, flip, p->shirt_color,
             lr, lg, lb, a);
    }
    /* legs */
    if (p->legs > 0 && spr(r, "Armor_Legs_%d", p->legs)) {
        cell(r, spr(r, "Armor_Legs_%d", p->legs), 0, row, dx, dy, flip, white, lr, lg, lb, a);
    } else {
        cell(r, spr(r, "Player_0_%d", 10), 0, row, dx, dy, flip, p->skin_color, lr, lg, lb, a);
        cell(r, spr(r, "Player_0_%d", 11), 0, row, dx, dy, flip, p->pants_color, lr, lg, lb, a);
        cell(r, spr(r, "Player_0_%d", 12), 0, row, dx, dy, flip, p->shoe_color, lr, lg, lb, a);
    }
    /* torso (composite cell torso_col, 0) */
    cell(r, spr(r, "Player_0_%d", 3), torso_col, 0, dx, dy + bob, flip, p->skin_color, lr, lg, lb, a);
    if (p->body > 0 && spr(r, "Armor_Body_%d", p->body)) {
        cell(r, spr(r, "Armor_Body_%d", p->body), torso_col, 0, dx, dy + bob, flip, white, lr, lg, lb, a);
    } else {
        cell(r, spr(r, "Player_0_%d", 4), torso_col, 0, dx, dy + bob, flip, p->under_shirt_color, lr, lg, lb, a);
        cell(r, spr(r, "Player_0_%d", 6), torso_col, 0, dx, dy + bob, flip, p->shirt_color, lr, lg, lb, a);
    }
    /* head, eyes, hair / helmet (20-row sheets already bake the -2px walk bob into rows 7..9, 14..16) */
    cell(r, spr(r, "Player_0_%d", 0), 0, row, dx, dy, flip, p->skin_color, lr, lg, lb, a);
    cell(r, spr(r, "Player_0_%d", 1), 0, row, dx, dy, flip, white, lr, lg, lb, a);
    cell(r, spr(r, "Player_0_%d", 2), 0, row, dx, dy, flip, p->eye_color, lr, lg, lb, a);
    if (p->head > 0 && spr(r, "Armor_Head_%d", p->head))
        cell(r, spr(r, "Armor_Head_%d", p->head), 0, row, dx, dy, flip, white, lr, lg, lb, a);
    else
        cell(r, spr(r, "Player_Hair_%d", p->hair + 1), 0, 0, dx, dy + bob, flip, p->hair_color, lr, lg,
             lb, a);
    /* swung / aimed item: exact C# PlayerDrawLayers.DrawPlayer_27_HeldItem geometry */
    if (p->item_animation > 0 && held && held->type > 0 && !held->no_use_graphic) {
        const la_sprite_t *s = spr(r, "Item_%d", held->type);
        if (s) {
            float loc_x = p->item_location.x;
            float loc_y = p->item_location.y;
            float sc = held->scale > 0.0f ? held->scale : 1.0f;
            float gdir = p->grav_dir < 0.0f ? -1.0f : 1.0f;
            int is_staff = (held->type >= 0 && held->type < 5546 && sim->world.item_staff[held->type]);
            /* Fallback when ded_serv skipped ItemCheck_ApplyUseStyle_Inner, or when visual facing flipped */
            if (held->use_style == 5
                && (sim->world.ded_serv || (loc_x == 0.0f && loc_y == 0.0f) || draw_dir != p->direction)) {
                float mcx = p->position.x + (float)p->width * 0.5f;
                float mcy = p->position.y + (float)p->height * 0.5f;
                if (is_staff) {
                    loc_x = mcx + cosf(draw_rot) * 6.0f * (float)draw_dir;
                    loc_y = mcy + sinf(draw_rot) * 6.0f * (float)draw_dir;
                } else {
                    loc_x = mcx - (float)(draw_dir * 2);
                    loc_y = mcy - (float)s->h * 0.5f;
                }
            } else if ((sim->world.ded_serv || (loc_x == 0.0f && loc_y == 0.0f))
                       && held->use_style == 1 && p->item_animation_max > 0) {
                float anim = (float)p->item_animation / (float)p->item_animation_max;
                float cx = p->position.x + (float)p->width * 0.5f;
                if (anim < 0.333f) {
                    loc_x = cx + ((float)s->w * 0.5f - 10.0f) * (float)draw_dir;
                    loc_y = p->position.y + 24.0f;
                } else if (anim < 0.666f) {
                    loc_x = cx + ((float)s->w * 0.5f - 10.0f) * (float)draw_dir;
                    loc_y = p->position.y + 10.0f;
                } else {
                    loc_x = cx - ((float)s->w * 0.5f - 10.0f) * (float)draw_dir;
                    loc_y = p->position.y + 6.0f;
                }
                draw_rot = (anim - 0.5f) * (float)(-draw_dir) * 3.5f - (float)draw_dir * 0.3f;
            }
            if (loc_x > -500.0f) {
                float ix = loc_x - r->cam_x;
                float iy = loc_y + p->gfx_off_y - r->cam_y;
                if (held->use_style == 5) {
                    if (is_staff) {
                        float rot = draw_rot + 0.7853982f * (float)draw_dir;
                        float num10 = 0.0f, num11 = 0.0f;
                        float ox = 0.0f, oy = (float)s->h;
                        if (gdir < 0.0f) {
                            if (draw_dir == -1) {
                                rot += 1.5707963f;
                                ox = (float)s->w;
                                oy = 0.0f;
                                num10 -= (float)s->w;
                            } else {
                                rot -= 1.5707963f;
                                ox = 0.0f;
                                oy = 0.0f;
                            }
                        } else if (draw_dir == -1) {
                            ox = (float)s->w;
                            oy = (float)s->h;
                            num10 -= (float)s->w;
                        }
                        la_blit_rot(&r->fb, s, 0, 0, s->w, s->h,
                                    floorf(ix + ox + num10), floorf(iy + num11),
                                    ox, oy, rot, sc, item_eff, lr, lg, lb, 255);
                    } else {
                        float off_x = 10.0f, off_y = (float)s->h * 0.5f;
                        float ox, oy;
                        draw_player_item_pos(gdir, held->type, s->h, &off_x, &off_y);
                        ox = (draw_dir == -1) ? ((float)s->w + off_x) : (-off_x);
                        oy = (float)s->h * 0.5f;
                        la_blit_rot(&r->fb, s, 0, 0, s->w, s->h,
                                    floorf(ix), floorf(iy + off_y),
                                    ox, oy, draw_rot, sc, item_eff, lr, lg, lb, 255);
                    }
                } else {
                    float ox = (float)s->w * 0.5f - (float)s->w * 0.5f * (float)draw_dir;
                    float oy = gdir < 0.0f ? 0.0f : (float)s->h;
                    la_blit_rot(&r->fb, s, 0, 0, s->w, s->h,
                                floorf(ix), floorf(iy),
                                ox, oy, draw_rot, sc, item_eff, lr, lg, lb, 255);
                }
            }
        }
    }
    /* front arm (composite arm_col, arm_row) */
    if (p->body > 0 && spr(r, "Armor_Body_%d", p->body)) {
        cell(r, spr(r, "Player_0_%d", 7), arm_col, arm_row, dx, dy + bob, flip, p->skin_color,
             lr, lg, lb, a);
        cell(r, spr(r, "Armor_Body_%d", p->body), arm_col, arm_row, dx, dy + bob, flip, white,
             lr, lg, lb, a);
    } else {
        cell(r, spr(r, "Player_0_%d", 7), arm_col, arm_row, dx, dy + bob, flip, p->skin_color,
             lr, lg, lb, a);
        cell(r, spr(r, "Player_0_%d", 8), arm_col, arm_row, dx, dy + bob, flip,
             p->under_shirt_color, lr, lg, lb, a);
        cell(r, spr(r, "Player_0_%d", 13), arm_col, arm_row, dx, dy + bob, flip, p->shirt_color,
             lr, lg, lb, a);
        cell(r, spr(r, "Player_0_%d", 9), arm_col, arm_row, dx, dy + bob, flip, p->skin_color,
             lr, lg, lb, a);
    }
}

/* ---- HUD ---------------------------------------------------------------- */

static void draw_hud(rr_t *r, const tr_tick_sim_t *sim, int tick, const char *label,
                     const char *verdict, int verdict_ok, int show_reticle)
{
    la_fb_t *fb = &r->fb;
    const tr_tick_player_t *p = &sim->players[0];
    const la_sprite_t *back = spr(r, "Inventory_Back", 0);
    char buf[256];
    int i, k;
    /* hotbar */
    for (i = 0; i < 10; i++) {
        int x = 6 + i * 25, y = 14;
        const tr_tick_item_t *it = &p->inventory[i];
        int sel = i == p->selected_item;
        if (back)
            la_blit_rot(fb, back, 0, 0, back->w, back->h, x + 11.5f, y + 11.5f, back->w / 2.0f,
                        back->h / 2.0f, 0, sel ? 0.5f : 0.44f, 0, 255, 255, 255, sel ? 255 : 190);
        if (sel)
            la_rect(fb, x - 1, y - 1, 25, 25, 1, 255, 220, 90, 255);
        if (it->type > 0) {
            const la_sprite_t *s = spr(r, "Item_%d", it->type);
            if (s) {
                int m = s->w > s->h ? s->w : s->h;
                float sc = m > 16 ? 16.0f / (float)m : 1.0f;
                la_blit_rot(fb, s, 0, 0, s->w, s->h, x + 11.5f, y + 11.5f, s->w / 2.0f, s->h / 2.0f, 0,
                            sc, 0, 255, 255, 255, 255);
            }
            if (it->stack > 1) {
                snprintf(buf, sizeof(buf), "%d", it->stack);
                la_text_o(fb, &r->f8, x + 3, y + 12, buf, 255, 255, 255, 255);
            }
        }
    }
    la_text_o(fb, &r->f8, 8, 2, "Hotbar", 230, 230, 230, 255);
    /* hearts + mana */
    {
        const la_sprite_t *h = spr(r, "Heart", 0);
        int maxh = p->stat_life_max2 / 20, life = p->stat_life;
        int x0 = fb->w - 22 - 10 * 12;
        snprintf(buf, sizeof(buf), "Life: %d/%d", p->stat_life, p->stat_life_max2);
        la_text_o(fb, &r->f8, x0, 2, buf, 255, 255, 255, 255);
        for (k = 0; k < maxh && h; k++) {
            int hx = x0 + (k % 10) * 12, hy = 14 + (k / 10) * 12;
            int hp = life - k * 20;
            float fr = hp >= 20 ? 1.0f : (hp <= 0 ? 0.0f : (float)hp / 20.0f);
            la_blit_rot(fb, h, 0, 0, h->w, h->h, hx + 5.5f, hy + 5.5f, h->w / 2.0f, h->h / 2.0f, 0,
                        0.5f, 0, 255, 255, 255, fr > 0 ? 110 + (int)(145 * fr) : 50);
        }
        if (p->stat_mana_max2 > 0) {
            const la_sprite_t *m = spr(r, "Mana", 0);
            int ns = p->stat_mana_max2 / 20;
            for (k = 0; k < ns && m; k++) {
                int mp = p->stat_mana - k * 20;
                la_blit_rot(fb, m, 0, 0, m->w, m->h, fb->w - 10.0f, 19.0f + k * 12, m->w / 2.0f,
                            m->h / 2.0f, 0, 0.5f, 0, 255, 255, 255, mp > 0 ? 255 : 70);
            }
        }
    }
    /* boss bar */
    {
        int bi = -1, life = 0, lmax = 0;
        for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
            const tr_tick_npc_t *n = &sim->npcs[i];
            if (n->active && (n->boss || is_boss_type(n->type)) && n->life_max > 0) {
                if (bi < 0)
                    bi = i;
                if (n->type == sim->npcs[bi].type || (n->type >= 13 && n->type <= 15)) {
                    life += n->life;
                    lmax += n->life_max;
                }
            }
        }
        if (bi >= 0 && lmax > 0) {
            int bw = fb->w * 3 / 8, bx = (fb->w - bw) / 2, by = fb->h - 34;
            int fill = (int)((int64_t)bw * life / lmax);
            la_fill(fb, bx - 2, by - 2, bw + 4, 12, 16, 10, 12, 235);
            la_fill(fb, bx, by, bw, 8, 65, 18, 20, 255);
            la_fill(fb, bx, by, fill, 8, 220, 42, 42, 255);
            la_fill(fb, bx, by, fill, 2, 255, 125, 115, 255);
            la_rect(fb, bx - 2, by - 2, bw + 4, 12, 1, 210, 180, 125, 255);
            snprintf(buf, sizeof(buf), "%s  %d/%d", boss_name(sim->npcs[bi].type), life, lmax);
            la_text_o(fb, &r->f8, (fb->w - la_text_w(&r->f8, buf)) / 2, by - 13, buf, 255, 238, 205, 255);
        }
    }
    /* damage popups */
    for (i = 0; i < POPUP_N; i++) {
        popup_t *q = &r->pop[i];
        if (q->ttl <= 0)
            continue;
        snprintf(buf, sizeof(buf), "%d", q->val);
        la_text_o(fb, q->crit ? &r->f10 : &r->f8, (int)(q->x - r->cam_x), (int)(q->y - r->cam_y),
                  buf, 255, q->crit ? 200 : 160, q->crit ? 60 : 40, q->ttl > 20 ? 255 : q->ttl * 12);
    }
    /* legal aim reticle: Main.mouseX/Y (screen) + screenPosition */
    if (show_reticle) {
        float mx = (float)sim->world.mouse_x + sim->world.screen_position.x - r->cam_x;
        float my = (float)sim->world.mouse_y + sim->world.screen_position.y - r->cam_y;
        if (mx > 2 && my > 2 && mx < fb->w - 2 && my < fb->h - 2) {
            la_fill(fb, (int)mx - 5, (int)my, 4, 1, 255, 255, 255, 150);
            la_fill(fb, (int)mx + 2, (int)my, 4, 1, 255, 255, 255, 150);
            la_fill(fb, (int)mx, (int)my - 5, 1, 4, 255, 255, 255, 150);
            la_fill(fb, (int)mx, (int)my + 2, 1, 4, 255, 255, 255, 150);
        }
    }
    /* proof strip: unobtrusive dark bottom bar */
    {
        char line[700];
        int tw;
        snprintf(line, sizeof(line), "%s%sTick %d | 60 FPS", label && label[0] ? label : "",
                 label && label[0] ? " | " : "", tick);
        tw = la_text_w(&r->f8, line);
        la_fill(fb, fb->w - tw - 14, fb->h - 15, tw + 14, 15, 8, 12, 20, 175);
        la_fill(fb, fb->w - tw - 14, fb->h - 15, tw + 14, 1, 130, 155, 190, 90);
        la_text(fb, &r->f8, fb->w - tw - 7, fb->h - 13, line, 228, 236, 246, 255);
        if (verdict && verdict[0]) {
            tw = la_text_w(&r->f8, verdict);
            la_fill(fb, 0, fb->h - 15, tw + 14, 15, 8, 12, 20, 175);
            la_fill(fb, 0, fb->h - 15, tw + 14, 1, 130, 155, 190, 90);
            la_text(fb, &r->f8, 7, fb->h - 13, verdict, verdict_ok ? 140 : 255, verdict_ok ? 255 : 120,
                    verdict_ok ? 160 : 120, 255);
        }
    }
}

/* ---- per-tick diffs: popups + sfx --------------------------------------- */

static int inv_total(const tr_tick_player_t *p)
{
    int i, s = 0;
    for (i = 0; i < 58; i++)
        if (p->inventory[i].type > 0)
            s += p->inventory[i].stack;
    return s;
}

static void diff_tick(rr_t *r, const tr_tick_sim_t *sim, int tick)
{
    const tr_tick_player_t *p = &sim->players[0];
    int i, inv = inv_total(p);
    if (r->first) {
        for (i = 0; i < TR_TICK_SIM_NPC_CAP; i++) {
            r->npc_active[i] = i < sim->npc_count ? sim->npcs[i].active : 0;
            r->npc_life[i] = i < sim->npc_count ? sim->npcs[i].life : 0;
            r->npc_boss_seen[i] = r->npc_active[i] && (sim->npcs[i].boss || is_boss_type(sim->npcs[i].type));
        }
        for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++)
            r->proj_active[i] = sim->projectiles[i].active;
        r->player_life = p->stat_life;
        r->item_anim = p->item_animation;
        r->inv_total = inv;
        r->first = 0;
        return;
    }
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        float cx = n->position.x + n->width / 2.0f;
        int boss = n->boss || is_boss_type(n->type);
        if (n->active && r->npc_active[i] && n->life < r->npc_life[i]) {
            int k;
            for (k = 0; k < POPUP_N; k++)
                if (r->pop[k].ttl <= 0) {
                    r->pop[k].x = cx - 6;
                    r->pop[k].y = n->position.y - 8;
                    r->pop[k].vy = -0.6f;
                    r->pop[k].val = r->npc_life[i] - n->life;
                    r->pop[k].ttl = 50;
                    r->pop[k].crit = boss;
                    break;
                }
            sfx(r, tick, "NPC_Hit_1", boss ? 0.9f : 0.7f, cx);
        }
        if (!n->active && r->npc_active[i] && (n->life <= 0 || r->npc_life[i] > 0)) {
            if (n->life <= 0)
                sfx(r, tick, boss ? "NPC_Killed_1" : "NPC_Killed_1", boss ? 1.0f : 0.7f, cx);
        }
        if (n->active && boss && !r->npc_boss_seen[i]) {
            sfx(r, tick, "Roar_0", 1.0f, cx);
            r->npc_boss_seen[i] = 1;
        }
        if (!n->active)
            r->npc_boss_seen[i] = 0;
        /* Eye of Cthulhu phase change (ai[0] 0 -> 1/2... -> 3) roars */
        if (n->active && n->type == 4 && r->prev_ai0_boss[i] < 3 && (int)n->ai[0] >= 3)
            sfx(r, tick, "Roar_0", 1.0f, cx);
        r->prev_ai0_boss[i] = n->active ? (int)n->ai[0] : 0;
        r->npc_active[i] = n->active;
        r->npc_life[i] = n->life;
    }
    for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *q = &sim->projectiles[i];
        if (q->active && !r->proj_active[i] && q->owner == 0 && q->friendly) {
            int t = q->type;
            float cx = q->position.x;
            if (q->ai_style == 1 && (t == 1 || t == 2 || t == 4 || t == 5 || t == 41 || t == 172 || t == 91))
                sfx(r, tick, "Item_5", 0.6f, cx);
            else if (t == 14 || t == 36 || t == 89 || t == 104)
                sfx(r, tick, "Item_11", 0.55f, cx);
            else if (q->ai_style == 7)
                sfx(r, tick, "Item_1", 0.5f, cx);
        }
        r->proj_active[i] = q->active;
    }
    if (p->item_animation > r->item_anim) { /* a new use started (Item.UseSound) */
        const tr_tick_item_t *h = &p->inventory[p->selected_item >= 0 && p->selected_item < 59 ? p->selected_item : 0];
        if (h->use_style == 2)
            sfx(r, tick, "Item_3", 0.6f, p->position.x); /* drink */
        else if (h->use_style != 5)
            sfx(r, tick, "Item_1", 0.5f, p->position.x); /* swing / stab */
    }
    if (p->stat_life < r->player_life)
        sfx(r, tick, "Player_Hit_0", 0.8f, p->position.x);
    if (inv > r->inv_total && p->item_animation == 0)
        sfx(r, tick, "Grab", 0.5f, p->position.x);
    r->player_life = p->stat_life;
    r->item_anim = p->item_animation;
    r->inv_total = inv;
    for (i = 0; i < POPUP_N; i++)
        if (r->pop[i].ttl > 0) {
            r->pop[i].y += r->pop[i].vy;
            r->pop[i].ttl--;
        }
}

/* tile-count drop in view = a mined tile: Dig (soil) / Tink (stone/ore) */
static void diff_tiles(rr_t *r, const tr_tick_sim_t *sim, int tick, long prev_tiles)
{
    const tr_tick_player_t *p = &sim->players[0];
    if (prev_tiles > 0 && r->tiles_view < prev_tiles && r->tiles_view > prev_tiles - 4) {
        const tr_tick_item_t *h = &p->inventory[p->selected_item >= 0 && p->selected_item < 59 ? p->selected_item : 0];
        sfx(r, tick, h->type == 3509 || h->type == 1 || h->type == 1917 ? "Tink_0" : "Dig_0", 0.6f,
            p->position.x);
    }
}

/* ---- X-ray panel ------------------------------------------------------- */

static void draw_xray(rr_t *r, const tr_tick_sim_t *sim, int boss_mode,
                      const tr_prog_state_t *pst)
{
    la_fb_t *fb = &r->xfb;
    float obs[TR_PROG_OBS];
    int cs, gx0, gy0, i, j, k, nnpc, nfeat, npc_off;
    char buf[128];
    memset(obs, 0, sizeof(obs));
#ifdef LUMINITE_HAVE_BOSS_ENV
    if (boss_mode) {
        static tr_boss_state_t bst;
        float bo[TR_BOSS_OBS];
        tr_boss_observe_actor(sim, &bst, bo);
        memcpy(obs, bo, sizeof(float) * (size_t)((int)TR_BOSS_OBS < (int)TR_PROG_OBS
                                                     ? (int)TR_BOSS_OBS : (int)TR_PROG_OBS));
    } else
#endif
    {
        /* Observe on a copy: the trace loop advances the memory once per
         * env step (mt_env cadence); a render frame must not. */
        static tr_prog_state_t scratch;
        if (pst)
            scratch = *pst;
        else
            memset(&scratch, 0, sizeof(scratch));
        tr_prog_observe_actor(sim, &scratch, obs);
    }
    nnpc = boss_mode ? 8 : TR_PROG_NPCS;
    nfeat = boss_mode ? 6 : TR_PROG_NPC_FEAT;
    npc_off = TR_PROG_GRID_CELLS + (boss_mode ? 15 : TR_PROG_PLAYER_STATE);
    for (i = 0; i < fb->w * fb->h; i++) {
        fb->px[i * 4 + 0] = 8;
        fb->px[i * 4 + 1] = 12;
        fb->px[i * 4 + 2] = 22;
        fb->px[i * 4 + 3] = 255;
    }
    cs = (fb->w / 2 - 24) / TR_PROG_GRID_W;
    if ((fb->h - 70) / TR_PROG_GRID_H < cs)
        cs = (fb->h - 70) / TR_PROG_GRID_H;
    gx0 = fb->w / 2 + (fb->w / 2 - cs * TR_PROG_GRID_W) / 2;
    gy0 = 34;
    la_text(fb, &r->f10, gx0, 6, "WHAT THE POLICY SEES", 120, 220, 255, 255);
    snprintf(buf, sizeof(buf), "exact legal actor obs: 15x21 tiles + %d NPC slots", nnpc);
    la_text(fb, &r->f8, gx0, 20, buf, 150, 170, 200, 255);
    for (j = 0; j < TR_PROG_GRID_H; j++)
        for (i = 0; i < TR_PROG_GRID_W; i++) {
            float v = obs[j * TR_PROG_GRID_W + i];
            int cr = 16, cg = 20, cb = 32;
            if (v >= 0.95f) { cr = 150; cg = 140; cb = 130; }
            else if (v >= 0.75f) { cr = 190; cg = 110; cb = 230; }
            else if (v >= 0.55f) { cr = 240; cg = 160; cb = 60; }
            else if (v >= 0.35f) { cr = 70; cg = 170; cb = 70; }
            else if (v >= 0.2f) { cr = 170; cg = 120; cb = 70; }
            else if (v >= 0.05f) { cr = 90; cg = 210; cb = 120; }
            else if (v <= -0.3f) { cr = 40; cg = 90; cb = 230; }
            la_fill(fb, gx0 + i * cs, gy0 + j * cs, cs - 1, cs - 1, cr, cg, cb, 255);
        }
    /* player */
    la_rect(fb, gx0 + (TR_PROG_GRID_W / 2) * cs - 1, gy0 + (TR_PROG_GRID_H / 2) * cs - 1, cs + 1, cs + 1,
            2, 255, 255, 255, 255);
    /* NPC slots: (dx, dy) / 800 px from the player centre */
    for (k = 0; k < nnpc; k++) {
        const float *f = obs + npc_off + k * nfeat;
        float px, py;
        if (f[0] == 0.0f && f[1] == 0.0f)
            continue;
        px = gx0 + (TR_PROG_GRID_W / 2 + 0.5f) * cs + f[0] * 800.0f / 16.0f * cs;
        py = gy0 + (TR_PROG_GRID_H / 2 + 0.5f) * cs + f[1] * 800.0f / 16.0f * cs;
        if (px < gx0) px = (float)gx0;
        if (py < gy0) py = (float)gy0;
        if (px > gx0 + TR_PROG_GRID_W * cs - 1) px = (float)(gx0 + TR_PROG_GRID_W * cs - 1);
        if (py > gy0 + TR_PROG_GRID_H * cs - 1) py = (float)(gy0 + TR_PROG_GRID_H * cs - 1);
        la_fill(fb, (int)px - 3, (int)py - 3, 7, 7, 255, 60, 60, 255);
        la_rect(fb, (int)px - 4, (int)py - 4, 9, 9, 1, 255, 220, 220, 255);
    }
    {
        int ly = gy0 + TR_PROG_GRID_H * cs + 6, lx = gx0;
        static const struct { const char *n; int r, g, b; } leg[] = {
            {"solid", 150, 140, 130}, {"platform", 170, 120, 70}, {"tree", 70, 170, 70},
            {"ore", 240, 160, 60},    {"station", 190, 110, 230}, {"liquid", 40, 90, 230},
            {"npc", 255, 60, 60}};
        for (k = 0; k < 7; k++) {
            la_fill(fb, lx, ly + 2, 6, 6, leg[k].r, leg[k].g, leg[k].b, 255);
            lx = la_text(fb, &r->f8, lx + 8, ly - 1, leg[k].n, 190, 200, 215, 255) + 6;
        }
        la_text(fb, &r->f8, gx0, ly + 12, "no hidden world memory, no auto-aim", 150, 170, 200, 255);
    }
}

static void xray_window_box(rr_t *r, const tr_tick_sim_t *sim)
{
    const tr_tick_player_t *p = &sim->players[0];
    int tx = (int)((p->position.x + p->width * 0.5f) / 16.0f);
    int ty = (int)((p->position.y + p->height * 0.5f) / 16.0f);
    int x0 = (int)((float)((tx - TR_PROG_GRID_W / 2) * 16) - r->cam_x);
    int y0 = (int)((float)((ty - TR_PROG_GRID_H / 2) * 16) - r->cam_y);
    la_rect(&r->fb, x0, y0, TR_PROG_GRID_W * 16, TR_PROG_GRID_H * 16, 1, 120, 220, 255, 200);
}

/* ---- output ------------------------------------------------------------ */

static int write_png(const la_fb_t *fb, const char *path, int scale)
{
    char cmd[8400];
    FILE *f;
    snprintf(cmd, sizeof(cmd),
             "/usr/bin/ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -i - "
             "-vf scale=%d:%d:flags=neighbor -frames:v 1 '%s'",
             fb->w, fb->h, fb->w * scale, fb->h * scale, path);
    f = popen(cmd, "w");
    if (!f)
        return -1;
    fwrite(fb->px, 1, (size_t)fb->w * fb->h * 4, f);
    return pclose(f);
}

static void update_camera(rr_t *r, const tr_tick_sim_t *sim, int view_w)
{
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    float tx = p->position.x + p->width / 2.0f - (float)view_w / 2.0f;
    float ty = p->position.y + p->height / 2.0f - (float)r->fb.h / 2.0f;
    float minx = 41 * 16.0f, miny = 41 * 16.0f;
    float maxx = (float)(w->width - 42) * 16.0f - (float)r->fb.w;
    float maxy = (float)(w->height - 42) * 16.0f - (float)r->fb.h;
    if (tx < minx) tx = minx;
    if (ty < miny) ty = miny;
    if (tx > maxx) tx = maxx;
    if (ty > maxy) ty = maxy;
    if (!r->cam_init) {
        r->cam_x = tx;
        r->cam_y = ty;
        r->cam_init = 1;
    } else {
        r->cam_x += (tx - r->cam_x) * 0.2f;
        r->cam_y += (ty - r->cam_y) * 0.2f;
    }
}

typedef struct {
    rr_t *r;
    rc_cfg_t *cfg;
    FILE *ff;
    long frames;
    int scale, boss_mode;
    double render_s;
    const tr_prog_state_t *pst; /* env_mode 1 trace: explored-map memory, else NULL */
} out_t;

/* Presentation-only light scan+blur for client=0 (ded_serv) traces so they
 * replay bit-exact without touching Main.rand while still rendering full
 * Terraria tile, sky, torch, and furnace lighting. */
static void render_light_fallback(tr_tick_sim_t *sim, const rr_t *r)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t x0 = (int32_t)floorf(r->cam_x / 16.0f) - 18;
    int32_t y0 = (int32_t)floorf(r->cam_y / 16.0f) - 18;
    int32_t lw = r->fb.w / 16 + 38;
    int32_t lh = r->fb.h / 16 + 38;
    if (lw > TR_LIGHT_CAP_W) lw = TR_LIGHT_CAP_W;
    if (lh > TR_LIGHT_CAP_H) lh = TR_LIGHT_CAP_H;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x0 + lw > w->width) lw = w->width - x0;
    if (y0 + lh > w->height) lh = w->height - y0;
    if (lw <= 0 || lh <= 0)
        return;
    sim->light.global_brightness = 1.2f;
    sim->client.working_area.x = x0;
    sim->client.working_area.y = y0;
    sim->client.working_area.w = lw;
    sim->client.working_area.h = lh;
    if (tr_light_scan(sim, x0, y0, lw, lh) == TR_TICK_OK
        && tr_light_blur_present(sim) == TR_TICK_OK) {
        sim->client.active_area = sim->client.working_area;
    }
}

static int emit_frame(out_t *o, tr_tick_sim_t *sim, int tick, const char *verdict, int ok,
                      int reticle)
{
    rr_t *r = o->r;
    rc_cfg_t *cfg = o->cfg;
    long prev_tiles = r->tiles_view;
    double t0 = now_s();
    int k, split = r->fb.w;
    int view_w = r->fb.w;
    if (cfg->xray) {
        float f = (float)o->frames / 120.0f;
        if (f > 1.0f)
            f = 1.0f;
        f = f * f * (3.0f - 2.0f * f);
        split = r->fb.w - (int)((float)(r->fb.w / 2) * f);
        view_w = split;
    }
    update_camera(r, sim, view_w);
    if (!sim->client.on)
        render_light_fallback(sim, r);
    draw_sky(r, sim);
    draw_world(r, sim);
    diff_tiles(r, sim, tick, prev_tiles);
    draw_items(r, sim);
    draw_gore(r, sim);
    draw_npcs(r, sim);
    draw_player(r, sim, 0);
    draw_projectiles(r, sim);
    draw_dust(r, sim);
    if (cfg->xray)
        xray_window_box(r, sim);
    diff_tick(r, sim, tick);
    draw_hud(r, sim, tick, cfg->label, verdict, ok, reticle);
    if (cfg->xray && split < r->fb.w) {
        int y;
        draw_xray(r, sim, o->boss_mode, o->pst);
        for (y = 0; y < r->fb.h; y++)
            memcpy(r->fb.px + ((size_t)y * r->fb.w + split) * 4, r->xfb.px + ((size_t)y * r->fb.w + split) * 4,
                   (size_t)(r->fb.w - split) * 4);
        la_fill(&r->fb, split - 1, 0, 2, r->fb.h, 120, 220, 255, 255);
    }
    o->render_s += now_s() - t0;
    if (o->ff && fwrite(r->fb.px, 1, (size_t)r->fb.w * r->fb.h * 4, o->ff) != (size_t)r->fb.w * r->fb.h * 4) {
        fprintf(stderr, "ffmpeg write failed\n");
        return -1;
    }
    o->frames++;
    for (k = 0; k < cfg->n_png; k++)
        if (cfg->png_ticks[k] == tick && cfg->png_prefix[0]) {
            char path[4200];
            snprintf(path, sizeof(path), "%s%d.png", cfg->png_prefix, k + 1);
            if (write_png(&r->fb, path, o->scale) == 0)
                printf("png %s tick=%d\n", path, tick);
        }
    return 0;
}

/* ---- args --------------------------------------------------------------- */

static int parse_args(rc_cfg_t *c, int argc, char **argv)
{
    int i;
    memset(c, 0, sizeof(*c));
    c->w = 960;
    c->h = 540;
    snprintf(c->atlas, sizeof(c->atlas), "/tmp/luminite_renders/sprites.atlas");
    snprintf(c->out, sizeof(c->out), "/tmp/luminite_renders/out.mp4");
    for (i = 1; i + 1 < argc; i += 2) {
        const char *k = argv[i], *v = argv[i + 1];
#define S(name, field) else if (!strcmp(k, name)) snprintf(c->field, sizeof(c->field), "%s", v)
        if (!strcmp(k, "--mode")) {
            if (!strcmp(v, "golden")) c->mode = MODE_GOLDEN;
            else if (!strcmp(v, "trace")) c->mode = MODE_TRACE;
            else { fprintf(stderr, "--mode golden|trace\n"); return 2; }
        }
        S("--atlas", atlas); S("--out", out); S("--sfx-out", sfx_out); S("--label", label);
        S("--run", run); S("--scenario", scenario); S("--tape", tape); S("--tape-dir", tape_dir);
        S("--trace", trace); S("--png-prefix", png_prefix);
        else if (!strcmp(k, "--width")) c->w = atoi(v);
        else if (!strcmp(k, "--height")) c->h = atoi(v);
        else if (!strcmp(k, "--xray")) c->xray = atoi(v);
        else if (!strcmp(k, "--ticks")) c->ticks = atoi(v);
        else if (!strcmp(k, "--start-tick")) c->start_tick = atoi(v);
        else if (!strcmp(k, "--png-ticks")) {
            const char *p = v;
            while (*p && c->n_png < 16) {
                c->png_ticks[c->n_png++] = atoi(p);
                p = strchr(p, ',');
                if (!p) break;
                p++;
            }
        } else {
            fprintf(stderr, "unknown argument %s\n", k);
            return 2;
        }
#undef S
    }
    if (i != argc || c->w < 160 || c->h < 90) {
        fprintf(stderr, "usage: terraria_render --mode golden|trace [--run DIR | --scenario CK --tape F] "
                        "[--trace F] [--atlas F] [--out F.mp4] [--sfx-out F.tsv] [--width W --height H] "
                        "[--xray 0|1] [--label TEXT] [--ticks N] [--png-ticks a,b,c --png-prefix P]\n");
        return 2;
    }
    return 0;
}

/* ---- main --------------------------------------------------------------- */

/* repair: the tape harness's projectile DamageType repair (golden mode);
 * trace mode loads like mt_env.c, which does not run it. */
static int load_sim(const char *input, tr_ck_arena_t *arena, tr_tick_checkpoint_t *ck, tr_tick_sim_t *sim,
                    int repair)
{
    char err[512];
    int rc;
    err[0] = 0;
    tr_tick_checkpoint_init(ck);
    tr_tick_sim_init(sim);
    rc = tr_tick_checkpoint_load(input, arena, ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "checkpoint load %s failed rc=%d %s\n", input, rc, err);
        return -1;
    }
    if (tr_tick_sim_load(sim, ck) != TR_TICK_OK) {
        fprintf(stderr, "sim load failed: %s\n", sim->err);
        return -1;
    }
    if (repair)
        tr_tick_sim_repair_projectile_damage_types(sim);
    return 0;
}

static void post_tick_pins(tr_tick_sim_t *sim)
{
    sim->players[sim->world.my_player].is_controlled_by_film = 0;
    sim->world.ded_serv = sim->client.on ? 0 : 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
}

int main(int argc, char **argv)
{
    static rr_t R;
    rc_cfg_t cfg;
    out_t o;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_tick_sim_t *sim;
    void *mem;
    int rc, t, ticks = 0, n_checked = 0, n_match = 0, first_bad = -1;
    double t_all = now_s(), sim_s = 0.0;
    char verdict[200] = "";

    if ((rc = parse_args(&cfg, argc, argv)) != 0)
        return rc;
    if (la_open(&R.atlas, cfg.atlas) != 0)
        return 1;
    if (la_font_load(&R.atlas, &R.f8, 9) || la_font_load(&R.atlas, &R.f10, 10)
        || la_font_load(&R.atlas, &R.f16, 16)) {
        fprintf(stderr, "atlas has no glyphs\n");
        return 1;
    }
    R.fb.w = R.xfb.w = cfg.w;
    R.fb.h = R.xfb.h = cfg.h;
    R.fb.px = (uint8_t *)malloc((size_t)cfg.w * cfg.h * 4);
    R.xfb.px = (uint8_t *)malloc((size_t)cfg.w * cfg.h * 4);
    R.first = 1;
    mem = malloc(TR_ARENA_BYTES);
    sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    if (!R.fb.px || !R.xfb.px || !mem || !sim)
        return 1;
    tr_ck_arena_init(&arena, mem, TR_ARENA_BYTES);
    memset(&o, 0, sizeof(o));
    o.r = &R;
    o.cfg = &cfg;
    o.scale = 1080 / cfg.h > 0 ? 1080 / cfg.h : 1;
    if (cfg.sfx_out[0]) {
        R.sfx = fopen(cfg.sfx_out, "w");
        if (!R.sfx) {
            fprintf(stderr, "cannot write %s\n", cfg.sfx_out);
            return 1;
        }
        fprintf(R.sfx, "# tick\tsound\tvolume\tpan (60 ticks/s)\n");
    }

    if (cfg.mode == MODE_GOLDEN) {
        char *json = NULL, input[4096] = "", tape[4096] = "", path[8400];
        tr_tick_action_t *acts;
        rec_t *recs = NULL;
        int32_t aim_x = INT32_MIN, aim_y = 0;
        long v;
        int client_ident = 1, i;
        if (cfg.run[0] && !cfg.tape_dir[0])
            snprintf(cfg.tape_dir, sizeof(cfg.tape_dir), "%s/tape", cfg.run);
        if (cfg.tape_dir[0]) {
            snprintf(path, sizeof(path), "%s/tape.json", cfg.tape_dir);
            json = read_file(path, NULL);
            if (!json) {
                fprintf(stderr, "cannot read %s\n", path);
                return 1;
            }
            json_str(json, "input", input, sizeof(input));
            json_str(json, "tape", tape, sizeof(tape));
            if (!json_num(json, "ticks", &v))
                ticks = (int)v;
            snprintf(path, sizeof(path), "%s/final/sections/identity.json", cfg.tape_dir);
            {
                char *id = read_file(path, NULL);
                if (id) {
                    client_ident = strstr(id, "\"dedicated_server\":false") != NULL
                                   || strstr(id, "\"dedicated_server\": false") != NULL;
                    free(id);
                }
            }
        }
        if (cfg.scenario[0])
            snprintf(input, sizeof(input), "%s", cfg.scenario);
        if (cfg.tape[0])
            snprintf(tape, sizeof(tape), "%s", cfg.tape);
        if (cfg.ticks > 0)
            ticks = ticks > 0 && cfg.ticks > ticks ? ticks : cfg.ticks;
        if (!input[0] || !tape[0] || ticks <= 0) {
            fprintf(stderr, "golden mode needs --run DIR or --scenario/--tape with --ticks\n");
            return 2;
        }
        acts = load_tape(tape, ticks);
        if (!acts)
            return 1;
        if (json)
            recs = load_records(json, ticks);
        if (load_sim(input, &arena, &ck, sim, 1) != 0)
            return 1;
        /* tick_tape full-mode setup (tests/tick_tape.c 4199-4504) */
        memset(&sim->bestiary, 0, sizeof(sim->bestiary));
        tr_ambient_wind_start(sim);
        sim->scene_scan_cache = 1;
        sim->waterfall_lights = 1;
        sim->client_skies = 1;
        if (json && !json_num(json, "draw_writes", &v) && v) {
            sim->draw_writes_0125 = (int)v;
            sim->draw_dust_kill = 1;
        }
        sim->server_particles = json && !json_num(json, "server_particles", &v) && v == 1;
        sim->main_rand.verify = 0;
        sim->gen_rand.verify = 0;
        sim->main_rand.calls = NULL;
        sim->gen_rand.calls = NULL;
        sim->world.ded_serv = 1;
        sim->world.net_mode = 0;
        sim->world.game_menu = 0;
        sim->world.my_player = 0;
        sim->world.wave_quality = 0;
        sim->world.use_heat_distortion = 0;
        sim->world.use_storm_effects = 0;
        for (i = 0; i < ticks; i++)
            if (acts[i].quickheal || acts[i].quickmana || acts[i].quickbuff || acts[i].mount
                || acts[i].throw_key)
                sim->film_quick_keys = 1;
        sim->server_cosmetics = 0;
        sim->player_update_full = 1;
        for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++)
            sim->players[i].release_use_item = 1;
        sim->world.ignore_errors = 0;
        sim->world.show_item_text = 0;
        if (pin_release_use(&ck) != 0) {
            fprintf(stderr, "releaseUseItem pin failed\n");
            return 1;
        }
        sim->film_double_tap = json && !json_num(json, "film_double_tap", &v) && v;
        if (json && (strstr(json, "\"arena\"") || strstr(json, "\"arena_fence\""))) {
            fprintf(stderr, "arena tapes are not supported by the renderer\n");
            return 1;
        }
        if (json && !json_num(json, "main_rand_seed", &v))
            tr_rng_stream_seed(&sim->main_rand, (int32_t)v);
        sim->rl_liquid_radius = 0;
        sim->rl_skip_dust = 0;
        sim->rl_skip_dirty = 0;
        if (client_ident && tr_client_frame_start(sim) != TR_TICK_OK) {
            fprintf(stderr, "client frame start failed: %s\n", sim->err);
            return 1;
        }
        printf("golden input=%s tape=%s ticks=%d client=%d records=%s\n", input, tape, ticks,
               sim->client.on, recs && recs[0].state[0] ? "yes" : "no");
        o.ff = la_ffmpeg_open(cfg.out, cfg.w, cfg.h, o.scale, 60);
        if (!o.ff)
            return 1;
        for (t = 0; t < ticks; t++) {
            tr_tick_action_t cur;
            uint64_t before = sim->main_rand.draw_count;
            double ts = now_s();
            rc = tr_client_frame_before_tick(sim, t + 1);
            if (rc == TR_TICK_OK) {
                cur = acts[t];
                if (cur.aim_npc1) {
                    int32_t an = cur.aim_npc1 - 1;
                    if (an < sim->npc_count && sim->npcs[an].active) {
                        aim_x = (int32_t)(sim->npcs[an].position.x + (float)(sim->npcs[an].width / 2));
                        aim_y = (int32_t)(sim->npcs[an].position.y + (float)(sim->npcs[an].height / 2));
                    } else if (aim_x == INT32_MIN) {
                        const tr_tick_player_t *mp = &sim->players[sim->world.my_player];
                        aim_x = (int32_t)(mp->position.x + (float)(mp->width / 2));
                        aim_y = (int32_t)(mp->position.y + (float)(mp->height / 2));
                    }
                    cur.mouse_x = aim_x;
                    cur.mouse_y = aim_y;
                }
                rc = tr_tick_apply_action(sim, &cur);
            }
            if (rc == TR_TICK_OK) {
                tr_client_frame_after_action(sim, acts[t].mouse_left || acts[t].use,
                                             acts[t].mouse_right || acts[t].interact);
                rc = tr_tick_run_in_world(sim);
            }
            post_tick_pins(sim);
            sim_s += now_s() - ts;
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "%s tick=%d %s\n", rc == TR_TICK_ERR_UNIMPLEMENTED ? "UNIMPLEMENTED" : "FAIL",
                        t + 1, sim->err);
                break;
            }
            if (recs && recs[t].state[0]) {
                char hex[17];
                uint64_t d = sim->main_rand.draw_count - before;
                snprintf(hex, sizeof(hex), "%016" PRIx64, tr_rng_state_digest(&sim->main_rand));
                n_checked++;
                if ((int64_t)d == recs[t].draws && !strcmp(hex, recs[t].state))
                    n_match++;
                else if (first_bad < 0) {
                    first_bad = t + 1;
                    fprintf(stderr, "rng mismatch tick=%d draws %" PRIu64 "/%" PRId64 " state %s/%s\n",
                            t + 1, d, recs[t].draws, hex, recs[t].state);
                }
                snprintf(verdict, sizeof(verdict), "%s RNG %d/%d ticks", first_bad < 0 ? "ORACLE MATCH" : "ORACLE DIFF",
                         n_match, n_checked);
            }
            if (t + 1 >= cfg.start_tick && emit_frame(&o, sim, t + 1, verdict, first_bad < 0, 1) != 0)
                break;
        }
        ticks = t;
        free(json);
    } else {
        trace_t tr;
        tr_prog_state_t pst;
        int step, k, boss_mode, boss_end = 0;
        double boss_ret = 0.0;
#ifdef LUMINITE_HAVE_BOSS_ENV
        static tr_boss_state_t bst;
#endif
        if (load_trace(cfg.trace, &tr) != 0)
            return 1;
        boss_mode = tr.env_mode == 2;
        o.boss_mode = boss_mode;
        if (load_sim(tr.scenario, &arena, &ck, sim, 0) != 0)
            return 1;
        if (boss_mode) {
#ifdef LUMINITE_HAVE_BOSS_ENV
            int32_t bt = tr.boss[0] ? tr_boss_type_from_name(tr.boss)
                       : tr.boss_type >= 0 ? tr.boss_type : TR_BOSS_EOC;
            int32_t mt = tr.max_ticks > 0 ? tr.max_ticks : 1 << 30;
            uint32_t cl = tr.client ? 0u : TR_BOSS_F_NO_CLIENT;
            if (bt < 0 || tr_boss_summon_item(bt) == 0) {
                fprintf(stderr, "trace boss %s / boss_type %d unknown\n", tr.boss, tr.boss_type);
                return 1;
            }
            /* mt_env.c: the image setup (NO_SPAWN), then per episode the
             * eval fast-path knobs off, main_rand seeded when seed != 0
             * and the episode setup that spawns the boss. */
            if (tr_boss_setup_ex(sim, &ck, &bst, bt, 100, mt, TR_BOSS_F_NO_SPAWN | cl) != TR_TICK_OK) {
                fprintf(stderr, "boss image setup failed: %s\n", sim->err);
                return 1;
            }
            sim->rl_liquid_radius = 0;
            sim->rl_skip_dust = 0;
            sim->rl_skip_dirty = 0;
            sim->rl_skip_light = 0;
            if (tr.seed != 0)
                tr_rng_stream_seed(&sim->main_rand, (int32_t)tr.seed);
            if (tr_boss_setup_ex(sim, &ck, &bst, bt, tr.hp_pct, mt,
                                 (tr.hp_pct == 100 ? TR_BOSS_F_EVAL : 0u) | cl) != TR_TICK_OK) {
                fprintf(stderr, "boss setup failed: %s\n", sim->err);
                return 1;
            }
            snprintf(tr.boss, sizeof(tr.boss), "%s", tr_boss_name(bt));
#else
            fprintf(stderr, "env_mode 2 needs boss_env (rebuild with src/tick/boss_env.c present)\n");
            return 1;
#endif
        } else if (tr_prog_setup(sim, &ck, &pst, tr.max_ticks > 0 ? tr.max_ticks : 1 << 30) != TR_TICK_OK) {
            fprintf(stderr, "prog setup failed: %s\n", sim->err);
            return 1;
        }
        if (!boss_mode) {
            /* client-faithful exact path (pitfall list): client frame on, no RL fast paths */
            sim->player_update_full = 1;
            sim->rl_liquid_radius = 0;
            sim->rl_skip_dust = 0;
            sim->rl_skip_dirty = 0;
            /* mt_env.c seeds after tr_prog_setup. */
            if (tr.seed != 0)
                tr_rng_stream_seed(&sim->main_rand, (int32_t)tr.seed);
            if (!sim->client.on && tr_client_frame_start(sim) != TR_TICK_OK) {
                fprintf(stderr, "client frame start failed: %s\n", sim->err);
                return 1;
            }
        }
        if (!boss_mode) {
            /* Explored-map memory at the mt_env cadence: episode start, then
             * after every env step. */
            static float mem_obs[TR_PROG_OBS];
            tr_prog_observe_actor(sim, &pst, mem_obs);
            o.pst = &pst;
        }
        /* Boss mode keeps the trace's client mode (tr_boss_setup_ex). */
        sim->world.ded_serv = sim->client.on ? 0 : 1;
        printf("trace %s scenario=%s env_mode=%d boss=%s hp_pct=%d frame_skip=%d steps=%d seed=%d "
               "client=%d\n", cfg.trace, tr.scenario, tr.env_mode, boss_mode ? tr.boss : "-", tr.hp_pct,
               tr.frame_skip, tr.n, tr.seed, sim->client.on);
        o.ff = la_ffmpeg_open(cfg.out, cfg.w, cfg.h, o.scale, 60);
        if (!o.ff)
            return 1;
        t = 0;
        rc = TR_TICK_OK;
        for (step = 0; step < tr.n && rc == TR_TICK_OK; step++) {
            int32_t tick_act[TR_PROG_ACT];
            memcpy(tick_act, tr.act[step], sizeof(tick_act));
            for (k = 0; k < tr.frame_skip; k++) {
                double ts = now_s();
                if (!boss_mode && k > 0)
                    tick_act[5] = TR_PROG_CRAFT_NONE;
#ifdef LUMINITE_HAVE_BOSS_ENV
                if (boss_mode)
                    rc = tr_boss_step(sim, &bst, tr.act[step]);
                else
#endif
                    rc = tr_prog_step(sim, &pst, tick_act);
                sim_s += now_s() - ts;
                if (rc != TR_TICK_OK) {
                    fprintf(stderr, "%s tick=%d %s\n",
                            rc == TR_TICK_ERR_UNIMPLEMENTED ? "UNIMPLEMENTED" : "FAIL", t + 1, sim->err);
                    break;
                }
                t++;
#ifdef LUMINITE_HAVE_BOSS_ENV
                if (boss_mode) {
                    boss_ret += (double)tr_boss_reward(sim, &bst);
                    if (sim->players[0].dead || bst.outcome != TR_BOSS_RUNNING)
                        boss_end = 1; /* mt_episode_step ends the episode here */
                } else
#endif
                {
                    (void)tr_prog_reward(sim, &pst, 1);
                    if (sim->players[0].dead)
                        boss_end = 1;
                }
                if (t >= cfg.start_tick && emit_frame(&o, sim, t, verdict, 1, 1) != 0) {
                    rc = -1;
                    break;
                }
                if (boss_end || (cfg.ticks > 0 && t >= cfg.ticks))
                    break;
            }
            if (!boss_mode && rc == TR_TICK_OK) {
                static float mem_obs[TR_PROG_OBS];
                tr_prog_observe_actor(sim, &pst, mem_obs);
            }
            if (boss_end || (cfg.ticks > 0 && t >= cfg.ticks))
                break;
        }
        ticks = t;
        if (!boss_mode) {
            printf("trace_end_prog steps=%d ticks=%d milestones=0x%x count=%d\n",
                   step < tr.n ? step + 1 : tr.n, t, (unsigned)pst.milestones,
                   __builtin_popcount((unsigned)pst.milestones));
        }
#ifdef LUMINITE_HAVE_BOSS_ENV
        if (boss_mode) {
            const tr_tick_player_t *pl = &sim->players[0];
            int32_t lmax = 0, life = tr_boss_life(sim, bst.boss_type, &lmax, NULL);
            printf("trace_end steps=%d ticks=%d outcome=%d boss_life=%d/%d dmg_dealt=%d dmg_taken=%d "
                   "player_life=%d center=(%.3f,%.3f) heals=%d grapples=%d return=%.4f\n",
                   step < tr.n ? step + 1 : tr.n, t, (int)bst.outcome, (int)life, (int)lmax,
                   (int)bst.dmg_dealt, (int)bst.dmg_taken, (int)pl->stat_life,
                   (double)((pl->position.x + (float)pl->width * 0.5f) / 16.0f),
                   (double)((pl->position.y + (float)pl->height * 0.5f) / 16.0f), (int)bst.heals,
                   (int)bst.grapples, boss_ret);
        }
#endif
    }
    rc = pclose(o.ff);
    if (R.sfx)
        fclose(R.sfx);
    printf("done ticks=%d frames=%ld seconds=%.2f sim_s=%.2f render_s=%.2f total_s=%.2f sfx=%d ffmpeg_rc=%d "
           "out=%s%s%s\n",
           ticks, o.frames, (double)o.frames / 60.0, sim_s, o.render_s, now_s() - t_all, R.sfx_n, rc, cfg.out,
           verdict[0] ? " verdict=" : "", verdict);
    if (rc != 0)
        return 1;
    return first_bad < 0 ? 0 : 3;
}
