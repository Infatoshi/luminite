/* Player.Update fall-damage block Player.cs:21104-21171.
 * Isolated type-B phase player.Fall. Full Player.Update still returns at
 * UpdateBiomes (Player.cs:14188); this block is not reached from phase
 * player. Hurt overlaps player-npc-collision hurt.c (Player.cs:31431 /
 * 31761). equippedWings is a skipped entity reference and restores null,
 * so flag11 is false after type-B restore.
 *
 * SoundEngine.PlaySound is a no-op under Main.dedServ (SoundEngine.cs:87).
 * Dust.NewDust screen-culls / netMode 2 before its own RNG (Dust.cs:158);
 * the NextFloat in the NewDust argument still runs. combatText is
 * schema-skipped presentation.
 */

#include "terraria/player/player.h"

#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"

#include <stdint.h>

enum {
    TR_PLAYER_HURT_COMBAT_X_SITE = 31767u,
    TR_PLAYER_HURT_COMBAT_Y_SITE = 31768u,
    TR_PLAYER_HURT_DUST_SITE = 31951u,
    TR_PLAYER_EYE_JUST_TOOK_DAMAGE = 3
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

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs:161-165. Screen cull before NewDust RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static int combat_text_rand(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* CombatText.NewText CombatText.cs:42-98. netMode 0 still draws.
     * combatText is schema-skipped presentation. */
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    xmin = -tr_f64_to_i32((double)p->width * 0.5);
    xmax = tr_f64_to_i32((double)p->width * 0.5) + 1;
    ymin = -tr_f64_to_i32((double)p->height * 0.5);
    ymax = tr_f64_to_i32((double)p->height * 0.5) + 1;
    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, TR_PLAYER_HURT_COMBAT_X_SITE);
    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, TR_PLAYER_HURT_COMBAT_Y_SITE);
    return TR_TICK_OK;
}

static int hurt_dust(tr_tick_sim_t *sim, const tr_tick_player_t *p, double num2,
                     int32_t hit_direction, int flag2)
{
    /* Player.Hurt Player.cs:31937-31964. NextFloat is a NewDust argument. */
    double num24;
    float num25;
    float num26;
    int32_t num27;
    int culled;

    num24 = num2 / (double)p->stat_life_max2 * 100.0;
    num25 = (float)(2 * hit_direction);
    num26 = 0.0f;
    if (flag2) {
        num24 *= 12.0;
        num26 = 6.0f;
    }
    culled = 0;
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        culled = 1;
    else if (!dust_on_screen(sim, p->position))
        culled = 1;
    for (num27 = 0; (double)num27 < num24; num27++) {
        (void)tr_rng_next_double(&sim->main_rand, TR_PLAYER_HURT_DUST_SITE);
        (void)num25;
        (void)num26;
        (void)hit_direction;
        if (!culled) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Hurt Dust.NewDust on-screen Player.cs:31949");
        }
    }
    return TR_TICK_OK;
}

