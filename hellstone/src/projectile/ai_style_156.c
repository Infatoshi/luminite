/* Exact port of Projectile.AI_156_BatOfLight.
 * Oracle: Projectile.cs 28703 dispatch, body 36137-36528.
 * Census types: 755 Terraprisma, 946 Empress Blade.
 *
 * This lane names type 755. Type 946 and any other style-156 id fail closed.
 * Lighting.AddLight via DelegateMethods.CastLightOpen is skipped under
 * Main.dedServ. Dust and PlaySound are not on this body.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>
#include <string.h>

static const int32_t k_style156_types[] = { 755, 946 };

static const float k_pi = (float)3.14159265358979323846;
static const float k_two_pi = (float)(3.14159265358979323846 * 2.0);

int tr_projectile_style156_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style156_types) / sizeof(k_style156_types[0]); i++) {
        if (k_style156_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_vec2_t vec2(float x, float y)
{
    tr_tick_vec2_t v;
    v.x = x;
    v.y = y;
    return v;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    /* Entity.Center. Entity.cs 108. Integer half-size. */
    return vec2(pos.x + (float)(w / 2), pos.y + (float)(h / 2));
}

static void set_center(tr_tick_projectile_t *proj, tr_tick_vec2_t c)
{
    /* Entity.Center setter. Entity.cs 109-112. */
    proj->position.x = c.x - (float)(proj->width / 2);
    proj->position.y = c.y - (float)(proj->height / 2);
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static float vec_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    /* Vector2.Distance. FNA Vector2.cs 437-443. */
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static int vec_is_zero(tr_tick_vec2_t v)
{
    return v.x == 0.0f && v.y == 0.0f;
}

static int vec_has_nans(tr_tick_vec2_t v)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(v.x))
        return isnan(v.y) ? 1 : 0;
    return 1;
}

static tr_tick_vec2_t vec_safe_normalize(tr_tick_vec2_t v, tr_tick_vec2_t def)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    float val;
    tr_tick_vec2_t o;
    if (vec_is_zero(v) || vec_has_nans(v))
        return def;
    val = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    o.x = v.x * val;
    o.y = v.y * val;
    return o;
}

static tr_tick_vec2_t vec_move_towards(tr_tick_vec2_t cur, tr_tick_vec2_t target,
                                       float max_move)
{
    /* Utils.MoveTowards. Utils.cs 1022-1028. */
    tr_tick_vec2_t v;
    tr_tick_vec2_t z;
    float len;
    v.x = target.x - cur.x;
    v.y = target.y - cur.y;
    len = vec_len(v);
    if (len < max_move)
        return target;
    z.x = 0.0f;
    z.y = 0.0f;
    v = vec_safe_normalize(v, z);
    cur.x += v.x * max_move;
    cur.y += v.y * max_move;
    return cur;
}

static float math_clamp(float v, float lo, float hi)
{
    /* MathHelper.Clamp. FNA MathHelper.cs 150-160. */
    if (v > hi)
        v = hi;
    if (v < lo)
        v = lo;
    return v;
}

static float math_hermite(float v1, float t1, float v2, float t2, float amount)
{
    /* MathHelper.Hermite. FNA MathHelper.cs 182-217. Tangents 0 in SmoothStep. */
    double dv1 = (double)v1;
    double dv2 = (double)v2;
    double dt1 = (double)t1;
    double dt2 = (double)t2;
    double s = (double)amount;
    double s2 = s * s;
    double s3 = s2 * s;
    double result;

    result = ((2.0 * dv1 - 2.0 * dv2 + dt2 + dt1) * s3)
        + ((3.0 * dv2 - 3.0 * dv1 - 2.0 * dt1 - dt2) * s2)
        + (dt1 * s) + dv1;
    return (float)result;
}

static float math_smoothstep(float a, float b, float amount)
{
    /* MathHelper.SmoothStep. FNA MathHelper.cs 269-278. */
    float t = math_clamp(amount, 0.0f, 1.0f);
    return math_hermite(a, 0.0f, b, 0.0f, t);
}

