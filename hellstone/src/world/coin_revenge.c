/* NPC.RevengeManager (GameContent/CoinLossRevengeSystem.cs): coin-loss
 * revenge markers. An enemy that picked up coins (extraValue) and despawns
 * leaves a marker; a player who comes near it again respawns the enemy with
 * its coins.
 *
 * The markers live in the checkpoint's NPC.RevengeManager._markers list
 * (List<RevengeMarker>, object layout of 13 fields), edited in place so the
 * state log sees the same list. RevengeMarker._uniqueIDCounter is a static
 * the schema skips; a tape's oracle process starts it at 0, so the port
 * keeps it per sim from 0 at load. Map icons, DisplayCaching text and
 * NetMessage are not simulation.
 */

#include "terraria/item/item.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world/coin_revenge.h"

#include <math.h>
#include <string.h>

enum {
    RV_FIELDS = 13,
    RV_CAP = 512,
    RV_POOL = 59,
    /* Field order of the RevengeMarker object layout (alphabetical). */
    F_ATTEMPTED = 0,
    F_BASE_VALUE = 1,
    F_COINS = 2,
    F_EXPIRATION = 3,
    F_FORCE_EXPIRE = 4,
    F_HITBOX = 5,
    F_LOCATION = 6,
    F_AI_STYLE = 7,
    F_HP_PERCENT = 8,
    F_NET_ID = 9,
    F_TYPE = 10,
    F_STATUE = 11,
    F_UNIQUE_ID = 12
};

static const char *const k_rv_names[RV_FIELDS] = {
    "_attemptedRespawn", "_baseValue", "_coinsValue", "_expirationTime",
    "_forceExpire", "_hitbox", "_location", "_npcAIStyleAgainstDiscouragement",
    "_npcHPPercent", "_npcNetID", "_npcTypeAgainstDiscouragement",
    "_spawnedFromStatue", "_uniqueID",
};
static const uint8_t k_rv_kinds[RV_FIELDS] = {
    TR_CK_KIND_BOOL, TR_CK_KIND_F32, TR_CK_KIND_I32, TR_CK_KIND_I32,
    TR_CK_KIND_BOOL, TR_CK_KIND_RECT, TR_CK_KIND_VEC2, TR_CK_KIND_I32,
    TR_CK_KIND_F32, TR_CK_KIND_I32, TR_CK_KIND_I32, TR_CK_KIND_BOOL,
    TR_CK_KIND_I32,
};
static const char k_rv_wire[] = "Terraria.GameContent.CoinLossRevengeSystem+RevengeMarker";

typedef struct {
    tr_ck_value_t items[RV_CAP];
    tr_ck_value_t fields[RV_CAP][RV_FIELDS];
    int32_t unique_counter;
} rv_pool_t;

/* Links without npc/ or item/ (world unit tests) take these; the tick
 * binaries have the strong copies. */
__attribute__((weak)) int32_t tr_npc_invasion_group(int32_t type)
{
    (void)type;
    return 0;
}

__attribute__((weak)) int tr_npc_money_ping(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                            float px, float py)
{
    (void)npc; (void)px; (void)py;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented moneyPing without item_update.c NPC.cs:73515");
}

__attribute__((weak)) int tr_npc_set_defaults_keep_place(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                                         int32_t type)
{
    (void)npc; (void)type;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented SetDefaults without npc/ CoinLossRevengeSystem.cs:142");
}

static rv_pool_t *rv_pool(tr_tick_sim_t *sim)
{
    rv_pool_t *p = (rv_pool_t *)sim->pool_ptr[RV_POOL];
    if (!p)
        p = (rv_pool_t *)tr_tick_sim_pool(sim, RV_POOL, sizeof(rv_pool_t));
    return p;
}

void tr_world_revenge_sim_reset(tr_tick_sim_t *sim)
{
    rv_pool_t *p = sim ? (rv_pool_t *)sim->pool_ptr[RV_POOL] : NULL;
    if (p)
        p->unique_counter = 0;
}

