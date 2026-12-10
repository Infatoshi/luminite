#include "terraria/numeric.h"

#include <math.h>

#if defined(__FAST_MATH__)
#error "tr_f32_to_i32 / tr_f64_to_i32 need IEEE-754 NaN comparisons; do not use fast math"
#endif

int16_t tr_i32_to_i16(int32_t x)
{
    uint32_t low = (uint32_t)x & UINT32_C(0xffff);
    if (low <= (uint32_t)INT16_MAX) {
        return (int16_t)low;
    }
    return (int16_t)((int32_t)low - 65536);
}
