/* Exact port of NPC.AI_117_BloodNautilus.
 * Oracle: NPC.cs 32018-32021 / 35087-35400. Census type 618 Dreadnautilus.
 * Fixtures cover spawn-in (ai[0]==-1) and the first approach / attack-enter
 * ticks (ai[0]==0). Charge, blood-shot, and call-for-help stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style117_types[] = {
    618
};

static const float k_pi = (float)3.14159265358979323846;
static const float k_mouth_bias = 0.47123894f;
static const float k_move_speed = 0.15f;
static const float k_fly_speed = 7.5f;
static const float k_approach_time = 60.0f;

int tr_npc_style117_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style117_types) / sizeof(k_style117_types[0]); i++) {
        if (k_style117_types[i] == type)
            return 1;
    }
    return 0;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center.X. Entity.cs 77. */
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

static float aimed_center_x(const tr_tick_player_t *pl)
{
    /* NPCAimedTarget.Center = Position + Size / 2f. NPCAimedTarget.cs 17. */
    return pl->position.x + (float)pl->width * 0.5f;
}

static float aimed_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)pl->height * 0.5f;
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
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * val;
    *out_y = y * val;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static int32_t math_sign_f32(float x)
{
    /* System.Math.Sign(float). */
    if (x < 0.0f)
        return -1;
    if (x > 0.0f)
        return 1;
    return 0;
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, k_pi * 2.0f);
    if (angle <= -k_pi)
        return angle + k_pi * 2.0f;
    if (angle > k_pi)
        return angle - k_pi * 2.0f;
    return angle;
}

static float angle_towards(float cur, float target, float max_change)
{
    /* Utils.AngleTowards. Utils.cs 1162-1175. */
    float d;
    float lo;

    cur = wrap_angle(cur);
    target = wrap_angle(target);
    if (cur < target) {
        if (target - cur > k_pi)
            cur += k_pi * 2.0f;
    } else if (cur - target > k_pi) {
        cur -= k_pi * 2.0f;
    }
    d = target - cur;
    lo = 0.0f - max_change;
    if (d > max_change)
        d = max_change;
    if (d < lo)
        d = lo;
    cur += d;
    return wrap_angle(cur);
}

static void simple_fly_movement(tr_tick_npc_t *npc, float dx, float dy,
                                float move_speed)
{
    /* NPC.SimpleFlyMovement. NPC.cs 58701-58724. */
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

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int has_valid_player_target(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.HasValidTarget player branch. NPC.cs 795-804. */
    int32_t t = npc->target;
    const tr_tick_player_t *pl;

    if (t < 0 || t >= 255)
        return 0;
    if (t >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    pl = &sim->players[t];
    if (!pl->active || pl->dead || pl->ghost)
        return 0;
    return 1;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    /* Dust.NewDust. Dust.cs 145-165. netMode 2, paused, gen, and the
     * screen rectangle return 6000 with no RNG. */
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return 6000;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10)
        return 6000;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs 35110");
}

static int dust_sentinel_blood(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *dusts;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int32_t i;
    float vx;
    float vy;
    float scale;

    /* NewDustDirect still writes Main.dust[6000] after a cull. Dust.cs 122-128
     * / 164. NPC.cs 35110-35117. */
    if (!sim->ck)
        return TR_TICK_OK;
    sec = &sim->ck->bin_section[TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS];
    dusts = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            dusts = &sec->fields[i].value;
            break;
        }
    }
    if (!dusts)
        return TR_TICK_OK;
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind NPC.cs 35110");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length NPC.cs 35110");
    slot = &dusts->u.seq.items[6000];
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity NPC.cs 35111");
    vx = f->u.vec2.x * 0.5f;
    vy = f->u.vec2.y * 0.5f;
    if (vy < 0.0f)
        vy *= -1.0f;
    scale = 1.0f + rng_next_float(sim, 35116u) * 0.4f;
    vx += npc->velocity.x * 0.3f;
    vy += npc->velocity.y * 0.3f;
    f->u.vec2.x = vx;
    f->u.vec2.y = vy;
    f = ck_obj_field(slot, "alpha");
    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = 120;
    f = ck_obj_field(slot, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = scale;
    return TR_TICK_OK;
}

static int ambient_blood_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    /* NPC.cs 35108-35119. Next(4) always runs when ai[0] != -1. Dust.NewDust
     * is culled off-screen; NextFloat still runs on the dummy slot. */
    if (tr_rng_next_max(&sim->main_rand, 4, 35108u) != 0)
        return TR_TICK_OK;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    /* new Vector2(5f) is (5, 5). FNA Vector2(float). */
    rc = dust_new_culled(sim, npc->position.x + 5.0f, npc->position.y + 5.0f);
    if (rc != 6000 && rc != TR_TICK_OK) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
    if (rc != 6000) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen NPC.cs 35110");
    }
    rc = dust_sentinel_blood(sim, npc);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}

