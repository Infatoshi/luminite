#ifndef WORLDGEN_ACCEPT_H
#define WORLDGEN_ACCEPT_H

#include <stdint.h>
#include <stdio.h>

enum {
    TR_WG_ACCEPT_OK = 0,
    TR_WG_ACCEPT_FAIL = 1,
    TR_WG_ACCEPT_CONFIG = 2,
    TR_WG_ACCEPT_BOUNDARIES = 108,
    TR_WG_ACCEPT_PATH_CAP = 4096
};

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

#endif
