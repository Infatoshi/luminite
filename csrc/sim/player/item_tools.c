/* Player.ItemCheck_UseMiningTools and PickTile / PickWall.
 * Oracle: Player.cs 38092-38415, 44189-44445, HitTile.cs 89-208.
 * WorldGen.KillTile / KillWall live in tick_worldgen.c.
 * Dedicated-server netMode 0: NetMessage and SoundEngine are culled.
 * Dust.NewDust screen-culls before RNG; on-screen dust stays fail-closed.
 * Player.hitTile is schema-skipped (presentation). Each step starts empty,
 * matching constructor-then-copy restore. Overlap: item_check.c is the
 * player-item-swing ItemCheck shell; this file is the tool arm.
 */

#include "terraria/player/player.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum {
    TR_HIT_TILE_CAP = 500,
    TR_HIT_TILE_SLOTS = 501
};

/* Player.hitTile (HitTile), per sim (tr_tick_sim_pool id 44). */
enum { TR_PF_POOL_HIT_TILE = 44 };
typedef struct {
    struct {
        int32_t x;
        int32_t y;
        int32_t damage;
        int32_t type;
        int32_t ttl;
    } data[TR_HIT_TILE_SLOTS];
    int32_t order[TR_HIT_TILE_SLOTS];
    int32_t buf;
    int ready;
} ht_state_t;

/* Player.hitReplace (Player.cs 1094), the block-swap HitTile: same
 * structure, its own pool. s_ht_pool selects the instance the ht_* helpers
 * work on; it is TR_PF_POOL_HIT_TILE outside tr_player_replace_hit. */
enum { TR_PF_POOL_HIT_REPLACE = 58 };
static _Thread_local int s_ht_pool = TR_PF_POOL_HIT_TILE;

static ht_state_t *ht_get(const tr_tick_sim_t *sim)
{
    return (ht_state_t *)sim->pool_ptr[s_ht_pool];
}

static void ht_reset(tr_tick_sim_t *sim)
{
    /* new HitTile: order[i] = i, bufferLocation 0 (HitTile.cs 77-87). */
    ht_state_t *h = (ht_state_t *)tr_tick_sim_pool(sim, s_ht_pool, sizeof(ht_state_t));
    int32_t i;

    if (!h)
        return;
    h->ready = 1;
    memset(h->data, 0, sizeof(h->data));
    for (i = 0; i <= TR_HIT_TILE_CAP; i++)
        h->order[i] = i;
    h->buf = 0;
}

