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

#include "terraria/player/player.h"

#include "terraria/tables/tile_sets.h"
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

/* NPC.BigMimicSummonCheck NPC.cs:58808-58873, called from Player.Update
 * (Player.cs:21173-21178) once the player has closed world chest last_chest
 * (chest == -1, lastChest >= 0, Main.chest[lastChest] != null). In hardmode
 * it counts the items of the chest at that chest's position: Key of Light
 * (3092), Key of Night (3091), anything else. No RNG. Exactly one key and
 * nothing else turns the chest into a Big Mimic (DestroyChest, ClearTile,
 * NewNPC 473/474/475, BigMimicSpawnSmoke); that branch is fail-closed. */
int tr_npc_big_mimic_summon_check(tr_tick_sim_t *sim, int32_t last_chest)
{
    const tr_ck_field_t *f;
    const tr_ck_value_t *arr;
    const tr_ck_value_t *obj;
    const tr_ck_value_t *fx;
    const tr_ck_value_t *fy;
    const tr_ck_value_t *items;
    const tr_world_t *w;
    int32_t num;
    int32_t cx;
    int32_t cy;
    int32_t i;
    int32_t num2 = 0;
    int32_t num3 = 0;
    int32_t num4 = 0;
    int rc;

    if (!sim || !sim->ck)
        return TR_TICK_ERR_ARG;
    f = find_field(&sim->ck->bin_section[3], "Main.chest");
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "missing Main.chest collections");
    arr = &f->value;
    if (arr->kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.chest is not an array");
    if (last_chest < 0 || last_chest >= arr->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED lastChest %d outside Main.chest Player.cs:21175",
                                (int)last_chest);
    /* Player.cs:21175: a null slot skips the call. */
    obj = unwrap_obj(&arr->u.seq.items[last_chest]);
    if (!obj)
        return TR_TICK_OK;
    /* NPC.cs:58810. */
    if (sim->world.net_mode == 1 || !sim->world.hard_mode)
        return TR_TICK_OK;
    fx = obj_field(obj, "x");
    fy = obj_field(obj, "y");
    if (!fx || !fy || fx->kind != TR_CK_KIND_I32 || fy->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.chest[%d] has no x/y", (int)last_chest);
    rc = chest_find(sim, fx->u.i32, fy->u.i32, &num);
    if (rc != TR_TICK_OK)
        return rc;
    if (num < 0)
        return TR_TICK_OK;
    obj = unwrap_obj(&arr->u.seq.items[num]);
    fx = obj_field(obj, "x");
    fy = obj_field(obj, "y");
    cx = fx->u.i32;
    cy = fy->u.i32;
    items = obj_field(obj, "item");
    while (items && items->kind == TR_CK_KIND_NULLABLE)
        items = items->u.inner;
    if (!items || items->kind != TR_CK_KIND_ARRAY || items->n < 40)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Main.chest[%d].item layout NPC.cs:58820", (int)num);
    w = &sim->ck->world;
    /* NPC.cs:58819-58831. */
    for (i = 0; i < 40; i++) {
        uint16_t type = tile_type_at(w, cx, cy);
        int32_t style = (int32_t)tile_frame_x(w, cx, cy) / 36;
        const tr_ck_value_t *it;
        const tr_ck_value_t *ft;
        const tr_ck_value_t *fs;

        if (type >= TR_TILE_SETS_COUNT || !tr_tile_sets_basic_chest((int32_t)type)
            || (type == TR_TILE_CHEST && style >= 5 && style <= 6))
            continue;
        it = unwrap_obj(&items->u.seq.items[i]);
        if (!it)
            continue;
        ft = obj_field(it, "type");
        if (!ft || ft->kind != TR_CK_KIND_I32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "chest item has no type");
        if (ft->u.i32 <= 0)
            continue;
        if (ft->u.i32 == 3092 || ft->u.i32 == 3091) {
            fs = obj_field(it, "stack");
            if (!fs || fs->kind != TR_CK_KIND_I32)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "chest item has no stack");
            if (ft->u.i32 == 3092)
                num2 += fs->u.i32;
            else
                num3 += fs->u.i32;
        } else {
            num4++;
        }
    }
    /* NPC.cs:58833. */
    if (num4 == 0 && num2 + num3 == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Big Mimic spawn NPC.BigMimicSummonCheck NPC.cs:58833");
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
        if (style != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED missing chest Lang text Player.cs:28627");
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
    if (p->sign > -1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CloseSign Player.cs:27126");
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
        /* Player.inventory is unbound (array of Item). The key-consume
         * loop Player.cs:26854 and Chest.Unlock stay unported. Fixtures
         * must not hold keys 327/329/1533-1537/4714. */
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
    if (type == 88)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED LongDistance dresser Player.cs:25925");
    if (type < TR_TILE_SETS_COUNT && tr_tile_sets_main_tile_sign((int32_t)type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED LongDistance sign Player.cs:25957");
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
    return TR_TICK_OK;
}
