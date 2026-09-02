#include "terraria/tables/npc_drops.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

static void json_string(const char *s)
{
    const unsigned char *p;

    putchar('"');
    if (s == NULL) {
        putchar('"');
        return;
    }
    for (p = (const unsigned char *)s; *p != 0; p++) {
        unsigned char c = *p;
        if (c == '"' || c == '\\') {
            putchar('\\');
            putchar((char)c);
        } else if (c == '\n') {
            fputs("\\n", stdout);
        } else if (c == '\r') {
            fputs("\\r", stdout);
        } else if (c == '\t') {
            fputs("\\t", stdout);
        } else if (c < 0x20) {
            printf("\\u%04x", (unsigned)c);
        } else {
            putchar((char)c);
        }
    }
    putchar('"');
}

static void json_bool(int v)
{
    fputs(v ? "true" : "false", stdout);
}

static void json_i32(int32_t v)
{
    printf("%" PRId32, v);
}

static void fail_dump(const char *msg, int value)
{
    fprintf(stderr, "FAIL tables_npc_drops_dump %s %d\n", msg, value);
    exit(1);
}

static void print_condition(int rule, int dummy)
{
    putchar('{');
    fputs("\"class\":", stdout);
    if (dummy)
        json_string(tr_npc_drops_rule_dummy_condition_class(rule));
    else
        json_string(tr_npc_drops_rule_condition_class(rule));
    fputs(",\"description\":", stdout);
    if (dummy)
        json_string(tr_npc_drops_rule_dummy_condition_description(rule));
    else
        json_string(tr_npc_drops_rule_condition_description(rule));
    if (dummy ? tr_npc_drops_rule_dummy_condition_has_needed_name(rule)
              : tr_npc_drops_rule_condition_has_needed_name(rule)) {
        fputs(",\"needed_name\":", stdout);
        json_string(dummy ? tr_npc_drops_rule_dummy_condition_needed_name(rule)
                          : tr_npc_drops_rule_condition_needed_name(rule));
    }
    if (dummy ? tr_npc_drops_rule_dummy_condition_has_needed_wave(rule)
              : tr_npc_drops_rule_condition_has_needed_wave(rule)) {
        fputs(",\"needed_wave\":", stdout);
        json_i32(dummy ? tr_npc_drops_rule_dummy_condition_needed_wave(rule)
                       : tr_npc_drops_rule_condition_needed_wave(rule));
    }
    putchar('}');
}

static void print_rule(int rule);

