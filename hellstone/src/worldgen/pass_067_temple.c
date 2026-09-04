/* WorldGen.cs "Temple" pass (part 2). Mayan traps, buried lihzahrd chests,
 * lihzahrd statues, lihzahrd furniture, and lihzahrd paintings.
 * WorldGen.cs:10733-10738, templePart2 21792-21961, mayanTrap 4064-4411. */

#include "terraria/worldgen_pass_067_temple.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"

#define TR_WIRE_1_RED   UINT32_C(0x10000000)
#define TR_WIRE_2_BLUE  UINT32_C(0x20000000)
#define TR_WIRE_3_GREEN UINT32_C(0x40000000)

static inline int active_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static inline int nactive_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;

    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    return ((w->state[id].bits & TR_STATE_ACTIVE) != 0)
        && ((w->state[id].bits & TR_STATE_ACTUATED) == 0);
}

static inline uint16_t type_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static inline uint16_t wall_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return w->wall_type[tr_tile_id(w, x, y)];
}

static inline void place_wire(tr_world_t *w, int32_t x, int32_t y, int32_t wire_idx)
{
    size_t id;

    if (x >= 0 && y >= 0 && x < w->width && y < w->height) {
        id = tr_tile_id(w, x, y);
        switch (wire_idx) {
        case 0:
            w->state[id].bits |= TR_WIRE_1_RED;
            break;
        case 1:
            w->state[id].bits |= TR_WIRE_2_BLUE;
            break;
        case 2:
            w->state[id].bits |= TR_WIRE_3_GREEN;
            break;
        default:
            break;
        }
    }
}

static inline int32_t get_wire_choice(const tr_world_t *w, int32_t x, int32_t y, int32_t initial)
{
    int32_t choice = initial;
    size_t id;

    if (x >= 0 && y >= 0 && x < w->width && y < w->height) {
        id = tr_tile_id(w, x, y);
        if ((w->state[id].bits & TR_WIRE_1_RED) != 0)
            choice = 0;
        if ((w->state[id].bits & TR_WIRE_2_BLUE) != 0)
            choice = 1;
        if ((w->state[id].bits & TR_WIRE_3_GREEN) != 0)
            choice = 2;
    }
    return choice;
}

static void wire_line(tr_world_t *w, int32_t x_start, int32_t y_start,
                      int32_t x_end, int32_t y_end, int32_t wire_idx)
{
    int32_t x = x_start;
    int32_t y = y_start;

    while (x != x_end || y != y_end) {
        place_wire(w, x, y, wire_idx);
        if (x > x_end)
            x--;
        if (x < x_end)
            x++;
        place_wire(w, x, y, wire_idx);
        if (y > y_end)
            y--;
        if (y < y_end)
            y++;
        place_wire(w, x, y, wire_idx);
    }
}

