/* PlayerSittingHelper: sitting on chairs, toilets, thrones, benches and
 * picnic tables. Oracle: GameContent/PlayerSittingHelper.cs 1-287,
 * Player.CanSnapToPosition / TryAllowingSnappingToPosition Player.cs
 * 27033-27066, Player.IsWithinSnappngRangeToTile 14754-14760, and
 * Main.sittingManager (DataStructures/AnchoredEntitiesCollection.cs).
 *
 * Main.sittingManager is not in the checkpoint: the player anchors are
 * cleared before the player loop (Main.cs 15236) and the NPC anchors before
 * the NPC loop (15299), so a fresh process starts with the NPC anchors the
 * oracle would carry from the tick before the checkpoint missing. */

#include "terraria/player/player.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/world.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/npc_sets.h"

#include <math.h>
#include <string.h>

enum { SIT_ANCHOR_CAP = TR_TICK_SIT_ANCHOR_CAP };

/* The anchors live in the sim (sit_players, sit_npcs, sit_sleepers). */

void tr_sitting_clear_player_anchors(tr_tick_sim_t *sim)
{
    /* Main.cs 15234-15236: sleepingManager and sittingManager player
     * anchors (no NPC sleeps). */
    sim->sit_players.n = 0;
    sim->sit_sleepers.n = 0;
}

void tr_sitting_clear_npc_anchors(tr_tick_sim_t *sim)
{
    sim->sit_npcs.n = 0;
}

void tr_sitting_add_npc(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* AnchoredEntitiesCollection.AddNPC. */
    tr_tick_anchor_list_t *a = &sim->sit_npcs;
    if (a->n < SIT_ANCHOR_CAP) {
        a->x[a->n] = x;
        a->y[a->n] = y;
        a->n++;
    }
}

static int32_t entities_in_coords(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* AnchoredEntitiesCollection.GetEntitiesInCoords. */
    const tr_tick_anchor_list_t *npcs = &sim->sit_npcs;
    const tr_tick_anchor_list_t *players = &sim->sit_players;
    int32_t num = 0;
    int32_t i;

    for (i = 0; i < npcs->n; i++)
        if (npcs->x[i] == x && npcs->y[i] == y)
            num++;
    for (i = 0; i < players->n; i++)
        if (players->x[i] == x && players->y[i] == y)
            num++;
    return num;
}

static int add_player(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *index)
{
    /* AddPlayerAndGetItsStackedIndexInCoords. */
    tr_tick_anchor_list_t *a = &sim->sit_players;
    *index = entities_in_coords(sim, x, y);
    if (a->n >= SIT_ANCHOR_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "sittingManager anchor cap");
    a->x[a->n] = x;
    a->y[a->n] = y;
    a->n++;
    return TR_TICK_OK;
}

static int tile_get(const tr_tick_sim_t *sim, int32_t x, int32_t y, uint16_t *type,
                    int *active, int16_t *fx, int16_t *fy)
{
    /* Framing.GetTileSafely: out of the world is an empty tile. */
    const tr_world_t *w;
    size_t id;

    *type = 0;
    *active = 0;
    *fx = 0;
    *fy = 0;
    if (!sim->ck)
        return 0;
    w = &sim->ck->world;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    *type = w->tile_type[id];
    *active = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
    *fx = w->state[id].frame_x;
    *fy = w->state[id].frame_y;
    return 1;
}

static int to_tile(float v)
{
    /* Vector2.ToTileCoordinates: (int)v >> 4. */
    return (int32_t)v >> 4;
}

/* PlayerSittingHelper.GetSittingTargetInfo PlayerSittingHelper.cs 116-284
 * with TileLoader.ModifySittingTargetInfo's vanilla Y + 1 (TileLoader.cs
 * 479-488). */
