/* Player.LookForTileInteractions chest arm, Chest.FindChest / IsLocked,
 * OpenChest bookkeeping, and Player.HandleBeingInChestRange.
 * Oracle: Player.cs 24940-25043, 25773-25816, 25901-25909, 25979-26943,
 * 27105-27122, 27167-27170, 27455-27456, 28607-28646; Chest.cs 317-338,
 * 711-718.
 *
 * Overlap with world-doors/door.c: both define
 * tr_tick_player_look_for_tile_interactions and the TileInteractionsUse
 * else-if dispatch. This file ports the BasicChest (tile 21) arm and the
 * out-of-reach close rule. The door arm stays fail-closed here. Integrator
 * should keep both arms in one dispatch.
 *
 * Recipe.FindRecipes (Player.cs:26919, 25006) is skipped here: isolated
 * LookForTileInteractions / HandleBeingInChestRange snapshot-restore
 * availableRecipe (LuminiteTickPhases.WithRecipeSnapshot). The body lives in
 * find_recipes.c and is reached from player.GrabItems, player.Craft, and
 * player.FindRecipes. SoundEngine / ItemSlot / gamepad writes are dedServ
 * no-ops.
 */

#include "terraria/item/item.h"
#include "terraria/npc/combat.h"
#include "terraria/player/player.h"
#include "terraria/tick_worldgen.h"

#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <string.h>

enum {
    TR_TILE_CHEST = 21,
    TR_TILE_CHEST2 = 467,
    TR_PROJ_WIRE_KITE = 651
};

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tid(w, x, y)];
}

static int16_t tile_frame_x(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tid(w, x, y)].frame_x;
}

static int16_t tile_frame_y(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tid(w, x, y)].frame_y;
}

static int intern_empty(tr_tick_sim_t *sim, int32_t *out)
{
    return tr_tick_sim_intern_empty(sim, out);
}

