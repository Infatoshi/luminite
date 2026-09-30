#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <openssl/crypto.h>

#include "terraria/tick_driver.h"
#include "terraria/tick_profile.h"

enum {
    TR_TICK_TAPE_OK = 0,
    TR_TICK_TAPE_FAIL = 1,
    TR_TICK_TAPE_CONFIG = 2,
    TR_TICK_TAPE_PATH = 4096,
    TR_TICK_TAPE_MAX_TICKS = 65536
};

#define TR_TICK_TAPE_ARENA ((size_t)3 * 1024 * 1024 * 1024)

typedef struct {
    char tape_dir[TR_TICK_TAPE_PATH];
    char dump_dir[TR_TICK_TAPE_PATH];
    int32_t ticks;
    int32_t dump_tick;
    int have_ticks;
    int bench;
    int workers;
    int scene_cache_off;
    double budget_s;
} tape_cfg;

typedef struct {
    int32_t tick;
    char digest[65];
    int64_t rand_draws;
    char rand_state[17];
} tape_rec;

typedef struct {
    int32_t ticks;
    int32_t digest_every;
    int32_t checkpoint_every;
    char input[TR_TICK_TAPE_PATH];
    char action_tape[TR_TICK_TAPE_PATH];
    int32_t n_rec;
    tape_rec *recs;
} tape_meta;

static void cfg_init(tape_cfg *c)
{
    memset(c, 0, sizeof(*c));
}

/* bench = 2: user-space instructions retired by the tick loop, a
 * load-independent cost. -1 when perf events are unavailable. */
/* _POSIX_C_SOURCE hides the glibc prototype. */
extern long syscall(long number, ...);

static int insn_counter_open(unsigned long long config)
{
    struct perf_event_attr pe;
    memset(&pe, 0, sizeof(pe));
    pe.type = PERF_TYPE_HARDWARE;
    pe.size = sizeof(pe);
    pe.config = config;
    pe.disabled = 1;
    pe.exclude_kernel = 1;
    pe.exclude_hv = 1;
    return (int)syscall(SYS_perf_event_open, &pe, 0, -1, -1, 0);
}

static long long insn_counter_read(int fd)
{
    long long v = -1;
    if (fd < 0 || read(fd, &v, sizeof(v)) != (ssize_t)sizeof(v))
        return -1;
    return v;
}

/* TICK_TAPE_PERF_CTL=<fifo>: send perf record --control "enable" and
 * "disable" around the tick loop so a profile holds only simulation. */
static void perf_ctl(const char *cmd)
{
    const char *path = getenv("TICK_TAPE_PERF_CTL");
    FILE *f;
    if (!path || !path[0])
        return;
    f = fopen(path, "w");
    if (!f)
        return;
    fputs(cmd, f);
    fclose(f);
}

/* Worker processes (workers = K) report their sim ticks/s here: a
 * positive rate on PASS, -1 on failure. */
static int g_worker_fd = -1;

static void worker_report(double rate)
{
    if (g_worker_fd >= 0) {
        ssize_t n = write(g_worker_fd, &rate, sizeof(rate));
        (void)n;
        close(g_worker_fd);
        g_worker_fd = -1;
    }
}

static int fail_cfg(FILE *err, const char *msg, const char *detail)
{
    if (detail)
        fprintf(err, "config error: %s: %s\n", msg, detail);
    else
        fprintf(err, "config error: %s\n", msg);
    return TR_TICK_TAPE_CONFIG;
}

static int set_key(tape_cfg *c, const char *key, const char *value, FILE *err)
{
    if (strcmp(key, "tape") == 0) {
        if (value[0] != '/')
            return fail_cfg(err, "tape must be absolute", value);
        if (strlen(value) >= sizeof(c->tape_dir))
            return fail_cfg(err, "tape too long", value);
        memcpy(c->tape_dir, value, strlen(value) + 1);
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "ticks") == 0) {
        char *end = NULL;
        long v;
        if (value[0] == 0)
            return TR_TICK_TAPE_OK;
        v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 1)
            return fail_cfg(err, "ticks must be a positive integer", value);
        if (v > TR_TICK_TAPE_MAX_TICKS)
            return fail_cfg(err, "ticks too large", value);
        c->ticks = (int32_t)v;
        c->have_ticks = 1;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "dump_tick") == 0) {
        char *end = NULL;
        long v;
        if (value[0] == 0)
            return TR_TICK_TAPE_OK;
        v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 1)
            return fail_cfg(err, "dump_tick must be a positive integer", value);
        c->dump_tick = (int32_t)v;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "bench") == 0) {
        /* bench = 1: check RNG draws and state every tick but the full
         * state digest only on the last tick; report simulation-only
         * ticks per second. bench = 2 skips that digest too, for
         * profilers only: its result is not a parity check. */
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0
            && strcmp(value, "2") != 0)
            return fail_cfg(err, "bench must be 0, 1 or 2", value);
        c->bench = value[0] - '0';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "workers") == 0) {
        /* workers = K (bench only): load once, fork K copy-on-write
         * replays, report their summed and wall-clock throughput. */
        char *end = NULL;
        long v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 1 || v > 256)
            return fail_cfg(err, "workers must be 1..256", value);
        c->workers = (int)v;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "scene_cache") == 0) {
        /* scene_cache = 0: rescan SceneMetrics every tick (A/B check). */
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "scene_cache must be 0 or 1", value);
        c->scene_cache_off = value[0] == '0';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "dump_dir") == 0) {
        if (value[0] != '/')
            return fail_cfg(err, "dump_dir must be absolute", value);
        if (strlen(value) >= sizeof(c->dump_dir))
            return fail_cfg(err, "dump_dir too long", value);
        memcpy(c->dump_dir, value, strlen(value) + 1);
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "budget_s") == 0) {
        char *end = NULL;
        double v;
        if (value[0] == 0)
            return TR_TICK_TAPE_OK;
        v = strtod(value, &end);
        if (!end || *end != 0 || v <= 0.0)
            return fail_cfg(err, "budget_s must be a positive number", value);
        c->budget_s = v;
        return TR_TICK_TAPE_OK;
    }
    return fail_cfg(err, "unknown key", key);
}

static int load_conf(tape_cfg *c, const char *path, FILE *err)
{
    FILE *f;
    char line[8192];
    if (path[0] != '/')
        return fail_cfg(err, "path must be absolute", "--conf");
    f = fopen(path, "r");
    if (!f)
        return fail_cfg(err, "cannot open --conf", path);
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        char *eq;
        char *val;
        size_t n;
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == 0 || *p == '#' || *p == '\n')
            continue;
        eq = strchr(p, '=');
        if (!eq) {
            fclose(f);
            return fail_cfg(err, "conf line missing =", p);
        }
        *eq = 0;
        val = eq + 1;
        n = strlen(p);
        while (n > 0 && (p[n - 1] == ' ' || p[n - 1] == '\t'))
            p[--n] = 0;
        while (*val == ' ' || *val == '\t')
            val++;
        n = strlen(val);
        while (n > 0 && (val[n - 1] == '\n' || val[n - 1] == '\r'
                         || val[n - 1] == ' ' || val[n - 1] == '\t'))
            val[--n] = 0;
        if (n >= 2 && ((val[0] == '"' && val[n - 1] == '"')
                       || (val[0] == '\'' && val[n - 1] == '\''))) {
            val[n - 1] = 0;
            val++;
        }
        if (set_key(c, p, val, err) != TR_TICK_TAPE_OK) {
            fclose(f);
            return TR_TICK_TAPE_CONFIG;
        }
    }
    fclose(f);
    return TR_TICK_TAPE_OK;
}

