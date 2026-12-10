/* gen_tod_buff_prefix.c: Faithful C port of gen_tile_object_data.py,
 * gen_buff.py, and gen_prefix.py. Byte-identical outputs.
 *
 * Subcommands:
 *   tile-object-data --dump PATH --out-c PATH --out-h PATH [--check]
 *   buff             --dump PATH --manifest PATH --out-c PATH --out-h PATH
 *   prefix           --dump PATH --manifest PATH --out-c PATH --out-h PATH
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "tg_util.h"

/* ==== 1. tile-object-data ==== */
typedef struct {
    const char *method;
    const char *ename;
} hook_map_t;

static const hook_map_t k_check_hooks[] = {
    { NULL, "TR_TOD_CHECK_NONE" },
    { "Terraria.Chest.FindEmptyChest", "TR_TOD_CHECK_FIND_EMPTY_CHEST" },
    { "Terraria.WorldGen.CanPlaceProjectilePressurePad", "TR_TOD_CHECK_PRESSURE_PAD" },
    { "Terraria.GameContent.Tile_Entities.TETeleportationPylon.PlacementPreviewHook_CheckIfCanPlace", "TR_TOD_CHECK_PYLON" },
};

static const hook_map_t k_post_hooks[] = {
    { NULL, "TR_TOD_POST_NONE" },
    { "Terraria.Chest.AfterPlacement_Hook", "TR_TOD_POST_CHEST" },
    { "Terraria.GameContent.Tile_Entities.TEItemFrame.Hook_AfterPlacement", "TR_TOD_POST_ITEM_FRAME" },
    { "Terraria.GameContent.Tile_Entities.TETrainingDummy.Hook_AfterPlacement", "TR_TOD_POST_TRAINING_DUMMY" },
    { "Terraria.GameContent.Tile_Entities.TEDisplayDoll.Hook_AfterPlacement", "TR_TOD_POST_DISPLAY_DOLL" },
    { "Terraria.GameContent.Tile_Entities.TEWeaponsRack.Hook_AfterPlacement", "TR_TOD_POST_WEAPONS_RACK" },
    { "Terraria.GameContent.Tile_Entities.TEHatRack.Hook_AfterPlacement", "TR_TOD_POST_HAT_RACK" },
    { "Terraria.GameContent.Tile_Entities.TEFoodPlatter.Hook_AfterPlacement", "TR_TOD_POST_FOOD_PLATTER" },
    { "Terraria.GameContent.Tile_Entities.TELogicSensor.Hook_AfterPlacement", "TR_TOD_POST_LOGIC_SENSOR" },
    { "Terraria.GameContent.Tile_Entities.TETeleportationPylon.PlacementPreviewHook_AfterPlacement", "TR_TOD_POST_PYLON" },
};

static const char *lookup_hook(const hook_map_t *tab, size_t n, const jval_t *m)
{
    const char *s = (m && m->type == J_STR) ? m->u.str.s : NULL;
    for (size_t i = 0; i < n; i++) {
        if (!s && !tab[i].method) return tab[i].ename;
        if (s && tab[i].method && strcmp(s, tab[i].method) == 0) return tab[i].ename;
    }
    jdom_die("unknown TileObjectData hook method");
    return NULL;
}

static int cmp_tod_row(const void *a, const void *b)
{
    const jval_t *ra = *(const jval_t *const *)a;
    const jval_t *rb = *(const jval_t *const *)b;
    int64_t ta = j_obj_get(ra, "type")->u.i, tb = j_obj_get(rb, "type")->u.i;
    if (ta != tb) return ta < tb ? -1 : 1;
    int64_t sa = j_obj_get(ra, "style")->u.i, sb = j_obj_get(rb, "style")->u.i;
    if (sa != sb) return sa < sb ? -1 : 1;
    int64_t aa = j_obj_get(ra, "alternate")->u.i, ab = j_obj_get(rb, "alternate")->u.i;
    return aa < ab ? -1 : (aa > ab ? 1 : 0);
}

typedef struct {
    int32_t *pool;
    size_t len, cap;
    int32_t **keys;
    size_t *klens;
    size_t *offs;
    size_t nk, kcap;
} i32_pool_t;

static void i32_pool_intern(i32_pool_t *p, const jval_t *v, char out[64])
{
    if (!v || v->type == J_NULL) { strcpy(out, "-1, NULL"); return; }
    size_t n = v->u.arr.n;
    if (n == 0) { strcpy(out, "0, NULL"); return; }
    int32_t *tmp = malloc(n * sizeof(int32_t));
    for (size_t i = 0; i < n; i++) tmp[i] = (int32_t)v->u.arr.items[i]->u.i;
    for (size_t i = 0; i < p->nk; i++) {
        if (p->klens[i] == n && memcmp(p->keys[i], tmp, n * sizeof(int32_t)) == 0) {
            snprintf(out, 64, "%zu, &k_pool[%zu]", n, p->offs[i]);
            free(tmp);
            return;
        }
    }
    size_t off = p->len;
    while (p->len + n > p->cap) {
        p->cap = p->cap ? p->cap * 2 : 1024;
        p->pool = realloc(p->pool, p->cap * sizeof(int32_t));
    }
    memcpy(p->pool + p->len, tmp, n * sizeof(int32_t));
    p->len += n;
    if (p->nk == p->kcap) {
        p->kcap = p->kcap ? p->kcap * 2 : 256;
        p->keys = realloc(p->keys, p->kcap * sizeof(int32_t *));
        p->klens = realloc(p->klens, p->kcap * sizeof(size_t));
        p->offs = realloc(p->offs, p->kcap * sizeof(size_t));
    }
    p->keys[p->nk] = tmp;
    p->klens[p->nk] = n;
    p->offs[p->nk] = off;
    p->nk++;
    snprintf(out, 64, "%zu, &k_pool[%zu]", n, off);
}

