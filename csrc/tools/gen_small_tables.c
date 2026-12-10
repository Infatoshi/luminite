/* gen_small_tables: C replacements for Luminite's 6 standalone C#/JSONL table
 * generators (drink_colors, npc_names, proj_names, npc_credit_ids,
 * texture_sizes, mount_data). Output is byte-identical to the Python scripts.
 *
 * Subcommands:
 *   drink-colors   --itemid FILE --out FILE
 *   npc-names      --npcid FILE --lang FILE --json FILE --out FILE
 *   proj-names     --id FILE --json FILE --out FILE
 *   npc-credit-ids --npcid FILE --samples FILE --out FILE
 *   texture-sizes  --asset-meta FILE --itemid FILE --manifest FILE --out FILE
 *   mount-data     --dump FILE --out FILE [--check]
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void die(const char *msg)
{
    fprintf(stderr, "gen_small_tables: %s\n", msg);
    exit(1);
}

static char *read_file(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "gen_small_tables: cannot open %s: %s\n", path, strerror(errno));
        exit(1);
    }
    if (fseek(f, 0, SEEK_END) != 0) die("seek");
    long n = ftell(f);
    if (n < 0) die("tell");
    rewind(f);
    char *buf = malloc((size_t)n + 1);
    if (!buf) die("out of memory");
    if (n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) die("short read");
    buf[n] = 0;
    fclose(f);
    /* Strip UTF-8 BOM if present. */
    if (n >= 3 && (unsigned char)buf[0] == 0xEF &&
        (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF) {
        memmove(buf, buf + 3, (size_t)n - 2);
        n -= 3;
    }
    if (out_len) *out_len = (size_t)n;
    return buf;
}

static FILE *open_out(const char *path)
{
    if (!path || strcmp(path, "-") == 0) return stdout;
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "gen_small_tables: cannot create %s: %s\n", path, strerror(errno));
        exit(1);
    }
    return f;
}

static void close_out(FILE *f)
{
    if (f != stdout && fclose(f) != 0) die("fclose");
}

static const char *skip_ws(const char *p)
{
    while (*p && isspace((unsigned char)*p)) p++;
    return p;
}

/* Parse a JSON string literal starting at '"', decoding \", \\, \n, \r, \t, \uXXXX. */
static const char *parse_json_str(const char *p, char **out)
{
    if (*p != '"') return NULL;
    p++;
    size_t cap = 64, len = 0;
    char *s = malloc(cap);
    if (!s) die("oom");
    while (*p && *p != '"') {
        unsigned char c = (unsigned char)*p++;
        if (len + 8 >= cap) {
            cap *= 2;
            s = realloc(s, cap);
            if (!s) die("oom");
        }
        if (c == '\\') {
            char e = *p++;
            if (e == '"' || e == '\\' || e == '/') s[len++] = e;
            else if (e == 'n') s[len++] = '\n';
            else if (e == 'r') s[len++] = '\r';
            else if (e == 't') s[len++] = '\t';
            else if (e == 'b') s[len++] = '\b';
            else if (e == 'f') s[len++] = '\f';
            else if (e == 'u') {
                unsigned code = 0;
                for (int i = 0; i < 4 && *p; i++) {
                    char h = *p++;
                    code <<= 4;
                    if (h >= '0' && h <= '9') code |= (unsigned)(h - '0');
                    else if (h >= 'a' && h <= 'f') code |= (unsigned)(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') code |= (unsigned)(h - 'A' + 10);
                }
                if (code < 0x80) {
                    s[len++] = (char)code;
                } else if (code < 0x800) {
                    s[len++] = (char)(0xC0 | (code >> 6));
                    s[len++] = (char)(0x80 | (code & 0x3F));
                } else {
                    s[len++] = (char)(0xE0 | (code >> 12));
                    s[len++] = (char)(0x80 | ((code >> 6) & 0x3F));
                    s[len++] = (char)(0x80 | (code & 0x3F));
                }
            } else {
                s[len++] = e;
            }
        } else {
            s[len++] = (char)c;
        }
    }
    if (*p != '"') { free(s); return NULL; }
    s[len] = 0;
    *out = s;
    return p + 1;
}

static void write_c_lit(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '\\' || *s == '"') fputc('\\', f);
        fputc(*s, f);
    }
    fputc('"', f);
}

/* ---- 1. drink-colors ---- */
typedef struct {
    int type;
    int n;
    int rgb[8][3];
} drink_entry_t;

