/* Player.UpdateLifeRegen / UpdateManaRegen. Named type-B phases.
 * Oracle: Player.cs:16111 and Player.cs:16467. Dedicated-server netMode 0.
 *
 * The full "player" phase returns inside UpdateBiomes (Player.cs:20516) before
 * these methods run, so regen is a no-op on step-v1/player. Isolated phases
 * exercise the bodies. Unreached Dust / KillMe / toilet arms stay fail-closed.
 */

#include "terraria/player/player.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"

#include <math.h>

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int standing_still(const tr_tick_player_t *p)
{
    /* Player.IsStandingStillForSpecialEffects Player.cs:2292. */
    return fabsf(p->velocity.x) < 0.05f && fabsf(p->velocity.y) < 0.05f;
}

static int32_t cs_math_round(double x)
{
    /* System.Math.Round MidpointRounding.ToEven. */
    double floor_v;
    double diff;
    int64_t n;

    floor_v = floor(x);
    diff = x - floor_v;
    if (diff > 0.5)
        return (int32_t)(floor_v + 1.0);
    if (diff < 0.5)
        return (int32_t)floor_v;
    n = (int64_t)floor_v;
    if ((n % 2) == 0)
        return (int32_t)n;
    return (int32_t)(n + 1);
}

static int combat_text_life_regen(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t w;
    int32_t h;

    /* CombatText.NewText CombatText.cs:42. netMode 2 returns before RNG.
     * Main.combatText is schema-skipped (presentation). Dummy fonts make
     * MeasureString return zero; only the two Next draws are live. */
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    w = p->width;
    h = p->height;
    (void)tr_rng_next_range(&sim->main_rand,
                            -(int32_t)((double)w * 0.5),
                            (int32_t)((double)w * 0.5) + 1, 67u);
    (void)tr_rng_next_range(&sim->main_rand,
                            -(int32_t)((double)h * 0.5),
                            (int32_t)((double)h * 0.5) + 1, 68u);
    (void)p->grav_dir;
    return TR_TICK_OK;
}

