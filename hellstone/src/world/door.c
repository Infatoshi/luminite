/* WorldGen.OpenDoor / CloseDoor and Player.LookForTileInteractions door arm.
 * Oracle: WorldGen.cs 27207-27344, 19824-19914; Player.cs 25773-26942.
 * Unreached arms stay fail-closed. Dedicated-server: SoundEngine is a no-op.
 */

#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/world/door.h"
#include "terraria/item/item.h"
#include "terraria/world/wiring.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/world/game_mode.h"
#include "world_update_priv.h"

#include "terraria/player/player.h"
#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum {
    TR_DOOR_CLOSED = 10,
    TR_DOOR_OPEN = 11,
    TR_DOOR_SITE_CLOSE_FRAME = 19890u
};

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tid(w, x, y)];
}

static int16_t tile_frame_x(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tid(w, x, y)].frame_x;
}

static int16_t tile_frame_y(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tid(w, x, y)].frame_y;
}

static void dirty_xy(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (sim && sim->ck)
        tr_tick_mark_tile_dirty(sim->ck, x, y);
}

static tr_tile_color_cache_t block_color(const tr_world_t *w, int32_t x,
                                         int32_t y)
{
    tr_tile_color_cache_t c;
    size_t id;

    c.color = 0;
    c.fullbright = 0;
    c.invisible = 0;
    if (!tile_in(w, x, y))
        return c;
    id = tid(w, x, y);
    c.color = (uint8_t)((w->state[id].bits & TR_STATE_TILE_COLOR_MASK)
                        >> TR_STATE_TILE_COLOR_SHIFT);
    if (w->visibility) {
        c.fullbright = (w->visibility[id] & TR_VIS_TILE_FULLBRIGHT) != 0;
        c.invisible = (w->visibility[id] & TR_VIS_TILE_INVISIBLE) != 0;
    }
    return c;
}

