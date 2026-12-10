#include "terraria/worldgen_reset.h"

#include <stdint.h>

#include "terraria/numeric.h"

enum {
    SITE_CRIMSON_LEFT = 1,
    SITE_WEATHER_CLOUDS,
    SITE_WEATHER_WIND,
    SITE_HELL_SHUFFLE,
    SITE_SLIME_RAIN,
    SITE_CLOUD_BG,
    SITE_COPPER,
    SITE_IRON,
    SITE_SILVER,
    SITE_GOLD,
    SITE_CRIMSON,
    SITE_WORLD_ID,
    SITE_TREE_X,
    SITE_TREE_STYLE,
    SITE_TREE_STYLE_FIX,
    SITE_CAVE_X,
    SITE_CAVE_STYLE,
    SITE_ICE_BACK,
    SITE_HELL_BACK,
    SITE_JUNGLE_BACK,
    SITE_FOREST_BG,
    SITE_BG_CORRUPT,
    SITE_BG_JUNGLE,
    SITE_BG_SNOW,
    SITE_BG_SNOW_ROLL,
    SITE_BG_HALLOW,
    SITE_BG_CRIMSON,
    SITE_BG_DESERT,
    SITE_BG_OCEAN,
    SITE_BG_MUSHROOM,
    SITE_BG_UNDERWORLD,
    SITE_MOON,
    SITE_DUNGEON_SIDE,
    SITE_JUNGLE_ORIGIN,
    SITE_SNOW_CENTER,
    SITE_SNOW_WIDTH,
    SITE_SNOW_WIDTH_SCALE,
    SITE_LEFT_BEACH,
    SITE_RIGHT_BEACH,
    SITE_DUNGEON_LOC
};

static tr_rng_stream_t *gen(tr_worldgen_sim_t *sim)
{
    return &sim->gen_rand;
}

static void liquid_reinit(tr_worldgen_sim_t *sim)
{
    sim->liquid.skip_count = 0;
    sim->liquid.stuck_count = 0;
    sim->liquid.stuck_amount = 0;
    sim->liquid.cycles = 10;
    sim->liquid.max_liquid = 25000;
    sim->liquid.cur_max_liquid = sim->liquid.max_liquid;
    sim->liquid.num_liquid = 0;
    sim->liquid.stuck = false;
    sim->liquid.quick_fall = false;
    sim->liquid.quick_settle = false;
    sim->liquid.wet_counter = 0;
    sim->liquid.panic_counter = 0;
    sim->liquid.panic_mode = false;
    sim->liquid.panic_y = 0;
    if (sim->identity.use_reduced_max_liquids)
        sim->liquid.cur_max_liquid = 5000;
}

static void setup_statue_list(tr_worldgen_sim_t *sim)
{
    int32_t i;
    int32_t n = 0;
    for (i = 0; i < 44; i++) {
        sim->statue_list[n].x = 105;
        sim->statue_list[n].y = (int16_t)i;
        n++;
    }
    sim->statue_list[34].x = 349;
    sim->statue_list[34].y = 0;
    sim->statue_list[43].x = 105;
    sim->statue_list[43].y = 50;
    {
        static const int16_t extra[] = {
            63, 64, 65, 66, 68, 69, 70, 71, 72, 73, 75,
            51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62,
            77, 78, 67, 74, 37, 2
        };
        for (i = 0; i < (int32_t)(sizeof(extra) / sizeof(extra[0])); i++) {
            sim->statue_list[n].x = 105;
            sim->statue_list[n].y = extra[i];
            n++;
        }
    }
    sim->statue_count = n;
}

static void randomize_weather(tr_worldgen_sim_t *sim)
{
    sim->num_clouds = tr_rng_next_range(gen(sim), 10, 200, SITE_WEATHER_CLOUDS);
    sim->wind_speed_current = 0.0f;
    while (sim->wind_speed_current == 0.0f) {
        int32_t n = tr_rng_next_range(gen(sim), -400, 401, SITE_WEATHER_WIND);
        sim->wind_speed_current = (float)n * 0.001f;
        sim->wind_speed_target = sim->wind_speed_current;
    }
}

static void reset_generator(tr_worldgen_sim_t *sim)
{
    sim->num_ore_patch = 0;
    {
        int32_t i;
        for (i = 0; i < TR_WG_ORE_PATCH_CAP; i++)
            sim->ore_patch_x[i] = 0;
    }
    sim->num_tunnels = 0;
    sim->num_lakes = 0;
    sim->num_mushroom_biomes = 0;
    sim->num_ocean_cave_treasure = 0;
    sim->num_oasis = 0;
    sim->mud_wall = false;
    sim->hell_chest = 0;
    sim->jungle_x = 0;
    sim->num_mcaves = 0;
    sim->num_island_houses = 0;
    sim->sky_island_house_count = 0;
    sim->d_enterance_x = 0;
    sim->num_d_rooms = 0;
    sim->num_d_doors = 0;
    sim->generated_shadow_key = false;
    sim->num_dungeon_platforms = 0;
    sim->num_j_chests = 0;
    {
        int32_t i;
        for (i = 0; i < TR_WG_JCHEST_CAP; i++) {
            sim->j_chest_x[i] = 0;
            sim->j_chest_y[i] = 0;
        }
    }
    sim->t_left = 0;
    sim->t_right = 0;
    sim->t_top = 0;
    sim->t_bottom = 0;
    sim->t_rooms = 0;
    sim->l_altar_x = 0;
    sim->l_altar_y = 0;
    sim->jungle_item_count = 0;
    sim->last_dungeon_hall.x = 0.0;
    sim->last_dungeon_hall.y = 0.0;
}

