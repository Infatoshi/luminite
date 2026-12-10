#ifndef TERRARIA_GEN_SHAPE_H
#define TERRARIA_GEN_SHAPE_H

#include <stdint.h>

#include "terraria/gen_action.h"
#include "terraria/worldgen_sim.h"

enum {
    TR_GEN_SHAPE_NONE = 0,
    TR_GEN_SHAPE_CIRCLE,
    TR_GEN_SHAPE_RECTANGLE,
    TR_GEN_SHAPE_TAIL,
    TR_GEN_SHAPE_MOD_ALL,
    TR_GEN_SHAPE_MOD_OUTER_OUTLINE,
    TR_GEN_SHAPE_SLIME,
    TR_GEN_SHAPE_MOUND,
    TR_GEN_SHAPE_INNER_OUTLINE,
    TR_GEN_SHAPE_RUNNER,
    TR_GEN_SHAPE_BRANCH,
    TR_GEN_SHAPE_ROOT
};

typedef struct {
    uint8_t kind;
    uint8_t quit_on_fail;
    int32_t output_slot;
    int32_t horiz_radius;
    int32_t vert_radius;
    int32_t area_x;
    int32_t area_y;
    int32_t area_w;
    int32_t area_h;
    double tail_width;
    double tail_end_x;
    double tail_end_y;
    int32_t data_slot;
    uint8_t use_diagonals;
    uint8_t use_interior;
    double scale_x;
    double scale_y;
    double strength;
    int32_t steps;
    double vel_x;
    double vel_y;
    double angle;
    double distance;
    double start_size;
    double end_size;
    int32_t offset_x;
    int32_t offset_y;
    int32_t *ep_x;
    int32_t *ep_y;
    int32_t *ep_n;
    int32_t ep_cap;
} tr_gen_shape_t;

void tr_gen_shape_init(tr_gen_shape_t *s);
int tr_gen_shape_circle(tr_gen_shape_t *s, int32_t radius);
int tr_gen_shape_circle_hv(tr_gen_shape_t *s, int32_t horizontal_radius,
                           int32_t vertical_radius);
int tr_gen_shape_rectangle(tr_gen_shape_t *s, int32_t width, int32_t height);
int tr_gen_shape_rectangle_area(tr_gen_shape_t *s, int32_t x, int32_t y,
                                int32_t width, int32_t height);
int tr_gen_shape_tail(tr_gen_shape_t *s, double width, double end_x, double end_y);
int tr_gen_shape_mod_all(tr_gen_shape_t *s, int32_t data_slot);
int tr_gen_shape_mod_outer_outline(tr_gen_shape_t *s, int32_t data_slot);
int tr_gen_shape_mod_outer_outline_ex(tr_gen_shape_t *s, int32_t data_slot,
                                      int use_diagonals, int use_interior);
int tr_gen_shape_output(tr_gen_shape_t *s, int32_t slot);
int tr_gen_shape_quit_on_fail(tr_gen_shape_t *s, int value);
int tr_gen_shape_slime(tr_gen_shape_t *s, int32_t radius);
int tr_gen_shape_slime_scaled(tr_gen_shape_t *s, int32_t radius, double x_scale,
                              double y_scale);
int tr_gen_shape_mound(tr_gen_shape_t *s, int32_t half_width, int32_t height);
int tr_gen_shape_mod_inner_outline(tr_gen_shape_t *s, int32_t data_slot);
int tr_gen_shape_mod_inner_outline_ex(tr_gen_shape_t *s, int32_t data_slot,
                                      int use_diagonals);
int tr_gen_shape_runner(tr_gen_shape_t *s, double strength, int32_t steps,
                        double vel_x, double vel_y);
int tr_gen_shape_branch(tr_gen_shape_t *s, double angle, double distance);
int tr_gen_shape_branch_endpoints(tr_gen_shape_t *s, int32_t *xs, int32_t *ys,
                                  int32_t *count, int32_t cap);
int tr_gen_shape_root(tr_gen_shape_t *s, double angle, double distance);

/* 1 oracle true, 0 oracle false, negative native error. */
int tr_gen_shape_perform(tr_worldgen_sim_t *sim, const tr_gen_shape_t *shape,
                         const tr_gen_action_t *action, int32_t origin_x,
                         int32_t origin_y);

#endif
