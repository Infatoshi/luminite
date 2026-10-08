/* arena_combat_cq.h: Collision.CanHit and Collision.CanHitLine for the
 * combat lane, ported from src/collision/collision_query.c with the
 * collision query replaced by the slim sim: Projectile.CanHitWithMeleeWeapon
 * (combat.c combat_init_cq) binds the live Main.tileSolid / tileSolidTop
 * (699 entries, sim->world.tile_solid / tile_solid_top) and
 * sim->world.max_tiles_x / max_tiles_y, so the static s_cq of the C file
 * becomes the explicit sim argument. Owner: combat lane. */
#ifndef TG_ARENA_COMBAT_CQ_H
#define TG_ARENA_COMBAT_CQ_H

#include "arena_dev.h"

TG_HD static inline int32_t tg_cq_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

TG_HD static inline int32_t tg_cq_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

TG_HD static inline int32_t tg_cq_abs_i32(int32_t x)
{
    if (x >= 0)
        return x;
    return (int32_t)(0u - (uint32_t)x);
}

TG_HD static inline int32_t tg_cq_sign_i32(int32_t x)
{
    if (x < 0)
        return -1;
    if (x > 0)
        return 1;
    return 0;
}

TG_HD static inline int tg_cq_tile_index(const tg_sim_t *sim, int32_t x, int32_t y, size_t *id)
{
    if (x < 0 || y < 0 || x >= sim->world.max_tiles_x || y >= sim->world.max_tiles_y)
        return 0;
    *id = tr_tile_id(&sim->tiles.world, x, y);
    return 1;
}

/* tbl_solid / tbl_solid_top with the live 699-entry tables. */
TG_HD static inline int tg_cq_tbl_solid(const tg_sim_t *sim, int32_t type, int *threw)
{
    if (type < 0 || type >= 699) {
        *threw = 1;
        return 0;
    }
    return sim->world.tile_solid[type] != 0;
}

TG_HD static inline int tg_cq_tbl_solid_top(const tg_sim_t *sim, int32_t type, int *threw)
{
    if (type < 0 || type >= 699) {
        *threw = 1;
        return 0;
    }
    return sim->world.tile_solid_top[type] != 0;
}

/* active, not actuated, solid, not solidTop. */
TG_HD static TG_FN int tg_cq_blocks_core(const tg_sim_t *sim, size_t id, int *threw)
{
    const tr_world_t *w = &sim->tiles.world;
    uint32_t bits = tg_rd_state(w, id).bits;
    int32_t type;

    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)tg_rd_tile_type(w, id);
    if (!tg_cq_tbl_solid(sim, type, threw))
        return 0;
    if (*threw)
        return 0;
    if (tg_cq_tbl_solid_top(sim, type, threw))
        return 0;
    return 1;
}

TG_HD static TG_FN int tg_cq_blocks_flat(const tg_sim_t *sim, size_t id, int *threw)
{
    uint32_t bits;
    int core;

    core = tg_cq_blocks_core(sim, id, threw);
    if (*threw || !core)
        return 0;
    bits = tg_rd_state(&sim->tiles.world, id).bits;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    return 1;
}

TG_HD static inline int32_t tg_cq_clamp_canhit(int32_t v, int32_t max_tiles)
{
    if (v <= 1)
        v = 1;
    if (v >= max_tiles)
        v = tg_cq_sub(max_tiles, 1);
    return v;
}

