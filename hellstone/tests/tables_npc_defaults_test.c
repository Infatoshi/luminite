#include "terraria/tables/npc_defaults.h"

#include <stdio.h>
#include <string.h>

static int g_fails;

static void fail(const char *msg)
{
    fprintf(stderr, "FAIL npc_defaults %s\n", msg);
    g_fails++;
}

int main(void)
{
    if (tr_npc_defaults_row_count() != (uint32_t)TR_NPC_DEFAULTS_ROW_COUNT)
        fail("row_count");
    if (tr_npc_defaults_id_min() != TR_NPC_DEFAULTS_ID_MIN)
        fail("id_min");
    if (tr_npc_defaults_id_max() != TR_NPC_DEFAULTS_ID_MAX)
        fail("id_max");
    if (tr_npc_defaults_index(TR_NPC_DEFAULTS_ID_MIN) != 0)
        fail("index min");
    if (tr_npc_defaults_index(TR_NPC_DEFAULTS_ID_MAX) != TR_NPC_DEFAULTS_ROW_COUNT - 1)
        fail("index max");
    if (tr_npc_defaults_index(TR_NPC_DEFAULTS_ID_MIN - 1) != -1)
        fail("unknown low id");
    if (tr_npc_defaults_index(TR_NPC_DEFAULTS_ID_MAX + 1) != -1)
        fail("unknown high id");
    if (tr_npc_defaults_id_at(0) != TR_NPC_DEFAULTS_ID_MIN)
        fail("id_at 0");
    if (tr_npc_defaults_id_at((uint32_t)TR_NPC_DEFAULTS_ROW_COUNT - 1u) != TR_NPC_DEFAULTS_ID_MAX)
        fail("id_at last");
    if (strcmp(tr_npc_defaults_dump_sha256(), TR_NPC_DEFAULTS_DUMP_SHA256) != 0)
        fail("sha256");
    if (g_fails != 0)
        return 1;
    printf("PASS npc_defaults identity rows=%u\n", tr_npc_defaults_row_count());
    return 0;
}
