#include "terraria/worldgen_dungeon_rooms.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_place_wall.h"
#include "terraria/worldgen_terrain_runners.h"

static int vec_ne(tr_vec2d_t a, tr_vec2d_t b)
{
    return a.x != b.x || a.y != b.y;
}

static int hall_carve_box(tr_worldgen_sim_t *sim, int32_t x0, int32_t x1,
                          int32_t y0, int32_t y1, uint16_t tile_type)
{
    tr_world_t *w = sim->world;
    int32_t m;
    int32_t n;
    int rc;

    for (m = x0; m < x1; m = tr_dungeon_cs_add(m, 1)) {
        for (n = y0; n < y1; n = tr_dungeon_cs_add(n, 1)) {
            size_t id;

            if (m < sim->d_min_x)
                sim->d_min_x = m;
            if (m > sim->d_max_x)
                sim->d_max_x = m;
            if (n > sim->d_max_y)
                sim->d_max_y = n;
            rc = tr_dungeon_tile_id(w, m, n, &id);
            if (rc != TR_WG_OK)
                return rc;
            w->liquid[id].amount = 0;
            if (!tr_dungeon_wall_dungeon((int32_t)w->wall_type[id])) {
                tr_dungeon_set_active(w, id, 1);
                w->tile_type[id] = tile_type;
                tr_dungeon_clear_slope(w, id);
            }
        }
    }
    return TR_WG_OK;
}

