/* Exact port of Projectile.VanillaAI aiStyle 88 (cultist / vortex lightning).
 * Oracle: Projectile.cs 24468-24747. Census: CultistBossLightningOrb 465,
 * CultistBossLightningOrbArc 466, VortexLightning 580.
 *
 * Type 465 is the orb. Types 466/580 need TrailingMode 1 in the Update
 * shell and stay fail-closed in this file until that lands. SoundEngine
 * and Lighting.AddLight are skipped under Main.dedServ. Dust.NewDust
 * screen-culls before RNG. NewProjectile of type 466 at ai[0]%30==0 is
 * fail-closed (Projectile.cs 24515).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style88_types[] = { 465, 466, 580 };

int tr_projectile_style088_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style88_types) / sizeof(k_style88_types[0]); i++) {
        if (k_style88_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_088_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    (void)last;
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 88 collide has no sim");
    /* Projectile.cs 14377-14382. */
    if (proj->type != 466 && proj->type != 580)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide type=%d Projectile.cs 14377",
                                (int)proj->type);
    if (proj->local_ai[1] < 1.0f) {
        proj->local_ai[1] += 2.0f;
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_088_trailing_mode1(tr_tick_sim_t *sim,
                                              tr_tick_projectile_t *proj,
                                              int32_t slot)
{
    (void)slot;
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 88 trail has no sim");
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented TrailingMode=1 Projectile.cs 13379");
}

static int style465(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t frames;

    /* Projectile.cs 24470-24473. PlaySound skipped under dedServ. */
    if (proj->local_ai[1] == 0.0f)
        proj->local_ai[1] = 1.0f;

    /* Projectile.cs 24475-24487. */
    if (proj->ai[0] < 180.0f) {
        proj->alpha -= 5;
        if (proj->alpha < 0)
            proj->alpha = 0;
    } else {
        proj->alpha += 5;
        if (proj->alpha > 255) {
            proj->alpha = 255;
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
    }

    /* Projectile.cs 24489-24516. */
    proj->ai[0] += 1.0f;
    if (fmodf(proj->ai[0], 30.0f) == 0.0f && proj->ai[0] < 180.0f
        && sim->world.net_mode != 1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NewProjectile type 466 Projectile.cs 24515");
    }

    /* Projectile.cs 24519 lighting skipped. 24520-24524 frames. */
    proj->frame_counter++;
    if (proj->frame_counter >= 4) {
        proj->frame_counter = 0;
        proj->frame++;
        frames = 1;
        if (proj->type >= 0 && proj->type < 1022)
            frames = sim->world.proj_frames[proj->type];
        if (proj->frame >= frames)
            proj->frame = 0;
    }

    /* Projectile.cs 24526-24557. */
    if (proj->alpha >= 150 || !(proj->ai[0] < 180.0f))
        return TR_TICK_OK;

    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented aiStyle 88 type 465 dust Projectile.cs 24529");
}

int tr_projectile_ai_style_088(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 88 has no sim");
    if (!tr_projectile_style088_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 88 type=%d Projectile.cs 24468",
                                (int)proj->type);
    }
    if (proj->type == 465)
        return style465(sim, proj);
    if (proj->type == 466)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 88 type 466 Projectile.cs 24559");
    if (proj->type == 580)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 88 type 580 Projectile.cs 24646");
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented aiStyle 88 body Projectile.cs 24468");
}
