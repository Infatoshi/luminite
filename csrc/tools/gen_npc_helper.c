/* gen_npc_helper: C port of sim/sim/gen_npc_helper_sets.py.
 *
 *   gen_npc_helper --dump out/cs/tables/dump_world/npc_sets.jsonl --out FILE
 *
 * Emits sim/sim/npc_helper_sets.inc from NPCID.Sets.UsesNewTargetting.
 * Output is byte-identical to the Python generator.
 */
#include <openssl/sha.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>

#ifndef LUMINITE_ROOT
#define LUMINITE_ROOT ""
#endif

#define NPC_ID_COUNT 688

static void die(const char *msg)
{
    fprintf(stderr, "FAIL gen_npc_helper: %s\n", msg);
    exit(1);
}

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "FAIL gen_npc_helper: dump not found: %s\n", path); exit(1); }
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
    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++)
        sprintf(out + i * 2, "%02x", md[i]);
    out[64] = 0;
}

static const char *find_key(const char *line, const char *key)
{
    size_t n = strlen(key);
    const char *p = line;
    while ((p = strchr(p, '"')) != NULL) {
        if (strncmp(p + 1, key, n) == 0 && p[1 + n] == '"' && p[2 + n] == ':')
            return p + 3 + n;
        p++;
    }
    return NULL;
}

static const char *skip_ws(const char *p)
{
    while (*p && isspace((unsigned char)*p)) p++;
    return p;
}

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

int main(int argc, char **argv)
{
    const char *dump = NULL, *out_path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_path = argv[++i];
        else { fprintf(stderr, "FAIL gen_npc_helper: usage: --dump PATH --out PATH\n"); return 1; }
    }
    if (!dump || !out_path) { fprintf(stderr, "usage: gen_npc_helper --dump PATH --out PATH\n"); return 1; }

    size_t len;
    char *buf = read_file(dump, &len);
    char dump_sha[65];
    sha_hex((const unsigned char *)buf, len, dump_sha);

    int values[NPC_ID_COUNT];
    for (int i = 0; i < NPC_ID_COUNT; i++) values[i] = -1;
    char *p = buf;
    int line_no = 0;
    while (*p) {
        line_no++;
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        if (*p && *p != '\r') {
            long id = -1;
            int flag = 0;
            if (!get_int(p, "id", &id) || !get_bool(p, "UsesNewTargetting", &flag)) {
                fprintf(stderr, "FAIL gen_npc_helper: line %d missing id or UsesNewTargetting\n", line_no);
                return 1;
            }
            if (id < 0 || id >= NPC_ID_COUNT) {
                fprintf(stderr, "FAIL gen_npc_helper: line %d id %ld out of range\n", line_no, id);
                return 1;
            }
            if (values[id] != -1) {
                fprintf(stderr, "FAIL gen_npc_helper: duplicate id %ld\n", id);
                return 1;
            }
            values[id] = flag;
        }
        if (!nl) break;
        p = nl + 1;
    }
    for (int i = 0; i < NPC_ID_COUNT; i++)
        if (values[i] < 0) {
            fprintf(stderr, "FAIL gen_npc_helper: missing ids, first=%d\n", i);
            return 1;
        }

    unsigned char col[NPC_ID_COUNT];
    for (int i = 0; i < NPC_ID_COUNT; i++) col[i] = (unsigned char)values[i];
    char col_sha[65];
    sha_hex(col, sizeof col, col_sha);

    char shown[4096];
    const char *root = LUMINITE_ROOT;
    size_t rl = root ? strlen(root) : 0;
    if (rl && strncmp(dump, root, rl) == 0)
        snprintf(shown, sizeof shown, "<repo>%s", dump + rl);
    else
        snprintf(shown, sizeof shown, "%s", dump);

    FILE *f = fopen(out_path, "wb");
    if (!f) { fprintf(stderr, "FAIL gen_npc_helper: cannot write %s\n", out_path); return 1; }
    fputs("/* Generated from dump_world/npc_sets.jsonl UsesNewTargetting.\n", f);
    fputs(" * Do not hand-edit. Regenerator: gen_npc_helper_sets.py\n", f);
    fprintf(f, " * dump=%s\n", shown);
    fprintf(f, " * dump_sha256 %s\n", dump_sha);
    fprintf(f, " * uses_new_targetting_sha256 %s\n", col_sha);
    fputs(" */\n", f);
    fprintf(f, "enum { TR_NPC_HELPER_SET_COUNT = %d };\n\n", NPC_ID_COUNT);
    fputs("static const uint8_t k_npc_uses_new_targetting[TR_NPC_HELPER_SET_COUNT] = {\n", f);
    for (int i = 0; i < NPC_ID_COUNT; i++) {
        if (i % 24 == 0) fputs("    ", f);
        fprintf(f, "%d", values[i]);
        if (i + 1 < NPC_ID_COUNT)
            fputs((i % 24 == 23) ? ",\n" : ", ", f);
    }
    fputs("\n};\n\n", f);
    fclose(f);
    printf("PASS gen_npc_helper rows=%d out=%s\n", NPC_ID_COUNT, out_path);
    return 0;
}
