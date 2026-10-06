/* Player.Update rope / pulley slice Player.cs:21784-22088.
 * Isolated type-B phase player.Rope. Phase player still returns at
 * UpdateBiomes (Player.cs:14188), so this body is the reachable rope arm.
 *
 * Named oracle sites:
 *   FindPulley              Player.cs:16589
 *   CanMoveForwardOnRope    Player.cs:20203
 *   WorldGen.IsRope         WorldGen.cs:51897
 *   Collision.SolidCollision Collision.cs (via collision_tile.c)
 *   DashMovement prefix     Player.cs:17777
 *   UpdateControlHolds      Player.cs:23724
 *   CancelAllJumpVisuals    Player.cs:30264 (extraJumps unbound, no-op)
 */

#include "terraria/player/player.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum {
    TR_TILE_MINECART_TRACK = 314
};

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

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int tile_in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;

    if (!sim || !sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!sim->ck->world_owned || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_active_type(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                            uint16_t *type_out, int *active_out)
{
    const tr_world_t *w;
    size_t id;

    if (!type_out || !active_out)
        return -1;
    *type_out = 0;
    *active_out = 0;
    if (!tile_in_world(sim, x, y))
        return -1;
    w = &sim->ck->world;
    id = tr_tile_id(w, x, y);
    *type_out = w->tile_type[id];
    *active_out = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
    return 0;
}

/* WorldGen.IsRope WorldGen.cs:51897. */
static int worldgen_is_rope(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint16_t type = 0;
    uint16_t up_type = 0;
    uint16_t down_type = 0;
    int active = 0;
    int up_active = 0;
    int down_active = 0;

    if (tile_active_type(sim, x, y, &type, &active) != 0 || !active)
        return 0;
    if (tr_tile_sets_main_tile_rope((int32_t)type))
        return 1;
    if (type != TR_TILE_MINECART_TRACK && !tr_tile_sets_platforms((int32_t)type))
        return 0;
    if (tile_active_type(sim, x, y - 1, &up_type, &up_active) != 0 || !up_active)
        return 0;
    if (tile_active_type(sim, x, y + 1, &down_type, &down_active) != 0
        || !down_active)
        return 0;
    if (tr_tile_sets_main_tile_rope((int32_t)up_type)
        && tr_tile_sets_main_tile_rope((int32_t)down_type))
        return 1;
    return 0;
}

static int tile_rope_active(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint16_t type = 0;
    int active = 0;

    if (tile_active_type(sim, x, y, &type, &active) != 0 || !active)
        return 0;
    return tr_tile_sets_main_tile_rope((int32_t)type);
}

static int solid_collision(tr_tick_sim_t *sim, float x, float y,
                           int32_t width, int32_t height)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    fill_ctx(sim, &ctx);
    pos.x = x;
    pos.y = y;
    return tr_collision_solid_collision(&ctx, pos, width, height);
}

