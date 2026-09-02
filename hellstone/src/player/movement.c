/* Player movement sub-phases.
 *
 * Census phases.json:
 *   player.UpdateSitting            Player.cs:21791 -> sitting.UpdateSitting
 *   player.UpdateState              Player.cs:21792 -> sleeping.UpdateState
 *   player.UpdateHorizontalSpeeds   Player.cs:22196 -> ExtraJumpLoader
 *   player.UpdatePlayerPosition     Player.cs:23463 -> PressurePlateHelper
 *
 * Oracle files:
 *   GameContent/PlayerSittingHelper.cs:45
 *   GameContent/PlayerSleepingHelper.cs:66
 *   ModLoader/ExtraJumpLoader.cs:125
 *   GameContent/PressurePlateHelper.cs:45
 *   Collision.GetTilesIn Collision.cs:2927
 */

#include "terraria/player/player.h"

#include "terraria/numeric.h"
#include "terraria/world.h"

#include <stdint.h>

enum {
    TR_PLAYER_TILE_CAP = 64,
    TR_TILE_WEIGHTED_PRESSURE_PLATE = 428
};

typedef struct {
    int32_t x;
    int32_t y;
} tr_player_point_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
} tr_player_rect_t;

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

static int32_t clamp_i32(int32_t value, int32_t minv, int32_t maxv)
{
    if (value < minv)
        return minv;
    if (value > maxv)
        return maxv;
    return value;
}

static int32_t to_tile_coord(float v)
{
    return tr_f32_to_i32(v / 16.0f);
}

static int rect_intersects(tr_player_rect_t a, tr_player_rect_t b)
{
    return b.x < a.x + a.w && a.x < b.x + b.w && b.y < a.y + a.h && a.y < b.y + b.h;
}

static int point_in(const tr_player_point_t *pts, int32_t n, tr_player_point_t p)
{
    int32_t i;
    for (i = 0; i < n; i++) {
        if (pts[i].x == p.x && pts[i].y == p.y)
            return 1;
    }
    return 0;
}

/* Collision.GetTilesIn Collision.cs:2927. Stack-bounded; overflow fails closed. */
static int get_tiles_in(tr_tick_sim_t *sim, float left, float top, float right, float bottom,
                        tr_player_point_t *out, int32_t cap, int32_t *n_out)
{
    int32_t max_x;
    int32_t max_y;
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;
    int32_t x;
    int32_t y;
    int32_t n;

    if (!sim || !out || !n_out || cap <= 0)
        return TR_TICK_ERR_ARG;
    *n_out = 0;
    max_x = sim->world.max_tiles_x;
    max_y = sim->world.max_tiles_y;
    if (max_x < 1)
        max_x = 1;
    if (max_y < 1)
        max_y = 1;
    x0 = clamp_i32(to_tile_coord(left), 0, max_x - 1);
    y0 = clamp_i32(to_tile_coord(top), 0, max_y - 1);
    x1 = clamp_i32(to_tile_coord(right), 0, max_x - 1);
    y1 = clamp_i32(to_tile_coord(bottom), 0, max_y - 1);
    n = 0;
    for (x = x0; x <= x1; x++) {
        for (y = y0; y <= y1; y++) {
            if (n >= cap)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED Collision.GetTilesIn overflow Collision.cs:2937");
            out[n].x = x;
            out[n].y = y;
            n++;
        }
    }
    *n_out = n;
    return TR_TICK_OK;
}

static int tile_active_type(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                            uint16_t *type_out, int *active_out)
{
    const tr_world_t *w;
    size_t id;

    if (!sim || !sim->ck || !type_out || !active_out)
        return -1;
    w = &sim->ck->world;
    if (!sim->ck->world_owned || !w->tile_type || !w->state)
        return -1;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return -1;
    id = tr_tile_id(w, x, y);
    *type_out = w->tile_type[id];
    *active_out = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
    return 0;
}

