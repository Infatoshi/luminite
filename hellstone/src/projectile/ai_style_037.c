/* Exact port of Projectile.VanillaAI aiStyle 37 (trap blade 186).
 * Oracle: Projectile.cs 20468-20493. Sound is absent under dedServ.
 * Unknown types fail closed. */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/projectile/projectile.h"

#include <math.h>
#include <string.h>

int tr_projectile_style37_supported_type(int32_t type)
{
    return type == 186;
}

static float cx_of(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static float cy_of(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static int solid_collision(const tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    return tr_collision_solid_collision(&ctx, pos, proj->width, proj->height);
}

int tr_projectile_ai_style_037(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float ox, oy, dx, dy;

    if (!tr_projectile_style37_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=37 type=%d Projectile.cs 20468",
                                (int)proj->type);
    if (proj->ai[1] == 0.0f) {
        proj->ai[1] = 1.0f;
        proj->local_ai[0] = cx_of(proj) - proj->velocity.x * 1.5f;
        proj->local_ai[1] = cy_of(proj) - proj->velocity.y * 1.5f;
    }
    ox = proj->local_ai[0];
    oy = proj->local_ai[1];
    dx = cx_of(proj) - ox;
    dy = cy_of(proj) - oy;
    proj->rotation = (float)atan2((double)dy, (double)dx) - 3.14159274f / 2.0f;
    if (proj->ai[0] == 0.0f) {
        if (solid_collision(sim, proj)) {
            proj->velocity.x *= -1.0f;
            proj->velocity.y *= -1.0f;
            proj->ai[0] += 1.0f;
            return TR_TICK_OK;
        }
        if ((float)sqrt((double)(dx * dx + dy * dy)) > 300.0f) {
            proj->velocity.x *= -1.0f;
            proj->velocity.y *= -1.0f;
            proj->ai[0] += 1.0f;
        }
    } else if (solid_collision(sim, proj)
               || (float)sqrt((double)(dx * dx + dy * dy))
                   < (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                          + proj->velocity.y * proj->velocity.y))) {
        return tr_projectile_kill(sim, proj);
    }
    return TR_TICK_OK;
}
