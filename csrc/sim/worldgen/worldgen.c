#include <stdbool.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "terraria/worldgen.h"
#include "terraria/unified_random.h"
#include "terraria/numeric.h"

enum terrain_feature_type {
    TERRAIN_PLATEAU = 0,
    TERRAIN_HILL,
    TERRAIN_DALE,
    TERRAIN_MOUNTAIN,
    TERRAIN_VALLEY
};

typedef struct {
    double heights[500];
    int index;
} surface_history_t;

typedef struct {
    int32_t width;
    int32_t height;
    int32_t left_beach_end;
    int32_t right_beach_start;
    int32_t jungle_origin_x;
    int32_t snow_origin_left;
    int32_t snow_origin_right;
    int32_t dungeon_style;
    int32_t num_pyr;
    double world_surface;
    double rock_layer;
    double world_surface_low;
    double world_surface_high;
    double rock_layer_low;
    double rock_layer_high;
    int32_t water_line;
    int32_t lava_line;
} terrain_state_t;

typedef struct {
    int32_t x;
    int32_t y;
} point_t;

typedef struct {
    int32_t left;
    int32_t top;
    int32_t width;
    int32_t height;
} rect_t;

typedef struct {
    int32_t x;
    int32_t width;
    int16_t *heights;
} surface_map_t;

