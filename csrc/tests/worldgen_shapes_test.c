#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/gen_action.h"
#include "terraria/gen_shape.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/shape_data.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_sim.h"

enum {
    W = 64,
    H = 64,
    SEED = 12345
};

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static void check_i32(int32_t got, int32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got, (int)want);
        g_fails++;
    }
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_worldgen_identity_t id;
    int32_t i;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = W;
    id.max_tiles_y = H;
    if (tr_worldgen_sim_init(sim, &id) != TR_WG_OK)
        return -1;
    if (tr_world_alloc(world, W, H) != 0) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    tr_worldgen_sim_attach_world(sim, world);
    sim->generating_world = true;
    sim->skip_framing_during_gen = true;
    sim->no_tile_actions = true;
    for (i = 0; i < sim->tile_solid_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    return 0;
}

static void teardown(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_world_free(world);
    tr_worldgen_sim_free(sim);
}

static int gen_output(tr_worldgen_sim_t *sim, const tr_gen_shape_t *shape,
                      int32_t ox, int32_t oy, int32_t slot)
{
    tr_gen_action_t a;
    int rc;

    rc = tr_shape_data_reset(sim, slot);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&a);
    if (tr_gen_action_clear(&a) < 0)
        return TR_WG_ERR_INVAL;
    if (tr_gen_action_output_last(&a, slot) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    return tr_world_utils_gen(sim, ox, oy, shape, &a);
}

static void test_circle_visit_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    const tr_point16_t *pts;
    int32_t n;
    int32_t i;
    static const int16_t want[][2] = {
        {-2, -2}, {-1, -2}, {0, -2}, {1, -2}, {2, -2},
        {-3, -1}, {-2, -1}, {-1, -1}, {0, -1}, {1, -1}, {2, -1}, {3, -1},
        {-3, 0}, {-2, 0}, {-1, 0}, {0, 0}, {1, 0}, {2, 0}, {3, 0},
        {-3, 1}, {-2, 1}, {-1, 1}, {0, 1}, {1, 1}, {2, 1}, {3, 1},
        {-2, 2}, {-1, 2}, {0, 2}, {1, 2}, {2, 2}
    };
    enum { WANT_N = (int)(sizeof(want) / sizeof(want[0])) };

    check(setup(&sim, &world) == 0, "circle setup");
    check_i32(tr_gen_shape_circle_hv(&shape, 3, 2), TR_WG_OK, "circle hv");
    check_i32(gen_output(&sim, &shape, 20, 20, 0), 1, "circle gen");
    check_i32(tr_shape_data_view(&sim, 0, &pts, &n), TR_WG_OK, "circle view");
    check_i32(n, WANT_N, "circle count");
    if (n == WANT_N && pts != NULL) {
        for (i = 0; i < n; i++) {
            if (pts[i].x != want[i][0] || pts[i].y != want[i][1]) {
                fprintf(stderr, "FAIL circle order i=%d got=(%d,%d) want=(%d,%d)\n",
                        (int)i, (int)pts[i].x, (int)pts[i].y,
                        (int)want[i][0], (int)want[i][1]);
                g_fails++;
                break;
            }
        }
    }
    check_i32(tr_gen_shape_circle(&shape, 0), TR_WG_OK, "circle 0");
    check_i32(gen_output(&sim, &shape, 20, 20, 0), 1, "circle 0 gen");
    check_i32(tr_shape_data_view(&sim, 0, &pts, &n), TR_WG_OK, "circle 0 view");
    check_i32(n, 1, "circle 0 count");
    if (n == 1 && pts != NULL)
        check(pts[0].x == 0 && pts[0].y == 0, "circle 0 origin");
    teardown(&sim, &world);
}

