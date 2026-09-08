/* Exact port of Projectile.VanillaAI aiStyle 53 (frost hydra sentries).
 * Oracle: Projectile.cs 21513-21725 inline body. Census types 308, 377, 966.
 *
 * SoundEngine.PlaySound is skipped under Main.dedServ. Dust.NewDust
 * screen-culls before its own RNG (Dust.cs 161-165); writes after a culled
 * call still land on Main.dust[6000]. Type 377 draws Main.rand.Next(1, 10)
 * after each NewDust. Unknown style-53 types fail closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style53_types[] = { 308, 377, 966 };

int tr_projectile_style53_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style53_types) / sizeof(k_style53_types[0]); i++) {
        if (k_style53_types[i] == type)
            return 1;
    }
    return 0;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_pos_on_screen(const tr_tick_sim_t *sim, float x, float y)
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

static int dummy_mul_vel(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *v;
    if (!obj)
        return 0;
    v = ck_obj_field(obj, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x *= s;
    v->u.vec2.y *= s;
    return 0;
}

static int dummy_mul_scale(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *v;
    if (!obj)
        return 0;
    v = ck_obj_field(obj, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 *= s;
    return 0;
}

static int dummy_set_scale(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *v;
    if (!obj)
        return 0;
    v = ck_obj_field(obj, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 = s;
    return 0;
}

static int dummy_set_nogravity(tr_ck_value_t *obj)
{
    tr_ck_value_t *v;
    if (!obj)
        return 0;
    v = ck_obj_field(obj, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return -1;
    v->b = 1u;
    return 0;
}

static int dummy_set_fade_in(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *v;
    if (!obj)
        return 0;
    v = ck_obj_field(obj, "fadeIn");
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 = s;
    return 0;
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

static int style53_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                               const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;

    /* Collision.CanHit(position, width, height, npc.position, ...).
     * Projectile.cs 21577 / 21592. */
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

