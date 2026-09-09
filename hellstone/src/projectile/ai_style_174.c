/* Exact port of Projectile.VanillaAI aiStyle 174 (WormPet).
 * Oracle: Projectile.cs 28756-28758 dispatch and AI_174_MultisegmentPet at
 * 32321-32392. Census ai_styles.json projectile style=174 types 883, 887,
 * 893. Unknown types fail closed. No Main.rand draws. Dust, light, and
 * sound are absent from this body. Visual worm segments are oldPos trail
 * slots (TrailCacheLength 41/51/71); the bind cap is 10.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

enum { TR_STYLE174_OLD_POS = 10 };

static const int32_t k_style174_types[] = { 883, 887, 893 };

int tr_projectile_style174_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style174_types) / sizeof(k_style174_types[0]); i++) {
        if (k_style174_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 32384. */
    return (float)3.14159265358979323846;
}

static float vec_len(tr_tick_vec2_t v)
{
    /* Vector2.Length. FNA Vector2.cs 181-184. */
    float s = v.x * v.x + v.y * v.y;
    return (float)sqrt((double)s);
}

static float vec_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    /* Vector2.Distance. Entity.Distance. Entity.cs 179. */
    tr_tick_vec2_t d;
    d.x = a.x - b.x;
    d.y = a.y - b.y;
    return vec_len(d);
}

static int vec_zero(tr_tick_vec2_t v)
{
    return v.x == 0.0f && v.y == 0.0f;
}

static int vec_nan(tr_tick_vec2_t v)
{
    return v.x != v.x || v.y != v.y;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    /* Entity.Center getter. Entity.cs 75-78. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static void set_entity_center(tr_tick_vec2_t *pos, int32_t w, int32_t h,
                              tr_tick_vec2_t c)
{
    /* Entity.Center setter. Entity.cs 79-80. */
    pos->x = c.x - (float)(w / 2);
    pos->y = c.y - (float)(h / 2);
}

static float math_min(float a, float b)
{
    /* Math.Min(float, float). */
    if (a < b)
        return a;
    return b;
}

