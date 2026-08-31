#include "terraria/numeric.h"

#include <math.h>

#if defined(__FAST_MATH__)
#error "tr_f32_to_i32 / tr_f64_to_i32 need IEEE-754 NaN comparisons; do not use fast math"
#endif

int32_t tr_f32_to_i32(float x)
{
    /* Host cast only inside [-2^31, 2^31). NaN fails both comparisons. */
    if (isnan(x) || x >= 2147483648.0f || x < -2147483648.0f) {
        return INT32_MIN;
    }
    return (int32_t)x;
}

int32_t tr_f64_to_i32(double x)
{
    /* Host cast only inside [-2^31, 2^31). NaN fails both comparisons. */
    if (isnan(x) || x >= 2147483648.0 || x < -2147483648.0) {
        return INT32_MIN;
    }
    return (int32_t)x;
}

int16_t tr_i32_to_i16(int32_t x)
{
    uint32_t low = (uint32_t)x & UINT32_C(0xffff);
    if (low <= (uint32_t)INT16_MAX) {
        return (int16_t)low;
    }
    return (int16_t)((int32_t)low - 65536);
}
