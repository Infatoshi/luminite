/* Exact port of the inline aiStyle 86 body (ancient vision).
 * Oracle: NPC.cs 28759-28973. Census ai_styles.json style=86 AncientVision.
 * Fixtures reach types 472 (Ancient Vision) and 521 (Lunatic Cultist
 * clone). Unknown types fail closed. Dust.NewDust is screen-culled with
 * no RNG; SoundEngine.PlaySound is a TML no-op under dedServ. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

static const int32_t k_style86_types[] = {
    472, 521
};

int tr_npc_style86_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style86_types) / sizeof(k_style86_types[0]); i++) {
        if (k_style86_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

/* Vector2.Length. FNA Vector2.cs 181-184. */
static float vec2_len(float x, float y)
{
    return (float)sqrt((double)((x * x) + (y * y)));
}

/* Vector2.Normalize. FNA Vector2.cs 198-203. */
static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    float val = 1.0f / vec2_len(x, y);
    *ox = x * val;
    *oy = y * val;
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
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

static int dust_slot6000(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_value_t *dusts;
    int sec;

    *out = NULL;
    if (!sim->ck)
        return TR_TICK_OK;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "collections section");
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts)
        return TR_TICK_OK;
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length");
    *out = &dusts->u.seq.items[6000];
    return TR_TICK_OK;
}

static void dust_set_bool(tr_ck_value_t *slot, const char *name, uint8_t v)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v;
}

static void dust_set_i32(tr_ck_value_t *slot, const char *name, int32_t v)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = v;
}

static void dust_add_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 += v;
}

static void dust_set_velocity(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static void dust_mul_add_velocity(tr_ck_value_t *slot, float mul, float ax, float ay)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = f->u.vec2.x * mul + ax;
        f->u.vec2.y = f->u.vec2.y * mul + ay;
    }
}

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y,
                           int32_t line)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs %d",
                            (int)line);
}

static int style86_separate_same_type(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t i;
    int32_t cap;
    float npc_cx;
    float npc_cy;

    /* NPC.cs 28770-28790. */
    cap = 200;
    if (cap > TR_TICK_SIM_NPC_CAP)
        cap = TR_TICK_SIM_NPC_CAP;
    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);
    for (i = 0; i < cap; i++) {
        tr_tick_npc_t *other;
        float ox;
        float oy;
        float vx;
        float vy;
        float len;
        if (i == npc->who_am_i)
            continue;
        if (i >= sim->npc_count)
            continue;
        other = &sim->npcs[i];
        if (!other->active || other->type != npc->type)
            continue;
        ox = entity_center_x(other->position.x, other->width);
        oy = entity_center_y(other->position.y, other->height);
        vx = ox - npc_cx;
        vy = oy - npc_cy;
        len = vec2_len(vx, vy);
        if (!(len < 50.0f))
            continue;
        vec2_normalize(vx, vy, &vx, &vy);
        if (vx == 0.0f && vy == 0.0f) {
            if (i > npc->who_am_i)
                vx = 1.0f;
            else
                vx = -1.0f;
        }
        vx *= 0.4f;
        vy *= 0.4f;
        npc->velocity.x -= vx;
        npc->velocity.y -= vy;
        other->velocity.x += vx;
        other->velocity.y += vy;
    }
    return TR_TICK_OK;
}