static int player_hurt(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t damage,
                       int32_t hit_direction, int32_t cooldown_counter,
                       int dodgeable)
{
    /* Player.Hurt Player.cs:31431 then Hurt(HurtInfo) Player.cs:31761.
     * Fall calls Hurt(ByOther(0|5), damage, 0) so hitDirection is 0 and
     * cooldownCounter defaults to -1. Overlaps npc-collision hurt.c. */
    int flag;
    int flag2;
    float knockback;
    float info_knockback;
    int32_t info_damage;
    double num2;
    int32_t immune_time;
    int rc;

    if (p->shimmering)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt shimmer dodge Player.cs:31435");
    if (p->creative_god_mode)
        return TR_TICK_OK;

    flag = p->immune ? 0 : 1;
    flag2 = 0;
    switch (cooldown_counter) {
    case 0:
    case 1:
    case 3:
    case 4:
        flag = p->hurt_cooldowns[cooldown_counter] <= 0 ? 1 : 0;
        break;
    case 2:
        flag2 = 1;
        cooldown_counter = -1;
        break;
    default:
        break;
    }
    if (!flag)
        return TR_TICK_OK;

    if (p->endurance != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt endurance Player.cs:31587");
    if (p->set_solar && p->solar_shields > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt setSolar Player.cs:31588");
    if (p->beetle_defense && p->beetle_orbs > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt beetleDefense Player.cs:31591");
    if (p->defended_by_paladin)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt paladin shield Player.cs:31594");

    /* ToHurtInfo Player.TML.Hurt.cs:163, GetDamage 136: identity
     * StatModifiers, damage minus statDefense * DefenseEffectiveness. */
    {
        float applied = (float)damage
            - (float)tr_player_stat_defense(sim, p) * tr_player_defense_effectiveness(sim, p);
        if (applied < 1.0f)
            applied = 1.0f;
        info_damage = tr_f32_to_i32(applied);
    }
    if (info_damage < 1)
        info_damage = 1;
    knockback = 4.5f;
    info_knockback = knockback;
    if (p->no_knockback)
        info_knockback = 0.0f;

    if (dodgeable) {
        if (p->who_am_i == sim->world.my_player && p->black_belt)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Hurt blackBelt Player.cs:31491");
        if (p->who_am_i == sim->world.my_player && p->shadow_dodge)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Hurt shadowDodge Player.cs:31501");
        /* brainOfConfusionItem is an unbound entity reference and restores
         * null. Player.cs:31496. */
    }

    /* OnHurt_Part1 Player.cs:31517. */
    if (p->who_am_i == sim->world.my_player && p->panic)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt panic AddBuff Player.cs:31521");
    if (p->who_am_i == sim->world.my_player && p->set_squire_t2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt setSquireT2 AddBuff Player.cs:31524");
    p->stealth = 1.0f;
    if (p->who_am_i == sim->world.my_player && p->has_football)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt hasFootball Player.cs:31544");
    if (p->channel)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt channel Player.cs:31564");
    if (p->item_animation > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt itemAnimation Player.cs:31568");
    if (p->invis)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt invis DelBuff Player.cs:31574");

    if (p->magic_cuffs)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt magicCuffs Player.cs:31652");

    rc = combat_text_rand(sim, p);
    if (rc != TR_TICK_OK)
        return rc;

    num2 = (double)info_damage;
    p->stat_life -= info_damage;
    switch (cooldown_counter) {
    case -1:
        p->immune = 1;
        if (p->long_invince)
            immune_time = (num2 == 1.0) ? 40 : 80;
        else
            immune_time = (num2 == 1.0) ? 20 : 40;
        p->immune_time = immune_time;
        break;
    case 0:
    case 1:
    case 3:
    case 4:
        if (num2 == 1.0)
            p->hurt_cooldowns[cooldown_counter] = p->long_invince ? 40 : 20;
        else
            p->hurt_cooldowns[cooldown_counter] = p->long_invince ? 80 : 40;
        break;
    default:
        break;
    }

    p->life_regen_time = 0.0f;

    /* StopVanityActions Player.cs:27064. SitUp / StopSleeping no-op when
     * not sitting or sleeping. */
    if (p->is_petting_animal)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt StopPettingAnimal Player.cs:27073");
    if (p->sitting.is_sitting)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt SitUp PlayerSittingHelper.cs:69");
    if (p->sleeping.is_sleeping)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt StopSleeping PlayerSleepingHelper.cs:112");
    p->is_petting_animal = 0;
    p->is_the_animal_being_pet_small = 0;

    if (info_knockback != 0.0f && hit_direction != 0) {
        if (p->mount.active)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Hurt mount knockback Player.cs:31914");
        p->velocity.x = info_knockback * (float)hit_direction;
        p->velocity.y = info_knockback * -7.0f / 9.0f;
        p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);
    }

    /* SoundEngine.PlaySound is a no-op in the headless oracle.
     * Player.cs:31920-31934. */

    p->eye_helper.state = TR_PLAYER_EYE_JUST_TOOK_DAMAGE;
    p->eye_helper.time_in_state = 0;

    if (p->stat_life > 0) {
        rc = hurt_dust(sim, p, num2, hit_direction, flag2);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        p->stat_life = 0;
        if (p->who_am_i == sim->world.my_player)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Hurt KillMe Player.cs:31972");
    }
    return TR_TICK_OK;
}

static float gravity_scale_num5(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* Player.Update Player.cs:20471-20480. Isolated Fall recomputes num5
     * for the wet / slowFall / space reset at 21169. */
    float num4;
    float num5;

    num4 = (float)sim->world.max_tiles_x / 4200.0f;
    num4 *= num4;
    num5 = (float)((double)(p->position.y / 16.0f - (60.0f + 10.0f * num4))
                   / (sim->world.world_surface / 6.0));
    if (sim->world.remix_world)
        num5 = (float)((double)(p->position.y / 16.0f - (60.0f + 10.0f * num4))
                       / (sim->world.world_surface / 1.0));
    if (sim->world.remix_world) {
        if ((double)num5 < 0.1)
            num5 = 0.1f;
    } else if ((double)num5 < 0.25) {
        num5 = 0.25f;
    }
    if (num5 > 1.0f)
        num5 = 1.0f;
    return num5;
}

static int tile_negates_fall(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;

    if (!sim || !sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!sim->ck->world_owned || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    return tr_tile_sets_negates_fall_damage((int32_t)w->tile_type[id]);
}

int tr_player_fall(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    float num5;
    int32_t num17;
    int32_t num18;
    int32_t num19;
    int32_t num20;
    int32_t num21;
    int32_t num22;
    int32_t num24;
    int32_t num25;
    int flag11;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    /* Player.Update Player.cs:21104. i is the Update slot argument. */
    if (slot != sim->world.my_player)
        return TR_TICK_OK;

    num5 = gravity_scale_num5(sim, p);

    if (p->velocity.y <= 0.0f)
        p->fall_start2 = tr_f32_to_i32(p->position.y / 16.0f);

    if (p->velocity.y == 0.0f) {
        num17 = 25;
        num17 += p->extra_fall;
        num18 = tr_f32_to_i32(p->position.y / 16.0f) - p->fall_start;

        /* Mount.CanFly Mount.cs:2229 and Cart Mount.cs:347. Inactive
         * mounts return false before reading _data. Active mounts need
         * unbound Mount._data (flightTimeMax / Minecart). */
        if (tr_mount_can_fly(p))
            num18 = 0;
        if (p->mount.active && tr_mount_is_cart(p->mount.type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED mount.Cart Minecart.OnTrack fall Player.cs:21115");

        if (p->mount.type == 1)
            num18 = 0;

        if (num18 > 0 || (p->grav_dir == -1.0f && num18 < 0)) {
            num19 = tr_f32_to_i32(p->position.x / 16.0f);
            num20 = tr_f32_to_i32((p->position.x + (float)p->width) / 16.0f);
            num21 = tr_f32_to_i32((p->position.y + (float)p->height + 1.0f)
                                  / 16.0f);
            if (p->grav_dir == -1.0f)
                num21 = tr_f32_to_i32((p->position.y - 1.0f) / 16.0f);
            for (num22 = num19; num22 <= num20; num22++) {
                if (tile_negates_fall(sim, num22, num21)) {
                    num18 = 0;
                    break;
                }
            }
        }

        /* equippedWings is schema-skipped and restores null. */
        flag11 = 0;

        if (p->stoned) {
            num24 = tr_f32_to_i32(((float)num18 * p->grav_dir - 2.0f) * 20.0f);
            if (num24 > 0) {
                rc = player_hurt(sim, p, num24, 0, -1, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                p->immune = 0;
            }
        } else if (((p->grav_dir == 1.0f && num18 > num17)
                    || (p->grav_dir == -1.0f && num18 < -num17))
                   && !p->no_fall_dmg && !flag11) {
            p->immune = 0;
            num25 = tr_f32_to_i32((float)num18 * p->grav_dir - (float)num17) * 10;
            if (p->mount.active)
                num25 = tr_f32_to_i32((float)num25 * tr_mount_fall_damage(p));
            /* PlayerDeathReason.ByOther(0) Player.cs:21159. */
            sim->death_other_reason_plus1 = 1;
            rc = player_hurt(sim, p, num25, 0, -1, 1);
            sim->death_other_reason_plus1 = 0;
            if (rc != TR_TICK_OK)
                return rc;
            /* AchievementsHelper.HandleSpecialEvent Player.cs:21163 is
             * presentation. LUCKY_BREAK fires at statLife <= max/10; the
             * dedicated oracle may NRE and ignoreErrors swallows it. */
        }

        p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);
    }

    if (p->jump > 0 || p->rocket_delay > 0 || p->wet || p->slow_fall
        || (double)num5 < 0.8 || p->tongued)
        p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);

    return TR_TICK_OK;
}