static bool tile_active(const tr_world_t *world, int32_t x, int32_t y) {
    return (world->state[tr_tile_id(world, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int32_t roll_forest_bg(tr_unified_random_t *rng) {
    int32_t max_value = 14;
    int32_t num = tr_urand_next_max(rng, max_value);
    if ((num == 1 || num == 2) && tr_urand_next_max(rng, 2) == 0) {
        num = tr_urand_next_max(rng, max_value);
    }
    if (num == 0) {
        num = tr_urand_next_max(rng, max_value);
    }
    if (num == 3 && tr_urand_next_max(rng, 3) == 0) {
        num = 31;
    }
    if (num == 5 && tr_urand_next_max(rng, 2) == 0) {
        num = 51;
    }
    if (num == 7 && tr_urand_next_max(rng, 4) == 0) {
        num = tr_urand_next_range(rng, 71, 74);
    }
    return num;
}

static int32_t randomize_corruption_bg(tr_unified_random_t *rng) {
    int32_t num = tr_urand_next_max(rng, 6);
    if (num == 5) {
        num = (tr_urand_next_max(rng, 2) == 0) ? 51 : 52;
    }
    return num;
}

static int32_t randomize_desert_bg(tr_unified_random_t *rng) {
    int32_t num = tr_urand_next_max(rng, 6);
    if (num == 5) {
        int32_t num2 = tr_urand_next_max(rng, 5);
        num = 51 + num2 / 2;
    }
    return num;
}

static void randomize_backgrounds(tr_unified_random_t *rng) {
    int32_t tree_bg1 = roll_forest_bg(rng);
    int32_t tree_bg2 = roll_forest_bg(rng);
    while (tree_bg2 == tree_bg1) tree_bg2 = roll_forest_bg(rng);
    int32_t tree_bg3 = roll_forest_bg(rng);
    while (tree_bg3 == tree_bg1 || tree_bg3 == tree_bg2) tree_bg3 = roll_forest_bg(rng);
    int32_t tree_bg4 = roll_forest_bg(rng);
    while (tree_bg4 == tree_bg1 || tree_bg4 == tree_bg2 || tree_bg4 == tree_bg3) tree_bg4 = roll_forest_bg(rng);
    (void)tree_bg4;
    (void)randomize_corruption_bg(rng);
    (void)tr_urand_next_max(rng, 7);
    int32_t snow_bg = tr_urand_next_max(rng, 9);
    if (snow_bg == 2 && tr_urand_next_max(rng, 2) == 0) {
        snow_bg = (tr_urand_next_max(rng, 2) == 0) ? 21 : 22;
    }
    if (snow_bg == 3 && tr_urand_next_max(rng, 2) == 0) {
        snow_bg = (tr_urand_next_max(rng, 2) == 0) ? 31 : 32;
    }
    if (snow_bg == 4 && tr_urand_next_max(rng, 2) == 0) {
        snow_bg = (tr_urand_next_max(rng, 2) == 0) ? 41 : 42;
    }
    (void)tr_urand_next_max(rng, 6);
    (void)tr_urand_next_max(rng, 7);
    (void)randomize_desert_bg(rng);
    (void)tr_urand_next_max(rng, 8);
    (void)tr_urand_next_max(rng, 5);
    (void)tr_urand_next_max(rng, 3);
}

static void randomize_tree_style(tr_unified_random_t *rng, int32_t width) {
    int32_t tree_style[4] = {0, 0, 0, 0};
    if (width == 4200) {
        (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.5 - (double)width * 0.25), tr_f64_to_i32((double)width * 0.5 + (double)width * 0.25));
        tree_style[0] = tr_urand_next_max(rng, 6);
        tree_style[1] = tr_urand_next_max(rng, 6);
        while (tree_style[1] == tree_style[0]) tree_style[1] = tr_urand_next_max(rng, 6);
        for (int i = 0; i < 2; i++) {
            if (tree_style[i] == 0 && tr_urand_next_max(rng, 3) != 0) tree_style[i] = 4;
        }
        return;
    }
    if (width == 6400) {
        (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.334 - (double)width * 0.2), tr_f64_to_i32((double)width * 0.334 + (double)width * 0.2));
        (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.667 - (double)width * 0.2), tr_f64_to_i32((double)width * 0.667 + (double)width * 0.2));
        tree_style[0] = tr_urand_next_max(rng, 6);
        tree_style[1] = tr_urand_next_max(rng, 6);
        tree_style[2] = tr_urand_next_max(rng, 6);
        while (tree_style[1] == tree_style[0]) tree_style[1] = tr_urand_next_max(rng, 6);
        while (tree_style[2] == tree_style[0] || tree_style[2] == tree_style[1]) tree_style[2] = tr_urand_next_max(rng, 6);
        for (int i = 0; i < 3; i++) {
            if (tree_style[i] == 0 && tr_urand_next_max(rng, 3) != 0) tree_style[i] = 4;
        }
        return;
    }
    (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.25 - (double)width * 0.15), tr_f64_to_i32((double)width * 0.25 + (double)width * 0.15));
    (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.5 - (double)width * 0.15), tr_f64_to_i32((double)width * 0.5 + (double)width * 0.15));
    (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.75 - (double)width * 0.15), tr_f64_to_i32((double)width * 0.75 + (double)width * 0.15));
    tree_style[0] = tr_urand_next_max(rng, 6);
    tree_style[1] = tr_urand_next_max(rng, 6);
    tree_style[2] = tr_urand_next_max(rng, 6);
    tree_style[3] = tr_urand_next_max(rng, 6);
    while (tree_style[1] == tree_style[0]) tree_style[1] = tr_urand_next_max(rng, 6);
    while (tree_style[2] == tree_style[0] || tree_style[2] == tree_style[1]) tree_style[2] = tr_urand_next_max(rng, 6);
    while (tree_style[3] == tree_style[0] || tree_style[3] == tree_style[1] || tree_style[3] == tree_style[2]) tree_style[3] = tr_urand_next_max(rng, 6);
    for (int i = 0; i < 4; i++) {
        if (tree_style[i] == 0 && tr_urand_next_max(rng, 3) != 0) tree_style[i] = 4;
    }
}

