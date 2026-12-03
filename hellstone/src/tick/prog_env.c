/*
 * Legal Terraria Progression RL ABI implementation.
 * Drives the client-faithful tick (client_frame + tr_tick_apply_action +
 * tr_tick_run_in_world + tr_tick_player_craft) with zero teleports,
 * zero auto-aim, and zero item injection.
 */

#include "terraria/prog_env.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "terraria/client_frame.h"
#include "terraria/player/player.h"
#include "terraria/tables/recipes.h"
#include "terraria/tick_driver.h"

enum {
    PG_DUMMY_CRAFT_ID = 999999
};

/* Item IDs */
enum {
    PG_IT_IRON_PICK = 1,
    PG_IT_DIRT = 2,
    PG_IT_STONE = 3,
    PG_IT_TORCH = 8,
    PG_IT_WOOD = 9,
    PG_IT_IRON_ORE = 11,
    PG_IT_COPPER_ORE = 12,
    PG_IT_GOLD_ORE = 13,
    PG_IT_SILVER_ORE = 14,
    PG_IT_IRON_BAR = 22,
    PG_IT_GEL = 23,
    PG_IT_WOOD_SWORD = 24,
    PG_IT_FURNACE = 33,
    PG_IT_IRON_ANVIL = 35,
    PG_IT_WORKBENCH = 36,
    PG_IT_WOOD_BOW = 39,
    PG_IT_WOOD_ARROW = 40,
    PG_IT_COPPER_COIN = 71,
    PG_IT_SILVER_COIN = 72,
    PG_IT_GOLD_COIN = 73,
    PG_IT_PLAT_COIN = 74,
    PG_IT_PLATFORM = 94,
    PG_IT_TIN_ORE = 699,
    PG_IT_LEAD_ORE = 700,
    PG_IT_TUNGSTEN_ORE = 701,
    PG_IT_PLAT_ORE = 702,
    PG_IT_LEAD_BAR = 704,
    PG_IT_LEAD_ANVIL = 716,
    PG_IT_LEAD_PICK = 3499,
    PG_IT_COPPER_AXE = 3506,
    PG_IT_COPPER_PICK = 3509,
    PG_IT_COPPER_SHORTSWORD = 3507
};

/* Tile IDs */
enum {
    PG_TL_STONE = 1,
    PG_TL_TREE = 5,
    PG_TL_IRON = 6,
    PG_TL_COPPER = 7,
    PG_TL_GOLD = 8,
    PG_TL_SILVER = 9,
    PG_TL_ANVIL = 16,
    PG_TL_FURNACE = 17,
    PG_TL_WORKBENCH = 18,
    PG_TL_TIN = 166,
    PG_TL_LEAD = 167,
    PG_TL_TUNGSTEN = 168,
    PG_TL_PLATINUM = 169
};

static float pg_clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static int pg_is_hostile(const tr_tick_npc_t *n)
{
    return n->active && !n->town_npc && !n->friendly && n->catch_item == 0
        && n->life_max > 1;
}

static int pg_is_ore_tile(uint16_t t)
{
    return t == PG_TL_IRON || t == PG_TL_COPPER || t == PG_TL_GOLD
        || t == PG_TL_SILVER || t == PG_TL_TIN || t == PG_TL_LEAD
        || t == PG_TL_TUNGSTEN || t == PG_TL_PLATINUM;
}

static int pg_is_ore_item(int32_t t)
{
    return t == PG_IT_IRON_ORE || t == PG_IT_COPPER_ORE || t == PG_IT_GOLD_ORE
        || t == PG_IT_SILVER_ORE || t == PG_IT_TIN_ORE || t == PG_IT_LEAD_ORE
        || t == PG_IT_TUNGSTEN_ORE || t == PG_IT_PLAT_ORE;
}

static int pg_count_item(const tr_tick_player_t *p, int32_t type)
{
    int i;
    int n = 0;
    for (i = 0; i < 58; i++) {
        if (p->inventory[i].type == type && p->inventory[i].stack > 0)
            n += p->inventory[i].stack;
    }
    return n;
}

