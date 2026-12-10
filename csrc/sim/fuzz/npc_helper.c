/* Type D group npc_helper: Entity direction/distance, CountNPCS, AnyNPCs,
 * TargetClosest, GetTargetData. Output layout is in verify/fuzz/FORMAT.md. */
#include "terraria/fuzz_groups.h"
#include "terraria/npc_helper.h"
#include "terraria/numeric.h"
#include "fuzz_format.h"

#include <stdlib.h>
#include <string.h>

/* Process-wide by design: fuzz driver state (one sim per fuzz process). */
static tr_sim_batch_t g_batch;
static void *g_mem;
static tr_npc_helper_player_t g_players[TR_NPC_HELPER_PLAYER_SLOTS];
static int g_ready;

static void write_npc(int32_t slot, int active, int32_t type, int32_t width,
                      int32_t height, float x, float y, int32_t direction,
                      int32_t target)
{
	size_t index = tr_entity_index(&g_batch, (size_t)slot, TR_MAX_NPCS, 0);
	g_batch.npcs.flags[index] = active ? TR_NPC_ACTIVE : 0;
	g_batch.npcs.type[index] = type;
	g_batch.npcs.width[index] = width;
	g_batch.npcs.height[index] = height;
	g_batch.npcs.position_x[index] = x;
	g_batch.npcs.position_y[index] = y;
	g_batch.npcs.direction[index] = direction;
	g_batch.npcs.direction_y[index] = 0;
	g_batch.npcs.target[index] = target;
}

static void write_player(int32_t slot, int active, float x, float y)
{
	tr_npc_helper_player_t *p = &g_players[slot];
	tr_npc_helper_player_clear(p);
	p->active = active ? 1u : 0u;
	p->dead = 0;
	p->ghost = 0;
	p->width = 20;
	p->height = 42;
	p->position_x = x;
	p->position_y = y;
	p->tank_pet = -1;
}

int tr_fuzz_npc_helper_ready(void)
{
	size_t need;
	int32_t i;
	if (g_ready)
		return 1;
	if (tr_sim_batch_bytes(1, &need) != 0)
		return 0;
	g_mem = aligned_alloc((size_t)TR_SIM_ALIGNMENT, need);
	if (g_mem == NULL)
		return 0;
	if (tr_sim_batch_init(&g_batch, g_mem, need, 1) != 0)
		return 0;
	for (i = 0; i < TR_NPC_HELPER_PLAYER_SLOTS; i++)
		tr_npc_helper_player_clear(&g_players[i]);
	g_ready = 1;
	return 1;
}

void tr_fuzz_npc_helper_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out)
{
	float npc_x = fuzz_load_f32(in + 0);
	float npc_y = fuzz_load_f32(in + 4);
	int32_t npc_w = (int32_t)fuzz_load_i16(in + 8);
	int32_t npc_h = (int32_t)fuzz_load_i16(in + 10);
	int32_t npc_type = (int32_t)fuzz_load_i16(in + 12);
	int32_t count_type = (int32_t)fuzz_load_i16(in + 14);
	float dest_x = fuzz_load_f32(in + 16);
	float dest_y = fuzz_load_f32(in + 20);
	float p0x = fuzz_load_f32(in + 24);
	float p0y = fuzz_load_f32(in + 28);
	float p1x = fuzz_load_f32(in + 32);
	float p1y = fuzz_load_f32(in + 36);
	int p0_active = in[40] != 0;
	int p1_active = in[41] != 0;
	int face = in[42] != 0;
	int npc_active = in[43] != 0;
	int32_t extra_type = fuzz_load_i32(in + 44);
	float dir_x;
	float dir_y;
	size_t idx0;
	tr_npc_helper_npc_extra_t extra;
	tr_npc_aimed_target_t td;

	(void)ctx;
	memset(out, 0, FUZZ_NH_OUT_SIZE);
	memset(&extra, 0, sizeof(extra));
	write_npc(0, npc_active, npc_type, npc_w, npc_h, npc_x, npc_y, 1, 0);
	write_npc(1, 1, extra_type, 18, 40, dest_x, dest_y, 1, 0);
	write_player(0, p0_active, p0x, p0y);
	write_player(1, p1_active, p1x, p1y);

	tr_entity_direction_to(npc_x, npc_y, npc_w, npc_h, dest_x, dest_y, &dir_x, &dir_y);
	fuzz_store_f32(out + 0, dir_x);
	fuzz_store_f32(out + 4, dir_y);
	fuzz_store_f32(out + 8, tr_entity_distance(npc_x, npc_y, npc_w, npc_h, dest_x, dest_y));
	fuzz_store_i32(out + 12, tr_npc_count_npcs(&g_batch, 0, count_type));
	out[16] = (uint8_t)(tr_npc_any_npcs(&g_batch, 0, count_type) ? 1 : 0);

	tr_npc_target_closest(&g_batch, 0, 0, g_players, TR_NPC_HELPER_PLAYER_SLOTS,
	                      &extra, face);
	idx0 = tr_entity_index(&g_batch, 0, TR_MAX_NPCS, 0);
	fuzz_store_i16(out + 18, tr_i32_to_i16(g_batch.npcs.target[idx0]));
	tr_npc_get_target_data(&g_batch, 0, 0, g_players, TR_NPC_HELPER_PLAYER_SLOTS,
	                       1, &td);
	fuzz_store_i32(out + 20, td.type);
	fuzz_store_f32(out + 24, td.position_x);
	fuzz_store_f32(out + 28, td.position_y);
	fuzz_store_i32(out + 32, td.width);
	fuzz_store_i32(out + 36, td.height);
	fuzz_store_i32(out + 40, g_batch.npcs.direction[idx0]);
}
