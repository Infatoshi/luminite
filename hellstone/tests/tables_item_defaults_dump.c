/* Prints item default rows as JSONL using public accessors. */
#include "terraria/tables/item_defaults.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void comma_key(int *first, const char *key)
{
	if (!*first)
		fputc(',', stdout);
	*first = 0;
	fputc('"', stdout);
	fputs(key, stdout);
	fputs("\":", stdout);
}

static void write_bool(FILE *out, bool v)
{
	fputs(v ? "true" : "false", out);
}

static void write_i32(FILE *out, int32_t v)
{
	fprintf(out, "%" PRId32, v);
}

static void write_u32(FILE *out, uint32_t v)
{
	fprintf(out, "%" PRIu32, v);
}

static void write_str(FILE *out, const char *s)
{
	const unsigned char *p;
	if (!s) {
		fputs("null", out);
		return;
	}
	fputc('"', out);
	for (p = (const unsigned char *)s; *p; p++) {
		unsigned char c = *p;
		switch (c) {
		case '"':
			fputs("\\\"", out);
			break;
		case '\\':
			fputs("\\\\", out);
			break;
		case '\n':
			fputs("\\n", out);
			break;
		case '\r':
			fputs("\\r", out);
			break;
		case '\t':
			fputs("\\t", out);
			break;
		default:
			if (c < 0x20u)
				fprintf(out, "\\u%04x", c);
			else
				fputc((int)c, out);
			break;
		}
	}
	fputc('"', out);
}

static void write_f32(FILE *out, uint32_t bits)
{
	float f;
	char buf[64];
	memcpy(&f, &bits, sizeof(f));
	fprintf(out, "{\"bits\":\"%08x\",\"value\":", bits);
	if (f == 0.0f) {
		fputc('0', out);
	} else {
		snprintf(buf, sizeof(buf), "%.9g", (double)f);
		fputs(buf, out);
	}
	fputc('}', out);
}

