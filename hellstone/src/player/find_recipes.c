/* Recipe.FindRecipes Recipe.cs:443. Owned by the item-find-recipes-contexts
 * lane. Callers: Player.GetItem (item_pickup.c), Player.AdjTiles / Recipe.Create
 * (crafting.c), and isolated phase player.FindRecipes. Open-chest
 * LookForTileInteractions still snapshots availableRecipe in the oracle.
 *
 * Collects inventory, the void bag (useVoidBag && chest != -5), and the open
 * chest / bank (chest > -1, -2 piggy, -3 safe, -4 forge, -5 void vault).
 * CollectGuideRecipes runs when the guide hover item is non-air (port-only
 * probe.guide reach). Delayed FindRecipes and modded crafting materials stay
 * fail-closed.
 */

#include "terraria/player/player.h"

#include "terraria/tables/recipes.h"

#include <string.h>

enum {
    TR_FIND_INV = 58,
    TR_FIND_CHEST = 40,
    TR_FIND_OWNED = 256,
    TR_FIND_ADJ = 699,
    TR_FIND_GROUP_FAKE = 1000000,
    TR_FIND_GROUP_COUNT = 24,
    TR_FIND_VOID_BAG = 4131,
    TR_FIND_MAX_RECIPES = 3000
};

typedef struct {
    int32_t net_id;
    int32_t stack;
} tr_find_owned_t;

typedef struct {
    const int32_t *ids;
    int n;
} tr_find_group_t;

static const int32_t k_grp_birds[] = {2015, 2016, 2017};
static const int32_t k_grp_scorpions[] = {2157, 2156};
static const int32_t k_grp_squirrels[] = {2018, 3563};
static const int32_t k_grp_bugs[] = {3194, 3192, 3193};
static const int32_t k_grp_ducks[] = {2123, 2122};
static const int32_t k_grp_butterflies[] = {
    1998, 2001, 1994, 1995, 1996, 1999, 1997, 2000
};
static const int32_t k_grp_fireflies[] = {1992, 2004};
static const int32_t k_grp_snails[] = {2006, 2007};
static const int32_t k_grp_dragonflies[] = {4334, 4335, 4336, 4338, 4339, 4337};
static const int32_t k_grp_turtles[] = {4464, 4465};
static const int32_t k_grp_macaws[] = {5212, 5300};
static const int32_t k_grp_cockatiels[] = {5312, 5313};
static const int32_t k_grp_cloud[] = {399, 1250};
static const int32_t k_grp_blizzard[] = {1163, 1251};
static const int32_t k_grp_sandstorm[] = {983, 1252};
static const int32_t k_grp_critter[] = {4767, 5453};
static const int32_t k_grp_nature[] = {5309, 5454};
static const int32_t k_grp_fruit[] = {
    4009, 4282, 4283, 4284, 4285, 4286, 4287, 4288, 4289, 4290, 4291, 4292,
    4293, 4294, 4295, 4296, 4297, 5277, 5278
};
static const int32_t k_grp_balloons[] = {3738, 3736, 3737};
static const int32_t k_grp_wood[] = {9, 619, 620, 621, 911, 1729, 2504, 2503, 5215};
static const int32_t k_grp_sand[] = {169, 408, 1246, 370, 3272, 3338, 3274, 3275};
static const int32_t k_grp_iron[] = {22, 704};
static const int32_t k_grp_frag[] = {3458, 3456, 3457, 3459};
static const int32_t k_grp_plate[] = {852, 543, 542, 541, 1151, 529, 853, 4261};

