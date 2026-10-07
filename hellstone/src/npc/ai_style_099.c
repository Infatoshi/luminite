/* Exact port of the inline aiStyle 99 body (solar fragment).
 * Oracle: NPC.cs 31038-31097. Census ai_styles.json style=99 SolarFragment.
 * Type 519 Solar Fragment. Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style99_types[] = {
    519
};

int tr_npc_style99_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style99_types) / sizeof(k_style99_types[0]); i++) {
        if (k_style99_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static float vec2_length(float x, float y)
{
    /* Vector2.Length. FNA Vector2.cs 180. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* Vector2.Normalize. FNA Vector2.cs 712-717. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * val;
    *oy = y * val;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center.X. Entity.cs 75-77. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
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

static void dust_mul_velocity(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x *= scale;
        f->u.vec2.y *= scale;
    }
}

static void dust_get_velocity(tr_ck_value_t *slot, float *x, float *y)
{
    tr_ck_value_t *f;
    *x = 0.0f;
    *y = 0.0f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        *x = f->u.vec2.x;
        *y = f->u.vec2.y;
    }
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

static void dust_get_position(tr_ck_value_t *slot, float *x, float *y)
{
    tr_ck_value_t *f;
    *x = 0.0f;
    *y = 0.0f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "position");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        *x = f->u.vec2.x;
        *y = f->u.vec2.y;
    }
}

static int style99_spawn_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int num1537;
    int rc;
    tr_ck_value_t *slot;

    /* NPC.cs 31067-31077. NewDust is culled; callers still write
     * Main.dust[6000]. Dust.cs 164. */
    npc->local_ai[0] = 1.0f;
    for (num1537 = 0; num1537 < 13; num1537++) {
        rc = dust_new_culled(sim, npc->position.x, npc->position.y, 31070);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_slot6000(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        dust_set_bool(slot, "noGravity", 1u);
        dust_set_f32(slot, "fadeIn", 1.0f);
        dust_mul_velocity(slot, 4.0f);
        dust_set_bool(slot, "noLight", 1u);
    }
    return TR_TICK_OK;
}

static int style99_trail_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int num1539;
    int rc;
    tr_ck_value_t *slot;
    float dx;
    float dy;
    float nx;
    float ny;
    float vx;
    float vy;
    float px;
    float py;
    float len;

    /* NPC.cs 31079-31096. Next(3)/Next(6) always run. NewDust is culled. */
    for (num1539 = 0; num1539 < 3; num1539++) {
        if (tr_rng_next_max(&sim->main_rand, 3, 31080u) < 2) {
            rc = dust_new_culled(sim, npc->position.x, npc->position.y, 31081);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_slot6000(sim, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_bool(slot, "noGravity", 1u);
            dust_mul_velocity(slot, 0.2f);
            dust_set_f32(slot, "fadeIn", 1.0f);
            if (tr_rng_next_max(&sim->main_rand, 6, 31086u) == 0) {
                dust_mul_velocity(slot, 30.0f);
                dust_set_bool(slot, "noGravity", 0u);
                dust_set_bool(slot, "noLight", 1u);
            } else {
                /* DirectionFrom * velocity.Length. Entity.cs 182. */
                dust_get_position(slot, &px, &py);
                dust_get_velocity(slot, &vx, &vy);
                dx = npc_center_x(npc) - px;
                dy = npc_center_y(npc) - py;
                vec2_normalize(dx, dy, &nx, &ny);
                len = vec2_length(vx, vy);
                dust_set_velocity(slot, nx * len, ny * len);
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_099(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_099 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_099 has no checkpoint");

    if (!tr_npc_style99_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=99 NPC.cs 31039",
                                (int)npc->type);

    /* NPC.cs 31040-31045. Grounded fragment starts the 5-tick kill. */
    if (npc->velocity.y == 0.0f && npc->ai[0] == 0.0f) {
        npc->ai[0] = 1.0f;
        npc->ai[1] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }

    /* NPC.cs 31047-31056. */
    if (npc->ai[0] == 1.0f) {
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->position = npc->old_position;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 5.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HitEffect type 519 NPC.cs 67274");
        }
        return TR_TICK_OK;
    }

    /* NPC.cs 31059-31063. noGravity is true; this is the style's gravity. */
    npc->velocity.y += 0.2f;
    if (npc->velocity.y > 12.0f)
        npc->velocity.y = 12.0f;

    npc->rotation = vec2_to_rotation(npc->velocity.x, npc->velocity.y)
        - ((float)3.14159265358979323846 / 2.0f);
    if (npc->type != 519)
        return TR_TICK_OK;

    if (npc->local_ai[0] == 0.0f) {
        rc = style99_spawn_dust(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return style99_trail_dust(sim, npc);
}

int tr_npc_find_frame_style99(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 519 has no VanillaFindFrame case. NPC.cs 58637-58685. */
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
    if (!tr_npc_style99_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-99 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