static void check_xmas(tr_worldgen_sim_t *sim)
{
    int32_t day = sim->identity.calendar_day;
    int32_t month = sim->identity.calendar_month;
    if (day >= 15 && month == 12)
        sim->xmas = true;
    else
        sim->xmas = false;
    if (sim->identity.force_xmas)
        sim->xmas = true;
}

static void check_halloween(tr_worldgen_sim_t *sim)
{
    int32_t day = sim->identity.calendar_day;
    int32_t month = sim->identity.calendar_month;
    if (day >= 10 && month == 10)
        sim->halloween = true;
    else if (day <= 1 && month == 11)
        sim->halloween = true;
    else
        sim->halloween = false;
    if (sim->identity.force_halloween)
        sim->halloween = true;
}

static void set_forest_bg_set(int32_t style, int32_t *mountain, int32_t *tree)
{
    mountain[0] = 7;
    mountain[1] = 8;
    switch (style) {
    case 1:
        tree[0] = 50;
        tree[1] = 51;
        tree[2] = 52;
        break;
    case 2:
        tree[0] = 53;
        tree[1] = 54;
        tree[2] = 55;
        break;
    case 3:
        mountain[1] = 90;
        tree[0] = 91;
        tree[1] = -1;
        tree[2] = 92;
        break;
    case 31:
        mountain[1] = 90;
        tree[0] = 91;
        tree[1] = -1;
        tree[2] = 11;
        break;
    case 4:
        mountain[0] = 93;
        mountain[1] = 94;
        tree[0] = -1;
        tree[1] = -1;
        tree[2] = -1;
        break;
    case 5:
        mountain[0] = 93;
        mountain[1] = 94;
        tree[0] = -1;
        tree[1] = -1;
        tree[2] = 55;
        break;
    case 51:
        mountain[0] = 93;
        mountain[1] = 94;
        tree[0] = -1;
        tree[1] = -1;
        tree[2] = 11;
        break;
    case 6:
        mountain[0] = 171;
        mountain[1] = 172;
        tree[0] = 173;
        tree[1] = -1;
        tree[2] = -1;
        break;
    case 7:
        mountain[0] = 176;
        mountain[1] = 177;
        tree[0] = 178;
        tree[1] = -1;
        tree[2] = -1;
        break;
    case 71:
        mountain[0] = 176;
        mountain[1] = 177;
        tree[0] = 178;
        tree[1] = -1;
        tree[2] = 11;
        break;
    case 72:
        mountain[0] = 176;
        mountain[1] = 177;
        tree[0] = 178;
        tree[1] = -1;
        tree[2] = 52;
        break;
    case 73:
        mountain[0] = 176;
        mountain[1] = 177;
        tree[0] = 178;
        tree[1] = -1;
        tree[2] = 55;
        break;
    case 8:
        mountain[0] = 179;
        mountain[1] = 180;
        tree[0] = 184;
        tree[1] = -1;
        tree[2] = -1;
        break;
    case 9:
        mountain[0] = 277;
        mountain[1] = 278;
        tree[0] = 279;
        tree[1] = -1;
        tree[2] = -1;
        break;
    case 10:
        mountain[0] = 280;
        mountain[1] = 281;
        tree[0] = 282;
        tree[1] = -1;
        tree[2] = -1;
        break;
    default:
        tree[0] = 9;
        tree[1] = 10;
        tree[2] = 11;
        break;
    }
}

