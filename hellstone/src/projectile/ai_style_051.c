/* Exact port of Projectile.VanillaAI aiStyle 51 (lost souls).
 * Oracle: Projectile.cs 21372-21459 inline body. Census ai_styles.json
 * projectile style=51.
 *
 * Supported types: 293 Lost Soul (hostile, homes on the nearest player)
 * and 297 Lost Soul (friendly, homes on the nearest chaseable NPC).
 * Other types fail closed. Dust.NewDust screen-culls before RNG;
 * PlaySound is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style51_types[] = { 293, 297 };

int tr_projectile_style51_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style51_types) / sizeof(k_style51_types[0]); i++) {
        if (k_style51_types[i] == type)
            return 1;
    }
    return 0;
}

static int style51_dust_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             int times, uint32_t site)
{
    /* Projectile.cs 21377-21396: dust 175, alpha 100 (scale 2 for 297's
     * five, 1.3 for the nine), noGravity, velocity *= 0. Real Dust.NewDust. */
    float scale = site == 21378u ? 2.0f : 1.3f;
    int i, rc;

    for (i = 0; i < times; i++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             175, 0.0f, 0.0f, 100, 0, 0, 0, 0, scale, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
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

static int style51_can_hit_centers(tr_tick_sim_t *sim,
                                   const tr_tick_projectile_t *proj,
                                   const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;
    float ax;
    float ay;
    float bx;
    float by;

    /* Collision.CanHit(base.Center, 1, 1, npc.Center, 1, 1).
     * Projectile.cs 21406. Entity.Center uses width/2 integer. */
    ax = proj->position.x + (float)(proj->width / 2);
    ay = proj->position.y + (float)(proj->height / 2);
    bx = npc->position.x + (float)(npc->width / 2);
    by = npc->position.y + (float)(npc->height / 2);
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq, ax, ay, 1, 1, bx, by, 1, 1);
}

int tr_projectile_ai_style_051(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num398;
    float num399;
    float num400;
    int flag21;
    int32_t num401;
    int rc;
    int32_t n;
    int32_t i;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 51 has no sim");
    if (!tr_projectile_style51_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 51 type=%d Projectile.cs 21373",
                                (int)proj->type);
    }

    /* Projectile.cs 21374-21397. Dust and the first-tick sound. */
    if (proj->type == 297) {
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 4.0f) {
            rc = style51_dust_loop(sim, proj, 5, 21378u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        if (proj->local_ai[0] == 0.0f) {
            /* SoundEngine.PlaySound skipped under Main.dedServ. */
            proj->local_ai[0] += 1.0f;
        }
        rc = style51_dust_loop(sim, proj, 9, 21392u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 21399-21436. Nearest NPC (297) or player (293). */
    num398 = proj->position.x + (float)(proj->width / 2);
    num399 = proj->position.y + (float)(proj->height / 2);
    num400 = 400.0f;
    flag21 = 0;
    num401 = 0;
    if (proj->type == 297) {
        n = sim->npc_count;
        if (n > 200)
            n = 200;
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *npc = &sim->npcs[i];
            float ncx;
            float ncy;
            float dx;
            float dy;
            float dist;
            float num405;

            if (!npc_can_be_chased(npc))
                continue;
            ncx = npc->position.x + (float)(npc->width / 2);
            ncy = npc->position.y + (float)(npc->height / 2);
            dx = num398 - ncx;
            dy = num399 - ncy;
            dist = (float)sqrt((double)(dx * dx + dy * dy));
            if (!(dist < num400))
                continue;
            if (!style51_can_hit_centers(sim, proj, npc))
                continue;
            num405 = fabsf(proj->position.x + (float)(proj->width / 2) - ncx)
                + fabsf(proj->position.y + (float)(proj->height / 2) - ncy);
            if (num405 < num400) {
                num400 = num405;
                num398 = ncx;
                num399 = ncy;
                flag21 = 1;
                num401 = i;
            }
        }
    } else {
        num400 = 200.0f;
        n = sim->player_count;
        if (n > 255)
            n = 255;
        for (i = 0; i < n; i++) {
            tr_tick_player_t *pl = &sim->players[i];
            float pcx;
            float pcy;
            float num409;

            if (!pl->active || pl->dead)
                continue;
            pcx = pl->position.x + (float)(pl->width / 2);
            pcy = pl->position.y + (float)(pl->height / 2);
            num409 = fabsf(proj->position.x + (float)(proj->width / 2) - pcx)
                + fabsf(proj->position.y + (float)(proj->height / 2) - pcy);
            if (num409 < num400) {
                num400 = num409;
                num398 = pcx;
                num399 = pcy;
                flag21 = 1;
                num401 = i;
            }
        }
    }
    (void)num401;

    /* Projectile.cs 21438-21458. Steer toward the chosen target. */
    if (flag21) {
        float num410;
        float vx;
        float vy;
        float num411;
        float num412;
        float num413;

        num410 = 3.0f;
        if (proj->type == 297)
            num410 = 6.0f;
        vx = proj->position.x + (float)proj->width * 0.5f;
        vy = proj->position.y + (float)proj->height * 0.5f;
        num411 = num398 - vx;
        num412 = num399 - vy;
        num413 = (float)sqrt((double)(num411 * num411 + num412 * num412));
        num413 = num410 / num413;
        num411 *= num413;
        num412 *= num413;
        if (proj->type == 297) {
            proj->velocity.x = (proj->velocity.x * 20.0f + num411) / 21.0f;
            proj->velocity.y = (proj->velocity.y * 20.0f + num412) / 21.0f;
        } else {
            proj->velocity.x = (proj->velocity.x * 100.0f + num411) / 101.0f;
            proj->velocity.y = (proj->velocity.y * 100.0f + num412) / 101.0f;
        }
    }
    return TR_TICK_OK;
}
