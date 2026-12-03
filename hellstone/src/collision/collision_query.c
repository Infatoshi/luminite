#include "terraria/collision_query.h"
#include "terraria/numeric.h"

#include <math.h>
#include <stddef.h>

#ifndef TR_STATE_HALF_BLOCK
#define TR_STATE_HALF_BLOCK UINT32_C(0x01000000)
#define TR_STATE_SLOPE_SHIFT 25
#define TR_STATE_SLOPE_MASK UINT32_C(0x0e000000)
#endif

#define TR_CQ_LIQUID_LAVA 1
#define TR_CQ_LIQUID_SHIMMER 3

#include "tile_solid.inc"
#include "tile_solid_top.inc"

static int32_t cs_add(int32_t a, int32_t b)
{
	return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
	return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
	return (int32_t)((uint32_t)a * (uint32_t)b);
}

static int32_t cs_abs_i32(int32_t x)
{
	if (x >= 0)
		return x;
	return (int32_t)(0u - (uint32_t)x);
}

static int32_t cs_sign_i32(int32_t x)
{
	if (x < 0)
		return -1;
	if (x > 0)
		return 1;
	return 0;
}

static int32_t cs_clamp_i32(int32_t value, int32_t minv, int32_t maxv)
{
	if (value > maxv)
		return maxv;
	if (value < minv)
		return minv;
	return value;
}

static float cs_abs_f32(float x)
{
	if (x < 0.0f)
		return -x;
	return x;
}

static float vec_length(float x, float y)
{
	return (float)sqrt((double)((x * x) + (y * y)));
}

static int tile_index(const tr_collision_query_t *cq, int32_t x, int32_t y,
		      size_t *id)
{
	if (cq == NULL || cq->world == NULL)
		return 0;
	if (x < 0 || y < 0 || x >= cq->max_tiles_x || y >= cq->max_tiles_y)
		return 0;
	*id = tr_tile_id(cq->world, x, y);
	return 1;
}

/* Per-call: set at the start of each query, read only inside it. */
static _Thread_local const tr_collision_query_t *s_cq;

static int tbl_solid(int32_t type, int *threw)
{
	const uint8_t *table = tr_cq_tile_solid;
	int32_t n = TR_CQ_TILE_COUNT;

	if (s_cq != NULL && s_cq->tile_solid != NULL) {
		table = s_cq->tile_solid;
		n = s_cq->tile_solid_len;
	}
	if (type < 0 || type >= n) {
		*threw = 1;
		return 0;
	}
	return table[type] != 0;
}

static int tbl_solid_top(int32_t type, int *threw)
{
	const uint8_t *table = tr_cq_tile_solid_top;
	int32_t n = TR_CQ_TILE_COUNT;

	if (s_cq != NULL && s_cq->tile_solid_top != NULL) {
		table = s_cq->tile_solid_top;
		n = s_cq->tile_solid_top_len;
	}
	if (type < 0 || type >= n) {
		*threw = 1;
		return 0;
	}
	return table[type] != 0;
}

/* active, not actuated, solid, not solidTop. -1 table throw. */
static int blocks_core(const tr_world_t *w, size_t id, int *threw)
{
	uint32_t bits = w->state[id].bits;
	int32_t type;

	if ((bits & TR_STATE_ACTUATED) != 0)
		return 0;
	if ((bits & TR_STATE_ACTIVE) == 0)
		return 0;
	type = (int32_t)w->tile_type[id];
	if (!tbl_solid(type, threw))
		return 0;
	if (*threw)
		return 0;
	if (tbl_solid_top(type, threw))
		return 0;
	return 1;
}

static int blocks_flat(const tr_world_t *w, size_t id, int *threw)
{
	uint32_t bits;
	int core;

	core = blocks_core(w, id, threw);
	if (*threw || !core)
		return 0;
	bits = w->state[id].bits;
	if ((bits & TR_STATE_SLOPE_MASK) != 0)
		return 0;
	if ((bits & TR_STATE_HALF_BLOCK) != 0)
		return 0;
	return 1;
}

static int32_t clamp_canhit(int32_t v, int32_t max_tiles)
{
	if (v <= 1)
		v = 1;
	if (v >= max_tiles)
		v = cs_sub(max_tiles, 1);
	return v;
}

static int32_t tile_slope(const tr_world_t *w, size_t id)
{
	return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
			 >> TR_STATE_SLOPE_SHIFT);
}

static int tile_block_type(const tr_world_t *w, size_t id)
{
	int32_t slope;

	if ((w->state[id].bits & TR_STATE_HALF_BLOCK) != 0)
		return 1;
	slope = tile_slope(w, id);
	if (slope > 0)
		return (int)cs_add(slope, 1);
	return 0;
}

