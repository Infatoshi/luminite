#define _POSIX_C_SOURCE 200809L /* clock_gettime */

#include "terraria/world/game_mode.h"
#include "terraria/world/update_world.h"
#include "terraria/tables/projectile_defaults.h"
#include "terraria/collision_tile.h"
#include "terraria/tick_sim.h"
#include "terraria/world/dust_update.h"
#include <stdlib.h>
#include "terraria/item/item.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "tick_sim_bind.inc"

void *tr_tick_sim_pool(tr_tick_sim_t *sim, int id, size_t size)
{
    if (!sim || id < 0 || id >= TR_TICK_SIM_POOL_IDS || size == 0)
        return NULL;
    if (sim->pool_ptr[id])
        return sim->pool_size[id] == size ? sim->pool_ptr[id] : NULL;
    if (sim->pool_arena) {
        /* Carve the block from the sim's arena (64-byte aligned, zeroed). */
        tr_ck_arena_t *a = sim->pool_arena;
        uintptr_t start = (uintptr_t)a->base + a->used;
        size_t pad = (size_t)((64u - (start & 63u)) & 63u);
        if (a->used > a->cap || pad > a->cap - a->used || size > a->cap - a->used - pad)
            return NULL;
        sim->pool_ptr[id] = a->base + a->used + pad;
        a->used += pad + size;
        if (a->used > a->high)
            a->high = a->used;
        memset(sim->pool_ptr[id], 0, size);
    } else {
        sim->pool_ptr[id] = calloc(1, size);
    }
    if (!sim->pool_ptr[id])
        return NULL;
    sim->pool_size[id] = size;
    return sim->pool_ptr[id];
}

void *tr_tick_sim_pool_grow(tr_tick_sim_t *sim, int id, size_t min_size)
{
    void *p;
    size_t old_size;
    if (!sim || id < 0 || id >= TR_TICK_SIM_POOL_IDS || min_size == 0)
        return NULL;
    old_size = sim->pool_ptr[id] ? sim->pool_size[id] : 0;
    if (sim->pool_ptr[id] && old_size >= min_size)
        return sim->pool_ptr[id];
    if (sim->pool_arena) {
        tr_ck_arena_t *a = sim->pool_arena;
        uintptr_t start = (uintptr_t)a->base + a->used;
        size_t pad = (size_t)((64u - (start & 63u)) & 63u);
        if (a->used > a->cap || pad > a->cap - a->used || min_size > a->cap - a->used - pad)
            return NULL;
        p = a->base + a->used + pad;
        a->used += pad + min_size;
        if (a->used > a->high)
            a->high = a->used;
        if (sim->pool_ptr[id] && old_size > 0)
            memcpy(p, sim->pool_ptr[id], old_size);
        memset((uint8_t *)p + old_size, 0, min_size - old_size);
    } else {
        p = realloc(sim->pool_ptr[id], min_size);
        if (!p)
            return NULL;
        memset((uint8_t *)p + old_size, 0, min_size - old_size);
    }
    sim->pool_ptr[id] = p;
    sim->pool_size[id] = min_size;
    return p;
}

void tr_tick_sim_free_pools(tr_tick_sim_t *sim)
{
    int i;
    if (!sim)
        return;
    for (i = 0; i < TR_TICK_SIM_POOL_IDS; i++) {
        if (!sim->pool_arena)
            free(sim->pool_ptr[i]);
        sim->pool_ptr[i] = NULL;
        sim->pool_size[i] = 0;
    }
}

void tr_tick_sim_init(tr_tick_sim_t *sim)
{
    if (!sim) return;
    memset(sim, 0, sizeof(*sim));
    tr_rng_stream_init(&sim->main_rand, TR_RNG_STREAM_MAIN);
    tr_rng_stream_init(&sim->gen_rand, TR_RNG_STREAM_GEN);
    sim->starfall_boost = 1.0f;
    /* -1 = no probe.gamemode override; 0 is a real mode (normal). */
    sim->game_mode_override = -1;
}

int tr_tick_sim_fail(tr_tick_sim_t *sim, int code, const char *fmt, ...)
{
    if (sim && sim->err[0] == 0 && fmt) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(sim->err, sizeof(sim->err), fmt, ap);
        va_end(ap);
    }
    return code;
}

int32_t tr_tick_sim_world_bound(void) { return TR_TICK_SIM_WORLD_BOUND; }
int32_t tr_tick_sim_world_unbound(void) { return TR_TICK_SIM_WORLD_UNBOUND; }
int32_t tr_tick_sim_player_bound(void) { return TR_TICK_SIM_PLAYER_BOUND; }
int32_t tr_tick_sim_player_unbound(void) { return TR_TICK_SIM_PLAYER_UNBOUND; }
int32_t tr_tick_sim_npc_bound(void) { return TR_TICK_SIM_NPC_BOUND; }
int32_t tr_tick_sim_npc_unbound(void) { return TR_TICK_SIM_NPC_UNBOUND; }
int32_t tr_tick_sim_projectile_bound(void) { return TR_TICK_SIM_PROJECTILE_BOUND; }
int32_t tr_tick_sim_projectile_unbound(void) { return TR_TICK_SIM_PROJECTILE_UNBOUND; }
int32_t tr_tick_sim_item_bound(void) { return TR_TICK_SIM_ITEM_BOUND; }
int32_t tr_tick_sim_item_unbound(void) { return TR_TICK_SIM_ITEM_UNBOUND; }
int32_t tr_tick_sim_unbound_count(void) { return k_tick_sim_unbound_count; }

static tr_ck_field_t *find_field_mut(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name) return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static tr_ck_value_t *obj_field_mut(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name) return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

/* Nested object field, or ExtraJumpState-style value array at row->count.
 * sub may be dotted (sitting.details.IsAToilet). */
static tr_ck_value_t *bind_leaf(tr_ck_value_t *root, const tr_tick_sim_bind_row_t *row)
{
    tr_ck_value_t *v = root;
    const char *p;
    char name[128];
    size_t n;

    if (!root || !row) return NULL;
    if (!row->sub) return v;
    if (v->kind == TR_CK_KIND_NULL) return NULL;
    if (v->kind == TR_CK_KIND_ARRAY) {
        if (row->count >= (uint32_t)v->n) return NULL;
        v = &v->u.seq.items[row->count];
        if (v->kind == TR_CK_KIND_NULL) return NULL;
    }
    p = row->sub;
    while (p && *p) {
        const char *dot = strchr(p, '.');
        if (dot)
            n = (size_t)(dot - p);
        else
            n = strlen(p);
        if (n == 0 || n >= sizeof(name))
            return NULL;
        memcpy(name, p, n);
        name[n] = 0;
        if (v->kind == TR_CK_KIND_NULL)
            return NULL;
        v = obj_field_mut(v, name);
        if (!v)
            return NULL;
        if (!dot)
            break;
        p = dot + 1;
    }
    return v;
}

static int store_urand(tr_ck_value_t *v, const tr_unified_random_t *u)
{
    int32_t i;
    int got_seed = 0, got_i = 0, got_p = 0;
    if (!v || v->kind != TR_CK_KIND_OBJECT || !u) return -1;
    for (i = 0; i < v->n; i++) {
        const char *name = v->u.object.names[i];
        tr_ck_value_t *f = &v->u.object.fields[i];
        if (!name) continue;
        if (strcmp(name, "SeedArray") == 0) {
            int32_t k;
            if (f->kind != TR_CK_KIND_ARRAY || f->n != 56) return -1;
            for (k = 0; k < 56; k++) {
                if (f->u.seq.items[k].kind != TR_CK_KIND_I32) return -1;
                f->u.seq.items[k].u.i32 = u->r.seed_array[k];
            }
            got_seed = 1;
        } else if (strcmp(name, "inext") == 0) {
            if (f->kind != TR_CK_KIND_I32) return -1;
            f->u.i32 = u->r.inext;
            got_i = 1;
        } else if (strcmp(name, "inextp") == 0) {
            if (f->kind != TR_CK_KIND_I32) return -1;
            f->u.i32 = u->r.inextp;
            got_p = 1;
        }
    }
    if (!got_seed || !got_i || !got_p) return -1;
    return 0;
}

static int intern_str(tr_tick_sim_t *sim, const char *ptr, int32_t len, int32_t *out)
{
    int32_t i;
    if (!sim || !out) return -1;
    if (len < 0) len = 0;
    /* Interned strings are read-only, so an equal entry is reused: a long
     * tape re-interns the same texts (empty npcChatText on every death,
     * Player.cs:14623) and would otherwise exhaust the table. */
    for (i = sim->str_n - 1; i >= 0; i--) {
        if (sim->str_len[i] == len
            && (len == 0 || (ptr && memcmp(sim->str_buf + sim->str_off[i], ptr, (size_t)len) == 0))) {
            *out = i;
            return 0;
        }
    }
    if (sim->str_n >= TR_TICK_SIM_STR_CAP) return -1;
    if (len > 0 && (size_t)sim->str_used + (size_t)len > (size_t)TR_TICK_SIM_STR_BYTES)
        return -1;
    sim->str_off[sim->str_n] = sim->str_used;
    sim->str_len[sim->str_n] = len;
    if (len > 0 && ptr)
        memcpy(sim->str_buf + sim->str_used, ptr, (size_t)len);
    sim->str_used += len;
    *out = sim->str_n;
    sim->str_n++;
    return 0;
}

int tr_tick_sim_intern(tr_tick_sim_t *sim, const char *ptr, int32_t len, int32_t *out)
{
    return intern_str(sim, ptr, len, out);
}

static uint64_t pack_fp_step(uint64_t h, uint64_t w)
{
    h ^= w;
    h = (h << 29) | (h >> 35);
    return h * 0x9e3779b97f4a7c15ull;
}

/* Change fingerprint of one entity slot (players are about 70 KB each and
 * statelog stores every tick). Four 64-bit lanes; each step is a
 * bijection of the lane state for a fixed word, so a change confined to
 * one word always changes the result. Only ever compared with itself. */
static uint64_t pack_fp64(const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    uint64_t h0 = 14695981039346656037ull;
    uint64_t h1 = 0x243f6a8885a308d3ull;
    uint64_t h2 = 0x13198a2e03707344ull;
    uint64_t h3 = 0xa4093822299f31d0ull;
    uint64_t w[4];
    size_t i = 0;
    for (; i + 32 <= n; i += 32) {
        memcpy(w, b + i, 32);
        h0 = pack_fp_step(h0, w[0]);
        h1 = pack_fp_step(h1, w[1]);
        h2 = pack_fp_step(h2, w[2]);
        h3 = pack_fp_step(h3, w[3]);
    }
    for (; i < n; i++)
        h0 = pack_fp_step(h0, b[i]);
    return h0 ^ ((h1 << 17) | (h1 >> 47)) ^ ((h2 << 31) | (h2 >> 33)) ^ ((h3 << 47) | (h3 >> 17));
}

static void pack_fp_fill(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n; i++)
        sim->pack_fp_player[i] = pack_fp64(&sim->players[i], sizeof(sim->players[i]));
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++)
        sim->pack_fp_npc[i] = pack_fp64(&sim->npcs[i], sizeof(sim->npcs[i]));
    n = sim->projectile_count;
    if (n > TR_TICK_SIM_PROJECTILE_CAP) n = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < n; i++)
        sim->pack_fp_proj[i] = pack_fp64(&sim->projectiles[i], sizeof(sim->projectiles[i]));
    n = sim->item_count;
    if (n > TR_TICK_SIM_ITEM_CAP) n = TR_TICK_SIM_ITEM_CAP;
    for (i = 0; i < n; i++)
        sim->pack_fp_item[i] = pack_fp64(&sim->items[i], sizeof(sim->items[i]));
    sim->pack_fp_ready = 1;
}

enum { PACK_FP_ALL = TR_TICK_SIM_PLAYER_CAP + TR_TICK_SIM_NPC_CAP
                    + TR_TICK_SIM_PROJECTILE_CAP + TR_TICK_SIM_ITEM_CAP };

/* Slot fingerprints for pack_fp_mark: index i over players, then npcs,
 * projectiles and items; task t covers [start[t], start[t + 1]). */
typedef struct {
    const tr_tick_sim_t *sim;
    const uint8_t *player_tree_edited;
    int32_t n[4];
    uint64_t *out;
    int32_t start[PACK_FP_ALL + 1];
} pack_fp_job_t;

static void pack_fp_slot(const pack_fp_job_t *job, int32_t i)
{
    const tr_tick_sim_t *sim = job->sim;
    int32_t k = i;
    if (k < job->n[0]) {
        job->out[i] = pack_fp64(&sim->players[k], sizeof(sim->players[k]));
        return;
    }
    k -= job->n[0];
    if (k < job->n[1]) {
        job->out[i] = pack_fp64(&sim->npcs[k], sizeof(sim->npcs[k]));
        return;
    }
    k -= job->n[1];
    if (k < job->n[2]) {
        job->out[i] = pack_fp64(&sim->projectiles[k], sizeof(sim->projectiles[k]));
        return;
    }
    k -= job->n[2];
    job->out[i] = pack_fp64(&sim->items[k], sizeof(sim->items[k]));
}

static void pack_fp_task(void *arg, int32_t t)
{
    const pack_fp_job_t *job = (const pack_fp_job_t *)arg;
    int32_t i;
    for (i = job->start[t]; i < job->start[t + 1]; i++)
        pack_fp_slot(job, i);
}

