/* Player.Update_NPCCollision and Player.Hurt for type-B phase
 * player.Update_NPCCollision. Oracle: Player.cs 25225-25341,
 * StatusFromNPC Player.cs 18624-18719, Hurt Player.cs 31424-31987.
 *
 * Dedicated-server identity is Main.dedServ with netMode 0. CombatText
 * still draws Main.rand (CombatText.cs 67-68). Dust.NewDust screen-culls
 * before its own RNG (Dust.cs 161-165); the NextFloat in the NewDust
 * argument still runs. SoundEngine.PlaySound is a no-op. combatText and
 * Main.gore/Main.dust are schema-skipped presentation. Lethal Hurt calls
 * death.c KillMe (Player.cs:31972).
 */

#include "terraria/player/player.h"
#include "terraria/world/dust_update.h"
#include "terraria/world/game_mode.h"
#include "terraria/player/melee_hit.h"

#include "terraria/npc/npc.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/projectile/projectile.h"
#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/tables/buff.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

enum {
    TR_PLAYER_NPC_LOOP = 200,
    TR_PLAYER_NPC_NO_AGGRO = 688,
    TR_PLAYER_MAX_BUFFS = 44,
    TR_PLAYER_HURT_COOLDOWNS = 5,
    TR_PLAYER_INVENTORY = 59,
    TR_PLAYER_HURT_KNOCKBACK_SITE = 25284u,
    TR_PLAYER_HURT_COMBAT_X_SITE = 31767u,
    TR_PLAYER_HURT_COMBAT_Y_SITE = 31768u,
    TR_PLAYER_HURT_DUST_SITE = 31951u,
    TR_PLAYER_BLACK_BELT_SITE = 31491u,
    TR_PLAYER_NINJA_DUST_SITE = 31339u,
    TR_PLAYER_NINJA_GORE_SITE = 31350u,
    TR_PLAYER_JUNGLE_DEBUFF_SITE = 18715u,
    TR_PLAYER_STATUS_SITE = 18624u,
    TR_PLAYER_DUST_NEW_SITE = 161u,
    TR_PLAYER_EYE_JUST_TOOK_DAMAGE = 3,
    TR_PLAYER_DAMAGE_VAR_PERCENT = 15,
    TR_PLAYER_BUFF_PANIC = 63,
    TR_PLAYER_BUFF_DARKNESS = 22,
    TR_PLAYER_BUFF_BALLISTA = 205,
    TR_PLAYER_BUFF_PARRY = 198,
    TR_PLAYER_CACTUS_THORNS_DMG = 15,
    TR_PLAYER_FOOTBALL_ITEM = 4743,
    TR_PLAYER_INVIS_BUFF = 10,
    TR_DUST_DUMMY = 6000
};

static int dust_new(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t width,
                    int32_t height, int32_t type, float speed_x, float speed_y,
                    int32_t alpha, float scale, int32_t *out_slot);
static int add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                    int32_t time);
static int add_buff_loud(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                         int32_t time);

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

static int expert_mode(const tr_tick_sim_t *sim)
{
    if (sim->world.override_for_expert_mode || sim->world.get_good_world)
        return 1;
    return 0;
}

static int npc_invasion_group(int32_t type)
{
    /* NPC.GetNPCInvasionGroup NPC.cs:59625. */
    if (type >= 0 && type < TR_NPC_SETS_COUNT) {
        if (tr_npc_sets_belongs_to_invasion_goblin_army(type))
            return 1;
        if (tr_npc_sets_belongs_to_invasion_frost_legion(type))
            return 2;
        if (tr_npc_sets_belongs_to_invasion_pirate(type))
            return 3;
        if (tr_npc_sets_belongs_to_invasion_martian_madness(type))
            return 4;
    }
    if (type >= 338 && type <= 350)
        return -1;
    if ((type >= 305 && type <= 315) || type == 325 || type == 326 || type == 327
        || type == 329 || type == 330)
        return -2;
    if (type >= 547 && type <= 578)
        return -3;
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
    /* Main.DamageVar Main.cs:57325-57341. percent = 15. */
    float num;
    float extra;
    int32_t roll;

    roll = tr_rng_next_range(&sim->main_rand, -TR_PLAYER_DAMAGE_VAR_PERCENT,
                             TR_PLAYER_DAMAGE_VAR_PERCENT + 1, site);
    num = dmg * (1.0f + (float)roll * 0.01f);
    if (luck > 0.0f) {
        if ((float)tr_rng_next_double(&sim->main_rand, site) < luck) {
            roll = tr_rng_next_range(&sim->main_rand, -TR_PLAYER_DAMAGE_VAR_PERCENT,
                                     TR_PLAYER_DAMAGE_VAR_PERCENT + 1, site);
            extra = dmg * (1.0f + (float)roll * 0.01f);
            if (extra > num)
                num = extra;
        }
    } else if (luck < 0.0f
               && (float)tr_rng_next_double(&sim->main_rand, site) < 0.0f - luck) {
        roll = tr_rng_next_range(&sim->main_rand, -TR_PLAYER_DAMAGE_VAR_PERCENT,
                                 TR_PLAYER_DAMAGE_VAR_PERCENT + 1, site);
        extra = dmg * (1.0f + (float)roll * 0.01f);
        if (extra < num)
            num = extra;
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
    if (!tr_tick_cosmetic_server(sim)) { /* CombatText.cs 44; oracle 0123 */
        (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, TR_PLAYER_HURT_COMBAT_X_SITE);
        (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, TR_PLAYER_HURT_COMBAT_Y_SITE);
    }
    return TR_TICK_OK;
}

static int hurt_dust(tr_tick_sim_t *sim, const tr_tick_player_t *p, double num2,
                     int32_t hit_direction, int flag2)
{
    /* Player.Hurt Player.cs:31937-31964. NextFloat is a NewDust argument. */
    double num24;
    float num25;
    float num26;
    float speed_x;
    int32_t num27;
    int32_t dtype;
    int32_t slot;
    int rc;

    num24 = num2 / (double)p->stat_life_max2 * 100.0;
    num25 = (float)(2 * hit_direction);
    num26 = 0.0f;
    if (flag2) {
        num24 *= 12.0;
        num26 = 6.0f;
    }
    if (p->stoned)
        dtype = 1;
    else if (p->frost_armor)
        dtype = 135;
    else if (p->bone_armor)
        dtype = 26;
    else
        dtype = 5;
    for (num27 = 0; (double)num27 < num24; num27++) {
        speed_x = num25
            + (float)hit_direction * num26
                * (float)tr_rng_next_double(&sim->main_rand, TR_PLAYER_HURT_DUST_SITE);
        slot = TR_DUST_DUMMY;
        rc = dust_new(sim, p->position, p->width, p->height, dtype, speed_x, -2.0f,
                      0, 1.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        /* frost / bone armor: shader = ArmorSetDye() Next(3) Player.cs 8058. */
        if (dtype == 135 || dtype == 26)
            (void)tr_rng_next_max(&sim->main_rand, 3, 8058u);
    }
    return TR_TICK_OK;
}

int tr_player_dust_new(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t width,
                       int32_t height, int32_t type, float speed_x, float speed_y,
                       int32_t alpha, float scale, int32_t *out_slot)
{
    return dust_new(sim, pos, width, height, type, speed_x, speed_y, alpha, scale,
                    out_slot);
}

static int add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type, int32_t time)
{
    /* Player.AddBuff Player.cs:3711. quiet defaults true. Owned by debuffs.c. */
    return tr_player_add_buff(sim, p, type, time, 1);
}

static int add_buff_loud(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                         int32_t time)
{
    return tr_player_add_buff(sim, p, type, time, 0);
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
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    return tr_ck_section_field_fast(sec, name);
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

static int ck_set_rect(tr_ck_value_t *obj, const char *name, int32_t x, int32_t y,
                       int32_t w, int32_t h)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_RECT)
        return -1;
    f->u.rect.x = x;
    f->u.rect.y = y;
    f->u.rect.w = w;
    f->u.rect.h = h;
    return 0;
}

