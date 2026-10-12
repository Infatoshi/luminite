/* Exact port of NPC.AI_123_Deerclops.
 * Oracle: NPC.cs 32036-32038 / 32326-32937. Census type 668.
 * FindFrame type 668: NPC.cs 50558-50649. Unknown types fail closed.
 * Attack projectile/shadow-hand/enrage/despawn phases stay fail-closed
 * until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/client_frame.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tile_query.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

enum {
    k_style123_type = 668,
    k_target_none = 0,
    k_target_player = 1,
    k_chilled_buff = 32
};

static const int32_t k_attack1_frames[] = {
    12, 13, 14, 13, 14, 13, 14, 13, 14, 15, 16, 17
};

static const int32_t k_attack2_frames[] = {
    12, 15, 16, 17, 17, 17, 17, 13, 18, 18, 18, 18, 12
};

static const int32_t k_attack3_frames[] = {
    19, 20, 21, 22, 21, 22, 21, 22, 23, 24, 23, 24, 23, 24, 20, 19
};

int tr_npc_style123_supported_type(int32_t type)
{
    return type == k_style123_type;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-78. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float npc_bottom_x(const tr_tick_npc_t *npc)
{
    /* Entity.Bottom. Entity.cs 129-131. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_bottom_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)npc->height;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* Vector2.Distance. Entity.Distance. Entity.cs 179. */
    return vec2_len(ax - bx, ay - by);
}

static float f32_clamp(float v, float lo, float hi)
{
    /* MathHelper.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static float f32_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. */
    return a + (b - a) * t;
}

static float remap_01(float v, float from_min, float from_max)
{
    /* Utils.Remap(..., 0, 1) via GetLerpValue clamped. Utils.cs 200-224. */
    float t;

    if (from_min < from_max) {
        if (v < from_min)
            t = 0.0f;
        else if (v > from_max)
            t = 1.0f;
        else
            t = (v - from_min) / (from_max - from_min);
    } else {
        if (v < from_max)
            t = 1.0f;
        else if (v > from_min)
            t = 0.0f;
        else
            t = (v - from_min) / (from_max - from_min);
    }
    return f32_lerp(0.0f, 1.0f, t);
}