void tr_collision_query_init(tr_collision_query_t *cq, const tr_world_t *world)
{
	cq->world = world;
	cq->max_tiles_x = (world != NULL) ? world->width : 0;
	cq->max_tiles_y = (world != NULL) ? world->height : 0;
	cq->up = 0;
	cq->down = 0;
	cq->players = NULL;
	cq->player_count = 0;
	cq->npcs = NULL;
	cq->npc_count = 0;
	cq->tile_solid = NULL;
	cq->tile_solid_len = 0;
	cq->tile_solid_top = NULL;
	cq->tile_solid_top_len = 0;
}

/* Collision.CanHit (Point overload). Collision.cs 317-386. */
int tr_collision_can_hit(const tr_collision_query_t *cq, float x1, float y1,
			 int32_t w1, int32_t h1, float x2, float y2, int32_t w2,
			 int32_t h2)
{
	s_cq = cq;
	int32_t p1x = tr_f32_to_i32(x1);
	int32_t p1y = tr_f32_to_i32(y1);
	int32_t p2x = tr_f32_to_i32(x2);
	int32_t p2y = tr_f32_to_i32(y2);
	int32_t num = cs_add(p1x, w1 / 2) / 16;
	int32_t num2 = cs_add(p1y, h1 / 2) / 16;
	int32_t num3 = cs_add(p2x, w2 / 2) / 16;
	int32_t num4 = cs_add(p2y, h2 / 2) / 16;
	const tr_world_t *w;

	if (cq == NULL || cq->world == NULL)
		return 0;
	w = cq->world;
	num = clamp_canhit(num, cq->max_tiles_x);
	num3 = clamp_canhit(num3, cq->max_tiles_x);
	num2 = clamp_canhit(num2, cq->max_tiles_y);
	num4 = clamp_canhit(num4, cq->max_tiles_y);
	for (;;) {
		int32_t num5 = cs_abs_i32(cs_sub(num, num3));
		int32_t num6 = cs_abs_i32(cs_sub(num2, num4));
		size_t id;
		int threw = 0;
		int blk;

		if (num == num3 && num2 == num4)
			return 1;
		if (num5 > num6) {
			size_t id_up;
			size_t id_dn;
			int a;
			int b;

			num = (num >= num3) ? cs_sub(num, 1) : cs_add(num, 1);
			if (!tile_index(cq, num, cs_sub(num2, 1), &id_up))
				return 0;
			if (!tile_index(cq, num, cs_add(num2, 1), &id_dn))
				return 0;
			a = blocks_flat(w, id_up, &threw);
			if (threw)
				return 0;
			b = blocks_flat(w, id_dn, &threw);
			if (threw)
				return 0;
			if (a && b)
				return 0;
		} else {
			size_t id_l;
			size_t id_r;
			int a;
			int b;

			num2 = (num2 >= num4) ? cs_sub(num2, 1) : cs_add(num2, 1);
			if (!tile_index(cq, cs_sub(num, 1), num2, &id_l))
				return 0;
			if (!tile_index(cq, cs_add(num, 1), num2, &id_r))
				return 0;
			a = blocks_flat(w, id_l, &threw);
			if (threw)
				return 0;
			b = blocks_flat(w, id_r, &threw);
			if (threw)
				return 0;
			if (a && b)
				return 0;
		}
		if (!tile_index(cq, num, num2, &id))
			return 0;
		blk = blocks_core(w, id, &threw);
		if (threw)
			return 0;
		if (blk)
			return 0;
	}
}

