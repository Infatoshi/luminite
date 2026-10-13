/* Exact port of the inline aiStyle 72 body (bubble shield).
 * Oracle: NPC.cs 25413-25431. Census ai_styles.json style=72.
 * Type 384 Martian Officer bubble. Unknown types fail closed.
 * Lighting.AddLight is presentation. HitEffect death dust is screen-culled
 * under netMode 0 (Dust.cs 144-165); callers still write Main.dust[6000]. */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/world/dust_update.h"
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


static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
/* Dust.NewDust through the shared pool; *out is Main.dust[slot] (6000 when
 * culled). Critters lane. */
static int dust_real(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type,
                     float sx, float sy, int32_t alpha, float scale, tr_ck_value_t **out,
                     int32_t *out_ds)
{
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, x, y, w, h, type, sx, sy, alpha, 0, 0, 0, 0, scale, &ds);
    *out = tr_npc_dust_obj(sim, ds);
    *out_ds = ds;
    return rc;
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
    int32_t ds;

    if (!npc->active)
        return TR_TICK_OK;
    if (npc->life > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect living type 384 NPC.cs 68433");
    for (i = 0; i < 70; i++) {
        rc = dust_real(sim, npc->position.x, npc->position.y, npc->width, npc->height, 226, -2.5f * (float)0, -2.5f, 0, 1.0f, &slot, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        dust_set_f32(slot, "scale", 0.5f);
        /* The tree pool is still the live copy; mirror the slot into
         * sim->dust[] for the typed readers landing later. */
        rc = tr_world_dust_typed_sync_slot(sim, ds);
        if (rc != TR_TICK_OK)
            return rc;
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
        /* NPC.cs 25423. */
        return tr_light_add(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16, (int32_t)(npc->position.y + (float)(npc->height / 2) + 0.0f) / 16, 0.1f, 0.5f, 0.7f);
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