static void emit_tod_int_rows(FILE *f, const char *name, const char *ctype, const int32_t *vals, size_t n)
{
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += 16) {
        fputs("    ", f);
        for (size_t j = 0; j < 16 && i + j < n; j++) {
            if (j) fputs(", ", f);
            fprintf(f, "%d", vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n\n", f);
}

static int cmd_tile_object_data(int argc, char **argv)
{
    const char *dump_p = NULL, *out_c = NULL, *out_h = NULL;
    int check_only = 0;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_p = argv[++i];
        else if (strcmp(argv[i], "--out-c") == 0 && i + 1 < argc) out_c = argv[++i];
        else if (strcmp(argv[i], "--out-h") == 0 && i + 1 < argc) out_h = argv[++i];
        else if (strcmp(argv[i], "--check") == 0) check_only = 1;
    }
    if (!dump_p || !out_c || !out_h) jdom_die("tile-object-data: --dump, --out-c, --out-h required");

    jarena_t arena = {0};
    size_t nrows = 0;
    jval_t **rows = tg_load_jsonl(&arena, dump_p, &nrows, NULL);
    qsort(rows, nrows, sizeof(jval_t *), cmp_tod_row);

    int32_t ntypes = 0;
    for (size_t i = 0; i < nrows; i++) {
        int32_t t = (int32_t)j_obj_get(rows[i], "type")->u.i;
        if (t + 1 > ntypes) ntypes = t + 1;
    }

    i32_pool_t pool = {0};
    char *body_buf = NULL;
    size_t body_len = 0;
    FILE *bf = open_memstream(&body_buf, &body_len);
    for (size_t i = 0; i < nrows; i++) {
        const jval_t *r = rows[i];
        const jval_t *hc = j_obj_get(r, "hook_check_if_can_place");
        const jval_t *hp = j_obj_get(r, "hook_post_place_my_player");
        const jval_t *orig = j_obj_get(r, "origin");
        const jval_t *pfix = j_obj_get(r, "coordinate_padding_fix");
        const jval_t *ab = j_obj_get(r, "anchor_bottom");
        const jval_t *at = j_obj_get(r, "anchor_top");
        const jval_t *al = j_obj_get(r, "anchor_left");
        const jval_t *ar = j_obj_get(r, "anchor_right");
        char sh[64], svt[64], sit[64], sat[64], svw[64];
        i32_pool_intern(&pool, j_obj_get(r, "coordinate_heights"), sh);
        i32_pool_intern(&pool, j_obj_get(r, "anchor_valid_tiles"), svt);
        i32_pool_intern(&pool, j_obj_get(r, "anchor_invalid_tiles"), sit);
        i32_pool_intern(&pool, j_obj_get(r, "anchor_alternate_tiles"), sat);
        i32_pool_intern(&pool, j_obj_get(r, "anchor_valid_walls"), svw);
        int32_t rtype = (int32_t)j_obj_get(r, "type")->u.i;
        int32_t rstyle = (int32_t)j_obj_get(r, "style")->u.i;
        int po = (rtype == 171 && rstyle == -1) ? 1 : 0;
        fprintf(bf, "    { %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %s, %d, %d, %d, %d, %d, %d, "
                    "{ %d, %d, %d }, { %d, %d, %d }, { %d, %d, %d }, { %d, %d, %d }, %d, "
                    "%s, %s, %s, %s, %d, %d, %d, %d, %d, %s, %d, %d, %d, %s, %d, %d, %d },\n",
                rtype, rstyle, (int)j_obj_get(r, "alternate")->u.i,
                (int)j_obj_get(r, "width")->u.i, (int)j_obj_get(r, "height")->u.i,
                (int)orig->u.arr.items[0]->u.i, (int)orig->u.arr.items[1]->u.i,
                (int)j_obj_get(r, "coordinate_width")->u.i, (int)j_obj_get(r, "coordinate_padding")->u.i,
                (int)pfix->u.arr.items[0]->u.i, (int)pfix->u.arr.items[1]->u.i,
                sh,
                j_obj_get(r, "style_horizontal")->u.b ? 1 : 0,
                (int)j_obj_get(r, "style_multiplier")->u.i, (int)j_obj_get(r, "style_wrap_limit")->u.i,
                (int)j_obj_get(r, "style_line_skip")->u.i, (int)j_obj_get(r, "style_value")->u.i,
                (int)j_obj_get(r, "direction")->u.i,
                (int)j_obj_get(ab, "type")->u.i, (int)j_obj_get(ab, "tile_count")->u.i, (int)j_obj_get(ab, "check_start")->u.i,
                (int)j_obj_get(at, "type")->u.i, (int)j_obj_get(at, "tile_count")->u.i, (int)j_obj_get(at, "check_start")->u.i,
                (int)j_obj_get(al, "type")->u.i, (int)j_obj_get(al, "tile_count")->u.i, (int)j_obj_get(al, "check_start")->u.i,
                (int)j_obj_get(ar, "type")->u.i, (int)j_obj_get(ar, "tile_count")->u.i, (int)j_obj_get(ar, "check_start")->u.i,
                j_obj_get(r, "anchor_wall")->u.b ? 1 : 0,
                svt, sit, sat, svw,
                (int)j_obj_get(r, "water_placement")->u.i, (int)j_obj_get(r, "lava_placement")->u.i,
                (int)j_obj_get(r, "random_style_range")->u.i,
                j_obj_get(r, "flatten_anchors")->u.b ? 1 : 0,
                j_obj_get(r, "uses_custom_can_place")->u.b ? 1 : 0,
                lookup_hook(k_check_hooks, sizeof(k_check_hooks)/sizeof(k_check_hooks[0]), j_obj_get(hc, "method")),
                (int)j_obj_get(hc, "bad_return")->u.i, (int)j_obj_get(hc, "bad_response")->u.i,
                j_obj_get(hc, "processed_coordinates")->u.b ? 1 : 0,
                lookup_hook(k_post_hooks, sizeof(k_post_hooks)/sizeof(k_post_hooks[0]), j_obj_get(hp, "method")),
                (int)j_obj_get(hp, "bad_return")->u.i,
                j_obj_get(hp, "processed_coordinates")->u.b ? 1 : 0,
                po);
    }
    fclose(bf);

    int32_t *first = malloc((size_t)ntypes * sizeof(int32_t));
    int32_t *count = calloc((size_t)ntypes, sizeof(int32_t));
    for (int32_t i = 0; i < ntypes; i++) first[i] = -1;
    for (size_t i = 0; i < nrows; i++) {
        int32_t t = (int32_t)j_obj_get(rows[i], "type")->u.i;
        if (first[t] < 0) first[t] = (int32_t)i;
        count[t]++;
    }

    /* Emit header */
    char *hbuf = NULL;
    size_t hlen = 0;
    FILE *hf = open_memstream(&hbuf, &hlen);
    fputs("/* TileObjectData rows from the oracle dump (strip 0101). Generated by\n"
          " * tools/tables/gen_tile_object_data.py; do not hand-edit.\n"
          " * src/tables/tile_object_data.c. */\n\n"
          "#ifndef TERRARIA_TABLES_TILE_OBJECT_DATA_H\n"
          "#define TERRARIA_TABLES_TILE_OBJECT_DATA_H\n\n"
          "#include <stdint.h>\n\n"
          "/* AnchorType flags (Enums/AnchorType.cs). */\n"
          "enum {\n"
          "    TR_TOD_AT_SOLID_TILE = 1,\n"
          "    TR_TOD_AT_SOLID_WITH_TOP = 2,\n"
          "    TR_TOD_AT_TABLE = 4,\n"
          "    TR_TOD_AT_SOLID_SIDE = 8,\n"
          "    TR_TOD_AT_TREE = 0x10,\n"
          "    TR_TOD_AT_ALTERNATE_TILE = 0x20,\n"
          "    TR_TOD_AT_EMPTY_TILE = 0x40,\n"
          "    TR_TOD_AT_SOLID_BOTTOM = 0x80,\n"
          "    TR_TOD_AT_PLATFORM = 0x100,\n"
          "    TR_TOD_AT_PLANTER_BOX = 0x200,\n"
          "    TR_TOD_AT_PLATFORM_NON_HAMMERED = 0x400\n"
          "};\n\n"
          "/* LiquidPlacement and TileObjectDirection. */\n"
          "enum { TR_TOD_LP_ALLOWED = 0, TR_TOD_LP_NOT_ALLOWED = 1, TR_TOD_LP_ONLY_IN_LIQUID = 2,\n"
          "       TR_TOD_LP_ONLY_IN_FULL = 3 };\n"
          "enum { TR_TOD_DIR_NONE = 0, TR_TOD_DIR_PLACE_LEFT = 1, TR_TOD_DIR_PLACE_RIGHT = 2 };\n\n"
          "enum {\n", hf);
    for (size_t i = 0; i < sizeof(k_check_hooks)/sizeof(k_check_hooks[0]); i++)
        fprintf(hf, "    %s = %zu%s\n", k_check_hooks[i].ename, i, i + 1 < sizeof(k_check_hooks)/sizeof(k_check_hooks[0]) ? "," : "");
    fputs("};\n\nenum {\n", hf);
    for (size_t i = 0; i < sizeof(k_post_hooks)/sizeof(k_post_hooks[0]); i++)
        fprintf(hf, "    %s = %zu%s\n", k_post_hooks[i].ename, i, i + 1 < sizeof(k_post_hooks)/sizeof(k_post_hooks[0]) ? "," : "");
    fputs("};\n\n"
          "typedef struct {\n"
          "    int32_t type;\n"
          "    int32_t count;\n"
          "    int32_t start;\n"
          "} tr_tod_anchor_t;\n\n"
          "/* A list is NULL with n == -1 when the C# array is null. */\n"
          "typedef struct {\n"
          "    int32_t tile_type;\n"
          "    int32_t sub_style;  /* -1 base data, else the SubTiles index */\n"
          "    int32_t alternate;  /* -1 the data itself, else the Alternates index */\n"
          "    int32_t width;\n"
          "    int32_t height;\n"
          "    int32_t origin_x;\n"
          "    int32_t origin_y;\n"
          "    int32_t coord_width;\n"
          "    int32_t coord_padding;\n"
          "    int32_t padfix_x;\n"
          "    int32_t padfix_y;\n"
          "    int32_t n_heights;\n"
          "    const int32_t *heights;\n"
          "    int32_t style_horizontal;\n"
          "    int32_t style_multiplier;\n"
          "    int32_t style_wrap_limit;\n"
          "    int32_t style_line_skip;\n"
          "    int32_t style;\n"
          "    int32_t direction;\n"
          "    tr_tod_anchor_t bottom;\n"
          "    tr_tod_anchor_t top;\n"
          "    tr_tod_anchor_t left;\n"
          "    tr_tod_anchor_t right;\n"
          "    int32_t anchor_wall;\n"
          "    int32_t n_valid_tiles;\n"
          "    const int32_t *valid_tiles;\n"
          "    int32_t n_invalid_tiles;\n"
          "    const int32_t *invalid_tiles;\n"
          "    int32_t n_alt_tiles;\n"
          "    const int32_t *alt_tiles;\n"
          "    int32_t n_valid_walls;\n"
          "    const int32_t *valid_walls;\n"
          "    int32_t water_placement;\n"
          "    int32_t lava_placement;\n"
          "    int32_t random_style_range;\n"
          "    int32_t flatten_anchors;\n"
          "    int32_t uses_custom_can_place;\n"
          "    int32_t check_hook;\n"
          "    int32_t check_bad_return;\n"
          "    int32_t check_bad_response;\n"
          "    int32_t check_processed;\n"
          "    int32_t post_hook;\n"
          "    int32_t post_bad_return;\n"
          "    int32_t post_processed;\n"
          "    int32_t place_override;\n"
          "} tr_tod_t;\n\n"
          "/* TileObjectData.GetTileData(type, style, alternate) TileObjectData.cs 4971-4999:\n"
          " * NULL when the type has none or style < 0. */\n"
          "const tr_tod_t *tr_tod_get(int32_t type, int32_t style, int32_t alternate);\n"
          "/* GetTileData(type, style).AlternatesCount. */\n"
          "int32_t tr_tod_alternates_count(int32_t type, int32_t style);\n"
          "/* TileObjectData.CustomPlace TileObjectData.cs 4900-4917. */\n"
          "int tr_tod_custom_place(int32_t type, int32_t style);\n"
          "/* _data[type] != null. */\n"
          "int tr_tod_has(int32_t type);\n\n"
          "#endif\n", hf);
    fclose(hf);

    /* Emit C */
    char *cbuf = NULL;
    size_t clen = 0;
    FILE *cf = open_memstream(&cbuf, &clen);
    fprintf(cf, "/* TileObjectData rows from the oracle dump (strip 0101). Generated by\n"
                " * tools/tables/gen_tile_object_data.py; do not hand-edit. */\n\n"
                "#include \"terraria/tables/tile_object_data.h\"\n\n"
                "#include <stddef.h>\n\n"
                "enum { TOD_ROWS = %zu, TOD_TYPES = %d };\n\n", nrows, ntypes);
    emit_tod_int_rows(cf, "k_pool", "int32_t", pool.pool, pool.len);
    fprintf(cf, "static const tr_tod_t k_rows[%zu] = {\n", nrows);
    fwrite(body_buf, 1, body_len, cf);
    fputs("};\n\n", cf);
    emit_tod_int_rows(cf, "k_first", "int16_t", first, (size_t)ntypes);
    emit_tod_int_rows(cf, "k_count", "uint8_t", count, (size_t)ntypes);
    fputs("static const tr_tod_t *find_row(int32_t type, int32_t style, int32_t alternate)\n"
          "{\n"
          "    int32_t i;\n\n"
          "    if (type < 0 || type >= TOD_TYPES || k_first[type] < 0)\n"
          "        return NULL;\n"
          "    for (i = k_first[type]; i < k_first[type] + k_count[type]; i++)\n"
          "        if (k_rows[i].sub_style == style && k_rows[i].alternate == alternate)\n"
          "            return &k_rows[i];\n"
          "    return NULL;\n"
          "}\n\n"
          "static const tr_tod_t *sub_or_base(int32_t type, int32_t style, int32_t *sub)\n"
          "{\n"
          "    /* GetTileData TileObjectData.cs 4983-4988 / CustomPlace 4909-4914. */\n"
          "    const tr_tod_t *d = find_row(type, -1, -1);\n"
          "    const tr_tod_t *s;\n\n"
          "    *sub = -1;\n"
          "    if (!d)\n"
          "        return NULL;\n"
          "    s = find_row(type, style, -1);\n"
          "    if (s) {\n"
          "        *sub = style;\n"
          "        return s;\n"
          "    }\n"
          "    return d;\n"
          "}\n\n"
          "int tr_tod_has(int32_t type)\n"
          "{\n"
          "    return find_row(type, -1, -1) != NULL;\n"
          "}\n\n"
          "const tr_tod_t *tr_tod_get(int32_t type, int32_t style, int32_t alternate)\n"
          "{\n"
          "    int32_t sub;\n"
          "    const tr_tod_t *d;\n"
          "    const tr_tod_t *a;\n\n"
          "    if (style < 0)\n"
          "        return NULL;\n"
          "    d = sub_or_base(type, style, &sub);\n"
          "    if (!d)\n"
          "        return NULL;\n"
          "    /* alternate-- then Alternates[alternate] TileObjectData.cs 4990-4996. */\n"
          "    a = alternate >= 1 ? find_row(type, sub, alternate - 1) : NULL;\n"
          "    return a ? a : d;\n"
          "}\n\n"
          "int32_t tr_tod_alternates_count(int32_t type, int32_t style)\n"
          "{\n"
          "    int32_t sub;\n"
          "    int32_t n = 0;\n\n"
          "    if (style < 0 || !sub_or_base(type, style, &sub))\n"
          "        return 0;\n"
          "    while (find_row(type, sub, n))\n"
          "        n++;\n"
          "    return n;\n"
          "}\n\n"
          "int tr_tod_custom_place(int32_t type, int32_t style)\n"
          "{\n"
          "    int32_t sub;\n"
          "    const tr_tod_t *d;\n\n"
          "    if (style < 0)\n"
          "        return 0;\n"
          "    d = sub_or_base(type, style, &sub);\n"
          "    return d ? d->uses_custom_can_place : 0;\n"
          "}\n", cf);
    fclose(cf);

    if (check_only) {
        size_t eh = 0, ec = 0;
        char *ehb = tg_read_file(out_h, &eh);
        char *ecb = tg_read_file(out_c, &ec);
        int ok = (eh == hlen && memcmp(ehb, hbuf, hlen) == 0 && ec == clen && memcmp(ecb, cbuf, clen) == 0);
        free(ehb); free(ecb);
        if (!ok) jdom_die("tile_object_data: stale generated files");
        printf("PASS tile_object_data %zu rows\n", nrows);
    } else {
        tg_write_if_changed(out_h, hbuf, hlen);
        tg_write_if_changed(out_c, cbuf, clen);
    }
    free(hbuf); free(cbuf); free(body_buf); free(first); free(count);
    for (size_t i = 0; i < pool.nk; i++) free(pool.keys[i]);
    free(pool.keys); free(pool.klens); free(pool.offs); free(pool.pool);
    free(rows);
    jarena_free(&arena);
    return 0;
}

/* ==== 2. buff ==== */
static const char *const k_buff_bools[] = {
    "BuffID.Sets.CanBeRemovedByNetMessage",
    "BuffID.Sets.IsAFlaskBuff",
    "BuffID.Sets.IsATagBuff",
    "BuffID.Sets.IsFedState",
    "BuffID.Sets.IsWellFed",
    "BuffID.Sets.LongerExpertDebuff",
    "BuffID.Sets.NurseCannotRemoveDebuff",
    "BuffID.Sets.TimeLeftDoesNotDecrease",
    "Main.buffDoubleApply",
    "Main.buffNoSave",
    "Main.buffNoTimeDisplay",
    "Main.debuff",
    "Main.lightPet",
    "Main.meleeBuff",
    "Main.persistentBuff",
    "Main.pvpBuff",
    "Main.vanityPet",
};

static char *buff_suffix(const char *key)
{
    char *sn = NULL;
    char *out = malloc(128);
    if (strncmp(key, "BuffID.Sets.", 12) == 0) {
        sn = tg_snake(key + 12);
        snprintf(out, 128, "sets_%s", sn);
    } else if (strncmp(key, "Main.", 5) == 0) {
        sn = tg_snake(key + 5);
        snprintf(out, 128, "main_%s", sn);
    } else {
        sn = tg_snake(key);
        snprintf(out, 128, "%s", sn);
    }
    free(sn);
    return out;
}

static int cmd_buff(int argc, char **argv)
{
    const char *dump_p = NULL, *man_p = NULL, *out_c = NULL, *out_h = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_p = argv[++i];
        else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) man_p = argv[++i];
        else if (strcmp(argv[i], "--out-c") == 0 && i + 1 < argc) out_c = argv[++i];
        else if (strcmp(argv[i], "--out-h") == 0 && i + 1 < argc) out_h = argv[++i];
    }
    if (!dump_p || !man_p || !out_c || !out_h) jdom_die("buff: --dump, --manifest, --out-c, --out-h required");

    jarena_t arena = {0};
    size_t n = 0;
    char sha[65];
    jval_t **rows = tg_load_jsonl(&arena, dump_p, &n, sha);
    tg_check_manifest(&arena, man_p, "buff", sha, n);

    enum { NBOOLS = (int)(sizeof(k_buff_bools) / sizeof(k_buff_bools[0])) };
    int64_t *ids = malloc(n * sizeof(int64_t));
    uint8_t *mpres = calloc(n, 1), *mface = calloc(n, 1);
    int64_t *mid = calloc(n, sizeof(int64_t));
    uint8_t *bcols[NBOOLS];
    for (int b = 0; b < NBOOLS; b++) bcols[b] = calloc(n, 1);
    int64_t *goff = malloc(n * sizeof(int64_t));
    int64_t *gcnt = malloc(n * sizeof(int64_t));
    size_t gpcap = 256, gpn = 0;
    int64_t *gpool = malloc(gpcap * sizeof(int64_t));
    uint32_t *abits = malloc(n * sizeof(uint32_t));

    for (size_t i = 0; i < n; i++) {
        const jval_t *r = rows[i];
        ids[i] = j_obj_get(r, "id")->u.i;
        for (int b = 0; b < NBOOLS; b++)
            bcols[b][i] = j_obj_get(r, k_buff_bools[b])->u.b ? 1 : 0;
        const jval_t *m = j_obj_get(r, "BuffID.Sets.BasicMountData");
        if (m && m->type == J_OBJ) {
            mpres[i] = 1;
            mface[i] = j_obj_get(m, "faceLeft")->u.b ? 1 : 0;
            mid[i] = j_obj_get(m, "mountID")->u.i;
        }
        const jval_t *g = j_obj_get(r, "BuffID.Sets.GrantImmunityWith");
        goff[i] = (int64_t)gpn;
        gcnt[i] = (int64_t)g->u.arr.n;
        for (size_t j = 0; j < g->u.arr.n; j++) {
            if (gpn == gpcap) { gpcap *= 2; gpool = realloc(gpool, gpcap * sizeof(int64_t)); }
            gpool[gpn++] = g->u.arr.items[j]->u.i;
        }
        abits[i] = tg_parse_f32_bits(j_obj_get(r, "Main.buffAlpha"));
    }

    char *sufs[NBOOLS];
    for (int b = 0; b < NBOOLS; b++) sufs[b] = buff_suffix(k_buff_bools[b]);

    /* Header */
    char *hbuf = NULL;
    size_t hlen = 0;
    FILE *hf = open_memstream(&hbuf, &hlen);
    fprintf(hf, "/* Generated by hellstone/tools/tables/gen_buff.py. Do not edit. */\n"
                "/* dump sha256 %s rows %zu */\n\n"
                "#ifndef TERRARIA_TABLES_BUFF_H\n"
                "#define TERRARIA_TABLES_BUFF_H\n\n"
                "#include <stdbool.h>\n"
                "#include <stdint.h>\n\n"
                "#define TR_BUFF_DUMP_SHA256 \"%s\"\n"
                "#define TR_BUFF_ROW_COUNT %zu\n\n"
                "int tr_buff_row_count(void);\n"
                "const char *tr_buff_dump_sha256(void);\n"
                "int tr_buff_find(int32_t id);\n\n"
                "int32_t tr_buff_id(int row);\n"
                "bool tr_buff_sets_basic_mount_data_is_null(int row);\n"
                "bool tr_buff_sets_basic_mount_data_face_left(int row);\n"
                "int32_t tr_buff_sets_basic_mount_data_mount_id(int row);\n",
                sha, n, sha, n);
    for (int b = 0; b < NBOOLS; b++)
        fprintf(hf, "bool tr_buff_%s(int row);\n", sufs[b]);
    fputs("int tr_buff_sets_grant_immunity_with_count(int row);\n"
          "int32_t tr_buff_sets_grant_immunity_with_at(int row, int i);\n"
          "uint32_t tr_buff_main_buff_alpha_bits(int row);\n"
          "float tr_buff_main_buff_alpha(int row);\n"
          "const char *tr_buff_str(uint32_t off);\n\n"
          "#endif\n", hf);
    fclose(hf);

    /* C */
    char *cbuf = NULL;
    size_t clen = 0;
    FILE *cf = open_memstream(&cbuf, &clen);
    fprintf(cf, "/* Generated by hellstone/tools/tables/gen_buff.py. Do not edit. */\n"
                "/* dump sha256 %s rows %zu */\n\n"
                "#include \"terraria/tables/buff.h\"\n\n"
                "#include <stdio.h>\n"
                "#include <stdlib.h>\n"
                "#include <string.h>\n\n"
                "static void tr_buff_fail(const char *what)\n{\n"
                "    fprintf(stderr, \"FAIL buff table: %%s\\n\", what);\n"
                "    abort();\n}\n\n"
                "static int tr_buff_row(int row)\n{\n"
                "    if (row < 0 || row >= TR_BUFF_ROW_COUNT)\n"
                "        tr_buff_fail(\"row out of range\");\n"
                "    return row;\n}\n\n"
                "static int tr_buff_bit(const uint8_t *bits, int row)\n{\n"
                "    unsigned u = (unsigned)tr_buff_row(row);\n"
                "    return (int)((bits[u >> 3u] >> (u & 7u)) & 1u);\n}\n\n"
                "static const char tr_buff_strings[1] = {0};\n\n", sha, n);
    tg_emit_i64_array(cf, "k_tr_buff_id", "int32_t", ids, n, 16, "TR_BUFF_ROW_COUNT");
    fputc('\n', cf);
    size_t nb = 0;
    uint8_t *pk = tg_pack_bits(mpres, n, &nb);
    tg_emit_u8_array(cf, "k_tr_buff_mount_present", pk, nb, 16, "(TR_BUFF_ROW_COUNT + 7) / 8");
    free(pk); fputc('\n', cf);
    pk = tg_pack_bits(mface, n, &nb);
    tg_emit_u8_array(cf, "k_tr_buff_mount_face_left", pk, nb, 16, "(TR_BUFF_ROW_COUNT + 7) / 8");
    free(pk); fputc('\n', cf);
    tg_emit_i64_array(cf, "k_tr_buff_mount_id", tg_choose_int_ctype(mid, n), mid, n, 16, "TR_BUFF_ROW_COUNT");
    fputc('\n', cf);
    for (int b = 0; b < NBOOLS; b++) {
        char an[128];
        snprintf(an, sizeof(an), "k_tr_buff_%s", sufs[b]);
        pk = tg_pack_bits(bcols[b], n, &nb);
        tg_emit_u8_array(cf, an, pk, nb, 16, "(TR_BUFF_ROW_COUNT + 7) / 8");
        free(pk); fputc('\n', cf);
    }
    int64_t z0 = 0;
    tg_emit_i64_array(cf, "k_tr_buff_grant_pool", "int32_t", gpn ? gpool : &z0, gpn ? gpn : 1, 16, NULL);
    fputc('\n', cf);
    tg_emit_i64_array(cf, "k_tr_buff_grant_off", tg_choose_int_ctype(goff, n), goff, n, 16, "TR_BUFF_ROW_COUNT");
    fputc('\n', cf);
    tg_emit_i64_array(cf, "k_tr_buff_grant_count", tg_choose_int_ctype(gcnt, n), gcnt, n, 16, "TR_BUFF_ROW_COUNT");
    fputc('\n', cf);
    tg_emit_u32_hex_array(cf, "k_tr_buff_alpha_bits", abits, n, 8, "TR_BUFF_ROW_COUNT");
    fputs("\nint tr_buff_row_count(void)\n{\n    return TR_BUFF_ROW_COUNT;\n}\n\n"
          "const char *tr_buff_dump_sha256(void)\n{\n    return TR_BUFF_DUMP_SHA256;\n}\n\n"
          "int32_t tr_buff_id(int row)\n{\n    return k_tr_buff_id[tr_buff_row(row)];\n}\n\n"
          "int tr_buff_find(int32_t id)\n{\n"
          "    if (id < 0 || id >= TR_BUFF_ROW_COUNT)\n        return -1;\n"
          "    if (k_tr_buff_id[id] != id)\n        return -1;\n"
          "    return (int)id;\n}\n\n"
          "bool tr_buff_sets_basic_mount_data_is_null(int row)\n{\n"
          "    return tr_buff_bit(k_tr_buff_mount_present, row) == 0;\n}\n\n"
          "bool tr_buff_sets_basic_mount_data_face_left(int row)\n{\n"
          "    if (tr_buff_sets_basic_mount_data_is_null(row))\n"
          "        tr_buff_fail(\"BasicMountData is null\");\n"
          "    return tr_buff_bit(k_tr_buff_mount_face_left, row) != 0;\n}\n\n"
          "int32_t tr_buff_sets_basic_mount_data_mount_id(int row)\n{\n"
          "    if (tr_buff_sets_basic_mount_data_is_null(row))\n"
          "        tr_buff_fail(\"BasicMountData is null\");\n"
          "    return (int32_t)k_tr_buff_mount_id[tr_buff_row(row)];\n}\n\n", cf);
    for (int b = 0; b < NBOOLS; b++)
        fprintf(cf, "bool tr_buff_%s(int row)\n{\n    return tr_buff_bit(k_tr_buff_%s, row) != 0;\n}\n\n", sufs[b], sufs[b]);
    fputs("int tr_buff_sets_grant_immunity_with_count(int row)\n{\n"
          "    return (int)k_tr_buff_grant_count[tr_buff_row(row)];\n}\n\n"
          "int32_t tr_buff_sets_grant_immunity_with_at(int row, int i)\n{\n"
          "    int count = tr_buff_sets_grant_immunity_with_count(row);\n"
          "    unsigned off;\n"
          "    if (i < 0 || i >= count)\n"
          "        tr_buff_fail(\"GrantImmunityWith index\");\n"
          "    off = (unsigned)k_tr_buff_grant_off[tr_buff_row(row)] + (unsigned)i;\n"
          "    return k_tr_buff_grant_pool[off];\n}\n\n"
          "uint32_t tr_buff_main_buff_alpha_bits(int row)\n{\n"
          "    return k_tr_buff_alpha_bits[tr_buff_row(row)];\n}\n\n"
          "float tr_buff_main_buff_alpha(int row)\n{\n"
          "    uint32_t bits = tr_buff_main_buff_alpha_bits(row);\n"
          "    float f;\n"
          "    memcpy(&f, &bits, sizeof(f));\n"
          "    return f;\n}\n\n"
          "const char *tr_buff_str(uint32_t off)\n{\n"
          "    if (off >= (uint32_t)sizeof(tr_buff_strings))\n"
          "        return NULL;\n"
          "    return tr_buff_strings + (size_t)off;\n}\n", cf);
    fclose(cf);

    tg_write_if_changed(out_h, hbuf, hlen);
    tg_write_if_changed(out_c, cbuf, clen);
    for (int b = 0; b < NBOOLS; b++) { free(bcols[b]); free(sufs[b]); }
    free(hbuf); free(cbuf); free(ids); free(mpres); free(mface); free(mid);
    free(goff); free(gcnt); free(gpool); free(abits); free(rows);
    jarena_free(&arena);
    return 0;
}

