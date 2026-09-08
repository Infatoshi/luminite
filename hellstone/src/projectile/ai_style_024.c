/* Exact port of Projectile.VanillaAI aiStyle 24 (ProjAIStyleID.CrystalShard).
 * Oracle: Projectile.cs 19305-19340 inline body, OnTileCollide 14638-14643,
 * Kill has no type-90/94 visual body. Census ai_styles.json projectile
 * style=24.
 *
 * Supported types: Crystal Shard 90, Crystal Storm 94. Other style-24
 * types fail closed. Dust.NewDust screen-culls before its own RNG; the
 * Next(4) before NewDust still runs. SoundEngine and ProjLight are
 * skipped under Main.dedServ. Tile collision for type 90 is skipped
 * (tileCollide=false). Type 94 bounces. Scale/timeLeft Kill uses the
 * shared Update Kill path.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style24_types[] = { 90, 94 };

int tr_projectile_style24_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style24_types) / sizeof(k_style24_types[0]); i++) {
        if (k_style24_types[i] == type)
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

static int dust_sentinel_style24(tr_tick_sim_t *sim)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    tr_ck_value_t *ng;
    tr_ck_value_t *sc;

    /* Dust.NewDust cull returns 6000; later writes still land. Dust.cs 164. */
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    if (f->value.n < 6001)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[6000];
    ng = ck_obj_field(obj, "noGravity");
    if (ng && ng->kind == TR_CK_KIND_BOOL)
        ng->b = 1u;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= 0.5f;
        vel->u.vec2.y *= 0.5f;
    }
    sc = ck_obj_field(obj, "scale");
    if (sc && sc->kind == TR_CK_KIND_F32)
        sc->u.f32 *= 0.9f;
    return TR_TICK_OK;
}

static int storm_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    /* Projectile.cs 19311-19318. Next(4) always runs. NewDust type 70 is
     * presentation; off-screen culls before RNG. */
    if (tr_rng_next_max(&sim->main_rand, 4, 19311u) != 0)
        return TR_TICK_OK;
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 24 NewDust on-screen Projectile.cs 19312");
    }
    rc = dust_sentinel_style24(sim);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static int scale_expire(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    /* Projectile.cs 19323-19326 and 19335-19338. */
    proj->scale -= 0.05f;
    if ((double)proj->scale <= 0.2) {
        proj->scale = 0.2f;
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_024(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 24 has no sim");
    if (!tr_projectile_style24_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 24 type=%d Projectile.cs 19305",
                                (int)proj->type);
    }

    /* Projectile.cs 19307-19309. */
    proj->light = proj->scale * 0.5f;
    proj->rotation += proj->velocity.x * 0.2f;
    proj->ai[1] += 1.0f;

    if (proj->type == 94) {
        rc = storm_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        /* Projectile.cs 19320-19329. */
        proj->velocity.x *= 0.985f;
        proj->velocity.y *= 0.985f;
        if (proj->ai[1] > 130.0f) {
            rc = scale_expire(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    /* Projectile.cs 19332-19339. Type 90. */
    proj->velocity.x *= 0.96f;
    proj->velocity.y *= 0.96f;
    if (proj->ai[1] > 15.0f) {
        rc = scale_expire(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_024_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "aiStyle 24 collide has no sim");
    if (!tr_projectile_style24_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 24 type=%d Projectile.cs 14638",
                                (int)proj->type);
    }

    if (proj->type == 94) {
        /* Projectile.cs 14638-14643. 0f - v so +0 stays +0. */
        if (proj->velocity.x != last.x)
            proj->velocity.x = 0.0f - last.x;
        if (proj->velocity.y != last.y)
            proj->velocity.y = 0.0f - last.y;
        return TR_TICK_OK;
    }

    /* Type 90 is tileCollide=false. If a fixture forces a collide, C# falls
     * through to default Kill. Projectile.cs 15123-15126. */
    proj->position.x += proj->velocity.x;
    proj->position.y += proj->velocity.y;
    rc = tr_projectile_kill(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}
