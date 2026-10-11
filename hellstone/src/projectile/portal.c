/* Portal Gun: PortalHelper.TryPlacingPortal for the bolt 601, the portal 602
 * (aiStyle 114) and the 601 Kill visuals.
 * Oracle: GameContent/PortalHelper.cs 180-509, Projectile.cs 14205-14217
 * (601 OnTileCollide), 26686-26721 (AI_114), 52171-52185 (601 Kill).
 *
 * TryGoingThroughPortals for NPCs (tr_projectile_portal_try_npc) teleports
 * through a linked pair; the oracle runs PortalHelper.UpdatePortalPoints
 * (Main.cs 14871) since strip 0107; players go through
 * tr_projectile_portal_try_player (Player.TryPortalJumping). Lighting and
 * sound are presentation.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI_F 3.14159274f

int tr_projectile_style114_supported_type(int32_t type)
{
    return type == 602;
}

typedef struct {
    int ok;
    uint32_t bits;
    int32_t type;
} ptile_t;

static ptile_t tile_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    ptile_t t = { 0, 0, 0 };

    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return t;
    t.ok = 1;
    t.bits = w->state[tr_tile_id(w, x, y)].bits;
    t.type = (int32_t)w->tile_type[tr_tile_id(w, x, y)];
    return t;
}

static int t_active(ptile_t t)
{
    return t.ok && (t.bits & TR_STATE_ACTIVE) != 0;
}

static int t_type_ok(ptile_t t)
{
    return t.type >= 0 && t.type < 699;
}

static int solid_or_sloped(const tr_tick_sim_t *sim, ptile_t t)
{
    /* WorldGen.SolidOrSlopedTile. WorldGen.cs 51879-51885. */
    return t_active(t) && t_type_ok(t) && sim->world.tile_solid[t.type]
        && !sim->world.tile_solid_top[t.type] && !(t.bits & TR_STATE_ACTUATED);
}

