#include "fuzz_format.h"
#include "fuzz_sha256.h"
#include "terraria/numeric.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void die(const char *msg)
{
	fprintf(stderr, "fuzz_echo: %s\n", msg);
	exit(1);
}

static int conf_load_file(fuzz_conf_t *c, const char *path)
{
	FILE *fp = fopen(path, "r");
	char line[2048];
	if (fp == NULL) {
		fprintf(stderr, "fuzz_echo: cannot open conf %s: %s\n", path, strerror(errno));
		return -1;
	}
	while (fgets(line, (int)sizeof(line), fp) != NULL) {
		if (fuzz_conf_parse_line(c, line) != 0) {
			fclose(fp);
			die("invalid config line");
		}
	}
	fclose(fp);
	return 0;
}

static uint8_t *read_all(const char *path, size_t *len_out)
{
	FILE *fp = fopen(path, "rb");
	uint8_t *buf;
	long sz;
	size_t n;
	if (fp == NULL) {
		fprintf(stderr, "fuzz_echo: cannot open %s: %s\n", path, strerror(errno));
		exit(1);
	}
	if (fseek(fp, 0, SEEK_END) != 0) {
		fclose(fp);
		die("seek failed");
	}
	sz = ftell(fp);
	if (sz < (long)FUZZ_HDR_SIZE) {
		fclose(fp);
		die("input too small");
	}
	if (fseek(fp, 0, SEEK_SET) != 0) {
		fclose(fp);
		die("seek failed");
	}
	n = (size_t)sz;
	buf = (uint8_t *)malloc(n);
	if (buf == NULL) {
		fclose(fp);
		die("alloc failed");
	}
	if (fread(buf, 1, n, fp) != n) {
		fclose(fp);
		free(buf);
		die("read failed");
	}
	fclose(fp);
	*len_out = n;
	return buf;
}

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

static void eval_numeric(const uint8_t *in, uint8_t *out)
{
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

static void sha256_file_bytes(const uint8_t *data, size_t n, char hex[65])
{
	fuzz_sha256_t ctx;
	uint8_t digest[32];
	fuzz_sha256_init(&ctx);
	fuzz_sha256_update(&ctx, data, n);
	fuzz_sha256_final(&ctx, digest);
	fuzz_sha256_hex(digest, hex);
}

int main(int argc, char **argv)
{
	fuzz_conf_t conf;
	const char *input;
	const char *output;
	const char *group_cfg;
	uint8_t *in_bytes;
	size_t in_len;
	fuzz_header_t hdr;
	int group;
	uint32_t in_size;
	uint32_t out_size;
	size_t expect_len;
	uint8_t *out_bytes;
	size_t out_len;
	uint32_t i;
	char hex[65];
	FILE *fp;
	int a;

	memset(&conf, 0, sizeof(conf));
	for (a = 1; a < argc; a++) {
		if (strcmp(argv[a], "--conf") == 0) {
			if (a + 1 >= argc)
				die("missing --conf path");
			if (conf_load_file(&conf, argv[++a]) != 0)
				return 1;
		} else if (strcmp(argv[a], "--set") == 0) {
			char buf[2048];
			if (a + 1 >= argc)
				die("missing --set key=value");
			if (strlen(argv[++a]) >= sizeof(buf))
				die("--set too long");
			memcpy(buf, argv[a], strlen(argv[a]) + 1u);
			if (fuzz_conf_parse_line(&conf, buf) != 0)
				die("invalid --set");
		} else {
			die("unknown argument");
		}
	}

	input = fuzz_conf_get(&conf, "input");
	output = fuzz_conf_get(&conf, "output");
	if (input == NULL || output == NULL)
		die("input and output are required");
	if (input[0] != '/' || output[0] != '/')
		die("input and output must be absolute paths");

	in_bytes = read_all(input, &in_len);
	if (fuzz_header_unpack(&hdr, in_bytes) != 0) {
		free(in_bytes);
		die("bad input header");
	}
	group = fuzz_group_id(hdr.group);
	if (group < 0) {
		free(in_bytes);
		die("unknown group in input header");
	}
	group_cfg = fuzz_conf_get(&conf, "group");
	if (group_cfg != NULL && strcmp(group_cfg, hdr.group) != 0) {
		free(in_bytes);
		die("config group does not match input header");
	}
	in_size = fuzz_group_in_size(group);
	out_size = fuzz_group_out_size(group);
	if (hdr.input_record_bytes != in_size || hdr.output_record_bytes != out_size) {
		free(in_bytes);
		die("record size mismatch");
	}
	expect_len = (size_t)FUZZ_HDR_SIZE + (size_t)hdr.record_count * (size_t)in_size;
	if (in_len != expect_len) {
		free(in_bytes);
		die("input length mismatch");
	}
	if (!fuzz_group_native_ok(group)) {
		fprintf(stderr, "fuzz_echo: group '%s' is unimplemented\n", hdr.group);
		free(in_bytes);
		return 2;
	}

	out_len = (size_t)FUZZ_HDR_SIZE + (size_t)hdr.record_count * (size_t)out_size;
	out_bytes = (uint8_t *)malloc(out_len);
	if (out_bytes == NULL) {
		free(in_bytes);
		die("alloc failed");
	}
	memset(out_bytes, 0, out_len);
	hdr.flags = FUZZ_FLAG_OUTPUT;
	fuzz_header_pack(out_bytes, &hdr);
	for (i = 0; i < hdr.record_count; i++) {
		const uint8_t *in_rec = in_bytes + FUZZ_HDR_SIZE + (size_t)i * (size_t)in_size;
		uint8_t *out_rec = out_bytes + FUZZ_HDR_SIZE + (size_t)i * (size_t)out_size;
		eval_numeric(in_rec, out_rec);
	}

	fp = fopen(output, "wb");
	if (fp == NULL) {
		fprintf(stderr, "fuzz_echo: cannot write %s: %s\n", output, strerror(errno));
		free(in_bytes);
		free(out_bytes);
		return 1;
	}
	if (fwrite(out_bytes, 1, out_len, fp) != out_len) {
		fclose(fp);
		free(in_bytes);
		free(out_bytes);
		die("write failed");
	}
	fclose(fp);
	sha256_file_bytes(out_bytes, out_len, hex);
	printf("fuzz_echo group=%s records=%u output_sha256=%s\n", hdr.group, hdr.record_count, hex);
	free(in_bytes);
	free(out_bytes);
	return 0;
}
