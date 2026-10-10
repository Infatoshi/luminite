/* Exact port of Projectile.VanillaAI aiStyle 36 (ProjAIStyleID.SmallFlying).
 * Oracle: Projectile.cs 20320-20467 inline body. Census ai_styles.json
 * projectile style=36. Kill visuals at Projectile.cs 53881-53888 (type 316)
 * and 54087-54092 (types 181, 189, 566). Type 307 has no Kill dust arm.
 *
 * Supported types: 181 Bee, 189 Wasp, 307 Tiny Eater, 316 Bat, 566 Giant Bee.
 * Other types fail closed. Dust.NewDust is real; PlaySound
 * is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style36_types[] = { 181, 189, 307, 316, 566 };

int tr_projectile_style36_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style36_types) / sizeof(k_style36_types[0]); i++) {
        if (k_style36_types[i] == type)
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

static int style36_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                               const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;

    /* Collision.CanHit(position, width, height, npc.position, ...).
     * Projectile.cs 20392. */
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

static int style36_dust307(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num299;
    int rc;
    float cx;
    float cy;

    /* Projectile.cs 20344-20353. */
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    for (num299 = 0; num299 < 3; num299++) {
        float num300 = proj->velocity.x / 3.0f * (float)num299;
        float num301 = proj->velocity.y / 3.0f * (float)num299;
        int32_t ds;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 184, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx - num300, cy - num301);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style36_kill_dust_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                  int times, int32_t dust_type, int32_t alpha,
                                  int with_speed, float scale, int add_vel)
{
    /* Shared Dust.NewDust port (screen cull included); then noGravity,
     * scale, and (316) velocity += old velocity * 0.5. */
    int i;
    int rc;
    int32_t d;

    for (i = 0; i < times; i++) {
        d = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, dust_type,
                             with_speed ? proj->velocity.x : 0.0f,
                             with_speed ? proj->velocity.y : 0.0f, alpha, 0, 0, 0, 0,
                             1.0f, &d);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_npc_dust_set_bool(sim, d, "noGravity", 1) != 0
            || tr_npc_dust_set_f32(sim, d, "scale", scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust aiStyle 36 Kill");
        if (add_vel && tr_npc_dust_add_velocity(sim, d, proj->velocity.x * 0.5f,
                                                proj->velocity.y * 0.5f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust.velocity Projectile.cs 53886");
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_036_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 36 Kill has no sim");
    if (!tr_projectile_style36_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 36 type=%d Projectile.cs 53881",
                                (int)proj->type);
    }

    if (proj->type == 316) {
        /* Projectile.cs 53881-53888. PlaySound none. Five NewDust(195);
         * scale=0.85, noGravity, velocity += old velocity * 0.5. */
        return style36_kill_dust_loop(sim, proj, 5, 195, 0, 0, 0.85f, 1);
    }
    if (proj->type == 181 || proj->type == 189 || proj->type == 566) {
        /* Projectile.cs 54087-54092. Six NewDust(150); noGravity, scale=1. */
        return style36_kill_dust_loop(sim, proj, 6, 150, 50, 1, 1.0f, 0);
    }
    /* Type 307: no Kill visual arm. */
    return TR_TICK_OK;
}

int tr_projectile_ai_style_036(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num303;
    float num304;
    float num305;
    int flag15;
    int32_t num306;
    int32_t n;
    float num310;
    float num311;
    float num312;
    float num313;
    float num314;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 36 has no sim");
    if (!tr_projectile_style36_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 36 type=%d Projectile.cs 20321",
                                (int)proj->type);
    }

    /* Projectile.cs 20322-20323. Kill does not return; AI continues. */
    if (proj->type != 307 && proj->wet && !proj->honey_wet && !proj->shimmer_wet) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 20325-20331. */
    if (proj->alpha > 0)
        proj->alpha -= 50;
    else
        proj->extra_updates = 0;
    if (proj->alpha < 0)
        proj->alpha = 0;

    if (proj->type == 307) {
        /* Projectile.cs 20333-20353. */
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            - 1.57f;
        proj->frame_counter++;
        if (proj->frame_counter >= 6) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame >= 2)
            proj->frame = 0;
        rc = style36_dust307(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        /* Projectile.cs 20355-20377. */
        if (proj->type == 316) {
            if (proj->velocity.x > 0.0f)
                proj->sprite_direction = -1;
            else if (proj->velocity.x < 0.0f)
                proj->sprite_direction = 1;
        } else if (proj->velocity.x > 0.0f) {
            proj->sprite_direction = 1;
        } else if (proj->velocity.x < 0.0f) {
            proj->sprite_direction = -1;
        }
        proj->rotation = proj->velocity.x * 0.1f;
        proj->frame_counter++;
        if (proj->frame_counter >= 3) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame >= 3)
            proj->frame = 0;
    }

    /* Projectile.cs 20380-20400. */
    num303 = proj->position.x;
    num304 = proj->position.y;
    num305 = 100000.0f;
    flag15 = 0;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 30.0f) {
        proj->ai[0] = 30.0f;
        n = sim->npc_count;
        if (n > 200)
            n = 200;
        for (num306 = 0; num306 < n; num306++) {
            tr_tick_npc_t *npc = &sim->npcs[num306];
            float num307;
            float num308;
            float num309;
            if (!npc_can_be_chased(npc))
                continue;
            if (npc->wet && npc->type != 370 && proj->type != 307)
                continue;
            num307 = npc->position.x + (float)(npc->width / 2);
            num308 = npc->position.y + (float)(npc->height / 2);
            num309 = fabsf(proj->position.x + (float)(proj->width / 2) - num307)
                + fabsf(proj->position.y + (float)(proj->height / 2) - num308);
            if (num309 < 800.0f && num309 < num305
                && style36_can_hit_npc(sim, proj, npc)) {
                num305 = num309;
                num303 = num307;
                num304 = num308;
                flag15 = 1;
            }
        }
    }

    /* Projectile.cs 20402-20408. */
    if (!flag15) {
        num303 = proj->position.x + (float)(proj->width / 2)
            + proj->velocity.x * 100.0f;
        num304 = proj->position.y + (float)(proj->height / 2)
            + proj->velocity.y * 100.0f;
    } else if (proj->type == 307) {
        proj->friendly = 1;
    }

    /* Projectile.cs 20410-20436. */
    num310 = 6.0f;
    num311 = 0.1f;
    if (proj->type == 189) {
        num310 = 9.0f;
        num311 = 0.2f;
    }
    if (proj->type == 307) {
        num310 = 13.0f;
        num311 = 0.35f;
    }
    if (proj->type == 316) {
        if (flag15) {
            num310 = 13.0f;
            num311 = 0.325f;
        } else {
            num310 = 10.0f;
            num311 = 0.25f;
        }
    }
    if (proj->type == 566) {
        num310 = 6.8f;
        num311 = 0.14f;
    }

    /* Projectile.cs 20438-20466. */
    num312 = num303 - (proj->position.x + (float)proj->width * 0.5f);
    num313 = num304 - (proj->position.y + (float)proj->height * 0.5f);
    num314 = (float)sqrt((double)(num312 * num312 + num313 * num313));
    num314 = num310 / num314;
    num312 *= num314;
    num313 *= num314;
    if (proj->velocity.x < num312) {
        proj->velocity.x += num311;
        if (proj->velocity.x < 0.0f && num312 > 0.0f)
            proj->velocity.x += num311 * 2.0f;
    } else if (proj->velocity.x > num312) {
        proj->velocity.x -= num311;
        if (proj->velocity.x > 0.0f && num312 < 0.0f)
            proj->velocity.x -= num311 * 2.0f;
    }
    if (proj->velocity.y < num313) {
        proj->velocity.y += num311;
        if (proj->velocity.y < 0.0f && num313 > 0.0f)
            proj->velocity.y += num311 * 2.0f;
    } else if (proj->velocity.y > num313) {
        proj->velocity.y -= num311;
        if (proj->velocity.y > 0.0f && num313 < 0.0f)
            proj->velocity.y -= num311 * 2.0f;
    }
    return TR_TICK_OK;
}
