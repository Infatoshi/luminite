/* Player.ItemCheck consumable arm: potions, food, mana, buff items.
 * Oracle: Player.cs ItemCheck_CheckCanUse 42657, ApplyPotionDelay 42561,
 * ApplyLifeAndOrMana 42612, AddBuff 3711, stack decrement 36142.
 * Dedicated-server netMode 0. ItemCheck entry stays in item_check.c.
 */

#include "terraria/player/player.h"

#include "terraria/npc/npc.h"
#include "terraria/player/fishing.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/buff.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>
#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_PLAYER_MAX_BUFFS = 44,
    TR_NPC_SLOTS = 200,
    TR_BUFF_POTION_SICKNESS = 21,
    TR_BUFF_MANA_SICKNESS = 94,
    TR_ITEM_MUSHROOM = 5,
    TR_ITEM_RESTORATION = 227,
    TR_ITEM_STRANGE_BREW = 3001,
    TR_PLAYER_HURT_COOLDOWNS = 5
};

static int item_is_air(const tr_tick_item_t *it)
{
    /* Item.IsAir Item.cs 875. */
    if (it->type > 0)
        return it->stack <= 0 ? 1 : 0;
    return 1;
}

static int32_t total_use_time(const tr_tick_item_t *it)
{
    /* CombinedHooks.TotalUseTime CombinedHooks.cs 239. multiplier 1. */
    int32_t t;

    t = it->use_time;
    if (t < 1)
        t = 1;
    return t;
}