static void set_bg(tr_worldgen_sim_t *sim, int32_t bg, int32_t style)
{
    switch (bg) {
    case 0:
        sim->tree_bg1 = style;
        set_forest_bg_set(style, sim->tree_mnt_bg_set1, sim->tree_bg_set1);
        break;
    case 10:
        sim->tree_bg2 = style;
        set_forest_bg_set(style, sim->tree_mnt_bg_set2, sim->tree_bg_set2);
        break;
    case 11:
        sim->tree_bg3 = style;
        set_forest_bg_set(style, sim->tree_mnt_bg_set3, sim->tree_bg_set3);
        break;
    case 12:
        sim->tree_bg4 = style;
        set_forest_bg_set(style, sim->tree_mnt_bg_set4, sim->tree_bg_set4);
        break;
    case 1:
        sim->corrupt_bg = style;
        switch (style) {
        default:
            sim->main_corrupt_bg[0] = 12;
            sim->main_corrupt_bg[1] = 13;
            sim->main_corrupt_bg[2] = 14;
            break;
        case 1:
            sim->main_corrupt_bg[0] = 56;
            sim->main_corrupt_bg[1] = 57;
            sim->main_corrupt_bg[2] = 58;
            break;
        case 2:
            sim->main_corrupt_bg[0] = 211;
            sim->main_corrupt_bg[1] = 212;
            sim->main_corrupt_bg[2] = 213;
            break;
        case 3:
            sim->main_corrupt_bg[0] = 225;
            sim->main_corrupt_bg[1] = 226;
            sim->main_corrupt_bg[2] = 227;
            break;
        case 4:
            sim->main_corrupt_bg[0] = 240;
            sim->main_corrupt_bg[1] = 241;
            sim->main_corrupt_bg[2] = 242;
            break;
        }
        break;
    case 2:
        sim->jungle_bg = style;
        switch (style) {
        default:
            sim->main_jungle_bg[0] = 15;
            sim->main_jungle_bg[1] = 16;
            sim->main_jungle_bg[2] = 17;
            break;
        case 1:
            sim->main_jungle_bg[0] = 59;
            sim->main_jungle_bg[1] = 60;
            sim->main_jungle_bg[2] = 61;
            break;
        case 2:
            sim->main_jungle_bg[0] = 222;
            sim->main_jungle_bg[1] = 223;
            sim->main_jungle_bg[2] = 224;
            break;
        case 3:
            sim->main_jungle_bg[0] = 237;
            sim->main_jungle_bg[1] = 238;
            sim->main_jungle_bg[2] = 239;
            break;
        case 4:
            sim->main_jungle_bg[0] = 284;
            sim->main_jungle_bg[1] = 285;
            sim->main_jungle_bg[2] = 286;
            break;
        case 5:
            sim->main_jungle_bg[0] = 271;
            sim->main_jungle_bg[1] = 272;
            sim->main_jungle_bg[2] = 273;
            break;
        }
        break;
    case 3:
        sim->snow_bg = style;
        sim->snow_mnt_bg[0] = 35;
        sim->snow_mnt_bg[1] = 36;
        switch (style) {
        default:
            sim->main_snow_bg[0] = 37;
            sim->main_snow_bg[1] = 38;
            sim->main_snow_bg[2] = 39;
            break;
        case 1:
            sim->main_snow_bg[0] = 97;
            sim->main_snow_bg[1] = 96;
            sim->main_snow_bg[2] = 95;
            break;
        case 2:
            sim->snow_mnt_bg[0] = 98;
            sim->snow_mnt_bg[1] = 99;
            sim->main_snow_bg[0] = -1;
            sim->main_snow_bg[1] = -1;
            sim->main_snow_bg[2] = -1;
            break;
        case 21:
            sim->snow_mnt_bg[0] = 98;
            sim->snow_mnt_bg[1] = 99;
            sim->main_snow_bg[0] = 95;
            sim->main_snow_bg[1] = 96;
            sim->main_snow_bg[2] = 97;
            break;
        case 22:
            sim->snow_mnt_bg[0] = 98;
            sim->snow_mnt_bg[1] = 99;
            sim->main_snow_bg[0] = 37;
            sim->main_snow_bg[1] = 38;
            sim->main_snow_bg[2] = 39;
            break;
        case 3:
            sim->snow_mnt_bg[0] = 98;
            sim->snow_mnt_bg[1] = 100;
            sim->main_snow_bg[0] = -1;
            sim->main_snow_bg[1] = -1;
            sim->main_snow_bg[2] = -1;
            break;
        case 31:
            sim->snow_mnt_bg[0] = 98;
            sim->snow_mnt_bg[1] = 100;
            sim->main_snow_bg[0] = 95;
            sim->main_snow_bg[1] = 96;
            sim->main_snow_bg[2] = 97;
            break;
        case 32:
            sim->snow_mnt_bg[0] = 98;
            sim->snow_mnt_bg[1] = 100;
            sim->main_snow_bg[0] = 37;
            sim->main_snow_bg[1] = 38;
            sim->main_snow_bg[2] = 39;
            break;
        case 4:
            sim->snow_mnt_bg[0] = 98;
            sim->snow_mnt_bg[1] = 101;
            sim->main_snow_bg[0] = -1;
            sim->main_snow_bg[1] = -1;
            sim->main_snow_bg[2] = -1;
            break;
        case 41:
            sim->snow_mnt_bg[0] = 98;
            sim->snow_mnt_bg[1] = 101;
            sim->main_snow_bg[0] = 95;
            sim->main_snow_bg[1] = 96;
            sim->main_snow_bg[2] = 97;
            break;
        case 42:
            sim->snow_mnt_bg[0] = 98;
            sim->snow_mnt_bg[1] = 101;
            sim->main_snow_bg[0] = 37;
            sim->main_snow_bg[1] = 38;
            sim->main_snow_bg[2] = 39;
            break;
        case 5:
            sim->snow_mnt_bg[0] = -1;
            sim->snow_mnt_bg[1] = -1;
            sim->main_snow_bg[0] = 258;
            sim->main_snow_bg[1] = 259;
            sim->main_snow_bg[2] = 260;
            break;
        case 6:
            sim->snow_mnt_bg[0] = -1;
            sim->snow_mnt_bg[1] = -1;
            sim->main_snow_bg[0] = 263;
            sim->main_snow_bg[1] = 264;
            sim->main_snow_bg[2] = 265;
            break;
        case 7:
            sim->snow_mnt_bg[0] = 269;
            sim->snow_mnt_bg[1] = 270;
            sim->main_snow_bg[0] = 267;
            sim->main_snow_bg[1] = 266;
            sim->main_snow_bg[2] = 268;
            break;
        }
        break;
    case 4:
        sim->hallow_bg = style;
        switch (style) {
        default:
            sim->main_hallow_bg[0] = 29;
            sim->main_hallow_bg[1] = 30;
            sim->main_hallow_bg[2] = 31;
            break;
        case 1:
            sim->main_hallow_bg[0] = 102;
            sim->main_hallow_bg[1] = 103;
            sim->main_hallow_bg[2] = 104;
            break;
        case 2:
            sim->main_hallow_bg[0] = 219;
            sim->main_hallow_bg[1] = 220;
            sim->main_hallow_bg[2] = 221;
            break;
        case 3:
            sim->main_hallow_bg[0] = 243;
            sim->main_hallow_bg[1] = 244;
            sim->main_hallow_bg[2] = 245;
            break;
        case 4:
            sim->main_hallow_bg[0] = -1;
            sim->main_hallow_bg[1] = 261;
            sim->main_hallow_bg[2] = 262;
            break;
        }
        break;
    case 5:
        sim->crimson_bg = style;
        switch (style) {
        default:
            sim->main_crimson_bg[0] = 43;
            sim->main_crimson_bg[1] = 44;
            sim->main_crimson_bg[2] = 45;
            break;
        case 1:
            sim->main_crimson_bg[0] = 105;
            sim->main_crimson_bg[1] = 106;
            sim->main_crimson_bg[2] = 107;
            break;
        case 2:
            sim->main_crimson_bg[0] = 174;
            sim->main_crimson_bg[1] = -1;
            sim->main_crimson_bg[2] = 175;
            break;
        case 3:
            sim->main_crimson_bg[0] = 214;
            sim->main_crimson_bg[1] = 215;
            sim->main_crimson_bg[2] = 216;
            break;
        case 4:
            sim->main_crimson_bg[0] = -1;
            sim->main_crimson_bg[1] = 229;
            sim->main_crimson_bg[2] = 230;
            break;
        case 5:
            sim->main_crimson_bg[0] = 255;
            sim->main_crimson_bg[1] = 256;
            sim->main_crimson_bg[2] = 257;
            break;
        }
        break;
    case 6:
        sim->desert_bg = style;
        switch (style) {
        default:
            sim->main_desert_bg[0] = 21;
            sim->main_desert_bg[1] = 20;
            sim->main_desert_bg[2] = -1;
            break;
        case 1:
            sim->main_desert_bg[0] = 108;
            sim->main_desert_bg[1] = 109;
            sim->main_desert_bg[2] = -1;
            break;
        case 2:
            sim->main_desert_bg[0] = 207;
            sim->main_desert_bg[1] = 208;
            sim->main_desert_bg[2] = -1;
            break;
        case 3:
            sim->main_desert_bg[0] = 217;
            sim->main_desert_bg[1] = 218;
            sim->main_desert_bg[2] = -1;
            break;
        case 4:
            sim->main_desert_bg[0] = 248;
            sim->main_desert_bg[1] = 249;
            sim->main_desert_bg[2] = 250;
            break;
        }
        break;
    case 7:
        sim->ocean_bg = style;
        switch (style) {
        default:
            sim->main_ocean_bg = 28;
            break;
        case 1:
            sim->main_ocean_bg = 110;
            break;
        case 2:
            sim->main_ocean_bg = 111;
            break;
        case 3:
            sim->main_ocean_bg = 209;
            break;
        case 4:
            sim->main_ocean_bg = 210;
            break;
        case 5:
            sim->main_ocean_bg = 283;
            break;
        }
        break;
    case 8:
        sim->mushroom_bg = style;
        switch (style) {
        default:
            sim->main_mushroom_bg[0] = 46;
            sim->main_mushroom_bg[1] = 47;
            sim->main_mushroom_bg[2] = 48;
            break;
        case 1:
            sim->main_mushroom_bg[0] = 231;
            sim->main_mushroom_bg[1] = 232;
            sim->main_mushroom_bg[2] = 233;
            break;
        case 2:
            sim->main_mushroom_bg[0] = 234;
            sim->main_mushroom_bg[1] = 235;
            sim->main_mushroom_bg[2] = 236;
            break;
        case 3:
            sim->main_mushroom_bg[0] = 287;
            sim->main_mushroom_bg[1] = 288;
            sim->main_mushroom_bg[2] = 289;
            break;
        }
        break;
    case 9:
        sim->underworld_bg = style;
        switch (style) {
        default:
            sim->main_underworld_bg[0] = 0;
            sim->main_underworld_bg[1] = 1;
            sim->main_underworld_bg[2] = 2;
            sim->main_underworld_bg[3] = 3;
            sim->main_underworld_bg[4] = 4;
            break;
        case 1:
            sim->main_underworld_bg[0] = 5;
            sim->main_underworld_bg[1] = 6;
            sim->main_underworld_bg[2] = 7;
            sim->main_underworld_bg[3] = 8;
            sim->main_underworld_bg[4] = 9;
            break;
        case 2:
            sim->main_underworld_bg[0] = 10;
            sim->main_underworld_bg[1] = 11;
            sim->main_underworld_bg[2] = 12;
            sim->main_underworld_bg[3] = 13;
            sim->main_underworld_bg[4] = 9;
            break;
        }
        break;
    default:
        break;
    }
}

