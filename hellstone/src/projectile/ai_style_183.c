/* Exact port of Projectile.VanillaAI aiStyle 183 (ProjAIStyleID.ZoologistStike).
 * Oracle: Projectile.cs 28782-28785 dispatch and AI_183_ZoologistStrike at
 * 30431-30442. Census ai_styles.json projectile style=183 types 880, 929
 * (ZoologistStrikeGreen, ZoologistStrikeRed). Unknown types fail closed.
 * No Main.rand draws. Dust, light, and sound are absent from this body;
 * presentation paths stay skipped under Main.dedServ. Kill visuals are
 * empty for these types.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

static const int32_t k_style183_types[] = { 880, 929 };

int tr_projectile_style183_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style183_types) / sizeof(k_style183_types[0]); i++) {
        if (k_style183_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_183(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t frames;

    if (!tr_projectile_style183_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_183 type=%d Projectile.cs 30431",
                                (int)proj->type);
    }

    /* Projectile.cs 30433-30434. */
    proj->velocity.x *= 0.2f;
    proj->velocity.y = 0.0f;
    /* Projectile.cs 30435-30437. spriteDirection = (direction = 1), then
     * the negative-vx override. */
    proj->direction = 1;
    proj->sprite_direction = 1;
    if (proj->velocity.x < 0.0f) {
        proj->direction = -1;
        proj->sprite_direction = -1;
    }

    /* Projectile.cs 30439-30441. Main.projFrames[880] and [929] are 8. */
    if (proj->type < 0 || proj->type >= (int32_t)(sizeof(sim->world.proj_frames)
                                                 / sizeof(sim->world.proj_frames[0]))) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_183 projFrames type=%d Projectile.cs 30440",
                                (int)proj->type);
    }
    frames = sim->world.proj_frames[proj->type];
    proj->frame++;
    if (proj->frame >= frames)
        proj->frame = frames - 1;
    return TR_TICK_OK;
}
