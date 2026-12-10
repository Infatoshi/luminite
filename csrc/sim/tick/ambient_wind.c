/* Main._ambientWindSys.Update (Main.cs 15516, GameContent/AmbientWindSystem.cs):
 * graveyard floor and airborne clouds. The system draws from its own
 * UnifiedRandom; vanilla seeds it from Environment.TickCount, so it is only
 * reproducible because oracle strip 0088 seeds it at restore
 * (tr_ambient_wind_start). Gores go through Gore.NewGorePerfect, which
 * draws from Main.rand. */

#include "terraria/world/ambient_wind.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include "world_update_priv.h"

#include <math.h>

/* Strip 0088: every tape restore seeds Main._ambientWindSys._random with
 * UnifiedRandom 0x4C554D47 ('LUMG'), zeroes _updatesCounter and clears
 * _spotsForAirboneWind. */
#define TR_AMBIENT_WIND_SEED_KNOWN 1
#define TR_AMBIENT_WIND_SEED 0x4C554D47

void tr_ambient_wind_start(tr_tick_sim_t *sim)
{
    tr_rng_stream_init(&sim->ambient_wind_rand, 5);
    sim->ambient_wind_seeded = TR_AMBIENT_WIND_SEED_KNOWN;
    if (TR_AMBIENT_WIND_SEED_KNOWN)
        tr_rng_stream_seed(&sim->ambient_wind_rand, TR_AMBIENT_WIND_SEED);
    sim->ambient_wind_updates = 0;
    sim->ambient_wind_spot_n = 0;
}

static float aw_float(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->ambient_wind_rand, site);
}

/* Utils.NextFloatDirection Utils.cs 755. */
static float aw_float_dir(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->ambient_wind_rand, site) * 2.0f - 1.0f;
}

static int tile_allows_wind(const tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    /* DoesTileAllowWind AmbientWindSystem.cs 144-150. */
    if (!wu_in_array(w, x, y) || !wu_active(w, x, y))
        return 1;
    return !wu_solid(sim, wu_type(w, x, y));
}

/* WorldGen.SolidTile(Tile) WorldGen.cs 51856. */
static int solid_tile(const tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    uint16_t t;
    if (!wu_in_array(w, x, y) || !wu_active(w, x, y))
        return 0;
    t = wu_type(w, x, y);
    return wu_solid(sim, t) && !wu_solid_top(sim, t) && !wu_half(w, x, y)
        && wu_slope(w, x, y) == 0 && !wu_inactive(w, x, y);
}

/* SpawnFloorCloud AmbientWindSystem.cs 109-121. */
static int spawn_floor_cloud(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    float px = (float)x * 16.0f + 8.0f;
    float py = (float)(y - 1) * 16.0f + 8.0f;
    int32_t type = tr_rng_next_range(&sim->ambient_wind_rand, 1087, 1090, 112u);
    float num = 16.0f * aw_float(sim, 113u);
    float scale;
    float wind = sim->world.wind_speed_current; /* Main.WindForVisuals */
    py -= num;
    if (num < 4.0f)
        type = 1090;
    scale = 0.8f + aw_float(sim, 119u) * 0.2f;
    /* Vector2.UnitX * 0.4f * WindForVisuals. */
    return tr_npc_gore_new_perfect(sim, px, py, (1.0f * 0.4f) * wind, (0.0f * 0.4f) * wind,
                                   type, scale);
}

