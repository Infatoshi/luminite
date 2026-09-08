/* Exact port of Projectile.VanillaAI aiStyle 161 (ProjAIStyleID.ShortSword).
 * Oracle: Projectile.cs 28716-28718 dispatch and AI_161_RapierStabs at
 * 34144-34157. Census ai_styles.json projectile style=161 types 802, 842,
 * 938-945. Unknown types fail closed. No Main.rand draws. Dust and sound
 * are absent from this body; presentation paths stay skipped under
 * Main.dedServ. Kill visuals are empty for these types.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style161_types[] = {
    802, 842, 938, 939, 940, 941, 942, 943, 944, 945
};

int tr_projectile_style161_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style161_types) / sizeof(k_style161_types[0]); i++) {
        if (k_style161_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 34147. */
    return (float)3.14159265358979323846;
}

static float get_lerp_value(float from, float to, float t)
{
    /* Utils.GetLerpValue clamped: true. Utils.cs 198-218. */
    if (from < to) {
        if (t < from)
            return 0.0f;
        if (t > to)
            return 1.0f;
    } else {
        if (t < to)
            return 1.0f;
        if (t > from)
            return 0.0f;
    }
    return (t - from) / (to - from);
}

static float math_helper_clamp(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_helper_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-80. Integer half-size. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

/* Player.MountedCenter. Player.cs 2304-2307. HeightOffsetHitboxCenter is 0
 * without a mount or stool. */
static tr_tick_vec2_t mounted_center(const tr_tick_player_t *pl)
{
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + 21.0f;
    return c;
}

static int rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                  tr_tick_vec2_t pos, tr_tick_vec2_t *out)
{
    /* Player.RotatedRelativePoint(pos, reverseRotation: false,
     * addGfxOffY: false). Player.cs 2941-2964. fullRotation 0 makes
     * RotatedBy a no-op and the mount offset pair cancel. */
    if (pl->full_rotation != 0.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint fullRotation Projectile.cs 34151");
    }
    if (pl->sleeping.is_sleeping) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sleeping Projectile.cs 34151");
    }
    if (pl->sitting.is_sitting) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sitting Projectile.cs 34151");
    }
    if (pl->portable_stool_info.is_in_use) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint stool Projectile.cs 34151");
    }
    *out = pos;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_161(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    tr_tick_vec2_t mounted;
    tr_tick_vec2_t arm;
    float opacity;
    int rc;

    arm.x = 0.0f;
    arm.y = 0.0f;

    if (!tr_projectile_style161_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_161 type=%d Projectile.cs 34144",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_161 owner=%d Projectile.cs 34146",
                                (int)owner);
    }
    pl = &sim->players[owner];

    /* Projectile.cs 34147. velocity.ToRotation() + PI/2. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + k_pi() / 2.0f;
    proj->ai[0] += 1.0f;
    opacity = get_lerp_value(0.0f, 7.0f, proj->ai[0])
        * get_lerp_value(16.0f, 12.0f, proj->ai[0]);
    set_opacity(proj, opacity);

    mounted = mounted_center(pl);
    rc = rotated_relative_point(sim, pl, mounted, &arm);
    if (rc != TR_TICK_OK)
        return rc;
    /* Projectile.cs 34151. Center = arm + velocity * (ai[0] - 1). */
    set_center(proj, arm.x + proj->velocity.x * (proj->ai[0] - 1.0f),
               arm.y + proj->velocity.y * (proj->ai[0] - 1.0f));

    /* Projectile.cs 34152. Dot(velocity, UnitX) is velocity.X. */
    proj->sprite_direction = (proj->velocity.x < 0.0f) ? -1 : 1;
    if (proj->ai[0] >= 16.0f)
        return tr_projectile_kill(sim, proj);
    pl->held_proj = proj->who_am_i;
    return TR_TICK_OK;
}