/* WorldGen.cs 4064-4411 mayanTrap. */
static int mayan_trap(tr_worldgen_sim_t *sim, int32_t x2, int32_t y2)
{
    tr_world_t *w = sim->world;
    int32_t num = 1;
    int32_t num2;
    int rc;

    if (tr_rng_next_max(&sim->gen_rand, 3, 0) == 0)
        num = 0;

    num2 = y2;
    while (tr_worldgen_solid_or_sloped_tile(sim, x2, num2) != 1) {
        num2++;
        if (num2 >= sim->identity.max_tiles_y - 300)
            return 0;
    }

    if (type_xy(w, x2, num2) == 232 || type_xy(w, x2, num2) == 10)
        return 0;

    num2--;
    if (x2 >= 0 && num2 >= 0 && x2 < w->width && num2 < w->height
        && tr_worldgen_tile_lava_with_amount(w, tr_tile_id(w, x2, num2)))
        return 0;

    if (nactive_xy(w, x2, num2) || nactive_xy(w, x2 - 1, num2) || nactive_xy(w, x2 + 1, num2)
        || nactive_xy(w, x2, num2 - 1) || nactive_xy(w, x2 - 1, num2 - 1)
        || nactive_xy(w, x2 + 1, num2 - 1) || nactive_xy(w, x2, num2 - 2)
        || nactive_xy(w, x2 - 1, num2 - 2) || nactive_xy(w, x2 + 1, num2 - 2))
        return 0;

    if (type_xy(w, x2, num2 + 1) == 10 || type_xy(w, x2, num2 + 1) == 48
        || type_xy(w, x2, num2 + 1) == 232)
        return 0;

    switch (num) {
    case 0: {
        int32_t num12 = x2;
        int32_t num13 = num2 - tr_rng_next_max(&sim->gen_rand, 3, 0);
        int32_t num14, num15, num16, num17;
        int flag = 0;
        int flag2 = 0;
        int32_t num18 = 0;
        int32_t num19;
        int32_t num20;
        int32_t style2;
        int32_t num21;
        int32_t num22;
        uint16_t t12_13;

        while (tr_worldgen_in_world_sim(sim, num12, num13, 5)
               && tr_worldgen_solid_or_sloped_tile(sim, num12, num13) != 1) {
            num12--;
        }
        num14 = num12;

        for (num12 = x2; tr_worldgen_in_world_sim(sim, num12, num13, 5)
                         && tr_worldgen_solid_or_sloped_tile(sim, num12, num13) != 1;
             num12++) {
        }
        num15 = num12;

        num16 = x2 - num14;
        num17 = num15 - x2;

        if (num16 > 5 && num16 < 50)
            flag = 1;
        if (num17 > 5 && num17 < 50)
            flag2 = 1;

        if (flag && tr_worldgen_solid_or_sloped_tile(sim, num14, num13 + 1) != 1)
            flag = 0;
        if (flag2 && tr_worldgen_solid_or_sloped_tile(sim, num15, num13 + 1) != 1)
            flag2 = 0;

        if (flag && (type_xy(w, num14, num13) == 10 || type_xy(w, num14, num13) == 48
                     || type_xy(w, num14, num13 + 1) == 10 || type_xy(w, num14, num13 + 1) == 48))
            flag = 0;
        if (flag2 && (type_xy(w, num15, num13) == 10 || type_xy(w, num15, num13) == 48
                      || type_xy(w, num15, num13 + 1) == 10 || type_xy(w, num15, num13 + 1) == 48))
            flag2 = 0;

        if (flag && flag2) {
            num18 = 1;
            num12 = num14;
            if (tr_rng_next_max(&sim->gen_rand, 2, 0) == 0) {
                num12 = num15;
                num18 = -1;
            }
        } else if (flag2) {
            num12 = num15;
            num18 = -1;
        } else {
            if (!flag)
                return 0;
            num12 = num14;
            num18 = 1;
        }

        if (wall_xy(w, num12, num13) != 87)
            return 0;

        t12_13 = type_xy(w, num12, num13);
        if (t12_13 == 190 || t12_13 == 135 || t12_13 == 137
            || t12_13 == 232 || t12_13 == 237 || t12_13 == 10)
            return 0;

        rc = tr_worldgen_place_tile(sim, x2, num2, 135, true, true, -1, 6);
        if (rc < 0)
            return rc;

        rc = tr_worldgen_kill_tile_basic(sim, num12, num13);
        if (rc < 0)
            return rc;

        num19 = tr_rng_next_max(&sim->gen_rand, 3, 0);
        num19 = get_wire_choice(w, x2, num2, num19);

        num20 = abs(num12 - x2);
        style2 = 1;
        if (num20 < 10 && tr_rng_next_max(&sim->gen_rand, 3, 0) != 0)
            style2 = 2;

        rc = tr_worldgen_place_tile(sim, num12, num13, 137, true, true, -1, style2);
        if (rc < 0)
            return rc;

        if (num18 == 1)
            w->state[tr_tile_id(w, num12, num13)].frame_x += 18;

        num21 = tr_rng_next_max(&sim->gen_rand, 5, 0);
        num22 = num13;
        while (num21 > 0) {
            num21--;
            num22--;
            if (tr_worldgen_solid_tile(sim, num12, num22, 0) != 1
                || tr_worldgen_solid_tile(sim, num12 - num18, num22, 0) != 1
                || tr_worldgen_solid_or_sloped_tile(sim, num12 + num18, num22) == 1)
                break;

            rc = tr_worldgen_place_tile(sim, num12, num22, 137, true, true, -1, style2);
            if (rc < 0)
                return rc;

            if (num18 == 1)
                w->state[tr_tile_id(w, num12, num22)].frame_x += 18;

            place_wire(w, num12, num22, num19);
        }

        wire_line(w, x2, num2, num12, num13, num19);
        return 1;
    }
    case 1: {
        int32_t num3 = x2;
        int32_t num4 = num2;
        int32_t num5;
        int32_t num6;
        int32_t style;
        uint16_t t3_4;
        int i;

        while (tr_worldgen_solid_or_sloped_tile(sim, num3, num4) != 1) {
            num4--;
            if ((double)num4 < sim->main_world_surface)
                return 0;
        }

        num5 = abs(num4 - num2);
        if (num5 < 3)
            return 0;

        num6 = tr_rng_next_max(&sim->gen_rand, 3, 0);
        num6 = get_wire_choice(w, x2, num2, num6);

        style = 3;
        if (num5 < 16 && tr_rng_next_max(&sim->gen_rand, 3, 0) != 0)
            style = 4;

        t3_4 = type_xy(w, num3, num4);
        if (t3_4 == 135 || t3_4 == 137 || t3_4 == 232 || t3_4 == 237 || t3_4 == 10)
            return 0;

        if (wall_xy(w, num3, num4) != 87)
            return 0;

        rc = tr_worldgen_place_tile(sim, x2, num2, 135, true, true, -1, 6);
        if (rc < 0)
            return rc;

        rc = tr_worldgen_place_tile(sim, num3, num4, 137, true, true, -1, style);
        if (rc < 0)
            return rc;

        for (i = 0; i < 2; i++) {
            int32_t num7 = tr_rng_next_range(&sim->gen_rand, 1, 5, 0);
            int32_t num8 = num3;
            int32_t num9 = (i == 1) ? 1 : -1;

            while (num7 > 0) {
                num7--;
                num8 += num9;
                if (tr_worldgen_solid_tile(sim, num8, num4 - 1, 0) != 1
                    || tr_worldgen_solid_or_sloped_tile(sim, num8, num4 + 1) == 1)
                    break;

                rc = tr_worldgen_place_tile(sim, num8, num4, 137, true, true, -1, style);
                if (rc < 0)
                    return rc;

                place_wire(w, num8, num4, num6);
            }
        }

        wire_line(w, x2, num2, num3, num4, num6);
        return 1;
    }
    default:
        return 0;
    }
}

