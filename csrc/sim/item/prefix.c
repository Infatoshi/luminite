/* Item.Prefix and TryGetPrefixStatMultipliersForItem.
 * Oracle: Item.cs 1013-1501, RollAPrefix Item.cs 1572-1585, PrefixLoader.cs 84-151,
 * PrefixLegacy.cs, PrefixID.cs 16. Overlap: worldgen buried_chest.c has a
 * private Prefix(-1) for chest loot on tr_bc_item_t; this file is the tick
 * Item path. */

#include "terraria/item/item.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"

#include <math.h>
#include <stdint.h>

enum {
    TR_PREFIX_ID_COUNT = 85,
    TR_PREFIX_LEGENDARY2 = 84,
    TR_ITEM_RARITY_PURPLE = 11,
    TR_ITEM_RARITY_COUNT = 12,
    TR_PREFIX_POOL_CAP = 128,
    TR_PREFIX_ROLL_TRIES = 50,
    CAT_MELEE = 1,
    CAT_RANGED = 2,
    CAT_MAGIC = 4,
    CAT_ANY = 8,
    CAT_ACC = 16
};

/* PrefixLegacy.Prefixes PrefixLegacy.cs 10-196. */
static const int32_t k_pre_swords[] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12,
    13, 14, 15, 36, 37, 38, 53, 54, 55, 39, 40, 56,
    41, 57, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51,
    59, 60, 61, 81
};
enum { K_PRE_SWORDS_N = 40 };

static const int32_t k_pre_spears[] = {
    36, 37, 38, 53, 54, 55, 39, 40, 56, 41, 57, 59,
    60, 61
};
enum { K_PRE_SPEARS_N = 14 };

static const int32_t k_pre_guns[] = {
    16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 58, 36,
    37, 38, 53, 54, 55, 39, 40, 56, 41, 57, 42, 44,
    45, 46, 47, 48, 49, 50, 51, 59, 60, 61, 82
};
enum { K_PRE_GUNS_N = 35 };

static const int32_t k_pre_magic[] = {
    26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 52, 36,
    37, 38, 53, 54, 55, 39, 40, 56, 41, 57, 42, 43,
    44, 45, 46, 47, 48, 49, 50, 51, 59, 60, 61, 83
};
enum { K_PRE_MAGIC_N = 36 };

static const int32_t k_pre_acc[] = {
    62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73,
    74, 75, 76, 77, 78, 79, 80
};
enum { K_PRE_ACC_N = 19 };

/* PrefixLegacy.ItemSets PrefixLegacy.cs 207-215, sorted unique. */
static const int32_t k_set_boomerangs[] = {
    55, 119, 191, 284, 561, 670, 1122, 1324, 1513, 1569, 1571, 1825,
    1918, 3030, 3054, 3262, 3278, 3279, 3280, 3281, 3282, 3283, 3284, 3285,
    3286, 3287, 3288, 3289, 3290, 3291, 3292, 3315, 3316, 3317, 3543, 4760,
    4764, 4818, 5294, 5298
};
enum { K_SET_BOOMERANGS_N = 40 };

static const int32_t k_set_legendary2[] = { 3389 };
enum { K_SET_LEGENDARY2_N = 1 };

static const int32_t k_set_magic[] = {
    64, 112, 113, 127, 157, 165, 218, 272, 494, 495, 496, 514,
    517, 518, 519, 683, 726, 739, 740, 741, 742, 743, 744, 788,
    1121, 1155, 1157, 1178, 1244, 1256, 1260, 1264, 1266, 1295, 1296, 1308,
    1309, 1313, 1336, 1444, 1445, 1446, 1572, 1801, 1802, 1930, 1931, 2188,
    2364, 2365, 2366, 2535, 2551, 2584, 2621, 2622, 2623, 2749, 2750, 2795,
    2882, 3006, 3014, 3051, 3053, 3069, 3105, 3209, 3249, 3269, 3377, 3474,
    3476, 3531, 3541, 3542, 3569, 3570, 3571, 3779, 3787, 3818, 3819, 3820,
    3824, 3825, 3826, 3829, 3830, 3831, 3832, 3833, 3834, 3852, 3870, 4062,
    4269, 4270, 4273, 4281, 4347, 4348, 4607, 4715, 4758, 4952, 5005, 5065,
    5069, 5114, 5118, 5119, 5147
};
enum { K_SET_MAGIC_N = 113 };