static int cmd_drink_colors(int argc, char **argv)
{
    const char *itemid_path = NULL, *out_path = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--itemid") == 0 && i + 1 < argc) itemid_path = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_path = argv[++i];
    }
    if (!itemid_path) die("drink-colors: --itemid required");
    char *src = read_file(itemid_path, NULL);
    const char *start = strstr(src, "DrinkParticleColors = Factory.CreateCustomSet(");
    if (!start) die("drink-colors: DrinkParticleColors not found");
    const char *end = strstr(start, "});");
    if (!end) die("drink-colors: closing }); not found");

    drink_entry_t entries[512];
    int nent = 0;
    const char *p = start;
    while (p < end) {
        const char *m = strstr(p, "(short)");
        if (!m || m >= end) break;
        m += 7;
        char *ep = NULL;
        long t = strtol(m, &ep, 10);
        if (ep == m || strncmp(ep, ", new Color[", 12) != 0) { p = m; continue; }
        long cn = strtol(ep + 12, &ep, 10);
        if (strncmp(ep, "] {", 3) != 0) { p = m; continue; }
        const char *bstart = ep + 3;
        const char *bend = strchr(bstart, '}');
        if (!bend || bend >= end) break;
        if (nent >= 512 || cn > 8) die("drink-colors: overflow");
        drink_entry_t *e = &entries[nent++];
        e->type = (int)t;
        e->n = 0;
        const char *q = bstart;
        while (q < bend) {
            const char *nc = strstr(q, "new Color(");
            if (!nc || nc >= bend) break;
            nc += 10;
            int r = 0, g = 0, b = 0;
            if (sscanf(nc, "%d, %d, %d", &r, &g, &b) != 3) die("drink-colors: bad Color");
            if (e->n >= 8) die("drink-colors: >8 colors");
            e->rgb[e->n][0] = r;
            e->rgb[e->n][1] = g;
            e->rgb[e->n][2] = b;
            e->n++;
            q = nc;
        }
        if (e->n != (int)cn) die("drink-colors: color count mismatch");
        p = bend + 1;
    }

    FILE *f = open_out(out_path);
    fprintf(f, "/* ItemID.Sets.DrinkParticleColors (ItemID.cs). Generated by\n"
               " * tools/tables/gen_drink_colors.py; do not hand-edit. */\n"
               "typedef struct { int16_t type; uint8_t n; uint8_t rgb[8][3]; } tr_drink_colors_t;\n"
               "static const tr_drink_colors_t k_drink_colors[%d] = {\n", nent);
    for (int i = 0; i < nent; i++) {
        fprintf(f, "    { %d, %d, { ", entries[i].type, entries[i].n);
        for (int j = 0; j < entries[i].n; j++) {
            if (j) fputs(", ", f);
            fprintf(f, "{%d, %d, %d}", entries[i].rgb[j][0], entries[i].rgb[j][1], entries[i].rgb[j][2]);
        }
        fputs(" } },\n", f);
    }
    fputs("};\n", f);
    close_out(f);
    free(src);
    return 0;
}

/* ---- Localization JSON loader (2-level object with trailing commas) ---- */
typedef struct {
    char *key;
    char *val;
} kv_t;

typedef struct {
    kv_t *items;
    size_t n, cap;
} kv_map_t;

static void kv_put(kv_map_t *m, char *key, char *val)
{
    if (m->n == m->cap) {
        m->cap = m->cap ? m->cap * 2 : 1024;
        m->items = realloc(m->items, m->cap * sizeof *m->items);
        if (!m->items) die("oom");
    }
    m->items[m->n].key = key;
    m->items[m->n].val = val;
    m->n++;
}

static const char *kv_get(const kv_map_t *m, const char *key)
{
    for (size_t i = m->n; i > 0; i--) {
        if (strcmp(m->items[i - 1].key, key) == 0)
            return m->items[i - 1].val;
    }
    return NULL;
}

static void kv_free(kv_map_t *m)
{
    for (size_t i = 0; i < m->n; i++) {
        free(m->items[i].key);
        free(m->items[i].val);
    }
    free(m->items);
}

static void load_loc_texts(const char *path, kv_map_t *out)
{
    char *raw = read_file(path, NULL);
    const char *p = skip_ws(raw);
    if (*p != '{') die("loc json: expected {");
    p++;
    while (*(p = skip_ws(p))) {
        if (*p == '}') break;
        if (*p == ',') { p++; continue; }
        char *cat = NULL;
        p = parse_json_str(p, &cat);
        if (!p) die("loc json: expected category string");
        p = skip_ws(p);
        if (*p != ':') die("loc json: expected :");
        p = skip_ws(p + 1);
        if (*p != '{') die("loc json: expected category {");
        p++;
        while (*(p = skip_ws(p))) {
            if (*p == '}') { p++; break; }
            if (*p == ',') { p++; continue; }
            char *k = NULL, *v = NULL;
            p = parse_json_str(p, &k);
            if (!p) die("loc json: expected key string");
            p = skip_ws(p);
            if (*p != ':') die("loc json: expected :");
            p = skip_ws(p + 1);
            p = parse_json_str(p, &v);
            if (!p) die("loc json: expected value string");
            size_t klen = strlen(cat) + 1 + strlen(k) + 1;
            char *full = malloc(klen);
            if (!full) die("oom");
            snprintf(full, klen, "%s.%s", cat, k);
            kv_put(out, full, v);
            free(k);
        }
        free(cat);
    }
    free(raw);
}

