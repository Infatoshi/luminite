/* Exact port of Projectile.VanillaAI aiStyle 50 (inferno).
 * Oracle: Projectile.cs 21284-21372 inline body. Kill 53902-53908.
 * Census ai_styles.json projectile style=50 types 291, 292, 295, 296.
 *
 * Type 291 Inferno Fork bolt and type 295 Inferno Bolt fly, emit culled
 * dust, and Kill into a blast (292 / 296) through Projectile.NewProjectile.
 * Types 292 and 296 grow ai[0] until the dust budget hits 0, then Kill.
 * Dust.NewDust screen-culls before its own RNG (Dust.cs 161-165); writes
 * after a culled NewDust still land on Main.dust[6000]. PlaySound is
 * skipped under Main.dedServ. Other style-50 types fail closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style50_types[] = { 291, 292, 295, 296 };

int tr_projectile_style50_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style50_types) / sizeof(k_style50_types[0]); i++) {
        if (k_style50_types[i] == type)
            return 1;
    }
    return 0;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static int bolt_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int times,
                     int32_t line)
{
    /* Projectile.cs 21309-21316 and 21322-21329. Real Dust.NewDust
     * (off-screen the dummy 6000 takes the writes). */
    int i, rc;

    (void)line;
    for (i = 0; i < times; i++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             174, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.2f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.1f,
                                          proj->velocity.y * 0.1f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int blast_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float budget)
{
    int32_t n;
    int rc;
    float num389, num390, num391, num392;
    int32_t dx, dy;

    /* Projectile.cs 21355-21371. Next draws sit before NewDust. */
    for (n = 0; (float)n < budget; n++) {
        int32_t ds = 6000;
        float px, py;

        num389 = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 21356u);
        num390 = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 21357u);
        num391 = (float)tr_rng_next_range(&sim->main_rand, 3, 9, 21358u);
        num392 = (float)sqrt((double)(num389 * num389 + num390 * num390));
        num392 = num391 / num392;
        num389 *= num392;
        num390 *= num392;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             174, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        px = center_x(proj);
        py = center_y(proj);
        dx = tr_rng_next_range(&sim->main_rand, -10, 11, 21367u);
        dy = tr_rng_next_range(&sim->main_rand, -10, 11, 21368u);
        rc = tr_npc_dust_set_vec2(sim, ds, "position", px + (float)dx, py + (float)dy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", num389, num390);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int spawn_blast(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                       int32_t type, int32_t damage, uint32_t line)
{
    int32_t slot;
    int rc;
    tr_tick_projectile_t *child;

    /* Projectile.NewProjectile. Projectile.cs 9159.
     * GetProjectileSource_FromThis is EntitySource_Parent. Projectile.cs 16486.
     * ApplyStatsFromSource stacks parent crit / armorPenetration. */
    rc = tr_projectile_new(sim, center_x(proj), center_y(proj), 0.0f, 0.0f,
                           type, damage, proj->knock_back, proj->owner,
                           0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 50 NewProjectile slot %d Projectile.cs %u",
                                (int)slot, line);
    child = &sim->projectiles[slot];
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    return TR_TICK_OK;
}

int tr_projectile_style50_kill_visuals(tr_tick_sim_t *sim,
                                       tr_tick_projectile_t *proj)
{
    int32_t dmg;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 50 Kill has no sim");
    if (!tr_projectile_style50_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 50 type=%d Projectile.cs 53902",
                                (int)proj->type);
    }
    if (proj->type == 291) {
        /* Projectile.cs 53902-53904. */
        if (proj->owner == sim->world.my_player)
            return spawn_blast(sim, proj, 292, proj->damage, 53904u);
        return TR_TICK_OK;
    }
    if (proj->type == 295) {
        /* Projectile.cs 53906-53908. conv.i4 of (double)damage * 0.75. */
        if (proj->owner == sim->world.my_player) {
            dmg = tr_f64_to_i32((double)proj->damage * 0.75);
            return spawn_blast(sim, proj, 296, dmg, 53908u);
        }
        return TR_TICK_OK;
    }
    /* Types 292 and 296 have no Kill visuals. */
    return TR_TICK_OK;
}

static int type_291(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag19;
    int flag20;
    int rc;

    /* Projectile.cs 21286-21318. PlaySound skipped under dedServ. */
    if (proj->local_ai[0] == 0.0f)
        proj->local_ai[0] += 1.0f;

    flag19 = 0;
    flag20 = 0;
    if (proj->velocity.x < 0.0f && proj->position.x < proj->ai[0])
        flag19 = 1;
    if (proj->velocity.x > 0.0f && proj->position.x > proj->ai[0])
        flag19 = 1;
    if (proj->velocity.y < 0.0f && proj->position.y < proj->ai[1])
        flag20 = 1;
    if (proj->velocity.y > 0.0f && proj->position.y > proj->ai[1])
        flag20 = 1;
    if (flag19 && flag20) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return bolt_dust(sim, proj, 10, 21310);
}

static int type_295(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 21321-21331. */
    return bolt_dust(sim, proj, 8, 21323);
}

static int type_blast(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num387;
    int rc;

    /* Projectile.cs 21334-21371. PlaySound skipped under dedServ. */
    if (proj->local_ai[0] == 0.0f)
        proj->local_ai[0] += 1.0f;

    proj->ai[0] += 1.0f;
    if (proj->type == 296)
        proj->ai[0] += 3.0f;

    num387 = 25.0f;
    if (proj->ai[0] > 540.0f)
        num387 -= (proj->ai[0] - 180.0f) / 2.0f;
    if (num387 <= 0.0f) {
        num387 = 0.0f;
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 296)
        num387 *= 0.7f;
    return blast_dust(sim, proj, num387);
}

int tr_projectile_ai_style_050(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 50 has no sim");
    if (!tr_projectile_style50_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 50 type=%d Projectile.cs 21284",
                                (int)proj->type);
    }
    if (proj->type == 291)
        return type_291(sim, proj);
    if (proj->type == 295)
        return type_295(sim, proj);
    return type_blast(sim, proj);
}
