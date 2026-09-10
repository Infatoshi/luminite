/* Collision.SwitchTiles pressure-plate arm and Wiring.HitSwitch / TripWire.
 * Oracle: Collision.cs:2250, Wiring.cs:220 / 454 / 723 / 859.
 *
 * Overlap with world-wiring-mech wiring.c: TripWire, HitWire, HitWireSingle,
 * ToggleTorch. That lane's HitSwitch is timer 144 only and UNIMP for 135/136.
 * This file owns the plate/switch HitSwitch arm and the trip pieces a plate
 * fixture reaches (torch toggle, inactive/dirt/plate no-op). */

#include "world_update_priv.h"

#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world/pressure_plate.h"

#ifndef TR_STATE_WIRE_RED
#define TR_STATE_WIRE_RED    UINT32_C(0x10000000)
#define TR_STATE_WIRE_BLUE   UINT32_C(0x20000000)
#define TR_STATE_WIRE_GREEN  UINT32_C(0x40000000)
#define TR_STATE_WIRE_YELLOW UINT32_C(0x80000000)
#endif

enum {
    TR_PP_CAP = 4096
};

typedef struct {
    int16_t x;
    int16_t y;
} pp_pt_t;

typedef struct {
    pp_pt_t pts[TR_PP_CAP];
    int32_t head;
    int32_t n;
} pp_deq_t;

typedef struct {
    pp_pt_t pts[TR_PP_CAP];
    uint8_t val[TR_PP_CAP];
    int32_t n;
} pp_map_t;

static pp_deq_t s_wire_list;
static pp_deq_t s_wire_dir;
static pp_map_t s_wire_skip;
static pp_map_t s_to_process;
static tr_tick_vec2_t s_teleport_save[8];

static int pp_unimp(tr_tick_sim_t *sim, int line, const char *fmt, ...)
{
    char buf[480];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Wiring.cs:%d %s", line, buf);
}

static int pp_unimp_col(tr_tick_sim_t *sim, int line, const char *fmt, ...)
{
    char buf[480];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Collision.cs:%d %s", line, buf);
}

static void deq_clear(pp_deq_t *d)
{
    d->head = 0;
    d->n = 0;
}

static int deq_push_back(pp_deq_t *d, int16_t x, int16_t y)
{
    int32_t i;
    if (d->n >= TR_PP_CAP)
        return -1;
    i = (d->head + d->n) % TR_PP_CAP;
    d->pts[i].x = x;
    d->pts[i].y = y;
    d->n++;
    return 0;
}

static int deq_pop_front(pp_deq_t *d, pp_pt_t *out)
{
    if (d->n <= 0)
        return -1;
    *out = d->pts[d->head];
    d->head = (d->head + 1) % TR_PP_CAP;
    d->n--;
    return 0;
}

static void map_clear(pp_map_t *m)
{
    m->n = 0;
}

static int map_find(const pp_map_t *m, int16_t x, int16_t y)
{
    int32_t i;
    for (i = 0; i < m->n; i++) {
        if (m->pts[i].x == x && m->pts[i].y == y)
            return i;
    }
    return -1;
}

static int map_contains(const pp_map_t *m, int16_t x, int16_t y)
{
    return map_find(m, x, y) >= 0;
}

static int map_add(pp_map_t *m, int16_t x, int16_t y, uint8_t v)
{
    if (map_find(m, x, y) >= 0)
        return -1;
    if (m->n >= TR_PP_CAP)
        return -1;
    m->pts[m->n].x = x;
    m->pts[m->n].y = y;
    m->val[m->n] = v;
    m->n++;
    return 0;
}

static void map_remove_at(pp_map_t *m, int32_t i)
{
    int32_t last;
    if (i < 0 || i >= m->n)
        return;
    last = m->n - 1;
    if (i != last) {
        m->pts[i] = m->pts[last];
        m->val[i] = m->val[last];
    }
    m->n--;
}

static int pp_wire_bit(const tr_world_t *w, int32_t x, int32_t y, int color)
{
    uint32_t bits;
    if (!wu_in_array(w, x, y))
        return 0;
    bits = w->state[wu_id(w, x, y)].bits;
    switch (color) {
    case 1:
        return (bits & TR_STATE_WIRE_RED) != 0;
    case 2:
        return (bits & TR_STATE_WIRE_BLUE) != 0;
    case 3:
        return (bits & TR_STATE_WIRE_GREEN) != 0;
    case 4:
        return (bits & TR_STATE_WIRE_YELLOW) != 0;
    default:
        return 0;
    }
}

