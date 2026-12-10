/* Type D group tile_query. Output layout is in verify/fuzz/FORMAT.md. */
#include "terraria/fuzz_groups.h"
#include "terraria/tile_query.h"
#include "terraria/tile_query_fuzz.h"
#include "fuzz_format.h"

#include <string.h>

static int32_t ident_i32(const tr_ck_json_t *o, const char *key, int32_t fallback)
{
	int32_t i;

	if (o == NULL || o->kind != TR_CK_JSON_OBJECT || key == NULL)
		return fallback;
	for (i = 0; i < o->count; i++) {
		if (o->keys[i] == NULL || strcmp(o->keys[i], key) != 0)
			continue;
		if (o->items[i].kind == TR_CK_JSON_I64)
			return (int32_t)o->items[i].i64;
		return fallback;
	}
	return fallback;
}

static void bind_sim(tr_worldgen_sim_t *sim, const tr_checkpoint_t *ck)
{
	memset(sim, 0, sizeof(*sim));
	sim->world = (tr_world_t *)&ck->world;
	sim->identity.max_tiles_x = ident_i32(ck->identity.json, "max_tiles_x",
	                                      ck->world.width);
	sim->identity.max_tiles_y = ident_i32(ck->identity.json, "max_tiles_y",
	                                      ck->world.height);
}

int tr_fuzz_tile_query_ready(void)
{
	return 1;
}

void tr_fuzz_tile_query_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out)
{
	static tr_worldgen_sim_t sim;
	static const tr_checkpoint_t *bound;
	const tr_checkpoint_t *ck;
	const tr_world_t *w;
	int32_t x;
	int32_t y;
	int32_t fluff;
	int no_doors;
	int32_t max_x;
	int32_t max_y;
	int solid;
	int empty;
	uint8_t has_tile;
	uint16_t safe_type;
	uint16_t safe_wall;

	memset(out, 0, FUZZ_TQ_OUT_SIZE);
	if (ctx == NULL || ctx->ck == NULL)
		return;
	ck = ctx->ck;
	w = &ck->world;
	if (bound != ck) {
		bind_sim(&sim, ck);
		bound = ck;
	}
	x = fuzz_load_i32(in + 0);
	y = fuzz_load_i32(in + 4);
	fluff = fuzz_load_i32(in + 8);
	no_doors = in[12] != 0;
	max_x = sim.identity.max_tiles_x;
	max_y = sim.identity.max_tiles_y;

	out[2] = (uint8_t)tr_worldgen_in_world(x, y, fluff, max_x, max_y);

	solid = tr_worldgen_solid_tile(&sim, x, y, no_doors);
	out[0] = (uint8_t)(solid > 0);
	out[1] = (uint8_t)(tr_tile_query_fuzz_solid_tile2(w, x, y) != 0);

	/* TileEmpty reads Main.tile[x,y] with no catch. OOB sets threw. */
	if (x < 0 || y < 0 || x >= w->width || y >= w->height) {
		out[5] = 1;
		return;
	}

	empty = tr_worldgen_tile_empty(&sim, x, y);
	out[3] = (uint8_t)(empty != 0);
	out[4] = (uint8_t)(tr_tile_query_fuzz_player_los(x, y) != 0);

	if (tr_worldgen_in_world(x, y, 0, max_x, max_y)) {
		size_t id = tr_tile_id(w, x, y);

		fuzz_store_u16(out + 8, w->tile_type[id]);
		fuzz_store_u16(out + 10, w->wall_type[id]);
		out[12] = w->liquid[id].amount;
		out[13] = w->liquid[id].flags;
		out[14] = w->visibility[id];
		fuzz_store_i16(out + 16, w->state[id].frame_x);
		fuzz_store_i16(out + 18, w->state[id].frame_y);
		fuzz_store_i32(out + 20, (int32_t)w->state[id].bits);
	}

	tr_tile_query_fuzz_get_tile_safely(w, x, y, max_x, max_y, &has_tile,
	                                   &safe_type, &safe_wall);
	out[15] = has_tile;
	fuzz_store_u16(out + 24, safe_type);
	fuzz_store_u16(out + 26, safe_wall);
}
