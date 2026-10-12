/* Type D group collision_query. Output layout is in verify/fuzz/FORMAT.md. */
#include "terraria/collision_query.h"
#include "terraria/fuzz_groups.h"
#include "terraria/numeric.h"
#include "fuzz_format.h"

#include <math.h>
#include <string.h>

/* Process-wide by design: fuzz driver state (one sim per fuzz process). */
static tr_cq_entity_t g_players[TR_CQ_MAX_PLAYERS];
static tr_cq_entity_t g_npcs[TR_CQ_MAX_NPCS];
static int32_t g_player_n;
static int32_t g_npc_n;
static const tr_checkpoint_t *g_bound_ck;

static const tr_ck_field_t *ck_find(const tr_checkpoint_t *ck, const char *name)
{
	int s;
	int i;

	for (s = 0; s < TR_CK_BIN_SECTION_COUNT; s++) {
		const tr_ck_section_t *sec = &ck->bin_section[s];
		for (i = 0; i < sec->field_count; i++) {
			if (sec->fields[i].name != NULL
			    && strcmp(sec->fields[i].name, name) == 0)
				return &sec->fields[i];
		}
	}
	return NULL;
}

static const tr_ck_value_t *obj_field(const tr_ck_value_t *o, const char *name)
{
	int i;

	if (o == NULL || o->kind != TR_CK_KIND_OBJECT)
		return NULL;
	for (i = 0; i < o->n; i++) {
		if (o->u.object.names[i] != NULL
		    && strcmp(o->u.object.names[i], name) == 0)
			return &o->u.object.fields[i];
	}
	return NULL;
}

static int32_t val_i32(const tr_ck_value_t *v, int32_t dflt)
{
	if (v == NULL)
		return dflt;
	if (v->kind == TR_CK_KIND_I32)
		return v->u.i32;
	if (v->kind == TR_CK_KIND_I16)
		return v->u.i16;
	return dflt;
}

static void load_entity_array(const tr_ck_value_t *arr, tr_cq_entity_t *out,
			      int32_t cap, int32_t *n_out, int is_player)
{
	int32_t i;
	int32_t n;

	*n_out = 0;
	if (arr == NULL
	    || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST))
		return;
	n = arr->n;
	if (n > cap)
		n = cap;
	for (i = 0; i < n; i++) {
		const tr_ck_value_t *e = &arr->u.seq.items[i];
		const tr_ck_value_t *active = obj_field(e, "active");
		const tr_ck_value_t *pos = obj_field(e, "position");
		const tr_ck_value_t *w = obj_field(e, "width");
		const tr_ck_value_t *h = obj_field(e, "height");
		tr_cq_entity_t *dst = &out[i];

		memset(dst, 0, sizeof(*dst));
		dst->active = (active != NULL && active->kind == TR_CK_KIND_BOOL
			       && active->b != 0);
		if (is_player) {
			const tr_ck_value_t *dead = obj_field(e, "dead");
			const tr_ck_value_t *ghost = obj_field(e, "ghost");
			dst->dead = (dead != NULL && dead->kind == TR_CK_KIND_BOOL
				     && dead->b != 0);
			dst->ghost = (ghost != NULL && ghost->kind == TR_CK_KIND_BOOL
				      && ghost->b != 0);
		}
		if (pos != NULL && pos->kind == TR_CK_KIND_VEC2) {
			dst->x = tr_f32_to_i32(pos->u.vec2.x);
			dst->y = tr_f32_to_i32(pos->u.vec2.y);
		}
		dst->width = val_i32(w, 0);
		dst->height = val_i32(h, 0);
	}
	*n_out = n;
}

static void bind_entities(tr_collision_query_t *cq, const tr_checkpoint_t *ck)
{
	if (g_bound_ck != ck) {
		const tr_ck_field_t *npc_f;
		const tr_ck_field_t *pl_f;

		memset(g_players, 0, sizeof(g_players));
		memset(g_npcs, 0, sizeof(g_npcs));
		g_player_n = 0;
		g_npc_n = 0;
		if (ck != NULL) {
			npc_f = ck_find(ck, "Main.npc");
			pl_f = ck_find(ck, "Main.player");
			if (npc_f != NULL)
				load_entity_array(&npc_f->value, g_npcs,
						  TR_CQ_MAX_NPCS, &g_npc_n, 0);
			if (pl_f != NULL)
				load_entity_array(&pl_f->value, g_players,
						  TR_CQ_MAX_PLAYERS, &g_player_n,
						  1);
		}
		g_bound_ck = ck;
	}
	cq->players = g_players;
	cq->player_count = g_player_n;
	cq->npcs = g_npcs;
	cq->npc_count = g_npc_n;
}

