/* Exact port of Projectile.VanillaAI aiStyle 42 (ProjAIStyleID.CrystalLeaf).
 * Oracle: Projectile.cs 20753-20814 inline body. Census ai_styles.json
 * projectile style=42 type 226 Crystal Leaf. Unknown types fail closed.
 *
 * Owner binding sits the leaf above the owner's head, Kill()s when
 * crystalLeaf is false, then scans Main.npc and fires type 227 through
 * NewProjectile when owner == myPlayer and crystalLeafCooldown is 0.
 * 1.4.4.9 stores the shot cooldown on Player.crystalLeafCooldown, not
 * projectile.ai[1]. Dust, sound, and lighting are presentation.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

int tr_projectile_style42_supported_type(int32_t type)
{
    return type == 226;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t width, int32_t height)
{
    /* Entity.Center. Entity.cs 75-77. Integer half-width / half-height. */
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(width / 2);
    c.y = pos.y + (float)(height / 2);
    return c;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage)
        return 0;
    if (npc->friendly)
        return 0;
    return !npc->immortal;
}

static int style42_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                               const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;

    /* Collision.CanHit(position, width, height, npc.position, ...).
     * Projectile.cs 20787. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq,
                                proj->position.x, proj->position.y,
                                proj->width, proj->height,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height);
}

static int solve_quadratic(float a, float b, float c, float *r1, float *r2)
{
    /* Utils.SolveQuadratic. Utils.cs 287-303. */
    float num;

    *r1 = 0.0f;
    *r2 = 0.0f;
    num = b * b - 4.0f * a * c;
    if (num > 0.0f) {
        *r1 = (0.0f - b + (float)sqrt((double)num)) / (2.0f * a);
        *r2 = (0.0f - b - (float)sqrt((double)num)) / (2.0f * a);
        return 1;
    }
    if (num < 0.0f)
        return 0;
    *r1 = *r2 = (0.0f - b + (float)sqrt((double)num)) / (2.0f * a);
    return 1;
}

static int get_chase_results(tr_tick_vec2_t chaser_pos, float chaser_speed,
                             tr_tick_vec2_t runner_pos, tr_tick_vec2_t runner_vel,
                             int *happens, float *time, tr_tick_vec2_t *chaser_vel)
{
    /* Utils.GetChaseResults. Utils.cs 235-277. */
    tr_tick_vec2_t value;
    float num;
    float num2;
    float a;
    float b;
    float c;
    float r3;
    float r4;
    tr_tick_vec2_t intercept;

    *happens = 0;
    *time = 0.0f;
    chaser_vel->x = 0.0f;
    chaser_vel->y = 0.0f;

    if (chaser_pos.x == runner_pos.x && chaser_pos.y == runner_pos.y) {
        *happens = 1;
        *time = 0.0f;
        chaser_vel->x = 0.0f;
        chaser_vel->y = 0.0f;
        return 1;
    }
    if (chaser_speed <= 0.0f)
        return 1;

    value.x = chaser_pos.x - runner_pos.x;
    value.y = chaser_pos.y - runner_pos.y;
    num = (float)sqrt((double)(value.x * value.x + value.y * value.y));
    num2 = (float)sqrt((double)(runner_vel.x * runner_vel.x
                                + runner_vel.y * runner_vel.y));
    if (num2 == 0.0f) {
        *time = num / chaser_speed;
        intercept = runner_pos;
    } else {
        a = chaser_speed * chaser_speed - num2 * num2;
        b = 2.0f * (value.x * runner_vel.x + value.y * runner_vel.y);
        c = (0.0f - num) * num;
        if (!solve_quadratic(a, b, c, &r3, &r4))
            return 1;
        if (r3 < 0.0f && r4 < 0.0f)
            return 1;
        if (r3 > 0.0f && r4 > 0.0f)
            *time = (r3 < r4) ? r3 : r4;
        else
            *time = (r3 > r4) ? r3 : r4;
        intercept.x = runner_pos.x + runner_vel.x * *time;
        intercept.y = runner_pos.y + runner_vel.y * *time;
    }
    /* FNA Vector2 / float: factor = 1 / divider, then multiply. Vector2.cs 1171. */
    {
        float factor = 1.0f / *time;
        chaser_vel->x = (intercept.x - chaser_pos.x) * factor;
        chaser_vel->y = (intercept.y - chaser_pos.y) * factor;
    }
    *happens = 1;
    return 1;
}