/* Collision.CanHitLine. Collision.cs 462-615. */
int tr_collision_can_hit_line(const tr_collision_query_t *cq, float x1, float y1,
			      int32_t w1, int32_t h1, float x2, float y2,
			      int32_t w2, int32_t h2)
{
	s_cq = cq;
	int32_t num = tr_f32_to_i32((x1 + (float)(w1 / 2)) / 16.0f);
	int32_t num2 = tr_f32_to_i32((y1 + (float)(h1 / 2)) / 16.0f);
	int32_t num3 = tr_f32_to_i32((x2 + (float)(w2 / 2)) / 16.0f);
	int32_t num4 = tr_f32_to_i32((y2 + (float)(h2 / 2)) / 16.0f);
	float num5;
	float num6;
	float num7 = 1.0f;
	float num8 = 1.0f;
	float num9 = 0.0f;
	float num10 = 0.0f;
	int32_t num11 = 1;
	int32_t num12;
	int32_t num13;
	int32_t num14;
	int32_t num15;
	int flag = 0;
	int flag2 = 0;
	const tr_world_t *w;

	if (cq == NULL || cq->world == NULL)
		return 0;
	w = cq->world;
	num = clamp_canhit(num, cq->max_tiles_x);
	num3 = clamp_canhit(num3, cq->max_tiles_x);
	num2 = clamp_canhit(num2, cq->max_tiles_y);
	num4 = clamp_canhit(num4, cq->max_tiles_y);
	num5 = (float)cs_abs_i32(cs_sub(num, num3));
	num6 = (float)cs_abs_i32(cs_sub(num2, num4));
	if (num5 == 0.0f && num6 == 0.0f)
		return 1;
	if (num5 == 0.0f || num6 == 0.0f) {
		if (num5 == 0.0f)
			num7 = 0.0f;
		if (num6 == 0.0f)
			num8 = 0.0f;
	} else if (num5 > num6) {
		num7 = num5 / num6;
	} else {
		num8 = num6 / num5;
	}
	if (num2 < num4)
		num11 = 2;
	num12 = tr_f32_to_i32(num5);
	num13 = tr_f32_to_i32(num6);
	num14 = cs_sign_i32(cs_sub(num3, num));
	num15 = cs_sign_i32(cs_sub(num4, num2));
	do {
		if (num11 == 2) {
			int32_t num17;
			int32_t j;

			num9 += num7;
			num17 = tr_f32_to_i32(num9);
			num9 = fmodf(num9, 1.0f);
			for (j = 0; j < num17; j++) {
				size_t id4;
				size_t id5;
				size_t id6;
				int threw = 0;
				int a;
				int b;
				int c;

				if (!tile_index(cq, num, cs_sub(num2, 1), &id4))
					return 0;
				if (!tile_index(cq, num, num2, &id6))
					return 0;
				if (!tile_index(cq, num, cs_add(num2, 1), &id5))
					return 0;
				a = blocks_core(w, id4, &threw);
				if (threw)
					return 0;
				b = blocks_core(w, id5, &threw);
				if (threw)
					return 0;
				c = blocks_core(w, id6, &threw);
				if (threw)
					return 0;
				if (a || b || c)
					return 0;
				if (num12 == 0 && num13 == 0) {
					flag = 1;
					break;
				}
				num = cs_add(num, num14);
				num12 = cs_sub(num12, 1);
				if (num12 == 0 && num13 == 0 && num17 == 1)
					flag2 = 1;
			}
			if (num13 != 0)
				num11 = 1;
		} else if (num11 == 1) {
			int32_t num16;
			int32_t i;

			num10 += num8;
			num16 = tr_f32_to_i32(num10);
			num10 = fmodf(num10, 1.0f);
			for (i = 0; i < num16; i++) {
				size_t id_l;
				size_t id_c;
				size_t id_r;
				int threw = 0;
				int a;
				int b;
				int c;

				if (!tile_index(cq, cs_sub(num, 1), num2, &id_l))
					return 0;
				if (!tile_index(cq, num, num2, &id_c))
					return 0;
				if (!tile_index(cq, cs_add(num, 1), num2, &id_r))
					return 0;
				a = blocks_core(w, id_l, &threw);
				if (threw)
					return 0;
				b = blocks_core(w, id_r, &threw);
				if (threw)
					return 0;
				c = blocks_core(w, id_c, &threw);
				if (threw)
					return 0;
				if (a || b || c)
					return 0;
				if (num12 == 0 && num13 == 0) {
					flag = 1;
					break;
				}
				num2 = cs_add(num2, num15);
				num13 = cs_sub(num13, 1);
				if (num12 == 0 && num13 == 0 && num16 == 1)
					flag2 = 1;
			}
			if (num12 != 0)
				num11 = 2;
		}
		{
			size_t id7;
			int threw = 0;
			int blk;

			if (!tile_index(cq, num, num2, &id7))
				return 0;
			blk = blocks_core(w, id7, &threw);
			if (threw)
				return 0;
			if (blk)
				return 0;
		}
	} while (!(flag || flag2));
	return 1;
}

