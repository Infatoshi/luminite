/* tg_full_post.h: included by every gen_full.py unit after its own
 * includes. In device code the libc string calls are the device versions
 * (the fail-helper macros are in tg_full_pre.h). */
#ifndef TG_FULL_POST_H
#define TG_FULL_POST_H

#ifdef __CUDA_ARCH__
__device__ int tg_d_strcmp(const char *a, const char *b);
__device__ int tg_d_strncmp(const char *a, const char *b, size_t n);
__device__ size_t tg_d_strlen(const char *a);
__device__ int tg_d_memcmp(const void *a, const void *b, size_t n);
#define strcmp tg_d_strcmp
#define strncmp tg_d_strncmp
#define strlen tg_d_strlen
#define memcmp tg_d_memcmp
#define snprintf(...) 0
#define fprintf(...) 0
#define printf(...) 0
#define getenv(x) ((char *)0)
#endif

#endif
