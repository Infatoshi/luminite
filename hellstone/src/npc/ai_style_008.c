/* Exact port of the inline aiStyle 8 caster body.
 * Oracle: NPC.cs 13791-14188 plus AI_AttemptToFindTeleportSpot at 12340-12400.
 * Census ai_styles.json style=8.
 * Fixtures reach type 24 (Fire Imp) and type 32 (Dark Caster). Other
 * registered types fail closed at the first unreached branch. */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/light.h"
#include "terraria/world/game_mode.h"
#include "terraria/projectile/projectile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static const int32_t k_style8_types[] = {
    24, 29, 32, 45, 172, 281, 282, 283, 284, 285, 286, 533
};

int tr_npc_style8_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style8_types) / sizeof(k_style8_types[0]); i++) {
        if (k_style8_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_008 NPC.cs %d", line);
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->wall_type || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static uint16_t tile_wall_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->wall_type[tr_tile_id(w, x, y)];
}

static int tile_lava(const tr_world_t *w, int32_t x, int32_t y)
{
    /* Tile.lava: (bTileHeader & 0x60) == 32. Tile.cs 400. Packed as type 1. */
    if (!tile_in(w, x, y))
        return 0;
    return (w->liquid[tr_tile_id(w, x, y)].flags & 3u) == (uint8_t)TR_LIQUID_LAVA;
}

static int any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n;

    /* NPC.AnyNPCs. NPC.cs 73327-73334. */
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}






static int desert_spirit_orb(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Curse orb 596 near the target. NPC.cs 13997-14031. */
    const tr_world_t *w = &sim->ck->world;
    const tr_tick_player_t *pl;
    int32_t ti = npc->target;
    float ncx, ncy, pcx, pcy, dx, dy;
    int32_t p1x, p1y, p2x, p2y, tries = 0;
    const int32_t num88 = 6, num89 = 6, num90 = 0, num91 = 2;

    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = &sim->players[ti];
    ncx = npc->position.x + (float)(npc->width / 2);
    ncy = npc->position.y + (float)(npc->height / 2);
    pcx = pl->position.x + (float)(pl->width / 2);
    pcy = pl->position.y + (float)(pl->height / 2);
    p1x = (int32_t)(ncx / 16.0f);
    p1y = (int32_t)(ncy / 16.0f);
    p2x = (int32_t)(pcx / 16.0f);
    p2y = (int32_t)(pcy / 16.0f);
    dx = pcx - ncx;
    dy = pcy - ncy;
    if ((float)sqrt((double)(dx * dx + dy * dy)) > 2000.0f)
        return TR_TICK_OK;
    while (tries < 50) {
        int32_t x, y;
        tries++;
        x = tr_rng_next_range(&sim->main_rand, p2x - num88, p2x + num88 + 1, 14012u);
        y = tr_rng_next_range(&sim->main_rand, p2y - num88, p2y + num88 + 1, 14013u);
        if (!tile_in(w, x, y))
            return fail_line(sim, 14014);
        if ((y < p2y - num90 || y > p2y + num90 || x < p2x - num90 || x > p2x + num90)
            && (y < p1y - num89 || y > p1y + num89 || x < p1x - num89 || x > p1x + num89)
            && !tile_nactive(w, x, y)) {
            int ok = !tile_lava(w, x, y);
            if (ok) {
                tr_collision_query_t cq;
                int solid = 0;
                tr_collision_query_init(&cq, w);
                cq.max_tiles_x = sim->world.max_tiles_x;
                cq.max_tiles_y = sim->world.max_tiles_y;
                if (tr_collision_solid_tiles(&cq, x - num91, x + num91, y - num91, y + num91,
                                             &solid) != TR_CQ_OK)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "SolidTiles curse orb NPC.cs 14020");
                ok = !solid;
            }
            if (ok) {
                int32_t slot = -1;
                int rc = tr_projectile_new(sim, (float)(x * 16 + 8), (float)(y * 16 + 8), 0.0f,
                                           0.0f, 596, 0, 1.0f, sim->world.my_player,
                                           (float)npc->target, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                return tr_npc_projectile_from_npc(sim, npc, slot);
            }
        }
    }
    return TR_TICK_OK;
}

