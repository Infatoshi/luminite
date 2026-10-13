/* tg_tiles.h: the world's five tile arrays on the device, as one read-only
 * base world shared by every env plus each env's own changed tiles.
 *
 * gen_full.py gives tr_world_t (world.h) these column types in device code
 * only: tg_col<T, F> is one pointer, like the T * it stands for, so the
 * struct layout (and the checkpoint the CPU exports) does not change. An
 * index returns an element proxy: a read takes the env's copy of the tile
 * if it has one, else the base; a write (or taking the element's address)
 * first copies the whole tile record from the base into the env's table.
 * A column whose pointer is not the shared base (any other world) is a
 * plain array.
 *
 * The env's table (tg_tiles_t): open addressing on tile id + 1, each key
 * stored with its record, at most half full; a full table ends the env
 * (cold site 4).
 * One bit per 64-tile column run (chunk) marks runs with any copied tile,
 * so a read of an untouched run goes straight to the base. full_gpu.cu owns the
 * tables (one per env thread, found from tg_tc in constant memory).
 */
#ifndef TG_TILES_H
#define TG_TILES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __CUDACC__

typedef struct {
    uint16_t tt, wt;
    tr_liquid_t liq;
    uint8_t vis, pad;
    tr_tile_state_t st;
} tg_tile_rec_t;

/* One table slot: the key and its record together, so a hit costs one
 * memory round trip, not two. 20 bytes. */
typedef struct {
    uint32_t key;            /* 0 empty, else tile id + 1 */
    tg_tile_rec_t r;
} tg_tile_slot_t;

/* Per env: its slots and chunk flags (host bookkeeping), and its record
 * count (the device's only per-env header field). */
typedef struct {
    tg_tile_slot_t *slots;   /* cap slots */
    uint8_t *chunk;          /* a bit per 64-tile run: 1 if it has a copied tile */
    uint32_t cap, n;         /* cap is a power of two */
} tg_tiles_t;

/* What every env's lookup needs, the same for all envs: constant memory,
 * so a lookup starts from registers and the constant cache instead of a
 * chain of loads. Env e's slots are slots + e * cap and its run bits
 * chunk + e * chunk_n bytes (full_gpu.cu allocates them that way). */
typedef struct {
    const uint16_t *b_tt, *b_wt;
    const tr_liquid_t *b_liq;
    const uint8_t *b_vis;
    const tr_tile_state_t *b_st;
    tg_tile_slot_t *slots;
    uint8_t *chunk;
    tg_tiles_t *tables;
    uint32_t cap, chunk_n;
} tg_tiles_c_t;

extern __constant__ tg_tiles_c_t tg_tc;

#ifdef __CUDA_ARCH__
__device__ static inline uint32_t tg_env(void)
{
    return blockIdx.x * blockDim.x + threadIdx.x;
}

/* Whether env e has copied a tile of 64-tile run r. */
__device__ static inline int tg_run_copied(size_t e, uint32_t r)
{
    return (tg_tc.chunk[e * tg_tc.chunk_n + (r >> 3)] >> (r & 7u)) & 1u;
}

__device__ static inline tg_tile_rec_t *tg_tiles_find(uint32_t id)
{
    size_t e = tg_env();
    if (!tg_run_copied(e, id >> 6))
        return nullptr;
    uint32_t m = tg_tc.cap - 1, h = (id * 2654435761u) & m;
    tg_tile_slot_t *slots = tg_tc.slots + e * tg_tc.cap;
    for (;;) {
        uint32_t k = slots[h].key;
        if (k == id + 1)
            return &slots[h].r;
        if (!k)
            return nullptr;
        h = (h + 1) & m;
    }
}

/* The env's record of tile id, copied from the base on first use. */
__device__ static inline tg_tile_rec_t *tg_tiles_get(uint32_t id)
{
    size_t e = tg_env();
    uint32_t m = tg_tc.cap - 1, h = (id * 2654435761u) & m;
    tg_tile_slot_t *slots = tg_tc.slots + e * tg_tc.cap;
    for (;;) {
        uint32_t k = slots[h].key;
        if (k == id + 1)
            return &slots[h].r;
        if (!k)
            break;
        h = (h + 1) & m;
    }
    tg_tiles_t *T = &tg_tc.tables[e];
    if (2 * (T->n + 1) > tg_tc.cap)
        tg_cold(4u);
    T->n++;
    slots[h].key = id + 1;
    tg_tile_rec_t *r = &slots[h].r;
    r->tt = tg_tc.b_tt[id];
    r->wt = tg_tc.b_wt[id];
    r->liq = tg_tc.b_liq[id];
    r->vis = tg_tc.b_vis[id];
    r->pad = 0;
    r->st = tg_tc.b_st[id];
    tg_tc.chunk[e * tg_tc.chunk_n + (id >> 9)] |= (uint8_t)(1u << ((id >> 6) & 7u));
    return r;
}

/* Field F of the record / of the base: 0 tile_type, 1 wall_type, 2 liquid,
 * 3 visibility, 4 state. */
