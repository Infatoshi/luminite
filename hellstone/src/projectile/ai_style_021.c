/* Exact port of Projectile.VanillaAI aiStyle 21 (ProjAIStyleID.MusicNote).
 * Oracle: Projectile.cs 19022-19036 inline body, OnTileCollide 14905-14910,
 * Kill dust 54717-54721. Census ai_styles.json projectile style=21.
 *
 * Supported types: 76, 77, 78 (Magical Harp notes). Other style-21 types
 * fail closed. Lighting.AddLight returns under TerraRL_Headless before any
 * work. Dust.NewDust screen-culls before RNG; the Next(3) before NewDust
 * still runs. SoundEngine is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <string.h>

static const int32_t k_style21_types[] = { 76, 77, 78 };

int tr_projectile_style21_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style21_types) / sizeof(k_style21_types[0]); i++) {
        if (k_style21_types[i] == type)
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
    /* Dust.NewDust Dust.cs 161-165. */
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

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static int dust_sentinel_mul_vel(tr_tick_sim_t *sim, float sx, float sy,
                                 int no_gravity)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    tr_ck_value_t *ng;

    /* Dust.NewDust cull returns 6000; later writes still land. Dust.cs 164. */
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    if (f->value.n < 6001)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[6000];
    if (no_gravity) {
        ng = ck_obj_field(obj, "noGravity");
        if (ng && ng->kind == TR_CK_KIND_BOOL)
            ng->b = 1u;
    }
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= sx;
        vel->u.vec2.y *= sy;
    }
    return TR_TICK_OK;
}

static int note_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    /* Projectile.cs 19025-19029. Next(3) always runs. NewDust type 27 is
     * presentation; off-screen culls before RNG. */
    if (tr_rng_next_max(&sim->main_rand, 3, 19025u) != 0)
        return TR_TICK_OK;
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 21 NewDust on-screen Projectile.cs 19026");
    }
    rc = dust_sentinel_mul_vel(sim, 0.2f, 0.2f, 1);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_021(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 21 has no sim");
    if (!tr_projectile_style21_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 21 type=%d Projectile.cs 19022",
                                (int)proj->type);
    }

    /* Projectile.cs 19023-19024. */
    proj->rotation = proj->velocity.x * 0.1f;
    proj->sprite_direction = -proj->direction;

    rc = note_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 19032-19035. PlaySound skipped under Main.dedServ. */
    if (proj->ai[1] == 1.0f) {
        proj->ai[1] = 0.0f;
        sim->world.music_pitch = proj->ai[0];
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_021_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "aiStyle 21 collide has no sim");
    if (!tr_projectile_style21_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 21 type=%d Projectile.cs 14905",
                                (int)proj->type);
    }

    /* Projectile.cs 14905-14910. 0f - v so +0 stays +0. */
    if (proj->velocity.x != last.x)
        proj->velocity.x = 0.0f - last.x;
    if (proj->velocity.y != last.y)
        proj->velocity.y = 0.0f - last.y;
    return TR_TICK_OK;
}

int tr_projectile_style21_kill_visual(tr_tick_sim_t *sim,
                                      tr_tick_projectile_t *proj)
{
    int n;
    int rc;

    /* Projectile.cs 54717-54721. Five NewDust(type 27) then noGravity.
     * Off-screen culls before RNG. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 21 Kill has no sim");
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill NewDust on-screen type=%d Projectile.cs 54717",
                                (int)proj->type);
    }
    for (n = 0; n < 5; n++) {
        rc = dust_sentinel_mul_vel(sim, 1.0f, 1.0f, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