static int pg_count_ore(const tr_tick_player_t *p)
{
    return pg_count_item(p, PG_IT_COPPER_ORE)
        + pg_count_item(p, PG_IT_TIN_ORE)
        + pg_count_item(p, PG_IT_IRON_ORE)
        + pg_count_item(p, PG_IT_LEAD_ORE)
        + pg_count_item(p, PG_IT_SILVER_ORE)
        + pg_count_item(p, PG_IT_TUNGSTEN_ORE)
        + pg_count_item(p, PG_IT_GOLD_ORE)
        + pg_count_item(p, PG_IT_PLAT_ORE);
}

static int pg_tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int pg_tile_near(const tr_tick_sim_t *sim, uint16_t type, int32_t radius)
{
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    int32_t px = (int32_t)((p->position.x + (float)p->width * 0.5f) / 16.0f);
    int32_t py = (int32_t)((p->position.y + (float)p->height) / 16.0f);
    int32_t dx;
    int32_t dy;

    for (dy = -radius; dy <= radius; dy++) {
        for (dx = -radius; dx <= radius; dx++) {
            int32_t x = px + dx;
            int32_t y = py + dy;
            if (pg_tile_active(w, x, y) && w->tile_type[tr_tile_id(w, x, y)] == type)
                return 1;
        }
    }
    return 0;
}

/* Map discrete recipe slot 1..10 to up to 3 candidate created item IDs. */
static int pg_recipe_candidates(int32_t slot, int32_t out[3])
{
    out[0] = out[1] = out[2] = 0;
    switch (slot) {
    case TR_PROG_CRAFT_WORKBENCH:  out[0] = PG_IT_WORKBENCH; return 1;
    case TR_PROG_CRAFT_TORCH:      out[0] = PG_IT_TORCH; return 1;
    case TR_PROG_CRAFT_FURNACE:    out[0] = PG_IT_FURNACE; return 1;
    case TR_PROG_CRAFT_WOOD_SWORD: out[0] = PG_IT_WOOD_SWORD; return 1;
    case TR_PROG_CRAFT_WOOD_BOW:   out[0] = PG_IT_WOOD_BOW; return 1;
    case TR_PROG_CRAFT_WOOD_ARROW: out[0] = PG_IT_WOOD_ARROW; return 1;
    case TR_PROG_CRAFT_PLATFORM:   out[0] = PG_IT_PLATFORM; return 1;
    case TR_PROG_CRAFT_METAL_BAR:
        out[0] = PG_IT_IRON_BAR;
        out[1] = PG_IT_LEAD_BAR;
        return 2;
    case TR_PROG_CRAFT_ANVIL:
        out[0] = PG_IT_IRON_ANVIL;
        out[1] = PG_IT_LEAD_ANVIL;
        return 2;
    case TR_PROG_CRAFT_METAL_PICK:
        out[0] = PG_IT_IRON_PICK;
        out[1] = PG_IT_LEAD_PICK;
        out[2] = PG_IT_COPPER_PICK;
        return 3;
    default:
        return 0;
    }
}

static int32_t pg_find_available_candidate(const tr_tick_sim_t *sim, int32_t slot)
{
    int32_t cands[3];
    int n = pg_recipe_candidates(slot, cands);
    int k;
    int32_t i;

    for (k = 0; k < n; k++) {
        for (i = 0; i < sim->world.num_available_recipes; i++) {
            int32_t ri = sim->world.available_recipe[i];
            if (ri >= 0 && ri < TR_RECIPES_COUNT
                && tr_recipes_create_item_type(ri) == cands[k]) {
                return cands[k];
            }
        }
    }
    return 0;
}

static int pg_refresh_recipes(tr_tick_sim_t *sim)
{
    int rc;
    sim->craft_item_id = PG_DUMMY_CRAFT_ID;
    rc = tr_tick_player_craft(sim, 0);
    sim->craft_item_id = 0;
    return rc;
}