static void pack_fp_mark(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck)
{
    uint64_t fp[PACK_FP_ALL];
    pack_fp_job_t job;
    int32_t ntask = 0;
    int32_t i;
    int32_t n;
    int32_t at;
    int32_t total;
    if (!ck)
        return;
    memset(ck->player_slot_dirty, 0, sizeof(ck->player_slot_dirty));
    memset(ck->npc_slot_dirty, 0, sizeof(ck->npc_slot_dirty));
    memset(ck->proj_slot_dirty, 0, sizeof(ck->proj_slot_dirty));
    memset(ck->item_slot_dirty, 0, sizeof(ck->item_slot_dirty));
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    if (n > (int32_t)sizeof(ck->player_slot_dirty)) n = (int32_t)sizeof(ck->player_slot_dirty);
    job.n[0] = n < 0 ? 0 : n;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > (int32_t)sizeof(ck->npc_slot_dirty)) n = (int32_t)sizeof(ck->npc_slot_dirty);
    job.n[1] = n < 0 ? 0 : n;
    n = sim->projectile_count;
    if (n > TR_TICK_SIM_PROJECTILE_CAP) n = TR_TICK_SIM_PROJECTILE_CAP;
    if (n > (int32_t)sizeof(ck->proj_slot_dirty)) n = (int32_t)sizeof(ck->proj_slot_dirty);
    job.n[2] = n < 0 ? 0 : n;
    n = sim->item_count;
    if (n > TR_TICK_SIM_ITEM_CAP) n = TR_TICK_SIM_ITEM_CAP;
    if (n > (int32_t)sizeof(ck->item_slot_dirty)) n = (int32_t)sizeof(ck->item_slot_dirty);
    job.n[3] = n < 0 ? 0 : n;
    job.sim = sim;
    job.player_tree_edited = ck->player_tree_edited;
    job.out = fp;
    total = job.n[0] + job.n[1] + job.n[2] + job.n[3];
    /* One task per player (70 KB each), 32 slots per task otherwise. */
    for (i = 0; i < total; i += i < job.n[0] ? 1 : 32)
        job.start[ntask++] = i;
    job.start[ntask] = total;
    if (sim->par_for)
        sim->par_for(sim->par_ud, ntask, pack_fp_task, &job);
    else
        for (i = 0; i < total; i++)
            pack_fp_slot(&job, i);
    at = 0;
    for (i = 0; i < job.n[0]; i++) {
        /* Every slot whose fingerprint moved is dirty: an inactive slot's
         * tree does not always encode back to its retained raw bytes (it
         * does on am-103/am-1006/xs-wb1 but not arena-walk-a, where the
         * skipped re-encode left stale pack bytes), so the delta must be
         * able to mark it again. Pending lazy slots are cheap anyway:
         * collections_splice_pool keeps their raw bytes without a tree. */
        if (!sim->pack_fp_ready || sim->pack_fp_player[i] != fp[at + i])
            ck->player_slot_dirty[i] = 1;
        sim->pack_fp_player[i] = fp[at + i];
    }
    at += job.n[0];
    for (i = 0; i < job.n[1]; i++) {
        if (!sim->pack_fp_ready || sim->pack_fp_npc[i] != fp[at + i])
            ck->npc_slot_dirty[i] = 1;
        sim->pack_fp_npc[i] = fp[at + i];
    }
    at += job.n[1];
    for (i = 0; i < job.n[2]; i++) {
        if (!sim->pack_fp_ready || sim->pack_fp_proj[i] != fp[at + i])
            ck->proj_slot_dirty[i] = 1;
        sim->pack_fp_proj[i] = fp[at + i];
    }
    at += job.n[2];
    for (i = 0; i < job.n[3]; i++) {
        if (!sim->pack_fp_ready || sim->pack_fp_item[i] != fp[at + i])
            ck->item_slot_dirty[i] = 1;
        sim->pack_fp_item[i] = fp[at + i];
    }
    sim->pack_fp_ready = 1;
}

static int scalar_in(void *dst, const tr_ck_value_t *v, uint8_t kind, tr_tick_sim_t *sim)
{
    if (!dst || !v) return -1;
    if (v->kind == TR_CK_KIND_NULL) {
        if (kind == TSB_STRING) {
            *(int32_t *)dst = -1;
            return 0;
        }
        return 0;
    }
    switch (kind) {
    case TSB_BOOL:
        if (v->kind != TR_CK_KIND_BOOL) return -1;
        *(uint8_t *)dst = v->b ? 1u : 0u;
        return 0;
    case TSB_I8:
        if (v->kind != TR_CK_KIND_I8) return -1;
        *(int8_t *)dst = v->i8v;
        return 0;
    case TSB_U8:
        if (v->kind != TR_CK_KIND_U8) return -1;
        *(uint8_t *)dst = v->u8v;
        return 0;
    case TSB_I16:
        if (v->kind != TR_CK_KIND_I16) return -1;
        *(int16_t *)dst = v->u.i16;
        return 0;
    case TSB_U16:
        if (v->kind != TR_CK_KIND_U16) return -1;
        *(uint16_t *)dst = v->u.u16;
        return 0;
    case TSB_I32:
        if (v->kind != TR_CK_KIND_I32) return -1;
        *(int32_t *)dst = v->u.i32;
        return 0;
    case TSB_U32:
        if (v->kind != TR_CK_KIND_U32) return -1;
        *(uint32_t *)dst = v->u.u32;
        return 0;
    case TSB_I64:
        if (v->kind != TR_CK_KIND_I64) return -1;
        *(int64_t *)dst = v->u.i64;
        return 0;
    case TSB_U64:
        if (v->kind != TR_CK_KIND_U64) return -1;
        *(uint64_t *)dst = v->u.u64;
        return 0;
    case TSB_F32:
        if (v->kind != TR_CK_KIND_F32) return -1;
        memcpy(dst, &v->u.f32, 4);
        return 0;
    case TSB_F64:
        if (v->kind != TR_CK_KIND_F64) return -1;
        memcpy(dst, &v->u.f64, 8);
        return 0;
    case TSB_ENUM:
        if (v->kind != TR_CK_KIND_ENUM) return -1;
        *(int32_t *)dst = v->u.enumv.raw;
        return 0;
    case TSB_STRING:
        if (v->kind != TR_CK_KIND_STRING) return -1;
        return intern_str(sim, v->u.str.ptr, v->u.str.len, (int32_t *)dst);
    case TSB_POINT:
        if (v->kind != TR_CK_KIND_POINT) return -1;
        ((tr_tick_point_t *)dst)->x = v->u.point.x;
        ((tr_tick_point_t *)dst)->y = v->u.point.y;
        return 0;
    case TSB_POINT16:
        if (v->kind != TR_CK_KIND_POINT16) return -1;
        ((tr_tick_point16_t *)dst)->x = v->u.point16.x;
        ((tr_tick_point16_t *)dst)->y = v->u.point16.y;
        return 0;
    case TSB_RECT:
        if (v->kind != TR_CK_KIND_RECT) return -1;
        ((tr_tick_rect_t *)dst)->x = v->u.rect.x;
        ((tr_tick_rect_t *)dst)->y = v->u.rect.y;
        ((tr_tick_rect_t *)dst)->w = v->u.rect.w;
        ((tr_tick_rect_t *)dst)->h = v->u.rect.h;
        return 0;
    case TSB_VEC2:
        if (v->kind != TR_CK_KIND_VEC2) return -1;
        memcpy(&((tr_tick_vec2_t *)dst)->x, &v->u.vec2.x, 4);
        memcpy(&((tr_tick_vec2_t *)dst)->y, &v->u.vec2.y, 4);
        return 0;
    case TSB_VEC2D:
        if (v->kind != TR_CK_KIND_VEC2D) return -1;
        memcpy(&((tr_tick_vec2d_t *)dst)->x, &v->u.vec2d.x, 8);
        memcpy(&((tr_tick_vec2d_t *)dst)->y, &v->u.vec2d.y, 8);
        return 0;
    case TSB_COLOR:
        if (v->kind != TR_CK_KIND_COLOR) return -1;
        ((tr_tick_color_t *)dst)->r = v->u.color.r;
        ((tr_tick_color_t *)dst)->g = v->u.color.g;
        ((tr_tick_color_t *)dst)->b = v->u.color.b;
        ((tr_tick_color_t *)dst)->a = v->u.color.a;
        return 0;
    case TSB_GUID:
        if (v->kind != TR_CK_KIND_GUID) return -1;
        memcpy(((tr_tick_guid_t *)dst)->b, v->u.guid, 16);
        return 0;
    case TSB_DATETIME:
        if (v->kind != TR_CK_KIND_DATETIME) return -1;
        ((tr_tick_datetime_t *)dst)->ticks = v->u.datetime.ticks;
        ((tr_tick_datetime_t *)dst)->kind = v->u.datetime.kind;
        return 0;
    case TSB_SLOT:
        if (v->kind != 30) return -1;
        ((tr_tick_slot_t *)dst)->pool = v->u8v;
        ((tr_tick_slot_t *)dst)->slot = v->u.i32;
        return 0;
    default:
        return -1;
    }
}

static size_t elem_stride(uint8_t kind)
{
    switch (kind) {
    case TSB_BOOL:
    case TSB_I8:
    case TSB_U8:
        return 1;
    case TSB_I16:
    case TSB_U16:
        return 2;
    case TSB_I32:
    case TSB_U32:
    case TSB_F32:
    case TSB_ENUM:
    case TSB_STRING:
        return 4;
    case TSB_I64:
    case TSB_U64:
    case TSB_F64:
    case TSB_POINT:
    case TSB_VEC2:
        return 8;
    case TSB_POINT16:
        return 4;
    case TSB_RECT:
    case TSB_VEC2D:
    case TSB_GUID:
        return 16;
    case TSB_COLOR:
        return 4;
    case TSB_DATETIME:
        return sizeof(tr_tick_datetime_t);
    case TSB_SLOT:
        return sizeof(tr_tick_slot_t);
    default:
        return 0;
    }
}

static int array_out(tr_ck_value_t *v, const void *src, uint8_t elem_kind, uint32_t cap, const tr_tick_sim_t *sim);
static int scalar_out(tr_ck_value_t *v, const void *src, uint8_t kind, const tr_tick_sim_t *sim);

static int array_in(void *dst, const tr_ck_value_t *v, uint8_t elem_kind, uint32_t cap, tr_tick_sim_t *sim)
{
    uint32_t i;
    uint32_t n;
    size_t stride;
    if (!dst || !v) return -1;
    if (v->kind == TR_CK_KIND_NULL) return 0;
    if (v->kind != TR_CK_KIND_ARRAY) return -1;
    if (v->n < 0) return -1;
    /* TrailCacheLength can exceed the harvested bind cap (oldPos 10). Copy
     * the prefix; extra elements stay in the checkpoint tree. array_out
     * already truncates the same way. */
    n = (uint32_t)v->n;
    if (n > cap)
        n = cap;
    stride = elem_stride(elem_kind);
    if (stride == 0) return -1;
    for (i = 0; i < n; i++) {
        if (scalar_in((char *)dst + i * stride, &v->u.seq.items[i], elem_kind, sim) != 0)
            return -1;
    }
    return 0;
}

static const tr_tick_sim_bind_row_t *object_array_rows(uint8_t elem_kind, int *nrow)
{
    if (!nrow)
        return NULL;
    if (elem_kind == TSB_SEC_ITEM) {
        *nrow = k_tick_sim_item_bind_count;
        return k_tick_sim_item_bind;
    }
    *nrow = 0;
    return NULL;
}

static size_t object_array_stride(uint8_t elem_kind)
{
    if (elem_kind == TSB_SEC_ITEM)
        return sizeof(tr_tick_item_t);
    return 0;
}

static int object_fields_in(tr_tick_sim_t *sim, void *dst, tr_ck_value_t *obj,
                            const tr_tick_sim_bind_row_t *rows, int nrow)
{
    int j;
    if (!dst || !rows || nrow <= 0)
        return -1;
    if (!obj || obj->kind == TR_CK_KIND_NULL)
        return 0;
    if (obj->kind != TR_CK_KIND_OBJECT)
        return -1;
    for (j = 0; j < nrow; j++) {
        const tr_tick_sim_bind_row_t *row = &rows[j];
        tr_ck_value_t *v;
        if (row->layout_index < 0 || row->layout_index >= obj->n)
            return -1;
        v = &obj->u.object.fields[row->layout_index];
        if (row->sub) {
            if (v->kind == TR_CK_KIND_NULL)
                continue;
            v = obj_field_mut(v, row->sub);
            if (!v)
                return -1;
        }
        if (row->kind == TSB_ARRAY) {
            if (array_in((char *)dst + row->offset, v, row->elem_kind, row->count, sim) != 0)
                return -1;
            continue;
        }
        if (row->kind == TSB_SEQ_COUNT) {
            if (v->kind == TR_CK_KIND_NULL)
                *(int32_t *)((char *)dst + row->offset) = 0;
            else
                *(int32_t *)((char *)dst + row->offset) = v->n;
            continue;
        }
        if (row->kind == TSB_OBJECT_ARRAY)
            return -1;
        if (scalar_in((char *)dst + row->offset, v, row->kind, sim) != 0)
            return -1;
    }
    return 0;
}

static int object_fields_out(tr_tick_sim_t *sim, const void *src, tr_ck_value_t *obj,
                             const tr_tick_sim_bind_row_t *rows, int nrow)
{
    int j;
    if (!src || !rows || nrow <= 0)
        return -1;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT)
        return 0;
    for (j = 0; j < nrow; j++) {
        const tr_tick_sim_bind_row_t *row = &rows[j];
        tr_ck_value_t *v;
        if (row->layout_index < 0 || row->layout_index >= obj->n)
            return -1;
        v = &obj->u.object.fields[row->layout_index];
        if (row->sub) {
            if (v->kind == TR_CK_KIND_NULL)
                continue;
            v = obj_field_mut(v, row->sub);
            if (!v)
                return -1;
        }
        if (row->kind == TSB_ARRAY) {
            if (array_out(v, (const char *)src + row->offset, row->elem_kind, row->count, sim) != 0)
                return -1;
            continue;
        }
        if (row->kind == TSB_SEQ_COUNT)
            continue;
        if (row->kind == TSB_OBJECT_ARRAY)
            return -1;
        if (scalar_out(v, (const char *)src + row->offset, row->kind, sim) != 0)
            return -1;
    }
    return 0;
}

static int object_array_in(tr_tick_sim_t *sim, void *dst, const tr_ck_value_t *v,
                           uint8_t elem_kind, uint32_t cap)
{
    const tr_tick_sim_bind_row_t *rows;
    int nrow = 0;
    uint32_t i;
    uint32_t n;
    size_t stride;
    if (!sim || !dst || !v)
        return -1;
    if (v->kind == TR_CK_KIND_NULL)
        return 0;
    if (v->kind != TR_CK_KIND_ARRAY && v->kind != TR_CK_KIND_LIST)
        return -1;
    rows = object_array_rows(elem_kind, &nrow);
    stride = object_array_stride(elem_kind);
    if (!rows || nrow <= 0 || stride == 0)
        return -1;
    if (v->n < 0)
        return -1;
    n = (uint32_t)v->n;
    if (n > cap)
        n = cap;
    for (i = 0; i < n; i++) {
        if (object_fields_in(sim, (char *)dst + i * stride, &v->u.seq.items[i],
                             rows, nrow) != 0)
            return -1;
    }
    return 0;
}

static int object_array_out(tr_tick_sim_t *sim, tr_ck_value_t *v, const void *src,
                            uint8_t elem_kind, uint32_t cap)
{
    const tr_tick_sim_bind_row_t *rows;
    int nrow = 0;
    uint32_t i;
    uint32_t n;
    size_t stride;
    if (!sim || !src || !v)
        return -1;
    if (v->kind == TR_CK_KIND_NULL)
        return 0;
    if (v->kind != TR_CK_KIND_ARRAY && v->kind != TR_CK_KIND_LIST)
        return -1;
    rows = object_array_rows(elem_kind, &nrow);
    stride = object_array_stride(elem_kind);
    if (!rows || nrow <= 0 || stride == 0)
        return -1;
    if (v->n < 0)
        return -1;
    n = (uint32_t)v->n;
    if (n > cap)
        n = cap;
    for (i = 0; i < n; i++) {
        if (object_fields_out(sim, (const char *)src + i * stride, &v->u.seq.items[i],
                              rows, nrow) != 0)
            return -1;
    }
    return 0;
}

