/* Exact port of the inline aiStyle 82 body (Moon Leech Clot).
 * Oracle: NPC.cs 28260-28371. Census ai_styles.json style=82 type 401.
 * Unknown types fail closed. Heal-and-despawn at ai[2] >= 90 stays
 * fail-closed until a fixture reaches NPC.cs 28274. Dust.NewDust is
 * screen-culled with no RNG (Dust.cs 144-165). HitEffect type 401 has
 * no type-specific body. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style82_types[] = {
    401
};

int tr_npc_style82_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style82_types) / sizeof(k_style82_types[0]); i++) {
        if (k_style82_types[i] == type)
            return 1;
    }
    return 0;
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-77. width/2 is integer division. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

/* Dust.NewDust screen-cull. Dust.cs 144-165. Returns 1 if the call is a
 * no-op with no RNG. */
static int dust_newdust_culled(const tr_tick_sim_t *sim, float px, float py)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen)
        return 1;
    if (sim->world.net_mode == 2)
        return 1;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(px);
    vy = tr_f32_to_i32(py);
    return !rect_intersects(rx, ry, rw, rh, vx, vy, 10, 10);
}

static void rot_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = x * c - y * s;
    *oy = x * s + y * c;
}

static int hit_effect_type401(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* VanillaHitEffect. NPC.cs 66064. Type 401 has no type-specific body. */
    if (!npc->active)
        return TR_TICK_OK;
    if (npc->town_npc && npc->life <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect townNPC NPC.cs 66069");
    if (npc->daybreak && npc->life <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect daybreak NPC.cs 66142");
    return TR_TICK_OK;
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

/* Dust.NewDust screen-cull returns 6000; callers still write Main.dust[6000]. */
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
        f->b = v ? 1u : 0u;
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

static int style82_dust_ring(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                             float spin_x, float spin_y, int32_t count,
                             int first_ring, uint32_t site)
{
    int32_t i;
    float cx;
    float cy;
    float rx;
    float ry;
    float ang;
    float px;
    float py;
    tr_ck_value_t *slot;
    int rc;

    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    for (i = 0; i < count; i++) {
        /* NPC.cs 28356 / 28365. (float)i * ((float)Math.PI * 2f) / 6f. */
        ang = (float)i * ((float)3.14159265358979323846 * 2.0f) / 6.0f;
        rot_by(spin_x, spin_y, (double)ang, &rx, &ry);
        px = cx - 4.0f + rx;
        py = cy - 4.0f + ry;
        if (!dust_newdust_culled(sim, px, py))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust AI_082 NPC.cs %u",
                                    site);
        rc = dust_slot6000(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (first_ring) {
            /* NPC.cs 28357-28360. customData is schema-skipped. */
            /* -Vector2.UnitY. Unary minus of +0 is -0. FNA Vector2.cs. */
            dust_set_vec2(slot, "velocity", -0.0f, -1.0f);
            dust_set_bool(slot, "noGravity", 1);
            dust_set_f32(slot, "scale", 0.7f);
        } else {
            /* NPC.cs 28366-28368. */
            dust_set_bool(slot, "noGravity", 1);
            dust_set_f32(slot, "scale", 1.5f);
        }
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_082(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num1308 = 90.0f;
    float vector240_y = 216.0f;
    int32_t num1309;
    int32_t num1310;
    const tr_tick_npc_t *parent;
    const tr_tick_projectile_t *proj;
    float t;
    float ax;
    float ay;
    float bx;
    float by;
    float cx;
    float cy;
    float spin_x;
    float spin_y;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_082 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_082 has no checkpoint");
    if (!tr_npc_style82_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=82 NPC.cs 28261",
                                (int)npc->type);

    /* NPC.cs 28262-28265. (int)Math.Abs(ai[0]) - 1. */
    num1309 = tr_f32_to_i32(fabsf(npc->ai[0])) - 1;
    num1310 = tr_f32_to_i32(npc->ai[1]);
    if (num1309 < 0 || num1309 >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_082 parent index NPC.cs 28266");
    parent = &sim->npcs[num1309];
    /* NPC.cs 28266-28270. */
    if (!parent->active || parent->type != 396) {
        npc->life = 0;
        rc = hit_effect_type401(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
        return TR_TICK_OK;
    }

    /* NPC.cs 28273-28274. */
    npc->ai[2] += 1.0f;
    if (npc->ai[2] >= num1308) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_082 heal Moon Lord parts NPC.cs 28274");
    }

    /* NPC.cs 28351-28353. velocity = Zero, then Center = Lerp. */
    npc->velocity.x = 0.0f;
    npc->velocity.y = 0.0f;
    if (num1310 < 0 || num1310 >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_082 projectile index NPC.cs 28353");
    proj = &sim->projectiles[num1310];
    ax = entity_center_x(proj->position.x, proj->width);
    ay = entity_center_y(proj->position.y, proj->height);
    bx = entity_center_x(parent->position.x, parent->width);
    by = entity_center_y(parent->position.y, parent->height) + vector240_y;
    t = npc->ai[2] / num1308;
    /* MathHelper.Lerp. FNA MathHelper.cs 237. */
    cx = ax + (bx - ax) * t;
    cy = ay + (by - ay) * t;
    /* Entity.Center set. Entity.cs 79-82. width/2 integer division. */
    npc->position.x = cx - (float)(npc->width / 2);
    npc->position.y = cy - (float)(npc->height / 2);

    /* NPC.cs 28354-28361. UnitY * -height / 2f, six dusts. */
    spin_x = 0.0f;
    spin_y = (float)(-npc->height) / 2.0f;
    rc = style82_dust_ring(sim, npc, spin_x, spin_y, 6, 1, 28356u);
    if (rc != TR_TICK_OK)
        return rc;
    /* NPC.cs 28363-28369. UnitY * -height / 6f, three dusts. */
    spin_y = (float)(-npc->height) / 6.0f;
    rc = style82_dust_ring(sim, npc, spin_x, spin_y, 3, 0, 28365u);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style82(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame has no type 401 case; only netOffset add/sub. */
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
    if (!tr_npc_style82_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-82 type NPC.cs 50557");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
