/* Exact port of Projectile.VanillaAI aiStyle 36 (ProjAIStyleID.SmallFlying).
 * Oracle: Projectile.cs 20320-20467 inline body. Census ai_styles.json
 * projectile style=36. Kill visuals at Projectile.cs 53881-53888 (type 316)
 * and 54087-54092 (types 181, 189, 566). Type 307 has no Kill dust arm.
 *
 * Supported types: 181 Bee, 189 Wasp, 307 Tiny Eater, 316 Bat, 566 Giant Bee.
 * Other types fail closed. Dust.NewDust screen-culls before RNG; PlaySound
 * is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style36_types[] = { 181, 189, 307, 316, 566 };

int tr_projectile_style36_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style36_types) / sizeof(k_style36_types[0]); i++) {
        if (k_style36_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any RNG. */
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
    /* Culled NewDust returns 6000; caller writes still land on the dummy. */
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

static int style36_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                               const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;

    /* Collision.CanHit(position, width, height, npc.position, ...).
     * Projectile.cs 20392. */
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

static int style36_dust307(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int num299;
    int rc;
    float cx;
    float cy;

    /* Projectile.cs 20344-20353. Three NewDust(184) then dummy writes.
     * netMode is 0 so the dedicated-server early return is skipped;
     * off-screen culls before RNG. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 20347");
    }
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    for (num299 = 0; num299 < 3; num299++) {
        float num300 = proj->velocity.x / 3.0f * (float)num299;
        float num301 = proj->velocity.y / 3.0f * (float)num299;
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        v = ck_obj_field(slot, "position");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 20348");
        v->u.vec2.x = cx - num300;
        v->u.vec2.y = cy - num301;
        v = ck_obj_field(slot, "velocity");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 20351");
        v->u.vec2.x *= 0.0f;
        v->u.vec2.y *= 0.0f;
        v = ck_obj_field(slot, "scale");
        if (!v || v->kind != TR_CK_KIND_F32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 20352");
        v->u.f32 = 0.5f;
    }
    return TR_TICK_OK;
}

static int style36_kill_dust_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                  int times, int set_nogravity, float scale,
                                  int add_vel, uint32_t site)
{
    int i;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;

    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    for (i = 0; i < times; i++) {
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        if (set_nogravity) {
            v = ck_obj_field(slot, "noGravity");
            if (!v || v->kind != TR_CK_KIND_BOOL)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].noGravity");
            v->b = 1;
        }
        if (scale != 1.0f || proj->type == 181 || proj->type == 189
            || proj->type == 566 || proj->type == 316) {
            v = ck_obj_field(slot, "scale");
            if (!v || v->kind != TR_CK_KIND_F32)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].scale");
            v->u.f32 = scale;
        }
        if (add_vel) {
            v = ck_obj_field(slot, "velocity");
            if (!v || v->kind != TR_CK_KIND_VEC2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].velocity");
            v->u.vec2.x += proj->velocity.x * 0.5f;
            v->u.vec2.y += proj->velocity.y * 0.5f;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_036_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 36 Kill has no sim");
    if (!tr_projectile_style36_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 36 type=%d Projectile.cs 53881",
                                (int)proj->type);
    }

    if (proj->type == 316) {
        /* Projectile.cs 53881-53888. PlaySound none. Five NewDust(195);
         * scale=0.85, noGravity, velocity += old velocity * 0.5. */
        return style36_kill_dust_loop(sim, proj, 5, 1, 0.85f, 1, 53883u);
    }
    if (proj->type == 181 || proj->type == 189 || proj->type == 566) {
        /* Projectile.cs 54087-54092. Six NewDust(150); noGravity, scale=1. */
        return style36_kill_dust_loop(sim, proj, 6, 1, 1.0f, 0, 54089u);
    }
    /* Type 307: no Kill visual arm. */
    return TR_TICK_OK;
}