/* RecipeGroup.RegisterGroup order in Recipe.SetupRecipeGroups Recipe.cs:671. */
static const tr_find_group_t k_groups[TR_FIND_GROUP_COUNT] = {
    {k_grp_birds, (int)(sizeof(k_grp_birds) / sizeof(k_grp_birds[0]))},
    {k_grp_scorpions, (int)(sizeof(k_grp_scorpions) / sizeof(k_grp_scorpions[0]))},
    {k_grp_squirrels, (int)(sizeof(k_grp_squirrels) / sizeof(k_grp_squirrels[0]))},
    {k_grp_bugs, (int)(sizeof(k_grp_bugs) / sizeof(k_grp_bugs[0]))},
    {k_grp_ducks, (int)(sizeof(k_grp_ducks) / sizeof(k_grp_ducks[0]))},
    {k_grp_butterflies, (int)(sizeof(k_grp_butterflies) / sizeof(k_grp_butterflies[0]))},
    {k_grp_fireflies, (int)(sizeof(k_grp_fireflies) / sizeof(k_grp_fireflies[0]))},
    {k_grp_snails, (int)(sizeof(k_grp_snails) / sizeof(k_grp_snails[0]))},
    {k_grp_dragonflies, (int)(sizeof(k_grp_dragonflies) / sizeof(k_grp_dragonflies[0]))},
    {k_grp_turtles, (int)(sizeof(k_grp_turtles) / sizeof(k_grp_turtles[0]))},
    {k_grp_macaws, (int)(sizeof(k_grp_macaws) / sizeof(k_grp_macaws[0]))},
    {k_grp_cockatiels, (int)(sizeof(k_grp_cockatiels) / sizeof(k_grp_cockatiels[0]))},
    {k_grp_cloud, (int)(sizeof(k_grp_cloud) / sizeof(k_grp_cloud[0]))},
    {k_grp_blizzard, (int)(sizeof(k_grp_blizzard) / sizeof(k_grp_blizzard[0]))},
    {k_grp_sandstorm, (int)(sizeof(k_grp_sandstorm) / sizeof(k_grp_sandstorm[0]))},
    {k_grp_critter, (int)(sizeof(k_grp_critter) / sizeof(k_grp_critter[0]))},
    {k_grp_nature, (int)(sizeof(k_grp_nature) / sizeof(k_grp_nature[0]))},
    {k_grp_fruit, (int)(sizeof(k_grp_fruit) / sizeof(k_grp_fruit[0]))},
    {k_grp_balloons, (int)(sizeof(k_grp_balloons) / sizeof(k_grp_balloons[0]))},
    {k_grp_wood, (int)(sizeof(k_grp_wood) / sizeof(k_grp_wood[0]))},
    {k_grp_sand, (int)(sizeof(k_grp_sand) / sizeof(k_grp_sand[0]))},
    {k_grp_iron, (int)(sizeof(k_grp_iron) / sizeof(k_grp_iron[0]))},
    {k_grp_frag, (int)(sizeof(k_grp_frag) / sizeof(k_grp_frag[0]))},
    {k_grp_plate, (int)(sizeof(k_grp_plate) / sizeof(k_grp_plate[0]))}
};

static int zone_bit(tr_tick_bits_byte_t b, int bit)
{
    return (int)((b.value >> (unsigned)bit) & 1u);
}

static int player_has_item(const tr_tick_player_t *p, int32_t type)
{
    int i;
    /* Player.useVoidBag Player.cs:19239 / Player.HasItem Player.cs:46199. */
    for (i = 0; i < TR_FIND_INV; i++) {
        if (p->inventory[i].stack > 0 && p->inventory[i].type == type)
            return 1;
    }
    return 0;
}

static int group_contains(int32_t group_id, int32_t type)
{
    const tr_find_group_t *g;
    int i;
    if (group_id < 0 || group_id >= TR_FIND_GROUP_COUNT)
        return 0;
    g = &k_groups[group_id];
    for (i = 0; i < g->n; i++) {
        if (g->ids[i] == type)
            return 1;
    }
    return 0;
}

static int in_id_set(int32_t type, const int32_t *set, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        if (set[i] == type)
            return 1;
    }
    return 0;
}

/* CollectGuideRecipes ingredient test Recipe.cs:629. IsTheSameAs is type
 * equality for vanilla items (netID == type, Item.cs:50699). useWood
 * (Recipe.cs:333), useSand (381), useIronBar (367), useFragment (392), and
 * usePressurePlate (403) each reduce to any<Group> with both ids in the
 * group's id set (the k_grp_* tables list the C# switch cases).
 * AcceptedByItemGroups (Recipe.cs:115) needs one accepted group containing
 * both ids. */