int tr_prog_setup(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                  tr_prog_state_t *st, int32_t max_ticks)
{
    int32_t pi;
    int32_t fi;
    int32_t i;
    const tr_tick_player_t *p;

    if (!sim || !ck || !st)
        return TR_TICK_ERR_ARG;

    sim->main_rand.verify = 0;
    sim->gen_rand.verify = 0;
    sim->main_rand.calls = NULL;
    sim->gen_rand.calls = NULL;
    sim->world.ded_serv = 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    sim->world.wave_quality = 0;
    sim->world.use_heat_distortion = 0;
    sim->world.use_storm_effects = 0;
    sim->player_update_abort = 0;

    for (pi = 0; pi < sim->player_count && pi < TR_TICK_SIM_PLAYER_CAP; pi++)
        sim->players[pi].release_use_item = 1;

    for (pi = 0; pi < ck->players.count; pi++) {
        tr_ck_value_t *obj;
        if (tr_tick_player_pool_decode(ck, pi) != TR_CK_OK)
            return TR_TICK_ERR_STATE;
        obj = &ck->players.objects[pi];
        if (obj->kind != TR_CK_KIND_OBJECT)
            continue;
        for (fi = 0; fi < obj->n; fi++) {
            if (obj->u.object.names[fi]
                && strcmp(obj->u.object.names[fi], "releaseUseItem") == 0
                && obj->u.object.fields[fi].kind == TR_CK_KIND_BOOL
                && !obj->u.object.fields[fi].b) {
                obj->u.object.fields[fi].b = 1;
                ck->player_tree_edited[pi] = 1;
            }
        }
    }

    sim->scene_scan_cache = 1;
    sim->player_update_full = 1;
    sim->world.ignore_errors = 1;
    sim->world.show_item_text = 0;
    sim->waterfall_lights = 1;
    sim->client_skies = 1;

    if (tr_client_frame_start(sim) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    if (pg_refresh_recipes(sim) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;

    memset(st, 0, sizeof(*st));
    st->max_ticks = max_ticks > 0 ? max_ticks : 1;
    p = &sim->players[0];
    st->prev_life = p->stat_life;
    st->prev_wood = pg_count_item(p, PG_IT_WOOD);
    st->prev_stone = pg_count_item(p, PG_IT_STONE);
    st->prev_ore = pg_count_ore(p);
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        st->npc_live[i] = n->active ? 1u : 0u;
        st->npc_life[i] = n->life;
        st->npc_type[i] = n->type;
    }
    return TR_TICK_OK;
}

static void pg_build_tick_action(const tr_tick_sim_t *sim,
                                 const int32_t act[TR_PROG_ACT],
                                 tr_tick_action_t *ta)
{
    static const float k_dirs[8][2] = {
        {1.0f, 0.0f}, {0.70710678f, 0.70710678f}, {0.0f, 1.0f},
        {-0.70710678f, 0.70710678f}, {-1.0f, 0.0f}, {-0.70710678f, -0.70710678f},
        {0.0f, -1.0f}, {0.70710678f, -0.70710678f}
    };
    const tr_tick_player_t *p = &sim->players[0];
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    int32_t aim = act[3];
    int32_t dir_idx;
    float radius;
    int32_t slot = act[4];

    if (aim < 0)
        aim = 0;
    if (aim > 15)
        aim = 15;
    dir_idx = aim & 7;
    radius = (aim >= 8) ? (4.5f * 16.0f) : (2.0f * 16.0f);

    if (slot < 0)
        slot = 0;
    if (slot >= TR_PROG_HOTBAR)
        slot = TR_PROG_HOTBAR - 1;

    tr_tick_action_idle(ta);
    ta->left = (uint8_t)(act[0] == TR_PROG_MOVE_LEFT ? 1 : 0);
    ta->right = (uint8_t)(act[0] == TR_PROG_MOVE_RIGHT ? 1 : 0);
    ta->jump = (uint8_t)(act[1] == TR_PROG_VERT_JUMP ? 1 : 0);
    ta->down = (uint8_t)(act[1] == TR_PROG_VERT_DOWN ? 1 : 0);
    if (act[2] == TR_PROG_USE_LEFT) {
        ta->use = 1;
        ta->mouse_left = 1;
    } else if (act[2] == TR_PROG_USE_RIGHT) {
        ta->interact = 1;
        ta->mouse_right = 1;
    }
    ta->mouse_x = (int32_t)(cx + k_dirs[dir_idx][0] * radius);
    ta->mouse_y = (int32_t)(cy + k_dirs[dir_idx][1] * radius);
    ta->selected_item = slot;
}

int tr_prog_step(tr_tick_sim_t *sim, tr_prog_state_t *st,
                 const int32_t act[TR_PROG_ACT])
{
    tr_tick_action_t ta;
    int rc;
    int32_t i;

    if (!sim || !st || !act)
        return TR_TICK_ERR_ARG;

    pg_build_tick_action(sim, act, &ta);

    rc = tr_client_frame_before_tick(sim, 0);
    if (rc == TR_TICK_OK)
        rc = tr_tick_apply_action(sim, &ta);
    if (rc == TR_TICK_OK) {
        tr_client_frame_after_action(sim, ta.mouse_left || ta.use,
                                     ta.mouse_right || ta.interact);
        rc = tr_tick_run_in_world(sim);
    }

    sim->players[0].is_controlled_by_film = 0;
    sim->world.ded_serv = sim->client.on ? 0 : 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    st->ticks++;

    if (rc != TR_TICK_OK)
        return rc;

    /* Track hostile NPC kills since previous tick. */
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        if (st->npc_live[i] && !n->town_npc && !n->friendly && n->catch_item == 0) {
            if (!n->active && st->npc_life[i] > 0 && n->life <= 0)
                st->kills++;
        }
        st->npc_live[i] = n->active ? 1u : 0u;
        st->npc_life[i] = n->life;
        st->npc_type[i] = n->type;
    }

    /* Refresh adj_tile + available_recipe; attempt discrete recipe if requested. */
    rc = pg_refresh_recipes(sim);
    if (rc != TR_TICK_OK)
        return rc;

    st->last_craft_rc = TR_TICK_OK;
    st->last_craft_item = 0;
    if (act[5] >= 1 && act[5] <= TR_PROG_CRAFT_COUNT) {
        int32_t item_id = pg_find_available_candidate(sim, act[5]);
        if (item_id > 0) {
            sim->craft_item_id = item_id;
            rc = tr_tick_player_craft(sim, 0);
            sim->craft_item_id = 0;
            st->last_craft_rc = rc;
            st->last_craft_item = item_id;
            if (rc != TR_TICK_OK)
                return rc;
            rc = pg_refresh_recipes(sim);
        }
    }
    return rc;
}

