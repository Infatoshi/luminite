#include <stdio.h>
#include <stdlib.h>

#include "worldgen_accept.h"

int main(int argc, char **argv)
{
    tr_wg_accept_config_t *config;
    int rc;

    config = calloc(1, sizeof(*config));
    if (!config) {
        fprintf(stderr, "config error: out of memory\n");
        return TR_WG_ACCEPT_CONFIG;
    }
    rc = tr_wg_accept_parse_args(config, argc, argv, stderr);
    if (rc == TR_WG_ACCEPT_OK)
        rc = tr_wg_accept_validate(config, stderr);
    if (rc == TR_WG_ACCEPT_OK)
        rc = tr_wg_accept_run(config, stdout, stderr);
    free(config);
    return rc;
}
