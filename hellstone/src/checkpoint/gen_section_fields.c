/* Generate section_fields.inc from the hardened schema.bin plus packed
 * section names from one boundary. Not a product command. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static const uint32_t k_sha256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u,
    0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u,
    0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
    0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
    0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au,
    0x5b9cca4fu, 0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

typedef struct {
    uint32_t s[8];
    uint64_t bits;
    uint8_t buf[64];
    size_t len;
} sha256_t;

static uint32_t rotr32(uint32_t x, int n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(sha256_t *c, const uint8_t block[64])
{
    uint32_t w[64];
    int i;
    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24)
             | ((uint32_t)block[i * 4 + 1] << 16)
             | ((uint32_t)block[i * 4 + 2] << 8)
             | (uint32_t)block[i * 4 + 3];
    }
    for (i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = c->s[0], b = c->s[1], cc = c->s[2], d = c->s[3];
    uint32_t e = c->s[4], f = c->s[5], g = c->s[6], h = c->s[7];
    for (i = 0; i < 64; i++) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + k_sha256[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1; d = cc; cc = b; b = a; a = t1 + t2;
    }
    c->s[0] += a; c->s[1] += b; c->s[2] += cc; c->s[3] += d;
    c->s[4] += e; c->s[5] += f; c->s[6] += g; c->s[7] += h;
}

static void sha256_init(sha256_t *c)
{
    c->s[0] = 0x6a09e667u; c->s[1] = 0xbb67ae85u; c->s[2] = 0x3c6ef372u; c->s[3] = 0xa54ff53au;
    c->s[4] = 0x510e527fu; c->s[5] = 0x9b05688cu; c->s[6] = 0x1f83d9abu; c->s[7] = 0x5be0cd19u;
    c->bits = 0; c->len = 0;
}

static void sha256_update(sha256_t *c, const uint8_t *data, size_t n)
{
    c->bits += (uint64_t)n * 8u;
    while (n > 0) {
        size_t room = 64 - c->len;
        size_t take = n < room ? n : room;
        memcpy(c->buf + c->len, data, take);
        c->len += take; data += take; n -= take;
        if (c->len == 64) { sha256_transform(c, c->buf); c->len = 0; }
    }
}

static void sha256_final(sha256_t *c, uint8_t out[32])
{
    uint8_t pad[64];
    uint8_t lenb[8];
    uint64_t bits = c->bits;
    size_t i;
    pad[0] = 0x80;
    memset(pad + 1, 0, 63);
    if (c->len < 56)
        sha256_update(c, pad, 56 - c->len);
    else
        sha256_update(c, pad, 64 - c->len + 56);
    for (i = 0; i < 8; i++)
        lenb[7 - i] = (uint8_t)((bits >> (i * 8)) & 0xffu);
    sha256_update(c, lenb, 8);
    for (i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)((c->s[i] >> 24) & 0xffu);
        out[i * 4 + 1] = (uint8_t)((c->s[i] >> 16) & 0xffu);
        out[i * 4 + 2] = (uint8_t)((c->s[i] >> 8) & 0xffu);
        out[i * 4 + 3] = (uint8_t)(c->s[i] & 0xffu);
    }
}

static void hex32(const uint8_t in[32], char out[65])
{
    static const char *hex = "0123456789abcdef";
    int i;
    for (i = 0; i < 32; i++) {
        out[i * 2] = hex[(in[i] >> 4) & 0xfu];
        out[i * 2 + 1] = hex[in[i] & 0xfu];
    }
    out[64] = 0;
}

static uint8_t *read_file(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    long sz;
    uint8_t *buf;
    if (!f) { fprintf(stderr, "cannot open %s\n", path); return NULL; }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return NULL; }
    if ((size_t)sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf); fclose(f); return NULL;
    }
    fclose(f);
    buf[sz] = 0;
    *n = (size_t)sz;
    return buf;
}

typedef struct {
    const uint8_t *p;
    size_t n;
    size_t o;
    int error;
} bin_t;

static int need(bin_t *b, size_t n)
{
    if (b->error) return 0;
    if (b->o > b->n || n > b->n - b->o) {
        b->error = 1;
        return 0;
    }
    return 1;
}

static uint8_t rd_u8(bin_t *b)
{
    if (!need(b, 1)) return 0;
    return b->p[b->o++];
}

static uint32_t rd_u32(bin_t *b)
{
    uint32_t v;
    if (!need(b, 4)) return 0;
    v = (uint32_t)b->p[b->o]
      | ((uint32_t)b->p[b->o + 1] << 8)
      | ((uint32_t)b->p[b->o + 2] << 16)
      | ((uint32_t)b->p[b->o + 3] << 24);
    b->o += 4;
    return v;
}

static int32_t rd_i32(bin_t *b) { return (int32_t)rd_u32(b); }

static char *rd_str(bin_t *b)
{
    int32_t n = rd_i32(b);
    char *s;
    if (b->error || n < 0) {
        b->error = 1;
        return NULL;
    }
    if (!need(b, (size_t)n)) return NULL;
    s = (char *)malloc((size_t)n + 1u);
    if (!s) return NULL;
    memcpy(s, b->p + b->o, (size_t)n);
    s[n] = 0;
    b->o += (size_t)n;
    return s;
}

typedef struct {
    char *path;
    char *section;
    char *declaring_type;
    char *name;
    char *clr_type;
    uint8_t kind;
    uint8_t action;
    uint8_t is_static;
} field_t;

typedef struct {
    char *declaring_type;
    char *name;
    uint8_t kind;
    char *clr_type;
} layout_field_t;

typedef struct {
    char *wire_type;
    char *base_type;
    uint32_t field_count;
    layout_field_t *fields;
} layout_t;

static void emit_cstr(FILE *out, const char *s)
{
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    fputc('"', out);
    for (; *p; p++) {
        if (*p == '\\' || *p == '"') {
            fputc('\\', out);
            fputc((int)*p, out);
        } else {
            fputc((int)*p, out);
        }
    }
    fputc('"', out);
}

static const field_t *lookup_path(const field_t *fields, uint32_t n, const char *path)
{
    uint32_t i;
    const field_t *any = NULL;
    for (i = 0; i < n; i++) {
        if (strcmp(fields[i].path, path) != 0) continue;
        if (fields[i].action == 0) return &fields[i];
        if (!any) any = &fields[i];
    }
    return any;
}

static int packed_names(const char *dir, const char *file, char ***out, int *count)
{
    char path[4096];
    uint8_t *data;
    size_t n;
    bin_t b;
    uint32_t mag, ver;
    int32_t cnt, i;
    char **names;
    int pn = snprintf(path, sizeof(path), "%s/%s", dir, file);
    if (pn < 0 || (size_t)pn >= sizeof(path)) return -1;
    data = read_file(path, &n);
    if (!data) return -1;
    b.p = data; b.n = n; b.o = 0; b.error = 0;
    mag = rd_u32(&b);
    ver = rd_u32(&b);
    cnt = rd_i32(&b);
    if (b.error || mag != 0x31474D4Cu || ver != 1 || cnt < 0) {
        free(data);
        return -1;
    }
    names = (char **)calloc((size_t)cnt, sizeof(char *));
    if (!names) { free(data); return -1; }
    for (i = 0; i < cnt; i++) {
        names[i] = rd_str(&b);
        {
            int32_t ln = rd_i32(&b);
            if (ln < 0 || !need(&b, (size_t)ln)) { free(data); return -1; }
            b.o += (size_t)ln;
        }
        if (!names[i]) { free(data); return -1; }
    }
    if (b.error || b.o != b.n) {
        free(data);
        return -1;
    }
    free(data);
    *out = names;
    *count = (int)cnt;
    return 0;
}

int main(int argc, char **argv)
{
    uint8_t *data;
    size_t n;
    bin_t b;
    uint32_t magic, fmt, schema_ver, field_count;
    uint32_t include_count, skip_count, census_read, census_method;
    uint32_t layout_count, li, fi;
    field_t *fields;
    layout_t *layouts;
    uint32_t i;
    uint8_t digest[32];
    char hex[65];
    sha256_t sh;
    FILE *out;
    char **packed[6];
    int packed_n[6];
    const char *packed_files[6] = {
        "world_globals.bin", "generation_globals.bin", "structures.bin",
        "collections.bin", "work.bin", "random.bin"
    };
    const char *packed_idents[6] = {
        "k_world_globals_fields", "k_generation_globals_fields", "k_structures_fields",
        "k_collections_fields", "k_work_fields", "k_random_fields"
    };

    if (argc != 4) {
        fprintf(stderr, "usage: gen_section_fields SCHEMA.bin PACKED_SECTIONS_DIR OUT.inc\n");
        return 1;
    }
    data = read_file(argv[1], &n);
    if (!data) return 1;
    sha256_init(&sh);
    sha256_update(&sh, data, n);
    sha256_final(&sh, digest);
    hex32(digest, hex);

    b.p = data; b.n = n; b.o = 0; b.error = 0;
    magic = rd_u32(&b);
    fmt = rd_u32(&b);
    schema_ver = rd_u32(&b);
    field_count = rd_u32(&b);
    include_count = rd_u32(&b);
    skip_count = rd_u32(&b);
    census_read = rd_u32(&b);
    census_method = rd_u32(&b);
    if (b.error || magic != 0x53434D4Cu || fmt != 2 || schema_ver != 1) {
        fprintf(stderr, "bad schema header magic=%u fmt=%u ver=%u (need format 2 schema 1)\n",
                magic, fmt, schema_ver);
        return 1;
    }
    fields = (field_t *)calloc(field_count, sizeof(field_t));
    if (!fields) return 1;
    for (i = 0; i < field_count; i++) {
        char *reason, *evidence;
        fields[i].path = rd_str(&b);
        fields[i].section = rd_str(&b);
        fields[i].declaring_type = rd_str(&b);
        fields[i].name = rd_str(&b);
        fields[i].clr_type = rd_str(&b);
        fields[i].kind = rd_u8(&b);
        fields[i].action = rd_u8(&b);
        fields[i].is_static = rd_u8(&b);
        reason = rd_str(&b);
        evidence = rd_str(&b);
        free(reason); free(evidence);
        if (!fields[i].path || !fields[i].section || !fields[i].declaring_type
            || !fields[i].name || !fields[i].clr_type) {
            fprintf(stderr, "truncated schema field %u\n", i);
            return 1;
        }
    }
    layout_count = rd_u32(&b);
    layouts = (layout_t *)calloc(layout_count, sizeof(layout_t));
    if (!layouts) return 1;
    for (li = 0; li < layout_count; li++) {
        layouts[li].wire_type = rd_str(&b);
        layouts[li].base_type = rd_str(&b);
        layouts[li].field_count = rd_u32(&b);
        layouts[li].fields = (layout_field_t *)calloc(layouts[li].field_count, sizeof(layout_field_t));
        if (layouts[li].field_count && !layouts[li].fields) return 1;
        for (fi = 0; fi < layouts[li].field_count; fi++) {
            layouts[li].fields[fi].declaring_type = rd_str(&b);
            layouts[li].fields[fi].name = rd_str(&b);
            layouts[li].fields[fi].kind = rd_u8(&b);
            layouts[li].fields[fi].clr_type = rd_str(&b);
            if (!layouts[li].fields[fi].declaring_type || !layouts[li].fields[fi].name
                || !layouts[li].fields[fi].clr_type) {
                fprintf(stderr, "truncated layout %u field %u\n", li, fi);
                return 1;
            }
        }
        if (!layouts[li].wire_type || !layouts[li].base_type) {
            fprintf(stderr, "truncated layout %u\n", li);
            return 1;
        }
    }
    if (b.error || b.o != b.n) {
        fprintf(stderr, "trailing schema bytes %zu/%zu\n", b.o, b.n);
        return 1;
    }

    for (i = 0; i < 6; i++) {
        if (packed_names(argv[2], packed_files[i], &packed[i], &packed_n[i]) != 0) {
            fprintf(stderr, "cannot read packed %s\n", packed_files[i]);
            return 1;
        }
    }

    out = fopen(argv[3], "w");
    if (!out) { fprintf(stderr, "cannot write %s\n", argv[3]); return 1; }
    fprintf(out, "/* Generated from hardened luminite-checkpoint.schema.bin format 2.\n");
    fprintf(out, " * schema_sha256 %s\n", hex);
    fprintf(out, " * include_count %u skip_count %u layouts %u\n",
            include_count, skip_count, layout_count);
    fprintf(out, " * census_read %u census_method %u\n", census_read, census_method);
    fprintf(out, " * Do not hand-edit.\n");
    fprintf(out, " */\n");
    fprintf(out, "#define TR_CK_SCHEMA_SHA256_HEX \"%s\"\n", hex);
    fprintf(out, "#define TR_CK_SCHEMA_FORMAT 2\n\n");

    for (i = 0; i < 6; i++) {
        int pi;
        fprintf(out, "static const char *const %s[] = {\n", packed_idents[i]);
        for (pi = 0; pi < packed_n[i]; pi++) {
            fprintf(out, "    ");
            emit_cstr(out, packed[i][pi]);
            fprintf(out, ",\n");
        }
        fprintf(out, "};\n");
        fprintf(out, "static const uint8_t %s_kinds[] = {\n", packed_idents[i]);
        for (pi = 0; pi < packed_n[i]; pi++) {
            const field_t *sf = lookup_path(fields, field_count, packed[i][pi]);
            uint8_t kind = 6;
            if (sf) kind = sf->kind;
            else if (strcmp(packed[i][pi], "WorldGen._postGenActions.Count") == 0) kind = 6;
            else {
                fprintf(stderr, "no schema kind for packed field %s\n", packed[i][pi]);
                return 1;
            }
            fprintf(out, "    %u,\n", (unsigned)kind);
        }
        fprintf(out, "};\n");
        fprintf(out, "static const char *const %s_clr[] = {\n", packed_idents[i]);
        for (pi = 0; pi < packed_n[i]; pi++) {
            const field_t *sf = lookup_path(fields, field_count, packed[i][pi]);
            const char *clr = "System.Int32";
            if (sf) clr = sf->clr_type;
            else if (strcmp(packed[i][pi], "WorldGen._postGenActions.Count") == 0)
                clr = "System.Int32";
            fprintf(out, "    ");
            emit_cstr(out, clr);
            fprintf(out, ",\n");
        }
        fprintf(out, "};\n");
        fprintf(out, "enum { %s_count = %d };\n\n", packed_idents[i], packed_n[i]);
    }

    fprintf(out, "enum { k_object_layout_count = %u };\n\n", layout_count);
    for (li = 0; li < layout_count; li++) {
        fprintf(out, "static const char k_layout_wire_%u[] = ", li);
        emit_cstr(out, layouts[li].wire_type);
        fprintf(out, ";\n");
        fprintf(out, "static const char k_layout_base_%u[] = ", li);
        emit_cstr(out, layouts[li].base_type);
        fprintf(out, ";\n");
        fprintf(out, "static const char *const k_layout_names_%u[] = {\n", li);
        if (layouts[li].field_count == 0)
            fprintf(out, "    \"\",\n");
        for (fi = 0; fi < layouts[li].field_count; fi++) {
            fprintf(out, "    ");
            emit_cstr(out, layouts[li].fields[fi].name);
            fprintf(out, ",\n");
        }
        fprintf(out, "};\n");
        fprintf(out, "static const uint8_t k_layout_kinds_%u[] = {\n", li);
        if (layouts[li].field_count == 0)
            fprintf(out, "    0,\n");
        for (fi = 0; fi < layouts[li].field_count; fi++)
            fprintf(out, "    %u,\n", (unsigned)layouts[li].fields[fi].kind);
        fprintf(out, "};\n");
        fprintf(out, "static const char *const k_layout_clr_%u[] = {\n", li);
        if (layouts[li].field_count == 0)
            fprintf(out, "    \"\",\n");
        for (fi = 0; fi < layouts[li].field_count; fi++) {
            fprintf(out, "    ");
            emit_cstr(out, layouts[li].fields[fi].clr_type);
            fprintf(out, ",\n");
        }
        fprintf(out, "};\n");
        fprintf(out, "enum { k_layout_n_%u = %u };\n\n", li, layouts[li].field_count);
    }
    fprintf(out, "static const char *const k_layout_wire[] = {\n");
    for (li = 0; li < layout_count; li++)
        fprintf(out, "    k_layout_wire_%u,\n", li);
    fprintf(out, "};\n");
    fprintf(out, "static const char *const k_layout_base[] = {\n");
    for (li = 0; li < layout_count; li++)
        fprintf(out, "    k_layout_base_%u,\n", li);
    fprintf(out, "};\n");
    fprintf(out, "static const char *const *const k_layout_names[] = {\n");
    for (li = 0; li < layout_count; li++)
        fprintf(out, "    k_layout_names_%u,\n", li);
    fprintf(out, "};\n");
    fprintf(out, "static const uint8_t *const k_layout_kinds[] = {\n");
    for (li = 0; li < layout_count; li++)
        fprintf(out, "    k_layout_kinds_%u,\n", li);
    fprintf(out, "};\n");
    fprintf(out, "static const char *const *const k_layout_clr[] = {\n");
    for (li = 0; li < layout_count; li++)
        fprintf(out, "    k_layout_clr_%u,\n", li);
    fprintf(out, "};\n");
    fprintf(out, "static const int k_layout_n[] = {\n");
    for (li = 0; li < layout_count; li++)
        fprintf(out, "    k_layout_n_%u,\n", li);
    fprintf(out, "};\n");

    fclose(out);
    printf("wrote %s schema_sha256 %s fields %u includes %u layouts %u\n",
           argv[3], hex, field_count, include_count, layout_count);
    return 0;
}
