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
 * The env's table (tg_tiles_t): open addressing on tile id + 1, records in
 * slot order, at most half full; a full table ends the env (cold site 4).
 * chunk[id >> 6] marks 64-tile column runs with any copied tile, so a read
 * of an untouched run goes straight to the base. full_gpu.cu owns the
 * tables (tg_tiles_dv, one per env thread).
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

typedef struct {
    const uint16_t *b_tt, *b_wt;
    const tr_liquid_t *b_liq;
    const uint8_t *b_vis;
    const tr_tile_state_t *b_st;
    uint32_t *keys;          /* cap slots: 0 empty, else tile id + 1 */
    tg_tile_rec_t *recs;     /* cap records, slot order */
    uint8_t *chunk;          /* tiles / 64: 1 if the run has a copied tile */
    uint32_t cap, n;         /* cap is a power of two */
} tg_tiles_t;

extern __device__ tg_tiles_t *tg_tiles_dv;

#ifdef __CUDA_ARCH__
__device__ static inline tg_tiles_t *tg_tiles_env(void)
{
    /* The table array never moves during a launch: a read-only load. */
    tg_tiles_t *a = (tg_tiles_t *)__ldg((const unsigned long long *)&tg_tiles_dv);
    return &a[blockIdx.x * blockDim.x + threadIdx.x];
}

/* A table's fixed fields (set before the launch, never written by the
 * tick) through the read-only cache, so stores elsewhere do not force a
 * reload. */
template <class P> __device__ static inline P tg_ro(P const *p)
{
    return (P)__ldg((const unsigned long long *)p);
}

__device__ static inline tg_tile_rec_t *tg_tiles_find(const tg_tiles_t *T, uint32_t id)
{
    if (!tg_ro(&T->chunk)[id >> 6])
        return nullptr;
    uint32_t m = __ldg(&T->cap) - 1, h = (id * 2654435761u) & m;
    uint32_t *keys = tg_ro(&T->keys);
    for (;;) {
        uint32_t k = keys[h];
        if (k == id + 1)
            return &tg_ro(&T->recs)[h];
        if (!k)
            return nullptr;
        h = (h + 1) & m;
    }
}

/* The env's record of tile id, copied from the base on first use. */
__device__ static inline tg_tile_rec_t *tg_tiles_get(tg_tiles_t *T, uint32_t id)
{
    uint32_t m = T->cap - 1, h = (id * 2654435761u) & m;
    for (;;) {
        uint32_t k = T->keys[h];
        if (k == id + 1)
            return &T->recs[h];
        if (!k)
            break;
        h = (h + 1) & m;
    }
    if (2 * (T->n + 1) > T->cap)
        tg_cold(4u);
    T->n++;
    T->keys[h] = id + 1;
    tg_tile_rec_t *r = &T->recs[h];
    r->tt = T->b_tt[id];
    r->wt = T->b_wt[id];
    r->liq = T->b_liq[id];
    r->vis = T->b_vis[id];
    r->pad = 0;
    r->st = T->b_st[id];
    T->chunk[id >> 6] = 1;
    return r;
}

/* Field F of the record / of the base: 0 tile_type, 1 wall_type, 2 liquid,
 * 3 visibility, 4 state. */
template <int F> struct tg_fld;
template <> struct tg_fld<0> {
    __device__ static uint16_t *rec(tg_tile_rec_t *r) { return &r->tt; }
    __device__ static const uint16_t *base(const tg_tiles_t *T) { return tg_ro(&T->b_tt); }
};
template <> struct tg_fld<1> {
    __device__ static uint16_t *rec(tg_tile_rec_t *r) { return &r->wt; }
    __device__ static const uint16_t *base(const tg_tiles_t *T) { return tg_ro(&T->b_wt); }
};
template <> struct tg_fld<2> {
    __device__ static tr_liquid_t *rec(tg_tile_rec_t *r) { return &r->liq; }
    __device__ static const tr_liquid_t *base(const tg_tiles_t *T) { return tg_ro(&T->b_liq); }
};
template <> struct tg_fld<3> {
    __device__ static uint8_t *rec(tg_tile_rec_t *r) { return &r->vis; }
    __device__ static const uint8_t *base(const tg_tiles_t *T) { return tg_ro(&T->b_vis); }
};
template <> struct tg_fld<4> {
    __device__ static tr_tile_state_t *rec(tg_tile_rec_t *r) { return &r->st; }
    __device__ static const tr_tile_state_t *base(const tg_tiles_t *T) { return tg_ro(&T->b_st); }
};

/* Where element i of column p is read from / written to. */
template <class T, int F> __device__ static inline const T *tg_rd(T *p, size_t i)
{
    const tg_tiles_t *T_ = tg_tiles_env();
    if ((const T *)p == tg_fld<F>::base(T_)) {
        tg_tile_rec_t *r = tg_tiles_find(T_, (uint32_t)i);
        if (r)
            return tg_fld<F>::rec(r);
    }
    return p + i;
}

template <class T, int F> __device__ static inline T *tg_wr(T *p, size_t i)
{
    tg_tiles_t *T_ = tg_tiles_env();
    if ((const T *)p == tg_fld<F>::base(T_))
        return tg_fld<F>::rec(tg_tiles_get(T_, (uint32_t)i));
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
    const tg_tiles_t *T = tg_tiles_env();
    const tg_tile_rec_t *r = nullptr;
    const uint16_t *b_tt = tg_ro(&T->b_tt);
    if ((const uint16_t *)w->tile_type.p == b_tt)
        r = tg_tiles_find(T, (uint32_t)id);
    if (r) {
        o->type = r->tt;
        o->wall = r->wt;
        o->liq = r->liq;
        o->vis = r->vis;
        o->st = r->st;
    } else if ((const uint16_t *)w->tile_type.p == b_tt) {
        o->type = __ldg(&b_tt[id]);
        o->wall = __ldg(&tg_ro(&T->b_wt)[id]);
        o->liq = tg_ro(&T->b_liq)[id];
        o->vis = __ldg(&tg_ro(&T->b_vis)[id]);
        o->st = tg_ro(&T->b_st)[id];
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
    const tg_tiles_t *T = tg_tiles_env();
    const uint16_t *b_tt = tg_ro(&T->b_tt);
    if (n <= 0)
        return;
    if ((const uint16_t *)w->tile_type.p == b_tt) {
        const uint8_t *ch = tg_ro(&T->chunk);
        if (!ch[id0 >> 6] && !ch[(id0 + (size_t)n - 1) >> 6]) {
            const uint16_t *b_wt = tg_ro(&T->b_wt);
            const tr_liquid_t *b_liq = tg_ro(&T->b_liq);
            const uint8_t *b_vis = tg_ro(&T->b_vis);
            const tr_tile_state_t *b_st = tg_ro(&T->b_st);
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