static void randomize_cave_backgrounds(tr_unified_random_t *rng, int32_t width) {
    int32_t style[4] = {0, 0, 0, 0};
    if (width == 4200) {
        (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.5 - (double)width * 0.25), tr_f64_to_i32((double)width * 0.5 + (double)width * 0.25));
        style[0] = tr_urand_next_max(rng, 8);
        style[1] = tr_urand_next_max(rng, 8);
        while (style[1] == style[0]) style[1] = tr_urand_next_max(rng, 8);
    } else if (width == 6400) {
        (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.334 - (double)width * 0.2), tr_f64_to_i32((double)width * 0.334 + (double)width * 0.2));
        (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.667 - (double)width * 0.2), tr_f64_to_i32((double)width * 0.667 + (double)width * 0.2));
        style[0] = tr_urand_next_max(rng, 8);
        style[1] = tr_urand_next_max(rng, 8);
        style[2] = tr_urand_next_max(rng, 8);
        while (style[1] == style[0]) style[1] = tr_urand_next_max(rng, 8);
        while (style[2] == style[0] || style[2] == style[1]) style[2] = tr_urand_next_max(rng, 8);
    } else {
        (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.25 - (double)width * 0.15), tr_f64_to_i32((double)width * 0.25 + (double)width * 0.15));
        (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.5 - (double)width * 0.15), tr_f64_to_i32((double)width * 0.5 + (double)width * 0.15));
        (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.75 - (double)width * 0.15), tr_f64_to_i32((double)width * 0.75 + (double)width * 0.15));
        style[0] = tr_urand_next_max(rng, 8);
        style[1] = tr_urand_next_max(rng, 8);
        style[2] = tr_urand_next_max(rng, 8);
        style[3] = tr_urand_next_max(rng, 8);
        while (style[1] == style[0]) style[1] = tr_urand_next_max(rng, 8);
        while (style[2] == style[0] || style[2] == style[1]) style[2] = tr_urand_next_max(rng, 8);
        while (style[3] == style[0] || style[3] == style[1] || style[3] == style[2]) style[3] = tr_urand_next_max(rng, 8);
    }
    (void)tr_urand_next_max(rng, 4);
    (void)tr_urand_next_max(rng, 3);
    (void)tr_urand_next_max(rng, 2);
}

static void reset_rng_prelude(tr_unified_random_t *rng, terrain_state_t *s) {
    int32_t width = s->width;
    int32_t height = s->height;
    int32_t jungle_hut = tr_urand_next_max(rng, 5);
    (void)jungle_hut;
    s->left_beach_end = 0;
    s->right_beach_start = 0;
    (void)tr_urand_next_max(rng, 2);
    (void)tr_urand_next_range(rng, 10, 200);
    double wind = 0.0;
    while (wind == 0.0) {
        /* One draw per statement: C leaves operand order unspecified. */
        float wf = (float)tr_urand_next_double(rng) * 0.35f;
        wind = wf * (float)(tr_urand_next_max(rng, 2) * 2 - 1);
    }
    int32_t list_count = 5;
    while (list_count > 0) {
        (void)tr_urand_next_max(rng, list_count);
        list_count--;
    }
    (void)tr_urand_next_range(rng, 86400 * 2, 86400 * 3);
    (void)tr_urand_next_range(rng, 8640, 86400);
    (void)tr_urand_next_max(rng, 2);
    (void)tr_urand_next_max(rng, 2);
    (void)tr_urand_next_max(rng, 2);
    (void)tr_urand_next_max(rng, 2);
    (void)tr_urand_next_max(rng, 2);
    (void)tr_urand_next_max(rng, INT32_MAX);
    randomize_tree_style(rng, width);
    randomize_cave_backgrounds(rng, width);
    randomize_backgrounds(rng);
    (void)tr_urand_next_max(rng, 9);
    int32_t dungeon_side = (tr_urand_next_max(rng, 2) == 0) ? -1 : 1;
    int32_t min_value = 15;
    int32_t max_value = 30;
    if (dungeon_side <= -1) {
        double pct = 1.0 - (double)tr_urand_next_range(rng, min_value, max_value) * 0.01;
        s->jungle_origin_x = tr_f64_to_i32((double)width * pct);
    } else {
        double pct = (double)tr_urand_next_range(rng, min_value, max_value) * 0.01;
        s->jungle_origin_x = tr_f64_to_i32((double)width * pct);
    }
    int32_t snow_center = tr_urand_next_max(rng, width);
    if (dungeon_side == 1) {
        while ((double)snow_center < (double)width * 0.6 || (double)snow_center > (double)width * 0.75) {
            snow_center = tr_urand_next_max(rng, width);
        }
    } else {
        while ((double)snow_center < (double)width * 0.25 || (double)snow_center > (double)width * 0.4) {
            snow_center = tr_urand_next_max(rng, width);
        }
    }
    int32_t snow_width = tr_urand_next_range(rng, 50, 90);
    double scale = (double)width / 4200.0;
    snow_width += tr_f64_to_i32((double)tr_urand_next_range(rng, 20, 40) * scale);
    snow_width += tr_f64_to_i32((double)tr_urand_next_range(rng, 20, 40) * scale);
    s->snow_origin_left = snow_center - snow_width;
    snow_width = tr_urand_next_range(rng, 50, 90);
    snow_width += tr_f64_to_i32((double)tr_urand_next_range(rng, 20, 40) * scale);
    snow_width += tr_f64_to_i32((double)tr_urand_next_range(rng, 20, 40) * scale);
    if (s->snow_origin_left < 0) s->snow_origin_left = 0;
    s->snow_origin_right = snow_center + snow_width;
    if (s->snow_origin_right > width) s->snow_origin_right = width;
    int32_t beach_center = 275 + 5 + 40;
    int32_t beach_range = 20;
    s->left_beach_end = tr_urand_next_range(rng, beach_center - beach_range, beach_center + beach_range);
    if (dungeon_side == 1) s->left_beach_end += 40;
    else s->left_beach_end += 20;
    s->right_beach_start = width - tr_urand_next_range(rng, beach_center - beach_range, beach_center + beach_range);
    if (dungeon_side == -1) s->right_beach_start -= 40;
    else s->right_beach_start -= 20;
    if (dungeon_side <= -1) {
        (void)tr_urand_next_range(rng, s->left_beach_end + 5, tr_f64_to_i32((double)width * 0.2));
    } else {
        (void)tr_urand_next_range(rng, tr_f64_to_i32((double)width * 0.8), s->right_beach_start - 5);
    }
    (void)height;
}

