#ifndef TR_FUZZ_GROUPS_H
#define TR_FUZZ_GROUPS_H

#include "terraria/checkpoint.h"

#include <stdint.h>

/* Type D native evaluators. One group per file under src/fuzz/. A group
 * file owns its ready() and eval(). ready() returns 1 only when eval()
 * implements every output field of the group as documented in
 * verify/fuzz/FORMAT.md. eval() writes exactly one output record for one
 * input record and never allocates. ctx->ck is the loaded world checkpoint
 * for groups that need a world and NULL for numeric. */

typedef struct tr_fuzz_ctx {
	const tr_checkpoint_t *ck;
} tr_fuzz_ctx_t;

int  tr_fuzz_numeric_ready(void);
void tr_fuzz_numeric_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out);

int  tr_fuzz_collision_tile_ready(void);
void tr_fuzz_collision_tile_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out);

int  tr_fuzz_collision_query_ready(void);
void tr_fuzz_collision_query_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out);

int  tr_fuzz_tile_query_ready(void);
void tr_fuzz_tile_query_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out);

int  tr_fuzz_npc_helper_ready(void);
void tr_fuzz_npc_helper_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out);

int  tr_fuzz_player_helper_ready(void);
void tr_fuzz_player_helper_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out);

#endif
