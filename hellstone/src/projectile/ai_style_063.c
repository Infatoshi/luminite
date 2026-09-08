/* Exact port of Projectile.VanillaAI aiStyle 63 (ProjAIStyleID.BabySpider).
 * Oracle: Projectile.cs 22235-22310 inline body, OnTileCollide 14460-14466,
 * Kill dust 54691-54699. Census ai_styles.json projectile style=63 type 379.
 *
 * Supported type: 379 Baby Spider. Unknown types fail closed. Dust.NewDust
 * screen-culls before RNG; PlaySound is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style63_types[] = { 379 };

int tr_projectile_style63_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style63_types) / sizeof(k_style63_types[0]); i++) {
        if (k_style63_types[i] == type)
            return 1;
    }
    return 0;
}

static int fsign(float x)
{
    /* System.Math.Sign(float). Projectile.cs 22275 / 22304. */
    if (x > 0.0f)
        return 1;
    if (x < 0.0f)
        return -1;
    return 0;
}

static float vec_distance(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    float dx;
    float dy;

    /* Vector2.Distance. Microsoft.Xna.Framework.Vector2. */
    dx = a.x - b.x;
    dy = a.y - b.y;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t position, int32_t width,
                                    int32_t height)
{
    tr_tick_vec2_t c;

    /* Entity.Center. Entity.cs 75-78. width/2 and height/2 are int divide. */
    c.x = position.x + (float)(width / 2);
    c.y = position.y + (float)(height / 2);
    return c;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. attacker unused,
     * ignoreDontTakeDamage false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage)
        return 0;
    if (npc->friendly)
        return 0;
    return !npc->immortal;
}

static int style63_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                               const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;

    /* Collision.CanHit(position, width, height, npc.position, ...).
     * Projectile.cs 22248. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq,
                                proj->position.x, proj->position.y,
                                proj->width, proj->height,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height);
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_actuated(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTUATED) != 0;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    return tile_active(w, x, y) && !tile_actuated(w, x, y);
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (int)((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_SLOPE_MASK)
                 >> TR_STATE_SLOPE_SHIFT);
}

static int tile_top_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s = tile_slope(w, x, y);
    return s == 1 || s == 2;
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid[type] != 0;
}

static int main_tile_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid_top[type] != 0;
}

/* Collision.StepUp gravDir=1, holdsMatching=false, specialChecksMode=0.
 * Collision.cs 2588-2684. Style 63 passes a throwaway stepSpeed (num534)
 * and persists gfxOffY. Projectile.cs 22283-22284. */
