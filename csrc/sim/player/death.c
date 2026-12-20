/* Player death and respawn lifecycle for type-B phases player.KillMe and
 * player.UpdateDead. Oracle: Player.KillMe Player.cs:32033, UpdateDead
 * Player.cs:14551, Spawn Player.cs:31022, DropCoins Player.cs:44643,
 * DropTombstone Player.cs:32254. Softcore / dedicated-server / netMode 0.
 *
 * Phase player still returns inside UpdateBiomes (Player.cs:14188 NRE), so
 * these arms never run on the live-pilot player fixtures. Named phases
 * invoke the methods directly. Player.Hurt is not ported here; the
 * player-npc-collision / fall-damage / lava lanes own Hurt. This lane
 * reaches KillMe through player.KillMe (ByOther(8), hitDirection 1).
 */

#include "terraria/player/player.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/buff.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_worldgen.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_PLAYER_INV = 59,
    TR_NPC_TYPES = 688,
    TR_DEATH_GENERIC_N = 76,
    TR_DATETIME_KIND_LOCAL = 2
};

/* .NET DateTime ticks for 2026-08-26 00:00:00. Calendar_date of every
 * tick fixture. Kind Local. */
static const int64_t k_calendar_ticks = 639232992000000000LL;

static const char *const k_fell[9] = {
    " fell to their death.", " didn't bounce.", " invented gravity.",
    " discovered the meaning of defenestration.", " was freeeee, free-fallin'.",
    " tried to ice skate uphill.", " thought they could fly.", " left a crater.",
    " forgot their happy thought."
};

static const char *const k_lava[5] = {
    " got melted.", " was incinerated.", " tried to swim in lava.",
    " likes to play in magma.", " is bad at the Floor Is Lava."
};

/* DeathTextGeneric in en-US Main.json order (Lang.cs:968,
 * LanguageManager.cs:377); "{0}" is the player name, "{1}" the world name. */
static const char *const k_generic[TR_DEATH_GENERIC_N] = {
    " was slain",
    " was eviscerated",
    " was murdered",
    "'s face was torn off",
    "'s entrails were ripped out",
    " was destroyed",
    "'s skull was crushed",
    " got massacred",
    " got impaled",
    " was torn in half",
    " was decapitated",
    " let their arms get torn off",
    " watched their innards become outards",
    " was brutally dissected",
    "'s extremities were detached",
    "'s body was mangled",
    "'s vital organs were ruptured",
    " was turned into a pile of flesh",
    " was removed from {1}",
    " got snapped in half",
    " was cut down the middle",
    " was chopped up",
    "'s plea for death was answered",
    "'s meat was ripped off the bone",
    "'s flailing about was finally stopped",
    " had their head removed",
    "'s bowels were unplugged",
    "'s journey was ended",
    " was sent to Ocram's House",
    " was macerated",
    " was exsanguinated",
    " was sent to the bone zone",
    " was spontaneously lobotomized",
    " was pressed into a succulent pulp",
    " was ground into sad meat",
    "'s bones were shattered",
    " was turned into monster food",
    " had their home remodeled",
    " was voluntold to donate blood",
    " had their cap peeled back",
    "'s top knot was carved off",
    "'s parts were misplaced",
    " was blended into a zesty sauce",
    "'s spine was ripped out",
    "'s living streak was ended",
    " received a forced amputation",
    "'s neck was snapped",
    " was shredded to bits",
    " succumbed to a fatal injury",
    " was informed of their expiration date",
    "'s incompetence was put on display",
    "'s soul was extractinated",
    " underwent a merciful euthanasia",
    " was eaten from the bottom up",
    " was deboned",
    " had both kidneys stolen",
    "'s depravity was ended",
    "'s disc was herniated",
    "'s body was donated to science",
    " had their brain turned to jam",
    " was turned into long pig",
    " was sent to the farm",
    "'s clogs were popped",
    "'s ticker was stopped",
    " was whacked in the head",
    " got rubbed out",
    " was degloved",
    " was flayed",
    " was ganked",
    " got spanked",
    " got got",
    " got murked",
    " was put in a glass coffin",
    " was put on the wrong side of the grass",
    " will quickly be forgotten",
    " was smote",
};

#include "npc_names.inc"
#include "proj_names.inc"

static const char *npc_type_name(int32_t net_id)
{
    /* Lang.GetNPCName Lang.cs:121; LocalizedText.Empty out of range. */
    if (net_id > 0 && net_id < TR_NPC_NAME_COUNT)
        return k_npc_name_pos[net_id];
    if (net_id < 0 && -net_id - 1 < 65)
        return k_npc_name_neg[-net_id - 1];
    return "";
}

static const char *const k_suffocated[2] = {
    " couldn't breathe.",
    " was buried alive."
};

static const char *const k_licked[2] = {
    " was licked.",
    " got to 1st base with the Wall of Flesh!"
};

/* Main.json DeathText.Electrocuted_1-4 (775-778), Starved_1-3 (815-817). */
static const char *const k_electrocuted[4] = {
    " couldn't contain the watts.",
    " was turned into a battery.",
    "'s positive lifeforce became negative.",
    " became a lightning rod."
};

static const char *const k_starved[3] = {
    " starved to death.",
    " couldn't find food.",
    " forgot to eat."
};

