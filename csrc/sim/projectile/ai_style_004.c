/* Exact port of Projectile.VanillaAI aiStyle 4 (ProjAIStyleID.Vilethorn).
 * Oracle: Projectile.cs 17594-17707 inline body. Census ai_styles.json
 * projectile style=4 method=inline. Types 7/8 Vilethorn, 150-152 Nettle
 * Burst, 493/494 Crystal Vile Shard. Other style-4 types fail closed.
 *
 * PlaySound is skipped under Main.dedServ. Dust.NewDust screen-culls
 * before RNG except the Next(68, 71) argument on types 493/494.
 */

#include "terraria/npc/combat.h"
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

    /* Projectile.cs 17672-17696. The dust type argument draws first. */
    float sx = proj->velocity.x * 0.025f, sy = proj->velocity.y * 0.025f;

    if ((proj->type >= 150 && proj->type <= 152) || proj->type == 493 || proj->type == 494) {
        for (i = 0; i < 8; i++) {
            int32_t dt = proj->type >= 150 && proj->type <= 152
                ? 7 : tr_rng_next_range(&sim->main_rand, 68, 71, 17683u);
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, sx, sy, 200, 0, 0, 0, 0, 1.3f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        int32_t ds;

        for (i = 0; i < 3; i++) {
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 18, sx, sy, 170, 0, 0, 0, 0, 1.2f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 14, 0.0f, 0.0f, 170, 0, 0, 0, 0, 1.1f, &ds);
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
