#include "terraria/worldgen_buried_chest.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"

enum {
    SITE_BC_DESERT = 32100,
    SITE_BC_ICE = 32101,
    SITE_BC_ICE_EXTRACT = 32102,
    SITE_BC_ICE_SNOW = 32103,
    SITE_BC_PRE_SKIP = 32110,
    SITE_BC_PRE_ROLL = 32111,
    SITE_BC_PRE_REDUCED = 32112,
    SITE_BC_TENTH_PRE = 32113,
    SITE_BC_SHADOW = 32120,
    SITE_BC_SURF_MAIN = 32130,
    SITE_BC_SURF_832 = 32131,
    SITE_BC_SURF_EXTRA = 32132,
    SITE_BC_UG_MAIN = 32140,
    SITE_BC_UG_EXTRA = 32141,
    SITE_BC_CAV_MAIN = 32150,
    SITE_BC_CAV_EXTRA = 32151,
    SITE_BC_HELL_MAIN = 32160,
    SITE_BC_HELL_EXTRA = 32161,
    SITE_BC_TYPE21 = 32170,
    SITE_BC_TYPE467 = 32171,
    SITE_BC_GOOD_HEART = 32180,
    TR_BC_PRE_CAP = 128,
    TR_BC_WALL_SANDSTONE = 187,
    TR_BC_WALL_HARDENED_SAND = 216,
    TR_BC_TILE_SNOW = 147,
    TR_BC_TILE_ICE = 161,
    TR_BC_TILE_THIN_ICE = 162,
    TR_PREFIX_LEGENDARY2 = 84
};

/* PrefixLegacy item sets and vanilla prefix arrays. WorldGen.cs loot
 * calls Item.Prefix(-1); PrefixLegacy.cs and ItemID.Sets.CanGetPrefixes. */
static const int32_t k_no_prefix[] = {
    267, 562, 563, 564, 565, 566, 567, 568, 569, 570, 571, 572,
    573, 574, 576, 1307, 1596, 1597, 1598, 1599, 1600, 1601, 1602, 1603,
    1604, 1605, 1606, 1607, 1608, 1609, 1610, 1963, 1964, 1965, 2742, 3044,
    3235, 3236, 3237, 3370, 3371, 3796, 3869, 4077, 4078, 4079, 4080, 4081,
    4082, 4237, 4356, 4357, 4358, 4421, 4606, 4979, 4985, 4990, 4991, 4992,
    5006, 5014, 5015, 5016, 5017, 5018, 5019, 5020, 5021, 5022, 5023, 5024,
    5025, 5026, 5027, 5028, 5029, 5030, 5031, 5032, 5033, 5034, 5035, 5036,
    5037, 5038, 5039, 5040, 5044, 5112, 5362
};
enum { K_NO_PREFIX_N = 91 };

static const int32_t k_boomerangs[] = {
    55, 119, 191, 284, 561, 670, 1122, 1324, 1513, 1569, 1571, 1825,
    1918, 3030, 3054, 3262, 3278, 3279, 3280, 3281, 3282, 3283, 3284, 3285,
    3286, 3287, 3288, 3289, 3290, 3291, 3292, 3315, 3316, 3317, 3543, 4760,
    4764, 4818, 5294, 5298
};
enum { K_BOOMERANGS_N = 40 };

static const int32_t k_legendary2_items[] = { 3389 };
enum { K_LEGENDARY2_ITEMS_N = 1 };

