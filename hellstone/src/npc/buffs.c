/* NPC buff block inside UpdateNPC.
 * Oracle: NPC.cs AddBuff 73387, DelBuff 73461, BuffApplyVFX 74322,
 * BuffApplyDOTs 74680, BuffClearExpiredBuffs 74967, BuffSetFlags 75016,
 * BuffFlagsReset 75119. Dedicated-server netMode 0.
 *
 * Lane npc-buff-dots owns BuffApplyDOTs (onFire / onFire3 / frostBurn /
 * venom / shadowFlame / daybreak / oiled / poisoned regen loss) and the
 * InstantKill StrikeNPCNoInteraction death arm. Remaining DOT/VFX flags
 * stay fail-closed with cited sites.
 *
 * Overlap: Dust.NewDust screen-cull + Main.dust[6000] writes follow
 * ai_style_100.c / ai_style_095.c. CombatText.NewText RNG follows
 * projectile ai_style_052.c (schema-skipped slot writes). InstantKill
 * StrikeNPC lives in combat.c (additive hook).
 */

#include "terraria/npc/npc.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

enum {
    TR_NPC_MAX_BUFFS = 20,
    TR_NPC_BUFF_ID_COUNT = 355
};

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

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y, int32_t line)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs %d",
                            (int)line);
}

static int dust_slot6000(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_value_t *dusts;
    int sec;

    *out = NULL;
    if (!sim->ck)
        return TR_TICK_OK;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "collections section");
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts)
        return TR_TICK_OK;
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length");
    *out = &dusts->u.seq.items[6000];
    return TR_TICK_OK;
}

static void dust_set_bool(tr_ck_value_t *slot, const char *name, uint8_t v)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v ? 1u : 0u;
}

static void dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void dust_mul_velocity(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x *= scale;
        f->u.vec2.y *= scale;
    }
}

static void dust_add_velocity_y(tr_ck_value_t *slot, float dy)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2)
        f->u.vec2.y += dy;
}

static void dust_mul_scale(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 *= scale;
}

static void dust_mul_velocity_x(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2)
        f->u.vec2.x *= scale;
}

static void dust_add_velocity(tr_ck_value_t *slot, float dx, float dy)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x += dx;
        f->u.vec2.y += dy;
    }
}

static void dust_add_i32(tr_ck_value_t *slot, const char *name, int32_t dv)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 += dv;
}

static void vfx_unoffset(tr_tick_npc_t *npc)
{
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
}

static int combat_text_dot_rng(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    /* CombatText.NewText CombatText.cs 42-98. netMode 2 returns 100 with no
     * RNG. netMode 0 runs the two Next draws; combatText is schema-skipped. */
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    xmin = -tr_f64_to_i32((double)npc->width * 0.5);
    xmax = tr_f64_to_i32((double)npc->width * 0.5) + 1;
    ymin = -tr_f64_to_i32((double)npc->height * 0.5);
    ymax = tr_f64_to_i32((double)npc->height * 0.5) + 1;
    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, 67u);
    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, 68u);
    return TR_TICK_OK;
}

static int strike_dot_kill(tr_tick_sim_t *sim, int32_t slot)
{
    tr_npc_hit_info_t hit;
    int32_t dealt = 0;

    /* StrikeNPCNoInteraction(9999, 0f, 0) InstantKill. NPC.cs 65569 / 74936. */
    memset(&hit, 0, sizeof(hit));
    hit.instant_kill = 1;
    return tr_npc_strike_npc_hit(sim, slot, &hit, 0, 1, &dealt);
}

static int dot_apply_loss(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t amount)
{
    int32_t idx;
    tr_tick_npc_t *hurt;
    int rc;

    /* Shared regen-loss body. NPC.cs 74922-74939 / 74946-74963. */
    idx = npc->who_am_i;
    if (npc->real_life >= 0)
        idx = npc->real_life;
    if (idx < 0 || idx >= TR_TICK_SIM_NPC_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC DOT realLife %d NPC.cs 74947",
                                (int)idx);
    }
    hurt = &sim->npcs[idx];
    if (!hurt->immortal)
        hurt->life -= amount;
    rc = combat_text_dot_rng(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    if (hurt->life > 0 || hurt->immortal)
        return TR_TICK_OK;
    hurt->life = 1;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    rc = strike_dot_kill(sim, idx);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.net_mode == 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DOT NetMessage 28 NPC.cs 74938");
    }
    return TR_TICK_OK;
}

static int buff_id_ok(int32_t type)
{
    return type >= 0 && type < TR_NPC_BUFF_ID_COUNT;
}