static int object_array_field_in(void *dst, tr_ck_value_t *v, const char *sub,
                                 uint8_t elem_kind, uint32_t cap, tr_tick_sim_t *sim)
{
    uint32_t i;
    uint32_t n;
    size_t stride;
    if (!dst || !v || !sub) return -1;
    if (v->kind == TR_CK_KIND_NULL) return 0;
    if (v->kind != TR_CK_KIND_ARRAY) return -1;
    if (v->n < 0) return -1;
    n = (uint32_t)v->n;
    if (n > cap)
        n = cap;
    stride = elem_stride(elem_kind);
    if (stride == 0) return -1;
    for (i = 0; i < n; i++) {
        tr_ck_value_t *elem = &v->u.seq.items[i];
        tr_ck_value_t *f;
        if (elem->kind == TR_CK_KIND_NULL)
            continue;
        if (elem->kind != TR_CK_KIND_OBJECT)
            return -1;
        f = obj_field_mut(elem, sub);
        if (!f)
            return -1;
        if (scalar_in((char *)dst + i * stride, f, elem_kind, sim) != 0)
            return -1;
    }
    return 0;
}

static int object_array_field_out(tr_ck_value_t *v, const void *src, const char *sub,
                                  uint8_t elem_kind, uint32_t cap, const tr_tick_sim_t *sim)
{
    uint32_t i;
    uint32_t n;
    size_t stride;
    if (!v || !src || !sub) return -1;
    if (v->kind == TR_CK_KIND_NULL) return 0;
    if (v->kind != TR_CK_KIND_ARRAY) return -1;
    if (v->n < 0) return -1;
    n = (uint32_t)v->n;
    if (n > cap)
        n = cap;
    stride = elem_stride(elem_kind);
    if (stride == 0) return -1;
    for (i = 0; i < n; i++) {
        tr_ck_value_t *elem = &v->u.seq.items[i];
        tr_ck_value_t *f;
        if (elem->kind == TR_CK_KIND_NULL)
            continue;
        if (elem->kind != TR_CK_KIND_OBJECT)
            return -1;
        f = obj_field_mut(elem, sub);
        if (!f)
            return -1;
        if (scalar_out(f, (const char *)src + i * stride, elem_kind, sim) != 0)
            return -1;
    }
    return 0;
}

/* Main.projectileIdentity [256][1001] in the tree, rows 0 (the local
 * player) and 255 (the world and NPCs) in the sim (tick_sim_layout.inc).
 * The other rows stay in the tree as loaded; tr_tick_proj_identity fails
 * closed for any other owner. */
enum { PROJ_ID_W = 1001 };

static int is_proj_id_row(const tr_tick_sim_t *sim, const void *base, const tr_tick_sim_bind_row_t *row)
{
    return base == (const void *)&sim->world
        && row->offset == offsetof(tr_tick_world_t, projectile_identity);
}

static int proj_id_in(tr_tick_sim_t *sim, const tr_ck_value_t *v)
{
    int r, k;
    if (v->kind == TR_CK_KIND_NULL) return 0;
    if (v->kind != TR_CK_KIND_ARRAY || v->n != 256 * PROJ_ID_W) return -1;
    for (r = 0; r < 2; r++)
        for (k = 0; k < PROJ_ID_W; k++)
            if (scalar_in(&sim->world.projectile_identity[r][k], &v->u.seq.items[(r ? 255 : 0) * PROJ_ID_W + k],
                          TSB_I32, sim) != 0)
                return -1;
    return 0;
}

static int proj_id_out(const tr_tick_sim_t *sim, tr_ck_value_t *v)
{
    int r, k;
    if (v->kind != TR_CK_KIND_ARRAY || v->n != 256 * PROJ_ID_W) return -1;
    for (r = 0; r < 2; r++)
        for (k = 0; k < PROJ_ID_W; k++)
            if (scalar_out(&v->u.seq.items[(r ? 255 : 0) * PROJ_ID_W + k], &sim->world.projectile_identity[r][k],
                           TSB_I32, sim) != 0)
                return -1;
    return 0;
}

int32_t *tr_tick_proj_identity(tr_tick_sim_t *sim, int32_t owner, int32_t identity)
{
    if (identity < 0 || identity >= PROJ_ID_W || (owner != 0 && owner != 255))
        return NULL;
    return &sim->world.projectile_identity[owner ? 1 : 0][identity];
}

static int bind_in(tr_tick_sim_t *sim, void *base, const tr_tick_sim_bind_row_t *row, tr_ck_value_t *root)
{
    tr_ck_value_t *v = root;
    void *dst;
    if (!sim || !base || !row || !root) return -1;
    if (row->sub) {
        if (root->kind == TR_CK_KIND_NULL) return 0;
        v = bind_leaf(root, row);
        if (!v) return -1;
    }
    dst = (char *)base + row->offset;
    if (row->kind == TSB_ARRAY && is_proj_id_row(sim, base, row))
        return proj_id_in(sim, v);
    if (row->kind == TSB_ARRAY)
        return array_in(dst, v, row->elem_kind, row->count, sim);
    if (row->kind == TSB_OBJECT_ARRAY)
        return object_array_in(sim, dst, v, row->elem_kind, row->count);
    if (row->kind == TSB_ITEM_LAYOUT) {
        if (v->kind == TR_CK_KIND_NULL)
            return 0;
        if (v->kind == TR_CK_KIND_OBJECT)
            return object_fields_in(sim, dst, v, k_tick_sim_item_bind,
                                    k_tick_sim_item_bind_count);
        if (v->kind == TR_CK_KIND_ARRAY)
            return object_array_in(sim, dst, v, TSB_SEC_ITEM, row->count);
        return -1;
    }
    if (row->kind == TSB_SEQ_COUNT) {
        if (v->kind == TR_CK_KIND_NULL) {
            *(int32_t *)dst = 0;
            return 0;
        }
        if (v->kind != TR_CK_KIND_LIST && v->kind != TR_CK_KIND_QUEUE
            && v->kind != TR_CK_KIND_HASHSET && v->kind != TR_CK_KIND_ARRAY)
            return -1;
        *(int32_t *)dst = v->n;
        return 0;
    }
    return scalar_in(dst, v, row->kind, sim);
}

/* The debug poison mode (TICK_POISON), set and cleared inside one
 * tr_tick_sim_poison call: per thread (docs/mutable-statics.tsv). */
static _Thread_local int s_poison;
static _Thread_local int s_poison_skip_items;

static void poison_value(tr_ck_value_t *v)
{
    static const uint32_t nan_bits = 0x7FC0DEADu;
    static const uint64_t nan64 = 0x7FF8DEADDEADDEADull;
    switch (v->kind) {
    case TR_CK_KIND_BOOL: v->b = 0xA5u; break;
    case TR_CK_KIND_I8: v->i8v = 0x5A; break;
    case TR_CK_KIND_U8: v->u8v = 0xA5u; break;
    case TR_CK_KIND_I16: v->u.i16 = 0x5A5A; break;
    case TR_CK_KIND_U16: v->u.u16 = 0xA5A5u; break;
    case TR_CK_KIND_I32: v->u.i32 = 0x5A5A5A5A; break;
    case TR_CK_KIND_U32: v->u.u32 = 0xA5A5A5A5u; break;
    case TR_CK_KIND_I64: v->u.i64 = 0x5A5A5A5A5A5A5A5All; break;
    case TR_CK_KIND_U64: v->u.u64 = 0xA5A5A5A5A5A5A5A5ull; break;
    case TR_CK_KIND_F32: memcpy(&v->u.f32, &nan_bits, 4); break;
    case TR_CK_KIND_F64: memcpy(&v->u.f64, &nan64, 8); break;
    case TR_CK_KIND_ENUM: v->u.enumv.raw = 0x5A5A5A5A; break;
    case TR_CK_KIND_POINT: v->u.point.x = v->u.point.y = 0x5A5A5A5A; break;
    case TR_CK_KIND_POINT16: v->u.point16.x = v->u.point16.y = 0x5A5A; break;
    case TR_CK_KIND_RECT:
        v->u.rect.x = v->u.rect.y = v->u.rect.w = v->u.rect.h = 0x5A5A5A5A;
        break;
    case TR_CK_KIND_VEC2:
        memcpy(&v->u.vec2.x, &nan_bits, 4);
        memcpy(&v->u.vec2.y, &nan_bits, 4);
        break;
    case TR_CK_KIND_VEC2D:
        memcpy(&v->u.vec2d.x, &nan64, 8);
        memcpy(&v->u.vec2d.y, &nan64, 8);
        break;
    case TR_CK_KIND_COLOR:
        v->u.color.r = v->u.color.g = v->u.color.b = v->u.color.a = 0xA5u;
        break;
    default:
        break;
    }
}

static int scalar_out_real(tr_ck_value_t *v, const void *src, uint8_t kind, const tr_tick_sim_t *sim);

/* Debug poison cursor (see s_poison) and the store's current row: per-call
 * scratch, per thread. */
static _Thread_local int s_poison_check;
static _Thread_local const char *s_cur_row;
static _Thread_local int32_t s_cur_slot;
static _Thread_local int32_t s_poison_found;

static int is_poisoned(const tr_ck_value_t *v)
{
    tr_ck_value_t p = *v;
    switch (v->kind) {
    case TR_CK_KIND_BOOL: case TR_CK_KIND_I8: case TR_CK_KIND_U8: case TR_CK_KIND_I16:
    case TR_CK_KIND_U16: case TR_CK_KIND_I32: case TR_CK_KIND_U32: case TR_CK_KIND_I64:
    case TR_CK_KIND_U64: case TR_CK_KIND_F32: case TR_CK_KIND_F64: case TR_CK_KIND_ENUM:
    case TR_CK_KIND_POINT: case TR_CK_KIND_POINT16: case TR_CK_KIND_RECT:
    case TR_CK_KIND_VEC2: case TR_CK_KIND_VEC2D: case TR_CK_KIND_COLOR:
        break;
    default:
        return 0;
    }
    poison_value(&p);
    return memcmp(&p, v, sizeof(p)) == 0;
}

static int scalar_out(tr_ck_value_t *v, const void *src, uint8_t kind, const tr_tick_sim_t *sim)
{
    int rc;
    if (s_poison_check) {
        if (v && is_poisoned(v)) {
            if (s_poison_found < 20)
                fprintf(stderr, "ck_poison residue %s slot %d\n",
                        s_cur_row ? s_cur_row : "?", (int)s_cur_slot);
            s_poison_found++;
        }
        return 0;
    }
    rc = scalar_out_real(v, src, kind, sim);
    if (rc == 0 && s_poison && v)
        poison_value(v);
    return rc;
}

static int scalar_out_real(tr_ck_value_t *v, const void *src, uint8_t kind, const tr_tick_sim_t *sim)
{
    if (!v || !src) return -1;
    if (kind == TSB_STRING) {
        int32_t idx = *(const int32_t *)src;
        if (v->kind == TR_CK_KIND_NULL) {
            if (idx >= 0 && sim && idx < sim->str_n) {
                v->kind = TR_CK_KIND_STRING;
                v->u.str.ptr = sim->str_buf + sim->str_off[idx];
                v->u.str.len = sim->str_len[idx];
            }
            return 0;
        }
        if (v->kind != TR_CK_KIND_STRING) return -1;
        if (idx < 0) return 0;
        if (!sim || idx >= sim->str_n) return -1;
        v->u.str.ptr = sim->str_buf + sim->str_off[idx];
        v->u.str.len = sim->str_len[idx];
        return 0;
    }
    if (v->kind == TR_CK_KIND_NULL) return 0;
    switch (kind) {
    case TSB_BOOL:
        if (v->kind != TR_CK_KIND_BOOL) return -1;
        v->b = (*(const uint8_t *)src) ? 1u : 0u;
        return 0;
    case TSB_I8:
        if (v->kind != TR_CK_KIND_I8) return -1;
        v->i8v = *(const int8_t *)src;
        return 0;
    case TSB_U8:
        if (v->kind != TR_CK_KIND_U8) return -1;
        v->u8v = *(const uint8_t *)src;
        return 0;
    case TSB_I16:
        if (v->kind != TR_CK_KIND_I16) return -1;
        v->u.i16 = *(const int16_t *)src;
        return 0;
    case TSB_U16:
        if (v->kind != TR_CK_KIND_U16) return -1;
        v->u.u16 = *(const uint16_t *)src;
        return 0;
    case TSB_I32:
        if (v->kind != TR_CK_KIND_I32) return -1;
        v->u.i32 = *(const int32_t *)src;
        return 0;
    case TSB_U32:
        if (v->kind != TR_CK_KIND_U32) return -1;
        v->u.u32 = *(const uint32_t *)src;
        return 0;
    case TSB_I64:
        if (v->kind != TR_CK_KIND_I64) return -1;
        v->u.i64 = *(const int64_t *)src;
        return 0;
    case TSB_U64:
        if (v->kind != TR_CK_KIND_U64) return -1;
        v->u.u64 = *(const uint64_t *)src;
        return 0;
    case TSB_F32:
        if (v->kind != TR_CK_KIND_F32) return -1;
        memcpy(&v->u.f32, src, 4);
        return 0;
    case TSB_F64:
        if (v->kind != TR_CK_KIND_F64) return -1;
        memcpy(&v->u.f64, src, 8);
        return 0;
    case TSB_ENUM:
        if (v->kind != TR_CK_KIND_ENUM) return -1;
        v->u.enumv.raw = *(const int32_t *)src;
        return 0;
    case TSB_POINT:
        if (v->kind != TR_CK_KIND_POINT) return -1;
        v->u.point.x = ((const tr_tick_point_t *)src)->x;
        v->u.point.y = ((const tr_tick_point_t *)src)->y;
        return 0;
    case TSB_POINT16:
        if (v->kind != TR_CK_KIND_POINT16) return -1;
        v->u.point16.x = ((const tr_tick_point16_t *)src)->x;
        v->u.point16.y = ((const tr_tick_point16_t *)src)->y;
        return 0;
    case TSB_RECT:
        if (v->kind != TR_CK_KIND_RECT) return -1;
        v->u.rect.x = ((const tr_tick_rect_t *)src)->x;
        v->u.rect.y = ((const tr_tick_rect_t *)src)->y;
        v->u.rect.w = ((const tr_tick_rect_t *)src)->w;
        v->u.rect.h = ((const tr_tick_rect_t *)src)->h;
        return 0;
    case TSB_VEC2:
        if (v->kind != TR_CK_KIND_VEC2) return -1;
        memcpy(&v->u.vec2.x, &((const tr_tick_vec2_t *)src)->x, 4);
        memcpy(&v->u.vec2.y, &((const tr_tick_vec2_t *)src)->y, 4);
        return 0;
    case TSB_VEC2D:
        if (v->kind != TR_CK_KIND_VEC2D) return -1;
        memcpy(&v->u.vec2d.x, &((const tr_tick_vec2d_t *)src)->x, 8);
        memcpy(&v->u.vec2d.y, &((const tr_tick_vec2d_t *)src)->y, 8);
        return 0;
    case TSB_COLOR:
        if (v->kind != TR_CK_KIND_COLOR) return -1;
        v->u.color.r = ((const tr_tick_color_t *)src)->r;
        v->u.color.g = ((const tr_tick_color_t *)src)->g;
        v->u.color.b = ((const tr_tick_color_t *)src)->b;
        v->u.color.a = ((const tr_tick_color_t *)src)->a;
        return 0;
    case TSB_GUID:
        if (v->kind != TR_CK_KIND_GUID) return -1;
        memcpy(v->u.guid, ((const tr_tick_guid_t *)src)->b, 16);
        return 0;
    case TSB_DATETIME:
        if (v->kind != TR_CK_KIND_DATETIME) return -1;
        v->u.datetime.ticks = ((const tr_tick_datetime_t *)src)->ticks;
        v->u.datetime.kind = ((const tr_tick_datetime_t *)src)->kind;
        return 0;
    case TSB_SLOT:
        if (v->kind != 30) return -1;
        v->u8v = ((const tr_tick_slot_t *)src)->pool;
        v->u.i32 = ((const tr_tick_slot_t *)src)->slot;
        return 0;
    default:
        return -1;
    }
}

