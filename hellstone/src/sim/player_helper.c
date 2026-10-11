#include "terraria/player_helper.h"
#include "terraria/numeric.h"

#include <stddef.h>
#include <stdint.h>

#include "player_helper_tables.inc"

typedef struct tr_stat_modifier {
    float additive;
    float multiplicative;
    float flat;
    float base;
} tr_stat_modifier_t;

static int table_bit(const uint8_t *bits, int32_t type)
{
    uint32_t u;
    if (type < 0 || type >= TR_PLAYER_HELPER_ITEM_COUNT)
        return 0;
    u = (uint32_t)type;
    return (int)(((unsigned int)bits[u >> 3] >> (u & 7u)) & 1u);
}

static int item_in_table(int32_t type)
{
    return type >= 0 && type < TR_PLAYER_HELPER_ITEM_COUNT;
}

/* Item.IsACoin: (uint)(type - 71) <= 3u */
static int item_is_a_coin(int32_t type)
{
    return ((uint32_t)type - 71u) <= 3u;
}

static tr_stat_modifier_t stat_default(void)
{
    tr_stat_modifier_t s;
    s.additive = 1.0f;
    s.multiplicative = 1.0f;
    s.flat = 0.0f;
    s.base = 0.0f;
    return s;
}

static tr_stat_modifier_t stat_combine(tr_stat_modifier_t a, tr_stat_modifier_t b)
{
    tr_stat_modifier_t o;
    o.additive = a.additive + b.additive - 1.0f;
    o.multiplicative = a.multiplicative * b.multiplicative;
    o.flat = a.flat + b.flat;
    o.base = a.base + b.base;
    return o;
}

static float stat_apply(tr_stat_modifier_t m, float base_value)
{
    return (base_value + m.base) * m.additive * m.multiplicative + m.flat;
}

int tr_player_helper_item_known(int32_t type)
{
    return item_in_table(type);
}

/* Player.GetItemGrabRange Player.cs 28910-28945. */
int32_t tr_player_get_item_grab_range(const tr_player_grab_state_t *player,
                                     int32_t item_type)
{
    int32_t num;
    int32_t type;

    if (player == NULL)
        return 0;

    type = item_type;
    num = TR_PLAYER_DEFAULT_ITEM_GRAB_RANGE;
    if (player->gold_ring && item_is_a_coin(type))
        num += TR_ITEM_COIN_GRAB_RANGE;
    if (player->mana_magnet && (type == 184 || type == 1735 || type == 1868))
        num += TR_ITEM_MANA_GRAB_RANGE;
    if (type == 4143)
        num += TR_ITEM_MANA_GRAB_RANGE;
    if (player->life_magnet && (type == 58 || type == 1734 || type == 1867))
        num += TR_ITEM_LIFE_GRAB_RANGE;
    if (player->treasure_magnet)
        num += TR_ITEM_TREASURE_GRAB_RANGE;
    if (type == 3822)
        num += 50;
    if (table_bit(tr_ph_nebula_pickup_bits, type))
        num += 100;
    /* difficulty == 3: FarPlacementRangePower defaults off for a new Player. */
    (void)player->difficulty;
    return num;
}

void tr_player_check_mana_arith(int32_t stat_mana,
                                float mana_cost,
                                int32_t amount,
                                int pay,
                                int32_t *cost,
                                int *ok,
                                int32_t *mana_after)
{
    int32_t n;
    int enough;

    n = tr_f32_to_i32((float)amount * mana_cost);
    enough = stat_mana >= n;
    if (cost != NULL)
        *cost = n;
    if (ok != NULL)
        *ok = enough ? 1 : 0;
    if (mana_after != NULL) {
        if (enough && pay)
            *mana_after = (int32_t)((uint32_t)stat_mana - (uint32_t)n);
        else
            *mana_after = stat_mana;
    }
}

float tr_player_apply_gravity(float vel_y, float gravity, float max_fall_speed)
{
    vel_y += gravity;
    if (vel_y > max_fall_speed)
        vel_y = max_fall_speed;
    return vel_y;
}

float tr_player_apply_gravity_dir(float vel_y,
                                  float gravity,
                                  float max_fall_speed,
                                  float grav_dir)
{
    vel_y += gravity * grav_dir;
    if (grav_dir >= 0.0f) {
        if (vel_y > max_fall_speed)
            vel_y = max_fall_speed;
    } else if (vel_y < 0.0f - max_fall_speed) {
        vel_y = 0.0f - max_fall_speed;
    }
    return vel_y;
}

int32_t tr_player_get_weapon_damage(int32_t item_type)
{
    tr_stat_modifier_t modifier;
    tr_stat_modifier_t arrow_damage;
    tr_stat_modifier_t bullet_damage;
    tr_stat_modifier_t specialist_damage;
    int32_t damage;
    int32_t use_ammo;
    float base_damage;
    int32_t n;

    /* Unknown IDs fail closed as an empty item (SetDefaults(0) damage -1). */
    if (!item_in_table(item_type)) {
        damage = -1;
        use_ammo = 0;
    } else {
        damage = tr_ph_item_damage[item_type];
        use_ammo = tr_ph_item_use_ammo[item_type];
    }

    /* GetTotalDamage on a default Player: every StatModifier is identity. */
    modifier = stat_default();
    arrow_damage = stat_default();
    bullet_damage = stat_default();
    specialist_damage = stat_default();

    if (table_bit(tr_ph_ammo_is_arrow_bits, use_ammo))
        modifier = stat_combine(modifier, arrow_damage);
    if (table_bit(tr_ph_ammo_is_bullet_bits, use_ammo))
        modifier = stat_combine(modifier, bullet_damage);
    if (table_bit(tr_ph_ammo_is_specialist_bits, use_ammo)
        || table_bit(tr_ph_specialist_weapon_bits, item_type))
        modifier = stat_combine(modifier, specialist_damage);

    /* CombinedHooks.ModifyWeaponDamage: no mods. forTooltip is false. */
    base_damage = (float)damage;
    n = tr_f32_to_i32(stat_apply(modifier, base_damage) + 5E-06f);
    if (n < 0)
        n = 0;
    return n;
}