static int32_t roll_forest_bg(tr_worldgen_sim_t *sim)
{
    int32_t num = tr_rng_next_max(gen(sim), 11, SITE_FOREST_BG);
    if ((num == 1 || num == 2) && tr_rng_next_max(gen(sim), 2, SITE_FOREST_BG) == 0)
        num = tr_rng_next_max(gen(sim), 11, SITE_FOREST_BG);
    if (num == 0)
        num = tr_rng_next_max(gen(sim), 11, SITE_FOREST_BG);
    if (num == 3 && tr_rng_next_max(gen(sim), 3, SITE_FOREST_BG) == 0)
        num = 31;
    if (num == 5 && tr_rng_next_max(gen(sim), 2, SITE_FOREST_BG) == 0)
        num = 51;
    if (num == 7 && tr_rng_next_max(gen(sim), 4, SITE_FOREST_BG) == 0)
        num = tr_rng_next_range(gen(sim), 71, 74, SITE_FOREST_BG);
    return num;
}

static void randomize_backgrounds(tr_worldgen_sim_t *sim)
{
    sim->tree_bg1 = roll_forest_bg(sim);
    for (sim->tree_bg2 = roll_forest_bg(sim); sim->tree_bg2 == sim->tree_bg1;
         sim->tree_bg2 = roll_forest_bg(sim)) {
    }
    sim->tree_bg3 = roll_forest_bg(sim);
    while (sim->tree_bg3 == sim->tree_bg1 || sim->tree_bg3 == sim->tree_bg2)
        sim->tree_bg3 = roll_forest_bg(sim);
    sim->tree_bg4 = roll_forest_bg(sim);
    while (sim->tree_bg4 == sim->tree_bg1 || sim->tree_bg4 == sim->tree_bg2
           || sim->tree_bg4 == sim->tree_bg3)
        sim->tree_bg4 = roll_forest_bg(sim);

    set_bg(sim, 0, sim->tree_bg1);
    set_bg(sim, 10, sim->tree_bg2);
    set_bg(sim, 11, sim->tree_bg3);
    set_bg(sim, 12, sim->tree_bg4);
    set_bg(sim, 1, tr_rng_next_max(gen(sim), 5, SITE_BG_CORRUPT));
    set_bg(sim, 2, tr_rng_next_max(gen(sim), 6, SITE_BG_JUNGLE));
    sim->snow_bg = tr_rng_next_max(gen(sim), 8, SITE_BG_SNOW);
    if (sim->snow_bg == 2 && tr_rng_next_max(gen(sim), 2, SITE_BG_SNOW_ROLL) == 0) {
        if (tr_rng_next_max(gen(sim), 2, SITE_BG_SNOW_ROLL) == 0)
            sim->snow_bg = 21;
        else
            sim->snow_bg = 22;
    }
    if (sim->snow_bg == 3 && tr_rng_next_max(gen(sim), 2, SITE_BG_SNOW_ROLL) == 0) {
        if (tr_rng_next_max(gen(sim), 2, SITE_BG_SNOW_ROLL) == 0)
            sim->snow_bg = 31;
        else
            sim->snow_bg = 32;
    }
    if (sim->snow_bg == 4 && tr_rng_next_max(gen(sim), 2, SITE_BG_SNOW_ROLL) == 0) {
        if (tr_rng_next_max(gen(sim), 2, SITE_BG_SNOW_ROLL) == 0)
            sim->snow_bg = 41;
        else
            sim->snow_bg = 42;
    }
    set_bg(sim, 3, sim->snow_bg);
    set_bg(sim, 4, tr_rng_next_max(gen(sim), 5, SITE_BG_HALLOW));
    set_bg(sim, 5, tr_rng_next_max(gen(sim), 6, SITE_BG_CRIMSON));
    set_bg(sim, 6, tr_rng_next_max(gen(sim), 5, SITE_BG_DESERT));
    set_bg(sim, 7, tr_rng_next_max(gen(sim), 6, SITE_BG_OCEAN));
    set_bg(sim, 8, tr_rng_next_max(gen(sim), 4, SITE_BG_MUSHROOM));
    set_bg(sim, 9, tr_rng_next_max(gen(sim), 3, SITE_BG_UNDERWORLD));
}