/* ==== 3. prefix ==== */
static int add_uniq_str(char **arr, size_t *n, size_t cap, const char *s)
{
    for (size_t i = 0; i < *n; i++)
        if (strcmp(arr[i], s) == 0) return (int)i;
    if (*n >= cap) jdom_die("too many keys");
    arr[*n] = strdup(s);
    return (int)((*n)++);
}

static int cmd_prefix(int argc, char **argv)
{
    const char *dump_p = NULL, *man_p = NULL, *out_c = NULL, *out_h = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_p = argv[++i];
        else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) man_p = argv[++i];
        else if (strcmp(argv[i], "--out-c") == 0 && i + 1 < argc) out_c = argv[++i];
        else if (strcmp(argv[i], "--out-h") == 0 && i + 1 < argc) out_h = argv[++i];
    }
    if (!dump_p || !man_p || !out_c || !out_h) jdom_die("prefix: --dump, --manifest, --out-c, --out-h required");

    jarena_t arena = {0};
    size_t n = 0;
    char sha[65];
    jval_t **rows = tg_load_jsonl(&arena, dump_p, &n, sha);
    tg_check_manifest(&arena, man_p, "prefix", sha, n);

    char *diff_keys[32], *set_keys[32];
    size_t ndiff = 0, nset = 0;
    /* Preserve first-seen order for diff_kind (matches Python dict insertion order!),
       while diff_key_list and set_key_list are sorted alphabetically! */
    char *dk_order[32];
    int dk_kind[32]; /* 0=i32, 1=f32, 2=f64 */
    size_t ndk_ord = 0;

    for (size_t i = 0; i < n; i++) {
        const jval_t *diff = j_obj_get(rows[i], "diff");
        for (size_t j = 0; j < diff->u.obj.n; j++) {
            const char *k = diff->u.obj.kvs[j].key;
            const jval_t *v = diff->u.obj.kvs[j].val;
            add_uniq_str(diff_keys, &ndiff, 32, k);
            int kind = (v->type == J_INT) ? 0 : (tg_is_f32(v) ? 1 : (tg_is_f64(v) ? 2 : -1));
            if (kind < 0) jdom_die("prefix: unsupported diff value type");
            int found = -1;
            for (size_t o = 0; o < ndk_ord; o++)
                if (strcmp(dk_order[o], k) == 0) { found = (int)o; break; }
            if (found < 0) {
                dk_order[ndk_ord] = strdup(k);
                dk_kind[ndk_ord] = kind;
                ndk_ord++;
            }
        }
        const jval_t *ps = j_obj_get(rows[i], "prefix_sets");
        for (size_t j = 0; j < ps->u.obj.n; j++)
            add_uniq_str(set_keys, &nset, 32, ps->u.obj.kvs[j].key);
    }
    qsort(diff_keys, ndiff, sizeof(char *), tg_cmp_str);
    qsort(set_keys, nset, sizeof(char *), tg_cmp_str);

    int dkind_sorted[32];
    for (size_t i = 0; i < ndiff; i++) {
        for (size_t o = 0; o < ndk_ord; o++)
            if (strcmp(dk_order[o], diff_keys[i]) == 0) dkind_sorted[i] = dk_kind[o];
    }

    uint8_t *can_apply = calloc(n, 1);
    int64_t *item_ids = malloc(n * sizeof(int64_t));
    int64_t *prefix_ids = malloc(n * sizeof(int64_t));
    int64_t *masks = calloc(n, sizeof(int64_t));
    uint8_t *scols[32];
    for (size_t s = 0; s < nset; s++) scols[s] = calloc(n, 1);

    int64_t *icols[32] = {0};
    uint32_t *f32cols[32] = {0};
    uint64_t *f64cols[32] = {0};
    for (size_t o = 0; o < ndk_ord; o++) {
        if (dk_kind[o] == 0) icols[o] = calloc(n, sizeof(int64_t));
        else if (dk_kind[o] == 1) f32cols[o] = calloc(n, sizeof(uint32_t));
        else f64cols[o] = calloc(n, sizeof(uint64_t));
    }

    for (size_t i = 0; i < n; i++) {
        const jval_t *r = rows[i];
        can_apply[i] = j_obj_get(r, "can_apply_prefix")->u.b ? 1 : 0;
        item_ids[i] = j_obj_get(r, "item_id")->u.i;
        prefix_ids[i] = j_obj_get(r, "prefix_id")->u.i;
        const jval_t *ps = j_obj_get(r, "prefix_sets");
        for (size_t s = 0; s < nset; s++)
            scols[s][i] = j_obj_get(ps, set_keys[s])->u.b ? 1 : 0;
        const jval_t *diff = j_obj_get(r, "diff");
        int64_t mask = 0;
        for (size_t bit = 0; bit < ndiff; bit++) {
            const jval_t *v = j_obj_get(diff, diff_keys[bit]);
            if (!v) continue;
            mask |= (1LL << bit);
            for (size_t o = 0; o < ndk_ord; o++) {
                if (strcmp(dk_order[o], diff_keys[bit]) == 0) {
                    if (dk_kind[o] == 0) icols[o][i] = v->u.i;
                    else if (dk_kind[o] == 1) f32cols[o][i] = tg_parse_f32_bits(v);
                    else f64cols[o][i] = tg_parse_f64_bits(v);
                    break;
                }
            }
        }
        masks[i] = mask;
    }

    /* Header */
    char *hbuf = NULL;
    size_t hlen = 0;
    FILE *hf = open_memstream(&hbuf, &hlen);
    fprintf(hf, "/* Generated by hellstone/tools/tables/gen_prefix.py. Do not edit. */\n"
                "/* dump sha256 %s rows %zu */\n\n"
                "#ifndef TERRARIA_TABLES_PREFIX_H\n"
                "#define TERRARIA_TABLES_PREFIX_H\n\n"
                "#include <stdbool.h>\n"
                "#include <stdint.h>\n\n"
                "#define TR_PREFIX_DUMP_SHA256 \"%s\"\n"
                "#define TR_PREFIX_ROW_COUNT %zu\n\n"
                "int tr_prefix_row_count(void);\n"
                "const char *tr_prefix_dump_sha256(void);\n"
                "int tr_prefix_find(int32_t item_id, int32_t prefix_id);\n\n"
                "bool tr_prefix_can_apply_prefix(int row);\n"
                "int32_t tr_prefix_item_id(int row);\n"
                "int32_t tr_prefix_prefix_id(int row);\n", sha, n, sha, n);
    for (size_t s = 0; s < nset; s++) {
        char *sn = tg_snake(set_keys[s]);
        fprintf(hf, "bool tr_prefix_sets_%s(int row);\n", sn);
        free(sn);
    }
    for (size_t i = 0; i < ndiff; i++) {
        char *sn = tg_snake(diff_keys[i]);
        fprintf(hf, "bool tr_prefix_diff_has_%s(int row);\n", sn);
        if (dkind_sorted[i] == 0) fprintf(hf, "int32_t tr_prefix_diff_%s(int row);\n", sn);
        else if (dkind_sorted[i] == 1) fprintf(hf, "uint32_t tr_prefix_diff_%s_bits(int row);\nfloat tr_prefix_diff_%s(int row);\n", sn, sn);
        else fprintf(hf, "uint64_t tr_prefix_diff_%s_bits(int row);\ndouble tr_prefix_diff_%s(int row);\n", sn, sn);
        free(sn);
    }
    fputs("const char *tr_prefix_str(uint32_t off);\n\n#endif\n", hf);
    fclose(hf);

    /* C */
    char *cbuf = NULL;
    size_t clen = 0;
    FILE *cf = open_memstream(&cbuf, &clen);
    fprintf(cf, "/* Generated by hellstone/tools/tables/gen_prefix.py. Do not edit. */\n"
                "/* dump sha256 %s rows %zu */\n\n"
                "#include \"terraria/tables/prefix.h\"\n\n"
                "#include <stdio.h>\n"
                "#include <stdlib.h>\n"
                "#include <string.h>\n\n"
                "static void tr_prefix_fail(const char *what)\n{\n"
                "    fprintf(stderr, \"FAIL prefix table: %%s\\n\", what);\n"
                "    abort();\n}\n\n"
                "static int tr_prefix_row(int row)\n{\n"
                "    if (row < 0 || row >= TR_PREFIX_ROW_COUNT)\n"
                "        tr_prefix_fail(\"row out of range\");\n"
                "    return row;\n}\n\n"
                "static int tr_prefix_bit(const uint8_t *bits, int row)\n{\n"
                "    unsigned u = (unsigned)tr_prefix_row(row);\n"
                "    return (int)((bits[u >> 3u] >> (u & 7u)) & 1u);\n}\n\n"
                "static const char tr_prefix_strings[1] = {0};\n\n", sha, n);
    size_t nb = 0;
    uint8_t *pk = tg_pack_bits(can_apply, n, &nb);
    tg_emit_u8_array(cf, "k_tr_prefix_can_apply", pk, nb, 16, "(TR_PREFIX_ROW_COUNT + 7) / 8");
    free(pk); fputc('\n', cf);
    tg_emit_i64_array(cf, "k_tr_prefix_item_id", tg_choose_int_ctype(item_ids, n), item_ids, n, 16, "TR_PREFIX_ROW_COUNT");
    fputc('\n', cf);
    tg_emit_i64_array(cf, "k_tr_prefix_prefix_id", tg_choose_int_ctype(prefix_ids, n), prefix_ids, n, 16, "TR_PREFIX_ROW_COUNT");
    fputc('\n', cf);
    for (size_t s = 0; s < nset; s++) {
        char *sn = tg_snake(set_keys[s]);
        char an[128];
        snprintf(an, sizeof(an), "k_tr_prefix_sets_%s", sn);
        pk = tg_pack_bits(scols[s], n, &nb);
        tg_emit_u8_array(cf, an, pk, nb, 16, "(TR_PREFIX_ROW_COUNT + 7) / 8");
        free(pk); free(sn); fputc('\n', cf);
    }
    tg_emit_i64_array(cf, "k_tr_prefix_diff_mask", "uint16_t", masks, n, 16, "TR_PREFIX_ROW_COUNT");
    fputc('\n', cf);
    for (size_t o = 0; o < ndk_ord; o++) {
        if (dk_kind[o] != 0) continue;
        char *sn = tg_snake(dk_order[o]);
        char an[128];
        snprintf(an, sizeof(an), "k_tr_prefix_diff_%s", sn);
        tg_emit_i64_array(cf, an, tg_choose_int_ctype(icols[o], n), icols[o], n, 16, "TR_PREFIX_ROW_COUNT");
        free(sn); fputc('\n', cf);
    }
    for (size_t o = 0; o < ndk_ord; o++) {
        if (dk_kind[o] != 1) continue;
        char *sn = tg_snake(dk_order[o]);
        char an[128];
        snprintf(an, sizeof(an), "k_tr_prefix_diff_%s_bits", sn);
        tg_emit_u32_hex_array(cf, an, f32cols[o], n, 8, "TR_PREFIX_ROW_COUNT");
        free(sn); fputc('\n', cf);
    }
    for (size_t o = 0; o < ndk_ord; o++) {
        if (dk_kind[o] != 2) continue;
        char *sn = tg_snake(dk_order[o]);
        char an[128];
        snprintf(an, sizeof(an), "k_tr_prefix_diff_%s_bits", sn);
        tg_emit_u64_hex_array(cf, an, f64cols[o], n, 4, "TR_PREFIX_ROW_COUNT");
        free(sn); fputc('\n', cf);
    }
    fputs("int tr_prefix_row_count(void)\n{\n    return TR_PREFIX_ROW_COUNT;\n}\n\n"
          "const char *tr_prefix_dump_sha256(void)\n{\n    return TR_PREFIX_DUMP_SHA256;\n}\n\n"
          "int32_t tr_prefix_item_id(int row)\n{\n    return (int32_t)k_tr_prefix_item_id[tr_prefix_row(row)];\n}\n\n"
          "int32_t tr_prefix_prefix_id(int row)\n{\n    return (int32_t)k_tr_prefix_prefix_id[tr_prefix_row(row)];\n}\n\n"
          "bool tr_prefix_can_apply_prefix(int row)\n{\n    return tr_prefix_bit(k_tr_prefix_can_apply, row) != 0;\n}\n\n"
          "int tr_prefix_find(int32_t item_id, int32_t prefix_id)\n{\n"
          "    int lo = 0;\n"
          "    int hi = TR_PREFIX_ROW_COUNT;\n"
          "    while (lo < hi) {\n"
          "        int mid = lo + (hi - lo) / 2;\n"
          "        int32_t mid_item = (int32_t)k_tr_prefix_item_id[mid];\n"
          "        int32_t mid_prefix = (int32_t)k_tr_prefix_prefix_id[mid];\n"
          "        if (mid_item < item_id || (mid_item == item_id && mid_prefix < prefix_id))\n"
          "            lo = mid + 1;\n"
          "        else\n"
          "            hi = mid;\n"
          "    }\n"
          "    if (lo >= TR_PREFIX_ROW_COUNT)\n        return -1;\n"
          "    if ((int32_t)k_tr_prefix_item_id[lo] != item_id)\n        return -1;\n"
          "    if ((int32_t)k_tr_prefix_prefix_id[lo] != prefix_id)\n        return -1;\n"
          "    return lo;\n}\n\n", cf);
    for (size_t s = 0; s < nset; s++) {
        char *sn = tg_snake(set_keys[s]);
        fprintf(cf, "bool tr_prefix_sets_%s(int row)\n{\n    return tr_prefix_bit(k_tr_prefix_sets_%s, row) != 0;\n}\n\n", sn, sn);
        free(sn);
    }
    for (size_t bit = 0; bit < ndiff; bit++) {
        char *sn = tg_snake(diff_keys[bit]);
        fprintf(cf, "bool tr_prefix_diff_has_%s(int row)\n{\n"
                    "    return (k_tr_prefix_diff_mask[tr_prefix_row(row)] & (uint16_t)(1u << %zu)) != 0;\n}\n\n", sn, bit);
        if (dkind_sorted[bit] == 0) {
            fprintf(cf, "int32_t tr_prefix_diff_%s(int row)\n{\n"
                        "    if (!tr_prefix_diff_has_%s(row))\n"
                        "        tr_prefix_fail(\"diff.%s absent\");\n"
                        "    return (int32_t)k_tr_prefix_diff_%s[tr_prefix_row(row)];\n}\n\n",
                        sn, sn, diff_keys[bit], sn);
        } else if (dkind_sorted[bit] == 1) {
            fprintf(cf, "uint32_t tr_prefix_diff_%s_bits(int row)\n{\n"
                        "    if (!tr_prefix_diff_has_%s(row))\n"
                        "        tr_prefix_fail(\"diff.%s absent\");\n"
                        "    return k_tr_prefix_diff_%s_bits[tr_prefix_row(row)];\n}\n\n"
                        "float tr_prefix_diff_%s(int row)\n{\n"
                        "    uint32_t bits = tr_prefix_diff_%s_bits(row);\n"
                        "    float f;\n"
                        "    memcpy(&f, &bits, sizeof(f));\n"
                        "    return f;\n}\n\n",
                        sn, sn, diff_keys[bit], sn, sn, sn);
        } else {
            fprintf(cf, "uint64_t tr_prefix_diff_%s_bits(int row)\n{\n"
                        "    if (!tr_prefix_diff_has_%s(row))\n"
                        "        tr_prefix_fail(\"diff.%s absent\");\n"
                        "    return k_tr_prefix_diff_%s_bits[tr_prefix_row(row)];\n}\n\n"
                        "double tr_prefix_diff_%s(int row)\n{\n"
                        "    uint64_t bits = tr_prefix_diff_%s_bits(row);\n"
                        "    double d;\n"
                        "    memcpy(&d, &bits, sizeof(d));\n"
                        "    return d;\n}\n\n",
                        sn, sn, diff_keys[bit], sn, sn, sn);
        }
        free(sn);
    }
    fputs("const char *tr_prefix_str(uint32_t off)\n{\n"
          "    if (off >= (uint32_t)sizeof(tr_prefix_strings))\n"
          "        return NULL;\n"
          "    return tr_prefix_strings + (size_t)off;\n}\n", cf);
    fclose(cf);

    tg_write_if_changed(out_h, hbuf, hlen);
    tg_write_if_changed(out_c, cbuf, clen);
    free(hbuf); free(cbuf); free(can_apply); free(item_ids); free(prefix_ids); free(masks);
    for (size_t s = 0; s < nset; s++) { free(scols[s]); free(set_keys[s]); }
    for (size_t i = 0; i < ndiff; i++) free(diff_keys[i]);
    for (size_t o = 0; o < ndk_ord; o++) { free(dk_order[o]); free(icols[o]); free(f32cols[o]); free(f64cols[o]); }
    free(rows);
    jarena_free(&arena);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: gen_tod_buff_prefix <tile-object-data|buff|prefix> ...\n");
        return 2;
    }
    if (strcmp(argv[1], "tile-object-data") == 0) return cmd_tile_object_data(argc - 2, argv + 2);
    if (strcmp(argv[1], "buff") == 0) return cmd_buff(argc - 2, argv + 2);
    if (strcmp(argv[1], "prefix") == 0) return cmd_prefix(argc - 2, argv + 2);
    fprintf(stderr, "gen_tod_buff_prefix: unknown command %s\n", argv[1]);
    return 2;
}
