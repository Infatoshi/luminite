/* Player.Update lava/honey/shimmer flags and HoneyCollision.
 * Isolated phases because phase player still aborts in UpdateBiomes
 * (Player.cs:14188). CheckDrowning is owned by player-water-breath
 * (hellstone/src/player/water.c).
 *
 * Oracle: Player.cs:22995-23276 LavaCollision / WetCollision / honey /
 * shimmer flags, 19545 HoneyCollision. Dust.NewDust culls off-screen
 * (Dust.cs:164). SoundEngine is a no-op under dedServ. CombatText is
 * schema-skipped; its Main.rand draws still run (CombatText.cs:67-68).
 */

#include "terraria/player/player.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/buff.h"
#include "terraria/world.h"

#include <string.h>

enum {
    TR_PLAYER_BUFF_CAP = 44,
    TR_PLAYER_DUST_DUMMY = 6000,
    TR_PLAYER_DUST_CAP = 6001,
    TR_PLAYER_HURT_LAVA = 4,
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

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int zone_snow(const tr_tick_player_t *p)
{
    /* BitsByte zone1 bit 5 is ZoneSnow. */
    return (p->zone1.value & (1u << 5)) != 0;
}

static void init_collision_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;

    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;

    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static int dust_off_screen(const tr_tick_sim_t *sim, float x, float y)
{
    /* Dust.NewDust Dust.cs:161-165. dCount unbound restores at 0. */
    int32_t num;
    int32_t left;
    int32_t top;
    int32_t sw;
    int32_t sh;
    int32_t px;
    int32_t py;

    if (sim->world.net_mode == 2)
        return 1;
    num = tr_f32_to_i32(400.0f * (1.0f - 0.0f));
    left = tr_f32_to_i32(sim->world.screen_position.x) - num;
    top = tr_f32_to_i32(sim->world.screen_position.y) - num;
    sw = sim->world.screen_width + num * 2;
    sh = sim->world.screen_height + num * 2;
    px = tr_f32_to_i32(x);
    py = tr_f32_to_i32(y);
    if (px < left + sw && left < px + 10 && py < top + sh && top < py + 8 + 2)
        return 0;
    return 1;
}

static int splash_dummy_dust(tr_tick_sim_t *sim, int loops, float dy,
                             int scale_assign, float scale_value)
{
    /* Dust.NewDust off-screen returns 6000 without RNG. Caller still writes
     * Main.dust[6000]. Player.cs:23116-23148. */
    tr_ck_value_t *dusts;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int i;

    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for splash Player.cs:23116");
    dusts = ck_named(&sim->ck->bin_section[3], "Main.dust");
    if (!dusts || (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        || dusts->n < TR_PLAYER_DUST_CAP || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] missing for splash Player.cs:23116");
    slot = &dusts->u.seq.items[TR_PLAYER_DUST_DUMMY];
    for (i = 0; i < loops; i++) {
        f = ck_obj_field(slot, "velocity");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            f->u.vec2.y -= dy;
            f->u.vec2.x *= 2.5f;
        }
        f = ck_obj_field(slot, "scale");
        if (f && f->kind == TR_CK_KIND_F32) {
            if (scale_assign)
                f->u.f32 = scale_value;
            else
                f->u.f32 *= scale_value;
        }
        f = ck_obj_field(slot, "alpha");
        if (f && f->kind == TR_CK_KIND_I32)
            f->u.i32 = 100;
        f = ck_obj_field(slot, "noGravity");
        if (f && f->kind == TR_CK_KIND_BOOL)
            f->b = 1u;
    }
    return TR_TICK_OK;
}

static int require_off_screen_dust(tr_tick_sim_t *sim, float x, float y,
                                   const char *site)
{
    if (dust_off_screen(sim, x, y))
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED on-screen Dust.NewDust %s", site);
}

static void del_buff(tr_tick_player_t *p, int32_t b)
{
    int32_t i;
    int32_t num;

    /* Player.DelBuff Player.cs:3850. */
    if (!p || b < 0 || b >= TR_PLAYER_BUFF_CAP)
        return;
    p->buff_time[b] = 0;
    p->buff_type[b] = 0;
    num = 0;
    for (i = 0; i < TR_PLAYER_BUFF_CAP - 1; i++) {
        if (p->buff_time[i] != 0 && p->buff_type[i] != 0) {
            if (num < i) {
                p->buff_time[num] = p->buff_time[i];
                p->buff_type[num] = p->buff_type[i];
                p->buff_time[i] = 0;
                p->buff_type[i] = 0;
            }
            num++;
        }
    }
}

static int main_debuff_type(tr_tick_sim_t *sim, int32_t type)
{
    int row;

    if (type <= 0)
        return 0;
    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Main.debuff type %d Player.cs:3745",
                                (int)type);
    return tr_buff_main_debuff(row) ? 1 : 0;
}

