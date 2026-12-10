#include "terraria/gen_shape.h"

#include <math.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/shape_data.h"

enum {
    SITE_SHAPE_RUNNER = 2020,
    SITE_SHAPE_BRANCH_SIGN = 2021,
    SITE_SHAPE_BRANCH_ANGLE = 2022,
    SITE_SHAPE_ROOT_A = 2023,
    SITE_SHAPE_ROOT_B = 2024
};

enum {
    TR_PLOT_COUNT = 1,
    TR_PLOT_TALE = 2,
    TR_PLOT_UNIT = 3
};

static const int32_t k_outer_offsets[16] = {
    1, 0,
    -1, 0,
    0, 1,
    0, -1,
    1, 1,
    1, -1,
    -1, 1,
    -1, -1
};

typedef struct {
    tr_worldgen_sim_t *sim;
    const tr_gen_shape_t *shape;
    const tr_gen_action_t *action;
    int32_t origin_x;
    int32_t origin_y;
    int32_t length;
    int32_t cur_length;
    double start_x;
    double start_y;
    double perp_x;
    double perp_y;
    double half_width;
} tr_plot_ctx_t;

void tr_gen_shape_init(tr_gen_shape_t *s)
{
    if (s == NULL)
        return;
    memset(s, 0, sizeof(*s));
    s->output_slot = -1;
    s->data_slot = -1;
}

int tr_gen_shape_circle(tr_gen_shape_t *s, int32_t radius)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_CIRCLE;
    s->horiz_radius = radius;
    s->vert_radius = radius;
    return TR_WG_OK;
}

int tr_gen_shape_circle_hv(tr_gen_shape_t *s, int32_t horizontal_radius,
                           int32_t vertical_radius)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_CIRCLE;
    s->horiz_radius = horizontal_radius;
    s->vert_radius = vertical_radius;
    return TR_WG_OK;
}

int tr_gen_shape_rectangle(tr_gen_shape_t *s, int32_t width, int32_t height)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_RECTANGLE;
    s->area_x = 0;
    s->area_y = 0;
    s->area_w = width;
    s->area_h = height;
    return TR_WG_OK;
}

int tr_gen_shape_rectangle_area(tr_gen_shape_t *s, int32_t x, int32_t y,
                                int32_t width, int32_t height)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_RECTANGLE;
    s->area_x = x;
    s->area_y = y;
    s->area_w = width;
    s->area_h = height;
    return TR_WG_OK;
}

int tr_gen_shape_tail(tr_gen_shape_t *s, double width, double end_x, double end_y)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_TAIL;
    s->tail_width = width * 16.0;
    s->tail_end_x = end_x * 16.0;
    s->tail_end_y = end_y * 16.0;
    return TR_WG_OK;
}

int tr_gen_shape_mod_all(tr_gen_shape_t *s, int32_t data_slot)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_MOD_ALL;
    s->data_slot = data_slot;
    return TR_WG_OK;
}

int tr_gen_shape_mod_outer_outline(tr_gen_shape_t *s, int32_t data_slot)
{
    return tr_gen_shape_mod_outer_outline_ex(s, data_slot, 1, 0);
}

int tr_gen_shape_mod_outer_outline_ex(tr_gen_shape_t *s, int32_t data_slot,
                                      int use_diagonals, int use_interior)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_MOD_OUTER_OUTLINE;
    s->data_slot = data_slot;
    s->use_diagonals = use_diagonals ? 1u : 0u;
    s->use_interior = use_interior ? 1u : 0u;
    return TR_WG_OK;
}

int tr_gen_shape_output(tr_gen_shape_t *s, int32_t slot)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    s->output_slot = slot;
    return TR_WG_OK;
}

int tr_gen_shape_quit_on_fail(tr_gen_shape_t *s, int value)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    s->quit_on_fail = value ? 1u : 0u;
    return TR_WG_OK;
}

int tr_gen_shape_slime(tr_gen_shape_t *s, int32_t radius)
{
    return tr_gen_shape_slime_scaled(s, radius, 1.0, 1.0);
}

