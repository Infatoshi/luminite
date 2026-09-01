#ifndef LUMINITE_FUZZ_FORMAT_H
#define LUMINITE_FUZZ_FORMAT_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Luminite type-D fuzz corpus. Little-endian. Version 1.
 * Header is 128 bytes. Records follow with a fixed layout per group.
 * See verify/fuzz/FORMAT.md. */

#define FUZZ_MAGIC UINT32_C(0x5A464D4C)
#define FUZZ_VERSION UINT32_C(1)
#define FUZZ_HDR_SIZE 128u
#define FUZZ_GROUP_NAME_LEN 32u
#define FUZZ_FLAG_OUTPUT UINT32_C(1)

#define FUZZ_NUM_IN_SIZE 64u
#define FUZZ_NUM_OUT_SIZE 96u
#define FUZZ_CT_IN_SIZE 64u
#define FUZZ_CT_OUT_SIZE 64u
#define FUZZ_CQ_IN_SIZE 64u
#define FUZZ_CQ_OUT_SIZE 64u
#define FUZZ_TQ_IN_SIZE 16u
#define FUZZ_TQ_OUT_SIZE 32u
#define FUZZ_NH_IN_SIZE 64u
#define FUZZ_NH_OUT_SIZE 48u
#define FUZZ_PH_IN_SIZE 48u
#define FUZZ_PH_OUT_SIZE 32u

#define FUZZ_HDR_OFF_MAGIC 0u
#define FUZZ_HDR_OFF_VERSION 4u
#define FUZZ_HDR_OFF_GROUP 8u
#define FUZZ_HDR_OFF_COUNT 40u
#define FUZZ_HDR_OFF_IN_SIZE 44u
#define FUZZ_HDR_OFF_OUT_SIZE 48u
#define FUZZ_HDR_OFF_FLAGS 52u
#define FUZZ_HDR_OFF_SEED 56u
#define FUZZ_HDR_OFF_RESERVED 64u

enum {
	FUZZ_GROUP_UNKNOWN = -1,
	FUZZ_GROUP_NUMERIC = 0,
	FUZZ_GROUP_COLLISION_TILE = 1,
	FUZZ_GROUP_COLLISION_QUERY = 2,
	FUZZ_GROUP_TILE_QUERY = 3,
	FUZZ_GROUP_NPC_HELPER = 4,
	FUZZ_GROUP_PLAYER_HELPER = 5,
	FUZZ_GROUP_COUNT = 6
};

static inline uint16_t fuzz_load_u16(const uint8_t *p)
{
	uint16_t v;
	memcpy(&v, p, sizeof(v));
	return v;
}

static inline uint32_t fuzz_load_u32(const uint8_t *p)
{
	uint32_t v;
	memcpy(&v, p, sizeof(v));
	return v;
}

static inline uint64_t fuzz_load_u64(const uint8_t *p)
{
	uint64_t v;
	memcpy(&v, p, sizeof(v));
	return v;
}

static inline int16_t fuzz_load_i16(const uint8_t *p)
{
	return (int16_t)fuzz_load_u16(p);
}

static inline int32_t fuzz_load_i32(const uint8_t *p)
{
	return (int32_t)fuzz_load_u32(p);
}

static inline float fuzz_load_f32(const uint8_t *p)
{
	float v;
	memcpy(&v, p, sizeof(v));
	return v;
}

static inline double fuzz_load_f64(const uint8_t *p)
{
	double v;
	memcpy(&v, p, sizeof(v));
	return v;
}

static inline void fuzz_store_u16(uint8_t *p, uint16_t v)
{
	memcpy(p, &v, sizeof(v));
}

static inline void fuzz_store_u32(uint8_t *p, uint32_t v)
{
	memcpy(p, &v, sizeof(v));
}

static inline void fuzz_store_u64(uint8_t *p, uint64_t v)
{
	memcpy(p, &v, sizeof(v));
}

static inline void fuzz_store_i16(uint8_t *p, int16_t v)
{
	fuzz_store_u16(p, (uint16_t)v);
}

static inline void fuzz_store_i32(uint8_t *p, int32_t v)
{
	fuzz_store_u32(p, (uint32_t)v);
}

