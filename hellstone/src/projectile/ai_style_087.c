/* Exact port of Projectile.VanillaAI aiStyle 87 (ProjAIStyleID.CursedFlameWall).
 * Oracle: Projectile.cs 24438-24467 inline body. Kill has no type-482 visual
 * arm (Projectile.cs 50708-57404). Census ai_styles.json projectile style=87
 * type 482 (Clinger Staff wall). Other style-87 types fail closed.
 *
 * Dust.NewDust screen-culls before its own RNG (Dust.cs 161-165). Writes
 * after a culled NewDust still land on Main.dust[6000]. Sound and lighting
 * are not in this body. Duplicate-wall Kill runs only when owner is
 * Main.myPlayer.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style87_types[] = { 482 };

int tr_projectile_style87_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style87_types) / sizeof(k_style87_types[0]); i++) {
        if (k_style87_types[i] == type)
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

static int dust_dummy(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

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
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for dummy write Dust.cs 164");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int wall_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float num755)
{
    tr_ck_value_t *slot = NULL;
    tr_ck_value_t *v;
    int32_t num756;
    int rc;

    /* Projectile.cs 24456-24466. Culled NewDust writes stack on dust[6000]. */
    for (num756 = 0; (float)num756 < num755; num756++) {
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust on-screen Projectile.cs 24458");
        }
        rc = dust_dummy(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        v = ck_obj_field(slot, "noGravity");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 24459");
        v->b = 1u;
        v = ck_obj_field(slot, "velocity");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 24461");
        v->u.vec2.x *= 0.5f;
        v->u.vec2.y *= 0.5f;
        v->u.vec2.y -= 0.5f;
        v = ck_obj_field(slot, "scale");
        if (!v || v->kind != TR_CK_KIND_F32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 24463");
        v->u.f32 = 1.4f;
        v = ck_obj_field(slot, "position");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 24464");
        v->u.vec2.x += 6.0f;
        v->u.vec2.y -= 2.0f;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_087(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    float wall_cx;
    float player_cx;
    float num755;
    int32_t i;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 87 has no sim");
    if (!tr_projectile_style87_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 87 type=%d Projectile.cs 24438",
                                (int)proj->type);
    }

    /* Projectile.cs 24439-24440. */
    proj->position.y = proj->ai[0];
    proj->height = tr_f32_to_i32(proj->ai[1]);

    /* Projectile.cs 24441-24446. Entity.Center uses integer half-size. */
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 87 owner=%d Projectile.cs 24441",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];
    wall_cx = proj->position.x + (float)(proj->width / 2);
    player_cx = pl->position.x + (float)(pl->width / 2);
    if (wall_cx > player_cx)
        proj->direction = 1;
    else
        proj->direction = -1;

    /* Projectile.cs 24446. */
    proj->velocity.x = (float)proj->direction * 1e-6f;

    /* Projectile.cs 24447-24454. */
    if (proj->owner == sim->world.my_player) {
        for (i = 0; i < TR_TICK_CS_MAX_PROJECTILES; i++) {
            tr_tick_projectile_t *other;
            if (i >= sim->projectile_count)
                break;
            other = &sim->projectiles[i];
            if (other->active && i != proj->who_am_i && other->type == proj->type
                && other->owner == proj->owner
                && other->time_left > proj->time_left) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                return TR_TICK_OK;
            }
        }
    }

    /* Projectile.cs 24456-24466. */
    num755 = (float)(proj->width * proj->height) * 0.0045f;
    return wall_dust(sim, proj, num755);
}
