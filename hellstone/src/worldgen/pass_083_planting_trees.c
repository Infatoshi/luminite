/* Pass 83: Planting Trees
 *
 * Oracle: Terraria/WorldGen.cs 12226-12242 (pass delegate),
 * 15731-16125 (GrowEpicTree), 19441-19503 (AddTrees).
 *
 * No heap during execution. Pass execution does not allocate.
 */

#include "terraria/worldgen_pass_083_planting_trees.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_grow_tree.h"

enum {
    SITE_P83_EPIC_X = 12228,
    SITE_P83_EPIC_RAD = 12229
};

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int require_pass(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

int tr_worldgen_pass_083_planting_trees(tr_worldgen_sim_t *sim)
{
    tr_wg_rng_scope("Planting Trees");
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 12228: if (!drunkWorldGen && !Main.tenthAnniversaryWorld) */
    if (!sim->identity.drunk && !sim->identity.tenth_anniversary) {
        int32_t max_x = sim->identity.max_tiles_x;
        int32_t num278;

        /* WorldGen.cs 12229 */
        for (num278 = 0; (double)num278 < (double)max_x * 0.003; num278 = cs_add(num278, 1)) {
            int32_t num279 = tr_rng_next_range(&sim->gen_rand, 50, cs_sub(max_x, 50), SITE_P83_EPIC_X);
            int32_t num280 = tr_rng_next_range(&sim->gen_rand, 25, 50, SITE_P83_EPIC_RAD);
            int32_t num281;
            int32_t x_end = cs_add(num279, num280);

            for (num281 = cs_sub(num279, num280); num281 < x_end; num281 = cs_add(num281, 1)) {
                int32_t num282;

                /* WorldGen.cs 12234 */
                for (num282 = 20; (double)num282 < sim->main_world_surface; num282 = cs_add(num282, 1)) {
                    int grown = 0;

                    rc = tr_worldgen_grow_epic_tree(sim, num281, num282, &grown);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }

    /* WorldGen.cs 12241: AddTrees() */
    rc = tr_worldgen_add_trees(sim, 0);
    if (rc != TR_WG_OK)
        return rc;

    return TR_WG_OK;
}
