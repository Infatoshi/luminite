/* Exact port of Projectile.AI_169_Smolstars (ProjAIStyleID.EnchantedDagger).
 * Oracle: Projectile.cs 28740-28742 dispatch and AI_169_Smolstars at
 * 32646-32768. Census ai_styles.json projectile style=169 type 864
 * (Enchanted Dagger / Smolstar). Unknown types fail closed.
 *
 * Bounce dust runs the real Dust.NewDust (off-screen the dummy 6000
 * takes the writes). PlaySound is
 * stubbed under the headless oracle. Lighting is absent from this body.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style169_types[] = { 864 };

static const float k_pi = (float)3.14159265358979323846;
static const float k_two_pi = (float)(3.14159265358979323846 * 2.0);

int tr_projectile_style169_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style169_types) / sizeof(k_style169_types[0]); i++) {
        if (k_style169_types[i] == type)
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
    /* Entity.Center. Entity.cs 76-77. Integer half-size. */
    return vec2(pos.x + (float)(w / 2), pos.y + (float)(h / 2));
}

static tr_tick_vec2_t entity_top(tr_tick_vec2_t pos, int32_t w)
{
    /* Entity.Top. Entity.cs 102-104. Integer half-width. */
    return vec2(pos.x + (float)(w / 2), pos.y);
}

static void set_center(tr_tick_projectile_t *p, tr_tick_vec2_t c)
{
    /* Entity.Center setter. Entity.cs 79-80. Integer half-size. */
    p->position.x = c.x - (float)(p->width / 2);
    p->position.y = c.y - (float)(p->height / 2);
}

static float vec_len(tr_tick_vec2_t v)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static float vec_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static int vec_zero(tr_tick_vec2_t v)
{
    return v.x == 0.0f && v.y == 0.0f;
}

static int vec_nan(tr_tick_vec2_t v)
{
    return v.x != v.x || v.y != v.y;
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v, tr_tick_vec2_t fallback)
{
    /* Vector2.SafeNormalize. FNA / Utils. Zero or NaN returns default. */
    float len;
    tr_tick_vec2_t o;
    if (vec_zero(v) || vec_nan(v))
        return fallback;
    len = vec_len(v);
    if (len == 0.0f || len != len)
        return fallback;
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    o.x = v.x * (1.0f / len);
    o.y = v.y * (1.0f / len);
    return o;
}

static float vec_to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center default is zero. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = 0.0f + (p.x * c - p.y * s); /* center (0, 0) + ...: -0 becomes +0 */
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
}

