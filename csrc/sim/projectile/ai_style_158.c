/* Exact port of Projectile.AI_158_BabyBird (ProjAIStyleID.Finch).
 * Oracle: Projectile.cs 28708-28709 dispatch, body 34706-34847, home
 * location 34849-34887, Minion_FindTargetInRange 34889-34916,
 * AI_GetMyGroupIndexAndFillBlackList 36490-36503.
 * Census ai_styles.json projectile style=158 types 759 (Baby Finch).
 * Unknown types fail closed. No Main.rand draws in this body. Dust,
 * light, and sound are absent; presentation stays skipped under
 * Main.dedServ. Mount.Active is an unflattened class reference; the
 * type-52 headgear offset is skipped on the unmounted scenario player.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>
#include <string.h>

static const int32_t k_style158_types[] = { 759 };

int tr_projectile_style158_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style158_types) / sizeof(k_style158_types[0]); i++) {
        if (k_style158_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_player_t *owner_player(tr_tick_sim_t *sim,
                                      const tr_tick_projectile_t *proj)
{
    int32_t owner;
    if (!sim || !proj)
        return NULL;
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[owner];
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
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

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    /* Entity.Center. Entity.cs 75-78. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-80. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static float vec_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static int fsign(float x)
{
    /* Math.Sign(float). */
    if (x < 0.0f)
        return -1;
    if (x > 0.0f)
        return 1;
    return 0;
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* Vector2.Normalize. FNA Vector2.cs 712-717. */
    float val;
    tr_tick_vec2_t o;
    val = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    o.x = v.x * val;
    o.y = v.y * val;
    return o;
}

static tr_tick_vec2_t vec_lerp(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    /* Vector2.Lerp via MathHelper.Lerp. FNA Vector2.cs 555-560,
     * MathHelper.cs 235-238. */
    tr_tick_vec2_t o;
    o.x = a.x + (b.x - a.x) * t;
    o.y = a.y + (b.y - a.y) * t;
    return o;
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

static float math_helper_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 235-238. */
    return a + (b - a) * t;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73495. ignoreDontTakeDamage false. */
    if (npc->active && npc->chaseable && npc->life_max > 5
        && !npc->dont_take_damage && !npc->friendly)
        return !npc->immortal ? 1 : 0;
    return 0;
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

static int solid_collision(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                           int32_t w, int32_t h)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t p;
    fill_ctx(sim, &ctx);
    p.x = pos.x;
    p.y = pos.y;
    return tr_collision_solid_collision(&ctx, p, w, h);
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
     * skipIfCannotHitWithOwnBody is false; customEliminationCheck is null. */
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

static int group_index(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                       int32_t *index)
{
    /* AI_GetMyGroupIndexAndFillBlackList. Projectile.cs 36490-36503.
     * The blacklist list is cleared by the caller and never written. */
    int32_t i;
    int32_t frames;

    *index = 0;
    if (proj->type < 0 || proj->type >= 1022)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_158 projFrames type Projectile.cs 36497");
    frames = sim->world.proj_frames[proj->type];
    for (i = 0; i < TR_TICK_CS_MAX_PROJECTILES; i++) {
        const tr_tick_projectile_t *other;
        if (i >= sim->projectile_count)
            continue;
        other = &sim->projectiles[i];
        if (!other->active || other->owner != proj->owner
            || other->type != proj->type)
            continue;
        if (other->type == 759 && other->frame != frames - 1)
            continue;
        if (proj->who_am_i > i)
            (*index)++;
    }
    return TR_TICK_OK;
}

static int rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                  tr_tick_vec2_t pos, tr_tick_vec2_t *out)
{
    /* Player.RotatedRelativePoint(pos, reverseRotation: false,
     * addGfxOffY: true). Player.cs 2941-2964. */
    float num;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t vector2;
    int32_t num2;
    float c;
    float s;
    float dx;
    float dy;

    if (pl->sleeping.is_sleeping)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sleeping Player.cs 2944");
    if (pl->sitting.is_sitting)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sitting Player.cs 2959");
    if (pl->full_rotation != 0.0f) {
        /* A rotating mount takes the general path (item_check.c). */
        float fx = pos.x;
        float fy = pos.y;
        int rc2 = tr_player_rotated_relative_point(sim, pl, &fx, &fy, 1);

        if (rc2 != TR_TICK_OK)
            return rc2;
        out->x = fx;
        out->y = fy;
        return TR_TICK_OK;
    }
    if (pl->portable_stool_info.is_in_use)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint stool Player.cs 2244");

    num = pl->full_rotation;
    vector.x = pl->position.x + (float)(pl->width / 2);
    vector.y = pl->position.y + (float)pl->height + pl->gfx_off_y;
    /* mount.PlayerOffset is 0 while unmounted. Player.cs 2948. */
    num2 = 4;
    c = (float)cos((double)num);
    s = (float)sin((double)num);
    vector2.x = 0.0f * c - (float)num2 * s;
    vector2.y = -(float)num2 + (0.0f * s + (float)num2 * c);
    pos.y += pl->gfx_off_y;
    dx = pos.x - vector.x;
    dy = pos.y - vector.y;
    out->x = vector.x + (dx * c - dy * s) + vector2.x;
    out->y = vector.y + (dx * s + dy * c) + vector2.y;
    return TR_TICK_OK;
}