static void test_rectangle_visit_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    const tr_point16_t *pts;
    int32_t n;
    static const int16_t want_wh[][2] = {
        {0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}
    };
    static const int16_t want_area[][2] = {
        {-2, -1}, {-2, 0}, {-1, -1}, {-1, 0}, {0, -1}, {0, 0}, {1, -1}, {1, 0}
    };
    int32_t i;

    check(setup(&sim, &world) == 0, "rect setup");
    check_i32(tr_gen_shape_rectangle(&shape, 2, 3), TR_WG_OK, "rect 2x3");
    check_i32(gen_output(&sim, &shape, 10, 10, 0), 1, "rect gen");
    check_i32(tr_shape_data_view(&sim, 0, &pts, &n), TR_WG_OK, "rect view");
    check_i32(n, 6, "rect count");
    if (n == 6 && pts != NULL) {
        for (i = 0; i < 6; i++)
            check(pts[i].x == want_wh[i][0] && pts[i].y == want_wh[i][1],
                  "rect order");
    }
    check_i32(tr_gen_shape_rectangle_area(&shape, -2, -1, 4, 2), TR_WG_OK,
              "rect area");
    check_i32(gen_output(&sim, &shape, 10, 10, 0), 1, "rect area gen");
    check_i32(tr_shape_data_view(&sim, 0, &pts, &n), TR_WG_OK, "rect area view");
    check_i32(n, 8, "rect area count");
    if (n == 8 && pts != NULL) {
        for (i = 0; i < 8; i++)
            check(pts[i].x == want_area[i][0] && pts[i].y == want_area[i][1],
                  "rect area order");
    }
    check_i32(tr_gen_shape_rectangle(&shape, 0, 4), TR_WG_OK, "rect empty");
    check_i32(gen_output(&sim, &shape, 10, 10, 0), 1, "rect empty gen");
    check_i32(tr_shape_data_view(&sim, 0, &pts, &n), TR_WG_OK, "rect empty view");
    check_i32(n, 0, "rect empty count");
    teardown(&sim, &world);
}

typedef struct {
    int32_t x[512];
    int32_t y[512];
    int32_t n;
    int overflow;
} ref_visits_t;

static int ref_abs(int32_t v)
{
    if (v < 0)
        return (int32_t)(0u - (uint32_t)v);
    return v;
}

static void ref_swap(int32_t *a, int32_t *b)
{
    int32_t t = *a;
    *a = *b;
    *b = t;
}

static int ref_push(ref_visits_t *v, int32_t x, int32_t y)
{
    if (v->n >= 512) {
        v->overflow = 1;
        return 0;
    }
    v->x[v->n] = x;
    v->y[v->n] = y;
    v->n++;
    return 1;
}

static int ref_plot_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int jump,
                         ref_visits_t *v);

static int ref_plot_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int jump,
                         ref_visits_t *v)
{
    int flag;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t i;

    if (x0 == x1 && y0 == y1)
        return ref_push(v, x0, y0);
    flag = ref_abs(y1 - y0) > ref_abs(x1 - x0) ? 1 : 0;
    if (flag) {
        ref_swap(&x0, &y0);
        ref_swap(&x1, &y1);
    }
    num = ref_abs(x1 - x0);
    num2 = ref_abs(y1 - y0);
    num3 = num / 2;
    num4 = y0;
    num5 = (x0 < x1) ? 1 : -1;
    num6 = (y0 < y1) ? 1 : -1;
    for (i = x0; i != x1; i += num5) {
        if (flag) {
            if (!ref_push(v, num4, i))
                return 0;
        } else if (!ref_push(v, i, num4)) {
            return 0;
        }
        num3 -= num2;
        if (num3 >= 0)
            continue;
        num4 += num6;
        if (!jump) {
            if (flag) {
                if (!ref_push(v, num4, i))
                    return 0;
            } else if (!ref_push(v, i, num4)) {
                return 0;
            }
        }
        num3 += num;
    }
    return 1;
}

static void ref_to_tile(double x, double y, int32_t *tx, int32_t *ty)
{
    *tx = tr_f64_to_i32(x) >> 4;
    *ty = tr_f64_to_i32(y) >> 4;
}

static int ref_tail(int32_t ox, int32_t oy, double width, double end_x,
                    double end_y, ref_visits_t *out)
{
    double start_x;
    double start_y;
    double vx;
    double vy;
    double len;
    double half;
    double px;
    double py;
    int32_t p0x;
    int32_t p0y;
    int32_t p1x;
    int32_t p1y;
    int32_t length;
    int32_t cur;
    int32_t i;
    ref_visits_t spine;

    memset(out, 0, sizeof(*out));
    memset(&spine, 0, sizeof(spine));
    start_x = (double)(ox << 4);
    start_y = (double)(oy << 4);
    vx = end_x * 16.0;
    vy = end_y * 16.0;
    len = sqrt(vx * vx + vy * vy);
    if (len == 0.0)
        return 0;
    half = (width * 16.0) / 2.0;
    px = -(vy / len);
    py = vx / len;
    ref_to_tile(start_x, start_y, &p0x, &p0y);
    ref_to_tile(start_x + vx, start_y + vy, &p1x, &p1y);
    if (!ref_plot_line(p0x, p0y, p1x, p1y, 1, &spine))
        return 0;
    length = spine.n - 1;
    if (length <= 0)
        return 0;
    cur = 0;
    for (i = 0; i < spine.n; i++) {
        double t;
        int32_t ax;
        int32_t ay;
        int32_t bx;
        int32_t by;
        int32_t stx;
        int32_t sty;
        ref_visits_t span;

        t = 1.0 - (double)cur / (double)length;
        cur++;
        ref_to_tile(start_x - px * half * t, start_y - py * half * t, &ax, &ay);
        ref_to_tile(start_x + px * half * t, start_y + py * half * t, &bx, &by);
        ref_to_tile(start_x, start_y, &stx, &sty);
        memset(&span, 0, sizeof(span));
        if (!ref_plot_line(spine.x[i] + (ax - stx), spine.y[i] + (ay - sty),
                           spine.x[i] + (bx - stx), spine.y[i] + (by - sty),
                           0, &span))
            return 0;
        {
            int32_t k;
            for (k = 0; k < span.n; k++) {
                if (!ref_push(out, span.x[k], span.y[k]))
                    return 0;
            }
        }
    }
    return 1;
}