/* tr_collision_can_hit, collision_query.c 196. */
TG_HD static TG_FN int tg_collision_can_hit(const tg_sim_t *sim, float x1, float y1, int32_t w1,
                                      int32_t h1, float x2, float y2, int32_t w2, int32_t h2)
{
    int32_t p1x = tr_f32_to_i32(x1);
    int32_t p1y = tr_f32_to_i32(y1);
    int32_t p2x = tr_f32_to_i32(x2);
    int32_t p2y = tr_f32_to_i32(y2);
    int32_t num = tg_cq_add(p1x, w1 / 2) / 16;
    int32_t num2 = tg_cq_add(p1y, h1 / 2) / 16;
    int32_t num3 = tg_cq_add(p2x, w2 / 2) / 16;
    int32_t num4 = tg_cq_add(p2y, h2 / 2) / 16;

    num = tg_cq_clamp_canhit(num, sim->world.max_tiles_x);
    num3 = tg_cq_clamp_canhit(num3, sim->world.max_tiles_x);
    num2 = tg_cq_clamp_canhit(num2, sim->world.max_tiles_y);
    num4 = tg_cq_clamp_canhit(num4, sim->world.max_tiles_y);
    for (;;) {
        int32_t num5 = tg_cq_abs_i32(tg_cq_sub(num, num3));
        int32_t num6 = tg_cq_abs_i32(tg_cq_sub(num2, num4));
        size_t id;
        int threw = 0;
        int blk;

        if (num == num3 && num2 == num4)
            return 1;
        if (num5 > num6) {
            size_t id_up;
            size_t id_dn;
            int a;
            int b;

            num = (num >= num3) ? tg_cq_sub(num, 1) : tg_cq_add(num, 1);
            if (!tg_cq_tile_index(sim, num, tg_cq_sub(num2, 1), &id_up))
                return 0;
            if (!tg_cq_tile_index(sim, num, tg_cq_add(num2, 1), &id_dn))
                return 0;
            a = tg_cq_blocks_flat(sim, id_up, &threw);
            if (threw)
                return 0;
            b = tg_cq_blocks_flat(sim, id_dn, &threw);
            if (threw)
                return 0;
            if (a && b)
                return 0;
        } else {
            size_t id_l;
            size_t id_r;
            int a;
            int b;

            num2 = (num2 >= num4) ? tg_cq_sub(num2, 1) : tg_cq_add(num2, 1);
            if (!tg_cq_tile_index(sim, tg_cq_sub(num, 1), num2, &id_l))
                return 0;
            if (!tg_cq_tile_index(sim, tg_cq_add(num, 1), num2, &id_r))
                return 0;
            a = tg_cq_blocks_flat(sim, id_l, &threw);
            if (threw)
                return 0;
            b = tg_cq_blocks_flat(sim, id_r, &threw);
            if (threw)
                return 0;
            if (a && b)
                return 0;
        }
        if (!tg_cq_tile_index(sim, num, num2, &id))
            return 0;
        blk = tg_cq_blocks_core(sim, id, &threw);
        if (threw)
            return 0;
        if (blk)
            return 0;
    }
}

