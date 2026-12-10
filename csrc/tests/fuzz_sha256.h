#ifndef LUMINITE_FUZZ_SHA256_H
#define LUMINITE_FUZZ_SHA256_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Compact SHA-256. Public-domain style implementation for local hashing. */

typedef struct {
	uint32_t state[8];
	uint64_t bitcount;
	uint8_t buffer[64];
} fuzz_sha256_t;

static uint32_t fuzz_sha256_rotr(uint32_t x, uint32_t n)
{
	return (x >> n) | (x << (32u - n));
}

static uint32_t fuzz_sha256_load_be(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void fuzz_sha256_store_be(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static void fuzz_sha256_transform(fuzz_sha256_t *ctx, const uint8_t block[64])
{
	static const uint32_t K[64] = {
		0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
		0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
		0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
		0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
		0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
		0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
		0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
		0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
	};
	uint32_t w[64];
	uint32_t a, b, c, d, e, f, g, h;
	uint32_t i;
	for (i = 0; i < 16u; i++)
		w[i] = fuzz_sha256_load_be(block + i * 4u);
	for (i = 16; i < 64u; i++) {
		uint32_t s0 = fuzz_sha256_rotr(w[i - 15u], 7u) ^ fuzz_sha256_rotr(w[i - 15u], 18u) ^ (w[i - 15u] >> 3);
		uint32_t s1 = fuzz_sha256_rotr(w[i - 2u], 17u) ^ fuzz_sha256_rotr(w[i - 2u], 19u) ^ (w[i - 2u] >> 10);
		w[i] = w[i - 16u] + s0 + w[i - 7u] + s1;
	}
	a = ctx->state[0];
	b = ctx->state[1];
	c = ctx->state[2];
	d = ctx->state[3];
	e = ctx->state[4];
	f = ctx->state[5];
	g = ctx->state[6];
	h = ctx->state[7];
	for (i = 0; i < 64u; i++) {
		uint32_t s1 = fuzz_sha256_rotr(e, 6u) ^ fuzz_sha256_rotr(e, 11u) ^ fuzz_sha256_rotr(e, 25u);
		uint32_t ch = (e & f) ^ ((~e) & g);
		uint32_t t1 = h + s1 + ch + K[i] + w[i];
		uint32_t s0 = fuzz_sha256_rotr(a, 2u) ^ fuzz_sha256_rotr(a, 13u) ^ fuzz_sha256_rotr(a, 22u);
		uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
		uint32_t t2 = s0 + maj;
		h = g;
		g = f;
		f = e;
		e = d + t1;
		d = c;
		c = b;
		b = a;
		a = t1 + t2;
	}
	ctx->state[0] += a;
	ctx->state[1] += b;
	ctx->state[2] += c;
	ctx->state[3] += d;
	ctx->state[4] += e;
	ctx->state[5] += f;
	ctx->state[6] += g;
	ctx->state[7] += h;
}

static void fuzz_sha256_init(fuzz_sha256_t *ctx)
{
	ctx->state[0] = 0x6a09e667u;
	ctx->state[1] = 0xbb67ae85u;
	ctx->state[2] = 0x3c6ef372u;
	ctx->state[3] = 0xa54ff53au;
	ctx->state[4] = 0x510e527fu;
	ctx->state[5] = 0x9b05688cu;
	ctx->state[6] = 0x1f83d9abu;
	ctx->state[7] = 0x5be0cd19u;
	ctx->bitcount = 0;
	memset(ctx->buffer, 0, sizeof(ctx->buffer));
}

static void fuzz_sha256_update(fuzz_sha256_t *ctx, const uint8_t *data, size_t len)
{
	size_t i;
	size_t index = (size_t)((ctx->bitcount / 8u) % 64u);
	ctx->bitcount += (uint64_t)len * 8u;
	for (i = 0; i < len; i++) {
		ctx->buffer[index++] = data[i];
		if (index == 64u) {
			fuzz_sha256_transform(ctx, ctx->buffer);
			index = 0;
		}
	}
}

static void fuzz_sha256_final(fuzz_sha256_t *ctx, uint8_t out[32])
{
	size_t index = (size_t)((ctx->bitcount / 8u) % 64u);
	uint8_t lenbe[8];
	uint32_t i;
	ctx->buffer[index++] = 0x80u;
	if (index > 56u) {
		while (index < 64u)
			ctx->buffer[index++] = 0;
		fuzz_sha256_transform(ctx, ctx->buffer);
		index = 0;
	}
	while (index < 56u)
		ctx->buffer[index++] = 0;
	for (i = 0; i < 8u; i++)
		lenbe[7u - i] = (uint8_t)(ctx->bitcount >> (8u * i));
	memcpy(ctx->buffer + 56, lenbe, 8);
	fuzz_sha256_transform(ctx, ctx->buffer);
	for (i = 0; i < 8u; i++)
		fuzz_sha256_store_be(out + i * 4u, ctx->state[i]);
}

static void fuzz_sha256_hex(const uint8_t digest[32], char out[65])
{
	static const char hex[] = "0123456789abcdef";
	size_t i;
	for (i = 0; i < 32u; i++) {
		out[i * 2u] = hex[(digest[i] >> 4) & 0xfu];
		out[i * 2u + 1u] = hex[digest[i] & 0xfu];
	}
	out[64] = 0;
}

#endif
