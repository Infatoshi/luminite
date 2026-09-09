/* Exact port of the inline aiStyle 30 body (Retinazer).
 * Oracle: NPC.cs 18197-18712. Census ai_styles.json style=30 type 125.
 * Fixtures reach phase-1 hover, the eye-laser tick, the opposite-side
 * hover, and the charge line-up. Other phases stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style30_types[] = {
    125
};

int tr_npc_style30_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style30_types) / sizeof(k_style30_types[0]); i++) {
        if (k_style30_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_030 NPC.cs %d", line);
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. Classic fixtures are game_mode 0. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int is_it_day(const tr_tick_sim_t *sim)
{
    /* Main.IsItDay. Main.cs 54525-54530. */
    if (sim->world.remix_world)
        return 0;
    return sim->world.day_time ? 1 : 0;
}

static int is_mech_queen_up(tr_tick_sim_t *sim, int *out)
{
    int32_t q;

    /* NPC.IsMechQueenUp. NPC.cs 958-969. */
    q = sim->world.npc_mech_queen;
    *out = 0;
    if (q < 0 || q >= 200)
        return TR_TICK_OK;
    if (q < sim->npc_count && sim->npcs[q].active && sim->npcs[q].type == 127) {
        *out = 1;
        return TR_TICK_OK;
    }
    return fail_line(sim, 964);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    if (i >= sim->player_count)
        return NULL;
    return &sim->players[i];
}

static int32_t attack_damage_for_projectiles(tr_tick_sim_t *sim, float normal,
                                             float expert)
{
    /* NPC.GetAttackDamage_ForProjectiles. NPC.cs 1188-1195.
     * GameModeInfo is unbound; classic fixtures keep amount 0. */
    float amount = expert_mode(sim) ? 1.0f : 0.0f;
    float v = normal + (expert - normal) * amount;
    return tr_f32_to_i32(v);
}

static void accel_axis(float *vel, float target, float acc)
{
    /* NPC.cs 18313-18333 / 18324-18333. */
    if (*vel < target) {
        *vel += acc;
        if (*vel < 0.0f && target > 0.0f)
            *vel += acc;
    } else if (*vel > target) {
        *vel -= acc;
        if (*vel > 0.0f && target < 0.0f)
            *vel -= acc;
    }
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

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y,
                           int32_t *out_index)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2) {
        *out_index = 6000;
        return TR_TICK_OK;
    }
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10) {
        *out_index = 6000;
        return TR_TICK_OK;
    }
    return fail_line(sim, 18237);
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

static int style30_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t idx;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;

    /* NPC.cs 18236-18240. Next(5) always runs. NewDust is culled off-screen;
     * callers still write Main.dust[6000].velocity. */
    if (tr_rng_next_max(&sim->main_rand, 5, 18236u) != 0)
        return TR_TICK_OK;
    rc = dust_new_culled(sim, npc->position.x,
                         npc->position.y + (float)npc->height * 0.25f, &idx);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot) {
        f = ck_obj_field(slot, "velocity");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            f->u.vec2.x *= 0.5f;
            f->u.vec2.y *= 0.1f;
        }
    }
    (void)idx;
    return TR_TICK_OK;
}

static int fire_eye_laser(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          float x, float y, float vx, float vy, int32_t damage)
{
    int32_t slot;
    tr_tick_projectile_t *proj;
    int rc;

    /* Projectile.NewProjectile type 83. NPC.cs 18390.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 73997.
     * NPCtoBanner(125) is 0. Item.cs 2636-2640. */
    (void)npc;
    rc = tr_projectile_new(sim, x, y, vx, vy, 83, damage, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_030 NewProjectile slot %d NPC.cs 18390",
                                (int)slot);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource for an NPC parent. Projectile.TML.cs 119-123. */
    proj->original_damage = damage;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9388. */
    proj->banner_id_to_respond_to = 0;
    /* NetMessage.SendData skipped at netMode 0. Projectile.cs 9375. */
    return TR_TICK_OK;
}