static const char *get_loc_text(const kv_map_t *m, const char *key, int depth)
{
    const char *v = kv_get(m, key);
    if (!v) return key;
    size_t len = strlen(v);
    if (depth < 8 && len > 3 && v[0] == '{' && v[1] == '$' && v[len - 1] == '}') {
        int ok = 1;
        for (size_t i = 2; i < len - 1; i++) {
            unsigned char c = (unsigned char)v[i];
            if (!(isalnum(c) || c == '_' || c == '.')) { ok = 0; break; }
        }
        if (ok) {
            char ref[256];
            if (len - 3 < sizeof(ref)) {
                memcpy(ref, v + 2, len - 3);
                ref[len - 3] = 0;
                return get_loc_text(m, ref, depth + 1);
            }
        }
    }
    return v;
}

static int parse_cs_short_count(const char *src)
{
    const char *p = strstr(src, "public static readonly short Count = ");
    if (!p) die("Count not found in C# ID file");
    return (int)strtol(p + 37, NULL, 10);
}

/* ---- 2. npc-names ---- */
static int cmd_npc_names(int argc, char **argv)
{
    const char *npcid_p = NULL, *lang_p = NULL, *json_p = NULL, *out_p = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--npcid") == 0 && i + 1 < argc) npcid_p = argv[++i];
        else if (strcmp(argv[i], "--lang") == 0 && i + 1 < argc) lang_p = argv[++i];
        else if (strcmp(argv[i], "--json") == 0 && i + 1 < argc) json_p = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_p = argv[++i];
    }
    if (!npcid_p || !lang_p || !json_p) die("npc-names: --npcid, --lang, --json required");
    char *npcid = read_file(npcid_p, NULL);
    char *lang = read_file(lang_p, NULL);
    kv_map_t texts = {0};
    load_loc_texts(json_p, &texts);

    int count = parse_cs_short_count(npcid);
    char **pos = calloc((size_t)count, sizeof(char *));
    if (!pos) die("oom");
    for (int i = 0; i < count; i++) pos[i] = strdup("");

    const char *p = npcid;
    while ((p = strstr(p, "public const short ")) != NULL) {
        p += 19;
        const char *ns = p;
        while (*p && (isalnum((unsigned char)*p) || *p == '_')) p++;
        size_t nlen = (size_t)(p - ns);
        if (nlen == 0 || strncmp(p, " = ", 3) != 0) continue;
        char *ep = NULL;
        long val = strtol(p + 3, &ep, 10);
        if (ep == p + 3 || *ep != ';') continue;
        if (val >= 0 && val < count) {
            char key[256];
            snprintf(key, sizeof(key), "NPCName.%.*s", (int)nlen, ns);
            free(pos[val]);
            pos[val] = strdup(get_loc_text(&texts, key, 0));
        }
    }

    const char *nm = strstr(npcid, "NetIdMap = new int[65] {");
    if (!nm) die("npc-names: NetIdMap not found");
    nm += 24;
    const char *nm_end = strchr(nm, '}');
    if (!nm_end) die("npc-names: NetIdMap unclosed");
    int netmap[65];
    int nmi = 0;
    const char *q = nm;
    while (q < nm_end && nmi < 65) {
        while (q < nm_end && !isdigit((unsigned char)*q) && *q != '-') q++;
        if (q >= nm_end) break;
        char *ep = NULL;
        netmap[nmi++] = (int)strtol(q, &ep, 10);
        q = ep;
    }
    if (nmi != 65) die("npc-names: expected 65 NetIdMap entries");

    char *neg[65];
    for (int i = 0; i < 65; i++) neg[i] = strdup(pos[netmap[i]]);

    p = lang;
    while ((p = strstr(p, "_negativeNpcNameCache[")) != NULL) {
        p += 22;
        char *ep = NULL;
        long idx = strtol(p, &ep, 10);
        if (ep == p || strncmp(ep, "] = Language.GetText(\"", 22) != 0) continue;
        const char *ks = ep + 22;
        const char *ke = strchr(ks, '"');
        if (!ke) break;
        if (idx >= 0 && idx < 65) {
            char key[256];
            snprintf(key, sizeof(key), "%.*s", (int)(ke - ks), ks);
            free(neg[idx]);
            neg[idx] = strdup(get_loc_text(&texts, key, 0));
        }
        p = ke + 1;
    }

    FILE *f = open_out(out_p);
    fprintf(f, "/* Generated by tools/tables/gen_npc_names.py. Do not hand-edit. */\n"
               "#define TR_NPC_NAME_COUNT %d\n"
               "static const char *const k_npc_name_pos[TR_NPC_NAME_COUNT] = {\n", count);
    for (int i = 0; i < count; i++) {
        fputs("    ", f);
        write_c_lit(f, pos[i]);
        fprintf(f, ", /* %d */\n", i);
    }
    fputs("};\n/* netID -1 .. -65 (index -netID-1). */\n"
          "static const char *const k_npc_name_neg[65] = {\n", f);
    for (int i = 0; i < 65; i++) {
        fputs("    ", f);
        write_c_lit(f, neg[i]);
        fprintf(f, ", /* %d */\n", -(i + 1));
    }
    fputs("};\n", f);
    close_out(f);

    for (int i = 0; i < count; i++) free(pos[i]);
    free(pos);
    for (int i = 0; i < 65; i++) free(neg[i]);
    kv_free(&texts);
    free(npcid);
    free(lang);
    return 0;
}