static int parse_args(tape_cfg *c, int argc, char **argv, FILE *err)
{
    int i;
    int have_conf = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--conf") == 0) {
            if (i + 1 >= argc)
                return fail_cfg(err, "--conf needs PATH", NULL);
            if (have_conf)
                return fail_cfg(err, "duplicate --conf", NULL);
            have_conf = 1;
            if (load_conf(c, argv[++i], err) != TR_TICK_TAPE_OK)
                return TR_TICK_TAPE_CONFIG;
        } else if (strcmp(argv[i], "--set") == 0) {
            char *eq;
            if (i + 1 >= argc)
                return fail_cfg(err, "--set needs key=value", NULL);
            eq = strchr(argv[++i], '=');
            if (!eq)
                return fail_cfg(err, "--set needs key=value", argv[i]);
            *eq = 0;
            if (set_key(c, argv[i], eq + 1, err) != TR_TICK_TAPE_OK)
                return TR_TICK_TAPE_CONFIG;
        } else {
            return fail_cfg(err, "unknown argument", argv[i]);
        }
    }
    if (!have_conf)
        return fail_cfg(err, "--conf PATH is required", NULL);
    if (c->tape_dir[0] == 0)
        return fail_cfg(err, "tape is required", NULL);
    return TR_TICK_TAPE_OK;
}

static int read_all(const char *path, char **out, size_t *n)
{
    FILE *f = fopen(path, "rb");
    long sz;
    char *buf;
    if (!f)
        return -1;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(f);
        return -1;
    }
    if ((size_t)sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    buf[sz] = 0;
    *out = buf;
    *n = (size_t)sz;
    return 0;
}

static int json_find_number_at(const char *json, const char *key, long *out)
{
    char pat[128];
    const char *p;
    char *end = NULL;
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    p = strstr(json, pat);
    if (!p)
        return -1;
    p += strlen(pat);
    while (*p == ' ')
        p++;
    if (strncmp(p, "null", 4) == 0) {
        *out = 0;
        return 1;
    }
    *out = strtol(p, &end, 10);
    if (!end || end == p)
        return -1;
    return 0;
}

static int json_find_string_at(const char *json, const char *key, char *dst,
                               size_t cap)
{
    char pat[128];
    const char *p;
    size_t i = 0;
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    p = strstr(json, pat);
    if (!p)
        return -1;
    p += strlen(pat);
    while (p[i] && p[i] != '"' && i + 1 < cap) {
        dst[i] = p[i];
        i++;
    }
    dst[i] = 0;
    return 0;
}

static int parse_tape_json(const char *path, tape_meta *m, FILE *err)
{
    char *json = NULL;
    size_t n = 0;
    long v;
    const char *recs;
    const char *p;
    memset(m, 0, sizeof(*m));
    if (read_all(path, &json, &n) != 0) {
        fprintf(err, "cannot read %s\n", path);
        return -1;
    }
    if (json_find_number_at(json, "ticks", &v) != 0 || v < 1) {
        fprintf(err, "tape.json missing ticks\n");
        free(json);
        return -1;
    }
    m->ticks = (int32_t)v;
    if (json_find_number_at(json, "digest_every", &v) != 0) {
        fprintf(err, "tape.json missing digest_every\n");
        free(json);
        return -1;
    }
    m->digest_every = (int32_t)v;
    if (json_find_number_at(json, "checkpoint_every", &v) != 0)
        m->checkpoint_every = 0;
    else
        m->checkpoint_every = (int32_t)v;
    if (json_find_string_at(json, "input", m->input, sizeof(m->input)) != 0) {
        fprintf(err, "tape.json missing input\n");
        free(json);
        return -1;
    }
    if (json_find_string_at(json, "tape", m->action_tape, sizeof(m->action_tape)) != 0)
        m->action_tape[0] = 0;
    recs = strstr(json, "\"records\":[");
    if (!recs) {
        fprintf(err, "tape.json missing records\n");
        free(json);
        return -1;
    }
    m->recs = (tape_rec *)calloc((size_t)m->ticks, sizeof(tape_rec));
    if (!m->recs) {
        free(json);
        return -1;
    }
    p = strchr(recs, '[');
    if (!p) {
        free(json);
        free(m->recs);
        return -1;
    }
    p++;
    while (*p) {
        tape_rec *r;
        const char *obj;
        long tick;
        long draws;
        while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t' || *p == ',')
            p++;
        if (*p == ']')
            break;
        if (*p != '{') {
            fprintf(err, "tape.json records parse error\n");
            free(json);
            free(m->recs);
            return -1;
        }
        obj = p;
        p = strchr(p, '}');
        if (!p) {
            free(json);
            free(m->recs);
            return -1;
        }
        p++;
        if (json_find_number_at(obj, "tick", &tick) != 0 || tick < 1
            || tick > m->ticks) {
            fprintf(err, "tape.json bad record tick\n");
            free(json);
            free(m->recs);
            return -1;
        }
        r = &m->recs[m->n_rec];
        r->tick = (int32_t)tick;
        if (json_find_string_at(obj, "digest", r->digest, sizeof(r->digest)) != 0)
            r->digest[0] = 0;
        if (json_find_number_at(obj, "rand_draws", &draws) != 0)
            r->rand_draws = 0;
        else
            r->rand_draws = draws;
        if (json_find_string_at(obj, "rand_state", r->rand_state,
                                sizeof(r->rand_state)) != 0)
            r->rand_state[0] = 0;
        m->n_rec++;
        if (m->n_rec > m->ticks) {
            fprintf(err, "tape.json extra records\n");
            free(json);
            free(m->recs);
            return -1;
        }
    }
    free(json);
    if (m->n_rec != m->ticks) {
        fprintf(err, "tape.json records %d != ticks %d\n", (int)m->n_rec,
                (int)m->ticks);
        return -1;
    }
    return 0;
}

static char *trim_field(char *s)
{
    size_t n;
    while (*s == ' ' || *s == '\t')
        s++;
    n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = 0;
    return s;
}

static int parse_flag(const char *text, int *out)
{
    if (strcmp(text, "1") == 0 || strcmp(text, "true") == 0) {
        *out = 1;
        return 0;
    }
    if (strcmp(text, "0") == 0 || strcmp(text, "false") == 0) {
        *out = 0;
        return 0;
    }
    return -1;
}

