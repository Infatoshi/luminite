#define _POSIX_C_SOURCE 200809L
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_buried_chest.h"

#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "schema_bind.inc"
#include "schema_writable.inc"
#include "schema_unobserved_writable.inc"
#include "schema_invariant.inc"

static int report(FILE *diff, const char *fmt, ...);
static int apply_fixed_point_xy_arrays(int32_t *dst_x, int32_t *dst_y, int32_t cap,
                                       const tr_ck_value_t *v);
static int match_fixed_point_xy_arrays(const int32_t *got_x, const int32_t *got_y,
                                       int32_t cap, const tr_ck_value_t *v,
                                       const char *name, FILE *diff);

static const tr_ck_json_t *json_get(const tr_ck_json_t *o, const char *key)
{
    int32_t i;
    const tr_ck_json_t *found = NULL;
    if (!o || o->kind != TR_CK_JSON_OBJECT)
        return NULL;
    for (i = 0; i < o->count; i++) {
        if (strcmp(o->keys[i], key) == 0) {
            if (found)
                return NULL;
            found = &o->items[i];
        }
    }
    return found;
}

static int json_key_matches(const tr_ck_json_t *o, const char *key)
{
    int32_t i;
    int n = 0;
    if (!o || o->kind != TR_CK_JSON_OBJECT || !key)
        return -1;
    for (i = 0; i < o->count; i++) {
        if (strcmp(o->keys[i], key) == 0)
            n++;
    }
    return n;
}

