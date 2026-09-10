/* Remaining melee arms of Player.ItemCheck.
 * Oracle: Player.cs GetMeleeHitbox 37613-37711, EmitUseVisuals 37312,
 * ProcessHitAgainstNPC parry 36903, StatusToNPC 4622, OnHit 4905,
 * ApplyNPCOnHitEffects 37031, ClearBuff 3873, NPC.AddBuff 73387.
 * Dedicated-server netMode 0: Dust/Gore/sound cull before RNG.
 */

#include "terraria/player/melee_hit.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"

#include <string.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_NPC_MAX_BUFFS = 20,
    TR_BUFF_CAP = 355,
    TR_DAMAGE_CLASS_MELEE = 2,
    TR_DAMAGE_CLASS_MELEE_NO_SPEED = 3
};

static int item_type_ok(int32_t type)
{
    return type > 0 && (uint32_t)type < (uint32_t)TR_ITEM_DEFAULTS_COUNT;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, float px, float py)
{
    /* Dust.NewDust Dust.cs 161-165. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    return rect_intersects(tr_f32_to_i32(px), tr_f32_to_i32(py), 10, 10,
                           rx, ry, rw, rh);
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_dummy_no_gravity_scale_vel(tr_tick_sim_t *sim, float vel_mul,
                                           float vel_y_add, float vel_xy_mul)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    /* Culled NewDust returns 6000; later field writes still land. */
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Player.cs:37538");
    v->b = 1;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Player.cs:37539");
    v->u.vec2.x *= vel_mul * vel_xy_mul;
    v->u.vec2.y *= vel_mul * vel_xy_mul;
    v->u.vec2.y += vel_y_add;
    return TR_TICK_OK;
}

int tr_player_item_counts_as_melee(const tr_tick_item_t *it)
{
    int32_t dc;

    /* Item.melee -> CountsAsClass(DamageClass.Melee). Item.cs 734.
     * Melee Type 2; MeleeNoSpeed Type 3 inherits Melee effects. */
    if (!it || !item_type_ok(it->type))
        return 0;
    dc = tr_item_defaults_damage_class_type_id((uint32_t)it->type);
    return (dc == TR_DAMAGE_CLASS_MELEE
            || dc == TR_DAMAGE_CLASS_MELEE_NO_SPEED) ? 1 : 0;
}

static int main_debuff(const tr_tick_sim_t *sim, int32_t type)
{
    /* Main.debuff. Empty slot type 0 is not a debuff. */
    if (type < 0 || type >= TR_BUFF_CAP)
        return 0;
    return sim->world.debuff[type] ? 1 : 0;
}

static void player_del_buff(tr_tick_player_t *p, int32_t b)
{
    int32_t i;
    int32_t num;

    /* Player.DelBuff Player.cs 3850. */
    p->buff_time[b] = 0;
    p->buff_type[b] = 0;
    num = 0;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS - 1; i++) {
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

static void player_clear_buff(tr_tick_player_t *p, int32_t type)
{
    int32_t i;

    /* Player.ClearBuff Player.cs 3873. */
    if (type == 0)
        return;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] == type)
            player_del_buff(p, i);
    }
}

static void npc_del_buff(tr_tick_npc_t *npc, int32_t buff_index)
{
    int32_t i;
    int32_t j;

    /* NPC.DelBuff NPC.cs 73461. netMode 0 skips SendData. */
    npc->buff_time[buff_index] = 0;
    npc->buff_type[buff_index] = 0;
    for (i = 0; i < TR_NPC_MAX_BUFFS - 1; i++) {
        if (npc->buff_time[i] == 0 || npc->buff_type[i] == 0) {
            for (j = i + 1; j < TR_NPC_MAX_BUFFS; j++) {
                npc->buff_time[j - 1] = npc->buff_time[j];
                npc->buff_type[j - 1] = npc->buff_type[j];
                npc->buff_time[j] = 0;
                npc->buff_type[j] = 0;
            }
        }
    }
}