static int get_home_location(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                             int32_t stacked_index, tr_tick_vec2_t *out);

int tr_projectile_ai158_home_location(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                      int32_t stacked_index, tr_tick_vec2_t *out)
{
    return get_home_location(sim, pl, stacked_index, out);
}

static int get_home_location(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                             int32_t stacked_index, tr_tick_vec2_t *out)
{
    /* Projectile.AI_158_GetHomeLocation. Projectile.cs 34849-34887. */
    int32_t num;
    int32_t idx;
    int32_t rem;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t mounted;
    tr_tick_vec2_t vector3;
    int rc;

    vector3.x = 0.0f;
    vector3.y = 0.0f;

    num = pl->body_frame.h;
    if (num == 0)
        num = 1;
    idx = pl->body_frame.y / num;
    if (idx < 0 || idx >= 20)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OffsetsPlayerHeadgear index Projectile.cs 34855");
    vector = sim->world.offsets_player_headgear[idx];
    vector.y -= 2.0f;
    /* master.mount.Active && Type == 52. Mount is an unflattened class
     * reference. Unmounted scenario players skip the type-52 offset. */

    rem = stacked_index % 6;
    if (rem == 1) {
        vector.x += (float)(pl->direction * 8);
        vector.y += pl->grav_dir * -2.0f;
    } else if (rem == 2) {
        vector.x += (float)(pl->direction * -10);
        vector.y += pl->grav_dir * -2.0f;
    } else if (rem == 4) {
        vector.x += (float)(pl->direction * 10);
        vector.y += pl->grav_dir * -10.0f;
    } else if (rem == 5) {
        vector.x += (float)(pl->direction * -12);
        vector.y += pl->grav_dir * -10.0f;
    } else if (rem == 3) {
        vector.y += pl->grav_dir * -10.0f;
    }
    vector.y += (pl->grav_dir * -16.0f) * (float)(stacked_index / 6);

    /* HeightOffsetHitboxCenter is 0 without a mount or stool. Player.cs 2239. */
    mounted.x = pl->position.x + (float)(pl->width / 2);
    mounted.y = pl->position.y + 21.0f;
    rc = rotated_relative_point(sim, pl, mounted, &vector3);
    if (rc != TR_TICK_OK)
        return rc;
    /* Utils.Floor: (int) cast, not Math.Floor. Utils.cs 990-994. */
    out->x = (float)tr_f32_to_i32(vector3.x + 0.0f + vector.x);
    out->y = (float)tr_f32_to_i32(vector3.y + pl->grav_dir * -21.0f + vector.y);
    return TR_TICK_OK;
}

static void apply_separation(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             float push, float span)
{
    int32_t i;

    for (i = 0; i < TR_TICK_CS_MAX_PROJECTILES; i++) {
        const tr_tick_projectile_t *other;
        float ax;
        float ay;
        if (i == proj->who_am_i)
            continue;
        if (i >= sim->projectile_count)
            continue;
        other = &sim->projectiles[i];
        if (!other->active || other->owner != proj->owner
            || other->type != proj->type)
            continue;
        ax = proj->position.x - other->position.x;
        if (ax < 0.0f)
            ax = -ax;
        ay = proj->position.y - other->position.y;
        if (ay < 0.0f)
            ay = -ay;
        if (ax + ay >= span)
            continue;
        if (proj->position.x < other->position.x)
            proj->velocity.x -= push;
        else
            proj->velocity.x += push;
        if (proj->position.y < other->position.y)
            proj->velocity.y -= push;
        else
            proj->velocity.y += push;
    }
}

