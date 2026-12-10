#include "terraria/tables/item_sets.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
    int32_t n = tr_item_sets_count();
    int32_t last;

    if (n != TR_ITEM_SETS_COUNT) {
        printf("FAIL tables_item_sets_test count %d want %d\n", (int)n, (int)TR_ITEM_SETS_COUNT);
        return 1;
    }
    if (n != 5456) {
        printf("FAIL tables_item_sets_test count %d want 5456\n", (int)n);
        return 1;
    }
    if (strcmp(tr_item_sets_dump_sha256(), TR_ITEM_SETS_DUMP_SHA256) != 0) {
        printf("FAIL tables_item_sets_test sha256\n");
        return 1;
    }
    if (strcmp(tr_item_sets_dump_sha256(),
               "17aaecade0ea10579372c42117f2d88639585d476ca525d771714e2e9a6ddfad") != 0) {
        printf("FAIL tables_item_sets_test dump sha256 identity\n");
        return 1;
    }
    last = n - 1;
    if (tr_item_sets_id(-1) != 0 || tr_item_sets_id(n) != 0) {
        printf("FAIL tables_item_sets_test oob id\n");
        return 1;
    }
    if (tr_item_sets_id(0) != 0 || tr_item_sets_id(last) != last) {
        printf("FAIL tables_item_sets_test id column\n");
        return 1;
    }
    if (tr_item_sets_yoyo(-1) != 0 || tr_item_sets_yoyo(n) != 0) {
        printf("FAIL tables_item_sets_test oob yoyo\n");
        return 1;
    }
    if (tr_item_sets_geode_drops_is_null(-1) != 1 || tr_item_sets_geode_drops_is_null(n) != 1) {
        printf("FAIL tables_item_sets_test oob object\n");
        return 1;
    }
    if (tr_item_sets_can_be_quickused_on_gamepad_is_null(-1) != 1) {
        printf("FAIL tables_item_sets_test oob nbool\n");
        return 1;
    }
    if (tr_item_sets_crafting_recipe_indices_count(-1) != 0 ||
        tr_item_sets_crafting_recipe_indices_at(0, -1) != 0) {
        printf("FAIL tables_item_sets_test oob list\n");
        return 1;
    }
    printf("PASS tables_item_sets_test count=%d\n", (int)n);
    return 0;
}
