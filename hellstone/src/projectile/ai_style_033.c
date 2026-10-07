/* Exact port of Projectile.VanillaAI aiStyle 33 (ProjAIStyleID.Flare).
 * Oracle: Projectile.cs 20095-20178 inline body, OnTileCollide 14585-14594.
 * Census ai_styles.json projectile style=33 types 163, 310, 1008-1011.
 *
 * Supported types: Flare 163, Blue Flare 310, Spelunker Flare 1008,
 * Cursed Flare 1009, Rainbow Flare 1010, Shimmer Flare 1011. Unknown
 * types fail closed. Dust.NewDust screen-culls before RNG; callers still
 * write Main.dust[6000]. Lighting.AddLight is skipped under TerraRL
 * headless / netMode 2. Type 1008's SpelunkerProjectileHelper.CheckSpot
 * draws Main.rand before NewDust and stays fail-closed. Type 1010's
 * hslToRgb dummy writes stay fail-closed once alpha < 70.
 */

#include "terraria/dust_cull.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style33_types[] = { 163, 310, 1008, 1009, 1010, 1011 };

int tr_projectile_style33_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style33_types) / sizeof(k_style33_types[0]); i++) {
        if (k_style33_types[i] == type)
            return 1;
    }
    return 0;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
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
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for dummy write Dust.cs 100");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int flare_dust_dummy(tr_tick_sim_t *sim, float num282, float num283)
{
    tr_ck_value_t *slot = NULL;
    tr_ck_value_t *v;
    int rc;

    /* Projectile.cs 20136-20141. NewDust is screen-culled; dummy writes remain. */
    rc = dust_dummy(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] missing");
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    v->u.vec2.x -= num282 * 1.0f;
    v->u.vec2.y -= num283 * 1.0f;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x -= num282;
    v->u.vec2.y -= num283;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_033(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num281;
    float num282;
    float num283;
    float num284;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 33 has no sim");
    if (!tr_projectile_style33_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 33 type=%d Projectile.cs 20095",
                                (int)proj->type);
    }

    /* Projectile.cs 20097-20100. */
    if (proj->alpha > 0) {
        proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }

    /* Projectile.cs 20103-20112. */
    num281 = 4.0f;
    num282 = proj->ai[0];
    num283 = proj->ai[1];
    if (num282 == 0.0f && num283 == 0.0f)
        num282 = 1.0f;
    num284 = (float)sqrt((double)(num282 * num282 + num283 * num283));
    num284 = num281 / num284;
    num282 *= num284;
    num283 *= num284;

    /* Projectile.cs 20113-20148. Dust.NewDust screen-culls before RNG. */
    if (proj->alpha < 70) {
        if (proj->type == 1010) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 33 type=1010 hslToRgb Projectile.cs 20142");
        }
        {
            int rc = tr_dust_require_culled_near(sim, proj->position.x, proj->position.y,
                                                 proj->width, proj->height, 128,
                                                 "Projectile.cs 20136");
            if (rc != TR_TICK_OK)
                return rc;
            rc = flare_dust_dummy(sim, num282, num283);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 20151-20173. */
    if (proj->local_ai[0] == 0.0f) {
        proj->ai[0] = proj->velocity.x;
        proj->ai[1] = proj->velocity.y;
        proj->local_ai[1] += 1.0f;
        if (proj->local_ai[1] >= 30.0f) {
            proj->velocity.y += 0.09f;
            proj->local_ai[1] = 30.0f;
        }
    } else {
        tr_collision_ctx_t ctx;
        tr_vec2_t pos;

        fill_ctx(sim, &ctx);
        pos.x = proj->position.x;
        pos.y = proj->position.y;
        if (!tr_collision_solid_collision(&ctx, pos, proj->width, proj->height)) {
            proj->local_ai[0] = 0.0f;
            proj->local_ai[1] = 30.0f;
        }

        if (proj->type == 1008 && sim->world.net_mode != 2) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented SpelunkerProjectileHelper type=1008 Projectile.cs 20166");
        }

        proj->damage = 0;
    }

    /* Projectile.cs 20175-20177. 1.57f is the C# literal, not PI/2. */
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;
    proj->rotation = (float)atan2((double)proj->ai[1], (double)proj->ai[0])
        + 1.57f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_033_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 33 collide has no sim");
    if (!tr_projectile_style33_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 33 type=%d Projectile.cs 14585",
                                (int)proj->type);
    }

    /* Projectile.cs 14586-14593. Stick: embed by lastVelocity, zero vel. */
    if (proj->local_ai[0] == 0.0f) {
        if (proj->wet) {
            proj->position.x += last.x / 2.0f;
            proj->position.y += last.y / 2.0f;
        } else {
            proj->position.x += last.x;
            proj->position.y += last.y;
        }
        proj->velocity.x *= 0.0f;
        proj->velocity.y *= 0.0f;
        proj->local_ai[0] = 1.0f;
    }
    return TR_TICK_OK;
}