static float pg_encode_tile(const tr_tick_sim_t *sim, const tr_world_t *w,
                            int32_t x, int32_t y)
{
    size_t id;
    uint16_t t;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 1.0f;
    id = tr_tile_id(w, x, y);
    if (w->state[id].bits & TR_STATE_ACTIVE) {
        t = w->tile_type[id];
        if (t == PG_TL_TREE)
            return 0.4f;
        if (pg_is_ore_tile(t))
            return 0.6f;
        if (t == PG_TL_ANVIL || t == PG_TL_FURNACE || t == PG_TL_WORKBENCH)
            return 0.8f;
        if (t < 699 && sim->world.tile_solid[t])
            return sim->world.tile_solid_top[t] ? 0.25f : 1.0f;
        return 0.1f;
    }
    if (w->liquid && w->liquid[id].amount > 0)
        return -0.5f;
    return 0.0f;
}

static float pg_item_drop_category(int32_t t)
{
    if (t == PG_IT_WOOD)
        return 0.2f;
    if (pg_is_ore_item(t))
        return 0.4f;
    if (t == PG_IT_STONE)
        return 0.6f;
    if (t == PG_IT_GEL)
        return 0.8f;
    if (t >= PG_IT_COPPER_COIN && t <= PG_IT_PLAT_COIN)
        return 0.9f;
    return 1.0f;
}

