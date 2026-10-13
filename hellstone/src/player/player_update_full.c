/* Player.Update after UpdateBiomes, for player_update = full tapes.
 * Oracle: Player.cs:20517-23490 (UpdateMinionTarget to PlayerLoader.PostUpdate).
 *
 * The abort tapes stop Player.Update at UpdateNearbyInteractibleProjectilesList
 * (Player.cs:21230, null _projectilesToInteractWith). With player_update = full
 * the oracle runs the whole method, ItemCheck (via ItemCheckWrapped) and
 * GrabItems included, in the game's order. This file composes the separately
 * verified phase ports in that order and ports the glue between them.
 *
 * Tape identity: netMode 0, dedServ, isControlledByFilm set by ApplyAction,
 * so the local input block (Player.cs:20539-21085) is skipped. Dust.NewDust
 * screen-culls before its own RNG (Dust.cs:161). SoundEngine is a no-op under
 * dedServ. Unported arms fail closed with the C# line.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/player/player.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/npc/npc.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_collision.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world/door.h"
#include "terraria/world/dust_update.h"

#include <math.h>
#include <string.h>

enum {
    TR_PUF_BUFF_COUNT = 355,
    TR_PUF_MAX_BUFFS = 44,
    TR_PUF_TORCH_COUNT = 24,
    TR_PUF_EDGE_CAP = 64
};

enum {
    TR_PUF_CRACKED_SITE_A = 19439u,
    TR_PUF_CRACKED_SITE_B = 19442u
};

/* ---- small helpers ---------------------------------------------------- */

static int fail_line(tr_tick_sim_t *sim, const char *what)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "UNIMPLEMENTED %s", what);
}

static int bit_of(tr_tick_bits_byte_t b, int bit)
{
    return (b.value >> bit) & 1;
}

static int zone_snow(const tr_tick_player_t *p) { return bit_of(p->zone1, 5); }
static int zone_sandstorm(const tr_tick_player_t *p) { return bit_of(p->zone3, 7); }
static int zone_shimmer(const tr_tick_player_t *p) { return bit_of(p->zone5, 0); }
static int zone_dungeon(const tr_tick_player_t *p) { return bit_of(p->zone1, 0); }
static int zone_lihzhard(const tr_tick_player_t *p) { return bit_of(p->zone4, 5); }

static int sand_storm(const tr_tick_player_t *p)
{
    /* Player.sandStorm getter Player.cs:726: _sandStormLogicEnabled and
     * the Sandstorm in a Bottle jump (ExtraJump index 5) Active. */
    const tr_tick_extra_jump_state_t *st = &p->extra_jumps[5];
    return p->sand_storm_logic_enabled && st->enabled && !st->disabled && st->active;
}

static int trying_to_hover_up(const tr_tick_player_t *p)
{
    /* Player.TryingToHoverUp Player.cs:2740. */
    return p->control_up ? 1 : (p->try_keeping_hovering_up ? 1 : 0);
}

static int trying_to_hover_down(const tr_tick_player_t *p)
{
    /* Player.TryingToHoverDown Player.cs:2749. */
    return p->control_down ? 1 : (p->try_keeping_hovering_down ? 1 : 0);
}

static const tr_tick_item_t *held_item(const tr_tick_player_t *p)
{
    int32_t s = p->selected_item;
    if (s < 0 || s >= 59)
        s = 0;
    return &p->inventory[s];
}

static tr_ck_value_t *ck_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_value_t *ck_player(tr_tick_sim_t *sim, int32_t slot)
{
    if (!sim->ck || !sim->ck->players.objects)
        return NULL;
    if (slot < 0 || slot >= sim->ck->players.count)
        return NULL;
    return &sim->ck->players.objects[slot];
}

/* Player._blackListedTileCoordsForGrappling (HashSet<Point>, insertion
 * order). Only myPlayer grapples here; the items live in the checkpoint
 * player object. */
enum { BL_CAP = 90 };
enum { TR_PUF_DOOR_CAP = 16 };

/* Backing storage of checkpoint-tree values this file grows (grapple
 * blacklist, canJumpAgain, conveyor edge tiles, doorHelper list,
 * _projectilesToInteractWith): per sim, tr_tick_sim_pool id 45. */
enum { TR_PF_POOL_PUF_VALUES = 45 };
typedef struct {
    tr_ck_value_t bl_items[BL_CAP];
    int32_t cja_len[1];
    tr_ck_value_t cja_items[10];
    tr_ck_value_t conveyor_pts[TR_PUF_EDGE_CAP];
    tr_ck_value_t door_items[TR_PUF_DOOR_CAP];
    tr_ck_value_t door_fields[TR_PUF_DOOR_CAP];
    tr_ck_value_t interact_items[TR_TICK_SIM_PROJECTILE_CAP];
} puf_vals_t;

static puf_vals_t *puf_vals(tr_tick_sim_t *sim)
{
    return (puf_vals_t *)tr_tick_sim_pool(sim, TR_PF_POOL_PUF_VALUES, sizeof(puf_vals_t));
}

static tr_ck_value_t *grapple_blacklist(tr_tick_sim_t *sim, int32_t who)
{
    tr_ck_value_t *pl = ck_player(sim, who);
    tr_ck_value_t *h = pl ? ck_field(pl, "_blackListedTileCoordsForGrappling") : NULL;
    if (!h || (h->kind != TR_CK_KIND_HASHSET && h->kind != TR_CK_KIND_LIST))
        return NULL;
    return h;
}

void tr_player_grapple_blacklist_clear(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.ClearGrapplingBlacklist Player.cs:4342. */
    tr_ck_value_t *h = grapple_blacklist(sim, p->who_am_i);
    if (h) {
        h->n = 0;
        if (h->u.seq.lengths)
            h->u.seq.lengths[0] = 0;
    }
    p->black_listed_tile_coords_for_grappling = 0;
}

int tr_player_grapple_blacklisted(tr_tick_sim_t *sim, int32_t who, int32_t x, int32_t y)
{
    /* Player.IsBlacklistedForGrappling Player.cs:4347. */
    tr_ck_value_t *h = grapple_blacklist(sim, who);
    int32_t i;
    if (!h)
        return 0;
    for (i = 0; i < h->n; i++)
        if (h->u.seq.items[i].u.point.x == x && h->u.seq.items[i].u.point.y == y)
            return 1;
    return 0;
}

static int solid_tile_ij(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile WorldGen.cs:51917 (out of range -> false). */
    const tr_world_t *w = &sim->ck->world;
    size_t id;
    uint32_t b;
    uint16_t t;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    b = w->state[id].bits;
    t = w->tile_type[id];
    return (b & TR_STATE_ACTIVE) && t < 699 && sim->world.tile_solid[t]
        && !sim->world.tile_solid_top[t] && !(b & TR_STATE_HALF_BLOCK)
        && !(b & TR_STATE_SLOPE_MASK) && !(b & TR_STATE_ACTUATED);
}

static int update_blacklist_for_grappling(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    puf_vals_t *vpool = puf_vals(sim);
    /* Player.UpdateBlacklistedTilesForGrappling Player.cs:4349. */
    tr_ck_value_t *h = grapple_blacklist(sim, p->who_am_i);
    int32_t i;
    int32_t n = 0;
    if (!vpool)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "player value pool");
    if (!h)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "_blackListedTileCoordsForGrappling missing");
    for (i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *q = &sim->projectiles[i];
        int32_t px;
        int32_t py;
        int32_t j;
        int32_t k;
        if (!q->active || q->owner != p->who_am_i || q->ai_style != 7 || q->ai[0] != 2.0f)
            continue;
        /* Center.ToTileCoordinates. */
        px = (int32_t)((q->position.x + (float)(q->width / 2)) / 16.0f);
        py = (int32_t)((q->position.y + (float)(q->height / 2)) / 16.0f);
        for (j = -1; j <= 1; j++) {
            for (k = -1; k <= 1; k++) {
                int32_t e;
                int dup = 0;
                if (solid_tile_ij(sim, px + j, py + k))
                    continue;
                for (e = 0; e < n; e++)
                    if (vpool->bl_items[e].u.point.x == px + j && vpool->bl_items[e].u.point.y == py + k)
                        dup = 1;
                if (dup)
                    continue;
                if (n >= BL_CAP)
                    return fail_line(sim, "grappling blacklist overflow");
                memset(&vpool->bl_items[n], 0, sizeof(vpool->bl_items[n]));
                vpool->bl_items[n].kind = TR_CK_KIND_POINT;
                vpool->bl_items[n].u.point.x = px + j;
                vpool->bl_items[n].u.point.y = py + k;
                n++;
            }
        }
    }
    h->n = n;
    h->u.seq.items = n ? vpool->bl_items : NULL;
    if (h->u.seq.lengths)
        h->u.seq.lengths[0] = n;
    p->black_listed_tile_coords_for_grappling = n;
    return TR_TICK_OK;
}

/* Player.QuickGrapple Player.cs:4378 (QuickGrapple_GetItemToUse 4602,
 * UpdateBlacklistedTilesForGrappling 4349). PlayerInput
 * .GrappleAndInteractAreShared is false on keyboard input. */
static int quick_grapple(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_ck_value_t *pl;
    const tr_tick_item_t *item = NULL;
    int32_t shoot;
    int32_t i;
    int can_use = 0;
    int rc;
    float vx;
    float vy;
    float cx;
    float cy;
    float num21;
    float num22;
    float num23;
    int32_t slot = -1;

    if (p->frozen || p->tongued || p->webbed || p->stoned || p->dead)
        return TR_TICK_OK;
    if (p->no_items)
        return TR_TICK_OK;
    if (p->mount.active) {
        /* Player.cs:4387-4388. */
        rc = tr_mount_dismount(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* QuickGrapple_GetItemToUse Player.cs:4602: miscEquips[4] first. It lives
     * in the checkpoint's item array; SetDefaults of its type gives the hook
     * stats (a prefixed hook fails closed). Scratch rebuilt on each use. */
    pl = ck_player(sim, p->who_am_i);
    {
        static tr_tick_item_t s_misc_hook;
        tr_ck_value_t *me = pl ? ck_field(pl, "miscEquips") : NULL;
        if (me && me->kind == TR_CK_KIND_ARRAY && me->n > 4) {
            tr_ck_value_t *it = &me->u.seq.items[4];
            tr_ck_value_t *h;
            if (it->kind == TR_CK_KIND_NULLABLE)
                it = it->u.inner;
            h = it ? ck_field(it, "shoot") : NULL;
            if (h && h->kind == TR_CK_KIND_I32 && h->u.i32 > 0 && h->u.i32 < 1022
                && sim->world.proj_hook[h->u.i32]) {
                tr_ck_value_t *tf = ck_field(it, "type");
                tr_ck_value_t *pf = ck_field(it, "prefix");
                if (!tf || tf->kind != TR_CK_KIND_I32 || tf->u.i32 <= 0)
                    return fail_line(sim, "QuickGrapple miscEquips[4] type Player.cs:4605");
                if (pf && pf->kind == TR_CK_KIND_I32 && pf->u.i32 != 0)
                    return fail_line(sim, "QuickGrapple miscEquips[4] prefixed hook Player.cs:4605");
                rc = tr_item_set_defaults_in_place(&s_misc_hook, (uint32_t)tf->u.i32);
                if (rc != TR_TICK_OK)
                    return rc;
                if (s_misc_hook.shoot != h->u.i32)
                    return fail_line(sim, "QuickGrapple miscEquips[4] shoot vs defaults Player.cs:4605");
                item = &s_misc_hook;
            }
        }
    }
    for (i = 0; !item && i < 58 && i < (int32_t)(sizeof(p->inventory) / sizeof(p->inventory[0])); i++) {
        int32_t sh = p->inventory[i].shoot;
        if (sh >= 0 && sh < 1022 && sim->world.proj_hook[sh]) {
            item = &p->inventory[i];
            break;
        }
    }
    if (!item)
        return TR_TICK_OK;
    rc = tr_player_item_check_can_use(sim, p, item, &can_use);
    if (rc != TR_TICK_OK)
        return rc;
    if (!can_use)
        return TR_TICK_OK;
    shoot = item->shoot;
    if (shoot != 73 && shoot != 165 && shoot != 372 && shoot != 652 && item->type == 3572) {
        /* Player.cs:4438-4450: at most 4 lunar hooks (3 unless one is
         * latched). */
        int32_t num6 = 0;
        int flag2 = 0;
        for (i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
            const tr_tick_projectile_t *q = &sim->projectiles[i];
            if (q->active && q->owner == sim->world.my_player && q->type >= 646 && q->type <= 649) {
                num6++;
                if (q->ai[0] == 2.0f)
                    flag2 = 1;
            }
        }
        if (num6 > 4 || (!flag2 && num6 > 3))
            return TR_TICK_OK;
    } else {
        /* Player.cs 4401-4458: per-hook projectile limits. */
        int32_t lim = -1;
        int32_t cnt = 0;
        if (shoot == 73)
            lim = 1;
        else if (shoot == 165)
            lim = 8;
        else if (shoot == 372)
            lim = 2;
        else if (shoot == 652)
            lim = 1;
        for (i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
            const tr_tick_projectile_t *q = &sim->projectiles[i];
            if (!q->active || q->owner != sim->world.my_player)
                continue;
            if (lim >= 0) {
                if (q->type == shoot || (shoot == 73 && q->type == 74))
                    cnt++;
            } else if (q->type == shoot && q->ai[0] != 2.0f) {
                return TR_TICK_OK;
            }
        }
        if (lim >= 0 && cnt > lim)
            return TR_TICK_OK;
    }
    rc = update_blacklist_for_grappling(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.net_mode == 1)
        return fail_line(sim, "QuickGrapple netMode 1 Player.cs:4470");
    if (shoot >= 0 && shoot < 1022 && tr_proj_sets_single_grapple_hook(shoot)) {
        p->grappling[0] = -1;
        p->grap_count = 0;
        for (i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
            tr_tick_projectile_t *q = &sim->projectiles[i];
            if (q->active && q->owner == p->who_am_i && q->type >= 0 && q->type < 1022
                && tr_proj_sets_single_grapple_hook(q->type)) {
                rc = tr_projectile_kill(sim, q);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (shoot == 256 || shoot == 652) {
        /* Player.cs 4505-4540: keep at most one older Skeletron Hand / Static hook. */
        int32_t n9 = 0;
        int32_t n10 = -1;
        int32_t n11 = 100000;
        for (i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
            const tr_tick_projectile_t *q = &sim->projectiles[i];
            if (q->active && q->owner == p->who_am_i && q->type == shoot) {
                n9++;
                if (q->time_left < n11) {
                    n10 = i;
                    n11 = q->time_left;
                }
            }
        }
        if (n9 > 1 && n10 >= 0) {
            rc = tr_projectile_kill(sim, &sim->projectiles[n10]);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (item->type == 3572) {
        /* Player.cs:4550-4575: the next lunar hook after the newest one. */
        int32_t num18 = -1;
        int32_t num19 = -1;
        for (i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
            const tr_tick_projectile_t *q = &sim->projectiles[i];
            if (q->active && q->owner == p->who_am_i && q->type >= 646 && q->type <= 649
                && (num19 == -1 || num19 < q->time_left)) {
                num18 = q->type;
                num19 = q->time_left;
            }
        }
        if (num18 == 646)
            shoot = 647;
        else if (num18 == 647)
            shoot = 648;
        else if (num18 == 648)
            shoot = 649;
        else if (num18 == -1 || num18 == 649)
            shoot = 646;
    }
    if (shoot == 73) {
        /* Player.cs 4542-4546: the second Dual Hook shot is 74. */
        for (i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
            const tr_tick_projectile_t *q = &sim->projectiles[i];
            if (q->active && q->owner == p->who_am_i && q->type == 73)
                shoot = 74;
        }
    }
    cx = p->position.x + (float)p->width * 0.5f;
    cy = p->position.y + (float)p->height * 0.5f;
    num21 = (float)sim->world.mouse_x + sim->world.screen_position.x - cx;
    num22 = (float)sim->world.mouse_y + sim->world.screen_position.y - cy;
    if (p->grav_dir == -1.0f)
        num22 = sim->world.screen_position.y + (float)sim->world.screen_height
            - (float)sim->world.mouse_y - cy;
    num23 = (float)sqrt((double)(num21 * num21 + num22 * num22));
    if ((isnan(num21) && isnan(num22)) || (num21 == 0.0f && num22 == 0.0f)) {
        num21 = (float)p->direction;
        num22 = 0.0f;
        num23 = item->shoot_speed;
    } else {
        num23 = item->shoot_speed / num23;
    }
    vx = num21 * num23;
    vy = num22 * num23;
    return tr_projectile_new(sim, cx, cy, vx, vy, shoot, item->damage, item->knock_back,
                             p->who_am_i, 0.0f, 0.0f, 0.0f, &slot);
}

static int dust_rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                                int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

/* ---- tile helpers (Main.tile reads) ------------------------------------ */

static const tr_world_t *wld(const tr_tick_sim_t *sim)
{
    return &sim->ck->world;
}

static int t_in(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wld(sim);
    return w->tile_type && w->state && x >= 0 && y >= 0 && x < w->width
        && y < w->height;
}

static uint32_t t_bits(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wld(sim);
    if (!t_in(sim, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].bits;
}

static int t_active(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return (t_bits(sim, x, y) & TR_STATE_ACTIVE) != 0;
}

static int t_nactive(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint32_t b = t_bits(sim, x, y);
    return (b & TR_STATE_ACTIVE) != 0 && (b & TR_STATE_ACTUATED) == 0;
}

static int t_half(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return (t_bits(sim, x, y) & TR_STATE_HALF_BLOCK) != 0;
}

static int t_slope(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return (int)((t_bits(sim, x, y) & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static int32_t t_type(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wld(sim);
    if (!t_in(sim, x, y))
        return 0;
    return (int32_t)w->tile_type[tr_tile_id(w, x, y)];
}

static int32_t t_liquid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wld(sim);
    if (!t_in(sim, x, y))
        return 0;
    return (int32_t)w->liquid[tr_tile_id(w, x, y)].amount;
}

static int16_t t_frame_x(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wld(sim);
    if (!t_in(sim, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_x;
}

static int16_t t_frame_y(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wld(sim);
    if (!t_in(sim, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_y;
}

static int m_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid[type] != 0;
}

static int m_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid_top[type] != 0;
}

static int top_slope(int s) { return s == 1 || s == 2; }
static int left_slope(int s) { return s == 2 || s == 4; }
static int right_slope(int s) { return s == 1 || s == 3; }

/* WorldGen.PlatformProperTopFrame WorldGen.cs 51958-51974 (PlatformFrameWidth
 * 18, TileObjectData.cs:4964). */
static int platform_proper_top(int16_t frame_x)
{
    int num = (int)frame_x / 18;

    if ((num < 0 || num > 7) && (num < 12 || num > 16)) {
        if (num >= 25)
            return num <= 26;
        return 0;
    }
    return 1;
}

static int wg_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile WorldGen.cs:51917, noDoors false. Out of range
     * throws and is caught as false. */
    int32_t type;
    if (!t_in(sim, x, y))
        return 0;
    if (!t_active(sim, x, y))
        return 0;
    type = t_type(sim, x, y);
    return m_solid(sim, type) && !m_solid_top(sim, type) && !t_half(sim, x, y)
        && t_slope(sim, x, y) == 0 && (t_bits(sim, x, y) & TR_STATE_ACTUATED) == 0;
}

static int wg_solid_allow_bottom_slope(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                       int *out)
{
    /* WorldGen.SolidTileAllowBottomSlope WorldGen.cs:51968. */
    int32_t type;
    *out = 0;
    if (!t_in(sim, x, y))
        return TR_TICK_OK;
    if (!t_active(sim, x, y))
        return TR_TICK_OK;
    type = t_type(sim, x, y);
    if (!m_solid(sim, type) && !m_solid_top(sim, type))
        return TR_TICK_OK;
    if (top_slope(t_slope(sim, x, y))) {
        /* WorldGen.PlatformProperTopFrame WorldGen.cs:51958-51974
         * (PlatformFrameWidth 18, TileObjectData.cs:4964): a top slope
         * only passes for a platform with a proper top frame. */
        if (!tr_tile_sets_platforms(type)
            || !platform_proper_top(t_frame_x(sim, x, y)))
            return TR_TICK_OK;
    }
    if (t_half(sim, x, y) || (t_bits(sim, x, y) & TR_STATE_ACTUATED) != 0)
        return TR_TICK_OK;
    *out = 1;
    return TR_TICK_OK;
}

static tr_vec2_t v2(float x, float y)
{
    tr_vec2_t v;
    v.x = x;
    v.y = y;
    return v;
}

/* ---- Player.Update pieces ---------------------------------------------- */

static int torch_consume_and_calculate(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* UpdateTorchLuck_ConsumeCountersAndCalculate Player.cs:15305. */
    const tr_tick_item_t *it = held_item(p);
    const uint8_t *t = p->nearby_torch;
    float num = 0.0f;
    float num2 = 0.0f;
    int snow = bit_of(p->zone1, 5);
    int desert = bit_of(p->zone2, 5);
    int jungle = bit_of(p->zone1, 4);
    int shroom = bit_of(p->zone2, 6);
    int corrupt = bit_of(p->zone1, 1);
    int crimson = bit_of(p->zone1, 6);
    int hallow = bit_of(p->zone1, 2);

    p->lucky_torch_counter = 0;
    p->torch_luck = 0.0f;
    /* Entity.Center halves width and height as ints (Entity.cs 77). */
    p->next_torch_luck_check_center.x = p->position.x + (float)(p->width / 2);
    p->next_torch_luck_check_center.y = p->position.y + (float)(p->height / 2);
    if (it->create_tile == 4 && it->place_style < TR_PUF_TORCH_COUNT)
        p->nearby_torch[it->place_style] = 1;
    if (!zone_dungeon(p) && !zone_lihzhard(p)) {
        if (t[9]) { if (snow) num2 += 1.0f; else num += 1.0f; }
        if (t[16]) { if (desert) num2 += 1.0f; else num += 1.0f; }
        if (t[17]) {
            /* Player.cs:15333: (int)Center.X / 16, (int)Center.Y / 16. */
            float ccx = p->position.x + (float)(p->width / 2);
            float ccy = p->position.y + (float)(p->height / 2);
            if (tr_tick_ocean_depths(sim, tr_f32_to_i32(ccx) / 16, tr_f32_to_i32(ccy) / 16))
                num2 += 1.0f;
            else if (p->dry_coral_torch)
                num += 1.0f;
        }
        if (t[21]) { if (jungle) num2 += 1.0f; else num += 1.0f; }
        if (t[22]) { if (shroom) num2 += 1.0f; else num += 1.0f; }
        if (t[18]) { if (corrupt) num2 += 1.0f; else num += 1.0f; }
        if (t[8] && corrupt) num2 += 1.0f;
        if (t[19]) { if (crimson) num2 += 1.0f; else num += 1.0f; }
        if (t[11] && crimson) num2 += 1.0f;
        if (t[20]) { if (hallow) num2 += 1.0f; else num += 1.0f; }
        if (t[13] && !snow && !desert && !corrupt && !crimson && !hallow && !jungle)
            num2 += 0.5f;
        if (t[0]) {
            if (snow)
                num += 2.0f;
            else if (desert || corrupt || crimson || hallow)
                num += 0.5f;
        }
    }
    if (num2 >= 1.0f)
        p->torch_luck += 1.0f;
    else if (num2 > 0.0f)
        p->torch_luck += 0.5f;
    if (num >= 2.0f)
        p->torch_luck += -1.5f;
    else if (num >= 1.0f)
        p->torch_luck += -1.0f;
    else if (num > 0.0f)
        p->torch_luck += -0.5f;
    p->dry_coral_torch = 0;
    memset(p->nearby_torch, 0, sizeof(p->nearby_torch));
    if (p->torch_luck < 0.0f)
        p->torch_luck = 0.0f;
    if (p->torch_god_cooldown <= 0 && !p->unlocked_biome_torches && p->nearby_torches > 100
        && !p->happy_fun_torch_time && (double)p->position.y > sim->world.world_surface * 16.0) {
        /* Player.cs:15417-15429: no Torch God's Favor (5043) in inventory. */
        int32_t j;
        int has = 0;
        for (j = 0; j < 59; j++) {
            if (p->inventory[j].type == 5043) {
                has = 1;
                break;
            }
        }
        if (!has) {
            p->happy_fun_torch_time = 1;
            p->number_of_torch_attacks_made = 0;
        }
    }
    p->nearby_torches = 0;
    return TR_TICK_OK;
}

static void relight_torches(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.RelightTorches Player.cs:15201. */
    tr_world_t *w = &sim->ck->world;
    int32_t i;
    p->torch_god_cooldown = 3600;
    for (i = 0; i < p->number_of_torch_attacks_made && i < 200; i++) {
        int32_t x = p->unlit_torch_x[i];
        int32_t y = p->unlit_torch_y[i];
        if (t_in(sim, x, y) && tr_tile_sets_torch(t_type(sim, x, y)) && t_frame_x(sim, x, y) >= 66)
        {
            w->state[tr_tile_id(w, x, y)].frame_x = (int16_t)(w->state[tr_tile_id(w, x, y)].frame_x - 66);
            tr_tick_mark_tile_dirty(sim->ck, x, y);
        }
    }
}

int tr_player_end_torch_god_event(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.EndOngoingTorchGodEvent Player.cs:15124. */
    if (p->happy_fun_torch_time) {
        relight_torches(sim, p);
        p->happy_fun_torch_time = 0;
    }
    return TR_TICK_OK;
}

static int32_t clamp_tiles(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static int torch_attack(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.TorchAttack Player.cs:15215. */
    static const int32_t k_torch_dust[TR_PUF_TORCH_COUNT] = {
        6, 59, 60, 61, 62, 63, 64, 65, 75, 135, 158, 169, 156, 234, 66, 242,
        293, 294, 295, 296, 297, 298, 307, 310
    };
    tr_world_t *w = &sim->ck->world;
    int32_t *posx = sim->world.player_torch_attack_pos_x;
    int32_t *posy = sim->world.player_torch_attack_pos_y;
    int32_t max_attacks = sim->world.player_max_torch_attacks;
    int32_t num = 0;
    int32_t cx;
    int32_t cy;
    int32_t x0;
    int32_t x1;
    int32_t y0;
    int32_t y1;
    int32_t i;
    int32_t j;
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    if ((double)p->position.y < sim->world.world_surface * 16.0)
        return tr_player_end_torch_god_event(sim, p);
    TR_TRY(tr_player_add_buff(sim, p, 80, 2, 1));
    p->torch_fun_timer++;
    if (p->torch_fun_timer <= 20)
        return TR_TICK_OK;
    p->torch_fun_timer = 0;
    cx = tr_f32_to_i32(p->position.x + (float)(p->width / 2)) / 16;
    cy = tr_f32_to_i32(p->position.y + (float)(p->height / 2)) / 16;
    x0 = clamp_tiles(cx - 100, 10, sim->world.max_tiles_x - 10);
    x1 = clamp_tiles(cx + 100, 10, sim->world.max_tiles_x - 10);
    y0 = clamp_tiles(cy - 100, 10, sim->world.max_tiles_y - 10);
    y1 = clamp_tiles(cy + 100, 10, sim->world.max_tiles_y - 10);
    for (i = x0; i <= x1; i++) {
        for (j = y0; j <= y1; j++) {
            if (t_active(sim, i, j) && tr_tile_sets_torch(t_type(sim, i, j))
                && t_frame_x(sim, i, j) < 66) {
                posx[num] = i;
                posy[num] = j;
                num++;
                if (num >= 400)
                    break;
            }
        }
        if (num >= 400)
            break;
    }
    if (num == 0 || p->number_of_torch_attacks_made >= max_attacks) {
        relight_torches(sim, p);
        p->happy_fun_torch_time = 0;
        if (p->number_of_torch_attacks_made >= 95) {
            int32_t slot;
            TR_TRY(tr_item_new_item(sim, tr_f32_to_i32(p->position.x),
                                    tr_f32_to_i32(p->position.y), p->width, p->height, 5043,
                                    1, 0, &slot));
        }
        return TR_TICK_OK;
    }
    {
        int32_t k = tr_rng_next_max(&sim->main_rand, num, 15273u);
        int32_t tx = posx[k];
        int32_t ty = posy[k];
        if (tr_tile_sets_torch(t_type(sim, tx, ty)) && t_frame_x(sim, tx, ty) < 66) {
            float speed = 8.0f;
            int32_t dmg = 20;
            int32_t style = t_frame_y(sim, tx, ty) / 22;
            float dust;
            float vx;
            float vy;
            float len;
            float nx;
            float ny;
            int32_t slot;
            size_t id = tr_tile_id(w, tx, ty);
            if (style < 0)
                style = 0;
            if (style > TR_PUF_TORCH_COUNT - 1)
                style = TR_PUF_TORCH_COUNT - 1;
            dust = (float)k_torch_dust[style];
            w->state[id].frame_x = (int16_t)(w->state[id].frame_x + 66);
            tr_tick_mark_tile_dirty(sim->ck, tx, ty);
            if (p->number_of_torch_attacks_made >= 200)
                return fail_line(sim, "TorchAttack unlitTorchX overflow Player.cs:15283");
            p->unlit_torch_x[p->number_of_torch_attacks_made] = tx;
            p->unlit_torch_y[p->number_of_torch_attacks_made] = ty;
            p->number_of_torch_attacks_made++;
            vx = p->position.x + (float)(p->width / 2) - (float)(tx * 16 + 8);
            vy = p->position.y + (float)(p->height / 2) - (float)(ty * 16);
            len = (float)sqrt((double)(vx * vx + vy * vy));
            /* Vector2.Normalize: 1 / (float)Math.Sqrt(x*x + y*y). */
            {
                float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                nx = vx * inv;
                ny = vy * inv;
            }
            TR_TRY(tr_projectile_new(sim, (float)(tx * 16 + 8), (float)(ty * 16), nx * speed,
                                     ny * speed, 949, dmg, 1.0f, p->who_am_i, dust, len, 0.0f,
                                     &slot));
            sim->projectiles[slot].ai[0] = dust;
            sim->projectiles[slot].ai[1] = len;
            sim->projectiles[slot].net_update = 1;
            if ((num == 1 && p->number_of_torch_attacks_made >= 95)
                || p->number_of_torch_attacks_made >= max_attacks)
                p->torch_fun_timer = -180;
        }
    }
    return TR_TICK_OK;
}

static int try_recalculating_torch_luck(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.TryRecalculatingTorchLuck Player.cs:15134. One row per tick
     * from 40 above the remembered center; modded tiles do not exist. */
    float cxf = p->next_torch_luck_check_center.x;
    float cyf = p->next_torch_luck_check_center.y;
    int32_t num3;
    int32_t value;
    int32_t value2;
    int32_t num4;
    int32_t j;
    if (p->happy_fun_torch_time) {
        p->lucky_torch_counter = 0;
        return torch_attack(sim, p);
    }
    if (p->torch_god_cooldown > 0)
        p->torch_god_cooldown--;
    if ((double)cyf < sim->world.world_surface * 16.0 || p->dead)
        return torch_consume_and_calculate(sim, p);
    num3 = tr_f32_to_i32(cyf) / 16 - 40;
    value = tr_f32_to_i32(cxf) / 16 - 40;
    value2 = tr_f32_to_i32(cxf) / 16 + 40;
    if (value < 10) value = 10;
    if (value > sim->world.max_tiles_x - 10) value = sim->world.max_tiles_x - 10;
    if (value2 < 10) value2 = 10;
    if (value2 > sim->world.max_tiles_x - 10) value2 = sim->world.max_tiles_x - 10;
    num4 = num3 + p->lucky_torch_counter;
    if (!(num4 < 10 || num4 > sim->world.max_tiles_y - 10)) {
        for (j = value; j <= value2; j++) {
            int32_t fx;
            int32_t fy;
            int32_t num5;
            if (!t_in(sim, j, num4))
                return TR_TICK_OK;
            if (!t_active(sim, j, num4) || t_type(sim, j, num4) != 4)
                continue;
            fx = t_frame_x(sim, j, num4);
            fy = t_frame_y(sim, j, num4);
            if (fx < 0 || fy < 0)
                continue;
            if (fx < 66)
                p->nearby_torches++;
            num5 = fy / 22;
            if (num5 < TR_PUF_TORCH_COUNT) {
                p->nearby_torch[num5] = 1;
                if (num5 == 17) {
                    const tr_world_t *w = wld(sim);
                    const tr_liquid_t *lq = &w->liquid[tr_tile_id(w, j, num4)];
                    if (lq->amount == 0 || (lq->flags & 0x3f) != 0)
                        p->dry_coral_torch = 1;
                }
            }
        }
        if (num4 >= tr_f32_to_i32(cyf) / 16 + 40)
            return torch_consume_and_calculate(sim, p);
    }
    p->lucky_torch_counter++;
    return TR_TICK_OK;
}

static int update_luck(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    float torch_before;
    float lady;
    float coin;
    int rc;

    /* UpdateLuckFactors Player.cs:23757. UpdateLadyBugLuckTime 16027. */
    if (p->lady_bug_luck_time_left > 0) {
        p->lady_bug_luck_time_left -= sim->world.desired_world_events_update_rate;
        if (p->lady_bug_luck_time_left < 0)
            p->lady_bug_luck_time_left = 0;
    } else if (p->lady_bug_luck_time_left < 0) {
        p->lady_bug_luck_time_left += sim->world.desired_world_events_update_rate;
        if (p->lady_bug_luck_time_left > 0)
            p->lady_bug_luck_time_left = 0;
    }
    /* UpdateCoinLuck Player.cs:15446. */
    if (!(p->coin_luck <= 0.0f)) {
        p->coin_luck *= 0.9999f;
        if ((double)p->coin_luck < 0.25)
            p->coin_luck = 0.0f;
    }
    if (p->who_am_i == sim->world.my_player) {
        torch_before = p->torch_luck;
        rc = try_recalculating_torch_luck(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->torch_luck != torch_before)
            p->luck_needs_sync = 1;
    }
    /* RecalculateLuck Player.cs:23769. */
    lady = 0.0f;
    if (p->lady_bug_luck_time_left > 0)
        lady = (float)p->lady_bug_luck_time_left / (float)sim->world.npc_lady_bug_good_luck_time;
    else if (p->lady_bug_luck_time_left < 0)
        lady = (0.0f - (float)p->lady_bug_luck_time_left)
            / (float)sim->world.npc_lady_bug_bad_luck_time;
    p->luck = lady * 0.2f + p->torch_luck * 0.2f;
    p->luck += (float)(int32_t)p->luck_potion * 0.1f;
    if (p->used_galaxy_pearl)
        p->luck += 0.03f;
    /* LanternNight.LanternsUp Player.cs:23779 (LanternNight.cs:14). */
    if (sim->world.lantern_night_genuine_lanterns || sim->world.lantern_night_manual_lanterns)
        p->luck += 0.3f;
    if (p->has_garden_gnome_nearby)
        p->luck += 0.2f;
    p->luck += p->equipment_based_luck_bonus;
    coin = 0.0f;
    /* CalculateCoinLuck, inlined. Player.cs 15455-15487. */
    if (p->coin_luck != 0.0f) {
        if (p->coin_luck > 249000.0f)
            coin = 0.2f;
        else if (p->coin_luck > 24900.0f)
            coin = 0.175f;
        else if (p->coin_luck > 2490.0f)
            coin = 0.15f;
        else if (p->coin_luck > 249.0f)
            coin = 0.125f;
        else if ((double)p->coin_luck > 24.9)
            coin = 0.1f;
        else if ((double)p->coin_luck > 2.49)
            coin = 0.075f;
        else if ((double)p->coin_luck > 0.249)
            coin = 0.05f;
        else
            coin = 0.025f;
    }
    p->luck += coin;
    if (p->luck_needs_sync && p->who_am_i == sim->world.my_player)
        p->luck_needs_sync = 0;
    return TR_TICK_OK;
}

static void eye_helper_update(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* PlayerEyeHelper.Update PlayerEyeHelper.cs. SetStateByPlayerInfo then
     * the frame (auto-property, unbound), then _timeInState++. */
    tr_tick_player_eye_helper_t *e = &p->eye_helper;
    int32_t want = -1;
    int reset = 0;
    if (p->blackout || p->blind) {
        want = 5;
    } else if (e->state == 3 && e->time_in_state < 20) {
        want = -1;
    } else if (p->sleeping.is_sleeping) {
        want = 2;
        reset = p->item_animation > 0;
    } else if ((float)p->stat_life <= (float)p->stat_life_max2 * 0.25f) {
        want = 4;
    } else if (p->tipsy) {
        want = 6;
    } else if (p->poisoned || p->venom || p->starving) {
        want = 7;
    } else {
        int flag = zone_sandstorm(p) || (zone_snow(p) && sim->world.cloud_alpha > 0.0f);
        if (p->behind_back_wall)
            flag = 0;
        want = flag ? 1 : 0;
    }
    if (want >= 0 && (e->state != want || reset)) {
        e->state = want;
        e->time_in_state = 0;
    }
    if (e->state == 2)
        e->time_in_state = p->sleeping.time_sleeping;
    e->time_in_state++;
}

static int slime_mount(const tr_tick_player_t *p)
{
    /* Mount.IsConsideredASlimeMount Mount.cs:338. */
    return p->mount.active && (p->mount.type == 3 || p->mount.type == 50);
}


static int movement_cache_copy_from(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    puf_vals_t *vpool = puf_vals(sim);
    /* PlayerMovementAccsCache.CopyFrom PlayerMovementAccsCache.cs:24. */
    tr_tick_player_movement_accs_cache_t *c = &p->movement_abilities_cache;
    tr_ck_value_t *cache;
    tr_ck_value_t *arr;
    int32_t k;
    if (c->ready_to_paste)
        return TR_TICK_OK;
    c->ready_to_paste = 1;
    c->mount_prevented_flight = 1;
    c->mount_prevented_extra_jumps = tr_mount_block_extra_jumps(p) ? 1 : 0;
    c->rocket_time = p->rocket_time;
    c->rocket_delay = p->rocket_delay;
    c->rocket_delay2 = p->rocket_delay2;
    c->wing_time = p->wing_time;
    cache = ck_field(ck_player(sim, p->who_am_i), "movementAbilitiesCache");
    arr = ck_field(cache, "canJumpAgain");
    if (!arr)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "movementAbilitiesCache.canJumpAgain missing");
    if (arr->kind == TR_CK_KIND_NULL) {
        /* canJumpAgain ??= new bool[ExtraJumpCount]. Borrow the bool[]
         * type name from hideVisibleAccessory. */
        tr_ck_value_t *tmpl = ck_field(ck_player(sim, p->who_am_i), "hideVisibleAccessory");
        if (!tmpl || tmpl->kind != TR_CK_KIND_ARRAY)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "bool[] template missing");
        if (!vpool)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "player value pool");
        memset(vpool->cja_items, 0, sizeof(vpool->cja_items));
        vpool->cja_len[0] = 10;
        for (k = 0; k < 10; k++)
            vpool->cja_items[k].kind = TR_CK_KIND_BOOL;
        memset(arr, 0, sizeof(*arr));
        arr->kind = TR_CK_KIND_ARRAY;
        arr->n = 10;
        arr->u.seq.type_name = tmpl->u.seq.type_name;
        arr->u.seq.type_len = tmpl->u.seq.type_len;
        arr->u.seq.rank = 1;
        arr->u.seq.lengths = vpool->cja_len;
        arr->u.seq.items = vpool->cja_items;
    }
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n != 10)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "canJumpAgain shape");
    for (k = 0; k < 10; k++) {
        const tr_tick_extra_jump_state_t *st = &p->extra_jumps[k];
        arr->u.seq.items[k].b = (st->enabled && !st->disabled && st->available) ? 1 : 0;
    }
    return TR_TICK_OK;
}

static int movement_cache_paste_into(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* PlayerMovementAccsCache.PasteInto PlayerMovementAccsCache.cs:48. */
    tr_tick_player_movement_accs_cache_t *c = &p->movement_abilities_cache;
    tr_ck_value_t *arr;
    int32_t k;
    if (!c->ready_to_paste)
        return TR_TICK_OK;
    c->ready_to_paste = 0;
    if (c->mount_prevented_flight) {
        p->rocket_time = c->rocket_time;
        p->rocket_delay = c->rocket_delay;
        p->rocket_delay2 = c->rocket_delay2;
        p->wing_time = c->wing_time;
    }
    if (c->mount_prevented_extra_jumps) {
        arr = ck_field(ck_field(ck_player(sim, p->who_am_i), "movementAbilitiesCache"),
                       "canJumpAgain");
        if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n != 10)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "canJumpAgain shape");
        for (k = 0; k < 10; k++)
            p->extra_jumps[k].available = arr->u.seq.items[k].b ? 1 : 0;
    }
    return TR_TICK_OK;
}

static int refresh_or_consume_jumps(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t k;
    /* Player.cs:21721-21765. */
    if (p->mount.active && tr_mount_block_extra_jumps(p)) {
        /* ExtraJumpLoader.ConsumeAllJumps: Available = false. */
        for (k = 0; k < 10; k++)
            p->extra_jumps[k].available = 0;
        return TR_TICK_OK;
    }
    if (p->velocity.y == 0.0f || p->sliding) {
        /* RefreshDoubleJumps Player.cs:18996 -> ExtraJumpLoader.RefreshJumps. */
        for (k = 0; k < 10; k++) {
            tr_tick_extra_jump_state_t *st = &p->extra_jumps[k];
            /* No vanilla jump overrides OnRefreshed (VanillaExtraJumps.cs);
             * PlayerLoader.OnExtraJumpRefreshed has no ModPlayers. */
            if (st->enabled && !st->disabled)
                st->available = 1;
        }
        return TR_TICK_OK;
    }
    /* ExtraJumpLoader.ConsumeAndStopUnavailableJumps ExtraJumpLoader.cs:189. */
    for (k = 0; k < 10; k++) {
        tr_tick_extra_jump_state_t *st = &p->extra_jumps[k];
        if (st->enabled && !st->disabled)
            continue;
        /* CommitEnabledState (ExtraJumpState.cs 81-90); a jump that was
         * active ends: StopJump (ExtraJumpLoader.cs 226-231, no vanilla
         * OnEnded) and player.jump = 0 (ExtraJumpLoader.cs 196-197). */
        if (st->active)
            p->jump = 0;
        st->active = 0;
        st->available = 0;
    }
    return TR_TICK_OK;
}

static int any_extra_jump_usable(const tr_tick_player_t *p)
{
    int32_t k;
    for (k = 0; k < 10; k++) {
        const tr_tick_extra_jump_state_t *st = &p->extra_jumps[k];
        if (st->enabled && !st->disabled && st->available)
            return 1;
    }
    return 0;
}

static int cancel_all_jump_visual_effects(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* CancelAllJumpVisualEffects Player.cs:30264 -> StopActiveJump
     * ExtraJumpLoader.cs:169: StopJump on each active jump; vanilla OnEnded
     * hooks are empty, ExtraJumpState.Stop clears _active. */
    int32_t k;
    (void)sim;
    for (k = 0; k < 10; k++)
        p->extra_jumps[k].active = 0;
    return TR_TICK_OK;
}

static int spawn_fast_run_particles(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.SpawnFastRunParticles Player.cs 17051-17138 (critters lane).
     * Sound is presentation; runSoundDelay is state (IntendedCooldown 9, or
     * 6 with legs 140, Player.cs 29693/29709). Only the default dust arm. */
    int32_t num = 0;
    int32_t ds = 6000;
    int rc;
    if (p->grav_dir == -1.0f)
        num -= p->height;
    if (p->run_sound_delay == 0 && p->velocity.y == 0.0f)
        p->run_sound_delay = p->legs == 140 ? 6 : 9;
    {
        float bx = p->position.x - 4.0f;
        float by = p->position.y + (float)p->height + (float)num;
        float svx = (0.0f - p->velocity.x) * 0.5f;
        float svy = p->velocity.y * 0.5f;
        float dvx;
        float dvy;
        if (p->wings == 3) {
            /* Player.cs:17065-17072. */
            TR_TRY(tr_npc_dust_new(sim, bx, by, p->width + 8, 4, 186, svx, svy, 50, 0, 0, 0, 0,
                                   1.5f, &ds));
            TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.025f, 0.025f));
            TR_TRY(tr_npc_dust_new(sim, bx, by, p->width + 8, 4, 186, svx, svy, 50, 0, 0, 0, 0,
                                   1.5f, &ds));
            return tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
        }
        if (p->sail_dash) {
            /* Player.cs:17073-17085; the normalized vector is unused. */
            int32_t i;
            for (i = 0; i < 4; i++) {
                TR_TRY(tr_npc_dust_new(sim, p->position.x - 4.0f, p->position.y, p->width + 8,
                                       p->height, 253, svx, svy, 100, 0, 0, 0, 0, 1.5f, &ds));
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f));
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", tr_npc_dust_get_scale(sim, ds)
                    + (float)tr_rng_next_range(&sim->main_rand, -5, 3, 17080u) * 0.1f));
                (void)tr_rng_next_range(&sim->main_rand, -100, 101, 17081u);
                (void)tr_rng_next_range(&sim->main_rand, -100, 101, 17081u);
                (void)tr_rng_next_max(&sim->main_rand, 81, 17083u);
            }
            return TR_TICK_OK;
        }
        if (p->desert_dash) {
            /* Player.cs:17086-17091. */
            TR_TRY(tr_npc_dust_new(sim, bx, by, p->width + 8, 4, 32, svx, svy, 0, 0, 0, 0, 0,
                                   1.0f, &ds));
            TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f));
            return tr_npc_dust_add_velocity(sim, ds, 0.0f, 0.0f - p->grav_dir * 2.0f);
        }
        if (p->cold_dash) {
            /* Player.cs:17092-17103. */
            int32_t j;
            for (j = 0; j < 2; j++) {
                float x = j != 0 ? p->position.x + (float)(p->width / 2) : p->position.x;
                TR_TRY(tr_npc_dust_new(sim, x, p->position.y + (float)p->height + p->gfx_off_y,
                                       p->width / 2, 6, 76, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.35f,
                                       &ds));
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", tr_npc_dust_get_scale(sim, ds)
                    * (1.0f + (float)tr_rng_next_range(&sim->main_rand, 20, 40, 17095u) * 0.01f)));
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
                TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.001f, 0.001f));
                TR_TRY(tr_npc_dust_add_velocity(sim, ds, 0.0f, -0.003f));
            }
            return TR_TICK_OK;
        }
        if (p->fairy_boots) {
            /* Player.cs:17104-17126. */
            static const int32_t k_types[6] = { 61, 61, 61, 242, 64, 63 };
            int32_t type = k_types[tr_rng_next_max(&sim->main_rand, 6, 17105u)];
            int32_t k;
            for (k = 1; k < 3; k++) {
                float scale = k == 2 ? 1.0f : 1.5f;
                TR_TRY(tr_npc_dust_new(sim, bx, by, p->width + 8, 4, type, svx, svy, 0, 0, 0, 0,
                                       0, scale, &ds));
                TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f));
                if (k == 2) {
                    TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy));
                    TR_TRY(tr_npc_dust_add_position(sim, ds, dvx, dvy));
                }
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1));
            }
            return TR_TICK_OK;
        }
        if (p->hellfire_treads) {
            /* Player.cs:17127-17134. */
            float r;
            TR_TRY(tr_npc_dust_new(sim, bx, by, p->width + 8, 4, 6, svx, svy, 50, 0, 0, 0, 0,
                                   2.0f, &ds));
            TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy));
            r = (float)tr_rng_next_double(&sim->main_rand, 17130u);
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", dvx * 0.2f, -1.5f - r * 0.5f));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f));
            return tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        }
    }
    rc = tr_npc_dust_new(sim, p->position.x - 4.0f, p->position.y + (float)p->height + (float)num,
                         p->width + 8, 4, 16, (0.0f - p->velocity.x) * 0.5f,
                         p->velocity.y * 0.5f, 50, 0, 0, 0, 0, 1.5f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
    return rc;
}