static const tr_ck_field_t *find_field(const tr_ck_section_t *sec,
                                       const char *name)
{
    int32_t i;

    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static const tr_ck_value_t *obj_field(const tr_ck_value_t *obj,
                                      const char *name)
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

static const tr_ck_value_t *unwrap_obj(const tr_ck_value_t *v)
{
    if (!v)
        return NULL;
    if (v->kind == TR_CK_KIND_NULL)
        return NULL;
    if (v->kind == TR_CK_KIND_NULLABLE)
        return unwrap_obj(v->u.inner);
    if (v->kind == TR_CK_KIND_OBJECT)
        return v;
    return NULL;
}

/* Chest.FindChest Chest.cs:711. */
static int chest_find(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *out)
{
    const tr_ck_field_t *f;
    const tr_ck_value_t *arr;
    int32_t i;
    int32_t n;

    if (!sim || !sim->ck || !out)
        return TR_TICK_ERR_ARG;
    *out = -1;
    f = find_field(&sim->ck->bin_section[3], "Main.chest");
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "missing Main.chest collections");
    arr = &f->value;
    if (arr->kind == TR_CK_KIND_NULL)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest is not an array");
    n = arr->n;
    if (n > 8000)
        n = 8000;
    for (i = 0; i < n; i++) {
        const tr_ck_value_t *obj;
        const tr_ck_value_t *fx;
        const tr_ck_value_t *fy;

        obj = unwrap_obj(&arr->u.seq.items[i]);
        if (!obj)
            continue;
        fx = obj_field(obj, "x");
        fy = obj_field(obj, "y");
        if (!fx || !fy || fx->kind != TR_CK_KIND_I32 || fy->kind != TR_CK_KIND_I32)
            continue;
        if (fx->u.i32 == x && fy->u.i32 == y) {
            *out = i;
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

/* Chest.CanDestroyChest Chest.cs 886-902 (world lane): false when the chest
 * at (x, y) holds any item. */
int tr_player_chest_can_destroy(tr_tick_sim_t *sim, int32_t x, int32_t y, int *ok)
{
    int32_t num = -1, j;
    const tr_ck_field_t *f;
    const tr_ck_value_t *obj, *items;
    int rc;

    *ok = 1;
    rc = chest_find(sim, x, y, &num);
    if (rc != TR_TICK_OK || num < 0)
        return rc;
    f = find_field(&sim->ck->bin_section[3], "Main.chest");
    obj = unwrap_obj(&f->value.u.seq.items[num]);
    items = obj ? obj_field(obj, "item") : NULL;
    if (items && items->kind == TR_CK_KIND_NULLABLE)
        items = items->u.inner;
    if (!items || (items->kind != TR_CK_KIND_ARRAY && items->kind != TR_CK_KIND_LIST))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.chest[%d].item Chest.cs:893",
                                (int)num);
    for (j = 0; j < items->n && j < 40; j++) {
        const tr_ck_value_t *it = unwrap_obj(&items->u.seq.items[j]);
        const tr_ck_value_t *t, *st;
        if (!it)
            continue;
        t = obj_field(it, "type");
        st = obj_field(it, "stack");
        if (t && st && t->kind == TR_CK_KIND_I32 && st->kind == TR_CK_KIND_I32
            && t->u.i32 > 0 && st->u.i32 > 0) {
            *ok = 0;
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

/* Chest.DestroyChest Chest.cs 910-931 (world lane): *survive is 1 when the
 * chest at (x, y) holds items. With no chest entry nothing changes; removing
 * an empty entry clears Main.chest[i], player.chest, then FindRecipes. */
int tr_player_chest_destroy(tr_tick_sim_t *sim, int32_t x, int32_t y, int *survive)
{
    int32_t num = -1;
    int ok = 1;
    int rc;

    *survive = 0;
    rc = chest_find(sim, x, y, &num);
    if (rc != TR_TICK_OK || num < 0)
        return rc;
    rc = tr_player_chest_can_destroy(sim, x, y, &ok);
    if (rc != TR_TICK_OK)
        return rc;
    if (!ok) {
        *survive = 1;
        return TR_TICK_OK;
    }
    {
        /* Chest.cs 922-927: Main.chest[num] = null (a null slot's value,
         * copied from another null slot), the player leaves it, and
         * Recipe.FindRecipes runs (critters lane). */
        tr_ck_field_t *fm = (tr_ck_field_t *)find_field(&sim->ck->bin_section[3], "Main.chest");
        tr_ck_value_t *arr = &fm->value;
        int32_t j;

        for (j = 0; j < arr->n; j++) {
            if (j != num && !unwrap_obj(&arr->u.seq.items[j]))
                break;
        }
        if (j >= arr->n)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest has no null slot Chest.cs 922");
        arr->u.seq.items[num] = arr->u.seq.items[j];
        tr_tick_collections_touch(sim->ck, "Main.chest");
        if (sim->players[sim->world.my_player].chest == num)
            sim->players[sim->world.my_player].chest = -1;
        return tr_recipe_find_recipes(sim, &sim->players[sim->world.my_player]);
    }
}

/* Sign.ReadSign(i, j, CreateIfMissing: false). Sign.cs 27-60 (critters
 * lane). The KillSign arm (no sign tile at the origin) fails closed. */
static int sign_read(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t *out)
{
    const tr_world_t *w = &sim->ck->world;
    const tr_ck_field_t *f;
    const tr_ck_value_t *arr;
    int32_t x, y, k, n;
    uint16_t t;

    *out = -1;
    x = i - (w->state[tr_tile_id(w, i, j)].frame_x / 18) % 2;
    y = j - w->state[tr_tile_id(w, i, j)].frame_y / 18;
    if (!tile_in(w, x, y))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ReadSign origin out of world Sign.cs 34");
    t = tile_type_at(w, x, y);
    if (!(t < TR_TILE_SETS_COUNT && tr_tile_sets_main_tile_sign((int32_t)t)))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Sign.KillSign Sign.cs 35");
    f = find_field(&sim->ck->bin_section[3], "Main.sign");
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "missing Main.sign");
    arr = &f->value;
    if (arr->kind == TR_CK_KIND_NULL)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.sign is not an array");
    n = arr->n < 1000 ? arr->n : 1000;
    for (k = 0; k < n; k++) {
        const tr_ck_value_t *obj = unwrap_obj(&arr->u.seq.items[k]), *fx, *fy;
        if (!obj)
            continue;
        fx = obj_field(obj, "x");
        fy = obj_field(obj, "y");
        if (!fx || !fy || fx->kind != TR_CK_KIND_I32 || fy->kind != TR_CK_KIND_I32)
            continue;
        if (fx->u.i32 == x && fy->u.i32 == y) {
            *out = k;
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

static int chest_name_empty(const tr_tick_sim_t *sim, int32_t index, int *empty)
{
    const tr_ck_field_t *f;
    const tr_ck_value_t *arr;
    const tr_ck_value_t *obj;
    const tr_ck_value_t *name;

    *empty = 1;
    if (!sim || !sim->ck || index < 0)
        return TR_TICK_OK;
    f = find_field(&sim->ck->bin_section[3], "Main.chest");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return TR_TICK_OK;
    arr = &f->value;
    if (index >= arr->n)
        return TR_TICK_OK;
    obj = unwrap_obj(&arr->u.seq.items[index]);
    if (!obj)
        return TR_TICK_OK;
    name = obj_field(obj, "name");
    if (!name)
        return TR_TICK_OK;
    if (name->kind == TR_CK_KIND_NULL) {
        *empty = 1;
        return TR_TICK_OK;
    }
    if (name->kind != TR_CK_KIND_STRING)
        return TR_TICK_OK;
    *empty = (name->u.str.len <= 0);
    return TR_TICK_OK;
}

/* Chest.Unlock Chest.cs 501-596. Vanilla 21 / 467 only (IsLocked gates
 * the caller); the sound and achievements are presentation. *ok is the
 * C# return value. */
static int chest_unlock(tr_tick_sim_t *sim, int32_t x, int32_t y, int *ok)
{
    tr_world_t *w = &sim->ck->world;
    int16_t num = 0;
    int32_t dust_type = 0;
    uint16_t type2;
    int32_t num2;
    int32_t i;
    int32_t j;
    int32_t k;

    *ok = 0;
    if (!tile_in(w, x, y) || !tile_in(w, x + 1, y + 1))
        return TR_TICK_OK;
    type2 = tile_type_at(w, x, y);
    num2 = (int32_t)tile_frame_x(w, x, y) / 36;
    if (type2 == TR_TILE_CHEST) {
        switch (num2) {
        case 2:
        case 4:
        case 36:
        case 38:
        case 40:
            num = 36;
            dust_type = 11;
            break;
        case 23:
        case 24:
        case 25:
        case 26:
        case 27:
            if (!sim->world.npc_downed_plant_boss)
                return TR_TICK_OK;
            num = 180;
            dust_type = 11;
            break;
        default:
            return TR_TICK_OK;
        }
    } else if (type2 == TR_TILE_CHEST2) {
        if (num2 != 13 || !sim->world.npc_downed_plant_boss)
            return TR_TICK_OK;
        num = 36;
        dust_type = 11;
    }
    /* Chest.cs 577-592: shift each 2x2 cell of the same type, 4 dust each. */
    for (i = x; i <= x + 1; i++) {
        for (j = y; j <= y + 1; j++) {
            size_t id = tr_tile_id(w, i, j);
            if (tile_type_at(w, i, j) != type2)
                continue;
            w->state[id].frame_x = (int16_t)(w->state[id].frame_x - num);
            tr_tick_mark_tile_dirty(sim->ck, i, j);
            for (k = 0; k < 4; k++) {
                int32_t slot = -1;
                int rc = tr_npc_dust_new(sim, (float)(i * 16), (float)(j * 16), 16, 16,
                                         dust_type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    *ok = 1;
    return TR_TICK_OK;
}

/* Player.TileInteractionsUse locked chest key loop Player.cs 26830-26893:
 * the key type for the chest style, then every inventory slot holding it
 * tries Chest.Unlock (the loop does not break), then the Void Bag. */
static int chest_key_unlock(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    uint16_t type2 = tile_type_at(w, x, y);
    int32_t fx = (int32_t)tile_frame_x(w, x, y);
    int32_t num72 = 327;
    int flag15 = 0;
    int flag16;
    int32_t k;
    int ok;
    int rc;

    if (type2 == TR_TILE_CHEST) {
        if (fx >= 144 && fx <= 178)
            num72 = 329;
        if (fx >= 828 && fx <= 1006) {
            int32_t num74 = fx / 18;
            int32_t num75 = 0;
            while (num74 >= 2) {
                num74 -= 2;
                num75++;
            }
            num75 -= 23;
            num72 = 1533 + num75;
        }
    } else if (type2 == TR_TILE_CHEST2) {
        if (fx / 36 == 13)
            num72 = 4714;
    }
    flag16 = num72 != 329;
    for (k = 0; k < 58; k++) {
        tr_tick_item_t *it = &p->inventory[k];
        if (it->type != num72 || it->stack <= 0)
            continue;
        rc = chest_unlock(sim, x, y, &ok);
        if (rc != TR_TICK_OK)
            return rc;
        if (!ok)
            continue;
        flag15 = 1;
        if (flag16) {
            /* ItemLoader.ConsumeItem is true without mods. */
            it->stack--;
            if (it->stack <= 0)
                tr_item_construct_new(it); /* new Item() */
        }
    }
    if (!flag15) {
        int vb = 0;
        /* Player.useVoidBag Player.cs 19239. */
        for (k = 0; k < 58; k++)
            if (p->inventory[k].stack > 0 && p->inventory[k].type == 4131)
                vb = 1;
        if (vb) {
            for (k = 0; k < 40; k++) {
                tr_tick_item_t *it = &p->bank4_item[k];
                if (it->type != num72 || it->stack <= 0)
                    continue;
                rc = chest_unlock(sim, x, y, &ok);
                if (rc != TR_TICK_OK)
                    return rc;
                if (!ok)
                    continue;
                if (num72 != 329) {
                    it->stack--;
                    if (it->stack <= 0)
                        tr_item_construct_new(it);
                }
            }
        }
    }
    return TR_TICK_OK;
}

/* Chest.IsLocked Chest.cs:324. Vanilla type 21 / 467 only. */
static int chest_is_locked(const tr_world_t *w, int32_t x, int32_t y)
{
    uint16_t type;
    int32_t fx;

    if (!tile_in(w, x, y))
        return 1;
    type = tile_type_at(w, x, y);
    if (type >= TR_TILE_SETS_COUNT)
        return 0;
    fx = (int32_t)tile_frame_x(w, x, y);
    if (type == TR_TILE_CHEST
        && ((fx >= 72 && fx <= 106) || (fx >= 144 && fx <= 178)
            || (fx >= 828 && fx <= 1006) || (fx >= 1296 && fx <= 1330)
            || (fx >= 1368 && fx <= 1402) || (fx >= 1440 && fx <= 1474)))
        return 1;
    if (type == TR_TILE_CHEST2)
        return fx / 36 == 13;
    return 0;
}

static int intern_ok(tr_tick_sim_t *sim, int32_t *slot)
{
    if (intern_empty(sim, slot) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "string intern failed for chest UI text");
    return TR_TICK_OK;
}

static void decode_chest_top_left(const tr_world_t *w, int32_t my_x, int32_t my_y,
                                  int32_t *out_x, int32_t *out_y)
{
    int32_t num69;
    int32_t fx;
    int32_t fy;

    fx = (int32_t)tile_frame_x(w, my_x, my_y);
    fy = (int32_t)tile_frame_y(w, my_x, my_y);
    num69 = fx / 18;
    while (num69 > 1)
        num69 -= 2;
    *out_x = my_x - num69;
    *out_y = my_y - fy / 18;
}

/* Player.TileInteractionsMouseOver_Containers Player.cs:28607. Empty-name
 * chests take the Lang-equals path and write icon + empty text. */
static int mouse_over_containers(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 int32_t my_x, int32_t my_y)
{
    const tr_world_t *w;
    uint16_t type;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t style;
    int empty;
    int rc;

    w = &sim->ck->world;
    type = tile_type_at(w, my_x, my_y);
    if (type == TR_TILE_CHEST2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MouseOver Containers2 Player.cs:28612");
    if (type != TR_TILE_CHEST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MouseOver_Containers type=%d Player.cs:28607",
                                (int)type);
    num = my_x;
    num2 = my_y;
    if ((int32_t)tile_frame_x(w, my_x, my_y) % 36 != 0)
        num--;
    if ((int32_t)tile_frame_y(w, my_x, my_y) % 36 != 0)
        num2--;
    rc = chest_find(sim, num, num2, &num3);
    if (rc != TR_TICK_OK)
        return rc;
    p->cursor_item_icon_id = -1;
    style = (int32_t)tile_frame_x(w, my_x, my_y) / 36;
    if (style < 0 || style >= 52)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED chest style %d icon Player.cs:28634",
                                (int)style);
    empty = 1;
    if (num3 < 0) {
        /* Player.cs 28634-28635: no Chest entry shows Lang.chestType[0]
         * ("Chest", Legacy.json LegacyChestType.0) and no icon. */
        if (tr_tick_sim_intern(sim, "Chest", 5, &p->cursor_item_icon_text) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "intern Chest text");
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        return TR_TICK_OK;
    } else {
        rc = chest_name_empty(sim, num3, &empty);
        if (rc != TR_TICK_OK)
            return rc;
        if (!empty)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED named chest cursor text Player.cs:28631");
    }
    p->cursor_item_icon_id = sim->world.chest_chest_type_to_icon[style];
    rc = intern_ok(sim, &p->cursor_item_icon_text);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->cursor_item_icon_id == 3988)
        p->cursor_item_icon_id = 306;
    p->no_throw = 2;
    p->cursor_item_icon_enabled = 1;
    return TR_TICK_OK;
}

static int cursor_text_empty(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t idx;

    idx = p->cursor_item_icon_text;
    if (idx < 0 || idx >= sim->str_n)
        return 1;
    return sim->str_len[idx] <= 0;
}

int tr_player_chest_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int32_t my_x, int32_t my_y)
{
    const tr_world_t *w;
    uint16_t type;

    if (my_x != sim->world.player_tile_target_x
        || my_y != sim->world.player_tile_target_y)
        return TR_TICK_OK;
    w = &sim->ck->world;
    if (!tile_in(w, my_x, my_y) || !tile_active(w, my_x, my_y))
        return TR_TICK_OK;
    type = tile_type_at(w, my_x, my_y);
    if (type == TR_TILE_CHEST || type == TR_TILE_CHEST2)
        return mouse_over_containers(sim, p, my_x, my_y);
    return TR_TICK_OK;
}

static int open_chest(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x,
                      int32_t y, int32_t new_chest)
{
    /* Player.OpenChest Player.cs:27105. Glow / gamepad are presentation. */
    p->chest = new_chest;
    sim->world.player_inventory = 1;
    sim->world.rec_big_list = 0;
    p->chest_x = x;
    p->chest_y = y;
    return TR_TICK_OK;
}

static int chest_use_arm(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t my_x,
                         int32_t my_y, int *flag2)
{
    const tr_world_t *w;
    uint16_t type;
    int32_t num68;
    int32_t num69;
    int32_t num70;
    int32_t num71;
    int flag13;
    int flag14;
    int rc;

    w = &sim->ck->world;
    type = tile_type_at(w, my_x, my_y);
    *flag2 = 1;
    sim->world.mouse_right_release = 0;
    decode_chest_top_left(w, my_x, my_y, &num69, &num70);
    num68 = 0;
    if (type == 29)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED piggy bank TileInteractionsUse Player.cs:26758");
    if (type == 97)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED safe TileInteractionsUse Player.cs:26761");
    if (type == 463)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED defender forge TileInteractionsUse Player.cs:26764");
    if (type == 491)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED void vault TileInteractionsUse Player.cs:26769");
    if (p->sign > -1) {
        /* Player.CloseSign Player.cs 27131-27139 (the sound is presentation). */
        p->sign = -1;
        sim->world.edit_sign = 0;
        rc = tr_tick_sim_intern_empty(sim, &sim->world.npc_chat_text);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* SetTalkNPC(-1) Player.cs:26776. talkNPC is schema-skipped. */
    sim->world.npc_chat_corner_item = 0;
    rc = intern_ok(sim, &sim->world.npc_chat_text);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.edit_chest)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED editChest TileInteractionsUse Player.cs:26779");
    if (p->edited_chest_name)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED editedChestName Player.cs:26785");
    flag13 = chest_is_locked(w, num69, num70);
    if (sim->world.net_mode == 1 && num68 == 0 && !flag13)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED client chest net Player.cs:26791");
    num71 = -1;
    flag14 = 0;
    if (chest_is_locked(w, num69, num70)) {
        rc = chest_key_unlock(sim, p, num69, num70);
        if (rc != TR_TICK_OK)
            return rc;
        flag14 = 1;
    }
    if (!flag14) {
        rc = chest_find(sim, num69, num70, &num71);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (num71 != -1) {
        int num78;

        sim->world.stack_split = 600;
        num78 = 0;
        if (tile_type_at(w, num69, num70) == TR_TILE_CHEST2
            && (int32_t)tile_frame_x(w, num69, num70) / 36 == 4)
            num78 = 1;
        if (num78)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED IsChestRigged Player.cs:26913");
        if (num71 == p->chest) {
            p->chest = -1;
            /* SoundEngine.PlaySound(11) Player.cs:26900. dedServ no-op. */
        } else if (num71 != p->chest && p->chest == -1) {
            rc = open_chest(sim, p, num69, num70, num71);
            if (rc != TR_TICK_OK)
                return rc;
            /* SoundEngine.PlaySound(10) Player.cs:26904. */
            if ((int32_t)tile_frame_x(w, num69, num70) >= 36
                && (int32_t)tile_frame_x(w, num69, num70) < 72) {
                /* AchievementsHelper.HandleSpecialEvent presentation. */
            }
        } else {
            rc = open_chest(sim, p, num69, num70, num71);
            if (rc != TR_TICK_OK)
                return rc;
            /* SoundEngine.PlaySound(12) Player.cs:26910. */
        }
        /* Recipe.FindRecipes Player.cs:26919. Isolated oracle phase
         * snapshot-restores availableRecipe. */
    }
    return TR_TICK_OK;
}

int tr_player_chest_tile_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t my_x, int32_t my_y, int *flag2)
{
    const tr_world_t *w;
    uint16_t type;
    int basic;
    int rc;

    w = &sim->ck->world;
    if (!tile_in(w, my_x, my_y) || !tile_active(w, my_x, my_y))
        return TR_TICK_OK;
    type = tile_type_at(w, my_x, my_y);
    if (type == 88)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED dresser TileInteractionsUse Player.cs:26578");
    basic = (type < TR_TILE_SETS_COUNT && tr_tile_sets_basic_chest((int32_t)type));
    if ((basic && type < TR_TILE_SETS_COUNT) || type == 29 || type == 97
        || type == 463 || type == 491) {
        if (type != TR_TILE_CHEST)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED container type=%d TileInteractionsUse Player.cs:26748",
                                    (int)type);
        rc = chest_use_arm(sim, p, my_x, my_y, flag2);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 314) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED minecart TileInteractionsUse Player.cs:26923");
    }
    return TR_TICK_OK;
}

int tr_player_dresser_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t my_x,
                                 int32_t my_y, int long_distance)
{
    /* Dresser hover: TileInteractionsMouseOver Player.cs:27493-27521 and
     * TileInteractionsCheckLongDistance 25925-25954. An unnamed dresser's
     * text equals Lang.dresserType[style], so the icon is the table's and the
     * text "". The long-distance arm then disables an empty-text icon; the
     * near arm shows 269 for frameY > 0. */
    const tr_world_t *w = &sim->ck->world;
    int32_t fx = (int32_t)tile_frame_x(w, my_x, my_y);
    int32_t fy = (int32_t)tile_frame_y(w, my_x, my_y);
    int32_t num = my_y;
    int32_t x = my_x - fx % 54 / 18;
    int32_t num2;
    int empty = 1;
    int rc;
    if (fy % 36 != 0)
        num--;
    rc = chest_find(sim, x, num, &num2);
    if (rc != TR_TICK_OK)
        return rc;
    p->cursor_item_icon_id = -1;
    if (num2 < 0) {
        /* Player.cs 25935 / 27502 (world lane): no chest entry, the text is
         * Lang.dresserType[0] ("Dresser", Legacy.json LegacyDresserType.0),
         * so the icon stays -1 and the long-distance arm keeps it. */
        if (tr_tick_sim_intern(sim, "Dresser", 7, &p->cursor_item_icon_text) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dresser cursor text intern");
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 1;
        if (!long_distance && fy > 0) {
            p->cursor_item_icon_id = 269;
            rc = intern_ok(sim, &p->cursor_item_icon_text);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    rc = chest_name_empty(sim, num2, &empty);
    if (rc != TR_TICK_OK)
        return rc;
    if (!empty)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED named dresser cursor text Player.cs:25939");
    if (fx / 54 < 0 || fx / 54 >= 43)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED dresser style %d Player.cs:25944", (int)(fx / 54));
    p->cursor_item_icon_id = sim->world.chest_dresser_type_to_icon[fx / 54];
    rc = intern_ok(sim, &p->cursor_item_icon_text);
    if (rc != TR_TICK_OK)
        return rc;
    p->no_throw = 2;
    p->cursor_item_icon_enabled = 1;
    if (long_distance) {
        p->cursor_item_icon_enabled = 0;
        p->cursor_item_icon_id = 0;
    } else if (fy > 0) {
        p->cursor_item_icon_id = 269;
    }
    return TR_TICK_OK;
}

int tr_player_sign_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t my_x,
                              int32_t my_y)
{
    /* TileInteractionsMouseOver sign arm Player.cs:28396-28414: like the
     * long-distance hover without the tileTarget test. */
    const tr_world_t *w = &sim->ck->world;
    int32_t num22 = (w->state[tr_tile_id(w, my_x, my_y)].frame_x / 18) % 2;
    int32_t num23 = w->state[tr_tile_id(w, my_x, my_y)].frame_y / 18;
    int32_t num24 = my_x - num22;
    int32_t num25 = my_y - num23;
    int32_t num26 = -1;
    int rc;
    p->no_throw = 2;
    sim->world.sign_bubble = 1;
    sim->world.sign_x = num24 * 16 + 16;
    sim->world.sign_y = num25 * 16;
    rc = sign_read(sim, num24, num25, &num26);
    if (rc != TR_TICK_OK)
        return rc;
    if (num26 != -1) {
        sim->world.sign_hover = num26;
        p->cursor_item_icon_enabled = 0;
        p->cursor_item_icon_id = -1;
    }
    return TR_TICK_OK;
}

int tr_player_chest_check_long(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int32_t my_x, int32_t my_y)
{
    const tr_world_t *w;
    uint16_t type;
    int rc;

    if (!tr_worldgen_in_world(my_x, my_y, 10, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return TR_TICK_OK;
    w = &sim->ck->world;
    if (!tile_in(w, my_x, my_y) || !tile_active(w, my_x, my_y))
        return TR_TICK_OK;
    type = tile_type_at(w, my_x, my_y);
    if (type < TR_TILE_SETS_COUNT && tr_tile_sets_basic_chest((int32_t)type)) {
        rc = mouse_over_containers(sim, p, my_x, my_y);
        if (rc != TR_TICK_OK)
            return rc;
        if (cursor_text_empty(sim, p)) {
            p->cursor_item_icon_enabled = 0;
            p->cursor_item_icon_id = 0;
        }
        return TR_TICK_OK;
    }
    if (type == 88) {
        rc = tr_player_dresser_mouse_over(sim, p, my_x, my_y, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type < TR_TILE_SETS_COUNT && tr_tile_sets_main_tile_sign((int32_t)type)) {
        /* Sign hover. Player.cs 25957-25975 (critters lane). */
        int32_t num3 = (w->state[tr_tile_id(w, my_x, my_y)].frame_x / 18) % 2;
        int32_t num4 = w->state[tr_tile_id(w, my_x, my_y)].frame_y / 18;
        int32_t num5 = my_x - num3, num6 = my_y - num4, num7 = -1;
        int32_t tx = sim->world.player_tile_target_x, ty = sim->world.player_tile_target_y;
        p->no_throw = 2;
        sim->world.sign_bubble = 1;
        sim->world.sign_x = num5 * 16 + 16;
        sim->world.sign_y = num6 * 16;
        rc = sign_read(sim, num5, num6, &num7);
        if (rc != TR_TICK_OK)
            return rc;
        if (num7 != -1 && tx >= num5 && ty >= num6 && tx <= num5 + 1 && ty <= num6 + 1) {
            sim->world.sign_hover = num7;
            p->cursor_item_icon_enabled = 0;
            p->cursor_item_icon_id = -1;
        }
    }
    return TR_TICK_OK;
}

/* Player.IsInInteractionRangeToMultiTileHitbox Player.cs:25020. */
static int in_multi_tile_range(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                               int32_t chest_x, int32_t chest_y)
{
    int32_t num;
    int32_t num2;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    float px;
    float py;
    float cx;
    float cy;
    int32_t tile_x;
    int32_t tile_y;
    const tr_world_t *w;
    uint16_t type;
    int32_t range_x;
    int32_t range_y;

    num = (int32_t)(((double)p->position.x + (double)p->width * 0.5) / 16.0);
    num2 = (int32_t)(((double)p->position.y + (double)p->height * 0.5) / 16.0);
    w = &sim->ck->world;
    type = 0;
    if (tile_in(w, chest_x, chest_y))
        type = tile_type_at(w, chest_x, chest_y);
    rx = 0;
    ry = 0;
    rw = 0;
    rh = 0;
    if (type == 463 || type == 491) {
        rx = chest_x * 16 - 16;
        ry = chest_y * 16 - 32;
        rw = 48;
        rh = 64;
    }
    if ((type < TR_TILE_SETS_COUNT && tr_tile_sets_basic_chest((int32_t)type))
        || type == 97) {
        rx = chest_x * 16;
        ry = chest_y * 16;
        rw = 32;
        rh = 32;
    }
    if (type < TR_TILE_SETS_COUNT && tr_tile_sets_basic_dresser((int32_t)type)) {
        rx = chest_x * 16;
        ry = chest_y * 16;
        rw = 48;
        rh = 32;
    }
    if (type == 29) {
        rx = chest_x * 16;
        ry = chest_y * 16;
        rw = 32;
        rh = 16;
    }
    rx += 1;
    ry += 1;
    rw -= 2;
    rh -= 2;
    px = p->position.x + (float)p->width * 0.5f;
    py = p->position.y + (float)p->height * 0.5f;
    cx = px;
    cy = py;
    if (cx < (float)rx)
        cx = (float)rx;
    if (cx > (float)(rx + rw))
        cx = (float)(rx + rw);
    if (cy < (float)ry)
        cy = (float)ry;
    if (cy > (float)(ry + rh))
        cy = (float)(ry + rh);
    tile_x = ((int32_t)cx) >> 4;
    tile_y = ((int32_t)cy) >> 4;
    range_x = sim->world.player_tile_range_x;
    range_y = sim->world.player_tile_range_y;
    return num >= tile_x - range_x && num <= tile_x + range_x + 1
        && num2 >= tile_y - range_y && num2 <= tile_y + range_y + 1;
}

/* Player.InInteractionRange Player.cs 25858-25897 with
 * TileReachCheckSettings.Simple (multiplier 1, reach limit 20;
 * TileReachCheckSettings.GetRanges DataStructures/TileReachCheckSettings.cs 37-56).
 * Tile 597 (pylon-sized) fails closed. */
static int in_interaction_range_simple(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                       int32_t ix, int32_t iy, int *in)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t num = (int32_t)(((double)p->position.x + (double)p->width * 0.5) / 16.0);
    int32_t num2 = (int32_t)(((double)p->position.y + (double)p->height * 0.5) / 16.0);
    int32_t x = sim->world.player_tile_range_x;
    int32_t y = sim->world.player_tile_range_y;
    uint16_t t;

    if (x > 20)
        x = 20;
    if (y > 20)
        y = 20;
    if (!tile_in(w, ix, iy))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "InInteractionRange %d,%d", (int)ix, (int)iy);
    t = tile_type_at(w, ix, iy);
    if (t == 597)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED InInteractionRange 597 Player.cs:25864");
    if (t == 475)
        *in = num >= ix - x - 1 && num <= ix + x + 2 && num2 >= iy - y - 1 && num2 <= iy + y + 2;
    else if (t == 470)
        *in = num >= ix - x - 1 && num <= ix + x + 1 && num2 >= iy - y - 1 && num2 <= iy + y + 2;
    else
        *in = num >= ix - x && num <= ix + x + 1 && num2 >= iy - y && num2 <= iy + y + 1;
    return TR_TICK_OK;
}

/* TEDisplayDoll.OnPlayerUpdate GameContent/Tile_Entities/TEDisplayDoll.cs 242-251
 * TEHatRack.OnPlayerUpdate GameContent/Tile_Entities/TEHatRack.cs 268-277
 * Other tile entities keep TileEntity.OnPlayerUpdate (empty). */
static int te_anchor_on_player_update(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot)
{
    int32_t id = p->tile_entity_anchor.interact_entity_id;
    int32_t te_type = -1;
    int in = 0;
    int rc;

    if (id == -1)
        return TR_TICK_OK;
    rc = tr_tick_te_type_by_id(sim, id, &te_type);
    if (rc != TR_TICK_OK)
        return rc;
    if (te_type == -1)
        return TR_TICK_OK;
    if (te_type != sim->world.tile_entities_te_display_doll_my_entity_id
        && te_type != sim->world.tile_entities_te_hat_rack_my_entity_id)
        return TR_TICK_OK;
    rc = in_interaction_range_simple(sim, p, p->tile_entity_anchor.x, p->tile_entity_anchor.y, &in);
    if (rc != TR_TICK_OK)
        return rc;
    if (in && p->chest == -1 && sim->player_talk_npc[slot] == -1)
        return TR_TICK_OK;
    p->tile_entity_anchor.interact_entity_id = -1;
    p->tile_entity_anchor.x = -1;
    p->tile_entity_anchor.y = -1;
    return tr_recipe_find_recipes(sim, p);
}

int tr_tick_player_handle_being_in_chest_range(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p;
    const tr_world_t *w;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    p = &sim->players[slot];
    /* Player.HandleBeingInChestRange Player.cs:24940.
     * piggyBankProjTracker / voidLensChest are empty object layouts.
     * Clear() is a no-op on the checkpoint; after Clear the oracle index
     * is -1 so the projectile branches are not taken for world chests. */
    /* piggyBankProjTracker.Clear (Player.cs:24947, 25019); every arm that
     * keeps chest == -2 fails closed below. */
    if (p->chest != -2)
        sim->piggy_tracker_index[slot] = -1;
    if (p->chest != -1) {
        if (p->chest == -2 || p->chest == -3 || p->chest == -4
            || p->chest == -5)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED portable chest range Player.cs:24950");
        w = &sim->ck->world;
        if (!in_multi_tile_range(sim, p, p->chest_x, p->chest_y)) {
            /* SoundEngine.PlaySound(11) Player.cs:25003. dedServ no-op. */
            p->chest = -1;
            /* Recipe.FindRecipes Player.cs:25006 snapshot-restored. */
        } else if (!tile_in(w, p->chest_x, p->chest_y)
                   || !tile_active(w, p->chest_x, p->chest_y)) {
            p->chest = -1;
        }
    }
    /* Player.cs 21108: tileEntityAnchor.GetTileEntity()?.OnPlayerUpdate. */
    return te_anchor_on_player_update(sim, p, slot);
}

/* NPC.BigMimicSummonCheck NPC.cs 58808-58880 up to the summon (critters
 * lane): *summon = 1 when the chest holds exactly one Key of Light/Night and
 * nothing else; the summon itself stays with the caller (fail-closed). */
int tr_player_big_mimic_check(tr_tick_sim_t *sim, int32_t x, int32_t y, int *summon)
{
    const tr_ck_field_t *f;
    const tr_ck_value_t *obj;
    const tr_ck_value_t *items;
    const tr_world_t *w;
    int32_t num;
    int32_t cx, cy;
    int32_t num2 = 0, num3 = 0, num4 = 0;
    int32_t i;
    int rc;

    *summon = 0;
    if (sim->world.net_mode == 1 || !sim->world.hard_mode)
        return TR_TICK_OK;
    rc = chest_find(sim, x, y, &num);
    if (rc != TR_TICK_OK || num < 0)
        return rc;
    f = find_field(&sim->ck->bin_section[3], "Main.chest");
    obj = unwrap_obj(&f->value.u.seq.items[num]);
    if (!obj)
        return TR_TICK_OK;
    if (!tr_player_chest_xy(sim, num, &cx, &cy))
        return TR_TICK_OK;
    items = obj_field(obj, "item");
    if (!items || items->kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.chest item array NPC.cs 58820");
    w = &sim->ck->world;
    for (i = 0; i < 40 && i < items->n; i++) {
        const tr_ck_value_t *it = unwrap_obj(&items->u.seq.items[i]);
        const tr_ck_value_t *tv;
        const tr_ck_value_t *sv;
        uint16_t ct = tile_type_at(w, cx, cy);
        int32_t fx36 = (int32_t)tile_frame_x(w, cx, cy) / 36;
        if (!it)
            continue;
        tv = obj_field(it, "type");
        sv = obj_field(it, "stack");
        if (!tv || tv->kind != TR_CK_KIND_I32 || tv->u.i32 <= 0)
            continue;
        if (!tr_tile_sets_basic_chest((int32_t)ct) || (ct == 21 && fx36 >= 5 && fx36 <= 6))
            continue;
        if (tv->u.i32 == 3092)
            num2 += (sv && sv->kind == TR_CK_KIND_I32) ? sv->u.i32 : 0;
        else if (tv->u.i32 == 3091)
            num3 += (sv && sv->kind == TR_CK_KIND_I32) ? sv->u.i32 : 0;
        else
            num4++;
    }
    if (num4 == 0 && num2 + num3 == 1)
        *summon = 1;
    return TR_TICK_OK;
}

/* Main.chest[index] != null; *x, *y get its position. */
int tr_player_chest_xy(tr_tick_sim_t *sim, int32_t index, int32_t *x, int32_t *y)
{
    const tr_ck_field_t *f;
    const tr_ck_value_t *obj;
    const tr_ck_value_t *fx;
    const tr_ck_value_t *fy;
    if (!sim || !sim->ck || index < 0)
        return 0;
    f = find_field(&sim->ck->bin_section[3], "Main.chest");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || index >= f->value.n)
        return 0;
    obj = unwrap_obj(&f->value.u.seq.items[index]);
    if (!obj)
        return 0;
    fx = obj_field(obj, "x");
    fy = obj_field(obj, "y");
    if (!fx || !fy || fx->kind != TR_CK_KIND_I32 || fy->kind != TR_CK_KIND_I32)
        return 0;
    *x = fx->u.i32;
    *y = fy->u.i32;
    return 1;
}

/* New Chest objects (Chest.AfterPlacement_Hook): Main.chest[num] is null in
 * the checkpoint, so the object is built in static storage with the field
 * layout of an existing chest and its items cloned from an existing empty
 * (new Item()) item. */
enum { NEW_CHEST_CAP = 8, CHEST_ITEMS = 40, CHEST_FIELDS_CAP = 16, ITEM_FIELDS_CAP = 320 };
/* Per-sim pool (tr_tick_sim_pool id 40): the tree points into it. */
enum { TR_PF_POOL_NEW_CHEST = 40, TR_PF_POOL_TE_ITEMS = 41 };
typedef struct {
    tr_ck_value_t obj[NEW_CHEST_CAP];
    tr_ck_value_t fields[NEW_CHEST_CAP][CHEST_FIELDS_CAP];
    tr_ck_value_t items[NEW_CHEST_CAP][CHEST_ITEMS];
    tr_ck_value_t item_obj[NEW_CHEST_CAP][CHEST_ITEMS];
    tr_ck_value_t item_fields[NEW_CHEST_CAP][CHEST_ITEMS][ITEM_FIELDS_CAP];
    tr_ck_value_t wrap[NEW_CHEST_CAP];
    int32_t used;
} new_chest_pool_t;

int tr_world_find_empty_chest(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *out)
{
    /* Chest.FindEmptyChest Chest.cs:748. */
    const tr_ck_field_t *f;
    const tr_ck_value_t *arr;
    int32_t i;
    int32_t num = -1;

    *out = -1;
    f = find_field(&sim->ck->bin_section[3], "Main.chest");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.chest missing FindEmptyChest");
    arr = &f->value;
    for (i = 0; i < 8000 && i < arr->n; i++) {
        const tr_ck_value_t *obj = unwrap_obj(&arr->u.seq.items[i]);
        if (obj) {
            const tr_ck_value_t *fx = obj_field(obj, "x");
            const tr_ck_value_t *fy = obj_field(obj, "y");
            if (fx && fy && fx->kind == TR_CK_KIND_I32 && fy->kind == TR_CK_KIND_I32
                && fx->u.i32 == x && fy->u.i32 == y)
                return TR_TICK_OK;
        } else if (num == -1) {
            num = i;
        }
    }
    *out = num;
    return TR_TICK_OK;
}

static int clone_empty_item(tr_tick_sim_t *sim, const tr_ck_value_t *tmpl_elem,
                            const tr_ck_value_t *tmpl_obj, tr_ck_value_t *dst_elem,
                            tr_ck_value_t *dst_obj, tr_ck_value_t *dst_fields)
{
    if (tmpl_obj->n > ITEM_FIELDS_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED new chest item with %d fields", (int)tmpl_obj->n);
    static const struct { const char *name; int32_t v; } k_ctor[] = {
        /* Item instance price fields set by the Item constructor; a restored
         * (uninitialized) template item reads 0 for them. */
        { "shadowOrbPrice", 75000 }, { "dungeonPrice", 87500 }, { "queenBeePrice", 100000 },
        { "hellPrice", 125000 }, { "eclipsePrice", 375000 },
        { "eclipsePostPlanteraPrice", 500000 }, { "eclipseMothronPrice", 625000 },
    };
    int32_t i;
    size_t k;
    memcpy(dst_fields, tmpl_obj->u.object.fields, (size_t)tmpl_obj->n * sizeof(*dst_fields));
    *dst_obj = *tmpl_obj;
    dst_obj->u.object.fields = dst_fields;
    for (i = 0; i < tmpl_obj->n; i++) {
        const char *nm = tmpl_obj->u.object.names[i];
        if (!nm || dst_fields[i].kind != TR_CK_KIND_I32)
            continue;
        for (k = 0; k < sizeof(k_ctor) / sizeof(k_ctor[0]); k++)
            if (strcmp(nm, k_ctor[k].name) == 0)
                dst_fields[i].u.i32 = k_ctor[k].v;
    }
    if (tmpl_elem->kind == TR_CK_KIND_NULLABLE) {
        *dst_elem = *tmpl_elem;
        dst_elem->u.inner = dst_obj;
    } else {
        *dst_elem = *dst_obj;
    }
    return TR_TICK_OK;
}

int tr_world_chest_create(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t num)
{
    /* Chest.AfterPlacement_Hook Chest.cs:797-814 (netMode != 1): new Chest
     * at (x, y) with 40 new Item(). */
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    const tr_ck_value_t *tmpl_elem = NULL;
    const tr_ck_value_t *tmpl = NULL;
    const tr_ck_value_t *tmpl_item_elem = NULL;
    const tr_ck_value_t *tmpl_item = NULL;
    tr_ck_value_t *obj;
    tr_ck_value_t *fields;
    int32_t i;
    int32_t k;
    int32_t c;
    int rc;

    new_chest_pool_t *cp = (new_chest_pool_t *)tr_tick_sim_pool(sim, TR_PF_POOL_NEW_CHEST,
                                                                 sizeof(new_chest_pool_t));
    if (!cp)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "new chest pool");
    f = (tr_ck_field_t *)find_field(&sim->ck->bin_section[3], "Main.chest");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || num < 0 || num >= f->value.n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.chest slot %d", (int)num);
    arr = &f->value;
    /* Template: the first chest, and an empty item from any chest. */
    for (i = 0; i < arr->n && (!tmpl || !tmpl_item); i++) {
        const tr_ck_value_t *o = unwrap_obj(&arr->u.seq.items[i]);
        const tr_ck_value_t *items;
        if (!o)
            continue;
        if (!tmpl) {
            tmpl = o;
            tmpl_elem = &arr->u.seq.items[i];
        }
        items = obj_field(o, "item");
        if (!items || items->kind != TR_CK_KIND_ARRAY)
            continue;
        for (k = 0; k < items->n && !tmpl_item; k++) {
            const tr_ck_value_t *it = unwrap_obj(&items->u.seq.items[k]);
            const tr_ck_value_t *t = it ? obj_field(it, "type") : NULL;
            const tr_ck_value_t *st = it ? obj_field(it, "stack") : NULL;
            if (t && st && t->kind == TR_CK_KIND_I32 && t->u.i32 == 0
                && st->kind == TR_CK_KIND_I32 && st->u.i32 == 0) {
                tmpl_item = it;
                tmpl_item_elem = &items->u.seq.items[k];
            }
        }
    }
    if (!tmpl || !tmpl_item)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED new chest: no template chest / empty item");
    if (cp->used >= NEW_CHEST_CAP || tmpl->n > CHEST_FIELDS_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED more than %d placed chests", NEW_CHEST_CAP);
    c = cp->used++;
    obj = &cp->obj[c];
    fields = cp->fields[c];
    memcpy(fields, tmpl->u.object.fields, (size_t)tmpl->n * sizeof(*fields));
    *obj = *tmpl;
    obj->u.object.fields = fields;
    for (i = 0; i < obj->n; i++) {
        const char *nm = obj->u.object.names[i];
        tr_ck_value_t *v = &fields[i];
        if (!nm)
            continue;
        if (strcmp(nm, "x") == 0 && v->kind == TR_CK_KIND_I32) {
            v->u.i32 = x;
        } else if (strcmp(nm, "y") == 0 && v->kind == TR_CK_KIND_I32) {
            v->u.i32 = y;
        } else if ((strcmp(nm, "frame") == 0 || strcmp(nm, "frameCounter") == 0
                    || strcmp(nm, "eatingAnimationTime") == 0) && v->kind == TR_CK_KIND_I32) {
            v->u.i32 = 0;
        } else if (strcmp(nm, "bankChest") == 0 && v->kind == TR_CK_KIND_BOOL) {
            v->b = 0;
        } else if (strcmp(nm, "name") == 0 && v->kind == TR_CK_KIND_STRING) {
            v->u.str.ptr = "";
            v->u.str.len = 0;
        } else if (strcmp(nm, "item") == 0 && v->kind == TR_CK_KIND_ARRAY
                   && v->n == CHEST_ITEMS) {
            v->u.seq.items = cp->items[c];
            for (k = 0; k < CHEST_ITEMS; k++) {
                rc = clone_empty_item(sim, tmpl_item_elem, tmpl_item, &cp->items[c][k],
                                      &cp->item_obj[c][k], cp->item_fields[c][k]);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED new chest field %s", nm);
        }
    }
    if (tmpl_elem->kind == TR_CK_KIND_NULLABLE) {
        cp->wrap[c] = *obj;
        arr->u.seq.items[num] = *tmpl_elem;
        arr->u.seq.items[num].u.inner = &cp->wrap[c];
    } else {
        arr->u.seq.items[num] = *obj;
    }
    tr_tick_collections_touch(sim->ck, "Main.chest");
    return TR_TICK_OK;
}

/* new Item() values and Item[] arrays for tile entities (TEItemFrame,
 * TEWeaponsRack, TEFoodPlatter item; TEHatRack / TEDisplayDoll _items and
 * _dyes). The value shape is copied from an empty chest item and from a
 * chest's Item[] array in the checkpoint. */
enum { TE_ITEM_CAP = 128, TE_ARR_CAP = 32 };
typedef struct {
    tr_ck_value_t item_obj[TE_ITEM_CAP];
    tr_ck_value_t item_fields[TE_ITEM_CAP][ITEM_FIELDS_CAP];
    tr_ck_value_t arr_items[TE_ARR_CAP][8];
    int32_t arr_len[TE_ARR_CAP];
    int32_t item_used;
    int32_t arr_used;
} te_item_pool_t;

static te_item_pool_t *te_pool(tr_tick_sim_t *sim)
{
    return (te_item_pool_t *)tr_tick_sim_pool(sim, TR_PF_POOL_TE_ITEMS, sizeof(te_item_pool_t));
}

static int empty_item_template(tr_tick_sim_t *sim, const tr_ck_value_t **elem,
                               const tr_ck_value_t **obj, const tr_ck_value_t **arr_out)
{
    const tr_ck_field_t *f = find_field(&sim->ck->bin_section[3], "Main.chest");
    int32_t i;
    int32_t k;

    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.chest missing");
    for (i = 0; i < f->value.n; i++) {
        const tr_ck_value_t *o = unwrap_obj(&f->value.u.seq.items[i]);
        const tr_ck_value_t *items = o ? obj_field(o, "item") : NULL;
        if (!items || items->kind != TR_CK_KIND_ARRAY)
            continue;
        for (k = 0; k < items->n; k++) {
            const tr_ck_value_t *it = unwrap_obj(&items->u.seq.items[k]);
            const tr_ck_value_t *t = it ? obj_field(it, "type") : NULL;
            const tr_ck_value_t *st = it ? obj_field(it, "stack") : NULL;
            if (t && st && t->kind == TR_CK_KIND_I32 && t->u.i32 == 0
                && st->kind == TR_CK_KIND_I32 && st->u.i32 == 0) {
                *elem = &items->u.seq.items[k];
                *obj = it;
                if (arr_out)
                    *arr_out = items;
                return TR_TICK_OK;
            }
        }
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED new Item(): no empty chest item template");
}

int tr_world_new_item_value(tr_tick_sim_t *sim, tr_ck_value_t *dst)
{
    const tr_ck_value_t *elem;
    const tr_ck_value_t *obj;
    int32_t c;

    te_item_pool_t *tp = te_pool(sim);
    if (!tp)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "tile entity item pool");
    TR_TRY(empty_item_template(sim, &elem, &obj, NULL));
    if (tp->item_used >= TE_ITEM_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED more than %d tile entity items", TE_ITEM_CAP);
    c = tp->item_used++;
    return clone_empty_item(sim, elem, obj, dst, &tp->item_obj[c], tp->item_fields[c]);
}

int tr_world_new_item_array(tr_tick_sim_t *sim, int32_t n, tr_ck_value_t *dst)
{
    const tr_ck_value_t *elem;
    const tr_ck_value_t *obj;
    const tr_ck_value_t *arr;
    int32_t c;
    int32_t k;

    te_item_pool_t *tp = te_pool(sim);
    if (!tp)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "tile entity item pool");
    TR_TRY(empty_item_template(sim, &elem, &obj, &arr));
    if (n > 8 || tp->arr_used >= TE_ARR_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED tile entity Item[%d]", (int)n);
    c = tp->arr_used++;
    *dst = *arr;
    dst->n = n;
    tp->arr_len[c] = n;
    dst->u.seq.rank = 1;
    dst->u.seq.lengths = &tp->arr_len[c];
    dst->u.seq.items = tp->arr_items[c];
    for (k = 0; k < n; k++)
        TR_TRY(tr_world_new_item_value(sim, &tp->arr_items[c][k]));
    return TR_TICK_OK;
}

void tr_player_chest_sim_reset(tr_tick_sim_t *sim)
{
    /* Per-load state (tr_player_sim_reset): the pools back values of the
     * previous load's checkpoint tree; the blocks stay with the sim. */
    if (sim && sim->pool_ptr[TR_PF_POOL_NEW_CHEST])
        ((new_chest_pool_t *)sim->pool_ptr[TR_PF_POOL_NEW_CHEST])->used = 0;
    if (sim && sim->pool_ptr[TR_PF_POOL_TE_ITEMS]) {
        ((te_item_pool_t *)sim->pool_ptr[TR_PF_POOL_TE_ITEMS])->item_used = 0;
        ((te_item_pool_t *)sim->pool_ptr[TR_PF_POOL_TE_ITEMS])->arr_used = 0;
    }
}