static tr_tick_vec2_t vec_smoothstep(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    /* Vector2.SmoothStep. FNA Vector2.cs 790-796. */
    return vec2(math_smoothstep(a.x, b.x, t), math_smoothstep(a.y, b.y, t));
}

static tr_tick_vec2_t vec_lerp(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    /* Vector2.Lerp. FNA Vector2.cs 480-486. */
    return vec2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, k_two_pi);
    if (angle <= -k_pi)
        return angle + k_two_pi;
    if (angle > k_pi)
        return angle - k_two_pi;
    return angle;
}

static float to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 965. */
    return vec2((float)cos((double)f), (float)sin((double)f));
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center default is zero. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = p.x * c - p.y * s;
    r.y = p.x * s + p.y * c;
    return r;
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue. Utils.cs 198-216. */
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

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73495. ignoreDontTakeDamage is false. */
    if (npc->active && npc->chaseable && npc->life_max > 5
        && !npc->dont_take_damage && !npc->friendly)
        return !npc->immortal ? 1 : 0;
    return 0;
}

static int npc_index_in_range(const tr_tick_sim_t *sim, int32_t i)
{
    /* Array.IndexInRange. Main.npc.Length is 201. */
    return i >= 0 && i < sim->npc_count;
}

static void fill_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int can_hit(tr_tick_sim_t *sim,
                   tr_tick_vec2_t a, int32_t aw, int32_t ah,
                   tr_tick_vec2_t b, int32_t bw, int32_t bh)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    return tr_collision_can_hit(&cq, a.x, a.y, aw, ah, b.x, b.y, bw, bh);
}

static int can_hit_line(tr_tick_sim_t *sim,
                        tr_tick_vec2_t a, int32_t aw, int32_t ah,
                        tr_tick_vec2_t b, int32_t bw, int32_t bh)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    return tr_collision_can_hit_line(&cq, a.x, a.y, aw, ah, b.x, b.y, bw, bh);
}

static int can_hit_with_own_body(tr_tick_sim_t *sim,
                                 const tr_tick_projectile_t *proj,
                                 const tr_tick_npc_t *npc)
{
    /* Projectile.CanHitWithOwnBody. Projectile.cs 10157-10182. */
    tr_tick_vec2_t pc;
    tr_tick_vec2_t nc;
    tr_tick_vec2_t a;
    tr_tick_vec2_t b;
    int flag;

    pc = entity_center(proj->position, proj->width, proj->height);
    nc = entity_center(npc->position, npc->width, npc->height);
    if (vec_dist(pc, nc) > proj->owner_hit_check_distance)
        return 0;
    if (tr_proj_sets_extended_can_hit_check_range_bits(proj->type) != 0)
        return -1;
    a.x = pc.x + (float)(proj->direction * proj->width / 2);
    a.y = pc.y + (float)(-(proj->height / 3));
    b.x = nc.x;
    b.y = nc.y + (float)(-(npc->height / 3));
    flag = can_hit(sim, proj->position, proj->width, proj->height,
                   npc->position, npc->width, npc->height)
        || can_hit_line(sim, a, 0, 0, b, 0, 0)
        || can_hit_line(sim, a, 0, 0, nc, 0, 0);
    a.y = pc.y;
    b.x = nc.x;
    b.y = nc.y + (float)(npc->height / 3);
    flag = flag || can_hit_line(sim, a, 0, 0, b, 0, 0);
    return flag ? 1 : 0;
}

static tr_tick_player_t *owner_player(tr_tick_sim_t *sim,
                                      const tr_tick_projectile_t *proj)
{
    int32_t owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[owner];
}

static void start_attack(tr_tick_projectile_t *proj)
{
    /* AI_156_StartAttack. Projectile.cs 36448-36453. */
    int32_t i;
    for (i = 0; i < 200; i++)
        proj->local_npc_immunity[i] = 0;
}

