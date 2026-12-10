// Reference dumper for world data-struct parity. Usage: world_empty_dump <width> <height>
//
// Allocates a world, zero-inits every tile, prints the FNV-1a 64-bit hash of the
// tile array. The C# oracle ("world-empty-hash <w> <h>") emits the same hex.
//
// Bit-exact match validates empty-world hashing against the runner oracle.

#include <stdio.h>
#include <stdlib.h>
#include "terraria/world.h"

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s <width> <height>\n", argv[0]);
        return 2;
    }
    int32_t w = (int32_t)strtol(argv[1], NULL, 10);
    int32_t h = (int32_t)strtol(argv[2], NULL, 10);

    tr_world_t world;
    if (tr_world_alloc(&world, w, h) != 0) {
        fprintf(stderr, "alloc failed\n");
        return 1;
    }
    tr_world_clear(&world);

    char hex[17];
    tr_world_hash(&world, hex);
    printf("%s\n", hex);

    tr_world_free(&world);
    return 0;
}