static void history_record(surface_history_t *h, double height) {
    h->heights[h->index] = height;
    h->index = (h->index + 1) % 500;
}

static double history_get(const surface_history_t *h, int idx) {
    return h->heights[(idx + h->index) % 500];
}

static void history_set(surface_history_t *h, int idx, double value) {
    h->heights[(idx + h->index) % 500] = value;
}

static void fill_column(tr_world_t *world, int32_t x, double world_surface, double rock_layer) {
    for (int32_t y = 0; (double)y < world_surface; y++) {
        size_t id = tr_tile_id(world, x, y);
        world->state[id].bits &= ~TR_STATE_ACTIVE;
        world->state[id].frame_x = -1;
        world->state[id].frame_y = -1;
    }
    for (int32_t y = tr_f64_to_i32(world_surface); y < world->height; y++) {
        size_t id = tr_tile_id(world, x, y);
        world->state[id].bits |= TR_STATE_ACTIVE;
        world->tile_type[id] = ((double)y < rock_layer) ? (uint16_t)0 : (uint16_t)1;
        world->state[id].frame_x = -1;
        world->state[id].frame_y = -1;
    }
}

static void retarget_column(tr_world_t *world, int32_t x, double world_surface) {
    if (x < 0 || x >= world->width) return;
    for (int32_t y = 0; (double)y < world_surface; y++) {
        size_t id = tr_tile_id(world, x, y);
        world->state[id].bits &= ~TR_STATE_ACTIVE;
        world->state[id].frame_x = -1;
        world->state[id].frame_y = -1;
    }
    for (int32_t y = tr_f64_to_i32(world_surface); y < world->height; y++) {
        size_t id = tr_tile_id(world, x, y);
        if (world->tile_type[id] != 1 || !tile_active(world, x, y)) {
            world->state[id].bits |= TR_STATE_ACTIVE;
            world->tile_type[id] = (uint16_t)0;
            world->state[id].frame_x = -1;
            world->state[id].frame_y = -1;
        }
    }
}

