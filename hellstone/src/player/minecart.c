/* Minecart track physics. Oracle: Minecart.cs (Initialize 57-482,
 * TrackCollision 495-838, GetOnTrack 1045-1083, OnTrack 1085-1094,
 * TrackRotation 1096-1106, GetWheelsPositions 1108-1119, WheelSparks
 * 1443-1450) and DelegateMethods.Minecart.Sparks (DelegateMethods.cs 136).
 * Track tiles are type 314 with FrontTrack = frameX, BackTrack = frameY.
 * Sounds are skipped on the dedicated server.
 */

#include "terraria/player/player.h"

#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum {
    TS_NO_TRACK = -1,
    TS_ABOVE_TRACK = 0,
    TS_ON_TRACK = 1,
    TS_BELOW_TRACK = 2,
    TS_ABOVE_FRONT = 3,
    TS_ABOVE_BACK = 4,
    TS_ON_FRONT = 5,
    TS_ON_BACK = 6
};

/* Build-once table from static data (Minecart.Initialize): the same for
 * every sim and never written after mc_init. */
static int mc_left[36];
static int mc_right[36];
static int mc_tile_height[36][8];
static int mc_track_type[36];
static int mc_boost_left[36];
static int mc_ready;

static void mc_init(void)
{
    if (mc_ready)
        return;
    memset(mc_left, 0, sizeof(mc_left));
    memset(mc_right, 0, sizeof(mc_right));
    memset(mc_track_type, 0, sizeof(mc_track_type));
    memset(mc_boost_left, 0, sizeof(mc_boost_left));
    for (int i = 0; i < 36; i++)
        for (int j = 0; j < 8; j++)
            mc_tile_height[i][j] = 5;
    {
    int num = 0;
    mc_left[num] = -1;
    mc_right[num] = -1;
    mc_tile_height[num][0] = -4;
    mc_tile_height[num][7] = -4;
    num++;
    mc_left[num] = 1;
    mc_right[num] = 1;
    num++;
    mc_left[num] = -1;
    mc_right[num] = 1;
    for (int k = 0; k < 4; k++) {
    mc_tile_height[num][k] = -1;
    }
    num++;
    mc_left[num] = 1;
    mc_right[num] = -1;
    for (int l = 4; l < 8; l++) {
    mc_tile_height[num][l] = -1;
    }
    num++;
    mc_left[num] = 2;
    mc_right[num] = 1;
    mc_tile_height[num][0] = 1;
    mc_tile_height[num][1] = 2;
    mc_tile_height[num][2] = 3;
    mc_tile_height[num][3] = 3;
    mc_tile_height[num][4] = 4;
    mc_tile_height[num][5] = 4;
    num++;
    mc_left[num] = 1;
    mc_right[num] = 2;
    mc_tile_height[num][2] = 4;
    mc_tile_height[num][3] = 4;
    mc_tile_height[num][4] = 3;
    mc_tile_height[num][5] = 3;
    mc_tile_height[num][6] = 2;
    mc_tile_height[num][7] = 1;
    num++;
    mc_left[num] = 1;
    mc_right[num] = 0;
    mc_tile_height[num][4] = 6;
    mc_tile_height[num][5] = 6;
    mc_tile_height[num][6] = 7;
    mc_tile_height[num][7] = 8;
    num++;
    mc_left[num] = 0;
    mc_right[num] = 1;
    mc_tile_height[num][0] = 8;
    mc_tile_height[num][1] = 7;
    mc_tile_height[num][2] = 6;
    mc_tile_height[num][3] = 6;
    num++;
    mc_left[num] = 0;
    mc_right[num] = 2;
    for (int m = 0; m < 8; m++) {
    mc_tile_height[num][m] = 8 - m;
    }
    num++;
    mc_left[num] = 2;
    mc_right[num] = 0;
    for (int n = 0; n < 8; n++) {
    mc_tile_height[num][n] = n + 1;
    }
    num++;
    mc_left[num] = 2;
    mc_right[num] = -1;
    mc_tile_height[num][0] = 1;
    mc_tile_height[num][1] = 2;
    for (int num2 = 2; num2 < 8; num2++) {
    mc_tile_height[num][num2] = -1;
    }
    num++;
    mc_left[num] = -1;
    mc_right[num] = 2;
    mc_tile_height[num][6] = 2;
    mc_tile_height[num][7] = 1;
    for (int num3 = 0; num3 < 6; num3++) {
    mc_tile_height[num][num3] = -1;
    }
    num++;
    mc_left[num] = 0;
    mc_right[num] = -1;
    mc_tile_height[num][0] = 8;
    mc_tile_height[num][1] = 7;
    mc_tile_height[num][2] = 6;
    for (int num4 = 3; num4 < 8; num4++) {
    mc_tile_height[num][num4] = -1;
    }
    num++;
    mc_left[num] = -1;
    mc_right[num] = 0;
    mc_tile_height[num][5] = 6;
    mc_tile_height[num][6] = 7;
    mc_tile_height[num][7] = 8;
    for (int num5 = 0; num5 < 5; num5++) {
    mc_tile_height[num][num5] = -1;
    }
    num++;
    mc_left[num] = -1;
    mc_right[num] = 1;
    mc_tile_height[num][0] = -4;
    num++;
    mc_left[num] = 1;
    mc_right[num] = -1;
    mc_tile_height[num][7] = -4;
    num++;
    mc_left[num] = 2;
    mc_right[num] = -1;
    for (int num6 = 0; num6 < 6; num6++) {
    mc_tile_height[num][num6] = num6 + 1;
    }
    mc_tile_height[num][6] = -3;
    mc_tile_height[num][7] = -3;
    num++;
    mc_left[num] = -1;
    mc_right[num] = 2;
    mc_tile_height[num][0] = -3;
    mc_tile_height[num][1] = -3;
    for (int num7 = 2; num7 < 8; num7++) {
    mc_tile_height[num][num7] = 8 - num7;
    }
    num++;
    mc_left[num] = 0;
    mc_right[num] = -1;
    for (int num8 = 0; num8 < 6; num8++) {
    mc_tile_height[num][num8] = 8 - num8;
    }
    mc_tile_height[num][6] = -3;
    mc_tile_height[num][7] = -3;
    num++;
    mc_left[num] = -1;
    mc_right[num] = 0;
    mc_tile_height[num][0] = -3;
    mc_tile_height[num][1] = -3;
    for (int num9 = 2; num9 < 8; num9++) {
    mc_tile_height[num][num9] = num9 + 1;
    }
    num++;
    mc_left[num] = -1;
    mc_right[num] = -1;
    mc_tile_height[num][0] = -4;
    mc_tile_height[num][7] = -4;
    mc_track_type[num] = 1;
    num++;
    mc_left[num] = 1;
    mc_right[num] = 1;
    mc_track_type[num] = 1;
    num++;
    mc_left[num] = -1;
    mc_right[num] = 1;
    mc_tile_height[num][0] = -4;
    mc_track_type[num] = 1;
    num++;
    mc_left[num] = 1;
    mc_right[num] = -1;
    mc_tile_height[num][7] = -4;
    mc_track_type[num] = 1;
    num++;
    mc_left[num] = -1;
    mc_right[num] = 1;
    for (int num10 = 0; num10 < 6; num10++) {
    mc_tile_height[num][num10] = -2;
    }
    num++;
    mc_left[num] = 1;
    mc_right[num] = -1;
    for (int num11 = 2; num11 < 8; num11++) {
    mc_tile_height[num][num11] = -2;
    }
    num++;
    mc_left[num] = 2;
    mc_right[num] = -1;
    mc_tile_height[num][0] = 1;
    mc_tile_height[num][1] = 2;
    for (int num12 = 2; num12 < 8; num12++) {
    mc_tile_height[num][num12] = -2;
    }
    num++;
    mc_left[num] = -1;
    mc_right[num] = 2;
    mc_tile_height[num][6] = 2;
    mc_tile_height[num][7] = 1;
    for (int num13 = 0; num13 < 6; num13++) {
    mc_tile_height[num][num13] = -2;
    }
    num++;
    mc_left[num] = 0;
    mc_right[num] = -1;
    mc_tile_height[num][0] = 8;
    mc_tile_height[num][1] = 7;
    mc_tile_height[num][2] = 6;
    for (int num14 = 3; num14 < 8; num14++) {
    mc_tile_height[num][num14] = -2;
    }
    num++;
    mc_left[num] = -1;
    mc_right[num] = 0;
    mc_tile_height[num][5] = 6;
    mc_tile_height[num][6] = 7;
    mc_tile_height[num][7] = 8;
    for (int num15 = 0; num15 < 5; num15++) {
    mc_tile_height[num][num15] = -2;
    }
    num++;
    mc_left[num] = 1;
    mc_right[num] = 1;
    mc_track_type[num] = 2;
    mc_boost_left[num] = 0;
    num++;
    mc_left[num] = 1;
    mc_right[num] = 1;
    mc_track_type[num] = 2;
    mc_boost_left[num] = 1;
    num++;
    mc_left[num] = 0;
    mc_right[num] = 2;
    for (int num16 = 0; num16 < 8; num16++) {
    mc_tile_height[num][num16] = 8 - num16;
    }
    mc_track_type[num] = 2;
    mc_boost_left[num] = 0;
    num++;
    mc_left[num] = 2;
    mc_right[num] = 0;
    for (int num17 = 0; num17 < 8; num17++) {
    mc_tile_height[num][num17] = num17 + 1;
    }
    mc_track_type[num] = 2;
    mc_boost_left[num] = 1;
    num++;
    mc_left[num] = 0;
    mc_right[num] = 2;
    for (int num18 = 0; num18 < 8; num18++) {
    mc_tile_height[num][num18] = 8 - num18;
    }
    mc_track_type[num] = 2;
    mc_boost_left[num] = 1;
    num++;
    mc_left[num] = 2;
    mc_right[num] = 0;
    for (int num19 = 0; num19 < 8; num19++) {
    mc_tile_height[num][num19] = num19 + 1;
    }
    mc_track_type[num] = 2;
    mc_boost_left[num] = 0;
    num++;
    for (int num21 = 0; num21 < 36; num21++) {
    int *array2 = mc_tile_height[num21];
    for (int num22 = 0; num22 < 8; num22++) {
    if (array2[num22] >= 0)
    array2[num22] = (8 - array2[num22]) * 2;
    }
    }
    }
    mc_ready = 1;
}