static int array_out(tr_ck_value_t *v, const void *src, uint8_t elem_kind, uint32_t cap, const tr_tick_sim_t *sim)
{
    uint32_t i;
    uint32_t n;
    size_t stride;
    if (!v || !src) return -1;
    if (v->kind == TR_CK_KIND_NULL) return 0;
    if (v->kind != TR_CK_KIND_ARRAY) return -1;
    if (v->n < 0) return -1;
    n = (uint32_t)v->n;
    if (n > cap) n = cap;
    stride = elem_stride(elem_kind);
    if (stride == 0) return -1;
    for (i = 0; i < n; i++) {
        if (scalar_out(&v->u.seq.items[i], (const char *)src + i * stride, elem_kind, sim) != 0)
            return -1;
    }
    return 0;
}

static int bind_out(tr_tick_sim_t *sim, const void *base, const tr_tick_sim_bind_row_t *row, tr_ck_value_t *root)
{
    tr_ck_value_t *v = root;
    const void *src;
    if (!sim || !base || !row || !root) return -1;
    if (row->sub) {
        if (root->kind == TR_CK_KIND_NULL) return 0;
        v = bind_leaf(root, row);
        if (!v) return -1;
    }
    src = (const char *)base + row->offset;
    if (row->kind == TSB_ARRAY && is_proj_id_row(sim, base, row))
        return proj_id_out(sim, v);
    if (row->kind == TSB_ARRAY)
        return array_out(v, src, row->elem_kind, row->count, sim);
    if (row->kind == TSB_OBJECT_ARRAY)
        return object_array_out(sim, v, src, row->elem_kind, row->count);
    if (row->kind == TSB_ITEM_LAYOUT) {
        if (v->kind == TR_CK_KIND_NULL)
            return 0;
        if (v->kind == TR_CK_KIND_OBJECT)
            return object_fields_out(sim, src, v, k_tick_sim_item_bind,
                                     k_tick_sim_item_bind_count);
        if (v->kind == TR_CK_KIND_ARRAY)
            return object_array_out(sim, v, src, TSB_SEC_ITEM, row->count);
        return -1;
    }
    if (row->kind == TSB_SEQ_COUNT)
        return 0;
    return scalar_out(v, src, row->kind, sim);
}

static int load_world(tr_tick_sim_t *sim)
{
    int i;
    tr_ck_section_t *sec;
    if (!sim->ck) return TR_TICK_ERR_ARG;
    sec = &sim->ck->bin_section[0];
    if (k_tick_sim_world_bind_count > TR_TICK_SIM_WORLD_BOUND)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "world bind wider than layout");
    for (i = 0; i < k_tick_sim_world_bind_count; i++) {
        const tr_tick_sim_bind_row_t *row = &k_tick_sim_world_bind[i];
        tr_ck_field_t *f = find_field_mut(sec, row->name);
        if (!f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "missing bound field %s", row->name);
        sim->world_bind_fp[i] = f;
        if (bind_in(sim, &sim->world, row, &f->value) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot bind %s", row->name);
    }
    sim->world_proj_id_fp = pack_fp64(sim->world.projectile_identity,
                                      sizeof(sim->world.projectile_identity));
    sim->world_proj_id_fp_ready = 1;
    return TR_TICK_OK;
}

/* Main.liquid (field 17) and Main.liquidBuffer (field 18) of the work
 * section: the schema fixes the order (Liquid.numLiquid .. Main.liquid,
 * src/world/world_update_priv.h TR_WU_FLD_*), each element an object of
 * four (Liquid: delay, kill, x, y) or two (LiquidBuffer: x, y) i32 fields
 * in schema order. Load copies the arrays into sim->liquid_state once; the
 * tick reads the typed copy (src/world/liquid.c) and store copies it back
 * before the statelog or digest re-encodes the section. */
static int load_liquid_state(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *la;
    tr_ck_value_t *ba;
    int32_t i;
    int32_t nbuf;

    if (!sim->ck) return TR_TICK_ERR_ARG;
    sim->liquid_state.n = 0;
    sim->liquid_state.buf_n = 0;
    sec = &sim->ck->bin_section[4];
    if (sec->field_count <= 18)
        return TR_TICK_OK;
    la = &sec->fields[17].value;
    ba = &sec->fields[18].value;
    if (la->kind != TR_CK_KIND_ARRAY || ba->kind != TR_CK_KIND_ARRAY)
        return TR_TICK_OK;
    if (la->n > TR_WG_LIQUID_CAP || ba->n > TR_WG_LIQUID_BUFFER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.liquid array too long");
    /* A sim with a smaller buffer (TR_SLIM_CAPS) holds its first entries;
     * the rest stay in the tree, and a numLiquidBuffer past them fails
     * closed when the liquid code attaches (tick_worldgen.c). */
    nbuf = ba->n < TR_TICK_LIQUID_BUFFER_CAP ? ba->n : TR_TICK_LIQUID_BUFFER_CAP;
    for (i = 0; i < la->n; i++) {
        tr_ck_value_t *obj = &la->u.seq.items[i];
        tr_worldgen_liquid_t *dst = &sim->liquid_state.arr[i];
        memset(dst, 0, sizeof(*dst));
        if (obj->kind != TR_CK_KIND_OBJECT || obj->n < 4)
            continue;
        dst->delay = obj->u.object.fields[0].kind == TR_CK_KIND_I32
            ? obj->u.object.fields[0].u.i32 : 0;
        dst->kill = obj->u.object.fields[1].kind == TR_CK_KIND_I32
            ? obj->u.object.fields[1].u.i32 : 0;
        dst->x = obj->u.object.fields[2].kind == TR_CK_KIND_I32
            ? obj->u.object.fields[2].u.i32 : 0;
        dst->y = obj->u.object.fields[3].kind == TR_CK_KIND_I32
            ? obj->u.object.fields[3].u.i32 : 0;
    }
    for (i = 0; i < nbuf; i++) {
        tr_ck_value_t *obj = &ba->u.seq.items[i];
        tr_worldgen_liquid_buffer_t *dst = &sim->liquid_state.buf[i];
        memset(dst, 0, sizeof(*dst));
        if (obj->kind != TR_CK_KIND_OBJECT || obj->n < 2)
            continue;
        dst->x = obj->u.object.fields[0].kind == TR_CK_KIND_I32
            ? obj->u.object.fields[0].u.i32 : 0;
        dst->y = obj->u.object.fields[1].kind == TR_CK_KIND_I32
            ? obj->u.object.fields[1].u.i32 : 0;
    }
    sim->liquid_state.n = la->n;
    sim->liquid_state.buf_n = nbuf;
    return TR_TICK_OK;
}

/* Only [0, n) and [0, buf_n) are written: the arrays keep their load-time
 * length (nothing rebinds the tree fields), and entries at or past the
 * counts are unchanged since load. */
static void store_liquid_state(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *la;
    tr_ck_value_t *ba;
    int32_t i;

    if (!sim->ck) return;
    sec = &sim->ck->bin_section[4];
    if (sec->field_count <= 18)
        return;
    la = &sec->fields[17].value;
    ba = &sec->fields[18].value;
    if (la->kind != TR_CK_KIND_ARRAY || ba->kind != TR_CK_KIND_ARRAY)
        return;
    if (la->n < sim->liquid_state.n || ba->n < sim->liquid_state.buf_n)
        return;
    for (i = 0; i < sim->liquid_state.n; i++) {
        tr_ck_value_t *obj = &la->u.seq.items[i];
        const tr_worldgen_liquid_t *src = &sim->liquid_state.arr[i];
        if (obj->kind != TR_CK_KIND_OBJECT || obj->n < 4)
            continue;
        if (obj->u.object.fields[0].kind == TR_CK_KIND_I32)
            obj->u.object.fields[0].u.i32 = src->delay;
        if (obj->u.object.fields[1].kind == TR_CK_KIND_I32)
            obj->u.object.fields[1].u.i32 = src->kill;
        if (obj->u.object.fields[2].kind == TR_CK_KIND_I32)
            obj->u.object.fields[2].u.i32 = src->x;
        if (obj->u.object.fields[3].kind == TR_CK_KIND_I32)
            obj->u.object.fields[3].u.i32 = src->y;
    }
    for (i = 0; i < sim->liquid_state.buf_n; i++) {
        tr_ck_value_t *obj = &ba->u.seq.items[i];
        const tr_worldgen_liquid_buffer_t *src = &sim->liquid_state.buf[i];
        if (obj->kind != TR_CK_KIND_OBJECT || obj->n < 2)
            continue;
        if (obj->u.object.fields[0].kind == TR_CK_KIND_I32)
            obj->u.object.fields[0].u.i32 = src->x;
        if (obj->u.object.fields[1].kind == TR_CK_KIND_I32)
            obj->u.object.fields[1].u.i32 = src->y;
    }
}

static int store_world(tr_tick_sim_t *sim)
{
    int i;
    if (!sim->ck) return TR_TICK_ERR_ARG;
    for (i = 0; i < k_tick_sim_world_bind_count; i++) {
        const tr_tick_sim_bind_row_t *row = &k_tick_sim_world_bind[i];
        tr_ck_field_t *f = sim->world_bind_fp[i];
        if (!f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "missing bound field %s", row->name);
        if (row->name && strcmp(row->name, "Main.projectileIdentity") == 0) {
            uint64_t fp = pack_fp64(sim->world.projectile_identity,
                                    sizeof(sim->world.projectile_identity));
            if (sim->world_proj_id_fp_ready && fp == sim->world_proj_id_fp)
                continue;
            sim->world_proj_id_fp = fp;
        }
        s_cur_row = row->name;
        s_cur_slot = -1;
        if (bind_out(sim, &sim->world, row, &f->value) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot store %s", row->name);
    }
    return TR_TICK_OK;
}

/* Main.player slots load as raw byte ranges (tr_tick_player_pool_t); a
 * slot's tree is built the first time anything binds or stores it. */
static int player_lazy(tr_tick_sim_t *sim, const tr_ck_value_t *objects, int32_t i)
{
    if (sim->ck->players.objects == objects && sim->ck->players.lazy_pending)
        return tr_tick_player_pool_decode(sim->ck, i);
    return TR_TICK_OK;
}

/* Pending and inactive: the load never binds it and nothing may write it,
 * so its raw bytes stay the live state end to end (no tree, no re-encode).
 * DISABLED for now: the oracle does read and write inactive players' state
 * mid-replay (arena-walk-a's dust diverges at tick 2336 when the load
 * leaves the sim slot reset), so every slot must bind at load and store
 * back until a raw-slot design reproduces those writes exactly. */
static int player_pending_inactive(const tr_tick_sim_t *sim, const tr_ck_value_t *objects, int32_t i)
{
    const tr_tick_player_pool_t *p = &sim->ck->players;
    if (p->objects != objects || !p->lazy_pending || i >= p->count)
        return 0;
    (void)i;
    return 0;
}

/* Never bound: the load skips pending+inactive slots, so the sim struct
 * still holds reset values. Storing them back would clobber the slot's
 * tree (or raw bytes) with defaults; every write the old flow made to
 * such a slot was the bound value written back unchanged.
 * DISABLED with player_pending_inactive: the store-back of inactive
 * slots is load-bearing (the oracle's PinTickIdentity releaseUseItem
 * reaches inactive players through it; skipping it broke arena-walk-a). */
static int player_store_skip(const tr_tick_sim_t *sim, const tr_ck_value_t *objects, int32_t i)
{
    const tr_tick_player_pool_t *p = &sim->ck->players;
    if (p->objects != objects || i >= p->count)
        return 0;
    (void)i;
    return 0;
}

/* Shared-tree COW (decode memo): a slot still aliasing the prototype's tree
 * must not be written - the store-back would corrupt the prototype, so the
 * slot materializes its own tree first and stores back normally. Returns 1
 * to skip the slot, 0 to store, negative on error. */
static int player_shared_store(tr_tick_sim_t *sim, const tr_ck_value_t *objects, int32_t i)
{
    tr_tick_checkpoint_t *ck = sim->ck;
    if (ck->players.objects != objects || !ck->players.shared || !ck->players.shared[i])
        return 0;
    if (tr_tick_player_pool_materialize(ck, i) != TR_TICK_OK)
        return -1;
    return 0;
}

static int load_layout(tr_tick_sim_t *sim, tr_ck_value_t *objects, int32_t count, int32_t cap,
                       void *base, size_t stride, const tr_tick_sim_bind_row_t *rows, int nrow)
{
    int32_t i;
    int j;
    if (count > cap)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "entity count %d exceeds cap %d", (int)count, (int)cap);
    for (i = 0; i < count; i++) {
        tr_ck_value_t *obj = &objects[i];
        void *slot = (char *)base + (size_t)i * stride;
        if (player_pending_inactive(sim, objects, i))
            continue; /* raw bytes stay the live state; sim slot stays reset */
        if (player_lazy(sim, objects, i) != TR_TICK_OK)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot decode player slot %d", (int)i);
        if (obj->kind == TR_CK_KIND_NULL) continue;
        if (obj->kind != TR_CK_KIND_OBJECT) continue;
        for (j = 0; j < nrow; j++) {
            const tr_tick_sim_bind_row_t *row = &rows[j];
            tr_ck_value_t *v;
            if (row->layout_index < 0 || row->layout_index >= obj->n)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "layout index %d on %s",
                                        (int)row->layout_index, row->name);
            v = &obj->u.object.fields[row->layout_index];
            if (row->kind == TSB_ARRAY && row->sub && v->kind == TR_CK_KIND_ARRAY) {
                if (object_array_field_in((char *)slot + row->offset, v, row->sub,
                                          row->elem_kind, row->count, sim) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "object array %s.%s",
                                            row->name, row->sub);
                continue;
            }
            if (row->sub) {
                if (v->kind == TR_CK_KIND_NULL) continue;
                v = bind_leaf(v, row);
                if (!v)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "missing nested %s.%s",
                                            row->name, row->sub);
                if (row->kind == TSB_ARRAY) {
                    if (array_in((char *)slot + row->offset, v, row->elem_kind, row->count, sim) != 0)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "array %s.%s", row->name, row->sub);
                    continue;
                }
                if (row->kind == TSB_OBJECT_ARRAY) {
                    if (object_array_in(sim, (char *)slot + row->offset, v, row->elem_kind, row->count) != 0)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "object array %s.%s",
                                                row->name, row->sub);
                    continue;
                }
                if (row->kind == TSB_SEQ_COUNT) {
                    *(int32_t *)((char *)slot + row->offset) = (v->kind == TR_CK_KIND_NULL) ? 0 : v->n;
                    continue;
                }
                if (scalar_in((char *)slot + row->offset, v, row->kind, sim) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "nested %s.%s", row->name, row->sub);
                continue;
            }
            if (row->kind == TSB_ARRAY) {
                if (array_in((char *)slot + row->offset, v, row->elem_kind, row->count, sim) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "array %s", row->name);
                continue;
            }
            if (row->kind == TSB_OBJECT_ARRAY) {
                if (object_array_in(sim, (char *)slot + row->offset, v, row->elem_kind, row->count) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "object array %s", row->name);
                continue;
            }
            if (row->kind == TSB_ITEM_LAYOUT) {
                if (v->kind == TR_CK_KIND_NULL)
                    continue;
                if (v->kind == TR_CK_KIND_ARRAY) {
                    int rc = load_layout(sim, v->u.seq.items, v->n, (int32_t)row->count,
                                         (char *)slot + row->offset, sizeof(tr_tick_item_t),
                                         k_tick_sim_item_bind, k_tick_sim_item_bind_count);
                    if (rc != TR_TICK_OK)
                        return rc;
                    continue;
                }
                if (v->kind == TR_CK_KIND_OBJECT) {
                    int rc = load_layout(sim, v, 1, 1,
                                         (char *)slot + row->offset, sizeof(tr_tick_item_t),
                                         k_tick_sim_item_bind, k_tick_sim_item_bind_count);
                    if (rc != TR_TICK_OK)
                        return rc;
                    continue;
                }
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "item layout %s", row->name);
            }
            if (row->kind == TSB_SEQ_COUNT) {
                if (v->kind == TR_CK_KIND_NULL)
                    *(int32_t *)((char *)slot + row->offset) = 0;
                else
                    *(int32_t *)((char *)slot + row->offset) = v->n;
                continue;
            }
            if (scalar_in((char *)slot + row->offset, v, row->kind, sim) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "field %s", row->name);
        }
    }
    return TR_TICK_OK;
}