static const int32_t k_set_guns[] = {
    39, 44, 95, 96, 98, 99, 120, 164, 197, 219, 266, 281,
    434, 435, 436, 481, 506, 533, 534, 578, 655, 658, 661, 679,
    682, 725, 758, 759, 760, 796, 800, 905, 923, 964, 986, 1156,
    1187, 1194, 1201, 1229, 1254, 1255, 1258, 1265, 1319, 1553, 1782, 1784,
    1835, 1870, 1910, 1929, 1946, 2223, 2269, 2270, 2515, 2624, 2747, 2796,
    2797, 2888, 3007, 3008, 3019, 3029, 3052, 3107, 3210, 3350, 3475, 3480,
    3486, 3492, 3498, 3504, 3510, 3516, 3540, 3546, 3788, 3821, 3854, 3859,
    3930, 4058, 4060, 4381, 4703, 4953, 5117, 5282
};
enum { K_SET_GUNS_N = 92 };

static const int32_t k_set_spears[] = {
    160, 162, 163, 220, 274, 277, 280, 383, 384, 385, 386, 387,
    388, 389, 390, 406, 537, 550, 579, 756, 801, 802, 1186, 1189,
    1190, 1193, 1196, 1197, 1200, 1203, 1204, 1228, 1231, 1232, 1259, 1262,
    1297, 1314, 1325, 1947, 2331, 2332, 2342, 2424, 2611, 2773, 2774, 2778,
    2779, 2783, 2784, 2798, 3012, 3098, 3368, 3463, 3464, 3473, 3835, 3836,
    3858, 4061, 4144, 4272, 4788, 4789, 4790, 5011, 5012
};
enum { K_SET_SPEARS_N = 69 };

static const int32_t k_set_swords[] = {
    1, 4, 6, 7, 10, 24, 45, 46, 65, 103, 104, 121,
    122, 155, 186, 190, 196, 198, 199, 200, 201, 202, 203, 204,
    213, 217, 273, 367, 368, 426, 482, 483, 484, 486, 653, 654,
    656, 657, 659, 660, 671, 672, 674, 675, 676, 723, 724, 757,
    776, 777, 778, 787, 795, 797, 798, 799, 881, 882, 921, 922,
    946, 989, 990, 991, 992, 993, 1123, 1166, 1185, 1188, 1192, 1195,
    1199, 1202, 1222, 1223, 1224, 1226, 1227, 1230, 1233, 1234, 1294, 1304,
    1305, 1306, 1320, 1327, 1506, 1507, 1786, 1826, 1827, 1909, 1917, 1928,
    2176, 2273, 2320, 2330, 2341, 2516, 2517, 2608, 2745, 2746, 2772, 2775,
    2776, 2777, 2780, 2781, 2782, 2785, 2786, 2880, 3013, 3018, 3063, 3065,
    3106, 3211, 3258, 3349, 3351, 3352, 3462, 3465, 3466, 3481, 3482, 3483,
    3484, 3485, 3487, 3488, 3489, 3490, 3491, 3493, 3494, 3495, 3496, 3497,
    3499, 3500, 3501, 3502, 3503, 3505, 3506, 3507, 3508, 3509, 3511, 3512,
    3513, 3514, 3515, 3517, 3518, 3519, 3520, 3521, 3522, 3523, 3524, 3525,
    3764, 3765, 3766, 3767, 3768, 3769, 3772, 3823, 3827, 4059, 4258, 4259,
    4317, 4463, 4672, 4678, 4679, 4680, 4707, 4711, 4911, 4912, 4913, 4914,
    4923, 4956, 5074, 5094, 5095, 5096, 5097, 5129, 5283, 5284, 5295, 5382
};
enum { K_SET_SWORDS_N = 204 };

/* PrefixID.Sets.ReducedNaturalChance PrefixID.cs 16. */
static int reduced_natural_chance(int32_t pre)
{
    switch (pre) {
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 22:
    case 23:
    case 24:
    case 29:
    case 30:
    case 31:
    case 39:
    case 40:
    case 41:
    case 47:
    case 48:
    case 49:
    case 56:
        return 1;
    default:
        return 0;
    }
}