static int dust_loop50(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                       uint32_t scale_site)
{
    /* Teleport dust. NPC.cs 13815-13865 and 13876-13926. Types 29/45 draw
     * the scale Next(1, 3) as an argument, before NewDust. */
    int i;
    int rc;
    int32_t t = npc->type;

    for (i = 0; i < 50; i++) {
        int32_t ds = 6000;

        if (t == 29 || t == 45) {
            float sc = (float)tr_rng_next_range(&sim->main_rand, 1, 3, scale_site);

            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                 npc->height, 27, 0.0f, 0.0f, 100, 0, 0, 0, 0, sc, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            /* NPC.cs 13820: the dust's own scale after NewDust's jitter. */
            if (rc == TR_TICK_OK && tr_npc_dust_get_scale(sim, ds) > 1.0f)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        } else if (t == 283 || t == 284) {
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                 npc->height, 173, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.4f);
        } else {
            int32_t dt = t == 32 ? 172 : (t == 285 || t == 286) ? 174
                : (t == 281 || t == 282) ? 175 : t == 172 ? 106 : t == 533 ? 27 : 6;
            float sc = (t == 32 || (t >= 281 && t <= 282) || t == 285 || t == 286)
                ? 1.5f : 2.5f;

            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                 npc->height, dt, 0.0f, 0.0f, 100, 0, 0, 0, 0, sc, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static void rect_union(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                       int32_t bx, int32_t by, int32_t bw, int32_t bh,
                       int32_t *ox, int32_t *oy, int32_t *ow, int32_t *oh)
{
    /* Rectangle.Union(ref value2, ref value, out value2) (NPC.cs 12382):
     * FNA writes result.X / result.Y before reading value1.Right / Bottom
     * (FNA Rectangle.cs 437-443), and result aliases value1, so the width
     * and height use the already-moved X and Y. */
    ax = ax < bx ? ax : bx;
    ay = ay < by ? ay : by;
    *ox = ax;
    *oy = ay;
    *ow = ((ax + aw) > (bx + bw) ? (ax + aw) : (bx + bw)) - ax;
    *oh = ((ay + ah) > (by + bh) ? (ay + ah) : (by + bh)) - ay;
}

static int attempt_teleport_spot_ex(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                    int32_t target_tile_x, int32_t target_tile_y,
                                    int32_t range, int32_t telefrag,
                                    float *out_x, float *out_y, int *found)
{
    const tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3 = 0;
    int flag = 0;
    float num4 = 20.0f;
    int32_t fluff = 1;

    /* NPC.AI_AttemptToFindTeleportSpot defaults. NPC.cs 12340-12400. */
    w = &sim->ck->world;
    num = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
    num2 = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) / 16;
    *found = 0;
    *out_x = 0.0f;
    *out_y = 0.0f;
    if (abs(num * 16 - target_tile_x * 16) + abs(num2 * 16 - target_tile_y * 16)
        > 2000) {
        num3 = 100;
        flag = 0;
    }
    while (!flag && num3 < 100) {
        int32_t num5;
        int32_t i;
        int32_t i_end;

        num3++;
        num5 = tr_rng_next_range(&sim->main_rand, target_tile_x - range,
                                 target_tile_x + range + 1, 12354u);
        i = tr_rng_next_range(&sim->main_rand, target_tile_y - range,
                              target_tile_y + range + 1, 12355u);
        i_end = target_tile_y + range;
        for (; i < i_end; i++) {
            int flag2;
            int solid;
            int cq;
            int32_t j;
            int32_t npl;
            int32_t rx;
            int32_t ry;
            int32_t rw;
            int32_t rh;

            if ((i >= num2 - 1 && i <= num2 + 1 && num5 >= num - 1
                 && num5 <= num + 1) || !tile_nactive(w, num5, i))
                continue;
            if (!tile_in(w, num5, i) || !tile_in(w, num5, i - 1))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "teleport tile OOB NPC.cs 12356");

            flag2 = 1;
            {
                int dungeon_caster = (npc->type == 32
                    || (npc->type >= 281 && npc->type <= 286));
                if (dungeon_caster) {
                    uint16_t wall = tile_wall_at(w, num5, i - 1);
                    if (wall >= 348)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                "wallDungeon OOB NPC.cs 12360");
                    if (!sim->world.wall_dungeon[wall]) {
                        if (!any_npcs(sim, 35))
                            flag2 = 0;
                    } else if (tile_lava(w, num5, i - 1)) {
                        flag2 = 0;
                    }
                } else if (tile_lava(w, num5, i - 1)) {
                    flag2 = 0;
                }
            }

            {
                uint16_t tt = tile_type_at(w, num5, i);
                if (tt >= 699)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "tileSolid type NPC.cs 12368");
                if (!flag2 || !sim->world.tile_solid[tt])
                    continue;
            }

            {
                tr_collision_query_t cqctx;
                tr_collision_query_init(&cqctx, w);
                cqctx.max_tiles_x = sim->world.max_tiles_x;
                cqctx.max_tiles_y = sim->world.max_tiles_y;
                cq = tr_collision_solid_tiles(&cqctx, num5 - fluff, num5 + fluff,
                                              i - 3 - fluff, i - 1, &solid);
                if (cq != TR_CQ_OK)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "SolidTiles teleport NPC.cs 12372");
                if (solid)
                    continue;
            }

            rx = num5 * 16 - telefrag * 16;
            ry = i * 16 - telefrag * 16;
            rw = 16 + telefrag * 16 * 2;
            rh = 16 + telefrag * 16 * 2;
            npl = sim->player_count;
            if (npl > TR_TICK_SIM_PLAYER_CAP)
                npl = TR_TICK_SIM_PLAYER_CAP;
            for (j = 0; j < npl; j++) {
                const tr_tick_player_t *pl = &sim->players[j];
                int32_t hx;
                int32_t hy;
                int32_t mx;
                int32_t my;
                int32_t ux;
                int32_t uy;
                int32_t uw;
                int32_t uh;

                if (!pl->active || pl->dead || pl->ghost)
                    continue;
                hx = tr_f32_to_i32(pl->position.x);
                hy = tr_f32_to_i32(pl->position.y);
                mx = hx + tr_f32_to_i32(pl->velocity.x * num4);
                my = hy + tr_f32_to_i32(pl->velocity.y * num4);
                rect_union(mx, my, pl->width, pl->height, hx, hy, pl->width,
                           pl->height, &ux, &uy, &uw, &uh);
                if (rect_intersects(rx, ry, rw, rh, ux, uy, uw, uh)) {
                    flag2 = 0;
                    flag = 0;
                    break;
                }
            }
            if (flag2) {
                *out_x = (float)num5;
                *out_y = (float)i;
                flag = 1;
            }
            break;
        }
    }
    *found = flag;
    return TR_TICK_OK;
}

