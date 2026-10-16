/* Exact port of NPC.AI_110_Betsy.
 * Oracle: NPC.cs 31997-31999 / 46511-46908. Census ai_styles.json style=110.
 * Type 551 Betsy. Fixtures cover the first tick after spawn, approach
 * hover, the player on the other side, and the tick that enters the first
 * attack (ai[0] 2). Flame breath, fireballs, circle, scream, enrage,
 * crystal targeting, and unreached spawns stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/world/tile_dust.h"
#include "terraria/world.h"
#include "terraria/tile_query.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static const int32_t k_style110_types[] = {
    551
};

int tr_npc_style110_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style110_types) / sizeof(k_style110_types[0]); i++) {
        if (k_style110_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_110 NPC.cs %d", (int)line);
}

static const float k_pi = (float)3.14159265358979323846;

static float slot_id_invalid_float(void)
{
    union {
        uint32_t u;
        float f;
    } conv;
    /* SlotId.Invalid = new SlotId(65535u). SlotId.cs 5, 60.
     * SoundEngine.PlayTrackedSound / GetActiveSound return Invalid / null
     * under Main.dedServ. SoundEngine.cs 93-104. */
    conv.u = 65535u;
    return conv.f;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-78. width/2 is integer. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * inv;
    *out_y = y * inv;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static float mathhelper_wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    float two_pi = k_pi * 2.0f;
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, two_pi);
    if (angle <= -k_pi)
        return angle + two_pi;
    if (angle > k_pi)
        return angle - two_pi;
    return angle;
}

static float mathhelper_clamp(float value, float minv, float maxv)
{
    /* MathHelper.Clamp. FNA MathHelper.cs 150-159. */
    if (value > maxv)
        value = maxv;
    if (value < minv)
        value = minv;
    return value;
}

static float angle_towards(float cur, float target, float max_change)
{
    /* Utils.AngleTowards. Utils.cs 1162-1175. */
    cur = mathhelper_wrap_angle(cur);
    target = mathhelper_wrap_angle(target);
    if (cur < target) {
        if (target - cur > k_pi)
            cur += k_pi * 2.0f;
    } else if (cur - target > k_pi) {
        cur -= k_pi * 2.0f;
    }
    cur += mathhelper_clamp(target - cur, -max_change, max_change);
    return mathhelper_wrap_angle(cur);
}

static void simple_fly_movement(tr_tick_npc_t *npc, float dx, float dy,
                                float move_speed)
{
    /* NPC.SimpleFlyMovement. NPC.cs 58701-58724. X then Y, oracle order. */
    if (npc->velocity.x < dx) {
        npc->velocity.x += move_speed;
        if (npc->velocity.x < 0.0f && dx > 0.0f)
            npc->velocity.x += move_speed;
    } else if (npc->velocity.x > dx) {
        npc->velocity.x -= move_speed;
        if (npc->velocity.x > 0.0f && dx < 0.0f)
            npc->velocity.x -= move_speed;
    }
    if (npc->velocity.y < dy) {
        npc->velocity.y += move_speed;
        if (npc->velocity.y < 0.0f && dy > 0.0f)
            npc->velocity.y += move_speed;
    } else if (npc->velocity.y > dy) {
        npc->velocity.y -= move_speed;
        if (npc->velocity.y > 0.0f && dy < 0.0f)
            npc->velocity.y -= move_speed;
    }
}