/* NPC.RevengeManager's _gameTime and _markers in world_globals. */
static int rv_manager(tr_tick_sim_t *sim, tr_ck_value_t **game_time, tr_ck_value_t **markers)
{
    tr_ck_section_t *sec;
    int32_t fi, gi;

    *game_time = NULL;
    *markers = NULL;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "RevengeManager: no checkpoint");
    sec = &sim->ck->bin_section[0];
    for (fi = 0; fi < sec->field_count; fi++) {
        tr_ck_value_t *obj;
        if (!sec->fields[fi].name || strcmp(sec->fields[fi].name, "NPC.RevengeManager") != 0)
            continue;
        obj = &sec->fields[fi].value;
        if (obj->kind != TR_CK_KIND_OBJECT)
            break;
        for (gi = 0; gi < obj->n; gi++) {
            const char *nm = obj->u.object.names[gi];
            if (!nm)
                continue;
            if (strcmp(nm, "_gameTime") == 0 && obj->u.object.fields[gi].kind == TR_CK_KIND_I32)
                *game_time = &obj->u.object.fields[gi];
            else if (strcmp(nm, "_markers") == 0
                     && obj->u.object.fields[gi].kind == TR_CK_KIND_LIST)
                *markers = &obj->u.object.fields[gi];
        }
        break;
    }
    if (!*game_time || !*markers)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "NPC.RevengeManager _gameTime/_markers missing CoinLossRevengeSystem.cs:240");
    return TR_TICK_OK;
}

/* Move the checkpoint list onto the pool so markers can be added. */
static int rv_take(tr_tick_sim_t *sim, rv_pool_t *p, tr_ck_value_t *list)
{
    int32_t i, k;

    if (list->u.seq.items == p->items)
        return TR_TICK_OK;
    if (list->n < 0 || list->n > RV_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED %d revenge markers CoinLossRevengeSystem.cs:240",
                                (int)list->n);
    for (i = 0; i < list->n; i++) {
        const tr_ck_value_t *src = &list->u.seq.items[i];
        if (src->kind != TR_CK_KIND_OBJECT || src->n != RV_FIELDS)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "RevengeMarker %d kind %d n %d",
                                    (int)i, (int)src->kind, (int)src->n);
        for (k = 0; k < RV_FIELDS; k++) {
            if (!src->u.object.names[k] || strcmp(src->u.object.names[k], k_rv_names[k]) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "RevengeMarker field %d '%s'",
                                        (int)k, src->u.object.names[k] ? src->u.object.names[k] : "");
            p->fields[i][k] = src->u.object.fields[k];
        }
        p->items[i] = *src;
        p->items[i].u.object.names = (const char **)k_rv_names;
        p->items[i].u.object.fields = p->fields[i];
    }
    list->u.seq.items = p->items;
    return TR_TICK_OK;
}

static tr_ck_value_t *rv_f(tr_ck_value_t *list, int32_t i, int k)
{
    return &list->u.seq.items[i].u.object.fields[k];
}