/* Player.FindPulley Player.cs:16589. */
static void find_pulley(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t num;
    int32_t num2;
    float num3;
    float num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    float num9;

    if (p->portable_stool_info.is_in_use || (!p->control_up && !p->control_down))
        return;

    num = tr_f32_to_i32(p->position.x + (float)(p->width / 2)) / 16;
    num2 = tr_f32_to_i32(p->position.y - 8.0f) / 16;
    if (!worldgen_is_rope(sim, num, num2))
        return;

    num3 = p->position.y;
    if (!tile_rope_active(sim, num, num2 - 1)
        && !tile_rope_active(sim, num, num2 + 1))
        num3 = (float)(num2 * 16 + 22);

    num4 = (float)(num * 16 + 8 - p->width / 2 + 6 * p->direction);
    num5 = num * 16 + 8 - p->width / 2 + 6;
    num6 = num * 16 + 8 - p->width / 2;
    num7 = num * 16 + 8 - p->width / 2 + -6;
    num8 = 1;
    num9 = fabsf(p->position.x - (float)num5);
    if (fabsf(p->position.x - (float)num6) < num9) {
        num8 = 2;
        num9 = fabsf(p->position.x - (float)num6);
    }
    if (fabsf(p->position.x - (float)num7) < num9) {
        num8 = 3;
        num9 = fabsf(p->position.x - (float)num7);
    }
    (void)num9;

    if (num8 == 1) {
        num4 = (float)num5;
        p->pulley_dir = 2;
        p->direction = 1;
    }
    if (num8 == 2) {
        num4 = (float)num6;
        p->pulley_dir = 1;
    }
    if (num8 == 3) {
        num4 = (float)num7;
        p->pulley_dir = 2;
        p->direction = -1;
    }

    if (!solid_collision(sim, num4, p->position.y, p->width, p->height)) {
        if (p->who_am_i == sim->world.my_player)
            sim->world.camera_x = sim->world.camera_x + p->position.x - num4;
        p->pulley = 1;
        p->position.x = num4;
        p->gfx_off_y = p->position.y - num3;
        p->step_speed = 2.5f;
        p->position.y = num3;
        p->velocity.x = 0.0f;
        return;
    }

    num4 = (float)num5;
    p->pulley_dir = 2;
    p->direction = 1;
    if (!solid_collision(sim, num4, p->position.y, p->width, p->height)) {
        if (p->who_am_i == sim->world.my_player)
            sim->world.camera_x = sim->world.camera_x + p->position.x - num4;
        p->pulley = 1;
        p->position.x = num4;
        p->gfx_off_y = p->position.y - num3;
        p->step_speed = 2.5f;
        p->position.y = num3;
        p->velocity.x = 0.0f;
        return;
    }

    num4 = (float)num7;
    p->pulley_dir = 2;
    p->direction = -1;
    if (!solid_collision(sim, num4, p->position.y, p->width, p->height)) {
        if (p->who_am_i == sim->world.my_player)
            sim->world.camera_x = sim->world.camera_x + p->position.x - num4;
        p->pulley = 1;
        p->position.x = num4;
        p->gfx_off_y = p->position.y - num3;
        p->step_speed = 2.5f;
        p->position.y = num3;
        p->velocity.x = 0.0f;
    }
}

/* Player.CanMoveForwardOnRope Player.cs:20203. */
static int can_move_forward_on_rope(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                    int32_t dir, int32_t x, int32_t y)
{
    int32_t num;
    int32_t num2;
    float y2;

    num = x + dir;
    if (!tile_rope_active(sim, num, y))
        return 0;
    num2 = num * 16 + 8 - p->width / 2;
    y2 = (float)(y * 16 + 22);
    if (!tile_rope_active(sim, num, y - 1) && !tile_rope_active(sim, num, y + 1))
        y2 = (float)(y * 16 + 22);
    if (solid_collision(sim, (float)num2, y2, p->width, p->height))
        return 0;
    return 1;
}

/* DashMovement Player.cs:17777 on a clean copper loadout (dashType 0). */
static int dash_movement_rope(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    if (p->dash_delay == 0)
        p->dash = p->dash_type;
    if (p->dash == 0) {
        p->dash_time = 0;
        p->dash_delay = 0;
    }
    if (p->dash == 2 && p->eoc_dash > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DashMovement dash==2 Player.cs:17787");
    if (p->dash == 3 && p->dash_delay < 0 && p->who_am_i == sim->world.my_player)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DashMovement dash==3 Player.cs:17841");
    if (p->dash_delay > 0) {
        if (p->eoc_dash > 0)
            p->eoc_dash--;
        if (p->eoc_dash == 0)
            p->eoc_hit = -1;
        p->dash_delay--;
        return TR_TICK_OK;
    }
    if (p->dash_delay < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DashMovement dashDelay<0 Player.cs:17904");
    if (p->dash <= 0 || p->mount.active)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED DashMovement dash=%d Player.cs:17999",
                            (int)p->dash);
}

/* Player.UpdateControlHolds Player.cs:23724. */
void tr_player_update_control_holds(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    if (p->who_am_i == sim->world.my_player) {
        if (p->control_up && p->release_up)
            sim->world.player_flexible_wand_cycle_offset--;
        if (p->control_down && p->release_down)
            sim->world.player_flexible_wand_cycle_offset++;
    }
    if (p->control_up)
        p->release_up = 0;
    else
        p->release_up = 1;
}

static int brain_of_gravity_near(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t idx;
    const tr_tick_npc_t *n;
    float dx;
    float dy;

    idx = sim->world.npc_brain_of_gravity;
    if (idx < 0 || idx >= 200)
        return 0;
    if (idx >= TR_TICK_SIM_NPC_CAP)
        return 0;
    n = &sim->npcs[idx];
    dx = (p->position.x + (float)(p->width / 2))
        - (n->position.x + (float)(n->width / 2));
    dy = (p->position.y + (float)(p->height / 2))
        - (n->position.y + (float)(n->height / 2));
    return (dx * dx + dy * dy) < (4000.0f * 4000.0f);
}

/* Player.cs:21784-21788 ropeCount and FindPulley. */
int tr_player_rope_find_pulley(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "UNIMPLEMENTED player.Rope missing world tiles Player.cs:16596");
    /* Player.cs:21784 */
    if (p->rope_count > 0)
        p->rope_count--;

    if (!p->pulley && !p->frozen && !p->webbed && !p->stoned && !p->control_jump
        && p->grav_dir == 1.0f && p->rope_count == 0 && p->grappling[0] == -1
        && !p->tongued && !p->mount.active)
        find_pulley(sim, p);

    return TR_TICK_OK;
}

