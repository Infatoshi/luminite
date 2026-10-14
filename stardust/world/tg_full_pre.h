/* tg_full_pre.h: first include of every gen_full.py unit (and of the host
 * harness): the execution-space and table macros and the cold-site API. */
#ifndef TG_FULL_PRE_H
#define TG_FULL_PRE_H


#include <stdint.h>
#include <string.h>

#ifdef __CUDACC__
/* One snprintf argument (tg_full_post.h tg_snprintf; full_gpu.cu formats). */
struct tg_parg {
    int kind; /* 0 signed, 1 unsigned, 2 string, 3 pointer, 4 floating */
    long long i;
    unsigned long long u;
    const char *s;
};
__device__ int tg_vsnprintf(char *buf, size_t n, const char *fmt, const tg_parg *args, int nargs);
#endif

/* The hellstone C11 text compiled as CUDA C++. */
#ifdef __cplusplus
#define _Static_assert static_assert
#define restrict __restrict__
#define _Bool bool
#define _Noreturn
#define _Thread_local thread_local
#include <atomic>
typedef std::atomic<int> atomic_int;
using std::atomic_fetch_add;
using std::atomic_load;
using std::atomic_store;
#endif

#ifdef __CUDACC__
#define TG_HD __host__ __device__
#else
#define TG_HD
#endif

/* A file-scope const table: the __device__ twin in device code. */
#ifdef __CUDA_ARCH__
#define TG_T(name) name##_d
#else
#define TG_T(name) name
#endif

#ifdef __CUDACC__
/* Per thread (one env per thread): the first cold site (a function the GPU
 * does not run, gen/cold_sites.txt) and the first fail-closed site
 * (tr_tick_sim_fail: unit id * 100000 + line). */
extern __device__ int *tg_cold_site;
extern __device__ int *tg_fail_site;
__host__ __device__ void tg_cold(unsigned site);
#ifdef __cplusplus
/* C's implicit void * conversion for a pool pointer (gen_full.py wraps
 * `= tr_tick_sim_pool(...)` and `return tr_tick_sim_pool(...)`). */
struct tg_voidp {
    void *p;
    template <class T> TG_HD operator T *() const { return (T *)p; }
};
TG_HD static inline tg_voidp tg_vp(void *p)
{
    tg_voidp v;
    v.p = p;
    return v;
}
#endif

#ifndef TG_UNIT_ID
#define TG_UNIT_ID 0
#endif
#ifdef __CUDA_ARCH__
/* The variadic fail helpers (host only; their prototypes and definitions are
 * not compiled for the device) record the site in device code. */
__device__ int tg_dev_fail(const void *sim, int code, unsigned site);
#define TG_SITE_HERE (TG_UNIT_ID * 100000u + (unsigned)__LINE__)
#define tr_tick_sim_fail(sim, code, ...) tg_dev_fail((sim), (code), TG_SITE_HERE)
#define wu_unimp(sim, line, ...) tg_dev_fail((sim), TR_TICK_ERR_UNIMPLEMENTED, TG_SITE_HERE)
#define wu_unimp_liq(sim, line, ...) tg_dev_fail((sim), TR_TICK_ERR_UNIMPLEMENTED, TG_SITE_HERE)
#define pp_unimp_col(sim, line, ...) tg_dev_fail((sim), TR_TICK_ERR_UNIMPLEMENTED, TG_SITE_HERE)
#define wr_unimp(sim, line, ...) tg_dev_fail((sim), TR_TICK_ERR_UNIMPLEMENTED, TG_SITE_HERE)
#endif
#ifdef __CUDA_ARCH__
/* Shared liquid (fp_liq.h, full_gpu.cu): the hooks in liquid.c,
 * world_update_priv.h and tick_worldgen.c. */
struct tr_tick_sim;
__device__ int tg_liq_follow(struct tr_tick_sim *sim, int *rc);
__device__ void tg_liq_touch(struct tr_tick_sim *sim);
#define TG_LIQ_FOLLOW(sim, rcp) tg_liq_follow((sim), (rcp))
#define TG_LIQ_TOUCH(sim) tg_liq_touch(sim)
#ifdef TG_FPROF_ON
/* -DTG_FPROF_ON with gen_full TG_FPROF_DIRS: inclusive cycles and calls per
 * timed function, per world (full_gpu.cu prints them). */
__device__ void tg_fprof_add(int id, unsigned long long dt);
struct tg_fprof_scope {
    int id;
    unsigned long long t0;
    __device__ tg_fprof_scope(int i) : id(i), t0((unsigned long long)clock64()) {}
    __device__ ~tg_fprof_scope() { tg_fprof_add(id, (unsigned long long)clock64() - t0); }
};
#define TG_FPROF(id) tg_fprof_scope tg_fprof_s_((id))
#endif
#ifdef TG_TPROF
/* -DTG_TPROF: hellstone's tprof phase markers (tick_profile.h) become
 * per-world clock64 counters (full_gpu.cu prints them). */
__device__ void tg_tprof(int id, int end);
#define TG_TPROF_BEGIN(id) tg_tprof((id), 0)
#define TG_TPROF_END(id) tg_tprof((id), 1)
#endif
#endif
#ifndef TG_FPROF
#define TG_FPROF(id) ((void)0) /* host pass, or not a TG_FPROF_ON build */
#endif
template <class T> __host__ __device__ T tg_cold_value(unsigned site)
{
    T t;
    tg_cold(site);
    memset(&t, 0, sizeof(t));
    return t;
}
#endif

#endif