static void randomize_tree_style(tr_worldgen_sim_t *sim)
{
    int32_t w = sim->identity.max_tiles_x;
    int32_t i;
    if (w == 4200) {
        sim->tree_x[0] = tr_rng_next_range(
            gen(sim),
            tr_f64_to_i32((double)w * 0.5 - (double)w * 0.25),
            tr_f64_to_i32((double)w * 0.5 + (double)w * 0.25),
            SITE_TREE_X);
        sim->tree_style[0] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
        sim->tree_style[1] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
        while (sim->tree_style[1] == sim->tree_style[0])
            sim->tree_style[1] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
        sim->tree_x[1] = w;
        sim->tree_x[2] = w;
        for (i = 0; i < 2; i++) {
            if (sim->tree_style[i] == 0 && tr_rng_next_max(gen(sim), 3, SITE_TREE_STYLE_FIX) != 0)
                sim->tree_style[i] = 4;
        }
        return;
    }
    if (w == 6400) {
        sim->tree_x[0] = tr_rng_next_range(
            gen(sim),
            tr_f64_to_i32((double)w * 0.334 - (double)w * 0.2),
            tr_f64_to_i32((double)w * 0.334 + (double)w * 0.2),
            SITE_TREE_X);
        sim->tree_x[1] = tr_rng_next_range(
            gen(sim),
            tr_f64_to_i32((double)w * 0.667 - (double)w * 0.2),
            tr_f64_to_i32((double)w * 0.667 + (double)w * 0.2),
            SITE_TREE_X);
        sim->tree_style[0] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
        sim->tree_style[1] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
        sim->tree_style[2] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
        while (sim->tree_style[1] == sim->tree_style[0])
            sim->tree_style[1] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
        while (sim->tree_style[2] == sim->tree_style[0] || sim->tree_style[2] == sim->tree_style[1])
            sim->tree_style[2] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
        sim->tree_x[2] = w;
        for (i = 0; i < 3; i++) {
            if (sim->tree_style[i] == 0 && tr_rng_next_max(gen(sim), 3, SITE_TREE_STYLE_FIX) != 0)
                sim->tree_style[i] = 4;
        }
        return;
    }
    sim->tree_x[0] = tr_rng_next_range(
        gen(sim),
        tr_f64_to_i32((double)w * 0.25 - (double)w * 0.15),
        tr_f64_to_i32((double)w * 0.25 + (double)w * 0.15),
        SITE_TREE_X);
    sim->tree_x[1] = tr_rng_next_range(
        gen(sim),
        tr_f64_to_i32((double)w * 0.5 - (double)w * 0.15),
        tr_f64_to_i32((double)w * 0.5 + (double)w * 0.15),
        SITE_TREE_X);
    sim->tree_x[2] = tr_rng_next_range(
        gen(sim),
        tr_f64_to_i32((double)w * 0.75 - (double)w * 0.15),
        tr_f64_to_i32((double)w * 0.75 + (double)w * 0.15),
        SITE_TREE_X);
    sim->tree_style[0] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
    sim->tree_style[1] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
    sim->tree_style[2] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
    sim->tree_style[3] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
    while (sim->tree_style[1] == sim->tree_style[0])
        sim->tree_style[1] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
    while (sim->tree_style[2] == sim->tree_style[0] || sim->tree_style[2] == sim->tree_style[1])
        sim->tree_style[2] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
    while (sim->tree_style[3] == sim->tree_style[0] || sim->tree_style[3] == sim->tree_style[1]
           || sim->tree_style[3] == sim->tree_style[2])
        sim->tree_style[3] = tr_rng_next_max(gen(sim), 6, SITE_TREE_STYLE);
    for (i = 0; i < 4; i++) {
        if (sim->tree_style[i] == 0 && tr_rng_next_max(gen(sim), 3, SITE_TREE_STYLE_FIX) != 0)
            sim->tree_style[i] = 4;
    }
}