static void set_active(tr_world_t *w, int32_t x, int32_t y, int on)
{
    size_t id;

    if (!tile_in(w, x, y))
        return;
    id = tid(w, x, y);
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

/* TileLoader.IsLockedDoor. WorldGen.cs:51106. */
/* WorldGen.UnlockDoor WorldGen.cs 27181-27205: walk up to the frameY 594
 * top, shift the three tiles to the unlocked frames, 4 dust 11 each. */
static int unlock_door(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = &sim->ck->world;
    int32_t num = j, k, l;
    if (!tile_in(w, i, num))
        return TR_TICK_OK;
    while (tile_frame_y(w, i, num) != 594) {
        num--;
        if (!tile_in(w, i, num) || tile_frame_y(w, i, num) < 594 || num <= 0)
            return TR_TICK_OK;
    }
    for (k = num; k <= num + 2; k++) {
        if (!tile_in(w, i, k))
            continue;
        w->state[tr_tile_id(w, i, k)].frame_y = (int16_t)(tile_frame_y(w, i, k) + 54);
        tr_tick_mark_tile_dirty(sim->ck, i, k);
        for (l = 0; l < 4; l++) {
            int32_t slot = -1;
            int rc = tr_npc_dust_new(sim, (float)(i * 16), (float)(k * 16), 16, 16, 11, 0.0f,
                                     0.0f, 0, 0, 0, 0, 0, 1.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

/* TileEntity.IsOccupied DataStructures/TileEntity.cs 146-158 */
static int te_is_occupied(const tr_tick_sim_t *sim, int32_t id, int32_t *who)
{
    int32_t i;
    *who = -1;
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        const tr_tick_player_t *q = &sim->players[i];
        if (q->active && !q->dead && q->tile_entity_anchor.interact_entity_id == id) {
            *who = i;
            return 1;
        }
    }
    return 0;
}

/* TEDisplayDoll.OnPlayerInteraction GameContent/Tile_Entities/TEDisplayDoll.cs 253-267
 * TEHatRack.OnPlayerInteraction GameContent/Tile_Entities/TEHatRack.cs 279-291
 * TileEntity.BasicOpenCloseInteraction DataStructures/TileEntity.cs 175-209 (netMode != 1 arm)
 * TileEntity.SetInteractionAnchor DataStructures/TileEntity.cs 211-229 */
static int te_doll_rack_interaction(tr_tick_sim_t *sim, tr_tick_player_t *p, uint16_t type,
                                    int32_t click_x, int32_t click_y)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t num = click_x;
    int32_t num2 = click_y;
    int32_t id = -1;
    int32_t who = -1;
    int rc;

    if (sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BasicOpenCloseInteraction netMode 1 TileEntity.cs:192");
    if (type == 470) {
        if ((int32_t)tile_frame_x(w, num, num2) % 36 != 0)
            num--;
        num2 -= (int32_t)tile_frame_y(w, num, num2) / 18;
        rc = tr_tick_te_find(sim, num, num2,
                             sim->world.tile_entities_te_display_doll_my_entity_id, &id);
    } else {
        num -= (int32_t)tile_frame_x(w, num, num2) % 54 / 18;
        num2 -= (int32_t)tile_frame_y(w, num, num2) / 18;
        rc = tr_tick_te_find(sim, num, num2,
                             sim->world.tile_entities_te_hat_rack_my_entity_id, &id);
    }
    if (rc != TR_TICK_OK)
        return rc;
    if (id == -1)
        return TR_TICK_OK;
    num2++;
    if (type == 470)
        sim->world.tile_entities_te_display_doll_accessory_target_slot = 3;
    else
        num++;
    /* player.CloseSign() Player.cs 27131-27139. */
    if (p->sign > -1) {
        p->sign = -1;
        sim->world.edit_sign = 0;
        rc = tr_tick_sim_intern_empty(sim, &sim->world.npc_chat_text);
        if (rc != TR_TICK_OK)
            return rc;
    }
    sim->world.stack_split = 600;
    p->quick_grapple_cooldown = 3; /* GamepadEnableGrappleCooldown. */
    if (te_is_occupied(sim, id, &who)) {
        if (who == p->who_am_i) {
            rc = tr_recipe_find_recipes(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
            p->tile_entity_anchor.interact_entity_id = -1;
            p->tile_entity_anchor.x = -1;
            p->tile_entity_anchor.y = -1;
        }
        return TR_TICK_OK;
    }
    /* SetInteractionAnchor: chest -1, SetTalkNPC(-1) (talkNPC only for -1;
     * shopping settings unbound), the inventory opens for the local player;
     * CreativeMenu, input triggers and the sound are presentation. */
    p->chest = -1;
    if (p->who_am_i >= 0 && p->who_am_i < TR_TICK_SIM_PLAYER_CAP)
        sim->player_talk_npc[p->who_am_i] = -1;
    if (p->who_am_i == sim->world.my_player) {
        sim->world.player_inventory = 1;
        sim->world.rec_big_list = 0;
    }
    p->tile_entity_anchor.interact_entity_id = id;
    p->tile_entity_anchor.x = num;
    p->tile_entity_anchor.y = num2;
    return TR_TICK_OK;
}

static int is_locked_door(const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t fy;
    int32_t fx;

    if (tile_type_at(w, x, y) != TR_DOOR_CLOSED)
        return 0;
    fy = (int32_t)tile_frame_y(w, x, y);
    fx = (int32_t)tile_frame_x(w, x, y);
    if (fy >= 594 && fy <= 646)
        return fx < 54;
    return 0;
}

/* TileLoader.OpenDoorID. TileLoader.cs:399. Vanilla closed door 10. */
static int32_t open_door_id(const tr_world_t *w, int32_t x, int32_t y)
{
    uint16_t type;
    int32_t fy;
    int32_t fx;

    type = tile_type_at(w, x, y);
    if (type == TR_DOOR_CLOSED) {
        fy = (int32_t)tile_frame_y(w, x, y);
        fx = (int32_t)tile_frame_x(w, x, y);
        if (fy < 594 || fy > 646 || fx >= 54)
            return TR_DOOR_OPEN;
        return -1;
    }
    return -1;
}

/* TileLoader.CloseDoorID. TileLoader.cs:414. Vanilla open door 11. */
static int32_t close_door_id(const tr_world_t *w, int32_t x, int32_t y)
{
    uint16_t type;

    type = tile_type_at(w, x, y);
    if (type == TR_DOOR_OPEN)
        return TR_DOOR_CLOSED;
    return -1;
}

/* TileLoader.IsClosedDoor. TileLoader.cs:435. */
static int is_closed_door(uint16_t type)
{
    if (type == TR_DOOR_CLOSED)
        return 1;
    if (type < 693 && tr_tile_sets_open_door_id((int32_t)type) > -1)
        return 1;
    return 0;
}

/* WorldGen.cs:27271. Cut plants OpenDoor will KillTile. */
static int door_open_cuttable(tr_tick_sim_t *sim, uint16_t type)
{
    if (type < 699 && sim->world.tile_cut[type])
        return 1;
    switch (type) {
    case 3:
    case 24:
    case 52:
    case 61:
    case 62:
    case 69:
    case 655:
    case 71:
    case 73:
    case 74:
    case 110:
    case 113:
    case 115:
    case 165:
        return 1;
    default:
        return 0;
    }
}

static int frame_rect(tr_tick_sim_t *sim, int32_t x0, int32_t y0, int32_t x1,
                      int32_t y1)
{
    int32_t x;
    int32_t y;
    int rc;

    for (x = x0; x <= x1; x++) {
        for (y = y0; y <= y1; y++) {
            rc = tr_tick_tile_frame_ex(sim, x, y, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int write_open_cell(tr_tick_sim_t *sim, int32_t x, int32_t y,
                           uint16_t open_id, int16_t fx, int16_t fy,
                           tr_tile_color_cache_t cache)
{
    tr_world_t *w;
    size_t id;

    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "OpenDoor tile OOB WorldGen.cs:27293 at %d,%d",
                                x, y);
    id = tid(w, x, y);
    w->tile_type[id] = open_id;
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->state[id].frame_x = fx;
    w->state[id].frame_y = fy;
    tr_worldgen_use_block_colors(w, id, cache);
    dirty_xy(sim, x, y);
    return TR_TICK_OK;
}

int tr_world_open_door(tr_tick_sim_t *sim, int32_t i, int32_t j,
                       int32_t direction, int *opened)
{
    tr_world_t *w;
    int32_t num3;
    int32_t num4;
    int32_t num;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int16_t num2;
    int32_t k;
    int32_t oid;
    uint16_t open_id;
    tr_tile_color_cache_t cache;
    tr_tile_color_cache_t cache2;
    tr_tile_color_cache_t cache3;
    int rc;

    if (opened)
        *opened = 0;
    if (!sim || !sim->ck)
        return TR_TICK_ERR_ARG;
    w = &sim->ck->world;
    if (!tile_in(w, i, j))
        return TR_TICK_OK;
    oid = open_door_id(w, i, j);
    if (oid < 0)
        return TR_TICK_OK;
    if (is_locked_door(w, i, j))
        return TR_TICK_OK;

    num2 = 0;
    num3 = (int32_t)tile_frame_y(w, i, j);
    num4 = 0;
    while (num3 >= 54) {
        num3 -= 54;
        num4++;
    }
    if (tile_frame_x(w, i, j) >= 54) {
        int32_t num5 = (int32_t)tile_frame_x(w, i, j) / 54;
        num4 += 36 * num5;
        num2 = (int16_t)(num2 + (int16_t)(72 * num5));
    }
    num = j - num3 / 18;
    num6 = i;
    cache = block_color(w, num6, num);
    cache2 = block_color(w, num6, num + 1);
    cache3 = block_color(w, num6, num + 2);
    if (direction == -1) {
        num6 = i - 1;
        num2 = (int16_t)(num2 + 36);
        num7 = i - 1;
    } else {
        num6 = i;
        num7 = i + 1;
    }

    for (k = num; k < num + 3; k++) {
        if (!tile_in(w, num7, k))
            continue;
        if (tile_active(w, num7, k)) {
            uint16_t t = tile_type_at(w, num7, k);
            int krc;
            if (!door_open_cuttable(sim, t))
                return TR_TICK_OK;
            /* WorldGen.cs 27274: grass, vines and the like in the swing
             * are killed. */
            krc = tr_tick_kill_tile(sim, num7, k);
            if (krc != TR_TICK_OK)
                return krc;
        }
    }

    if (sim->world.net_mode != 1 && sim->world.wiring_running) {
        /* WorldGen.cs 27277-27284. */
        int32_t sx, sy;
        for (sx = num6; sx <= num6 + 1; sx++)
            for (sy = num; sy < num + 3; sy++) {
                int src = tr_wiring_skip_wire(sim, sx, sy);
                if (src != TR_TICK_OK)
                    return src;
            }
    }

    num8 = num4 % 36 * 54;
    /* SoundEngine.PlaySound(8) WorldGen.cs:27288. dedServ no-op. */
    open_id = (uint16_t)oid;

    rc = write_open_cell(sim, num6, num, open_id, num2, (int16_t)num8, cache);
    if (rc != TR_TICK_OK)
        return rc;
    rc = write_open_cell(sim, num6 + 1, num, open_id, (int16_t)(num2 + 18),
                         (int16_t)num8, cache);
    if (rc != TR_TICK_OK)
        return rc;
    rc = write_open_cell(sim, num6, num + 1, open_id, num2,
                         (int16_t)(num8 + 18), cache2);
    if (rc != TR_TICK_OK)
        return rc;
    rc = write_open_cell(sim, num6 + 1, num + 1, open_id,
                         (int16_t)(num2 + 18), (int16_t)(num8 + 18), cache2);
    if (rc != TR_TICK_OK)
        return rc;
    rc = write_open_cell(sim, num6, num + 2, open_id, num2,
                         (int16_t)(num8 + 36), cache3);
    if (rc != TR_TICK_OK)
        return rc;
    rc = write_open_cell(sim, num6 + 1, num + 2, open_id,
                         (int16_t)(num2 + 18), (int16_t)(num8 + 36), cache3);
    if (rc != TR_TICK_OK)
        return rc;

    rc = frame_rect(sim, num6 - 1, num - 1, num6 + 2, num + 2);
    if (rc != TR_TICK_OK)
        return rc;
    if (opened)
        *opened = 1;
    return TR_TICK_OK;
}

static int fill_empty_tile_query(tr_tick_sim_t *sim, tr_collision_query_t *cq,
                                 tr_cq_entity_t *players, tr_cq_entity_t *npcs)
{
    int32_t i;
    int32_t n;

    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
    n = sim->player_count;
    if (n > TR_CQ_MAX_PLAYERS)
        n = TR_CQ_MAX_PLAYERS;
    for (i = 0; i < n; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        players[i].active = p->active;
        players[i].dead = p->dead;
        players[i].ghost = p->ghost;
        players[i].x = (int32_t)p->position.x;
        players[i].y = (int32_t)p->position.y;
        players[i].width = p->width;
        players[i].height = p->height;
    }
    cq->players = players;
    cq->player_count = n;
    n = sim->npc_count;
    if (n > TR_CQ_MAX_NPCS)
        n = TR_CQ_MAX_NPCS;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *npc = &sim->npcs[i];
        npcs[i].active = npc->active;
        npcs[i].dead = 0;
        npcs[i].ghost = 0;
        npcs[i].x = (int32_t)npc->position.x;
        npcs[i].y = (int32_t)npc->position.y;
        npcs[i].width = npc->width;
        npcs[i].height = npc->height;
    }
    cq->npcs = npcs;
    cq->npc_count = n;
    return TR_TICK_OK;
}

int tr_world_close_door(tr_tick_sim_t *sim, int32_t i, int32_t j, int forced,
                        int *closed)
{
    tr_world_t *w;
    int32_t frame_x;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t cid;
    uint16_t close_id;
    int32_t l;
    int32_t m;
    int rc;
    tr_collision_query_t cq;
    tr_cq_entity_t players[TR_CQ_MAX_PLAYERS];
    tr_cq_entity_t npcs[TR_CQ_MAX_NPCS];

    if (closed)
        *closed = 0;
    if (!sim || !sim->ck)
        return TR_TICK_ERR_ARG;
    w = &sim->ck->world;
    if (!tile_in(w, i, j))
        return TR_TICK_OK;
    cid = close_door_id(w, i, j);
    if (cid < 0)
        return TR_TICK_OK;

    frame_x = (int32_t)tile_frame_x(w, i, j);
    num4 = (int32_t)tile_frame_y(w, i, j);
    num5 = 0;
    num6 = 0;
    while (num4 >= 54) {
        num4 -= 54;
        num5++;
    }
    if (frame_x >= 72) {
        num5 += 36 * (frame_x / 72);
        num6 += 54 * (frame_x / 72);
    }
    (void)num5;
    num3 = j - num4 / 18;
    num2 = i;
    num = 1;
    switch (frame_x % 72) {
    case 0:
        num2 = i;
        num = 1;
        break;
    case 18:
        num2 = i - 1;
        num = 1;
        break;
    case 36:
        num2 = i + 1;
        num = -1;
        break;
    case 54:
        num2 = i;
        num = -1;
        break;
    default:
        /* WorldGen.cs 19825-19826 initial values stand (num 0, num2 i). */
        num2 = i;
        num = 0;
        break;
    }
    num7 = num2;
    if (num == -1)
        num7 = num2 - 1;

    if (!forced) {
        fill_empty_tile_query(sim, &cq, players, npcs);
        for (l = num3; l < num3 + 3; l++) {
            int empty = 0;
            int qrc = tr_collision_empty_tile(&cq, num2, l, 1, &empty);
            if (qrc != TR_CQ_OK)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "CloseDoor EmptyTile threw Collision.cs:960 at %d,%d",
                                        num2, l);
            if (!empty)
                return TR_TICK_OK;
        }
    }

    close_id = (uint16_t)cid;
    for (l = num7; l < num7 + 2; l++) {
        for (m = num3; m < num3 + 3; m++) {
            if (!tile_in(w, l, m))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "CloseDoor tile OOB WorldGen.cs:19883 at %d,%d",
                                        l, m);
            if (l == num2) {
                int32_t draw;
                w->tile_type[tid(w, l, m)] = close_id;
                draw = tr_rng_next_max(&sim->gen_rand, 3, TR_DOOR_SITE_CLOSE_FRAME);
                w->state[tid(w, l, m)].frame_x =
                    (int16_t)(draw * 18 + num6);
            } else {
                set_active(w, l, m, 0);
            }
            dirty_xy(sim, l, m);
        }
    }

    if (sim->world.net_mode != 1 && sim->world.wiring_running) {
        /* WorldGen.cs:19901-19904. */
        for (m = num3; m < num3 + 3; m++) {
            rc = tr_wiring_skip_wire(sim, num2, m);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    rc = frame_rect(sim, num2 - 1, num3 - 1, num2 + 1, num3 + 2);
    if (rc != TR_TICK_OK)
        return rc;
    /* SoundEngine.PlaySound(9) WorldGen.cs:19913. dedServ no-op. */
    if (closed)
        *closed = 1;
    return TR_TICK_OK;
}

static int in_tile_interaction_range(const tr_tick_sim_t *sim,
                                     const tr_tick_player_t *p, int32_t target_x,
                                     int32_t target_y)
{
    int32_t x;
    int32_t y;
    int32_t limit = 20;

    x = sim->world.player_tile_range_x;
    y = sim->world.player_tile_range_y;
    if (x > limit)
        x = limit;
    if (y > limit)
        y = limit;
    if (p->position.x / 16.0f - (float)x <= (float)target_x
        && (p->position.x + (float)p->width) / 16.0f + (float)x - 1.0f
               >= (float)target_x
        && p->position.y / 16.0f - (float)y <= (float)target_y)
        return (p->position.y + (float)p->height) / 16.0f + (float)y - 2.0f
               >= (float)target_y;
    return 0;
}

int tr_player_in_tile_interaction_range(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                        int32_t target_x, int32_t target_y)
{
    /* Player.IsInTileInteractionRange(TileReachCheckSettings.Simple) Player.cs:25896. */
    return in_tile_interaction_range(sim, p, target_x, target_y);
}

static int32_t door_cursor_icon(int32_t num10)
{
    switch (num10) {
    case 0:
        return 25;
    case 9:
        return 837;
    case 10:
        return 912;
    case 11:
        return 1141;
    case 12:
        return 1137;
    case 13:
        return 1138;
    case 14:
        return 1139;
    case 15:
        return 1140;
    case 16:
        return 1411;
    case 17:
        return 1412;
    case 18:
        return 1413;
    case 19:
        return 1458;
    case 20:
    case 21:
    case 22:
    case 23:
        return 1709 + num10 - 20;
    case 24:
        return 1793;
    case 25:
        return 1815;
    case 26:
        return 1924;
    case 27:
        return 2044;
    case 28:
        return 2265;
    case 29:
        return 2528;
    case 30:
        return 2561;
    case 31:
        return 2576;
    case 32:
        return 2815;
    case 33:
        return 3129;
    case 34:
        return 3131;
    case 35:
        return 3130;
    case 36:
        return 3888;
    case 37:
        return 3941;
    case 38:
        return 3967;
    case 39:
        return 4155;
    case 40:
        return 4176;
    case 41:
        return 4197;
    case 42:
        return 4218;
    case 43:
        return 4307;
    case 44:
        return 4415;
    case 45:
        return 4576;
    case 46:
        return 5158;
    case 47:
        return 5179;
    case 48:
        return 5200;
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
        return 812 + num10;
    default:
        return 649 + num10;
    }
}

/* Player.TileInteractionsMouseOver door arm. Player.cs:27525. */
static int mouse_over_door(tr_tick_player_t *p, const tr_world_t *w, int32_t my_x,
                           int32_t my_y)
{
    uint16_t type;
    int32_t num9;
    int32_t num10;

    type = tile_type_at(w, my_x, my_y);
    p->no_throw = 2;
    p->cursor_item_icon_enabled = 1;
    num9 = (int32_t)tile_frame_y(w, my_x, my_y);
    num10 = 0;
    while (num9 >= 54) {
        num9 -= 54;
        num10++;
    }
    if (type == TR_DOOR_CLOSED)
        num10 += 36 * ((int32_t)tile_frame_x(w, my_x, my_y) / 54);
    if (type == TR_DOOR_OPEN)
        num10 += 36 * ((int32_t)tile_frame_x(w, my_x, my_y) / 72);
    p->cursor_item_icon_id = door_cursor_icon(num10);
    return TR_TICK_OK;
}

/* Player.TileInteractionsMouseOver torch arm. Player.cs:26292. */
static void mouse_over_torch(tr_tick_player_t *p, const tr_world_t *w, int32_t my_x,
                             int32_t my_y)
{
    static const int32_t k_icon[24] = {
        8, 0, 0, 0, 0, 0, 0, 0, 523, 974, 1245, 1333,
        2274, 3004, 3045, 3114, 4383, 4384, 4385, 4386, 4387, 4388, 5293, 5353,
    };
    int32_t num15;

    p->no_throw = 2;
    p->cursor_item_icon_enabled = 1;
    num15 = (int32_t)tile_frame_y(w, my_x, my_y) / 22;
    if (num15 >= 0 && num15 < 24 && k_icon[num15] != 0)
        p->cursor_item_icon_id = k_icon[num15];
    else
        p->cursor_item_icon_id = 426 + num15;
}

static int tile_interactions_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                        int32_t my_x, int32_t my_y)
{
    const tr_world_t *w;
    uint16_t type;
    int rc;

    if (my_x != sim->world.player_tile_target_x
        || my_y != sim->world.player_tile_target_y)
        return TR_TICK_OK;
    w = &sim->ck->world;
    if (!tile_in(w, my_x, my_y) || !tile_active(w, my_x, my_y))
        return TR_TICK_OK;
    type = tile_type_at(w, my_x, my_y);
    if (type == TR_DOOR_CLOSED || type == TR_DOOR_OPEN)
        return mouse_over_door(p, w, my_x, my_y);
    if (type == 4) {
        mouse_over_torch(p, w, my_x, my_y);
        return TR_TICK_OK;
    }
    {
        /* Single-icon arms of Player.TileInteractionsMouseOver
         * (Player.cs 27167-28620): noThrow 2 and a fixed cursor item.
         * 237 is the Lihzahrd altar's own arm below. */
        static const int16_t k_simple[][2] = {
            {621, 3750}, {464, 3814}, {356, 3064}, {663, 5381}, {377, 3198},
            {335, 2700}, {480, 4054}, {509, 4318}, {657, 5345}, {658, 5347},
            {463, 3813}, {491, 4076}, {494, 4089}, {338, 2738}, {455, 3747},
            {212, 949}, {29, 87}, {97, 346}, {49, 148}, {372, 3117},
            {646, 5322}, {174, 713}, {466, 3828}, {125, 487}, {354, 2999},
            {287, 2177}, {132, 513}, {136, 538}, {475, 3977},
            {386, 3239}, {387, 3239} /* trapdoors, Player.cs 27869 */
        };
        size_t n;
        if (type == 411 && tile_frame_x(w, my_x, my_y) < 36) {
            /* Detonator, Player.cs 27972-27976. */
            p->no_throw = 2;
            p->cursor_item_icon_enabled = 1;
            p->cursor_item_icon_id = 3545;
            return TR_TICK_OK;
        }
        if (type == 441 || type == 468) {
            /* Trapped chests, Player.cs 27461-27490: Chest.chestTypeToIcon
             * (2) by frameX / 36. */
            int32_t st = tile_frame_x(w, my_x, my_y) / 36;
            if (type == 441) {
                if (st < 0 || st >= 52)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "chestTypeToIcon[%d] Player.cs:27472", (int)st);
                p->cursor_item_icon_id = sim->world.chest_chest_type_to_icon[st];
            } else {
                if (st < 0 || st >= 17)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "chestTypeToIcon2[%d] Player.cs:27488", (int)st);
                p->cursor_item_icon_id = sim->world.chest_chest_type_to_icon2[st];
            }
            p->no_throw = 2;
            p->cursor_item_icon_enabled = 1;
            return TR_TICK_OK;
        }
        for (n = 0; n < sizeof(k_simple) / sizeof(k_simple[0]); n++) {
            if (k_simple[n][0] == type) {
                p->no_throw = 2;
                p->cursor_item_icon_enabled = 1;
                p->cursor_item_icon_id = k_simple[n][1];
                return TR_TICK_OK;
            }
        }
    }
    if (type == 33) {
        /* Candles. Player.cs 27356-27453. */
        static const int16_t k_candle_hi[17] = { 2651, 2818, 3171, 3173, 3172, 3890, 3936,
                                                 3962, 4150, 4171, 4192, 4213, 4303, 4571,
                                                 5153, 5174, 5195 };
        static const int16_t k_candle_mid[8] = { 2236, 2523, 2542, 2556, 2571, 2648, 2649, 2650 };
        int32_t num2 = (int32_t)tile_frame_y(w, my_x, my_y) / 22;
        int32_t id = 105;
        if (num2 >= 1 && num2 <= 3)
            id = 1404 + num2;
        else if (num2 >= 4 && num2 <= 13)
            id = 2045 + num2 - 4;
        else if (num2 >= 14 && num2 <= 16)
            id = 2153 + num2 - 14;
        else if (num2 >= 17 && num2 <= 24)
            id = k_candle_mid[num2 - 17];
        else if (num2 >= 25 && num2 <= 41)
            id = k_candle_hi[num2 - 25];
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = id;
        return TR_TICK_OK;
    }
    if (type == 88)        return tr_player_dresser_mouse_over(sim, p, my_x, my_y, 0);
    if (type < TR_TILE_SETS_COUNT && tr_tile_sets_main_tile_sign((int32_t)type))
        return tr_player_sign_mouse_over(sim, p, my_x, my_y);
    if (type == 216) {
        /* Fireworks rocket. Player.cs 27856-27866. */
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = 970 + (int32_t)tile_frame_y(w, my_x, my_y) / 40;
        return TR_TICK_OK;
    }
    if (type == 388 || type == 389 || (type == 411 && tile_frame_x(w, my_x, my_y) < 36)) {
        /* Tall gate Player.cs 27878-27882; detonator 27972-27976. */
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = type == 411 ? 3545 : 3240;
        return TR_TICK_OK;
    }
    if (type == 410) {
        /* Lunar monoliths. Player.cs 27924-27928. */
        int32_t st = (int32_t)tile_frame_x(w, my_x, my_y) / 36;
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = 3536 + (st < 3 ? st : 3);
        return TR_TICK_OK;
    }
    if (type == 215) {
        /* Campfires. Player.cs 28011-28050. */
        int32_t num14 = (int32_t)tile_frame_x(w, my_x, my_y) / 54;
        int32_t id;
        if (num14 == 0) id = 966;
        else if (num14 == 14) id = 5299;
        else if (num14 == 15) id = 5357;
        else if (num14 >= 8 && num14 <= 13) id = 4689 + num14 - 8;
        else if (num14 == 7) id = 3724;
        else if (num14 == 6) id = 3723;
        else if (num14 == 5) id = 3050;
        else id = 3046 + num14 - 1;
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = id;
        return TR_TICK_OK;
    }
    if (type == 13) {
        /* Bottles. Player.cs 28114-28158. */
        static const int16_t k_bottle[9] = { 31, 28, 110, 350, 351, 2234, 2244, 2257, 2258 };
        int32_t st = (int32_t)tile_frame_x(w, my_x, my_y) / 18;
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = (st >= 1 && st <= 8) ? k_bottle[st] : 31;
        return TR_TICK_OK;
    }
    if (type == 510 || type == 511) {
        /* Statues 510/511. Player.cs 28160-28187. */
        int32_t q;
        for (q = (int32_t)tile_frame_x(w, my_x, my_y) / 18; q >= 2; q -= 2)
            ;
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = type == 510 ? 4319 : 4320;
        p->cursor_item_icon_reversed = q == 0 ? 1 : 0;
        return TR_TICK_OK;
    }
    if (type == 50) {
        /* Books. Player.cs 28212-28218. */
        p->no_throw = 2;
        if (tile_frame_x(w, my_x, my_y) == 90) {
            p->cursor_item_icon_enabled = 1;
            p->cursor_item_icon_id = 165;
        }
        return TR_TICK_OK;
    }
    if (type == 207) {
        /* Water fountains. Player.cs 28354-28394. */
        static const int16_t k_fountain[10] = { 909, 910, 940, 941, 942, 943, 944, 945,
                                                4922, 4417 };
        int32_t num20 = 0, q;
        for (q = (int32_t)tile_frame_x(w, my_x, my_y) / 18; q >= 2; q -= 2)
            num20++;
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        if (num20 >= 0 && num20 < 10)
            p->cursor_item_icon_id = k_fountain[num20];
        return TR_TICK_OK;
    }
    if (type == 144) {
        /* Timer. Player.cs 28463-28470. */
        int32_t num27 = (int32_t)tile_frame_x(w, my_x, my_y) / 18;
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = num27 < 3 ? 583 + num27 : 4484 + (num27 - 3);
        return TR_TICK_OK;
    }
    if (type == 440) {
        /* Gem lock. Player.cs 28469-28502. */
        static const int16_t k_gem[7] = { 1526, 1524, 1525, 1523, 1522, 1527, 3643 };
        int32_t n28 = (int32_t)tile_frame_x(w, my_x, my_y) / 54;
        int32_t n29 = (int32_t)tile_frame_y(w, my_x, my_y) / 54;
        int32_t n30 = n28 >= 0 && n28 < 7 ? k_gem[n28] : -1;
        int has = 0, k;
        if (n30 != -1 && n29 != 1)
            for (k = 0; k < 58; k++)
                if (p->inventory[k].type == n30 && p->inventory[k].stack > 0)
                    has = 1;
        if (n30 != -1 && (n29 == 1 || has)) {
            p->no_throw = 2;
            p->cursor_item_icon_enabled = 1;
            p->cursor_item_icon_id = n30;
        }
        return TR_TICK_OK;
    }
    if (type == 520) {
        /* Food platter. Player.cs 28527-28535. */
        int found = 0;
        int32_t it_type = 0;
        int frc = tr_tick_te_food_platter_item(sim, my_x, my_y, &found, &it_type);
        if (frc != TR_TICK_OK)
            return frc;
        p->no_throw = 2;
        if (found) {
            p->cursor_item_icon_enabled = 1;
            p->cursor_item_icon_id = it_type;
        }
        return TR_TICK_OK;
    }
    if ((type == 15 || type == 497 || type == 89 || type == 487 || type == 102)
        && tr_player_within_snapping_range(p, my_x, my_y, 40)) {
        /* Seats. Player.cs 27894-27926 (IsWithinSnappngRangeToTile 40). */
        static const int16_t k_bench[47] = {
            335, 2397, 2398, 2399, 2400, 2401, 2402, 2403, 2404, 2405, 2406, 2407, 2408,
            2409, 2410, 2411, 2412, 2413, 2414, 2415, 2416, 2521, 2527, 2539, 858, 2582,
            2634, 2635, 2636, 2823, 3150, 3152, 3151, 3918, 3919, 3947, 3973, 4161, 4182,
            4203, 4224, 4313, 4582, 4993, 5164, 5185, 5206
        };
        int32_t fx = (int32_t)tile_frame_x(w, my_x, my_y);
        int32_t fy = (int32_t)tile_frame_y(w, my_x, my_y);
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        if (type == 15) {
            p->cursor_item_icon_id = tr_worldgen_get_item_drop_chair(fy / 40);
            if (fx / 18 < 1)
                p->cursor_item_icon_reversed = 1;
        } else if (type == 102) {
            p->cursor_item_icon_id = 355;
        } else if (type == 89) {
            int32_t st = fx / 54;
            p->cursor_item_icon_id = (st >= 0 && st < 47) ? k_bench[st] : 335;
        } else if (type == 487) {
            /* GetItemDrop_PicnicTables WorldGen.cs 29019-29025. */
            p->cursor_item_icon_id = fx / 72 == 1 ? 4065 : 4064;
        } else {
            /* GetItemDrop_Toilet WorldGen.cs 29124-29160. */
            static const int16_t k_toilet[11] = { 4141, 4165, 4186, 4207, 4228, 4316, 4586,
                                                  4731, 5168, 5189, 5210 };
            int32_t st = fy / 40;
            int32_t num = (st >= 32 && st <= 42) ? k_toilet[st - 32] : 4096 + st;
            p->cursor_item_icon_id = num > 5210 ? 5210 : num;
            if (fx / 18 < 1)
                p->cursor_item_icon_reversed = 1;
        }
        return TR_TICK_OK;
    }
    if (type == 597) {
        /* Pylon. Player.cs 27317-27346 (GetPylonStyleFromTile frameX / 54,
         * GetPylonItemTypeFromTileStyle TETeleportationPylon.cs 116-140). */
        static const int16_t k_pylon_item[9] = { 4876, 4875, 4916, 4917, 4918, 4919,
                                                  4920, 4921, 4951 };
        int32_t st = (int32_t)tile_frame_x(w, my_x, my_y) / 54;
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = (st >= 0 && st < 9) ? k_pylon_item[st] : 4876;
        return TR_TICK_OK;
    }
    if (type == 470) {
        /* Display doll. Player.cs 28507-28518. */
        int32_t n31 = (int32_t)tile_frame_x(w, my_x, my_y) % 136 / 34;
        p->no_throw = 2;
        if (n31 < 2) {
            p->cursor_item_icon_enabled = 1;
            p->cursor_item_icon_id = 498;
        } else if (n31 < 4) {
            p->cursor_item_icon_enabled = 1;
            p->cursor_item_icon_id = 1989;
        }
        return TR_TICK_OK;
    }
    if (type == 395 || type == 471) {
        /* Item frame / weapons rack. Player.cs 28533-28585: walk to the
         * top-left by frame, then the TE's held item. */
        int32_t cell = type == 395 ? 36 : 54;
        int32_t tx = my_x;
        int32_t ty = my_y;
        int32_t fx = (int32_t)tile_frame_x(w, my_x, my_y);
        int32_t fy = (int32_t)tile_frame_y(w, my_x, my_y);
        int32_t item_type = 0;
        int found;
        p->no_throw = 2;
        while (fy > 0) {
            fy -= 18;
            ty--;
        }
        while (fx >= cell)
            fx -= cell;
        while (fx > 0) {
            fx -= 18;
            tx--;
        }
        found = tr_tick_te_item_type_at(tx, ty, type == 395
                                        ? sim->world.tile_entities_te_item_frame_my_entity_id
                                        : sim->world.tile_entities_te_weapons_rack_my_entity_id,
                                        &item_type);
        if (found < 0)
            return TR_TICK_ERR_STATE;
        if (found) {
            p->cursor_item_icon_enabled = 1;
            p->cursor_item_icon_id = item_type;
        }
        return TR_TICK_OK;
    }
    if (type == 334) {
        /* Weapon rack (legacy). Player.cs 28590-28592. */
        p->no_throw = 2;
        return TR_TICK_OK;
    }
    if (type == 209) {
        /* Cannon. Player.cs 27950-27969. */
        int32_t fx = (int32_t)tile_frame_x(w, my_x, my_y);
        int32_t n11;
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        if (fx < 72) p->cursor_item_icon_id = 928;
        else if (fx < 144) p->cursor_item_icon_id = 1337;
        else if (fx < 216) p->cursor_item_icon_id = 3369;
        else if (fx < 360) p->cursor_item_icon_id = 3664;
        for (n11 = fx / 18; n11 >= 4; n11 -= 4)
            ;
        p->cursor_item_icon_reversed = n11 < 2 ? 1 : 0;
        return TR_TICK_OK;
    }
    if (type == 104) {
        /* Grandfather clock. Player.cs 27677-27786. */
        int32_t st = (int32_t)tile_frame_x(w, my_x, my_y) / 36;
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        if (st >= 0 && st <= 43)
            p->cursor_item_icon_id = tr_clock_item(st);
        return TR_TICK_OK;
    }
    if (type == 139) {
        /* Music box. Player.cs 28220-28407. */
        int32_t num18 = 0, num19;
        p->no_throw = 2;
        for (num19 = (int32_t)tile_frame_y(w, my_x, my_y) / 18; num19 >= 2; num19 -= 2)
            num18++;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = tr_music_box_item(139, num18);
        return TR_TICK_OK;
    }
    if ((type == 219 || type == 642) && p->selected_item >= 0
        && p->selected_item < 59
        && tr_item_sets_extractinator_mode(p->inventory[p->selected_item].type) > -1) {
        /* Extractinators. Player.cs 27997-28001. */
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = p->inventory[p->selected_item].type;
    }
    if (type == 314 && p->grav_dir == 1.0f) {
        /* Player.cs:28009 minecart track. */
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        p->cursor_item_icon_id = 2343;
    }
    rc = tr_player_chest_mouse_over(sim, p, my_x, my_y);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_player_bed_mouse_over(sim, p, my_x, my_y);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_player_altar_mouse_over(sim, p, my_x, my_y);
}

/* Worldgen tools link door.c without projectile_update.c; the tick
 * build's strong definition replaces this one. */
__attribute__((weak)) int tr_projectile_kill(tr_tick_sim_t *sim,
                                             tr_tick_projectile_t *proj)
{
    (void)proj;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED projectile kill outside the tick build");
}

/* Worldgen tools link door.c without tile_object.c; the tick build's
 * strong definition replaces this one. */
__attribute__((weak)) int tr_player_sit_down(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x,
                                             int32_t y)
{
    (void)p; (void)x; (void)y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED SitDown outside the tick build");
}

__attribute__((weak)) int tr_player_add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                             int32_t type, int32_t time_to_add, int quiet)
{
    (void)p; (void)type; (void)time_to_add; (void)quiet;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED AddBuff outside the tick build");
}

__attribute__((weak)) int tr_player_within_snapping_range(const tr_tick_player_t *p, int32_t x,
                                                          int32_t y, int32_t dist)
{
    (void)p; (void)x; (void)y; (void)dist;
    return 0;
}

__attribute__((weak)) int tr_player_te_holder_interaction(tr_tick_sim_t *sim,
                                                          tr_tick_player_t *p, int32_t type,
                                                          int32_t click_x, int32_t click_y)
{
    (void)p; (void)type; (void)click_x; (void)click_y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED TE holder interaction outside the tick build");
}

__attribute__((weak)) int tr_player_weapon_rack_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                                    int32_t my_x, int32_t my_y)
{
    (void)p; (void)my_x; (void)my_y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED weapon rack outside the tick build");
}

__attribute__((weak)) int tr_player_te_food_platter_interaction(tr_tick_sim_t *sim,
                                                                tr_tick_player_t *p,
                                                                int32_t x, int32_t y)
{
    (void)p; (void)x; (void)y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED food platter interaction outside the tick build");
}

static int tile_interactions_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 int32_t slot, int32_t my_x, int32_t my_y)
{
    const tr_world_t *w;
    uint16_t type;
    int flag;
    int flag2 = 0;
    int rc;
    int opened = 0;
    int closed = 0;
    uint16_t original;

    w = &sim->ck->world;
    if (p->owned_projectile_counts[651] > 0)
        return TR_TICK_OK;
    flag = p->release_use_tile;
    if (!p->tile_interact_attempted)
        return TR_TICK_OK;
    if (!tile_in(w, my_x, my_y) || !tile_active(w, my_x, my_y))
        return TR_TICK_OK;
    type = tile_type_at(w, my_x, my_y);
    if (type == 212 && p->snow_ball_launcher_interaction_cooldown <= 0) {
        /* Snowball launcher. Player.cs 25989-26031. SoundEngine is a no-op
         * on dedServ; the cooldown decrement is Player.cs 20417-20418
         * (player_update.c). */
        int32_t num = tile_frame_x(w, my_x, my_y) / 18;
        int32_t num2 = 0;
        int32_t num3;
        float num4, num5, num6, num7, num8, num9;
        float vec_x, vec_y;
        int32_t proj_slot;
        int rc2;

        p->snow_ball_launcher_interaction_cooldown = 7;
        while (num >= 3) {
            num2++;
            num -= 3;
        }
        num = my_x - num;
        for (num3 = tile_frame_y(w, my_x, my_y) / 18; num3 >= 3; num3 -= 3)
            ;
        num3 = my_y - num3;
        /* Player.cs 26013-26015. */
        num4 = 12.0f + (float)tr_rng_next_max(&sim->main_rand, 450, 26013u) * 0.01f;
        num5 = (float)tr_rng_next_range(&sim->main_rand, 85, 105, 26014u);
        num6 = (float)tr_rng_next_range(&sim->main_rand, -35, 11, 26015u);
        vec_x = (float)((num + 2) * 16 - 8);
        vec_y = (float)((num3 + 2) * 16 - 8 - 4);
        if (num2 == 0) {
            num5 *= -1.0f;
            vec_x -= 14.0f;
            vec_x -= 2.0f;
        } else {
            vec_x += 14.0f;
        }
        num7 = num5;
        num8 = num6;
        num9 = sqrtf(num7 * num7 + num8 * num8);
        num9 = num4 / num9;
        num7 *= num9;
        num8 *= num9;
        /* Player.cs 26035: ai[0] = -Main.rand.Next(0, 16). */
        rc2 = tr_projectile_new(sim, vec_x, vec_y, num7, num8, 166, 35, 3.5f,
                                sim->world.my_player,
                                (float)-tr_rng_next_max(&sim->main_rand, 16, 26035u),
                                0.0f, 0.0f, &proj_slot);
        if (rc2 != TR_TICK_OK)
            return rc2;
        if (proj_slot >= 0)
            sim->projectiles[proj_slot].originated_from_activable_tile = 1;
        /* flag2 at Player.cs 25990 -> tileInteractionHappened (26946-26947),
         * reached with or without releaseUseTile: no later branch matches
         * type 212 and TileLoader.RightClick is vanilla-false. */
        p->tile_interaction_happened = 1;
        return TR_TICK_OK;
    }
    if (!flag)
        return TR_TICK_OK;

    if (type == 132 || type == 136 || type == 144) {
        /* Lever, switch, timer. Player.cs 26036-26040. */
        rc = tr_wiring_hit_switch(sim, my_x, my_y);
        if (rc != TR_TICK_OK)
            return rc;
        p->tile_interaction_happened = 1;
        return TR_TICK_OK;
    }
    if (type == 441 || type == 468 || (type == 411 && tile_frame_x(w, my_x, my_y) < 36)) {
        /* Trapped chest Player.cs 26042-26053 (Animation.NewTemporaryAnimation
         * only draws) and detonator Player.cs 26133-26137: HitSwitch. */
        rc = tr_wiring_hit_switch(sim, my_x, my_y);
        if (rc != TR_TICK_OK)
            return rc;
        p->tile_interaction_happened = 1;
        return TR_TICK_OK;
    }

    if (is_closed_door(type)) {
        flag2 = 1;
        if (is_locked_door(w, my_x, my_y)) {
            /* Player.cs 26524-26557: a Temple Key (1141) unlocks the door. */
            int32_t k;
            for (k = 0; k < 58; k++) {
                if (p->inventory[k].type == 1141 && p->inventory[k].stack > 0) {
                    p->inventory[k].stack--;
                    if (p->inventory[k].stack <= 0)
                        tr_item_construct_new(&p->inventory[k]); /* new Item() */
                    rc = unlock_door(sim, my_x, my_y);
                    if (rc != TR_TICK_OK)
                        return rc;
                    break;
                }
            }
            if (k == 58) {
                /* Player.cs 26541-26564: no Temple Key in inventory, but
                 * useVoidBag() (Player.cs 19239) is true - the key can come
                 * from the void bag. SendData(52) is a netMode-0 no-op
                 * (NetMessage.cs 88-90). */
                int32_t v;
                int void_bag = 0;
                for (v = 0; v < 58; v++)
                    if (p->inventory[v].stack > 0 && p->inventory[v].type == 4131)
                        void_bag = 1;
                if (void_bag) {
                    for (v = 0; v < 40; v++) {
                        if (p->bank4_item[v].type == 1141 && p->bank4_item[v].stack > 0) {
                            p->bank4_item[v].stack--;
                            if (p->bank4_item[v].stack <= 0)
                                tr_item_construct_new(&p->bank4_item[v]);
                            rc = unlock_door(sim, my_x, my_y);
                            if (rc != TR_TICK_OK)
                                return rc;
                        }
                    }
                }
            }
            p->tile_interaction_happened = 1;
            return TR_TICK_OK;
        }
        if (type != TR_DOOR_CLOSED)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED mod closed door type=%d Player.cs:26522",
                                    (int)type);
        original = tile_type_at(w, my_x, my_y);
        rc = tr_world_open_door(sim, my_x, my_y, p->direction, &opened);
        if (rc != TR_TICK_OK)
            return rc;
        if (tile_type_at(w, my_x, my_y) == original) {
            rc = tr_world_open_door(sim, my_x, my_y, -p->direction, &opened);
            if (rc != TR_TICK_OK)
                return rc;
        }
        (void)opened;
    } else if (close_door_id(w, my_x, my_y) >= 0) {
        flag2 = 1;
        rc = tr_world_close_door(sim, my_x, my_y, 0, &closed);
        if (rc != TR_TICK_OK)
            return rc;
        (void)closed;
    } else if (type == 440) {
        /* Gem lock. Player.cs 26269-26318 (netMode 0). */
        static const int16_t k_gem[7] = { 1526, 1524, 1525, 1523, 1522, 1527, 3643 };
        int32_t num27 = tile_frame_x(w, my_x, my_y) / 54;
        int32_t num28 = tile_frame_y(w, my_x, my_y) / 54;
        int32_t num29 = num27 >= 0 && num27 < 7 ? k_gem[num27] : -1;
        flag2 = 1;
        if (num29 != -1) {
            if (num28 == 0 && p->selected_item != 58) {
                int32_t k;
                for (k = 0; k < 58; k++)
                    if (p->inventory[k].type == num29 && p->inventory[k].stack > 0)
                        break;
                if (k < 58) {
                    /* HasItem, then ConsumeItem (Player.cs 7400): the first stack. */
                    p->quick_grapple_cooldown = 3;
                    p->inventory[k].stack--;
                    if (p->inventory[k].stack <= 0) {
                        /* Item.SetDefaults() (Player.cs 7417). */
                        rc = tr_item_set_defaults_in_place(&p->inventory[k], 0);
                        if (rc != TR_TICK_OK)
                            return rc;
                        /* Item.cs 48331-48334. */
                        p->inventory[k].player_index_the_item_is_reserved_for =
                            (sim->world.net_mode == 1 || sim->world.net_mode == 2)
                                ? 255 : sim->world.my_player;
                    }
                    rc = tr_world_toggle_gem_lock(sim, my_x, my_y, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (num28 == 1) {
                p->quick_grapple_cooldown = 3;
                rc = tr_world_toggle_gem_lock(sim, my_x, my_y, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (type == 10 || type == 11) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED door type=%d not closed/open id Player.cs:26522",
                                (int)type);
    } else if (type == 15 || type == 497 || type == 89 || type == 102 || type == 487) {
        /* Player.cs 26119-26132: sitting.SitDown within 40 px. */
        if (tr_player_within_snapping_range(p, my_x, my_y, 40)) {
            flag2 = 1;
            p->quick_grapple_cooldown = 3; /* GamepadEnableGrappleCooldown. */
            rc = tr_player_sit_down(sim, p, my_x, my_y);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (type == 395 || type == 471) {
        /* Player.cs 26326-26337: TEItemFrame / TEWeaponsRack
         * .OnPlayerInteraction. */
        flag2 = 1;
        rc = tr_player_te_holder_interaction(sim, p, (int32_t)type, my_x, my_y);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 520) {
        /* Player.cs 26333-26336: TEFoodPlatter.OnPlayerInteraction. */
        flag2 = 1;
        rc = tr_player_te_food_platter_interaction(sim, p, my_x, my_y);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 470 || type == 475) {
        /* Player.cs 26338-26345: the display doll / hat rack UI. */
        flag2 = 1;
        rc = te_doll_rack_interaction(sim, p, type, my_x, my_y);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 314 && p->grav_dir == 1.0f) {
        /* Player.cs:26927-26938. */
        int flag17 = 1;
        flag2 = 1;
        if (p->mount.active) {
            if (tr_mount_is_cart(p->mount.type)) {
                flag17 = 0;
            } else {
                rc = tr_mount_dismount(sim, p);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (flag17) {
            rc = tr_player_launch_minecart_hook(sim, p, my_x, my_y);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (type == 139 || type == 207 || type == 410 || type == 480 || type == 509
               || type == 657 || type == 658) {
        /* Player.cs 26055-26089: WorldGen.SwitchMB / SwitchFountain /
         * SwitchMonolith (sounds skipped: dedServ). Monoliths also call
         * GamepadEnableGrappleCooldown. */
        flag2 = 1;
        if (type != 139 && type != 207)
            p->quick_grapple_cooldown = 3;
        rc = tr_world_switch_block(sim, my_x, my_y, type);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 215) {
        /* Campfire toggle. Player.cs 26060-26078. */
        tr_world_t *mw = &sim->ck->world;
        int32_t num15 = my_x - tile_frame_x(w, my_x, my_y) % 54 / 18;
        int32_t num16 = my_y - tile_frame_y(w, my_x, my_y) % 36 / 18;
        int16_t num17 = 36;
        int32_t i, j;
        flag2 = 1;
        if (!tile_in(w, num15, num16) || !tile_in(w, num15 + 2, num16 + 1))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED campfire toggle off the map Player.cs:26070");
        if (tile_frame_y(w, num15, num16) >= 36)
            num17 = -36;
        for (i = num15; i < num15 + 3; i++)
            for (j = num16; j < num16 + 2; j++)
                wu_set_frame_y(mw, i, j, (int16_t)(tile_frame_y(w, i, j) + num17));
    } else if (type == 455) {
        /* Player.cs 26090-26095: BirthdayParty.ToggleManualParty
         * (BirthdayParty.cs 120, netMode 0; the achievement is client-only). */
        flag2 = 1;
        p->quick_grapple_cooldown = 3;
        sim->world.birthday_party_manual_party = sim->world.birthday_party_manual_party ? 0 : 1;
    } else if (type == 386 || type == 387) {
        /* Trapdoor. Player.cs 26100-26109. */
        float center_y = p->position.y + (float)p->height * 0.5f;
        int sh = 0;
        flag2 = 1;
        rc = tr_world_shift_trapdoor(sim, my_x, my_y, (float)(my_y * 16) > center_y, -1, &sh);
        if (rc != TR_TICK_OK)
            return rc;
        if (!sh) {
            rc = tr_world_shift_trapdoor(sim, my_x, my_y, (float)(my_y * 16) <= center_y, -1, &sh);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (type == 388 || type == 389) {
        /* Tall gate. Player.cs 26110-26115. */
        int sh = 0;
        flag2 = 1;
        rc = tr_world_shift_tall_gate(sim, my_x, my_y, type == 389, 0, &sh);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 33 || type == 49 || type == 372 || type == 174 || type == 646) {
        /* Candle toggle. Player.cs 26168-26179. */
        int16_t num21 = 18;
        if (tile_frame_x(w, my_x, my_y) > 0)
            num21 = -18;
        wu_set_frame_x(&sim->ck->world, my_x, my_y,
                       (int16_t)(tile_frame_x(w, my_x, my_y) + num21));
        flag2 = 1;
        p->quick_grapple_cooldown = 3;
    } else if ((type < TR_TILE_SETS_COUNT && tr_tile_sets_torch((int32_t)type)) || type == 13
               || (type == 50 && tile_frame_x(w, my_x, my_y) == 90)
               || (type < TR_TILE_SETS_COUNT && tr_tile_sets_can_drop_from_right_click((int32_t)type))) {
        /* Player.cs 26182-26189: WorldGen.KillTile. */
        rc = tr_tick_kill_tile(sim, my_x, my_y);
        if (rc != TR_TICK_OK)
            return rc;
        flag2 = 1;
        p->quick_grapple_cooldown = 3;
    } else if (type == 377) {
        /* Sharpening station Player.cs 26357-26361: AddBuff(159, 108000). */
        flag2 = 1;
        rc = tr_player_add_buff(sim, p, 159, 108000, 1);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 125 || type == 621 || type == 464 || type == 354 || type == 287) {
        /* Buff stations. Player.cs 26342-26371 (sounds skipped: dedServ). */
        int32_t buff = type == 125 ? 29 : type == 621 ? 192 : type == 464 ? 348
                     : type == 354 ? 150 : 93;
        int32_t time = type == 621 ? 7200 : 108000;
        flag2 = 1;
        rc = tr_player_add_buff(sim, p, buff, time, 1);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 356) {
        /* Enchanted sundial. Player.cs 26372-26378, Main.Sundialing Main.cs 5621. */
        flag2 = 1;
        if (!sim->world.fast_forward_time_to_dawn && sim->world.sundial_cooldown == 0) {
            sim->world.fast_forward_time_to_dawn = 1;
            sim->world.sundial_cooldown = 8;
        }
    } else if (type == 663) {
        /* Enchanted moondial. Player.cs 26379-26385, Main.Moondialing Main.cs 5635. */
        flag2 = 1;
        if (!sim->world.fast_forward_time_to_dusk && sim->world.moondial_cooldown == 0) {
            sim->world.fast_forward_time_to_dusk = 1;
            sim->world.moondial_cooldown = 8;
        }
    } else if (type == 104) {
        /* Grandfather clock. Player.cs 26466-26495: Main.NewText only. */
        flag2 = 1;
    } else if (type == 597) {
        /* Pylon. Player.cs 26048-26051: flag2 = true then
         * TryOpeningFullscreenMap (Player.cs 23747-23762). The sound is
         * presentation. */
        flag2 = 1;
        if (sim->world.map_enabled) {
            sim->world.player_inventory = 0;
            p->sign = -1;
            sim->world.edit_sign = 0;
            /* SetTalkNPC(-1): talkNPC is schema-skipped. */
            sim->world.npc_chat_corner_item = 0;
            sim->world.map_fullscreen_scale = 2.5f;
            sim->world.map_fullscreen = 1;
            sim->world.reset_map_full = 1;
            rc = tr_tick_sim_intern_empty(sim, &sim->world.buff_string);
            if (rc != TR_TICK_OK)
                return rc;
            p->release_inventory = 0; /* Player.releaseInventory. */
        }
    } else if (type == 216) {
        /* Firework rocket box. Player.cs 26096-26099 ->
         * WorldGen.LaunchRocket WorldGen.cs 45042-45063 (fromWiring: false;
         * SendTileSquare is netMode 1 only). */
        tr_world_t *mw = &sim->ck->world;
        int32_t rx = my_x;
        int32_t ry = my_y;
        int32_t num = tile_frame_y(w, my_x, my_y);
        int32_t num2 = 0;
        int32_t proj_slot = -1;
        flag2 = 1;
        while (num >= 40) {
            num -= 40;
            num2++;
        }
        if (num == 18)
            ry--;
        /* vector.Y + 2f: WorldGen.cs 45054/45058. */
        rc = tr_projectile_new(sim, (float)(rx * 16 + 8), (float)(ry * 16 + 6),
                               0.0f, -8.0f, 167 + num2, 150, 7.0f,
                               sim->world.my_player, 0.0f, 0.0f, 0.0f,
                               &proj_slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj_slot >= 0)
            sim->projectiles[proj_slot].originated_from_activable_tile = 1;
        wu_set_active(mw, rx, ry, 0);
        wu_set_active(mw, rx, ry + 1, 0);
    } else if (type == 335) {
        /* Small firework rocket box. Player.cs 26130-26133 ->
         * WorldGen.LaunchRocketSmall WorldGen.cs 45065-45079 (fromWiring:
         * false). Main.rand.Next(4) is WorldGen.cs 45074. */
        int32_t rx = my_x;
        int32_t ry = my_y;
        int32_t proj_slot = -1;
        flag2 = 1;
        if (tile_frame_x(w, my_x, my_y) == 18)
            rx--;
        if (tile_frame_y(w, my_x, my_y) == 18)
            ry--;
        rc = tr_projectile_new(sim, (float)(rx * 16 + 16), (float)(ry * 16 + 2),
                               0.0f, -8.0f,
                               415 + tr_rng_next_max(&sim->main_rand, 4, 45074u),
                               0, 0.0f, sim->world.my_player,
                               0.0f, 0.0f, 0.0f, &proj_slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj_slot >= 0)
            sim->projectiles[proj_slot].originated_from_activable_tile = 1;
    } else if (type == 510 || type == 511) {
        /* Player.cs 26716-26748: pure 2x2 frameY shift (SendTileSquare is
         * netMode 1 only). */
        tr_world_t *mw = &sim->ck->world;
        int32_t nx = my_x - (int32_t)tile_frame_x(w, my_x, my_y) % 36 / 18;
        int32_t ny = my_y - (int32_t)tile_frame_y(w, my_x, my_y) % 36 / 18;
        int32_t num64 = tile_frame_y(w, my_x, my_y) / 36;
        int32_t num65 = (tile_frame_x(w, my_x, my_y) % 36 / 18) == 0 ? -36 : 36;
        int32_t i2;
        int32_t j2;
        flag2 = 1;
        if (num64 >= 7 && num65 > 0)
            num65 = -252;
        if (num64 == 0 && num65 < 0)
            num65 = 252;
        for (i2 = nx; i2 < nx + 2; i2++)
            for (j2 = ny; j2 < ny + 2; j2++)
                wu_set_frame_y(mw, i2, j2,
                               (int16_t)(tile_frame_y(mw, i2, j2) + num65));
    } else if (type == 338) {
        /* Fireworks launcher. Player.cs 26156-26173: one rocket per
         * (myX, num19) cell; aiStyle 73 rockets mark the cell taken. */
        int32_t num19 = my_y;
        int32_t l;
        int taken = 0;
        int32_t proj_slot = -1;
        flag2 = 1;
        if (tile_frame_y(w, my_x, num19) == 18)
            num19--;
        for (l = 0; l < 1000 && l < TR_TICK_SIM_PROJECTILE_CAP; l++) {
            if (sim->projectiles[l].active && sim->projectiles[l].ai_style == 73
                && sim->projectiles[l].ai[0] == (float)my_x
                && sim->projectiles[l].ai[1] == (float)num19) {
                taken = 1;
                break;
            }
        }
        if (!taken) {
            /* 419 + Main.rand.Next(4) (Player.cs 26171). */
            rc = tr_projectile_new(sim, (float)(my_x * 16 + 8),
                                   (float)(num19 * 16 + 2), 0.0f, 0.0f,
                                   419 + tr_rng_next_max(&sim->main_rand, 4,
                                                         26171u),
                                   0, 0.0f, sim->world.my_player,
                                   (float)my_x, (float)num19, 0.0f,
                                   &proj_slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (proj_slot >= 0)
                sim->projectiles[proj_slot].originated_from_activable_tile = 1;
        }
    } else if (type == 209) {
        /* Player.cs 26649-26700: cannon. Rotate the barrel (4x3 frame
         * shift); the shot only fires from the bunny cannons
         * (num53 3/4) on the middle columns' bottom row, via
         * WorldGen.ShootFromCannon(num50, num51, num52, num53 + 1, 0,
         * 0f, whoAmI, fromWire: false) (Player.cs 26696). */
        tr_world_t *mw = &sim->ck->world;
        int32_t num48 = tile_frame_x(w, my_x, my_y) % 72 / 18;
        int32_t num49 = tile_frame_y(w, my_x, my_y) % 54 / 18;
        int32_t num50 = my_x - num48;
        int32_t num51 = my_y - num49;
        int32_t num52 = tile_frame_y(w, my_x, my_y) / 54;
        int32_t num53 = tile_frame_x(w, my_x, my_y) / 72;
        int32_t num54 = (num48 == 1 || num48 == 2) ? num49 : -1;
        int32_t num55 = 0;
        int32_t i, j;
        int flag10 = 0;
        flag2 = 1;
        if (num48 == 3 || (num48 == 2 && num53 != 3 && num53 != 4))
            num55 = -54;
        if (num48 == 0 || (num48 == 1 && num53 != 3 && num53 != 4))
            num55 = 54;
        if (num52 >= 8 && num55 > 0)
            num55 = 0;
        if (num52 == 0 && num55 < 0)
            num55 = 0;
        if ((num55 != 0 || ((num53 == 3 || num53 == 4) && (num54 == 1 || num54 == 0)))
            && (!tile_in(w, num50, num51) || !tile_in(w, num50 + 3, num51 + 2)))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED cannon frame shift off the map Player.cs:26685");
        if (num55 != 0) {
            for (i = num50; i < num50 + 4; i++)
                for (j = num51; j < num51 + 3; j++)
                    wu_set_frame_y(mw, i, j,
                                   (int16_t)(tile_frame_y(w, i, j) + num55));
            flag10 = 1;
        }
        if ((num53 == 3 || num53 == 4) && (num54 == 1 || num54 == 0)) {
            /* Player.cs 26694-26700: num55 = num53 == 3 ? 72 : -72. */
            int32_t num55b = (num53 == 3) ? 72 : -72;
            for (i = num50; i < num50 + 4; i++)
                for (j = num51; j < num51 + 3; j++)
                    wu_set_frame_x(mw, i, j,
                                   (int16_t)(tile_frame_x(w, i, j) + num55b));
            flag10 = 1;
        }
        (void)flag10; /* SendTileSquare(…, 4, 3) is netMode 1 only. */
        if (num54 != -1) {
            int flag11 = (num53 == 3 || num53 == 4) && num54 == 2;
            if (flag11) {
                rc = tr_world_shoot_from_cannon(sim, num50, num51, num52,
                                                num53 + 1, 0, 0.0f,
                                                sim->world.my_player);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (type == 494) {
        /* Golf tee. Player.cs 26139-26153: kill every golf ball this
         * player owns, then spawn the preferred ball at the tee. */
        int32_t proj_type = 721;
        const tr_tick_item_t *sel = &p->inventory[p->selected_item];
        int32_t k;
        int32_t proj_slot = -1;
        flag2 = 1;
        /* Projectile.Kill no-ops on inactive slots, Projectile.cs 50710. */
        for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
            tr_tick_projectile_t *q = &sim->projectiles[k];
            if (!q->active || q->owner != p->who_am_i
                || !tr_proj_sets_is_agolf_ball(q->type))
                continue;
            rc = tr_projectile_kill(sim, q);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* GetPreferredGolfBallToUse Player.cs 41096-41125. */
        if (!(sel->type == 0 && sel->stack == 0) && sel->shoot > 0
            && tr_proj_sets_is_agolf_ball(sel->shoot)) {
            proj_type = sel->shoot;
        } else {
            int32_t i2;
            for (k = 19; k >= 0; k--) {
                int32_t at = p->armor_type[k];
                int usable = 1; /* IsItemSlotUnlockedAndUsable Player.cs:10252 */
                if (k == 8 || k == 18)
                    usable = p->extra_accessory && tr_main_expert_mode(sim);
                else if (k == 9 || k == 19)
                    usable = tr_main_master_mode(sim);
                if (!usable || at <= 0)
                    continue;
                if (tr_item_defaults_shoot((uint32_t)at) > 0
                    && tr_proj_sets_is_agolf_ball(
                        tr_item_defaults_shoot((uint32_t)at))) {
                    proj_type = tr_item_defaults_shoot((uint32_t)at);
                    break;
                }
            }
            for (i2 = 0; i2 < 50; i2++) {
                const tr_tick_item_t *it = &p->inventory[i2];
                if (!(it->type == 0 && it->stack == 0) && it->shoot > 0
                    && tr_proj_sets_is_agolf_ball(it->shoot)) {
                    proj_type = it->shoot;
                    break;
                }
            }
        }
        /* Projectile.NewProjectile(source, myX*16 + 8.5f, myY*16 + 6,
         * 0f, 0f, projType, 0, 0f, whoAmI, 0f, -1f) (Player.cs 26153). */
        rc = tr_projectile_new(sim, (float)(my_x * 16) + 8.5f,
                               (float)(my_y * 16) + 6.0f, 0.0f, 0.0f,
                               proj_type, 0, 0.0f, p->who_am_i, 0.0f, -1.0f,
                               0.0f, &proj_slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj_slot >= 0)
            sim->projectiles[proj_slot].originated_from_activable_tile = 1;
    } else if (type < TR_TILE_SETS_COUNT
               && tr_tile_sets_main_tile_sign((int32_t)type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TileInteractionsUse sign type=%d Player.cs:26427",
                                (int)type);
    } else if (type == 334) {
        /* Player.cs 26232-26275: weapon rack (legacy tile 334). */
        flag2 = 1;
        rc = tr_player_weapon_rack_use(sim, p, my_x, my_y);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 466) {
        rc = tr_player_dd2_stand_tile_use(sim, p, my_x, my_y, &flag2);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 79) {
        rc = tr_player_bed_tile_use(sim, p, slot, my_x, my_y, &flag2);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 237) {
        rc = tr_player_altar_tile_use(sim, p, my_x, my_y, &flag2);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type != 314) {
        /* Dressers, chests, and every type with no arm (Player.cs 26578-26922;
         * TileLoader.RightClick is empty for vanilla). */
        rc = tr_player_chest_tile_use(sim, p, my_x, my_y, &flag2);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (flag2)
        p->tile_interaction_happened = 1;
    return TR_TICK_OK;
}

static int tile_interactions_check(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   int32_t slot, int32_t my_x, int32_t my_y)
{
    const tr_world_t *w;
    int rc;

    w = &sim->ck->world;
    if (!tile_in(w, my_x, my_y))
        return TR_TICK_OK;
    if (!tile_active(w, my_x, my_y))
        return TR_TICK_OK;
    rc = tile_interactions_mouse_over(sim, p, my_x, my_y);
    if (rc != TR_TICK_OK)
        return rc;
    return tile_interactions_use(sim, p, slot, my_x, my_y);
}

static int tile_interactions_check_long(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                        int32_t my_x, int32_t my_y)
{
    const tr_world_t *w;
    uint16_t type;

    if (!tr_worldgen_in_world(my_x, my_y, 10, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return TR_TICK_OK;
    w = &sim->ck->world;
    if (!tile_in(w, my_x, my_y) || !tile_active(w, my_x, my_y))
        return TR_TICK_OK;
    type = tile_type_at(w, my_x, my_y);
    if (type < 693 && tr_tile_sets_basic_chest((int32_t)type))
        return tr_player_chest_check_long(sim, p, my_x, my_y);
    if (type == 88)
        return tr_player_chest_check_long(sim, p, my_x, my_y); /* dresser hover */
    if (type < 693 && tr_tile_sets_main_tile_sign((int32_t)type))
        return tr_player_chest_check_long(sim, p, my_x, my_y); /* sign hover (critters lane) */
    return TR_TICK_OK;
}

static int door_mount_is_cart(int32_t type)
{
    /* MountID.Sets.Cart MountID.cs:18; local copy so the world lib does not
     * link src/player (mirrors tr_mount_is_cart). */
    switch (type) {
    case 6: case 11: case 13: case 15: case 16: case 18: case 19: case 20:
    case 21: case 22: case 24: case 25: case 26: case 27: case 28: case 29:
    case 30: case 31: case 32: case 33: case 34: case 35: case 36: case 38:
    case 39: case 51: case 53:
        return 1;
    default:
        return 0;
    }
}

static int try_minecart_nearby(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int32_t selected_x, int32_t selected_y)
{
    /* Player.cs:25825. MountID.Sets.Cart. */
    if (p->mount.active && door_mount_is_cart(p->mount.type))
        return TR_TICK_OK;
    if (!p->bother_with_unaimed_minecart_tracks)
        return TR_TICK_OK;
    if (p->tile_interaction_happened)
        return TR_TICK_OK;
    if (sim->world.smart_interact_showing_genuine)
        return TR_TICK_OK;
    if (sim->world.smart_interact_npc != -1)
        return TR_TICK_OK;
    if (sim->world.smart_interact_proj != -1)
        return TR_TICK_OK;
    if (!tr_worldgen_in_world(selected_x, selected_y, 10,
                              sim->world.max_tiles_x, sim->world.max_tiles_y))
        return TR_TICK_OK;
    if (p->grav_dir != 1.0f)
        return TR_TICK_OK;
    {
        /* Player.cs:25829-25850. */
        const tr_world_t *w = &sim->ck->world;
        int32_t i;
        int32_t j;
        int rc;
        for (i = selected_x - 2; i <= selected_x + 2; i++) {
            for (j = selected_y - 2; j <= selected_y + 2; j++) {
                if (!in_tile_interaction_range(sim, p, i, j))
                    continue;
                if (tile_in(w, i, j) && tile_active(w, i, j) && tile_type_at(w, i, j) == 314) {
                    if (!p->cursor_item_icon_enabled) {
                        p->no_throw = 2;
                        p->cursor_item_icon_enabled = 1;
                        p->cursor_item_icon_id = 2343;
                    }
                    if (p->tile_interact_attempted) {
                        rc = tile_interactions_check(sim, p, p->who_am_i, i, j);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
                if (p->tile_interaction_happened)
                    return TR_TICK_OK;
            }
        }
    }
    return TR_TICK_OK;
}

/* libhellstone.a includes every world .c file without tick_worldgen.c or
 * tick_checkpoint.c. Strong tick definitions override these when the type-B
 * driver is linked. */
__attribute__((weak)) int tr_mount_is_cart(int32_t type)
{
    (void)type;
    return 0;
}

__attribute__((weak)) int tr_mount_dismount(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    (void)p;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Mount.Dismount outside the tick driver");
}

__attribute__((weak)) int tr_player_launch_minecart_hook(tr_tick_sim_t *sim,
                                                         tr_tick_player_t *p, int32_t x,
                                                         int32_t y)
{
    (void)p;
    (void)x;
    (void)y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED LaunchMinecartHook outside the tick driver");
}

__attribute__((weak)) void tr_tick_mark_tile_dirty(tr_tick_checkpoint_t *ck,
                                                   int32_t x, int32_t y)
{
    (void)ck;
    (void)x;
    (void)y;
}

__attribute__((weak)) int tr_tick_tile_frame_ex(tr_tick_sim_t *sim, int32_t i,
                                                int32_t j, int reset_frame)
{
    (void)i;
    (void)j;
    (void)reset_frame;
    if (sim)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TileFrame weak stub");
    return TR_TICK_ERR_UNIMPLEMENTED;
}

int tr_tick_player_look_for_tile_interactions(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p;
    int32_t sx;
    int32_t sy;
    int flag;
    int rc;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    p = &sim->players[slot];
    /* Player.cs:25775. netMode 2 is dedicated listen; this boot is netMode 0. */
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (sim->world.my_player != p->who_am_i)
        return TR_TICK_OK;
    if (sim->world.map_fullscreen)
        return TR_TICK_OK;

    sx = sim->world.player_tile_target_x;
    sy = sim->world.player_tile_target_y;
    if (sim->world.smart_interact_showing_genuine
        && sim->world.smart_interact_npc == -1
        && sim->world.smart_interact_proj == -1) {
        sx = sim->world.smart_interact_x;
        sy = sim->world.smart_interact_y;
    }

    flag = p->control_use_tile;
    /* PlayerInput.UsingGamepad is unbound in this boot; treat as false so
     * HoveringOverAnNPC does not clear the use-tile flag. Player.cs:25786. */
    if (sim->world.game_paused)
        flag = 0;
    if (p->release_use_tile)
        p->tile_interaction_happened = 0;
    p->tile_interact_attempted = flag ? 1 : 0;
    if (p->tile_interact_attempted && p->release_use_tile) {
        if (sim->world.has_interactible_object_that_is_not_a_tile) {
            p->tile_interact_attempted = 1;
            p->release_use_tile = 0;
        }
    }

    if (in_tile_interaction_range(sim, p, sx, sy)) {
        rc = tile_interactions_check_long(sim, p,
                                          sim->world.player_tile_target_x,
                                          sim->world.player_tile_target_y);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tile_interactions_check(sim, p, slot, sx, sy);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        rc = tile_interactions_check_long(sim, p, sx, sy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return try_minecart_nearby(sim, p, sx, sy);
}

int tr_world_shift_tall_gate(tr_tick_sim_t *sim, int32_t x, int32_t y,
                             int closing, int forced, int *shifted)
{
    /* WorldGen.ShiftTallGate. WorldGen.cs 36746-36790. Tile 388/389 data:
     * 1x5, CoordinateHeights {18, 16, 16, 16, 18}, padding 2
     * (TileObjectData.cs 2101-2139), so CoordinateFullHeight is 94. */
    static const int32_t k_heights[5] = { 18, 16, 16, 16, 18 };
    const int32_t full = 94;
    const int32_t height = 5;
    uint16_t type = closing ? 388 : 389;
    uint16_t num = closing ? 389 : 388;
    tr_world_t *w;
    int32_t i;
    int32_t num2;
    int32_t k;
    int32_t m;
    int32_t n;
    int rc;

    if (shifted)
        *shifted = 0;
    if (!sim || !sim->ck)
        return TR_TICK_ERR_ARG;
    w = &sim->ck->world;
    /* GetTileSafely: out of world is an empty tile (type 0). */
    if (!tile_in(w, x, y) || tile_type_at(w, x, y) != num)
        return TR_TICK_OK;
    num2 = (int32_t)tile_frame_y(w, x, y) % full;
    for (i = 0; i < height && num2 - k_heights[i] >= 0; i++)
        num2 -= k_heights[i];
    y -= i;
    if (sim->world.net_mode != 1 && sim->world.wiring_running) {
        for (k = 0; k < height; k++) {
            rc = tr_wiring_skip_wire(sim, x, y + k);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (!forced) {
        tr_collision_query_t cq;
        tr_cq_entity_t players[TR_CQ_MAX_PLAYERS];
        tr_cq_entity_t npcs[TR_CQ_MAX_NPCS];

        fill_empty_tile_query(sim, &cq, players, npcs);
        for (k = 0; k < height; k++) {
            int empty = 0;
            int qrc = tr_collision_empty_tile(&cq, x, y + k, 1, &empty);

            if (qrc != TR_CQ_OK)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "ShiftTallGate EmptyTile threw Collision.cs:960 at %d,%d",
                                        x, y + k);
            if (!empty)
                return TR_TICK_OK;
        }
    }
    /* SoundEngine.PlaySound(8) is a dedServ no-op. */
    /* Framing.GetTileSafely (Framing.cs 412-423) returns a fresh empty
     * Tile off the world, so the type write is dropped. */
    for (k = 0; k < height; k++) {
        if (!tile_in(w, x, y + k))
            continue;
        w->tile_type[tid(w, x, y + k)] = type;
        dirty_xy(sim, x, y + k);
    }
    for (m = -1; m < 2; m++) {
        for (n = -1; n < height + 1; n++) {
            rc = tr_tick_tile_frame_ex(sim, x + m, y + n, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (shifted)
        *shifted = 1;
    return TR_TICK_OK;
}

/* Collision.EmptyTile(x, y, ignoreTiles: true) through the door query. */
static int trap_empty(tr_tick_sim_t *sim, int32_t x, int32_t y, int *empty)
{
    tr_collision_query_t cq;
    tr_cq_entity_t players[TR_CQ_MAX_PLAYERS];
    tr_cq_entity_t npcs[TR_CQ_MAX_NPCS];

    fill_empty_tile_query(sim, &cq, players, npcs);
    if (tr_collision_empty_tile(&cq, x, y, 1, empty) != TR_CQ_OK)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "ShiftTrapdoor EmptyTile threw Collision.cs:960 at %d,%d", x, y);
    return TR_TICK_OK;
}

static int trap_skip(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (sim->world.net_mode != 1 && sim->world.wiring_running)
        return tr_wiring_skip_wire(sim, x, y);
    return TR_TICK_OK;
}

int tr_world_shift_trapdoor(tr_tick_sim_t *sim, int32_t x, int32_t y, int player_above,
                            int only_close_or_open, int *shifted)
{
    /* WorldGen.ShiftTrapdoor WorldGen.cs:36516-36635. Closed 386 is 2x2
     * (open below or above by style X), open 387 is 2x1. GetTileSafely off
     * the map fails closed. */
    tr_world_t *w;
    int32_t k;
    int32_t l;
    int rc;
    int e1 = 0;
    int e2 = 0;

    if (shifted)
        *shifted = 0;
    if (!sim || !sim->ck)
        return TR_TICK_ERR_ARG;
    w = &sim->ck->world;
    /* GetTileSafely off the map is a fresh empty Tile (Framing.cs
     * 412-423): type 0, so neither the 386 nor the 387 arm runs. */
    if (!tile_in(w, x, y))
        return TR_TICK_OK;
    if (tile_type_at(w, x, y) == 386 && only_close_or_open != 1) {
        int32_t fx0 = tile_frame_x(w, x, y);
        int32_t fy0 = tile_frame_y(w, x, y);
        int32_t sx = fx0 / 36;
        int32_t sy = fy0 / 36;
        x -= fx0 / 18 % 2;
        y -= fy0 / 18 % 2;
        if (sx == 0 || sx == 1) {
            int32_t ry = sx == 0 ? y + 1 : y;      /* row that stays */
            int32_t cy = sx == 0 ? y : y + 1;      /* row cleared */
            if ((rc = trap_skip(sim, x, sx == 0 ? y : y - 1)) != TR_TICK_OK
                || (rc = trap_skip(sim, x, sx == 0 ? y + 1 : y)) != TR_TICK_OK
                || (rc = trap_skip(sim, x + 1, sx == 0 ? y : y - 1)) != TR_TICK_OK
                || (rc = trap_skip(sim, x + 1, sx == 0 ? y + 1 : y)) != TR_TICK_OK)
                return rc;
            if ((rc = trap_empty(sim, x, ry, &e1)) != TR_TICK_OK
                || (rc = trap_empty(sim, x + 1, ry, &e2)) != TR_TICK_OK)
                return rc;
            if (!e1 || !e2)
                return TR_TICK_OK;
            for (k = 0; k < 2; k++) {
                size_t id;
                /* GetTileSafely off the map is a throwaway empty Tile
                 * (Framing.cs 412-423): the ClearTile is dropped. */
                if (!tile_in(w, x + k, cy))
                    continue;
                /* Tile.ClearTile: slope 0, no half brick, inactive, not actuated. */
                id = tid(w, x + k, cy);
                w->state[id].bits &= ~(uint32_t)(TR_STATE_SLOPE_MASK | TR_STATE_HALF_BLOCK
                                                 | TR_STATE_ACTIVE | TR_STATE_ACTUATED);
                dirty_xy(sim, x + k, cy);
            }
            for (k = 0; k < 2; k++) {
                size_t id;
                if (!tile_in(w, x + k, ry))
                    continue; /* same: the 387 write is dropped */
                id = tid(w, x + k, ry);
                w->tile_type[id] = 387;
                w->state[id].frame_x = (int16_t)(k * 18);
                w->state[id].frame_y = (int16_t)(sy * 18);
                dirty_xy(sim, x + k, ry);
            }
            for (k = -1; k < 3; k++) {
                for (l = (sx == 0 ? 0 : -1); l < (sx == 0 ? 3 : 2); l++) {
                    rc = tr_tick_tile_frame_ex(sim, x + k, y + l, 0);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            if (shifted)
                *shifted = 1;
            return TR_TICK_OK;
        }
    }
    if (tile_type_at(w, x, y) == 387 && only_close_or_open != 0) {
        int32_t num3 = player_above ? 1 : -1;
        int32_t up = player_above ? 0 : 1;
        x -= tile_frame_x(w, x, y) / 18 % 2;
        for (k = 0; k < 2; k++) {
            if (tile_in(w, x + k, y + num3) && tile_active(w, x + k, y + num3)
                && !sim->world.tile_cut[tile_type_at(w, x + k, y + num3)])
                return TR_TICK_OK;
        }
        if ((rc = trap_skip(sim, x, y)) != TR_TICK_OK
            || (rc = trap_skip(sim, x, y + num3)) != TR_TICK_OK
            || (rc = trap_skip(sim, x + 1, y)) != TR_TICK_OK
            || (rc = trap_skip(sim, x + 1, y + num3)) != TR_TICK_OK)
            return rc;
        for (k = 0; k < 2; k++) {
            if (tile_in(w, x + k, y + num3) && tile_active(w, x + k, y + num3)
                && sim->world.tile_cut[tile_type_at(w, x + k, y + num3)]) {
                rc = tr_tick_kill_tile(sim, x + k, y + num3);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        for (k = 0; k < 2; k++) {
            tr_tile_color_cache_t cache;
            /* GetTileSafely off the map is a throwaway empty Tile
             * (Framing.cs 412-423): the color read is empty and the 386
             * write is dropped. block_color() already zeroes OOB. */
            cache = block_color(w, x + k, y);
            for (l = 0; l < 2; l++) {
                size_t id;
                if (!tile_in(w, x + k, y + l - up))
                    continue;
                id = tid(w, x + k, y + l - up);
                w->tile_type[id] = 386;
                w->state[id].frame_x = (int16_t)(k * 18 + (player_above ? 36 : 0));
                w->state[id].frame_y = (int16_t)(l * 18);
                tr_worldgen_use_block_colors(w, id, cache);
                w->state[id].bits |= TR_STATE_ACTIVE;
                dirty_xy(sim, x + k, y + l - up);
            }
        }
        for (k = -1; k < 3; k++) {
            for (l = -1; l < 3; l++) {
                rc = tr_tick_tile_frame_ex(sim, x + k, y + l - up * 2, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (shifted)
            *shifted = 1;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}