/* Collision.TupleHitLine. Collision.cs 617-788. */
static int tuple_hit_line(const tr_collision_query_t *cq, int32_t x1, int32_t y1,
			  int32_t x2, int32_t y2, int32_t ignore_x,
			  int32_t ignore_y, int32_t *col_x, int32_t *col_y)
{
	int32_t value = x1;
	int32_t value2 = y1;
	int32_t value3 = x2;
	int32_t value4 = y2;
	float num;
	float num2;
	float num3 = 1.0f;
	float num4 = 1.0f;
	float num5 = 0.0f;
	float num6 = 0.0f;
	int32_t num7 = 1;
	int32_t num8;
	int32_t num9;
	int32_t num10;
	int32_t num11;
	int flag = 0;
	int flag2 = 0;
	const tr_world_t *w;

	if (cq == NULL || cq->world == NULL) {
		*col_x = x1;
		*col_y = y1;
		return 0;
	}
	w = cq->world;
	value = cs_clamp_i32(value, 1, cs_sub(cq->max_tiles_x, 1));
	value3 = cs_clamp_i32(value3, 1, cs_sub(cq->max_tiles_x, 1));
	value2 = cs_clamp_i32(value2, 1, cs_sub(cq->max_tiles_y, 1));
	value4 = cs_clamp_i32(value4, 1, cs_sub(cq->max_tiles_y, 1));
	num = (float)cs_abs_i32(cs_sub(value, value3));
	num2 = (float)cs_abs_i32(cs_sub(value2, value4));
	if (num == 0.0f && num2 == 0.0f) {
		*col_x = value;
		*col_y = value2;
		return 1;
	}
	if (num == 0.0f || num2 == 0.0f) {
		if (num == 0.0f)
			num3 = 0.0f;
		if (num2 == 0.0f)
			num4 = 0.0f;
	} else if (num > num2) {
		num3 = num / num2;
	} else {
		num4 = num2 / num;
	}
	if (value2 < value4)
		num7 = 2;
	num8 = tr_f32_to_i32(num);
	num9 = tr_f32_to_i32(num2);
	num10 = cs_sign_i32(cs_sub(value3, value));
	num11 = cs_sign_i32(cs_sub(value4, value2));
	do {
		if (num7 == 2) {
			int32_t num13;
			int32_t j;

			num5 += num3;
			num13 = tr_f32_to_i32(num5);
			num5 = fmodf(num5, 1.0f);
			for (j = 0; j < num13; j++) {
				size_t id4;
				size_t id5;
				size_t id6;
				int threw = 0;
				int a;
				int b;
				int c;

				if (!tile_index(cq, value, cs_sub(value2, 1), &id4)
				    || !tile_index(cq, value, cs_add(value2, 1),
						   &id5)
				    || !tile_index(cq, value, value2, &id6)) {
					*col_x = x1;
					*col_y = y1;
					return 0;
				}
				a = blocks_core(w, id4, &threw);
				if (threw) {
					*col_x = x1;
					*col_y = y1;
					return 0;
				}
				b = blocks_core(w, id5, &threw);
				if (threw) {
					*col_x = x1;
					*col_y = y1;
					return 0;
				}
				c = blocks_core(w, id6, &threw);
				if (threw) {
					*col_x = x1;
					*col_y = y1;
					return 0;
				}
				if (ignore_y != -1 && num11 < 0 && a) {
					*col_x = value;
					*col_y = cs_sub(value2, 1);
					return 1;
				}
				if (ignore_y != 1 && num11 > 0 && b) {
					*col_x = value;
					*col_y = cs_add(value2, 1);
					return 1;
				}
				if (c) {
					*col_x = value;
					*col_y = value2;
					return 1;
				}
				if (num8 == 0 && num9 == 0) {
					flag = 1;
					break;
				}
				value = cs_add(value, num10);
				num8 = cs_sub(num8, 1);
				if (num8 == 0 && num9 == 0 && num13 == 1)
					flag2 = 1;
			}
			if (num9 != 0)
				num7 = 1;
		} else if (num7 == 1) {
			int32_t num12;
			int32_t i;

			num6 += num4;
			num12 = tr_f32_to_i32(num6);
			num6 = fmodf(num6, 1.0f);
			for (i = 0; i < num12; i++) {
				size_t id_l;
				size_t id_r;
				size_t id_c;
				int threw = 0;
				int a;
				int b;
				int c;

				if (!tile_index(cq, cs_sub(value, 1), value2,
						&id_l)
				    || !tile_index(cq, cs_add(value, 1),
						   value2, &id_r)
				    || !tile_index(cq, value, value2, &id_c)) {
					*col_x = x1;
					*col_y = y1;
					return 0;
				}
				a = blocks_core(w, id_l, &threw);
				if (threw) {
					*col_x = x1;
					*col_y = y1;
					return 0;
				}
				b = blocks_core(w, id_r, &threw);
				if (threw) {
					*col_x = x1;
					*col_y = y1;
					return 0;
				}
				c = blocks_core(w, id_c, &threw);
				if (threw) {
					*col_x = x1;
					*col_y = y1;
					return 0;
				}
				if (ignore_x != -1 && num10 < 0 && a) {
					*col_x = cs_sub(value, 1);
					*col_y = value2;
					return 1;
				}
				if (ignore_x != 1 && num10 > 0 && b) {
					*col_x = cs_add(value, 1);
					*col_y = value2;
					return 1;
				}
				if (c) {
					*col_x = value;
					*col_y = value2;
					return 1;
				}
				if (num8 == 0 && num9 == 0) {
					flag = 1;
					break;
				}
				value2 = cs_add(value2, num11);
				num9 = cs_sub(num9, 1);
				if (num8 == 0 && num9 == 0 && num12 == 1)
					flag2 = 1;
			}
			if (num8 != 0)
				num7 = 2;
		}
		{
			size_t id7;
			int threw = 0;
			int blk;

			if (!tile_index(cq, value, value2, &id7)) {
				*col_x = x1;
				*col_y = y1;
				return 0;
			}
			blk = blocks_core(w, id7, &threw);
			if (threw) {
				*col_x = x1;
				*col_y = y1;
				return 0;
			}
			if (blk) {
				*col_x = value;
				*col_y = value2;
				return 1;
			}
		}
	} while (!(flag || flag2));
	*col_x = value;
	*col_y = value2;
	return 1;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
			   int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
	return bx < cs_add(ax, aw) && ax < cs_add(bx, bw) && by < cs_add(ay, ah)
	       && ay < cs_add(by, bh);
}

