/* Exact port of the inline aiStyle 100 body (ancient light).
 * Oracle: NPC.cs 31097-31165. Census ai_styles.json style=100 AncientLight.
 * Type 522 only. Unknown types fail closed. Dust.NewDust is screen-culled
 * under the dedicated-server fixtures (Dust.cs 164) so those calls do not
 * consume RNG; callers still write Main.dust[6000]. HitEffect on the
 * despawn tick stays fail-closed until a fixture reaches ai[1] >= 5. */

#include "terraria/dust_cull.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style100_types[] = {
    522
};

int tr_npc_style100_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style100_types) / sizeof(k_style100_types[0]); i++) {
        if (k_style100_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize: num = 1f / Length(); X *= num; Y *= num. */
    float inv = 1.0f / vec2_len(x, y);
    *ox = x * inv;
    *oy = y * inv;
}

static void vec2_rotated_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Cos/Sin of double, then float. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = x * c - y * s;
    *oy = x * s + y * c;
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

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Callers still
 * write Main.dust[6000]. Dust.cs 164. */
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

static int dust_set_bool(tr_ck_value_t *slot, const char *name, uint8_t v)
{
    tr_ck_value_t *f;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v ? 1u : 0u;
    return TR_TICK_OK;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
    return TR_TICK_OK;
}

static int dust_mul_velocity(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *f;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x *= scale;
        f->u.vec2.y *= scale;
    }
    return TR_TICK_OK;
}

static int dust_launch_write(tr_tick_sim_t *sim)
{
    tr_ck_value_t *slot;
    int rc;
    int i;

    /* NPC.cs 31126-31133. NewDust is culled; the 13 writes land on slot 6000. */
    for (i = 0; i < 13; i++) {
        rc = dust_slot6000(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        dust_set_bool(slot, "noGravity", 1);
        dust_set_f32(slot, "fadeIn", 1.0f);
        dust_mul_velocity(slot, 4.0f);
        dust_set_bool(slot, "noLight", 1);
    }
    return TR_TICK_OK;
}

static int dust_flight_write(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *pos;
    tr_ck_value_t *vel;
    float dx;
    float dy;
    float nx;
    float ny;
    float len;
    int rc;

    {
        int rc_dc = tr_dust_require_culled_near(sim, npc->position.x, npc->position.y,
                                                npc->width, npc->height, 128, "ai_style_100.c dust_flight_write");
        if (rc_dc != TR_TICK_OK)
            return rc_dc;
    }
    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    dust_set_bool(slot, "noGravity", 1);
    dust_mul_velocity(slot, 0.2f);
    dust_set_f32(slot, "fadeIn", 0.4f);
    if (tr_rng_next_max(&sim->main_rand, 6, 31143u) == 0) {
        dust_mul_velocity(slot, 5.0f);
        dust_set_bool(slot, "noLight", 1);
        return TR_TICK_OK;
    }
    /* DirectionFrom(dust.position) * dust.velocity.Length(). Entity.cs 182. */
    if (!slot)
        return TR_TICK_OK;
    pos = ck_obj_field(slot, "position");
    vel = ck_obj_field(slot, "velocity");
    if (!pos || pos->kind != TR_CK_KIND_VEC2 || !vel || vel->kind != TR_CK_KIND_VEC2)
        return TR_TICK_OK;
    dx = npc->position.x + (float)(npc->width / 2) - pos->u.vec2.x;
    dy = npc->position.y + (float)(npc->height / 2) - pos->u.vec2.y;
    len = vec2_len(vel->u.vec2.x, vel->u.vec2.y);
    vec2_normalize(dx, dy, &nx, &ny);
    vel->u.vec2.x = nx * len;
    vel->u.vec2.y = ny * len;
    return TR_TICK_OK;
}

int tr_npc_ai_style_100(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t n1543;
    float len;
    float min7;
    int32_t next_max;
    float rx;
    float ry;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_100 has no sim");
    if (!tr_npc_style100_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=100 NPC.cs 31097",
                                (int)npc->type);

    /* NPC.cs 31098-31104. velocity.Y == 0 is the grounded / stopped hit. */
    if (npc->velocity.y == 0.0f && npc->ai[0] >= 0.0f) {
        npc->ai[0] = -1.0f;
        npc->ai[1] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }

    /* NPC.cs 31106-31116. */
    if (npc->ai[0] == -1.0f) {
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->position = npc->old_position;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 5.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HitEffect type 522 NPC.cs 67291");
        }
        return TR_TICK_OK;
    }

    /* NPC.cs 31118. ToRotation then (float)Math.PI / 2f. Utils.cs 963. */
    npc->rotation = (float)atan2((double)npc->velocity.y, (double)npc->velocity.x)
        - ((float)3.14159265358979323846 / 2.0f);
    if (npc->type != 522)
        return TR_TICK_OK;

    /* NPC.cs 31122-31134. */
    if (npc->local_ai[0] == 0.0f) {
        npc->local_ai[0] = 1.0f;
        npc->velocity.x = npc->ai[2];
        npc->velocity.y = npc->ai[3];
        rc = tr_dust_require_culled_near(sim, npc->position.x, npc->position.y,
                                         npc->width, npc->height, 128, "NPC.cs 31126");
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_launch_write(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 31136-31152. Next always runs; NewDust is culled. */
    for (n1543 = 0; n1543 < 2; n1543++) {
        len = vec2_len(npc->velocity.x, npc->velocity.y);
        min7 = (7.0f < len) ? 7.0f : len;
        next_max = 10 - tr_f32_to_i32(min7);
        if (tr_rng_next_max(&sim->main_rand, next_max, 31137u) < 1) {
            rc = dust_flight_write(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* NPC.cs 31154-31164. */
    if (npc->ai[0] >= 0.0f) {
        npc->ai[0] += 1.0f;
        if (npc->ai[0] > 60.0f) {
            vec2_rotated_by(npc->velocity.x, npc->velocity.y, (double)npc->ai[1],
                            &rx, &ry);
            npc->velocity.x = rx;
            npc->velocity.y = ry;
        }
        if (npc->ai[0] > 120.0f) {
            npc->velocity.x *= 0.98f;
            npc->velocity.y *= 0.98f;
        }
        if (vec2_len(npc->velocity.x, npc->velocity.y) < 0.2f) {
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style100(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 522 has no VanillaFindFrame case. NPC.cs 50557 switch. */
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
    if (!tr_npc_style100_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-100 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