static int guide_recipe_match(int32_t gtype, int row, int32_t req_type)
{
    int i;
    int n;
    if (gtype == req_type)
        return 1;
    if (tr_recipes_any_wood(row)
        && in_id_set(gtype, k_grp_wood, (int)(sizeof(k_grp_wood) / sizeof(k_grp_wood[0])))
        && in_id_set(req_type, k_grp_wood, (int)(sizeof(k_grp_wood) / sizeof(k_grp_wood[0]))))
        return 1;
    if (tr_recipes_any_sand(row)
        && in_id_set(gtype, k_grp_sand, (int)(sizeof(k_grp_sand) / sizeof(k_grp_sand[0])))
        && in_id_set(req_type, k_grp_sand, (int)(sizeof(k_grp_sand) / sizeof(k_grp_sand[0]))))
        return 1;
    if (tr_recipes_any_iron_bar(row)
        && in_id_set(gtype, k_grp_iron, (int)(sizeof(k_grp_iron) / sizeof(k_grp_iron[0])))
        && in_id_set(req_type, k_grp_iron, (int)(sizeof(k_grp_iron) / sizeof(k_grp_iron[0]))))
        return 1;
    if (tr_recipes_any_fragment(row)
        && in_id_set(gtype, k_grp_frag, (int)(sizeof(k_grp_frag) / sizeof(k_grp_frag[0])))
        && in_id_set(req_type, k_grp_frag, (int)(sizeof(k_grp_frag) / sizeof(k_grp_frag[0]))))
        return 1;
    if (tr_recipes_any_pressure_plate(row)
        && in_id_set(gtype, k_grp_plate, (int)(sizeof(k_grp_plate) / sizeof(k_grp_plate[0])))
        && in_id_set(req_type, k_grp_plate, (int)(sizeof(k_grp_plate) / sizeof(k_grp_plate[0]))))
        return 1;
    n = tr_recipes_accepted_groups_count(row);
    for (i = 0; i < n; i++) {
        int32_t g = tr_recipes_accepted_groups_at(row, i);
        if (g < 0)
            break;
        if (group_contains(g, gtype) && group_contains(g, req_type))
            return 1;
    }
    return 0;
}

static int owned_add(tr_find_owned_t *owned, int *n, int32_t net_id, int32_t stack)
{
    int i;
    if (stack <= 0)
        return 0;
    for (i = 0; i < *n; i++) {
        if (owned[i].net_id == net_id) {
            owned[i].stack += stack;
            return 0;
        }
    }
    if (*n >= TR_FIND_OWNED)
        return -1;
    owned[*n].net_id = net_id;
    owned[*n].stack = stack;
    (*n)++;
    return 0;
}

static int32_t owned_get(const tr_find_owned_t *owned, int n, int32_t net_id)
{
    int i;
    for (i = 0; i < n; i++) {
        if (owned[i].net_id == net_id)
            return owned[i].stack;
    }
    return 0;
}

static int32_t group_count_usable(const tr_find_owned_t *owned, int n, int32_t group_id)
{
    const tr_find_group_t *g;
    int32_t sum;
    int i;
    if (group_id < 0 || group_id >= TR_FIND_GROUP_COUNT)
        return 0;
    g = &k_groups[group_id];
    sum = 0;
    for (i = 0; i < g->n; i++)
        sum += owned_get(owned, n, g->ids[i]);
    return sum;
}