static int parse_action_line(const char *text, tr_tick_action_t *line, FILE *err,
                             int line_no)
{
    char buf[1024];
    char *parts[8];
    int n = 0;
    char *p;
    char *save;
    size_t i;
    int flag;
    int any_hotbar = 0;

    memset(line, 0, sizeof(*line));
    if (strlen(text) >= sizeof(buf)) {
        fprintf(err, "tape line %d too long\n", line_no);
        return -1;
    }
    memcpy(buf, text, strlen(text) + 1);
    p = buf;
    while (n < 7) {
        save = p;
        while (*p && *p != ',')
            p++;
        parts[n++] = save;
        if (*p == 0)
            break;
        *p++ = 0;
    }
    if (n != 7) {
        fprintf(err, "tape line %d must have 7 fields\n", line_no);
        return -1;
    }
    for (i = 0; i < 7; i++)
        parts[i] = trim_field(parts[i]);
    {
        char *end = NULL;
        long tick = strtol(parts[0], &end, 10);
        if (!end || *end != 0 || tick < 0) {
            fprintf(err, "tape line %d has a bad tick\n", line_no);
            return -1;
        }
        line->tick = (int32_t)tick;
    }
    {
        char *keys = parts[1];
        while (*keys == ' ' || *keys == '\t')
            keys++;
        if (*keys) {
            char *tok = keys;
            while (tok && *tok) {
                char *plus = strchr(tok, '+');
                if (plus)
                    *plus = 0;
                while (*tok == ' ' || *tok == '\t')
                    tok++;
                if (*tok) {
                    if (strcmp(tok, "left") == 0)
                        line->left = 1;
                    else if (strcmp(tok, "right") == 0)
                        line->right = 1;
                    else if (strcmp(tok, "up") == 0)
                        line->up = 1;
                    else if (strcmp(tok, "down") == 0)
                        line->down = 1;
                    else if (strcmp(tok, "jump") == 0)
                        line->jump = 1;
                    else if (strcmp(tok, "use") == 0)
                        line->use = 1;
                    else if (strcmp(tok, "interact") == 0)
                        line->interact = 1;
                    else if (strcmp(tok, "grapple") == 0)
                        line->grapple = 1;
                    else if (strncmp(tok, "hotbar", 6) == 0) {
                        int slot;
                        if (strcmp(tok, "hotbar10") == 0)
                            slot = 9;
                        else if (tok[6] >= '1' && tok[6] <= '9' && tok[7] == 0)
                            slot = tok[6] - '1';
                        else {
                            fprintf(err, "unknown tape key '%s'\n", tok);
                            return -1;
                        }
                        line->hotbar[slot] = 1;
                        line->selected_item = slot;
                    } else {
                        fprintf(err, "unknown tape key '%s'\n", tok);
                        return -1;
                    }
                }
                if (!plus)
                    break;
                tok = plus + 1;
            }
        }
    }
    {
        char *end = NULL;
        long mx = strtol(parts[2], &end, 10);
        if (!end || *end != 0) {
            fprintf(err, "tape line %d has a bad mouse_x\n", line_no);
            return -1;
        }
        line->mouse_x = (int32_t)mx;
        end = NULL;
        mx = strtol(parts[3], &end, 10);
        if (!end || *end != 0) {
            fprintf(err, "tape line %d has a bad mouse_y\n", line_no);
            return -1;
        }
        line->mouse_y = (int32_t)mx;
    }
    if (parse_flag(parts[4], &flag) != 0) {
        fprintf(err, "tape line %d has a bad mouse_left\n", line_no);
        return -1;
    }
    line->mouse_left = flag ? 1u : 0u;
    if (parse_flag(parts[5], &flag) != 0) {
        fprintf(err, "tape line %d has a bad mouse_right\n", line_no);
        return -1;
    }
    line->mouse_right = flag ? 1u : 0u;
    {
        char *end = NULL;
        long sel = strtol(parts[6], &end, 10);
        if (!end || *end != 0 || sel < 0) {
            fprintf(err, "tape line %d has a bad selected_item\n", line_no);
            return -1;
        }
        for (i = 0; i < 10; i++) {
            if (line->hotbar[i])
                any_hotbar = 1;
        }
        if (!any_hotbar)
            line->selected_item = (int32_t)sel;
    }
    return 0;
}

static int load_actions(const char *path, int32_t ticks, tr_tick_action_t *out,
                        FILE *err)
{
    FILE *f;
    char line[2048];
    int line_no = 0;
    tr_tick_action_t *by_tick;
    tr_tick_action_t prev;
    int32_t i;
    int max_tick = -1;

    for (i = 0; i < ticks; i++)
        tr_tick_action_idle(&out[i]);
    if (!path || path[0] == 0)
        return 0;
    f = fopen(path, "r");
    if (!f) {
        fprintf(err, "tape file not found: %s\n", path);
        return -1;
    }
    by_tick = (tr_tick_action_t *)calloc((size_t)ticks, sizeof(*by_tick));
    if (!by_tick) {
        fclose(f);
        return -1;
    }
    {
        uint8_t *seen = (uint8_t *)calloc((size_t)ticks, 1);
        if (!seen) {
            free(by_tick);
            fclose(f);
            return -1;
        }
        while (fgets(line, sizeof(line), f)) {
            char *p = line;
            size_t n;
            tr_tick_action_t a;
            line_no++;
            while (*p == ' ' || *p == '\t')
                p++;
            n = strlen(p);
            while (n > 0 && (p[n - 1] == '\n' || p[n - 1] == '\r'))
                p[--n] = 0;
            if (n == 0 || p[0] == '#')
                continue;
            if (parse_action_line(p, &a, err, line_no) != 0) {
                free(seen);
                free(by_tick);
                fclose(f);
                return -1;
            }
            if (a.tick >= ticks) {
                fprintf(err, "tape tick %d is outside ticks=%d\n", (int)a.tick,
                        (int)ticks);
                free(seen);
                free(by_tick);
                fclose(f);
                return -1;
            }
            if (seen[a.tick]) {
                fprintf(err, "duplicate tape tick %d\n", (int)a.tick);
                free(seen);
                free(by_tick);
                fclose(f);
                return -1;
            }
            seen[a.tick] = 1;
            by_tick[a.tick] = a;
            if ((int)a.tick > max_tick)
                max_tick = (int)a.tick;
        }
        fclose(f);
        tr_tick_action_idle(&prev);
        for (i = 0; i < ticks; i++) {
            if (seen[i])
                prev = by_tick[i];
            out[i] = prev;
            out[i].tick = i;
        }
        free(seen);
        free(by_tick);
        (void)max_tick;
        return 0;
    }
}

static int join2(char *dst, size_t cap, const char *a, const char *b)
{
    int n = snprintf(dst, cap, "%s/%s", a, b);
    if (n < 0 || (size_t)n >= cap)
        return -1;
    return 0;
}

/* Content-addressed tile chunks for an oracle recapture. write_mutated
 * records hashes but does not persist mutated chunk files. */
static int write_dump_chunks(tr_tick_checkpoint_t *ck, const char *store)
{
    static uint8_t buf[(size_t)TR_CK_CHUNK_SIZE * (size_t)TR_CK_CHUNK_SIZE
                       * (size_t)TR_CK_TILE_BYTES];
    int32_t i;

    if (!ck || !store || !ck->chunks || !ck->world.tile_type)
        return -1;
    if (mkdir(store, 0755) != 0 && errno != EEXIST)
        return -1;
    for (i = 0; i < ck->chunk_count; i++) {
        tr_ck_chunk_t *ch = &ck->chunks[i];
        char path[TR_TICK_TAPE_PATH];
        FILE *f;
        int32_t x;
        int32_t y;
        size_t o = 0;
        size_t want;

        want = (size_t)ch->width * (size_t)ch->height
            * (size_t)TR_CK_TILE_BYTES;
        if (want > sizeof(buf) || ch->digest_hex[0] == 0)
            return -1;
        for (x = 0; x < ch->width; x++) {
            for (y = 0; y < ch->height; y++) {
                size_t id = tr_tile_id(&ck->world, ch->x + x, ch->y + y);
                tr_tile_encode(&ck->world, id, buf + o);
                o += (size_t)TR_TILE_RECORD_BYTES;
            }
        }
        if (o != want)
            return -1;
        if (join2(path, sizeof(path), store, ch->digest_hex) != 0)
            return -1;
        f = fopen(path, "wb");
        if (!f)
            return -1;
        if (fwrite(buf, 1, o, f) != o) {
            fclose(f);
            return -1;
        }
        fclose(f);
    }
    return 0;
}

