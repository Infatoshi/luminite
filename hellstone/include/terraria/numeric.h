// .NET 8 Linux x86-64 floating-point to Int32 conversion.
//
// These helpers model the canonical Anvil x86-64 oracle (RyuJIT conv.i4,
// CVTTSS2SI / CVTTSD2SI). Finite values in [-2147483648, 2147483648)
// truncate toward zero. NaN (any payload), +inf, -inf, values at or above
// 2147483648, and values below -2147483648 return INT32_MIN. Exactly
// -2147483648 is valid. Exactly 2147483648 is not.
//
// Host casts are used only after a value is proven in range. Invalid inputs
// never take a C conversion. Do not compile with fast math. Do not change
// the floating-point environment.
//
// This is the Int32 conversion path. It is not the 107-pass numeric gate.

#ifndef TERRARIA_NUMERIC_H
#define TERRARIA_NUMERIC_H

#include <stdint.h>

int32_t tr_f32_to_i32(float x);
int32_t tr_f64_to_i32(double x);

/* C# conv.i2 keeps the low 16 bits. This helper avoids an
 * implementation-defined out-of-range C cast. */
int16_t tr_i32_to_i16(int32_t x);

#endif
