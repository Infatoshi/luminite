/* Exact port of Projectile.VanillaAI aiStyle 71 (ProjAIStyleID.Typhoon).
 * Oracle: Projectile.cs 23106-23200 inline body. Census ai_styles.json
 * projectile style=71 types=[409] Typhoon. OnTileCollide bounce at
 * Projectile.cs 14503-14508. No Kill visual arm and no NewProjectile.
 *
 * Supported type: 409. Unknown types fail closed. Dust.NewDust
 * screen-culls before its own RNG; NextDouble / Next(3, 8) still run
 * before the cull. Lighting.AddLight is skipped under presentation.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style71_types[] = { 409 };

int tr_projectile_style71_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style71_types) / sizeof(k_style71_types[0]); i++) {
        if (k_style71_types[i] == type)
            return 1;
    }
    return 0;
}

static double math_pi(void)
{
    return 3.14159265358979323846;
}

static float vec_len(tr_tick_vec2_t v)
{
    /* FNA Vector2.Length. float sum, double Sqrt, float result. */
    return (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* FNA Vector2.Normalize. Vector2.cs: 1f / Sqrt. */
    float val;
    tr_tick_vec2_t o;

    val = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    o.x = v.x * val;
    o.y = v.y * val;
    return o;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t v, double radians)
{
    /* FNA Vector2.RotatedBy(double). */
    float c;
    float s;
    tr_tick_vec2_t o;

    c = (float)cos(radians);
    s = (float)sin(radians);
    o.x = v.x * c - v.y * s;
    o.y = v.x * s + v.y * c;
    return o;
}

static float vec_to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    tr_tick_vec2_t v;
    v.x = (float)cos((double)f);
    v.y = (float)sin((double)f);
    return v;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage false. */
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

static int dust_pos_on_screen(const tr_tick_sim_t *sim, float x, float y)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before NewDust RNG. */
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
    vx = tr_f32_to_i32(x);
    vy = tr_f32_to_i32(y);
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

static int style71_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                               const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;

    /* Collision.CanHit(position, width, height, npc.position, ...).
     * Projectile.cs 23145. */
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

static int style71_dust_branch(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num603;
    int num604;
    int rc;
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t center;
    tr_tick_vec2_t nvel;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    float pi_f;

    /* Projectile.cs 23110-23130. Next(3) already consumed by the caller. */
    num603 = 6;
    nvel = vec_normalize(proj->velocity);
    center = entity_center(proj->position, proj->width, proj->height);
    pi_f = (float)math_pi();
    for (num604 = 0; num604 < num603; num604++) {
        tr_tick_vec2_t spinningpoint5;
        tr_tick_vec2_t vector51;
        double ang;
        float rot;
        int32_t mag;
        float px;
        float py;

        spinning.x = nvel.x * (float)proj->width;
        spinning.y = nvel.y * (float)proj->height;
        spinning.x /= 2.0f;
        spinning.y /= 2.0f;
        ang = (double)(num604 - (num603 / 2 - 1)) * math_pi()
            / (double)num603;
        spinningpoint5 = vec_rotated_by(spinning, ang);
        spinningpoint5.x += center.x;
        spinningpoint5.y += center.y;
        rot = (float)(tr_rng_next_double(&sim->main_rand, 23114u)
                      * (double)pi_f)
            - (pi_f / 2.0f);
        vector51 = to_rotation_vector2(rot);
        mag = tr_rng_next_range(&sim->main_rand, 3, 8, 23114u);
        vector51.x *= (float)mag;
        vector51.y *= (float)mag;
        px = spinningpoint5.x + vector51.x;
        py = spinningpoint5.y + vector51.y;
        if (dust_pos_on_screen(sim, px, py)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust on-screen Projectile.cs 23116");
        }
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        v = ck_obj_field(slot, "noGravity");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 23117");
        v->b = 1;
        v = ck_obj_field(slot, "noLight");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noLight Projectile.cs 23118");
        v->b = 1;
        v = ck_obj_field(slot, "velocity");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 23120");
        v->u.vec2.x /= 4.0f;
        v->u.vec2.y /= 4.0f;
        v->u.vec2.x -= proj->velocity.x;
        v->u.vec2.y -= proj->velocity.y;
    }

    proj->alpha -= 5;
    if (proj->alpha < 50)
        proj->alpha = 50;
    proj->rotation += proj->velocity.x * 0.1f;
    proj->frame = tr_f32_to_i32(proj->local_ai[1] / 3.0f) % 3;
    /* Lighting.AddLight. Projectile.cs 23130. Presentation. */
    return TR_TICK_OK;
}

