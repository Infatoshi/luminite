#include "terraria/tick_checkpoint.h"

#include <pthread.h>
#include <stdint.h>
#include <string.h>

#include "tick_schema_header.inc"
#include "tick_schema_fields.inc"
#include "tick_schema_layouts.inc"

enum { TR_TICK_LAYOUT_HASH = 256 };

/* Process-wide by design: a build-once index of the generated layout
 * tables (static data), built under g_layout_once (thread-safe) and read
 * only after. */
static pthread_once_t g_layout_once = PTHREAD_ONCE_INIT;
static int16_t g_layout_hash[TR_TICK_LAYOUT_HASH];
static int16_t g_layout_next[TR_TICK_OBJECT_LAYOUT_COUNT];

static uint32_t layout_hash_bytes(const char *s, size_t n)
{
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= (uint8_t)s[i];
        h *= 16777619u;
    }
    return h;
}

static void layout_hash_build(void)
{
    int i;
    for (i = 0; i < TR_TICK_LAYOUT_HASH; i++)
        g_layout_hash[i] = -1;
    for (i = 0; i < k_tick_object_layout_count; i++) {
        size_t n = strlen(k_tick_layout_wire[i]);
        uint32_t h = layout_hash_bytes(k_tick_layout_wire[i], n)
            & (uint32_t)(TR_TICK_LAYOUT_HASH - 1);
        g_layout_next[i] = g_layout_hash[h];
        g_layout_hash[h] = (int16_t)i;
    }
}

static void layout_hash_init(void)
{
    pthread_once(&g_layout_once, layout_hash_build);
}

const char *tr_tick_schema_sha256_hex(void)
{
    return TR_TICK_SCHEMA_SHA256_HEX;
}

int32_t tr_tick_schema_field_count(void)
{
    return TR_TICK_FIELD_COUNT;
}

int32_t tr_tick_schema_include_count(void)
{
    return TR_TICK_INCLUDE_COUNT;
}

int32_t tr_tick_schema_layout_count(void)
{
    return TR_TICK_OBJECT_LAYOUT_COUNT;
}

int tr_tick_packed_lookup(int section, const char *name, uint8_t *kind, const char **clr)
{
    int32_t n;
    int32_t i;
    if (section < 0 || section >= TR_TICK_BIN_SECTION_COUNT || !name || !kind || !clr)
        return -1;
    n = k_tick_section_field_counts[section];
    for (i = 0; i < n; i++) {
        if (strcmp(k_tick_section_fields[section][i], name) == 0) {
            *kind = k_tick_section_kinds[section][i];
            *clr = k_tick_section_clr[section][i];
            return 0;
        }
    }
    return -1;
}

int tr_tick_layout_index_n(const char *wire, size_t n)
{
    uint32_t h;
    int i;
    if (!wire) return -1;
    layout_hash_init();
    h = layout_hash_bytes(wire, n) & (uint32_t)(TR_TICK_LAYOUT_HASH - 1);
    for (i = g_layout_hash[h]; i >= 0; i = g_layout_next[i]) {
        const char *w = k_tick_layout_wire[i];
        if (strlen(w) == n && memcmp(w, wire, n) == 0) return i;
    }
    return -1;
}

int tr_tick_layout_index(const char *wire)
{
    if (!wire) return -1;
    return tr_tick_layout_index_n(wire, strlen(wire));
}

uint8_t tr_tick_packed_kind(int section, int32_t i)
{
    if (section < 0 || section >= TR_TICK_BIN_SECTION_COUNT) return 255;
    if (i < 0 || i >= k_tick_section_field_counts[section]) return 255;
    return k_tick_section_kinds[section][i];
}

const char *tr_tick_packed_clr(int section, int32_t i)
{
    if (section < 0 || section >= TR_TICK_BIN_SECTION_COUNT) return NULL;
    if (i < 0 || i >= k_tick_section_field_counts[section]) return NULL;
    return k_tick_section_clr[section][i];
}

int32_t tr_tick_packed_count(int section)
{
    if (section < 0 || section >= TR_TICK_BIN_SECTION_COUNT) return -1;
    return k_tick_section_field_counts[section];
}

const char *tr_tick_packed_name(int section, int32_t i)
{
    if (section < 0 || section >= TR_TICK_BIN_SECTION_COUNT) return NULL;
    if (i < 0 || i >= k_tick_section_field_counts[section]) return NULL;
    return k_tick_section_fields[section][i];
}

const char *tr_tick_layout_wire(int idx)
{
    if (idx < 0 || idx >= k_tick_object_layout_count) return NULL;
    return k_tick_layout_wire[idx];
}

const char *tr_tick_layout_base(int idx)
{
    if (idx < 0 || idx >= k_tick_object_layout_count) return NULL;
    return k_tick_layout_base[idx];
}

int32_t tr_tick_layout_n(int idx)
{
    if (idx < 0 || idx >= k_tick_object_layout_count) return -1;
    return k_tick_layout_n[idx];
}

const char *tr_tick_layout_field_name(int idx, int32_t field)
{
    if (idx < 0 || idx >= k_tick_object_layout_count) return NULL;
    if (field < 0 || field >= k_tick_layout_n[idx]) return NULL;
    return k_tick_layout_names[idx][field];
}

uint8_t tr_tick_layout_field_kind(int idx, int32_t field)
{
    if (idx < 0 || idx >= k_tick_object_layout_count) return 255;
    if (field < 0 || field >= k_tick_layout_n[idx]) return 255;
    return k_tick_layout_kinds[idx][field];
}

const char *tr_tick_layout_field_clr(int idx, int32_t field)
{
    if (idx < 0 || idx >= k_tick_object_layout_count) return NULL;
    if (field < 0 || field >= k_tick_layout_n[idx]) return NULL;
    return k_tick_layout_clr[idx][field];
}
