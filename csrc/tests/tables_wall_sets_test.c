#include "terraria/tables/wall_sets.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
    int32_t n = tr_wall_sets_count();
    int32_t last;

    if (n != TR_WALL_SETS_COUNT) {
        printf("FAIL tables_wall_sets_test count %d want %d\n", (int)n, (int)TR_WALL_SETS_COUNT);
        return 1;
    }
    if (strcmp(tr_wall_sets_dump_sha256(), TR_WALL_SETS_DUMP_SHA256) != 0) {
        printf("FAIL tables_wall_sets_test sha256\n");
        return 1;
    }
    if (n <= 0) {
        printf("FAIL tables_wall_sets_test empty\n");
        return 1;
    }
    last = n - 1;
    if (tr_wall_sets_id(-1) != 0 || tr_wall_sets_id(n) != 0) {
        printf("FAIL tables_wall_sets_test oob id\n");
        return 1;
    }
    if (tr_wall_sets_id(0) != 0 || tr_wall_sets_id(last) != last) {
        printf("FAIL tables_wall_sets_test id column\n");
        return 1;
    }
    if (tr_wall_sets_main_wall_house(-1) != 0 || tr_wall_sets_main_wall_house(n) != 0) {
        printf("FAIL tables_wall_sets_test oob house\n");
        return 1;
    }
    printf("PASS tables_wall_sets_test count=%d\n", (int)n);
    return 0;
}
