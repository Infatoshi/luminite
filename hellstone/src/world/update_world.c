/* Exact port of WorldGen.UpdateWorld / UpdateWorld_Inner.
 * Census: phases.json name=world, Main.cs:15467, WorldGen.cs:52974-53127. */

#define _POSIX_C_SOURCE 200809L /* clock_gettime */

#include "world_update_priv.h"

#include "terraria/tick_worldgen.h"
#include "terraria/world/wiring.h"
#include "terraria/world/game_mode.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/world/invasion_start.h"
#include "terraria/npc/moon_lord_countdown.h"
#include "terraria/projectile/projectile.h"
#include "terraria/collision_tile.h"

#include "terraria/tick_profile.h"

#include <math.h>
#include <stdio.h>
#include <time.h>

static uint64_t wu_prof_now_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

/* Dict slots for TELogicSensor.playerBox and TETrainingDummy.playerBox,
 * refilled at every UpdateStart. The checkpoint dicts point into these after
 * the call, so they are per-sim blocks (tr_tick_sim_pool TR_WPOOL_LOGIC_PB /
 * TR_WPOOL_TD_PB). */
typedef struct {
    tr_ck_value_t keys[TR_TICK_CS_MAX_PLAYERS];
    tr_ck_value_t vals[TR_TICK_CS_MAX_PLAYERS];
    int32_t n;
} pb_pool_t;

static pb_pool_t *pb_pool(tr_tick_sim_t *sim, int id)
{
    return (pb_pool_t *)tr_tick_sim_pool(sim, id, sizeof(pb_pool_t));
}

/* C# Math.Round(double) midpoint ToEven. */
static uint8_t count_pct(int32_t part, int32_t solid)
{
    double r;
    if (solid == 0)
        return 0;
    r = nearbyint((double)part / (double)solid * 100.0);
    if (r < 0.0)
        r = 0.0;
    if (r > 255.0)
        r = 255.0;
    return (uint8_t)r;
}

/* WorldGen.AddUpAlignmentCounts WorldGen.cs:52771. CountCollection lists
 * match the *BiomeSight bool sets. */
static void add_up_alignment_counts(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t *c = sim->world.world_gen_tile_counts;

    for (i = 0; i < TR_TILE_SETS_COUNT; i++) {
        if (tr_tile_sets_hallow_biome_sight(i))
            sim->world.world_gen_total_good2 += c[i];
        if (tr_tile_sets_corrupt_biome_sight(i))
            sim->world.world_gen_total_evil2 += c[i];
        if (tr_tile_sets_crimson_biome_sight(i))
            sim->world.world_gen_total_blood2 += c[i];
    }
    sim->world.world_gen_total_solid2 += c[2] + c[477] + c[1] + c[60] + c[53]
        + c[161];
    sim->world.world_gen_total_solid2 += c[164] + c[109] + c[492] + c[117]
        + c[116];
    sim->world.world_gen_total_solid2 += c[23] + c[661] + c[163] + c[112]
        + c[25];
    sim->world.world_gen_total_solid2 += c[199] + c[662] + c[234] + c[203]
        + c[200];
    memset(c, 0, sizeof(sim->world.world_gen_tile_counts));
}

/* WorldGen.CountTiles WorldGen.cs:52698. One column per 30 ticks. */
static int count_tiles(tr_tick_sim_t *sim, int32_t x)
{
    const tr_world_t *w = wu_wc(sim);
    uint16_t num = 0;
    uint16_t num2 = 0;
    int32_t num3 = 0;
    int32_t num4 = 0;
    int32_t num5 = 0;
    int32_t *counts = sim->world.world_gen_tile_counts;

    if (x == 0) {
        sim->world.world_gen_total_evil = sim->world.world_gen_total_evil2;
        sim->world.world_gen_total_blood = sim->world.world_gen_total_blood2;
        sim->world.world_gen_total_solid = sim->world.world_gen_total_solid2;
        sim->world.world_gen_total_good = sim->world.world_gen_total_good2;
        sim->world.world_gen_t_good = count_pct(sim->world.world_gen_total_good,
                                                sim->world.world_gen_total_solid);
        sim->world.world_gen_t_evil = count_pct(sim->world.world_gen_total_evil,
                                                sim->world.world_gen_total_solid);
        sim->world.world_gen_t_blood = count_pct(sim->world.world_gen_total_blood,
                                                 sim->world.world_gen_total_solid);
        if (sim->world.world_gen_t_good == 0 && sim->world.world_gen_total_good > 0)
            sim->world.world_gen_t_good = 1;
        if (sim->world.world_gen_t_evil == 0 && sim->world.world_gen_total_evil > 0)
            sim->world.world_gen_t_evil = 1;
        if (sim->world.world_gen_t_blood == 0 && sim->world.world_gen_total_blood > 0)
            sim->world.world_gen_t_blood = 1;
        sim->world.world_gen_total_evil2 = 0;
        sim->world.world_gen_total_solid2 = 0;
        sim->world.world_gen_total_good2 = 0;
        sim->world.world_gen_total_blood2 = 0;
    }

    if (x < 0 || x >= w->width)
        return WU_UNIMP(sim, 52698, "CountTiles X=%d out of world", (int)x);

    do {
        int32_t num6;
        int32_t num7;
        int32_t i;
        if (num4 == 0) {
            num6 = 0;
            num5 = tr_f64_to_i32(sim->world.world_surface + 1.0);
            num7 = 5;
        } else {
            num6 = num5;
            num5 = sim->world.max_tiles_y;
            num7 = 1;
        }
        if (num5 > w->height)
            num5 = w->height;
        for (i = num6; i < num5; i++) {
            if (!wu_in_array(w, x, i))
                continue;
            num = wu_type(w, x, i);
            if (num != 0 || wu_active(w, x, i)) {
                if (num == num2) {
                    num3 += num7;
                    continue;
                }
                if (num2 >= (uint16_t)TR_TILE_SETS_COUNT)
                    return WU_UNIMP(sim, 52757, "CountTiles type %u",
                                    (unsigned)num2);
                counts[num2] += num3;
                num2 = num;
                num3 = num7;
            }
        }
        if (num2 >= (uint16_t)TR_TILE_SETS_COUNT)
            return WU_UNIMP(sim, 52763, "CountTiles type %u", (unsigned)num2);
        counts[num2] += num3;
        num3 = 0;
        num4++;
    } while (num4 < 2);

    add_up_alignment_counts(sim);
    return TR_TICK_OK;
}

/* *hint remembers the last index; it is checked by name before use, so a
 * different checkpoint only costs the full search once.
 * The function-local *_hint statics below are these hints. */
static tr_ck_value_t *wu_section_field(tr_tick_sim_t *sim, int sec_i, const char *name,
                                       int32_t *hint)
{
    tr_ck_section_t *sec;
    int32_t i;
    if (!sim || !sim->ck || !name) return NULL;
    if (sec_i < 0 || sec_i >= TR_TICK_BIN_SECTION_COUNT) return NULL;
    sec = &sim->ck->bin_section[sec_i];
    i = *hint;
    if (i >= 0 && i < sec->field_count && sec->fields[i].name
        && strcmp(sec->fields[i].name, name) == 0)
        return &sec->fields[i].value;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0) {
            *hint = i;
            return &sec->fields[i].value;
        }
    }
    return NULL;
}

