/* Exact port of the inline aiStyle 95 body (small star cell).
 * Oracle: NPC.cs 30576-30620. Census ai_styles.json style=95 type 406.
 * Transform(405) at ai[0] >= 300 stays fail-closed until a fixture reaches it.
 * Dust.NewDust is culled off-screen / netMode 2 with no RNG; Next(2) and
 * NextDouble still run. Dust.cs 144-165. */

#include "terraria/npc/npc_ai.h"

#include "terraria/checkpoint.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style95_types[] = {
    406
};

int tr_npc_style95_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style95_types) / sizeof(k_style95_types[0]); i++) {
        if (k_style95_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)(x * x + y * y));
}

static float clamp_f32(float v, float lo, float hi)
{
    /* Microsoft.Xna.Framework.MathHelper.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}


static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
/* Dust.NewDust through the shared pool; *out is Main.dust[slot] (6000 when
 * culled). Critters lane. */
static int dust_real(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type,
                     float sx, float sy, int32_t alpha, float scale, tr_ck_value_t **out,
                     int32_t *out_ds)
{
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, x, y, w, h, type, sx, sy, alpha, 0, 0, 0, 0, scale, &ds);
    *out = tr_npc_dust_obj(sim, ds);
    *out_ds = ds;
    return rc;
}



static int dust_mutate_style95(tr_ck_value_t *slot, float vel_x, float vel_y,
                               float scale)
{
    tr_ck_value_t *f;

    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "position");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x -= 2.0f;
        f->u.vec2.y -= 2.0f;
    }
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = vel_x;
        f->u.vec2.y = vel_y;
    }
    f = ck_obj_field(slot, "noGravity");
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = 1u;
    f = ck_obj_field(slot, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = scale;
    /* customData is schema-skipped. NPC.cs 30618. */
    return TR_TICK_OK;
}

static int style95_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num1488)
{
    float center_x;
    float center_y;
    int32_t num1490;
    int32_t num1491;
    int rc;

    /* NPC.cs 30598-30619. */
    center_x = npc->position.x + (float)(npc->width / 2);
    center_y = npc->position.y + (float)(npc->height / 2);
    num1490 = tr_f32_to_i32(npc->ai[0] / (num1488 / 2.0f));
    for (num1491 = 0; num1491 < num1490 + 1; num1491++) {
        if (tr_rng_next_max(&sim->main_rand, 2, 30602u) != 0) {
            float num1493;
            float ang;
            float radius;
            float dir_x;
            float dir_y;
            float vec_x;
            float vec_y;
            float dx;
            float dy;
            float inv;
            float scale_v;
            tr_ck_value_t *slot;
            int32_t ds;

            num1493 = 0.4f;
            if (num1491 % 2 == 1)
                num1493 = 0.65f;
            /* (float)NextDouble() * ((float)Math.PI * 2f). NPC.cs 30610. */
            ang = (float)tr_rng_next_double(&sim->main_rand, 30610u)
                * ((float)3.14159265358979323846 * 2.0f);
            radius = 12.0f - (float)(num1490 * 2);
            /* Utils.ToRotationVector2. Utils.cs 964. */
            dir_x = (float)cos((double)ang);
            dir_y = (float)sin((double)ang);
            vec_x = center_x + dir_x * radius;
            vec_y = center_y + dir_y * radius;
            rc = dust_real(sim, vec_x - 12.0f, vec_y - 12.0f, 24, 24, 226, npc->velocity.x / 2.0f, npc->velocity.y / 2.0f, 0, 1.0f, &slot, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dx = center_x - vec_x;
            dy = center_y - vec_y;
            inv = 1.0f / vec2_len(dx, dy);
            /* Normalize(...) * 1.5f * (10f - num1490 * 2f) / 10f, left to
             * right; FNA Vector2 / float multiplies by 1 / divider. */
            scale_v = 10.0f - (float)num1490 * 2.0f;
            rc = dust_mutate_style95(slot, dx * inv * 1.5f * scale_v * (1.0f / 10.0f),
                                     dy * inv * 1.5f * scale_v * (1.0f / 10.0f), num1493);
            if (rc != TR_TICK_OK)
                return rc;
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_095(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    float num1488;
    float num1489;
    float len;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_095 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_095 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style95_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=95 NPC.cs 30576",
                                (int)type);

    /* NPC.cs 30577-30582. */
    num1488 = 300.0f;
    len = vec2_len(npc->velocity.x, npc->velocity.y);
    if (len > 4.0f) {
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
    }
    npc->velocity.x *= 0.99f;
    npc->velocity.y *= 0.99f;
    npc->ai[0] += 1.0f;
    num1489 = clamp_f32(npc->ai[0] / num1488, 0.0f, 1.0f);
    npc->scale = 1.0f + 0.3f * num1489;
    if (npc->ai[0] >= num1488) {
        /* Transform(405). NPC.cs 30586-30592 (critters lane). */
        if (sim->world.net_mode != 1) {
            rc = tr_npc_transform(sim, npc, 405);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }

    npc->rotation += npc->velocity.x * 0.1f;
    if (!(npc->ai[0] > 20.0f))
        return TR_TICK_OK;

    rc = style95_dust(sim, npc, num1488);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style95(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    type = npc->type;
    if (!tr_npc_style95_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-95 type NPC.cs 53752");
    }
    if (type < 0 || type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 53752");
    }
    count = sim->world.npc_frame_count[type];
    /* VanillaFindFrame star cells. NPC.cs 53752-53760. */
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 4.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        if (npc->frame.y / num >= count)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