static void test_tail_visit_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    const tr_point16_t *pts;
    int32_t n;
    int32_t i;
    ref_visits_t refv;

    check(setup(&sim, &world) == 0, "tail setup");
    check_i32(tr_gen_shape_tail(&shape, 2.0, 0.0, 4.0), TR_WG_OK, "tail ctor");
    check_i32(gen_output(&sim, &shape, 20, 20, 0), 1, "tail gen");
    check_i32(tr_shape_data_view(&sim, 0, &pts, &n), TR_WG_OK, "tail view");
    check(ref_tail(20, 20, 2.0, 0.0, 4.0, &refv), "tail ref");
    check(!refv.overflow, "tail ref cap");
    check_i32(n, refv.n, "tail count");
    if (n == refv.n && pts != NULL) {
        for (i = 0; i < n; i++) {
            if (pts[i].x != (int16_t)(refv.x[i] - 20)
                || pts[i].y != (int16_t)(refv.y[i] - 20)) {
                fprintf(stderr,
                        "FAIL tail i=%d got=(%d,%d) want=(%d,%d)\n",
                        (int)i, (int)pts[i].x, (int)pts[i].y,
                        (int)(refv.x[i] - 20), (int)(refv.y[i] - 20));
                g_fails++;
                break;
            }
        }
    }
    check(n > 0, "tail nonempty");
    teardown(&sim, &world);
}

static void test_mod_all_and_outline(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    const tr_point16_t *pts;
    int32_t n;
    int present;

    check(setup(&sim, &world) == 0, "mod setup");
    check_i32(tr_shape_data_reset(&sim, 0), TR_WG_OK, "mod reset 0");
    check_i32(tr_shape_data_add(&sim, 0, 0, 0), TR_WG_OK, "add 0,0");
    check_i32(tr_shape_data_add(&sim, 0, 1, 0), TR_WG_OK, "add 1,0");
    check_i32(tr_shape_data_add(&sim, 0, 0, 0), TR_WG_OK, "dup 0,0");
    check_i32(tr_gen_shape_mod_all(&shape, 0), TR_WG_OK, "mod all");
    check_i32(gen_output(&sim, &shape, 30, 30, 1), 1, "mod all gen");
    check_i32(tr_shape_data_view(&sim, 1, &pts, &n), TR_WG_OK, "mod all view");
    check_i32(n, 2, "mod all count");
    if (n == 2 && pts != NULL) {
        check(pts[0].x == 0 && pts[0].y == 0, "mod all first");
        check(pts[1].x == 1 && pts[1].y == 0, "mod all second");
    }
    check_i32(tr_gen_shape_mod_outer_outline(&shape, 0), TR_WG_OK, "outline");
    check_i32(gen_output(&sim, &shape, 30, 30, 1), 1, "outline gen");
    check_i32(tr_shape_data_view(&sim, 1, &pts, &n), TR_WG_OK, "outline view");
    check(n > 0, "outline nonempty");
    /* First datum (0,0) missing neighbor (-1,0) is the first outer apply. */
    if (n > 0 && pts != NULL)
        check(pts[0].x == -1 && pts[0].y == 0, "outline first neighbor");
    check_i32(tr_shape_data_contains(&sim, 1, 0, 0, &present), TR_WG_OK,
              "outline interior query");
    check_i32(present, 0, "default outline skips interior");
    teardown(&sim, &world);
}