static int try_attacking_npcs(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int skip_body_check, int32_t *out_slot)
{
    /* AI_156_TryAttackingNPCs. Projectile.cs 36455-36487. Blacklist is empty
     * because AI_GetMyGroupIndexAndFillBlackList never inserts. */
    tr_tick_player_t *pl;
    tr_tick_vec2_t center;
    int32_t result;
    float num;
    int32_t i;
    int32_t n;
    int rc;

    *out_slot = -1;
    pl = owner_player(sim, proj);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_156 TryAttackingNPCs owner=%d Projectile.cs 36457",
                                (int)proj->owner);
    center = entity_center(pl->position, pl->width, pl->height);
    result = -1;
    num = -1.0f;

    if (pl->minion_attack_target_npc >= 0) {
        int32_t t = pl->minion_attack_target_npc;
        if (!npc_index_in_range(sim, t))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented MinionAttackTargetNPC %d Projectile.cs 36460",
                                    (int)t);
        {
            const tr_tick_npc_t *npc = &sim->npcs[t];
            if (npc_can_be_chased(npc)) {
                int flag = 1;
                /* Blacklist.Contains is false while the list stays empty. */
                if (vec_dist(entity_center(npc->position, npc->width, npc->height),
                             center) > 1000.0f)
                    flag = 0;
                if (!skip_body_check) {
                    rc = can_hit_with_own_body(sim, proj, npc);
                    if (rc < 0)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "unimplemented CanHitWithOwnBody extended Projectile.cs 10164");
                    if (!rc)
                        flag = 0;
                }
                if (flag) {
                    *out_slot = npc->who_am_i;
                    return TR_TICK_OK;
                }
            }
        }
    }

    n = 200;
    if (n > sim->npc_count)
        n = sim->npc_count;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *npc = &sim->npcs[i];
        if (!npc_can_be_chased(npc))
            continue;
        {
            float num2 = vec_dist(entity_center(npc->position, npc->width,
                                                npc->height),
                                  center);
            if (num2 > 1000.0f)
                continue;
            if (num2 > num && num != -1.0f)
                continue;
            if (!skip_body_check) {
                rc = can_hit_with_own_body(sim, proj, npc);
                if (rc < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented CanHitWithOwnBody extended Projectile.cs 10164");
                if (!rc)
                    continue;
            }
            num = num2;
            result = i;
        }
    }
    *out_slot = result;
    return TR_TICK_OK;
}

static void group_index(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                        int32_t *index, int32_t *total)
{
    /* AI_GetMyGroupIndexAndFillBlackList. Projectile.cs 36490-36503.
     * The blacklist argument is unused. */
    int32_t i;
    *index = 0;
    *total = 0;
    for (i = 0; i < 1000; i++) {
        const tr_tick_projectile_t *other;
        if (i >= sim->projectile_count)
            break;
        other = &sim->projectiles[i];
        if (!other->active || other->owner != proj->owner || other->type != proj->type)
            continue;
        if (other->type == 759) {
            int32_t frames = 0;
            if (other->type >= 0 && other->type < 1022)
                frames = sim->world.proj_frames[other->type];
            if (other->frame != frames - 1)
                continue;
        }
        if (proj->who_am_i > i)
            (*index)++;
        (*total)++;
    }
}

static tr_tick_vec2_t idle_spot_755(const tr_tick_player_t *pl,
                                    int32_t stacked_index, int32_t total_indexes)
{
    /* AI_156_GetIdlePosition type 755. Projectile.cs 36512-36516. */
    float num2;
    float ang;
    tr_tick_vec2_t v;
    tr_tick_vec2_t pc;

    num2 = ((float)total_indexes - 1.0f) / 2.0f;
    ang = 4.3982296f / (float)total_indexes * ((float)stacked_index - num2);
    v = vec_rotated_by(vec2(0.0f, -1.0f), (double)ang);
    v.x *= 40.0f;
    v.y *= 40.0f;
    pc = entity_center(pl->position, pl->width, pl->height);
    pc.x += v.x;
    pc.y += v.y;
    return pc;
}

