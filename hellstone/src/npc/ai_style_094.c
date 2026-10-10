/* Exact port of the inline aiStyle 94 body (celestial pillars).
 * Oracle: NPC.cs 30240-30576. Census ai_styles.json style=94 CelestialPillar.
 * Types: 422 Vortex Pillar, 493 Stardust Pillar, 507 Nebula Pillar,
 * 517 Solar Pillar. Unknown types fail closed.
 * FindFrame: no VanillaFindFrame case for these types. NPC.cs 50535-50547
 * and 58637-58685. Death (ai[2]==1), HitEffect, and the per-pillar spawn
 * sites stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/checkpoint.h"
#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style94_types[] = {
    422, 493, 507, 517
};

int tr_npc_style94_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style94_types) / sizeof(k_style94_types[0]); i++) {
        if (k_style94_types[i] == type)
            return 1;
    }
    return 0;
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-77. width/2 is integer division. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_distance(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static float next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void rot_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static void rot_by_random(tr_tick_sim_t *sim, float x, float y, double max_radians,
                          uint32_t site, float *ox, float *oy)
{
    /* Utils.RotatedByRandom. Utils.cs 988. */
    double rad;

    rad = tr_rng_next_double(&sim->main_rand, site) * max_radians;
    /* C# evaluates the two draws left to right; C does not promise that. */
    rad -= tr_rng_next_double(&sim->main_rand, site) * max_radians;
    rot_by(x, y, rad, ox, oy);
}

static float mathhelper_clamp(float value, float minv, float maxv)
{
    /* FNA MathHelper.Clamp. max first, then min. */
    if (value > maxv)
        value = maxv;
    if (value < minv)
        value = minv;
    return value;
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue. Utils.cs 198-218. */
    if (clamped) {
        if (from < to) {
            if (t < from)
                return 0.0f;
            if (t > to)
                return 1.0f;
        } else {
            if (t < to)
                return 1.0f;
            if (t > from)
                return 0.0f;
        }
    }
    return (t - from) / (to - from);
}