/* ---- 3. proj-names ---- */
static int cmd_proj_names(int argc, char **argv)
{
    const char *id_p = NULL, *json_p = NULL, *out_p = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--id") == 0 && i + 1 < argc) id_p = argv[++i];
        else if (strcmp(argv[i], "--json") == 0 && i + 1 < argc) json_p = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_p = argv[++i];
    }
    if (!id_p || !json_p) die("proj-names: --id and --json required");
    char *src = read_file(id_p, NULL);
    kv_map_t texts = {0};
    load_loc_texts(json_p, &texts);

    int count = parse_cs_short_count(src);
    char **names = calloc((size_t)count, sizeof(char *));
    if (!names) die("oom");
    for (int i = 0; i < count; i++) names[i] = strdup("");

    const char *p = src;
    while ((p = strstr(p, "public const short ")) != NULL) {
        p += 19;
        const char *ns = p;
        while (*p && (isalnum((unsigned char)*p) || *p == '_')) p++;
        size_t nlen = (size_t)(p - ns);
        if (nlen == 0 || strncmp(p, " = ", 3) != 0) continue;
        char *ep = NULL;
        long val = strtol(p + 3, &ep, 10);
        if (ep == p + 3 || *ep != ';') continue;
        if (val >= 0 && val < count) {
            char key[256];
            snprintf(key, sizeof(key), "ProjectileName.%.*s", (int)nlen, ns);
            free(names[val]);
            names[val] = strdup(get_loc_text(&texts, key, 0));
        }
    }

    FILE *f = open_out(out_p);
    fprintf(f, "/* Generated by tools/tables/gen_proj_names.py. Do not hand-edit. */\n"
               "#define TR_PROJ_NAME_COUNT %d\n"
               "static const char *const k_proj_name[TR_PROJ_NAME_COUNT] = {\n", count);
    for (int i = 0; i < count; i++) {
        fputs("    ", f);
        write_c_lit(f, names[i]);
        fprintf(f, ", /* %d */\n", i);
    }
    fputs("};\n", f);
    close_out(f);

    for (int i = 0; i < count; i++) free(names[i]);
    free(names);
    kv_free(&texts);
    free(src);
    return 0;
}

