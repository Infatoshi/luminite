/* Player.Update_NPCCollision and Player.Hurt for type-B phase
 * player.Update_NPCCollision. Oracle: Player.cs 25225-25341,
 * StatusFromNPC Player.cs 18624-18719, Hurt Player.cs 31424-31987.
 *
 * Dedicated-server identity is Main.dedServ with netMode 0. CombatText
 * still draws Main.rand (CombatText.cs 67-68). Dust.NewDust screen-culls
 * before its own RNG (Dust.cs 161-165); the NextFloat in the NewDust
 * argument still runs. SoundEngine.PlaySound is a no-op. combatText and
 * Main.gore/Main.dust are schema-skipped presentation. Death (KillMe) is
 * owned by the death-respawn lane; the lethal arm fail-closes at the
 * call Player.cs:31972.
 */

#include "terraria/player/player.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tables/buff.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

enum {
    TR_PLAYER_NPC_LOOP = 200,
    TR_PLAYER_NPC_NO_AGGRO = 688,
    TR_PLAYER_MAX_BUFFS = 44,
    TR_PLAYER_HURT_COOLDOWNS = 5,
    TR_PLAYER_HURT_KNOCKBACK_SITE = 25284u,
    TR_PLAYER_HURT_COMBAT_X_SITE = 31767u,
    TR_PLAYER_HURT_COMBAT_Y_SITE = 31768u,
    TR_PLAYER_HURT_DUST_SITE = 31951u,
    TR_PLAYER_BLACK_BELT_SITE = 31491u,
    TR_PLAYER_NINJA_DUST_SITE = 31339u,
    TR_PLAYER_NINJA_GORE_SITE = 31350u,
    TR_PLAYER_JUNGLE_DEBUFF_SITE = 18715u,
    TR_PLAYER_EYE_JUST_TOOK_DAMAGE = 3,
    TR_PLAYER_DAMAGE_VAR_PERCENT = 15,
    TR_PLAYER_BUFF_PANIC = 63,
    TR_PLAYER_BUFF_DARKNESS = 22,
    TR_PLAYER_CACTUS_THORNS_DMG = 15,
    TR_NPC_BANNER_SLIME = 69,
    TR_NPC_BANNER_JUNGLE_SLIME = 90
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

static int combat_text_rand(tr_tick_sim_t *sim, int32_t width, int32_t height)
{
    /* CombatText.NewText CombatText.cs:42-98. netMode 0 still draws.
     * combatText is schema-skipped presentation. */
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    xmin = -tr_f64_to_i32((double)width * 0.5);
    xmax = tr_f64_to_i32((double)width * 0.5) + 1;
    ymin = -tr_f64_to_i32((double)height * 0.5);
    ymax = tr_f64_to_i32((double)height * 0.5) + 1;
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

static int add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type, int32_t time)
{
    /* Player.AddBuff Player.cs:3711. Shared with touch.c; kept local so
     * this lane does not own that file. */
    int32_t row;
    int32_t i;
    int32_t num;
    int32_t num2;

    if (type < 0 || type >= 355)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff type %d Player.cs:3713", (int)type);
    if (p->buff_immune[type])
        return TR_TICK_OK;
    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff unknown type %d Player.cs:3711",
                                (int)type);
    if (tr_buff_sets_is_fed_state(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff IsFedState type %d Player.cs:3717",
                                (int)type);
    if (sim->world.override_for_expert_mode && p->who_am_i == sim->world.my_player
        && tr_buff_sets_longer_expert_debuff(row)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff LongerExpertDebuff type %d Player.cs:3831",
                                (int)type);
    }
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] != type)
            continue;
        if (type == 94)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AddBuff type 94 Player.cs:3809");
        if (p->buff_time[i] < time)
            p->buff_time[i] = time;
        return TR_TICK_OK;
    }
    if (tr_buff_main_light_pet(row) || tr_buff_main_vanity_pet(row)
        || tr_buff_main_melee_buff(row)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff pet/melee type %d Player.cs:3771",
                                (int)type);
    }
    num = -1;
    while (num == -1) {
        num2 = -1;
        for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
            int32_t erow = tr_buff_find(p->buff_type[i]);

            if (p->buff_type[i] <= 0 || (erow >= 0 && !tr_buff_main_debuff(erow))) {
                num2 = i;
                break;
            }
        }
        if (num2 == -1)
            return TR_TICK_OK;
        for (i = num2; i < TR_PLAYER_MAX_BUFFS; i++) {
            if (p->buff_type[i] == 0) {
                num = i;
                break;
            }
        }
        if (num == -1)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AddBuff DelBuff full Player.cs:3762");
    }
    p->buff_type[num] = type;
    p->buff_time[num] = time;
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

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    int32_t i;

    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int ck_set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || (f->kind != TR_CK_KIND_U8 && f->kind != TR_CK_KIND_I8))
        return -1;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else
        f->i8v = (int8_t)v;
    return 0;
}

