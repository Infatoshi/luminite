/* Exact port of Projectile.AI_144_DD2Pet.
 * Oracle: Projectile.cs 28666-28667 dispatch and body 50303-50470.
 * Census types 701 (Dragon), 702 (Ghost), 703 (Gato), 764 (Upbeat Star).
 * Unknown types fail closed. Dust goes through the shared Dust.NewDust
 * port (tr_npc_dust_new, Dust.cs 144-273). The
 * 702 CastLightOpen lines are ported (tr_cast_light_entity). Sound is absent.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style144_types[] = { 701, 702, 703, 764 };

int tr_projectile_style144_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style144_types) / sizeof(k_style144_types[0]); i++) {
        if (k_style144_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    return 3.14159274f;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}









static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static void set_center(tr_tick_projectile_t *proj, tr_tick_vec2_t c)
{
    proj->position.x = c.x - (float)(proj->width / 2);
    proj->position.y = c.y - (float)(proj->height / 2);
}

static tr_tick_vec2_t player_center(const tr_tick_player_t *pl)
{
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + (float)(pl->height / 2);
    return c;
}

static tr_tick_vec2_t mounted_center(const tr_tick_player_t *pl)
{
    /* Player.MountedCenter. Player.cs 2304-2307. HeightOffsetHitboxCenter
     * is 0 without a mount or stool, so Y is position.Y + height/2. */
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + 21.0f;
    return c;
}

static tr_tick_vec2_t rotated_by(tr_tick_vec2_t v, double radians)
{
    float c;
    float s;
    tr_tick_vec2_t r;
    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = v.x * c - v.y * s;
    r.y = v.x * s + v.y * c;
    return r;
}

static float vec_length(tr_tick_vec2_t v)
{
    return sqrtf(v.x * v.x + v.y * v.y);
}

static float vec_distance(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    tr_tick_vec2_t d;
    d.x = a.x - b.x;
    d.y = a.y - b.y;
    return vec_length(d);
}

static float math_helper_lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    float a = (1.0f - value) * 255.0f;
    if (a < 0.0f)
        a = 0.0f;
    if (a > 255.0f)
        a = 255.0f;
    proj->alpha = tr_f32_to_i32(a);
}

static int ghost_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 50332-50346. Dust.NewDustDirect (Dust.cs 144-273). */
    tr_tick_vec2_t vector3;
    tr_tick_vec2_t pos;
    int32_t ds = 6000;
    float vx;
    float vy;
    float sc;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, 24, 50332u) != 0)
        return TR_TICK_OK;
    vector3.x = (proj->sprite_direction == -1) ? -6.0f : -2.0f;
    vector3.y = -26.0f;
    vector3 = rotated_by(vector3, (double)proj->rotation);
    pos = proj_center(proj);
    pos.x += vector3.x;
    pos.y += vector3.y;
    rc = tr_npc_dust_new(sim, pos.x, pos.y, 4, 4, 135, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_rng_next_max(&sim->main_rand, 3, 50334u) != 0) {
        (void)tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        (void)tr_npc_dust_add_velocity(sim, ds, 0.0f, -3.0f);
        (void)tr_npc_dust_set_bool(sim, ds, "noLight", 1);
    } else if (tr_rng_next_max(&sim->main_rand, 2, 50339u) != 0) {
        (void)tr_npc_dust_set_bool(sim, ds, "noLight", 1);
    }
    if (tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy) == TR_TICK_OK)
        (void)tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 0.5f, vy * 0.5f - 0.9f);
    sc = rng_next_float(sim, 50345u);
    (void)tr_npc_dust_scale_plus(sim, ds, 0.1f + sc * 0.6f);
    return TR_TICK_OK;
}