/* ---- 4. npc-credit-ids ---- */
static int cmd_npc_credit_ids(int argc, char **argv)
{
    const char *npcid_p = NULL, *samples_p = NULL, *out_p = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--npcid") == 0 && i + 1 < argc) npcid_p = argv[++i];
        else if (strcmp(argv[i], "--samples") == 0 && i + 1 < argc) samples_p = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_p = argv[++i];
    }
    if (!npcid_p || !samples_p) die("npc-credit-ids: --npcid and --samples required");

    enum { LO = -65, HI = 688, N = HI - LO };
    char *ids[N];
    memset(ids, 0, sizeof(ids));

    char *npcid = read_file(npcid_p, NULL);
    const char *p = npcid;
    while (*p) {
        if (p[0] == '\t' && strncmp(p + 1, "public const short ", 19) == 0) {
            const char *ns = p + 20;
            const char *q = ns;
            while (*q && (isalnum((unsigned char)*q) || *q == '_')) q++;
            if (q > ns && strncmp(q, " = ", 3) == 0) {
                char *ep = NULL;
                long val = strtol(q + 3, &ep, 10);
                if (ep > q + 3 && *ep == ';' && val >= LO && val < HI) {
                    int idx = (int)(val - LO);
                    if (ids[idx]) die("npc-credit-ids: duplicate NPCID");
                    ids[idx] = strndup(ns, (size_t)(q - ns));
                }
            }
        }
        const char *nl = strchr(p, '\n');
        if (!nl) break;
        p = nl + 1;
    }
    for (int i = 0; i < N; i++) {
        if (!ids[i]) die("npc-credit-ids: missing NPCID");
    }

    char *samples = read_file(samples_p, NULL);
    const char *ms = strstr(samples, "private static void ModifyNPCIds()");
    if (!ms) die("npc-credit-ids: ModifyNPCIds not found");
    const char *bs = strchr(ms, '{');
    if (!bs) die("npc-credit-ids: ModifyNPCIds { not found");
    int depth = 1;
    const char *be = bs + 1;
    while (*be && depth > 0) {
        if (*be == '{') depth++;
        else if (*be == '}') depth--;
        be++;
    }
    if (depth != 0) die("npc-credit-ids: ModifyNPCIds unclosed");

    int cur_key = 0;
    int parsed = 0;
    p = bs + 1;
    while (p < be - 1) {
        p = skip_ws(p);
        if (p >= be - 1) break;
        if (strncmp(p, "Dictionary<int, string> npcBestiaryCreditIdsByNpcNetIds = NpcBestiaryCreditIdsByNpcNetIds;", 90) == 0) {
            p += 90;
            continue;
        }
        int dst = 0, src_id = 0, lo = 0, hi = 0;
        if (sscanf(p, "npcBestiaryCreditIdsByNpcNetIds[%d] = npcBestiaryCreditIdsByNpcNetIds[%d];", &dst, &src_id) == 2) {
            if (dst != src_id) {
                char *val = strdup(ids[src_id - LO]);
                free(ids[dst - LO]);
                ids[dst - LO] = val;
            }
            parsed++;
            p = strchr(p, ';') + 1;
        } else if (sscanf(p, "short key = %d;", &cur_key) == 1) {
            parsed++;
            p = strchr(p, ';') + 1;
        } else if (sscanf(p, "for (int i = %d; i <= %d; i++)", &lo, &hi) == 2) {
            const char *fb = strchr(p, '{');
            const char *fe = fb ? strchr(fb, '}') : NULL;
            if (!fe || fe >= be) die("npc-credit-ids: bad for loop");
            for (int k = lo; k <= hi; k++) {
                if (k != cur_key) {
                    char *val = strdup(ids[cur_key - LO]);
                    free(ids[k - LO]);
                    ids[k - LO] = val;
                }
            }
            parsed++;
            p = fe + 1;
        } else {
            die("npc-credit-ids: unparsed ModifyNPCIds statement");
        }
    }
    if (parsed < 10) die("npc-credit-ids: too few statements");

    FILE *f = open_out(out_p);
    fprintf(f, "/* Generated by tools/tables/gen_npc_credit_ids.py. Do not edit.\n"
               " * ContentSamples.NpcBestiaryCreditIdsByNpcNetIds, index netID + 65. */\n"
               "enum { TR_NPC_CREDIT_LO = %d, TR_NPC_CREDIT_HI = %d };\n"
               "static const char *const k_npc_credit_id[] = {\n", LO, HI);
    for (int v = LO; v < HI; v++) {
        fprintf(f, "    \"%s\", /* %d */\n", ids[v - LO], v);
    }
    fputs("};\n", f);
    close_out(f);

    for (int i = 0; i < N; i++) free(ids[i]);
    free(npcid);
    free(samples);
    return 0;
}

/* ---- 5. texture-sizes ---- */
static const char *jl_find_val(const char *line, const char *key)
{
    size_t n = strlen(key);
    const char *p = line;
    while ((p = strchr(p, '"')) != NULL) {
        if (strncmp(p + 1, key, n) == 0 && p[1 + n] == '"') {
            const char *q = skip_ws(p + 2 + n);
            if (*q == ':') return skip_ws(q + 1);
        }
        p++;
    }
    return NULL;
}

static int parse_img_idx(const char *s, const char *prefix, int limit)
{
    size_t plen = strlen(prefix);
    if (strncmp(s, prefix, plen) != 0) return -1;
    const char *p = s + plen;
    if (!isdigit((unsigned char)*p)) return -1;
    char *ep = NULL;
    long v = strtol(p, &ep, 10);
    if (strcmp(ep, ".png") != 0) return -1;
    if (v < 0 || v >= limit) return -1;
    return (int)v;
}