static double surface_offset(tr_unified_random_t *rng, enum terrain_feature_type feature) {
    double n = 0.0;
    switch (feature) {
    case TERRAIN_PLATEAU:
        while (tr_urand_next_range(rng, 0, 7) == 0) n += (double)tr_urand_next_range(rng, -1, 2);
        break;
    case TERRAIN_HILL:
        while (tr_urand_next_range(rng, 0, 4) == 0) n -= 1.0;
        while (tr_urand_next_range(rng, 0, 10) == 0) n += 1.0;
        break;
    case TERRAIN_DALE:
        while (tr_urand_next_range(rng, 0, 4) == 0) n += 1.0;
        while (tr_urand_next_range(rng, 0, 10) == 0) n -= 1.0;
        break;
    case TERRAIN_MOUNTAIN:
        while (tr_urand_next_range(rng, 0, 2) == 0) n -= 1.0;
        while (tr_urand_next_range(rng, 0, 6) == 0) n += 1.0;
        break;
    case TERRAIN_VALLEY:
        while (tr_urand_next_range(rng, 0, 2) == 0) n += 1.0;
        while (tr_urand_next_range(rng, 0, 5) == 0) n -= 1.0;
        break;
    }
    return n;
}

static void retarget_surface_history(tr_world_t *world, surface_history_t *history, int32_t target_x, double target_height) {
    for (int32_t i = 0; i < 250; i++) {
        if (history_get(history, 499) <= target_height) break;
        for (int32_t j = 0; j < 500 - i * 2; j++) {
            double n = history_get(history, 500 - j - 1);
            n -= 1.0;
            history_set(history, 500 - j - 1, n);
            if (n <= target_height) break;
        }
    }
    for (int32_t k = 0; k < 500; k++) {
        double world_surface = history_get(history, 500 - k - 1);
        retarget_column(world, target_x - k, world_surface);
    }
}

static void terrain_pass_with_state(tr_world_t *world, tr_unified_random_t *rng, terrain_state_t *s) {
    const int32_t flat_beach_padding = 5;
    enum terrain_feature_type feature = TERRAIN_PLATEAU;
    int32_t feature_time = 0;
    double surface = (double)world->height * 0.3;
    surface *= (double)tr_urand_next_range(rng, 90, 110) * 0.005;
    double rock = surface + (double)world->height * 0.2;
    rock *= (double)tr_urand_next_range(rng, 90, 110) * 0.01;
    double surface_low = surface;
    double surface_high = surface;
    double rock_low = rock;
    double rock_high = rock;
    double beach_surface_cap = (double)world->height * 0.23;
    surface_history_t history;
    memset(&history, 0, sizeof(history));
    feature_time = s->left_beach_end + flat_beach_padding;
    for (int32_t x = 0; x < world->width; x++) {
        if (surface < surface_low) surface_low = surface;
        if (surface > surface_high) surface_high = surface;
        if (rock < rock_low) rock_low = rock;
        if (rock > rock_high) rock_high = rock;
        if (feature_time <= 0) {
            feature = (enum terrain_feature_type)tr_urand_next_range(rng, 0, 5);
            feature_time = tr_urand_next_range(rng, 5, 40);
            if (feature == TERRAIN_PLATEAU) {
                feature_time *= tr_f64_to_i32((double)tr_urand_next_range(rng, 5, 30) * 0.2);
            }
        }
        feature_time--;
        if ((double)x > (double)world->width * 0.45 && (double)x < (double)world->width * 0.55 && (feature == TERRAIN_MOUNTAIN || feature == TERRAIN_VALLEY)) {
            feature = (enum terrain_feature_type)tr_urand_next_max(rng, 3);
        }
        if ((double)x > (double)world->width * 0.48 && (double)x < (double)world->width * 0.52) {
            feature = TERRAIN_PLATEAU;
        }
        surface += surface_offset(rng, feature);
        double min_surface = 0.17;
        double max_surface = 0.26;
        if (world->width <= 4200) {
            min_surface += 0.02;
        }
        if (x < s->left_beach_end + flat_beach_padding || x > s->right_beach_start - flat_beach_padding) {
            double lo = (double)world->height * min_surface;
            if (surface < lo) surface = lo;
            if (surface > beach_surface_cap) surface = beach_surface_cap;
        } else if (surface < (double)world->height * min_surface) {
            surface = (double)world->height * min_surface;
            feature_time = 0;
        } else if (surface > (double)world->height * max_surface) {
            surface = (double)world->height * max_surface;
            feature_time = 0;
        }
        while (tr_urand_next_range(rng, 0, 3) == 0) {
            rock += (double)tr_urand_next_range(rng, -2, 3);
        }
        if (rock < surface + (double)world->height * 0.06) rock += 1.0;
        if (rock > surface + (double)world->height * 0.35) rock -= 1.0;
        history_record(&history, surface);
        fill_column(world, x, surface, rock);
        if (x == s->right_beach_start - flat_beach_padding) {
            if (surface > beach_surface_cap) {
                retarget_surface_history(world, &history, x, beach_surface_cap);
            }
            feature = TERRAIN_PLATEAU;
            feature_time = world->width - x;
        }
    }
    double main_world_surface = tr_f64_to_i32(surface_high + 25.0);
    double main_rock_layer = rock_high;
    double quantized = tr_f64_to_i32((main_rock_layer - main_world_surface) / 6.0) * 6;
    main_rock_layer = tr_f64_to_i32(main_world_surface + quantized);
    int32_t water_line = tr_f64_to_i32(main_rock_layer + (double)world->height) / 2 + tr_urand_next_range(rng, -100, 20);
    int32_t lava_line = water_line + tr_urand_next_range(rng, 50, 80);
    int32_t min_gap = 20;
    if (rock_low < surface_high + (double)min_gap) {
        double middle = (rock_low + surface_high) / 2.0;
        double gap = rock_low - surface_high;
        if (gap < 0.0) gap = -gap;
        if (gap < (double)min_gap) gap = min_gap;
        rock_low = middle + gap / 2.0;
        surface_high = middle - gap / 2.0;
    }
    s->world_surface = main_world_surface;
    s->world_surface_low = surface_low;
    s->world_surface_high = surface_high;
    s->rock_layer = main_rock_layer;
    s->rock_layer_low = rock_low;
    s->rock_layer_high = rock_high;
    s->water_line = water_line;
    s->lava_line = lava_line;
}

