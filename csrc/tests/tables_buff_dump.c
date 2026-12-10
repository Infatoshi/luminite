#include "terraria/tables/buff.h"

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

static void print_row(int row)
{
    int i;
    int grant_n;

    putchar('{');

    fputs("\"BuffID.Sets.BasicMountData\":", stdout);
    if (tr_buff_sets_basic_mount_data_is_null(row)) {
        fputs("null", stdout);
    } else {
        fputs("{\"faceLeft\":", stdout);
        print_bool(tr_buff_sets_basic_mount_data_face_left(row));
        printf(",\"mountID\":%" PRId32 "}", tr_buff_sets_basic_mount_data_mount_id(row));
    }

    fputs(",\"BuffID.Sets.CanBeRemovedByNetMessage\":", stdout);
    print_bool(tr_buff_sets_can_be_removed_by_net_message(row));

    fputs(",\"BuffID.Sets.GrantImmunityWith\":[", stdout);
    grant_n = tr_buff_sets_grant_immunity_with_count(row);
    for (i = 0; i < grant_n; i++) {
        if (i > 0)
            putchar(',');
        printf("%" PRId32, tr_buff_sets_grant_immunity_with_at(row, i));
    }
    putchar(']');

    fputs(",\"BuffID.Sets.IsAFlaskBuff\":", stdout);
    print_bool(tr_buff_sets_is_a_flask_buff(row));
    fputs(",\"BuffID.Sets.IsATagBuff\":", stdout);
    print_bool(tr_buff_sets_is_a_tag_buff(row));
    fputs(",\"BuffID.Sets.IsFedState\":", stdout);
    print_bool(tr_buff_sets_is_fed_state(row));
    fputs(",\"BuffID.Sets.IsWellFed\":", stdout);
    print_bool(tr_buff_sets_is_well_fed(row));
    fputs(",\"BuffID.Sets.LongerExpertDebuff\":", stdout);
    print_bool(tr_buff_sets_longer_expert_debuff(row));
    fputs(",\"BuffID.Sets.NurseCannotRemoveDebuff\":", stdout);
    print_bool(tr_buff_sets_nurse_cannot_remove_debuff(row));
    fputs(",\"BuffID.Sets.TimeLeftDoesNotDecrease\":", stdout);
    print_bool(tr_buff_sets_time_left_does_not_decrease(row));

    fputs(",\"Main.buffAlpha\":", stdout);
    print_f32_obj(tr_buff_main_buff_alpha_bits(row));
    fputs(",\"Main.buffDoubleApply\":", stdout);
    print_bool(tr_buff_main_buff_double_apply(row));
    fputs(",\"Main.buffNoSave\":", stdout);
    print_bool(tr_buff_main_buff_no_save(row));
    fputs(",\"Main.buffNoTimeDisplay\":", stdout);
    print_bool(tr_buff_main_buff_no_time_display(row));
    fputs(",\"Main.debuff\":", stdout);
    print_bool(tr_buff_main_debuff(row));
    fputs(",\"Main.lightPet\":", stdout);
    print_bool(tr_buff_main_light_pet(row));
    fputs(",\"Main.meleeBuff\":", stdout);
    print_bool(tr_buff_main_melee_buff(row));
    fputs(",\"Main.persistentBuff\":", stdout);
    print_bool(tr_buff_main_persistent_buff(row));
    fputs(",\"Main.pvpBuff\":", stdout);
    print_bool(tr_buff_main_pvp_buff(row));
    fputs(",\"Main.vanityPet\":", stdout);
    print_bool(tr_buff_main_vanity_pet(row));
    printf(",\"id\":%" PRId32, tr_buff_id(row));
    putchar('}');
    putchar('\n');
}

int main(void)
{
    int n;
    int i;

    setlocale(LC_NUMERIC, "C");
    n = tr_buff_row_count();
    for (i = 0; i < n; i++)
        print_row(i);
    return 0;
}