static int store_layout(tr_tick_sim_t *sim, tr_ck_value_t *objects, int32_t count,
                        const void *base, size_t stride, const tr_tick_sim_bind_row_t *rows, int nrow,
                        const uint8_t *only_dirty, int32_t only_dirty_n)
{
    int32_t i;
    int j;
    for (i = 0; i < count; i++) {
        tr_ck_value_t *obj;
        const void *slot;
        if (only_dirty) {
            if (i >= only_dirty_n || !only_dirty[i])
                continue;
        }
        if (player_store_skip(sim, objects, i))
            continue; /* never bound: the retained raw bytes are the live state */
        {
            int sk = player_shared_store(sim, objects, i);
            if (sk < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot materialize player slot %d", (int)i);
        }
        if (player_lazy(sim, objects, i) != TR_TICK_OK)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot decode player slot %d", (int)i);
        obj = &objects[i];
        slot = (const char *)base + (size_t)i * stride;
        if (obj->kind != TR_CK_KIND_OBJECT) continue;
        for (j = 0; j < nrow; j++) {
            const tr_tick_sim_bind_row_t *row = &rows[j];
            tr_ck_value_t *v;
            if (row->layout_index < 0 || row->layout_index >= obj->n)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "layout index %d on %s",
                                        (int)row->layout_index, row->name);
            v = &obj->u.object.fields[row->layout_index];
            s_cur_row = row->name;
            s_cur_slot = i;
            if (row->kind == TSB_ARRAY && row->sub && v->kind == TR_CK_KIND_ARRAY) {
                if (object_array_field_out(v, (const char *)slot + row->offset, row->sub,
                                           row->elem_kind, row->count, sim) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "store object array %s.%s",
                                            row->name, row->sub);
                continue;
            }
            if (row->sub) {
                if (v->kind == TR_CK_KIND_NULL) continue;
                v = bind_leaf(v, row);
                if (!v)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "missing nested %s.%s",
                                            row->name, row->sub);
            }
            if (row->kind == TSB_ARRAY) {
                if (array_out(v, (const char *)slot + row->offset, row->elem_kind, row->count, sim) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "store array %s", row->name);
                continue;
            }
            if (row->kind == TSB_OBJECT_ARRAY) {
                if (object_array_out(sim, v, (const char *)slot + row->offset, row->elem_kind, row->count) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "store object array %s", row->name);
                continue;
            }
            if (row->kind == TSB_ITEM_LAYOUT) {
                if (v->kind == TR_CK_KIND_NULL)
                    continue;
                if (s_poison && s_poison_skip_items)
                    continue;
                if (v->kind == TR_CK_KIND_ARRAY) {
                    int rc = store_layout(sim, v->u.seq.items, v->n,
                                          (const char *)slot + row->offset, sizeof(tr_tick_item_t),
                                          k_tick_sim_item_bind, k_tick_sim_item_bind_count,
                                          NULL, 0);
                    if (rc != TR_TICK_OK)
                        return rc;
                    continue;
                }
                if (v->kind == TR_CK_KIND_OBJECT) {
                    int rc = store_layout(sim, v, 1,
                                          (const char *)slot + row->offset, sizeof(tr_tick_item_t),
                                          k_tick_sim_item_bind, k_tick_sim_item_bind_count,
                                          NULL, 0);
                    if (rc != TR_TICK_OK)
                        return rc;
                    continue;
                }
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "store item layout %s", row->name);
            }
            if (row->kind == TSB_SEQ_COUNT)
                continue;
            if (scalar_out(v, (const char *)slot + row->offset, row->kind, sim) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "store %s", row->name);
        }
    }
    return TR_TICK_OK;
}

void tr_tick_sim_repair_projectile_damage_types(tr_tick_sim_t *sim)
{
    /* Restored projectiles take DamageType from a fresh SetDefaults of their
     * type (LuminiteTickStep.RepairOneProjectileDamageType). Only the tape
     * harness runs it, before the first tick; checkpoint-pair captures
     * (tick_accept) never did, so tr_tick_sim_load leaves the class alone. */
    int32_t k;

    if (!sim)
        return;
    for (k = 0; k < sim->projectile_count && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
        int32_t t = sim->projectiles[k].type;

        sim->proj_damage_class[k] = (int8_t)((t > 0 && tr_projectile_defaults_contains(t))
                                                 ? tr_projectile_defaults__damageClass_type_id(t)
                                                 : 0);
    }
}

/* Player-lane per-load reset (src/player/reset_effects.c); a no-op when the
 * player code is not linked. */
void tr_player_sim_reset(tr_tick_sim_t *sim);
__attribute__((weak)) void tr_player_sim_reset(tr_tick_sim_t *sim)
{
    (void)sim;
}

/* Wall clock for the TICK_TAPE_TIMING per-stage sim-load breakdown below
 * (same span style as tick_checkpoint.c's load breakdown). */
static double sim_wall_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* Mirror the checkpoint's Main.gore[slot] object into the typed
 * sim->gores[slot]. tr_tick_sim_load fills the whole pool with this; the gore
 * creation path calls it after tree writes while the tree is still the live
 * copy (dual-write step). */
void tr_tick_gore_slot_load(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_field_t *f;
    tr_ck_value_t *o;
    tr_tick_gore_t *g;
    tr_ck_value_t *v;

    if (!sim->ck || slot < 0 || slot > TR_TICK_CS_MAX_GORE)
        return;
    f = find_field_mut(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || slot >= f->value.n)
        return;
    o = &f->value.u.seq.items[slot];
    if (o->kind != TR_CK_KIND_OBJECT)
        return;
    g = &sim->gores[slot];
    memset(g, 0, sizeof(*g));
    if (slot >= sim->gore_count)
        sim->gore_count = slot + 1;
    v = obj_field_mut(o, "active");
    if (v && v->kind == TR_CK_KIND_BOOL) g->active = v->b;
    v = obj_field_mut(o, "sticky");
    if (v && v->kind == TR_CK_KIND_BOOL) g->sticky = v->b;
    v = obj_field_mut(o, "behindTiles");
    if (v && v->kind == TR_CK_KIND_BOOL) g->behind_tiles = v->b;
    v = obj_field_mut(o, "frameCounter");
    if (v && v->kind == TR_CK_KIND_U8) g->frame_counter = v->u8v;
    v = obj_field_mut(o, "type");
    if (v && v->kind == TR_CK_KIND_I32) g->type = v->u.i32;
    v = obj_field_mut(o, "realType");
    if (v && v->kind == TR_CK_KIND_I32) g->real_type = v->u.i32;
    v = obj_field_mut(o, "timeLeft");
    if (v && v->kind == TR_CK_KIND_I32) g->time_left = v->u.i32;
    v = obj_field_mut(o, "alpha");
    if (v && v->kind == TR_CK_KIND_I32) g->alpha = v->u.i32;
    v = obj_field_mut(o, "rotation");
    if (v && v->kind == TR_CK_KIND_F32) g->rotation = v->u.f32;
    v = obj_field_mut(o, "scale");
    if (v && v->kind == TR_CK_KIND_F32) g->scale = v->u.f32;
    v = obj_field_mut(o, "light");
    if (v && v->kind == TR_CK_KIND_F32) g->light = v->u.f32;
    v = obj_field_mut(o, "position");
    if (v && v->kind == TR_CK_KIND_VEC2) {
        g->position[0] = v->u.vec2.x;
        g->position[1] = v->u.vec2.y;
    }
    v = obj_field_mut(o, "velocity");
    if (v && v->kind == TR_CK_KIND_VEC2) {
        g->velocity[0] = v->u.vec2.x;
        g->velocity[1] = v->u.vec2.y;
    }
    v = obj_field_mut(o, "drawOffset");
    if (v && v->kind == TR_CK_KIND_VEC2) {
        g->draw_offset[0] = v->u.vec2.x;
        g->draw_offset[1] = v->u.vec2.y;
    }
    /* Frame is Terraria.DataStructures.SpriteFrame (Gore.cs 33). */
    v = obj_field_mut(o, "Frame");
    if (v && v->kind == TR_CK_KIND_OBJECT) {
        tr_ck_value_t *u;
        u = obj_field_mut(v, "PaddingX");
        if (u && u->kind == TR_CK_KIND_I32) g->frame_padding_x = u->u.i32;
        u = obj_field_mut(v, "PaddingY");
        if (u && u->kind == TR_CK_KIND_I32) g->frame_padding_y = u->u.i32;
        u = obj_field_mut(v, "ColumnCount");
        if (u && u->kind == TR_CK_KIND_U8) g->frame_column_count = u->u8v;
        u = obj_field_mut(v, "RowCount");
        if (u && u->kind == TR_CK_KIND_U8) g->frame_row_count = u->u8v;
        u = obj_field_mut(v, "_currentColumn");
        if (u && u->kind == TR_CK_KIND_U8) g->frame_current_column = u->u8v;
        u = obj_field_mut(v, "_currentRow");
        if (u && u->kind == TR_CK_KIND_U8) g->frame_current_row = u->u8v;
    }
}

/* Write the typed sim->gores pool back into the checkpoint's Main.gore array
 * (store/pack boundary; the tick itself only touches the typed copy). Only
 * [0, tree n) slots are written: the array keeps its load-time length, and
 * entries at or past the count are unchanged since load. */
static void store_gore_state(tr_tick_sim_t *sim)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    int32_t i;

    if (!sim->ck) return;
    f = find_field_mut(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return;
    arr = &f->value;
    for (i = 0; i < arr->n && i <= TR_TICK_CS_MAX_GORE; i++) {
        tr_ck_value_t *o = &arr->u.seq.items[i];
        const tr_tick_gore_t *g = &sim->gores[i];
        tr_ck_value_t *v;

        if (o->kind != TR_CK_KIND_OBJECT)
            continue;
        v = obj_field_mut(o, "active");
        if (v && v->kind == TR_CK_KIND_BOOL) v->b = g->active;
        v = obj_field_mut(o, "sticky");
        if (v && v->kind == TR_CK_KIND_BOOL) v->b = g->sticky;
        v = obj_field_mut(o, "behindTiles");
        if (v && v->kind == TR_CK_KIND_BOOL) v->b = g->behind_tiles;
        v = obj_field_mut(o, "frameCounter");
        if (v && v->kind == TR_CK_KIND_U8) v->u8v = g->frame_counter;
        v = obj_field_mut(o, "type");
        if (v && v->kind == TR_CK_KIND_I32) v->u.i32 = g->type;
        v = obj_field_mut(o, "realType");
        if (v && v->kind == TR_CK_KIND_I32) v->u.i32 = g->real_type;
        v = obj_field_mut(o, "timeLeft");
        if (v && v->kind == TR_CK_KIND_I32) v->u.i32 = g->time_left;
        v = obj_field_mut(o, "alpha");
        if (v && v->kind == TR_CK_KIND_I32) v->u.i32 = g->alpha;
        v = obj_field_mut(o, "rotation");
        if (v && v->kind == TR_CK_KIND_F32) v->u.f32 = g->rotation;
        v = obj_field_mut(o, "scale");
        if (v && v->kind == TR_CK_KIND_F32) v->u.f32 = g->scale;
        v = obj_field_mut(o, "light");
        if (v && v->kind == TR_CK_KIND_F32) v->u.f32 = g->light;
        v = obj_field_mut(o, "position");
        if (v && v->kind == TR_CK_KIND_VEC2) {
            v->u.vec2.x = g->position[0];
            v->u.vec2.y = g->position[1];
        }
        v = obj_field_mut(o, "velocity");
        if (v && v->kind == TR_CK_KIND_VEC2) {
            v->u.vec2.x = g->velocity[0];
            v->u.vec2.y = g->velocity[1];
        }
        v = obj_field_mut(o, "drawOffset");
        if (v && v->kind == TR_CK_KIND_VEC2) {
            v->u.vec2.x = g->draw_offset[0];
            v->u.vec2.y = g->draw_offset[1];
        }
        /* Frame is Terraria.DataStructures.SpriteFrame (Gore.cs 33). */
        v = obj_field_mut(o, "Frame");
        if (v && v->kind == TR_CK_KIND_OBJECT) {
            tr_ck_value_t *u;
            u = obj_field_mut(v, "PaddingX");
            if (u && u->kind == TR_CK_KIND_I32) u->u.i32 = g->frame_padding_x;
            u = obj_field_mut(v, "PaddingY");
            if (u && u->kind == TR_CK_KIND_I32) u->u.i32 = g->frame_padding_y;
            u = obj_field_mut(v, "ColumnCount");
            if (u && u->kind == TR_CK_KIND_U8) u->u8v = g->frame_column_count;
            u = obj_field_mut(v, "RowCount");
            if (u && u->kind == TR_CK_KIND_U8) u->u8v = g->frame_row_count;
            u = obj_field_mut(v, "_currentColumn");
            if (u && u->kind == TR_CK_KIND_U8) u->u8v = g->frame_current_column;
            u = obj_field_mut(v, "_currentRow");
            if (u && u->kind == TR_CK_KIND_U8) u->u8v = g->frame_current_row;
        }
    }
}