static int star_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int slow)
{
    /* Projectile.cs 50386-50396. */
    int32_t ds = 6000;
    int rc;

    rc = tr_npc_dust_new(sim, proj->position.x - proj->velocity.x,
                         proj->position.y - proj->velocity.y, proj->width, proj->height, 292,
                         proj->velocity.x * 0.5f, proj->velocity.y * 0.5f, 150, 0, 0, 0, 0,
                         slow ? 1.0f : 0.9f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    if (slow)
        (void)tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
    (void)tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_144(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *player;
    int32_t owner;
    float num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    float num6;
    int flag;
    float num7;
    tr_tick_vec2_t vector;
    int flag2;
    int rc;
    tr_tick_vec2_t vector4;
    tr_tick_vec2_t vector5;
    float num9;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 144 has no sim");
    if (!tr_projectile_style144_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_144 type=%d Projectile.cs 50303",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "unimplemented AI_144 owner=%d Projectile.cs 50305",
                                (int)owner);
    }
    player = &sim->players[owner];

    /* Projectile.cs 50306-50318. */
    num = 4.0f;
    num2 = 6;
    num3 = 4;
    num4 = tr_proj_sets_main_proj_frames(proj->type);
    num5 = 0;
    num6 = 0.08f;
    flag = 0;
    num7 = 0.1f;
    vector.x = (float)(player->direction * 30);
    vector.y = -20.0f;
    if (player->dead)
        return tr_projectile_kill(sim, proj);

    flag2 = 1;
    switch (proj->type) {
    case 702: {
        if (player->pet_flag_dd2_ghost)
            proj->time_left = 2;
        vector.y += (float)cos((double)(proj->local_ai[0]
                                        * (pi_f() / 60.0f))) * 2.0f;
        num3 = 4;
        num2 = 10;
        flag2 = 0;
        num = 6.0f;
        rc = ghost_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        /* v3_1 = (0.3, 0.5, 1); CastLightOpen lines for the pet and its
         * owner. Projectile.cs 50347-50352. */
        rc = tr_cast_light_entity(sim, proj->position.x, proj->position.y, proj->width,
                                  proj->height, proj->velocity.x, proj->velocity.y, 6.0f, 20.0f,
                                  20.0f, 0.3f, 0.5f, 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_cast_light_entity(sim, player->position.x, player->position.y,
                                      player->width, player->height, player->velocity.x,
                                      player->velocity.y, 6.0f, 40.0f, 40.0f, 0.3f, 0.5f, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    }
    case 703:
        if (player->pet_flag_dd2_gato)
            proj->time_left = 2;
        vector.y += (float)cos((double)(proj->local_ai[0]
                                        * (pi_f() / 30.0f))) * 2.0f;
        num2 = 4;
        num3 = 2;
        num = 3.0f;
        num4 = 4;
        break;
    case 701:
        if (player->pet_flag_dd2_dragon)
            proj->time_left = 2;
        break;
    case 764: {
        float num8;
        float len;
        num7 = 0.025f;
        num6 = 0.04f;
        flag = 1;
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 120.0f)
            proj->local_ai[0] = 0.0f;
        proj->local_ai[1] += proj->velocity.x * 0.01f;
        proj->local_ai[1] += 1.0f / 120.0f;
        if (proj->local_ai[1] < pi_f() * -2.0f)
            proj->local_ai[1] += pi_f() * 2.0f;
        if (proj->local_ai[1] > pi_f() * 2.0f)
            proj->local_ai[1] -= pi_f() * 2.0f;
        len = vec_length(proj->velocity);
        if (len < 4.0f) {
            proj->local_ai[1] *= 0.9f;
            if (len > 0.1f
                && tr_rng_next_max(&sim->main_rand, 30, 50386u) == 0) {
                rc = star_dust(sim, proj, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            /* Hitbox.Intersects(CenteredRectangle) is discarded. */
            if (tr_rng_next_max(&sim->main_rand, 15, 50395u) == 0) {
                rc = star_dust(sim, proj, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        num8 = proj->local_ai[0] / 120.0f * 2.0f;
        if (num8 > 1.0f)
            num8 = 2.0f - num8;
        set_opacity(proj, math_helper_lerp(0.4f, 0.75f, num8));
        vector.y += (float)cos((double)(proj->local_ai[0] / 120.0f
                                        * (pi_f() * 2.0f))) * 2.0f;
        if (player->pet_flag_upbeat_star)
            proj->time_left = 2;
        break;
    }
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_144 type=%d Projectile.cs 50321",
                                (int)proj->type);
    }

    if (flag2 && (player->suspiciouslooking_tentacle
                  || player->pet_flag_dd2_ghost))
        vector.x += (float)(-player->direction * 64);

    proj->direction = player->direction;
    proj->sprite_direction = player->direction;
    {
        tr_tick_vec2_t mc = mounted_center(player);
        vector4.x = mc.x + vector.x;
        vector4.y = mc.y + vector.y;
    }
    num9 = vec_distance(proj_center(proj), vector4);
    if (num9 > 1000.0f) {
        tr_tick_vec2_t pc = player_center(player);
        pc.x += vector.x;
        pc.y += vector.y;
        set_center(proj, pc);
    }
    {
        tr_tick_vec2_t c = proj_center(proj);
        vector5.x = vector4.x - c.x;
        vector5.y = vector4.y - c.y;
    }
    if (num9 < num) {
        proj->velocity.x *= 0.25f;
        proj->velocity.y *= 0.25f;
    }
    if (vector5.x != 0.0f || vector5.y != 0.0f) {
        if (vec_length(vector5) < num * 0.5f) {
            proj->velocity = vector5;
        } else {
            proj->velocity.x = vector5.x * num7;
            proj->velocity.y = vector5.y * num7;
        }
    }

    if (vec_length(proj->velocity) > 6.0f) {
        float num10;
        float num11;
        num10 = proj->velocity.x * num6
            + proj->velocity.y * (float)proj->sprite_direction * 0.02f;
        if (fabsf(proj->rotation - num10) >= pi_f()) {
            if (num10 < proj->rotation)
                proj->rotation -= pi_f() * 2.0f;
            else
                proj->rotation += pi_f() * 2.0f;
        }
        num11 = 12.0f;
        proj->rotation = (proj->rotation * (num11 - 1.0f) + num10) / num11;
        proj->frame_counter++;
        if (proj->frame_counter >= num3) {
            proj->frame_counter = 0;
            proj->frame++;
            if (proj->frame >= num4)
                proj->frame = num5;
        }
    } else {
        if (proj->rotation > pi_f())
            proj->rotation -= pi_f() * 2.0f;
        if (proj->rotation > -0.005f && proj->rotation < 0.005f)
            proj->rotation = 0.0f;
        else
            proj->rotation *= 0.96f;
        proj->frame_counter++;
        if (proj->frame_counter >= num2) {
            proj->frame_counter = 0;
            proj->frame++;
            if (proj->frame >= num4)
                proj->frame = num5;
        }
    }

    if (!flag) {
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 120.0f)
            proj->local_ai[0] = 0.0f;
    }
    return TR_TICK_OK;
}
