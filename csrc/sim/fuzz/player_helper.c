/* Type D group player_helper. Output layout is in verify/fuzz/FORMAT.md. */
#include "terraria/fuzz_groups.h"
#include "terraria/player_helper.h"
#include "fuzz_format.h"

#include <string.h>

int tr_fuzz_player_helper_ready(void)
{
	return 1;
}

void tr_fuzz_player_helper_eval(const tr_fuzz_ctx_t *ctx, const uint8_t *in, uint8_t *out)
{
	tr_player_grab_state_t grab;
	int32_t item_type;
	int32_t mana_amount;
	int32_t stat_mana;
	int32_t weapon_type;
	int32_t cost;
	int32_t mana_after;
	int ok;
	int pay;
	float mana_cost;
	float vel_y;
	float gravity;
	float max_fall;
	float grav_dir;

	(void)ctx;
	memset(out, 0, FUZZ_PH_OUT_SIZE);

	item_type = fuzz_load_i32(in + 0);
	grab.gold_ring = in[4] != 0;
	grab.mana_magnet = in[5] != 0;
	grab.life_magnet = in[6] != 0;
	grab.treasure_magnet = in[7] != 0;
	grab.difficulty = in[8];
	mana_amount = fuzz_load_i32(in + 12);
	pay = in[16] != 0;
	mana_cost = fuzz_load_f32(in + 20);
	stat_mana = fuzz_load_i32(in + 24);
	vel_y = fuzz_load_f32(in + 28);
	gravity = fuzz_load_f32(in + 32);
	max_fall = fuzz_load_f32(in + 36);
	grav_dir = fuzz_load_f32(in + 40);
	weapon_type = fuzz_load_i32(in + 44);

	fuzz_store_i32(out + 0, tr_player_get_item_grab_range(&grab, item_type));
	tr_player_check_mana_arith(stat_mana, mana_cost, mana_amount, pay,
				   &cost, &ok, &mana_after);
	fuzz_store_i32(out + 4, cost);
	out[8] = (uint8_t)(ok ? 1 : 0);
	fuzz_store_i32(out + 12, mana_after);
	fuzz_store_f32(out + 16, tr_player_apply_gravity(vel_y, gravity, max_fall));
	fuzz_store_f32(out + 20, tr_player_apply_gravity_dir(vel_y, gravity, max_fall, grav_dir));
	fuzz_store_i32(out + 24, tr_player_get_weapon_damage(weapon_type));
}