static int id_in_sorted(const int32_t *a, int32_t n, int32_t v)
{
    int32_t lo = 0;
    int32_t hi = n;

    while (lo < hi) {
        int32_t mid = lo + (hi - lo) / 2;
        if (a[mid] < v)
            lo = mid + 1;
        else if (a[mid] > v)
            hi = mid;
        else
            return 1;
    }
    return 0;
}

static int id_in_list(const int32_t *a, int32_t n, int32_t v)
{
    int32_t i;

    for (i = 0; i < n; i++) {
        if (a[i] == v)
            return 1;
    }
    return 0;
}

static int32_t cs_round_mul(int32_t value, float mul)
{
    float prod;
    double d;

    /* Math.Round((float)value * mul) MidpointRounding.ToEven. Item.cs 1088. */
    prod = (float)value * mul;
    d = nearbyint((double)prod);
    return tr_f64_to_i32(d);
}

static int is_prefixable_accessory(const tr_tick_item_t *it)
{
    /* Item.IsAPrefixableAccessory Item.cs 1591. */
    if (it->accessory && !it->vanity)
        return tr_item_sets_can_get_prefixes(it->type);
    return 0;
}

static int can_have_prefixes(const tr_tick_item_t *it)
{
    /* Item.CanHavePrefixes Item.cs 972. AllowReforgeForStackableItem is
     * schema-skipped; after SetDefaults the dump matches the instance. */
    if (it->type == 0)
        return 0;
    if (!tr_item_sets_can_get_prefixes(it->type))
        return 0;
    if (it->max_stack != 1
        && !tr_item_defaults_allow_reforge_for_stackable_item((uint32_t)it->type))
        return 0;
    if (it->ammo != 0)
        return 0;
    if (it->damage > 0)
        return 1;
    return is_prefixable_accessory(it);
}

static int prefix_categories(const tr_tick_item_t *it)
{
    int cats = 0;

    /* Item.GetPrefixCategories Item.TML.cs 316. ItemLoader.*Prefix is
     * false for vanilla items. */
    if (id_in_sorted(k_set_swords, K_SET_SWORDS_N, it->type))
        cats |= CAT_MELEE;
    if (id_in_sorted(k_set_guns, K_SET_GUNS_N, it->type))
        cats |= CAT_RANGED;
    if (id_in_sorted(k_set_magic, K_SET_MAGIC_N, it->type))
        cats |= CAT_MAGIC;
    if (id_in_sorted(k_set_spears, K_SET_SPEARS_N, it->type)
        || id_in_sorted(k_set_boomerangs, K_SET_BOOMERANGS_N, it->type)
        || id_in_sorted(k_set_legendary2, K_SET_LEGENDARY2_N, it->type)
        || cats != 0)
        cats |= CAT_ANY;
    if (is_prefixable_accessory(it))
        cats |= CAT_ACC;
    return cats;
}

static int add_unique(int32_t *ids, int32_t *n, int32_t cap, int32_t pre)
{
    int32_t i;

    for (i = 0; i < *n; i++) {
        if (ids[i] == pre)
            return 1;
    }
    if (*n >= cap)
        return 0;
    ids[*n] = pre;
    *n += 1;
    return 1;
}

static int add_pool(int32_t *ids, int32_t *n, int32_t cap,
                    const int32_t *pool, int32_t pn)
{
    int32_t i;

    for (i = 0; i < pn; i++) {
        if (!add_unique(ids, n, cap, pool[i]))
            return 0;
    }
    return 1;
}