static int get_aimed_center(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                            float *out_x, float *out_y)
{
    /* GetTargetData then day/blood-moon override. NPC.cs 35129-35131. */
    tr_tick_player_t *pl;
    int32_t t = npc->target;

    *out_x = 0.0f;
    *out_y = 0.0f;
    if (t >= 300 && t < 500)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 NPC target GetTargetData NPC.cs 988");
    if (npc->type >= 0 && npc->type < 688
        && tr_npc_sets_uses_new_targetting(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 UsesNewTargetting NPC.cs 829");
    if (!has_valid_player_target(sim, npc))
        return TR_TICK_OK;
    if (sim->world.day_time || !sim->world.blood_moon)
        return TR_TICK_OK;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 target slot NPC.cs 991");
    *out_x = aimed_center_x(pl);
    *out_y = aimed_center_y(pl);
    return TR_TICK_OK;
}

static int maybe_retarget_far(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    int32_t t = npc->target;
    float dist;

    /* NPC.cs 35126-35127. */
    if (t < 0 || t >= 255)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 player[target] NPC.cs 35126");
    pl = player_at(sim, t);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 player slot NPC.cs 35126");
    dist = vec2_dist(player_center_x(pl), player_center_y(pl),
                     npc_center_x(npc), npc_center_y(npc));
    if (pl->dead || dist > 2000.0f)
        return tr_npc_target_closest(sim, npc, 1);
    return TR_TICK_OK;
}

static int case_spawn_in(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         float aimed_x, float aimed_y)
{
    int32_t num17;

    /* NPC.cs 35135-35179. */
    npc->velocity.x *= 0.98f;
    npc->velocity.y *= 0.98f;
    num17 = math_sign_f32(aimed_x - npc_center_x(npc));
    if (num17 != 0) {
        npc->direction = num17;
        npc->sprite_direction = -npc->direction;
    }
    if (npc->local_ai[1] == 0.0f && npc->alpha < 100)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 spawn dust burst NPC.cs 35143");
    if (npc->ai[2] > 5.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 spawn fade / SolidCollision NPC.cs 35157");
    npc->ai[2] += 1.0f;
    if (npc->ai[2] >= 50.0f) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int case_approach(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         float aimed_x, float aimed_y, int32_t *num9)
{
    float dest_x;
    float dest_y;
    float dx;
    float dy;
    float num15;
    int32_t num16;

    /* NPC.cs 35181-35217. */
    dest_x = aimed_x + (0.0f - npc->ai[2]) * 300.0f;
    dest_y = aimed_y + -200.0f;
    if (vec2_dist(npc_center_x(npc), npc_center_y(npc), dest_x, dest_y) > 50.0f) {
        /* Entity.DirectionTo. Entity.cs 181. */
        vec2_normalize(dest_x - npc_center_x(npc), dest_y - npc_center_y(npc),
                       &dx, &dy);
        simple_fly_movement(npc, dx * k_fly_speed, dy * k_fly_speed, k_move_speed);
    }
    npc->direction = (npc_center_x(npc) < aimed_x) ? 1 : -1;
    vec2_normalize(aimed_x - npc_center_x(npc), aimed_y - npc_center_y(npc),
                   &dx, &dy);
    num15 = vec2_to_rotation(dx, dy) - k_mouth_bias * (float)npc->sprite_direction;
    if (npc->sprite_direction == -1)
        num15 += k_pi;
    if (npc->sprite_direction != npc->direction) {
        npc->sprite_direction = npc->direction;
        npc->rotation = 0.0f - npc->rotation;
        num15 = 0.0f - num15;
    }
    npc->rotation = angle_towards(npc->rotation, num15, 0.02f);
    npc->ai[1] += 1.0f;
    if (npc->ai[1] > k_approach_time) {
        *num9 = 1;
        num16 = tr_f32_to_i32(npc->ai[3]);
        if (num16 % 7 == 3)
            *num9 = 3;
        else if (num16 % 2 == 0)
            *num9 = 2;
        else
            *num9 = 1;
        /* SoundEngine.PlaySound is presentation. NPC.cs 35208 / 35212. */
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_117(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t num9;
    float aimed_x;
    float aimed_y;
    int32_t ai0;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_117 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_117 has no checkpoint");
    if (!tr_npc_style117_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=117 NPC.cs 35087",
                                (int)npc->type);

    /* NPC.cs 35089-35106. */
    if (npc->local_ai[0] == 0.0f) {
        npc->local_ai[0] = 1.0f;
        npc->alpha = 255;
        if (sim->world.net_mode != 1) {
            npc->ai[0] = -1.0f;
            npc->net_update = 1;
        }
    }

    if (npc->ai[0] != -1.0f) {
        rc = ambient_blood_dust(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->target == 255) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[2] = (float)npc->direction;
    }

    rc = maybe_retarget_far(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;

    rc = get_aimed_center(sim, npc, &aimed_x, &aimed_y);
    if (rc != TR_TICK_OK)
        return rc;

    num9 = -1;
    ai0 = tr_f32_to_i32(npc->ai[0]);
    switch (ai0) {
    case -1:
        rc = case_spawn_in(sim, npc, aimed_x, aimed_y);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 0:
        rc = case_approach(sim, npc, aimed_x, aimed_y, &num9);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 1:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 charge NPC.cs 35218");
    case 2:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 blood shots NPC.cs 35276");
    case 3:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 call for help NPC.cs 35353");
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 ai[0]=%d NPC.cs 35134",
                                (int)ai0);
    }

    if (num9 != -1) {
        npc->ai[0] = (float)num9;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->net_update = 1;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (num9 == 0)
            npc->ai[2] = (float)npc->direction;
        else
            npc->ai[3] += 1.0f;
    }

    /* reflectsProjectiles = flag; flag is only set in case 1. NPC.cs 35399. */
    npc->reflects_projectiles = 0;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style117(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 618. NPC.cs 50779-50786. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style117_supported_type(npc->type) || npc->type < 0 || npc->type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-117 type NPC.cs 50779");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 5.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        count = sim->world.npc_frame_count[npc->type];
        if (npc->frame.y / num >= count)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
