#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/player/player.h"
#include "terraria/tick_driver.h"

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

int main(void)
{
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;
    tr_tick_sim_t *sim;
    const char *body[] = {
        "player.UpdateSitting",
        "player.UpdateState",
        "player.UpdateHorizontalSpeeds",
        "player.UpdatePlayerPosition",
        "player.UpdateBuffs",
        "player.UpdateLifeRegen",
        "player.UpdateManaRegen",
        "player.UpdateImmunity",
        "player.UpdateJumpHeight",
        "player.JumpMovement"
    };
    const char *stub_named[] = {
        "player.UpdateDrill",
        "player.UpdateControlHolds"
    };
    size_t i;

    for (i = 0; i < sizeof(body) / sizeof(body[0]); i++) {
        info = NULL;
        slot = TR_TICK_SLOT_NONE;
        rc = tr_tick_phase_resolve(body[i], 0, &info, &slot);
        check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY && info->fn != NULL,
              body[i]);
    }
    rc = tr_tick_phase_run(NULL, "player", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "player requires sim");
    for (i = 0; i < sizeof(stub_named) / sizeof(stub_named[0]); i++) {
        rc = tr_tick_phase_run(NULL, stub_named[i], 0);
        check(rc == TR_TICK_ERR_UNIMPLEMENTED, stub_named[i]);
    }

    sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    if (!sim) {
        fprintf(stderr, "FAIL calloc sim\n");
        return 1;
    }
    tr_tick_sim_init(sim);
    sim->world.max_tiles_x = 4200;
    sim->world.max_tiles_y = 1200;
    sim->players[0].width = 20;
    sim->players[0].height = 42;
    sim->player_count = 1;

    rc = tr_player_update_sitting(sim, 0);
    check(rc == TR_TICK_OK, "sitting idle");
    sim->players[0].sitting.is_sitting = 1;
    rc = tr_player_update_sitting(sim, 0);
    /* No seat under the player (no world): UpdateSitting sits up. */
    check(rc == TR_TICK_OK && !sim->players[0].sitting.is_sitting, "sitting without a seat sits up");

    sim->err[0] = 0;
    sim->players[0].sitting.is_sitting = 0;
    sim->players[0].sleeping.is_sleeping = 0;
    sim->players[0].sleeping.time_sleeping = 12;
    rc = tr_player_update_state(sim, 0);
    check(rc == TR_TICK_OK && sim->players[0].sleeping.time_sleeping == 0, "sleeping idle");
    sim->players[0].sleeping.is_sleeping = 1;
    rc = tr_player_update_state(sim, 0);
    /* No bed under the player (no world): UpdateState stops sleeping. */
    check(rc == TR_TICK_OK && !sim->players[0].sleeping.is_sleeping
          && sim->players[0].sleeping.sleeping_index == -1, "sleeping without a bed wakes");

    sim->err[0] = 0;
    rc = tr_player_update_horizontal_speeds(sim, 0);
    check(rc == TR_TICK_OK, "horizontal speeds idle");

    sim->err[0] = 0;
    sim->players[0].sleeping.is_sleeping = 0;
    rc = tr_player_update_player_position(sim, 0);
    check(rc == TR_TICK_OK, "pressure idle");

    rc = tr_player_phase(sim, "player.UpdateDrill", 0);
    check(rc == TR_TICK_ERR_UNIMPLEMENTED, "shell rejects other player.*");

    rc = tr_player_update_sitting(sim, TR_TICK_SIM_PLAYER_CAP);
    check(rc == TR_TICK_ERR_SLOT, "slot cap");

    if (g_fails) {
        fprintf(stderr, "FAIL player_movement_test %d\n", g_fails);
        free(sim);
        return 1;
    }
    printf("PASS player_movement_test\n");
    free(sim);
    return 0;
}
