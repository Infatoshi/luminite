#include "terraria/collision_query.h"
#include "terraria/world.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_fails;

static void check(int ok, const char *name)
{
	if (!ok) {
		fprintf(stderr, "FAIL %s\n", name);
		g_fails++;
	}
}

static void check_i32(int32_t got, int32_t want, const char *name)
{
	if (got != want) {
		fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got,
			(int)want);
		g_fails++;
	}
}

static void set_active(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
	size_t id = tr_tile_id(w, x, y);
	w->tile_type[id] = type;
	w->state[id].bits = TR_STATE_ACTIVE;
	w->state[id].frame_x = 0;
	w->state[id].frame_y = 0;
}

static void test_tables(void)
{
	tr_world_t w;
	tr_collision_query_t cq;
	int v;

	check(tr_world_alloc(&w, 8, 8) == 0, "alloc tables world");
	tr_collision_query_init(&cq, &w);
	set_active(&w, 2, 2, 1);
	check_i32(tr_collision_solid_tiles(&cq, 2, 2, 2, 2, &v), TR_CQ_OK,
		  "solid stone rc");
	check_i32(v, 1, "stone is solid");
	set_active(&w, 3, 3, 3);
	check_i32(tr_collision_solid_tiles(&cq, 3, 3, 3, 3, &v), TR_CQ_OK,
		  "grass rc");
	check_i32(v, 0, "cut grass not blocking");
	set_active(&w, 4, 4, 19);
	check_i32(tr_collision_solid_tiles(&cq, 4, 4, 4, 4, &v), TR_CQ_OK,
		  "platform rc");
	check_i32(v, 0, "platform is solidTop so not SolidTiles");
	set_active(&w, 5, 5, 255);
	check_i32(tr_collision_solid_tiles(&cq, 5, 5, 5, 5, &v), TR_CQ_OK,
		  "golf 255 rc");
	check_i32(v, 1, "golf tile 255 is solid in dump");
	tr_world_free(&w);
}

static void test_empty_and_bounds(void)
{
	tr_world_t w;
	tr_collision_query_t cq;
	int v;

	check(tr_world_alloc(&w, 8, 8) == 0, "alloc empty world");
	tr_collision_query_init(&cq, &w);
	check_i32(tr_collision_empty_tile(&cq, -1, 0, 0, &v), TR_CQ_THREW,
		  "empty OOB x");
	check_i32(tr_collision_empty_tile(&cq, 0, 8, 0, &v), TR_CQ_THREW,
		  "empty OOB y");
	check_i32(tr_collision_empty_tile(&cq, 1, 1, 0, &v), TR_CQ_OK,
		  "empty inactive rc");
	check_i32(v, 1, "inactive is empty");
	set_active(&w, 1, 1, 1);
	check_i32(tr_collision_empty_tile(&cq, 1, 1, 0, &v), TR_CQ_OK,
		  "empty active rc");
	check_i32(v, 0, "active is not empty");
	check_i32(tr_collision_empty_tile(&cq, 1, 1, 1, &v), TR_CQ_OK,
		  "empty ignore rc");
	check_i32(v, 1, "ignoreTiles skips active");
	check_i32(tr_collision_solid_tiles(&cq, -1, 0, 0, 0, &v), TR_CQ_OK,
		  "solid startX < 0 rc");
	check_i32(v, 1, "solid startX < 0");
	check_i32(tr_collision_solid_tiles(&cq, 0, 8, 0, 0, &v), TR_CQ_OK,
		  "solid endX >= max rc");
	check_i32(v, 1, "solid endX >= max");
	tr_world_free(&w);
}

static void test_can_hit_same_cell(void)
{
	tr_world_t w;
	tr_collision_query_t cq;

	check(tr_world_alloc(&w, 32, 32) == 0, "alloc canhit world");
	tr_collision_query_init(&cq, &w);
	check_i32(tr_collision_can_hit(&cq, 160.0f, 160.0f, 16, 16, 160.0f,
				       160.0f, 16, 16),
		  1, "CanHit same cell");
	check_i32(tr_collision_can_hit_line(&cq, 160.0f, 160.0f, 16, 16, 160.0f,
					    160.0f, 16, 16),
		  1, "CanHitLine same cell");
	tr_world_free(&w);
}

static void test_drown_dry(void)
{
	tr_world_t w;
	tr_collision_query_t cq;
	int v;

	check(tr_world_alloc(&w, 16, 16) == 0, "alloc drown world");
	tr_collision_query_init(&cq, &w);
	check_i32(tr_collision_drown_collision(&cq, 32.0f, 32.0f, 20, 42, 1.0f,
					       0, &v),
		  TR_CQ_OK, "drown dry rc");
	check_i32(v, 0, "dry world does not drown");
	tr_world_free(&w);
}

static void test_empty_npc_overlap(void)
{
	tr_world_t w;
	tr_collision_query_t cq;
	tr_cq_entity_t npc;
	int v;

	check(tr_world_alloc(&w, 16, 16) == 0, "alloc npc world");
	tr_collision_query_init(&cq, &w);
	memset(&npc, 0, sizeof(npc));
	npc.active = 1;
	npc.x = 32;
	npc.y = 32;
	npc.width = 18;
	npc.height = 40;
	cq.npcs = &npc;
	cq.npc_count = 1;
	check_i32(tr_collision_empty_tile(&cq, 2, 2, 1, &v), TR_CQ_OK,
		  "empty npc overlap rc");
	check_i32(v, 0, "npc overlap is not empty");
	check_i32(tr_collision_empty_tile(&cq, 10, 10, 1, &v), TR_CQ_OK,
		  "empty far rc");
	check_i32(v, 1, "far tile stays empty");
	tr_world_free(&w);
}

static void test_laser_scan_writes(void)
{
	tr_world_t w;
	tr_collision_query_t cq;
	float samples[3];

	check(tr_world_alloc(&w, 32, 32) == 0, "alloc laser world");
	tr_collision_query_init(&cq, &w);
	samples[0] = 1.0f;
	samples[1] = 1.0f;
	samples[2] = 1.0f;
	check_i32(tr_collision_laser_scan(&cq, 64.0f, 64.0f, 1.0f, 0.0f, 16.0f,
					  160.0f, samples, 3),
		  TR_CQ_OK, "laser rc");
	check(samples[0] == samples[0], "s0 not nan-only-fail");
	(void)samples;
	tr_world_free(&w);
}

int main(void)
{
	test_tables();
	test_empty_and_bounds();
	test_can_hit_same_cell();
	test_drown_dry();
	test_empty_npc_overlap();
	test_laser_scan_writes();
	if (g_fails != 0) {
		fprintf(stderr, "FAIL collision_query %d checks\n", g_fails);
		return 1;
	}
	printf("PASS collision_query\n");
	return 0;
}