int tr_npc_del_buff(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t buff_index)
{
    int32_t i;
    int32_t j;

    /* NPC.DelBuff NPC.cs 73461-73478. */
    if (!npc)
        return TR_TICK_ERR_ARG;
    if (buff_index < 0 || buff_index >= TR_NPC_MAX_BUFFS)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DelBuff index %d NPC.cs 73461",
                                (int)buff_index);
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
    if (sim && sim->world.net_mode == 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DelBuff NetMessage 54 NPC.cs 73476");
    }
    return TR_TICK_OK;
}

int tr_npc_add_buff(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type,
                    int32_t time, int quiet)
{
    int32_t num;
    int32_t num2;
    int32_t i;
    int32_t j;
    int32_t k;
    int rc;

    /* NPC.AddBuff NPC.cs 73387-73437. */
    if (!sim || !npc)
        return TR_TICK_ERR_ARG;
    if (!buff_id_ok(type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AddBuff type %d NPC.cs 73387",
                                (int)type);
    }
    if (npc->buff_immune[type])
        return TR_TICK_OK;
    if (!quiet) {
        if (sim->world.net_mode == 1 || sim->world.net_mode == 2) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AddBuff NetMessage NPC.cs 73393");
        }
    }

    num = -1;
    for (i = 0; i < TR_NPC_MAX_BUFFS; i++) {
        if (npc->buff_type[i] == type) {
            /* BuffLoader.ReApply is a no-op without ModBuff. NPC.cs 73402. */
            if (npc->buff_time[i] < time)
                npc->buff_time[i] = time;
            return TR_TICK_OK;
        }
    }

    while (num == -1) {
        num2 = -1;
        for (j = 0; j < TR_NPC_MAX_BUFFS; j++) {
            if (!buff_id_ok(npc->buff_type[j])) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AddBuff buffType %d NPC.cs 73415",
                                        (int)npc->buff_type[j]);
            }
            if (!sim->world.debuff[npc->buff_type[j]]) {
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
        if (num == -1) {
            rc = tr_npc_del_buff(sim, npc, num2);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    npc->buff_type[num] = type;
    npc->buff_time[num] = time;
    return TR_TICK_OK;
}

void tr_npc_buff_flags_reset(tr_tick_npc_t *npc)
{
    /* UpdateNPC_BuffFlagsReset NPC.cs 75119-75151. */
    npc->life_regen = 0;
    npc->soul_drain = 0;
    npc->poisoned = 0;
    npc->venom = 0;
    npc->shadow_flame = 0;
    npc->on_fire = 0;
    npc->midas = 0;
    npc->ichor = 0;
    npc->on_frost_burn = 0;
    npc->on_frost_burn2 = 0;
    npc->on_fire2 = 0;
    npc->on_fire3 = 0;
    npc->confused = 0;
    npc->love_struck = 0;
    npc->dryad_ward = 0;
    npc->stinky = 0;
    npc->dripping = 0;
    npc->dripping_slime = 0;
    npc->dripping_sparkle_slime = 0;
    npc->daybreak = 0;
    npc->javelined = 0;
    npc->tentacle_spiked = 0;
    npc->blood_butchered = 0;
    npc->celled = 0;
    npc->dryad_bane = 0;
    npc->betsys_curse = 0;
    npc->oiled = 0;
    npc->marked_by_scythe_whip = 0;
    npc->shimmering = 0;
    npc->life_regen_expected_loss_per_second = -1;
}

int tr_npc_buff_set_flags(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int lower_buff_time)
{
    int32_t i;
    int32_t type;
    int rc;

    /* UpdateNPC_BuffSetFlags NPC.cs 75016-75116. */
    for (i = 0; i < TR_NPC_MAX_BUFFS; i++) {
        if (npc->buff_type[i] <= 0 || npc->buff_time[i] <= 0)
            continue;
        if (lower_buff_time)
            npc->buff_time[i]--;
        type = npc->buff_type[i];
        if (type == 20)
            npc->poisoned = 1;
        if (type == 70)
            npc->venom = 1;
        if (type == 24)
            npc->on_fire = 1;
        if (type == 72)
            npc->midas = 1;
        if (type == 69)
            npc->ichor = 1;
        if (type == 31)
            npc->confused = 1;
        if (type == 39)
            npc->on_fire2 = 1;
        if (type == 44)
            npc->on_frost_burn = 1;
        if (type == 103)
            npc->dripping = 1;
        if (type == 137)
            npc->dripping_slime = 1;
        if (type == 320)
            npc->dripping_sparkle_slime = 1;
        if (type == 119)
            npc->love_struck = 1;
        if (type == 120)
            npc->stinky = 1;
        if (type == 151)
            npc->soul_drain = 1;
        if (type == 153)
            npc->shadow_flame = 1;
        if (type == 165)
            npc->dryad_ward = 1;
        if (type == 169)
            npc->javelined = 1;
        if (type == 337)
            npc->tentacle_spiked = 1;
        if (type == 344)
            npc->blood_butchered = 1;
        if (type == 183)
            npc->celled = 1;
        if (type == 186)
            npc->dryad_bane = 1;
        if (type == 189)
            npc->daybreak = 1;
        if (type == 203)
            npc->betsys_curse = 1;
        if (type == 204)
            npc->oiled = 1;
        if (type == 310)
            npc->marked_by_scythe_whip = 1;
        if (type == 323)
            npc->on_fire3 = 1;
        if (type == 324)
            npc->on_frost_burn2 = 1;
        if (type == 353) {
            if (npc->buff_immune[353]) {
                rc = tr_npc_del_buff(sim, npc, i);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                npc->shimmering = 1;
            }
        }
        /* BuffLoader.Update is a no-op without ModBuff. NPC.cs 75115. */
    }
    return TR_TICK_OK;
}

int tr_npc_buff_clear_expired(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t i;
    int rc;

    /* UpdateNPC_BuffClearExpiredBuffs NPC.cs 74967-74978. Named
     * BuffDecrementTimers in the lane brief: countdown lives in SetFlags. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    for (i = 0; i < TR_NPC_MAX_BUFFS; i++) {
        if (npc->buff_type[i] > 0 && npc->buff_time[i] <= 0) {
            rc = tr_npc_del_buff(sim, npc, i);
            if (rc != TR_TICK_OK)
                return rc;
            if (sim->world.net_mode == 2) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented ClearExpired NetMessage 54 NPC.cs 74975");
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_buff_apply_dots(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num;
    int32_t i;
    int32_t n;
    int32_t nproj;
    int rc;

    /* UpdateNPC_BuffApplyDOTs NPC.cs 74680-74965. Lane npc-buff-dots. */
    if (npc->dont_take_damage)
        return TR_TICK_OK;

    num = npc->life_regen_expected_loss_per_second;
    if (npc->poisoned) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 12;
    }
    if (npc->on_fire) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 8;
    }
    if (npc->on_fire3) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 30;
        if (num < 5)
            num = 5;
    }
    if (npc->on_frost_burn) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 16;
        if (num < 2)
            num = 2;
    }
    if (npc->on_frost_burn2) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 50;
        if (num < 10)
            num = 10;
    }
    if (npc->on_fire2) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 48;
        if (num < 10)
            num = 10;
    }
    if (npc->venom) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 60;
        if (num < 15)
            num = 15;
    }
    if (npc->shadow_flame) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 30;
        if (num < 5)
            num = 5;
    }
    if (npc->oiled && (npc->on_fire || npc->on_fire2 || npc->on_fire3
                       || npc->on_frost_burn || npc->on_frost_burn2
                       || npc->shadow_flame)) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 50;
        if (num < 10)
            num = 10;
    }
    if (npc->javelined) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC javelined DOT NPC.cs 74763");
    }
    if (npc->tentacle_spiked) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC tentacleSpiked DOT NPC.cs 74779");
    }
    if (npc->blood_butchered) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC bloodButchered DOT NPC.cs 74795");
    }
    if (npc->daybreak) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        n = 0;
        nproj = sim->projectile_count;
        if (nproj > TR_TICK_SIM_PROJECTILE_CAP)
            nproj = TR_TICK_SIM_PROJECTILE_CAP;
        for (i = 0; i < 1000 && i < nproj; i++) {
            const tr_tick_projectile_t *proj = &sim->projectiles[i];

            if (proj->active && proj->type == 636 && proj->ai[0] == 1.0f
                && proj->ai[1] == (float)npc->who_am_i)
                n++;
        }
        if (n == 0)
            n = 1;
        npc->life_regen -= n * 2 * 100;
        if (num < n * 100 / 4)
            num = n * 100 / 4;
    }
    if (npc->celled) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC celled DOT NPC.cs 74830");
    }
    if (npc->dryad_bane) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC dryadBane DOT NPC.cs 74845");
    }
    if (npc->soul_drain && npc->real_life == -1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC soulDrain DOT NPC.cs 74893");
    }
    /* NPCLoader.UpdateLifeRegen is a no-op without ModNPC. NPC.cs 74902. */
    if (npc->life_regen <= -240 && num < 2)
        num = 2;

    npc->life_regen_count += npc->life_regen;
    while (npc->life_regen_count >= 120) {
        npc->life_regen_count -= 120;
        if (!npc->immortal) {
            if (npc->life < npc->life_max)
                npc->life++;
            if (npc->life > npc->life_max)
                npc->life = npc->life_max;
        }
    }

    if (num > 0) {
        while (npc->life_regen_count <= -120 * num) {
            npc->life_regen_count += 120 * num;
            rc = dot_apply_loss(sim, npc, num);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    while (npc->life_regen_count <= -120) {
        npc->life_regen_count += 120;
        rc = dot_apply_loss(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_buff_apply_vfx(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_ck_value_t *slot;
    int rc;

    /* UpdateNPC_BuffApplyVFX NPC.cs 74322-74618. */
    if (!npc->can_display_buffs)
        return TR_TICK_OK;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;

    if (npc->marked_by_scythe_whip) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74328");
    }
    if (npc->poisoned) {
        /* NPC.cs 74335. Next always runs; NewDust is screen-culled. */
        if (tr_rng_next_max(&sim->main_rand, 30, 74335u) == 0) {
            rc = dust_new_culled(sim, npc->position.x, npc->position.y, 74336);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
            rc = dust_slot6000(sim, &slot);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_set_f32(slot, "fadeIn", 1.9f);
        }
    }
    if (npc->venom) {
        /* NPC.cs 74341-74344. */
        if (tr_rng_next_max(&sim->main_rand, 10, 74341u) == 0) {
            rc = dust_new_culled(sim, npc->position.x, npc->position.y, 74342);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            rc = dust_slot6000(sim, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_set_f32(slot, "fadeIn", 1.5f);
        }
    }
    if (npc->shadow_flame) {
        /* NPC.cs 74347-74356. */
        if (tr_rng_next_max(&sim->main_rand, 5, 74347u) < 4) {
            rc = dust_new_culled(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                                 74348);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            rc = dust_slot6000(sim, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 0.75f);
            dust_mul_velocity_x(slot, 0.75f);
            dust_add_velocity_y(slot, -1.0f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74353u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
        }
    }
    if (npc->on_fire) {
        /* NPC.cs 74359-74371. Lighting.AddLight is presentation. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74360u) < 3) {
            rc = dust_new_culled(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                                 74361);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            rc = dust_slot6000(sim, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 1.8f);
            dust_add_velocity_y(slot, -0.5f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74365u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
        }
    }
    if (npc->on_fire3) {
        /* NPC.cs 74374-74388. customData is schema-skipped. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74375u) < 3) {
            rc = dust_new_culled(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                                 74376);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            rc = dust_slot6000(sim, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 1.8f);
            dust_add_velocity_y(slot, -0.5f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74381u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
        }
    }
    if (npc->daybreak) {
        /* NPC.cs 74391-74403. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74392u) < 3) {
            rc = dust_new_culled(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                                 74393);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            rc = dust_slot6000(sim, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 2.8f);
            dust_add_velocity_y(slot, -0.5f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74397u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
        }
    }
    if (npc->betsys_curse) {
        vfx_unoffset(npc);
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74406");
    }
    if (npc->oiled) {
        /* NPC.cs 74421-74439. */
        if (tr_rng_next_max(&sim->main_rand, 3, 74421u) != 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 74427u) == 0) {
                rc = dust_new_culled(sim, npc->position.x - 2.0f,
                                     npc->position.y - 2.0f, 74428);
                if (rc != TR_TICK_OK) {
                    vfx_unoffset(npc);
                    return rc;
                }
                rc = dust_slot6000(sim, &slot);
                if (rc != TR_TICK_OK) {
                    vfx_unoffset(npc);
                    return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 2, 74429u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                if (tr_rng_next_max(&sim->main_rand, 2, 74432u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                dust_set_bool(slot, "noLight", 1);
                dust_mul_velocity(slot, 0.2f);
                dust_add_velocity_y(slot, 0.2f);
                dust_add_velocity(slot, npc->velocity.x, npc->velocity.y);
            }
        }
    }
    if (npc->dryad_ward && npc->velocity.x != 0.0f) {
        vfx_unoffset(npc);
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74442");
    }
    if (npc->dryad_bane) {
        vfx_unoffset(npc);
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74449");
    }
    if (npc->love_struck) {
        vfx_unoffset(npc);
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74456");
    }
    if (npc->stinky) {
        vfx_unoffset(npc);
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74466");
    }
    if (npc->dripping) {
        vfx_unoffset(npc);
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74477");
    }
    if (npc->dripping_slime) {
        vfx_unoffset(npc);
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74510");
    }
    if (npc->dripping_sparkle_slime) {
        vfx_unoffset(npc);
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74531");
    }
    if (npc->on_frost_burn) {
        /* NPC.cs 74551-74563. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74552u) < 3) {
            rc = dust_new_culled(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                                 74553);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            rc = dust_slot6000(sim, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 1.8f);
            dust_add_velocity_y(slot, -0.5f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74557u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
        }
    }
    if (npc->on_frost_burn2) {
        vfx_unoffset(npc);
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74566");
    }
    if (npc->on_fire2) {
        vfx_unoffset(npc);
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74581");
    }

    npc->net_shimmer = 0;
    if (npc->shimmering) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC shimmering VFX NPC.cs 74597");
    }
    if (npc->shimmer_transparency > 0.0f) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC shimmerTransparency VFX NPC.cs 74605");
    }

    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
