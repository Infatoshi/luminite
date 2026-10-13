/* Exact port of Projectile.VanillaAI aiStyle 28 (cold bolts).
 * Oracle: Projectile.cs 19549-19631. Census ai_styles.json projectile style=28.
 *
 * Supported types: Frost Bolt 118, Ice Blade 119, Frozen Bolt 128,
 * Ice Elemental blast 129, Ice Spike 177, Frost Hydra blast 309,
 * Ice Rod 359, type 967. Other style-28 types fail closed.
 *
 * Dust.NewDust is screen-culled before its own RNG (Dust.cs 161-165);
 * Main.rand draws in NewDust arguments and in writes after the call still
 * run, and those writes land on Main.dust[6000]. SoundEngine is skipped
 * under Main.dedServ. Straight flight and tile Kill live in the Update
 * shell (HandleMovement default OnTileCollide).
 */

#include "terraria/rotate.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style28_types[] = { 118, 119, 128, 129, 177, 309, 359, 967 };

int tr_projectile_style28_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style28_types) / sizeof(k_style28_types[0]); i++) {
        if (k_style28_types[i] == type)
            return 1;
    }
    return 0;
}



static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}


static void dust_set_no_gravity(tr_ck_value_t *obj)
{
    tr_ck_value_t *ng;
    if (!obj)
        return;
    ng = ck_obj_field(obj, "noGravity");
    if (ng && ng->kind == TR_CK_KIND_BOOL)
        ng->b = 1u;
}

static void dust_mul_vel(tr_ck_value_t *obj, float sx, float sy)
{
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= sx;
        vel->u.vec2.y *= sy;
    }
}

static void dust_set_vel(tr_ck_value_t *obj, float x, float y)
{
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x = x;
        vel->u.vec2.y = y;
    }
}

static void dust_mul_scale(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *sc;
    if (!obj)
        return;
    sc = ck_obj_field(obj, "scale");
    if (sc && sc->kind == TR_CK_KIND_F32)
        sc->u.f32 *= s;
}

static int ai28_dust(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t type,
                     int32_t alpha, float scale, tr_ck_value_t **out, int32_t *out_ds)
{
    /* Dust.NewDust(position, width, height, type, velocity.X, velocity.Y,
     * alpha, default, scale); a culled dust writes Main.dust[6000]. */
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, type, proj->velocity.x, proj->velocity.y, alpha, 0,
                             0, 0, 0, scale, &ds);

    *out = rc == TR_TICK_OK ? tr_npc_dust_obj(sim, ds) : NULL;
    *out_ds = ds;
    return rc;
}

static tr_tick_vec2_t rotated_by_random(tr_tick_sim_t *sim, float x, float y,
                                        double max_radians, uint32_t site)
{
    /* Utils.RotatedByRandom. Utils.cs 988 (include/terraria/rotate.h). */
    return tr_rotated_by_random(sim, x, y, max_radians, site);
}

int tr_projectile_ai_style_028(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    tr_ck_value_t *dust;
    int32_t ds;
    int32_t frames;
    float sarg = 1.0f;
    int32_t aarg = 0;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 28 has no sim");
    if (!tr_projectile_style28_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 28 type=%d Projectile.cs 19549",
                                (int)proj->type);
    }

    /* Projectile.cs 19551-19566. Type 967 frame and delayed dust. */
    if (proj->type == 967) {
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 5.0f && (proj->time_left % 3) == 0) {
            proj->local_ai[0] = 5.0f;
            /* Scale argument evaluates before NewDust. Projectile.cs 19555. */
            sarg = 0.35f + (float)tr_rng_next_range(&sim->main_rand, -5, 5, 19555u) * 0.01f;
            rc = ai28_dust(sim, proj, 219, 0, sarg, &dust, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_no_gravity(dust);
            dust_set_vel(dust, proj->velocity.x * 1.5f, proj->velocity.y * 1.5f);
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->frame_counter += 1;
        if (proj->frame_counter > 6) {
            proj->frame_counter = 0;
            proj->frame += 1;
            frames = 0;
            if (proj->type >= 0 && proj->type < 1022)
                frames = sim->world.proj_frames[proj->type];
            if (proj->frame >= frames)
                proj->frame = 0;
        }
    }

    /* Projectile.cs 19568-19575. Ice Spike. */
    if (proj->type == 177) {
        for (n = 0; n < 3; n++) {
            aarg = tr_rng_next_range(&sim->main_rand, 0, 101, 19570u);
            sarg = 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 40, 19570u) * 0.01f;
            rc = ai28_dust(sim, proj, 137, aarg, sarg, &dust, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_no_gravity(dust);
            dust_mul_vel(dust, 0.3f, 0.3f);
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 19577-19584. Frost Bolt. */
    if (proj->type == 118) {
        for (n = 0; n < 2; n++) {
            rc = ai28_dust(sim, proj, 92, 50, 1.2f, &dust, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_no_gravity(dust);
            dust_mul_vel(dust, 0.3f, 0.3f);
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 19586-19593. Ice Blade / Frozen Bolt / Ice Rod. */
    if (proj->type == 119 || proj->type == 128 || proj->type == 359) {
        for (n = 0; n < 3; n++) {
            rc = ai28_dust(sim, proj, 92, 50, 1.2f, &dust, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_no_gravity(dust);
            dust_mul_vel(dust, 0.3f, 0.3f);
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 19595-19602. Frost Hydra blast. */
    if (proj->type == 309) {
        for (n = 0; n < 3; n++) {
            rc = ai28_dust(sim, proj, 185, 50, 1.2f, &dust, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_no_gravity(dust);
            dust_mul_vel(dust, 0.3f, 0.3f);
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 19604-19613. Ice Elemental blast. */
    if (proj->type == 129) {
        for (n = 0; n < 6; n++) {
            int32_t nv;
            int32_t ns;
            rc = ai28_dust(sim, proj, 106, 100, 1.0f, &dust, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_no_gravity(dust);
            nv = tr_rng_next_max(&sim->main_rand, 4, 19609u);
            dust_mul_vel(dust, 0.1f + (float)nv * 0.1f,
                         0.1f + (float)nv * 0.1f);
            ns = tr_rng_next_max(&sim->main_rand, 5, 19611u);
            dust_mul_scale(dust, 1.0f + (float)ns * 0.1f);
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 19615-19630. First-tick sound / type 967 burst. */
    if (proj->ai[1] != 0.0f)
        return TR_TICK_OK;

    proj->ai[1] = 1.0f;
    if (proj->type == 967) {
        for (n = 0; n < 10; n++) {
            tr_tick_vec2_t spun;
            sarg = 0.4f + (float)tr_rng_next_range(&sim->main_rand, -20, 40, 19621u) * 0.01f;
            rc = ai28_dust(sim, proj, 219, 0, sarg, &dust, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_no_gravity(dust);
            spun = rotated_by_random(sim, proj->velocity.x * 0.5f,
                                     proj->velocity.y * 0.5f, 0.5, 19623u);
            dust_set_vel(dust, spun.x, spun.y);
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 19626. */
    } else {
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 19629. */
    }
    return TR_TICK_OK;
}
