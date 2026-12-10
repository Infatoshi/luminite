#include "terraria/tables/buff.h"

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
    expect_true(tr_buff_row_count() == TR_BUFF_ROW_COUNT, "row_count macro");
    expect_true(TR_BUFF_ROW_COUNT == 355, "row_count 355");
    expect_true(strlen(tr_buff_dump_sha256()) == 64, "sha256 length");
    expect_true(strcmp(tr_buff_dump_sha256(), TR_BUFF_DUMP_SHA256) == 0, "sha256 accessor");
    expect_true(tr_buff_find(-1) == -1, "unknown id -1");
    expect_true(tr_buff_find(355) == -1, "unknown id 355");
    expect_true(tr_buff_find(0) == 0, "id 0");
    expect_true(tr_buff_id(0) == 0, "row 0 id");
    expect_true(tr_buff_id(354) == 354, "row 354 id");
    expect_true(tr_buff_str(0) != NULL, "string table");
    if (g_fail)
        return 1;
    puts("PASS tables_buff");
    return 0;
}