static void print_rule(int rule)
{
    int k;
    int first;
    int i;
    int n;
    int32_t child;

    if (!tr_npc_drops_rule_ok(rule))
        fail_dump("bad rule", rule);

    putchar('{');
    first = 1;
    for (k = 0; k < TR_NPC_DROPS_K_COUNT; k++) {
        if (!tr_npc_drops_rule_has(rule, k))
            continue;
        if (!first)
            putchar(',');
        first = 0;
        json_string(tr_npc_drops_known_key_at(k));
        putchar(':');
        switch (k) {
        case TR_NPC_DROPS_K_AMOUNT_DROPPED_MAXIMUM:
            json_i32(tr_npc_drops_rule_amount_dropped_maximum(rule));
            break;
        case TR_NPC_DROPS_K_AMOUNT_DROPPED_MINIMUM:
            json_i32(tr_npc_drops_rule_amount_dropped_minimum(rule));
            break;
        case TR_NPC_DROPS_K_BONUS_MAX_DROPS_PER_CHUNK_PER_PLAYER:
            json_i32(tr_npc_drops_rule_bonus_max_drops_per_chunk_per_player(rule));
            break;
        case TR_NPC_DROPS_K_BONUS_MIN_DROPS_PER_CHUNK_PER_PLAYER:
            json_i32(tr_npc_drops_rule_bonus_min_drops_per_chunk_per_player(rule));
            break;
        case TR_NPC_DROPS_K_CHAINED:
            n = tr_npc_drops_rule_chained_count(rule);
            putchar('[');
            for (i = 0; i < n; i++) {
                if (i > 0)
                    putchar(',');
                fputs("{\"hide_loot_report\":", stdout);
                json_bool(tr_npc_drops_rule_chained_hide_loot_report(rule, i));
                fputs(",\"kind\":", stdout);
                json_string(tr_npc_drops_rule_chained_kind(rule, i));
                fputs(",\"rule\":", stdout);
                child = tr_npc_drops_rule_chained_rule(rule, i);
                print_rule((int)child);
                putchar('}');
            }
            putchar(']');
            break;
        case TR_NPC_DROPS_K_CHANCE_DENOMINATOR:
            json_i32(tr_npc_drops_rule_chance_denominator(rule));
            break;
        case TR_NPC_DROPS_K_CHANCE_NUMERATOR:
            json_i32(tr_npc_drops_rule_chance_numerator(rule));
            break;
        case TR_NPC_DROPS_K_CLASS:
            json_string(tr_npc_drops_rule_class(rule));
            break;
        case TR_NPC_DROPS_K_CONDITION:
            if (tr_npc_drops_rule_condition_is_null(rule))
                fputs("null", stdout);
            else
                print_condition(rule, 0);
            break;
        case TR_NPC_DROPS_K_CYCLE:
            json_bool(tr_npc_drops_rule_cycle(rule));
            break;
        case TR_NPC_DROPS_K_DROP_COUNT:
            json_i32(tr_npc_drops_rule_drop_count(rule));
            break;
        case TR_NPC_DROPS_K_DROP_IDS:
            n = tr_npc_drops_rule_drop_ids_count(rule);
            putchar('[');
            for (i = 0; i < n; i++) {
                if (i > 0)
                    putchar(',');
                json_i32(tr_npc_drops_rule_drop_ids_at(rule, i));
            }
            putchar(']');
            break;
        case TR_NPC_DROPS_K_DUMMY_CONDITION:
            print_condition(rule, 1);
            break;
        case TR_NPC_DROPS_K_ITEM_ID:
            json_i32(tr_npc_drops_rule_item_id(rule));
            break;
        case TR_NPC_DROPS_K_MAXIMUM_ITEM_DROPS_COUNT:
            json_i32(tr_npc_drops_rule_maximum_item_drops_count(rule));
            break;
        case TR_NPC_DROPS_K_MAXIMUM_STACK_PER_CHUNK_BASE:
            json_i32(tr_npc_drops_rule_maximum_stack_per_chunk_base(rule));
            break;
        case TR_NPC_DROPS_K_MINIMUM_ITEM_DROPS_COUNT:
            json_i32(tr_npc_drops_rule_minimum_item_drops_count(rule));
            break;
        case TR_NPC_DROPS_K_MINIMUM_STACK_PER_CHUNK_BASE:
            json_i32(tr_npc_drops_rule_minimum_stack_per_chunk_base(rule));
            break;
        case TR_NPC_DROPS_K_OPTIONS:
            n = tr_npc_drops_rule_options_count(rule);
            putchar('[');
            for (i = 0; i < n; i++) {
                if (i > 0)
                    putchar(',');
                child = tr_npc_drops_rule_options_at(rule, i);
                print_rule((int)child);
            }
            putchar(']');
            break;
        case TR_NPC_DROPS_K_PARAMETERS:
            child = tr_npc_drops_rule_parameters(rule);
            print_rule((int)child);
            break;
        case TR_NPC_DROPS_K_RULE_FOR_DEFAULT:
            child = tr_npc_drops_rule_rule_for_default(rule);
            print_rule((int)child);
            break;
        case TR_NPC_DROPS_K_RULE_FOR_EXPERT_MODE:
            child = tr_npc_drops_rule_rule_for_expert_mode(rule);
            print_rule((int)child);
            break;
        case TR_NPC_DROPS_K_RULE_FOR_EXPERTMODE:
            child = tr_npc_drops_rule_rule_for_expertmode(rule);
            print_rule((int)child);
            break;
        case TR_NPC_DROPS_K_RULE_FOR_MASTER_MODE:
            child = tr_npc_drops_rule_rule_for_master_mode(rule);
            print_rule((int)child);
            break;
        case TR_NPC_DROPS_K_RULE_FOR_NORMAL_MODE:
            child = tr_npc_drops_rule_rule_for_normal_mode(rule);
            print_rule((int)child);
            break;
        case TR_NPC_DROPS_K_TIMES_TO_ROLL:
            json_i32(tr_npc_drops_rule_times_to_roll(rule));
            break;
        default:
            fail_dump("unhandled key", k);
        }
    }
    putchar('}');
}

static void print_row(int row)
{
    int i;
    int n;
    int32_t rule;

    putchar('{');
    fputs("\"id\":", stdout);
    json_i32(tr_npc_drops_id(row));
    fputs(",\"rules\":[", stdout);
    n = tr_npc_drops_rules_count(row);
    for (i = 0; i < n; i++) {
        if (i > 0)
            putchar(',');
        rule = tr_npc_drops_rules_at(row, i);
        print_rule((int)rule);
    }
    fputs("]}", stdout);
}

int main(void)
{
    int n;
    int i;

    n = tr_npc_drops_count();
    if (n != TR_NPC_DROPS_COUNT || n < 0)
        fail_dump("count", n);
    if (tr_npc_drops_rule_count() != TR_NPC_DROPS_RULE_COUNT)
        fail_dump("rule_count", tr_npc_drops_rule_count());
    if (tr_npc_drops_known_key_count() != TR_NPC_DROPS_K_COUNT)
        fail_dump("key_count", tr_npc_drops_known_key_count());
    for (i = 0; i < n; i++) {
        if (!tr_npc_drops_row_ok(i))
            fail_dump("row_ok", i);
        print_row(i);
        putchar('\n');
    }
    if (fflush(stdout) != 0)
        return 1;
    return 0;
}