/* WorldGen.cs 21792-21961 templePart2. */
static int temple_part2(tr_worldgen_sim_t *sim)
{
    tr_world_t *w = sim->world;
    int32_t tLeft = sim->t_left;
    int32_t tRight = sim->t_right;
    int32_t tTop = sim->t_top;
    int32_t tBottom = sim->t_bottom;
    int32_t tRooms = sim->t_rooms;
    double num;
    double num5;
    double num8;
    double num13;
    int32_t num2;
    int32_t num18;
    int32_t contain = 1293;
    int rc;

    /* Stage 1: Mayan Traps */
    num = (double)tRooms * 1.9;
    num *= 1.0 + (double)tr_rng_next_range(&sim->gen_rand, -15, 16, 0) * 0.01;
    num2 = 0;
    while (num > 0.0) {
        int32_t num3 = tr_rng_next_range(&sim->gen_rand, tLeft, tRight, 0);
        int32_t num4 = tr_rng_next_range(&sim->gen_rand, tTop, tBottom, 0);
        if (wall_xy(w, num3, num4) == 87 && !active_xy(w, num3, num4)) {
            int trap_res = mayan_trap(sim, num3, num4);
            if (trap_res < 0)
                return trap_res;
            if (trap_res) {
                num -= 1.0;
                num2 = 0;
            } else {
                num2++;
            }
        } else {
            num2++;
        }

        if (num2 > 100) {
            num2 = 0;
            num -= 1.0;
        }
    }

    /* Stage 2: Buried Chests */
    sim->tile_solid[232] = 0;
    num5 = (double)tRooms * 0.35;
    num5 *= 1.0 + (double)tr_rng_next_range(&sim->gen_rand, -15, 16, 0) * 0.01;
    num2 = 0;
    while (num5 > 0.0) {
        int32_t num6 = tr_rng_next_range(&sim->gen_rand, tLeft, tRight, 0);
        int32_t num7 = tr_rng_next_range(&sim->gen_rand, tTop, tBottom, 0);
        if (wall_xy(w, num6, num7) == 87 && !active_xy(w, num6, num7)) {
            int placed = 0;
            rc = tr_worldgen_add_buried_chest(sim, sim->chests, num6, num7, contain,
                                              1, 16, 0, 0, &placed);
            if (rc < 0)
                return rc;
            if (placed) {
                num5 -= 1.0;
                num2 = 0;
            }
        }

        num2++;
        if (num2 > 10000)
            break;
    }

    /* Stage 3: Statues */
    num8 = (double)tRooms * 1.25;
    num8 *= 1.0 + (double)tr_rng_next_range(&sim->gen_rand, -25, 36, 0) * 0.01;
    num2 = 0;
    while (num8 > 0.0) {
        int32_t num9;
        int32_t num10;
        int32_t num11;
        int32_t num12;

        num2++;
        num9 = tr_rng_next_range(&sim->gen_rand, tLeft, tRight, 0);
        num10 = tr_rng_next_range(&sim->gen_rand, tTop, tBottom, 0);
        if (wall_xy(w, num9, num10) != 87 || active_xy(w, num9, num10))
            continue;

        num11 = num9;
        num12 = num10;
        while (!active_xy(w, num11, num12)) {
            num12++;
            if (num12 > tBottom)
                break;
        }

        num12--;
        if (num12 <= tBottom) {
            int32_t statue_style = tr_rng_next_range(&sim->gen_rand, 43, 46, 0);
            rc = tr_worldgen_place_tile(sim, num11, num12, 105, true, false, -1, statue_style);
            if (rc < 0)
                return rc;
            if (type_xy(w, num11, num12) == 105 && active_xy(w, num11, num12))
                num8 -= 1.0;
        }
    }

    /* Stage 4: Furniture */
    num13 = (double)tRooms * 1.35;
    num13 *= 1.0 + (double)tr_rng_next_range(&sim->gen_rand, -15, 26, 0) * 0.01;
    num2 = 0;
    while (num13 > 0.0) {
        int32_t num14;
        int32_t num15;

        num2++;
        num14 = tr_rng_next_range(&sim->gen_rand, tLeft, tRight, 0);
        num15 = tr_rng_next_range(&sim->gen_rand, tTop, tBottom, 0);
        if (wall_xy(w, num14, num15) == 87 && !active_xy(w, num14, num15)) {
            int32_t num16 = num14;
            int32_t num17 = num15;
            while (!active_xy(w, num16, num17)) {
                num17++;
                if (num17 > tBottom)
                    break;
            }

            num17--;
            if (num17 <= tBottom) {
                int32_t furn_choice = tr_rng_next_max(&sim->gen_rand, 3, 0);
                switch (furn_choice) {
                case 0:
                    rc = tr_worldgen_place_tile(sim, num16, num17, 18, true, false, -1, 10);
                    if (rc < 0)
                        return rc;
                    if (type_xy(w, num16, num17) == 18 && active_xy(w, num16, num17))
                        num13 -= 1.0;
                    break;
                case 1:
                    rc = tr_worldgen_place_tile(sim, num16, num17, 14, true, false, -1, 9);
                    if (rc < 0)
                        return rc;
                    if (type_xy(w, num16, num17) == 14 && active_xy(w, num16, num17))
                        num13 -= 1.0;
                    break;
                case 2:
                    rc = tr_worldgen_place_tile(sim, num16, num17, 15, true, false, -1, 12);
                    if (rc < 0)
                        return rc;
                    if (type_xy(w, num16, num17) == 15 && active_xy(w, num16, num17))
                        num13 -= 1.0;
                    break;
                }
            }
        }

        if (num2 > 10000)
            break;
    }

    /* Stage 5: Paintings */
    num18 = 1;
    if (sim->identity.max_tiles_x > 4200)
        num18++;
    if (sim->identity.max_tiles_x > 6400)
        num18 += tr_rng_next_max(&sim->gen_rand, 2, 0);

    num2 = 0;
    while (num18 > 0) {
        int32_t num19;
        int32_t num20;

        num2++;
        num19 = tr_rng_next_range(&sim->gen_rand, tLeft, tRight, 0);
        num20 = tr_rng_next_range(&sim->gen_rand, tTop, tBottom, 0);
        if (wall_xy(w, num19, num20) == 87 && !active_xy(w, num19, num20)) {
            int flag = 0;
            for (int32_t i = -70; i <= 70; i++) {
                for (int32_t j = -70; j <= 70; j++) {
                    int32_t num21 = i + num19;
                    int32_t num22 = j + num20;
                    if (!tr_worldgen_in_world_sim(sim, num21, num22, 5))
                        continue;
                    if (active_xy(w, num21, num22)) {
                        uint16_t t = type_xy(w, num21, num22);
                        if (t == 240) {
                            flag = 1;
                            break;
                        }
                        if (i >= -4 && i <= 4 && j >= -4 && j <= 4 && t == 226) {
                            flag = 1;
                            break;
                        }
                    }
                }
                if (flag)
                    break;
            }

            if (flag)
                continue;

            rc = tr_worldgen_place_tile(sim, num19, num20, 240, true, false, -1, 88);
            if (rc < 0)
                return rc;
            if (rc > 0)
                num18--;
        }

        if (num2 > 10000)
            break;
    }

    sim->tile_solid[232] = 1;
    return TR_WG_OK;
}

/* WorldGen.cs 10733-10738 GenerationPass "Temple". */
int tr_worldgen_pass_067_temple(tr_worldgen_sim_t *sim)
{
    int rc;

    if (sim == NULL || sim->world == NULL || sim->chests == NULL)
        return TR_WG_ERR_INVAL;

    if (sim->world->tile_type == NULL || sim->world->wall_type == NULL
        || sim->world->liquid == NULL || sim->world->visibility == NULL
        || sim->world->state == NULL)
        return TR_WG_ERR_INVAL;

    if (sim->world->width <= 0 || sim->world->height <= 0)
        return TR_WG_ERR_INVAL;

    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;

    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;

    if (sim->tile_solid == NULL || sim->tile_solid_len <= 232)
        return TR_WG_ERR_INVAL;

    sim->tile_solid[162] = 0;
    sim->tile_solid[226] = 1;

    rc = temple_part2(sim);
    if (rc != TR_WG_OK)
        return rc;

    sim->tile_solid[232] = 0;
    return TR_WG_OK;
}
