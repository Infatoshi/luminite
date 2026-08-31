// Dump a seeded worldgen checkpoint hash.
// Usage: worldgen_pass_dump <seed> <last-pass-index> <width> <height>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "terraria/world.h"
#include "terraria/worldgen.h"

int main(int argc, char **argv) {
    if (argc != 5) {
        fprintf(stderr, "usage: %s <seed> <last-pass-index> <width> <height>\n", argv[0]);
        return 2;
    }
    int32_t seed = (int32_t)strtol(argv[1], NULL, 10);
    int32_t last_pass_index = (int32_t)strtol(argv[2], NULL, 10);
    int32_t width = (int32_t)strtol(argv[3], NULL, 10);
    int32_t height = (int32_t)strtol(argv[4], NULL, 10);

    tr_world_t world;
    if (tr_world_alloc(&world, width, height) != 0) {
        fprintf(stderr, "alloc failed\n");
        return 1;
    }

    tr_worldgen_run_passes(&world, seed, last_pass_index);
    char hex[17];
    tr_world_hash(&world, hex);
    printf("%s\n", hex);

    tr_world_free(&world);
    return 0;
}