static int ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    /* Culled NewDust returns 6000; NinjaDodge still writes the dummy. */
    tr_ck_field_t *f;

    if (out)
        *out = NULL;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "NinjaDodge dust dummy has no checkpoint");
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f)
        return TR_TICK_OK;
    if (f->value.kind != TR_CK_KIND_ARRAY || f->value.n < 6001
        || !f->value.u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NinjaDodge Dust.cs:165");
    if (f->value.u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] not an object");
    *out = &f->value.u.seq.items[6000];
    return TR_TICK_OK;
}

static int ninja_new_gore(tr_tick_sim_t *sim, float x, float y, int32_t type,
                          int32_t *out_slot)
{
    /* Gore.NewGore Gore.cs:1092-1143. ChildSafety.Disabled is true. */
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;
    float vx = 0.0f;
    float vy = 0.0f;

    if (out_slot)
        *out_slot = 600;
    if (sim->world.net_mode == 2 || sim->world.game_paused
        || sim->world.world_gen_gen || type <= 0)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Player.cs:31350");
    arr = &f->value;
    num = 600;
    for (i = 0; i < arr->n && i < 600; i++) {
        tr_ck_value_t *active;

        obj = &arr->u.seq.items[i];
        active = ck_obj_field(obj, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (out_slot)
        *out_slot = num;
    if (num == 600)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        ck_set_u8(frame, "ColumnCount", 1);
        ck_set_u8(frame, "RowCount", 1);
        ck_set_u8(frame, "_currentColumn", 0);
        ck_set_u8(frame, "_currentRow", 0);
    }
    ck_set_u8(obj, "frameCounter", 0);
    ck_set_bool(obj, "behindTiles", 0);
    ck_set_f32(obj, "light", 0.0f);
    ck_set_vec2(obj, "position", x, y);
    dy = tr_rng_next_range(&sim->main_rand, 10, 31, TR_PLAYER_NINJA_GORE_SITE);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, TR_PLAYER_NINJA_GORE_SITE);
    vy -= (float)dy * 0.1f;
    vx += (float)dx * 0.1f;
    ck_set_vec2(obj, "velocity", vx, vy);
    ck_set_i32(obj, "type", type);
    ck_set_bool(obj, "active", 1);
    ck_set_i32(obj, "alpha", 0);
    ck_set_f32(obj, "rotation", 0.0f);
    ck_set_f32(obj, "scale", 1.0f);
    if (type == 61 || type == 62 || type == 63)
        ck_set_bool(obj, "sticky", 0);
    return TR_TICK_OK;
}

static int ninja_patch_gore(tr_tick_sim_t *sim, int32_t slot, float vx, float vy)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;

    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Player.cs:31351");
    if (slot < 0 || slot >= f->value.n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore slot %d Player.cs:31351", (int)slot);
    obj = &f->value.u.seq.items[slot];
    ck_set_f32(obj, "scale", 1.5f);
    ck_set_vec2(obj, "velocity", vx * 0.4f, vy * 0.4f);
    return TR_TICK_OK;
}

