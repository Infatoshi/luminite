#ifndef TERRARIA_COLLISION_QUERY_H
#define TERRARIA_COLLISION_QUERY_H

#include "terraria/world.h"

#include <stdint.h>

/*
 * Collision line and rectangle queries. Oracle: Collision.CanHit (Point
 * overload via Vector2.ToPoint), CanHitLine, EmptyTile, SolidTiles,
 * DrownCollision, TileCollision (up/down flags), LaserScan.
 *
 * Main.tileSolid / Main.tileSolidTop come from dump_world/tile_sets.jsonl
 * via src/collision/gen_tile_solid.py. Out-of-range types throw.
 * Tilemap OOB throws IndexOutOfRangeException.
 *
 * TR_CQ_OK: *out is the C# bool (0 or 1). TR_CQ_THREW: IndexOutOfRange
 * on a path the C# evaluator does not catch. CanHit and CanHitLine catch
 * internally and return 0.
 */

enum {
	TR_CQ_OK = 0,
	TR_CQ_THREW = 1,
	TR_CQ_TILE_COUNT = 693,
	TR_CQ_MAX_PLAYERS = 255,
	TR_CQ_MAX_NPCS = 200
};

typedef struct tr_cq_entity {
	int active;
	int dead;
	int ghost;
	int32_t x;
	int32_t y;
	int32_t width;
	int32_t height;
} tr_cq_entity_t;

typedef struct tr_collision_query {
	const tr_world_t *world;
	int32_t max_tiles_x;
	int32_t max_tiles_y;
	int up;
	int down;
	const tr_cq_entity_t *players;
	int32_t player_count;
	const tr_cq_entity_t *npcs;
	int32_t npc_count;
	/* Optional live Main.tileSolid / tileSolidTop. NULL uses the dump tables. */
	const uint8_t *tile_solid;
	int32_t tile_solid_len;
	const uint8_t *tile_solid_top;
	int32_t tile_solid_top_len;
} tr_collision_query_t;

void tr_collision_query_init(tr_collision_query_t *cq, const tr_world_t *world);

int tr_collision_can_hit(const tr_collision_query_t *cq,
			 float x1, float y1, int32_t w1, int32_t h1,
			 float x2, float y2, int32_t w2, int32_t h2);

int tr_collision_can_hit_line(const tr_collision_query_t *cq,
			      float x1, float y1, int32_t w1, int32_t h1,
			      float x2, float y2, int32_t w2, int32_t h2);

int tr_collision_empty_tile(const tr_collision_query_t *cq, int32_t i,
			    int32_t j, int ignore_tiles, int *out);

int tr_collision_solid_tiles(const tr_collision_query_t *cq, int32_t start_x,
			     int32_t end_x, int32_t start_y, int32_t end_y,
			     int *out);

int tr_collision_drown_collision(const tr_collision_query_t *cq, float x,
				 float y, int32_t width, int32_t height,
				 float grav_dir, int include_slopes, int *out);

int tr_cq_tile_collision(tr_collision_query_t *cq, float pos_x,
				float pos_y, float vel_x, float vel_y,
				int32_t width, int32_t height, int fall_through,
				int fall2, int32_t grav_dir, float *out_vx,
				float *out_vy);

int tr_collision_laser_scan(const tr_collision_query_t *cq, float origin_x,
			    float origin_y, float dir_x, float dir_y,
			    float sampling_width, float max_distance,
			    float *samples, int32_t sample_count);

#endif