void tr_worldgen_terrain_pass(tr_world_t *world, int32_t seed) {
    tr_world_clear(world);
    tr_unified_random_t rng;
    tr_urand_init(&rng, seed);
    terrain_state_t s;
    memset(&s, 0, sizeof(s));
    s.width = world->width;
    s.height = world->height;
    reset_rng_prelude(&rng, &s);
    terrain_pass_with_state(world, &rng, &s);
}

static point_t random_world_point(tr_unified_random_t *rng, int32_t width, int32_t height, int32_t top, int32_t right, int32_t bottom, int32_t left) {
    point_t p;
    p.x = tr_urand_next_range(rng, left, width - right);
    p.y = tr_urand_next_range(rng, top, height - bottom);
    return p;
}

static int32_t scaled_world_width_value(int32_t value, int32_t width) {
    return tr_f64_to_i32(((double)width / 4200.0) * (double)value);
}

static int32_t surface_map_create(surface_map_t *map, tr_world_t *world, double world_surface, int32_t start_x, int32_t map_width) {
    map->x = start_x;
    map->width = map_width;
    map->heights = (int16_t *)calloc((size_t)map_width, sizeof(int16_t));
    if (!map->heights) return -1;
    int32_t scan = world->height / 2;
    for (int32_t x = start_x; x < start_x + map_width; x++) {
        bool found = false;
        int32_t surface_y = 0;
        for (int32_t y = 50; y < 50 + scan; y++) {
            if (tile_active(world, x, y)) {
                if (!found) {
                    surface_y = y;
                    found = true;
                }
            }
            if (!found) {
                surface_y = scan + 50;
            }
        }
        (void)world_surface;
        map->heights[x - start_x] = tr_i32_to_i16(surface_y);
    }
    return 0;
}

static void surface_map_free(surface_map_t *map) {
    free(map->heights);
    map->heights = NULL;
    map->x = 0;
    map->width = 0;
}

static int32_t surface_height(const surface_map_t *map, int32_t absolute_x) {
    return (int32_t)map->heights[absolute_x - map->x];
}

