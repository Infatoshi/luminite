/* Exact port of AI_047_GolemFist.
 * Oracle: NPC.cs 12493-12709, dispatched at VanillaAI_Inner 22259-22262.
 * Census types 247 Golem Fist (left) and 248 Golem Fist (right).
 * Unknown types fail closed.
 * Fixtures reach the body-anchored snap (ai[0]==0), punch wind-up
 * (ai[0]==1), launch (ai[0]==2 start), and return-to-body (ai[0]==2
 * distance). getGoodWorld, missing golemBoss StrikeNPCNoInteraction,
 * and ai[0]==3 chase stay fail-closed. Dust.NewDust is culled off-screen
 * (netMode 0, screen at origin) and NewDustPerfect still writes
 * Main.dust[6000]. PlaySound is presentation. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/dust_cull.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style47_types[] = {
    247, 248
};

int tr_npc_style47_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style47_types) / sizeof(k_style47_types[0]); i++) {
        if (k_style47_types[i] == type)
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

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void next_vector2_circular(tr_tick_sim_t *sim, float half_w, float half_h,
                                  uint32_t site, float *out_x, float *out_y)
{
    /* Utils.NextVector2Circular. Utils.cs 762-763. */
    float two_pi;
    float ang;
    float mag;
    double rad;

    two_pi = (float)3.14159265358979323846 * 2.0f;
    ang = two_pi * rng_next_float(sim, site);
    mag = rng_next_float(sim, site);
    rad = (double)ang;
    *out_x = (float)cos(rad) * half_w * mag;
    *out_y = (float)sin(rad) * half_h * mag;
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

static int ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int dust_slot_6000(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_value_t *dusts;
    int sec;

    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "collections section");
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts || (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDustPerfect Dust.cs 100");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length");
    if (dusts->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &dusts->u.seq.items[6000];
    return TR_TICK_OK;
}