static int pp_skip_wire(int32_t x, int32_t y)
{
    /* Wiring.SkipWire Wiring.cs:89. */
    int32_t i = map_find(&s_wire_skip, (int16_t)x, (int16_t)y);
    if (i >= 0) {
        s_wire_skip.val[i] = 1;
        return 0;
    }
    return map_add(&s_wire_skip, (int16_t)x, (int16_t)y, 1);
}

static void pp_toggle_torch(tr_world_t *w, int32_t i, int32_t j)
{
    /* Wiring.ToggleTorch Wiring.cs:2386. forcedStateWhereTrueIsOn is null. */
    int32_t fx = wu_frame_x(w, i, j);
    if (fx < 66)
        wu_set_frame_x(w, i, j, (int16_t)(fx + 66));
    else
        wu_set_frame_x(w, i, j, (int16_t)(fx - 66));
}

static int pp_hit_wire_single(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    /* Wiring.HitWireSingle Wiring.cs:859. Reached: inactive, plate 135,
     * dirt 0, torch. Other mechanism families stay fail-closed. */
    tr_world_t *w = wu_w(sim);
    uint16_t type;

    if (!wu_in_array(w, i, j))
        return TR_TICK_OK;
    if ((w->state[wu_id(w, i, j)].bits & TR_STATE_ACTUATOR) != 0)
        return pp_unimp(sim, 865, "ActuateForced at %d,%d", i, j);
    if (!wu_active(w, i, j))
        return TR_TICK_OK;
    type = wu_type(w, i, j);
    switch (type) {
    case 144:
        return pp_unimp(sim, 876, "HitWireSingle timer 144 (wiring-mech)");
    case 421:
    case 422:
        return pp_unimp(sim, 880, "HitWireSingle type %u", (unsigned)type);
    default:
        break;
    }
    if (type >= 255 && type <= 268)
        return pp_unimp(sim, 896, "HitWireSingle gemspark %u", (unsigned)type);
    if (type == 419 || type == 406 || type == 452 || type == 411
        || type == 356 || type == 663 || type == 425 || type == 405
        || type == 209 || type == 212 || type == 215)
        return pp_unimp(sim, 910, "HitWireSingle type %u", (unsigned)type);
    if (type == 130 || type == 131)
        return pp_unimp(sim, 1203, "HitWireSingle active stone %u",
                        (unsigned)type);
    if (type == 387 || type == 386 || type == 389 || type == 388)
        return pp_unimp(sim, 1220, "HitWireSingle trapdoor/gate %u",
                        (unsigned)type);
    if (type == 11 || type == 10)
        return pp_unimp(sim, 1239, "HitWireSingle door type %u",
                        (unsigned)type);
    if (tr_tile_sets_torch((int32_t)type)) {
        pp_toggle_torch(w, i, j);
        return TR_TICK_OK;
    }
    switch (type) {
    case 15:
    case 33:
    case 34:
    case 35:
    case 42:
    case 49:
    case 92:
    case 93:
    case 95:
    case 100:
    case 105:
    case 126:
    case 137:
    case 139:
    case 141:
    case 142:
    case 143:
    case 149:
    case 173:
    case 174:
    case 207:
    case 210:
    case 216:
    case 235:
    case 244:
    case 314:
    case 335:
    case 338:
    case 349:
    case 372:
    case 410:
    case 429:
    case 443:
    case 455:
    case 480:
    case 497:
    case 506:
    case 509:
    case 531:
    case 546:
    case 557:
    case 564:
    case 565:
    case 593:
    case 594:
    case 646:
    case 657:
    case 658:
        return pp_unimp(sim, 1278, "HitWireSingle type %u", (unsigned)type);
    default:
        /* Dirt, pressure plate 135, and other non-mechanism tiles. */
        return TR_TICK_OK;
    }
}