size_t tr_player_hit_tile_aux_text(const tr_tick_sim_t *sim, char *out, size_t cap)
{
    /* No HitTile yet on this sim prints a new HitTile. */
    const ht_state_t *h = sim ? ht_get(sim) : NULL;
    int fresh = !h || !h->ready;
    size_t o = 0;
    int32_t i;
    int n;

#define HT_PUT(...)                                                   \
    do {                                                              \
        n = snprintf(out + o, cap - o, __VA_ARGS__);                  \
        if (n < 0 || (size_t)n >= cap - o)                            \
            return 0;                                                 \
        o += (size_t)n;                                               \
    } while (0)
    HT_PUT("b=%d;o=", fresh ? 0 : (int)h->buf);
    for (i = 0; i <= TR_HIT_TILE_CAP; i++)
        HT_PUT("%d,", fresh ? (int)i : (int)h->order[i]);
    HT_PUT(";d=");
    for (i = 0; i <= TR_HIT_TILE_CAP; i++) {
        if (fresh)
            HT_PUT("0,0,0,0,0;");
        else
            HT_PUT("%d,%d,%d,%d,%d;", (int)h->data[i].x, (int)h->data[i].y, (int)h->data[i].type,
                   (int)h->data[i].damage, (int)h->data[i].ttl);
    }
#undef HT_PUT
    return o;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static int32_t cs_math_round(double x)
{
    /* System.Math.Round MidpointRounding.ToEven. */
    double floor_v;
    double diff;
    int64_t n;

    floor_v = floor(x);
    diff = x - floor_v;
    if (diff > 0.5)
        return (int32_t)(floor_v + 1.0);
    if (diff < 0.5)
        return (int32_t)floor_v;
    n = (int64_t)floor_v;
    if ((n % 2) == 0)
        return (int32_t)n;
    return (int32_t)(n + 1);
}

static int tile_in(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;

    if (!sim || !sim->ck || !sim->ck->world_owned)
        return 0;
    w = &sim->ck->world;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tile_id(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return tr_tile_id(&sim->ck->world, x, y);
}

static int tile_active(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return (sim->ck->world.state[tile_id(sim, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_type(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return sim->ck->world.tile_type[tile_id(sim, x, y)];
}

static uint16_t tile_wall(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return sim->ck->world.wall_type[tile_id(sim, x, y)];
}

static int32_t tile_frame_x(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return sim->ck->world.state[tile_id(sim, x, y)].frame_x;
}

static int32_t tile_frame_y(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return sim->ck->world.state[tile_id(sim, x, y)].frame_y;
}

static int32_t ht_hit_object(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t hit_type)
{
    ht_state_t *h = ht_get(sim);
    int32_t i;
    int32_t num;

    if (!h || !h->ready) {
        ht_reset(sim);
        h = ht_get(sim);
        if (!h)
            return 0;
    }

    for (i = 0; i <= TR_HIT_TILE_CAP; i++) {
        num = h->order[i];
        if (h->data[num].type == hit_type) {
            if (h->data[num].x == x && h->data[num].y == y)
                return num;
        } else if (i != 0 && h->data[num].type == 0) {
            break;
        }
    }
    h->data[h->buf].x = x;
    h->data[h->buf].y = y;
    h->data[h->buf].type = hit_type;
    return h->buf;
}

static void ht_sort_slots(ht_state_t *h, int32_t tile_id)
{
    int32_t num;
    int32_t tmp;

    if (tile_id == h->buf) {
        h->buf = h->order[TR_HIT_TILE_CAP];
        if (tile_id != h->buf)
            memset(&h->data[h->buf], 0, sizeof(h->data[h->buf]));
        for (num = TR_HIT_TILE_CAP; num > 0; num--)
            h->order[num] = h->order[num - 1];
        h->order[0] = h->buf;
        return;
    }
    for (num = 0; num <= TR_HIT_TILE_CAP && h->order[num] != tile_id; num++)
        ;
    while (num > 1) {
        tmp = h->order[num - 1];
        h->order[num - 1] = h->order[num];
        h->order[num] = tmp;
        num--;
    }
    h->order[1] = tile_id;
}

static int32_t ht_add_damage(tr_tick_sim_t *sim, int32_t tile_id,
                             int32_t damage_amount, int update_amount)
{
    /* HitTile.AddDamage HitTile.cs 146. animationDirection is presentation. */
    ht_state_t *h = ht_get(sim);
    if (!h)
        return 0;
    if (tile_id < 0 || tile_id > TR_HIT_TILE_CAP)
        return 0;
    if (tile_id == h->buf && damage_amount == 0)
        return 0;
    if (!update_amount)
        return h->data[tile_id].damage + damage_amount;
    h->data[tile_id].damage += damage_amount;
    h->data[tile_id].ttl = 60;
    (void)rng_next_float(sim, 161u);
    ht_sort_slots(h, tile_id);
    return h->data[tile_id].damage;
}

static void ht_clear(const tr_tick_sim_t *sim, int32_t tile_id)
{
    ht_state_t *h = ht_get(sim);
    int32_t i;

    if (!h || tile_id < 0 || tile_id > TR_HIT_TILE_CAP)
        return;
    memset(&h->data[tile_id], 0, sizeof(h->data[tile_id]));
    for (i = 0; i < TR_HIT_TILE_CAP && h->order[i] != tile_id; i++)
        ;
    for (; i < TR_HIT_TILE_CAP; i++)
        h->order[i] = h->order[i + 1];
    h->order[TR_HIT_TILE_CAP] = tile_id;
}

static void ht_prune(const tr_tick_sim_t *sim)
{
    /* HitTile.Prune HitTile.cs 211-266. */
    ht_state_t *h = ht_get(sim);
    int flag = 0;
    int32_t i;
    int32_t num;

    if (!h)
        return;

    for (i = 0; i <= TR_HIT_TILE_CAP; i++) {
        if (h->data[i].type == 0)
            continue;
        if (h->data[i].ttl <= 1) {
            memset(&h->data[i], 0, sizeof(h->data[i]));
            flag = 1;
            continue;
        }
        h->data[i].ttl--;
        if ((double)h->data[i].ttl < 12.0)
            h->data[i].damage -= 10;
        else if ((double)h->data[i].ttl < 24.0)
            h->data[i].damage -= 7;
        else if ((double)h->data[i].ttl < 36.0)
            h->data[i].damage -= 5;
        else if ((double)h->data[i].ttl < 48.0)
            h->data[i].damage -= 2;
        if (h->data[i].damage < 0) {
            memset(&h->data[i], 0, sizeof(h->data[i]));
            flag = 1;
        } else if (h->data[i].type == 1) {
            if (!tile_active(sim, h->data[i].x, h->data[i].y)) {
                memset(&h->data[i], 0, sizeof(h->data[i]));
                flag = 1;
            }
        } else if (tile_wall(sim, h->data[i].x, h->data[i].y) == 0) {
            memset(&h->data[i], 0, sizeof(h->data[i]));
            flag = 1;
        }
    }
    if (!flag)
        return;
    num = 1;
    while (flag) {
        flag = 0;
        for (i = num; i < TR_HIT_TILE_CAP; i++) {
            if (h->data[h->order[i]].type == 0 && h->data[h->order[i + 1]].type != 0) {
                int32_t t = h->order[i];
                h->order[i] = h->order[i + 1];
                h->order[i + 1] = t;
                flag = 1;
            }
        }
    }
}

static void ht_try_clearing_and_pruning(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* HitTile.TryClearingAndPruning(x, y, 1) HitTile.cs 87-113 on the
     * instance s_ht_pool selects. */
    ht_state_t *h = ht_get(sim);
    int32_t i;

    if (!h)
        return;

    for (i = 0; i <= TR_HIT_TILE_CAP; i++) {
        int32_t num = h->order[i];
        if (h->data[num].type == 1) {
            if (h->data[num].x == x && h->data[num].y == y) {
                ht_clear(sim, num);
                ht_prune(sim);
                return;
            }
        } else if (i != 0 && h->data[num].type == 0) {
            break;
        }
    }
}

static void ht_clear_mining_cache_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Player.ClearMiningCacheAt Player.cs 44266-44270: hitReplace, then
     * hitTile, TryClearingAndPruning(x, y, 1). */
    int saved = s_ht_pool;

    s_ht_pool = TR_PF_POOL_HIT_REPLACE;
    ht_try_clearing_and_pruning(sim, x, y);
    s_ht_pool = saved;
    ht_try_clearing_and_pruning(sim, x, y);
}

static int apply_item_time(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           const tr_tick_item_t *it, float multiplier)
{
    float use;
    int32_t frames;

    /* Player.ApplyItemTime Player.cs 3082. ItemLoader.UseItem is null. */
    use = (float)it->use_time * multiplier;
    frames = tr_player_total_use_time(sim, p, use, it);
    p->item_time = frames;
    p->item_time_max = frames;
    sim->player_item_uses_this_animation[p->who_am_i]++; /* Player.cs 3088. */
    return TR_TICK_OK;
}

static int target_in_range(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                           const tr_tick_item_t *it)
{
    /* Player.IsTargetTileInItemRange Player.cs 38690. */
    float tx = (float)sim->world.player_tile_target_x;
    float ty = (float)sim->world.player_tile_target_y;
    float boost = (float)it->tile_boost;
    float rx = (float)sim->world.player_tile_range_x;
    float ry = (float)sim->world.player_tile_range_y;

    if (p->position.x / 16.0f - rx - boost > tx)
        return 0;
    if ((p->position.x + (float)p->width) / 16.0f + rx + boost - 1.0f < tx)
        return 0;
    if (p->position.y / 16.0f - ry - boost > ty)
        return 0;
    if ((p->position.y + (float)p->height) / 16.0f + ry + boost - 2.0f < ty)
        return 0;
    return 1;
}

static int is_tile_poundable(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint16_t type;

    /* Player.IsTilePoundable Player.cs 38058. */
    if (!tile_active(sim, x, y))
        return 0;
    type = tile_type(sim, x, y);
    if (type >= 699)
        return 0;
    if (!sim->world.tile_hammer[type] && !sim->world.tile_solid[type]
        && type != 314 && type != 424 && type != 442)
        return type != 351 ? 1 : 0;
    return 0;
}

int tr_player_can_kill_tile(tr_tick_sim_t *sim, int32_t x, int32_t y, int *ok)
{
    uint16_t type;
    uint16_t atype;
    int32_t fx;
    int32_t fy;

    /* WorldGen.CanKillTile WorldGen.cs 45087. */
    *ok = 0;
    if (!tile_in(sim, x, y))
        return TR_TICK_OK;
    if (!tile_active(sim, x, y))
        return TR_TICK_OK;
    type = tile_type(sim, x, y);
    if (y >= 1 && tile_in(sim, x, y - 1) && tile_active(sim, x, y - 1)) {
        atype = tile_type(sim, x, y - 1);
        fx = tile_frame_x(sim, x, y - 1);
        fy = tile_frame_y(sim, x, y - 1);
        if (tr_tile_sets_is_atree_trunk((int32_t)atype) && atype != type
            && (fx != 66 || fy < 0 || fy > 44)
            && (fx != 88 || fy < 66 || fy > 110) && fy < 198)
            return TR_TICK_OK;
        switch (atype) {
        case 323:
            if (type != atype && (fx == 66 || fx == 220))
                return TR_TICK_OK;
            break;
        case 21:
        case 26:
        case 72:
        case 77:
        case 88:
        case 467:
        case 488:
            if (type != atype)
                return TR_TICK_OK;
            break;
        case 80:
            if (type != atype) {
                int32_t num = fx / 18;

                if ((uint32_t)num <= 1u || (uint32_t)(num - 4) <= 1u)
                    return TR_TICK_OK;
            }
            break;
        default:
            if ((tr_tile_sets_basic_chest((int32_t)atype)
                 || tr_tile_sets_basic_dresser((int32_t)atype))
                && type != atype)
                return TR_TICK_OK;
            break;
        }
    }
    if (tr_tile_sets_boulders((int32_t)type)) {
        /* WorldGen.CheckBoulderChest / IsAContainer WorldGen.cs 34032-34055
         * (world lane): a container above either top cell keeps it. */
        int32_t bx = tile_frame_x(sim, x, y) / 18 * -1;
        int32_t by, k2;
        if (bx < -1)
            bx += 2;
        bx += x;
        for (by = tile_frame_y(sim, x, y); by >= 36; by -= 36)
            ;
        by = y - by / 18;
        for (k2 = bx; k2 < bx + 2; k2++) {
            int32_t ct;
            if (!tile_in(sim, k2, by - 1))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "CheckBoulderChest out of world WorldGen.cs:34043");
            ct = (int32_t)tile_type(sim, k2, by - 1);
            if (tr_tile_sets_basic_dresser(ct) || ct == 470 || ct == 475
                || tr_tile_sets_basic_chest(ct) || tr_tile_sets_basic_chest_fake(ct))
                return TR_TICK_OK;
        }
    }
    switch (type) {
    case 10:
        /* WorldGen.cs 45150-45155: a locked door (IsLockedDoor, frameY
         * 594-646 and frameX < 54) cannot be mined (world lane). */
        if (tile_frame_y(sim, x, y) >= 594 && tile_frame_y(sim, x, y) <= 646
            && tile_frame_x(sim, x, y) < 54)
            return TR_TICK_OK;
        break;
    case 235: {
        /* Teleporter under a container. WorldGen.cs 45157-45167 (world lane). */
        int32_t n2 = x - tile_frame_x(sim, x, y) % 54 / 18;
        int32_t k3;
        for (k3 = 0; k3 < 3; k3++) {
            int32_t ct;
            if (!tile_in(sim, n2 + k3, y - 1))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "CanKillTile 235 out of world WorldGen.cs:45160");
            if (!tile_active(sim, n2 + k3, y - 1))
                continue;
            ct = (int32_t)tile_type(sim, n2 + k3, y - 1);
            if (tr_tile_sets_basic_dresser(ct) || ct == 470 || ct == 475
                || tr_tile_sets_basic_chest(ct) || tr_tile_sets_basic_chest_fake(ct))
                return TR_TICK_OK;
        }
        break;
    }
    default:
        if (tr_tile_sets_basic_chest((int32_t)type)
            || tr_tile_sets_basic_dresser((int32_t)type)) {
            /* WorldGen.cs 45171-45179: a chest or dresser with items stays
             * (world lane). */
            int cok = 1, crc;
            int32_t cx = tr_tile_sets_basic_chest((int32_t)type)
                ? x - tile_frame_x(sim, x, y) / 18 % 2
                : x - tile_frame_x(sim, x, y) / 18 % 3;
            crc = tr_player_chest_can_destroy(sim, cx, y - tile_frame_y(sim, x, y) / 18, &cok);
            if (crc != TR_TICK_OK)
                return crc;
            if (!cok)
                return TR_TICK_OK;
        }
        break;
    }
    *ok = 1;
    return TR_TICK_OK;
}

static int get_pickaxe_damage(tr_tick_sim_t *sim, int32_t x, int32_t y,
                              int32_t pick_power, int32_t hit_id, int32_t *out)
{
    uint16_t type;
    int32_t num = 0;

    /* Player.GetPickaxeDamage Player.cs 44307. TileLoader is empty. */
    type = tile_type(sim, x, y);
    if (type >= 699)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "tile type %d out of range Player.cs:44310",
                                (int)type);
    if (sim->world.tile_no_fail[type])
        num = 100;
    if (sim->world.tile_dungeon[type] || type == 25 || type == 58
        || type == 117 || type == 203)
        num += pick_power / 2;
    else if (type == 85)
        num += sim->world.get_good_world ? pick_power / 4 : pick_power / 3;
    else if (type == 48 || type == 232)
        num += pick_power * 2;
    else if (type == 226)
        num += pick_power / 4;
    else if (type == 107 || type == 221)
        num += pick_power / 2;
    else if (type == 108 || type == 222)
        num += pick_power / 3;
    else if (type == 111 || type == 223)
        num += pick_power / 4;
    else if (type == 211)
        num += pick_power / 5;
    else
        num += pick_power;

    if (type == 211 && pick_power < 200)
        num = 0;
    else if ((type == 25 || type == 203) && pick_power < 65)
        num = 0;
    else if (type == 117 && pick_power < 65)
        num = 0;
    else if (type == 37 && pick_power < 50)
        num = 0;
    else if ((type == 22 || type == 204)
             && (double)y > sim->world.world_surface && pick_power < 55)
        num = 0;
    else if (type == 56 && pick_power < 55)
        num = 0;
    else if (type == 77 && pick_power < 65
             && y >= sim->world.max_tiles_y - 200)
        num = 0;
    else if (type == 58 && pick_power < 65)
        num = 0;
    else if ((type == 226 || type == 237) && pick_power < 210)
        num = 0;
    else if (type == 137 && pick_power < 210) {
        /* Lihzahrd traps Player.cs:44348-44352: frameY / 18 in 1..4. */
        int32_t num2 = sim->ck->world.state[tile_id(sim, x, y)].frame_y / 18;
        if ((uint32_t)(num2 - 1) <= 3u)
            num = 0;
    } else if (sim->world.tile_dungeon[type] && pick_power < 100
               && (double)y > sim->world.world_surface) {
        /* Dungeon bricks Player.cs:44353-44356: only outside the middle
         * 35%-65% of the world. */
        if ((double)x < (double)sim->world.max_tiles_x * 0.35
            || (double)x > (double)sim->world.max_tiles_x * 0.65)
            num = 0;
    }
    else if (type == 107 && pick_power < 100)
        num = 0;
    else if (type == 108 && pick_power < 110)
        num = 0;
    else if (type == 111 && pick_power < 150)
        num = 0;
    else if (type == 221 && pick_power < 100)
        num = 0;
    else if (type == 222 && pick_power < 110)
        num = 0;
    else if (type == 223 && pick_power < 150)
        num = 0;

    if (type == 147 || type == 0 || type == 40 || type == 53 || type == 57
        || type == 59 || type == 123 || type == 224 || type == 397)
        num += pick_power;
    if (type == 404)
        num += 5;
    if (type == 165 || tr_tile_sets_main_tile_rope((int32_t)type) || type == 199)
        num = 100;
    if (type == 128 || type == 269) {
        /* Mannequin wearing armour: no damage, blockMouse. Player.cs
         * 44388-44398; x is local, only the hit buffer entry moves. */
        int32_t fx = tile_frame_x(sim, x, y);
        if (fx == 18 || fx == 54) {
            x--;
            if (!tile_in(sim, x, y))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "GetPickaxeDamage mannequin x-1 Player.cs:44390");
            fx = tile_frame_x(sim, x, y);
            ht_state_t *h = ht_get(sim);
            if (h && hit_id >= 0 && hit_id <= TR_HIT_TILE_CAP) {
                h->data[hit_id].x = x;
                h->data[hit_id].y = y;
            }
        }
        if (fx >= 100) {
            num = 0;
            sim->world.block_mouse = 1;
        }
    }
    if (type == 334) {
        /* Weapon rack Player.cs:44401-44423: walk from the rack edge to the
         * item tile, then no damage, blockMouse while an item is mounted
         * (frameX >= 5000, num4 counts the 5000-marks). x and y are local,
         * each move updates the hit buffer entry. */
        int32_t fy = tile_frame_y(sim, x, y);
        int32_t fx;
        int flag;
        int flag2;
        if (fy == 0) {
            y++;
            if (!tile_in(sim, x, y))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "GetPickaxeDamage weapon rack y+1 Player.cs:44403");
            ht_state_t *h = ht_get(sim);
            if (h && hit_id >= 0 && hit_id <= TR_HIT_TILE_CAP) {
                h->data[hit_id].x = x;
                h->data[hit_id].y = y;
            }
            fy = tile_frame_y(sim, x, y);
        }
        if (fy == 36) {
            y--;
            if (!tile_in(sim, x, y))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "GetPickaxeDamage weapon rack y-1 Player.cs:44408");
            ht_state_t *h = ht_get(sim);
            if (h && hit_id >= 0 && hit_id <= TR_HIT_TILE_CAP) {
                h->data[hit_id].x = x;
                h->data[hit_id].y = y;
            }
            fy = tile_frame_y(sim, x, y);
        }
        fx = tile_frame_x(sim, x, y);
        flag = fx >= 5000;
        flag2 = 0;
        if (!flag) {
            int32_t num3 = fx / 18 % 3;
            x -= num3;
            if (!tile_in(sim, x, y))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "GetPickaxeDamage weapon rack x-num3 Player.cs:44414");
            ht_state_t *h = ht_get(sim);
            if (h && hit_id >= 0 && hit_id <= TR_HIT_TILE_CAP) {
                h->data[hit_id].x = x;
                h->data[hit_id].y = y;
            }
            fx = tile_frame_x(sim, x, y);
            if (fx >= 5000)
                flag = 1;
        }
        if (flag) {
            int32_t num4 = 0;
            fx = tile_frame_x(sim, x, y);
            while (fx >= 5000) {
                fx -= 5000;
                num4++;
            }
            if (num4 != 0)
                flag2 = 1;
        }
        if (flag2) {
            num = 0;
            sim->world.block_mouse = 1;
        }
    }
    *out = num;
    return TR_TICK_OK;
}