static int prefix_mults(int32_t pre, float *dmg, float *kb, float *spd,
                        float *size, float *sht, float *mcst, int32_t *crt)
{
    /* Item.TryGetPrefixStatMultipliersForItem Item.cs 1197-1486. */
    *dmg = 1.f;
    *kb = 1.f;
    *spd = 1.f;
    *size = 1.f;
    *sht = 1.f;
    *mcst = 1.f;
    *crt = 0;
    switch (pre) {
    case 1:
        *size = 1.12f;
        break;
    case 2:
        *size = 1.18f;
        break;
    case 3:
        *dmg = 1.05f;
        *crt = 2;
        *size = 1.05f;
        break;
    case 4:
        *dmg = 1.1f;
        *size = 1.1f;
        *kb = 1.1f;
        break;
    case 5:
        *dmg = 1.15f;
        break;
    case 6:
        *dmg = 1.1f;
        break;
    case 81:
        *kb = 1.15f;
        *dmg = 1.15f;
        *crt = 5;
        *spd = 0.9f;
        *size = 1.1f;
        break;
    case 7:
        *size = 0.82f;
        break;
    case 8:
        *kb = 0.85f;
        *dmg = 0.85f;
        *size = 0.87f;
        break;
    case 9:
        *size = 0.9f;
        break;
    case 10:
        *dmg = 0.85f;
        break;
    case 11:
        *spd = 1.1f;
        *kb = 0.9f;
        *size = 0.9f;
        break;
    case 12:
        *kb = 1.1f;
        *dmg = 1.05f;
        *size = 1.1f;
        *spd = 1.15f;
        break;
    case 13:
        *kb = 0.8f;
        *dmg = 0.9f;
        *size = 1.1f;
        break;
    case 14:
        *kb = 1.15f;
        *spd = 1.1f;
        break;
    case 15:
        *kb = 0.9f;
        *spd = 0.85f;
        break;
    case 16:
        *dmg = 1.1f;
        *crt = 3;
        break;
    case 17:
        *spd = 0.85f;
        *sht = 1.1f;
        break;
    case 18:
        *spd = 0.9f;
        *sht = 1.15f;
        break;
    case 19:
        *kb = 1.15f;
        *sht = 1.05f;
        break;
    case 20:
        *kb = 1.05f;
        *sht = 1.05f;
        *dmg = 1.1f;
        *spd = 0.95f;
        *crt = 2;
        break;
    case 21:
        *kb = 1.15f;
        *dmg = 1.1f;
        break;
    case 82:
        *kb = 1.15f;
        *dmg = 1.15f;
        *crt = 5;
        *spd = 0.9f;
        *sht = 1.1f;
        break;
    case 22:
        *kb = 0.9f;
        *sht = 0.9f;
        *dmg = 0.85f;
        break;
    case 23:
        *spd = 1.15f;
        *sht = 0.9f;
        break;
    case 24:
        *spd = 1.1f;
        *kb = 0.8f;
        break;
    case 25:
        *spd = 1.1f;
        *dmg = 1.15f;
        *crt = 1;
        break;
    case 58:
        *spd = 0.85f;
        *dmg = 0.85f;
        break;
    case 26:
        *mcst = 0.85f;
        *dmg = 1.1f;
        break;
    case 27:
        *mcst = 0.85f;
        break;
    case 28:
        *mcst = 0.85f;
        *dmg = 1.15f;
        *kb = 1.05f;
        break;
    case 83:
        *kb = 1.15f;
        *dmg = 1.15f;
        *crt = 5;
        *spd = 0.9f;
        *mcst = 0.9f;
        break;
    case 29:
        *mcst = 1.1f;
        break;
    case 30:
        *mcst = 1.2f;
        *dmg = 0.9f;
        break;
    case 31:
        *kb = 0.9f;
        *dmg = 0.9f;
        break;
    case 32:
        *mcst = 1.15f;
        *dmg = 1.1f;
        break;
    case 33:
        *mcst = 1.1f;
        *kb = 1.1f;
        *spd = 0.9f;
        break;
    case 34:
        *mcst = 0.9f;
        *kb = 1.1f;
        *spd = 1.1f;
        *dmg = 1.1f;
        break;
    case 35:
        *mcst = 1.2f;
        *dmg = 1.15f;
        *kb = 1.15f;
        break;
    case 52:
        *mcst = 0.9f;
        *dmg = 0.9f;
        *spd = 0.9f;
        break;
    case 84:
        *kb = 1.17f;
        *dmg = 1.17f;
        *crt = 8;
        break;
    case 36:
        *crt = 3;
        break;
    case 37:
        *dmg = 1.1f;
        *crt = 3;
        *kb = 1.1f;
        break;
    case 38:
        *kb = 1.15f;
        break;
    case 53:
        *dmg = 1.1f;
        break;
    case 54:
        *kb = 1.15f;
        break;
    case 55:
        *kb = 1.15f;
        *dmg = 1.05f;
        break;
    case 59:
        *kb = 1.15f;
        *dmg = 1.15f;
        *crt = 5;
        break;
    case 60:
        *dmg = 1.15f;
        *crt = 5;
        break;
    case 61:
        *crt = 5;
        break;
    case 39:
        *dmg = 0.7f;
        *kb = 0.8f;
        break;
    case 40:
        *dmg = 0.85f;
        break;
    case 56:
        *kb = 0.8f;
        break;
    case 41:
        *kb = 0.85f;
        *dmg = 0.9f;
        break;
    case 57:
        *kb = 0.9f;
        *dmg = 1.18f;
        break;
    case 42:
        *spd = 0.9f;
        break;
    case 43:
        *dmg = 1.1f;
        *spd = 0.9f;
        break;
    case 44:
        *spd = 0.9f;
        *crt = 3;
        break;
    case 45:
        *spd = 0.95f;
        break;
    case 46:
        *crt = 3;
        *spd = 0.94f;
        *dmg = 1.07f;
        break;
    case 47:
        *spd = 1.15f;
        break;
    case 48:
        *spd = 1.2f;
        break;
    case 49:
        *spd = 1.08f;
        break;
    case 50:
        *dmg = 0.8f;
        *spd = 1.15f;
        break;
    case 51:
        *kb = 0.9f;
        *spd = 0.9f;
        *dmg = 1.05f;
        *crt = 2;
        break;
    default:
        if (pre >= TR_PREFIX_ID_COUNT)
            return 0;
        break;
    }
    return 1;
}