static void test_quit_on_fail(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    size_t a;
    size_t b;

    check(setup(&sim, &world) == 0, "quit setup");
    a = tr_tile_id(&world, 10, 10);
    b = tr_tile_id(&world, 11, 10);
    world.tile_type[a] = 0;
    world.state[a].bits = 0;
    world.tile_type[b] = 1;
    world.state[b].bits = TR_STATE_ACTIVE;
    check_i32(tr_gen_shape_rectangle(&shape, 2, 1), TR_WG_OK, "quit rect");
    tr_gen_action_init(&action);
    check(tr_gen_action_is_solid(&action) >= 0, "quit is solid");
    check(tr_gen_action_set_tile(&action, 397, 0, 1) >= 0, "quit set");
    check_i32(tr_world_utils_gen(&sim, 10, 10, &shape, &action), 1,
              "continue on fail");
    check((world.state[a].bits & TR_STATE_ACTIVE) == 0, "empty stays empty");
    check(world.tile_type[b] == 397, "later solid still visited");
    world.tile_type[b] = 1;
    world.state[b].bits = TR_STATE_ACTIVE;
    check_i32(tr_gen_shape_quit_on_fail(&shape, 1), TR_WG_OK, "set quit");
    tr_gen_action_init(&action);
    check(tr_gen_action_is_solid(&action) >= 0, "quit2 is solid");
    check(tr_gen_action_set_tile(&action, 397, 0, 1) >= 0, "quit2 set");
    check_i32(tr_world_utils_gen(&sim, 10, 10, &shape, &action), 0,
              "quit returns false");
    check(world.tile_type[b] == 1, "later cell not visited");
    teardown(&sim, &world);
}

static void test_output_relative_and_overflow(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    const tr_point16_t *pts;
    int32_t n;

    check(setup(&sim, &world) == 0, "out setup");
    check_i32(tr_gen_shape_circle(&shape, 1), TR_WG_OK, "out circle");
    check_i32(tr_gen_shape_output(&shape, 0), TR_WG_OK, "shape output");
    check_i32(gen_output(&sim, &shape, 12, 15, 1), 1, "both outputs");
    check_i32(tr_shape_data_view(&sim, 0, &pts, &n), TR_WG_OK, "shape slot");
    check(n > 0, "shape output filled");
    check_i32(tr_shape_data_view(&sim, 1, &pts, &n), TR_WG_OK, "action slot");
    check(n > 0, "action output filled");
    check_i32(tr_world_utils_gen(NULL, 0, 0, &shape, NULL), TR_WG_ERR_INVAL,
              "null gen");
    shape.kind = 99;
    check_i32(tr_gen_shape_perform(&sim, &shape, NULL, 0, 0), TR_WG_ERR_INVAL,
              "null action");
    teardown(&sim, &world);
}

static int file_has_token(const char *path, const char *token)
{
    FILE *f;
    char *text;
    long n;
    int found;

    f = fopen(path, "rb");
    if (f == NULL)
        return -1;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    text = (char *)malloc((size_t)n + 1u);
    if (text == NULL) {
        fclose(f);
        return -1;
    }
    if (fread(text, 1, (size_t)n, f) != (size_t)n) {
        free(text);
        fclose(f);
        return -1;
    }
    fclose(f);
    text[n] = 0;
    found = strstr(text, token) != NULL;
    free(text);
    return found;
}

static void test_no_heap_or_fnptr(void)
{
    static const char *files[] = {
        "hellstone/src/worldgen/gen_shape.c",
        "hellstone/src/worldgen/gen_action.c",
        "hellstone/src/worldgen/shape_data.c",
        "hellstone/src/worldgen/world_utils.c"
    };
    size_t i;
    int has;

    for (i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        has = file_has_token(files[i], "malloc");
        check(has == 0, "no malloc");
        has = file_has_token(files[i], "calloc");
        check(has == 0, "no calloc");
        has = file_has_token(files[i], "realloc");
        check(has == 0, "no realloc");
        has = file_has_token(files[i], "stdlib.h");
        check(has == 0, "no stdlib");
    }
    has = file_has_token("hellstone/src/worldgen/gen_shape.c", "switch (shape->kind)");
    check(has == 1, "shape tagged switch");
    has = file_has_token("hellstone/src/worldgen/gen_action.c", "switch (n->kind)");
    check(has == 1, "action tagged switch");
}

int main(void)
{
    test_circle_visit_order();
    test_rectangle_visit_order();
    test_tail_visit_order();
    test_mod_all_and_outline();
    test_quit_on_fail();
    test_output_relative_and_overflow();
    test_no_heap_or_fnptr();
    if (g_fails != 0) {
        fprintf(stderr, "%d failures\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_shapes_test\n");
    return 0;
}