tr_tick_gore_t *tr_tick_gore_slot(tr_tick_sim_t *sim, int32_t slot)
{
    if (!sim || slot < 0 || slot > TR_TICK_CS_MAX_GORE)
        return NULL;
    return &sim->gores[slot];
}

/* Main.gore (Terraria.Gore[601]) into typed sim->gores. The tree keeps the
 * live copy until every tick-time user reads the typed fields. */
static void load_gore_pool(tr_tick_sim_t *sim)
{
    tr_ck_field_t *f;
    int32_t i;

    sim->gore_count = 0;
    memset(sim->gores, 0, sizeof(sim->gores));
    f = find_field_mut(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return;
    for (i = 0; i < f->value.n && i <= TR_TICK_CS_MAX_GORE; i++)
        tr_tick_gore_slot_load(sim, i);
}

int tr_tick_sim_load(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint)
{
    int tpon = getenv("TICK_TAPE_TIMING") != NULL;
    double t0 = tpon ? sim_wall_now() : 0.0, t1, t2, t3, t4, t5, t6;
    tr_item_ammo_prop_fresh_reset(sim);
    tr_player_sim_reset(sim);
    if (sim)
        memset(sim->combat_text, 0, sizeof(sim->combat_text));
    int rc;
    if (!sim || !checkpoint) return TR_TICK_ERR_ARG;
    if (!checkpoint->has_rng) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "checkpoint has no random state");
    }
    sim->ck = checkpoint;
    sim->gen_rand_seed = checkpoint->gen_rand_seed;
    sim->last_seed = checkpoint->last_seed;
    sim->err[0] = 0;
    sim->str_n = 0;
    sim->str_used = 0;
    sim->player_count = checkpoint->players.count;
    sim->npc_count = checkpoint->npcs.count;
    sim->projectile_count = checkpoint->projectiles.count;
    if (sim->projectile_count > TR_TICK_SIM_PROJECTILE_CAP) {
        /* A sim with fewer slots than Main.projectile (TR_SLIM_CAPS) holds
         * the first ones; the rest must be inactive, and stay in the tree. */
        int32_t k;
        for (k = TR_TICK_SIM_PROJECTILE_CAP; k < sim->projectile_count; k++) {
            const tr_ck_value_t *o = &checkpoint->projectiles.objects[k];
            const tr_ck_value_t *a = o->kind == TR_CK_KIND_OBJECT ? tr_ck_obj_field_fast((tr_ck_value_t *)o, "active") : NULL;
            if (a && a->kind == TR_CK_KIND_BOOL && a->b)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED active projectile %d past the sim's %d slots", (int)k,
                                        (int)TR_TICK_SIM_PROJECTILE_CAP);
        }
        sim->projectile_count = TR_TICK_SIM_PROJECTILE_CAP;
    }
    sim->item_count = checkpoint->items.count;
    /* Dust customData is not in the checkpoint: every slot starts null. */
    memset(&sim->dust_custom, 0, sizeof(sim->dust_custom));
    /* Typed Main.dust (tick_sim.h): the tree pool is read here, at load,
     * and written back where the sim is stored. */
    rc = tr_world_dust_typed_load(sim);
    if (rc != TR_TICK_OK) return rc;

    tr_rng_seq_reset();
    tr_rng_stream_init(&sim->main_rand, TR_RNG_STREAM_MAIN);
    tr_rng_stream_init(&sim->gen_rand, TR_RNG_STREAM_GEN);
    sim->main_rand.u = checkpoint->main_rand;
    sim->gen_rand.u = checkpoint->gen_rand;
    tr_rng_stream_set_verify(&sim->main_rand, sim->main_draws, TR_TICK_DRAW_CAP);
    tr_rng_stream_set_verify(&sim->gen_rand, sim->gen_draws, TR_TICK_DRAW_CAP);
    tr_rng_stream_set_blocks(&sim->main_rand, sim->main_blocks, 8, TR_TICK_BLOCK_CALLS);
    tr_rng_stream_set_blocks(&sim->gen_rand, sim->gen_blocks, 8, TR_TICK_BLOCK_CALLS);

    rc = load_world(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = load_liquid_state(sim);
    if (rc != TR_TICK_OK) return rc;
    t1 = tpon ? sim_wall_now() : 0.0;
    if (checkpoint->players.objects) {
        rc = load_layout(sim, checkpoint->players.objects, sim->player_count, TR_TICK_SIM_PLAYER_CAP,
                         sim->players, sizeof(sim->players[0]),
                         k_tick_sim_player_bind, k_tick_sim_player_bind_count);
        if (rc != TR_TICK_OK) return rc;
        if (checkpoint->players.shared) {
            /* Shared-tree slots bound the prototype's whoAmI; fix it from
             * each slot's own raw bytes (the decode memo's clone path would
             * have patched the same value into the tree). */
            int32_t k;
            for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
                if (checkpoint->players.shared[k]) {
                    int32_t w = tr_tick_player_pool_who_raw(checkpoint, k);
                    if (w >= 0) sim->players[k].who_am_i = w;
                }
            }
        }
    }
    t2 = tpon ? sim_wall_now() : 0.0;
    if (checkpoint->npcs.objects) {
        rc = load_layout(sim, checkpoint->npcs.objects, sim->npc_count, TR_TICK_SIM_NPC_CAP,
                         sim->npcs, sizeof(sim->npcs[0]),
                         k_tick_sim_npc_bind, k_tick_sim_npc_bind_count);
        if (rc != TR_TICK_OK) return rc;
    }
    t3 = tpon ? sim_wall_now() : 0.0;
    if (checkpoint->projectiles.objects) {
        rc = load_layout(sim, checkpoint->projectiles.objects, sim->projectile_count,
                         TR_TICK_SIM_PROJECTILE_CAP, sim->projectiles, sizeof(sim->projectiles[0]),
                         k_tick_sim_proj_bind, k_tick_sim_proj_bind_count);
        if (rc != TR_TICK_OK) return rc;
    }
    t4 = tpon ? sim_wall_now() : 0.0;
    if (checkpoint->items.objects) {
        rc = load_layout(sim, checkpoint->items.objects, sim->item_count, TR_TICK_SIM_ITEM_CAP,
                         sim->items, sizeof(sim->items[0]),
                         k_tick_sim_item_bind, k_tick_sim_item_bind_count);
        if (rc != TR_TICK_OK) return rc;
    }
    t5 = tpon ? sim_wall_now() : 0.0;
    load_gore_pool(sim);
    pack_fp_fill(sim);
    /* Main.chest typed copy (chest lane). */
    rc = tr_tick_sim_chest_load(sim);
    if (rc != TR_TICK_OK) return rc;
    /* Main.sign typed copy (sign lane). */
    rc = tr_tick_sim_sign_load(sim);
    if (rc != TR_TICK_OK) return rc;
    t6 = tpon ? sim_wall_now() : 0.0;
    /* Collision.cs reads the live Main.tileSolid / tileSolidTop. */
    tr_collision_set_live_tables(sim->world.tile_solid, sim->world.tile_solid_top);
    /* Main.expertMode / masterMode from the identity's game mode when the
     * overrides are null (world/game_mode.c). */
    tr_main_bind_game_mode(sim);
    /* Per-call statics in src/world and src/worldgen (world/update_world.c). */
    tr_world_reset_process_state();
    /* Oracle 0124: a restored drill mount (type 8) gets a fresh
     * DrillMountData as SetMount gives it (Mount.cs 4778-4779, 42-48);
     * the field is schema-skipped. */
    {
        int32_t k;
        for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
            if (sim->players[k].active && sim->players[k].mount.active
                && sim->players[k].mount.type == 8) {
                int32_t b;
                memset(&sim->mount_drill[k], 0, sizeof(sim->mount_drill[0]));
                sim->mount_drill[k].has = 1;
                for (b = 0; b < 8; b++) { /* new DrillBeam(): -1, -1 */
                    sim->mount_drill[k].beams[b].x = -1;
                    sim->mount_drill[k].beams[b].y = -1;
                }
            }
        }
    }
    if (tpon)
        fprintf(stderr, "TIMING sim: world %.3f players %.3f npcs %.3f proj %.3f items %.3f "
                        "pack_fp %.3f total %.3f\n",
                t1 - t0, t2 - t1, t3 - t2, t4 - t3, t5 - t4, t6 - t5, sim_wall_now() - t0);
    return TR_TICK_OK;
}

int tr_tick_sim_store_item(tr_tick_sim_t *sim, tr_ck_value_t *obj, const tr_tick_item_t *it)
{
    if (!sim || !obj || !it)
        return TR_TICK_ERR_ARG;
    if (obj->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "store item: not an object");
    return store_layout(sim, obj, 1, it, sizeof(*it),
                        k_tick_sim_item_bind, k_tick_sim_item_bind_count, NULL, 0);
}

/* Debug: after a store, report typed-backed values that still hold a
 * ck_poison sentinel (a store that skipped them). Walks every slot. */
int32_t tr_tick_sim_poison_residue(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint)
{
    s_poison_check = 1;
    s_poison_found = 0;
    sim->world_proj_id_fp_ready = 0;
    (void)store_world(sim);
    if (checkpoint->players.objects)
        (void)store_layout(sim, checkpoint->players.objects, sim->player_count, sim->players,
                           sizeof(sim->players[0]), k_tick_sim_player_bind,
                           k_tick_sim_player_bind_count, NULL, 0);
    if (checkpoint->npcs.objects)
        (void)store_layout(sim, checkpoint->npcs.objects, sim->npc_count, sim->npcs,
                           sizeof(sim->npcs[0]), k_tick_sim_npc_bind, k_tick_sim_npc_bind_count,
                           NULL, 0);
    if (checkpoint->projectiles.objects)
        (void)store_layout(sim, checkpoint->projectiles.objects, sim->projectile_count,
                           sim->projectiles, sizeof(sim->projectiles[0]), k_tick_sim_proj_bind,
                           k_tick_sim_proj_bind_count, NULL, 0);
    if (checkpoint->items.objects)
        (void)store_layout(sim, checkpoint->items.objects, sim->item_count, sim->items,
                           sizeof(sim->items[0]), k_tick_sim_item_bind, k_tick_sim_item_bind_count,
                           NULL, 0);
    s_poison_check = 0;
    return s_poison_found;
}

int tr_tick_sim_poison(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint, int mask)
{
    uint8_t active[1000];
    int32_t i;
    int rc = TR_TICK_OK;

    if (!sim || !checkpoint || sim->ck != checkpoint) return TR_TICK_ERR_ARG;
    s_poison = 1;
    s_poison_skip_items = (mask & TR_CK_POISON_PLAYER_ITEMS) == 0;
    if (mask & TR_CK_POISON_WORLD)
        rc = store_world(sim);
    /* Each poisoned slot is marked dirty, so the next store rewrites it even
     * if the entity has gone inactive by then. */
#define POISON_LAYOUT(objs, cnt, cap, arr, rows, nrows, dirty) \
    if (rc == TR_TICK_OK && (objs)) { \
        int32_t n = (cnt) > (cap) ? (cap) : (cnt); \
        if (n > (int32_t)sizeof(active)) n = (int32_t)sizeof(active); \
        if (n > (int32_t)sizeof(dirty)) n = (int32_t)sizeof(dirty); \
        for (i = 0; i < n; i++) { \
            active[i] = (arr)[i].active ? 1 : 0; \
            if (active[i]) (dirty)[i] = 1; \
        } \
        rc = store_layout(sim, (objs), n, (arr), sizeof((arr)[0]), (rows), (nrows), \
                          active, n); \
    }
    if (mask & (TR_CK_POISON_PLAYERS | TR_CK_POISON_PLAYER_ITEMS))
    POISON_LAYOUT(checkpoint->players.objects, sim->player_count, TR_TICK_SIM_PLAYER_CAP,
                  sim->players, k_tick_sim_player_bind, k_tick_sim_player_bind_count,
                  checkpoint->player_slot_dirty)
    if (mask & TR_CK_POISON_NPCS)
    POISON_LAYOUT(checkpoint->npcs.objects, sim->npc_count, TR_TICK_SIM_NPC_CAP,
                  sim->npcs, k_tick_sim_npc_bind, k_tick_sim_npc_bind_count,
                  checkpoint->npc_slot_dirty)
    if (mask & TR_CK_POISON_PROJECTILES)
    POISON_LAYOUT(checkpoint->projectiles.objects, sim->projectile_count,
                  TR_TICK_SIM_PROJECTILE_CAP, sim->projectiles, k_tick_sim_proj_bind,
                  k_tick_sim_proj_bind_count, checkpoint->proj_slot_dirty)
    if (mask & TR_CK_POISON_ITEMS)
    POISON_LAYOUT(checkpoint->items.objects, sim->item_count, TR_TICK_SIM_ITEM_CAP,
                  sim->items, k_tick_sim_item_bind, k_tick_sim_item_bind_count,
                  checkpoint->item_slot_dirty)
#undef POISON_LAYOUT
    s_poison = 0;
    s_poison_skip_items = 0;
    /* store_world skips Main.projectileIdentity when its fingerprint is
     * unchanged; make the next store rewrite it. */
    sim->world_proj_id_fp_ready = 0;
    return rc;
}

/* Main.chest typed copy (chest lane). Terraria.Chest is {name, x, y, item}
 * (Chest.cs 11-16) with item an Item[40] whose leaves the tick reads are
 * type, stack, prefix and netID (player/chest.c, find_recipes.c
 * CollectItems). Load copies the occupied slots into sim->chest once; store
 * writes the captured leaves back in place, so any field the tick does not
 * model keeps its tree bytes. */

static tr_ck_value_t *chest_slot_obj(tr_ck_value_t *arr, int32_t i)
{
    tr_ck_value_t *v = &arr->u.seq.items[i];

    if (v->kind == TR_CK_KIND_NULL) return NULL;
    if (v->kind == TR_CK_KIND_NULLABLE) v = v->u.inner;
    if (v && v->kind == TR_CK_KIND_OBJECT) return v;
    return NULL;
}