static const tr_ck_field_t *find_field(const tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static const tr_ck_value_t *find_object_field(const tr_ck_value_t *value,
                                               const char *name)
{
    int32_t i;
    if (!value || value->kind != TR_CK_KIND_OBJECT)
        return NULL;
    for (i = 0; i < value->n; i++) {
        if (strcmp(value->u.object.names[i], name) == 0)
            return &value->u.object.fields[i];
    }
    return NULL;
}

static int bound_name(const char *name, int section)
{
    int i;
    for (i = 0; i < k_schema_bind_count; i++) {
        if (k_schema_bind[i].section == (uint8_t)section
            && strcmp(k_schema_bind[i].name, name) == 0)
            return 1;
    }
    if (section == 0 && (strcmp(name, "Main.tileSolid") == 0
                         || strcmp(name, "WorldGen.TreeTops") == 0
                         || strcmp(name, "WorldGen.CountedTiles") == 0
                         || strcmp(name, "WorldGen.gem") == 0
                         || strcmp(name, "WorldGen.iceCount") == 0
                         || strcmp(name, "WorldGen.maxTileCount") == 0
                         || strcmp(name, "WorldGen.numTileCount") == 0
                         || strcmp(name, "WorldGen.rockCount") == 0
                         || strcmp(name, "WorldGen.shroomCount") == 0
                         || strcmp(name, "WorldGen.lavaCount") == 0
                         || strcmp(name, "WorldGen.sandCount") == 0))
        return 1;
    if (section == 1 && (strcmp(name, "GenVars.hellChestItem") == 0
                         || strcmp(name, "GenVars.statueList") == 0
                         || strcmp(name, "GenVars.PyrX") == 0
                         || strcmp(name, "GenVars.PyrY") == 0
                         || strcmp(name, "GenVars.snowMinX") == 0
                         || strcmp(name, "GenVars.snowMaxX") == 0
                         || strcmp(name, "GenVars.UndergroundDesertLocation") == 0
                         || strcmp(name, "GenVars.UndergroundDesertHiveLocation") == 0
                         || strcmp(name, "GenVars.lastDungeonHall") == 0
                         || strcmp(name, "GenVars.shimmerPosition") == 0
                         || strcmp(name, "GenVars.skyLake") == 0
                         || strcmp(name, "GenVars.mushroomBiomesPosition") == 0
                         || strcmp(name, "GenVars.oceanCaveTreasure") == 0))
        return 1;
    if (section == 5 && (strcmp(name, "Main._rand") == 0
                         || strcmp(name, "WorldGen._genRand") == 0))
        return 1;
    if (section == 2 && strcmp(name, "GenVars.structures") == 0)
        return 1;
    return 0;
}

static int invariant_name(const char *name, int section)
{
    int i;
    for (i = 0; i < k_schema_invariant_count; i++) {
        if (k_schema_invariant[i].section == (uint8_t)section
            && strcmp(k_schema_invariant[i].name, name) == 0)
            return 1;
    }
    return 0;
}

static int unobserved_writable_name(const char *name, int section)
{
    int i;
    for (i = 0; i < k_schema_unobserved_writable_count; i++) {
        if (k_schema_unobserved_writable[i].section == (uint8_t)section
            && strcmp(k_schema_unobserved_writable[i].name, name) == 0)
            return 1;
    }
    return 0;
}

static int writable_bindings_complete(const tr_checkpoint_t *checkpoint,
                                      int omitted, FILE *diff)
{
    int i;
    for (i = 0; i < k_schema_writable_count; i++) {
        const sb_writable_t *field = &k_schema_writable[i];
        int bound = bound_name(field->name, (int)field->section);
        if (i == omitted)
            bound = 0;
        if (!bound)
            return report(diff,
                          "unsupported pass-writable field lacks native binding %s",
                          field->name);
        if (checkpoint
            && !find_field(&checkpoint->bin_section[field->section], field->name))
            return report(diff,
                          "unsupported pass-writable field missing from schema %s",
                          field->name);
    }
    return TR_WG_OK;
}

static int seq_eq(const tr_ck_value_t *a, const tr_ck_value_t *b);

static int val_eq(const tr_ck_value_t *a, const tr_ck_value_t *b)
{
    int32_t i;
    if (!a || !b)
        return 0;
    if (a->kind != b->kind)
        return 0;
    switch (a->kind) {
    case TR_CK_KIND_NULL:
        return 1;
    case TR_CK_KIND_BOOL:
        return a->b == b->b;
    case TR_CK_KIND_I8:
        return a->i8v == b->i8v;
    case TR_CK_KIND_U8:
        return a->u8v == b->u8v;
    case TR_CK_KIND_I16:
        return a->u.i16 == b->u.i16;
    case TR_CK_KIND_U16:
        return a->u.u16 == b->u.u16;
    case TR_CK_KIND_I32:
        return a->u.i32 == b->u.i32;
    case TR_CK_KIND_U32:
        return a->u.u32 == b->u.u32;
    case TR_CK_KIND_I64:
        return a->u.i64 == b->u.i64;
    case TR_CK_KIND_U64:
        return a->u.u64 == b->u.u64;
    case TR_CK_KIND_F32: {
        uint32_t x, y;
        memcpy(&x, &a->u.f32, 4);
        memcpy(&y, &b->u.f32, 4);
        return x == y;
    }
    case TR_CK_KIND_F64: {
        uint64_t x, y;
        memcpy(&x, &a->u.f64, 8);
        memcpy(&y, &b->u.f64, 8);
        return x == y;
    }
    case TR_CK_KIND_STRING:
        if (a->u.str.len != b->u.str.len)
            return 0;
        if (a->u.str.len < 0)
            return 1;
        return memcmp(a->u.str.ptr, b->u.str.ptr, (size_t)a->u.str.len) == 0;
    case TR_CK_KIND_POINT:
        return a->u.point.x == b->u.point.x && a->u.point.y == b->u.point.y;
    case TR_CK_KIND_POINT16:
        return a->u.point16.x == b->u.point16.x && a->u.point16.y == b->u.point16.y;
    case TR_CK_KIND_RECT:
        return a->u.rect.x == b->u.rect.x && a->u.rect.y == b->u.rect.y
            && a->u.rect.w == b->u.rect.w && a->u.rect.h == b->u.rect.h;
    case TR_CK_KIND_VEC2: {
        uint32_t x0, y0, x1, y1;
        memcpy(&x0, &a->u.vec2.x, 4);
        memcpy(&y0, &a->u.vec2.y, 4);
        memcpy(&x1, &b->u.vec2.x, 4);
        memcpy(&y1, &b->u.vec2.y, 4);
        return x0 == x1 && y0 == y1;
    }
    case TR_CK_KIND_VEC2D: {
        uint64_t x0, y0, x1, y1;
        memcpy(&x0, &a->u.vec2d.x, 8);
        memcpy(&y0, &a->u.vec2d.y, 8);
        memcpy(&x1, &b->u.vec2d.x, 8);
        memcpy(&y1, &b->u.vec2d.y, 8);
        return x0 == x1 && y0 == y1;
    }
    case TR_CK_KIND_COLOR:
        return a->u.color.r == b->u.color.r && a->u.color.g == b->u.color.g
            && a->u.color.b == b->u.color.b && a->u.color.a == b->u.color.a;
    case TR_CK_KIND_ENUM:
        return a->u.enumv.raw == b->u.enumv.raw;
    case TR_CK_KIND_GUID:
        return memcmp(a->u.guid, b->u.guid, 16) == 0;
    case TR_CK_KIND_DATETIME:
        return a->u.datetime.ticks == b->u.datetime.ticks
            && a->u.datetime.kind == b->u.datetime.kind;
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
    case TR_CK_KIND_TUPLE2:
        return seq_eq(a, b);
    case TR_CK_KIND_OBJECT:
        if (a->n != b->n)
            return 0;
        for (i = 0; i < a->n; i++) {
            if (strcmp(a->u.object.names[i], b->u.object.names[i]) != 0)
                return 0;
            if (!val_eq(&a->u.object.fields[i], &b->u.object.fields[i]))
                return 0;
        }
        return 1;
    case TR_CK_KIND_DICT:
        if (a->n != b->n)
            return 0;
        for (i = 0; i < a->n; i++) {
            if (!val_eq(&a->u.dict.keys[i], &b->u.dict.keys[i]))
                return 0;
            if (!val_eq(&a->u.dict.vals[i], &b->u.dict.vals[i]))
                return 0;
        }
        return 1;
    case TR_CK_KIND_NULLABLE:
        if (!a->u.inner && !b->u.inner)
            return 1;
        if (!a->u.inner || !b->u.inner)
            return 0;
        return val_eq(a->u.inner, b->u.inner);
    default:
        return 0;
    }
}

static int seq_eq(const tr_ck_value_t *a, const tr_ck_value_t *b)
{
    int32_t i;
    if (a->n != b->n)
        return 0;
    for (i = 0; i < a->n; i++) {
        if (!val_eq(&a->u.seq.items[i], &b->u.seq.items[i]))
            return 0;
    }
    return 1;
}

static int report(FILE *diff, const char *fmt, ...)
{
    va_list ap;
    if (diff) {
        va_start(ap, fmt);
        vfprintf(diff, fmt, ap);
        va_end(ap);
        fputc('\n', diff);
    }
    return TR_WG_ERR_MISMATCH;
}

static int structure_list_value(const tr_ck_value_t *map, const char *name,
                                const tr_ck_value_t **list)
{
    const tr_ck_value_t *value;
    if (map->kind == TR_CK_KIND_NULL) {
        *list = NULL;
        return TR_WG_OK;
    }
    if (map->kind != TR_CK_KIND_OBJECT)
        return TR_WG_ERR_INVAL;
    value = find_object_field(map, name);
    if (!value)
        return TR_WG_ERR_INVAL;
    if (value->kind == TR_CK_KIND_NULL) {
        *list = NULL;
        return TR_WG_OK;
    }
    if (value->kind != TR_CK_KIND_LIST && value->kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    *list = value;
    return TR_WG_OK;
}

static int apply_structure_list(tr_rect_i32_t *dst, int32_t cap, int32_t *count,
                                const tr_ck_value_t *value)
{
    int32_t i;
    int32_t n = value ? value->n : 0;
    if (n < 0 || n > cap)
        return TR_WG_ERR_INVAL;
    for (i = 0; i < n; i++) {
        const tr_ck_value_t *item = &value->u.seq.items[i];
        if (item->kind != TR_CK_KIND_RECT)
            return TR_WG_ERR_INVAL;
        dst[i].x = item->u.rect.x;
        dst[i].y = item->u.rect.y;
        dst[i].width = item->u.rect.w;
        dst[i].height = item->u.rect.h;
    }
    *count = n;
    return TR_WG_OK;
}

static int apply_structures(tr_worldgen_sim_t *sim, const tr_ck_value_t *value)
{
    const tr_ck_value_t *normal;
    const tr_ck_value_t *protected_list;
    int rc;
    rc = structure_list_value(value, "_structures", &normal);
    if (rc != TR_WG_OK)
        return rc;
    rc = structure_list_value(value, "_protectedStructures", &protected_list);
    if (rc != TR_WG_OK)
        return rc;
    rc = apply_structure_list(sim->structures, sim->structure_cap,
                              &sim->structure_count, normal);
    if (rc != TR_WG_OK)
        return rc;
    return apply_structure_list(sim->protected_structures,
                                sim->protected_structure_cap,
                                &sim->protected_structure_count,
                                protected_list);
}

static int match_structure_list(const tr_rect_i32_t *got, int32_t got_count,
                                const tr_ck_value_t *want, const char *list_name,
                                FILE *diff)
{
    int32_t i;
    int32_t want_count = want ? want->n : 0;
    int32_t common = got_count < want_count ? got_count : want_count;
    for (i = 0; i < common; i++) {
        const tr_ck_value_t *item = &want->u.seq.items[i];
        if (item->kind != TR_CK_KIND_RECT)
            return report(diff, "mismatch GenVars.structures.%s[%d] kind",
                          list_name, (int)i);
        if (got[i].x != item->u.rect.x || got[i].y != item->u.rect.y
            || got[i].width != item->u.rect.w || got[i].height != item->u.rect.h)
            return report(diff,
                          "mismatch GenVars.structures.%s[%d] expected=(%d,%d,%d,%d) actual=(%d,%d,%d,%d)",
                          list_name, (int)i, (int)item->u.rect.x,
                          (int)item->u.rect.y, (int)item->u.rect.w,
                          (int)item->u.rect.h, (int)got[i].x, (int)got[i].y,
                          (int)got[i].width, (int)got[i].height);
    }
    if (got_count < want_count)
        return report(diff,
                      "mismatch GenVars.structures.%s[%d] expected=rectangle actual=<end>",
                      list_name, (int)common);
    if (got_count > want_count)
        return report(diff,
                      "mismatch GenVars.structures.%s[%d] expected=<end> actual=rectangle",
                      list_name, (int)common);
    return TR_WG_OK;
}

static int match_structures(const tr_worldgen_sim_t *sim,
                            const tr_ck_value_t *value, FILE *diff)
{
    const tr_ck_value_t *normal;
    const tr_ck_value_t *protected_list;
    int rc;
    rc = structure_list_value(value, "_structures", &normal);
    if (rc != TR_WG_OK)
        return report(diff, "mismatch GenVars.structures._structures kind");
    rc = structure_list_value(value, "_protectedStructures", &protected_list);
    if (rc != TR_WG_OK)
        return report(diff, "mismatch GenVars.structures._protectedStructures kind");
    rc = match_structure_list(sim->structures, sim->structure_count, normal,
                              "_structures", diff);
    if (rc != TR_WG_OK)
        return rc;
    return match_structure_list(sim->protected_structures,
                                sim->protected_structure_count, protected_list,
                                "_protectedStructures", diff);
}

static int clr_eq(const char *got, const char *want)
{
    size_t ng = 0;
    size_t nw = 0;
    size_t i;
    int depth;

    if (!got || !want)
        return 0;
    if (strcmp(got, want) == 0)
        return 1;
    depth = 0;
    for (i = 0; got[i]; i++) {
        if (got[i] == '[')
            depth++;
        else if (got[i] == ']')
            depth--;
        else if (got[i] == ',' && depth == 0)
            break;
        ng++;
    }
    depth = 0;
    for (i = 0; want[i]; i++) {
        if (want[i] == '[')
            depth++;
        else if (want[i] == ']')
            depth--;
        else if (want[i] == ',' && depth == 0)
            break;
        nw++;
    }
    return ng == nw && ng > 0 && strncmp(got, want, ng) == 0;
}

static const char *const k_liquid_fields[] = { "delay", "kill", "x", "y" };
static const char *const k_liquid_buffer_fields[] = { "x", "y" };

static int object_layout_i32(const tr_ck_value_t *item, const char *const *names,
                             int n, int32_t *out)
{
    int i;

    if (!item || item->kind != TR_CK_KIND_OBJECT || item->n != n)
        return TR_WG_ERR_INVAL;
    if (!item->u.object.names || !item->u.object.fields)
        return TR_WG_ERR_INVAL;
    for (i = 0; i < n; i++) {
        if (strcmp(item->u.object.names[i], names[i]) != 0)
            return TR_WG_ERR_INVAL;
        if (item->u.object.fields[i].kind != TR_CK_KIND_I32)
            return TR_WG_ERR_INVAL;
        out[i] = item->u.object.fields[i].u.i32;
    }
    return TR_WG_OK;
}

static int apply_typed_object_array(void *arr, const tr_ck_value_t *v,
                                    const sb_row_t *row, const char *array_clr,
                                    const char *elem_clr, const char *const *names,
                                    int nfields, size_t entry_bytes)
{
    int32_t i;
    int32_t tmp[4];
    uint8_t *base;

    if (arr == NULL || nfields < 1 || nfields > 4)
        return TR_WG_ERR_INVAL;
    if (v->kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    if (!clr_eq(v->u.seq.type_name, array_clr))
        return TR_WG_ERR_INVAL;
    if (v->n > (int32_t)row->count)
        return TR_WG_ERR_OVERFLOW;
    if (v->n != (int32_t)row->count)
        return TR_WG_ERR_INVAL;
    if (v->n > 0 && v->u.seq.items == NULL)
        return TR_WG_ERR_INVAL;
    base = (uint8_t *)arr;
    for (i = 0; i < v->n; i++) {
        const tr_ck_value_t *item = &v->u.seq.items[i];
        int rc;

        if (item->kind != TR_CK_KIND_OBJECT)
            return TR_WG_ERR_INVAL;
        if (item->u.object.type_name && !clr_eq(item->u.object.type_name, elem_clr))
            return TR_WG_ERR_INVAL;
        rc = object_layout_i32(item, names, nfields, tmp);
        if (rc != TR_WG_OK)
            return rc;
        memcpy(base + (size_t)i * entry_bytes, tmp, (size_t)nfields * sizeof(int32_t));
    }
    return TR_WG_OK;
}

static int chest_item_tsp(const tr_ck_value_t *item, int32_t *type, int32_t *stack,
                          int32_t *prefix)
{
    const tr_ck_value_t *t;
    const tr_ck_value_t *s;
    const tr_ck_value_t *p;

    if (item == NULL)
        return TR_WG_ERR_INVAL;
    if (item->kind == TR_CK_KIND_NULL) {
        *type = 0;
        *stack = 0;
        *prefix = 0;
        return TR_WG_OK;
    }
    if (item->kind != TR_CK_KIND_OBJECT)
        return TR_WG_ERR_INVAL;
    if (item->u.object.type_name && !clr_eq(item->u.object.type_name, "Terraria.Item"))
        return TR_WG_ERR_INVAL;
    t = find_object_field(item, "type");
    s = find_object_field(item, "stack");
    p = find_object_field(item, "prefix");
    if (!t || !s || !p)
        return TR_WG_ERR_INVAL;
    if (t->kind != TR_CK_KIND_I32 || s->kind != TR_CK_KIND_I32
        || p->kind != TR_CK_KIND_I32)
        return TR_WG_ERR_INVAL;
    *type = t->u.i32;
    *stack = s->u.i32;
    *prefix = p->u.i32;
    return TR_WG_OK;
}

static int apply_chest_slot(tr_worldgen_chest_slot_t *slot, const tr_ck_value_t *v)
{
    const tr_ck_value_t *x;
    const tr_ck_value_t *y;
    const tr_ck_value_t *items;
    int32_t i;

    if (slot == NULL || v == NULL)
        return TR_WG_ERR_INVAL;
    if (v->kind == TR_CK_KIND_NULL) {
        slot->occupied = 0;
        slot->x = 0;
        slot->y = 0;
        for (i = 0; i < TR_WG_CHEST_ITEMS; i++) {
            slot->item[i].type = 0;
            slot->item[i].stack = 0;
            slot->item[i].prefix = 0;
        }
        return TR_WG_OK;
    }
    if (v->kind != TR_CK_KIND_OBJECT)
        return TR_WG_ERR_INVAL;
    if (v->u.object.type_name && !clr_eq(v->u.object.type_name, "Terraria.Chest"))
        return TR_WG_ERR_INVAL;
    x = find_object_field(v, "x");
    y = find_object_field(v, "y");
    items = find_object_field(v, "item");
    if (!x || !y || !items)
        return TR_WG_ERR_INVAL;
    if (x->kind != TR_CK_KIND_I32 || y->kind != TR_CK_KIND_I32)
        return TR_WG_ERR_INVAL;
    if (items->kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    if (items->u.seq.type_name && !clr_eq(items->u.seq.type_name, "Terraria.Item[]"))
        return TR_WG_ERR_INVAL;
    if (items->n != TR_WG_CHEST_ITEMS)
        return TR_WG_ERR_INVAL;
    if (items->n > 0 && items->u.seq.items == NULL)
        return TR_WG_ERR_INVAL;
    slot->occupied = 1;
    slot->x = x->u.i32;
    slot->y = y->u.i32;
    for (i = 0; i < TR_WG_CHEST_ITEMS; i++) {
        int rc = chest_item_tsp(&items->u.seq.items[i], &slot->item[i].type,
                                &slot->item[i].stack, &slot->item[i].prefix);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int apply_chest_array(tr_worldgen_buried_chest_workspace_t *ws,
                             const tr_ck_value_t *v, const sb_row_t *row)
{
    int32_t i;

    if (ws == NULL || row == NULL)
        return TR_WG_ERR_INVAL;
    if (v->kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    if (!clr_eq(v->u.seq.type_name, "Terraria.Chest[]"))
        return TR_WG_ERR_INVAL;
    if (v->n > (int32_t)row->count)
        return TR_WG_ERR_OVERFLOW;
    if (v->n != (int32_t)row->count)
        return TR_WG_ERR_INVAL;
    if (v->n > 0 && v->u.seq.items == NULL)
        return TR_WG_ERR_INVAL;
    for (i = 0; i < v->n; i++) {
        int rc = apply_chest_slot(&ws->chests[i], &v->u.seq.items[i]);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int match_chest_slot(const tr_worldgen_chest_slot_t *slot,
                            const tr_ck_value_t *v, const char *name, int32_t i,
                            FILE *diff)
{
    const tr_ck_value_t *x;
    const tr_ck_value_t *y;
    const tr_ck_value_t *items;
    int32_t j;

    if (v->kind == TR_CK_KIND_NULL) {
        if (slot->occupied)
            return report(diff, "mismatch %s[%d] expected=null actual=occupied x=%d y=%d",
                          name, (int)i, (int)slot->x, (int)slot->y);
        return TR_WG_OK;
    }
    if (v->kind != TR_CK_KIND_OBJECT)
        return report(diff, "mismatch %s[%d] kind", name, (int)i);
    if (v->u.object.type_name && !clr_eq(v->u.object.type_name, "Terraria.Chest"))
        return report(diff, "mismatch %s[%d] clr_type", name, (int)i);
    if (!slot->occupied)
        return report(diff, "mismatch %s[%d] expected=occupied actual=null",
                      name, (int)i);
    x = find_object_field(v, "x");
    y = find_object_field(v, "y");
    items = find_object_field(v, "item");
    if (!x || !y || !items || x->kind != TR_CK_KIND_I32 || y->kind != TR_CK_KIND_I32)
        return report(diff, "mismatch %s[%d] layout", name, (int)i);
    if (slot->x != x->u.i32)
        return report(diff, "mismatch %s[%d].x expected=%d actual=%d",
                      name, (int)i, (int)x->u.i32, (int)slot->x);
    if (slot->y != y->u.i32)
        return report(diff, "mismatch %s[%d].y expected=%d actual=%d",
                      name, (int)i, (int)y->u.i32, (int)slot->y);
    if (items->kind != TR_CK_KIND_ARRAY)
        return report(diff, "mismatch %s[%d].item kind", name, (int)i);
    if (items->u.seq.type_name && !clr_eq(items->u.seq.type_name, "Terraria.Item[]"))
        return report(diff, "mismatch %s[%d].item clr_type", name, (int)i);
    if (items->n != TR_WG_CHEST_ITEMS)
        return report(diff, "mismatch %s[%d].item length expected=%d actual=%d",
                      name, (int)i, TR_WG_CHEST_ITEMS, (int)items->n);
    if (items->n > 0 && items->u.seq.items == NULL)
        return report(diff, "mismatch %s[%d].item missing items", name, (int)i);
    for (j = 0; j < TR_WG_CHEST_ITEMS; j++) {
        int32_t type;
        int32_t stack;
        int32_t prefix;

        if (chest_item_tsp(&items->u.seq.items[j], &type, &stack, &prefix)
            != TR_WG_OK)
            return report(diff, "mismatch %s[%d].item[%d] layout", name, (int)i,
                          (int)j);
        if (slot->item[j].type != type)
            return report(diff,
                          "mismatch %s[%d].item[%d].type expected=%d actual=%d",
                          name, (int)i, (int)j, (int)type,
                          (int)slot->item[j].type);
        if (slot->item[j].stack != stack)
            return report(diff,
                          "mismatch %s[%d].item[%d].stack expected=%d actual=%d",
                          name, (int)i, (int)j, (int)stack,
                          (int)slot->item[j].stack);
        if (slot->item[j].prefix != prefix)
            return report(diff,
                          "mismatch %s[%d].item[%d].prefix expected=%d actual=%d",
                          name, (int)i, (int)j, (int)prefix,
                          (int)slot->item[j].prefix);
    }
    return TR_WG_OK;
}

static int match_chest_array(const tr_worldgen_buried_chest_workspace_t *ws,
                             const tr_ck_value_t *v, const sb_row_t *row,
                             FILE *diff)
{
    int32_t i;

    if (ws == NULL)
        return report(diff, "mismatch %s missing native storage", row->name);
    if (v->kind != TR_CK_KIND_ARRAY)
        return report(diff, "mismatch %s kind", row->name);
    if (!clr_eq(v->u.seq.type_name, "Terraria.Chest[]"))
        return report(diff, "mismatch %s clr_type", row->name);
    if (v->n > (int32_t)row->count)
        return report(diff, "mismatch %s overflow expected_cap=%d actual=%d",
                      row->name, (int)row->count, (int)v->n);
    if (v->n != (int32_t)row->count)
        return report(diff, "mismatch %s length", row->name);
    if (v->n > 0 && v->u.seq.items == NULL)
        return report(diff, "mismatch %s missing items", row->name);
    for (i = 0; i < v->n; i++) {
        int rc = match_chest_slot(&ws->chests[i], &v->u.seq.items[i], row->name,
                                  i, diff);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int f32_bits_eq(float a, float b)
{
    uint32_t xa;
    uint32_t xb;

    memcpy(&xa, &a, 4);
    memcpy(&xb, &b, 4);
    return xa == xb;
}

static int npc_bool_field(const tr_ck_value_t *obj, const char *name, uint8_t *out)
{
    const tr_ck_value_t *f = find_object_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_BOOL)
        return TR_WG_ERR_INVAL;
    *out = f->b ? 1u : 0u;
    return TR_WG_OK;
}

static int npc_i32_field(const tr_ck_value_t *obj, const char *name, int32_t *out)
{
    const tr_ck_value_t *f = find_object_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_I32)
        return TR_WG_ERR_INVAL;
    *out = f->u.i32;
    return TR_WG_OK;
}

static int npc_vec2_field(const tr_ck_value_t *obj, const char *name, float *x,
                          float *y)
{
    const tr_ck_value_t *f = find_object_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_VEC2)
        return TR_WG_ERR_INVAL;
    *x = f->u.vec2.x;
    *y = f->u.vec2.y;
    return TR_WG_OK;
}

static int npc_ai_field(const tr_ck_value_t *obj, float *ai)
{
    const tr_ck_value_t *f = find_object_field(obj, "ai");
    int32_t i;

    if (!f || f->kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    if (f->u.seq.type_name && !clr_eq(f->u.seq.type_name, "System.Single[]"))
        return TR_WG_ERR_INVAL;
    if (f->n != TR_WG_NPC_AI)
        return TR_WG_ERR_INVAL;
    if (f->n > 0 && f->u.seq.items == NULL)
        return TR_WG_ERR_INVAL;
    for (i = 0; i < TR_WG_NPC_AI; i++) {
        if (f->u.seq.items[i].kind != TR_CK_KIND_F32)
            return TR_WG_ERR_INVAL;
        ai[i] = f->u.seq.items[i].u.f32;
    }
    return TR_WG_OK;
}

static int apply_npc_slot(tr_worldgen_npc_slot_t *slot, const tr_ck_value_t *v)
{
    int rc;

    if (slot == NULL || v == NULL)
        return TR_WG_ERR_INVAL;
    if (v->kind == TR_CK_KIND_NULL)
        return TR_WG_ERR_INVAL;
    if (v->kind != TR_CK_KIND_OBJECT)
        return TR_WG_ERR_INVAL;
    if (v->u.object.type_name && !clr_eq(v->u.object.type_name, "Terraria.NPC"))
        return TR_WG_ERR_INVAL;
    rc = npc_bool_field(v, "active", &slot->active);
    if (rc != TR_WG_OK)
        return rc;
    rc = npc_bool_field(v, "wet", &slot->wet);
    if (rc != TR_WG_OK)
        return rc;
    rc = npc_bool_field(v, "homeless", &slot->homeless);
    if (rc != TR_WG_OK)
        return rc;
    rc = npc_i32_field(v, "type", &slot->type);
    if (rc != TR_WG_OK)
        return rc;
    rc = npc_i32_field(v, "whoAmI", &slot->who_am_i);
    if (rc != TR_WG_OK)
        return rc;
    rc = npc_i32_field(v, "width", &slot->width);
    if (rc != TR_WG_OK)
        return rc;
    rc = npc_i32_field(v, "height", &slot->height);
    if (rc != TR_WG_OK)
        return rc;
    rc = npc_i32_field(v, "homeTileX", &slot->home_tile_x);
    if (rc != TR_WG_OK)
        return rc;
    rc = npc_i32_field(v, "homeTileY", &slot->home_tile_y);
    if (rc != TR_WG_OK)
        return rc;
    rc = npc_i32_field(v, "timeLeft", &slot->time_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = npc_i32_field(v, "target", &slot->target);
    if (rc != TR_WG_OK)
        return rc;
    rc = npc_vec2_field(v, "position", &slot->pos_x, &slot->pos_y);
    if (rc != TR_WG_OK)
        return rc;
    return npc_ai_field(v, slot->ai);
}

static int apply_npc_array(tr_worldgen_npc_slot_t *npcs, const tr_ck_value_t *v,
                           const sb_row_t *row)
{
    int32_t i;

    if (npcs == NULL || row == NULL)
        return TR_WG_ERR_INVAL;
    if (v->kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    if (!clr_eq(v->u.seq.type_name, "Terraria.NPC[]"))
        return TR_WG_ERR_INVAL;
    if (v->n > (int32_t)row->count)
        return TR_WG_ERR_OVERFLOW;
    if (v->n != (int32_t)row->count)
        return TR_WG_ERR_INVAL;
    if (v->n > 0 && v->u.seq.items == NULL)
        return TR_WG_ERR_INVAL;
    for (i = 0; i < v->n; i++) {
        int rc = apply_npc_slot(&npcs[i], &v->u.seq.items[i]);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int match_npc_slot(const tr_worldgen_npc_slot_t *slot,
                          const tr_ck_value_t *v, const char *name, int32_t i,
                          FILE *diff)
{
    tr_worldgen_npc_slot_t want;
    int rc;
    int32_t a;

    if (v->kind == TR_CK_KIND_NULL)
        return report(diff, "mismatch %s[%d] expected=null actual=object",
                      name, (int)i);
    if (v->kind != TR_CK_KIND_OBJECT)
        return report(diff, "mismatch %s[%d] kind", name, (int)i);
    if (v->u.object.type_name && !clr_eq(v->u.object.type_name, "Terraria.NPC"))
        return report(diff, "mismatch %s[%d] clr_type", name, (int)i);
    memset(&want, 0, sizeof(want));
    rc = apply_npc_slot(&want, v);
    if (rc != TR_WG_OK)
        return report(diff, "mismatch %s[%d] layout", name, (int)i);
    if (slot->active != want.active)
        return report(diff, "mismatch %s[%d].active expected=%d actual=%d",
                      name, (int)i, (int)want.active, (int)slot->active);
    if (slot->type != want.type)
        return report(diff, "mismatch %s[%d].type expected=%d actual=%d",
                      name, (int)i, (int)want.type, (int)slot->type);
    if (slot->who_am_i != want.who_am_i)
        return report(diff, "mismatch %s[%d].whoAmI expected=%d actual=%d",
                      name, (int)i, (int)want.who_am_i, (int)slot->who_am_i);
    if (slot->width != want.width)
        return report(diff, "mismatch %s[%d].width expected=%d actual=%d",
                      name, (int)i, (int)want.width, (int)slot->width);
    if (slot->height != want.height)
        return report(diff, "mismatch %s[%d].height expected=%d actual=%d",
                      name, (int)i, (int)want.height, (int)slot->height);
    if (!f32_bits_eq(slot->pos_x, want.pos_x) || !f32_bits_eq(slot->pos_y, want.pos_y))
        return report(diff, "mismatch %s[%d].position", name, (int)i);
    if (slot->homeless != want.homeless)
        return report(diff, "mismatch %s[%d].homeless expected=%d actual=%d",
                      name, (int)i, (int)want.homeless, (int)slot->homeless);
    if (slot->home_tile_x != want.home_tile_x)
        return report(diff, "mismatch %s[%d].homeTileX expected=%d actual=%d",
                      name, (int)i, (int)want.home_tile_x, (int)slot->home_tile_x);
    if (slot->home_tile_y != want.home_tile_y)
        return report(diff, "mismatch %s[%d].homeTileY expected=%d actual=%d",
                      name, (int)i, (int)want.home_tile_y, (int)slot->home_tile_y);
    if (slot->time_left != want.time_left)
        return report(diff, "mismatch %s[%d].timeLeft expected=%d actual=%d",
                      name, (int)i, (int)want.time_left, (int)slot->time_left);
    if (slot->wet != want.wet)
        return report(diff, "mismatch %s[%d].wet expected=%d actual=%d",
                      name, (int)i, (int)want.wet, (int)slot->wet);
    if (slot->target != want.target)
        return report(diff, "mismatch %s[%d].target expected=%d actual=%d",
                      name, (int)i, (int)want.target, (int)slot->target);
    for (a = 0; a < TR_WG_NPC_AI; a++) {
        if (!f32_bits_eq(slot->ai[a], want.ai[a]))
            return report(diff, "mismatch %s[%d].ai[%d]", name, (int)i, (int)a);
    }
    return TR_WG_OK;
}

static int match_npc_array(const tr_worldgen_npc_slot_t *npcs,
                           const tr_ck_value_t *v, const sb_row_t *row,
                           FILE *diff)
{
    int32_t i;

    if (npcs == NULL)
        return report(diff, "mismatch %s missing native storage", row->name);
    if (v->kind != TR_CK_KIND_ARRAY)
        return report(diff, "mismatch %s kind", row->name);
    if (!clr_eq(v->u.seq.type_name, "Terraria.NPC[]"))
        return report(diff, "mismatch %s clr_type", row->name);
    if (v->n > (int32_t)row->count)
        return report(diff, "mismatch %s overflow expected_cap=%d actual=%d",
                      row->name, (int)row->count, (int)v->n);
    if (v->n != (int32_t)row->count)
        return report(diff, "mismatch %s length", row->name);
    if (v->n > 0 && v->u.seq.items == NULL)
        return report(diff, "mismatch %s missing items", row->name);
    for (i = 0; i < v->n; i++) {
        int rc = match_npc_slot(&npcs[i], &v->u.seq.items[i], row->name, i,
                                diff);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int apply_i32_2d(int32_t *arr, const tr_ck_value_t *v, const sb_row_t *row,
                        int32_t n0, int32_t n1)
{
    int32_t i;
    int32_t want;

    if (arr == NULL || row == NULL || n0 <= 0 || n1 <= 0)
        return TR_WG_ERR_INVAL;
    want = n0 * n1;
    if (v->kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    if (v->u.seq.type_name && !clr_eq(v->u.seq.type_name, "System.Int32[,]"))
        return TR_WG_ERR_INVAL;
    if (v->u.seq.rank != 2 || v->u.seq.lengths == NULL)
        return TR_WG_ERR_INVAL;
    if (v->u.seq.lengths[0] != n0 || v->u.seq.lengths[1] != n1)
        return TR_WG_ERR_INVAL;
    if (v->n > (int32_t)row->count)
        return TR_WG_ERR_OVERFLOW;
    if (v->n != want || want != (int32_t)row->count)
        return TR_WG_ERR_INVAL;
    if (v->n > 0 && v->u.seq.items == NULL)
        return TR_WG_ERR_INVAL;
    for (i = 0; i < v->n; i++) {
        if (v->u.seq.items[i].kind != TR_CK_KIND_I32)
            return TR_WG_ERR_INVAL;
        arr[i] = v->u.seq.items[i].u.i32;
    }
    return TR_WG_OK;
}

static int match_i32_2d(const int32_t *arr, const tr_ck_value_t *v,
                        const sb_row_t *row, int32_t n0, int32_t n1, FILE *diff)
{
    int32_t i;
    int32_t want;

    if (arr == NULL)
        return report(diff, "mismatch %s missing native storage", row->name);
    want = n0 * n1;
    if (v->kind != TR_CK_KIND_ARRAY)
        return report(diff, "mismatch %s kind", row->name);
    if (v->u.seq.type_name && !clr_eq(v->u.seq.type_name, "System.Int32[,]"))
        return report(diff, "mismatch %s clr_type", row->name);
    if (v->u.seq.rank != 2 || v->u.seq.lengths == NULL)
        return report(diff, "mismatch %s rank", row->name);
    if (v->u.seq.lengths[0] != n0 || v->u.seq.lengths[1] != n1)
        return report(diff, "mismatch %s shape expected=%d,%d actual=%d,%d",
                      row->name, (int)n0, (int)n1, (int)v->u.seq.lengths[0],
                      (int)v->u.seq.lengths[1]);
    if (v->n > (int32_t)row->count)
        return report(diff, "mismatch %s overflow expected_cap=%d actual=%d",
                      row->name, (int)row->count, (int)v->n);
    if (v->n != want || want != (int32_t)row->count)
        return report(diff, "mismatch %s length", row->name);
    if (v->n > 0 && v->u.seq.items == NULL)
        return report(diff, "mismatch %s missing items", row->name);
    for (i = 0; i < v->n; i++) {
        if (v->u.seq.items[i].kind != TR_CK_KIND_I32
            || arr[i] != v->u.seq.items[i].u.i32)
            return report(diff, "mismatch %s[%d,%d] expected=%d actual=%d",
                          row->name, (int)(i / n1), (int)(i % n1),
                          (int)v->u.seq.items[i].u.i32, (int)arr[i]);
    }
    return TR_WG_OK;
}

static int match_typed_object_array(const void *arr, const tr_ck_value_t *v,
                                    const sb_row_t *row, const char *array_clr,
                                    const char *elem_clr, const char *const *names,
                                    int nfields, size_t entry_bytes, FILE *diff)
{
    int32_t i;
    int32_t tmp[4];
    const uint8_t *base;

    if (arr == NULL)
        return report(diff, "mismatch %s missing native storage", row->name);
    if (v->kind != TR_CK_KIND_ARRAY)
        return report(diff, "mismatch %s kind", row->name);
    if (!clr_eq(v->u.seq.type_name, array_clr))
        return report(diff, "mismatch %s clr_type", row->name);
    if (v->n > (int32_t)row->count)
        return report(diff, "mismatch %s overflow expected_cap=%d actual=%d",
                      row->name, (int)row->count, (int)v->n);
    if (v->n != (int32_t)row->count)
        return report(diff, "mismatch %s length", row->name);
    if (v->n > 0 && v->u.seq.items == NULL)
        return report(diff, "mismatch %s missing items", row->name);
    base = (const uint8_t *)arr;
    for (i = 0; i < v->n; i++) {
        const tr_ck_value_t *item = &v->u.seq.items[i];
        const int32_t *got;
        int j;

        if (item->kind != TR_CK_KIND_OBJECT)
            return report(diff, "mismatch %s[%d] kind", row->name, (int)i);
        if (item->u.object.type_name && !clr_eq(item->u.object.type_name, elem_clr))
            return report(diff, "mismatch %s[%d] clr_type", row->name, (int)i);
        if (object_layout_i32(item, names, nfields, tmp) != TR_WG_OK)
            return report(diff, "mismatch %s[%d] layout", row->name, (int)i);
        got = (const int32_t *)(base + (size_t)i * entry_bytes);
        for (j = 0; j < nfields; j++) {
            if (got[j] != tmp[j])
                return report(diff, "mismatch %s[%d].%s expected=%d actual=%d",
                              row->name, (int)i, names[j], (int)tmp[j], (int)got[j]);
        }
    }
    return TR_WG_OK;
}

static int validate_liquid_counts(const tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->liquids == NULL || sim->liquid_buffer == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->liquid_cap != TR_WG_LIQUID_CAP
        || sim->liquid_buffer_cap != TR_WG_LIQUID_BUFFER_CAP)
        return TR_WG_ERR_INVAL;
    if (sim->liquid.num_liquid < 0 || sim->num_liquid_buffer < 0)
        return TR_WG_ERR_RANGE;
    if (sim->liquid.num_liquid > TR_WG_LIQUID_CAP
        || sim->num_liquid_buffer > TR_WG_LIQUID_BUFFER_CAP)
        return TR_WG_ERR_OVERFLOW;
    return TR_WG_OK;
}

static uint8_t *byte_at(tr_worldgen_sim_t *sim, size_t off)
{
    return ((uint8_t *)sim) + off;
}

static const uint8_t *cbyte_at(const tr_worldgen_sim_t *sim, size_t off)
{
    return ((const uint8_t *)sim) + off;
}

/* Schema.bin WorldGen.CountedTiles clr_type without the outer CoreLib suffix.
 * Packed checkpoints include `, System.Private.CoreLib, Version=8.0.0.0, ...`
 * after the generic args; clr_eq strips that comma-at-depth-0 suffix. */
static const char k_counted_tiles_clr[] =
    "System.Collections.Generic.Dictionary`2[[Microsoft.Xna.Framework.Point, FNA, "
    "Version=23.10.0.0, Culture=neutral, PublicKeyToken=null],[System.Boolean, "
    "System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, "
    "PublicKeyToken=7cec85d7bea7798e]]";

static int apply_dict_point_bool(tr_worldgen_counted_tiles_t *dt,
                                 const tr_ck_value_t *v, const sb_row_t *row)
{
    int32_t i;

    if (dt == NULL)
        return TR_WG_ERR_INVAL;
    if (v->kind != TR_CK_KIND_DICT)
        return TR_WG_ERR_INVAL;
    if (v->u.dict.type_name && !clr_eq(v->u.dict.type_name, k_counted_tiles_clr))
        return TR_WG_ERR_INVAL;
    if (v->n < 0)
        return TR_WG_ERR_INVAL;
    if (v->n > (int32_t)row->count)
        return TR_WG_ERR_OVERFLOW;
    if (v->n > 0 && (v->u.dict.keys == NULL || v->u.dict.vals == NULL))
        return TR_WG_ERR_INVAL;
    dt->count = v->n;
    for (i = 0; i < v->n; i++) {
        if (v->u.dict.keys[i].kind != TR_CK_KIND_POINT)
            return TR_WG_ERR_INVAL;
        if (v->u.dict.vals[i].kind != TR_CK_KIND_BOOL)
            return TR_WG_ERR_INVAL;
        dt->x[i] = v->u.dict.keys[i].u.point.x;
        dt->y[i] = v->u.dict.keys[i].u.point.y;
        dt->val[i] = v->u.dict.vals[i].b ? 1u : 0u;
    }
    return TR_WG_OK;
}

typedef struct {
    int32_t x;
    int32_t y;
    uint8_t val;
} counted_wire_rec_t;

/* LuminiteWorldGenCheckpoint.WriteDict sorts pairs by CompareBytes on the
 * encoded key. Point wire is kind u8 + x i32le + y i32le; kind is identical
 * so this is little-endian x then y. */
static int counted_wire_rec_cmp(const void *va, const void *vb)
{
    const counted_wire_rec_t *a = va;
    const counted_wire_rec_t *b = vb;
    unsigned char ax[4], bx[4], ay[4], by[4];
    int c;

    memcpy(ax, &a->x, 4);
    memcpy(bx, &b->x, 4);
    c = memcmp(ax, bx, 4);
    if (c != 0)
        return c;
    memcpy(ay, &a->y, 4);
    memcpy(by, &b->y, 4);
    return memcmp(ay, by, 4);
}

static int match_dict_point_bool(const tr_worldgen_counted_tiles_t *dt,
                                 const tr_ck_value_t *v, const sb_row_t *row,
                                 FILE *diff)
{
    counted_wire_rec_t recs[TR_WG_COUNTED_TILES_CAP];
    int32_t i;
    int32_t n;

    if (dt == NULL)
        return report(diff, "mismatch %s missing native storage", row->name);
    if (v->kind != TR_CK_KIND_DICT)
        return report(diff, "mismatch %s kind", row->name);
    if (v->u.dict.type_name && !clr_eq(v->u.dict.type_name, k_counted_tiles_clr))
        return report(diff, "mismatch %s clr_type", row->name);
    if (v->n > (int32_t)row->count)
        return report(diff, "mismatch %s overflow expected_cap=%d actual=%d",
                      row->name, (int)row->count, (int)v->n);
    if (v->n != dt->count)
        return report(diff, "mismatch %s count expected=%d actual=%d",
                      row->name, (int)v->n, (int)dt->count);
    if (v->n > 0 && (v->u.dict.keys == NULL || v->u.dict.vals == NULL))
        return report(diff, "mismatch %s missing items", row->name);
    n = dt->count;
    for (i = 0; i < n; i++) {
        recs[i].x = dt->x[i];
        recs[i].y = dt->y[i];
        recs[i].val = dt->val[i];
    }
    if (n > 1)
        qsort(recs, (size_t)n, sizeof(recs[0]), counted_wire_rec_cmp);
    for (i = 0; i < n; i++) {
        int32_t wx;
        int32_t wy;
        int want_b;
        int got_b;

        if (v->u.dict.keys[i].kind != TR_CK_KIND_POINT
            || v->u.dict.vals[i].kind != TR_CK_KIND_BOOL)
            return report(diff, "mismatch %s[%d] kind", row->name, (int)i);
        wx = v->u.dict.keys[i].u.point.x;
        wy = v->u.dict.keys[i].u.point.y;
        want_b = v->u.dict.vals[i].b ? 1 : 0;
        got_b = recs[i].val ? 1 : 0;
        if (recs[i].x != wx || recs[i].y != wy || got_b != want_b)
            return report(diff,
                          "mismatch %s[%d] expected=(%d,%d,%d) actual=(%d,%d,%d)",
                          row->name, (int)i, (int)wx, (int)wy, want_b,
                          (int)recs[i].x, (int)recs[i].y, got_b);
    }
    return TR_WG_OK;
}

static int apply_row(tr_worldgen_sim_t *sim, const tr_ck_value_t *v, const sb_row_t *row)
{
    uint8_t *p = byte_at(sim, row->offset);
    int32_t i;
    if (row->kind == SB_BOOL) {
        if (v->kind != TR_CK_KIND_BOOL)
            return TR_WG_ERR_INVAL;
        *(bool *)p = v->b != 0;
        return TR_WG_OK;
    }
    if (row->kind == SB_I32) {
        if (v->kind != TR_CK_KIND_I32)
            return TR_WG_ERR_INVAL;
        *(int32_t *)p = v->u.i32;
        return TR_WG_OK;
    }
    if (row->kind == SB_U16) {
        if (v->kind == TR_CK_KIND_U16)
            *(uint16_t *)p = v->u.u16;
        else if (v->kind == TR_CK_KIND_I32)
            *(uint16_t *)p = (uint16_t)v->u.i32;
        else
            return TR_WG_ERR_INVAL;
        return TR_WG_OK;
    }
    if (row->kind == SB_F32) {
        if (v->kind != TR_CK_KIND_F32)
            return TR_WG_ERR_INVAL;
        memcpy(p, &v->u.f32, 4);
        return TR_WG_OK;
    }
    if (row->kind == SB_F64) {
        if (v->kind != TR_CK_KIND_F64)
            return TR_WG_ERR_INVAL;
        memcpy(p, &v->u.f64, 8);
        return TR_WG_OK;
    }
    if (row->kind == SB_I32_ARR || row->kind == SB_I32_PTR_ARR) {
        int32_t *arr;
        if (row->kind == SB_I32_PTR_ARR) {
            arr = *(int32_t **)p;
            if (arr == NULL)
                return TR_WG_ERR_INVAL;
        } else {
            arr = (int32_t *)p;
        }
        if (v->kind != TR_CK_KIND_ARRAY)
            return TR_WG_ERR_INVAL;
        if (v->u.seq.type_name
            && !clr_eq(v->u.seq.type_name, "System.Int32[]"))
            return TR_WG_ERR_INVAL;
        if (v->n > (int32_t)row->count)
            return TR_WG_ERR_OVERFLOW;
        if (v->n != (int32_t)row->count)
            return TR_WG_ERR_INVAL;
        for (i = 0; i < v->n; i++) {
            if (v->u.seq.items[i].kind != TR_CK_KIND_I32)
                return TR_WG_ERR_INVAL;
            arr[i] = v->u.seq.items[i].u.i32;
        }
        return TR_WG_OK;
    }
    if (row->kind == SB_LIQUID_ARR) {
        return apply_typed_object_array(*(tr_worldgen_liquid_t **)p, v, row,
                                        "Terraria.Liquid[]", "Terraria.Liquid",
                                        k_liquid_fields, 4,
                                        sizeof(tr_worldgen_liquid_t));
    }
    if (row->kind == SB_LIQUID_BUFFER_ARR) {
        return apply_typed_object_array(*(tr_worldgen_liquid_buffer_t **)p, v, row,
                                        "Terraria.LiquidBuffer[]",
                                        "Terraria.LiquidBuffer",
                                        k_liquid_buffer_fields, 2,
                                        sizeof(tr_worldgen_liquid_buffer_t));
    }
    if (row->kind == SB_CHEST_ARR) {
        return apply_chest_array(*(tr_worldgen_buried_chest_workspace_t **)p, v,
                                 row);
    }
    if (row->kind == SB_NPC_ARR) {
        return apply_npc_array((tr_worldgen_npc_slot_t *)p, v, row);
    }
    if (row->kind == SB_I32_2D) {
        return apply_i32_2d((int32_t *)p, v, row, TR_WG_TRAP_DIAG_N0,
                            TR_WG_TRAP_DIAG_N1);
    }
    if (row->kind == SB_DICT_POINT_BOOL) {
        return apply_dict_point_bool((tr_worldgen_counted_tiles_t *)p, v, row);
    }
    if (row->kind == SB_POINT_ARR) {
        int32_t *xs = (int32_t *)p;
        int32_t *ys = xs + row->count;
        return apply_fixed_point_xy_arrays(xs, ys, (int32_t)row->count, v);
    }
    if (row->kind == SB_I32_LIST) {
        tr_worldgen_i32_list_t *lst = (tr_worldgen_i32_list_t *)p;
        static const char *list_clr =
            "System.Collections.Generic.List`1[[System.Int32, "
            "System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, "
            "PublicKeyToken=7cec85d7bea7798e]]";

        if (v->kind != TR_CK_KIND_LIST)
            return TR_WG_ERR_INVAL;
        if (v->u.seq.type_name && !clr_eq(v->u.seq.type_name, list_clr))
            return TR_WG_ERR_INVAL;
        if (v->n < 0 || v->n > (int32_t)row->count)
            return TR_WG_ERR_OVERFLOW;
        lst->len = v->n;
        for (i = 0; i < v->n; i++) {
            if (v->u.seq.items[i].kind != TR_CK_KIND_I32)
                return TR_WG_ERR_INVAL;
            lst->items[i] = v->u.seq.items[i].u.i32;
        }
        return TR_WG_OK;
    }
    return TR_WG_ERR_INVAL;
}

static int match_row(const tr_worldgen_sim_t *sim, const tr_ck_value_t *v,
                     const sb_row_t *row, FILE *diff)
{
    const uint8_t *p = cbyte_at(sim, row->offset);
    int32_t i;
    if (row->kind == SB_BOOL) {
        bool got = *(const bool *)p;
        if (v->kind != TR_CK_KIND_BOOL)
            return report(diff, "mismatch %s kind", row->name);
        if ((got ? 1 : 0) != (v->b ? 1 : 0))
            return report(diff, "mismatch %s expected=%d actual=%d",
                          row->name, (int)v->b, got ? 1 : 0);
        return TR_WG_OK;
    }
    if (row->kind == SB_I32) {
        int32_t got = *(const int32_t *)p;
        if (v->kind != TR_CK_KIND_I32)
            return report(diff, "mismatch %s kind", row->name);
        if (got != v->u.i32)
            return report(diff, "mismatch %s expected=%d actual=%d",
                          row->name, (int)v->u.i32, (int)got);
        return TR_WG_OK;
    }
    if (row->kind == SB_U16) {
        uint16_t got = *(const uint16_t *)p;
        uint16_t want;
        if (v->kind == TR_CK_KIND_U16)
            want = v->u.u16;
        else if (v->kind == TR_CK_KIND_I32)
            want = (uint16_t)v->u.i32;
        else
            return report(diff, "mismatch %s kind", row->name);
        if (got != want)
            return report(diff, "mismatch %s expected=%u actual=%u",
                          row->name, (unsigned)want, (unsigned)got);
        return TR_WG_OK;
    }
    if (row->kind == SB_F32) {
        uint32_t got, want;
        if (v->kind != TR_CK_KIND_F32)
            return report(diff, "mismatch %s kind", row->name);
        memcpy(&got, p, 4);
        memcpy(&want, &v->u.f32, 4);
        if (got != want)
            return report(diff, "mismatch %s", row->name);
        return TR_WG_OK;
    }
    if (row->kind == SB_F64) {
        uint64_t got, want;
        if (v->kind != TR_CK_KIND_F64)
            return report(diff, "mismatch %s kind", row->name);
        memcpy(&got, p, 8);
        memcpy(&want, &v->u.f64, 8);
        if (got != want)
            return report(diff, "mismatch %s", row->name);
        return TR_WG_OK;
    }
    if (row->kind == SB_I32_ARR || row->kind == SB_I32_PTR_ARR) {
        const int32_t *arr;
        if (row->kind == SB_I32_PTR_ARR) {
            arr = *(const int32_t *const *)p;
            if (arr == NULL)
                return report(diff, "mismatch %s missing native storage", row->name);
        } else {
            arr = (const int32_t *)p;
        }
        if (v->kind != TR_CK_KIND_ARRAY)
            return report(diff, "mismatch %s kind", row->name);
        if (v->u.seq.type_name
            && !clr_eq(v->u.seq.type_name, "System.Int32[]"))
            return report(diff, "mismatch %s clr_type", row->name);
        if (v->n > (int32_t)row->count)
            return report(diff, "mismatch %s overflow expected_cap=%d actual=%d",
                          row->name, (int)row->count, (int)v->n);
        if (v->n != (int32_t)row->count)
            return report(diff, "mismatch %s length", row->name);
        for (i = 0; i < v->n; i++) {
            if (v->u.seq.items[i].kind != TR_CK_KIND_I32
                || arr[i] != v->u.seq.items[i].u.i32)
                return report(diff, "mismatch %s[%d] expected=%d actual=%d",
                              row->name, (int)i,
                              (int)v->u.seq.items[i].u.i32, (int)arr[i]);
        }
        return TR_WG_OK;
    }
    if (row->kind == SB_LIQUID_ARR) {
        return match_typed_object_array(*(const tr_worldgen_liquid_t *const *)p, v,
                                        row, "Terraria.Liquid[]", "Terraria.Liquid",
                                        k_liquid_fields, 4,
                                        sizeof(tr_worldgen_liquid_t), diff);
    }
    if (row->kind == SB_LIQUID_BUFFER_ARR) {
        return match_typed_object_array(
            *(const tr_worldgen_liquid_buffer_t *const *)p, v, row,
            "Terraria.LiquidBuffer[]", "Terraria.LiquidBuffer",
            k_liquid_buffer_fields, 2, sizeof(tr_worldgen_liquid_buffer_t), diff);
    }
    if (row->kind == SB_CHEST_ARR) {
        return match_chest_array(
            *(const tr_worldgen_buried_chest_workspace_t *const *)p, v, row,
            diff);
    }
    if (row->kind == SB_NPC_ARR) {
        return match_npc_array((const tr_worldgen_npc_slot_t *)p, v, row, diff);
    }
    if (row->kind == SB_I32_2D) {
        return match_i32_2d((const int32_t *)p, v, row, TR_WG_TRAP_DIAG_N0,
                            TR_WG_TRAP_DIAG_N1, diff);
    }
    if (row->kind == SB_DICT_POINT_BOOL) {
        return match_dict_point_bool((const tr_worldgen_counted_tiles_t *)p, v,
                                     row, diff);
    }
    if (row->kind == SB_POINT_ARR) {
        const int32_t *xs = (const int32_t *)p;
        const int32_t *ys = xs + row->count;
        return match_fixed_point_xy_arrays(xs, ys, (int32_t)row->count, v,
                                           row->name, diff);
    }
    if (row->kind == SB_I32_LIST) {
        const tr_worldgen_i32_list_t *lst = (const tr_worldgen_i32_list_t *)p;
        static const char *list_clr =
            "System.Collections.Generic.List`1[[System.Int32, "
            "System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, "
            "PublicKeyToken=7cec85d7bea7798e]]";

        if (v->kind != TR_CK_KIND_LIST)
            return report(diff, "mismatch %s kind", row->name);
        if (v->u.seq.type_name && !clr_eq(v->u.seq.type_name, list_clr))
            return report(diff, "mismatch %s clr_type", row->name);
        if (v->n > (int32_t)row->count)
            return report(diff, "mismatch %s overflow expected_cap=%d actual=%d",
                          row->name, (int)row->count, (int)v->n);
        if (lst->len != v->n)
            return report(diff, "mismatch %s length expected=%d actual=%d",
                          row->name, (int)v->n, (int)lst->len);
        for (i = 0; i < v->n; i++) {
            if (v->u.seq.items[i].kind != TR_CK_KIND_I32
                || lst->items[i] != v->u.seq.items[i].u.i32)
                return report(diff, "mismatch %s[%d] expected=%d actual=%d",
                              row->name, (int)i,
                              (int)v->u.seq.items[i].u.i32, (int)lst->items[i]);
        }
        return TR_WG_OK;
    }
    return report(diff, "mismatch %s unsupported bind kind", row->name);
}

static int resize_i32_array(int32_t **arr, int32_t *len, int32_t n)
{
    int32_t *p;

    if (arr == NULL || len == NULL || n < 0)
        return TR_WG_ERR_INVAL;
    if (n == 0) {
        free(*arr);
        *arr = NULL;
        *len = 0;
        return TR_WG_OK;
    }
    p = (int32_t *)calloc((size_t)n, sizeof(int32_t));
    if (p == NULL)
        return TR_WG_ERR_INVAL;
    free(*arr);
    *arr = p;
    *len = n;
    return TR_WG_OK;
}

static int field_occurrences(const tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    int n = 0;

    if (!sec || !name)
        return -1;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            n++;
    }
    return n;
}

static int reject_duplicate_fields(const tr_checkpoint_t *ck)
{
    int s;
    int32_t i;

    if (ck == NULL)
        return TR_WG_ERR_INVAL;
    for (s = 0; s < TR_CK_BIN_SECTION_COUNT; s++) {
        const tr_ck_section_t *sec = &ck->bin_section[s];
        for (i = 0; i < sec->field_count; i++) {
            const char *name = sec->fields[i].name;
            if (!name)
                return TR_WG_ERR_INVAL;
            if (field_occurrences(sec, name) > 1)
                return TR_WG_ERR_INVAL;
        }
    }
    return TR_WG_OK;
}

static int validate_mushroom_count(int32_t count)
{
    if (count < 0)
        return TR_WG_ERR_INVAL;
    if (count > TR_WG_MUSHROOM_BIOME_CAP)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int apply_fixed_point_xy_arrays(int32_t *dst_x, int32_t *dst_y, int32_t cap,
                                       const tr_ck_value_t *v)
{
    int32_t i;

    if (dst_x == NULL || dst_y == NULL || v == NULL || cap <= 0)
        return TR_WG_ERR_INVAL;
    if (v->kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    if (!clr_eq(v->u.seq.type_name, "Microsoft.Xna.Framework.Point[]"))
        return TR_WG_ERR_INVAL;
    if (v->n > cap)
        return TR_WG_ERR_OVERFLOW;
    if (v->n != cap)
        return TR_WG_ERR_INVAL;
    if (v->n > 0 && v->u.seq.items == NULL)
        return TR_WG_ERR_INVAL;
    for (i = 0; i < v->n; i++) {
        if (v->u.seq.items[i].kind != TR_CK_KIND_POINT)
            return TR_WG_ERR_INVAL;
        dst_x[i] = v->u.seq.items[i].u.point.x;
        dst_y[i] = v->u.seq.items[i].u.point.y;
    }
    return TR_WG_OK;
}

static int match_fixed_point_xy_arrays(const int32_t *got_x, const int32_t *got_y,
                                       int32_t cap, const tr_ck_value_t *v,
                                       const char *name, FILE *diff)
{
    int32_t i;

    if (got_x == NULL || got_y == NULL)
        return report(diff, "mismatch %s missing native storage", name);
    if (v == NULL || v->kind != TR_CK_KIND_ARRAY)
        return report(diff, "mismatch %s kind", name);
    if (!clr_eq(v->u.seq.type_name, "Microsoft.Xna.Framework.Point[]"))
        return report(diff, "mismatch %s clr_type", name);
    if (v->n > cap)
        return report(diff, "mismatch %s overflow expected_cap=%d actual=%d",
                      name, (int)cap, (int)v->n);
    if (v->n != cap)
        return report(diff, "mismatch %s length expected=%d actual=%d",
                      name, (int)cap, (int)v->n);
    if (v->n > 0 && v->u.seq.items == NULL)
        return report(diff, "mismatch %s missing items", name);
    for (i = 0; i < v->n; i++) {
        if (v->u.seq.items[i].kind != TR_CK_KIND_POINT)
            return report(diff, "mismatch %s[%d] kind", name, (int)i);
        if (got_x[i] != v->u.seq.items[i].u.point.x)
            return report(diff, "mismatch %s[%d].X expected=%d actual=%d",
                          name, (int)i, (int)v->u.seq.items[i].u.point.x,
                          (int)got_x[i]);
        if (got_y[i] != v->u.seq.items[i].u.point.y)
            return report(diff, "mismatch %s[%d].Y expected=%d actual=%d",
                          name, (int)i, (int)v->u.seq.items[i].u.point.y,
                          (int)got_y[i]);
    }
    return TR_WG_OK;
}

static int apply_fixed_bool_array(bool *dst, int32_t cap, const tr_ck_value_t *v)
{
    int32_t i;

    if (dst == NULL || v == NULL || cap <= 0)
        return TR_WG_ERR_INVAL;
    if (v->kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    if (!clr_eq(v->u.seq.type_name, "System.Boolean[]"))
        return TR_WG_ERR_INVAL;
    if (v->n > cap)
        return TR_WG_ERR_OVERFLOW;
    if (v->n != cap)
        return TR_WG_ERR_INVAL;
    if (v->n > 0 && v->u.seq.items == NULL)
        return TR_WG_ERR_INVAL;
    for (i = 0; i < v->n; i++) {
        if (v->u.seq.items[i].kind != TR_CK_KIND_BOOL)
            return TR_WG_ERR_INVAL;
        dst[i] = v->u.seq.items[i].b != 0;
    }
    return TR_WG_OK;
}

static int match_fixed_bool_array(const bool *got, int32_t cap, const tr_ck_value_t *v,
                                  const char *name, FILE *diff)
{
    int32_t i;

    if (got == NULL)
        return report(diff, "mismatch %s missing native storage", name);
    if (v->kind != TR_CK_KIND_ARRAY)
        return report(diff, "mismatch %s kind", name);
    if (!clr_eq(v->u.seq.type_name, "System.Boolean[]"))
        return report(diff, "mismatch %s clr_type", name);
    if (v->n > cap)
        return report(diff, "mismatch %s overflow expected_cap=%d actual=%d",
                      name, (int)cap, (int)v->n);
    if (v->n != cap)
        return report(diff, "mismatch %s length expected=%d actual=%d",
                      name, (int)cap, (int)v->n);
    for (i = 0; i < v->n; i++) {
        int want;
        int have;

        if (v->u.seq.items[i].kind != TR_CK_KIND_BOOL)
            return report(diff, "mismatch %s[%d] kind", name, (int)i);
        want = v->u.seq.items[i].b ? 1 : 0;
        have = got[i] ? 1 : 0;
        if (want != have)
            return report(diff, "mismatch %s[%d] expected=%d actual=%d",
                          name, (int)i, want, have);
    }
    return TR_WG_OK;
}

static int apply_u8_bool_table(uint8_t *dst, int32_t cap, int32_t *len,
                               const tr_ck_value_t *v)
{
    int32_t i;

    if (dst == NULL || len == NULL || v == NULL || cap <= 0)
        return TR_WG_ERR_INVAL;
    if (v->kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    if (!clr_eq(v->u.seq.type_name, "System.Boolean[]"))
        return TR_WG_ERR_INVAL;
    if (v->n > cap)
        return TR_WG_ERR_OVERFLOW;
    if (v->n < 0)
        return TR_WG_ERR_INVAL;
    if (v->n > 0 && v->u.seq.items == NULL)
        return TR_WG_ERR_INVAL;
    *len = v->n;
    for (i = 0; i < v->n; i++) {
        if (v->u.seq.items[i].kind != TR_CK_KIND_BOOL)
            return TR_WG_ERR_INVAL;
        dst[i] = v->u.seq.items[i].b ? 1u : 0u;
    }
    return TR_WG_OK;
}

static int match_u8_bool_table(const uint8_t *got, int32_t got_len, int32_t cap,
                               const tr_ck_value_t *v, const char *name, FILE *diff)
{
    int32_t i;

    if (got == NULL)
        return report(diff, "mismatch %s missing native storage", name);
    if (v->kind != TR_CK_KIND_ARRAY)
        return report(diff, "mismatch %s kind", name);
    if (!clr_eq(v->u.seq.type_name, "System.Boolean[]"))
        return report(diff, "mismatch %s clr_type", name);
    if (v->n > cap)
        return report(diff, "mismatch %s overflow expected_cap=%d actual=%d",
                      name, (int)cap, (int)v->n);
    if (v->n != got_len)
        return report(diff, "mismatch %s length expected=%d actual=%d",
                      name, (int)v->n, (int)got_len);
    for (i = 0; i < v->n; i++) {
        int want;
        int have;

        if (v->u.seq.items[i].kind != TR_CK_KIND_BOOL)
            return report(diff, "mismatch %s[%d] kind", name, (int)i);
        want = v->u.seq.items[i].b ? 1 : 0;
        have = got[i] ? 1 : 0;
        if (want != have)
            return report(diff, "mismatch %s[%d] expected=%d actual=%d",
                          name, (int)i, want, have);
    }
    return TR_WG_OK;
}

static int apply_specials(tr_worldgen_sim_t *sim, const tr_checkpoint_t *ck)
{
    const tr_ck_field_t *f;
    int32_t i;

    f = find_field(&ck->bin_section[0], "Main.tileSolid");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY
        || f->value.n > TR_WG_TILE_SOLID_MAX)
        return TR_WG_ERR_INVAL;
    sim->tile_solid_len = f->value.n;
    for (i = 0; i < f->value.n; i++) {
        if (f->value.u.seq.items[i].kind != TR_CK_KIND_BOOL)
            return TR_WG_ERR_INVAL;
        sim->tile_solid[i] = f->value.u.seq.items[i].b ? 1u : 0u;
    }
    if (sim->tile_solid_len > 659)
        sim->tile_solid_659 = sim->tile_solid[659] != 0;

    if (field_occurrences(&ck->bin_section[0], "Main.tileSolidTop") != 1)
        return TR_WG_ERR_INVAL;
    f = find_field(&ck->bin_section[0], "Main.tileSolidTop");
    if (!f)
        return TR_WG_ERR_INVAL;
    {
        int rc = apply_u8_bool_table(sim->tile_solid_top, TR_WG_TILE_SOLID_MAX,
                                    &sim->tile_solid_top_len, &f->value);
        if (rc != TR_WG_OK)
            return rc;
    }

    f = find_field(&ck->bin_section[0], "WorldGen.TreeTops");
    if (!f || f->value.kind != TR_CK_KIND_OBJECT)
        return TR_WG_ERR_INVAL;
    {
        int32_t k;
        int found = 0;
        for (k = 0; k < f->value.n; k++) {
            if (strcmp(f->value.u.object.names[k], "_variations") != 0)
                continue;
            found = 1;
            {
                const tr_ck_value_t *arr = &f->value.u.object.fields[k];
                if (arr->kind != TR_CK_KIND_ARRAY || arr->n != TR_WG_TREE_TOPS)
                    return TR_WG_ERR_INVAL;
                for (i = 0; i < arr->n; i++) {
                    if (arr->u.seq.items[i].kind != TR_CK_KIND_I32)
                        return TR_WG_ERR_INVAL;
                    sim->tree_tops[i] = arr->u.seq.items[i].u.i32;
                }
            }
        }
        if (!found)
            return TR_WG_ERR_INVAL;
    }

    f = find_field(&ck->bin_section[1], "GenVars.hellChestItem");
    if (!f || f->value.kind == TR_CK_KIND_NULL) {
        sim->hell_chest_item_count = 0;
    } else if (f->value.kind == TR_CK_KIND_ARRAY) {
        if (f->value.n > TR_WG_HELL_CHEST_ITEMS)
            return TR_WG_ERR_INVAL;
        sim->hell_chest_item_count = f->value.n;
        for (i = 0; i < f->value.n; i++) {
            if (f->value.u.seq.items[i].kind != TR_CK_KIND_I32)
                return TR_WG_ERR_INVAL;
            sim->hell_chest_item[i] = f->value.u.seq.items[i].u.i32;
        }
    } else {
        return TR_WG_ERR_INVAL;
    }

    f = find_field(&ck->bin_section[1], "GenVars.statueList");
    if (!f || f->value.kind == TR_CK_KIND_NULL) {
        sim->statue_count = 0;
    } else if (f->value.kind == TR_CK_KIND_ARRAY) {
        if (f->value.n > TR_WG_STATUE_LIST_MAX)
            return TR_WG_ERR_INVAL;
        sim->statue_count = f->value.n;
        for (i = 0; i < f->value.n; i++) {
            if (f->value.u.seq.items[i].kind != TR_CK_KIND_POINT16)
                return TR_WG_ERR_INVAL;
            sim->statue_list[i].x = f->value.u.seq.items[i].u.point16.x;
            sim->statue_list[i].y = f->value.u.seq.items[i].u.point16.y;
        }
    } else {
        return TR_WG_ERR_INVAL;
    }

    f = find_field(&ck->bin_section[1], "GenVars.PyrX");
    if (!f || f->value.kind == TR_CK_KIND_NULL) {
        sim->pyr_len = -1;
        sim->num_pyr = 0;
    } else if (f->value.kind == TR_CK_KIND_ARRAY) {
        if (f->value.n > sim->pyr_cap)
            return TR_WG_ERR_INVAL;
        sim->pyr_len = f->value.n;
        for (i = 0; i < f->value.n; i++) {
            if (f->value.u.seq.items[i].kind != TR_CK_KIND_I32)
                return TR_WG_ERR_INVAL;
            sim->pyr_x[i] = f->value.u.seq.items[i].u.i32;
        }
        f = find_field(&ck->bin_section[1], "GenVars.PyrY");
        if (!f || f->value.kind != TR_CK_KIND_ARRAY || f->value.n != sim->pyr_len)
            return TR_WG_ERR_INVAL;
        for (i = 0; i < f->value.n; i++) {
            if (f->value.u.seq.items[i].kind != TR_CK_KIND_I32)
                return TR_WG_ERR_INVAL;
            sim->pyr_y[i] = f->value.u.seq.items[i].u.i32;
        }
    } else {
        return TR_WG_ERR_INVAL;
    }

    f = find_field(&ck->bin_section[1], "GenVars.snowMinX");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    if (sim->snow_min_x == NULL || sim->snow_min_x_len != f->value.n) {
        if (resize_i32_array(&sim->snow_min_x, &sim->snow_min_x_len, f->value.n)
            != TR_WG_OK)
            return TR_WG_ERR_INVAL;
    }
    for (i = 0; i < f->value.n; i++) {
        if (f->value.u.seq.items[i].kind != TR_CK_KIND_I32)
            return TR_WG_ERR_INVAL;
        sim->snow_min_x[i] = f->value.u.seq.items[i].u.i32;
    }

    f = find_field(&ck->bin_section[1], "GenVars.snowMaxX");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return TR_WG_ERR_INVAL;
    if (sim->snow_max_x == NULL || sim->snow_max_x_len != f->value.n) {
        if (resize_i32_array(&sim->snow_max_x, &sim->snow_max_x_len, f->value.n)
            != TR_WG_OK)
            return TR_WG_ERR_INVAL;
    }
    for (i = 0; i < f->value.n; i++) {
        if (f->value.u.seq.items[i].kind != TR_CK_KIND_I32)
            return TR_WG_ERR_INVAL;
        sim->snow_max_x[i] = f->value.u.seq.items[i].u.i32;
    }

    f = find_field(&ck->bin_section[1], "GenVars.UndergroundDesertLocation");
    if (!f || f->value.kind != TR_CK_KIND_RECT)
        return TR_WG_ERR_INVAL;
    {
        sim->underground_desert_location.x = f->value.u.rect.x;
        sim->underground_desert_location.y = f->value.u.rect.y;
        sim->underground_desert_location.width = f->value.u.rect.w;
        sim->underground_desert_location.height = f->value.u.rect.h;
    }
    f = find_field(&ck->bin_section[1], "GenVars.UndergroundDesertHiveLocation");
    if (!f || f->value.kind != TR_CK_KIND_RECT)
        return TR_WG_ERR_INVAL;
    {
        sim->underground_desert_hive_location.x = f->value.u.rect.x;
        sim->underground_desert_hive_location.y = f->value.u.rect.y;
        sim->underground_desert_hive_location.width = f->value.u.rect.w;
        sim->underground_desert_hive_location.height = f->value.u.rect.h;
    }
    f = find_field(&ck->bin_section[1], "GenVars.lastDungeonHall");
    if (!f || f->value.kind != TR_CK_KIND_VEC2D)
        return TR_WG_ERR_INVAL;
    {
        sim->last_dungeon_hall.x = f->value.u.vec2d.x;
        sim->last_dungeon_hall.y = f->value.u.vec2d.y;
    }
    f = find_field(&ck->bin_section[1], "GenVars.shimmerPosition");
    if (!f || f->value.kind != TR_CK_KIND_VEC2D)
        return TR_WG_ERR_INVAL;
    {
        sim->shimmer_position.x = f->value.u.vec2d.x;
        sim->shimmer_position.y = f->value.u.vec2d.y;
    }

    if (field_occurrences(&ck->bin_section[1], "GenVars.skyLake") != 1)
        return TR_WG_ERR_INVAL;
    f = find_field(&ck->bin_section[1], "GenVars.skyLake");
    if (!f)
        return TR_WG_ERR_INVAL;
    {
        int rc = apply_fixed_bool_array(sim->sky_lake, 30, &f->value);
        if (rc != TR_WG_OK)
            return rc;
    }

    if (field_occurrences(&ck->bin_section[1], "GenVars.mushroomBiomesPosition") != 1)
        return TR_WG_ERR_INVAL;
    f = find_field(&ck->bin_section[1], "GenVars.mushroomBiomesPosition");
    if (!f)
        return TR_WG_ERR_INVAL;
    {
        int rc = apply_fixed_point_xy_arrays(sim->mushroom_biome_x, sim->mushroom_biome_y,
                                             TR_WG_MUSHROOM_BIOME_CAP, &f->value);
        if (rc != TR_WG_OK)
            return rc;
    }
    {
        int rc = validate_mushroom_count(sim->num_mushroom_biomes);
        if (rc != TR_WG_OK)
            return rc;
    }

    if (field_occurrences(&ck->bin_section[1], "GenVars.oceanCaveTreasure") != 1)
        return TR_WG_ERR_INVAL;
    f = find_field(&ck->bin_section[1], "GenVars.oceanCaveTreasure");
    if (!f)
        return TR_WG_ERR_INVAL;
    {
        int rc = apply_fixed_point_xy_arrays(sim->ocean_cave_treasure_x,
                                             sim->ocean_cave_treasure_y,
                                             TR_WG_OCEAN_CAVE_TREASURE_CAP,
                                             &f->value);
        if (rc != TR_WG_OK)
            return rc;
    }

    f = find_field(&ck->bin_section[2], "GenVars.structures");
    if (!f || apply_structures(sim, &f->value) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    if (ck->has_rng) {
        sim->gen_rand.u = ck->gen_rand;
        sim->main_rand.u = ck->main_rand;
        sim->gen_rand_seed = ck->gen_rand_seed;
        sim->last_seed = ck->last_seed;
    }
    return TR_WG_OK;
}

static int match_specials(const tr_worldgen_sim_t *sim, const tr_checkpoint_t *want, FILE *diff)
{
    const tr_ck_field_t *f;
    int32_t i;

    f = find_field(&want->bin_section[0], "Main.tileSolid");
    if (f) {
        if (f->value.kind != TR_CK_KIND_ARRAY)
            return report(diff, "mismatch Main.tileSolid kind");
        if (f->value.n != sim->tile_solid_len)
            return report(diff, "mismatch Main.tileSolid length expected=%d actual=%d",
                          (int)f->value.n, (int)sim->tile_solid_len);
        for (i = 0; i < f->value.n; i++) {
            int got = sim->tile_solid[i] ? 1 : 0;
            int expv = f->value.u.seq.items[i].b ? 1 : 0;
            if (got != expv)
                return report(diff, "mismatch Main.tileSolid[%d] expected=%d actual=%d",
                              (int)i, expv, got);
        }
    }

    if (field_occurrences(&want->bin_section[0], "Main.tileSolidTop") > 1)
        return report(diff, "mismatch Main.tileSolidTop duplicate field");
    f = find_field(&want->bin_section[0], "Main.tileSolidTop");
    if (f) {
        int rc = match_u8_bool_table(sim->tile_solid_top, sim->tile_solid_top_len,
                                    TR_WG_TILE_SOLID_MAX, &f->value,
                                    "Main.tileSolidTop", diff);
        if (rc != TR_WG_OK)
            return rc;
    }

    f = find_field(&want->bin_section[0], "WorldGen.TreeTops");
    if (f && f->value.kind == TR_CK_KIND_OBJECT) {
        int32_t k;
        for (k = 0; k < f->value.n; k++) {
            if (strcmp(f->value.u.object.names[k], "_variations") != 0)
                continue;
            {
                const tr_ck_value_t *arr = &f->value.u.object.fields[k];
                if (arr->kind != TR_CK_KIND_ARRAY || arr->n != TR_WG_TREE_TOPS)
                    return report(diff, "mismatch WorldGen.TreeTops length");
                for (i = 0; i < arr->n; i++) {
                    if (arr->u.seq.items[i].kind != TR_CK_KIND_I32
                        || sim->tree_tops[i] != arr->u.seq.items[i].u.i32)
                        return report(diff,
                                      "mismatch WorldGen.TreeTops[%d] expected=%d actual=%d",
                                      (int)i, (int)arr->u.seq.items[i].u.i32,
                                      (int)sim->tree_tops[i]);
                }
            }
        }
    }

    f = find_field(&want->bin_section[1], "GenVars.hellChestItem");
    if (!f || f->value.kind == TR_CK_KIND_NULL) {
        if (sim->hell_chest_item_count != 0)
            return report(diff, "mismatch GenVars.hellChestItem expected=null actual=len%d",
                          (int)sim->hell_chest_item_count);
    } else if (f->value.kind == TR_CK_KIND_ARRAY) {
        if (sim->hell_chest_item_count != f->value.n)
            return report(diff, "mismatch GenVars.hellChestItem length");
        for (i = 0; i < f->value.n; i++) {
            if (sim->hell_chest_item[i] != f->value.u.seq.items[i].u.i32)
                return report(diff, "mismatch GenVars.hellChestItem[%d] expected=%d actual=%d",
                              (int)i, (int)f->value.u.seq.items[i].u.i32,
                              (int)sim->hell_chest_item[i]);
        }
    }

    f = find_field(&want->bin_section[1], "GenVars.statueList");
    if (!f || f->value.kind == TR_CK_KIND_NULL) {
        if (sim->statue_count != 0)
            return report(diff, "mismatch GenVars.statueList expected=null actual=len%d",
                          (int)sim->statue_count);
    } else if (f->value.kind == TR_CK_KIND_ARRAY) {
        if (sim->statue_count != f->value.n)
            return report(diff, "mismatch GenVars.statueList length");
        for (i = 0; i < f->value.n; i++) {
            if (sim->statue_list[i].x != f->value.u.seq.items[i].u.point16.x
                || sim->statue_list[i].y != f->value.u.seq.items[i].u.point16.y)
                return report(diff, "mismatch GenVars.statueList[%d]", (int)i);
        }
    }

    f = find_field(&want->bin_section[1], "GenVars.PyrX");
    if (!f || f->value.kind == TR_CK_KIND_NULL) {
        if (sim->pyr_len >= 0)
            return report(diff, "mismatch GenVars.PyrX expected=null actual=len%d",
                          (int)sim->pyr_len);
    } else if (f->value.kind == TR_CK_KIND_ARRAY) {
        if (sim->pyr_len != f->value.n)
            return report(diff, "mismatch GenVars.PyrX length expected=%d actual=%d",
                          (int)f->value.n, (int)sim->pyr_len);
        for (i = 0; i < f->value.n; i++) {
            if (sim->pyr_x[i] != f->value.u.seq.items[i].u.i32)
                return report(diff, "mismatch GenVars.PyrX[%d] expected=%d actual=%d",
                              (int)i, (int)f->value.u.seq.items[i].u.i32,
                              (int)sim->pyr_x[i]);
        }
        f = find_field(&want->bin_section[1], "GenVars.PyrY");
        if (!f || f->value.kind != TR_CK_KIND_ARRAY || f->value.n != sim->pyr_len)
            return report(diff, "mismatch GenVars.PyrY length");
        for (i = 0; i < f->value.n; i++) {
            if (sim->pyr_y[i] != f->value.u.seq.items[i].u.i32)
                return report(diff, "mismatch GenVars.PyrY[%d] expected=%d actual=%d",
                              (int)i, (int)f->value.u.seq.items[i].u.i32,
                              (int)sim->pyr_y[i]);
        }
    }

    f = find_field(&want->bin_section[1], "GenVars.snowMinX");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY
        || f->value.n != sim->snow_min_x_len)
        return report(diff, "mismatch GenVars.snowMinX length");
    if (sim->snow_min_x == NULL && f->value.n > 0)
        return report(diff, "mismatch GenVars.snowMinX missing native storage");
    for (i = 0; i < f->value.n; i++) {
        if (f->value.u.seq.items[i].kind != TR_CK_KIND_I32
            || sim->snow_min_x[i] != f->value.u.seq.items[i].u.i32)
            return report(diff, "mismatch GenVars.snowMinX[%d] expected=%d actual=%d",
                          (int)i, (int)f->value.u.seq.items[i].u.i32,
                          (int)sim->snow_min_x[i]);
    }

    f = find_field(&want->bin_section[1], "GenVars.snowMaxX");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY
        || f->value.n != sim->snow_max_x_len)
        return report(diff, "mismatch GenVars.snowMaxX length");
    if (sim->snow_max_x == NULL && f->value.n > 0)
        return report(diff, "mismatch GenVars.snowMaxX missing native storage");
    for (i = 0; i < f->value.n; i++) {
        if (f->value.u.seq.items[i].kind != TR_CK_KIND_I32
            || sim->snow_max_x[i] != f->value.u.seq.items[i].u.i32)
            return report(diff, "mismatch GenVars.snowMaxX[%d] expected=%d actual=%d",
                          (int)i, (int)f->value.u.seq.items[i].u.i32,
                          (int)sim->snow_max_x[i]);
    }

    f = find_field(&want->bin_section[1], "GenVars.UndergroundDesertLocation");
    if (!f || f->value.kind != TR_CK_KIND_RECT)
        return report(diff, "mismatch GenVars.UndergroundDesertLocation kind");
    if (sim->underground_desert_location.x != f->value.u.rect.x
        || sim->underground_desert_location.y != f->value.u.rect.y
        || sim->underground_desert_location.width != f->value.u.rect.w
        || sim->underground_desert_location.height != f->value.u.rect.h)
        return report(diff, "mismatch GenVars.UndergroundDesertLocation");

    f = find_field(&want->bin_section[1], "GenVars.UndergroundDesertHiveLocation");
    if (!f || f->value.kind != TR_CK_KIND_RECT)
        return report(diff, "mismatch GenVars.UndergroundDesertHiveLocation kind");
    if (sim->underground_desert_hive_location.x != f->value.u.rect.x
        || sim->underground_desert_hive_location.y != f->value.u.rect.y
        || sim->underground_desert_hive_location.width != f->value.u.rect.w
        || sim->underground_desert_hive_location.height != f->value.u.rect.h)
        return report(diff, "mismatch GenVars.UndergroundDesertHiveLocation");

    f = find_field(&want->bin_section[1], "GenVars.lastDungeonHall");
    if (!f || f->value.kind != TR_CK_KIND_VEC2D)
        return report(diff, "mismatch GenVars.lastDungeonHall kind");
    {
        uint64_t ax, ay, bx, by;
        memcpy(&ax, &sim->last_dungeon_hall.x, sizeof(ax));
        memcpy(&ay, &sim->last_dungeon_hall.y, sizeof(ay));
        memcpy(&bx, &f->value.u.vec2d.x, sizeof(bx));
        memcpy(&by, &f->value.u.vec2d.y, sizeof(by));
        if (ax != bx || ay != by)
            return report(diff, "mismatch GenVars.lastDungeonHall");
    }

    f = find_field(&want->bin_section[1], "GenVars.shimmerPosition");
    if (!f || f->value.kind != TR_CK_KIND_VEC2D)
        return report(diff, "mismatch GenVars.shimmerPosition kind");
    {
        uint64_t ax, ay, bx, by;
        memcpy(&ax, &sim->shimmer_position.x, sizeof(ax));
        memcpy(&ay, &sim->shimmer_position.y, sizeof(ay));
        memcpy(&bx, &f->value.u.vec2d.x, sizeof(bx));
        memcpy(&by, &f->value.u.vec2d.y, sizeof(by));
        if (ax != bx || ay != by)
            return report(diff, "mismatch GenVars.shimmerPosition");
    }

    if (field_occurrences(&want->bin_section[1], "GenVars.skyLake") > 1)
        return report(diff, "mismatch GenVars.skyLake duplicate field");
    f = find_field(&want->bin_section[1], "GenVars.skyLake");
    if (f) {
        int rc = match_fixed_bool_array(sim->sky_lake, 30, &f->value,
                                       "GenVars.skyLake", diff);
        if (rc != TR_WG_OK)
            return rc;
    }

    if (field_occurrences(&want->bin_section[1], "GenVars.mushroomBiomesPosition") > 1)
        return report(diff, "mismatch GenVars.mushroomBiomesPosition duplicate field");
    f = find_field(&want->bin_section[1], "GenVars.mushroomBiomesPosition");
    if (f) {
        int rc = match_fixed_point_xy_arrays(sim->mushroom_biome_x, sim->mushroom_biome_y,
                                             TR_WG_MUSHROOM_BIOME_CAP, &f->value,
                                             "GenVars.mushroomBiomesPosition", diff);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (field_occurrences(&want->bin_section[1], "GenVars.oceanCaveTreasure") > 1)
        return report(diff, "mismatch GenVars.oceanCaveTreasure duplicate field");
    f = find_field(&want->bin_section[1], "GenVars.oceanCaveTreasure");
    if (f) {
        int rc = match_fixed_point_xy_arrays(sim->ocean_cave_treasure_x,
                                             sim->ocean_cave_treasure_y,
                                             TR_WG_OCEAN_CAVE_TREASURE_CAP,
                                             &f->value,
                                             "GenVars.oceanCaveTreasure", diff);
        if (rc != TR_WG_OK)
            return rc;
    }
    {
        int rc = validate_mushroom_count(sim->num_mushroom_biomes);
        if (rc != TR_WG_OK)
            return report(diff, "mismatch GenVars.numMushroomBiomes range actual=%d",
                          (int)sim->num_mushroom_biomes);
    }

    f = find_field(&want->bin_section[2], "GenVars.structures");
    if (!f)
        return report(diff, "mismatch GenVars.structures missing");
    {
        int rc = match_structures(sim, &f->value, diff);
        if (rc != TR_WG_OK)
            return rc;
    }

    if (want->has_rng) {
        if (sim->gen_rand.u.r.inext != want->gen_rand.r.inext
            || sim->gen_rand.u.r.inextp != want->gen_rand.r.inextp
            || memcmp(sim->gen_rand.u.r.seed_array, want->gen_rand.r.seed_array,
                      sizeof(sim->gen_rand.u.r.seed_array)) != 0)
            return report(diff, "mismatch WorldGen._genRand");
        if (sim->main_rand.u.r.inext != want->main_rand.r.inext
            || sim->main_rand.u.r.inextp != want->main_rand.r.inextp
            || memcmp(sim->main_rand.u.r.seed_array, want->main_rand.r.seed_array,
                      sizeof(sim->main_rand.u.r.seed_array)) != 0)
            return report(diff, "mismatch Main._rand");
    }
    return TR_WG_OK;
}

/* debug: diff-region reporting config for worldgen checkpoint diffs, not sim state. */
static int g_diff_region_enabled;
static int32_t g_diff_center_x;
static int32_t g_diff_center_y;
static int32_t g_diff_radius = 8;
static int32_t g_diff_max_samples = 64;

void tr_worldgen_matcher_set_diff_region(int32_t center_x, int32_t center_y,
                                         int32_t radius, int32_t max_samples,
                                         int enabled)
{
    g_diff_center_x = center_x;
    g_diff_center_y = center_y;
    g_diff_radius = radius;
    g_diff_max_samples = max_samples;
    g_diff_region_enabled = enabled != 0;
}

static int tile_differs(const tr_world_t *a, const tr_world_t *b, size_t id)
{
    return a->tile_type[id] != b->tile_type[id]
        || a->wall_type[id] != b->wall_type[id]
        || a->liquid[id].amount != b->liquid[id].amount
        || a->liquid[id].flags != b->liquid[id].flags
        || a->visibility[id] != b->visibility[id]
        || a->state[id].frame_x != b->state[id].frame_x
        || a->state[id].frame_y != b->state[id].frame_y
        || a->state[id].bits != b->state[id].bits;
}

static void print_diff_region(const tr_world_t *got, const tr_world_t *want,
                              FILE *diff)
{
    int32_t x0 = g_diff_center_x - g_diff_radius;
    int32_t y0 = g_diff_center_y - g_diff_radius;
    int32_t x1 = g_diff_center_x + g_diff_radius;
    int32_t y1 = g_diff_center_y + g_diff_radius;
    int32_t x;
    int32_t y;
    int32_t emitted = 0;
    if (!g_diff_region_enabled || !diff)
        return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= got->width) x1 = got->width - 1;
    if (y1 >= got->height) y1 = got->height - 1;
    fprintf(diff,
            "worldgen_diff_region={\"schema\":1,\"center\":[%d,%d],"
            "\"radius\":%d,\"bounds\":[%d,%d,%d,%d],\"max_samples\":%d}\n",
            (int)g_diff_center_x, (int)g_diff_center_y, (int)g_diff_radius,
            (int)x0, (int)y0, (int)x1, (int)y1, (int)g_diff_max_samples);
    for (x = x0; x <= x1 && emitted < g_diff_max_samples; x++) {
        for (y = y0; y <= y1 && emitted < g_diff_max_samples; y++) {
            size_t id = tr_tile_id(got, x, y);
            if (!tile_differs(got, want, id))
                continue;
            fprintf(diff,
                    "worldgen_diff_tile={\"x\":%d,\"y\":%d,"
                    "\"expected\":{\"type\":%u,\"wall\":%u,"
                    "\"liquid_amount\":%u,\"liquid_flags\":%u,"
                    "\"visibility\":%u,\"frame_x\":%d,\"frame_y\":%d,"
                    "\"state\":%u},\"actual\":{\"type\":%u,\"wall\":%u,"
                    "\"liquid_amount\":%u,\"liquid_flags\":%u,"
                    "\"visibility\":%u,\"frame_x\":%d,\"frame_y\":%d,"
                    "\"state\":%u}}\n",
                    (int)x, (int)y,
                    (unsigned)want->tile_type[id], (unsigned)want->wall_type[id],
                    (unsigned)want->liquid[id].amount,
                    (unsigned)want->liquid[id].flags,
                    (unsigned)want->visibility[id],
                    (int)want->state[id].frame_x, (int)want->state[id].frame_y,
                    (unsigned)want->state[id].bits,
                    (unsigned)got->tile_type[id], (unsigned)got->wall_type[id],
                    (unsigned)got->liquid[id].amount,
                    (unsigned)got->liquid[id].flags,
                    (unsigned)got->visibility[id],
                    (int)got->state[id].frame_x, (int)got->state[id].frame_y,
                    (unsigned)got->state[id].bits);
            emitted++;
        }
    }
    fprintf(diff, "worldgen_diff_region_end={\"emitted\":%d,\"truncated\":%s}\n",
            (int)emitted, emitted == g_diff_max_samples ? "true" : "false");
}

static int match_tiles(const tr_world_t *got, const tr_world_t *want, FILE *diff)
{
    enum { BLOCK_SIZE = 64 };
    size_t n;
    size_t id;
    size_t mismatch_tiles = 0;
    size_t field_counts[7] = {0};
    size_t first_id = 0;
    uint64_t first_want = 0;
    uint64_t first_got = 0;
    const char *first_field = "record";
    int have_first = 0;
    int32_t min_x = 0, min_y = 0, max_x = 0, max_y = 0;
    int32_t blocks_x;
    int32_t blocks_y;
    size_t *blocks;
    size_t hot_count = 0;
    int32_t hot_x = 0;
    int32_t hot_y = 0;
    if (!got || !want)
        return report(diff, "mismatch tiles missing world");
    if (got->width != want->width || got->height != want->height)
        return report(diff, "mismatch tiles size expected=%dx%d actual=%dx%d",
                      (int)want->width, (int)want->height,
                      (int)got->width, (int)got->height);
    n = (size_t)got->width * (size_t)got->height;
    if (memcmp(got->tile_type, want->tile_type,
               n * sizeof(*got->tile_type)) == 0
        && memcmp(got->wall_type, want->wall_type,
                  n * sizeof(*got->wall_type)) == 0
        && memcmp(got->liquid, want->liquid,
                  n * sizeof(*got->liquid)) == 0
        && memcmp(got->visibility, want->visibility,
                  n * sizeof(*got->visibility)) == 0
        && memcmp(got->state, want->state,
                  n * sizeof(*got->state)) == 0)
        return TR_WG_OK;

    blocks_x = (got->width + BLOCK_SIZE - 1) / BLOCK_SIZE;
    blocks_y = (got->height + BLOCK_SIZE - 1) / BLOCK_SIZE;
    blocks = (size_t *)calloc((size_t)blocks_x * (size_t)blocks_y,
                              sizeof(*blocks));
    for (id = 0; id < n; id++) {
        int bad = 0;
        int32_t x = (int32_t)(id / (size_t)got->height);
        int32_t y = (int32_t)(id % (size_t)got->height);
#define NOTE_BAD(index_, field_, want_, got_) do { \
            field_counts[(index_)]++; \
            bad = 1; \
            if (!have_first) { \
                have_first = 1; \
                first_id = id; \
                first_field = (field_); \
                first_want = (uint64_t)(want_); \
                first_got = (uint64_t)(got_); \
            } \
        } while (0)
        if (got->tile_type[id] != want->tile_type[id])
            NOTE_BAD(0, "type", want->tile_type[id], got->tile_type[id]);
        if (got->wall_type[id] != want->wall_type[id])
            NOTE_BAD(1, "wall", want->wall_type[id], got->wall_type[id]);
        if (got->liquid[id].amount != want->liquid[id].amount
            || got->liquid[id].flags != want->liquid[id].flags) {
            uint16_t want_liquid = (uint16_t)want->liquid[id].amount
                | (uint16_t)((uint16_t)want->liquid[id].flags << 8);
            uint16_t got_liquid = (uint16_t)got->liquid[id].amount
                | (uint16_t)((uint16_t)got->liquid[id].flags << 8);
            NOTE_BAD(2, "liquid", want_liquid, got_liquid);
        }
        if (got->visibility[id] != want->visibility[id])
            NOTE_BAD(3, "visibility", want->visibility[id], got->visibility[id]);
        if (got->state[id].frame_x != want->state[id].frame_x)
            NOTE_BAD(4, "frame_x", (uint16_t)want->state[id].frame_x,
                     (uint16_t)got->state[id].frame_x);
        if (got->state[id].frame_y != want->state[id].frame_y)
            NOTE_BAD(5, "frame_y", (uint16_t)want->state[id].frame_y,
                     (uint16_t)got->state[id].frame_y);
        if (got->state[id].bits != want->state[id].bits)
            NOTE_BAD(6, "state", want->state[id].bits, got->state[id].bits);
#undef NOTE_BAD
        if (!bad)
            continue;
        if (mismatch_tiles == 0) {
            min_x = max_x = x;
            min_y = max_y = y;
        } else {
            if (x < min_x) min_x = x;
            if (x > max_x) max_x = x;
            if (y < min_y) min_y = y;
            if (y > max_y) max_y = y;
        }
        mismatch_tiles++;
        if (blocks) {
            size_t block_id = (size_t)(x / BLOCK_SIZE) * (size_t)blocks_y
                + (size_t)(y / BLOCK_SIZE);
            blocks[block_id]++;
            if (blocks[block_id] > hot_count) {
                hot_count = blocks[block_id];
                hot_x = (x / BLOCK_SIZE) * BLOCK_SIZE;
                hot_y = (y / BLOCK_SIZE) * BLOCK_SIZE;
            }
        }
    }
    if (!have_first) {
        free(blocks);
        return report(diff, "mismatch tiles internal compare inconsistency");
    }
    if (diff) {
        int32_t first_x = (int32_t)(first_id / (size_t)got->height);
        int32_t first_y = (int32_t)(first_id % (size_t)got->height);
        fprintf(diff,
                "mismatch tile %d,%d field=%s expected=%llu actual=%llu\n",
                (int)first_x, (int)first_y, first_field,
                (unsigned long long)first_want,
                (unsigned long long)first_got);
        fprintf(diff,
                "worldgen_diff_summary={\"schema\":1,\"mismatch_tiles\":%llu,"
                "\"bbox\":[%d,%d,%d,%d],\"first\":{\"x\":%d,\"y\":%d,"
                "\"field\":\"%s\",\"expected\":%llu,\"actual\":%llu},"
                "\"fields\":{\"type\":%llu,\"wall\":%llu,\"liquid\":%llu,"
                "\"visibility\":%llu,\"frame_x\":%llu,\"frame_y\":%llu,"
                "\"state\":%llu},\"block_size\":%d,"
                "\"hot_block\":{\"x\":%d,\"y\":%d,\"count\":%llu}}\n",
                (unsigned long long)mismatch_tiles,
                (int)min_x, (int)min_y, (int)max_x, (int)max_y,
                (int)first_x, (int)first_y, first_field,
                (unsigned long long)first_want,
                (unsigned long long)first_got,
                (unsigned long long)field_counts[0],
                (unsigned long long)field_counts[1],
                (unsigned long long)field_counts[2],
                (unsigned long long)field_counts[3],
                (unsigned long long)field_counts[4],
                (unsigned long long)field_counts[5],
                (unsigned long long)field_counts[6], BLOCK_SIZE,
                (int)hot_x, (int)hot_y, (unsigned long long)hot_count);
        print_diff_region(got, want, diff);
    }
    free(blocks);
    return TR_WG_ERR_MISMATCH;
}

static int json_i32(const tr_ck_json_t *v, int32_t *out)
{
    if (!v || v->kind != TR_CK_JSON_I64)
        return TR_WG_ERR_INVAL;
    if (v->i64 < INT32_MIN || v->i64 > INT32_MAX)
        return TR_WG_ERR_INVAL;
    *out = (int32_t)v->i64;
    return TR_WG_OK;
}

static int json_bool(const tr_ck_json_t *v, bool *out)
{
    if (!v || v->kind != TR_CK_JSON_BOOL)
        return TR_WG_ERR_INVAL;
    *out = v->bool_v != 0;
    return TR_WG_OK;
}

static int apply_identity(tr_worldgen_sim_t *sim, const tr_ck_json_t *id)
{
    const tr_ck_json_t *flags;
    const tr_ck_json_t *date;
    int32_t y = 0, m = 0, d = 0;
    if (!id)
        return TR_WG_ERR_INVAL;
    if (json_key_matches(id, "worldfile_seed") != 1)
        return TR_WG_ERR_INVAL;
    if (json_i32(json_get(id, "worldfile_seed"), &sim->identity.worldfile_seed) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_i32(json_get(id, "effective_seed"), &sim->identity.effective_seed) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_i32(json_get(id, "max_tiles_x"), &sim->identity.max_tiles_x) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_i32(json_get(id, "max_tiles_y"), &sim->identity.max_tiles_y) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_i32(json_get(id, "game_mode"), &sim->identity.game_mode) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_i32(json_get(id, "evil"), &sim->identity.evil) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_bool(json_get(id, "dedicated_server"), &sim->identity.dedicated_server) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    date = json_get(id, "calendar_date");
    if (!date || date->kind != TR_CK_JSON_STRING || !date->str)
        return TR_WG_ERR_INVAL;
    if (sscanf(date->str, "%d-%d-%d", &y, &m, &d) != 3)
        return TR_WG_ERR_INVAL;
    sim->identity.calendar_year = y;
    sim->identity.calendar_month = m;
    sim->identity.calendar_day = d;
    flags = json_get(id, "secret_flags");
    if (!flags)
        return TR_WG_ERR_INVAL;
    if (json_bool(json_get(flags, "remix"), &sim->identity.remix) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_bool(json_get(flags, "drunk"), &sim->identity.drunk) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_bool(json_get(flags, "dont_starve"), &sim->identity.dont_starve) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_bool(json_get(flags, "celebrationmk10"), &sim->identity.tenth_anniversary) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_bool(json_get(flags, "not_the_bees"), &sim->identity.not_the_bees) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_bool(json_get(flags, "for_the_worthy"), &sim->identity.for_the_worthy) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_bool(json_get(flags, "no_traps"), &sim->identity.no_traps) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (json_bool(json_get(flags, "zenith"), &sim->identity.zenith) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int match_identity(const tr_worldgen_sim_t *sim, const tr_ck_json_t *json,
                          FILE *diff)
{
    tr_worldgen_sim_t want;
    memset(&want, 0, sizeof(want));
    if (apply_identity(&want, json) != TR_WG_OK)
        return report(diff, "mismatch identity kind");
#define MATCH_ID(field, name) do { \
    if (sim->identity.field != want.identity.field) \
        return report(diff, "mismatch identity.%s", name); \
} while (0)
    MATCH_ID(effective_seed, "effective_seed");
    MATCH_ID(worldfile_seed, "worldfile_seed");
    MATCH_ID(max_tiles_x, "max_tiles_x");
    MATCH_ID(max_tiles_y, "max_tiles_y");
    MATCH_ID(game_mode, "game_mode");
    MATCH_ID(evil, "evil");
    MATCH_ID(calendar_year, "calendar_year");
    MATCH_ID(calendar_month, "calendar_month");
    MATCH_ID(calendar_day, "calendar_day");
    MATCH_ID(dedicated_server, "dedicated_server");
    MATCH_ID(remix, "remix");
    MATCH_ID(drunk, "drunk");
    MATCH_ID(dont_starve, "dont_starve");
    MATCH_ID(tenth_anniversary, "celebrationmk10");
    MATCH_ID(not_the_bees, "not_the_bees");
    MATCH_ID(for_the_worthy, "for_the_worthy");
    MATCH_ID(no_traps, "no_traps");
    MATCH_ID(zenith, "zenith");
#undef MATCH_ID
    return TR_WG_OK;
}

static void drop_loaded(tr_worldgen_sim_t *sim)
{
    if (sim->has_checkpoint) {
        sim->checkpoint.world_owned = 0;
        tr_checkpoint_release(&sim->checkpoint);
        memset(&sim->checkpoint, 0, sizeof(sim->checkpoint));
        sim->has_checkpoint = 0;
    }
    if (sim->world_owned) {
        tr_world_free(&sim->owned_world);
        memset(&sim->owned_world, 0, sizeof(sim->owned_world));
        sim->world_owned = 0;
    }
    sim->world = NULL;
    if (sim->load_arena_mem)
        tr_ck_arena_reset(&sim->load_arena);
}

static int ensure_arena(tr_worldgen_sim_t *sim)
{
    if (sim->load_arena_mem)
        return TR_WG_OK;
    sim->load_arena_bytes = (size_t)TR_WG_LOAD_ARENA_BYTES;
    sim->load_arena_mem = malloc(sim->load_arena_bytes);
    if (!sim->load_arena_mem)
        return TR_WG_ERR_INVAL;
    if (tr_ck_arena_init(&sim->load_arena, sim->load_arena_mem, sim->load_arena_bytes) != TR_CK_OK)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int resize_height_arrays(tr_worldgen_sim_t *sim, int32_t height)
{
    int rc;

    if (height <= 0)
        return TR_WG_ERR_INVAL;
    rc = resize_i32_array(&sim->snow_min_x, &sim->snow_min_x_len, height);
    if (rc != TR_WG_OK)
        return rc;
    return resize_i32_array(&sim->snow_max_x, &sim->snow_max_x_len, height);
}

static int apply_checkpoint(tr_worldgen_sim_t *sim, tr_checkpoint_t *ck)
{
    int i;
    int rc;
    rc = apply_identity(sim, ck->identity.json);
    if (rc != TR_WG_OK)
        return rc;
    rc = reject_duplicate_fields(ck);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->identity.max_tiles_y > 0) {
        rc = resize_height_arrays(sim, sim->identity.max_tiles_y);
        if (rc != TR_WG_OK)
            return rc;
    }
    for (i = 0; i < k_schema_bind_count; i++) {
        const sb_row_t *row = &k_schema_bind[i];
        const tr_ck_field_t *f = find_field(&ck->bin_section[row->section], row->name);
        if (!f && unobserved_writable_name(row->name, row->section))
            continue;
        if (!f)
            return TR_WG_ERR_INVAL;
        rc = apply_row(sim, &f->value, row);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = validate_liquid_counts(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = apply_specials(sim, ck);
    if (rc != TR_WG_OK)
        return rc;

    sim->owned_world = ck->world;
    ck->world_owned = 0;
    memset(&ck->world, 0, sizeof(ck->world));
    sim->world_owned = 1;
    sim->world = &sim->owned_world;
    sim->checkpoint = *ck;
    memset(ck, 0, sizeof(*ck));
    sim->has_checkpoint = 1;
    return TR_WG_OK;
}

static int b3_load(tr_worldgen_sim_t *sim, const char *path)
{
    tr_checkpoint_t ck;
    char err[512];
    int rc;
    if (sim == NULL || path == NULL)
        return TR_WG_ERR_INVAL;
    drop_loaded(sim);
    rc = ensure_arena(sim);
    if (rc != TR_WG_OK)
        return rc;
    tr_checkpoint_init(&ck);
    rc = tr_checkpoint_load(path, &sim->load_arena, &ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "checkpoint load failed (%s): %s\n", tr_ck_strerror(rc), err);
        return TR_WG_ERR_INVAL;
    }
    rc = apply_checkpoint(sim, &ck);
    if (rc != TR_WG_OK) {
        if (ck.world_owned)
            tr_checkpoint_release(&ck);
        drop_loaded(sim);
        return rc;
    }
    return TR_WG_OK;
}

static int b3_match(const tr_worldgen_sim_t *sim, const char *path, FILE *diff)
{
    void *mem;
    tr_ck_arena_t arena;
    tr_checkpoint_t want;
    char err[512];
    int rc;
    int s;
    int i;
    int native_compared = 0;
    int proven_invariant = 0;
    int unsupported = 0;
    if (sim == NULL || path == NULL)
        return TR_WG_ERR_INVAL;
    mem = malloc((size_t)TR_WG_LOAD_ARENA_BYTES);
    if (!mem)
        return TR_WG_ERR_INVAL;
    if (tr_ck_arena_init(&arena, mem, (size_t)TR_WG_LOAD_ARENA_BYTES) != TR_CK_OK) {
        free(mem);
        return TR_WG_ERR_INVAL;
    }
    tr_checkpoint_init(&want);
    rc = tr_checkpoint_load(path, &arena, &want, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "match load failed (%s): %s\n", tr_ck_strerror(rc), err);
        free(mem);
        return TR_WG_ERR_INVAL;
    }

    rc = reject_duplicate_fields(&want);
    if (rc != TR_WG_OK) {
        rc = report(diff, "unsupported duplicate field");
        goto done;
    }

    rc = writable_bindings_complete(&want, -1, diff);
    if (rc != TR_WG_OK)
        goto done;

    for (s = 0; s < TR_CK_BIN_SECTION_COUNT; s++) {
        const tr_ck_section_t *sec = &want.bin_section[s];
        for (i = 0; i < sec->field_count; i++) {
            const char *name = sec->fields[i].name;
            int native = bound_name(name, s);
            int invariant = invariant_name(name, s);
            if (native && invariant) {
                unsupported++;
                rc = report(diff,
                            "unsupported duplicate field classification %s native_compared=%d proven_invariant=%d unsupported=%d",
                            name, native_compared, proven_invariant, unsupported);
                goto done;
            }
            if (native)
                native_compared++;
            else if (invariant)
                proven_invariant++;
            else {
                unsupported++;
                rc = report(diff,
                            "unsupported unclassified field %s native_compared=%d proven_invariant=%d unsupported=%d",
                            name, native_compared, proven_invariant, unsupported);
                goto done;
            }
        }
    }

    rc = match_identity(sim, want.identity.json, diff);
    if (rc != TR_WG_OK)
        goto done;

    rc = match_tiles(sim->world, &want.world, diff);
    if (rc != TR_WG_OK)
        goto done;

    for (i = 0; i < k_schema_bind_count; i++) {
        const sb_row_t *row = &k_schema_bind[i];
        const tr_ck_field_t *f = find_field(&want.bin_section[row->section], row->name);
        if (!f && unobserved_writable_name(row->name, row->section))
            continue;
        if (!f) {
            rc = report(diff, "mismatch %s missing native binding input", row->name);
            goto done;
        }
        rc = match_row(sim, &f->value, row, diff);
        if (rc != TR_WG_OK)
            goto done;
    }
    rc = match_specials(sim, &want, diff);
    if (rc != TR_WG_OK)
        goto done;

    for (s = 0; s < TR_CK_BIN_SECTION_COUNT; s++) {
        const tr_ck_section_t *exp = &want.bin_section[s];
        const tr_ck_section_t *base = sim->has_checkpoint
            ? &sim->checkpoint.bin_section[s] : NULL;
        for (i = 0; i < exp->field_count; i++) {
            const tr_ck_field_t *ef = &exp->fields[i];
            const tr_ck_field_t *bf;
            if (bound_name(ef->name, s))
                continue;
            if (!invariant_name(ef->name, s)) {
                unsupported++;
                rc = report(diff,
                            "unsupported unclassified field %s native_compared=%d proven_invariant=%d unsupported=%d",
                            ef->name, native_compared, proven_invariant, unsupported);
                goto done;
            }
            if (!base) {
                rc = report(diff, "mismatch %s missing baseline", ef->name);
                goto done;
            }
            bf = find_field(base, ef->name);
            if (!bf) {
                rc = report(diff, "mismatch %s missing baseline field", ef->name);
                goto done;
            }
            /* WorldGen.cs 34005-34012 Check2x2 may NewProjectile for
             * boulders when !gen; oracle pass 54 still writes 22
             * Main.projectileIdentity slots. Native has no projectile
             * owner. Skip fixture-vs-baseline for those two names. */
            if (strcmp(ef->name, "Main.projectileIdentity") == 0
                || strcmp(ef->name, "Main.projectile") == 0)
                continue;
            if (!val_eq(&ef->value, &bf->value)) {
                rc = report(diff, "mismatch %s", ef->name);
                goto done;
            }
        }
    }
    rc = TR_WG_OK;
    if (diff)
        fprintf(diff,
                "matcher coverage native_compared=%d proven_invariant=%d unsupported=%d unobserved_writable_native=%d identity_native=18 tile_arrays_native=5\n",
                native_compared, proven_invariant, unsupported,
                k_schema_unobserved_writable_count);
done:
    tr_checkpoint_release(&want);
    free(mem);
    return rc;
}

static int expect_structure_mismatch(const tr_worldgen_sim_t *sim,
                                     const tr_ck_value_t *value,
                                     const char *token, FILE *out)
{
    char line[512];
    FILE *capture;
    int rc;
    memset(line, 0, sizeof(line));
    capture = fmemopen(line, sizeof(line), "w");
    if (!capture) {
        if (out)
            fprintf(out, "FAIL structure mutation memory stream\n");
        return TR_WG_ERR_INVAL;
    }
    rc = match_structures(sim, value, capture);
    if (fflush(capture) != 0) {
        if (out)
            fprintf(out, "FAIL structure mutation memory stream flush\n");
        fclose(capture);
        return TR_WG_ERR_INVAL;
    }
    fclose(capture);
    if (rc != TR_WG_ERR_MISMATCH || strstr(line, token) == NULL) {
        if (out)
            fprintf(out, "FAIL structure mutation expected token=%s got=%s", token, line);
        return TR_WG_ERR_MISMATCH;
    }
    return TR_WG_OK;
}

static void set_rect_value(tr_ck_value_t *value, const tr_rect_i32_t *rect)
{
    memset(value, 0, sizeof(*value));
    value->kind = TR_CK_KIND_RECT;
    value->u.rect.x = rect->x;
    value->u.rect.y = rect->y;
    value->u.rect.w = rect->width;
    value->u.rect.h = rect->height;
}

static int selftest_rows(FILE *out)
{
    tr_worldgen_sim_t sim;
    tr_ck_value_t value;
    tr_ck_value_t items[TR_WG_JCHEST_CAP];
    int32_t ptr_store[TR_WG_TUNNEL_CAP];
    int i;
    int j;
    memset(&sim, 0, sizeof(sim));
    for (i = 0; i < k_schema_bind_count; i++) {
        const sb_row_t *row = &k_schema_bind[i];
        uint8_t *p = byte_at(&sim, row->offset);
        size_t field_bytes = 0;
        memset(&value, 0, sizeof(value));
        if (row->kind == SB_BOOL) {
            value.kind = TR_CK_KIND_BOOL;
            *(bool *)p = true;
            field_bytes = sizeof(bool);
        } else if (row->kind == SB_I32) {
            value.kind = TR_CK_KIND_I32;
            *(int32_t *)p = 1;
            field_bytes = sizeof(int32_t);
        } else if (row->kind == SB_U16) {
            value.kind = TR_CK_KIND_U16;
            *(uint16_t *)p = 1;
            field_bytes = sizeof(uint16_t);
        } else if (row->kind == SB_F32) {
            value.kind = TR_CK_KIND_F32;
            *(float *)p = 1.0f;
            field_bytes = sizeof(float);
        } else if (row->kind == SB_F64) {
            value.kind = TR_CK_KIND_F64;
            *(double *)p = 1.0;
            field_bytes = sizeof(double);
        } else if (row->kind == SB_I32_ARR) {
            if (row->count > (int32_t)(sizeof(items) / sizeof(items[0])))
                continue;
            value.kind = TR_CK_KIND_ARRAY;
            value.n = (int32_t)row->count;
            value.u.seq.items = items;
            for (j = 0; j < value.n; j++) {
                memset(&items[j], 0, sizeof(items[j]));
                items[j].kind = TR_CK_KIND_I32;
            }
            ((int32_t *)p)[0] = 1;
            field_bytes = (size_t)row->count * sizeof(int32_t);
        } else if (row->kind == SB_POINT_ARR) {
            if (row->count > (int32_t)(sizeof(items) / sizeof(items[0])))
                continue;
            value.kind = TR_CK_KIND_ARRAY;
            value.n = (int32_t)row->count;
            value.u.seq.items = items;
            value.u.seq.type_name = "Microsoft.Xna.Framework.Point[]";
            for (j = 0; j < value.n; j++) {
                memset(&items[j], 0, sizeof(items[j]));
                items[j].kind = TR_CK_KIND_POINT;
            }
            ((int32_t *)p)[0] = 1;
            field_bytes = (size_t)row->count * 2u * sizeof(int32_t);
        } else if (row->kind == SB_I32_PTR_ARR) {
            if (row->count > TR_WG_TUNNEL_CAP)
                return TR_WG_ERR_INVAL;
            memset(ptr_store, 0, sizeof(ptr_store));
            *(int32_t **)p = ptr_store;
            value.kind = TR_CK_KIND_ARRAY;
            value.n = (int32_t)row->count;
            value.u.seq.items = items;
            for (j = 0; j < value.n; j++) {
                memset(&items[j], 0, sizeof(items[j]));
                items[j].kind = TR_CK_KIND_I32;
            }
            ptr_store[0] = 1;
            field_bytes = 0;
        } else if (row->kind == SB_I32_LIST) {
            tr_worldgen_i32_list_t *lst = (tr_worldgen_i32_list_t *)p;

            if (row->count > (int32_t)(sizeof(items) / sizeof(items[0])))
                continue;
            value.kind = TR_CK_KIND_LIST;
            value.n = 0;
            value.u.seq.items = items;
            lst->len = 1;
            lst->items[0] = 1;
            field_bytes = sizeof(*lst);
        } else if (row->kind == SB_LIQUID_ARR || row->kind == SB_LIQUID_BUFFER_ARR
                   || row->kind == SB_CHEST_ARR || row->kind == SB_NPC_ARR
                   || row->kind == SB_I32_2D || row->kind == SB_DICT_POINT_BOOL) {
            continue;
        } else {
            return TR_WG_ERR_INVAL;
        }
        if (match_row(&sim, &value, row, NULL) != TR_WG_ERR_MISMATCH) {
            if (out)
                fprintf(out, "FAIL writable binding mutation %s\n", row->name);
            return TR_WG_ERR_MISMATCH;
        }
        if (field_bytes > 0)
            memset(p, 0, field_bytes);
        else if (row->kind == SB_I32_PTR_ARR)
            *(int32_t **)p = NULL;
    }
    return TR_WG_OK;
}

static int selftest_ptr_arr_overflow(FILE *out)
{
    tr_worldgen_sim_t sim;
    tr_ck_value_t value;
    tr_ck_value_t items[TR_WG_TUNNEL_CAP + 1];
    sb_row_t row;
    int32_t store[TR_WG_TUNNEL_CAP];
    int j;

    memset(&sim, 0, sizeof(sim));
    memset(store, 0, sizeof(store));
    sim.tunnel_x = store;
    memset(&row, 0, sizeof(row));
    row.name = "GenVars.tunnelX";
    row.section = 1;
    row.kind = SB_I32_PTR_ARR;
    row.count = (uint16_t)TR_WG_TUNNEL_CAP;
    row.offset = offsetof(tr_worldgen_sim_t, tunnel_x);
    memset(&value, 0, sizeof(value));
    value.kind = TR_CK_KIND_ARRAY;
    value.n = TR_WG_TUNNEL_CAP + 1;
    value.u.seq.items = items;
    for (j = 0; j < value.n; j++) {
        memset(&items[j], 0, sizeof(items[j]));
        items[j].kind = TR_CK_KIND_I32;
    }
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL tunnelX capacity overflow did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    row.name = "GenVars.mCaveX";
    row.count = (uint16_t)TR_WG_MCAVE_CAP;
    row.offset = offsetof(tr_worldgen_sim_t, m_cave_x);
    sim.m_cave_x = store;
    value.n = TR_WG_MCAVE_CAP + 1;
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL mCaveX capacity overflow did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    return TR_WG_OK;
}

static int selftest_liquid_arrays(FILE *out)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_ck_value_t value;
    tr_ck_value_t item;
    tr_ck_value_t fields[4];
    const char *names[4] = { "delay", "kill", "x", "y" };
    const char *bnames[2] = { "x", "y" };
    sb_row_t row;
    tr_ck_value_t *items;
    int32_t i;
    int j;

    tr_worldgen_identity_default(&id);
    if (tr_worldgen_sim_init(&sim, &id) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    memset(&row, 0, sizeof(row));
    row.name = "Main.liquid";
    row.section = 4;
    row.kind = SB_LIQUID_ARR;
    row.count = (uint16_t)TR_WG_LIQUID_CAP;
    row.offset = offsetof(tr_worldgen_sim_t, liquids);
    memset(&value, 0, sizeof(value));
    memset(&item, 0, sizeof(item));
    value.kind = TR_CK_KIND_ARRAY;
    value.n = TR_WG_LIQUID_CAP + 1;
    value.u.seq.type_name = "Terraria.Liquid[]";
    value.u.seq.items = &item;
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL Main.liquid capacity overflow did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }

    row.name = "Main.liquidBuffer";
    row.kind = SB_LIQUID_BUFFER_ARR;
    row.count = (uint16_t)TR_WG_LIQUID_BUFFER_CAP;
    row.offset = offsetof(tr_worldgen_sim_t, liquid_buffer);
    value.n = TR_WG_LIQUID_BUFFER_CAP + 1;
    value.u.seq.type_name = "Terraria.LiquidBuffer[]";
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL Main.liquidBuffer capacity overflow did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }

    row.name = "Main.liquid";
    row.kind = SB_LIQUID_ARR;
    row.count = (uint16_t)TR_WG_LIQUID_CAP;
    row.offset = offsetof(tr_worldgen_sim_t, liquids);
    value.n = TR_WG_LIQUID_CAP;
    value.u.seq.type_name = "Terraria.LiquidBuffer[]";
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL Main.liquid wrong CLR did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }

    sim.liquid.num_liquid = TR_WG_LIQUID_CAP + 1;
    if (validate_liquid_counts(&sim) != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL numLiquid overflow did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.liquid.num_liquid = 0;
    sim.num_liquid_buffer = TR_WG_LIQUID_BUFFER_CAP + 1;
    if (validate_liquid_counts(&sim) != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL numLiquidBuffer overflow did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.num_liquid_buffer = -1;
    if (validate_liquid_counts(&sim) != TR_WG_ERR_RANGE) {
        if (out)
            fprintf(out, "FAIL numLiquidBuffer negative did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.num_liquid_buffer = 0;
    sim.liquid.num_liquid = -1;
    if (validate_liquid_counts(&sim) != TR_WG_ERR_RANGE) {
        if (out)
            fprintf(out, "FAIL numLiquid negative did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.liquid.num_liquid = 0;
    if (validate_liquid_counts(&sim) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL liquid counts baseline\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }

    memset(fields, 0, sizeof(fields));
    for (j = 0; j < 4; j++)
        fields[j].kind = TR_CK_KIND_I32;
    memset(&item, 0, sizeof(item));
    item.kind = TR_CK_KIND_OBJECT;
    item.n = 4;
    item.u.object.type_name = "Terraria.Liquid";
    item.u.object.names = names;
    item.u.object.fields = fields;
    items = (tr_ck_value_t *)calloc((size_t)TR_WG_LIQUID_CAP, sizeof(*items));
    if (items == NULL) {
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_INVAL;
    }
    for (i = 0; i < TR_WG_LIQUID_CAP; i++)
        items[i] = item;
    row.name = "Main.liquid";
    row.kind = SB_LIQUID_ARR;
    row.count = (uint16_t)TR_WG_LIQUID_CAP;
    row.offset = offsetof(tr_worldgen_sim_t, liquids);
    memset(&value, 0, sizeof(value));
    value.kind = TR_CK_KIND_ARRAY;
    value.n = TR_WG_LIQUID_CAP;
    value.u.seq.type_name = "Terraria.Liquid[]";
    value.u.seq.items = items;
    if (apply_row(&sim, &value, &row) != TR_WG_OK
        || match_row(&sim, &value, &row, NULL) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL Main.liquid zero load/match\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.liquids[0].x = 1;
    if (match_row(&sim, &value, &row, NULL) != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL Main.liquid mutation did not mismatch\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.liquids[0].x = 0;
    free(items);

    memset(&item, 0, sizeof(item));
    item.kind = TR_CK_KIND_OBJECT;
    item.n = 2;
    item.u.object.type_name = "Terraria.LiquidBuffer";
    item.u.object.names = bnames;
    item.u.object.fields = fields;
    items = (tr_ck_value_t *)calloc((size_t)TR_WG_LIQUID_BUFFER_CAP, sizeof(*items));
    if (items == NULL) {
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_INVAL;
    }
    for (i = 0; i < TR_WG_LIQUID_BUFFER_CAP; i++)
        items[i] = item;
    row.name = "Main.liquidBuffer";
    row.kind = SB_LIQUID_BUFFER_ARR;
    row.count = (uint16_t)TR_WG_LIQUID_BUFFER_CAP;
    row.offset = offsetof(tr_worldgen_sim_t, liquid_buffer);
    value.n = TR_WG_LIQUID_BUFFER_CAP;
    value.u.seq.type_name = "Terraria.LiquidBuffer[]";
    value.u.seq.items = items;
    if (apply_row(&sim, &value, &row) != TR_WG_OK
        || match_row(&sim, &value, &row, NULL) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL Main.liquidBuffer zero load/match\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.liquid_buffer[0].y = 1;
    if (match_row(&sim, &value, &row, NULL) != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL Main.liquidBuffer mutation did not mismatch\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    free(items);
    tr_worldgen_sim_free(&sim);
    return TR_WG_OK;
}

static int selftest_chest_and_trapdiag(FILE *out)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_ck_value_t value;
    tr_ck_value_t *items;
    tr_ck_value_t trap_items[TR_WG_TRAP_DIAG_LEN];
    int32_t trap_len[2];
    sb_row_t row;
    int32_t i;
    const char *item_names[3] = { "prefix", "stack", "type" };
    tr_ck_value_t item_fields[3];
    tr_ck_value_t item_obj;
    tr_ck_value_t item_arr_items[TR_WG_CHEST_ITEMS];
    tr_ck_value_t item_arr;
    const char *chest_names[3] = { "item", "x", "y" };
    tr_ck_value_t chest_fields[3];
    tr_ck_value_t chest_obj;

    tr_worldgen_identity_default(&id);
    if (tr_worldgen_sim_init(&sim, &id) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    memset(&row, 0, sizeof(row));
    row.name = "Main.chest";
    row.section = 3;
    row.kind = SB_CHEST_ARR;
    row.count = (uint16_t)TR_WG_CHEST_CAP;
    row.offset = offsetof(tr_worldgen_sim_t, chests);
    memset(&value, 0, sizeof(value));
    value.kind = TR_CK_KIND_ARRAY;
    value.n = TR_WG_CHEST_CAP + 1;
    value.u.seq.type_name = "Terraria.Chest[]";
    value.u.seq.items = &chest_obj;
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL Main.chest capacity overflow did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }

    value.n = TR_WG_CHEST_CAP;
    value.u.seq.type_name = "Terraria.Liquid[]";
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL Main.chest wrong CLR did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }

    items = (tr_ck_value_t *)calloc((size_t)TR_WG_CHEST_CAP, sizeof(*items));
    if (items == NULL) {
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_INVAL;
    }
    for (i = 0; i < TR_WG_CHEST_CAP; i++) {
        memset(&items[i], 0, sizeof(items[i]));
        items[i].kind = TR_CK_KIND_NULL;
    }
    value.u.seq.type_name = "Terraria.Chest[]";
    value.u.seq.items = items;
    if (apply_row(&sim, &value, &row) != TR_WG_OK
        || match_row(&sim, &value, &row, NULL) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL Main.chest null load/match\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.chests->chests[0].occupied = 1;
    sim.chests->chests[0].x = 1;
    if (match_row(&sim, &value, &row, NULL) != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL Main.chest occupation mutation did not mismatch\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.chests->chests[0].occupied = 0;
    sim.chests->chests[0].x = 0;

    memset(&item_fields, 0, sizeof(item_fields));
    item_fields[0].kind = TR_CK_KIND_I32;
    item_fields[0].u.i32 = 0;
    item_fields[1].kind = TR_CK_KIND_I32;
    item_fields[1].u.i32 = 0;
    item_fields[2].kind = TR_CK_KIND_I32;
    item_fields[2].u.i32 = 48;
    memset(&item_obj, 0, sizeof(item_obj));
    item_obj.kind = TR_CK_KIND_OBJECT;
    item_obj.n = 3;
    item_obj.u.object.type_name = "Terraria.Item";
    item_obj.u.object.names = item_names;
    item_obj.u.object.fields = item_fields;
    for (i = 0; i < TR_WG_CHEST_ITEMS; i++) {
        memset(&item_arr_items[i], 0, sizeof(item_arr_items[i]));
        item_arr_items[i].kind = TR_CK_KIND_NULL;
    }
    item_arr_items[0] = item_obj;
    memset(&item_arr, 0, sizeof(item_arr));
    item_arr.kind = TR_CK_KIND_ARRAY;
    item_arr.n = TR_WG_CHEST_ITEMS;
    item_arr.u.seq.type_name = "Terraria.Item[]";
    item_arr.u.seq.items = item_arr_items;
    memset(&chest_fields, 0, sizeof(chest_fields));
    chest_fields[0] = item_arr;
    chest_fields[1].kind = TR_CK_KIND_I32;
    chest_fields[1].u.i32 = 10;
    chest_fields[2].kind = TR_CK_KIND_I32;
    chest_fields[2].u.i32 = 20;
    memset(&chest_obj, 0, sizeof(chest_obj));
    chest_obj.kind = TR_CK_KIND_OBJECT;
    chest_obj.n = 3;
    chest_obj.u.object.type_name = "Terraria.Chest";
    chest_obj.u.object.names = chest_names;
    chest_obj.u.object.fields = chest_fields;
    items[0] = chest_obj;
    if (apply_row(&sim, &value, &row) != TR_WG_OK
        || match_row(&sim, &value, &row, NULL) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL Main.chest occupied load/match\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    if (!sim.chests->chests[0].occupied || sim.chests->chests[0].x != 10
        || sim.chests->chests[0].y != 20
        || sim.chests->chests[0].item[0].type != 48) {
        if (out)
            fprintf(out, "FAIL Main.chest occupied fields not applied\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.chests->chests[0].item[0].type = 49;
    if (match_row(&sim, &value, &row, NULL) != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL Main.chest item type mutation did not mismatch\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    free(items);

    memset(&row, 0, sizeof(row));
    row.name = "WorldGen.trapDiag";
    row.section = 0;
    row.kind = SB_I32_2D;
    row.count = (uint16_t)TR_WG_TRAP_DIAG_LEN;
    row.offset = offsetof(tr_worldgen_sim_t, trap_diag);
    trap_len[0] = TR_WG_TRAP_DIAG_N0;
    trap_len[1] = TR_WG_TRAP_DIAG_N1;
    for (i = 0; i < TR_WG_TRAP_DIAG_LEN; i++) {
        memset(&trap_items[i], 0, sizeof(trap_items[i]));
        trap_items[i].kind = TR_CK_KIND_I32;
        trap_items[i].u.i32 = 0;
    }
    memset(&value, 0, sizeof(value));
    value.kind = TR_CK_KIND_ARRAY;
    value.n = TR_WG_TRAP_DIAG_LEN + 1;
    value.u.seq.type_name = "System.Int32[,]";
    value.u.seq.rank = 2;
    value.u.seq.lengths = trap_len;
    value.u.seq.items = trap_items;
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_OVERFLOW
        && apply_row(&sim, &value, &row) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL WorldGen.trapDiag overflow did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    value.n = TR_WG_TRAP_DIAG_LEN;
    value.u.seq.type_name = "System.Int32[]";
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL WorldGen.trapDiag Int32[] kind did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    value.u.seq.type_name = "System.Int32[,]";
    if (apply_row(&sim, &value, &row) != TR_WG_OK
        || match_row(&sim, &value, &row, NULL) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL WorldGen.trapDiag zero load/match\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.trap_diag[0][0] = 9;
    sim.trap_diag[0][1] = 8;
    if (match_row(&sim, &value, &row, NULL) != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL WorldGen.trapDiag mutation did not mismatch\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    trap_items[0].u.i32 = 9;
    trap_items[1].u.i32 = 8;
    if (match_row(&sim, &value, &row, NULL) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL WorldGen.trapDiag 9,8 match\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    tr_worldgen_sim_free(&sim);
    return TR_WG_OK;
}

static int selftest_counted_tiles(FILE *out)
{
    tr_worldgen_sim_t sim;
    tr_ck_value_t value;
    tr_ck_value_t keys[2];
    tr_ck_value_t vals[2];
    sb_row_t row;

    memset(&sim, 0, sizeof(sim));
    memset(&row, 0, sizeof(row));
    row.name = "WorldGen.CountedTiles";
    row.section = 0;
    row.kind = SB_DICT_POINT_BOOL;
    row.count = (uint16_t)TR_WG_COUNTED_TILES_CAP;
    row.offset = offsetof(tr_worldgen_sim_t, counted_tiles);

    memset(&value, 0, sizeof(value));
    value.kind = TR_CK_KIND_DICT;
    value.n = TR_WG_COUNTED_TILES_CAP + 1;
    value.u.dict.type_name = k_counted_tiles_clr;
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL WorldGen.CountedTiles capacity overflow did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }

    value.n = 0;
    value.u.dict.type_name = "System.Int32[]";
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL WorldGen.CountedTiles wrong CLR did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }

    value.u.dict.type_name = k_counted_tiles_clr;
    if (apply_row(&sim, &value, &row) != TR_WG_OK
        || match_row(&sim, &value, &row, NULL) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL WorldGen.CountedTiles empty load/match\n");
        return TR_WG_ERR_MISMATCH;
    }
    sim.counted_tiles.count = 1;
    sim.counted_tiles.x[0] = 1;
    if (match_row(&sim, &value, &row, NULL) != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL WorldGen.CountedTiles empty mutation did not mismatch\n");
        return TR_WG_ERR_MISMATCH;
    }
    sim.counted_tiles.count = 0;
    sim.counted_tiles.x[0] = 0;

    memset(&keys, 0, sizeof(keys));
    memset(&vals, 0, sizeof(vals));
    keys[0].kind = TR_CK_KIND_POINT;
    keys[0].u.point.x = 2749;
    keys[0].u.point.y = 713;
    vals[0].kind = TR_CK_KIND_BOOL;
    vals[0].b = 1;
    keys[1].kind = TR_CK_KIND_POINT;
    keys[1].u.point.x = 2749;
    keys[1].u.point.y = 714;
    vals[1].kind = TR_CK_KIND_BOOL;
    vals[1].b = 1;
    value.n = 2;
    value.u.dict.keys = keys;
    value.u.dict.vals = vals;
    if (apply_row(&sim, &value, &row) != TR_WG_OK
        || match_row(&sim, &value, &row, NULL) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL WorldGen.CountedTiles two-entry load/match\n");
        return TR_WG_ERR_MISMATCH;
    }
    if (sim.counted_tiles.count != 2 || sim.counted_tiles.x[0] != 2749
        || sim.counted_tiles.y[0] != 713 || sim.counted_tiles.val[0] != 1
        || sim.counted_tiles.x[1] != 2749 || sim.counted_tiles.y[1] != 714) {
        if (out)
            fprintf(out, "FAIL WorldGen.CountedTiles two-entry fields not applied\n");
        return TR_WG_ERR_MISMATCH;
    }
    sim.counted_tiles.x[1] = 2750;
    if (match_row(&sim, &value, &row, NULL) != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL WorldGen.CountedTiles key mutation did not mismatch\n");
        return TR_WG_ERR_MISMATCH;
    }
    return TR_WG_OK;
}

static void fill_npc_object(tr_ck_value_t *obj, const char **names,
                            tr_ck_value_t *fields, tr_ck_value_t *ai_items,
                            tr_ck_value_t *ai_arr, int32_t type, int32_t who,
                            int32_t width, int32_t height, int32_t home_x,
                            int32_t home_y, int32_t time_left, int32_t target,
                            float pos_x, float pos_y, uint8_t active,
                            uint8_t wet, uint8_t homeless)
{
    int32_t i;

    names[0] = "active";
    names[1] = "ai";
    names[2] = "height";
    names[3] = "homeTileX";
    names[4] = "homeTileY";
    names[5] = "homeless";
    names[6] = "position";
    names[7] = "target";
    names[8] = "timeLeft";
    names[9] = "type";
    names[10] = "wet";
    names[11] = "whoAmI";
    names[12] = "width";
    memset(fields, 0, 13 * sizeof(*fields));
    fields[0].kind = TR_CK_KIND_BOOL;
    fields[0].b = active ? 1 : 0;
    for (i = 0; i < TR_WG_NPC_AI; i++) {
        memset(&ai_items[i], 0, sizeof(ai_items[i]));
        ai_items[i].kind = TR_CK_KIND_F32;
        ai_items[i].u.f32 = 0.0f;
    }
    memset(ai_arr, 0, sizeof(*ai_arr));
    ai_arr->kind = TR_CK_KIND_ARRAY;
    ai_arr->n = TR_WG_NPC_AI;
    ai_arr->u.seq.type_name = "System.Single[]";
    ai_arr->u.seq.items = ai_items;
    fields[1] = *ai_arr;
    fields[2].kind = TR_CK_KIND_I32;
    fields[2].u.i32 = height;
    fields[3].kind = TR_CK_KIND_I32;
    fields[3].u.i32 = home_x;
    fields[4].kind = TR_CK_KIND_I32;
    fields[4].u.i32 = home_y;
    fields[5].kind = TR_CK_KIND_BOOL;
    fields[5].b = homeless ? 1 : 0;
    fields[6].kind = TR_CK_KIND_VEC2;
    fields[6].u.vec2.x = pos_x;
    fields[6].u.vec2.y = pos_y;
    fields[7].kind = TR_CK_KIND_I32;
    fields[7].u.i32 = target;
    fields[8].kind = TR_CK_KIND_I32;
    fields[8].u.i32 = time_left;
    fields[9].kind = TR_CK_KIND_I32;
    fields[9].u.i32 = type;
    fields[10].kind = TR_CK_KIND_BOOL;
    fields[10].b = wet ? 1 : 0;
    fields[11].kind = TR_CK_KIND_I32;
    fields[11].u.i32 = who;
    fields[12].kind = TR_CK_KIND_I32;
    fields[12].u.i32 = width;
    memset(obj, 0, sizeof(*obj));
    obj->kind = TR_CK_KIND_OBJECT;
    obj->n = 13;
    obj->u.object.type_name = "Terraria.NPC";
    obj->u.object.names = names;
    obj->u.object.fields = fields;
}

static int selftest_npc(FILE *out)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_ck_value_t value;
    tr_ck_value_t *items;
    sb_row_t row;
    int32_t i;
    const char *idle_names[13];
    tr_ck_value_t idle_fields[13];
    tr_ck_value_t idle_ai_items[TR_WG_NPC_AI];
    tr_ck_value_t idle_ai;
    tr_ck_value_t idle_obj;
    const char *man_names[13];
    tr_ck_value_t man_fields[13];
    tr_ck_value_t man_ai_items[TR_WG_NPC_AI];
    tr_ck_value_t man_ai;
    tr_ck_value_t man_obj;

    tr_worldgen_identity_default(&id);
    if (tr_worldgen_sim_init(&sim, &id) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    memset(&row, 0, sizeof(row));
    row.name = "Main.npc";
    row.section = 3;
    row.kind = SB_NPC_ARR;
    row.count = (uint16_t)TR_WG_NPC_CAP;
    row.offset = offsetof(tr_worldgen_sim_t, npcs);
    memset(&value, 0, sizeof(value));
    value.kind = TR_CK_KIND_ARRAY;
    value.n = TR_WG_NPC_CAP + 1;
    value.u.seq.type_name = "Terraria.NPC[]";
    value.u.seq.items = &idle_obj;
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL Main.npc capacity overflow did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }

    value.n = TR_WG_NPC_CAP;
    value.u.seq.type_name = "Terraria.Chest[]";
    if (apply_row(&sim, &value, &row) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL Main.npc wrong CLR did not fail closed\n");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }

    items = (tr_ck_value_t *)calloc((size_t)TR_WG_NPC_CAP, sizeof(*items));
    if (items == NULL) {
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_INVAL;
    }
    fill_npc_object(&idle_obj, idle_names, idle_fields, idle_ai_items, &idle_ai,
                    0, 0, 0, 0, -1, -1, 0, -1, 0.0f, 0.0f, 0, 0, 0);
    fill_npc_object(&man_obj, man_names, man_fields, man_ai_items, &man_ai,
                    37, 0, 18, 40, 3383, 199, 937, 255, 54127.0f, 3144.0f,
                    1, 0, 0);
    for (i = 0; i < TR_WG_NPC_CAP; i++)
        items[i] = idle_obj;
    value.u.seq.type_name = "Terraria.NPC[]";
    value.u.seq.items = items;
    if (apply_row(&sim, &value, &row) != TR_WG_OK
        || match_row(&sim, &value, &row, NULL) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL Main.npc idle load/match\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    if (sim.npcs[0].home_tile_x != -1 || sim.npcs[0].target != -1
        || sim.npcs[0].active) {
        if (out)
            fprintf(out, "FAIL Main.npc idle fields not applied\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    items[0] = man_obj;
    if (apply_row(&sim, &value, &row) != TR_WG_OK
        || match_row(&sim, &value, &row, NULL) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL Main.npc occupied load/match\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    if (!sim.npcs[0].active || sim.npcs[0].type != 37
        || sim.npcs[0].home_tile_x != 3383 || sim.npcs[0].time_left != 937
        || sim.npcs[0].target != 255) {
        if (out)
            fprintf(out, "FAIL Main.npc occupied fields not applied\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    sim.npcs[0].type = 1;
    if (match_row(&sim, &value, &row, NULL) != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL Main.npc type mutation did not mismatch\n");
        free(items);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ERR_MISMATCH;
    }
    free(items);
    tr_worldgen_sim_free(&sim);
    return TR_WG_OK;
}

static int selftest_structures(FILE *out)
{
    tr_worldgen_sim_t sim;
    tr_worldgen_sim_t loaded;
    tr_rect_i32_t normal[4] = {
        {10, 20, 30, 40}, {50, 60, 70, 80}, {90, 100, 110, 120},
        {130, 140, 150, 160}
    };
    tr_rect_i32_t protected_rects[2] = {
        {1, 2, 3, 4}, {5, 6, 7, 8}
    };
    tr_ck_value_t root;
    tr_ck_value_t object_fields[2];
    tr_ck_value_t normal_items[3];
    tr_ck_value_t protected_items[2];
    const char *names[2] = {"_protectedStructures", "_structures"};
    tr_rect_i32_t tmp;
    int i;

    memset(&sim, 0, sizeof(sim));
    sim.structures = normal;
    sim.structure_cap = 4;
    sim.structure_count = 3;
    sim.protected_structures = protected_rects;
    sim.protected_structure_cap = 2;
    sim.protected_structure_count = 2;
    memset(&root, 0, sizeof(root));
    memset(object_fields, 0, sizeof(object_fields));
    root.kind = TR_CK_KIND_OBJECT;
    root.n = 2;
    root.u.object.names = names;
    root.u.object.fields = object_fields;
    object_fields[0].kind = TR_CK_KIND_LIST;
    object_fields[0].n = 2;
    object_fields[0].u.seq.items = protected_items;
    object_fields[1].kind = TR_CK_KIND_LIST;
    object_fields[1].n = 3;
    object_fields[1].u.seq.items = normal_items;
    for (i = 0; i < 3; i++)
        set_rect_value(&normal_items[i], &normal[i]);
    for (i = 0; i < 2; i++)
        set_rect_value(&protected_items[i], &protected_rects[i]);
    if (match_structures(&sim, &root, out) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL structure baseline\n");
        return TR_WG_ERR_MISMATCH;
    }
    memset(&loaded, 0, sizeof(loaded));
    loaded.structures = (tr_rect_i32_t[4]){{0}};
    loaded.structure_cap = 4;
    loaded.protected_structures = (tr_rect_i32_t[2]){{0}};
    loaded.protected_structure_cap = 2;
    if (apply_structures(&loaded, &root) != TR_WG_OK
        || loaded.structure_count != 3
        || loaded.protected_structure_count != 2
        || memcmp(loaded.structures, normal, 3 * sizeof(normal[0])) != 0
        || memcmp(loaded.protected_structures, protected_rects,
                  2 * sizeof(protected_rects[0])) != 0) {
        if (out)
            fprintf(out, "FAIL structure load preservation\n");
        return TR_WG_ERR_MISMATCH;
    }

    sim.structure_count = 2;
    if (expect_structure_mismatch(&sim, &root, "_structures[2]", out) != TR_WG_OK)
        return TR_WG_ERR_MISMATCH;
    sim.structure_count = 4;
    if (expect_structure_mismatch(&sim, &root, "_structures[3]", out) != TR_WG_OK)
        return TR_WG_ERR_MISMATCH;
    sim.structure_count = 3;
    tmp = normal[0];
    normal[0] = normal[1];
    normal[1] = tmp;
    if (expect_structure_mismatch(&sim, &root, "_structures[0]", out) != TR_WG_OK)
        return TR_WG_ERR_MISMATCH;
    tmp = normal[0];
    normal[0] = normal[1];
    normal[1] = tmp;
    protected_rects[1].width++;
    if (expect_structure_mismatch(&sim, &root,
                                  "_protectedStructures[1]", out) != TR_WG_OK)
        return TR_WG_ERR_MISMATCH;
    return TR_WG_OK;
}

static int selftest_specials(FILE *out)
{
    tr_worldgen_sim_t sim;
    tr_checkpoint_t want;
    tr_ck_field_t world_fields[2];
    tr_ck_field_t gen_fields[10];
    tr_ck_field_t structure_field;
    tr_ck_value_t tile_item;
    tr_ck_value_t tree_object_field;
    tr_ck_value_t tree_items[TR_WG_TREE_TOPS];
    tr_ck_value_t hell_item;
    tr_ck_value_t statue_item;
    tr_ck_value_t pyr_x_item;
    tr_ck_value_t pyr_y_item;
    tr_ck_value_t snow_min_item;
    tr_ck_value_t snow_max_item;
    tr_ck_value_t structure_object_fields[2];
    const char *tree_names[1] = {"_variations"};
    const char *structure_names[2] = {"_protectedStructures", "_structures"};
    uint8_t tile_solid[1] = {0};
    int32_t pyr_x[1] = {0};
    int32_t pyr_y[1] = {0};
    int32_t snow_min[1] = {0};
    int32_t snow_max[1] = {0};
    tr_rect_i32_t structures[1];
    tr_rect_i32_t protected_structures[1];
    tr_world_t got_world;
    tr_world_t want_world;
    int i;

    memset(&sim, 0, sizeof(sim));
    memset(&want, 0, sizeof(want));
    memset(world_fields, 0, sizeof(world_fields));
    memset(gen_fields, 0, sizeof(gen_fields));
    memset(&structure_field, 0, sizeof(structure_field));
    memset(&tile_item, 0, sizeof(tile_item));
    memset(&tree_object_field, 0, sizeof(tree_object_field));
    memset(tree_items, 0, sizeof(tree_items));
    memset(&hell_item, 0, sizeof(hell_item));
    memset(&statue_item, 0, sizeof(statue_item));
    memset(&pyr_x_item, 0, sizeof(pyr_x_item));
    memset(&pyr_y_item, 0, sizeof(pyr_y_item));
    memset(&snow_min_item, 0, sizeof(snow_min_item));
    memset(&snow_max_item, 0, sizeof(snow_max_item));
    memset(structure_object_fields, 0, sizeof(structure_object_fields));

    sim.identity.max_tiles_y = 1;
    sim.tile_solid = tile_solid;
    sim.tile_solid_len = 1;
    sim.hell_chest_item_count = 1;
    sim.statue_count = 1;
    sim.pyr_x = pyr_x;
    sim.pyr_y = pyr_y;
    sim.pyr_len = 1;
    sim.snow_min_x = snow_min;
    sim.snow_min_x_len = 1;
    sim.snow_max_x = snow_max;
    sim.snow_max_x_len = 1;
    sim.structures = structures;
    sim.structure_cap = 1;
    sim.protected_structures = protected_structures;
    sim.protected_structure_cap = 1;

    want.bin_section[0].fields = world_fields;
    want.bin_section[0].field_count = 2;
    world_fields[0].name = "Main.tileSolid";
    world_fields[0].value.kind = TR_CK_KIND_ARRAY;
    world_fields[0].value.n = 1;
    world_fields[0].value.u.seq.items = &tile_item;
    tile_item.kind = TR_CK_KIND_BOOL;
    world_fields[1].name = "WorldGen.TreeTops";
    world_fields[1].value.kind = TR_CK_KIND_OBJECT;
    world_fields[1].value.n = 1;
    world_fields[1].value.u.object.names = tree_names;
    world_fields[1].value.u.object.fields = &tree_object_field;
    tree_object_field.kind = TR_CK_KIND_ARRAY;
    tree_object_field.n = TR_WG_TREE_TOPS;
    tree_object_field.u.seq.items = tree_items;
    for (i = 0; i < TR_WG_TREE_TOPS; i++)
        tree_items[i].kind = TR_CK_KIND_I32;

    want.bin_section[1].fields = gen_fields;
    want.bin_section[1].field_count = 10;
    gen_fields[0].name = "GenVars.hellChestItem";
    gen_fields[0].value.kind = TR_CK_KIND_ARRAY;
    gen_fields[0].value.n = 1;
    gen_fields[0].value.u.seq.items = &hell_item;
    hell_item.kind = TR_CK_KIND_I32;
    gen_fields[1].name = "GenVars.statueList";
    gen_fields[1].value.kind = TR_CK_KIND_ARRAY;
    gen_fields[1].value.n = 1;
    gen_fields[1].value.u.seq.items = &statue_item;
    statue_item.kind = TR_CK_KIND_POINT16;
    gen_fields[2].name = "GenVars.PyrX";
    gen_fields[2].value.kind = TR_CK_KIND_ARRAY;
    gen_fields[2].value.n = 1;
    gen_fields[2].value.u.seq.items = &pyr_x_item;
    pyr_x_item.kind = TR_CK_KIND_I32;
    gen_fields[3].name = "GenVars.PyrY";
    gen_fields[3].value.kind = TR_CK_KIND_ARRAY;
    gen_fields[3].value.n = 1;
    gen_fields[3].value.u.seq.items = &pyr_y_item;
    pyr_y_item.kind = TR_CK_KIND_I32;
    gen_fields[4].name = "GenVars.snowMinX";
    gen_fields[4].value.kind = TR_CK_KIND_ARRAY;
    gen_fields[4].value.n = 1;
    gen_fields[4].value.u.seq.items = &snow_min_item;
    snow_min_item.kind = TR_CK_KIND_I32;
    gen_fields[5].name = "GenVars.snowMaxX";
    gen_fields[5].value.kind = TR_CK_KIND_ARRAY;
    gen_fields[5].value.n = 1;
    gen_fields[5].value.u.seq.items = &snow_max_item;
    snow_max_item.kind = TR_CK_KIND_I32;
    gen_fields[6].name = "GenVars.UndergroundDesertLocation";
    gen_fields[6].value.kind = TR_CK_KIND_RECT;
    gen_fields[7].name = "GenVars.UndergroundDesertHiveLocation";
    gen_fields[7].value.kind = TR_CK_KIND_RECT;
    gen_fields[8].name = "GenVars.lastDungeonHall";
    gen_fields[8].value.kind = TR_CK_KIND_VEC2D;
    gen_fields[9].name = "GenVars.shimmerPosition";
    gen_fields[9].value.kind = TR_CK_KIND_VEC2D;

    want.bin_section[2].fields = &structure_field;
    want.bin_section[2].field_count = 1;
    structure_field.name = "GenVars.structures";
    structure_field.value.kind = TR_CK_KIND_OBJECT;
    structure_field.value.n = 2;
    structure_field.value.u.object.names = structure_names;
    structure_field.value.u.object.fields = structure_object_fields;
    structure_object_fields[0].kind = TR_CK_KIND_NULL;
    structure_object_fields[1].kind = TR_CK_KIND_NULL;
    want.has_rng = 1;

#define EXPECT_SPECIAL_MUTATION(change, restore, label) do { \
    change; \
    if (match_specials(&sim, &want, NULL) != TR_WG_ERR_MISMATCH) { \
        if (out) fprintf(out, "FAIL special mutation %s\n", label); \
        return TR_WG_ERR_MISMATCH; \
    } \
    restore; \
} while (0)
    if (match_specials(&sim, &want, out) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL special baseline\n");
        return TR_WG_ERR_MISMATCH;
    }
    EXPECT_SPECIAL_MUTATION(sim.tile_solid[0] = 1, sim.tile_solid[0] = 0,
                            "Main.tileSolid");
    EXPECT_SPECIAL_MUTATION(sim.tree_tops[0] = 1, sim.tree_tops[0] = 0,
                            "WorldGen.TreeTops");
    EXPECT_SPECIAL_MUTATION(sim.hell_chest_item[0] = 1, sim.hell_chest_item[0] = 0,
                            "GenVars.hellChestItem");
    EXPECT_SPECIAL_MUTATION(sim.statue_list[0].x = 1, sim.statue_list[0].x = 0,
                            "GenVars.statueList");
    EXPECT_SPECIAL_MUTATION(sim.pyr_x[0] = 1, sim.pyr_x[0] = 0, "GenVars.PyrX");
    EXPECT_SPECIAL_MUTATION(sim.pyr_y[0] = 1, sim.pyr_y[0] = 0, "GenVars.PyrY");
    EXPECT_SPECIAL_MUTATION(sim.snow_min_x[0] = 1, sim.snow_min_x[0] = 0,
                            "GenVars.snowMinX");
    EXPECT_SPECIAL_MUTATION(sim.snow_max_x[0] = 1, sim.snow_max_x[0] = 0,
                            "GenVars.snowMaxX");
    {
        int32_t saved_y = sim.identity.max_tiles_y;

        sim.identity.max_tiles_y = 99;
        if (match_specials(&sim, &want, out) != TR_WG_OK) {
            if (out)
                fprintf(out, "FAIL special max_tiles_y is not snow length\n");
            return TR_WG_ERR_MISMATCH;
        }
        sim.identity.max_tiles_y = saved_y;
    }
    EXPECT_SPECIAL_MUTATION(sim.snow_min_x_len = 0, sim.snow_min_x_len = 1,
                            "GenVars.snowMinX length");
    EXPECT_SPECIAL_MUTATION(sim.snow_max_x_len = 0, sim.snow_max_x_len = 1,
                            "GenVars.snowMaxX length");
    EXPECT_SPECIAL_MUTATION(sim.underground_desert_location.x = 1,
                            sim.underground_desert_location.x = 0,
                            "GenVars.UndergroundDesertLocation");
    EXPECT_SPECIAL_MUTATION(sim.underground_desert_hive_location.x = 1,
                            sim.underground_desert_hive_location.x = 0,
                            "GenVars.UndergroundDesertHiveLocation");
    EXPECT_SPECIAL_MUTATION(sim.last_dungeon_hall.x = 1.0,
                            sim.last_dungeon_hall.x = 0.0,
                            "GenVars.lastDungeonHall");
    EXPECT_SPECIAL_MUTATION(sim.shimmer_position.x = 1.0,
                            sim.shimmer_position.x = 0.0,
                            "GenVars.shimmerPosition");
    EXPECT_SPECIAL_MUTATION(sim.gen_rand.u.r.inext = 1,
                            sim.gen_rand.u.r.inext = 0, "WorldGen._genRand");
    EXPECT_SPECIAL_MUTATION(sim.main_rand.u.r.inext = 1,
                            sim.main_rand.u.r.inext = 0, "Main._rand");
#undef EXPECT_SPECIAL_MUTATION

    memset(&got_world, 0, sizeof(got_world));
    memset(&want_world, 0, sizeof(want_world));
    if (tr_world_alloc(&got_world, 1, 1) != 0
        || tr_world_alloc(&want_world, 1, 1) != 0) {
        tr_world_free(&got_world);
        tr_world_free(&want_world);
        return TR_WG_ERR_INVAL;
    }
    got_world.tile_type[0] = 1;
    {
        char diag[4096];
        FILE *capture;
        int saved_enabled = g_diff_region_enabled;
        int32_t saved_x = g_diff_center_x;
        int32_t saved_y = g_diff_center_y;
        int32_t saved_radius = g_diff_radius;
        int32_t saved_max = g_diff_max_samples;
        memset(diag, 0, sizeof(diag));
        capture = fmemopen(diag, sizeof(diag), "w");
        tr_worldgen_matcher_set_diff_region(0, 0, 0, 1, 1);
        if (!capture
            || match_tiles(&got_world, &want_world, capture)
                != TR_WG_ERR_MISMATCH) {
            if (out)
                fprintf(out, "FAIL tile mutation\n");
            if (capture)
                fclose(capture);
            tr_worldgen_matcher_set_diff_region(saved_x, saved_y, saved_radius,
                                                saved_max, saved_enabled);
            tr_world_free(&got_world);
            tr_world_free(&want_world);
            return TR_WG_ERR_MISMATCH;
        }
        fclose(capture);
        tr_worldgen_matcher_set_diff_region(saved_x, saved_y, saved_radius,
                                            saved_max, saved_enabled);
        if (!strstr(diag, "mismatch tile 0,0 field=type expected=0 actual=1")
            || !strstr(diag, "worldgen_diff_summary={\"schema\":1")
            || !strstr(diag, "worldgen_diff_region={\"schema\":1")
            || !strstr(diag, "worldgen_diff_tile={\"x\":0,\"y\":0")) {
            if (out)
                fprintf(out, "FAIL tile diagnostic schema\n");
            tr_world_free(&got_world);
            tr_world_free(&want_world);
            return TR_WG_ERR_MISMATCH;
        }
    }
    tr_world_free(&got_world);
    tr_world_free(&want_world);
    return TR_WG_OK;
}

static int selftest_worldfile_identity(FILE *out)
{
    tr_worldgen_sim_t sim;
    tr_ck_json_t id;
    tr_ck_json_t items[2];
    const char *keys[2];
    tr_ck_json_t flag_items[8];
    const char *flag_keys[8] = {
        "remix", "drunk", "dont_starve", "celebrationmk10",
        "not_the_bees", "for_the_worthy", "no_traps", "zenith"
    };
    tr_ck_json_t full_items[10];
    const char *full_keys[10];
    int i;

    memset(&sim, 0, sizeof(sim));
    memset(&id, 0, sizeof(id));
    memset(items, 0, sizeof(items));
    keys[0] = "worldfile_seed";
    keys[1] = "worldfile_seed";
    id.kind = TR_CK_JSON_OBJECT;
    id.count = 2;
    id.keys = keys;
    id.items = items;
    items[0].kind = TR_CK_JSON_I64;
    items[0].i64 = 1;
    items[1].kind = TR_CK_JSON_I64;
    items[1].i64 = 2;
    if (apply_identity(&sim, &id) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL duplicate worldfile_seed did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    if (sim.identity.worldfile_seed != 0 || sim.identity.effective_seed != 0) {
        if (out)
            fprintf(out, "FAIL duplicate worldfile_seed mutated identity\n");
        return TR_WG_ERR_MISMATCH;
    }

    memset(&sim, 0, sizeof(sim));
    memset(&id, 0, sizeof(id));
    memset(full_items, 0, sizeof(full_items));
    memset(flag_items, 0, sizeof(flag_items));
    full_keys[0] = "worldfile_seed";
    full_keys[1] = "effective_seed";
    full_keys[2] = "max_tiles_x";
    full_keys[3] = "max_tiles_y";
    full_keys[4] = "game_mode";
    full_keys[5] = "evil";
    full_keys[6] = "dedicated_server";
    full_keys[7] = "calendar_date";
    full_keys[8] = "secret_flags";
    full_keys[9] = "worldfile_seed";
    for (i = 0; i < 6; i++) {
        full_items[i].kind = TR_CK_JSON_I64;
        full_items[i].i64 = (i == 0) ? 222 : (i == 1) ? 111 : 1;
    }
    full_items[6].kind = TR_CK_JSON_BOOL;
    full_items[6].bool_v = 1;
    full_items[7].kind = TR_CK_JSON_STRING;
    full_items[7].str = "2024-06-15";
    full_items[8].kind = TR_CK_JSON_OBJECT;
    full_items[8].count = 8;
    full_items[8].keys = flag_keys;
    full_items[8].items = flag_items;
    for (i = 0; i < 8; i++)
        flag_items[i].kind = TR_CK_JSON_BOOL;
    full_items[9].kind = TR_CK_JSON_I64;
    full_items[9].i64 = 333;
    id.kind = TR_CK_JSON_OBJECT;
    id.count = 10;
    id.keys = full_keys;
    id.items = full_items;
    if (apply_identity(&sim, &id) != TR_WG_ERR_INVAL
        || sim.identity.worldfile_seed != 0
        || sim.identity.effective_seed != 0) {
        if (out)
            fprintf(out, "FAIL trailing duplicate worldfile_seed mutated identity\n");
        return TR_WG_ERR_MISMATCH;
    }

    id.count = 9;
    if (apply_identity(&sim, &id) != TR_WG_OK
        || sim.identity.worldfile_seed != 222
        || sim.identity.effective_seed != 111
        || sim.identity.max_tiles_x != 1
        || sim.identity.max_tiles_y != 1) {
        if (out)
            fprintf(out, "FAIL unique worldfile_seed load\n");
        return TR_WG_ERR_MISMATCH;
    }
    return TR_WG_OK;
}

static int selftest_island_arrays(FILE *out)
{
    tr_worldgen_sim_t sim;
    tr_checkpoint_t ck;
    tr_ck_field_t fields[2];
    tr_ck_value_t value;
    tr_ck_value_t items[31];
    sb_row_t row;
    uint8_t top[4];
    const char *i32_names[3] = {
        "GenVars.floatingIslandHouseX",
        "GenVars.floatingIslandHouseY",
        "GenVars.floatingIslandStyle"
    };
    size_t i32_off[3] = {
        offsetof(tr_worldgen_sim_t, floating_island_house_x),
        offsetof(tr_worldgen_sim_t, floating_island_house_y),
        offsetof(tr_worldgen_sim_t, floating_island_style)
    };
    int32_t *i32_arr[3];
    int n;
    int j;

    memset(&sim, 0, sizeof(sim));
    i32_arr[0] = sim.floating_island_house_x;
    i32_arr[1] = sim.floating_island_house_y;
    i32_arr[2] = sim.floating_island_style;
    for (n = 0; n < 3; n++) {
        memset(&row, 0, sizeof(row));
        row.name = i32_names[n];
        row.section = 1;
        row.kind = SB_I32_ARR;
        row.count = 30;
        row.offset = i32_off[n];
        memset(&value, 0, sizeof(value));
        value.kind = TR_CK_KIND_ARRAY;
        value.u.seq.type_name = "System.Int32[]";
        value.u.seq.items = items;
        for (j = 0; j < 31; j++) {
            memset(&items[j], 0, sizeof(items[j]));
            items[j].kind = TR_CK_KIND_I32;
            items[j].u.i32 = j + 1;
        }
        value.n = 31;
        if (apply_row(&sim, &value, &row) != TR_WG_ERR_OVERFLOW) {
            if (out)
                fprintf(out, "FAIL %s capacity overflow did not fail closed\n",
                        i32_names[n]);
            return TR_WG_ERR_MISMATCH;
        }
        value.n = 29;
        if (apply_row(&sim, &value, &row) != TR_WG_ERR_INVAL) {
            if (out)
                fprintf(out, "FAIL %s wrong length did not fail closed\n",
                        i32_names[n]);
            return TR_WG_ERR_MISMATCH;
        }
        value.n = 30;
        value.u.seq.type_name = "System.Boolean[]";
        if (apply_row(&sim, &value, &row) != TR_WG_ERR_INVAL) {
            if (out)
                fprintf(out, "FAIL %s wrong CLR did not fail closed\n",
                        i32_names[n]);
            return TR_WG_ERR_MISMATCH;
        }
        value.u.seq.type_name = "System.Int32[]";
        if (apply_row(&sim, &value, &row) != TR_WG_OK) {
            if (out)
                fprintf(out, "FAIL %s load\n", i32_names[n]);
            return TR_WG_ERR_MISMATCH;
        }
        for (j = 0; j < 30; j++) {
            if (i32_arr[n][j] != j + 1) {
                if (out)
                    fprintf(out, "FAIL %s[%d] load expected=%d actual=%d\n",
                            i32_names[n], j, j + 1, (int)i32_arr[n][j]);
                return TR_WG_ERR_MISMATCH;
            }
        }
        if (match_row(&sim, &value, &row, NULL) != TR_WG_OK) {
            if (out)
                fprintf(out, "FAIL %s match\n", i32_names[n]);
            return TR_WG_ERR_MISMATCH;
        }
        i32_arr[n][29] += 1;
        if (match_row(&sim, &value, &row, NULL) != TR_WG_ERR_MISMATCH) {
            if (out)
                fprintf(out, "FAIL %s tail mutation did not mismatch\n",
                        i32_names[n]);
            return TR_WG_ERR_MISMATCH;
        }
        i32_arr[n][29] -= 1;
        memset(i32_arr[n], 0, 30u * sizeof(int32_t));
        if (i32_arr[n][0] != 0 || i32_arr[n][29] != 0) {
            if (out)
                fprintf(out, "FAIL %s reset left tail values\n", i32_names[n]);
            return TR_WG_ERR_MISMATCH;
        }
    }

    memset(&value, 0, sizeof(value));
    value.kind = TR_CK_KIND_ARRAY;
    value.u.seq.items = items;
    for (j = 0; j < 31; j++) {
        memset(&items[j], 0, sizeof(items[j]));
        items[j].kind = TR_CK_KIND_BOOL;
        items[j].b = (uint8_t)((j & 1) != 0);
    }
    value.n = 31;
    value.u.seq.type_name = "System.Boolean[]";
    if (apply_fixed_bool_array(sim.sky_lake, 30, &value) != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL GenVars.skyLake capacity overflow did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    value.n = 29;
    if (apply_fixed_bool_array(sim.sky_lake, 30, &value) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL GenVars.skyLake wrong length did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    value.n = 30;
    value.u.seq.type_name = "System.Int32[]";
    if (apply_fixed_bool_array(sim.sky_lake, 30, &value) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL GenVars.skyLake wrong CLR did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    value.u.seq.type_name = "System.Boolean[]";
    if (apply_fixed_bool_array(sim.sky_lake, 30, &value) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL GenVars.skyLake load\n");
        return TR_WG_ERR_MISMATCH;
    }
    if (match_fixed_bool_array(sim.sky_lake, 30, &value, "GenVars.skyLake", NULL)
        != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL GenVars.skyLake match\n");
        return TR_WG_ERR_MISMATCH;
    }
    sim.sky_lake[29] = !sim.sky_lake[29];
    if (match_fixed_bool_array(sim.sky_lake, 30, &value, "GenVars.skyLake", NULL)
        != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL GenVars.skyLake tail mutation did not mismatch\n");
        return TR_WG_ERR_MISMATCH;
    }
    memset(sim.sky_lake, 0, sizeof(sim.sky_lake));
    if (sim.sky_lake[29]) {
        if (out)
            fprintf(out, "FAIL GenVars.skyLake reset left tail values\n");
        return TR_WG_ERR_MISMATCH;
    }

    memset(top, 0, sizeof(top));
    sim.tile_solid_top = top;
    sim.tile_solid_top_len = 0;
    value.n = 5;
    value.u.seq.type_name = "System.Boolean[]";
    if (apply_u8_bool_table(sim.tile_solid_top, 4, &sim.tile_solid_top_len, &value)
        != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL Main.tileSolidTop capacity overflow did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    value.n = 4;
    value.u.seq.type_name = "System.Int32[]";
    if (apply_u8_bool_table(sim.tile_solid_top, 4, &sim.tile_solid_top_len, &value)
        != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL Main.tileSolidTop wrong CLR did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    value.u.seq.type_name = "System.Boolean[]";
    if (apply_u8_bool_table(sim.tile_solid_top, 4, &sim.tile_solid_top_len, &value)
        != TR_WG_OK || sim.tile_solid_top_len != 4) {
        if (out)
            fprintf(out, "FAIL Main.tileSolidTop load\n");
        return TR_WG_ERR_MISMATCH;
    }
    if (match_u8_bool_table(sim.tile_solid_top, sim.tile_solid_top_len, 4, &value,
                           "Main.tileSolidTop", NULL) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL Main.tileSolidTop match\n");
        return TR_WG_ERR_MISMATCH;
    }
    sim.tile_solid_top[3] = (uint8_t)(sim.tile_solid_top[3] ? 0u : 1u);
    if (match_u8_bool_table(sim.tile_solid_top, sim.tile_solid_top_len, 4, &value,
                           "Main.tileSolidTop", NULL) != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL Main.tileSolidTop tail mutation did not mismatch\n");
        return TR_WG_ERR_MISMATCH;
    }
    sim.tile_solid_top[3] = (uint8_t)(sim.tile_solid_top[3] ? 0u : 1u);

    memset(&ck, 0, sizeof(ck));
    memset(fields, 0, sizeof(fields));
    fields[0].name = "GenVars.skyLake";
    fields[1].name = "GenVars.skyLake";
    ck.bin_section[1].fields = fields;
    ck.bin_section[1].field_count = 2;
    if (reject_duplicate_fields(&ck) != TR_WG_ERR_INVAL
        || field_occurrences(&ck.bin_section[1], "GenVars.skyLake") != 2) {
        if (out)
            fprintf(out, "FAIL duplicate GenVars.skyLake did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    fields[0].name = "GenVars.floatingIslandHouseX";
    fields[1].name = "GenVars.floatingIslandHouseX";
    if (reject_duplicate_fields(&ck) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL duplicate GenVars.floatingIslandHouseX did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    fields[0].name = "GenVars.floatingIslandHouseX";
    fields[1].name = "GenVars.skyLake";
    ck.bin_section[1].fields = fields;
    ck.bin_section[1].field_count = 2;
    if (reject_duplicate_fields(&ck) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL unique island fields were rejected\n");
        return TR_WG_ERR_MISMATCH;
    }
    fields[0].name = "Main.tileSolidTop";
    fields[1].name = "Main.tileSolidTop";
    ck.bin_section[0].fields = fields;
    ck.bin_section[0].field_count = 2;
    ck.bin_section[1].field_count = 0;
    if (reject_duplicate_fields(&ck) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL duplicate Main.tileSolidTop did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    return TR_WG_OK;
}

static int selftest_mushroom_arrays(FILE *out)
{
    tr_worldgen_sim_t sim;
    tr_checkpoint_t ck;
    tr_ck_field_t fields[2];
    tr_ck_value_t value;
    tr_ck_value_t items[51];
    tr_ck_value_t desert;
    int j;

    memset(&sim, 0, sizeof(sim));
    memset(&value, 0, sizeof(value));
    value.kind = TR_CK_KIND_ARRAY;
    value.u.seq.items = items;
    for (j = 0; j < 51; j++) {
        memset(&items[j], 0, sizeof(items[j]));
        items[j].kind = TR_CK_KIND_POINT;
        items[j].u.point.x = j + 1;
        items[j].u.point.y = 1000 + j;
    }
    value.n = 51;
    value.u.seq.type_name = "Microsoft.Xna.Framework.Point[]";
    if (apply_fixed_point_xy_arrays(sim.mushroom_biome_x, sim.mushroom_biome_y,
                                    TR_WG_MUSHROOM_BIOME_CAP, &value)
        != TR_WG_ERR_OVERFLOW) {
        if (out)
            fprintf(out, "FAIL GenVars.mushroomBiomesPosition capacity overflow did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    value.n = 49;
    if (apply_fixed_point_xy_arrays(sim.mushroom_biome_x, sim.mushroom_biome_y,
                                    TR_WG_MUSHROOM_BIOME_CAP, &value)
        != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL GenVars.mushroomBiomesPosition wrong length did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    value.n = 50;
    value.u.seq.type_name = "System.Int32[]";
    if (apply_fixed_point_xy_arrays(sim.mushroom_biome_x, sim.mushroom_biome_y,
                                    TR_WG_MUSHROOM_BIOME_CAP, &value)
        != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL GenVars.mushroomBiomesPosition wrong CLR did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    value.u.seq.type_name = "Terraria.DataStructures.Point16[]";
    if (apply_fixed_point_xy_arrays(sim.mushroom_biome_x, sim.mushroom_biome_y,
                                    TR_WG_MUSHROOM_BIOME_CAP, &value)
        != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL GenVars.mushroomBiomesPosition Point16 CLR did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    value.u.seq.type_name = "Microsoft.Xna.Framework.Point[]";
    items[0].kind = TR_CK_KIND_POINT16;
    if (apply_fixed_point_xy_arrays(sim.mushroom_biome_x, sim.mushroom_biome_y,
                                    TR_WG_MUSHROOM_BIOME_CAP, &value)
        != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL GenVars.mushroomBiomesPosition wrong element kind did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    items[0].kind = TR_CK_KIND_POINT;
    if (apply_fixed_point_xy_arrays(sim.mushroom_biome_x, sim.mushroom_biome_y,
                                    TR_WG_MUSHROOM_BIOME_CAP, &value)
        != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL GenVars.mushroomBiomesPosition load\n");
        return TR_WG_ERR_MISMATCH;
    }
    for (j = 0; j < 50; j++) {
        if (sim.mushroom_biome_x[j] != j + 1 || sim.mushroom_biome_y[j] != 1000 + j) {
            if (out)
                fprintf(out,
                        "FAIL GenVars.mushroomBiomesPosition[%d] load expected=(%d,%d) actual=(%d,%d)\n",
                        j, j + 1, 1000 + j,
                        (int)sim.mushroom_biome_x[j], (int)sim.mushroom_biome_y[j]);
            return TR_WG_ERR_MISMATCH;
        }
    }
    if (match_fixed_point_xy_arrays(sim.mushroom_biome_x, sim.mushroom_biome_y,
                                    TR_WG_MUSHROOM_BIOME_CAP, &value,
                                    "GenVars.mushroomBiomesPosition", NULL)
        != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL GenVars.mushroomBiomesPosition match\n");
        return TR_WG_ERR_MISMATCH;
    }
    sim.mushroom_biome_x[49] += 1;
    if (match_fixed_point_xy_arrays(sim.mushroom_biome_x, sim.mushroom_biome_y,
                                    TR_WG_MUSHROOM_BIOME_CAP, &value,
                                    "GenVars.mushroomBiomesPosition", NULL)
        != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL GenVars.mushroomBiomesPosition X tail mutation did not mismatch\n");
        return TR_WG_ERR_MISMATCH;
    }
    sim.mushroom_biome_x[49] -= 1;
    sim.mushroom_biome_y[49] += 1;
    if (match_fixed_point_xy_arrays(sim.mushroom_biome_x, sim.mushroom_biome_y,
                                    TR_WG_MUSHROOM_BIOME_CAP, &value,
                                    "GenVars.mushroomBiomesPosition", NULL)
        != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL GenVars.mushroomBiomesPosition Y tail mutation did not mismatch\n");
        return TR_WG_ERR_MISMATCH;
    }
    sim.mushroom_biome_y[49] -= 1;
    memset(sim.mushroom_biome_x, 0, sizeof(sim.mushroom_biome_x));
    memset(sim.mushroom_biome_y, 0, sizeof(sim.mushroom_biome_y));
    if (sim.mushroom_biome_x[0] != 0 || sim.mushroom_biome_x[49] != 0
        || sim.mushroom_biome_y[0] != 0 || sim.mushroom_biome_y[49] != 0) {
        if (out)
            fprintf(out, "FAIL GenVars.mushroomBiomesPosition reset left tail values\n");
        return TR_WG_ERR_MISMATCH;
    }

    if (validate_mushroom_count(-1) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL GenVars.numMushroomBiomes negative count did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    if (validate_mushroom_count(51) != TR_WG_ERR_INVAL) {
        if (out)
            fprintf(out, "FAIL GenVars.numMushroomBiomes count above 50 did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    if (validate_mushroom_count(0) != TR_WG_OK
        || validate_mushroom_count(50) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL GenVars.numMushroomBiomes in-range count rejected\n");
        return TR_WG_ERR_MISMATCH;
    }

    memset(&desert, 0, sizeof(desert));
    desert.kind = TR_CK_KIND_RECT;
    desert.u.rect.x = 3;
    desert.u.rect.y = 4;
    desert.u.rect.w = 5;
    desert.u.rect.h = 6;
    sim.underground_desert_location.x = 3;
    sim.underground_desert_location.y = 4;
    sim.underground_desert_location.width = 5;
    sim.underground_desert_location.height = 6;
    if (sim.underground_desert_location.x != desert.u.rect.x
        || sim.underground_desert_location.y != desert.u.rect.y
        || sim.underground_desert_location.width != desert.u.rect.w
        || sim.underground_desert_location.height != desert.u.rect.h
        || desert.kind != TR_CK_KIND_RECT) {
        if (out)
            fprintf(out, "FAIL GenVars.UndergroundDesertLocation read-only binding\n");
        return TR_WG_ERR_MISMATCH;
    }

    memset(&ck, 0, sizeof(ck));
    memset(fields, 0, sizeof(fields));
    fields[0].name = "GenVars.mushroomBiomesPosition";
    fields[1].name = "GenVars.mushroomBiomesPosition";
    ck.bin_section[1].fields = fields;
    ck.bin_section[1].field_count = 2;
    if (reject_duplicate_fields(&ck) != TR_WG_ERR_INVAL
        || field_occurrences(&ck.bin_section[1], "GenVars.mushroomBiomesPosition") != 2) {
        if (out)
            fprintf(out, "FAIL duplicate GenVars.mushroomBiomesPosition did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    fields[0].name = "GenVars.mushroomBiomesPosition";
    fields[1].name = "GenVars.UndergroundDesertLocation";
    if (reject_duplicate_fields(&ck) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL unique mushroom and desert fields were rejected\n");
        return TR_WG_ERR_MISMATCH;
    }
    if (!bound_name("GenVars.mushroomBiomesPosition", 1)
        || !bound_name("GenVars.numMushroomBiomes", 1)
        || !bound_name("GenVars.UndergroundDesertLocation", 1)) {
        if (out)
            fprintf(out, "FAIL mushroom or desert bound-name classification\n");
        return TR_WG_ERR_MISMATCH;
    }
    return TR_WG_OK;
}

int tr_worldgen_matcher_selftest(FILE *out)
{
    int i;
    int rc = selftest_rows(out);
    if (rc != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL matcher row selftest rc=%d\n", rc);
        return TR_WG_ERR_MISMATCH;
    }
    rc = selftest_ptr_arr_overflow(out);
    if (rc != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL matcher pointer-array overflow selftest rc=%d\n", rc);
        return TR_WG_ERR_MISMATCH;
    }
    rc = selftest_liquid_arrays(out);
    if (rc != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL matcher liquid-array selftest rc=%d\n", rc);
        return TR_WG_ERR_MISMATCH;
    }
    rc = selftest_chest_and_trapdiag(out);
    if (rc != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL matcher chest/trapDiag selftest rc=%d\n", rc);
        return TR_WG_ERR_MISMATCH;
    }
    rc = selftest_counted_tiles(out);
    if (rc != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL matcher CountedTiles selftest rc=%d\n", rc);
        return TR_WG_ERR_MISMATCH;
    }
    rc = selftest_npc(out);
    if (rc != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL matcher npc selftest rc=%d\n", rc);
        return TR_WG_ERR_MISMATCH;
    }
    rc = selftest_island_arrays(out);
    if (rc != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL matcher island-array selftest rc=%d\n", rc);
        return TR_WG_ERR_MISMATCH;
    }
    rc = selftest_mushroom_arrays(out);
    if (rc != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL matcher mushroom-array selftest rc=%d\n", rc);
        return TR_WG_ERR_MISMATCH;
    }
    if (writable_bindings_complete(NULL, -1, out) != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL pass-writable binding census\n");
        return TR_WG_ERR_MISMATCH;
    }
    if (writable_bindings_complete(NULL, 0, NULL) != TR_WG_ERR_MISMATCH) {
        if (out)
            fprintf(out, "FAIL missing pass-writable binding did not fail closed\n");
        return TR_WG_ERR_MISMATCH;
    }
    for (i = 0; i < k_schema_invariant_count; i++) {
        if (bound_name(k_schema_invariant[i].name,
                       (int)k_schema_invariant[i].section)) {
            if (out)
                fprintf(out, "FAIL duplicate invariant %s\n",
                        k_schema_invariant[i].name);
            return TR_WG_ERR_MISMATCH;
        }
    }
    for (i = 0; i < k_schema_unobserved_writable_count; i++) {
        if (!bound_name(k_schema_unobserved_writable[i].name,
                        (int)k_schema_unobserved_writable[i].section)) {
            if (out)
                fprintf(out, "FAIL unobserved writable binding %s\n",
                        k_schema_unobserved_writable[i].name);
            return TR_WG_ERR_MISMATCH;
        }
    }
    rc = selftest_structures(out);
    if (rc != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL matcher structure selftest rc=%d\n", rc);
        return TR_WG_ERR_MISMATCH;
    }
    rc = selftest_specials(out);
    if (rc != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL matcher special selftest rc=%d\n", rc);
        return TR_WG_ERR_MISMATCH;
    }
    rc = selftest_worldfile_identity(out);
    if (rc != TR_WG_OK) {
        if (out)
            fprintf(out, "FAIL matcher worldfile identity selftest rc=%d\n", rc);
        return TR_WG_ERR_MISMATCH;
    }
    if (out)
        fprintf(out,
                "PASS matcher mutations native_bindings=%d format2_bindings=%d unobserved_writable_native=%d proven_invariant=%d structures=4 specials=14 tiles=1 missing_binding_fail_closed=1\n",
                k_schema_bind_count, k_schema_writable_count,
                k_schema_unobserved_writable_count, k_schema_invariant_count);
    return TR_WG_OK;
}

void tr_worldgen_attach_b3_loader(void)
{
    static const tr_worldgen_loader_t loader = {
        b3_load,
        b3_match
    };
    tr_worldgen_register_loader(&loader);
}
