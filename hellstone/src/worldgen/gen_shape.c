#include "terraria/gen_shape.h"

#include <math.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/shape_data.h"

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
    default:
        return TR_WG_ERR_UNIMPLEMENTED;
    }
}
