#include "fuzz_format.h"
#include "fuzz_sha256.h"
#include "terraria/fuzz_groups.h"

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

typedef int (*fuzz_ready_fn)(void);
typedef void (*fuzz_eval_fn)(const tr_fuzz_ctx_t *, const uint8_t *, uint8_t *);

static const fuzz_ready_fn k_ready[FUZZ_GROUP_COUNT] = {
	tr_fuzz_numeric_ready,
	tr_fuzz_collision_tile_ready,
	tr_fuzz_collision_query_ready,
	tr_fuzz_tile_query_ready,
	tr_fuzz_npc_helper_ready,
	tr_fuzz_player_helper_ready,
};

static const fuzz_eval_fn k_eval[FUZZ_GROUP_COUNT] = {
	tr_fuzz_numeric_eval,
	tr_fuzz_collision_tile_eval,
	tr_fuzz_collision_query_eval,
	tr_fuzz_tile_query_eval,
	tr_fuzz_npc_helper_eval,
	tr_fuzz_player_helper_eval,
};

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
	tr_fuzz_ctx_t ctx;
	tr_ck_arena_t arena;
	tr_checkpoint_t ck;
	void *arena_mem = NULL;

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
	if (!k_ready[group]()) {
		fprintf(stderr, "fuzz_echo: group '%s' is unimplemented\n", hdr.group);
		free(in_bytes);
		return 2;
	}
	memset(&ctx, 0, sizeof(ctx));
	if (fuzz_group_needs_world(group)) {
		const char *world = fuzz_conf_get(&conf, "world");
		const char *arena_text = fuzz_conf_get(&conf, "arena_bytes");
		size_t arena_bytes = (size_t)1 << 30;
		char err[512];
		int rc;
		if (world == NULL || world[0] != '/') {
			free(in_bytes);
			die("world must be an absolute checkpoint path for this group");
		}
		if (arena_text != NULL)
			arena_bytes = (size_t)strtoull(arena_text, NULL, 10);
		arena_mem = malloc(arena_bytes);
		if (arena_mem == NULL) {
			free(in_bytes);
			die("arena alloc failed");
		}
		if (tr_ck_arena_init(&arena, arena_mem, arena_bytes) != TR_CK_OK) {
			free(in_bytes);
			die("arena init failed");
		}
		tr_checkpoint_init(&ck);
		rc = tr_checkpoint_load(world, &arena, &ck, err, sizeof(err));
		if (rc != TR_CK_OK) {
			fprintf(stderr, "fuzz_echo: world load failed (%s): %s\n", tr_ck_strerror(rc), err);
			free(in_bytes);
			return 1;
		}
		ctx.ck = &ck;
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
		k_eval[group](&ctx, in_rec, out_rec);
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
	if (ctx.ck != NULL)
		tr_checkpoint_release(&ck);
	free(arena_mem);
	return 0;
}