static _Thread_local int32_t s_logic_trip_n;
/* TELogicSensor.tripPoints (Point16, PlayerAbove) in Update order. Scratch:
 * the count is zeroed at UpdateStart and on sim load, and the list is
 * consumed at UpdateEnd within the same phase. Per thread. */
enum { TR_LOGIC_TRIP_CAP = 4096 };
/* scratch: rewritten each tick before read (count reset at UpdateStart). */
static _Thread_local int16_t s_logic_trip_x[TR_LOGIC_TRIP_CAP];
static _Thread_local int16_t s_logic_trip_y[TR_LOGIC_TRIP_CAP];
static _Thread_local uint8_t s_logic_trip_pa[TR_LOGIC_TRIP_CAP];
/* tick_checkpoint.c supplies the strong body; world-only test links get
 * this no-op. */
__attribute__((weak)) void tr_tick_collections_touch(tr_tick_checkpoint_t *ck, const char *name)
{
    (void)ck;
    (void)name;
}

/* NPC.NewNPC lives in the NPC objects; lane tests that link only the
 * world objects get this fail-closed stub. */
int tr_npc_new(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type, int32_t start,
               float ai0, float ai1, float ai2, float ai3, int32_t target,
               int32_t *out_slot);
__attribute__((weak)) int tr_npc_new(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type,
                                     int32_t start, float ai0, float ai1, float ai2, float ai3,
                                     int32_t target, int32_t *out_slot)
{
    (void)x; (void)y; (void)start; (void)ai0; (void)ai1; (void)ai2; (void)ai3; (void)target;
    if (out_slot)
        *out_slot = -1;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "NPC.NewNPC type %d not linked",
                            (int)type);
}


static tr_ck_value_t *te_field(tr_ck_value_t *o, const char *name)
{
    int32_t f;
    if (!o || o->kind != TR_CK_KIND_OBJECT)
        return NULL;
    for (f = 0; f < o->n; f++)
        if (o->u.object.names[f] && strcmp(o->u.object.names[f], name) == 0)
            return &o->u.object.fields[f];
    return NULL;
}

static int te_int(const tr_ck_value_t *v, int32_t *out)
{
    if (!v) return 0;
    switch (v->kind) {
    case TR_CK_KIND_I32: *out = v->u.i32; return 1;
    case TR_CK_KIND_U8: *out = v->u8v; return 1;
    case TR_CK_KIND_I8: *out = v->i8v; return 1;
    case TR_CK_KIND_BOOL: *out = v->b ? 1 : 0; return 1;
    case TR_CK_KIND_ENUM: *out = v->u.enumv.raw; return 1;
    default: return 0;
    }
}

