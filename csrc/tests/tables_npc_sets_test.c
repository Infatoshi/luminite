#include "terraria/tables/npc_sets.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
    int32_t n = tr_npc_sets_count();
    int32_t last;

    if (n != TR_NPC_SETS_COUNT) {
        printf("FAIL tables_npc_sets_test count %d want %d\n", (int)n, (int)TR_NPC_SETS_COUNT);
        return 1;
    }
    if (strcmp(tr_npc_sets_dump_sha256(), TR_NPC_SETS_DUMP_SHA256) != 0) {
        printf("FAIL tables_npc_sets_test sha256\n");
        return 1;
    }
    if (n <= 0) {
        printf("FAIL tables_npc_sets_test empty\n");
        return 1;
    }
    last = n - 1;
    if (tr_npc_sets_id(-1) != 0 || tr_npc_sets_id(n) != 0) {
        printf("FAIL tables_npc_sets_test oob id\n");
        return 1;
    }
    if (tr_npc_sets_id(0) != 0 || tr_npc_sets_id(last) != last) {
        printf("FAIL tables_npc_sets_test id column\n");
        return 1;
    }
    if (tr_npc_sets_all_npcs(-1) != 0 || tr_npc_sets_all_npcs(n) != 0) {
        printf("FAIL tables_npc_sets_test oob all_npcs\n");
        return 1;
    }
    if (tr_npc_sets_npcbestiary_draw_offset_is_null(-1) != 1) {
        printf("FAIL tables_npc_sets_test oob object\n");
        return 1;
    }
    if (tr_npc_sets_main_npc_life_bytes_is_null(0) != 1) {
        printf("FAIL tables_npc_sets_test life_bytes null\n");
        return 1;
    }
    printf("PASS tables_npc_sets_test count=%d\n", (int)n);
    return 0;
}
