/* Exact port of Projectile.VanillaAI aiStyle 78 (ProjAIStyleID.Xenopopper).
 * Oracle: Projectile.cs 23494-23516 inline body, OnTileCollide 14350-14358,
 * Kill 53106-53125. Census ai_styles.json projectile style=78 type 444.
 *
 * Supported type: 444 (Xenopopper bubble). Other types fail closed.
 * Dust.NewDust screen-culls before RNG; PlaySound is skipped under
 * Main.dedServ / the headless SoundEngine stub. Kill still draws
 * Main.rand.Next(5, 9) and writes the culled dummy dust slot, then
 * NewProjectile toward the cursor using localAI[0]/localAI[1].
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

int tr_projectile_style78_supported_type(int32_t type)
{
    return type == 444;
}

static double math_pi(void)
{
    return 3.14159265358979323846;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 75-78. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static void to_rotation_vector2(float f, float *ox, float *oy)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    *ox = (float)cos((double)f);
    *oy = (float)sin((double)f);
}

static void vec2_rotated_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Cos/Sin of double, then float. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. 1f / (float)Math.Sqrt((double)(x*x + y*y)). */
    float inv = 1.0f / (float)sqrt((double)(x * x + y * y));
    *ox = x * inv;
    *oy = y * inv;
}

static float math_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 235-238. */
    return a + (b - a) * t;
}



static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}


static int kill_dust_dummy(tr_tick_sim_t *sim, float cx, float cy)
{
    /* Culled NewDust returns 6000; Kill still writes velocity, position,
     * noGravity on the dummy. Projectile.cs 53110-53114. */
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int32_t ds;
    int rc;

    {
        ds = 6000;

        /* Dust.NewDust(Center, 0, 0, 171, 0, 0, 100, default, 1.4f). */
        rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 171, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.4f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        slot = tr_npc_dust_obj(sim, ds);
    }
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity");
    v->u.vec2.x *= 0.8f;
    v->u.vec2.y *= 0.8f;
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].position");
    v->u.vec2.x = math_lerp(v->u.vec2.x, cx, 0.5f);
    v->u.vec2.y = math_lerp(v->u.vec2.y, cy, 0.5f);
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity");
    v->b = 1;
    /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    return tr_world_dust_typed_sync_slot(sim, ds);
}

int tr_projectile_ai_style_078(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float hx;
    float hy;
    float num644;
    float num645;
    double num646;
    float rx;
    float ry;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 78 has no sim");
    if (!tr_projectile_style78_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 78 type=%d Projectile.cs 23494",
                                (int)proj->type);
    }

    /* Projectile.cs 23495-23499. */
    if (proj->alpha > 0)
        proj->alpha -= 30;
    if (proj->alpha < 0)
        proj->alpha = 0;

    /* Projectile.cs 23501-23513. ai[0] is the desired heading, not a timer. */
    to_rotation_vector2(proj->ai[0], &hx, &hy);
    num644 = vec2_to_rotation(proj->velocity.x, proj->velocity.y);
    num645 = vec2_to_rotation(hx, hy);
    /* C# `double num646 = num645 - num644` subtracts as float, then widens.
     * Projectile.cs 23505. */
    num646 = (double)(num645 - num644);
    if (num646 > math_pi())
        num646 -= math_pi() * 2.0;
    if (num646 < -math_pi())
        num646 += math_pi() * 2.0;
    /* 0.05000000074505806 is (double)0.05f. Projectile.cs 23511. */
    vec2_rotated_by(proj->velocity.x, proj->velocity.y,
                    num646 * (double)0.05f, &rx, &ry);
    proj->velocity.x = rx * 0.96f;
    proj->velocity.y = ry * 0.96f;
    proj->rotation = vec2_to_rotation(proj->velocity.x, proj->velocity.y)
        - (float)math_pi() / 2.0f;
    if (sim->world.my_player == proj->owner && proj->time_left > 60)
        proj->time_left = 60;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_078_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "aiStyle 78 OnTileCollide has no sim");
    if (!tr_projectile_style78_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide type=%d Projectile.cs 14350",
                                (int)proj->type);
    }
    /* Projectile.cs 14350-14358. 0f - v keeps +0. */
    if (proj->velocity.x != last.x)
        proj->velocity.x = 0.0f - last.x;
    if (proj->velocity.y != last.y)
        proj->velocity.y = 0.0f - last.y;
    proj->ai[0] = vec2_to_rotation(proj->velocity.x, proj->velocity.y);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_078_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int32_t num347;
    int32_t num348;
    int32_t child_type;
    int32_t slot;
    int rc;
    float cx;
    float cy;
    float dx;
    float dy;
    float nx;
    float ny;
    tr_tick_vec2_t aim;
    tr_tick_player_t *pl;
    tr_tick_projectile_t *child;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 78 Kill has no sim");
    if (!tr_projectile_style78_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=%d Projectile.cs 53106",
                                (int)proj->type);
    }

    /* Projectile.cs 53107. SoundEngine.PlaySound skipped under dedServ. */
    cx = center_x(proj);
    cy = center_y(proj);
    num347 = tr_rng_next_range(&sim->main_rand, 5, 9, 53108u);
    for (num348 = 0; num348 < num347; num348++) {
        /* Dust.NewDust(Center, 0, 0, 171, ...). Projectile.cs 53110. */
        rc = kill_dust_dummy(sim, cx, cy);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "Kill type 444 owner=%d Projectile.cs 53117",
                                (int)proj->owner);
    pl = &sim->players[proj->owner];
    /* Projectile.cs 53118-53124. */
    aim.x = sim->world.screen_position.x + (float)sim->world.mouse_x;
    aim.y = sim->world.screen_position.y + (float)sim->world.mouse_y;
    if (pl->grav_dir == -1.0f)
        aim.y = (float)(sim->world.screen_height - sim->world.mouse_y)
            + sim->world.screen_position.y;
    dx = aim.x - cx;
    dy = aim.y - cy;
    vec2_normalize(dx, dy, &nx, &ny);
    nx *= proj->local_ai[1];
    ny *= proj->local_ai[1];
    child_type = tr_f32_to_i32(proj->local_ai[0]);
    rc = tr_projectile_new(sim, cx, cy, nx, ny, child_type, proj->damage,
                           proj->knock_back, proj->owner, 0.0f, 0.0f, 0.0f,
                           &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "Kill type 444 NewProjectile slot %d Projectile.cs 53124",
                                (int)slot);
    /* ApplyStatsFromSource parent-projectile stack. Projectile.TML.cs 145-159.
     * FindBannerToAssociateTo copies bannerIdToRespondTo. Projectile.cs 9381. */
    child = &sim->projectiles[slot];
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    return TR_TICK_OK;
}
