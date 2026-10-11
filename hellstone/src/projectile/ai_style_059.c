/* Exact port of Projectile.VanillaAI aiStyle 59 (Spectre Wrath bolt).
 * Oracle: Projectile.cs 22036-22092 inline body. Census ai_styles.json
 * projectile style=59, type 356. Kill has no type-356 visual arm.
 *
 * Supported type: 356 Spectre Wrath. Other types fail closed.
 * Dust.NewDust screen-culls before RNG (Dust.cs 161-165); caller writes
 * still land on Main.dust[6000]. Sound and light are skipped under
 * Main.dedServ. Rotation is not set in this body.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style59_types[] = { 356 };

int tr_projectile_style59_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style59_types) / sizeof(k_style59_types[0]); i++) {
        if (k_style59_types[i] == type)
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

static int style59_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 22082-22091: five NewDust(175, alpha 100, scale 1.3),
     * noGravity, velocity *= 0, position -= (vx * 0.2 * k, -(vy * 0.2) * k).
     * Real Dust.NewDust; off-screen the 6000 dummy takes the writes. */
    int num508;

    for (num508 = 0; num508 < 5; num508++) {
        float num509 = proj->velocity.x * 0.2f * (float)num508;
        float num510 = (0.0f - proj->velocity.y * 0.2f) * (float)num508;
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 175, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.3f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_position(sim, ds, -num509, -num510);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style59_home(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t num498)
{
    const tr_tick_npc_t *npc;
    float num502;
    float vector40_x;
    float vector40_y;
    float num503;
    float num504;
    float num505;
    float num506;
    int32_t num507;

    /* Projectile.cs 22066-22078. */
    if (num498 < 0 || num498 >= sim->npc_count || num498 >= TR_TICK_SIM_NPC_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 59 npc index=%d Projectile.cs 22068",
                                (int)num498);
    }
    npc = &sim->npcs[num498];
    num502 = 4.0f;
    vector40_x = proj->position.x + (float)proj->width * 0.5f;
    vector40_y = proj->position.y + (float)proj->height * 0.5f;
    num503 = npc->position.x + (float)(npc->width / 2) - vector40_x;
    num504 = npc->position.y + (float)(npc->height / 2) - vector40_y;
    num505 = (float)sqrt((double)(num503 * num503 + num504 * num504));
    num506 = num505;
    (void)num506;
    num505 = num502 / num505;
    num503 *= num505;
    num504 *= num505;
    num507 = 30;
    proj->velocity.x = (proj->velocity.x * (float)(num507 - 1) + num503)
        / (float)num507;
    proj->velocity.y = (proj->velocity.y * (float)(num507 - 1) + num504)
        / (float)num507;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_059(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num498;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 59 has no sim");
    if (!tr_projectile_style59_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 59 type=%d Projectile.cs 22036",
                                (int)proj->type);
    }

    /* Projectile.cs 22038-22080. */
    proj->ai[1] += 1.0f;
    if (proj->ai[1] >= 60.0f) {
        int chased;

        proj->friendly = 1;
        num498 = tr_f32_to_i32(proj->ai[0]);
        chased = 0;
        if (num498 != -1) {
            if (num498 < 0 || num498 >= sim->npc_count
                || num498 >= TR_TICK_SIM_NPC_CAP) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented aiStyle 59 chase index=%d Projectile.cs 22042",
                                        (int)num498);
            }
            chased = npc_can_be_chased(&sim->npcs[num498]);
        }
        if (sim->world.my_player == proj->owner && (num498 == -1 || !chased)) {
            int32_t array[200];
            int32_t num499;
            int32_t num500;

            num498 = -1;
            num499 = 0;
            for (num500 = 0; num500 < 200; num500++) {
                const tr_tick_npc_t *npc;
                float num501;

                if (num500 >= sim->npc_count)
                    break;
                npc = &sim->npcs[num500];
                if (!npc_can_be_chased(npc))
                    continue;
                /* Projectile.cs 22048. Operator order is not Center-to-Center. */
                num501 = fabsf(npc->position.x + (float)(npc->width / 2)
                               - proj->position.x + (float)(proj->width / 2))
                    + fabsf(npc->position.y + (float)(npc->height / 2)
                            - proj->position.y + (float)(proj->height / 2));
                if (num501 < 800.0f) {
                    array[num499] = num500;
                    num499++;
                }
            }
            if (num499 == 0) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                return TR_TICK_OK;
            }
            num498 = array[tr_rng_next_max(&sim->main_rand, num499, 22061u)];
            proj->ai[0] = (float)num498;
            proj->net_update = 1;
        }

        if (num498 != -1) {
            rc = style59_home(sim, proj, num498);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    return style59_dust(sim, proj);
}
