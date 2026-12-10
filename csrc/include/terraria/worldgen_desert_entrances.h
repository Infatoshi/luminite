/* Pass-20 Full Desert entrances and DesertBiome assembly.
 * Oracle: ChambersEntrance.Place, AnthillEntrance.Place,
 * LarvaHoleEntrance.Place, PitEntrance.Place, DesertBiome.Place,
 * ExportDescriptionToEngine, CleanupArea, StructureMap.AddStructure.
 * ChanceOfEntrance is Configuration.json 0.5, not the 0.3333 field default.
 * ShapeData uses A1 slots. These helpers do not allocate. */

#ifndef TERRARIA_WORLDGEN_DESERT_ENTRANCES_H
#define TERRARIA_WORLDGEN_DESERT_ENTRANCES_H

#include "terraria/worldgen_desert.h"

enum {
    TR_DESERT_ENTRANCE_CHAMBERS = 0,
    TR_DESERT_ENTRANCE_ANTHILL = 1,
    TR_DESERT_ENTRANCE_LARVA_HOLE = 2,
    TR_DESERT_ENTRANCE_PIT = 3,
    TR_DESERT_SHAPE_SLOT_PRIMARY = 0,
    TR_DESERT_SHAPE_SLOT_SECONDARY = 1,
    TR_DESERT_WALL_SANDSTONE = 187,
    TR_DESERT_TILE_HARDENED_SAND = 397,
    TR_DESERT_STRUCTURE_PADDING = 10,
    TR_DESERT_EXPORT_INFLATE = 10,
    TR_DESERT_CLEANUP_PAD = 20
};

/* WorldGenConfiguration Biomes.DesertBiome.ChanceOfEntrance. */
#define TR_DESERT_CHANCE_OF_ENTRANCE 0.5

_Static_assert((int)TR_DESERT_SHAPE_SLOT_SECONDARY < (int)TR_WG20_SHAPE_SLOT_CAP,
               "entrance ShapeData slots fit A1 cap");
_Static_assert(TR_DESERT_STRUCTURE_PADDING == 10,
               "StructureMap.AddStructure padding is 10");

int tr_worldgen_desert_chambers_entrance_place(
    tr_worldgen_sim_t *sim, const tr_desert_description_t *description);
int tr_worldgen_desert_anthill_entrance_place(
    tr_worldgen_sim_t *sim, const tr_desert_description_t *description);
int tr_worldgen_desert_larva_hole_entrance_place(
    tr_worldgen_sim_t *sim, const tr_desert_description_t *description);
int tr_worldgen_desert_pit_entrance_place(
    tr_worldgen_sim_t *sim, const tr_desert_description_t *description);

/* Switch body after Next(4). kind is 0..3. */
int tr_worldgen_desert_entrance_place(tr_worldgen_sim_t *sim,
                                      const tr_desert_description_t *description,
                                      int32_t kind);

int tr_worldgen_desert_export_description_to_engine(
    tr_worldgen_sim_t *sim, const tr_desert_description_t *description);
int tr_worldgen_desert_cleanup_area(tr_worldgen_sim_t *sim, tr_rect_i32_t area);
int tr_worldgen_desert_add_structure(tr_worldgen_sim_t *sim, tr_rect_i32_t area,
                                     int32_t padding);

/*
 * DesertBiome.Place. 1 oracle true, 0 oracle false, negative native error.
 * tenthAnniversaryWorld skips entrance selection RNG.
 */
int tr_worldgen_desert_biome_place(tr_worldgen_sim_t *sim, int32_t origin_x,
                                   int32_t origin_y);

#endif
