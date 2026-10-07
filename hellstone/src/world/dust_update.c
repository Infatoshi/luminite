/* Dust.UpdateDust. Dust.cs 406-2016. Off-screen NewDust never activates a
 * slot, so only dust spawned on screen reaches here. Types without a port
 * fail closed; Lighting is presentation; ModDust and ChildSafety
 * (Disabled = true, ChildSafety.cs 22) are no-ops. */

#include "world_update_priv.h"

#include "terraria/tick_checkpoint.h"
#include "terraria/world/dust_update.h"

enum { TR_DUST_POOL = 6000 };

static tr_ck_value_t *obj_get(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static tr_ck_value_t *dust_pool(tr_tick_sim_t *sim)
{
    int s;
    if (!sim->ck)
        return NULL;
    for (s = 0; s < 2; s++) {
        tr_ck_section_t *sec = &sim->ck->bin_section[s == 0 ? TR_TICK_SEC_COLLECTIONS : 3];
        int32_t i;
        for (i = 0; i < sec->field_count; i++) {
            if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0)
                return &sec->fields[i].value;
        }
    }
    return NULL;
}

/* Every type Dust.UpdateDust names (Dust.cs 406-2016, scanned for
 * dust.type ==, !=, ranges and the 299-301/305 test). Types not listed take
 * only the generic arms. */
static const int16_t k_dust_named[] = {
    5, 6, 14, 15, 16, 20, 21, 27, 29, 31, 32, 33, 34, 35, 41, 43,
    44, 45, 46, 52, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66,
    67, 68, 70, 71, 72, 73, 74, 75, 76, 79, 86, 87, 88, 89, 90, 91,
    92, 98, 99, 100, 101, 102, 103, 104, 105, 107, 110, 111, 112, 113, 114, 123,
    124, 127, 130, 131, 132, 133, 134, 135, 139, 140, 141, 142, 143, 152, 154, 156,
    157, 158, 159, 160, 162, 163, 164, 168, 169, 170, 172, 173, 174, 175, 182, 184,
    185, 186, 187, 188, 204, 205, 206, 211, 213, 218, 219, 220, 221, 222, 223, 226,
    228, 229, 230, 231, 234, 235, 240, 242, 244, 245, 246, 247, 254, 255, 258, 259,
    260, 261, 262, 263, 264, 266, 267, 268, 269, 270, 271, 272, 273, 274, 278, 279,
    284, 286, 288, 292, 293, 294, 295, 296, 297, 298, 299, 300, 301, 302, 303, 304,
    305, 306, 307, 308, 309, 310, 311, 312, 313, 322,
};

static int dust_supported(int32_t type)
{
    size_t k;
    /* Named types with a ported arm below. */
    if (type == 5 || type == 58 || type == 228 || type == 278)
        return 1;
    for (k = 0; k < sizeof(k_dust_named) / sizeof(k_dust_named[0]); k++)
        if (k_dust_named[k] == type)
            return 0;
    return type >= 0;
}

/* WorldGen.SolidTile(Framing.GetTileSafely(position)). */
static int solid_at(const tr_tick_sim_t *sim, float px, float py)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t x = tr_f32_to_i32(px) >> 4;
    int32_t y = tr_f32_to_i32(py) >> 4;
    uint16_t t;
    if (!wu_in_array(w, x, y) || !wu_active(w, x, y))
        return 0;
    t = wu_type(w, x, y);
    return wu_solid(sim, t) && !wu_solid_top(sim, t) && !wu_half(w, x, y)
        && wu_slope(w, x, y) == 0 && !wu_inactive(w, x, y);
}

