/* Exact port of Projectile.AI_121_StardustDragon.
 * Oracle: Projectile.cs 27142-27143 dispatch, body 30196-30418.
 * Census types: 625 head, 626 body, 627 body, 628 tail.
 *
 * Dust.NewDust screen-culls before its own RNG (Dust.cs 161-165); writes after
 * a culled call land on Main.dust[6000]. Main.rand.Next(30) at 30218 still
 * runs. Lighting and sound are skipped under Main.dedServ. Unknown types
 * fail closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style121_types[] = { 625, 626, 627, 628 };

int tr_projectile_style121_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style121_types) / sizeof(k_style121_types[0]); i++) {
        if (k_style121_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    return (float)3.14159265358979323846;
}

static float k_two_pi(void)
{
    return (float)(3.14159265358979323846 * 2.0);
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static tr_tick_vec2_t vec_sub(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    tr_tick_vec2_t o;
    o.x = a.x - b.x;
    o.y = a.y - b.y;
    return o;
}

static tr_tick_vec2_t vec_add(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    tr_tick_vec2_t o;
    o.x = a.x + b.x;
    o.y = a.y + b.y;
    return o;
}

static tr_tick_vec2_t vec_scale(tr_tick_vec2_t v, float s)
{
    tr_tick_vec2_t o;
    o.x = v.x * s;
    o.y = v.y * s;
    return o;
}

static int vec_eq_zero(tr_tick_vec2_t v)
{
    return v.x == 0.0f && v.y == 0.0f;
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* FNA Vector2.Normalize. */
    float n;
    tr_tick_vec2_t o;

    n = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    o.x = v.x * n;
    o.y = v.y * n;
    return o;
}

static float vec_dot(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    return a.x * b.x + a.y * b.y;
}

static float vec_to_rot(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center defaults to Zero. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = p.x * c - p.y * s;
    r.y = p.x * s + p.y * c;
    return r;
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    if (angle > -k_pi() && angle <= k_pi())
        return angle;
    angle = fmodf(angle, k_two_pi());
    if (angle <= -k_pi())
        return angle + k_two_pi();
    if (angle > k_pi())
        return angle - k_two_pi();
    return angle;
}