static int sitting_target_info(const tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t x,
                               int32_t y, int32_t *target_dir, float *sit_x, float *sit_y,
                               float *off_x, float *off_y, int *toilet)
{
    uint16_t type;
    int active;
    int16_t fx;
    int16_t fy;
    int32_t num = x;
    int32_t num2 = y;
    int32_t num3 = 6;
    float zx = 0.0f;
    float zy = 0.0f;

    *toilet = 0;
    *off_x = 0.0f;
    *off_y = 0.0f;
    *target_dir = 1;
    tile_get(sim, x, y, &type, &active, &fx, &fy);
    if (!active || (type != 15 && type != 497 && type != 89 && type != 102 && type != 487)) {
        *sit_x = 0.0f;
        *sit_y = 0.0f;
        return 0;
    }
    switch (type) {
    case 15:
    case 497: {
        int toilet_chair = type == 15 && (fy / 40 == 1 || fy / 40 == 20);
        int value = type == 15 && fy / 40 == 27;
        *off_y = (float)(value ? 4 : 0);
        if (fy % 40 != 0)
            num2--;
        *target_dir = -1;
        if (fx != 0)
            *target_dir = 1;
        if (toilet_chair || type == 497)
            *toilet = 1;
        break;
    }
    case 102: {
        int32_t num4 = fx / 18;
        int32_t num5 = fy / 18;
        if (num4 == 0)
            num++;
        if (num4 == 2)
            num--;
        if (num5 == 0)
            num2 += 2;
        if (num5 == 1)
            num2++;
        if (num5 == 3)
            num2--;
        *target_dir = p->direction;
        num3 = 0;
        break;
    }
    case 487: {
        int32_t num7 = fx % 72 / 18;
        if (num7 == 1)
            num--;
        if (num7 == 2)
            num++;
        if (fy / 18 != 0)
            num2--;
        *target_dir = num7 <= 1 ? 1 : -1;
        num3 = 0;
        *off_y -= 1.0f;
        break;
    }
    default: { /* 89 benches */
        float v1x = -4.0f, v1y = 2.0f;
        float v2x = 4.0f, v2y = 2.0f;
        float v3x = 0.0f, v3y = 2.0f;
        *target_dir = p->direction;
        num3 = 0;
        zx = -1.0f;
        switch (fx / 54) {
        case 0:
        case 2: case 14: case 15: case 17: case 20: case 21: case 22: case 23: case 25:
        case 26: case 27: case 28: case 35: case 37: case 38: case 39: case 40: case 41:
        case 42:
            v3y = v1y = v2y = 1.0f;
            break;
        case 1:
            v3y = 1.0f;
            break;
        case 3: case 4: case 5: case 7: case 8: case 9: case 10: case 11: case 12: case 13:
        case 16: case 18: case 19: case 36:
            v3y = v1y = v2y = 0.0f;
            break;
        case 6:
            v3y = v1y = v2y = -1.0f;
            break;
        case 24:
            v3y = 0.0f;
            v1y = -4.0f;
            v1x = 0.0f;
            v2x = 0.0f;
            v2y = -4.0f;
            break;
        default:
            break;
        }
        if (fy % 40 != 0)
            num2--;
        if ((fx % 54 == 0 && *target_dir == -1) || (fx % 54 == 36 && *target_dir == 1)) {
            *off_x = v1x;
            *off_y = v1y;
        } else if ((fx % 54 == 0 && *target_dir == 1) || (fx % 54 == 36 && *target_dir == -1)) {
            *off_x = v2x;
            *off_y = v2y;
        } else {
            *off_x = v3x;
            *off_y = v3y;
        }
        *off_x += 1.0f; /* zero2.X = 1 */
        break;
    }
    }
    num2 += 1;
    /* Point.ToWorldCoordinates(8, 16). */
    *sit_x = (float)(num * 16) + 8.0f;
    *sit_y = (float)(num2 * 16) + 16.0f;
    *sit_x += (float)(*target_dir * num3);
    *sit_x += zx;
    *sit_y += zy;
    return 1;
}

static void init_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, sim->ck ? &sim->ck->world : NULL);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
    ctx->up = sim->world.collision_up ? 1 : 0;
    ctx->down = sim->world.collision_down ? 1 : 0;
    ctx->stair = sim->world.collision_stair ? 1 : 0;
    ctx->stair_fall = sim->world.collision_stair_fall ? 1 : 0;
    ctx->sloping = sim->world.collision_sloping ? 1 : 0;
    ctx->honey = sim->world.collision_honey ? 1 : 0;
    ctx->shimmer = sim->world.collision_shimmer ? 1 : 0;
}

static void store_ctx(tr_tick_sim_t *sim, const tr_collision_ctx_t *ctx)
{
    sim->world.collision_up = ctx->up ? 1 : 0;
    sim->world.collision_down = ctx->down ? 1 : 0;
    sim->world.collision_stair = ctx->stair ? 1 : 0;
    sim->world.collision_stair_fall = ctx->stair_fall ? 1 : 0;
    sim->world.collision_sloping = ctx->sloping ? 1 : 0;
    sim->world.collision_honey = ctx->honey ? 1 : 0;
    sim->world.collision_shimmer = ctx->shimmer ? 1 : 0;
}