/* SpawnAirborneCloud AmbientWindSystem.cs 66-107. */
static int spawn_airborne_cloud(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t num = tr_rng_next_range(&sim->ambient_wind_rand, 2, 6, 68u);
    float num2 = 1.1f, num3 = 2.2f;
    float num4 = 0.023561945f * aw_float_dir(sim, 71u);
    float num5 = 0.023561945f * aw_float_dir(sim, 72u);
    float v2x, v2y, num6;
    float wind = sim->world.wind_speed_current;
    int32_t i;
    int rc;

    while (num5 > -0.011780973f && num5 < 0.011780973f)
        num5 = 0.023561945f * aw_float_dir(sim, 74u);
    if (tr_rng_next_max(&sim->ambient_wind_rand, 4, 76u) == 0) {
        num = tr_rng_next_range(&sim->ambient_wind_rand, 9, 16, 77u);
        num2 = 1.1f;
        num3 = 1.2f;
    } else if (tr_rng_next_max(&sim->ambient_wind_rand, 4, 81u) == 0) {
        num = tr_rng_next_range(&sim->ambient_wind_rand, 9, 16, 82u);
        num2 = 1.1f;
        num3 = 0.2f;
    }
    v2x = (float)x * 16.0f + 8.0f; /* Point.ToWorldCoordinates */
    v2y = (float)y * 16.0f + 8.0f;
    num4 -= num5 * (float)num * 0.5f;
    num6 = num4;
    for (i = 0; i < num; i++) {
        float ang, ux, uy, k, v3x, v3y, num8, num9, c, sn, v4x, v4y;
        int32_t type;
        if (tr_rng_next_max(&sim->main_rand, 10, 95u) == 0)
            num5 *= aw_float_dir(sim, 96u);
        /* NextVector2Circular(4, 4): NextVector2Unit * (4, 4) * NextFloat. */
        ang = 0.0f + 6.28318548f * aw_float(sim, 98u);
        ux = (float)cos((double)ang);
        uy = (float)sin((double)ang);
        k = aw_float(sim, 98u);
        v3x = (ux * 4.0f) * k;
        v3y = (uy * 4.0f) * k;
        type = 1091 + tr_rng_next_max(&sim->ambient_wind_rand, 2, 99u) * 2;
        num8 = num2 + aw_float(sim, 101u) * num3;
        num9 = num6 + num5;
        /* Vector2.UnitX.RotatedBy(num9) * 1.4f (Utils.cs 966-975). */
        c = (float)cos((double)num9);
        sn = (float)sin((double)num9);
        v4x = (1.0f * c - 0.0f * sn) * 1.4f;
        v4y = (1.0f * sn + 0.0f * c) * 1.4f;
        rc = tr_npc_gore_new_perfect(sim, (v2x + v3x) - (-10.0f), (v2y + v3y) - 0.0f,
                                     v4x * wind, v4y * wind, type, num8);
        if (rc != TR_TICK_OK)
            return rc;
        v2x += (v4x * 6.5f) * num8;
        v2y += (v4y * 6.5f) * num8;
        num6 = num9;
    }
    return TR_TICK_OK;
}

int tr_ambient_wind_update(tr_tick_sim_t *sim)
{
    const tr_tick_player_t *p;
    const tr_world_t *w = wu_wc(sim);
    int32_t cx, cy, x0, y0, i, j, k;
    int rc;

    if (sim->world.my_player < 0 || sim->world.my_player >= sim->player_count)
        return TR_TICK_OK;
    p = &sim->players[sim->world.my_player];
    if (!(p->zone4.value & (1u << 6))) /* ZoneGraveyard zone4[6] */
        return TR_TICK_OK;
    if (!sim->ambient_wind_seeded)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AmbientWindSystem without the strip-0088 seed "
                                "(Environment.TickCount) AmbientWindSystem.cs 9");
    sim->ambient_wind_updates++;
    /* GetTileWorkSpace: Center.ToTileCoordinates, 120 x 30. */
    cx = tr_f32_to_i32(p->position.x + (float)(p->width / 2)) >> 4;
    cy = tr_f32_to_i32(p->position.y + (float)(p->height / 2)) >> 4;
    x0 = cx - 60;
    y0 = cy - 15;
    for (i = x0; i < x0 + 120; i++) {
        for (j = y0; j < y0 + 30; j++) {
            /* TrySpawningWind AmbientWindSystem.cs 46-64. */
            if (i < 10 || j < 10 || i >= sim->world.max_tiles_x - 10
                || j >= sim->world.max_tiles_y - 10)
                continue;
            /* TestAirCloud AmbientWindSystem.cs 123-142. */
            if (tr_rng_next_max(&sim->ambient_wind_rand, 120000, 125u) == 0) {
                int ok = 1;
                for (k = -2; k <= 2 && ok; k++) {
                    if (k == 0)
                        continue;
                    if (!tile_allows_wind(sim, w, i + k, j) || !tile_allows_wind(sim, w, i, j + k))
                        ok = 0;
                }
                if (ok) {
                    if (sim->ambient_wind_spot_n >= 64)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "AmbientWindSystem airborne spots over 64");
                    sim->ambient_wind_spot[sim->ambient_wind_spot_n][0] = i;
                    sim->ambient_wind_spot[sim->ambient_wind_spot_n][1] = j;
                    sim->ambient_wind_spot_n++;
                }
            }
            if (!wu_active(w, i, j) || wu_slope(w, i, j) > 0 || wu_half(w, i, j)
                || !wu_solid(sim, wu_type(w, i, j)))
                continue;
            if (!solid_tile(sim, w, i, j - 1)
                && tr_rng_next_max(&sim->ambient_wind_rand, 120, 60u) == 0) {
                rc = spawn_floor_cloud(sim, i, j);
                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->ambient_wind_rand, 3, 62u) == 0) {
                    rc = spawn_floor_cloud(sim, i, j - 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    if (sim->ambient_wind_updates % 30 == 0) {
        for (k = 0; k < sim->ambient_wind_spot_n; k++) {
            rc = spawn_airborne_cloud(sim, sim->ambient_wind_spot[k][0], sim->ambient_wind_spot[k][1]);
            if (rc != TR_TICK_OK)
                return rc;
        }
        sim->ambient_wind_spot_n = 0;
    }
    return TR_TICK_OK;
}
