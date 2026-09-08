/* Exact port of Projectile.VanillaAI aiStyle 185 (ProjAIStyleID.LifeDrain).
 * Oracle: Projectile.cs 28788-28790 dispatch and AI_185_LifeDrain at
 * 30024-30053. Census ai_styles.json projectile style=185 type 476.
 * Unknown types fail closed. No Main.rand draws. Dust, light, and sound
 * are absent from this body; presentation paths stay skipped under
 * Main.dedServ. Kill has no type-local visual for 476.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

enum { TR_ITEM_BOOK_STAFF = 3852 };

static const int32_t k_style185_types[] = { 476 };

int tr_projectile_style185_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style185_types) / sizeof(k_style185_types[0]); i++) {
        if (k_style185_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    /* Microsoft.Xna.Framework.Rectangle.Intersects. */
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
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

static int selected_item_fields(tr_tick_sim_t *sim, int32_t owner, int32_t selected,
                                int32_t *item_type, int32_t *item_mana)
{
    tr_ck_value_t *pl;
    tr_ck_value_t *inv;
    tr_ck_value_t *item;
    tr_ck_value_t *v;

    /* Player.inventory is captured but not flattened into the typed sim. */
    if (!sim->ck || !sim->ck->players.objects)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_185 inventory missing Player.TML.cs 559");
    if (owner < 0 || owner >= sim->player_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_185 owner=%d Projectile.cs 30029",
                                (int)owner);
    pl = &sim->ck->players.objects[owner];
    inv = ck_obj_field(pl, "inventory");
    if (!inv || (inv->kind != TR_CK_KIND_ARRAY && inv->kind != TR_CK_KIND_LIST))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_185 inventory not an array Player.TML.cs 559");
    if (selected < 0 || selected >= inv->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_185 selectedItem=%d Player.TML.cs 559",
                                (int)selected);
    item = &inv->u.seq.items[selected];
    v = ck_obj_field(item, "type");
    if (!v || v->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_185 item.type missing Player.TML.cs 533");
    *item_type = v->u.i32;
    v = ck_obj_field(item, "mana");
    if (!v || v->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_185 item.mana missing Player.TML.cs 545");
    *item_mana = v->u.i32;
    return TR_TICK_OK;
}

static int check_mana_pay(tr_tick_sim_t *sim, tr_tick_player_t *pl, int32_t owner)
{
    int32_t item_type = 0;
    int32_t item_mana = 0;
    int32_t amount;
    float reduce;
    float mult;
    int rc;

    /* Player.CheckMana(inventory[selectedItem], pay: true).
     * Player.TML.cs 559-589. GetManaCost at 533-546. CombinedHooks is a
     * no-op without mods. */
    rc = selected_item_fields(sim, owner, pl->selected_item, &item_type, &item_mana);
    if (rc != TR_TICK_OK)
        return rc;

    reduce = pl->mana_cost;
    mult = 1.0f;
    if (pl->space_gun && tr_item_sets_is_space_gun(item_type))
        mult = 0.0f;
    if (item_type == TR_ITEM_BOOK_STAFF && pl->alt_function_use == 2)
        mult = 2.0f;
    amount = tr_f32_to_i32((float)item_mana * reduce * mult);
    if (amount < 0)
        amount = 0;

    if (pl->stat_mana >= amount) {
        /* CombinedHooks.OnConsumeMana is empty without mods. */
        pl->stat_mana -= amount;
        return TR_TICK_OK;
    }
    if (pl->mana_flower) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented CheckMana QuickMana Player.TML.cs 577");
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_185(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    int32_t i;
    int flag;
    int32_t px;
    int32_t py;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 185 has no sim");
    if (!tr_projectile_style185_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_185 type=%d Projectile.cs 30024",
                                (int)proj->type);
    }

    /* Projectile.cs 30026. */
    if (sim->world.my_player != proj->owner || proj->local_ai[0] != 0.0f)
        return TR_TICK_OK;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_185 owner=%d Projectile.cs 30029",
                                (int)owner);
    }
    pl = &sim->players[owner];

    /* Projectile.cs 30031-30037. Entity.Hitbox is (int)position, width, height.
     * Entity.cs 166-168. */
    px = tr_f32_to_i32(proj->position.x);
    py = tr_f32_to_i32(proj->position.y);
    flag = 0;
    for (i = 0; i < TR_TICK_CS_MAX_NPCS && i < sim->npc_count; i++) {
        tr_tick_npc_t *npc = &sim->npcs[i];
        if (!npc->active)
            continue;
        if (npc->town_npc)
            continue;
        if (npc->dont_take_damage)
            continue;
        if (npc->friendly)
            continue;
        if (rect_intersects(px, py, proj->width, proj->height,
                            tr_f32_to_i32(npc->position.x),
                            tr_f32_to_i32(npc->position.y),
                            npc->width, npc->height)) {
            flag = 1;
            break;
        }
    }

    /* Projectile.cs 30039-30047. PvP search only when no NPC hit. */
    if (!flag) {
        for (i = 0; i < TR_TICK_CS_MAX_PLAYERS && i < sim->player_count; i++) {
            tr_tick_player_t *other = &sim->players[i];
            if (!other->active)
                continue;
            if (other->who_am_i == pl->who_am_i)
                continue;
            if (!other->hostile)
                continue;
            if (other->immune)
                continue;
            if (other->dead)
                continue;
            if (other->team == pl->team)
                continue;
            if (rect_intersects(px, py, proj->width, proj->height,
                                tr_f32_to_i32(other->position.x),
                                tr_f32_to_i32(other->position.y),
                                other->width, other->height)) {
                flag = 1;
                break;
            }
        }
    }

    /* Projectile.cs 30049-30052. */
    if (flag) {
        rc = check_mana_pay(sim, pl, owner);
        if (rc != TR_TICK_OK)
            return rc;
        proj->local_ai[0] = 1.0f;
    }
    return TR_TICK_OK;
}
