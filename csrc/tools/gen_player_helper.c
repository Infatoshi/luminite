/* gen_player_helper: C port of sim/sim/gen_player_helper_tables.py.
 *
 *   gen_player_helper --items item_defaults.jsonl --sets item_sets.jsonl \
 *     --ammo AmmoID.cs --ammo-tml AmmoID.TML.cs --out player_helper_tables.inc
 *
 * Emits sim/sim/player_helper_tables.inc. Byte-identical to the Python port.
 */
#include <openssl/sha.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>

#define ITEM_COUNT 5456

static void die(const char *msg) { fprintf(stderr, "FAIL gen_player_helper: %s\n", msg); exit(1); }

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "FAIL gen_player_helper: missing %s\n", path); exit(1); }
    if (fseek(f, 0, SEEK_END) != 0) die("seek");
    long n = ftell(f);
    if (n < 0) die("tell");
    rewind(f);
    char *buf = malloc((size_t)n + 1);
    if (!buf) die("out of memory");
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) die("short read");
    buf[n] = 0;
    fclose(f);
    *len = (size_t)n;
    return buf;
}

static void sha_hex(const unsigned char *buf, size_t len, char out[65])
{
    unsigned char md[SHA256_DIGEST_LENGTH];
    SHA256(buf, len, md);
    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++) sprintf(out + i * 2, "%02x", md[i]);
    out[64] = 0;
}

static const char *find_key(const char *line, const char *key)
{
    size_t n = strlen(key);
    const char *p = line;
    while ((p = strchr(p, '"')) != NULL) {
        if (strncmp(p + 1, key, n) == 0 && p[1 + n] == '"' && p[2 + n] == ':') return p + 3 + n;
        p++;
    }
    return NULL;
}

static const char *skip_ws(const char *p) { while (*p && isspace((unsigned char)*p)) p++; return p; }

static int get_int(const char *line, const char *key, long *out)
{
    const char *p = find_key(line, key);
    if (!p) return 0;
    p = skip_ws(p);
    char *end = NULL;
    errno = 0;
    long v = strtol(p, &end, 10);
    if (end == p || errno) return 0;
    *out = v;
    return 1;
}

static int get_bool(const char *line, const char *key, int *out)
{
    const char *p = find_key(line, key);
    if (!p) return 0;
    p = skip_ws(p);
    if (strncmp(p, "true", 4) == 0) { *out = 1; return 1; }
    if (strncmp(p, "false", 5) == 0) { *out = 0; return 1; }
    return 0;
}