static int attempt_teleport_spot(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 int32_t target_tile_x, int32_t target_tile_y,
                                 float *out_x, float *out_y, int *found)
{
    return attempt_teleport_spot_ex(sim, npc, target_tile_x, target_tile_y, 20, 5,
                                    out_x, out_y, found);
}

/* AI_AttemptToFindTeleportSpot with range / telefrag arguments (fluff 1,
 * not centred, not in air). Chaos Elemental uses (20, 9). */
int tr_npc_attempt_teleport_spot(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 int32_t target_tile_x, int32_t target_tile_y,
                                 int32_t range, int32_t telefrag,
                                 float *out_x, float *out_y, int *found)
{
    return attempt_teleport_spot_ex(sim, npc, target_tile_x, target_tile_y, range,
                                    telefrag, out_x, out_y, found);
}

static int cast_projectile(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Dungeon casters 281-286 (NPC.cs 14034-14079) and the Rune Wizard
     * 172 (14095-14109) shoot instead of spawning a spell NPC. */
    int32_t t = npc->type, ti = npc->target, slot = -1;
    const tr_tick_player_t *pl;
    float sx, sy, dx, dy, speed, len;
    int32_t dmg, ptype;
    int rc;

    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        return fail_line(sim, 14043);
    pl = &sim->players[ti];
    if (t == 172) {
        speed = 10.0f;
        sx = npc->position.x + (float)npc->width * 0.5f;
        sy = npc->position.y + (float)npc->height * 0.5f;
        dx = pl->position.x + (float)pl->width * 0.5f - sx
            + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 14099u);
        dy = pl->position.y + (float)pl->height * 0.5f - sy
            + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 14100u);
        dmg = 40;
        ptype = 129;
    } else {
        speed = (t == 285 || t == 286) ? 8.0f : (t == 281 || t == 282) ? 4.0f : 6.0f;
        sx = npc->position.x + (float)npc->width * 0.5f;
        sy = npc->position.y;
        dx = pl->position.x + (float)pl->width * 0.5f - sx;
        dy = pl->position.y + (float)pl->height * 0.5f - sy;
        if (t == 283 || t == 284) {
            dx += (float)tr_rng_next_range(&sim->main_rand, -30, 31, 14045u);
            dy += (float)tr_rng_next_range(&sim->main_rand, -30, 31, 14046u);
            dx -= pl->velocity.x * 10.0f;
            dy -= pl->velocity.y * 10.0f;
        }
        dmg = 30;
        ptype = 290;
        if (t == 285 || t == 286) {
            ptype = 291;
            dmg = 40;
        }
        if (t == 281 || t == 282) {
            ptype = 293;
            dmg = 40;
        }
        /* GetAttackDamage_ForProjectiles(dmg, dmg * 0.8f), NPC.cs 1188-1195. */
        dmg = (int32_t)((float)dmg + ((float)dmg * 0.8f - (float)dmg)
                        * (tr_main_expert_mode(sim) ? 1.0f : 0.0f));
    }
    len = (float)sqrt((double)(dx * dx + dy * dy));
    len = speed / len;
    dx *= len;
    dy *= len;
    rc = tr_projectile_new(sim, sx, sy, dx, dy, ptype, dmg, 0.0f, sim->world.my_player, 0.0f,
                           0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
        /* GetSpawnSource_ForProjectile: ApplyStatsFromSource and
         * FindBannerToAssociateTo for an NPC parent (Projectile.TML.cs
         * 119-123, Projectile.cs 9381-9388). */
        sim->projectiles[slot].original_damage = sim->projectiles[slot].damage;
        sim->projectiles[slot].banner_id_to_respond_to =
            tr_item_npc_to_banner(npc->net_id >= -10 ? npc->net_id : npc->type);
        sim->projectiles[slot].time_left = 300;
        if (ptype == 291) {
            sim->projectiles[slot].ai[0] = pl->position.x + (float)(pl->width / 2);
            sim->projectiles[slot].ai[1] = pl->position.y + (float)(pl->height / 2);
            sim->projectiles[slot].net_update = 1;
        }
    }
    npc->local_ai[0] = 0.0f;
    return TR_TICK_OK;
}

