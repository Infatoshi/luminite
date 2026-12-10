// Registered-pass driver. Runs [start, end) and reseeds both streams
// from the effective seed before every pass, matching WorldGenerator.

#ifndef TERRARIA_WORLDGEN_DRIVER_H
#define TERRARIA_WORLDGEN_DRIVER_H

#include "terraria/worldgen_sim.h"

typedef int (*tr_worldgen_pass_fn)(tr_worldgen_sim_t *sim);

typedef struct {
    int32_t id;
    const char *name;
    double weight;
    tr_worldgen_pass_fn fn;
} tr_worldgen_pass_info_t;

const tr_worldgen_pass_info_t *tr_worldgen_pass_table(size_t *count);
const tr_worldgen_pass_info_t *tr_worldgen_pass_info(int32_t id);
/* 1 when the pass body is implemented. Stubs are not supported. */
int tr_worldgen_pass_supported(int32_t id);

int tr_worldgen_run_range(tr_worldgen_sim_t *sim, int32_t start, int32_t end);

/* Returns TR_WG_ERR_NO_LOADER or TR_WG_ERR_NO_MATRIX when evidence is absent. */
int tr_worldgen_accept_reset_matrix(const char *matrix_root, FILE *out);

#endif