static void face_velocity(tr_tick_projectile_t *proj, float rot_scale)
{
    proj->rotation = proj->velocity.x * rot_scale;
    proj->direction = (proj->velocity.x > 0.0f) ? 1 : -1;
    proj->sprite_direction = (proj->velocity.x > 0.0f) ? 1 : -1;
}

static int attack_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                     const tr_tick_npc_t *npc)
{
    /* Projectile.cs 34735-34782. */
    float num = 6.0f;
    float num2 = 8.0f;
    float num4 = 150.0f;
    float num5;
    tr_tick_vec2_t pc;
    tr_tick_vec2_t nc;
    int32_t rx;
    int32_t ry;
    int32_t nx;
    int32_t ny;
    float len;

    if (!solid_collision(sim, proj->position, proj->width, proj->height))
        proj->tile_collide = 1;

    pc = entity_center(proj->position, proj->width, proj->height);
    nc = entity_center(npc->position, npc->width, npc->height);
    num5 = vec_dist(pc, nc);
    rx = tr_f32_to_i32(proj->position.x);
    ry = tr_f32_to_i32(proj->position.y);
    nx = tr_f32_to_i32(npc->position.x);
    ny = tr_f32_to_i32(npc->position.y);
    if (rx < nx + npc->width && nx < rx + proj->width
        && ry < ny + npc->height && ny < ry + proj->height) {
        float ax;
        float ay;
        proj->tile_collide = 0;
        ax = proj->velocity.x;
        if (ax < 0.0f)
            ax = -ax;
        ay = proj->velocity.y;
        if (ay < 0.0f)
            ay = -ay;
        if (ax + ay < num2) {
            proj->velocity.x *= 1.1f;
            proj->velocity.y *= 1.1f;
        }
        len = vec_len(proj->velocity);
        if (len > num2) {
            float s = num2 / len;
            proj->velocity.x *= s;
            proj->velocity.y *= s;
        }
    } else if (num5 > num4) {
        tr_tick_vec2_t delta;
        tr_tick_vec2_t dir;
        tr_tick_vec2_t scaled;
        delta.x = nc.x - pc.x;
        delta.y = nc.y - pc.y;
        dir = vec_normalize(delta);
        scaled.x = dir.x * num;
        scaled.y = dir.y * num;
        proj->velocity = vec_lerp(proj->velocity, scaled, 0.15f);
    } else {
        tr_tick_vec2_t delta;
        tr_tick_vec2_t dir;
        proj->tile_collide = 0;
        delta.x = nc.x - pc.x;
        delta.y = nc.y - pc.y;
        dir = vec_normalize(delta);
        proj->velocity.x += (float)fsign(dir.x) * 0.35f;
        proj->velocity.y += (float)fsign(dir.y) * 0.35f;
        len = vec_len(proj->velocity);
        if (len > num2) {
            float s = num2 / len;
            proj->velocity.x *= s;
            proj->velocity.y *= s;
        }
    }

    apply_separation(sim, proj, 0.025f, (float)(proj->width * 3));
    face_velocity(proj, 0.1f);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_158(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t attack_target;
    int rc;
    float num;
    int32_t frames;
    int32_t index;
    tr_tick_vec2_t home;
    tr_tick_vec2_t pc;
    float num8;
    int flag;

    home.x = 0.0f;
    home.y = 0.0f;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_158 missing sim");
    if (!tr_projectile_style158_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_158 type=%d Projectile.cs 34709",
                                (int)proj->type);
    pl = owner_player(sim, proj);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_158 owner=%d Projectile.cs 34708",
                                (int)proj->owner);
    if (proj->type < 0 || proj->type >= 1022)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_158 projFrames type Projectile.cs 34718");
    frames = sim->world.proj_frames[proj->type];

    /* Projectile.cs 34709-34720. */
    if (pl->dead)
        pl->baby_bird = 0;
    if (pl->baby_bird)
        proj->time_left = 2;
    proj->frame_counter++;
    if (proj->frame_counter >= 6) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame >= frames - 1)
            proj->frame = 0;
    }

    num = 6.0f;
    attack_target = -1;
    rc = minion_find_target(sim, proj, pl, 800, &attack_target);
    if (rc != TR_TICK_OK)
        return rc;
    if (attack_target != -1) {
        const tr_tick_npc_t *n;
        tr_tick_vec2_t plc;
        tr_tick_vec2_t nc;
        if (attack_target < 0 || attack_target >= sim->npc_count)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_158 attackTarget=%d Projectile.cs 34730",
                                    (int)attack_target);
        n = &sim->npcs[attack_target];
        plc = entity_center(pl->position, pl->width, pl->height);
        nc = entity_center(n->position, n->width, n->height);
        if (vec_dist(plc, nc) > 800.0f)
            attack_target = -1;
    }

    if (attack_target != -1) {
        const tr_tick_npc_t *n;
        if (attack_target < 0 || attack_target >= sim->npc_count)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_158 attackTarget=%d Projectile.cs 34739",
                                    (int)attack_target);
        n = &sim->npcs[attack_target];
        return attack_ai(sim, proj, n);
    }

    /* Projectile.cs 34785-34846. */
    proj->tile_collide = 0;
    rc = group_index(sim, proj, &index);
    if (rc != TR_TICK_OK)
        return rc;
    proj->local_ai[0] = (float)index;
    rc = get_home_location(sim, pl, index, &home);
    if (rc != TR_TICK_OK)
        return rc;
    pc = entity_center(proj->position, proj->width, proj->height);
    num8 = vec_dist(pc, home);
    flag = (pl->grav_dir > 0.0f && pl->full_rotation == 0.0f
            && pl->head_rotation == 0.0f) ? 1 : 0;

    if (num8 > 2000.0f) {
        set_center(proj, home.x, home.y);
        proj->frame = frames - 1;
        proj->frame_counter = 0;
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        proj->direction = pl->direction;
        proj->sprite_direction = pl->direction;
        proj->rotation = 0.0f;
    } else if (num8 > 40.0f) {
        float num9 = num + num8 * 0.006f;
        tr_tick_vec2_t delta;
        tr_tick_vec2_t vector4;
        tr_tick_vec2_t scaled;
        float len;
        float lerp;
        delta.x = home.x - pc.x;
        delta.y = home.y - pc.y;
        vector4 = vec_normalize(delta);
        lerp = math_helper_lerp(1.0f, 5.0f,
                                get_lerp_value(40.0f, 800.0f, num8, 1));
        vector4.x *= lerp;
        vector4.y *= lerp;
        scaled.x = vector4.x * num9;
        scaled.y = vector4.y * num9;
        proj->velocity = vec_lerp(proj->velocity, scaled, 0.025f);
        len = vec_len(proj->velocity);
        if (len > num9) {
            float s = num9 / len;
            proj->velocity.x *= s;
            proj->velocity.y *= s;
        }
        apply_separation(sim, proj, 0.05f, (float)proj->width);
        face_velocity(proj, 0.04f);
    } else if (num8 > 8.0f + vec_len(pl->velocity)) {
        tr_tick_vec2_t delta;
        tr_tick_vec2_t dir;
        float len;
        delta.x = home.x - pc.x;
        delta.y = home.y - pc.y;
        dir = vec_normalize(delta);
        proj->velocity.x += (float)fsign(dir.x) * 0.05f;
        proj->velocity.y += (float)fsign(dir.y) * 0.05f;
        len = vec_len(proj->velocity);
        if (len > num) {
            float s = num / len;
            proj->velocity.x *= s;
            proj->velocity.y *= s;
        }
        face_velocity(proj, 0.1f);
    } else if (flag) {
        set_center(proj, home.x, home.y);
        proj->frame = frames - 1;
        proj->frame_counter = 0;
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        proj->direction = pl->direction;
        proj->sprite_direction = pl->direction;
        proj->rotation = 0.0f;
    }
    return TR_TICK_OK;
}