static int ck_set_color(tr_ck_value_t *obj, const char *name, uint8_t r, uint8_t g,
                        uint8_t b, uint8_t a)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_COLOR)
        return -1;
    f->u.color.r = r;
    f->u.color.g = g;
    f->u.color.b = b;
    f->u.color.a = a;
    return 0;
}

static tr_ck_value_t *dust_array_item(tr_tick_sim_t *sim, int32_t index)
{
    tr_ck_field_t *f;

    if (!sim->ck)
        return NULL;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || !f->value.u.seq.items)
        return NULL;
    if (index < 0 || index >= f->value.n)
        return NULL;
    if (f->value.u.seq.items[index].kind != TR_CK_KIND_OBJECT)
        return NULL;
    return &f->value.u.seq.items[index];
}

static int dust_is_active(tr_ck_value_t *obj)
{
    tr_ck_value_t *f = ck_obj_field(obj, "active");

    return f && f->kind == TR_CK_KIND_BOOL && f->b;
}

static int dust_fill_slot(tr_tick_sim_t *sim, tr_ck_value_t *dust, int32_t index,
                          tr_tick_vec2_t pos, int32_t width, int32_t height,
                          int32_t type, float speed_x, float speed_y,
                          int32_t alpha, float scale)
{
    /* Dust.NewDust Dust.cs:197-272. */
    int32_t num2 = width;
    int32_t num3 = height;
    int32_t num4;
    int32_t fx;
    int32_t fy;
    float vx;
    float vy;
    float sc;

    if (num2 < 5)
        num2 = 5;
    if (num3 < 5)
        num3 = 5;
    ck_set_f32(dust, "fadeIn", 0.0f);
    ck_set_bool(dust, "active", 1);
    ck_set_i32(dust, "type", type);
    ck_set_bool(dust, "noGravity", 0);
    ck_set_color(dust, "color", 0, 0, 0, 0);
    ck_set_i32(dust, "alpha", alpha);
    fx = tr_rng_next_max(&sim->main_rand, num2 - 4, TR_PLAYER_DUST_NEW_SITE);
    fy = tr_rng_next_max(&sim->main_rand, num3 - 4, TR_PLAYER_DUST_NEW_SITE);
    ck_set_vec2(dust, "position", pos.x + (float)fx + 4.0f, pos.y + (float)fy + 4.0f);
    vx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_PLAYER_DUST_NEW_SITE) * 0.1f
        + speed_x;
    vy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_PLAYER_DUST_NEW_SITE) * 0.1f
        + speed_y;
    ck_set_vec2(dust, "velocity", vx, vy);
    fy = 10 * tr_rng_next_max(&sim->main_rand, 3, TR_PLAYER_DUST_NEW_SITE);
    fx = 10 * type;
    num4 = type;
    while (num4 >= 100) {
        num4 -= 100;
        fx -= 1000;
        fy += 30;
    }
    ck_set_rect(dust, "frame", fx, fy, 8, 8);
    ck_set_bool(dust, "noLightEmittence", 0);
    ck_set_f32(dust, "rotation", 0.0f);
    sc = 1.0f
        + (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_PLAYER_DUST_NEW_SITE)
            * 0.01f;
    sc *= scale;
    ck_set_f32(dust, "scale", sc);
    ck_set_bool(dust, "noLight", 0);
    ck_set_bool(dust, "firstFrame", 1);
    ck_set_i32(dust, "dustIndex", index);
    if (type == 228 || type == 279 || type == 269 || type == 135 || type == 6
        || type == 242 || type == 75 || type == 169 || type == 29
        || (type >= 59 && type <= 65) || type == 158 || type == 293 || type == 294
        || type == 295 || type == 296 || type == 297 || type == 298 || type == 302
        || type == 307 || type == 310) {
        vy = (float)tr_rng_next_range(&sim->main_rand, -10, 6, TR_PLAYER_DUST_NEW_SITE)
            * 0.1f;
        {
            tr_ck_value_t *vel = ck_obj_field(dust, "velocity");
            tr_ck_value_t *scf = ck_obj_field(dust, "scale");

            if (vel && vel->kind == TR_CK_KIND_VEC2) {
                vel->u.vec2.x *= 0.3f;
                vel->u.vec2.y = vy;
            }
            if (scf && scf->kind == TR_CK_KIND_F32)
                scf->u.f32 *= 0.7f;
        }
    }
    if (type == 127 || type == 187) {
        tr_ck_value_t *vel = ck_obj_field(dust, "velocity");
        tr_ck_value_t *scf = ck_obj_field(dust, "scale");

        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.3f;
            vel->u.vec2.y *= 0.3f;
        }
        if (scf && scf->kind == TR_CK_KIND_F32)
            scf->u.f32 *= 0.7f;
    }
    if (type == 308) {
        tr_ck_value_t *vel = ck_obj_field(dust, "velocity");

        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 33 || type == 52 || type == 266 || (type >= 98 && type <= 105)) {
        tr_ck_value_t *vel = ck_obj_field(dust, "velocity");

        ck_set_i32(dust, "alpha", 170);
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 41)
        ck_set_vec2(dust, "velocity", 0.0f, 0.0f);
    if (type == 80)
        ck_set_i32(dust, "alpha", 50);
    if (type == 34 || type == 35 || type == 152)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Dust.NewDust type %d WetCollision Dust.cs:265",
                                (int)type);
    /* The tree pool is still the live copy; mirror the filled slot into
     * sim->dust[] for the typed readers landing later. */
    return tr_world_dust_typed_sync_slot(sim, index);
}

