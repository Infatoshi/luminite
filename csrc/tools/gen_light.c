/* gen_light.c: standalone C11 port of the 4 Python lighting generators in
 * csrc/tools/light/ (gen_set_back_color.py, gen_proj_light.py,
 * gen_item_light.py, gen_tile_light.py).
 *
 * Subcommands:
 *   gen_light set-back-color --cs PATH --layout PATH --out PATH [--first-line N]
 *   gen_light proj-light     --cs PATH --layout PATH --out PATH [--first-line N]
 *   gen_light item-light     --cs PATH --layout PATH --out PATH [--first-line N]
 *   gen_light tile-light     --cs PATH --layout PATH --out PATH
 */
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void die(const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "FAIL gen_light: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) die("out of memory");
    return p;
}

static void *xrealloc(void *p, size_t n)
{
    void *q = realloc(p, n ? n : 1);
    if (!q) die("out of memory");
    return q;
}

static char *xstrndup(const char *s, size_t n)
{
    char *p = (char *)xmalloc(n + 1);
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

static char *xstrdup(const char *s)
{
    return xstrndup(s, strlen(s));
}

/* ---------- Growable string buffer ---------- */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} sb_t;

static void sb_init(sb_t *b)
{
    b->cap = 256;
    b->len = 0;
    b->data = (char *)xmalloc(b->cap);
    b->data[0] = '\0';
}

static void sb_free(sb_t *b)
{
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static void sb_reserve(sb_t *b, size_t extra)
{
    if (b->len + extra + 1 <= b->cap) return;
    size_t ncap = b->cap ? b->cap : 256;
    while (ncap < b->len + extra + 1) ncap *= 2;
    b->data = (char *)xrealloc(b->data, ncap);
    b->cap = ncap;
}

static void sb_putc(sb_t *b, char c)
{
    sb_reserve(b, 1);
    b->data[b->len++] = c;
    b->data[b->len] = '\0';
}

static void sb_putn(sb_t *b, const char *s, size_t n)
{
    if (n == 0) return;
    sb_reserve(b, n);
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void sb_puts(sb_t *b, const char *s)
{
    sb_putn(b, s, strlen(s));
}

static void sb_printf(sb_t *b, const char *fmt, ...)
{
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) {
        va_end(ap2);
        die("vsnprintf failed");
    }
    sb_reserve(b, (size_t)n);
    vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    b->len += (size_t)n;
}

static char *sb_take(sb_t *b)
{
    char *s = b->data;
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    return s;
}

/* ---------- File I/O ---------- */

static char *read_file_text(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) die("cannot open %s: %s", path, strerror(errno));
    if (fseek(f, 0, SEEK_END) != 0) die("seek failed on %s", path);
    long sz = ftell(f);
    if (sz < 0) die("tell failed on %s", path);
    rewind(f);
    char *raw = (char *)xmalloc((size_t)sz + 1);
    if (sz > 0 && fread(raw, 1, (size_t)sz, f) != (size_t)sz)
        die("short read on %s", path);
    fclose(f);
    /* Universal newline normalization matching Python open().read() */
    size_t w = 0;
    for (size_t i = 0; i < (size_t)sz; i++) {
        if (raw[i] == '\r') {
            if (i + 1 < (size_t)sz && raw[i + 1] == '\n') continue;
            raw[w++] = '\n';
        } else {
            raw[w++] = raw[i];
        }
    }
    raw[w] = '\0';
    if (out_len) *out_len = w;
    return raw;
}

typedef struct {
    char *buf;
    char **lines;
    size_t n;
} lines_t;

static void read_lines(const char *path, lines_t *out)
{
    size_t len = 0;
    char *buf = read_file_text(path, &len);
    size_t cap = 1024, n = 0;
    char **arr = (char **)xmalloc(cap * sizeof(char *));
    char *p = buf;
    for (;;) {
        if (n == cap) {
            cap *= 2;
            arr = (char **)xrealloc(arr, cap * sizeof(char *));
        }
        arr[n++] = p;
        char *nl = strchr(p, '\n');
        if (!nl) break;
        *nl = '\0';
        p = nl + 1;
    }
    out->buf = buf;
    out->lines = arr;
    out->n = n;
}

static void free_lines(lines_t *ls)
{
    free(ls->lines);
    free(ls->buf);
    ls->lines = NULL;
    ls->buf = NULL;
    ls->n = 0;
}

static void write_file_out(const char *path, const char *data, size_t len)
{
    if (strcmp(path, "-") == 0) {
        if (len > 0 && fwrite(data, 1, len, stdout) != len)
            die("write to stdout failed");
        return;
    }
    FILE *ex = fopen(path, "rb");
    if (ex) {
        if (fseek(ex, 0, SEEK_END) == 0) {
            long n = ftell(ex);
            if (n == (long)len) {
                rewind(ex);
                char *eb = (char *)xmalloc(len + 1);
                if ((len == 0 || fread(eb, 1, len, ex) == len) &&
                    memcmp(eb, data, len) == 0) {
                    free(eb);
                    fclose(ex);
                    return;
                }
                free(eb);
            }
        }
        fclose(ex);
    }
    FILE *f = fopen(path, "wb");
    if (!f) die("cannot write %s: %s", path, strerror(errno));
    if (len > 0 && fwrite(data, 1, len, f) != len) {
        fclose(f);
        die("short write on %s", path);
    }
    if (fclose(f) != 0) die("close failed on %s", path);
}

/* ---------- Character and string helpers ---------- */

static int is_word(unsigned char c)
{
    return isalnum(c) || c == '_';
}