static int mc_check(tr_tick_sim_t *sim)
{
    /* The schema carries the connection / type / boost tables; the
     * translated Initialize must agree with them. */
    int32_t i;
    mc_init();
    for (i = 0; i < 36; i++) {
        if (mc_left[i] != sim->world.minecart_left_side_connection[i]
            || mc_right[i] != sim->world.minecart_right_side_connection[i]
            || mc_track_type[i] != sim->world.minecart_track_type[i]
            || mc_boost_left[i] != (sim->world.minecart_boost_left[i] ? 1 : 0))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Minecart tables differ from the checkpoint at %d", (int)i);
    }
    return TR_TICK_OK;
}

static const float k_magnet_x = 25.0f;
static const float k_magnet_y = 26.0f;

static int tile_track(const tr_tick_sim_t *sim, int32_t x, int32_t y, int *nactive_track,
                      int32_t *front, int32_t *back)
{
    const tr_world_t *w = &sim->ck->world;
    size_t id;
    uint32_t bits;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return -1;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    *nactive_track = (bits & TR_STATE_ACTIVE) && !(bits & TR_STATE_ACTUATED)
        && w->tile_type[id] == 314;
    *front = w->state[id].frame_x;
    *back = w->state[id].frame_y;
    return 0;
}

int tr_minecart_on_track(const tr_tick_sim_t *sim, float px, float py, int32_t w, int32_t h)
{
    /* Minecart.OnTrack Minecart.cs:1085. */
    float vx = px + ((float)(w / 2) - 25.0f) + k_magnet_x;
    float vy = py + (float)(h / 2) + k_magnet_y;
    int32_t x = tr_f32_to_i32(vx / 16.0f);
    int32_t y = tr_f32_to_i32(vy / 16.0f);
    const tr_world_t *wd = &sim->ck->world;
    if (x < 0 || y < 0 || x >= wd->width || y >= wd->height)
        return 0;
    return wd->tile_type[tr_tile_id(wd, x, y)] == 314;
}