static int try_prefix_mults(const tr_tick_item_t *it, int32_t pre,
                            float *dmg, float *kb, float *spd, float *size,
                            float *sht, float *mcst, int32_t *crt)
{
    /* Item.cs 1488-1500. */
    if (!prefix_mults(pre, dmg, kb, spd, size, sht, mcst, crt))
        return 0;
    if (*dmg != 1.f && cs_round_mul(it->damage, *dmg) == it->damage)
        return 0;
    if (*spd != 1.f && cs_round_mul(it->use_animation, *spd) == it->use_animation)
        return 0;
    if (*mcst != 1.f && cs_round_mul(it->mana, *mcst) == it->mana)
        return 0;
    if (*kb != 1.f && it->knock_back == 0.f)
        return 0;
    return 1;
}

static int can_roll_prefix(const tr_tick_item_t *it, int32_t pre)
{
    int cats;

    /* PrefixLoader.CanRoll PrefixLoader.cs 84. ItemLoader.AllowPrefix is
     * true with no mods. */
    if (pre < 1)
        return 0;
    if (pre >= TR_PREFIX_ID_COUNT)
        return 0;
    cats = prefix_categories(it);
    if ((cats & CAT_MELEE) && id_in_list(k_pre_swords, K_PRE_SWORDS_N, pre))
        return 1;
    if ((cats & CAT_RANGED) && id_in_list(k_pre_guns, K_PRE_GUNS_N, pre))
        return 1;
    if ((cats & CAT_MAGIC) && id_in_list(k_pre_magic, K_PRE_MAGIC_N, pre))
        return 1;
    if ((cats & CAT_ANY) && id_in_list(k_pre_spears, K_PRE_SPEARS_N, pre))
        return 1;
    if ((cats & CAT_ACC) && id_in_list(k_pre_acc, K_PRE_ACC_N, pre))
        return 1;
    if (id_in_sorted(k_set_legendary2, K_SET_LEGENDARY2_N, it->type)
        && pre == TR_PREFIX_LEGENDARY2)
        return 1;
    return 0;
}