static int do_cast(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t nx;
    int32_t ny;
    int32_t spawn_type;
    int32_t slot;
    int rc;

    /* NPC.cs 14081-14113. Types 24 and 32 spawn spell NPCs, not projectiles. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if ((npc->type >= 281 && npc->type <= 286) || npc->type == 172)
        return cast_projectile(sim, npc);
    if (npc->type == 29 || npc->type == 45 || npc->type == 32) {
        nx = tr_f32_to_i32(npc->position.x) + npc->width / 2;
        ny = tr_f32_to_i32(npc->position.y) - 8;
        /* NPC.cs 14086-14092: Chaos Ball 30, Shadowflame 665, Water Sphere 33. */
        spawn_type = npc->type == 29 ? 30 : npc->type == 45 ? 665 : 33;
    } else {
        nx = tr_f32_to_i32(npc->position.x) + npc->width / 2
            + npc->direction * 8;
        ny = tr_f32_to_i32(npc->position.y) + 20;
        spawn_type = 25;
    }
    rc = tr_npc_new(sim, nx, ny, spawn_type, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                    &slot);
    if (rc != TR_TICK_OK)
        return rc;
    (void)slot;
    return TR_TICK_OK;
}

static int idle_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 14119-14185. Sound and lighting are presentation. */
    int rc = TR_TICK_OK;
    int32_t ds = 6000;
    float px = npc->position.x, py = npc->position.y + 2.0f;
    float svx = npc->velocity.x * 0.2f, svy = npc->velocity.y * 0.2f;

    if (npc->type == 29 || npc->type == 45) {
        if (tr_rng_next_max(&sim->main_rand, 5, 14120u) == 0) {
            rc = tr_npc_dust_new(sim, px, py, npc->width, npc->height, 27, svx, svy,
                                 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 1.0f);
            if (rc == TR_TICK_OK) {
                /* velocity.Y = -2f, a plain store. */
                tr_ck_value_t *d = tr_npc_dust_obj(sim, ds);
                tr_ck_value_t *v = NULL;
                int32_t k;

                for (k = 0; d && d->kind == TR_CK_KIND_OBJECT && k < d->n; k++)
                    if (d->u.object.names[k]
                        && strcmp(d->u.object.names[k], "velocity") == 0)
                        v = &d->u.object.fields[k];
                if (v && v->kind == TR_CK_KIND_VEC2)
                    v->u.vec2.y = -2.0f;
                /* The tree pool is still the live copy; mirror the slot into
                 * sim->dust[] for the typed readers landing later. */
                rc = tr_world_dust_typed_sync_slot(sim, ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return rc;
    }
    if (npc->type == 32) {
        if (tr_rng_next_max(&sim->main_rand, 3, 14128u) != 0) {
            rc = tr_npc_dust_new(sim, px, py, npc->width, npc->height, 172, svx, svy,
                                 100, 0, 0, 0, 0, 0.9f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -1.0f);
        }
        return rc;
    }
    if (npc->type == 172) {
        /* NPC.cs 14136-14150. */
        int32_t n = npc->alpha == 255 ? 2 : 1, k;
        for (k = 0; k < n; k++) {
            if (tr_rng_next_max(&sim->main_rand, 255, 14141u) > 255 - npc->alpha) {
                float f;
                rc = tr_npc_dust_new(sim, px, py, npc->width, npc->height, 106, svx, svy,
                                     100, 0, 0, 0, 0, 1.2f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK) {
                    f = 0.1f + (float)tr_rng_next_max(&sim->main_rand, 30, 14144u) * 0.01f;
                    rc = tr_npc_dust_scale_velocity(sim, ds, f, 1.0f);
                }
                if (rc == TR_TICK_OK) {
                    f = 0.1f + (float)tr_rng_next_max(&sim->main_rand, 30, 14145u) * 0.01f;
                    rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f, f);
                }
                if (rc == TR_TICK_OK) {
                    f = 1.0f + (float)tr_rng_next_max(&sim->main_rand, 6, 14147u) * 0.1f;
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", tr_npc_dust_get_scale(sim, ds) * f);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return rc;
    }
    if (npc->type == 283 || npc->type == 284) {
        /* NPC.cs 14152-14157. */
        if (tr_rng_next_max(&sim->main_rand, 2, 14153u) == 0) {
            rc = tr_npc_dust_new(sim, px, py, npc->width, npc->height, 173, 0.0f, 0.0f,
                                 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        }
        return rc;
    }
    if (npc->type == 285 || npc->type == 286) {
        /* NPC.cs 14159-14166. */
        if (tr_rng_next_max(&sim->main_rand, 2, 14160u) == 0) {
            rc = tr_npc_dust_new(sim, px, py, npc->width, npc->height, 174, svx, svy,
                                 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.4f, 0.4f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -0.7f);
        }
        return rc;
    }
    if (npc->type == 281 || npc->type == 282) {
        /* NPC.cs 14168-14175. */
        if (tr_rng_next_max(&sim->main_rand, 2, 14169u) == 0) {
            rc = tr_npc_dust_new(sim, px, py, npc->width, npc->height, 175, svx, svy,
                                 100, 0, 0, 0, 0, 0.1f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.2f);
        }
        return rc;
    }
    if (npc->type == 533) /* AddLight(Top). NPC.cs 14177-14178 */
        return tr_light_add_pos(sim, npc->position.x + npc->net_offset.x
                                         + (float)(npc->width / 2),
                                npc->position.y + npc->net_offset.y, 0.6f, 0.6f, 0.3f);
    if (tr_rng_next_max(&sim->main_rand, 2, 14180u) == 0) {
        rc = tr_npc_dust_new(sim, px, py, npc->width, npc->height, 6, svx, svy, 100,
                             0, 0, 0, 0, 2.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    }
    return rc;
}

int tr_npc_ai_style_008(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t ti;
    const tr_tick_player_t *pl;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_008 has no sim");
    type = npc->type;
    if (type != 24 && type != 32 && type != 29 && type != 45 && type != 172
        && !(type >= 281 && type <= 286) && type != 533)
        return fail_line(sim, 13791);

    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    npc->velocity.x *= 0.93f;
    if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
        npc->velocity.x = 0.0f;

    if (npc->ai[0] == 0.0f)
        npc->ai[0] = 500.0f;

    if (type == 172) {
        /* Rune Wizard fades in. NPC.cs 13801-13807. */
        if (npc->alpha < 255)
            npc->alpha++;
        if (npc->just_hit)
            npc->alpha = 0;
    }

    if (npc->ai[2] != 0.0f && npc->ai[3] != 0.0f) {
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        if (type == 172)
            npc->alpha = 255; /* NPC.cs 13811-13812 */
        rc = dust_loop50(sim, npc, 13817u);
        if (rc != TR_TICK_OK)
            return rc;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        npc->position.x = npc->ai[2] * 16.0f - (float)(npc->width / 2) + 8.0f;
        npc->position.y = npc->ai[3] * 16.0f - (float)npc->height;
        npc->net_offset.x = 0.0f;
        npc->net_offset.y = 0.0f;
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
        rc = dust_loop50(sim, npc, 13878u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    npc->ai[0] += 1.0f;
    if (type == 533) {
        /* NPC.cs 13945-13950. */
        if (npc->ai[0] == 180.0f) {
            npc->ai[1] = 181.0f;
            npc->net_update = 1;
        }
    } else if (type == 283 || type == 284) {
        /* NPC.cs 13930-13937. */
        float a = npc->ai[0];
        if (a == 100.0f || a == 150.0f || a == 200.0f || a == 250.0f || a == 300.0f) {
            npc->ai[1] = 30.0f;
            npc->net_update = 1;
        }
        if (npc->ai[0] >= 450.0f)
            npc->ai[0] = 700.0f;
    } else if (type == 172) {
        /* NPC.cs 13939-13944. */
        float a = npc->ai[0];
        if (a == 75.0f || a == 150.0f || a == 225.0f || a == 300.0f || a == 375.0f
            || a == 450.0f) {
            npc->ai[1] = 30.0f;
            npc->net_update = 1;
        }
    } else if (type == 281 || type == 282) {
        /* NPC.cs 13951-13959. */
        float a = npc->ai[0];
        if (a == 100.0f || a == 120.0f || a == 140.0f || a == 200.0f || a == 220.0f
            || a == 240.0f || a == 300.0f || a == 320.0f || a == 340.0f) {
            npc->ai[1] = 30.0f;
            npc->net_update = 1;
        }
        if (npc->ai[0] >= 540.0f)
            npc->ai[0] = 700.0f;
    } else {
        /* NPC.cs 13961-13965. For-the-worthy imp enrage while WoF lives. */
        if (sim->world.get_good_world && type == 24 && any_npcs(sim, 113)) {
            npc->ai[0] += 1.0f;
            if (fmodf(npc->ai[0], 2.0f) == 1.0f)
                npc->ai[0] -= 1.0f;
        }
        if (npc->ai[0] == 100.0f || npc->ai[0] == 200.0f || npc->ai[0] == 300.0f) {
            npc->ai[1] = 30.0f;
            npc->net_update = 1;
        }
    }

    if ((type == 285 || type == 286) && npc->ai[0] > 400.0f)
        npc->ai[0] = 650.0f; /* NPC.cs 13973-13974 */
    if (type == 533 && npc->ai[0] >= 360.0f)
        npc->ai[0] = 650.0f; /* NPC.cs 13976-13977 */

    if (npc->ai[0] >= 650.0f && sim->world.net_mode != 1) {
        float chosen_x;
        float chosen_y;
        int found;

        npc->ai[0] = 1.0f;
        ti = npc->target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        pl = &sim->players[ti];
        rc = attempt_teleport_spot(
            sim, npc,
            tr_f32_to_i32(pl->position.x + (float)(pl->width / 2)) / 16,
            tr_f32_to_i32(pl->position.y + (float)(pl->height / 2)) / 16,
            &chosen_x, &chosen_y, &found);
        if (rc != TR_TICK_OK)
            return rc;
        if (found) {
            npc->ai[1] = 20.0f;
            npc->ai[2] = chosen_x;
            npc->ai[3] = chosen_y;
        }
        npc->net_update = 1;
    }

    if (npc->ai[1] > 0.0f) {
        npc->ai[1] -= 1.0f;
        if (type == 533) {
            if (fmodf(npc->ai[1], 30.0f) == 0.0f && npc->ai[1] / 30.0f < 5.0f
                && sim->world.net_mode != 1) {
                rc = desert_spirit_orb(sim, npc);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (npc->ai[1] == 25.0f) {
            rc = do_cast(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    rc = idle_dust(sim, npc);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}

int tr_npc_find_frame_style8(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 24: VanillaFindFrame NPC.cs 58433-58491.
     * Type 32: VanillaFindFrame NPC.cs 58492-58514. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    type = npc->type;
    if (type == 24) {
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
        }
        if (npc->ai[1] > 0.0f) {
            if (npc->frame.y < 4)
                npc->frame_counter = 0.0;
            npc->frame_counter += 1.0;
            if (npc->frame_counter <= 4.0)
                npc->frame.y = num * 4;
            else if (npc->frame_counter <= 8.0)
                npc->frame.y = num * 5;
            else if (npc->frame_counter <= 12.0)
                npc->frame.y = num * 6;
            else if (npc->frame_counter <= 16.0)
                npc->frame.y = num * 7;
            else if (npc->frame_counter <= 20.0)
                npc->frame.y = num * 8;
            else {
                npc->frame.y = num * 9;
                npc->frame_counter = 100.0;
            }
        } else {
            npc->frame_counter += 1.0;
            if (npc->frame_counter <= 4.0)
                npc->frame.y = 0;
            else if (npc->frame_counter <= 8.0)
                npc->frame.y = num;
            else if (npc->frame_counter <= 12.0)
                npc->frame.y = num * 2;
            else {
                npc->frame.y = num * 3;
                if (npc->frame_counter >= 16.0)
                    npc->frame_counter = 0.0;
            }
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 533) {
        /* Desert Spirit. NPC.cs 53184-53192. */
        if (npc->velocity.y == 0.0f && npc->direction != 0)
            npc->sprite_direction = npc->direction;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 48.0)
            npc->frame_counter = 0.0;
        npc->frame.y = (int32_t)(npc->frame_counter / 6.0) * num;
        if (npc->ai[1] > 0.0f)
            npc->frame.y += num * 8;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 29 || type == 32 || type == 45 || type == 172 || (type >= 281 && type <= 286)) {
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
        }
        npc->frame.y = 0;
        if (npc->velocity.y != 0.0f)
            npc->frame.y += num * 2;
        else if (npc->ai[1] > 0.0f)
            npc->frame.y += num;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-8 type NPC.cs 58433");
}