static int32_t t_slope(ptile_t t)
{
    return (int32_t)((t.bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static int t_half(ptile_t t)
{
    return (t.bits & TR_STATE_HALF_BLOCK) != 0;
}

static int block_portals(const tr_tick_sim_t *sim, ptile_t t)
{
    /* PortalHelper.BlockPortals. PortalHelper.cs 260-266. */
    return t_active(t) && t_type_ok(t) && !sim->world.tile_cut[t.type]
        && !tr_tile_sets_breakable_when_placing(t.type) && sim->world.tile_solid[t.type];
}

static int can_place_on(const tr_tick_sim_t *sim, ptile_t t)
{
    /* PortalHelper.CanPlacePortalOn / DoesTileTypeSupportPortals. 244-258. */
    if (t.type == 496)
        return 0;
    return solid_or_sloped(sim, t);
}

static int is_valid_line(const tr_tick_sim_t *sim, int32_t px, int32_t py, int32_t xo, int32_t yo)
{
    /* PortalHelper.IsValidLine. PortalHelper.cs 230-242. HasSameSlope
     * compares halfBrick and slope (sTileHeader & 0x7400). */
    ptile_t t = tile_at(sim, px, py), t2 = tile_at(sim, px - xo, py - yo);
    ptile_t t3 = tile_at(sim, px + xo, py + yo);
    uint32_t m = TR_STATE_HALF_BLOCK | TR_STATE_SLOPE_MASK;

    if (block_portals(sim, tile_at(sim, px + yo, py - xo))
        || block_portals(sim, tile_at(sim, px + yo - xo, py - xo - yo))
        || block_portals(sim, tile_at(sim, px + yo + xo, py - xo + yo)))
        return 0;
    return can_place_on(sim, t) && can_place_on(sim, t2) && can_place_on(sim, t3)
        && (t2.bits & m) == (t.bits & m) && (t3.bits & m) == (t.bits & m);
}

static int find_valid_line(const tr_tick_sim_t *sim, int32_t px, int32_t py, int32_t xo,
                           int32_t yo, int32_t *bx, int32_t *by)
{
    /* PortalHelper.FindValidLine. PortalHelper.cs 209-228. */
    *bx = px;
    *by = py;
    if (is_valid_line(sim, px, py, xo, yo))
        return 1;
    if (is_valid_line(sim, px - xo, py - yo, xo, yo)) {
        *bx = px - xo;
        *by = py - yo;
        return 1;
    }
    if (is_valid_line(sim, px + xo, py + yo, xo, yo)) {
        *bx = px + xo;
        *by = py + yo;
        return 1;
    }
    return 0;
}

static int supported(const tr_tick_sim_t *sim, int32_t x, int32_t y, int kind, int32_t slope)
{
    /* PortalHelper.SupportedSlope / SupportedHalfbrick / SupportedNormal.
     * PortalHelper.cs 483-508. nactive() = active && !inActive. */
    ptile_t t = tile_at(sim, x, y);

    if (!t_active(t) || (t.bits & TR_STATE_ACTUATED) || !t_type_ok(t)
        || sim->world.tile_cut[t.type] || tr_tile_sets_breakable_when_placing(t.type)
        || !sim->world.tile_solid[t.type] || t.type == 496)
        return 0;
    if (kind == 0)
        return t_slope(t) == slope;
    if (kind == 1)
        return t_half(t);
    return !tr_tile_sets_not_really_solid(t.type) && !t_half(t) && t_slope(t) == 0;
}

static int32_t round_even(double x)
{
    /* Math.Round(double), MidpointRounding.ToEven. */
    double fl = floor(x), frac = x - fl;
    int32_t n = (int32_t)fl;

    if (frac > 0.5)
        return n + 1;
    if (frac < 0.5)
        return n;
    return (n & 1) == 0 ? n : n + 1;
}

static int supported_tiles_are_fine(const tr_tick_sim_t *sim, float cx, float cy, float angle,
                                    int *fine)
{
    /* PortalHelper.SupportedTilesAreFine. PortalHelper.cs 406-481. */
    int32_t px = (int32_t)cx >> 4, py = (int32_t)cy >> 4;
    int32_t num = round_even((double)(tr_projectile_wrap_angle(angle) / (PI_F / 4.0f)));
    int32_t n2, n3;

    switch (num) {
    case -2:
    case 2:
        n2 = num != 2 ? 1 : -1;
        n3 = 0;
        break;
    case 0:
    case 4:
        n2 = 0;
        n3 = num == 0 ? 1 : -1;
        break;
    case -3:
    case 3:
        n2 = num == -3 ? 1 : -1;
        n3 = -1;
        break;
    case -1:
    case 1:
        n2 = num == -1 ? 1 : -1;
        n3 = 1;
        break;
    default:
        *fine = 0; /* Main.NewText("Broken portal!") is presentation. */
        return TR_TICK_OK;
    }
    if (n2 != 0 && n3 != 0) {
        int32_t num4 = 3;

        if (n2 == -1 && n3 == 1)
            num4 = 5;
        if (n2 == 1 && n3 == -1)
            num4 = 2;
        if (n2 == 1 && n3 == 1)
            num4 = 4;
        num4--;
        *fine = supported(sim, px, py, 0, num4) && supported(sim, px + n2, py - n3, 0, num4)
            && supported(sim, px - n2, py + n3, 0, num4);
        return TR_TICK_OK;
    }
    if (n2 != 0) {
        if (n2 == 1)
            px--;
        *fine = supported(sim, px, py, 2, 0) && supported(sim, px, py - 1, 2, 0)
            && supported(sim, px, py + 1, 2, 0);
        return TR_TICK_OK;
    }
    if (n3 == 1)
        py--;
    if (!supported(sim, px, py, 2, 0) || !supported(sim, px + 1, py, 2, 0)
        || !supported(sim, px - 1, py, 2, 0))
        *fine = supported(sim, px, py, 1, 0) && supported(sim, px + 1, py, 1, 0)
            && supported(sim, px - 1, py, 1, 0);
    else
        *fine = 1;
    return TR_TICK_OK;
}

#define CS_EPS 2.71828175f /* Collision.Epsilon = (float)Math.E. Collision.cs 27. */

static int point_on_line(tr_tick_sim_t *sim, float px, float py, float ax, float ay, float bx,
                         float by, int *out)
{
    /* Collision.PointOnLine / DistFromSeg. Collision.cs 86-104. */
    double num = (double)(bx - ax), num2 = (double)(by - ay);
    double num3 = (double)(ax - px), num4 = (double)(ay - py);
    double num5 = sqrt(num * num + num2 * num2);

    if (num5 < (double)CS_EPS)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DistFromSeg point segment exception Collision.cs 93");
    *out = fabs(num * num4 - num3 * num2) / num5 < (double)CS_EPS;
    return TR_TICK_OK;
}

static int lines_intersect(tr_tick_sim_t *sim, float a1x, float a1y, float a2x, float a2y,
                           float b1x, float b1y, float b2x, float b2y, int *out)
{
    /* Collision.CheckLinevLine(...).Length != 0. Collision.cs 30-84, 106-150. */
    int ae = a1x == a2x && a1y == a2y, be = b1x == b2x && b1y == b2y;
    float num, num2, num3;

    *out = 0;
    if (ae && be) {
        *out = a1x == b1x && a1y == b1y;
        return TR_TICK_OK;
    }
    if (be)
        return point_on_line(sim, b1x, b1y, a1x, a1y, a2x, a2y, out);
    if (ae)
        return point_on_line(sim, a1x, a1y, b1x, b1y, b2x, b2y, out);
    num = (b2x - b1x) * (a1y - b1y) - (b2y - b1y) * (a1x - b1x);
    num2 = (a2x - a1x) * (a1y - b1y) - (a2y - a1y) * (a1x - b1x);
    num3 = (b2y - b1y) * (a2x - a1x) - (b2x - b1x) * (a2y - a1y);
    if (!(0.0f - CS_EPS < num3) || !(num3 < CS_EPS)) {
        float num4 = num / num3, num5 = num2 / num3;

        *out = 0.0f <= num4 && num4 <= 1.0f && 0.0f <= num5 && num5 <= 1.0f;
        return TR_TICK_OK;
    }
    if ((0.0f - CS_EPS < num && num < CS_EPS) || (0.0f - CS_EPS < num2 && num2 < CS_EPS)) {
        /* OneDimensionalIntersection(a1, a2, b1, b2) + FindOverlapPoints. */
        float dx = a2x - a1x, dy = a2y - a1y, r1, r2, lo, hi;

        if (fabsf(dx) > fabsf(dy)) {
            r1 = (b1x - a1x) / dx;
            r2 = (b2x - a1x) / dx;
        } else {
            r1 = (b1y - a1y) / dy;
            r2 = (b2y - a1y) / dy;
        }
        lo = r1 < r2 ? r1 : r2;
        hi = r1 < r2 ? r2 : r1;
        if (lo < 0.0f)
            lo = 0.0f;
        if (hi > 1.0f)
            hi = 1.0f;
        *out = !(lo > hi);
    }
    return TR_TICK_OK;
}

static void portal_edges(float x, float y, float angle, float *sx, float *sy, float *ex, float *ey)
{
    /* PortalHelper.GetPortalEdges. PortalHelper.cs 340-345. */
    float c = (float)cos((double)angle), s = (float)sin((double)angle);

    *sx = x + c * -22.0f;
    *sy = y + s * -22.0f;
    *ex = x + c * 22.0f;
    *ey = y + s * 22.0f;
}

static int add_portal(tr_tick_sim_t *sim, tr_tick_projectile_t *bolt, float x, float y,
                      float angle, int32_t form, int32_t direction)
{
    /* PortalHelper.AddPortal. PortalHelper.cs 281-292. */
    int32_t i, ps = 1000, me = sim->world.my_player;
    size_t pk = (size_t)(bolt - sim->projectiles);
    int fine = 0, rc = supported_tiles_are_fine(sim, x, y, angle, &fine);

    if (rc != TR_TICK_OK || !fine)
        return rc;
    for (i = 0; i < 1000 && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        /* RemoveMyOldPortal (294-303). */
        tr_tick_projectile_t *q = &sim->projectiles[i];

        if (q->active && q->type == 602 && q->owner == me && q->ai[1] == (float)form) {
            rc = tr_projectile_kill(sim, q);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        }
    }
    {
        /* RemoveIntersectingPortals (305-321). NetMessage 95 is netMode != 0. */
        float sx, sy, ex, ey;

        portal_edges(x, y, angle, &sx, &sy, &ex, &ey);
        for (i = 0; i < 1000 && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
            tr_tick_projectile_t *q = &sim->projectiles[i];
            float s2x, s2y, e2x, e2y;
            int hit = 0;

            if (!q->active || q->type != 602)
                continue;
            portal_edges(q->position.x + (float)(q->width / 2),
                         q->position.y + (float)(q->height / 2), q->ai[0], &s2x, &s2y, &e2x,
                         &e2y);
            rc = lines_intersect(sim, sx, sy, ex, ey, s2x, s2y, e2x, e2y, &hit);
            if (rc == TR_TICK_OK && hit)
                rc = tr_projectile_kill(sim, q);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    rc = tr_projectile_new(sim, x, y, 0.0f, 0.0f, 602, 0, 0.0f, me, angle, (float)form, 0.0f,
                           &ps);
    if (rc != TR_TICK_OK)
        return rc;
    if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
        /* Projectile.InheritSource(bolt): parent crit and armor pen stack. */
        sim->projectiles[ps].crit += bolt->crit;
        sim->projectiles[ps].armor_penetration += bolt->armor_penetration;
        sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
        sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
        sim->projectiles[ps].direction = direction;
        sim->projectiles[ps].net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_projectile_try_placing_portal(tr_tick_sim_t *sim, tr_tick_projectile_t *bolt, float vx,
                                     float vy)
{
    /* PortalHelper.TryPlacingPortal. PortalHelper.cs 180-207. */
    static const float k_ex[4] = { 0.0f, 0.0f, 1.0f, -1.0f };
    static const float k_ey[4] = { 1.0f, -1.0f, 0.0f, 0.0f };
    static const int32_t k_sox[4] = { 1, -1, 1, -1 };
    static const int32_t k_soy[4] = { -1, -1, 1, 1 };
    float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
    float nx = vx * inv, ny = vy * inv;
    int32_t x0 = (int32_t)bolt->position.x >> 4, y0 = (int32_t)bolt->position.y >> 4;
    int32_t x1 = (int32_t)(bolt->position.x + vx + nx * 32.0f) >> 4;
    int32_t y1 = (int32_t)(bolt->position.y + vy + ny * 32.0f) >> 4;
    int32_t lx = 0, ly = 0, px, py, num, i, bx, by;
    ptile_t t;
    int flag;

    /* FindCollision: Utils.PlotLine(jump: false) records each plotted tile
     * and stops on SolidOrSlopedTile. Utils.cs 1260-1304. */
    if (x0 == x1 && y0 == y1) {
        lx = x0;
        ly = y0;
    } else {
        int steep = abs(y1 - y0) > abs(x1 - x0);
        int32_t a0 = steep ? y0 : x0, b0 = steep ? x0 : y0, a1 = steep ? y1 : x1,
                b1 = steep ? x1 : y1;
        int32_t d = abs(a1 - a0), d2 = abs(b1 - b0), err = d / 2, b = b0;
        int32_t sa = a0 < a1 ? 1 : -1, sb = b0 < b1 ? 1 : -1, a;
        int stop = 0;

        for (a = a0; a != a1 && !stop; a += sa) {
            lx = steep ? b : a;
            ly = steep ? a : b;
            if (solid_or_sloped(sim, tile_at(sim, lx, ly)))
                break;
            err -= d2;
            if (err >= 0)
                continue;
            b += sb;
            lx = steep ? b : a;
            ly = steep ? a : b;
            if (solid_or_sloped(sim, tile_at(sim, lx, ly)))
                stop = 1;
            err += d;
        }
    }
    px = lx;
    py = ly;
    t = tile_at(sim, px, py);
    if (!t.ok)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented TryPlacingPortal off-world PortalHelper.cs 184");
    if (!solid_or_sloped(sim, t))
        return TR_TICK_OK;
    num = t_slope(t);
    flag = t_half(t);
    for (i = 0; i < (flag ? 2 : 4); i++) {
        if (k_ex[i] * nx + k_ey[i] * ny > 0.0f
            && find_valid_line(sim, px, py, (int32_t)k_ey[i], (int32_t)(0.0f - k_ex[i]), &bx, &by)) {
            float vx2 = (float)(bx * 16 + 8), vy2 = (float)(by * 16 + 8);
            float off = flag ? 0.0f : 8.0f;

            return add_portal(sim, bolt, vx2 - k_ex[i] * off, vy2 - k_ey[i] * off,
                              (float)atan2((double)k_ey[i], (double)k_ex[i]) + PI_F / 2.0f,
                              (int32_t)bolt->ai[0], bolt->direction);
        }
    }
    if (num != 0) {
        /* SLOPE_EDGES[num - 1], normalized with FNA Vector2.Normalize. */
        float sx = (float)k_sox[num - 1], sy = (float)k_soy[num - 1];
        float sinv = 1.0f / (float)sqrt((double)(sx * sx + sy * sy));

        sx *= sinv;
        sy *= sinv;
        if (sx * -nx + sy * -ny > 0.0f
            && find_valid_line(sim, px, py, -k_soy[num - 1], k_sox[num - 1], &bx, &by))
            return add_portal(sim, bolt, (float)(bx * 16 + 8), (float)(by * 16 + 8),
                              (float)atan2((double)sy, (double)sx) - PI_F / 2.0f,
                              (int32_t)bolt->ai[0], bolt->direction);
    }
    return TR_TICK_OK;
}

static void portal_color(int32_t portal, uint8_t *r, uint8_t *g, uint8_t *b)
{
    /* PortalHelper.GetPortalColor at netMode 0. PortalHelper.cs 325-338. */
    if (portal != 0)
        tr_projectile_hsl_to_rgb(0.52f, 1.0f, 0.6f, r, g, b);
    else
        tr_projectile_hsl_to_rgb(0.12f, 1.0f, 0.5f, r, g, b);
}

int tr_projectile_ai_style_114(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 26686-26721. netMode 0 skips SyncPortalSections. */
    const tr_tick_player_t *pl;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    int flag54 = 0;

    if (proj->type != 602)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 114 type=%d Projectile.cs 26686",
                                (int)proj->type);
    proj->time_left = 3;
    pl = &sim->players[proj->owner];
    if (proj->owner != 255) {
        float dx = pl->position.x + (float)(pl->width / 2) - cx;
        float dy = pl->position.y + (float)(pl->height / 2) - cy;

        if (!pl->active || pl->dead || (float)sqrt((double)(dx * dx + dy * dy)) > 12800.0f)
            flag54 = 1;
    }
    if (!flag54) {
        /* WorldGen.InWorld(x, y, Lighting.OffScreenTiles): 45, or 35 in
         * LightMode.Color. Lighting.cs 19, 37. */
        int32_t tx = (int32_t)cx / 16, ty = (int32_t)cy / 16;
        int in45 = tx >= 45 && tx < sim->world.max_tiles_x - 45 && ty >= 45
            && ty < sim->world.max_tiles_y - 45;
        int in35 = tx >= 35 && tx < sim->world.max_tiles_x - 35 && ty >= 35
            && ty < sim->world.max_tiles_y - 35;

        if (in45 != in35)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_114 Lighting.OffScreenTiles Projectile.cs 26697");
        if (!in45)
            flag54 = 1;
    }
    if (!flag54) {
        int fine = 0;
        int rc = supported_tiles_are_fine(sim, cx, cy, proj->ai[0], &fine);

        if (rc != TR_TICK_OK)
            return rc;
        if (!fine)
            flag54 = 1;
    }
    if (flag54)
        return tr_projectile_kill(sim, proj);
    proj->alpha -= 25;
    if (proj->alpha < 0)
        proj->alpha = 0;
    if (proj->alpha == 0) {
        /* Lighting.AddLight(Center + velocity * 3, GetPortalColor(owner,
         * (int)ai[1]).ToVector3() * 0.5). Projectile.cs 26714. */
        uint8_t pr, pg, pb;
        int lrc;

        portal_color((int32_t)proj->ai[1], &pr, &pg, &pb);
        lrc = tr_light_add_pos(sim, cx + proj->velocity.x * 3.0f, cy + proj->velocity.y * 3.0f,
                               (float)pr / 255.0f * 0.5f, (float)pg / 255.0f * 0.5f,
                               (float)pb / 255.0f * 0.5f);
        if (lrc != TR_TICK_OK)
            return lrc;
    }
    if (++proj->frame_counter >= 6) {
        proj->frame_counter = 0;
        if (++proj->frame >= sim->world.proj_frames[proj->type])
            proj->frame = 0;
    }
    proj->rotation = proj->ai[0] - PI_F / 2.0f;
    return TR_TICK_OK;
}

int tr_projectile_kill_601(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 52171-52185. */
    uint8_t r, g, b;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    int32_t k;

    portal_color((int32_t)proj->ai[0], &r, &g, &b);
    for (k = 0; k < 6; k++) {
        double a = tr_rng_next_double(&sim->main_rand, 52175u) * 6.2831854820251465;
        double a2 = tr_rng_next_double(&sim->main_rand, 52175u) * 6.2831854820251465;
        float c = (float)cos(a - a2), s = (float)sin(a - a2), m, ux, uy;
        int32_t ds = 6000;
        int rc;

        /* Vector2.UnitY.RotatedByRandom(2pi) * (3 * NextFloat()). */
        ux = 0.0f + (0.0f * c - 1.0f * s);
        uy = 0.0f + (0.0f * s + 1.0f * c);
        m = 3.0f * (float)tr_rng_next_double(&sim->main_rand, 52175u);
        ux *= m;
        uy *= m;
        rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 263, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
        if (rc == TR_TICK_OK) /* velocity / 5f is a reciprocal multiply. */
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", ux + proj->velocity.x * (1.0f / 5.0f),
                                      uy + proj->velocity.y * (1.0f / 5.0f));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_color(sim, ds, "color", r, g, b, 255);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static void portal_norm(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize: multiply by 1 / (float)sqrt. (0, 0) gives NaN. */
    float inv = 1.0f / (float)sqrt((double)(x * x + y * y));

    *ox = x * inv;
    *oy = y * inv;
}

static float portal_wrap_angle(float a)
{
    /* MathHelper.WrapAngle. */
    const float pi = (float)3.14159265358979323846;
    const float two_pi = (float)(3.14159265358979323846 * 2.0);

    if (a > -pi && a <= pi)
        return a;
    a = fmodf(a, two_pi);
    if (a <= -pi)
        return a + two_pi;
    if (a > pi)
        return a - two_pi;
    return a;
}

static void portal_outing_point(float ow, float oh, float px, float py, float angle, float *x,
                                float *y, int32_t *bx, int32_t *by)
{
    /* PortalHelper.GetPortalOutingPoint. PortalHelper.cs 347-376. Math.Round
     * is banker's rounding on the double quotient. */
    int32_t num = (int32_t)rint((double)(portal_wrap_angle(angle)
                                         / ((float)3.14159265358979323846 / 4.0f)));

    *x = px;
    *y = py;
    switch (num) {
    case -2:
    case 2:
        *bx = num != 2 ? 1 : -1;
        *by = 0;
        *x = px + (num == 2 ? 0.0f - ow : 0.0f);
        *y = py + (0.0f - oh) / 2.0f;
        return;
    case 0:
    case 4:
        *bx = 0;
        *by = num == 0 ? 1 : -1;
        *x = px + (0.0f - ow) / 2.0f;
        *y = py + (num == 0 ? 0.0f : 0.0f - oh);
        return;
    case -3:
    case 3:
        *bx = num == -3 ? 1 : -1;
        *by = -1;
        *x = px + (num == -3 ? 0.0f : 0.0f - ow);
        *y = py + (0.0f - oh);
        return;
    case -1:
    case 1:
        *bx = num == -1 ? 1 : -1;
        *by = 1;
        *x = px + (num == -1 ? 0.0f : 0.0f - ow);
        *y = py + 0.0f;
        return;
    default:
        *bx = 0;
        *by = 0;
        return;
    }
}

static float rect_distance(int32_t rx, int32_t ry, int32_t rw, int32_t rh, float px, float py)
{
    /* Utils.Distance(Rectangle, Vector2). Utils.cs 869-901. */
    float l = (float)rx, t = (float)ry, r = (float)(rx + rw), b = (float)(ry + rh);
    float cx, cy, dx, dy;

    /* FloatIntersect(r, point 0x0). Utils.cs 577-583. */
    if (!(l > px + 0.0f || t > py + 0.0f || l + (float)rw < px || t + (float)rh < py))
        return 0.0f;
    if (px >= l && px <= r)
        return py < t ? t - py : py - b;
    if (py >= t && py <= b)
        return px < l ? l - px : px - r;
    if (px < l)
        cx = l, cy = py < t ? t : b;
    else
        cx = r, cy = py < t ? t : b;
    dx = px - cx;
    dy = py - cy;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static void portal_sync_cooldowns(tr_tick_sim_t *sim)
{
    /* UpdatePortalPoints decrements once per Main.DoUpdate. */
    uint32_t now = sim->world.game_update_count;
    uint32_t el = now - sim->portal_cd_stamp;
    int32_t i;

    if (el == 0)
        return;
    for (i = 0; i < 256; i++) {
        if (sim->portal_cooldown_players[i] > 0) {
            int64_t v = (int64_t)sim->portal_cooldown_players[i] - (int64_t)el;
            sim->portal_cooldown_players[i] = v > 0 ? (int32_t)v : 0;
        }
    }
    sim->portal_cd_stamp = now;
}

typedef struct {
    tr_tick_vec2_t *position;
    tr_tick_vec2_t *velocity;
    int32_t width;
    int32_t height;
    int32_t direction;
    int32_t grav;
    tr_tick_npc_t *npc;
    tr_tick_player_t *player;
} portal_ent_t;

static int portal_try(tr_tick_sim_t *sim, portal_ent_t *e)
{
    /* PortalHelper.TryGoingThroughPortals. PortalHelper.cs 84-158, with
     * FoundPortals / anyPortalAtAll as UpdatePortalPoints (56-82) left them
     * this tick (strip 0107 runs it in both tape modes). Vanilla's NPC arm
     * writes PortalCooldownForPlayers and never PortalCooldownForNPCs, so an
     * NPC only skips owners >= 200. */
    int32_t found[256][2];
    int32_t i, k, j;
    int any = 0;
    const int32_t num = e->grav;

    portal_sync_cooldowns(sim);
    for (i = 0; i < 256; i++)
        found[i][0] = found[i][1] = -1;
    for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
        const tr_tick_projectile_t *q = &sim->projectiles[k];

        if (q->active && q->type == 602 && q->ai[1] >= 0.0f && q->ai[1] <= 1.0f && q->owner >= 0
            && q->owner <= 255) {
            found[q->owner][(int32_t)q->ai[1]] = k;
            if (found[q->owner][0] != -1 && found[q->owner][1] != -1)
                any = 1;
        }
    }
    if (!any)
        return TR_TICK_OK;
    for (i = 0; i < 256; i++) {
        if (found[i][0] == -1 || found[i][1] == -1)
            continue;
        if (e->player && sim->portal_cooldown_players[i] > 0)
            continue;
        if (e->npc && i >= 200)
            continue;
        for (j = 0; j < 2; j++) {
            const tr_tick_projectile_t *q = &sim->projectiles[found[i][j]];
            const tr_tick_projectile_t *q2 = &sim->projectiles[found[i][1 - j]];
            float sx, sy, ex, ey, num2, ox, oy, nx, ny, vx, vy, len, num3 = 0.1f;
            float qcx = q->position.x + (float)(q->width / 2);
            float qcy = q->position.y + (float)(q->height / 2);
            int32_t bx, by, d, num4, color;
            tr_collision_ctx_t ctx;
            static const float k_dir[4][2] = { {16.0f, 0.0f}, {-16.0f, 0.0f}, {0.0f, 16.0f},
                                               {0.0f, -16.0f} };
            int blocked = 0;
            int rc;

            portal_edges(qcx, qcy, q->ai[0], &sx, &sy, &ex, &ey);
            if (!tr_collision_aabb_v_line_width(e->position->x + e->velocity->x,
                                                e->position->y + e->velocity->y,
                                                (float)e->width, (float)e->height, sx, sy, ex,
                                                ey, 2.0f))
                continue;
            num2 = rect_distance(tr_f32_to_i32(e->position->x), tr_f32_to_i32(e->position->y),
                                 e->width, e->height, qcx, qcy);
            portal_outing_point((float)e->width, (float)e->height,
                                q2->position.x + (float)(q2->width / 2),
                                q2->position.y + (float)(q2->height / 2), q2->ai[0], &ox, &oy,
                                &bx, &by);
            portal_norm((float)bx, (float)by, &nx, &ny);
            ox += nx * num2;
            oy += ny * num2;
            memset(&ctx, 0, sizeof(ctx));
            ctx.world = &sim->ck->world;
            ctx.max_tiles_x = sim->world.max_tiles_x;
            ctx.max_tiles_y = sim->world.max_tiles_y;
            ctx.tile_solid = sim->world.tile_solid;
            ctx.tile_solid_top = sim->world.tile_solid_top;
            for (d = 0; d < 4 && !blocked; d++) {
                tr_vec2_t pos, vel, out;

                vel.x = k_dir[d][0];
                vel.y = k_dir[d][1];
                pos.x = ox - vel.x;
                pos.y = oy - vel.y;
                out = tr_collision_tile_collision(&ctx, pos, vel, e->width, e->height, 1, 1, num);
                if (out.x != vel.x || out.y != vel.y)
                    blocked = 1;
            }
            if (blocked)
                continue;
            /* PortalHelper.cs 129-146. */
            if (by == -num)
                num3 = 0.1f;
            if (e->velocity->x == 0.0f && e->velocity->y == 0.0f) {
                float a = q->ai[0] - (float)3.14159265358979323846 / 2.0f;

                e->velocity->x = (float)cos((double)a) * num3;
                e->velocity->y = (float)sin((double)a) * num3;
            }
            len = (float)sqrt((double)(e->velocity->x * e->velocity->x
                                       + e->velocity->y * e->velocity->y));
            if (len < num3) {
                portal_norm(e->velocity->x, e->velocity->y, &vx, &vy);
                e->velocity->x = vx * num3;
                e->velocity->y = vy * num3;
            }
            portal_norm((float)bx, (float)by, &vx, &vy);
            if (isnan(vx) || isnan(vy) || (vx == 0.0f && vy == 0.0f)) {
                vx = 1.0f * (float)e->direction;
                vy = 0.0f * (float)e->direction;
            }
            len = (float)sqrt((double)(e->velocity->x * e->velocity->x
                                       + e->velocity->y * e->velocity->y));
            e->velocity->x = vx * len;
            e->velocity->y = vy * len;
            {
                int sgn = e->velocity->y > 0.0f ? 1 : e->velocity->y < 0.0f ? -1 : 0;

                if ((by == -num && sgn != -num) || fabsf(e->velocity->y) < 0.1f)
                    e->velocity->y = (float)(-num) * 0.1f;
            }
            num4 = (int32_t)((float)(q2->owner * 2) + q2->ai[1]);
            color = num4 + ((num4 % 2 == 0) ? 1 : -1);
            if (e->player) {
                /* PortalHelper.cs 152-161. */
                e->player->last_portal_color_index = color;
                rc = tr_player_teleport_ex(sim, e->player, ox, oy, 4, num4);
                if (rc != TR_TICK_OK)
                    return rc;
                sim->portal_cooldown_players[i] = 10;
            } else {
                /* PortalHelper.cs 162-172. */
                e->npc->last_portal_color_index = color;
                rc = tr_npc_teleport(sim, e->npc, ox, oy, 4, num4);
                if (rc != TR_TICK_OK)
                    return rc;
                sim->portal_cooldown_players[i] = 10;
                if (by == -1 && e->velocity->y > -3.0f)
                    e->velocity->y = -3.0f;
            }
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_portal_try_npc(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    portal_ent_t e;

    e.position = &npc->position;
    e.velocity = &npc->velocity;
    e.width = npc->width;
    e.height = npc->height;
    e.direction = npc->direction;
    e.grav = 1;
    e.npc = npc;
    e.player = NULL;
    return portal_try(sim, &e);
}

int tr_projectile_portal_try_player(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.TryPortalJumping. Player.cs 47255-47259. */
    portal_ent_t e;

    if (p->mount.active || p->dead || p->sitting.is_sitting || p->sleeping.is_sleeping)
        return TR_TICK_OK;
    e.position = &p->position;
    e.velocity = &p->velocity;
    e.width = p->width;
    e.height = p->height;
    e.direction = p->direction;
    e.grav = (int32_t)p->grav_dir;
    e.npc = NULL;
    e.player = p;
    return portal_try(sim, &e);
}