static int init_dust_308(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int times)
{
    int i;
    int rc;
    tr_ck_value_t *slot;
    float dx;
    float dy;

    /* Projectile.cs 21521-21529. PlaySound skipped under dedServ. */
    dx = proj->position.x;
    dy = proj->position.y + 16.0f;
    if (dust_pos_on_screen(sim, dx, dy)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 21523");
    }
    for (i = 0; i < times; i++) {
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        if (dummy_mul_vel(slot, 2.0f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 21525");
        if (dummy_set_nogravity(slot) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 21526");
        if (dummy_mul_scale(slot, 1.15f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 21528");
    }
    return TR_TICK_OK;
}

static int init_dust_377(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int times)
{
    int i;
    int rc;
    int32_t roll;
    tr_ck_value_t *slot;
    float dx;
    float dy;

    /* Projectile.cs 21532-21542. Next(1, 10) runs after culled NewDust. */
    dx = proj->position.x;
    dy = proj->position.y + 16.0f;
    if (dust_pos_on_screen(sim, dx, dy)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 21536");
    }
    for (i = 0; i < times; i++) {
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        roll = tr_rng_next_range(&sim->main_rand, 1, 10, 21537u);
        if (slot) {
            if (dummy_set_scale(slot, (float)roll * 0.1f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].scale Projectile.cs 21537");
            if (dummy_set_nogravity(slot) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].noGravity Projectile.cs 21538");
            if (dummy_set_fade_in(slot, 1.5f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].fadeIn Projectile.cs 21539");
            if (dummy_mul_vel(slot, 0.75f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].velocity Projectile.cs 21541");
        }
    }
    return TR_TICK_OK;
}

static int init_dust_966(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int times)
{
    int i;
    int rc;
    tr_ck_value_t *slot;
    float dx;
    float dy;
    int32_t num435;
    int32_t num436;

    /* Projectile.cs 21545-21558. Center - (25, 30), size 50x60. */
    num435 = 25;
    num436 = 30;
    dx = center_x(proj) - (float)num435;
    dy = center_y(proj) - (float)num436;
    if (dust_pos_on_screen(sim, dx, dy)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 21552");
    }
    (void)num435;
    (void)num436;
    for (i = 0; i < times; i++) {
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        if (dummy_mul_vel(slot, 2.0f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 21554");
        if (dummy_set_nogravity(slot) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 21555");
        if (dummy_mul_scale(slot, 0.5f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 21557");
    }
    return TR_TICK_OK;
}

static int consider_target(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                           const tr_tick_npc_t *npc, float *num439, float *num440,
                           float *num441, int *flag22, int32_t *num442)
{
    float num_x;
    float num_y;
    float dist;

    if (!npc_can_be_chased(npc))
        return 0;
    num_x = npc->position.x + (float)(npc->width / 2);
    num_y = npc->position.y + (float)(npc->height / 2);
    dist = fabsf(proj->position.x + (float)(proj->width / 2) - num_x)
        + fabsf(proj->position.y + (float)(proj->height / 2) - num_y);
    if (dist < *num441 && style53_can_hit_npc(sim, proj, npc)) {
        *num441 = dist;
        *num439 = num_x;
        *num440 = num_y;
        *flag22 = 1;
        *num442 = npc->who_am_i;
        return 1;
    }
    return 0;
}

static int spawn_bolt(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                      float x, float y, float vx, float vy, int32_t type)
{
    int32_t slot;
    int rc;
    tr_tick_projectile_t *child;
    int32_t banner;

    /* Projectile.cs 21709. GetProjectileSource_FromThis is EntitySource_Parent.
     * ApplyStatsFromSource stacks parent crit / armorPenetration. */
    banner = proj->banner_id_to_respond_to;
    rc = tr_projectile_new(sim, x, y, vx, vy, type, proj->damage,
                           proj->knock_back, sim->world.my_player,
                           0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 53 NewProjectile slot %d Projectile.cs 21709",
                                (int)slot);
    child = &sim->projectiles[slot];
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = banner;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_053(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int flag22;
    float num439;
    float num440;
    float num441;
    int32_t num442;
    int32_t num452;
    int32_t n;
    int32_t i;
    int32_t owner;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 53 has no sim");
    if (!tr_projectile_style53_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 53 type=%d Projectile.cs 21513",
                                (int)proj->type);
    }

    /* Projectile.cs 21515-21559. */
    if (proj->local_ai[0] == 0.0f) {
        proj->local_ai[1] = 1.0f;
        proj->local_ai[0] = 1.0f;
        proj->ai[0] = 120.0f;
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 21520. */
        if (proj->type == 308) {
            rc = init_dust_308(sim, proj, 80);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 377) {
            proj->frame = 4;
            rc = init_dust_377(sim, proj, 40);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 966) {
            proj->ai[1] = -1.0f;
            proj->frame = 0;
            rc = init_dust_966(sim, proj, 30);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 21562-21565. */
    proj->velocity.x = 0.0f;
    proj->velocity.y += 0.2f;
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;

    flag22 = 0;
    num439 = center_x(proj);
    num440 = center_y(proj);
    num441 = 1000.0f;
    num442 = -1;

    /* Projectile.cs 21572-21584. OwnerMinionAttackTargetNPC. */
    owner = proj->owner;
    if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP) {
        int32_t t = sim->players[owner].minion_attack_target_npc;
        if (t >= 0) {
            if (t >= 200)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented MinionAttackTargetNPC %d Projectile.cs 21572",
                                        (int)t);
            if (t < sim->npc_count) {
                (void)consider_target(sim, proj, &sim->npcs[t], &num439, &num440,
                                      &num441, &flag22, &num442);
            }
        }
    }

    /* Projectile.cs 21586-21600. Search Main.npc[0..200). */
    if (!flag22) {
        n = sim->npc_count;
        if (n > 200)
            n = 200;
        for (i = 0; i < n; i++) {
            (void)consider_target(sim, proj, &sim->npcs[i], &num439, &num440,
                                  &num441, &flag22, &num442);
        }
    }

    num452 = 0;
    if (flag22) {
        /* Projectile.cs 21603-21607. */
        if (proj->type == 966 && proj->ai[1] != (float)num442) {
            proj->ai[1] = (float)num442;
            proj->net_update = 1;
        }

        {
            float num450 = num439;
            float num451 = num440;
            num439 -= center_x(proj);
            num440 -= center_y(proj);

            /* Projectile.cs 21614-21640. */
            if (proj->type != 966) {
                if (proj->frame_counter > 0)
                    proj->frame_counter--;
                if (proj->frame_counter <= 0) {
                    int32_t num453 = proj->sprite_direction;
                    int32_t num454;
                    if (num439 < 0.0f)
                        proj->sprite_direction = -1;
                    else
                        proj->sprite_direction = 1;

                    if (num440 > 0.0f) {
                        num452 = 0;
                    } else if (fabsf(num440) > fabsf(num439) * 3.0f) {
                        num452 = 4;
                    } else if (fabsf(num440) > fabsf(num439) * 2.0f) {
                        num452 = 3;
                    } else if (fabsf(num439) > fabsf(num440) * 3.0f) {
                        num452 = 0;
                    } else if (fabsf(num439) > fabsf(num440) * 2.0f) {
                        num452 = 1;
                    } else {
                        num452 = 2;
                    }

                    num454 = proj->frame;
                    if (proj->type == 308)
                        proj->frame = num452 * 2;
                    else if (proj->type == 377)
                        proj->frame = num452;

                    if (proj->ai[0] > 40.0f && proj->local_ai[1] == 0.0f
                        && proj->type == 308)
                        proj->frame++;

                    if (num454 != proj->frame || num453 != proj->sprite_direction) {
                        proj->frame_counter = 8;
                        if (proj->ai[0] <= 0.0f)
                            proj->frame_counter = 4;
                    }
                }
            }

            /* Projectile.cs 21643-21710. */
            if (proj->ai[0] <= 0.0f) {
                float num455 = 60.0f;
                float num456;
                int32_t num457;
                float vector37_x;
                float vector37_y;
                float num458;
                float num459;
                float num460;

                if (proj->type == 966)
                    num455 = 90.0f;
                proj->local_ai[1] = 0.0f;
                proj->ai[0] = num455;
                proj->net_update = 1;
                if (sim->world.my_player == owner) {
                    num456 = 6.0f;
                    num457 = 309;
                    if (proj->type == 308) {
                        num457 = 309;
                        num456 = 9.0f;
                    }
                    if (proj->type == 377) {
                        num457 = 378;
                        num456 = 9.0f;
                    }
                    if (proj->type == 966) {
                        num457 = 967;
                        num456 = 12.5f;
                    }

                    /* Projectile.cs 21669. width * 0.5f, not integer half. */
                    vector37_x = proj->position.x + (float)proj->width * 0.5f;
                    vector37_y = proj->position.y + (float)proj->height * 0.5f;
                    if (proj->type == 966) {
                        vector37_y -= 16.0f;
                    } else {
                        switch (num452) {
                        case 0:
                            vector37_y += 12.0f;
                            vector37_x += (float)(24 * proj->sprite_direction);
                            break;
                        case 1:
                            vector37_y += 0.0f;
                            vector37_x += (float)(24 * proj->sprite_direction);
                            break;
                        case 2:
                            vector37_y -= 2.0f;
                            vector37_x += (float)(24 * proj->sprite_direction);
                            break;
                        case 3:
                            vector37_y -= 6.0f;
                            vector37_x += (float)(14 * proj->sprite_direction);
                            break;
                        case 4:
                            vector37_y -= 14.0f;
                            vector37_x += (float)(2 * proj->sprite_direction);
                            break;
                        default:
                            break;
                        }
                    }
                    if (proj->type != 966 && proj->sprite_direction < 0)
                        vector37_x += 10.0f;

                    num458 = num450 - vector37_x;
                    num459 = num451 - vector37_y;
                    num460 = (float)sqrt((double)(num458 * num458 + num459 * num459));
                    num460 = num456 / num460;
                    num458 *= num460;
                    num459 *= num460;
                    rc = spawn_bolt(sim, proj, vector37_x, vector37_y,
                                    num458, num459, num457);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    } else {
        /* Projectile.cs 21713-21720. */
        if (proj->type == 966 && proj->ai[1] != -1.0f) {
            proj->ai[1] = -1.0f;
            proj->net_update = 1;
        }
        if (proj->type != 966 && proj->ai[0] <= 60.0f
            && (proj->frame == 1 || proj->frame == 3 || proj->frame == 5
                || proj->frame == 7 || proj->frame == 9))
            proj->frame--;
    }

    /* Projectile.cs 21723-21724. */
    if (proj->ai[0] > 0.0f)
        proj->ai[0] -= 1.0f;
    return TR_TICK_OK;
}

int tr_projectile_style53_kill_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 53 Kill has no sim");
    if (!tr_projectile_style53_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 53 type=%d Projectile.cs 54636",
                                (int)proj->type);
    }
    if (proj->type == 308) {
        /* Projectile.cs 54636-54646. Sound skipped under Main.dedServ. */
        return init_dust_308(sim, proj, 80);
    }
    if (proj->type == 377) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type 377 Projectile.cs 54691");
    }
    /* Type 966 has no Kill visual arm. */
    return TR_TICK_OK;
}