static float clampf(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int32_t fsign(float x)
{
    /* System.Math.Sign(float). */
    if (x < 0.0f)
        return -1;
    if (x > 0.0f)
        return 1;
    return 0;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static void set_entity_center(tr_tick_vec2_t *pos, int32_t w, int32_t h,
                              tr_tick_vec2_t c)
{
    pos->x = c.x - (float)(w / 2);
    pos->y = c.y - (float)(h / 2);
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    return entity_center(proj->position, proj->width, proj->height);
}

static tr_tick_vec2_t player_center(const tr_tick_player_t *pl)
{
    return entity_center(pl->position, pl->width, pl->height);
}

static tr_tick_vec2_t npc_center(const tr_tick_npc_t *npc)
{
    return entity_center(npc->position, npc->width, npc->height);
}

static float entity_distance(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    return vec_len(vec_sub(a, b));
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage)
        return 0;
    if (npc->friendly)
        return 0;
    return !npc->immortal;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any NewDust RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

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

static int dummy_set_bool(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f;
    if (!obj)
        return 0;
    f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v;
    return 0;
}

static int dummy_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f;
    if (!obj)
        return 0;
    f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int dummy_get_pos(tr_ck_value_t *obj, tr_tick_vec2_t *out)
{
    tr_ck_value_t *f;
    if (!obj)
        return -1;
    f = ck_obj_field(obj, "position");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    out->x = f->u.vec2.x;
    out->y = f->u.vec2.y;
    return 0;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. OOB catch is false. */
    const tr_world_t *w;
    uint16_t t;
    uint32_t bits;

    if (!sim || !sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if (!tr_tile_sets_main_tile_solid((int32_t)t)
        || tr_tile_sets_main_tile_solid_top((int32_t)t))
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if (((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static int32_t to_tile_coord(float v)
{
    /* Utils.ToTileCoordinates. Utils.cs 1035. (int)v >> 4. */
    return tr_f32_to_i32(v) >> 4;
}

static int culled_dust(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t line)
{
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %d",
                                (int)line);
    }
    return TR_TICK_OK;
}

static int dust_alpha_pair(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           int32_t line)
{
    int i;
    int rc;
    tr_ck_value_t *slot;

    /* Projectile.cs 30327-30331 and 30387-30391. Two culled NewDust writes. */
    for (i = 0; i < 2; i++) {
        rc = culled_dust(sim, proj->position, line);
        if (rc != TR_TICK_OK)
            return rc;
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        if (dummy_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs %d",
                                    (int)line);
        if (dummy_set_bool(slot, "noLight", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noLight Projectile.cs %d",
                                    (int)line);
    }
    return TR_TICK_OK;
}

static int dust_keepalive(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    tr_ck_value_t *slot;
    tr_tick_vec2_t dpos;
    int32_t tx;
    int32_t ty;

    /* Projectile.cs 30218-30225. Next(30) always; NewDust only on 0. */
    if (tr_rng_next_max(&sim->main_rand, 30, 30218u) != 0)
        return TR_TICK_OK;
    rc = culled_dust(sim, proj->position, 30219);
    if (rc != TR_TICK_OK)
        return rc;
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    if (dummy_set_bool(slot, "noGravity", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Projectile.cs 30220");
    if (dummy_set_f32(slot, "fadeIn", 2.0f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].fadeIn Projectile.cs 30221");
    if (dummy_get_pos(slot, &dpos) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].position Projectile.cs 30222");
    tx = to_tile_coord(dpos.x);
    ty = to_tile_coord(dpos.y);
    if (tr_worldgen_in_world(tx, ty, 5, sim->world.max_tiles_x,
                             sim->world.max_tiles_y)
        && solid_tile(sim, tx, ty)) {
        if (dummy_set_bool(slot, "noLight", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noLight Projectile.cs 30224");
    }
    return TR_TICK_OK;
}

static int32_t get_by_uuid(const tr_tick_sim_t *sim, int32_t owner, int32_t uuid)
{
    /* Projectile.GetByUUID. Projectile.cs 16364-16373. */
    int32_t num;

    if (uuid < 0 || uuid >= 1000 || owner < 0 || owner >= 255)
        return -1;
    num = sim->world.projectile_identity[owner][uuid];
    if (num >= 0 && num < TR_TICK_SIM_PROJECTILE_CAP
        && num < sim->projectile_count && sim->projectiles[num].active)
        return num;
    return -1;
}

static int proj_index_in_range(int32_t idx)
{
    /* Utils.IndexInRange. (uint)index < Main.projectile.Length (1001). */
    return (uint32_t)idx < 1001u;
}

static int head_seek(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                     const tr_tick_player_t *player)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t self;
    float num4;
    float num5;
    int32_t num6;
    int32_t i;
    int32_t n;
    int32_t owner;
    int32_t t;

    /* Projectile.cs 30229-30313. */
    center = player_center(player);
    num4 = 700.0f;
    num5 = 1000.0f;
    num6 = -1;
    self = proj_center(proj);
    if (entity_distance(self, center) > 2000.0f) {
        set_entity_center(&proj->position, proj->width, proj->height, center);
        proj->net_update = 1;
        self = proj_center(proj);
    }

    owner = proj->owner;
    if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP) {
        t = sim->players[owner].minion_attack_target_npc;
        if (t >= 0) {
            if (t >= 200)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented MinionAttackTargetNPC %d Projectile.cs 30239",
                                        (int)t);
            if (t < sim->npc_count) {
                const tr_tick_npc_t *tgt = &sim->npcs[t];
                if (npc_can_be_chased(tgt)) {
                    float num7 = entity_distance(self, npc_center(tgt));
                    if (num7 < num4 * 2.0f)
                        num6 = t;
                }
            }
        }
    }

    if (num6 < 0) {
        n = sim->npc_count;
        if (n > 200)
            n = 200;
        for (i = 0; i < 200; i++) {
            const tr_tick_npc_t *npc;
            if (i >= n)
                continue;
            npc = &sim->npcs[i];
            if (npc_can_be_chased(npc)
                && entity_distance(center, npc_center(npc)) < num5) {
                float num8 = entity_distance(self, npc_center(npc));
                if (num8 < num4)
                    num6 = i;
            }
        }
    }

    if (num6 != -1) {
        const tr_tick_npc_t *nPC2;
        tr_tick_vec2_t vector;
        float num9;
        float size_len;
        float num10;

        if (num6 < 0 || num6 >= sim->npc_count)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "stardust dragon target %d Projectile.cs 30266",
                                    (int)num6);
        nPC2 = &sim->npcs[num6];
        self = proj_center(proj);
        vector = vec_sub(npc_center(nPC2), self);
        num9 = 0.4f;
        if (vec_len(vector) < 600.0f)
            num9 = 0.6f;
        if (vec_len(vector) < 300.0f)
            num9 = 0.8f;
        {
            tr_tick_vec2_t sz;
            sz.x = (float)nPC2->width;
            sz.y = (float)nPC2->height;
            size_len = vec_len(sz);
        }
        if (vec_len(vector) > size_len * 0.75f) {
            proj->velocity = vec_add(proj->velocity,
                                     vec_scale(vec_normalize(vector),
                                               num9 * 1.5f));
            if (vec_dot(proj->velocity, vector) < 0.25f)
                proj->velocity = vec_scale(proj->velocity, 0.8f);
        }
        num10 = 30.0f;
        if (vec_len(proj->velocity) > num10)
            proj->velocity = vec_scale(vec_normalize(proj->velocity), num10);
    } else {
        float num11;
        tr_tick_vec2_t vector2;
        float num12;

        num11 = 0.2f;
        self = proj_center(proj);
        vector2 = vec_sub(center, self);
        if (vec_len(vector2) < 200.0f)
            num11 = 0.12f;
        if (vec_len(vector2) < 140.0f)
            num11 = 0.06f;
        if (vec_len(vector2) > 100.0f) {
            if (fabsf(center.x - self.x) > 20.0f)
                proj->velocity.x += num11 * (float)fsign(center.x - self.x);
            if (fabsf(center.y - self.y) > 10.0f)
                proj->velocity.y += num11 * (float)fsign(center.y - self.y);
        } else if (vec_len(proj->velocity) > 2.0f) {
            proj->velocity = vec_scale(proj->velocity, 0.96f);
        }
        if (fabsf(proj->velocity.y) < 1.0f)
            proj->velocity.y -= 0.1f;
        num12 = 15.0f;
        if (vec_len(proj->velocity) > num12)
            proj->velocity = vec_scale(vec_normalize(proj->velocity), num12);
    }
    return TR_TICK_OK;
}

static int body_follow(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                       int32_t num2, int *returned)
{
    int flag2;
    tr_tick_vec2_t vector3;
    float num16;
    float num17;
    float num18;
    int32_t by_uuid;
    int32_t k;
    int32_t n;
    int rc;

    /* Projectile.cs 30339-30414. */
    *returned = 0;
    flag2 = 0;
    vector3.x = 0.0f;
    vector3.y = 0.0f;
    num16 = 0.0f;
    num17 = 0.0f;
    num18 = 1.0f;
    if (proj->ai[1] == 1.0f) {
        proj->ai[1] = 0.0f;
        proj->net_update = 1;
    }

    by_uuid = get_by_uuid(sim, proj->owner, tr_f32_to_i32(proj->ai[0]));
    if (proj_index_in_range(by_uuid) && by_uuid >= 0
        && by_uuid < sim->projectile_count
        && by_uuid < TR_TICK_SIM_PROJECTILE_CAP) {
        tr_tick_projectile_t *parent = &sim->projectiles[by_uuid];
        if (parent->active && (parent->type == 625 || parent->type == 626
                               || parent->type == 627)) {
            flag2 = 1;
            vector3 = proj_center(parent);
            num16 = parent->rotation;
            num18 = clampf(parent->scale, 0.0f, 50.0f);
            num17 = 16.0f;
            parent->local_ai[0] = proj->local_ai[0] + 1.0f;
            if (parent->type != 625)
                parent->local_ai[1] = (float)proj->who_am_i;
            if (proj->owner == sim->world.my_player && proj->type == 628
                && parent->type == 625) {
                rc = tr_projectile_kill(sim, parent);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                *returned = 1;
                return TR_TICK_OK;
            }
        }
    }

    if (!flag2) {
        n = sim->projectile_count;
        if (n > 1000)
            n = 1000;
        for (k = 0; k < 1000 && k < n; k++) {
            tr_tick_projectile_t *p2 = &sim->projectiles[k];
            if (p2->active && p2->owner == proj->owner
                && p2->type > 0 && p2->type < TR_PROJ_SETS_COUNT
                && tr_proj_sets_stardust_dragon(p2->type)
                && p2->local_ai[1] == proj->ai[0]) {
                proj->ai[0] = (float)p2->proj_u_uid;
                p2->local_ai[1] = (float)proj->who_am_i;
                proj->net_update = 1;
            }
        }
        *returned = 1;
        return TR_TICK_OK;
    }

    if (proj->alpha > 0) {
        rc = dust_alpha_pair(sim, proj, 30388);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->alpha -= 42;
    if (proj->alpha < 0)
        proj->alpha = 0;

    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    {
        tr_tick_vec2_t vector4 = vec_sub(vector3, proj_center(proj));
        if (num16 != proj->rotation) {
            float num20 = wrap_angle(num16 - proj->rotation);
            vector4 = vec_rotated_by(vector4, (double)(num20 * 0.1f));
        }
        proj->rotation = vec_to_rot(vector4) + k_pi() / 2.0f;
        {
            int32_t nw = tr_f32_to_i32((float)num2 * num18);
            proj->scale = num18;
            tr_projectile_resize(proj, nw, nw);
            if (!vec_eq_zero(vector4)) {
                tr_tick_vec2_t dest;
                dest = vec_sub(vector3,
                               vec_scale(vec_normalize(vector4),
                                         num17 * num18));
                set_entity_center(&proj->position, proj->width, proj->height,
                                  dest);
            }
        }
        proj->sprite_direction = (vector4.x > 0.0f) ? 1 : -1;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_121(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *player;
    int32_t owner;
    int is_head;
    int flag;
    int32_t num2;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 121 has no sim");
    if (!tr_projectile_style121_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 121 type=%d Projectile.cs 30196",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 121 owner=%d Projectile.cs 30198",
                                (int)owner);
    player = &sim->players[owner];

    /* Projectile.cs 30199-30200. */
    if (tr_f64_to_i32(sim->world.time_for_visual_effects) % 120 == 0)
        proj->net_update = 1;

    if (!player->active) {
        proj->active = 0;
        return TR_TICK_OK;
    }

    is_head = proj->type == 625;
    flag = proj->type == 625 || proj->type == 626 || proj->type == 627
        || proj->type == 628;
    num2 = 10;
    if (flag) {
        if (player->dead)
            player->stardust_dragon = 0;
        if (player->stardust_dragon)
            proj->time_left = 2;
        num2 = 30;
        rc = dust_keepalive(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (is_head) {
        int32_t num13;
        float num14;
        int32_t nw;

        rc = head_seek(sim, proj, player);
        if (rc != TR_TICK_OK)
            return rc;
        proj->rotation = vec_to_rot(proj->velocity) + k_pi() / 2.0f;
        num13 = proj->direction;
        proj->direction = (proj->velocity.x > 0.0f) ? 1 : -1;
        proj->sprite_direction = proj->direction;
        if (num13 != proj->direction)
            proj->net_update = 1;
        num14 = clampf(proj->local_ai[0], 0.0f, 50.0f);
        proj->scale = 1.0f + num14 * 0.01f;
        nw = tr_f32_to_i32((float)num2 * proj->scale);
        tr_projectile_resize(proj, nw, nw);
        if (proj->alpha > 0) {
            rc = dust_alpha_pair(sim, proj, 30329);
            if (rc != TR_TICK_OK)
                return rc;
            proj->alpha -= 42;
            if (proj->alpha < 0)
                proj->alpha = 0;
        }
    } else {
        int returned = 0;
        rc = body_follow(sim, proj, num2, &returned);
        if (rc != TR_TICK_OK)
            return rc;
        if (returned || !proj->active)
            return TR_TICK_OK;
    }

    /* Projectile.cs 30416-30417. */
    proj->position.x = clampf(proj->position.x, 160.0f,
                              (float)(sim->world.max_tiles_x * 16 - 160));
    proj->position.y = clampf(proj->position.y, 160.0f,
                              (float)(sim->world.max_tiles_y * 16 - 160));
    return TR_TICK_OK;
}