static void place_curved_line(tr_world_t *world, point_t start, point_t end, point_t anchor_offset, const surface_map_t *surface, const rect_t *area) {
    point_t p;
    p.x = (start.x + end.x) / 2 + anchor_offset.x;
    p.y = (start.y + end.y) / 2 + anchor_offset.y;
    double step = 0.5 / (double)(end.x - start.x);
    point_t previous = {-1, -1};
    for (double amount = 0.0; amount <= 1.0; amount += step) {
        double ax = (double)start.x + ((double)p.x - (double)start.x) * amount;
        double ay = (double)start.y + ((double)p.y - (double)start.y) * amount;
        double bx = (double)p.x + ((double)end.x - (double)p.x) * amount;
        double by = (double)p.y + ((double)end.y - (double)p.y) * amount;
        point_t q;
        volatile double qx_delta = (bx - ax) * amount;
        volatile double qy_delta = (by - ay) * amount;
        q.x = tr_f64_to_i32(ax + qx_delta);
        q.y = tr_f64_to_i32(ay + qy_delta);
        if (q.x == previous.x && q.y == previous.y) {
            continue;
        }
        previous = q;
        int32_t distance = area->width / 2 - abs(q.x - (area->left + area->width / 2));
        int32_t bottom = surface_height(surface, q.x) + tr_f64_to_i32(sqrt((double)distance) * 3.0);
        for (int32_t y = q.y - 10; y < q.y; y++) {
            size_t id = tr_tile_id(world, q.x, y);
            if (tile_active(world, q.x, y) && world->tile_type[id] != 53) {
                tr_tile_clear(world, id);
            }
        }
        for (int32_t y = q.y; y < bottom; y++) {
            tr_tile_reset_to_type(world, tr_tile_id(world, q.x, y), (uint16_t)53);
        }
    }
}

static void place_hill(tr_world_t *world, tr_unified_random_t *rng, int32_t start_x, int32_t end_x, double scale, int32_t wind_left, const surface_map_t *surface, const rect_t *area) {
    point_t start = {start_x, surface_height(surface, start_x)};
    point_t end = {end_x, surface_height(surface, end_x)};
    point_t mid = {(start.x + end.x) / 2, (start.y + end.y) / 2 - tr_f64_to_i32(35.0 * scale)};
    int32_t max_offset = (end.x - mid.x) / 4;
    int32_t min_offset = (end.x - mid.x) / 16;
    if (wind_left) {
        mid.x -= tr_urand_next_range(rng, min_offset, max_offset + 1);
    } else {
        mid.x += tr_urand_next_range(rng, min_offset, max_offset + 1);
    }
    point_t down = {0, tr_f64_to_i32(scale * 12.0)};
    point_t up = {down.x / -2, down.y / -2};
    place_curved_line(world, start, mid, wind_left ? down : up, surface, area);
    place_curved_line(world, mid, end, wind_left ? up : down, surface, area);
}

static void place_single_dune(tr_world_t *world, tr_unified_random_t *rng, const rect_t *area, const surface_map_t *surface, int32_t wind_left) {
    int32_t count = tr_urand_next_max(rng, 3) + 8;
    for (int32_t i = 0; i < count - 1; i++) {
        int32_t hill_width = tr_f64_to_i32(2.0 / (double)count * (double)area->width);
        int32_t center = tr_f64_to_i32((double)i / (double)count * (double)area->width + (double)area->left) + hill_width * 2 / 5;
        center += tr_urand_next_range(rng, -5, 6);
        double t = (double)i / (double)(count - 2);
        double curve = 1.0 - fabs(t - 0.5) * 2.0;
        place_hill(world, rng, center - hill_width / 2, center + hill_width / 2, curve * 0.3 + 0.2, wind_left, surface, area);
    }
    int32_t large_count = tr_urand_next_max(rng, 2) + 1;
    for (int32_t i = 0; i < large_count; i++) {
        int32_t hill_width = area->width / 2;
        int32_t x = area->left + area->width / 2;
        x += tr_urand_next_range(rng, -10, 11);
        place_hill(world, rng, x - hill_width / 2, x + hill_width / 2, 0.8, wind_left, surface, area);
    }
}

