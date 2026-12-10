/* Main.BestiaryTracker: kill counts, sightings and chats (GameContent/
 * Bestiary/NPCKillsTracker.cs, NPCWasNearPlayerTracker.cs,
 * NPCWasChatWithTracker.cs). The tick schema skips the tracker as
 * presentation; the oracle's tape/aux.jsonl (strip 0096) carries a hash of
 * its reflective encoding (LuminiteTickAux), which tr_bestiary_aux_hash
 * reproduces byte for byte. */

#include "terraria/npc/npc.h"
#include "terraria/checkpoint.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npc_credit_ids.inc"

/* NPC.GetBestiaryCreditId: ContentSamples.NpcBestiaryCreditIdsByNpcNetIds,
 * as the index of the first netID carrying that id (equal ids, equal
 * index). -1 off the table. */
static int16_t credit_id(int32_t net_id)
{
    int32_t i;
    const char *name;
    if (net_id < TR_NPC_CREDIT_LO || net_id >= TR_NPC_CREDIT_HI)
        return -1;
    name = k_npc_credit_id[net_id - TR_NPC_CREDIT_LO];
    for (i = 0; i < TR_NPC_CREDIT_HI - TR_NPC_CREDIT_LO; i++) {
        if (strcmp(k_npc_credit_id[i], name) == 0)
            return (int16_t)i;
    }
    return -1;
}

static const char *credit_name(int16_t id)
{
    return k_npc_credit_id[id];
}

static int find_id(const int16_t *ids, int32_t n, int16_t id)
{
    int32_t i;
    for (i = 0; i < n; i++) {
        if (ids[i] == id)
            return i;
    }
    return -1;
}

/* HashSet<string>.Add, keeping insertion order. */
static int set_add(int16_t *ids, int32_t *n, int16_t id)
{
    if (find_id(ids, *n, id) >= 0)
        return TR_TICK_OK;
    if (*n >= 768)
        return TR_TICK_ERR_STATE;
    ids[(*n)++] = id;
    return TR_TICK_OK;
}

int tr_bestiary_register_kill(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPCKillsTracker.RegisterKill: count + 1, clamped to 999999999. */
    int16_t id = credit_id(npc->net_id);
    int32_t i;
    if (id < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "BestiaryCreditId netID %d",
                                (int)npc->net_id);
    i = find_id(sim->bestiary.kill_id, sim->bestiary.kill_n, id);
    if (i < 0) {
        if (sim->bestiary.kill_n >= 768)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "bestiary kills full");
        i = sim->bestiary.kill_n++;
        sim->bestiary.kill_id[i] = id;
        sim->bestiary.kill_count[i] = 0;
    }
    if (sim->bestiary.kill_count[i] < 999999999)
        sim->bestiary.kill_count[i]++;
    return TR_TICK_OK;
}

int tr_bestiary_register_chat(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPCWasChatWithTracker.RegisterChatStartWith. */
    int16_t id = credit_id(npc->net_id);
    if (id < 0 || set_add(sim->bestiary.chat_id, &sim->bestiary.chat_n, id) != TR_TICK_OK)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "bestiary chat netID %d",
                                (int)npc->net_id);
    return TR_TICK_OK;
}

int tr_bestiary_scan_world_for_finds(tr_tick_sim_t *sim)
{
    /* NPCWasNearPlayerTracker.ScanWorldForFinds: active players' hitboxes
     * inflated by (300, 200); each active critter NPC (CountsAsACritter,
     * NPC.cs 974) whose netID was not seen yet and whose hitbox intersects
     * one is registered once per intersecting hitbox. */
    int32_t i;
    int32_t j;
    int32_t k;
    int32_t n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    sim->bestiary.hitbox_n = 0;
    for (i = 0; i < n; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        int32_t *r;
        if (!p->active)
            continue;
        r = sim->bestiary.hitbox[sim->bestiary.hitbox_n++];
        r[0] = (int32_t)p->position.x - 300;
        r[1] = (int32_t)p->position.y - 200;
        r[2] = p->width + 600;
        r[3] = p->height + 400;
    }
    for (j = 0; j < TR_TICK_SIM_NPC_CAP && j < 200; j++) {
        const tr_tick_npc_t *npc = &sim->npcs[j];
        int32_t hx;
        int32_t hy;
        int seen = 0;
        if (!npc->active || !(npc->life_max <= 5 && npc->damage == 0 && npc->type != 594
                              && npc->type != 686))
            continue;
        for (k = 0; k < sim->bestiary.seen_net_n; k++) {
            if (sim->bestiary.seen_net_id[k] == npc->net_id) {
                seen = 1;
                break;
            }
        }
        if (seen)
            continue;
        hx = (int32_t)npc->position.x;
        hy = (int32_t)npc->position.y;
        for (k = 0; k < sim->bestiary.hitbox_n; k++) {
            const int32_t *r = sim->bestiary.hitbox[k];
            if (r[0] < hx + npc->width && hx < r[0] + r[2] && r[1] < hy + npc->height
                && hy < r[1] + r[3]) {
                int16_t id = credit_id(npc->net_id);
                if (sim->bestiary.seen_net_n >= 768 || id < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "bestiary sights");
                sim->bestiary.seen_net_id[sim->bestiary.seen_net_n++] = npc->net_id;
                if (set_add(sim->bestiary.sight_id, &sim->bestiary.sight_n, id) != TR_TICK_OK)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "bestiary sights full");
            }
        }
    }
    return TR_TICK_OK;
}