static int cart_run_sparks(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* HorizontalMovement cart wheel sparks Player.cs 16762-16784; sound
     * skipped. */
    float r = p->full_rotation;
    float ax = fabsf(p->velocity.x);
    int rc = TR_TICK_OK;
    if ((double)ax > (double)p->max_run_speed * 0.66) {
        if (tr_rng_next_max(&sim->main_rand, 2, 16765u) == 0)
            rc = tr_minecart_wheel_sparks(sim, p, r, p->position.x + p->velocity.x * 0.66f,
                                          p->position.y + p->velocity.y * 0.66f, p->width, p->height, 1);
        if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 16768u) == 0)
            rc = tr_minecart_wheel_sparks(sim, p, r, p->position.x + p->velocity.x * 0.33f,
                                          p->position.y + p->velocity.y * 0.33f, p->width, p->height, 1);
        if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 16771u) == 0)
            rc = tr_minecart_wheel_sparks(sim, p, r, p->position.x, p->position.y, p->width,
                                          p->height, 1);
    } else if ((double)ax > (double)p->max_run_speed * 0.33) {
        if (tr_rng_next_max(&sim->main_rand, 3, 16775u) != 0)
            rc = tr_minecart_wheel_sparks(sim, p, r, p->position.x + p->velocity.x * 0.5f,
                                          p->position.y + p->velocity.y * 0.5f, p->width, p->height, 1);
        if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 16778u) != 0)
            rc = tr_minecart_wheel_sparks(sim, p, r, p->position.x, p->position.y, p->width,
                                          p->height, 1);
    } else {
        rc = tr_minecart_wheel_sparks(sim, p, r, p->position.x, p->position.y, p->width,
                                      p->height, 1);
    }
    return rc;
}

static void collide_give_immune(tr_tick_player_t *p, int32_t time)
{
    /* Player.GiveImmuneTimeForCollisionAttack Player.cs:17344. */
    if (p->time_since_last_immune_get <= 20)
        p->immune_strikes++;
    else
        p->immune_strikes = 1;
    p->time_since_last_immune_get = 0;
    if (p->immune_strikes < 3 && (!p->immune || p->immune_time <= time)) {
        p->immune = 1;
        p->immune_no_blink = 1;
        p->immune_time = time;
    }
}

static int collide_with_npcs(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t rx, int32_t ry,
                             int32_t rw, int32_t rh, float damage, float knockback,
                             int32_t npc_immune, int32_t player_immune, int32_t dc)
{
    /* Player.CollideWithNPCs Player.cs:17214-17242: the first NPC hit, then
     * break. dc 1 stands for a null damageType. */
    tr_collision_query_t cq;
    int32_t slot = p->who_am_i;
    int32_t cap = sim->npc_count < TR_TICK_SIM_NPC_CAP ? sim->npc_count : TR_TICK_SIM_NPC_CAP;
    int32_t n;

    if (slot < 0 || slot >= 256)
        return fail_line(sim, "CollideWithNPCs whoAmI Player.cs:17219");
    tr_collision_query_init(&cq, sim->ck ? &sim->ck->world : NULL);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    for (n = 0; n < cap && n < 200; n++) {
        tr_tick_npc_t *npc = &sim->npcs[n];
        int32_t nx;
        int32_t ny;
        int32_t dir;

        if (!npc->active || npc->dont_take_damage || npc->friendly || npc->immune[slot] != 0)
            continue;
        /* CanNPCBeHitByPlayerOrPlayerProjectile Player.cs:17359. */
        if (p->dont_hurt_critters && tr_npc_sets_counts_as_critter(npc->type))
            continue;
        nx = tr_f32_to_i32(npc->position.x);
        ny = tr_f32_to_i32(npc->position.y);
        if (!(rx < nx + npc->width && nx < rx + rw && ry < ny + npc->height && ny < ry + rh))
            continue;
        if (!npc->no_tile_collide
            && !tr_collision_can_hit(&cq, p->position.x, p->position.y, p->width, p->height,
                                     npc->position.x, npc->position.y, npc->width,
                                     npc->height))
            continue;
        dir = p->direction;
        if (p->velocity.x < 0.0f)
            dir = -1;
        if (p->velocity.x > 0.0f)
            dir = 1;
        if (p->who_am_i == sim->world.my_player) {
            int rc = tr_player_apply_damage_to_npc_dc(sim, p, n, (int32_t)damage, knockback, dir,
                                                      0, dc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->immune[slot] = npc_immune;
        collide_give_immune(p, player_immune);
        break;
    }
    return TR_TICK_OK;
}

static int mow_the_lawn(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.MowTheLawn Player.cs:17145. */
    float vx;
    float vy;
    float num;
    float ax;
    float ay;
    float bx;
    float by;
    float dvx;
    float dvy;
    int32_t slot;
    int32_t rx;
    int32_t ry;
    int32_t rw = 8;
    int32_t rh = 20;
    if (p->misc_counter % 2 != 0 || p->velocity.y != 0.0f || p->grappling[0] != -1
        || p->item_animation < 1)
        return TR_TICK_OK;
    vx = p->position.x + (float)(p->width / 2) + (float)(p->direction * 38);
    vy = p->position.y + (float)(p->height / 2) + (float)(p->height / 2 + 4) * p->grav_dir;
    num = 1.0f - (float)p->item_animation / (float)p->item_animation_max;
    num *= 2.0f;
    num = !(num < 1.0f) ? num - 1.0f : 1.0f - num;
    ax = vx + (float)(p->direction * -16);
    ay = vy + p->grav_dir * -4.0f;
    bx = vx + (float)(p->direction * -6);
    by = vy + p->grav_dir * -4.0f;
    /* Dust.NewDustDirect(Vector2.Lerp(value, value2, num), 0, 0, 31, 0,
     * -gravDir * 0.25, 127). */
    TR_TRY(tr_npc_dust_new(sim, ax + (bx - ax) * num, ay + (by - ay) * num, 0, 0, 31, 0.0f,
                           (0.0f - p->grav_dir) * 0.25f, 127, 0, 0, 0, 0, 1.0f, &slot));
    TR_TRY(tr_npc_dust_set_f32(sim, slot, "scale", 0.9f));
    TR_TRY(tr_npc_dust_add_position(sim, slot, -4.0f, -4.0f));
    TR_TRY(tr_npc_dust_get_vec2(sim, slot, "velocity", &dvx, &dvy));
    if (dvy > 0.0f)
        dvy *= -1.0f;
    TR_TRY(tr_npc_dust_set_vec2(sim, slot, "velocity", dvx * 0.25f, dvy * 0.25f));
    /* Utils.CenteredRectangle(vector, (8, 20)). */
    rx = tr_f32_to_i32(vx - 4.0f);
    ry = tr_f32_to_i32(vy - 10.0f);
    if (p->velocity.x * (float)p->direction > 0.0f || p->velocity.y * p->grav_dir > 0.0f) {
        /* CollideWithNPCs(myRect, 8, 2, 12, 6) Player.cs:17164-17172. */
        TR_TRY(collide_with_npcs(sim, p, rx, ry + 2, rw, rh - 4, 8.0f, 2.0f, 12, 6, 1));
    }
    rx -= p->direction * 10;
    if (p->who_am_i == sim->world.my_player) {
        int32_t tx = tr_f32_to_i32(vx / 16.0f);
        int32_t ty = tr_f32_to_i32(vy / 16.0f);
        TR_TRY(tr_player_item_cut_tiles(sim, p, held_item(p), rx, ry, rw, rh));
        TR_TRY(tr_player_mow_grass_tile(sim, tx, ty));
        if (!tr_player_worldgen_solid_tile(sim, tx, ty)) {
            float wy = vy + 16.0f * p->grav_dir;
            TR_TRY(tr_player_mow_grass_tile(sim, tx, tr_f32_to_i32(wy / 16.0f)));
        }
    }
    return TR_TICK_OK;
}

static int horizontal_movement(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.HorizontalMovement Player.cs:16687. Mounts fail closed by the
     * caller. */
    const tr_tick_item_t *it = held_item(p);
    int flag2;
    float num;
    float num2 = 0.0f;
    int flag3 = 0;
    int turn_ok;
    int cart;

    if (p->chilled)
        p->acc_run_speed = p->max_run_speed;
    if (p->mount.active) {
        int32_t mt = p->mount.type;
        (void)mt;
    }
    cart = p->mount.active && tr_mount_is_cart(p->mount.type);
    flag2 = p->control_left || p->control_right;
    num = (p->acc_run_speed + p->max_run_speed) / 2.0f;
    if (flag2 && p->mount.active && p->mount.type == 43 && p->velocity.y == 0.0f
        && !p->control_jump) {
        /* Pogo stick hop. Player.cs 16697-16707; sound skipped. */
        float num3 = sim->world.player_jump_speed * p->grav_dir * 0.5f;
        if (num3 < 2.0f)
            num3 = 2.0f;
        num3 += 0.01f;
        p->velocity.y = 0.0f - num3;
        p->jump = sim->world.player_jump_height;
        p->full_rotation = 0.0f;
        return TR_TICK_OK;
    }
    /* Mount.AllowDirectionChange (Scutlix ability cooldown). Player.cs 16692. */
    turn_ok = (p->item_animation == 0 || it->use_turn) && tr_mount_allow_direction_change(p);
    /* Player.cs:16710-16727. isLockedToATile: sitting or sleeping. */
    if (p->wind_pushed && !(p->sitting.is_sitting || p->sleeping.is_sleeping)
        && !(p->mount.active && p->velocity.y == 0.0f && flag2)) {
        float w = sim->world.wind_speed_current;
        float sgn = w > 0.0f ? 1.0f : (w < 0.0f ? -1.0f : 0.0f);
        int32_t sd;
        int32_t sn;
        num2 = sgn * 0.06f;
        if (fabsf(w) > 0.5f)
            num2 *= 1.37f;
        if (p->velocity.y != 0.0f)
            num2 *= 1.5f;
        if (flag2) {
            float num4 = 0.072f;
            num2 *= 0.8f;
            if (num2 < 0.0f - num4)
                num2 = 0.0f - num4;
            else if (num2 > num4)
                num2 = num4;
        }
        flag3 = 1;
        sd = p->direction > 0 ? 1 : (p->direction < 0 ? -1 : 0);
        sn = num2 > 0.0f ? 1 : (num2 < 0.0f ? -1 : 0);
        if (sd != sn)
            num -= fabsf(num2) * 40.0f;
    }
    if (p->track_boost != 0.0f) {
        p->velocity.x += p->track_boost;
        p->track_boost = 0.0f;
        if (p->velocity.x < 0.0f) {
            if (p->velocity.x < 0.0f - p->max_run_speed)
                p->velocity.x = 0.0f - p->max_run_speed;
        } else if (p->velocity.x > p->max_run_speed) {
            p->velocity.x = p->max_run_speed;
        }
    }
    if (p->control_left && p->velocity.x > 0.0f - p->max_run_speed) {
        if (!cart || p->velocity.y == 0.0f) {
            if (p->velocity.x > p->run_slowdown)
                p->velocity.x -= p->run_slowdown;
            p->velocity.x -= p->run_acceleration;
        }
        if (p->on_wrong_ground) {
            if (p->velocity.x < 0.0f - p->run_slowdown)
                p->velocity.x += p->run_slowdown;
            else
                p->velocity.x = 0.0f;
        }
        if (cart && !p->on_wrong_ground) {
            if (p->velocity.x < 0.0f && turn_ok) {
                p->direction = -1;
            } else if (p->item_animation <= 0 && p->velocity.y == 0.0f) {
                int crc = cart_run_sparks(sim, p);
                if (crc != TR_TICK_OK)
                    return crc;
            }
        } else if (!sand_storm(p) && turn_ok) {
            p->direction = -1;
        }
    } else if (p->control_right && p->velocity.x < p->max_run_speed) {
        /* Player.HorizontalMovement Player.cs 16790-16838 (controlRight arm;
         * the controlLeft arm is the branch above). */
        if (!cart || p->velocity.y == 0.0f) {
            if (p->velocity.x < 0.0f - p->run_slowdown)
                p->velocity.x += p->run_slowdown;
            p->velocity.x += p->run_acceleration;
        }
        if (p->on_wrong_ground) {
            if (p->velocity.x > p->run_slowdown)
                p->velocity.x -= p->run_slowdown;
            else
                p->velocity.x = 0.0f;
        }
        if (cart && !p->on_wrong_ground) {
            if (p->velocity.x > 0.0f && turn_ok) {
                p->direction = 1;
            } else if (p->item_animation <= 0 && p->velocity.y == 0.0f) {
                int crc = cart_run_sparks(sim, p);
                if (crc != TR_TICK_OK)
                    return crc;
            }
        } else if (!sand_storm(p) && turn_ok) {
            p->direction = 1;
        }
    } else if (p->control_left && p->velocity.x > 0.0f - p->acc_run_speed
               && p->dash_delay >= 0) {
        /* Player.HorizontalMovement Player.cs 16839-16866 (controlLeft arm). */
        if (cart) {
            if (p->velocity.x < 0.0f)
                p->direction = -1;
        } else if (turn_ok) {
            p->direction = -1;
        }
        if (p->velocity.y == 0.0f || p->wings_logic > 0 || tr_mount_can_fly(p)) {
            if (p->velocity.x > p->run_slowdown)
                p->velocity.x -= p->run_slowdown;
            p->velocity.x -= p->run_acceleration * 0.2f;
            if (p->wings_logic > 0)
                p->velocity.x -= p->run_acceleration * 0.2f;
        }
        if (p->on_wrong_ground) {
            if (p->velocity.x < p->run_slowdown)
                p->velocity.x += p->run_slowdown;
            else
                p->velocity.x = 0.0f;
        }
        if (p->velocity.x < 0.0f - num && p->velocity.y == 0.0f && !p->mount.active)
        {
            int frc = spawn_fast_run_particles(sim, p);
            if (frc != TR_TICK_OK)
                return frc;
        }
    } else if (p->control_right && p->velocity.x < p->acc_run_speed
               && p->dash_delay >= 0) {
        if (cart) {
            /* Player.cs 16868-16871: -1 as in the C#. */
            if (p->velocity.x > 0.0f)
                p->direction = -1;
        } else if (turn_ok) {
            p->direction = 1;
        }
        if (p->velocity.y == 0.0f || p->wings_logic > 0 || tr_mount_can_fly(p)) {
            if (p->velocity.x < 0.0f - p->run_slowdown)
                p->velocity.x += p->run_slowdown;
            p->velocity.x += p->run_acceleration * 0.2f;
            if (p->wings_logic > 0)
                p->velocity.x += p->run_acceleration * 0.2f;
        }
        if (p->on_wrong_ground) {
            if (p->velocity.x > p->run_slowdown)
                p->velocity.x -= p->run_slowdown;
            else
                p->velocity.x = 0.0f;
        }
        if (p->velocity.x > num && p->velocity.y == 0.0f && !p->mount.active)
        {
            int frc = spawn_fast_run_particles(sim, p);
            if (frc != TR_TICK_OK)
                return frc;
        }
    } else if (cart && fabsf(p->velocity.x) >= 1.0f) {
        /* Player.cs 16895-16915. */
        if (p->on_wrong_ground) {
            if (p->velocity.x > 0.0f) {
                if (p->velocity.x > p->run_slowdown)
                    p->velocity.x -= p->run_slowdown;
                else
                    p->velocity.x = 0.0f;
            } else if (p->velocity.x < 0.0f) {
                if (p->velocity.x < 0.0f - p->run_slowdown)
                    p->velocity.x += p->run_slowdown;
                else
                    p->velocity.x = 0.0f;
            }
        }
        if (p->velocity.x > p->max_run_speed)
            p->velocity.x = p->max_run_speed;
        if (p->velocity.x < 0.0f - p->max_run_speed)
            p->velocity.x = 0.0f - p->max_run_speed;
    } else if (p->velocity.y == 0.0f) {
        if (p->velocity.x > p->run_slowdown)
            p->velocity.x -= p->run_slowdown;
        else if (p->velocity.x < 0.0f - p->run_slowdown)
            p->velocity.x += p->run_slowdown;
        else
            p->velocity.x = 0.0f;
    } else if (!(p->portal_physics_time > 0 && !p->mount.active)) {
        /* !PortalPhysicsEnabled, Player.cs 16925 and 2825-2831. */
        if ((double)p->velocity.x > (double)p->run_slowdown * 0.5)
            p->velocity.x -= p->run_slowdown * 0.5f;
        else if ((double)p->velocity.x < (double)(0.0f - p->run_slowdown) * 0.5)
            p->velocity.x += p->run_slowdown * 0.5f;
        else
            p->velocity.x = 0.0f;
    }
    if (flag3) {
        if (num2 < 0.0f && p->velocity.x > num2) {
            p->velocity.x += num2;
            if (p->velocity.x < num2)
                p->velocity.x = num2;
        }
        if (num2 > 0.0f && p->velocity.x < num2) {
            p->velocity.x += num2;
            if (p->velocity.x > num2)
                p->velocity.x = num2;
        }
    }
    if (p->mount.active) {
        /* Mount dash ramming. Player.cs 16948-17024. */
        int32_t mt = p->mount.type;
        int ok = 1;
        float rs = tr_mount_run_speed(p, &ok);
        float ds = tr_mount_dash_speed(p);
        float ax = fabsf(p->velocity.x);
        int f4 = mt == 40 || mt == 41 || mt == 42;
        if (!ok)
            return fail_line(sim, "mount RunSpeed super cart Mount.cs:307");
        float dmg = 0.0f;
        float kb = 0.0f;
        int32_t pim = 6;
        /* Each arm: getRect, Offset(width - 1, 0) facing right, Width 2,
         * Inflate(6, 12), CollideWithNPCs(..., 30, pim, Summon). */
        if ((mt == 10 || mt == 47 || f4) && ax > ds - rs / 2.0f) {
            dmg = f4 ? 30.0f : 60.0f;
            kb = f4 ? 7.0f : 10.0f;
        } else if (mt == 44 && ax > ds - rs / 4.0f) {
            dmg = 100.0f;
            kb = 12.0f;
        } else if (mt == 45 && ax > ds * 0.9f) {
            dmg = 120.0f;
            kb = 12.0f;
        } else if (mt == 14 && ax > rs / 2.0f) {
            dmg = 90.0f;
            kb = 10.0f;
        } else if (mt == 17 && ax > rs / 2.0f) {
            dmg = 40.0f;
            kb = 10.0f;
            pim = 12;
        }
        if (kb != 0.0f) {
            int32_t rx = tr_f32_to_i32(p->position.x);
            int32_t ry = tr_f32_to_i32(p->position.y);
            if (p->direction == 1)
                rx += p->width - 1;
            TR_TRY(collide_with_npcs(sim, p, rx - 6, ry - 12, 2 + 12, p->height + 24,
                                     tr_player_total_damage_apply(sim, p, 6, dmg), kb, 30, pim,
                                     6));
        }
    }
    /* TryUsingDiggerCart needs a mount. MowTheLawn is item 4049. */
    if (it->type == 4049 && p->who_am_i == sim->world.my_player)
        return mow_the_lawn(sim, p);
    return TR_TICK_OK;
}

static int wallslide_movement(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.WallslideMovement Player.cs:18155. */
    p->sliding = 0;
    if (p->slide_dir == 0 || p->spiked_boots <= 0 || p->mount.active
        || ((!p->control_left || p->slide_dir != -1)
            && (!p->control_right || p->slide_dir != 1)))
        return TR_TICK_OK;
    {
        int flag = 0;
        float num = p->position.x;
        float num2;
        int32_t slot = 6000;
        int rc;
        int dust = 0;

        if (p->slide_dir == 1)
            num += (float)p->width;
        num += (float)p->slide_dir;
        num2 = p->position.y + (float)p->height + 1.0f;
        if (p->grav_dir < 0.0f)
            num2 = p->position.y - 1.0f;
        num /= 16.0f;
        num2 /= 16.0f;
        if (tr_player_worldgen_solid_tile(sim, (int32_t)num, (int32_t)num2)
            && tr_player_worldgen_solid_tile(sim, (int32_t)num, (int32_t)num2 - 1))
            flag = 1;
        if (p->spiked_boots >= 2) {
            float num3;
            if (!flag
                || ((!(p->velocity.y > 0.0f) || p->grav_dir != 1.0f)
                    && (!(p->velocity.y < p->gravity) || p->grav_dir != -1.0f)))
                return TR_TICK_OK;
            num3 = p->gravity;
            if (p->slow_fall)
                num3 = !trying_to_hover_up(p) ? p->gravity / 3.0f * p->grav_dir
                                              : p->gravity / 10.0f * p->grav_dir;
            p->fall_start = (int32_t)(p->position.y / 16.0f);
            if ((p->control_down && p->grav_dir == 1.0f) || (p->control_up && p->grav_dir == -1.0f)) {
                p->velocity.y = 4.0f * p->grav_dir;
                dust = 1;
            } else {
                p->velocity.y = (0.0f - num3 + 1e-05f) * p->grav_dir;
            }
            p->sliding = 1;
        } else if ((flag && (double)p->velocity.y > 0.5 && p->grav_dir == 1.0f)
                   || ((double)p->velocity.y < -0.5 && p->grav_dir == -1.0f)) {
            p->fall_start = (int32_t)(p->position.y / 16.0f);
            p->velocity.y = p->control_down ? 4.0f * p->grav_dir : 0.5f * p->grav_dir;
            p->sliding = 1;
            dust = 1;
        }
        if (dust) {
            /* Player.cs 18187-18196 / 18216-18225. */
            rc = tr_npc_dust_new(sim,
                                 p->position.x + (float)(p->width / 2)
                                     + (float)((p->width / 2 - 4) * p->slide_dir),
                                 p->position.y + (float)(p->height / 2)
                                     + (float)(p->height / 2 - 4) * p->grav_dir,
                                 8, 8, 31, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (p->slide_dir < 0)
                TR_TRY(tr_npc_dust_add_position(sim, slot, -10.0f, 0.0f));
            if (p->grav_dir < 0.0f)
                TR_TRY(tr_npc_dust_add_position(sim, slot, 0.0f, -12.0f));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.1f, 0.1f));
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "scale", tr_npc_dust_get_scale(sim, slot) * 1.2f));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
        }
    }
    return TR_TICK_OK;
}

static int carpet_movement(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.CarpetMovement Player.cs:18230. */
    int flag = 0;
    (void)sim;
    if (p->grappling[0] == -1 && p->carpet && !any_extra_jump_usable(p) && p->jump == 0
        && p->velocity.y != 0.0f && p->rocket_time == 0 && p->wing_time == 0.0f
        && !p->mount.active) {
        if (p->control_jump && p->can_carpet) {
            p->can_carpet = 0;
            p->carpet_time = 300;
        }
        if (p->carpet_time > 0 && p->control_jump) {
            float num = p->gravity;
            p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);
            flag = 1;
            p->carpet_time--;
            if (p->grav_dir == 1.0f && p->velocity.y > 0.0f - num)
                p->velocity.y = 0.0f - (num + 1E-06f);
            else if (p->grav_dir == -1.0f && p->velocity.y < num)
                p->velocity.y = num + 1E-06f;
            p->carpet_frame_counter += 1.0f + fabsf(p->velocity.x * 0.5f);
            if (p->carpet_frame_counter > 8.0f) {
                p->carpet_frame_counter = 0.0f;
                p->carpet_frame++;
            }
            if (p->carpet_frame < 0)
                p->carpet_frame = 0;
            if (p->carpet_frame > 5)
                p->carpet_frame = 0;
        }
    }
    if (!flag)
        p->carpet_frame = -1;
    else
        p->slow_fall = 0;
    return TR_TICK_OK;
}