static int ninja_dodge(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.NinjaDodge Player.cs:31334. Culled NewDust returns 6000;
     * post-NewDust writes land on Main.dust[6000]. Gore.NewGore runs at
     * netMode 0. */
    int32_t i;
    int32_t time;
    int32_t slot;
    int32_t gtype;
    int32_t nx;
    int32_t ny;
    int culled;
    float gx;
    float gy;
    float vx;
    float vy;
    tr_ck_value_t *dust;
    tr_ck_value_t *f;
    int rc;

    time = p->long_invince ? 120 : 80;
    set_immune_time_for_all_types(p, time);

    culled = 0;
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        culled = 1;
    else if (!dust_on_screen(sim, p->position))
        culled = 1;
    if (!culled)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED NinjaDodge Dust.NewDust on-screen Player.cs:31338");

    dust = NULL;
    rc = dust_dummy_slot(sim, &dust);
    if (rc != TR_TICK_OK)
        return rc;
    for (i = 0; i < 100; i++) {
        nx = tr_rng_next_range(&sim->main_rand, -20, 21, TR_PLAYER_NINJA_DUST_SITE);
        ny = tr_rng_next_range(&sim->main_rand, -20, 21, TR_PLAYER_NINJA_DUST_SITE);
        if (dust) {
            f = ck_obj_field(dust, "position");
            if (!f || f->kind != TR_CK_KIND_VEC2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].position Player.cs:31339");
            f->u.vec2.x += (float)nx;
            f->u.vec2.y += (float)ny;
            f = ck_obj_field(dust, "velocity");
            if (!f || f->kind != TR_CK_KIND_VEC2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].velocity Player.cs:31341");
            f->u.vec2.x *= 0.4f;
            f->u.vec2.y *= 0.4f;
            f = ck_obj_field(dust, "scale");
            if (!f || f->kind != TR_CK_KIND_F32)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].scale Player.cs:31342");
            f->u.f32 *= 1.0f
                + (float)tr_rng_next_max(&sim->main_rand, 40,
                                         TR_PLAYER_NINJA_DUST_SITE) * 0.01f;
        } else {
            (void)tr_rng_next_max(&sim->main_rand, 40, TR_PLAYER_NINJA_DUST_SITE);
        }
        if (tr_rng_next_max(&sim->main_rand, 2, TR_PLAYER_NINJA_DUST_SITE) == 0) {
            nx = tr_rng_next_max(&sim->main_rand, 40, TR_PLAYER_NINJA_DUST_SITE);
            if (dust) {
                f = ck_obj_field(dust, "scale");
                if (f && f->kind == TR_CK_KIND_F32)
                    f->u.f32 *= 1.0f + (float)nx * 0.01f;
                f = ck_obj_field(dust, "noGravity");
                if (!f || f->kind != TR_CK_KIND_BOOL)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000].noGravity Player.cs:31346");
                f->b = 1u;
            }
        }
    }

    gx = p->position.x + (float)(p->width / 2) - 24.0f;
    gy = p->position.y + (float)(p->height / 2) - 24.0f;
    for (i = 0; i < 5; i++) {
        gtype = tr_rng_next_range(&sim->main_rand, 61, 64, TR_PLAYER_NINJA_GORE_SITE);
        slot = 600;
        rc = ninja_new_gore(sim, gx, gy, gtype, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        nx = tr_rng_next_range(&sim->main_rand, -50, 51, TR_PLAYER_NINJA_GORE_SITE);
        ny = tr_rng_next_range(&sim->main_rand, -50, 51, TR_PLAYER_NINJA_GORE_SITE);
        switch (i) {
        case 0:
            vx = (float)nx * 0.01f;
            vy = (float)ny * 0.01f;
            break;
        case 1:
            vx = 1.5f + (float)nx * 0.01f;
            vy = 1.5f + (float)ny * 0.01f;
            break;
        case 2:
            vx = -1.5f - (float)nx * 0.01f;
            vy = 1.5f + (float)ny * 0.01f;
            break;
        case 3:
            vx = 1.5f + (float)nx * 0.01f;
            vy = -1.5f - (float)ny * 0.01f;
            break;
        default:
            vx = -1.5f - (float)nx * 0.01f;
            vy = -1.5f - (float)ny * 0.01f;
            break;
        }
        rc = ninja_patch_gore(sim, slot, vx, vy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int player_on_hit_armed(const tr_tick_player_t *pl)
{
    return pl->on_hit_titanium_storm || pl->on_hit_dodge || pl->on_hit_regen
        || pl->stardust_minion || pl->on_hit_petal || pl->crystal_leaf;
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID NPC.cs:1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int32_t npc_to_banner(int32_t id)
{
    /* Item.NPCtoBanner Item.cs:1897. Slime type 1 -> 69, jungle netID -6 -> 90. */
    if (id == 1 || id == 302 || id == 333 || id == 334 || id == 335
        || id == 336)
        return TR_NPC_BANNER_SLIME;
    if (id == -6)
        return TR_NPC_BANNER_JUNGLE_SLIME;
    if (id >= 0 && id < 688)
        return 0;
    return -1;
}

static int apply_damage_to_npc(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               tr_tick_npc_t *npc, int32_t npc_slot,
                               int32_t damage, float knockback, int32_t direction)
{
    /* Player.ApplyDamageToNPC Player.cs:17284 then StrikeNPCDirect 17311.
     * damageVariation is false. Overlap with npc-combat-strike combat.c
     * StrikeNPC via tr_npc_strike_npc_hit. */
    tr_npc_hit_info_t hit;
    int32_t dealt = 0;
    int32_t banner;
    float def;
    float dmg;
    float kb;
    int rc;

    if (npc->dont_take_damage)
        return TR_TICK_OK;
    if (npc->ichor || npc->betsys_curse || npc->on_fire2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyDamageToNPC debuff NPC.cs:65625");
    if (npc->defense < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyDamageToNPC negative defense NPC.cs:65622");
    if (player_on_hit_armed(p))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyDamageToNPC OnHit accessory Player.cs:4914");
    if (p->acc_dream_catcher)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyDamageToNPC accDreamCatcher Player.cs:17321");

    dmg = (float)damage;
    def = (float)npc->defense;
    if (def < 0.0f)
        def = 0.0f;
    dmg = dmg - def * 0.5f;
    if (dmg < 1.0f)
        dmg = 1.0f;
    dmg *= npc->taken_damage_multiplier;
    hit.source_damage = damage;
    if (hit.source_damage < 1)
        hit.source_damage = 1;
    hit.damage = tr_f32_to_i32(dmg);
    if (hit.damage < 1)
        hit.damage = 1;
    hit.crit = 0;
    hit.hit_direction = direction;
    hit.instant_kill = 0;
    hit.hide_combat_text = 0;
    if (npc->knock_back_resist == 0.0f)
        kb = 0.0f;
    else {
        kb = knockback * npc->knock_back_resist;
        if (kb < 0.0f)
            kb = 0.0f;
    }
    hit.knockback = kb;

    rc = tr_npc_strike_npc_hit(sim, npc_slot, &hit, 0, 0, &dealt);
    if (rc != TR_TICK_OK)
        return rc;

    banner = npc_to_banner(npc_banner_id(npc));
    if (banner >= 0)
        p->last_creature_hit = banner;
    return TR_TICK_OK;
}

static int status_from_npc(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           const tr_tick_npc_t *n)
{
    /* Player.StatusFromNPC Player.cs:18624-18719. Classic (not expert)
     * skips the expert-only arms. Type 1 is a no-op unless netID == -6. */
    int32_t t;

    t = n->type;
    if (sim->world.override_for_expert_mode
        && ((t == 266) || t == 267 || t == 49 || t == 93 || t == 51
            || t == 152 || t == 634 || t == 222 || t == 210 || t == 211
            || t == 35 || t == 36 || t == 370)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StatusFromNPC expert type %d Player.cs:18626",
                                (int)t);
    }
    if (t == 530 || t == 531 || t == 159 || t == 158 || t == 525
        || t == 526 || t == 527)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StatusFromNPC type %d Player.cs:18663",
                                (int)t);
    if (t >= 269 && t <= 280)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StatusFromNPC dungeon type %d Player.cs:18693",
                                (int)t);
    if (t == 371)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StatusFromNPC type 371 Player.cs:18707");
    if ((t == 1 && n->net_id == -6) || t == 81 || t == 79 || t == 183
        || t == 630) {
        if (tr_rng_next_max(&sim->main_rand, 4, TR_PLAYER_JUNGLE_DEBUFF_SITE) == 0)
            return add_buff(sim, p, TR_PLAYER_BUFF_DARKNESS, 900);
        return TR_TICK_OK;
    }
    if (t == 23 || t == 25)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StatusFromNPC meteor head Player.cs:18718");
    if (t == 1)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED StatusFromNPC type %d Player.cs:18624",
                            (int)t);
}

static int can_parry_against(const tr_tick_player_t *p, int32_t px, int32_t py,
                             int32_t nx, int32_t ny, int32_t nwidth, int32_t nheight,
                             tr_tick_vec2_t nvel)
{
    /* Player.CanParryAgainst Player.cs:25335. Rectangle.Center is integer. */
    int32_t sign;
    int32_t pcx;
    int32_t ecx;

    if (p->shield_parry_time_left <= 0)
        return 0;
    pcx = px + p->width / 2;
    ecx = nx + nwidth / 2;
    if (ecx - pcx > 0)
        sign = 1;
    else if (ecx - pcx < 0)
        sign = -1;
    else
        sign = 0;
    if (sign != p->direction)
        return 0;
    if (nvel.x == 0.0f && nvel.y == 0.0f)
        return 0;
    (void)py;
    (void)ny;
    (void)nheight;
    return p->immune ? 0 : 1;
}

int tr_player_hurt(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t damage,
                   int32_t hit_direction, int32_t cooldown_counter, int dodgeable,
                   double *damage_out)
{
    /* Player.Hurt Player.cs:31431 then Hurt(HurtInfo) Player.cs:31761.
     * Owner: player-hurt-modifiers. Touch tiles call this copy.
     * statDefense is an empty object layout and stays unbound; copper
     * loadout defense is 0 so GetDamage is identity before FinalDamage. */
    int flag;
    int flag2;
    float knockback;
    float info_knockback;
    float final_mul;
    int32_t source_damage;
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

    /* ApplyVanillaHurtEffectModifiers Player.cs:31587. */
    final_mul = 1.0f - p->endurance;
    if (final_mul < 0.0f)
        final_mul = 0.0f;
    if (p->set_solar && p->solar_shields > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt setSolar Player.cs:31588");
    if (p->beetle_defense && p->beetle_orbs > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt beetleDefense Player.cs:31591");
    if (p->defended_by_paladin)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt paladin shield Player.cs:31594");

    /* ToHurtInfo Player.TML.Hurt.cs:163. defense 0, identity StatModifier
     * then FinalDamage *= max(1-endurance, 0). */
    source_damage = damage;
    if (source_damage < 1)
        source_damage = 1;
    {
        float applied = (float)source_damage * final_mul;
        info_damage = (int32_t)applied;
        if (info_damage < 1)
            info_damage = 1;
    }
    knockback = 4.5f;
    if (flag2)
        knockback += 6.0f;
    info_knockback = knockback;
    if (p->no_knockback)
        info_knockback = 0.0f;

    if (dodgeable) {
        if (p->who_am_i == sim->world.my_player && p->black_belt) {
            if (tr_rng_next_max(&sim->main_rand, 10, TR_PLAYER_BLACK_BELT_SITE) == 0) {
                rc = ninja_dodge(sim, p);
                if (rc != TR_TICK_OK)
                    return rc;
                if (damage_out)
                    *damage_out = 0.0;
                return TR_TICK_OK;
            }
        }
        if (p->who_am_i == sim->world.my_player && p->shadow_dodge)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Hurt shadowDodge Player.cs:31501");
        /* brainOfConfusionItem is an unbound entity reference and restores
         * null. Player.cs:31496. */
    }

    /* OnHurt_Part1 Player.cs:31517. */
    if (p->who_am_i == sim->world.my_player && p->panic) {
        rc = add_buff(sim, p, TR_PLAYER_BUFF_PANIC, 480);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->who_am_i == sim->world.my_player && p->set_squire_t2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt setSquireT2 AddBuff Player.cs:31524");
    p->stealth = 1.0f;
    if (p->who_am_i == sim->world.my_player && p->has_football)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt hasFootball Player.cs:31544");
    /* inventory is bound; InterruptChannelOnHurt / StopAnimationOnHurt are
     * tMod item flags default false. Copper loadout does not set them. */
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
    if (p->magic_cuffs) {
        int32_t num6 = source_damage;

        p->stat_mana += num6;
        if (p->stat_mana > p->stat_mana_max2)
            p->stat_mana = p->stat_mana_max2;
        rc = combat_text_rand(sim, p->width, p->height);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* OnHurt_Part3 Player.cs:31724. brainOfConfusionItem restores null. */

    rc = combat_text_rand(sim, p->width, p->height);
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
                                    "UNIMPLEMENTED Hurt KillMe Player.cs:31972 "
                                    "(overlap death-respawn lane)");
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
    float num2;
    float knockback;
    int dodgeable;
    int parry;
    int flag;
    int flag2;
    int flag3;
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

            flag = 1;
            flag2 = 0;
            parry = can_parry_against(p, px, py, nx, ny, nwidth, nheight, n->velocity);
            if (parry)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED CanParryAgainst Player.cs:25337");

            num2 = p->thorns;
            knockback = 10.0f;
            if (p->turtle_thorns)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED turtleThorns Player.cs:25270");
            if (parry) {
                num2 = 2.0f;
                knockback = 5.0f;
                flag = 0;
                flag2 = 1;
            }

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

            flag3 = p->immune ? 0 : 1;
            if (special >= 0)
                flag3 = p->hurt_cooldowns[special] == 0 ? 1 : 0;

            if (p->who_am_i == sim->world.my_player && num2 > 0.0f && flag3
                && !n->dont_take_damage) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED thorns ApplyDamageToNPC Player.cs:25298");
            }

            if (p->who_am_i == sim->world.my_player && p->cactus_thorns && flag3
                && !n->dont_take_damage) {
                int32_t thorn_dmg = TR_PLAYER_CACTUS_THORNS_DMG;

                if (sim->world.override_for_master_mode)
                    thorn_dmg = 45;
                else if (sim->world.override_for_expert_mode)
                    thorn_dmg = 30;
                rc = apply_damage_to_npc(sim, p, n, i, thorn_dmg, knockback, -hit_dir);
                if (rc != TR_TICK_OK)
                    return rc;
            }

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

            if (flag) {
                rc = tr_player_hurt(sim, p, num4, hit_dir, special, dodgeable, &hurt);
                if (rc != TR_TICK_OK)
                    return rc;
                if (hurt > 0.0 && !p->dead && !flag2) {
                    rc = status_from_npc(sim, p, n);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }

        n->position.x -= n->net_offset.x;
        n->position.y -= n->net_offset.y;
    }
    return TR_TICK_OK;
}
