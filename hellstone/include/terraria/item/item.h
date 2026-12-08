/* Item.UpdateItem phase and the pickup helpers that phase can reach.
 * Census: out/cs/tick/census-v1/phases.json name=item, Main.cs 15402-15417,
 * body Item.UpdateItem at Item.cs 49300-49473. Pickup is Player.GrabItems
 * (Player.cs 28725) and is not called from UpdateItem; helpers live here
 * fail-closed until a player phase invokes them.
 */

#ifndef TERRARIA_ITEM_ITEM_H
#define TERRARIA_ITEM_ITEM_H

#include "terraria/tick_sim.h"

int tr_tick_phase_item(tr_tick_sim_t *sim, int32_t slot);

int tr_item_is_a_coin(int32_t type);
int tr_item_can_combine_stack_in_world(const tr_tick_item_t *it);
int tr_item_can_accept_into_inventory(const tr_tick_sim_t *sim, int32_t player_slot,
                                      const tr_tick_item_t *item);
int32_t tr_item_player_grab_range(const tr_tick_sim_t *sim, int32_t player_slot,
                                  const tr_tick_item_t *item);
int tr_item_player_item_space(tr_tick_sim_t *sim, int32_t player_slot,
                              const tr_tick_item_t *item, int *can_take,
                              int *to_void_vault);
int tr_item_player_pickup(tr_tick_sim_t *sim, int32_t player_slot,
                          int32_t item_slot);
/* Player.GetItem Player.cs 32475 with default GetItemSettings (void vault
 * false). A consumed stack is turned to air like C# returning new Item(). */
int tr_player_get_item(tr_tick_sim_t *sim, int32_t plr, tr_tick_item_t *item);
int tr_tick_player_grab_items(tr_tick_sim_t *sim, int32_t slot);

/* Item() field initializers. Item.cs 36-694. */
void tr_item_construct_new(tr_tick_item_t *it);

/* Item.SetDefaults from the generated table. Item.cs 48324. */
int tr_item_apply_defaults(tr_tick_sim_t *sim, tr_tick_item_t *it, uint32_t id);
int tr_item_set_defaults_in_place(tr_tick_sim_t *sim, tr_tick_item_t *it, uint32_t id);

/* Item.NewItem for coin types 71-74. DropMoney (NPC.cs 60760) splits
 * platinum stacks above 999 before calling NewItem; NewItem itself
 * assigns stack as-is (Item.cs 50543). */
int tr_item_new_coin(tr_tick_sim_t *sim, int32_t x, int32_t y,
                     int32_t width, int32_t height, int32_t type,
                     int32_t stack, int32_t *out_slot);
int tr_item_set_defaults(tr_tick_sim_t *sim, tr_tick_item_t *it, int32_t type);

/* A consumeAmmoOn{First,Last}ShotOnly item type was SetDefaults'd this run. */
int tr_item_ammo_prop_fresh(const tr_tick_sim_t *sim, int32_t type);
/* An attackSpeedOnlyAffectsWeaponAnimation item type was SetDefaults'd this run. */
int tr_item_attack_speed_only_fresh(const tr_tick_sim_t *sim, int32_t type);
void tr_item_ammo_prop_fresh_reset(tr_tick_sim_t *sim);

/* Item.netDefaults Item.cs 1686-1839 on a new Item(): netIDs -1..-48 are
 * the legacy ore tools and phaseblades (SetDefaults 3480-3521, 3764-3769),
 * a lower one leaves the new Item(), others are SetDefaults(type). */
int tr_item_net_defaults(tr_tick_sim_t *sim, tr_tick_item_t *it, int32_t type);

/* Item.Prefix Item.cs 1013. 0 is a no-op. -1 rolls with Next(4)/Next(3). */
int tr_item_prefix(tr_tick_sim_t *sim, tr_tick_item_t *it, int32_t prefix_we_want);

/* Item.NewItem_Inner Item.cs 50475. pfix 0 is a no-op; pfix -1 skips
 * Prefix RNG when maxStack > 1. reverseLookup and the 400-slot overflow
 * eviction stay UNIMPLEMENTED. netMode 0 does not write noGrabDelay;
 * callers set it after return. *out_slot is the spawned index, or 400
 * for the cached-spawn dummy. */
int tr_item_new_item(tr_tick_sim_t *sim, int32_t x, int32_t y,
                     int32_t width, int32_t height, int32_t type,
                     int32_t stack, int32_t pfix, int32_t *out_slot);

/* Item.NewItem(source, ..., itemToClone) Item.TML.cs:234 / Item.cs 50513:
 * the clone overload never touches cachedItemSpawnsByType and keeps the
 * clone's own prefix (SetDefaults and Prefix are skipped). */
int tr_item_new_item_clone(tr_tick_sim_t *sim, int32_t x, int32_t y,
                           int32_t width, int32_t height,
                           const tr_tick_item_t *clone, int32_t *out_slot);

/* Item.ShimmerEffect Item.cs 49263-49284: twenty shimmer dusts. */
int tr_item_shimmer_effect(tr_tick_sim_t *sim, float cx, float cy);

/* Item.TryCombiningIntoNearbyItems Item.cs 49524. */
int tr_item_try_combining_into_nearby(tr_tick_sim_t *sim, int32_t slot);

/* Item.MoveInWorld liquid detect Item.cs 49686-49846. */
int tr_item_liquids_detect(tr_tick_sim_t *sim, tr_tick_item_t *it);

/* Item.MoveInWorld wet/dry TileCollision Item.cs 49848-49861. */
int tr_item_liquids_clip(tr_tick_sim_t *sim, tr_tick_item_t *it,
                         tr_tick_vec2_t *wet_velocity);

/* Item.CheckLavaDeath Item.cs 49552-49614. */
int tr_item_check_lava_death(tr_tick_sim_t *sim, int32_t slot);

#endif