static float pg_hotbar_category(const tr_tick_item_t *it)
{
    int32_t t = it->type;
    if (t <= 0 || it->stack <= 0)
        return 0.0f;
    if (it->pick > 0)
        return 0.2f;
    if (it->axe > 0)
        return 0.3f;
    if (t == PG_IT_WOOD)
        return 0.4f;
    if (t == PG_IT_STONE)
        return 0.5f;
    if (t == PG_IT_DIRT)
        return 0.6f;
    if (t == PG_IT_TORCH)
        return 0.7f;
    if (t == PG_IT_WORKBENCH)
        return 0.8f;
    if (t == PG_IT_FURNACE)
        return 0.9f;
    if (it->damage > 0)
        return 0.1f;
    return 1.0f;
}

void tr_prog_observe_actor(const tr_tick_sim_t *sim, float obs[TR_PROG_OBS])
{
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    int32_t tx = (int32_t)(cx / 16.0f);
    int32_t ty = (int32_t)(cy / 16.0f);
    int o = 0;
    int32_t i;
    int32_t j;
    int k;
    float best_d[TR_PROG_NPCS];
    int32_t best_i[TR_PROG_NPCS];
    float ibest_d[TR_PROG_ITEMS];
    int32_t ibest_i[TR_PROG_ITEMS];

    /* [0..314]: 15x21 material-encoded tile grid (row-major for Conv2D). */
    for (j = 0; j < TR_PROG_GRID_H; j++) {
        for (i = 0; i < TR_PROG_GRID_W; i++) {
            int32_t gx = tx - TR_PROG_GRID_W / 2 + i;
            int32_t gy = ty - TR_PROG_GRID_H / 2 + j;
            obs[o++] = pg_encode_tile(sim, w, gx, gy);
        }
    }

    /* Player state (13 floats). */
    obs[o++] = pg_clampf(p->velocity.x / 8.0f, -2.0f, 2.0f);
    obs[o++] = pg_clampf(p->velocity.y / 8.0f, -2.0f, 2.0f);
    obs[o++] = p->stat_life_max2 > 0 ? (float)p->stat_life / (float)p->stat_life_max2 : 0.0f;
    obs[o++] = (float)p->direction;
    obs[o++] = p->velocity.y == 0.0f ? 1.0f : 0.0f;
    obs[o++] = p->item_animation > 0 ? 1.0f : 0.0f;
    obs[o++] = pg_clampf((float)p->item_animation / 30.0f, 0.0f, 1.0f);
    obs[o++] = p->release_use_item ? 1.0f : 0.0f;
    obs[o++] = (float)p->selected_item / 9.0f;
    obs[o++] = pg_clampf(((cy / 16.0f) - (float)sim->world.world_surface) / 100.0f, -2.0f, 4.0f);
    obs[o++] = sim->world.day_time ? 1.0f : 0.0f;
    obs[o++] = (float)sin(sim->world.time / 54000.0 * 3.14159265358979323846);
    obs[o++] = (float)cos(sim->world.time / 54000.0 * 3.14159265358979323846);

    /* 6 nearest visible/local NPCs. */
    for (k = 0; k < TR_PROG_NPCS; k++) {
        best_d[k] = 1e9f;
        best_i[k] = -1;
    }
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        float dx;
        float dy;
        float d;
        if (!n->active)
            continue;
        dx = n->position.x + (float)n->width * 0.5f - cx;
        dy = n->position.y + (float)n->height * 0.5f - cy;
        d = sqrtf(dx * dx + dy * dy);
        for (k = 0; k < TR_PROG_NPCS; k++) {
            if (d < best_d[k]) {
                int m;
                for (m = TR_PROG_NPCS - 1; m > k; m--) {
                    best_d[m] = best_d[m - 1];
                    best_i[m] = best_i[m - 1];
                }
                best_d[k] = d;
                best_i[k] = i;
                break;
            }
        }
    }
    for (k = 0; k < TR_PROG_NPCS; k++) {
        if (best_i[k] >= 0 && best_d[k] < 800.0f) {
            const tr_tick_npc_t *n = &sim->npcs[best_i[k]];
            obs[o++] = (n->position.x + (float)n->width * 0.5f - cx) / 800.0f;
            obs[o++] = (n->position.y + (float)n->height * 0.5f - cy) / 800.0f;
            obs[o++] = pg_clampf(n->velocity.x / 8.0f, -2.0f, 2.0f);
            obs[o++] = pg_clampf(n->velocity.y / 8.0f, -2.0f, 2.0f);
            if (pg_is_hostile(n)) {
                obs[o++] = n->life_max > 0 ? (float)n->life / (float)n->life_max : 1.0f;
            } else {
                obs[o++] = -0.5f;
            }
        } else {
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
        }
    }

    /* 6 nearest dropped items. */
    for (k = 0; k < TR_PROG_ITEMS; k++) {
        ibest_d[k] = 1e9f;
        ibest_i[k] = -1;
    }
    for (i = 0; i < sim->item_count && i < TR_TICK_SIM_ITEM_CAP; i++) {
        const tr_tick_item_t *it = &sim->items[i];
        float dx;
        float dy;
        float d;
        if (!it->active)
            continue;
        dx = it->position.x - cx;
        dy = it->position.y - cy;
        d = sqrtf(dx * dx + dy * dy);
        for (k = 0; k < TR_PROG_ITEMS; k++) {
            if (d < ibest_d[k]) {
                int m;
                for (m = TR_PROG_ITEMS - 1; m > k; m--) {
                    ibest_d[m] = ibest_d[m - 1];
                    ibest_i[m] = ibest_i[m - 1];
                }
                ibest_d[k] = d;
                ibest_i[k] = i;
                break;
            }
        }
    }
    for (k = 0; k < TR_PROG_ITEMS; k++) {
        if (ibest_i[k] >= 0 && ibest_d[k] < 800.0f) {
            const tr_tick_item_t *it = &sim->items[ibest_i[k]];
            obs[o++] = (it->position.x - cx) / 800.0f;
            obs[o++] = (it->position.y - cy) / 800.0f;
            obs[o++] = pg_item_drop_category(it->type);
        } else {
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
        }
    }

    /* Hotbar 10 slots: category + normalized stack count. */
    for (k = 0; k < TR_PROG_HOTBAR; k++) {
        const tr_tick_item_t *it = &p->inventory[k];
        obs[o++] = pg_hotbar_category(it);
        obs[o++] = (it->type > 0 && it->stack > 0)
            ? pg_clampf((float)it->stack / 99.0f, 0.0f, 1.0f) : 0.0f;
    }

    /* Key material totals (9 floats). */
    {
        float wood = (float)pg_count_item(p, PG_IT_WOOD);
        float stone = (float)pg_count_item(p, PG_IT_STONE);
        float dirt = (float)pg_count_item(p, PG_IT_DIRT);
        float gel = (float)pg_count_item(p, PG_IT_GEL);
        float ore = (float)(pg_count_item(p, PG_IT_IRON_ORE) + pg_count_item(p, PG_IT_LEAD_ORE));
        float bars = (float)(pg_count_item(p, PG_IT_IRON_BAR) + pg_count_item(p, PG_IT_LEAD_BAR));
        float torches = (float)pg_count_item(p, PG_IT_TORCH);
        float bench = (float)pg_count_item(p, PG_IT_WORKBENCH);
        float furnace = (float)pg_count_item(p, PG_IT_FURNACE);
        obs[o++] = wood / (wood + 50.0f);
        obs[o++] = stone / (stone + 50.0f);
        obs[o++] = dirt / (dirt + 50.0f);
        obs[o++] = gel / (gel + 20.0f);
        obs[o++] = ore / (ore + 20.0f);
        obs[o++] = bars / (bars + 10.0f);
        obs[o++] = torches / (torches + 20.0f);
        obs[o++] = bench / (bench + 2.0f);
        obs[o++] = furnace / (furnace + 2.0f);
    }

    /* Craftable-recipe bitmask (10 floats). */
    for (k = 1; k <= TR_PROG_CRAFT_COUNT; k++)
        obs[o++] = pg_find_available_candidate(sim, k) > 0 ? 1.0f : 0.0f;
}