static float math_max(float a, float b)
{
    /* Math.Max(float, float). */
    if (a > b)
        return a;
    return b;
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

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    float pi = k_pi();
    float two_pi = (float)(3.14159265358979323846 * 2.0);
    if (angle > -pi && angle <= pi)
        return angle;
    angle = fmodf(angle, two_pi);
    if (angle <= -pi)
        return angle + two_pi;
    if (angle > pi)
        return angle - two_pi;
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
        if (target - cur > k_pi())
            cur += k_pi() * 2.0f;
    } else if (cur - target > k_pi()) {
        cur -= k_pi() * 2.0f;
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

static float to_radians(float degrees)
{
    /* MathHelper.ToRadians. FNA MathHelper.cs 304-307. */
    return (float)((double)degrees * 0.017453292519943295769236907684886);
}

static float vec_to_rot(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t rot_to_vec(float a)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    tr_tick_vec2_t o;
    o.x = (float)cos((double)a);
    o.y = (float)sin((double)a);
    return o;
}

static tr_ck_value_t *proj_ck_slot(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;
    int idx;

    if (!sim || !sim->ck || slot < 0)
        return NULL;
    idx = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (idx < 0 || idx >= TR_TICK_BIN_SECTION_COUNT)
        return NULL;
    sec = &sim->ck->bin_section[idx];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.projectile") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST))
        return NULL;
    if (!arr->u.seq.items || slot >= arr->n)
        return NULL;
    return &arr->u.seq.items[slot];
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

/* Projectile.cs 32366-32369. TrailCacheLength is 41/51/71; bind cap is 10.
 * Extra slots stay in the checkpoint tree. */
static void write_old_pos_chain(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_ck_value_t *old_pos;
    tr_tick_vec2_t vector;
    int32_t i;
    int32_t n;

    vector = proj->position;
    n = TR_STYLE174_OLD_POS;
    old_pos = ck_obj_field(proj_ck_slot(sim, proj->who_am_i), "oldPos");
    if (old_pos && (old_pos->kind == TR_CK_KIND_ARRAY || old_pos->kind == TR_CK_KIND_LIST)
        && old_pos->n > n)
        n = old_pos->n;
    for (i = 0; i < n; i++) {
        vector.x -= proj->velocity.x;
        vector.y -= proj->velocity.y;
        if (i < TR_STYLE174_OLD_POS)
            proj->old_pos[i] = vector;
        if (old_pos && old_pos->u.seq.items && i < old_pos->n
            && old_pos->u.seq.items[i].kind == TR_CK_KIND_VEC2) {
            old_pos->u.seq.items[i].u.vec2.x = vector.x;
            old_pos->u.seq.items[i].u.vec2.y = vector.y;
        }
    }
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v, tr_tick_vec2_t fallback)
{
    /* Utils.SafeNormalize then Vector2.Normalize. Utils.cs 1046-1051,
     * FNA Vector2.cs 712-718. Reciprocal multiply, not divide. */
    float s;
    float val;
    if (vec_zero(v) || vec_nan(v))
        return fallback;
    s = v.x * v.x + v.y * v.y;
    val = 1.0f / (float)sqrt((double)s);
    v.x *= val;
    v.y *= val;
    return v;
}

int tr_projectile_ai_style_174(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    tr_tick_vec2_t center;
    tr_tick_vec2_t pc;
    float num;
    float num2;
    int32_t num3;
    float hi;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 174 has no sim");
    if (!tr_projectile_style174_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_174 type=%d Projectile.cs 32321",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_174 owner=%d Projectile.cs 32323",
                                (int)owner);
    }
    pl = &sim->players[owner];

    /* Projectile.cs 32324-32327. */
    if (!pl->active) {
        proj->active = 0;
        return TR_TICK_OK;
    }

    /* Projectile.cs 32329-32351. */
    if (proj->type == 883) {
        if (pl->dead)
            pl->pet_flag_eater_of_worlds_pet = 0;
        if (pl->pet_flag_eater_of_worlds_pet)
            proj->time_left = 2;
    }
    if (proj->type == 887) {
        if (pl->dead)
            pl->pet_flag_destroyer_pet = 0;
        if (pl->pet_flag_destroyer_pet)
            proj->time_left = 2;
    }
    if (proj->type == 893) {
        if (pl->dead)
            pl->pet_flag_lunatic_cultist_pet = 0;
        if (pl->pet_flag_lunatic_cultist_pet)
            proj->time_left = 2;
    }

    center = entity_center(pl->position, pl->width, pl->height);
    pc = entity_center(proj->position, proj->width, proj->height);
    /* Projectile.cs 32354-32358. */
    if (vec_dist(pc, center) > 2000.0f) {
        set_entity_center(&proj->position, proj->width, proj->height, center);
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        proj->net_update = 1;
        pc = entity_center(proj->position, proj->width, proj->height);
    }

    /* Projectile.cs 32360-32362. */
    {
        tr_tick_vec2_t d;
        d.x = center.x - pc.x;
        d.y = center.y - pc.y;
        num = vec_len(d);
    }
    num2 = math_min(12.0f, math_max(4.0f, vec_len(pl->velocity)));
    (void)vec_len(proj->velocity);

    /* Projectile.cs 32363-32370. */
    if (vec_zero(proj->velocity)) {
        proj->velocity.x = 2.0f * (float)pl->direction;
        write_old_pos_chain(sim, proj);
    }

    /* Projectile.cs 32372-32376. */
    if (!(num < 120.0f)) {
        float target_angle;
        float f;
        tr_tick_vec2_t rv;
        target_angle = (float)atan2((double)(center.y - pc.y),
                                    (double)(center.x - pc.x));
        f = angle_towards(vec_to_rot(proj->velocity), target_angle,
                          to_radians(5.0f));
        rv = rot_to_vec(f);
        proj->velocity.x = rv.x * num2;
        proj->velocity.y = rv.y * num2;
    }

    /* Projectile.cs 32378-32379. */
    if (vec_len(proj->velocity) > num2) {
        tr_tick_vec2_t z;
        tr_tick_vec2_t n;
        z.x = 0.0f;
        z.y = 0.0f;
        n = vec_safe_norm(proj->velocity, z);
        proj->velocity.x = n.x * num2;
        proj->velocity.y = n.y * num2;
    }

    /* Projectile.cs 32381-32382. */
    if (fabsf(proj->velocity.y) < 1.0f)
        proj->velocity.y -= 0.1f;

    /* Projectile.cs 32384-32388. */
    proj->rotation = vec_to_rot(proj->velocity) + k_pi() / 2.0f;
    num3 = proj->direction;
    proj->direction = (proj->velocity.x > 0.0f) ? 1 : -1;
    proj->sprite_direction = proj->direction;
    if (num3 != proj->direction)
        proj->net_update = 1;

    /* Projectile.cs 32390-32391. maxTilesX * 16 - 160 is int then float. */
    hi = (float)(sim->world.max_tiles_x * 16 - 160);
    proj->position.x = mathhelper_clamp(proj->position.x, 160.0f, hi);
    hi = (float)(sim->world.max_tiles_y * 16 - 160);
    proj->position.y = mathhelper_clamp(proj->position.y, 160.0f, hi);
    return TR_TICK_OK;
}