/* Collision.EmptyTile. Collision.cs 960-977. */
int tr_collision_empty_tile(const tr_collision_query_t *cq, int32_t i,
			    int32_t j, int ignore_tiles, int *out)
{
	s_cq = cq;
	size_t id;
	int32_t rx;
	int32_t ry;
	int32_t k;
	int32_t n;

	if (cq == NULL || cq->world == NULL || out == NULL)
		return TR_CQ_THREW;
	rx = cs_mul(i, 16);
	ry = cs_mul(j, 16);
	if (!tile_index(cq, i, j, &id))
		return TR_CQ_THREW;
	if ((cq->world->state[id].bits & TR_STATE_ACTIVE) != 0 && !ignore_tiles) {
		*out = 0;
		return TR_CQ_OK;
	}
	n = cq->player_count;
	if (n > TR_CQ_MAX_PLAYERS)
		n = TR_CQ_MAX_PLAYERS;
	for (k = 0; k < n; k++) {
		const tr_cq_entity_t *p = &cq->players[k];
		if (!p->active || p->dead || p->ghost)
			continue;
		if (rect_intersects(rx, ry, 16, 16, p->x, p->y, p->width,
				    p->height)) {
			*out = 0;
			return TR_CQ_OK;
		}
	}
	n = cq->npc_count;
	if (n > TR_CQ_MAX_NPCS)
		n = TR_CQ_MAX_NPCS;
	for (k = 0; k < n; k++) {
		const tr_cq_entity_t *npc = &cq->npcs[k];
		if (!npc->active)
			continue;
		if (rect_intersects(rx, ry, 16, 16, npc->x, npc->y, npc->width,
				    npc->height)) {
			*out = 0;
			return TR_CQ_OK;
		}
	}
	*out = 1;
	return TR_CQ_OK;
}

/* Collision.SolidTiles(startX, endX, startY, endY). Collision.cs 2472-2497. */
int tr_collision_solid_tiles(const tr_collision_query_t *cq, int32_t start_x,
			     int32_t end_x, int32_t start_y, int32_t end_y,
			     int *out)
{
	s_cq = cq;
	int32_t i;
	int32_t j;
	int32_t x_hi;
	int32_t y_hi;

	if (cq == NULL || cq->world == NULL || out == NULL)
		return TR_CQ_THREW;
	if (start_x < 0) {
		*out = 1;
		return TR_CQ_OK;
	}
	if (end_x >= cq->max_tiles_x) {
		*out = 1;
		return TR_CQ_OK;
	}
	if (start_y < 0) {
		*out = 1;
		return TR_CQ_OK;
	}
	if (end_y >= cq->max_tiles_y) {
		*out = 1;
		return TR_CQ_OK;
	}
	x_hi = cs_add(end_x, 1);
	y_hi = cs_add(end_y, 1);
	for (i = start_x; i < x_hi; i = cs_add(i, 1)) {
		for (j = start_y; j < y_hi; j = cs_add(j, 1)) {
			size_t id;
			int threw = 0;
			int blk;

			if (!tile_index(cq, i, j, &id))
				return TR_CQ_THREW;
			blk = blocks_core(cq->world, id, &threw);
			if (threw)
				return TR_CQ_THREW;
			if (blk) {
				*out = 1;
				return TR_CQ_OK;
			}
		}
	}
	*out = 0;
	return TR_CQ_OK;
}