static int pp_hit_wire(tr_tick_sim_t *sim, int wire_type)
{
    /* Wiring.HitWire Wiring.cs:723. */
    pp_deq_t *next = &s_wire_list;
    pp_pt_t pt;
    int32_t i;
    int32_t seed_n;

    deq_clear(&s_wire_dir);
    seed_n = next->n;
    for (i = 0; i < seed_n; i++) {
        if (deq_pop_front(next, &pt) != 0)
            return pp_unimp(sim, 727, "HitWire empty seed");
        if (pp_skip_wire(pt.x, pt.y) != 0)
            return pp_unimp(sim, 728, "HitWire SkipWire overflow");
        if (map_add(&s_to_process, pt.x, pt.y, 4) != 0)
            return pp_unimp(sim, 729, "HitWire _toProcess Add");
        if (deq_push_back(next, pt.x, pt.y) != 0)
            return pp_unimp(sim, 730, "HitWire PushBack overflow");
        if (deq_push_back(&s_wire_dir, 0, 0) != 0)
            return pp_unimp(sim, 731, "HitWire dir PushBack overflow");
    }
    sim->world.wiring_current_wire_color = wire_type;
    while (next->n > 0) {
        pp_pt_t key;
        pp_pt_t dirpt;
        int32_t num;
        int32_t x;
        int32_t y;
        int32_t jd;
        int rc;
        if (deq_pop_front(next, &key) != 0)
            return pp_unimp(sim, 736, "HitWire PopFront");
        if (deq_pop_front(&s_wire_dir, &dirpt) != 0)
            return pp_unimp(sim, 737, "HitWire dir PopFront");
        num = dirpt.x;
        x = key.x;
        y = key.y;
        if (!map_contains(&s_wire_skip, key.x, key.y)) {
            rc = pp_hit_wire_single(sim, x, y);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (jd = 0; jd < 4; jd++) {
            int32_t num2;
            int32_t num3;
            int32_t idx;
            uint8_t b;
            uint16_t t2;
            pp_pt_t point2;
            switch (jd) {
            case 0:
                num2 = x;
                num3 = y + 1;
                break;
            case 1:
                num2 = x;
                num3 = y - 1;
                break;
            case 2:
                num2 = x + 1;
                num3 = y;
                break;
            default:
                num2 = x - 1;
                num3 = y;
                break;
            }
            if (num2 < 2 || num2 >= sim->world.max_tiles_x - 2
                || num3 < 2 || num3 >= sim->world.max_tiles_y - 2)
                continue;
            if (!wu_in_array(wu_wc(sim), num2, num3)
                || !wu_in_array(wu_wc(sim), x, y))
                continue;
            t2 = wu_type(wu_wc(sim), x, y);
            if (t2 == 424 || t2 == 445)
                return pp_unimp(sim, 784, "HitWire junction/pixel box");
            if (wu_type(wu_wc(sim), num2, num3) == 424
                || wu_type(wu_wc(sim), num2, num3) == 445)
                return pp_unimp(sim, 781, "HitWire neighbor junction");
            (void)num;
            b = 3;
            if (!pp_wire_bit(wu_wc(sim), num2, num3, wire_type))
                continue;
            point2.x = (int16_t)num2;
            point2.y = (int16_t)num3;
            idx = map_find(&s_to_process, point2.x, point2.y);
            if (idx >= 0) {
                uint8_t value = (uint8_t)(s_to_process.val[idx] - 1);
                if (value == 0)
                    map_remove_at(&s_to_process, idx);
                else
                    s_to_process.val[idx] = value;
                continue;
            }
            if (deq_push_back(next, point2.x, point2.y) != 0)
                return pp_unimp(sim, 844, "HitWire next overflow");
            if (deq_push_back(&s_wire_dir, (int16_t)jd, 0) != 0)
                return pp_unimp(sim, 845, "HitWire dir overflow");
            if (b > 0 && map_add(&s_to_process, point2.x, point2.y, b) != 0)
                return pp_unimp(sim, 847, "HitWire _toProcess Add neighbor");
        }
    }
    map_clear(&s_wire_skip);
    map_clear(&s_to_process);
    return TR_TICK_OK;
}

static int pp_logic_gate_pass(tr_tick_sim_t *sim)
{
    /* Wiring.LogicGatePass Wiring.cs:585. */
    if (sim->world.wiring_gates_current != 0)
        return pp_unimp(sim, 587, "LogicGatePass GatesCurrent n=%d",
                        sim->world.wiring_gates_current);
    if (sim->world.wiring_lamps_to_check != 0)
        return pp_unimp(sim, 591, "LogicGatePass LampsToCheck n=%d",
                        sim->world.wiring_lamps_to_check);
    if (sim->world.wiring_gates_next != 0)
        return pp_unimp(sim, 597, "LogicGatePass GatesNext n=%d",
                        sim->world.wiring_gates_next);
    if (sim->world.wiring_block_player_teleportation_for_one_iteration)
        sim->world.wiring_block_player_teleportation_for_one_iteration = 0;
    return TR_TICK_OK;
}

static int pp_trip_wire(tr_tick_sim_t *sim, int32_t left, int32_t top,
                        int32_t width, int32_t height)
{
    /* Wiring.TripWire Wiring.cs:454. */
    int color;
    int rc;
    int32_t i;
    int32_t j;
    int32_t nsave = 0;

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    sim->world.wiring_running = 1;
    deq_clear(&s_wire_list);
    deq_clear(&s_wire_dir);
    for (i = 0; i < 8; i++) {
        s_teleport_save[i].x = -1.f;
        s_teleport_save[i].y = -1.f;
    }
    for (color = 1; color <= 4; color++) {
        deq_clear(&s_wire_list);
        for (i = left; i < left + width; i++) {
            for (j = top; j < top + height; j++) {
                if (pp_wire_bit(wu_wc(sim), i, j, color)) {
                    if (deq_push_back(&s_wire_list, (int16_t)i, (int16_t)j) != 0)
                        return pp_unimp(sim, 473, "TripWire seed overflow");
                }
            }
        }
        sim->world.wiring_teleport[0].x = -1.f;
        sim->world.wiring_teleport[0].y = -1.f;
        sim->world.wiring_teleport[1].x = -1.f;
        sim->world.wiring_teleport[1].y = -1.f;
        if (s_wire_list.n > 0) {
            sim->world.wiring_num_in_pump = 0;
            sim->world.wiring_num_out_pump = 0;
            rc = pp_hit_wire(sim, color);
            if (rc != TR_TICK_OK)
                return rc;
            if (sim->world.wiring_num_in_pump > 0
                && sim->world.wiring_num_out_pump > 0)
                return pp_unimp(sim, 485, "XferWater");
        }
        s_teleport_save[nsave++] = sim->world.wiring_teleport[0];
        s_teleport_save[nsave++] = sim->world.wiring_teleport[1];
    }
    sim->world.wiring_running = 0;
    for (i = 0; i < 8; i += 2) {
        sim->world.wiring_teleport[0] = s_teleport_save[i];
        sim->world.wiring_teleport[1] = s_teleport_save[i + 1];
        if (sim->world.wiring_teleport[0].x >= 0.f
            && sim->world.wiring_teleport[1].x >= 0.f)
            return pp_unimp(sim, 565, "Teleport");
    }
    /* PixelBoxPass: empty triggers is a no-op Clear. Wiring.cs:572. */
    rc = pp_logic_gate_pass(sim);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_wiring_hit_switch(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    /* Wiring.HitSwitch Wiring.cs:220. */
    tr_world_t *w;
    uint16_t type;

    if (!sim)
        return TR_TICK_ERR_ARG;
    w = wu_w(sim);
    if (!wu_in_array(w, i, j))
        return TR_TICK_OK;
    type = wu_type(w, i, j);
    /* TileLoader.HitSwitch: vanilla returns true. */
    if (type == 135 || type == 314 || type == 423 || type == 428
        || type == 442 || type == 476) {
        /* SoundEngine.PlaySound skipped: dedServ. Wiring.cs:229. */
        return pp_trip_wire(sim, i, j, 1, 1);
    }
    if (type == 440)
        return pp_unimp(sim, 232, "HitSwitch gem lock 440");
    if (type == 136) {
        if (wu_frame_y(w, i, j) == 0)
            wu_set_frame_y(w, i, j, 18);
        else
            wu_set_frame_y(w, i, j, 0);
        /* SoundEngine.PlaySound skipped: dedServ. Wiring.cs:242. */
        return pp_trip_wire(sim, i, j, 1, 1);
    }
    if (type == 443)
        return pp_unimp(sim, 246, "HitSwitch GeyserTrap");
    if (type == 144)
        return pp_unimp(sim, 248, "HitSwitch timer 144 (wiring-mech)");
    if (type == 441 || type == 468)
        return pp_unimp(sim, 260, "HitSwitch chest %u", (unsigned)type);
    if (type == 467)
        return pp_unimp(sim, 272, "HitSwitch 467");
    if (type != 132 && type != 411)
        return TR_TICK_OK;
    return pp_unimp(sim, 287, "HitSwitch lever/detonator %u", (unsigned)type);
}

static int float_intersect(float r1x, float r1y, float r1w, float r1h,
                           float r2x, float r2y, float r2w, float r2h)
{
    /* Utils.FloatIntersect. */
    return r1x < r2x + r2w && r1x + r1w > r2x && r1y < r2y + r2h
        && r1y + r1h > r2y;
}

static int pp_switch_tiles(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                           int32_t width, int32_t height,
                           tr_tick_vec2_t old_pos, int32_t obj_type)
{
    /* Collision.SwitchTiles Collision.cs:2250. */
    const tr_world_t *w = wu_wc(sim);
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;
    int rc;

    num = tr_f32_to_i32(pos.x / 16.0f) - 1;
    num2 = tr_f32_to_i32((pos.x + fw) / 16.0f) + 2;
    num3 = tr_f32_to_i32(pos.y / 16.0f) - 1;
    num4 = tr_f32_to_i32((pos.y + fh) / 16.0f) + 2;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            int32_t type;
            int32_t plate;
            float vx;
            float vy;
            int flag;
            int32_t num5;
            int flag2;

            if (!wu_in_array(w, i, j))
                continue;
            type = (int32_t)wu_type(w, i, j);
            /* TileLoader.SwitchTiles: vanilla returns false. Collision.cs:2275. */
            plate = tr_tile_sets_pressure_plate(type);
            if (!wu_active(w, i, j)
                || ((plate == -1 || plate == -3) && type != 210 && type != 443))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16 + 12);
            flag = 0;
            if (plate == -4) {
                if (obj_type == 4) {
                    float r1x = 0.0f;
                    float r1y = 0.0f;
                    float r1w = 0.0f;
                    float r1h = 0.0f;
                    int32_t fx = wu_frame_x(w, i, j) / 22;

                    switch (fx) {
                    case 0:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16 + 16 - 10);
                        r1w = 16.0f;
                        r1h = 10.0f;
                        break;
                    case 1:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16);
                        r1w = 16.0f;
                        r1h = 10.0f;
                        break;
                    case 2:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16);
                        r1w = 10.0f;
                        r1h = 16.0f;
                        break;
                    case 3:
                        r1x = (float)(i * 16 + 16 - 10);
                        r1y = (float)(j * 16);
                        r1w = 10.0f;
                        r1h = 16.0f;
                        break;
                    default:
                        break;
                    }
                    if (float_intersect(r1x, r1y, r1w, r1h, pos.x, pos.y, fw, fh)
                        && !float_intersect(r1x, r1y, r1w, r1h,
                                            old_pos.x, old_pos.y, fw, fh)) {
                        rc = tr_wiring_hit_switch(sim, i, j);
                        if (rc != TR_TICK_OK)
                            return rc;
                        /* NetMessage.SendData 59: netMode 0 no-op. */
                        return TR_TICK_OK;
                    }
                }
                flag = 1;
            }
            if (flag || !(pos.x + fw > vx) || !(pos.x < vx + 16.0f)
                || !(pos.y + fh > vy)
                || !((double)pos.y < (double)vy + 4.01))
                continue;
            if (type == 210)
                return pp_unimp_col(sim, 2333, "WorldGen.ExplodeMine");
            if (old_pos.x + fw > vx && old_pos.x < vx + 16.0f
                && old_pos.y + fh > vy
                && (double)old_pos.y < (double)vy + 16.01)
                continue;
            if (type == 443) {
                if (obj_type == 1) {
                    rc = tr_wiring_hit_switch(sim, i, j);
                    if (rc != TR_TICK_OK)
                        return rc;
                    /* NetMessage.SendData 59: netMode 0 no-op. */
                }
                continue;
            }
            num5 = wu_frame_y(w, i, j) / 18;
            if (plate >= 0)
                num5 = plate;
            flag2 = 1;
            if ((num5 == 4 || num5 == 2 || num5 == 3 || num5 == 6
                 || num5 == 7)
                && obj_type != 1)
                flag2 = 0;
            if (num5 == 5 && (obj_type == 1 || obj_type == 4))
                flag2 = 0;
            if (!flag2)
                continue;
            rc = tr_wiring_hit_switch(sim, i, j);
            if (rc != TR_TICK_OK)
                return rc;
            /* NetMessage.SendData 59: netMode 0 no-op. Collision.cs:2361. */
            if (num5 == 7)
                return pp_unimp_col(sim, 2363, "WorldGen.KillTile style 7");
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

int tr_player_switch_tiles(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player",
                                (int)slot);
    p = &sim->players[slot];
    if (!p->active)
        return TR_TICK_OK;
    /* Player.cs:23460. Isolated because phase player aborts in UpdateBiomes. */
    if (p->who_am_i == sim->world.my_player && !p->shimmering)
        return pp_switch_tiles(sim, p->position, p->width, p->height,
                               p->old_position, 1);
    return TR_TICK_OK;
}

int tr_tick_player_switch_tiles(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_switch_tiles(sim, slot);
}
