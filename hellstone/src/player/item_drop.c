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

static int drop_selected_item_slot(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   int32_t player_slot, int32_t inv_slot)
{
    tr_ck_value_t *inv_obj;
    tr_tick_item_t dropped;
    tr_tick_item_t empty;
    tr_tick_vec2_t spawn_pos;
    int32_t num;
    int32_t x;
    int32_t y;
    int rc;
    size_t cache_n;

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
    if (dropped.favorited)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DropSelectedItem favorited GetItem Player.cs:3609");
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
    /* Clone path skips cachedItemSpawnsByType. Item.TML.cs:235 / Item.cs:50520. */
    cache_n = sizeof(sim->world.item_cached_item_spawns_by_type)
        / sizeof(sim->world.item_cached_item_spawns_by_type[0]);
    if (dropped.type >= 0 && (size_t)dropped.type < cache_n
        && sim->world.item_cached_item_spawns_by_type[dropped.type] != -1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED NewItem clone vs cache type=%d Item.cs:50520",
                                (int)dropped.type);

    /* Item.NewItem(source, position, width, height, theItemWeDrop) Item.TML.cs:252.
     * Clone then overwrite with the inventory object. Player.cs:3632-3635. */
    rc = tr_item_new_item(sim, x, y, p->width, p->height, dropped.type,
                          dropped.stack, 0, &num);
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
    if (inv_slot == TR_PLAYER_MOUSE_SLOT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DropSelectedItem mouseItem reset Player.cs:3636");
    if (sim->world.net_mode == 0)
        sim->items[num].no_grab_delay = 100;
    sim->items[num].velocity.y = -2.0f;
    sim->items[num].velocity.x = (float)(4 * p->direction) + p->velocity.x;
    sim->items[num].favorited = 0;
    sim->items[num].new_and_shiny = 0;
    /* Mouse-item swap Player.cs:3647 is gated on mouseItem.type > 0. */
    p->item_animation = 10;
    p->item_animation_max = 10;
    p->just_dropped_an_item = 1;
    rc = tr_player_drop_interrupt_animations(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Recipe.FindRecipes Player.cs:3656 (Main.myPlayer's inventory). The
     * isolated phase oracle restores availableRecipe, so only in-world ticks
     * run it. NetMessage Player.cs:3658 is netMode 1. */
    if (sim->in_world_tick)
        return tr_tick_player_find_recipes(sim, sim->world.my_player);
    return TR_TICK_OK;
}

static int drop_item_check(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t player_slot)
{
    tr_tick_item_t mouse;
    tr_tick_item_t guide;
    tr_tick_item_t reforge;
    tr_tick_item_t selected;
    tr_ck_value_t *mouse_slot;
    int32_t sel;
    int rc;

    /* Player.dropItemCheck Player.cs:3513. */
    if (!sim->world.player_inventory)
        p->no_throw = 0;
    if (p->no_throw > 0)
        p->no_throw--;

    rc = load_world_item(sim, "Main.guideItem", &guide);
    if (rc != TR_TICK_OK)
        return rc;
    if (guide.type > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED dropItemCheck guideItem Player.cs:3522");
    rc = load_world_item(sim, "Main.reforgeItem", &reforge);
    if (rc != TR_TICK_OK)
        return rc;
    if (reforge.type > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED dropItemCheck reforgeItem Player.cs:3537");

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
    if (mouse.type > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED dropItemCheck mouseItem type %d Player.cs:3556",
                                (int)mouse.type);

    sel = p->selected_item;
    if (sel < 0 || sel >= TR_PLAYER_INVENTORY_SLOTS)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED selectedItem %d Player.cs:3591", (int)sel);
    selected = p->inventory[sel];

    /* Player.cs:3591 throw path. mouseItem.type is 0 so the mouse-right
     * / !playerInventory clause is false. */
    if (p->control_throw && p->release_throw && !selected.favorited
        && selected.type > 0 && !sim->world.drawing_player_chat
        && p->no_throw <= 0) {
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
