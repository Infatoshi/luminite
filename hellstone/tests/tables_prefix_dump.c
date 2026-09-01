#include "terraria/tables/prefix.h"

#include <inttypes.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_bool(bool v)
{
    fputs(v ? "true" : "false", stdout);
}

static void print_f32_obj(uint32_t bits)
{
    float f;
    char buf[32];
    int prec;
    memcpy(&f, &bits, sizeof(f));
    printf("{\"bits\":\"%08x\",\"value\":", (unsigned)bits);
    for (prec = 1; prec <= 9; prec++) {
        float g;
        uint32_t gb;
        int n = snprintf(buf, sizeof(buf), "%.*g", prec, (double)f);
        if (n < 0 || n >= (int)sizeof(buf))
            continue;
        g = strtof(buf, NULL);
        memcpy(&gb, &g, sizeof(gb));
        if (gb == bits) {
            fputs(buf, stdout);
            putchar('}');
            return;
        }
    }
    snprintf(buf, sizeof(buf), "%.9g", (double)f);
    fputs(buf, stdout);
    putchar('}');
}

static void sep(int *first)
{
    if (!*first)
        putchar(',');
    *first = 0;
}

static void print_diff(int row)
{
    int first = 1;

    putchar('{');
    if (tr_prefix_diff_has_crit(row)) {
        sep(&first);
        printf("\"crit\":%" PRId32, tr_prefix_diff_crit(row));
    }
    if (tr_prefix_diff_has_damage(row)) {
        sep(&first);
        printf("\"damage\":%" PRId32, tr_prefix_diff_damage(row));
    }
    if (tr_prefix_diff_has_knock_back(row)) {
        sep(&first);
        fputs("\"knockBack\":", stdout);
        print_f32_obj(tr_prefix_diff_knock_back_bits(row));
    }
    if (tr_prefix_diff_has_mana(row)) {
        sep(&first);
        printf("\"mana\":%" PRId32, tr_prefix_diff_mana(row));
    }
    if (tr_prefix_diff_has_prefix(row)) {
        sep(&first);
        printf("\"prefix\":%" PRId32, tr_prefix_diff_prefix(row));
    }
    if (tr_prefix_diff_has_rare(row)) {
        sep(&first);
        printf("\"rare\":%" PRId32, tr_prefix_diff_rare(row));
    }
    if (tr_prefix_diff_has_reuse_delay(row)) {
        sep(&first);
        printf("\"reuseDelay\":%" PRId32, tr_prefix_diff_reuse_delay(row));
    }
    if (tr_prefix_diff_has_scale(row)) {
        sep(&first);
        fputs("\"scale\":", stdout);
        print_f32_obj(tr_prefix_diff_scale_bits(row));
    }
    if (tr_prefix_diff_has_shoot_speed(row)) {
        sep(&first);
        fputs("\"shootSpeed\":", stdout);
        print_f32_obj(tr_prefix_diff_shoot_speed_bits(row));
    }
    if (tr_prefix_diff_has_use_animation(row)) {
        sep(&first);
        printf("\"useAnimation\":%" PRId32, tr_prefix_diff_use_animation(row));
    }
    if (tr_prefix_diff_has_use_time(row)) {
        sep(&first);
        printf("\"useTime\":%" PRId32, tr_prefix_diff_use_time(row));
    }
    if (tr_prefix_diff_has_value(row)) {
        sep(&first);
        printf("\"value\":%" PRId32, tr_prefix_diff_value(row));
    }
    putchar('}');
}

static void print_row(int row)
{
    fputs("{\"can_apply_prefix\":", stdout);
    print_bool(tr_prefix_can_apply_prefix(row));
    fputs(",\"diff\":", stdout);
    print_diff(row);
    printf(",\"item_id\":%" PRId32, tr_prefix_item_id(row));
    printf(",\"prefix_id\":%" PRId32, tr_prefix_prefix_id(row));
    fputs(",\"prefix_sets\":{\"ReducedNaturalChance\":", stdout);
    print_bool(tr_prefix_sets_reduced_natural_chance(row));
    fputs("}}", stdout);
    putchar('\n');
}

int main(void)
{
    int n;
    int i;

    setlocale(LC_NUMERIC, "C");
    n = tr_prefix_row_count();
    for (i = 0; i < n; i++)
        print_row(i);
    return 0;
}