static const int32_t k_magic[] = {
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
enum { K_MAGIC_N = 113 };

static const int32_t k_guns[] = {
    39, 44, 95, 96, 98, 99, 120, 164, 197, 219, 266, 281,
    434, 435, 436, 481, 506, 533, 534, 578, 655, 658, 661, 679,
    682, 725, 758, 759, 760, 796, 800, 905, 923, 964, 986, 1156,
    1187, 1194, 1201, 1229, 1254, 1255, 1258, 1265, 1319, 1553, 1782, 1784,
    1835, 1870, 1910, 1929, 1946, 2223, 2269, 2270, 2515, 2624, 2747, 2796,
    2797, 2888, 3007, 3008, 3019, 3029, 3052, 3107, 3210, 3350, 3475, 3480,
    3486, 3492, 3498, 3504, 3510, 3516, 3540, 3546, 3788, 3821, 3854, 3859,
    3930, 4058, 4060, 4381, 4703, 4953, 5117, 5282
};
enum { K_GUNS_N = 92 };

static const int32_t k_spears[] = {
    160, 162, 163, 220, 274, 277, 280, 383, 384, 385, 386, 387,
    388, 389, 390, 406, 537, 550, 579, 756, 801, 802, 1186, 1189,
    1190, 1193, 1196, 1197, 1200, 1203, 1204, 1228, 1231, 1232, 1259, 1262,
    1297, 1314, 1325, 1947, 2331, 2332, 2342, 2424, 2611, 2773, 2774, 2778,
    2779, 2783, 2784, 2798, 3012, 3098, 3368, 3463, 3464, 3473, 3835, 3836,
    3858, 4061, 4144, 4272, 4788, 4789, 4790, 5011, 5012
};
enum { K_SPEARS_N = 69 };

static const int32_t k_swords[] = {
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
enum { K_SWORDS_N = 204 };

static const int32_t k_pre_swords[] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 36, 37, 38, 53, 54,
    55, 39, 40, 56, 41, 57, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 59, 60, 61, 81
};
enum { K_PRE_SWORDS_N = 40 };

static const int32_t k_pre_spears[] = {
    36, 37, 38, 53, 54, 55, 39, 40, 56, 41, 57, 59, 60, 61
};
enum { K_PRE_SPEARS_N = 14 };

static const int32_t k_pre_guns[] = {
    16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 58, 36, 37, 38, 53, 54, 55, 39, 40,
    56, 41, 57, 42, 44, 45, 46, 47, 48, 49, 50, 51, 59, 60, 61, 82
};
enum { K_PRE_GUNS_N = 35 };

static const int32_t k_pre_magic[] = {
    26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 52, 36, 37, 38, 53, 54, 55, 39, 40,
    56, 41, 57, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 59, 60, 61, 83
};
enum { K_PRE_MAGIC_N = 36 };

static const int32_t k_pre_acc[] = {
    62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80
};
enum { K_PRE_ACC_N = 19 };

static const int32_t k_reduced[] = {
    7, 8, 9, 10, 11, 22, 23, 24, 29, 30, 31, 39, 40, 56, 41, 47, 48, 49
};
enum { K_REDUCED_N = 18 };

static const int32_t k_anchor_invalid[] = { 127, 138, 664, 665, 484 };
enum { K_ANCHOR_INVALID_N = 5 };

typedef struct {
    int32_t type;
    int32_t stack;
    int32_t prefix;
    int32_t damage;
    int32_t use_animation;
    int32_t mana;
    int32_t max_stack;
    int32_t ammo;
    float knock_back;
    uint8_t accessory;
    uint8_t vanity;
    uint8_t allow_reforge_stack;
} tr_bc_item_t;

typedef struct {
    int flag;
    int flag2;
    int flag3;
    int flag4;
    int flag5;
    int flag6;
    int flag7;
    int flag8;
    int flag9;
    int flag10;
    int flag11;
    int32_t num7;
    int32_t num9;
    int32_t contain;
    uint16_t chest_tile_type;
} tr_bc_ctx_t;

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static float f32_from_bits(uint32_t bits)
{
    float v;

    memcpy(&v, &bits, sizeof(v));
    return v;
}

static int32_t cs_round_mul(int32_t value, float mul)
{
    float prod;
    double d;

    prod = (float)value * mul;
    d = nearbyint((double)prod);
    return tr_f64_to_i32(d);
}

static int id_in_sorted(const int32_t *a, int32_t n, int32_t v)
{
    int32_t lo;
    int32_t hi;

    lo = 0;
    hi = n;
    while (lo < hi) {
        int32_t mid;

        mid = lo + (hi - lo) / 2;
        if (a[mid] < v)
            lo = cs_add(mid, 1);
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

static int require_sim(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int require_workspace(const tr_worldgen_buried_chest_workspace_t *ws)
{
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    uint32_t bits;

    bits = w->state[id].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static uint8_t slope_at(const tr_world_t *w, size_t id)
{
    return (uint8_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int top_slope_at(const tr_world_t *w, size_t id)
{
    uint8_t s;

    s = slope_at(w, id);
    return s == 1 || s == 2;
}

static void set_slope(tr_world_t *w, size_t id, uint8_t slope)
{
    uint32_t bits;

    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= ((uint32_t)slope << TR_STATE_SLOPE_SHIFT) & TR_STATE_SLOPE_MASK;
    w->state[id].bits = bits;
}

static int block_type_at(const tr_world_t *w, size_t id)
{
    uint8_t s;

    if ((w->state[id].bits & TR_STATE_HALF_BLOCK) != 0)
        return 1;
    s = slope_at(w, id);
    if (s > 0)
        return (int)s + 1;
    return 0;
}

static int liquid_type_at(const tr_world_t *w, size_t id)
{
    return (int)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
}

static int shimmer_at(const tr_world_t *w, size_t id)
{
    return liquid_type_at(w, id) == TR_LIQUID_SHIMMER;
}

void tr_worldgen_buried_chest_workspace_clear(
    tr_worldgen_buried_chest_workspace_t *ws)
{
    int32_t i;

    if (ws == NULL)
        return;
    for (i = 0; i < TR_WG_CHEST_CAP; i++) {
        int32_t j;

        ws->chests[i].occupied = 0;
        ws->chests[i].x = 0;
        ws->chests[i].y = 0;
        for (j = 0; j < TR_WG_CHEST_ITEMS; j++) {
            ws->chests[i].item[j].type = 0;
            ws->chests[i].item[j].stack = 0;
            ws->chests[i].item[j].prefix = 0;
        }
    }
}

int tr_worldgen_find_empty_chest(
    const tr_worldgen_buried_chest_workspace_t *ws, int32_t x, int32_t y,
    int32_t *index)
{
    int32_t i;
    int32_t num;

    if (index == NULL)
        return TR_WG_ERR_INVAL;
    *index = -1;
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    num = -1;
    for (i = 0; i < TR_WG_CHEST_CAP; i++) {
        if (ws->chests[i].occupied) {
            if (ws->chests[i].x == x && ws->chests[i].y == y) {
                *index = -1;
                return TR_WG_OK;
            }
        } else if (num == -1) {
            num = i;
        }
    }
    *index = num;
    return TR_WG_OK;
}

int tr_worldgen_create_chest(tr_worldgen_buried_chest_workspace_t *ws,
                             int32_t x, int32_t y, int32_t id, int32_t *index)
{
    int32_t num;
    int32_t i;
    int rc;

    if (index == NULL)
        return TR_WG_ERR_INVAL;
    *index = -1;
    rc = require_workspace(ws);
    if (rc != TR_WG_OK)
        return rc;
    num = id;
    if (num == -1) {
        rc = tr_worldgen_find_empty_chest(ws, x, y, &num);
        if (rc != TR_WG_OK)
            return rc;
        if (num == -1) {
            *index = -1;
            return TR_WG_OK;
        }
    }
    if (num < 0 || num >= TR_WG_CHEST_CAP)
        return TR_WG_ERR_RANGE;
    ws->chests[num].occupied = 1;
    ws->chests[num].x = x;
    ws->chests[num].y = y;
    for (i = 0; i < TR_WG_CHEST_ITEMS; i++) {
        ws->chests[num].item[i].type = 0;
        ws->chests[num].item[i].stack = 0;
        ws->chests[num].item[i].prefix = 0;
    }
    *index = num;
    return TR_WG_OK;
}

int tr_worldgen_near_other_chests(const tr_worldgen_sim_t *sim, int32_t x,
                                  int32_t y, int *near)
{
    const tr_world_t *w;
    int32_t i;
    int rc;

    if (near == NULL)
        return TR_WG_ERR_INVAL;
    *near = 0;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    for (i = cs_sub(x, 25); i < cs_add(x, 25); i = cs_add(i, 1)) {
        int32_t j;

        for (j = cs_sub(y, 8); j < cs_add(y, 8); j = cs_add(j, 1)) {
            size_t id;

            if (!tr_worldgen_tile_in_array(w, i, j))
                continue;
            id = tr_tile_id(w, i, j);
            if (active_at(w, id)
                && tr_tile_sets_basic_chest((int32_t)w->tile_type[id])) {
                *near = 1;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}

static int liquid_place_chest(const tr_world_t *w, size_t id)
{
    uint8_t amount;
    int ltype;

    amount = w->liquid[id].amount;
    ltype = liquid_type_at(w, id);
    if (amount > 0) {
        if (ltype == 1)
            return 0;
        return 1;
    }
    if (ltype == 1)
        return 1;
    return 1;
}

static int is_valid_tile_anchor(int32_t type)
{
    return !id_in_list(k_anchor_invalid, K_ANCHOR_INVALID_N, type);
}

static int anchor_bottom_ok(const tr_worldgen_sim_t *sim, int32_t ax,
                            int32_t ay)
{
    const tr_world_t *w;
    size_t id;
    int32_t type;
    int flag5;
    int solid;
    int solid_top;
    int no_attach;
    int bt;

    w = sim->world;
    if (tile_id_at(w, ax, ay, &id) != TR_WG_OK)
        return 0;
    flag5 = 0;
    if (nactive_at(w, id)) {
        type = (int32_t)w->tile_type[id];
        solid = tr_worldgen_tile_solid(sim, type);
        if (solid < 0)
            return 0;
        solid_top = tr_worldgen_tbl_solid_top(type);
        no_attach = tr_tile_sets_main_tile_no_attach(type);
        bt = block_type_at(w, id);
        if (solid && !solid_top && !no_attach && bt == 0)
            flag5 = is_valid_tile_anchor(type);
        if (!flag5
            && ((solid && solid_top) || tr_tile_sets_platforms(type))) {
            if (tr_tile_sets_platforms(type)) {
                if ((w->state[id].bits & TR_STATE_HALF_BLOCK) == 0)
                    flag5 = 1;
            } else if (solid && solid_top) {
                flag5 = 1;
            }
        }
        if (!flag5 && solid && !solid_top) {
            if (bt == 4 || bt == 5)
                flag5 = is_valid_tile_anchor(type);
        }
    }
    return flag5;
}

static int chest_can_place(tr_worldgen_sim_t *sim,
                           tr_worldgen_buried_chest_workspace_t *ws, int32_t x,
                           int32_t y, uint16_t type, int32_t *empty_slot)
{
    const tr_world_t *w;
    int32_t tl_x;
    int32_t tl_y;
    int32_t max_x;
    int32_t max_y;
    int32_t i;
    int32_t empty;
    int rc;

    *empty_slot = -1;
    if (type != (uint16_t)TR_TILE_CONTAINERS
        && type != (uint16_t)TR_TILE_CONTAINERS2)
        return TR_WG_ERR_UNIMPLEMENTED;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    tl_x = x;
    tl_y = cs_sub(y, 1);
    if (tl_x < 0 || cs_add(tl_x, 2) >= max_x || tl_y < 0
        || cs_add(tl_y, 2) >= max_y)
        return TR_WG_OK;
    if (tl_x < 5 || cs_add(tl_x, 2) > cs_sub(max_x, 5) || tl_y < 5
        || cs_add(tl_y, 2) > cs_sub(max_y, 5))
        return TR_WG_OK;
    for (i = 0; i < 2; i++) {
        int32_t j;

        for (j = 0; j < 2; j++) {
            size_t id;
            int32_t tx;
            int32_t ty;
            int32_t t;

            tx = cs_add(tl_x, i);
            ty = cs_add(tl_y, j);
            rc = tile_id_at(w, tx, ty, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!liquid_place_chest(w, id))
                return TR_WG_OK;
            if (active_at(w, id)) {
                t = (int32_t)w->tile_type[id];
                /* TileObject.CanPlace 300: cut (except 484/654) and
                 * BreakableWhenPlacing are replaceable. TileObject.Place
                 * 70-71 KillTile those cells. */
                if ((tr_tile_sets_main_tile_cut(t) && t != 484 && t != 654)
                    || tr_tile_sets_breakable_when_placing(t))
                    continue;
                return TR_WG_OK;
            }
        }
    }
    if (!anchor_bottom_ok(sim, tl_x, cs_add(tl_y, 2)))
        return TR_WG_OK;
    if (!anchor_bottom_ok(sim, cs_add(tl_x, 1), cs_add(tl_y, 2)))
        return TR_WG_OK;
    rc = tr_worldgen_find_empty_chest(ws, x, y, &empty);
    if (rc != TR_WG_OK)
        return rc;
    if (empty == -1)
        return TR_WG_OK;
    *empty_slot = empty;
    return TR_WG_OK;
}

static int chest_place_tiles(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                             int32_t style)
{
    int32_t k;
    int32_t l;
    int16_t base_x;

    base_x = tr_i32_to_i16(cs_mul(36, style));
    for (k = 0; k < 2; k++) {
        int16_t fy;

        fy = 0;
        for (l = 0; l < 2; l++) {
            size_t id;
            int32_t tx;
            int32_t ty;
            int rc;

            tx = cs_add(x, k);
            ty = cs_add(cs_sub(y, 1), l);
            rc = tile_id_at(w, tx, ty, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!active_at(w, id)) {
                w->state[id].bits |= TR_STATE_ACTIVE;
                w->state[id].frame_x =
                    tr_i32_to_i16(cs_add((int32_t)base_x, cs_mul(k, 18)));
                w->state[id].frame_y = fy;
                w->tile_type[id] = type;
            }
            fy = tr_i32_to_i16(cs_add((int32_t)fy, 18));
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_place_chest(tr_worldgen_sim_t *sim,
                            tr_worldgen_buried_chest_workspace_t *ws,
                            int32_t x, int32_t y, uint16_t type, int not_near,
                            int32_t style, int32_t *index)
{
    const tr_world_t *w;
    size_t id0;
    size_t id1;
    int32_t empty;
    int near;
    int flag;
    int rc;

    if (index == NULL)
        return TR_WG_ERR_INVAL;
    *index = -1;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_workspace(ws);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rc = tile_id_at(w, x, cs_add(y, 1), &id0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, cs_add(x, 1), cs_add(y, 1), &id1);
    if (rc != TR_WG_OK)
        return rc;
    if (tr_tile_sets_boulders((int32_t)w->tile_type[id0])
        || tr_tile_sets_boulders((int32_t)w->tile_type[id1]))
        return TR_WG_OK;
    empty = -1;
    rc = chest_can_place(sim, ws, x, y, type, &empty);
    if (rc != TR_WG_OK)
        return rc;
    if (empty < 0)
        return TR_WG_OK;
    flag = 1;
    if (not_near) {
        rc = tr_worldgen_near_other_chests(sim, cs_sub(x, 1), cs_sub(y, 1),
                                           &near);
        if (rc != TR_WG_OK)
            return rc;
        if (near)
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    {
        int32_t i;
        int32_t j;

        /* TileObject.Place 67-76: KillTile cut/breakable except type 484. */
        for (i = 0; i < 2; i++) {
            for (j = 0; j < 2; j++) {
                int32_t tx;
                int32_t ty;
                size_t id;
                int32_t t;

                tx = cs_add(x, i);
                ty = cs_add(cs_sub(y, 1), j);
                rc = tile_id_at(w, tx, ty, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (!active_at(w, id))
                    continue;
                t = (int32_t)w->tile_type[id];
                if (t == 484)
                    continue;
                if (!tr_tile_sets_main_tile_cut(t)
                    && !tr_tile_sets_breakable_when_placing(t))
                    continue;
                rc = tr_worldgen_kill_tile_basic(sim, tx, ty);
                if (rc < 0) {
                    return rc;
                }
            }
        }
    }
    rc = chest_place_tiles(sim->world, x, y, type, style);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_create_chest(ws, x, cs_sub(y, 1), -1, index);
    return rc;
}

static int can_get_prefixes(int32_t type)
{
    if (type <= 0 || type >= TR_ITEM_DEFAULTS_COUNT)
        return 0;
    return !id_in_sorted(k_no_prefix, K_NO_PREFIX_N, type);
}

static int item_set_defaults(tr_bc_item_t *it, int32_t type)
{
    uint32_t kb;

    if (type < 0 || type >= TR_ITEM_DEFAULTS_COUNT) {
        return TR_WG_ERR_UNIMPLEMENTED;
    }
    memset(it, 0, sizeof(*it));
    it->type = type;
    it->stack = 1;
    it->damage = tr_item_defaults_damage((uint32_t)type);
    it->use_animation = tr_item_defaults_use_animation((uint32_t)type);
    it->mana = tr_item_defaults_mana((uint32_t)type);
    it->max_stack = tr_item_defaults_max_stack((uint32_t)type);
    it->ammo = tr_item_defaults_ammo((uint32_t)type);
    kb = tr_item_defaults_knock_back_bits((uint32_t)type);
    it->knock_back = f32_from_bits(kb);
    it->accessory = tr_item_defaults_accessory((uint32_t)type) ? 1u : 0u;
    it->vanity = tr_item_defaults_vanity((uint32_t)type) ? 1u : 0u;
    it->allow_reforge_stack =
        tr_item_defaults_allow_reforge_for_stackable_item((uint32_t)type)
            ? 1u
            : 0u;
    return TR_WG_OK;
}

static int can_have_prefixes(const tr_bc_item_t *it)
{
    if (it->type == 0)
        return 0;
    if (!can_get_prefixes(it->type))
        return 0;
    if (it->max_stack != 1 && !it->allow_reforge_stack)
        return 0;
    if (it->ammo != 0)
        return 0;
    if (it->damage > 0)
        return 1;
    if (it->accessory && !it->vanity && can_get_prefixes(it->type))
        return 1;
    return 0;
}

static int prefix_mults(int32_t pre, float *dmg, float *kb, float *spd,
                        float *size, float *sht, float *mcst, int32_t *crt)
{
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
        break;
    }
    return 1;
}

static int prefix_stats_ok(const tr_bc_item_t *it, int32_t pre)
{
    float dmg;
    float kb;
    float spd;
    float size;
    float sht;
    float mcst;
    int32_t crt;

    if (!prefix_mults(pre, &dmg, &kb, &spd, &size, &sht, &mcst, &crt))
        return 0;
    if (dmg != 1.f && cs_round_mul(it->damage, dmg) == it->damage)
        return 0;
    if (spd != 1.f && cs_round_mul(it->use_animation, spd) == it->use_animation)
        return 0;
    if (mcst != 1.f && cs_round_mul(it->mana, mcst) == it->mana)
        return 0;
    if (kb != 1.f && it->knock_back == 0.f)
        return 0;
    return 1;
}

static int add_unique_pre(int32_t *ids, int32_t *n, int32_t v)
{
    int32_t i;

    for (i = 0; i < *n; i++) {
        if (ids[i] == v)
            return 0;
    }
    if (*n >= TR_BC_PRE_CAP)
        return 0;
    ids[*n] = v;
    *n = cs_add(*n, 1);
    return 1;
}

static int add_pre_list(int32_t *ids, int32_t *n, const int32_t *src, int32_t sn)
{
    int32_t i;

    for (i = 0; i < sn; i++)
        add_unique_pre(ids, n, src[i]);
    return 1;
}

static int roll_prefix(tr_worldgen_sim_t *sim, const tr_bc_item_t *it,
                       int32_t *out_pre)
{
    int32_t ids[TR_BC_PRE_CAP];
    int32_t n;
    int32_t cats;
    int32_t i;
    double num;
    double total;

    *out_pre = 0;
    n = 0;
    cats = 0;
    if (id_in_sorted(k_swords, K_SWORDS_N, it->type)) {
        add_pre_list(ids, &n, k_pre_swords, K_PRE_SWORDS_N);
        cats = 1;
    }
    if (id_in_sorted(k_guns, K_GUNS_N, it->type)) {
        add_pre_list(ids, &n, k_pre_guns, K_PRE_GUNS_N);
        cats = 1;
    }
    if (id_in_sorted(k_magic, K_MAGIC_N, it->type)) {
        add_pre_list(ids, &n, k_pre_magic, K_PRE_MAGIC_N);
        cats = 1;
    }
    if (id_in_sorted(k_spears, K_SPEARS_N, it->type)
        || id_in_sorted(k_boomerangs, K_BOOMERANGS_N, it->type)
        || id_in_sorted(k_legendary2_items, K_LEGENDARY2_ITEMS_N, it->type)
        || cats != 0) {
        add_pre_list(ids, &n, k_pre_spears, K_PRE_SPEARS_N);
        cats = 1;
    }
    if (it->accessory && !it->vanity && can_get_prefixes(it->type)) {
        add_pre_list(ids, &n, k_pre_acc, K_PRE_ACC_N);
        cats = 1;
    }
    if (cats == 0 || n == 0)
        return 0;
    if (id_in_sorted(k_legendary2_items, K_LEGENDARY2_ITEMS_N, it->type))
        add_unique_pre(ids, &n, TR_PREFIX_LEGENDARY2);
    total = (double)n;
    for (i = 0; i < 50; i++) {
        int32_t pre;

        num = tr_rng_next_double(&sim->gen_rand, SITE_BC_PRE_ROLL);
        num *= total;
        pre = 0;
        {
            int32_t k;

            for (k = 0; k < n; k++) {
                if (num > 1.0) {
                    num -= 1.0;
                    continue;
                }
                pre = ids[k];
                break;
            }
        }
        *out_pre = pre;
        return 1;
    }
    return 0;
}

static int item_prefix_m1(tr_worldgen_sim_t *sim, tr_bc_item_t *it)
{
    int32_t rolled;
    int flag;

    if (!can_have_prefixes(it))
        return TR_WG_OK;
    if (it->max_stack > 1)
        return TR_WG_OK;
    rolled = -1;
    flag = 1;
    while (flag) {
        flag = 0;
        if (rolled == -1
            && tr_rng_next_max(&sim->gen_rand, 4, SITE_BC_PRE_SKIP) == 0)
            return TR_WG_OK;
        if (rolled == -1) {
            int32_t pre;

            if (!roll_prefix(sim, it, &pre))
                return TR_WG_OK;
            rolled = pre;
        }
        if (id_in_list(k_reduced, K_REDUCED_N, rolled)
            && tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_PRE_REDUCED) != 0)
            return TR_WG_OK;
        if (!prefix_stats_ok(it, rolled)) {
            flag = 1;
            rolled = -1;
        }
    }
    it->prefix = rolled;
    return TR_WG_OK;
}

static int chest_put(tr_worldgen_chest_slot_t *ch, int32_t *num10, int32_t type,
                     int32_t stack, int32_t prefix)
{
    int32_t i;

    if (*num10 < 0 || *num10 >= TR_WG_CHEST_ITEMS)
        return TR_WG_ERR_OVERFLOW;
    i = *num10;
    ch->item[i].type = type;
    ch->item[i].stack = stack;
    ch->item[i].prefix = prefix;
    *num10 = cs_add(i, 1);
    return TR_WG_OK;
}

static int chest_add_plain(tr_worldgen_chest_slot_t *ch, int32_t *num10,
                           int32_t type)
{
    tr_bc_item_t it;
    int rc;

    rc = item_set_defaults(&it, type);
    if (rc != TR_WG_OK)
        return rc;
    return chest_put(ch, num10, it.type, it.stack, 0);
}

static int chest_add_stack(tr_worldgen_chest_slot_t *ch, int32_t *num10,
                           int32_t type, int32_t stack)
{
    tr_bc_item_t it;
    int rc;

    rc = item_set_defaults(&it, type);
    if (rc != TR_WG_OK)
        return rc;
    it.stack = stack;
    return chest_put(ch, num10, it.type, it.stack, 0);
}

static int chest_add_prefixed(tr_worldgen_sim_t *sim,
                              tr_worldgen_chest_slot_t *ch, int32_t *num10,
                              int32_t type)
{
    tr_bc_item_t it;
    int rc;

    rc = item_set_defaults(&it, type);
    if (rc != TR_WG_OK)
        return rc;
    rc = item_prefix_m1(sim, &it);
    if (rc != TR_WG_OK)
        return rc;
    return chest_put(ch, num10, it.type, it.stack, it.prefix);
}

static int rng_eq0(tr_worldgen_sim_t *sim, int32_t maxv, uint32_t site)
{
    return tr_rng_next_max(&sim->gen_rand, maxv, site) == 0;
}

/* WorldGen.cs 25977-25979, 26055+: getGoodWorldGen may replace contain with 52. */
static void maybe_good_heart(tr_worldgen_sim_t *sim, int32_t *contain)
{
    int32_t num = 15;

    if (sim->identity.tenth_anniversary)
        num *= 3;
    if (sim->identity.for_the_worthy && rng_eq0(sim, num, SITE_BC_GOOD_HEART))
        *contain = 52;
}

static int fill_surface(tr_worldgen_sim_t *sim, tr_worldgen_chest_slot_t *ch,
                        tr_bc_ctx_t *cx, int32_t *num10)
{
    int rc;

    if (cx->contain > 0) {
        rc = chest_add_prefixed(sim, ch, num10, cx->contain);
        if (rc != TR_WG_OK)
            return rc;
        if (cx->contain == 848) {
            rc = chest_add_plain(ch, num10, 866);
            if (rc != TR_WG_OK)
                return rc;
        } else if (cx->contain == 832) {
            rc = chest_add_plain(ch, num10, 933);
            if (rc != TR_WG_OK)
                return rc;
            if (rng_eq0(sim, 6, SITE_BC_SURF_832)) {
                int32_t n11;

                n11 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_SURF_832);
                if (n11 == 0)
                    n11 = 4429;
                else if (n11 == 1)
                    n11 = 4427;
                rc = chest_add_plain(ch, num10, n11);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        /* WorldGen.cs 26196-26198. */
        if (sim->identity.tenth_anniversary && cx->flag9) {
            rc = chest_add_plain(ch, num10, 848);
            if (rc != TR_WG_OK)
                return rc;
            rc = chest_add_plain(ch, num10, 866);
            if (rc != TR_WG_OK)
                return rc;
        }
    } else {
        int32_t n12;
        int32_t main_id;

        n12 = tr_rng_next_max(&sim->gen_rand, 10, SITE_BC_SURF_MAIN);
        main_id = 0;
        if (n12 == 0)
            main_id = 280;
        if (n12 == 1)
            main_id = 281;
        if (n12 == 2)
            main_id = 284;
        if (n12 == 3)
            main_id = 285;
        if (n12 == 4)
            main_id = 953;
        if (n12 == 5)
            main_id = 946;
        if (n12 == 6)
            main_id = 3068;
        if (n12 == 7)
            main_id = 3069;
        if (n12 == 8)
            main_id = 3084;
        if (n12 == 9)
            main_id = 4341;
        if (main_id != 0) {
            rc = chest_add_prefixed(sim, ch, num10, main_id);
            if (rc != TR_WG_OK)
                return rc;
        } else {
            *num10 = cs_add(*num10, 1);
        }
    }
    if (rng_eq0(sim, 6, SITE_BC_SURF_EXTRA)) {
        int32_t st;

        st = tr_rng_next_range(&sim->gen_rand, 40, 76, SITE_BC_SURF_EXTRA);
        rc = chest_add_stack(ch, num10, 282, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 6, SITE_BC_SURF_EXTRA)) {
        int32_t st;

        st = tr_rng_next_range(&sim->gen_rand, 150, 301, SITE_BC_SURF_EXTRA);
        rc = chest_add_stack(ch, num10, 279, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 6, SITE_BC_SURF_EXTRA)) {
        int32_t st;

        st = 1;
        if (rng_eq0(sim, 5, SITE_BC_SURF_EXTRA))
            st = cs_add(st, tr_rng_next_max(&sim->gen_rand, 2,
                                            SITE_BC_SURF_EXTRA));
        if (rng_eq0(sim, 10, SITE_BC_SURF_EXTRA))
            st = cs_add(st, tr_rng_next_max(&sim->gen_rand, 3,
                                            SITE_BC_SURF_EXTRA));
        rc = chest_add_stack(ch, num10, 3093, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 6, SITE_BC_SURF_EXTRA)) {
        int32_t st;

        st = 1;
        if (rng_eq0(sim, 5, SITE_BC_SURF_EXTRA))
            st = cs_add(st, tr_rng_next_max(&sim->gen_rand, 2,
                                            SITE_BC_SURF_EXTRA));
        if (rng_eq0(sim, 10, SITE_BC_SURF_EXTRA))
            st = cs_add(st, tr_rng_next_max(&sim->gen_rand, 3,
                                            SITE_BC_SURF_EXTRA));
        rc = chest_add_stack(ch, num10, 4345, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 3, SITE_BC_SURF_EXTRA)) {
        rc = chest_add_stack(ch, num10, 168,
                             tr_rng_next_range(&sim->gen_rand, 3, 6,
                                               SITE_BC_SURF_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_SURF_EXTRA)) {
        int32_t n13;
        int32_t st;
        int32_t bar;

        n13 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_SURF_EXTRA);
        st = cs_add(tr_rng_next_max(&sim->gen_rand, 8, SITE_BC_SURF_EXTRA), 3);
        bar = 0;
        if (n13 == 0)
            bar = sim->copper_bar;
        if (n13 == 1)
            bar = sim->iron_bar;
        rc = chest_add_stack(ch, num10, bar, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_SURF_EXTRA)) {
        rc = chest_add_stack(ch, num10, 965,
                             tr_rng_next_range(&sim->gen_rand, 50, 101,
                                               SITE_BC_SURF_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_SURF_EXTRA) != 0) {
        int32_t n14;
        int32_t st;
        int32_t ammo;

        n14 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_SURF_EXTRA);
        st = cs_add(tr_rng_next_max(&sim->gen_rand, 26, SITE_BC_SURF_EXTRA), 25);
        ammo = 0;
        if (n14 == 0)
            ammo = 40;
        if (n14 == 1)
            ammo = 42;
        rc = chest_add_stack(ch, num10, ammo, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_SURF_EXTRA)) {
        rc = chest_add_stack(
            ch, num10, 28,
            cs_add(tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_SURF_EXTRA), 3));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_SURF_EXTRA) != 0) {
        rc = chest_add_stack(ch, num10, 2350,
                             tr_rng_next_range(&sim->gen_rand, 3, 6,
                                               SITE_BC_SURF_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_SURF_EXTRA) > 0) {
        int32_t n15;
        int32_t st;
        int32_t pot;

        n15 = tr_rng_next_max(&sim->gen_rand, 6, SITE_BC_SURF_EXTRA);
        st = tr_rng_next_range(&sim->gen_rand, 1, 3, SITE_BC_SURF_EXTRA);
        pot = 0;
        if (n15 == 0)
            pot = 292;
        if (n15 == 1)
            pot = 298;
        if (n15 == 2)
            pot = 299;
        if (n15 == 3)
            pot = 290;
        if (n15 == 4)
            pot = 2322;
        if (n15 == 5)
            pot = 2325;
        rc = chest_add_stack(ch, num10, pot, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_SURF_EXTRA)) {
        int32_t n16;
        int32_t st;
        int32_t t;

        n16 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_SURF_EXTRA);
        st = cs_add(tr_rng_next_max(&sim->gen_rand, 11, SITE_BC_SURF_EXTRA), 10);
        t = 0;
        if (n16 == 0)
            t = 8;
        if (n16 == 1)
            t = 31;
        rc = chest_add_stack(ch, num10, t, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_SURF_EXTRA)) {
        rc = chest_add_stack(ch, num10, 72,
                             tr_rng_next_range(&sim->gen_rand, 10, 30,
                                               SITE_BC_SURF_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_SURF_EXTRA)) {
        rc = chest_add_stack(ch, num10, 9,
                             tr_rng_next_range(&sim->gen_rand, 50, 100,
                                               SITE_BC_SURF_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int fill_underground(tr_worldgen_sim_t *sim, tr_worldgen_chest_slot_t *ch,
                            tr_bc_ctx_t *cx, int32_t *num10)
{
    int rc;

    if (cx->contain > 0) {
        if (cx->contain == 832) {
            rc = chest_add_plain(ch, num10, 933);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = chest_add_prefixed(sim, ch, num10, cx->contain);
        if (rc != TR_WG_OK)
            return rc;
        if (cx->flag4) {
            if (rng_eq0(sim, 2, SITE_BC_UG_EXTRA)) {
                rc = chest_add_plain(ch, num10, 4425);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (rng_eq0(sim, 2, SITE_BC_UG_EXTRA)) {
                rc = chest_add_plain(ch, num10, 4460);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        if (cx->flag10 && rng_eq0(sim, 40, SITE_BC_UG_EXTRA)) {
            rc = chest_add_plain(ch, num10, 4978);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (cx->flag5 && rng_eq0(sim, 10, SITE_BC_UG_EXTRA)) {
            int32_t n17;

            n17 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_UG_EXTRA);
            if (n17 == 0)
                n17 = 4429;
            else if (n17 == 1)
                n17 = 4427;
            rc = chest_add_plain(ch, num10, n17);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (cx->flag8
            && (!sim->generated_shadow_key
                || rng_eq0(sim, 3, SITE_BC_SHADOW))) {
            sim->generated_shadow_key = true;
            rc = chest_add_plain(ch, num10, 329);
            if (rc != TR_WG_OK)
                return rc;
        }
    } else {
        int32_t sw;

        sw = tr_rng_next_max(&sim->gen_rand, 6, SITE_BC_UG_MAIN);
        switch (sw) {
        case 0:
            rc = chest_add_prefixed(sim, ch, num10, 49);
            break;
        case 1:
            rc = chest_add_prefixed(sim, ch, num10, 50);
            break;
        case 2:
            rc = chest_add_prefixed(sim, ch, num10, 53);
            break;
        case 3:
            rc = chest_add_prefixed(sim, ch, num10, 54);
            break;
        case 4:
            rc = chest_add_prefixed(sim, ch, num10, 5011);
            break;
        default:
            rc = chest_add_prefixed(sim, ch, num10, 975);
            break;
        }
        if (rc != TR_WG_OK)
            return rc;
        if (rng_eq0(sim, 20, SITE_BC_UG_MAIN)) {
            rc = chest_add_prefixed(sim, ch, num10, 997);
            if (rc != TR_WG_OK)
                return rc;
        } else if (rng_eq0(sim, 20, SITE_BC_UG_MAIN)) {
            rc = chest_add_prefixed(sim, ch, num10, 930);
            if (rc != TR_WG_OK)
                return rc;
            rc = chest_add_stack(
                ch, num10, 931,
                cs_add(tr_rng_next_max(&sim->gen_rand, 26, SITE_BC_UG_MAIN),
                       25));
            if (rc != TR_WG_OK)
                return rc;
        }
        if (cx->flag6 && rng_eq0(sim, 2, SITE_BC_UG_EXTRA)) {
            rc = chest_add_plain(ch, num10, 4450);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (cx->flag6 && rng_eq0(sim, 3, SITE_BC_UG_EXTRA)) {
            rc = chest_add_plain(ch, num10, 4779);
            if (rc != TR_WG_OK)
                return rc;
            rc = chest_add_plain(ch, num10, 4780);
            if (rc != TR_WG_OK)
                return rc;
            rc = chest_add_plain(ch, num10, 4781);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    if (cx->flag2) {
        if (rng_eq0(sim, 3, SITE_BC_UG_EXTRA)) {
            rc = chest_add_stack(ch, num10, 4423,
                                 tr_rng_next_range(&sim->gen_rand, 10, 20,
                                                   SITE_BC_UG_EXTRA));
            if (rc != TR_WG_OK)
                return rc;
        }
    } else if (rng_eq0(sim, 3, SITE_BC_UG_EXTRA)) {
        rc = chest_add_stack(ch, num10, 166,
                             tr_rng_next_range(&sim->gen_rand, 10, 20,
                                               SITE_BC_UG_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 5, SITE_BC_UG_EXTRA)) {
        rc = chest_add_plain(ch, num10, 52);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 3, SITE_BC_UG_EXTRA)) {
        rc = chest_add_stack(ch, num10, 965,
                             tr_rng_next_range(&sim->gen_rand, 50, 101,
                                               SITE_BC_UG_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_UG_EXTRA)) {
        int32_t n18;
        int32_t st;
        int32_t bar;

        n18 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_UG_EXTRA);
        st = cs_add(tr_rng_next_max(&sim->gen_rand, 10, SITE_BC_UG_EXTRA), 5);
        bar = 0;
        if (n18 == 0)
            bar = sim->iron_bar;
        if (n18 == 1)
            bar = sim->silver_bar;
        rc = chest_add_stack(ch, num10, bar, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_UG_EXTRA)) {
        int32_t n19;
        int32_t st;
        int32_t ammo;

        n19 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_UG_EXTRA);
        st = cs_add(tr_rng_next_max(&sim->gen_rand, 25, SITE_BC_UG_EXTRA), 25);
        ammo = 0;
        if (n19 == 0)
            ammo = 40;
        if (n19 == 1)
            ammo = 42;
        rc = chest_add_stack(ch, num10, ammo, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_UG_EXTRA)) {
        rc = chest_add_stack(
            ch, num10, 28,
            cs_add(tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_UG_EXTRA), 3));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_UG_EXTRA) > 0) {
        int32_t n20;
        int32_t st;
        int32_t pot;

        n20 = tr_rng_next_max(&sim->gen_rand, 9, SITE_BC_UG_EXTRA);
        st = tr_rng_next_range(&sim->gen_rand, 1, 3, SITE_BC_UG_EXTRA);
        pot = 0;
        if (n20 == 0)
            pot = 289;
        if (n20 == 1)
            pot = 298;
        if (n20 == 2)
            pot = 299;
        if (n20 == 3)
            pot = 290;
        if (n20 == 4)
            pot = 303;
        if (n20 == 5)
            pot = 291;
        if (n20 == 6)
            pot = 304;
        if (n20 == 7)
            pot = 2322;
        if (n20 == 8)
            pot = 2329;
        rc = chest_add_stack(ch, num10, pot, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_UG_EXTRA) != 0) {
        rc = chest_add_stack(ch, num10, 2350,
                             tr_rng_next_range(&sim->gen_rand, 2, 5,
                                               SITE_BC_UG_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_UG_EXTRA)) {
        int32_t st;
        int32_t t;

        st = cs_add(tr_rng_next_max(&sim->gen_rand, 11, SITE_BC_UG_EXTRA), 10);
        t = (cx->num9 == 11) ? 974 : 8;
        rc = chest_add_stack(ch, num10, t, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_UG_EXTRA)) {
        rc = chest_add_stack(ch, num10, 72,
                             tr_rng_next_range(&sim->gen_rand, 50, 90,
                                               SITE_BC_UG_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int fill_cavern(tr_worldgen_sim_t *sim, tr_worldgen_chest_slot_t *ch,
                       tr_bc_ctx_t *cx, int32_t *num10)
{
    int rc;

    if (cx->contain > 0) {
        rc = chest_add_prefixed(sim, ch, num10, cx->contain);
        if (rc != TR_WG_OK)
            return rc;
        if (cx->flag && rng_eq0(sim, 5, SITE_BC_CAV_EXTRA)) {
            rc = chest_add_plain(ch, num10, 3199);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (cx->flag2) {
            if (rng_eq0(sim, 7, SITE_BC_CAV_EXTRA)) {
                rc = chest_add_plain(ch, num10, 4346);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (rng_eq0(sim, 15, SITE_BC_CAV_EXTRA)) {
                rc = chest_add_plain(ch, num10, 4066);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        if (cx->flag3 && rng_eq0(sim, 6, SITE_BC_CAV_EXTRA)) {
            rc = chest_add_plain(ch, num10, 3360);
            if (rc != TR_WG_OK)
                return rc;
            rc = chest_add_plain(ch, num10, 3361);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (cx->flag3 && rng_eq0(sim, 10, SITE_BC_CAV_EXTRA)) {
            rc = chest_add_plain(ch, num10, 4426);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (cx->flag4) {
            if (rng_eq0(sim, 2, SITE_BC_CAV_EXTRA)) {
                rc = chest_add_plain(ch, num10, 4425);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (rng_eq0(sim, 2, SITE_BC_CAV_EXTRA)) {
                rc = chest_add_plain(ch, num10, 4460);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        if (cx->flag8
            && (!sim->generated_shadow_key
                || rng_eq0(sim, 3, SITE_BC_SHADOW))) {
            sim->generated_shadow_key = true;
            rc = chest_add_plain(ch, num10, 329);
            if (rc != TR_WG_OK)
                return rc;
        }
    } else {
        int32_t n21;
        int flag14;

        n21 = tr_rng_next_max(&sim->gen_rand, 7, SITE_BC_CAV_MAIN);
        flag14 = cx->num7 > sim->lava_line;
        /* WorldGen.cs 26668-26670: tenthAnniversaryWorldGen uses Next(15). */
        if (rng_eq0(sim, sim->identity.tenth_anniversary ? 15 : 20,
                    SITE_BC_CAV_MAIN)
            && flag14) {
            rc = chest_add_prefixed(sim, ch, num10, 906);
            if (rc != TR_WG_OK)
                return rc;
        } else if (rng_eq0(sim, 15, SITE_BC_CAV_MAIN)) {
            rc = chest_add_prefixed(sim, ch, num10, 997);
            if (rc != TR_WG_OK)
                return rc;
        } else {
            if (n21 == 0) {
                rc = chest_add_prefixed(sim, ch, num10, 49);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (n21 == 1) {
                rc = chest_add_prefixed(sim, ch, num10, 50);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (n21 == 2) {
                rc = chest_add_prefixed(sim, ch, num10, 53);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (n21 == 3) {
                rc = chest_add_prefixed(sim, ch, num10, 54);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (n21 == 4) {
                rc = chest_add_prefixed(sim, ch, num10, 5011);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (n21 == 5) {
                rc = chest_add_prefixed(sim, ch, num10, 975);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (n21 == 6) {
                rc = chest_add_prefixed(sim, ch, num10, 930);
                if (rc != TR_WG_OK)
                    return rc;
                rc = chest_add_stack(
                    ch, num10, 931,
                    cs_add(tr_rng_next_max(&sim->gen_rand, 26,
                                           SITE_BC_CAV_MAIN),
                           25));
                if (rc != TR_WG_OK)
                    return rc;
            } else {
                *num10 = cs_add(*num10, 1);
            }
        }
        if (cx->flag6) {
            if (rng_eq0(sim, 2, SITE_BC_CAV_EXTRA)) {
                rc = chest_add_plain(ch, num10, 4450);
                if (rc != TR_WG_OK)
                    return rc;
            } else {
                rc = chest_add_plain(ch, num10, 4779);
                if (rc != TR_WG_OK)
                    return rc;
                rc = chest_add_plain(ch, num10, 4780);
                if (rc != TR_WG_OK)
                    return rc;
                rc = chest_add_plain(ch, num10, 4781);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    if (rng_eq0(sim, 5, SITE_BC_CAV_EXTRA)) {
        rc = chest_add_plain(ch, num10, 43);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 3, SITE_BC_CAV_EXTRA)) {
        rc = chest_add_plain(ch, num10, 167);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 4, SITE_BC_CAV_EXTRA)) {
        rc = chest_add_stack(
            ch, num10, 51,
            cs_add(tr_rng_next_max(&sim->gen_rand, 26, SITE_BC_CAV_EXTRA), 25));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_CAV_EXTRA)) {
        int32_t n22;
        int32_t st;
        int32_t bar;

        n22 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_CAV_EXTRA);
        st = cs_add(tr_rng_next_max(&sim->gen_rand, 8, SITE_BC_CAV_EXTRA), 3);
        bar = 0;
        if (n22 == 0)
            bar = sim->gold_bar;
        if (n22 == 1)
            bar = sim->silver_bar;
        rc = chest_add_stack(ch, num10, bar, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_CAV_EXTRA)) {
        int32_t n23;
        int32_t st;
        int32_t ammo;

        n23 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_CAV_EXTRA);
        st = cs_add(tr_rng_next_max(&sim->gen_rand, 26, SITE_BC_CAV_EXTRA), 25);
        ammo = 0;
        if (n23 == 0)
            ammo = 41;
        if (n23 == 1)
            ammo = 279;
        rc = chest_add_stack(ch, num10, ammo, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_CAV_EXTRA)) {
        rc = chest_add_stack(
            ch, num10, 188,
            cs_add(tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_CAV_EXTRA), 3));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_CAV_EXTRA) > 0) {
        int32_t n24;
        int32_t st;
        int32_t pot;

        n24 = tr_rng_next_max(&sim->gen_rand, 6, SITE_BC_CAV_EXTRA);
        st = tr_rng_next_range(&sim->gen_rand, 1, 3, SITE_BC_CAV_EXTRA);
        pot = 0;
        if (n24 == 0)
            pot = 296;
        if (n24 == 1)
            pot = 295;
        if (n24 == 2)
            pot = 299;
        if (n24 == 3)
            pot = 302;
        if (n24 == 4)
            pot = 303;
        if (n24 == 5)
            pot = 305;
        rc = chest_add_stack(ch, num10, pot, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_CAV_EXTRA) > 1) {
        int32_t n25;
        int32_t st;
        int32_t pot;

        n25 = tr_rng_next_max(&sim->gen_rand, 6, SITE_BC_CAV_EXTRA);
        st = tr_rng_next_range(&sim->gen_rand, 1, 3, SITE_BC_CAV_EXTRA);
        pot = 0;
        if (n25 == 0)
            pot = 301;
        if (n25 == 1)
            pot = 297;
        if (n25 == 2)
            pot = 304;
        if (n25 == 3)
            pot = 2329;
        if (n25 == 4)
            pot = 2351;
        if (n25 == 5)
            pot = 2326;
        rc = chest_add_stack(ch, num10, pot, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_CAV_EXTRA)) {
        rc = chest_add_stack(ch, num10, 2350,
                             tr_rng_next_range(&sim->gen_rand, 2, 5,
                                               SITE_BC_CAV_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_CAV_EXTRA)) {
        int32_t n26;
        int32_t st;
        int32_t t;

        n26 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_CAV_EXTRA);
        st = cs_add(tr_rng_next_max(&sim->gen_rand, 15, SITE_BC_CAV_EXTRA), 15);
        t = 0;
        if (n26 == 0)
            t = (cx->num9 == 11) ? 974 : 8;
        if (n26 == 1)
            t = 282;
        rc = chest_add_stack(ch, num10, t, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_CAV_EXTRA)) {
        rc = chest_add_stack(ch, num10, 73,
                             tr_rng_next_range(&sim->gen_rand, 1, 3,
                                               SITE_BC_CAV_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int fill_hell(tr_worldgen_sim_t *sim, tr_worldgen_chest_slot_t *ch,
                     tr_bc_ctx_t *cx, int32_t *num10)
{
    int rc;

    if (cx->contain > 0) {
        rc = chest_add_prefixed(sim, ch, num10, cx->contain);
        if (rc != TR_WG_OK)
            return rc;
        if (cx->flag7 && rng_eq0(sim, 5, SITE_BC_HELL_EXTRA)) {
            rc = chest_add_plain(ch, num10, 5010);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (cx->flag7 && rng_eq0(sim, 10, SITE_BC_HELL_EXTRA)) {
            rc = chest_add_plain(ch, num10, 4443);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (cx->flag7 && rng_eq0(sim, 10, SITE_BC_HELL_EXTRA)) {
            rc = chest_add_plain(ch, num10, 4737);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (cx->flag7 && rng_eq0(sim, 10, SITE_BC_HELL_EXTRA)) {
            rc = chest_add_plain(ch, num10, 4551);
            if (rc != TR_WG_OK)
                return rc;
        }
    } else {
        int32_t n27;

        n27 = tr_rng_next_max(&sim->gen_rand, 4, SITE_BC_HELL_MAIN);
        if (n27 == 0) {
            rc = chest_add_prefixed(sim, ch, num10, 49);
            if (rc != TR_WG_OK)
                return rc;
        } else if (n27 == 1) {
            rc = chest_add_prefixed(sim, ch, num10, 50);
            if (rc != TR_WG_OK)
                return rc;
        } else if (n27 == 2) {
            rc = chest_add_prefixed(sim, ch, num10, 53);
            if (rc != TR_WG_OK)
                return rc;
        } else if (n27 == 3) {
            rc = chest_add_prefixed(sim, ch, num10, 54);
            if (rc != TR_WG_OK)
                return rc;
        } else {
            *num10 = cs_add(*num10, 1);
        }
    }
    if (rng_eq0(sim, 3, SITE_BC_HELL_EXTRA)) {
        rc = chest_add_plain(ch, num10, 167);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_HELL_EXTRA)) {
        int32_t n28;
        int32_t st;
        int32_t t;

        n28 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_HELL_EXTRA);
        st = cs_add(tr_rng_next_max(&sim->gen_rand, 15, SITE_BC_HELL_EXTRA), 15);
        t = 0;
        if (n28 == 0)
            t = 117;
        if (n28 == 1)
            t = sim->gold_bar;
        rc = chest_add_stack(ch, num10, t, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_HELL_EXTRA)) {
        int32_t n29;
        int32_t st;
        int32_t t;

        n29 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_HELL_EXTRA);
        st = cs_add(tr_rng_next_max(&sim->gen_rand, 25, SITE_BC_HELL_EXTRA), 50);
        t = 0;
        if (n29 == 0)
            t = 265;
        if (n29 == 1)
            t = (sim->saved_silver == 168) ? 4915 : 278;
        rc = chest_add_stack(ch, num10, t, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_HELL_EXTRA)) {
        rc = chest_add_stack(
            ch, num10, 227,
            cs_add(tr_rng_next_max(&sim->gen_rand, 6, SITE_BC_HELL_EXTRA), 15));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->gen_rand, 4, SITE_BC_HELL_EXTRA) > 0) {
        int32_t n30;
        int32_t st;
        int32_t pot;

        n30 = tr_rng_next_max(&sim->gen_rand, 8, SITE_BC_HELL_EXTRA);
        st = tr_rng_next_range(&sim->gen_rand, 1, 3, SITE_BC_HELL_EXTRA);
        pot = 0;
        if (n30 == 0)
            pot = 296;
        if (n30 == 1)
            pot = 295;
        if (n30 == 2)
            pot = 293;
        if (n30 == 3)
            pot = 288;
        if (n30 == 4)
            pot = 294;
        if (n30 == 5)
            pot = 297;
        if (n30 == 6)
            pot = 304;
        if (n30 == 7)
            pot = 2323;
        rc = chest_add_stack(ch, num10, pot, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->gen_rand, 3, SITE_BC_HELL_EXTRA) > 0) {
        int32_t n31;
        int32_t st;
        int32_t pot;

        n31 = tr_rng_next_max(&sim->gen_rand, 8, SITE_BC_HELL_EXTRA);
        st = tr_rng_next_range(&sim->gen_rand, 1, 3, SITE_BC_HELL_EXTRA);
        pot = 0;
        if (n31 == 0)
            pot = 305;
        if (n31 == 1)
            pot = 301;
        if (n31 == 2)
            pot = 302;
        if (n31 == 3)
            pot = 288;
        if (n31 == 4)
            pot = 300;
        if (n31 == 5)
            pot = 2351;
        if (n31 == 6)
            pot = 2348;
        if (n31 == 7)
            pot = 2345;
        rc = chest_add_stack(ch, num10, pot, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 3, SITE_BC_HELL_EXTRA)) {
        int32_t st;
        int32_t t;

        st = tr_rng_next_range(&sim->gen_rand, 1, 3, SITE_BC_HELL_EXTRA);
        t = rng_eq0(sim, 2, SITE_BC_HELL_EXTRA) ? 2350 : 4870;
        rc = chest_add_stack(ch, num10, t, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_HELL_EXTRA)) {
        int32_t n32;
        int32_t st;
        int32_t t;

        n32 = tr_rng_next_max(&sim->gen_rand, 2, SITE_BC_HELL_EXTRA);
        st = cs_add(tr_rng_next_max(&sim->gen_rand, 15, SITE_BC_HELL_EXTRA), 15);
        t = 0;
        if (n32 == 0)
            t = 8;
        if (n32 == 1)
            t = 282;
        rc = chest_add_stack(ch, num10, t, st);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (rng_eq0(sim, 2, SITE_BC_HELL_EXTRA)) {
        rc = chest_add_stack(ch, num10, 73,
                             tr_rng_next_range(&sim->gen_rand, 2, 5,
                                               SITE_BC_HELL_EXTRA));
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int fill_type21_extras(tr_worldgen_sim_t *sim, const tr_world_t *w,
                              int32_t i, int32_t k, tr_worldgen_chest_slot_t *ch,
                              tr_bc_ctx_t *cx, int32_t *num10)
{
    int rc;
    size_t id;

    if (*num10 <= 0)
        return TR_WG_OK;
    if (cx->num9 == 10 && rng_eq0(sim, 4, SITE_BC_TYPE21)) {
        rc = chest_add_plain(ch, num10, 2204);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (cx->num9 == 11 && rng_eq0(sim, 7, SITE_BC_TYPE21)) {
        rc = chest_add_plain(ch, num10, 2198);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (cx->flag10 && rng_eq0(sim, 3, SITE_BC_TYPE21)) {
        rc = chest_add_plain(ch, num10, 2197);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (cx->flag10) {
        int32_t n33;
        int32_t t;

        n33 = tr_rng_next_max(&sim->gen_rand, 6, SITE_BC_TYPE21);
        t = 0;
        if (n33 == 0)
            t = 5258;
        if (n33 == 1)
            t = 5226;
        if (n33 == 2)
            t = 5254;
        if (n33 == 3)
            t = 5238;
        if (n33 == 4)
            t = 5255;
        if (n33 == 5)
            t = 5388;
        rc = chest_add_plain(ch, num10, t);
        if (rc != TR_WG_OK)
            return rc;
        rc = chest_add_stack(ch, num10, 751,
                             tr_rng_next_range(&sim->gen_rand, 50, 101,
                                               SITE_BC_TYPE21));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (cx->num9 == 16) {
        rc = chest_add_plain(ch, num10, 2195);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = tile_id_at(w, i, k, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[id])
        && rng_eq0(sim, 8, SITE_BC_TYPE21)) {
        rc = chest_add_plain(ch, num10, 2192);
        if (rc != TR_WG_OK)
            return rc;
    }
    if ((cx->num9 == 23 || cx->num9 == 24 || cx->num9 == 25 || cx->num9 == 26
         || cx->num9 == 27)
        && rng_eq0(sim, 2, SITE_BC_TYPE21)) {
        rc = chest_add_plain(ch, num10, 5234);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (cx->num9 == 16) {
        if (rng_eq0(sim, 5, SITE_BC_TYPE21)) {
            rc = chest_add_plain(ch, num10, 2767);
            if (rc != TR_WG_OK)
                return rc;
        } else {
            rc = chest_add_stack(ch, num10, 2766,
                                 tr_rng_next_range(&sim->gen_rand, 3, 8,
                                                   SITE_BC_TYPE21));
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}

static int fill_type467_extras(tr_worldgen_sim_t *sim,
                               tr_worldgen_chest_slot_t *ch, tr_bc_ctx_t *cx,
                               int32_t *num10)
{
    int rc;

    if (*num10 <= 0)
        return TR_WG_OK;
    if (cx->flag10 && rng_eq0(sim, 3, SITE_BC_TYPE467)) {
        rc = chest_add_plain(ch, num10, 2197);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (cx->flag10) {
        int32_t n34;
        int32_t t;

        n34 = tr_rng_next_max(&sim->gen_rand, 5, SITE_BC_TYPE467);
        t = 0;
        if (n34 == 0)
            t = 5258;
        if (n34 == 1)
            t = 5226;
        if (n34 == 2)
            t = 5254;
        if (n34 == 3)
            t = 5238;
        if (n34 == 4)
            t = 5255;
        rc = chest_add_plain(ch, num10, t);
        if (rc != TR_WG_OK)
            return rc;
        rc = chest_add_stack(ch, num10, 751,
                             tr_rng_next_range(&sim->gen_rand, 50, 101,
                                               SITE_BC_TYPE467));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (cx->num9 == 13 && rng_eq0(sim, 2, SITE_BC_TYPE467)) {
        rc = chest_add_plain(ch, num10, 5234);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int fill_chest_loot(tr_worldgen_sim_t *sim, const tr_world_t *w,
                           int32_t i, int32_t k, tr_worldgen_chest_slot_t *ch,
                           tr_bc_ctx_t *cx)
{
    int32_t num10;
    int flag13;
    int rc;

    num10 = 0;
    while (num10 == 0) {
        flag13 = (double)cx->num7 < sim->main_world_surface + 25.0;
        if ((cx->num9 == 0 && flag13) || cx->flag9) {
            rc = fill_surface(sim, ch, cx, &num10);
            if (rc != TR_WG_OK)
                return rc;
        } else if ((double)cx->num7 < sim->main_rock_layer) {
            rc = fill_underground(sim, ch, cx, &num10);
            if (rc != TR_WG_OK)
                return rc;
        } else if (cx->num7 < cs_sub(sim->identity.max_tiles_y, 250)) {
            rc = fill_cavern(sim, ch, cx, &num10);
            if (rc != TR_WG_OK)
                return rc;
        } else {
            rc = fill_hell(sim, ch, cx, &num10);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (num10 > 0 && cx->chest_tile_type == (uint16_t)TR_TILE_CONTAINERS) {
            rc = fill_type21_extras(sim, w, i, k, ch, cx, &num10);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (num10 > 0 && cx->chest_tile_type == (uint16_t)TR_TILE_CONTAINERS2) {
            rc = fill_type467_extras(sim, ch, cx, &num10);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (num10 == 0)
            return TR_WG_ERR_RANGE;
    }
    return TR_WG_OK;
}

static int is_underground_desert(const tr_worldgen_sim_t *sim, int32_t x,
                                 int32_t y)
{
    const tr_world_t *w;
    int32_t num;
    int32_t i;

    if ((double)y < sim->main_world_surface)
        return 0;
    if ((double)x < (double)sim->identity.max_tiles_x * 0.15
        || (double)x > (double)sim->identity.max_tiles_x * 0.85)
        return 0;
    w = sim->world;
    num = 15;
    for (i = cs_sub(x, num); i <= cs_add(x, num); i = cs_add(i, 1)) {
        int32_t j;

        for (j = cs_sub(y, num); j <= cs_add(y, num); j = cs_add(j, 1)) {
            size_t id;

            if (tile_id_at(w, i, j, &id) != TR_WG_OK)
                continue;
            if (w->wall_type[id] == (uint16_t)TR_BC_WALL_SANDSTONE
                || w->wall_type[id] == (uint16_t)TR_BC_WALL_HARDENED_SAND)
                return 1;
        }
    }
    return 0;
}

static int is_dungeon(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;

    if ((double)y < sim->main_world_surface)
        return 0;
    if (x < 0 || x > sim->identity.max_tiles_x)
        return 0;
    w = sim->world;
    if (tile_id_at(w, x, y, &id) != TR_WG_OK)
        return 0;
    return tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[id]) != 0;
}

static int pick_ice_contain(tr_worldgen_sim_t *sim, int32_t *contain)
{
    int32_t r;

    r = tr_rng_next_max(&sim->gen_rand, 6, SITE_BC_ICE);
    switch (r) {
    case 0:
        *contain = 670;
        break;
    case 1:
        *contain = 724;
        break;
    case 2:
        *contain = 950;
        break;
    case 3:
        *contain = 1319;
        break;
    case 4:
        *contain = 987;
        break;
    default:
        *contain = 1579;
        break;
    }
    if (rng_eq0(sim, 20, SITE_BC_ICE_EXTRACT))
        *contain = 997;
    if (rng_eq0(sim, 50, SITE_BC_ICE_SNOW))
        *contain = 669;
    return TR_WG_OK;
}

int tr_worldgen_add_buried_chest(tr_worldgen_sim_t *sim,
                                 tr_worldgen_buried_chest_workspace_t *ws,
                                 int32_t i, int32_t j, int32_t contain,
                                 int not_near, int32_t style, int try_slope,
                                 uint16_t chest_tile_type, int *placed)
{
    const tr_world_t *w;
    tr_world_t *mw;
    int32_t k;
    int rc;

    if (placed == NULL)
        return TR_WG_ERR_INVAL;
    *placed = 0;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_workspace(ws);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    mw = sim->world;
    if (chest_tile_type == 0)
        chest_tile_type = (uint16_t)TR_TILE_CONTAINERS;
    for (k = j; k < cs_sub(sim->identity.max_tiles_y, 10); k = cs_add(k, 1)) {
        size_t id_ik;
        int32_t num2;
        int32_t num3;
        int32_t num5;
        int32_t n;
        int solid;
        tr_bc_ctx_t cx;
        int32_t num8;

        rc = tile_id_at(w, i, k, &id_ik);
        if (rc != TR_WG_OK)
            return rc;
        if (shimmer_at(w, id_ik)) {
            *placed = 0;
            return TR_WG_OK;
        }
        num2 = -1;
        num3 = -1;
        if (try_slope && active_at(w, id_ik)) {
            int st;

            st = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[id_ik]);
            if (st < 0)
                return TR_WG_ERR_RANGE;
            if (st && !tr_worldgen_tbl_solid_top((int32_t)w->tile_type[id_ik])) {
                if (style == 17) {
                    int32_t num4;
                    int32_t l;

                    num4 = 30;
                    for (l = cs_sub(i, num4); l <= cs_add(i, num4);
                         l = cs_add(l, 1)) {
                        int32_t m;

                        for (m = cs_sub(k, num4); m <= cs_add(k, num4);
                             m = cs_add(m, 1)) {
                            size_t idlm;

                            if (!tr_worldgen_in_world_sim(sim, l, m, 5)) {
                                *placed = 0;
                                return TR_WG_OK;
                            }
                            rc = tile_id_at(w, l, m, &idlm);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (active_at(w, idlm)
                                && (w->tile_type[idlm]
                                        == (uint16_t)TR_TILE_CONTAINERS
                                    || w->tile_type[idlm]
                                           == (uint16_t)TR_TILE_CONTAINERS2)) {
                                *placed = 0;
                                return TR_WG_OK;
                            }
                        }
                    }
                }
                {
                    size_t id_l;

                    rc = tile_id_at(w, cs_sub(i, 1), k, &id_l);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (top_slope_at(w, id_l)) {
                        num2 = (int32_t)slope_at(w, id_l);
                        set_slope(mw, id_l, 0);
                    }
                }
                if (top_slope_at(w, id_ik)) {
                    num3 = (int32_t)slope_at(w, id_ik);
                    set_slope(mw, id_ik, 0);
                }
            }
        }
        num5 = 2;
        for (n = cs_sub(i, num5); n <= cs_add(i, num5); n = cs_add(n, 1)) {
            int32_t num6;

            for (num6 = cs_sub(k, num5); num6 <= cs_add(k, num5);
                 num6 = cs_add(num6, 1)) {
                size_t idn;
                int32_t t;

                rc = tile_id_at(w, n, num6, &idn);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, idn)) {
                    t = (int32_t)w->tile_type[idn];
                    if (tr_tile_sets_boulders(t) || t == TR_TILE_ALTAR
                        || t == TR_TILE_LIHZAHRD_ALTAR) {
                        *placed = 0;
                        return TR_WG_OK;
                    }
                }
            }
        }
        solid = tr_worldgen_solid_tile(sim, i, k, 0);
        if (solid < 0)
            return TR_WG_ERR_RANGE;
        if (!solid)
            continue;
        memset(&cx, 0, sizeof(cx));
        cx.contain = contain;
        cx.chest_tile_type = chest_tile_type;
        cx.num7 = k;
        cx.num9 = 0;
        if ((double)cx.num7 >= sim->main_world_surface + 25.0 || cx.contain > 0)
            cx.num9 = 1;
        if (style >= 0)
            cx.num9 = style;
        if ((cx.chest_tile_type == (uint16_t)TR_TILE_CONTAINERS2
             && cx.num9 == 10)
            || (cx.contain == 0
                && cx.num7 <= cs_sub(sim->identity.max_tiles_y, 205)
                && is_underground_desert(sim, i, k))) {
            int32_t hive;

            cx.flag2 = 1;
            cx.num9 = 10;
            cx.chest_tile_type = (uint16_t)TR_TILE_CONTAINERS2;
            hive = (cs_add(cs_mul(sim->desert_hive_high, 3),
                           cs_mul(sim->desert_hive_low, 4)))
                   / 7;
            if (cx.num7 <= hive) {
                static const int32_t hi[4] = { 4056, 4055, 4262, 4263 };

                cx.contain = hi[tr_rng_next_max(&sim->gen_rand, 4,
                                                SITE_BC_DESERT)];
            } else {
                static const int32_t lo[3] = { 4061, 4062, 4276 };

                cx.contain = lo[tr_rng_next_max(&sim->gen_rand, 3,
                                                SITE_BC_DESERT)];
            }
            maybe_good_heart(sim, &cx.contain);
        }
        if (cx.chest_tile_type == (uint16_t)TR_TILE_CONTAINERS
            && (cx.num9 == 11
                || (cx.contain == 0
                    && (double)cx.num7 >= sim->main_world_surface + 25.0
                    && cx.num7 <= cs_sub(sim->identity.max_tiles_y, 205)
                    && (w->tile_type[id_ik] == (uint16_t)TR_BC_TILE_SNOW
                        || w->tile_type[id_ik] == (uint16_t)TR_BC_TILE_ICE
                        || w->tile_type[id_ik]
                               == (uint16_t)TR_BC_TILE_THIN_ICE)))) {
            cx.flag = 1;
            cx.num9 = 11;
            rc = pick_ice_contain(sim, &cx.contain);
            if (rc != TR_WG_OK)
                return rc;
            maybe_good_heart(sim, &cx.contain);
        }
        if (cx.chest_tile_type == (uint16_t)TR_TILE_CONTAINERS
            && (style == 10 || cx.contain == 211 || cx.contain == 212
                || cx.contain == 213 || cx.contain == 753)) {
            cx.flag3 = 1;
            cx.num9 = 10;
            maybe_good_heart(sim, &cx.contain);
        }
        if (cx.chest_tile_type == (uint16_t)TR_TILE_CONTAINERS
            && cx.num7 > cs_sub(sim->identity.max_tiles_y, 205)
            && cx.contain == 0) {
            if (sim->hell_chest < 0
                || sim->hell_chest >= sim->hell_chest_item_count
                || sim->hell_chest_item_count <= 0)
                return TR_WG_ERR_RANGE;
            cx.flag7 = 1;
            cx.contain = sim->hell_chest_item[sim->hell_chest];
            cx.num9 = 4;
            cx.flag11 = 1;
            maybe_good_heart(sim, &cx.contain);
        }
        if (cx.chest_tile_type == (uint16_t)TR_TILE_CONTAINERS && cx.num9 == 17) {
            cx.flag4 = 1;
            maybe_good_heart(sim, &cx.contain);
        }
        if (cx.chest_tile_type == (uint16_t)TR_TILE_CONTAINERS && cx.num9 == 12) {
            cx.flag5 = 1;
            maybe_good_heart(sim, &cx.contain);
        }
        if (cx.chest_tile_type == (uint16_t)TR_TILE_CONTAINERS && cx.num9 == 32) {
            cx.flag6 = 1;
            maybe_good_heart(sim, &cx.contain);
        }
        if (cx.chest_tile_type == (uint16_t)TR_TILE_CONTAINERS && cx.num9 != 0
            && is_dungeon(sim, i, k))
            cx.flag8 = 1;
        if (cx.chest_tile_type == (uint16_t)TR_TILE_CONTAINERS && cx.num9 != 0
            && (cx.contain == 848 || cx.contain == 857 || cx.contain == 934))
            cx.flag9 = 1;
        if (cx.chest_tile_type == (uint16_t)TR_TILE_CONTAINERS
            && (cx.num9 == 13 || cx.contain == 159 || cx.contain == 65
                || cx.contain == 158 || cx.contain == 2219))
            cx.flag10 = 1;
        rc = tr_worldgen_place_chest(sim, ws, cs_sub(i, 1), cs_sub(cx.num7, 1),
                                     cx.chest_tile_type, not_near, cx.num9,
                                     &num8);
        if (rc != TR_WG_OK) {
            return rc;
        }
        if (num8 >= 0) {
            if (cx.flag11) {
                sim->hell_chest = cs_add(sim->hell_chest, 1);
                if (sim->hell_chest >= sim->hell_chest_item_count)
                    sim->hell_chest = 0;
            }
            rc = fill_chest_loot(sim, w, i, k, &ws->chests[num8], &cx);
            if (rc != TR_WG_OK) {
                return rc;
            }
            *placed = 1;
            return TR_WG_OK;
        }
        if (try_slope) {
            if (num2 > -1) {
                size_t id_l;

                rc = tile_id_at(w, cs_sub(i, 1), k, &id_l);
                if (rc != TR_WG_OK)
                    return rc;
                set_slope(mw, id_l, (uint8_t)num2);
            }
            if (num3 > -1)
                set_slope(mw, id_ik, (uint8_t)num3);
        }
        *placed = 0;
        return TR_WG_OK;
    }
    *placed = 0;
    return TR_WG_OK;
}

int tr_worldgen_add_buried_chest_point(
    tr_worldgen_sim_t *sim, tr_worldgen_buried_chest_workspace_t *ws,
    int32_t x, int32_t y, int32_t contain, int not_near, int32_t style,
    int *placed)
{
    return tr_worldgen_add_buried_chest(sim, ws, x, y, contain, not_near, style,
                                        0, 0, placed);
}

int tr_worldgen_dungeon_special_chest_count(const tr_worldgen_sim_t *sim,
                                            int32_t *count)
{
    int rc;

    if (count == NULL)
        return TR_WG_ERR_INVAL;
    *count = 0;
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    /* WorldGen.cs 23017-23019: drunk places six special chests. */
    *count = sim->identity.drunk ? 6 : TR_DUNGEON_SPECIAL_CHESTS;
    return TR_WG_OK;
}

int tr_worldgen_dungeon_special_chest_spec(
    const tr_worldgen_sim_t *sim, int32_t index,
    tr_worldgen_dungeon_chest_spec_t *out)
{
    int rc;

    if (out == NULL)
        return TR_WG_ERR_INVAL;
    memset(out, 0, sizeof(*out));
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (index < 0)
        return TR_WG_ERR_RANGE;
    if (index >= TR_DUNGEON_SPECIAL_CHESTS && !(sim->identity.drunk && index == 5))
        return TR_WG_ERR_RANGE;
    out->chest_tile_type = (uint16_t)TR_TILE_CONTAINERS;
    out->style = 0;
    out->contain = 0;
    switch (index) {
    case 0:
        out->style = 23;
        out->contain = 1156;
        break;
    case 1:
        if (!sim->crimson) {
            out->style = 24;
            out->contain = 1571;
        } else {
            out->style = 25;
            out->contain = 1569;
        }
        break;
    case 5:
        /* WorldGen.cs 23047-23055: drunk extra chest is the other unique. */
        if (sim->crimson) {
            out->style = 24;
            out->contain = 1571;
        } else {
            out->style = 25;
            out->contain = 1569;
        }
        break;
    case 2:
        out->style = 26;
        out->contain = 1260;
        break;
    case 3:
        out->style = 27;
        out->contain = 1572;
        break;
    case 4:
        out->chest_tile_type = (uint16_t)TR_TILE_CONTAINERS2;
        out->style = 13;
        out->contain = 4607;
        break;
    default:
        return TR_WG_ERR_RANGE;
    }
    return TR_WG_OK;
}

int tr_worldgen_dungeon_room_chest_spec(const tr_worldgen_sim_t *sim,
                                        int32_t *num92, double chest_y,
                                        int32_t *contain, int32_t *style)
{
    int32_t n;
    int rc;

    if (num92 == NULL || contain == NULL || style == NULL)
        return TR_WG_ERR_INVAL;
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    n = *num92;
    if (n == 1)
        n = cs_add(n, 1);
    *style = 2;
    *contain = 0;
    switch (n) {
    case 2:
        *contain = 155;
        break;
    case 3:
        *contain = 156;
        break;
    case 4:
        *contain = 157;
        break;
    case 5:
        *contain = 163;
        break;
    case 6:
        *contain = 113;
        break;
    case 7:
        *contain = 3317;
        break;
    case 8:
        *contain = 327;
        *style = 0;
        break;
    default:
        *contain = 164;
        n = 0;
        break;
    }
    if (chest_y < sim->main_world_surface + 50.0) {
        *contain = 327;
        *style = 0;
    }
    *num92 = n;
    return TR_WG_OK;
}

static const int32_t k_good_acc[] = { 65, 68, 72, 76 };
static const int32_t k_good_melee[] = { 81, 59, 57 };
static const int32_t k_good_ranged[] = { 82, 57, 60 };
static const int32_t k_good_magic[] = { 83, 57, 60 };
static const int32_t k_good_summon[] = { 83, 57, 60 };

static int collect_prefix_ids(const tr_bc_item_t *it, int32_t *ids, int32_t *n)
{
    int32_t cats;

    *n = 0;
    cats = 0;
    if (id_in_sorted(k_swords, K_SWORDS_N, it->type)) {
        add_pre_list(ids, n, k_pre_swords, K_PRE_SWORDS_N);
        cats = 1;
    }
    if (id_in_sorted(k_guns, K_GUNS_N, it->type)) {
        add_pre_list(ids, n, k_pre_guns, K_PRE_GUNS_N);
        cats = 1;
    }
    if (id_in_sorted(k_magic, K_MAGIC_N, it->type)) {
        add_pre_list(ids, n, k_pre_magic, K_PRE_MAGIC_N);
        cats = 1;
    }
    if (id_in_sorted(k_spears, K_SPEARS_N, it->type)
        || id_in_sorted(k_boomerangs, K_BOOMERANGS_N, it->type)
        || id_in_sorted(k_legendary2_items, K_LEGENDARY2_ITEMS_N, it->type)
        || cats != 0) {
        add_pre_list(ids, n, k_pre_spears, K_PRE_SPEARS_N);
        cats = 1;
    }
    if (it->accessory && !it->vanity && can_get_prefixes(it->type)) {
        add_pre_list(ids, n, k_pre_acc, K_PRE_ACC_N);
        cats = 1;
    }
    if (id_in_sorted(k_legendary2_items, K_LEGENDARY2_ITEMS_N, it->type))
        add_unique_pre(ids, n, TR_PREFIX_LEGENDARY2);
    if (cats == 0 || *n == 0)
        return 0;
    return 1;
}

static int prefix_just_check(const tr_bc_item_t *it)
{
    int32_t ids[TR_BC_PRE_CAP];
    int32_t n;

    /* Item.Prefix(-3): CanHavePrefixes then PrefixLoader.Roll justCheck. */
    if (!can_have_prefixes(it))
        return 0;
    return collect_prefix_ids(it, ids, &n);
}

static int can_roll_prefix(const tr_bc_item_t *it, int32_t pre)
{
    int32_t ids[TR_BC_PRE_CAP];
    int32_t n;

    if (!can_have_prefixes(it))
        return 0;
    if (!collect_prefix_ids(it, ids, &n))
        return 0;
    return id_in_list(ids, n, pre);
}

static int apply_prefix_stats(tr_bc_item_t *it, int32_t pre)
{
    float dmg;
    float kb;
    float spd;
    float size;
    float sht;
    float mcst;
    int32_t crt;

    if (!prefix_mults(pre, &dmg, &kb, &spd, &size, &sht, &mcst, &crt))
        return 0;
    it->damage = cs_round_mul(it->damage, dmg);
    it->use_animation = cs_round_mul(it->use_animation, spd);
    it->mana = cs_round_mul(it->mana, mcst);
    it->knock_back *= kb;
    it->prefix = pre;
    return 1;
}

static int prefix_apply_specific(tr_bc_item_t *it, int32_t pre)
{
    /* Item.Prefix(n>0): CanApplyPrefix then apply. No random fallback. */
    if (pre == 0)
        return 0;
    if (!can_have_prefixes(it))
        return 0;
    if (!can_roll_prefix(it, pre))
        return 0;
    if (!prefix_stats_ok(it, pre))
        return 0;
    return apply_prefix_stats(it, pre);
}

static void opts_remove_at(int32_t *list, int32_t *n, int32_t idx)
{
    int32_t i;

    for (i = idx; i < cs_sub(*n, 1); i = cs_add(i, 1))
        list[i] = list[cs_add(i, 1)];
    *n = cs_sub(*n, 1);
}

static int prefix_item_from_options(tr_worldgen_sim_t *sim, tr_bc_item_t *it,
                                    const int32_t *options, int32_t nopt)
{
    int32_t saved;
    int32_t list[8];
    int32_t n;
    int32_t i;

    /* WorldGen.cs 14540-14558. */
    saved = it->prefix;
    if (!prefix_just_check(it))
        return TR_WG_OK;
    if (nopt < 0 || nopt > 8)
        return TR_WG_ERR_RANGE;
    for (i = 0; i < nopt; i = cs_add(i, 1))
        list[i] = options[i];
    n = nopt;
    while (n > 0) {
        int32_t index;
        int32_t num;

        index = tr_rng_next_max(&sim->gen_rand, n, SITE_BC_TENTH_PRE);
        if (index < 0 || index >= n)
            return TR_WG_ERR_RANGE;
        num = list[index];
        (void)prefix_apply_specific(it, num);
        if (it->prefix == num)
            return TR_WG_OK;
        opts_remove_at(list, &n, index);
    }
    if (saved != 0)
        (void)prefix_apply_specific(it, saved);
    return TR_WG_OK;
}

static int give_item_good_prefixes(tr_worldgen_sim_t *sim, tr_bc_item_t *it)
{
    int32_t dc;
    int rc;

    /* WorldGen.cs 14522-14537. CountsAsClass via damage_class_type_id. */
    if (it->accessory) {
        rc = prefix_item_from_options(sim, it, k_good_acc, 4);
        if (rc != TR_WG_OK)
            return rc;
    }
    dc = tr_item_defaults_damage_class_type_id((uint32_t)it->type);
    if (dc == 2 || dc == 3) {
        rc = prefix_item_from_options(sim, it, k_good_melee, 3);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (dc == 4) {
        rc = prefix_item_from_options(sim, it, k_good_ranged, 3);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (dc == 5) {
        rc = prefix_item_from_options(sim, it, k_good_magic, 3);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (dc == 6 || dc == 7) {
        rc = prefix_item_from_options(sim, it, k_good_summon, 3);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

int tr_worldgen_improve_all_chest_contents(tr_worldgen_sim_t *sim)
{
    int32_t i;
    int32_t j;
    int rc;

    /* WorldGen.cs 14507-14520. */
    if (sim == NULL || sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    for (i = 0; i < TR_WG_CHEST_CAP; i = cs_add(i, 1)) {
        tr_worldgen_chest_slot_t *ch = &sim->chests->chests[i];

        if (!ch->occupied)
            continue;
        for (j = 0; j < TR_WG_CHEST_ITEMS; j = cs_add(j, 1)) {
            tr_bc_item_t it;
            int32_t type = ch->item[j].type;
            int32_t stack = ch->item[j].stack;
            int32_t prefix = ch->item[j].prefix;

            if (type == 0 || stack <= 0)
                continue;
            rc = item_set_defaults(&it, type);
            if (rc != TR_WG_OK)
                return rc;
            it.stack = stack;
            if (prefix != 0)
                (void)apply_prefix_stats(&it, prefix);
            rc = give_item_good_prefixes(sim, &it);
            if (rc != TR_WG_OK)
                return rc;
            ch->item[j].prefix = it.prefix;
        }
    }
    return TR_WG_OK;
}