static void write_row(uint32_t id)
{
	FILE *out = stdout;
	int first = 1;
	fputc('{', out);
	comma_key(&first, "<AllowReforgeForStackableItem>k__BackingField");
	write_bool(out, tr_item_defaults_allow_reforge_for_stackable_item(id));
	comma_key(&first, "<ChangePlayerDirectionOnShoot>k__BackingField");
	write_bool(out, tr_item_defaults_change_player_direction_on_shoot(id));
	comma_key(&first, "<InterruptChannelOnHurt>k__BackingField");
	write_bool(out, tr_item_defaults_interrupt_channel_on_hurt(id));
	comma_key(&first, "<ModItem>k__BackingField");
	fputs("null", out);
	comma_key(&first, "<NetStateVersion>k__BackingField");
	write_i32(out, tr_item_defaults_net_state_version(id));
	comma_key(&first, "<StatsModifiedBy>k__BackingField");
	{
		uint32_t off_stats_modified_by = 0u;
		uint32_t cnt_stats_modified_by = 0u;
		uint32_t li_stats_modified_by;
		const int32_t *pool_stats_modified_by = tr_item_defaults_stats_modified_by_pool();
		tr_item_defaults_stats_modified_by(id, &off_stats_modified_by, &cnt_stats_modified_by);
		fputc('[', out);
		for (li_stats_modified_by = 0u; li_stats_modified_by < cnt_stats_modified_by; li_stats_modified_by++) {
			if (li_stats_modified_by)
				fputc(',', out);
			write_i32(out, pool_stats_modified_by[off_stats_modified_by + li_stats_modified_by]);
		}
		fputc(']', out);
	}
	comma_key(&first, "<StopAnimationOnHurt>k__BackingField");
	write_bool(out, tr_item_defaults_stop_animation_on_hurt(id));
	comma_key(&first, "<Variant>k__BackingField");
	fputs("null", out);
	comma_key(&first, "<attackSpeedOnlyAffectsWeaponAnimation>k__BackingField");
	write_bool(out, tr_item_defaults_attack_speed_only_affects_weapon_animation(id));
	comma_key(&first, "<consumeAmmoOnFirstShotOnly>k__BackingField");
	write_bool(out, tr_item_defaults_consume_ammo_on_first_shot_only(id));
	comma_key(&first, "<consumeAmmoOnLastShotOnly>k__BackingField");
	write_bool(out, tr_item_defaults_consume_ammo_on_last_shot_only(id));
	comma_key(&first, "<useLimitPerAnimation>k__BackingField");
	if (tr_item_defaults_use_limit_per_animation_is_null(id))
		fputs("null", out);
	else
		write_i32(out, tr_item_defaults_use_limit_per_animation(id));
	comma_key(&first, "<useTurnOnAnimationStart>k__BackingField");
	write_bool(out, tr_item_defaults_use_turn_on_animation_start(id));
	comma_key(&first, "BestiaryNotes");
	fputs("null", out);
	comma_key(&first, "DD2Summon");
	write_bool(out, tr_item_defaults_dd2_summon(id));
	comma_key(&first, "ToolTip");
	if (tr_item_defaults_tool_tip_is_null(id))
		fputs("null", out);
	else
	{
		int first_tool_tip = 1;
		fputc('{', out);
		comma_key(&first_tool_tip, "key");
		write_str(out, tr_item_defaults_tool_tip_key(id));
		comma_key(&first_tool_tip, "value");
		write_str(out, tr_item_defaults_tool_tip_value(id));
		fputc('}', out);
	}
	comma_key(&first, "UseSound");
	if (tr_item_defaults_use_sound_is_null(id))
		fputs("null", out);
	else
	{
		int first_use_sound = 1;
		fputc('{', out);
		comma_key(&first_use_sound, "identifier");
		fputs("null", out);
		comma_key(&first_use_sound, "is_looped");
		write_bool(out, tr_item_defaults_use_sound_is_looped(id));
		comma_key(&first_use_sound, "limits_are_per_variant");
		write_bool(out, tr_item_defaults_use_sound_limits_are_per_variant(id));
		comma_key(&first_use_sound, "max_instances");
		write_i32(out, tr_item_defaults_use_sound_max_instances(id));
		comma_key(&first_use_sound, "pause_behavior");
		write_i32(out, tr_item_defaults_use_sound_pause_behavior(id));
		comma_key(&first_use_sound, "pitch");
		write_f32(out, tr_item_defaults_use_sound_pitch_bits(id));
		comma_key(&first_use_sound, "pitch_variance");
		write_f32(out, tr_item_defaults_use_sound_pitch_variance_bits(id));
		comma_key(&first_use_sound, "play_only_if_focused");
		write_bool(out, tr_item_defaults_use_sound_play_only_if_focused(id));
		comma_key(&first_use_sound, "reroll_attempts");
		write_i32(out, tr_item_defaults_use_sound_reroll_attempts(id));
		comma_key(&first_use_sound, "sound_limit_behavior");
		write_i32(out, tr_item_defaults_use_sound_sound_limit_behavior(id));
		comma_key(&first_use_sound, "sound_path");
		write_str(out, tr_item_defaults_use_sound_sound_path(id));
		comma_key(&first_use_sound, "type");
		write_i32(out, tr_item_defaults_use_sound_type(id));
		comma_key(&first_use_sound, "variants");
		if (tr_item_defaults_use_sound_variants_is_null(id))
			fputs("null", out);
		else
		{
			uint32_t off_use_sound_variants = 0u;
			uint32_t cnt_use_sound_variants = 0u;
			uint32_t li_use_sound_variants;
			const int32_t *pool_use_sound_variants = tr_item_defaults_use_sound_variants_pool();
			tr_item_defaults_use_sound_variants(id, &off_use_sound_variants, &cnt_use_sound_variants);
			fputc('[', out);
			for (li_use_sound_variants = 0u; li_use_sound_variants < cnt_use_sound_variants; li_use_sound_variants++) {
				if (li_use_sound_variants)
					fputc(',', out);
				write_i32(out, pool_use_sound_variants[off_use_sound_variants + li_use_sound_variants]);
			}
			fputc(']', out);
		}
		comma_key(&first_use_sound, "variants_weights");
		fputs("null", out);
		comma_key(&first_use_sound, "volume");
		write_f32(out, tr_item_defaults_use_sound_volume_bits(id));
		fputc('}', out);
	}
	comma_key(&first, "_armorPenetration");
	write_i32(out, tr_item_defaults_armor_penetration(id));
	comma_key(&first, "_damageClass");
	{
		int first_damage_class = 1;
		fputc('{', out);
		comma_key(&first_damage_class, "clr_type");
		write_str(out, tr_item_defaults_damage_class_clr_type(id));
		comma_key(&first_damage_class, "type_id");
		write_i32(out, tr_item_defaults_damage_class_type_id(id));
		fputc('}', out);
	}
	comma_key(&first, "_globals");
	if (tr_item_defaults_globals_is_null(id))
		fputs("null", out);
	else
	{
		int first_globals = 1;
		fputc('{', out);
		comma_key(&first_globals, "clr_type");
		write_str(out, tr_item_defaults_globals_clr_type(id));
		fputc('}', out);
	}
	comma_key(&first, "_nameOverride");
	fputs("null", out);
	comma_key(&first, "accessory");
	write_bool(out, tr_item_defaults_accessory(id));
	comma_key(&first, "active");
	write_bool(out, tr_item_defaults_active(id));
	comma_key(&first, "alpha");
	write_i32(out, tr_item_defaults_alpha(id));
	comma_key(&first, "ammo");
	write_i32(out, tr_item_defaults_ammo(id));
	comma_key(&first, "autoReuse");
	write_bool(out, tr_item_defaults_auto_reuse(id));
	comma_key(&first, "axe");
	write_i32(out, tr_item_defaults_axe(id));
	comma_key(&first, "backSlot");
	write_i32(out, tr_item_defaults_back_slot(id));
	comma_key(&first, "bait");
	write_i32(out, tr_item_defaults_bait(id));
	comma_key(&first, "balloonSlot");
	write_i32(out, tr_item_defaults_balloon_slot(id));
	comma_key(&first, "beardSlot");
	write_i32(out, tr_item_defaults_beard_slot(id));
	comma_key(&first, "beingGrabbed");
	write_bool(out, tr_item_defaults_being_grabbed(id));
	comma_key(&first, "bodySlot");
	write_i32(out, tr_item_defaults_body_slot(id));
	comma_key(&first, "buffTime");
	write_u32(out, tr_item_defaults_buff_time(id));
	comma_key(&first, "buffType");
	write_i32(out, tr_item_defaults_buff_type(id));
	comma_key(&first, "buy");
	write_bool(out, tr_item_defaults_buy(id));
	comma_key(&first, "buyOnce");
	write_bool(out, tr_item_defaults_buy_once(id));
	comma_key(&first, "cartTrack");
	write_bool(out, tr_item_defaults_cart_track(id));
	comma_key(&first, "channel");
	write_bool(out, tr_item_defaults_channel(id));
	comma_key(&first, "chlorophyteExtractinatorConsumable");
	write_bool(out, tr_item_defaults_chlorophyte_extractinator_consumable(id));
	comma_key(&first, "color");
	{
		int first_color = 1;
		fputc('{', out);
		comma_key(&first_color, "a");
		write_i32(out, tr_item_defaults_color_a(id));
		comma_key(&first_color, "b");
		write_i32(out, tr_item_defaults_color_b(id));
		comma_key(&first_color, "g");
		write_i32(out, tr_item_defaults_color_g(id));
		comma_key(&first_color, "packed");
		write_u32(out, tr_item_defaults_color_packed(id));
		comma_key(&first_color, "r");
		write_i32(out, tr_item_defaults_color_r(id));
		fputc('}', out);
	}
	comma_key(&first, "consumable");
	write_bool(out, tr_item_defaults_consumable(id));
	comma_key(&first, "createTile");
	write_i32(out, tr_item_defaults_create_tile(id));
	comma_key(&first, "createWall");
	write_i32(out, tr_item_defaults_create_wall(id));
	comma_key(&first, "crit");
	write_i32(out, tr_item_defaults_crit(id));
	comma_key(&first, "currentUseAnimationCompensation");
	write_i32(out, tr_item_defaults_current_use_animation_compensation(id));
	comma_key(&first, "damage");
	write_i32(out, tr_item_defaults_damage(id));
	comma_key(&first, "defense");
	write_i32(out, tr_item_defaults_defense(id));
	comma_key(&first, "direction");
	write_i32(out, tr_item_defaults_direction(id));
	comma_key(&first, "dungeonPrice");
	write_u32(out, tr_item_defaults_dungeon_price(id));
	comma_key(&first, "dye");
	write_i32(out, tr_item_defaults_dye(id));
	comma_key(&first, "eclipseMothronPrice");
	write_u32(out, tr_item_defaults_eclipse_mothron_price(id));
	comma_key(&first, "eclipsePostPlanteraPrice");
	write_u32(out, tr_item_defaults_eclipse_post_plantera_price(id));
	comma_key(&first, "eclipsePrice");
	write_u32(out, tr_item_defaults_eclipse_price(id));
	comma_key(&first, "entityId");
	write_i32(out, tr_item_defaults_entity_id(id));
	comma_key(&first, "expert");
	write_bool(out, tr_item_defaults_expert(id));
	comma_key(&first, "expertOnly");
	write_bool(out, tr_item_defaults_expert_only(id));
	comma_key(&first, "faceSlot");
	write_i32(out, tr_item_defaults_face_slot(id));
	comma_key(&first, "favorited");
	write_bool(out, tr_item_defaults_favorited(id));
	comma_key(&first, "fishingPole");
	write_i32(out, tr_item_defaults_fishing_pole(id));
	comma_key(&first, "flame");
	write_bool(out, tr_item_defaults_flame(id));
	comma_key(&first, "frontSlot");
	write_i32(out, tr_item_defaults_front_slot(id));
	comma_key(&first, "glowMask");
	write_i32(out, tr_item_defaults_glow_mask(id));
	comma_key(&first, "hairDye");
	write_i32(out, tr_item_defaults_hair_dye(id));
	comma_key(&first, "hammer");
	write_i32(out, tr_item_defaults_hammer(id));
	comma_key(&first, "handOffSlot");
	write_i32(out, tr_item_defaults_hand_off_slot(id));
	comma_key(&first, "handOnSlot");
	write_i32(out, tr_item_defaults_hand_on_slot(id));
	comma_key(&first, "hasVanityEffects");
	write_bool(out, tr_item_defaults_has_vanity_effects(id));
	comma_key(&first, "headSlot");
	write_i32(out, tr_item_defaults_head_slot(id));
	comma_key(&first, "healLife");
	write_i32(out, tr_item_defaults_heal_life(id));
	comma_key(&first, "healMana");
	write_i32(out, tr_item_defaults_heal_mana(id));
	comma_key(&first, "height");
	write_i32(out, tr_item_defaults_height(id));
	comma_key(&first, "hellPrice");
	write_u32(out, tr_item_defaults_hell_price(id));
	comma_key(&first, "holdStyle");
	write_i32(out, tr_item_defaults_hold_style(id));
	comma_key(&first, "honeyWet");
	write_bool(out, tr_item_defaults_honey_wet(id));
	comma_key(&first, "id");
	write_i32(out, tr_item_defaults_id(id));
	comma_key(&first, "instanced");
	write_bool(out, tr_item_defaults_instanced(id));
	comma_key(&first, "isAShopItem");
	write_bool(out, tr_item_defaults_is_a_shop_item(id));
	comma_key(&first, "keepTime");
	write_i32(out, tr_item_defaults_keep_time(id));
	comma_key(&first, "knockBack");
	write_f32(out, tr_item_defaults_knock_back_bits(id));
	comma_key(&first, "lavaWet");
	write_bool(out, tr_item_defaults_lava_wet(id));
	comma_key(&first, "legSlot");
	write_i32(out, tr_item_defaults_leg_slot(id));
	comma_key(&first, "lifeRegen");
	write_i32(out, tr_item_defaults_life_regen(id));
	comma_key(&first, "makeNPC");
	write_i32(out, tr_item_defaults_make_npc(id));
	comma_key(&first, "mana");
	write_i32(out, tr_item_defaults_mana(id));
	comma_key(&first, "manaIncrease");
	write_i32(out, tr_item_defaults_mana_increase(id));
	comma_key(&first, "master");
	write_bool(out, tr_item_defaults_master(id));
	comma_key(&first, "masterOnly");
	write_bool(out, tr_item_defaults_master_only(id));
	comma_key(&first, "material");
	write_bool(out, tr_item_defaults_material(id));
	comma_key(&first, "maxStack");
	write_i32(out, tr_item_defaults_max_stack(id));
	comma_key(&first, "mech");
	write_bool(out, tr_item_defaults_mech(id));
	comma_key(&first, "mountType");
	write_i32(out, tr_item_defaults_mount_type(id));
	comma_key(&first, "neckSlot");
	write_i32(out, tr_item_defaults_neck_slot(id));
	comma_key(&first, "netID");
	write_i32(out, tr_item_defaults_net_id(id));
	comma_key(&first, "newAndShiny");
	write_bool(out, tr_item_defaults_new_and_shiny(id));
	comma_key(&first, "noGrabDelay");
	write_i32(out, tr_item_defaults_no_grab_delay(id));
	comma_key(&first, "noMelee");
	write_bool(out, tr_item_defaults_no_melee(id));
	comma_key(&first, "noUseGraphic");
	write_bool(out, tr_item_defaults_no_use_graphic(id));
	comma_key(&first, "noWet");
	write_bool(out, tr_item_defaults_no_wet(id));
	comma_key(&first, "notAmmo");
	write_bool(out, tr_item_defaults_not_ammo(id));
	comma_key(&first, "oldDirection");
	write_i32(out, tr_item_defaults_old_direction(id));
	comma_key(&first, "oldPosition");
	{
		int first_old_position = 1;
		fputc('{', out);
		comma_key(&first_old_position, "x");
		write_f32(out, tr_item_defaults_old_position_x_bits(id));
		comma_key(&first_old_position, "y");
		write_f32(out, tr_item_defaults_old_position_y_bits(id));
		fputc('}', out);
	}
	comma_key(&first, "oldVelocity");
	{
		int first_old_velocity = 1;
		fputc('{', out);
		comma_key(&first_old_velocity, "x");
		write_f32(out, tr_item_defaults_old_velocity_x_bits(id));
		comma_key(&first_old_velocity, "y");
		write_f32(out, tr_item_defaults_old_velocity_y_bits(id));
		fputc('}', out);
	}
	comma_key(&first, "ownIgnore");
	write_i32(out, tr_item_defaults_own_ignore(id));
	comma_key(&first, "ownTime");
	write_i32(out, tr_item_defaults_own_time(id));
	comma_key(&first, "paint");
	write_i32(out, tr_item_defaults_paint(id));
	comma_key(&first, "paintCoating");
	write_i32(out, tr_item_defaults_paint_coating(id));
	comma_key(&first, "pick");
	write_i32(out, tr_item_defaults_pick(id));
	comma_key(&first, "placeStyle");
	write_i32(out, tr_item_defaults_place_style(id));
	comma_key(&first, "playerIndexTheItemIsReservedFor");
	write_i32(out, tr_item_defaults_player_index_the_item_is_reserved_for(id));
	comma_key(&first, "position");
	{
		int first_position = 1;
		fputc('{', out);
		comma_key(&first_position, "x");
		write_f32(out, tr_item_defaults_position_x_bits(id));
		comma_key(&first_position, "y");
		write_f32(out, tr_item_defaults_position_y_bits(id));
		fputc('}', out);
	}
	comma_key(&first, "potion");
	write_bool(out, tr_item_defaults_potion(id));
	comma_key(&first, "prefix");
	write_i32(out, tr_item_defaults_prefix(id));
	comma_key(&first, "queenBeePrice");
	write_u32(out, tr_item_defaults_queen_bee_price(id));
	comma_key(&first, "questItem");
	write_bool(out, tr_item_defaults_quest_item(id));
	comma_key(&first, "rare");
	write_i32(out, tr_item_defaults_rare(id));
	comma_key(&first, "reuseDelay");
	write_i32(out, tr_item_defaults_reuse_delay(id));
	comma_key(&first, "scale");
	write_f32(out, tr_item_defaults_scale_bits(id));
	comma_key(&first, "sentry");
	write_bool(out, tr_item_defaults_sentry(id));
	comma_key(&first, "shadowOrbPrice");
	write_u32(out, tr_item_defaults_shadow_orb_price(id));
	comma_key(&first, "shieldSlot");
	write_i32(out, tr_item_defaults_shield_slot(id));
	comma_key(&first, "shimmerTime");
	write_f32(out, tr_item_defaults_shimmer_time_bits(id));
	comma_key(&first, "shimmerWet");
	write_bool(out, tr_item_defaults_shimmer_wet(id));
	comma_key(&first, "shimmered");
	write_bool(out, tr_item_defaults_shimmered(id));
	comma_key(&first, "shoeSlot");
	write_i32(out, tr_item_defaults_shoe_slot(id));
	comma_key(&first, "shoot");
	write_i32(out, tr_item_defaults_shoot(id));
	comma_key(&first, "shootSpeed");
	write_f32(out, tr_item_defaults_shoot_speed_bits(id));
	comma_key(&first, "shootsEveryUse");
	write_bool(out, tr_item_defaults_shoots_every_use(id));
	comma_key(&first, "shopCustomPrice");
	fputs("null", out);
	comma_key(&first, "shopSpecialCurrency");
	write_i32(out, tr_item_defaults_shop_special_currency(id));
	comma_key(&first, "social");
	write_bool(out, tr_item_defaults_social(id));
	comma_key(&first, "stack");
	write_i32(out, tr_item_defaults_stack(id));
	comma_key(&first, "stringColor");
	write_i32(out, tr_item_defaults_string_color(id));
	comma_key(&first, "tileBoost");
	write_i32(out, tr_item_defaults_tile_boost(id));
	comma_key(&first, "tileWand");
	write_i32(out, tr_item_defaults_tile_wand(id));
	comma_key(&first, "timeLeftInWhichTheItemCannotBeTakenByEnemies");
	write_i32(out, tr_item_defaults_time_left_in_which_the_item_cannot_be_taken_by_enemies(id));
	comma_key(&first, "timeSinceItemSpawned");
	write_i32(out, tr_item_defaults_time_since_item_spawned(id));
	comma_key(&first, "timeSinceTheItemHasBeenReservedForSomeone");
	write_i32(out, tr_item_defaults_time_since_the_item_has_been_reserved_for_someone(id));
	comma_key(&first, "tooltipContext");
	write_i32(out, tr_item_defaults_tooltip_context(id));
	comma_key(&first, "type");
	write_i32(out, tr_item_defaults_type(id));
	comma_key(&first, "uniqueStack");
	write_bool(out, tr_item_defaults_unique_stack(id));
	comma_key(&first, "useAmmo");
	write_i32(out, tr_item_defaults_use_ammo(id));
	comma_key(&first, "useAnimation");
	write_i32(out, tr_item_defaults_use_animation(id));
	comma_key(&first, "useStyle");
	write_i32(out, tr_item_defaults_use_style(id));
	comma_key(&first, "useTime");
	write_i32(out, tr_item_defaults_use_time(id));
	comma_key(&first, "useTurn");
	write_bool(out, tr_item_defaults_use_turn(id));
	comma_key(&first, "value");
	write_u32(out, tr_item_defaults_value(id));
	comma_key(&first, "vanity");
	write_bool(out, tr_item_defaults_vanity(id));
	comma_key(&first, "velocity");
	{
		int first_velocity = 1;
		fputc('{', out);
		comma_key(&first_velocity, "x");
		write_f32(out, tr_item_defaults_velocity_x_bits(id));
		comma_key(&first_velocity, "y");
		write_f32(out, tr_item_defaults_velocity_y_bits(id));
		fputc('}', out);
	}
	comma_key(&first, "waistSlot");
	write_i32(out, tr_item_defaults_waist_slot(id));
	comma_key(&first, "wet");
	write_bool(out, tr_item_defaults_wet(id));
	comma_key(&first, "wetCount");
	write_i32(out, tr_item_defaults_wet_count(id));
	comma_key(&first, "whoAmI");
	write_i32(out, tr_item_defaults_who_am_i(id));
	comma_key(&first, "width");
	write_i32(out, tr_item_defaults_width(id));
	comma_key(&first, "wingSlot");
	write_i32(out, tr_item_defaults_wing_slot(id));
	comma_key(&first, "wornArmor");
	write_bool(out, tr_item_defaults_worn_armor(id));
	fputc('}', out);
}

int main(void)
{
	uint32_t id;
	setvbuf(stdout, NULL, _IOFBF, 1 << 20);
	for (id = 0u; id < (uint32_t)TR_ITEM_DEFAULTS_COUNT; id++) {
		write_row(id);
		fputc('\n', stdout);
	}
	return 0;
}