static int is_ws(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static size_t leading_ws_len(const char *s)
{
    size_t i = 0;
    while (s[i] && is_ws((unsigned char)s[i])) i++;
    return i;
}

static int is_blank_line(const char *s)
{
    return s[leading_ws_len(s)] == '\0';
}

static int stripped_eq(const char *s, const char *lit)
{
    size_t a = leading_ws_len(s);
    size_t b = strlen(s);
    while (b > a && is_ws((unsigned char)s[b - 1])) b--;
    size_t ll = strlen(lit);
    return (b - a == ll) && memcmp(s + a, lit, ll) == 0;
}

static char *replace_all_lit(char *s, const char *from, const char *to)
{
    size_t flen = strlen(from);
    size_t tlen = strlen(to);
    if (flen == 0 || !strstr(s, from)) return s;
    sb_t out;
    sb_init(&out);
    const char *p = s;
    for (;;) {
        const char *m = strstr(p, from);
        if (!m) {
            sb_puts(&out, p);
            break;
        }
        sb_putn(&out, p, (size_t)(m - p));
        sb_putn(&out, to, tlen);
        p = m + flen;
    }
    free(s);
    return sb_take(&out);
}

static char *expand_tabs(char *s)
{
    return replace_all_lit(s, "\t", "    ");
}

/* Replace \b<word>\b -> <repl> */
static char *replace_word(char *s, const char *word, const char *repl)
{
    size_t wlen = strlen(word);
    sb_t out;
    sb_init(&out);
    size_t len = strlen(s);
    size_t i = 0;
    while (i < len) {
        if (i + wlen <= len && memcmp(s + i, word, wlen) == 0 &&
            (i == 0 || !is_word((unsigned char)s[i - 1])) &&
            (i + wlen == len || !is_word((unsigned char)s[i + wlen]))) {
            sb_puts(&out, repl);
            i += wlen;
        } else {
            sb_putc(&out, s[i++]);
        }
    }
    free(s);
    return sb_take(&out);
}

/* Replace (?<![\w.>])<word>\b -> <repl> */
static char *replace_bare_ident(char *s, const char *word, const char *repl)
{
    size_t wlen = strlen(word);
    sb_t out;
    sb_init(&out);
    size_t len = strlen(s);
    size_t i = 0;
    while (i < len) {
        if (i + wlen <= len && memcmp(s + i, word, wlen) == 0 &&
            (i == 0 || (!is_word((unsigned char)s[i - 1]) &&
                        s[i - 1] != '.' && s[i - 1] != '>')) &&
            (i + wlen == len || !is_word((unsigned char)s[i + wlen]))) {
            sb_puts(&out, repl);
            i += wlen;
        } else {
            sb_putc(&out, s[i++]);
        }
    }
    free(s);
    return sb_take(&out);
}

/* Replace (?<![\w.])(\d+)f\b -> \1.0f */
static char *replace_int_float_lit(char *s)
{
    sb_t out;
    sb_init(&out);
    size_t len = strlen(s);
    size_t i = 0;
    while (i < len) {
        if (isdigit((unsigned char)s[i]) &&
            (i == 0 || (!is_word((unsigned char)s[i - 1]) && s[i - 1] != '.'))) {
            size_t j = i;
            while (j < len && isdigit((unsigned char)s[j])) j++;
            if (j < len && s[j] == 'f' &&
                (j + 1 == len || !is_word((unsigned char)s[j + 1]))) {
                sb_putn(&out, s + i, j - i);
                sb_puts(&out, ".0f");
                i = j + 1;
                continue;
            }
        }
        sb_putc(&out, s[i++]);
    }
    free(s);
    return sb_take(&out);
}

/* Replace ^(\s*(case [^:]+|default):)\s*$ -> \1; */
static char *replace_empty_case_label(char *s)
{
    size_t len = strlen(s);
    size_t i = leading_ws_len(s);
    size_t colon = 0;
    if (strncmp(s + i, "case ", 5) == 0) {
        size_t j = i + 5;
        if (j >= len || s[j] == ':') return s;
        while (j < len && s[j] != ':') j++;
        if (j >= len) return s;
        colon = j;
    } else if (strncmp(s + i, "default:", 8) == 0) {
        colon = i + 7;
    } else {
        return s;
    }
    for (size_t k = colon + 1; k < len; k++) {
        if (!is_ws((unsigned char)s[k])) return s;
    }
    sb_t out;
    sb_init(&out);
    sb_putn(&out, s, colon + 1);
    sb_putc(&out, ';');
    free(s);
    return sb_take(&out);
}

/* ---------- Main.* layout map ---------- */

typedef struct {
    char *cs_name;
    char *c_name;
} main_entry_t;

typedef struct {
    main_entry_t *items;
    size_t n;
    size_t cap;
} main_map_t;

static void main_map_init(main_map_t *m)
{
    m->items = NULL;
    m->n = 0;
    m->cap = 0;
}

static void main_map_free(main_map_t *m)
{
    for (size_t i = 0; i < m->n; i++) {
        free(m->items[i].cs_name);
        free(m->items[i].c_name);
    }
    free(m->items);
    m->items = NULL;
    m->n = 0;
    m->cap = 0;
}

static const char *main_map_get(const main_map_t *m, const char *cs_name, size_t cs_len)
{
    for (size_t i = 0; i < m->n; i++) {
        if (strlen(m->items[i].cs_name) == cs_len &&
            memcmp(m->items[i].cs_name, cs_name, cs_len) == 0) {
            return m->items[i].c_name;
        }
    }
    return NULL;
}

static void main_map_setdefault(main_map_t *m, const char *cs_name, size_t cs_len,
                                const char *c_name, size_t c_len)
{
    if (main_map_get(m, cs_name, cs_len)) return;
    if (m->n == m->cap) {
        m->cap = m->cap ? m->cap * 2 : 256;
        m->items = (main_entry_t *)xrealloc(m->items, m->cap * sizeof(main_entry_t));
    }
    m->items[m->n].cs_name = xstrndup(cs_name, cs_len);
    m->items[m->n].c_name = xstrndup(c_name, c_len);
    m->n++;
}

/* Parse: \b(\w+);\s*\/\* Main\.(\w+) \*\/ */
static void load_main_map(const char *layout_path, main_map_t *m)
{
    size_t len = 0;
    char *buf = read_file_text(layout_path, &len);
    const char *needle = "/* Main.";
    size_t nlen = strlen(needle);
    const char *p = buf;
    while ((p = strstr(p, needle)) != NULL) {
        const char *cs_start = p + nlen;
        const char *cs_end = cs_start;
        while (*cs_end && is_word((unsigned char)*cs_end)) cs_end++;
        if (cs_end > cs_start && strncmp(cs_end, " */", 3) == 0) {
            /* Walk backward over whitespace to ';' and preceding identifier */
            const char *q = p;
            while (q > buf && is_ws((unsigned char)q[-1])) q--;
            if (q > buf && q[-1] == ';') {
                const char *id_end = q - 1;
                const char *id_start = id_end;
                while (id_start > buf && is_word((unsigned char)id_start[-1])) id_start--;
                if (id_end > id_start) {
                    main_map_setdefault(m, cs_start, (size_t)(cs_end - cs_start),
                                        id_start, (size_t)(id_end - id_start));
                }
            }
        }
        p += nlen;
    }
    free(buf);
}

/* Replace Main.(\w+) -> MW-><mapped> or <missing_prefix><name> */
static char *replace_main_dot(char *s, const main_map_t *m, const char *missing_prefix)
{
    sb_t out;
    sb_init(&out);
    size_t len = strlen(s);
    size_t i = 0;
    while (i < len) {
        if (i + 5 < len && memcmp(s + i, "Main.", 5) == 0 &&
            is_word((unsigned char)s[i + 5])) {
            size_t j = i + 5;
            while (j < len && is_word((unsigned char)s[j])) j++;
            const char *mapped = main_map_get(m, s + i + 5, j - (i + 5));
            if (mapped) {
                sb_puts(&out, "MW->");
                sb_puts(&out, mapped);
            } else {
                sb_puts(&out, missing_prefix);
                sb_putn(&out, s + i + 5, j - (i + 5));
            }
            i = j;
        } else {
            sb_putc(&out, s[i++]);
        }
    }
    free(s);
    return sb_take(&out);
}

/* Replace Main.rand.Next(\d+, \d+) -> tr_rng_next_range(&sim->main_rand, \1, \2, <ln>u) */
static char *replace_main_rand_next_range(char *s, int ln)
{
    const char *pat = "Main.rand.Next(";
    size_t plen = strlen(pat);
    if (!strstr(s, pat)) return s;
    sb_t out;
    sb_init(&out);
    size_t len = strlen(s);
    size_t i = 0;
    while (i < len) {
        if (i + plen < len && memcmp(s + i, pat, plen) == 0) {
            size_t a0 = i + plen;
            size_t a1 = a0;
            while (a1 < len && isdigit((unsigned char)s[a1])) a1++;
            if (a1 > a0 && a1 + 2 < len && s[a1] == ',' && s[a1 + 1] == ' ') {
                size_t b0 = a1 + 2;
                size_t b1 = b0;
                while (b1 < len && isdigit((unsigned char)s[b1])) b1++;
                if (b1 > b0 && b1 < len && s[b1] == ')') {
                    sb_puts(&out, "tr_rng_next_range(&sim->main_rand, ");
                    sb_putn(&out, s + a0, a1 - a0);
                    sb_puts(&out, ", ");
                    sb_putn(&out, s + b0, b1 - b0);
                    sb_printf(&out, ", %du)", ln);
                    i = b1 + 1;
                    continue;
                }
            }
        }
        sb_putc(&out, s[i++]);
    }
    free(s);
    return sb_take(&out);
}

/* Replace Main.rand.Next(\d+) -> tr_rng_next_max(&sim->main_rand, \1, <ln>u) */
static char *replace_main_rand_next_max(char *s, int ln)
{
    const char *pat = "Main.rand.Next(";
    size_t plen = strlen(pat);
    if (!strstr(s, pat)) return s;
    sb_t out;
    sb_init(&out);
    size_t len = strlen(s);
    size_t i = 0;
    while (i < len) {
        if (i + plen < len && memcmp(s + i, pat, plen) == 0) {
            size_t a0 = i + plen;
            size_t a1 = a0;
            while (a1 < len && isdigit((unsigned char)s[a1])) a1++;
            if (a1 > a0 && a1 < len && s[a1] == ')') {
                sb_puts(&out, "tr_rng_next_max(&sim->main_rand, ");
                sb_putn(&out, s + a0, a1 - a0);
                sb_printf(&out, ", %du)", ln);
                i = a1 + 1;
                continue;
            }
        }
        sb_putc(&out, s[i++]);
    }
    free(s);
    return sb_take(&out);
}

static size_t find_method_line(const lines_t *ls, const char *sig)
{
    for (size_t i = 0; i < ls->n; i++) {
        if (strstr(ls->lines[i], sig)) return i;
    }
    die("method signature not found: %s", sig);
    return 0;
}

/* ==========================================================================
 * 1. set-back-color (gen_set_back_color.py)
 * ========================================================================== */

static const char *const SB_BARE[] = {
    "time", "dayTime", "cloudAlpha", "atmo", "remixWorld", "gameMenu",
    "lightning", "eclipse", "eclipseLight", "dontStarveWorld", "ColorOfTheSkies"
};

static const char *const SB_PHASES[] = {
    "Full", "ThreeQuartersAtLeft", "HalfAtLeft", "QuarterAtLeft",
    "Empty", "QuarterAtRight", "HalfAtRight", "ThreeQuartersAtRight"
};

static char *sb_tr_line(const char *line, int ln, const main_map_t *mm)
{
    char *s = xstrdup(line);

    /* Microsoft.Xna.Framework.Color.White -> SB_WHITE */
    s = replace_all_lit(s, "Microsoft.Xna.Framework.Color.White", "SB_WHITE");

    /* Microsoft.Xna.Framework.Color (\w+) = -> tr_tick_color_t \1 = */
    {
        const char *pat = "Microsoft.Xna.Framework.Color ";
        size_t plen = strlen(pat);
        if (strstr(s, pat)) {
            sb_t out;
            sb_init(&out);
            size_t len = strlen(s), i = 0;
            while (i < len) {
                if (i + plen < len && memcmp(s + i, pat, plen) == 0 &&
                    is_word((unsigned char)s[i + plen])) {
                    size_t w0 = i + plen, w1 = w0;
                    while (w1 < len && is_word((unsigned char)s[w1])) w1++;
                    if (w1 + 2 <= len && memcmp(s + w1, " =", 2) == 0) {
                        sb_puts(&out, "tr_tick_color_t ");
                        sb_putn(&out, s + w0, w1 - w0);
                        sb_puts(&out, " =");
                        i = w1 + 2;
                        continue;
                    }
                }
                sb_putc(&out, s[i++]);
            }
            free(s);
            s = sb_take(&out);
        }
    }

    /* DontStarveSeed.\w+\([^;]*\); -> SB_DONT_STARVE(%d); */
    {
        const char *pat = "DontStarveSeed.";
        size_t plen = strlen(pat);
        if (strstr(s, pat)) {
            sb_t out;
            sb_init(&out);
            size_t len = strlen(s), i = 0;
            while (i < len) {
                if (i + plen < len && memcmp(s + i, pat, plen) == 0 &&
                    is_word((unsigned char)s[i + plen])) {
                    size_t j = i + plen;
                    while (j < len && is_word((unsigned char)s[j])) j++;
                    if (j < len && s[j] == '(') {
                        size_t k = j + 1;
                        while (k < len && s[k] != ';') k++;
                        if (k < len && k > j + 1 && s[k - 1] == ')') {
                            sb_printf(&out, "SB_DONT_STARVE(%d);", ln);
                            i = k + 1;
                            continue;
                        }
                    }
                }
                sb_putc(&out, s[i++]);
            }
            free(s);
            s = sb_take(&out);
        }
    }

    /* switch (GetMoonPhase()) -> switch (MW->moon_phase) */
    s = replace_all_lit(s, "switch (GetMoonPhase())", "switch (MW->moon_phase)");

    /* case MoonPhase.(\w+): -> case %d: */
    {
        const char *pat = "case MoonPhase.";
        size_t plen = strlen(pat);
        if (strstr(s, pat)) {
            sb_t out;
            sb_init(&out);
            size_t len = strlen(s), i = 0;
            while (i < len) {
                if (i + plen < len && memcmp(s + i, pat, plen) == 0 &&
                    is_word((unsigned char)s[i + plen])) {
                    size_t w0 = i + plen, w1 = w0;
                    while (w1 < len && is_word((unsigned char)s[w1])) w1++;
                    if (w1 < len && s[w1] == ':') {
                        int idx = -1;
                        for (size_t p = 0; p < sizeof(SB_PHASES) / sizeof(SB_PHASES[0]); p++) {
                            if (strlen(SB_PHASES[p]) == w1 - w0 &&
                                memcmp(SB_PHASES[p], s + w0, w1 - w0) == 0) {
                                idx = (int)p;
                                break;
                            }
                        }
                        if (idx < 0) die("unknown MoonPhase at line %d", ln);
                        sb_printf(&out, "case %d:", idx);
                        i = w1 + 1;
                        continue;
                    }
                }
                sb_putc(&out, s[i++]);
            }
            free(s);
            s = sb_take(&out);
        }
    }

    s = replace_all_lit(s, "Lighting.NotRetro", "1");
    s = replace_all_lit(s, "byte.MaxValue", "255");
    s = replace_all_lit(s, "WorldGen.remixWorldGen", "MW->world_gen_remix_world_gen");
    s = replace_all_lit(s, "MathHelper.Lerp(", "sb_lerp(");

    /* \b(\w+)\.([RGB])\b -> \1.<lower(\2)> */
    {
        sb_t out;
        sb_init(&out);
        size_t len = strlen(s), i = 0;
        while (i < len) {
            if (is_word((unsigned char)s[i]) &&
                (i == 0 || !is_word((unsigned char)s[i - 1]))) {
                size_t j = i;
                while (j < len && is_word((unsigned char)s[j])) j++;
                if (j + 1 < len && s[j] == '.' &&
                    (s[j + 1] == 'R' || s[j + 1] == 'G' || s[j + 1] == 'B') &&
                    (j + 2 == len || !is_word((unsigned char)s[j + 2]))) {
                    sb_putn(&out, s + i, j - i);
                    sb_putc(&out, '.');
                    sb_putc(&out, (char)tolower((unsigned char)s[j + 1]));
                    i = j + 2;
                    continue;
                }
            }
            sb_putc(&out, s[i++]);
        }
        free(s);
        s = sb_take(&out);
    }

    /* \binfo\.(\w+) -> info->\1 */
    {
        sb_t out;
        sb_init(&out);
        size_t len = strlen(s), i = 0;
        while (i < len) {
            if (i + 5 < len && memcmp(s + i, "info.", 5) == 0 &&
                (i == 0 || !is_word((unsigned char)s[i - 1])) &&
                is_word((unsigned char)s[i + 5])) {
                size_t j = i + 5;
                while (j < len && is_word((unsigned char)s[j])) j++;
                sb_puts(&out, "info->");
                sb_putn(&out, s + i + 5, j - (i + 5));
                i = j;
                continue;
            }
            sb_putc(&out, s[i++]);
        }
        free(s);
        s = sb_take(&out);
    }

    /* (byte) -> (uint8_t)(int32_t) */
    s = replace_all_lit(s, "(byte)", "(uint8_t)(int32_t)");

    /* ^(\s*)byte (\w+) -> \1uint8_t \2 */
    {
        size_t ws = leading_ws_len(s);
        if (strncmp(s + ws, "byte ", 5) == 0 && is_word((unsigned char)s[ws + 5])) {
            sb_t out;
            sb_init(&out);
            sb_putn(&out, s, ws);
            sb_puts(&out, "uint8_t ");
            sb_puts(&out, s + ws + 5);
            free(s);
            s = sb_take(&out);
        }
    }

    /* \bbool\b -> int */
    s = replace_word(s, "bool", "int");

    /* BARE Main statics */
    for (size_t b = 0; b < sizeof(SB_BARE) / sizeof(SB_BARE[0]); b++) {
        const char *mapped = main_map_get(mm, SB_BARE[b], strlen(SB_BARE[b]));
        if (!mapped) die("layout missing Main.%s", SB_BARE[b]);
        sb_t repl;
        sb_init(&repl);
        sb_puts(&repl, "MW->");
        sb_puts(&repl, mapped);
        s = replace_bare_ident(s, SB_BARE[b], repl.data);
        sb_free(&repl);
    }

    s = replace_int_float_lit(s);
    s = expand_tabs(s);
    return s;
}

static void run_set_back_color(const char *cs_path, const char *layout_path,
                               const char *out_path, int has_first_line, int first_line)
{
    lines_t ls;
    read_lines(cs_path, &ls);
    main_map_t mm;
    main_map_init(&mm);
    load_main_map(layout_path, &mm);

    size_t start = find_method_line(&ls, "void SetBackColor(");
    int first = has_first_line ? first_line : (int)(start + 1);

    sb_t out;
    sb_init(&out);
    sb_printf(&out,
        "/* Generated by tools/light/gen_set_back_color.py from Main.SetBackColor (Main.cs:%d). Do not edit. */\n"
        "static int set_back_color(tr_tick_sim_t *sim, const sb_info_t *info)\n"
        "{\n"
        "    tr_tick_world_t *MW = &sim->world;\n"
        "    tr_tick_color_t sunColor, moonColor;\n",
        first);

    size_t body_start = start + 2;
    for (size_t i = 0; body_start + i < ls.n; i++) {
        const char *l = ls.lines[body_start + i];
        if (strncmp(l, "\t}", 2) == 0) break;
        char *t = sb_tr_line(l, first + 2 + (int)i, &mm);
        sb_puts(&out, t);
        sb_putc(&out, '\n');
        free(t);
    }

    sb_puts(&out, "    return TR_TICK_OK;\n}\n");
    write_file_out(out_path, out.data, out.len);

    sb_free(&out);
    main_map_free(&mm);
    free_lines(&ls);
}

/* ==========================================================================
 * 2. proj-light (gen_proj_light.py)
 * ========================================================================== */

static char *pl_tr_line(const char *line, int ln, const main_map_t *mm)
{
    if (strstr(line, "Vector3 rgb = ")) {
        sb_t out;
        sb_init(&out);
        sb_putn(&out, line, leading_ws_len(line));
        sb_printf(&out, "PL_SPREAD(num, num2, num3); /* Projectile.cs:%d-%d */", ln, ln + 5);
        return expand_tabs(sb_take(&out));
    }
    if (strstr(line, "PlotTileArea") || strstr(line, "DelegateMethods") ||
        strstr(line, "ToTileCoordinates") || strstr(line, "AddLight(base.Center, rgb)")) {
        return NULL;
    }

    char *s = xstrdup(line);
    if (strstr(s, "Lighting.AddLight((int)((position.X + (float)(width / 2)) / 16f), "
                  "(int)((position.Y + (float)(height / 2)) / 16f), ")) {
        s = replace_all_lit(s,
            "Lighting.AddLight((int)((position.X + (float)(width / 2)) / 16f), "
            "(int)((position.Y + (float)(height / 2)) / 16f), ",
            "PL_ADD(");
        sb_t tagged;
        sb_init(&tagged);
        sb_puts(&tagged, s);
        sb_printf(&tagged, " /* Projectile.cs:%d */", ln);
        free(s);
        s = sb_take(&tagged);
    }
    s = replace_main_rand_next_range(s, ln);

    /* \blocalAI\[ -> pr->local_ai[ */
    {
        sb_t out;
        sb_init(&out);
        size_t len = strlen(s), i = 0;
        while (i < len) {
            if (i + 8 <= len && memcmp(s + i, "localAI[", 8) == 0 &&
                (i == 0 || !is_word((unsigned char)s[i - 1]))) {
                sb_puts(&out, "pr->local_ai[");
                i += 8;
            } else {
                sb_putc(&out, s[i++]);
            }
        }
        free(s);
        s = sb_take(&out);
    }

    /* (?<![\w.>])ai\[ -> pr->ai[ */
    {
        sb_t out;
        sb_init(&out);
        size_t len = strlen(s), i = 0;
        while (i < len) {
            if (i + 3 <= len && memcmp(s + i, "ai[", 3) == 0 &&
                (i == 0 || (!is_word((unsigned char)s[i - 1]) &&
                            s[i - 1] != '.' && s[i - 1] != '>'))) {
                sb_puts(&out, "pr->ai[");
                i += 3;
            } else {
                sb_putc(&out, s[i++]);
            }
        }
        free(s);
        s = sb_take(&out);
    }

    /* (?<![\w.>])(light|type|alpha)\b -> pr->\1 */
    s = replace_bare_ident(s, "light", "pr->light");
    s = replace_bare_ident(s, "type", "pr->type");
    s = replace_bare_ident(s, "alpha", "pr->alpha");

    s = replace_main_dot(s, mm, "PL_MISSING_Main_");
    s = replace_int_float_lit(s);
    s = replace_empty_case_label(s);
    s = expand_tabs(s);
    return s;
}

static void run_proj_light(const char *cs_path, const char *layout_path,
                           const char *out_path, int has_first_line, int first_line)
{
    lines_t ls;
    read_lines(cs_path, &ls);
    main_map_t mm;
    main_map_init(&mm);
    load_main_map(layout_path, &mm);

    size_t start = find_method_line(&ls, "void ProjLight(");
    int first = has_first_line ? first_line : (int)(start + 1);

    sb_t body;
    sb_init(&body);
    int skip = -1;
    int first_out = 1;

    size_t body_start = start + 2;
    for (size_t i = 0; body_start + i < ls.n; i++) {
        const char *l = ls.lines[body_start + i];
        if (strncmp(l, "\t}", 2) == 0) break;
        char *t = pl_tr_line(l, first + 2 + (int)i, &mm);
        if (!t) continue;
        int ind = (int)leading_ws_len(t);
        if (skip >= 0) {
            if (is_blank_line(t) || ind >= skip) {
                free(t);
                continue;
            }
            skip = -1;
        }
        if (!first_out) sb_putc(&body, '\n');
        first_out = 0;
        sb_puts(&body, t);
        if (strstr(t, "PL_UNIMP(")) skip = ind;
        free(t);
    }

    char *body_str = replace_all_lit(sb_take(&body), "return;", "return TR_TICK_OK;");

    sb_t out;
    sb_init(&out);
    sb_printf(&out,
        "/* Generated by tools/light/gen_proj_light.py from Projectile.ProjLight (Projectile.cs:%d). Do not edit. */\n"
        "static int proj_light(tr_tick_sim_t *sim, tr_tick_projectile_t *pr)\n"
        "{\n"
        "    tr_tick_world_t *MW = &sim->world;\n"
        "    int rc = TR_TICK_OK;\n",
        first);
    sb_puts(&out, body_str);
    sb_puts(&out, "\n    return rc;\n}\n");
    free(body_str);

    write_file_out(out_path, out.data, out.len);
    sb_free(&out);
    main_map_free(&mm);
    free_lines(&ls);
}

/* ==========================================================================
 * 3. item-light (gen_item_light.py)
 * ========================================================================== */

static char *il_tr_line(const char *line, int ln, const main_map_t *mm)
{
    if (strstr(line, "Dust.") || strstr(line, "Main.dust")) {
        sb_t out;
        sb_init(&out);
        sb_putn(&out, line, leading_ws_len(line));
        sb_printf(&out, "LV_UNIMP(\"item visual dust Item.cs:%d\");", ln);
        return expand_tabs(sb_take(&out));
    }

    char *s = xstrdup(line);
    s = replace_all_lit(s,
        "Lighting.AddLight((int)((position.X + (float)(width / 2)) / 16f), "
        "(int)((position.Y + (float)(height / 2)) / 16f), ",
        "LV_ADD(LV_I_HALF, LV_J_HALF, ");
    s = replace_all_lit(s,
        "Lighting.AddLight((int)((position.X + (float)width) / 16f), "
        "(int)((position.Y + (float)(height / 2)) / 16f), ",
        "LV_ADD(LV_I_WIDTH, LV_J_HALF, ");
    s = replace_all_lit(s,
        "Lighting.AddLight((int)base.Center.X / 16, (int)base.Center.Y / 16, ",
        "LV_ADD((int32_t)LV_CX / 16, (int32_t)LV_CY / 16, ");

    /* Lighting.AddLight(base.Center, new Vector3(([^)]*)) * ([^)]+)); */
    {
        const char *pat = "Lighting.AddLight(base.Center, new Vector3(";
        const char *m = strstr(s, pat);
        if (m) {
            const char *v0 = m + strlen(pat);
            const char *v1 = strchr(v0, ')');
            if (v1 && strncmp(v1, ") * ", 4) == 0) {
                const char *k0 = v1 + 4;
                const char *k1 = strchr(k0, ')');
                if (k1 && k1 > k0 && k1[1] == ';') {
                    /* Split v0..v1 by ',' into 3 trimmed args */
                    const char *c1 = (const char *)memchr(v0, ',', (size_t)(v1 - v0));
                    const char *c2 = c1 ? (const char *)memchr(c1 + 1, ',', (size_t)(v1 - (c1 + 1))) : NULL;
                    if (c1 && c2) {
                        const char *p0 = v0, *e0 = c1;
                        const char *p1 = c1 + 1, *e1 = c2;
                        const char *p2 = c2 + 1, *e2 = v1;
                        while (p0 < e0 && is_ws((unsigned char)*p0)) p0++;
                        while (e0 > p0 && is_ws((unsigned char)e0[-1])) e0--;
                        while (p1 < e1 && is_ws((unsigned char)*p1)) p1++;
                        while (e1 > p1 && is_ws((unsigned char)e1[-1])) e1--;
                        while (p2 < e2 && is_ws((unsigned char)*p2)) p2++;
                        while (e2 > p2 && is_ws((unsigned char)e2[-1])) e2--;

                        sb_t out;
                        sb_init(&out);
                        sb_putn(&out, s, (size_t)(m - s));
                        sb_puts(&out, "LV_ADD_POS(");
                        sb_putn(&out, p0, (size_t)(e0 - p0));
                        sb_puts(&out, " * ");
                        sb_putn(&out, k0, (size_t)(k1 - k0));
                        sb_puts(&out, ", ");
                        sb_putn(&out, p1, (size_t)(e1 - p1));
                        sb_puts(&out, " * ");
                        sb_putn(&out, k0, (size_t)(k1 - k0));
                        sb_puts(&out, ", ");
                        sb_putn(&out, p2, (size_t)(e2 - p2));
                        sb_puts(&out, " * ");
                        sb_putn(&out, k0, (size_t)(k1 - k0));
                        sb_puts(&out, ");");
                        sb_puts(&out, k1 + 2);
                        free(s);
                        s = sb_take(&out);
                    }
                }
            }
        }
    }

    /* Lighting.AddLight(base.Center, (\w+)); -> LV_ADD_TORCH_POS(\1); */
    {
        const char *pat = "Lighting.AddLight(base.Center, ";
        size_t plen = strlen(pat);
        if (strstr(s, pat)) {
            sb_t out;
            sb_init(&out);
            size_t len = strlen(s), i = 0;
            while (i < len) {
                if (i + plen < len && memcmp(s + i, pat, plen) == 0 &&
                    is_word((unsigned char)s[i + plen])) {
                    size_t w0 = i + plen, w1 = w0;
                    while (w1 < len && is_word((unsigned char)s[w1])) w1++;
                    if (w1 + 2 <= len && s[w1] == ')' && s[w1 + 1] == ';') {
                        sb_puts(&out, "LV_ADD_TORCH_POS(");
                        sb_putn(&out, s + w0, w1 - w0);
                        sb_puts(&out, ");");
                        i = w1 + 2;
                        continue;
                    }
                }
                sb_putc(&out, s[i++]);
            }
            free(s);
            s = sb_take(&out);
        }
    }

    s = replace_all_lit(s, "Lighting.AddLight(base.Center, ", "LV_ADD_POS(");
    s = replace_main_rand_next_range(s, ln);
    s = replace_main_rand_next_max(s, ln);
    s = replace_word(s, "type", "it->type");

    /* ItemID.Sets.(\w+)[it->type] -> tr_item_sets_<snake>(it->type) */
    {
        const char *pat = "ItemID.Sets.";
        size_t plen = strlen(pat);
        const char *suf = "[it->type]";
        size_t slen = strlen(suf);
        if (strstr(s, pat)) {
            sb_t out;
            sb_init(&out);
            size_t len = strlen(s), i = 0;
            while (i < len) {
                if (i + plen < len && memcmp(s + i, pat, plen) == 0 &&
                    is_word((unsigned char)s[i + plen])) {
                    size_t w0 = i + plen, w1 = w0;
                    while (w1 < len && is_word((unsigned char)s[w1])) w1++;
                    if (w1 + slen <= len && memcmp(s + w1, suf, slen) == 0) {
                        sb_puts(&out, "tr_item_sets_");
                        for (size_t k = w0; k < w1; k++) {
                            unsigned char c = (unsigned char)s[k];
                            if (k > w0 && isupper(c)) sb_putc(&out, '_');
                            sb_putc(&out, (char)tolower(c));
                        }
                        sb_puts(&out, "(it->type)");
                        i = w1 + slen;
                        continue;
                    }
                }
                sb_putc(&out, s[i++]);
            }
            free(s);
            s = sb_take(&out);
        }
    }

    s = replace_word(s, "wet", "it->wet");
    s = replace_word(s, "createTile", "it->create_tile");
    s = replace_word(s, "placeStyle", "it->place_style");
    s = replace_word(s, "timeSinceItemSpawned", "it->time_since_item_spawned");
    s = replace_main_dot(s, mm, "LV_MISSING_Main_");
    s = replace_int_float_lit(s);
    s = replace_word(s, "bool", "int");
    s = expand_tabs(s);
    return s;
}

static char *patch_fallen_star(char *text, int first)
{
    char needle[128];
    snprintf(needle, sizeof(needle),
             "LV_UNIMP(\"item visual dust Item.cs:%d\");", first + 327);
    const char *m = strstr(text, needle);
    if (!m) return text;

    /* Find start of the LV_UNIMP line, then previous line */
    const char *l2_start = m;
    while (l2_start > text && l2_start[-1] != '\n') l2_start--;
    if (l2_start == text) return text;
    /* Verify only spaces before LV_UNIMP */
    for (const char *p = l2_start; p < m; p++) {
        if (*p != ' ') return text;
    }
    /* Previous line: ( *)if (it->time_since_item_spawned % 12 == 0) { */
    const char *l1_end = l2_start - 1; /* points to '\n' */
    const char *l1_start = l1_end;
    while (l1_start > text && l1_start[-1] != '\n') l1_start--;
    const char *l1_ns = l1_start;
    while (l1_ns < l1_end && *l1_ns == ' ') l1_ns++;
    const char *if_pat = "if (it->time_since_item_spawned % 12 == 0) {";
    if ((size_t)(l1_end - l1_ns) != strlen(if_pat) ||
        memcmp(l1_ns, if_pat, strlen(if_pat)) != 0) {
        return text;
    }
    /* Next line after needle: \n *} */
    const char *after_needle = m + strlen(needle);
    if (*after_needle != '\n') return text;
    const char *l3 = after_needle + 1;
    while (*l3 == ' ') l3++;
    if (*l3 != '}') return text;
    const char *match_end = l3 + 1;

    size_t ind_len = (size_t)(l1_ns - l1_start);
    sb_t out;
    sb_init(&out);
    sb_putn(&out, text, (size_t)(l1_start - text));
    sb_putn(&out, l1_start, ind_len);
    sb_printf(&out, "/* Item.cs %d-%d: the existing fallen-star dust (item_update.c). */\n",
              first + 327, first + 333);
    sb_putn(&out, l1_start, ind_len);
    sb_puts(&out, "rc = fallen_star_visual(sim, it);\n");
    sb_putn(&out, l1_start, ind_len);
    sb_puts(&out, "if (rc != TR_TICK_OK)\n");
    sb_putn(&out, l1_start, ind_len);
    sb_puts(&out, "    return rc;");
    sb_puts(&out, match_end);
    free(text);
    return sb_take(&out);
}

static char *patch_pixie_dust(char *text, int first)
{
    char needle[128];
    snprintf(needle, sizeof(needle),
             "LV_UNIMP(\"item visual dust Item.cs:%d\");", first + 76);
    const char *m = strstr(text, needle);
    if (!m) return text;
    const char *ind_start = m;
    while (ind_start > text && ind_start[-1] == ' ') ind_start--;
    size_t ind_len = (size_t)(m - ind_start);
    const char *match_end = m + strlen(needle);

    sb_t out;
    sb_init(&out);
    sb_putn(&out, text, (size_t)(ind_start - text));
    sb_putn(&out, ind_start, ind_len);
    sb_printf(&out, "/* Item.cs %d-%d: Pixie Dust (item_update.c, critters lane). */\n",
              first + 76, first + 78);
    sb_putn(&out, ind_start, ind_len);
    sb_puts(&out, "rc = pixie_dust_visual(sim, it);\n");
    sb_putn(&out, ind_start, ind_len);
    sb_puts(&out, "if (rc != TR_TICK_OK)\n");
    sb_putn(&out, ind_start, ind_len);
    sb_puts(&out, "    return rc;");
    sb_puts(&out, match_end);
    free(text);
    return sb_take(&out);
}

static char *patch_boss_bag(char *text, int first)
{
    char needle[128];
    snprintf(needle, sizeof(needle),
             "LV_UNIMP(\"item visual dust Item.cs:%d\");", first + 337);
    const char *m = strstr(text, needle);
    if (!m) return text;

    const char *l2_start = m;
    while (l2_start > text && l2_start[-1] != '\n') l2_start--;
    if (l2_start == text) return text;
    for (const char *p = l2_start; p < m; p++) {
        if (*p != ' ') return text;
    }
    const char *l1_end = l2_start - 1;
    const char *l1_start = l1_end;
    while (l1_start > text && l1_start[-1] != '\n') l1_start--;
    const char *l1_ns = l1_start;
    while (l1_ns < l1_end && *l1_ns == ' ') l1_ns++;
    const char *if_pat = "if (it->time_since_item_spawned % 12 == 0) {";
    if ((size_t)(l1_end - l1_ns) != strlen(if_pat) ||
        memcmp(l1_ns, if_pat, strlen(if_pat)) != 0) {
        return text;
    }
    const char *after_needle = m + strlen(needle);
    if (*after_needle != '\n') return text;
    const char *l3 = after_needle + 1;
    while (*l3 == ' ') l3++;
    if (*l3 != '}') return text;
    const char *match_end = l3 + 1;

    size_t ind_len = (size_t)(l1_ns - l1_start);
    sb_t out;
    sb_init(&out);
    sb_putn(&out, text, (size_t)(l1_start - text));
    sb_putn(&out, l1_start, ind_len);
    sb_printf(&out, "/* Item.cs %d-%d: boss bag sparkle dust. */\n",
              first + 336, first + 343);
    sb_putn(&out, l1_start, ind_len);
    sb_puts(&out, "rc = boss_bag_visual(sim, it);\n");
    sb_putn(&out, l1_start, ind_len);
    sb_puts(&out, "if (rc != TR_TICK_OK)\n");
    sb_putn(&out, l1_start, ind_len);
    sb_puts(&out, "    return rc;");
    sb_puts(&out, match_end);
    free(text);
    return sb_take(&out);
}

static void run_item_light(const char *cs_path, const char *layout_path,
                           const char *out_path, int has_first_line, int first_line)
{
    lines_t ls;
    read_lines(cs_path, &ls);
    main_map_t mm;
    main_map_init(&mm);
    load_main_map(layout_path, &mm);

    size_t start = find_method_line(&ls, "void UpdateItem_VisualEffects(");
    int first = has_first_line ? first_line : (int)(start + 1);

    sb_t body;
    sb_init(&body);
    int skip = -1;
    int first_out = 1;

    size_t body_start = start + 2;
    for (size_t i = 0; body_start + i < ls.n; i++) {
        const char *l = ls.lines[body_start + i];
        if (strncmp(l, "\t}", 2) == 0) break;
        char *t = il_tr_line(l, first + 2 + (int)i, &mm);
        int ind = (int)leading_ws_len(t);
        if (skip >= 0) {
            if (is_blank_line(t) || ind >= skip) {
                free(t);
                continue;
            }
            skip = -1;
        }
        if (!first_out) sb_putc(&body, '\n');
        first_out = 0;
        sb_puts(&body, t);
        if (strstr(t, "LV_UNIMP(")) skip = ind;
        free(t);
    }

    char *text = sb_take(&body);
    text = patch_fallen_star(text, first);
    text = patch_pixie_dust(text, first);
    text = patch_boss_bag(text, first);

    sb_t out;
    sb_init(&out);
    sb_puts(&out,
        "/* Generated by tools/light/gen_item_light.py from Item.UpdateItem_VisualEffects. Do not edit. */\n"
        "static int item_visual_effects(tr_tick_sim_t *sim, tr_tick_item_t *it)\n"
        "{\n"
        "    tr_tick_world_t *MW = &sim->world;\n"
        "    int rc = TR_TICK_OK;\n");
    sb_puts(&out, text);
    sb_puts(&out, "\n    return rc;\n}\n");
    free(text);

    write_file_out(out_path, out.data, out.len);
    sb_free(&out);
    main_map_free(&mm);
    free_lines(&ls);
}

/* ==========================================================================
 * 4. tile-light (gen_tile_light.py)
 * ========================================================================== */

typedef struct {
    const char *pat;
    const char *why;
} unimp_pat_t;

static const unimp_pat_t TL_UNIMP_PATS[] = {
    {"PortalHelper", "portal gun light"},
    {"LiquidRenderer.GetShimmerBaseColor", "shimmer block light"},
    {"jellyfishCageMode", "jellyfish cage light"},
    {"MultiplyRGBA", "rainbow light"},
    {"WorldGen.paintColor", "painted glowing tile light"},
    {"timeForVisualEffects", "timeForVisualEffects light"},
};

/* Replace <prefix>([^;]*); -> ";" */
static char *replace_stmt_to_semi(char *s, const char *prefix)
{
    size_t plen = strlen(prefix);
    if (!strstr(s, prefix)) return s;
    sb_t out;
    sb_init(&out);
    size_t len = strlen(s), i = 0;
    while (i < len) {
        if (i + plen <= len && memcmp(s + i, prefix, plen) == 0) {
            size_t j = i + plen;
            while (j < len && s[j] != ';') j++;
            if (j < len && s[j] == ';') {
                sb_putc(&out, ';');
                i = j + 1;
                continue;
            }
        }
        sb_putc(&out, s[i++]);
    }
    free(s);
    return sb_take(&out);
}

static char *tl_tr_line(const char *line, int ln, const main_map_t *mm, int *out_skip_block)
{
    *out_skip_block = 0;
    if (strstr(line, "LiquidRenderer.GetShimmerBaseColor")) {
        char *ind = expand_tabs(xstrndup(line, leading_ws_len(line)));
        sb_t out;
        sb_init(&out);
        sb_printf(&out,
            "%s/* LiquidRenderer.GetShimmerBaseColor(x, y) (LiquidRenderer.cs\n"
            "%s * 752 GetShimmerWave): Lerp((0.647, 0.510, 0.933, 1),\n"
            "%s * (0.804, 0.804, 1, 1), 0.1 + wave * 0.4). */\n"
            "%sfloat wx = (float)x, wy = (float)y;\n"
            "%sfloat wave = (float)sin(((double)((wx + wy / 6.0f) / 10.0f)\n"
            "%s                         - s->sim->world.time_for_visual_effects / 360.0)\n"
            "%s                        * 6.2831854820251465);\n"
            "%sfloat t = 0.1f + wave * 0.4f;\n"
            "%sR = 0.64705884f + (41.0f / 51.0f - 0.64705884f) * t;\n"
            "%sG = 26.0f / 51.0f + (41.0f / 51.0f - 26.0f / 51.0f) * t;\n"
            "%sB = 14.0f / 15.0f + (1.0f - 14.0f / 15.0f) * t;",
            ind, ind, ind, ind, ind, ind, ind, ind, ind, ind, ind);
        free(ind);
        *out_skip_block = 1;
        return sb_take(&out);
    }
    for (size_t p = 0; p < sizeof(TL_UNIMP_PATS) / sizeof(TL_UNIMP_PATS[0]); p++) {
        if (strstr(line, TL_UNIMP_PATS[p].pat)) {
            sb_t out;
            sb_init(&out);
            sb_putn(&out, line, leading_ws_len(line));
            sb_printf(&out, "LT_UNIMP(\"%s TileLightScanner.cs:%d\");",
                      TL_UNIMP_PATS[p].why, ln);
            *out_skip_block = 1;
            return expand_tabs(sb_take(&out));
        }
    }

    char *s = xstrdup(line);
    s = replace_stmt_to_semi(s, "TileLoader.ModifyLight(");
    s = replace_stmt_to_semi(s, "WallLoader.ModifyLight(");
    s = replace_word(s, "Vector3", "lt_vec3");

    /* (\w+)\.X\b -> \1.x (and Y, Z) */
    {
        sb_t out;
        sb_init(&out);
        size_t len = strlen(s), i = 0;
        while (i < len) {
            if (is_word((unsigned char)s[i])) {
                size_t j = i;
                while (j < len && is_word((unsigned char)s[j])) j++;
                if (j + 1 < len && s[j] == '.' &&
                    (s[j + 1] == 'X' || s[j + 1] == 'Y' || s[j + 1] == 'Z') &&
                    (j + 2 == len || !is_word((unsigned char)s[j + 2]))) {
                    sb_putn(&out, s + i, j - i);
                    sb_putc(&out, '.');
                    sb_putc(&out, (char)tolower((unsigned char)s[j + 1]));
                    i = j + 2;
                    continue;
                }
                sb_putn(&out, s + i, j - i);
                i = j;
            } else {
                sb_putc(&out, s[i++]);
            }
        }
        free(s);
        s = sb_take(&out);
    }

    s = replace_all_lit(s, "lightColor.x", "lightColor->x");
    s = replace_all_lit(s, "lightColor.y", "lightColor->y");
    s = replace_all_lit(s, "lightColor.z", "lightColor->z");

    /* TorchID.TorchColor(([^,]+), out (\w+), out (\w+), out (\w+)) */
    {
        const char *pat = "TorchID.TorchColor(";
        size_t plen = strlen(pat);
        if (strstr(s, pat)) {
            sb_t out;
            sb_init(&out);
            size_t len = strlen(s), i = 0;
            while (i < len) {
                if (i + plen < len && memcmp(s + i, pat, plen) == 0) {
                    size_t a0 = i + plen, a1 = a0;
                    while (a1 < len && s[a1] != ',') a1++;
                    if (a1 > a0 && a1 + 6 < len && memcmp(s + a1, ", out ", 6) == 0) {
                        size_t b0 = a1 + 6, b1 = b0;
                        while (b1 < len && is_word((unsigned char)s[b1])) b1++;
                        if (b1 > b0 && b1 + 6 < len && memcmp(s + b1, ", out ", 6) == 0) {
                            size_t c0 = b1 + 6, c1 = c0;
                            while (c1 < len && is_word((unsigned char)s[c1])) c1++;
                            if (c1 > c0 && c1 + 6 < len && memcmp(s + c1, ", out ", 6) == 0) {
                                size_t d0 = c1 + 6, d1 = d0;
                                while (d1 < len && is_word((unsigned char)s[d1])) d1++;
                                if (d1 > d0 && d1 < len && s[d1] == ')') {
                                    sb_puts(&out, "lt_torch_color(s, ");
                                    sb_putn(&out, s + a0, a1 - a0);
                                    sb_puts(&out, ", &");
                                    sb_putn(&out, s + b0, b1 - b0);
                                    sb_puts(&out, ", &");
                                    sb_putn(&out, s + c0, c1 - c0);
                                    sb_puts(&out, ", &");
                                    sb_putn(&out, s + d0, d1 - d0);
                                    sb_putc(&out, ')');
                                    i = d1 + 1;
                                    continue;
                                }
                            }
                        }
                    }
                }
                sb_putc(&out, s[i++]);
            }
            free(s);
            s = sb_take(&out);
        }
    }

    /* localRandom.Next(([^,()]+), ([^()]+)) -> tr_fast_random_next_range(localRandom, \1, \2) */
    {
        const char *pat = "localRandom.Next(";
        size_t plen = strlen(pat);
        if (strstr(s, pat)) {
            sb_t out;
            sb_init(&out);
            size_t len = strlen(s), i = 0;
            while (i < len) {
                if (i + plen < len && memcmp(s + i, pat, plen) == 0) {
                    size_t a0 = i + plen, a1 = a0;
                    while (a1 < len && s[a1] != ',' && s[a1] != '(' && s[a1] != ')') a1++;
                    if (a1 > a0 && a1 + 2 < len && s[a1] == ',' && s[a1 + 1] == ' ') {
                        size_t b0 = a1 + 2, b1 = b0;
                        while (b1 < len && s[b1] != '(' && s[b1] != ')') b1++;
                        if (b1 > b0 && b1 < len && s[b1] == ')') {
                            sb_puts(&out, "tr_fast_random_next_range(localRandom, ");
                            sb_putn(&out, s + a0, a1 - a0);
                            sb_puts(&out, ", ");
                            sb_putn(&out, s + b0, b1 - b0);
                            sb_putc(&out, ')');
                            i = b1 + 1;
                            continue;
                        }
                    }
                }
                sb_putc(&out, s[i++]);
            }
            free(s);
            s = sb_take(&out);
        }
    }

    /* localRandom.Next(([^()]+)) -> tr_fast_random_next(localRandom, \1) */
    {
        const char *pat = "localRandom.Next(";
        size_t plen = strlen(pat);
        if (strstr(s, pat)) {
            sb_t out;
            sb_init(&out);
            size_t len = strlen(s), i = 0;
            while (i < len) {
                if (i + plen < len && memcmp(s + i, pat, plen) == 0) {
                    size_t a0 = i + plen, a1 = a0;
                    while (a1 < len && s[a1] != '(' && s[a1] != ')') a1++;
                    if (a1 > a0 && a1 < len && s[a1] == ')') {
                        sb_puts(&out, "tr_fast_random_next(localRandom, ");
                        sb_putn(&out, s + a0, a1 - a0);
                        sb_putc(&out, ')');
                        i = a1 + 1;
                        continue;
                    }
                }
                sb_putc(&out, s[i++]);
            }
            free(s);
            s = sb_take(&out);
        }
    }

    s = replace_all_lit(s, "Main.tile[x, y].frameY", "LT_FY_AT(x, y)");
    s = replace_all_lit(s, "tile.frameX", "LT_FX");
    s = replace_all_lit(s, "tile.frameY", "LT_FY");
    s = replace_all_lit(s, "tile.type", "LT_TYPE");
    s = replace_all_lit(s, "tile.wall", "LT_WALL");
    s = replace_all_lit(s, "tile.invisibleBlock()", "LT_INVIS_BLOCK");
    s = replace_all_lit(s, "tile.color()", "LT_TCOLOR");
    s = replace_all_lit(s, "tile.active()", "LT_ACTIVE");
    s = replace_all_lit(s, "LightIsBlocked(tile)", "lt_light_blocked(s, id)");

    /* Main.tileLighted[([^]]+)] -> tr_tile_sets_main_tile_lighted(\1) */
    {
        const char *pat = "Main.tileLighted[";
        size_t plen = strlen(pat);
        if (strstr(s, pat)) {
            sb_t out;
            sb_init(&out);
            size_t len = strlen(s), i = 0;
            while (i < len) {
                if (i + plen < len && memcmp(s + i, pat, plen) == 0) {
                    size_t a0 = i + plen, a1 = a0;
                    while (a1 < len && s[a1] != ']') a1++;
                    if (a1 > a0 && a1 < len && s[a1] == ']') {
                        sb_puts(&out, "tr_tile_sets_main_tile_lighted(");
                        sb_putn(&out, s + a0, a1 - a0);
                        sb_putc(&out, ')');
                        i = a1 + 1;
                        continue;
                    }
                }
                sb_putc(&out, s[i++]);
            }
            free(s);
            s = sb_take(&out);
        }
    }

    s = replace_all_lit(s, "Main.myPlayer", "MW->my_player");
    s = replace_main_dot(s, mm, "LT_MISSING_Main_");
    s = replace_all_lit(s, "Math.Sin(", "sin(");
    s = replace_all_lit(s, "Math.Cos(", "cos(");
    s = replace_all_lit(s, "Math.Abs(", "abs(");
    s = replace_word(s, "bool", "int");
    s = replace_word(s, "true", "1");
    s = replace_word(s, "false", "0");
    s = replace_int_float_lit(s);
    s = replace_empty_case_label(s);

    /* ^(\s*)lt_vec3 (\w+) = LT_MISSING_Main_hslToRgb\((.*)\)\.ToVector3\(\) \* ([\d.]+f); */
    {
        size_t ws = leading_ws_len(s);
        if (strncmp(s + ws, "lt_vec3 ", 8) == 0) {
            size_t v0 = ws + 8, v1 = v0;
            while (s[v1] && is_word((unsigned char)s[v1])) v1++;
            const char *mid = " = LT_MISSING_Main_hslToRgb(";
            size_t mlen = strlen(mid);
            if (v1 > v0 && strncmp(s + v1, mid, mlen) == 0) {
                const char *args0 = s + v1 + mlen;
                const char *suf = ").ToVector3() * ";
                /* Greedy match: find last occurrence of suf */
                const char *last_suf = NULL;
                const char *scan = args0;
                while ((scan = strstr(scan, suf)) != NULL) {
                    last_suf = scan;
                    scan++;
                }
                if (last_suf) {
                    const char *k0 = last_suf + strlen(suf);
                    const char *k1 = k0;
                    while (*k1 && (isdigit((unsigned char)*k1) || *k1 == '.')) k1++;
                    if (k1 > k0 && k1[0] == 'f' && k1[1] == ';') {
                        sb_t out;
                        sb_init(&out);
                        sb_putn(&out, s, ws);
                        sb_puts(&out, "lt_vec3 ");
                        sb_putn(&out, s + v0, v1 - v0);
                        sb_puts(&out, "; lt_hsl_to_rgb(");
                        sb_putn(&out, args0, (size_t)(last_suf - args0));
                        sb_puts(&out, ", &");
                        sb_putn(&out, s + v0, v1 - v0);
                        sb_puts(&out, "); ");
                        sb_putn(&out, s + v0, v1 - v0);
                        sb_puts(&out, ".x *= ");
                        sb_putn(&out, k0, (size_t)(k1 - k0) + 1);
                        sb_puts(&out, "; ");
                        sb_putn(&out, s + v0, v1 - v0);
                        sb_puts(&out, ".y *= ");
                        sb_putn(&out, k0, (size_t)(k1 - k0) + 1);
                        sb_puts(&out, "; ");
                        sb_putn(&out, s + v0, v1 - v0);
                        sb_puts(&out, ".z *= ");
                        sb_putn(&out, k0, (size_t)(k1 - k0) + 1);
                        sb_putc(&out, ';');
                        free(s);
                        s = sb_take(&out);
                    }
                }
            }
        }
    }

    s = expand_tabs(s);
    return s;
}

static void emit_tile_method(sb_t *out, const lines_t *ls, const main_map_t *mm,
                             const char *name, const char *cname)
{
    char sig[128];
    snprintf(sig, sizeof(sig), "private void %s(", name);
    size_t start = find_method_line(ls, sig);

    int depth = 0;
    size_t body_begin = start + 1;
    size_t body_end = body_begin;
    for (size_t i = body_begin; i < ls->n; i++) {
        const char *l = ls->lines[i];
        for (const char *p = l; *p; p++) {
            if (*p == '{') depth++;
            else if (*p == '}') depth--;
        }
        body_end = i + 1;
        if (depth == 0 && stripped_eq(l, "}")) break;
    }
    if (body_end < body_begin + 2) die("malformed method body for %s", name);
    size_t inner_begin = body_begin + 1;
    size_t inner_count = (body_end - 1) - inner_begin;
    int first = (int)(start + 2);

    sb_printf(out, "/* %s, TileLightScanner.cs:%d-%d. */\n",
              name, first, first + (int)inner_count - 1);
    sb_printf(out, "static void %s(lt_scan_t *s, size_t id, int32_t x, int32_t y,\n", cname);
    sb_puts(out, "    tr_fast_random_t *localRandom, lt_vec3 *lightColor)\n{\n");

    int skip = -1;
    for (size_t i = 0; i < inner_count; i++) {
        int skip_block = 0;
        char *t = tl_tr_line(ls->lines[inner_begin + i], first + (int)i, mm, &skip_block);
        int ind = (int)leading_ws_len(t);
        if (skip >= 0) {
            if (is_blank_line(t) ||
                (ind >= skip && !(ind == skip && stripped_eq(t, "break;")))) {
                free(t);
                continue;
            }
            skip = -1;
        }
        sb_puts(out, t);
        sb_putc(out, '\n');
        if (skip_block || strstr(t, "LT_UNIMP(")) skip = ind;
        free(t);
    }
    sb_puts(out, "}\n\n");
}

static void run_tile_light(const char *cs_path, const char *layout_path, const char *out_path)
{
    lines_t ls;
    read_lines(cs_path, &ls);
    main_map_t mm;
    main_map_init(&mm);
    load_main_map(layout_path, &mm);

    sb_t out;
    sb_init(&out);
    sb_puts(&out, "/* Generated by tools/light/gen_tile_light.py from TileLightScanner.cs. Do not edit. */\n");
    emit_tile_method(&out, &ls, &mm, "ApplyWallLight", "apply_wall_light");
    emit_tile_method(&out, &ls, &mm, "ApplyTileLight", "apply_tile_light");

    write_file_out(out_path, out.data, out.len);
    sb_free(&out);
    main_map_free(&mm);
    free_lines(&ls);
}

/* ==========================================================================
 * CLI
 * ========================================================================== */

static void usage(void)
{
    fprintf(stderr,
        "usage:\n"
        "  gen_light set-back-color --cs PATH --layout PATH --out PATH [--first-line N]\n"
        "  gen_light proj-light     --cs PATH --layout PATH --out PATH [--first-line N]\n"
        "  gen_light item-light     --cs PATH --layout PATH --out PATH [--first-line N]\n"
        "  gen_light tile-light     --cs PATH --layout PATH --out PATH\n");
    exit(1);
}

int main(int argc, char **argv)
{
    if (argc < 2) usage();
    const char *sub = argv[1];
    const char *cs_path = NULL;
    const char *layout_path = NULL;
    const char *out_path = NULL;
    int has_first_line = 0;
    int first_line = 0;

    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--cs") == 0 && i + 1 < argc) {
            cs_path = argv[++i];
        } else if (strcmp(argv[i], "--layout") == 0 && i + 1 < argc) {
            layout_path = argv[++i];
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(argv[i], "--first-line") == 0 && i + 1 < argc) {
            char *end = NULL;
            errno = 0;
            long v = strtol(argv[++i], &end, 10);
            if (errno != 0 || !end || *end != '\0' || v < 0)
                die("invalid --first-line value");
            has_first_line = 1;
            first_line = (int)v;
        } else {
            usage();
        }
    }

    if (!cs_path || !layout_path || !out_path) usage();

    if (strcmp(sub, "set-back-color") == 0) {
        run_set_back_color(cs_path, layout_path, out_path, has_first_line, first_line);
    } else if (strcmp(sub, "proj-light") == 0) {
        run_proj_light(cs_path, layout_path, out_path, has_first_line, first_line);
    } else if (strcmp(sub, "item-light") == 0) {
        run_item_light(cs_path, layout_path, out_path, has_first_line, first_line);
    } else if (strcmp(sub, "tile-light") == 0) {
        if (has_first_line) usage();
        run_tile_light(cs_path, layout_path, out_path);
    } else {
        usage();
    }
    return 0;
}