int tr_tick_player_update_life_regen(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int flag;
    float num5;
    float num6;
    float num7;
    int rc;

    /* Player.UpdateLifeRegen Player.cs:16111. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    flag = 0;
    if (p->shiny_stone && standing_still(p) && p->item_animation == 0)
        flag = 1;

    if (p->poisoned) {
        if (p->life_regen > 0)
            p->life_regen = 0;
        p->life_regen_time = 0.0f;
        p->life_regen -= 4;
    }
    if (p->venom) {
        if (p->life_regen > 0)
            p->life_regen = 0;
        p->life_regen_time = 0.0f;
        p->life_regen -= 30;
    }
    if (p->on_fire) {
        if (p->life_regen > 0)
            p->life_regen = 0;
        p->life_regen_time = 0.0f;
        p->life_regen -= 8;
    }
    if (p->on_fire3) {
        if (p->life_regen > 0)
            p->life_regen = 0;
        p->life_regen_time = 0.0f;
        p->life_regen -= 8;
    }
    if (p->on_frost_burn) {
        if (p->life_regen > 0)
            p->life_regen = 0;
        p->life_regen_time = 0.0f;
        p->life_regen -= 16;
    }
    if (p->on_frost_burn2) {
        if (p->life_regen > 0)
            p->life_regen = 0;
        p->life_regen_time = 0.0f;
        p->life_regen -= 16;
    }
    if (p->on_fire2) {
        if (p->life_regen > 0)
            p->life_regen = 0;
        p->life_regen_time = 0.0f;
        p->life_regen -= 24;
    }
    if (p->burned) {
        if (p->life_regen > 0)
            p->life_regen = 0;
        p->life_regen_time = 0.0f;
        p->life_regen -= 60;
        p->move_speed *= 0.5f;
    }
    if (p->suffocating) {
        if (p->life_regen > 0)
            p->life_regen = 0;
        p->life_regen_time = 0.0f;
        p->life_regen -= 40;
    }
    if (p->electrified) {
        if (p->life_regen > 0)
            p->life_regen = 0;
        p->life_regen_time = 0.0f;
        p->life_regen -= 8;
        if (p->control_left || p->control_right)
            p->life_regen -= 32;
    }
    if (p->tongued && expert_mode(sim)) {
        if (p->life_regen > 0)
            p->life_regen = 0;
        p->life_regen_time = 0.0f;
        p->life_regen -= 100;
    }
    /* PlayerLoader.UpdateBadLifeRegen: no ModPlayer hooks. */

    if (p->honey && p->life_regen < 0) {
        p->life_regen += 4;
        if (p->life_regen > 0)
            p->life_regen = 0;
    }
    if (p->life_regen < 0 && p->nebula_level_life > 0)
        p->life_regen = 0;
    if (flag && p->life_regen < 0)
        p->life_regen /= 2;

    p->life_regen_time += 1.0f;
    if (p->used_aegis_crystal)
        p->life_regen_time += 0.2f;
    if (p->crimson_regen)
        p->life_regen_time += 1.0f;
    if (p->soul_drain > 0)
        p->life_regen_time += 2.0f;

    if (flag) {
        if (p->life_regen_time > 90.0f && p->life_regen_time < 1800.0f)
            p->life_regen_time = 1800.0f;
        p->life_regen_time += 4.0f;
        p->life_regen += 4;
    }
    if (p->honey) {
        p->life_regen_time += 2.0f;
        p->life_regen += 2;
    }
    if (p->starving) {
        int32_t num;
        int32_t num2;
        if (p->life_regen > 0)
            p->life_regen = 0;
        if (p->life_regen_count > 0)
            p->life_regen_count = 0;
        if (p->life_regen_time > 0.0f)
            p->life_regen_time = 0.0f;
        num = 3000;
        num2 = 120 * p->stat_life_max2 / num;
        if (num2 < 4)
            num2 = 4;
        p->life_regen = -num2;
    }
    if (p->soul_drain > 0) {
        int32_t num3;
        num3 = (5 + p->soul_drain) / 2;
        p->life_regen_time += (float)num3;
        p->life_regen += num3;
    }
    if (p->hearty_meal) {
        int32_t num4;
        num4 = 3 * 120 / 60;
        p->life_regen += num4;
    }
    /* Player.cs:16274 HasCampfire / 16277 HasHeartLantern. */
    if (p->who_am_i == sim->world.my_player) {
        tr_scene_env_t env;

        tr_scene_env_get(sim, &env);
        if (env.has_campfire)
            p->life_regen++;
        if (env.has_heart_lantern)
            p->life_regen += 2;
    }

    /* PlayerLoader.UpdateLifeRegen: no ModPlayer hooks. */

    if (p->bleed)
        p->life_regen_time = 0.0f;

    num5 = 0.0f;
    if (p->life_regen_time >= 300.0f)
        num5 += 1.0f;
    if (p->life_regen_time >= 600.0f)
        num5 += 1.0f;
    if (p->life_regen_time >= 900.0f)
        num5 += 1.0f;
    if (p->life_regen_time >= 1200.0f)
        num5 += 1.0f;
    if (p->life_regen_time >= 1500.0f)
        num5 += 1.0f;
    if (p->life_regen_time >= 1800.0f)
        num5 += 1.0f;
    if (p->life_regen_time >= 2400.0f)
        num5 += 1.0f;
    if (p->life_regen_time >= 3000.0f)
        num5 += 1.0f;
    if (flag) {
        num6 = p->life_regen_time - 3000.0f;
        num6 /= 300.0f;
        if (num6 > 0.0f) {
            if (num6 > 30.0f)
                num6 = 30.0f;
            num5 += num6;
        }
    } else if (p->life_regen_time >= 3600.0f) {
        num5 += 1.0f;
        p->life_regen_time = 3600.0f;
    }

    if (p->sitting.is_sitting || p->sleeping.is_sleeping) {
        p->life_regen_time += 3.0f;
        num5 *= 1.3f;
    }
    if (p->sitting.is_sitting && p->sitting.details.is_a_toilet) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TryToPoop Player.cs:16331");
    }

    num5 = (p->velocity.x != 0.0f && p->grappling[0] <= 0) ? (num5 * 0.5f)
                                                           : (num5 * 1.25f);
    if (p->crimson_regen)
        num5 *= 1.5f;
    if (p->shiny_stone)
        num5 *= 1.1f;
    /* Player.cs:16340 HasCampfire. */
    if (p->who_am_i == sim->world.my_player) {
        tr_scene_env_t env;

        tr_scene_env_get(sim, &env);
        if (env.has_campfire)
            num5 *= 1.1f;
    }
    if (expert_mode(sim) && !p->well_fed)
        num5 = (!p->shiny_stone) ? (num5 / 2.0f) : (num5 * 0.75f);
    if (p->rabid)
        num5 = (!p->shiny_stone) ? (num5 / 2.0f) : (num5 * 0.75f);
    /* PlayerLoader.NaturalLifeRegen: no ModPlayer hooks. */

    num7 = (float)p->stat_life_max2 / 400.0f * 0.85f + 0.15f;
    num5 *= num7;
    p->life_regen += cs_math_round((double)num5);
    p->life_regen_count += p->life_regen;
    if (p->palladium_regen)
        p->life_regen_count += 4;

    if (flag && p->life_regen > 0 && p->stat_life < p->stat_life_max2) {
        p->life_regen_count++;
        if (flag) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED shinyStone Dust.NewDust Player.cs:16360");
        }
    }

    while (p->life_regen_count >= 120) {
        p->life_regen_count -= 120;
        if (p->stat_life < p->stat_life_max2) {
            p->stat_life++;
            if (p->crimson_regen) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED crimsonRegen Dust.NewDust Player.cs:16380");
            }
        }
        if (p->stat_life > p->stat_life_max2)
            p->stat_life = p->stat_life_max2;
    }

    if (p->burned || p->suffocating || (p->tongued && expert_mode(sim))) {
        /* Player.cs 16398-16412. */
        while (p->life_regen_count <= -600) {
            p->life_regen_count += 600;
            p->stat_life -= 5;
            rc = combat_text_life_regen(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
            if (p->stat_life <= 0 && p->who_am_i == sim->world.my_player) {
                /* KillMe(PlayerDeathReason.ByOther(7 / 12 / 8), 10.0, 0). */
                if (p->suffocating)
                    sim->death_other_reason_plus1 = 8;
                else if (p->tongued)
                    sim->death_other_reason_plus1 = 13;
                else
                    sim->death_other_reason_plus1 = 9;
                rc = tr_player_kill_me(sim, p->who_am_i, 0);
                sim->death_other_reason_plus1 = 0;
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (p->starving) {
        if (p->life_regen_count <= -120) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED CombatText/KillMe starving Player.cs:16423");
        }
        return TR_TICK_OK;
    }
    while (p->life_regen_count <= -120) {
        if (p->life_regen_count <= -480) {
            p->life_regen_count += 480;
            p->stat_life -= 4;
            rc = combat_text_life_regen(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (p->life_regen_count <= -360) {
            p->life_regen_count += 360;
            p->stat_life -= 3;
            rc = combat_text_life_regen(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (p->life_regen_count <= -240) {
            p->life_regen_count += 240;
            p->stat_life -= 2;
            rc = combat_text_life_regen(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            p->life_regen_count += 120;
            p->stat_life--;
            rc = combat_text_life_regen(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->stat_life <= 0 && p->who_am_i == sim->world.my_player) {
            if (p->poisoned || p->venom)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED KillMe poison/venom Player.cs:16457");
            if (p->electrified)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED KillMe electrified Player.cs:16459");
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED KillMe lifeRegenCount Player.cs:16462");
        }
    }
    return TR_TICK_OK;
}

int tr_tick_player_update_mana_regen(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int still;
    float num2;

    /* Player.UpdateManaRegen Player.cs:16467. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    if (p->nebula_level_mana > 0) {
        int32_t num;
        num = 6;
        p->nebula_mana_counter += p->nebula_level_mana;
        if (p->nebula_mana_counter >= num) {
            p->nebula_mana_counter -= num;
            p->stat_mana++;
            if (p->stat_mana >= p->stat_mana_max2)
                p->stat_mana = p->stat_mana_max2;
        }
    } else {
        p->nebula_mana_counter = 0;
    }

    still = standing_still(p) || p->grappling[0] >= 0 || p->mana_regen_buff;
    if (p->mana_regen_delay > 0.0f) {
        p->mana_regen_delay -= 1.0f;
        p->mana_regen_delay -= p->mana_regen_delay_bonus;
        if (still)
            p->mana_regen_delay -= 1.0f;
        if (p->used_arcane_crystal)
            p->mana_regen_delay -= 0.05f;
    }
    if (p->mana_regen_buff && p->mana_regen_delay > 20.0f)
        p->mana_regen_delay = 20.0f;

    if (p->mana_regen_delay <= 0.0f) {
        p->mana_regen_delay = 0.0f;
        p->mana_regen = p->stat_mana_max2 / 3 + 1 + p->mana_regen_bonus;
        if (still)
            p->mana_regen += p->stat_mana_max2 / 3;
        if (p->used_arcane_crystal)
            p->mana_regen += p->stat_mana_max2 / 50;
        num2 = (float)p->stat_mana / (float)p->stat_mana_max2 * 0.8f + 0.2f;
        if (p->mana_regen_buff)
            num2 = 1.0f;
        p->mana_regen = (int32_t)((double)((float)p->mana_regen * num2) * 1.15);
    } else {
        p->mana_regen = 0;
    }

    p->mana_regen_count += p->mana_regen;
    while (p->mana_regen_count >= 120) {
        int flag;
        flag = 0;
        p->mana_regen_count -= 120;
        if (p->stat_mana < p->stat_mana_max2) {
            p->stat_mana++;
            flag = 1;
        }
        if (p->stat_mana < p->stat_mana_max2)
            continue;
        if (p->who_am_i == sim->world.my_player && flag) {
            /* Player.cs 16528-16535: PlaySound is presentation; the dust
             * scale Next(20, 26) is drawn before NewDust. */
            int i;
            for (i = 0; i < 5; i++) {
                int32_t ds = 6000;
                float sc = (float)tr_rng_next_range(&sim->main_rand, 20, 26, 16530u) * 0.1f;
                rc = tr_npc_dust_new(sim, p->position.x, p->position.y, p->width, p->height,
                                     45, 0.0f, 0.0f, 255, 0, 0, 0, 0, sc, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f));
            }
        }
        p->stat_mana = p->stat_mana_max2;
    }
    return TR_TICK_OK;
}
