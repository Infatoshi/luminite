/* Type D group numeric: casts, rounding, lerp, clamp, vector and angle
 * helpers. Output layout is in verify/fuzz/FORMAT.md. */
#include "terraria/fuzz_groups.h"
#include "terraria/numeric.h"
#include "fuzz_format.h"

#include <math.h>
#include <string.h>
/* MathHelper.Pi / TwoPi as (float)Math.PI and (float)(Math.PI * 2.0). */
static float cs_pi(void)
{
	return fuzz_f32_from_bits(0x40490FDBu);
}

static float cs_twopi(void)
{
	return fuzz_f32_from_bits(0x40C90FDBu);
}

static float cs_lerp(float a, float b, float t)
{
	return a + (b - a) * t;
}

static float cs_clamp(float value, float minv, float maxv)
{
	value = (value > maxv) ? maxv : value;
	value = (value < minv) ? minv : value;
	return value;
}

static float cs_wrap_angle(float angle)
{
	float pi = cs_pi();
	float twopi = cs_twopi();
	if ((angle > -pi) && (angle <= pi))
		return angle;
	/* C# float remainder of NaN or Inf is 0xffc00000. */
	if (!isfinite(angle))
		return fuzz_f32_from_bits(0xffc00000u);
	angle = fmodf(angle, twopi);
	if (!isfinite(angle))
		return fuzz_f32_from_bits(0xffc00000u);
	if (angle <= -pi)
		return angle + twopi;
	if (angle > pi)
		return angle - twopi;
	return angle;
}

static float cs_angle_lerp(float cur, float target, float amount)
{
	float angle;
	float pi = cs_pi();
	float twopi = cs_twopi();
	if (target < cur) {
		float num = target + twopi;
		angle = ((num - cur > cur - target) ? cs_lerp(cur, target, amount) : cs_lerp(cur, num, amount));
	} else {
		if (!(target > cur))
			return cur;
		{
			float num = target - twopi;
			angle = ((target - cur > cur - num) ? cs_lerp(cur, num, amount) : cs_lerp(cur, target, amount));
		}
	}
	(void)pi;
	return cs_wrap_angle(angle);
}

static double cs_math_round(double x)
{
	if (!isfinite(x))
		return x;
	return nearbyint(x);
}

int tr_fuzz_numeric_ready(void)
{
	return 1;
}

void tr_fuzz_numeric_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out)
{
	(void)ctx;
	float a = fuzz_load_f32(in + 0);
	float b = fuzz_load_f32(in + 4);
	float c = fuzz_load_f32(in + 8);
	float d = fuzz_load_f32(in + 12);
	double x = fuzz_load_f64(in + 24);
	double y = fuzz_load_f64(in + 32);
	int32_t n = fuzz_load_i32(in + 40);
	int32_t f32i;
	int32_t f64i;
	float nx;
	float ny;
	float len2;
	float inv;
	float cosv;
	float sinv;
	float vx;
	float vy;
	memset(out, 0, FUZZ_NUM_OUT_SIZE);
	f32i = tr_f32_to_i32(a);
	f64i = tr_f64_to_i32(x);
	fuzz_store_i32(out + 0, f32i);
	fuzz_store_i32(out + 4, f64i);
	fuzz_store_i16(out + 8, tr_i32_to_i16(n));
	fuzz_store_i16(out + 10, tr_i32_to_i16(f32i));
	fuzz_store_i16(out + 12, tr_i32_to_i16(f64i));
	fuzz_store_f64(out + 16, cs_math_round(x));
	fuzz_store_f64(out + 24, floor(x));
	fuzz_store_f32(out + 32, cs_lerp(a, b, c));
	fuzz_store_f32(out + 36, cs_clamp(a, b, c));
	{
		float v1 = a - c;
		float v2 = b - d;
		float sum = (v1 * v1) + (v2 * v2);
		fuzz_store_f32(out + 40, (float)sqrt((double)sum));
	}
	len2 = (a * a) + (b * b);
	inv = 1.0f / (float)sqrt((double)len2);
	nx = a * inv;
	ny = b * inv;
	fuzz_store_f32(out + 44, nx);
	fuzz_store_f32(out + 48, ny);
	fuzz_store_f32(out + 52, (float)atan2((double)b, (double)a));
	cosv = (float)cos(y);
	sinv = (float)sin(y);
	vx = a - c;
	vy = b - d;
	fuzz_store_f32(out + 56, c + (vx * cosv - vy * sinv));
	fuzz_store_f32(out + 60, d + (vx * sinv + vy * cosv));
	fuzz_store_f32(out + 64, cs_angle_lerp(a, b, c));
	fuzz_store_f32(out + 68, (float)cs_math_round((double)a));
	fuzz_store_f32(out + 72, (float)cs_math_round((double)b));
	fuzz_store_f32(out + 76, (float)tr_f32_to_i32(a));
	fuzz_store_f32(out + 80, (float)tr_f32_to_i32(b));
}