/* Collision.DrownCollision. Collision.cs 979-1022. */
int tr_collision_drown_collision(const tr_collision_query_t *cq, float x,
				 float y, int32_t width, int32_t height,
				 float grav_dir, int include_slopes, int *out)
{
	s_cq = cq;
	int32_t num = 10;
	int32_t num2 = 12;
	float vec_x;
	float vec_y;
	int32_t value;
	int32_t value2;
	int32_t value3;
	int32_t value4;
	int32_t num3;
	int32_t max_x_m1;
	int32_t max_y_m1;
	int32_t num4;
	int32_t i;
	int32_t j;

	if (cq == NULL || cq->world == NULL || out == NULL)
		return TR_CQ_THREW;
	vec_x = x + (float)(width / 2);
	vec_y = y + (float)(height / 2);
	if (num > width)
		num = width;
	if (num2 > height)
		num2 = height;
	vec_x = vec_x - (float)(num / 2);
	vec_y = y + -2.0f;
	if (grav_dir == -1.0f)
		vec_y += (float)cs_sub(height / 2, 6);
	value = cs_sub(tr_f32_to_i32(x / 16.0f), 1);
	value2 = cs_add(tr_f32_to_i32((x + (float)width) / 16.0f), 2);
	value3 = cs_sub(tr_f32_to_i32(y / 16.0f), 1);
	value4 = cs_add(tr_f32_to_i32((y + (float)height) / 16.0f), 2);
	max_x_m1 = cs_sub(cq->max_tiles_x, 1);
	max_y_m1 = cs_sub(cq->max_tiles_y, 1);
	num3 = cs_clamp_i32(value, 0, max_x_m1);
	value2 = cs_clamp_i32(value2, 0, max_x_m1);
	value3 = cs_clamp_i32(value3, 0, max_y_m1);
	value4 = cs_clamp_i32(value4, 0, max_y_m1);
	num4 = (grav_dir == 1.0f) ? value3 : cs_sub(value4, 1);
	for (i = num3; i < value2; i = cs_add(i, 1)) {
		for (j = value3; j < value4; j = cs_add(j, 1)) {
			size_t id;
			uint8_t amount;
			uint8_t ltype;
			int threw = 0;
			int32_t type;
			int solid;
			int solid_top;
			int allow;
			float vector2_x;
			float vector2_y;
			int32_t num5;
			float num6;

			if (!tile_index(cq, i, j, &id))
				return TR_CQ_THREW;
			amount = cq->world->liquid[id].amount;
			if (amount == 0)
				continue;
			ltype = (uint8_t)(cq->world->liquid[id].flags
					  & TR_LIQUID_TYPE_MASK);
			if (ltype == (uint8_t)TR_CQ_LIQUID_LAVA)
				continue;
			if (ltype == (uint8_t)TR_CQ_LIQUID_SHIMMER)
				continue;
			allow = 1;
			if (j == num4) {
				int active = (cq->world->state[id].bits
					      & TR_STATE_ACTIVE) != 0;
				type = (int32_t)cq->world->tile_type[id];
				solid = tbl_solid(type, &threw);
				if (threw)
					return TR_CQ_THREW;
				solid_top = tbl_solid_top(type, &threw);
				if (threw)
					return TR_CQ_THREW;
				if (active && solid && !solid_top
				    && !(include_slopes
					 && tile_block_type(cq->world, id) != 0))
					allow = 0;
			}
			if (!allow)
				continue;
			vector2_x = (float)cs_mul(i, 16);
			vector2_y = (float)cs_mul(j, 16);
			num5 = 16;
			num6 = (float)(256 - (int)amount);
			num6 /= 32.0f;
			vector2_y += num6 * 2.0f;
			num5 = cs_sub(num5, tr_f32_to_i32(num6 * 2.0f));
			if (vec_x + (float)num > vector2_x
			    && vec_x < vector2_x + 16.0f
			    && vec_y + (float)num2 > vector2_y
			    && vec_y < vector2_y + (float)num5) {
				*out = 1;
				return TR_CQ_OK;
			}
		}
	}
	*out = 0;
	return TR_CQ_OK;
}