static void pg_nearest_tile_kind(const tr_tick_sim_t *sim, int kind,
                                 int32_t rx, int32_t ry, float out[3])
{
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    int32_t px = (int32_t)((p->position.x + (float)p->width * 0.5f) / 16.0f);
    int32_t py = (int32_t)((p->position.y + (float)p->height * 0.5f) / 16.0f);
    int32_t x0 = px - rx < 1 ? 1 : px - rx;
    int32_t x1 = px + rx >= w->width ? w->width - 1 : px + rx;
    int32_t y0 = py - ry < 1 ? 1 : py - ry;
    int32_t y1 = py + ry >= w->height ? w->height - 1 : py + ry;
    int32_t best_d2 = 1 << 30;
    int32_t bx = 0;
    int32_t by = 0;
    int32_t x;
    int32_t y;

    for (y = y0; y <= y1; y++) {
        for (x = x0; x <= x1; x++) {
            size_t id = tr_tile_id(w, x, y);
            uint16_t t;
            int match = 0;
            int32_t dx;
            int32_t dy;
            int32_t d2;
            if (!(w->state[id].bits & TR_STATE_ACTIVE))
                continue;
            t = w->tile_type[id];
            switch (kind) {
            case 0: /* surface tree trunk */
                match = (t == PG_TL_TREE && y <= (int32_t)sim->world.world_surface + 20);
                break;
            case 1: /* stone */
                match = (t == PG_TL_STONE);
                break;
            case 2: /* ore */
                match = pg_is_ore_tile(t);
                break;
            case 3: /* workbench */
                match = (t == PG_TL_WORKBENCH);
                break;
            case 4: /* furnace */
                match = (t == PG_TL_FURNACE);
                break;
            default:
                break;
            }
            if (!match)
                continue;
            dx = x - px;
            dy = y - py;
            d2 = dx * dx + dy * dy;
            if (d2 < best_d2) {
                best_d2 = d2;
                bx = dx;
                by = dy;
            }
        }
    }

    if (best_d2 < (1 << 30)) {
        out[0] = pg_clampf((float)bx / 100.0f, -2.0f, 2.0f);
        out[1] = pg_clampf((float)by / 100.0f, -2.0f, 2.0f);
        out[2] = pg_clampf(sqrtf((float)best_d2) / 100.0f, 0.0f, 2.0f);
    } else {
        out[0] = 0.0f;
        out[1] = 0.0f;
        out[2] = 1.0f;
    }
}