static void randomize_cave_backgrounds(tr_worldgen_sim_t *sim)
{
    int32_t w = sim->identity.max_tiles_x;
    int32_t max_value = 8;
    if (w == 4200) {
        sim->cave_back_x[0] = tr_rng_next_range(
            gen(sim),
            tr_f64_to_i32((double)w * 0.5 - (double)w * 0.25),
            tr_f64_to_i32((double)w * 0.5 + (double)w * 0.25),
            SITE_CAVE_X);
        sim->cave_back_x[1] = w;
        sim->cave_back_x[2] = w;
        sim->cave_back_style[0] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        sim->cave_back_style[1] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        while (sim->cave_back_style[1] == sim->cave_back_style[0])
            sim->cave_back_style[1] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
    } else if (w == 6400) {
        sim->cave_back_x[0] = tr_rng_next_range(
            gen(sim),
            tr_f64_to_i32((double)w * 0.334 - (double)w * 0.2),
            tr_f64_to_i32((double)w * 0.334 + (double)w * 0.2),
            SITE_CAVE_X);
        sim->cave_back_x[1] = tr_rng_next_range(
            gen(sim),
            tr_f64_to_i32((double)w * 0.667 - (double)w * 0.2),
            tr_f64_to_i32((double)w * 0.667 + (double)w * 0.2),
            SITE_CAVE_X);
        sim->cave_back_x[2] = w;
        sim->cave_back_style[0] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        sim->cave_back_style[1] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        sim->cave_back_style[2] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        while (sim->cave_back_style[1] == sim->cave_back_style[0])
            sim->cave_back_style[1] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        while (sim->cave_back_style[2] == sim->cave_back_style[0]
               || sim->cave_back_style[2] == sim->cave_back_style[1])
            sim->cave_back_style[2] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
    } else {
        sim->cave_back_x[0] = tr_rng_next_range(
            gen(sim),
            tr_f64_to_i32((double)w * 0.25 - (double)w * 0.15),
            tr_f64_to_i32((double)w * 0.25 + (double)w * 0.15),
            SITE_CAVE_X);
        sim->cave_back_x[1] = tr_rng_next_range(
            gen(sim),
            tr_f64_to_i32((double)w * 0.5 - (double)w * 0.15),
            tr_f64_to_i32((double)w * 0.5 + (double)w * 0.15),
            SITE_CAVE_X);
        sim->cave_back_x[2] = tr_rng_next_range(
            gen(sim),
            tr_f64_to_i32((double)w * 0.75 - (double)w * 0.15),
            tr_f64_to_i32((double)w * 0.75 + (double)w * 0.15),
            SITE_CAVE_X);
        sim->cave_back_style[0] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        sim->cave_back_style[1] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        sim->cave_back_style[2] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        sim->cave_back_style[3] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        while (sim->cave_back_style[1] == sim->cave_back_style[0])
            sim->cave_back_style[1] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        while (sim->cave_back_style[2] == sim->cave_back_style[0]
               || sim->cave_back_style[2] == sim->cave_back_style[1])
            sim->cave_back_style[2] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
        while (sim->cave_back_style[3] == sim->cave_back_style[0]
               || sim->cave_back_style[3] == sim->cave_back_style[1]
               || sim->cave_back_style[3] == sim->cave_back_style[2])
            sim->cave_back_style[3] = tr_rng_next_max(gen(sim), max_value, SITE_CAVE_STYLE);
    }
    sim->ice_back_style = tr_rng_next_max(gen(sim), 4, SITE_ICE_BACK);
    sim->hell_back_style = tr_rng_next_max(gen(sim), 3, SITE_HELL_BACK);
    sim->jungle_back_style = tr_rng_next_max(gen(sim), 2, SITE_JUNGLE_BACK);
}

static void randomize_moon_state(tr_worldgen_sim_t *sim)
{
    int32_t moon_type = sim->moon_type;
    do {
        sim->moon_type = tr_rng_next_max(gen(sim), 9, SITE_MOON);
    } while (0 && moon_type == sim->moon_type);
    (void)moon_type;
}

