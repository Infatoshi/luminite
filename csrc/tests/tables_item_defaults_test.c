#include "terraria/tables/item_defaults.h"

#include <stdio.h>
#include <string.h>

static int g_fails;

static void check_u32(uint32_t got, uint32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%u want=%u\n", name, got, want);
        g_fails++;
    }
}

static void check_i32(int32_t got, int32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got, (int)want);
        g_fails++;
    }
}

static void check_bool(bool got, bool want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got, (int)want);
        g_fails++;
    }
}

int main(void)
{
    const char *sha;

    check_u32(tr_item_defaults_count(), (uint32_t)TR_ITEM_DEFAULTS_COUNT, "count");
    check_u32((uint32_t)TR_ITEM_DEFAULTS_COUNT, 5456u, "enum_count");
    sha = tr_item_defaults_dump_sha256();
    if (sha == NULL || strlen(sha) != 64u) {
        fprintf(stderr, "FAIL dump sha256 missing\n");
        g_fails++;
    } else if (strcmp(sha, TR_ITEM_DEFAULTS_DUMP_SHA256) != 0) {
        fprintf(stderr, "FAIL dump sha256 accessor mismatch\n");
        g_fails++;
    }

    check_i32(tr_item_defaults_type(0u), 0, "type0");
    check_i32(tr_item_defaults_damage(0u), -1, "damage0");
    check_bool(tr_item_defaults_active(0u), false, "active0");

    check_i32(tr_item_defaults_type(1u), 1, "type1");
    check_i32(tr_item_defaults_damage(1u), 5, "damage1");
    check_i32(tr_item_defaults_pick(1u), 40, "pick1");
    check_i32(tr_item_defaults_width(1u), 24, "width1");
    check_i32(tr_item_defaults_height(1u), 28, "height1");
    check_u32(tr_item_defaults_knock_back_bits(1u), 0x40000000u, "kb1");
    check_bool(tr_item_defaults_active(1u), true, "active1");

    check_i32(tr_item_defaults_damage(4u), 12, "damage4");
    check_u32(tr_item_defaults_knock_back_bits(4u), 0x40b00000u, "kb4");

    if (g_fails) {
        fprintf(stderr, "FAIL tables_item_defaults_test %d\n", g_fails);
        return 1;
    }
    printf("PASS tables_item_defaults_test\n");
    return 0;
}