static int think_755(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* AI_156_Think type 755. Projectile.cs 36195-36333. */
    /* num2 is computed from the initial num=60, then type 755 only
     * overwrites num. Projectile.cs 36199-36205. */
    const int32_t num = 66;
    const int32_t num2 = 59;
    tr_tick_player_t *pl;
    tr_tick_vec2_t pc;
    tr_tick_vec2_t prc;
    int32_t index;
    int32_t total;
    int32_t rc;
    int32_t num8;
    int32_t num6;

    pl = owner_player(sim, proj);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_156 Think owner=%d Projectile.cs 36215",
                                (int)proj->owner);
    pc = entity_center(pl->position, pl->width, pl->height);
    prc = entity_center(proj->position, proj->width, proj->height);
    if (pl->active && vec_dist(pc, prc) > 2000.0f) {
        proj->ai[0] = 0.0f;
        proj->ai[1] = 0.0f;
        proj->net_update = 1;
    }

    if (proj->ai[0] == -1.0f) {
        tr_tick_vec2_t idle;
        tr_tick_vec2_t c;
        group_index(sim, proj, &index, &total);
        idle = idle_spot_755(pl, index, total);
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        c = entity_center(proj->position, proj->width, proj->height);
        c = vec_move_towards(c, idle, 32.0f);
        set_center(proj, c);
        /* rotation.AngleLerp(idleRotation, 0.2f) with idleRotation 0. */
        {
            /* Utils.AngleLerp. Utils.cs 1144-1159. Target 0. */
            float cur = proj->rotation;
            float target = 0.0f;
            float amount = 0.2f;
            float angle;
            float n;
            if (target < cur) {
                n = target + k_pi * 2.0f;
                if (n - cur > cur - target)
                    angle = cur + (target - cur) * amount;
                else
                    angle = cur + (n - cur) * amount;
            } else if (target > cur) {
                n = target - k_pi * 2.0f;
                if (target - cur > cur - n)
                    angle = cur + (n - cur) * amount;
                else
                    angle = cur + (target - cur) * amount;
            } else {
                angle = cur;
            }
            proj->rotation = wrap_angle(angle);
        }
        if (vec_dist(entity_center(proj->position, proj->width, proj->height),
                     idle) < 2.0f) {
            proj->ai[0] = 0.0f;
            proj->net_update = 1;
        }
        return TR_TICK_OK;
    }

    if (proj->ai[0] == 0.0f) {
        tr_tick_vec2_t idle;
        tr_tick_vec2_t c;
        group_index(sim, proj, &index, &total);
        idle = idle_spot_755(pl, index, total);
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        c = entity_center(proj->position, proj->width, proj->height);
        c = vec_smoothstep(c, idle, 0.45f);
        set_center(proj, c);
        if (tr_rng_next_max(&sim->main_rand, 20, 36242u) == 0) {
            rc = try_attacking_npcs(sim, proj, 0, &num6);
            if (rc != TR_TICK_OK)
                return rc;
            if (num6 != -1) {
                start_attack(proj);
                proj->ai[0] = (float)num;
                proj->ai[1] = (float)num6;
                proj->net_update = 1;
                return TR_TICK_OK;
            }
        }
        return TR_TICK_OK;
    }

    num8 = tr_f32_to_i32(proj->ai[1]);
    if (!npc_index_in_range(sim, num8)) {
        proj->ai[0] = 0.0f;
        proj->net_update = 1;
        return TR_TICK_OK;
    }
    {
        const tr_tick_npc_t *npc = &sim->npcs[num8];
        if (!npc_can_be_chased(npc)) {
            proj->ai[0] = 0.0f;
            proj->net_update = 1;
            return TR_TICK_OK;
        }

        proj->ai[0] -= 1.0f;
        if (proj->ai[0] >= (float)num2) {
            proj->velocity.x *= 0.8f;
            proj->velocity.y *= 0.8f;
            if (proj->ai[0] == (float)num2) {
                tr_tick_vec2_t c = entity_center(proj->position, proj->width,
                                                 proj->height);
                proj->local_ai[0] = c.x;
                proj->local_ai[1] = c.y;
            }
            return TR_TICK_OK;
        }

        {
            float lerp_value = get_lerp_value((float)num2, 0.0f, proj->ai[0], 1);
            tr_tick_vec2_t vector = vec2(proj->local_ai[0], proj->local_ai[1]);
            tr_tick_vec2_t center;
            tr_tick_vec2_t d;
            tr_tick_vec2_t spinning;
            tr_tick_vec2_t center2;
            tr_tick_vec2_t vector2;
            float num9;
            float num10;
            float num11;
            float num12;
            if (lerp_value >= 0.5f)
                vector = entity_center(pl->position, pl->width, pl->height);
            center = entity_center(npc->position, npc->width, npc->height);
            d.x = center.x - vector.x;
            d.y = center.y - vector.y;
            num9 = to_rotation(d);
            num10 = (center.x > vector.x) ? (-k_pi) : k_pi;
            num11 = num10 + (0.0f - num10) * lerp_value * 2.0f;
            spinning = to_rotation_vector2(num11);
            spinning.y *= (float)sin((double)((float)proj->identity * 2.3f)) * 0.5f;
            spinning = vec_rotated_by(spinning, (double)num9);
            num12 = vec_len(d) / 2.0f;
            center2 = vec_lerp(vector, center, 0.5f);
            center2.x += spinning.x * num12;
            center2.y += spinning.y * num12;
            set_center(proj, center2);
            vector2 = to_rotation_vector2(wrap_angle(num9 + num11 + 0.0f));
            vector2.x *= 10.0f;
            vector2.y *= 10.0f;
            proj->velocity = vector2;
            proj->position.x -= proj->velocity.x;
            proj->position.y -= proj->velocity.y;
        }

        if (proj->ai[0] == 0.0f) {
            int32_t num13;
            rc = try_attacking_npcs(sim, proj, 0, &num13);
            if (rc != TR_TICK_OK)
                return rc;
            if (num13 != -1) {
                proj->ai[0] = (float)num;
                proj->ai[1] = (float)num13;
                start_attack(proj);
                proj->net_update = 1;
                return TR_TICK_OK;
            }
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_156(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t frames;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 156 has no sim");
    if (!tr_projectile_style156_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 156 type=%d Projectile.cs 36137",
                                (int)proj->type);
    }
    if (proj->type == 946) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_156 type 946 Projectile.cs 36166");
    }

    pl = owner_player(sim, proj);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_156 owner=%d Projectile.cs 36140",
                                (int)proj->owner);

    /* Projectile.cs 36143-36164. Type 755 keepalive, light, frames. */
    if (pl->dead)
        pl->bats_of_light = 0;
    if (pl->bats_of_light)
        proj->time_left = 2;
    /* DelegateMethods.CastLightOpen -> Lighting.AddLight. Presentation. */

    frames = 0;
    if (proj->type >= 0 && proj->type < 1022)
        frames = sim->world.proj_frames[proj->type];
    proj->frame_counter++;
    if (proj->frame_counter >= 6) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame >= frames - 1)
            proj->frame = 0;
    }

    {
        int32_t num2 = pl->direction;
        if (proj->velocity.x != 0.0f) {
            if (proj->velocity.x < 0.0f)
                num2 = -1;
            else if (proj->velocity.x > 0.0f)
                num2 = 1;
            else
                num2 = 0;
        }
        proj->sprite_direction = num2;
    }

    /* _ai156_blacklistedTargets.Clear then Think. The list stays empty. */
    return think_755(sim, proj);
}