static int style86_type472_spawn(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num1369 = 120.0f;
    int rc;
    int32_t num1374;
    float num1372;
    float num1373;
    tr_ck_value_t *slot;

    /* NPC.cs 28792-28842. */
    if (!(npc->local_ai[0] < num1369))
        return TR_TICK_OK;
    if (npc->local_ai[0] == 0.0f) {
        int32_t num1370;
        /* SoundEngine.PlaySound is a TML no-op. NPC.cs 28796. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->direction > 0)
            npc->velocity.x += 2.0f;
        else
            npc->velocity.x -= 2.0f;
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        for (num1370 = 0; num1370 < 20; num1370++) {
            float center_x;
            float center_y;
            float vx;
            float vy;
            float scale;
            vx = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 28807u);
            vy = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 28807u);
            vec2_normalize(vx, vy, &vx, &vy);
            scale = (float)tr_rng_next_range(&sim->main_rand, 0, 100, 28809u)
                * 0.1f;
            vx *= scale;
            vy *= scale;
            center_x = entity_center_x(npc->position.x, npc->width) + vx;
            center_y = entity_center_y(npc->position.y, npc->height) - 18.0f
                + vy;
            vec2_normalize(vx, vy, &vx, &vy);
            scale = (float)tr_rng_next_range(&sim->main_rand, 50, 90, 28812u)
                * 0.2f;
            vx *= scale;
            vy *= scale;
            rc = dust_new_culled(sim, center_x, center_y, 28813);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
            /* Culled NewDust still writes Main.dust[6000]. NPC.cs 28814-28820. */
            rc = dust_slot6000(sim, &slot);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
            dust_set_velocity(slot, -vx * 0.3f, -vy * 0.3f);
            dust_set_i32(slot, "alpha", 100);
            if (tr_rng_next_max(&sim->main_rand, 2, 28816u) == 0) {
                dust_set_bool(slot, "noGravity", 1u);
                dust_add_f32(slot, "scale", 0.3f);
            }
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    }
    npc->local_ai[0] += 1.0f;
    num1372 = 1.0f - npc->local_ai[0] / num1369;
    num1373 = num1372 * 20.0f;
    for (num1374 = 0; (float)num1374 < num1373; num1374++) {
        if (tr_rng_next_max(&sim->main_rand, 5, 28830u) == 0) {
            npc->position.x += npc->net_offset.x;
            npc->position.y += npc->net_offset.y;
            rc = dust_new_culled(sim, npc->position.x, npc->position.y, 28832);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
            rc = dust_slot6000(sim, &slot);
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            if (rc != TR_TICK_OK)
                return rc;
            /* NPC.cs 28833-28838. */
            dust_set_i32(slot, "alpha", 100);
            dust_mul_add_velocity(slot, 0.3f,
                                  npc->velocity.x * 0.75f,
                                  npc->velocity.y * 0.75f);
            dust_set_bool(slot, "noGravity", 1u);
        }
    }
    return TR_TICK_OK;
}

static int style86_type521_spawn(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num1376 = 120.0f;
    int rc;
    int32_t num1377;
    int32_t num1378;
    tr_ck_value_t *slot;

    /* NPC.cs 28845-28866. */
    if (!(npc->local_ai[0] < num1376))
        return TR_TICK_OK;
    if (npc->local_ai[0] == 0.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->direction > 0)
            npc->velocity.x += 2.0f;
        else
            npc->velocity.x -= 2.0f;
    }
    npc->local_ai[0] += 1.0f;
    num1377 = 10;
    for (num1378 = 0; num1378 < 2; num1378++) {
        float dx;
        float dy;
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        dx = npc->position.x - (float)num1377;
        dy = npc->position.y - (float)num1377;
        rc = dust_new_culled(sim, dx, dy, 28861);
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
        rc = dust_slot6000(sim, &slot);
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        if (rc != TR_TICK_OK)
            return rc;
        dust_set_bool(slot, "noGravity", 1u);
        dust_set_bool(slot, "noLight", 1u);
    }
    return TR_TICK_OK;
}

static int style86_ai0_fly(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    float num1380 = 0.3f;
    float num1381 = 7.0f;
    float num1382 = 4.0f;
    float num1383 = 660.0f;
    float num1384 = 4.0f;
    float num1385;
    float pl_cx;
    float pl_cy;
    float npc_cx;
    float npc_cy;
    int rc;

    /* NPC.cs 28874-28913. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    if (npc->type == 521) {
        num1380 = 0.7f;
        num1381 = 14.0f;
        num1383 = 500.0f;
        num1382 = 6.0f;
        num1384 = 3.0f;
    }
    npc->velocity.x += npc->ai[1] * num1380;
    if (npc->velocity.x > num1381)
        npc->velocity.x = num1381;
    if (npc->velocity.x < 0.0f - num1381)
        npc->velocity.x = 0.0f - num1381;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_086 target NPC.cs 28896");
    pl_cx = entity_center_x(pl->position.x, pl->width);
    pl_cy = entity_center_y(pl->position.y, pl->height);
    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);
    num1385 = pl_cy - npc_cy;
    if (fabsf(num1385) > num1382)
        num1384 = 15.0f;
    if (num1385 > num1382)
        num1385 = num1382;
    else if (num1385 < 0.0f - num1382)
        num1385 = 0.0f - num1382;
    npc->velocity.y = (npc->velocity.y * (num1384 - 1.0f) + num1385) / num1384;
    if ((npc->ai[1] > 0.0f && pl_cx - npc_cx < 0.0f - num1383)
        || (npc->ai[1] < 0.0f && pl_cx - npc_cx > num1383)) {
        npc->ai[0] = 2.0f;
        npc->ai[1] = 0.0f;
        if (npc_cy + 20.0f > pl_cy)
            npc->ai[1] = -1.0f;
        else
            npc->ai[1] = 1.0f;
    }
    return TR_TICK_OK;
}

static int style86_ai0_turn(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num1386 = 0.4f;
    float num1387 = 0.95f;
    float num1388 = 5.0f;
    int rc;

    /* NPC.cs 28915-28933. */
    if (npc->type == 521) {
        num1386 = 0.3f;
        num1388 = 7.0f;
        num1387 = 0.9f;
    }
    npc->velocity.y += npc->ai[1] * num1386;
    if (vec2_len(npc->velocity.x, npc->velocity.y) > num1388) {
        npc->velocity.x *= num1387;
        npc->velocity.y *= num1387;
    }
    if (npc->velocity.x > -1.0f && npc->velocity.x < 1.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[0] = 3.0f;
        npc->ai[1] = (float)npc->direction;
    }
    return TR_TICK_OK;
}