int tr_projectile_ai_style_036(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num303;
    float num304;
    float num305;
    int flag15;
    int32_t num306;
    int32_t n;
    float num310;
    float num311;
    float num312;
    float num313;
    float num314;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 36 has no sim");
    if (!tr_projectile_style36_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 36 type=%d Projectile.cs 20321",
                                (int)proj->type);
    }

    /* Projectile.cs 20322-20323. Kill does not return; AI continues. */
    if (proj->type != 307 && proj->wet && !proj->honey_wet && !proj->shimmer_wet) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 20325-20331. */
    if (proj->alpha > 0)
        proj->alpha -= 50;
    else
        proj->extra_updates = 0;
    if (proj->alpha < 0)
        proj->alpha = 0;

    if (proj->type == 307) {
        /* Projectile.cs 20333-20353. */
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            - 1.57f;
        proj->frame_counter++;
        if (proj->frame_counter >= 6) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame >= 2)
            proj->frame = 0;
        rc = style36_dust307(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        /* Projectile.cs 20355-20377. */
        if (proj->type == 316) {
            if (proj->velocity.x > 0.0f)
                proj->sprite_direction = -1;
            else if (proj->velocity.x < 0.0f)
                proj->sprite_direction = 1;
        } else if (proj->velocity.x > 0.0f) {
            proj->sprite_direction = 1;
        } else if (proj->velocity.x < 0.0f) {
            proj->sprite_direction = -1;
        }
        proj->rotation = proj->velocity.x * 0.1f;
        proj->frame_counter++;
        if (proj->frame_counter >= 3) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame >= 3)
            proj->frame = 0;
    }

    /* Projectile.cs 20380-20400. */
    num303 = proj->position.x;
    num304 = proj->position.y;
    num305 = 100000.0f;
    flag15 = 0;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 30.0f) {
        proj->ai[0] = 30.0f;
        n = sim->npc_count;
        if (n > 200)
            n = 200;
        for (num306 = 0; num306 < n; num306++) {
            tr_tick_npc_t *npc = &sim->npcs[num306];
            float num307;
            float num308;
            float num309;
            if (!npc_can_be_chased(npc))
                continue;
            if (npc->wet && npc->type != 370 && proj->type != 307)
                continue;
            num307 = npc->position.x + (float)(npc->width / 2);
            num308 = npc->position.y + (float)(npc->height / 2);
            num309 = fabsf(proj->position.x + (float)(proj->width / 2) - num307)
                + fabsf(proj->position.y + (float)(proj->height / 2) - num308);
            if (num309 < 800.0f && num309 < num305
                && style36_can_hit_npc(sim, proj, npc)) {
                num305 = num309;
                num303 = num307;
                num304 = num308;
                flag15 = 1;
            }
        }
    }

    /* Projectile.cs 20402-20408. */
    if (!flag15) {
        num303 = proj->position.x + (float)(proj->width / 2)
            + proj->velocity.x * 100.0f;
        num304 = proj->position.y + (float)(proj->height / 2)
            + proj->velocity.y * 100.0f;
    } else if (proj->type == 307) {
        proj->friendly = 1;
    }

    /* Projectile.cs 20410-20436. */
    num310 = 6.0f;
    num311 = 0.1f;
    if (proj->type == 189) {
        num310 = 9.0f;
        num311 = 0.2f;
    }
    if (proj->type == 307) {
        num310 = 13.0f;
        num311 = 0.35f;
    }
    if (proj->type == 316) {
        if (flag15) {
            num310 = 13.0f;
            num311 = 0.325f;
        } else {
            num310 = 10.0f;
            num311 = 0.25f;
        }
    }
    if (proj->type == 566) {
        num310 = 6.8f;
        num311 = 0.14f;
    }

    /* Projectile.cs 20438-20466. */
    num312 = num303 - (proj->position.x + (float)proj->width * 0.5f);
    num313 = num304 - (proj->position.y + (float)proj->height * 0.5f);
    num314 = (float)sqrt((double)(num312 * num312 + num313 * num313));
    num314 = num310 / num314;
    num312 *= num314;
    num313 *= num314;
    if (proj->velocity.x < num312) {
        proj->velocity.x += num311;
        if (proj->velocity.x < 0.0f && num312 > 0.0f)
            proj->velocity.x += num311 * 2.0f;
    } else if (proj->velocity.x > num312) {
        proj->velocity.x -= num311;
        if (proj->velocity.x > 0.0f && num312 < 0.0f)
            proj->velocity.x -= num311 * 2.0f;
    }
    if (proj->velocity.y < num313) {
        proj->velocity.y += num311;
        if (proj->velocity.y < 0.0f && num313 > 0.0f)
            proj->velocity.y += num311 * 2.0f;
    } else if (proj->velocity.y > num313) {
        proj->velocity.y -= num311;
        if (proj->velocity.y > 0.0f && num313 < 0.0f)
            proj->velocity.y -= num311 * 2.0f;
    }
    return TR_TICK_OK;
}
