/* tg_full_post.h: included by every gen_full.py unit after its own
 * includes. In device code the libc string calls are the device versions
 * (the fail-helper macros are in tg_full_pre.h). */
#ifndef TG_FULL_POST_H
#define TG_FULL_POST_H

#ifdef __CUDA_ARCH__
/* snprintf in device code: the integer, character and string conversions
 * with flags, width, precision (also *) and the hh/h/l/ll/z/j lengths,
 * as glibc prints them; a floating conversion or %n ends the env (cold
 * site 5) instead of printing something else. Arguments come in through
 * a template, so no C varargs on the device (tg_parg, tg_vsnprintf in
 * tg_full_pre.h). */
__device__ static inline tg_parg tg_mkarg(int v) { tg_parg a = {0, v, (unsigned long long)(long long)v, 0}; return a; }
__device__ static inline tg_parg tg_mkarg(long v) { tg_parg a = {0, v, (unsigned long long)v, 0}; return a; }
__device__ static inline tg_parg tg_mkarg(long long v) { tg_parg a = {0, v, (unsigned long long)v, 0}; return a; }
__device__ static inline tg_parg tg_mkarg(short v) { return tg_mkarg((int)v); }
__device__ static inline tg_parg tg_mkarg(signed char v) { return tg_mkarg((int)v); }
__device__ static inline tg_parg tg_mkarg(char v) { return tg_mkarg((int)v); }
__device__ static inline tg_parg tg_mkarg(unsigned v) { tg_parg a = {1, (long long)v, v, 0}; return a; }
__device__ static inline tg_parg tg_mkarg(unsigned long v) { tg_parg a = {1, (long long)v, v, 0}; return a; }
__device__ static inline tg_parg tg_mkarg(unsigned long long v) { tg_parg a = {1, (long long)v, v, 0}; return a; }
__device__ static inline tg_parg tg_mkarg(unsigned short v) { return tg_mkarg((unsigned)v); }
__device__ static inline tg_parg tg_mkarg(unsigned char v) { return tg_mkarg((unsigned)v); }
__device__ static inline tg_parg tg_mkarg(bool v) { return tg_mkarg((int)v); }
__device__ static inline tg_parg tg_mkarg(const char *v) { tg_parg a = {2, 0, 0, v}; return a; }
__device__ static inline tg_parg tg_mkarg(char *v) { tg_parg a = {2, 0, 0, v}; return a; }
__device__ static inline tg_parg tg_mkarg(double v) { tg_parg a = {4, 0, 0, 0}; (void)v; return a; }
__device__ static inline tg_parg tg_mkarg(float v) { tg_parg a = {4, 0, 0, 0}; (void)v; return a; }
template <class T> __device__ static inline tg_parg tg_mkarg(T *v) { tg_parg a = {3, 0, (unsigned long long)v, 0}; return a; }
template <class... A> __device__ static inline int tg_snprintf(char *buf, size_t n, const char *fmt, A... a)
{
    tg_parg args[sizeof...(A) + 1] = {tg_mkarg(a)...};
    return tg_vsnprintf(buf, n, fmt, args, (int)sizeof...(A));
}

__device__ int tg_d_strcmp(const char *a, const char *b);
__device__ int tg_d_strncmp(const char *a, const char *b, size_t n);
__device__ size_t tg_d_strlen(const char *a);
__device__ int tg_d_memcmp(const void *a, const void *b, size_t n);
#define strcmp tg_d_strcmp
#define strncmp tg_d_strncmp
#define strlen tg_d_strlen
#define memcmp tg_d_memcmp
#define snprintf(...) tg_snprintf(__VA_ARGS__)
#define vsnprintf(...) 0
#define fprintf(...) 0
#define printf(...) 0
#define getenv(x) ((char *)0)
#endif

#endif