void tr_prog_observe_critic(const tr_tick_sim_t *sim,
                            const tr_prog_state_t *st,
                            float critic_obs[TR_PROG_CRITIC_OBS])
{
    const tr_tick_player_t *p = &sim->players[0];
    int o = 0;
    int32_t i;
    int k;
    int32_t hostiles = 0;

    pg_nearest_tile_kind(sim, 0, 140, 80, &critic_obs[o]); o += 3;
    pg_nearest_tile_kind(sim, 1, 100, 80, &critic_obs[o]); o += 3;
    pg_nearest_tile_kind(sim, 2, 100, 80, &critic_obs[o]); o += 3;
    pg_nearest_tile_kind(sim, 3, 60, 40, &critic_obs[o]); o += 3;
    pg_nearest_tile_kind(sim, 4, 60, 40, &critic_obs[o]); o += 3;

    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (pg_is_hostile(&sim->npcs[i]))
            hostiles++;
    }
    critic_obs[o++] = pg_clampf((float)hostiles / 10.0f, 0.0f, 2.0f);

    /* 12 milestone bits (bits 0..9 active, bits 10..11 reserved). */
    for (k = 0; k < 12; k++)
        critic_obs[o++] = (st->milestones & (1u << k)) ? 1.0f : 0.0f;

    critic_obs[o++] = st->max_ticks > 0
        ? pg_clampf((float)(st->max_ticks - st->ticks) / (float)st->max_ticks, 0.0f, 1.0f)
        : 0.0f;
    critic_obs[o++] = p->stat_life_max2 > 0
        ? (float)p->stat_life / (float)p->stat_life_max2 : 0.0f;
    critic_obs[o++] = pg_clampf((float)pg_count_item(p, PG_IT_WOOD) / 50.0f, 0.0f, 2.0f);
    critic_obs[o++] = pg_clampf((float)pg_count_item(p, PG_IT_STONE) / 50.0f, 0.0f, 2.0f);
}