static int does_pick_transform(tr_tick_sim_t *sim, int32_t hit_id, int32_t dmg,
                               uint16_t type, int *out)
{
    int32_t peek;

    /* Player.DoesPickTargetTransformOnKill Player.cs 44447. Peek, no RNG. */
    *out = 0;
    peek = ht_add_damage(sim, hit_id, dmg, 0);
    if (peek < 100)
        return TR_TICK_OK;
    if (type == 2 || type == 477 || type == 492 || type == 23 || type == 60
        || type == 70 || type == 109 || type == 199 || type == 662
        || type == 661 || type == 633 || sim->world.tile_moss[type]
        || tr_tile_sets_tile_moss_brick((int32_t)type))
        *out = 1;
    return TR_TICK_OK;
}

int tr_player_pick_tile(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x,
                        int32_t y, int32_t pick_power)
{
    int32_t hit_id;
    uint16_t type;
    int32_t dmg = 0;
    int can;
    int transform;
    int rc;

    /* Player.PickTile Player.cs 44189. netMode 0. */
    (void)p;
    hit_id = ht_hit_object(sim, x, y, 1);
    type = tile_type(sim, x, y);
    if (type == 504)
        return TR_TICK_OK;
    rc = get_pickaxe_damage(sim, x, y, pick_power, hit_id, &dmg);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_player_can_kill_tile(sim, x, y, &can);
    if (rc != TR_TICK_OK)
        return rc;
    if (!can)
        dmg = 0;
    if (sim->world.get_good_world)
        dmg *= 2;
    rc = does_pick_transform(sim, hit_id, dmg, type, &transform);
    if (rc != TR_TICK_OK)
        return rc;
    if (transform)
        dmg = 0;
    if (ht_add_damage(sim, hit_id, dmg, 1) >= 100) {
        ht_clear_mining_cache_at(sim, x, y);
        if (sim->world.net_mode == 1)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED PickTile netMode 1 Player.cs:44209");
        rc = tr_tick_kill_tile(sim, x, y);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        rc = tr_tick_kill_tile_fail(sim, x, y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Player.cs 44259-44260. */
    if (dmg != 0)
        ht_prune(sim);
    return TR_TICK_OK;
}

int tr_player_pick_wall(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t damage)
{
    int32_t hit_id;
    int rc;

    /* Player.PickWall Player.cs 38397. */
    hit_id = ht_hit_object(sim, x, y, 2);
    if (ht_add_damage(sim, hit_id, damage, 1) >= 100) {
        ht_clear(sim, hit_id);
        ht_clear_mining_cache_at(sim, x, y);
        rc = tr_tick_kill_wall(sim, x, y, 0);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        rc = tr_tick_kill_wall(sim, x, y, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (damage != 0)
        ht_prune(sim);
    return TR_TICK_OK;
}

int tr_player_can_smash_wall(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t i;
    int32_t j;
    uint16_t wall;
    int result = 1;

    /* Player.CanPlayerSmashWall Player.cs 38379. */
    wall = tile_wall(sim, x, y);
    if (!tr_wall_sets_main_wall_house((int32_t)wall)) {
        result = 0;
        for (i = x - 1; i < x + 2; i++) {
            for (j = y - 1; j < y + 2; j++) {
                if (tile_wall(sim, i, j) == 0
                    || tr_wall_sets_main_wall_house((int32_t)tile_wall(sim, i, j))) {
                    result = 1;
                    break;
                }
            }
        }
    }
    return result;
}

static void find_wall_to_hammer(tr_tick_sim_t *sim, int32_t *wx, int32_t *wy)
{
    int32_t w_x;
    int32_t w_y;
    int flag = 1;
    int32_t i;
    int32_t j;
    int32_t num;
    int32_t num2;
    double mx;
    double my;

    /* Player.ItemCheck_UseMiningTools_TryFindingWallToHammer Player.cs 38311. */
    w_x = sim->world.player_tile_target_x;
    w_y = sim->world.player_tile_target_y;
    if (tile_wall(sim, w_x, w_y) > 0) {
        if (!tr_wall_sets_main_wall_house((int32_t)tile_wall(sim, w_x, w_y))) {
            for (i = w_x - 1; i < w_x + 2; i++) {
                for (j = w_y - 1; j < w_y + 2; j++) {
                    if (tile_wall(sim, i, j) != tile_wall(sim, w_x, w_y)) {
                        flag = 0;
                        break;
                    }
                }
            }
        } else {
            flag = 0;
        }
    }
    if (!flag || tile_active(sim, w_x, w_y)) {
        *wx = w_x;
        *wy = w_y;
        return;
    }
    num = -1;
    mx = ((double)((float)sim->world.mouse_x + sim->world.screen_position.x)
          / 16.0);
    if (mx < (double)cs_math_round(mx))
        num = 0;
    num2 = -1;
    my = ((double)((float)sim->world.mouse_y + sim->world.screen_position.y)
          / 16.0);
    if (my < (double)cs_math_round(my))
        num2 = 0;
    for (i = sim->world.player_tile_target_x + num;
         i <= sim->world.player_tile_target_x + num + 1; i++) {
        for (j = sim->world.player_tile_target_y + num2;
             j <= sim->world.player_tile_target_y + num2 + 1; j++) {
            if (!flag)
                continue;
            w_x = i;
            w_y = j;
            if (tile_wall(sim, w_x, w_y) <= 0)
                continue;
            if (!tr_wall_sets_main_wall_house((int32_t)tile_wall(sim, w_x, w_y))) {
                int32_t m;
                int32_t n;

                for (m = w_x - 1; m < w_x + 2; m++) {
                    for (n = w_y - 1; n < w_y + 2; n++) {
                        if (tile_wall(sim, m, n) != tile_wall(sim, w_x, w_y)) {
                            flag = 0;
                            break;
                        }
                    }
                }
            } else {
                flag = 0;
            }
        }
    }
    *wx = w_x;
    *wy = w_y;
}

static int try_hit_wall(tr_tick_sim_t *sim, tr_tick_player_t *p,
                        const tr_tick_item_t *it, int32_t w_x, int32_t w_y)
{
    int32_t damage;
    int rc;
    uint16_t type;

    /* Player.ItemCheck_UseMiningTools_TryHittingWall Player.cs 38370. */
    if (tile_wall(sim, w_x, w_y) <= 0)
        return TR_TICK_OK;
    if (tile_active(sim, w_x, w_y)
        && w_x == sim->world.player_tile_target_x
        && w_y == sim->world.player_tile_target_y) {
        type = tile_type(sim, w_x, w_y);
        if (type < 699 && (sim->world.tile_hammer[type] || !p->pound_release))
            return TR_TICK_OK;
    }
    if (p->tool_time != 0 || p->item_animation <= 0 || !p->control_use_item
        || it->hammer <= 0 || !tr_player_can_smash_wall(sim, w_x, w_y))
        return TR_TICK_OK;
    damage = tr_f32_to_i32((float)it->hammer * 1.5f);
    rc = tr_player_pick_wall(sim, w_x, w_y, damage);
    if (rc != TR_TICK_OK)
        return rc;
    p->item_time = it->use_time / 2;
    return TR_TICK_OK;
}

static uint32_t tile_bits(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!tile_in(sim, x, y))
        return 0;
    return sim->ck->world.state[tile_id(sim, x, y)].bits;
}

static int32_t tile_slope(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return (int32_t)((tile_bits(sim, x, y) & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static int tile_half(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return (tile_bits(sim, x, y) & TR_STATE_HALF_BLOCK) != 0;
}

static int tile_nactive(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint32_t b = tile_bits(sim, x, y);

    return (b & TR_STATE_ACTIVE) != 0 && (b & TR_STATE_ACTUATED) == 0;
}

static void set_frame_x(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t fx)
{
    if (!tile_in(sim, x, y))
        return;
    sim->ck->world.state[tile_id(sim, x, y)].frame_x = (int16_t)fx;
    tr_tick_mark_tile_dirty(sim->ck, x, y);
}

static int is_platform_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Main.tile[x, y].type of an empty tile is 0, not a platform. */
    return tr_tile_sets_platforms((int32_t)tile_type(sim, x, y));
}

static int is_locked_door(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.IsLockedDoor WorldGen.cs 51104-51116 (type only, no active
     * check). */
    if (tile_type(sim, x, y) != 10)
        return 0;
    if (tile_frame_y(sim, x, y) < 594 || tile_frame_y(sim, x, y) > 646)
        return 0;
    return tile_frame_x(sim, x, y) < 54;
}

static int is_tree_type(int32_t t)
{
    /* WorldGen.IsTreeType WorldGen.cs 64640-64646. */
    return t >= 0 && tr_tile_sets_is_atree_trunk(t);
}

static int solid_type(const tr_tick_sim_t *sim, int32_t t)
{
    return t >= 0 && t < 699 && sim->world.tile_solid[t];
}

static int pound_platform(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t num = 1;
    int32_t slope = 2;
    int32_t cur;

    /* Player.cs 38443-38479. */
    if (tile_half(sim, x, y))
        return tr_tick_pound_tile(sim, x, y);
    if (is_platform_at(sim, x + 1, y - 1) || is_platform_at(sim, x - 1, y + 1)
        || (tr_player_worldgen_solid_tile(sim, x + 1, y)
            && !tr_player_worldgen_solid_tile(sim, x - 1, y))) {
        num = 2;
        slope = 1;
    }
    cur = tile_slope(sim, x, y);
    if (cur == 0)
        return tr_tick_slope_tile_to(sim, x, y, num);
    if (cur == num)
        return tr_tick_slope_tile_to(sim, x, y, slope);
    TR_TRY(tr_tick_slope_tile(sim, x, y));
    return tr_tick_pound_tile(sim, x, y);
}

static void pound_trap(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t num5 = 0;
    int32_t fx = tile_frame_x(sim, x, y) / 18;

    /* Player.cs 38484-38532. */
    switch (tile_frame_y(sim, x, y) / 18) {
    case 0:
    case 1:
    case 2:
    case 5:
        switch (fx) {
        case 0: num5 = 2; break;
        case 1: num5 = 3; break;
        case 2: num5 = 4; break;
        case 3: num5 = 5; break;
        case 4: num5 = 1; break;
        case 5: num5 = 0; break;
        default: break;
        }
        break;
    case 3:
    case 4:
        switch (fx) {
        case 0:
        case 1: num5 = 3; break;
        case 3: num5 = 2; break;
        case 2: num5 = 4; break;
        case 4: num5 = 0; break;
        default: break;
        }
        break;
    default:
        break;
    }
    set_frame_x(sim, x, y, num5 * 18);
}

static void pound_pressure_pad(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t num6 = -1, num7 = -1, num8 = -1, num9 = -1;
    int32_t tree = -1, tree2 = -1, tree3 = -1, tree4 = -1;
    int flag = 0, flag2 = 0, flag3 = 0, flag4 = 0;
    int32_t s2 = tile_slope(sim, x, y - 1);
    int32_t s3 = tile_slope(sim, x, y + 1);
    int32_t s4 = tile_slope(sim, x - 1, y);
    int32_t s5 = tile_slope(sim, x + 1, y);
    int32_t num11 = -2;

    /* Player.cs 38545-38623. topSlope 1|2, bottomSlope 3|4, leftSlope 2|4,
     * rightSlope 1|3 (Tile.cs 342-390). */
    if (tile_nactive(sim, x, y - 1) && !(s2 == 3 || s2 == 4))
        num7 = (int32_t)tile_type(sim, x, y - 1);
    if (tile_nactive(sim, x, y + 1) && !tile_half(sim, x, y + 1) && !(s3 == 1 || s3 == 2))
        num6 = (int32_t)tile_type(sim, x, y + 1);
    if (tile_nactive(sim, x - 1, y) && (s4 == 0 || s4 % 2 != 1))
        num8 = (int32_t)tile_type(sim, x - 1, y);
    if (tile_nactive(sim, x + 1, y) && (s5 == 0 || s5 % 2 != 0))
        num9 = (int32_t)tile_type(sim, x + 1, y);
    if (tile_nactive(sim, x - 1, y + 1))
        tree = (int32_t)tile_type(sim, x - 1, y + 1);
    if (tile_nactive(sim, x + 1, y + 1))
        tree2 = (int32_t)tile_type(sim, x + 1, y + 1);
    if (tile_nactive(sim, x - 1, y - 1))
        tree3 = (int32_t)tile_type(sim, x - 1, y - 1);
    if (tile_nactive(sim, x + 1, y - 1))
        tree4 = (int32_t)tile_type(sim, x + 1, y - 1);
    if (num6 >= 0 && solid_type(sim, num6)
        && (!tr_tile_sets_main_tile_no_attach(num6) || tr_tile_sets_platforms(num6))
        && (s3 == 3 || s3 == 4 || s3 == 0) && !tile_half(sim, x, y + 1))
        flag4 = 1;
    if (num7 >= 0 && solid_type(sim, num7)
        && (!tr_tile_sets_main_tile_no_attach(num7)
            || (tr_tile_sets_platforms(num7) && tile_half(sim, x, y - 1)))
        && (s2 == 1 || s2 == 2 || s2 == 0 || tile_half(sim, x, y - 1)))
        flag = 1;
    if ((num8 >= 0 && solid_type(sim, num8) && !tr_tile_sets_main_tile_no_attach(num8)
         && (s4 == 2 || s4 == 4 || s4 == 0) && !tile_half(sim, x - 1, y))
        || (num8 >= 0 && tr_tile_sets_is_beam(num8))
        || (is_tree_type(num8) && is_tree_type(tree3) && is_tree_type(tree)))
        flag2 = 1;
    if ((num9 >= 0 && solid_type(sim, num9) && !tr_tile_sets_main_tile_no_attach(num9)
         && (s5 == 1 || s5 == 3 || s5 == 0) && !tile_half(sim, x + 1, y))
        || (num9 >= 0 && tr_tile_sets_is_beam(num9))
        || (is_tree_type(num9) && is_tree_type(tree4) && is_tree_type(tree2)))
        flag3 = 1;
    switch (tile_frame_x(sim, x, y) / 22) {
    case 0:
        num11 = flag2 ? 2 : (flag ? 1 : (flag3 ? 3 : -1));
        break;
    case 2:
        num11 = flag ? 1 : (flag3 ? 3 : (flag4 ? 0 : -1));
        break;
    case 1:
        num11 = flag3 ? 3 : (flag4 ? 0 : (flag2 ? 2 : -1));
        break;
    case 3:
        num11 = flag4 ? 0 : (flag2 ? 2 : (flag ? 1 : -1));
        break;
    default:
        break;
    }
    if (num11 == -1)
        return;
    if (num11 == -2)
        num11 = 0;
    set_frame_x(sim, x, y, 22 * num11);
}

static int pound_slope_cycle(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t num12 = 1;
    int32_t num13 = 1;
    int32_t num14 = 2;
    int32_t cur = tile_slope(sim, x, y);
    int32_t r = tile_slope(sim, x + 1, y);

    /* Player.cs 38625-38671. */
    if ((tr_player_worldgen_solid_tile(sim, x + 1, y) || r == 1 || r == 3)
        && !tr_player_worldgen_solid_tile(sim, x - 1, y)) {
        num13 = 2;
        num14 = 1;
    }
    if (tr_player_worldgen_solid_tile(sim, x, y - 1)
        && !tr_player_worldgen_solid_tile(sim, x, y + 1))
        num12 = -1;
    if (num12 == 1) {
        if (cur == 0)
            return tr_tick_slope_tile_to(sim, x, y, num13);
        if (cur == num13)
            return tr_tick_slope_tile_to(sim, x, y, num14);
        if (cur == num14)
            return tr_tick_slope_tile_to(sim, x, y, num13 + 2);
        if (cur == num13 + 2)
            return tr_tick_slope_tile_to(sim, x, y, num14 + 2);
        return tr_tick_slope_tile(sim, x, y);
    }
    if (cur == 0)
        return tr_tick_slope_tile_to(sim, x, y, num13 + 2);
    if (cur == num13 + 2)
        return tr_tick_slope_tile_to(sim, x, y, num14 + 2);
    if (cur == num14 + 2)
        return tr_tick_slope_tile_to(sim, x, y, num13);
    if (cur == num13)
        return tr_tick_slope_tile_to(sim, x, y, num14);
    return tr_tick_slope_tile(sim, x, y);
}

static int try_pound(tr_tick_sim_t *sim, tr_tick_player_t *p,
                     const tr_tick_item_t *it, int32_t hit_id,
                     int *can_hit_walls, int32_t x, int32_t y)
{
    uint16_t type;
    int can_slope;
    int vanilla;
    int32_t damage_amount;

    /* Player.ItemCheck_UseMiningTools_TryPoundingTile Player.cs 38421-38685.
     * TileLoader.Slope is false unmodded. NetMessage is culled (netMode 0);
     * SoundEngine is presentation. */
    type = tile_active(sim, x, y) ? tile_type(sim, x, y) : 0;
    can_slope = (it->hammer > 0 && tile_active(sim, x, y) && p->pound_release) ? 1 : 0;
    vanilla = 0;
    if (type < 699)
        vanilla = (sim->world.tile_solid[type] || type == 314 || type == 351
                   || type == 424 || type == 442) ? 1 : 0;
    if (!can_slope || !(vanilla || tr_tile_sets_can_be_sloped((int32_t)type))) {
        /* Player.cs 38685: also the inactive tile after a smashed altar and
         * the pickaxe swing (tape-e3 record tick 276). */
        p->pound_release = 0;
        return TR_TICK_OK;
    }
    *can_hit_walls = 0;
    TR_TRY(apply_item_time(sim, p, it, 1.0f));
    damage_amount = 100;
    if (is_locked_door(sim, x, y - 1) || is_locked_door(sim, x, y + 1))
        damage_amount = 0;
    if (ht_add_damage(sim, hit_id, damage_amount, 1) < 100)
        return tr_tick_kill_tile_effect_only(sim, x, y);
    ht_clear_mining_cache_at(sim, x, y);
    if (!p->pound_release)
        return TR_TICK_OK;
    type = tile_type(sim, x, y);
    if (tr_tile_sets_platforms((int32_t)type)) {
        TR_TRY(pound_platform(sim, x, y));
    } else if (type == 314) {
        TR_TRY(tr_tick_minecart_pound_track(sim, x, y));
    } else if (type == 137) {
        pound_trap(sim, x, y);
    } else if (type == 424) {
        int32_t fx = tile_frame_x(sim, x, y);

        set_frame_x(sim, x, y, fx == 0 ? 18 : (fx == 18 ? 36 : 0));
    } else if (type == 442) {
        pound_pressure_pad(sim, x, y);
    } else if ((tile_half(sim, x, y) || tile_slope(sim, x, y) != 0)
               && !(type < 699 && sim->world.tile_solid_top[type])) {
        TR_TRY(pound_slope_cycle(sim, x, y));
    } else {
        TR_TRY(tr_tick_pound_tile(sim, x, y));
    }
    p->pound_release = 0;
    return TR_TICK_OK;
}

static int actually_use_tool(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             const tr_tick_item_t *it, int *can_hit_walls,
                             int32_t x, int32_t y)
{
    int32_t hit_id = -1;
    int32_t dmg = 0;
    uint16_t type;
    int can;
    int rc;

    /* Player.ItemCheck_UseMiningTools_ActuallyUseMiningTool Player.cs 38148. */
    *can_hit_walls = 1;
    if (!tile_active(sim, x, y))
        return TR_TICK_OK;
    type = tile_type(sim, x, y);
    if (type >= 699)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "tile type %d out of range Player.cs:38153",
                                (int)type);
    if ((it->pick > 0 && !sim->world.tile_axe[type] && !sim->world.tile_hammer[type])
        || (it->axe > 0 && sim->world.tile_axe[type])
        || (it->hammer > 0 && sim->world.tile_hammer[type]))
        *can_hit_walls = 0;
    hit_id = ht_hit_object(sim, x, y, 1);
    if (sim->world.tile_no_fail[type])
        dmg = 100;
    if (sim->world.tile_hammer[type]) {
        /* Player.cs 38164-38201. Type 31 is world-orb-smash.
         * Other hammer tiles stay fail-closed. */
        *can_hit_walls = 0;
        if (it->hammer <= 0)
            return try_pound(sim, p, it, hit_id, can_hit_walls, x, y);
        if (type != 31 && type != 26)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED hammer tile %d Player.cs:38164",
                                    (int)type);
        dmg += it->hammer;
        rc = tr_player_can_kill_tile(sim, x, y, &can);
        if (rc != TR_TICK_OK)
            return rc;
        if (!can)
            dmg = 0;
        /* Altar with a weak hammer or before hardmode: Hurt(ByOther(4),
         * statLife / 2). Player.cs 38178-38181 (world lane). */
        if (type == 26 && (it->hammer < 80 || !sim->world.hard_mode))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED altar Hurt Player.cs:38180");
        if (ht_add_damage(sim, hit_id, dmg, 1) >= 100) {
            ht_clear_mining_cache_at(sim, x, y);
            rc = tr_tick_kill_tile(sim, x, y);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            rc = tr_tick_kill_tile_fail(sim, x, y);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (dmg != 0)
            ht_prune(sim); /* Player.cs 38200-38201. */
        rc = apply_item_time(sim, p, it, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        return try_pound(sim, p, it, hit_id, can_hit_walls, x, y);
    }
    if (sim->world.tile_axe[type]) {
        if (type == 80)
            dmg += tr_f32_to_i32((float)(it->axe * 3) * 1.2f);
        else
            dmg += tr_f32_to_i32((float)it->axe * 1.2f);
        if (sim->world.get_good_world)
            dmg = tr_f32_to_i32((float)((double)dmg * 1.3));
        if (it->axe > 0) {
            rc = tr_player_can_kill_tile(sim, x, y, &can);
            if (rc != TR_TICK_OK)
                return rc;
            if (!can)
                dmg = 0;
            if (sim->world.dont_starve_world && sim->world.my_player == p->who_am_i
                && dmg > 0 && type == 80)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED dontStarve cactus Player.cs:38220");
            if (ht_add_damage(sim, hit_id, dmg, 1) >= 100) {
                /* Player.cs 38224-38239: Lucy the Axe talks when a tree,
                 * gem tree or cactus breaks. The popup velocity is drawing
                 * state only. */
                if (p->who_am_i == sim->world.my_player && it->type == 5095
                    && (tr_tile_sets_is_atree_trunk(type) || type == 323
                        || type == 80)) {
                    if (type == 80) {
                        rc = tr_player_lucy_try_with_cooldown(sim, p, 6);
                        if (rc != TR_TICK_OK)
                            return rc;
                    } else {
                        rc = tr_player_lucy_create(sim, p);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
                ht_clear_mining_cache_at(sim, x, y);
                rc = tr_tick_kill_tile(sim, x, y);
                if (rc != TR_TICK_OK)
                    return rc;
                if (it->type == 5295)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED TryReplantingTree Player.cs:38244");
            } else {
                rc = tr_tick_kill_tile_fail(sim, x, y);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (dmg != 0)
                ht_prune(sim); /* Player.cs 38257-38258. */
            rc = apply_item_time(sim, p, it, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (it->pick > 0) {
        rc = tr_player_pick_tile(sim, p, x, y, it->pick);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->pick > 0) {
        rc = apply_item_time(sim, p, it, p->pick_speed);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return try_pound(sim, p, it, hit_id, can_hit_walls, x, y);
}

static int use_shovel(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_tick_item_t *sitem,
                      int32_t sx, int32_t sy)
{
    int32_t i;
    int32_t j;
    int rc;

    /* Player.UseShovel / DamageTileWithShovel Player.cs 38066-38090.
     * Framing.GetTileSafely of an inactive tile reads type 0. */
    for (i = sx - 1; i <= sx + 1; i++) {
        for (j = sy - 1; j <= sy + 1; j++) {
            int32_t type;

            if (!tile_in(sim, i, j))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED shovel outside the world Player.cs:38082");
            type = (int32_t)tile_type(sim, i, j);
            if (!tr_tile_sets_can_be_dug_by_shovel(type))
                continue;
            if (tile_active(sim, i, j)
                && (tr_tile_sets_conversion_grass(type)
                    || tr_tile_sets_conversion_jungle_grass(type) || type == 70
                    || type == 633)) {
                rc = tr_player_pick_tile(sim, p, i, j, 100);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = tr_player_pick_tile(sim, p, i, j, 30);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return apply_item_time(sim, p, sitem, p->pick_speed);
}

int tr_tick_player_item_check_use_mining_tools(tr_tick_sim_t *sim,
                                               tr_tick_player_t *p,
                                               tr_tick_item_t *sitem)
{
    int flag;
    int shovel;
    int can_hit_walls = 0;
    int32_t tx;
    int32_t ty;
    int32_t w_x;
    int32_t w_y;
    int rc;

    /* Player.ItemCheck_UseMiningTools Player.cs 38092. Isolated steps
     * start with an empty HitTile (schema-skipped). In-world tape keeps
     * the accumulator across ticks (tape-e3 tick 291) and starts from a
     * new HitTile: order[i] = i, bufferLocation 0 (HitTile.cs 77-87). */
    if (!sim->in_world_tick || !ht_get(sim) || !ht_get(sim)->ready)
        ht_reset(sim);
    /* Player.cs 38095-38100: 4711 (Shovel) is a special tool whose usage
     * action is UseShovel and has no usage condition. */
    shovel = sitem->type == 4711;
    if (sitem->pick <= 0 && sitem->axe <= 0 && sitem->hammer <= 0 && !shovel)
        return TR_TICK_OK;
    flag = target_in_range(sim, p, sitem);
    if (p->no_building)
        flag = 0;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (p->tool_time == 0 && p->item_animation > 0 && p->control_use_item) {
        if (!tile_active(sim, tx, ty)
            || (is_tile_poundable(sim, tx, ty)
                && !tr_tile_sets_can_be_sloped((int32_t)tile_type(sim, tx, ty))))
            p->pound_release = 0;
    }
    if (!flag)
        return TR_TICK_OK;
    /* GamepadDisableCursorItemIcon is false without UsingGamepad. */
    p->cursor_item_icon_enabled = 1;
    sim->world.item_icon_cache_screen_position.x = (float)sim->world.mouse_x;
    sim->world.item_icon_cache_screen_position.y = (float)sim->world.mouse_y;
    sim->world.item_icon_cache_selected_item_id = sitem->type;
    sim->world.item_icon_cache_time = 10;
    if (p->tool_time == 0 && p->item_animation > 0 && p->control_use_item && shovel)
        return use_shovel(sim, p, sitem, tx, ty);
    if (p->tool_time == 0 && p->item_animation > 0 && p->control_use_item) {
        rc = actually_use_tool(sim, p, sitem, &can_hit_walls, tx, ty);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->release_use_item)
        p->pound_release = 1;
    if (p->tool_time == 0 && p->item_animation > 0 && p->control_use_item
        && can_hit_walls) {
        find_wall_to_hammer(sim, &w_x, &w_y);
        rc = try_hit_wall(sim, p, sitem, w_x, w_y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

void tr_player_item_tools_sim_reset(tr_tick_sim_t *sim)
{
    /* Per-load state (tr_player_sim_reset): HitTile starts empty. */
    if (sim && ht_get(sim))
        ht_get(sim)->ready = 0;
    if (sim && sim->pool_ptr[TR_PF_POOL_HIT_REPLACE])
        ((ht_state_t *)sim->pool_ptr[TR_PF_POOL_HIT_REPLACE])->ready = 0;
}

/* Player.GetBestPickaxe Player.cs 33127-33136. */
const tr_tick_item_t *tr_player_best_pickaxe(const tr_tick_player_t *p)
{
    const tr_tick_item_t *best = NULL;
    int32_t i;

    for (i = 0; i < 50; i++) {
        const tr_tick_item_t *c = &p->inventory[i];
        if (c->stack > 0 && c->pick > 0 && (best == NULL || c->pick > best->pick))
            best = c;
    }
    return best;
}

/* Player.PlaceThing_TryReplacingTiles Player.cs 32944-32982: the pickaxe
 * half of a block swap. *proceed is 1 when the hit finished (ClearMiningCacheAt
 * ran) and the caller goes on to WorldGen.ReplaceTile; 0 means the C#
 * returned false (canUse = false). */
int tr_player_replace_hit(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_tick_item_t *held,
                          int *proceed)
{
    const tr_tick_item_t *best = NULL;
    int32_t x = sim->world.player_tile_target_x;
    int32_t y = sim->world.player_tile_target_y;
    int32_t num, dmg = 0;
    int saved = s_ht_pool;
    int rc;

    *proceed = 0;
    best = tr_player_best_pickaxe(p);
    if (best == NULL)
        return TR_TICK_OK;
    s_ht_pool = TR_PF_POOL_HIT_REPLACE;
    if (!sim->in_world_tick || !ht_get(sim) || !ht_get(sim)->ready)
        ht_reset(sim);
    num = ht_hit_object(sim, x, y, 1);
    rc = get_pickaxe_damage(sim, x, y, best->pick, num, &dmg);
    if (rc != TR_TICK_OK || dmg == 0 || !tr_tick_is_tile_replacable(sim, x, y)) {
        s_ht_pool = saved;
        return rc;
    }
    if (ht_add_damage(sim, num, dmg, 1) < 100) {
        s_ht_pool = saved;
        /* Player.cs 32967-32979: fail dust, sounds (client), the stack
         * refund, dontConsumeWand, the pickaxe's item time and animation. */
        rc = tr_tick_tile_dust_rolls(sim, x, y, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_item_defaults_consumable((uint32_t)held->type))
            held->stack++;
        p->dont_consume_wand = 1;
        rc = apply_item_time(sim, p, best, p->pick_speed);
        if (rc != TR_TICK_OK)
            return rc;
        p->item_animation = (int32_t)((float)best->use_time * p->pick_speed);
        p->item_animation_max = p->item_animation;
        return TR_TICK_OK;
    }
    s_ht_pool = saved;
    ht_clear_mining_cache_at(sim, x, y);
    *proceed = 1;
    return TR_TICK_OK;
}

/* Player.ApplyItemTime(HeldItem) + SetItemAnimation(useAnimation) after a
 * successful ReplaceTile, Player.cs 32996-32997. */
int tr_player_replace_done(tr_tick_sim_t *sim, tr_tick_player_t *p, const tr_tick_item_t *held)
{
    int rc = apply_item_time(sim, p, held, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    p->item_animation = held->use_animation;
    p->item_animation_max = held->use_animation;
    return TR_TICK_OK;
}