static int fire_leaf_shot(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                          const tr_tick_npc_t *npc)
{
    tr_tick_vec2_t vector28;
    tr_tick_vec2_t center;
    tr_tick_vec2_t npc_center;
    tr_tick_vec2_t chase_vel;
    float x2;
    float y2;
    float num339;
    float num340;
    float num341;
    float num342;
    int32_t num344;
    int happens;
    float intercept_time;
    int32_t slot;
    int32_t owner;
    int rc;
    tr_tick_projectile_t *child;

    /* Projectile.cs 20794-20813. x2/y2 stay the leaf top-left; the 1.4
     * GetChaseResults path supplies the aimed velocity when it hits. */
    num339 = 12.0f;
    x2 = proj->position.x;
    y2 = proj->position.y;
    vector28.x = proj->position.x + (float)proj->width * 0.5f;
    vector28.y = proj->position.y + (float)proj->height * 0.5f;
    num340 = x2 - vector28.x;
    num341 = y2 - vector28.y;
    num342 = (float)sqrt((double)(num340 * num340 + num341 * num341));
    num342 = num339 / num342;
    num340 *= num342;
    num341 *= num342;
    num344 = 180;
    center = entity_center(proj->position, proj->width, proj->height);
    npc_center = entity_center(npc->position, npc->width, npc->height);
    if (!get_chase_results(center, num339 * (float)num344, npc_center,
                           npc->velocity, &happens, &intercept_time, &chase_vel))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GetChaseResults Projectile.cs 20805");
    if (happens && intercept_time <= 180.0f) {
        float factor = 1.0f / (float)num344;
        num340 = chase_vel.x * factor;
        num341 = chase_vel.y * factor;
    }

    owner = proj->owner;
    /* NewProjectile. Projectile.cs 20812. GetProjectileSource_FromThis is
     * EntitySource_Parent. ApplyStatsFromSource stacks parent crit /
     * armorPenetration. Static Player.crystalLeafDamage / crystalLeafKB. */
    rc = tr_projectile_new(sim, center.x - 4.0f, center.y, num340, num341, 227,
                           sim->world.player_crystal_leaf_damage,
                           (float)sim->world.player_crystal_leaf_kb, owner,
                           0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 42 NewProjectile slot %d Projectile.cs 20812",
                                (int)slot);
    child = &sim->projectiles[slot];
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    sim->players[owner].crystal_leaf_cooldown = 40;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_042(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    float num333;
    float x2;
    float y2;
    float num334;
    const tr_tick_npc_t *target;
    int32_t i;
    int32_t n;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 42 has no sim");
    if (!tr_projectile_style42_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 42 type=%d Projectile.cs 20753",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 42 owner=%d Projectile.cs 20755",
                                (int)owner);
    pl = &sim->players[owner];

    /* Projectile.cs 20755-20758. */
    if (!pl->crystal_leaf) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 20760-20768. */
    proj->position.x = entity_center(pl->position, pl->width, pl->height).x
        - (float)(proj->width / 2);
    proj->position.y = entity_center(pl->position, pl->width, pl->height).y
        - (float)(proj->height / 2) + pl->gfx_off_y - 60.0f;
    if (pl->grav_dir == -1.0f) {
        proj->position.y += 120.0f;
        proj->rotation = 3.14f;
    } else {
        proj->rotation = 0.0f;
    }

    /* Projectile.cs 20770-20771. conv.i4 then conv.r4. */
    proj->position.x = (float)tr_f32_to_i32(proj->position.x);
    proj->position.y = (float)tr_f32_to_i32(proj->position.y);

    /* Projectile.cs 20772-20774. mouseTextColor is a byte. */
    num333 = (float)(int32_t)sim->world.mouse_text_color / 200.0f - 0.35f;
    num333 *= 0.2f;
    proj->scale = num333 + 0.95f;

    /* Projectile.cs 20775-20776. */
    if (owner != sim->world.my_player || pl->crystal_leaf_cooldown != 0)
        return TR_TICK_OK;

    /* Projectile.cs 20778-20792. */
    x2 = proj->position.x;
    y2 = proj->position.y;
    (void)x2;
    (void)y2;
    num334 = 700.0f;
    target = NULL;
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *npc = &sim->npcs[i];
        float num336;
        float num337;
        float num338;

        if (!npc_can_be_chased(npc))
            continue;
        num336 = npc->position.x + (float)(npc->width / 2);
        num337 = npc->position.y + (float)(npc->height / 2);
        num338 = fabsf(proj->position.x + (float)(proj->width / 2) - num336)
            + fabsf(proj->position.y + (float)(proj->height / 2) - num337);
        if (num338 < num334 && style42_can_hit_npc(sim, proj, npc)) {
            num334 = num338;
            target = npc;
        }
    }

    if (target != NULL)
        return fire_leaf_shot(sim, proj, target);
    return TR_TICK_OK;
}