static int rect_hit(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                    int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    /* Rectangle.Intersects. */
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

int tr_world_logic_sensor_player_above(tr_tick_sim_t *sim, int32_t x, int32_t y, int *on)
{
    static _Thread_local int32_t hint = -1;
    tr_ck_value_t *pb = wu_section_field(
        sim, 0, "Terraria.GameContent.Tile_Entities.TELogicSensor.playerBox", &hint);
    int32_t i;
    if (!pb || pb->kind != TR_CK_KIND_DICT)
        return WU_UNIMP(sim, 193, "TELogicSensor.playerBox missing (TELogicSensor.cs:193)");
    for (i = 0; i < pb->n; i++) {
        const tr_ck_value_t *r = &pb->u.dict.vals[i];
        if (r->kind != TR_CK_KIND_RECT)
            return WU_UNIMP(sim, 197, "TELogicSensor.playerBox value kind");
        if (rect_hit(r->u.rect.x, r->u.rect.y, r->u.rect.w, r->u.rect.h,
                     x * 16 - 32 - 1, y * 16 - 160 - 1, 82, 162)) {
            *on = 1;
            return TR_TICK_OK;
        }
    }
    *on = 0;
    return TR_TICK_OK;
}

/* ByID and ByPosition hold separate copies of each entity in the
 * checkpoint: mirror a written field onto the ByPosition copy (same ID) and
 * mark both dictionaries for repack. */
static void te_sync_field(tr_tick_sim_t *sim, tr_ck_value_t *te, const char *name)
{
    static _Thread_local int32_t pos_hint = -1;
    tr_ck_value_t *bypos = wu_section_field(sim, 3, "TileEntity.ByPosition", &pos_hint);
    tr_ck_value_t *idv = te_field(te, "ID");
    tr_ck_value_t *src = te_field(te, name);
    int32_t k;

    if (bypos && bypos->kind == TR_CK_KIND_DICT && idv && src) {
        for (k = 0; k < bypos->n; k++) {
            tr_ck_value_t *o = &bypos->u.dict.vals[k];
            tr_ck_value_t *oid = te_field(o, "ID");
            tr_ck_value_t *dst;
            if (o == te || !oid || oid->kind != idv->kind || oid->u.i32 != idv->u.i32)
                continue;
            dst = te_field(o, name);
            if (dst && dst->kind == src->kind)
                *dst = *src;
            break;
        }
    }
    tr_tick_collections_touch(sim->ck, "TileEntity.ByID");
    tr_tick_collections_touch(sim->ck, "TileEntity.ByPosition");
}

void tr_world_reset_process_state(void)
{
    s_logic_trip_n = 0;
    tr_wiring_reset_process_state();
    tr_worldgen_pass_015_reset_process_state();
    tr_worldgen_tile_core_reset_process_state();
}

static void te_dict_remove(tr_ck_value_t *d, int32_t k)
{
    int32_t m;
    for (m = k; m + 1 < d->n; m++) {
        d->u.dict.keys[m] = d->u.dict.keys[m + 1];
        d->u.dict.vals[m] = d->u.dict.vals[m + 1];
    }
    d->n--;
}

/* TELogicSensor.Kill (TELogicSensor.cs 323-358): an On PlayerAbove or
 * liquid sensor hits its switch, then the entity leaves ByPosition and
 * ByID. */
int tr_world_logic_sensor_kill(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    static _Thread_local int32_t pos_hint = -1, id_hint = -1;
    tr_ck_value_t *bypos = wu_section_field(sim, 3, "TileEntity.ByPosition", &pos_hint);
    tr_ck_value_t *byid = wu_section_field(sim, 3, "TileEntity.ByID", &id_hint);
    int32_t k, q, t, lc, on, id;
    tr_ck_value_t *te = NULL;
    int rc;

    if (!bypos || bypos->kind != TR_CK_KIND_DICT)
        return TR_TICK_OK;
    for (k = 0; k < bypos->n; k++) {
        tr_ck_value_t *key = &bypos->u.dict.keys[k];
        if (key->kind == TR_CK_KIND_POINT16 && key->u.point16.x == x && key->u.point16.y == y) {
            te = &bypos->u.dict.vals[k];
            break;
        }
    }
    if (!te || !te_int(te_field(te, "type"), &t)
        || t != sim->world.tile_entities_te_logic_sensor_my_entity_id)
        return TR_TICK_OK;
    if (!te_int(te_field(te, "logicCheck"), &lc) || !te_int(te_field(te, "On"), &on)
        || !te_int(te_field(te, "ID"), &id))
        return WU_UNIMP(sim, 326, "TELogicSensor.Kill fields (TELogicSensor.cs:326)");
    sim->world.wiring_block_player_teleportation_for_one_iteration = (uint8_t)(lc == 3);
    if (on && lc >= 3 && lc <= 7) {
        rc = tr_wiring_hit_switch(sim, x, y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    sim->world.wiring_block_player_teleportation_for_one_iteration = 0;
    if (sim->world.tile_entities_te_logic_sensor_in_update_loop)
        return WU_UNIMP(sim, 348, "TELogicSensor.Kill in the update loop (markedIDsForRemoval)");
    tr_tick_collections_touch(sim->ck, "TileEntity.ByID");
    tr_tick_collections_touch(sim->ck, "TileEntity.ByPosition");
    te_dict_remove(bypos, k);
    if (byid && byid->kind == TR_CK_KIND_DICT) {
        for (q = 0; q < byid->n; q++) {
            tr_ck_value_t *key = &byid->u.dict.keys[q];
            if (key->kind == TR_CK_KIND_I32 && key->u.i32 == id) {
                te_dict_remove(byid, q);
                break;
            }
        }
    }
    return TR_TICK_OK;
}

/* TETrainingDummy.Update (TETrainingDummy.cs 40-66). The training-dummy
 * player boxes take active players only.
 * TETrainingDummy.Activate GameContent/Tile_Entities/TETrainingDummy.cs 147-156
 * TETrainingDummy.Deactivate GameContent/Tile_Entities/TETrainingDummy.cs 158-166 */
static int training_dummy_update(tr_tick_sim_t *sim, tr_ck_value_t *te, int16_t px, int16_t py)
{
    tr_ck_value_t *npcv = te_field(te, "npc");
    int32_t npc_slot, i, slot = -1;
    int32_t rx, ry, rw, rh;
    int hit = 0;
    int rc;

    if (!npcv || npcv->kind != TR_CK_KIND_I32)
        return WU_UNIMP(sim, 40, "TETrainingDummy.npc missing (TETrainingDummy.cs:40)");
    npc_slot = npcv->u.i32;
    if (npc_slot != -1) {
        tr_tick_npc_t *n;
        if (npc_slot < 0 || npc_slot >= sim->npc_count || npc_slot >= TR_TICK_SIM_NPC_CAP)
            return WU_UNIMP(sim, 48, "TETrainingDummy.npc slot %d", (int)npc_slot);
        n = &sim->npcs[npc_slot];
        if (!n->active || n->type != 488 || n->ai[0] != (float)px || n->ai[1] != (float)py) {
            n->active = 0; /* Deactivate */
            npcv->u.i32 = -1;
            te_sync_field(sim, te, "npc");
        }
        return TR_TICK_OK;
    }
    /* new Rectangle(0, 0, 32, 48).Inflate(1600, 1600), then offset. */
    rx = px * 16 - 1600;
    ry = py * 16 - 1600;
    rw = 32 + 3200;
    rh = 48 + 3200;
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        if (!p->active)
            continue;
        if (rect_hit((int32_t)p->position.x, (int32_t)p->position.y, p->width, p->height,
                     rx, ry, rw, rh)) {
            hit = 1;
            break;
        }
    }
    /* FillPlayerHitboxes (TETrainingDummy.cs 68-79): active players. */
    if (!sim->world.tile_entities_te_training_dummy_player_box_filled) {
        static _Thread_local int32_t td_hint2 = -1;
        tr_ck_value_t *tdb = wu_section_field(
            sim, 0, "Terraria.GameContent.Tile_Entities.TETrainingDummy.playerBox", &td_hint2);
        int32_t n = 0;
        pb_pool_t *tp = pb_pool(sim, TR_WPOOL_TD_PB);
        if (!tp)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TETrainingDummy.playerBox pool");
        if (!tdb || tdb->kind != TR_CK_KIND_DICT)
            return WU_UNIMP(sim, 68, "TETrainingDummy.playerBox missing");
        for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP
                    && n < TR_TICK_CS_MAX_PLAYERS; i++) {
            const tr_tick_player_t *p = &sim->players[i];
            if (!p->active)
                continue;
            tp->keys[n].kind = TR_CK_KIND_I32;
            tp->keys[n].u.i32 = i;
            tp->vals[n].kind = TR_CK_KIND_RECT;
            tp->vals[n].u.rect.x = (int32_t)p->position.x;
            tp->vals[n].u.rect.y = (int32_t)p->position.y;
            tp->vals[n].u.rect.w = p->width;
            tp->vals[n].u.rect.h = p->height;
            n++;
        }
        tdb->n = n;
        tp->n = n;
        tdb->u.dict.keys = tp->keys;
        tdb->u.dict.vals = tp->vals;
        sim->world.tile_entities_te_training_dummy_player_box_filled = 1;
    }
    if (!hit)
        return TR_TICK_OK;
    rc = tr_npc_new(sim, px * 16 + 16, py * 16 + 48, 488, 100, 0.f, 0.f, 0.f, 0.f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot >= 0 && slot < sim->npc_count && slot < TR_TICK_SIM_NPC_CAP) {
        sim->npcs[slot].ai[0] = (float)px;
        sim->npcs[slot].ai[1] = (float)py;
        sim->npcs[slot].net_update = 1;
    }
    npcv->u.i32 = slot;
    te_sync_field(sim, te, "npc");
    return TR_TICK_OK;
}

/* TELogicSensor.Update / GetState / ChangeState (TELogicSensor.cs 102-136,
 * 196-247). logicCheck: 1 Day, 2 Night, 3 PlayerAbove, 4 Water, 5 Lava,
 * 6 Honey, 7 Liquid (TELogicSensor.LogicCheckType). */
static int logic_sensor_update(tr_tick_sim_t *sim, tr_ck_value_t *te, int16_t px, int16_t py)
{
    tr_world_t *w = wu_w(sim);
    tr_ck_value_t *lcv = te_field(te, "logicCheck");
    tr_ck_value_t *onv = te_field(te, "On");
    tr_ck_value_t *cdv = te_field(te, "CountedData");
    int32_t lc, on, cd, i;
    int state = 0;
    pb_pool_t *lp = pb_pool(sim, TR_WPOOL_LOGIC_PB);

    if (!lp)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TELogicSensor.playerBox pool");
    if (!te_int(lcv, &lc) || !te_int(onv, &on) || !onv || onv->kind != TR_CK_KIND_BOOL)
        return WU_UNIMP(sim, 102, "TELogicSensor fields (TELogicSensor.cs:102)");
    switch (lc) {
    case 1: state = sim->world.day_time != 0; break;
    case 2: state = sim->world.day_time == 0; break;
    case 3:
        for (i = 0; i < lp->n; i++) {
            const tr_ck_value_t *r = &lp->vals[i];
            if (rect_hit(r->u.rect.x, r->u.rect.y, r->u.rect.w, r->u.rect.h,
                         px * 16 - 32 - 1, py * 16 - 160 - 1, 82, 162)) {
                state = 1;
                break;
            }
        }
        break;
    case 4: case 5: case 6: case 7: {
        size_t id;
        int liq, lt;
        if (!cdv || cdv->kind != TR_CK_KIND_I32)
            return WU_UNIMP(sim, 223, "TELogicSensor.CountedData (TELogicSensor.cs:223)");
        if (!wu_in_array(w, px, py))
            return WU_UNIMP(sim, 210, "TELogicSensor tile out of world");
        id = tr_tile_id(w, px, py);
        liq = w->liquid[id].amount;
        lt = w->liquid[id].flags & TR_LIQUID_TYPE_MASK;
        state = liq != 0;
        if (lt != 1 && lc == 5) state = 0;
        if (lt != 2 && lc == 6) state = 0;
        if ((lt == 2 || lt == 1) && lc == 4) state = 0;
        if (!state && on) {
            cd = cdv->u.i32;
            if (cd == 0) cd = 15;
            else if (cd > 0) cd--;
            if (cdv->u.i32 != cd) {
                cdv->u.i32 = cd;
                te_sync_field(sim, te, "CountedData");
            }
            state = cd > 0;
        }
        break;
    }
    default: state = 0; break;
    }
    {
        int change = 0, trip = 0;
        if (lc == 1 || lc == 2) {
            if (!on && state) { change = 1; trip = 1; }
            else if (on && !state) { change = 1; trip = 0; }
        } else if (lc >= 3 && lc <= 7) {
            if (on != state) { change = 1; trip = 1; }
        }
        if (change) {
            /* ChangeState: onState == On is false here, so SanityCheck runs. */
            if (!wu_in_array(w, px, py) || !wu_active(w, px, py) || wu_type(w, px, py) != 423)
                return WU_UNIMP(sim, 285, "TELogicSensor.SanityCheck Kill (TELogicSensor.cs:285)");
            w->state[tr_tile_id(w, px, py)].frame_x = (int16_t)(state ? 18 : 0);
            tr_tick_dirty_xy(px, py);
            onv->b = (uint8_t)(state ? 1 : 0);
            te_sync_field(sim, te, "On");
            if (trip && sim->world.net_mode != 1) {
                /* TELogicSensor.cs 132-133: tripPoints.Add(Position,
                 * logicCheck == PlayerAbove). */
                if (s_logic_trip_n >= TR_LOGIC_TRIP_CAP)
                    return WU_UNIMP(sim, 133, "TELogicSensor.tripPoints over %d",
                                    (int)TR_LOGIC_TRIP_CAP);
                s_logic_trip_x[s_logic_trip_n] = px;
                s_logic_trip_y[s_logic_trip_n] = py;
                s_logic_trip_pa[s_logic_trip_n] = (uint8_t)(lc == 3);
                s_logic_trip_n++;
            }
        }
    }
    return TR_TICK_OK;
}

/* TileEntity.Update per entity. Item frames, weapon racks, mannequins, hat
 * racks, plates and pylons keep the empty base Update (TileEntity.cs 72). */
static int tile_entity_update(tr_tick_sim_t *sim, tr_ck_value_t *te)
{
    tr_ck_value_t *tv = te_field(te, "type");
    tr_ck_value_t *pv = te_field(te, "Position");
    int32_t t;
    const tr_tick_world_t *g = &sim->world;

    if (!te_int(tv, &t) || !pv || pv->kind != TR_CK_KIND_POINT16)
        return WU_UNIMP(sim, 53001, "TileEntity type/Position");
    if (t == g->tile_entities_te_training_dummy_my_entity_id)
        return training_dummy_update(sim, te, pv->u.point16.x, pv->u.point16.y);
    if (t == g->tile_entities_te_logic_sensor_my_entity_id)
        return logic_sensor_update(sim, te, pv->u.point16.x, pv->u.point16.y);
    if (t == g->tile_entities_te_item_frame_my_entity_id
        || t == g->tile_entities_te_weapons_rack_my_entity_id
        || t == g->tile_entities_te_display_doll_my_entity_id
        || t == g->tile_entities_te_hat_rack_my_entity_id
        || t == g->tile_entities_te_food_platter_my_entity_id
        || t == g->tile_entities_te_teleportation_pylon_my_entity_id)
        return TR_TICK_OK;
    return WU_UNIMP(sim, 53001, "TileEntity.Update type %d (modded)", (int)t);
}

/* TELogicSensor.UpdateStartInternal WorldGen.cs:52999 / TELogicSensor.cs:55. */
static int tile_entity_update_start_end(tr_tick_sim_t *sim)
{
    pb_pool_t *lpb;
    tr_ck_value_t *pb;
    tr_ck_value_t *byid;
    int32_t i, n = 0;
    int32_t cap;
    static _Thread_local int32_t pb_hint = -1;
    static _Thread_local int32_t byid_hint = -1;
    pb = wu_section_field(sim, 0, "Terraria.GameContent.Tile_Entities.TELogicSensor.playerBox",
                          &pb_hint);
    if (!pb || pb->kind != TR_CK_KIND_DICT)
        return WU_UNIMP(sim, 52999, "TELogicSensor.playerBox missing");
    if (sim->world.tile_entities_te_logic_sensor_marked_ids_for_removal != 0)
        return WU_UNIMP(sim, 52999, "TELogicSensor.markedIDsForRemoval nonempty");
    if (sim->world.tile_entities_te_logic_sensor_trip_points != 0)
        return WU_UNIMP(sim, 52999, "TELogicSensor.tripPoints nonempty");
    sim->world.tile_entities_te_logic_sensor_in_update_loop = 1;
    sim->world.tile_entities_te_logic_sensor_player_box_filled = 0;
    sim->world.tile_entities_te_training_dummy_player_box_filled = 0;
    cap = sim->player_count;
    if (cap > TR_TICK_CS_MAX_PLAYERS) cap = TR_TICK_CS_MAX_PLAYERS;
    lpb = pb_pool(sim, TR_WPOOL_LOGIC_PB);
    if (!lpb)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TELogicSensor.playerBox pool");
    memset(lpb->keys, 0, sizeof(lpb->keys));
    memset(lpb->vals, 0, sizeof(lpb->vals));
    for (i = 0; i < cap; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        if (!p->active || p->dead || p->ghost) continue;
        lpb->keys[n].kind = TR_CK_KIND_I32;
        lpb->keys[n].u.i32 = p->who_am_i;
        lpb->vals[n].kind = TR_CK_KIND_RECT;
        lpb->vals[n].u.rect.x = (int32_t)p->position.x;
        lpb->vals[n].u.rect.y = (int32_t)p->position.y;
        lpb->vals[n].u.rect.w = p->width;
        lpb->vals[n].u.rect.h = p->height;
        n++;
    }
    pb->n = n;
    lpb->n = n;
    s_logic_trip_n = 0;
    pb->u.dict.keys = lpb->keys;
    pb->u.dict.vals = lpb->vals;
    sim->world.tile_entities_te_logic_sensor_player_box_filled = 1;
    /* TileEntity.UpdateStart DataStructures/TileEntity.cs 42-46 (the _UpdateStart handlers). */
    /* TETrainingDummy.ClearBoxes (TETrainingDummy.cs 34-38). */
    {
        static _Thread_local int32_t td_hint = -1;
        tr_ck_value_t *tdb = wu_section_field(
            sim, 0, "Terraria.GameContent.Tile_Entities.TETrainingDummy.playerBox", &td_hint);
        if (tdb && tdb->kind == TR_CK_KIND_DICT)
            tdb->n = 0;
    }
    byid = wu_section_field(sim, 3, "TileEntity.ByID", &byid_hint);
    if (byid && byid->kind == TR_CK_KIND_LIST && byid->n != 0)
        return WU_UNIMP(sim, 53000, "TileEntity.ByID list n=%d", byid->n);
    if (byid && byid->kind == TR_CK_KIND_DICT) {
        /* foreach (TileEntity value in TileEntity.ByID.Values) value.Update()
         * WorldGen.cs 53000-53002. */
        for (i = 0; i < byid->n; i++) {
            int rc = tile_entity_update(sim, &byid->u.dict.vals[i]);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* TileEntity.UpdateEnd DataStructures/TileEntity.cs 48-52 (the _UpdateEnd handlers). */
    /* TELogicSensor.UpdateEndInternal (TELogicSensor.cs 78-100). */
    sim->world.tile_entities_te_logic_sensor_in_update_loop = 0;
    /* TELogicSensor.cs 81-89: HitSwitch each trip point with
     * blockPlayerTeleportationForOneIteration set for PlayerAbove ones. */
    for (i = 0; i < s_logic_trip_n; i++) {
        int rc;
        sim->world.wiring_block_player_teleportation_for_one_iteration = s_logic_trip_pa[i];
        rc = tr_wiring_hit_switch(sim, s_logic_trip_x[i], s_logic_trip_y[i]);
        if (rc != TR_TICK_OK)
            return rc;
    }
    sim->world.wiring_block_player_teleportation_for_one_iteration = 0;
    s_logic_trip_n = 0;
    return TR_TICK_OK;
}

static double get_world_update_rate(const tr_tick_sim_t *sim)
{
    double result = sim->world.desired_world_tiles_update_rate;
    if (result > 24.0) result = 24.0;
    /* CreativePowers.FreezeTime is unrestored; default Enabled=false. */
    return result;
}

static int32_t wu_clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* WorldGen.PlaceAlch WorldGen.cs:30822. No RNG. */
static int place_alch(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t style)
{
    tr_world_t *w = wu_w(sim);
    int flag = 0;
    int32_t below_type;

    if (!wu_in_array(w, x, y) || !wu_in_array(w, x, y + 1))
        return 0;
    if (wu_active(w, x, y) || !wu_nactive(w, x, y + 1)
        || wu_half(w, x, y + 1) || wu_slope(w, x, y + 1) != 0)
        return 0;
    below_type = (int32_t)wu_type(w, x, y + 1);
    switch (style) {
    case 0:
        if (below_type != 2 && below_type != 477 && below_type != 492
            && below_type != 78 && below_type != 380 && below_type != 109)
            flag = 1;
        if (wu_liq(w, x, y) > 0)
            flag = 1;
        break;
    case 1:
        if (below_type != 60 && below_type != 78 && below_type != 380)
            flag = 1;
        if (wu_liq(w, x, y) > 0)
            flag = 1;
        break;
    case 2:
        if (below_type != 0 && below_type != 59 && below_type != 78
            && below_type != 380)
            flag = 1;
        if (wu_liq(w, x, y) > 0)
            flag = 1;
        break;
    case 3:
        if (below_type != 661 && below_type != 662 && below_type != 203
            && below_type != 199 && below_type != 23 && below_type != 25
            && below_type != 78 && below_type != 380)
            flag = 1;
        if (wu_liq(w, x, y) > 0)
            flag = 1;
        break;
    case 4:
        if (below_type != 53 && below_type != 78 && below_type != 380
            && below_type != 116)
            flag = 1;
        if (wu_liq(w, x, y) > 0 && wu_lava(w, x, y))
            flag = 1;
        break;
    case 5:
        if (below_type != 57 && below_type != 633 && below_type != 78
            && below_type != 380)
            flag = 1;
        if (wu_liq(w, x, y) > 0 && !wu_lava(w, x, y))
            flag = 1;
        break;
    case 6:
        if (below_type != 78 && below_type != 380 && below_type != 147
            && below_type != 161 && below_type != 163 && below_type != 164
            && below_type != 200)
            flag = 1;
        if (wu_liq(w, x, y) > 0 && wu_lava(w, x, y))
            flag = 1;
        break;
    default:
        flag = 1;
        break;
    }
    if (flag)
        return 0;
    wu_set_active(w, x, y, 1);
    wu_set_type(w, x, y, 82);
    wu_set_frame_x(w, x, y, (int16_t)(18 * style));
    wu_set_frame_y(w, x, y, 0);
    return 1;
}

/* WorldGen.PlantAlch WorldGen.cs:31161. Uses genRand. */
static int plant_alch(tr_tick_sim_t *sim)
{
    tr_world_t *w = wu_w(sim);
    int32_t max_x = sim->world.max_tiles_x;
    int32_t max_y = sim->world.max_tiles_y;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4 = 5;
    int32_t num5 = 0;
    int32_t num6, num7, num8, num9;
    int32_t i, j;
    int32_t y_limit;
    uint16_t landing;

    num = wu_gen_range(sim, 20, max_x - 20, 31163u);
    if (sim->world.remix_world) {
        num2 = wu_gen_range(sim, 20, max_y - 20, 31165u);
    } else if (wu_gen(sim, 40, 31165u) == 0) {
        int32_t y_start = tr_f64_to_i32(sim->world.rock_layer
                                        + (double)max_y) / 2;
        num2 = wu_gen_range(sim, y_start, max_y - 20, 31165u);
    } else if (wu_gen(sim, 10, 31165u) != 0) {
        num2 = wu_gen_range(sim, tr_f64_to_i32(sim->world.world_surface),
                            max_y - 20, 31165u);
    } else {
        num2 = wu_gen_range(sim, 20, max_y - 20, 31165u);
    }
    y_limit = max_y - 20;
    for (; num2 < y_limit && !wu_active(w, num, num2); num2++)
        ;
    if (!wu_nactive(w, num, num2) || wu_active(w, num, num2 - 1)
        || wu_liq(w, num, num2 - 1) != 0)
        return TR_TICK_OK;
    num3 = 15;
    num3 = tr_f64_to_i32((double)num3 * ((double)max_x / 4200.0));
    num6 = wu_clamp_i32(num - num3, 4, max_x - 4);
    num7 = wu_clamp_i32(num + num3, 4, max_x - 4);
    num8 = wu_clamp_i32(num2 - num3, 4, max_y - 4);
    num9 = wu_clamp_i32(num2 + num3, 4, max_y - 4);
    for (i = num6; i <= num7; i++) {
        for (j = num8; j <= num9; j++) {
            if (tr_tile_sets_main_tile_alch((int32_t)wu_type(w, i, j)))
                num5++;
        }
    }
    if (num5 < num4) {
        landing = wu_type(w, num, num2);
        if (landing == 2 || landing == 109)
            place_alch(sim, num, num2 - 1, 0);
        if (landing == 60)
            place_alch(sim, num, num2 - 1, 1);
        if (landing == 0 || landing == 59)
            place_alch(sim, num, num2 - 1, 2);
        if (landing == 23 || landing == 661 || landing == 25
            || landing == 203 || landing == 199 || landing == 662)
            place_alch(sim, num, num2 - 1, 3);
        if ((landing == 53 || landing == 116)
            && num >= TR_WU_BEACH_DISTANCE
            && num <= max_x - TR_WU_BEACH_DISTANCE)
            place_alch(sim, num, num2 - 1, 4);
        if (landing == 57 || landing == 633)
            place_alch(sim, num, num2 - 1, 5);
        if (landing == 147 || landing == 163 || landing == 164
            || landing == 161 || landing == 200)
            place_alch(sim, num, num2 - 1, 6);
        /* netMode == 2 SendTileSquare skipped. */
    }
    return TR_TICK_OK;
}

/* Player.FindClosest(Position, Width, Height) Player.cs 3342-3363. */
static int32_t find_closest_player(const tr_tick_sim_t *sim, tr_vec2_t pos,
                                   int32_t width, int32_t height)
{
    int32_t result = 0;
    int32_t k;
    float best = -1.0f;
    float cx = pos.x + (float)(width / 2);
    float cy = pos.y + (float)(height / 2);
    for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
        if (sim->players[k].active) {
            result = k;
            break;
        }
    }
    for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
        const tr_tick_player_t *q = &sim->players[k];
        float d;
        if (!q->active || q->dead)
            continue;
        d = fabsf(q->position.x + (float)(q->width / 2) - cx)
            + fabsf(q->position.y + (float)(q->height / 2) - cy);
        if (best == -1.0f || d < best) {
            best = d;
            result = k;
        }
    }
    return result;
}

static int update_world_inner(tr_tick_sim_t *sim)
{
    int wall_dist = 3;
    int rc;
    int32_t skip;
    double world_update_rate;
    double num, num2, num3, num4;
    int check_npc_spawns = 0;
    int32_t spawn_delay;
    int32_t num5, num6;
    int32_t j;
    double t;

    sim->world.world_gen_allowed_to_spread_infections = 1;
    /* StopBiomeSpreadPower unrestored: remains allowed. */

    /* Wiring.UpdateMech Wiring.cs:120. WorldGen.cs:52998. */
    rc = tr_wiring_update_mech(sim);
    if (rc != TR_TICK_OK) return rc;

    rc = tile_entity_update_start_end(sim);
    if (rc != TR_TICK_OK) return rc;

    if (sim->world.npc_lunar_apocalypse_is_up) {
        rc = tr_world_update_lunar_apocalypse(sim);
        if (rc != TR_TICK_OK) return rc;
    }

    if (sim->world.net_mode != 1) {
        sim->world.world_gen_total_d++;
        if (sim->world.world_gen_total_d >= 30) {
            sim->world.world_gen_total_d = 0;
            tprof_begin(TPROF_COUNT_TILES);
            rc = count_tiles(sim, sim->world.world_gen_total_x);
            tprof_end(TPROF_COUNT_TILES);
            if (rc != TR_TICK_OK) return rc;
            sim->world.world_gen_total_x++;
            if (sim->world.world_gen_total_x >= sim->world.max_tiles_x)
                sim->world.world_gen_total_x = 0;
        }
    }

    skip = wu_work_i32(sim, TR_WU_FLD_SKIP_COUNT) + 1;
    if (wu_set_work_i32(sim, TR_WU_FLD_SKIP_COUNT, skip) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "skipCount");
    if (skip > 1) {
        tprof_begin(TPROF_LIQUID);
        /* Oracle arena.liquid = 0: the call is skipped, skipCount still
         * resets (sim->arena_liquid_off, tick_tape / tick_env). */
        if (sim->profile) {
            uint64_t prof_liq_t0 = wu_prof_now_ns();
            rc = sim->arena_liquid_off ? TR_TICK_OK : tr_liquid_update_liquid(sim);
            sim->profile->liquid_update_ns += wu_prof_now_ns() - prof_liq_t0;
        } else {
            rc = sim->arena_liquid_off ? TR_TICK_OK : tr_liquid_update_liquid(sim);
        }
        tprof_end(TPROF_LIQUID);
        if (rc != TR_TICK_OK) return rc;
        if (wu_set_work_i32(sim, TR_WU_FLD_SKIP_COUNT, 0) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "skipCount reset");
    }

    /* WorldGen.GetWorldUpdateRate WorldGen.cs 53138-53145 (inlined above). */
    world_update_rate = get_world_update_rate(sim);
    if (world_update_rate == 0)
        return TR_TICK_OK;

    num = (double)(3e-05f * (float)world_update_rate);
    num2 = (double)(1.5e-05f * (float)world_update_rate);
    num3 = (double)(2.5e-05f * (float)world_update_rate);
    spawn_delay = sim->world.world_gen_spawn_delay + 1;
    if (sim->world.invasion_type > 0 || sim->world.eclipse)
        spawn_delay = 0;
    sim->world.world_gen_spawn_delay = spawn_delay;
    if (spawn_delay >= 20) {
        check_npc_spawns = 1;
        sim->world.world_gen_spawn_delay = 0;
        if (sim->world.world_gen_prioritized_town_npc_type != 37) {
            int32_t n;
            int32_t cap = sim->npc_count;
            if (cap > TR_TICK_SIM_NPC_CAP) cap = TR_TICK_SIM_NPC_CAP;
            for (n = 0; n < 200 && n < cap; n++) {
                if (sim->npcs[n].active && sim->npcs[n].homeless
                    && sim->npcs[n].town_npc && sim->npcs[n].type != 368) {
                    /* ModNPC.TownNPCStayingHomeless is false without mods. */
                    sim->world.world_gen_prioritized_town_npc_type = sim->npcs[n].type;
                    break;
                }
            }
        }
    }

    num4 = (double)(sim->world.max_tiles_x * sim->world.max_tiles_y) * num;
    num5 = 151;
    t = (double)sim->world.max_tiles_x / 4200.0 - 1.0;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    {
        double lerp = (double)num5 + ((double)num5 * 2.8 - (double)num5) * t;
        num6 = tr_f64_to_i32(lerp);
    }
    for (j = 0; (double)j < num4; j++) {
        if (wu_main(sim, num6 * 100, 53055u) == 0) {
            tprof_begin(TPROF_PLANT_ALCH);
            rc = plant_alch(sim);
            tprof_end(TPROF_PLANT_ALCH);
            if (rc != TR_TICK_OK) return rc;
        }
        {
            int32_t i2 = wu_gen_range(sim, 10, sim->world.max_tiles_x - 10, 53058u);
            int32_t j2 = wu_gen_range(sim, 10,
                                      tr_f64_to_i32(sim->world.world_surface) - 1,
                                      53059u);
            tprof_begin(TPROF_OVERGROUND);
            rc = tr_world_update_overground_tile(sim, i2, j2, check_npc_spawns, wall_dist);
            tprof_end(TPROF_OVERGROUND);
            if (rc != TR_TICK_OK) return rc;
        }
    }
    if (sim->world.remix_world) {
        double nloop = (double)(sim->world.max_tiles_x * sim->world.max_tiles_y) * num3;
        for (j = 0; (double)j < nloop; j++) {
            int32_t i3 = wu_gen_range(sim, 10, sim->world.max_tiles_x - 10, 53065u);
            int32_t j3 = wu_gen_range(sim,
                                     tr_f64_to_i32(sim->world.world_surface) - 1,
                                     sim->world.max_tiles_y - 20, 53066u);
            sim->world.world_gen_grow_grass_underground = 1;
            tprof_begin(TPROF_UNDERGROUND);
            rc = tr_world_update_underground_tile(sim, i3, j3, check_npc_spawns, wall_dist);
            tprof_end(TPROF_UNDERGROUND);
            if (rc != TR_TICK_OK) return rc;
            tprof_begin(TPROF_OVERGROUND);
            rc = tr_world_update_overground_tile(sim, i3, j3, check_npc_spawns, wall_dist);
            tprof_end(TPROF_OVERGROUND);
            if (rc != TR_TICK_OK) return rc;
            sim->world.world_gen_grow_grass_underground = 0;
        }
    } else {
        double nloop = (double)(sim->world.max_tiles_x * sim->world.max_tiles_y) * num2;
        for (j = 0; (double)j < nloop; j++) {
            int32_t i4 = wu_gen_range(sim, 10, sim->world.max_tiles_x - 10, 53075u);
            int32_t j4 = wu_gen_range(sim,
                                     tr_f64_to_i32(sim->world.world_surface) - 1,
                                     sim->world.max_tiles_y - 20, 53076u);
            tprof_begin(TPROF_UNDERGROUND);
            rc = tr_world_update_underground_tile(sim, i4, j4, check_npc_spawns, wall_dist);
            tprof_end(TPROF_UNDERGROUND);
            if (rc != TR_TICK_OK) return rc;
        }
    }
    if (sim->world.day_time && !sim->world.remix_world)
        return TR_TICK_OK;
    {
        int32_t m;
        for (m = 0; m < sim->world.world_event_updates; m++) {
            double n7 = (double)sim->world.max_tiles_x / 4200.0;
            int32_t num9, num10, num11, slot;
            float num14, num15, num16;
            tr_collision_ctx_t ctx;
            tr_vec2_t pos;
            int solid;
            n7 *= (double)sim->starfall_boost;
            if (!((double)wu_main(sim, 8000, 53090u) < 10.0 * n7))
                continue;
            /* WorldGen.cs 53093-53122: falling star spawner projectile 720. */
            num9 = (wu_main(sim, sim->world.max_tiles_x - 50, 53094u) + 100) * 16;
            num10 = wu_main(sim, (int32_t)((double)sim->world.max_tiles_y * 0.05), 53096u) * 16;
            pos.x = (float)num9;
            pos.y = (float)num10;
            num11 = -1;
            /* WorldGen.cs 53099-53107: in expert mode one star in 15 aims
             * at the closest surface player that is not AFK. */
            if (tr_main_expert_mode(sim) && wu_main(sim, 15, 53100u) == 0) {
                int32_t num12 = find_closest_player(sim, pos, 1, 1);
                const tr_tick_player_t *pl = &sim->players[num12];
                if ((double)pl->position.y < sim->world.world_surface * 16.0
                    && pl->afk_counter < 3600) {
                    int32_t num13 = wu_main_range(sim, 1, 640, 53103u);
                    pos.x = pl->position.x
                        + (float)wu_main_range(sim, -num13, num13 + 1, 53103u);
                    num11 = num12;
                }
            }
            memset(&ctx, 0, sizeof(ctx));
            ctx.world = &sim->ck->world;
            ctx.max_tiles_x = sim->world.max_tiles_x;
            ctx.max_tiles_y = sim->world.max_tiles_y;
            solid = tr_collision_solid_collision(&ctx, pos, 16, 16);
            if (solid < 0)
                return WU_UNIMP(sim, 53109, "falling star SolidCollision");
            if (solid)
                continue;
            num14 = (float)wu_main_range(sim, -100, 101, 53110u);
            num15 = (float)(wu_main(sim, 200, 53111u) + 100);
            num16 = (float)sqrt((double)(num14 * num14 + num15 * num15));
            num16 = 12.0f / num16;
            num14 *= num16;
            num15 *= num16;
            rc = tr_projectile_new(sim, pos.x, pos.y, num14, num15, 720, 0, 0.0f,
                                   sim->world.my_player, 0.0f, (float)num11, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_world_update_world(tr_tick_sim_t *sim)
{
    int rc;
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "world phase has no sim");
    /* TerraRL_Headless is not the tick identity (D2 is dedServ). */
    if (sim->world.world_gen_gen)
        return TR_TICK_OK;
    /* Bind dirty chunks before Liquid.UpdateLiquid. Attach lazily on first
     * SquareTileFrame so the checkpoint queue is copied after that settle. */
    tr_tick_dirty_bind(sim);
    rc = update_world_inner(sim);
    tr_tick_wg_detach(sim);
    tr_tick_dirty_unbind();
    return rc;
}

int tr_tick_phase_world(tr_tick_sim_t *sim)
{
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "world phase has no sim");
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    return tr_world_update_world(sim);
}

/* Main.UpdateInvasion / UpdateInvasion_Inner Main.cs:55853-55930.
 * SystemLoader.Pre/PostUpdateInvasions are empty with no mods.
 * InvasionWarning is NewText + PlaySound: chatMonitor is unbound
 * presentation, and TML SoundEngine.PlaySound is a no-op on dedServ. */
int tr_tick_phase_invasion(tr_tick_sim_t *sim)
{
    double num;
    int rc;

    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "invasion phase has no sim");
    /* LuminiteTickPhases.InvokeInvasion: client skips. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (sim->world.invasion_type <= 0)
        return TR_TICK_OK;

    if (sim->world.invasion_size <= 0) {
        if (sim->world.invasion_type == 1) {
            /* NPC.SetEventFlagCleared(ref NPC.downedGoblins, 0)
             * NPC.cs:60087. gameEventId 0 takes the default lantern arm
             * NPC.cs:60098. netMode==2 SendData and
             * AchievementsHelper.NotifyProgressionEvent are presentation. */
            if (!sim->world.npc_downed_goblins)
                sim->world.lantern_night_next_night_is_lantern_night = 1;
            sim->world.npc_downed_goblins = 1;
        } else if (sim->world.invasion_type == 2
                   || sim->world.invasion_type == 3
                   || sim->world.invasion_type == 4) {
            rc = tr_tick_invasion_apply_size_zero_flag(sim);
            if (rc != TR_TICK_OK) return rc;
        }
        sim->world.invasion_type = 0;
        sim->world.invasion_delay = 0;
    }

    if (sim->world.invasion_x == (double)sim->world.spawn_tile_x)
        return TR_TICK_OK;

    num = sim->world.desired_world_events_update_rate;
    if (num < 0.0)
        num = 0.0;

    if (sim->world.invasion_x > (double)sim->world.spawn_tile_x) {
        sim->world.invasion_x -= num;
        if (sim->world.invasion_x <= (double)sim->world.spawn_tile_x)
            sim->world.invasion_x = (double)sim->world.spawn_tile_x;
        else if (num > 0.0f)
            sim->world.invasion_warn--;
    } else if (sim->world.invasion_x < (double)sim->world.spawn_tile_x) {
        sim->world.invasion_x += num;
        if (sim->world.invasion_x >= (double)sim->world.spawn_tile_x)
            sim->world.invasion_x = (double)sim->world.spawn_tile_x;
        else if (num > 0.0f)
            sim->world.invasion_warn--;
    }

    if (sim->world.invasion_warn <= 0)
        sim->world.invasion_warn = 3600;
    return TR_TICK_OK;
}

