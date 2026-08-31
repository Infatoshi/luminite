// Reference dumper for UnifiedRandom parity. Usage: unified_random_dump <seed> <ticks>
//
// Each tick exercises the full UnifiedRandom API surface in a deterministic order:
//   next, next_max(100), next_range(-50, 50), next_double, peek, next_bytes(8)
//
// Output: 6 lines per tick, "OP VALUE", with deterministic formatting:
//   - integers as decimal
//   - doubles as 17-significant-figure round-trippable %.17g
//   - bytes as 16 hex chars
//
// The C# oracle in cs/runner/ ("unified <seed> <ticks>" subcommand) emits the
// same lines for the same seed. parity/compare/unified_random_parity.py diffs.

#include <stdio.h>
#include <stdlib.h>
#include "terraria/unified_random.h"

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s <seed> <ticks>\n", argv[0]);
        return 2;
    }
    int32_t seed  = (int32_t)strtol(argv[1], NULL, 10);
    int32_t ticks = (int32_t)strtol(argv[2], NULL, 10);

    tr_unified_random_t u;
    tr_urand_init(&u, seed);

    uint8_t buf[8];
    for (int32_t t = 0; t < ticks; t++) {
        printf("next %d\n",            tr_urand_next(&u));
        printf("next_max %d\n",        tr_urand_next_max(&u, 100));
        printf("next_range %d\n",      tr_urand_next_range(&u, -50, 50));
        printf("next_double %.17g\n",  tr_urand_next_double(&u));
        printf("peek %d\n",            tr_urand_peek(&u));
        tr_urand_next_bytes(&u, buf, sizeof(buf));
        printf("next_bytes %02x%02x%02x%02x%02x%02x%02x%02x\n",
               buf[0], buf[1], buf[2], buf[3], buf[4], buf[5], buf[6], buf[7]);
    }
    return 0;
}