/* Per-call scratch: rewritten from offset 0 and hashed before any other
 * use (docs/mutable-statics.tsv). */
static _Thread_local char s_enc[1 << 18];

static int put(size_t *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static int put(size_t *o, const char *fmt, ...)
{
    va_list ap;
    int w;
    va_start(ap, fmt);
    w = vsnprintf(s_enc + *o, sizeof(s_enc) - *o, fmt, ap);
    va_end(ap);
    if (w < 0 || (size_t)w >= sizeof(s_enc) - *o)
        return -1;
    *o += (size_t)w;
    return 0;
}

static int cmp_str(const void *a, const void *b)
{
    return strcmp(k_npc_credit_id[*(const int16_t *)a], k_npc_credit_id[*(const int16_t *)b]);
}

/* LuminiteTickAux.Enc of BestiaryUnlocksTracker: fields sorted by
 * "DeclaringType.Name"; dictionaries sorted by encoded key (ordinal);
 * sets and lists in order; Rectangle{Height;Width;X;Y}; lock objects as
 * Object{}. */
int tr_bestiary_aux_hash(const tr_tick_sim_t *sim, char hex[17])
{
    size_t o = 0;
    int32_t i;
    int16_t keys[768];
    uint8_t d[TR_CK_DIGEST_LEN];
#define PUT(...)                                                        \
    do {                                                                \
        if (put(&o, __VA_ARGS__) != 0)                                  \
            return -1;                                                  \
    } while (0)

    PUT("BestiaryUnlocksTracker{Chats=NPCWasChatWithTracker{_chattedWithPlayer=[");
    for (i = 0; i < sim->bestiary.chat_n; i++)
        PUT("\"%s\",", credit_name(sim->bestiary.chat_id[i]));
    PUT("];_entryCreationLock=Object{};};Kills=NPCKillsTracker{_entryCreationLock=Object{};"
        "_killCountsByNpcId={");
    /* Sorted by the encoded key "\"name\"": ordinal on the names, then
     * the closing quote ('"' sorts before every identifier character). */
    for (i = 0; i < sim->bestiary.kill_n; i++)
        keys[i] = sim->bestiary.kill_id[i];
    qsort(keys, (size_t)sim->bestiary.kill_n, sizeof(keys[0]), cmp_str);
    for (i = 0; i < sim->bestiary.kill_n; i++) {
        int32_t k = find_id(sim->bestiary.kill_id, sim->bestiary.kill_n, keys[i]);
        PUT("\"%s\":%d,", credit_name(keys[i]), (int)sim->bestiary.kill_count[k]);
    }
    PUT("};};Sights=NPCWasNearPlayerTracker{_entryCreationLock=Object{};"
        "_playerHitboxesForBestiary=[");
    for (i = 0; i < sim->bestiary.hitbox_n; i++)
        PUT("Rectangle{Height=%d;Width=%d;X=%d;Y=%d;},", (int)sim->bestiary.hitbox[i][3],
            (int)sim->bestiary.hitbox[i][2], (int)sim->bestiary.hitbox[i][0],
            (int)sim->bestiary.hitbox[i][1]);
    PUT("];_wasNearPlayer=[");
    for (i = 0; i < sim->bestiary.sight_n; i++)
        PUT("\"%s\",", credit_name(sim->bestiary.sight_id[i]));
    PUT("];_wasSeenNearPlayerByNetId=[");
    for (i = 0; i < sim->bestiary.seen_net_n; i++)
        PUT("%d,", (int)sim->bestiary.seen_net_id[i]);
    PUT("];};}");
#undef PUT
    tr_ck_sha256((const uint8_t *)s_enc, o, d);
    for (i = 0; i < 8; i++)
        snprintf(hex + 2 * i, 3, "%02x", d[i]);
    return 0;
}
