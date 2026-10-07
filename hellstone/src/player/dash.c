/* Player.DashMovement and Player.Update double-tap timers.
 * Oracle: Player.cs:17777 DashMovement, 18119 DoCommonDashHandle,
 * 20728-20772 doubleTapCardinalTimer, 12386-12397 dashType from
 * ApplyEquipFunctional (Tabi 977 / Shield of Cthulhu 3097 / Master Ninja
 * Gear 984). Solar dashType 3 is UpdateArmorSets Player.cs:13725. Crystal
 * Ninja dashType 5 is Player.cs:13646. Isolated because phase player still
 * aborts in UpdateBiomes (Player.cs:14188). Dust.NewDust screen-culls under
 * netMode 0 (Dust.cs:158) unless main.screen_on_player; then live slots fill.
 * ChildSafety.Disabled defaults true so gore is not rewritten (ChildSafety.cs:22).
 * StrikeNPC / OnHit / addDPS route to combat.c and melee_hit.c.
 */

#include "terraria/player/player.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/player/melee_hit.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum {
    TR_DASH_DUST_DUMMY = 6000,
    TR_DASH_PLAYER_BUFF_CAP = 44
};

void tr_player_apply_dash_item(tr_tick_player_t *p, int32_t item_type)
{
    /* Player.ApplyEquipFunctional Player.cs:12386-12397. */
    if (!p)
        return;
    if (item_type == 977)
        p->dash_type = 1;
    if (item_type == 3097)
        p->dash_type = 2;
    if (item_type == 984) {
        p->black_belt = 1;
        p->dash_type = 1;
        p->spiked_boots = 2;
    }
}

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
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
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

static tr_ck_value_t *collections_array(tr_tick_sim_t *sim, const char *name)
{
    int sec;
    tr_ck_value_t *arr;

    if (!sim || !sim->ck || !name)
        return NULL;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return NULL;
    arr = ck_named(&sim->ck->bin_section[sec], name);
    if (!arr)
        return NULL;
    if (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        return NULL;
    return arr;
}

static int dust_offscreen(const tr_tick_sim_t *sim, float px, float py)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    /* Dust.NewDust. Dust.cs:145-165. */
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return 1;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(px);
    vy = tr_f32_to_i32(py);
    return !rect_intersects(rx, ry, rw, rh, vx, vy, 10, 10);
}

static tr_ck_value_t *dust_slot(tr_tick_sim_t *sim, int32_t index)
{
    tr_ck_value_t *dusts;

    dusts = collections_array(sim, "Main.dust");
    if (!dusts || !dusts->u.seq.items)
        return NULL;
    if (index < 0 || index >= dusts->n)
        return NULL;
    return &dusts->u.seq.items[index];
}

static int dust_mul_vec2(tr_ck_value_t *slot, const char *name, float scale)
{
    tr_ck_value_t *f;

    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x *= scale;
    f->u.vec2.y *= scale;
    return 0;
}

static int dust_add_pos(tr_ck_value_t *slot, float dx, float dy)
{
    tr_ck_value_t *f;

    f = ck_obj_field(slot, "position");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x += dx;
    f->u.vec2.y += dy;
    return 0;
}

static int dust_mul_scale(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *f;

    f = ck_obj_field(slot, "scale");
    if (!f)
        return -1;
    if (f->kind == TR_CK_KIND_F32)
        f->u.f32 *= scale;
    else if (f->kind == TR_CK_KIND_F64)
        f->u.f64 *= (double)scale;
    else
        return -1;
    return 0;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;

    f = ck_obj_field(slot, name);
    if (!f)
        return -1;
    if (f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
    else if (f->kind == TR_CK_KIND_F64)
        f->u.f64 = (double)v;
    else
        return -1;
    return 0;
}

static int dust_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f;

    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1 : 0;
    return 0;
}

static int dust_set_i32(tr_ck_value_t *slot, const char *name, int32_t v)
{
    tr_ck_value_t *f;

    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int dust_set_rect(tr_ck_value_t *slot, const char *name, int32_t x,
                         int32_t y, int32_t w, int32_t h)
{
    tr_ck_value_t *f;

    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_RECT)
        return -1;
    f->u.rect.x = x;
    f->u.rect.y = y;
    f->u.rect.w = w;
    f->u.rect.h = h;
    return 0;
}

static int dust_set_color(tr_ck_value_t *slot, uint8_t r, uint8_t g, uint8_t b,
                          uint8_t a)
{
    tr_ck_value_t *f;

    f = ck_obj_field(slot, "color");
    if (!f || f->kind != TR_CK_KIND_COLOR)
        return -1;
    f->u.color.r = r;
    f->u.color.g = g;
    f->u.color.b = b;
    f->u.color.a = a;
    return 0;
}

static int dust_is_active(tr_ck_value_t *obj)
{
    tr_ck_value_t *f = ck_obj_field(obj, "active");

    return f && f->kind == TR_CK_KIND_BOOL && f->b;
}