/* libhellstone packs src/world sources without tick_sim. The strong
 * definition in tick_sim.c / tick_worldgen.c wins when the tick driver
 * is linked. */
__attribute__((weak)) int tr_tick_sim_fail(tr_tick_sim_t *sim, int code,
                                           const char *fmt, ...)
{
    va_list ap;
    if (sim && sim->err[0] == 0 && fmt) {
        va_start(ap, fmt);
        vsnprintf(sim->err, sizeof(sim->err), fmt, ap);
        va_end(ap);
    }
    return code;
}

__attribute__((weak)) void tr_tick_dirty_bind(tr_tick_sim_t *sim)
{
    (void)sim;
}

__attribute__((weak)) void tr_tick_dirty_unbind(void)
{
}

__attribute__((weak)) void tr_tick_dirty_xy(int32_t x, int32_t y)
{
    (void)x;
    (void)y;
}

__attribute__((weak)) void tr_tick_wg_detach(tr_tick_sim_t *sim)
{
    (void)sim;
}

static int tick_wg_unlinked(tr_tick_sim_t *sim)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED tick worldgen adapter not linked");
}

__attribute__((weak)) int tr_tick_wg_attach(tr_tick_sim_t *sim)
{
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) tr_tick_sim_t *tr_tick_wg_current(void)
{
    return NULL;
}