static int roll_a_prefix(tr_tick_sim_t *sim, tr_rng_stream_t *rng,
                         const tr_tick_item_t *it, int32_t *rolled,
                         int just_check)
{
    int32_t ids[TR_PREFIX_POOL_CAP];
    int32_t n = 0;
    int cats;
    int32_t i;
    double num;
    double total;

    /* PrefixLoader.Roll PrefixLoader.cs 109. ItemLoader.ChoosePrefix is
     * -1 with no mods and draws nothing. */
    cats = prefix_categories(it);
    if (cats == 0)
        return 0;
    if (just_check)
        return 1;
    if (cats & CAT_MELEE) {
        if (!add_pool(ids, &n, TR_PREFIX_POOL_CAP, k_pre_swords, K_PRE_SWORDS_N))
            return -1;
    }
    if (cats & CAT_RANGED) {
        if (!add_pool(ids, &n, TR_PREFIX_POOL_CAP, k_pre_guns, K_PRE_GUNS_N))
            return -1;
    }
    if (cats & CAT_MAGIC) {
        if (!add_pool(ids, &n, TR_PREFIX_POOL_CAP, k_pre_magic, K_PRE_MAGIC_N))
            return -1;
    }
    if (cats & CAT_ANY) {
        if (!add_pool(ids, &n, TR_PREFIX_POOL_CAP, k_pre_spears, K_PRE_SPEARS_N))
            return -1;
    }
    if (cats & CAT_ACC) {
        if (!add_pool(ids, &n, TR_PREFIX_POOL_CAP, k_pre_acc, K_PRE_ACC_N))
            return -1;
    }
    if (id_in_sorted(k_set_legendary2, K_SET_LEGENDARY2_N, it->type)) {
        if (!add_unique(ids, &n, TR_PREFIX_POOL_CAP, TR_PREFIX_LEGENDARY2))
            return -1;
    }
    if (n <= 0)
        return 0;
    /* WeightedRandom.Get PrefixLoader.cs 145. All weights 1.0.
     * ItemLoader.AllowPrefix is true, so the first Get wins. */
    (void)sim;
    for (i = 0; i < TR_PREFIX_ROLL_TRIES; i++) {
        total = (double)n;
        num = tr_rng_next_double(rng, 148u);
        num *= total;
        {
            int32_t k;
            int32_t pick = 0;

            for (k = 0; k < n; k++) {
                if (num > 1.0) {
                    num -= 1.0;
                    continue;
                }
                pick = ids[k];
                break;
            }
            *rolled = pick;
            return 1;
        }
    }
    return 0;
}

static void undo_anim(tr_tick_item_t *it)
{
    /* Item.UndoItemAnimationCompensations Item.TML.cs 294. */
    it->use_animation -= it->current_use_animation_compensation;
    it->current_use_animation_compensation = 0;
}

static void apply_anim(tr_tick_item_t *it)
{
    /* Item.ApplyItemAnimationCompensationsToVanillaItems Item.TML.cs 273.
     * useTurnOnAnimationStart is schema-skipped. */
    it->current_use_animation_compensation = 0;
    if (it->type >= 0 && it->type < TR_ITEM_DEFAULTS_COUNT
        && it->auto_reuse && !it->no_melee) {
        it->use_animation -= 1;
        it->current_use_animation_compensation -= 1;
    }
}