static int32_t i32_abs(int32_t v)
{
    if (v < 0)
        return -v;
    return v;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int cond_is_solid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t t;

    /* Conditions.IsSolid. WorldBuilding/Conditions.cs 43-54. */
    if (!tr_worldgen_in_world(x, y, 10, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return 0;
    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    if ((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if ((int32_t)t >= 699)
        return -1;
    return sim->world.tile_solid[t] != 0;
}

static int search_down_solid(tr_tick_sim_t *sim, int32_t ox, int32_t oy,
                             int32_t max_distance, int32_t *rx, int32_t *ry)
{
    /* Searches.Down.Find + IsSolid. Searches.cs 47-64 / Chain 111. */
    int32_t i;

    for (i = 0; i < max_distance && oy + i < sim->world.max_tiles_y; i++) {
        int solid = cond_is_solid(sim, ox, oy + i);
        if (solid < 0)
            return -1;
        if (solid) {
            *rx = ox;
            *ry = oy + i;
            return 1;
        }
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    if (i >= sim->player_count)
        return NULL;
    return &sim->players[i];
}

static int32_t count_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.CountNPCS. NPC.cs 58955-58965. */
    int32_t n = 0;
    int32_t i;
    int32_t cap = sim->npc_count;

    if (cap > 200)
        cap = 200;
    if (cap > TR_TICK_SIM_NPC_CAP)
        cap = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < 200 && i < cap; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            n++;
    }
    return n;
}

static int can_hit_line_centers(tr_tick_sim_t *sim, float ax, float ay,
                                float bx, float by)
{
    tr_collision_query_t cq;

    /* Collision.CanHitLine(Center, 0, 0, Center, 0, 0). NPC.cs 30485. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit_line(&cq, ax, ay, 0, 0, bx, by, 0, 0);
}

static int32_t shield_for_type(const tr_tick_sim_t *sim, int32_t type)
{
    switch (type) {
    case 517:
        return sim->world.npc_shield_strength_tower_solar;
    case 422:
        return sim->world.npc_shield_strength_tower_vortex;
    case 507:
        return sim->world.npc_shield_strength_tower_nebula;
    case 493:
        return sim->world.npc_shield_strength_tower_stardust;
    default:
        return 0;
    }
}










/* The 241 shimmer over the upper body: NewDust(Left, width, height / 2, 241),
 * then position on a 120-degree fan, velocity (0, |vy| * 0.25). The death
 * sequence uses a 240-degree fan. NPC.cs 30416-30421. */
static int pillar_shimmer(tr_tick_sim_t *sim, tr_tick_npc_t *npc, double fan, uint32_t site)
{
    int32_t ds = 6000;
    float rx, ry, sc, vx, vy;
    int rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y + (float)(npc->height / 2),
                             npc->width, npc->height / 2, 241, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                             &ds);
    if (rc != TR_TICK_OK)
        return rc;
    rot_by_random(sim, 0.0f, 1.0f, fan, site, &rx, &ry);
    sc = 0.8f + next_float(sim, site) * 0.2f;
    rc = tr_npc_dust_set_vec2(sim, ds, "position",
                              entity_center_x(npc->position.x, npc->width)
                                  + rx * (float)(npc->width / 2) * sc,
                              entity_center_y(npc->position.y, npc->height)
                                  + ry * (float)(npc->height / 2) * sc);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, fabsf(vy) * 0.25f);
    return rc;
}

/* One plume dust above the pillar for row n. NPC.cs 30424-30431. */
static int pillar_plume(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t plume_type, int black,
                        int32_t n, float vmul, uint32_t site)
{
    int32_t ds = 6000;
    float vx, vy;
    float tx = entity_center_x(npc->position.x, npc->width)
        + (float)(-npc->width) * (0.33f - 0.11f * (float)n);
    float ty = npc->position.y + -20.0f;
    int rc = tr_npc_dust_new(sim, tx, ty, (int32_t)((float)npc->width * (0.66f - 0.22f * (float)n)),
                             20, plume_type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f,
                              tr_zero_minus_abs_f(vy - (float)n + npc->velocity.y - 4.0f) * vmul);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
    if (rc == TR_TICK_OK && black)
        rc = tr_npc_dust_set_color(sim, ds, "color", 0, 0, 0, 255);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f + next_float(sim, site) + (float)n * 0.3f);
    return rc;
}

static int pillar_idle_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                            int32_t plume_type, int black, int32_t line_first,
                            int32_t line_loop)
{
    /* Shared idle dust for types 422/493/507/517. NPC.cs 30416-30563
     * (real dust, critters lane). */
    int32_t n;
    int rc;
    if (tr_rng_next_max(&sim->main_rand, 5, (uint32_t)line_first) == 0) {
        rc = pillar_shimmer(sim, npc, 2.094395160675049, (uint32_t)line_first);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 3; n++) {
        if (tr_rng_next_max(&sim->main_rand, 5, (uint32_t)line_loop) == 0) {
            rc = pillar_plume(sim, npc, plume_type, black, n, 1.0f, (uint32_t)line_loop);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int hover_height(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 30387-30407. */
    int32_t origin_x;
    int32_t origin_y;
    int32_t rx = 0;
    int32_t ry = 0;
    int found;
    float bottom_y;

    origin_x = tr_f32_to_i32(entity_center_x(npc->position.x, npc->width)) >> 4;
    origin_y = tr_f32_to_i32(npc->position.y + (float)npc->height) >> 4;
    if (tr_worldgen_in_world(origin_x, origin_y, 20, sim->world.max_tiles_x,
                             sim->world.max_tiles_y)
        && tile_in(&sim->ck->world, origin_x, origin_y)) {
        found = search_down_solid(sim, origin_x, origin_y, 10, &rx, &ry);
        if (found < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented IsSolid tile type NPC.cs 30393");
        if (found) {
            float num1473 = 1.0f
                - (float)i32_abs(origin_y - ry) / 10.0f;
            npc->position.y -= 1.5f * num1473;
        } else {
            found = search_down_solid(sim, origin_x, origin_y, 20, &rx, &ry);
            if (found < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented IsSolid tile type NPC.cs 30397");
            if (!found) {
                float num1474 = 1.0f;
                found = search_down_solid(sim, origin_x, origin_y, 30, &rx, &ry);
                if (found < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented IsSolid tile type NPC.cs 30399");
                if (found)
                    num1474 = get_lerp_value(20.0f, 30.0f,
                                             (float)i32_abs(origin_y - ry), 1);
                npc->position.y += 1.5f * num1474;
            }
        }
    }

    bottom_y = npc->position.y + (float)npc->height;
    if (!sim->world.remix_world && !sim->world.get_good_world
        && (double)bottom_y > sim->world.world_surface * 16.0 - 100.0)
        npc->position.y = (float)sim->world.world_surface * 16.0f
            - (float)npc->height - 100.0f;
    return TR_TICK_OK;
}

typedef struct {
    float x, y;
    int32_t n, dir;
} sd_node_t;

int tr_npc_stardust_mark(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int worm)
{
    /* NPC.SpawnStardustMark_StardustTower NPC.cs 32159-32231 and
     * SpawnStardustMark_StardustWorm NPC.cs 32234-32298 (worm: 402 cap 3,
     * from Center, no ai[1])
     * (critters lane). */
    int32_t list[3], cnt = 0, num, num2, num3, num4 = -1, num5 = 0, num6, head = 0, tail = 0;
    sd_node_t q[256];
    const float qpi = 3.1415927f / 4.0f;

    if (count_npcs(sim, 405) + count_npcs(sim, 406) < 2)
        list[cnt++] = 405;
    if (count_npcs(sim, 402) < (worm ? 3 : 2))
        list[cnt++] = 402;
    if (count_npcs(sim, 407) < 1)
        list[cnt++] = 407;
    if (cnt == 0) {
        if (!worm)
            npc->ai[1] = 30.0f;
        return TR_TICK_OK;
    }
    num = list[tr_rng_next_max(&sim->main_rand, cnt, 32172u)];
    if (!worm)
        npc->ai[1] = (float)(30 * tr_rng_next_range(&sim->main_rand, 5, 16, 32173u));
    num2 = tr_rng_next_range(&sim->main_rand, 3, 6, 32174u);
    num3 = tr_rng_next_range(&sim->main_rand, 0, 4, 32175u);
    q[tail].x = npc->position.x + (float)(npc->width / 2) - 0.0f * 120.0f;
    q[tail].y = npc->position.y - 1.0f * 120.0f;
    if (worm) {
        q[tail].x = npc->position.x + (float)(npc->width / 2);
        q[tail].y = npc->position.y + (float)(npc->height / 2);
    }
    q[tail].n = num2;
    q[tail].dir = 0;
    tail++;
    num6 = tail - head;
    while (tail > head) {
        sd_node_t it = q[head];
        int32_t num7 = 1, num8 = 1, i;
        if (num5 > 0 && num3 > 0
            && (tr_rng_next_max(&sim->main_rand, 3, 32186u) != 0 || num5 == 1)) {
            num8 = tr_rng_next_max(&sim->main_rand, it.n > 1 ? it.n : 1, 32187u);
            num7++;
            num3--;
        }
        for (i = 0; i < num7; i++) {
            int32_t num9 = it.dir, num12, slot = -1, rc;
            float num10, num11, vx, vy, ai1;
            if (num5 == 0)
                num9 = tr_rng_next_max(&sim->main_rand, 2, 32195u) == 0 ? -1 : 1;
            else if (i == 1)
                num9 *= -1;
            num10 = (num5 % 2 == 0 ? 0.0f : 3.1415927f)
                + (0.5f - (float)tr_rng_next_double(&sim->main_rand, 32199u)) * qpi
                + (float)num9 * qpi * (float)(num5 % 2 == 0 ? 1 : -1);
            num11 = 100.0f + 50.0f * (float)tr_rng_next_double(&sim->main_rand, 32200u);
            num12 = i != 0 ? num8 : it.n;
            if (num5 == 0) {
                num10 = (0.5f - (float)tr_rng_next_double(&sim->main_rand, 32205u)) * qpi;
                num11 = 100.0f + 100.0f * (float)tr_rng_next_double(&sim->main_rand, 32206u);
            }
            {
                /* (-Vector2.UnitY).RotatedBy(num10) * num11. Utils.cs 966-974. */
                float c = (float)cos((double)num10), sn = (float)sin((double)num10);
                vx = (0.0f + (0.0f * c - -1.0f * sn)) * num11;
                vy = (0.0f + (0.0f * sn + -1.0f * c)) * num11;
            }
            if (num12 - 1 < 0) {
                vx = 0.0f;
                vy = 0.0f;
            }
            ai1 = 0.5f + (float)tr_rng_next_double(&sim->main_rand, 32213u) * 0.5f;
            rc = tr_projectile_new(sim, it.x, it.y, vx, vy, 540, 0, 0.0f, sim->world.my_player,
                                   (float)(-num5) * 10.0f, ai1, 0.0f, &slot);
            if (rc == TR_TICK_OK)
                rc = tr_npc_projectile_from_npc(sim, npc, slot);
            if (rc != TR_TICK_OK)
                return rc;
            num4 = slot;
            if (num5 < num2 && it.n > 0) {
                if (tail >= 256)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "stardust mark queue full NPC.cs 32216");
                q[tail].x = it.x + vx;
                q[tail].y = it.y + vy;
                q[tail].n = num12 - 1;
                q[tail].dir = num9;
                tail++;
            }
        }
        head++;
        if (--num6 == 0) {
            num6 = tail - head;
            num5++;
        }
    }
    if (num4 >= 0 && num4 < TR_TICK_SIM_PROJECTILE_CAP)
        sim->projectiles[num4].local_ai[0] = (float)num;
    return TR_TICK_OK;
}

static int spawn_stardust(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          const tr_tick_player_t *pl)
{
    float cx;
    float cy;
    float pcx;
    float pcy;
    float dist;

    /* NPC.cs 30434-30438. */
    if (npc->ai[1] > 0.0f)
        npc->ai[1] -= 1.0f;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (npc->ai[1] > 0.0f)
        return TR_TICK_OK;
    if (!pl->active || pl->dead)
        return TR_TICK_OK;
    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    pcx = entity_center_x(pl->position.x, pl->width);
    pcy = entity_center_y(pl->position.y, pl->height);
    dist = vec2_distance(cx, cy, pcx, pcy);
    if (dist < 1080.0f && pl->position.y - npc->position.y < 400.0f)
        return tr_npc_stardust_mark(sim, npc, 0);
    return TR_TICK_OK;
}

static int new_proj94(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float x, float y, int32_t type,
                      float kb)
{
    int32_t slot = -1;
    int rc = tr_projectile_new(sim, x, y, 0.0f, 0.0f, type, 0, kb, sim->world.my_player, 0.0f,
                               0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_projectile_from_npc(sim, npc, slot);
}

static int wg_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile. WorldGen.cs 51917-51934 (critters lane). */
    const tr_world_t *w = &sim->ck->world;
    uint32_t b;
    uint16_t t;
    if (!tile_in(w, x, y))
        return 0;
    b = w->state[tr_tile_id(w, x, y)].bits;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if ((int32_t)t >= 699)
        return 0;
    return (b & TR_STATE_ACTIVE) && sim->world.tile_solid[t] && !sim->world.tile_solid_top[t]
        && !(b & TR_STATE_HALF_BLOCK) && !(b & TR_STATE_SLOPE_MASK) && !(b & TR_STATE_ACTUATED);
}

static int vortex_portal_search(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                const tr_tick_player_t *pl, float cx, float cy, float pcx,
                                float pcy)
{
    /* NPC.cs 30505-30540 (critters lane). */
    const tr_world_t *w = &sim->ck->world;
    int32_t p12x = (int32_t)(cx / 16.0f), p12y = (int32_t)(cy / 16.0f);
    int32_t p13x = (int32_t)(pcx / 16.0f), p13y = (int32_t)(pcy / 16.0f);
    float dx = pcx - cx, dy = pcy - cy;
    int32_t tries = 0;
    tr_collision_query_t cq;
    (void)pl;
    if ((float)sqrt((double)(dx * dx + dy * dy)) > 2000.0f)
        return TR_TICK_OK;
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    while (tries < 100) {
        int32_t x, y;
        size_t id;
        uint32_t b;
        int solid = 0;
        tries++;
        x = tr_rng_next_range(&sim->main_rand, p13x - 20, p13x + 20 + 1, 30521u);
        y = tr_rng_next_range(&sim->main_rand, p13y - 20, p13y + 20 + 1, 30522u);
        if (!((y < p13y - 8 || y > p13y + 8 || x < p13x - 8 || x > p13x + 8)
              && (y < p12y - 3 || y > p12y + 3 || x < p12x - 3 || x > p12x + 3)))
            continue;
        if (!tile_in(w, x, y))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "vortex portal tile out of world NPC.cs 30523");
        id = tr_tile_id(w, x, y);
        b = w->state[id].bits;
        if ((b & TR_STATE_ACTIVE) && !(b & TR_STATE_ACTUATED))
            continue;
        if ((w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == (uint8_t)TR_LIQUID_LAVA)
            continue;
        if (tr_collision_solid_tiles(&cq, x - 2, x + 2, y - 2, y + 2, &solid) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "SolidTiles NPC.cs 30528");
        if (solid)
            continue;
        if (!can_hit_line_centers(sim, cx, cy, pcx, pcy))
            continue;
        return new_proj94(sim, npc, (float)(x * 16 + 8), (float)(y * 16 + 8), 579, 0.0f);
    }
    return TR_TICK_OK;
}

static int spawn_vortex(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        const tr_tick_player_t *pl)
{
    float cx;
    float cy;
    float pcx;
    float pcy;
    float dist;
    int hit;

    /* NPC.cs 30482-30541. */
    if (npc->ai[1] > 0.0f)
        npc->ai[1] -= 1.0f;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (!pl->active || pl->dead)
        return TR_TICK_OK;
    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    pcx = entity_center_x(pl->position.x, pl->width);
    pcy = entity_center_y(pl->position.y, pl->height);
    dist = vec2_distance(cx, cy, pcx, pcy);
    if (npc->ai[1] <= 0.0f && dist < 3240.0f) {
        hit = can_hit_line_centers(sim, cx, cy, pcx, pcy);
        if (!hit) {
            /* Portal or lightning above the player. NPC.cs 30486-30502 (critters lane). */
            int32_t px = (int32_t)(entity_center_x(pl->position.x, pl->width) / 16.0f);
            int32_t py = (int32_t)(pl->position.y / 16.0f), k;
            int flag89;
            npc->ai[1] = (float)(60 + tr_rng_next_max(&sim->main_rand, 120, 30487u));
            flag89 = count_npcs(sim, 428) + count_npcs(sim, 427) + count_npcs(sim, 426) < 14;
            for (k = 0; k < 10; k++) {
                if (wg_solid_tile(sim, px, py))
                    break;
                if (py <= 10)
                    break;
                py--;
            }
            return flag89 ? new_proj94(sim, npc, (float)(px * 16 + 8), (float)(py * 16 + 24), 579, 0.0f)
                          : new_proj94(sim, npc, (float)(px * 16 + 8), (float)(py * 16 + 17), 578, 1.0f);
        }
    }
    if (npc->ai[1] <= 0.0f && dist < 1080.0f
        && pl->position.y - npc->position.y < 400.0f
        && count_npcs(sim, 427) + count_npcs(sim, 426) * 3 + count_npcs(sim, 428) < 20) {
        npc->ai[1] = (float)(420 + tr_rng_next_max(&sim->main_rand, 360, 30506u));
        return vortex_portal_search(sim, npc, pl, cx, cy, pcx, pcy);
    }
    return TR_TICK_OK;
}

static int spawn_solar(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                       const tr_tick_player_t *pl)
{
    float cx;
    float cy;
    float pcx;
    float pcy;
    float dist;

    /* NPC.cs 30565-30575. */
    if (npc->ai[1] > 0.0f)
        npc->ai[1] -= 1.0f;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (npc->ai[1] > 0.0f)
        return TR_TICK_OK;
    if (!pl->active || pl->dead)
        return TR_TICK_OK;
    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    pcx = entity_center_x(pl->position.x, pl->width);
    pcy = entity_center_y(pl->position.y, pl->height);
    dist = vec2_distance(cx, cy, pcx, pcy);
    if (dist < 1080.0f && pl->position.y - npc->position.y < 700.0f) {
        /* Solar Fragment. NPC.cs 30566-30574 (critters lane). */
        float topx = entity_center_x(npc->position.x, npc->width), topy = npc->position.y;
        float r1 = (float)tr_rng_next_double(&sim->main_rand, 30567u);
        float r2 = (float)tr_rng_next_double(&sim->main_rand, 30567u);
        float v5x = topx + (float)(-npc->width) * 0.33f + (float)npc->width * 0.66f * (1.0f * r1 + 0.0f);
        float v5y = topy + -20.0f + 20.0f * (1.0f * r2 + 0.0f);
        float rx, ry, m;
        int32_t slot = -1;
        int rc;
        rot_by_random(sim, 0.0f, 1.0f, 0.7853981852531433, 30568u, &rx, &ry);
        m = 7.0f + next_float(sim, 30568u) * 5.0f;
        rc = tr_npc_new(sim, (int32_t)v5x, (int32_t)v5y, 519, npc->who_am_i, 0.0f, 0.0f, 0.0f,
                        0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0 && slot < 200) {
            sim->npcs[slot].velocity.x = -rx * m;
            sim->npcs[slot].velocity.y = -ry * m;
            sim->npcs[slot].net_update = 1;
        }
        npc->ai[1] = 60.0f;
    }
    return TR_TICK_OK;
}

static int pillar_collapse(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Pillar death. NPC.cs 30241-30329 (critters lane). Sounds are
     * presentation; SelectRandom(1, 18) still draws. */
    const double fan = 4.188790321350098;
    float len = (float)sqrt((double)(npc->velocity.x * npc->velocity.x
                                     + npc->velocity.y * npc->velocity.y));
    float cx = entity_center_x(npc->position.x, npc->width);
    float cy = entity_center_y(npc->position.y, npc->height);
    int32_t t, k, m;
    int rc;

    npc->velocity.x = 0.0f * len;
    npc->velocity.y = 1.0f * len;
    if (npc->velocity.y < 0.25f)
        npc->velocity.y += 0.02f;
    if (npc->velocity.y > 0.25f)
        npc->velocity.y -= 0.02f;
    npc->dont_take_damage = 1;
    npc->ai[1] += 1.0f;
    if (npc->ai[1] > 120.0f) {
        float op = 1.0f - (npc->ai[1] - 120.0f) / 60.0f, a = (1.0f - op) * 255.0f;
        npc->alpha = (int32_t)(a > 255.0f ? 255.0f : (a < 0.0f ? 0.0f : a));
    }
    t = npc->type == 517 ? 127 : (npc->type == 422 ? 229 : (npc->type == 507 ? 242
        : (npc->type == 493 ? 135 : 6)));
    if (tr_rng_next_max(&sim->main_rand, 5, 30267u) == 0 && npc->ai[1] < 120.0f) {
        for (k = 0; k < 3; k++) {
            int32_t ds = 6000;
            float rx, ry, sc, vx, vy;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y + (float)(npc->height / 2),
                                 npc->width, npc->height / 2, t, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                                 &ds);
            if (rc != TR_TICK_OK)
                return rc;
            rot_by_random(sim, 0.0f, 1.0f, fan, 30270u, &rx, &ry);
            sc = 0.8f + next_float(sim, 30270u) * 0.2f;
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      cx + rx * ((float)npc->width * 1.5f) * 0.8f * sc,
                                      cy + ry * ((float)npc->height * 1.1f) * 0.8f * sc);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f,
                                          tr_zero_minus_abs_f(vy - (float)k + npc->velocity.y - 4.0f)
                                              * 3.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.0f + next_float(sim, 30275u) + (float)k * 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (npc->ai[1] < 150.0f) {
        for (k = 0; k < 3; k++) {
            if (tr_rng_next_max(&sim->main_rand, 4, 30281u) == 0) {
                rc = pillar_plume(sim, npc, t, 0, k, 1.0f + npc->ai[1] / 180.0f * 0.5f, 30287u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 5, 30292u) == 0 && npc->ai[1] < 150.0f) {
        for (k = 0; k < 3; k++) {
            float rx, ry, f, num1469, px, py;
            rot_by_random(sim, 0.0f, 1.0f, fan, 30294u, &rx, &ry);
            f = next_float(sim, 30294u);
            px = cx + rx * (float)npc->width * 0.7f * f;
            py = cy + ry * (float)npc->height * 0.7f * f;
            num1469 = 1.0f + next_float(sim, 30295u) * 2.0f + npc->ai[1] / 180.0f * 4.0f;
            for (m = 0; m < 6; m++) {
                int32_t ds = 6000;
                float vx, vy;
                rc = tr_npc_dust_new(sim, px, py, 4, 4, t, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * num1469,
                                              tr_zero_minus_abs_f(vy) * num1469);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                             1.5f + next_float(sim, 30306u) + (float)m * 0.13f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            (void)tr_rng_next_max(&sim->main_rand, 2, 30309u);
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 3, 30313u) != 0 && npc->ai[1] < 150.0f) {
        rc = pillar_shimmer(sim, npc, fan, 30315u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->ai[1] >= 180.0f) {
        npc->life = 0;
        rc = tr_npc_combat_hit_effect_dmg(sim, npc, 0, 1337.0);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_npc_check_dead(sim, npc);
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_094(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    float ang;
    tr_tick_player_t *pl;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_094 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_094 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style94_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=94 NPC.cs 30240",
                                (int)type);

    /* Death / shield-break visual. NPC.cs 30241-30330. */
    if (npc->ai[2] == 1.0f)
        return pillar_collapse(sim, npc);

    /* NPC.cs 30332-30357. PlaySound is presentation and has no RNG. */
    if (npc->ai[3] > 0.0f) {
        npc->ai[3] += 1.0f;
        if (npc->ai[3] > 120.0f)
            npc->ai[3] = 0.0f;
    }

    /* NPC.cs 30359-30372. */
    npc->dont_take_damage = (shield_for_type(sim, type) != 0) ? 1u : 0u;

    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_094 missing target NPC.cs 30375");

    /* NPC.cs 30375-30385. */
    if (vec2_distance(entity_center_x(pl->position.x, pl->width),
                      entity_center_y(pl->position.y, pl->height),
                      entity_center_x(npc->position.x, npc->width),
                      entity_center_y(npc->position.y, npc->height)) > 2000.0f)
        npc->local_ai[0] += 1.0f;
    if (npc->local_ai[0] >= 60.0f && sim->world.net_mode != 1) {
        npc->local_ai[0] = 0.0f;
        npc->net_update = 1;
        npc->life = tr_f32_to_i32(mathhelper_clamp((float)(npc->life + 200),
                                                   0.0f, (float)npc->life_max));
    } else {
        npc->local_ai[0] = 0.0f;
    }

    /* NPC.cs 30387. (float)Math.PI * 2f * ai[0] / 300f then Sin then * 0.5f. */
    ang = ((float)3.14159265358979323846 * 2.0f * npc->ai[0]) / 300.0f;
    npc->velocity.x = 0.0f;
    npc->velocity.y = (float)sin((double)ang) * 0.5f;

    rc = hover_height(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;

    npc->ai[0] += 1.0f;
    if (npc->ai[0] >= 300.0f) {
        npc->ai[0] = 0.0f;
        npc->net_update = 1;
    }

    if (type == 493) {
        rc = pillar_idle_dust(sim, npc, 135, 0, 30416, 30424);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spawn_stardust(sim, npc, pl);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (type == 507) {
        rc = pillar_idle_dust(sim, npc, 242, 1, 30442, 30450);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (type == 422) {
        rc = pillar_idle_dust(sim, npc, 229, 1, 30463, 30471);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spawn_vortex(sim, npc, pl);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (type != 517)
        return TR_TICK_OK;

    rc = pillar_idle_dust(sim, npc, 6, 0, 30547, 30555);
    if (rc != TR_TICK_OK)
        return rc;
    rc = spawn_solar(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style94(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Types 422/493/507/517 have no VanillaFindFrame case. NPC.cs 58637. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style94_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-94 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
