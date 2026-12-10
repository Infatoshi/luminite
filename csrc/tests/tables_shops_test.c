#include "terraria/tables/shops.h"

#include <stdio.h>
#include <string.h>

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL tables_shops_test %s\n", name);
        g_fails++;
    }
}

int main(void)
{
    int n;

    n = tr_shops_count();
    check(n == TR_SHOPS_COUNT, "count matches header");
    check(n > 0, "count positive");
    check(strcmp(tr_shops_dump_sha256(), TR_SHOPS_DUMP_SHA256) == 0, "sha256 accessor");
    check(strlen(TR_SHOPS_DUMP_SHA256) == 64, "sha256 hex length");
    check(tr_shops_row_ok(0) == 1, "row 0 ok");
    check(tr_shops_row_ok(n - 1) == 1, "last row ok");
    check(tr_shops_row_ok(-1) == 0, "negative row closed");
    check(tr_shops_row_ok(n) == 0, "count row closed");
    check(tr_shops_condition_fields_count(-1) == 0, "oob list count closed");
    check(tr_shops_condition_fields_at(-1, 0) == NULL, "oob string at closed");
    check(tr_shops_condition_names_at(0, 9999) == NULL, "oob name slot closed");
    check(tr_shops_npc_type(-1) == 0, "oob npc_type closed");
    check(tr_shops_full_name(-1) == NULL, "oob full_name closed");
    check(tr_shops_shop_name(-1) == NULL, "oob shop_name closed");
    check(tr_shops_items_count(-1) == 0, "oob items count closed");
    check(tr_shops_items_type(0, 9999) == 0, "oob item slot closed");
    check(tr_shops_items_shop_custom_price_is_null(-1, 0) == 1, "oob price null closed");
    check(tr_shops_entries_count(-1) == 0, "oob entries count closed");
    check(tr_shops_entries_type(0, 9999) == 0, "oob entry type closed");
    check(tr_shops_entries_condition_names_count(-1, 0) == 0, "oob entry names count closed");
    check(tr_shops_entries_condition_names_at(0, 0, 9999) == NULL, "oob entry name closed");
    check(tr_shops_entries_conditions_met_is_present(-1, 0) == 0, "oob present closed");
    check(tr_shops_entries_conditions_met(-1, 0) == 0, "oob conditions_met closed");

    if (g_fails != 0)
        return 1;
    printf("PASS tables_shops_test count=%d\n", n);
    return 0;
}
