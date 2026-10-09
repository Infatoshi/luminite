/* Exact port of Projectile.VanillaAI aiStyle 56 (Pumpking's flaming
 * scythe, type 329). Oracle: Projectile.cs 21962-21977. */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

int tr_projectile_style56_supported_type(int32_t type)
{
    return type == 329;
}

int tr_projectile_ai_style_056(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!tr_projectile_style56_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_056 type=%d Projectile.cs 21962",
                                (int)proj->type);
    if (proj->local_ai[0] == 0.0f) {
        proj->local_ai[0] = 1.0f;
        proj->rotation = proj->ai[0];
        proj->sprite_direction = -tr_f32_to_i32(proj->ai[1]);
    }
    if (fabsf(proj->velocity.x) + fabsf(proj->velocity.y) < 16.0f) {
        proj->velocity.x *= 1.05f;
        proj->velocity.y *= 1.05f;
    }
    proj->direction = proj->velocity.x < 0.0f ? -1 : 1;
    proj->rotation += (fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) * 0.025f
        * (float)proj->direction;
    return TR_TICK_OK;
}
