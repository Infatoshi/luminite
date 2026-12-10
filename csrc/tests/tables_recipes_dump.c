#include "terraria/tables/recipes.h"

#include <inttypes.h>
#include <stdio.h>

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

static void print_row(int row)
{
    int i;
    int n;

    putchar('{');

    fputs("\"accepted_groups\":[", stdout);
    n = tr_recipes_accepted_groups_count(row);
    for (i = 0; i < n; i++) {
        if (i > 0)
            putchar(',');
        json_i32(tr_recipes_accepted_groups_at(row, i));
    }
    fputs("],", stdout);

    fputs("\"alchemy\":", stdout);
    json_bool(tr_recipes_alchemy(row));
    putchar(',');

    fputs("\"any_fragment\":", stdout);
    json_bool(tr_recipes_any_fragment(row));
    putchar(',');

    fputs("\"any_iron_bar\":", stdout);
    json_bool(tr_recipes_any_iron_bar(row));
    putchar(',');

    fputs("\"any_pressure_plate\":", stdout);
    json_bool(tr_recipes_any_pressure_plate(row));
    putchar(',');

    fputs("\"any_sand\":", stdout);
    json_bool(tr_recipes_any_sand(row));
    putchar(',');

    fputs("\"any_wood\":", stdout);
    json_bool(tr_recipes_any_wood(row));
    putchar(',');

    fputs("\"condition_names\":[", stdout);
    n = tr_recipes_condition_names_count(row);
    for (i = 0; i < n; i++) {
        if (i > 0)
            putchar(',');
        json_string(tr_recipes_condition_names_at(row, i));
    }
    fputs("],", stdout);

    fputs("\"create_item_stack\":", stdout);
    json_i32(tr_recipes_create_item_stack(row));
    putchar(',');

    fputs("\"create_item_type\":", stdout);
    json_i32(tr_recipes_create_item_type(row));
    putchar(',');

    fputs("\"custom_shimmer_results\":[", stdout);
    n = tr_recipes_custom_shimmer_results_count(row);
    for (i = 0; i < n; i++) {
        if (i > 0)
            putchar(',');
        fputs("{\"stack\":", stdout);
        json_i32(tr_recipes_custom_shimmer_results_stack(row, i));
        fputs(",\"type\":", stdout);
        json_i32(tr_recipes_custom_shimmer_results_type(row, i));
        putchar('}');
    }
    fputs("],", stdout);

    fputs("\"decraft_condition_names\":[", stdout);
    n = tr_recipes_decraft_condition_names_count(row);
    for (i = 0; i < n; i++) {
        if (i > 0)
            putchar(',');
        json_string(tr_recipes_decraft_condition_names_at(row, i));
    }
    fputs("],", stdout);

    fputs("\"disabled\":", stdout);
    json_bool(tr_recipes_disabled(row));
    putchar(',');

    fputs("\"index\":", stdout);
    json_i32(tr_recipes_index(row));
    putchar(',');

    fputs("\"need_graveyard_biome\":", stdout);
    json_bool(tr_recipes_need_graveyard_biome(row));
    putchar(',');

    fputs("\"need_honey\":", stdout);
    json_bool(tr_recipes_need_honey(row));
    putchar(',');

    fputs("\"need_lava\":", stdout);
    json_bool(tr_recipes_need_lava(row));
    putchar(',');

    fputs("\"need_snow_biome\":", stdout);
    json_bool(tr_recipes_need_snow_biome(row));
    putchar(',');

    fputs("\"need_water\":", stdout);
    json_bool(tr_recipes_need_water(row));
    putchar(',');

    fputs("\"not_decraftable\":", stdout);
    json_bool(tr_recipes_not_decraftable(row));
    putchar(',');

    fputs("\"required_item\":[", stdout);
    n = tr_recipes_required_item_count(row);
    for (i = 0; i < n; i++) {
        if (i > 0)
            putchar(',');
        fputs("{\"stack\":", stdout);
        json_i32(tr_recipes_required_item_stack(row, i));
        fputs(",\"type\":", stdout);
        json_i32(tr_recipes_required_item_type(row, i));
        putchar('}');
    }
    fputs("],", stdout);

    fputs("\"required_tile\":[", stdout);
    n = tr_recipes_required_tile_count(row);
    for (i = 0; i < n; i++) {
        if (i > 0)
            putchar(',');
        json_i32(tr_recipes_required_tile_at(row, i));
    }
    fputs("]}", stdout);
}

int main(void)
{
    int n;
    int i;

    n = tr_recipes_count();
    if (n != TR_RECIPES_COUNT || n < 0) {
        fprintf(stderr, "FAIL tables_recipes_dump count=%d\n", n);
        return 1;
    }
    for (i = 0; i < n; i++) {
        if (!tr_recipes_row_ok(i)) {
            fprintf(stderr, "FAIL tables_recipes_dump row_ok %d\n", i);
            return 1;
        }
        print_row(i);
        putchar('\n');
    }
    if (fflush(stdout) != 0)
        return 1;
    return 0;
}