static int style86_ai0_climb(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    float num1389 = 0.4f;
    float num1390 = 0.2f;
    float num1391 = 5.0f;
    float num1392 = 0.95f;
    float pl_cy;
    float npc_cy;
    int rc;

    /* NPC.cs 28935-28960. */
    if (npc->type == 521) {
        num1389 = 0.6f;
        num1390 = 0.3f;
        num1391 = 7.0f;
        num1392 = 0.9f;
    }
    npc->velocity.x += npc->ai[1] * num1389;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_086 target NPC.cs 28948");
    pl_cy = entity_center_y(pl->position.y, pl->height);
    npc_cy = entity_center_y(npc->position.y, npc->height);
    if (npc_cy > pl_cy)
        npc->velocity.y -= num1390;
    else
        npc->velocity.y += num1390;
    if (vec2_len(npc->velocity.x, npc->velocity.y) > num1391) {
        npc->velocity.x *= num1392;
        npc->velocity.y *= num1392;
    }
    if (npc->velocity.y > -1.0f && npc->velocity.y < 1.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[0] = 0.0f;
        npc->ai[1] = (float)npc->direction;
    }
    return TR_TICK_OK;
}

static int style86_type521_trail_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num1393 = 10;
    int32_t num1394;
    int rc;
    tr_ck_value_t *slot;

    /* NPC.cs 28963-28972. Loop bound is 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    for (num1394 = 0; num1394 < 1; num1394++) {
        float dx = npc->position.x - (float)num1393;
        float dy = npc->position.y - (float)num1393;
        rc = dust_new_culled(sim, dx, dy, 28967);
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
        rc = dust_slot6000(sim, &slot);
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
        dust_set_bool(slot, "noGravity", 1u);
        dust_set_bool(slot, "noLight", 1u);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

int tr_npc_ai_style_086(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_086 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_086 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style86_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=86 NPC.cs 28759",
                                (int)type);

    /* NPC.cs 28761-28769. */
    if (npc->alpha > 0) {
        npc->alpha -= 30;
        if (npc->alpha < 0)
            npc->alpha = 0;
    }
    npc->no_gravity = 1;
    npc->no_tile_collide = 1;
    npc->knock_back_resist = 0.0f;
    rc = style86_separate_same_type(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    if (type == 472) {
        rc = style86_type472_spawn(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type == 521) {
        rc = style86_type521_spawn(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->ai[0] == 0.0f) {
        /* NPC.cs 28869-28873. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[0] = 1.0f;
        npc->ai[1] = (float)npc->direction;
    } else if (npc->ai[0] == 1.0f) {
        rc = style86_ai0_fly(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 2.0f) {
        rc = style86_ai0_turn(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 3.0f) {
        rc = style86_ai0_climb(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (type == 521) {
        rc = style86_type521_trail_dust(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style86(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (type == 472) {
        /* VanillaFindFrame ancient vision. NPC.cs 54234-54251. */
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else
            npc->direction = 1;
        if (npc->direction == 1)
            npc->sprite_direction = 1;
        if (npc->direction == -1)
            npc->sprite_direction = -1;
        npc->rotation = (float)atan2((double)(npc->velocity.y
                                              * (float)npc->direction),
                                     (double)(npc->velocity.x
                                              * (float)npc->direction));
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y / num >= 6)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 521) {
        /* VanillaFindFrame lunatic cultist clone. NPC.cs 54800-54814. */
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else
            npc->direction = 1;
        if (npc->direction != 0)
            npc->sprite_direction = npc->direction;
        npc->rotation = (float)atan2((double)(npc->velocity.y
                                              * (float)npc->sprite_direction),
                                     (double)(npc->velocity.x
                                              * (float)npc->sprite_direction))
            + npc->velocity.x * 0.1f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 5.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
            if (type < 0 || type >= 688) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented FindFrame type NPC.cs 54811");
            }
            count = sim->world.npc_frame_count[type];
            if (npc->frame.y / num >= count)
                npc->frame.y = 0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-86 type NPC.cs 54234");
}