int tr_gen_shape_slime_scaled(tr_gen_shape_t *s, int32_t radius, double x_scale,
                              double y_scale)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_SLIME;
    s->horiz_radius = radius;
    s->scale_x = x_scale;
    s->scale_y = y_scale;
    return TR_WG_OK;
}

int tr_gen_shape_mound(tr_gen_shape_t *s, int32_t half_width, int32_t height)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_MOUND;
    s->horiz_radius = half_width;
    s->vert_radius = height;
    return TR_WG_OK;
}

int tr_gen_shape_mod_inner_outline(tr_gen_shape_t *s, int32_t data_slot)
{
    return tr_gen_shape_mod_inner_outline_ex(s, data_slot, 1);
}

int tr_gen_shape_mod_inner_outline_ex(tr_gen_shape_t *s, int32_t data_slot,
                                      int use_diagonals)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_INNER_OUTLINE;
    s->data_slot = data_slot;
    s->use_diagonals = use_diagonals ? 1u : 0u;
    return TR_WG_OK;
}

int tr_gen_shape_runner(tr_gen_shape_t *s, double strength, int32_t steps,
                        double vel_x, double vel_y)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_RUNNER;
    s->strength = strength;
    s->steps = steps;
    s->vel_x = vel_x;
    s->vel_y = vel_y;
    return TR_WG_OK;
}

int tr_gen_shape_branch(tr_gen_shape_t *s, double angle, double distance)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_BRANCH;
    s->offset_x = tr_f64_to_i32(cos(angle) * distance);
    s->offset_y = tr_f64_to_i32(sin(angle) * distance);
    return TR_WG_OK;
}

int tr_gen_shape_branch_endpoints(tr_gen_shape_t *s, int32_t *xs, int32_t *ys,
                                  int32_t *count, int32_t cap)
{
    if (s == NULL || xs == NULL || ys == NULL || count == NULL || cap <= 0)
        return TR_WG_ERR_INVAL;
    s->ep_x = xs;
    s->ep_y = ys;
    s->ep_n = count;
    s->ep_cap = cap;
    return TR_WG_OK;
}

int tr_gen_shape_root(tr_gen_shape_t *s, double angle, double distance)
{
    if (s == NULL)
        return TR_WG_ERR_INVAL;
    tr_gen_shape_init(s);
    s->kind = (uint8_t)TR_GEN_SHAPE_ROOT;
    s->angle = angle;
    s->distance = distance;
    s->start_size = 4.0;
    s->end_size = 1.0;
    return TR_WG_OK;
}