int tr_minecart_get_on_track(tr_tick_sim_t *sim, int32_t tx, int32_t ty, float *px, float *py,
                             int32_t w, int32_t h)
{
    /* Minecart.GetOnTrack Minecart.cs:1045. 1 on track, 0 not, -1 error. */
    const tr_world_t *wd = &sim->ck->world;
    size_t id;
    float vx;
    float vy;
    float ox = (float)(w / 2) - 25.0f;
    float oy = (float)(h / 2);
    int32_t num;
    int32_t num2 = -1;
    int32_t num3 = 0;
    int32_t fx;
    int32_t i;

    if (mc_check(sim) != TR_TICK_OK)
        return -1;
    if (tx < 0 || ty < 0 || tx >= wd->width || ty >= wd->height)
        return 0;
    id = tr_tile_id(wd, tx, ty);
    if (wd->tile_type[id] != 314)
        return 0;
    fx = wd->state[id].frame_x;
    if (fx < 0 || fx >= 36) {
        (void)tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "GetOnTrack frameX %d", (int)fx);
        return -1;
    }
    vx = *px + ox + k_magnet_x;
    vy = *py + oy + k_magnet_y;
    num = tr_f32_to_i32(vx) % 16 / 2;
    for (i = num; i < 8; i++) {
        num3 = mc_tile_height[fx][i];
        if (num3 >= 0) {
            num2 = i;
            break;
        }
    }
    if (num2 == -1) {
        for (i = num - 1; i >= 0; i--) {
            num3 = mc_tile_height[fx][i];
            if (num3 >= 0) {
                num2 = i;
                break;
            }
        }
    }
    if (num2 == -1)
        return 0;
    vx = (float)(tx * 16 + num2 * 2);
    vy = (float)(ty * 16 + num3);
    vx -= k_magnet_x;
    vy -= k_magnet_y;
    vx -= ox;
    vy -= oy;
    *px = vx;
    *py = vy;
    return 1;
}