int tr_item_prefix(tr_tick_sim_t *sim, tr_tick_item_t *it, int32_t prefix_we_want)
{
    tr_rng_stream_t *rng;
    int32_t rolled;
    float dmg;
    float kb;
    float spd;
    float size;
    float sht;
    float mcst;
    int32_t crt;
    int flag;
    int loops;
    float num;
    int32_t base_rare;
    int rc;

    /* Item.Prefix Item.cs 1013. */
    if (!sim || !it)
        return TR_TICK_ERR_ARG;
    if (prefix_we_want == 0)
        return TR_TICK_OK;
    if (prefix_we_want < -3 || prefix_we_want >= TR_PREFIX_ID_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.Prefix prefixWeWant=%d Item.cs 1013",
                                (int)prefix_we_want);
    if (!can_have_prefixes(it))
        return TR_TICK_OK;
    if (prefix_we_want > 0 && !can_roll_prefix(it, prefix_we_want))
        return TR_TICK_OK;
    if (prefix_we_want > 0) {
        if (!try_prefix_mults(it, prefix_we_want, &dmg, &kb, &spd, &size,
                              &sht, &mcst, &crt))
            return TR_TICK_OK;
    }
    if (prefix_we_want == -1 && it->max_stack > 1)
        return TR_TICK_OK;

    rng = sim->world.world_gen_gen ? &sim->gen_rand : &sim->main_rand;
    rolled = prefix_we_want;
    dmg = 1.f;
    kb = 1.f;
    spd = 1.f;
    size = 1.f;
    sht = 1.f;
    mcst = 1.f;
    crt = 0;
    flag = 1;
    loops = 0;
    while (flag) {
        flag = 0;
        loops++;
        if (loops > 256)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Item.Prefix retry overflow Item.cs 1046");
        /* ItemLoader.PrefixChance is null with no mods. Item.cs 1052. */
        if (rolled == -1 && tr_rng_next_max(rng, 4, 1052u) == 0)
            return TR_TICK_OK;
        if (prefix_we_want < -1)
            rolled = -1;
        if (prefix_we_want == -3) {
            rc = roll_a_prefix(sim, rng, it, &rolled, 1);
            if (rc < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented PrefixLoader.Roll pool Item.cs 1060");
            return TR_TICK_OK;
        }
        if (rolled == -1 || rolled == -2 || rolled == -3) {
            rc = roll_a_prefix(sim, rng, it, &rolled, 0);
            if (rc < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented PrefixLoader.Roll pool Item.cs 1062");
            if (rc == 0)
                return TR_TICK_OK;
        }
        if (prefix_we_want == -3)
            return TR_TICK_OK;
        if (prefix_we_want == -1) {
            if (reduced_natural_chance(rolled)
                && tr_rng_next_max(rng, 3, 1070u) != 0)
                return TR_TICK_OK;
        }
        if (!try_prefix_mults(it, rolled, &dmg, &kb, &spd, &size, &sht,
                              &mcst, &crt)) {
            flag = 1;
            rolled = -1;
        }
        if (prefix_we_want == -2 && rolled == 0) {
            rolled = -1;
            flag = 1;
        }
    }

    undo_anim(it);
    it->damage = cs_round_mul(it->damage, dmg);
    it->use_animation = cs_round_mul(it->use_animation, spd);
    it->use_time = cs_round_mul(it->use_time, spd);
    it->reuse_delay = cs_round_mul(it->reuse_delay, spd);
    it->mana = cs_round_mul(it->mana, mcst);
    it->knock_back *= kb;
    it->scale *= size;
    it->shoot_speed *= sht;
    it->crit += crt;
    if (rolled >= TR_PREFIX_ID_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented PrefixLoader.GetPrefix %d Item.cs 1098",
                                (int)rolled);
    apply_anim(it);

    num = 1.f * dmg * (2.f - spd) * (2.f - mcst) * size * kb * sht
        * (1.f + (float)crt * 0.02f);
    if (rolled == 62 || rolled == 69 || rolled == 73 || rolled == 77)
        num *= 1.05f;
    if (rolled == 63 || rolled == 70 || rolled == 74 || rolled == 78
        || rolled == 67)
        num *= 1.1f;
    if (rolled == 64 || rolled == 71 || rolled == 75 || rolled == 79
        || rolled == 66)
        num *= 1.15f;
    if (rolled == 65 || rolled == 72 || rolled == 76 || rolled == 80
        || rolled == 68)
        num *= 1.2f;

    base_rare = it->rare;
    if ((double)num >= 1.2)
        it->rare += 2;
    else if ((double)num >= 1.05)
        it->rare += 1;
    else if ((double)num <= 0.8)
        it->rare -= 2;
    else if ((double)num <= 0.95)
        it->rare -= 1;
    if (base_rare >= TR_ITEM_RARITY_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RarityLoader.GetPrefixedRarity Item.cs 1132");
    if (it->rare > TR_ITEM_RARITY_PURPLE)
        it->rare = TR_ITEM_RARITY_PURPLE;
    if (it->rare > -11) {
        if (it->rare < -1)
            it->rare = -1;
        if (it->rare > TR_ITEM_RARITY_COUNT - 1)
            it->rare = TR_ITEM_RARITY_COUNT - 1;
    }
    num *= num;
    it->value = tr_f32_to_i32((float)it->value * num);
    it->prefix = rolled;
    return TR_TICK_OK;
}