static tr_tick_vec2_t vec_floor(tr_tick_vec2_t v)
{
    /* Utils.Floor. Utils.cs 990-994. (int) cast, not Math.Floor. */
    v.x = (float)tr_f32_to_i32(v.x);
    v.y = (float)tr_f32_to_i32(v.y);
    return v;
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

static float angle_lerp(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1159. */
    float angle;
    float num;
    if (target < cur) {
        num = target + k_pi * 2.0f;
        if (num - cur > cur - target)
            angle = cur + (target - cur) * amount;
        else
            angle = cur + (num - cur) * amount;
    } else {
        if (!(target > cur))
            return cur;
        num = target - k_pi * 2.0f;
        if (target - cur > cur - num)
            angle = cur + (num - cur) * amount;
        else
            angle = cur + (target - cur) * amount;
    }
    return wrap_angle(angle);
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

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73495. ignoreDontTakeDamage is false. */
    if (npc->active && npc->chaseable && npc->life_max > 5
        && !npc->dont_take_damage && !npc->friendly)
        return !npc->immortal ? 1 : 0;
    return 0;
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

static int can_hit_with_melee_weapon(tr_tick_sim_t *sim,
                                     const tr_tick_projectile_t *proj,
                                     const tr_tick_player_t *pl,
                                     const tr_tick_npc_t *npc)
{
    /* Projectile.CanHitWithMeleeWeapon. Projectile.cs 10146-10154. */
    tr_tick_vec2_t pc;
    tr_tick_vec2_t nc;
    tr_tick_vec2_t plc;
    tr_tick_vec2_t a;
    tr_tick_vec2_t b;
    tr_tick_vec2_t d;

    pc = entity_center(proj->position, proj->width, proj->height);
    nc = entity_center(npc->position, npc->width, npc->height);
    plc = entity_center(pl->position, pl->width, pl->height);
    if (vec_dist(pc, nc) > proj->owner_hit_check_distance)
        return 0;
    a.x = plc.x + (float)(pl->direction * pl->width / 2);
    a.y = plc.y + pl->grav_dir * (float)(-pl->height) / 3.0f;
    b.x = nc.x;
    b.y = nc.y + (float)(-(npc->height / 3));
    if (can_hit(sim, pl->position, pl->width, pl->height,
                npc->position, npc->width, npc->height)
        || can_hit_line(sim, a, 0, 0, b, 0, 0)
        || can_hit_line(sim, a, 0, 0, nc, 0, 0))
        return 1;
    d.x = plc.x + (float)(pl->direction * pl->width / 2);
    d.y = plc.y;
    b.x = nc.x;
    b.y = nc.y + (float)(npc->height / 3);
    return can_hit_line(sim, d, 0, 0, b, 0, 0);
}

static int is_in_range(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                       const tr_tick_player_t *pl, const tr_tick_npc_t *npc,
                       float max_distance, float *my_distance,
                       float *player_distance, int *closer_is_me)
{
    /* Projectile.IsInRangeOfMeOrMyOwner. Projectile.cs 36120-36134. */
    tr_tick_vec2_t pc;
    tr_tick_vec2_t nc;
    tr_tick_vec2_t plc;
    int hit;
    float inf;

    inf = INFINITY;
    pc = entity_center(proj->position, proj->width, proj->height);
    nc = entity_center(npc->position, npc->width, npc->height);
    plc = entity_center(pl->position, pl->width, pl->height);
    *my_distance = vec_dist(nc, pc);
    if (*my_distance < max_distance) {
        hit = can_hit_with_own_body(sim, proj, npc);
        if (hit < 0)
            return hit;
        if (!hit)
            *my_distance = inf;
    }
    *player_distance = vec_dist(nc, plc);
    if (*player_distance < max_distance) {
        if (!can_hit_with_melee_weapon(sim, proj, pl, npc))
            *player_distance = inf;
    }
    *closer_is_me = *my_distance < *player_distance ? 1 : 0;
    if (*closer_is_me)
        return *my_distance <= max_distance ? 1 : 0;
    return *player_distance <= max_distance ? 1 : 0;
}

static int minion_find_target(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                              const tr_tick_player_t *pl, int start_attack_range,
                              int32_t *attack_target)
{
    /* Projectile.Minion_FindTargetInRange. Projectile.cs 34889-34916.
     * skipIfCannotHitWithOwnBody is false, customEliminationCheck is null. */
    float num;
    float num2;
    float num3;
    int32_t i;
    int32_t owner_target;
    int rc;
    float my_d;
    float pl_d;
    int closer;

    num = (float)start_attack_range;
    num2 = num;
    num3 = num;
    owner_target = pl->minion_attack_target_npc;
    if (owner_target >= 0 && owner_target < TR_TICK_CS_MAX_NPCS
        && owner_target < sim->npc_count) {
        const tr_tick_npc_t *n = &sim->npcs[owner_target];
        if (npc_can_be_chased(n)) {
            rc = is_in_range(sim, proj, pl, n, num, &my_d, &pl_d, &closer);
            if (rc < 0)
                return rc;
            if (rc) {
                *attack_target = n->who_am_i;
                return TR_TICK_OK;
            }
        }
    }
    if (*attack_target >= 0)
        return TR_TICK_OK;
    for (i = 0; i < TR_TICK_CS_MAX_NPCS; i++) {
        const tr_tick_npc_t *n;
        if (i >= sim->npc_count)
            break;
        n = &sim->npcs[i];
        if (!npc_can_be_chased(n))
            continue;
        rc = is_in_range(sim, proj, pl, n, num, &my_d, &pl_d, &closer);
        if (rc < 0)
            return rc;
        if (!rc)
            continue;
        /* skipIfCannotHitWithOwnBody is false, so the extra body check is
         * skipped. Projectile.cs 34904. */
        *attack_target = i;
        num = closer ? my_d : pl_d;
        if (num2 > my_d)
            num2 = my_d;
        if (num3 > pl_d)
            num3 = pl_d;
        num = num2 > num3 ? num2 : num3;
    }
    return TR_TICK_OK;
}

static void group_index(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                        int32_t *index, int32_t *total)
{
    /* AI_GetMyGroupIndexAndFillBlackList with blacklist null.
     * Projectile.cs 36490-36502. Type 759 frame filter is not this type. */
    int32_t i;
    int32_t cap;

    *index = 0;
    *total = 0;
    cap = sim->projectile_count;
    if (cap > TR_TICK_CS_MAX_PROJECTILES)
        cap = TR_TICK_CS_MAX_PROJECTILES;
    for (i = 0; i < 1000; i++) {
        const tr_tick_projectile_t *other;
        if (i >= cap)
            break;
        other = &sim->projectiles[i];
        if (other->active && other->owner == proj->owner
            && other->type == proj->type) {
            if (proj->who_am_i > i)
                (*index)++;
            (*total)++;
        }
    }
}

static tr_tick_vec2_t next_vec2_circular_edge(tr_tick_sim_t *sim, float hw,
                                              float hh, uint32_t site)
{
    /* Utils.NextVector2CircularEdge via NextVector2Unit. Utils.cs 762-765.
     * NextFloat is (float)NextDouble. */
    float ang;
    tr_tick_vec2_t u;
    tr_tick_vec2_t v;

    ang = (k_pi * 2.0f) * (float)tr_rng_next_double(&sim->main_rand, site);
    u.x = (float)cos((double)ang);
    u.y = (float)sin((double)ang);
    v.x = u.x * hw;
    v.y = u.y * hh;
    return v;
}

static int bounce_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 32701-32711. PlaySound is stubbed. Dust.NewDustDirect
     * (real NewDust; off-screen the dummy 6000 takes the writes). */
    int i;
    int rc;

    for (i = 0; i < 2; i++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 15, proj->old_velocity.x * 0.2f,
                             proj->old_velocity.y * 0.2f, 0, 0, 0, 0, 0, 1.4f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, 32704u) != 0) {
            rc = tr_npc_dust_scale_mul(sim, ds, 1.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.1f, 1.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int npc_index_in_range(tr_tick_sim_t *sim, int32_t idx)
{
    /* Main.npc.IndexInRange. Utils array helper: 0 <= idx < Length (201). */
    if (idx < 0 || idx >= 201)
        return 0;
    if (idx >= sim->npc_count || idx >= TR_TICK_CS_MAX_NPCS)
        return 0;
    return 1;
}

static void apply_minion_separation(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 32753-32767. */
    float num7 = 0.1f;
    float num8 = (float)(proj->width * 5);
    int32_t j;
    int32_t cap;

    cap = sim->projectile_count;
    if (cap > TR_TICK_CS_MAX_PROJECTILES)
        cap = TR_TICK_CS_MAX_PROJECTILES;
    for (j = 0; j < 1000; j++) {
        const tr_tick_projectile_t *other;
        float adx;
        float ady;
        if (j >= cap)
            break;
        other = &sim->projectiles[j];
        if (j == proj->who_am_i || !other->active || other->owner != proj->owner
            || other->type != proj->type)
            continue;
        adx = proj->position.x - other->position.x;
        if (adx < 0.0f)
            adx = -adx;
        ady = proj->position.y - other->position.y;
        if (ady < 0.0f)
            ady = -ady;
        if (adx + ady >= num8)
            continue;
        if (proj->position.x < other->position.x)
            proj->velocity.x -= num7;
        else
            proj->velocity.x += num7;
        if (proj->position.y < other->position.y)
            proj->velocity.y -= num7;
        else
            proj->velocity.y += num7;
    }
}

int tr_projectile_ai_style_169(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t unit_y;
    int32_t index;
    int32_t total;
    int rc;

    if (!tr_projectile_style169_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_169 type=%d Projectile.cs 32646",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_169 owner=%d Projectile.cs 32648",
                                (int)owner);
    }
    pl = &sim->players[owner];

    /* Projectile.cs 32650. player.Top + (0, -30). */
    vector = entity_top(pl->position, pl->width);
    vector.y += -30.0f;

    /* Projectile.cs 32649-32667. type == 864 is the only supported type. */
    if (pl->dead)
        pl->smolstar = 0;
    if (pl->smolstar)
        proj->time_left = 2;

    if (proj->ai[0] == 0.0f) {
        float num2;
        float num3;
        tr_tick_vec2_t vector2;
        tr_tick_vec2_t vector3;
        float ang;
        float gt;

        group_index(sim, proj, &index, &total);
        if (total < 1) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_169 empty group Projectile.cs 32659");
        }
        /* Projectile.cs 32660-32666. */
        num2 = k_pi * 2.0f / (float)total;
        num3 = (float)total * 0.66f;
        vector2.x = 30.0f / 5.0f * (float)(total - 1);
        vector2.y = 6.0f / 5.0f * (float)(total - 1);
        gt = sim->world.global_time_wrapped_hourly;
        ang = num2 * (float)index
            + fmodf(gt, num3) / num3 * (k_pi * 2.0f);
        unit_y = vec2(0.0f, 1.0f);
        vector3 = vec_rotated_by(unit_y, (double)ang);
        vector.x += vector3.x * vector2.x;
        vector.y += vector3.y * vector2.y;
        vector.y += pl->gfx_off_y;
        vector = vec_floor(vector);
    }

    if (proj->ai[0] == 0.0f) {
        tr_tick_vec2_t center;
        tr_tick_vec2_t vector4;
        float num4;
        float lerp_value;
        float len;
        int32_t attack_target;
        tr_tick_vec2_t unit_y_def;
        tr_tick_vec2_t nrm;
        float target_angle;

        center = entity_center(proj->position, proj->width, proj->height);
        vector4.x = vector.x - center.x;
        vector4.y = vector.y - center.y;
        num4 = 10.0f;
        len = vec_len(vector4);
        lerp_value = get_lerp_value(200.0f, 600.0f, len, 1);
        num4 += lerp_value * 30.0f;
        if (len >= 3000.0f)
            set_center(proj, vector);
        proj->velocity = vector4;
        len = vec_len(proj->velocity);
        if (len > num4) {
            proj->velocity.x *= num4 / len;
            proj->velocity.y *= num4 / len;
        }

        attack_target = -1;
        rc = minion_find_target(sim, proj, pl, 800, &attack_target);
        if (rc != TR_TICK_OK)
            return rc;
        if (attack_target != -1) {
            proj->ai[0] = 60.0f;
            proj->ai[1] = (float)attack_target;
            proj->net_update = 1;
        }

        unit_y_def = vec2(0.0f, 1.0f);
        nrm = vec_safe_norm(proj->velocity, unit_y_def);
        target_angle = vec_to_rotation(nrm) + k_pi / 2.0f;
        if (vec_len(vector4) < 40.0f)
            target_angle = vec_to_rotation(unit_y_def) + k_pi / 2.0f;
        proj->rotation = angle_lerp(proj->rotation, target_angle, 0.2f);
        return TR_TICK_OK;
    }

    if (proj->ai[0] == -1.0f) {
        if (proj->ai[1] == 0.0f) {
            tr_tick_vec2_t edge;
            rc = bounce_dust(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            edge = next_vec2_circular_edge(sim, 4.0f, 4.0f, 32713u);
            proj->velocity.x += edge.x;
            proj->velocity.y += edge.y;
        }
        proj->ai[1] += 1.0f;
        proj->rotation += proj->velocity.x * 0.1f + proj->velocity.y * 0.05f;
        proj->velocity.x *= 0.92f;
        proj->velocity.y *= 0.92f;
        if (proj->ai[1] >= 9.0f) {
            proj->ai[0] = 0.0f;
            proj->ai[1] = 0.0f;
        }
        return TR_TICK_OK;
    }

    {
        const tr_tick_npc_t *npc;
        int32_t num5;
        tr_tick_vec2_t plc;
        tr_tick_vec2_t nc;

        npc = NULL;
        num5 = tr_f32_to_i32(proj->ai[1]);
        if (npc_index_in_range(sim, num5)
            && npc_can_be_chased(&sim->npcs[num5]))
            npc = &sim->npcs[num5];

        if (npc == NULL) {
            proj->ai[0] = -1.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        } else {
            plc = entity_center(pl->position, pl->width, pl->height);
            nc = entity_center(npc->position, npc->width, npc->height);
            if (vec_dist(plc, nc) >= 900.0f) {
                proj->ai[0] = 0.0f;
                proj->ai[1] = 0.0f;
                proj->net_update = 1;
            } else {
                tr_tick_vec2_t vector5;
                tr_tick_vec2_t pc;
                float num6;
                float len;
                tr_tick_vec2_t unit_y_def;
                tr_tick_vec2_t nrm;
                float target_angle2;

                pc = entity_center(proj->position, proj->width, proj->height);
                vector5.x = nc.x - pc.x;
                vector5.y = nc.y - pc.y;
                num6 = 16.0f;
                proj->velocity = vector5;
                len = vec_len(proj->velocity);
                if (len > num6) {
                    proj->velocity.x *= num6 / len;
                    proj->velocity.y *= num6 / len;
                }
                unit_y_def = vec2(0.0f, 1.0f);
                nrm = vec_safe_norm(proj->velocity, unit_y_def);
                target_angle2 = vec_to_rotation(nrm) + k_pi / 2.0f;
                proj->rotation = angle_lerp(proj->rotation, target_angle2, 0.4f);
            }
        }
    }

    apply_minion_separation(sim, proj);
    return TR_TICK_OK;
}