static int has_valid_player_target(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.HasValidTarget player branch. NPC.cs 795-804. */
    int32_t t = npc->target;
    const tr_tick_player_t *pl;

    if (t < 0 || t >= 255 || t >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    pl = &sim->players[t];
    if (!pl->active || pl->dead || pl->ghost)
        return 0;
    return 1;
}

static int get_target_center(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                             float *out_x, float *out_y)
{
    /* GetTargetData. NPC.cs 983-991 / NPCAimedTarget.cs 15-17. */
    const tr_tick_player_t *pl;

    *out_x = 0.0f;
    *out_y = 0.0f;
    if (npc->target >= 300) {
        /* HasValidTarget NPC branch (NPC.cs 795-801) and NPCAimedTarget(NPC):
         * Center = position + Size / 2f. */
        int32_t ti = npc->target - 300;
        const tr_tick_npc_t *o;

        if (ti < 0 || ti >= 200 || ti >= sim->npc_count)
            return fail_line(sim, 46514);
        o = &sim->npcs[ti];
        if (!o->active)
            return TR_TICK_OK;
        *out_x = o->position.x + (float)o->width / 2.0f;
        *out_y = o->position.y + (float)o->height / 2.0f;
        return TR_TICK_OK;
    }
    if (!has_valid_player_target(sim, npc))
        return TR_TICK_OK;
    pl = &sim->players[npc->target];
    /* NPCAimedTarget.Center is Position + Size/2f. Even widths match
     * Entity.Center integer half. */
    *out_x = player_center_x(pl);
    *out_y = player_center_y(pl);
    return TR_TICK_OK;
}

static int target_closest_betsy(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPCUtils.TargetClosestBetsy. NPCUtils.cs 262-275.
     * SearchForTarget All, no player filter, OnlyCrystal. faceTarget is
     * false in AI_110 so FaceTarget does not run. */
    int32_t i;
    int32_t n;
    int32_t pc;
    float cx;
    float cy;
    float nearest_npc_d2 = 3.402823466e+38f;
    int32_t nearest_npc = -1;
    float nearest_adj = 3.402823466e+38f;
    int32_t nearest_tank = -1;
    tr_tick_player_t *tank_pl = NULL;

    cx = npc_center_x(npc);
    cy = npc_center_y(npc);

    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *other = &sim->npcs[i];
        float ocx;
        float ocy;
        float d2;

        if (!other->active || other->who_am_i == npc->who_am_i)
            continue;
        /* SearchFilters.OnlyCrystal. NPCUtils.cs 14-19. */
        if (other->type != 548)
            continue;
        if (other->dont_take_damage_from_hostiles)
            continue;
        ocx = npc_center_x(other);
        ocy = npc_center_y(other);
        d2 = (cx - ocx) * (cx - ocx) + (cy - ocy) * (cy - ocy);
        if (d2 < nearest_npc_d2) {
            nearest_npc = i;
            nearest_npc_d2 = d2;
        }
    }

    pc = sim->player_count;
    if (pc > TR_TICK_SIM_PLAYER_CAP)
        pc = TR_TICK_SIM_PLAYER_CAP;
    if (pc > 255)
        pc = 255;
    for (i = 0; i < pc; i++) {
        tr_tick_player_t *pl = &sim->players[i];
        float px;
        float py;
        float num4;
        float num5;
        int no_aggro;

        if (!pl->active || pl->dead || pl->ghost)
            continue;
        if (pl->tank_pet >= 0)
            return fail_line(sim, 46513);
        px = player_center_x(pl);
        py = player_center_y(pl);
        num4 = vec2_dist(cx, cy, px, py);
        num5 = num4 - (float)pl->aggro;
        no_aggro = 0;
        if (npc->type >= 0 && npc->type < 688)
            no_aggro = pl->npc_type_no_aggro[npc->type] ? 1 : 0;
        if (no_aggro && npc->direction == 0)
            num5 += 1000.0f;
        if (num5 < nearest_adj) {
            nearest_tank = i;
            nearest_adj = num5;
            tank_pl = pl;
        }
    }
    /* TargetSearchResults.NearestTargetIndex: the crystal when it is nearer
     * than the tank's aggro-adjusted distance (as in AI_107's Old One's
     * search). faceTarget is false, so ShouldFaceTarget changes nothing.
     * NPCUtils.cs 262-275. */
    if (nearest_npc >= 0
        && (nearest_tank < 0 || !tank_pl
            || (float)sqrt((double)nearest_npc_d2) < nearest_adj)) {
        const tr_tick_npc_t *o = &sim->npcs[nearest_npc];

        npc->target = o->who_am_i + 300;
        npc->target_rect.x = tr_f32_to_i32(o->position.x);
        npc->target_rect.y = tr_f32_to_i32(o->position.y);
        npc->target_rect.w = o->width;
        npc->target_rect.h = o->height;
        return TR_TICK_OK;
    }
    if (nearest_tank < 0 || !tank_pl)
        return TR_TICK_OK;
    npc->target = nearest_tank;
    npc->target_rect.x = tr_f32_to_i32(tank_pl->position.x);
    npc->target_rect.y = tr_f32_to_i32(tank_pl->position.y);
    npc->target_rect.w = tank_pl->width;
    npc->target_rect.h = tank_pl->height;
    return TR_TICK_OK;
}

