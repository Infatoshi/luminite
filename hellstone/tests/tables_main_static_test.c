#include "terraria/tables/main_static.h"

#include <stdio.h>
#include <string.h>

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL tables_main_static_test %s\n", name);
        g_fails++;
    }
}

int main(void)
{
    int n;
    int row;

    n = tr_main_static_count();
    check(n == TR_MAIN_STATIC_COUNT, "count matches header");
    check(n > 0, "count positive");
    check(strcmp(tr_main_static_dump_sha256(), TR_MAIN_STATIC_DUMP_SHA256) == 0, "sha256 accessor");
    check(strlen(TR_MAIN_STATIC_DUMP_SHA256) == 64, "sha256 hex length");
    check(tr_main_static_row_ok(0) == 1, "row 0 ok");
    check(tr_main_static_row_ok(n - 1) == 1, "last row ok");
    check(tr_main_static_row_ok(-1) == 0, "negative row closed");
    check(tr_main_static_row_ok(n) == 0, "count row closed");
    check(tr_main_static_name(-1) == NULL, "oob name closed");
    check(tr_main_static_values_count(-1) == 0, "oob values count closed");
    check(tr_main_static_kind(-1) == 0, "oob kind closed");
    check(tr_main_static_find(NULL) == -1, "find null closed");
    check(tr_main_static_find("not_a_main_array") == -1, "unknown name closed");
    row = tr_main_static_find("buffAlpha");
    check(row >= 0, "find buffAlpha");
    if (row >= 0) {
        check(tr_main_static_kind(row) == TR_MAIN_STATIC_KIND_F32, "buffAlpha kind");
        check(tr_main_static_bool_at(row, 0) == 0, "wrong-kind bool closed");
        check(tr_main_static_anim_is_null(row, 0) == 1, "wrong-kind anim null closed");
        check(tr_main_static_f32_bits_at(row, -1) == 0, "oob f32 closed");
        check(tr_main_static_f32_bits_at(row, tr_main_static_values_count(row)) == 0,
            "past-end f32 closed");
    }
    row = tr_main_static_find("itemAnimations");
    check(row >= 0, "find itemAnimations");
    if (row >= 0) {
        check(tr_main_static_kind(row) == TR_MAIN_STATIC_KIND_ANIM, "itemAnimations kind");
        check(tr_main_static_anim_class(row, 0) == NULL, "null anim class");
        check(tr_main_static_anim_frame(row, 99999) == 0, "oob anim frame closed");
    }
    row = tr_main_static_find("debuff");
    check(row >= 0, "find debuff");
    if (row >= 0) {
        check(tr_main_static_kind(row) == TR_MAIN_STATIC_KIND_BOOL, "debuff kind");
        check(tr_main_static_bool_at(row, -1) == 0, "oob bool closed");
        check(tr_main_static_f32_bits_at(row, 0) == 0, "wrong-kind f32 closed");
    }

    if (g_fails != 0)
        return 1;
    printf("PASS tables_main_static_test count=%d\n", n);
    return 0;
}
