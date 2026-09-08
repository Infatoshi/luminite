/* Exact port of Projectile.VanillaAI aiStyle 4 (ProjAIStyleID.Vilethorn).
 * Oracle: Projectile.cs 17594-17707 inline body. Census ai_styles.json
 * projectile style=4 method=inline. Types 7/8 Vilethorn, 150-152 Nettle
 * Burst, 493/494 Crystal Vile Shard. Other style-4 types fail closed.
 *
 * PlaySound is skipped under Main.dedServ. Dust.NewDust screen-culls
 * before RNG except the Next(68, 71) argument on types 493/494.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style4_types[] = { 7, 8, 150, 151, 152, 493, 494 };

int tr_projectile_style4_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style4_types) / sizeof(k_style4_types[0]); i++) {
        if (k_style4_types[i] == type)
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
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any RNG. */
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

static int dust_dummy_post(tr_tick_sim_t *sim, int set_nogravity, float vel_mul)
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
    if (set_nogravity) {
        v = ck_obj_field(slot, "noGravity");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity");
        v->b = 1;
    }
    if (vel_mul != 1.0f) {
        v = ck_obj_field(slot, "velocity");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity");
        v->u.vec2.x *= vel_mul;
        v->u.vec2.y *= vel_mul;
    }
    return TR_TICK_OK;
}

static int spawn_segment(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         int32_t type, int32_t damage, float knock_back,
                         float ai0, float ai1, int set_after)
{
    int32_t slot;
    int32_t banner;
    float x;
    float y;
    int rc;
    tr_tick_projectile_t *child;

    /* Projectile.cs 17633 / 17650 / 17663. Center + velocity. */
    x = proj->position.x + proj->velocity.x + (float)(proj->width / 2);
    y = proj->position.y + proj->velocity.y + (float)(proj->height / 2);
    banner = proj->banner_id_to_respond_to;
    rc = tr_projectile_new(sim, x, y, proj->velocity.x, proj->velocity.y,
                           type, damage, knock_back, proj->owner, ai0, ai1,
                           0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    child = &sim->projectiles[slot];
    /* FindBannerToAssociateTo from EntitySource_Parent. Projectile.cs 9381. */
    child->banner_id_to_respond_to = banner;
    if (set_after) {
        /* Projectile.cs 17634-17635 and 17664-17665. */
        child->damage = damage;
        child->ai[1] = ai1;
    }
    /* Projectile.ApplyStatsFromSource. Projectile.TML.cs 119-160.
     * GetProjectileSource_FromThis is EntitySource_Parent of this projectile. */
    child->original_damage = child->damage;
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    /* NetMessage.SendData is net-only. */
    return TR_TICK_OK;
}

static int fade_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int i;
    int rc;

    /* Projectile.cs 17672-17696. Argument Next runs before NewDust. */
    if (proj->type >= 150 && proj->type <= 152) {
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust on-screen Projectile.cs 17676");
        }
        for (i = 0; i < 8; i++) {
            rc = dust_dummy_post(sim, 1, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 493 || proj->type == 494) {
        for (i = 0; i < 8; i++) {
            (void)tr_rng_next_range(&sim->main_rand, 68, 71, 17683u);
            if (dust_on_screen(sim, proj->position)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Dust.NewDust on-screen Projectile.cs 17683");
            }
            rc = dust_dummy_post(sim, 1, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust on-screen Projectile.cs 17691");
        }
        for (i = 0; i < 3; i++) {
            rc = dust_dummy_post(sim, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = dust_dummy_post(sim, 0, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_004(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 4 has no sim");
    if (!tr_projectile_style4_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 4 type=%d Projectile.cs 17594",
                                (int)proj->type);
    }

    /* Projectile.cs 17596-17603. PlaySound skipped under dedServ. */
    if (sim->world.net_mode != 2 && proj->ai[1] == 0.0f
        && proj->local_ai[0] == 0.0f)
        proj->local_ai[0] = 1.0f;

    /* Projectile.cs 17605. 1.57f is the C# literal, not pi/2. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + 1.57f;

    if (proj->ai[0] == 0.0f) {
        /* Projectile.cs 17607-17610. */
        if (proj->type >= 150 && proj->type <= 152 && proj->ai[1] == 0.0f
            && proj->alpha == 255
            && tr_rng_next_max(&sim->main_rand, 2, 17607u) == 0) {
            proj->type++;
            proj->net_update = 1;
        }

        proj->alpha -= 50;
        if (proj->type >= 150 && proj->type <= 152)
            proj->alpha -= 25;
        else if (proj->type == 493 || proj->type == 494)
            proj->alpha -= 50;

        if (proj->alpha > 0)
            return TR_TICK_OK;

        proj->alpha = 0;
        proj->ai[0] = 1.0f;
        if (proj->ai[1] == 0.0f) {
            proj->ai[1] += 1.0f;
            proj->position.x += proj->velocity.x * 1.0f;
            proj->position.y += proj->velocity.y * 1.0f;
        }

        if (proj->type == 7 && sim->world.my_player == proj->owner) {
            int32_t num71 = proj->type;
            if (proj->ai[1] >= 6.0f)
                num71++;
            rc = spawn_segment(sim, proj, num71, proj->damage, proj->knock_back,
                               0.0f, proj->ai[1] + 1.0f, 1);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (proj->type == 494 && sim->world.my_player == proj->owner) {
            int32_t num73 = proj->type;
            int32_t num74;
            float num75;
            if (proj->ai[1] >= (float)(7 + tr_rng_next_max(&sim->main_rand, 2,
                                                           17640u)))
                num73--;
            num74 = proj->damage;
            num75 = proj->knock_back;
            if (num73 == 493) {
                num74 = (int32_t)((double)proj->damage * 1.25);
                num75 = proj->knock_back * 1.25f;
            }
            rc = spawn_segment(sim, proj, num73, num74, num75, 0.0f,
                               proj->ai[1] + 1.0f, 0);
            if (rc != TR_TICK_OK)
                return rc;
        } else if ((proj->type == 150 || proj->type == 151)
                   && sim->world.my_player == proj->owner) {
            int32_t num76 = proj->type;
            if (proj->type == 150)
                num76 = 151;
            else if (proj->type == 151)
                num76 = 150;
            if (proj->ai[1] >= 10.0f && proj->type == 151)
                num76 = 152;
            rc = spawn_segment(sim, proj, num76, proj->damage, proj->knock_back,
                               0.0f, proj->ai[1] + 1.0f, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    if (proj->alpha < 170 && proj->alpha + 5 >= 170) {
        rc = fade_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type >= 150 && proj->type <= 152)
        proj->alpha += 3;
    else if (proj->type == 493 || proj->type == 494)
        proj->alpha += 4;
    else
        proj->alpha += 5;

    if (proj->alpha >= 255)
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}