static int mc_sparks(tr_tick_sim_t *sim, float dx, float dy, float rotation, int mech)
{
    /* DelegateMethods.Minecart.Sparks DelegateMethods.cs:136-151 (SparksMeow
     * 291-307 differs only in the shader); SparksMech 274-289: dust 260 and
     * fadeIn scale + 0.5. */
    float ox = tr_rng_next_max(&sim->main_rand, 2, 138u) == 0 ? 13.0f : -13.0f;
    float c = (float)cos((double)rotation);
    float s = (float)sin((double)rotation);
    int32_t ds = 6000;
    int32_t sx;
    int32_t sy;
    float fade;
    float vx;
    float vy;
    float px;
    float py;
    int rc;

    dx += ox * c;
    dy += ox * s;
    sx = tr_rng_next_range(&sim->main_rand, -2, 3, 139u);
    sy = tr_rng_next_range(&sim->main_rand, -2, 3, 139u);
    rc = tr_npc_dust_new(sim, dx, dy, 1, 1, mech ? 260 : 213, (float)sx, (float)sy, 0, 0, 0, 0,
                         0, 1.0f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
    fade = tr_npc_dust_get_scale(sim, ds) + (mech ? 0.5f : 1.0f)
        + 0.01f * (float)tr_rng_next_range(&sim->main_rand, 0, 51, 141u);
    TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", fade));
    if (tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy) != TR_TICK_OK) {
        vx = 0.0f;
        vy = 0.0f;
    }
    {
        float m = (float)tr_rng_next_range(&sim->main_rand, 15, 51, 143u) * 0.01f;
        vx *= m;
        vy *= m;
    }
    vx *= (float)tr_rng_next_range(&sim->main_rand, 25, 101, 144u) * 0.01f;
    vy -= (float)tr_rng_next_range(&sim->main_rand, 15, 31, 145u) * 0.1f;
    TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy));
    if (tr_npc_dust_get_vec2(sim, ds, "position", &px, &py) == TR_TICK_OK)
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", px, py - 4.0f));
    if (tr_rng_next_max(&sim->main_rand, 3, 147u) != 0)
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 0));
    else
        TR_TRY(tr_npc_dust_scale_mul(sim, ds, 0.6f));
    return TR_TICK_OK;
}


static int mc_dust_alpha_add(tr_tick_sim_t *sim, int32_t ds, int32_t add)
{
    tr_ck_value_t *obj = tr_npc_dust_obj(sim, ds);
    tr_ck_value_t *f = obj ? tr_ck_obj_field_fast(obj, "alpha") : NULL;
    if (!f || f->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust %d alpha", (int)ds);
    f->u.i32 += add;
    /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    return tr_world_dust_typed_sync_slot(sim, ds);
}

static uint8_t mc_lerp_ch(uint8_t a, uint8_t b, float t)
{
    /* Color.Lerp (FNA): clamp, then (int)MathHelper.Lerp per channel. */
    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;
    return (uint8_t)(int32_t)((float)a + ((float)b - (float)a) * t);
}

/* The tail SparksFart and SparksTerraFart share (DelegateMethods.cs
 * 236-249, 262-275). */
static int mc_fart_dust_tail(tr_tick_sim_t *sim, int32_t ds, int terra)
{
    float vx, vy, px, py, m;
    if (tr_rng_next_max(&sim->main_rand, 2, 237u) == 0)
        TR_TRY(mc_dust_alpha_add(sim, ds, 25));
    if (tr_rng_next_max(&sim->main_rand, 2, 240u) == 0)
        TR_TRY(mc_dust_alpha_add(sim, ds, 25));
    TR_TRY(tr_npc_dust_set_bool(sim, ds, terra ? "noLightEmittence" : "noLight", 1));
    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity",
                                tr_rng_next_max(&sim->main_rand, 3, 244u) == 0));
    if (tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy) != TR_TICK_OK) {
        vx = 0.0f;
        vy = 0.0f;
    }
    m = (float)tr_rng_next_range(&sim->main_rand, 15, 51, 245u) * 0.01f;
    vx *= m;
    vy *= m;
    vx *= (float)tr_rng_next_range(&sim->main_rand, 25, 101, 246u) * 0.01f;
    vy -= (float)tr_rng_next_range(&sim->main_rand, 15, 31, 247u) * 0.1f;
    TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy));
    if (tr_npc_dust_get_vec2(sim, ds, "position", &px, &py) == TR_TICK_OK)
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", px, py - 4.0f));
    return TR_TICK_OK;
}

static int mc_sparks_fart(tr_tick_sim_t *sim, float dx, float dy, float rotation, int terra)
{
    /* DelegateMethods.Minecart.SparksFart 233-250 / SparksTerraFart 252-276. */
    float ox, c, sn;
    int32_t ds = 6000, sx, sy;
    int rc;
    if (terra && tr_rng_next_max(&sim->main_rand, 2, 254u) == 0)
        terra = 0;
    ox = tr_rng_next_max(&sim->main_rand, 2, 235u) == 0 ? 13.0f : -13.0f;
    c = (float)cos((double)rotation);
    sn = (float)sin((double)rotation);
    dx += ox * c - 0.0f * sn;
    dy += ox * sn + 0.0f * c;
    sx = tr_rng_next_range(&sim->main_rand, -2, 3, 236u);
    sy = tr_rng_next_range(&sim->main_rand, -2, 3, 236u);
    if (!terra) {
        rc = tr_npc_dust_new(sim, dx, dy, 1, 1, 211, (float)sx, (float)sy, 50, 0, 0, 0, 0,
                             0.8f, &ds);
    } else {
        float t = (float)tr_rng_next_double(&sim->main_rand, 262u) * 0.3f;
        rc = tr_npc_dust_new(sim, dx, dy, 1, 1, 107, (float)sx, (float)sy, 100,
                             mc_lerp_ch(64, 255, t), mc_lerp_ch(220, 255, t),
                             mc_lerp_ch(96, 255, t), 255, 0.8f, &ds);
    }
    if (rc != TR_TICK_OK)
        return rc;
    return mc_fart_dust_tail(sim, ds, terra);
}