template <int F> struct tg_fld;
template <> struct tg_fld<0> {
    __device__ static uint16_t *rec(tg_tile_rec_t *r) { return &r->tt; }
    __device__ static const uint16_t *base() { return tg_tc.b_tt; }
};
template <> struct tg_fld<1> {
    __device__ static uint16_t *rec(tg_tile_rec_t *r) { return &r->wt; }
    __device__ static const uint16_t *base() { return tg_tc.b_wt; }
};
template <> struct tg_fld<2> {
    __device__ static tr_liquid_t *rec(tg_tile_rec_t *r) { return &r->liq; }
    __device__ static const tr_liquid_t *base() { return tg_tc.b_liq; }
};
template <> struct tg_fld<3> {
    __device__ static uint8_t *rec(tg_tile_rec_t *r) { return &r->vis; }
    __device__ static const uint8_t *base() { return tg_tc.b_vis; }
};
template <> struct tg_fld<4> {
    __device__ static tr_tile_state_t *rec(tg_tile_rec_t *r) { return &r->st; }
    __device__ static const tr_tile_state_t *base() { return tg_tc.b_st; }
};

/* Where element i of column p is read from / written to. */
template <class T, int F> __device__ static inline const T *tg_rd(T *p, size_t i)
{
    if ((const T *)p == tg_fld<F>::base()) {
        tg_tile_rec_t *r = tg_tiles_find((uint32_t)i);
        if (r)
            return tg_fld<F>::rec(r);
    }
    return p + i;
}

template <class T, int F> __device__ static inline T *tg_wr(T *p, size_t i)
{
    if ((const T *)p == tg_fld<F>::base())
        return tg_fld<F>::rec(tg_tiles_get((uint32_t)i));
    return p + i;
}

/* A scalar element, or member M at byte offset O of a struct element S. */
template <class S, int F, class M, size_t O> struct tg_ref {
    S *p;
    size_t i;
    __device__ const M *rd() const { return (const M *)((const char *)tg_rd<S, F>(p, i) + O); }
    __device__ M *wr() const { return (M *)((char *)tg_wr<S, F>(p, i) + O); }
    __device__ operator M() const { return *rd(); }
    __device__ M operator=(M v) const { *wr() = v; return v; }
    __device__ M operator=(const tg_ref &o) const { M v = o; *wr() = v; return v; }
    __device__ M *operator&() const { return wr(); }
    template <class V> __device__ M operator+=(V v) const { M *q = wr(); return *q = (M)(*q + v); }
    template <class V> __device__ M operator-=(V v) const { M *q = wr(); return *q = (M)(*q - v); }
    template <class V> __device__ M operator*=(V v) const { M *q = wr(); return *q = (M)(*q * v); }
    template <class V> __device__ M operator/=(V v) const { M *q = wr(); return *q = (M)(*q / v); }
    template <class V> __device__ M operator%=(V v) const { M *q = wr(); return *q = (M)(*q % v); }
    template <class V> __device__ M operator&=(V v) const { M *q = wr(); return *q = (M)(*q & v); }
    template <class V> __device__ M operator|=(V v) const { M *q = wr(); return *q = (M)(*q | v); }
    template <class V> __device__ M operator^=(V v) const { M *q = wr(); return *q = (M)(*q ^ v); }
    template <class V> __device__ M operator<<=(V v) const { M *q = wr(); return *q = (M)(*q << v); }
    template <class V> __device__ M operator>>=(V v) const { M *q = wr(); return *q = (M)(*q >> v); }
    __device__ M operator++() const { M *q = wr(); return ++*q; }
    __device__ M operator--() const { M *q = wr(); return --*q; }
    __device__ M operator++(int) const { M *q = wr(); return (*q)++; }
    __device__ M operator--(int) const { M *q = wr(); return (*q)--; }
};

/* Whole-struct element: the struct's members as tg_ref members. */
template <class S, int F> struct tg_sref {
    S *p;
    size_t i;
    __device__ operator S() const { return *tg_rd<S, F>(p, i); }
    __device__ S operator=(const S &v) const { *tg_wr<S, F>(p, i) = v; return v; }
    __device__ S operator=(const tg_sref &o) const { S v = o; *tg_wr<S, F>(p, i) = v; return v; }
    __device__ S *operator&() const { return tg_wr<S, F>(p, i); }
};

struct tg_liq_el : tg_sref<tr_liquid_t, 2> {
    tg_ref<tr_liquid_t, 2, uint8_t, offsetof(tr_liquid_t, amount)> amount;
    tg_ref<tr_liquid_t, 2, uint8_t, offsetof(tr_liquid_t, flags)> flags;
    __device__ tg_liq_el(tr_liquid_t *p_, size_t i_) : tg_sref{p_, i_}, amount{p_, i_}, flags{p_, i_} {}
    using tg_sref<tr_liquid_t, 2>::operator=;
    __device__ tr_liquid_t operator=(const tg_liq_el &o) const { return tg_sref<tr_liquid_t, 2>::operator=(o); }
};

