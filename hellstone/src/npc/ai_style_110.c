/* Exact port of NPC.AI_110_Betsy.
 * Oracle: NPC.cs 31997-31999 / 46511-46908. Census ai_styles.json style=110.
 * Type 551 Betsy. Fixtures cover the first tick after spawn, approach
 * hover, the player on the other side, and the tick that enters the first
 * attack (ai[0] 2). Flame breath, fireballs, circle, scream, enrage,
 * crystal targeting, and unreached spawns stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <stdint.h>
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
    if (npc->target >= 300)
        return fail_line(sim, 46514);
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
    if (nearest_npc >= 0)
        return fail_line(sim, 46513);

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
    if (nearest_tank < 0 || !tank_pl)
        return TR_TICK_OK;
    /* FoundTank and owner not dead: NearestTargetType = Player.
     * faceTarget is false, so ShouldFaceTarget is skipped. NPCUtils.cs 267-273. */
    npc->target = nearest_tank;
    npc->target_rect.x = tr_f32_to_i32(tank_pl->position.x);
    npc->target_rect.y = tr_f32_to_i32(tank_pl->position.y);
    npc->target_rect.w = tank_pl->width;
    npc->target_rect.h = tank_pl->height;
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
                return fail_line(sim, 46612);
            case 5:
                return fail_line(sim, 46618);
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
        return fail_line(sim, 46641);
    } else if (npc->ai[0] == 4.0f) {
        return fail_line(sim, 46685);
    } else if (npc->ai[0] == 5.0f) {
        return fail_line(sim, 46733);
    } else if (npc->ai[0] == 6.0f) {
        return fail_line(sim, 46749);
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
        /* ai[1] >= num13 flame-breath lean is unreached. NPC.cs 46881-46884. */
        if (npc->ai[1] >= 40.0f)
            return fail_line(sim, 46881);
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
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style110_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-110 type NPC.cs 50996");
    }
    num11 = npc->frame.y / num;
    kind = tr_f32_to_i32(npc->ai[0]);
    if (kind == 4) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame Betsy ai[0]==4 NPC.cs 50998");
    }
    if (kind == 3) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame Betsy ai[0]==3 NPC.cs 51042");
    }
    if (kind == 5) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame Betsy ai[0]==5 NPC.cs 51087");
    }
    if (kind == 6) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame Betsy ai[0]==6 NPC.cs 51090");
    }
    num11 = 0;
    npc->frame.y = num * num11;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