static double wall_seconds(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int dir_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int tile_differs(const tr_tick_checkpoint_t *got,
                        const tr_tick_checkpoint_t *want, size_t id)
{
    return got->world.tile_type[id] != want->world.tile_type[id]
        || got->world.wall_type[id] != want->world.wall_type[id]
        || got->world.liquid[id].amount != want->world.liquid[id].amount
        || got->world.liquid[id].flags != want->world.liquid[id].flags
        || got->world.visibility[id] != want->world.visibility[id]
        || got->world.state[id].frame_x != want->world.state[id].frame_x
        || got->world.state[id].frame_y != want->world.state[id].frame_y
        || got->world.state[id].bits != want->world.state[id].bits;
}

static void print_tile_pair(const char *tag, int32_t x, int32_t y,
                            const tr_tick_checkpoint_t *got,
                            const tr_tick_checkpoint_t *want)
{
    size_t id;
    if (x < 0 || y < 0 || x >= got->width || y >= got->height)
        return;
    id = tr_tile_id(&got->world, x, y);
    fprintf(stderr,
            "%s %d,%d native t=%u w=%u liq=%u lf=%u vis=%u fx=%d fy=%d bits=%08x  oracle t=%u w=%u liq=%u lf=%u vis=%u fx=%d fy=%d bits=%08x%s\n",
            tag, x, y,
            (unsigned)got->world.tile_type[id],
            (unsigned)got->world.wall_type[id],
            (unsigned)got->world.liquid[id].amount,
            (unsigned)got->world.liquid[id].flags,
            (unsigned)got->world.visibility[id],
            (int)got->world.state[id].frame_x,
            (int)got->world.state[id].frame_y,
            (unsigned)got->world.state[id].bits,
            (unsigned)want->world.tile_type[id],
            (unsigned)want->world.wall_type[id],
            (unsigned)want->world.liquid[id].amount,
            (unsigned)want->world.liquid[id].flags,
            (unsigned)want->world.visibility[id],
            (int)want->world.state[id].frame_x,
            (int)want->world.state[id].frame_y,
            (unsigned)want->world.state[id].bits,
            tile_differs(got, want, id) ? " DIFF" : "");
}

static void print_first_tile(const tr_tick_checkpoint_t *got,
                             const tr_tick_checkpoint_t *want)
{
    int32_t x, y;
    int32_t first_x = -1, first_y = -1;
    int printed = 0;
    int total = 0;
    int type_change = 0;
    int frame_only = 0;
    int dx, dy;
    if (!got->world_owned || !want->world_owned
        || !got->world.tile_type || !want->world.tile_type)
        return;
    if (got->width != want->width || got->height != want->height)
        return;
    for (x = 0; x < got->width; x++) {
        for (y = 0; y < got->height; y++) {
            size_t id = tr_tile_id(&got->world, x, y);
            if (!tile_differs(got, want, id))
                continue;
            total++;
            if (got->world.tile_type[id] != want->world.tile_type[id]
                || got->world.wall_type[id] != want->world.wall_type[id]
                || got->world.liquid[id].amount != want->world.liquid[id].amount
                || got->world.liquid[id].flags != want->world.liquid[id].flags
                || got->world.visibility[id] != want->world.visibility[id]
                || got->world.state[id].bits != want->world.state[id].bits)
                type_change++;
            else
                frame_only++;
            if (first_x < 0) {
                first_x = x;
                first_y = y;
            }
            if (printed < 40) {
                print_tile_pair("tile", x, y, got, want);
                printed++;
            }
        }
    }
    fprintf(stderr, "tile diffs total=%d frame_only=%d other=%d first=%d,%d\n",
            total, frame_only, type_change, first_x, first_y);
    if (first_x < 0)
        return;
    for (dy = -2; dy <= 2; dy++) {
        for (dx = -2; dx <= 2; dx++)
            print_tile_pair("nb", first_x + dx, first_y + dy, got, want);
    }
}

static int value_equal(const tr_ck_value_t *a, const tr_ck_value_t *b,
                       char *path, size_t cap, const char *sec)
{
    int32_t i;
    if (!a || !b)
        return 0;
    if (a->kind != b->kind) {
        fprintf(stderr, "field %s.%s kind native=%d oracle=%d\n",
                sec, path, (int)a->kind, (int)b->kind);
        return 0;
    }
    switch (a->kind) {
    case TR_CK_KIND_NULL:
        return 1;
    case TR_CK_KIND_BOOL:
        if (a->b != b->b) {
            fprintf(stderr, "field %s.%s expected=%s actual=%s\n",
                    sec, path, b->b ? "true" : "false", a->b ? "true" : "false");
            return 0;
        }
        return 1;
    case TR_CK_KIND_I32:
        if (a->u.i32 != b->u.i32) {
            fprintf(stderr, "field %s.%s expected=%d actual=%d\n",
                    sec, path, (int)b->u.i32, (int)a->u.i32);
            return 0;
        }
        return 1;
    case TR_CK_KIND_U32:
        if (a->u.u32 != b->u.u32) {
            fprintf(stderr, "field %s.%s expected=%u actual=%u\n",
                    sec, path, (unsigned)b->u.u32, (unsigned)a->u.u32);
            return 0;
        }
        return 1;
    case TR_CK_KIND_I64:
        if (a->u.i64 != b->u.i64) {
            fprintf(stderr, "field %s.%s expected=%" PRId64 " actual=%" PRId64 "\n",
                    sec, path, b->u.i64, a->u.i64);
            return 0;
        }
        return 1;
    case TR_CK_KIND_U64:
        if (a->u.u64 != b->u.u64) {
            fprintf(stderr, "field %s.%s expected=%" PRIu64 " actual=%" PRIu64 "\n",
                    sec, path, b->u.u64, a->u.u64);
            return 0;
        }
        return 1;
    case TR_CK_KIND_F32:
        if (memcmp(&a->u.f32, &b->u.f32, 4) != 0) {
            uint32_t ea, aa;
            memcpy(&ea, &b->u.f32, 4);
            memcpy(&aa, &a->u.f32, 4);
            fprintf(stderr, "field %s.%s expected=%08x actual=%08x\n",
                    sec, path, ea, aa);
            return 0;
        }
        return 1;
    case TR_CK_KIND_F64:
        if (memcmp(&a->u.f64, &b->u.f64, 8) != 0) {
            uint64_t ea, aa;
            memcpy(&ea, &b->u.f64, 8);
            memcpy(&aa, &a->u.f64, 8);
            fprintf(stderr, "field %s.%s expected=%016" PRIx64 " actual=%016" PRIx64 "\n",
                    sec, path, ea, aa);
            return 0;
        }
        return 1;
    case TR_CK_KIND_VEC2: {
        if (memcmp(&a->u.vec2, &b->u.vec2, sizeof(a->u.vec2)) != 0) {
            uint32_t ex, ey, ax, ay;
            memcpy(&ex, &b->u.vec2.x, 4);
            memcpy(&ey, &b->u.vec2.y, 4);
            memcpy(&ax, &a->u.vec2.x, 4);
            memcpy(&ay, &a->u.vec2.y, 4);
            fprintf(stderr, "field %s.%s expected=vec2:%08x,%08x actual=vec2:%08x,%08x\n",
                    sec, path, ex, ey, ax, ay);
            return 0;
        }
        return 1;
    }
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
        if (a->n != b->n) {
            fprintf(stderr, "field %s.%s count expected=%d actual=%d\n",
                    sec, path, (int)b->n, (int)a->n);
            return 0;
        }
        {
            int shown = 0;
            for (i = 0; i < a->n; i++) {
                char p2[768];
                snprintf(p2, sizeof(p2), "%s[%d]", path, (int)i);
                if (!value_equal(&a->u.seq.items[i], &b->u.seq.items[i], p2, cap, sec)) {
                    shown++;
                    if (shown >= 5)
                        return 0;
                }
            }
            if (shown)
                return 0;
        }
        return 1;
    case TR_CK_KIND_OBJECT:
        if (a->n != b->n) {
            fprintf(stderr, "field %s.%s count expected=%d actual=%d\n",
                    sec, path, (int)b->n, (int)a->n);
            return 0;
        }
        for (i = 0; i < a->n; i++) {
            char p2[768];
            const char *nm = a->u.object.names[i] ? a->u.object.names[i] : "?";
            snprintf(p2, sizeof(p2), "%s.%s", path, nm);
            if (!value_equal(&a->u.object.fields[i], &b->u.object.fields[i],
                             p2, cap, sec)) {
                int32_t k;
                for (k = 0; k < a->n; k++) {
                    const char *nm2 = a->u.object.names[k];
                    if (!nm2)
                        continue;
                    if (strcmp(nm2, "type") != 0 && strcmp(nm2, "stack") != 0
                        && strcmp(nm2, "whoAmI") != 0
                        && strcmp(nm2, "position") != 0)
                        continue;
                    snprintf(p2, sizeof(p2), "%s.%s", path, nm2);
                    (void)value_equal(&a->u.object.fields[k],
                                      &b->u.object.fields[k], p2, cap, sec);
                }
                return 0;
            }
        }
        return 1;
    default:
        if (a->n != b->n) {
            fprintf(stderr, "field %s.%s kind=%d n expected=%d actual=%d\n",
                    sec, path, (int)a->kind, (int)b->n, (int)a->n);
            return 0;
        }
        return 1;
    }
}

static void print_first_bin_field(const tr_tick_checkpoint_t *got,
                                  const tr_tick_checkpoint_t *want)
{
    static const char *const names[TR_TICK_BIN_SECTION_COUNT] = {
        "world_globals", "generation_globals", "structures",
        "collections", "work", "random"
    };
    int sec;
    int32_t i;
    char path[256];
    for (sec = 0; sec < TR_TICK_BIN_SECTION_COUNT; sec++) {
        const tr_ck_section_t *gs = &got->bin_section[sec];
        const tr_ck_section_t *ws = &want->bin_section[sec];
        if (gs->field_count != ws->field_count) {
            fprintf(stderr, "field %s count native=%d oracle=%d\n",
                    names[sec], (int)gs->field_count, (int)ws->field_count);
            return;
        }
        for (i = 0; i < gs->field_count; i++) {
            const char *gn = gs->fields[i].name ? gs->fields[i].name : "?";
            snprintf(path, sizeof(path), "%s", gn);
            if (!value_equal(&gs->fields[i].value, &ws->fields[i].value,
                             path, sizeof(path), names[sec]))
                return;
        }
    }
}

static void compare_oracle_checkpoint(const char *tick_dir,
                                      const tr_tick_checkpoint_t *native)
{
    void *mem = NULL;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t want;
    char err[512];
    char man[TR_TICK_TAPE_PATH];
    char *json = NULL;
    size_t n = 0;
    int rc;
    int sec;
    static const char *sec_names[8] = {
        "identity", "tiles", "world_globals", "generation_globals",
        "structures", "collections", "work", "random"
    };

    if (join2(man, sizeof(man), tick_dir, "manifest.json") != 0)
        return;
    if (read_all(man, &json, &n) == 0 && json) {
        const char *dig = strstr(json, "\"digests\":{");
        fprintf(stderr, "oracle checkpoint %s\n", tick_dir);
        if (dig) {
            for (sec = 0; sec < 8; sec++) {
                char pat[80];
                char hex[65];
                const char *p;
                size_t i = 0;
                snprintf(pat, sizeof(pat), "\"%s\":\"", sec_names[sec]);
                p = strstr(dig, pat);
                if (!p)
                    continue;
                p += strlen(pat);
                while (p[i] && p[i] != '"' && i < 64) {
                    hex[i] = p[i];
                    i++;
                }
                hex[i] = 0;
                fprintf(stderr, "oracle section %s %s\n", sec_names[sec], hex);
                if (strcmp(hex, native->section_hex[sec]) != 0)
                    fprintf(stderr, "section mismatch %s\n", sec_names[sec]);
            }
        }
        free(json);
    }

    mem = malloc(TR_TICK_TAPE_ARENA);
    if (!mem)
        return;
    tr_ck_arena_init(&arena, mem, TR_TICK_TAPE_ARENA);
    tr_tick_checkpoint_init(&want);
    err[0] = 0;
    rc = tr_tick_checkpoint_load(tick_dir, &arena, &want, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "oracle checkpoint load failed rc=%d %s\n", rc, err);
        tr_tick_checkpoint_release(&want);
        free(mem);
        return;
    }
    print_first_tile(native, &want);
    print_first_bin_field(native, &want);
    tr_tick_checkpoint_release(&want);
    free(mem);
}