static int try_allow_snap(tr_tick_sim_t *sim, const tr_tick_player_t *p, float p1x, float p1y,
                          float p2x, float p2y)
{
    /* Player.TryAllowingSnappingToPosition Player.cs 27054-27066. */
    tr_collision_query_t cq;
    float vx = (float)(p->width - 2);

    init_cq(sim, &cq);
    if (tr_collision_can_hit(&cq, p1x + vx, p1y, 2, p->height, p2x, p2y, 2, p->height))
        return 1;
    if (tr_collision_can_hit(&cq, p1x + vx, p1y, 2, p->height, p2x + vx, p2y, 2, p->height))
        return 1;
    if (tr_collision_can_hit(&cq, p1x, p1y, 2, p->height, p2x, p2y, 2, p->height))
        return 1;
    return tr_collision_can_hit(&cq, p1x, p1y, 2, p->height, p2x + vx, p2y, 2, p->height);
}

static int can_snap_to_position(tr_tick_sim_t *sim, const tr_tick_player_t *p, float ox, float oy)
{
    /* Player.CanSnapToPosition Player.cs 27033-27052. */
    tr_collision_ctx_t ctx;
    tr_collision_query_t cq;
    tr_vec2_t pos;
    int can;
    int32_t num;

    fill_ctx(sim, &ctx);
    pos.x = p->position.x + ox;
    pos.y = p->position.y + oy;
    if (tr_collision_solid_collision(&ctx, pos, p->width, p->height))
        return 0;
    init_cq(sim, &cq);
    can = tr_collision_can_hit(&cq, p->position.x, p->position.y, p->width, p->height,
                               p->position.x + ox, p->position.y + oy, p->width, p->height);
    if (can)
        return 1;
    can = try_allow_snap(sim, p, p->position.x, p->position.y, p->position.x + ox,
                         p->position.y + oy);
    if (can)
        return 1;
    num = ox > 0.0f ? 1 : (ox < 0.0f ? -1 : 0);
    if (num != 0) {
        tr_vec2_t vel;
        tr_vec2_t got;
        vel.x = (float)(num * p->width);
        vel.y = 0.0f;
        pos.x = p->position.x;
        pos.y = p->position.y;
        got = tr_collision_tile_collision(&ctx, pos, vel, p->width, p->height, 1, 1,
                                          (int32_t)p->grav_dir);
        store_ctx(sim, &ctx);
        if (got.x == vel.x && got.y == vel.y)
            can = try_allow_snap(sim, p, p->position.x + vel.x, p->position.y,
                                 p->position.x + ox, p->position.y + oy);
    }
    return can;
}

int tr_player_within_snapping_range(const tr_tick_player_t *p, int32_t x, int32_t y,
                                    int32_t dist)
{
    /* Player.IsWithinSnappngRangeToTile Player.cs 14754-14760. */
    float dx = (float)(x * 16 + 8) - (p->position.x + (float)(p->width / 2));
    float dy = (float)(y * 16 + 8) - (p->position.y + (float)p->height - 16.0f);
    return (float)sqrt((double)(dx * dx + dy * dy)) <= (float)dist;
}

void tr_player_sit_up(tr_tick_player_t *p)
{
    /* PlayerSittingHelper.SitUp PlayerSittingHelper.cs 70-80; NetMessage is
     * netMode 1. */
    if (!p->sitting.is_sitting)
        return;
    p->sitting.is_sitting = 0;
    p->sitting.offset_for_seat.x = 0.0f;
    p->sitting.offset_for_seat.y = 0.0f;
    p->sitting.sitting_index = -1;
    p->sitting.details.is_a_toilet = 0;
}

