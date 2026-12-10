/* Player helper math for type D group player_helper.
 *
 * Oracle: Player.GetItemGrabRange, CheckMana arithmetic without QuickMana,
 * Player.Update fall-speed clamp, and Player.GetWeaponDamage on a default
 * Player (identity StatModifier, CombinedHooks empty). Item.SetDefaults
 * fields come from generated dump tables.
 */

#ifndef TERRARIA_PLAYER_HELPER_H
#define TERRARIA_PLAYER_HELPER_H

#include <stdint.h>

enum {
    TR_PLAYER_DEFAULT_ITEM_GRAB_RANGE = 42,
    TR_ITEM_COIN_GRAB_RANGE = 350,
    TR_ITEM_MANA_GRAB_RANGE = 300,
    TR_ITEM_LIFE_GRAB_RANGE = 250,
    TR_ITEM_TREASURE_GRAB_RANGE = 150
};

typedef struct tr_player_grab_state {
    int gold_ring;
    int mana_magnet;
    int life_magnet;
    int treasure_magnet;
    uint8_t difficulty;
} tr_player_grab_state_t;

/* 1 if type is in the generated SetDefaults table. */
int tr_player_helper_item_known(int32_t type);

int32_t tr_player_get_item_grab_range(const tr_player_grab_state_t *player,
                                     int32_t item_type);

/* cost = (int)((float)amount * manaCost). QuickMana is not applied. */
void tr_player_check_mana_arith(int32_t stat_mana,
                                float mana_cost,
                                int32_t amount,
                                int pay,
                                int32_t *cost,
                                int *ok,
                                int32_t *mana_after);

float tr_player_apply_gravity(float vel_y, float gravity, float max_fall_speed);

float tr_player_apply_gravity_dir(float vel_y,
                                  float gravity,
                                  float max_fall_speed,
                                  float grav_dir);

/* Default Player GetWeaponDamage(sItem, forTooltip=false). */
int32_t tr_player_get_weapon_damage(int32_t item_type);

#endif