static int dust_new(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t width,
                    int32_t height, int32_t type, float speed_x, float speed_y,
                    int32_t alpha, float scale, int32_t *out_slot)
{
    /* Dust.NewDust Dust.cs:144-273. */
    int32_t i;
    int32_t maxd;
    tr_ck_value_t *dust;
    int rc;

    if (out_slot)
        *out_slot = TR_DUST_DUMMY;
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (!dust_on_screen(sim, pos))
        return TR_TICK_OK;
    maxd = sim->world.max_dust_to_draw;
    for (i = 0; i < TR_DUST_DUMMY; i++) {
        dust = dust_array_item(sim, i);
        if (!dust)
            break;
        if (dust_is_active(dust))
            continue;
        if (maxd > 0 && (double)i > (double)maxd * 0.9) {
            if (tr_rng_next_max(&sim->main_rand, 4, TR_PLAYER_DUST_NEW_SITE) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.8) {
            if (tr_rng_next_max(&sim->main_rand, 3, TR_PLAYER_DUST_NEW_SITE) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.7) {
            if (tr_rng_next_max(&sim->main_rand, 2, TR_PLAYER_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.6) {
            if (tr_rng_next_max(&sim->main_rand, 4, TR_PLAYER_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.5) {
            if (tr_rng_next_max(&sim->main_rand, 5, TR_PLAYER_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else {
            sim->world.dust_d_count = 0.0f;
        }
        rc = dust_fill_slot(sim, dust, i, pos, width, height, type, speed_x, speed_y,
                            alpha, scale);
        if (rc != TR_TICK_OK)
            return rc;
        if (out_slot)
            *out_slot = i;
        return TR_TICK_OK;
    }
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
    if (tr_tick_cosmetic_server(sim) || sim->world.game_paused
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
    float gx;
    float gy;
    float vx;
    float vy;
    tr_ck_value_t *dust;
    tr_ck_value_t *f;
    int rc;

    time = p->long_invince ? 120 : 80;
    set_immune_time_for_all_types(p, time);

    for (i = 0; i < 100; i++) {
        int32_t dslot = TR_DUST_DUMMY;

        rc = dust_new(sim, p->position, p->width, p->height, 31, 0.0f, 0.0f, 100,
                      2.0f, &dslot);
        if (rc != TR_TICK_OK)
            return rc;
        dust = dust_array_item(sim, dslot);
        nx = tr_rng_next_range(&sim->main_rand, -20, 21, TR_PLAYER_NINJA_DUST_SITE);
        ny = tr_rng_next_range(&sim->main_rand, -20, 21, TR_PLAYER_NINJA_DUST_SITE);
        if (dust) {
            f = ck_obj_field(dust, "position");
            if (!f || f->kind != TR_CK_KIND_VEC2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust position Player.cs:31339");
            f->u.vec2.x += (float)nx;
            f->u.vec2.y += (float)ny;
            f = ck_obj_field(dust, "velocity");
            if (!f || f->kind != TR_CK_KIND_VEC2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust velocity Player.cs:31341");
            f->u.vec2.x *= 0.4f;
            f->u.vec2.y *= 0.4f;
            f = ck_obj_field(dust, "scale");
            if (!f || f->kind != TR_CK_KIND_F32)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust scale Player.cs:31342");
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
                                            "Main.dust noGravity Player.cs:31346");
                f->b = 1u;
            }
        }
        rc = tr_world_dust_typed_sync_slot(sim, dslot);
        if (rc != TR_TICK_OK)
            return rc;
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
    /* Item.NPCtoBanner Item.cs:1897. */
    return tr_item_npc_to_banner(id);
}

static float banner_defense_mul(const tr_tick_sim_t *sim, int32_t banner)
{
    /* Player.ApplyBannerDefenseBuff Player.cs:17261-17268:
     * IncomingDamageMultiplier *= BannerStrength Normal/ExpertDamageReceived. */
    int32_t bitem;
    uint32_t bits;
    float eff;

    if (banner <= 0 || banner >= 688 || !sim->world.scene_metrics.npc_banner_buff[banner])
        return 1.0f;
    bitem = tr_item_banner_to_item(banner);
    if (bitem < 0 || tr_item_sets_banner_strength_is_null(bitem))
        return 1.0f;
    bits = expert_mode(sim)
        ? tr_item_sets_banner_strength_expert_damage_received_bits(bitem)
        : tr_item_sets_banner_strength_normal_damage_received_bits(bitem);
    memcpy(&eff, &bits, sizeof(eff));
    return eff;
}

float tr_player_banner_offense_mul(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* Player.ApplyBannerOffenseBuff Player.cs:17248-17256:
     * TargetDamageMultiplier *= BannerStrength Normal/ExpertDamageDealt. */
    int32_t banner = npc_to_banner(npc_banner_id(npc));
    int32_t bitem;
    uint32_t bits;
    float eff;

    if (banner <= 0 || banner >= 688 || !sim->world.scene_metrics.npc_banner_buff[banner])
        return 1.0f;
    bitem = tr_item_banner_to_item(banner);
    if (bitem < 0 || tr_item_sets_banner_strength_is_null(bitem))
        return 1.0f;
    bits = expert_mode(sim)
        ? tr_item_sets_banner_strength_expert_damage_dealt_bits(bitem)
        : tr_item_sets_banner_strength_normal_damage_dealt_bits(bitem);
    memcpy(&eff, &bits, sizeof(eff));
    return eff;
}

static int apply_damage_to_npc_crit(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                    tr_tick_npc_t *npc, int32_t npc_slot, int32_t damage,
                                    float knockback, int32_t direction, int crit, int32_t dc);

static int apply_damage_to_npc(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               tr_tick_npc_t *npc, int32_t npc_slot,
                               int32_t damage, float knockback, int32_t direction)
{
    return apply_damage_to_npc_crit(sim, p, npc, npc_slot, damage, knockback, direction, 0, 1);
}

int tr_player_apply_damage_to_npc(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t npc_slot,
                                  int32_t damage, float knockback, int32_t direction, int crit)
{
    if (npc_slot < 0 || npc_slot >= sim->npc_count || npc_slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ApplyDamageToNPC slot %d", (int)npc_slot);
    return apply_damage_to_npc_crit(sim, p, &sim->npcs[npc_slot], npc_slot, damage, knockback,
                                    direction, crit, 1);
}

int tr_player_apply_damage_to_npc_dc(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t npc_slot,
                                     int32_t damage, float knockback, int32_t direction, int crit,
                                     int32_t damage_class)
{
    /* ApplyDamageToNPC with damageType: GetTotalArmorPenetration(damageType). */
    if (npc_slot < 0 || npc_slot >= sim->npc_count || npc_slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ApplyDamageToNPC slot %d", (int)npc_slot);
    return apply_damage_to_npc_crit(sim, p, &sim->npcs[npc_slot], npc_slot, damage, knockback,
                                    direction, crit, damage_class);
}

static int apply_damage_to_npc_crit(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                    tr_tick_npc_t *npc, int32_t npc_slot, int32_t damage,
                                    float knockback, int32_t direction, int crit, int32_t dc)
{
    /* Player.ApplyDamageToNPC Player.cs:17284 then StrikeNPCDirect 17311.
     * GetIncomingStrikeModifiers NPC.cs:65610. damageVariation is false. */
    tr_npc_hit_info_t hit;
    int32_t dealt = 0;
    int32_t banner;
    float dmg;
    float def;
    float flat_bonus;
    float def_base;
    float def_flat;
    float kb;
    float kb_add;
    int rc;

    if (npc->dont_take_damage)
        return TR_TICK_OK;

    dmg = (float)damage;
    flat_bonus = 0.0f;
    def_base = 0.0f;
    def_flat = 0.0f;
    if (npc->defense >= 0)
        def_base += (float)npc->defense;
    else
        flat_bonus += (float)(-npc->defense);
    if (npc->ichor)
        def_flat -= 15.0f;
    if (npc->betsys_curse)
        def_flat -= 40.0f;
    dmg += flat_bonus;
    /* ApplyBannerOffenseBuff Player.cs:17297; GetDamage NPC.TML.Hit.cs:215. */
    dmg *= tr_player_banner_offense_mul(sim, npc);
    def = def_base + def_flat;
    if (def < 0.0f)
        def = 0.0f;
    /* modifiers.ArmorPenetration += GetTotalArmorPenetration(damageType ??
     * Generic) Player.cs:17300; GetDamage NPC.TML.Hit.cs:222. */
    def = def - tr_player_total_armor_pen(sim, p, dc);
    if (def < 0.0f)
        def = 0.0f;
    dmg = dmg - def * 0.5f;
    if (dmg < 1.0f)
        dmg = 1.0f;
    /* (crit ? CritDamage : NonCritDamage).ApplyTo NPC.TML.Hit.cs 228:
     * CritDamage is x2. */
    if (crit)
        dmg *= 2.0f;
    dmg *= npc->taken_damage_multiplier;
    hit.source_damage = damage;
    if (hit.source_damage < 1)
        hit.source_damage = 1;
    hit.damage = tr_f32_to_i32(dmg);
    if (hit.damage < 1)
        hit.damage = 1;
    hit.crit = crit ? 1 : 0;
    hit.hit_direction = direction;
    hit.instant_kill = 0;
    hit.hide_combat_text = 0;
    kb_add = npc->on_fire2 ? 0.1f : 0.0f;
    if (npc->knock_back_resist == 0.0f)
        kb = 0.0f;
    else {
        kb = knockback * (1.0f + kb_add) * npc->knock_back_resist;
        if (kb < 0.0f)
            kb = 0.0f;
    }
    hit.knockback = kb;

    /* StrikeNPCDirect Player.cs 17311: OnHit(npc.Center) (Player.cs 4905,
     * OnHit_Inner 4914) runs before NPC.StrikeNPC. */
    if (player_on_hit_armed(p))
        TR_TRY(tr_player_melee_on_hit(sim, p, npc->position.x + (float)(npc->width / 2),
                                      npc->position.y + (float)(npc->height / 2), npc));
    rc = tr_npc_strike_npc_hit(sim, npc_slot, &hit, 0, 0, &dealt);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.cs 17321-17322: accDreamCatcher && !HideStrikeDamage ->
     * addDPS(dmg); the oracle's clock is pinned to calendar_date (strip
     * 0080 LuminiteTickClock). */
    rc = tr_player_melee_add_dps(sim, p, npc, (int32_t)dealt);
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
    /* Player.StatusFromNPC Player.cs:18624-18777. */
    int32_t t;
    int32_t num;
    int32_t num3;
    float num2;
    int rc;
    int expert;

    t = n->type;
    expert = expert_mode(sim);
    if (expert && ((t == 266 && tr_rng_next_max(&sim->main_rand, 3, TR_PLAYER_STATUS_SITE) == 0)
                   || t == 267)) {
        num = tr_rng_next_max(&sim->main_rand, 9, TR_PLAYER_STATUS_SITE);
        if (num == 2 || num == 4)
            num = tr_rng_next_max(&sim->main_rand, 9, TR_PLAYER_STATUS_SITE);
        num2 = (float)tr_rng_next_range(&sim->main_rand, 75, 150, TR_PLAYER_STATUS_SITE)
            * 0.01f;
        switch (num) {
        case 0:
            rc = add_buff(sim, p, 20, (int32_t)(60.0f * num2 * 3.5f));
            break;
        case 1:
            rc = add_buff(sim, p, 22, (int32_t)(60.0f * num2 * 2.0f));
            break;
        case 2:
            rc = add_buff(sim, p, 23, (int32_t)(60.0f * num2 * 0.5f));
            break;
        case 3:
            rc = add_buff(sim, p, 30, (int32_t)(60.0f * num2 * 5.0f));
            break;
        case 4:
            rc = add_buff(sim, p, 31, (int32_t)(60.0f * num2 * 1.0f));
            break;
        case 5:
            rc = add_buff(sim, p, 32, (int32_t)(60.0f * num2 * 3.5f));
            break;
        case 6:
            rc = add_buff(sim, p, 33, (int32_t)(60.0f * num2 * 7.5f));
            break;
        case 7:
            rc = add_buff(sim, p, 35, (int32_t)(60.0f * num2 * 1.0f));
            break;
        case 8:
            rc = add_buff(sim, p, 36, (int32_t)((double)(60.0f * num2) * 6.5));
            break;
        default:
            rc = TR_TICK_OK;
            break;
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 530 || t == 531) {
        rc = add_buff(sim, p, 70, tr_rng_next_range(&sim->main_rand, 240, 241,
                                                    TR_PLAYER_STATUS_SITE));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 159 || t == 158) {
        rc = add_buff(sim, p, 30, tr_rng_next_range(&sim->main_rand, 300, 600,
                                                    TR_PLAYER_STATUS_SITE));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 525) {
        rc = add_buff(sim, p, 39, 240);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 526) {
        rc = add_buff(sim, p, 69, 420);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 527) {
        rc = add_buff(sim, p, 31, 840);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (expert && (t == 49 || t == 93 || t == 51 || t == 152 || t == 634)
        && tr_rng_next_max(&sim->main_rand, 10, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 148, tr_rng_next_range(&sim->main_rand, 1800, 5400,
                                                     TR_PLAYER_STATUS_SITE));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (expert && t == 222) {
        rc = add_buff(sim, p, 20, tr_rng_next_range(&sim->main_rand, 60, 240,
                                                    TR_PLAYER_STATUS_SITE));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (expert && (t == 210 || t == 211)) {
        rc = add_buff(sim, p, 20, tr_rng_next_range(&sim->main_rand, 60, 180,
                                                    TR_PLAYER_STATUS_SITE));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (expert && t == 35) {
        rc = add_buff(sim, p, 30, tr_rng_next_range(&sim->main_rand, 180, 300,
                                                    TR_PLAYER_STATUS_SITE));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (expert && t == 36 && tr_rng_next_max(&sim->main_rand, 2, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 32, tr_rng_next_range(&sim->main_rand, 30, 60,
                                                    TR_PLAYER_STATUS_SITE));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t >= 269 && t <= 272) {
        if (tr_rng_next_max(&sim->main_rand, 3, TR_PLAYER_STATUS_SITE) == 0) {
            rc = add_buff(sim, p, 30, 600);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (tr_rng_next_max(&sim->main_rand, 3, TR_PLAYER_STATUS_SITE) == 0) {
            rc = add_buff(sim, p, 32, 300);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (t >= 273 && t <= 276
        && tr_rng_next_max(&sim->main_rand, 2, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 36, 600);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t >= 277 && t <= 280) {
        rc = add_buff(sim, p, 24, 600);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 371) {
        rc = add_buff(sim, p, 103, 60 * tr_rng_next_range(&sim->main_rand, 3, 8,
                                                          TR_PLAYER_STATUS_SITE));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 370 && expert) {
        /* Utils.SelectRandom(Main.rand, 0, 148, 30) Utils.cs:1441. */
        num = tr_rng_next_max(&sim->main_rand, 3, TR_PLAYER_STATUS_SITE);
        if (num == 0)
            num3 = 0;
        else if (num == 1)
            num3 = 148;
        else
            num3 = 30;
        if (num3 != 0) {
            rc = add_buff(sim, p, num3,
                          60 * tr_rng_next_range(&sim->main_rand, 3, 11,
                                                 TR_PLAYER_STATUS_SITE));
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (((t == 1 && n->net_id == -6) || t == 81 || t == 79 || t == 183 || t == 630)
        && tr_rng_next_max(&sim->main_rand, 4, TR_PLAYER_JUNGLE_DEBUFF_SITE) == 0) {
        rc = add_buff(sim, p, TR_PLAYER_BUFF_DARKNESS, 900);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if ((t == 23 || t == 25)
        && tr_rng_next_max(&sim->main_rand, 3, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 24, 420);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if ((t == 34 || t == 83 || t == 84 || t == 179 || t == 289)
        && tr_rng_next_max(&sim->main_rand, 3, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 23, 240);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if ((t == 104 || t == 102)
        && tr_rng_next_max(&sim->main_rand, 8, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 30, 2700);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 75 && tr_rng_next_max(&sim->main_rand, 10, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 35, 420);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if ((t == 163 || t == 238 || t == 236 || t == 237)
        && tr_rng_next_max(&sim->main_rand, 10, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 70, 240);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if ((t == 79 || t == 103 || t == 630)
        && tr_rng_next_max(&sim->main_rand, 5, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 35, 420);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if ((t == 75 || t == 78 || t == 82)
        && tr_rng_next_max(&sim->main_rand, 8, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 32, 900);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if ((t == 93 || t == 109 || t == 80)
        && tr_rng_next_max(&sim->main_rand, 14, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 31, 300);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t >= 305 && t <= 314
        && tr_rng_next_max(&sim->main_rand, 10, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 33, 3600);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 77 && tr_rng_next_max(&sim->main_rand, 6, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 36, 7200);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 112 && tr_rng_next_max(&sim->main_rand, 20, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 33, 18000);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 182 && tr_rng_next_max(&sim->main_rand, 25, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 33, 7200);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 141 && tr_rng_next_max(&sim->main_rand, 2, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 20, 600);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 147 && !p->frozen
        && tr_rng_next_max(&sim->main_rand, 12, TR_PLAYER_STATUS_SITE) == 0) {
        rc = add_buff(sim, p, 46, 600);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 150) {
        if (tr_rng_next_max(&sim->main_rand, 2, TR_PLAYER_STATUS_SITE) == 0) {
            rc = add_buff(sim, p, 46, 900);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (!p->frozen && tr_rng_next_max(&sim->main_rand, 35, TR_PLAYER_STATUS_SITE) == 0) {
            rc = add_buff(sim, p, 47, 60);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (!p->frozen && expert
                   && tr_rng_next_max(&sim->main_rand, 35, TR_PLAYER_STATUS_SITE) == 0) {
            rc = add_buff(sim, p, 47, 60);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (t == 184) {
        rc = add_buff(sim, p, 46, 1200);
        if (rc != TR_TICK_OK)
            return rc;
        if (!p->frozen && tr_rng_next_max(&sim->main_rand, 15, TR_PLAYER_STATUS_SITE) == 0) {
            rc = add_buff(sim, p, 47, 60);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (!p->frozen && expert
                   && tr_rng_next_max(&sim->main_rand, 25, TR_PLAYER_STATUS_SITE) == 0) {
            rc = add_buff(sim, p, 47, 60);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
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

static float s_hurt_incoming_mul = 1.0f;
/* HurtModifiers.SourceDamage multiplicative part (CombinedHooks.cs 193). */
static float s_hurt_source_mul = 1.0f;
/* Hurt(pvp: true) from BombsHurtPlayers (critters lane): immune 8,
 * Player.cs:31796, defense effectiveness 0.5. Reset after each call. */
static int s_hurt_pvp = 0;
static int32_t s_hurt_death_player = -1;

void tr_player_hurt_set_death_player(int32_t player_index)
{
    s_hurt_death_player = player_index;
}

void tr_player_hurt_set_pvp(int pvp)
{
    s_hurt_pvp = pvp;
}
static const tr_tick_npc_t *s_hurt_npc;
static int32_t s_hurt_proj_type = -1;

static int allow_shimmer_dodge(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                               int32_t cooldown_counter, int dodgeable)
{
    /* Player.AllowShimmerDodge Player.cs:31989. */
    int32_t type;

    if (!dodgeable)
        return 0;
    if (cooldown_counter == 1)
        return 0;
    if (!npc)
        return 1;
    type = npc->type;
    if (npc->active && (npc->boss || npc_invasion_group(type) != 0
                        || (type >= 0 && type < TR_NPC_SETS_COUNT
                            && tr_npc_sets_can_hit_past_shimmer(type))))
        return 0;
    (void)sim;
    return 1;
}

static int teammate_has_paladin(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* Player.TeammateHasPalidinShieldAndCanTakeDamage Player.cs:31698. */
    int32_t n;
    const tr_tick_player_t *o;

    for (n = 0; n < TR_TICK_CS_MAX_PLAYERS && n < TR_TICK_SIM_PLAYER_CAP; n++) {
        if (n == sim->world.my_player)
            continue;
        o = &sim->players[n];
        if (!o->active || o->dead || o->immune || !o->has_paladin_shield)
            continue;
        if (o->team != p->team || p->team == 0)
            continue;
        if ((float)o->stat_life > (float)o->stat_life_max2 * 0.25f)
            return 1;
    }
    return 0;
}

static void stop_vanity_actions(tr_tick_player_t *p)
{
    /* Player.StopVanityActions Player.cs:27064 (src/player/sitting.c). */
    tr_player_stop_vanity_actions(p);
}

static int shadow_dodge(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.ShadowDodge Player.cs:31304. */
    int32_t i;
    int32_t time;

    time = p->long_invince ? 120 : 80;
    set_immune_time_for_all_types(p, time);
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_time[i] > 0 && p->buff_type[i] == 59)
            tr_player_del_buff(p, i);
    }
    p->shadow_dodge_timer = 1800;
    return TR_TICK_OK;
}

static int consume_solar_flare(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.ConsumeSolarFlare Player.cs:47261 then OnHurt_Part2 31611. */
    int32_t i;
    int rc;

    if (!p->set_solar || p->solar_shields <= 0)
        return TR_TICK_OK;
    p->solar_shields--;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] >= 170 && p->buff_type[i] <= 172)
            tr_player_del_buff(p, i);
    }
    if (p->solar_shields > 0 && p->who_am_i == sim->world.my_player) {
        rc = add_buff_loud(sim, p, 170 + p->solar_shields - 1, 5);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->solar_counter = 0;
    if (p->who_am_i == sim->world.my_player)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Hurt setSolar NewProjectile 608 Player.cs:31625");
    return TR_TICK_OK;
}

static int beetle_on_hurt(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* OnHurt_Part2 beetleDefense Player.cs:31631. */
    int32_t i;
    int rc;

    if (!p->beetle_defense || p->beetle_orbs <= 0)
        return TR_TICK_OK;
    p->beetle_orbs--;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] >= 95 && p->buff_type[i] <= 97)
            tr_player_del_buff(p, i);
    }
    if (p->beetle_orbs > 0) {
        rc = add_buff_loud(sim, p, 95 + p->beetle_orbs - 1, 5);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->beetle_counter = 0.0f;
    return TR_TICK_OK;
}

static void apply_item_source_stats(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                    int32_t slot, int32_t item_type)
{
    /* EntitySource_ItemUse_OnHurt: ApplyStatsFromSource item branch
     * (Projectile.TML.cs 126-137). */
    tr_tick_item_t it;

    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return;
    memset(&it, 0, sizeof(it));
    it.type = item_type;
    it.crit = tr_item_defaults_crit((uint32_t)item_type);
    sim->projectiles[slot].crit += tr_player_weapon_crit(sim, p, &it);
    it.armor_penetration = tr_item_defaults_armor_penetration((uint32_t)item_type);
    sim->projectiles[slot].armor_penetration += tr_player_weapon_armor_pen(sim, p, &it);
    if (tr_item_defaults_damage((uint32_t)item_type) >= 0)
        sim->projectiles[slot].original_damage = tr_item_defaults_damage((uint32_t)item_type);
    /* Projectile.TML.cs 136-137. */
    sim->proj_original_crit[slot] += it.crit;
    sim->proj_original_armor_pen[slot] += it.armor_penetration;
}

static int star_cloak_stars(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t w)
{
    /* Player.Hurt starCloakItem Player.cs:31826-31862. */
    int32_t k;
    int rc;

    for (k = 0; k < 3; k++) {
        float x = p->position.x + (float)tr_rng_next_range(&sim->main_rand, -400, 400, 31828u);
        float y = p->position.y - (float)tr_rng_next_range(&sim->main_rand, 500, 800, 31829u);
        float num16 = p->position.x + (float)(p->width / 2) - x;
        float num17 = p->position.y + (float)(p->height / 2) - y;
        float num18;
        int32_t type = 726;
        int32_t item = sim->player_star_cloak_item[w];
        int32_t num19 = 75;
        int32_t slot = -1;

        num16 += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 31833u);
        num18 = (float)sqrt((double)(num16 * num16 + num17 * num17));
        num18 = 23.0f / num18;
        num16 *= num18;
        num17 *= num18;
        if (sim->player_star_cloak_override[w][0] > 0) {
            item = sim->player_star_cloak_override[w][0];
            type = 725;
        }
        if (sim->player_star_cloak_override[w][1] > 0) {
            item = sim->player_star_cloak_override[w][1];
            type = 724;
        }
        if (sim->player_star_cloak_override[w][2] > 0) {
            item = sim->player_star_cloak_override[w][2];
            type = 723;
        }
        if (sim->world.override_for_master_mode)
            num19 *= 3;
        else if (sim->world.override_for_expert_mode || sim->world.get_good_world)
            num19 *= 2;
        rc = tr_projectile_new(sim, x, y, num16, num17, type, num19, 5.0f, p->who_am_i, 0.0f,
                               p->position.y, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        apply_item_source_stats(sim, p, slot, item);
    }
    return TR_TICK_OK;
}

static int honey_comb_bees(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t item_type)
{
    /* Player.Hurt honeyCombItem Player.cs:31865-31892: bees, then Honey. */
    int32_t num20 = 1;
    float num21;
    int32_t i;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, 3, 31867u) == 0)
        num20++;
    if (tr_rng_next_max(&sim->main_rand, 3, 31870u) == 0)
        num20++;
    if (p->strong_bees && tr_rng_next_max(&sim->main_rand, 3, 31873u) == 0)
        num20++;
    num21 = p->strong_bees ? 18.0f : 13.0f;
    if (sim->world.override_for_master_mode)
        num21 *= 2.0f;
    else if (sim->world.override_for_expert_mode || sim->world.get_good_world)
        num21 *= 1.5f;
    for (i = 0; i < num20; i++) {
        float sx = (float)tr_rng_next_range(&sim->main_rand, -35, 36, 31887u) * 0.02f;
        float sy = (float)tr_rng_next_range(&sim->main_rand, -35, 36, 31888u) * 0.02f;
        int32_t type;
        int32_t dmg;
        float kb;
        int32_t slot = -1;

        /* beeType / beeDamage / beeKB Player.cs 10131-10155. */
        if (p->strong_bees && tr_rng_next_max(&sim->main_rand, 2, 10133u) == 0) {
            p->make_strong_bee = 1;
            type = 566;
        } else {
            p->make_strong_bee = 0;
            type = 181;
        }
        if (p->make_strong_bee)
            dmg = (int32_t)num21 + tr_rng_next_range(&sim->main_rand, 1, 4, 10145u);
        else
            dmg = (int32_t)num21 + tr_rng_next_max(&sim->main_rand, 2, 10147u);
        kb = p->make_strong_bee ? 0.5f + 0.0f * 1.1f : 0.0f;
        rc = tr_projectile_new(sim, p->position.x, p->position.y, sx, sy, type, dmg, kb,
                               sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        apply_item_source_stats(sim, p, slot, item_type);
    }
    return add_buff(sim, p, 48, 300);
}

int tr_player_hurt_on_hurt_accessories(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       int32_t cooldown_counter)
{
    /* starCloakItem / honeyCombItem Player.cs:31825-31893 (equipped item
     * types in sim, src/player/equips.c). */
    int32_t w = p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1);

    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    if (sim->player_star_cloak_item[w] > 0 && (cooldown_counter == -1 || cooldown_counter == 1)) {
        int rc = star_cloak_stars(sim, p, w);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->player_honey_comb_item[w] > 0)
        return honey_comb_bees(sim, p, sim->player_honey_comb_item[w]);
    return TR_TICK_OK;
}

int tr_player_hurt(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t damage,
                   int32_t hit_direction, int32_t cooldown_counter, int dodgeable,
                   double *damage_out)
{
    /* Player.Hurt Player.cs:31431 then Hurt(HurtInfo) Player.cs:31761.
     * Owner: player-hurt-modifiers. Touch tiles call this copy.
     * statDefense / DefenseEffectiveness: src/player/defense.c. */
    int flag;
    int flag2;
    int i;
    float knockback;
    float info_knockback;
    float final_mul;
    float incoming;
    float applied;
    int32_t source_damage;
    int32_t info_damage;
    double num2;
    int32_t immune_time;
    int rc;
    int solar_rc;

    if (damage_out)
        *damage_out = 0.0;

    if (p->shimmering
        && allow_shimmer_dodge(sim, s_hurt_npc, cooldown_counter, dodgeable))
        return TR_TICK_OK;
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
        final_mul *= 0.8f;
    if (p->beetle_defense && p->beetle_orbs > 0)
        final_mul *= 1.0f - 0.15f * (float)p->beetle_orbs;
    if (p->defended_by_paladin && p->who_am_i == sim->world.my_player
        && teammate_has_paladin(sim, p))
        final_mul *= 0.75f;

    /* CombinedHooks.ModifyHitByNPC IncomingDamageMultiplier CombinedHooks.cs:310. */
    incoming = s_hurt_incoming_mul;
    if (incoming <= 0.0f)
        incoming = 1.0f;

    /* ToHurtInfo(Damage, statDefense, pvp ? 0.5f : DefenseEffectiveness)
     * Player.cs:31487, GetDamage Player.TML.Hurt.cs:136: incoming, minus
     * defense * effectiveness (no armor penetration), at least 1, then
     * FinalDamage. */
    /* HurtInfo.SourceDamage = (int)SourceDamage.ApplyTo(damage). */
    source_damage = (int32_t)((float)damage * s_hurt_source_mul);
    if (source_damage < 1)
        source_damage = 1;
    {
        float def = (float)tr_player_stat_defense(sim, p);
        float eff = s_hurt_pvp ? 0.5f : tr_player_defense_effectiveness(sim, p);
        float pen = def * 0.0f + 0.0f;
        def = def - pen > 0.0f ? def - pen : 0.0f;
        applied = (float)damage * s_hurt_source_mul * incoming;
        applied = applied - def * eff;
        if (applied < 1.0f)
            applied = 1.0f;
    }
    applied = applied * final_mul;
    info_damage = (int32_t)applied;
    if (info_damage < 1)
        info_damage = 1;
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
        if (p->who_am_i == sim->world.my_player && p->shadow_dodge) {
            rc = shadow_dodge(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
            if (damage_out)
                *damage_out = 0.0;
            return TR_TICK_OK;
        }
        /* brainOfConfusionItem is an unbound entity reference and restores
         * null. Player.cs:31496. */
    }

    /* OnHurt_Part1 Player.cs:31517. */
    if (p->who_am_i == sim->world.my_player && p->panic) {
        rc = add_buff(sim, p, TR_PLAYER_BUFF_PANIC, 480);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->who_am_i == sim->world.my_player && p->set_squire_t2) {
        rc = add_buff(sim, p, TR_PLAYER_BUFF_BALLISTA, 300);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->stealth = 1.0f;
    if (p->who_am_i == sim->world.my_player && p->has_football) {
        /* Player.cs 31545-31553: every Football (4743) in the 59 slots is
         * dropped as projectile 861 (GetProjectileSource_Misc, no item
         * stats) and the slot is SetDefaults()'d. */
        for (i = 0; i < TR_PLAYER_INVENTORY; i++) {
            if (p->inventory[i].stack > 0
                && p->inventory[i].type == TR_PLAYER_FOOTBALL_ITEM) {
                tr_tick_item_t *it = &p->inventory[i];
                int32_t keep_w;
                int32_t keep_h;
                int32_t pslot;

                if (i == 58)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED Hurt hasFootball mouseItem Player.cs:31551");
                rc = tr_projectile_new(sim, p->position.x + (float)(p->width / 2),
                                       p->position.y + (float)(p->height / 2),
                                       (float)(-hit_direction * 4), -6.0f, 861, 0, 0.0f,
                                       p->who_am_i, 0.0f, 1.0f, 0.0f, &pslot);
                if (rc != TR_TICK_OK)
                    return rc;
                /* Item.SetDefaults() on an existing Item (Item.cs 48324):
                 * ResetStats keeps width and height; netMode 0 reserves for
                 * myPlayer. */
                keep_w = it->width;
                keep_h = it->height;
                (void)tr_item_set_defaults(it, 0);
                it->width = keep_w;
                it->height = keep_h;
                it->player_index_the_item_is_reserved_for = sim->world.my_player;
            }
        }
    }
    /* Player.cs 31556-31561: a held Jousting Lance (4788-4790) drops
     * every owned lance projectile 877-879 with active = false (no Kill). */
    if (p->selected_item >= 0 && p->selected_item < TR_PLAYER_INVENTORY
        && (p->inventory[p->selected_item].type == 4790
            || p->inventory[p->selected_item].type == 4788
            || p->inventory[p->selected_item].type == 4789)) {
        for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
            tr_tick_projectile_t *lp = &sim->projectiles[i];

            if (lp->active && lp->owner == p->who_am_i
                && (lp->type == 879 || lp->type == 877 || lp->type == 878))
                lp->active = 0;
        }
    }
    /* InterruptChannelOnHurt / StopAnimationOnHurt are tMod item flags
     * default false and are not bound. Vanilla items skip both bodies. */
    if (p->invis) {
        for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
            if (p->buff_type[i] == TR_PLAYER_INVIS_BUFF)
                tr_player_del_buff(p, i);
        }
    }

    /* OnHurt_Part2 Player.cs:31599. */
    solar_rc = consume_solar_flare(sim, p);
    if (solar_rc != TR_TICK_OK)
        return solar_rc;
    rc = beetle_on_hurt(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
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
        if (s_hurt_pvp)
            immune_time = 8;
        else if (p->long_invince)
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

    /* Player.cs:31818. SourceProjectileType from ByProjectile. */
    if (s_hurt_proj_type >= 0 && s_hurt_proj_type < TR_PROJ_SETS_COUNT
        && tr_proj_sets_dismounts_players_on_hit(s_hurt_proj_type)) {
        rc = tr_mount_dismount(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }

    rc = tr_player_hurt_on_hurt_accessories(sim, p, cooldown_counter);
    if (rc != TR_TICK_OK)
        return rc;

    /* StopVanityActions Player.cs:27064. */
    stop_vanity_actions(p);

    if (info_knockback != 0.0f && hit_direction != 0
        && (!p->mount.active || !tr_mount_is_cart(p->mount.type))) {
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
        if (p->who_am_i == sim->world.my_player) {
            /* Player.KillMe(damageSource, num2, hitDirection, pvp)
             * Player.cs:31972. death.c owns the body. */
            rc = tr_player_kill_me(sim, p->who_am_i, hit_direction);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (damage_out)
        *damage_out = num2;
    return TR_TICK_OK;
}

int tr_player_hurt_from_projectile(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   const tr_tick_projectile_t *proj, int32_t damage,
                                   int32_t hit_direction, int32_t cooldown_counter,
                                   int dodgeable, double *damage_out)
{
    int rc;

    /* Player.Hurt(PlayerDeathReason.ByProjectile) Player.cs:31428. The
     * causing projectile makes PlayerLoader.ModifyHurt (PlayerLoader.cs:494)
     * run CombinedHooks.ModifyHitByProjectile (CombinedHooks.cs:176-195):
     * banner defense, resistCold, then SourceDamage *= EnemyDamageMultiplier.
     * proj->type is SourceProjectileType for DismountsPlayersOnHit. */
    s_hurt_incoming_mul = 1.0f;
    if (proj->active) {
        int32_t pt = proj->type;

        s_hurt_incoming_mul *= banner_defense_mul(sim, proj->banner_id_to_respond_to);
        if (p->resist_cold && proj->cold_damage)
            s_hurt_incoming_mul *= 0.7f;
        /* SourceDamage *= Main.GameModeInfo.EnemyDamageMultiplier
         * (CombinedHooks.cs 184-194): 1 normal, 2 expert, 3 master
         * (GameModeData.cs 16-35); getGoodWorld does not change it. */
        if (!proj->reflected
            && !(pt >= 0 && pt < TR_PROJ_SETS_COUNT
                 && tr_proj_sets_player_hurt_damage_ignores_difficulty_scaling(pt))) {
            int32_t gm = tr_main_game_mode(sim);
            if (gm == 3) {
                s_hurt_incoming_mul = 1.0f;
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED journey DifficultySliderPower CombinedHooks.cs:186");
            }
            s_hurt_source_mul = gm == 1 ? 2.0f : gm == 2 ? 3.0f : 1.0f;
        }
    }
    s_hurt_proj_type = proj->type;
    sim->death_proj_plus1 = proj->type + 1;
    sim->death_proj_player_plus1 = s_hurt_death_player + 1;
    rc = tr_player_hurt(sim, p, damage, hit_direction, cooldown_counter, dodgeable,
                        damage_out);
    sim->death_proj_plus1 = 0;
    sim->death_proj_player_plus1 = 0;
    s_hurt_death_player = -1;
    s_hurt_proj_type = -1;
    s_hurt_incoming_mul = 1.0f;
    s_hurt_source_mul = 1.0f;
    return rc;
}

int tr_player_hurt_from_npc(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_tick_npc_t *n,
                            int32_t damage, int32_t hit_direction, int32_t cooldown_counter,
                            int dodgeable, double *damage_out)
{
    int rc;

    /* Player.Hurt(PlayerDeathReason.ByNPC) Player.cs:31428; ModifyHurt runs
     * CombinedHooks.ModifyHitByNPC (CombinedHooks.cs:304): banner defense,
     * then resistCold. */
    s_hurt_incoming_mul = banner_defense_mul(sim, npc_to_banner(npc_banner_id(n)));
    if (p->resist_cold && n->cold_damage)
        s_hurt_incoming_mul *= 0.7f;
    s_hurt_npc = n;
    sim->death_npc_plus1 = (int32_t)(n - sim->npcs) + 1;
    rc = tr_player_hurt(sim, p, damage, hit_direction, cooldown_counter, dodgeable,
                        damage_out);
    sim->death_npc_plus1 = 0;
    s_hurt_incoming_mul = 1.0f;
    s_hurt_npc = NULL;
    return rc;
}

static int is_damage_dodgeable(tr_tick_sim_t *sim, const tr_tick_npc_t *n)
{
    /* NPC.IsDamageDodgeable NPC.cs:60074. */
    switch (n->type) {
    case 21:
    case 68:
        return n->ai[1] != 2.0f;
    case 636:
        return sim->world.day_time ? 0 : 1;
    default:
        return 1;
    }
}

static void give_immune_time(tr_tick_player_t *p, int32_t time)
{
    /* Player.GiveImmuneTimeForCollisionAttack Player.cs:17344. */
    if (p->time_since_last_immune_get <= 20)
        p->immune_strikes++;
    else
        p->immune_strikes = 1;
    p->time_since_last_immune_get = 0;
    if (p->immune_strikes < 3 && (!p->immune || p->immune_time <= time)) {
        p->immune = 1;
        p->immune_no_blink = 1;
        p->immune_time = time;
    }
}

static int get_melee_collision_data(const tr_tick_npc_t *n, int32_t px, int32_t py,
                                    int32_t pw, int32_t ph, int32_t *special,
                                    float *damage_mul, int32_t *nx, int32_t *ny,
                                    int32_t *nwidth, int32_t *nheight)
{
    /* NPC.GetMeleeCollisionData NPC.cs:77822-77979. */
    int32_t type = n->type;
    int32_t extra;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t cx;
    int32_t cy;
    int y;
    int flag;

    if ((type >= 430 && type <= 436) || type == 591) {
        if (n->ai[2] > 5.0f) {
            extra = 34;
            if (n->sprite_direction < 0)
                *nx -= extra;
            *nwidth += extra;
            *damage_mul *= 1.25f;
        }
        return TR_TICK_OK;
    }
    if (type >= 494 && type <= 495) {
        if (n->ai[2] > 5.0f) {
            extra = 18;
            if (n->sprite_direction < 0)
                *nx -= extra;
            *nwidth += extra;
            *damage_mul *= 1.25f;
        }
        return TR_TICK_OK;
    }
    if (type == 460) {
        rw = 30;
        rh = 14;
        rx = tr_f32_to_i32(n->position.x + (float)(n->width / 2));
        if (n->direction < 0)
            rx -= rw;
        ry = tr_f32_to_i32(n->position.y) + n->height - 20;
        if (rect_intersects(px, py, pw, ph, rx, ry, rw, rh)) {
            *nx = rx;
            *ny = ry;
            *nwidth = rw;
            *nheight = rh;
            *damage_mul *= 1.35f;
        }
        return TR_TICK_OK;
    }
    if (type == 417 && n->ai[0] == 6.0f && n->ai[3] > 0.0f && n->ai[3] < 4.0f) {
        cx = tr_f32_to_i32(n->position.x + (float)n->width * 0.5f);
        cy = tr_f32_to_i32(n->position.y + (float)n->height * 0.5f);
        rx = cx - 50;
        ry = cy - 50;
        rw = 100;
        rh = 100;
        if (rect_intersects(px, py, pw, ph, rx, ry, rw, rh)) {
            *nx = rx;
            *ny = ry;
            *nwidth = rw;
            *nheight = rh;
            *damage_mul *= 1.35f;
        }
        return TR_TICK_OK;
    }
    if (type == 466) {
        rw = 30;
        rh = 8;
        rx = tr_f32_to_i32(n->position.x + (float)(n->width / 2));
        if (n->direction < 0)
            rx -= rw;
        ry = tr_f32_to_i32(n->position.y) + n->height - 32;
        if (rect_intersects(px, py, pw, ph, rx, ry, rw, rh)) {
            *nx = rx;
            *ny = ry;
            *nwidth = rw;
            *nheight = rh;
            *damage_mul *= 1.75f;
        }
        return TR_TICK_OK;
    }
    if (type == 576 || type == 577) {
        y = n->frame.y;
        extra = 0;
        rh = 8;
        rw = 30;
        flag = 1;
        switch (y) {
        case 15:
            *special = 2;
            rw = 120;
            rh = 30;
            extra = 24;
            break;
        case 16:
            *special = 2;
            rw = 120;
            rh = 60;
            extra = 0;
            break;
        case 17:
            *special = 2;
            rw = 100;
            rh = 90;
            extra = 0;
            break;
        case 18:
            *special = 2;
            rw = 100;
            rh = 50;
            extra = 10;
            break;
        default:
            flag = 0;
            break;
        }
        if (flag) {
            int32_t num3 = 0;
            int32_t num4 = extra;

            if (y == 16)
                num3 = 10;
            if (y == 17)
                num3 = 50;
            if (y == 18) {
                num3 = 90;
                num4 = 10;
            }
            if (y == 15)
                num3 = 0;
            rx = tr_f32_to_i32(n->position.x + (float)n->width * 0.5f)
                - num3 * n->direction;
            if (n->direction < 0)
                rx -= rw;
            ry = tr_f32_to_i32(n->position.y + (float)n->height * 0.5f) - rh + num4;
            if (rect_intersects(px, py, pw, ph, rx, ry, rw, rh)) {
                *nx = rx;
                *ny = ry;
                *nwidth = rw;
                *nheight = rh;
                *damage_mul *= 1.75f;
            }
        }
        return TR_TICK_OK;
    }
    if ((type == 552 || type == 553 || type == 554) && n->ai[0] > 0.0f
        && n->ai[0] < 24.0f) {
        rw = 34;
        rh = 14;
        rx = tr_f32_to_i32(n->position.x + (float)(n->width / 2));
        if (n->direction < 0)
            rx -= rw;
        ry = tr_f32_to_i32(n->position.y) + n->height - 20;
        if (rect_intersects(px, py, pw, ph, rx, ry, rw, rh)) {
            *nx = rx;
            *ny = ry;
            *nwidth = rw;
            *nheight = rh;
            *damage_mul *= 1.35f;
        }
        return TR_TICK_OK;
    }
    if (type == 668) {
        *nheight -= 80;
        y = n->frame.y;
        flag = 1;
        extra = 0;
        rw = 30;
        rh = 8;
        if (y == 15) {
            rw = 64;
            rh = 180;
            extra = 80;
            if (n->ai[0] == 4.0f)
                flag = 0;
        } else {
            flag = 0;
        }
        if (flag) {
            int32_t num5 = -42;

            rx = tr_f32_to_i32(n->position.x + (float)n->width * 0.5f)
                - num5 * n->direction;
            if (n->direction < 0)
                rx -= rw;
            ry = tr_f32_to_i32(n->position.y + (float)n->height * 0.5f) - rh + extra;
            if (rect_intersects(px, py, pw, ph, rx, ry, rw, rh)) {
                *nx = rx;
                *ny = ry;
                *nwidth = rw;
                *nheight = rh;
            }
        }
        return TR_TICK_OK;
    }
    (void)special;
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
    int32_t num6;
    int32_t px;
    int32_t py;
    int32_t nx;
    int32_t ny;
    int32_t nwidth;
    int32_t nheight;
    int32_t banner;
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
            special = 1;
            break;
        case 636:
            special = 1;
            if (n->ai[0] == 0.0f || n->ai[0] == 10.0f)
                continue;
            break;
        default:
            break;
        }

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
        rc = get_melee_collision_data(n, px, py, p->width, p->height, &special,
                                      &damage_mul, &nx, &ny, &nwidth, &nheight);
        if (rc != TR_TICK_OK) {
            n->position.x -= n->net_offset.x;
            n->position.y -= n->net_offset.y;
            return rc;
        }

        if (rect_intersects(px, py, p->width, p->height, nx, ny, nwidth, nheight)) {
            if (p->npc_type_no_aggro[n->type])
                continue;

            flag = 1;
            flag2 = 0;
            parry = can_parry_against(p, px, py, nx, ny, nwidth, nheight, n->velocity);
            num2 = p->thorns;
            knockback = 10.0f;
            if (p->turtle_thorns)
                num2 = 2.0f;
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

            num4 = tr_main_damage_var(sim, (float)n->damage * damage_mul,
                                      0.0f - p->luck, TR_PLAYER_HURT_KNOCKBACK_SITE);

            flag3 = p->immune ? 0 : 1;
            if (special >= 0)
                flag3 = p->hurt_cooldowns[special] == 0 ? 1 : 0;

            if (p->who_am_i == sim->world.my_player && num2 > 0.0f && flag3
                && !n->dont_take_damage) {
                num6 = (int32_t)((float)num4 * num2);
                if (num6 > 1000)
                    num6 = 1000;
                rc = apply_damage_to_npc(sim, p, n, i, num6, knockback, -hit_dir);
                if (rc != TR_TICK_OK)
                    return rc;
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

            /* CombinedHooks.ModifyHitByNPC CombinedHooks.cs:304:
             * ApplyBannerDefenseBuff (Player.cs:17261), then resistCold. */
            s_hurt_incoming_mul = 1.0f;
            banner = npc_to_banner(npc_banner_id(n));
            s_hurt_incoming_mul *= banner_defense_mul(sim, banner);
            if (p->resist_cold && n->cold_damage)
                s_hurt_incoming_mul *= 0.7f;
            s_hurt_npc = n;

            dodgeable = is_damage_dodgeable(sim, n);

            if (flag) {
                /* PlayerDeathReason.ByNPC Player.cs:25300. */
                sim->death_npc_plus1 = (int32_t)(n - sim->npcs) + 1;
                rc = tr_player_hurt(sim, p, num4, hit_dir, special, dodgeable, &hurt);
                sim->death_npc_plus1 = 0;
                s_hurt_incoming_mul = 1.0f;
                s_hurt_npc = NULL;
                if (rc != TR_TICK_OK)
                    return rc;
                if (hurt > 0.0 && !p->dead && !flag2) {
                    rc = status_from_npc(sim, p, n);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else {
                s_hurt_incoming_mul = 1.0f;
                s_hurt_npc = NULL;
            }
            if (parry) {
                give_immune_time(p, p->long_invince ? 60 : 30);
                rc = add_buff_loud(sim, p, TR_PLAYER_BUFF_PARRY, 300);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }

        n->position.x -= n->net_offset.x;
        n->position.y -= n->net_offset.y;
    }
    return TR_TICK_OK;
}

void tr_player_hurt_sim_reset(void)
{
    /* Per-load state (tr_player_sim_reset): the per-call Hurt modifiers. */
    s_hurt_incoming_mul = 1.0f;
    s_hurt_source_mul = 1.0f;
    s_hurt_pvp = 0;
    s_hurt_death_player = -1;
    s_hurt_npc = NULL;
    s_hurt_proj_type = -1;
}