int tr_player_sit_down(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x, int32_t y)
{
    /* PlayerSittingHelper.SitDown PlayerSittingHelper.cs 82-114. */
    int32_t dir;
    float sx;
    float sy;
    float ox;
    float oy;
    int toilet;
    float bx;
    float by;
    int rc;

    if (!sitting_target_info(sim, p, x, y, &dir, &sx, &sy, &ox, &oy, &toilet))
        return TR_TICK_OK;
    bx = p->position.x + (float)(p->width / 2);
    by = p->position.y + (float)p->height;
    if (!can_snap_to_position(sim, p, sx - bx, sy - by))
        return TR_TICK_OK;
    if (entities_in_coords(sim, to_tile(sx), to_tile(sy - 2.0f)) >= 2)
        return TR_TICK_OK;
    if (p->sitting.is_sitting && bx == sx && by == sy) {
        tr_player_sit_up(p);
        return TR_TICK_OK;
    }
    tr_player_stop_vanity_actions(p);
    rc = tr_player_remove_all_grappling_hooks(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->mount.active) {
        rc = tr_mount_dismount(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* player.Bottom = playerSittingPosition. */
    p->position.x = sx - (float)(p->width / 2);
    p->position.y = sy - (float)p->height;
    rc = tr_player_change_dir(sim, p, dir);
    if (rc != TR_TICK_OK)
        return rc;
    p->sitting.is_sitting = 1;
    p->sitting.details.is_a_toilet = (uint8_t)toilet;
    p->sitting.offset_for_seat.x = ox;
    p->sitting.offset_for_seat.y = oy;
    rc = add_player(sim, x, y, &p->sitting.sitting_index);
    if (rc != TR_TICK_OK)
        return rc;
    p->velocity.x = 0.0f;
    p->velocity.y = 0.0f;
    p->grav_dir = 1.0f;
    return TR_TICK_OK;
}

int tr_player_update_sitting(tr_tick_sim_t *sim, int32_t slot)
{
    /* PlayerSittingHelper.UpdateSitting PlayerSittingHelper.cs 45-68,
     * Player.cs 21795. */
    tr_tick_player_t *p;
    int32_t cx;
    int32_t cy;
    int32_t dir;
    float sx;
    float sy;
    float ox;
    float oy;
    int toilet;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= sim->player_count || slot >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_ERR_SLOT;
    p = &sim->players[slot];
    if (!p->sitting.is_sitting)
        return TR_TICK_OK;
    cx = to_tile(p->position.x + (float)(p->width / 2));
    cy = to_tile(p->position.y + (float)p->height + -2.0f);
    if (!sitting_target_info(sim, p, cx, cy, &dir, &sx, &sy, &ox, &oy, &toilet)) {
        tr_player_sit_up(p);
        return TR_TICK_OK;
    }
    if (p->control_left || p->control_right || p->control_up || p->control_down
        || p->control_jump || p->pulley || p->mount.active || dir != p->direction)
        tr_player_sit_up(p);
    if (entities_in_coords(sim, cx, cy) >= 2)
        tr_player_sit_up(p);
    if (p->sitting.is_sitting) {
        p->sitting.offset_for_seat.x = ox;
        p->sitting.offset_for_seat.y = oy;
        p->sitting.details.is_a_toilet = (uint8_t)toilet;
        return add_player(sim, cx, cy, &p->sitting.sitting_index);
    }
    return TR_TICK_OK;
}

/* ---- PlayerSleepingHelper (GameContent/PlayerSleepingHelper.cs) -------- */

static int32_t sleepers_in_coords(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* sleepingManager.GetNextPlayerStackIndexInCoords: players only. */
    const tr_tick_anchor_list_t *a = &sim->sit_sleepers;
    int32_t num = 0;
    int32_t i;

    for (i = 0; i < a->n; i++)
        if (a->x[i] == x && a->y[i] == y)
            num++;
    return num;
}

static int add_sleeper(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *index)
{
    tr_tick_anchor_list_t *a = &sim->sit_sleepers;
    *index = sleepers_in_coords(sim, x, y);
    if (a->n >= SIT_ANCHOR_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "sleepingManager anchor cap");
    a->x[a->n] = x;
    a->y[a->n] = y;
    a->n++;
    return TR_TICK_OK;
}

static void bed_offset(int32_t style, float *vx, float *vy)
{
    /* SetOffsetbyBed PlayerSleepingHelper.cs 207-254. */
    float x = -9.0f, y = 1.0f;
    switch (style) {
    case 8: case 11: x = -11.0f; y = 1.0f; break;
    case 10: x = -9.0f; y = -1.0f; break;
    case 13: case 38: x = -11.0f; y = -3.0f; break;
    case 15: case 16: case 17: x = -7.0f; y = -3.0f; break;
    case 18: x = -9.0f; y = -3.0f; break;
    case 19: x = -3.0f; y = -1.0f; break;
    case 20: x = -9.0f; y = -5.0f; break;
    case 21: case 28: x = -9.0f; y = 5.0f; break;
    case 22: case 24: case 25: x = -7.0f; y = 1.0f; break;
    case 23: x = -5.0f; y = -1.0f; break;
    case 27: case 30: x = -9.0f; y = 3.0f; break;
    case 29: x = -11.0f; y = -1.0f; break;
    case 31: x = -7.0f; y = 5.0f; break;
    case 32: x = -7.0f; y = -1.0f; break;
    case 34: case 35: case 36: case 37: x = -13.0f; y = 1.0f; break;
    default: break;
    }
    *vx = x;
    *vy = y;
}

/* GetSleepingTargetInfo PlayerSleepingHelper.cs 160-205; vanilla
 * TileLoader.ModifySleepingTargetInfo is a no-op. */
static int sleeping_target_info(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                                int32_t *target_dir, float *ax, float *ay, float *vx,
                                float *vy)
{
    uint16_t type;
    int active;
    int16_t fx, fy;
    int32_t num, num2, num3, num4;

    tile_get(sim, x, y, &type, &active, &fx, &fy);
    *target_dir = 1;
    *ax = 0.0f;
    *ay = 0.0f;
    *vx = 0.0f;
    *vy = 0.0f;
    if (!(type < TR_TILE_SETS_COUNT && tr_tile_sets_can_be_slept_in((int32_t)type)) || !active)
        return 0;
    num = y;
    num2 = x - fx % 72 / 18;
    if (fy % 36 != 0)
        num--;
    num3 = fx / 72;
    num4 = num2;
    if (num3 == 0) {
        *target_dir = -1;
        num4++;
    } else if (num3 == 1) {
        num4 += 2;
    }
    bed_offset(fy / 36, vx, vy);
    /* new Point(num4, num + 1).ToWorldCoordinates(8, 16). */
    *ax = (float)(num4 * 16) + 8.0f;
    *ay = (float)((num + 1) * 16) + 16.0f;
    return 1;
}

void tr_player_stop_sleeping(tr_tick_player_t *p)
{
    /* StopSleeping PlayerSleepingHelper.cs 112-123 with
     * SetIsSleepingAndAdjustPlayerRotation(false) 45-56; NetMessage 13 is
     * a netMode 0 no-op. */
    if (!p->sleeping.is_sleeping)
        return;
    p->sleeping.is_sleeping = 0;
    p->full_rotation = 0.0f;
    p->sleeping.visual_offset_of_bed_base.x = 0.0f;
    p->sleeping.visual_offset_of_bed_base.y = 0.0f;
    p->sleeping.time_sleeping = 0;
    p->sleeping.sleeping_index = -1;
}

void tr_player_stop_vanity_actions(tr_tick_player_t *p)
{
    /* Player.StopVanityActions Player.cs 27064-27069. */
    p->is_petting_animal = 0;
    p->is_the_animal_being_pet_small = 0;
    tr_player_sit_up(p);
    tr_player_stop_sleeping(p);
}

int tr_player_start_sleeping(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x, int32_t y)
{
    /* StartSleeping PlayerSleepingHelper.cs 125-158. */
    int32_t dir;
    float ax, ay, vx, vy, bx, by;
    int ok;
    int32_t i;
    int rc;

    (void)sleeping_target_info(sim, x, y, &dir, &ax, &ay, &vx, &vy);
    bx = p->position.x + (float)(p->width / 2);
    by = p->position.y + (float)p->height;
    ok = can_snap_to_position(sim, p, ax - bx, ay - by);
    if (ok)
        ok = sleepers_in_coords(sim, to_tile(ax), to_tile(ay - 2.0f)) < 2;
    if (!ok)
        return TR_TICK_OK;
    if (p->sleeping.is_sleeping && bx == ax && by == ay) {
        tr_player_stop_sleeping(p);
        return TR_TICK_OK;
    }
    tr_player_stop_vanity_actions(p);
    rc = tr_player_remove_all_grappling_hooks(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    /* RemoveAllFishingBobbers Player.cs 27159-27165. */
    for (i = 0; i < 1000 && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        tr_tick_projectile_t *pr = &sim->projectiles[i];
        if (pr->active && pr->owner == p->who_am_i && pr->bobber) {
            rc = tr_projectile_kill(sim, pr);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (p->mount.active) {
        rc = tr_mount_dismount(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->position.x = ax - (float)(p->width / 2);
    p->position.y = ay - (float)p->height;
    rc = tr_player_change_dir(sim, p, dir);
    if (rc != TR_TICK_OK)
        return rc;
    rc = add_sleeper(sim, x, y, &p->sleeping.sleeping_index);
    if (rc != TR_TICK_OK)
        return rc;
    p->velocity.x = 0.0f;
    p->velocity.y = 0.0f;
    p->grav_dir = 1.0f;
    if (!p->sleeping.is_sleeping) {
        p->sleeping.is_sleeping = 1;
        p->full_rotation = 1.5707964f * (float)(-p->direction);
    }
    p->sleeping.visual_offset_of_bed_base.x = vx;
    p->sleeping.visual_offset_of_bed_base.y = vy;
    return TR_TICK_OK;
}

int tr_tick_any_active_boss_npc(tr_tick_sim_t *sim)
{
    /* CurrentFrameFlags.AnyActiveBossNPC: npc.active && (boss ||
     * NPCID.Sets.DangerThatPreventsOtherDangers). */
    if (!sim->frame_any_active_boss_ready) {
        int32_t i;
        int any = 0;
        for (i = 0; i < 200 && i < TR_TICK_SIM_NPC_CAP; i++) {
            const tr_tick_npc_t *n = &sim->npcs[i];
            if (n->active && (n->boss || (n->type >= 0
                                          && tr_npc_sets_danger_that_prevents_other_dangers(n->type))))
                any = 1;
        }
        sim->frame_any_active_boss_npc = any;
        sim->frame_any_active_boss_ready = 1;
    }
    return sim->frame_any_active_boss_npc;
}

static int danger_quick(const tr_tick_sim_t *sim)
{
    /* NPC.AnyDanger(quickBossNPCCheck: true) NPC.cs 64704-64740. */
    if (sim->world.npc_moon_lord_countdown > 0)
        return 1;
    if (sim->world.invasion_type > 0)
        return 1;
    if (sim->world.snow_moon || sim->world.pumpkin_moon || sim->world.dd2_event_ongoing)
        return 1;
    return tr_tick_any_active_boss_npc((tr_tick_sim_t *)sim);
}

int tr_player_update_sleeping_state(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* UpdateState PlayerSleepingHelper.cs 58-110 (Player.cs 21792). */
    int32_t cx, cy, dir;
    float ax, ay, vx, vy;
    int flag = 0;

    if (!p->sleeping.is_sleeping) {
        p->sleeping.time_sleeping = 0;
        return TR_TICK_OK;
    }
    p->sleeping.time_sleeping++;
    if (danger_quick(sim) || (sim->world.blood_moon && !sim->world.day_time)
        || (sim->world.eclipse && sim->world.day_time) || p->item_animation > 0)
        p->sleeping.time_sleeping = 0;
    cx = to_tile(p->position.x + (float)(p->width / 2));
    cy = to_tile(p->position.y + (float)p->height + -2.0f);
    if (!sleeping_target_info(sim, cx, cy, &dir, &ax, &ay, &vx, &vy)) {
        tr_player_stop_sleeping(p);
        return TR_TICK_OK;
    }
    if (p->control_left || p->control_right || p->control_up || p->control_down
        || p->control_jump || p->pulley || p->mount.active || dir != p->direction)
        tr_player_stop_sleeping(p);
    if (p->item_animation > 0) {
        const tr_tick_item_t *held;
        if (p->selected_item < 0 || p->selected_item > 58)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "HeldItem slot %d",
                                    (int)p->selected_item);
        held = &p->inventory[p->selected_item];
        if (held->damage > 0 && !held->no_melee)
            flag = 1;
        if (held->fishing_pole > 0)
            flag = 1;
        if (!tr_item_sets_forces_breaks_sleeping_is_null(held->type))
            flag = tr_item_sets_forces_breaks_sleeping(held->type);
    }
    if (flag)
        tr_player_stop_sleeping(p);
    if (sleepers_in_coords(sim, cx, cy) >= 2)
        tr_player_stop_sleeping(p);
    if (p->sleeping.is_sleeping) {
        p->sleeping.visual_offset_of_bed_base.x = vx;
        p->sleeping.visual_offset_of_bed_base.y = vy;
        return add_sleeper(sim, cx, cy, &p->sleeping.sleeping_index);
    }
    return TR_TICK_OK;
}