static int hall_fill_wall(tr_worldgen_sim_t *sim, int32_t x0, int32_t x1,
                          int32_t y0, int32_t y1, int32_t wall_type)
{
    tr_world_t *w = sim->world;
    int32_t m;
    int32_t n;
    int rc;

    for (m = x0; m < x1; m = tr_dungeon_cs_add(m, 1)) {
        for (n = y0; n < y1; n = tr_dungeon_cs_add(n, 1)) {
            size_t id;

            rc = tr_dungeon_tile_id(w, m, n, &id);
            if (rc != TR_WG_OK)
                return rc;
            w->wall_type[id] = (uint16_t)wall_type;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.DungeonHalls:24862-25259. */
int tr_worldgen_dungeon_halls(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                              uint16_t tile_type, int32_t wall_type,
                              int force_x)
{
    tr_world_t *w;
    tr_vec2d_t zero;
    tr_vec2d_t zero2;
    tr_vec2d_t zero3;
    tr_vec2d_t vector2d;
    int32_t num_i;
    int32_t num4;
    int32_t num3;
    int32_t draw;
    int32_t num9;
    int32_t num16;
    int32_t num10;
    int32_t num11;
    int32_t num12;
    int32_t num13;
    int32_t num17;
    int32_t num18;
    int32_t max_x;
    int32_t max_y;
    int32_t last_x;
    int32_t last_y;
    int flag;
    int flag2;
    int flag3;
    int flag4;
    int flag5;
    int flag11;
    double num;
    double num2;
    int rc;

    rc = tr_dungeon_require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_require_standard(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    last_x = tr_dungeon_last_max_x(sim);
    last_y = tr_dungeon_last_max_y(sim);
    zero.x = 0.0;
    zero.y = 0.0;
    rc = tr_dungeon_next_range(&sim->gen_rand, 4, 6, 24865u, &num_i);
    if (rc != TR_WG_OK)
        return rc;
    num = (double)num_i;
    num2 = num;
    zero2.x = 0.0;
    zero2.y = 0.0;
    zero3.x = 0.0;
    zero3.y = 0.0;
    num3 = 1;
    vector2d.x = (double)i;
    vector2d.y = (double)j;
    rc = tr_dungeon_next_range(&sim->gen_rand, 35, 80, 24873u, &num4);
    if (rc != TR_WG_OK)
        return rc;
    flag = 0;
    rc = tr_dungeon_next_max(&sim->gen_rand, 6, 24875u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw == 0)
        flag = 1;
    if (force_x) {
        num4 = tr_dungeon_cs_add(num4, 20);
        sim->last_dungeon_hall.x = 0.0;
        sim->last_dungeon_hall.y = 0.0;
    } else {
        rc = tr_dungeon_next_max(&sim->gen_rand, 5, 24882u, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0) {
            num *= 2.0;
            num4 /= 2;
        }
    }
    flag2 = 0;
    flag3 = 0;
    flag4 = 1;
    flag5 = 0;
    while (!flag2) {
        int flag6;
        int flag7;
        int flag8;
        int flag9;
        int32_t num5;
        int flag10;
        int32_t num6;
        int32_t k;
        int32_t num7;
        int32_t l;
        int32_t num8;

        flag5 = 0;
        if (flag4 && !force_x) {
            flag6 = 1;
            flag7 = 1;
            flag8 = 1;
            flag9 = 1;
            num5 = num4;
            flag10 = 0;
            for (num6 = j; num6 > tr_dungeon_cs_sub(j, num5);
                 num6 = tr_dungeon_cs_sub(num6, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, i, num6, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->wall_type[id] == (uint16_t)wall_type) {
                    if (flag10) {
                        flag6 = 0;
                        break;
                    }
                } else {
                    flag10 = 1;
                }
            }
            flag10 = 0;
            for (k = j; k < tr_dungeon_cs_add(j, num5); k = tr_dungeon_cs_add(k, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, i, k, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->wall_type[id] == (uint16_t)wall_type) {
                    if (flag10) {
                        flag7 = 0;
                        break;
                    }
                } else {
                    flag10 = 1;
                }
            }
            flag10 = 0;
            for (num7 = i; num7 > tr_dungeon_cs_sub(i, num5);
                 num7 = tr_dungeon_cs_sub(num7, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num7, j, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->wall_type[id] == (uint16_t)wall_type) {
                    if (flag10) {
                        flag8 = 0;
                        break;
                    }
                } else {
                    flag10 = 1;
                }
            }
            flag10 = 0;
            for (l = i; l < tr_dungeon_cs_add(i, num5); l = tr_dungeon_cs_add(l, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, l, j, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->wall_type[id] == (uint16_t)wall_type) {
                    if (flag10) {
                        flag9 = 0;
                        break;
                    }
                } else {
                    flag10 = 1;
                }
            }
            if (!flag8 && !flag9 && !flag6 && !flag7) {
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 24952u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                num3 = (draw != 0) ? 1 : -1;
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 24953u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0)
                    flag5 = 1;
            } else {
                rc = tr_dungeon_next_max(&sim->gen_rand, 4, 24957u, &num8);
                if (rc != TR_WG_OK)
                    return rc;
                do {
                    rc = tr_dungeon_next_max(&sim->gen_rand, 4, 24959u, &num8);
                    if (rc != TR_WG_OK)
                        return rc;
                } while (!(num8 == 0 && flag6) && !(num8 == 1 && flag7)
                         && !(num8 == 2 && flag8) && !(num8 == 3 && flag9));
                switch (num8) {
                case 0:
                    num3 = -1;
                    break;
                case 1:
                    num3 = 1;
                    break;
                default:
                    flag5 = 1;
                    num3 = (num8 != 2) ? 1 : -1;
                    break;
                }
            }
        } else {
            rc = tr_dungeon_next_max(&sim->gen_rand, 2, 24977u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            num3 = (draw != 0) ? 1 : -1;
            rc = tr_dungeon_next_max(&sim->gen_rand, 2, 24978u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0)
                flag5 = 1;
        }
        flag4 = 0;
        if (force_x)
            flag5 = 1;
        if (flag5) {
            zero2.y = 0.0;
            zero2.x = (double)num3;
            zero3.y = 0.0;
            zero3.x = (double)(-num3);
            zero.y = 0.0;
            zero.x = (double)num3;
            rc = tr_dungeon_next_max(&sim->gen_rand, 3, 24993u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 24994u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0)
                    zero.y = -0.2;
                else
                    zero.y = 0.2;
            }
        } else {
            num += 1.0;
            zero.y = (double)num3;
            zero.x = 0.0;
            zero2.x = 0.0;
            zero2.y = (double)num3;
            zero3.x = 0.0;
            zero3.y = (double)(-num3);
            rc = tr_dungeon_next_max(&sim->gen_rand, 3, 25008u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw != 0) {
                flag3 = 1;
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25010u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    rc = tr_dungeon_next_range(&sim->gen_rand, 10, 20, 25011u,
                                               &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    zero.x = (double)draw * 0.1;
                } else {
                    rc = tr_dungeon_next_range(&sim->gen_rand, 10, 20, 25013u,
                                               &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    zero.x = (double)(-draw) * 0.1;
                }
            } else {
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25015u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25016u, &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (draw == 0) {
                        rc = tr_dungeon_next_range(&sim->gen_rand, 20, 40,
                                                   25017u, &draw);
                        if (rc != TR_WG_OK)
                            return rc;
                        zero.x = (double)draw * 0.01;
                    } else {
                        rc = tr_dungeon_next_range(&sim->gen_rand, 20, 40,
                                                   25019u, &draw);
                        if (rc != TR_WG_OK)
                            return rc;
                        zero.x = (double)(-draw) * 0.01;
                    }
                } else {
                    num4 /= 2;
                }
            }
        }
        if (vec_ne(sim->last_dungeon_hall, zero3))
            flag2 = 1;
    }

    num9 = 0;
    flag11 = vector2d.y < sim->main_rock_layer + 100.0;
    if (!force_x) {
        if (vector2d.x > (double)tr_dungeon_cs_sub(last_x, 200)) {
            num3 = -1;
            zero2.y = 0.0;
            zero2.x = (double)num3;
            zero.y = 0.0;
            zero.x = (double)num3;
            rc = tr_dungeon_next_max(&sim->gen_rand, 3, 25042u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25043u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0)
                    zero.y = -0.2;
                else
                    zero.y = 0.2;
            }
        } else if (vector2d.x < 200.0) {
            num3 = 1;
            zero2.y = 0.0;
            zero2.x = (double)num3;
            zero.y = 0.0;
            zero.x = (double)num3;
            rc = tr_dungeon_next_max(&sim->gen_rand, 3, 25055u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25056u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0)
                    zero.y = -0.2;
                else
                    zero.y = 0.2;
            }
        } else if (vector2d.y > (double)tr_dungeon_cs_sub(last_y, 300)) {
            num3 = -1;
            num += 1.0;
            zero.y = (double)num3;
            zero.x = 0.0;
            zero2.x = 0.0;
            zero2.y = (double)num3;
            rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25069u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25070u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    rc = tr_dungeon_next_range(&sim->gen_rand, 20, 50, 25071u,
                                               &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    zero.x = (double)draw * 0.01;
                } else {
                    rc = tr_dungeon_next_range(&sim->gen_rand, 20, 50, 25073u,
                                               &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    zero.x = (double)(-draw) * 0.01;
                }
            }
        } else if (flag11) {
            num3 = 1;
            num += 1.0;
            zero.y = (double)num3;
            zero.x = 0.0;
            zero2.x = 0.0;
            zero2.y = (double)num3;
            rc = tr_dungeon_next_max(&sim->gen_rand, 3, 25083u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw != 0) {
                flag3 = 1;
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25085u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    rc = tr_dungeon_next_range(&sim->gen_rand, 10, 20, 25086u,
                                               &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    zero.x = (double)draw * 0.1;
                } else {
                    rc = tr_dungeon_next_range(&sim->gen_rand, 10, 20, 25088u,
                                               &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    zero.x = (double)(-draw) * 0.1;
                }
            } else {
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25090u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25091u, &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (draw == 0) {
                        rc = tr_dungeon_next_range(&sim->gen_rand, 20, 50,
                                                   25092u, &draw);
                        if (rc != TR_WG_OK)
                            return rc;
                        zero.x = (double)draw * 0.01;
                    } else {
                        rc = tr_dungeon_next_range(&sim->gen_rand, 20, 50,
                                                   25094u, &draw);
                        if (rc != TR_WG_OK)
                            return rc;
                        zero.x = (double)draw * 0.01;
                    }
                }
            }
        } else if (vector2d.x < (double)(max_x / 2)
                   && vector2d.x > (double)max_x * 0.25) {
            num3 = -1;
            zero2.y = 0.0;
            zero2.x = (double)num3;
            zero.y = 0.0;
            zero.x = (double)num3;
            rc = tr_dungeon_next_max(&sim->gen_rand, 3, 25103u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25104u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0)
                    zero.y = -0.2;
                else
                    zero.y = 0.2;
            }
        } else if (vector2d.x > (double)(max_x / 2)
                   && vector2d.x < (double)max_x * 0.75) {
            num3 = 1;
            zero2.y = 0.0;
            zero2.x = (double)num3;
            zero.y = 0.0;
            zero.x = (double)num3;
            rc = tr_dungeon_next_max(&sim->gen_rand, 3, 25114u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25115u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0)
                    zero.y = -0.2;
                else
                    zero.y = 0.2;
            }
        }
    }

    rc = tr_dungeon_conv_i32(vector2d.x, &num10);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y, &num11);
    if (rc != TR_WG_OK)
        return rc;
    if (zero2.y == 0.0) {
        rc = tr_dungeon_append_door(sim, num10, num11, 0);
        if (rc != TR_WG_OK)
            return rc;
    } else {
        rc = tr_dungeon_append_platform(sim, num10, num11);
        if (rc != TR_WG_OK)
            return rc;
    }
    sim->last_dungeon_hall = zero2;
    if (fabs(zero.x) > fabs(zero.y)) {
        rc = tr_dungeon_next_max(&sim->gen_rand, 3, 25138u, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw != 0) {
            rc = tr_dungeon_next_range(&sim->gen_rand, 110, 150, 25139u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_dungeon_conv_i32(num2 * ((double)draw * 0.01), &num_i);
            if (rc != TR_WG_OK)
                return rc;
            num = (double)num_i;
        }
    }

    while (num4 > 0) {
        int32_t num_cast;
        int32_t jitter;
        double left;
        double right;
        double top;
        double bot;

        num9++;
        if (zero2.x > 0.0 && vector2d.x > (double)tr_dungeon_cs_sub(max_x, 100))
            num4 = 0;
        else if (zero2.x < 0.0 && vector2d.x < 100.0)
            num4 = 0;
        else if (zero2.y > 0.0
                 && vector2d.y > (double)tr_dungeon_cs_sub(max_y, 100))
            num4 = 0;
        else if (zero2.y < 0.0 && vector2d.y < sim->main_rock_layer + 50.0)
            num4 = 0;
        num4--;
        rc = tr_dungeon_next_max(&sim->gen_rand, 6, 25155u, &jitter);
        if (rc != TR_WG_OK)
            return rc;
        left = vector2d.x - num - 4.0 - (double)jitter;
        rc = tr_dungeon_next_max(&sim->gen_rand, 6, 25156u, &jitter);
        if (rc != TR_WG_OK)
            return rc;
        right = vector2d.x + num + 4.0 + (double)jitter;
        rc = tr_dungeon_next_max(&sim->gen_rand, 6, 25157u, &jitter);
        if (rc != TR_WG_OK)
            return rc;
        top = vector2d.y - num - 4.0 - (double)jitter;
        rc = tr_dungeon_next_max(&sim->gen_rand, 6, 25158u, &jitter);
        if (rc != TR_WG_OK)
            return rc;
        bot = vector2d.y + num + 4.0 + (double)jitter;
        rc = tr_dungeon_conv_i32(left, &num10);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(right, &num11);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(top, &num12);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(bot, &num13);
        if (rc != TR_WG_OK)
            return rc;
        if (num10 < 0)
            num10 = 0;
        if (num11 > max_x)
            num11 = max_x;
        if (num12 < 0)
            num12 = 0;
        if (num13 > max_y)
            num13 = max_y;
        rc = hall_carve_box(sim, num10, num11, num12, num13, tile_type);
        if (rc != TR_WG_OK)
            return rc;
        rc = hall_fill_wall(sim, tr_dungeon_cs_add(num10, 1),
                            tr_dungeon_cs_sub(num11, 1),
                            tr_dungeon_cs_add(num12, 1),
                            tr_dungeon_cs_sub(num13, 1), wall_type);
        if (rc != TR_WG_OK)
            return rc;
        num16 = 0;
        rc = tr_dungeon_conv_i32(num, &num_cast);
        if (rc != TR_WG_OK)
            return rc;
        /* WorldGen.cs:25197 else-if chain. Each Next is gated by the
         * preceding comparison; a failed == 0 falls through. */
        {
            int took_width = 0;

            if (zero.y == 0.0) {
                rc = tr_dungeon_next_max(&sim->gen_rand,
                                         tr_dungeon_cs_add(num_cast, 1),
                                         25198u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    rc = tr_dungeon_next_range(&sim->gen_rand, 1, 3, 25199u,
                                               &num16);
                    if (rc != TR_WG_OK)
                        return rc;
                    took_width = 1;
                }
            }
            if (!took_width && zero.x == 0.0) {
                rc = tr_dungeon_next_max(&sim->gen_rand,
                                         tr_dungeon_cs_sub(num_cast, 1),
                                         25200u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    rc = tr_dungeon_next_range(&sim->gen_rand, 1, 3, 25201u,
                                               &num16);
                    if (rc != TR_WG_OK)
                        return rc;
                    took_width = 1;
                }
            }
            if (!took_width) {
                rc = tr_dungeon_next_max(&sim->gen_rand,
                                         tr_dungeon_cs_mul(num_cast, 3),
                                         25202u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    rc = tr_dungeon_next_range(&sim->gen_rand, 1, 3, 25203u,
                                               &num16);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
        left = vector2d.x - num * 0.5 - (double)num16;
        right = vector2d.x + num * 0.5 + (double)num16;
        top = vector2d.y - num * 0.5 - (double)num16;
        bot = vector2d.y + num * 0.5 + (double)num16;
        rc = tr_dungeon_conv_i32(left, &num10);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(right, &num11);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(top, &num12);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(bot, &num13);
        if (rc != TR_WG_OK)
            return rc;
        if (num10 < 0)
            num10 = 0;
        if (num11 > max_x)
            num11 = max_x;
        if (num12 < 0)
            num12 = 0;
        if (num13 > max_y)
            num13 = max_y;
        for (num17 = num10; num17 < num11; num17 = tr_dungeon_cs_add(num17, 1)) {
            for (num18 = num12; num18 < num13;
                 num18 = tr_dungeon_cs_add(num18, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num17, num18, &id);
                if (rc != TR_WG_OK)
                    return rc;
                tr_dungeon_clear_slope(w, id);
                if (flag) {
                    if (tr_dungeon_active(w, id)
                        || w->wall_type[id] != (uint16_t)wall_type) {
                        tr_dungeon_set_active(w, id, 1);
                        w->tile_type[id] = sim->cracked_type;
                    }
                } else {
                    tr_dungeon_set_active(w, id, 0);
                }
                tr_dungeon_clear_slope(w, id);
                w->wall_type[id] = (uint16_t)wall_type;
            }
        }
        vector2d.x += zero.x;
        vector2d.y += zero.y;
        if (flag3) {
            rc = tr_dungeon_next_range(&sim->gen_rand, 10, 20, 25240u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (num9 > draw) {
                num9 = 0;
                zero.x *= -1.0;
            }
        }
    }

    rc = tr_dungeon_conv_i32(vector2d.x, &sim->dungeon_x);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y, &sim->dungeon_y);
    if (rc != TR_WG_OK)
        return rc;
    if (zero2.y == 0.0) {
        rc = tr_dungeon_append_door(sim, sim->dungeon_x, sim->dungeon_y, 0);
        if (rc != TR_WG_OK)
            return rc;
    } else {
        rc = tr_dungeon_append_platform(sim, sim->dungeon_x, sim->dungeon_y);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.DungeonStairs:24425-24543. */
int tr_worldgen_dungeon_stairs(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                               uint16_t tile_type, int32_t wall_type)
{
    tr_world_t *w;
    tr_vec2d_t zero;
    tr_vec2d_t vector2d;
    int32_t num_i;
    int32_t num2;
    int32_t num3;
    int32_t draw;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int32_t num10;
    int32_t num11;
    int32_t k;
    int32_t l;
    int32_t m;
    int32_t n;
    int32_t max_x;
    int32_t max_y;
    double num;
    int rc;

    rc = tr_dungeon_require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_require_standard(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    zero.x = 0.0;
    zero.y = 0.0;
    rc = tr_dungeon_next_range(&sim->gen_rand, 5, 9, 24428u, &num_i);
    if (rc != TR_WG_OK)
        return rc;
    num = (double)num_i;
    vector2d.x = (double)i;
    vector2d.y = (double)j;
    rc = tr_dungeon_next_range(&sim->gen_rand, 10, 30, 24432u, &num3);
    if (rc != TR_WG_OK)
        return rc;
    num2 = (i <= sim->d_enterance_x) ? 1 : -1;
    if (i > tr_dungeon_cs_sub(max_x, 400))
        num2 = -1;
    else if (i < 400)
        num2 = 1;
    zero.y = -1.0;
    zero.x = (double)num2;
    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 24442u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw != 0) {
        rc = tr_dungeon_next_range(&sim->gen_rand, 0, 200, 24443u, &draw);
        if (rc != TR_WG_OK)
            return rc;
        zero.x *= 1.0 + (double)draw * 0.01;
    } else {
        rc = tr_dungeon_next_max(&sim->gen_rand, 3, 24444u, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0) {
            rc = tr_dungeon_next_range(&sim->gen_rand, 50, 76, 24445u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            zero.x *= (double)draw * 0.01;
        } else {
            rc = tr_dungeon_next_max(&sim->gen_rand, 6, 24446u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0)
                zero.y *= 2.0;
        }
    }
    if (sim->dungeon_x < max_x / 2 && zero.x < 0.0 && zero.x < 0.5)
        zero.x = -0.5;
    if (sim->dungeon_x > max_x / 2 && zero.x > 0.0 && zero.x > 0.5)
        zero.x = -0.5;
    /* WorldGen.cs 24455-24458: drunk flips stair heading. */
    if (sim->identity.drunk) {
        num2 = tr_dungeon_cs_mul(num2, -1);
        zero.x *= -1.0;
    }

    while (num3 > 0) {
        int32_t jitter;
        double left;
        double right;
        double top;
        double bot;
        size_t id_a;
        size_t id_b;
        size_t id_c;
        int32_t y_a;
        int32_t y_b;
        int32_t y_c;
        int32_t run_str;
        int32_t run_steps;

        num3--;
        rc = tr_dungeon_next_max(&sim->gen_rand, 6, 24462u, &jitter);
        if (rc != TR_WG_OK)
            return rc;
        left = vector2d.x - num - 4.0 - (double)jitter;
        rc = tr_dungeon_next_max(&sim->gen_rand, 6, 24463u, &jitter);
        if (rc != TR_WG_OK)
            return rc;
        right = vector2d.x + num + 4.0 + (double)jitter;
        top = vector2d.y - num - 4.0;
        rc = tr_dungeon_next_max(&sim->gen_rand, 6, 24465u, &jitter);
        if (rc != TR_WG_OK)
            return rc;
        bot = vector2d.y + num + 4.0 + (double)jitter;
        rc = tr_dungeon_conv_i32(left, &num4);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(right, &num5);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(top, &num6);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(bot, &num7);
        if (rc != TR_WG_OK)
            return rc;
        if (num4 < 0)
            num4 = 0;
        if (num5 > max_x)
            num5 = max_x;
        if (num6 < 0)
            num6 = 0;
        if (num7 > max_y)
            num7 = max_y;
        num8 = 1;
        if (vector2d.x > (double)(max_x / 2))
            num8 = -1;
        rc = tr_dungeon_conv_i32(vector2d.x
                                     + sim->dx_strength1 * 0.6 * (double)num8
                                     + sim->dx_strength2 * (double)num8,
                                 &num9);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(sim->dy_strength2 * 0.5, &num10);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(vector2d.y - num - 6.0 + (double)num10, &y_a);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(vector2d.y - num - 7.0 + (double)num10, &y_b);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(vector2d.y - num - 8.0 + (double)num10, &y_c);
        if (rc != TR_WG_OK)
            return rc;
        if (vector2d.y < sim->main_world_surface - 5.0) {
            rc = tr_dungeon_tile_id(w, num9, y_a, &id_a);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_dungeon_tile_id(w, num9, y_b, &id_b);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_dungeon_tile_id(w, num9, y_c, &id_c);
            if (rc != TR_WG_OK)
                return rc;
            if (w->wall_type[id_a] == 0 && w->wall_type[id_b] == 0
                && w->wall_type[id_c] == 0) {
                sim->d_surface = true;
                rc = tr_dungeon_next_range(&sim->gen_rand, 25, 35, 24486u,
                                           &run_str);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_dungeon_next_range(&sim->gen_rand, 10, 20, 24486u,
                                           &run_steps);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_worldgen_tile_runner(sim, num9, y_a, (double)run_str,
                                             run_steps, -1, false, 0.0, -1.0,
                                             false, true, -1);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        for (k = num4; k < num5; k = tr_dungeon_cs_add(k, 1)) {
            for (l = num6; l < num7; l = tr_dungeon_cs_add(l, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, k, l, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->liquid[id].amount = 0;
                if (!tr_dungeon_wall_dungeon((int32_t)w->wall_type[id])) {
                    w->wall_type[id] = 0;
                    tr_dungeon_set_active(w, id, 1);
                    w->tile_type[id] = tile_type;
                }
            }
        }
        for (m = tr_dungeon_cs_add(num4, 1); m < tr_dungeon_cs_sub(num5, 1);
             m = tr_dungeon_cs_add(m, 1)) {
            for (n = tr_dungeon_cs_add(num6, 1); n < tr_dungeon_cs_sub(num7, 1);
                 n = tr_dungeon_cs_add(n, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, m, n, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->wall_type[id] = (uint16_t)wall_type;
            }
        }
        num11 = 0;
        rc = tr_dungeon_conv_i32(num, &num_i);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_next_max(&sim->gen_rand, num_i, 24507u, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0) {
            rc = tr_dungeon_next_range(&sim->gen_rand, 1, 3, 24508u, &num11);
            if (rc != TR_WG_OK)
                return rc;
        }
        left = vector2d.x - num * 0.5 - (double)num11;
        right = vector2d.x + num * 0.5 + (double)num11;
        top = vector2d.y - num * 0.5 - (double)num11;
        bot = vector2d.y + num * 0.5 + (double)num11;
        rc = tr_dungeon_conv_i32(left, &num4);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(right, &num5);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(top, &num6);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(bot, &num7);
        if (rc != TR_WG_OK)
            return rc;
        if (num4 < 0)
            num4 = 0;
        if (num5 > max_x)
            num5 = max_x;
        if (num6 < 0)
            num6 = 0;
        if (num7 > max_y)
            num7 = max_y;
        for (k = num4; k < num5; k = tr_dungeon_cs_add(k, 1)) {
            for (l = num6; l < num7; l = tr_dungeon_cs_add(l, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, k, l, &id);
                if (rc != TR_WG_OK)
                    return rc;
                tr_dungeon_set_active(w, id, 0);
                rc = tr_worldgen_place_wall(sim, k, l, wall_type, true);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        if (sim->d_surface)
            num3 = 0;
        vector2d.x += zero.x;
        vector2d.y += zero.y;
        if (vector2d.y < sim->main_world_surface)
            zero.y *= 0.98;
    }
    rc = tr_dungeon_conv_i32(vector2d.x, &sim->dungeon_x);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y, &sim->dungeon_y);
    if (rc != TR_WG_OK)
        return rc;
    return TR_WG_OK;
}