enum { COL_HASH_JOBS = 16 };
enum { COL_HASH_FORK = 1 }; /* COW snapshot of pack_retain for parallel SHA-256 */

typedef struct {
    pid_t pid;
    int fd;
    int32_t tick;
    char want[65];
    uint8_t section_digest[TR_CK_SECTION_COUNT][TR_CK_DIGEST_LEN];
    int live;
} col_hash_job;

static col_hash_job g_col_jobs[COL_HASH_JOBS];
static int g_col_njobs;
static int g_col_hash_fail;

static int col_hash_root_hex(uint8_t sec[TR_CK_SECTION_COUNT][TR_CK_DIGEST_LEN],
                             const uint8_t col[TR_CK_DIGEST_LEN], char hex[65])
{
    uint8_t cat[TR_CK_SECTION_COUNT * TR_CK_DIGEST_LEN];
    uint8_t root[TR_CK_DIGEST_LEN];
    int i;
    for (i = 0; i < TR_CK_SECTION_COUNT; i++) {
        const uint8_t *src = (i == TR_TICK_SEC_COLLECTIONS) ? col : sec[i];
        memcpy(cat + (size_t)i * (size_t)TR_CK_DIGEST_LEN, src, TR_CK_DIGEST_LEN);
    }
    tr_ck_sha256(cat, sizeof(cat), root);
    tr_ck_hex32(root, hex);
    return 0;
}

static int col_hash_collect_one(col_hash_job *j, char *got_hex, size_t hex_cap)
{
    uint8_t col[TR_CK_DIGEST_LEN];
    ssize_t n;
    int st;
    if (!j || !j->live)
        return -1;
    n = read(j->fd, col, sizeof(col));
    close(j->fd);
    j->fd = -1;
    if (waitpid(j->pid, &st, 0) != j->pid)
        st = 0;
    j->live = 0;
    g_col_njobs--;
    if (n != (ssize_t)sizeof(col) || !WIFEXITED(st) || WEXITSTATUS(st) != 0)
        return -1;
    col_hash_root_hex(j->section_digest, col, got_hex);
    (void)hex_cap;
    return 0;
}

static int col_hash_drain_cmp(FILE *err)
{
    int i;
    for (i = 0; i < COL_HASH_JOBS; i++) {
        char got[65];
        col_hash_job *j = &g_col_jobs[i];
        if (!j->live)
            continue;
        if (col_hash_collect_one(j, got, sizeof(got)) != 0) {
            fprintf(err, "FAIL tick=%d collections-hash child\n", (int)j->tick);
            return -1;
        }
        if (j->want[0] && strcmp(got, j->want) != 0) {
            fprintf(err, "FAIL tick=%d digest expected=%s actual=%s\n",
                    (int)j->tick, j->want, got);
            return -1;
        }
    }
    return 0;
}

static void col_hash_drain_hook(void)
{
    if (col_hash_drain_cmp(stderr) != 0)
        g_col_hash_fail = 1;
}

static int col_hash_submit(tr_tick_checkpoint_t *ck, int32_t tick, const char *want,
                           FILE *err)
{
    int i;
    int p[2];
    pid_t pid;
    col_hash_job *j = NULL;

    if (!COL_HASH_FORK) {
        uint8_t col[TR_CK_DIGEST_LEN];
        char got[65];
        if (tr_tick_checkpoint_hash_collections(ck, col) != TR_CK_OK)
            return -1;
        col_hash_root_hex(ck->section_digest, col, got);
        if (want && strcmp(got, want) != 0) {
            fprintf(err, "FAIL tick=%d digest expected=%s actual=%s\n",
                    (int)tick, want, got);
            return -1;
        }
        return 0;
    }

    if (g_col_njobs >= COL_HASH_JOBS) {
        int oldest = -1;
        int32_t ot = 0x7fffffff;
        char got[65];
        for (i = 0; i < COL_HASH_JOBS; i++) {
            if (g_col_jobs[i].live && g_col_jobs[i].tick < ot) {
                ot = g_col_jobs[i].tick;
                oldest = i;
            }
        }
        if (oldest < 0)
            return -1;
        if (col_hash_collect_one(&g_col_jobs[oldest], got, sizeof(got)) != 0) {
            fprintf(err, "FAIL tick=%d collections-hash child\n",
                    (int)g_col_jobs[oldest].tick);
            return -1;
        }
        if (g_col_jobs[oldest].want[0] && strcmp(got, g_col_jobs[oldest].want) != 0) {
            fprintf(err, "FAIL tick=%d digest expected=%s actual=%s\n",
                    (int)g_col_jobs[oldest].tick, g_col_jobs[oldest].want, got);
            return -1;
        }
        j = &g_col_jobs[oldest];
    } else {
        for (i = 0; i < COL_HASH_JOBS; i++) {
            if (!g_col_jobs[i].live) {
                j = &g_col_jobs[i];
                break;
            }
        }
    }
    if (!j)
        return -1;
    if (pipe(p) != 0)
        return -1;
    pid = fork();
    if (pid < 0) {
        close(p[0]);
        close(p[1]);
        return -1;
    }
    if (pid == 0) {
        uint8_t d[TR_CK_DIGEST_LEN];
        close(p[0]);
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        tr_ck_sha256(ck->pack_retain, ck->pack_retain_n, d);
        if (write(p[1], d, sizeof(d)) != (ssize_t)sizeof(d))
            _exit(1);
        _exit(0);
    }
    close(p[1]);
    j->pid = pid;
    j->fd = p[0];
    j->tick = tick;
    j->live = 1;
    if (want)
        memcpy(j->want, want, 65);
    else
        j->want[0] = 0;
    memcpy(j->section_digest, ck->section_digest, sizeof(j->section_digest));
    g_col_njobs++;
    return 0;
}

