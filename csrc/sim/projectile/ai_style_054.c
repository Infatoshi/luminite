/* Exact port of Projectile.VanillaAI aiStyle 54 (raven minion).
 * Oracle: Projectile.cs 21726-21897 inline body. OnTileCollide 14401-14407.
 * Census ai_styles.json projectile style=54 type 317 (Raven).
 *
 * Supported type: 317. Other types fail closed. No Main.rand in this body.
 * Dust, gore, and SoundEngine are absent here; Kill has no type-317 visual
 * arm because Main.projPet[317] is true (Projectile.cs 54307).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/projectile/projectile.h"

#include <math.h>
#include <string.h>

int tr_projectile_style54_supported_type(int32_t type)
{
    return type == 317;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (npc->active && npc->chaseable && npc->life_max > 5
        && !npc->dont_take_damage && !npc->friendly)
        return !npc->immortal ? 1 : 0;
    return 0;
}

static void fill_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int can_hit(tr_tick_sim_t *sim,
                   tr_tick_vec2_t a, int32_t aw, int32_t ah,
                   tr_tick_vec2_t b, int32_t bw, int32_t bh)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    return tr_collision_can_hit(&cq, a.x, a.y, aw, ah, b.x, b.y, bw, bh);
}

static int solid_collision(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                           int32_t w, int32_t h)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t p;
    fill_ctx(sim, &ctx);
    p.x = pos.x;
    p.y = pos.y;
    return tr_collision_solid_collision(&ctx, p, w, h);
}

static int consider_target(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                           const tr_tick_npc_t *npc, float *num467,
                           float *num465, float *num466, int *flag23)
{
    float num_x;
    float num_y;
    float num_d;

    /* Projectile.cs 21764-21772 and 21778-21786. */
    num_x = npc->position.x + (float)(npc->width / 2);
    num_y = npc->position.y + (float)(npc->height / 2);
    num_d = fabsf(proj->position.x + (float)(proj->width / 2) - num_x)
        + fabsf(proj->position.y + (float)(proj->height / 2) - num_y);
    if (num_d < *num467
        && can_hit(sim, proj->position, proj->width, proj->height,
                   npc->position, npc->width, npc->height)) {
        *num467 = num_d;
        *num465 = num_x;
        *num466 = num_y;
        *flag23 = 1;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_054_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    /* Projectile.cs 14401-14407. */
    (void)sim;
    if (proj->velocity.x != last.x)
        proj->velocity.x = last.x * -0.6f;
    if (proj->velocity.y != last.y)
        proj->velocity.y = last.y * -0.6f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_054(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *me;
    tr_tick_player_t *owner;
    int32_t my;
    int32_t nproj;
    int32_t n;
    int32_t num468;
    int32_t num472;
    int flag23;
    float num465;
    float num466;
    float num467;
    tr_tick_vec2_t pcenter;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 54 has no sim");
    if (!tr_projectile_style54_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 54 type=%d Projectile.cs 21726",
                                (int)proj->type);
    }
    my = sim->world.my_player;
    if (my < 0 || my >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 54 myPlayer=%d Projectile.cs 21728",
                                (int)my);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 54 owner=%d Projectile.cs 21757",
                                (int)proj->owner);
    }
    me = &sim->players[my];
    owner = &sim->players[proj->owner];

    /* Projectile.cs 21727-21733. */
    if (proj->type == 317) {
        if (me->dead)
            me->raven = 0;
        if (me->raven)
            proj->time_left = 2;
    }

    /* Projectile.cs 21735-21747. */
    nproj = sim->projectile_count;
    if (nproj > 1000)
        nproj = 1000;
    if (nproj > TR_TICK_SIM_PROJECTILE_CAP)
        nproj = TR_TICK_SIM_PROJECTILE_CAP;
    for (n = 0; n < 1000 && n < nproj; n++) {
        tr_tick_projectile_t *other = &sim->projectiles[n];
        if (n != proj->who_am_i && other->active && other->owner == proj->owner
            && other->type == proj->type
            && fabsf(proj->position.x - other->position.x)
                   + fabsf(proj->position.y - other->position.y)
                   < (float)proj->width) {
            if (proj->position.x < other->position.x)
                proj->velocity.x -= 0.05f;
            else
                proj->velocity.x += 0.05f;
            if (proj->position.y < other->position.y)
                proj->velocity.y -= 0.05f;
            else
                proj->velocity.y += 0.05f;
        }
    }

    num465 = proj->position.x;
    num466 = proj->position.y;
    num467 = 900.0f;
    flag23 = 0;
    num468 = 500;
    if (proj->ai[1] != 0.0f || proj->friendly)
        num468 = 1400;

    pcenter = entity_center(owner->position, owner->width, owner->height);
    {
        tr_tick_vec2_t c = entity_center(proj->position, proj->width, proj->height);
        if (fabsf(c.x - pcenter.x) + fabsf(c.y - pcenter.y) > (float)num468)
            proj->ai[0] = 1.0f;
    }

    if (proj->ai[0] == 0.0f) {
        int32_t tid;
        proj->tile_collide = 1;
        /* OwnerMinionAttackTargetNPC. Projectile.cs 480-486, 21762-21773. */
        tid = owner->minion_attack_target_npc;
        if (tid >= 0) {
            if (tid >= TR_TICK_CS_MAX_NPCS || tid >= sim->npc_count) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented aiStyle 54 MinionAttackTargetNPC=%d Projectile.cs 482",
                                        (int)tid);
            }
            if (npc_can_be_chased(&sim->npcs[tid])) {
                int rc = consider_target(sim, proj, &sim->npcs[tid],
                                         &num467, &num465, &num466, &flag23);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (!flag23) {
            int32_t nnpc = sim->npc_count;
            if (nnpc > 200)
                nnpc = 200;
            if (nnpc > TR_TICK_SIM_NPC_CAP)
                nnpc = TR_TICK_SIM_NPC_CAP;
            for (num472 = 0; num472 < 200 && num472 < nnpc; num472++) {
                if (npc_can_be_chased(&sim->npcs[num472])) {
                    int rc = consider_target(sim, proj, &sim->npcs[num472],
                                             &num467, &num465, &num466,
                                             &flag23);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    } else {
        proj->tile_collide = 0;
    }

    if (!flag23) {
        float num476;
        float num477;
        float num478;
        float num479;
        float vector38_x;
        float vector38_y;

        /* Projectile.cs 21795-21850. */
        proj->friendly = 1;
        num476 = 8.0f;
        if (proj->ai[0] == 1.0f)
            num476 = 12.0f;
        vector38_x = proj->position.x + (float)proj->width * 0.5f;
        vector38_y = proj->position.y + (float)proj->height * 0.5f;
        num477 = pcenter.x - vector38_x;
        num478 = pcenter.y - vector38_y - 60.0f;
        num479 = (float)sqrt((double)(num477 * num477 + num478 * num478));
        if (num479 < 100.0f && proj->ai[0] == 1.0f
            && !solid_collision(sim, proj->position, proj->width, proj->height))
            proj->ai[0] = 0.0f;
        if (num479 > 2000.0f) {
            proj->position.x = pcenter.x - (float)(proj->width / 2);
            proj->position.y = pcenter.y - (float)(proj->width / 2);
        }
        if (proj->type == 317 && num479 > 100.0f) {
            num476 = 12.0f;
            if (proj->ai[0] == 1.0f)
                num476 = 15.0f;
        }
        if (num479 > 70.0f) {
            num479 = num476 / num479;
            num477 *= num479;
            num478 *= num479;
            proj->velocity.x = (proj->velocity.x * 20.0f + num477) / 21.0f;
            proj->velocity.y = (proj->velocity.y * 20.0f + num478) / 21.0f;
        } else {
            if (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f) {
                proj->velocity.x = -0.15f;
                proj->velocity.y = -0.05f;
            }
            proj->velocity.x *= 1.01f;
            proj->velocity.y *= 1.01f;
        }
        proj->friendly = 0;
        proj->rotation = proj->velocity.x * 0.05f;
        proj->frame_counter++;
        if (proj->frame_counter >= 4) {
            proj->frame_counter = 0;
            proj->frame++;
        }
        if (proj->frame > 3)
            proj->frame = 0;
        if ((double)fabsf(proj->velocity.x) > 0.2)
            proj->sprite_direction = -proj->direction;
        return TR_TICK_OK;
    }

    /* Projectile.cs 21853-21896. */
    if (proj->ai[1] == -1.0f)
        proj->ai[1] = 17.0f;
    if (proj->ai[1] > 0.0f)
        proj->ai[1] -= 1.0f;
    if (proj->ai[1] == 0.0f) {
        float num481;
        float num482;
        float num483;
        float num484;
        float vector39_x;
        float vector39_y;

        proj->friendly = 1;
        num481 = 16.0f;
        vector39_x = proj->position.x + (float)proj->width * 0.5f;
        vector39_y = proj->position.y + (float)proj->height * 0.5f;
        num482 = num465 - vector39_x;
        num483 = num466 - vector39_y;
        num484 = (float)sqrt((double)(num482 * num482 + num483 * num483));
        if (num484 < 100.0f)
            num481 = 10.0f;
        num484 = num481 / num484;
        num482 *= num484;
        num483 *= num484;
        proj->velocity.x = (proj->velocity.x * 14.0f + num482) / 15.0f;
        proj->velocity.y = (proj->velocity.y * 14.0f + num483) / 15.0f;
    } else {
        proj->friendly = 0;
        if (fabsf(proj->velocity.x) + fabsf(proj->velocity.y) < 10.0f) {
            proj->velocity.x *= 1.05f;
            proj->velocity.y *= 1.05f;
        }
    }
    proj->rotation = proj->velocity.x * 0.05f;
    proj->frame_counter++;
    if (proj->frame_counter >= 4) {
        proj->frame_counter = 0;
        proj->frame++;
    }
    if (proj->frame < 4)
        proj->frame = 4;
    if (proj->frame > 7)
        proj->frame = 4;
    if ((double)fabsf(proj->velocity.x) > 0.2)
        proj->sprite_direction = -proj->direction;
    return TR_TICK_OK;
}
