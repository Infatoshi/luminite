#include "fuzz_format.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void die(const char *msg)
{
	fprintf(stderr, "fuzz_gen: %s\n", msg);
	exit(1);
}

static int conf_load_file(fuzz_conf_t *c, const char *path)
{
	FILE *fp = fopen(path, "r");
	char line[2048];
	if (fp == NULL) {
		fprintf(stderr, "fuzz_gen: cannot open conf %s: %s\n", path, strerror(errno));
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

static uint32_t parse_u32(const char *s, const char *key)
{
	char *end = NULL;
	unsigned long v;
	if (s == NULL)
		die(key);
	errno = 0;
	v = strtoul(s, &end, 10);
	if (errno != 0 || end == s || *end != 0 || v > UINT32_MAX)
		die(key);
	return (uint32_t)v;
}

static uint64_t parse_u64(const char *s, const char *key)
{
	char *end = NULL;
	unsigned long long v;
	if (s == NULL)
		die(key);
	errno = 0;
	v = strtoull(s, &end, 10);
	if (errno != 0 || end == s || *end != 0)
		die(key);
	return (uint64_t)v;
}

static float gen_f32_normal(uint64_t *rng)
{
	uint32_t u = (uint32_t)fuzz_splitmix64(rng);
	int32_t i = (int32_t)(u & 0x00ffffffu) - 0x00800000;
	return (float)i / 256.0f;
}

static double gen_f64_normal(uint64_t *rng)
{
	uint64_t u = fuzz_splitmix64(rng);
	int64_t i = (int64_t)(u & UINT64_C(0x000fffffffffffff)) - (int64_t)UINT64_C(0x0008000000000000);
	return (double)i / 4096.0;
}

static float gen_f32_special(uint64_t *rng, uint32_t kind)
{
	switch (kind % 12u) {
	case 0:
		return fuzz_f32_from_bits(0x7fc00000u);
	case 1:
		return fuzz_f32_from_bits(0xffc00000u);
	case 2:
		return fuzz_f32_from_bits(0x7f800000u);
	case 3:
		return fuzz_f32_from_bits(0xff800000u);
	case 4:
		return fuzz_f32_from_bits(0x80000000u);
	case 5:
		return fuzz_f32_from_bits(0x00000000u);
	case 6:
		return fuzz_f32_from_bits(0x7f7fffffu);
	case 7:
		return fuzz_f32_from_bits(0xff7fffffu);
	case 8:
		return fuzz_f32_from_bits(0x00000001u);
	case 9:
		return fuzz_f32_from_bits(0x80000001u);
	case 10:
		return 2147483648.0f;
	default:
		(void)rng;
		return 0.5f;
	}
}

static double gen_f64_special(uint64_t *rng, uint32_t kind)
{
	switch (kind % 12u) {
	case 0:
		return fuzz_f64_from_bits(UINT64_C(0x7ff8000000000000));
	case 1:
		return fuzz_f64_from_bits(UINT64_C(0xfff8000000000000));
	case 2:
		return fuzz_f64_from_bits(UINT64_C(0x7ff0000000000000));
	case 3:
		return fuzz_f64_from_bits(UINT64_C(0xfff0000000000000));
	case 4:
		return fuzz_f64_from_bits(UINT64_C(0x8000000000000000));
	case 5:
		return 0.0;
	case 6:
		return fuzz_f64_from_bits(UINT64_C(0x7fefffffffffffff));
	case 7:
		return fuzz_f64_from_bits(UINT64_C(0xffefffffffffffff));
	case 8:
		return fuzz_f64_from_bits(UINT64_C(0x0000000000000001));
	case 9:
		return 2147483648.0;
	case 10:
		return -2147483648.0;
	default:
		(void)rng;
		return 0.5;
	}
}

static float pick_f32(uint64_t *rng, uint32_t rec, uint32_t lane)
{
	if ((rec + lane) % 17u == 0u)
		return gen_f32_special(rng, rec + lane);
	if ((rec + lane) % 23u == 0u)
		return (float)((int32_t)(fuzz_splitmix64(rng) % 5u) - 2);
	return gen_f32_normal(rng);
}

static double pick_f64(uint64_t *rng, uint32_t rec, uint32_t lane)
{
	if ((rec + lane) % 19u == 0u)
		return gen_f64_special(rng, rec + lane);
	if ((rec + lane) % 29u == 0u)
		return (double)((int32_t)(fuzz_splitmix64(rng) % 7u) - 3) + 0.5;
	return gen_f64_normal(rng);
}

static int16_t bounded_i16(uint64_t *rng, int32_t lo, int32_t hi)
{
	uint64_t span = (uint64_t)(hi - lo + 1);
	return (int16_t)(lo + (int32_t)(fuzz_splitmix64(rng) % span));
}

static int32_t bounded_i32(uint64_t *rng, int32_t lo, int32_t hi)
{
	uint64_t span = (uint64_t)(hi - lo + 1);
	return lo + (int32_t)(fuzz_splitmix64(rng) % span);
}

static void fill_numeric(uint8_t *rec, uint64_t *rng, uint32_t index)
{
	memset(rec, 0, FUZZ_NUM_IN_SIZE);
	fuzz_store_f32(rec + 0, pick_f32(rng, index, 0));
	fuzz_store_f32(rec + 4, pick_f32(rng, index, 1));
	fuzz_store_f32(rec + 8, pick_f32(rng, index, 2));
	fuzz_store_f32(rec + 12, pick_f32(rng, index, 3));
	fuzz_store_f32(rec + 16, pick_f32(rng, index, 4));
	fuzz_store_f32(rec + 20, pick_f32(rng, index, 5));
	fuzz_store_f64(rec + 24, pick_f64(rng, index, 0));
	fuzz_store_f64(rec + 32, pick_f64(rng, index, 1));
	if (index % 31u == 0u)
		fuzz_store_i32(rec + 40, (int32_t)INT16_MIN);
	else if (index % 31u == 1u)
		fuzz_store_i32(rec + 40, (int32_t)INT16_MAX);
	else if (index % 31u == 2u)
		fuzz_store_i32(rec + 40, (int32_t)UINT16_MAX);
	else if (index % 31u == 3u)
		fuzz_store_i32(rec + 40, INT32_MIN);
	else if (index % 31u == 4u)
		fuzz_store_i32(rec + 40, INT32_MAX);
	else
		fuzz_store_i32(rec + 40, (int32_t)fuzz_splitmix64(rng));
	fuzz_store_u32(rec + 44, index);
}

static float tile_px(uint64_t *rng, int32_t max_tiles, uint32_t rec, uint32_t lane)
{
	int32_t mode = (int32_t)((rec + lane) % 8u);
	if (mode == 0)
		return -16.0f;
	if (mode == 1)
		return 0.0f;
	if (mode == 2)
		return (float)((max_tiles - 1) * 16);
	if (mode == 3)
		return (float)(max_tiles * 16 + 8);
	if (mode == 4)
		return gen_f32_special(rng, rec + lane);
	return (float)bounded_i32(rng, 0, max_tiles * 16 - 1);
}

static void fill_collision_tile(uint8_t *rec, uint64_t *rng, uint32_t index)
{
	memset(rec, 0, FUZZ_CT_IN_SIZE);
	fuzz_store_f32(rec + 0, tile_px(rng, 4200, index, 0));
	fuzz_store_f32(rec + 4, tile_px(rng, 1200, index, 1));
	fuzz_store_f32(rec + 8, gen_f32_normal(rng) * 0.25f);
	fuzz_store_f32(rec + 12, gen_f32_normal(rng) * 0.25f);
	fuzz_store_i16(rec + 16, bounded_i16(rng, 8, 48));
	fuzz_store_i16(rec + 18, bounded_i16(rng, 8, 48));
	fuzz_store_i16(rec + 20, (index % 5u == 0u) ? (int16_t)-1 : (int16_t)1);
	fuzz_store_f32(rec + 24, (index % 7u == 0u) ? 0.0f : 0.4f);
	rec[28] = (uint8_t)(index & 1u);
	rec[29] = (uint8_t)((index >> 1) & 1u);
	rec[30] = (uint8_t)((index >> 2) & 1u);
	rec[31] = (uint8_t)((index >> 3) & 1u);
	rec[32] = (uint8_t)((index >> 4) & 1u);
	rec[33] = (uint8_t)((index >> 5) & 1u);
	fuzz_store_f32(rec + 36, fuzz_load_f32(rec + 0) - 4.0f);
	fuzz_store_f32(rec + 40, fuzz_load_f32(rec + 4) - 4.0f);
	fuzz_store_i32(rec + 44, bounded_i32(rng, 0, 4));
	fuzz_store_f32(rec + 48, (index % 3u == 0u) ? 16.0f : 1.0f);
}

static void fill_collision_query(uint8_t *rec, uint64_t *rng, uint32_t index)
{
	memset(rec, 0, FUZZ_CQ_IN_SIZE);
	fuzz_store_f32(rec + 0, tile_px(rng, 4200, index, 0));
	fuzz_store_f32(rec + 4, tile_px(rng, 1200, index, 1));
	fuzz_store_f32(rec + 8, tile_px(rng, 4200, index, 2));
	fuzz_store_f32(rec + 12, tile_px(rng, 1200, index, 3));
	fuzz_store_i16(rec + 16, bounded_i16(rng, 8, 32));
	fuzz_store_i16(rec + 18, bounded_i16(rng, 8, 32));
	fuzz_store_i16(rec + 20, bounded_i16(rng, 8, 32));
	fuzz_store_i16(rec + 22, bounded_i16(rng, 8, 32));
	fuzz_store_i32(rec + 24, bounded_i32(rng, -1, 4200));
	fuzz_store_i32(rec + 28, bounded_i32(rng, -1, 1200));
	rec[32] = (uint8_t)(index & 1u);
	rec[33] = (uint8_t)((index >> 1) & 1u);
	fuzz_store_i16(rec + 34, bounded_i16(rng, 8, 32));
	fuzz_store_i16(rec + 36, bounded_i16(rng, 8, 32));
	fuzz_store_f32(rec + 40, (index % 2u == 0u) ? 1.0f : -1.0f);
	fuzz_store_f32(rec + 44, 16.0f);
	fuzz_store_f32(rec + 48, 160.0f);
	fuzz_store_f32(rec + 52, (index % 2u == 0u) ? 1.0f : 0.0f);
	fuzz_store_f32(rec + 56, (index % 3u == 0u) ? 0.0f : 1.0f);
	(void)rng;
}

static void fill_tile_query(uint8_t *rec, uint64_t *rng, uint32_t index)
{
	memset(rec, 0, FUZZ_TQ_IN_SIZE);
	if (index % 11u == 0u) {
		fuzz_store_i32(rec + 0, -1);
		fuzz_store_i32(rec + 4, -1);
	} else if (index % 11u == 1u) {
		fuzz_store_i32(rec + 0, 0);
		fuzz_store_i32(rec + 4, 0);
	} else if (index % 11u == 2u) {
		fuzz_store_i32(rec + 0, 4199);
		fuzz_store_i32(rec + 4, 1199);
	} else if (index % 11u == 3u) {
		fuzz_store_i32(rec + 0, 4200);
		fuzz_store_i32(rec + 4, 1200);
	} else {
		fuzz_store_i32(rec + 0, bounded_i32(rng, 0, 4199));
		fuzz_store_i32(rec + 4, bounded_i32(rng, 0, 1199));
	}
	fuzz_store_i32(rec + 8, (index % 5u == 0u) ? 1 : 0);
	rec[12] = (uint8_t)(index & 1u);
}

static void fill_npc_helper(uint8_t *rec, uint64_t *rng, uint32_t index)
{
	memset(rec, 0, FUZZ_NH_IN_SIZE);
	fuzz_store_f32(rec + 0, (float)bounded_i32(rng, 0, 4000) * 16.0f);
	fuzz_store_f32(rec + 4, (float)bounded_i32(rng, 0, 800) * 16.0f);
	fuzz_store_i16(rec + 8, 18);
	fuzz_store_i16(rec + 10, 40);
	fuzz_store_i16(rec + 12, (int16_t)bounded_i32(rng, 1, 20));
	fuzz_store_i16(rec + 14, (int16_t)bounded_i32(rng, 1, 20));
	fuzz_store_f32(rec + 16, (float)bounded_i32(rng, 0, 4000) * 16.0f);
	fuzz_store_f32(rec + 20, (float)bounded_i32(rng, 0, 800) * 16.0f);
	fuzz_store_f32(rec + 24, (float)bounded_i32(rng, 0, 4000) * 16.0f);
	fuzz_store_f32(rec + 28, (float)bounded_i32(rng, 0, 800) * 16.0f);
	fuzz_store_f32(rec + 32, (float)bounded_i32(rng, 0, 4000) * 16.0f);
	fuzz_store_f32(rec + 36, (float)bounded_i32(rng, 0, 800) * 16.0f);
	rec[40] = 1;
	rec[41] = (uint8_t)(index & 1u);
	rec[42] = (uint8_t)((index >> 1) & 1u);
	rec[43] = 1;
	fuzz_store_i32(rec + 44, bounded_i32(rng, 1, 20));
}

static const int32_t k_item_types[] = { 1, 24, 58, 71, 72, 73, 74, 184, 1734, 1735, 1867, 1868, 3822, 4143 };

static void fill_player_helper(uint8_t *rec, uint64_t *rng, uint32_t index)
{
	int32_t item = k_item_types[index % (uint32_t)(sizeof(k_item_types) / sizeof(k_item_types[0]))];
	memset(rec, 0, FUZZ_PH_IN_SIZE);
	fuzz_store_i32(rec + 0, item);
	rec[4] = (uint8_t)(index & 1u);
	rec[5] = (uint8_t)((index >> 1) & 1u);
	rec[6] = (uint8_t)((index >> 2) & 1u);
	rec[7] = (uint8_t)((index >> 3) & 1u);
	rec[8] = (uint8_t)(index % 3u);
	fuzz_store_i32(rec + 12, bounded_i32(rng, 0, 400));
	rec[16] = (uint8_t)(index & 1u);
	fuzz_store_f32(rec + 20, (index % 4u == 0u) ? 1.0f : 0.8f);
	fuzz_store_i32(rec + 24, bounded_i32(rng, 0, 400));
	fuzz_store_f32(rec + 28, gen_f32_normal(rng) * 0.1f);
	fuzz_store_f32(rec + 32, 0.4f);
	fuzz_store_f32(rec + 36, 10.0f);
	fuzz_store_f32(rec + 40, (index % 5u == 0u) ? -1.0f : 1.0f);
	fuzz_store_i32(rec + 44, item);
}

static void fill_record(int group, uint8_t *rec, uint64_t *rng, uint32_t index)
{
	switch (group) {
	case FUZZ_GROUP_NUMERIC:
		fill_numeric(rec, rng, index);
		return;
	case FUZZ_GROUP_COLLISION_TILE:
		fill_collision_tile(rec, rng, index);
		return;
	case FUZZ_GROUP_COLLISION_QUERY:
		fill_collision_query(rec, rng, index);
		return;
	case FUZZ_GROUP_TILE_QUERY:
		fill_tile_query(rec, rng, index);
		return;
	case FUZZ_GROUP_NPC_HELPER:
		fill_npc_helper(rec, rng, index);
		return;
	case FUZZ_GROUP_PLAYER_HELPER:
		fill_player_helper(rec, rng, index);
		return;
	default:
		die("unknown group");
	}
}

int main(int argc, char **argv)
{
	fuzz_conf_t conf;
	const char *group_name;
	const char *output;
	const char *count_s;
	const char *seed_s;
	int group;
	uint32_t count;
	uint64_t seed;
	uint64_t rng;
	uint32_t i;
	uint32_t in_size;
	uint32_t out_size;
	fuzz_header_t hdr;
	uint8_t hdr_bytes[FUZZ_HDR_SIZE];
	uint8_t *rec;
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

	group_name = fuzz_conf_get(&conf, "group");
	output = fuzz_conf_get(&conf, "output");
	if (group_name == NULL || output == NULL)
		die("group and output are required");
	if (output[0] != '/')
		die("output must be an absolute path");
	group = fuzz_group_id(group_name);
	if (group < 0)
		die("unknown group");
	in_size = fuzz_group_in_size(group);
	out_size = fuzz_group_out_size(group);
	count_s = fuzz_conf_get(&conf, "count");
	seed_s = fuzz_conf_get(&conf, "seed");
	count = count_s ? parse_u32(count_s, "count") : fuzz_group_default_count(group);
	seed = seed_s ? parse_u64(seed_s, "seed") : UINT64_C(1);
	if (count == 0)
		die("count must be positive");

	memset(&hdr, 0, sizeof(hdr));
	hdr.magic = FUZZ_MAGIC;
	hdr.version = FUZZ_VERSION;
	{
		size_t n = strlen(group_name);
		if (n >= FUZZ_GROUP_NAME_LEN)
			die("group name too long");
		memcpy(hdr.group, group_name, n);
	}
	hdr.record_count = count;
	hdr.input_record_bytes = in_size;
	hdr.output_record_bytes = out_size;
	hdr.flags = 0;
	hdr.corpus_seed = seed;
	fuzz_header_pack(hdr_bytes, &hdr);

	rec = (uint8_t *)malloc(in_size);
	if (rec == NULL)
		die("alloc failed");
	fp = fopen(output, "wb");
	if (fp == NULL) {
		fprintf(stderr, "fuzz_gen: cannot write %s: %s\n", output, strerror(errno));
		free(rec);
		return 1;
	}
	if (fwrite(hdr_bytes, 1, FUZZ_HDR_SIZE, fp) != FUZZ_HDR_SIZE) {
		fclose(fp);
		free(rec);
		die("header write failed");
	}
	rng = seed;
	for (i = 0; i < count; i++) {
		fill_record(group, rec, &rng, i);
		if (fwrite(rec, 1, in_size, fp) != in_size) {
			fclose(fp);
			free(rec);
			die("record write failed");
		}
	}
	fclose(fp);
	free(rec);
	printf("fuzz_gen group=%s records=%u seed=%llu output=%s\n",
	       group_name, count, (unsigned long long)seed, output);
	return 0;
}
