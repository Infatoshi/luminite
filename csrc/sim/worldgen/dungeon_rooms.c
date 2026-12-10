#include "terraria/worldgen_dungeon_rooms.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

/* WorldGen.DungeonRoom:25261-25379. */
int tr_worldgen_dungeon_room(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             uint16_t tile_type, int32_t wall_type)
{
    tr_world_t *w;
    tr_vec2d_t vel;
    tr_vec2d_t pos;
    int32_t num_i;
    int32_t num2;
    int32_t draw;
    int32_t k;
    int32_t l;
    double num;
    double num3;
    double num4;
    double num5;
    double num6;
    int rc;

    rc = tr_dungeon_require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_require_standard(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rc = tr_dungeon_next_range(&sim->gen_rand, 15, 30, 25263u, &num_i);
    if (rc != TR_WG_OK)
        return rc;
    num = (double)num_i;
    rc = tr_dungeon_next_range(&sim->gen_rand, -10, 11, 25265u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    vel.x = (double)draw * 0.1;
    rc = tr_dungeon_next_range(&sim->gen_rand, -10, 11, 25266u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    vel.y = (double)draw * 0.1;
    pos.x = (double)i;
    pos.y = (double)j - num / 2.0;
    rc = tr_dungeon_next_range(&sim->gen_rand, 10, 20, 25270u, &num2);
    if (rc != TR_WG_OK)
        return rc;
    num3 = pos.x;
    num4 = pos.x;
    num5 = pos.y;
    num6 = pos.y;
    while (num2 > 0) {
        int32_t num7;
        int32_t num8;
        int32_t num9;
        int32_t num10;
        double left;
        double right;
        double top;
        double bot;

        num2--;
        left = pos.x - num * 0.8 - 5.0;
        right = pos.x + num * 0.8 + 5.0;
        top = pos.y - num * 0.8 - 5.0;
        bot = pos.y + num * 0.8 + 5.0;
        rc = tr_dungeon_conv_i32(left, &num7);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(right, &num8);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(top, &num9);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(bot, &num10);
        if (rc != TR_WG_OK)
            return rc;
        if (num7 < 0)
            num7 = 0;
        if (num8 > sim->identity.max_tiles_x)
            num8 = sim->identity.max_tiles_x;
        if (num9 < 0)
            num9 = 0;
        if (num10 > sim->identity.max_tiles_y)
            num10 = sim->identity.max_tiles_y;
        for (k = num7; k < num8; k = tr_dungeon_cs_add(k, 1)) {
            for (l = num9; l < num10; l = tr_dungeon_cs_add(l, 1)) {
                size_t id;

                if (k < sim->d_min_x)
                    sim->d_min_x = k;
                if (k > sim->d_max_x)
                    sim->d_max_x = k;
                if (l > sim->d_max_y)
                    sim->d_max_y = l;
                rc = tr_dungeon_tile_id(w, k, l, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->liquid[id].amount = 0;
                if (!tr_dungeon_wall_dungeon((int32_t)w->wall_type[id])) {
                    tr_dungeon_clear_slope(w, id);
                    tr_dungeon_set_active(w, id, 1);
                    w->tile_type[id] = tile_type;
                }
            }
        }
        for (k = tr_dungeon_cs_add(num7, 1); k < tr_dungeon_cs_sub(num8, 1);
             k = tr_dungeon_cs_add(k, 1)) {
            for (l = tr_dungeon_cs_add(num9, 1); l < tr_dungeon_cs_sub(num10, 1);
                 l = tr_dungeon_cs_add(l, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, k, l, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->wall_type[id] = (uint16_t)wall_type;
            }
        }
        left = pos.x - num * 0.5;
        right = pos.x + num * 0.5;
        top = pos.y - num * 0.5;
        bot = pos.y + num * 0.5;
        rc = tr_dungeon_conv_i32(left, &num7);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(right, &num8);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(top, &num9);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(bot, &num10);
        if (rc != TR_WG_OK)
            return rc;
        if (num7 < 0)
            num7 = 0;
        if (num8 > sim->identity.max_tiles_x)
            num8 = sim->identity.max_tiles_x;
        if (num9 < 0)
            num9 = 0;
        if (num10 > sim->identity.max_tiles_y)
            num10 = sim->identity.max_tiles_y;
        if ((double)num7 < num3)
            num3 = (double)num7;
        if ((double)num8 > num4)
            num4 = (double)num8;
        if ((double)num9 < num5)
            num5 = (double)num9;
        if ((double)num10 > num6)
            num6 = (double)num10;
        for (k = num7; k < num8; k = tr_dungeon_cs_add(k, 1)) {
            for (l = num9; l < num10; l = tr_dungeon_cs_add(l, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, k, l, &id);
                if (rc != TR_WG_OK)
                    return rc;
                tr_dungeon_set_active(w, id, 0);
                w->wall_type[id] = (uint16_t)wall_type;
            }
        }
        pos.x += vel.x;
        pos.y += vel.y;
        rc = tr_dungeon_next_range(&sim->gen_rand, -10, 11, 25355u, &draw);
        if (rc != TR_WG_OK)
            return rc;
        vel.x += (double)draw * 0.05;
        rc = tr_dungeon_next_range(&sim->gen_rand, -10, 11, 25356u, &draw);
        if (rc != TR_WG_OK)
            return rc;
        vel.y += (double)draw * 0.05;
        if (vel.x > 1.0)
            vel.x = 1.0;
        if (vel.x < -1.0)
            vel.x = -1.0;
        if (vel.y > 1.0)
            vel.y = 1.0;
        if (vel.y < -1.0)
            vel.y = -1.0;
    }
    if (sim->num_d_rooms < 0)
        return TR_WG_ERR_INVAL;
    if (sim->num_d_rooms >= TR_WG_DROOM_CAP)
        return TR_WG_ERR_OVERFLOW;
    rc = tr_dungeon_conv_i32(pos.x, &sim->d_room_x[sim->num_d_rooms]);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(pos.y, &sim->d_room_y[sim->num_d_rooms]);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(num, &sim->d_room_size[sim->num_d_rooms]);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(num3, &sim->d_room_l[sim->num_d_rooms]);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(num4, &sim->d_room_r[sim->num_d_rooms]);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(num5, &sim->d_room_t[sim->num_d_rooms]);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(num6, &sim->d_room_b[sim->num_d_rooms]);
    if (rc != TR_WG_OK)
        return rc;
    sim->d_room_treasure[sim->num_d_rooms] = false;
    sim->num_d_rooms++;
    return TR_WG_OK;
}
