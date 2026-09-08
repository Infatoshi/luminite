/* Exact port of the inline aiStyle 56 body (dungeon spirit).
 * Oracle: NPC.cs 23454-23475. Census ai_styles.json style=56 DungeonSpirit.
 * Type 288 Dungeon Spirit. Dust.NewDust is culled off-screen / netMode 2
 * before RNG; the sentinel slot is still written. NPC.cs 23468-23473. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"

#include <math.h>
#include <string.h>

static const int32_t k_style56_types[] = {
    288
};

int tr_npc_style56_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style56_types) / sizeof(k_style56_types[0]); i++) {
        if (k_style56_types[i] == type)
            return 1;
    }
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center.X. Entity.cs 75-77. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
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

static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    /* Dust.NewDust. Dust.cs 145-165. netMode 2, paused, gen, and the
     * screen rectangle return 6000 with no RNG. */
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return 6000;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10)
        return 6000;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs 23469");
}

static int dust_sentinel_spirit(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *dusts;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int32_t i;

    /* Culled NewDust still writes Main.dust[6000]. Dust.cs 164.
     * NPC.cs 23469-23473. */
    if (!sim->ck)
        return TR_TICK_OK;
    sec = &sim->ck->bin_section[TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS];
    dusts = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            dusts = &sec->fields[i].value;
            break;
        }
    }
    if (!dusts)
        dusts = ck_named(sec, "Main.dust");
    if (!dusts)
        return TR_TICK_OK;
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind NPC.cs 23469");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length NPC.cs 23469");
    slot = &dusts->u.seq.items[6000];
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity NPC.cs 23471");
    f->u.vec2.x *= 0.1f;
    f->u.vec2.y *= 0.1f;
    f = ck_obj_field(slot, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = 1.3f;
    f = ck_obj_field(slot, "noGravity");
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = 1u;
    return TR_TICK_OK;
}

int tr_npc_ai_style_056(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t ti;
    tr_tick_player_t *pl;
    float vector109_x;
    float vector109_y;
    float num872;
    float num873;
    float num874;
    float num875;
    float dust_x;
    float dust_y;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_056 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_056 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style56_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=56 NPC.cs 23454",
                                (int)type);

    /* NPC.cs 23456. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_056 missing player NPC.cs 23458");

    /* NPC.cs 23457-23467. Center is Entity.Center. Entity.cs 75-77. */
    vector109_x = npc_center_x(npc);
    vector109_y = npc_center_y(npc);
    num872 = player_center_x(pl) - vector109_x;
    num873 = player_center_y(pl) - vector109_y;
    num874 = (float)sqrt((double)(num872 * num872 + num873 * num873));
    num875 = 12.0f;
    num874 = num875 / num874;
    num872 *= num874;
    num873 *= num874;
    npc->velocity.x = (npc->velocity.x * 100.0f + num872) / 101.0f;
    npc->velocity.y = (npc->velocity.y * 100.0f + num873) / 101.0f;
    /* (float)Math.Atan2 then subtract 1.57f. NPC.cs 23467. */
    npc->rotation = (float)atan2((double)num873, (double)num872) - 1.57f;

    /* NPC.cs 23468-23474. position += netOffset around NewDust. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    dust_x = npc->position.x;
    dust_y = npc->position.y;
    rc = dust_new_culled(sim, dust_x, dust_y);
    if (rc != 6000) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
    rc = dust_sentinel_spirit(sim);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style56(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 288. NPC.cs 55219-55227. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (!tr_npc_style56_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-56 type NPC.cs 55219");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 6.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    count = sim->world.npc_frame_count[type];
    if (npc->frame.y >= num * count)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