int tr_world_update_dust(tr_tick_sim_t *sim)
{
    tr_ck_value_t *pool = dust_pool(sim);
    int32_t i, n, maxdraw;
    float dcount = sim->world.dust_d_count;

    if (sim->world.net_mode == 2 || !pool || pool->kind != TR_CK_KIND_ARRAY)
        return TR_TICK_OK;
    n = pool->n < TR_DUST_POOL ? pool->n : TR_DUST_POOL;
    maxdraw = sim->world.max_dust_to_draw;
    for (i = 0; i < n; i++) {
        tr_ck_value_t *d = &pool->u.seq.items[i];
        tr_ck_value_t *act = obj_get(d, "active");
        tr_ck_value_t *tv, *pv, *vv, *sv, *rv, *fv, *ng, *nl, *nle;
        int32_t type;
        float num113 = 0.1f;
        int nograv;

        if (!act || act->kind != TR_CK_KIND_BOOL)
            continue;
        if (i >= maxdraw) {
            act->b = 0;
            continue;
        }
        if (!act->b)
            continue;
        dcount += 1.0f;
        tv = obj_get(d, "type");
        pv = obj_get(d, "position");
        vv = obj_get(d, "velocity");
        sv = obj_get(d, "scale");
        rv = obj_get(d, "rotation");
        fv = obj_get(d, "fadeIn");
        ng = obj_get(d, "noGravity");
        nl = obj_get(d, "noLight");
        nle = obj_get(d, "noLightEmittence");
        if (!tv || !pv || !vv || !sv || !rv || !fv || !ng || !nl || !nle
            || pv->kind != TR_CK_KIND_VEC2 || vv->kind != TR_CK_KIND_VEC2
            || sv->kind != TR_CK_KIND_F32 || rv->kind != TR_CK_KIND_F32
            || fv->kind != TR_CK_KIND_F32 || ng->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] fields Dust.cs 416", (int)i);
        type = tv->u.i32;
        if (!dust_supported(type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.UpdateDust type=%d Dust.cs 406", (int)type);
        if (sv->u.f32 > 10.0f)
            act->b = 0;
        pv->u.vec2.x += vv->u.vec2.x;
        pv->u.vec2.y += vv->u.vec2.y;
        nograv = ng->b != 0;
        /* Main chain Dust.cs 810-1580. */
        if (type == 228) {
            if (!nograv)
                vv->u.vec2.y += 0.05f;
        } else if (type == 58) {
            vv->u.vec2.y *= 0.98f;
            vv->u.vec2.x *= 0.98f;
            if (!nle->b && nl->b) {
                vv->u.vec2.x *= 0.95f;
                vv->u.vec2.y *= 0.95f;
            }
        } else if (!nograv) {
            vv->u.vec2.y += 0.1f;
        }
        if (type == 5)
            sv->u.f32 -= 0.04f; /* Dust.cs 1581 */
        vv->u.vec2.x *= 0.99f; /* Dust.cs 1770 */
        rv->u.f32 += vv->u.vec2.x * 0.5f; /* Dust.cs 1777 */
        if (fv->u.f32 > 0.0f && fv->u.f32 < 100.0f) {
            sv->u.f32 += 0.03f;
            if (sv->u.f32 > fv->u.f32)
                fv->u.f32 = 0.0f;
        } else {
            sv->u.f32 -= 0.01f;
        }
        /* Second chain Dust.cs 1817-1957. */
        if (type == 278) {
            if (nograv) {
                vv->u.vec2.x *= 0.93f;
                vv->u.vec2.y *= 0.93f;
                if (fv->u.f32 == 0.0f)
                    sv->u.f32 += 0.0025f;
            } else {
                vv->u.vec2.x *= 0.95f;
                vv->u.vec2.y *= 0.95f;
                sv->u.f32 -= 0.0025f;
            }
            if (solid_at(sim, pv->u.vec2.x, pv->u.vec2.y) && fv->u.f32 == 0.0f && !nograv) {
                sv->u.f32 *= 0.9f;
                vv->u.vec2.x *= 0.25f;
                vv->u.vec2.y *= 0.25f;
            }
        } else if (nograv) {
            vv->u.vec2.x *= 0.92f;
            vv->u.vec2.y *= 0.92f;
            if (fv->u.f32 == 0.0f)
                sv->u.f32 -= 0.04f;
        }
        if (pv->u.vec2.y > sim->world.screen_position.y + (float)sim->world.screen_height)
            act->b = 0;
        /* dCount is a whole number inside the loop, so the 0.5-0.9 steps
         * never fire. Dust.cs 1962-1991. */
        if ((double)dcount == 0.5 || (double)dcount == 0.6 || (double)dcount == 0.7
            || (double)dcount == 0.8 || (double)dcount == 0.9)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.UpdateDust dCount step Dust.cs 1962");
        if (sv->u.f32 < num113)
            act->b = 0;
    }
    /* num is never counted, so dCount ends at 0. Dust.cs 2002-2014. */
    sim->world.dust_d_count = 0.0f;
    return TR_TICK_OK;
}
