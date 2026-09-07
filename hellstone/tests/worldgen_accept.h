#ifndef WORLDGEN_ACCEPT_H
#define WORLDGEN_ACCEPT_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "terraria/rng_stream.h"

enum {
    TR_WG_ACCEPT_OK = 0,
    TR_WG_ACCEPT_FAIL = 1,
    TR_WG_ACCEPT_CONFIG = 2,
    TR_WG_ACCEPT_BOUNDARIES = 108,
    TR_WG_ACCEPT_PATH_CAP = 4096,
    TR_WG_ACCEPT_SHA256_LEN = 64,
    TR_WG_ACCEPT_HEX64_LEN = 16,
    /* Schema version 1 independently fixes calls per block at this literal. */
    TR_WG_ACCEPT_BLOCK_CALLS = 4096,
    /* Validated fixed sidecar block capacity. Larger sidecars are overflow.
     * Large-world Jungle / Mushroom Patches exceed 16384 blocks. */
    TR_WG_ACCEPT_SIDECAR_BLOCK_CAP = 32768,
    TR_WG_ACCEPT_PASS_NAME_CAP = 128
};

_Static_assert(TR_WG_ACCEPT_BLOCK_CALLS == 4096,
               "schema version 1 block_calls stays 4096");
_Static_assert(TR_WG_ACCEPT_SIDECAR_BLOCK_CAP == 32768,
               "validated sidecar block capacity is 32768");

typedef struct {
    uint64_t calls;
    uint64_t digest;
} tr_wg_accept_rng_block_t;

typedef struct {
    uint64_t calls;
    uint64_t draws;
    uint64_t digest;
    uint64_t state;
    size_t block_count;
    tr_wg_accept_rng_block_t blocks[TR_WG_ACCEPT_SIDECAR_BLOCK_CAP];
} tr_wg_accept_rng_stream_t;

typedef struct {
    int32_t schema_version;
    int32_t pass_id;
    uint64_t block_calls;
    char pass_name[TR_WG_ACCEPT_PASS_NAME_CAP];
    tr_wg_accept_rng_stream_t gen;
    tr_wg_accept_rng_stream_t main;
} tr_wg_accept_sidecar_t;

typedef struct {
    int32_t start;
    int32_t end;
    int have_start;
    int have_end;
    int have_id;
    unsigned start_seen;
    unsigned end_seen;
    unsigned id_seen;
    unsigned start_override;
    unsigned end_override;
    unsigned id_override;
    unsigned fixture_seen[TR_WG_ACCEPT_BOUNDARIES];
    unsigned fixture_override[TR_WG_ACCEPT_BOUNDARIES];
    char fixture[TR_WG_ACCEPT_BOUNDARIES][TR_WG_ACCEPT_PATH_CAP];
    unsigned binary_seen;
    unsigned source_seen;
    unsigned schema_seen;
    unsigned sidecar_seen;
    unsigned binary_override;
    unsigned source_override;
    unsigned schema_override;
    unsigned sidecar_override;
    unsigned validation_level_seen;
    unsigned validation_level_override;
    int isolated_only;
    unsigned diff_center_x_seen;
    unsigned diff_center_y_seen;
    unsigned diff_radius_seen;
    unsigned diff_max_samples_seen;
    unsigned diff_center_x_override;
    unsigned diff_center_y_override;
    unsigned diff_radius_override;
    unsigned diff_max_samples_override;
    int32_t diff_center_x;
    int32_t diff_center_y;
    int32_t diff_radius;
    int32_t diff_max_samples;
    char oracle_binary_sha256[TR_WG_ACCEPT_SHA256_LEN + 1];
    char oracle_source_sha256[TR_WG_ACCEPT_SHA256_LEN + 1];
    char oracle_schema_sha256[TR_WG_ACCEPT_SHA256_LEN + 1];
    char oracle_rng_sidecar[TR_WG_ACCEPT_PATH_CAP];
} tr_wg_accept_config_t;

void tr_wg_accept_config_init(tr_wg_accept_config_t *config);

int tr_wg_accept_set_key(tr_wg_accept_config_t *config, const char *key,
                         const char *value, int is_override, FILE *err);

int tr_wg_accept_load_conf(tr_wg_accept_config_t *config, const char *path,
                           FILE *err);

int tr_wg_accept_parse_args(tr_wg_accept_config_t *config, int argc, char **argv,
                            FILE *err);

int tr_wg_accept_validate(const tr_wg_accept_config_t *config, FILE *err);

int tr_wg_accept_run(const tr_wg_accept_config_t *config, FILE *out, FILE *err);

int tr_wg_accept_parse_sidecar(const char *path, tr_wg_accept_sidecar_t *out,
                               FILE *err);

int tr_wg_accept_parse_sidecar_bytes(const char *bytes, size_t n,
                                     tr_wg_accept_sidecar_t *out, FILE *err);

int tr_wg_accept_compare_sidecar(const tr_wg_accept_sidecar_t *side,
                                 const tr_rng_stream_t *gen,
                                 const tr_rng_stream_t *main, int32_t pass_id,
                                 FILE *err);

int tr_wg_accept_check_fixture_identity(const char *fixture_path,
                                        const char *binary_sha256,
                                        const char *source_sha256,
                                        const char *schema_sha256, FILE *err);

#endif