static int unit_apply_shape(tr_plot_ctx_t *ctx, int32_t x, int32_t y)
{
    int rc;
    int32_t rx;
    int32_t ry;

    if (ctx->shape->output_slot >= 0) {
        rx = (int32_t)((uint32_t)x - (uint32_t)ctx->origin_x);
        ry = (int32_t)((uint32_t)y - (uint32_t)ctx->origin_y);
        rc = tr_shape_data_add(ctx->sim, ctx->shape->output_slot, rx, ry);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = tr_gen_action_apply(ctx->sim, ctx->action, ctx->origin_x, ctx->origin_y,
                             x, y);
    if (rc < 0)
        return rc;
    if (rc == 0 && ctx->shape->quit_on_fail)
        return 0;
    return 1;
}

static int32_t i32_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t i32_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t i32_abs(int32_t v)
{
    if (v < 0)
        return (int32_t)(0u - (uint32_t)v);
    return v;
}

static void swap_i32(int32_t *a, int32_t *b)
{
    int32_t t;

    t = *a;
    *a = *b;
    *b = t;
}

static void to_tile(double x, double y, int32_t *tx, int32_t *ty)
{
    *tx = tr_f64_to_i32(x) >> 4;
    *ty = tr_f64_to_i32(y) >> 4;
}

static int plot_line(tr_plot_ctx_t *ctx, int32_t x0, int32_t y0, int32_t x1,
                     int32_t y1, int jump, int kind);

static int plot_one(tr_plot_ctx_t *ctx, int32_t x, int32_t y, int kind)
{
    double num;
    int32_t px2;
    int32_t py2;
    int32_t px3;
    int32_t py3;
    int32_t start_tx;
    int32_t start_ty;
    int32_t ox2;
    int32_t oy2;
    int32_t ox3;
    int32_t oy3;

    switch (kind) {
    case TR_PLOT_COUNT:
        ctx->length++;
        return 1;
    case TR_PLOT_TALE:
        if (ctx->length == 0)
            return TR_WG_ERR_INVAL;
        num = 1.0 - (double)ctx->cur_length / (double)ctx->length;
        ctx->cur_length++;
        to_tile(ctx->start_x - ctx->perp_x * ctx->half_width * num,
                ctx->start_y - ctx->perp_y * ctx->half_width * num, &px2, &py2);
        to_tile(ctx->start_x + ctx->perp_x * ctx->half_width * num,
                ctx->start_y + ctx->perp_y * ctx->half_width * num, &px3, &py3);
        to_tile(ctx->start_x, ctx->start_y, &start_tx, &start_ty);
        ox2 = i32_sub(px2, start_tx);
        oy2 = i32_sub(py2, start_ty);
        ox3 = i32_sub(px3, start_tx);
        oy3 = i32_sub(py3, start_ty);
        return plot_line(ctx, i32_add(x, ox2), i32_add(y, oy2), i32_add(x, ox3),
                         i32_add(y, oy3), 0, TR_PLOT_UNIT);
    case TR_PLOT_UNIT:
        return unit_apply_shape(ctx, x, y);
    default:
        return TR_WG_ERR_INVAL;
    }
}

static int plot_line(tr_plot_ctx_t *ctx, int32_t x0, int32_t y0, int32_t x1,
                     int32_t y1, int jump, int kind)
{
    int flag;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t i;
    int rc;

    if (x0 == x1 && y0 == y1)
        return plot_one(ctx, x0, y0, kind);

    flag = i32_abs(y1 - y0) > i32_abs(x1 - x0) ? 1 : 0;
    if (flag) {
        swap_i32(&x0, &y0);
        swap_i32(&x1, &y1);
    }
    num = i32_abs(x1 - x0);
    num2 = i32_abs(y1 - y0);
    num3 = num / 2;
    num4 = y0;
    num5 = (x0 < x1) ? 1 : -1;
    num6 = (y0 < y1) ? 1 : -1;
    for (i = x0; i != x1; i += num5) {
        if (flag)
            rc = plot_one(ctx, num4, i, kind);
        else
            rc = plot_one(ctx, i, num4, kind);
        if (rc < 0)
            return rc;
        if (rc == 0)
            return 0;
        num3 -= num2;
        if (num3 >= 0)
            continue;
        num4 += num6;
        if (!jump) {
            if (flag)
                rc = plot_one(ctx, num4, i, kind);
            else
                rc = plot_one(ctx, i, num4, kind);
            if (rc < 0)
                return rc;
            if (rc == 0)
                return 0;
        }
        num3 += num;
    }
    return 1;
}

static int perform_circle(tr_plot_ctx_t *ctx)
{
    const tr_gen_shape_t *s;
    int32_t num;
    int32_t i;
    int32_t j;
    int32_t num3;
    int32_t rp;
    double num2;
    int rc;

    s = ctx->shape;
    if (s->vert_radius == 0) {
        if (s->horiz_radius != 0)
            return TR_WG_ERR_INVAL;
        return unit_apply_shape(ctx, ctx->origin_x, ctx->origin_y);
    }
    rp = i32_add(s->horiz_radius, 1);
    num = (int32_t)((uint32_t)rp * (uint32_t)rp);
    for (i = i32_sub(ctx->origin_y, s->vert_radius);
         i <= i32_add(ctx->origin_y, s->vert_radius); i = i32_add(i, 1)) {
        num2 = (double)s->horiz_radius / (double)s->vert_radius
            * (double)i32_sub(i, ctx->origin_y);
        num3 = tr_f64_to_i32(sqrt((double)num - num2 * num2));
        if (num3 > s->horiz_radius)
            num3 = s->horiz_radius;
        for (j = i32_sub(ctx->origin_x, num3);
             j <= i32_add(ctx->origin_x, num3); j = i32_add(j, 1)) {
            rc = unit_apply_shape(ctx, j, i);
            if (rc < 0)
                return rc;
            if (rc == 0)
                return 0;
        }
    }
    return 1;
}

static int perform_rectangle(tr_plot_ctx_t *ctx)
{
    const tr_gen_shape_t *s;
    int32_t i;
    int32_t j;
    int32_t x0;
    int32_t x1;
    int32_t y0;
    int32_t y1;
    int rc;

    s = ctx->shape;
    x0 = i32_add(ctx->origin_x, s->area_x);
    x1 = i32_add(x0, s->area_w);
    y0 = i32_add(ctx->origin_y, s->area_y);
    y1 = i32_add(y0, s->area_h);
    for (i = x0; i < x1; i = i32_add(i, 1)) {
        for (j = y0; j < y1; j = i32_add(j, 1)) {
            rc = unit_apply_shape(ctx, i, j);
            if (rc < 0)
                return rc;
            if (rc == 0)
                return 0;
        }
    }
    return 1;
}

static int perform_tail(tr_plot_ctx_t *ctx)
{
    const tr_gen_shape_t *s;
    double start_x;
    double start_y;
    double vx;
    double vy;
    double len;
    int32_t p0x;
    int32_t p0y;
    int32_t p1x;
    int32_t p1y;
    int rc;

    s = ctx->shape;
    start_x = (double)(int32_t)((uint32_t)ctx->origin_x << 4);
    start_y = (double)(int32_t)((uint32_t)ctx->origin_y << 4);
    vx = s->tail_end_x;
    vy = s->tail_end_y;
    len = sqrt(vx * vx + vy * vy);
    if (len == 0.0)
        return TR_WG_ERR_INVAL;
    ctx->start_x = start_x;
    ctx->start_y = start_y;
    ctx->perp_x = -(vy / len);
    ctx->perp_y = vx / len;
    ctx->half_width = s->tail_width / 2.0;
    ctx->length = 0;
    ctx->cur_length = 0;
    to_tile(start_x, start_y, &p0x, &p0y);
    to_tile(start_x + vx, start_y + vy, &p1x, &p1y);
    rc = plot_line(ctx, p0x, p0y, p1x, p1y, 1, TR_PLOT_COUNT);
    if (rc < 0)
        return rc;
    ctx->length--;
    if (ctx->length <= 0)
        return TR_WG_ERR_INVAL;
    return plot_line(ctx, p0x, p0y, p1x, p1y, 1, TR_PLOT_TALE);
}

static int perform_mod_all(tr_plot_ctx_t *ctx)
{
    const tr_point16_t *pts;
    int32_t n;
    int32_t i;
    int rc;

    rc = tr_shape_data_view(ctx->sim, ctx->shape->data_slot, &pts, &n);
    if (rc != TR_WG_OK)
        return rc;
    for (i = 0; i < n; i++) {
        rc = unit_apply_shape(ctx, i32_add((int32_t)pts[i].x, ctx->origin_x),
                              i32_add((int32_t)pts[i].y, ctx->origin_y));
        if (rc < 0)
            return rc;
        if (rc == 0)
            return 0;
    }
    return 1;
}

static int perform_outer_outline(tr_plot_ctx_t *ctx)
{
    const tr_gen_shape_t *s;
    const tr_point16_t *pts;
    int32_t n;
    int32_t i;
    int32_t k;
    int32_t num;
    int present;
    int rc;

    s = ctx->shape;
    rc = tr_shape_data_view(ctx->sim, s->data_slot, &pts, &n);
    if (rc != TR_WG_OK)
        return rc;
    num = s->use_diagonals ? 16 : 8;
    for (i = 0; i < n; i++) {
        if (s->use_interior) {
            rc = unit_apply_shape(ctx, i32_add((int32_t)pts[i].x, ctx->origin_x),
                                  i32_add((int32_t)pts[i].y, ctx->origin_y));
            if (rc < 0)
                return rc;
            if (rc == 0)
                return 0;
        }
        for (k = 0; k < num; k += 2) {
            rc = tr_shape_data_contains(ctx->sim, s->data_slot,
                                        i32_add((int32_t)pts[i].x,
                                                k_outer_offsets[k]),
                                        i32_add((int32_t)pts[i].y,
                                                k_outer_offsets[k + 1]),
                                        &present);
            if (rc != TR_WG_OK)
                return rc;
            if (present)
                continue;
            rc = unit_apply_shape(ctx,
                                  i32_add(i32_add(ctx->origin_x,
                                                  (int32_t)pts[i].x),
                                          k_outer_offsets[k]),
                                  i32_add(i32_add(ctx->origin_y,
                                                  (int32_t)pts[i].y),
                                          k_outer_offsets[k + 1]));
            if (rc < 0)
                return rc;
            if (rc == 0)
                return 0;
        }
    }
    return 1;
}

static double min_d(double a, double b)
{
    if (a < b)
        return a;
    return b;
}

static int32_t max_i32(int32_t a, int32_t b)
{
    if (a > b)
        return a;
    return b;
}

static int32_t min_i32(int32_t a, int32_t b)
{
    if (a < b)
        return a;
    return b;
}

static double clamp_d(double value, double min_v, double max_v)
{
    value = (value > max_v) ? max_v : value;
    value = (value < min_v) ? min_v : value;
    return value;
}

static double lerp_d(double a, double b, double t)
{
    return a + (b - a) * t;
}

static double next_float_d(tr_rng_stream_t *rng, uint32_t site)
{
    float f;

    f = (float)tr_rng_next_double(rng, site);
    return (double)f;
}

static int perform_slime(tr_plot_ctx_t *ctx)
{
    const tr_gen_shape_t *s;
    double num;
    int32_t num2;
    int32_t i;
    int32_t j;
    int32_t num4;
    int32_t rp;
    double num3;
    int rc;

    s = ctx->shape;
    num = (double)s->horiz_radius;
    rp = i32_add(s->horiz_radius, 1);
    num2 = (int32_t)((uint32_t)rp * (uint32_t)rp);
    for (i = i32_sub(ctx->origin_y, tr_f64_to_i32(num * s->scale_y));
         i <= ctx->origin_y; i = i32_add(i, 1)) {
        num3 = (double)i32_sub(i, ctx->origin_y) / s->scale_y;
        num4 = tr_f64_to_i32(min_d((double)s->horiz_radius * s->scale_x,
                                   s->scale_x * sqrt((double)num2 - num3 * num3)));
        for (j = i32_sub(ctx->origin_x, num4);
             j <= i32_add(ctx->origin_x, num4); j = i32_add(j, 1)) {
            rc = unit_apply_shape(ctx, j, i);
            if (rc < 0)
                return rc;
            if (rc == 0)
                return 0;
        }
    }
    for (i = i32_add(ctx->origin_y, 1);
         i <= i32_sub(i32_add(ctx->origin_y,
                              tr_f64_to_i32(num * s->scale_y * 0.5)),
                      1);
         i = i32_add(i, 1)) {
        num3 = (double)i32_sub(i, ctx->origin_y) * (2.0 / s->scale_y);
        num4 = tr_f64_to_i32(min_d((double)s->horiz_radius * s->scale_x,
                                   s->scale_x * sqrt((double)num2 - num3 * num3)));
        for (j = i32_sub(ctx->origin_x, num4);
             j <= i32_add(ctx->origin_x, num4); j = i32_add(j, 1)) {
            rc = unit_apply_shape(ctx, j, i);
            if (rc < 0)
                return rc;
            if (rc == 0)
                return 0;
        }
    }
    return 1;
}

static int perform_mound(tr_plot_ctx_t *ctx)
{
    const tr_gen_shape_t *s;
    double num;
    int32_t i;
    int32_t j;
    int32_t num2;
    int rc;

    s = ctx->shape;
    num = (double)s->horiz_radius;
    for (i = -s->horiz_radius; i <= s->horiz_radius; i = i32_add(i, 1)) {
        num2 = min_i32(s->vert_radius,
                       tr_f64_to_i32((-(double)(s->vert_radius + 1) / (num * num))
                                     * ((double)i + num) * ((double)i - num)));
        for (j = 0; j < num2; j = i32_add(j, 1)) {
            rc = unit_apply_shape(ctx, i32_add(i, ctx->origin_x),
                                  i32_sub(ctx->origin_y, j));
            if (rc < 0)
                return rc;
            if (rc == 0)
                return 0;
        }
    }
    return 1;
}

static int perform_inner_outline(tr_plot_ctx_t *ctx)
{
    const tr_gen_shape_t *s;
    const tr_point16_t *pts;
    int32_t n;
    int32_t i;
    int32_t k;
    int32_t num;
    int present;
    int flag;
    int rc;

    s = ctx->shape;
    rc = tr_shape_data_view(ctx->sim, s->data_slot, &pts, &n);
    if (rc != TR_WG_OK)
        return rc;
    num = s->use_diagonals ? 16 : 8;
    for (i = 0; i < n; i = i32_add(i, 1)) {
        flag = 0;
        for (k = 0; k < num; k += 2) {
            rc = tr_shape_data_contains(ctx->sim, s->data_slot,
                                        i32_add((int32_t)pts[i].x,
                                                k_outer_offsets[k]),
                                        i32_add((int32_t)pts[i].y,
                                                k_outer_offsets[k + 1]),
                                        &present);
            if (rc != TR_WG_OK)
                return rc;
            if (!present) {
                flag = 1;
                break;
            }
        }
        if (flag) {
            rc = unit_apply_shape(ctx,
                                  i32_add((int32_t)pts[i].x, ctx->origin_x),
                                  i32_add((int32_t)pts[i].y, ctx->origin_y));
            if (rc < 0)
                return rc;
            if (rc == 0)
                return 0;
        }
    }
    return 1;
}

static int perform_runner(tr_plot_ctx_t *ctx)
{
    const tr_gen_shape_t *s;
    double num;
    double num2;
    double num3;
    double vx;
    double vy;
    double vel_x;
    double vel_y;
    int32_t i;
    int32_t j;
    int32_t k;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t world_w;
    int32_t world_h;
    int rc;

    s = ctx->shape;
    world_w = ctx->sim->identity.max_tiles_x;
    world_h = ctx->sim->identity.max_tiles_y;
    num = (double)s->steps;
    num2 = (double)s->steps;
    num3 = s->strength;
    vx = (double)ctx->origin_x;
    vy = (double)ctx->origin_y;
    vel_x = s->vel_x;
    vel_y = s->vel_y;
    if (vel_x == 0.0 && vel_y == 0.0) {
        vel_x = (1.0 - (-1.0)) * tr_rng_next_double(&ctx->sim->gen_rand,
                                                    SITE_SHAPE_RUNNER)
            + (-1.0);
        vel_y = (1.0 - (-1.0)) * tr_rng_next_double(&ctx->sim->gen_rand,
                                                    SITE_SHAPE_RUNNER)
            + (-1.0);
    }
    while (num > 0.0 && num3 > 0.0) {
        num3 = s->strength * (num / num2);
        num -= 1.0;
        num4 = max_i32(1, tr_f64_to_i32(vx - num3 * 0.5));
        num5 = max_i32(1, tr_f64_to_i32(vy - num3 * 0.5));
        num6 = min_i32(world_w, tr_f64_to_i32(vx + num3 * 0.5));
        num7 = min_i32(world_h, tr_f64_to_i32(vy + num3 * 0.5));
        for (i = num4; i < num6; i = i32_add(i, 1)) {
            for (j = num5; j < num7; j = i32_add(j, 1)) {
                if (!(fabs((double)i - vx) + fabs((double)j - vy)
                      >= num3 * 0.5
                          * (1.0
                             + (double)tr_rng_next_range(&ctx->sim->gen_rand,
                                                         -10, 11,
                                                         SITE_SHAPE_RUNNER)
                                   * 0.015))) {
                    rc = unit_apply_shape(ctx, i, j);
                    if (rc < 0)
                        return rc;
                    if (rc == 0 && ctx->shape->quit_on_fail)
                        return 0;
                }
            }
        }
        num8 = tr_f64_to_i32(num3 / 50.0) + 1;
        num -= (double)num8;
        vx += vel_x;
        vy += vel_y;
        for (k = 0; k < num8; k = i32_add(k, 1)) {
            vx += vel_x;
            vy += vel_y;
            vel_x += (0.5 - (-0.5))
                * tr_rng_next_double(&ctx->sim->gen_rand, SITE_SHAPE_RUNNER)
                + (-0.5);
            vel_y += (0.5 - (-0.5))
                * tr_rng_next_double(&ctx->sim->gen_rand, SITE_SHAPE_RUNNER)
                + (-0.5);
        }
        vel_x += (0.5 - (-0.5))
            * tr_rng_next_double(&ctx->sim->gen_rand, SITE_SHAPE_RUNNER)
            + (-0.5);
        vel_y += (0.5 - (-0.5))
            * tr_rng_next_double(&ctx->sim->gen_rand, SITE_SHAPE_RUNNER)
            + (-0.5);
        vel_x = clamp_d(vel_x, -1.0, 1.0);
        vel_y = clamp_d(vel_y, -1.0, 1.0);
    }
    return 1;
}

static int add_endpoint(const tr_gen_shape_t *s, int32_t x, int32_t y)
{
    if (s->ep_n == NULL)
        return TR_WG_OK;
    if (*s->ep_n < 0 || *s->ep_n >= s->ep_cap)
        return TR_WG_ERR_OVERFLOW;
    s->ep_x[*s->ep_n] = x;
    s->ep_y[*s->ep_n] = y;
    *s->ep_n = i32_add(*s->ep_n, 1);
    return TR_WG_OK;
}

static int perform_segment(tr_plot_ctx_t *ctx, int32_t start_x, int32_t start_y,
                           int32_t end_x, int32_t end_y, int32_t size)
{
    int32_t i;
    int32_t j;
    int32_t half;
    int rc;

    size = max_i32(1, size);
    half = size >> 1;
    for (i = -half; i < i32_sub(size, half); i = i32_add(i, 1)) {
        for (j = -half; j < i32_sub(size, half); j = i32_add(j, 1)) {
            rc = plot_line(ctx, i32_add(start_x, i), i32_add(start_y, j),
                           end_x, end_y, 0, TR_PLOT_UNIT);
            if (rc < 0)
                return rc;
            if (rc == 0)
                return 0;
        }
    }
    return 1;
}

static int perform_branch(tr_plot_ctx_t *ctx)
{
    const tr_gen_shape_t *s;
    double num;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int32_t ox;
    int32_t oy;
    double num4;
    int32_t px;
    int32_t py;
    double spin_x;
    double spin_y;
    double rad;
    double c;
    double sn;
    int32_t sign;
    int32_t p2x;
    int32_t p2y;
    int rc;

    s = ctx->shape;
    ox = s->offset_x;
    oy = s->offset_y;
    num = sqrt((double)ox * (double)ox + (double)oy * (double)oy);
    num2 = tr_f64_to_i32(num / 6.0);
    rc = add_endpoint(s, i32_add(ctx->origin_x, ox),
                      i32_add(ctx->origin_y, oy));
    if (rc != TR_WG_OK)
        return rc;
    rc = perform_segment(ctx, ctx->origin_x, ctx->origin_y,
                         i32_add(ctx->origin_x, ox),
                         i32_add(ctx->origin_y, oy), num2);
    if (rc <= 0)
        return rc;
    num3 = tr_f64_to_i32(num / 8.0);
    for (i = 0; i < num3; i = i32_add(i, 1)) {
        num4 = ((double)i + 1.0) / ((double)num3 + 1.0);
        px = tr_f64_to_i32(num4 * (double)ox);
        py = tr_f64_to_i32(num4 * (double)oy);
        spin_x = (double)ox - (double)px;
        spin_y = (double)oy - (double)py;
        rad = tr_rng_next_double(&ctx->sim->gen_rand, SITE_SHAPE_BRANCH_ANGLE)
            * 0.5
            + 1.0;
        sign = (tr_rng_next_max(&ctx->sim->gen_rand, 2, SITE_SHAPE_BRANCH_SIGN)
                != 0)
            ? 1
            : -1;
        rad *= (double)sign;
        c = cos(rad);
        sn = sin(rad);
        {
            double rx = spin_x * c - spin_y * sn;
            double ry = spin_x * sn + spin_y * c;

            spin_x = rx * 0.75;
            spin_y = ry * 0.75;
        }
        p2x = tr_f64_to_i32(spin_x) + px;
        p2y = tr_f64_to_i32(spin_y) + py;
        rc = add_endpoint(s, i32_add(p2x, ctx->origin_x),
                          i32_add(p2y, ctx->origin_y));
        if (rc != TR_WG_OK)
            return rc;
        rc = perform_segment(ctx, i32_add(px, ctx->origin_x),
                             i32_add(py, ctx->origin_y),
                             i32_add(p2x, ctx->origin_x),
                             i32_add(p2y, ctx->origin_y), i32_sub(num2, 1));
        if (rc <= 0)
            return rc;
    }
    return 1;
}

static int perform_root(tr_plot_ctx_t *ctx)
{
    const tr_gen_shape_t *s;
    double num;
    double num2;
    double num3;
    double num4;
    double num5;
    double angle;
    int32_t i;
    int32_t j;
    int rc;

    s = ctx->shape;
    num = (double)ctx->origin_x;
    num2 = (double)ctx->origin_y;
    angle = s->angle;
    for (num3 = 0.0; num3 < s->distance * 0.85; num3 += 1.0) {
        num4 = num3 / s->distance;
        num5 = lerp_d(s->start_size, s->end_size, num4);
        num += cos(angle);
        num2 += sin(angle);
        {
            /* One draw per statement: C leaves operand order unspecified. */
            double fa = next_float_d(&ctx->sim->gen_rand, SITE_SHAPE_ROOT_A);
            double fb = next_float_d(&ctx->sim->gen_rand, SITE_SHAPE_ROOT_B);

            angle += fa - 0.5 + fb * (s->angle - 1.5707963705062866) * 0.1 * (1.0 - num4);
        }
        angle = angle * 0.4
            + 0.45
                * clamp_d(angle, s->angle - 2.0 * (1.0 - 0.5 * num4),
                          s->angle + 2.0 * (1.0 - 0.5 * num4))
            + lerp_d(s->angle, 1.5707963705062866, num4) * 0.15;
        for (i = 0; i < tr_f64_to_i32(num5); i = i32_add(i, 1)) {
            for (j = 0; j < tr_f64_to_i32(num5); j = i32_add(j, 1)) {
                rc = unit_apply_shape(ctx, tr_f64_to_i32(num) + i,
                                      tr_f64_to_i32(num2) + j);
                if (rc < 0)
                    return rc;
                if (rc == 0)
                    return 0;
            }
        }
    }
    return 1;
}

int tr_gen_shape_perform(tr_worldgen_sim_t *sim, const tr_gen_shape_t *shape,
                         const tr_gen_action_t *action, int32_t origin_x,
                         int32_t origin_y)
{
    tr_plot_ctx_t ctx;

    if (sim == NULL || shape == NULL || action == NULL)
        return TR_WG_ERR_INVAL;
    memset(&ctx, 0, sizeof(ctx));
    ctx.sim = sim;
    ctx.shape = shape;
    ctx.action = action;
    ctx.origin_x = origin_x;
    ctx.origin_y = origin_y;
    switch (shape->kind) {
    case TR_GEN_SHAPE_CIRCLE:
        return perform_circle(&ctx);
    case TR_GEN_SHAPE_RECTANGLE:
        return perform_rectangle(&ctx);
    case TR_GEN_SHAPE_TAIL:
        return perform_tail(&ctx);
    case TR_GEN_SHAPE_MOD_ALL:
        return perform_mod_all(&ctx);
    case TR_GEN_SHAPE_MOD_OUTER_OUTLINE:
        return perform_outer_outline(&ctx);
    case TR_GEN_SHAPE_SLIME:
        return perform_slime(&ctx);
    case TR_GEN_SHAPE_MOUND:
        return perform_mound(&ctx);
    case TR_GEN_SHAPE_INNER_OUTLINE:
        return perform_inner_outline(&ctx);
    case TR_GEN_SHAPE_RUNNER:
        return perform_runner(&ctx);
    case TR_GEN_SHAPE_BRANCH:
        return perform_branch(&ctx);
    case TR_GEN_SHAPE_ROOT:
        return perform_root(&ctx);
    default:
        return TR_WG_ERR_UNIMPLEMENTED;
    }
}