__attribute__((weak)) int tr_projectile_new(tr_tick_sim_t *sim, float x, float y,
                                            float vx, float vy, int32_t type,
                                            int32_t damage, float knock_back,
                                            int32_t owner, float ai0, float ai1,
                                            float ai2, int32_t *out_slot)
{
    (void)x;
    (void)y;
    (void)vx;
    (void)vy;
    (void)type;
    (void)damage;
    (void)knock_back;
    (void)owner;
    (void)ai0;
    (void)ai1;
    (void)ai2;
    (void)out_slot;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_square_tile_frame(tr_tick_sim_t *sim,
                                                    int32_t i, int32_t j)
{
    (void)i;
    (void)j;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_square_tile_frame_reset(tr_tick_sim_t *sim,
                                                          int32_t i, int32_t j,
                                                          int reset_frame)
{
    (void)i;
    (void)j;
    (void)reset_frame;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_tile_frame(tr_tick_sim_t *sim, int32_t i,
                                             int32_t j)
{
    (void)i;
    (void)j;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_wg_is_attached(const tr_tick_sim_t *sim)
{
    (void)sim;
    return 0;
}


__attribute__((weak)) int tr_tick_tile_frame_ex(tr_tick_sim_t *sim, int32_t i,
                                                int32_t j, int reset_frame)
{
    (void)i;
    (void)j;
    (void)reset_frame;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_wall_frame(tr_tick_sim_t *sim, int32_t i,
                                             int32_t j, int reset_frame)
{
    (void)i;
    (void)j;
    (void)reset_frame;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_square_wall_frame(tr_tick_sim_t *sim,
                                                    int32_t i, int32_t j)
{
    (void)i;
    (void)j;
    return tick_wg_unlinked(sim);
}


__attribute__((weak)) int tr_tick_kill_tile_noitem(tr_tick_sim_t *sim,
                                                   int32_t x, int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_kill_tile(tr_tick_sim_t *sim, int32_t x,
                                            int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_place_jungle_plant(tr_tick_sim_t *sim,
                                                     int32_t x2, int32_t y2,
                                                     uint16_t type,
                                                     int32_t style_x,
                                                     int32_t style_y)
{
    (void)x2;
    (void)y2;
    (void)type;
    (void)style_x;
    (void)style_y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_plant_dye(tr_tick_sim_t *sim, int32_t i,
                                            int32_t j, int exotic)
{
    (void)i;
    (void)j;
    (void)exotic;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_place_tile_result(tr_tick_sim_t *sim, int32_t i,
                                                    int32_t j, int32_t type,
                                                    int mute, int forced,
                                                    int32_t plr, int32_t style,
                                                    int *placed)
{
    (void)i;
    (void)j;
    (void)type;
    (void)mute;
    (void)forced;
    (void)plr;
    (void)style;
    if (placed)
        *placed = 0;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_place_tile(tr_tick_sim_t *sim, int32_t i,
                                             int32_t j, int32_t type,
                                             int mute, int forced,
                                             int32_t plr, int32_t style)
{
    (void)i;
    (void)j;
    (void)type;
    (void)mute;
    (void)forced;
    (void)plr;
    (void)style;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_place_oasis_plant(tr_tick_sim_t *sim,
                                                    int32_t x, int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_plant_sea_oat(tr_tick_sim_t *sim, int32_t x,
                                                int32_t y, int *planted)
{
    (void)x;
    (void)y;
    if (planted)
        *planted = 0;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_check_sea_oat(tr_tick_sim_t *sim, int32_t x,
                                                int32_t y, int *ok)
{
    (void)x;
    (void)y;
    if (ok)
        *ok = 0;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_grow_sea_oat(tr_tick_sim_t *sim, int32_t x,
                                               int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_place_tight(tr_tick_sim_t *sim, int32_t x,
                                              int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_place_bamboo(tr_tick_sim_t *sim, int32_t x,
                                               int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_grow_palm_tree(tr_tick_sim_t *sim, int32_t x,
                                                 int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_try_growing_tree_by_type(tr_tick_sim_t *sim,
                                                           int32_t tree_tile_type,
                                                           int32_t x, int32_t y)
{
    (void)tree_tile_type;
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

/* Defined in tick_worldgen.c; weak for test binaries without it. */
__attribute__((weak)) int tr_tick_tree_grow_fx_check(tr_tick_sim_t *sim, int32_t x,
                                                     int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_grow_tree(tr_tick_sim_t *sim, int32_t x,
                                            int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_place_cat_tail(tr_tick_sim_t *sim, int32_t x,
                                                 int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_check_cat_tail(tr_tick_sim_t *sim, int32_t x,
                                                 int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_grow_cat_tail(tr_tick_sim_t *sim, int32_t x,
                                                int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_grow_check_seaweed(tr_tick_sim_t *sim,
                                                     int32_t x, int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_check_lily_pad(tr_tick_sim_t *sim, int32_t x,
                                                 int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_check_alch(tr_tick_sim_t *sim, int32_t x,
                                             int32_t y)
{
    (void)x;
    (void)y;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_worldgen_convert_flags(tr_tick_sim_t *sim,
                                                         int32_t i, int32_t j,
                                                         int32_t conversion_type,
                                                         int32_t size,
                                                         int tiles, int walls)
{
    (void)i;
    (void)j;
    (void)conversion_type;
    (void)size;
    (void)tiles;
    (void)walls;
    return tick_wg_unlinked(sim);
}

__attribute__((weak)) int tr_tick_worldgen_convert_parts(tr_tick_sim_t *sim,
                                                         int32_t i, int32_t j,
                                                         int32_t conversion_type,
                                                         int32_t size,
                                                         int tiles, int walls)
{
    return tr_tick_worldgen_convert_flags(sim, i, j, conversion_type, size,
                                          tiles, walls);
}

__attribute__((weak)) int tr_tick_worldgen_convert(tr_tick_sim_t *sim, int32_t i,
                                                   int32_t j,
                                                   int32_t conversion_type,
                                                   int32_t size)
{
    (void)i;
    (void)j;
    (void)conversion_type;
    (void)size;
    return tick_wg_unlinked(sim);
}

/* libhellstone packs src/world sources without moon_lord_countdown.c.
 * The strong definition wins when the tick driver is linked. */
__attribute__((weak)) int tr_world_update_lunar_apocalypse(tr_tick_sim_t *sim)
{
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!sim->world.npc_lunar_apocalypse_is_up)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED UpdateLunarApocalypse WorldGen.cs:64987");
}
