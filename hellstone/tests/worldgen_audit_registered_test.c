#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/worldgen_clean_up_dirt.h"
#include "terraria/worldgen_dirt_rock_wall.h"
#include "terraria/worldgen_dirty_rock.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_046_wet_jungle.h"
#include "terraria/worldgen_wood_tree_walls.h"

#define CHECK(expr)                                                            \
    do {                                                                       \
        if (!(expr)) {                                                         \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr);    \
            return 1;                                                          \
        }                                                                      \
    } while (0)

/*
 * Oracle pass lambdas (read-only tModLoader decompile):
 * /home/infatoshi/dev/luminite/cs/tModLoader/src/tModLoader/Terraria/WorldGen.cs
 *   9117  AddGenerationPass("Clean Up Dirt", ...)
 *   9232  AddGenerationPass("Dirt Rock Wall Runner", ...)
 *   9369  AddGenerationPass("Wood Tree Walls", ...)
 *   9431  AddGenerationPass("Wet Jungle", ...)
 * Helper DirtyRockRunner is WorldGen.cs:57023, used only by pass 42.
 * This test checks driver registration. It does not prove fixture parity.
 */
int main(void)
{
    size_t count = 0;
    const tr_worldgen_pass_info_t *table = tr_worldgen_pass_table(&count);

    CHECK(count == 107);
    CHECK(table != NULL);

    CHECK(tr_worldgen_pass_supported(40) == 1);
    CHECK(tr_worldgen_pass_supported(42) == 1);
    CHECK(tr_worldgen_pass_supported(44) == 1);
    CHECK(tr_worldgen_pass_supported(46) == 1);
    CHECK(tr_worldgen_pass_supported(30) == 1);
    CHECK(tr_worldgen_pass_supported(41) == 1);
    CHECK(tr_worldgen_pass_supported(43) == 0);
    CHECK(tr_worldgen_pass_supported(45) == 1);
    CHECK(tr_worldgen_pass_supported(47) == 1);
    CHECK(tr_worldgen_pass_supported(49) == 1);

    CHECK(table[40].id == 40);
    CHECK(strcmp(table[40].name, "Clean Up Dirt") == 0);
    CHECK(table[40].fn == tr_worldgen_pass_clean_up_dirt);

    CHECK(table[42].id == 42);
    CHECK(strcmp(table[42].name, "Dirt Rock Wall Runner") == 0);
    CHECK(table[42].fn == tr_worldgen_dirt_rock_wall_runner);

    CHECK(table[44].id == 44);
    CHECK(strcmp(table[44].name, "Wood Tree Walls") == 0);
    CHECK(table[44].fn == tr_worldgen_wood_tree_walls);

    CHECK(table[46].id == 46);
    CHECK(strcmp(table[46].name, "Wet Jungle") == 0);
    CHECK(table[46].fn == tr_worldgen_pass_wet_jungle);

    CHECK(tr_worldgen_pass_info(40) == &table[40]);
    CHECK(tr_worldgen_pass_info(42) == &table[42]);
    CHECK(tr_worldgen_pass_info(44) == &table[44]);
    CHECK(tr_worldgen_pass_info(46) == &table[46]);

    (void)tr_worldgen_dirty_rock_runner;
    printf("PASS audit_registered driver 40,42,44,46\n");
    return 0;
}
