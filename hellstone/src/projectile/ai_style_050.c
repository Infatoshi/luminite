/* Exact port of Projectile.VanillaAI aiStyle 50 (inferno).
 * Oracle: Projectile.cs 21284-21372 inline body. Kill 53902-53908.
 * Census ai_styles.json projectile style=50 types 291, 292, 295, 296.
 *
 * Type 291 Inferno Fork bolt and type 295 Inferno Bolt fly, emit culled
 * dust, and Kill into a blast (292 / 296) through Projectile.NewProjectile.
 * Types 292 and 296 grow ai[0] until the dust budget hits 0, then Kill.
 * Dust.NewDust screen-culls before its own RNG (Dust.cs 161-165); writes
 * after a culled NewDust still land on Main.dust[6000]. PlaySound is
 * skipped under Main.dedServ. Other style-50 types fail closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style50_types[] = { 291, 292, 295, 296 };

int tr_projectile_style50_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style50_types) / sizeof(k_style50_types[0]); i++) {
        if (k_style50_types[i] == type)
            return 1;
    }
    return 0;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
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
    /* Culled NewDust returns 6000; later field writes still land. Dust.cs 164. */
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim || !sim->ck)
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
    if ((arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int require_culled_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               int32_t line)
{
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %d",
                                (int)line);
    }
    return TR_TICK_OK;
}

static int bolt_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int times,
                     int32_t line)
{
    int i;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *ng;
    tr_ck_value_t *vel;

    /* Projectile.cs 21309-21316 and 21322-21329. */
    rc = require_culled_dust(sim, proj, line);
    if (rc != TR_TICK_OK)
        return rc;
    for (i = 0; i < times; i++) {
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        ng = ck_obj_field(slot, "noGravity");
        if (!ng || ng->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs %d",
                                    (int)line);
        ng->b = 1u;
        vel = ck_obj_field(slot, "velocity");
        if (!vel || vel->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs %d",
                                    (int)line);
        vel->u.vec2.x *= 0.5f;
        vel->u.vec2.y *= 0.5f;
        vel->u.vec2.x += proj->velocity.x * 0.1f;
        vel->u.vec2.y += proj->velocity.y * 0.1f;
    }
    return TR_TICK_OK;
}

static int blast_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float budget)
{
    int32_t n;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *ng;
    tr_ck_value_t *pos;
    tr_ck_value_t *vel;
    float num389;
    float num390;
    float num391;
    float num392;
    int32_t dx;
    int32_t dy;

    /* Projectile.cs 21355-21371. Next draws sit before NewDust. */
    rc = require_culled_dust(sim, proj, 21363);
    if (rc != TR_TICK_OK)
        return rc;
    for (n = 0; (float)n < budget; n++) {
        num389 = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 21356u);
        num390 = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 21357u);
        num391 = (float)tr_rng_next_range(&sim->main_rand, 3, 9, 21358u);
        num392 = (float)sqrt((double)(num389 * num389 + num390 * num390));
        num392 = num391 / num392;
        num389 *= num392;
        num390 *= num392;
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        ng = ck_obj_field(slot, "noGravity");
        if (!ng || ng->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 21364");
        ng->b = 1u;
        pos = ck_obj_field(slot, "position");
        if (!pos || pos->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 21365");
        pos->u.vec2.x = center_x(proj);
        pos->u.vec2.y = center_y(proj);
        dx = tr_rng_next_range(&sim->main_rand, -10, 11, 21367u);
        dy = tr_rng_next_range(&sim->main_rand, -10, 11, 21368u);
        pos->u.vec2.x += (float)dx;
        pos->u.vec2.y += (float)dy;
        vel = ck_obj_field(slot, "velocity");
        if (!vel || vel->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 21369");
        vel->u.vec2.x = num389;
        vel->u.vec2.y = num390;
    }
    return TR_TICK_OK;
}

static int spawn_blast(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                       int32_t type, int32_t damage, uint32_t line)
{
    int32_t slot;
    int rc;
    tr_tick_projectile_t *child;

    /* Projectile.NewProjectile. Projectile.cs 9159.
     * GetProjectileSource_FromThis is EntitySource_Parent. Projectile.cs 16486.
     * ApplyStatsFromSource stacks parent crit / armorPenetration. */
    rc = tr_projectile_new(sim, center_x(proj), center_y(proj), 0.0f, 0.0f,
                           type, damage, proj->knock_back, proj->owner,
                           0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 50 NewProjectile slot %d Projectile.cs %u",
                                (int)slot, line);
    child = &sim->projectiles[slot];
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    return TR_TICK_OK;
}

int tr_projectile_style50_kill_visuals(tr_tick_sim_t *sim,
                                       tr_tick_projectile_t *proj)
{
    int32_t dmg;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 50 Kill has no sim");
    if (!tr_projectile_style50_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 50 type=%d Projectile.cs 53902",
                                (int)proj->type);
    }
    if (proj->type == 291) {
        /* Projectile.cs 53902-53904. */
        if (proj->owner == sim->world.my_player)
            return spawn_blast(sim, proj, 292, proj->damage, 53904u);
        return TR_TICK_OK;
    }
    if (proj->type == 295) {
        /* Projectile.cs 53906-53908. conv.i4 of (double)damage * 0.75. */
        if (proj->owner == sim->world.my_player) {
            dmg = tr_f64_to_i32((double)proj->damage * 0.75);
            return spawn_blast(sim, proj, 296, dmg, 53908u);
        }
        return TR_TICK_OK;
    }
    /* Types 292 and 296 have no Kill visuals. */
    return TR_TICK_OK;
}

static int type_291(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag19;
    int flag20;
    int rc;

    /* Projectile.cs 21286-21318. PlaySound skipped under dedServ. */
    if (proj->local_ai[0] == 0.0f)
        proj->local_ai[0] += 1.0f;

    flag19 = 0;
    flag20 = 0;
    if (proj->velocity.x < 0.0f && proj->position.x < proj->ai[0])
        flag19 = 1;
    if (proj->velocity.x > 0.0f && proj->position.x > proj->ai[0])
        flag19 = 1;
    if (proj->velocity.y < 0.0f && proj->position.y < proj->ai[1])
        flag20 = 1;
    if (proj->velocity.y > 0.0f && proj->position.y > proj->ai[1])
        flag20 = 1;
    if (flag19 && flag20) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return bolt_dust(sim, proj, 10, 21310);
}

static int type_295(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 21321-21331. */
    return bolt_dust(sim, proj, 8, 21323);
}

static int type_blast(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num387;
    int rc;

    /* Projectile.cs 21334-21371. PlaySound skipped under dedServ. */
    if (proj->local_ai[0] == 0.0f)
        proj->local_ai[0] += 1.0f;

    proj->ai[0] += 1.0f;
    if (proj->type == 296)
        proj->ai[0] += 3.0f;

    num387 = 25.0f;
    if (proj->ai[0] > 540.0f)
        num387 -= (proj->ai[0] - 180.0f) / 2.0f;
    if (num387 <= 0.0f) {
        num387 = 0.0f;
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 296)
        num387 *= 0.7f;
    return blast_dust(sim, proj, num387);
}

int tr_projectile_ai_style_050(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 50 has no sim");
    if (!tr_projectile_style50_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 50 type=%d Projectile.cs 21284",
                                (int)proj->type);
    }
    if (proj->type == 291)
        return type_291(sim, proj);
    if (proj->type == 295)
        return type_295(sim, proj);
    return type_blast(sim, proj);
}
