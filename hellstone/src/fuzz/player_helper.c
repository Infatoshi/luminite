/* Type D group player_helper. Unimplemented: the F lane that owns this file
 * replaces it. See verify/fuzz/FORMAT.md for the record layout. */
#include "terraria/fuzz_groups.h"

int tr_fuzz_player_helper_ready(void)
{
	return 0;
}

void tr_fuzz_player_helper_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out)
{
	(void)ctx;
	(void)in;
	(void)out;
}