static int rv_rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah, int32_t bx,
                              int32_t by, int32_t bw, int32_t bh)
{
    /* Rectangle.Intersects (FNA). */
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

/* Utils.CenteredRectangle Utils.cs 559. */
static void rv_centered(float cx, float cy, float w, float h, int32_t out[4])
{
    out[0] = (int32_t)(cx - w / 2.0f);
    out[1] = (int32_t)(cy - h / 2.0f);
    out[2] = (int32_t)w;
    out[3] = (int32_t)h;
}

/* RevengeMarker.CalculateExpirationTime CoinLossRevengeSystem.cs 128-134,
 * with Utils.GetLerpValue (unclamped) and MathHelper.Lerp in float. The
 * gold arm reuses the silver/gold lerp, as the C# does. */
static int32_t rv_expiration(int32_t game_time, int32_t coin)
{
    const float cu = 1.0f, ag = 100.0f, au = 10000.0f;
    float c = (float)coin;
    int32_t num;

    if (coin < 100)
        num = (int32_t)(0.0f + (3600.0f - 0.0f) * ((c - cu) / (ag - cu)));
    else if (coin < 10000)
        num = (int32_t)(36000.0f + (108000.0f - 36000.0f) * ((c - ag) / (au - ag)));
    else if (coin >= 1000000)
        num = 432000;
    else
        num = (int32_t)(108000.0f + (216000.0f - 108000.0f) * ((c - ag) / (au - ag)));
    return game_time + num + 18000;
}

/* RevengeManager.CacheEnemy CoinLossRevengeSystem.cs 292-310 and the
 * RevengeMarker constructor CoinLossRevengeSystem.cs 55-71, from
 * NPC.CheckActive NPC.cs 59322-59323. */
int tr_world_revenge_cache_enemy(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    rv_pool_t *p;
    tr_ck_value_t *gt;
    tr_ck_value_t *list;
    tr_ck_value_t *it;
    int32_t net_id;
    int32_t i;
    int32_t hb[4];
    float cx, cy, right_world, bottom_world;
    int rc;

    right_world = (float)sim->world.max_tiles_x * 16.0f;
    bottom_world = (float)sim->world.max_tiles_y * 16.0f;
    if (npc->boss || npc->real_life != -1 || npc->rarity > 0 || npc->extra_value < 1000
        || npc->position.x < 0.0f + 640.0f + 16.0f
        || npc->position.x + (float)npc->width > right_world - 640.0f - 32.0f
        || npc->position.y < 0.0f + 640.0f + 16.0f
        || npc->position.y > bottom_world - 640.0f - 32.0f - (float)npc->height)
        return TR_TICK_OK;
    net_id = npc->net_id;
    if (!tr_npc_sets_respawn_enemy_id_is_null(net_id))
        net_id = tr_npc_sets_respawn_enemy_id(net_id);
    if (net_id == 0)
        return TR_TICK_OK;
    p = rv_pool(sim);
    if (!p)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "revenge pool");
    rc = rv_manager(sim, &gt, &list);
    if (rc != TR_TICK_OK)
        return rc;
    rc = rv_take(sim, p, list);
    if (rc != TR_TICK_OK)
        return rc;
    if (list->n >= RV_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED revenge marker cap CoinLossRevengeSystem.cs:229");
    i = list->n;
    it = &p->items[i];
    memset(it, 0, sizeof(*it));
    it->kind = TR_CK_KIND_OBJECT;
    it->n = RV_FIELDS;
    it->u.object.type_name = k_rv_wire;
    it->u.object.type_len = (int32_t)(sizeof(k_rv_wire) - 1);
    it->u.object.names = (const char **)k_rv_names;
    it->u.object.fields = p->fields[i];
    memset(p->fields[i], 0, sizeof(p->fields[i]));
    for (rc = 0; rc < RV_FIELDS; rc++)
        p->fields[i][rc].kind = k_rv_kinds[rc];
    cx = npc->position.x + (float)npc->width * 0.5f;
    cy = npc->position.y + (float)npc->height * 0.5f;
    rv_centered(cx, cy, 2160.0f, 1440.0f, hb);
    p->fields[i][F_LOCATION].u.vec2.x = cx;
    p->fields[i][F_LOCATION].u.vec2.y = cy;
    p->fields[i][F_NET_ID].u.i32 = net_id;
    /* NPC.GetLifePercent NPC.cs 1588-1591 (realLife is -1 here). */
    p->fields[i][F_HP_PERCENT].u.f32 = (float)npc->life / (float)npc->life_max;
    p->fields[i][F_TYPE].u.i32 = npc->type;
    p->fields[i][F_AI_STYLE].u.i32 = npc->ai_style;
    p->fields[i][F_COINS].u.i32 = npc->extra_value;
    p->fields[i][F_BASE_VALUE].u.f32 = npc->value;
    p->fields[i][F_STATUE].b = npc->spawned_from_statue ? 1 : 0;
    p->fields[i][F_HITBOX].u.rect.x = hb[0];
    p->fields[i][F_HITBOX].u.rect.y = hb[1];
    p->fields[i][F_HITBOX].u.rect.w = hb[2];
    p->fields[i][F_HITBOX].u.rect.h = hb[3];
    p->fields[i][F_EXPIRATION].u.i32 = rv_expiration(sim->world.npc_revenge_manager.game_time,
                                                       npc->extra_value);
    p->fields[i][F_UNIQUE_ID].u.i32 = p->unique_counter++;
    list->n = i + 1;
    return TR_TICK_OK;
}

/* RevengeMarker.IsInvalid CoinLossRevengeSystem.cs 74-118. */
static int rv_invalid(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t g = tr_npc_invasion_group(type);

    switch (g) {
    case 1: case 2: case 3: case 4:
        return g != sim->world.invasion_type;
    case -3:
        return !sim->world.dd2_event_ongoing;
    case -2:
        return sim->world.pumpkin_moon ? sim->world.day_time != 0 : 1;
    case -1:
        return sim->world.snow_moon ? sim->world.day_time != 0 : 1;
    default:
        switch (type) {
        case 158: case 159: case 162: case 166: case 251: case 253: case 460: case 461:
        case 462: case 463: case 466: case 467: case 468: case 469: case 477: case 478:
        case 479:
            if (!sim->world.eclipse || !sim->world.day_time)
                return 1;
            break;
        default:
            break;
        }
        return 0;
    }
}

/* RemoveExpiredOrInvalidMarkers CoinLossRevengeSystem.cs 386-404: RemoveAll
 * invalid, then RemoveAll expired (IsExpired CoinLossRevengeSystem.cs 119-125). */
static void rv_remove_expired_or_invalid(const tr_tick_sim_t *sim, tr_ck_value_t *list,
                                         int32_t game_time)
{
    int pass;

    for (pass = 0; pass < 2; pass++) {
        int32_t i, o = 0;
        for (i = 0; i < list->n; i++) {
            int drop;
            if (pass == 0)
                drop = rv_invalid(sim, rv_f(list, i, F_TYPE)->u.i32);
            else
                drop = rv_f(list, i, F_FORCE_EXPIRE)->b
                    || rv_f(list, i, F_EXPIRATION)->u.i32 <= game_time;
            if (drop)
                continue;
            if (o != i) {
                tr_ck_value_t *fo = list->u.seq.items[o].u.object.fields;
                memcpy(fo, list->u.seq.items[i].u.object.fields, sizeof(tr_ck_value_t) * RV_FIELDS);
                list->u.seq.items[o] = list->u.seq.items[i];
                list->u.seq.items[o].u.object.fields = fo;
            }
            o++;
        }
        list->n = o;
    }
}

/* NPC.DespawnEncouragement_AIStyle3_Fighters_NotDiscouraged NPC.cs
 * 45798-45826 with npcInstance null. */
static int rv_fighter_not_discouraged(tr_tick_sim_t *sim, int32_t id, float py, int *ok)
{
    const int is_day = !sim->world.remix_world && sim->world.day_time;

    *ok = 1;
    if (!sim->world.eclipse && is_day && !((double)py > sim->world.world_surface * 16.0)
        && (!sim->world.snow_moon || (id != 343 && id != 350))
        && (sim->world.invasion_type != 1
            || (id != 26 && id != 27 && id != 28 && id != 111 && id != 471))
        && (!sim->world.dont_starve_world || (id != 164 && id != 163)) && id != 73
        && id != 624) {
        if (id == 631)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED WouldNPCBeDiscouraged 631 null npcInstance NPC.cs:45800");
        if ((sim->world.invasion_type != 3 || id < 212 || id > 216)
            && (sim->world.invasion_type != 4
                || (id != 381 && id != 382 && id != 383 && id != 385 && id != 386 && id != 389
                    && id != 391 && id != 520))
            && id != 31 && id != 294 && id != 295 && id != 296 && id != 47 && id != 67
            && id != 77 && id != 78 && id != 79 && id != 80 && id != 630 && id != 110
            && id != 120 && id != 168 && id != 181 && id != 185 && id != 198 && id != 199
            && id != 206 && id != 217 && id != 218 && id != 219 && id != 220 && id != 239
            && id != 243 && id != 254 && id != 255 && id != 257 && id != 258 && id != 291
            && id != 292 && id != 293 && id != 379 && id != 380 && id != 464 && id != 470
            && id != 424 && id != 411) {
            switch (id) {
            case 409: case 415: case 419: case 425: case 427: case 428: case 429: case 508:
            case 524: case 525: case 526: case 527: case 580: case 582:
                break;
            default:
                if (id != 528 && id != 529 && id != 530)
                    *ok = id == 532;
                break;
            }
        }
    }
    return TR_TICK_OK;
}

/* RevengeMarker.WouldNPCBeDiscouraged CoinLossRevengeSystem.cs 167-197. */
static int rv_discouraged(tr_tick_sim_t *sim, tr_ck_value_t *list, int32_t i,
                          const tr_tick_player_t *pl, int *out)
{
    int32_t style = rv_f(list, i, F_AI_STYLE)->u.i32;
    int32_t type = rv_f(list, i, F_TYPE)->u.i32;
    int32_t net = rv_f(list, i, F_NET_ID)->u.i32;
    const int is_day = !sim->world.remix_world && sim->world.day_time;

    *out = 0;
    switch (style) {
    case 2:
        /* NPC.DespawnEncouragement_AIStyle2_FloatingEye_IsDiscouraged NPC.cs
         * 39778-39787, target 255 (an inactive player: no graveyard). */
        if (is_day && (double)pl->position.y <= sim->world.world_surface * 16.0)
            *out = type == 2 || type == 133 || type == 190 || type == 191 || type == 192
                || type == 193 || type == 194 || type == 317 || type == 318;
        return TR_TICK_OK;
    case 3: {
        int ok = 1;
        int rc = rv_fighter_not_discouraged(sim, type, pl->position.y, &ok);
        *out = !ok;
        return rc;
    }
    case 6: {
        int flag = 0;
        switch (type) {
        case 513:
            flag = (pl->zone2.value & (uint8_t)(1u << 7)) == 0; /* ZoneUndergroundDesert */
            break;
        case 10: case 39: case 95: case 117: case 510:
            flag = 1;
            break;
        default:
            break;
        }
        if (flag)
            *out = (double)pl->position.y < sim->world.world_surface * 16.0;
        return TR_TICK_OK;
    }
    default:
        if (net == 253)
            *out = !sim->world.eclipse;
        else if (net == 490)
            *out = sim->world.day_time != 0;
        return TR_TICK_OK;
    }
}

/* RevengeMarker.SpawnEnemy CoinLossRevengeSystem.cs 136-164. */
static int rv_spawn_enemy(tr_tick_sim_t *sim, tr_ck_value_t *list, int32_t i)
{
    float lx = rv_f(list, i, F_LOCATION)->u.vec2.x;
    float ly = rv_f(list, i, F_LOCATION)->u.vec2.y;
    int32_t net = rv_f(list, i, F_NET_ID)->u.i32;
    float hp = rv_f(list, i, F_HP_PERCENT)->u.f32;
    int32_t slot = 0;
    tr_tick_npc_t *n;
    int rc;

    rc = tr_npc_new(sim, (int32_t)lx, (int32_t)ly, net, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    /* NPC.NewNPC hands back the Main.npc[200] sentinel when the array is
     * full (NPC.cs 65281); SpawnEnemy keeps writing it and only the
     * moneyPing is gated on num < 200 (CoinLossRevengeSystem.cs 139-160). */
    if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP || slot > TR_TICK_CS_MAX_NPCS)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "SpawnEnemy slot %d CoinLossRevengeSystem.cs:139", (int)slot);
    n = &sim->npcs[slot];
    if (net < 0) {
        rc = tr_npc_set_defaults_keep_place(sim, n, net);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!tr_npc_sets_special_spawning_rules_is_null(net)
        && tr_npc_sets_special_spawning_rules(net) == 0) {
        n->ai[0] = (float)(int32_t)(n->position.x / 16.0f);
        n->ai[1] = (float)(int32_t)(n->position.y / 16.0f);
        n->net_update = 1;
    }
    n->time_left += 3600;
    n->extra_value = rv_f(list, i, F_COINS)->u.i32;
    n->value = rv_f(list, i, F_BASE_VALUE)->u.f32;
    n->spawned_from_statue = rv_f(list, i, F_STATUE)->b ? 1 : 0;
    n->life = (int32_t)((float)n->life_max * (hp > 0.5f ? hp : 0.5f));
    /* CoinLossRevengeSystem.cs 148-160: the num < 200 gate skips only the
     * moneyPing (netMode 0); the NetMessage arms are presentation. */
    if (sim->world.net_mode == 0 && slot < TR_TICK_CS_MAX_NPCS)
        return tr_npc_money_ping(sim, n, lx, ly);
    return TR_TICK_OK;
}