/* NewDustPerfect after a culled NewDust. Dust.cs 98-105 / 164. */
static int dust_perfect_windup(tr_tick_sim_t *sim, float px, float py,
                               float vx, float vy)
{
    tr_ck_value_t *slot;
    int rc;

    rc = tr_dust_require_culled(sim, px, py, "NewDustPerfect NPC AI_047");
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_slot_6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (ck_set_vec2(slot, "position", px, py) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    if (ck_set_vec2(slot, "velocity", vx, vy) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    if (ck_set_f32(slot, "fadeIn", 1.5f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].fadeIn");
    if (ck_set_f32(slot, "scale", 0.5f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");
    if (ck_set_bool(slot, "noGravity", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    return TR_TICK_OK;
}

static int dust_perfect_launch(tr_tick_sim_t *sim, float px, float py,
                               float vx, float vy)
{
    tr_ck_value_t *slot;
    int rc;

    rc = tr_dust_require_culled(sim, px, py, "NewDustPerfect NPC AI_047");
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_slot_6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (ck_set_vec2(slot, "position", px, py) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    if (ck_set_vec2(slot, "velocity", vx, vy) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    if (ck_set_f32(slot, "scale", 2.0f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");
    return TR_TICK_OK;
}

/* NPC.GetMyBalance. NPC.cs 11791-11797. Classic / 1-player returns 1. */
static int style47_get_my_balance(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                  float *out)
{
    if (npc->stats_are_scaled_for_this_many_players <= 1) {
        *out = 1.0f;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented GetMyBalance scaled NPC.cs 11795");
}

int tr_npc_ai_style_047(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num;
    int32_t ti;
    int32_t gb;
    int32_t n;
    tr_tick_player_t *pl;
    tr_tick_npc_t *body;
    float body_cx;
    float body_cy;
    float fist_cx;
    float fist_cy;
    float pl_cx;
    float pl_cy;
    float vx;
    float vy;
    float num2;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_047 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_047 has no checkpoint");
    if (!tr_npc_style47_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_047 type=%d NPC.cs 12493",
                                (int)npc->type);
    if (sim->world.get_good_world)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented getGoodWorld AI_047 NPC.cs 12496");

    rc = style47_get_my_balance(sim, npc, &num);
    if (rc != TR_TICK_OK)
        return rc;

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_047 target %d NPC.cs 12499", (int)ti);

    /* NPC.cs 12499-12500. */
    if (((pl->zone4.value & (uint8_t)(1u << 5)) == 0
         && (pl->zone1.value & (uint8_t)(1u << 4)) == 0)
        || (double)entity_center_y(pl->position.y, pl->height)
            < sim->world.world_surface * 16.0)
        num *= 2.0f;

    /* NPC.cs 12502-12505. */
    gb = sim->world.npc_golem_boss;
    if (gb < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StrikeNPCNoInteraction AI_047 NPC.cs 12503");

    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (gb >= n || gb >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_047 golemBoss %d NPC.cs 12516", (int)gb);
    body = &sim->npcs[gb];

    /* NPC.cs 12507-12513. */
    if (npc->alpha > 0) {
        npc->alpha -= 10;
        if (npc->alpha < 0)
            npc->alpha = 0;
        npc->ai[1] = 0.0f;
    }

    /* NPC.cs 12515-12520. Player captured before later TargetClosest. */
    body_cx = entity_center_x(body->position.x, body->width);
    body_cy = entity_center_y(body->position.y, body->height);
    fist_cx = entity_center_x(npc->position.x, npc->width);
    fist_cy = entity_center_y(npc->position.y, npc->height);
    vx = body_cx + body->velocity.x;
    vy = body_cy + body->velocity.y + -9.0f * npc->scale;
    vx += (float)((npc->type == 247) ? (-84) : 78) * npc->scale;
    {
        float dx = vx - fist_cx;
        float dy = vy - fist_cy;
        num2 = vec2_len(dx, dy);

        if (npc->ai[0] == 0.0f) {
            float num3;
            float x;
            float y;
            float num4;

            /* NPC.cs 12521-12573. */
            npc->no_tile_collide = 1;
            num3 = 14.0f;
            if (npc->life < npc->life_max / 2)
                num3 += 3.0f;
            if (npc->life < npc->life_max / 4)
                num3 += 3.0f;
            if (body->life < body->life_max)
                num3 += 8.0f;
            num3 *= (num + 3.0f) / 4.0f;
            if (num3 > 32.0f)
                num3 = 32.0f;
            x = dx;
            y = dy;
            num4 = num2;
            if (num4 < 12.0f + num3) {
                float num5;

                npc->rotation = 0.0f;
                npc->velocity.x = x;
                npc->velocity.y = y;
                num5 = num;
                npc->ai[1] += num5;
                if (npc->life < npc->life_max / 2)
                    npc->ai[1] += num5;
                if (npc->life < npc->life_max / 4)
                    npc->ai[1] += num5;
                if (body->life < body->life_max)
                    npc->ai[1] += 10.0f * num5;
                if (npc->ai[1] >= 60.0f) {
                    rc = tr_npc_target_closest(sim, npc, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                    pl = player_at(sim, npc->target);
                    if (!pl)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                                "AI_047 punch target NPC.cs 12556");
                    pl_cx = entity_center_x(pl->position.x, pl->width);
                    fist_cx = entity_center_x(npc->position.x, npc->width);
                    if ((npc->type == 247 && fist_cx + 100.0f > pl_cx)
                        || (npc->type == 248 && fist_cx - 100.0f < pl_cx)) {
                        npc->ai[1] = 0.0f;
                        npc->ai[0] = 1.0f;
                    } else {
                        npc->ai[1] = 0.0f;
                    }
                }
            } else {
                num4 = num3 / num4;
                npc->velocity.x = x * num4;
                npc->velocity.y = y * num4;
                npc->rotation = (float)atan2((double)(0.0f - npc->velocity.y),
                                             (double)(0.0f - npc->velocity.x));
                if (npc->type == 247)
                    npc->rotation = (float)atan2((double)npc->velocity.y,
                                                 (double)npc->velocity.x);
            }
        } else if (npc->ai[0] == 1.0f) {
            /* NPC.cs 12575-12625. */
            npc->ai[1] += 1.0f;
            npc->position.x = vx - (float)(npc->width / 2);
            npc->position.y = vy - (float)(npc->height / 2);
            npc->rotation = 0.0f;
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            if (npc->ai[1] <= 15.0f) {
                float v3x;
                float v3y;
                float v4x;
                float v4y;
                float v5x;
                float v5y;
                float cx;
                float cy;

                /* for (int i = 0; i < 1; i++) one iteration. NPC.cs 12581. */
                next_vector2_circular(sim, 80.0f, 80.0f, 12582u, &v3x, &v3y);
                v4x = v3x * -1.0f * 0.05f;
                v4y = v3y * -1.0f * 0.05f;
                next_vector2_circular(sim, 20.0f, 20.0f, 12584u, &v5x, &v5y);
                cx = entity_center_x(npc->position.x, npc->width);
                cy = entity_center_y(npc->position.y, npc->height);
                rc = dust_perfect_windup(sim, cx + v4x + v3x + v5x,
                                         cy + v4y + v3y + v5y, v4x, v4y);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (npc->ai[1] >= 30.0f) {
                float num6;
                float num7;
                float num8;
                float num9;
                float cx;
                float cy;

                npc->no_tile_collide = 1;
                npc->collide_x = 0;
                npc->collide_y = 0;
                npc->ai[0] = 2.0f;
                npc->ai[1] = 0.0f;
                num6 = 12.0f;
                if (npc->life < npc->life_max / 2)
                    num6 += 4.0f;
                if (npc->life < npc->life_max / 4)
                    num6 += 4.0f;
                if (body->life < body->life_max)
                    num6 += 10.0f;
                num6 *= (num + 3.0f) / 4.0f;
                if (num6 > 48.0f)
                    num6 = 48.0f;
                cx = entity_center_x(npc->position.x, npc->width);
                cy = entity_center_y(npc->position.y, npc->height);
                pl = player_at(sim, npc->target);
                if (!pl)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                            "AI_047 launch target NPC.cs 12616");
                num7 = entity_center_x(pl->position.x, pl->width) - cx;
                num8 = entity_center_y(pl->position.y, pl->height) - cy;
                num9 = (float)sqrt((double)(num7 * num7 + num8 * num8));
                num9 = num6 / num9;
                npc->velocity.x = num7 * num9;
                npc->velocity.y = num8 * num9;
                npc->rotation = (float)atan2((double)npc->velocity.y,
                                             (double)npc->velocity.x);
                if (npc->type == 247)
                    npc->rotation = (float)atan2((double)(0.0f - npc->velocity.y),
                                                 (double)(0.0f - npc->velocity.x));
            }
        } else if (npc->ai[0] == 2.0f) {
            float abs_vx;
            float abs_vy;

            /* NPC.cs 12627-12668. getGoodWorld tile loop is behind the
             * earlier getGoodWorld fail-closed. PlaySound is presentation. */
            npc->ai[1] += 1.0f;
            if (tr_rng_next_max(&sim->main_rand, 2, 12644u) == 0) {
                float v7x;
                float v7y;
                float v8x;
                float v8y;
                float cx;
                float cy;

                v7x = npc->velocity.x * 0.5f;
                v7y = npc->velocity.y * 0.5f;
                next_vector2_circular(sim, 20.0f, 20.0f, 12647u, &v8x, &v8y);
                cx = entity_center_x(npc->position.x, npc->width);
                cy = entity_center_y(npc->position.y, npc->height);
                rc = dust_perfect_launch(sim, cx + v7x + v8x, cy + v7y + v8y,
                                         v7x, v7y);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            abs_vx = npc->velocity.x < 0.0f ? -npc->velocity.x : npc->velocity.x;
            abs_vy = npc->velocity.y < 0.0f ? -npc->velocity.y : npc->velocity.y;
            fist_cx = entity_center_x(npc->position.x, npc->width);
            fist_cy = entity_center_y(npc->position.y, npc->height);
            pl_cx = entity_center_x(pl->position.x, pl->width);
            pl_cy = entity_center_y(pl->position.y, pl->height);
            if (abs_vx > abs_vy) {
                if (npc->velocity.x > 0.0f && fist_cx > pl_cx)
                    npc->no_tile_collide = 0;
                if (npc->velocity.x < 0.0f && fist_cx < pl_cx)
                    npc->no_tile_collide = 0;
            } else {
                if (npc->velocity.y > 0.0f && fist_cy > pl_cy)
                    npc->no_tile_collide = 0;
                if (npc->velocity.y < 0.0f && fist_cy < pl_cy)
                    npc->no_tile_collide = 0;
            }
            if (num2 > 700.0f || npc->collide_x || npc->collide_y) {
                npc->no_tile_collide = 1;
                npc->ai[0] = 0.0f;
            }
        } else {
            /* NPC.cs 12670-12672. ai[0]==3 chase is unreached. */
            if (npc->ai[0] != 3.0f)
                return TR_TICK_OK;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_047 ai[0]==3 NPC.cs 12670");
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style47(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame has no type 247/248 case; only netOffset. NPC.cs 58685. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style47_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-47 type NPC.cs 55401");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
