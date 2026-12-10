/* Player tick phase shell. Names match LuminiteTickPhases.cs player.* keys.
 * Phase "player" runs Player.Update. Movement sub-phases live in movement.c.
 * Update_NPCCollision / Hurt live in hurt.c.
 * Water / breath live in water.c (CheckDrowning, Water, WaterCollision).
 * Rope / pulley (Player.cs:21784-22088) lives in rope.c as player.Rope.
 * Every other player.* name reports TR_TICK_ERR_UNIMPLEMENTED.
 */

#ifndef TERRARIA_PLAYER_PLAYER_H
#define TERRARIA_PLAYER_PLAYER_H

#include "terraria/tick_sim.h"
#include "terraria/player/defense.h"

int tr_player_phase(tr_tick_sim_t *sim, const char *name, int32_t slot);

int tr_tick_phase_player(tr_tick_sim_t *sim, int32_t slot);

int tr_tick_player_update_state(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_horizontal_speeds(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_player_position(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_sitting(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_switch_tiles(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_buffs(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_life_regen(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_mana_regen(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_immunity(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_reset_effects(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_jump_height(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_jump_movement(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_dead(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_kill_me(tr_tick_sim_t *sim, int32_t slot);
int tr_player_kill_me(tr_tick_sim_t *sim, int32_t slot, int hit_direction);
int tr_player_ghost(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_tick_player_update_npc_collision(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_grapple_movement(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_grab_items(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_item_check(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_item_check_use_mining_tools(tr_tick_sim_t *sim,
                                               tr_tick_player_t *p,
                                               tr_tick_item_t *sitem);
int tr_player_item_check_use_boss_spawners(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                           tr_tick_item_t *sitem);
int tr_player_do_coins(tr_tick_sim_t *sim, tr_tick_player_t *p, int i);
int tr_player_item_check_can_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 const tr_tick_item_t *it, int *out);
int32_t tr_player_item_get_mana_cost(const tr_tick_player_t *p,
                                     const tr_tick_item_t *it);
int tr_player_item_has_ammo(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            const tr_tick_item_t *sitem, int can_use, int *out);
int tr_player_item_pay_mana(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            const tr_tick_item_t *sitem, int can_use, int *out);
int tr_player_item_apply_mana_regen_delay(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                          const tr_tick_item_t *sitem);
int tr_player_item_check_shoot(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               tr_tick_item_t *sitem, int32_t weapon_damage);
int tr_player_item_apply_potion_delay(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                      const tr_tick_item_t *it);
int tr_player_item_apply_pet_buffs(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                   const tr_tick_item_t *it);
int tr_player_item_emit_drink_particles(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                        const tr_tick_item_t *it);
int tr_player_item_emit_food_particles(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_item_t *it);
int tr_player_item_apply_life_and_or_mana(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                          const tr_tick_item_t *it);
int tr_player_item_add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            int32_t type, int32_t time_to_add);
int tr_player_item_apply_item_time(tr_tick_item_t *it, tr_tick_player_t *p);
int tr_player_item_consume_stack(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 tr_tick_item_t *it);
int tr_tick_player_update_touching_tiles(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_apply_touch_damage(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_sticky_movement(tr_tick_sim_t *sim, int32_t slot);
/* Player.armor[k] as a full Item (equips.c). */
int tr_player_armor_load(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t k,
                         tr_tick_item_t *out);
int tr_player_armor_store(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t k,
                          const tr_tick_item_t *it);
int tr_player_hurt(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t damage,
                   int32_t hit_direction, int32_t cooldown_counter, int dodgeable,
                   double *damage_out);
int tr_player_hurt_from_npc(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_tick_npc_t *n,
                            int32_t damage, int32_t hit_direction, int32_t cooldown_counter,
                            int dodgeable, double *damage_out);
/* Next Player.Hurt call is pvp (Projectile.BombsHurtPlayers). */
void tr_player_hurt_set_pvp(int pvp);
/* playerIndex of the next PlayerDeathReason.ByProjectile (-1 default). */
void tr_player_hurt_set_death_player(int32_t player_index);
int tr_player_chest_xy(tr_tick_sim_t *sim, int32_t index, int32_t *x, int32_t *y);
int tr_player_gas_trap_check(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_player_chest_set_item(tr_tick_sim_t *sim, int32_t chest, int32_t slot, int32_t type,
                             int32_t stack);
int tr_world_update_chest_frames(tr_tick_sim_t *sim);
int tr_player_big_mimic_check(tr_tick_sim_t *sim, int32_t x, int32_t y, int *summon);
int tr_player_hurt_from_projectile(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   const tr_tick_projectile_t *proj, int32_t damage,
                                   int32_t hit_direction, int32_t cooldown_counter,
                                   int dodgeable, double *damage_out);
/* WorldGen.oceanDepths WorldGen.cs:6132 on the tick world. */
int tr_tick_ocean_depths(const tr_tick_sim_t *sim, int32_t x, int32_t y);
int32_t tr_main_damage_var(tr_tick_sim_t *sim, float dmg, float luck, uint32_t site);
/* Player.ApplyDamageToNPC (with crit). hurt.c. */
int tr_player_apply_damage_to_npc(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t npc_slot,
                                  int32_t damage, float knockback, int32_t direction, int crit);
int tr_player_apply_damage_to_npc_dc(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t npc_slot,
                                     int32_t damage, float knockback, int32_t direction, int crit,
                                     int32_t damage_class);
int tr_tick_player_update_biomes(tr_tick_sim_t *sim, int32_t slot);
int tr_player_update_biomes(tr_tick_sim_t *sim, tr_tick_player_t *p);
/* Skipped SceneMetrics environment properties (SceneMetrics.cs:60-70). */
typedef struct {
    /* SceneMetrics.EvilTileCount, BloodTileCount, JungleTileCount,
     * MushroomTileCount after the last export (SetBackColor, strip 0088). */
    int32_t evil_tiles, blood_tiles, jungle_tiles, mushroom_tiles, holy_tiles;
    int32_t water_candle;
    int32_t peace_candle;
    int32_t shadow_candle;
    int has_campfire;
    int has_cat_bast;
    int has_heart_lantern;
    int has_star_in_bottle;
    int has_clock;
    /* VisualScanArea auto-properties (SceneMetrics.cs 222-262). */
    int32_t active_fountain_color; /* -1 none */
    int32_t active_monolith_type;  /* -1 none */
    int blood_moon_monolith;
    int echo_monolith;
    int32_t shimmer_monolith_state;
} tr_scene_env_t;
int tr_scene_env_get(const tr_tick_sim_t *sim, tr_scene_env_t *out);
/* Player.UpdateGraveyard(now: true), Player.cs 13917-13926. */
void tr_player_update_graveyard_now(tr_tick_sim_t *sim, tr_tick_player_t *p);
/* LightingEngine ExportMetrics scan (0083 client mode). src/player/biomes.c. */
int tr_scene_metrics_lighting_step(tr_tick_sim_t *sim);
int tr_player_update_biomes_ex(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int persist_scene);
int tr_tick_player_update_equips(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_armor_sets(tr_tick_sim_t *sim, int32_t slot);
int tr_player_wing_movement(tr_tick_sim_t *sim, int32_t slot);
int tr_player_wings(tr_tick_sim_t *sim, int32_t slot);
int tr_mount_set(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type, int face_left);
int tr_mount_dismount(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_mount_check_buff(tr_tick_sim_t *sim, int32_t slot);
int tr_mount_update_effects(tr_tick_sim_t *sim, int32_t slot);
int tr_mount_update_frame(tr_tick_sim_t *sim, int32_t slot);
int tr_mount_run_speeds(tr_tick_sim_t *sim, int32_t slot);
int tr_mount_is_cart(int32_t type);
int32_t tr_mount_height_boost(const tr_tick_player_t *p);
int32_t tr_mount_x_offset(int32_t type);
float tr_mount_ability_charge(const tr_tick_player_t *p);
int32_t tr_mount_type_height_boost(int32_t type);
int32_t tr_mount_player_offset(const tr_tick_player_t *p);
int32_t tr_mount_player_offset_hitbox(const tr_tick_player_t *p);
int tr_mount_supported(int32_t type);
int tr_mount_can_fly(const tr_tick_player_t *p);
int tr_mount_can_hover(const tr_tick_player_t *p);
int tr_mount_hover(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_mount_allow_direction_change(const tr_tick_player_t *p);
/* Player.FloorVisuals Player.cs:19792. */
int tr_player_floor_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p, int falling);
float tr_mount_fall_damage(const tr_tick_player_t *p);
int tr_mount_block_extra_jumps(const tr_tick_player_t *p);
int32_t tr_mount_body_frame(const tr_tick_player_t *p);
float tr_mount_run_speed(const tr_tick_player_t *p, int *ok);
float tr_mount_dash_speed(const tr_tick_player_t *p);
float tr_mount_acceleration(const tr_tick_player_t *p);
int32_t tr_mount_flight_time_max(const tr_tick_player_t *p);
/* Multi-tile object placement (TileObject). src/player/tile_object.c. */
/* TileObjectData registers this tile type (TileObjectData.cs addTile). */
int tr_tile_object_has_data(int32_t type);
/* TileObjectData.CustomPlace(type, style) TileObjectData.cs 4900. */
int tr_tile_object_custom_place(int32_t type, int32_t style);
/* TEItemFrame / TEWeaponsRack held items: KillTile's drop branch and the
 * right-click interaction. tile_object.c. */
int tr_player_te_kill_tile_drop(tr_tick_sim_t *sim, int32_t i, int32_t j, int *handled);
/* TEFoodPlatter.OnPlayerInteraction (tile 520). */
int tr_player_te_food_platter_interaction(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                          int32_t x, int32_t y);
/* Player.TileInteractionsUse tile 334, ItemFitsWeaponRack, PlaceWeapon
 * (Player.cs 26232-26275, 44462-44553). */
int tr_player_weapon_rack_use(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t my_x,
                              int32_t my_y);
int tr_player_te_holder_interaction(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                                    int32_t click_x, int32_t click_y);
/* DropSelectedItem_InterruptActionsThatUseAnimations. item_drop.c. */
int tr_player_drop_interrupt_animations(tr_tick_sim_t *sim, const tr_tick_player_t *p);
/* Player.ModifyFlexibleWandPlacementInfo (rubble wands). item_place.c. */
int tr_player_flexible_wand_place_info(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_item_t *held, int32_t *tile,
                                       int32_t *style, int *block);
/* ExtraJumpLoader.JumpVisuals. extra_jumps.c. */
void tr_player_defense_reset(tr_tick_sim_t *sim, const tr_tick_player_t *p);
void tr_player_defense_add(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t add);
void tr_player_defense_div(tr_tick_sim_t *sim, const tr_tick_player_t *p, float div);
void tr_player_crit_add(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc, float add);
/* GetDamage(class) += add / *= mul (meleeDamage, allDamage, ...). */
void tr_player_damage_add(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc, float add);
void tr_player_damage_mul(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc, float mul);
/* 0 arrow, 1 bullet, 2 specialist, -1 none (AmmoID.Sets). */
int32_t tr_player_ammo_kind(int32_t ammo);
/* arrowDamage (0) / bulletDamage (1) / specialistDamage (2) += add, *= mul. */
void tr_player_ammo_damage_add(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t kind,
                               float add);
void tr_player_ammo_damage_mul(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t kind,
                               float mul);
/* GetTotalDamage(class) CombineWith the ammo-kind modifier (kind -1: none),
 * Base and Flat optionally overridden, then ApplyTo (Player.cs 43741-43761,
 * 43927-44037). override_flat < 0 keeps the modifier's own Base / Flat. */
float tr_player_total_damage_apply_ammo(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                        int32_t dc, int32_t kind, float value, int override_flat,
                                        float flat);
/* GetKnockback(class) *= mul / .Base += add, and
 * GetTotalKnockback(class).ApplyTo(value) (src/player/attack_speed.c). */
void tr_player_knockback_mul(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc, float mul);
void tr_player_knockback_base_add(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc,
                                  float add);
float tr_player_total_knockback_apply(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                      int32_t dc, float value);
/* GetTotalDamage(class).ApplyTo(value) Player.TML.cs:302, StatModifier.cs:121. */
float tr_player_total_damage_apply(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                   int32_t dc, float value);
float tr_player_total_crit_chance(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                  int32_t dc);
/* Armor penetration per DamageClass (attack_speed.c): GetArmorPenetration
 * writes, GetTotalArmorPenetration Player.TML.cs 350, GetWeaponArmorPenetration 380. */
void tr_player_armor_pen_add(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc,
                             float add);
float tr_player_total_armor_pen(const tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc);
int32_t tr_player_weapon_armor_pen(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                   const tr_tick_item_t *it);
/* Player.BiomeCampfirePlaceStyle Player.cs 33282. */
int tr_player_biome_campfire_place_style(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                         int32_t *type, int32_t *style);
/* WorldGen.SolidTile2 WorldGen.cs 52131 (OOB is false). */
int tr_player_solid_tile2(const tr_tick_sim_t *sim, int32_t x, int32_t y);
/* Player.UpdateMaxTurrets Player.cs 43430-43451. */
int tr_player_update_max_turrets(tr_tick_sim_t *sim, tr_tick_player_t *p);
/* GetCritChance(class), no inheritance (meleeCrit is class 2). */
float tr_player_class_crit(const tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc);
/* Player.PickAmmo (dontConsume false). Player.cs 43905. */
int tr_player_pick_ammo(tr_tick_sim_t *sim, tr_tick_player_t *p, const tr_tick_item_t *sitem,
                        int32_t *proj_to_shoot, float *speed, int *can_shoot,
                        int32_t *total_damage, float *knock_back, int32_t *used_ammo_item_id);
/* Projectile.ApplyStatsFromSource for an item use source. Projectile.TML.cs 119. */
int tr_player_apply_item_stats(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                               tr_tick_projectile_t *proj, const tr_tick_item_t *sitem);
/* Player.GetWeaponDamage. Player.cs 43708. */
int32_t tr_player_weapon_damage_of(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                    const tr_tick_item_t *it);
int32_t tr_player_weapon_crit(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                              const tr_tick_item_t *it);
void tr_player_attack_speed_reset(tr_tick_sim_t *sim, const tr_tick_player_t *p);
void tr_player_attack_speed_add(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                int32_t dc, float delta);
float tr_player_total_attack_speed(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                   int32_t dc);
float tr_player_inverse_melee_speed(tr_tick_sim_t *sim, const tr_tick_player_t *p);
float tr_player_total_use_speed_multiplier(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                           const tr_tick_item_t *it);
int32_t tr_player_total_use_time(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                 float use_time, const tr_tick_item_t *it);
int32_t tr_player_total_animation_time(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                       float use_animation, const tr_tick_item_t *it);
int tr_player_worldgen_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_player_hurt_on_hurt_accessories(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       int32_t cooldown_counter);
void tr_player_set_item_ref(tr_tick_sim_t *sim, const tr_tick_player_t *p, const char *name,
                            const tr_ck_value_t *item);
int tr_player_launch_minecart_hook(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x,
                                   int32_t y);
int tr_player_in_tile_interaction_range(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                        int32_t target_x, int32_t target_y);
int tr_player_change_dir(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t dir);
int tr_player_extra_jump_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p);
/* Player.IsBlacklistedForGrappling. player_update_full.c. */
void tr_player_grapple_blacklist_clear(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_player_remove_all_grappling_hooks(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_player_grapple_blacklisted(tr_tick_sim_t *sim, int32_t who, int32_t x, int32_t y);
int tr_player_object_preview_reset(tr_tick_sim_t *sim);
/* Oracle 0134 aux "objectPreview" text (tick_tape AUX_X_PREVIEW). */
size_t tr_player_object_preview_aux_text(tr_tick_sim_t *sim, char *out, size_t cap);
int tr_player_update_placement_preview(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_item_t *it);
int tr_player_place_tile_object(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *it, int32_t tile_to_create,
                                int32_t style, int *flag_out);
/* Client use style (oracle strip 0083). src/player/use_style.c. */
int tr_item_get_draw_hitbox(tr_tick_sim_t *sim, int32_t type, int32_t *w, int32_t *h);
int tr_player_apply_use_style(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              const tr_tick_item_t *it, int32_t fw, int32_t fh,
                              float mount_offset);
int tr_player_apply_hold_style(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               const tr_tick_item_t *it, int32_t fw, int32_t fh,
                               float mount_offset);
/* Banner TargetDamageMultiplier (Player.cs:17248). hurt.c. */
float tr_player_banner_offense_mul(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc);
float tr_player_adjusted_item_scale(const tr_tick_player_t *p, const tr_tick_item_t *it);
int tr_mount_can_mount(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                       int32_t type, int *out);
int tr_mount_try_apply_jump_height(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   int *applied);
int tr_tick_player_update_minion_target(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_projectile_caches(tr_tick_sim_t *sim, int32_t slot);
/* Propagate a TR_TICK_* failure from a helper (functions returning int). */
#define TR_TRY(expr) \
    do { \
        int tr_try_rc_ = (expr); \
        if (tr_try_rc_ != TR_TICK_OK) \
            return tr_try_rc_; \
    } while (0)

/* Returns TR_PLAYER_BUFF_HANDLED (-1) when the buff arm ran, TR_TICK_OK when
 * the buff is not a minion/pet buff, else a TR_TICK_ERR_* code. */
#define TR_PLAYER_BUFF_HANDLED (-1)
int tr_player_apply_minion_pet_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t *j);
void tr_player_del_buff(tr_tick_player_t *p, int32_t b);
/* Player.PlaceThing. Player.cs 32716. Owned by item_place.c. */
int tr_player_place_thing(tr_tick_sim_t *sim, tr_tick_player_t *p);
/* Player.TryPainting Player.cs:34546. */
int tr_player_try_painting(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x,
                           int32_t y, int painting_a_wall, int apply_anim);
/* PlaceThing_Tiles_PlaceIt_AutoPaintAndActuate actuator cell Player.cs:33502. */
int tr_player_place_actuator(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t tx, int32_t ty);
int tr_tick_player_update_dyes(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_visible_accessories(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_reset_visible_accessories(tr_tick_sim_t *sim, int32_t slot);
/* NPC.ReleaseNPC; *out_slot gets the NPC slot or -1 (critters lane). */
int tr_player_release_npc(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x, int32_t y,
                          int32_t type, int32_t style, int32_t *out_slot);
int tr_player_add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                       int32_t time_to_add, int quiet);
int tr_player_apply_debuff_buff(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                int32_t *j);
int tr_player_lava_honey(tr_tick_sim_t *sim, int32_t slot);
int tr_player_lava_honey_flags(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int32_t i);
int tr_player_honey_collision(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_lava_honey(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_honey_collision(tr_tick_sim_t *sim, int32_t slot);
int tr_player_fall(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_quick_heal(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_quick_mana(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_quick_buff(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_quick_mount(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_quick_actions(tr_tick_sim_t *sim, int32_t slot);
/* Player.TryToResetHungerToNeutral Player.cs:9871 (quick_actions.c). */
int tr_player_try_to_reset_hunger(tr_tick_sim_t *sim, tr_tick_player_t *p);
/* LucyAxeMessage statics (player_update_full.c): per-load reset and the
 * Main.cs 14872 cooldown decrement before DoUpdateInWorld. */
void tr_player_lucy_sim_reset(tr_tick_sim_t *sim);
int tr_player_lucy_update_cooldowns(tr_tick_sim_t *sim);
/* LucyAxeMessage.Create and TryCreatingMessageWithCooldown
 * (LucyAxeMessage.cs 119-139) for the PickedUp (Player.cs 32709),
 * ThrownAway (3628) and tree-chop (38224) sites. */
int tr_player_lucy_create(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_player_lucy_try_with_cooldown(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                     int32_t source);
/* Player.MountedCenter (Player.cs 2304) and RotatedRelativePoint (2941)
 * for projectile AI that reads them (item_check.c). */
int tr_player_mounted_center(tr_tick_sim_t *sim, const tr_tick_player_t *p, float *x, float *y);
int tr_player_rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *p, float *px,
                                     float *py, int add_gfx_off_y);
/* NPC.AnyDanger (quick boss check off) and NPC.AnyoneNearCultists
 * (item_consume.c). */
int tr_npc_any_danger(const tr_tick_sim_t *sim, int ignore_pillars);
int tr_npc_anyone_near_cultists(const tr_tick_sim_t *sim);
/* WorldGen.StartImpendingDoom (src/npc/moon_lord_countdown.c). */
int tr_world_start_impending_doom(tr_tick_sim_t *sim, int32_t countdown_time);
/* Player.Spawn_ForceClearArea Player.cs:31261 (death.c). */
int tr_player_spawn_force_clear_area(tr_tick_sim_t *sim, int32_t floor_x, int32_t floor_y);
/* Player.TryFloatingInFluid Player.cs:19577 (lava_honey.c). */
int tr_player_try_floating_in_fluid(tr_tick_sim_t *sim, tr_tick_player_t *p);
/* Oracle 0133 aux "lucyAxe" text (tick_tape AUX_X_LUCY). */
size_t tr_player_lucy_aux_text(const tr_tick_sim_t *sim, char *out, size_t cap);
/* Red Potion 678 Player.cs 35811-35894 (recall.c). */
int tr_player_item_red_potion(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              tr_tick_item_t *item);
int tr_tick_player_craft(tr_tick_sim_t *sim, int32_t slot);
int tr_recipe_find_recipes(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_tick_player_find_recipes(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_drop_item_check(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_look_for_tile_interactions(tr_tick_sim_t *sim, int32_t slot);

int tr_player_update(tr_tick_sim_t *sim, int32_t slot);
int tr_player_update_teleport_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_tick_player_check_drowning(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_water(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_water_collision(tr_tick_sim_t *sim, int32_t slot);
int tr_player_check_drowning(tr_tick_sim_t *sim, int32_t slot);
int tr_player_water(tr_tick_sim_t *sim, int32_t slot);
int tr_player_water_collision(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_handle_being_in_chest_range(tr_tick_sim_t *sim, int32_t slot);
int tr_player_update_state(tr_tick_sim_t *sim, int32_t slot);
int tr_player_update_horizontal_speeds(tr_tick_sim_t *sim, int32_t slot);
int tr_player_update_player_position(tr_tick_sim_t *sim, int32_t slot);
/* Chest.FindEmptyChest / AfterPlacement_Hook (src/player/chest.c). */
int tr_world_find_empty_chest(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *out);
int tr_world_chest_create(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t num);
const tr_tick_item_t *tr_player_best_pickaxe(const tr_tick_player_t *p);
int tr_player_replace_hit(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_tick_item_t *held,
                          int *proceed);
int tr_player_replace_done(tr_tick_sim_t *sim, tr_tick_player_t *p, const tr_tick_item_t *held);
int tr_world_chest_create_find(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *index);
int tr_tile_object_place_world(tr_tick_sim_t *sim, int chest, int32_t x, int32_t y,
                               int32_t type, int32_t style, int32_t dir, int32_t random,
                               int32_t *result);
/* new Item() / new Item[n] (filled with new Item()) checkpoint values for
 * tile entities. chest.c. */
int tr_world_new_item_value(tr_tick_sim_t *sim, tr_ck_value_t *dst);
int tr_world_new_item_array(tr_tick_sim_t *sim, int32_t n, tr_ck_value_t *dst);
/* Minecart.cs (src/player/minecart.c). */
int tr_minecart_on_track(const tr_tick_sim_t *sim, float px, float py, int32_t w, int32_t h);
int tr_minecart_get_on_track(tr_tick_sim_t *sim, int32_t tx, int32_t ty, float *px, float *py,
                             int32_t w, int32_t h);
int tr_minecart_wheel_sparks(tr_tick_sim_t *sim, const tr_tick_player_t *p, float rotation,
                             float px, float py, int32_t w, int32_t h, int32_t count);
int tr_minecart_track_collision(tr_tick_sim_t *sim, tr_tick_player_t *p, float *pos_x,
                                float *pos_y, float *vel_x, float *vel_y, tr_tick_vec2_t *last_boost,
                                int32_t width, int32_t height, int follow_down, int follow_up,
                                int32_t fall_start, int track_only, uint8_t *result_out);
int tr_minecart_track_rotation(tr_tick_sim_t *sim, tr_tick_player_t *p, float *rotation,
                               float px, float py, int32_t w, int32_t h, int follow_down,
                               int follow_up, float *out);
/* Collision.AnyHurtingTiles Collision.cs:2138. */
int tr_collision_any_hurting_tiles(tr_tick_sim_t *sim, float x, float y, int32_t width,
                                   int32_t height);
/* Player.Teleport Player.cs (style 0-3, 8, 10). */
int tr_player_teleport(tr_tick_sim_t *sim, tr_tick_player_t *p, float x, float y, int32_t style);
/* Player.Teleport with extraInfo (portal color index, pylon style). */
int tr_player_teleport_ex(tr_tick_sim_t *sim, tr_tick_player_t *p, float x, float y,
                          int32_t style, int32_t extra_info);
/* PortalHelper.GetPortalColor(colorIndex), netMode 0. */
void tr_portal_color(int32_t color_index, uint8_t c[4]);
/* TeleportPylonsSystem.SpawnInWorldDust on rect (rx, ry, rw, rh). */
int tr_pylon_world_dust(tr_tick_sim_t *sim, int32_t tile_style, int32_t rx, int32_t ry,
                        int32_t rw, int32_t rh);
/* Main.TeleportEffect Main.cs 11830-12039 on effectRect (rx, ry, rw, rh);
 * (other_x, other_y) is TeleportEffect's otherPosition (style 10). */
int tr_main_teleport_effect(tr_tick_sim_t *sim, int32_t rx, int32_t ry, int32_t rw,
                            int32_t rh, int32_t style, int32_t extra_info, float mult,
                            float other_x, float other_y);
/* NPC.Teleport NPC.cs 65450-65470. */
int tr_npc_teleport(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float x, float y, int32_t style,
                    int32_t extra_info);
int tr_player_update_sitting(tr_tick_sim_t *sim, int32_t slot);
/* PlayerSittingHelper and Main.sittingManager. sitting.c. */
int tr_player_sit_down(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x, int32_t y);
void tr_player_sit_up(tr_tick_player_t *p);
int tr_player_within_snapping_range(const tr_tick_player_t *p, int32_t x, int32_t y,
                                    int32_t dist);
void tr_sitting_clear_player_anchors(tr_tick_sim_t *sim);
/* PlayerSleepingHelper (src/player/sitting.c). */
void tr_player_stop_sleeping(tr_tick_player_t *p);
void tr_player_stop_vanity_actions(tr_tick_player_t *p);
int tr_player_start_sleeping(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x, int32_t y);
int tr_player_update_sleeping_state(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_tick_any_active_boss_npc(tr_tick_sim_t *sim);
/* Player.PickTile / PickWall / CanPlayerSmashWall, WorldGen.CanKillTile
 * (src/player/item_tools.c). */
int tr_player_pick_tile(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x, int32_t y,
                        int32_t pick_power);
int tr_player_pick_wall(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t damage);
int tr_player_can_smash_wall(const tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_player_can_kill_tile(tr_tick_sim_t *sim, int32_t x, int32_t y, int *ok);
/* Player.ItemCheck_CutTiles Player.cs:37214 with ItemCheck_GetTileCutIgnoreList
 * (src/player/item_check.c). */
int tr_player_item_cut_tiles(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                             const tr_tick_item_t *it, int32_t rx, int32_t ry,
                             int32_t rw, int32_t rh);
/* Player.EndOngoingTorchGodEvent Player.cs:15124 (player_update_full.c). */
int tr_player_end_torch_god_event(tr_tick_sim_t *sim, tr_tick_player_t *p);
/* Player.BiomeTorchHoldStyle Player.cs:33238 (src/player/item_check.c). */
int32_t tr_player_biome_torch_hold_style(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                         int32_t style);
/* Player.ShimmerCollision Player.cs:19526 (src/player/lava_honey.c). */
int tr_player_shimmer_collision(tr_tick_sim_t *sim, int32_t slot, int fall_through,
                                int ignore_plats, int no_collision);
/* Dresser cursor hover, near (TileInteractionsMouseOver) or long distance
 * (src/player/chest.c). */
int tr_player_dresser_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t my_x,
                                 int32_t my_y, int long_distance);
int tr_player_sign_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t my_x,
                              int32_t my_y);
/* Per-load reset of player-lane state outside the checkpoint, called by
 * tr_tick_sim_load (src/player/reset_effects.c), and its per-file parts. */
void tr_player_sim_reset(tr_tick_sim_t *sim);
void tr_player_biomes_sim_reset(tr_tick_sim_t *sim);
void tr_player_chest_sim_reset(tr_tick_sim_t *sim);
void tr_player_hurt_sim_reset(void);
void tr_player_item_check_sim_reset(void);
void tr_player_item_tools_sim_reset(tr_tick_sim_t *sim);
void tr_player_melee_hit_sim_reset(void);
void tr_player_tile_object_sim_reset(tr_tick_sim_t *sim);
/* Player.MowGrassTile Player.cs:17185 (src/player/item_check.c). */
int tr_player_mow_grass_tile(tr_tick_sim_t *sim, int32_t x, int32_t y);
/* Mount.UseDrill (Mount.cs 2348). */
int tr_mount_use_drill(tr_tick_sim_t *sim, tr_tick_player_t *p);
/* ParticleOrchestrator flame RNG + dust (src/player/mount.c). */
int tr_particle_flames(tr_tick_sim_t *sim, float px, float py, int32_t one_in);
/* DelegateMethods.Minecart.SpawnFartCloud (src/player/minecart.c). */
int tr_minecart_spawn_fart_cloud(tr_tick_sim_t *sim, tr_tick_player_t *p, float px, float py,
                                 int32_t w, int32_t h, int use_delay);
void tr_sitting_clear_npc_anchors(tr_tick_sim_t *sim);
void tr_sitting_add_npc(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_player_update_jump_height(tr_tick_sim_t *sim, int32_t slot);
int tr_player_jump_movement(tr_tick_sim_t *sim, int32_t slot);
int tr_player_extra_jump_horizontal_speeds(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_player_process_extra_jumps(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_player_item_check_recall(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                int32_t slot, const tr_tick_item_t *item);
/* Player.Spawn position reset at the world spawn (recall.c; port-only entry
 * for scenario builders). */
int tr_player_place_at_world_spawn(tr_tick_sim_t *sim, int32_t slot);
int tr_player_item_check_use_life_mana_crystals(tr_tick_sim_t *sim,
                                                tr_tick_player_t *p,
                                                tr_tick_item_t *it);
/* Chest.CanDestroyChest (Chest.cs 886-902). */
int tr_player_chest_can_destroy(tr_tick_sim_t *sim, int32_t x, int32_t y, int *ok);
/* Chest.DestroyChest (Chest.cs 910-931). */
int tr_player_chest_destroy(tr_tick_sim_t *sim, int32_t x, int32_t y, int *survive);
int tr_player_chest_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int32_t my_x, int32_t my_y);
int tr_player_chest_tile_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t my_x, int32_t my_y, int *flag2);
int tr_player_chest_check_long(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int32_t my_x, int32_t my_y);
int tr_player_bed_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t my_x, int32_t my_y);
int tr_player_bed_tile_use(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot,
                           int32_t my_x, int32_t my_y, int *flag2);
/* TileInteractionsUse sign arm Player.cs 26421-26464 (chest.c). */
int tr_player_sign_tile_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            int32_t my_x, int32_t my_y, int *flag2);
/* Player.CheckSpawn Player.cs:44964 (bed_spawn.c; shared by Spawn callers). */
int tr_player_check_spawn(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_player_altar_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int32_t my_x, int32_t my_y);
/* Eternia Crystal Stand (tile 466) use. Player.cs 26190 (npc/ai_style_105.c). */
int tr_player_dd2_stand_tile_use(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t my_x,
                                 int32_t my_y, int *flag2);
int tr_player_altar_tile_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t my_x, int32_t my_y, int *flag2);
int tr_player_update_rope(tr_tick_sim_t *sim, int32_t slot);
int tr_player_rope_find_pulley(tr_tick_sim_t *sim, int32_t slot);
int tr_player_rope_pulley(tr_tick_sim_t *sim, int32_t slot, int *took_pulley_arm);
void tr_player_update_control_holds(tr_tick_sim_t *sim, tr_tick_player_t *p);
void tr_player_wing_air_logic_tweaks_p(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_player_wing_movement_p(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_player_wing_air_visuals_p(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_player_wing_frame_p(tr_tick_sim_t *sim, tr_tick_player_t *p, int wing_flap);
void tr_player_wing_flap_sound_p(tr_tick_player_t *p, int flag21);
void tr_player_wing_hover_fall_p(tr_tick_player_t *p);
/* Player.Update after UpdateBiomes for player_update = full
 * (player_update_full.c). */
int tr_player_update_full_tail(tr_tick_sim_t *sim, int32_t slot);
int tr_player_update_abort_dead(tr_tick_sim_t *sim, int32_t slot, int *done);
/* Abort-mode alive path: Player.cs 20518-21085 (minion target, faelings,
 * Lucy, fatigue, quick keys, double tap). */
int tr_player_update_abort_pre_input(tr_tick_sim_t *sim, int32_t slot);
/* The end of Player.UpdateBiomes after ManageSpecialBiomeVisuals: shader
 * obstruction and the funkytown cooldown (Player.cs:14245-14379). */
void tr_player_update_biomes_tail(tr_tick_player_t *p);
/* DoorOpeningHelper.Update DoorOpeningHelper.cs:205 (Player.cs:20494). */
int tr_player_door_helper_update(tr_tick_sim_t *sim, tr_tick_player_t *p);
int tr_tick_player_update_rope(tr_tick_sim_t *sim, int32_t slot);
int tr_player_dash_movement(tr_tick_sim_t *sim, int32_t slot);
int tr_player_double_tap(tr_tick_sim_t *sim, int32_t slot);
void tr_player_apply_dash_item(tr_tick_player_t *p, int32_t item_type);
/* The local player's HitTile as oracle strip 0117's aux text (tick_tape
 * compares its hash): "b=<bufferLocation>;o=<order,...>;d=<X,Y,type,
 * damage,timeToLive;...>". A HitTile not yet used is the constructor's.
 * Returns the length written (0 when cap is too small). */
size_t tr_player_hit_tile_aux_text(const tr_tick_sim_t *sim, char *out, size_t cap);
int tr_player_item_check_catch_critters(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                        tr_tick_item_t *item,
                                        int32_t rx, int32_t ry, int32_t rw,
                                        int32_t rh);
int tr_npc_catch_npc(tr_tick_sim_t *sim, int32_t npc_slot, int32_t player_slot);

/* Dust.NewDust (Dust.cs 144-260) as Player.Hurt draws it, screen cull
 * included. Body in hurt.c. */
int tr_player_dust_new(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t width,
                       int32_t height, int32_t type, float speed_x, float speed_y,
                       int32_t alpha, float scale, int32_t *out_slot);

#endif