int tr_minecart_spawn_fart_cloud(tr_tick_sim_t *sim, tr_tick_player_t *p, float px, float py,
                                 int32_t w, int32_t h, int use_delay)
{
    /* DelegateMethods.Minecart.SpawnFartCloud DelegateMethods.cs 167-210
     * (the fart carts' jumping, landing and bumper sounds). */
    const float num = 10.0f, y = -4.0f;
    float vx0 = px + (float)(w / 2 - 18), vy0 = py + (float)(h - 16);
    float v2x = p->velocity.x * 0.1f, v2y = p->velocity.y * 0.1f;
    float len = (float)sqrt((double)(v2x * v2x + v2y * v2y));
    int k;
    int rc;
    if (use_delay) {
        if (p->fart_kart_cloud_delay > 0)
            return TR_TICK_OK;
        p->fart_kart_cloud_delay = 20;
    }
    if (len > 2.0f) {
        /* SafeNormalize(Vector2.Zero) * 2. */
        if ((v2x == 0.0f && v2y == 0.0f) || v2x != v2x || v2y != v2y) {
            v2x = 0.0f;
            v2y = 0.0f;
        } else {
            float inv = 1.0f / len;
            v2x = v2x * inv * 2.0f;
            v2y = v2y * inv * 2.0f;
        }
    }
    for (k = 0; k < 3; k++) {
        float ox = k == 0 ? 0.0f : (k == 1 ? 0.0f - num : num);
        int32_t type = tr_rng_next_range(&sim->main_rand, 435, 438, 181u);
        int32_t g = 600;
        float gx, gy;
        rc = tr_npc_gore_new(sim, vx0 + ox, vy0 + y, 0.0f, 0.0f, type, 1.0f, &g);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_npc_gore_get_vec2(sim, g, "velocity", &gx, &gy) != TR_TICK_OK) {
            gx = 0.0f;
            gy = 0.0f;
        }
        gx *= 0.2f;
        gy *= 0.2f;
        gx += v2x;
        gy += v2y;
        gy *= 0.75f;
        TR_TRY(tr_npc_gore_set_vec2(sim, g, "velocity", gx, gy));
    }
    if (p->mount.active && p->mount.type == 53) {
        float v3x = px + (float)(w / 2), v3y = py + (float)(h + 10);
        const float num3 = 30.0f, num4 = -16.0f;
        int i;
        for (i = 0; i < 15; i++) {
            float ax = (float)tr_rng_next_double(&sim->main_rand, 198u);
            float ay = (float)tr_rng_next_double(&sim->main_rand, 198u);
            float dpx = v3x + (0.0f - num3 + num3 * 2.0f * ax);
            float dpy = v3y + num4 * ay;
            float t = (float)tr_rng_next_double(&sim->main_rand, 198u) * 0.3f;
            float dvx, dvy, m;
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, dpx, dpy, 0, 0, 107, 0.0f, 0.0f, 100, mc_lerp_ch(64, 255, t),
                                 mc_lerp_ch(220, 255, t), mc_lerp_ch(96, 255, t), 255, 0.6f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            /* NewDustPerfect: position, velocity = Vector2.Zero. */
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", dpx, dpy));
            dvx = 0.0f;
            dvy = 0.0f;
            m = (float)tr_rng_next_range(&sim->main_rand, 15, 51, 199u) * 0.01f;
            dvx *= m;
            dvy *= m;
            dvx *= (float)tr_rng_next_range(&sim->main_rand, 25, 101, 200u) * 0.01f;
            dvy -= (float)tr_rng_next_range(&sim->main_rand, 15, 31, 201u) * 0.1f;
            dvx += v2x;
            dvy += v2y;
            dvy *= 0.75f;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", dvx, dvy));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                       0.2f + (float)tr_rng_next_double(&sim->main_rand, 205u) * 0.1f));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity",
                                        tr_rng_next_max(&sim->main_rand, 3, 206u) == 0));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1));
        }
    }
    return TR_TICK_OK;
}