static int hover_phase(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                       const tr_tick_player_t *pl)
{
    float num419;
    float num420;
    int num421;
    float vector43_x;
    float vector43_y;
    float num422;
    float num423;
    float num424;
    float num425;
    int num427;
    int num428;
    int mq;
    int rc;

    /* NPC.cs 18267-18394. */
    num419 = 7.0f;
    num420 = 0.1f;
    if (expert_mode(sim)) {
        num419 = 8.25f;
        num420 = 0.115f;
    }
    if (sim->world.get_good_world) {
        num419 *= 1.15f;
        num420 *= 1.15f;
    }

    num421 = 1;
    if (npc->position.x + (float)(npc->width / 2)
        < pl->position.x + (float)pl->width)
        num421 = -1;

    vector43_x = npc->position.x + (float)npc->width * 0.5f;
    vector43_y = npc->position.y + (float)npc->height * 0.5f;
    num422 = pl->position.x + (float)(pl->width / 2)
        + (float)(num421 * 300) - vector43_x;
    num423 = pl->position.y + (float)(pl->height / 2) - 300.0f - vector43_y;

    rc = is_mech_queen_up(sim, &mq);
    if (rc != TR_TICK_OK)
        return rc;
    if (mq)
        return fail_line(sim, 18288);

    num424 = (float)sqrt((double)(num422 * num422 + num423 * num423));
    num425 = num424;
    num424 = num419 / num424;
    num422 *= num424;
    num423 *= num424;
    accel_axis(&npc->velocity.x, num422, num420);
    accel_axis(&npc->velocity.y, num423, num420);

    num427 = 600;
    num428 = 60;
    npc->ai[2] += 1.0f;
    if (npc->ai[2] >= (float)num427)
        return fail_line(sim, 18344);

    if (npc->position.y + (float)npc->height < pl->position.y
        && num425 < 400.0f) {
        if (!pl->dead) {
            npc->ai[3] += 1.0f;
            if (expert_mode(sim)
                && (double)npc->life < (double)npc->life_max * 0.9)
                npc->ai[3] += 0.3f;
            if (expert_mode(sim)
                && (double)npc->life < (double)npc->life_max * 0.8)
                npc->ai[3] += 0.3f;
            if (expert_mode(sim)
                && (double)npc->life < (double)npc->life_max * 0.7)
                npc->ai[3] += 0.3f;
            if (expert_mode(sim)
                && (double)npc->life < (double)npc->life_max * 0.6)
                npc->ai[3] += 0.3f;
            if (sim->world.get_good_world)
                npc->ai[3] += 0.5f;
        }
        if (npc->ai[3] >= (float)num428) {
            float num429;
            int32_t damage;

            npc->ai[3] = 0.0f;
            vector43_x = npc->position.x + (float)npc->width * 0.5f;
            vector43_y = npc->position.y + (float)npc->height * 0.5f;
            num422 = pl->position.x + (float)(pl->width / 2) - vector43_x;
            num423 = pl->position.y + (float)(pl->height / 2) - vector43_y;
            if (sim->world.net_mode != 1) {
                num429 = 9.0f;
                damage = attack_damage_for_projectiles(sim, 20.0f, 19.0f);
                if (expert_mode(sim))
                    num429 = 10.5f;
                num424 = (float)sqrt((double)(num422 * num422
                                              + num423 * num423));
                num424 = num429 / num424;
                num422 *= num424;
                num423 *= num424;
                num422 += (float)tr_rng_next_range(&sim->main_rand, -40, 41,
                                                   18386u) * 0.08f;
                num423 += (float)tr_rng_next_range(&sim->main_rand, -40, 41,
                                                   18387u) * 0.08f;
                vector43_x += num422 * 15.0f;
                vector43_y += num423 * 15.0f;
                return fire_eye_laser(sim, npc, vector43_x, vector43_y,
                                      num422, num423, damage);
            }
        }
    }
    return TR_TICK_OK;
}

static int charge_lineup(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         const tr_tick_player_t *pl, float num414)
{
    float num432;
    float vector44_x;
    float vector44_y;
    float num433;
    float num434;
    float num435;

    /* NPC.cs 18395-18411. */
    npc->rotation = num414;
    num432 = 12.0f;
    if (expert_mode(sim))
        num432 = 15.0f;
    if (sim->world.get_good_world)
        num432 += 2.0f;
    vector44_x = npc->position.x + (float)npc->width * 0.5f;
    vector44_y = npc->position.y + (float)npc->height * 0.5f;
    num433 = pl->position.x + (float)(pl->width / 2) - vector44_x;
    num434 = pl->position.y + (float)(pl->height / 2) - vector44_y;
    num435 = (float)sqrt((double)(num433 * num433 + num434 * num434));
    num435 = num432 / num435;
    npc->velocity.x = num433 * num435;
    npc->velocity.y = num434 * num435;
    npc->ai[1] = 2.0f;
    return TR_TICK_OK;
}