/* Entity.DirectionTo: FNA Vector2.Normalize(dest - Center). */
static void dir_to(const tr_tick_npc_t *npc, float tx, float ty, float *ox, float *oy)
{
    vec2_normalize(tx - npc_center_x(npc), ty - npc_center_y(npc), ox, oy);
}

static int32_t count_type(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i, n = sim->npc_count < 200 ? sim->npc_count : 200, c = 0;

    for (i = 0; i < n; i++)
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            c++;
    return c;
}

static int projectile_from_betsy(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float x, float y,
                                 float vx, float vy, int32_t type, int32_t dmg, float ai1)
{
    int32_t ps = 1000;
    int rc;

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    rc = tr_projectile_new(sim, x, y, vx, vy, type, dmg, 0.0f, sim->world.my_player, 0.0f, ai1,
                           0.0f, &ps);
    if (rc == TR_TICK_OK)
        rc = tr_npc_projectile_from_npc(sim, npc, ps);
    return rc;
}

/* NPC.cs 46765-46800: the scream shakes dust and gore off solid tiles under
 * an open tile within 30 x (-11..34) tiles. */
static int scream_tiles(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t px = tr_f32_to_i32(npc_center_x(npc)) >> 4;
    int32_t py = tr_f32_to_i32(npc_center_y(npc)) >> 4;
    const int32_t num40 = 30, num41 = 35, num42 = 4;
    int32_t i, j, k;
    int rc;

    for (i = px - num40; i <= px + num40; i++) {
        int flag = 0;

        for (j = py - num41 / 3; j < py + num41; j++) {
            int flag2 = 0;
            int32_t t = 0;
            size_t id = 0;

            /* Framing.GetTileSafely: off-world reads an empty tile. */
            if (i >= 0 && j >= 0 && i < w->width && j < w->height) {
                id = tr_tile_id(w, i, j);
                t = (int32_t)w->tile_type[id];
                flag2 = (w->state[id].bits & TR_STATE_ACTIVE) != 0 && t >= 0 && t < 699
                    && sim->world.tile_solid[t] && !tr_worldgen_tbl_frame_important(t);
            }
            if (flag && flag2) {
                int32_t num43 = tr_worldgen_kill_tile_dust_amount(t, w->state[id].frame_x, 1);

                for (k = 0; k < num43; k++) {
                    int32_t ds = 6000;
                    float vx, vy;

                    rc = tr_world_make_tile_dust_slot(sim, i, j, t, w->state[id].frame_x,
                                                      w->state[id].frame_y,
                                                      (int32_t)w->liquid[id].amount, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    vy -= 3.0f + (float)num42 * 1.5f;
                    vy *= (float)tr_rng_next_double(&sim->main_rand, 46775u);
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_plus(sim, ds, (float)num42 * 0.03f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                for (k = 0; k < num43 - 1; k++) {
                    int32_t ds = 6000;
                    float vx, vy;

                    rc = tr_world_make_tile_dust_slot(sim, i, j, t, w->state[id].frame_x,
                                                      w->state[id].frame_y,
                                                      (int32_t)w->liquid[id].amount, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    vy -= 1.0f + (float)num42;
                    vy *= (float)tr_rng_next_double(&sim->main_rand, 46782u);
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                if (num43 > 0 && tr_rng_next_max(&sim->main_rand, 3, 46785u) != 0) {
                    float num44 = (float)(abs(px - i) / (num40 / 2));
                    int32_t gs = 600;
                    int32_t gt = 61 + tr_rng_next_max(&sim->main_rand, 3, 46787u);
                    float gvx = 0.0f, gvy = 0.0f;

                    rc = tr_npc_gore_new_slot(sim, npc->position.x, npc->position.y, 0.0f, 0.0f,
                                              gt, 1.0f - (float)num42 * 0.15f + num44 * 0.5f,
                                              &gs);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    gvy -= 0.1f + (float)num42 * 0.5f + num44 * (float)num42 * 1.0f;
                    gvy *= (float)tr_rng_next_double(&sim->main_rand, 46789u);
                    rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx, gvy);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_gore_set_vec2(sim, gs, "position", (float)(i * 16 + 20),
                                                  (float)(j * 16 + 20));
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            flag = !flag2;
        }
    }
    return TR_TICK_OK;
}

/* NPC.cs 46802-46828: Betsy calls Etherian Wyverns (560). */
static int scream_summon(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float tx, float ty)
{
    int32_t list[200];
    int32_t nl = 0, i, n, slot;
    float a, f, c, sn, v8x, v8y;
    int rc;

    a = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 46806u);
    c = (float)cos((double)a);
    sn = (float)sin((double)a);
    f = 0.6f + (float)tr_rng_next_double(&sim->main_rand, 46806u) * 0.4f;
    v8x = npc_center_x(npc) + c * 2.0f * 300.0f * f;
    v8y = npc_center_y(npc) + sn * 1.0f * 300.0f * f;
    if (vec2_dist(v8x, v8y, tx, ty) > 100.0f) {
        slot = 200;
        rc = tr_npc_new(sim, tr_f32_to_i32(v8x), tr_f32_to_i32(v8y), 560, npc->who_am_i, 0.0f,
                        0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    n = sim->npc_count < 200 ? sim->npc_count : 200;
    for (i = 0; i < n; i++)
        if (sim->npcs[i].active && sim->npcs[i].type == 549)
            list[nl++] = i;
    if (nl > 0) {
        for (i = 0; i < 3; i++) {
            const tr_tick_npc_t *p2 = &sim->npcs[list[tr_rng_next_max(&sim->main_rand, nl, 46821u)]];

            slot = 200;
            rc = tr_npc_new(sim, tr_f32_to_i32(npc_center_x(p2)), tr_f32_to_i32(npc_center_y(p2)),
                            560, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int enter_attack_charge(tr_tick_npc_t *npc, float tx, float ty, float speed)
{
    float dx;
    float dy;
    float nx;
    float ny;

    /* NPC.cs 46602-46610. DirectionTo(targetData.Center) * num10. */
    dx = tx - npc_center_x(npc);
    dy = ty - npc_center_y(npc);
    vec2_normalize(dx, dy, &nx, &ny);
    npc->sprite_direction = (nx > 0.0f) ? 1 : -1;
    npc->rotation = vec2_to_rotation(nx, ny);
    if (npc->sprite_direction == -1)
        npc->rotation += k_pi;
    npc->velocity.x = nx * speed;
    npc->velocity.y = ny * speed;
    return TR_TICK_OK;
}

int tr_npc_ai_style_110(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float target_x;
    float target_y;
    float num2 = 1.0f;
    const float num5 = 10.0f;
    const float num6 = 0.45f;
    const float num7 = 7.5f;
    const float num8 = 30.0f;
    const float num9 = 30.0f;
    const float num10 = 23.0f;
    float num46;
    float num47;
    int rc;
    int kind;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_110 has no sim");
    if (!tr_npc_style110_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=110 NPC.cs 31998",
                                (int)npc->type);

    /* NPCUtils.TargetClosestBetsy(this, faceTarget: false). NPC.cs 46513. */
    rc = target_closest_betsy(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    rc = get_target_center(sim, npc, &target_x, &target_y);
    if (rc != TR_TICK_OK)
        return rc;

    /* num stays -1. NPC.cs 46515 / 46547-46548. */
    /* num3/num4 projectile damage unused until ai[0] 3/4. */

    if (npc->ai[0] == 0.0f) {
        /* NPC.cs 46548-46555. */
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= num5) {
            npc->ai[1] = 0.0f;
            npc->ai[0] = 1.0f;
            npc->ai[2] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 1.0f) {
        float dest_x;
        float dest_y;
        float dx;
        float dy;
        float nx;
        float ny;
        float desired_x;
        float desired_y;
        int32_t num31;
        int32_t side;

        /* NPC.cs 46556-46629. */
        if (npc->ai[2] == 0.0f) {
            side = (npc_center_x(npc) < target_x) ? 1 : -1;
            npc->ai[2] = (float)side;
        }
        dest_x = target_x + (-npc->ai[2]) * 300.0f;
        dest_y = target_y + -200.0f;
        dx = dest_x - npc_center_x(npc);
        dy = dest_y - npc_center_y(npc);
        vec2_normalize(dx, dy, &nx, &ny);
        desired_x = nx * num7;
        desired_y = ny * num7;
        simple_fly_movement(npc, desired_x, desired_y, num6);
        num31 = (npc_center_x(npc) < target_x) ? 1 : -1;
        npc->sprite_direction = num31;
        npc->direction = num31;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= num8) {
            int32_t num32 = 1;
            int32_t ai3i;

            if (npc->ai[3] == 5.0f) {
                if (tr_rng_next_max(&sim->main_rand, 3, 46567u) == 0)
                    npc->ai[3] += 1.0f;
            }
            ai3i = tr_f32_to_i32(npc->ai[3]);
            switch (ai3i) {
            case 0:
            case 1:
            case 3:
                num32 = 2;
                break;
            case 2:
                num32 = 3;
                break;
            case 4:
                num32 = 4;
                break;
            case 5:
                num32 = 5;
                break;
            case 6:
                num32 = 3;
                break;
            case 7:
                num32 = 6;
                break;
            default:
                break;
            }
            npc->ai[0] = (float)num32;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] += 1.0f;
            npc->net_update = 1;
            if (npc->ai[3] >= 8.0f)
                npc->ai[3] = 0.0f;
            switch (num32) {
            case 2:
                rc = enter_attack_charge(npc, target_x, target_y, num10);
                if (rc != TR_TICK_OK)
                    return rc;
                break;
            case 3:
                /* NPC.cs 46612-46617. */
                npc->sprite_direction = (target_x > npc_center_x(npc)) ? 1 : -1;
                npc->velocity.x = (float)((target_x > npc_center_x(npc)) ? 1 : -1) * -2.0f;
                npc->velocity.y = 0.0f * -2.0f;
                break;
            case 5:
                /* NPC.cs 46618-46625. */
                rc = enter_attack_charge(npc, target_x, target_y, 32.0f);
                if (rc != TR_TICK_OK)
                    return rc;
                break;
            default:
                break;
            }
        }
    } else if (npc->ai[0] == 2.0f) {
        /* NPC.cs 46631-46639. PlayTrackedSound is presentation under dedServ. */
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= num9) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
        }
    } else if (npc->ai[0] == 3.0f) {
        /* Flame breath. NPC.cs 46640-46682. Sounds are presentation. */
        const float num11 = 600.0f, num12 = 12.0f, num13 = 40.0f, num15 = 120.0f;
        int32_t num33;

        npc->ai[1] += 1.0f;
        num33 = (npc_center_x(npc) < target_x) ? 1 : -1;
        npc->ai[2] = (float)num33;
        if (npc->ai[1] < num13) {
            float v4x = target_x + (float)num33 * (0.0f - num11), v4y = target_y + -250.0f;
            float nx, ny;

            dir_to(npc, v4x, v4y, &nx, &ny);
            if (vec2_dist(npc_center_x(npc), npc_center_y(npc), v4x, v4y) < num12) {
                npc->position.x = v4x - (float)(npc->width / 2);
                npc->position.y = v4y - (float)(npc->height / 2);
            } else {
                npc->position.x += nx * num12;
                npc->position.y += ny * num12;
            }
            if (vec2_dist(v4x, v4y, npc_center_x(npc), npc_center_y(npc)) < 16.0f)
                npc->ai[1] = num13 - 1.0f;
            num2 = 1.5f;
        }
        if (npc->ai[1] == num13) {
            int32_t num34 = (target_x > npc_center_x(npc)) ? 1 : -1;

            npc->velocity.x = (float)num34 * 10.0f;
            npc->velocity.y = 0.0f * 10.0f;
            npc->direction = num34;
            npc->sprite_direction = num34;
            rc = projectile_from_betsy(sim, npc, npc_center_x(npc), npc_center_y(npc),
                                       npc->velocity.x, npc->velocity.y, 687, 35,
                                       (float)npc->who_am_i);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[1] >= num13) {
            num2 = 1.5f;
            if (fabsf(target_x - npc_center_x(npc)) > 550.0f && fabsf(npc->velocity.x) < 20.0f)
                npc->velocity.x += (float)((npc->velocity.x > 0.0f) - (npc->velocity.x < 0.0f))
                    * 0.5f;
        }
        if (npc->ai[1] >= num15) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
        }
    } else if (npc->ai[0] == 4.0f) {
        /* Fireball strafe. NPC.cs 46684-46731. */
        const float num16 = 1500.0f, num17 = 60.0f, num18 = 13.0f, num19 = 12.0f;
        const int32_t num20 = 10, num21 = 60;
        const float num22 = 60.0f, num23 = 60.0f + 60.0f + 60.0f;
        const float amount = 1.0f / 30.0f;
        int32_t num35 = (npc_center_x(npc) < target_x) ? 1 : -1;

        npc->ai[2] = (float)num35;
        if (npc->ai[1] < num17) {
            float v6x = target_x + (float)num35 * (0.0f - num16), v6y = target_y + -350.0f;
            float nx, ny;
            int32_t num36;

            dir_to(npc, v6x, v6y, &nx, &ny);
            npc->velocity.x = npc->velocity.x + (nx * num18 - npc->velocity.x) * amount;
            npc->velocity.y = npc->velocity.y + (ny * num18 - npc->velocity.y) * amount;
            num36 = (npc_center_x(npc) < target_x) ? 1 : -1;
            npc->direction = num36;
            npc->sprite_direction = num36;
            if (vec2_dist(v6x, v6y, npc_center_x(npc), npc_center_y(npc)) < 16.0f)
                npc->ai[1] = num17 - 1.0f;
            num2 = 1.5f;
        } else if (npc->ai[1] == num17) {
            float vx, vy, len;

            dir_to(npc, target_x, target_y, &vx, &vy);
            vy *= 0.25f;
            /* SafeNormalize(Vector2.UnitX * direction). Utils.cs 1046. */
            if ((vx == 0.0f && vy == 0.0f) || isnan(vx) || isnan(vy)) {
                vx = 1.0f * (float)npc->direction;
                vy = 0.0f * (float)npc->direction;
            } else {
                len = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                vx *= len;
                vy *= len;
            }
            npc->sprite_direction = (vx > 0.0f) ? 1 : -1;
            npc->rotation = vec2_to_rotation(vx, vy);
            if (npc->sprite_direction == -1)
                npc->rotation += k_pi;
            npc->velocity.x = vx * num19;
            npc->velocity.y = vy * num19;
        } else {
            float nx, ny, c, sn, ox, oy, v7x, v7y;
            int32_t num38;

            dir_to(npc, target_x, target_y, &nx, &ny);
            npc->position.x += nx * 7.0f;
            dir_to(npc, target_x, target_y + -400.0f, &nx, &ny);
            npc->position.y += ny * 6.0f;
            if (npc->ai[1] <= num23 - num22)
                num2 = 1.5f;
            /* Center + (140 * direction, 20).RotatedBy(rotation). */
            c = (float)cos((double)npc->rotation);
            sn = (float)sin((double)npc->rotation);
            ox = (110.0f + 30.0f) * (float)npc->direction;
            oy = 20.0f;
            v7x = npc_center_x(npc) + (ox * c - oy * sn);
            v7y = npc_center_y(npc) + (ox * sn + oy * c);
            num38 = tr_f32_to_i32(npc->ai[1] - num17 + 1.0f);
            if (num38 <= num21 && num38 % num20 == 0) {
                rc = projectile_from_betsy(sim, npc, v7x, v7y, npc->velocity.x,
                                           npc->velocity.y, 686, 35, 0.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (npc->ai[1] > num23 - num22)
            npc->velocity.y -= 0.1f;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= num23) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
        }
    } else if (npc->ai[0] == 5.0f) {
        /* Spin. NPC.cs 46733-46747. */
        const float num26 = 3.14159274f * 2.0f * (1.0f / 60.0f);
        float c = (float)cos((double)((0.0f - num26) * (float)npc->direction));
        float sn = (float)sin((double)((0.0f - num26) * (float)npc->direction));
        float vx = npc->velocity.x, vy = npc->velocity.y, nx, ny;

        npc->velocity.x = vx * c - vy * sn;
        npc->velocity.y = vx * sn + vy * c;
        npc->position.y -= 0.1f;
        dir_to(npc, target_x, target_y, &nx, &ny);
        npc->position.x += nx * 10.0f;
        npc->position.y += ny * 10.0f;
        npc->rotation -= num26 * (float)npc->direction;
        num2 *= 0.7f;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 60.0f) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->velocity.x /= 2.0f;
            npc->velocity.y /= 2.0f;
        }
    } else if (npc->ai[0] == 6.0f) {
        /* Scream. NPC.cs 46749-46837. */
        if (npc->ai[1] == 0.0f) {
            float d2x = target_x, d2y = target_y + -200.0f, nx, ny;
            int32_t num39;

            dir_to(npc, d2x, d2y, &nx, &ny);
            simple_fly_movement(npc, nx * num7 * 2.0f, ny * num7 * 2.0f, num6 * 2.0f);
            num39 = (npc_center_x(npc) < target_x) ? 1 : -1;
            npc->direction = num39;
            npc->sprite_direction = num39;
            npc->ai[2] += 1.0f;
            if (vec2_dist(npc_center_x(npc), npc_center_y(npc), target_x, target_y) < 350.0f
                || npc->ai[2] >= 180.0f) {
                npc->ai[1] = 1.0f;
                npc->net_update = 1;
            }
        } else {
            int flag3;

            if (npc->ai[1] < 20.0f) {
                npc->velocity.x *= 0.95f;
                npc->velocity.y *= 0.95f;
            } else {
                npc->velocity.x *= 0.98f;
                npc->velocity.y *= 0.98f;
            }
            if (npc->ai[1] == 20.0f) {
                if (npc->velocity.y > 0.0f)
                    npc->velocity.y /= 3.0f;
                npc->velocity.y -= 3.0f;
            }
            num2 *= 0.85f;
            if (npc->ai[1] == 20.0f || npc->ai[1] == 25.0f || npc->ai[1] == 30.0f) {
                rc = scream_tiles(sim, npc);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            flag3 = npc->ai[1] == 20.0f || npc->ai[1] == 45.0f || npc->ai[1] == 70.0f;
            if (count_type(sim, 560) > 4)
                flag3 = 0;
            if (flag3 && sim->world.net_mode != 1) {
                rc = scream_summon(sim, npc, target_x, target_y);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            npc->ai[1] += 1.0f;
        }
        if (npc->ai[1] >= 90.0f) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
        }
    }

    npc->local_ai[0] += num2;
    if (npc->local_ai[0] >= 36.0f)
        npc->local_ai[0] = 0.0f;
    npc->local_ai[1] += 1.0f;
    if (npc->local_ai[1] >= 60.0f)
        npc->local_ai[1] = 0.0f;

    /* NPC.cs 46869-46904. */
    {
        float dx;
        float dy;
        float nx;
        float ny;

        dx = target_x - npc_center_x(npc);
        dy = target_y - npc_center_y(npc);
        vec2_normalize(dx, dy, &nx, &ny);
        num46 = vec2_to_rotation(nx, ny);
    }
    num47 = 0.04f;
    kind = tr_f32_to_i32(npc->ai[0]);
    switch (kind) {
    case 2:
    case 5:
        num47 = 0.0f;
        break;
    case 3:
        num47 = 0.01f;
        num46 = 0.0f;
        if (npc->sprite_direction == -1)
            num46 -= k_pi;
        if (npc->ai[1] >= 40.0f) {
            /* NPC.cs 46881-46884. */
            num46 += (float)npc->sprite_direction * k_pi / 12.0f;
            num47 = 0.05f;
        }
        break;
    case 4:
        num47 = 0.01f;
        num46 = k_pi;
        if (npc->sprite_direction == 1)
            num46 += k_pi;
        break;
    case 6:
        num47 = 0.02f;
        num46 = 0.0f;
        if (npc->sprite_direction == -1)
            num46 -= k_pi;
        break;
    default:
        break;
    }
    if (npc->sprite_direction == -1)
        num46 += k_pi;
    if (num47 != 0.0f)
        npc->rotation = angle_towards(npc->rotation, num46, num47);

    /* GetActiveSound is null on dedServ. NPC.cs 46906-46907. */
    npc->local_ai[2] = slot_id_invalid_float();
    return TR_TICK_OK;
}

int tr_npc_find_frame_style110(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num11;
    int32_t kind;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 551. NPC.cs 50996-51156. */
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
    if (!tr_npc_style110_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-110 type NPC.cs 50996");
    }
    num11 = npc->frame.y / num;
    (void)kind;
    if (npc->ai[0] == 4.0f || npc->ai[0] == 3.0f) {
        /* NPC.cs 50998-51085: fireball (ai 4) and flame breath (ai 3). */
        double fc;
        float p1 = npc->ai[0] == 4.0f ? 60.0f : 40.0f;
        float e = npc->ai[0] == 4.0f ? 60.0f + 60.0f + 3.0f : 40.0f + 80.0f - 25.0f + 3.0f;

        if (num11 < 5)
            npc->frame_counter = 0.0;
        num11 = 5;
        npc->frame_counter = (double)tr_f32_to_i32(npc->ai[1]);
        fc = npc->frame_counter;
        if (fc >= 5.0)
            num11 = 6;
        if (fc >= (double)(p1 - 6.0f))
            num11 = 7;
        if (fc >= (double)(p1 - 3.0f))
            num11 = 8;
        if (fc >= (double)p1)
            num11 = 9 + (int32_t)fc / 3 % 2;
        if (fc >= (double)e)
            num11 = 8;
        if (fc >= (double)(e + 5.0f))
            num11 = 7;
        if (fc >= (double)(e + 10.0f))
            num11 = 0;
    } else if (npc->ai[0] == 5.0f) {
        num11 = 3;
    } else if (npc->ai[0] == 6.0f) {
        /* NPC.cs 51090-51151. */
        static const int32_t k_seq[9] = { 2, 3, 4, 3, 4, 3, 2, 1, 0 };
        int32_t q;

        if (num11 > 4)
            npc->frame_counter = 0.0;
        num11 = 1;
        npc->frame_counter = (double)tr_f32_to_i32(npc->ai[1]);
        for (q = 0; q < 9; q++)
            if (npc->frame_counter >= (double)(8 * (q + 1)))
                num11 = k_seq[q];
    } else {
        num11 = 0;
    }
    npc->frame.y = num * num11;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
