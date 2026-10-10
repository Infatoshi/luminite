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

#include <math.h>
#include <string.h>

enum { SIT_ANCHOR_CAP = 512 };

static struct {
    int32_t n;
    int32_t x[SIT_ANCHOR_CAP];
    int32_t y[SIT_ANCHOR_CAP];
} s_players, s_npcs;

void tr_sitting_clear_player_anchors(void)
{
    s_players.n = 0;
}

void tr_sitting_clear_npc_anchors(void)
{
    s_npcs.n = 0;
}

void tr_sitting_add_npc(int32_t x, int32_t y)
{
    /* AnchoredEntitiesCollection.AddNPC. */
    if (s_npcs.n < SIT_ANCHOR_CAP) {
        s_npcs.x[s_npcs.n] = x;
        s_npcs.y[s_npcs.n] = y;
        s_npcs.n++;
    }
}

static int32_t entities_in_coords(int32_t x, int32_t y)
{
    /* AnchoredEntitiesCollection.GetEntitiesInCoords. */
    int32_t num = 0;
    int32_t i;

    for (i = 0; i < s_npcs.n; i++)
        if (s_npcs.x[i] == x && s_npcs.y[i] == y)
            num++;
    for (i = 0; i < s_players.n; i++)
        if (s_players.x[i] == x && s_players.y[i] == y)
            num++;
    return num;
}

static int add_player(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *index)
{
    /* AddPlayerAndGetItsStackedIndexInCoords. */
    *index = entities_in_coords(x, y);
    if (s_players.n >= SIT_ANCHOR_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "sittingManager anchor cap");
    s_players.x[s_players.n] = x;
    s_players.y[s_players.n] = y;
    s_players.n++;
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
    if (entities_in_coords(to_tile(sx), to_tile(sy - 2.0f)) >= 2)
        return TR_TICK_OK;
    if (p->sitting.is_sitting && bx == sx && by == sy) {
        tr_player_sit_up(p);
        return TR_TICK_OK;
    }
    /* StopVanityActions (petting, SitUp, StopSleeping). */
    p->is_petting_animal = 0;
    p->is_the_animal_being_pet_small = 0;
    tr_player_sit_up(p);
    if (p->sleeping.is_sleeping)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SitDown StopSleeping Player.cs:27072");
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
    if (entities_in_coords(cx, cy) >= 2)
        tr_player_sit_up(p);
    if (p->sitting.is_sitting) {
        p->sitting.offset_for_seat.x = ox;
        p->sitting.offset_for_seat.y = oy;
        p->sitting.details.is_a_toilet = (uint8_t)toilet;
        return add_player(sim, cx, cy, &p->sitting.sitting_index);
    }
    return TR_TICK_OK;
}
