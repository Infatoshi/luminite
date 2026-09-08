/* Exact port of Projectile.VanillaAI aiStyle 176 (ProjAIStyleID.Reaping).
 * Oracle: Projectile.cs 28762-28763 dispatch and AI_176_EdgyLightning at
 * 32068-32101. FindTargetWithinRange at 32104-32119. Census type 916.
 *
 * Supported type: 916 Reaping scythe slash. Other types fail closed.
 * Main.rand.Next(Main.projFrames[type]) at Projectile.cs 32096. Dust,
 * light, and sound are absent from this body; presentation stays skipped
 * under Main.dedServ. Kill has no type-916 visual arm.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style176_types[] = { 916 };

int tr_projectile_style176_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style176_types) / sizeof(k_style176_types[0]); i++) {
        if (k_style176_types[i] == type)
            return 1;
    }
    return 0;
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

static void entity_center(const float pos_x, const float pos_y,
                          int32_t width, int32_t height,
                          float *out_x, float *out_y)
{
    /* Entity.Center. Entity.cs 75-77. Integer half-size. */
    *out_x = pos_x + (float)(width / 2);
    *out_y = pos_y + (float)(height / 2);
}

static float entity_distance_center(float pos_x, float pos_y,
                                    int32_t width, int32_t height,
                                    float other_x, float other_y)
{
    /* Entity.Distance. Entity.cs 179. Vector2.Distance(Center, Other). */
    float cx;
    float cy;
    float dx;
    float dy;

    entity_center(pos_x, pos_y, width, height, &cx, &cy);
    dx = cx - other_x;
    dy = cy - other_y;
    return (float)sqrt((double)((dx * dx) + (dy * dy)));
}

static void direction_to(float pos_x, float pos_y, int32_t width, int32_t height,
                         float dest_x, float dest_y, float *out_x, float *out_y)
{
    /* Entity.DirectionTo. Entity.cs 181. Vector2.Normalize(dest - Center). */
    float cx;
    float cy;
    float dx;
    float dy;
    float len2;
    float inv;

    entity_center(pos_x, pos_y, width, height, &cx, &cy);
    dx = dest_x - cx;
    dy = dest_y - cy;
    len2 = (dx * dx) + (dy * dy);
    inv = 1.0f / (float)sqrt((double)len2);
    *out_x = dx * inv;
    *out_y = dy * inv;
}

static int vec_has_nans(float x, float y)
{
    /* Vector2.HasNaNs. float.IsNaN on each component. */
    return x != x || y != y;
}

static int find_target_within_range(tr_tick_sim_t *sim,
                                    const tr_tick_projectile_t *proj,
                                    float max_range, int32_t *out_who)
{
    /* Projectile.FindTargetWithinRange. Projectile.cs 32104-32119.
     * checkCanHit is false for AI_176. */
    int32_t i;
    int32_t n;
    int32_t best;
    float num;
    float nx;
    float ny;

    *out_who = -1;
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    num = max_range;
    best = -1;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *npc = &sim->npcs[i];
        float num2;

        if (!npc_can_be_chased(npc))
            continue;
        if (proj->local_npc_immunity[i] != 0)
            continue;
        entity_center(npc->position.x, npc->position.y, npc->width, npc->height,
                      &nx, &ny);
        num2 = entity_distance_center(proj->position.x, proj->position.y,
                                      proj->width, proj->height, nx, ny);
        if (!(num <= num2)) {
            num = num2;
            best = i;
        }
    }
    *out_who = best;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_176(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num;
    int32_t frames;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 176 has no sim");
    if (!tr_projectile_style176_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_176 type=%d Projectile.cs 32068",
                                (int)proj->type);
    }

    /* Projectile.cs 32070-32074. */
    num = tr_f32_to_i32(proj->ai[0]) - 1;
    if (num != -1) {
        if (num < 0 || num >= 200 || num >= sim->npc_count) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_176 npc index=%d Projectile.cs 32071",
                                    (int)num);
        }
        if (!npc_can_be_chased(&sim->npcs[num])
            || proj->local_npc_immunity[num] != 0) {
            proj->ai[0] = 0.0f;
            num = -1;
        }
    }

    /* Projectile.cs 32076-32083. */
    if (num == -1) {
        int32_t who;

        rc = find_target_within_range(sim, proj, 400.0f, &who);
        if (rc != TR_TICK_OK)
            return rc;
        if (who != -1) {
            num = who;
            proj->ai[0] = (float)num + 1.0f;
            proj->net_update = 1;
        }
    }

    if (num != -1) {
        const tr_tick_npc_t *npc;
        float nx;
        float ny;
        float vx;
        float vy;
        float num2;

        /* Projectile.cs 32085-32097. */
        if (num < 0 || num >= 200 || num >= sim->npc_count) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_176 home npc=%d Projectile.cs 32086",
                                    (int)num);
        }
        npc = &sim->npcs[num];
        entity_center(npc->position.x, npc->position.y, npc->width, npc->height,
                      &nx, &ny);
        direction_to(proj->position.x, proj->position.y, proj->width, proj->height,
                     nx, ny, &vx, &vy);
        num2 = 10.0f;
        if (!vec_has_nans(vx, vy)) {
            proj->velocity.x = vx * num2;
            proj->velocity.y = vy * num2;
            proj->rotation = (float)atan2((double)proj->velocity.y,
                                          (double)proj->velocity.x);
        }

        proj->frame_counter++;
        if (proj->frame_counter >= 3) {
            proj->frame_counter = 0;
            if (proj->type < 0 || proj->type >= 1022) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_176 projFrames type=%d Projectile.cs 32096",
                                        (int)proj->type);
            }
            frames = sim->world.proj_frames[proj->type];
            if (frames <= 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_176 Next(%d) Projectile.cs 32096",
                                        (int)frames);
            }
            proj->frame = tr_rng_next_max(&sim->main_rand, frames, 32096u);
        }
        return TR_TICK_OK;
    }

    /* Projectile.cs 32099-32100. */
    return tr_projectile_kill(sim, proj);
}