static int cmd_texture_sizes(int argc, char **argv)
{
    const char *meta_p = NULL, *itemid_p = NULL, *man_p = NULL, *out_p = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--asset-meta") == 0 && i + 1 < argc) meta_p = argv[++i];
        else if (strcmp(argv[i], "--itemid") == 0 && i + 1 < argc) itemid_p = argv[++i];
        else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) man_p = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_p = argv[++i];
    }
    if (!meta_p || !itemid_p || !man_p) die("texture-sizes: --asset-meta, --itemid, --manifest required");

    uint16_t item_sz[5456][2] = {{0}}, npc_sz[688][2] = {{0}}, proj_sz[1022][2] = {{0}};

    /* Pass 1: asset_meta.jsonl */
    char *meta = read_file(meta_p, NULL);
    for (char *line = meta; *line; ) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        const char *nv = jl_find_val(line, "name");
        const char *wv = jl_find_val(line, "width");
        const char *hv = jl_find_val(line, "height");
        if (nv && wv && hv) {
            char *name = NULL;
            if (parse_json_str(nv, &name)) {
                int w = (int)strtol(wv, NULL, 10);
                int h = (int)strtol(hv, NULL, 10);
                int idx;
                if ((idx = parse_img_idx(name, "Images/Item_", 5456)) >= 0) {
                    item_sz[idx][0] = (uint16_t)w; item_sz[idx][1] = (uint16_t)h;
                } else if ((idx = parse_img_idx(name, "Images/NPC_", 688)) >= 0) {
                    npc_sz[idx][0] = (uint16_t)w; npc_sz[idx][1] = (uint16_t)h;
                } else if ((idx = parse_img_idx(name, "Images/Projectile_", 1022)) >= 0) {
                    proj_sz[idx][0] = (uint16_t)w; proj_sz[idx][1] = (uint16_t)h;
                }
                free(name);
            }
        }
        if (!nl) break;
        line = nl + 1;
    }
    free(meta);

    /* Pass 2: tModLoader manifest.jsonl */
    char *man = read_file(man_p, NULL);
    for (char *line = man; *line; ) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        const char *kv = jl_find_val(line, "kind");
        if (kv && strncmp(kv, "\"texture\"", 9) == 0) {
            const char *ov = jl_find_val(line, "output_path");
            const char *wv = jl_find_val(line, "width");
            const char *hv = jl_find_val(line, "height");
            if (ov && wv && hv) {
                char *op = NULL;
                if (parse_json_str(ov, &op)) {
                    int w = (int)strtol(wv, NULL, 10);
                    int h = (int)strtol(hv, NULL, 10);
                    int idx;
                    if ((idx = parse_img_idx(op, "Images/Item_", 5456)) >= 0) {
                        item_sz[idx][0] = (uint16_t)w; item_sz[idx][1] = (uint16_t)h;
                    } else if ((idx = parse_img_idx(op, "Images/NPC_", 688)) >= 0) {
                        npc_sz[idx][0] = (uint16_t)w; npc_sz[idx][1] = (uint16_t)h;
                    } else if ((idx = parse_img_idx(op, "Images/Projectile_", 1022)) >= 0) {
                        proj_sz[idx][0] = (uint16_t)w; proj_sz[idx][1] = (uint16_t)h;
                    }
                    free(op);
                }
            }
        }
        if (!nl) break;
        line = nl + 1;
    }
    free(man);

    /* Pass 3: TextureCopyLoad from ItemID.cs */
    char *itemid = read_file(itemid_p, NULL);
    const char *tc = strstr(itemid, "TextureCopyLoad = Factory.CreateIntSet(-1, ");
    if (!tc) die("texture-sizes: TextureCopyLoad not found");
    tc += 43;
    const char *tce = strchr(tc, ')');
    if (!tce) die("texture-sizes: TextureCopyLoad unclosed");
    int copy_map[5456];
    for (int i = 0; i < 5456; i++) copy_map[i] = -1;
    const char *p = tc;
    while (p < tce) {
        while (p < tce && !isdigit((unsigned char)*p) && *p != '-') p++;
        if (p >= tce) break;
        char *ep = NULL;
        int k = (int)strtol(p, &ep, 10);
        p = ep;
        while (p < tce && !isdigit((unsigned char)*p) && *p != '-') p++;
        if (p >= tce) break;
        int v = (int)strtol(p, &ep, 10);
        p = ep;
        if (k >= 0 && k < 5456) copy_map[k] = v;
    }
    for (int i = 0; i < 5456; i++) {
        if (copy_map[i] >= 0 && copy_map[i] < 5456) {
            item_sz[i][0] = item_sz[copy_map[i]][0];
            item_sz[i][1] = item_sz[copy_map[i]][1];
        }
    }
    free(itemid);

    FILE *f = open_out(out_p);
    fputs("/* Texture sizes (TextureAssets.Item / Npc / Projectile Width, Height)\n"
          " * for the client-faithful full mode (oracle strip 0083). Item sizes follow\n"
          " * ItemID.Sets.TextureCopyLoad (AssetInitializer.cs:131-133). {0, 0} is a\n"
          " * type with no texture. Generated by tools/tables/gen_texture_sizes.py from\n"
          " * asset_meta.jsonl with tModLoader's release_extras images over it (strip\n"
          " * 0104, Main.TML.cs:517-521); do not hand-edit. */\n\n"
          "#include \"terraria/tables/texture_sizes.h\"\n\n", f);

    const char *names[3] = { "item", "npc", "proj" };
    const int counts[3] = { 5456, 688, 1022 };
    uint16_t (*arrs[3])[2] = { item_sz, npc_sz, proj_sz };
    for (int t = 0; t < 3; t++) {
        fprintf(f, "static const uint16_t k_%s_sizes[%d][2] = {\n", names[t], counts[t]);
        for (int i = 0; i < counts[t]; i += 8) {
            fputs("    ", f);
            for (int j = 0; j < 8 && i + j < counts[t]; j++) {
                if (j) fputs(", ", f);
                fprintf(f, "{%u, %u}", arrs[t][i + j][0], arrs[t][i + j][1]);
            }
            fputs(i + 8 < counts[t] ? ",\n" : "\n", f);
        }
        fputs("};\n\n", f);
    }
    for (int t = 0; t < 3; t++) {
        fprintf(f, "int tr_%s_texture_size(int32_t type, int32_t *width, int32_t *height)\n"
                   "{\n"
                   "    if (type < 0 || type >= %d || k_%s_sizes[type][0] == 0)\n"
                   "        return 0;\n"
                   "    *width = k_%s_sizes[type][0];\n"
                   "    *height = k_%s_sizes[type][1];\n"
                   "    return 1;\n"
                   "}%s", names[t], counts[t], names[t], names[t], names[t], t < 2 ? "\n\n" : "\n");
    }
    close_out(f);
    return 0;
}

