#include <stdio.h>
#include <string.h>

#include "terraria/tables/projectile_defaults.h"

static int g_fails;

static void check_i32(int32_t got, int32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got, (int)want);
        g_fails++;
    }
}

static void check_true(int cond, const char *name)
{
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

int main(void)
{
    int32_t id;
    int32_t n;

    n = tr_projectile_defaults_count();
    check_i32(n, TR_PROJECTILE_DEFAULTS_COUNT, "count");
    check_true(n == 1022, "ProjectileID.Count");
    check_true(
        strcmp(tr_projectile_defaults_dump_sha256(), TR_PROJECTILE_DEFAULTS_DUMP_SHA256) == 0,
        "sha256 macro"
    );
    check_true(tr_projectile_defaults_contains(0) != 0, "contains 0");
    check_true(tr_projectile_defaults_contains(n - 1) != 0, "contains last");
    check_true(tr_projectile_defaults_contains(-1) == 0, "contains -1");
    check_true(tr_projectile_defaults_contains(n) == 0, "contains count");

    for (id = 0; id < n; id++) {
        if (tr_projectile_defaults_id(id) != id) {
            fprintf(stderr, "FAIL id[%d]\n", (int)id);
            g_fails++;
            break;
        }
        if (tr_projectile_defaults_type(id) != id) {
            fprintf(stderr, "FAIL type[%d]\n", (int)id);
            g_fails++;
            break;
        }
    }

    if (g_fails != 0)
        return 1;
    printf("PASS tables_projectile_defaults_test count=%d\n", (int)n);
    return 0;
}
