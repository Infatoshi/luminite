// Reference dumper for parity testing. Usage: random_dump <seed> <count>
// Emits one decimal int32 per line from tr_random_next() N times. The C# oracle
// runner produces the same format from System.Random.Next().
#include <stdio.h>
#include <stdlib.h>
#include "terraria/random.h"

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s <seed> <count>\n", argv[0]);
        return 2;
    }
    int32_t seed  = (int32_t)strtol(argv[1], NULL, 10);
    int32_t count = (int32_t)strtol(argv[2], NULL, 10);

    tr_random_t r;
    tr_random_init(&r, seed);
    for (int32_t i = 0; i < count; i++) printf("%d\n", tr_random_next(&r));
    return 0;
}