static void copy_tree_tops(tr_worldgen_sim_t *sim)
{
    sim->tree_tops[0] = sim->tree_style[0];
    sim->tree_tops[1] = sim->tree_style[1];
    sim->tree_tops[2] = sim->tree_style[2];
    sim->tree_tops[3] = sim->tree_style[3];
    sim->tree_tops[4] = sim->corrupt_bg;
    sim->tree_tops[5] = sim->jungle_bg;
    sim->tree_tops[6] = sim->snow_bg;
    sim->tree_tops[7] = sim->hallow_bg;
    sim->tree_tops[8] = sim->crimson_bg;
    sim->tree_tops[9] = sim->desert_bg;
    sim->tree_tops[10] = sim->ocean_bg;
    sim->tree_tops[11] = sim->mushroom_bg;
    sim->tree_tops[12] = sim->underworld_bg;
}

int tr_worldgen_pass_reset(tr_worldgen_sim_t *sim)
{
    int32_t list3[5];
    int32_t n;
    int32_t out_i;
    int32_t num1086;
    int32_t hut;
    int32_t w;
    int32_t min_j;
    int32_t max_j;
    int32_t num1091;
    int32_t num1092;
    double num1093;
    int32_t num1094;
    int32_t num1095;
    int32_t num1096;
    int32_t num1097;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;

    if (tr_rng_next_max(gen(sim), 2, SITE_CRIMSON_LEFT) == 0)
        sim->crimson_left = false;
    else
        sim->crimson_left = true;

    sim->num_ocean_cave_treasure = 0;
    sim->skip_desert_tile_check = false;
    sim->grow_grass_underground = false;
    sim->gen = true;
    liquid_reinit(sim);
    sim->no_tile_actions = true;
    setup_statue_list(sim);
    randomize_weather(sim);
    sim->cloud_alpha = 0.0f;
    sim->max_raining = 0.0f;
    sim->raining = false;
    sim->heart_count = 0;
    sim->extra_bast_statue_count = 0;
    sim->extra_bast_statue_count_max = 2;
    check_xmas(sim);
    check_halloween(sim);
    reset_generator(sim);
    sim->underground_desert_location = (tr_rect_i32_t){0, 0, 0, 0};
    sim->underground_desert_hive_location = (tr_rect_i32_t){0, 0, 0, 0};
    sim->num_larva = 0;
    {
        int32_t li;
        for (li = 0; li < TR_WG_LARVA_CAP; li++) {
            sim->larva_x[li] = 0;
            sim->larva_y[li] = 0;
        }
    }

    list3[0] = 274;
    list3[1] = 220;
    list3[2] = 112;
    list3[3] = 218;
    list3[4] = 3019;
    if (sim->identity.remix) {
        list3[0] = 274;
        list3[1] = 220;
        list3[2] = 683;
        list3[3] = 218;
        list3[4] = 3019;
    }
    n = 5;
    out_i = 0;
    while (n > 0) {
        int32_t idx = tr_rng_next_max(gen(sim), n, SITE_HELL_SHUFFLE);
        int32_t item = list3[idx];
        int32_t k;
        sim->hell_chest_item[out_i++] = item;
        for (k = idx; k < n - 1; k++)
            list3[k] = list3[k + 1];
        n--;
    }
    sim->hell_chest_item_count = 5;

    num1086 = 86400;
    sim->slime_rain_time = (double)(-tr_rng_next_range(gen(sim), num1086 * 2, num1086 * 3,
                                                       SITE_SLIME_RAIN));
    sim->cloud_bg_active = (float)(-tr_rng_next_range(gen(sim), 8640, 86400, SITE_CLOUD_BG));
    sim->skip_framing_during_gen = false;
    sim->saved_copper = 7;
    sim->saved_iron = 6;
    sim->saved_silver = 9;
    sim->saved_gold = 8;
    sim->copper_bar = 20;
    sim->iron_bar = 22;
    sim->silver_bar = 21;
    sim->gold_bar = 19;
    if (tr_rng_next_max(gen(sim), 2, SITE_COPPER) == 0) {
        sim->copper = 166;
        sim->copper_bar = 703;
        sim->saved_copper = 166;
    }
    if ((!sim->identity.dont_starve || sim->identity.drunk)
        && tr_rng_next_max(gen(sim), 2, SITE_IRON) == 0) {
        sim->iron = 167;
        sim->iron_bar = 704;
        sim->saved_iron = 167;
    }
    if (tr_rng_next_max(gen(sim), 2, SITE_SILVER) == 0) {
        sim->silver = 168;
        sim->silver_bar = 705;
        sim->saved_silver = 168;
    }
    if ((!sim->identity.dont_starve || sim->identity.drunk)
        && tr_rng_next_max(gen(sim), 2, SITE_GOLD) == 0) {
        sim->gold = 169;
        sim->gold_bar = 706;
        sim->saved_gold = 169;
    }

    sim->crimson = tr_rng_next_max(gen(sim), 2, SITE_CRIMSON) == 0;
    if (sim->identity.evil == 0)
        sim->crimson = false;
    if (sim->identity.evil == 1)
        sim->crimson = true;

    hut = (int32_t)sim->jungle_hut;
    if (hut == 0)
        sim->jungle_hut = 119;
    else if (hut == 1)
        sim->jungle_hut = 120;
    else if (hut == 2)
        sim->jungle_hut = 158;
    else if (hut == 3)
        sim->jungle_hut = 175;
    else if (hut == 4)
        sim->jungle_hut = 45;

    sim->world_id = tr_rng_next_max(gen(sim), INT32_MAX, SITE_WORLD_ID);
    randomize_tree_style(sim);
    randomize_cave_backgrounds(sim);
    randomize_backgrounds(sim);
    randomize_moon_state(sim);
    copy_tree_tops(sim);

    sim->dungeon_side = (tr_rng_next_max(gen(sim), 2, SITE_DUNGEON_SIDE) != 0) ? 1 : -1;
    w = sim->identity.max_tiles_x;
    if (sim->identity.remix) {
        if (sim->dungeon_side == -1) {
            double pct = 1.0 - (double)tr_rng_next_range(gen(sim), 20, 35, SITE_JUNGLE_ORIGIN) * 0.01;
            sim->jungle_origin_x = tr_f64_to_i32((double)w * pct);
        } else {
            double pct = (double)tr_rng_next_range(gen(sim), 20, 35, SITE_JUNGLE_ORIGIN) * 0.01;
            sim->jungle_origin_x = tr_f64_to_i32((double)w * pct);
        }
    } else {
        min_j = 15;
        max_j = 30;
        if (sim->identity.tenth_anniversary && !sim->identity.remix) {
            min_j = 25;
            max_j = 35;
        }
        if (sim->dungeon_side == -1) {
            double pct = 1.0 - (double)tr_rng_next_range(gen(sim), min_j, max_j, SITE_JUNGLE_ORIGIN) * 0.01;
            sim->jungle_origin_x = tr_f64_to_i32((double)w * pct);
        } else {
            double pct = (double)tr_rng_next_range(gen(sim), min_j, max_j, SITE_JUNGLE_ORIGIN) * 0.01;
            sim->jungle_origin_x = tr_f64_to_i32((double)w * pct);
        }
    }

    num1091 = tr_rng_next_max(gen(sim), w, SITE_SNOW_CENTER);
    if (sim->identity.drunk)
        sim->dungeon_side *= -1;
    if (sim->dungeon_side == 1) {
        while ((double)num1091 < (double)w * 0.6 || (double)num1091 > (double)w * 0.75)
            num1091 = tr_rng_next_max(gen(sim), w, SITE_SNOW_CENTER);
    } else {
        while ((double)num1091 < (double)w * 0.25 || (double)num1091 > (double)w * 0.4)
            num1091 = tr_rng_next_max(gen(sim), w, SITE_SNOW_CENTER);
    }
    if (sim->identity.drunk)
        sim->dungeon_side *= -1;

    num1092 = tr_rng_next_range(gen(sim), 50, 90, SITE_SNOW_WIDTH);
    num1093 = (double)w / 4200.0;
    num1092 += tr_f64_to_i32((double)tr_rng_next_range(gen(sim), 20, 40, SITE_SNOW_WIDTH_SCALE) * num1093);
    num1092 += tr_f64_to_i32((double)tr_rng_next_range(gen(sim), 20, 40, SITE_SNOW_WIDTH_SCALE) * num1093);
    num1094 = num1091 - num1092;
    num1092 = tr_rng_next_range(gen(sim), 50, 90, SITE_SNOW_WIDTH);
    num1092 += tr_f64_to_i32((double)tr_rng_next_range(gen(sim), 20, 40, SITE_SNOW_WIDTH_SCALE) * num1093);
    num1092 += tr_f64_to_i32((double)tr_rng_next_range(gen(sim), 20, 40, SITE_SNOW_WIDTH_SCALE) * num1093);
    num1095 = num1091 + num1092;
    if (num1094 < 0)
        num1094 = 0;
    if (num1095 > w)
        num1095 = w;
    sim->snow_origin_left = num1094;
    sim->snow_origin_right = num1095;

    sim->left_beach_end = tr_rng_next_range(
        gen(sim),
        sim->beach_sand_random_center - sim->beach_sand_random_width_range,
        sim->beach_sand_random_center + sim->beach_sand_random_width_range,
        SITE_LEFT_BEACH);
    if (sim->identity.tenth_anniversary && !sim->identity.remix)
        sim->left_beach_end = sim->beach_sand_random_center + sim->beach_sand_random_width_range;
    if (sim->dungeon_side == 1)
        sim->left_beach_end += sim->beach_sand_dungeon_extra_width;
    else
        sim->left_beach_end += sim->beach_sand_jungle_extra_width;

    sim->right_beach_start = w - tr_rng_next_range(
        gen(sim),
        sim->beach_sand_random_center - sim->beach_sand_random_width_range,
        sim->beach_sand_random_center + sim->beach_sand_random_width_range,
        SITE_RIGHT_BEACH);
    if (sim->identity.tenth_anniversary && !sim->identity.remix)
        sim->right_beach_start = w - (sim->beach_sand_random_center + sim->beach_sand_random_width_range);
    if (sim->dungeon_side == -1)
        sim->right_beach_start -= sim->beach_sand_dungeon_extra_width;
    else
        sim->right_beach_start -= sim->beach_sand_jungle_extra_width;

    num1096 = 50;
    if (sim->dungeon_side == -1)
        sim->dungeon_location = tr_rng_next_range(
            gen(sim),
            sim->left_beach_end + num1096,
            tr_f64_to_i32((double)w * 0.2),
            SITE_DUNGEON_LOC);
    else
        sim->dungeon_location = tr_rng_next_range(
            gen(sim),
            tr_f64_to_i32((double)w * 0.8),
            sim->right_beach_start - num1096,
            SITE_DUNGEON_LOC);

    num1097 = 0;
    if (w >= 8400)
        num1097 = 2;
    else if (w >= 6400)
        num1097 = 1;
    sim->extra_bast_statue_count_max = 2 + num1097;
    sim->tile_solid_659 = false;
    if (sim->tile_solid != NULL && sim->tile_solid_len > 659)
        sim->tile_solid[659] = 0;
    return TR_WG_OK;
}