static int add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                    int32_t time_to_add)
{
    int row;
    int32_t i;
    int32_t num;
    int32_t num2;
    int32_t time;
    int is_debuff;
    int updated;

    /* Player.AddBuff Player.cs:3711. quiet defaults true. */
    if (type < 0 || type >= (int32_t)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff buffImmune type %d Player.cs:3713",
                                (int)type);
    if (p->buff_immune[type])
        return TR_TICK_OK;

    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff unknown type %d Player.cs:3711",
                                (int)type);
    if (tr_buff_sets_is_fed_state(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff IsFedState Player.cs:3717");

    time = time_to_add;
    if (expert_mode(sim) && p->who_am_i == sim->world.my_player
        && tr_buff_sets_longer_expert_debuff(row)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff GameModeInfo.DebuffTimeMultiplier Player.cs:3831");
    }

    updated = 0;
    for (i = 0; i < TR_PLAYER_BUFF_CAP; i++) {
        if (p->buff_type[i] != type)
            continue;
        if (type == 94)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AddBuff mana sickness Player.cs:3809");
        if (p->buff_time[i] < time)
            p->buff_time[i] = time;
        updated = 1;
        break;
    }
    if (updated)
        return TR_TICK_OK;

    if (sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff NetMessage.SendData Player.cs:3728");

    if (tr_buff_main_light_pet(row) || tr_buff_main_vanity_pet(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff pet buff Player.cs:3783");
    if (tr_buff_main_melee_buff(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff meleeBuff Player.cs:3770");

    /* Player.AddBuff_ActuallyTryToAddTheBuff Player.cs:3739. */
    num = -1;
    while (num == -1) {
        num2 = -1;
        for (i = 0; i < TR_PLAYER_BUFF_CAP; i++) {
            is_debuff = main_debuff_type(sim, p->buff_type[i]);
            if (is_debuff < 0)
                return is_debuff;
            if (!is_debuff) {
                num2 = i;
                break;
            }
        }
        if (num2 == -1)
            return TR_TICK_OK;
        for (i = num2; i < TR_PLAYER_BUFF_CAP; i++) {
            if (p->buff_type[i] == 0) {
                num = i;
                break;
            }
        }
        if (num == -1)
            del_buff(p, num2);
    }
    p->buff_type[num] = type;
    p->buff_time[num] = time;
    return TR_TICK_OK;
}

static int hurt_lava(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t damage)
{
    int32_t i;
    int32_t hw;
    int32_t hh;
    double num24;
    float dust_x;
    float dust_y;

    /* Player.Hurt cooldownCounter 4 Player.cs:31424 / 31761.
     * statDefense is an empty value-type layout and restores at 0, so
     * ToHurtInfo(damage, 0, 0.5, 4.5, noKnockback) is `damage`. */
    if (p->shimmering)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt shimmer dodge Player.cs:31435");
    if (p->creative_god_mode)
        return TR_TICK_OK;
    if (p->hurt_cooldowns[TR_PLAYER_HURT_LAVA] > 0)
        return TR_TICK_OK;
    if (p->black_belt)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt blackBelt Player.cs:31491");
    if (p->shadow_dodge)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt shadowDodge Player.cs:31501");
    if (p->endurance != 0.0f || p->set_solar || p->beetle_defense
        || p->defended_by_paladin)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt vanilla modifiers Player.cs:31587");
    if (p->panic)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt panic AddBuff Player.cs:31521");
    if (p->set_squire_t2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt setSquireT2 Player.cs:31524");
    p->stealth = 1.0f;
    if (p->has_football)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt hasFootball Player.cs:31544");
    if (p->channel)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt channel inventory Player.cs:31564");
    if (p->item_animation > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt itemAnimation inventory Player.cs:31568");
    if (p->invis)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt invis DelBuff Player.cs:31574");
    if (p->magic_cuffs)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt magicCuffs Player.cs:31652");
    if (sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt netMode 1 Player.cs:31773");

    /* CombatText.NewText CombatText.cs:42. Presentation skipped; draws run. */
    if (sim->world.net_mode != 2) {
        hw = tr_f64_to_i32((double)p->width * 0.5);
        hh = tr_f64_to_i32((double)p->height * 0.5);
        (void)tr_rng_next_range(&sim->main_rand, -hw, hw + 1, 31767u);
        (void)tr_rng_next_range(&sim->main_rand, -hh, hh + 1, 31768u);
    }

    p->stat_life -= damage;
    if (p->long_invince)
        p->hurt_cooldowns[TR_PLAYER_HURT_LAVA] = damage == 1 ? 40 : 80;
    else
        p->hurt_cooldowns[TR_PLAYER_HURT_LAVA] = damage == 1 ? 20 : 40;
    p->life_regen_time = 0.0f;

    /* StopVanityActions Player.cs:27064. sitting/sleeping idle is a no-op. */
    p->is_petting_animal = 0;
    p->is_the_animal_being_pet_small = 0;
    if (p->sitting.is_sitting)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt SitUp Player.cs:27068");
    if (p->sleeping.is_sleeping)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt StopSleeping Player.cs:27068");

    /* hitDirection is 0 so knockback does not write velocity. */
    p->eye_helper.state = TR_PLAYER_EYE_JUST_TOOK_DAMAGE;
    p->eye_helper.time_in_state = 0;

    if (p->stat_life <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt KillMe Player.cs:31970");
    if (p->stoned || p->frost_armor || p->bone_armor)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt dust variant Player.cs:31950");

    dust_x = p->position.x;
    dust_y = p->position.y;
    num24 = (double)damage / (double)p->stat_life_max2 * 100.0;
    for (i = 0; (double)i < num24; i++) {
        /* NextFloat is the NewDust SpeedX argument and always runs.
         * hitDirection is 0 so the draw is discarded. Player.cs:31962. */
        (void)tr_rng_next_double(&sim->main_rand, 31962u);
        if (!dust_off_screen(sim, dust_x, dust_y))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED on-screen Hurt Dust Player.cs:31962");
    }
    return TR_TICK_OK;
}

static int splash_enter(tr_tick_sim_t *sim, tr_tick_player_t *p, int lava,
                        int honey)
{
    float x;
    float y;
    int rc;

    x = p->position.x - 6.0f;
    if (lava || honey)
        y = p->position.y + (float)(p->height / 2) - 8.0f;
    else
        y = p->position.y + (float)(p->height / 2) - 8.0f;
    rc = require_off_screen_dust(sim, x, y, "Player.cs:23116");
    if (rc != TR_TICK_OK)
        return rc;
    if (lava)
        return splash_dummy_dust(sim, 20, 1.5f, 1, 1.3f);
    if (honey)
        return splash_dummy_dust(sim, 20, 1.0f, 1, 1.3f);
    return splash_dummy_dust(sim, 50, 3.0f, 1, 0.8f);
}

static int player_lava_honey_flags(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   int32_t i)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int32_t num82;
    int flag25;
    int num85;
    int flag26;
    int shimmer;
    int num83;
    int num84;
    int32_t n;
    int32_t num89;
    int rc;

    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "LavaHoney missing world tiles Player.cs:23006");

    /* Player.cs:22995. */
    if (p->grav_dir == -1.0f) {
        p->water_walk = 0;
        p->water_walk2 = 0;
    }
    num82 = p->height;
    if (p->water_walk)
        num82 -= 6;

    flag25 = 0;
    if (!p->shimmering) {
        init_collision_ctx(sim, &ctx);
        pos.x = p->position.x;
        pos.y = p->position.y;
        flag25 = tr_collision_lava_collision(&ctx, pos, p->width, num82);
    }
    if (flag25) {
        if (!p->lava_immune && sim->world.my_player == i
            && p->hurt_cooldowns[TR_PLAYER_HURT_LAVA] <= 0) {
            if (p->lava_time > 0) {
                p->lava_time--;
            } else {
                num83 = 80;
                num84 = 420;
                if (sim->world.remix_world) {
                    num83 = 200;
                    num84 = 630;
                }
                if (!p->ash_wood_bonus || !p->lava_rose) {
                    if (p->ash_wood_bonus) {
                        if (sim->world.remix_world)
                            num83 = 145;
                        num83 /= 2;
                        num84 -= 210;
                    }
                    if (p->lava_rose) {
                        num83 -= 45;
                        num84 -= 210;
                    }
                    if (num83 > 0) {
                        rc = hurt_lava(sim, p, num83);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    if (num84 > 0) {
                        rc = add_buff(sim, p, 24, num84);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            }
        }
        p->lava_wet = 1;
    } else {
        p->lava_wet = 0;
        if (p->lava_time < p->lava_max)
            p->lava_time++;
    }
    if (p->lava_time > p->lava_max)
        p->lava_time = p->lava_max;

    if (p->water_walk2 && !p->water_walk)
        num82 -= 6;
    (void)num82;

    init_collision_ctx(sim, &ctx);
    pos.x = p->position.x;
    pos.y = p->position.y;
    num85 = tr_collision_wet_collision(&ctx, pos, p->width, p->height);
    sim->world.collision_honey = ctx.honey ? 1 : 0;
    sim->world.collision_shimmer = ctx.shimmer ? 1 : 0;
    flag26 = ctx.honey;
    shimmer = ctx.shimmer;

    if (shimmer) {
        p->shimmer_wet = 1;
        if (p->who_am_i == sim->world.my_player && !p->shimmer_immune
            && (p->shimmer_unstuck_helper.indefinite_protection_active
                || p->shimmer_unstuck_helper.time_left_unstuck > 0)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED shimmer ShouldUnstuck Player.cs:23063");
        }
        if (p->who_am_i == sim->world.my_player && !p->shimmer_immune
            && !p->shimmer_unstuck_helper.indefinite_protection_active
            && p->shimmer_unstuck_helper.time_left_unstuck <= 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED shimmer AddBuff Player.cs:23063");
        }
    }
    if (flag26 && !p->shimmering) {
        rc = add_buff(sim, p, 48, 1800);
        if (rc != TR_TICK_OK)
            return rc;
        p->honey_wet = 1;
    }

    if (num85) {
        if ((p->on_fire || p->on_fire3) && !p->lava_wet) {
            for (n = 0; n < TR_PLAYER_BUFF_CAP; n++) {
                num89 = p->buff_type[n];
                if (num89 == 24 || num89 == 323)
                    del_buff(p, n);
            }
        }
        if (!p->wet) {
            if (p->wet_count == 0) {
                p->wet_count = 10;
                if (!p->shimmering) {
                    if (!flag25) {
                        if (p->shimmer_wet)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "UNIMPLEMENTED shimmer splash Player.cs:23090");
                        if (p->honey_wet) {
                            rc = splash_enter(sim, p, 0, 1);
                            if (rc != TR_TICK_OK)
                                return rc;
                        } else {
                            rc = splash_enter(sim, p, 0, 0);
                            if (rc != TR_TICK_OK)
                                return rc;
                        }
                    } else {
                        rc = splash_enter(sim, p, 1, 0);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            }
            p->wet = 1;
            if (p->can_float_in_water && !p->control_down)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED ShouldFloatInWater Player.cs:23156");
        }
    } else if (p->wet) {
        p->wet = 0;
        if (p->jump > sim->world.player_jump_height / 5 && p->wet_slime == 0)
            p->jump = sim->world.player_jump_height / 5;
        if (p->wet_count == 0) {
            p->wet_count = 10;
            if (!p->shimmering) {
                if (!p->lava_wet) {
                    if (p->shimmer_wet)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED shimmer leave splash Player.cs:23172");
                    if (p->honey_wet)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED honey leave splash Player.cs:23197");
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED water leave splash Player.cs:23210");
                }
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED lava leave splash Player.cs:23222");
            }
        }
    }

    if (!flag26)
        p->honey_wet = 0;
    if (!shimmer)
        p->shimmer_wet = 0;
    if (!p->wet) {
        p->lava_wet = 0;
        p->honey_wet = 0;
        p->shimmer_wet = 0;
    }
    if (p->wet_count > 0)
        p->wet_count--;
    if (p->wet_slime > 0)
        p->wet_slime--;

    /* mount.Active is unbound and restores false on this copper loadout. */

    if (expert_mode(sim) && zone_snow(p) && p->wet && !p->lava_wet
        && !p->honey_wet && !p->arctic_diving_gear
        && p->environment_buff_immunity_timer == 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED chilled AddBuff Player.cs:23275");
    }
    return TR_TICK_OK;
}

int tr_player_lava_honey(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    return player_lava_honey_flags(sim, p, slot);
}

int tr_player_honey_collision(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t clipped;
    tr_vec2_t vector2;
    int32_t num;
    int rc;

    /* Player.HoneyCollision Player.cs:19545. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "HoneyCollision missing world tiles Player.cs:19549");
    num = p->on_track ? (p->height - 20) : p->height;
    pos.x = p->position.x;
    pos.y = p->position.y;
    vel.x = p->velocity.x;
    vel.y = p->velocity.y;
    init_collision_ctx(sim, &ctx);
    clipped = tr_collision_tile_collision(&ctx, pos, vel, p->width, num,
                                          p->control_down ? 1 : 0, 0,
                                          tr_f32_to_i32(p->grav_dir));
    sim->world.collision_up = ctx.up ? 1 : 0;
    sim->world.collision_down = ctx.down ? 1 : 0;
    sim->world.collision_stair = ctx.stair ? 1 : 0;
    sim->world.collision_stair_fall = ctx.stair_fall ? 1 : 0;
    sim->world.collision_sloping = ctx.sloping ? 1 : 0;
    p->velocity.x = clipped.x;
    p->velocity.y = clipped.y;
    vector2.x = p->velocity.x * 0.25f;
    vector2.y = p->velocity.y * 0.25f;
    if (p->velocity.x != vel.x)
        vector2.x = p->velocity.x;
    if (p->velocity.y != vel.y)
        vector2.y = p->velocity.y;
    p->position.x += vector2.x;
    p->position.y += vector2.y;
    if (p->can_float_in_water && !p->control_down)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TryFloatingInFluid Player.cs:19558");
    return TR_TICK_OK;
}

int tr_tick_player_lava_honey(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_lava_honey(sim, slot);
}

int tr_tick_player_honey_collision(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_honey_collision(sim, slot);
}