static void place_dunes_biome(tr_world_t *world, tr_unified_random_t *rng, terrain_state_t *s, point_t origin) {
    int32_t height1 = tr_urand_next_range(rng, 60, 100);
    int32_t height2 = tr_urand_next_range(rng, 60, 100);
    int32_t width1 = tr_urand_next_range(rng, 150, 251);
    int32_t width2 = tr_urand_next_range(rng, 150, 251);
    rect_t areas[2] = {
        {origin.x - width1 / 2 + 30 - width1 / 2, origin.y - height1 / 2, width1, height1},
        {origin.x - 30, origin.y - height2 / 2, width2, height2},
    };
    int32_t wind_left[2] = {
        tr_urand_next_max(rng, 2) == 0,
        tr_urand_next_max(rng, 2) == 0,
    };
    surface_map_t surfaces[2];
    memset(surfaces, 0, sizeof(surfaces));
    for (int32_t i = 0; i < 2; i++) {
        if (surface_map_create(&surfaces[i], world, s->world_surface, areas[i].left - 20, areas[i].width + 40) != 0) {
            for (int32_t j = 0; j < i; j++) surface_map_free(&surfaces[j]);
            return;
        }
    }
    for (int32_t i = 0; i < 2; i++) {
        place_single_dune(world, rng, &areas[i], &surfaces[i], wind_left[i]);
    }
    for (int32_t i = 0; i < 2; i++) {
        surface_map_free(&surfaces[i]);
    }
}

static void dungeon_setup_pass_rng(tr_unified_random_t *rng, terrain_state_t *s) {
    s->dungeon_style = tr_urand_next_max(rng, 3);
    (void)s->dungeon_style;
    (void)tr_urand_next_max(rng, 3);
    (void)tr_urand_next_max(rng, 3);
    (void)tr_urand_next(rng);
}

static void dunes_and_pyramid_locations_pass(tr_world_t *world, tr_unified_random_t *rng, terrain_state_t *s) {
    dungeon_setup_pass_rng(rng, s);
    int32_t min_count = scaled_world_width_value(1, world->width);
    int32_t max_count = scaled_world_width_value(2, world->width);
    int32_t count = tr_urand_next_range(rng, min_count, max_count + 1);
    double chance_of_pyramid = 0.8;
    double width_scale = (double)world->width / 4200.0;
    s->num_pyr = 0;
    for (int32_t i = 0; i < count; i++) {
        point_t origin = {0, 0};
        bool placed = false;
        int32_t attempts = 0;
        while (!placed) {
            origin = random_world_point(rng, world->width, world->height, 0, 500, 0, 500);
            bool near_jungle = abs(origin.x - s->jungle_origin_x) < tr_f64_to_i32(600.0 * width_scale);
            bool near_center = abs(origin.x - world->width / 2) < 300;
            bool near_snow = origin.x > s->snow_origin_left - 300 && origin.x < s->snow_origin_right + 300;
            attempts++;
            if (attempts >= world->width) {
                near_jungle = false;
            }
            if (attempts >= world->width * 2) {
                near_snow = false;
            }
            placed = !(near_jungle || near_center || near_snow);
        }
        place_dunes_biome(world, rng, s, origin);
        if (tr_urand_next_double(rng) <= chance_of_pyramid) {
            int32_t x = tr_urand_next_range(rng, origin.x - 200, origin.x + 200);
            for (int32_t y = 0; y < world->height; y++) {
                if (tile_active(world, x, y)) {
                    s->num_pyr++;
                    break;
                }
            }
        }
    }
}

void tr_worldgen_run_passes(tr_world_t *world, int32_t seed, int32_t last_pass_index) {
    tr_world_clear(world);
    tr_unified_random_t rng;
    tr_urand_init(&rng, seed);
    terrain_state_t s;
    memset(&s, 0, sizeof(s));
    s.width = world->width;
    s.height = world->height;
    reset_rng_prelude(&rng, &s);
    terrain_pass_with_state(world, &rng, &s);
    if (last_pass_index >= 1) {
        dunes_and_pyramid_locations_pass(world, &rng, &s);
    }
}