static int check_cracked_brick_break(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.CheckCrackedBrickBreak Player.cs:19433. */
    int flag = 0;
    int ok;
    int rc;
    if (p->shimmering)
        return TR_TICK_OK;
    if ((float)tr_rng_next_range(&sim->main_rand, 2, 12, TR_PUF_CRACKED_SITE_A)
        < fabsf(p->velocity.x))
        flag = 1;
    if ((float)tr_rng_next_range(&sim->main_rand, 2, 12, TR_PUF_CRACKED_SITE_B)
        < p->velocity.y)
        flag = 1;
    if (flag && p->velocity.y < 1.0f) {
        /* base.Bottom + UnitY, BottomLeft + UnitY, BottomRight + UnitY. */
        float by = p->position.y + (float)p->height + 1.0f;
        int32_t ty = tr_f32_to_i32(by / 16.0f);
        int32_t xs[3];
        int32_t k;
        int stop = 0;
        xs[0] = tr_f32_to_i32((p->position.x + (float)p->width * 0.5f) / 16.0f);
        xs[1] = tr_f32_to_i32(p->position.x / 16.0f);
        xs[2] = tr_f32_to_i32((p->position.x + (float)p->width) / 16.0f);
        for (k = 0; k < 3 && !stop; k++) {
            rc = wg_solid_allow_bottom_slope(sim, xs[k], ty, &ok);
            if (rc != TR_TICK_OK)
                return rc;
            if (ok && !tr_tile_sets_cracked_bricks(t_type(sim, xs[k], ty)))
                stop = 1;
        }
        if (stop)
            flag = 0;
    }
    if (!flag)
        return TR_TICK_OK;
    {
        float vx = p->position.x + p->velocity.x;
        int32_t num = tr_f32_to_i32(vx / 16.0f);
        int32_t num2 = tr_f32_to_i32((vx + (float)p->width) / 16.0f);
        int32_t num3 = tr_f32_to_i32((p->position.y + (float)p->height + 1.0f) / 16.0f);
        int32_t rx = tr_f32_to_i32(p->position.x) - 1;
        int32_t ry = tr_f32_to_i32(p->position.y) - 1;
        int32_t rw = p->width + 2;
        int32_t rh = p->height + 2;
        int32_t i;
        int32_t j;
        int hit = 0;
        for (i = num; i <= num2; i++) {
            for (j = num3; j <= num3 + 1; j++) {
                if (!t_in(sim, i, j))
                    return fail_line(sim, "CheckCrackedBrickBreak null tile Player.cs:19461");
                if (t_nactive(sim, i, j) && !wg_solid_tile(sim, i, j - 1)
                    && tr_tile_sets_cracked_bricks(t_type(sim, i, j))
                    && dust_rect_intersects(i * 16, j * 16, 16, 16, rx, ry, rw, rh)) {
                    /* Player.cs 19462-19467. */
                    hit = 1;
                    if (p->velocity.y > 1.0f)
                        p->velocity.y = 1.0f;
                }
            }
        }
        if (!hit)
            return TR_TICK_OK;
        /* Player.cs 19473-19483: break every cracked brick nearby. */
        num = tr_f32_to_i32((vx - 16.0f - 8.0f) / 16.0f);
        num2 = tr_f32_to_i32((vx + (float)p->width + 16.0f + 8.0f) / 16.0f);
        for (i = num; i <= num2; i++) {
            for (j = num3; j <= num3 + 2; j++) {
                if (!t_in(sim, i, j))
                    return fail_line(sim, "CheckCrackedBrickBreak off the map Player.cs:19476");
                if (t_nactive(sim, i, j) && !wg_solid_tile(sim, i, j - 1)
                    && tr_tile_sets_cracked_bricks(t_type(sim, i, j))) {
                    rc = tr_tick_kill_tile(sim, i, j);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    return TR_TICK_OK;
}

static int check_ice_break(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.CheckIceBreak Player.cs:19491. */
    float vx;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int32_t j;
    if (!(p->velocity.y > 7.0f))
        return TR_TICK_OK;
    vx = p->position.x + p->velocity.x;
    num = tr_f32_to_i32(vx / 16.0f);
    num2 = tr_f32_to_i32((vx + (float)p->width) / 16.0f);
    num3 = tr_f32_to_i32((p->position.y + (float)p->height + 1.0f) / 16.0f);
    for (i = num; i <= num2; i++) {
        for (j = num3; j <= num3 + 1; j++) {
            if (!t_in(sim, i, j))
                return fail_line(sim, "CheckIceBreak off the map Player.cs:19499");
            if (t_nactive(sim, i, j) && t_type(sim, i, j) == 162
                && !wg_solid_tile(sim, i, j - 1)) {
                /* Player.cs 19500-19503: thin ice breaks. */
                int rc = tr_tick_kill_tile(sim, i, j);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

static void walk_down_slope(tr_tick_sim_t *sim, tr_tick_player_t *p, float gravity)
{
    /* Collision.WalkDownSlope Collision.cs:1235 on the player. */
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t i;
    int32_t j;
    float num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t width = p->width;
    int32_t height = p->height;

    if (p->velocity.y != gravity)
        return;
    value = tr_f32_to_i32(p->position.x / 16.0f);
    value2 = tr_f32_to_i32((p->position.x + (float)width) / 16.0f);
    value3 = tr_f32_to_i32((p->position.y + (float)height + 4.0f) / 16.0f);
    if (value < 0) value = 0;
    if (value > sim->world.max_tiles_x - 1) value = sim->world.max_tiles_x - 1;
    if (value2 < 0) value2 = 0;
    if (value2 > sim->world.max_tiles_x - 1) value2 = sim->world.max_tiles_x - 1;
    if (value3 < 0) value3 = 0;
    if (value3 > sim->world.max_tiles_y - 3) value3 = sim->world.max_tiles_y - 3;
    num = (float)((value3 + 3) * 16);
    num2 = -1;
    num3 = -1;
    num4 = 1;
    if (p->velocity.x < 0.0f)
        num4 = 2;
    for (i = value; i <= value2; i++) {
        for (j = value3; j <= value3 + 1; j++) {
            int32_t type;
            int32_t num5;
            if (!t_nactive(sim, i, j))
                continue;
            type = t_type(sim, i, j);
            if (!m_solid(sim, type) && !m_solid_top(sim, type))
                continue;
            num5 = j * 16;
            if (t_half(sim, i, j))
                num5 += 8;
            if (!dust_rect_intersects(i * 16, j * 16 - 17, 16, 16,
                                      tr_f32_to_i32(p->position.x),
                                      tr_f32_to_i32(p->position.y), width, height))
                continue;
            if (!((float)num5 <= num))
                continue;
            if (num == (float)num5) {
                if (t_slope(sim, i, j) == 0)
                    continue;
                if (num2 != -1 && num3 != -1 && t_in(sim, num2, num3)
                    && t_slope(sim, num2, num3) != 0) {
                    if (t_slope(sim, i, j) == num4) {
                        num = (float)num5;
                        num2 = i;
                        num3 = j;
                    }
                } else {
                    num = (float)num5;
                    num2 = i;
                    num3 = j;
                }
            } else {
                num = (float)num5;
                num2 = i;
                num3 = j;
            }
        }
    }
    if (num2 != -1 && num3 != -1 && t_in(sim, num2, num3) && t_slope(sim, num2, num3) > 0) {
        int num8 = t_slope(sim, num2, num3);
        float vx = (float)(num2 * 16);
        float vy = (float)(num3 * 16);
        if (num8 == 2) {
            float num9 = vx + 16.0f - (p->position.x + (float)width);
            if (p->position.y + (float)height >= vy + num9 && p->velocity.x < 0.0f)
                p->velocity.y += fabsf(p->velocity.x);
        } else if (num8 == 1) {
            float num9 = p->position.x - vx;
            if (p->position.y + (float)height >= vy + num9 && p->velocity.x > 0.0f)
                p->velocity.y += fabsf(p->velocity.x);
        }
    }
}

static void slope_down_movement(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.SlopeDownMovement Player.cs:19511. Mount 48 fails closed
     * upstream. WalkDownSlope returns position and velocity unchanged
     * unless it adds to velocity.Y. */
    float y;
    p->sloping = 0;
    y = p->velocity.y;
    walk_down_slope(sim, p, p->gravity * p->grav_dir);
    if (p->velocity.y != y)
        p->sloping = 1;
}

static int step_down(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_vec2_t vel)
{
    /* Collision.StepDown Collision.cs:2536. */
    float vxp = p->position.x + vel.x;
    float vyp;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    float num5;
    float num6;
    float num10;
    int32_t i;
    int32_t j;
    int water_walk = p->water_walk || p->water_walk2;

    vyp = (float)floor((double)((p->position.y + (float)p->height) / 16.0f)) * 16.0f
        - (float)p->height;
    num = tr_f32_to_i32(vxp / 16.0f);
    num2 = tr_f32_to_i32((vxp + (float)p->width) / 16.0f);
    num3 = tr_f32_to_i32((vyp + (float)p->height + 4.0f) / 16.0f);
    num4 = p->height / 16 + ((p->height % 16 != 0) ? 1 : 0);
    num5 = (float)((num3 + num4) * 16);
    num6 = sim->world.bottom_world / 16.0f - 42.0f;
    for (i = num; i <= num2; i++) {
        for (j = num3; j <= num3 + 1; j++) {
            if (!tr_worldgen_in_world(i, j, 1, sim->world.max_tiles_x, sim->world.max_tiles_y))
                continue;
            if (water_walk && t_liquid(sim, i, j) > 0 && t_liquid(sim, i, j - 1) == 0) {
                /* Collision.cs:2560-2565: Rectangle.Intersects on ints. */
                int32_t num7 = t_liquid(sim, i, j) / 32 * 2 + 2;
                int32_t num8 = j * 16 + 16 - num7;
                int32_t rx = i * 16, ry = j * 16 - 17;
                int32_t px = tr_f32_to_i32(p->position.x), py = tr_f32_to_i32(p->position.y);
                if (rx < px + p->width && px < rx + 16 && ry < py + p->height && py < ry + 16
                    && (float)num8 < num5)
                    num5 = (float)num8;
            }
            if ((float)j >= num6
                || (t_nactive(sim, i, j)
                    && (m_solid(sim, t_type(sim, i, j)) || m_solid_top(sim, t_type(sim, i, j))))) {
                int32_t num9 = j * 16;
                float fx = (float)(i * 16);
                float fy = (float)(j * 16 - 17);
                if (t_half(sim, i, j))
                    num9 += 8;
                /* Utils.FloatIntersect. */
                if (fx < p->position.x + (float)p->width && p->position.x < fx + 16.0f
                    && fy < p->position.y + (float)p->height && p->position.y < fy + 16.0f
                    && (float)num9 < num5)
                    num5 = (float)num9;
            }
        }
    }
    num10 = num5 - (p->position.y + (float)p->height);
    if (num10 > 7.0f && num10 < 17.0f) {
        p->step_speed = 1.5f;
        if (num10 > 9.0f)
            p->step_speed = 2.5f;
        p->gfx_off_y += p->position.y + (float)p->height - num5;
        p->position.y = num5 - (float)p->height;
    }
    return TR_TICK_OK;
}

static int step_up(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_vec2_t *velocity,
                   int32_t grav_dir, int holds_matching)
{
    /* Collision.StepUp Collision.cs:2588, specialChecksMode 0. */
    int32_t num = 0;
    float vx;
    float vy;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int flag = 1;
    int flag2 = 1;
    int flag3 = 1;
    int flag4 = 1;
    int32_t i;
    int32_t j;
    int32_t t;
    int32_t t2;
    int32_t width = p->width;
    int32_t height = p->height;
    int32_t mx = sim->world.max_tiles_x;
    int32_t my = sim->world.max_tiles_y;
    float cx;

    if (velocity->x < 0.0f)
        num = -1;
    if (velocity->x > 0.0f)
        num = 1;
    vx = p->position.x + velocity->x;
    vy = p->position.y;
    num2 = tr_f32_to_i32((vx + (float)(width / 2) + (float)((width / 2 + 1) * num)) / 16.0f);
    num3 = tr_f64_to_i32(((double)vy + 0.1) / 16.0);
    if (grav_dir == 1)
        num3 = tr_f32_to_i32((vy + (float)height - 1.0f) / 16.0f);
    num4 = height / 16 + ((height % 16 != 0) ? 1 : 0);
    if (!t_in(sim, num2, num3))
        return TR_TICK_OK;
    for (i = 1; i < num4 + 2; i++) {
        if (!tr_worldgen_in_world(num2, num3 - i * grav_dir, 0, mx, my))
            return TR_TICK_OK;
    }
    if (!tr_worldgen_in_world(num2 - num, num3 - num4 * grav_dir, 0, mx, my))
        return TR_TICK_OK;
    for (j = 2; j < num4 + 1; j++) {
        if (!tr_worldgen_in_world(num2, num3 - j * grav_dir, 0, mx, my))
            return TR_TICK_OK;
        t = t_type(sim, num2, num3 - j * grav_dir);
        flag = flag && (!t_nactive(sim, num2, num3 - j * grav_dir) || !m_solid(sim, t)
                        || m_solid_top(sim, t));
    }
    t = t_type(sim, num2 - num, num3 - num4 * grav_dir);
    flag2 = flag2 && (!t_nactive(sim, num2 - num, num3 - num4 * grav_dir)
                      || !m_solid(sim, t) || m_solid_top(sim, t));
    cx = p->position.x + (float)(width / 2);
    if (grav_dir == 1) {
        int s;
        int32_t ya = num3 - 1;
        int32_t yb = num3 - (num4 + 1);
        if (!t_in(sim, num2, ya) || !t_in(sim, num2, yb))
            return TR_TICK_OK;
        t = t_type(sim, num2, ya);
        t2 = t_type(sim, num2, yb);
        s = t_slope(sim, num2, ya);
        flag3 = flag3 && (!t_nactive(sim, num2, ya) || !m_solid(sim, t) || m_solid_top(sim, t)
                          || (s == 1 && cx > (float)(num2 * 16))
                          || (s == 2 && cx < (float)(num2 * 16 + 16))
                          || (t_half(sim, num2, ya)
                              && (!t_nactive(sim, num2, yb) || !m_solid(sim, t2)
                                  || m_solid_top(sim, t2))));
        t = t_type(sim, num2, num3);
        t2 = t_type(sim, num2, num3 - 1);
        s = t_slope(sim, num2, num3);
        flag4 = flag4
            && ((t_nactive(sim, num2, num3)
                 && (!top_slope(s) || (s == 1 && cx < (float)(num2 * 16))
                     || (s == 2 && cx > (float)(num2 * 16 + 16)))
                 && (!top_slope(s) || p->position.y + (float)height > (float)(num3 * 16))
                 && ((m_solid(sim, t) && !m_solid_top(sim, t))
                     || (holds_matching
                         && ((m_solid_top(sim, t) && t_frame_y(sim, num2, num3) == 0)
                             || tr_tile_sets_platforms(t))
                         && (!m_solid(sim, t2) || !t_nactive(sim, num2, num3 - 1)))))
                || (t_half(sim, num2, num3 - 1) && t_nactive(sim, num2, num3 - 1)));
        flag4 = flag4 && (!m_solid_top(sim, t) || !m_solid_top(sim, t2));
    } else {
        /* Collision.StepUp gravDir -1 branch. */
        int32_t ya = num3 - grav_dir;
        int32_t yb = num3 - (num4 + 1) * grav_dir;
        if (!t_in(sim, num2, ya) || !t_in(sim, num2, yb) || !t_in(sim, num2, num3 + 1))
            return TR_TICK_OK;
        t = t_type(sim, num2, ya);
        t2 = t_type(sim, num2, yb);
        flag3 = flag3 && (!t_nactive(sim, num2, ya) || !m_solid(sim, t) || m_solid_top(sim, t)
                          || t_slope(sim, num2, ya) != 0
                          || (t_half(sim, num2, ya)
                              && (!t_nactive(sim, num2, yb) || !m_solid(sim, t2)
                                  || m_solid_top(sim, t2))));
        t = t_type(sim, num2, num3);
        t2 = t_type(sim, num2, num3 + 1);
        flag4 = flag4
            && ((t_nactive(sim, num2, num3)
                 && ((m_solid(sim, t) && !m_solid_top(sim, t))
                     || (holds_matching && m_solid_top(sim, t) && t_frame_y(sim, num2, num3) == 0
                         && (!m_solid(sim, t2) || !t_nactive(sim, num2, num3 + 1)))))
                || (t_half(sim, num2, num3 + 1) && t_nactive(sim, num2, num3 + 1)));
    }
    if (!((float)(num2 * 16) < vx + (float)width) || !((float)(num2 * 16 + 16) > vx))
        return TR_TICK_OK;
    if (grav_dir != 1) {
        int sb = t_slope(sim, num2, num3);
        float num7;
        float num8;
        if (!(flag4 && flag3 && flag && flag2) || sb == 3 || sb == 4 || tr_tile_sets_platforms(t2))
            return TR_TICK_OK;
        num7 = (float)(num3 * 16 + 16);
        if (!(num7 > vy))
            return TR_TICK_OK;
        num8 = num7 - vy;
        if ((double)num8 <= 16.1) {
            p->gfx_off_y -= num7 - p->position.y;
            p->position.y = num7;
            velocity->y = 0.0f;
            p->step_speed = num8 < 9.0f ? 1.0f : 2.0f;
        }
        return TR_TICK_OK;
    }
    if (!(flag4 && flag3 && flag && flag2))
        return TR_TICK_OK;
    {
        float num5 = (float)(num3 * 16);
        float num6;
        if (t_half(sim, num2, num3 - 1))
            num5 -= 8.0f;
        else if (t_half(sim, num2, num3))
            num5 += 8.0f;
        if (!(num5 < vy + (float)height))
            return TR_TICK_OK;
        num6 = vy + (float)height - num5;
        if ((double)num6 <= 16.1) {
            p->gfx_off_y += p->position.y + (float)height - num5;
            p->position.y = num5 - (float)height;
            if (num6 < 9.0f)
                p->step_speed = 1.0f;
            else
                p->step_speed = 2.0f;
        }
    }
    return TR_TICK_OK;
}

static int sloping_collision(tr_tick_sim_t *sim, tr_tick_player_t *p, int fall_through,
                             int ignore_plats)
{
    /* Player.SlopingCollision Player.cs:19767. */
    tr_vec4_t v;
    if (ignore_plats || p->control_down || p->grappling[0] >= 0 || p->grav_dir == -1.0f)
        p->stair_fall = 1;
    v = tr_tick_slope_collision(sim, v2(p->position.x, p->position.y),
                                v2(p->velocity.x, p->velocity.y), p->width, p->height,
                                p->gravity, p->stair_fall ? 1 : 0);
    if (sim->world.collision_stair_fall)
        p->stair_fall = 1;
    else if (!fall_through)
        p->stair_fall = 0;
    if (sim->world.collision_stair
        && fabsf(v.y - p->position.y) > 8.0f + fabsf(p->velocity.x)) {
        p->gfx_off_y -= v.y - p->position.y;
        p->step_speed = 4.0f;
    }
    p->position.x = v.x;
    p->position.y = v.y;
    p->velocity.x = v.z;
    p->velocity.y = v.w;
    if (p->grav_dir == -1.0f && p->velocity.y == 0.0101f)
        p->velocity.y = 0.0f;
    return TR_TICK_OK;
}

static int aabb_line2(float px, float py, float w, float h, tr_vec2_t a, tr_vec2_t b)
{
    /* Collision.CheckAABBvLineCollision2 Collision.cs: segment vs box using
     * the separating-axis line test. */
    float minx = px;
    float miny = py;
    float maxx = px + w;
    float maxy = py + h;
    float dx = b.x - a.x;
    float dy = b.y - a.y;
    float t0 = 0.0f;
    float t1 = 1.0f;
    float pp[4];
    float qq[4];
    int k;
    pp[0] = -dx; qq[0] = a.x - minx;
    pp[1] = dx;  qq[1] = maxx - a.x;
    pp[2] = -dy; qq[2] = a.y - miny;
    pp[3] = dy;  qq[3] = maxy - a.y;
    for (k = 0; k < 4; k++) {
        if (pp[k] == 0.0f) {
            if (qq[k] < 0.0f)
                return 0;
        } else {
            float r = qq[k] / pp[k];
            if (pp[k] < 0.0f) {
                if (r > t1)
                    return 0;
                if (r > t0)
                    t0 = r;
            } else {
                if (r < t0)
                    return 0;
                if (r < t1)
                    t1 = r;
            }
        }
    }
    return 1;
}


static tr_ck_value_t *conveyor_list(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    int32_t i;
    if (!sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[0];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name
            && strcmp(sec->fields[i].name, "Terraria.Collision._cacheForConveyorBelts") == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static int step_conveyor_belt(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    puf_vals_t *vpool = puf_vals(sim);
    /* Collision.StepConveyorBelt Collision.cs:2823 for a Player. The
     * Hitbox.Inflate result is discarded. GetEntityEdgeTiles left=false,
     * right=false fills the cache (Collision.cs:2782). */
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t i;
    int32_t n = 0;
    int32_t acc = 0;
    int32_t acc2 = 0;
    int flag = 0;
    int32_t bottom;
    tr_ck_value_t *list;
    float gd = p->grav_dir;

    if (!vpool)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "player value pool");
    if (fabsf(p->gfx_off_y) > 2.0f || p->grap_count > 0 || p->pulley)
        return TR_TICK_OK;
    p->height -= 5;
    p->position.y += 5.0f;
    bottom = tr_f32_to_i32(p->position.y) + p->height;

    num = tr_f32_to_i32(p->position.x);
    num2 = tr_f32_to_i32(p->position.y);
    num3 = tr_f32_to_i32(p->position.x + (float)p->width);
    num4 = tr_f32_to_i32(p->position.y + (float)p->height);
    if (num % 16 == 0)
        num--;
    if (num2 % 16 == 0)
        num2--;
    if (num3 % 16 == 0)
        num3++;
    if (num4 % 16 == 0)
        num4++;
    num5 = num3 / 16 - num / 16;
    num6 = num4 / 16 - num2 / 16;
    num /= 16;
    num2 /= 16;
    for (i = num; i <= num + num5; i++) {
        if (n + 2 > TR_PUF_EDGE_CAP)
            return fail_line(sim, "GetEntityEdgeTiles overflow Collision.cs:2782");
        memset(&vpool->conveyor_pts[n], 0, sizeof(vpool->conveyor_pts[n]));
        vpool->conveyor_pts[n].kind = TR_CK_KIND_POINT;
        vpool->conveyor_pts[n].u.point.x = i;
        vpool->conveyor_pts[n].u.point.y = num2;
        n++;
        memset(&vpool->conveyor_pts[n], 0, sizeof(vpool->conveyor_pts[n]));
        vpool->conveyor_pts[n].kind = TR_CK_KIND_POINT;
        vpool->conveyor_pts[n].u.point.x = i;
        vpool->conveyor_pts[n].u.point.y = num2 + num6;
        n++;
    }
    list = conveyor_list(sim);
    if (!list || (list->kind != TR_CK_KIND_LIST && list->kind != TR_CK_KIND_ARRAY))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "missing Collision._cacheForConveyorBelts");
    list->n = n;
    list->u.seq.items = vpool->conveyor_pts;
    sim->world.collision_cache_for_conveyor_belts = n;

    for (i = 0; i < n; i++) {
        int32_t tx = vpool->conveyor_pts[i].u.point.x;
        int32_t ty = vpool->conveyor_pts[i].u.point.y;
        int32_t type;
        int32_t dir;
        int32_t num5d;
        int s;
        tr_vec2_t ls;
        tr_vec2_t ls2;
        tr_vec2_t le;
        tr_vec2_t le2;
        float px;
        float py;
        float w;
        float h;
        if (!tr_worldgen_in_world(tx, ty, 0, sim->world.max_tiles_x, sim->world.max_tiles_y)
            || (p->on_track && ty < bottom))
            continue;
        if (!t_active(sim, tx, ty) || !t_nactive(sim, tx, ty))
            continue;
        type = t_type(sim, tx, ty);
        dir = tr_tile_sets_conveyor_direction(type);
        if (dir == 0)
            continue;
        ls.x = ls2.x = (float)(tx * 16);
        le.x = le2.x = (float)(tx * 16 + 16);
        s = t_slope(sim, tx, ty);
        switch (s) {
        case 1:
            ls2.y = (float)(ty * 16);
            le2.y = le.y = ls.y = (float)(ty * 16 + 16);
            break;
        case 2:
            le2.y = (float)(ty * 16);
            ls2.y = le.y = ls.y = (float)(ty * 16 + 16);
            break;
        case 3:
            le.y = ls2.y = le2.y = (float)(ty * 16);
            ls.y = (float)(ty * 16 + 16);
            break;
        case 4:
            ls.y = ls2.y = le2.y = (float)(ty * 16);
            le.y = (float)(ty * 16 + 16);
            break;
        default:
            if (t_half(sim, tx, ty))
                ls2.y = le2.y = (float)(ty * 16 + 8);
            else
                ls2.y = le2.y = (float)(ty * 16);
            ls.y = le.y = (float)(ty * 16 + 16);
            break;
        }
        px = p->position.x - 0.0001f;
        py = p->position.y - 0.0001f;
        w = (float)p->width + 0.0001f * 2.0f;
        h = (float)p->height + 0.0001f * 2.0f;
        num5d = 0;
        if (!tr_tile_sets_platforms(type) && aabb_line2(px, py, w, h, ls, le))
            num5d--;
        if (aabb_line2(px, py, w, h, ls2, le2))
            num5d++;
        if (num5d != 0) {
            flag = 1;
            acc += dir * num5d * (int32_t)gd;
            if (left_slope(s))
                acc2 += (int32_t)gd * -dir;
            if (right_slope(s))
                acc2 -= (int32_t)gd * -dir;
        }
    }
    p->height += 5;
    p->position.y -= 5.0f;
    if (flag && acc != 0) {
        /* Collision.cs 2914-2921: push 2.5 along the belt, then settle. */
        tr_collision_ctx_t ctx;
        tr_vec2_t pos, vel, got;
        float nx = (float)(acc > 0 ? 1 : -1) * gd;
        float ny = (float)(acc2 > 0 ? 1 : (acc2 < 0 ? -1 : 0));
        float inv = 1.0f / (float)sqrt((double)(nx * nx + ny * ny));
        int g = (int)gd;
        nx *= inv;
        ny *= inv;
        memset(&ctx, 0, sizeof(ctx));
        ctx.world = &sim->ck->world;
        ctx.max_tiles_x = sim->world.max_tiles_x;
        ctx.max_tiles_y = sim->world.max_tiles_y;
        pos.x = p->position.x;
        pos.y = p->position.y;
        vel.x = nx * 2.5f;
        vel.y = ny * 2.5f;
        got = tr_collision_tile_collision(&ctx, pos, vel, p->width, p->height, 0, 0, g);
        p->position.x += got.x;
        p->position.y += got.y;
        pos.x = p->position.x;
        pos.y = p->position.y;
        vel.x = 0.0f;
        vel.y = 2.5f * gd;
        got = tr_collision_tile_collision(&ctx, pos, vel, p->width, p->height, 0, 0, g);
        p->position.x += got.x;
        p->position.y += got.y;
        sim->world.collision_up = ctx.up ? 1 : 0;
        sim->world.collision_down = ctx.down ? 1 : 0;
        sim->world.collision_stair = ctx.stair ? 1 : 0;
        sim->world.collision_stair_fall = ctx.stair_fall ? 1 : 0;
        sim->world.collision_sloping = ctx.sloping ? 1 : 0;
    }
    return TR_TICK_OK;
}

static int update_touching_and_bounce(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                      int32_t i, int falling)
{
    int rc;
    tr_ck_value_t *touched;
    int32_t k;
    rc = tr_tick_player_update_touching_tiles(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    /* TryBouncingBlocks Player.cs:28661. */
    if (!p->wet && !p->shimmering && (p->velocity.y >= 5.0f || p->velocity.y <= -5.0f)) {
        touched = ck_field(ck_player(sim, i), "TouchedTiles");
        if (touched && touched->kind == TR_CK_KIND_LIST) {
            for (k = 0; k < touched->n; k++) {
                int32_t tx = touched->u.seq.items[k].u.point.x;
                int32_t ty = touched->u.seq.items[k].u.point.y;
                int32_t type = t_type(sim, tx, ty);
                if (t_active(sim, tx, ty) && t_nactive(sim, tx, ty)
                    && type >= 0 && type < 699 && sim->world.tile_bouncy[type]) {
                    /* Player.cs 28679-28713 (flag2 is constant false). */
                    p->velocity.y *= -0.8f;
                    if (p->control_jump)
                        p->velocity.y = p->velocity.y < -13.0f ? -13.0f
                                        : (p->velocity.y > 13.0f ? 13.0f : p->velocity.y);
                    p->position.y = (float)(ty * 16)
                        - (p->velocity.y < 0.0f ? (float)p->height : -16.0f);
                    rc = tr_player_floor_visuals(sim, p, falling);
                    if (rc != TR_TICK_OK)
                        return rc;
                    p->velocity.y = p->velocity.y < -20.0f ? -20.0f
                                    : (p->velocity.y > 20.0f ? 20.0f : p->velocity.y);
                    if (p->velocity.y * p->grav_dir < 0.0f)
                        p->fall_start = tr_f32_to_i32(p->position.y) / 16;
                    break;
                }
            }
        }
    }
    /* TryLandingOnDetonator Player.cs:28649. */
    if (p->who_am_i == sim->world.my_player && p->velocity.y >= 3.0f) {
        int32_t tx = tr_f32_to_i32((p->position.x + (float)p->width * 0.5f) / 16.0f);
        int32_t ty = tr_f32_to_i32((p->position.y + (float)p->height + 0.01f) / 16.0f);
        if (t_active(sim, tx, ty) && t_type(sim, tx, ty) == 411
            && t_frame_y(sim, tx, ty) == 0 && t_frame_x(sim, tx, ty) < 36)
            return fail_line(sim, "TryLandingOnDetonator Wiring.HitSwitch Player.cs:28654");
    }
    return TR_TICK_OK;
}

static int t_liquid_lava(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wld(sim);
    if (!t_in(sim, x, y))
        return 0;
    return (w->liquid[tr_tile_id(w, x, y)].flags & TR_LIQUID_TYPE_MASK) == 1;
}

static tr_vec2_t water_collision(const tr_tick_sim_t *sim, tr_vec2_t pos, tr_vec2_t vel,
                                 int32_t width, int32_t height, int fall_through,
                                 int lava_walk)
{
    /* Collision.WaterCollision Collision.cs (fall2 false). */
    tr_vec2_t result = vel;
    float vx = pos.x + vel.x;
    float vy = pos.y + vel.y;
    int32_t x0 = tr_f32_to_i32(pos.x / 16.0f) - 1;
    int32_t x1 = tr_f32_to_i32((pos.x + (float)width) / 16.0f) + 2;
    int32_t y0 = tr_f32_to_i32(pos.y / 16.0f) - 1;
    int32_t y1 = tr_f32_to_i32((pos.y + (float)height) / 16.0f) + 2;
    int32_t mx = sim->world.max_tiles_x - 1;
    int32_t my = sim->world.max_tiles_y - 1;
    int32_t i;
    int32_t j;

    x0 = x0 < 0 ? 0 : (x0 > mx ? mx : x0);
    x1 = x1 < 0 ? 0 : (x1 > mx ? mx : x1);
    y0 = y0 < 0 ? 0 : (y0 > my ? my : y0);
    y1 = y1 < 0 ? 0 : (y1 > my ? my : y1);
    for (i = x0; i < x1; i++) {
        for (j = y0; j < y1; j++) {
            if (t_liquid(sim, i, j) > 0 && t_liquid(sim, i, j - 1) == 0
                && (!t_liquid_lava(sim, i, j) || lava_walk)) {
                int32_t num2 = t_liquid(sim, i, j) / 32 * 2 + 2;
                float tx = (float)(i * 16);
                float ty = (float)(j * 16 + 16 - num2);
                if (vx + (float)width > tx && vx < tx + 16.0f && vy + (float)height > ty
                    && vy < ty + (float)num2 && pos.y + (float)height <= ty && !fall_through)
                    result.y = ty - (pos.y + (float)height);
            }
        }
    }
    return result;
}

static int dry_collision_fast(tr_tick_sim_t *sim, tr_tick_player_t *p, int fall_through,
                              int ignore_plats, int32_t num)
{
    /* Player.DryCollision substeps when velocity.Length() > 16 Player.cs:19617-19672. */
    tr_vec2_t first = tr_tick_tile_collision(sim, v2(p->position.x, p->position.y),
                                             v2(p->velocity.x, p->velocity.y), p->width, num,
                                             fall_through, ignore_plats,
                                             tr_f32_to_i32(p->grav_dir));
    float num2 = sqrtf(p->velocity.x * p->velocity.x + p->velocity.y * p->velocity.y);
    float inv = 1.0f / num2;
    float nx = p->velocity.x * inv;
    float ny = p->velocity.y * inv;
    float zx = 0.0f;
    float zy = 0.0f;
    int32_t mt = p->mount.type;
    int flag = mt == 7 || mt == 8 || mt == 12 || mt == 44 || mt == 49;
    int rc;

    if (first.y == 0.0f)
        ny = 0.0f;
    while (num2 > 0.0f) {
        float num3 = num2 > 16.0f ? 16.0f : num2;
        tr_vec2_t v3;
        tr_vec2_t v4;
        int falling;

        num2 -= num3;
        p->velocity.x = nx * num3;
        p->velocity.y = ny * num3;
        slope_down_movement(sim, p);
        v3 = v2(p->velocity.x, p->velocity.y);
        if (p->velocity.y == p->gravity
            && (!p->mount.active || (!tr_mount_is_cart(mt) && mt != 48 && !flag))) {
            rc = step_down(sim, p, v3);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->grav_dir == -1.0f) {
            if ((p->carpet_frame != -1 || p->velocity.y <= p->gravity) && !p->control_up) {
                rc = step_up(sim, p, &v3, -1, p->control_up);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (flag
                   || ((p->carpet_frame != -1 || p->velocity.y >= p->gravity) && !p->control_down
                       && !(p->mount.active && tr_mount_is_cart(mt)))) {
            rc = step_up(sim, p, &v3, 1, p->control_up);
            if (rc != TR_TICK_OK)
                return rc;
        }
        v4 = tr_tick_tile_collision(sim, v2(p->position.x, p->position.y), v3, p->width, num,
                                    fall_through, ignore_plats, tr_f32_to_i32(p->grav_dir));
        if (sim->world.collision_up && p->grav_dir == 1.0f)
            p->jump = 0;
        if (p->water_walk || p->water_walk2)
            v4 = water_collision(sim, v2(p->position.x, p->position.y), v4, p->width,
                                 p->height, fall_through, p->water_walk);
        p->position.x += v4.x;
        p->position.y += v4.y;
        falling = v4.y > p->gravity || v4.y < 0.0f - p->gravity;
        p->velocity.x = v4.x;
        p->velocity.y = v4.y;
        rc = update_touching_and_bounce(sim, p, p->who_am_i, falling);
        if (rc != TR_TICK_OK)
            return rc;
        rc = sloping_collision(sim, p, fall_through, ignore_plats);
        if (rc != TR_TICK_OK)
            return rc;
        rc = step_conveyor_belt(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        zx += p->velocity.x;
        zy += p->velocity.y;
    }
    p->velocity.x = zx;
    p->velocity.y = zy;
    return TR_TICK_OK;
}

static int dry_collision(tr_tick_sim_t *sim, tr_tick_player_t *p, int fall_through,
                         int ignore_plats)
{
    /* Player.DryCollision Player.cs:19614. */
    int32_t num = p->on_track ? (p->height - 10) : p->height;
    tr_vec2_t vel;
    float len = sqrtf(p->velocity.x * p->velocity.x + p->velocity.y * p->velocity.y);
    if (len > 16.0f)
        return dry_collision_fast(sim, p, fall_through, ignore_plats, num);
    vel = tr_tick_tile_collision(sim, v2(p->position.x, p->position.y),
                                 v2(p->velocity.x, p->velocity.y), p->width, num,
                                 fall_through, ignore_plats, tr_f32_to_i32(p->grav_dir));
    p->velocity.x = vel.x;
    p->velocity.y = vel.y;
    if (sim->world.collision_up && p->grav_dir == 1.0f)
        p->jump = 0;
    if (p->water_walk || p->water_walk2) {
        /* Player.cs:19680-19685; the fallStart test compares velocity with
         * itself before the assignment, so it never fires. */
        vel = water_collision(sim, v2(p->position.x, p->position.y), vel, p->width, p->height,
                              fall_through, p->water_walk);
        p->velocity.x = vel.x;
        p->velocity.y = vel.y;
    }
    p->position.x += p->velocity.x;
    p->position.y += p->velocity.y;
    return TR_TICK_OK;
}

static tr_ck_value_t *dust_item(tr_tick_sim_t *sim, int32_t idx)
{
    /* Main.dust[idx]; 6000 is the slot a culled Dust.NewDust returns. */
    tr_ck_section_t *sec;
    int32_t k;
    if (!sim->ck || idx < 0 || idx > 6000)
        return NULL;
    sec = &sim->ck->bin_section[3];
    for (k = 0; k < sec->field_count; k++) {
        if (sec->fields[k].name && strcmp(sec->fields[k].name, "Main.dust") == 0) {
            tr_ck_value_t *arr = &sec->fields[k].value;
            if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001
                || arr->u.seq.items[idx].kind != TR_CK_KIND_OBJECT)
                return NULL;
            return &arr->u.seq.items[idx];
        }
    }
    return NULL;
}

static float *dd_f32(tr_ck_value_t *d, const char *name)
{
    tr_ck_value_t *f = ck_field(d, name);
    return (f && f->kind == TR_CK_KIND_F32) ? &f->u.f32 : NULL;
}

static tr_ck_value_t *dd_vec2(tr_ck_value_t *d, const char *name)
{
    tr_ck_value_t *f = ck_field(d, name);
    return (f && f->kind == TR_CK_KIND_VEC2) ? f : NULL;
}

static void dd_bool(tr_ck_value_t *d, const char *name, int v)
{
    tr_ck_value_t *f = ck_field(d, name);
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v ? 1 : 0;
}

static void dd_i32(tr_ck_value_t *d, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_field(d, name);
    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = v;
}

static int make_floor_dust(tr_tick_sim_t *sim, tr_tick_player_t *p, int falling,
                           int32_t type, int32_t paint_color)
{
    /* Player.MakeFloorDust Player.cs:19864, walk-dust arm. Dust.NewDust
     * (Player.cs:20006) through the shared NPC-combat dust (Dust.cs 144-273);
     * a culled call returns 6000 and the writes land there. */
    int32_t num2 = falling ? 20 : 1;
    int32_t k;
    int32_t ds;
    tr_ck_value_t *d;
    float *scale;
    tr_ck_value_t *vel;
    tr_ck_value_t *pos;
    /* Falling on 666 plays Item177 (no state). */
    for (k = 0; k < num2; k++) {
        int flag2 = 1;
        int32_t num3 = 76;
        float num5;
        if (type == 666) {
            /* Player.cs:19902-19907: painted poo makes no dust. */
            if (paint_color != 0)
                break;
            num3 = 322;
        }
        if (type == 53) num3 = 32;
        if (type == 189) num3 = 16;
        if (type == 0) num3 = 0;
        if (type == 123) num3 = 53;
        if (type == 57) num3 = 36;
        if (type == 112) num3 = 14;
        if (type == 234) num3 = 122;
        if (type == 116) num3 = 51;
        if (type == 196) num3 = 108;
        if (type == 193) num3 = 4;
        if (type == 195 || type == 199) num3 = 5;
        if (type == 197) num3 = 4;
        if (type == 229) num3 = 153;
        if (type == 371) num3 = 243;
        if (type == 460) num3 = 108;
        if (type == 25) num3 = 37;
        if (num3 == 32 && tr_rng_next_max(&sim->main_rand, 2, 19957u) == 0)
            flag2 = 0;
        if (num3 == 14 && tr_rng_next_max(&sim->main_rand, 2, 19960u) == 0)
            flag2 = 0;
        if (num3 == 51 && tr_rng_next_max(&sim->main_rand, 2, 19963u) == 0)
            flag2 = 0;
        if (num3 == 36 && tr_rng_next_max(&sim->main_rand, 2, 19966u) == 0)
            flag2 = 0;
        if (num3 == 0 && tr_rng_next_max(&sim->main_rand, 3, 19969u) != 0)
            flag2 = 0;
        if (num3 == 53 && tr_rng_next_max(&sim->main_rand, 3, 19973u) != 0)
            flag2 = 0;
        if (!falling) {
            float num4 = fabsf(p->velocity.x) / 3.0f;
            if ((float)tr_rng_next_max(&sim->main_rand, 100, 19990u) > num4 * 100.0f)
                flag2 = 0;
        }
        if (!flag2)
            continue;
        num5 = p->velocity.x;
        if (num5 > 6.0f)
            num5 = 6.0f;
        if (num5 < -6.0f)
            num5 = -6.0f;
        if (!(p->velocity.x != 0.0f || falling))
            continue;
        {
            ds = 6000;
            /* newColor Player.cs:19976-19984. */
            uint8_t cr = 0, cg = 0, cb = 0, ca = 0;
            int drc;            if (type == 193) { cr = 30; cg = 100; cb = 255; ca = 100; }
            if (type == 197) { cr = 97; cg = 200; cb = 255; ca = 100; }
            if (type == 460) { cr = 100; cg = 150; cb = 130; ca = 100; }
            drc = tr_npc_dust_new(sim, p->position.x,
                                  p->position.y + (float)p->height - 2.0f,
                                  p->width, 6, num3, 0.0f, 0.0f, 50, cr, cg, cb, ca,
                                  1.0f, &ds);
            if (drc != TR_TICK_OK)
                return drc;
            d = dust_item(sim, ds);
            scale = d ? dd_f32(d, "scale") : NULL;
            vel = d ? dd_vec2(d, "velocity") : NULL;
            pos = d ? dd_vec2(d, "position") : NULL;
            if (!scale || !vel || !pos)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[%d] missing for MakeFloorDust Player.cs:20006",
                                        (int)ds);
        }
        if (p->grav_dir == -1.0f)
            pos->u.vec2.y -= (float)(p->height + 4);
        if (num3 == 76) {
            *scale += (float)tr_rng_next_max(&sim->main_rand, 3, 20012u) * 0.1f;
            dd_bool(d, "noLight", 1);
        }
        if (num3 == 16 || num3 == 108 || num3 == 153)
            *scale += (float)tr_rng_next_max(&sim->main_rand, 6, 20017u) * 0.1f;
        if (num3 == 37) {
            *scale += 0.25f;
            dd_i32(d, "alpha", 50);
        }
        if (num3 == 5)
            *scale += (float)tr_rng_next_range(&sim->main_rand, 2, 8, 20025u) * 0.1f;
        dd_bool(d, "noGravity", 1);
        if (num3 == 322) {
            /* Player.cs:20028-20035. */
            if (tr_rng_next_max(&sim->main_rand, 4, 20029u) == 0) {
                dd_bool(d, "noGravity", 0);
                *scale *= 1.1f;
            } else {
                *scale *= 1.2f;
            }
        }
        if (num2 > 1) {
            vel->u.vec2.x *= 1.2f;
            vel->u.vec2.y *= 0.8f;
            vel->u.vec2.y -= 1.0f;
            vel->u.vec2.x *= 0.8f;
            vel->u.vec2.y *= 0.8f;
            *scale += (float)tr_rng_next_max(&sim->main_rand, 3, 20043u) * 0.1f;
            vel->u.vec2.x = (pos->u.vec2.x - (p->position.x + (float)(p->width / 2))) * 0.2f;
            if (vel->u.vec2.y > 0.0f)
                vel->u.vec2.y *= -1.0f;
            vel->u.vec2.x += num5 * 0.3f;
        } else {
            vel->u.vec2.x *= 0.2f;
            vel->u.vec2.y *= 0.2f;
        }
        pos->u.vec2.x -= num5 * 1.0f;
        if (p->grav_dir == -1.0f)
            vel->u.vec2.y *= -1.0f;
        /* The tree pool is still the live copy; mirror the mutated slot
         * into sim->dust[] for the typed readers and the store write-back. */
        {
            int rcs = tr_world_dust_typed_sync_slot(sim, ds);

            if (rcs != TR_TICK_OK)
                return rcs;
        }
    }
    return TR_TICK_OK;
}

int tr_player_floor_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p, int falling)
{
    /* Player.FloorVisuals Player.cs:19792. */
    int32_t num = tr_f32_to_i32((p->position.x + (float)(p->width / 2)) / 16.0f);
    int32_t num2 = tr_f32_to_i32((p->position.y + (float)p->height) / 16.0f);
    int32_t fx = -1;
    int32_t num3 = -1;
    if (p->grav_dir == -1.0f)
        num2 = tr_f32_to_i32(p->position.y - 0.1f) / 16;
    /* GetFloorTile Player.cs:19840. */
    if (t_nactive(sim, num, num2) && m_solid(sim, t_type(sim, num, num2)))
        fx = num;
    else if (t_nactive(sim, num - 1, num2) && m_solid(sim, t_type(sim, num - 1, num2)))
        fx = num - 1;
    else if (t_nactive(sim, num + 1, num2) && m_solid(sim, t_type(sim, num + 1, num2)))
        fx = num + 1;
    if (fx >= 0)
        num3 = t_type(sim, fx, num2);
    if (num3 <= -1) {
        p->slippy = 0;
        p->slippy2 = 0;
        p->sticky = 0;
        p->powerrun = 0;
        p->running_on_sand = 0;
        return TR_TICK_OK;
    }
    p->sticky = num3 == 229;
    p->slippy = tr_tile_sets_ice_skate_slippery(num3) ? 1 : 0;
    p->slippy2 = num3 == 197;
    p->powerrun = num3 == 198;
    p->running_on_sand = (tr_tile_sets_conversion_sand(num3)
                          || tr_tile_sets_conversion_sandstone(num3)
                          || tr_tile_sets_conversion_hardened_sand(num3)) ? 1 : 0;
    if (num3 == 666 && p->who_am_i == sim->world.my_player)
        TR_TRY(tr_player_add_buff(sim, p, 120, 180, 1)); /* Player.cs:19814-19815 */
    if (t_slope(sim, num - 1, num2) != 0 || t_slope(sim, num, num2) != 0
        || t_slope(sim, num + 1, num2) != 0)
        num3 = -1;
    if (!p->wet && !(p->mount.active && tr_mount_is_cart(p->mount.type))) {
        /* MakeFloorDust Player.cs:19823-19824, 19864. */
        if (num3 == 659 || num3 == 667) {
            /* Player.cs:19866-19884 and ParticleOrchestrator
             * Spawn_ShimmerBlock (ParticleOrchestrator.cs:295): the particle
             * draws hue, rotation and scale; only the RNG is state. */
            int flag = 1;
            if (!falling) {
                float n = fabsf(p->velocity.x) / 3.0f;
                if ((float)tr_rng_next_max(&sim->main_rand, 100, 19870u) > n * 50.0f)
                    flag = 0;
            }
            if (flag) {
                (void)tr_rng_next_double(&sim->main_rand, 19876u); /* width * NextFloat */
                (void)tr_rng_next_double(&sim->main_rand, 19876u); /* 6 * NextFloat */
                (void)tr_rng_next_double(&sim->main_rand, 19877u); /* NextVector2Circular */
                (void)tr_rng_next_double(&sim->main_rand, 19877u);
                /* Spawn_ShimmerBlock body; skipped on a dedicated server
                 * (ParticleOrchestrator.cs 59). */
                if (!tr_tick_particle_server(sim)) {
                    (void)tr_rng_next_double(&sim->main_rand, 302u);   /* hue */
                    (void)tr_rng_next_double(&sim->main_rand, 306u);   /* rotation */
                    (void)tr_rng_next_double(&sim->main_rand, 307u);   /* scale */
                }
            }
        }
        if (num3 != 147 && num3 != 25 && num3 != 53 && num3 != 189 && num3 != 0
            && num3 != 123 && num3 != 57 && num3 != 112 && num3 != 116 && num3 != 196
            && num3 != 193 && num3 != 195 && num3 != 197 && num3 != 199 && num3 != 229
            && num3 != 234 && num3 != 371 && num3 != 460 && num3 != 666)
            return TR_TICK_OK;
        return make_floor_dust(sim, p, falling, num3,
                               (int32_t)((t_bits(sim, fx, num2) & TR_STATE_TILE_COLOR_MASK)
                                         >> TR_STATE_TILE_COLOR_SHIFT));
    }
    return TR_TICK_OK;
}

static int borders_movement(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.BordersMovement Player.cs:20060. */
    if (p->position.x < sim->world.left_world + 640.0f + 16.0f) {
        sim->world.camera_x = 0.0f;
        p->position.x = sim->world.left_world + 640.0f + 16.0f;
        p->velocity.x = 0.0f;
    }
    if (p->position.x + (float)p->width > sim->world.right_world - 640.0f - 32.0f) {
        sim->world.camera_x = 0.0f;
        p->position.x = sim->world.right_world - 640.0f - 32.0f - (float)p->width;
        p->velocity.x = 0.0f;
    }
    if (p->position.y < sim->world.top_world + 640.0f + 16.0f) {
        /* Player.cs 20073-20096; the remix / forced-gravity arm kills the
         * player and stays fail-closed. AchievementsHelper is a no-op. */
        if (sim->world.remix_world || p->forced_gravity > 0)
            return fail_line(sim, "BordersMovement top remix/forcedGravity Player.cs:20074");
        p->position.y = sim->world.top_world + 640.0f + 16.0f;
        if ((double)p->velocity.y < 0.11)
            p->velocity.y = 0.11f;
        p->grav_dir = 1.0f;
    }
    if (p->position.y > sim->world.bottom_world - 640.0f - 32.0f - (float)p->height) {
        p->position.y = sim->world.bottom_world - 640.0f - 32.0f - (float)p->height;
        p->velocity.y = 0.0f;
    }
    return TR_TICK_OK;
}

static int player_male(const tr_tick_player_t *p)
{
    /* Player.Male Player.cs 2332: PlayerVariantID.Sets.Male (PlayerVariantID.cs 15). */
    int32_t v = p->skin_variant;
    return v == 0 || v == 1 || v == 2 || v == 3 || v == 8 || v == 10;
}

static int32_t set_match(const tr_tick_player_t *p, int32_t slot, int *something_special)
{
    /* Player.SetMatch Player.cs 30700-30895; ItemLoader.SetMatch is a no-op. */
    int male = player_male(p);
    int32_t num = slot == 1 ? p->body : slot == 2 ? p->legs : p->head;
    int32_t r = -1;
    int flag = 1;

    if (slot == 0 && num == 201)
        r = male ? 201 : 202;
    if (slot == 1) {
        switch (num) {
        case 15: r = 88; break;
        case 36: r = 89; break;
        case 41: r = 97; break;
        case 42: r = 90; break;
        case 58: r = 91; break;
        case 59: r = 92; break;
        case 60: r = 93; break;
        case 61: r = 94; break;
        case 62: r = 95; break;
        case 63: r = 96; break;
        case 77: r = 121; break;
        case 165: r = male ? 118 : 99; break;
        case 166: flag = 0; r = male ? 119 : 100; break;
        case 167: r = male ? 101 : 102; break;
        case 180: r = 115; break;
        case 181: r = 116; break;
        case 183: r = male ? 136 : 123; break;
        case 191: r = 131; break;
        case 93: r = 165; break;
        case 90: r = 166; break;
        case 88: r = 168; break;
        case 81: if (p->legs == 0) r = 169; break;
        case 213: r = 187; break;
        case 215: r = 189; break;
        case 219: r = 196; break;
        case 221: r = 199; break;
        case 223: r = 204; break;
        case 231: r = 214; break;
        case 232: r = 215; break;
        case 233: r = 216; break;
        case 241: r = 229; break;
        default: break;
        }
        if (r != -1)
            *something_special = flag;
    }
    if (slot == 2) {
        switch (num) {
        case 83: if (male) r = 117; break;
        case 84: if (male) r = 120; break;
        case 132: if (male) r = 135; break;
        case 57: if (male) r = 137; break;
        case 180: if (!male) r = 179; break;
        case 184: if (!male) r = 183; break;
        case 146: r = male ? 146 : 147; break;
        case 154: r = male ? 155 : 154; break;
        case 158: if (male) r = 157; break;
        case 191: if (!male) r = 192; break;
        case 193: if (!male) r = 194; break;
        case 197: if (!male) r = 198; break;
        case 203: if (!male) r = 202; break;
        case 208: if (!male) r = 207; break;
        case 219: if (!male) r = 220; break;
        case 232: if (!male) r = 233; break;
        default: break;
        }
    }
    return r;
}

static int32_t body_included_cape_back(int32_t body, int male)
{
    /* ArmorIDs.Body.Sets.IncludedCapeBack(Female) ArmorIDs.cs 381, 389. */
    switch (body) {
    case 207: return 13;
    case 206: return 12;
    case 205: return 11;
    case 185: return 17;
    case 96: return 18;
    case 94: return 19;
    case 80: return 21;
    case 217: return male ? 22 : 23;
    case 24: return 29;
    case 238: return 32;
    default: return -1;
    }
}

static int back_in_backpack_layer(int32_t b)
{
    /* ArmorIDs.Back.Sets.DrawInBackpackLayer ArmorIDs.cs 969. */
    return b == 7 || b == 8 || b == 9 || b == 10 || b == 15 || b == 16 || b == 32 || b == 33;
}

static int back_in_tail_layer(int32_t b)
{
    /* ArmorIDs.Back.Sets.DrawInTailLayer ArmorIDs.cs 975. */
    return b == 18 || b == 19 || b == 21 || b == 25 || b == 26 || b == 27 || b == 28;
}

static void put_back_equip(tr_tick_player_t *p, int32_t b, int sitting_check)
{
    if (back_in_backpack_layer(b)) {
        p->backpack = b;
        p->c_backpack = p->c_body;
    } else if (back_in_tail_layer(b)) {
        p->tail = b;
        p->c_tail = p->c_body;
    } else if (sitting_check ? !p->sitting.is_sitting : p->back == -1) {
        p->back = b;
        p->c_back = p->c_body;
    }
}

static int player_frame_armor(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* PlayerFrame Player.cs 29555-29651: SetMatch, body-hidden equips,
     * included capes. */
    int something_special = 0;
    int wears_robe = 0;
    int32_t num;

    (void)sim;
    num = set_match(p, 1, &wears_robe);
    p->wears_robe = (uint8_t)wears_robe;
    if (num != -1)
        p->legs = num;
    num = set_match(p, 2, &something_special);
    if (num != -1)
        p->legs = num;
    num = set_match(p, 0, &something_special);
    if (num != -1)
        p->head = num;
    if (p->body == 93) {
        p->shield = 0;
        p->handoff = 0;
    }
    /* DisableHandOnAndOffAccDraw ArmorIDs.cs 440 (83); DisableBeltAccDraw
     * 446 (83, 82); Waist IsABelt 1113 (5, 10, 12). */
    if (p->body == 83) {
        p->handon = 0;
        p->handoff = 0;
    }
    if ((p->body == 83 || p->body == 82) && (p->waist == 5 || p->waist == 10 || p->waist == 12))
        p->waist = 0;
    if (!p->dead && p->body >= 0) {
        int32_t b = body_included_cape_back(p->body, player_male(p));
        if (b != -1)
            put_back_equip(p, b, 0);
        /* IncludedCapeFront ArmorIDs.cs 396. */
        if (p->body == 184 && p->front == -1) {
            p->front = 6;
            p->c_front = p->c_body;
        }
        /* IncludeCapeFrontAndBack ArmorIDs.cs 407: 85 (20, 7), 235 (30, 9),
         * 236 (31, 10). */
        if ((p->body == 85 || p->body == 235 || p->body == 236) && p->back == -1
            && p->front == -1) {
            int32_t fc = p->body == 85 ? 7 : p->body == 235 ? 9 : 10;
            int32_t bc = p->body == 85 ? 20 : p->body == 235 ? 30 : 31;
            p->front = fc;
            p->c_front = p->c_body;
            put_back_equip(p, bc, 1);
        }
    }
    if (p->legs == 67 || p->legs == 140)
        p->shoe = 0;
    return TR_TICK_OK;
}

static int set_armor_effect_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.SetArmorEffectVisuals Player.cs 30553-30690, armor arms (the
     * mount and dash arms are in PlayerFrame) plus socialGhost 29682. */
    int32_t h = p->head, b = p->body, l = p->legs;

    if ((h == 101 || h == 156) && b == 66 && l == 55)
        p->social_ghost = 1;
    if ((h == 111 && b == 73 && l == 62) || (h == 134 && b == 95 && l == 79)) {
        p->armor_effect_draw_shadow_subtle = 1;
        p->armor_effect_draw_outlines = 1;
    }
    if ((h == 107 && b == 69 && l == 58) || (h == 108 && b == 70 && l == 59)
        || (h == 109 && b == 71 && l == 60) || (h == 110 && b == 72 && l == 61)) {
        p->armor_effect_draw_shadow_subtle = 1;
        p->armor_effect_draw_shadow = 1;
    }
    if (h == 193 && b == 194 && l == 134) {
        p->armor_effect_draw_shadow_subtle = 1;
        p->armor_effect_draw_shadow_lokis = 1;
        p->armor_effect_draw_outlines = 1;
    }
    if (b == 67 && l == 56 && h >= 103 && h <= 105)
        p->armor_effect_draw_shadow = 1;
    if ((h == 78 || h == 79 || h == 80) && b == 51 && l == 47)
        p->armor_effect_draw_shadow_subtle = 1;
    if (h == 200 && b == 198 && l == 142) {
        p->armor_effect_draw_shadow_lokis = 1;
        p->armor_effect_draw_outlines_forbidden = 1;
    }
    if (h == 171 && b == 177 && l == 112) {
        p->armor_effect_draw_shadow = 1;
        p->armor_effect_draw_outlines = 1;
    }
    if (h == 169 && b == 175 && l == 110)
        p->armor_effect_draw_shadow = 1;
    if (h == 170 && b == 176 && l == 111) {
        p->armor_effect_draw_shadow_lokis = 1;
        p->armor_effect_draw_outlines = 1;
    }
    if (b == 209 && l == 159)
        p->armor_effect_draw_shadow = 1;
    if ((h == 5 && b == 5 && l == 5) || (h == 74 && b == 48 && l == 44)
        || (h == 76 && b == 49 && l == 45) || (h == 7 && b == 7 && l == 7)
        || (h == 22 && b == 14 && l == 14))
        p->armor_effect_draw_shadow = 1;
    if (h == 4 && b == 27 && l == 26)
        return fail_line(sim, "SetArmorEffectVisuals dye[0..2] Player.cs:30658");
    if (h == 189 && b == 190 && l == 130)
        p->armor_effect_draw_outlines = 1;
    if (b == 17 && l == 16 && (h == 29 || h == 30 || h == 31))
        p->armor_effect_draw_shadow = 1;
    if (b == 19 && l == 18 && (h == 35 || h == 36 || h == 37))
        p->armor_effect_draw_outlines = 1;
    if ((b == 24 || b == 229) && (l == 23 || l == 212)
        && (h == 43 || h == 41 || h == 42 || (h >= 254 && h <= 258))) {
        p->armor_effect_draw_outlines = 1;
        p->armor_effect_draw_shadow = 1;
    }
    if (b == 36 && h == 56)
        p->armor_effect_draw_outlines = 1;
    if (h == 267)
        p->yoraiz0r_darkness = 1;
    return TR_TICK_OK;
}

static void apply_armor_sound_and_dust_changes(tr_tick_player_t *p)
{
    /* Player.ApplyArmorSoundAndDustChanges: equipped (or vanity) slots,
     * werewolf override. */
    int32_t h = p->armor_head_slot[0], b = p->armor_body_slot[1], l = p->armor_leg_slot[2];

    if (p->armor_head_slot[10] >= 0)
        h = p->armor_head_slot[10];
    if (p->armor_body_slot[11] >= 0)
        b = p->armor_body_slot[11];
    if (p->armor_leg_slot[12] >= 0)
        l = p->armor_leg_slot[12];
    if ((p->were_wolf || p->force_werewolf) && !p->hide_wolf) {
        l = 20;
        b = 21;
        h = 38;
    }
    if ((h == 75 || h == 7) && b == 7 && l == 7)
        p->bone_armor = 1;
    if (b == 27 && h == 46 && l == 26)
        p->frost_armor = 1;
}

static int head_uses_alt_face_head_draw(int32_t h)
{
    /* ArmorIDs.Head.Sets.UseAltFaceHeadDraw ArmorIDs.cs 42. */
    static const int16_t k[] = {3, 4, 6, 7, 9, 17, 22, 27, 28, 31, 32, 37, 38, 39, 40, 42,
        43, 45, 46, 47, 48, 49, 50, 57, 58, 61, 66, 69, 70, 72, 74, 75, 76, 77, 78, 82, 83,
        86, 89, 93, 98, 101, 103, 104, 105, 107, 108, 109, 110, 111, 115, 118, 120, 122, 123,
        124, 127, 128, 129, 131, 132, 134, 135, 136, 137, 142, 146, 147, 148, 149, 150, 151,
        152, 153, 154, 155, 156, 157, 162, 164, 165, 168, 169, 170, 171, 172, 173, 174, 175,
        176, 177, 178, 179, 185, 186, 187, 188, 189, 192, 193, 194, 200, 201, 202, 204, 207,
        208, 209, 210, 211, 213, 214, 230, 236, 237, 239, 240, 241, 251, 254, 255, 258, 260,
        266, 268, 269, 270, 271, 261, 8, 12, 30, 35, 36, 73, 79, 80, 84, 85, 87, 88, 90, 91,
        102, 112, 141, 160, 180, 196, 205, 257, 256};
    size_t i;
    for (i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (k[i] == h)
            return 1;
    return 0;
}

static int armor_set_dye(tr_tick_sim_t *sim)
{
    /* Player.ArmorSetDye Player.cs 8056: Next(3) picks the shader; the
     * shader itself is presentation. */
    (void)tr_rng_next_max(&sim->main_rand, 3, 8058u);
    return TR_TICK_OK;
}

static int armor_trail_dust(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                            int32_t alpha, float scale, int32_t *slot)
{
    /* Dust.NewDust(position - velocity * 2 (Y also - 2), width, height, ...). */
    *slot = 6000;
    return tr_npc_dust_new(sim, p->position.x - p->velocity.x * 2.0f,
                           p->position.y - 2.0f - p->velocity.y * 2.0f, p->width, p->height,
                           type, 0.0f, 0.0f, alpha, 0, 0, 0, 0, scale, slot);
}

static int player_frame_armor_dust(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* PlayerFrame armor set dust Player.cs 29762-29875. */
    int32_t h = p->head, b = p->body, l = p->legs;
    float speed = fabsf(p->velocity.x) + fabsf(p->velocity.y);
    int32_t slot;
    int32_t i;
    int rc;

    if (((b == 68 && l == 57 && h == 106) || (b == 74 && l == 63 && h == 106))
        && tr_rng_next_max(&sim->main_rand, 10, 29763u) == 0) {
        slot = 6000;
        rc = tr_npc_dust_new(sim, p->position.x - p->velocity.x * 2.0f,
                             p->position.y - 2.0f - p->velocity.y * 2.0f, p->width, p->height,
                             43, 0.0f, 0.0f, 100, 255, 0, 255, 255, 0.3f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 0.8f));
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
        TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 2.0f, 2.0f));
        armor_set_dye(sim);
    }
    if (p->wings == 27 && p->wings_logic == p->wings) {
        /* Player.cs 29774-29776. */
        float num4 = 0.4f * p->stealth;
        TR_TRY(tr_light_add(sim, (int32_t)(p->position.x + (float)(p->width / 2)) / 16,
                            (int32_t)(p->position.y + (float)(p->height / 2)) / 16, num4,
                            num4 * 0.9f, num4 * 0.2f));
    }
    if ((h == 5 && b == 5 && l == 5) || (h == 76 && b == 49 && l == 45)
        || (h == 74 && b == 48 && l == 44))
        p->social_shadow_rocket_boots = 1;
    if (((h == 5 && b == 5 && l == 5) || (h == 74 && b == 48 && l == 44))
        && tr_rng_next_max(&sim->main_rand, 10, 29779u) == 0) {
        slot = 6000;
        rc = tr_npc_dust_new(sim, p->position.x, p->position.y, p->width, p->height, 14, 0.0f,
                             0.0f, 200, 0, 0, 0, 0, 1.2f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        armor_set_dye(sim);
    }
    if (h == 57 && b == 37 && l == 35) {
        int32_t max_value = speed > 1.0f ? 2 : 10;
        if (tr_rng_next_max(&sim->main_rand, max_value, 29800u) == 0) {
            slot = 6000;
            rc = tr_npc_dust_new(sim, p->position.x, p->position.y, p->width, p->height, 115,
                                 0.0f, 0.0f, 140, 0, 0, 0, 0, 0.75f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 1.5f));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
            TR_TRY(tr_npc_dust_add_velocity(sim, slot, p->velocity.x * 0.2f, p->velocity.y * 0.2f));
            armor_set_dye(sim);
        }
    }
    if (((h == 6 && b == 6 && l == 6) || (h == 9 && b == 9 && l == 9)) && speed > 1.0f
        && !p->rocket_frame) {
        for (i = 0; i < 2; i++) {
            rc = armor_trail_dust(sim, p, 6, 100, 2.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLight", 1));
            TR_TRY(tr_npc_dust_add_velocity(sim, slot, -(p->velocity.x * 0.5f),
                                           -(p->velocity.y * 0.5f)));
            armor_set_dye(sim);
        }
    }
    if (h == 8 && b == 8 && l == 8 && speed > 1.0f) {
        rc = armor_trail_dust(sim, p, 40, 50, 1.4f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
        TR_TRY(tr_npc_dust_set_vec2(sim, slot, "velocity", p->velocity.x * 0.25f,
                                   p->velocity.y * 0.25f));
        armor_set_dye(sim);
    }
    if (b == 18 && l == 17 && (h == 32 || h == 33 || h == 34)
        && tr_rng_next_max(&sim->main_rand, 10, 29844u) == 0) {
        rc = armor_trail_dust(sim, p, 43, 100, 0.3f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 0.8f));
        TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.0f, 0.0f));
        armor_set_dye(sim);
    }
    if ((b == 24 || b == 229) && (l == 23 || l == 212)
        && (h == 43 || h == 41 || h == 42 || (h >= 254 && h <= 258)) && p->velocity.x != 0.0f
        && p->velocity.y != 0.0f && tr_rng_next_max(&sim->main_rand, 10, 29851u) == 0) {
        rc = armor_trail_dust(sim, p, 43, 100, 0.3f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 0.8f));
        TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.0f, 0.0f));
        armor_set_dye(sim);
    }
    if (b == 36 && h == 56 && p->velocity.x != 0.0f && p->velocity.y == 0.0f) {
        for (i = 0; i < 2; i++) {
            slot = 6000;
            rc = tr_npc_dust_new(sim, p->position.x,
                                 p->position.y + (float)(p->grav_dir == 1.0f ? p->height - 2 : -4),
                                 p->width, 6, 106, 0.0f, 0.0f, 100, 0, 0, 0, 0, 0.1f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 1.0f));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.2f, 0.2f));
            armor_set_dye(sim);
        }
    }
    if (b == 27 && h == 46 && l == 26 && p->velocity.x != 0.0f && p->velocity.y == 0.0f
        && p->misc_counter % 2 == 0) {
        /* Frost armor Player.cs:29860-29869. */
        for (i = 0; i < 2; i++) {
            float x = i != 0 ? p->position.x + (float)(p->width / 2) : p->position.x;
            slot = 6000;
            TR_TRY(tr_npc_dust_new(sim, x, p->position.y + (float)p->height + p->gfx_off_y,
                                   p->width / 2, 6, 76, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.35f,
                                   &slot));
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "scale", tr_npc_dust_get_scale(sim, slot)
                * (1.0f + (float)tr_rng_next_range(&sim->main_rand, 20, 40, 29863u) * 0.01f)));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLight", 1));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.001f, 0.001f));
            TR_TRY(tr_npc_dust_add_velocity(sim, slot, 0.0f, -0.003f));
            armor_set_dye(sim);
        }
    }
    return TR_TICK_OK;
}

