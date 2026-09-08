/* Exact port of Projectile.VanillaAI aiStyle 48 (ProjAIStyleID.Ray).
 * Oracle: Projectile.cs 21110-21205 inline body, OnTileCollide 14736-14745
 * (types 290 and 294 bounce; 255, 260, 433 take the default Kill at
 * 15123-15126). Census ai_styles.json projectile style=48.
 *
 * Supported types: 255 (Crystal Vile Shard shard), 260 (Heat Ray), 290
 * (Shadowbeam hostile), 294 (Shadowbeam friendly), 433 (Nebula Arcanum
 * shot). Other style-48 types fail closed. Dust.NewDust screen-culls
 * before its own RNG (Dust.cs 161-165); callers still write Main.dust[6000]
 * and draw Main.rand.Next(70, 110) for scale. PlaySound is skipped under
 * Main.dedServ. Lighting.AddLight is ProjLight in Update, presentation.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style48_types[] = { 255, 260, 290, 294, 433 };

int tr_projectile_style48_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style48_types) / sizeof(k_style48_types[0]); i++) {
        if (k_style48_types[i] == type)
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    /* Culled NewDust returns 6000; later field writes still land. Dust.cs 164. */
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

static int style48_one_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            tr_tick_vec2_t pos, int add_center, int tint,
                            uint32_t site)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int32_t scale_i;
    int rc;

    /* Dust.NewDust Dust.cs 145-165. netMode is 0 so the dedicated-server
     * early return is skipped; off-screen culls before RNG. */
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;

    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].position Projectile.cs %u",
                                (unsigned)site);
    v->u.vec2.x = pos.x;
    v->u.vec2.y = pos.y;
    if (add_center) {
        v->u.vec2.x += (float)(proj->width / 2);
        v->u.vec2.y += (float)(proj->height / 2);
    }

    if (tint) {
        /* Projectile.cs 21138-21141. Color.LimeGreen / CornflowerBlue. */
        v = ck_obj_field(slot, "color");
        if (!v || v->kind != TR_CK_KIND_COLOR)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].color Projectile.cs 21138");
        if (tr_rng_next_max(&sim->main_rand, 2, site) == 0) {
            v->u.color.r = 50;
            v->u.color.g = 205;
            v->u.color.b = 50;
            v->u.color.a = 255;
        } else {
            v->u.color.r = 100;
            v->u.color.g = 149;
            v->u.color.b = 237;
            v->u.color.a = 255;
        }
    }

    scale_i = tr_rng_next_range(&sim->main_rand, 70, 110, site);
    v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].scale Projectile.cs %u",
                                (unsigned)site);
    v->u.f32 = (float)scale_i * 0.013f;

    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs %u",
                                (unsigned)site);
    v->u.vec2.x *= 0.2f;
    v->u.vec2.y *= 0.2f;
    return TR_TICK_OK;
}

static int style48_dust_trail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int times, float step, int add_center, int tint,
                              uint32_t site)
{
    int i;
    int rc;
    tr_tick_vec2_t pos;

    for (i = 0; i < times; i++) {
        pos.x = proj->position.x - proj->velocity.x * ((float)i * step);
        pos.y = proj->position.y - proj->velocity.y * ((float)i * step);
        proj->alpha = 255;
        rc = style48_one_dust(sim, proj, pos, add_center, tint, site);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_048_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 48 OnTileCollide has no sim");
    if (!tr_projectile_style48_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 48 type=%d Projectile.cs 14736",
                                (int)proj->type);
    }

    if (proj->type == 290 || proj->type == 294) {
        /* Projectile.cs 14736-14745. 0f - v keeps +0. */
        if (proj->velocity.x != last.x) {
            proj->position.x += proj->velocity.x;
            proj->velocity.x = 0.0f - last.x;
        }
        if (proj->velocity.y != last.y) {
            proj->position.y += proj->velocity.y;
            proj->velocity.y = 0.0f - last.y;
        }
        return TR_TICK_OK;
    }

    /* Types 255, 260, 433: default Kill. Projectile.cs 15123-15126. */
    proj->position.x += proj->velocity.x;
    proj->position.y += proj->velocity.y;
    rc = tr_projectile_kill(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_048(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 48 has no sim");
    if (!tr_projectile_style48_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 48 type=%d Projectile.cs 21112",
                                (int)proj->type);
    }

    if (proj->type == 255) {
        /* Projectile.cs 21112-21126. Early return from VanillaAI. */
        return style48_dust_trail(sim, proj, 4, 0.25f, 1, 0, 21117u);
    }

    if (proj->type == 433) {
        /* Projectile.cs 21129-21148. Early return from VanillaAI. */
        return style48_dust_trail(sim, proj, 2, 0.25f, 1, 1, 21134u);
    }

    if (proj->type == 290) {
        /* Projectile.cs 21151-21169. PlaySound skipped under dedServ. */
        if (proj->local_ai[0] == 0.0f) {
            /* SoundEngine.PlaySound(SoundID.Item8). SoundEngine.cs 87. */
        }
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 3.0f) {
            rc = style48_dust_trail(sim, proj, 3, 0.3334f, 0, 0, 21161u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    if (proj->type == 294) {
        /* Projectile.cs 21172-21187. Early return from VanillaAI. */
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 9.0f) {
            rc = style48_dust_trail(sim, proj, 4, 0.25f, 0, 0, 21179u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    /* Type 260 Heat Ray. Projectile.cs 21190-21204. No early return. */
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] > 3.0f) {
        rc = style48_dust_trail(sim, proj, 4, 0.25f, 1, 0, 21196u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