/* Collision.TileCollision. Collision.cs 1593-1706. */
int tr_cq_tile_collision(tr_collision_query_t *cq, float pos_x,
				float pos_y, float vel_x, float vel_y,
				int32_t width, int32_t height, int fall_through,
				int fall2, int32_t grav_dir, float *out_vx,
				float *out_vy)
{
	s_cq = cq;
	float result_x;
	float result_y;
	float vector_x;
	float vector_y;
	float vector2_x;
	float vector2_y;
	float vector3_x;
	float vector3_y;
	int32_t value;
	int32_t value2;
	int32_t value3;
	int32_t value4;
	int32_t num = -1;
	int32_t num2 = -1;
	int32_t num3 = -1;
	int32_t num4 = -1;
	int32_t num5;
	int32_t max_x_m1;
	int32_t max_y_m1;
	float num6;
	int32_t i;
	int32_t j;
	const tr_world_t *w;

	if (cq == NULL || cq->world == NULL)
		return TR_CQ_THREW;
	w = cq->world;
	cq->up = 0;
	cq->down = 0;
	result_x = vel_x;
	result_y = vel_y;
	vector_x = vel_x;
	vector_y = vel_y;
	vector2_x = pos_x + vel_x;
	vector2_y = pos_y + vel_y;
	vector3_x = pos_x;
	vector3_y = pos_y;
	value = cs_sub(tr_f32_to_i32(pos_x / 16.0f), 1);
	value2 = cs_add(tr_f32_to_i32((pos_x + (float)width) / 16.0f), 2);
	value3 = cs_sub(tr_f32_to_i32(pos_y / 16.0f), 1);
	value4 = cs_add(tr_f32_to_i32((pos_y + (float)height) / 16.0f), 2);
	max_x_m1 = cs_sub(cq->max_tiles_x, 1);
	max_y_m1 = cs_sub(cq->max_tiles_y, 1);
	num5 = cs_clamp_i32(value, 0, max_x_m1);
	value2 = cs_clamp_i32(value2, 0, max_x_m1);
	value3 = cs_clamp_i32(value3, 0, max_y_m1);
	value4 = cs_clamp_i32(value4, 0, max_y_m1);
	num6 = (float)cs_mul(cs_add(value4, 3), 16);
	for (i = num5; i < value2; i = cs_add(i, 1)) {
		for (j = value3; j < value4; j = cs_add(j, 1)) {
			size_t id;
			uint32_t bits;
			int32_t type;
			int threw = 0;
			int solid;
			int solid_top;
			float vector4_x;
			float vector4_y;
			int32_t num7;
			int flag;
			int flag2;
			int32_t slope;

			if (!tile_index(cq, i, j, &id))
				return TR_CQ_THREW;
			bits = w->state[id].bits;
			if ((bits & TR_STATE_ACTIVE) == 0)
				continue;
			if ((bits & TR_STATE_ACTUATED) != 0)
				continue;
			type = (int32_t)w->tile_type[id];
			solid = tbl_solid(type, &threw);
			if (threw)
				return TR_CQ_THREW;
			solid_top = tbl_solid_top(type, &threw);
			if (threw)
				return TR_CQ_THREW;
			if (!solid && (!solid_top || w->state[id].frame_y != 0))
				continue;
			vector4_x = (float)cs_mul(i, 16);
			vector4_y = (float)cs_mul(j, 16);
			num7 = 16;
			if ((bits & TR_STATE_HALF_BLOCK) != 0) {
				vector4_y += 8.0f;
				num7 -= 8;
			}
			if (!(vector2_x + (float)width > vector4_x)
			    || !(vector2_x < vector4_x + 16.0f)
			    || !(vector2_y + (float)height > vector4_y)
			    || !(vector2_y < vector4_y + (float)num7))
				continue;
			flag = 0;
			flag2 = 0;
			slope = tile_slope(w, id);
			if (slope > 2) {
				if (slope == 3
				    && vector3_y + cs_abs_f32(vel_x) >= vector4_y
				    && vector3_x >= vector4_x)
					flag2 = 1;
				if (slope == 4
				    && vector3_y + cs_abs_f32(vel_x) >= vector4_y
				    && vector3_x + (float)width
					       <= vector4_x + 16.0f)
					flag2 = 1;
			} else if (slope > 0) {
				flag = 1;
				if (slope == 1
				    && vector3_y + (float)height
					       - cs_abs_f32(vel_x)
					       <= vector4_y + (float)num7
				    && vector3_x >= vector4_x)
					flag2 = 1;
				if (slope == 2
				    && vector3_y + (float)height
					       - cs_abs_f32(vel_x)
					       <= vector4_y + (float)num7
				    && vector3_x + (float)width
					       <= vector4_x + 16.0f)
					flag2 = 1;
			}
			if (flag2)
				continue;
			if (vector3_y + (float)height <= vector4_y) {
				cq->down = 1;
				if ((!(solid_top && fall_through)
				     || !(vel_y <= 1.0f || fall2))
				    && num6 > vector4_y) {
					num3 = i;
					num4 = j;
					if (num7 < 16)
						num4 = cs_add(num4, 1);
					if (num3 != num && !flag) {
						result_y = vector4_y
							   - (vector3_y
							      + (float)height)
							   + ((grav_dir == -1)
								  ? -0.01f
								  : 0.0f);
						num6 = vector4_y;
					}
				}
			} else if (vector3_x + (float)width <= vector4_x
				   && !solid_top) {
				int left_ok = 0;

				if (i < 1) {
					left_ok = 1;
				} else {
					size_t nid;
					int32_t nslope;

					if (!tile_index(cq, cs_sub(i, 1), j,
							&nid))
						return TR_CQ_THREW;
					nslope = tile_slope(w, nid);
					if (nslope != 2 && nslope != 4)
						left_ok = 1;
				}
				if (left_ok) {
					num = i;
					num2 = j;
					if (num2 != num4)
						result_x = vector4_x
							   - (vector3_x
							      + (float)width);
					if (num3 == num)
						result_y = vector_y;
				}
			} else if (vector3_x >= vector4_x + 16.0f && !solid_top) {
				size_t nid;
				int32_t nslope;

				if (!tile_index(cq, cs_add(i, 1), j, &nid))
					return TR_CQ_THREW;
				nslope = tile_slope(w, nid);
				if (nslope != 1 && nslope != 3) {
					num = i;
					num2 = j;
					if (num2 != num4)
						result_x = vector4_x + 16.0f
							   - vector3_x;
					if (num3 == num)
						result_y = vector_y;
				}
			} else if (vector3_y >= vector4_y + (float)num7
				   && !solid_top) {
				cq->up = 1;
				num3 = i;
				num4 = j;
				result_y = vector4_y + (float)num7 - vector3_y
					   + ((grav_dir == 1) ? 0.01f : 0.0f);
				if (num4 == num2)
					result_x = vector_x;
			}
		}
	}
	if (out_vx != NULL)
		*out_vx = result_x;
	if (out_vy != NULL)
		*out_vy = result_y;
	return TR_CQ_OK;
}