static int npc_add_buff(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type,
                        int32_t time)
{
    int32_t i;
    int32_t num;
    int32_t num2;
    int32_t j;
    int32_t k;

    /* NPC.AddBuff quiet=false NPC.cs 73387. netMode 0 skips SendData. */
    if (type < 0 || type >= TR_BUFF_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED NPC.AddBuff type=%d NPC.cs:73389",
                                (int)type);
    if (npc->buff_immune[type])
        return TR_TICK_OK;
    if (sim->world.net_mode == 1 || sim->world.net_mode == 2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED NPC.AddBuff netMode NPC.cs:73392");
    for (i = 0; i < TR_NPC_MAX_BUFFS; i++) {
        if (npc->buff_type[i] == type) {
            if (npc->buff_time[i] < time)
                npc->buff_time[i] = time;
            return TR_TICK_OK;
        }
    }
    num = -1;
    while (num == -1) {
        num2 = -1;
        for (j = 0; j < TR_NPC_MAX_BUFFS; j++) {
            if (!main_debuff(sim, npc->buff_type[j])) {
                num2 = j;
                break;
            }
        }
        if (num2 == -1)
            return TR_TICK_OK;
        for (k = num2; k < TR_NPC_MAX_BUFFS; k++) {
            if (npc->buff_type[k] == 0) {
                num = k;
                break;
            }
        }
        if (num == -1)
            npc_del_buff(npc, num2);
    }
    npc->buff_type[num] = type;
    npc->buff_time[num] = time;
    return TR_TICK_OK;
}

int tr_player_melee_use_style_3_hitbox(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_item_t *it, int *dont_attack,
                                       int32_t *x, int32_t *y, int32_t *w,
                                       int32_t *h)
{
    /* ItemCheck_GetMeleeHitbox useStyle 3 Player.cs 37665. */
    (void)sim;
    if ((double)p->item_animation > (double)p->item_animation_max * 0.666) {
        *dont_attack = 1;
        return TR_TICK_OK;
    }
    if (p->direction == -1)
        *x -= tr_f64_to_i32((double)(*w) * 1.4 - (double)(*w));
    *w = tr_f64_to_i32((double)(*w) * 1.4);
    *y += tr_f64_to_i32((double)(*h) * 0.6);
    *h = tr_f64_to_i32((double)(*h) * 0.6);
    if (it->type == 946 || it->type == 4707) {
        *h += 14;
        *w -= 10;
        if (p->direction == -1)
            *x += 10;
    }
    return TR_TICK_OK;
}

int tr_player_melee_emit_use_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                     const tr_tick_item_t *it, int32_t rx,
                                     int32_t ry, int32_t rw, int32_t rh)
{
    int melee;
    int rc;

    /* ItemCheck_EmitUseVisuals Player.cs 37312. Dust.NewDust screen-culls
     * before RNG (Dust.cs 161). Culled writes land on Main.dust[6000]. */
    (void)rw;
    (void)rh;
    if (it->type == 989)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 989 Player.cs:37313");
    if (it->type == 2880)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 2880 Player.cs:37332");
    if (it->type == 44 || it->type == 45 || it->type == 103 || it->type == 104)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals night/death Player.cs:37339");
    if (it->type == 46)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 46 Player.cs:37342");
    if (it->type == 273 || it->type == 675)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 273/675 Player.cs:37345");
    if (it->type == 723)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 723 Player.cs:37355");
    if (it->type == 65)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 65 Player.cs:37360");
    if (it->type == 3065)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 3065 Player.cs:37368");
    if (it->type == 190)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 190 Player.cs:37378");
    if (it->type == 213 || it->type == 5295)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 213 Player.cs:37382");
    if (it->type == 121)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 121 Player.cs:37387");
    if (it->type == 122 || it->type == 217)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 122/217 Player.cs:37395");
    if (it->type == 155)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 155 Player.cs:37400");
    if (it->type == 676)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 676 Player.cs:37406");
    if (it->type == 3063)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 3063 Player.cs:37412");
    if (it->type == 3823)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 3823 Player.cs:37419");
    if (it->type == 724)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 724 Player.cs:37426");
    if (it->type >= 795 && it->type <= 802)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 795-802 Player.cs:37432");
    if (it->type == 367)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 367 Player.cs:37448");
    /* 4258/4259/198-203/3764-3769 Lighting.AddLight: presentation, no RNG. */

    melee = tr_player_item_counts_as_melee(it);
    if (p->frost_burn && melee && !it->no_melee && !it->no_use_graphic) {
        /* Player.cs 37511. Next always; Dust culled then dummy writes. */
        if (tr_rng_next_max(&sim->main_rand, 2, 37511u) == 0) {
            if (dust_on_screen(sim, (float)rx, (float)ry))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED EmitUseVisuals frost on-screen Player.cs:37512");
            rc = dust_dummy_no_gravity_scale_vel(sim, 0.7f, -0.5f, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (melee && !it->no_melee && !it->no_use_graphic && p->melee_enchant > 0) {
        if (p->melee_enchant == 1) {
            if (tr_rng_next_max(&sim->main_rand, 3, 37520u) == 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED EmitUseVisuals enchant 1 Player.cs:37521");
        } else if (p->melee_enchant == 2) {
            if (tr_rng_next_max(&sim->main_rand, 2, 37528u) == 0) {
                if (dust_on_screen(sim, (float)rx, (float)ry))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED EmitUseVisuals enchant 2 on-screen Player.cs:37529");
                rc = dust_dummy_no_gravity_scale_vel(sim, 0.7f, -0.5f, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (p->melee_enchant == 3) {
            if (tr_rng_next_max(&sim->main_rand, 2, 37536u) == 0) {
                if (dust_on_screen(sim, (float)rx, (float)ry))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED EmitUseVisuals enchant 3 on-screen Player.cs:37537");
                rc = dust_dummy_no_gravity_scale_vel(sim, 0.7f, -0.5f, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (p->melee_enchant == 4) {
            if (tr_rng_next_max(&sim->main_rand, 2, 37545u) == 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED EmitUseVisuals enchant 4 Player.cs:37546");
        } else if (p->melee_enchant == 5) {
            if (tr_rng_next_max(&sim->main_rand, 2, 37553u) == 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED EmitUseVisuals enchant 5 Player.cs:37554");
        } else if (p->melee_enchant == 6) {
            if (tr_rng_next_max(&sim->main_rand, 2, 37561u) == 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED EmitUseVisuals enchant 6 Player.cs:37562");
        } else if (p->melee_enchant == 7)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED EmitUseVisuals enchant 7 Player.cs:37568");
        else if (p->melee_enchant == 8) {
            if (tr_rng_next_max(&sim->main_rand, 4, 37589u) == 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED EmitUseVisuals enchant 8 Player.cs:37590");
        }
    }
    if (p->magma_stone && melee && !it->no_melee && !it->no_use_graphic) {
        if (tr_rng_next_max(&sim->main_rand, 3, 37597u) != 0) {
            if (dust_on_screen(sim, (float)rx, (float)ry))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED EmitUseVisuals magma on-screen Player.cs:37598");
            rc = dust_dummy_no_gravity_scale_vel(sim, 1.0f, 0.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_player_melee_apply_parry(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *it, float *scaling_bonus)
{
    /* ProcessHitAgainstNPC parryDamageBuff Player.cs 36903. */
    (void)sim;
    if (!p->parry_damage_buff)
        return TR_TICK_OK;
    if (!tr_player_item_counts_as_melee(it))
        return TR_TICK_OK;
    *scaling_bonus += 4.0f;
    p->parry_damage_buff = 0;
    player_clear_buff(p, 198);
    return TR_TICK_OK;
}

int tr_player_melee_status_to_npc(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  int32_t item_type, int32_t npc_index)
{
    tr_tick_npc_t *n;
    int32_t roll;
    int rc;

    /* Player.StatusToNPC Player.cs 4622. */
    if (npc_index < 0 || npc_index >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "StatusToNPC npc index Player.cs:4622");
    n = &sim->npcs[npc_index];
    if (p->melee_enchant > 0) {
        if (p->melee_enchant == 1) {
            roll = tr_rng_next_range(&sim->main_rand, 5, 10, 4624u);
            rc = npc_add_buff(sim, n, 70, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 2) {
            roll = tr_rng_next_range(&sim->main_rand, 3, 7, 4627u);
            rc = npc_add_buff(sim, n, 39, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 3) {
            roll = tr_rng_next_range(&sim->main_rand, 3, 7, 4630u);
            rc = npc_add_buff(sim, n, 24, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 5) {
            roll = tr_rng_next_range(&sim->main_rand, 10, 20, 4633u);
            rc = npc_add_buff(sim, n, 69, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 6) {
            roll = tr_rng_next_range(&sim->main_rand, 1, 4, 4636u);
            rc = npc_add_buff(sim, n, 31, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 8) {
            roll = tr_rng_next_range(&sim->main_rand, 5, 10, 4639u);
            rc = npc_add_buff(sim, n, 20, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 4) {
            rc = npc_add_buff(sim, n, 72, 120);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (p->frost_burn) {
        roll = tr_rng_next_range(&sim->main_rand, 5, 15, 4646u);
        rc = npc_add_buff(sim, n, 324, 60 * roll);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->magma_stone) {
        if (tr_rng_next_max(&sim->main_rand, 4, 4649u) == 0)
            rc = npc_add_buff(sim, n, 323, 360);
        else if (tr_rng_next_max(&sim->main_rand, 2, 4651u) == 0)
            rc = npc_add_buff(sim, n, 323, 240);
        else
            rc = npc_add_buff(sim, n, 323, 120);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (item_type == 3211)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StatusToNPC 3211 Player.cs:4657");
    if (item_type == 5129)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StatusToNPC 5129 Player.cs:4660");
    if (item_type == 121 || item_type == 3823 || item_type == 5382
        || item_type == 122 || item_type == 190 || item_type == 217
        || item_type == 1123)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StatusToNPC type %d Player.cs:4663",
                                (int)item_type);
    return TR_TICK_OK;
}

int tr_player_melee_on_hit(tr_tick_sim_t *sim, tr_tick_player_t *p, float x,
                           float y, tr_tick_npc_t *npc)
{
    int flag;

    /* Player.OnHit Player.cs 4905 / OnHit_Inner 4914. Star Cloak lives in
     * Hurt (Player.cs 31822), not OnHit; it is not reached here. */
    (void)x;
    (void)y;
    if (sim->world.my_player != p->who_am_i)
        return TR_TICK_OK;
    flag = 0;
    if (npc->type == 488 || npc->spawned_from_statue)
        flag = 1;
    if (p->titanium_storm_cooldown > 0)
        flag = 1;
    /* Main.BigBossProgressBar.TryTracking is presentation. */
    if (p->on_hit_titanium_storm && !flag)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED OnHit titanium storm Player.cs:4923");
    if (p->on_hit_dodge && p->shadow_dodge_timer == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED OnHit dodge AddBuff 59 Player.cs:4932");
    if (p->on_hit_regen)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED OnHit regen AddBuff 58 Player.cs:4935");
    if (p->stardust_minion)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED OnHit stardustMinion Player.cs:4938");
    if (p->on_hit_petal && p->petal_timer == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED OnHit petal projectile Player.cs:4953");
    if (p->crystal_leaf && p->petal_timer == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED OnHit crystalLeaf projectile Player.cs:4975");
    return TR_TICK_OK;
}

int tr_player_melee_apply_npc_on_hit_effects(tr_tick_sim_t *sim,
                                             tr_tick_player_t *p,
                                             const tr_tick_item_t *it,
                                             int32_t rx, int32_t ry, int32_t rw,
                                             int32_t rh, int32_t damage,
                                             float knock_back, int32_t npc_index,
                                             int32_t dmg_randomized,
                                             int32_t dmg_done)
{
    tr_tick_npc_t *n;
    int flag;

    /* ApplyNPCOnHitEffects Player.cs 37031. Magma/Frost/Flask fire are
     * StatusToNPC; Spectre lifesteal is the projectile Damage path. */
    (void)rx;
    (void)ry;
    (void)rw;
    (void)rh;
    (void)damage;
    (void)knock_back;
    (void)dmg_randomized;
    if (npc_index < 0 || npc_index >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "ApplyNPCOnHitEffects npc index Player.cs:37031");
    n = &sim->npcs[npc_index];
    flag = n->immortal ? 0 : 1;
    if (it->type == 3211)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects 3211 Player.cs:37033");
    if (p->beetle_offense && flag) {
        p->beetle_counter += (float)dmg_done;
        p->beetle_countdown = 0;
    }
    if (p->melee_enchant == 7)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects enchant 7 Player.cs:37047");
    if (it->type == 3106)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects 3106 Player.cs:37050");
    if (it->type == 5094)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects 5094 Player.cs:37056");
    if (it->type == 795)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects 795 Player.cs:37059");
    if (it->type == 121)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects 121 Player.cs:37062");
    if (it->type == 5097)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects 5097 Player.cs:37065");
    if (it->type == 1123 && flag)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects 1123 bees Player.cs:37068");
    if (it->type == 155 && flag)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects 155 Player.cs:37083");
    if (n->value > 0.0f && p->has_lucky_coin)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects lucky coin Player.cs:37114");
    return TR_TICK_OK;
}

int tr_player_melee_npc_to_banner(tr_tick_sim_t *sim, const tr_tick_npc_t *n,
                                  int32_t *banner_out)
{
    int32_t banner;

    /* Item.NPCtoBanner(NPC.BannerID) Item.cs 1897 / NPC.cs 1895. */
    if (n->net_id >= -10)
        banner = n->net_id;
    else
        banner = n->type;
    if (banner == 1 || banner == 302 || banner == 333 || banner == 334
        || banner == 335 || banner == 336) {
        *banner_out = 69;
        return TR_TICK_OK;
    }
    if (banner == 3)
        banner = 87;
    else if (n->type == 1)
        banner = 0;
    else if (banner != 0 && banner != 87)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED NPCtoBanner %d Item.cs:1897",
                                (int)banner);
    *banner_out = banner;
    return TR_TICK_OK;
}

int tr_player_melee_add_dps(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            const tr_tick_npc_t *n, int32_t dmg_done)
{
    /* Player.cs 37008. addDPS is not guarded by dedServ; it writes DateTime
     * DPS fields. HideStrikeDamage is unbound; accDreamCatcher is false
     * so the C# short-circuit never reads it on these fixtures. */
    (void)n;
    (void)dmg_done;
    if (!p->acc_dream_catcher)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED addDPS Player.cs:37009");
}
