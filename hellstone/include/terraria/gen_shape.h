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
    TR_GEN_SHAPE_MOD_OUTER_OUTLINE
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

/* 1 oracle true, 0 oracle false, negative native error. */
int tr_gen_shape_perform(tr_worldgen_sim_t *sim, const tr_gen_shape_t *shape,
                         const tr_gen_action_t *action, int32_t origin_x,
                         int32_t origin_y);

#endif