int main(int argc, char **argv)
{
    tape_cfg cfg;
    tape_meta meta;
    void *mem = NULL;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_tick_sim_t *sim = NULL;
    tr_tick_action_t *actions = NULL;
    char err[512];
    char json_path[TR_TICK_TAPE_PATH];
    int32_t run_ticks;
    int32_t t;
    int rc;
    double t0;
    double elapsed;
    uint64_t draws_before;
    int32_t slot;
    double sim_s = 0.0;
    double load_s = 0.0;
    double tick_t0;
    int insn_fd = -1;
    int cyc_fd = -1;
    long long insn = -1;
    long long cyc = -1;

    cfg_init(&cfg);
    rc = parse_args(&cfg, argc, argv, stderr);
    if (rc != TR_TICK_TAPE_OK)
        return rc;
    OPENSSL_init_crypto(OPENSSL_INIT_ATFORK, NULL);
    tr_tick_set_col_shift_hook(col_hash_drain_hook);
    if (join2(json_path, sizeof(json_path), cfg.tape_dir, "tape.json") != 0) {
        fprintf(stderr, "path too long\n");
        return TR_TICK_TAPE_CONFIG;
    }
    if (parse_tape_json(json_path, &meta, stderr) != 0)
        return TR_TICK_TAPE_FAIL;
    run_ticks = meta.ticks;
    if (cfg.have_ticks && cfg.ticks < run_ticks)
        run_ticks = cfg.ticks;
    if (run_ticks < 1) {
        fprintf(stderr, "ticks must be positive\n");
        free(meta.recs);
        return TR_TICK_TAPE_CONFIG;
    }

    actions = (tr_tick_action_t *)calloc((size_t)run_ticks, sizeof(*actions));
    if (!actions) {
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }
    if (load_actions(meta.action_tape, run_ticks, actions, stderr) != 0) {
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }

    mem = malloc(TR_TICK_TAPE_ARENA);
    sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    if (!mem || !sim) {
        fprintf(stderr, "out of memory\n");
        free(mem);
        free(sim);
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }
    tr_ck_arena_init(&arena, mem, TR_TICK_TAPE_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    t0 = wall_seconds();
    tprof_begin(TPROF_LOAD);
    rc = tr_tick_checkpoint_load(meta.input, &arena, &ck, err, sizeof(err));
    tprof_end(TPROF_LOAD);
    if (rc != TR_CK_OK) {
        fprintf(stderr, "load input failed rc=%d %s\n", rc, err);
        free(mem);
        free(sim);
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }
    rc = tr_tick_sim_load(sim, &ck);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "sim load failed rc=%d %s\n", rc, sim->err);
        tr_tick_checkpoint_release(&ck);
        free(mem);
        free(sim);
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }
    /* CaptureCurrent rebuilds identity.json (oracle binary / tick source).
     * Use the tape's captured identity so the root matches that capture. */
    {
        char idpath[TR_TICK_TAPE_PATH];
        char *idbytes = NULL;
        size_t idn = 0;
        if (join2(idpath, sizeof(idpath), cfg.tape_dir,
                  "final/sections/identity.json") == 0
            && read_all(idpath, &idbytes, &idn) == 0 && idbytes && idn > 0) {
            ck.identity.bytes = (const uint8_t *)idbytes;
            ck.identity.size = idn;
            tr_ck_sha256(ck.identity.bytes, ck.identity.size, ck.identity.digest);
            tr_ck_hex32(ck.identity.digest, ck.identity.digest_hex);
            memcpy(ck.section_digest[0], ck.identity.digest, TR_CK_DIGEST_LEN);
            tr_ck_hex32(ck.section_digest[0], ck.section_hex[0]);
        }
    }
    sim->scene_scan_cache = cfg.scene_cache_off ? 0 : 1;
    /* Tape runs many ticks; skip per-draw transcripts. draw_count still
     * advances. */
    sim->main_rand.verify = 0;
    sim->gen_rand.verify = 0;
    sim->main_rand.calls = NULL;
    sim->gen_rand.calls = NULL;

    /* LuminiteTickTape.PinTickIdentity LuminiteTickTape.cs:141. */
    sim->world.ded_serv = 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    sim->world.wave_quality = 0;
    sim->world.use_heat_distortion = 0;
    sim->world.use_storm_effects = 0;
    /* Aimed tapes (non-zero mouse) match PinTickIdentity setting
     * releaseUseItem true. Idle e0 tapes keep the restored 0. */
    {
        int32_t ai;
        int aimed = 0;
        for (ai = 0; ai < run_ticks; ai++) {
            if (actions[ai].mouse_x != 0 || actions[ai].mouse_y != 0) {
                aimed = 1;
                break;
            }
        }
        if (aimed) {
            int32_t pi;
            int32_t fi;
            sim->player_update_abort = 1;
            /* LuminiteTickTape.PinTickIdentity LuminiteTickTape.cs:269.
             * releaseUseItem true on every slot. */
            for (pi = 0; pi < sim->player_count && pi < TR_TICK_SIM_PLAYER_CAP;
                 pi++)
                sim->players[pi].release_use_item = 1;
            /* LuminiteTickTape.PinTickIdentity LuminiteTickTape.cs:259.
             * Null the interact list so Player.Update still aborts at
             * 21230. Idle e0 gold keeps the restored List. Also set
             * releaseUseItem on every serialized slot. */
            for (pi = 0; pi < ck.players.count; pi++) {
                tr_ck_value_t *obj = &ck.players.objects[pi];
                if (!obj || obj->kind != TR_CK_KIND_OBJECT)
                    continue;
                for (fi = 0; fi < obj->n; fi++) {
                    if (!obj->u.object.names[fi])
                        continue;
                    if (strcmp(obj->u.object.names[fi],
                               "_projectilesToInteractWith") == 0)
                        obj->u.object.fields[fi].kind = TR_CK_KIND_NULL;
                    if (strcmp(obj->u.object.names[fi], "releaseUseItem") == 0
                        && obj->u.object.fields[fi].kind == TR_CK_KIND_BOOL)
                        obj->u.object.fields[fi].b = 1;
                }
            }
        }
    }

    load_s = wall_seconds() - t0;
    if (cfg.bench && cfg.workers > 1) {
        int pfd[2];
        int k;
        int ok = 0;
        int started = 0;
        double sum = 0.0;
        double w0;
        double wall;
        fflush(stdout);
        fflush(stderr);
        if (pipe(pfd) != 0) {
            fprintf(stderr, "FAIL workers pipe\n");
            goto fail;
        }
        w0 = wall_seconds();
        for (k = 0; k < cfg.workers; k++) {
            pid_t pid = fork();
            if (pid < 0)
                break;
            if (pid == 0) {
                close(pfd[0]);
                g_worker_fd = pfd[1];
                goto worker;
            }
            started++;
        }
        close(pfd[1]);
        for (;;) {
            double r;
            ssize_t n = read(pfd[0], &r, sizeof(r));
            if (n != (ssize_t)sizeof(r))
                break;
            if (r > 0.0) {
                ok++;
                sum += r;
            }
        }
        close(pfd[0]);
        for (k = 0; k < started; k++)
            (void)wait(NULL);
        wall = wall_seconds() - w0;
        printf("MULTI tape=%s workers=%d passed=%d ticks_each=%d "
               "sum_sim_ticks_per_second=%.1f wall_s=%.4f "
               "wall_ticks_per_second=%.1f\n",
               cfg.tape_dir, cfg.workers, ok, (int)run_ticks, sum, wall,
               wall > 0.0 ? (double)ok * (double)run_ticks / wall : 0.0);
        tr_tick_checkpoint_release(&ck);
        free(mem);
        free(sim);
        free(actions);
        free(meta.recs);
        return ok == cfg.workers ? TR_TICK_TAPE_OK : TR_TICK_TAPE_FAIL;
    }