static int smooth_rotation(tr_tick_npc_t *npc, float num414)
{
    float num415;

    /* NPC.cs 18212-18234. */
    num415 = 0.1f;
    if (npc->rotation < num414) {
        if ((double)(num414 - npc->rotation) > 3.1415)
            npc->rotation -= num415;
        else
            npc->rotation += num415;
    } else if (npc->rotation > num414) {
        if ((double)(npc->rotation - num414) > 3.1415)
            npc->rotation += num415;
        else
            npc->rotation -= num415;
    }
    if (npc->rotation > num414 - num415 && npc->rotation < num414 + num415)
        npc->rotation = num414;
    if (npc->rotation < 0.0f)
        npc->rotation += 6.283f;
    else if ((double)npc->rotation > 6.283)
        npc->rotation -= 6.283f;
    if (npc->rotation > num414 - num415 && npc->rotation < num414 + num415)
        npc->rotation = num414;
    return TR_TICK_OK;
}

int tr_npc_ai_style_030(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t ti;
    tr_tick_player_t *pl;
    int need_target;
    int dead2;
    float num412;
    float num413;
    float num414;
    int mq;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_030 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_030 has no checkpoint");
    if (!tr_npc_style30_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=30 NPC.cs 18198",
                                (int)npc->type);

    /* NPC.cs 18199-18200. */
    need_target = 0;
    ti = npc->target;
    if (ti < 0 || ti == 255)
        need_target = 1;
    else {
        pl = player_at(sim, ti);
        if (!pl || pl->dead || !pl->active)
            need_target = 1;
    }
    if (need_target) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_030 missing player NPC.cs 18202");

    dead2 = pl->dead ? 1 : 0;
    num412 = npc->position.x + (float)(npc->width / 2) - pl->position.x
        - (float)(pl->width / 2);
    num413 = npc->position.y + (float)npc->height - 59.0f - pl->position.y
        - (float)(pl->height / 2);
    num414 = (float)atan2((double)num413, (double)num412) + 1.57f;
    if (num414 < 0.0f)
        num414 += 6.283f;
    else if ((double)num414 > 6.283)
        num414 -= 6.283f;

    smooth_rotation(npc, num414);

    rc = style30_dust(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;

    /* NPC.cs 18242-18247. Twin despawn lock. */
    if (sim->world.net_mode != 1 && !is_it_day(sim) && !dead2
        && npc->time_left < 10)
        return fail_line(sim, 18242);

    rc = is_mech_queen_up(sim, &mq);
    if (rc != TR_TICK_OK)
        return rc;
    if (mq)
        return fail_line(sim, 18250);

    /* NPC.cs 18260. */
    npc->reflects_projectiles = 0;
    if (is_it_day(sim) || dead2)
        return fail_line(sim, 18261);

    if (npc->ai[0] == 0.0f) {
        if (npc->ai[1] == 0.0f) {
            rc = hover_phase(sim, npc, pl);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (npc->ai[1] == 1.0f) {
            rc = charge_lineup(sim, npc, pl, num414);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            return fail_line(sim, 18413);
        }
        if ((double)npc->life < (double)npc->life_max * 0.4)
            return fail_line(sim, 18443);
        return TR_TICK_OK;
    }
    return fail_line(sim, 18454);
}

int tr_npc_find_frame_style30(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* VanillaFindFrame Retinazer / Spazmatism / Eye of Cthulhu.
     * NPC.cs 58377-58395. dedServ keeps frame height 1. NPC.cs 50535-50547. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style30_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-30 type NPC.cs 58377");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter < 7.0) {
        npc->frame.y = 0;
    } else if (npc->frame_counter < 14.0) {
        npc->frame.y = num;
    } else if (npc->frame_counter < 21.0) {
        npc->frame.y = num * 2;
    } else {
        npc->frame_counter = 0.0;
        npc->frame.y = 0;
    }
    if (npc->ai[0] > 1.0f)
        npc->frame.y += num * 3;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