static int always_animated_wings(const tr_tick_player_t *p)
{
    /* Player.ShouldDrawWingsThatAreAlwaysAnimated; ShouldFloatInWater
     * Player.cs:2700. */
    int floats = p->can_float_in_water && !p->control_down
        && (!p->mount.active || p->mount.type == 37);
    if ((p->velocity.y != 0.0f || p->grappling[0] != -1) && (!p->wet || !floats))
        return !p->mount.active;
    return 0;
}

static int wing_side_dust_one(tr_tick_sim_t *sim, tr_tick_player_t *p, float x, float y,
                              int32_t w, int32_t h, int32_t type, int32_t alpha, float scale)
{
    int32_t slot = 6000;
    int rc = tr_npc_dust_new(sim, x, y, w, h, type, 0.0f, 0.0f, alpha, 0, 0, 0, 0, scale, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
    TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLight", 1));
    TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.25f, 0.25f)); /* velocity /= 4f */
    TR_TRY(tr_npc_dust_add_velocity(sim, slot, -p->velocity.x, -p->velocity.y));
    return TR_TICK_OK;
}

static int wing_glide_side_dust(tr_tick_sim_t *sim, tr_tick_player_t *p, float cx)
{
    /* Wing glide dust for wings 26 (Player.cs 22641-22668) and 37
     * (22670-22702). 37 draws its Color.Lerp NextFloat first and picks the
     * dust type with Utils.SelectRandom (31, 31, 31); type 55 never comes
     * up, so the color is unused. */
    int is37 = p->wings == 37;
    int32_t type = 217;
    int32_t off;
    float y2;
    int rc;

    if (is37)
        (void)tr_rng_next_double(&sim->main_rand, 22671u);
    off = p->direction == 1 ? -30 : 6;
    if (is37) {
        (void)tr_rng_next_max(&sim->main_rand, 3, 22676u);
        type = 31;
    }
    rc = wing_side_dust_one(sim, p, cx + (float)off, p->position.y, is37 ? 24 : 18, p->height,
                            type, 100, is37 ? 0.7f : 1.4f);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_rng_next_max(&sim->main_rand, is37 ? 3 : 2, 22652u) == 0) {
        off = p->direction == 1 ? 12 : -24;
        y2 = p->position.y;
        if (p->grav_dir == -1.0f)
            y2 += (float)(p->height / 2);
        if (is37)
            (void)tr_rng_next_max(&sim->main_rand, 3, 22691u);
        rc = wing_side_dust_one(sim, p, cx + (float)off, y2, 12, p->height / 2, type,
                                is37 ? 140 : 100, is37 ? 0.7f : 1.4f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int wing_glide_dust(tr_tick_sim_t *sim, tr_tick_player_t *p, float x, float y,
                           int32_t w, int32_t h, int32_t type, int32_t alpha, float scale,
                           int32_t *slot)
{
    *slot = 6000;
    return tr_npc_dust_new(sim, x, y, w, h, type, 0.0f, 0.0f, alpha, 0, 0, 0, 0, scale, slot);
}

static int wing_glide(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.Update wing glide Player.cs 22484-22735: dust and wing frames
     * per wing type, then the vanilla glide (ItemLoader.WingGlidingSpeeds
     * keeps the 1/3 multipliers). */
    int nle = p->wings_logic != p->wings; /* noLightEmittence */
    float cx = p->position.x + (float)(p->width / 2);
    int32_t slot;
    int rc;
    float gravity_mul = 1.0f / 3.0f;
    float max_mul = 1.0f / 3.0f;
    float g;
    float mf;

    p->fall_start = (int32_t)(p->position.y / 16.0f);
    if (p->velocity.y > 0.0f) {
        if (p->wings == 10 && tr_rng_next_max(&sim->main_rand, 3, 22490u) == 0) {
            int32_t off = p->direction == 1 ? -40 : 4;
            rc = wing_glide_dust(sim, p, cx + (float)off,
                                 p->position.y + (float)(p->height / 2) - 15.0f, 30, 30, 76,
                                 50, 0.6f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 1.1f));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLight", 1));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
        }
        if (p->wings == 34 && always_animated_wings(p)
            && tr_rng_next_max(&sim->main_rand, 3, 22500u) == 0) {
            int32_t off = p->direction == 1 ? -40 : 4;
            rc = wing_glide_dust(sim, p, cx + (float)off,
                                 p->position.y + (float)(p->height / 2) - 15.0f, 30, 30, 261,
                                 50, 0.6f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 1.1f));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLight", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLightEmittence", nle));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
        }
        if (p->wings == 9 && tr_rng_next_max(&sim->main_rand, 3, 22520u) == 0) {
            int32_t off = p->direction == 1 ? -40 : 8;
            rc = wing_glide_dust(sim, p, cx + (float)off,
                                 p->position.y + (float)(p->height / 2) - 15.0f, 30, 30, 6,
                                 200, 2.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLightEmittence", nle));
        }
        if (p->wings == 29 && tr_rng_next_max(&sim->main_rand, 3, 22532u) == 0) {
            int32_t off = p->direction == 1 ? -40 : 8;
            rc = wing_glide_dust(sim, p, cx + (float)off,
                                 p->position.y + (float)(p->height / 2) - 15.0f, 30, 30, 6,
                                 100, 2.4f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLightEmittence", nle));
            if (tr_rng_next_max(&sim->main_rand, 10, 22541u) == 0)
                TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 2.0f));
        }
        if (p->wings == 6) {
            if (tr_rng_next_max(&sim->main_rand, 10, 22548u) == 0) {
                int32_t off = p->direction == 1 ? -40 : 4;
                rc = wing_glide_dust(sim, p, cx + (float)off,
                                     p->position.y + (float)(p->height / 2) - 12.0f, 30, 20,
                                     55, 200, 1.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLightEmittence", nle));
                TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
            }
        } else if (p->wings == 5 && tr_rng_next_max(&sim->main_rand, 6, 22558u) == 0) {
            int32_t off = p->direction == 1 ? -30 : 6;
            rc = wing_glide_dust(sim, p, cx + (float)off, p->position.y, 18, p->height, 58,
                                 255, 1.2f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLightEmittence", nle));
        }
        if (p->wings == 4) {
            float x5;
            float y5;
            p->rocket_delay2--;
            if (p->rocket_delay2 <= 0)
                p->rocket_delay2 = 60; /* PlaySound is presentation */
            x5 = p->direction > 0 ? cx - 26.0f : cx + 16.0f;
            y5 = p->position.y + (float)p->height - 18.0f;
            if (tr_rng_next_max(&sim->main_rand, 2, 22584u) == 1) {
                x5 = p->direction > 0 ? cx - 20.0f : cx + 8.0f;
                y5 += 6.0f;
            }
            rc = wing_glide_dust(sim, p, x5, y5, 8, 8, 6, 100, 1.5f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 1.0f));
            TR_TRY(tr_npc_dust_add_velocity(sim, slot, 0.0f, 10.0f));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLightEmittence", nle));
            p->wing_frame_counter++;
            if (p->wing_frame_counter > 4) {
                p->wing_frame++;
                p->wing_frame_counter = 0;
                if (p->wing_frame >= 3)
                    p->wing_frame = 0;
            }
        } else if (p->wings != 22 && p->wings != 28) {
            if (p->wings == 30) {
                p->wing_frame_counter++;
                if (p->wing_frame_counter >= 15)
                    p->wing_frame_counter = 0;
                p->wing_frame = 1 + p->wing_frame_counter / 5;
            } else if (p->wings == 34) {
                p->wing_frame_counter++;
                if (p->wing_frame_counter >= 42)
                    p->wing_frame_counter = 0;
                p->wing_frame = p->wing_frame_counter / 7;
            } else if (p->wings != 45) {
                if (p->wings == 40) {
                    p->wing_frame = 0;
                } else if (p->wings == 44) {
                    p->wing_frame = 2;
                } else if (p->wings == 39) {
                    p->wing_frame_counter++;
                    if (p->wing_frame_counter >= 72)
                        p->wing_frame_counter = 0;
                    p->wing_frame = p->wing_frame_counter / 12;
                } else if (p->wings == 26 || p->wings == 37) {
                    rc = wing_glide_side_dust(sim, p, cx);
                    if (rc != TR_TICK_OK)
                        return rc;
                    p->wing_frame = 2;
                } else if (p->wings != 24) {
                    if (p->wings == 43)
                        p->wing_frame = 1;
                    else if (p->wings == 12)
                        p->wing_frame = 3;
                    else
                        p->wing_frame = 2;
                }
            }
        }
    }
    g = p->gravity * gravity_mul * 3.0f;
    mf = p->max_fall_speed * max_mul * 3.0f;
    p->velocity.y += g / 3.0f * p->grav_dir;
    if (p->grav_dir == 1.0f) {
        if (p->velocity.y > mf / 3.0f && !trying_to_hover_down(p))
            p->velocity.y = mf / 3.0f;
    } else if (p->velocity.y < (0.0f - mf) / 3.0f && !trying_to_hover_up(p)) {
        p->velocity.y = (0.0f - mf) / 3.0f;
    }
    return TR_TICK_OK;
}

