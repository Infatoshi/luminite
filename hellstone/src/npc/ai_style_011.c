/* Exact port of the inline aiStyle 11 body (Skeletron head).
 * Oracle: NPC.cs 14474-14754. Census ai_styles.json style=11.
 * Types 35 Skeletron Head and 68 Dungeon Guardian.
 * Fixtures reach type 35 hover, far-side, spin wind-up, and first spin.
 * Hand NewNPC, expert skull shots, getGoodWorld minions, day enrage,
 * and despawn stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style11_types[] = {
    35, 68
};

int tr_npc_style11_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style11_types) / sizeof(k_style11_types[0]); i++) {
        if (k_style11_types[i] == type)
            return 1;
    }
    return 0;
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

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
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
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs 14740");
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

static int dust_style11_head(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 14740-14744. NewDust is culled; callers still write
     * Main.dust[6000]. Dust.cs 164. */
    int32_t idx;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    float px;
    float py;

    px = npc->position.x + (float)(npc->width / 2) - 15.0f
        - npc->velocity.x * 5.0f;
    py = npc->position.y + (float)npc->height - 2.0f;
    rc = dust_new_culled(sim, px, py, &idx);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot) {
        f = ck_obj_field(slot, "noGravity");
        if (f && f->kind == TR_CK_KIND_BOOL)
            f->b = 1u;
        f = ck_obj_field(slot, "velocity");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            f->u.vec2.x *= 1.3f;
            f->u.vec2.x += npc->velocity.x * 0.4f;
            f->u.vec2.y += 2.0f + npc->velocity.y;
        }
    }
    (void)idx;
    return TR_TICK_OK;
}

static int dust_style11_body(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 14745-14751. Two NewDust writes land on slot 6000. */
    int32_t idx;
    int32_t n;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;

    for (n = 0; n < 2; n++) {
        rc = dust_new_culled(sim, npc->position.x, npc->position.y + 120.0f,
                             &idx);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_slot6000(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot) {
            f = ck_obj_field(slot, "noGravity");
            if (f && f->kind == TR_CK_KIND_BOOL)
                f->b = 1u;
            f = ck_obj_field(slot, "velocity");
            if (f && f->kind == TR_CK_KIND_VEC2) {
                f->u.vec2.x -= npc->velocity.x;
                f->u.vec2.y -= npc->velocity.y;
                f->u.vec2.y += 5.0f;
            }
        }
    }
    (void)idx;
    return TR_TICK_OK;
}

static int attack_damage_lerp(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              float normal, float expert, int32_t *out)
{
    /* NPC.GetAttackDamage_LerpBetweenFinalValues. NPC.cs 1179-1185.
     * Classic amount is 0, so the result is (int)normalDamage. */
    if (sim->world.override_for_expert_mode)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented expert GetAttackDamage NPC.cs 1181");
    if (npc->strength_multiplier != 1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented journey GetAttackDamage NPC.cs 1182");
    (void)expert;
    *out = tr_f32_to_i32(normal);
    return TR_TICK_OK;
}

static int count_hands(tr_tick_sim_t *sim, int32_t type, int32_t *out)
{
    /* NPC.cs 14514-14517. Hands are type + 1 (36 for Skeletron). */
    int32_t n;
    int32_t i;
    int32_t count = 0;

    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type + 1)
            count++;
    }
    *out = count;
    return TR_TICK_OK;
}

