/* Micro-biome Place helpers for pass 102. */

#ifndef TERRARIA_WORLDGEN_MICRO_BIOMES_H
#define TERRARIA_WORLDGEN_MICRO_BIOMES_H

#include <stddef.h>
#include <stdint.h>

#include "terraria/worldgen_pass_102_micro_biomes.h"

int32_t tr_p102_add(int32_t a, int32_t b);
int32_t tr_p102_sub(int32_t a, int32_t b);
int tr_p102_require(const tr_worldgen_sim_t *sim);
int tr_p102_require_standard(const tr_worldgen_sim_t *sim);
int tr_p102_require_tables(const tr_worldgen_sim_t *sim);
int tr_p102_random_world_point(tr_worldgen_sim_t *sim, int32_t top, int32_t right,
                               int32_t bottom, int32_t left, int32_t *ox,
                               int32_t *oy);
int tr_p102_count_wires(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                        int32_t size, int32_t *out);
void tr_p102_fill_general(uint8_t *valid, size_t n);

int tr_p102_dead_mans_possible(tr_worldgen_sim_t *sim,
                               tr_worldgen_pass_102_workspace_t *ws);
int tr_p102_dead_mans_place(tr_worldgen_sim_t *sim,
                            tr_worldgen_pass_102_workspace_t *ws, int32_t ox,
                            int32_t oy, int *placed);
int tr_p102_thin_ice_place(tr_worldgen_sim_t *sim, int32_t ox, int32_t oy,
                           int *placed);
int tr_p102_enchanted_sword_place(tr_worldgen_sim_t *sim, int32_t ox, int32_t oy,
                                  double chance_entrance,
                                  double chance_real_sword, int *placed);
int tr_p102_campsite_place(tr_worldgen_sim_t *sim, int32_t ox, int32_t oy,
                           int *placed);
int tr_p102_mining_explosives_place(tr_worldgen_sim_t *sim, int32_t ox,
                                    int32_t oy, int *placed);
int tr_p102_mahogany_place(tr_worldgen_sim_t *sim,
                           tr_worldgen_pass_102_workspace_t *ws, int32_t ox,
                           int32_t oy, int *placed);
int tr_p102_track_place(tr_worldgen_sim_t *sim,
                        tr_worldgen_pass_102_workspace_t *ws, int32_t ox,
                        int32_t oy, int32_t min_len, int32_t max_len,
                        int *placed);
int tr_p102_place_lava_trap(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                            int *placed);

#endif
