/* Player.dropItemCheck / DropSelectedItem and the throw-control path.
 * Isolated type-B phase player.dropItemCheck: Player.Update still aborts in
 * UpdateBiomes (Player.cs:14188), so this body is the 20793 gate, dropItemCheck
 * Player.cs:3513-3596, DropSelectedItem Player.cs:3598-3660, and the
 * controlThrow/releaseThrow write at Player.cs:21067-21070.
 *
 * Item.NewItem_Inner overlap: spawn uses tr_item_new_item (item_new.c) for the
 * slot pick, dummy slot 400, wet test, and Main.rand velocity draws, then this
 * file replaces the world item with the inventory object and writes drop
 * velocity / noGrabDelay. Recipe.FindRecipes runs on in-world ticks only (the
 * isolated oracle phase snapshot-restores availableRecipe).
 */

#include "terraria/player/player.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <stddef.h>
#include <string.h>

enum {
    TR_PLAYER_INVENTORY_SLOTS = 59,
    TR_PLAYER_MOUSE_SLOT = 58,
    TR_PROJ_WORLD_MAX = 1000,
    TR_ITEM_WORLD_MAX = 400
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

static int load_world_item(tr_tick_sim_t *sim, const char *name, tr_tick_item_t *dst)
{
    tr_ck_value_t *v;

    v = tr_tick_sim_world_field(sim, name);
    if (!v)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED missing %s Player.cs:3513", name);
    if (v->kind == TR_CK_KIND_NULL) {
        tr_item_construct_new(dst);
        return TR_TICK_OK;
    }
    return tr_tick_sim_load_item_object(sim, v, dst);
}

int tr_player_drop_interrupt_animations(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t i;
    int32_t n;
    int rc;

    /* DropSelectedItem_InterruptActionsThatUseAnimations Player.cs:3675. */
    if (p->held_proj >= 0) {
        if (p->held_proj >= sim->projectile_count
            || p->held_proj >= TR_TICK_SIM_PROJECTILE_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED heldProj out of range %d",
                                    (int)p->held_proj);
        if (sim->projectiles[p->held_proj].active
            && sim->projectiles[p->held_proj].owner == p->who_am_i) {
            rc = tr_projectile_kill(sim, &sim->projectiles[p->held_proj]);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    n = sim->projectile_count;
    if (n > TR_PROJ_WORLD_MAX)
        n = TR_PROJ_WORLD_MAX;
    for (i = 0; i < n; i++) {
        tr_tick_projectile_t *pr = &sim->projectiles[i];
        if (pr->active && pr->owner == p->who_am_i
            && (pr->ai_style == 61 || pr->ai_style == 160)) {
            rc = tr_projectile_kill(sim, pr);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int clear_world_item(tr_tick_sim_t *sim, const char *name, const char *cite)
{
    tr_ck_value_t *v;
    tr_tick_item_t empty;

    v = tr_tick_sim_world_field(sim, name);
    if (!v)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED missing %s %s", name, cite);
    if (v->kind == TR_CK_KIND_NULL)
        return TR_TICK_OK;
    tr_item_construct_new(&empty);
    return tr_tick_sim_store_item_object(sim, &empty, v);
}

static int get_item_drop_remainder(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   const tr_tick_item_t *rest, const char *cite)
{
    tr_tick_vec2_t spawn_pos;
    int32_t num;
    int32_t x;
    int32_t y;
    int rc;

    x = tr_f32_to_i32(p->position.x);
    y = tr_f32_to_i32(p->position.y);
    /* Item.NewItem(EntitySource_OverfullInventory, position, width, height,
     * item, noGrabDelay: true) Item.TML.cs:240 clone overload; the world slot
     * keeps the spawn position under the cloned item data. */
    rc = tr_item_new_item_clone(sim, x, y, p->width, p->height, rest, &num);
    if (rc != TR_TICK_OK)
        return rc;
    if (num < 0 || num >= TR_ITEM_WORLD_MAX)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED NewItem slot %d %s", (int)num, cite);
    spawn_pos = sim->items[num].position;
    sim->items[num] = *rest;
    sim->items[num].position = spawn_pos;
    sim->items[num].new_and_shiny = 0;
    return TR_TICK_OK;
}

static int drop_selected_item_slot(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   int32_t player_slot, int32_t inv_slot)
{
    tr_ck_value_t *inv_obj;
    tr_tick_item_t dropped;
    tr_tick_item_t swap_item;
    tr_tick_item_t empty;
    tr_tick_vec2_t spawn_pos;
    int32_t num;
    int32_t x;
    int32_t y;
    int flag = 0;
    int rc;

    /* DropSelectedItem(int, ref Item) Player.cs:3606. */
    if (inv_slot < 0 || inv_slot >= TR_PLAYER_INVENTORY_SLOTS)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DropSelectedItem slot %d Player.cs:3606",
                                (int)inv_slot);
    inv_obj = tr_tick_sim_player_inventory_item(sim, player_slot, inv_slot);
    if (!inv_obj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED inventory[%d] unbound Player.cs:3606",
                                (int)inv_slot);
    dropped = p->inventory[inv_slot];
    /* Player.cs 3609-3617: a favorited item runs GetItem back into the
     * inventory first; the world drop happens only on the leftover stack.
     * GetItemSettings.GetItemInDropItemCheck (GetItemSettings.cs:18) is
     * NoText true / CanGoIntoVoidVault false, the settings tr_player_get_item
     * runs (item_pickup.c). */
    if (dropped.favorited) {
        rc = tr_player_get_item(sim, p->who_am_i, &dropped);
        if (rc != TR_TICK_OK)
            return rc;
        if (inv_slot == TR_PLAYER_MOUSE_SLOT)
            sim->world.mouse_item = dropped;
        if (sim->in_world_tick) {
            rc = tr_tick_player_find_recipes(sim, sim->world.my_player);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (dropped.type == 0)
            flag = 1;
    }
    if (!flag) {
        tr_item_construct_new(&swap_item);
        /* Player.cs 3637-3643: with the mouse item held the swap drops the
         * mouse item and keeps the old slot content in local `item`. */
        if (((sim->world.mouse_right && !p->mouse_interface)
             || !sim->world.player_inventory)
            && sim->world.mouse_item.type > 0 && sim->world.mouse_item.stack > 0) {
            swap_item = dropped;
            dropped = sim->world.mouse_item;
            p->delay_use_item = 1;
            p->control_use_item = 0;
        }
        /* Player.cs 3628: LucyAxeMessage.Create(ThrownAway, Top,
         * (direction * 7, -2)). The popup velocity is drawing state only. */
        if (p->who_am_i == sim->world.my_player && dropped.type == 5095) {
            rc = tr_player_lucy_create(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (dropped.type <= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED DropSelectedItem type %d Player.cs:3632",
                                    (int)dropped.type);

        x = tr_f32_to_i32(p->position.x);
        y = tr_f32_to_i32(p->position.y);
        /* Item.NewItem(source, position, width, height, theItemWeDrop)
         * Item.TML.cs:252: the clone overload skips cachedItemSpawnsByType
         * (Item.cs 50513), then Player.cs:3632-3635 keeps only the spawn
         * position on the clone. */
        rc = tr_item_new_item_clone(sim, x, y, p->width, p->height, &dropped, &num);
        if (rc != TR_TICK_OK)
            return rc;
        if (num < 0 || num >= TR_ITEM_WORLD_MAX)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED NewItem slot %d Player.cs:3632", (int)num);
        spawn_pos = sim->items[num].position;
        sim->items[num] = dropped;
        sim->items[num].position = spawn_pos;
        tr_item_construct_new(&empty);
        rc = tr_tick_sim_store_item_object(sim, &empty, inv_obj);
        if (rc != TR_TICK_OK)
            return rc;
        p->inventory[inv_slot] = empty;
        /* if (slot == 58) Main.mouseItem = new Item() (Player.cs:3636). */
        if (inv_slot == TR_PLAYER_MOUSE_SLOT)
            sim->world.mouse_item = empty;
        if (sim->world.net_mode == 0)
            sim->items[num].no_grab_delay = 100;
        sim->items[num].velocity.y = -2.0f;
        sim->items[num].velocity.x = (float)(4 * p->direction) + p->velocity.x;
        sim->items[num].favorited = 0;
        sim->items[num].new_and_shiny = 0;
        /* Player.cs 3649-3654: with a mouse item still held the slot ref
         * takes the pre-drop content and the mouse item clears silently;
         * otherwise the dropped-item animation runs. */
        if (((sim->world.mouse_right && !p->mouse_interface)
             || !sim->world.player_inventory) && sim->world.mouse_item.type > 0) {
            rc = tr_tick_sim_store_item_object(sim, &swap_item, inv_obj);
            if (rc != TR_TICK_OK)
                return rc;
            p->inventory[inv_slot] = swap_item;
            tr_item_construct_new(&empty);
            sim->world.mouse_item = empty;
        } else {
            p->item_animation = 10;
            p->item_animation_max = 10;
            p->just_dropped_an_item = 1;
            rc = tr_player_drop_interrupt_animations(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* Recipe.FindRecipes Player.cs:3656 (Main.myPlayer's inventory). The
         * isolated phase oracle restores availableRecipe, so only in-world
         * ticks run it. NetMessage Player.cs:3658 is netMode 1. */
        if (sim->in_world_tick) {
            rc = tr_tick_player_find_recipes(sim, sim->world.my_player);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int drop_item_check(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t player_slot)
{
    tr_tick_item_t mouse;
    tr_tick_item_t guide;
    tr_tick_item_t reforge;
    tr_tick_item_t rest;
    tr_tick_item_t selected;
    tr_tick_item_t empty;
    tr_ck_value_t *mouse_slot;
    int32_t sel;
    int flag = 1;
    int rc;

    /* Player.dropItemCheck Player.cs:3513. */
    if (!sim->world.player_inventory)
        p->no_throw = 0;
    if (p->no_throw > 0)
        p->no_throw--;

    /* GetItemSettings.GetItemInDropItemCheck (Player.cs:3521,
     * GetItemSettings.cs:18) is NoText true / CanGoIntoVoidVault false - the
     * settings tr_player_get_item runs (item_pickup.c). */
    rc = load_world_item(sim, "Main.guideItem", &guide);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.cs:3522-3536. */
    if (!sim->world.in_guide_craft_menu && guide.type > 0) {
        guide.position.x = p->position.x + (float)p->width / 2.0f;
        guide.position.y = p->position.y + (float)p->height / 2.0f;
        rest = guide;
        rc = tr_player_get_item(sim, p->who_am_i, &rest);
        if (rc != TR_TICK_OK)
            return rc;
        if (rest.stack > 0) {
            rc = get_item_drop_remainder(sim, p, &rest, "Player.cs:3528");
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = clear_world_item(sim, "Main.guideItem", "Player.cs:3535");
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = load_world_item(sim, "Main.reforgeItem", &reforge);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.cs:3537-3548. */
    if (!sim->world.in_guide_craft_menu && reforge.type > 0) {
        reforge.position.x = p->position.x + (float)p->width / 2.0f;
        reforge.position.y = p->position.y + (float)p->height / 2.0f;
        rest = reforge;
        rc = tr_player_get_item(sim, p->who_am_i, &rest);
        if (rc != TR_TICK_OK)
            return rc;
        if (rest.stack > 0) {
            rc = get_item_drop_remainder(sim, p, &rest, "Player.cs:3543");
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = clear_world_item(sim, "Main.reforgeItem", "Player.cs:3546");
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Main.mouseItem is typed (sim->world.mouse_item). */
    mouse = sim->world.mouse_item;
    if (p->who_am_i == sim->world.my_player) {
        mouse_slot = tr_tick_sim_player_inventory_item(sim, player_slot,
                                                       TR_PLAYER_MOUSE_SLOT);
        if (!mouse_slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED inventory[58] Player.cs:3553");
        rc = tr_tick_sim_store_item_object(sim, &mouse, mouse_slot);
        if (rc != TR_TICK_OK)
            return rc;
        p->inventory[TR_PLAYER_MOUSE_SLOT] = mouse;
    }
    /* Player.cs:3556-3573. */
    if (mouse.type > 0 && mouse.stack > 0) {
        if (!sim->world.game_paused) {
            sim->world.player_tile_target_x = (int32_t)(((float)sim->world.mouse_x
                                          + sim->world.screen_position.x) / 16.0f);
            sim->world.player_tile_target_y = (int32_t)(((float)sim->world.mouse_y
                                          + sim->world.screen_position.y) / 16.0f);
            if (p->grav_dir == -1.0f)
                sim->world.player_tile_target_y = (int32_t)((sim->world.screen_position.y
                                              + (float)sim->world.screen_height
                                              - (float)sim->world.mouse_y) / 16.0f);
        }
        if (p->selected_item != TR_PLAYER_MOUSE_SLOT)
            p->old_select_item = p->selected_item;
        p->selected_item = TR_PLAYER_MOUSE_SLOT;
        flag = 0;
    }
    /* Player.cs:3575. ItemTimeIsZero is itemTime == 0. */
    if (flag && p->selected_item == TR_PLAYER_MOUSE_SLOT
        && p->item_time == 0 && p->item_animation == 0)
        p->selected_item = p->old_select_item;
    /* Player.cs:3576-3590: a mouse item over an open world drops it
     * (noGrabDelay: true, then the TML clone Main.item[num3] = item3.Clone()). */
    if (mouse.type > 0 && !sim->world.player_inventory) {
        mouse.position.x = p->position.x + (float)p->width / 2.0f;
        mouse.position.y = p->position.y + (float)p->height / 2.0f;
        rest = mouse;
        rc = tr_player_get_item(sim, p->who_am_i, &rest);
        if (rc != TR_TICK_OK)
            return rc;
        if (rest.stack > 0) {
            rc = get_item_drop_remainder(sim, p, &rest, "Player.cs:3580");
            if (rc != TR_TICK_OK)
                return rc;
        }
        tr_item_construct_new(&empty);
        sim->world.mouse_item = empty;
        p->inventory[TR_PLAYER_MOUSE_SLOT] = empty;
        if (sim->in_world_tick) {
            rc = tr_tick_player_find_recipes(sim, sim->world.my_player);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    sel = p->selected_item;
    if (sel < 0 || sel >= TR_PLAYER_INVENTORY_SLOTS)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED selectedItem %d Player.cs:3591", (int)sel);
    selected = p->inventory[sel];

    /* Player.cs:3591. DropSelectedItem() picks the mouse slot when a mouse
     * item is held (Player.cs:3601-3605). */
    if (p->no_throw <= 0
        && ((p->control_throw && p->release_throw && !selected.favorited
             && selected.type > 0 && !sim->world.drawing_player_chat)
            || (((sim->world.mouse_right && !p->mouse_interface
                  && sim->world.mouse_right_release)
                 || !sim->world.player_inventory)
                && sim->world.mouse_item.type > 0
                && sim->world.mouse_item.stack > 0))) {
        if (sim->world.mouse_item.type > 0 && sim->world.mouse_item.stack > 0)
            rc = drop_selected_item_slot(sim, p, player_slot,
                                         TR_PLAYER_MOUSE_SLOT);
        else
            rc = drop_selected_item_slot(sim, p, player_slot, sel);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (sim->world.game_paused && p->selected_item == TR_PLAYER_MOUSE_SLOT)
        p->selected_item = p->old_select_item;
    return TR_TICK_OK;
}

int tr_tick_player_drop_item_check(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!p->active)
        return TR_TICK_OK;
    /* Player.Update Player.cs:20520-20530. Isolated phase does not run
     * Ghost / UpdateDead. */
    if (p->ghost)
        return TR_TICK_OK;
    if (p->dead)
        return TR_TICK_OK;
    /* The control clearing of Player.cs:21054-21064 sits in the local input
     * block a film-controlled player skips (LuminiteTickHarness
     * ApplyFilmQuickKeys runs only the quick keys and dropItemCheck). */
    if ((p->frozen || p->webbed || p->stoned) && !p->is_controlled_by_film)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED frozen/webbed/stoned throw Player.cs:21055");

    /* Player.Update Player.cs:20793. ItemTimeIsZero is itemTime == 0. */
    if (p->item_animation == 0 && p->item_time == 0 && p->reuse_delay == 0) {
        rc = drop_item_check(sim, p, slot);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Player.Update Player.cs:21067. */
    if (!p->control_throw)
        p->release_throw = 1;
    else
        p->release_throw = 0;
    return TR_TICK_OK;
}