worker:
    perf_ctl("enable\n");
    if (cfg.bench == 2) {
        insn_fd = insn_counter_open(PERF_COUNT_HW_INSTRUCTIONS);
        cyc_fd = insn_counter_open(PERF_COUNT_HW_CPU_CYCLES);
        if (insn_fd >= 0) {
            ioctl(insn_fd, PERF_EVENT_IOC_RESET, 0);
            ioctl(insn_fd, PERF_EVENT_IOC_ENABLE, 0);
        }
        if (cyc_fd >= 0) {
            ioctl(cyc_fd, PERF_EVENT_IOC_RESET, 0);
            ioctl(cyc_fd, PERF_EVENT_IOC_ENABLE, 0);
        }
    }
    for (t = 0; t < run_ticks; t++) {
        const tape_rec *rec = &meta.recs[t];
        uint64_t draws;
        uint64_t state;
        char state_hex[17];
        int32_t tick_number = t + 1;

        draws_before = sim->main_rand.draw_count;
        tick_t0 = wall_seconds();
        tprof_begin(TPROF_APPLY);
        rc = tr_tick_apply_action(sim, &actions[t]);
        tprof_end(TPROF_APPLY);
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "FAIL tick=%d apply-action %s\n", (int)tick_number,
                    sim->err);
            goto fail;
        }
        rc = tr_tick_run_in_world(sim);
        if (rc == TR_TICK_ERR_UNIMPLEMENTED) {
            fprintf(stderr, "UNIMPLEMENTED tick=%d %s\n", (int)tick_number,
                    sim->err);
            elapsed = wall_seconds() - t0;
            fprintf(stderr, "tape_stop tick=%d wall_s=%.4f\n", (int)tick_number,
                    elapsed);
            goto fail;
        }
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "FAIL tick=%d phase-run rc=%d %s\n",
                    (int)tick_number, rc, sim->err);
            goto fail;
        }
        slot = sim->world.my_player;
        if (slot >= 0 && slot < sim->player_count
            && slot < TR_TICK_SIM_PLAYER_CAP)
            sim->players[slot].is_controlled_by_film = 0;
        sim->world.ded_serv = 1;
        sim->world.net_mode = 0;
        sim->world.game_menu = 0;
        sim->world.my_player = 0;
        sim_s += wall_seconds() - tick_t0;

        draws = sim->main_rand.draw_count - draws_before;
        state = tr_rng_state_digest(&sim->main_rand);
        snprintf(state_hex, sizeof(state_hex), "%016" PRIx64, state);
        if (rec->tick != tick_number) {
            fprintf(stderr, "FAIL tick=%d record tick mismatch %d\n",
                    (int)tick_number, (int)rec->tick);
            goto fail;
        }
        if ((int64_t)draws != rec->rand_draws) {
            uint64_t n;
            uint64_t i;
            uint64_t start;
            fprintf(stderr,
                    "FAIL tick=%d rand_draws expected=%" PRId64 " actual=%" PRIu64 "\n",
                    (int)tick_number, rec->rand_draws, draws);
            fprintf(stderr,
                    "debug call_count=%" PRIu64 " cap=%zu overflow=%d\n",
                    sim->main_rand.call_count, sim->main_rand.call_cap,
                    sim->main_rand.overflow);
            fflush(stderr);
            n = sim->main_rand.call_count;
            if (n > (uint64_t)TR_TICK_DRAW_CAP)
                n = (uint64_t)TR_TICK_DRAW_CAP;
            start = n > draws ? n - draws : 0;
            for (i = start; i < n; i++) {
                const tr_rng_call_t *c = &sim->main_draws[i];
                fprintf(stderr,
                        "main_draw i=%" PRIu64 " site=%u op=%u a0=%d a1=%d r=%d\n",
                        i, c->site, (unsigned)c->op, c->arg0, c->arg1,
                        c->result_i32);
            }
            goto fail;
        }
        if (strcmp(state_hex, rec->rand_state) != 0) {
            fprintf(stderr, "FAIL tick=%d rand_state expected=%s actual=%s\n",
                    (int)tick_number, rec->rand_state, state_hex);
            goto fail;
        }
        /* Digest ticks rehash dirty 64x64 chunks only. TileFrame/KillTile
         * mark their written tiles; clean catalog slots stay cached. */
        if (cfg.dump_dir[0] && cfg.dump_tick == tick_number
            && !(rec->digest[0]
                 && (meta.digest_every <= 0
                     || tick_number % meta.digest_every == 0
                     || tick_number == meta.ticks))) {
            rc = tr_tick_sim_store(sim, &ck);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d dump-store rc=%d %s\n",
                        (int)tick_number, rc, sim->err);
                goto fail;
            }
            err[0] = 0;
            if (col_hash_drain_cmp(stderr) != 0)
                goto fail;
            rc = tr_tick_checkpoint_recompute_root(&ck, &arena, err,
                                                   sizeof(err));
            if (rc != TR_CK_OK) {
                fprintf(stderr, "FAIL tick=%d dump-digest rc=%d %s\n",
                        (int)tick_number, rc, err);
                goto fail;
            }
            {
                char store[TR_TICK_TAPE_PATH];
                char saved_store[4096];
                if (join2(store, sizeof(store), cfg.dump_dir, "store") != 0
                    || (mkdir(cfg.dump_dir, 0755) != 0 && errno != EEXIST)
                    || write_dump_chunks(&ck, store) != 0) {
                    fprintf(stderr, "FAIL tick=%d dump chunks\n",
                            (int)tick_number);
                    goto fail;
                }
                memcpy(saved_store, ck.chunk_store, sizeof(saved_store));
                memcpy(ck.chunk_store, store, strlen(store) + 1);
                err[0] = 0;
                rc = tr_tick_checkpoint_write_mutated(&ck, cfg.dump_dir,
                                                      &arena, err,
                                                      sizeof(err));
                memcpy(ck.chunk_store, saved_store, sizeof(ck.chunk_store));
                if (rc != TR_CK_OK) {
                    fprintf(stderr, "FAIL tick=%d dump rc=%d %s\n",
                            (int)tick_number, rc, err);
                    goto fail;
                }
                fprintf(stderr, "dumped tick=%d dir=%s digest=%s\n",
                        (int)tick_number, cfg.dump_dir, ck.root_hex);
            }
        }
        if (rec->digest[0]
            && cfg.bench != 2
            && (cfg.bench ? tick_number == run_ticks
                          : (meta.digest_every <= 0
                             || tick_number % meta.digest_every == 0
                             || tick_number == meta.ticks))) {
            tprof_begin(TPROF_STORE);
            rc = tr_tick_sim_store(sim, &ck);
            tprof_end(TPROF_STORE);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d store rc=%d %s\n",
                        (int)tick_number, rc, sim->err);
                goto fail;
            }
            err[0] = 0;
            tprof_begin(TPROF_DIGEST);
            if (cfg.dump_dir[0] && cfg.dump_tick == tick_number) {
                if (col_hash_drain_cmp(stderr) != 0)
                    goto fail;
                rc = tr_tick_checkpoint_recompute_root(&ck, &arena, err,
                                                       sizeof(err));
                tprof_end(TPROF_DIGEST);
                if (rc != TR_CK_OK) {
                    fprintf(stderr, "FAIL tick=%d digest rc=%d %s\n",
                            (int)tick_number, rc, err);
                    goto fail;
                }
            } else {
                rc = tr_tick_checkpoint_prepare_digest(&ck, &arena, err,
                                                       sizeof(err));
                if (rc != TR_CK_OK) {
                    tprof_end(TPROF_DIGEST);
                    fprintf(stderr, "FAIL tick=%d digest rc=%d %s\n",
                            (int)tick_number, rc, err);
                    goto fail;
                }
                if (g_col_hash_fail || col_hash_submit(&ck, tick_number, rec->digest, stderr) != 0) {
                    tprof_end(TPROF_DIGEST);
                    fprintf(stderr, "FAIL tick=%d collections-hash submit\n",
                            (int)tick_number);
                    goto fail;
                }
                tprof_end(TPROF_DIGEST);
                continue;
            }
            if (cfg.dump_dir[0] && cfg.dump_tick == tick_number) {
                char store[TR_TICK_TAPE_PATH];
                char saved_store[4096];
                if (join2(store, sizeof(store), cfg.dump_dir, "store") != 0) {
                    fprintf(stderr, "FAIL tick=%d dump store path\n",
                            (int)tick_number);
                    goto fail;
                }
                if (mkdir(cfg.dump_dir, 0755) != 0 && errno != EEXIST) {
                    fprintf(stderr, "FAIL tick=%d mkdir dump_dir\n",
                            (int)tick_number);
                    goto fail;
                }
                if (write_dump_chunks(&ck, store) != 0) {
                    fprintf(stderr, "FAIL tick=%d dump chunks\n",
                            (int)tick_number);
                    goto fail;
                }
                memcpy(saved_store, ck.chunk_store, sizeof(saved_store));
                memcpy(ck.chunk_store, store, strlen(store) + 1);
                err[0] = 0;
                rc = tr_tick_checkpoint_write_mutated(&ck, cfg.dump_dir,
                                                      &arena, err,
                                                      sizeof(err));
                memcpy(ck.chunk_store, saved_store, sizeof(ck.chunk_store));
                if (rc != TR_CK_OK) {
                    fprintf(stderr, "FAIL tick=%d dump rc=%d %s\n",
                            (int)tick_number, rc, err);
                    goto fail;
                }
                fprintf(stderr, "dumped tick=%d dir=%s digest=%s\n",
                        (int)tick_number, cfg.dump_dir, ck.root_hex);
            }
            if (strcmp(ck.root_hex, rec->digest) != 0) {
                char tick_dir[TR_TICK_TAPE_PATH];
                int sec;
                static const char *sec_names[8] = {
                    "identity", "tiles", "world_globals", "generation_globals",
                    "structures", "collections", "work", "random"
                };
                fprintf(stderr,
                        "FAIL tick=%d digest expected=%s actual=%s\n",
                        (int)tick_number, rec->digest, ck.root_hex);
                for (sec = 0; sec < 8; sec++)
                    fprintf(stderr, "section %s %s\n", sec_names[sec],
                            ck.section_hex[sec]);
                snprintf(tick_dir, sizeof(tick_dir), "%s/tick-%d",
                         cfg.tape_dir, (int)tick_number);
                if (!dir_exists(tick_dir)
                    && tick_number == meta.ticks)
                    snprintf(tick_dir, sizeof(tick_dir), "%s/final",
                             cfg.tape_dir);
                if (dir_exists(tick_dir))
                    compare_oracle_checkpoint(tick_dir, &ck);
                goto fail;
            }
        }
    }
    if (col_hash_drain_cmp(stderr) != 0)
        goto fail;

    elapsed = wall_seconds() - t0;
    tprof_dump(stderr);
    if (cfg.budget_s > 0.0 && elapsed > cfg.budget_s) {
        fprintf(stderr,
                "FAIL tape=%s ticks=%d wall_s=%.4f ticks_per_second=%.1f budget_s=%.4f\n",
                cfg.tape_dir, (int)run_ticks, elapsed,
                elapsed > 0.0 ? (double)run_ticks / elapsed : 0.0, cfg.budget_s);
        tr_tick_checkpoint_release(&ck);
        free(mem);
        free(sim);
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }
    perf_ctl("disable\n");
    if (cfg.bench == 2) {
        if (insn_fd >= 0) {
            ioctl(insn_fd, PERF_EVENT_IOC_DISABLE, 0);
            insn = insn_counter_read(insn_fd);
            close(insn_fd);
        }
        if (cyc_fd >= 0) {
            ioctl(cyc_fd, PERF_EVENT_IOC_DISABLE, 0);
            cyc = insn_counter_read(cyc_fd);
            close(cyc_fd);
        }
        printf("BENCH-UNVERIFIED tape=%s ticks=%d sim_s=%.4f "
               "sim_ticks_per_second=%.1f us_per_tick=%.2f "
               "insn_per_tick=%lld cycles_per_tick=%lld\n",
               cfg.tape_dir, (int)run_ticks, sim_s,
               sim_s > 0.0 ? (double)run_ticks / sim_s : 0.0,
               1e6 * sim_s / (double)run_ticks,
               insn >= 0 ? insn / (long long)run_ticks : -1LL,
               cyc >= 0 ? cyc / (long long)run_ticks : -1LL);
        tr_tick_checkpoint_release(&ck);
        free(mem);
        free(sim);
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_OK;
    }
    if (cfg.bench) {
        if (!meta.recs[run_ticks - 1].digest[0]) {
            fprintf(stderr, "FAIL bench last tick %d has no oracle digest\n",
                    (int)run_ticks);
            goto fail;
        }
        printf("BENCH tape=%s ticks=%d load_s=%.4f sim_s=%.4f "
               "sim_ticks_per_second=%.1f us_per_tick=%.2f wall_s=%.4f "
               "arena_mb=%.1f sim_mb=%.1f\n",
               cfg.tape_dir, (int)run_ticks, load_s, sim_s,
               sim_s > 0.0 ? (double)run_ticks / sim_s : 0.0,
               1e6 * sim_s / (double)run_ticks, elapsed,
               (double)arena.used / 1048576.0,
               (double)sizeof(*sim) / 1048576.0);
        worker_report(sim_s > 0.0 ? (double)run_ticks / sim_s : 0.0);
    }
    printf("PASS tape=%s ticks=%d wall_s=%.4f ticks_per_second=%.1f\n",
           cfg.tape_dir, (int)run_ticks, elapsed,
           elapsed > 0.0 ? (double)run_ticks / elapsed : 0.0);
    tr_tick_checkpoint_release(&ck);
    free(mem);
    free(sim);
    free(actions);
    free(meta.recs);
    return TR_TICK_TAPE_OK;

fail:
    {
        int ji;
        for (ji = 0; ji < COL_HASH_JOBS; ji++) {
            if (!g_col_jobs[ji].live)
                continue;
            close(g_col_jobs[ji].fd);
            (void)waitpid(g_col_jobs[ji].pid, NULL, 0);
            g_col_jobs[ji].live = 0;
        }
        g_col_njobs = 0;
    }
    worker_report(-1.0);
    elapsed = wall_seconds() - t0;
    fprintf(stderr, "tape_wall_s=%.4f\n", elapsed);
    tr_tick_checkpoint_release(&ck);
    free(mem);
    free(sim);
    free(actions);
    free(meta.recs);
    return TR_TICK_TAPE_FAIL;
}