/* RevengeManager.CheckRespawns CoinLossRevengeSystem.cs 327-384, from
 * NPC.SpawnNPC NPC.cs 61376. */
int32_t tr_world_revenge_pending(tr_tick_sim_t *sim)
{
    /* The RevengeManager marker count (the GPU arena fails closed when it is
     * not 0, since the markers live in the checkpoint tree); -1 when the
     * manager cannot be read. */
    tr_ck_value_t *gt;
    tr_ck_value_t *list;

    if (rv_manager(sim, &gt, &list) != TR_TICK_OK || !list)
        return -1;
    return list->n;
}

int tr_world_revenge_check_respawns(tr_tick_sim_t *sim)
{
    rv_pool_t *p;
    tr_ck_value_t *gt;
    tr_ck_value_t *list;
    int32_t inner[TR_TICK_SIM_PLAYER_CAP][4];
    int32_t outer[TR_TICK_SIM_PLAYER_CAP][4];
    int32_t who[TR_TICK_SIM_PLAYER_CAP];
    int32_t np = 0, n, i, j, o;
    uint8_t spawned[RV_CAP];
    int rc;

    rc = rv_manager(sim, &gt, &list);
    if (rc != TR_TICK_OK)
        return rc;
    if (list->n == 0)
        return TR_TICK_OK;
    p = rv_pool(sim);
    if (!p)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "revenge pool");
    rc = rv_take(sim, p, list);
    if (rc != TR_TICK_OK)
        return rc;
    n = sim->player_count < TR_TICK_SIM_PLAYER_CAP ? sim->player_count : TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n; i++) {
        const tr_tick_player_t *pl = &sim->players[i];
        float cx, cy;
        if (!pl->active || pl->dead)
            continue;
        cx = pl->position.x + (float)pl->width * 0.5f;
        cy = pl->position.y + (float)pl->height * 0.5f;
        rv_centered(cx, cy, 1968.0f, 1200.0f, inner[np]);
        rv_centered(cx, cy, 2608.0f, 1840.0f, outer[np]);
        who[np++] = i;
    }
    if (np == 0)
        return TR_TICK_OK;
    rv_remove_expired_or_invalid(sim, list, sim->world.npc_revenge_manager.game_time);
    memset(spawned, 0, sizeof(spawned));
    for (j = 0; j < list->n; j++) {
        const tr_ck_value_t *hb = rv_f(list, j, F_HITBOX);
        int32_t hit = -1;
        int disc = 0;
        for (i = 0; i < np; i++) {
            /* RevengeMarker.Intersects: rectOuter.Intersects(_hitbox). */
            if (rv_rect_intersects(outer[i][0], outer[i][1], outer[i][2], outer[i][3],
                                   hb->u.rect.x, hb->u.rect.y, hb->u.rect.w, hb->u.rect.h)) {
                hit = i;
                break;
            }
        }
        if (hit < 0) {
            rv_f(list, j, F_ATTEMPTED)->b = 0;
            continue;
        }
        if (rv_f(list, j, F_ATTEMPTED)->b)
            continue;
        /* SetRespawnAttemptLock CoinLossRevengeSystem.cs 50-53. */
        rv_f(list, j, F_ATTEMPTED)->b = 1;
        rc = rv_discouraged(sim, list, j, &sim->players[who[hit]], &disc);
        if (rc != TR_TICK_OK)
            return rc;
        if (disc) {
            /* SetToExpire CoinLossRevengeSystem.cs 45-48. */
            rv_f(list, j, F_FORCE_EXPIRE)->b = 1;
            continue;
        }
        rc = rv_spawn_enemy(sim, list, j);
        if (rc != TR_TICK_OK)
            return rc;
        spawned[j] = 1;
    }
    /* _markers = _markers.Except(list2).ToList(): order kept. */
    o = 0;
    for (j = 0; j < list->n; j++) {
        if (spawned[j])
            continue;
        if (o != j) {
            tr_ck_value_t *fo = list->u.seq.items[o].u.object.fields;
            memcpy(fo, list->u.seq.items[j].u.object.fields, sizeof(tr_ck_value_t) * RV_FIELDS);
            list->u.seq.items[o] = list->u.seq.items[j];
            list->u.seq.items[o].u.object.fields = fo;
        }
        o++;
    }
    list->n = o;
    return TR_TICK_OK;
}
