/* Exact port of Projectile.VanillaAI aiStyle 57 (NorthPoleSpear).
 * Oracle: Projectile.cs 21978-22010 inline body. Kill 53761-53771.
 * Census ai_styles.json projectile style=57 type 343.
 *
 * Supported type: 343 (North Pole spear). Snowflake shards (type 344) are
 * spawned through the shared NewProjectile helper; they are aiStyle 1 and
 * are not updated in this phase. Dust.NewDust screen-culls before RNG;
 * PlaySound is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

int tr_projectile_style57_supported_type(int32_t type)
{
    return type == 343;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 78. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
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
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Projectile.cs 53768");
    v->b = 1;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs 53769");
    v->u.vec2.x *= 0.5f;
    v->u.vec2.y *= 0.5f;
    return TR_TICK_OK;
}

static int spawn_snowflake(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t slot;
    int32_t damage;
    float knock_back;
    float ai1;
    int rc;
    tr_tick_projectile_t *child;

    /* Projectile.cs 22007. GetProjectileSource_FromThis is EntitySource_Parent.
     * ApplyStatsFromSource stacks parent crit / armorPenetration. */
    damage = tr_f32_to_i32((float)proj->damage * 0.7f);
    knock_back = proj->knock_back * 0.55f;
    ai1 = (float)tr_rng_next_max(&sim->main_rand, 3, 22007u);
    rc = tr_projectile_new(sim, center_x(proj), center_y(proj), 0.0f, 0.0f,
                           344, damage, knock_back, proj->owner, 0.0f, ai1,
                           0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 57 NewProjectile slot %d Projectile.cs 22007",
                                (int)slot);
    child = &sim->projectiles[slot];
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_057_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int32_t num459;
    int rc;
    tr_tick_vec2_t pos;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 57 Kill has no sim");
    if (!tr_projectile_style57_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 57 type=%d Projectile.cs 53761",
                                (int)proj->type);
    }

    /* Projectile.cs 53761-53771. PlaySound skipped under dedServ.
     * 27 NewDust calls; off-screen culls before RNG. Dummy slot:
     * noGravity, velocity *= 0.5. */
    for (num459 = 4; num459 < 31; num459++) {
        float num460 = proj->old_velocity.x * (30.0f / (float)num459);
        float num461 = proj->old_velocity.y * (30.0f / (float)num459);
        pos.x = proj->old_position.x - num460;
        pos.y = proj->old_position.y - num461;
        if (dust_on_screen(sim, pos)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Kill Dust.NewDust on-screen Projectile.cs 53767");
        }
        rc = dust_dummy_kill_post(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_057(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num497;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 57 has no sim");
    if (!tr_projectile_style57_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 57 type=%d Projectile.cs 21979",
                                (int)proj->type);
    }

    /* Projectile.cs 21980-21988. Gravity after the ai[0] delay. */
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 30.0f) {
        proj->ai[0] = 30.0f;
        proj->velocity.y += 0.25f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        proj->velocity.x *= 0.995f;
    }

    /* Projectile.cs 21990. 1.57f, not PiOver2. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + 1.57f;
    proj->alpha -= 50;
    if (proj->alpha < 0)
        proj->alpha = 0;

    /* Projectile.cs 21995-22009. Snowflake spawn is owner-local. */
    if (proj->owner == sim->world.my_player) {
        if (proj->local_ai[1] == 0.0f)
            proj->local_ai[1] = (float)tr_rng_next_max(&sim->main_rand, 7, 21997u);
        proj->local_ai[0] += 1.0f;
        num497 = 8;
        if (proj->local_ai[1] > 0.0f)
            num497 += tr_f32_to_i32(proj->local_ai[1]);
        if (proj->local_ai[0] >= (float)num497) {
            proj->local_ai[0] = 0.0f;
            proj->local_ai[1] = -1.0f;
            rc = spawn_snowflake(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}
