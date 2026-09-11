/* Exact port of Projectile.AI_144_DD2Pet.
 * Oracle: Projectile.cs 28666-28667 dispatch and body 50303-50470.
 * Census types 701 (Dragon), 702 (Ghost), 703 (Gato), 764 (Upbeat Star).
 * Unknown types fail closed. Dust.NewDust screen-culls before RNG
 * (Dust.cs 161-165); later writes land on Main.dust[6000]. PlotTileLine /
 * CastLightOpen is Lighting.AddLight and returns under TerraRL_Headless
 * (Lighting.cs 178) with no RNG. Sound is absent.
 */

#include "terraria/projectile/projectile_ai.h"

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

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    int32_t num;
    int32_t rx, ry, rw, rh, vx, vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dummy_fail(tr_tick_sim_t *sim, const char *field, uint32_t site)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                            "Main.dust[6000].%s Projectile.cs %u", field,
                            (unsigned)site);
}

static int dust_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int dust_get_vec2(tr_ck_value_t *slot, const char *name, tr_tick_vec2_t *out)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2 || !out)
        return -1;
    out->x = f->u.vec2.x;
    out->y = f->u.vec2.y;
    return 0;
}

static int dust_set_vec2(tr_ck_value_t *slot, const char *name, tr_tick_vec2_t v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = v.x;
    f->u.vec2.y = v.y;
    return 0;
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

static int require_culled(tr_tick_sim_t *sim, tr_tick_vec2_t pos, uint32_t site)
{
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    return TR_TICK_OK;
}

static int ghost_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 50332-50346. */
    tr_tick_vec2_t vector3;
    tr_tick_vec2_t pos;
    tr_ck_value_t *slot;
    tr_tick_vec2_t vel;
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
    rc = require_culled(sim, pos, 50333u);
    if (rc != TR_TICK_OK)
        return rc;
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_rng_next_max(&sim->main_rand, 3, 50334u) != 0) {
        if (slot) {
            if (dust_set_bool(slot, "noGravity", 1) != 0)
                return dummy_fail(sim, "noGravity", 50335u);
            if (dust_get_vec2(slot, "velocity", &vel) != 0)
                return dummy_fail(sim, "velocity", 50336u);
            vel.y -= 3.0f;
            if (dust_set_vec2(slot, "velocity", vel) != 0)
                return dummy_fail(sim, "velocity", 50336u);
            if (dust_set_bool(slot, "noLight", 1) != 0)
                return dummy_fail(sim, "noLight", 50337u);
        }
    } else if (tr_rng_next_max(&sim->main_rand, 2, 50339u) != 0) {
        if (slot) {
            if (dust_set_bool(slot, "noLight", 1) != 0)
                return dummy_fail(sim, "noLight", 50340u);
        }
    }
    if (slot) {
        if (dust_get_vec2(slot, "velocity", &vel) != 0)
            return dummy_fail(sim, "velocity", 50343u);
        vel.x *= 0.5f;
        vel.y *= 0.5f;
        vel.y -= 0.9f;
        if (dust_set_vec2(slot, "velocity", vel) != 0)
            return dummy_fail(sim, "velocity", 50344u);
        {
            tr_ck_value_t *sf = ck_obj_field(slot, "scale");
            if (!sf || sf->kind != TR_CK_KIND_F32)
                return dummy_fail(sim, "scale", 50345u);
            sc = rng_next_float(sim, 50345u);
            sf->u.f32 += 0.1f + sc * 0.6f;
        }
    } else {
        (void)rng_next_float(sim, 50345u);
    }
    return TR_TICK_OK;
}

static int star_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int slow)
{
    /* Projectile.cs 50386-50396. */
    tr_tick_vec2_t pos;
    tr_ck_value_t *slot;
    tr_tick_vec2_t vel;
    int rc;
    uint32_t site;

    site = slow ? 50386u : 50395u;
    pos.x = proj->position.x - proj->velocity.x;
    pos.y = proj->position.y - proj->velocity.y;
    rc = require_culled(sim, pos, site);
    if (rc != TR_TICK_OK)
        return rc;
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    if (slow) {
        if (dust_get_vec2(slot, "velocity", &vel) != 0)
            return dummy_fail(sim, "velocity", 50388u);
        vel.x *= 0.3f;
        vel.y *= 0.3f;
        if (dust_set_vec2(slot, "velocity", vel) != 0)
            return dummy_fail(sim, "velocity", 50388u);
        if (dust_set_bool(slot, "noLightEmittence", 1) != 0)
            return dummy_fail(sim, "noLightEmittence", 50389u);
    } else {
        if (dust_set_bool(slot, "noLightEmittence", 1) != 0)
            return dummy_fail(sim, "noLightEmittence", 50396u);
    }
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
        /* PlotTileLine / CastLightOpen. Lighting.cs 178. */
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