static int dust_fill_slot(tr_tick_sim_t *sim, tr_ck_value_t *dust, int32_t index,
                          float px, float py, int32_t width, int32_t height,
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
    tr_ck_value_t *vel;
    tr_ck_value_t *scf;

    if (num2 < 5)
        num2 = 5;
    if (num3 < 5)
        num3 = 5;
    dust_set_f32(dust, "fadeIn", 0.0f);
    dust_set_bool(dust, "active", 1);
    dust_set_i32(dust, "type", type);
    dust_set_bool(dust, "noGravity", 0);
    dust_set_color(dust, 0, 0, 0, 0);
    dust_set_i32(dust, "alpha", alpha);
    fx = tr_rng_next_max(&sim->main_rand, num2 - 4, 212u);
    fy = tr_rng_next_max(&sim->main_rand, num3 - 4, 213u);
    {
        tr_ck_value_t *pos = ck_obj_field(dust, "position");

        if (!pos || pos->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "UNIMPLEMENTED Dust.position Dust.cs:212");
        pos->u.vec2.x = px + (float)fx + 4.0f;
        pos->u.vec2.y = py + (float)fy + 4.0f;
    }
    vx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 214u) * 0.1f + speed_x;
    vy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 215u) * 0.1f + speed_y;
    vel = ck_obj_field(dust, "velocity");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "UNIMPLEMENTED Dust.velocity Dust.cs:214");
    vel->u.vec2.x = vx;
    vel->u.vec2.y = vy;
    fy = 10 * tr_rng_next_max(&sim->main_rand, 3, 217u);
    fx = 10 * type;
    num4 = type;
    while (num4 >= 100) {
        num4 -= 100;
        fx -= 1000;
        fy += 30;
    }
    dust_set_rect(dust, "frame", fx, fy, 8, 8);
    dust_set_bool(dust, "noLightEmittence", 0);
    dust_set_f32(dust, "rotation", 0.0f);
    sc = 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 231u) * 0.01f;
    sc *= scale;
    dust_set_f32(dust, "scale", sc);
    dust_set_bool(dust, "noLight", 0);
    dust_set_bool(dust, "firstFrame", 1);
    dust_set_i32(dust, "dustIndex", index);
    if (type == 228 || type == 279 || type == 269 || type == 135 || type == 6
        || type == 242 || type == 75 || type == 169 || type == 29
        || (type >= 59 && type <= 65) || type == 158 || type == 293 || type == 294
        || type == 295 || type == 296 || type == 297 || type == 298 || type == 302
        || type == 307 || type == 310) {
        vy = (float)tr_rng_next_range(&sim->main_rand, -10, 6, 237u) * 0.1f;
        vel = ck_obj_field(dust, "velocity");
        scf = ck_obj_field(dust, "scale");
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.3f;
            vel->u.vec2.y = vy;
        }
        if (scf && scf->kind == TR_CK_KIND_F32)
            scf->u.f32 *= 0.7f;
    }
    if (type == 127 || type == 187) {
        vel = ck_obj_field(dust, "velocity");
        scf = ck_obj_field(dust, "scale");
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.3f;
            vel->u.vec2.y *= 0.3f;
        }
        if (scf && scf->kind == TR_CK_KIND_F32)
            scf->u.f32 *= 0.7f;
    }
    if (type == 308) {
        vel = ck_obj_field(dust, "velocity");
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 33 || type == 52 || type == 266 || (type >= 98 && type <= 105)) {
        vel = ck_obj_field(dust, "velocity");
        dust_set_i32(dust, "alpha", 170);
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 41) {
        vel = ck_obj_field(dust, "velocity");
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x = 0.0f;
            vel->u.vec2.y = 0.0f;
        }
    }
    if (type == 80)
        dust_set_i32(dust, "alpha", 50);
    if (type == 34 || type == 35 || type == 152)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Dust.NewDust type %d WetCollision Dust.cs:265",
                                (int)type);
    return TR_TICK_OK;
}

