#include "terraria/tables/recipes.h"

#include <stdio.h>
#include <string.h>

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL tables_recipes_test %s\n", name);
        g_fails++;
    }
}

int main(void)
{
    int n;

    n = tr_recipes_count();
    check(n == TR_RECIPES_COUNT, "count matches header");
    check(n > 0, "count positive");
    check(strcmp(tr_recipes_dump_sha256(), TR_RECIPES_DUMP_SHA256) == 0, "sha256 accessor");
    check(strlen(TR_RECIPES_DUMP_SHA256) == 64, "sha256 hex length");
    check(tr_recipes_row_ok(0) == 1, "row 0 ok");
    check(tr_recipes_row_ok(n - 1) == 1, "last row ok");
    check(tr_recipes_row_ok(-1) == 0, "negative row closed");
    check(tr_recipes_row_ok(n) == 0, "count row closed");
    check(tr_recipes_accepted_groups_count(-1) == 0, "oob list count closed");
    check(tr_recipes_accepted_groups_at(-1, 0) == 0, "oob list at closed");
    check(tr_recipes_condition_names_at(-1, 0) == NULL, "oob string at closed");
    check(tr_recipes_required_item_count(-1) == 0, "oob required_item count closed");
    check(tr_recipes_required_item_type(0, 9999) == 0, "oob required_item slot closed");
    check(tr_recipes_create_item_type(-1) == 0, "oob scalar closed");
    check(tr_recipes_index(-1) == 0, "oob index closed");

    if (g_fails != 0)
        return 1;
    printf("PASS tables_recipes_test count=%d\n", n);
    return 0;
}