/* ---- 6. mount-data ---- */
typedef struct {
    const char *name;
    char kind; /* 'i', 'b', 'f' */
} mcol_t;

static const mcol_t k_mount_cols[] = {
    {"spawnDust", 'i'}, {"spawnDustNoGravity", 'b'}, {"buff", 'i'}, {"extraBuff", 'i'},
    {"heightBoost", 'i'}, {"flightTimeMax", 'i'}, {"fallDamage", 'f'}, {"runSpeed", 'f'},
    {"dashSpeed", 'f'}, {"acceleration", 'f'}, {"jumpHeight", 'i'}, {"jumpSpeed", 'f'},
    {"swimSpeed", 'f'}, {"constantJump", 'b'}, {"fatigueMax", 'i'}, {"abilityChargeMax", 'i'},
    {"abilityCooldown", 'i'}, {"abilityDuration", 'i'}, {"standingFrameStart", 'i'},
    {"standingFrameCount", 'i'}, {"standingFrameDelay", 'i'}, {"runningFrameStart", 'i'},
    {"runningFrameCount", 'i'}, {"runningFrameDelay", 'i'}, {"flyingFrameStart", 'i'},
    {"flyingFrameCount", 'i'}, {"flyingFrameDelay", 'i'}, {"inAirFrameStart", 'i'},
    {"inAirFrameCount", 'i'}, {"inAirFrameDelay", 'i'}, {"idleFrameStart", 'i'},
    {"idleFrameCount", 'i'}, {"idleFrameDelay", 'i'}, {"idleFrameLoop", 'b'},
    {"swimFrameStart", 'i'}, {"swimFrameCount", 'i'}, {"swimFrameDelay", 'i'},
    {"dashingFrameStart", 'i'}, {"dashingFrameCount", 'i'}, {"dashingFrameDelay", 'i'},
    {"Minecart", 'b'}, {"MinecartDirectional", 'b'}, {"usesHover", 'b'},
    {"blockExtraJumps", 'b'}, {"emitsLight", 'b'}, {"xOffset", 'i'}, {"yOffset", 'i'},
    {"playerHeadOffset", 'i'}, {"bodyFrame", 'i'}, {"totalFrames", 'i'},
    {"lightColor.X", 'f'}, {"lightColor.Y", 'f'}, {"lightColor.Z", 'f'},
};

static void fmt_c_f32(float x, char out[32])
{
    for (int p = 1; p < 12; p++) {
        snprintf(out, 32, "%.*f", p, (double)x);
        if ((float)strtod(out, NULL) == x) break;
    }
    strcat(out, "f");
}