static inline void fuzz_store_f32(uint8_t *p, float v)
{
	memcpy(p, &v, sizeof(v));
}

static inline void fuzz_store_f64(uint8_t *p, double v)
{
	memcpy(p, &v, sizeof(v));
}

static inline uint32_t fuzz_f32_bits(float v)
{
	uint32_t u;
	memcpy(&u, &v, sizeof(u));
	return u;
}

static inline uint64_t fuzz_f64_bits(double v)
{
	uint64_t u;
	memcpy(&u, &v, sizeof(u));
	return u;
}

static inline float fuzz_f32_from_bits(uint32_t u)
{
	float v;
	memcpy(&v, &u, sizeof(v));
	return v;
}

static inline double fuzz_f64_from_bits(uint64_t u)
{
	double v;
	memcpy(&v, &u, sizeof(v));
	return v;
}

static inline uint64_t fuzz_splitmix64(uint64_t *s)
{
	uint64_t z = (*s += UINT64_C(0x9E3779B97F4A7C15));
	z = (z ^ (z >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
	z = (z ^ (z >> 27)) * UINT64_C(0x94D049BB133111EB);
	return z ^ (z >> 31);
}

typedef struct {
	uint32_t magic;
	uint32_t version;
	char group[FUZZ_GROUP_NAME_LEN];
	uint32_t record_count;
	uint32_t input_record_bytes;
	uint32_t output_record_bytes;
	uint32_t flags;
	uint64_t corpus_seed;
} fuzz_header_t;

static inline void fuzz_header_pack(uint8_t out[FUZZ_HDR_SIZE], const fuzz_header_t *h)
{
	memset(out, 0, FUZZ_HDR_SIZE);
	fuzz_store_u32(out + FUZZ_HDR_OFF_MAGIC, h->magic);
	fuzz_store_u32(out + FUZZ_HDR_OFF_VERSION, h->version);
	memcpy(out + FUZZ_HDR_OFF_GROUP, h->group, FUZZ_GROUP_NAME_LEN);
	fuzz_store_u32(out + FUZZ_HDR_OFF_COUNT, h->record_count);
	fuzz_store_u32(out + FUZZ_HDR_OFF_IN_SIZE, h->input_record_bytes);
	fuzz_store_u32(out + FUZZ_HDR_OFF_OUT_SIZE, h->output_record_bytes);
	fuzz_store_u32(out + FUZZ_HDR_OFF_FLAGS, h->flags);
	fuzz_store_u64(out + FUZZ_HDR_OFF_SEED, h->corpus_seed);
}

static inline int fuzz_header_unpack(fuzz_header_t *h, const uint8_t in[FUZZ_HDR_SIZE])
{
	memset(h, 0, sizeof(*h));
	h->magic = fuzz_load_u32(in + FUZZ_HDR_OFF_MAGIC);
	h->version = fuzz_load_u32(in + FUZZ_HDR_OFF_VERSION);
	memcpy(h->group, in + FUZZ_HDR_OFF_GROUP, FUZZ_GROUP_NAME_LEN);
	h->group[FUZZ_GROUP_NAME_LEN - 1u] = 0;
	h->record_count = fuzz_load_u32(in + FUZZ_HDR_OFF_COUNT);
	h->input_record_bytes = fuzz_load_u32(in + FUZZ_HDR_OFF_IN_SIZE);
	h->output_record_bytes = fuzz_load_u32(in + FUZZ_HDR_OFF_OUT_SIZE);
	h->flags = fuzz_load_u32(in + FUZZ_HDR_OFF_FLAGS);
	h->corpus_seed = fuzz_load_u64(in + FUZZ_HDR_OFF_SEED);
	if (h->magic != FUZZ_MAGIC)
		return -1;
	if (h->version != FUZZ_VERSION)
		return -2;
	return 0;
}

static inline int fuzz_group_id(const char *name)
{
	if (name == NULL)
		return FUZZ_GROUP_UNKNOWN;
	if (strcmp(name, "numeric") == 0)
		return FUZZ_GROUP_NUMERIC;
	if (strcmp(name, "collision_tile") == 0)
		return FUZZ_GROUP_COLLISION_TILE;
	if (strcmp(name, "collision_query") == 0)
		return FUZZ_GROUP_COLLISION_QUERY;
	if (strcmp(name, "tile_query") == 0)
		return FUZZ_GROUP_TILE_QUERY;
	if (strcmp(name, "npc_helper") == 0)
		return FUZZ_GROUP_NPC_HELPER;
	if (strcmp(name, "player_helper") == 0)
		return FUZZ_GROUP_PLAYER_HELPER;
	return FUZZ_GROUP_UNKNOWN;
}

static inline const char *fuzz_group_name(int id)
{
	switch (id) {
	case FUZZ_GROUP_NUMERIC:
		return "numeric";
	case FUZZ_GROUP_COLLISION_TILE:
		return "collision_tile";
	case FUZZ_GROUP_COLLISION_QUERY:
		return "collision_query";
	case FUZZ_GROUP_TILE_QUERY:
		return "tile_query";
	case FUZZ_GROUP_NPC_HELPER:
		return "npc_helper";
	case FUZZ_GROUP_PLAYER_HELPER:
		return "player_helper";
	default:
		return NULL;
	}
}

static inline int fuzz_group_needs_world(int id)
{
	return id != FUZZ_GROUP_NUMERIC;
}

static inline int fuzz_group_native_ok(int id)
{
	return id == FUZZ_GROUP_NUMERIC;
}

static inline uint32_t fuzz_group_in_size(int id)
{
	switch (id) {
	case FUZZ_GROUP_NUMERIC:
		return FUZZ_NUM_IN_SIZE;
	case FUZZ_GROUP_COLLISION_TILE:
		return FUZZ_CT_IN_SIZE;
	case FUZZ_GROUP_COLLISION_QUERY:
		return FUZZ_CQ_IN_SIZE;
	case FUZZ_GROUP_TILE_QUERY:
		return FUZZ_TQ_IN_SIZE;
	case FUZZ_GROUP_NPC_HELPER:
		return FUZZ_NH_IN_SIZE;
	case FUZZ_GROUP_PLAYER_HELPER:
		return FUZZ_PH_IN_SIZE;
	default:
		return 0;
	}
}

static inline uint32_t fuzz_group_out_size(int id)
{
	switch (id) {
	case FUZZ_GROUP_NUMERIC:
		return FUZZ_NUM_OUT_SIZE;
	case FUZZ_GROUP_COLLISION_TILE:
		return FUZZ_CT_OUT_SIZE;
	case FUZZ_GROUP_COLLISION_QUERY:
		return FUZZ_CQ_OUT_SIZE;
	case FUZZ_GROUP_TILE_QUERY:
		return FUZZ_TQ_OUT_SIZE;
	case FUZZ_GROUP_NPC_HELPER:
		return FUZZ_NH_OUT_SIZE;
	case FUZZ_GROUP_PLAYER_HELPER:
		return FUZZ_PH_OUT_SIZE;
	default:
		return 0;
	}
}

static inline uint32_t fuzz_group_default_count(int id)
{
	if (id == FUZZ_GROUP_NUMERIC)
		return 100000u;
	return 256u;
}

typedef struct {
	const char *fn;
	const char *field;
	uint32_t offset;
	uint32_t size;
} fuzz_field_t;

static const fuzz_field_t fuzz_numeric_fields[] = {
	{ "f32_to_i32", "value", 0, 4 },
	{ "f64_to_i32", "value", 4, 4 },
	{ "i32_to_i16", "value", 8, 2 },
	{ "f32_to_i16", "value", 10, 2 },
	{ "f64_to_i16", "value", 12, 2 },
	{ "math_round", "value", 16, 8 },
	{ "math_floor", "value", 24, 8 },
	{ "mathhelper_lerp", "value", 32, 4 },
	{ "mathhelper_clamp", "value", 36, 4 },
	{ "vector2_distance", "value", 40, 4 },
	{ "vector2_normalize", "x", 44, 4 },
	{ "vector2_normalize", "y", 48, 4 },
	{ "utils_to_rotation", "value", 52, 4 },
	{ "utils_rotated_by", "x", 56, 4 },
	{ "utils_rotated_by", "y", 60, 4 },
	{ "utils_angle_lerp", "value", 64, 4 },
	{ "utils_round", "x", 68, 4 },
	{ "utils_round", "y", 72, 4 },
	{ "utils_floor", "x", 76, 4 },
	{ "utils_floor", "y", 80, 4 },
};

static const fuzz_field_t fuzz_collision_tile_fields[] = {
	{ "tile_collision", "x", 0, 4 },
	{ "tile_collision", "y", 4, 4 },
	{ "tile_collision", "up", 8, 1 },
	{ "tile_collision", "down", 9, 1 },
	{ "solid_collision", "value", 10, 1 },
	{ "wet_collision", "value", 11, 1 },
	{ "slope_collision", "x", 12, 4 },
	{ "slope_collision", "y", 16, 4 },
	{ "slope_collision", "z", 20, 4 },
	{ "slope_collision", "w", 24, 4 },
	{ "stair_collision", "stair", 28, 1 },
	{ "stair_collision", "stair_fall", 29, 1 },
	{ "slope_collision", "sloping", 30, 1 },
	{ "lava_collision", "value", 31, 1 },
	{ "wet_collision", "honey", 32, 1 },
	{ "wet_collision", "shimmer", 33, 1 },
	{ "switch_tiles", "value", 34, 1 },
	{ "switch_tiles", "side_effect", 35, 1 },
	{ "any_collision", "x", 36, 4 },
	{ "any_collision", "y", 40, 4 },
	{ "is_clear_spot", "value", 44, 1 },
};

static const fuzz_field_t fuzz_collision_query_fields[] = {
	{ "can_hit", "value", 0, 1 },
	{ "can_hit_line", "value", 1, 1 },
	{ "empty_tile", "value", 2, 1 },
	{ "solid_tiles", "value", 3, 1 },
	{ "drown_collision", "value", 4, 1 },
	{ "collision_up", "value", 5, 1 },
	{ "collision_down", "value", 6, 1 },
	{ "threw", "value", 7, 1 },
	{ "laser_scan", "s0", 8, 4 },
	{ "laser_scan", "s1", 12, 4 },
	{ "laser_scan", "s2", 16, 4 },
};

static const fuzz_field_t fuzz_tile_query_fields[] = {
	{ "solid_tile", "value", 0, 1 },
	{ "solid_tile2", "value", 1, 1 },
	{ "in_world", "value", 2, 1 },
	{ "tile_empty", "value", 3, 1 },
	{ "player_los", "value", 4, 1 },
	{ "threw", "value", 5, 1 },
	{ "tile_type", "value", 8, 2 },
	{ "wall_type", "value", 10, 2 },
	{ "liquid_amount", "value", 12, 1 },
	{ "liquid_flags", "value", 13, 1 },
	{ "visibility", "value", 14, 1 },
	{ "get_tile_safely", "active", 15, 1 },
	{ "state_frame_x", "value", 16, 2 },
	{ "state_frame_y", "value", 18, 2 },
	{ "state_bits", "value", 20, 4 },
	{ "get_tile_safely", "type", 24, 2 },
	{ "get_tile_safely", "wall", 26, 2 },
};

static const fuzz_field_t fuzz_npc_helper_fields[] = {
	{ "direction_to", "x", 0, 4 },
	{ "direction_to", "y", 4, 4 },
	{ "distance_from", "value", 8, 4 },
	{ "count_npcs", "value", 12, 4 },
	{ "any_npcs", "value", 16, 1 },
	{ "target_closest", "target", 18, 2 },
	{ "get_target_data", "type", 20, 4 },
	{ "get_target_data", "x", 24, 4 },
	{ "get_target_data", "y", 28, 4 },
	{ "get_target_data", "width", 32, 4 },
	{ "get_target_data", "height", 36, 4 },
	{ "target_closest", "direction", 40, 4 },
};

static const fuzz_field_t fuzz_player_helper_fields[] = {
	{ "get_item_grab_range", "value", 0, 4 },
	{ "check_mana", "cost", 4, 4 },
	{ "check_mana", "ok", 8, 1 },
	{ "check_mana", "mana_after", 12, 4 },
	{ "apply_gravity", "value", 16, 4 },
	{ "apply_gravity_dir", "value", 20, 4 },
	{ "get_weapon_damage", "value", 24, 4 },
};

static inline const fuzz_field_t *fuzz_group_fields(int id, size_t *count)
{
	switch (id) {
	case FUZZ_GROUP_NUMERIC:
		*count = sizeof(fuzz_numeric_fields) / sizeof(fuzz_numeric_fields[0]);
		return fuzz_numeric_fields;
	case FUZZ_GROUP_COLLISION_TILE:
		*count = sizeof(fuzz_collision_tile_fields) / sizeof(fuzz_collision_tile_fields[0]);
		return fuzz_collision_tile_fields;
	case FUZZ_GROUP_COLLISION_QUERY:
		*count = sizeof(fuzz_collision_query_fields) / sizeof(fuzz_collision_query_fields[0]);
		return fuzz_collision_query_fields;
	case FUZZ_GROUP_TILE_QUERY:
		*count = sizeof(fuzz_tile_query_fields) / sizeof(fuzz_tile_query_fields[0]);
		return fuzz_tile_query_fields;
	case FUZZ_GROUP_NPC_HELPER:
		*count = sizeof(fuzz_npc_helper_fields) / sizeof(fuzz_npc_helper_fields[0]);
		return fuzz_npc_helper_fields;
	case FUZZ_GROUP_PLAYER_HELPER:
		*count = sizeof(fuzz_player_helper_fields) / sizeof(fuzz_player_helper_fields[0]);
		return fuzz_player_helper_fields;
	default:
		*count = 0;
		return NULL;
	}
}

enum { FUZZ_CONF_MAX_KEYS = 32, FUZZ_CONF_KEY = 64, FUZZ_CONF_VAL = 1024 };

typedef struct {
	int count;
	char keys[FUZZ_CONF_MAX_KEYS][FUZZ_CONF_KEY];
	char vals[FUZZ_CONF_MAX_KEYS][FUZZ_CONF_VAL];
} fuzz_conf_t;

static inline int fuzz_conf_add(fuzz_conf_t *c, const char *key, const char *val)
{
	int i;
	if (c->count >= FUZZ_CONF_MAX_KEYS)
		return -1;
	for (i = 0; i < c->count; i++) {
		if (strcmp(c->keys[i], key) == 0)
			return -2;
	}
	if (strlen(key) >= FUZZ_CONF_KEY || strlen(val) >= FUZZ_CONF_VAL)
		return -3;
	memcpy(c->keys[c->count], key, strlen(key) + 1u);
	memcpy(c->vals[c->count], val, strlen(val) + 1u);
	c->count++;
	return 0;
}

static inline const char *fuzz_conf_get(const fuzz_conf_t *c, const char *key)
{
	int i;
	for (i = 0; i < c->count; i++) {
		if (strcmp(c->keys[i], key) == 0)
			return c->vals[i];
	}
	return NULL;
}

static inline int fuzz_conf_parse_line(fuzz_conf_t *c, char *line)
{
	char *eq;
	char *key;
	char *val;
	size_t n;
	while (*line == ' ' || *line == '\t')
		line++;
	n = strlen(line);
	while (n > 0 && (line[n - 1u] == '\n' || line[n - 1u] == '\r' || line[n - 1u] == ' ' || line[n - 1u] == '\t')) {
		line[n - 1u] = 0;
		n--;
	}
	if (n == 0 || line[0] == '#')
		return 0;
	eq = strchr(line, '=');
	if (eq == NULL)
		return -1;
	*eq = 0;
	key = line;
	val = eq + 1;
	while (*val == ' ' || *val == '\t')
		val++;
	n = strlen(key);
	while (n > 0 && (key[n - 1u] == ' ' || key[n - 1u] == '\t')) {
		key[n - 1u] = 0;
		n--;
	}
	if (n == 0)
		return -1;
	if ((val[0] == '"' || val[0] == '\'') && val[0] == val[strlen(val) - 1u] && strlen(val) >= 2u) {
		val[strlen(val) - 1u] = 0;
		val++;
	}
	return fuzz_conf_add(c, key, val);
}

#endif
