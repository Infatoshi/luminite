/* Player.Update_NPCCollision and Player.Hurt for type-B phase
 * player.Update_NPCCollision. Oracle: Player.cs 25225-25333 and
 * 31424-31987. Pilot: Blue Slime (type 1) touching the local player.
 *
 * Dedicated-server identity is Main.dedServ with netMode 0. CombatText
 * still draws Main.rand (CombatText.cs 67-68). Dust.NewDust screen-culls
 * before its own RNG (Dust.cs 161-165); the NextFloat in the NewDust
 * argument still runs. SoundEngine.PlaySound is a no-op. combatText is
 * schema-skipped presentation. Death (KillMe) stays fail-closed.
 */

#include "terraria/player/player.h"

#include "terraria/numeric.h"

#include <math.h>
#include <stdint.h>

enum {
    TR_PLAYER_NPC_LOOP = 200,
    TR_PLAYER_NPC_NO_AGGRO = 688,
    TR_PLAYER_HURT_KNOCKBACK_SITE = 25284u,
    TR_PLAYER_HURT_COMBAT_X_SITE = 31767u,
    TR_PLAYER_HURT_COMBAT_Y_SITE = 31768u,
    TR_PLAYER_HURT_DUST_SITE = 31951u,
    TR_PLAYER_EYE_JUST_TOOK_DAMAGE = 3,
    TR_PLAYER_DAMAGE_VAR_PERCENT = 15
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

static int32_t cs_math_round(double x)
{
    /* System.Math.Round MidpointRounding.ToEven. Main.cs:57341. */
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

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int melee_collision_special(int32_t type)
{
    /* NPC.GetMeleeCollisionData NPC.cs:77830. Type 1 takes the empty path. */
    if ((type >= 430 && type <= 436) || type == 591)
        return 1;
    if (type >= 494 && type <= 495)
        return 1;
    if (type == 460 || type == 417 || type == 466)
        return 1;
    if (type == 576 || type == 577)
        return 1;
    return 0;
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

int32_t tr_main_damage_var(tr_tick_sim_t *sim, float dmg, float luck, uint32_t site)
{
    /* Main.DamageVar Main.cs:57320-57341. percent = 15. */
    float num;
    int32_t roll;

    roll = tr_rng_next_range(&sim->main_rand, -TR_PLAYER_DAMAGE_VAR_PERCENT,
                             TR_PLAYER_DAMAGE_VAR_PERCENT + 1, site);
    num = dmg * (1.0f + (float)roll * 0.01f);
    if (luck > 0.0f || luck < 0.0f) {
        /* luck extra NextFloat / Next draws. Player.cs:25284. */
        return -1;
    }
    return cs_math_round((double)num);
}

static int combat_text_rand(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* CombatText.NewText CombatText.cs:42-98. netMode 0 still draws.
     * combatText is schema-skipped presentation. */
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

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

static int status_from_npc(tr_tick_sim_t *sim, const tr_tick_npc_t *n)
{
    /* Player.StatusFromNPC Player.cs:18624. Type 1 with netID != -6 is a
     * no-op (the Jungle Slime netID -6 branch does not run). */
    if (n->type == 1 && n->net_id == -6)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StatusFromNPC jungle slime Player.cs:18715");
    if (n->type == 1)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED StatusFromNPC type %d Player.cs:18624",
                            (int)n->type);
}

int tr_player_hurt(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t damage,
                   int32_t hit_direction, int32_t cooldown_counter, int dodgeable,
                   double *damage_out)
{
    /* Player.Hurt Player.cs:31431 then Hurt(HurtInfo) Player.cs:31761.
     * Owner: player-npc-collision. Touch tiles call this copy.
     * statDefense and DefenseEffectiveness are schema-unbound and restore
     * at 0; copper loadout defense is 0 so GetDamage is identity. */
    int flag;
    int flag2;
    float knockback;
    float info_knockback;
    int32_t info_damage;
    double num2;
    int32_t immune_time;
    int rc;

    if (damage_out)
        *damage_out = 0.0;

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

    /* ToHurtInfo Player.TML.Hurt.cs:163. defense 0, identity StatModifier. */
    info_damage = damage;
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
    /* inventory is unbound. Copper loadout is not 4790/4788/4789.
     * Player.cs:31557. */
    if (p->channel)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt channel Player.cs:31564");
    if (p->item_animation > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt itemAnimation Player.cs:31568");
    if (p->invis)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt invis DelBuff Player.cs:31574");

    /* OnHurt_Part2 Player.cs:31599. ConsumeSolarFlare is false without
     * setSolar shields. */
    if (p->magic_cuffs)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt magicCuffs Player.cs:31652");

    /* OnHurt_Part3 Player.cs:31724. brainOfConfusionItem restores null. */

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

    /* starCloakItem / honeyCombItem are unbound entity references and
     * restore null. Player.cs:31822-31889. */

    /* StopVanityActions Player.cs:27064. */
    if (p->is_petting_animal)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt StopPettingAnimal Player.cs:27073");
    if (p->sitting.is_sitting)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt SitUp PlayerSittingHelper.cs:69");
    if (p->sleeping.is_sleeping)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt StopSleeping PlayerSleepingHelper.cs:112");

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

    if (damage_out)
        *damage_out = num2;
    return TR_TICK_OK;
}

int tr_tick_player_update_npc_collision(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    tr_tick_npc_t *n;
    int32_t i;
    int32_t special;
    int32_t hit_dir;
    int32_t num4;
    int32_t px;
    int32_t py;
    int32_t nx;
    int32_t ny;
    int32_t nwidth;
    int32_t nheight;
    float damage_mul;
    int dodgeable;
    int parry;
    double hurt;
    int rc;

    /* Player.Update_NPCCollision Player.cs:25225. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    if (p->creative_god_mode)
        return TR_TICK_OK;

    px = tr_f32_to_i32(p->position.x);
    py = tr_f32_to_i32(p->position.y);

    for (i = 0; i < TR_PLAYER_NPC_LOOP; i++) {
        if (i >= sim->npc_count || i >= TR_TICK_SIM_NPC_CAP)
            continue;
        n = &sim->npcs[i];
        if (!n->active || n->friendly || n->damage <= 0)
            continue;

        special = -1;
        switch (n->type) {
        case 396:
        case 397:
        case 398:
        case 400:
        case 401:
        case 636:
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Update_NPCCollision special type %d Player.cs:25237",
                                    (int)n->type);
        default:
            break;
        }

        /* CombinedHooks.CanNPCHitPlayer: no mods, always true. */

        if (n->type < 0 || n->type >= TR_PLAYER_NPC_NO_AGGRO)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED npcTypeNoAggro type %d Player.cs:25254",
                                    (int)n->type);
        if ((special == -1 && p->immune)
            || (p->dash == 2 && i == p->eoc_hit && p->eoc_dash > 0)
            || p->npc_type_no_aggro[n->type])
            continue;

        damage_mul = 1.0f;
        n->position.x += n->net_offset.x;
        n->position.y += n->net_offset.y;
        nx = tr_f32_to_i32(n->position.x);
        ny = tr_f32_to_i32(n->position.y);
        nwidth = n->width;
        nheight = n->height;

        if (melee_collision_special(n->type)) {
            n->position.x -= n->net_offset.x;
            n->position.y -= n->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED GetMeleeCollisionData type %d NPC.cs:77830",
                                    (int)n->type);
        }
        /* Type 1 leaves npcRect as the NPC hitbox. NPC.cs:77822. */

        if (rect_intersects(px, py, p->width, p->height, nx, ny, nwidth, nheight)) {
            /* C# continue here skips the netOffset restore. Dead for type 1
             * because the same check already continued before the add. */
            if (p->npc_type_no_aggro[n->type])
                continue;

            parry = 0;
            if (p->shield_parry_time_left > 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED CanParryAgainst Player.cs:25337");

            if (p->turtle_thorns)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED turtleThorns Player.cs:25270");
            if (p->thorns > 0.0f)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED thorns ApplyDamageToNPC Player.cs:25298");
            if (p->cactus_thorns)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED cactusThorns Player.cs:25306");

            hit_dir = -1;
            if (n->position.x + (float)(n->width / 2)
                < p->position.x + (float)(p->width / 2))
                hit_dir = 1;

            if (p->luck != 0.0f)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED DamageVar luck Player.cs:25284");
            num4 = tr_main_damage_var(sim, (float)n->damage * damage_mul, 0.0f - p->luck,
                                 TR_PLAYER_HURT_KNOCKBACK_SITE);
            if (num4 < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED DamageVar luck Player.cs:25284");

            /* Banner / resistCold live in CombinedHooks.ModifyHitByNPC.
             * SceneMetrics.NPCBannerBuff restores empty. resistCold default
             * false. Player.cs:31468 / CombinedHooks.cs:304. */
            if (p->resist_cold && n->cold_damage)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED resistCold ModifyHitByNPC CombinedHooks.cs:310");

            dodgeable = 1;
            if (n->type == 21 || n->type == 68 || n->type == 636)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED IsDamageDodgeable type %d NPC.cs:60074",
                                        (int)n->type);

            if (n->type != 1)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED Update_NPCCollision type %d Player.cs:25322",
                                        (int)n->type);

            rc = tr_player_hurt(sim, p, num4, hit_dir, special, dodgeable, &hurt);
            if (rc != TR_TICK_OK)
                return rc;
            if (hurt > 0.0 && !p->dead && !parry) {
                rc = status_from_npc(sim, n);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }

        n->position.x -= n->net_offset.x;
        n->position.y -= n->net_offset.y;
    }
    return TR_TICK_OK;
}