static int math_sign_f32(float v)
{
    /* Math.Sign(float). */
    if (v < 0.0f)
        return -1;
    if (v > 0.0f)
        return 1;
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static int zone_snow(const tr_tick_player_t *pl)
{
    /* Player.ZoneSnow is zone1 bit 5. */
    return (pl->zone1.value & (uint8_t)(1u << 5)) != 0;
}

static int find_buff_index(const tr_tick_player_t *pl, int32_t type)
{
    int32_t i;

    /* Player.FindBuffIndex. Player.cs 3690-3700. */
    if (type < 0 || type >= 355)
        return -1;
    if (pl->buff_immune[type])
        return -1;
    for (i = 0; i < 44; i++) {
        if (pl->buff_time[i] >= 1 && pl->buff_type[i] == type)
            return i;
    }
    return -1;
}

static int32_t seq_frame(int32_t sequence, const int32_t *frames, int32_t n)
{
    /* FindFrame_FromSequence. NPC.cs 58688-58694. */
    int32_t num = sequence;

    if (num >= n)
        num = n - 1;
    if (num < 0)
        num = 0;
    return frames[num];
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int has_valid_player_target(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    const tr_tick_player_t *pl;

    /* NPC.HasValidTarget / HasPlayerTarget. NPC.cs 795-814. */
    if (npc->target < 0 || npc->target >= 255)
        return 0;
    pl = player_at(sim, npc->target);
    if (!pl)
        return 0;
    if (!pl->active || pl->dead || pl->ghost)
        return 0;
    return 1;
}

typedef struct {
    int32_t type;
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    float pos_x;
    float pos_y;
    int32_t height;
} aimed_t;

static int get_target_data(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, aimed_t *out)
{
    tr_tick_player_t *pl;

    /* NPC.GetTargetData. NPC.cs 983-991. NPCAimedTarget.cs 6-48. */
    memset(out, 0, sizeof(*out));
    out->type = k_target_none;
    if (npc->target >= 300)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_123 NPC target NPC.cs 988");
    if (!has_valid_player_target(sim, npc))
        return TR_TICK_OK;
    pl = player_at(sim, npc->target);
    if (!pl)
        return TR_TICK_OK;
    out->type = k_target_player;
    out->x = tr_f32_to_i32(pl->position.x);
    out->y = tr_f32_to_i32(pl->position.y);
    out->w = pl->width;
    out->h = pl->height;
    out->pos_x = pl->position.x;
    out->pos_y = pl->position.y;
    out->height = pl->height;
    return TR_TICK_OK;
}

static void aimed_center(const aimed_t *td, float *cx, float *cy)
{
    /* NPCAimedTarget.Center is Position + Size/2f. NPCAimedTarget.cs 17. */
    *cx = td->pos_x + (float)td->w / 2.0f;
    *cy = td->pos_y + (float)td->h / 2.0f;
}

static void closest_in_rect(int32_t rx, int32_t ry, int32_t rw, int32_t rh,
                            float px, float py, float *ox, float *oy)
{
    /* Utils.ClosestPointInRect. Utils.cs 901-916. */
    float x = px;
    float y = py;

    if (x < (float)rx)
        x = (float)rx;
    if (x > (float)(rx + rw))
        x = (float)(rx + rw);
    if (y < (float)ry)
        y = (float)ry;
    if (y > (float)(ry + rh))
        y = (float)(ry + rh);
    *ox = x;
    *oy = y;
}






static int should_run_away(tr_tick_sim_t *sim, tr_tick_npc_t *npc, const aimed_t *td,
                           int is_chasing, int *out)
{
    tr_tick_player_t *pl;
    float home_x;
    float home_y;
    float pcx;
    float pcy;
    int snow;
    int far;

    /* NPC.ShouldRunAway. NPC.cs 32655-32669. */
    *out = 0;
    if (td->type == k_target_player) {
        if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_123 run-away player NPC.cs 32658");
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_123 run-away player NPC.cs 32658");
        snow = zone_snow(pl);
        home_x = (float)(npc->home_tile_x * 16);
        home_y = (float)(npc->home_tile_y * 16);
        pcx = pl->position.x + (float)(pl->width / 2);
        pcy = pl->position.y + (float)(pl->height / 2);
        snow = snow || (vec2_dist(pcx, pcy, home_x, home_y) <= 480.0f);
        far = vec2_dist(npc_center_x(npc), npc_center_y(npc), pcx, pcy) >= 2400.0f;
        *out = (pl->dead || (!is_chasing && !snow)) || far;
        return TR_TICK_OK;
    }
    if (td->type == k_target_none) {
        *out = 1;
        return TR_TICK_OK;
    }
    *out = 0;
    return TR_TICK_OK;
}

static int movement(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int halt_movement,
                    int go_home)
{
    float life_frac;
    float num2;
    float num3;
    float num4;
    float num5;
    float min_v;
    float num6;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    float num7;
    float num8;
    int flag;
    int flag2;
    int32_t num9;
    int32_t num10;
    int32_t num11;
    int32_t num12;
    tr_vec2_t vector;
    tr_vec2_t probe;
    int num13;
    int flag3;
    int accept_top;
    int flag4;
    int flag5;
    int flag6;
    float num14;
    tr_collision_ctx_t ctx;
    aimed_t td;
    int rc;
    float tcx;
    float tcy;

    /* AI_123_Deerclops_Movement. NPC.cs 32868-32937. */
    life_frac = (float)npc->life / (float)npc->life_max;
    num2 = 1.0f - life_frac;
    num3 = 3.5f + 1.0f * num2;
    num4 = 4.0f;
    num5 = -0.4f;
    min_v = -8.0f;
    num6 = 0.4f;
    rc = get_target_data(sim, npc, &td);
    if (rc != TR_TICK_OK)
        return rc;
    rx = td.x;
    ry = td.y;
    rw = td.w;
    rh = td.h;
    if (go_home) {
        rx = npc->home_tile_x * 16;
        ry = npc->home_tile_y * 16;
        rw = 16;
        rh = 16;
        tcx = (float)(rx + rw / 2);
        tcy = (float)(ry + rh / 2);
        if (vec2_dist(npc_center_x(npc), npc_center_y(npc), tcx, tcy) < 240.0f)
            rx = tr_f32_to_i32(npc_center_x(npc) + (float)(160 * npc->direction));
    }
    num7 = (float)(rx + rw / 2) - npc_center_x(npc);
    num8 = fabsf(num7);
    if (go_home && num7 != 0.0f) {
        npc->direction = math_sign_f32(num7);
        npc->sprite_direction = npc->direction;
    }
    flag = num8 < 80.0f;
    flag2 = flag || halt_movement;
    if (npc->ai[0] == -1.0f) {
        num7 = 5.0f;
        num3 = 5.35f;
        flag2 = 0;
    }
    if (flag2) {
        npc->velocity.x *= 0.9f;
        if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
            npc->velocity.x = 0.0f;
    } else {
        num9 = math_sign_f32(num7);
        npc->velocity.x = f32_lerp(npc->velocity.x, (float)num9 * num3, 1.0f / num4);
    }
    num10 = 40;
    num11 = 20;
    num12 = 0;
    vector.x = npc_center_x(npc) - (float)(num10 / 2);
    vector.y = npc->position.y + (float)npc->height - (float)num11 + (float)num12;
    num13 = vector.x < (float)rx
        && vector.x + (float)npc->width > (float)(rx + rw);
    flag3 = vector.y + (float)num11 < (float)(ry + rh - 16);
    accept_top = npc_bottom_y(npc) >= (float)ry;
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    flag4 = tr_collision_solid_collision_top(&ctx, vector, num10, num11, accept_top);
    flag5 = tr_collision_solid_collision_top(&ctx, vector, num10, num11 - 4, accept_top);
    probe.x = vector.x + (float)(num10 * npc->direction);
    probe.y = vector.y;
    flag6 = !tr_collision_solid_collision_top(&ctx, probe, 16, 80, accept_top);
    num14 = 8.0f;
    if (flag4 || flag5)
        npc->local_ai[0] = 0.0f;
    if ((num13 || flag) && flag3) {
        npc->velocity.y = f32_clamp(npc->velocity.y + num6 * 2.0f, 0.001f, 16.0f);
    } else if (flag4 && !flag5) {
        npc->velocity.y = 0.0f;
    } else if (flag4) {
        npc->velocity.y = f32_clamp(npc->velocity.y + num5, min_v, 0.0f);
    } else if (npc->velocity.y == 0.0f && flag6) {
        npc->velocity.y = 0.0f - num14;
        npc->local_ai[0] = 1.0f;
    } else {
        npc->velocity.y = f32_clamp(npc->velocity.y + num6, 0.0f - num14, 16.0f);
    }
    return TR_TICK_OK;
}

static int case0_chase(tr_tick_sim_t *sim, tr_tick_npc_t *npc, aimed_t *td)
{
    int rc;
    int run;
    float vx;
    float vy;
    float hx;
    float hy;
    float dx;
    float dy;
    float num15;
    int flag4;
    int flag5;
    int flag6;
    int flag7;
    int flag8;
    int flag9;
    tr_tick_player_t *pl;

    /* NPC.cs 32426-32494. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    rc = get_target_data(sim, npc, td);
    if (rc != TR_TICK_OK)
        return rc;
    rc = should_run_away(sim, npc, td, 1, &run);
    if (rc != TR_TICK_OK)
        return rc;
    if (run) {
        npc->ai[0] = 6.0f;
        npc->ai[1] = 0.0f;
        npc->local_ai[1] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    npc->ai[1] += 1.0f;
    vx = npc_bottom_x(npc);
    vy = npc_bottom_y(npc) - 32.0f;
    closest_in_rect(td->x, td->y, td->w, td->h, vx, vy, &hx, &hy);
    dx = hx - vx;
    dy = hy - vy;
    (void)vec2_len(hx - npc_center_x(npc), hy - npc_center_y(npc));
    num15 = 0.6f;
    flag4 = fabsf(dx) >= fabsf(dy) * num15 || vec2_len(dx, dy) < 48.0f;
    flag5 = dy <= (float)(100 + td->height) && dy >= -200.0f;
    if (fabsf(dx) < 120.0f && flag5 && npc->velocity.y == 0.0f
        && npc->local_ai[1] >= 2.0f) {
        npc->velocity.x = 0.0f;
        npc->ai[0] = 4.0f;
        npc->ai[1] = 0.0f;
        npc->local_ai[1] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    if (fabsf(dx) < 120.0f && flag5 && npc->velocity.y == 0.0f && flag4) {
        npc->velocity.x = 0.0f;
        npc->ai[0] = 1.0f;
        npc->ai[1] = 0.0f;
        npc->local_ai[1] += 1.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    flag6 = npc->ai[1] >= 240.0f;
    if (npc->velocity.y == 0.0f && npc->velocity.x != 0.0f && flag6) {
        npc->velocity.x = 0.0f;
        npc->ai[0] = 2.0f;
        npc->ai[1] = 0.0f;
        npc->local_ai[1] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    flag7 = npc->ai[1] >= 90.0f;
    if (npc->velocity.y == 0.0f && npc->velocity.x == 0.0f && flag7) {
        npc->velocity.x = 0.0f;
        npc->ai[0] = 5.0f;
        npc->ai[1] = 0.0f;
        npc->local_ai[1] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    flag8 = npc->ai[1] >= 120.0f;
    flag9 = 0;
    if (td->type == k_target_player) {
        pl = player_at(sim, npc->target);
        if (pl && npc->target >= 0 && npc->target < 255) {
            flag9 = !pl->buff_immune[k_chilled_buff]
                && find_buff_index(pl, k_chilled_buff) == -1;
        }
    }
    if (npc->velocity.y == 0.0f && flag8 && flag9 && fabsf(dx) > 100.0f) {
        npc->velocity.x = 0.0f;
        npc->ai[0] = 3.0f;
        npc->ai[1] = 0.0f;
        npc->local_ai[1] = 0.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int dc_tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    return w && w->tile_type && w->state && x >= 0 && y >= 0
        && x < w->width && y < w->height;
}

static int active_walkable(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.ActiveAndWalkableTile. WorldGen.cs 51984-51999. OOB is false. */
    const tr_world_t *w = &sim->ck->world;
    uint32_t b;
    uint16_t t;
    if (!dc_tile_in(w, x, y))
        return 0;
    b = w->state[tr_tile_id(w, x, y)].bits;
    t = w->tile_type[tr_tile_id(w, x, y)];
    return (b & TR_STATE_ACTIVE) && t < 699 && sim->world.tile_solid[t]
        && !(b & TR_STATE_ACTUATED);
}

static int solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile. WorldGen.cs 51917-51933. OOB is false. */
    const tr_world_t *w = &sim->ck->world;
    uint32_t b;
    uint16_t t;
    if (!dc_tile_in(w, x, y))
        return 0;
    b = w->state[tr_tile_id(w, x, y)].bits;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if (!(b & TR_STATE_ACTIVE) || t >= 699 || !sim->world.tile_solid[t]
        || sim->world.tile_solid_top[t])
        return 0;
    if ((b & TR_STATE_HALF_BLOCK) || (b & TR_STATE_SLOPE_MASK) || (b & TR_STATE_ACTUATED))
        return 0;
    return 1;
}

static int camera_punch_down(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float dir_y)
{
    /* PunchCameraModifier(Center, (0, dir_y), 20, 6, 30, 1000, "Deerclops"). */
    return tr_client_camera_punch(sim, npc->position.x + (float)(npc->width / 2),
                                  npc->position.y + (float)(npc->height / 2),
                                  0.0f, dir_y, 20.0f, 6.0f, 30, 1000.0f,
                                  TR_CAM_UID_DEERCLOPS);
}

static int spike_best_y(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t src_y, int32_t x,
                        int32_t *out)
{
    /* AI_123_Deerclops_TryMakingSpike_FindBestY. NPC.cs 32820-32864. */
    int32_t num = src_y;
    aimed_t td;
    int rc;
    int32_t j;

    rc = get_target_data(sim, npc, &td);
    if (rc != TR_TICK_OK)
        return rc;
    if (td.type != k_target_none) {
        float vx = (float)(td.x + td.w / 2);
        float vy = (float)(td.y + td.h);
        int32_t num2 = tr_f32_to_i32(vy / 16.0f);
        int32_t num3 = (num2 - num > 0) ? 1 : (num2 - num < 0) ? -1 : 0;
        int32_t num4 = num2 + num3 * 15;
        int has = 0;
        int32_t num5 = 0;
        float num6 = INFINITY;
        int32_t i;
        for (i = num; i != num4; i += num3) {
            if (active_walkable(sim, x, i)) {
                float num7 = vec2_dist((float)(x * 16 + 8), (float)(i * 16 + 8), vx, vy);
                if (!has || !(num7 >= num6)) {
                    has = 1;
                    num5 = i;
                    num6 = num7;
                }
            }
        }
        if (has)
            num = num5;
    }
    for (j = 0; j < 20; j++) {
        if (num < 10)
            break;
        if (!solid_tile(sim, x, num))
            break;
        num--;
    }
    for (j = 0; j < 20; j++) {
        if (num > sim->world.max_tiles_y - 10)
            break;
        if (active_walkable(sim, x, num))
            break;
        num++;
    }
    *out = num;
    return TR_TICK_OK;
}

static int try_make_spike(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t src_x,
                          int32_t src_y, int32_t dir, int32_t how_many,
                          int32_t which_one, int32_t x_offset)
{
    /* AI_123_Deerclops_TryMakingSpike. NPC.cs 32806-32818. Ice spike 961. */
    int32_t num2 = src_x + x_offset * dir;
    int32_t num3;
    int rc;
    rc = spike_best_y(sim, npc, src_y, num2, &num3);
    if (rc != TR_TICK_OK)
        return rc;
    if (active_walkable(sim, num2, num3)) {
        float px = (float)(num2 * 16 + 8);
        float py = (float)(num3 * 16 - 8);
        float ang = (float)(which_one * dir) * 0.7f
            * ((float)3.14159265358979323846 / 4.0f / (float)how_many);
        /* Utils.RotatedBy((0,-1), ang). */
        float c = (float)cos((double)ang);
        float sn = (float)sin((double)ang);
        float vx = 0.0f + (0.0f * c - (-1.0f) * sn);
        float vy = 0.0f + (0.0f * sn + (-1.0f) * c);
        float ai1 = 0.1f + (float)tr_rng_next_double(&sim->main_rand, 32816u) * 0.1f
            + (float)x_offset * 1.1f / (float)how_many;
        int32_t slot = -1;
        rc = tr_projectile_new(sim, px, py, vx, vy, 961, 13, 0.0f, sim->world.my_player,
                               0.0f, ai1, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_projectile_from_npc(sim, npc, slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int spikes_forward(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num3;
    int32_t sx;
    int32_t sy;
    int32_t num6;
    int32_t num8;
    int32_t num9;
    int32_t i;
    int rc;

    /* AI_123_Deerclops_MakeSpikesForward. NPC.cs 32712-32741. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    num3 = 9 * 4;
    if (npc->ai[1] < (float)num3)
        return TR_TICK_OK;
    sx = tr_f32_to_i32(npc_bottom_x(npc)) >> 4;
    sy = tr_f32_to_i32(npc_bottom_y(npc)) >> 4;
    sx += npc->direction * 3;
    num6 = tr_f32_to_i32(npc->ai[1]) - num3;
    if (num6 == 0) { /* NPC.cs 32726-32729. */
        rc = camera_punch_down(sim, npc, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    num8 = num6 / 4 * 4;
    num9 = num8 + 4;
    if (num6 % 4 != 0)
        num9 = num8;
    for (i = num8; i < num9 && i < 20; i++) {
        rc = try_make_spike(sim, npc, sx, sy, npc->direction, 20, i, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int spikes_both_sides(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t sx;
    int32_t sy;
    int32_t num4;
    int32_t num6;
    int32_t num7;
    int32_t i;
    int rc;

    /* AI_123_Deerclops_MakeSpikesBothSides. NPC.cs 32743-32771. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (npc->ai[1] < 56.0f)
        return TR_TICK_OK;
    sx = tr_f32_to_i32(npc_bottom_x(npc)) >> 4;
    sy = tr_f32_to_i32(npc_bottom_y(npc)) >> 4;
    num4 = tr_f32_to_i32(npc->ai[1]) - 56;
    if (num4 == 0) { /* NPC.cs 32754-32757. */
        rc = camera_punch_down(sim, npc, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    num6 = num4 / 2 * 2;
    num7 = num6 + 2;
    if (num4 % 2 != 0)
        num7 = num6;
    for (i = num6; i >= 0 && i < num7 && i < 15; i++) {
        rc = try_make_spike(sim, npc, sx, sy, npc->direction, 15, -i, i);
        if (rc == TR_TICK_OK)
            rc = try_make_spike(sim, npc, sx, sy, -npc->direction, 15, -i, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int camera_punch_roll(tr_tick_sim_t *sim, tr_tick_npc_t *npc, uint32_t site)
{
    /* PunchCameraModifier(Center, (NextFloat() * 2pi).ToRotationVector2(),
     * 20, 6, 20, 1000, "Deerclops"). The rand is drawn on server and client;
     * the camera stack only moves the client screen. */
    if ((int32_t)npc->ai[1] % 4 == 0 && npc->ai[1] >= 28.0f) {
        float f = (float)tr_rng_next_double(&sim->main_rand, site) * (3.14159274f * 2.0f);
        return tr_client_camera_punch(sim, npc->position.x + (float)(npc->width / 2),
                                      npc->position.y + (float)(npc->height / 2),
                                      (float)cos((double)f), (float)sin((double)f),
                                      20.0f, 6.0f, 20, 1000.0f, TR_CAM_UID_DEERCLOPS);
    }
    return TR_TICK_OK;
}


/* SpawnPassiveShadowHands. NPC.cs 32672-32690. */
static void insanity_shadow_hostile(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                    float *px, float *py, float *vx, float *vy,
                                    float *ai0, float *ai1);

static int spawn_passive_shadow_hands(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                      float life_percent,
                                      int32_t shadow_hand_damage)
{
    int32_t num = (int32_t)f32_lerp(80.0f, 40.0f, remap_01(life_percent, 1.0f, 0.0f));
    int32_t num2;
    int32_t num3;
    int32_t i;

    npc->local_ai[2] += 1.0f;
    num2 = (int32_t)npc->local_ai[2];
    if (num2 % num != 0)
        return TR_TICK_OK;
    num3 = num2 / num;
    if (num2 / num >= 3)
        npc->local_ai[2] = 0.0f;
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        float px;
        float py;
        float vx;
        float vy;
        float a0;
        float a1;
        int32_t slot = -1;
        int rc;

        /* Boss_CanShootExtraAt(i, num3 % 3, 3, 1200f, alwaysSkipMainTarget:
         * false). NPC.cs 34947-34963: with the skip flag false even the main
         * target runs the rotation, interaction and distance checks. */
        if (i % 3 != num3 % 3)
            continue;
        if (!sim->players[i].active || sim->players[i].dead
            || !npc->player_interaction[i])
            continue;
        if (vec2_dist(npc_center_x(npc), npc_center_y(npc),
                      sim->players[i].position.x
                      + (float)(sim->players[i].width / 2),
                      sim->players[i].position.y
                      + (float)(sim->players[i].height / 2)) > 1200.0f)
            continue;
        insanity_shadow_hostile(sim, &sim->players[i], &px, &py, &vx, &vy, &a0, &a1);
        rc = tr_projectile_new(sim, px, py, vx, vy, 965, shadow_hand_damage, 0.0f,
                               sim->world.my_player, a0, a1, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_projectile_from_npc(sim, npc, slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static void rot_vec(float x, float y, float rad, float *ox, float *oy) {
    /* Utils.RotatedBy around (0,0). Utils.cs 966-974. */
    float c = (float)cos((double)rad);
    float sn = (float)sin((double)rad);
    *ox = 0.0f + (x * c - y * sn);
    *oy = 0.0f + (x * sn + y * c);
}

static void insanity_shadow_hostile(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                    float *px, float *py, float *vx, float *vy,
                                    float *ai0, float *ai1)
{
    /* Projectile.RandomizeInsanityShadowFor(isHostile: true).
     * Projectile.cs 29856-29905 (critters lane). */
    const float k_pi = 3.14159274f; /* (float)Math.PI */
    int32_t num = tr_rng_next_max(&sim->main_rand, 2, 29858u) * 2 - 1;
    int32_t num2 = tr_rng_next_max(&sim->main_rand, 4, 29858u);
    float num3 = 200.0f;
    float num4 = 30.0f;
    float num5 = 30.0f;
    float num6 = ((float)tr_rng_next_double(&sim->main_rand, 29859u) * 2.0f - 1.0f)
        * k_pi * 0.125f;
    float cx = pl->position.x + (float)(pl->width / 2);
    float cy = pl->position.y + (float)(pl->height / 2);
    float rx, ry;

    if (pl->velocity.x * (float)num > 0.0f)
        num *= -1;
    if (num2 == 0)
        num4 += 10.0f;
    rot_vec((float)num * (0.0f - num3), 0.0f, num6, &rx, &ry);
    *px = cx + pl->velocity.x * num5 + rx;
    *py = cy + pl->velocity.y * num5 + ry;
    rot_vec((float)num * num3 / num4, 0.0f, num6, vx, vy);
    *ai0 = 0.0f;
    *ai1 = 0.0f;
    if (num2 == 1 || num2 == 2) {
        float a = k_pi * 2.0f * (float)tr_rng_next_double(&sim->main_rand,
                                                          num2 == 1 ? 29871u : 29871u);
        float ux = (float)cos((double)a);
        float uy = (float)sin((double)a);
        *px = cx - ux * num3;
        *py = cy - uy * num3;
        *ai0 = num2 == 1 ? 180.0f : 300.0f;
        *ai1 = num2 == 1 ? a - k_pi / 2.0f : a;
        *vx = ux * 4.0f;
        *vy = uy * 4.0f;
    }
    if (num2 == 3) {
        float f = k_pi * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 29871u);
        float num9 = 60.0f;
        float num10 = k_pi / 2.0f / num9
            * ((float)tr_rng_next_double(&sim->main_rand, 29891u) * 2.0f - 1.0f);
        float wx = (float)cos((double)f) * 8.0f;
        float wy = (float)sin((double)f) * 8.0f;
        int i;
        *px = cx + pl->velocity.x * num9;
        *py = cy + pl->velocity.y * num9;
        for (i = 0; (float)i < num9; i++) {
            float nx, ny;
            *px -= wx;
            *py -= wy;
            rot_vec(wx, wy, 0.0f - num10, &nx, &ny);
            wx = nx;
            wy = ny;
        }
        *vx = wx;
        *vy = wy;
        *ai0 = 390.0f;
        *ai1 = num10;
    }
}

static int scream_case(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t which, int *halt,
                       int *skip)
{
    /* Roar states 3 (ice scream), 5 (shadow hands), 7 (teleport home),
     * 8 (despawn). NPC.cs 32560-32651. Sound at ai[1]==30 is presentation. */
    int rc;
    npc->ai[1] += 1.0f;
    *halt = 1;
    rc = camera_punch_roll(sim, npc, which == 3 ? 32566u : which == 7 ? 32588u
                                     : which == 8 ? 32608u : 32632u);
    if (rc != TR_TICK_OK)
        return rc;
    if (which == 3) {
        if ((int32_t)npc->ai[1] % 4 == 0 && npc->ai[1] >= 28.0f && sim->world.net_mode != 2) {
            /* NPC.cs 32568-32575. Insanity (buff 32) on the local player. */
            tr_tick_player_t *pl = player_at(sim, sim->world.my_player);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_123 myPlayer NPC.cs 32569");
            if (!pl->dead && pl->active && find_buff_index(pl, 32) == -1
                && vec2_len(pl->position.x + (float)pl->width * 0.5f - npc_center_x(npc),
                            pl->position.y + (float)pl->height * 0.5f - npc_center_y(npc)) < 800.0f
                && !pl->creative_god_mode) {
                rc = tr_player_add_buff(sim, pl, 32, 720, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (npc->ai[1] == 30.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (which == 7) {
        if (npc->ai[1] == 40.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            if (sim->world.net_mode != 1) {
                /* NPC.cs 32594. Bottom = home tile. */
                npc->net_update = 1;
                npc->position.x = (float)(npc->home_tile_x * 16) - (float)(npc->width / 2);
                npc->position.y = (float)(npc->home_tile_y * 16) - (float)npc->height;
            }
        }
    } else if (which == 8) {
        if (npc->ai[1] >= 40.0f) {
            /* NPC.cs 32611-32618. */
            npc->life = -1;
            rc = tr_npc_combat_hit_effect(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
            npc->active = 0;
            *skip = 1; /* NPC.cs 32618 returns before Movement */
            return TR_TICK_OK;
        }
        return TR_TICK_OK;
    } else {
        if (npc->ai[1] == 30.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            if (sim->world.net_mode != 1) {
                /* NPC.cs 32636-32640. Six hostile shadow hands (965), damage 15. */
                tr_tick_player_t *tp = player_at(sim, npc->target);
                int k;
                if (!tp)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "AI_123 shadow-hand target NPC.cs 32637");
                for (k = 0; k < 6; k++) {
                    float px, py, vx, vy, a0, a1;
                    int32_t slot = -1;
                    insanity_shadow_hostile(sim, tp, &px, &py, &vx, &vy, &a0, &a1);
                    rc = tr_projectile_new(sim, px, py, vx, vy, 965, 15, 0.0f,
                                           sim->world.my_player, a0, a1, 0.0f, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = tr_npc_projectile_from_npc(sim, npc, slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    if (npc->ai[1] >= 60.0f && which != 8) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 0.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int go_home_case(tr_tick_sim_t *sim, tr_tick_npc_t *npc, aimed_t *td, int *halt,
                        int *go_home)
{
    /* Run home / enrage. NPC.cs 32373-32426. */
    int rc;
    int run;
    float hx;
    float hy;
    int flag2;
    int near;
    float num5;
    int flag3;

    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    rc = get_target_data(sim, npc, td);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.net_mode != 1) {
        rc = should_run_away(sim, npc, td, 0, &run);
        if (rc != TR_TICK_OK)
            return rc;
        if (!run) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->local_ai[1] = 0.0f;
            npc->net_update = 1;
            return TR_TICK_OK;
        }
        if (npc->time_left <= 0) {
            npc->ai[0] = 8.0f;
            npc->ai[1] = 0.0f;
            npc->local_ai[1] = 0.0f;
            npc->net_update = 1;
            return TR_TICK_OK;
        }
    }
    if (npc->direction != npc->old_direction)
        npc->net_update = 1;
    *go_home = 1;
    npc->ai[1] += 1.0f;
    hx = (float)(npc->home_tile_x * 16);
    hy = (float)(npc->home_tile_y * 16);
    flag2 = npc->position.y > hy + 1600.0f;
    near = vec2_dist(npc_center_x(npc), npc_center_y(npc), hx, hy) < 1020.0f;
    num5 = fmodf(npc->ai[1], 600.0f);
    if (near && num5 < 420.0f)
        *halt = 1;
    flag3 = 0;
    if (flag2 && npc->ai[1] >= 300.0f)
        flag3 = 1;
    if (!near && npc->ai[1] >= 1500.0f)
        flag3 = 1;
    if (flag3) {
        npc->ai[0] = 7.0f;
        npc->ai[1] = 0.0f;
        npc->local_ai[1] = 0.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int shoot_rubble_up(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t sx, int32_t sy,
                           int32_t which_one)
{
    /* AI_123_Deerclops_ShootRubbleUp(howMany 20, distanced 1, upBias 200).
     * NPC.cs 32689-32709. The aimed vector is overwritten by RotatedBy. */
    int32_t num2 = which_one * 1;
    int32_t i;
    for (i = 0; i < 35; i++) {
        int32_t num3 = sx + num2 * npc->direction;
        int32_t num4 = sy + i;
        if (solid_tile(sim, num3, num4)) {
            float ang = (float)(which_one * npc->direction) * 0.7f
                * ((float)3.14159265358979323846 / 4.0f / 20.0f);
            float c = (float)cos((double)ang);
            float sn = (float)sin((double)ang);
            float vx = 0.0f + (0.0f * c - (-1.0f) * sn);
            float vy = 0.0f + (0.0f * sn + (-1.0f) * c);
            int32_t num5;
            float spd;
            int32_t slot = -1;
            int rc;
            (void)tr_rng_next_max(&sim->main_rand, sim->world.proj_frames[962] * 4, 32702u);
            num5 = 6 + tr_rng_next_max(&sim->main_rand, 6, 32703u);
            spd = 8.0f + (float)tr_rng_next_double(&sim->main_rand, 32704u) * 8.0f;
            rc = tr_projectile_new(sim, (float)(num3 * 16 + 8), (float)(num4 * 16 - 8),
                                   vx * spd, vy * spd, 962, 18, 0.0f, sim->world.my_player,
                                   0.0f, (float)num5, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            return tr_npc_projectile_from_npc(sim, npc, slot);
        }
    }
    return TR_TICK_OK;
}

static int rubble_case(tr_tick_sim_t *sim, tr_tick_npc_t *npc, aimed_t *td, int *halt)
{
    /* Rubble attack. NPC.cs 32517-32557. Sounds are presentation. */
    const int32_t num9 = 8 * 4;
    (void)td;
    npc->ai[1] += 1.0f;
    *halt = 1;
    if (sim->world.net_mode != 1 && npc->ai[1] >= (float)num9) {
        int32_t sx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) >> 4;
        int32_t sy = tr_f32_to_i32(npc->position.y) >> 4;
        int32_t num11 = tr_f32_to_i32(npc->ai[1]) - num9;
        int32_t j;
        int rc;
        sx += npc->direction * 3;
        sy -= 10;
        if (num11 == 0) {
            rc = camera_punch_down(sim, npc, -1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (j = num11; j < num11 + 1 && j < 20; j++) {
            rc = shoot_rubble_up(sim, npc, sx, sy, j);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (npc->ai[1] >= 60.0f) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 0.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_123(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int halt_movement;
    int go_home;
    int flag;
    float life_percent;
    float num2;
    float num3;
    int rc;
    aimed_t td;
    int32_t ai0;
    int32_t bx;
    int32_t by;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_123 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_123 has no checkpoint");
    if (!tr_npc_style123_supported_type(npc->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=123 NPC.cs 32326",
                                (int)npc->type);
    }

    /* NPC.cs 32328-32336. */
    sim->world.npc_deerclops_boss = npc->who_am_i;
    rc = get_target_data(sim, npc, &td);
    if (rc != TR_TICK_OK)
        return rc;
    halt_movement = 0;
    go_home = 0;
    aimed_center(&td, &num2, &num3);
    flag = vec2_dist(npc_center_x(npc), npc_center_y(npc), num2, num3) >= 450.0f;
    npc->local_ai[3] = f32_clamp(npc->local_ai[3] + (float)(flag ? 1 : -1), 0.0f, 30.0f);
    npc->dont_take_damage = (npc->local_ai[3] >= 30.0f) ? 1u : 0u;
    life_percent = (float)npc->life / (float)npc->life_max;
    num2 = remap_01(npc->local_ai[3], 0.0f, 30.0f);
    if (num2 > 0.0f) {
        num3 = (float)tr_rng_next_double(&sim->main_rand, 32341u) * num2 * 3.0f;
        while (num3 > 0.0f) {
            num3 -= 1.0f;
            /* NPC.cs 32344. NewDustDirect(..., 109, 0, -3, 0, default, 1.4f). */
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                 npc->height, 109, 0.0f, -3.0f, 0, 0, 0, 0, 0, 1.4f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* NPC.cs 32348-32368. */
    if (npc->home_tile_x == -1 && npc->home_tile_y == -1) {
        bx = tr_f32_to_i32(npc_bottom_x(npc)) >> 4;
        by = tr_f32_to_i32(npc_bottom_y(npc)) >> 4;
        npc->home_tile_x = bx;
        npc->home_tile_y = by;
        npc->ai[2] = (float)npc->home_tile_x;
        npc->ai[3] = (float)npc->home_tile_y;
        npc->net_update = 1;
        npc->time_left = 86400;
    }
    npc->time_left -= sim->world.world_event_updates;
    if (npc->time_left < 0)
        npc->time_left = 0;
    npc->home_tile_x = tr_f32_to_i32(npc->ai[2]);
    npc->home_tile_y = tr_f32_to_i32(npc->ai[3]);
    if (!expert_mode(sim))
        npc->local_ai[2] = 0.0f;
    if (expert_mode(sim) && sim->world.net_mode != 1) {
        /* NPC.cs 32368. shadowHandDamage is 10 (NPC.cs 32338). */
        rc = spawn_passive_shadow_hands(sim, npc, life_percent, 10);
        if (rc != TR_TICK_OK)
            return rc;
    }

    ai0 = tr_f32_to_i32(npc->ai[0]);
    switch (ai0) {
    case -1:
        npc->local_ai[3] = -10.0f;
        break;
    case 0:
        rc = case0_chase(sim, npc, &td);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 1:
        /* NPC.cs 32496-32505. */
        npc->ai[1] += 1.0f;
        halt_movement = 1;
        rc = spikes_forward(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->ai[1] >= 80.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        break;
    case 2:
        rc = rubble_case(sim, npc, &td, &halt_movement);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 3:
    case 5:
    case 7:
    case 8:
        {
            int skip = 0;
            rc = scream_case(sim, npc, ai0, &halt_movement, &skip);
            if (rc != TR_TICK_OK)
                return rc;
            if (skip)
                return TR_TICK_OK;
        }
        break;
    case 6:
        rc = go_home_case(sim, npc, &td, &halt_movement, &go_home);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 4:
        /* NPC.cs 32506-32515. */
        npc->ai[1] += 1.0f;
        halt_movement = 1;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spikes_both_sides(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->ai[1] >= 90.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        break;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_123 ai[0]=%d NPC.cs 32370",
                                (int)ai0);
    }

    return movement(sim, npc, halt_movement, go_home);
}

int tr_npc_find_frame_style123(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t y2;
    int32_t num144;
    int32_t sequence;
    int32_t num153;
    int32_t num154;

    /* FindFrame. NPC.cs 50535-50547; 668 indexes frame.Y without the
     * height. VanillaFindFrame type 668. NPC.cs 50558-50649. */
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
    if (!tr_npc_style123_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-123 type NPC.cs 50558");
    }
    y2 = npc->frame.y;
    num144 = y2;
    (void)num144;
    npc->frame.w = 180;
    if (npc->ai[0] == 1.0f) {
        npc->sprite_direction = npc->direction;
        if (y2 < 12 || y2 > 17) {
            y2 = 12;
            npc->frame_counter = 0.0;
        }
        npc->frame_counter += 1.0;
        sequence = tr_f64_to_i32(npc->frame_counter) / 4;
        y2 = seq_frame(sequence, k_attack1_frames,
                       (int32_t)(sizeof(k_attack1_frames) / sizeof(k_attack1_frames[0])));
    } else if (npc->ai[0] == 2.0f) {
        npc->sprite_direction = npc->direction;
        if (y2 < 12 || y2 > 18) {
            y2 = 12;
            npc->frame_counter = 0.0;
        }
        npc->frame_counter += 1.0;
        sequence = tr_f64_to_i32(npc->frame_counter) / 4;
        y2 = seq_frame(sequence, k_attack2_frames,
                       (int32_t)(sizeof(k_attack2_frames) / sizeof(k_attack2_frames[0])));
        npc->sprite_direction = npc->direction;
    } else if (npc->ai[0] == 3.0f || npc->ai[0] == 5.0f || npc->ai[0] == 7.0f
               || npc->ai[0] == 8.0f) {
        npc->sprite_direction = npc->direction;
        if (y2 < 19 || y2 > 24) {
            y2 = 19;
            npc->frame_counter = 0.0;
        }
        npc->frame_counter += 1.0;
        sequence = tr_f64_to_i32(npc->frame_counter) / 4;
        y2 = seq_frame(sequence, k_attack3_frames,
                       (int32_t)(sizeof(k_attack3_frames) / sizeof(k_attack3_frames[0])));
        if (y2 == 21)
            npc->sprite_direction = npc->direction;
    } else if (npc->ai[0] == 4.0f) {
        npc->sprite_direction = npc->direction;
        if (y2 < 12 || y2 > 17) {
            y2 = 12;
            npc->frame_counter = 0.0;
        }
        npc->frame_counter += 1.0;
        sequence = tr_f64_to_i32(npc->frame_counter) / 4;
        y2 = seq_frame(sequence, k_attack1_frames,
                       (int32_t)(sizeof(k_attack1_frames) / sizeof(k_attack1_frames[0])));
    } else {
        if (npc->velocity.y == 0.0f)
            npc->sprite_direction = npc->direction;
        if (npc->velocity.y > 0.0f || npc->local_ai[0] == 1.0f) {
            npc->frame_counter = 0.0;
            y2 = 1;
        } else if (npc->velocity.x == 0.0f) {
            npc->frame_counter = 0.0;
            y2 = 0;
        } else {
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            num153 = 10;
            num154 = 15;
            if (npc->frame_counter >= (double)(num153 * num154) || npc->frame_counter < 0.0)
                npc->frame_counter = 0.0;
            y2 = 2 + tr_f64_to_i32(npc->frame_counter / (double)num154);
        }
    }
    npc->frame.y = y2;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