static int collision_step_up(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t num;
    tr_tick_vec2_t vector;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int flag;
    int flag2;
    int flag3;
    int flag4;
    int32_t j;
    int32_t i;
    int32_t t;
    int32_t t2;
    int s;
    float cx;
    float num5;
    float num6;
    float step_speed;

    step_speed = 0.0f;
    if (proj->velocity.x < 0.0f)
        num = -1;
    else if (proj->velocity.x > 0.0f)
        num = 1;
    else
        num = 0;
    vector = proj->position;
    vector.x += proj->velocity.x;
    num2 = tr_f32_to_i32((vector.x + (float)(proj->width / 2)
                          + (float)((proj->width / 2 + 1) * num)) / 16.0f);
    num3 = tr_f32_to_i32((vector.y + (float)proj->height - 1.0f) / 16.0f);
    num4 = proj->height / 16 + ((proj->height % 16 != 0) ? 1 : 0);
    flag = 1;
    flag2 = 1;
    if (!tr_worldgen_in_world(num2, num3, 0, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return TR_TICK_OK;
    for (i = 1; i < num4 + 2; i++) {
        if (!tr_worldgen_in_world(num2, num3 - i, 0, sim->world.max_tiles_x,
                                  sim->world.max_tiles_y))
            return TR_TICK_OK;
    }
    if (!tr_worldgen_in_world(num2 - num, num3 - num4, 0, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return TR_TICK_OK;
    for (j = 2; j < num4 + 1; j++) {
        if (!tr_worldgen_in_world(num2, num3 - j, 0, sim->world.max_tiles_x,
                                  sim->world.max_tiles_y))
            return TR_TICK_OK;
        t = (int32_t)tile_type_at(w, num2, num3 - j);
        flag = flag && (!tile_nactive(w, num2, num3 - j)
                        || !main_tile_solid(sim, t)
                        || main_tile_solid_top(sim, t));
    }
    t = (int32_t)tile_type_at(w, num2 - num, num3 - num4);
    flag2 = flag2 && (!tile_nactive(w, num2 - num, num3 - num4)
                      || !main_tile_solid(sim, t)
                      || main_tile_solid_top(sim, t));
    flag3 = 1;
    flag4 = 1;
    if (!tr_worldgen_in_world(num2, num3 - 1, 0, sim->world.max_tiles_x,
                              sim->world.max_tiles_y)
        || !tr_worldgen_in_world(num2, num3 - (num4 + 1), 0,
                                 sim->world.max_tiles_x, sim->world.max_tiles_y))
        return TR_TICK_OK;
    t = (int32_t)tile_type_at(w, num2, num3 - 1);
    t2 = (int32_t)tile_type_at(w, num2, num3 - (num4 + 1));
    s = tile_slope(w, num2, num3 - 1);
    cx = proj->position.x + (float)(proj->width / 2);
    flag3 = flag3 && (!tile_nactive(w, num2, num3 - 1)
                      || !main_tile_solid(sim, t)
                      || main_tile_solid_top(sim, t)
                      || (s == 1 && cx > (float)(num2 * 16))
                      || (s == 2 && cx < (float)(num2 * 16 + 16))
                      || (tile_half(w, num2, num3 - 1)
                          && (!tile_nactive(w, num2, num3 - (num4 + 1))
                              || !main_tile_solid(sim, t2)
                              || main_tile_solid_top(sim, t2))));
    t = (int32_t)tile_type_at(w, num2, num3);
    t2 = (int32_t)tile_type_at(w, num2, num3 - 1);
    s = tile_slope(w, num2, num3);
    flag4 = flag4 && ((tile_nactive(w, num2, num3)
                       && (!tile_top_slope(w, num2, num3)
                           || (s == 1 && cx < (float)(num2 * 16))
                           || (s == 2 && cx > (float)(num2 * 16 + 16)))
                       && (!tile_top_slope(w, num2, num3)
                           || proj->position.y + (float)proj->height
                              > (float)(num3 * 16))
                       && (main_tile_solid(sim, t)
                           && !main_tile_solid_top(sim, t)))
                      || (tile_half(w, num2, num3 - 1)
                          && tile_nactive(w, num2, num3 - 1)));
    flag4 = flag4 && (!main_tile_solid_top(sim, t)
                      || !main_tile_solid_top(sim, t2));
    if (!((float)(num2 * 16) < vector.x + (float)proj->width)
        || !((float)(num2 * 16 + 16) > vector.x))
        return TR_TICK_OK;
    if (!(flag4 && flag3 && flag && flag2))
        return TR_TICK_OK;
    num5 = (float)(num3 * 16);
    if (tile_half(w, num2, num3 - 1))
        num5 -= 8.0f;
    else if (tile_half(w, num2, num3))
        num5 += 8.0f;
    if (!(num5 < vector.y + (float)proj->height))
        return TR_TICK_OK;
    num6 = vector.y + (float)proj->height - num5;
    if ((double)num6 <= 16.1) {
        proj->gfx_off_y += proj->position.y + (float)proj->height - num5;
        proj->position.y = num5 - (float)proj->height;
        if (num6 < 9.0f)
            step_speed = 1.0f;
        else
            step_speed = 2.0f;
    }
    (void)step_speed;
    return TR_TICK_OK;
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

static int dust_dummy_kill379(tr_tick_sim_t *sim, float scale)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    /* Projectile.cs 54693-54698. Culled NewDust still writes the dummy. */
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");
    v->u.f32 = scale;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity");
    v->b = 1;
    v = ck_obj_field(slot, "fadeIn");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].fadeIn");
    v->u.f32 = 1.5f;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity");
    v->u.vec2.x *= 0.75f;
    v->u.vec2.y *= 0.75f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_063_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 63 collide has no sim");
    if (!tr_projectile_style63_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 63 type=%d Projectile.cs 14460",
                                (int)proj->type);
    }

    /* Projectile.cs 14460-14466. */
    if (proj->velocity.x != last.x)
        proj->velocity.x = last.x * -0.6f;
    if (proj->velocity.y != last.y && last.y > 2.0f)
        proj->velocity.y = last.y * -0.6f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_063_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int n;
    int rc;
    float scale;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 63 Kill has no sim");
    if (!tr_projectile_style63_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 63 type=%d Projectile.cs 54691",
                                (int)proj->type);
    }

    /* Projectile.cs 54691-54699. Five NewDust(171) then dummy writes.
     * Screen cull skips NewDust RNG; Next(1, 10) still runs. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen Projectile.cs 54693");
    }
    for (n = 0; n < 5; n++) {
        scale = (float)tr_rng_next_range(&sim->main_rand, 1, 10, 54694u) * 0.1f;
        rc = dust_dummy_kill379(sim, scale);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_063(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t owner;
    tr_tick_player_t *pl;
    tr_tick_vec2_t center3;
    int flag24;
    float num529;
    int32_t num530;
    int32_t n;
    int rc;
    float num532;
    float num533;
    int flag25;
    tr_tick_vec2_t self_center;
    tr_tick_vec2_t npc_center;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 63 has no sim");
    if (!tr_projectile_style63_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 63 type=%d Projectile.cs 22235",
                                (int)proj->type);
    }

    /* Projectile.cs 22236-22239. */
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 63 owner=%d Projectile.cs 22236",
                                (int)owner);
    }
    pl = &sim->players[owner];
    if (!pl->active) {
        proj->active = 0;
        return TR_TICK_OK;
    }

    /* Projectile.cs 22241-22254. */
    center3 = proj->position;
    flag24 = 0;
    num529 = 2000.0f;
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    for (num530 = 0; num530 < n; num530++) {
        tr_tick_npc_t *npc = &sim->npcs[num530];
        float num531;
        if (!npc_can_be_chased(npc))
            continue;
        npc_center = entity_center(npc->position, npc->width, npc->height);
        self_center = entity_center(proj->position, proj->width, proj->height);
        num531 = vec_distance(npc_center, self_center);
        if (!(num531 >= num529)
            && style63_can_hit_npc(sim, proj, npc)) {
            num529 = num531;
            center3 = npc_center;
            flag24 = 1;
        }
    }

    /* Projectile.cs 22256-22281. */
    if (!flag24) {
        proj->velocity.x *= 0.95f;
    } else {
        num532 = 5.0f;
        num533 = 0.08f;
        if (proj->velocity.y == 0.0f) {
            flag25 = 0;
            self_center = entity_center(proj->position, proj->width, proj->height);
            if (self_center.y - 50.0f > center3.y)
                flag25 = 1;
            if (flag25)
                proj->velocity.y = -6.0f;
        } else {
            num532 = 8.0f;
            num533 = 0.12f;
        }
        self_center = entity_center(proj->position, proj->width, proj->height);
        proj->velocity.x += (float)fsign(center3.x - self_center.x) * num533;
        if (proj->velocity.x < 0.0f - num532)
            proj->velocity.x = 0.0f - num532;
        if (proj->velocity.x > num532)
            proj->velocity.x = num532;
    }

    /* Projectile.cs 22283-22284. num534 is discarded; gfxOffY is kept. */
    rc = collision_step_up(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 22285-22301. */
    if (proj->velocity.y != 0.0f) {
        proj->frame = 3;
    } else {
        if (fabsf(proj->velocity.x) > 0.2f)
            proj->frame_counter++;
        if (proj->frame_counter >= 9)
            proj->frame_counter = 0;
        if (proj->frame_counter >= 6)
            proj->frame = 2;
        else if (proj->frame_counter >= 3)
            proj->frame = 1;
        else
            proj->frame = 0;
    }

    /* Projectile.cs 22303-22306. */
    if (proj->velocity.x != 0.0f)
        proj->direction = fsign(proj->velocity.x);
    proj->sprite_direction = -proj->direction;

    /* Projectile.cs 22307-22309. */
    proj->velocity.y += 0.2f;
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;
    return TR_TICK_OK;
}