static int32_t lookup_need_id(int row, int req_i)
{
    /* Recipe.CreateRequiredItemQuickLookups Recipe.cs:14671. */
    int32_t need = tr_recipes_required_item_type(row, req_i);
    int i;
    int n = tr_recipes_accepted_groups_count(row);
    for (i = 0; i < n; i++) {
        int32_t g = tr_recipes_accepted_groups_at(row, i);
        if (g < 0)
            break;
        if (group_contains(g, need))
            return g + TR_FIND_GROUP_FAKE;
    }
    return need;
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
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_value_t *unwrap_obj(tr_ck_value_t *v)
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

static int ck_i32(const tr_ck_value_t *v, int32_t *out)
{
    if (!v || !out)
        return -1;
    if (v->kind == TR_CK_KIND_NULL)
        return -1;
    if (v->kind == TR_CK_KIND_NULLABLE)
        return ck_i32(v->u.inner, out);
    if (v->kind != TR_CK_KIND_I32)
        return -1;
    *out = v->u.i32;
    return 0;
}

/* Main.guideItem.type, 0 when air (Recipe.FindRecipes Recipe.cs:455 only
 * reads the type; the Name != "" clause is vacuous for a SetDefaults'd
 * vanilla item). probe.guide overrides for port-only reach. */
static int32_t guide_item_type(tr_tick_sim_t *sim)
{
    tr_ck_value_t *v;
    tr_ck_value_t *t;
    int32_t type;
    if (sim->guide_item_override > 0)
        return sim->guide_item_override;
    if (!sim->ck)
        return 0;
    v = ck_named(&sim->ck->bin_section[0], "Main.guideItem");
    if (!v || v->kind == TR_CK_KIND_NULL)
        return 0;
    v = unwrap_obj(v);
    if (!v)
        return 0;
    t = ck_obj_field(v, "type");
    if (t && ck_i32(t, &type) == 0)
        return type;
    return 0;
}

static int collect_typed(tr_find_owned_t *owned, int *nowned,
                         const tr_tick_item_t *items, int cap)
{
    int i;
    for (i = 0; i < cap; i++) {
        if (items[i].stack > 0) {
            if (owned_add(owned, nowned, items[i].net_id, items[i].stack) != 0)
                return -1;
        }
    }
    return 0;
}

static int collect_ck_items(tr_find_owned_t *owned, int *nowned,
                            tr_ck_value_t *items, int slot_cap)
{
    int32_t i;
    int32_t n;
    if (!items)
        return -2;
    if (items->kind == TR_CK_KIND_NULL)
        return 0;
    if (items->kind == TR_CK_KIND_NULLABLE)
        return collect_ck_items(owned, nowned, items->u.inner, slot_cap);
    if (items->kind != TR_CK_KIND_ARRAY && items->kind != TR_CK_KIND_LIST)
        return -2;
    n = items->n;
    if (n > slot_cap)
        n = slot_cap;
    for (i = 0; i < n; i++) {
        tr_ck_value_t *obj = unwrap_obj(&items->u.seq.items[i]);
        tr_ck_value_t *fs;
        tr_ck_value_t *fn;
        int32_t stack;
        int32_t net_id;
        if (!obj)
            continue;
        fs = ck_obj_field(obj, "stack");
        fn = ck_obj_field(obj, "netID");
        if (!fs || ck_i32(fs, &stack) != 0 || stack <= 0)
            continue;
        if (!fn || ck_i32(fn, &net_id) != 0)
            return -2;
        if (owned_add(owned, nowned, net_id, stack) != 0)
            return -1;
    }
    return 0;
}

static int collect_player_chest(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const char *field, tr_find_owned_t *owned,
                                int *nowned)
{
    tr_ck_value_t *pl;
    tr_ck_value_t *chest;
    tr_ck_value_t *items;
    int rc;
    if (!sim->ck || !sim->ck->players.objects)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Recipe.CollectItems player.%s missing Recipe.cs:559",
                                field);
    if (p->who_am_i < 0 || p->who_am_i >= sim->ck->players.count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "Recipe.CollectItems player slot Recipe.cs:559");
    pl = unwrap_obj(&sim->ck->players.objects[p->who_am_i]);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Recipe.CollectItems player object Recipe.cs:559");
    chest = unwrap_obj(ck_obj_field(pl, field));
    if (!chest)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Recipe.CollectItems player.%s missing object Recipe.cs:559",
                                field);
    items = ck_obj_field(chest, "item");
    rc = collect_ck_items(owned, nowned, items, TR_FIND_CHEST);
    if (rc == -1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Recipe.CollectItems %s overflow Recipe.cs:559",
                                field);
    }
    if (rc == -2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Recipe.CollectItems %s item layout Recipe.cs:559",
                                field);
    }
    return TR_TICK_OK;
}

