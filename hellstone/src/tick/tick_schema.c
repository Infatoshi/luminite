#include "terraria/tick_checkpoint.h"

#include <string.h>

#include "tick_schema_header.inc"
#include "tick_schema_fields.inc"
#include "tick_schema_layouts.inc"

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

int tr_tick_layout_index(const char *wire)
{
    int i;
    if (!wire) return -1;
    for (i = 0; i < k_tick_object_layout_count; i++) {
        if (strcmp(wire, k_tick_layout_wire[i]) == 0) return i;
    }
    return -1;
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
