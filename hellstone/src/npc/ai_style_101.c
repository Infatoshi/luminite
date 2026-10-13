/* Exact port of the inline aiStyle 101 body (Ancient Doom).
 * Oracle: NPC.cs 31166-31238. Census ai_styles.json style=101.
 * Type 523 Ancient Doom. Unknown types fail closed.
 * FindFrame: NPC.cs 54816-54821. Projectile.NewProjectile type 593 at 31229.
 * HitEffect has no type-523 body; despawn is active=false. NPC.cs 31234-31237. */

#include "terraria/rotate.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style101_types[] = {
    523
};

int tr_npc_style101_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style101_types) / sizeof(k_style101_types[0]); i++) {
        if (k_style101_types[i] == type)
            return 1;
    }
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float mathhelper_clamp(float value, float minv, float maxv)
{
    /* MathHelper.Clamp. FNA MathHelper.cs 150-159. */
    if (value > maxv)
        value = maxv;
    if (value < minv)
        value = minv;
    return value;
}

static float mathhelper_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 237. */
    return a + (b - a) * t;
}

static void rot_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static void rot_by_random(tr_tick_sim_t *sim, float x, float y, double max_radians,
                          uint32_t site, float *ox, float *oy)
{
    /* Utils.RotatedByRandom. Utils.cs 988 (include/terraria/rotate.h). */
    tr_tick_vec2_t r = tr_rotated_by_random(sim, x, y, max_radians, site);

    *ox = r.x;
    *oy = r.y;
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
    return tr_ck_obj_field_fast(obj, name);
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

static void dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void dust_set_vec2(tr_ck_value_t *slot, const char *name, float x, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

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


static int style101_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 31192-31220. Next(6) always runs. RotatedByRandom and the
     * post-NewDust Next/NextFloat runs only on a hit. NewDust is culled. */
    float cx;
    float cy;
    float scale;
    tr_ck_value_t *slot;
    int32_t ds;
    int rc;

    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    scale = npc->scale;
    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;

    if (tr_rng_next_max(&sim->main_rand, 6, 31192u) == 0) {
        float vx;
        float vy;
        float px;
        float py;
        float rx;
        float ry;
        int32_t dist;

        rot_by_random(sim, 0.0f, 1.0f, 6.2831854820251465, 31193u, &vx, &vy);
        rc = dust_real(sim, cx - vx * 20.0f, cy - vy * 20.0f, 0, 0, 27, 0.0f, 0.0f, 0, 1.0f, &slot, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        dust_set_bool(slot, "noGravity", 1u);
        dist = tr_rng_next_range(&sim->main_rand, 10, 21, 31196u);
        px = cx - vx * (float)dist * scale;
        py = cy - vy * (float)dist * scale;
        dust_set_vec2(slot, "position", px, py);
        rot_by(vx, vy, 1.5707963705062866, &rx, &ry);
        dust_set_vec2(slot, "velocity", rx * 4.0f, ry * 4.0f);
        dust_set_f32(slot, "scale",
                     0.5f + (float)tr_rng_next_double(&sim->main_rand, 31198u));
        dust_set_f32(slot, "fadeIn", 0.5f);
        /* The tree pool is still the live copy; mirror the slot into
         * sim->dust[] for the typed readers landing later. */
        rc = tr_world_dust_typed_sync_slot(sim, ds);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (tr_rng_next_max(&sim->main_rand, 6, 31202u) == 0) {
        float vx;
        float vy;
        float rx;
        float ry;

        rot_by_random(sim, 0.0f, 1.0f, 6.2831854820251465, 31203u, &vx, &vy);
        rc = dust_real(sim, cx - vx * 30.0f, cy - vy * 30.0f, 0, 0, 240, 0.0f, 0.0f, 0, 1.0f, &slot, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        dust_set_bool(slot, "noGravity", 1u);
        dust_set_vec2(slot, "position", cx - vx * 20.0f * scale,
                      cy - vy * 20.0f * scale);
        rot_by(vx, vy, -1.5707963705062866, &rx, &ry);
        dust_set_vec2(slot, "velocity", rx * 2.0f, ry * 2.0f);
        dust_set_f32(slot, "scale",
                     0.5f + (float)tr_rng_next_double(&sim->main_rand, 31208u));
        dust_set_f32(slot, "fadeIn", 0.5f);
        /* The tree pool is still the live copy; mirror the slot into
         * sim->dust[] for the typed readers landing later. */
        rc = tr_world_dust_typed_sync_slot(sim, ds);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (tr_rng_next_max(&sim->main_rand, 6, 31212u) == 0) {
        float vx;
        float vy;

        rot_by_random(sim, 0.0f, 1.0f, 6.2831854820251465, 31213u, &vx, &vy);
        rc = dust_real(sim, cx - vx * 30.0f, cy - vy * 30.0f, 0, 0, 240, 0.0f, 0.0f, 0, 1.0f, &slot, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        dust_set_vec2(slot, "position", cx - vx * 20.0f * scale,
                      cy - vy * 20.0f * scale);
        dust_set_vec2(slot, "velocity", 0.0f, 0.0f);
        dust_set_f32(slot, "scale",
                     0.5f + (float)tr_rng_next_double(&sim->main_rand, 31217u));
        dust_set_f32(slot, "fadeIn", 0.5f);
        dust_set_bool(slot, "noLight", 1u);
        /* The tree pool is still the live copy; mirror the slot into
         * sim->dust[] for the typed readers landing later. */
        rc = tr_world_dust_typed_sync_slot(sim, ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int fire_doom_bolt(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          float vx, float vy)
{
    int32_t slot;
    tr_tick_projectile_t *proj;
    int rc;

    /* Projectile.NewProjectile type 593. NPC.cs 31229.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 73997.
     * NPCtoBanner(523) is 0. Item.cs 2636-2640. */
    rc = tr_projectile_new(sim, npc_center_x(npc), npc_center_y(npc), vx, vy,
                           593, npc->damage, 0.0f, sim->world.my_player,
                           0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_101 NewProjectile slot %d NPC.cs 31229",
                                (int)slot);
    proj = &sim->projectiles[slot];
    proj->original_damage = proj->damage;
    proj->banner_id_to_respond_to = 0;
    return TR_TICK_OK;
}

static int hit_effect_type523(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* VanillaHitEffect. NPC.cs 66064. Type 523 has no type-specific body.
     * daybreak death dust stays fail-closed. NPC.cs 66142. */
    if (!npc->active)
        return TR_TICK_OK;
    if (npc->daybreak && npc->life <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect daybreak NPC.cs 66142");
    (void)sim;
    return TR_TICK_OK;
}

int tr_npc_ai_style_101(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num1545 = 420.0f;
    float num1546 = 120.0f;
    int32_t num1547 = 1;
    float value11 = 0.0f;
    float value12 = 1.0f;
    float num1548 = 4.0f;
    int flag97;
    int32_t parent_i;
    const tr_tick_npc_t *parent;
    int parent_active;
    int32_t parent_type;
    int32_t parent_life;
    int32_t parent_life_max;
    float num1549;
    float cx;
    float cy;
    float theta;
    float cos_y;
    int rc;
    int32_t i;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_101 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_101 has no checkpoint");
    if (!tr_npc_style101_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=101 NPC.cs 31166",
                                (int)npc->type);

    /* NPC.cs 31173. (int)ai[0] indexes Main.npc. */
    parent_i = tr_f32_to_i32(npc->ai[0]);
    if (parent_i < 0 || parent_i >= TR_TICK_CS_MAX_NPCS)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_101 parent index %d NPC.cs 31173",
                                (int)parent_i);
    if (parent_i < sim->npc_count && parent_i < TR_TICK_SIM_NPC_CAP) {
        parent = &sim->npcs[parent_i];
        parent_active = parent->active ? 1 : 0;
        parent_type = parent->type;
        parent_life = parent->life;
        parent_life_max = parent->life_max;
    } else {
        parent_active = 0;
        parent_type = 0;
        parent_life = 0;
        parent_life_max = 0;
    }

    flag97 = (!(npc->ai[1] >= 0.0f) || !parent_active) ? 1 : 0;
    if (parent_type == 439) {
        /* NPC.cs 31175-31179. */
        if (parent_life < parent_life_max / 2)
            num1547 = 2;
        if (parent_life < parent_life_max / 4)
            num1547 = 3;
    } else {
        flag97 = 1;
    }

    npc->ai[1] += (float)num1547;
    num1549 = mathhelper_clamp(npc->ai[1] / num1546, 0.0f, 1.0f);
    /* position = Center; scale = Lerp; Center = position. NPC.cs 31188-31190. */
    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    npc->position.x = cx;
    npc->position.y = cy;
    npc->scale = mathhelper_lerp(value11, value12, num1549);
    npc->position.x = cx - (float)(npc->width / 2);
    npc->position.y = cy - (float)(npc->height / 2);
    npc->alpha = tr_f32_to_i32(255.0f - num1549 * 255.0f);

    rc = style101_dust(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;

    /* NPC.cs 31222-31223. (float)Math.PI / 60f and UnitY.RotatedBy. */
    npc->local_ai[0] += (float)3.14159265358979323846 / 60.0f;
    theta = npc->ai[1] * ((float)3.14159265358979323846 * 2.0f) / 60.0f;
    rot_by(0.0f, 1.0f, (double)theta, &cx, &cos_y);
    npc->local_ai[1] = 0.25f + cos_y * 0.25f;

    if (npc->ai[1] >= num1545) {
        flag97 = 1;
        if (sim->world.net_mode != 1) {
            for (i = 0; i < 4; i++) {
                float vx;
                float vy;
                float ang;

                ang = ((float)3.14159265358979323846 / 2.0f) * (float)i;
                rot_by(0.0f, 0.0f - num1548, (double)ang, &vx, &vy);
                rc = fire_doom_bolt(sim, npc, vx, vy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    if (flag97) {
        rc = hit_effect_type523(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style101(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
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
    if (!tr_npc_style101_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-101 type NPC.cs 54816");
    }
    if (type < 0 || type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 54816");
    }
    count = sim->world.npc_frame_count[type];
    /* VanillaFindFrame type 523. NPC.cs 54816-54821. */
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 6.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
        if (count != 0 && npc->frame.y / num >= count)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
