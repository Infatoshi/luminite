#include "terraria/tables/npc_drops.h"

#include <stdio.h>
#include <string.h>

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL tables_npc_drops_test %s\n", name);
        g_fails++;
    }
}

int main(void)
{
    int n;
    int32_t rule;
    int nchild;

    n = tr_npc_drops_count();
    check(n == TR_NPC_DROPS_COUNT, "count matches header");
    check(n > 0, "count positive");
    check(tr_npc_drops_rule_count() == TR_NPC_DROPS_RULE_COUNT, "rule count matches header");
    check(tr_npc_drops_rule_count() > 0, "rule count positive");
    check(strcmp(tr_npc_drops_dump_sha256(), TR_NPC_DROPS_DUMP_SHA256) == 0, "sha256 accessor");
    check(strlen(TR_NPC_DROPS_DUMP_SHA256) == 64, "sha256 hex length");
    check(tr_npc_drops_known_key_count() == TR_NPC_DROPS_K_COUNT, "known key count");
    check(tr_npc_drops_known_key_at(-1) == NULL, "known key oob closed");
    check(tr_npc_drops_known_key_at(TR_NPC_DROPS_K_COUNT) == NULL, "known key count closed");
    check(tr_npc_drops_row_ok(0) == 1, "row 0 ok");
    check(tr_npc_drops_row_ok(n - 1) == 1, "last row ok");
    check(tr_npc_drops_row_ok(-1) == 0, "negative row closed");
    check(tr_npc_drops_row_ok(n) == 0, "count row closed");
    check(tr_npc_drops_rule_ok(-1) == 0, "negative rule closed");
    check(tr_npc_drops_rule_ok(tr_npc_drops_rule_count()) == 0, "rule count closed");
    check(tr_npc_drops_id(-1) == 0, "oob id closed");
    check(tr_npc_drops_rules_count(-1) == 0, "oob rules count closed");
    check(tr_npc_drops_rules_at(-1, 0) == -1, "oob rules at closed");
    check(tr_npc_drops_rule_parent(-1) == -1, "oob parent closed");
    check(tr_npc_drops_rule_child_at(-1, 0) == -1, "oob child closed");
    check(tr_npc_drops_rule_has(-1, TR_NPC_DROPS_K_CLASS) == 0, "oob has closed");
    check(tr_npc_drops_rule_class(-1) == NULL, "oob class closed");
    check(tr_npc_drops_rule_item_id(-1) == 0, "oob item_id closed");
    check(tr_npc_drops_rule_chained_count(-1) == 0, "oob chained count closed");
    check(tr_npc_drops_rule_chained_rule(-1, 0) == -1, "oob chained rule closed");
    check(tr_npc_drops_rule_options_at(-1, 0) == -1, "oob options closed");
    check(tr_npc_drops_rule_parameters(-1) == -1, "oob parameters closed");
    check(tr_npc_drops_rule_condition_is_null(-1) == 1, "oob condition null closed");
    check(tr_npc_drops_rule_condition_class(-1) == NULL, "oob condition class closed");

    check(tr_npc_drops_rules_count(0) > 0, "row 0 has rules");
    rule = tr_npc_drops_rules_at(0, 0);
    check(tr_npc_drops_rule_ok((int)rule) == 1, "row 0 root ok");
    check(tr_npc_drops_rule_parent((int)rule) == -1, "root parent is -1");
    check(tr_npc_drops_rule_has((int)rule, TR_NPC_DROPS_K_CLASS) == 1, "root has class");
    check(tr_npc_drops_rule_class((int)rule) != NULL, "root class non-null");
    nchild = tr_npc_drops_rule_children_count((int)rule);
    check(nchild >= 0, "children count non-negative");
    if (nchild > 0)
        check(tr_npc_drops_rule_ok((int)tr_npc_drops_rule_child_at((int)rule, 0)) == 1, "child 0 ok");
    check(tr_npc_drops_rule_child_at((int)rule, nchild) == -1, "child oob closed");

    if (g_fails != 0)
        return 1;
    printf("PASS tables_npc_drops_test count=%d rules=%d\n", n, tr_npc_drops_rule_count());
    return 0;
}