int tr_fuzz_collision_query_ready(void)
{
	return 1;
}

void tr_fuzz_collision_query_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in,
				  uint8_t *out)
{
	tr_collision_query_t cq;
	float ax;
	float ay;
	float bx;
	float by;
	int32_t w1;
	int32_t h1;
	int32_t w2;
	int32_t h2;
	int32_t ti;
	int32_t tj;
	int ignore_tiles;
	int include_slopes;
	int32_t drown_w;
	int32_t drown_h;
	float drown_grav;
	float laser_width;
	float laser_max;
	float ldx;
	float ldy;
	float len;
	float samples[3];
	int v;

	memset(out, 0, FUZZ_CQ_OUT_SIZE);
	if (ctx == NULL || ctx->ck == NULL)
		return;
	tr_collision_query_init(&cq, &ctx->ck->world);
	bind_entities(&cq, ctx->ck);
	ax = fuzz_load_f32(in + 0);
	ay = fuzz_load_f32(in + 4);
	bx = fuzz_load_f32(in + 8);
	by = fuzz_load_f32(in + 12);
	w1 = (int32_t)fuzz_load_i16(in + 16);
	h1 = (int32_t)fuzz_load_i16(in + 18);
	w2 = (int32_t)fuzz_load_i16(in + 20);
	h2 = (int32_t)fuzz_load_i16(in + 22);
	ti = fuzz_load_i32(in + 24);
	tj = fuzz_load_i32(in + 28);
	ignore_tiles = in[32] != 0;
	include_slopes = in[33] != 0;
	drown_w = (int32_t)fuzz_load_i16(in + 34);
	drown_h = (int32_t)fuzz_load_i16(in + 36);
	drown_grav = fuzz_load_f32(in + 40);
	laser_width = fuzz_load_f32(in + 44);
	laser_max = fuzz_load_f32(in + 48);
	ldx = fuzz_load_f32(in + 52);
	ldy = fuzz_load_f32(in + 56);

	out[0] = (uint8_t)tr_collision_can_hit(&cq, ax, ay, w1, h1, bx, by, w2,
					       h2);
	out[1] = (uint8_t)tr_collision_can_hit_line(&cq, ax, ay, w1, h1, bx, by,
						    w2, h2);
	if (tr_collision_empty_tile(&cq, ti, tj, ignore_tiles, &v) != TR_CQ_OK) {
		out[7] = 1;
		return;
	}
	out[2] = (uint8_t)v;
	if (tr_collision_solid_tiles(&cq, ti,
				     (int32_t)((uint32_t)ti + (uint32_t)w1), tj,
				     (int32_t)((uint32_t)tj + (uint32_t)h1),
				     &v)
	    != TR_CQ_OK) {
		out[7] = 1;
		return;
	}
	out[3] = (uint8_t)v;
	if (tr_collision_drown_collision(&cq, ax, ay, drown_w, drown_h,
					 drown_grav, include_slopes, &v)
	    != TR_CQ_OK) {
		out[7] = 1;
		return;
	}
	out[4] = (uint8_t)v;
	if (tr_cq_tile_collision(&cq, ax, ay, bx, by, w1, h1, 0, 0, 1,
					NULL, NULL)
	    != TR_CQ_OK) {
		out[7] = 1;
		return;
	}
	out[5] = (uint8_t)(cq.up ? 1 : 0);
	out[6] = (uint8_t)(cq.down ? 1 : 0);
	samples[0] = 0.0f;
	samples[1] = 0.0f;
	samples[2] = 0.0f;
	len = (float)sqrt((double)((ldx * ldx) + (ldy * ldy)));
	if (len != 0.0f) {
		float factor = 1.0f / len;
		ldx *= factor;
		ldy *= factor;
	}
	if (tr_collision_laser_scan(&cq, ax, ay, ldx, ldy, laser_width,
				    laser_max, samples, 3)
	    != TR_CQ_OK) {
		out[7] = 1;
		return;
	}
	fuzz_store_f32(out + 8, samples[0]);
	fuzz_store_f32(out + 12, samples[1]);
	fuzz_store_f32(out + 16, samples[2]);
}