float tr_prog_reward(const tr_tick_sim_t *sim, tr_prog_state_t *st,
                     int enable_shaping)
{
    static const float k_m_rew[TR_PROG_MILESTONE_COUNT] = {
        1.0f, 2.0f, 3.0f, 4.0f, 3.0f, 3.0f, 2.0f, 4.0f, 3.0f, 3.0f
    };
    const tr_tick_player_t *p = &sim->players[0];
    int32_t wood = pg_count_item(p, PG_IT_WOOD);
    int32_t stone = pg_count_item(p, PG_IT_STONE);
    int32_t ore = pg_count_ore(p);
    int32_t wb = pg_count_item(p, PG_IT_WORKBENCH);
    int32_t torch = pg_count_item(p, PG_IT_TORCH);
    int32_t furnace = pg_count_item(p, PG_IT_FURNACE);
    int32_t sword = pg_count_item(p, PG_IT_WOOD_SWORD);
    uint32_t hit = 0;
    float rew = 0.0f;
    int k;

    if (wood >= 1)
        hit |= TR_PROG_M_WOOD_1;
    if (wood >= 10)
        hit |= TR_PROG_M_WOOD_10;
    if (wb >= 1 || st->last_craft_item == PG_IT_WORKBENCH)
        hit |= TR_PROG_M_CRAFT_BENCH;
    if (pg_tile_near(sim, PG_TL_WORKBENCH, 8))
        hit |= TR_PROG_M_PLACE_BENCH;
    if (stone >= 20)
        hit |= TR_PROG_M_STONE_20;
    if (ore >= 1)
        hit |= TR_PROG_M_MINE_ORE;
    if (torch >= 1 || st->last_craft_item == PG_IT_TORCH)
        hit |= TR_PROG_M_CRAFT_TORCH;
    if (furnace >= 1 || st->last_craft_item == PG_IT_FURNACE)
        hit |= TR_PROG_M_CRAFT_FURNACE;
    if (sword >= 1 || st->last_craft_item == PG_IT_WOOD_SWORD)
        hit |= TR_PROG_M_CRAFT_SWORD;
    if (st->kills >= 1)
        hit |= TR_PROG_M_KILL_HOSTILE;

    for (k = 0; k < TR_PROG_MILESTONE_COUNT; k++) {
        uint32_t bit = 1u << k;
        if ((hit & bit) && !(st->milestones & bit)) {
            st->milestones |= bit;
            rew += k_m_rew[k];
        }
    }

    if (enable_shaping) {
        if (wood > st->prev_wood)
            rew += 0.05f * (float)(wood - st->prev_wood);
        if (stone > st->prev_stone)
            rew += 0.03f * (float)(stone - st->prev_stone);
        if (ore > st->prev_ore)
            rew += 0.10f * (float)(ore - st->prev_ore);
        if (p->stat_life < st->prev_life)
            rew -= 0.02f * (float)(st->prev_life - p->stat_life);
        if (p->dead || p->stat_life <= 0)
            rew -= 2.0f;
    }

    st->prev_wood = wood;
    st->prev_stone = stone;
    st->prev_ore = ore;
    st->prev_life = p->stat_life;
    return rew;
}