/* Player.cs:21793-22088 pulley arm, grapCount, forcedGravity, climb.
 * took_pulley_arm reports whether the 22035 if (pulley) arm ran. */
int tr_player_rope_pulley(tr_tick_sim_t *sim, int32_t slot, int *took_pulley_arm)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int32_t i;
    int32_t num34;
    int32_t num35;
    int32_t num36;
    int32_t num37;
    int32_t num38;
    int32_t num39;
    int32_t num40;
    int32_t num41;
    int flag15;
    int flag16;
    int flag17;
    int flag18;
    int flag19;
    float y4;
    float x3;
    float y5;
    float x4;
    float y6;
    float num42;
    int32_t solid_h;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "UNIMPLEMENTED player.Rope missing world tiles Player.cs:16596");
    i = slot;

    if (took_pulley_arm)
        *took_pulley_arm = 0;
    if (p->pulley) {
        if (p->mount.active)
            p->pulley = 0;

        /* sandStorm setter writes _sandStormLogicEnabled Player.cs:726. */
        p->sand_storm_logic_enabled = 0;
        /* CancelAllJumpVisualEffects: extraJumps unbound, Active is false. */

        num34 = tr_f32_to_i32(p->position.x + (float)(p->width / 2)) / 16;
        num35 = tr_f32_to_i32(p->position.y - 8.0f) / 16;
        flag15 = 0;
        if (p->pulley_dir == 0)
            p->pulley_dir = 1;

        if (p->pulley_dir == 1) {
            if (p->direction == -1 && p->control_left
                && (p->release_left || p->left_timer == 0)) {
                p->pulley_dir = 2;
                flag15 = 1;
            } else if ((p->direction == 1 && p->control_right && p->release_right)
                       || p->right_timer == 0) {
                p->pulley_dir = 2;
                flag15 = 1;
            } else {
                if (p->direction == 1 && p->control_left) {
                    p->direction = -1;
                    flag15 = 1;
                }
                if (p->direction == -1 && p->control_right) {
                    p->direction = 1;
                    flag15 = 1;
                }
            }
        } else if (p->pulley_dir == 2) {
            if (p->direction == 1 && p->control_left) {
                flag15 = 1;
                if (!solid_collision(sim,
                                     (float)(num34 * 16 + 8 - p->width / 2),
                                     p->position.y, p->width, p->height)) {
                    p->pulley_dir = 1;
                    p->direction = -1;
                    flag15 = 1;
                }
            }
            if (p->direction == -1 && p->control_right) {
                flag15 = 1;
                if (!solid_collision(sim,
                                     (float)(num34 * 16 + 8 - p->width / 2),
                                     p->position.y, p->width, p->height)) {
                    p->pulley_dir = 1;
                    p->direction = 1;
                    flag15 = 1;
                }
            }
        }

        num36 = 1;
        if (p->control_left)
            num36 = -1;

        flag16 = can_move_forward_on_rope(sim, p, num36, num34, num35);
        if (p->control_left && p->direction == -1 && flag16)
            p->instant_movement_accumulated_this_frame.x += -1.0f;
        if (p->control_right && p->direction == 1 && flag16)
            p->instant_movement_accumulated_this_frame.x += 1.0f;

        flag17 = 0;
        if (!flag15
            && ((p->control_left && (p->release_left || p->left_timer == 0))
                || (p->control_right && (p->release_right || p->right_timer == 0)))) {
            num37 = num34 + num36;
            if (worldgen_is_rope(sim, num37, num35)) {
                p->pulley_dir = 1;
                p->direction = num36;
                num38 = num37 * 16 + 8 - p->width / 2;
                y4 = (float)(num35 * 16 + 22);
                if (worldgen_is_rope(sim, num37, num35 - 1)
                    || worldgen_is_rope(sim, num37, num35 + 1))
                    y4 = (float)(num35 * 16 + 22);
                if (solid_collision(sim, (float)num38, y4, p->width, p->height)) {
                    p->pulley_dir = 2;
                    p->direction = -num36;
                    num38 = (p->direction != 1)
                        ? (num37 * 16 + 8 - p->width / 2 + -6)
                        : (num37 * 16 + 8 - p->width / 2 + 6);
                }
                if (i == sim->world.my_player)
                    sim->world.camera_x = sim->world.camera_x + p->position.x
                        - (float)num38;
                p->position.x = (float)num38;
                p->gfx_off_y = p->position.y - y4;
                p->position.y = y4;
                flag17 = 1;
            }
        }

        if (!flag17 && !flag15 && !p->control_up
            && ((p->control_left && p->release_left)
                || (p->control_right && p->release_right))) {
            p->pulley = 0;
            if (p->control_left && p->velocity.x == 0.0f)
                p->velocity.x = -1.0f;
            if (p->control_right && p->velocity.x == 0.0f)
                p->velocity.x = 1.0f;
        }

        if (p->velocity.x != 0.0f)
            p->pulley = 0;

        if (!worldgen_is_rope(sim, num34, num35))
            p->pulley = 0;
        if (p->grav_dir != 1.0f)
            p->pulley = 0;
        if (p->frozen || p->webbed || p->stoned)
            p->pulley = 0;

        if (!p->pulley)
            p->velocity.y -= p->gravity;

        if (p->control_jump) {
            p->pulley = 0;
            p->jump = sim->world.player_jump_height;
            p->velocity.y = 0.0f - sim->world.player_jump_speed;
        }
    }

    if (p->grap_count > 0)
        p->pulley = 0;

    if (brain_of_gravity_near(sim, p))
        p->forced_gravity = 10;
    if (p->forced_gravity > 0)
        p->grav_dir = -1.0f;

    if (took_pulley_arm)
        *took_pulley_arm = p->pulley ? 1 : 0;
    if (p->pulley) {
        p->fall_start = tr_f32_to_i32(p->position.y) / 16;
        p->wing_frame = 0;
        if (p->wings == 4)
            p->wing_frame = 3;

        num39 = tr_f32_to_i32(p->position.x + (float)(p->width / 2)) / 16;
        num40 = tr_f32_to_i32(p->position.y - 16.0f) / 16;
        num41 = tr_f32_to_i32(p->position.y - 8.0f) / 16;
        flag18 = 1;
        flag19 = 0;
        if (worldgen_is_rope(sim, num39, num41 - 1)
            || worldgen_is_rope(sim, num39, num41 + 1))
            flag19 = 1;

        if (!worldgen_is_rope(sim, num39, num40)) {
            flag18 = 0;
            if (p->velocity.y < 0.0f)
                p->velocity.y = 0.0f;
        }

        if (flag19) {
            if (p->control_up && flag18) {
                x3 = p->position.x;
                y5 = p->position.y - fabsf(p->velocity.y) - 2.0f;
                if (solid_collision(sim, x3, y5, p->width, p->height)) {
                    x3 = (float)(num39 * 16 + 8 - p->width / 2 + 6);
                    solid_h = tr_f32_to_i32((float)p->height + fabsf(p->velocity.y)
                                            + 2.0f);
                    if (!solid_collision(sim, x3, y5, p->width, solid_h)) {
                        if (i == sim->world.my_player)
                            sim->world.camera_x = sim->world.camera_x
                                + p->position.x - x3;
                        p->pulley_dir = 2;
                        p->direction = 1;
                        p->position.x = x3;
                        p->velocity.x = 0.0f;
                    } else {
                        x3 = (float)(num39 * 16 + 8 - p->width / 2 + -6);
                        if (!solid_collision(sim, x3, y5, p->width, solid_h)) {
                            if (i == sim->world.my_player)
                                sim->world.camera_x = sim->world.camera_x
                                    + p->position.x - x3;
                            p->pulley_dir = 2;
                            p->direction = -1;
                            p->position.x = x3;
                            p->velocity.x = 0.0f;
                        }
                    }
                }
                if (p->velocity.y > 0.0f)
                    p->velocity.y *= 0.7f;
                if (p->velocity.y > -3.0f)
                    p->velocity.y -= 0.2f;
                else
                    p->velocity.y -= 0.02f;
                if (p->velocity.y < -8.0f)
                    p->velocity.y = -8.0f;
            } else if (p->control_down) {
                x4 = p->position.x;
                y6 = p->position.y;
                solid_h = tr_f32_to_i32((float)p->height + fabsf(p->velocity.y)
                                        + 2.0f);
                if (solid_collision(sim, x4, y6, p->width, solid_h)) {
                    x4 = (float)(num39 * 16 + 8 - p->width / 2 + 6);
                    if (!solid_collision(sim, x4, y6, p->width, solid_h)) {
                        if (i == sim->world.my_player)
                            sim->world.camera_x = sim->world.camera_x
                                + p->position.x - x4;
                        p->pulley_dir = 2;
                        p->direction = 1;
                        p->position.x = x4;
                        p->velocity.x = 0.0f;
                    } else {
                        x4 = (float)(num39 * 16 + 8 - p->width / 2 + -6);
                        if (!solid_collision(sim, x4, y6, p->width, solid_h)) {
                            if (i == sim->world.my_player)
                                sim->world.camera_x = sim->world.camera_x
                                    + p->position.x - x4;
                            p->pulley_dir = 2;
                            p->direction = -1;
                            p->position.x = x4;
                            p->velocity.x = 0.0f;
                        }
                    }
                }
                if (p->velocity.y < 0.0f)
                    p->velocity.y *= 0.7f;
                if (p->velocity.y < 3.0f)
                    p->velocity.y += 0.2f;
                else
                    p->velocity.y += 0.1f;
                if (p->velocity.y > p->max_fall_speed)
                    p->velocity.y = p->max_fall_speed;
            } else {
                p->velocity.y *= 0.7f;
                if ((double)p->velocity.y > -0.1 && (double)p->velocity.y < 0.1)
                    p->velocity.y = 0.0f;
            }
        } else if (p->control_down) {
            p->rope_count = 10;
            p->pulley = 0;
            p->velocity.y = 1.0f;
        } else {
            p->velocity.y = 0.0f;
            p->position.y = (float)(num40 * 16 + 22);
        }

        num42 = (float)(num39 * 16 + 8 - p->width / 2);
        if (p->pulley_dir == 1)
            num42 = (float)(num39 * 16 + 8 - p->width / 2);
        if (p->pulley_dir == 2)
            num42 = (float)(num39 * 16 + 8 - p->width / 2 + 6 * p->direction);

        if (i == sim->world.my_player) {
            sim->world.camera_x += p->position.x - num42;
            if (sim->world.camera_x < -32.0f)
                sim->world.camera_x = -32.0f;
            if (sim->world.camera_x > 32.0f)
                sim->world.camera_x = 32.0f;
        }

        p->position.x = num42;
        p->pulley_frame_counter += fabsf(p->velocity.y * 0.75f);
        if (p->velocity.y != 0.0f)
            p->pulley_frame_counter += 0.75f;
        if (p->pulley_frame_counter > 10.0f) {
            p->pulley_frame++;
            p->pulley_frame_counter = 0.0f;
        }
        if (p->pulley_frame > 1)
            p->pulley_frame = 0;

        p->can_carpet = 1;
        p->carpet_frame = -1;
        p->wing_time = (float)p->wing_time_max;
        p->rocket_time = p->rocket_time_max;
        p->rocket_delay = 0;
        p->rocket_frame = 0;
        p->can_rocket = 0;
        p->rocket_release = 0;
        rc = dash_movement_rope(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_update_control_holds(sim, p);
    }

    return TR_TICK_OK;
}

int tr_player_update_rope(tr_tick_sim_t *sim, int32_t slot)
{
    int rc = tr_player_rope_find_pulley(sim, slot);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_player_rope_pulley(sim, slot, NULL);
}

int tr_tick_player_update_rope(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_update_rope(sim, slot);
}
