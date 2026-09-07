/* Player.UpdateBuffs / UpdateLifeRegen / UpdateManaRegen / UpdateImmunity.
 * Named type-B phases. Oracle: Player.cs. Dedicated-server netMode 0.
 */

#include "terraria/player/player.h"

#include "terraria/tables/buff.h"

#include <math.h>
#include <stddef.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_PLAYER_HURT_COOLDOWNS = 5
};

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

static int apply_buff_type(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t j)
{
    int32_t type;
    int row;

    type = p->buff_type[j];
    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateBuffs unknown buffType %d Player.cs:8140",
                                (int)type);

    /* Player.cs:8140. Type 1 Obsidian Skin is before the mount table. */
    if (type == 1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateBuffs buffType 1 Player.cs:8140");
    }
    if (!tr_buff_sets_basic_mount_data_is_null(row)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateBuffs BasicMountData buffType %d Player.cs:8145",
                                (int)type);
    }

    switch (type) {
    case 2:
        /* Regeneration Player.cs:8181. */
        p->life_regen += 4;
        return TR_TICK_OK;
    case 3:
        /* Swiftness Player.cs:8184. */
        p->move_speed += 0.25f;
        return TR_TICK_OK;
    case 6:
        /* Mana Regeneration Player.cs:8193. */
        p->mana_regen_buff = 1;
        return TR_TICK_OK;
    case 20:
        /* Poisoned Player.cs:9567. */
        p->poisoned = 1;
        return TR_TICK_OK;
    case 21:
        /* Potion Sickness Player.cs:9570. */
        p->potion_delay = p->buff_time[j];
        return TR_TICK_OK;
    case 24:
        /* On Fire! Player.cs:9583. */
        p->on_fire = 1;
        return TR_TICK_OK;
    case 94:
        /* Mana Sickness Player.cs:8446. */
        p->mana_sick = 1;
        p->mana_sick_reduction = sim->world.player_mana_sick_less_dmg
            * ((float)p->buff_time[j] / (float)sim->world.player_mana_sick_time);
        return TR_TICK_OK;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateBuffs buffType %d Player.cs:8140",
                                (int)type);
    }
}

static int update_hunger_buffs(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;

    /* Player.UpdateHungerBuffs Player.cs:9886. */
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] <= 0 || p->buff_time[i] <= 0)
            continue;
        if (p->buff_type[i] == 332 || p->buff_type[i] == 333
            || p->buff_type[i] == 334) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateHungerBuffs buffType %d Player.cs:9891",
                                    (int)p->buff_type[i]);
        }
    }
    return TR_TICK_OK;
}

int tr_tick_player_update_buffs(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int32_t j;
    int row;
    int rc;

    /* Player.UpdateBuffs Player.cs:8117. Parameter i is unused; whoAmI is. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    if (p->soul_drain > 0 && p->who_am_i == sim->world.my_player) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateBuffs soulDrain AddBuff Player.cs:8124");
    }
    if (sim->world.dont_starve_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateStarvingState Player.cs:8127");
    }

    for (j = 0; j < TR_PLAYER_MAX_BUFFS; j++) {
        if (p->buff_type[j] <= 0 || p->buff_time[j] <= 0)
            continue;
        row = tr_buff_find(p->buff_type[j]);
        if (row < 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateBuffs TimeLeftDoesNotDecrease type %d Player.cs:8134",
                                    (int)p->buff_type[j]);
        }
        if (p->who_am_i == sim->world.my_player
            && !tr_buff_sets_time_left_does_not_decrease(row))
            p->buff_time[j]--;
        /* originalIndex = j; BuffLoader.Update is a no-op with no ModBuff. */
        rc = apply_buff_type(sim, p, j);
        if (rc != TR_TICK_OK)
            return rc;
    }

    rc = update_hunger_buffs(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->who_am_i == sim->world.my_player && p->luck_potion != p->old_luck_potion) {
        p->luck_needs_sync = 1;
        p->old_luck_potion = p->luck_potion;
    }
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
    /* Main.SceneMetrics is unbound; skipped auto-properties restore false.
     * Player.cs:16274 HasCampfire / 16277 HasHeartLantern. */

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
    /* HasCampfire skipped. */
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
        while (p->life_regen_count <= -600) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED CombatText/KillMe burned Player.cs:16399");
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CombatText/KillMe lifeRegenCount Player.cs:16434");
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
            /* SoundEngine.PlaySound is suppressed on Main.dedServ Player.cs:16528.
             * Dust.NewDust still draws Main.rand when netMode != 2 Player.cs:16530. */
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED mana full Dust.NewDust Player.cs:16530");
        }
        p->stat_mana = p->stat_mana_max2;
    }
    return TR_TICK_OK;
}

int tr_tick_player_update_immunity(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int32_t i;
    int rc;

    /* Player.UpdateImmunity Player.cs:16041. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    if (p->immune) {
        p->immune_time--;
        if (p->immune_time <= 0) {
            p->immune = 0;
            p->immune_no_blink = 0;
        }
        if (p->immune_no_blink) {
            p->immune_alpha = 0;
        } else {
            p->immune_alpha += p->immune_alpha_direction * 50;
            if (p->immune_alpha <= 50)
                p->immune_alpha_direction = 1;
            else if (p->immune_alpha >= 205)
                p->immune_alpha_direction = -1;
        }
    } else {
        p->immune_alpha = 0;
    }

    for (i = 0; i < TR_PLAYER_HURT_COOLDOWNS; i++) {
        if (p->hurt_cooldowns[i] > 0)
            p->hurt_cooldowns[i]--;
    }
    return TR_TICK_OK;
}
