#include "terraria/tables/prefix.h"

#include <stdio.h>
#include <string.h>

static int g_fail;

static void expect_true(int cond, const char *name)
{
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fail = 1;
    }
}

int main(void)
{
    expect_true(tr_prefix_row_count() == TR_PREFIX_ROW_COUNT, "row_count macro");
    expect_true(TR_PREFIX_ROW_COUNT == 21567, "row_count 21567");
    expect_true(strlen(tr_prefix_dump_sha256()) == 64, "sha256 length");
    expect_true(strcmp(tr_prefix_dump_sha256(), TR_PREFIX_DUMP_SHA256) == 0, "sha256 accessor");
    expect_true(tr_prefix_find(0, 1) == -1, "unknown item 0");
    expect_true(tr_prefix_find(1, 0) == -1, "unknown prefix 0");
    expect_true(tr_prefix_find(1, 1) >= 0, "item 1 prefix 1");
    expect_true(tr_prefix_item_id(tr_prefix_find(1, 1)) == 1, "find item_id");
    expect_true(tr_prefix_prefix_id(tr_prefix_find(1, 1)) == 1, "find prefix_id");
    expect_true(tr_prefix_str(0) != NULL, "string table");
    if (g_fail)
        return 1;
    puts("PASS tables_prefix");
    return 0;
}
