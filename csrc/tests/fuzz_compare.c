#include "fuzz_format.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void die(const char *msg)
{
	fprintf(stderr, "fuzz_compare: %s\n", msg);
	exit(1);
}

static int conf_load_file(fuzz_conf_t *c, const char *path)
{
	FILE *fp = fopen(path, "r");
	char line[2048];
	if (fp == NULL) {
		fprintf(stderr, "fuzz_compare: cannot open conf %s: %s\n", path, strerror(errno));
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
		fprintf(stderr, "fuzz_compare: cannot open %s: %s\n", path, strerror(errno));
		exit(1);
	}
	if (fseek(fp, 0, SEEK_END) != 0) {
		fclose(fp);
		die("seek failed");
	}
	sz = ftell(fp);
	if (sz < (long)FUZZ_HDR_SIZE) {
		fclose(fp);
		die("file too small");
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

static void print_hex(const uint8_t *p, uint32_t n)
{
	uint32_t i;
	for (i = 0; i < n; i++)
		printf("%02x", p[i]);
}

static void print_bits(const uint8_t *p, uint32_t n)
{
	if (n == 1u)
		printf("0x%02x", p[0]);
	else if (n == 2u)
		printf("0x%04x", (unsigned)fuzz_load_u16(p));
	else if (n == 4u)
		printf("0x%08x", fuzz_load_u32(p));
	else if (n == 8u)
		printf("0x%016llx", (unsigned long long)fuzz_load_u64(p));
	else
		print_hex(p, n);
}

static void dump_input_record(int group, const uint8_t *rec, uint32_t size)
{
	printf("input_hex=");
	print_hex(rec, size);
	printf("\n");
	if (group == FUZZ_GROUP_NUMERIC) {
		printf("input f32_a=%08x f32_b=%08x f32_c=%08x f32_d=%08x f64_x=%016llx f64_y=%016llx i32=%d\n",
		       fuzz_f32_bits(fuzz_load_f32(rec + 0)),
		       fuzz_f32_bits(fuzz_load_f32(rec + 4)),
		       fuzz_f32_bits(fuzz_load_f32(rec + 8)),
		       fuzz_f32_bits(fuzz_load_f32(rec + 12)),
		       (unsigned long long)fuzz_f64_bits(fuzz_load_f64(rec + 24)),
		       (unsigned long long)fuzz_f64_bits(fuzz_load_f64(rec + 32)),
		       fuzz_load_i32(rec + 40));
	}
}

int main(int argc, char **argv)
{
	fuzz_conf_t conf;
	const char *expected_path;
	const char *actual_path;
	const char *input_path;
	uint8_t *exp_bytes;
	uint8_t *act_bytes;
	uint8_t *in_bytes = NULL;
	size_t exp_len;
	size_t act_len;
	size_t in_len = 0;
	fuzz_header_t exp_h;
	fuzz_header_t act_h;
	fuzz_header_t in_h;
	int group;
	uint32_t out_size;
	uint32_t in_size;
	size_t nfields;
	const fuzz_field_t *fields;
	uint32_t i;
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

	expected_path = fuzz_conf_get(&conf, "expected");
	actual_path = fuzz_conf_get(&conf, "actual");
	input_path = fuzz_conf_get(&conf, "input");
	if (expected_path == NULL || actual_path == NULL)
		die("expected and actual are required");
	if (expected_path[0] != '/' || actual_path[0] != '/')
		die("paths must be absolute");
	if (input_path != NULL && input_path[0] != '/')
		die("input must be an absolute path");

	exp_bytes = read_all(expected_path, &exp_len);
	act_bytes = read_all(actual_path, &act_len);
	if (fuzz_header_unpack(&exp_h, exp_bytes) != 0 || fuzz_header_unpack(&act_h, act_bytes) != 0) {
		free(exp_bytes);
		free(act_bytes);
		die("bad output header");
	}
	if (strcmp(exp_h.group, act_h.group) != 0) {
		fprintf(stderr, "fuzz_compare: group mismatch %s vs %s\n", exp_h.group, act_h.group);
		free(exp_bytes);
		free(act_bytes);
		return 1;
	}
	group = fuzz_group_id(exp_h.group);
	if (group < 0) {
		free(exp_bytes);
		free(act_bytes);
		die("unknown group");
	}
	if (exp_h.record_count != act_h.record_count || exp_h.corpus_seed != act_h.corpus_seed
	    || exp_h.input_record_bytes != act_h.input_record_bytes
	    || exp_h.output_record_bytes != act_h.output_record_bytes) {
		free(exp_bytes);
		free(act_bytes);
		die("header fields do not match");
	}
	out_size = fuzz_group_out_size(group);
	in_size = fuzz_group_in_size(group);
	if (exp_h.output_record_bytes != out_size || exp_h.input_record_bytes != in_size) {
		free(exp_bytes);
		free(act_bytes);
		die("record size mismatch");
	}
	if (exp_len != (size_t)FUZZ_HDR_SIZE + (size_t)exp_h.record_count * (size_t)out_size
	    || act_len != exp_len) {
		free(exp_bytes);
		free(act_bytes);
		die("output length mismatch");
	}
	if (input_path != NULL) {
		in_bytes = read_all(input_path, &in_len);
		if (fuzz_header_unpack(&in_h, in_bytes) != 0) {
			free(exp_bytes);
			free(act_bytes);
			free(in_bytes);
			die("bad input header");
		}
		if (strcmp(in_h.group, exp_h.group) != 0 || in_h.record_count != exp_h.record_count
		    || in_h.corpus_seed != exp_h.corpus_seed) {
			free(exp_bytes);
			free(act_bytes);
			free(in_bytes);
			die("input header does not match outputs");
		}
		if (in_len != (size_t)FUZZ_HDR_SIZE + (size_t)in_h.record_count * (size_t)in_size) {
			free(exp_bytes);
			free(act_bytes);
			free(in_bytes);
			die("input length mismatch");
		}
	}

	fields = fuzz_group_fields(group, &nfields);
	if (fields == NULL || nfields == 0) {
		free(exp_bytes);
		free(act_bytes);
		free(in_bytes);
		die("no field table");
	}

	for (i = 0; i < exp_h.record_count; i++) {
		const uint8_t *e = exp_bytes + FUZZ_HDR_SIZE + (size_t)i * (size_t)out_size;
		const uint8_t *g = act_bytes + FUZZ_HDR_SIZE + (size_t)i * (size_t)out_size;
		size_t f;
		if (memcmp(e, g, out_size) == 0)
			continue;
		for (f = 0; f < nfields; f++) {
			const uint8_t *eb;
			const uint8_t *gb;
			if (fields[f].offset + fields[f].size > out_size)
				die("field table overflow");
			eb = e + fields[f].offset;
			gb = g + fields[f].offset;
			if (memcmp(eb, gb, fields[f].size) == 0)
				continue;
			printf("mismatch record=%u function=%s field=%s expected=", i, fields[f].fn, fields[f].field);
			print_bits(eb, fields[f].size);
			printf(" actual=");
			print_bits(gb, fields[f].size);
			printf("\n");
			if (in_bytes != NULL)
				dump_input_record(group, in_bytes + FUZZ_HDR_SIZE + (size_t)i * (size_t)in_size, in_size);
			free(exp_bytes);
			free(act_bytes);
			free(in_bytes);
			return 1;
		}
		printf("mismatch record=%u function=padding field=bytes expected=", i);
		print_hex(e, out_size);
		printf(" actual=");
		print_hex(g, out_size);
		printf("\n");
		if (in_bytes != NULL)
			dump_input_record(group, in_bytes + FUZZ_HDR_SIZE + (size_t)i * (size_t)in_size, in_size);
		free(exp_bytes);
		free(act_bytes);
		free(in_bytes);
		return 1;
	}

	printf("fuzz_compare match group=%s records=%u\n", exp_h.group, exp_h.record_count);
	free(exp_bytes);
	free(act_bytes);
	free(in_bytes);
	return 0;
}
