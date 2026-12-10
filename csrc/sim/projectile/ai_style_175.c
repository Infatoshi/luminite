/* Exact port of Projectile.VanillaAI aiStyle 175 (ProjAIStyleID.TitaniumShard).
 * Oracle: Projectile.cs 28758-28760 dispatch and AI_175_TitaniumStormShards
 * at 32295-32319. Census ai_styles.json projectile style=175 type 908
 * Titanium Storm shard. Unknown types fail closed.
 *
 * Owner-orbit: Kill when the owner is inactive, dead, or missing buff 306
 * (hasTitaniumStormBuff). First tick picks frame and rotation from Main.rand.
 * Later ticks advance rotation, pack group index into the 2pi orbit angle
 * with miscCounterNormalized, lerp Center toward the elliptical slot, and
 * write localAI[0] = sin(angle). Dust, light, and sound are absent from this
 * body; Kill has no type-908 visual arm under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

enum { TR_STYLE175_GROUP_SCAN = 1000 };

int tr_projectile_style175_supported_type(int32_t type)
{
    return type == 908;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 32306 / 32311. */
    return (float)3.14159265358979323846;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t width, int32_t height)
{
    /* Entity.Center getter. Entity.cs 75-77. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(width / 2);
    c.y = pos.y + (float)(height / 2);
    return c;
}

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-80. Integer half-size. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    tr_tick_vec2_t r;
    r.x = (float)cos((double)f);
    r.y = (float)sin((double)f);
    return r;
}

static void group_index(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                        int32_t *index, int32_t *total)
{
    /* AI_GetMyGroupIndexAndFillBlackList. Projectile.cs 36490-36503.
     * blackListedTargets is null and unused. Scan 1000 projectile slots. */
    int32_t i;
    int32_t n;

    *index = 0;
    *total = 0;
    n = sim->projectile_count;
    if (n > TR_STYLE175_GROUP_SCAN)
        n = TR_STYLE175_GROUP_SCAN;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < n; i++) {
        const tr_tick_projectile_t *other = &sim->projectiles[i];
        if (!other->active || other->owner != proj->owner || other->type != proj->type)
            continue;
        /* Projectile.cs 36496. Type 759 frame gate is unreachable for 908. */
        if (proj->who_am_i > i)
            (*index)++;
        (*total)++;
    }
}

int tr_projectile_ai_style_175(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    int32_t index;
    int32_t total;
    float f;
    float num;
    float two_pi;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t vector2;
    tr_tick_vec2_t center;
    tr_tick_vec2_t player_center;
    tr_tick_vec2_t value;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 175 has no sim");
    if (!tr_projectile_style175_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_175 type=%d Projectile.cs 32295",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_175 owner=%d Projectile.cs 32297",
                                (int)owner);
    }
    pl = &sim->players[owner];

    /* Projectile.cs 32298-32300. */
    if (!pl->active || pl->dead || !pl->has_titanium_storm_buff) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 32303-32307. First-tick frame and rotation. */
    if (proj->frame_counter == 0) {
        proj->frame_counter = 1;
        proj->frame = tr_rng_next_max(&sim->main_rand, 12, 32304u);
        proj->rotation = (float)tr_rng_next_double(&sim->main_rand, 32305u)
            * (k_pi() * 2.0f);
    }

    /* Projectile.cs 32309. */
    proj->rotation += k_pi() / 200.0f;

    group_index(sim, proj, &index, &total);
    /* Projectile.cs 32311. miscCounterNormalized is miscCounter / 300f. */
    two_pi = k_pi() * 2.0f;
    f = ((float)index / (float)total
         + (float)pl->misc_counter / 300.0f * 6.0f)
        * two_pi;
    num = 24.0f + (float)total * 6.0f;

    /* Projectile.cs 32313-32314. Center += player.position - oldPosition. */
    vector.x = pl->position.x - pl->old_position.x;
    vector.y = pl->position.y - pl->old_position.y;
    center = entity_center(proj->position, proj->width, proj->height);
    set_center(proj, center.x + vector.x, center.y + vector.y);

    /* Projectile.cs 32315-32318. ToRotationVector2, localAI[0], Lerp 0.3. */
    vector2 = to_rotation_vector2(f);
    proj->local_ai[0] = vector2.y;
    player_center = entity_center(pl->position, pl->width, pl->height);
    value.x = player_center.x + vector2.x * 1.0f * num;
    value.y = player_center.y + vector2.y * 0.05f * num;
    center = entity_center(proj->position, proj->width, proj->height);
    set_center(proj,
               center.x + (value.x - center.x) * 0.3f,
               center.y + (value.y - center.y) * 0.3f);
    return TR_TICK_OK;
}