static int chest_capture_item(tr_tick_chest_item_t *dst, tr_ck_value_t *obj)
{
    tr_ck_value_t *v;

    memset(dst, 0, sizeof(*dst));
    dst->present = 1;
    v = obj_field_mut(obj, "type");
    if (v && v->kind == TR_CK_KIND_I32) dst->type = v->u.i32;
    v = obj_field_mut(obj, "stack");
    if (v && v->kind == TR_CK_KIND_I32) dst->stack = v->u.i32;
    v = obj_field_mut(obj, "prefix");
    if (v && v->kind == TR_CK_KIND_I32) dst->prefix = v->u.i32;
    v = obj_field_mut(obj, "netID");
    if (v && v->kind == TR_CK_KIND_I32) dst->net_id = v->u.i32;
    return TR_TICK_OK;
}

/* Capture one occupied Main.chest slot (x, y, name, the item leaves the tick
 * reads) into a typed entry. Shared by load and recapture. */
static int chest_capture_slot(tr_tick_sim_t *sim, tr_ck_value_t *obj, int32_t i,
                              tr_tick_chest_t *c)
{
    tr_ck_value_t *v;
    int32_t j;

    memset(c, 0, sizeof(*c));
    c->index = i;
    v = obj_field_mut(obj, "x");
    if (!v || v->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest[%d].x missing (chest load)", (int)i);
    c->x = v->u.i32;
    v = obj_field_mut(obj, "y");
    if (!v || v->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest[%d].y missing (chest load)", (int)i);
    c->y = v->u.i32;
    v = obj_field_mut(obj, "frameCounter");
    if (!v || v->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest[%d] frame fields (chest load)", (int)i);
    c->frame_counter = v->u.i32;
    v = obj_field_mut(obj, "eatingAnimationTime");
    if (!v || v->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest[%d] frame fields (chest load)", (int)i);
    c->eating_animation_time = v->u.i32;
    v = obj_field_mut(obj, "frame");
    if (!v || v->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest[%d] frame fields (chest load)", (int)i);
    c->frame = v->u.i32;
    v = obj_field_mut(obj, "name");
    if (v && v->kind == TR_CK_KIND_STRING && v->u.str.len > 0) {
        if (v->u.str.len > TR_TICK_SIM_CHEST_NAME_MAX)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest name too long (chest load)");
        c->has_name = 1;
        c->name_len = (uint8_t)v->u.str.len;
        memcpy(c->name, v->u.str.ptr, (size_t)v->u.str.len);
    }
    v = obj_field_mut(obj, "item");
    if (v && v->kind == TR_CK_KIND_NULLABLE) v = v->u.inner;
    if (!v || v->kind == TR_CK_KIND_NULL) return TR_TICK_OK;
    if (v->kind != TR_CK_KIND_ARRAY && v->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest[%d].item is not an array (chest load)",
                                (int)i);
    c->has_items = 1;
    for (j = 0; j < v->n && j < TR_TICK_SIM_CHEST_SLOTS; j++) {
        tr_ck_value_t *it = chest_slot_obj(v, j);

        if (!it) continue;
        if (chest_capture_item(&c->item[j], it) != TR_TICK_OK)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest[%d].item[%d] capture (chest load)",
                                    (int)i, (int)j);
    }
    return TR_TICK_OK;
}

int tr_tick_sim_chest_load(tr_tick_sim_t *sim)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    int32_t i, n;
    int rc;

    if (!sim) return TR_TICK_ERR_ARG;
    memset(&sim->chest, 0, sizeof(sim->chest));
    if (!sim->ck) return TR_TICK_OK;
    f = find_field_mut(&sim->ck->bin_section[3], "Main.chest");
    if (!f || f->value.kind == TR_CK_KIND_NULL) return TR_TICK_OK;
    if (f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest is not an array (chest load)");
    arr = &f->value;
    n = arr->n;
    if (n > 8000) n = 8000;
    sim->chest.n = n;
    for (i = 0; i < n; i++) {
        tr_ck_value_t *obj = chest_slot_obj(arr, i);
        tr_tick_chest_t *c;

        if (!obj) continue;
        if (sim->chest.used >= TR_TICK_SIM_CHEST_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest exceeds the typed cap (chest load)");
        c = &sim->chest.slot[sim->chest.used++];
        rc = chest_capture_slot(sim, obj, i, c);
        if (rc != TR_TICK_OK) return rc;
    }
    return TR_TICK_OK;
}

/* Re-capture one Main.chest slot from the tree after a tree-side write
 * (chest lane, intermediate step: writers still store through the tree while
 * the readers read the typed copy). A slot the write turned null
 * (Chest.DestroyChest Chest.cs 922) drops the typed entry; a slot the write
 * filled (Chest.AfterPlacement_Hook Chest.cs:797) inserts it in index
 * order. */
int tr_tick_sim_chest_recapture(tr_tick_sim_t *sim, int32_t index)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr, *obj;
    tr_tick_chest_t *c = NULL;
    int32_t pos, k = 0;
    int rc;

    if (!sim) return TR_TICK_ERR_ARG;
    if (!sim->ck) return TR_TICK_OK;
    f = find_field_mut(&sim->ck->bin_section[3], "Main.chest");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest missing (chest recapture)");
    arr = &f->value;
    if (index < 0 || index >= arr->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest[%d] out of range (chest recapture)",
                                (int)index);
    for (k = 0; k < sim->chest.used; k++) {
        if (sim->chest.slot[k].index == index) {
            c = &sim->chest.slot[k];
            break;
        }
    }
    obj = chest_slot_obj(arr, index);
    if (!obj) {
        if (c) {
            memmove(c, c + 1, (size_t)(sim->chest.used - k - 1) * sizeof(*c));
            sim->chest.used--;
        }
        return TR_TICK_OK;
    }
    if (!c) {
        if (sim->chest.used >= TR_TICK_SIM_CHEST_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest exceeds the typed cap (chest recapture)");
        for (pos = 0; pos < sim->chest.used && sim->chest.slot[pos].index < index; pos++)
            ;
        memmove(&sim->chest.slot[pos + 1], &sim->chest.slot[pos],
                (size_t)(sim->chest.used - pos) * sizeof(sim->chest.slot[0]));
        sim->chest.used++;
        c = &sim->chest.slot[pos];
    }
    rc = chest_capture_slot(sim, obj, index, c);
    if (rc != TR_TICK_OK) return rc;
    return TR_TICK_OK;
}

/* Player.PurgeDD2EnergyCrystals over one world chest (Player.cs:25360-25393):
 * Etherian Mana (3822) in the open chest turns to air. The live state comes
 * from the typed copy (no per-tick tree read); the turn-to-air write mirrors
 * through the tree item object, then the typed slot is zeroed so the next
 * store agrees. */
int tr_tick_sim_chest_purge_dd2(tr_tick_sim_t *sim, int32_t index)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr, *obj, *items;
    tr_tick_chest_t *c;
    int32_t j, rc;

    if (!sim) return TR_TICK_ERR_ARG;
    c = tr_tick_sim_chest_at(sim, index);
    if (!c || !c->has_items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PurgeDD2EnergyCrystals container Player.cs:25360");
    f = find_field_mut(&sim->ck->bin_section[3], "Main.chest");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY) {
        if (sim->ck->bin_section[3].field_count == 0) {
            /* Pure-C generated world without a C# checkpoint tree: purge
             * DD2 Energy Crystals (3822) directly in the typed chest array. */
            for (j = 0; j < 40; j++) {
                tr_tick_chest_item_t *ti = &c->item[j];
                if (ti->present && ti->stack > 0 && ti->type == 3822) {
                    ti->type = 0;
                    ti->stack = 0;
                    ti->prefix = 0;
                    ti->net_id = 0;
                    sim->chest.dirty = 1;
                }
            }
            return TR_TICK_OK;
        }
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest missing (chest purge)");
    }
    arr = &f->value;
    if (index < 0 || index >= arr->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest[%d] out of range (chest purge)",
                                (int)index);
    obj = chest_slot_obj(arr, index);
    if (!obj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest[%d] lost (chest purge)", (int)index);
    items = obj_field_mut(obj, "item");
    if (items && items->kind == TR_CK_KIND_NULLABLE) items = items->u.inner;
    if (!items || items->kind != TR_CK_KIND_ARRAY || items->n < 40)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PurgeDD2EnergyCrystals container Player.cs:25360");
    for (j = 0; j < 40; j++) {
        tr_tick_chest_item_t *ti = &c->item[j];
        tr_tick_item_t it;
        tr_ck_value_t *io;

        if (!ti->present)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED PurgeDD2EnergyCrystals chest item Player.cs:25360");
        if (ti->stack <= 0 || ti->type != 3822)
            continue;
        io = chest_slot_obj(items, j);
        if (!io)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest[%d].item[%d] lost (chest purge)",
                                    (int)index, (int)j);
        rc = tr_tick_sim_load_item_object(sim, io, &it);
        if (rc != TR_TICK_OK)
            return rc;
        /* Item.TurnToAir(fullReset: false). Item.cs:50735. */
        it.type = 0;
        it.stack = 0;
        it.prefix = 0;
        it.net_id = 0;
        it.dye = 0;
        it.shoot = 0;
        it.mount_type = -1;
        it.active = 0;
        rc = tr_tick_sim_store_item_object(sim, &it, io);
        if (rc != TR_TICK_OK)
            return rc;
        ti->type = 0;
        ti->stack = 0;
        ti->prefix = 0;
        ti->net_id = 0;
        sim->chest.dirty = 1;
    }
    return TR_TICK_OK;
}

int tr_tick_sim_chest_store(tr_tick_sim_t *sim)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    int32_t k;

    if (!sim) return TR_TICK_ERR_ARG;
    if (!sim->chest.dirty) return TR_TICK_OK;
    if (!sim->ck) return TR_TICK_ERR_ARG;
    f = find_field_mut(&sim->ck->bin_section[3], "Main.chest");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.chest missing on typed store");
    arr = &f->value;
    for (k = 0; k < sim->chest.used; k++) {
        const tr_tick_chest_t *c = &sim->chest.slot[k];
        tr_ck_value_t *obj;
        tr_ck_value_t *v;
        int32_t j;

        if (c->index >= arr->n)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest typed slot out of range (chest store)");
        obj = chest_slot_obj(arr, c->index);
        if (!obj)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest typed slot lost (chest store)");
        v = obj_field_mut(obj, "x");
        if (!v || v->kind != TR_CK_KIND_I32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest[%d].x leaf (chest store)", (int)c->index);
        v->u.i32 = c->x;
        v = obj_field_mut(obj, "y");
        if (!v || v->kind != TR_CK_KIND_I32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest[%d].y leaf (chest store)", (int)c->index);
        v->u.i32 = c->y;
        /* Frame leaves (UpdateChestFrames Chest.cs:3418). */
        v = obj_field_mut(obj, "frameCounter");
        if (!v || v->kind != TR_CK_KIND_I32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest[%d].frameCounter leaf (chest store)",
                                    (int)c->index);
        v->u.i32 = c->frame_counter;
        v = obj_field_mut(obj, "eatingAnimationTime");
        if (!v || v->kind != TR_CK_KIND_I32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest[%d].eatingAnimationTime leaf (chest store)",
                                    (int)c->index);
        v->u.i32 = c->eating_animation_time;
        v = obj_field_mut(obj, "frame");
        if (!v || v->kind != TR_CK_KIND_I32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.chest[%d].frame leaf (chest store)", (int)c->index);
        v->u.i32 = c->frame;
        /* Name write-back is length-preserving for now: a rename (probe
         * chest_name is the only writer) still stores through the tree. */
        v = obj_field_mut(obj, "name");
        if (c->has_name) {
            if (!v || v->kind != TR_CK_KIND_STRING || v->u.str.len != c->name_len
                || memcmp(v->u.str.ptr, c->name, c->name_len) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.chest[%d].name changed (chest store)",
                                        (int)c->index);
        }
        v = obj_field_mut(obj, "item");
        if (v && v->kind == TR_CK_KIND_NULLABLE) v = v->u.inner;
        if (!v || v->kind == TR_CK_KIND_NULL) continue;
        for (j = 0; j < v->n && j < TR_TICK_SIM_CHEST_SLOTS; j++) {
            tr_ck_value_t *it;
            tr_ck_value_t *leaf;
            const tr_tick_chest_item_t *ti = &c->item[j];

            if (!ti->present) continue;
            it = chest_slot_obj(v, j);
            if (!it)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.chest[%d].item[%d] leaf (chest store)",
                                        (int)c->index, (int)j);
            leaf = obj_field_mut(it, "type");
            if (leaf && leaf->kind == TR_CK_KIND_I32) {
                leaf->u.i32 = ti->type;
            }
            leaf = obj_field_mut(it, "stack");
            if (leaf && leaf->kind == TR_CK_KIND_I32) {
                leaf->u.i32 = ti->stack;
            }
            leaf = obj_field_mut(it, "prefix");
            if (leaf && leaf->kind == TR_CK_KIND_I32) leaf->u.i32 = ti->prefix;
            leaf = obj_field_mut(it, "netID");
            if (leaf && leaf->kind == TR_CK_KIND_I32) leaf->u.i32 = ti->net_id;
        }
    }
    /* The tree now matches the typed copy again. */
    sim->chest.dirty = 0;
    return TR_TICK_OK;
}

/* Main.sign typed copy (sign lane). Terraria.Sign is {x, y, text}
 * (Sign.cs 5-9) and Main.sign is a Sign[1000] (Sign.maxSigns Sign.cs 3).
 * Load copies the occupied slots into sim->sign once; store writes the
 * captured leaves back in place, so any field the tick does not model keeps
 * its tree bytes. New objects (Sign.ReadSign CreateIfMissing Sign.cs 46-56)
 * are built here, into the same field blocks the tick-time builders used
 * (per-sim pool 27). */

static const char k_sign_type[] = "Terraria.Sign";
static const char *const k_sign_names[] = { "text", "x", "y" };

static tr_tick_sign_t *sign_typed(tr_tick_sim_t *sim, int32_t index)
{
    int32_t k;

    for (k = 0; k < sim->sign.used; k++)
        if (sim->sign.slot[k].index == index)
            return &sim->sign.slot[k];
    return NULL;
}

tr_tick_sign_t *tr_tick_sim_sign_at(tr_tick_sim_t *sim, int32_t index)
{
    if (!sim)
        return NULL;
    if (!sim->sign.present || index < 0 || index >= sim->sign.n)
        return NULL;
    return sign_typed(sim, index);
}

int tr_tick_sim_sign_load(tr_tick_sim_t *sim)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    int32_t i, n;
    uint8_t template_seen = 0;

    if (!sim) return TR_TICK_ERR_ARG;
    memset(&sim->sign, 0, sizeof(sim->sign));
    if (!sim->ck) return TR_TICK_OK;
    f = find_field_mut(&sim->ck->bin_section[3], "Main.sign");
    if (!f || f->value.kind == TR_CK_KIND_NULL) return TR_TICK_OK;
    if (f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.sign is not an array (sign load)");
    arr = &f->value;
    n = arr->n;
    if (n > TR_TICK_SIM_SIGN_MAX) n = TR_TICK_SIM_SIGN_MAX;
    sim->sign.present = 1;
    sim->sign.n = n;
    for (i = 0; i < n; i++) {
        tr_ck_value_t *v = &arr->u.seq.items[i];
        tr_ck_value_t *t;
        tr_tick_sign_t *s;

        if (v->kind == TR_CK_KIND_NULL) {
            sim->sign.null_mask[i >> 3] |= (uint8_t)(1u << (i & 7));
            continue;
        }
        if (v->kind == TR_CK_KIND_NULLABLE) v = v->u.inner;
        if (!v || v->kind != TR_CK_KIND_OBJECT) continue;
        if (sim->sign.used >= TR_TICK_SIM_SIGN_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.sign exceeds the typed cap (sign load)");
        s = &sim->sign.slot[sim->sign.used++];
        memset(s, 0, sizeof(*s));
        s->index = i;
        s->in_tree = 1;
        t = obj_field_mut(v, "x");
        if (t && t->kind == TR_CK_KIND_I32) s->x = t->u.i32;
        else s->has_pos = 0;
        t = obj_field_mut(v, "y");
        if (t && t->kind == TR_CK_KIND_I32) s->y = t->u.i32;
        else s->has_pos = 0;
        t = obj_field_mut(v, "text");
        if (t && t->kind == TR_CK_KIND_STRING) {
            s->text_ok = 1;
            if (t->u.str.len > 0) {
                if (t->u.str.len > TR_TICK_SIM_SIGN_TEXT_MAX)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.sign text too long (sign load)");
                s->text_len = t->u.str.len;
                memcpy(s->text, t->u.str.ptr, (size_t)t->u.str.len);
            }
        }
        /* Template identity for store-time builds: the first object of the
         * array (Sign.cs 46-56 aliases its names). */
        if (!template_seen) {
            template_seen = 1;
            if (v->n == 3 && v->u.object.names) {
                sim->sign.template_names = v->u.object.names;
                sim->sign.template_type = v->u.object.type_name;
                sim->sign.template_type_len = v->u.object.type_len;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_tick_sim_sign_claim(tr_tick_sim_t *sim, int32_t x, int32_t y,
                           int32_t *out)
{
    tr_tick_sign_t *s;
    int32_t k, pos;

    if (!sim || !out) return TR_TICK_ERR_ARG;
    *out = -1;
    if (!sim->sign.present || sim->sign.n < TR_TICK_SIM_SIGN_MAX)
        return TR_TICK_OK; /* sign limit reached: ReadSign stays -1 */
    for (k = 0; k < TR_TICK_SIM_SIGN_MAX; k++) {
        if (sim->sign.null_mask[k >> 3] & (uint8_t)(1u << (k & 7)))
            break;
    }
    if (k >= TR_TICK_SIM_SIGN_MAX)
        return TR_TICK_OK; /* no null slot: ReadSign stays -1 */
    if (sim->sign.used >= TR_TICK_SIM_SIGN_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.sign exceeds the typed cap (sign claim)");
    /* Keep the table in Main.sign index order (scans return the first
     * match). */
    for (pos = 0; pos < sim->sign.used && sim->sign.slot[pos].index < k; pos++)
        ;
    memmove(&sim->sign.slot[pos + 1], &sim->sign.slot[pos],
            (size_t)(sim->sign.used - pos) * sizeof(sim->sign.slot[0]));
    sim->sign.used++;
    s = &sim->sign.slot[pos];
    memset(s, 0, sizeof(*s));
    s->index = k;
    s->x = x;
    s->y = y;
    s->has_pos = 1;
    s->text_ok = 1; /* the built object starts with text = "" (Sign.cs 56) */
    s->in_tree = 0;
    sim->sign.null_mask[k >> 3] &= (uint8_t)~(1u << (k & 7));
    sim->sign.dirty = 1;
    *out = k;
    return TR_TICK_OK;
}

int tr_tick_sim_sign_store(tr_tick_sim_t *sim)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t (*fields_pool)[3];
    int32_t k;

    if (!sim) return TR_TICK_ERR_ARG;
    if (!sim->sign.dirty) return TR_TICK_OK;
    if (!sim->ck) return TR_TICK_ERR_ARG;
    f = find_field_mut(&sim->ck->bin_section[3], "Main.sign");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.sign missing on typed store");
    arr = &f->value;
    fields_pool = tr_tick_sim_pool(sim, 27, sizeof(tr_ck_value_t)
                                   * TR_TICK_SIM_SIGN_MAX * 3);
    for (k = 0; k < sim->sign.used; k++) {
        tr_tick_sign_t *s = &sim->sign.slot[k];
        tr_ck_value_t *obj;

        if (s->index >= arr->n)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.sign typed slot out of range (sign store)");
        if (!s->in_tree) {
            /* Build the object the tick claimed (Sign.ReadSign
             * CreateIfMissing Sign.cs 46-56). One field block per slot in
             * pool 27: a shared block would alias later claims. */
            tr_ck_value_t *fields;
            const char **names;
            int32_t m;

            if (!fields_pool)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "sign fields pool (sign store)");
            obj = &arr->u.seq.items[s->index];
            obj->kind = TR_CK_KIND_OBJECT;
            obj->n = 3;
            if (sim->sign.template_names) {
                obj->u.object.type_name = sim->sign.template_type;
                obj->u.object.type_len = sim->sign.template_type_len;
                names = sim->sign.template_names;
            } else {
                obj->u.object.type_name = k_sign_type;
                obj->u.object.type_len = (int32_t)(sizeof(k_sign_type) - 1);
                names = (const char **)k_sign_names;
            }
            obj->u.object.names = names;
            fields = fields_pool[s->index];
            obj->u.object.fields = fields;
            memset(fields, 0, sizeof(fields_pool[s->index]));
            for (m = 0; m < 3; m++) {
                const char *nm = names[m];

                if (nm && strcmp(nm, "text") == 0) {
                    fields[m].kind = TR_CK_KIND_STRING;
                    fields[m].u.str.ptr = s->text_len > 0 ? s->text : "";
                    fields[m].u.str.len = s->text_len;
                } else if (nm && strcmp(nm, "x") == 0) {
                    fields[m].kind = TR_CK_KIND_I32;
                    fields[m].u.i32 = s->x;
                } else if (nm && strcmp(nm, "y") == 0) {
                    fields[m].kind = TR_CK_KIND_I32;
                    fields[m].u.i32 = s->y;
                }
            }
            s->in_tree = 1;
            continue;
        }
        /* Sign.TextSign (Sign.cs 66-71) is the only writer of an in-tree
         * slot's leaves. */
        if (!s->text_touched) continue;
        obj = &arr->u.seq.items[s->index];
        if (obj->kind == TR_CK_KIND_NULLABLE) obj = obj->u.inner;
        if (!obj || obj->kind != TR_CK_KIND_OBJECT)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.sign typed slot lost (sign store)");
        obj = obj_field_mut(obj, "text");
        if (!obj || obj->kind != TR_CK_KIND_STRING)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.sign[%d].text leaf (sign store)",
                                    (int)s->index);
        obj->u.str.ptr = s->text_len > 0 ? s->text : "";
        obj->u.str.len = s->text_len;
    }
    /* The tree now matches the typed copy again. */
    sim->sign.dirty = 0;
    return TR_TICK_OK;
}

int tr_tick_sim_store(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint)
{
    tr_ck_field_t *mr;
    tr_ck_field_t *gr;
    int rc;
    if (!sim || !checkpoint) return TR_TICK_ERR_ARG;
    sim->store_epoch++;
    if (sim->ck != checkpoint) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "store checkpoint is not the loaded checkpoint");
    }
    /* Main.chest typed copy writes back before any pack or digest reads the
     * tree (chest lane). */
    rc = tr_tick_sim_chest_store(sim);
    if (rc != TR_TICK_OK) return rc;
    /* Main.sign typed copy writes back before any pack or digest reads the
     * tree (sign lane). */
    rc = tr_tick_sim_sign_store(sim);
    if (rc != TR_TICK_OK) return rc;
    checkpoint->main_rand = sim->main_rand.u;
    checkpoint->gen_rand = sim->gen_rand.u;
    checkpoint->gen_rand_seed = sim->gen_rand_seed;
    checkpoint->last_seed = sim->last_seed;
    mr = find_field_mut(&checkpoint->bin_section[5], "Main._rand");
    gr = find_field_mut(&checkpoint->bin_section[5], "WorldGen._genRand");
    if (!mr || !gr) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "random objects missing on store");
    }
    if (store_urand(&mr->value, &sim->main_rand.u) != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot write Main._rand");
    }
    if (store_urand(&gr->value, &sim->gen_rand.u) != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "cannot write WorldGen._genRand");
    }
    pack_fp_mark(sim, checkpoint);
    {
        int32_t si;
        int32_t sn;
        sn = sim->player_count;
        if (sn > TR_TICK_SIM_PLAYER_CAP) sn = TR_TICK_SIM_PLAYER_CAP;
        if (sn > (int32_t)sizeof(checkpoint->player_slot_dirty))
            sn = (int32_t)sizeof(checkpoint->player_slot_dirty);
        for (si = 0; si < sn; si++) {
            if (sim->players[si].active)
                checkpoint->player_slot_dirty[si] = 1;
        }
        sn = sim->npc_count;
        if (sn > TR_TICK_SIM_NPC_CAP) sn = TR_TICK_SIM_NPC_CAP;
        if (sn > (int32_t)sizeof(checkpoint->npc_slot_dirty))
            sn = (int32_t)sizeof(checkpoint->npc_slot_dirty);
        for (si = 0; si < sn; si++) {
            if (sim->npcs[si].active)
                checkpoint->npc_slot_dirty[si] = 1;
        }
        sn = sim->projectile_count;
        if (sn > TR_TICK_SIM_PROJECTILE_CAP) sn = TR_TICK_SIM_PROJECTILE_CAP;
        if (sn > (int32_t)sizeof(checkpoint->proj_slot_dirty))
            sn = (int32_t)sizeof(checkpoint->proj_slot_dirty);
        for (si = 0; si < sn; si++) {
            if (sim->projectiles[si].active)
                checkpoint->proj_slot_dirty[si] = 1;
        }
        sn = sim->item_count;
        if (sn > TR_TICK_SIM_ITEM_CAP) sn = TR_TICK_SIM_ITEM_CAP;
        if (sn > (int32_t)sizeof(checkpoint->item_slot_dirty))
            sn = (int32_t)sizeof(checkpoint->item_slot_dirty);
        for (si = 0; si < sn; si++) {
            if (sim->items[si].active)
                checkpoint->item_slot_dirty[si] = 1;
        }
    }
    rc = store_world(sim);
    if (rc != TR_TICK_OK) return rc;
    store_liquid_state(sim);
    /* Typed Main.dust back into the tree's collections pool before the
     * statelog or digest re-encodes the section (dust_update.c). */
    rc = tr_world_dust_typed_store(sim);
    if (rc != TR_TICK_OK) return rc;
    store_gore_state(sim);
    if (checkpoint->players.objects) {
        rc = store_layout(sim, checkpoint->players.objects, sim->player_count,
                          sim->players, sizeof(sim->players[0]),
                          k_tick_sim_player_bind, k_tick_sim_player_bind_count,
                          checkpoint->player_slot_dirty,
                          (int32_t)sizeof(checkpoint->player_slot_dirty));
        if (rc != TR_TICK_OK) return rc;
    }
    if (checkpoint->npcs.objects) {
        rc = store_layout(sim, checkpoint->npcs.objects, sim->npc_count,
                          sim->npcs, sizeof(sim->npcs[0]),
                          k_tick_sim_npc_bind, k_tick_sim_npc_bind_count,
                          checkpoint->npc_slot_dirty,
                          (int32_t)sizeof(checkpoint->npc_slot_dirty));
        if (rc != TR_TICK_OK) return rc;
    }
    if (checkpoint->projectiles.objects) {
        rc = store_layout(sim, checkpoint->projectiles.objects, sim->projectile_count,
                          sim->projectiles, sizeof(sim->projectiles[0]),
                          k_tick_sim_proj_bind, k_tick_sim_proj_bind_count,
                          checkpoint->proj_slot_dirty,
                          (int32_t)sizeof(checkpoint->proj_slot_dirty));
        if (rc != TR_TICK_OK) return rc;
    }
    if (checkpoint->items.objects) {
        rc = store_layout(sim, checkpoint->items.objects, sim->item_count,
                          sim->items, sizeof(sim->items[0]),
                          k_tick_sim_item_bind, k_tick_sim_item_bind_count,
                          checkpoint->item_slot_dirty,
                          (int32_t)sizeof(checkpoint->item_slot_dirty));
        if (rc != TR_TICK_OK) return rc;
    }
    return TR_TICK_OK;
}

tr_ck_value_t *tr_tick_sim_world_field(tr_tick_sim_t *sim, const char *name)
{
    tr_ck_field_t *f;
    if (!sim || !sim->ck || !name)
        return NULL;
    f = find_field_mut(&sim->ck->bin_section[0], name);
    if (!f)
        return NULL;
    return &f->value;
}

tr_ck_value_t *tr_tick_sim_player_inventory_item(tr_tick_sim_t *sim, int32_t player_slot,
                                                int32_t inv_slot)
{
    tr_ck_value_t *pl;
    tr_ck_value_t *inv;
    if (!sim || !sim->ck || !sim->ck->players.objects)
        return NULL;
    if (player_slot < 0 || player_slot >= sim->player_count
        || player_slot >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    if (sim->ck->players.lazy_pending
        && tr_tick_player_pool_decode(sim->ck, player_slot) != TR_TICK_OK)
        return NULL;
    pl = &sim->ck->players.objects[player_slot];
    inv = obj_field_mut(pl, "inventory");
    if (!inv || (inv->kind != TR_CK_KIND_ARRAY && inv->kind != TR_CK_KIND_LIST))
        return NULL;
    if (inv_slot < 0 || inv_slot >= inv->n)
        return NULL;
    return &inv->u.seq.items[inv_slot];
}

int tr_tick_sim_load_item_object(tr_tick_sim_t *sim, tr_ck_value_t *obj, tr_tick_item_t *dst)
{
    if (!sim || !obj || !dst)
        return TR_TICK_ERR_ARG;
    if (obj->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "item object is not an object");
    memset(dst, 0, sizeof(*dst));
    return load_layout(sim, obj, 1, 1, dst, sizeof(*dst),
                       k_tick_sim_item_bind, k_tick_sim_item_bind_count);
}

int tr_tick_sim_store_item_object(tr_tick_sim_t *sim, const tr_tick_item_t *src, tr_ck_value_t *obj)
{
    if (!sim || !src || !obj)
        return TR_TICK_ERR_ARG;
    if (obj->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "item object is not an object");
    return store_layout(sim, obj, 1, src, sizeof(*src),
                        k_tick_sim_item_bind, k_tick_sim_item_bind_count, NULL, 0);
}