static int collect_world_chest(tr_tick_sim_t *sim, int32_t index,
                               tr_find_owned_t *owned, int *nowned)
{
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *items;
    int rc;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Recipe.CollectItems Main.chest without a checkpoint Recipe.cs:562");
    arr = ck_named(&sim->ck->bin_section[3], "Main.chest");
    if (!arr)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "missing Main.chest collections Recipe.cs:562");
    if (arr->kind == TR_CK_KIND_NULL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Recipe.CollectItems null Main.chest (C# NullReference) Recipe.cs:562");
    if (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest is not an array Recipe.cs:562");
    if (index < 0 || index >= arr->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Recipe.CollectItems chest index (C# IndexOutOfRange) Recipe.cs:562");
    obj = unwrap_obj(&arr->u.seq.items[index]);
    if (!obj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Recipe.CollectItems null chest (C# NullReference) Recipe.cs:562");
    items = ck_obj_field(obj, "item");
    rc = collect_ck_items(owned, nowned, items, TR_FIND_CHEST);
    if (rc == -1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Recipe.CollectItems chest overflow Recipe.cs:562");
    }
    if (rc == -2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Recipe.CollectItems chest item layout Recipe.cs:562");
    }
    return TR_TICK_OK;
}

static int env_ok(tr_tick_sim_t *sim, tr_tick_player_t *p, int row)
{
    /* Recipe.PlayerMeetsEnvironmentConditions Recipe.cs:532 and
     * RecipeLoader.RecipeAvailable RecipeLoader.cs:158 (Conditions.All). */
    int k;
    if (tr_recipes_need_water(row) && !p->adj_water)
        return 0;
    if (tr_recipes_need_honey(row) && !p->adj_honey)
        return 0;
    if (tr_recipes_need_lava(row) && !p->adj_lava)
        return 0;
    if (tr_recipes_need_snow_biome(row) && !zone_bit(p->zone1, 5))
        return 0;
    if (tr_recipes_need_graveyard_biome(row) && !zone_bit(p->zone4, 6))
        return 0;
    for (k = 0; k < tr_recipes_condition_names_count(row); k++) {
        const char *nm = tr_recipes_condition_names_at(row, k);
        if (!nm)
            continue;
        if (strcmp(nm, "Conditions.WorldZenith") == 0) {
            if (!(sim->world.remix_world && sim->world.get_good_world))
                return 0;
            continue;
        }
        if (strcmp(nm, "Conditions.NearWater") == 0
            || strcmp(nm, "Conditions.NearHoney") == 0
            || strcmp(nm, "Conditions.NearLava") == 0
            || strcmp(nm, "Conditions.InSnow") == 0
            || strcmp(nm, "Conditions.InGraveyard") == 0)
            continue;
        return 0;
    }
    return 1;
}

/* Recipe.TryRefocusingRecipe Recipe.cs:655 and VisuallyRepositionRecipes
 * Recipe.cs:647, shared by the guide and the collected-materials branch. */
static int refocus_recipes(tr_tick_sim_t *sim, int32_t old_recipe, float focus_y)
{
    int32_t i;
    /* Recipe.TryRefocusingRecipe Recipe.cs:655. */
    for (i = 0; i < sim->world.num_available_recipes; i++) {
        if (old_recipe == sim->world.available_recipe[i]) {
            sim->world.focus_recipe = i;
            break;
        }
    }
    if (sim->world.focus_recipe >= sim->world.num_available_recipes)
        sim->world.focus_recipe = sim->world.num_available_recipes - 1;
    if (sim->world.focus_recipe < 0)
        sim->world.focus_recipe = 0;
    /* Recipe.VisuallyRepositionRecipes Recipe.cs:647. */
    {
        float num = sim->world.available_recipe_y[sim->world.focus_recipe] - focus_y;
        for (i = 0; i < TR_FIND_MAX_RECIPES; i++)
            sim->world.available_recipe_y[i] -= num;
    }
    return TR_TICK_OK;
}

int tr_recipe_find_recipes(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_find_owned_t owned[TR_FIND_OWNED];
    int nowned = 0;
    int32_t old_recipe;
    int32_t gtype;
    float focus_y;
    int32_t i;
    int32_t j;
    int g;
    int rc;

    if (!sim || !p)
        return TR_TICK_ERR_ARG;

    /* Recipe.FindRecipes Recipe.cs:443 canDelayCheck false. */
    old_recipe = 0;
    focus_y = 0.0f;
    if (sim->world.focus_recipe >= 0 && sim->world.focus_recipe < TR_FIND_MAX_RECIPES) {
        old_recipe = sim->world.available_recipe[sim->world.focus_recipe];
        focus_y = sim->world.available_recipe_y[sim->world.focus_recipe];
    }

    /* Recipe.ClearAvailableRecipes Recipe.cs:638. */
    for (i = 0; i < TR_FIND_MAX_RECIPES; i++)
        sim->world.available_recipe[i] = 0;
    sim->world.num_available_recipes = 0;

    gtype = guide_item_type(sim);
    if (gtype != 0) {
        /* Recipe.CollectGuideRecipes Recipe.cs:610-643. */
        for (i = 0; i < TR_RECIPES_COUNT; i++) {
            if (tr_recipes_create_item_type(i) == 0)
                break;
            if (tr_recipes_disabled(i))
                continue;
            for (j = 0; j < tr_recipes_required_item_count(i); j++) {
                int32_t req_type = tr_recipes_required_item_type(i, j);
                if (req_type == 0)
                    break;
                if (!guide_recipe_match(gtype, i, req_type))
                    continue;
                if (sim->world.num_available_recipes >= TR_FIND_MAX_RECIPES) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED Recipe.AddToAvailableRecipes overflow Recipe.cs:482");
                }
                sim->world.available_recipe[sim->world.num_available_recipes] = i;
                sim->world.num_available_recipes++;
                break;
            }
        }
        return refocus_recipes(sim, old_recipe, focus_y);
    }

    /* Recipe.CollectItemsToCraftWithFrom Recipe.cs:552. */
    if (collect_typed(owned, &nowned, p->inventory, TR_FIND_INV) != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Recipe.CollectItems overflow Recipe.cs:596");
    }

    /* Recipe.cs:556. Player.useVoidBag is inventory type 4131. */
    if (player_has_item(p, TR_FIND_VOID_BAG) && p->chest != -5) {
        if (collect_typed(owned, &nowned, p->bank4_item, TR_FIND_CHEST) != 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Recipe.CollectItems void bag overflow Recipe.cs:556");
        }
    }

    if (p->chest != -1) {
        /* Recipe.cs:559-572. */
        if (p->chest > -1) {
            rc = collect_world_chest(sim, p->chest, owned, &nowned);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (p->chest == -2) {
            rc = collect_player_chest(sim, p, "bank", owned, &nowned);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (p->chest == -3) {
            rc = collect_player_chest(sim, p, "bank2", owned, &nowned);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (p->chest == -4) {
            rc = collect_player_chest(sim, p, "bank3", owned, &nowned);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (p->chest == -5) {
            if (collect_typed(owned, &nowned, p->bank4_item, TR_FIND_CHEST) != 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED Recipe.CollectItems vault overflow Recipe.cs:569");
            }
        } else {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Recipe.CollectItems chest=%d Recipe.cs:559",
                                    (int)p->chest);
        }
    }

    /* PlayerLoader.GetModdedCraftingMaterials is empty without mods. */

    /* Recipe.AddFakeCountsForItemGroups Recipe.cs:582. */
    for (g = 0; g < TR_FIND_GROUP_COUNT; g++) {
        int32_t fake = g + TR_FIND_GROUP_FAKE;
        int32_t n = group_count_usable(owned, nowned, g);
        if (owned_add(owned, &nowned, fake, n) != 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Recipe.AddFakeCounts overflow Recipe.cs:582");
        }
    }

    for (i = 0; i < TR_RECIPES_COUNT; i++) {
        int ok;
        if (tr_recipes_create_item_type(i) == 0)
            break;
        if (tr_recipes_disabled(i))
            continue;
        ok = 1;
        /* Recipe.PlayerMeetsTileRequirements Recipe.cs:542. */
        for (j = 0; j < tr_recipes_required_tile_count(i); j++) {
            int32_t tile = tr_recipes_required_tile_at(i, j);
            if (tile == -1)
                break;
            if (tile < 0 || tile >= TR_FIND_ADJ) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED Recipe.PlayerMeetsTileRequirements tile=%d Recipe.cs:545",
                                        (int)tile);
            }
            if (!p->adj_tile[tile]) {
                ok = 0;
                break;
            }
        }
        if (!ok)
            continue;
        if (!env_ok(sim, p, i))
            continue;
        /* Recipe.CollectedEnoughItemsToCraftRecipeNew Recipe.cs:514. */
        for (j = 0; j < tr_recipes_required_item_count(i); j++) {
            int32_t need_type = lookup_need_id(i, j);
            int32_t need_stack = tr_recipes_required_item_stack(i, j);
            if (tr_recipes_required_item_type(i, j) == 0)
                break;
            if (owned_get(owned, nowned, need_type) < need_stack) {
                ok = 0;
                break;
            }
        }
        if (!ok)
            continue;
        if (sim->world.num_available_recipes >= TR_FIND_MAX_RECIPES) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Recipe.AddToAvailableRecipes overflow Recipe.cs:482");
        }
        sim->world.available_recipe[sim->world.num_available_recipes] = i;
        sim->world.num_available_recipes++;
    }

    return refocus_recipes(sim, old_recipe, focus_y);
}

int tr_tick_player_find_recipes(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p;
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= sim->player_count || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player.FindRecipes",
                                (int)slot);
    p = &sim->players[slot];
    return tr_recipe_find_recipes(sim, p);
}