static int cmd_mount_data(int argc, char **argv)
{
    const char *dump_p = NULL, *out_p = NULL;
    int check_only = 0;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_p = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_p = argv[++i];
        else if (strcmp(argv[i], "--check") == 0) check_only = 1;
    }
    if (!dump_p || !out_p) die("mount-data: --dump and --out required");

    enum { MOUNT_COUNT = 54, YOFF_MAX = 32, NCOLS = (int)(sizeof(k_mount_cols) / sizeof(k_mount_cols[0])) };
    char *rows[MOUNT_COUNT];
    memset(rows, 0, sizeof(rows));

    char *raw = read_file(dump_p, NULL);
    for (char *line = raw; *line; ) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        const char *tv = jl_find_val(line, "type");
        if (tv) {
            int t = (int)strtol(tv, NULL, 10);
            if (t >= 0 && t < MOUNT_COUNT) rows[t] = line;
        }
        if (!nl) break;
        line = nl + 1;
    }
    for (int i = 0; i < MOUNT_COUNT; i++) {
        if (!rows[i]) die("mount-data: missing mount row");
    }

    char *buf = NULL;
    size_t blen = 0;
    FILE *f = open_memstream(&buf, &blen);
    if (!f) die("open_memstream");

    fputs("/* Generated by tools/tables/gen_mount_data.py from the oracle's\n"
          " * Mount.mounts data (Mount.Initialize Mount.cs:428), read off the state\n"
          " * logs of the tbl-mount-N runs. Do not hand-edit. */\n"
          "enum { TR_MOUNT_YOFF_MAX = 32 };\n\n"
          "/* spawn_dust, spawn_dust_no_gravity, buff, extra_buff, height_boost, flight_time_max, fall_damage, run_speed, dash_speed, acceleration, jump_height, jump_speed, swim_speed, constant_jump, fatigue_max, ability_charge_max, ability_cooldown, ability_duration, standing_frame_start, standing_frame_count, standing_frame_delay, running_frame_start, running_frame_count, running_frame_delay, flying_frame_start, flying_frame_count, flying_frame_delay, in_air_frame_start, in_air_frame_count, in_air_frame_delay, idle_frame_start, idle_frame_count, idle_frame_delay, idle_frame_loop, swim_frame_start, swim_frame_count, swim_frame_delay, dashing_frame_start, dashing_frame_count, dashing_frame_delay, minecart, minecart_directional, uses_hover, block_extra_jumps, emits_light, x_offset, y_offset, player_head_offset, body_frame, total_frames, light_r, light_g, light_b */\n"
          "static const tr_mount_data_t k_mounts[TR_MOUNT_COUNT] = {\n", f);

    int yoffs[MOUNT_COUNT][YOFF_MAX];
    int yoff_n[MOUNT_COUNT];
    memset(yoffs, 0, sizeof(yoffs));
    memset(yoff_n, 0, sizeof(yoff_n));

    for (int t = 0; t < MOUNT_COUNT; t++) {
        const char *fields = jl_find_val(rows[t], "fields");
        if (!fields) die("mount-data: missing fields");
        fprintf(f, "    /* %d */ { ", t);
        for (int c = 0; c < NCOLS; c++) {
            if (c) fputs(", ", f);
            const char *v = jl_find_val(fields, k_mount_cols[c].name);
            if (!v) {
                fprintf(stderr, "mount %d missing %s\n", t, k_mount_cols[c].name);
                exit(1);
            }
            if (k_mount_cols[c].kind == 'i') {
                fprintf(f, "%ld", strtol(v, NULL, 10));
            } else if (k_mount_cols[c].kind == 'b') {
                fputc(strncmp(v, "true", 4) == 0 ? '1' : '0', f);
            } else {
                char fbuf[32];
                fmt_c_f32((float)strtod(v, NULL), fbuf);
                fputs(fbuf, f);
            }
        }
        fputs(" },\n", f);

        const char *yv = jl_find_val(rows[t], "playerYOffsets");
        if (!yv || *yv != '[') die("mount-data: missing playerYOffsets");
        yv++;
        int yn = 0;
        while (*yv && *yv != ']') {
            while (*yv && !isdigit((unsigned char)*yv) && *yv != '-' && *yv != ']') yv++;
            if (*yv == ']' || !*yv) break;
            if (yn >= YOFF_MAX) die("mount-data: playerYOffsets overflow");
            char *ep = NULL;
            yoffs[t][yn++] = (int)strtol(yv, &ep, 10);
            yv = ep;
        }
        yoff_n[t] = yn;
    }

    fputs("};\n\nstatic const int32_t k_mount_yoff[TR_MOUNT_COUNT][TR_MOUNT_YOFF_MAX] = {\n", f);
    for (int t = 0; t < MOUNT_COUNT; t++) {
        fprintf(f, "    /* %d */ { ", t);
        for (int j = 0; j < YOFF_MAX; j++) {
            if (j) fputs(", ", f);
            fprintf(f, "%d", yoffs[t][j]);
        }
        fputs(" },\n", f);
    }
    fputs("};\n\nstatic const int32_t k_mount_yoff_n[TR_MOUNT_COUNT] = {\n    ", f);
    for (int t = 0; t < MOUNT_COUNT; t++) {
        if (t) fputs(", ", f);
        fprintf(f, "%d", yoff_n[t]);
    }
    fputs("\n};\n\n", f);
    fclose(f);

    if (check_only) {
        size_t elen = 0;
        char *existing = read_file(out_p, &elen);
        int same = (elen == blen && memcmp(existing, buf, blen) == 0);
        free(existing);
        free(buf);
        free(raw);
        if (!same) die("mount-data: stale generated file");
        printf("PASS mount_data %d rows\n", MOUNT_COUNT);
        return 0;
    }

    FILE *of = open_out(out_p);
    if (fwrite(buf, 1, blen, of) != blen) die("fwrite");
    close_out(of);
    free(buf);
    free(raw);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: gen_small_tables <drink-colors|npc-names|proj-names|npc-credit-ids|texture-sizes|mount-data> ...\n");
        return 2;
    }
    const char *cmd = argv[1];
    if (strcmp(cmd, "drink-colors") == 0) return cmd_drink_colors(argc - 2, argv + 2);
    if (strcmp(cmd, "npc-names") == 0) return cmd_npc_names(argc - 2, argv + 2);
    if (strcmp(cmd, "proj-names") == 0) return cmd_proj_names(argc - 2, argv + 2);
    if (strcmp(cmd, "npc-credit-ids") == 0) return cmd_npc_credit_ids(argc - 2, argv + 2);
    if (strcmp(cmd, "texture-sizes") == 0) return cmd_texture_sizes(argc - 2, argv + 2);
    if (strcmp(cmd, "mount-data") == 0) return cmd_mount_data(argc - 2, argv + 2);
    fprintf(stderr, "gen_small_tables: unknown command %s\n", cmd);
    return 2;
}