int tr_minecart_wheel_sparks(tr_tick_sim_t *sim, const tr_tick_player_t *p, float rotation,
                             float px, float py, int32_t w, int32_t h, int32_t count)
{
    /* Minecart.WheelSparks Minecart.cs:1443 with mount.Delegations.MinecartDust;
     * DelegateMethods.Minecart.rotation is the player's fullRotation. */
    float dx = px + ((float)(w / 2) - 25.0f) + k_magnet_x;
    float dy = py + (float)(h / 2) + k_magnet_y;
    int32_t t = p->mount.type;
    int32_t i;
    int rc;
    /* MountDelegatesData.MinecartDust: Sparks for every SetAsMinecart cart
     * (Mount.cs 2120) and 13; SparksMeow for 33 (746); SparksMech for 11
     * (1215); SparksFart / SparksTerraFart for the fart carts 51 / 53 (831,
     * 839). */
    for (i = 0; i < count; i++) {
        if (t == 51 || t == 53)
            rc = mc_sparks_fart(sim, dx, dy, rotation, t == 53); /* Mount.cs 831, 839 */
        else
            rc = mc_sparks(sim, dx, dy, rotation, t == 11);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_minecart_track_collision(tr_tick_sim_t *sim, tr_tick_player_t *p, float *pos_x,
                                float *pos_y, float *vel_x, float *vel_y, tr_tick_vec2_t *last_boost,
                                int32_t width, int32_t height, int follow_down, int follow_up,
                                int32_t fall_start, int track_only, uint8_t *result_out)
{
    /* Minecart.TrackCollision Minecart.cs:495-838. */
    const float default_gravity = 0.4f;
    float vecx = (float)(width / 2) - 25.0f;
    float vecy = (float)(height / 2);
    float v2x = *pos_x + vecx + k_magnet_x;
    float v2y = *pos_y + vecy + k_magnet_y;
    float v3x = *vel_x;
    float v3y = *vel_y;
    float num = (float)sqrt((double)(v3x * v3x + v3y * v3y));
    float v4x;
    float v4y;
    int t_nactive = 0;
    int32_t t_front = 0;
    int32_t t_back = 0;
    int flag = 0;
    int flag2 = 1;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int track_state = TS_NO_TRACK;
    int flag3 = 0;
    int flag4 = 0;
    int flag5 = 0;
    int flag6 = 0;
    float v5x = 0.0f;
    float v5y = 0.0f;
    float v6x = 0.0f;
    float v6y = 0.0f;
    uint8_t result = 0;
    int guard = 0;
    int rc;

    rc = mc_check(sim);
    if (rc != TR_TICK_OK)
        return rc;
    if (follow_down && follow_up) {
        follow_down = 0;
        follow_up = 0;
    }
    {
        /* Vector2.Normalize (FNA): NaN for the zero vector. */
        float val = 1.0f / (float)sqrt((double)(v3x * v3x + v3y * v3y));
        v3x *= val;
        v3y *= val;
    }
    v4x = v2x;
    v4y = v2y;
    for (;;) {
        int32_t num5 = tr_f32_to_i32(v4x / 16.0f);
        int32_t num6 = tr_f32_to_i32(v4y / 16.0f);
        int32_t num7 = tr_f32_to_i32(v4x) % 16 / 2;
        int flag7;
        int track_state2;
        int flag8;

        if (++guard > 100000)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TrackCollision did not terminate");
        if (flag2)
            num4 = num7;
        flag7 = num7 != num4;
        if ((track_state == TS_ON_BACK || track_state == TS_ON_TRACK || track_state == TS_ON_FRONT)
            && num5 != num2) {
            int32_t num8 = track_state != TS_ON_BACK ? t_front : t_back;
            int conn;
            if (num8 < 0 || num8 >= 36)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TrackCollision track id %d", (int)num8);
            conn = !(v3x < 0.0f) ? mc_right[num8] : mc_left[num8];
            if (conn == 0) {
                num6--;
                v4y -= 2.0f;
            } else if (conn == 2) {
                num6++;
                v4y += 2.0f;
            }
        }
        track_state2 = TS_NO_TRACK;
        flag8 = 0;
        if (num5 != num2 || num6 != num3) {
            if (flag2)
                flag2 = 0;
            else
                flag8 = 1;
            if (tile_track(sim, num5, num6, &t_nactive, &t_front, &t_back) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TrackCollision tile out of world");
            flag = t_nactive;
        }
        if (flag) {
            int track_state3 = TS_NO_TRACK;
            int32_t num9 = t_front;
            int32_t num10 = t_back;
            int32_t num11;
            if (num9 < 0 || num9 >= 36 || num10 < -1 || num10 >= 36)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TrackCollision track frame");
            num11 = mc_tile_height[num9][num7];
            switch (num11) {
            case -4:
                if (track_state == TS_ON_FRONT) {
                    if (track_only) {
                        v4x -= v6x;
                        v4y -= v6y;
                        num = 0.0f;
                        track_state2 = TS_ON_FRONT;
                        flag6 = 1;
                    } else {
                        track_state2 = TS_NO_TRACK;
                        flag5 = 1;
                    }
                }
                break;
            case -1:
                if (track_state == TS_ON_FRONT) {
                    v4x -= v6x;
                    v4y -= v6y;
                    num = 0.0f;
                    track_state2 = TS_ON_FRONT;
                    flag6 = 1;
                }
                break;
            case -2:
                if (track_state != TS_ON_FRONT)
                    break;
                if (track_only) {
                    v4x -= v6x;
                    v4y -= v6y;
                    num = 0.0f;
                    track_state2 = TS_ON_FRONT;
                    flag6 = 1;
                    break;
                }
                if (v3x < 0.0f) {
                    float num14 = (float)(num5 * 16 + (num7 + 1) * 2) - v4x;
                    v4x += num14;
                    num += num14 / v3x;
                }
                v3x = 0.0f - v3x;
                result |= 1u << 1;
                track_state2 = TS_ON_FRONT;
                break;
            case -3:
                if (track_state == TS_ON_FRONT) {
                    float a;
                    track_state = TS_NO_TRACK;
                    if (*vel_x > 0.0f)
                        a = mc_left[num9] != 2 ? 3.14159274f / 4.0f : -(3.14159274f / 4.0f);
                    else
                        a = mc_right[num9] != 2 ? -(3.14159274f / 4.0f) : 3.14159274f / 4.0f;
                    /* Vector2.Transform((Velocity.X, 0), CreateRotationZ(a)). */
                    v5x = *vel_x * (float)cos((double)a);
                    v5y = *vel_x * (float)sin((double)a);
                    v5x = *vel_x;
                    flag4 = 1;
                    num = 0.0f;
                }
                break;
            default: {
                float num12 = (float)(num6 * 16 + num11);
                int track_state4;
                if (num5 != num2 && track_state == TS_NO_TRACK && v4y > num12 && v4y - num12 < 2.0f) {
                    flag8 = 0;
                    track_state = TS_ABOVE_FRONT;
                }
                track_state4 = !(v4y < num12) ? (!(v4y > num12) ? TS_ON_TRACK : TS_BELOW_TRACK)
                                              : TS_ABOVE_TRACK;
                if (num10 != -1) {
                    float num13 = (float)(num6 * 16 + mc_tile_height[num10][num7]);
                    track_state3 = !(v4y < num13) ? (!(v4y > num13) ? TS_ON_TRACK : TS_BELOW_TRACK)
                                                  : TS_ABOVE_TRACK;
                }
                switch (track_state4) {
                case TS_ON_TRACK:
                    track_state2 = track_state3 == TS_ON_TRACK ? TS_ON_TRACK : TS_ON_FRONT;
                    break;
                case TS_ABOVE_TRACK:
                    switch (track_state3) {
                    case TS_ON_TRACK: track_state2 = TS_ON_BACK; break;
                    case TS_BELOW_TRACK: track_state2 = TS_ABOVE_FRONT; break;
                    case TS_ABOVE_TRACK: track_state2 = TS_ABOVE_TRACK; break;
                    default: track_state2 = TS_ABOVE_FRONT; break;
                    }
                    break;
                case TS_BELOW_TRACK:
                    switch (track_state3) {
                    case TS_ON_TRACK: track_state2 = TS_ON_BACK; break;
                    case TS_ABOVE_TRACK: track_state2 = TS_ABOVE_BACK; break;
                    case TS_BELOW_TRACK: track_state2 = TS_BELOW_TRACK; break;
                    default: track_state2 = TS_BELOW_TRACK; break;
                    }
                    break;
                default:
                    break;
                }
                break;
            }
            }
        }
        if (!flag8) {
            if (track_state != track_state2) {
                int flag9 = 0;
                if (flag7 || v3y > 0.0f) {
                    int32_t num17 = -1;
                    switch (track_state) {
                    case TS_ABOVE_TRACK:
                        if (track_state2 == TS_ABOVE_FRONT)
                            track_state2 = TS_ON_BACK;
                        else if (track_state2 == TS_ABOVE_BACK)
                            track_state2 = TS_ON_FRONT;
                        else if (track_state2 == TS_ABOVE_TRACK)
                            track_state2 = TS_ON_TRACK;
                        break;
                    case TS_ABOVE_FRONT:
                        if (track_state2 == TS_BELOW_TRACK)
                            track_state2 = TS_ON_FRONT;
                        break;
                    case TS_ABOVE_BACK:
                        if (track_state2 == TS_BELOW_TRACK)
                            track_state2 = TS_ON_BACK;
                        break;
                    case TS_ON_FRONT:
                        track_state2 = TS_ON_FRONT;
                        flag9 = 1;
                        break;
                    case TS_ON_BACK:
                        track_state2 = TS_ON_BACK;
                        flag9 = 1;
                        break;
                    case TS_ON_TRACK: {
                        int32_t num15 = mc_tile_height[t_front][num7];
                        int32_t num16 = (t_back >= 0 && t_back < 36) ? mc_tile_height[t_back][num7] : 0;
                        if (t_back < 0 || t_back >= 36)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TrackCollision BackTrack index");
                        track_state2 = follow_down ? (num15 >= num16 ? TS_ON_FRONT : TS_ON_BACK)
                                       : (!follow_up ? TS_ON_FRONT
                                          : (num15 >= num16 ? TS_ON_BACK : TS_ON_FRONT));
                        flag9 = 1;
                        break;
                    }
                    default:
                        break;
                    }
                    if (track_state2 == TS_ON_TRACK || track_state2 == TS_ON_FRONT)
                        num17 = t_front;
                    else if (track_state2 == TS_ON_BACK)
                        num17 = t_back;
                    if (num17 != -1) {
                        if (num17 < 0 || num17 >= 36)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TrackCollision track id");
                        if (!flag9 && *vel_y > default_gravity) {
                            int32_t num18 = tr_f32_to_i32(*pos_y / 16.0f);
                            if (fall_start < num18 - 1) {
                                /* MinecartLandingSound (Minecart.cs 731):
                                 * LandingSoundFart spawns the fart cloud. */
                                if (p->mount.type == 51 || p->mount.type == 53) {
                                    rc = tr_minecart_spawn_fart_cloud(sim, p, *pos_x, *pos_y, width, height, 0);
                                    if (rc != TR_TICK_OK)
                                        return rc;
                                }
                                rc = tr_minecart_wheel_sparks(sim, p, p->full_rotation, *pos_x, *pos_y, width, height, 10);
                                if (rc != TR_TICK_OK)
                                    return rc;
                            }
                        }
                        if (track_state == TS_ABOVE_FRONT && mc_track_type[num17] == 1)
                            flag3 = 1;
                        v3y = 0.0f;
                        v4y = (float)(num6 * 16 + mc_tile_height[num17][num7]);
                    }
                }
            }
        } else if (track_state2 == TS_ON_FRONT || track_state2 == TS_ON_BACK
                   || track_state2 == TS_ON_TRACK) {
            if (flag && mc_track_type[t_front] == 1)
                flag3 = 1;
            v3y = 0.0f;
        }
        if (track_state2 == TS_ON_FRONT) {
            int32_t num19 = t_front;
            if (mc_track_type[num19] == 2 && last_boost->x == 0.0f && last_boost->y == 0.0f) {
                last_boost->x = (float)num5;
                last_boost->y = (float)num6;
                if (mc_boost_left[num19])
                    result |= 1u << 4;
                else
                    result |= 1u << 5;
            }
        }
        num4 = num7;
        track_state = track_state2;
        num2 = num5;
        num3 = num6;
        if (num > 0.0f) {
            float num20 = fmodf(v4x, 2.0f);
            float num21 = fmodf(v4y, 2.0f);
            float num22 = 3.0f;
            float num23 = 3.0f;
            float num24;
            float num25;
            float num26;
            if (v3x < 0.0f)
                num22 = num20 + 0.125f;
            else if (v3x > 0.0f)
                num22 = 2.0f - num20;
            if (v3y < 0.0f)
                num23 = num21 + 0.125f;
            else if (v3y > 0.0f)
                num23 = 2.0f - num21;
            if (num22 == 3.0f && num23 == 3.0f)
                break;
            num24 = fabsf(num22 / v3x);
            num25 = fabsf(num23 / v3y);
            num26 = num24 < num25 ? num24 : num25;
            if (num26 > num) {
                v6x = v3x * num;
                v6y = v3y * num;
                num = 0.0f;
            } else {
                v6x = v3x * num26;
                v6y = v3y * num26;
                num -= num26;
            }
            v4x += v6x;
            v4y += v6y;
            continue;
        }
        if (last_boost->x != (float)num2 || last_boost->y != (float)num3) {
            last_boost->x = 0.0f;
            last_boost->y = 0.0f;
        }
        break;
    }
    if (flag3)
        result |= 1u << 3;
    if (flag5) {
        *vel_x = v4x - v2x;
        *vel_y = default_gravity;
    } else if (flag4) {
        result |= 1u << 2;
        *vel_x = v5x;
        *vel_y = v5y;
    } else if (result & (1u << 1)) {
        *vel_x = 0.0f - *vel_x;
        *pos_x = v4x - k_magnet_x - vecx - *vel_x;
        if (v3y == 0.0f)
            *vel_y = 0.0f;
    } else {
        if (flag6)
            *vel_x = v4x - v2x;
        if (v3y == 0.0f)
            *vel_y = 0.0f;
    }
    *pos_y += v4y - v2y - *vel_y;
    {
        /* Math.Round(Position.Y, 2): scale, round half to even, unscale. */
        double d = (double)*pos_y * 100.0;
        d = nearbyint(d);
        d /= 100.0;
        *pos_y = (float)d;
    }
    if (track_state == TS_ON_TRACK || track_state == TS_ON_FRONT || track_state == TS_ON_BACK)
        result |= 1u;
    *result_out = result;
    return TR_TICK_OK;
}

int tr_minecart_track_rotation(tr_tick_sim_t *sim, tr_tick_player_t *p, float *rotation,
                               float px, float py, int32_t w, int32_t h, int follow_down,
                               int follow_up, float *out)
{
    /* Minecart.TrackRotation / GetWheelsPositions Minecart.cs:1096-1119. */
    tr_tick_vec2_t lb = { 0.0f, 0.0f };
    float lx = px, ly = py, rx = px, ry = py;
    float vx = -12.0f, vy = 0.0f;
    uint8_t res;
    float num, num2, num3, num4, num5;
    int rc;

    rc = tr_minecart_track_collision(sim, p, &lx, &ly, &vx, &vy, &lb, w, h, follow_down,
                                     follow_up, 0, 1, &res);
    if (rc != TR_TICK_OK)
        return rc;
    lx += vx;
    ly += vy;
    vx = 12.0f;
    vy = 0.0f;
    rc = tr_minecart_track_collision(sim, p, &rx, &ry, &vx, &vy, &lb, w, h, follow_down,
                                     follow_up, 0, 1, &res);
    if (rc != TR_TICK_OK)
        return rc;
    rx += vx;
    ry += vy;
    num = ry - ly;
    num2 = rx - lx;
    num3 = num / num2;
    num4 = ly + (px - lx) * num3;
    num5 = (px - (float)tr_f32_to_i32(px)) * num3;
    *rotation = (float)atan2((double)num, (double)num2);
    *out = num4 - py + num5;
    return TR_TICK_OK;
}