static int player_frame(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.PlayerFrame Player.cs:29529. Vanity/armor sets fail closed. */
    const tr_tick_item_t *it = held_item(p);
    int rc;
    int flag3;
    int flag4;
    int form_flag = 0;
    int32_t lh = p->leg_frame.h;
    int32_t bh = p->body_frame.h;

    if (p->swim_time > 0) {
        p->swim_time--;
        if (!p->wet)
            p->swim_time = 0;
    }
    p->head = p->armor_head_slot[0];
    p->body = p->armor_body_slot[1];
    p->legs = p->armor_leg_slot[2];
    if (p->armor_head_slot[10] >= 0)
        p->head = p->armor_head_slot[10];
    if (p->armor_body_slot[11] >= 0)
        p->body = p->armor_body_slot[11];
    if (p->armor_leg_slot[12] >= 0)
        p->legs = p->armor_leg_slot[12];
    if (!p->dead) {
        rc = tr_tick_player_update_visible_accessories(sim, p->who_am_i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->wears_robe = 0;
    rc = player_frame_armor(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.cs 29646-29665: werewolf / merman forms. */
    if ((p->were_wolf || p->force_werewolf) && !p->hide_wolf) {
        p->legs = 20;
        p->body = 21;
        p->head = 38;
        form_flag = 1;
    }
    if (p->merman || p->force_merman) {
        int flag2 = p->wet && !p->lava_wet
            && (!p->mount.active || !(p->mount.type == 3 || p->mount.type == 50));
        if (!p->hide_merman) {
            p->head = 39;
            p->legs = 21;
            p->body = 22;
            form_flag = 1;
        }
        if (flag2)
            p->wings = 0;
    }
    p->social_shadow_rocket_boots = 0;
    p->social_ignore_light = 0;
    p->social_ghost = 0;
    p->armor_effect_draw_shadow = 0;
    p->armor_effect_draw_shadow_subtle = 0;
    p->armor_effect_draw_outlines = 0;
    p->armor_effect_draw_shadow_lokis = 0;
    p->armor_effect_draw_shadow_basilisk = 0;
    p->armor_effect_draw_outlines_forbidden = 0;
    p->armor_effect_draw_shadow_eoc_shield = 0;
    if (!p->is_display_doll_or_inanimate && p->wings == 27 && p->wings_logic == p->wings) {
        /* Player.cs:29771-29774 (after PlayerFrameEffects; armor sets fail
         * closed above). */
        float num4 = 0.4f * p->stealth;
        rc = tr_light_add(sim, (int32_t)(p->position.x + (float)(p->width / 2)) / 16,
                          (int32_t)(p->position.y + (float)(p->height / 2)) / 16,
                          num4, num4 * 0.9f, num4 * 0.2f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!p->is_display_doll_or_inanimate) {
        /* SetArmorEffectVisuals Player.cs:30551. Armor sets fail closed
         * above; the mount, dash and stealth arms follow. */
        if (p->mount.active) {
            int32_t mt = p->mount.type;
            int ok = 1;
            float rs = tr_mount_run_speed(p, &ok);
            float ds = tr_mount_dash_speed(p);
            if (!ok)
                return fail_line(sim, "SetArmorEffectVisuals mount RunSpeed Player.cs:30592");
            if (mt == 3 && p->velocity.y != 0.0f && !(p->wet_slime > 0 && !p->control_jump))
                p->armor_effect_draw_shadow = 1;
            if (mt == 10 && fabsf(p->velocity.x) > ds - rs / 2.0f)
                p->armor_effect_draw_shadow = 1;
            if (mt == 44 && fabsf(p->velocity.x) > ds - rs / 4.0f)
                p->armor_effect_draw_shadow = 1;
            if (mt == 45 && fabsf(p->velocity.x) > ds * 0.9f)
                p->armor_effect_draw_shadow = 1;
            if (mt == 14 && fabsf(p->velocity.x) > rs / 2.0f)
                p->armor_effect_draw_shadow_basilisk = 1;
            if (mt == 48) {
                p->armor_effect_draw_outlines = 1;
                p->armor_effect_draw_shadow = 1;
            }
        }
        if (p->eoc_dash > 0)
            p->armor_effect_draw_shadow_eoc_shield = 1;
        else if (p->dash_delay < 0)
            p->armor_effect_draw_shadow = 1;
        rc = set_armor_effect_visuals(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->stoned || p->stealth != 1.0f) {
            p->armor_effect_draw_outlines = 0;
            p->armor_effect_draw_shadow = 0;
            p->armor_effect_draw_shadow_subtle = 0;
        }
    }
    /* hermesStepSound (unbound class) Player.cs:29690. */
    {
        tr_ck_value_t *hs = ck_field(ck_player(sim, p->who_am_i), "hermesStepSound");
        tr_ck_value_t *ic = ck_field(hs, "IntendedCooldown");
        if (ic && ic->kind == TR_CK_KIND_I32)
            ic->u.i32 = 9;
        /* Player.cs 29699-29713. */
        if (p->head == 99 && p->body == 65 && p->legs == 54)
            p->turtle_armor = 1;
        if (p->head == 162 && p->body == 170 && p->legs == 105)
            p->spider_armor = 1;
        apply_armor_sound_and_dust_changes(p);
        if (p->legs == 140 && ic && ic->kind == TR_CK_KIND_I32)
            ic->u.i32 = 6;
    }
    /* Player.cs 29712-29716. */
    if (form_flag) {
        p->face = -1;
        p->face_flower = -1;
        p->face_head = -1;
    }
    /* Player.cs 29722-29734: face equips over a helmet (ArmorIDs.cs 42,
     * 1251, 1257, 1277). */
    if (p->head > 0 && p->face > 0) {
        if (p->face == 2 || p->face == 3 || p->face == 4 || p->face == 19) {
            p->head = -1;
            p->face_head = -1;
        } else if (p->face != 5) {
            p->face = -1;
        }
    }
    if (p->head > 0 && p->face_head > 0 && head_uses_alt_face_head_draw(p->head)) {
        int32_t b3 = p->face_head == 12 ? 17 : p->face_head == 10 ? 15
            : p->face_head == 13 ? 18 : p->face_head == 11 ? 16 : -1;
        if (b3 > 0)
            p->face_head = b3;
    }
    if (p->webbed || p->frozen || p->stoned
        || (sim->world.game_paused && !sim->world.game_menu))
        return TR_TICK_OK;
    if (!p->is_display_doll_or_inanimate) {
        rc = player_frame_armor_dust(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Player.cs:29873-29877, ShouldDrawFootball 29520. */
    p->drawing_football = 0;
    if (p->has_football && !p->pulley && !p->composite_back_arm.enabled
        && !(it->type == 4743 && p->item_animation > 0)) {
        /* SetCompositeArmBack(true, Full, PI / 10 * direction * -1). */
        p->composite_back_arm.enabled = 1;
        p->composite_back_arm.stretch = 0;
        p->composite_back_arm.rotation = 3.14159274f / 10.0f * (float)p->direction * -1.0f;
        p->drawing_football = 1;
    }
    /* Item.GetDrawHitbox has no state writes. CanVisuallyHoldItem. */
    flag3 = it->hold_style != 4 || !p->pulley;
    flag4 = it->use_style != 14;
    if (p->mount.active) {
        /* Player.cs:29875. Mount.UpdateFrame and flight/landing in mount.c;
         * the type-0 flight dust fails closed there. */
        p->leg_frame_counter = 0.0;
        p->leg_frame.y = lh * 6;
        if (p->mount.type == 23 || p->mount.type == 45 || p->mount.type == 48)
            p->leg_frame.y = 0;
        if (p->mount.type == 0 && p->velocity.y != 0.0f && p->mount.fly_time > 0
            && p->jump == 0 && p->control_jump && !tr_mount_can_hover(p)) {
            /* Rudolph flight dust. Player.cs 29887-29926. */
            float cxm = p->position.x + (float)(p->width / 2);
            float offs[2];
            int di;
            offs[0] = p->direction > 0 ? -22.0f : -32.0f;
            offs[1] = p->direction > 0 ? 12.0f : 2.0f;
            for (di = 0; di < 2; di++) {
                if (tr_rng_next_max(&sim->main_rand, 4, 29888u) == 0) {
                    int32_t ds = 6000;
                    rc = tr_npc_dust_new(sim, cxm + offs[di], p->position.y + (float)p->height - 6.0f,
                                         20, 10, 64, p->velocity.x * 0.25f, p->velocity.y * 0.25f,
                                         255, 0, 0, 0, 0, 1.0f, &ds);
                    if (rc != TR_TICK_OK)
                        return rc;
                    TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f));
                    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
                }
            }
        }
        rc = tr_mount_update_frame(sim, p->who_am_i);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (p->legs != 140) {
        if (p->swim_time > 0) {
            p->leg_frame_counter += 2.0;
            while (p->leg_frame_counter > 8.0) {
                p->leg_frame_counter -= 8.0;
                p->leg_frame.y += lh;
            }
            if (p->leg_frame.y < lh * 7)
                p->leg_frame.y = lh * 19;
            else if (p->leg_frame.y > lh * 19)
                p->leg_frame.y = lh * 7;
        } else if (p->velocity.y != 0.0f || p->grappling[0] > -1) {
            p->leg_frame_counter = 0.0;
            p->leg_frame.y = lh * 5;
            if ((p->wings == 22 || p->wings == 28 || p->wings == 45)
                && always_animated_wings(p))
                p->leg_frame.y = 0; /* Player.cs:29959-29960 */
        } else if (p->velocity.x != 0.0f) {
            if ((p->slippy || p->slippy2 || p->wind_pushed) && !p->control_left
                && !p->control_right) {
                p->leg_frame_counter = 0.0;
                p->leg_frame.y = 0;
            } else {
                p->leg_frame_counter += (double)fabsf(p->velocity.x) * 1.3;
                while (p->leg_frame_counter > 8.0) {
                    p->leg_frame_counter -= 8.0;
                    p->leg_frame.y += lh;
                }
                if (p->leg_frame.y < lh * 7)
                    p->leg_frame.y = lh * 19;
                else if (p->leg_frame.y > lh * 19)
                    p->leg_frame.y = lh * 7;
            }
        } else {
            p->leg_frame_counter = 0.0;
            p->leg_frame.y = 0;
        }
    }
    if (p->carpet_frame >= 0) {
        p->leg_frame_counter = 0.0;
        p->leg_frame.y = 0;
    }
    if (sand_storm(p)) {
        /* Player.cs 30001-30020 */
        if (p->grappling[0] >= 0)
            p->sand_storm_logic_enabled = 0;
        if (p->misc_counter % 4 == 0 && p->item_animation == 0) {
            rc = tr_player_change_dir(sim, p, p->direction * -1);
            if (rc != TR_TICK_OK)
                return rc;
            if (it->hold_style == 2) {
                float cx = p->position.x + (float)p->width * 0.5f;
                if (it->type == 946 || it->type == 4707)
                    p->item_location.x = cx - (float)(16 * p->direction);
                if (it->type == 186) {
                    p->item_location.x = cx + (float)(6 * p->direction);
                    p->item_rotation = 0.79f * (float)(-p->direction);
                }
            }
        }
        p->leg_frame_counter = 0.0;
        p->leg_frame.y = 0;
    } else if (p->item_animation > 0 && it->use_style != 10 && flag4) {
        int32_t us = it->use_style;
        double ia = (double)p->item_animation;
        double im = (double)p->item_animation_max;
        if (us == 1 || it->type == 0) {
            if (ia < im * 0.333)
                p->body_frame.y = bh * 3;
            else if (ia < im * 0.666)
                p->body_frame.y = bh * 2;
            else
                p->body_frame.y = bh;
        } else if (us == 7) {
            p->body_frame.y = ia > im * 0.5 ? bh * 3 : bh * 2;
        } else if (us == 2) {
            p->body_frame.y = bh * 3;
        } else if (us == 11) {
            if (ia > im * 0.5)
                p->body_frame.y = bh * 4;
            else if (ia > im * 0.15)
                p->body_frame.y = bh * 3;
            else
                p->body_frame.y = bh * 2;
        } else if (us == 9) {
            p->body_frame.y = 0;
        } else if (us == 6) {
            float num19 = 1.0f - (float)p->item_animation / (float)p->item_animation_max;
            num19 *= 6.0f;
            if (num19 > 1.0f)
                num19 = 1.0f;
            p->body_frame.y = num19 >= 0.5f ? bh * 3 : bh * 2;
        } else if (us == 3) {
            p->body_frame.y = bh * 3;
        } else if (us == 4) {
            p->body_frame.y = bh * 2;
        } else if (us == 8) {
            p->body_frame.y = 0;
        } else if (us == 12) {
            p->body_frame.y = bh * 3;
        } else if (us == 13) {
            if (ia < im * 0.333)
                p->body_frame.y = bh * 3;
            else if (ia < im * 0.666)
                p->body_frame.y = bh * 2;
            else
                p->body_frame.y = bh;
        } else if (us == 5) {
            if (it->type == 281 || it->type == 986) {
                p->body_frame.y = bh * 2;
            } else {
                float num20 = p->item_rotation * (float)p->direction;
                p->body_frame.y = bh * 3;
                if ((double)num20 < -0.75) {
                    p->body_frame.y = bh * 2;
                    if (p->grav_dir == -1.0f)
                        p->body_frame.y = bh * 4;
                }
                if ((double)num20 > 0.6) {
                    p->body_frame.y = bh * 4;
                    if (p->grav_dir == -1.0f)
                        p->body_frame.y = bh * 2;
                }
            }
        }
    } else if (p->pulley) {
        p->body_frame.y = p->pulley_dir == 2 ? bh : bh * 2;
    } else if (flag3 && it->hold_style == 1
               && (!p->wet || !it->no_wet
                   || tr_item_sets_water_torches(tr_player_biome_torch_hold_style(sim, p, it->type)))
               && (!p->happy_fun_torch_time || it->create_tile != 4)) {
        /* Player.cs:30111. */
        p->body_frame.y = bh * 3;
    } else if (flag3 && it->hold_style == 2 && (!p->wet || !it->no_wet)) {
        p->body_frame.y = bh * 2;
    } else if (flag3 && it->hold_style == 3) {
        p->body_frame.y = bh * 3;
    } else if (flag3 && it->hold_style == 5) {
        p->body_frame.y = bh * 3;
    } else if (flag3 && it->hold_style == 7) {
        p->body_frame.y = bh * 11;
    } else if (flag3 && it->hold_style == 4 && p->velocity.y == 0.0f && p->grav_dir == 1.0f) {
        p->body_frame.y = 0;
    } else if (p->shield_raised) {
        p->body_frame.y = bh * 10;
    } else if (p->mount.active) {
        p->body_frame_counter = 0.0;
        p->body_frame.y = bh * tr_mount_body_frame(p);
    } else if (p->grappling[0] >= 0) {
        /* Player.cs 30141-30169. */
        float vx0 = p->position.x + (float)p->width * 0.5f;
        float vy0 = p->position.y + (float)p->height * 0.5f;
        float num21 = 0.0f;
        float num22 = 0.0f;
        int32_t m;
        p->sand_storm_logic_enabled = 0; /* sandStorm = false Player.cs:726 */
        rc = cancel_all_jump_visual_effects(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        for (m = 0; m < p->grap_count; m++) {
            int32_t gi = p->grappling[m];
            const tr_tick_projectile_t *g;
            if (gi < 0 || gi >= sim->projectile_count || gi >= TR_TICK_SIM_PROJECTILE_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "grappling[%d] = %d", (int)m, (int)gi);
            g = &sim->projectiles[gi];
            num21 += g->position.x + (float)(g->width / 2);
            num22 += g->position.y + (float)(g->height / 2);
        }
        num21 /= (float)p->grap_count;
        num22 /= (float)p->grap_count;
        num21 -= vx0;
        num22 -= vy0;
        if (num22 < 0.0f && fabsf(num22) > fabsf(num21)) {
            p->body_frame.y = bh * 2;
            if (p->grav_dir == -1.0f)
                p->body_frame.y = bh * 4;
        } else if (num22 > 0.0f && fabsf(num22) > fabsf(num21)) {
            p->body_frame.y = bh * 4;
            if (p->grav_dir == -1.0f)
                p->body_frame.y = bh * 2;
        } else {
            p->body_frame.y = bh * 3;
        }
    } else if (p->wet && p->can_float_in_water && !p->control_down) {
        p->body_frame.y = bh * 10;
    } else if (p->swim_time > 0) {
        if (p->swim_time > 20)
            p->body_frame.y = 0;
        else if (p->swim_time > 10)
            p->body_frame.y = bh * 5;
        else
            p->body_frame.y = 0;
    } else if (p->velocity.y != 0.0f) {
        if (p->sliding)
            p->body_frame.y = bh * 3;
        else if (sand_storm(p) || p->carpet_frame >= 0)
            p->body_frame.y = bh * 6;
        else if (p->eoc_dash > 0)
            p->body_frame.y = bh * 6;
        else if (p->wings > 0) {
            if (p->wings == 22 || p->wings == 28 || p->wings == 45)
                p->body_frame.y = 0;
            else if (p->velocity.y > 0.0f)
                p->body_frame.y = p->control_jump ? bh * 6 : bh * 5;
            else
                p->body_frame.y = bh * 6;
        } else {
            p->body_frame.y = bh * 5;
        }
        p->body_frame_counter = 0.0;
    } else if (p->velocity.x != 0.0f) {
        if (p->legs == 140) {
            /* Player.cs:30211-30221. */
            p->body_frame_counter += (double)(fabsf(p->velocity.x) * 0.5f);
            while (p->body_frame_counter > 8.0) {
                p->body_frame_counter -= 8.0;
                p->body_frame.y += bh;
            }
            if (p->body_frame.y < bh * 7)
                p->body_frame.y = bh * 19;
            else if (p->body_frame.y > bh * 19)
                p->body_frame.y = bh * 7;
        } else {
            p->body_frame_counter += (double)fabsf(p->velocity.x) * 1.5;
            p->body_frame.y = p->leg_frame.y;
        }
    } else {
        p->body_frame_counter = 0.0;
        p->body_frame.y = 0;
    }
    if (p->legs == 140) {
        /* Player.cs:30244-30253. */
        int32_t num23 = bh != 0 ? p->body_frame.y / bh : 0;
        p->leg_frame_counter = 0.0;
        p->leg_frame.y = lh * (p->velocity.y != 0.0f ? 1 : 0);
        if (num23 >= 0 && num23 < 20 && sim->world.offsets_player_headgear[num23].y == 0.0f)
            p->leg_frame.y = lh * 7;
        if (p->wings == 22 || p->wings == 28)
            p->leg_frame.y = 0;
    }
    if (p->legs == 217 && (p->sitting.is_sitting || p->sleeping.is_sleeping)) {
        p->leg_frame_counter = 0.0;
        p->leg_frame.y = lh * 5;
    }
    return TR_TICK_OK;
}

static void ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_field(obj, name);
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static void ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_field(obj, name);
    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = v;
}

static void ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_field(obj, name);
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void update_advanced_shadows(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.UpdateAdvancedShadows Player.cs:3009. _advancedShadows[] is an
     * unbound EntityShadowInfo array on the checkpoint tree. */
    tr_ck_value_t *arr;
    p->available_advanced_shadows_count++;
    if (p->available_advanced_shadows_count > 60)
        p->available_advanced_shadows_count = 60;
    if (++p->last_added_avanced_shadow >= 60)
        p->last_added_avanced_shadow = 0;
    arr = ck_field(ck_player(sim, p->who_am_i), "_advancedShadows");
    if (arr && arr->kind == TR_CK_KIND_ARRAY && arr->u.seq.items
        && p->last_added_avanced_shadow < arr->n) {
        /* EntityShadowInfo.CopyPlayer EntityShadowInfo.cs:19. */
        tr_ck_value_t *e = &arr->u.seq.items[p->last_added_avanced_shadow];
        ck_set_vec2(e, "Position", p->position.x, p->position.y);
        ck_set_f32(e, "Rotation", p->full_rotation);
        ck_set_vec2(e, "Origin", p->full_rotation_origin.x, p->full_rotation_origin.y);
        ck_set_i32(e, "Direction", p->direction);
        ck_set_i32(e, "GravityDirection", tr_f32_to_i32(p->grav_dir));
        if (p->body_frame.h != 0)
            ck_set_i32(e, "BodyFrameIndex", p->body_frame.y / p->body_frame.h);
    }
}


/* ---- DoorOpeningHelper (Player.cs:20494) -------------------------------- */


/* Build-once table from static data: a constant field-name list. */
static const char *g_door_names[1] = { "tileCoordsForToggling" };
static const char k_door_type[] =
    "Terraria.GameContent.DoorOpeningHelper+DoorOpenCloseTogglingInfo";

typedef struct {
    int32_t x, y, w, h;
} puf_rect_t;

static int prect_intersects(puf_rect_t a, puf_rect_t b)
{
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static puf_rect_t player_hitbox(const tr_tick_player_t *p)
{
    puf_rect_t r;
    r.x = tr_f32_to_i32(p->position.x);
    r.y = tr_f32_to_i32(p->position.y);
    r.w = p->width;
    r.h = p->height;
    return r;
}

static int door_list(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_ck_value_t **list,
                     tr_ck_value_t **time)
{
    puf_vals_t *vpool = puf_vals(sim);
    tr_ck_value_t *helper = ck_field(ck_player(sim, p->who_am_i), "doorHelper");
    *list = ck_field(helper, "_ongoingOpenDoors");
    *time = ck_field(helper, "_timeWeCanOpenDoorsUsingVelocityAlone");
    if (!*list || (*list)->kind != TR_CK_KIND_LIST || !*time || (*time)->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "player.doorHelper missing DoorOpeningHelper.cs:186");
    if (!vpool)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "player value pool");
    /* Own the item storage so entries can be appended. */
    if ((*list)->n > 0 && (*list)->u.seq.items != vpool->door_items) {
        int32_t k;
        if ((*list)->n > TR_PUF_DOOR_CAP)
            return fail_line(sim, "doorHelper list overflow DoorOpeningHelper.cs:186");
        for (k = 0; k < (*list)->n; k++) {
            tr_ck_value_t *src = ck_field(&(*list)->u.seq.items[k], "tileCoordsForToggling");
            if (!src || src->kind != TR_CK_KIND_POINT)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "doorHelper entry");
            vpool->door_fields[k] = *src;
        }
    }
    if ((*list)->n == 0 || (*list)->u.seq.items != vpool->door_items) {
        int32_t k;
        for (k = 0; k < TR_PUF_DOOR_CAP; k++) {
            vpool->door_items[k].kind = TR_CK_KIND_OBJECT;
            vpool->door_items[k].n = 1;
            vpool->door_items[k].u.object.type_name = k_door_type;
            vpool->door_items[k].u.object.type_len = (int32_t)(sizeof(k_door_type) - 1);
            vpool->door_items[k].u.object.names = g_door_names;
            vpool->door_items[k].u.object.fields = &vpool->door_fields[k];
        }
        (*list)->u.seq.items = vpool->door_items;
    }
    return TR_TICK_OK;
}

static int door_try_open(tr_tick_sim_t *sim, int32_t tx, int32_t ty, int32_t dir,
                         int32_t grav, puf_rect_t hit, int *opened)
{
    /* CommonDoorOpeningInfoProvider.TryOpenDoor DoorOpeningHelper.cs 68-107. */
    puf_rect_t r;
    int ok = 0;
    int rc;
    *opened = 0;
    r.x = tx * 16;
    r.y = ty * 16;
    r.w = 16;
    r.h = 48;
    if (grav == 1) {
        r.h += 16;
    } else if (grav == -1) {
        r.y -= 16;
        r.h += 16;
    }
    if (!prect_intersects(r, hit))
        return TR_TICK_OK;
    if (hit.y < r.y || hit.y + hit.h > r.y + r.h)
        return TR_TICK_OK;
    rc = tr_world_open_door(sim, tx, ty, dir, &ok);
    if (rc != TR_TICK_OK)
        return rc;
    if (t_type(sim, tx, ty) != 10) {
        *opened = 1;
        return TR_TICK_OK;
    }
    rc = tr_world_open_door(sim, tx, ty, -dir, &ok);
    if (rc != TR_TICK_OK)
        return rc;
    if (t_type(sim, tx, ty) != 10)
        *opened = 1;
    return TR_TICK_OK;
}

int tr_player_door_helper_update(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    puf_vals_t *vpool = puf_vals(sim);
    /* DoorOpeningHelper.Update DoorOpeningHelper.cs 224-232. PreferenceSettings
     * is EnabledForEverything (ShouldTryOpeningDoors DoorOpeningHelper.cs 234-244);
     * GetPlayerInfoForClosingDoor DoorOpeningHelper.cs 271-276 is the hitbox. */
    tr_ck_value_t *list;
    tr_ck_value_t *timev;
    puf_rect_t hb;
    int32_t k;
    int rc;

    if (!vpool)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "player value pool");
    if (!sim->ck || !sim->ck->world_owned)
        return TR_TICK_OK;
    rc = door_list(sim, p, &list, &timev);
    if (rc != TR_TICK_OK)
        return rc;
    hb = player_hitbox(p);
    /* LookForDoorsToClose DoorOpeningHelper.cs 261-269, CommonDoorOpeningInfoProvider.TryCloseDoor 109-141. */
    for (k = list->n - 1; k >= 0; k--) {
        int32_t tx = vpool->door_fields[k].u.point.x;
        int32_t ty = vpool->door_fields[k].u.point.y;
        int remove = 0;
        /* The entry's handler is not in the checkpoint (only
         * tileCoordsForToggling); a tall gate entry is one on 388/389. */
        if (t_active(sim, tx, ty) && (t_type(sim, tx, ty) == 388 || t_type(sim, tx, ty) == 389)) {
            /* TallGateOpeningInfoProvider.TryCloseDoor DoorOpeningHelper.cs 185-207. */
            if (t_type(sim, tx, ty) != 389) {
                remove = 1;
            } else {
                puf_rect_t v;
                int32_t ix0, iy0, ix1, iy1;
                v.x = tx * 16 - 1;
                v.y = ty * 16;
                v.w = 18;
                v.h = 80;
                ix0 = v.x > hb.x ? v.x : hb.x;
                iy0 = v.y > hb.y ? v.y : hb.y;
                ix1 = (v.x + v.w) < (hb.x + hb.w) ? (v.x + v.w) : (hb.x + hb.w);
                iy1 = (v.y + v.h) < (hb.y + hb.h) ? (v.y + v.h) : (hb.y + hb.h);
                if (!(ix1 > ix0 && iy1 > iy0)) {
                    int sh = 0;
                    rc = tr_world_shift_tall_gate(sim, tx, ty, 1, 0, &sh);
                    if (rc != TR_TICK_OK)
                        return rc;
                    remove = 1; /* ClosedDoor or FailedToCloseDoor: both != 0 */
                }
            }
        } else if (!t_active(sim, tx, ty) || t_type(sim, tx, ty) == 10) {
            remove = 1;
        } else if (t_type(sim, tx, ty) != 11) {
            return fail_line(sim, "doorHelper door entry not a door DoorOpeningHelper.cs:114");
        } else {
            puf_rect_t v;
            int32_t num = t_frame_x(sim, tx, ty) % 72 / 18;
            int32_t ix0;
            int32_t iy0;
            int32_t ix1;
            int32_t iy1;
            v.x = tx * 16;
            v.y = ty * 16;
            v.w = 16;
            v.h = 48;
            if (num == 1)
                v.x -= 16;
            else if (num == 2)
                v.x += 16;
            v.x -= 1;
            v.w += 2;
            /* Rectangle.Intersect: empty unless the boxes overlap. */
            ix0 = v.x > hb.x ? v.x : hb.x;
            iy0 = v.y > hb.y ? v.y : hb.y;
            ix1 = (v.x + v.w) < (hb.x + hb.w) ? (v.x + v.w) : (hb.x + hb.w);
            iy1 = (v.y + v.h) < (hb.y + hb.h) ? (v.y + v.h) : (hb.y + hb.h);
            if (!(ix1 > ix0 && iy1 > iy0)) {
                int closed = 0;
                rc = tr_world_close_door(sim, tx, ty, 0, &closed);
                if (rc != TR_TICK_OK)
                    return rc;
                remove = 1;
            }
        }
        if (remove) {
            int32_t m;
            for (m = k; m + 1 < list->n; m++)
                vpool->door_fields[m] = vpool->door_fields[m + 1];
            list->n--;
        }
    }
    /* LookForDoorsToOpen DoorOpeningHelper.cs 278-292,
     * GetPlayerInfoForOpeningDoor DoorOpeningHelper.cs 294-324,
     * TryGetHandler DoorOpeningHelper.cs 335-351,
     * TryAutoOpeningDoor 326-333, TryGetHandler 335-351. */
    {
        int32_t num = (p->control_right ? 1 : 0) - (p->control_left ? 1 : 0);
        int32_t grav = tr_f32_to_i32(p->grav_dir);
        puf_rect_t hit = hb;
        float num2 = p->velocity.x;
        float value;
        int32_t num3;
        puf_rect_t h2;
        int32_t ux0;
        int32_t uy0;
        int32_t ux1;
        int32_t uy1;
        int32_t px0;
        int32_t py0;
        int32_t px1;
        int32_t py1;
        int32_t i;
        int32_t j;
        hit.y += 1;
        hit.h -= 2;
        if (num == 0 && timev->u.i32 == 0)
            num2 = 0.0f;
        value = (float)num + num2;
        num3 = (value > 0.0f ? 1 : (value < 0.0f ? -1 : 0))
            * tr_f64_to_i32(ceil((double)fabsf(value)));
        hit.x += num3;
        if (num == 0)
            num = value > 0.0f ? 1 : (value < 0.0f ? -1 : 0);
        if (!(num == 0 && p->velocity.x == 0.0f)) {
            h2 = hb;
            h2.x += num3;
            ux0 = hb.x < h2.x ? hb.x : h2.x;
            uy0 = hb.y < h2.y ? hb.y : h2.y;
            ux1 = (hb.x + hb.w) > (h2.x + h2.w) ? (hb.x + hb.w) : (h2.x + h2.w);
            uy1 = (hb.y + hb.h) > (h2.y + h2.h) ? (hb.y + hb.h) : (h2.y + h2.h);
            /* TopLeft / BottomRight ToTileCoordinates. */
            px0 = tr_f32_to_i32((float)ux0 / 16.0f);
            py0 = tr_f32_to_i32((float)uy0 / 16.0f);
            px1 = tr_f32_to_i32((float)ux1 / 16.0f);
            py1 = tr_f32_to_i32((float)uy1 / 16.0f);
            for (i = px0; i <= px1; i++) {
                for (j = py0; j <= py1; j++) {
                    int32_t type;
                    int opened = 0;
                    int32_t ty;
                    if (!tr_worldgen_in_world(i, j, 3, sim->world.max_tiles_x,
                                              sim->world.max_tiles_y))
                        continue;
                    type = t_type(sim, i, j);
                    if (type == 388) {
                        /* TallGateOpeningInfoProvider ProvideInfo / TryOpenDoor
                         * DoorOpeningHelper.cs 145-183: a 16x80 box, then
                         * ShiftTallGate(closing: false). */
                        puf_rect_t r;
                        ty = j - t_frame_y(sim, i, j) % 90 / 18;
                        r.x = i * 16;
                        r.y = ty * 16;
                        r.w = 16;
                        r.h = 80;
                        if (grav == 1) {
                            r.h += 16;
                        } else if (grav == -1) {
                            r.y -= 16;
                            r.h += 16;
                        }
                        if (prect_intersects(r, hit) && !(hit.y < r.y || hit.y + hit.h > r.y + r.h)) {
                            rc = tr_world_shift_tall_gate(sim, i, ty, 0, 0, &opened);
                            if (rc != TR_TICK_OK)
                                return rc;
                        }
                    } else if (type == 10) {
                        ty = j - t_frame_y(sim, i, j) % 54 / 18;
                        rc = door_try_open(sim, i, ty, num, grav, hit, &opened);
                    } else {
                        continue;
                    }
                    if (rc != TR_TICK_OK)
                        return rc;
                    if (opened) {
                        if (list->n >= TR_PUF_DOOR_CAP)
                            return fail_line(sim, "doorHelper list overflow DoorOpeningHelper.cs:327");
                        memset(&vpool->door_fields[list->n], 0, sizeof(vpool->door_fields[0]));
                        vpool->door_fields[list->n].kind = TR_CK_KIND_POINT;
                        vpool->door_fields[list->n].u.point.x = i;
                        vpool->door_fields[list->n].u.point.y = ty;
                        list->n++;
                    }
                }
            }
        }
    }
    if (timev->u.i32 > 0)
        timev->u.i32--;
    return TR_TICK_OK;
}

/* ---- the composed tail --------------------------------------------------- */

/* LucyAxeMessage statics (GameContent/LucyAxeMessage.cs 24-25): the seven
 * message cooldowns and _variation. Outside the checkpoint; a cold tape
 * starts with the class defaults (all 0) because the tape path neither
 * restores them nor runs Hooks_OnEnterWorld. Per sim, tr_tick_sim_pool id 50. */
enum { TR_PF_POOL_LUCY = 50 };
typedef struct {
    int32_t cooldown[7];
    uint8_t variation;
} lucy_state_t;

static lucy_state_t *lucy_state(tr_tick_sim_t *sim)
{
    return (lucy_state_t *)tr_tick_sim_pool(sim, TR_PF_POOL_LUCY, sizeof(lucy_state_t));
}

size_t tr_player_lucy_aux_text(const tr_tick_sim_t *sim, char *out, size_t cap)
{
    /* Oracle 0133 aux "lucyAxe": "c=" + each cooldown + "," then ";v=" +
     * _variation. A pool not yet allocated holds the class defaults. */
    const lucy_state_t *ls = NULL;
    size_t o = 0;
    int k;
    int n;

    if (sim && sim->pool_ptr[TR_PF_POOL_LUCY]
        && sim->pool_size[TR_PF_POOL_LUCY] == sizeof(lucy_state_t))
        ls = (const lucy_state_t *)sim->pool_ptr[TR_PF_POOL_LUCY];
    n = snprintf(out, cap, "c=");
    if (n < 0 || (size_t)n >= cap)
        return 0;
    o = (size_t)n;
    for (k = 0; k < 7; k++) {
        n = snprintf(out + o, cap - o, "%d,", ls ? (int)ls->cooldown[k] : 0);
        if (n < 0 || (size_t)n >= cap - o)
            return 0;
        o += (size_t)n;
    }
    n = snprintf(out + o, cap - o, ";v=%d", ls ? (int)ls->variation : 0);
    if (n < 0 || (size_t)n >= cap - o)
        return 0;
    return o + (size_t)n;
}

void tr_player_lucy_sim_reset(tr_tick_sim_t *sim)
{
    lucy_state_t *ls = sim ? lucy_state(sim) : NULL;

    if (ls)
        memset(ls, 0, sizeof(*ls));
}

int tr_player_lucy_update_cooldowns(tr_tick_sim_t *sim)
{
    /* LucyAxeMessage.UpdateMessageCooldowns (LucyAxeMessage.cs 59-64), from
     * Main.DoUpdate (Main.cs 14872) before DoUpdateInWorld. TerraRL_Headless
     * is never set in tape recordings. */
    lucy_state_t *ls = lucy_state(sim);
    int32_t k;

    if (!ls)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "LucyAxeMessage pool");
    for (k = 0; k < 7; k++) {
        if (ls->cooldown[k] > 0)
            ls->cooldown[k]--;
    }
    return TR_TICK_OK;
}

static int lucy_spawn_emote_bubble(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* SpawnEmoteBubble: EmoteBubble.MakeLocalPlayerEmote(149) then
     * CheckForNPCsToReactToEmoteBubble (EmoteBubble.cs). The bubble itself
     * is drawing state. */
    tr_collision_query_t cq;
    float pcx;
    float pcy;
    int32_t n;

    tr_collision_query_init(&cq, sim->ck ? &sim->ck->world : NULL);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    pcx = p->position.x + (float)(p->width / 2);
    pcy = p->position.y + (float)(p->height / 2);
    for (n = 0; n < 200 && n < sim->npc_count && n < TR_TICK_SIM_NPC_CAP; n++) {
        tr_tick_npc_t *npc = &sim->npcs[n];
        int talk;
        float ncx;
        float ncy;
        float dx;
        float dy;

        if (!npc->active || npc->ai_style != 7 || !npc->town_npc || npc->ai[0] >= 2.0f)
            continue;
        /* Player.CanBeTalkedTo Player.cs 2713: active, !dead, !ShouldNotDraw
         * (invis && itemAnimation == 0 for a real player), stealth == 1. */
        talk = p->active && !p->dead && !(p->invis && p->item_animation == 0)
            && p->stealth == 1.0f;
        ncx = npc->position.x + (float)(npc->width / 2);
        ncy = npc->position.y + (float)(npc->height / 2);
        dx = pcx - ncx;
        dy = pcy - ncy;
        if (!((talk && sqrtf(dx * dx + dy * dy) < 200.0f)
              || !tr_collision_can_hit_line(&cq, ncx, npc->position.y, 0, 0, pcx,
                                            p->position.y, 0, 0)))
            continue;
        npc->ai[0] = 19.0f;
        npc->ai[1] = 220.0f;
        npc->ai[2] = (float)p->who_am_i;
        npc->direction = npc->position.x < p->position.x ? 1 : -1;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_player_lucy_create(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* LucyAxeMessage.Create (LucyAxeMessage.cs 126-139), netMode 0.
     * SpawnPopupText fills Main.popupText (not in the state, no RNG);
     * PlaySound is culled. */
    lucy_state_t *ls = lucy_state(sim);
    int rc;

    if (!ls)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "LucyAxeMessage pool");
    /* GiveIdleMessageCooldown LucyAxeMessage.cs 93-96. */
    ls->cooldown[0] = tr_rng_next_range(&sim->main_rand, 7200, 14400, 95u);
    rc = lucy_spawn_emote_bubble(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    ls->variation++;
    return TR_TICK_OK;
}

int tr_player_lucy_try_with_cooldown(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                     int32_t source)
{
    /* LucyAxeMessage.TryCreatingMessageWithCooldown (LucyAxeMessage.cs
     * 119-124), netMode 0. PutMessageTypeOnCooldown LucyAxeMessage.cs 98. */
    lucy_state_t *ls = lucy_state(sim);

    if (!ls)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "LucyAxeMessage pool");
    if (ls->cooldown[source] > 0)
        return TR_TICK_OK;
    ls->cooldown[source] = 420;
    return tr_player_lucy_create(sim, p);
}

static int lucy_try_playing_idle_message(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* LucyAxeMessage.TryPlayingIdleMessage (LucyAxeMessage.cs 67-74). */
    lucy_state_t *ls = lucy_state(sim);

    if (!ls)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "LucyAxeMessage pool");
    if (ls->cooldown[0] > 0)
        return TR_TICK_OK;
    /* new Vector2(NextFloatDirection() * 7, -2 + NextFloat() * -2): both
     * draws run as arguments. */
    (void)tr_rng_next_double(&sim->main_rand, 72u);
    (void)tr_rng_next_double(&sim->main_rand, 72u);
    return tr_player_lucy_create(sim, p);
}

static int section_pre_input(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t i,
                             int *done)
{
    int rc;
    /* Player.cs:20517 UpdateMinionTarget (inside the myPlayer block). */
    if (i == sim->world.my_player) {
        rc = tr_tick_player_update_minion_target(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->ghost) {
        /* Player.cs:20520-20523: Ghost(); return. */
        rc = tr_player_ghost(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        *done = 1;
        return TR_TICK_OK;
    }
    if (p->dead) {
        /* Player.cs:20524. UpdateDead, ResetProjectileCaches (9973),
         * UpdateProjectileCaches, return. */
        rc = tr_tick_player_update_dead(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
        p->highest_storm_tiger_gem_original_damage = 0;
        p->highest_abigail_counter_original_damage = 0;
        memset(p->owned_projectile_counts, 0, sizeof(p->owned_projectile_counts));
        rc = tr_tick_player_update_projectile_caches(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
        *done = 1;
        return TR_TICK_OK;
    }
    /* TrySpawningFaelings Player.cs:14384. */
    if (!p->was_in_shimmer_zone && zone_shimmer(p) && sim->world.net_mode != 1) {
        rc = tr_npc_spawn_faelings(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->was_in_shimmer_zone = zone_shimmer(p) ? 1 : 0;
    if (i == sim->world.my_player && p->has_lucy_the_axe) {
        rc = lucy_try_playing_idle_message(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Mount.FatigueRecovery Mount.cs:2312. */
    if (p->velocity.y == 0.0f) {
        if (p->mount.fatigue > 2.0f)
            p->mount.fatigue -= 2.0f;
        else
            p->mount.fatigue = 0.0f;
    }
    /* Strip 0081: LuminiteTickHarness.ApplyFilmQuickKeys at Player.cs:20539
     * when the tape uses a quick key. The chat/sign/chest/blockInput guard
     * and the gamepad/cursor checks are false on the tape. */
    if (i == sim->world.my_player && p->is_controlled_by_film && sim->film_quick_keys) {
        if (sim->world.edit_sign || sim->world.edit_chest)
            return fail_line(sim, "ApplyFilmQuickKeys editSign/editChest LuminiteTickHarness.cs");
        if (sim->film_quick_buff_held) {
            rc = tr_tick_player_quick_buff(sim, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->control_quick_heal) {
            if (p->release_quick_heal) {
                rc = tr_tick_player_quick_heal(sim, i);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            p->release_quick_heal = 0;
        } else {
            p->release_quick_heal = 1;
        }
        if (p->control_quick_mana) {
            if (p->release_quick_mana) {
                rc = tr_tick_player_quick_mana(sim, i);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            p->release_quick_mana = 0;
        } else {
            p->release_quick_mana = 1;
        }
        if (p->control_mount) {
            if (p->release_mount) {
                rc = tr_tick_player_quick_mount(sim, i);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            p->release_mount = 0;
        } else {
            p->release_mount = 1;
        }
        if (p->item_animation == 0 && p->item_time == 0 && p->reuse_delay == 0) {
            rc = tr_tick_player_drop_item_check(sim, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* Player.cs:21071. */
        p->release_throw = p->control_throw ? 0 : 1;
    }
    /* Strip 0119: LuminiteTickHarness.ApplyFilmDoubleTap (Player.cs:20543). */
    if (i == sim->world.my_player && p->is_controlled_by_film && sim->film_double_tap) {
        rc = tr_player_double_tap(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Player.cs:20539. isControlledByFilm skips the local input block. */
    if (i == sim->world.my_player && !p->is_controlled_by_film)
        return fail_line(sim, "Player.Update local input block Player.cs:20539");
    return TR_TICK_OK;
}

static int section_targets(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t i)
{
    int rc;
    int32_t tx;
    int32_t ty;
    const tr_tick_item_t *it;

    /* Player.cs:21104-21171 fall damage and fallStart. */
    rc = tr_player_fall(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.cs:21173. */
    if (sim->world.net_mode != 1) {
        /* NPC.BigMimicSummonCheck NPC.cs:58808 returns at once outside
         * hardmode. */
        if (p->chest == -1 && p->last_chest >= 0 && sim->world.hard_mode) {
            /* Player.cs:21174-21178 (critters lane). Main.chest[lastChest]
             * non-null is the chest_find hit inside the check. */
            int32_t cx = 0, cy = 0;
            int summon = 0;
            if (tr_player_chest_xy(sim, p->last_chest, &cx, &cy)) {
                /* NPC.BigMimicSummonCheck, summon included. */
                rc = tr_player_big_mimic_check(sim, cx, cy, &summon);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (p->last_chest != p->chest && p->chest >= 0) {
            /* Player.cs:21180-21185; ItemSlot.forceClearGlowsOnChest is UI. */
            int32_t cx = 0, cy = 0;
            if (tr_player_chest_xy(sim, p->chest, &cx, &cy)) {
                rc = tr_player_gas_trap_check(sim, cx, cy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        p->last_chest = p->chest;
    }
    if (p->mouse_interface)
        p->delay_use_item = 1;
    /* Player.cs:21193. */
    tx = tr_f32_to_i32(((float)sim->world.mouse_x + sim->world.screen_position.x) / 16.0f);
    ty = tr_f32_to_i32(((float)sim->world.mouse_y + sim->world.screen_position.y) / 16.0f);
    if (p->grav_dir == -1.0f)
        ty = tr_f32_to_i32((sim->world.screen_position.y + (float)sim->world.screen_height
                            - (float)sim->world.mouse_y) / 16.0f);
    if (tx >= sim->world.max_tiles_x - 5)
        tx = sim->world.max_tiles_x - 5;
    if (ty >= sim->world.max_tiles_y - 5)
        ty = sim->world.max_tiles_y - 5;
    if (tx < 5)
        tx = 5;
    if (ty < 5)
        ty = 5;
    it = held_item(p);
    if (it->axe > 0 && !t_active(sim, tx, ty) && it->create_wall <= 0
        && (it->hammer <= 0 || it->axe != 0)) {
        if (t_active(sim, tx - 1, ty) && t_type(sim, tx - 1, ty) == 323) {
            if (t_frame_y(sim, tx - 1, ty) > 4)
                tx--;
        } else if (t_active(sim, tx + 1, ty) && t_type(sim, tx + 1, ty) == 323
                   && t_frame_y(sim, tx + 1, ty) < -4) {
            tx++;
        }
    }
    sim->world.player_tile_target_x = tx;
    sim->world.player_tile_target_y = ty;
    /* UpdateNearbyInteractibleProjectilesList Player.cs:19209-19237. */
    if (i == sim->world.my_player) {
        puf_vals_t *vpool = puf_vals(sim);
        tr_ck_value_t *lst = ck_field(ck_player(sim, i), "_projectilesToInteractWith");
        int32_t n = 0;
        if (!vpool)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "player value pool");
        if (sim->had_active_interactible_projectile) {
            float csx = p->position.x + (float)(p->width / 2);
            float csy = p->position.y + (float)(p->height / 2);
            int32_t k;
            for (k = 0; k < 1000 && k < sim->projectile_count; k++) {
                const tr_tick_projectile_t *q = &sim->projectiles[k];
                float qx, qy;
                if (!q->active || q->type < 0 || q->type >= 1022
                    || !tr_proj_sets_is_interactable(q->type))
                    continue;
                /* Rectangle.ClosestPointInRect (Utils.cs 901) on the hitbox. */
                {
                    int32_t rl = (int32_t)q->position.x, rt = (int32_t)q->position.y;
                    int32_t rr = rl + q->width, rb = rt + q->height;
                    qx = csx;
                    qy = csy;
                    if (qx < (float)rl) qx = (float)rl;
                    if (qx > (float)rr) qx = (float)rr;
                    if (qy < (float)rt) qy = (float)rt;
                    if (qy > (float)rb) qy = (float)rb;
                }
                if (!tr_player_in_tile_interaction_range(sim, p, (int32_t)(qx / 16.0f),
                                                         (int32_t)(qy / 16.0f)))
                    continue;
                memset(&vpool->interact_items[n], 0, sizeof(vpool->interact_items[n]));
                vpool->interact_items[n].kind = TR_CK_KIND_I32;
                vpool->interact_items[n].u.i32 = k;
                n++;
            }
        }
        if (lst && (lst->kind == TR_CK_KIND_LIST || lst->kind == TR_CK_KIND_ARRAY)) {
            lst->n = n;
            lst->u.seq.items = n ? vpool->interact_items : NULL;
            if (lst->u.seq.lengths)
                lst->u.seq.lengths[0] = n;
        }
        p->projectiles_to_interact_with = n;
    }
    /* Player.cs 21236-21243: whoAmI == myPlayer && Main.instance.IsActive.
     * IsActive is not in the state; DoUpdate copies it to Main.hasFocus
     * (Main.cs 14709) before the player update, so hasFocus stands in (the
     * focused client frame of strip 0104; false on the dedicated tape). */
    if (i == sim->world.my_player && sim->world.has_focus) {
        /* SmartCursorHelper.SmartCursorLookup SmartCursorHelper.cs 38-42 and
         * Main.SmartCursorIsUsed => SmartCursorWanted (Main.cs 2769-2781,
         * no gamepad / Steam Deck). */
        sim->world.smart_cursor_showing = 0;
        if (sim->world.smart_cursor_wanted_mouse)
            return fail_line(sim, "SmartCursorLookup SmartCursorIsUsed SmartCursorHelper.cs:44");
        /* Player.SmartInteractLookup Player.cs 14762-14775: ClearSmartInteract
         * (Main.cs 41390-41398); without gamepad hints or smart cursor the
         * query system is cleared and nothing is looked up. */
        sim->world.smart_interact_showing_genuine = 0;
        sim->world.smart_interact_showing_fake = 0;
        sim->world.smart_interact_npc = -1;
        sim->world.smart_interact_proj = -1;
        sim->world.smart_interact_tile_coords = 0;
        sim->world.smart_interact_tile_coords_selected = 0;
        /* _smartInteractSys.Clear (SmartInteractSystem.cs 20-26): each
         * provider's ClearSelfAndPrepareForCheck in priority order, potion
         * of return, projectile, NPC, tile (GameContent/ObjectInteractions). */
        sim->world.smart_interact_potion_of_return = 0;
        sim->world.smart_interact_x = -1;
        sim->world.smart_interact_y = -1;
        sim->world.tile_interaction_lx = -1;
        sim->world.tile_interaction_hx = -1;
        sim->world.tile_interaction_ly = -1;
        sim->world.tile_interaction_hy = -1;
    }
    return TR_TICK_OK;
}

static int minecart_hit_npcs(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t i)
{
    /* Player.cs 22903-22957: a cart faster than 4 rams NPCs. */
    float len = (float)sqrt((double)(p->velocity.x * p->velocity.x
                                     + p->velocity.y * p->velocity.y));
    int32_t rx, ry, rw, rh;
    int32_t k;

    if (!p->mount.active || !tr_mount_is_cart(p->mount.type) || len <= 4.0f)
        return TR_TICK_OK;
    rx = (int32_t)p->position.x;
    ry = (int32_t)p->position.y;
    rw = p->width;
    rh = p->height;
    if (p->velocity.x < -1.0f)
        rx -= 15;
    if (p->velocity.x > 1.0f)
        rw += 15;
    if (p->velocity.x < -10.0f)
        rx -= 10;
    if (p->velocity.x > 10.0f)
        rw += 10;
    if (p->velocity.y < -1.0f)
        ry -= 10;
    if (p->velocity.y > 1.0f)
        rh += 10;
    for (k = 0; k < 200 && k < sim->npc_count && k < TR_TICK_SIM_NPC_CAP; k++) {
        tr_tick_npc_t *n = &sim->npcs[k];
        float crit_chance = -1.0e30f;
        int32_t dc;
        int crit;
        float speed;
        int32_t damage;
        float knockback;
        int32_t dir;
        int rc;

        if (!n->active || n->dont_take_damage || n->friendly || n->immune[i] != 0)
            continue;
        /* CanNPCBeHitByPlayerOrPlayerProjectile Player.cs 17359-17366. */
        if (p->dont_hurt_critters && n->type >= 0 && tr_npc_sets_counts_as_critter(n->type))
            continue;
        if (!(rx < (int32_t)n->position.x + n->width && (int32_t)n->position.x < rx + rw
              && ry < (int32_t)n->position.y + n->height && (int32_t)n->position.y < ry + rh))
            continue;
        /* DamageClassLoader.DamageClasses.Select(GetTotalCritChance).Max(). */
        for (dc = 0; dc < 10; dc++) {
            float c = tr_player_total_crit_chance(sim, p, dc);
            if (c > crit_chance)
                crit_chance = c;
        }
        crit = (float)tr_rng_next_range(&sim->main_rand, 1, 101, 22937u) <= crit_chance;
        speed = len / p->max_run_speed;
        /* GetMinecartDamage Player.cs 23828-23874. */
        if (p->mount.type == 13)
            damage = tr_main_damage_var(sim, 15.0f + 30.0f * speed, p->luck, 23862u);
        else
            damage = tr_main_damage_var(sim, 25.0f + 55.0f * speed, p->luck, 23832u);
        /* Player.cs 23865-23866: UsingSuperCart rolls DamageVar again. */
        if (p->mount.should_super_cart)
            damage = tr_main_damage_var(sim, 50.0f + 100.0f * speed, p->luck, 23866u);
        knockback = 10.0f + 40.0f * speed;
        if (sim->world.hard_mode)
            damage = (int32_t)((double)damage * 1.5);
        /* Main.expertMode as hurt.c: the pinned _overrideForExpertMode or
         * getGoodWorld. */
        if (sim->world.override_for_expert_mode || sim->world.get_good_world)
            damage = (int32_t)((double)damage * 1.5);
        dir = p->velocity.x < 0.0f ? -1 : 1;
        if (n->knock_back_resist < 1.0f && n->knock_back_resist > 0.0f)
            knockback /= n->knock_back_resist;
        if (p->who_am_i == sim->world.my_player) {
            rc = tr_player_apply_damage_to_npc(sim, p, k, damage, knockback, dir, crit);
            if (rc != TR_TICK_OK)
                return rc;
        }
        n->immune[i] = 30;
        /* AchievementsHelper.HandleSpecialEvent(9) is presentation. */
    }
    return TR_TICK_OK;
}


/* Player.RocketBootVisuals Player.cs 22447-22548. Shaders are presentation. */
static int rocket_boot_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t num = p->height;
    int i;
    int rc;
    if (p->grav_dir == -1.0f)
        num = 4;
    for (i = 0; i < 2; i++) {
        int32_t num2 = i == 0 ? 2 : -2;
        int32_t rx = i != 0 ? (int32_t)p->position.x + p->width - 4 : (int32_t)p->position.x - 4;
        int32_t ry = (int32_t)p->position.y + num - 10;
        int32_t type = 6, alpha = 100, ds = 6000;
        float scale = 2.5f, num3 = 1.0f;
        float vx = (float)(-num2) - p->velocity.x * 0.3f;
        float vy = 2.0f * p->grav_dir - p->velocity.y * 0.3f;
        float dvx, dvy;
        if (p->direction == -1)
            rx -= 4;
        switch (p->vanity_rocket_boots) {
        case 5:
            type = 6;
            scale = 2.5f;
            break;
        case 1:
            if (p->social_shadow_rocket_boots) {
                type = 27;
                scale = 1.5f;
            }
            break;
        case 3:
            type = 76;
            scale = 1.0f;
            alpha = 20;
            break;
        case 2:
            if (p->fairy_boots) {
                static const int16_t k_fairy[6] = { 61, 61, 61, 242, 64, 63 };
                type = k_fairy[tr_rng_next_max(&sim->main_rand, 6, 22488u)];
                scale = 2.0f;
                alpha = 120;
            } else {
                type = 16;
                scale = 1.5f;
                alpha = 20;
            }
            break;
        case 4: {
            int32_t num4 = tr_rng_next_max(&sim->main_rand, 6, 22505u);
            ry += 2 * (int32_t)p->grav_dir;
            if (num4 == 0 || num4 == 1) {
                /* Color.Lerp(LimeGreen (50,205,50), White, NextFloat * 0.3). */
                float t = (float)tr_rng_next_double(&sim->main_rand, 22508u) * 0.3f;
                float px, py;
                if (t > 1.0f) t = 1.0f;
                rc = tr_npc_dust_new(sim, (float)rx, (float)ry, 8, 8, 278, 0.0f, 0.0f, 100,
                                     (uint8_t)(int32_t)(50.0f + 205.0f * t),
                                     (uint8_t)(int32_t)(205.0f + 50.0f * t),
                                     (uint8_t)(int32_t)(50.0f + 205.0f * t), 255, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 0.66f));
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                if (tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy) != TR_TICK_OK) {
                    dvx = 0.0f;
                    dvy = 0.0f;
                }
                dvx *= 0.25f;
                dvy *= 0.25f;
                dvx -= p->velocity.x * 0.5f;
                dvy -= p->velocity.y * 0.5f;
                dvx += vx * 0.5f;
                dvy += vy * 0.5f;
                TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", dvx, dvy));
                if (tr_npc_dust_get_vec2(sim, ds, "position", &px, &py) == TR_TICK_OK)
                    TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", px + dvx * 4.0f,
                                                py + dvy * 4.0f));
                if (tr_rng_next_max(&sim->main_rand, 5, 22517u) == 0)
                    TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.8f));
                continue;
            }
            type = 107;
            alpha = 100;
            scale = 0.7f;
            num3 = 0.5f;
            break;
        }
        default:
            break;
        }
        rc = tr_npc_dust_new(sim, (float)rx, (float)ry, 8, 8, type, 0.0f, 0.0f, alpha, 0, 0, 0, 0,
                             scale, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy) != TR_TICK_OK) {
            dvx = 0.0f;
            dvy = 0.0f;
        }
        dvx += vx;
        dvy += vy;
        dvx *= num3;
        dvy *= num3;
        switch (p->vanity_rocket_boots) {
        case 5:
        case 1:
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            break;
        case 2:
            dvx *= 0.1f;
            dvy *= 0.1f;
            break;
        case 3:
            dvx *= 0.05f;
            dvy *= 0.05f;
            dvy += 0.15f;
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
            if (tr_rng_next_max(&sim->main_rand, 2, 22537u) == 0) {
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 1.75f));
            }
            break;
        default:
            break;
        }
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", dvx, dvy));
        if (p->fairy_boots) {
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1));
        }
    }
    return TR_TICK_OK;
}

static float yz_rgb_hue(tr_tick_color_t c)
{
    /* Main.rgbToHsl(c).X Main.cs:41290 (as wings.c). */
    float r = (float)(int)c.r / 255.0f;
    float g = (float)(int)c.g / 255.0f;
    float b = (float)(int)c.b / 255.0f;
    float mx = r > g ? r : g;
    float mn = r < g ? r : g;
    float h = 0.0f;
    float d;
    mx = mx > b ? mx : b;
    mn = mn < b ? mn : b;
    if (mx == mn)
        return 0.0f;
    d = mx - mn;
    if (mx == r)
        h = (g - b) / d + (float)(g < b ? 6 : 0);
    if (mx == g)
        h = (b - r) / d + 2.0f;
    if (mx == b)
        h = (r - g) / d + 4.0f;
    return h / 6.0f;
}

static int yoraiz0r_eye(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.Yoraiz0rEye Player.cs:10158. */
    int32_t num = p->body_frame.y / 56;
    tr_tick_vec2_t hg;
    float v2x;
    float v2y;
    float y;
    float v3x;
    float v3y;
    float v4x;
    float v4y;
    float v5x = 0.0f;
    float v5y = 0.0f;
    float v6x;
    float v6y;
    float v7x;
    float v7y;
    float num4 = 1.0f;
    float dist;
    float dx;
    float dy;
    int32_t num5;
    float num6;
    float cx;
    float cy;
    float mcx;
    float mcy;
    if (num >= 20)
        num = 0;
    hg = sim->world.offsets_player_headgear[num];
    /* vector *= Directions; vector2 = (width / 2, height / 2) + vector
     * + (MountedCenter - Center) (Player.cs 10166). */
    v2x = (float)(p->width / 2) + hg.x * (float)p->direction;
    v2y = (float)(p->height / 2) + hg.y * p->grav_dir;
    TR_TRY(tr_player_mounted_center(sim, p, &mcx, &mcy));
    v2x += mcx - (p->position.x + (float)(p->width / 2));
    v2y += mcy - (p->position.y + (float)(p->height / 2));
    if (p->sitting.is_sitting) {
        /* GetSittingOffsetInfo PlayerSittingHelper.cs 16-28. */
        float seat = -4.0f + (float)(int32_t)p->sitting.offset_for_seat.y;
        v2x += (float)(p->sitting.sitting_index * p->direction * 8)
            + p->sitting.offset_for_seat.x * (float)p->direction;
        v2y += (float)p->sitting.sitting_index * p->grav_dir * -4.0f
            + p->sitting.offset_for_seat.y * p->grav_dir + seat;
    }
    if (p->face == 19)
        v2y -= 5.0f * p->grav_dir;
    if (p->head == 276)
        v2x += 2.5f * (float)p->direction;
    if (p->mount.active && p->mount.type == 52) {
        v2x += 14.0f * (float)p->direction;
        v2y -= 2.0f * p->grav_dir;
    }
    y = -11.5f * p->grav_dir;
    v3x = (float)(3 * p->direction - (p->direction == 1 ? 1 : 0)) + 0.0f * p->gfx_off_y + v2x;
    v3y = y + 1.0f * p->gfx_off_y + v2y;
    v4x = (float)(3 * p->shadow_direction[1] - (p->direction == 1 ? 1 : 0)) + v2x;
    v4y = y + v2y;
    if (p->mount.active && tr_mount_is_cart(p->mount.type)) {
        /* Cart lean Player.cs 10183-10191. */
        int32_t sd = p->velocity.x > 0.0f ? 1 : (p->velocity.x < 0.0f ? -1 : 0);
        float k = p->full_rotation / (3.14159274f / 4.0f);
        float ak = fabsf(k);
        if (sd == 0)
            sd = p->direction;
        v5x = -8.0f * k;  /* MathHelper.Lerp(0, -8, k) */
        v5y = 2.0f * ak;  /* MathHelper.Lerp(0, 2, |k|) */
        dx = v5x;
        dy = v5y;
        v5x = dx * (float)cos((double)p->full_rotation)
              - dy * (float)sin((double)p->full_rotation);
        v5y = dx * (float)sin((double)p->full_rotation)
              + dy * (float)cos((double)p->full_rotation);
        if ((float)sd == (p->full_rotation > 0.0f ? 1.0f
                              : (p->full_rotation < 0.0f ? -1.0f : 0.0f))) {
            float m = 1.0f - 0.4f * ak; /* MathHelper.Lerp(1, 0.6, |k|) */
            v5x *= m;
            v5y *= m;
        }
    }
    if (p->full_rotation != 0.0f) {
        /* RotatedBy(fullRotation, fullRotationOrigin) Player.cs 10193-10196. */
        float c = (float)cos((double)p->full_rotation);
        float s = (float)sin((double)p->full_rotation);
        dx = v3x - p->full_rotation_origin.x;
        dy = v3y - p->full_rotation_origin.y;
        v3x = p->full_rotation_origin.x + dx * c - dy * s;
        v3y = p->full_rotation_origin.y + dx * s + dy * c;
        dx = v4x - p->full_rotation_origin.x;
        dy = v4y - p->full_rotation_origin.y;
        v4x = p->full_rotation_origin.x + dx * c - dy * s;
        v4y = p->full_rotation_origin.y + dx * s + dy * c;
    }
    v6x = p->position.x + v3x + v5x;
    v6y = p->position.y + v3y + v5y;
    v7x = p->old_position.x + v4x + v5x;
    v7y = p->old_position.y + v4y + v5y;
    v7y -= 0.0f / 2.0f;
    v6y -= 0.0f / 2.0f;
    switch (p->yoraiz0r_eye % 10) {
    case 1: return TR_TICK_OK;
    case 2: num4 = 0.5f; break;
    case 3: num4 = 0.625f; break;
    case 4: num4 = 0.75f; break;
    case 5: num4 = 0.875f; break;
    case 6: num4 = 1.0f; break;
    case 7: num4 = 1.1f; break;
    default: break;
    }
    if (p->yoraiz0r_eye < 7) {
        /* v3_1 = hslToRgb(rgbToHsl(eyeColor).X, 1, 0.5).ToVector3() * 0.5 *
         * num4; CastLightOpen along Center..Center + velocity * 2 (width 4),
         * or Left..Right when still. Player.cs 10228-10234. */
        tr_light_vec3_t c;
        float lcx = p->position.x + (float)(p->width / 2), lcy = p->position.y + (float)(p->height / 2);
        tr_light_hsl_to_rgb(yz_rgb_hue(p->eye_color), 1.0f, 0.5f, &c);
        c.x = c.x * 0.5f * num4;
        c.y = c.y * 0.5f * num4;
        c.z = c.z * 0.5f * num4;
        if (p->velocity.x != 0.0f || p->velocity.y != 0.0f)
            TR_TRY(tr_cast_light_line(sim, lcx, lcy, lcx + p->velocity.x * 2.0f,
                                      lcy + p->velocity.y * 2.0f, 4.0f, c.x, c.y, c.z, 1));
        else
            TR_TRY(tr_cast_light_line(sim, p->position.x, lcy, p->position.x + (float)p->width,
                                      lcy, 4.0f, c.x, c.y, c.z, 1));
    }
    dx = v6x - v7x;
    dy = v6y - v7y;
    dist = (float)sqrt((double)(dx * dx + dy * dy));
    num5 = tr_f32_to_i32(dist) / 3 + 1;
    if (fmodf(dist, 3.0f) != 0.0f)
        num5++;
    cx = p->position.x + (float)(p->width / 2);
    cy = p->position.y + (float)(p->height / 2);
    for (num6 = 1.0f; num6 <= (float)num5; num6 += 1.0f) {
        int32_t ds = 6000;
        float t = num6 / (float)num5;
        TR_TRY(tr_npc_dust_new(sim, cx, cy, 0, 0, 182, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds));
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", v7x + (v6x - v7x) * t,
                                    v7y + (v6y - v7y) * t));
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f));
        tr_world_dust_custom_set_player(sim, ds, p->who_am_i);
        TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", num4));
    }
    return TR_TICK_OK;
}

static int section_effects(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t i)
{
    int rc;
    int32_t k;

    rc = tr_tick_player_update_immunity(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.cs:21244. */
    if (p->petal_timer > 0)
        p->petal_timer--;
    if (p->shadow_dodge_timer > 0)
        p->shadow_dodge_timer--;
    if (p->bone_glove_timer > 0)
        p->bone_glove_timer--;
    if (p->crystal_leaf_cooldown > 0)
        p->crystal_leaf_cooldown--;
    if (p->jump > 0 || p->velocity.y != 0.0f) {
        /* ResetFloorFlags Player.cs:19827. */
        p->slippy = 0;
        p->slippy2 = 0;
        p->sticky = 0;
        p->powerrun = 0;
        p->running_on_sand = 0;
    }
    /* Player.cs:21262. PotionDelayModifier is an unbound StatModifier;
     * pStone changes it and fails closed below. */
    p->potion_delay_time = sim->world.item_potion_delay;
    p->restoration_delay_time = sim->world.item_restoration_delay;
    p->mushroom_delay_time = sim->world.item_mushroom_delay;
    /* Player.cs:21260-21273: oldPotionDelay, then Default (*= 0.75 with pStone). */
    /* A restored player starts at StatModifier.Default (strip 0118); the
     * zero-initialised slot reads as 1x. */
    sim->potion_delay_old_mult[i & (TR_TICK_SIM_PLAYER_CAP - 1)]
        = sim->potion_delay_mult[i & (TR_TICK_SIM_PLAYER_CAP - 1)] == 0.0f
              ? 1.0f : sim->potion_delay_mult[i & (TR_TICK_SIM_PLAYER_CAP - 1)];
    sim->potion_delay_mult[i & (TR_TICK_SIM_PLAYER_CAP - 1)] = p->p_stone ? 1.0f * 0.75f : 1.0f;
    if (p->yoraiz0r_eye > 0)
        TR_TRY(yoraiz0r_eye(sim, p));
    rc = tr_tick_player_reset_effects(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_tick_player_update_dyes(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    /* CreativePowers.GodmodePower is off outside Journey. Player.cs:21285. */
    /* IsStandingStillForSpecialEffects Player.cs:2292. */
    if ((double)fabsf(p->velocity.x) < 0.05 && (double)fabsf(p->velocity.y) < 0.05
        && p->item_animation == 0)
        p->afk_counter++;
    else
        p->afk_counter = 0;
    /* Player.cs:21303. */
    if (p->who_am_i == sim->world.my_player) {
        sim->world.music_box2 = -1;
        /* SceneMetrics environment buffs Player.cs:21305-21330. The flags
         * and candle counts are schema-skipped auto-properties kept by
         * biomes.c from the last persisted scan; HasSunflower derives from
         * the bound _tileCounts (SceneMetrics.cs:315-330). */
        {
            static const int32_t k_env_order[8] = {86, 157, 350, 87, 215, 158, 89, 146};
            const int32_t *tc = sim->world.scene_metrics.tile_counts;
            tr_scene_env_t env;
            int on[8];
            int32_t grave;
            int32_t e;

            tr_scene_env_get(sim, &env);
            grave = tc[85] - tc[27] / 2;
            on[0] = env.water_candle > 0;
            on[1] = env.peace_candle > 0;
            on[2] = env.shadow_candle > 0;
            on[3] = env.has_campfire;
            on[4] = env.has_cat_bast;
            on[5] = env.has_star_in_bottle;
            on[6] = env.has_heart_lantern;
            on[7] = tc[27] > 0 && !(grave > 16);
            for (e = 0; e < 8; e++) {
                if (!on[e])
                    continue;
                rc = tr_player_add_buff(sim, p, k_env_order[e], 2, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (sim->world.scene_metrics.has_banner) {
                rc = tr_player_add_buff(sim, p, 147, 2, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (!p->behind_back_wall && zone_sandstorm(p)) {
            /* Player.cs:21334. */
            rc = tr_player_add_buff(sim, p, 194, 2, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    for (k = 0; k < TR_PUF_BUFF_COUNT; k++)
        p->buff_immune[k] = 0;
    rc = tr_tick_player_update_projectile_caches(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_tick_player_update_buffs(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->kb_buff) /* allKB *= 1.5f, Player.cs:21348-21349. */
        tr_player_knockback_mul(sim, p, 1, 1.5f);
    if (p->who_am_i == sim->world.my_player) {
        if (!p->on_fire && !p->poisoned)
            p->trap_debuff_source = 0;
        /* UpdatePet / UpdatePetLight Player.cs:14699: miscEquips are empty
         * on the tape loadout (buffType 0). */
        p->is_operating_another_entity = p->owned_projectile_counts[1020] > 0;
    }
    return TR_TICK_OK;
}

static tr_tick_vec2_t armor_light_point(const tr_tick_player_t *p, float x, float y)
{
    /* UpdateArmorLights spinning point, RotatedBy(fullRotation,
     * fullRotationOrigin) when rotated (Player.cs:25185-25187). */
    tr_tick_vec2_t r;
    r.x = x;
    r.y = y;
    if (p->full_rotation != 0.0f) {
        float c = (float)cos((double)p->full_rotation);
        float sn = (float)sin((double)p->full_rotation);
        float dx = x - p->full_rotation_origin.x;
        float dy = y - p->full_rotation_origin.y;
        r.x = p->full_rotation_origin.x + (dx * c - dy * sn);
        r.y = p->full_rotation_origin.y + (dx * sn + dy * c);
    }
    return r;
}

static int update_armor_lights(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.UpdateArmorLights Player.cs:25069-25228. */
    float num = 0.f, num2 = 0.f, num3 = 0.f;
    float num4 = 0.f, num5 = 0.f, num6 = 0.f;
    float num7 = 0.f, num8 = 0.f, num9 = 0.f;
    int rc;
    if (p->vortex_stealth_active || !sim->client.on)
        return TR_TICK_OK;
    switch (p->head) {
    case 11: num = 0.92f; num2 = 0.8f; num3 = 0.65f; break;
    case 216: num = 0.7f; num2 = 0.95f; num3 = 0.82f; break;
    case 169: num = 0.f; num2 = 0.36f; num3 = 0.4f; break;
    case 170: num = 0.4f; num2 = 0.16f; num3 = 0.36f; break;
    case 171: num = 0.5f; num2 = 0.25f; num3 = 0.05f; break;
    case 189: num = 0.9f; num2 = 0.9f; num3 = 0.7f; break;
    case 178: num = 0.1f; num2 = 0.2f; num3 = 0.3f; break;
    case 211: num = 0.2f; num2 = 0.4f; num3 = 0.8f; break;
    default: break;
    }
    switch (p->body) {
    case 175: num4 = 0.f; num5 = 0.36f; num6 = 0.4f; break;
    case 176: num4 = 0.4f; num5 = 0.16f; num6 = 0.36f; break;
    case 177: num4 = 0.5f; num5 = 0.25f; num6 = 0.05f; break;
    case 190: num = 0.9f; num2 = 0.9f; num3 = 0.7f; break;
    case 205: num4 = 0.2f; num5 = 0.4f; num6 = 0.8f; break;
    default: break;
    }
    switch (p->legs) {
    case 110: num7 = 0.f; num8 = 0.36f; num9 = 0.4f; break;
    case 111: num7 = 0.4f; num8 = 0.16f; num9 = 0.36f; break;
    case 112: num7 = 0.5f; num8 = 0.25f; num9 = 0.05f; break;
    case 130: num = 0.9f; num2 = 0.9f; num3 = 0.7f; break;
    default: break;
    }
    if (num != 0.f || num2 != 0.f || num3 != 0.f) {
        float num10 = 1.f;
        if (num == num4 && num2 == num5 && num3 == num6)
            num10 += 0.5f;
        if (num == num7 && num2 == num8 && num3 == num9)
            num10 += 0.5f;
        tr_tick_vec2_t sp = armor_light_point(p, (float)(p->width / 2 + 8 * p->direction), 2.f);
        rc = tr_light_add(sim, (int32_t)(p->position.x + sp.x) / 16,
                          (int32_t)(p->position.y + sp.y) / 16, num * num10, num2 * num10, num3 * num10);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (num4 != 0.f || num5 != 0.f || num6 != 0.f) {
        float num11 = 1.f;
        if (num4 == num && num5 == num2 && num6 == num3)
            num11 += 0.5f;
        if (num4 == num7 && num5 == num8 && num6 == num9)
            num11 += 0.5f;
        tr_tick_vec2_t sp = armor_light_point(p, (float)(p->width / 2 + 8), (float)(p->height / 2));
        rc = tr_light_add(sim, (int32_t)(p->position.x + sp.x) / 16,
                          (int32_t)(p->position.y + sp.y) / 16,
                          num4 * num11, num5 * num11, num6 * num11);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (num7 != 0.f || num8 != 0.f || num9 != 0.f) {
        float num12 = 1.f;
        if (num7 == num4 && num8 == num5 && num9 == num6)
            num12 += 0.5f;
        if (num7 == num && num8 == num2 && num9 == num3)
            num12 += 0.5f;
        tr_tick_vec2_t sp = armor_light_point(p, (float)(p->width / 2 + 8 * p->direction),
                                              (float)p->height * 0.75f);
        rc = tr_light_add(sim, (int32_t)(p->position.x + sp.x) / 16,
                          (int32_t)(p->position.y + sp.y) / 16,
                          num7 * num12, num8 * num12, num9 * num12);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int stealth_still(const tr_tick_player_t *p)
{
    return (double)p->velocity.x > -0.1 && (double)p->velocity.x < 0.1
        && (double)p->velocity.y > -0.1 && (double)p->velocity.y < 0.1 && !p->mount.active;
}

static int stealth_update(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.cs:21476-21611: Psycho Knife, shroomite, vortex stealth. */
    if (held_item(p)->type == 3106) {
        if (p->item_animation > 0) {
            p->stealth_timer = 15;
            if (p->stealth > 0.0f)
                p->stealth += 0.1f;
        } else if (stealth_still(p)) {
            if (p->stealth_timer == 0 && p->stealth > 0.0f) {
                p->stealth -= 0.02f;
                if ((double)p->stealth <= 0.0)
                    p->stealth = 0.0f;
            }
        } else {
            if (p->stealth > 0.0f)
                p->stealth += 0.1f;
            if (p->mount.active)
                p->stealth = 1.0f;
        }
        if (p->stealth > 1.0f)
            p->stealth = 1.0f;
        tr_player_damage_add(sim, p, 2, (1.0f - p->stealth) * 3.0f);
        tr_player_crit_add(sim, p, 2, (float)tr_f32_to_i32((1.0f - p->stealth) * 30.0f));
        tr_player_knockback_mul(sim, p, 2, 1.0f + (1.0f - p->stealth));
        p->aggro -= tr_f32_to_i32((1.0f - p->stealth) * 750.0f);
        if (p->stealth_timer > 0)
            p->stealth_timer--;
    } else if (p->shroomite_stealth) {
        if (p->item_animation > 0)
            p->stealth_timer = 5;
        if (stealth_still(p)) {
            if (p->stealth_timer == 0 && p->stealth > 0.0f) {
                p->stealth -= 0.015f;
                if ((double)p->stealth <= 0.0)
                    p->stealth = 0.0f;
            }
        } else {
            float num29 = fabsf(p->velocity.x) + fabsf(p->velocity.y);
            p->stealth += num29 * 0.0075f;
            if (p->stealth > 1.0f)
                p->stealth = 1.0f;
            if (p->mount.active)
                p->stealth = 1.0f;
        }
        tr_player_damage_add(sim, p, 4, (1.0f - p->stealth) * 0.6f);
        tr_player_crit_add(sim, p, 4, (float)tr_f32_to_i32((1.0f - p->stealth) * 10.0f));
        tr_player_knockback_mul(sim, p, 4, 1.0f + (1.0f - p->stealth) * 0.5f);
        p->aggro -= tr_f32_to_i32((1.0f - p->stealth) * 750.0f);
        if (p->stealth_timer > 0)
            p->stealth_timer--;
    } else if (p->set_vortex) {
        int flag14 = 0;
        if (p->vortex_stealth_active) {
            p->stealth -= 0.04f;
            if (p->stealth < 0.0f)
                p->stealth = 0.0f;
            else
                flag14 = 1;
            tr_player_damage_add(sim, p, 4, (1.0f - p->stealth) * 0.8f);
            tr_player_crit_add(sim, p, 4, (float)tr_f32_to_i32((1.0f - p->stealth) * 20.0f));
            tr_player_knockback_mul(sim, p, 4, 1.0f + (1.0f - p->stealth) * 0.5f);
            p->aggro -= tr_f32_to_i32((1.0f - p->stealth) * 1200.0f);
            p->acc_run_speed *= 0.3f;
            p->max_run_speed *= 0.3f;
            if (p->mount.active)
                p->vortex_stealth_active = 0;
        } else {
            p->stealth += 0.04f;
            if (p->stealth > 1.0f)
                p->stealth = 1.0f;
            else
                flag14 = 1;
        }
        if (flag14) {
            /* Player.cs:21589-21607. */
            int32_t pass;
            float cx = p->position.x + (float)(p->width / 2);
            float cy = p->position.y + (float)(p->height / 2);
            for (pass = 0; pass < 2; pass++) {
                if (tr_rng_next_max(&sim->main_rand, 2, 21590u) == 0) {
                    /* Vector2.UnitY.RotatedByRandom(2 pi) Utils.cs:988:
                     * NextDouble * max - NextDouble * max. */
                    double a0 = tr_rng_next_double(&sim->main_rand, 21591u) * 6.2831854820251465;
                    double a = a0 - tr_rng_next_double(&sim->main_rand, 21591u) * 6.2831854820251465;
                    float c = (float)cos(a);
                    float sn = (float)sin(a);
                    float vx = 0.0f * c - 1.0f * sn;
                    float vy = 0.0f * sn + 1.0f * c;
                    float rc;
                    float rs;
                    int32_t ds = 6000;
                    TR_TRY(tr_npc_dust_new(sim, cx - vx * 30.0f, cy - vy * 30.0f, 0, 0,
                                           pass == 0 ? 229 : 240, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                                           1.0f, &ds));
                    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                    if (pass == 0) {
                        float k = (float)tr_rng_next_range(&sim->main_rand, 5, 11, 21594u);
                        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", cx - vx * k,
                                                    cy - vy * k));
                        rc = (float)cos(1.5707963705062866);
                        rs = (float)sin(1.5707963705062866);
                        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity",
                                                    (vx * rc - vy * rs) * 4.0f,
                                                    (vx * rs + vy * rc) * 4.0f));
                    } else {
                        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", cx - vx * 12.0f,
                                                    cy - vy * 12.0f));
                        rc = (float)cos(-1.5707963705062866);
                        rs = (float)sin(-1.5707963705062866);
                        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity",
                                                    (vx * rc - vy * rs) * 2.0f,
                                                    (vx * rs + vy * rc) * 2.0f));
                    }
                    TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale",
                        0.5f + (float)tr_rng_next_double(&sim->main_rand, 21597u)));
                    TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f));
                }
            }
        }
    } else {
        p->stealth = 1.0f;
    }
    return TR_TICK_OK;
}

static int section_equips(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t i)
{
    int rc;
    int32_t k;
    int flag13;

    flag13 = p->wet && !p->lava_wet && !slime_mount(p);
    if (p->acc_merman && flag13) {
        /* Player.cs 21360-21366. accFlipper's setter enables and refreshes
         * the flipper jump (Player.cs 1852-1864). */
        p->release_jump = 1;
        p->wings = 0;
        p->merman = 1;
        p->extra_jumps[0].enabled = 1;
        p->extra_jumps[0].available = 1;
        rc = tr_player_add_buff(sim, p, 34, 2, 1);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        p->merman = 0;
    }
    if (!flag13 && p->force_werewolf)
        p->force_merman = 0;
    if (p->force_merman && flag13)
        p->wings = 0;
    p->acc_merman = 0;
    p->hide_merman = 0;
    p->force_merman = 0;
    if (p->wolf_acc && !p->merman && !sim->world.day_time && !p->were_wolf) {
        /* Player.cs 21376-21377: the Moon Charm's werewolf at night. */
        rc = tr_player_add_buff(sim, p, 28, 60, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->wolf_acc = 0;
    p->hide_wolf = 0;
    p->force_werewolf = 0;
    if (p->who_am_i == sim->world.my_player) {
        for (k = 0; k < TR_PUF_MAX_BUFFS; k++) {
            if (p->buff_type[k] > 0 && p->buff_time[k] <= 0)
                tr_player_del_buff(p, k);
        }
    }
    p->beetle_defense = 0;
    p->beetle_offense = 0;
    p->set_solar = 0;
    p->head = p->armor_head_slot[0];
    p->body = p->armor_body_slot[1];
    p->legs = p->armor_leg_slot[2];
    rc = tr_tick_player_reset_visible_accessories(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->mount_fishron_special_counter > 0.0f)
        p->mount_fishron_special_counter -= 1.0f;
    if (p->portal_physics_time > 0)
        p->portal_physics_time--;
    rc = tr_tick_player_update_equips(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    /* Main.npcShop is an unbound property, 0 on the tape. Player.cs:21399. */
    p->discount_available = p->discount_equipped;
    {
        float om = sim->potion_delay_old_mult[i & (TR_TICK_SIM_PLAYER_CAP - 1)];
        float nm = sim->potion_delay_mult[i & (TR_TICK_SIM_PLAYER_CAP - 1)];
        if (om != nm && p->who_am_i == sim->world.my_player && !p->buff_immune[21]) {
            /* AdjustRemainingPotionSickness Player.cs:23598: FindBuffIndex(21)
             * (Player.cs:3011), time = new.ApplyTo(old.Undo(buffTime)). */
            int32_t b;
            for (b = 0; b < TR_PUF_MAX_BUFFS; b++) {
                if (p->buff_time[b] >= 1 && p->buff_type[b] == 21) {
                    float t;
                    t = ((float)p->buff_time[b] - 0.0f) / (om * 1.0f) - 0.0f;
                    t = (t + 0.0f) * 1.0f * nm + 0.0f;
                    if (t < 1.0f)
                        t = 1.0f;
                    p->buff_time[b] = tr_f32_to_i32(t);
                    break;
                }
            }
        }
    }
    /* UpdatePermanentBoosters Player.cs:10463. */
    if (p->used_aegis_fruit)
        tr_player_defense_add(sim, p, 4);
    if (p->used_gummy_worm)
        p->fishing_skill += 3;
    if (p->used_ambrosia) {
        p->pick_speed -= 0.05f;
        p->tile_speed += 0.05f;
        p->wall_speed += 0.05f;
    }
    rc = update_luck(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    /* ShimmerUnstuckHelper.Update ShimmerUnstuckHelper.cs:19. */
    {
        tr_tick_shimmer_unstuck_helper_t *h = &p->shimmer_unstuck_helper;
        int flag = !p->shimmering && !p->shimmer_wet;
        if (flag)
            h->indefinite_protection_active = 0;
        if (h->time_left_unstuck > 0 && !flag) {
            h->indefinite_protection_active = 1;
            h->time_left_unstuck = 120;
        }
        if (!h->indefinite_protection_active && h->time_left_unstuck > 0) {
            h->time_left_unstuck--;
        }
    }
    /* UpdatePortableStoolUsage Player.cs:23794. */
    if (p->portable_stool_info.has_a_stool && p->control_up && !p->grav_control
        && !p->mount.active && p->velocity.x == 0.0f && p->velocity.y == 0.0f
        && !p->pulley && p->grappling[0] == -1) {
        /* CanFitSpace Player.cs:4254: Collision.IsClearSpotTest(position +
         * (0, height - num) + velocity, 16, width, num, fallThrough, fall2). */
        tr_collision_ctx_t ctx;
        tr_vec2_t pos;
        int32_t num = 42 + p->portable_stool_info.height_boost;
        int fit;
        memset(&ctx, 0, sizeof(ctx));
        ctx.world = &sim->ck->world;
        ctx.max_tiles_x = sim->world.max_tiles_x;
        ctx.max_tiles_y = sim->world.max_tiles_y;
        pos.x = p->position.x + 0.0f + p->velocity.x;
        pos.y = p->position.y + (float)(p->height - num) + p->velocity.y;
        fit = tr_collision_is_clear_spot_test(&ctx, pos, 16.0f, p->width, num, 1, 1, 1, 1, 0);
        /* TileCollision leaves the Collision statics of its last call. */
        sim->world.collision_down = ctx.down ? 1 : 0;
        sim->world.collision_up = ctx.up ? 1 : 0;
        sim->world.collision_sloping = ctx.sloping ? 1 : 0;
        sim->world.collision_stair = ctx.stair ? 1 : 0;
        sim->world.collision_stair_fall = ctx.stair_fall ? 1 : 0;
        if (fit) {
            /* Player.cs:23801-23802, ResizeHitbox 23806 (HeightOffsetBoost is
             * the stool's HeightBoost without a mount). */
            p->portable_stool_info.is_in_use = 1;
            p->position.y += (float)p->height;
            p->height = 42 + p->portable_stool_info.height_boost;
            p->position.y -= (float)p->height;
        }
    }
    if (p->velocity.y == 0.0f || p->control_jump)
        p->portal_physics_flag = 0;
    if (held_item(p)->type == 3384 || p->portal_physics_flag)
        p->portal_physics_time = 30;
    if (p->mount.active) {
        /* mount.UpdateEffects Player.cs:21420. */
        rc = tr_mount_update_effects(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->gem_count++;
    if (p->gem_count >= 10) {
        p->gem = -1;
        p->owned_large_gems.value = 0;
        p->gem_count = 0;
        for (k = 0; k <= 58; k++) {
            tr_tick_item_t *inv = &p->inventory[k];
            if (inv->type == 0 || inv->stack == 0) {
                /* Item.TurnToAir Item.cs:50735, fullReset false. */
                inv->type = 0;
                inv->stack = 0;
                inv->prefix = 0;
                inv->net_id = 0;
                inv->dye = 0;
                inv->shoot = 0;
                inv->mount_type = -1;
                inv->active = 0;
            }
            /* Player.cs:21437-21445: large gems 1522-1527 and Large Amber 3643. */
            if (inv->type >= 1522 && inv->type <= 1527) {
                p->gem = inv->type - 1522;
                p->owned_large_gems.value = (uint8_t)(p->owned_large_gems.value | (1u << p->gem));
            }
            if (inv->type == 3643) {
                p->gem = 6;
                p->owned_large_gems.value = (uint8_t)(p->owned_large_gems.value | (1u << 6));
            }
        }
    }
    /* UpdateArmorLights Player.cs:21453 -> 25069. */
    rc = update_armor_lights(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_tick_player_update_armor_sets(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->shadow_dodge && !p->on_hit_dodge) {
        /* ClearBuff(59) Player.cs:21451-21452, 3873. */
        int32_t b;
        for (b = 0; b < TR_PUF_MAX_BUFFS; b++) {
            if (p->buff_type[b] == 59)
                tr_player_del_buff(p, b);
        }
    }
    if (p->max_turrets_old != p->max_turrets) {
        /* Player.cs 21461-21464. */
        rc = tr_player_update_max_turrets(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        p->max_turrets_old = p->max_turrets;
    }
    if (p->shield_raised)
        tr_player_defense_add(sim, p, 20); /* Player.cs:21468 */
    if ((p->merman || p->force_merman) && flag13)
        p->wings = 0;
    if (p->invis) {
        if (p->item_animation == 0 && p->aggro > -750)
            p->aggro = -750;
        else if (p->aggro > -250)
            p->aggro = -250;
    }
    TR_TRY(stealth_update(sim, p));
    if (p->mana_sick) /* Player.cs:21618-21619 */
        tr_player_damage_mul(sim, p, 5, 1.0f - p->mana_sick_reduction);
    if (p->tile_speed > 3.0f)
        p->tile_speed = 3.0f;
    p->tile_speed = 1.0f / p->tile_speed;
    if (p->wall_speed > 3.0f)
        p->wall_speed = 3.0f;
    p->wall_speed = 1.0f / p->wall_speed;
    if (p->slow_ogre_spit) {
        p->move_speed /= 3.0f;
        if (p->velocity.y == 0.0f && fabsf(p->velocity.x) > 1.0f)
            p->velocity.x /= 2.0f;
    } else if (p->dazed) {
        p->move_speed /= 3.0f;
    } else if (p->slow) {
        p->move_speed /= 2.0f;
    } else if (p->chilled) {
        p->move_speed *= 0.75f;
    }
    if (p->shield_raised) {
        p->move_speed /= 3.0f;
        if (p->velocity.y == 0.0f && fabsf(p->velocity.x) > 3.0f)
            p->velocity.x /= 2.0f;
    }
    if (sim->world.dd2_event_ongoing) {
        /* Player.cs 21665-21671; ShouldBlockBuilding is ArenaHitbox.Contains
         * (Center.ToPoint()), DD2Event.cs 645. */
        const tr_tick_rect_t *ah = &sim->world.dd2_event_arena_hitbox;
        int32_t cx;
        int32_t cy;
        tr_dd2_find_arena_hitbox(sim);
        cx = tr_f32_to_i32(p->position.x + (float)(p->width / 2));
        cy = tr_f32_to_i32(p->position.y + (float)(p->height / 2));
        if (cx >= ah->x && cx < ah->x + ah->w && cy >= ah->y && cy < ah->y + ah->h) {
            p->no_building = 1;
            rc = tr_player_add_buff(sim, p, 199, 3, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if ((double)p->pick_speed < 0.3)
        p->pick_speed = 0.3f;
    rc = tr_tick_player_update_life_regen(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    p->soul_drain = 0;
    rc = tr_tick_player_update_mana_regen(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->mana_regen_count < 0)
        p->mana_regen_count = 0;
    if (p->stat_mana > p->stat_mana_max2)
        p->stat_mana = p->stat_mana_max2;
    p->run_acceleration *= p->move_speed;
    p->max_run_speed *= p->move_speed;
    rc = tr_tick_player_update_jump_height(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    for (k = 0; k < TR_PUF_MAX_BUFFS; k++) {
        if (p->buff_type[k] > 0 && p->buff_time[k] > 0
            && p->buff_type[k] < TR_PUF_BUFF_COUNT && p->buff_immune[p->buff_type[k]])
            tr_player_del_buff(p, k);
    }
    if (p->broken_armor)
        tr_player_defense_div(sim, p, 2.0f); /* Player.cs:21702 */
    if (p->withered_armor)
        tr_player_defense_div(sim, p, 2.0f); /* Player.cs:21705 */
    if (p->withered_weapon) /* allDamage *= 0.5f, Player.cs:21703-21704. */
        tr_player_damage_mul(sim, p, 1, 0.5f);
    p->last_tile_range_x = sim->world.player_tile_range_x;
    p->last_tile_range_y = sim->world.player_tile_range_y;
    /* Player.cs:21716. */
    if (p->mount.active)
        rc = movement_cache_copy_from(sim, p);
    else
        rc = movement_cache_paste_into(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    rc = refresh_or_consume_jumps(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!p->carpet) {
        p->can_carpet = 0;
        p->carpet_frame = -1;
    } else if (p->velocity.y == 0.0f || p->sliding) {
        p->can_carpet = 1;
        p->carpet_time = 0;
        p->carpet_frame = -1;
        p->carpet_frame_counter = 0.0f;
    }
    if (p->grav_dir == -1.0f)
        p->can_carpet = 0;
    return TR_TICK_OK;
}

static int section_movement(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t i)
{
    int rc;
    int flag21 = 0;
    int took_pulley = 0;

    /* Player.cs:21784-21788 ropeCount and FindPulley. */
    rc = tr_player_rope_find_pulley(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.cs:21789-21792. */
    if (p->is_petting_animal)
        return fail_line(sim, "UpdatePettingAnimal Player.cs:21789");
    rc = tr_player_update_sitting(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_player_update_state(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    eye_helper_update(sim, p);
    /* Player.cs:21793-22088 pulley, grapCount, forcedGravity, pulley climb. */
    rc = tr_player_rope_pulley(sim, i, &took_pulley);
    if (rc != TR_TICK_OK)
        return rc;
    if (took_pulley)
        return TR_TICK_OK;
    if (!(p->grappling[0] == -1 && !p->tongued)) {
        /* Player.cs:22768. */
        tr_player_update_control_holds(sim, p);
        return TR_TICK_OK;
    }
    /* Player.cs:22089. */
    if (p->wings_logic > 0 && p->velocity.y != 0.0f && !p->merman && !p->mount.active)
        tr_player_wing_air_logic_tweaks_p(sim, p);
    if (p->empress_brooch)
        p->run_acceleration *= 1.75f;
    if (p->has_magiluminescence && p->velocity.y == 0.0f) {
        p->run_acceleration *= 1.75f;
        p->max_run_speed *= 1.15f;
        p->acc_run_speed *= 1.15f;
        p->run_slowdown *= 1.75f;
    }
    if (p->shadow_armor) {
        p->run_acceleration *= 1.75f;
        p->max_run_speed *= 1.15f;
        p->acc_run_speed *= 1.15f;
        p->run_slowdown *= 1.75f;
    }
    if (p->mount.active && p->mount.type == 43 && p->velocity.y != 0.0f)
        p->run_slowdown = 0.0f;
    if (p->sticky) {
        p->max_run_speed *= 0.25f;
        p->run_acceleration *= 0.25f;
        p->run_slowdown *= 2.0f;
        if (p->velocity.x > p->max_run_speed)
            p->velocity.x = p->max_run_speed;
        if (p->velocity.x < 0.0f - p->max_run_speed)
            p->velocity.x = 0.0f - p->max_run_speed;
    } else if (p->powerrun) {
        p->max_run_speed *= 3.5f;
        p->run_acceleration *= 1.0f;
        p->run_slowdown *= 2.0f;
    } else if (p->running_on_sand && p->desert_boots) {
        float num43 = 1.75f;
        p->max_run_speed *= num43;
        p->acc_run_speed *= num43;
        p->run_acceleration *= num43;
        p->run_slowdown *= num43;
    } else if (p->slippy2) {
        p->run_acceleration *= 0.6f;
        p->run_slowdown = 0.0f;
        if (p->ice_skate) {
            p->run_acceleration *= 3.5f;
            p->max_run_speed *= 1.25f;
        }
    } else if (p->slippy) {
        p->run_acceleration *= 0.7f;
        if (p->ice_skate) {
            p->run_acceleration *= 3.5f;
            p->max_run_speed *= 1.25f;
        } else {
            p->run_slowdown *= 0.1f;
        }
    }
    rc = tr_player_extra_jump_horizontal_speeds(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->carpet_frame != -1) {
        p->run_acceleration *= 1.25f;
        p->max_run_speed *= 1.5f;
    }
    if (held_item(p)->type == 3106 && p->stealth < 1.0f) {
        float num44 = p->max_run_speed / 2.0f * (1.0f - p->stealth);
        p->max_run_speed -= num44;
        p->acc_run_speed = p->max_run_speed;
    }
    if (p->mount.active) {
        /* Player.cs:22180-22203 mount run speeds, AbilityRecovery, cart,
         * drill (mount.c). */
        rc = tr_mount_run_speeds(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = horizontal_movement(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.cs:22207. flag20 = !mount.Active. */
    if (p->forced_gravity > 0) {
        p->grav_dir = -1.0f;
    } else if ((p->grav_control || p->grav_control2) && !p->mount.active) {
        /* Player.cs 22251-22280 (PlaySound is presentation). */
        if (p->control_up && p->release_up) {
            p->grav_dir = p->grav_dir == 1.0f ? -1.0f : 1.0f;
            p->fall_start = (int32_t)(p->position.y / 16.0f);
            p->jump = 0;
        }
    } else {
        p->grav_dir = 1.0f;
    }
    if (p->velocity.y == 0.0f && p->mount.active && tr_mount_can_hover(p) && p->control_up
        && p->release_up)
        p->velocity.y = 0.0f - (tr_mount_acceleration(p) + p->gravity + 0.001f);
    tr_player_update_control_holds(sim, p);
    p->sand_storm_logic_enabled = 0;
    rc = tr_tick_player_jump_movement(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->wings_logic == 0)
        p->wing_time = 0.0f;
    if (p->rocket_boots == 0)
        p->rocket_time = 0;
    if (p->jump == 0) {
        rc = cancel_all_jump_visual_effects(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = tr_player_dash_movement(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    rc = wallslide_movement(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    rc = carpet_movement(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    /* DoubleJumpVisuals Player.cs:18269 -> ExtraJumpLoader.JumpVisuals. */
    rc = tr_player_extra_jump_visuals(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->wings_logic > 0 || p->mount.active)
        p->sand_storm_logic_enabled = 0;
    if (((p->grav_dir == 1.0f && p->velocity.y > 0.0f - sim->world.player_jump_speed)
         || (p->grav_dir == -1.0f && p->velocity.y < sim->world.player_jump_speed))
        && p->velocity.y != 0.0f)
        p->can_rocket = 1;
    if (((p->velocity.y == 0.0f || p->sliding) && p->release_jump)
        || (p->auto_jump && p->just_jumped)) {
        /* mount.ResetFlightTime Mount.cs:4003. */
        p->mount.fly_time = tr_mount_flight_time_max(p);
        if (p->mount.type == 0)
            p->mount.fly_time += tr_f32_to_i32(fabsf(p->velocity.x) * 20.0f);
        p->wing_time = (float)p->wing_time_max;
    }
    if (p->wings_logic > 0 && p->control_jump && p->wing_time > 0.0f && p->jump == 0
        && p->velocity.y != 0.0f)
        flag21 = 1;
    if ((p->wings_logic == 22 || p->wings_logic == 28 || p->wings_logic == 30
         || p->wings_logic == 32 || p->wings_logic == 29 || p->wings_logic == 33
         || p->wings_logic == 35 || p->wings_logic == 37 || p->wings_logic == 45)
        && p->control_jump && trying_to_hover_down(p) && p->wing_time > 0.0f)
        flag21 = 1;
    if (p->frozen || p->webbed || p->stoned) {
        if (p->mount.active) {
            rc = tr_mount_dismount(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->velocity.y += p->gravity;
        if (p->velocity.y > p->max_fall_speed)
            p->velocity.y = p->max_fall_speed;
        p->sand_storm_logic_enabled = 0;
        return cancel_all_jump_visual_effects(sim, p);
    }
    /* ItemLoader.WingUpdate is false without mods. */
    if (flag21) {
        rc = tr_player_wing_air_visuals_p(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_player_wing_movement_p(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = tr_player_wing_frame_p(sim, p, flag21);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->wings_logic > 0 && p->rocket_boots != 0 && p->velocity.y != 0.0f
        && p->rocket_time != 0) {
        /* Player.cs 22339-22347: unused rocket time tops up the wings. */
        int32_t num46 = p->rocket_time * 6;
        p->wing_time += (float)num46;
        if (p->wing_time > (float)(p->wing_time_max + num46))
            p->wing_time = (float)(p->wing_time_max + num46);
        p->rocket_time = 0;
    }
    tr_player_wing_flap_sound_p(p, flag21);
    if (p->velocity.y == 0.0f || p->sliding || (p->auto_jump && p->just_jumped))
        p->rocket_time = p->rocket_time_max;
    if (p->empress_brooch)
        p->rocket_time = p->rocket_time_max;
    if ((p->wing_time == 0.0f || p->wings_logic == 0) && p->rocket_boots != 0
        && p->control_jump && p->rocket_delay == 0 && p->can_rocket && p->rocket_release
        && !any_extra_jump_usable(p)) {
        /* Player.cs 22372-22398 (sounds are presentation; rocketSoundDelay
         * still counts). */
        if (p->rocket_time > 0) {
            p->rocket_time--;
            p->rocket_delay = 10;
            if (p->rocket_delay2 <= 0) {
                if (p->rocket_boots == 1)
                    p->rocket_delay2 = 30;
                else if (p->rocket_boots >= 2 && p->rocket_boots <= 5)
                    p->rocket_delay2 = 15;
            }
            if (p->rocket_sound_delay <= 0) {
                if (p->vanity_rocket_boots == 1 || p->vanity_rocket_boots == 5)
                    p->rocket_sound_delay = 30;
                else if (p->vanity_rocket_boots >= 2 && p->vanity_rocket_boots <= 4)
                    p->rocket_sound_delay = 15;
            }
        } else {
            p->can_rocket = 0;
        }
    }
    if (p->rocket_sound_delay > 0)
        p->rocket_sound_delay--;
    if (p->rocket_delay2 > 0)
        p->rocket_delay2--;
    if (p->rocket_delay == 0)
        p->rocket_frame = 0;
    if (p->rocket_delay > 0) {
        /* Player.cs 22408-22434. */
        float js = sim->world.player_jump_speed;
        p->rocket_frame = 1;
        rc = rocket_boot_visuals(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->rocket_delay == 0)
            p->release_jump = 1;
        p->rocket_delay--;
        p->velocity.y -= 0.1f * p->grav_dir;
        if (p->grav_dir == 1.0f) {
            if (p->velocity.y > 0.0f)
                p->velocity.y -= 0.5f;
            else if ((double)p->velocity.y > (double)(0.0f - js) * 0.5)
                p->velocity.y -= 0.1f;
            if (p->velocity.y < (0.0f - js) * 1.5f)
                p->velocity.y = (0.0f - js) * 1.5f;
        } else {
            if (p->velocity.y < 0.0f)
                p->velocity.y += 0.5f;
            else if ((double)p->velocity.y < (double)js * 0.5)
                p->velocity.y += 0.1f;
            if (p->velocity.y > js * 1.5f)
                p->velocity.y = js * 1.5f;
        }
    } else if (!flag21) {
        if (tr_mount_can_hover(p)) {
            rc = tr_mount_hover(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (tr_mount_can_fly(p) && p->control_jump && p->jump == 0) {
            /* Player.cs 22444-22474; Mount.Flight Mount.cs 2320. */
            if (p->mount.fly_time > 0) {
                p->mount.fly_time--;
                if (trying_to_hover_down(p)) {
                    p->velocity.y *= 0.9f;
                    if (p->velocity.y > -1.0f && (double)p->velocity.y < 0.5)
                        p->velocity.y = 1e-05f;
                } else {
                    float num47 = sim->world.player_jump_speed;
                    if (p->mount.type == 50)
                        num47 *= 0.5f;
                    if (p->velocity.y > 0.0f)
                        p->velocity.y -= 0.5f;
                    else if ((double)p->velocity.y > (double)(0.0f - num47) * 1.5)
                        p->velocity.y -= 0.1f;
                    if (p->velocity.y < (0.0f - num47) * 1.5f)
                        p->velocity.y = (0.0f - num47) * 1.5f;
                }
            } else {
                p->velocity.y += p->gravity / 3.0f * p->grav_dir;
                if (p->grav_dir == 1.0f) {
                    if (p->velocity.y > p->max_fall_speed / 3.0f && !trying_to_hover_down(p))
                        p->velocity.y = p->max_fall_speed / 3.0f;
                } else if (p->velocity.y < (0.0f - p->max_fall_speed) / 3.0f
                           && !trying_to_hover_up(p)) {
                    p->velocity.y = (0.0f - p->max_fall_speed) / 3.0f;
                }
            }
        } else if (p->slow_fall && !trying_to_hover_down(p)) {
            if (trying_to_hover_up(p))
                p->gravity = p->gravity / 10.0f * p->grav_dir;
            else
                p->gravity = p->gravity / 3.0f * p->grav_dir;
            p->velocity.y += p->gravity;
        } else if (p->wings_logic > 0 && p->control_jump && p->velocity.y > 0.0f) {
            rc = wing_glide(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (p->cart_ramp_time <= 0) {
            p->velocity.y += p->gravity * p->grav_dir;
        } else {
            p->cart_ramp_time--;
        }
    }
    /* Player.cs:22741. */
    if (p->mount.active && p->mount.type == 5)
        return TR_TICK_OK;
    if (p->grav_dir == 1.0f) {
        if (p->velocity.y > p->max_fall_speed)
            p->velocity.y = p->max_fall_speed;
        if (p->slow_fall && p->velocity.y > p->max_fall_speed / 3.0f && !trying_to_hover_down(p))
            p->velocity.y = p->max_fall_speed / 3.0f;
        if (p->slow_fall && p->velocity.y > p->max_fall_speed / 5.0f && trying_to_hover_up(p))
            p->velocity.y = p->max_fall_speed / 10.0f;
    } else {
        if (p->velocity.y < 0.0f - p->max_fall_speed)
            p->velocity.y = 0.0f - p->max_fall_speed;
        if (p->slow_fall && p->velocity.y < (0.0f - p->max_fall_speed) / 3.0f
            && !trying_to_hover_down(p))
            p->velocity.y = (0.0f - p->max_fall_speed) / 3.0f;
        if (p->slow_fall && p->velocity.y < (0.0f - p->max_fall_speed) / 5.0f
            && trying_to_hover_up(p))
            p->velocity.y = (0.0f - p->max_fall_speed) / 10.0f;
    }
    return TR_TICK_OK;
}

static int wof_tongue(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.WOFTongue. Player.cs 18572-18622 (critters lane, Wall of Flesh). */
    int32_t wi = sim->world.wof_npc_index;
    tr_tick_npc_t *w;
    float num;
    int rc;

    if (wi < 0 || wi >= TR_TICK_SIM_NPC_CAP || !sim->npcs[wi].active)
        return TR_TICK_OK;
    w = &sim->npcs[wi];
    num = w->position.x + 40.0f;
    if (w->direction > 0)
        num -= 96.0f;
    if (p->position.x + (float)p->width > num && p->position.x < num + 140.0f && p->gross) {
        double dealt = 0.0;
        p->no_knockback = 0;
        /* GetAttackDamage_ScaledByStrength(50f), classic multiplier 1. */
        rc = tr_player_hurt(sim, p, tr_f32_to_i32(50.0f * 1.0f * w->strength_multiplier),
                            w->direction, -1, 1, &dealt);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!p->gross && p->position.y > (float)((sim->world.max_tiles_y - 250) * 16)
        && p->position.x > num - 1920.0f && p->position.x < num + 1920.0f) {
        rc = tr_player_add_buff(sim, p, 37, 10, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->gross) {
        int tongue = 0;
        if (p->position.y < (float)((sim->world.max_tiles_y - 200) * 16))
            tongue = 1;
        if (w->direction < 0) {
            if (p->position.x + (float)(p->width / 2)
                > w->position.x + (float)(w->width / 2) + 40.0f)
                tongue = 2;
        } else if (p->position.x + (float)(p->width / 2)
                   < w->position.x + (float)(w->width / 2) - 40.0f) {
            tongue = 2;
        }
        /* Each arm is its own AddBuff(38, 10) call. */
        if (tongue) {
            if (p->position.y < (float)((sim->world.max_tiles_y - 200) * 16)) {
                rc = tr_player_add_buff(sim, p, 38, 10, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tongue == 2) {
                rc = tr_player_add_buff(sim, p, 38, 10, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (!p->tongued)
        return TR_TICK_OK;
    {
        /* Player.cs 18608-18621. */
        int32_t j;
        float dx, dy;
        p->control_hook = 0;
        p->control_use_item = 0;
        for (j = 0; j < 1000 && j < TR_TICK_SIM_PROJECTILE_CAP; j++) {
            tr_tick_projectile_t *pr = &sim->projectiles[j];
            if (pr->active && pr->owner == sim->world.my_player && pr->ai_style == 7) {
                rc = tr_projectile_kill(sim, pr);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        dx = w->position.x + (float)(w->width / 2) - (p->position.x + (float)(p->width / 2));
        dy = w->position.y + (float)(w->height / 2) - (p->position.y + (float)(p->height / 2));
        if ((float)sqrt((double)(dx * dx + dy * dy)) > 3000.0f)
            return fail_line(sim, "WOFTongue KillMe ByOther(11) Player.cs:18619");
        if (w->position.x < 608.0f || w->position.x > (float)((sim->world.max_tiles_x - 38) * 16))
            return fail_line(sim, "WOFTongue KillMe ByOther(12) Player.cs:18621");
    }
    return TR_TICK_OK;
}

static int section_interact(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t i)
{
    int rc;
    /* Player.cs:22772-22789. mount.Active zeroes wingFrame (mounts fail
     * closed earlier). */
    if (p->mount.active)
        p->wing_frame = 0;
    tr_player_wing_hover_fall_p(p);
    rc = tr_tick_player_grab_items(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    /* LookForTileInteractions Player.cs:25773. Strip 0080 gives the tape
     * oracle a Main.BestiaryUI placeholder, so it no longer returns at
     * Player.cs:25775 on the dedicated boot. */
    rc = tr_tick_player_look_for_tile_interactions(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->tongued) {
        /* Tongue pull toward the Wall. Player.cs 22793-22834 (critters lane). */
        int flag23 = 0;
        p->is_petting_animal = 0;
        p->is_the_animal_being_pet_small = 0;
        if (p->sitting.is_sitting)
            return fail_line(sim, "tongued SitUp Player.cs:27067");
        if (p->sleeping.is_sleeping)
            return fail_line(sim, "tongued StopSleeping Player.cs:27068");
        if (sim->world.wof_npc_index >= 0) {
            const tr_tick_npc_t *w;
            float num72, y7, num73, num74, num75, num76 = 11.0f, num77;
            if (sim->world.wof_npc_index >= TR_TICK_SIM_NPC_CAP)
                return fail_line(sim, "tongued wofNPCIndex Player.cs:22797");
            if (sim->world.override_for_expert_mode || sim->world.get_good_world)
                return fail_line(sim, "tongued expert pull Player.cs:22805");
            w = &sim->npcs[sim->world.wof_npc_index];
            num72 = w->position.x + (float)(w->width / 2) + (float)(w->direction * 200);
            y7 = w->position.y + (float)(w->height / 2);
            num73 = num72 - (p->position.x + (float)(p->width / 2));
            num74 = y7 - (p->position.y + (float)(p->height / 2));
            num75 = (float)sqrt((double)(num73 * num73 + num74 * num74));
            if (num75 > num76) {
                num77 = num76 / num75;
            } else {
                num77 = 1.0f;
                flag23 = 1;
            }
            p->velocity.x = num73 * num77;
            p->velocity.y = num74 * num77;
        } else {
            flag23 = 1;
        }
        if (flag23 && sim->world.my_player == p->who_am_i) {
            int32_t b;
            for (b = 0; b < TR_PUF_MAX_BUFFS; b++) {
                if (p->buff_type[b] == 38)
                    tr_player_del_buff(p, b);
            }
        }
    }
    if (sim->world.my_player == p->who_am_i) {
        /* WOFTongue Player.cs:18572. */
        rc = wof_tongue(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->control_hook) {
            if (p->release_hook) {
                rc = quick_grapple(sim, p);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            p->release_hook = 0;
        } else {
            p->release_hook = 1;
        }
        if (sim->player_talk_npc[i] >= 0) {
            /* Player.cs:22846. talkNPC is 0 after the scenario restore. */
            int32_t t = sim->player_talk_npc[i];
            int32_t rx = tr_f32_to_i32(p->position.x + (float)(p->width / 2)
                                       - (float)(sim->world.player_tile_range_x * 16));
            int32_t ry = tr_f32_to_i32(p->position.y + (float)(p->height / 2)
                                       - (float)(sim->world.player_tile_range_y * 16));
            int32_t rw = sim->world.player_tile_range_x * 16 * 2;
            int32_t rh = sim->world.player_tile_range_y * 16 * 2;
            const tr_tick_npc_t *n;
            if (t >= sim->npc_count || t >= TR_TICK_SIM_NPC_CAP)
                return fail_line(sim, "talkNPC slot Player.cs:22848");
            n = &sim->npcs[t];
            if (!dust_rect_intersects(rx, ry, rw, rh, tr_f32_to_i32(n->position.x),
                                      tr_f32_to_i32(n->position.y), n->width, n->height)
                || p->chest != -1 || !n->active
                || p->tile_entity_anchor.interact_entity_id != -1) {
                /* SetTalkNPC(-1) Player.cs:3042. Shopping settings and the
                 * achievement are unbound. */
                sim->player_talk_npc[i] = -1;
                sim->world.npc_chat_corner_item = 0;
                rc = tr_tick_sim_intern_empty(sim, &sim->world.npc_chat_text);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (p->sign >= 0) {
            /* Player.cs 22856-22877: an open sign closes once it leaves the
             * tile range or its Sign object is gone. */
            tr_ck_section_t *sec = &sim->ck->bin_section[3];
            tr_ck_field_t *sf = tr_ck_section_field_fast(sec, "Main.sign");
            int rx = tr_f32_to_i32(p->position.x + (float)(p->width / 2)
                                   - (float)(sim->world.player_tile_range_x * 16));
            int ry = tr_f32_to_i32(p->position.y + (float)(p->height / 2)
                                   - (float)(sim->world.player_tile_range_y * 16));
            int rw = sim->world.player_tile_range_x * 16 * 2;
            int rh = sim->world.player_tile_range_y * 16 * 2;
            int flag24 = 1;
            /* The try/catch (Player.cs 22864-22876) treats an out-of-range
             * index like a null Sign. */
            if (sf && sf->value.kind == TR_CK_KIND_ARRAY && p->sign < sf->value.n
                && sf->value.u.seq.items[p->sign].kind == TR_CK_KIND_OBJECT) {
                tr_ck_value_t *obj = &sf->value.u.seq.items[p->sign];
                {
                    const tr_ck_value_t *sx = tr_ck_obj_field_fast(obj, "x");
                    const tr_ck_value_t *sy = tr_ck_obj_field_fast(obj, "y");
                    if (sx && sy && sx->kind == TR_CK_KIND_I32
                        && sy->kind == TR_CK_KIND_I32
                        && dust_rect_intersects(rx, ry, rw, rh, sx->u.i32 * 16,
                                                sy->u.i32 * 16, 32, 32))
                        flag24 = 0;
                }
            }
            if (flag24) {
                /* SoundEngine.PlaySound(11) is presentation. */
                p->sign = -1;
                sim->world.edit_sign = 0;
                rc = tr_tick_sim_intern_empty(sim, &sim->world.npc_chat_text);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (sim->world.edit_sign) {
            /* Player.cs 22884-22888. InputTextSign (text typing) is unbound. */
            if (p->sign == -1)
                sim->world.edit_sign = 0;
            else
                return fail_line(sim, "editSign InputTextSign Player.cs:22887");
        }
        if (sim->world.edit_chest)
            return fail_line(sim, "editSign/editChest Player.cs:22884");
        rc = minecart_hit_npcs(sim, p, i);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_tick_player_update_npc_collision(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_tick_player_apply_touch_damage(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
        /* TryToShimmerUnstuck Player.cs:23518. LocalInputCache is a struct
         * snapshot the tape never refreshes (unbound). */
        {
            int32_t ts = p->time_shimmering + (p->shimmering ? 1 : -10);
            if (ts < 0)
                ts = 0;
            if (ts > 7200)
                ts = 7200;
            p->time_shimmering = ts;
            if (ts >= 1200)
                return fail_line(sim, "ShimmerUnstuck Player.cs:23525");
        }
    }
    /* Player.cs:22967. */
    if (p->control_right) {
        p->release_right = 0;
    } else {
        p->release_right = 1;
        p->right_timer = 7;
    }
    if (p->control_left) {
        p->release_left = 0;
    } else {
        p->release_left = 1;
        p->left_timer = 7;
    }
    p->release_down = !p->control_down;
    if (p->right_timer > 0)
        p->right_timer--;
    else if (p->control_right)
        p->right_timer = 7;
    if (p->left_timer > 0)
        p->left_timer--;
    else if (p->control_left)
        p->left_timer = 7;
    rc = tr_tick_player_grapple_movement(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_tick_player_sticky_movement(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_player_check_drowning(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.cs:22995-23276 waterWalk reset, lava, wet, honey, shimmer. */
    return tr_player_lava_honey(sim, i);
}

static int section_collision(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t i)
{
    int rc;
    float num106;
    int falling;
    tr_vec2_t vector3;
    int ignore_plats;
    int flag27;
    int fall_through;
    int flag30;
    int flag28;
    int flag29;
    int cart;

    /* Player.cs:23278. */
    num106 = 1.0f + fabsf(p->velocity.x) / 3.0f;
    if (p->gfx_off_y > 0.0f) {
        p->gfx_off_y -= num106 * p->step_speed;
        if (p->gfx_off_y < 0.0f)
            p->gfx_off_y = 0.0f;
    } else if (p->gfx_off_y < 0.0f) {
        p->gfx_off_y += num106 * p->step_speed;
        if (p->gfx_off_y > 0.0f)
            p->gfx_off_y = 0.0f;
    }
    if (p->gfx_off_y > 32.0f)
        p->gfx_off_y = 32.0f;
    if (p->gfx_off_y < -32.0f)
        p->gfx_off_y = -32.0f;
    if (sim->world.my_player == i) {
        if (!p->ice_skate) {
            rc = check_ice_break(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = check_cracked_brick_break(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Player.cs:23300-23318: no slope or step movement while shimmering. */
    cart = p->mount.active && tr_mount_is_cart(p->mount.type);
    {
        int32_t mt = p->mount.type;
        flag27 = mt == 7 || mt == 8 || mt == 12 || mt == 44 || mt == 49;
    }
    if (p->shimmering)
        goto shimmer_skip_steps;
    if (!p->mount.active || p->mount.type != 48)
        slope_down_movement(sim, p);
    else
        p->sloping = 0;
    if (p->velocity.y == p->gravity
        && (!p->mount.active || (!cart && p->mount.type != 48 && !flag27))) {
        rc = step_down(sim, p, v2(p->velocity.x, p->velocity.y));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->grav_dir == -1.0f) {
        if ((p->carpet_frame != -1 || p->velocity.y <= p->gravity) && !p->control_up) {
            tr_vec2_t vv = v2(p->velocity.x, p->velocity.y);
            rc = step_up(sim, p, &vv, -1, p->control_up);
            if (rc != TR_TICK_OK)
                return rc;
            p->velocity.x = vv.x;
            p->velocity.y = vv.y;
        }
    } else if ((p->carpet_frame != -1 || p->velocity.y >= p->gravity) && !p->control_down
               && !cart && !flag27 && p->grappling[0] == -1) {
        tr_vec2_t vv = v2(p->velocity.x, p->velocity.y);
        rc = step_up(sim, p, &vv, 1, p->control_up);
        if (rc != TR_TICK_OK)
            return rc;
        p->velocity.x = vv.x;
        p->velocity.y = vv.y;
    }
shimmer_skip_steps:
    p->old_position = p->position;
    p->old_direction = p->direction;
    falling = 0;
    if (p->velocity.y > p->gravity)
        falling = 1;
    if (p->velocity.y < 0.0f - p->gravity)
        falling = 1;
    vector3 = v2(p->velocity.x, p->velocity.y);
    p->slide_dir = 0;
    ignore_plats = 0;
    fall_through = p->control_down;
    if (p->grav_dir == -1.0f
        || (p->mount.active && (cart || p->mount.type == 12 || p->mount.type == 7 || p->mount.type == 8
                                || p->mount.type == 23 || p->mount.type == 44 || p->mount.type == 48))
        || p->going_down_with_grapple || p->pulley) {
        ignore_plats = 1;
        fall_through = 1;
    }
    flag28 = p->on_track;
    p->on_track = 0;
    flag29 = 0;
    if (cart) {
        /* Player.cs 23343-23387; sounds skipped. */
        float num107;
        uint8_t bits = 0;
        p->fart_kart_cloud_delay = p->fart_kart_cloud_delay - 1 > 0 ? p->fart_kart_cloud_delay - 1 : 0;
        num107 = (p->ignore_water || p->merman) ? 1.0f
            : (p->shimmer_wet ? 0.25f : (p->honey_wet ? 0.25f : (!p->wet ? 1.0f : 0.5f)));
        p->velocity.x *= num107;
        p->velocity.y *= num107;
        rc = tr_minecart_track_collision(sim, p, &p->position.x, &p->position.y, &p->velocity.x,
                                         &p->velocity.y, &p->last_boost, p->width, p->height,
                                         p->control_down, p->control_up, p->fall_start2, 0, &bits);
        if (rc != TR_TICK_OK)
            return rc;
        if (bits & 1u) {
            float g = 0.0f;
            p->on_track = 1;
            rc = tr_minecart_track_rotation(sim, p, &p->full_rotation,
                                            p->position.x + p->velocity.x,
                                            p->position.y + p->velocity.y, p->width, p->height,
                                            p->control_down, p->control_up, &g);
            if (rc != TR_TICK_OK)
                return rc;
            p->gfx_off_y = g;
            p->full_rotation_origin.x = (float)(p->width / 2);
            p->full_rotation_origin.y = (float)p->height;
        }
        /* MinecartJumpingSound / BumperSound (Player.cs 23352-23368): the
         * fart carts' JumpingSoundFart / BumperSoundFart spawn the cloud. */
        if (flag28 && !p->on_track && (p->mount.type == 51 || p->mount.type == 53)) {
            rc = tr_minecart_spawn_fart_cloud(sim, p, p->position.x, p->position.y, p->width,
                                              p->height, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (bits & (1u << 1)) {
            if (p->control_left || p->control_right)
                p->cart_flip = p->cart_flip ? 0 : 1;
            if (p->velocity.x > 0.0f)
                p->direction = 1;
            else if (p->velocity.x < 0.0f)
                p->direction = -1;
            if (p->mount.type == 51 || p->mount.type == 53) {
                rc = tr_minecart_spawn_fart_cloud(sim, p, p->position.x, p->position.y,
                                                  p->width, p->height, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        p->velocity.x /= num107;
        p->velocity.y /= num107;
        if ((bits & (1u << 3)) && p->who_am_i == sim->world.my_player)
            flag29 = 1;
        if (bits & (1u << 2)) {
            int ok = 1;
            float rs = tr_mount_run_speed(p, &ok);
            if (!ok)
                return fail_line(sim, "cartRampTime super cart RunSpeed Mount.cs:307");
            p->cart_ramp_time = (int32_t)(fabsf(p->velocity.x) / rs * 20.0f);
        }
        if (bits & (1u << 4))
            p->track_boost -= 4.0f;
        if (bits & (1u << 5))
            p->track_boost += 4.0f;
    }
    flag30 = p->who_am_i == sim->world.my_player && !p->mount.active;
    (void)flag30;
    if (p->vortex_debuff) {
        /* Player.cs:23387-23388: Center.X % 120 / 120 * 2pi. */
        float cxv = p->position.x + (float)(p->width / 2);
        p->velocity.y = p->velocity.y * 0.8f
            + (float)cos((double)(fmodf(cxv, 120.0f) / 120.0f * (3.14159274f * 2.0f))) * 5.0f
                * 0.2f;
    }
    if (p->tongued) {
        /* Player.cs 23389-23392 (critters lane): no collision while pulled. */
        p->position.x += p->velocity.x;
        p->position.y += p->velocity.y;
    } else if (p->shimmer_wet || p->shimmering) {
        rc = tr_player_shimmer_collision(sim, i, fall_through, ignore_plats, p->shimmering);
    } else if (p->honey_wet && !p->ignore_water) {
        rc = tr_player_honey_collision(sim, i);
    } else if (p->wet && !p->merman && !p->ignore_water && !p->trident) {
        rc = tr_player_water_collision(sim, i);
    } else {
        rc = dry_collision(sim, p, fall_through, ignore_plats);
        /* Player.cs:23411 slime mounts collide again with X zeroed;
         * SlimeDontHyperJump (Player.cs:2875). */
        if (rc == TR_TICK_OK && slime_mount(p) && p->velocity.y != 0.0f
            && !(p->wet_slime > 0 && !p->control_jump)) {
            float vx = p->velocity.x;
            p->velocity.x = 0.0f;
            rc = dry_collision(sim, p, fall_through, ignore_plats);
            p->velocity.x = vx;
        }
        if (rc == TR_TICK_OK && p->mount.active && p->mount.type == 43 && p->velocity.y != 0.0f) {
            /* Player.cs 23418-23423. */
            float vx = p->velocity.x;
            p->velocity.x = 0.0f;
            rc = dry_collision(sim, p, fall_through, ignore_plats);
            p->velocity.x = vx;
        }
    }
    if (rc != TR_TICK_OK)
        return rc;
    rc = update_touching_and_bounce(sim, p, i, falling);
    if (rc != TR_TICK_OK)
        return rc;
    if (!p->shimmering && !p->tongued) {
        rc = sloping_collision(sim, p, fall_through, ignore_plats);
        if (rc != TR_TICK_OK)
            return rc;
        if (!p->sitting.is_sitting && !p->sleeping.is_sleeping) {
            rc = step_conveyor_belt(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* AchievementsHelper.HandleRunning has no tape state. Player.cs:23434. */
    if (flag29)
        return fail_line(sim, "Minecart.HitTrackSwitch Wiring.HitSwitch Player.cs:23440");
    if (vector3.x != p->velocity.x) {
        if (vector3.x < 0.0f)
            p->slide_dir = -1;
        else if (vector3.x > 0.0f)
            p->slide_dir = 1;
    }
    if (p->grav_dir == 1.0f && sim->world.collision_up) {
        p->velocity.y = 0.01f;
        if (!p->merman)
            p->jump = 0;
    } else if (p->grav_dir == -1.0f && sim->world.collision_down) {
        p->velocity.y = -0.01f;
        if (!p->merman)
            p->jump = 0;
    }
    if (p->velocity.y == 0.0f && p->grappling[0] == -1) {
        rc = tr_player_floor_visuals(sim, p, falling);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->who_am_i == sim->world.my_player && !p->shimmering) {
        rc = tr_tick_player_switch_tiles(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = tr_player_update_player_position(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    return borders_movement(sim, p);
}

static int manage_right_click_features(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.ItemCheck_ManageRightClickFeatures Player.cs:25402. CaptureManager
     * is inactive; _projectilesToInteractWith is empty on the tape (the
     * list is cleared and CurrentFrameFlags is false). */
    const tr_tick_item_t *it = held_item(p);
    int32_t type = it->type;
    int flag = p->selected_item != 58 && p->control_use_tile
        && sim->world.my_player == p->who_am_i && !p->tile_interaction_happened
        && p->release_use_item && !p->control_use_item && !p->mouse_interface
        && !sim->world.hovering_over_an_npc && !sim->world.smart_interact_showing_genuine;
    int flag2 = flag;
    int should_guard;
    if (!tr_item_sets_items_that_allow_repeated_right_click(type)
        && !sim->world.mouse_right_release)
        flag2 = 0;
    if (flag2 && p->alt_function_use == 0) {
        if (p->item_time == 0 && p->item_animation == 0) {
            /* Player.cs:25424-25499. PlaySound draws nothing. */
            int32_t to = -1;
            switch (type) {
            case 5324: to = 5329; break;
            case 5329: to = 5330; break;
            case 5330: to = 5324; break;
            case 4346: to = 5391; break;
            case 5391: to = 4346; break;
            case 5325: to = 4131; break;
            case 4131: to = 5325; break;
            case 5323: to = 5455; break;
            case 5455: to = 5323; break;
            case 4767: to = 5453; break;
            case 5453: to = 4767; break;
            case 5309: to = 5454; break;
            case 5454: to = 5309; break;
            case 5358: to = 5360; break;
            case 5360: to = 5361; break;
            case 5361: to = 5359; break;
            case 5359: to = 5358; break;
            case 5437: to = 5358; break;
            default: break;
            }
            if (to != -1) {
                /* Item.ChangeItemType Item.cs:47373 keeps favorited. */
                tr_tick_item_t *ci = &p->inventory[p->selected_item];
                uint8_t fav = ci->favorited;
                p->release_use_tile = 0;
                sim->world.mouse_right_release = 0;
                TR_TRY(tr_item_set_defaults_in_place(ci, (uint32_t)to));
                /* SetDefaults at netMode 0 reserves the item for myPlayer
                 * (Item.cs:48335); the dumped table holds 255. */
                ci->player_index_the_item_is_reserved_for = sim->world.my_player;
                ci->favorited = fav;
                TR_TRY(tr_recipe_find_recipes(sim, p));
                it = held_item(p);
                type = it->type;
            }
        }
        if (type == 3384) {
            /* Portal Gun: right click is the alternate use. Player.cs 25502-25505. */
            p->alt_function_use = 1;
            p->control_use_item = 1;
        } else if (type == 3858 || type == 4673 || (type == 3852 && p->item_animation == 0)) {
            return fail_line(sim, "right-click altFunctionUse Player.cs:25507");
        }
        /* Player.cs 25523-25534: summon staves' right click (minion target,
         * turret clear) becomes the alternate use. */
        if (it->shoot > 0 && (tr_proj_sets_turret_feature(it->shoot)
                              || tr_proj_sets_minion_targetting_feature(it->shoot))) {
            p->alt_function_use = 1;
            p->control_use_item = 1;
        }
    }
    if (!p->control_use_item && p->alt_function_use == 1)
        p->alt_function_use = 0;
    /* ItemCheck_ManageRightClickFeatures_ShieldRaise Player.cs:25545. The
     * tape sets only PlayerInput.Triggers.Current (LuminiteTickTape.cs:573),
     * so JustPressed.MouseRight stays false: the guard needs itemAnimation 0. */
    should_guard = flag && (type == 3823 || type == 4760) && p->has_raisable_shield
        && !p->mount.active && p->item_animation == 0;
    if (p->shield_parry_cooldown > 0) {
        p->shield_parry_cooldown--;
        if (p->shield_parry_cooldown == 0) {
            /* Player.cs:25561-25567. PlaySound(25) draws nothing. */
            int32_t i;
            float cx = p->position.x + (float)(p->width / 2);
            float cy = p->position.y + (float)(p->height / 2);
            float ox = (float)(p->direction * 6 + (p->direction == -1 ? -10 : 0));
            for (i = 0; i < 10; i++) {
                int32_t slot;
                float scale = (float)tr_rng_next_range(&sim->main_rand, 10, 16, 25562u) * 0.1f;
                TR_TRY(tr_npc_dust_new(sim, cx + ox, cy + -14.0f, 10, 16, 45, 0.0f, 0.0f, 255,
                                       255, 100, 0, 127, scale, &slot));
                TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLight", 1));
                TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
                TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.5f, 0.5f));
            }
        }
    }
    if (p->shield_parry_time_left > 0 && ++p->shield_parry_time_left > 20)
        p->shield_parry_time_left = 0;
    /* TryTogglingShield Player.cs:25573. */
    if (should_guard != (p->shield_raised != 0)) {
        p->shield_raised = should_guard ? 1u : 0u;
        if (p->shield_raised) {
            if (p->shield_parry_cooldown == 0)
                p->shield_parry_time_left = 1;
            p->item_animation = 0;
            p->item_time = 0;
            p->reuse_delay = 0;
        } else {
            p->shield_parry_cooldown = 15;
            p->shield_parry_time_left = 0;
            /* ApplyAttackCooldown(20) Player.cs:37024. */
            if (p->attack_cd < 20)
                p->attack_cd = 20;
        }
    }
    return TR_TICK_OK;
}

static int section_item(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t i)
{
    int rc;
    int32_t stack;
    /* Player.cs:23465. */
    p->num_minions = 0;
    p->slots_minions = 0.0f;
    if (sim->world.net_mode != 2 && p->mount.type != 8) {
        rc = manage_right_click_features(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* ItemCheckWrapped Player.cs 25631-25672. Gamepad and smart-select
     * pointer are off on the tape. */
    stack = held_item(p)->stack;
    rc = tr_tick_player_item_check(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (stack != held_item(p)->stack) {
        rc = tr_recipe_find_recipes(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->item_animation == 0)
        p->last_visualized_selected_item = *held_item(p);
    rc = player_frame(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.cs 23472-23473. */
    if (p->mount.type == 8) {
        rc = tr_mount_use_drill(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->stat_life > p->stat_life_max2)
        p->stat_life = p->stat_life_max2;
    if (p->stat_mana > p->stat_mana_max2)
        p->stat_mana = p->stat_mana_max2;
    if (p->breath > p->breath_max)
        p->breath = p->breath_max;
    p->grappling[0] = -1;
    p->grap_count = 0;
    /* UpdateReleaseUseTile Player.cs:23813. */
    {
        int flag = !p->tile_interact_attempted;
        if (p->lock_tile_interactions_timer > 0 && !p->release_use_tile)
            flag = 0;
        p->release_use_tile = flag ? 1 : 0;
        if (p->lock_tile_interactions_timer > 0)
            p->lock_tile_interactions_timer--;
    }
    update_advanced_shadows(sim, p);
    return TR_TICK_OK;
}

/* Abort-mode Player.Update for a dead (or ghost) player: the oracle's
 * abort points (Player.cs:21230) lie past the dead return at 20524, so a
 * dead player runs UpdateMinionTarget and the dead branch, then returns. */
int tr_player_update_abort_dead(tr_tick_sim_t *sim, int32_t i, int *done)
{
    tr_tick_player_t *p = &sim->players[i];
    *done = 0;
    if (!p->dead && !p->ghost)
        return TR_TICK_OK;
    return section_pre_input(sim, p, i, done);
}

int tr_player_update_abort_pre_input(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_player_t *p = &sim->players[i];
    int done = 0;
    /* Alive path of the abort tail: Player.cs 20518-21085, between the
     * dead return and the 21104 fall block. The dead/ghost returns were
     * handled by tr_player_update_abort_dead, so done stays 0. */
    return section_pre_input(sim, p, i, &done);
}

int tr_player_update_full_tail(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_player_t *p;
    int rc;
    int done = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (i < 0 || i >= TR_TICK_SIM_PLAYER_CAP || i >= sim->player_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "player slot %d out of range", (int)i);
    if (i != sim->world.my_player)
        return fail_line(sim, "Player.Update remote slot Player.cs:20518");
    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Player.Update needs world tiles");
    p = &sim->players[i];
    if (p->mount.active && !tr_mount_supported(p->mount.type))
        return fail_line(sim, "Player.Update unported mount Player.cs:20535");

    rc = section_pre_input(sim, p, i, &done);
    if (rc != TR_TICK_OK || done)
        return rc;
    rc = section_targets(sim, p, i);
    if (rc != TR_TICK_OK)
        return rc;
    rc = section_effects(sim, p, i);
    if (rc != TR_TICK_OK)
        return rc;
    rc = section_equips(sim, p, i);
    if (rc != TR_TICK_OK)
        return rc;
    rc = section_movement(sim, p, i);
    if (rc != TR_TICK_OK)
        return rc;
    rc = section_interact(sim, p, i);
    if (rc != TR_TICK_OK)
        return rc;
    rc = section_collision(sim, p, i);
    if (rc != TR_TICK_OK)
        return rc;
    return section_item(sim, p, i);
}