static int new_dust(tr_tick_sim_t *sim, float px, float py, int32_t width,
                    int32_t height, int32_t type, float speed_x, float speed_y,
                    int32_t alpha, float scale, int32_t *out_index)
{
    /* Dust.NewDust Dust.cs:144-273. */
    int32_t i;
    int32_t maxd;
    tr_ck_value_t *dust;
    int rc;

    if (out_index)
        *out_index = TR_DASH_DUST_DUMMY;
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (dust_offscreen(sim, px, py))
        return TR_TICK_OK;
    maxd = sim->world.max_dust_to_draw;
    for (i = 0; i < TR_DASH_DUST_DUMMY; i++) {
        dust = dust_slot(sim, i);
        if (!dust)
            break;
        if (dust_is_active(dust))
            continue;
        if (maxd > 0 && (double)i > (double)maxd * 0.9) {
            if (tr_rng_next_max(&sim->main_rand, 4, 174u) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.8) {
            if (tr_rng_next_max(&sim->main_rand, 3, 178u) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.7) {
            if (tr_rng_next_max(&sim->main_rand, 2, 182u) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.6) {
            if (tr_rng_next_max(&sim->main_rand, 4, 186u) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.5) {
            if (tr_rng_next_max(&sim->main_rand, 5, 190u) == 0)
                return TR_TICK_OK;
        } else {
            sim->world.dust_d_count = 0.0f;
        }
        rc = dust_fill_slot(sim, dust, i, px, py, width, height, type, speed_x,
                            speed_y, alpha, scale);
        if (rc != TR_TICK_OK)
            return rc;
        if (out_index)
            *out_index = i;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static void armor_set_dye(tr_tick_sim_t *sim)
{
    /* Player.ArmorSetDye Player.cs:8056. Shader write is presentation. */
    (void)tr_rng_next_max(&sim->main_rand, 3, 8056u);
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int solid_or_sloped(const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t type;

    /* WorldGen.SolidOrSlopedTile. WorldGen.cs:51879-51895. */
    if (!tile_in(w, x, y))
        return 0;
    if ((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)w->tile_type[tr_tile_id(w, x, y)];
    if (!tr_worldgen_tbl_solid(type) || tr_worldgen_tbl_solid_top(type))
        return 0;
    if ((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static void init_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, sim->ck ? &sim->ck->world : NULL);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int player_can_hit(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                          const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;
    float pcx;
    float pcy;
    float ncx;
    float ncy;
    float ox;
    float oy;

    /* Player.CanHit Player.cs:35486-35489. */
    init_cq(sim, &cq);
    if (tr_collision_can_hit(&cq, p->position.x, p->position.y, p->width, p->height,
                             npc->position.x, npc->position.y, npc->width, npc->height))
        return 1;
    pcx = p->position.x + (float)(p->width / 2);
    pcy = p->position.y + (float)(p->height / 2);
    ncx = npc->position.x + (float)(npc->width / 2);
    ncy = npc->position.y + (float)(npc->height / 2);
    ox = pcx + (float)(p->direction * p->width / 2);
    oy = pcy + p->grav_dir * (float)(-p->height) / 3.0f;
    if (tr_collision_can_hit_line(&cq, ox, oy, 0, 0,
                                  ncx, ncy + (float)(-npc->height / 3), 0, 0))
        return 1;
    if (tr_collision_can_hit_line(&cq, ox, oy, 0, 0, ncx, ncy, 0, 0))
        return 1;
    return tr_collision_can_hit_line(&cq, ox, pcy, 0, 0,
                                     ncx, ncy + (float)(npc->height / 3), 0, 0);
}

static int can_npc_be_hit(const tr_tick_player_t *p, const tr_tick_npc_t *npc)
{
    /* Player.CanNPCBeHitByPlayerOrPlayerProjectile Player.cs:17359. */
    if (p->dont_hurt_critters && tr_npc_sets_counts_as_critter(npc->type))
        return 0;
    return 1;
}

static int set_door_helper_time(tr_tick_sim_t *sim, int32_t player_slot, int32_t time)
{
    tr_ck_value_t *players;
    tr_ck_value_t *helper;
    tr_ck_value_t *f;

    /* Player.doorHelper.AllowOpeningDoorsByVelocityAloneForATime
     * DoorOpeningHelper.cs:219. Lives on the collections player object. */
    players = collections_array(sim, "Main.player");
    if (!players || !players->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.player");
    if (player_slot < 0 || player_slot >= players->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "Main.player slot");
    helper = ck_obj_field(&players->u.seq.items[player_slot], "doorHelper");
    if (!helper || helper->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "player.doorHelper");
    f = ck_obj_field(helper, "_timeWeCanOpenDoorsUsingVelocityAlone");
    if (!f || f->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "doorHelper._timeWeCanOpenDoorsUsingVelocityAlone");
    f->u.i32 = time;
    return TR_TICK_OK;
}

static void stop_vanity(tr_tick_player_t *p)
{
    /* Player.StopVanityActions Player.cs:27064. SitUp PlayerSittingHelper.cs:69.
     * StopSleeping no-op when not sleeping. NetMessage is netMode 0 no-op. */
    p->is_petting_animal = 0;
    p->is_the_animal_being_pet_small = 0;
    if (p->sitting.is_sitting) {
        p->sitting.is_sitting = 0;
        p->sitting.offset_for_seat.x = 0.0f;
        p->sitting.offset_for_seat.y = 0.0f;
        p->sitting.sitting_index = -1;
        p->sitting.details.is_a_toilet = 0;
    }
}

static void give_immune(tr_tick_player_t *p, int32_t time)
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

static int apply_damage_to_npc(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               tr_tick_npc_t *npc, int32_t npc_slot,
                               int32_t raw_damage, float knockback,
                               int32_t hit_dir, int crit)
{
    /* Player.ApplyDamageToNPC Player.cs:17284 then StrikeNPCDirect 17311.
     * GetIncomingStrikeModifiers NPC.cs:65610. damageVariation is false.
     * OnHit / StrikeNPC / addDPS live in melee_hit.c and combat.c. */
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
    float ncx;
    float ncy;
    int rc;

    ncx = npc->position.x + (float)npc->width * 0.5f;
    ncy = npc->position.y + (float)npc->height * 0.5f;
    rc = tr_player_melee_on_hit(sim, p, ncx, ncy, npc);
    if (rc != TR_TICK_OK)
        return rc;

    dmg = (float)raw_damage;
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
    def = def_base + def_flat;
    if (def < 0.0f)
        def = 0.0f;
    dmg = dmg - def * 0.5f;
    if (dmg < 1.0f)
        dmg = 1.0f;
    if (crit)
        dmg *= 2.0f;
    dmg *= npc->taken_damage_multiplier;
    hit.source_damage = raw_damage;
    if (hit.source_damage < 1)
        hit.source_damage = 1;
    hit.damage = tr_f32_to_i32(dmg);
    if (hit.damage < 1)
        hit.damage = 1;
    hit.crit = crit;
    hit.hit_direction = hit_dir;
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

    rc = tr_npc_strike_npc_hit(sim, npc_slot, &hit, 0, 0, &dealt);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_player_melee_add_dps(sim, p, npc, dealt);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_player_melee_npc_to_banner(sim, npc, &banner);
    if (rc != TR_TICK_OK)
        return rc;
    if (banner >= 0)
        p->last_creature_hit = banner;
    return TR_TICK_OK;
}

static int consume_solar_flare(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;
    int rc;

    /* Player.ConsumeSolarFlare Player.cs:47261. */
    if (!p->set_solar || p->solar_shields <= 0)
        return TR_TICK_OK;
    p->solar_shields--;
    for (i = 0; i < TR_DASH_PLAYER_BUFF_CAP; i++) {
        if (p->buff_type[i] >= 170 && p->buff_type[i] <= 172)
            tr_player_del_buff(p, i);
    }
    if (p->solar_shields > 0 && p->who_am_i == sim->world.my_player) {
        rc = tr_player_add_buff(sim, p, 170 + p->solar_shields - 1, 5, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->solar_counter = 0;
    return TR_TICK_OK;
}

static int melee_crit_roll(tr_tick_sim_t *sim, const tr_tick_player_t *p, int *out_crit)
{
    int32_t roll;

    /* Main.rand.Next(100) < GetTotalCritChance(Melee) Player.cs:17814. */
    roll = tr_rng_next_max(&sim->main_rand, 100, 17814u);
    *out_crit = ((float)roll < tr_player_total_crit_chance(sim, p, 2)) ? 1 : 0;
    return TR_TICK_OK;
}

static int gore_set_i32(tr_ck_value_t *slot, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int gore_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1 : 0;
    return 0;
}

static int gore_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f)
        return -1;
    if (f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
    else if (f->kind == TR_CK_KIND_F64)
        f->u.f64 = (double)v;
    else
        return -1;
    return 0;
}

static int gore_set_u8(tr_ck_value_t *slot, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f)
        return -1;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else if (f->kind == TR_CK_KIND_I32)
        f->u.i32 = (int32_t)v;
    else
        return -1;
    return 0;
}

static int gore_set_vec2(tr_ck_value_t *slot, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int gore_active(tr_ck_value_t *slot)
{
    tr_ck_value_t *f = ck_obj_field(slot, "active");
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return 1;
    return f->b ? 1 : 0;
}

static int new_gore(tr_tick_sim_t *sim, float px, float py, int32_t type,
                    int32_t *out_index)
{
    tr_ck_value_t *gores;
    tr_ck_value_t *slot;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    float vx;
    float vy;

    /* Gore.NewGore Gore.cs:1092. netMode 0 so the body runs. */
    if (sim->world.net_mode == 2 || sim->world.game_paused || sim->world.world_gen_gen) {
        *out_index = 600;
        return TR_TICK_OK;
    }
    if (type <= 0) {
        *out_index = 600;
        return TR_TICK_OK;
    }
    gores = collections_array(sim, "Main.gore");
    if (!gores || !gores->u.seq.items || gores->n < 601)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Gore.NewGore pool Gore.cs:1092");
    num = 600;
    for (i = 0; i < 600 && i < gores->n; i++) {
        if (!gore_active(&gores->u.seq.items[i])) {
            num = i;
            break;
        }
    }
    *out_index = num;
    if (num == 600)
        return TR_TICK_OK;
    slot = &gores->u.seq.items[num];
    frame = ck_obj_field(slot, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        if (gore_set_u8(frame, "ColumnCount", 1) != 0
            || gore_set_i32(frame, "PaddingX", 2) != 0
            || gore_set_i32(frame, "PaddingY", 2) != 0
            || gore_set_u8(frame, "RowCount", 1) != 0
            || gore_set_u8(frame, "_currentColumn", 0) != 0
            || gore_set_u8(frame, "_currentRow", 0) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Gore.Frame SpriteFrame Gore.cs:1121");
    }
    if (gore_set_u8(slot, "frameCounter", 0) != 0
        && gore_set_i32(slot, "frameCounter", 0) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Gore.frameCounter Gore.cs:1122");
    if (gore_set_bool(slot, "behindTiles", 0) != 0
        || gore_set_f32(slot, "light", 0.0f) != 0
        || gore_set_vec2(slot, "position", px, py) != 0
        || gore_set_vec2(slot, "drawOffset", 0.0f, 0.0f) != 0
        || gore_set_i32(slot, "realType", 0) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Gore.NewGore fields Gore.cs:1123");
    vx = 0.0f;
    vy = 0.0f;
    vy -= (float)tr_rng_next_range(&sim->main_rand, 10, 31, 1127u) * 0.1f;
    vx += (float)tr_rng_next_range(&sim->main_rand, -20, 21, 1128u) * 0.1f;
    if (gore_set_vec2(slot, "velocity", vx, vy) != 0
        || gore_set_i32(slot, "type", type) != 0
        || gore_set_bool(slot, "active", 1) != 0
        || gore_set_i32(slot, "alpha", 0) != 0
        || gore_set_f32(slot, "rotation", 0.0f) != 0
        || gore_set_f32(slot, "scale", 1.0f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Gore.NewGore write Gore.cs:1129");
    /* ChildSafety.Disabled defaults true. Types 61-63 are SafeGore. */
    if (type == 11 || type == 12 || type == 13 || type == 16 || type == 17
        || type == 61 || type == 62 || type == 63 || type == 99)
        (void)gore_set_bool(slot, "sticky", 0);
    else if (sim->world.gore_gore_time == 0)
        (void)gore_set_bool(slot, "sticky", 0);
    else {
        (void)gore_set_bool(slot, "sticky", 1);
        (void)gore_set_i32(slot, "timeLeft", sim->world.gore_gore_time);
    }
    return TR_TICK_OK;
}

static int dash_start_dust(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t n;
    int32_t idx = 0;
    int rc;
    tr_ck_value_t *slot;
    float scale;

    /* Player.cs:18012-18018. NewDust culled off-screen; live slots on-screen. */
    for (n = 0; n < 20; n++) {
        rc = new_dust(sim, p->position.x, p->position.y, p->width, p->height,
                      31, 0.0f, 0.0f, 100, 2.0f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        slot = dust_slot(sim, idx);
        if (!slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000]");
        {
            float dx;
            float dy;
            dx = (float)tr_rng_next_range(&sim->main_rand, -5, 6, 18014u);
            dy = (float)tr_rng_next_range(&sim->main_rand, -5, 6, 18015u);
            if (dust_add_pos(slot, dx, dy) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust position");
        }
        if (dust_mul_vec2(slot, "velocity", 0.2f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust velocity");
        scale = 1.0f + (float)tr_rng_next_max(&sim->main_rand, 20, 18017u) * 0.01f;
        if (dust_mul_scale(slot, scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust scale");
    }
    return TR_TICK_OK;
}

static int dash_start_dust_solar(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t n;
    int32_t idx = 0;
    int rc;
    tr_ck_value_t *slot;
    float scale;

    /* Player.cs:18060-18069. Type 6; shader is presentation. */
    for (n = 0; n < 20; n++) {
        rc = new_dust(sim, p->position.x, p->position.y, p->width, p->height,
                      6, 0.0f, 0.0f, 100, 2.0f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        slot = dust_slot(sim, idx);
        if (!slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000]");
        {
            float dx;
            float dy;
            dx = (float)tr_rng_next_range(&sim->main_rand, -5, 6, 18062u);
            dy = (float)tr_rng_next_range(&sim->main_rand, -5, 6, 18063u);
            if (dust_add_pos(slot, dx, dy) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust position");
        }
        if (dust_mul_vec2(slot, "velocity", 0.2f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust velocity");
        scale = 1.0f + (float)tr_rng_next_max(&sim->main_rand, 20, 18065u) * 0.01f;
        if (dust_mul_scale(slot, scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust scale");
        armor_set_dye(sim);
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust noGravity");
        if (dust_set_f32(slot, "fadeIn", 0.5f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust fadeIn");
    }
    return TR_TICK_OK;
}

static tr_tick_vec2_t direction_to(const tr_tick_player_t *p, float dx, float dy)
{
    /* Entity.DirectionTo Entity.cs:181. Vector2.Normalize. */
    float cx;
    float cy;
    float x;
    float y;
    float inv;
    tr_tick_vec2_t o;

    cx = p->position.x + (float)(p->width / 2);
    cy = p->position.y + (float)(p->height / 2);
    x = dx - cx;
    y = dy - cy;
    inv = 1.0f / (float)sqrt((double)(x * x + y * y));
    o.x = x * inv;
    o.y = y * inv;
    return o;
}

static int dash_start_dust_ninja(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t n;
    int32_t idx = 0;
    int32_t pick;
    int32_t type;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *pos;
    tr_ck_value_t *vel;
    float scale;
    float fade;
    tr_tick_vec2_t dir;
    static const int32_t k_ninja_dust[3] = { 68, 69, 70 };

    /* Player.cs:18085-18100. NextFromList Utils.cs:757. */
    for (n = 0; n < 20; n++) {
        pick = tr_rng_next_max(&sim->main_rand, 3, 18086u);
        type = k_ninja_dust[pick];
        rc = new_dust(sim, p->position.x, p->position.y, p->width, p->height,
                      type, 0.0f, 0.0f, 100, 1.5f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        slot = dust_slot(sim, idx);
        if (!slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000]");
        {
            float dx;
            float dy;
            dx = (float)tr_rng_next_range(&sim->main_rand, -5, 6, 18093u);
            dy = (float)tr_rng_next_range(&sim->main_rand, -5, 6, 18094u);
            if (dust_add_pos(slot, dx, dy) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust position");
        }
        pos = ck_obj_field(slot, "position");
        vel = ck_obj_field(slot, "velocity");
        if (!pos || pos->kind != TR_CK_KIND_VEC2 || !vel || vel->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust DirectionTo");
        dir = direction_to(p, pos->u.vec2.x, pos->u.vec2.y);
        vel->u.vec2.x = dir.x * 2.0f;
        vel->u.vec2.y = dir.y * 2.0f;
        scale = 1.0f + (float)tr_rng_next_max(&sim->main_rand, 20, 18096u) * 0.01f;
        if (dust_mul_scale(slot, scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust scale");
        fade = 0.5f + (float)tr_rng_next_max(&sim->main_rand, 20, 18097u) * 0.01f;
        if (dust_set_f32(slot, "fadeIn", fade) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust fadeIn");
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust noGravity");
        armor_set_dye(sim);
    }
    return TR_TICK_OK;
}

static int dash_start_gore(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t idx = 0;
    int32_t type;
    float gx;
    float gy;
    tr_ck_value_t *gores;
    tr_ck_value_t *slot;
    tr_ck_value_t *vel;
    int rc;
    int k;

    /* Player.cs:18020-18027. */
    gx = p->position.x + (float)(p->width / 2) - 24.0f;
    gy = p->position.y + (float)(p->height / 2) - 34.0f;
    for (k = 0; k < 2; k++) {
        if (k == 1)
            gy = p->position.y + (float)(p->height / 2) - 14.0f;
        type = tr_rng_next_range(&sim->main_rand, 61, 64, 18020u);
        rc = new_gore(sim, gx, gy, type, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        gores = collections_array(sim, "Main.gore");
        if (!gores || idx < 0 || idx >= gores->n)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.gore index");
        slot = &gores->u.seq.items[idx];
        vel = ck_obj_field(slot, "velocity");
        if (!vel || vel->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "gore.velocity");
        vel->u.vec2.x = (float)tr_rng_next_range(&sim->main_rand, -50, 51, 18021u) * 0.01f;
        vel->u.vec2.y = (float)tr_rng_next_range(&sim->main_rand, -50, 51, 18022u) * 0.01f;
        vel->u.vec2.x *= 0.4f;
        vel->u.vec2.y *= 0.4f;
    }
    return TR_TICK_OK;
}

static int dash_run_dust(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t count)
{
    int32_t n;
    int32_t idx = 0;
    int rc;
    tr_ck_value_t *slot;
    float px;
    float py;
    float scale;
    int32_t dw;
    int32_t dh;

    /* dashDelay < 0 dust. Player.cs:17911-17916 (dash 1, count 2). */
    for (n = 0; n < count; n++) {
        if (p->velocity.y != 0.0f) {
            px = p->position.x;
            py = p->position.y + (float)(p->height / 2) - 8.0f;
            dw = p->width;
            dh = 16;
        } else {
            px = p->position.x;
            py = p->position.y + (float)p->height - 4.0f;
            dw = p->width;
            dh = 8;
        }
        rc = new_dust(sim, px, py, dw, dh, 31, 0.0f, 0.0f, 100, 1.4f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        slot = dust_slot(sim, idx);
        if (!slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000]");
        if (dust_mul_vec2(slot, "velocity", 0.1f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust velocity");
        scale = 1.0f + (float)tr_rng_next_max(&sim->main_rand, 20, 17915u) * 0.01f;
        if (dust_mul_scale(slot, scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust scale");
    }
    return TR_TICK_OK;
}

static int dash_run_dust_solar(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t m;
    int32_t idx = 0;
    int rc;
    tr_ck_value_t *slot;
    float scale;

    /* dash == 3 running dust. Player.cs:17929-17938. */
    for (m = 0; m < 4; m++) {
        rc = new_dust(sim, p->position.x, p->position.y + 4.0f, p->width,
                      p->height - 8, 6, 0.0f, 0.0f, 100, 1.7f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        slot = dust_slot(sim, idx);
        if (!slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000]");
        if (dust_mul_vec2(slot, "velocity", 0.1f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust velocity");
        scale = 1.0f + (float)tr_rng_next_max(&sim->main_rand, 20, 17933u) * 0.01f;
        if (dust_mul_scale(slot, scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust scale");
        armor_set_dye(sim);
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust noGravity");
        if (tr_rng_next_max(&sim->main_rand, 2, 17936u) == 0) {
            if (dust_set_f32(slot, "fadeIn", 0.5f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust fadeIn");
        }
    }
    return TR_TICK_OK;
}

static int dash_run_dust_vortex(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t n;
    int32_t idx = 0;
    int rc;
    tr_ck_value_t *slot;
    float scale;

    /* dash == 4 running dust. Player.cs:17945-17953. */
    for (n = 0; n < 2; n++) {
        rc = new_dust(sim, p->position.x, p->position.y + 4.0f, p->width,
                      p->height - 8, 229, 0.0f, 0.0f, 100, 1.2f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        slot = dust_slot(sim, idx);
        if (!slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000]");
        if (dust_mul_vec2(slot, "velocity", 0.1f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust velocity");
        scale = 1.0f + (float)tr_rng_next_max(&sim->main_rand, 20, 17949u) * 0.01f;
        if (dust_mul_scale(slot, scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust scale");
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust noGravity");
        if (tr_rng_next_max(&sim->main_rand, 2, 17951u) == 0) {
            if (dust_set_f32(slot, "fadeIn", 0.3f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust fadeIn");
        }
    }
    return TR_TICK_OK;
}

static int dash_run_dust_ninja(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t n;
    int32_t idx = 0;
    int32_t pick;
    tr_ck_value_t *slot;
    float px;
    float py;
    float scale;
    float fade;

    /* dash == 5 running dust. Player.cs:17960-17974. */
    static const int32_t k_ninja_dust[3] = { 68, 69, 70 };

    for (n = 0; n < 2; n++) {
        int32_t type;
        int32_t dw;
        int32_t dh;
        int rc;

        pick = tr_rng_next_max(&sim->main_rand, 3, 17962u);
        type = k_ninja_dust[pick];
        if (p->velocity.y != 0.0f) {
            px = p->position.x;
            py = p->position.y + (float)(p->height / 2) - 8.0f;
            dw = p->width;
            dh = 16;
        } else {
            px = p->position.x;
            py = p->position.y + (float)p->height - 4.0f;
            dw = p->width;
            dh = 8;
        }
        rc = new_dust(sim, px, py, dw, dh, type, 0.0f, 0.0f, 100, 1.0f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        slot = dust_slot(sim, idx);
        if (!slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000]");
        if (dust_mul_vec2(slot, "velocity", 0.2f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust velocity");
        scale = 1.0f + (float)tr_rng_next_max(&sim->main_rand, 20, 17970u) * 0.01f;
        if (dust_mul_scale(slot, scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust scale");
        fade = 0.5f + (float)tr_rng_next_max(&sim->main_rand, 20, 17971u) * 0.01f;
        if (dust_set_f32(slot, "fadeIn", fade) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust fadeIn");
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust noGravity");
        armor_set_dye(sim);
    }
    return TR_TICK_OK;
}

static int do_common_dash(tr_tick_sim_t *sim, tr_tick_player_t *p,
                          int32_t *dir, int *dashing, int solar)
{
    /* Player.DoCommonDashHandle Player.cs:18119. */
    *dir = 0;
    *dashing = 0;
    if (p->dash_time > 0)
        p->dash_time--;
    if (p->dash_time < 0)
        p->dash_time++;
    if (p->control_right && p->release_right) {
        if (p->dash_time > 0) {
            *dir = 1;
            *dashing = 1;
            p->dash_time = 0;
            p->time_since_last_dash_started = 0;
            if (solar) {
                p->solar_dashing = 1;
                p->solar_dash_consumed_flare = 0;
            }
        } else {
            p->dash_time = 15;
        }
    } else if (p->control_left && p->release_left) {
        if (p->dash_time < 0) {
            *dir = -1;
            *dashing = 1;
            p->dash_time = 0;
            p->time_since_last_dash_started = 0;
            if (solar) {
                p->solar_dashing = 1;
                p->solar_dash_consumed_flare = 0;
            }
        } else {
            p->dash_time = -15;
        }
    }
    (void)sim;
    return TR_TICK_OK;
}

static int maybe_halve_dash(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t dir)
{
    float cx;
    float cy;
    int32_t tx;
    int32_t ty;
    int32_t tx2;
    int32_t ty2;
    const tr_world_t *w;

    /* Center + (dir * width/2 + 2, gravDir * -height/2 + gravDir * 2). */
    if (!sim->ck || !sim->ck->world_owned)
        return TR_TICK_OK;
    w = &sim->ck->world;
    cx = p->position.x + (float)(p->width / 2);
    cy = p->position.y + (float)(p->height / 2);
    tx = tr_f32_to_i32((cx + (float)(dir * p->width / 2 + 2)) / 16.0f);
    ty = tr_f32_to_i32((cy + p->grav_dir * (float)(-p->height) / 2.0f
                        + p->grav_dir * 2.0f) / 16.0f);
    tx2 = tr_f32_to_i32((cx + (float)(dir * p->width / 2 + 2)) / 16.0f);
    ty2 = tr_f32_to_i32(cy / 16.0f);
    if (solid_or_sloped(w, tx, ty) || solid_or_sloped(w, tx2, ty2))
        p->velocity.x /= 2.0f;
    return TR_TICK_OK;
}

static int eoc_hit_loop(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t nx;
    int32_t ny;
    int32_t crit;
    int32_t num3;
    int rc;
    tr_tick_npc_t *npc;

    /* Player.cs:17787-17834. */
    rx = tr_f64_to_i32((double)p->position.x + (double)p->velocity.x * 0.5 - 4.0);
    ry = tr_f64_to_i32((double)p->position.y + (double)p->velocity.y * 0.5 - 4.0);
    rw = p->width + 8;
    rh = p->height + 8;
    for (i = 0; i < 200; i++) {
        if (i >= sim->npc_count || i >= TR_TICK_SIM_NPC_CAP)
            continue;
        npc = &sim->npcs[i];
        if (!npc->active || npc->dont_take_damage || npc->friendly)
            continue;
        if (npc->ai_style == 112 && !(npc->ai[2] <= 1.0f))
            continue;
        if (!can_npc_be_hit(p, npc))
            continue;
        nx = tr_f32_to_i32(npc->position.x);
        ny = tr_f32_to_i32(npc->position.y);
        if (!rect_intersects(rx, ry, rw, rh, nx, ny, npc->width, npc->height))
            continue;
        if (!npc->no_tile_collide && !player_can_hit(sim, p, npc))
            continue;
        rc = melee_crit_roll(sim, p, &crit);
        if (rc != TR_TICK_OK)
            return rc;
        num3 = p->direction;
        if (p->velocity.x < 0.0f)
            num3 = -1;
        if (p->velocity.x > 0.0f)
            num3 = 1;
        if (p->who_am_i == sim->world.my_player) {
            rc = apply_damage_to_npc(sim, p, npc, i, 30, 9.0f, num3, crit);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->eoc_dash = 10;
        p->dash_delay = 30;
        p->velocity.x = (float)(-num3) * 9.0f;
        p->velocity.y = -4.0f;
        give_immune(p, 4);
        p->eoc_hit = i;
    }
    return TR_TICK_OK;
}

static int tabi_hit_loop(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t j;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t nx;
    int32_t ny;
    int32_t crit;
    int32_t num6;
    int32_t slot;
    int rc;
    tr_tick_npc_t *npc;
    float cx;
    float cy;

    /* dash == 3 solar hit. Player.cs:17841. ConsumeSolarFlare / proj 608. */
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    rx = tr_f64_to_i32((double)p->position.x + (double)p->velocity.x * 0.5 - 4.0);
    ry = tr_f64_to_i32((double)p->position.y + (double)p->velocity.y * 0.5 - 4.0);
    rw = p->width + 8;
    rh = p->height + 8;
    for (j = 0; j < 200; j++) {
        if (j >= sim->npc_count || j >= TR_TICK_SIM_NPC_CAP)
            continue;
        npc = &sim->npcs[j];
        if (!npc->active || npc->dont_take_damage || npc->friendly)
            continue;
        if (npc->immune[p->who_am_i] > 0)
            continue;
        if (npc->ai_style == 112 && !(npc->ai[2] <= 1.0f))
            continue;
        if (!can_npc_be_hit(p, npc))
            continue;
        nx = tr_f32_to_i32(npc->position.x);
        ny = tr_f32_to_i32(npc->position.y);
        if (!rect_intersects(rx, ry, rw, rh, nx, ny, npc->width, npc->height))
            continue;
        if (!npc->no_tile_collide && !player_can_hit(sim, p, npc))
            continue;
        if (!p->solar_dash_consumed_flare) {
            p->solar_dash_consumed_flare = 1;
            rc = consume_solar_flare(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = melee_crit_roll(sim, p, &crit);
        if (rc != TR_TICK_OK)
            return rc;
        num6 = p->direction;
        if (p->velocity.x < 0.0f)
            num6 = -1;
        if (p->velocity.x > 0.0f)
            num6 = 1;
        if (p->who_am_i == sim->world.my_player) {
            rc = apply_damage_to_npc(sim, p, npc, j, 150, 9.0f, num6, crit);
            if (rc != TR_TICK_OK)
                return rc;
            cx = p->position.x + (float)(p->width / 2);
            cy = p->position.y + (float)(p->height / 2);
            rc = tr_projectile_new(sim, cx, cy, 0.0f, 0.0f, 608, 150, 15.0f,
                                   sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                   &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "solar dash proj 608 Player.cs:17886");
            rc = tr_projectile_kill(sim, &sim->projectiles[slot]);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->who_am_i >= 0 && p->who_am_i < 256)
            npc->immune[p->who_am_i] = 6;
        give_immune(p, 4);
    }
    return TR_TICK_OK;
}

int tr_player_dash_movement(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int32_t dir = 0;
    int dashing = 0;
    float num8;
    float num9;
    float num10;
    float num11;
    int32_t num12;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    /* Player.DashMovement Player.cs:17777. */
    if (p->dash_delay == 0)
        p->dash = p->dash_type;
    if (p->dash == 0) {
        p->dash_time = 0;
        p->dash_delay = 0;
        return TR_TICK_OK;
    }

    if (p->dash == 2 && p->eoc_dash > 0) {
        if (p->eoc_hit < 0) {
            rc = eoc_hit_loop(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        } else if ((!p->control_left || !(p->velocity.x < 0.0f))
                   && (!p->control_right || !(p->velocity.x > 0.0f))) {
            p->velocity.x *= 0.95f;
        }
    }

    if (p->dash == 3 && p->dash_delay < 0 && p->who_am_i == sim->world.my_player) {
        rc = tabi_hit_loop(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (p->dash_delay > 0) {
        if (p->eoc_dash > 0)
            p->eoc_dash--;
        if (p->eoc_dash == 0)
            p->eoc_hit = -1;
        p->dash_delay--;
        return TR_TICK_OK;
    }

    if (p->dash_delay < 0) {
        stop_vanity(p);
        num8 = 12.0f;
        num9 = 0.992f;
        num10 = p->acc_run_speed;
        if (p->max_run_speed > num10)
            num10 = p->max_run_speed;
        num11 = 0.96f;
        num12 = 20;
        if (p->dash == 1) {
            rc = dash_run_dust(sim, p, 2);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (p->dash == 2) {
            /* Player.cs:17919 for (l = 0; l < 0; l++) is a zero trip. */
            num9 = 0.985f;
            num11 = 0.94f;
            num12 = 30;
        } else if (p->dash == 3) {
            rc = dash_run_dust_solar(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
            num8 = 14.0f;
            num9 = 0.985f;
            num11 = 0.94f;
            num12 = 20;
        } else if (p->dash == 4) {
            rc = dash_run_dust_vortex(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
            num9 = 0.985f;
            num11 = 0.94f;
            num12 = 20;
        }
        if (p->dash == 5) {
            rc = dash_run_dust_ninja(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->dash <= 0)
            return TR_TICK_OK;
        rc = set_door_helper_time(sim, slot, num12 * 3);
        if (rc != TR_TICK_OK)
            return rc;
        p->vortex_stealth_active = 0;
        if (p->velocity.x > num8 || p->velocity.x < 0.0f - num8) {
            p->velocity.x *= num9;
            return TR_TICK_OK;
        }
        if (p->velocity.x > num10 || p->velocity.x < 0.0f - num10) {
            p->velocity.x *= num11;
            return TR_TICK_OK;
        }
        p->dash_delay = num12;
        if (p->velocity.x < 0.0f)
            p->velocity.x = 0.0f - num10;
        else if (p->velocity.x > 0.0f)
            p->velocity.x = num10;
        return TR_TICK_OK;
    }

    if (p->dash <= 0 || p->mount.active)
        return TR_TICK_OK;

    if (p->dash == 1) {
        rc = do_common_dash(sim, p, &dir, &dashing, 0);
        if (rc != TR_TICK_OK)
            return rc;
        if (dashing) {
            p->velocity.x = 16.9f * (float)dir;
            rc = maybe_halve_dash(sim, p, dir);
            if (rc != TR_TICK_OK)
                return rc;
            p->dash_delay = -1;
            rc = dash_start_dust(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dash_start_gore(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (p->dash == 2) {
        rc = do_common_dash(sim, p, &dir, &dashing, 0);
        if (rc != TR_TICK_OK)
            return rc;
        if (dashing) {
            p->velocity.x = 14.5f * (float)dir;
            rc = maybe_halve_dash(sim, p, dir);
            if (rc != TR_TICK_OK)
                return rc;
            p->dash_delay = -1;
            p->eoc_dash = 15;
            /* Player.cs:18041 for (num22 = 0; num22 < 0) is a zero trip. */
        }
    } else if (p->dash == 3) {
        rc = do_common_dash(sim, p, &dir, &dashing, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (dashing) {
            p->velocity.x = 21.9f * (float)dir;
            rc = maybe_halve_dash(sim, p, dir);
            if (rc != TR_TICK_OK)
                return rc;
            p->dash_delay = -1;
            rc = dash_start_dust_solar(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (p->dash != 5)
        return TR_TICK_OK;
    rc = do_common_dash(sim, p, &dir, &dashing, 0);
    if (rc != TR_TICK_OK)
        return rc;
    if (dashing) {
        p->velocity.x = 16.9f * (float)dir;
        rc = maybe_halve_dash(sim, p, dir);
        if (rc != TR_TICK_OK)
            return rc;
        p->dash_delay = -1;
        rc = dash_start_dust_ninja(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_player_double_tap(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int32_t l;
    int32_t m;
    int flag5;
    int flag6;

    /* Player.Update Player.cs:20728-20772. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    for (l = 0; l < 4; l++) {
        p->double_tap_cardinal_timer[l]--;
        if (p->double_tap_cardinal_timer[l] < 0)
            p->double_tap_cardinal_timer[l] = 0;
    }
    for (m = 0; m < 4; m++) {
        flag5 = 0;
        flag6 = 0;
        switch (m) {
        case 0:
            flag5 = p->control_down && p->release_down;
            flag6 = p->control_down;
            break;
        case 1:
            flag5 = p->control_up && p->release_up;
            flag6 = p->control_up;
            break;
        case 2:
            flag5 = p->control_right && p->release_right;
            flag6 = p->control_right;
            break;
        case 3:
            flag5 = p->control_left && p->release_left;
            flag6 = p->control_left;
            break;
        default:
            break;
        }
        if (flag5) {
            if (p->double_tap_cardinal_timer[m] > 0) {
                int32_t num;

                /* KeyDoubleTap Player.cs:47280. */
                num = sim->world.reversed_up_down_armor_set_bonuses ? 1 : 0;
                if (m == num) {
                    if (p->set_vortex && !p->mount.active)
                        p->vortex_stealth_active = p->vortex_stealth_active ? 0 : 1;
                    if (p->set_forbidden)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED KeyDoubleTap setForbidden Player.cs:47294");
                }
            } else {
                p->double_tap_cardinal_timer[m] = 15;
            }
        }
        if (flag6) {
            int32_t num;

            p->hold_down_cardinal_timer[m]++;
            /* KeyHoldDown Player.cs:47398. */
            num = sim->world.reversed_up_down_armor_set_bonuses ? 1 : 0;
            if (m == num) {
                if (p->set_stardust && p->hold_down_cardinal_timer[m] >= 60) {
                    p->minion_rest_target_point.x = 0.0f;
                    p->minion_rest_target_point.y = 0.0f;
                }
                if (p->set_forbidden && p->hold_down_cardinal_timer[m] >= 60) {
                    p->minion_rest_target_point.x = 0.0f;
                    p->minion_rest_target_point.y = 0.0f;
                }
            }
        } else {
            p->hold_down_cardinal_timer[m] = 0;
        }
    }
    p->control_down_hold = p->hold_down_cardinal_timer[0] >= 45 ? 1 : 0;
    return TR_TICK_OK;
}
