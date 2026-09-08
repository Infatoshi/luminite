/* Exact port of Projectile.VanillaAI aiStyle 55 (ProjAIStyleID.FlamingJack).
 * Oracle: Projectile.cs 21897-21961 inline body. Kill visuals share the
 * type 15 arm at Projectile.cs 55210-55220. Census type 321 Flaming Jack.
 *
 * Supported type: 321. Other types fail closed. Dust.NewDust screen-culls
 * before RNG (Dust.cs 161-165); dummy-slot writes still land. SoundEngine
 * is skipped under Main.dedServ. There is no owner/buff hover in this body.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style55_types[] = { 321 };

int tr_projectile_style55_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style55_types) / sizeof(k_style55_types[0]); i++) {
        if (k_style55_types[i] == type)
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

static int npc_is_critter(const tr_tick_npc_t *npc)
{
    /* NPCID.Sets.CountsAsCritter[type]. Projectile.cs 21919 / 21936. */
    return tr_npc_sets_counts_as_critter(npc->type);
}

static int style55_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                               const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;

    /* Collision.CanHit(position, width, height, npc.position, ...).
     * Projectile.cs 21940. */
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

static int style55_ai_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    tr_tick_vec2_t pos;
    int rc;

    /* Projectile.cs 21948-21956. NewDust type 6 then dummy writes.
     * netMode is 0 so the dedicated-server early return is skipped;
     * off-screen culls before RNG. */
    pos.x = proj->position.x + 8.0f;
    pos.y = proj->position.y + 8.0f;
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 21949");
    }
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs 21951");
    v->u.vec2.x *= 0.5f;
    v->u.vec2.y *= 0.5f;
    v->u.vec2.x += proj->velocity.x * 0.5f;
    v->u.vec2.y += proj->velocity.y * 0.5f;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Projectile.cs 21954");
    v->b = 1;
    v = ck_obj_field(slot, "noLight");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noLight Projectile.cs 21955");
    v->b = 1;
    v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].scale Projectile.cs 21956");
    v->u.f32 = 1.4f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_055_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int i;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 55 Kill has no sim");
    if (!tr_projectile_style55_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 55 type=%d Projectile.cs 55210",
                                (int)proj->type);
    }

    /* Projectile.cs 55210-55220. SoundEngine skipped under Main.dedServ.
     * 20 pairs of NewDust type 6; off-screen culls before RNG. Dummy
     * writes: noGravity then velocity *= 2, then a second NewDust with
     * velocity *= 2. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen Projectile.cs 55212");
    }
    for (i = 0; i < 20; i++) {
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        v = ck_obj_field(slot, "noGravity");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 55214");
        v->b = 1;
        v = ck_obj_field(slot, "velocity");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 55216");
        v->u.vec2.x *= 2.0f;
        v->u.vec2.y *= 2.0f;
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        v = ck_obj_field(slot, "velocity");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 55219");
        v->u.vec2.x *= 2.0f;
        v->u.vec2.y *= 2.0f;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_055(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t num486;
    int32_t num493;
    int32_t n;
    float num487;
    float num488;
    float num489;
    float num490;
    float num492;
    float num494;
    float cx;
    float cy;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 55 has no sim");
    if (!tr_projectile_style55_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 55 type=%d Projectile.cs 21897",
                                (int)proj->type);
    }

    /* Projectile.cs 21899-21905. */
    proj->frame_counter++;
    if (proj->frame_counter > 0) {
        proj->frame++;
        proj->frame_counter = 0;
        if (proj->frame > 2)
            proj->frame = 0;
    }

    /* Projectile.cs 21907-21914. */
    if (proj->velocity.x < 0.0f) {
        proj->sprite_direction = -1;
        proj->rotation = (float)atan2((double)(0.0f - proj->velocity.y),
                                      (double)(0.0f - proj->velocity.x));
    } else {
        proj->sprite_direction = 1;
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x);
    }

    /* Projectile.cs 21916-21960. */
    if (proj->ai[0] >= 0.0f && proj->ai[0] < 200.0f) {
        num486 = tr_f32_to_i32(proj->ai[0]);
        if (num486 < 0 || num486 >= TR_TICK_CS_MAX_NPCS) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 55 ai[0] slot=%d Projectile.cs 21917",
                                    (int)num486);
        }
        if (npc_can_be_chased(&sim->npcs[num486])
            && !npc_is_critter(&sim->npcs[num486])) {
            /* Projectile.cs 21920-21930. Charge at the current target. */
            num487 = 8.0f;
            cx = proj->position.x + (float)(proj->width / 2);
            cy = proj->position.y + (float)(proj->height / 2);
            num488 = sim->npcs[num486].position.x
                + (float)(sim->npcs[num486].width / 2) - cx;
            num489 = sim->npcs[num486].position.y
                + (float)(sim->npcs[num486].height / 2) - cy;
            num490 = (float)sqrt((double)(num488 * num488 + num489 * num489));
            num490 = num487 / num490;
            num488 *= num490;
            num489 *= num490;
            proj->velocity.x = (proj->velocity.x * 14.0f + num488) / 15.0f;
            proj->velocity.y = (proj->velocity.y * 14.0f + num489) / 15.0f;
        } else {
            /* Projectile.cs 21932-21945. Scan for a new target. */
            num492 = 1000.0f;
            n = sim->npc_count;
            if (n > TR_TICK_CS_MAX_NPCS)
                n = TR_TICK_CS_MAX_NPCS;
            for (num493 = 0; num493 < n; num493++) {
                if (!npc_can_be_chased(&sim->npcs[num493])
                    || npc_is_critter(&sim->npcs[num493]))
                    continue;
                cx = proj->position.x + (float)(proj->width / 2);
                cy = proj->position.y + (float)(proj->height / 2);
                num494 = fabsf(cx - (sim->npcs[num493].position.x
                                     + (float)(sim->npcs[num493].width / 2)))
                    + fabsf(cy - (sim->npcs[num493].position.y
                                  + (float)(sim->npcs[num493].height / 2)));
                if (num494 < num492
                    && style55_can_hit_npc(sim, proj, &sim->npcs[num493])) {
                    num492 = num494;
                    proj->ai[0] = (float)num493;
                }
            }
        }
        rc = style55_ai_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