static int drink_particle_count(int32_t type)
{
    /* ItemID.Sets.DrinkParticleColors dump: 28, 110, 290, 1990 length 3. */
    if (type == 28 || type == 110 || type == 290 || type == 1990)
        return 3;
    return 0;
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    /* Culled NewDust returns 6000; NewDustPerfect still writes that slot.
     * Dust.cs 100 / 164. */
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing Player.cs:36424");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing Player.cs:36424");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] not an object Player.cs:36424");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_set_pos_vel_fade(tr_ck_value_t *slot, float px, float py,
                                 float vx, float vy)
{
    tr_ck_value_t *p;
    tr_ck_value_t *v;
    tr_ck_value_t *f;

    p = ck_obj_field(slot, "position");
    v = ck_obj_field(slot, "velocity");
    f = ck_obj_field(slot, "fadeIn");
    if (!p || p->kind != TR_CK_KIND_VEC2 || !v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    p->u.vec2.x = px;
    p->u.vec2.y = py;
    v->u.vec2.x = vx;
    v->u.vec2.y = vy;
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = 0.0f;
    return 0;
}

static int exclusive_proj_out(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                              int32_t shoot, int32_t cap, int *flag)
{
    int32_t i;
    int32_t n;
    int32_t count = 0;

    n = sim->projectile_count;
    if (n > 1000)
        n = 1000;
    for (i = 0; i < n; i++) {
        if (sim->projectiles[i].active
            && sim->projectiles[i].owner == sim->world.my_player
            && sim->projectiles[i].type == shoot)
            count++;
    }
    if (count >= cap)
        *flag = 0;
    (void)p;
    return TR_TICK_OK;
}

int tr_player_item_check_can_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 const tr_tick_item_t *it, int *out)
{
    /* Player.ItemCheck_CheckCanUse Player.cs 42657. Consume + shoot arms. */
    int flag = 1;
    int ammo_ok = 1;
    int rc;
    int32_t shoot;
    int32_t i;
    int32_t n;

    *out = 0;
    if (item_is_air(it))
        return TR_TICK_OK;
    if (it->type == 3335)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse 3335 Player.cs:42669");
    if (p->pulley && it->fishing_pole > 0)
        return TR_TICK_OK;
    if (p->pulley && tr_item_sets_is_akite(it->type))
        return TR_TICK_OK;
    if (it->type == 3611 || it->type == 3625)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse wire tool Player.cs:42678");
    if (it->type == 5451 && p->owned_projectile_counts[1020] > 0)
        flag = 0;
    if (sim->world.dd2_event_ongoing && it->shoot > -1
        && tr_proj_sets_is_add2_turret(it->shoot))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse DD2 turret Player.cs:42690");
    if (it->shoot > -1 && tr_proj_sets_is_add2_turret(it->shoot)
        && !p->downed_dd2_event_any_difficulty && !sim->world.dd2_event_ongoing)
        flag = 0;
    if (p->wet && (it->shoot == 85 || it->shoot == 15 || it->shoot == 34))
        flag = 0;
    if (it->make_npc > 0 && !tr_npc_can_release_npcs(sim, p->who_am_i))
        flag = 0;
    if (p->who_am_i == sim->world.my_player && it->type == 603
        && !sim->world.running_collectors_edition)
        flag = 0;
    if (it->type == 1071 || it->type == 1072) {
        /* Player.cs 42722. PaintOrCoating is paint>0 || paintCoating>0. */
        int has_paint = 0;

        for (i = 0; i < 58; i++) {
            if (p->inventory[i].paint != 0
                || p->inventory[i].paint_coating != 0) {
                has_paint = 1;
                break;
            }
        }
        if (!has_paint)
            flag = 0;
    }
    if (p->no_items)
        flag = 0;
    if (it->tile_wand > 0) {
        /* Player.cs 42738. */
        flag = 0;
        for (i = 0; i < 58; i++) {
            if (it->tile_wand == p->inventory[i].type && p->inventory[i].stack > 0) {
                flag = 1;
                break;
            }
        }
    }
    shoot = it->shoot;
    if (shoot == 6 || shoot == 19 || shoot == 33 || shoot == 52
        || shoot == 113 || shoot == 320 || shoot == 333 || shoot == 383
        || shoot == 491 || shoot == 867 || shoot == 902 || shoot == 866) {
        n = sim->projectile_count;
        if (n > 1000)
            n = 1000;
        for (i = 0; i < n; i++) {
            if (sim->projectiles[i].active
                && sim->projectiles[i].owner == sim->world.my_player
                && sim->projectiles[i].type == shoot)
                flag = 0;
        }
    }
    if (shoot == 106) {
        rc = exclusive_proj_out(sim, p, shoot, 6, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (shoot == 272) {
        rc = exclusive_proj_out(sim, p, shoot, 10, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (shoot == 1000) {
        rc = exclusive_proj_out(sim, p, shoot, 3, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (shoot == 13 || shoot == 32 || (shoot >= 230 && shoot <= 235)
        || shoot == 315 || shoot == 331 || shoot == 372)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse hook shoot Player.cs:42789");
    if (shoot == 332)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse 332 Player.cs:42797");
    if (it->potion && p->potion_delay > 0)
        flag = 0;
    if (it->mana > 0 && p->silence)
        flag = 0;
    if (it->mana > 0 && flag) {
        rc = tr_player_item_pay_mana(sim, p, it, flag, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Player.cs 42816-42853. Day blocks Eye/Twins/Destroyer/Skeletron Prime.
     * SummonItemCheck fails when that boss is already alive. */
    if (it->type == 43 && sim->world.day_time && !sim->world.remix_world)
        flag = 0;
    else if (it->type == 544 && sim->world.day_time && !sim->world.remix_world)
        flag = 0;
    else if (it->type == 556 && sim->world.day_time && !sim->world.remix_world)
        flag = 0;
    else if (it->type == 557 && sim->world.day_time && !sim->world.remix_world)
        flag = 0;
    else if (it->type == 70)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse Worm Food Player.cs:42829");
    else if (it->type == 1133)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse Abeemination Player.cs:42832");
    else if (it->type == 5120)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse Deer Thing Player.cs:42835");
    else if (it->type == 1844 || it->type == 1958 || it->type == 2767
             || it->type == 4271 || it->type == 3601)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse event item Player.cs:42837");
    else if (!tr_npc_summon_item_check(sim, it->type))
        flag = 0;
    if (shoot == 17)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse dirt rod Player.cs:42855");
    if (it->chlorophyte_extractinator_consumable)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse extractinator Player.cs:42858");
    if (it->fishing_pole > 0) {
        rc = tr_player_fishing_item_check_bobbers(sim, p, flag, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_item_sets_has_aprojectile_that_has_ausability_check(it->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse usability proj Player.cs:42867");
    rc = tr_player_item_has_ammo(sim, p, it, flag, &ammo_ok);
    if (rc != TR_TICK_OK)
        return rc;
    if (!ammo_ok)
        flag = 0;
    *out = flag;
    return TR_TICK_OK;
}

static int del_buff(tr_tick_player_t *p, int32_t b)
{
    /* Player.DelBuff is owned by debuffs.c. */
    tr_player_del_buff(p, b);
    return TR_TICK_OK;
}

static int add_buff_try_existing(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 int32_t type, int32_t time, int *updated)
{
    int32_t i;

    /* AddBuff_TryUpdatingExistingBuffTime Player.cs 3801. */
    *updated = 0;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] != type)
            continue;
        if (type == TR_BUFF_MANA_SICKNESS) {
            p->buff_time[i] += time;
            if (p->buff_time[i] > sim->world.player_mana_sick_time_max)
                p->buff_time[i] = sim->world.player_mana_sick_time_max;
        } else if (p->buff_time[i] < time) {
            p->buff_time[i] = time;
        }
        *updated = 1;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int add_buff_actually(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t type, int32_t time)
{
    int32_t num;
    int32_t num2;
    int32_t j;
    int row;
    int is_debuff;

    /* AddBuff_ActuallyTryToAddTheBuff Player.cs 3739. */
    num = -1;
    while (num == -1) {
        num2 = -1;
        for (j = 0; j < TR_PLAYER_MAX_BUFFS; j++) {
            row = tr_buff_find(p->buff_type[j]);
            is_debuff = 0;
            if (p->buff_type[j] > 0) {
                if (row < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED AddBuff unknown buffType %d Player.cs:3746",
                                            (int)p->buff_type[j]);
                is_debuff = tr_buff_main_debuff(row) ? 1 : 0;
            }
            if (!is_debuff) {
                num2 = j;
                break;
            }
        }
        if (num2 == -1)
            return TR_TICK_OK;
        for (j = num2; j < TR_PLAYER_MAX_BUFFS; j++) {
            if (p->buff_type[j] == 0) {
                num = j;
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

int tr_player_item_add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                    int32_t time_to_add)
{
    int32_t i;
    int32_t num;
    int row;
    int updated;
    int rc;
    int expert;

    /* Player.AddBuff Player.cs 3711. quiet defaults true. */
    if (type <= 0 || type >= 355)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff type %d Player.cs:3711",
                                (int)type);
    if (p->buff_immune[type])
        return TR_TICK_OK;
    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff unknown type %d Player.cs:3711",
                                (int)type);
    if (tr_buff_sets_is_fed_state(row)) {
        for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
            if (p->buff_type[i] <= 0)
                continue;
            if (tr_buff_find(p->buff_type[i]) >= 0
                && tr_buff_sets_is_fed_state(tr_buff_find(p->buff_type[i])))
                del_buff(p, i);
        }
    }
    num = time_to_add;
    expert = 0;
    if (sim->world.override_for_expert_mode || sim->world.get_good_world)
        expert = 1;
    if (expert && p->who_am_i == sim->world.my_player
        && tr_buff_sets_longer_expert_debuff(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff LongerExpertDebuff Player.cs:3831");
    rc = add_buff_try_existing(sim, p, type, num, &updated);
    if (rc != TR_TICK_OK)
        return rc;
    if (updated)
        return TR_TICK_OK;
    if (tr_buff_main_light_pet(row) || tr_buff_main_vanity_pet(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff pet type %d Player.cs:3785",
                                (int)type);
    if (tr_buff_main_melee_buff(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff meleeBuff type %d Player.cs:3772",
                                (int)type);
    return add_buff_actually(sim, p, type, num);
}

int tr_player_item_apply_potion_delay(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              const tr_tick_item_t *it)
{
    int32_t base_delay;
    int32_t actual;

    /* Player.ApplyPotionDelay Player.cs 42561. TML rewrite. */
    if (it->type == TR_ITEM_STRANGE_BREW) {
        base_delay = tr_rng_next_range(&sim->main_rand, 2400, 4200 + 1, 42591u);
    } else if (it->type == TR_ITEM_RESTORATION) {
        base_delay = p->restoration_delay_time;
    } else if (it->type == TR_ITEM_MUSHROOM) {
        base_delay = p->mushroom_delay_time;
    } else {
        base_delay = p->potion_delay_time;
    }
    /* PotionDelayModifier is schema-skipped (tmodloader_hook). Restored
     * Additive/Multiplicative/Base/Flat are 0, so ApplyTo is 0 and the
     * delay is not applied. Player.cs 42599 / StatModifier.cs 121. */
    actual = (int32_t)(((float)base_delay + 0.0f) * 0.0f * 0.0f + 0.0f);
    if (actual <= 0)
        return TR_TICK_OK;
    p->potion_delay = actual;
    return tr_player_item_add_buff(sim, p, TR_BUFF_POTION_SICKNESS, p->potion_delay);
}

static int combat_text_heal(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t w;
    int32_t h;
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    /* CombatText.NewText CombatText.cs 42. netMode 0 so the slot writes
     * run; combatText is schema-skipped (presentation). The two Next
     * draws still happen. */
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    w = p->width;
    h = p->height;
    xmin = -(int32_t)((double)w * 0.5);
    xmax = (int32_t)((double)w * 0.5) + 1;
    ymin = -(int32_t)((double)h * 0.5);
    ymax = (int32_t)((double)h * 0.5) + 1;
    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, 67u);
    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, 68u);
    return TR_TICK_OK;
}

static void set_immune_time_for_all_types(tr_tick_player_t *p, int32_t time)
{
    int32_t i;

    /* Player.SetImmuneTimeForAllTypes Player.cs:31295. */
    p->immune = 1;
    p->immune_time = time;
    for (i = 0; i < TR_PLAYER_HURT_COOLDOWNS; i++)
        p->hurt_cooldowns[i] = time;
}

int tr_player_item_apply_life_and_or_mana(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  const tr_tick_item_t *it)
{
    int32_t num;
    int32_t heal_mana;
    int rc;

    /* Player.ApplyLifeAndOrMana Player.cs 42612. GetHealLife/GetHealMana
     * are item.heal* with empty TML hooks. */
    num = it->heal_life > 0 ? it->heal_life : 0;
    heal_mana = it->heal_mana > 0 ? it->heal_mana : 0;
    if (it->type == TR_ITEM_STRANGE_BREW) {
        int32_t heal_life;
        float num3;
        int32_t num4;

        /* Player.cs:42620. */
        heal_life = it->heal_life;
        num = tr_rng_next_range(&sim->main_rand, heal_life, 120 + 1, 42623u);
        if (sim->world.my_player == p->who_am_i) {
            num3 = (float)tr_rng_next_double(&sim->main_rand, 42625u);
            num4 = 0;
            if (num3 <= 0.1f)
                num4 = 240;
            else if (num3 <= 0.3f)
                num4 = 120;
            else if (num3 <= 0.6f)
                num4 = 60;
            if (num4 > 0)
                set_immune_time_for_all_types(p, num4);
        }
    }
    p->stat_life += num;
    p->stat_mana += heal_mana;
    if (p->stat_life > p->stat_life_max2)
        p->stat_life = p->stat_life_max2;
    if (p->stat_mana > p->stat_mana_max2)
        p->stat_mana = p->stat_mana_max2;
    if (num > 0 && sim->world.my_player == p->who_am_i) {
        rc = combat_text_heal(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (heal_mana > 0) {
        rc = tr_player_item_add_buff(sim, p, TR_BUFF_MANA_SICKNESS, sim->world.player_mana_sick_time);
        if (rc != TR_TICK_OK)
            return rc;
        if (sim->world.my_player == p->who_am_i) {
            rc = combat_text_heal(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_player_item_apply_item_time(tr_tick_item_t *it, tr_tick_player_t *p)
{
    int32_t frames;

    /* Player.ApplyItemTime Player.cs 3082 / SetItemTime 3058. */
    frames = total_use_time(it);
    p->item_time = frames;
    p->item_time_max = frames;
    return TR_TICK_OK;
}

int tr_player_item_emit_drink_particles(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                const tr_tick_item_t *it)
{
    int n;
    float mx;
    float my;
    float px;
    float py;
    float sx;
    float sy;
    float ang;
    float c;
    float s;
    float vx;
    float vy;
    double d0;
    double d1;
    double d2;
    int32_t num;
    tr_ck_value_t *slot;
    int rc;

    /* ItemCheck_EmitDrinkParticles Player.cs 36413. NextVector2Square /
     * NextFloatDirection / Next / NextFloat always run. NewDust is culled
     * off-camera (Dust.cs 164); NewDustPerfect still writes dust[6000]. */
    if (p->item_animation < 1)
        return TR_TICK_OK;
    n = drink_particle_count(it->type);
    if (n <= 0)
        return TR_TICK_OK;
    if (p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MouthPosition mount Player.cs:2886");
    if (p->full_rotation != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MouthPosition fullRotation Player.cs:2893");
    mx = p->position.x + (float)p->width * 0.5f + (float)(p->direction * 8);
    my = p->position.y + (float)p->height * 0.5f + p->grav_dir * -4.0f;
    d0 = tr_rng_next_double(&sim->main_rand, 760u);
    d1 = tr_rng_next_double(&sim->main_rand, 760u);
    d2 = tr_rng_next_double(&sim->main_rand, 755u);
    (void)tr_rng_next_max(&sim->main_rand, n, 36424u);
    (void)tr_rng_next_double(&sim->main_rand, 754u);
    px = mx + (float)(8.0 * d0 - 4.0);
    py = my + (float)(8.0 * d1 - 4.0);
    ang = -(float)(3.14159265358979323846 / 5.0)
        * ((float)d2 * 2.0f - 1.0f);
    sx = (float)p->direction * 0.1f;
    sy = (0.0f - p->grav_dir) * 0.1f;
    c = cosf(ang);
    s = sinf(ang);
    vx = 1.3f * (sx * c - sy * s);
    vy = 1.3f * (sx * s + sy * c);
    if (sim->world.net_mode == 2) {
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_set_pos_vel_fade(slot, px, py, vx, vy) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] pos/vel Player.cs:36424");
        return TR_TICK_OK;
    }
    num = (int32_t)(400.0f * (1.0f - 0.0f));
    {
        int32_t left = (int32_t)(sim->world.screen_position.x - (float)num);
        int32_t top = (int32_t)(sim->world.screen_position.y - (float)num);
        int32_t right = left + sim->world.screen_width + num * 2;
        int32_t bottom = top + sim->world.screen_height + num * 2;
        int32_t vl = (int32_t)px;
        int32_t vt = (int32_t)py;
        int32_t vr = vl + 10;
        int32_t vb = vt + 10;

        if (!(vl >= right || vr <= left || vt >= bottom || vb <= top))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Dust.NewDust drink particle Player.cs:36424");
    }
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_pos_vel_fade(slot, px, py, vx, vy) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] pos/vel Player.cs:36424");
    return TR_TICK_OK;
}

int tr_player_item_apply_pet_buffs(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                           const tr_tick_item_t *it)
{
    /* ItemCheck_ApplyPetBuffs Player.cs 43450. Pet item types only. */
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    switch (it->type) {
    case 603:
    case 669:
    case 115:
    case 3060:
    case 3628:
    case 3062:
    case 3577:
    case 425:
    case 753:
    case 994:
    case 1169:
    case 1170:
    case 1171:
    case 1172:
    case 1180:
    case 1181:
    case 1182:
    case 1183:
    case 1242:
    case 1157:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyPetBuffs type %d Player.cs:43450",
                                (int)it->type);
    default:
        return TR_TICK_OK;
    }
}

int tr_player_item_consume_stack(tr_tick_sim_t *sim, tr_tick_player_t *p,
                         tr_tick_item_t *it)
{
    int flag6;

    /* Player.cs 36142. */
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    /* tileWand consume lives in item_check.c Player.cs 36127, then this
     * consumable arm. */
    if (!(p->item_time_max != 0 && p->item_time == p->item_time_max
          && it->consumable))
        return TR_TICK_OK;
    flag6 = 1;
    if (p->huntress_ammo_cost90 || p->chloro_ammo_cost80 || p->ammo_cost80
        || p->ammo_cost75)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ranged ammo cost Player.cs:36144");
    if (!tr_item_sets_force_consumption_is_null(it->type))
        flag6 = tr_item_sets_force_consumption(it->type);
    if (tr_item_sets_common_coin(it->type))
        flag6 = 1;
    if (!flag6)
        return TR_TICK_OK;
    if (it->stack > 0)
        it->stack--;
    if (it->stack <= 0) {
        p->item_time = p->item_animation;
        sim->world.block_mouse = 1;
    }
    return TR_TICK_OK;
}
