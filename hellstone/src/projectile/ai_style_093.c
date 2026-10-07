/* Exact port of Projectile.VanillaAI aiStyle 93 (Nail).
 * Oracle: Projectile.cs 25103-25156 inline body, OnTileCollide 14700-14710,
 * Kill 55396-55429. Census ai_styles.json projectile style=93.
 *
 * Supported type: Nail (514). Unknown types fail closed. Dust.NewDust
 * screen-culls before RNG; SoundEngine is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style93_types[] = { 514 };

int tr_projectile_style93_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style93_types) / sizeof(k_style93_types[0]); i++) {
        if (k_style93_types[i] == type)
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

static int dust_dummy_mul_vel(tr_tick_sim_t *sim, float mul, int set_nogravity)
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
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x *= mul;
    v->u.vec2.y *= mul;
    return TR_TICK_OK;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static void vec_normalize_mul(tr_tick_vec2_t *v, float scale)
{
    /* Vector2.Normalize then *= scale. Zero length becomes NaN, matching FNA. */
    float len;

    len = vec_len(*v);
    /* FNA Vector2.Normalize: multiply by 1 / Length, then scale. */
    {
        float inv = 1.0f / len;
        v->x = (v->x * inv) * scale;
        v->y = (v->y * inv) * scale;
    }
}

int tr_projectile_ai_style_093_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 93 collide has no sim");
    if (!tr_projectile_style93_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 93 type=%d Projectile.cs 14700",
                                (int)proj->type);
    }

    /* Projectile.cs 14700-14710. Embed: keep lastVelocity direction at speed 3. */
    if (proj->velocity.x != last.x || proj->velocity.y != last.y) {
        proj->ai[1] = 0.0f;
        proj->ai[0] = 1.0f;
        proj->net_update = 1;
        proj->tile_collide = 0;
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
        proj->velocity = last;
        vec_normalize_mul(&proj->velocity, 3.0f);
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_093_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int n;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 93 Kill has no sim");
    if (!tr_projectile_style93_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 93 type=%d Projectile.cs 55396",
                                (int)proj->type);
    }

    /* Projectile.cs 55396-55417. PlaySound skipped under dedServ.
     * NewDust culls off-screen before RNG; dummy writes still land.
     * Main.rand.Next(2) at 55412 always runs. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen Projectile.cs 55399");
    }
    for (n = 0; n < 10; n++) {
        rc = dust_dummy_mul_vel(sim, 1.4f, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 6; n++) {
        rc = dust_dummy_mul_vel(sim, 4.6f, 1);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_mul_vel(sim, 3.3f, 0);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 2, 55412u) == 0) {
            rc = dust_dummy_mul_vel(sim, 2.7f, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_093(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t num815;
    tr_tick_npc_t *npc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 93 has no sim");
    if (!tr_projectile_style93_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 93 type=%d Projectile.cs 25104",
                                (int)proj->type);
    }

    /* Projectile.cs 25105-25109. */
    if (proj->alpha > 0) {
        proj->alpha -= 25;
        if (proj->alpha <= 0)
            proj->alpha = 0;
    }

    /* Projectile.cs 25111-25112. */
    if (proj->velocity.y > 18.0f)
        proj->velocity.y = 18.0f;

    /* Projectile.cs 25114-25123. Free flight. */
    if (proj->ai[0] == 0.0f) {
        proj->ai[1] += 1.0f;
        if (proj->ai[1] > 20.0f) {
            proj->velocity.y += 0.1f;
            proj->velocity.x *= 0.992f;
        }
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            + 1.57f;
        return TR_TICK_OK;
    }

    /* Projectile.cs 25125-25149. */
    proj->tile_collide = 0;
    if (proj->ai[0] == 1.0f) {
        proj->tile_collide = 0;
        proj->velocity.x *= 0.6f;
        proj->velocity.y *= 0.6f;
    } else {
        proj->tile_collide = 0;
        num815 = tr_f32_to_i32(0.0f - proj->ai[0]);
        num815--;
        if (num815 < 0 || num815 >= sim->npc_count
            || num815 >= TR_TICK_SIM_NPC_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 93 npc index=%d Projectile.cs 25132",
                                    (int)num815);
        }
        npc = &sim->npcs[num815];
        proj->position.x = npc->position.x + (float)npc->width * 0.5f
            - proj->velocity.x;
        proj->position.y = npc->position.y + (float)npc->height * 0.5f
            - proj->velocity.y;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        if (!npc->active || npc->life < 0) {
            proj->tile_collide = 1;
            proj->ai[0] = 0.0f;
            proj->ai[1] = 20.0f;
            proj->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -100, 101,
                                                        25141u);
            proj->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -100, 101,
                                                        25141u);
            vec_normalize_mul(&proj->velocity, 6.0f);
            proj->net_update = 1;
        } else if (vec_len(proj->velocity)
                   > (float)((npc->width + npc->height) / 3)) {
            proj->velocity.x *= 0.99f;
            proj->velocity.y *= 0.99f;
        }
    }

    /* Projectile.cs 25151-25154. */
    if (proj->ai[0] != 0.0f) {
        proj->ai[1] += 1.0f;
        if (proj->ai[1] > 90.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}