struct tg_state_el : tg_sref<tr_tile_state_t, 4> {
    tg_ref<tr_tile_state_t, 4, int16_t, offsetof(tr_tile_state_t, frame_x)> frame_x;
    tg_ref<tr_tile_state_t, 4, int16_t, offsetof(tr_tile_state_t, frame_y)> frame_y;
    tg_ref<tr_tile_state_t, 4, uint32_t, offsetof(tr_tile_state_t, bits)> bits;
    __device__ tg_state_el(tr_tile_state_t *p_, size_t i_)
        : tg_sref{p_, i_}, frame_x{p_, i_}, frame_y{p_, i_}, bits{p_, i_} {}
    using tg_sref<tr_tile_state_t, 4>::operator=;
    __device__ tr_tile_state_t operator=(const tg_state_el &o) const
    {
        return tg_sref<tr_tile_state_t, 4>::operator=(o);
    }
};

/* All five fields of tile id of world w into o (a struct with type, wall,
 * liq, vis, st): one table lookup, then independent loads. */
template <class W, class O> __device__ static inline void tg_tile_load(const W *w, size_t id, O *o)
{
    const tg_tile_rec_t *r = nullptr;
    const uint16_t *b_tt = tg_tc.b_tt;
    if ((const uint16_t *)w->tile_type.p == b_tt)
        r = tg_tiles_find((uint32_t)id);
    if (r) {
        o->type = r->tt;
        o->wall = r->wt;
        o->liq = r->liq;
        o->vis = r->vis;
        o->st = r->st;
    } else if ((const uint16_t *)w->tile_type.p == b_tt) {
        o->type = __ldg(&b_tt[id]);
        o->wall = __ldg(&tg_tc.b_wt[id]);
        o->liq = tg_tc.b_liq[id];
        o->vis = __ldg(&tg_tc.b_vis[id]);
        o->st = tg_tc.b_st[id];
    } else {
        o->type = w->tile_type.p[id];
        o->wall = w->wall_type.p[id];
        o->liq = w->liquid.p[id];
        o->vis = w->visibility.p[id];
        o->st = w->state.p[id];
    }
}
#define TG_TILE_LOAD(w, id, o) tg_tile_load((w), (id), (o))

/* Tiles id0 .. id0 + n - 1 (n <= 64, so at most two chunk runs) into o[0 ..
 * n - 1]. With no copied tile in their runs, straight from the base with
 * every load issued before any is used. */
template <class W, class O> __device__ static inline void tg_tile_load_run(const W *w, size_t id0, int n, O *o)
{
    const uint16_t *b_tt = tg_tc.b_tt;
    if (n <= 0)
        return;
    if ((const uint16_t *)w->tile_type.p == b_tt) {
        size_t e = tg_env();
        if (!tg_run_copied(e, (uint32_t)(id0 >> 6)) && !tg_run_copied(e, (uint32_t)((id0 + (size_t)n - 1) >> 6))) {
            const uint16_t *b_wt = tg_tc.b_wt;
            const tr_liquid_t *b_liq = tg_tc.b_liq;
            const uint8_t *b_vis = tg_tc.b_vis;
            const tr_tile_state_t *b_st = tg_tc.b_st;
#pragma unroll 4
            for (int k = 0; k < n; k++) {
                o[k].type = __ldg(&b_tt[id0 + k]);
                o[k].wall = __ldg(&b_wt[id0 + k]);
                o[k].liq = b_liq[id0 + k];
                o[k].vis = __ldg(&b_vis[id0 + k]);
                o[k].st = b_st[id0 + k];
            }
            return;
        }
    }
    for (int k = 0; k < n; k++)
        tg_tile_load(w, id0 + k, &o[k]);
}
#define TG_TILE_LOAD_RUN(w, id0, n, o) tg_tile_load_run((w), (id0), (n), (o))

template <class T, int F> struct tg_el_of { typedef tg_ref<T, F, T, 0> type; };
template <> struct tg_el_of<tr_liquid_t, 2> { typedef tg_liq_el type; };
template <> struct tg_el_of<tr_tile_state_t, 4> { typedef tg_state_el type; };
#endif /* __CUDA_ARCH__ */

/* A tile column: one pointer. Device code indexes through the proxies;
 * comparisons with NULL work as for the pointer. */
template <class T, int F> struct tg_col {
    T *p;
#ifdef __CUDA_ARCH__
    __device__ typename tg_el_of<T, F>::type operator[](size_t i) const
    {
        return typename tg_el_of<T, F>::type{p, i};
    }
#endif
    TG_HD tg_col &operator=(T *q) { p = q; return *this; }
    TG_HD bool operator==(const void *q) const { return (const void *)p == q; }
    TG_HD bool operator==(const tg_col &o) const { return p == o.p; }
    TG_HD bool operator!=(const tg_col &o) const { return p != o.p; }
    TG_HD bool operator!=(const void *q) const { return (const void *)p != q; }
    TG_HD bool operator!() const { return !p; }
    TG_HD explicit operator bool() const { return p != nullptr; }
};

/* A local or member holding a tile column: the column type in device code. */
#ifdef __CUDA_ARCH__
#define TG_COLV(T, F) tg_col<T, F>
#else
#define TG_COLV(T, F) T *
#endif

#endif /* __CUDACC__ */
#endif