/* Collision.LaserScan. Collision.cs 3102-3116. */
int tr_collision_laser_scan(const tr_collision_query_t *cq, float origin_x,
			    float origin_y, float dir_x, float dir_y,
			    float sampling_width, float max_distance,
			    float *samples, int32_t sample_count)
{
	s_cq = cq;
	int i;
	float cosv;
	float sinv;
	float rx;
	float ry;

	if (cq == NULL || cq->world == NULL || samples == NULL)
		return TR_CQ_THREW;
	cosv = (float)cos(1.5707963705062866);
	sinv = (float)sin(1.5707963705062866);
	rx = dir_x * cosv - dir_y * sinv;
	ry = dir_x * sinv + dir_y * cosv;
	for (i = 0; i < sample_count; i++) {
		float num = (float)i / (float)(sample_count - 1);
		float k1 = num - 0.5f;
		float px = rx;
		float py = ry;
		float vx;
		float vy;
		float v2x;
		float v2y;
		int32_t num2;
		int32_t num3;
		int32_t num4;
		int32_t num5;
		int32_t col_x;
		int32_t col_y;
		int hit;
		float dx;
		float dy;
		float dist;

		px *= k1;
		py *= k1;
		px *= sampling_width;
		py *= sampling_width;
		vx = origin_x + px;
		vy = origin_y + py;
		num2 = tr_f32_to_i32(vx) / 16;
		num3 = tr_f32_to_i32(vy) / 16;
		v2x = vx + dir_x * max_distance;
		v2y = vy + dir_y * max_distance;
		num4 = tr_f32_to_i32(v2x) / 16;
		num5 = tr_f32_to_i32(v2y) / 16;
		hit = tuple_hit_line(cq, num2, num3, num4, num5, 0, 0, &col_x,
				     &col_y);
		dx = (float)cs_abs_i32(cs_sub(num2, col_x));
		dy = (float)cs_abs_i32(cs_sub(num3, col_y));
		dist = vec_length(dx, dy) * 16.0f;
		if (hit && col_x == num4 && col_y == num5)
			samples[i] = max_distance;
		else
			samples[i] = dist;
	}
	return TR_CQ_OK;
}