/* tr_collision_can_hit_line, collision_query.c 276. */
TG_HD static TG_FN int tg_collision_can_hit_line(const tg_sim_t *sim, float x1, float y1, int32_t w1,
                                           int32_t h1, float x2, float y2, int32_t w2,
                                           int32_t h2)
{
    int32_t num = tr_f32_to_i32((x1 + (float)(w1 / 2)) / 16.0f);
    int32_t num2 = tr_f32_to_i32((y1 + (float)(h1 / 2)) / 16.0f);
    int32_t num3 = tr_f32_to_i32((x2 + (float)(w2 / 2)) / 16.0f);
    int32_t num4 = tr_f32_to_i32((y2 + (float)(h2 / 2)) / 16.0f);
    float num5;
    float num6;
    float num7 = 1.0f;
    float num8 = 1.0f;
    float num9 = 0.0f;
    float num10 = 0.0f;
    int32_t num11 = 1;
    int32_t num12;
    int32_t num13;
    int32_t num14;
    int32_t num15;
    int flag = 0;
    int flag2 = 0;

    num = tg_cq_clamp_canhit(num, sim->world.max_tiles_x);
    num3 = tg_cq_clamp_canhit(num3, sim->world.max_tiles_x);
    num2 = tg_cq_clamp_canhit(num2, sim->world.max_tiles_y);
    num4 = tg_cq_clamp_canhit(num4, sim->world.max_tiles_y);
    num5 = (float)tg_cq_abs_i32(tg_cq_sub(num, num3));
    num6 = (float)tg_cq_abs_i32(tg_cq_sub(num2, num4));
    if (num5 == 0.0f && num6 == 0.0f)
        return 1;
    if (num5 == 0.0f || num6 == 0.0f) {
        if (num5 == 0.0f)
            num7 = 0.0f;
        if (num6 == 0.0f)
            num8 = 0.0f;
    } else if (num5 > num6) {
        num7 = num5 / num6;
    } else {
        num8 = num6 / num5;
    }
    if (num2 < num4)
        num11 = 2;
    num12 = tr_f32_to_i32(num5);
    num13 = tr_f32_to_i32(num6);
    num14 = tg_cq_sign_i32(tg_cq_sub(num3, num));
    num15 = tg_cq_sign_i32(tg_cq_sub(num4, num2));
    do {
        if (num11 == 2) {
            int32_t num17;
            int32_t j;

            num9 += num7;
            num17 = tr_f32_to_i32(num9);
            num9 = fmodf(num9, 1.0f);
            for (j = 0; j < num17; j++) {
                size_t id4;
                size_t id5;
                size_t id6;
                int threw = 0;
                int a;
                int b;
                int c;

                if (!tg_cq_tile_index(sim, num, tg_cq_sub(num2, 1), &id4))
                    return 0;
                if (!tg_cq_tile_index(sim, num, num2, &id6))
                    return 0;
                if (!tg_cq_tile_index(sim, num, tg_cq_add(num2, 1), &id5))
                    return 0;
                a = tg_cq_blocks_core(sim, id4, &threw);
                if (threw)
                    return 0;
                b = tg_cq_blocks_core(sim, id5, &threw);
                if (threw)
                    return 0;
                c = tg_cq_blocks_core(sim, id6, &threw);
                if (threw)
                    return 0;
                if (a || b || c)
                    return 0;
                if (num12 == 0 && num13 == 0) {
                    flag = 1;
                    break;
                }
                num = tg_cq_add(num, num14);
                num12 = tg_cq_sub(num12, 1);
                if (num12 == 0 && num13 == 0 && num17 == 1)
                    flag2 = 1;
            }
            if (num13 != 0)
                num11 = 1;
        } else if (num11 == 1) {
            int32_t num16;
            int32_t i;

            num10 += num8;
            num16 = tr_f32_to_i32(num10);
            num10 = fmodf(num10, 1.0f);
            for (i = 0; i < num16; i++) {
                size_t id_l;
                size_t id_c;
                size_t id_r;
                int threw = 0;
                int a;
                int b;
                int c;

                if (!tg_cq_tile_index(sim, tg_cq_sub(num, 1), num2, &id_l))
                    return 0;
                if (!tg_cq_tile_index(sim, num, num2, &id_c))
                    return 0;
                if (!tg_cq_tile_index(sim, tg_cq_add(num, 1), num2, &id_r))
                    return 0;
                a = tg_cq_blocks_core(sim, id_l, &threw);
                if (threw)
                    return 0;
                b = tg_cq_blocks_core(sim, id_r, &threw);
                if (threw)
                    return 0;
                c = tg_cq_blocks_core(sim, id_c, &threw);
                if (threw)
                    return 0;
                if (a || b || c)
                    return 0;
                if (num12 == 0 && num13 == 0) {
                    flag = 1;
                    break;
                }
                num2 = tg_cq_add(num2, num15);
                num13 = tg_cq_sub(num13, 1);
                if (num12 == 0 && num13 == 0 && num16 == 1)
                    flag2 = 1;
            }
            if (num12 != 0)
                num11 = 2;
        }
        {
            size_t id7;
            int threw = 0;
            int blk;

            if (!tg_cq_tile_index(sim, num, num2, &id7))
                return 0;
            blk = tg_cq_blocks_core(sim, id7, &threw);
            if (threw)
                return 0;
            if (blk)
                return 0;
        }
    } while (!(flag || flag2));
    return 1;
}

#endif
