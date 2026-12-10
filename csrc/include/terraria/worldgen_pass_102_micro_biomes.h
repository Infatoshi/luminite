/* Registered pass 102: WorldGen "Micro Biomes" lambda, WorldGen.cs 13517-13718.
 * Remix, notTheBees, and other secret seeds besides drunkWorldGen stay
 * fail-closed. drunkWorldGen is handled in MahoganyTreeBiome.cs 25-32. */

#ifndef TERRARIA_WORLDGEN_PASS_102_MICRO_BIOMES_H
#define TERRARIA_WORLDGEN_PASS_102_MICRO_BIOMES_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_spider_caves_helpers.h"

enum {
    TR_P102_DART_CAP = 16,
    TR_P102_BOULDER_CAP = 16,
    TR_P102_WIRE_CAP = 16,
    TR_P102_EXP_CAP = 8,
    TR_P102_CHEST_LIST_CAP = 8000,
    TR_P102_EP_CAP = 64,
    TR_P102_TRACK_HIST = 4096,
    TR_P102_TRACK_REWRITE = 25
};

typedef struct {
    int32_t x;
    int32_t y;
    int32_t direction_x;
    int32_t x_push;
    int32_t tile_x;
    int32_t tile_y;
} tr_p102_dart_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t y_push;
    int32_t required_height;
    int32_t best_type;
} tr_p102_boulder_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t dir_x;
    int32_t dir_y;
    int32_t steps;
} tr_p102_wire_t;

typedef struct {
    int32_t x;
    int32_t y;
} tr_p102_exp_t;

typedef struct tr_worldgen_pass_102_workspace {
    tr_worldgen_spider_caves_workspace_t count;
    tr_p102_dart_t darts[TR_P102_DART_CAP];
    int32_t dart_n;
    tr_p102_boulder_t boulders[TR_P102_BOULDER_CAP];
    int32_t boulder_n;
    tr_p102_wire_t wires[TR_P102_WIRE_CAP];
    int32_t wire_n;
    tr_p102_exp_t explosives[TR_P102_EXP_CAP];
    int32_t exp_n;
    int32_t trap_chests[TR_P102_CHEST_LIST_CAP];
    int32_t trap_chest_n;
    int16_t hist_x[TR_P102_TRACK_HIST];
    int16_t hist_y[TR_P102_TRACK_HIST];
    int8_t hist_slope[TR_P102_TRACK_HIST];
    uint8_t hist_mode[TR_P102_TRACK_HIST];
    int16_t rewrite_x[TR_P102_TRACK_REWRITE];
    int16_t rewrite_y[TR_P102_TRACK_REWRITE];
    int8_t rewrite_slope[TR_P102_TRACK_REWRITE];
    uint8_t rewrite_mode[TR_P102_TRACK_REWRITE];
    uint8_t track_was_plate[TR_P102_TRACK_HIST];
    int32_t track_len;
    int32_t track_xdir;
    int32_t player_height;
    int32_t ep_x[TR_P102_EP_CAP];
    int32_t ep_y[TR_P102_EP_CAP];
    int32_t ep_n;
    int32_t scan_counts[8];
} tr_worldgen_pass_102_workspace_t;

int tr_worldgen_pass_102_micro_biomes(tr_worldgen_sim_t *sim,
                                      tr_worldgen_pass_102_workspace_t *ws);

#endif