int tr_projectile_ai_style_071_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 71 collide has no sim");
    if (!tr_projectile_style71_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 71 type=%d Projectile.cs 14503",
                                (int)proj->type);
    }
    /* Projectile.cs 14503-14508. lastVelocity * -1f, not 0f - last. */
    if (proj->velocity.x != last.x)
        proj->velocity.x = last.x * -1.0f;
    if (proj->velocity.y != last.y)
        proj->velocity.y = last.y * -1.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_071(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num606;
    tr_tick_vec2_t vector52;
    float num607;
    int32_t n;
    int32_t num608;
    int flag33;
    int rc;
    float num617;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 71 has no sim");
    if (!tr_projectile_style71_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 71 type=%d Projectile.cs 23107",
                                (int)proj->type);
    }

    /* Projectile.cs 23108-23131. */
    proj->local_ai[1] += 1.0f;
    if (proj->local_ai[1] > 10.0f
        && tr_rng_next_max(&sim->main_rand, 3, 23109u) == 0) {
        rc = style71_dust_branch(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    num606 = -1;
    vector52 = entity_center(proj->position, proj->width, proj->height);
    num607 = 500.0f;
    if (proj->local_ai[0] > 0.0f)
        proj->local_ai[0] -= 1.0f;

    if (proj->ai[0] == 0.0f && proj->local_ai[0] == 0.0f) {
        n = sim->npc_count;
        if (n > 200)
            n = 200;
        for (num608 = 0; num608 < n; num608++) {
            tr_tick_npc_t *npc = &sim->npcs[num608];
            tr_tick_vec2_t center7;
            float num609;
            float dx;
            float dy;

            if (!npc_can_be_chased(npc))
                continue;
            if (!(proj->ai[0] == 0.0f
                  || proj->ai[0] == (float)(num608 + 1)))
                continue;
            center7 = entity_center(npc->position, npc->width, npc->height);
            dx = center7.x - vector52.x;
            dy = center7.y - vector52.y;
            num609 = (float)sqrt((double)((dx * dx) + (dy * dy)));
            if (num609 < num607 && style71_can_hit_npc(sim, proj, npc)) {
                num607 = num609;
                vector52 = center7;
                num606 = num608;
            }
        }
        if (num606 >= 0) {
            proj->ai[0] = (float)(num606 + 1);
            proj->net_update = 1;
        }
        num606 = -1;
        (void)num606;
    }

    if (proj->local_ai[0] == 0.0f && proj->ai[0] == 0.0f)
        proj->local_ai[0] = 30.0f;

    flag33 = 0;
    if (proj->ai[0] != 0.0f) {
        int32_t num610 = tr_f32_to_i32(proj->ai[0] - 1.0f);
        tr_tick_npc_t *npc;
        int32_t owner;

        if (num610 < 0 || num610 >= sim->npc_count || num610 >= 200) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 71 target slot=%d Projectile.cs 23167",
                                    (int)num610);
        }
        npc = &sim->npcs[num610];
        owner = proj->owner;
        if (owner < 0 || owner >= 256) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 71 owner=%d Projectile.cs 23167",
                                    (int)owner);
        }
        if (npc->active && !npc->dont_take_damage && npc->immune[owner] == 0) {
            float num611 = npc->position.x + (float)(npc->width / 2);
            float num612 = npc->position.y + (float)(npc->height / 2);
            float num613 = fabsf(proj->position.x + (float)(proj->width / 2)
                                 - num611)
                + fabsf(proj->position.y + (float)(proj->height / 2)
                        - num612);
            if (num613 < 1000.0f) {
                flag33 = 1;
                vector52 = entity_center(npc->position, npc->width, npc->height);
            }
        } else {
            proj->ai[0] = 0.0f;
            flag33 = 0;
            proj->net_update = 1;
        }
    }

    if (flag33) {
        tr_tick_vec2_t v6;
        tr_tick_vec2_t pcenter;
        float num614;
        float num615;
        double num616;

        pcenter = entity_center(proj->position, proj->width, proj->height);
        v6.x = vector52.x - pcenter.x;
        v6.y = vector52.y - pcenter.y;
        num614 = vec_to_rotation(proj->velocity);
        num615 = vec_to_rotation(v6);
        num616 = (double)num615 - (double)num614;
        if (num616 > math_pi())
            num616 -= math_pi() * 2.0;
        if (num616 < -math_pi())
            num616 += math_pi() * 2.0;
        proj->velocity = vec_rotated_by(proj->velocity,
                                        num616 * 0.10000000149011612);
    }

    num617 = vec_len(proj->velocity);
    proj->velocity = vec_normalize(proj->velocity);
    proj->velocity.x *= num617 + 0.0025f;
    proj->velocity.y *= num617 + 0.0025f;
    return TR_TICK_OK;
}