static const char *const k_burned[4] = {
    " couldn't put the fire out.",
    " was reduced to charcoal.",
    " was burnt to a crisp.",
    " is a well-done steak."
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

static int expert_mode(const tr_tick_sim_t *sim)
{
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static const char *sim_str(const tr_tick_sim_t *sim, int32_t idx, int32_t *len)
{
    if (idx < 0 || idx >= sim->str_n) {
        if (len)
            *len = 0;
        return "";
    }
    if (len)
        *len = sim->str_len[idx];
    if (sim->str_len[idx] <= 0)
        return "";
    return sim->str_buf + sim->str_off[idx];
}

static int str_empty(const tr_tick_sim_t *sim, int32_t idx)
{
    int32_t len = 0;
    (void)sim_str(sim, idx, &len);
    return len <= 0;
}

static int str_eq_idx(const tr_tick_sim_t *sim, int32_t a, int32_t b)
{
    int32_t la = 0;
    int32_t lb = 0;
    const char *sa;
    const char *sb;

    if (a == b)
        return 1;
    sa = sim_str(sim, a, &la);
    sb = sim_str(sim, b, &lb);
    if (la != lb)
        return 0;
    if (la <= 0)
        return 1;
    return memcmp(sa, sb, (size_t)la) == 0;
}

static tr_ck_value_t *obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_value_t *player_inventory(tr_tick_sim_t *sim, int32_t slot)
{
    if (!sim->ck || !sim->ck->players.objects)
        return NULL;
    if (slot < 0 || slot >= sim->player_count)
        return NULL;
    return obj_field(&sim->ck->players.objects[slot], "inventory");
}

static int inv_set_stack(tr_ck_value_t *inv, int32_t i, int32_t stack)
{
    tr_ck_value_t *item;
    tr_ck_value_t *s;

    if (!inv || inv->kind != TR_CK_KIND_ARRAY)
        return -1;
    if (i < 0 || i >= inv->n)
        return -1;
    item = &inv->u.seq.items[i];
    s = obj_field(item, "stack");
    if (!s || s->kind != TR_CK_KIND_I32)
        return -1;
    s->u.i32 = stack;
    return 0;
}

static int intern_empty(tr_tick_sim_t *sim, int32_t *out)
{
    return tr_tick_sim_intern_empty(sim, out);
}

static void reset_floor_flags(tr_tick_player_t *p)
{
    /* Player.ResetFloorFlags Player.cs:19827. */
    p->slippy = 0;
    p->slippy2 = 0;
    p->sticky = 0;
    p->powerrun = 0;
    p->running_on_sand = 0;
}

static void reset_visible_accessories(tr_tick_player_t *p)
{
    /* Player.ResetVisibleAccessories Player.cs:25045. */
    p->handon = -1;
    p->handoff = -1;
    p->back = -1;
    p->front = -1;
    p->shoe = -1;
    p->waist = -1;
    p->shield = -1;
    p->neck = -1;
    p->face = -1;
    p->balloon = -1;
    p->backpack = -1;
    p->tail = -1;
    p->face_head = -1;
    p->face_flower = -1;
    p->balloon_front = -1;
    p->beard = -1;
}

static void update_social_shadow(tr_tick_player_t *p)
{
    /* Player.UpdateSocialShadow Player.cs:13842. */
    p->shadow_direction[2] = p->shadow_direction[1];
    p->shadow_direction[1] = p->shadow_direction[0];
    p->shadow_direction[0] = p->direction;
    p->shadow_count++;
    if (p->shadow_count == 1) {
        p->shadow_pos[2] = p->shadow_pos[1];
        p->shadow_rotation[2] = p->shadow_rotation[1];
        p->shadow_origin[2] = p->shadow_origin[1];
    } else if (p->shadow_count == 2) {
        p->shadow_pos[1] = p->shadow_pos[0];
        p->shadow_rotation[1] = p->shadow_rotation[0];
        p->shadow_origin[1] = p->shadow_origin[0];
    } else if (p->shadow_count >= 3) {
        p->shadow_count = 0;
        p->shadow_pos[0] = p->position;
        p->shadow_pos[0].y += p->gfx_off_y;
        p->shadow_rotation[0] = p->full_rotation;
        p->shadow_origin[0] = p->full_rotation_origin;
    }
}

static int rabbit_reset(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* RabbitOrderFrameHelper.Reset Player.cs:143. ChangeToAIState(0) then
     * Update AIState_Idle: Next(1,4) and Next(180,3600). Player.cs:124. */
    p->rabbit_order_frame.ai_state = 0;
    p->rabbit_order_frame.frame_counter = 0;
    (void)tr_rng_next_range(&sim->main_rand, 1, 4, 124u);
    (void)tr_rng_next_range(&sim->main_rand, 180, 3600, 124u);
    p->rabbit_order_frame.display_frame = clamp_i32(p->rabbit_order_frame.display_frame, 0, 0);
    p->rabbit_order_frame.frame_counter++;
    return TR_TICK_OK;
}

static int tile_in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    if (!sim || !sim->ck || !sim->ck->world_owned)
        return 0;
    w = &sim->ck->world;
    if (!w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    size_t id;
    uint32_t bits;
    if (!tile_in_world(sim, x, y))
        return 0;
    id = tr_tile_id(&sim->ck->world, x, y);
    bits = sim->ck->world.state[id].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    size_t id;
    if (!tile_in_world(sim, x, y))
        return 0;
    id = tr_tile_id(&sim->ck->world, x, y);
    return sim->ck->world.tile_type[id];
}

static uint8_t tile_liquid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    size_t id;
    if (!tile_in_world(sim, x, y))
        return 0;
    id = tr_tile_id(&sim->ck->world, x, y);
    return sim->ck->world.liquid[id].amount;
}

static int spawn_area_valid(const tr_tick_sim_t *sim, int32_t floor_x, int32_t floor_y)
{
    int32_t i;
    int32_t j;
    uint16_t t;

    /* Player.Spawn_IsAreaAValidWorldSpawn Player.cs:31272. */
    for (i = floor_x - 1; i < floor_x + 2; i++) {
        for (j = floor_y - 3; j < floor_y; j++) {
            if (!tile_in_world(sim, i, j))
                continue;
            if (tile_nactive(sim, i, j)) {
                t = tile_type(sim, i, j);
                if (tr_tile_sets_main_tile_solid(t) && !tr_tile_sets_main_tile_solid_top(t))
                    return 0;
            }
            if (tile_liquid(sim, i, j) > 0)
                return 0;
        }
    }
    return 1;
}

int tr_player_spawn_force_clear_area(tr_tick_sim_t *sim, int32_t floor_x, int32_t floor_y)
{
    /* Player.Spawn_ForceClearArea Player.cs:31261-31277: kill the solid
     * (not solid-top) active tiles and drain the liquid of the 3x3 above
     * the floor. Main.tile[i, j] is never null in the port. */
    int32_t i;
    int32_t j;

    for (i = floor_x - 1; i < floor_x + 2; i++) {
        for (j = floor_y - 3; j < floor_y; j++) {
            tr_world_t *w;
            size_t id;
            uint16_t t;
            int rc;

            if (!tile_in_world(sim, i, j))
                continue;
            if (tile_nactive(sim, i, j)) {
                t = tile_type(sim, i, j);
                if (tr_tile_sets_main_tile_solid(t) && !tr_tile_sets_main_tile_solid_top(t)) {
                    rc = tr_tick_kill_tile(sim, i, j);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            w = &sim->ck->world;
            id = tr_tile_id(w, i, j);
            if (w->liquid[id].amount > 0) {
                /* lava(false): clears the lava liquid type (flags type 1). */
                if ((w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == 1)
                    w->liquid[id].flags &= (uint8_t)~TR_LIQUID_TYPE_MASK;
                w->liquid[id].amount = 0;
                tr_tick_mark_tile_dirty(sim->ck, i, j);
                rc = tr_tick_square_tile_frame(sim, i, j);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

static int32_t spawn_descend(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t i;
    int32_t j;
    uint16_t t;
    int flag;

    /* Player.Spawn_DescendFromDefaultSpace Player.cs:31233. */
    for (i = 0; i < 50; i++) {
        flag = 0;
        for (j = -1; j <= 1; j++) {
            if (!tile_in_world(sim, x + j, y + i))
                continue;
            if (tile_nactive(sim, x + j, y + i)) {
                t = tile_type(sim, x + j, y + i);
                if (tr_tile_sets_main_tile_solid(t) || !tr_tile_sets_main_tile_solid_top(t)) {
                    flag = 1;
                    break;
                }
            }
        }
        if (flag) {
            y += i;
            break;
        }
    }
    return y;
}

static void spawn_set_position(tr_tick_player_t *p, int32_t floor_x, int32_t floor_y)
{
    /* Player.Spawn_SetPosition Player.cs:31289. */
    p->position.x = (float)(floor_x * 16 + 8 - p->width / 2);
    p->position.y = (float)(floor_y * 16 - p->height);
}

static int spawn_get_world(tr_tick_sim_t *sim, int32_t *floor_x, int32_t *floor_y)
{
    int32_t spawn_tile_x = sim->world.spawn_tile_x;
    int32_t num = sim->world.spawn_tile_y;
    int flag;
    int32_t i;

    /* Player.Spawn_GetPositionAtWorldSpawn Player.cs:31182. */
    if (!spawn_area_valid(sim, spawn_tile_x, num)) {
        flag = 0;
        for (i = 0; i < 30; i++) {
            if (spawn_area_valid(sim, spawn_tile_x, num - i)) {
                num -= i;
                flag = 1;
                break;
            }
        }
        if (!flag) {
            for (i = 0; i < 30; i++) {
                if (spawn_area_valid(sim, spawn_tile_x, num - i)) {
                    num -= i;
                    flag = 1;
                    break;
                }
            }
        }
        if (flag) {
            *floor_x = spawn_tile_x;
            *floor_y = num;
            return 1;
        }
        return 0;
    }
    num = spawn_descend(sim, spawn_tile_x, num);
    *floor_x = spawn_tile_x;
    *floor_y = num;
    return 0;
}

static int spawn_set_world(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t floor_x;
    int32_t floor_y;
    int searched;

    /* Player.Spawn_SetPositionAtWorldSpawn Player.cs:31223. */
    floor_x = sim->world.spawn_tile_x;
    floor_y = sim->world.spawn_tile_y;
    searched = spawn_get_world(sim, &floor_x, &floor_y);
    spawn_set_position(p, floor_x, floor_y);
    if (searched && !spawn_area_valid(sim, floor_x, floor_y))
        return tr_player_spawn_force_clear_area(sim, floor_x, floor_y); /* Player.cs:31230 */
    return TR_TICK_OK;
}

static void find_spawn(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;

    /* Player.FindSpawn Player.cs:45005. */
    for (i = 0; i < 200; i++) {
        if (str_empty(sim, p->sp_n[i])) {
            p->spawn_x = -1;
            p->spawn_y = -1;
            break;
        }
        if (str_eq_idx(sim, p->sp_n[i], sim->world.world_name)
            && p->sp_i[i] == sim->world.world_id) {
            p->spawn_x = p->sp_x[i];
            p->spawn_y = p->sp_y[i];
            break;
        }
    }
}

static int32_t get_respawn_time(tr_tick_sim_t *sim, const tr_tick_player_t *p, int pvp)
{
    int32_t num = 600;
    int flag = 0;
    int32_t i;
    int32_t n;

    /* Player.GetRespawnTime Player.cs:32219. */
    if (sim->world.net_mode != 0 && !pvp) {
        n = sim->npc_count;
        if (n > 200)
            n = 200;
        for (i = 0; i < n; i++) {
            const tr_tick_npc_t *npc = &sim->npcs[i];
            float dx;
            float dy;
            if (!npc->active)
                continue;
            if (!(npc->boss || npc->type == 13 || npc->type == 14 || npc->type == 15))
                continue;
            dx = (p->position.x + (float)(p->width / 2))
                - (npc->position.x + (float)(npc->width / 2));
            dy = (p->position.y + (float)(p->height / 2))
                - (npc->position.y + (float)(npc->height / 2));
            if (dx < 0.0f)
                dx = -dx;
            if (dy < 0.0f)
                dy = -dy;
            if (dx + dy < 4000.0f) {
                flag = 1;
                break;
            }
        }
    }
    if (flag)
        num += 600;
    if (expert_mode(sim))
        num = (int32_t)((double)num * 1.5);
    if (flag && sim->world.get_good_world && sim->world.net_mode != 0) {
        /* For each other active player Player.cs:32240-32246. */
        int flag2 = 0;
        int32_t j;
        for (j = 0; j < 255; j++) {
            if (j != p->who_am_i && sim->players[j].active) {
                flag2 = 1;
                break;
            }
        }
        if (flag2)
            num *= 2;
    }
    return num;
}

static int value_to_coins(tr_tick_sim_t *sim, int64_t value, int32_t *out)
{
    int64_t num = value;
    int64_t plat = 0;
    int64_t gold = 0;
    int64_t silver = 0;
    int64_t copper = 0;
    char buf[160];
    int n = 0;

    /* Main.ValueToCoins Main.cs:47968. English locale. */
    while (num >= 1000000) {
        num -= 1000000;
        plat++;
    }
    while (num >= 10000) {
        num -= 10000;
        gold++;
    }
    while (num >= 100) {
        num -= 100;
        silver++;
    }
    copper = num;
    buf[0] = 0;
    if (plat > 0)
        n += snprintf(buf + n, sizeof(buf) - (size_t)n, "%lld platinum ", (long long)plat);
    if (gold > 0)
        n += snprintf(buf + n, sizeof(buf) - (size_t)n, "%lld gold ", (long long)gold);
    if (silver > 0)
        n += snprintf(buf + n, sizeof(buf) - (size_t)n, "%lld silver ", (long long)silver);
    if (copper > 0)
        n += snprintf(buf + n, sizeof(buf) - (size_t)n, "%lld copper ", (long long)copper);
    if (n > 0)
        n -= 1;
    if (n < 0)
        n = 0;
    buf[n] = 0;
    if (tr_tick_sim_intern(sim, buf, n, out) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "lostCoinString intern Player.cs:44687");
    return TR_TICK_OK;
}

static int drop_coins(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot)
{
    tr_ck_value_t *inv;
    int32_t i;
    int64_t num = 0;
    int rc;

    /* Player.DropCoins Player.cs:44643. */
    /* The typed inventory is the live copy (the checkpoint objects are only
     * repacked for the state log); keep the checkpoint stack in step. */
    inv = player_inventory(sim, slot);
    for (i = 0; i < 59; i++) {
        int32_t type = p->inventory[i].type;
        int32_t stack = p->inventory[i].stack;
        int32_t num3;
        int32_t item_slot = -1;
        tr_tick_item_t *it;

        if (!(((uint32_t)type - 71u) <= 3u))
            continue;
        rc = tr_item_new_item(sim, (int32_t)p->position.x, (int32_t)p->position.y,
                              p->width, p->height, type, 1, 0, &item_slot);
        if (rc != TR_TICK_OK)
            return rc;
        num3 = stack / 2;
        if (expert_mode(sim))
            num3 = (int32_t)((double)stack * 0.25);
        if (sim->world.override_for_master_mode)
            num3 = 0;
        num3 = stack - num3;
        stack -= num3;
        if (inv)
            (void)inv_set_stack(inv, i, stack);
        p->inventory[i].stack = stack;
        if (type == 71)
            num += num3;
        if (type == 72)
            num += (int64_t)num3 * 100LL;
        if (type == 73)
            num += (int64_t)num3 * 10000LL;
        if (type == 74)
            num += (int64_t)num3 * 1000000LL;
        if (stack <= 0) {
            /* inventory[i] = new Item(). Player.cs 44671-44672. */
            tr_item_construct_new(&p->inventory[i]);
            if (inv && inv->kind == TR_CK_KIND_ARRAY && i < inv->n) {
                rc = tr_tick_sim_store_item(sim, &inv->u.seq.items[i], &p->inventory[i]);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (item_slot < 0 || item_slot >= TR_TICK_SIM_ITEM_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "DropCoins NewItem slot Player.cs:44648");
        it = &sim->items[item_slot];
        it->stack = num3;
        it->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -20, 1, 44675u) * 0.2f;
        it->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 44676u) * 0.2f;
        it->no_grab_delay = 100;
        if (i == 58) {
            /* Main.mouseItem = inventory[58].Clone() Player.cs:44682: the
             * clone is of the post-drop slot (an emptied Item when the
             * stack ran out). */
            sim->world.mouse_item = p->inventory[i];
        }
    }
    p->lost_coins = num;
    return value_to_coins(sim, num, &p->lost_coin_string);
}

static int drop_tombstone(tr_tick_sim_t *sim, tr_tick_player_t *p,
                          int64_t coins_owned, int hit_direction,
                          const char *death_line, int death_len)
{
    float num;
    int32_t num2;
    int32_t proj_slot = -1;
    int rc;
    float vx;
    float vy;
    char buf[256];
    int n;
    int32_t misc = -1;

    /* Player.DropTombstone Player.cs:32254. netMode != 1. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    num = (float)tr_rng_next_range(&sim->main_rand, -35, 36, 32258u) * 0.1f;
    while (num < 2.0f && num > -2.0f)
        num += (float)tr_rng_next_range(&sim->main_rand, -30, 31, 32258u) * 0.1f;
    num2 = tr_rng_next_max(&sim->main_rand, 6, 32261u);
    if (coins_owned <= 100000) {
        num2 = (num2 != 0) ? (200 + num2) : 43;
    } else {
        num2 = tr_rng_next_max(&sim->main_rand, 5, 32266u);
        num2 += 527;
    }
    {
        /* Main.getGoodWorld damage and knockback Player.cs:32273-32276. */
        int32_t damage = 0;
        float knock = 0.0f;
        if (sim->world.get_good_world) {
            damage = 70;
            knock = 10.0f;
        }
        /* The getGoodWorld branch scales both velocities by 1.5
         * Player.cs:32279-32281; the RNG draws are unchanged. */
        vx = (float)tr_rng_next_range(&sim->main_rand, 10, 30, 32279u) * 0.1f
            * (float)hit_direction + num;
        vy = (float)tr_rng_next_range(&sim->main_rand, -40, -20, 32279u) * 0.1f;
        if (sim->world.get_good_world) {
            vx *= 1.5f;
            vy *= 1.5f;
        }
        rc = tr_projectile_new(sim,
                               p->position.x + (float)(p->width / 2),
                               p->position.y + (float)(p->height / 2),
                               vx, vy, num2, damage, knock, sim->world.my_player,
                               (float)p->who_am_i, 0.0f, 0.0f, &proj_slot);
    }
    if (rc != TR_TICK_OK)
        return rc;
    n = snprintf(buf, sizeof(buf), "%.*s\nAugust 26, 2026", death_len, death_line);
    if (n < 0 || n >= (int)sizeof(buf))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "tombstone miscText Player.cs:32286");
    if (tr_tick_sim_intern(sim, buf, n, &misc) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "tombstone miscText intern Player.cs:32286");
    if (proj_slot < 0 || proj_slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "DropTombstone slot Player.cs:32279");
    sim->projectiles[proj_slot].misc_text = misc;
    return TR_TICK_OK;
}

static int64_t coins_count(tr_tick_sim_t *sim, int32_t slot)
{
    /* Utils.CoinsCount Utils.cs:585 over Player.inventory. The typed
     * inventory is the live copy; the checkpoint objects are only repacked
     * when the state log encodes them. */
    const tr_tick_player_t *p = &sim->players[slot];
    int32_t i;
    int64_t num = 0;

    for (i = 0; i < TR_PLAYER_INV; i++) {
        int32_t type = p->inventory[i].type;
        int32_t stack = p->inventory[i].stack;
        if (type == 71)
            num += stack;
        else if (type == 72)
            num += (int64_t)stack * 100LL;
        else if (type == 73)
            num += (int64_t)stack * 10000LL;
        else if (type == 74)
            num += (int64_t)stack * 1000000LL;
    }
    return num;
}


static void item_set_defaults_zero(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    /* Item.SetDefaults() on an existing Item (Item.cs 48324): ResetStats
     * keeps width and height; netMode 0 reserves for myPlayer. */
    int32_t keep_w = it->width;
    int32_t keep_h = it->height;
    (void)tr_item_set_defaults(sim,it, 0);
    it->width = keep_w;
    it->height = keep_h;
    it->player_index_the_item_is_reserved_for = sim->world.my_player;
}

static void item_turn_to_air_partial(tr_tick_item_t *it)
{
    /* Item.TurnToAir() Item.cs:50742-50752. */
    it->type = 0;
    it->stack = 0;
    it->prefix = 0;
    it->net_id = 0;
    it->dye = 0;
    it->shoot = 0;
    it->mount_type = -1;
    it->active = 0;
}

static int try_dropping_single_item(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                    tr_tick_item_t *it)
{
    /* Player.TryDroppingSingleItem Player.cs:44788-44810: Item.NewItem with the
     * item to clone (Item.TML.cs:234, NewItem_Inner Item.cs 50475), then
     * the drop velocity; theItem.TurnToAir(fullReset: true). */
    if (it->stack > 0) {
        int32_t num = -1;
        int rc;
        /* Item.NewItem(source, ..., theItem) Item.TML.cs:234: the clone
         * overload skips cachedItemSpawnsByType (Item.cs 50513) and
         * NewItem_Inner writes position, wet, velocity, active,
         * timeSinceItemSpawned and the reservation on the clone. */
        rc = tr_item_new_item_clone(sim, (int32_t)p->position.x,
                                    (int32_t)p->position.y, p->width, p->height,
                                    it, &num);
        if (rc != TR_TICK_OK)
            return rc;
        if (num < 0 || num >= TR_TICK_SIM_ITEM_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED DropItems NewItem slot %d Player.cs:44787",
                                    (int)num);
        /* Player.cs:44791-44797: the drop velocity, noGrabDelay 100,
         * newAndShiny = false; SendData(21) is a netMode-0 no-op. */
        sim->items[num].velocity.y =
            (float)tr_rng_next_range(&sim->main_rand, -20, 1, 44791u) * 0.2f;
        sim->items[num].velocity.x =
            (float)tr_rng_next_range(&sim->main_rand, -20, 21, 44792u) * 0.2f;
        sim->items[num].no_grab_delay = 100;
        sim->items[num].new_and_shiny = 0;
    }
    item_set_defaults_zero(sim, it);
    return TR_TICK_OK;
}

static int drop_ck_items(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_ck_value_t *arr,
                         int32_t i)
{
    /* TryDroppingSingleItem on an untyped Item[] slot of the checkpoint. */
    tr_tick_item_t it;
    int rc;
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || i >= arr->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "DropItems Item[] slot %d", (int)i);
    if (arr->u.seq.items[i].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "DropItems Item[%d] not an object",
                                (int)i);
    rc = tr_tick_sim_load_item_object(sim, &arr->u.seq.items[i], &it);
    if (rc == TR_TICK_OK)
        rc = try_dropping_single_item(sim, p, &it);
    if (rc == TR_TICK_OK)
        rc = tr_tick_sim_store_item_object(sim, &it, &arr->u.seq.items[i]);
    return rc;
}

static int drop_items(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot)
{
    /* Player.DropItems Player.cs:44698-44760 (mediumcore KillMe). No mods: the
     * starting items are DropItems_GetDefaults (Player.cs:44763-44779; copper shortsword, pickaxe,
     * axe, each Prefix(-1)); modded accessory slots are empty. */
    static const int32_t k_start[3] = { 3507, 3509, 3506 };
    tr_tick_item_t start[3];
    int32_t start_count[3];
    tr_ck_value_t *pl = &sim->ck->players.objects[slot];
    tr_ck_value_t *inv = player_inventory(sim, slot);
    tr_ck_value_t *dye = obj_field(pl, "dye");
    tr_ck_value_t *misc = obj_field(pl, "miscEquips");
    tr_ck_value_t *misc_dye = obj_field(pl, "miscDyes");
    tr_ck_value_t *loadouts = obj_field(pl, "Loadouts");
    int32_t i;
    int32_t k;
    int rc;

    for (k = 0; k < 3; k++) {
        tr_item_construct_new(&start[k]);
        rc = tr_item_set_defaults(sim,&start[k], k_start[k]);
        if (rc == TR_TICK_OK)
            rc = tr_item_prefix(sim, &start[k], -1);
        if (rc != TR_TICK_OK)
            return rc;
        start[k].player_index_the_item_is_reserved_for = sim->world.my_player;
        start_count[k] = start[k].stack;
    }
    for (i = 0; i < 59; i++) {
        tr_tick_item_t *it = &p->inventory[i];
        if (it->stack > 0) {
            for (k = 0; k < 3; k++) {
                if (it->type == start[k].type && start_count[k] > 0) {
                    int32_t n = it->stack < start_count[k] ? it->stack : start_count[k];
                    it->stack -= n;
                    start_count[k] -= n;
                    break;
                }
            }
            if (it->stack > 0) {
                rc = try_dropping_single_item(sim, p, it);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        item_turn_to_air_partial(it);
        if (i < 20) {
            tr_tick_item_t a;
            rc = tr_player_armor_load(sim, p, i, &a);
            if (rc == TR_TICK_OK)
                rc = try_dropping_single_item(sim, p, &a);
            if (rc == TR_TICK_OK)
                rc = tr_player_armor_store(sim, p, i, &a);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (i < 10) {
            rc = drop_ck_items(sim, p, dye, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (i < 5) {
            rc = drop_ck_items(sim, p, misc, i);
            if (rc == TR_TICK_OK)
                rc = drop_ck_items(sim, p, misc_dye, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* EquipmentLoadout.TryDroppingItems EquipmentLoadout.cs:79 for each
     * loadout: its stored Armor then Dye. */
    if (!loadouts || loadouts->kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Player.Loadouts missing");
    for (k = 0; k < loadouts->n; k++) {
        tr_ck_value_t *lo = &loadouts->u.seq.items[k];
        tr_ck_value_t *la = lo->kind == TR_CK_KIND_OBJECT ? obj_field(lo, "Armor") : NULL;
        tr_ck_value_t *ld = lo->kind == TR_CK_KIND_OBJECT ? obj_field(lo, "Dye") : NULL;
        if (!la || !ld || la->kind != TR_CK_KIND_ARRAY || ld->kind != TR_CK_KIND_ARRAY)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Loadouts[%d] Armor/Dye", (int)k);
        for (i = 0; i < la->n; i++) {
            rc = drop_ck_items(sim, p, la, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < ld->n; i++) {
            rc = drop_ck_items(sim, p, ld, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* DropItems_End: PlayerLoader.SetStartInventory PlayerLoader.cs:150
     * (three items: slots 0-2, then SetDefaults() on 3-49), and
     * Main.mouseItem.TurnToAir(). */
    for (k = 0; k < 50; k++) {
        if (k < 3)
            p->inventory[k] = start[k];
        else
            item_set_defaults_zero(sim, &p->inventory[k]);
    }
    item_turn_to_air_partial(&sim->world.mouse_item);
    if (inv && inv->kind == TR_CK_KIND_ARRAY) {
        for (i = 0; i < 59 && i < inv->n; i++) {
            rc = tr_tick_sim_store_item(sim, &inv->u.seq.items[i], &p->inventory[i]);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int kill_me(tr_tick_sim_t *sim, int32_t slot, int hit_direction)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int64_t coins_owned;
    int burned;
    int32_t name_len = 0;
    const char *name;
    char death_line[192];
    int death_n;
    int32_t generic_i;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.KillMe Player.cs:32033. */
    if (p->creative_god_mode || p->dead)
        return TR_TICK_OK;
    /* StopVanityActions Player.cs:32038. */
    tr_player_stop_vanity_actions(p);
    if (p->pvp_death)
        p->number_of_deaths_pvp++;
    else
        p->number_of_deaths_pve++;
    p->last_death_postion.x = p->position.x + (float)(p->width / 2);
    p->last_death_postion.y = p->position.y + (float)(p->height / 2);
    p->last_death_time.ticks = k_calendar_ticks;
    p->last_death_time.kind = TR_DATETIME_KIND_LOCAL;
    p->show_last_death = 1;
    coins_owned = coins_count(sim, slot);
    if (sim->world.my_player == p->who_am_i) {
        p->lost_coins = coins_owned;
        rc = value_to_coins(sim, coins_owned, &p->lost_coin_string);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* EndOngoingTorchGodEvent Player.cs:32073. */
    rc = tr_player_end_torch_god_event(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    sim->world.map_fullscreen = 0;
    if (p->who_am_i == sim->world.my_player
        && sim->ck && sim->ck->players.objects && slot >= 0 && slot < sim->ck->players.count) {
        tr_ck_value_t *trash;
        tr_tick_item_t cleared;

        /* trashItem.SetDefaults() Player.cs:32079. Nested Item is unbound. */
        trash = obj_field(&sim->ck->players.objects[slot], "trashItem");
        if (!trash || trash->kind != TR_CK_KIND_OBJECT)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED KillMe trashItem Player.cs:32079");
        rc = tr_item_set_defaults(sim,&cleared, 0);
        if (rc != TR_TICK_OK)
            return rc;
        /* Item.SetDefaults Item.cs:48332: netMode 0 uses Main.myPlayer. */
        cleared.player_index_the_item_is_reserved_for = sim->world.my_player;
        rc = tr_tick_sim_store_item(sim, trash, &cleared);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->who_am_i == sim->world.my_player) {
        if (p->difficulty == 1 || p->difficulty == 2) {
            /* Mediumcore and hardcore Player.cs:32097-32103. */
            rc = drop_items(sim, p, slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (p->difficulty == 2) {
                /* KillMeForGood Player.cs:32010: the player files are deleted
                 * (IO) and Main.ActivePlayerFileData = new PlayerFileData(),
                 * whose Name and _player are null. */
                tr_ck_field_t *f = NULL;
                tr_ck_value_t *v;
                int32_t k;
                for (k = 0; k < TR_TICK_BIN_SECTION_COUNT && !f; k++)
                    f = tr_ck_section_field_fast(&sim->ck->bin_section[k], "Main.ActivePlayerFileData");
                if (!f || f->value.kind != TR_CK_KIND_OBJECT)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.ActivePlayerFileData missing Player.cs:32029");
                v = obj_field(&f->value, "Name");
                if (v)
                    memset(v, 0, sizeof(*v));
                v = obj_field(&f->value, "_player");
                if (v)
                    memset(v, 0, sizeof(*v));
            }
        }
        /* The difficulty branches in C# sit inside the
         * Main.myPlayer == whoAmI block (Player.cs:32079), so other
         * players drop nothing regardless of difficulty. */
    }
    if (p->who_am_i == sim->world.my_player) {
        /* Softcore drops the large gems and Large Amber Player.cs:32081-32096. */
        tr_ck_value_t *inv = player_inventory(sim, slot);
        int32_t i;
        for (i = 0; i < 59; i++) {
            tr_tick_item_t *src = &p->inventory[i];
            int32_t item_slot = -1;
            if (src->stack <= 0
                || !((src->type >= 1522 && src->type <= 1527) || src->type == 3643))
                continue;
            rc = tr_item_new_item(sim, (int32_t)p->position.x, (int32_t)p->position.y,
                                  p->width, p->height, src->type, 1, 0, &item_slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (item_slot < 0 || item_slot >= TR_TICK_SIM_ITEM_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED KillMe large gem NewItem slot %d Player.cs:32084",
                                        (int)item_slot);
            {
                tr_tick_item_t *it = &sim->items[item_slot];
                /* netDefaults(netID) on the spawned item: SetDefaults in
                 * place (positive netIDs; large gems have no negative one). */
                if (src->net_id <= 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED KillMe large gem netID %d Player.cs:32085",
                                            (int)src->net_id);
                rc = tr_item_set_defaults_in_place(sim,it, (uint32_t)src->net_id);
                if (rc == TR_TICK_OK)
                    rc = tr_item_prefix(sim, it, src->prefix);
                if (rc != TR_TICK_OK)
                    return rc;
                it->stack = src->stack;
                it->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -20, 1, 32088u) * 0.2f;
                it->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 32089u) * 0.2f;
                it->no_grab_delay = 100;
                it->favorited = 0;
                it->new_and_shiny = 0;
            }
            {
                /* inventory[i].SetDefaults() Player.cs:32094: ResetStats keeps
                 * width and height; netMode 0 reserves for myPlayer. */
                int32_t keep_w = src->width;
                int32_t keep_h = src->height;
                rc = tr_item_set_defaults(sim,src, 0);
                if (rc != TR_TICK_OK)
                    return rc;
                src->width = keep_w;
                src->height = keep_h;
                src->player_index_the_item_is_reserved_for = sim->world.my_player;
            }
            if (inv && inv->kind == TR_CK_KIND_ARRAY && i < inv->n) {
                rc = tr_tick_sim_store_item(sim, &inv->u.seq.items[i], src);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    /* SoundEngine is a no-op on dedServ before RNG. SoundEngine.cs:87.
     * tenthAnniversaryWorld dust/gore skipped. Dust.NewDust is off-screen
     * (netMode 0, spawn far from default screen) so the 100-iteration
     * gore loop consumes no RNG. */
    if (sim->world.tenth_anniversary_world || sim->world.dont_starve_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED KillMe anniversary/dontStarve Player.cs:32111");
    }
    p->head_velocity.y = (float)tr_rng_next_range(&sim->main_rand, -40, -10, 32143u) * 0.1f;
    p->body_velocity.y = (float)tr_rng_next_range(&sim->main_rand, -40, -10, 32144u) * 0.1f;
    p->leg_velocity.y = (float)tr_rng_next_range(&sim->main_rand, -40, -10, 32145u) * 0.1f;
    p->head_velocity.x = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 32146u) * 0.1f
        + (float)(2 * hit_direction);
    p->body_velocity.x = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 32147u) * 0.1f
        + (float)(2 * hit_direction);
    p->leg_velocity.x = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 32148u) * 0.1f
        + (float)(2 * hit_direction);
    if (p->stoned) {
        p->head_position.x = 0.0f;
        p->head_position.y = 0.0f;
        p->body_position.x = 0.0f;
        p->body_position.y = 0.0f;
        p->leg_position.x = 0.0f;
        p->leg_position.y = 0.0f;
    }
    {
        /* Death dust, 100 Dust.NewDust. Player.cs 32159-32174; on screen
         * they draw Main.rand. Armor shaders are presentation. */
        int32_t l;
        int32_t dtype = p->stoned ? 1 : p->frost_armor ? 135 : p->bone_armor ? 26 : 5;
        for (l = 0; l < 100; l++) {
            int32_t dslot = 6000;
            int drc = tr_player_dust_new(sim, p->position, p->width, p->height, dtype,
                                         (float)(2 * hit_direction), -2.0f, 0, 1.0f, &dslot);
            if (drc != TR_TICK_OK)
                return drc;
        }
    }
    /* mount.Dismount(this) Player.cs:32176. */
    {
        int drc = tr_mount_dismount(sim, p);
        if (drc != TR_TICK_OK)
            return drc;
    }
    p->dead = 1;
    p->respawn_timer = get_respawn_time(sim, p, 0);
    if (p->respawn_timer < 0)
        return TR_TICK_ERR_UNIMPLEMENTED; /* message set in get_respawn_time */
    p->immune_alpha = 0;
    /* ChildSafety.Disabled defaults true. Player.cs:32183. */
    p->palladium_regen = 0;
    p->ice_barrier = 0;
    p->crystal_leaf = 0;
    /* Language.RandomFromCategory("DeathTextGeneric") Lang.cs:968 /
     * LanguageManager.cs:377. Consumed even for ByOther(8). Then
     * DeathText.Burned_(Next(4)+1) Lang.cs:1005. */
    generic_i = tr_rng_next_max(&sim->main_rand, TR_DEATH_GENERIC_N, 377u);
    name = sim_str(sim, p->name, &name_len);
    if (sim->death_proj_plus1 > 0) {
        /* ByProjectile: DeathSource.Player "{0} by {1}'s {2}." when the
         * player index is valid, else DeathSource.Projectile "{0} by {1}."
         * Lang.cs:968-976 (critters lane). */
        int32_t pt = sim->death_proj_plus1 - 1;
        int32_t pi = sim->death_proj_player_plus1 - 1;
        const char *pname = pt >= 0 && pt < TR_PROJ_NAME_COUNT ? k_proj_name[pt] : "";
        const char *g = k_generic[generic_i];
        const char *w1 = strstr(g, "{1}");
        int32_t wl = 0;
        const char *wname = sim_str(sim, sim->world.world_name, &wl);
        char tail[160];
        sim->death_proj_plus1 = 0;
        sim->death_proj_player_plus1 = 0;
        sim->death_npc_plus1 = 0;
        sim->death_other_reason_plus1 = 0;
        if (pi >= 0 && pi < 255) {
            int32_t ol = 0;
            const char *oname;
            if (pi >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "KillMe ByProjectile player");
            oname = sim_str(sim, sim->players[pi].name, &ol);
            snprintf(tail, sizeof(tail), " by %.*s's %s.", (int)ol, oname, pname);
        } else {
            snprintf(tail, sizeof(tail), " by %s.", pname);
        }
        if (w1)
            death_n = snprintf(death_line, sizeof(death_line), "%.*s%.*s%.*s%s%s",
                               (int)name_len, name, (int)(w1 - g), g, (int)wl, wname,
                               w1 + 3, tail);
        else
            death_n = snprintf(death_line, sizeof(death_line), "%.*s%s%s",
                               (int)name_len, name, g, tail);
    } else if (sim->death_npc_plus1 > 0) {
        /* DeathSource.NPC "{0} by {1}." Lang.cs:973. */
        int32_t ni = sim->death_npc_plus1 - 1;
        const char *npc_name;
        int32_t nnl;
        const char *g = k_generic[generic_i];
        const char *w1 = strstr(g, "{1}");
        int32_t wl = 0;
        const char *wname = sim_str(sim, sim->world.world_name, &wl);
        sim->death_npc_plus1 = 0;
        sim->death_other_reason_plus1 = 0;
        if (ni < 0 || ni >= sim->npc_count || ni >= TR_TICK_SIM_NPC_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "KillMe ByNPC slot");
        /* NPC.GetGivenOrTypeNetName NPC.cs:1605: the given name when
         * _givenName is non-empty, else the type name (Lang.cs:921). */
        npc_name = npc_type_name(sim->npcs[ni].net_id);
        nnl = (int32_t)strlen(npc_name);
        if (sim->npcs[ni].town_npc) {
            int32_t gl = 0;
            const char *gn = sim_str(sim, sim->npcs[ni].given_name, &gl);
            if (gl > 0) {
                /* The intern pool is not null-terminated; carry the length. */
                npc_name = gn;
                nnl = gl;
            }
        }
        if (w1)
            death_n = snprintf(death_line, sizeof(death_line), "%.*s%.*s%.*s%s by %.*s.",
                               (int)name_len, name, (int)(w1 - g), g, (int)wl, wname,
                               w1 + 3, (int)nnl, npc_name);
        else
            death_n = snprintf(death_line, sizeof(death_line), "%.*s%s by %.*s.",
                               (int)name_len, name, g, (int)nnl, npc_name);
    } else {
        /* Lang.CreateDeathMessage Lang.cs:979 by ByOther index. */
        int32_t other = sim->death_other_reason_plus1 - 1;
        const char *suffix;
        sim->death_other_reason_plus1 = 0;
        if (other == 0) {
            suffix = k_fell[tr_rng_next_max(&sim->main_rand, 9, 981u)];
        } else if (other == 2) {
            suffix = k_lava[tr_rng_next_max(&sim->main_rand, 5, 987u)];
        } else if (other == 7) {
            /* DeathText.Suffocated_ Lang.cs:1002 (ByOther 7), Main.json 768-769. */
            suffix = k_suffocated[tr_rng_next_max(&sim->main_rand, 2, 1002u)];
        } else if (other == 12) {
            /* DeathText.WasLicked_ Lang.cs:1017 (ByOther 12), Main.json 780-781. */
            suffix = k_licked[tr_rng_next_max(&sim->main_rand, 2, 1017u)];
        } else if (other == 9) {
            /* DeathText.Poisoned Lang.cs 1006, Main.json 770. */
            suffix = " couldn't find the antidote.";
        } else if (other == 10) {
            /* DeathText.Electrocuted_ Lang.cs 1009. */
            suffix = k_electrocuted[tr_rng_next_max(&sim->main_rand, 4, 1009u)];
        } else if (other == 18) {
            /* DeathText.Starved_ Lang.cs 1035. */
            suffix = k_starved[tr_rng_next_max(&sim->main_rand, 3, 1035u)];
        } else if (other == 1) {
            /* DeathText.Drowned_ Lang.cs 984. */
            static const char *const k_drowned[7] = {
                " forgot to breathe.", " is sleeping with the fish.", " drowned.",
                " is shark food.", " tried to drink a lake.", " discovered Atlantis.",
                " forgot to bring a towel."
            };
            suffix = k_drowned[tr_rng_next_max(&sim->main_rand, 7, 984u)];
        } else if (other == 5) {
            /* DeathText.Petrified_ Lang.cs 996. */
            static const char *const k_petrified[4] = {
                " shattered into pieces.", " can't be put back together again.",
                " needs to be swept up.", " just became another dirt pile."
            };
            suffix = k_petrified[tr_rng_next_max(&sim->main_rand, 4, 996u)];
        } else if (other == 13) {
            suffix = " didn't materialize"; /* DeathText.Teleport_1 Lang.cs 1020 */
        } else if (other == 14 || other == 15) {
            /* DeathText.Teleport_2_Male / _Female Lang.cs 1023-1026. */
            suffix = "'s legs appeared where their head should be.";
        } else if (other != -1 && other != 8) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED KillMe death text ByOther(%d) Lang.cs:945",
                                    (int)other);
        } else {
            burned = tr_rng_next_max(&sim->main_rand, 4, 1005u);
            suffix = k_burned[burned];
        }
        death_n = snprintf(death_line, sizeof(death_line), "%.*s%s",
                           (int)name_len, name, suffix);
    }
    if (death_n < 0 || death_n >= (int)sizeof(death_line))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GetDeathText Burned Player.cs:32189");
    if (sim->world.net_mode != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED KillMe netMode Player.cs:32190");
    }
    /* Main.NewText is chat/sound; dedServ PlaySound is a no-op. */
    if (p->who_am_i == sim->world.my_player && (p->difficulty == 0 || p->difficulty == 3)) {
        rc = drop_coins(sim, p, slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = drop_tombstone(sim, p, coins_owned, hit_direction, death_line, death_n);
    if (rc != TR_TICK_OK)
        return rc;
    /* WorldGen.saveToonWhilePlaying is IO; the harness no-ops it. */
    return TR_TICK_OK;
}

static int spawn_revive(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int32_t i;
    tr_tick_vec2_t value;
    float dist;
    float reach;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.Spawn(ReviveFromDeath) Player.cs:31022. */
    p->creative_interface = 0;
    p->funkytown_achievement_check_cooldown = 100;
    /* StopVanityActions Player.cs:31041 / 27071: StopPettingAnimal, then
     * sitting.SitUp and sleeping.StopSleeping (NetMessage is a netMode 0
     * no-op; helpers in sitting.c / sleeping arms). */
    p->is_petting_animal = 0;
    p->is_the_animal_being_pet_small = 0;
    tr_player_sit_up(p);
    tr_player_stop_sleeping(p);
    if (p->who_am_i == sim->world.my_player) {
        if (sim->world.map_time < 5)
            sim->world.map_time = 5;
        /* Player.cs:31053. */
        sim->client.instant_bg_counter = 10;
        find_spawn(sim, p);
        if (p->spawn_x >= 0 && p->spawn_y >= 0) {
            rc = tr_player_check_spawn(sim, p->spawn_x, p->spawn_y);
            if (rc != 0)
                return rc;
            p->spawn_x = -1;
            p->spawn_y = -1;
        }
        sim->world.max_q = 1;
        sim->world.npc_off_set_delay_time = 180;
        for (i = 0; i < sim->npc_count && i < 200; i++) {
            sim->npcs[i].net_offset.x = 0.0f;
            sim->npcs[i].net_offset.y = 0.0f;
        }
    }
    p->head_position.x = 0.0f;
    p->head_position.y = 0.0f;
    p->body_position.x = 0.0f;
    p->body_position.y = 0.0f;
    p->leg_position.x = 0.0f;
    p->leg_position.y = 0.0f;
    p->head_rotation = 0.0f;
    p->body_rotation = 0.0f;
    p->leg_rotation = 0.0f;
    rc = rabbit_reset(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    p->lava_time = p->lava_max;
    if (p->stat_life <= 0) {
        int32_t num = p->stat_life_max2 / 2;
        p->stat_life = 100;
        if (num > p->stat_life)
            p->stat_life = num;
        p->breath = p->breath_max;
        if (p->spawn_max) {
            p->stat_life = p->stat_life_max2;
            p->stat_mana = p->stat_mana_max2;
        }
    }
    p->immune = 1;
    p->dead = 0;
    p->immune_time = 0;
    p->active = 1;
    value = p->position;
    if (p->spawn_x >= 0 && p->spawn_y >= 0)
        spawn_set_position(p, p->spawn_x, p->spawn_y);
    else {
        rc = spawn_set_world(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->wet = 0;
    p->wet_count = 0;
    p->lava_wet = 0;
    p->fall_start = (int32_t)(p->position.y / 16.0f);
    p->fall_start2 = p->fall_start;
    p->velocity.x = 0.0f;
    p->velocity.y = 0.0f;
    p->available_advanced_shadows_count = 0;
    for (i = 0; i < 3; i++)
        update_social_shadow(p);
    p->old_position.x = p->position.x;
    p->old_position.y = p->position.y - 1.0f;
    sim->player_talk_npc[slot] = -1;
    if (p->who_am_i == sim->world.my_player)
        sim->world.npc_chat_corner_item = 0;
    if (p->pvp_death) {
        /* Player.cs:31123: pvpDeath wins over the ReviveFromDeath 180. */
        p->pvp_death = 0;
        p->immune_time = 300;
        p->stat_life = p->stat_life_max;
    } else {
        /* context == ReviveFromDeath Player.cs:31127. */
        p->immune_time = 180;
    }
    if (p->immune_time > 0 && !p->hostile)
        p->immune_no_blink = 1;
    if (p->who_am_i == sim->world.my_player) {
        float dx = value.x - p->position.x;
        float dy = value.y - p->position.y;
        dist = dx * dx + dy * dy;
        reach = (float)sim->world.screen_width * (float)sim->world.screen_width
            + (float)sim->world.screen_height * (float)sim->world.screen_height;
        /* Vector2.Distance < Length/2 + 100. Compare squared against
         * (sqrt(sw^2+sh^2)/2 + 100)^2 after the oracle path. Nearby
         * respawn at the same spawn tile takes the camera-lerp arm. */
        {
            float lim = sqrtf(reach) * 0.5f + 100.0f;
            if (dist < lim * lim) {
                /* Main.SetCameraLerp(0.1f, 0) Main.cs:2886. */
                sim->world.camera_lerp = 0.1f;
                sim->world.camera_lerp_timer = 0;
                sim->world.camera_lerp_time_toggle = 0;
                sim->world.camera_game_pad_lerp = 0;
            } else {
                /* Player.cs:31131-31147. */
                sim->world.black_fade_in = 255;
                tr_light_clear(sim);
                sim->client.instant_bg_counter = 10;
                sim->world.screen_last_position = sim->world.screen_position;
                sim->world.render_now = 1;
                sim->world.screen_position.x = p->position.x + (float)(p->width / 2)
                    - (float)(sim->world.screen_width / 2);
                sim->world.screen_position.y = p->position.y + (float)(p->height / 2)
                    - (float)(sim->world.screen_height / 2);
                /* ForceUpdateBiomes Player.cs:13939: scan, then UpdateBiomes. */
                rc = tr_player_update_biomes_ex(sim, p, 2);
                if (rc != TR_TICK_OK)
                    return rc;
                tr_player_update_biomes_tail(p);
            }
        }
    }
    /* UpdateGraveyard(now: true) Player.cs:31168 / 13917, with the last
     * exported SceneMetrics.GraveyardTileCount (src/player/biomes.c). */
    tr_player_update_graveyard_now(sim, p);
    if (p->who_am_i == sim->world.my_player && p->difficulty == 3) {
        /* AutoFinchStaff Player.cs:31020-31026: FindItem(4281) scans
         * inventory[0..57] on netID (Player.cs:46276-46284), then
         * AddBuff(item.buffType, 3600, quiet: false). */
        int32_t fi;
        int rc2 = TR_TICK_OK;
        for (fi = 0; fi < 58; fi++) {
            if (p->inventory[fi].stack > 0 && p->inventory[fi].net_id == 4281)
                break;
        }
        if (fi < 58)
            rc2 = tr_player_add_buff(sim, p, p->inventory[fi].buff_type, 3600, 0);
        if (rc2 != TR_TICK_OK)
            return rc2;
    }
    return TR_TICK_OK;
}

static int try_opening_ingame_options(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.TryOpeningInGameOptionsBasedOnInput Player.cs:14682-14694. */
    int rc;
    if (p->control_inv) {
        if (!p->release_inventory)
            return TR_TICK_OK;
        p->release_inventory = 0;
        if (sim->world.ingame_options_window) {
            /* IngameOptions.Close IngameOptions.cs:103-112; Main.setKey is
             * only set by the options key-rebind prompt, unreachable in
             * tapes. SoundEngine.PlaySound(11) is a no-op on dedServ. */
            if (sim->world.set_key == -1) {
                sim->world.ingame_options_window = 0;
                rc = tr_tick_player_find_recipes(sim, sim->world.my_player);
                if (rc != TR_TICK_OK)
                    return rc;
                sim->world.player_inventory = 1;
                /* Main.SaveSettings() is IO, not simulated. */
            }
        } else {
            /* IngameOptions.Open IngameOptions.cs:75-101: ClosePlayerChat
             * (Main.cs:15650-15656; PlayerInput.WritingText is input
             * plumbing not in the tape schema), then the statics. The
             * category/scale/hover statics are UI draw state. */
            sim->world.drawing_player_chat = 0;
            p->release_hook = 0;
            p->release_throw = 0;
            rc = intern_empty(sim, &sim->world.chat_text);
            if (rc != TR_TICK_OK)
                return rc;
            sim->world.player_inventory = 0;
            sim->world.edit_chest = 0;
            rc = intern_empty(sim, &sim->world.npc_chat_text);
            if (rc != TR_TICK_OK)
                return rc;
            sim->world.ingame_options_window = 1;
        }
    } else {
        p->release_inventory = 1;
    }
    return TR_TICK_OK;
}

static int update_dead(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int32_t i;
    int32_t n;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.UpdateDead Player.cs:14551. */
    p->shimmer_unstuck_helper.indefinite_protection_active = 0;
    p->shimmer_unstuck_helper.time_left_unstuck = 0;
    p->time_shimmering = 0;
    p->forced_gravity = 0;
    p->portal_physics_time = 0;
    p->mount_fishron_special_counter = 0.0f;
    p->gem = -1;
    p->owned_large_gems.value = 0;
    p->brain_of_confusion_dodge_animation_counter = 0;
    reset_floor_flags(p);
    p->wings = 0;
    p->wings_logic = 0;
    p->select_item_on_next_use = 0;
    reset_visible_accessories(p);
    p->poisoned = 0;
    p->venom = 0;
    p->on_fire = 0;
    p->dripping = 0;
    p->dripping_slime = 0;
    p->dripping_sparkle_slime = 0;
    p->hungry = 0;
    p->hearty_meal = 0;
    p->starving = 0;
    p->burned = 0;
    p->suffocating = 0;
    p->on_fire2 = 0;
    p->on_fire3 = 0;
    p->on_frost_burn = 0;
    p->on_frost_burn2 = 0;
    p->shimmering = 0;
    p->blind = 0;
    p->blackout = 0;
    p->love_struck = 0;
    p->dryad_ward = 0;
    p->stinky = 0;
    p->resist_cold = 0;
    p->electrified = 0;
    p->moon_leech = 0;
    p->headcovered = 0;
    p->vortex_debuff = 0;
    p->wind_pushed = 0;
    sim->player_equipped_wings[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = 0; /* equippedWings Player.cs:14564 */
    tr_player_set_item_ref(sim, p, "equippedWings", NULL);
    p->set_forbidden = 0;
    p->set_monk_t3 = 0;
    p->set_huntress_t3 = 0;
    p->set_apprentice_t3 = 0;
    p->set_squire_t3 = 0;
    p->set_forbidden_cooldown_locked = 0;
    p->set_solar = 0;
    p->set_vortex = 0;
    p->set_nebula = 0;
    p->set_stardust = 0;
    p->nebula_level_damage = 0;
    p->nebula_level_life = 0;
    p->nebula_level_mana = 0;
    p->trap_debuff_source = 0;
    p->yoraiz0r_eye = 0;
    p->yoraiz0r_darkness = 0;
    p->has_floating_tube = 0;
    p->has_unicorn_horn = 0;
    p->has_angel_halo = 0;
    p->has_rainbow_cursor = 0;
    p->leinfors_hair = 0;
    p->override_fishing_bobber = -1;
    p->grav_dir = 1.0f;
    n = TR_PLAYER_MAX_BUFFS;
    if (n > (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0])))
        n = (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0]));
    for (i = 0; i < n; i++) {
        int persist = 0;
        if (p->buff_type[i] > 0) {
            int32_t t = p->buff_type[i];
            if (t >= 0 && t < 355)
                persist = sim->world.persistent_buff[t] ? 1 : 0;
        }
        if (p->buff_type[i] <= 0 || !persist) {
            p->buff_time[i] = 0;
            p->buff_type[i] = 0;
        }
    }
    if (p->who_am_i == sim->world.my_player) {
        rc = intern_empty(sim, &sim->world.npc_chat_text);
        if (rc != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "npcChatText intern Player.cs:14623");
        sim->world.edit_sign = 0;
        sim->world.npc_chat_corner_item = 0;
    }
    p->num_minions = 0;
    p->grappling[0] = -1;
    p->grappling[1] = -1;
    p->grappling[2] = -1;
    p->sign = -1;
    sim->player_talk_npc[slot] = -1;
    p->stat_life = 0;
    p->channel = 0;
    p->potion_delay = 0;
    p->chest = -1;
    p->tile_entity_anchor.interact_entity_id = -1;
    p->tile_entity_anchor.x = -1;
    p->tile_entity_anchor.y = -1;
    p->change_item = -1;
    p->item_animation = 0;
    p->immune_alpha += 2;
    if (p->immune_alpha > 255)
        p->immune_alpha = 255;
    p->head_position.x += p->head_velocity.x;
    p->head_position.y += p->head_velocity.y;
    p->body_position.x += p->body_velocity.x;
    p->body_position.y += p->body_velocity.y;
    p->leg_position.x += p->leg_velocity.x;
    p->leg_position.y += p->leg_velocity.y;
    p->head_rotation += p->head_velocity.x * 0.1f;
    p->body_rotation += p->body_velocity.x * 0.1f;
    p->leg_rotation += p->leg_velocity.x * 0.1f;
    p->head_velocity.y += 0.1f;
    p->body_velocity.y += 0.1f;
    p->leg_velocity.y += 0.1f;
    p->head_velocity.x *= 0.99f;
    p->body_velocity.x *= 0.99f;
    p->leg_velocity.x *= 0.99f;
    for (i = 0; i < TR_NPC_TYPES; i++)
        p->npc_type_no_aggro[i] = 0;
    if (p->difficulty == 2) {
        /* Hardcore Player.cs:14661-14666: the dead player turns into a
         * ghost once the timer runs out. */
        if (p->respawn_timer > 0)
            p->respawn_timer = clamp_i32(p->respawn_timer - 1, 0, 3600);
        else if (p->who_am_i == sim->world.my_player || sim->world.net_mode == 2)
            p->ghost = 1;
    } else {
        p->respawn_timer = clamp_i32(p->respawn_timer - 1, 0, 3600);
    }
    if (p->difficulty != 2 && p->respawn_timer <= 0 && sim->world.my_player == p->who_am_i) {
        /* Player.cs:14670: a held mouse item opens the inventory. */
        if (sim->world.mouse_item.type > 0)
            sim->world.player_inventory = 1;
        rc = spawn_revive(sim, slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->who_am_i == sim->world.my_player && !sim->world.drawing_player_chat
        && !sim->world.edit_sign && !sim->world.edit_chest && !sim->world.block_input) {
        /* PlayerInput.Triggers.Current.CopyInto. The tape sets
         * Triggers.MouseLeft = MouseLeft || Use (LuminiteTickTape.cs 581),
         * which ApplyAction also put in controlUseItem: held, it leaves
         * controlUseItem true; up, Main.blockMouse = false (TriggersSet.cs
         * 619-625, critters lane). TryOpeningInGameOptionsBasedOnInput: */
        if (!p->control_use_item)
            sim->world.block_mouse = 0;
        rc = try_opening_ingame_options(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_player_ghost(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.Ghost Player.cs:4764 (hardcore ghost). */
    const float num = 7.0f;
    const float num2 = 0.2f;
    const float off = 35.0f * 16.0f; /* Lighting.OffScreenTiles (Lighting.cs:37
                                      * in the Color branch of the Mode setter,
                                      * which client startup runs: Lighting.cs
                                      * 84, Main.cs 3936). */

    p->immune = 0;
    p->immune_alpha = 0;
    if (sim->world.has_focus && p->who_am_i == sim->world.my_player) {
        /* The controls are cleared, then PlayerInput.Triggers.Current.CopyInto
         * puts the tape's input back (the tape drives the triggers), as in
         * UpdateDead. TryOpeningInGameOptionsBasedOnInput as there. */
        if (sim->world.drawing_player_chat || sim->world.edit_sign || sim->world.edit_chest
            || sim->world.block_input) {
            p->control_up = 0;
            p->control_left = 0;
            p->control_down = 0;
            p->control_right = 0;
            p->control_jump = 0;
        } else {
            if (!p->control_use_item)
                sim->world.block_mouse = 0;
            {
                int grc = try_opening_ingame_options(sim, p);
                if (grc != TR_TICK_OK)
                    return grc;
            }
        }
    }
    if (p->control_up || p->control_jump) {
        if (p->velocity.y > 0.0f)
            p->velocity.y *= 0.9f;
        p->velocity.y -= num2;
        if (p->velocity.y < 0.0f - num)
            p->velocity.y = 0.0f - num;
    } else if (p->control_down) {
        if (p->velocity.y < 0.0f)
            p->velocity.y *= 0.9f;
        p->velocity.y += num2;
        if (p->velocity.y > num)
            p->velocity.y = num;
    } else if ((double)p->velocity.y < -0.1 || (double)p->velocity.y > 0.1) {
        p->velocity.y *= 0.9f;
    } else {
        p->velocity.y = 0.0f;
    }
    if (p->control_left && !p->control_right) {
        if (p->velocity.x > 0.0f)
            p->velocity.x *= 0.9f;
        p->velocity.x -= num2;
        if (p->velocity.x < 0.0f - num)
            p->velocity.x = 0.0f - num;
    } else if (p->control_right && !p->control_left) {
        if (p->velocity.x < 0.0f)
            p->velocity.x *= 0.9f;
        p->velocity.x += num2;
        if (p->velocity.x > num)
            p->velocity.x = num;
    } else if (p->velocity.x < 0.0f - num2 || p->velocity.x > num2) {
        p->velocity.x *= 0.9f;
    } else {
        p->velocity.x = 0.0f;
    }
    p->position.x += p->velocity.x;
    p->position.y += p->velocity.y;
    p->ghost_frame_counter++;
    if (p->velocity.x < 0.0f)
        p->direction = -1;
    else if (p->velocity.x > 0.0f)
        p->direction = 1;
    if (p->ghost_frame_counter >= 8) {
        p->ghost_frame_counter = 0;
        p->ghost_frame++;
        if (p->ghost_frame >= 4)
            p->ghost_frame = 0;
    }
    /* World-edge clamps Player.cs:4845-4864. */
    if (p->position.x < sim->world.left_world + off + 16.0f) {
        p->position.x = sim->world.left_world + off + 16.0f;
        p->velocity.x = 0.0f;
    }
    if (p->position.x + (float)p->width
        > sim->world.right_world - off - 32.0f) {
        p->position.x = sim->world.right_world - off - 32.0f - (float)p->width;
        p->velocity.x = 0.0f;
    }
    if (p->position.y < sim->world.top_world + off + 16.0f) {
        p->position.y = sim->world.top_world + off + 16.0f;
        if ((double)p->velocity.y < -0.1)
            p->velocity.y = -0.1f;
    }
    if (p->position.y
        > sim->world.bottom_world - off - 32.0f - (float)p->height) {
        p->position.y = sim->world.bottom_world - off - 32.0f - (float)p->height;
        p->velocity.y = 0.0f;
    }
    return TR_TICK_OK;
}

int tr_tick_player_update_dead(tr_tick_sim_t *sim, int32_t slot)
{
    return update_dead(sim, slot);
}

int tr_player_kill_me(tr_tick_sim_t *sim, int32_t slot, int hit_direction)
{
    return kill_me(sim, slot, hit_direction);
}

int tr_tick_player_kill_me(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_kill_me(sim, slot, 1);
}