int tr_npc_ai_style_011(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t ti;
    int32_t num149;
    int32_t n = 0;
    tr_tick_player_t *pl;
    float num161;
    float num162;
    float num163;
    float num164;
    float num172;
    float num173;
    float num174;
    float num175;
    float vector20_x;
    float vector20_y;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_011 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_011 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style11_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=11 NPC.cs 14475",
                                (int)type);

    /* NPC.cs 14476-14477. */
    npc->reflects_projectiles = 0;
    npc->defense = npc->def_defense;

    /* NPC.cs 14478-14494. First tick spawns two hands via NewNPC. */
    if (npc->ai[0] == 0.0f && sim->world.net_mode != 1) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[0] = 1.0f;
        if (type != 68) {
            /* Two Skeletron Hands. NPC.cs 14481-14492 (critters lane). */
            int32_t k;
            for (k = 0; k < 2; k++) {
                int32_t slot = -1;
                rc = tr_npc_new(sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)),
                                tr_f32_to_i32(npc->position.y) + npc->height / 2, 36,
                                npc->who_am_i, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_011 hand slot NPC.cs 14482");
                sim->npcs[slot].ai[0] = k == 0 ? -1.0f : 1.0f;
                sim->npcs[slot].ai[1] = (float)npc->who_am_i;
                if (k == 1)
                    sim->npcs[slot].ai[3] = 150.0f;
                sim->npcs[slot].target = npc->target;
                sim->npcs[slot].net_update = 1;
            }
        }
    }

    /* NPC.cs 14496-14499. PlaySound is presentation under dedServ. */
    if ((type == 68 || sim->world.net_mode == 1) && npc->local_ai[0] == 0.0f)
        npc->local_ai[0] = 1.0f;

    /* NPC.cs 14501-14505. target 255 is the NewNPC default dummy slot. */
    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_011 missing player NPC.cs 14501");
    if (pl->dead
        || fabsf(npc->position.x - pl->position.x) > 2000.0f
        || fabsf(npc->position.y - pl->position.y) > 2000.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_011 missing player NPC.cs 14503");
        if (pl->dead
            || fabsf(npc->position.x - pl->position.x) > 2000.0f
            || fabsf(npc->position.y - pl->position.y) > 2000.0f)
            npc->ai[1] = 3.0f;
    }

    /* NPC.cs 14507-14510. Day / Dungeon Guardian enrage. PlaySound skipped. */
    if ((type == 68 || is_it_day(sim))
        && npc->ai[1] != 3.0f && npc->ai[1] != 2.0f) {
        npc->ai[1] = 2.0f;
    }

    /* NPC.cs 14512-14558. Hand-count bookkeeping and expert skull shots. */
    num149 = 0;
    if (expert_mode(sim)) {
        rc = count_hands(sim, type, &num149);
        if (rc != TR_TICK_OK)
            return rc;
        npc->defense += num149 * 25;
        if ((num149 < 2
             || (double)npc->life < (double)npc->life_max * 0.75)
            && npc->ai[1] == 0.0f) {
            float num151 = 80.0f;
            if (num149 == 0)
                num151 /= 2.0f;
            if (sim->world.get_good_world)
                num151 *= 0.8f;
            if (sim->world.net_mode != 1
                && fmodf(npc->ai[2], num151) == 0.0f)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_011 expert skull NPC.cs 14529");
        }
    }

    if (npc->ai[1] == 0.0f) {
        /* Hover. NPC.cs 14560-14623. */
        npc->damage = npc->def_damage;
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 800.0f) {
            npc->ai[2] = 0.0f;
            npc->ai[1] = 1.0f;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
        }

        npc->rotation = npc->velocity.x / 15.0f;
        num161 = 0.02f;
        num162 = 2.0f;
        num163 = 0.05f;
        num164 = 8.0f;
        if (expert_mode(sim)) {
            num161 = 0.03f;
            num162 = 4.0f;
            num163 = 0.07f;
            num164 = 9.5f;
        }
        if (sim->world.get_good_world) {
            num161 += 0.01f;
            num162 += 1.0f;
            num163 += 0.05f;
            num164 += 2.0f;
        }

        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_011 missing player NPC.cs 14589");

        if (npc->position.y > pl->position.y - 250.0f) {
            if (npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.98f;
            npc->velocity.y -= num161;
            if (npc->velocity.y > num162)
                npc->velocity.y = num162;
        } else if (npc->position.y < pl->position.y - 250.0f) {
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.98f;
            npc->velocity.y += num161;
            if (npc->velocity.y < 0.0f - num162)
                npc->velocity.y = 0.0f - num162;
        }

        if (npc->position.x + (float)(npc->width / 2)
            > pl->position.x + (float)(pl->width / 2)) {
            if (npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.98f;
            npc->velocity.x -= num163;
            if (npc->velocity.x > num164)
                npc->velocity.x = num164;
        }

        if (npc->position.x + (float)(npc->width / 2)
            < pl->position.x + (float)(pl->width / 2)) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.98f;
            npc->velocity.x += num163;
            if (npc->velocity.x < 0.0f - num164)
                npc->velocity.x = 0.0f - num164;
        }
    } else if (npc->ai[1] == 1.0f) {
        /* Spin. NPC.cs 14624-14717. */
        if (sim->world.get_good_world)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_011 getGoodWorld spin NPC.cs 14625");

        npc->defense -= 10;
        npc->ai[2] += 1.0f;
        /* NPC.cs 14654-14655. PlaySound is presentation under dedServ. */
        if (npc->ai[2] >= 400.0f) {
            npc->ai[2] = 0.0f;
            npc->ai[1] = 0.0f;
        }

        npc->rotation += (float)npc->direction * 0.3f;
        vector20_x = npc->position.x + (float)npc->width * 0.5f;
        vector20_y = npc->position.y + (float)npc->height * 0.5f;
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_011 missing player NPC.cs 14664");
        num172 = pl->position.x + (float)(pl->width / 2) - vector20_x;
        num173 = pl->position.y + (float)(pl->height / 2) - vector20_y;
        num174 = (float)sqrt((double)(num172 * num172 + num173 * num173));
        num175 = 1.5f;
        rc = attack_damage_lerp(sim, npc, (float)npc->def_damage,
                                (float)npc->def_damage * 1.3f, &n);
        if (rc != TR_TICK_OK)
            return rc;
        npc->damage = n;
        if (expert_mode(sim))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_011 expert spin NPC.cs 14669");
        if (sim->world.get_good_world)
            num175 *= 1.3f;

        num174 = num175 / num174;
        npc->velocity.x = num172 * num174;
        npc->velocity.y = num173 * num174;
    } else if (npc->ai[1] == 2.0f) {
        /* Day enrage: spin straight at the player. NPC.cs 14718-14729. */
        float vx;
        float vy;
        float num176;
        float num177;
        float num178;
        npc->damage = 1000;
        npc->defense = 9999;
        npc->rotation += (float)npc->direction * 0.3f;
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        num176 = pl->position.x + (float)(pl->width / 2) - vx;
        num177 = pl->position.y + (float)(pl->height / 2) - vy;
        num178 = (float)sqrt((double)(num176 * num176 + num177 * num177));
        num178 = 8.0f / num178;
        npc->velocity.x = num176 * num178;
        npc->velocity.y = num177 * num178;
    } else if (npc->ai[1] == 3.0f) {
        /* Despawn: sink and let timeLeft run out. NPC.cs 14730-14737. */
        npc->velocity.y += 0.1f;
        if (npc->velocity.y < 0.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.x *= 0.95f;
        tr_npc_encourage_despawn(npc, 50);
    }

    /* NPC.cs 14739-14752. Classic / remaining-hands dust. */
    if (npc->ai[1] != 2.0f && npc->ai[1] != 3.0f && type != 68
        && (num149 != 0 || !expert_mode(sim))) {
        rc = dust_style11_head(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_style11_body(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style11(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Types 35 and 68 have no VanillaFindFrame case. NPC.cs 50557 switch. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style11_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-11 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