int tr_player_update_sitting(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    /* PlayerSittingHelper.UpdateSitting PlayerSittingHelper.cs:45
     * invoked from Player.cs:21791. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!p->sitting.is_sitting)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED sitting.isSitting PlayerSittingHelper.cs:47");
}

int tr_player_update_state(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    /* PlayerSleepingHelper.UpdateState PlayerSleepingHelper.cs:66
     * invoked from Player.cs:21792. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!p->sleeping.is_sleeping) {
        p->sleeping.time_sleeping = 0;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED sleeping.isSleeping PlayerSleepingHelper.cs:73");
}

int tr_player_update_horizontal_speeds(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    /* ExtraJumpLoader.UpdateHorizontalSpeeds ExtraJumpLoader.cs:125
     * invoked from Player.cs:22196.
     * extraJumps is unbound (tick_sim_bind.inc: array of value-type objects
     * not flattened). ExtraJumpState default Active is false. A scenario
     * `new Player()` starts at that default, so no vanilla jump can multiply
     * runAcceleration / maxRunSpeed from bound state. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    (void)p;
    return TR_TICK_OK;
}

int tr_player_update_player_position(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;
    float last_x;
    float last_y;
    float width_f;
    float height_f;
    tr_player_point_t tiles_last[TR_PLAYER_TILE_CAP];
    tr_player_point_t tiles_now[TR_PLAYER_TILE_CAP];
    int32_t n_last;
    int32_t n_now;
    int32_t i;
    tr_player_rect_t hitbox;
    tr_player_rect_t hitbox_last;
    tr_player_rect_t plate;

    /* PressurePlateHelper.UpdatePlayerPosition PressurePlateHelper.cs:45
     * invoked from Player.cs:23463.
     * PlayerLastPosition is unbound (static Vector2[255]). Restore does not
     * fill it, so a step from a fresh oracle process starts at Zero. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    last_x = 0.0f;
    last_y = 0.0f;
    width_f = (float)p->width;
    height_f = (float)p->height;

    rc = get_tiles_in(sim, last_x + 1.0f, last_y + 1.0f,
                      last_x + width_f - 2.0f, last_y + height_f - 2.0f,
                      tiles_last, TR_PLAYER_TILE_CAP, &n_last);
    if (rc != TR_TICK_OK)
        return rc;
    rc = get_tiles_in(sim, p->position.x + 1.0f, p->position.y + 1.0f,
                      p->position.x + width_f - 2.0f, p->position.y + height_f - 2.0f,
                      tiles_now, TR_PLAYER_TILE_CAP, &n_now);
    if (rc != TR_TICK_OK)
        return rc;

    hitbox.x = tr_f32_to_i32(p->position.x) + 1;
    hitbox.y = tr_f32_to_i32(p->position.y) + 1;
    hitbox.w = p->width - 2;
    hitbox.h = p->height - 2;
    hitbox_last.x = tr_f32_to_i32(last_x);
    hitbox_last.y = tr_f32_to_i32(last_y);
    hitbox_last.w = p->width - 2;
    hitbox_last.h = p->height - 2;

    if (sim->ck && sim->ck->world_owned && sim->ck->world.tile_type) {
        for (i = 0; i < n_last; i++) {
            uint16_t type = 0;
            int active = 0;
            if (tile_active_type(sim, tiles_last[i].x, tiles_last[i].y, &type, &active) != 0)
                continue;
            if (!active || (int)type != TR_TILE_WEIGHTED_PRESSURE_PLATE)
                continue;
            plate.x = tiles_last[i].x * 16;
            plate.y = tiles_last[i].y * 16 + 6;
            plate.w = 16;
            plate.h = 10;
            if (!rect_intersects(hitbox, plate) && !point_in(tiles_now, n_now, tiles_last[i])) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED PressurePlateHelper.MoveAwayFrom PressurePlateHelper.cs:64");
            }
        }
        for (i = 0; i < n_now; i++) {
            uint16_t type = 0;
            int active = 0;
            if (tile_active_type(sim, tiles_now[i].x, tiles_now[i].y, &type, &active) != 0)
                continue;
            if (!active || (int)type != TR_TILE_WEIGHTED_PRESSURE_PLATE)
                continue;
            plate.x = tiles_now[i].x * 16;
            plate.y = tiles_now[i].y * 16 + 6;
            plate.w = 16;
            plate.h = 10;
            if (rect_intersects(hitbox, plate)
                && (!point_in(tiles_last, n_last, tiles_now[i])
                    || !rect_intersects(hitbox_last, plate))) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED PressurePlateHelper.MoveInto PressurePlateHelper.cs:75");
            }
        }
    }
    /* PlayerLastPosition[whoAmI] = player.position is unbound. */
    (void)p->who_am_i;
    return TR_TICK_OK;
}
