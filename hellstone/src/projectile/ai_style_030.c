/* Exact port of Projectile.VanillaAI aiStyle 30 (mushroom spores).
 * Oracle: Projectile.cs 19812-19906 inline body. Census ai_styles.json
 * projectile style=30. Kill visuals at Projectile.cs 53846-53854 (type 335).
 *
 * Supported types: 131 (Mushroom Spore), 335 (Flower Petal). Type 907
 * (Daybreak shard) fail-closed. Dust.NewDust screen-culls before RNG;
 * PlaySound is skipped under Main.dedServ. Type 131 has tileCollide false
 * and expires via alpha; type 335 collides and kills through the Update
 * shell default OnTileCollide.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style30_types[] = { 131, 335 };

int tr_projectile_style30_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style30_types) / sizeof(k_style30_types[0]); i++) {
        if (k_style30_types[i] == type)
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
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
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

static int dust_dummy_set_vel(tr_tick_sim_t *sim, float x, float y)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x = x;
    v->u.vec2.y = y;
    return TR_TICK_OK;
}

static int dust_dummy_kill_post(tr_tick_sim_t *sim)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "noLight");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noLight");
    v->b = 1;
    v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");
    v->u.f32 = 0.8f;
    return TR_TICK_OK;
}

static int style30_dust_culled(tr_tick_sim_t *sim, tr_tick_vec2_t pos, uint32_t site)
{
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_030_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int n;
    int rc;
    tr_tick_vec2_t pos;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 30 Kill has no sim");
    if (!tr_projectile_style30_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 30 type=%d Projectile.cs 53846",
                                (int)proj->type);
    }

    /* Type 131 has no Kill visual branch. Projectile.cs 50708. */
    if (proj->type == 131)
        return TR_TICK_OK;

    /* Projectile.cs 53846-53854. PlaySound skipped under dedServ.
     * 20 NewDust calls; off-screen culls before RNG. Dummy slot:
     * noLight, scale = 0.8. */
    pos = proj->position;
    for (n = 0; n < 20; n++) {
        rc = style30_dust_culled(sim, pos, 53850u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_kill_post(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style30_type335(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num269;
    int32_t n_next;
    int32_t len_i;
    int rc;
    tr_tick_vec2_t dust_pos;
    float len;

    /* Projectile.cs 19851-19897. */
    num269 = tr_f32_to_i32(proj->ai[1]);
    proj->frame = num269;
    if (proj->ai[0] < 0.0f) {
        proj->velocity.y += 0.25f;
        if (proj->velocity.y > 14.0f)
            proj->velocity.y = 14.0f;
    } else {
        len = vec_len(proj->velocity);
        len_i = tr_f32_to_i32(len);
        n_next = 8 - len_i;
        if (n_next < 4)
            n_next = 4;
        if (tr_rng_next_max(&sim->main_rand, n_next, 19859u) == 0) {
            /* Color switch is unused after the screen cull. */
            dust_pos.x = proj->position.x + 5.0f;
            dust_pos.y = proj->position.y + 5.0f;
            rc = style30_dust_culled(sim, dust_pos, 19877u);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_set_vel(sim, proj->velocity.x * 0.75f,
                                    proj->velocity.y * 0.75f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->velocity.x *= 0.95f;
        proj->velocity.y *= 0.95f;
    }

    len = vec_len(proj->velocity);
    if (proj->ai[0] >= 0.0f && len < 0.25f) {
        if (proj->velocity.x != 0.0f || proj->velocity.y != 0.0f) {
            proj->velocity.x = 0.0f;
            proj->velocity.y = 0.0f;
            if (sim->world.net_mode != 1) {
                proj->ai[0] = 50.0f;
                proj->net_update = 1;
            }
        }
        proj->ai[0] -= 1.0f;
    }

    proj->local_ai[0] += 1.0f;
    proj->rotation = (float)sin((double)(proj->local_ai[0] / 10.0f));
    return TR_TICK_OK;
}

int tr_projectile_ai_style_030(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 30 has no sim");
    if (!tr_projectile_style30_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 30 type=%d Projectile.cs 19812",
                                (int)proj->type);
    }

    if (proj->type == 907) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 30 type=907 Projectile.cs 19814");
    }
    if (proj->type == 335)
        return style30_type335(sim, proj);

    /* Projectile.cs 19899-19905. Mushroom Spore 131 default arm. */
    proj->velocity.x *= 0.8f;
    proj->velocity.y *= 0.8f;
    proj->rotation += 0.2f;
    proj->alpha += 4;
    if (proj->alpha >= 255) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
