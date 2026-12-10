/* Type D group collision_tile. Output layout is in verify/fuzz/FORMAT.md. */
#include "terraria/collision_tile.h"
#include "terraria/fuzz_groups.h"
#include "terraria/numeric.h"
#include "terraria/tile_query.h"
#include "fuzz_format.h"

#include <string.h>

enum { FUZZ_CT_SNAP_MAX = 4096 };

typedef struct {
	int32_t x;
	int32_t y;
	uint8_t rec[TR_TILE_RECORD_BYTES];
} fuzz_tile_snap_t;

int tr_fuzz_collision_tile_ready(void)
{
	return 1;
}

static int32_t f32i(float x)
{
	return tr_f32_to_i32(x);
}

static uint32_t snap_tiles(tr_world_t *w, int32_t max_x, int32_t max_y,
                           tr_vec2_t pos, int32_t width, int32_t height,
                           fuzz_tile_snap_t *out, uint32_t cap)
{
	int32_t x0 = f32i(pos.x / 16.0f) - 1;
	int32_t x1 = f32i((pos.x + (float)width) / 16.0f) + 2;
	int32_t y0 = f32i(pos.y / 16.0f) - 1;
	int32_t y1 = f32i((pos.y + (float)height) / 16.0f) + 2;
	uint32_t n = 0;
	int32_t i;
	int32_t j;

	if (x0 < 0)
		x0 = 0;
	if (y0 < 0)
		y0 = 0;
	if (x1 > max_x)
		x1 = max_x;
	if (y1 > max_y)
		y1 = max_y;
	if (x1 - x0 > 64)
		x1 = x0 + 64;
	if (y1 - y0 > 64)
		y1 = y0 + 64;
	for (i = x0; i < x1; i++) {
		for (j = y0; j < y1; j++) {
			if (!tr_worldgen_in_world(i, j, 0, max_x, max_y))
				continue;
			if (!tr_worldgen_tile_in_array(w, i, j))
				continue;
			if (n >= cap)
				return n;
			out[n].x = i;
			out[n].y = j;
			tr_tile_encode(w, tr_tile_id(w, i, j), out[n].rec);
			n++;
		}
	}
	return n;
}

static int tiles_changed(const tr_world_t *w, const fuzz_tile_snap_t *snap, uint32_t n)
{
	uint32_t i;
	uint8_t rec[TR_TILE_RECORD_BYTES];

	for (i = 0; i < n; i++) {
		tr_tile_encode(w, tr_tile_id(w, snap[i].x, snap[i].y), rec);
		/* Oracle TilesChanged: type, wall, liquid amount, vis, state bits,
		 * frames. Liquid flags are not compared. */
		if (memcmp(rec, snap[i].rec, 5) != 0)
			return 1;
		if (rec[6] != snap[i].rec[6])
			return 1;
		if (memcmp(rec + 7, snap[i].rec + 7, 8) != 0)
			return 1;
	}
	return 0;
}

static void restore_tiles(tr_world_t *w, const fuzz_tile_snap_t *snap, uint32_t n)
{
	uint32_t i;

	for (i = 0; i < n; i++)
		tr_tile_decode(w, tr_tile_id(w, snap[i].x, snap[i].y), snap[i].rec);
}

void tr_fuzz_collision_tile_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out)
{
	tr_collision_ctx_t cc;
	tr_vec2_t pos;
	tr_vec2_t vel;
	tr_vec2_t old_pos;
	tr_vec2_t tc;
	tr_vec2_t any;
	tr_vec4_t slope;
	int32_t width;
	int32_t height;
	int32_t grav_dir;
	int32_t obj_type;
	float gravity;
	float test_mag;
	int fall_through;
	int fall2;
	int slope_fall;
	int even_actuated;
	int check_cardinals;
	int check_slopes;
	int wet;
	int sw;
	int side;
	fuzz_tile_snap_t snaps[FUZZ_CT_SNAP_MAX];
	uint32_t nsnap;
	tr_world_t *world;

	memset(out, 0, FUZZ_CT_OUT_SIZE);
	if (ctx == NULL || ctx->ck == NULL)
		return;
	world = (tr_world_t *)&ctx->ck->world;
	memset(&cc, 0, sizeof(cc));
	cc.world = world;
	cc.max_tiles_x = world->width;
	cc.max_tiles_y = world->height;
	pos.x = fuzz_load_f32(in + 0);
	pos.y = fuzz_load_f32(in + 4);
	vel.x = fuzz_load_f32(in + 8);
	vel.y = fuzz_load_f32(in + 12);
	width = (int32_t)fuzz_load_i16(in + 16);
	height = (int32_t)fuzz_load_i16(in + 18);
	grav_dir = (int32_t)fuzz_load_i16(in + 20);
	gravity = fuzz_load_f32(in + 24);
	fall_through = in[28] != 0;
	fall2 = in[29] != 0;
	slope_fall = in[30] != 0;
	even_actuated = in[31] != 0;
	check_cardinals = in[32] != 0;
	check_slopes = in[33] != 0;
	old_pos.x = fuzz_load_f32(in + 36);
	old_pos.y = fuzz_load_f32(in + 40);
	obj_type = fuzz_load_i32(in + 44);
	test_mag = fuzz_load_f32(in + 48);

	tc = tr_collision_tile_collision(&cc, pos, vel, width, height, fall_through, fall2,
	                                 grav_dir);
	fuzz_store_f32(out + 0, tc.x);
	fuzz_store_f32(out + 4, tc.y);
	out[8] = (uint8_t)(cc.up ? 1 : 0);
	out[9] = (uint8_t)(cc.down ? 1 : 0);
	out[10] = (uint8_t)(tr_collision_solid_collision(&cc, pos, width, height) ? 1 : 0);
	wet = tr_collision_wet_collision(&cc, pos, width, height);
	out[11] = (uint8_t)(wet ? 1 : 0);
	slope = tr_collision_slope_collision(&cc, pos, vel, width, height, gravity, slope_fall);
	fuzz_store_f32(out + 12, slope.x);
	fuzz_store_f32(out + 16, slope.y);
	fuzz_store_f32(out + 20, slope.z);
	fuzz_store_f32(out + 24, slope.w);
	out[28] = (uint8_t)(cc.stair ? 1 : 0);
	out[29] = (uint8_t)(cc.stair_fall ? 1 : 0);
	out[30] = (uint8_t)(cc.sloping ? 1 : 0);
	out[31] = (uint8_t)(tr_collision_lava_collision(&cc, pos, width, height) ? 1 : 0);
	out[32] = (uint8_t)(cc.honey ? 1 : 0);
	out[33] = (uint8_t)(cc.shimmer ? 1 : 0);

	nsnap = snap_tiles(world, cc.max_tiles_x, cc.max_tiles_y, pos, width, height, snaps,
	                   FUZZ_CT_SNAP_MAX);
	sw = tr_collision_switch_tiles(&cc, pos, width, height, old_pos, obj_type);
	side = tiles_changed(world, snaps, nsnap);
	out[34] = (uint8_t)(sw ? 1 : 0);
	out[35] = (uint8_t)(side ? 1 : 0);
	restore_tiles(world, snaps, nsnap);

	any = tr_collision_any_collision(&cc, pos, vel, width, height, even_actuated);
	fuzz_store_f32(out + 36, any.x);
	fuzz_store_f32(out + 40, any.y);
	out[44] = (uint8_t)(tr_collision_is_clear_spot_test(&cc, pos, test_mag, width, height,
	                                                     fall_through, fall2, grav_dir,
	                                                     check_cardinals, check_slopes)
	                    ? 1
	                    : 0);
}
