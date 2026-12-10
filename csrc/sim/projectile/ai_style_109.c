/* Exact port of Projectile.VanillaAI aiStyle 109: the Mechanic's thrown
 * wrench 582 returning to her. Oracle: Projectile.cs 26248-26283
 * (critters lane). Supported type: 582. */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

int tr_projectile_style109_supported_type(int32_t type)
{
    return type == 582;
}

int tr_projectile_ai_style_109(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!tr_projectile_style109_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=109 type=%d Projectile.cs 26248",
                                (int)proj->type);
    if (proj->local_ai[1] == 0.0f)
        proj->local_ai[1] = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                                 + proj->velocity.y * proj->velocity.y));
    if (proj->ai[0] == 0.0f) {
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 30.0f) {
            proj->ai[0] = 1.0f;
            proj->local_ai[0] = 0.0f;
            return TR_TICK_OK;
        }
    } else if (proj->ai[0] == 1.0f) {
        int32_t ni = tr_f32_to_i32(proj->ai[1]);
        const tr_tick_npc_t *owner;
        float ox, oy, dx, dy, len, inv, num877;

        if (ni < 0 || ni >= TR_TICK_SIM_NPC_CAP || ni >= 201)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_109 ai[1] slot Projectile.cs 26262");
        owner = &sim->npcs[ni];
        if (!owner->active || owner->type != 124)
            return tr_projectile_kill(sim, proj);
        if (ni < 200)
            sim->world.npc_lazy_npc_owned_projectile_search_array[ni] = (int32_t)(proj - sim->projectiles);
        ox = owner->position.x + (float)(owner->width / 2);
        oy = owner->position.y + (float)(owner->height / 2);
        proj->tile_collide = 0;
        num877 = proj->local_ai[1];
        dx = ox - (proj->position.x + (float)(proj->width / 2));
        dy = oy - (proj->position.y + (float)(proj->height / 2));
        len = (float)sqrt((double)(dx * dx + dy * dy));
        if (len < num877)
            return tr_projectile_kill(sim, proj);
        inv = 1.0f / len; /* Vector2.Normalize */
        dx = dx * inv * num877;
        dy = dy * inv * num877;
        proj->velocity.x = proj->velocity.x + (dx - proj->velocity.x) * 0.04f;
        proj->velocity.y = proj->velocity.y + (dy - proj->velocity.y) * 0.04f;
    }
    proj->rotation += 3.14159274f / 10.0f;
    return TR_TICK_OK;
}