/* Read one JSONL field for every row, indexed by id. */
static void load_field(const char *path, const char *key, int is_bool, long *ints, int *bools)
{
    size_t len;
    char *buf = read_file(path, &len);
    char *p = buf;
    int seen[ITEM_COUNT];
    memset(seen, 0, sizeof seen);
    int line_no = 0;
    while (*p) {
        line_no++;
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        if (*p && *p != '\r') {
            long id = -1;
            if (!get_int(p, "id", &id)) { fprintf(stderr, "FAIL: %s line %d missing id\n", path, line_no); exit(1); }
            if (id < 0 || id >= ITEM_COUNT) { fprintf(stderr, "FAIL: %s line %d id out of range\n", path, line_no); exit(1); }
            if (seen[id]) { fprintf(stderr, "FAIL: %s duplicate id %ld\n", path, id); exit(1); }
            seen[id] = 1;
            if (is_bool) {
                int v = 0;
                if (!get_bool(p, key, &v)) { fprintf(stderr, "FAIL: %s line %d missing %s\n", path, line_no, key); exit(1); }
                bools[id] = v;
            } else {
                long v = 0;
                if (!get_int(p, key, &v)) { fprintf(stderr, "FAIL: %s line %d missing %s\n", path, line_no, key); exit(1); }
                ints[id] = v;
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
    for (int i = 0; i < ITEM_COUNT; i++)
        if (!seen[i]) { fprintf(stderr, "FAIL: %s missing id %d\n", path, i); exit(1); }
}

static int parse_ammo_constants(const char *path, char names[][64], long *vals, int cap)
{
    size_t len;
    char *src = read_file(path, &len);
    int n = 0;
    const char *p = src;
    while ((p = strstr(p, "public static int ")) != NULL) {
        p += strlen("public static int ");
        const char *name = p;
        while (isalnum((unsigned char)*p) || *p == '_') p++;
        size_t nl = (size_t)(p - name);
        const char *eq = strchr(p, '=');
        if (!eq || !nl || nl >= 64) continue;
        const char *v = skip_ws(eq + 1);
        char *end = NULL;
        long val = strtol(v, &end, 10);
        if (end == v) continue;
        if (*skip_ws(end) != ';') continue;
        if (n == cap) die("too many AmmoID constants");
        memcpy(names[n], name, nl);
        names[n][nl] = 0;
        vals[n] = val;
        n++;
        p = end;
    }
    free(src);
    return n;
}

static int ammo_lookup(char names[][64], long *vals, int n, const char *name)
{
    for (int i = 0; i < n; i++)
        if (strcmp(names[i], name) == 0) return (int)vals[i];
    return -1;
}

/* Names inside Factory.CreateBoolSet(...) for one AmmoID.TML set. */
static int parse_ammo_set(const char *path, const char *set_name, char out[][64], int cap)
{
    size_t len;
    char *src = read_file(path, &len);
    char needle[256];
    snprintf(needle, sizeof needle, "public static bool[] %s", set_name);
    const char *p = strstr(src, needle);
    if (!p) { fprintf(stderr, "FAIL: %s missing %s\n", path, set_name); exit(1); }
    p = strstr(p, "Factory.CreateBoolSet(");
    if (!p) { fprintf(stderr, "FAIL: %s %s has no CreateBoolSet\n", path, set_name); exit(1); }
    p += strlen("Factory.CreateBoolSet(");
    const char *end = strstr(p, ");");
    if (!end) die("unterminated CreateBoolSet");
    int n = 0;
    while (p < end) {
        while (p < end && !(isalpha((unsigned char)*p) || *p == '_')) p++;
        const char *s = p;
        while (p < end && (isalnum((unsigned char)*p) || *p == '_')) p++;
        size_t l = (size_t)(p - s);
        if (!l) continue;
        char tok[64];
        if (l >= sizeof tok) continue;
        memcpy(tok, s, l); tok[l] = 0;
        if (strcmp(tok, "false") == 0 || strcmp(tok, "true") == 0 ||
            strcmp(tok, "Factory") == 0 || strcmp(tok, "CreateBoolSet") == 0) continue;
        if (n == cap) die("too many set names");
        memcpy(out[n++], tok, l + 1);
    }
    free(src);
    return n;
}

static void pack_bits(const int *flags, int n, uint8_t *out)
{
    memset(out, 0, (size_t)((n + 7) / 8));
    for (int i = 0; i < n; i++)
        if (flags[i]) out[i >> 3] |= (uint8_t)(1u << (i & 7));
}

static void emit_i32(FILE *f, const char *name, const int *vals, int n)
{
    fprintf(f, "static const int32_t %s[%d] = {\n", name, n);
    char line[512];
    strcpy(line, "    ");
    for (int i = 0; i < n; i++) {
        char tok[32];
        snprintf(tok, sizeof tok, "%d%s", vals[i], i + 1 != n ? "," : "");
        if ((int)(strlen(line) + strlen(tok) + 1) > 100) {
            fprintf(f, "%s\n", line);
            snprintf(line, sizeof line, "    %s ", tok);
        } else {
            if (strcmp(line, "    ") != 0) strcat(line, " ");
            strcat(line, tok);
        }
    }
    size_t l = strlen(line);
    while (l && line[l - 1] == ' ') line[--l] = 0;
    fprintf(f, "%s\n};\n", line);
}

static void emit_u8(FILE *f, const char *name, const uint8_t *vals, int n)
{
    fprintf(f, "static const uint8_t %s[%d] = {\n", name, n);
    char line[512];
    strcpy(line, "    ");
    for (int i = 0; i < n; i++) {
        char tok[32];
        snprintf(tok, sizeof tok, "0x%02xu%s", vals[i], i + 1 != n ? "," : "");
        if ((int)(strlen(line) + strlen(tok) + 1) > 100) {
            fprintf(f, "%s\n", line);
            snprintf(line, sizeof line, "    %s ", tok);
        } else {
            if (strcmp(line, "    ") != 0) strcat(line, " ");
            strcat(line, tok);
        }
    }
    size_t l = strlen(line);
    while (l && line[l - 1] == ' ') line[--l] = 0;
    fprintf(f, "%s\n};\n", line);
}

int main(int argc, char **argv)
{
    const char *items = NULL, *sets = NULL, *ammo = NULL, *ammo_tml = NULL, *out_path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--items") == 0) items = argv[++i];
        else if (strcmp(argv[i], "--sets") == 0) sets = argv[++i];
        else if (strcmp(argv[i], "--ammo") == 0) ammo = argv[++i];
        else if (strcmp(argv[i], "--ammo-tml") == 0) ammo_tml = argv[++i];
        else if (strcmp(argv[i], "--out") == 0) out_path = argv[++i];
        else { fprintf(stderr, "FAIL gen_player_helper: unknown arg %s\n", argv[i]); return 1; }
    }
    if (!items || !sets || !ammo || !ammo_tml || !out_path) { fprintf(stderr, "missing args\n"); return 1; }

    long damage[ITEM_COUNT], use_ammo[ITEM_COUNT];
    int nebula[ITEM_COUNT], specialist[ITEM_COUNT];
    load_field(items, "damage", 0, damage, NULL);
    load_field(items, "useAmmo", 0, use_ammo, NULL);
    load_field(sets, "NebulaPickup", 1, NULL, nebula);
    load_field(sets, "IsRangedSpecialistWeapon", 1, NULL, specialist);

    char names[4096][64];
    long vals[4096];
    int nc = parse_ammo_constants(ammo, names, vals, 4096);
    if (!nc) die("no AmmoID constants");

    char setnames[4096][64];
    int arrow[ITEM_COUNT] = {0}, bullet[ITEM_COUNT] = {0}, spammo[ITEM_COUNT] = {0};
    int k;
    k = parse_ammo_set(ammo_tml, "IsArrow", setnames, 4096);
    for (int i = 0; i < k; i++) { int v = ammo_lookup(names, vals, nc, setnames[i]); if (v < 0 || v >= ITEM_COUNT) die("bad AmmoID.IsArrow"); arrow[v] = 1; }
    k = parse_ammo_set(ammo_tml, "IsBullet", setnames, 4096);
    for (int i = 0; i < k; i++) { int v = ammo_lookup(names, vals, nc, setnames[i]); if (v < 0 || v >= ITEM_COUNT) die("bad AmmoID.IsBullet"); bullet[v] = 1; }
    k = parse_ammo_set(ammo_tml, "IsSpecialist", setnames, 4096);
    for (int i = 0; i < k; i++) { int v = ammo_lookup(names, vals, nc, setnames[i]); if (v < 0 || v >= ITEM_COUNT) die("bad AmmoID.IsSpecialist"); spammo[v] = 1; }

    size_t ilen, slen;
    char *ibuf = read_file(items, &ilen), *sbuf = read_file(sets, &slen);
    char isha[65], ssha[65];
    sha_hex((unsigned char *)ibuf, ilen, isha);
    sha_hex((unsigned char *)sbuf, slen, ssha);

    int32_t d32[ITEM_COUNT], u32[ITEM_COUNT];
    for (int i = 0; i < ITEM_COUNT; i++) { d32[i] = (int32_t)damage[i]; u32[i] = (int32_t)use_ammo[i]; }
    uint8_t neb[(ITEM_COUNT + 7) / 8], spec[(ITEM_COUNT + 7) / 8];
    uint8_t arr[(ITEM_COUNT + 7) / 8], bul[(ITEM_COUNT + 7) / 8], spa[(ITEM_COUNT + 7) / 8];
    pack_bits(nebula, ITEM_COUNT, neb);
    pack_bits(specialist, ITEM_COUNT, spec);
    pack_bits(arrow, ITEM_COUNT, arr);
    pack_bits(bullet, ITEM_COUNT, bul);
    pack_bits(spammo, ITEM_COUNT, spa);

    FILE *f = fopen(out_path, "wb");
    if (!f) die("cannot write output");
    fputs("/* Generated by gen_player_helper_tables.py. Do not hand-edit. */\n", f);
    fprintf(f, "#define TR_PLAYER_HELPER_ITEM_COUNT %d\n", ITEM_COUNT);
    fprintf(f, "#define TR_PLAYER_HELPER_ITEM_DEFAULTS_SHA256 \"%s\"\n", isha);
    fprintf(f, "#define TR_PLAYER_HELPER_ITEM_SETS_SHA256 \"%s\"\n\n", ssha);
    emit_i32(f, "tr_ph_item_damage", d32, ITEM_COUNT);
    fputc('\n', f);
    emit_i32(f, "tr_ph_item_use_ammo", u32, ITEM_COUNT);
    fputc('\n', f);
    emit_u8(f, "tr_ph_nebula_pickup_bits", neb, (ITEM_COUNT + 7) / 8);
    fputc('\n', f);
    emit_u8(f, "tr_ph_specialist_weapon_bits", spec, (ITEM_COUNT + 7) / 8);
    fputc('\n', f);
    emit_u8(f, "tr_ph_ammo_is_arrow_bits", arr, (ITEM_COUNT + 7) / 8);
    fputc('\n', f);
    emit_u8(f, "tr_ph_ammo_is_bullet_bits", bul, (ITEM_COUNT + 7) / 8);
    fputc('\n', f);
    emit_u8(f, "tr_ph_ammo_is_specialist_bits", spa, (ITEM_COUNT + 7) / 8);
    fclose(f);
    printf("wrote %s\n", out_path);
    return 0;
}
