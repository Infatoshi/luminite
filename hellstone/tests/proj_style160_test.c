#include <stdio.h>

#include "terraria/projectile/projectile.h"
#include "terraria/tick_driver.h"

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

int main(void)
{
    static const int32_t types[] = {
        766, 767, 768, 769, 770, 771,
        822, 823, 824, 826, 827, 828, 829, 830,
        838, 839, 840, 843, 844, 845, 846, 850, 852, 853
    };
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    size_t i;
    int rc;

    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        check(tr_projectile_style160_supported_type(types[i]), "census type");
    check(!tr_projectile_style160_supported_type(0), "type 0 closed");
    check(!tr_projectile_style160_supported_type(1), "arrow closed");
    check(!tr_projectile_style160_supported_type(761), "paper plane closed");
    check(!tr_projectile_style160_supported_type(825), "type 825 closed");
    check(!tr_projectile_style160_supported_type(831), "type 831 closed");
    check(!tr_projectile_style160_supported_type(851), "type 851 closed");
    check(!tr_projectile_style160_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style160_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style160_test types=24\n");
    return 0;
}
