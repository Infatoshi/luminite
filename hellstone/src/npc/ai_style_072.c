/* Exact port of the inline aiStyle 72 body (bubble shield).
 * Oracle: NPC.cs 25413-25431. Census ai_styles.json style=72.
 * Type 384 Martian Officer bubble. Unknown types fail closed.
 * Lighting.AddLight is presentation. HitEffect death dust is screen-culled
 * under netMode 0 (Dust.cs 144-165); callers still write Main.dust[6000]. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style72_types[] = {
    384
};

int tr_npc_style72_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style72_types) / sizeof(k_style72_types[0]); i++) {
        if (k_style72_types[i] == type)
            return 1;
    }
    return 0;
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-78. width/2 is integer division. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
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
                           int32_t line)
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

static void dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

/* VanillaHitEffect type 384 death. NPC.cs 68432-68445.
 * HitEffect() defaults hitDirection=0, dmg=10. NPC.cs 66043-66054. */
static int hit_effect_384(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int i;
    int rc;
    tr_ck_value_t *slot;

    if (!npc->active)
        return TR_TICK_OK;
    if (npc->life > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect living type 384 NPC.cs 68433");
    for (i = 0; i < 70; i++) {
        rc = dust_new_culled(sim, npc->position.x, npc->position.y, 68442);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_slot6000(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        dust_set_f32(slot, "scale", 0.5f);
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_072(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t parent_i;
    const tr_tick_npc_t *parent;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 72 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 72 has no checkpoint");
    if (!tr_npc_style72_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=72 NPC.cs 25413",
                                (int)npc->type);

    /* NPC.cs 25415-25430. Only type 384 is registered. */
    parent_i = tr_f32_to_i32(npc->ai[0]);
    if (parent_i < 0 || parent_i >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_072 parent index %d NPC.cs 25416",
                                (int)parent_i);
    if (parent_i >= sim->npc_count) {
        npc->life = 0;
        rc = hit_effect_384(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
        return TR_TICK_OK;
    }
    parent = &sim->npcs[parent_i];
    if (parent->active && parent->type == 383) {
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->position.x = entity_center_x(parent->position.x, parent->width)
            - (float)(npc->width / 2);
        npc->position.y = entity_center_y(parent->position.y, parent->height)
            - (float)(npc->height / 2);
        npc->gfx_off_y = parent->gfx_off_y;
        /* Lighting.AddLight is presentation. NPC.cs 25423. */
        return TR_TICK_OK;
    }
    npc->life = 0;
    rc = hit_effect_384(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    npc->active = 0;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style72(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame has no case 384; only the netOffset sandwich
     * at NPC.cs 50537 / 58685 runs. */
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
    if (!tr_npc_style72_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-72 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
