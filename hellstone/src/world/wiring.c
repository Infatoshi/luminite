/* Exact port of Wiring.UpdateMech / TripWire / HitWire for reached tiles.
 * Oracle: Wiring.cs. Unreached tile families stay UNIMPLEMENTED. */

#include "world_update_priv.h"

#include "terraria/collision_query.h"
#include "terraria/item/item.h"
#include "terraria/npc/npc.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/npc/combat.h"
#include "terraria/world/door.h"
#include "terraria/world/wiring.h"

#include <math.h>

enum {
    TR_WR_CAP = 4096,
    TR_WR_MECH_MAX = 1000,
    TR_WR_PUMP_MAX = 20
};

typedef struct {
    int16_t x;
    int16_t y;
} wr_pt_t;

typedef struct {
    wr_pt_t pts[TR_WR_CAP];
    int32_t head;
    int32_t n;
} wr_deq_t;

typedef struct {
    wr_pt_t pts[TR_WR_CAP];
    uint8_t val[TR_WR_CAP];
    int32_t n;
} wr_map_t;

/* Per HitWire scratch (see tr_wiring_reset_process_state): per thread, so
 * threads stepping different sims never share it. */
static _Thread_local wr_deq_t s_wire_list;
static _Thread_local wr_deq_t s_wire_dir;
static _Thread_local wr_map_t s_wire_skip;
static _Thread_local wr_map_t s_to_process;
static _Thread_local wr_map_t s_pixel;
static _Thread_local tr_tick_vec2_t s_teleport_save[8];

static int wr_unimp(tr_tick_sim_t *sim, int line, const char *fmt, ...)
{
    char buf[480];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Wiring.cs:%d %s", line, buf);
}

#define WR_UNIMP wr_unimp

static int wr_enqueue_lamp(tr_tick_sim_t *sim, int32_t x, int32_t y);

static int wr_trip_wire(tr_tick_sim_t *sim, int32_t left, int32_t top,
                        int32_t width, int32_t height);

static void deq_clear(wr_deq_t *d)
{
    d->head = 0;
    d->n = 0;
}

static int deq_push_back(wr_deq_t *d, int16_t x, int16_t y)
{
    int32_t i;
    if (d->n >= TR_WR_CAP)
        return -1;
    i = (d->head + d->n) % TR_WR_CAP;
    d->pts[i].x = x;
    d->pts[i].y = y;
    d->n++;
    return 0;
}

static int deq_pop_front(wr_deq_t *d, wr_pt_t *out)
{
    if (d->n <= 0)
        return -1;
    *out = d->pts[d->head];
    d->head = (d->head + 1) % TR_WR_CAP;
    d->n--;
    return 0;
}

static void map_clear(wr_map_t *m)
{
    m->n = 0;
}

static int map_find(const wr_map_t *m, int16_t x, int16_t y)
{
    int32_t i;
    for (i = 0; i < m->n; i++) {
        if (m->pts[i].x == x && m->pts[i].y == y)
            return i;
    }
    return -1;
}

static int map_contains(const wr_map_t *m, int16_t x, int16_t y)
{
    return map_find(m, x, y) >= 0;
}

static int map_add(wr_map_t *m, int16_t x, int16_t y, uint8_t v)
{
    if (map_find(m, x, y) >= 0)
        return -1;
    if (m->n >= TR_WR_CAP)
        return -1;
    m->pts[m->n].x = x;
    m->pts[m->n].y = y;
    m->val[m->n] = v;
    m->n++;
    return 0;
}

static void map_remove_at(wr_map_t *m, int32_t i)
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

static int wr_in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                       int32_t fluff)
{
    if (x < fluff || y < fluff)
        return 0;
    if (x >= sim->world.max_tiles_x - fluff)
        return 0;
    if (y >= sim->world.max_tiles_y - fluff)
        return 0;
    return 1;
}

static int wr_wire_bit(const tr_world_t *w, int32_t x, int32_t y, int color)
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

static void wr_set_current_user(tr_tick_sim_t *sim)
{
    /* Wiring.SetCurrentUser Wiring.cs:49. Default plr = -1. */
    int32_t plr = 255;
    if (sim->world.net_mode == 0)
        plr = sim->world.my_player;
    sim->world.wiring_current_user = plr;
}

static int wr_check_mech(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t time)
{
    /* Wiring.CheckMech Wiring.cs:386. */
    int32_t k;
    int32_t n = sim->world.wiring_num_mechs;
    if (n < 0)
        n = 0;
    if (n > TR_WR_MECH_MAX)
        n = TR_WR_MECH_MAX;
    for (k = 0; k < n; k++) {
        if (sim->world.wiring_mech_x[k] == i && sim->world.wiring_mech_y[k] == j)
            return 0;
    }
    if (n < 999) {
        sim->world.wiring_mech_x[n] = i;
        sim->world.wiring_mech_y[n] = j;
        sim->world.wiring_mech_time[n] = time;
        sim->world.wiring_num_mechs = n + 1;
        return 1;
    }
    return 0;
}

static int wr_skip_wire(int32_t x, int32_t y)
{
    /* Wiring.SkipWire Wiring.cs:89. */
    int32_t i = map_find(&s_wire_skip, (int16_t)x, (int16_t)y);
    if (i >= 0) {
        s_wire_skip.val[i] = 1;
        return 0;
    }
    return map_add(&s_wire_skip, (int16_t)x, (int16_t)y, 1);
}

static int wr_actuate_forced(tr_tick_sim_t *sim, int32_t i, int32_t j);

/* Wiring.Actuate Wiring.cs 325-337 */
int tr_wiring_actuate(tr_tick_sim_t *sim, int32_t i, int32_t j, int *ok)
{
    const tr_world_t *w = wu_wc(sim);
    int rc;

    *ok = 0;
    if (!wu_in_array(w, i, j)
        || (w->state[wu_id(w, i, j)].bits & TR_STATE_ACTUATOR) == 0)
        return TR_TICK_OK;
    rc = wr_actuate_forced(sim, i, j);
    if (rc != TR_TICK_OK)
        return rc;
    *ok = 1;
    return TR_TICK_OK;
}

int tr_wiring_skip_wire(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Wiring.SkipWire for WorldGen.OpenDoor/CloseDoor while Wiring.running. */
    if (wr_skip_wire(x, y) != 0)
        return WR_UNIMP(sim, 89, "SkipWire overflow at %d,%d", x, y);
    return TR_TICK_OK;
}

static int wr_trip_wire(tr_tick_sim_t *sim, int32_t left, int32_t top,
                        int32_t width, int32_t height);

/* Wiring.GeyserTrap Wiring.cs 2521-2546: projectile 654. */
static int wr_geyser_trap(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = wu_w(sim);
    if (wu_type(w, i, j) != 443)
        return TR_TICK_OK;
    int32_t num = wu_frame_x(w, i, j) / 36;
    int32_t num2 = i - (wu_frame_x(w, i, j) - num * 36) / 18;
    int32_t slot = -1;
    float zx, zy, vy;
    if (!wr_check_mech(sim, num2, j, 200))
        return TR_TICK_OK;
    if (num < 2) {
        zx = (float)(num2 + 1) * 16.0f;
        zy = (float)j * 16.0f;
        vy = -8.0f;
    } else {
        zx = (float)(num2 + 1) * 16.0f;
        zy = (float)(j + 1) * 16.0f;
        vy = 8.0f;
    }
    return tr_projectile_new(sim, (float)(int32_t)zx, (float)(int32_t)zy, 0.0f, vy,
                             654, 20, 2.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
}

static int wr_hit_switch(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    /* Wiring.HitSwitch Wiring.cs:220. Pressure plates 135/136 trip;
     * timer 144 is the UpdateMech arm. Projectile SwitchTiles calls the
     * public wrapper. */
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
        return wr_trip_wire(sim, i, j, 1, 1);
    }
    if (type == 440)
        /* Gem lock. Wiring.cs 232-235 (PlaySound is presentation). */
        return wr_trip_wire(sim, i, j, 3, 3);
    if (type == 136) {
        if (wu_frame_y(w, i, j) == 0)
            wu_set_frame_y(w, i, j, 18);
        else
            wu_set_frame_y(w, i, j, 0);
        /* SoundEngine.PlaySound skipped: dedServ. Wiring.cs:242. */
        return wr_trip_wire(sim, i, j, 1, 1);
    }
    if (type == 443)
        return wr_geyser_trap(sim, i, j); /* Wiring.cs 245-246 */
    if (type == 144) {
        if (wu_frame_y(w, i, j) == 0) {
            wu_set_frame_y(w, i, j, 18);
            if (sim->world.net_mode != 1)
                wr_check_mech(sim, i, j, 18000);
        } else {
            wu_set_frame_y(w, i, j, 0);
        }
        /* SoundEngine.PlaySound skipped: dedServ. Wiring.cs:258. */
        return TR_TICK_OK;
    }
    if (type == 441 || type == 468 || type == 467) {
        /* Trapped chests. Wiring.cs 259-285: 467 only for frameX / 36 == 4
         * (the trapped style); TripWire 2x2 from the chest origin. */
        int32_t n = wu_frame_x(w, i, j) / 18 * -1;
        int32_t n2 = wu_frame_y(w, i, j) / 18 * -1;
        if (type == 467 && wu_frame_x(w, i, j) / 36 != 4)
            return TR_TICK_OK;
        n %= 4;
        if (n < -1)
            n += 2;
        n += i;
        n2 += j;
        return wr_trip_wire(sim, n, n2, 2, 2);
    }
    if (type != 132 && type != 411)
        return TR_TICK_OK;
    {
        /* Lever 132 and detonator 411 (2x2). Wiring.cs:287-314; the
         * detonator arms CheckMech(60), reset in UpdateMech. */
        int16_t num5 = 36;
        int32_t num6 = wu_frame_x(w, i, j) / 18 * -1;
        int32_t num7 = wu_frame_y(w, i, j) / 18 * -1;
        int32_t k;
        int32_t l;
        int rc;

        num6 %= 4;
        if (num6 < -1) {
            num6 += 2;
            num5 = -36;
        }
        num6 += i;
        num7 += j;
        if (!wu_in_array(w, num6, num7) || !wu_in_array(w, num6 + 1, num7 + 1))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "HitSwitch lever outside the world Wiring.cs:303");
        if (sim->world.net_mode != 1 && wu_type(w, num6, num7) == 411)
            wr_check_mech(sim, num6, num7, 60);
        for (k = num6; k < num6 + 2; k++) {
            for (l = num7; l < num7 + 2; l++) {
                uint16_t t = wu_type(w, k, l);
                if (t == 132 || t == 411)
                    wu_set_frame_x(w, k, l, (int16_t)(wu_frame_x(w, k, l) + num5));
            }
        }
        rc = tr_tick_tile_frame(sim, num6, num7);
        if (rc != TR_TICK_OK)
            return rc;
        /* SoundEngine.PlaySound(28) skipped: dedServ. Wiring.cs:312. */
        return wr_trip_wire(sim, num6, num7, 2, 2);
    }
}

int tr_wiring_hit_switch(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    if (!sim)
        return TR_TICK_ERR_ARG;
    return wr_hit_switch(sim, i, j);
}

static void wr_toggle_torch(tr_world_t *w, int32_t i, int32_t j)
{
    /* Wiring.ToggleTorch Wiring.cs:2386. forcedStateWhereTrueIsOn is null. */
    int32_t fx = wu_frame_x(w, i, j);
    if (fx < 66)
        wu_set_frame_x(w, i, j, (int16_t)(fx + 66));
    else
        wu_set_frame_x(w, i, j, (int16_t)(fx - 66));
}

static int wr_open_door_id(const tr_world_t *w, int32_t i, int32_t j)
{
    /* TileLoader.OpenDoorID TileLoader.cs:399. Vanilla closed door 10. */
    int32_t fy;
    int32_t fx;
    if (wu_type(w, i, j) != 10)
        return -1;
    fy = wu_frame_y(w, i, j);
    fx = wu_frame_x(w, i, j);
    if (fy < 594 || fy > 646 || fx >= 54)
        return 11;
    return -1;
}

static int wr_close_door_id(const tr_world_t *w, int32_t i, int32_t j)
{
    /* TileLoader.CloseDoorID TileLoader.cs:414. */
    if (wu_type(w, i, j) == 11)
        return 10;
    return -1;
}

static int wr_open_door_blocked(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.OpenDoor WorldGen.cs:27270. Active neighbor that is not cut. */
    const tr_world_t *w = wu_wc(sim);
    uint16_t t;
    if (!wu_in_array(w, x, y) || !wu_active(w, x, y))
        return 0;
    t = wu_type(w, x, y);
    if (wu_cut(sim, t))
        return 2;
    if (t == 3 || t == 24 || t == 52 || t == 61 || t == 62 || t == 69
        || t == 655 || t == 71 || t == 73 || t == 74 || t == 110 || t == 113
        || t == 115 || t == 165)
        return 2;
    return 1;
}

static int wr_open_door(tr_tick_sim_t *sim, int32_t i, int32_t j,
                        int32_t direction)
{
    /* WorldGen.OpenDoor WorldGen.cs:27207. */
    tr_world_t *w = wu_w(sim);
    int32_t num2 = 0;
    int32_t num3;
    int32_t num4 = 0;
    int32_t num;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t k;
    int32_t l;
    int32_t m;
    int blocked;
    uint16_t open_id;

    if (wr_open_door_id(w, i, j) < 0)
        return 0;
    num3 = wu_frame_y(w, i, j);
    while (num3 >= 54) {
        num3 -= 54;
        num4++;
    }
    if (wu_frame_x(w, i, j) >= 54) {
        int32_t num5 = wu_frame_x(w, i, j) / 54;
        num4 += 36 * num5;
        num2 += 72 * num5;
    }
    num = j - num3 / 18;
    num6 = i;
    if (direction == -1) {
        num6 = i - 1;
        num2 += 36;
        num7 = i - 1;
    } else {
        num6 = i;
        num7 = i + 1;
    }
    for (k = num; k < num + 3; k++) {
        blocked = wr_open_door_blocked(sim, num7, k);
        if (blocked == 1)
            return 0;
        if (blocked == 2)
            return WR_UNIMP(sim, 27274, "OpenDoor KillTile at %d,%d",
                            num7, k);
    }
    if (sim->world.net_mode != 1 && sim->world.wiring_running) {
        if (wr_skip_wire(num6, num) != 0
            || wr_skip_wire(num6, num + 1) != 0
            || wr_skip_wire(num6, num + 2) != 0
            || wr_skip_wire(num6 + 1, num) != 0
            || wr_skip_wire(num6 + 1, num + 1) != 0
            || wr_skip_wire(num6 + 1, num + 2) != 0)
            return WR_UNIMP(sim, 27278, "OpenDoor SkipWire overflow");
    }
    num8 = num4 % 36 * 54;
    open_id = 11;
    /* SoundEngine skipped. UseBlockColors from the original column. */
    wu_set_active(w, num6, num, 1);
    wu_set_type(w, num6, num, open_id);
    wu_set_frame_y(w, num6, num, (int16_t)num8);
    wu_set_frame_x(w, num6, num, (int16_t)num2);
    wu_copy_paint(w, num6, num, i, num);
    wu_set_active(w, num6 + 1, num, 1);
    wu_set_type(w, num6 + 1, num, open_id);
    wu_set_frame_y(w, num6 + 1, num, (int16_t)num8);
    wu_set_frame_x(w, num6 + 1, num, (int16_t)(num2 + 18));
    wu_copy_paint(w, num6 + 1, num, i, num);
    wu_set_active(w, num6, num + 1, 1);
    wu_set_type(w, num6, num + 1, open_id);
    wu_set_frame_y(w, num6, num + 1, (int16_t)(num8 + 18));
    wu_set_frame_x(w, num6, num + 1, (int16_t)num2);
    wu_copy_paint(w, num6, num + 1, i, num + 1);
    wu_set_active(w, num6 + 1, num + 1, 1);
    wu_set_type(w, num6 + 1, num + 1, open_id);
    wu_set_frame_y(w, num6 + 1, num + 1, (int16_t)(num8 + 18));
    wu_set_frame_x(w, num6 + 1, num + 1, (int16_t)(num2 + 18));
    wu_copy_paint(w, num6 + 1, num + 1, i, num + 1);
    wu_set_active(w, num6, num + 2, 1);
    wu_set_type(w, num6, num + 2, open_id);
    wu_set_frame_y(w, num6, num + 2, (int16_t)(num8 + 36));
    wu_set_frame_x(w, num6, num + 2, (int16_t)num2);
    wu_copy_paint(w, num6, num + 2, i, num + 2);
    wu_set_active(w, num6 + 1, num + 2, 1);
    wu_set_type(w, num6 + 1, num + 2, open_id);
    wu_set_frame_y(w, num6 + 1, num + 2, (int16_t)(num8 + 36));
    wu_set_frame_x(w, num6 + 1, num + 2, (int16_t)(num2 + 18));
    wu_copy_paint(w, num6 + 1, num + 2, i, num + 2);
    for (l = num6 - 1; l <= num6 + 2; l++) {
        for (m = num - 1; m <= num + 2; m++) {
            int rc = tr_tick_tile_frame_ex(sim, l, m, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return 1;
}

/* WorldGen.CanKillTile(i, j) WorldGen.cs:45093, for Wiring.DeActive. Only
 * the clauses a plain block takes are ported; the rest fail closed. */
static int wr_can_kill_tile(tr_tick_sim_t *sim, int32_t i, int32_t j, int *ok)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t type;

    *ok = 0;
    if (!wu_in_array(w, i, j) || !wu_active(w, i, j))
        return TR_TICK_OK;
    type = (int32_t)wu_type(w, i, j);
    if (j >= 1 && wu_active(w, i, j - 1)) {
        int32_t t2 = (int32_t)wu_type(w, i, j - 1);
        if (tr_tile_sets_is_atree_trunk(t2) || t2 == 323 || t2 == 80)
            return WR_UNIMP(sim, 45111, "CanKillTile under tree/cactus %d", (int)t2);
        if ((t2 == 21 || t2 == 26 || t2 == 72 || t2 == 77 || t2 == 88 || t2 == 467
             || t2 == 488 || tr_tile_sets_basic_dresser(t2) || tr_tile_sets_basic_chest(t2))
            && type != t2)
            return TR_TICK_OK;
    }
    if (tr_tile_sets_boulders(type) || type == 10 || type == 235
        || tr_tile_sets_basic_chest(type) || tr_tile_sets_basic_dresser(type))
        return WR_UNIMP(sim, 45150, "CanKillTile type %d", (int)type);
    *ok = 1;
    return TR_TICK_OK;
}

static int wr_actuate_forced(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    /* Wiring.ActuateForced Wiring.cs:339.
     * Wiring.ReActive Wiring.cs 2629-2635
     * Wiring.DeActive Wiring.cs 2611-2627 */
    tr_world_t *w = wu_w(sim);
    uint32_t *bits = &w->state[wu_id(w, i, j)].bits;
    uint16_t type;
    int flag;
    int rc;

    if ((*bits & TR_STATE_ACTUATED) != 0) {
        *bits &= ~TR_STATE_ACTUATED;
        tr_tick_dirty_xy(i, j);
        return tr_tick_square_tile_frame_reset(sim, i, j, 0);
    }
    if (!wu_active(w, i, j))
        return TR_TICK_OK;
    type = wu_type(w, i, j);
    if (type == 226 && (double)j > sim->world.world_surface && !sim->world.npc_downed_plant_boss)
        return TR_TICK_OK;
    flag = wu_solid(sim, type) && !tr_tile_sets_not_really_solid((int32_t)type);
    if (type == 314 || (type >= 386 && type <= 389) || type == 476)
        flag = 0;
    if (!flag)
        return TR_TICK_OK;
    if (wu_active(w, i, j - 1)) {
        uint16_t t2 = wu_type(w, i, j - 1);
        int ok = 0;
        if (tr_tile_sets_basic_chest((int32_t)t2) || t2 == 26 || t2 == 77 || t2 == 88
            || t2 == 470 || t2 == 475 || t2 == 237 || t2 == 597)
            return TR_TICK_OK;
        rc = wr_can_kill_tile(sim, i, j, &ok);
        if (rc != TR_TICK_OK)
            return rc;
        if (!ok)
            return TR_TICK_OK;
    }
    *bits |= TR_STATE_ACTUATED;
    tr_tick_dirty_xy(i, j);
    return tr_tick_square_tile_frame_reset(sim, i, j, 0);
}

/* Count of active projectiles of TYPE near (i, j) as Wiring.cs 1547-1551
 * scores them (note j * 18, as in C#). */
static int32_t wr_trap_score(const tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    int32_t s = 200;
    int32_t k;
    for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
        const tr_tick_projectile_t *pr = &sim->projectiles[k];
        float dx;
        float dy;
        float d;
        if (!pr->active || pr->type != type)
            continue;
        dx = (float)(i * 16 + 8) - (pr->position.x + (float)(pr->width / 2));
        dy = (float)(j * 18 + 8) - (pr->position.y + (float)(pr->height / 2));
        d = sqrtf(dx * dx + dy * dy);
        s -= d < 50.f ? 50 : d < 100.f ? 15 : d < 200.f ? 10 : d < 300.f ? 8 : d < 400.f ? 6
             : d < 500.f ? 5 : d < 700.f ? 4 : d < 900.f ? 3 : d < 1200.f ? 2 : 1;
    }
    return s;
}

static void wr_trap_dir(int32_t fx, int32_t *dx, int32_t *dy)
{
    switch (fx / 18) {
    case 0:
    case 1: *dx = 0; *dy = 1; break;
    case 2: *dx = 0; *dy = -1; break;
    case 3: *dx = -1; *dy = 0; break;
    case 4: *dx = 1; *dy = 0; break;
    default: *dx = 0; *dy = 0; break;
    }
}

static int wr_dart_trap(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    /* Wiring.HitWireSingle type 137, Wiring.cs:1497-1700: dart (0), super
     * dart (1), flame (2), spiky ball (3), spear (4), venom dart (5) and
     * the legacy negative-style traps. */
    const tr_world_t *w = wu_wc(sim);
    int32_t num138 = wu_frame_y(w, i, j) / 18;
    int32_t fx = wu_frame_x(w, i, j);
    float vx = 0.0f;
    float vy = 0.0f;
    float sx = 0.0f;
    float sy = 0.0f;
    int32_t type = 0;
    int32_t dmg = 0;
    int32_t slot = -1;
    int32_t dx;
    int32_t dy;
    int rc;

    switch (num138) {
    case 0:
    case 1:
    case 2:
    case 5:
        if (wr_check_mech(sim, i, j, 200)) {
            int32_t num147 = fx == 0 ? -1 : (fx == 18 ? 1 : 0);
            int32_t num148 = fx >= 36 ? (fx >= 72 ? 1 : -1) : 0;
            float spd = 3.0f;
            vx = (float)(i * 16 + 8 + 10 * num147);
            vy = (float)(j * 16 + 8 + 10 * num148);
            if (num138 == 0) { type = 98; dmg = 20; spd = 12.0f; }
            if (num138 == 1) { type = 184; dmg = 40; spd = 12.0f; }
            if (num138 == 2) { type = 187; dmg = 40; spd = 5.0f; }
            if (num138 == 5) { type = 980; dmg = 30; spd = 12.0f; }
            sx = (float)num147 * spd;
            sy = (float)num148 * spd;
        }
        break;
    case 3:
        /* C# scores projectiles of type num139 while it is still 0. */
        if (wr_check_mech(sim, i, j, 300) && wr_trap_score(sim, i, j, 0) > 0) {
            type = 185;
            dmg = 40;
            wr_trap_dir(fx, &dx, &dy);
            sx = (float)(4 * dx) + (float)wu_main_range(sim, -20 + (dx == 1 ? 20 : 0),
                                                         21 - (dx == -1 ? 20 : 0), 1589u) * 0.05f;
            sy = (float)(4 * dy) + (float)wu_main_range(sim, -20 + (dy == 1 ? 20 : 0),
                                                         21 - (dy == -1 ? 20 : 0), 1590u) * 0.05f;
            vx = (float)(i * 16 + 8 + 14 * dx);
            vy = (float)(j * 16 + 8 + 14 * dy);
        }
        break;
    case 4:
        if (wr_check_mech(sim, i, j, 90)) {
            wr_trap_dir(fx, &dx, &dy);
            sx = (float)(8 * dx);
            sy = (float)(8 * dy);
            dmg = 60;
            type = 186;
            vx = (float)(i * 16 + 8 + 18 * dx);
            vy = (float)(j * 16 + 8 + 18 * dy);
        }
        break;
    default:
        break;
    }
    switch (num138) {
    case -10:
    case -9:
    case -8:
        if (wr_check_mech(sim, i, j, 200)) {
            int32_t d = fx != 0 ? 1 : -1;
            sx = (float)((num138 == -8 ? 5 : 12) * d);
            dmg = num138 == -10 ? 20 : 40;
            type = num138 == -10 ? 98 : num138 == -9 ? 184 : 187;
            vx = (float)(i * 16 + 8 + 10 * d);
            vy = (float)(j * 16 + 7) + 2.0f;
        }
        break;
    case -7:
        if (wr_check_mech(sim, i, j, 300)) {
            type = 185;
            if (wr_trap_score(sim, i, j, 185) > 0) {
                sx = (float)wu_main_range(sim, -20, 21, 1661u) * 0.05f;
                sy = 4.0f + (float)wu_main_range(sim, 0, 21, 1662u) * 0.05f;
                dmg = 40;
                vx = (float)(i * 16 + 8);
                vy = (float)(j * 16 + 16) + 6.0f;
                rc = tr_projectile_new(sim, (float)(int32_t)vx, (float)(int32_t)vy, sx, sy, type,
                                       dmg, 2.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        break;
    case -6:
        if (wr_check_mech(sim, i, j, 90)) {
            sx = 0.0f;
            sy = 8.0f;
            dmg = 60;
            type = 186;
            vx = (float)(i * 16 + 8);
            vy = (float)(j * 16 + 16) + 10.0f;
        }
        break;
    default:
        break;
    }
    if (type != 0)
        return tr_projectile_new(sim, (float)(int32_t)vx, (float)(int32_t)vy, sx, sy, type, dmg,
                                 2.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    return TR_TICK_OK;
}


/* SkipWire for a toggled piece; overflow fails closed. */
static int wr_skip(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (wr_skip_wire(x, y) != 0)
        return WR_UNIMP(sim, 89, "SkipWire overflow at %d,%d", x, y);
    return TR_TICK_OK;
}

/* Main.tile[x, y].frameX/Y += d over a w x h block at (x0, y0), each
 * piece SkipWire'd first when skip is set (the toggles below). */
static int wr_shift_block(tr_tick_sim_t *sim, int32_t x0, int32_t y0, int32_t bw,
                          int32_t bh, int axis_y, int32_t d, int skip)
{
    tr_world_t *w = wu_w(sim);
    int32_t x;
    int32_t y;
    for (x = x0; x < x0 + bw; x++) {
        for (y = y0; y < y0 + bh; y++) {
            if (!wu_in_array(w, x, y))
                return WR_UNIMP(sim, 2296, "toggle piece %d,%d off the map", x, y);
            if (skip && wr_skip(sim, x, y) != TR_TICK_OK)
                return TR_TICK_ERR_UNIMPLEMENTED;
            if (axis_y)
                wu_set_frame_y(w, x, y, (int16_t)(wu_frame_y(w, x, y) + d));
            else
                wu_set_frame_x(w, x, y, (int16_t)(wu_frame_x(w, x, y) + d));
        }
    }
    return TR_TICK_OK;
}

/* The light and furniture toggles of HitWireSingle, with
 * forcedStateWhereTrueIsOn = null and doSkipWires = true (Wiring.cs 2296-2552).
 * Returns 1 when TYPE is not one of them. */
static int wr_toggle(tr_tick_sim_t *sim, int32_t i, int32_t j, uint16_t type)
{
    tr_world_t *w = wu_w(sim);
    int32_t fx = wu_frame_x(w, i, j);
    int32_t fy = wu_frame_y(w, i, j);
    int32_t x0;
    int32_t y0;
    int32_t d;

    switch (type) {
    case 405:
    case 215:
        /* ToggleFirePlace Wiring.cs:2517 (frameX by 54) and ToggleCampFire
         * Wiring.cs:2493 (frameY by 36), both 3x2. */
        x0 = i - fx % 54 / 18;
        y0 = j - fy % 36 / 18;
        if (!wu_in_array(w, x0, y0))
            return WR_UNIMP(sim, 2469, "fire toggle origin off the map");
        if (type == 405) {
            d = wu_frame_x(w, x0, y0) >= 54 ? -54 : 54;
            return wr_shift_block(sim, x0, y0, 3, 2, 0, d, 1);
        }
        d = wu_frame_y(w, x0, y0) >= 36 ? -36 : 36;
        return wr_shift_block(sim, x0, y0, 3, 2, 1, d, 1);
    case 406:
    case 452:
        /* Chimney (frameY 54/-108) and Silly Balloon Machine (frameX
         * +-54), 3x3.
         * Wiring.HitWireSingle type 406 Wiring.cs 926-945
         * Wiring.HitWireSingle type 452 Wiring.cs 946-965 */
        x0 = i - fx % 54 / 18;
        y0 = j - fy % 54 / 18;
        if (!wu_in_array(w, x0, y0))
            return WR_UNIMP(sim, 925, "3x3 toggle origin off the map");
        if (type == 406) {
            d = wu_frame_y(w, x0, y0) >= 108 ? -108 : 54;
            return wr_shift_block(sim, x0, y0, 3, 3, 1, d, 1);
        }
        d = wu_frame_x(w, x0, y0) >= 54 ? -54 : 54;
        return wr_shift_block(sim, x0, y0, 3, 3, 0, d, 1);
    case 411:
        /* Detonator 2x2, frameX +-36. Wiring.HitWireSingle type 411 Wiring.cs 965-985. */
        x0 = i - fx % 36 / 18;
        y0 = j - fy % 36 / 18;
        if (!wu_in_array(w, x0, y0))
            return WR_UNIMP(sim, 965, "detonator origin off the map");
        d = wu_frame_x(w, x0, y0) >= 36 ? -36 : 36;
        return wr_shift_block(sim, x0, y0, 2, 2, 0, d, 1);
    case 244:
    case 565: {
        /* Bubble Machine 3x2 (frameX +-54) and Fog Machine 2x2 (frameX
         * +-36). Wiring.cs:1375, 1400. */
        int32_t n = type == 244 ? 3 : 2;
        int32_t a = fx / 18;
        int32_t b = fy / 18;
        while (a >= n)
            a -= n;
        while (b >= (type == 244 ? 3 : 2))
            b -= (type == 244 ? 3 : 2);
        x0 = i - a;
        y0 = j - b;
        if (!wu_in_array(w, x0, y0))
            return WR_UNIMP(sim, 1375, "machine toggle origin off the map");
        d = wu_frame_x(w, x0, y0) >= 18 * n ? -18 * n : 18 * n;
        return wr_shift_block(sim, x0, y0, n, 2, 0, d, 1);
    }
    case 149:
        /* ToggleHolidayLight Wiring.cs:2296. */
        wu_set_frame_x(w, i, j, (int16_t)(fx < 54 ? fx + 54 : fx - 54));
        return TR_TICK_OK;
    case 33:
    case 49:
    case 174:
    case 372:
    case 646:
        /* ToggleCandle Wiring.cs:2399. */
        wu_set_frame_x(w, i, j, (int16_t)(fx + (fx > 0 ? -18 : 18)));
        return TR_TICK_OK;
    case 42:
    case 93: {
        /* ToggleHangingLantern (1x2) Wiring.cs:2309, ToggleLamp (1x3)
         * Wiring.cs:2412: frameX +-18 by this piece's frameX. */
        int32_t h = type == 42 ? 2 : 3;
        int32_t b = fy / 18;
        while (b >= h)
            b -= h;
        return wr_shift_block(sim, i, j - b, 1, h, 0, fx > 0 ? -18 : 18, 1);
    }
    case 92:
        /* ToggleLampPost Wiring.cs:2366: 1x6 from j - frameY / 18. */
        return wr_shift_block(sim, i, j - fy / 18, 1, 6, 0, fx > 0 ? -18 : 18, 1);
    case 95:
    case 100:
    case 126:
    case 173:
    case 564: {
        /* Toggle2x2Light Wiring.cs:2333. */
        int32_t b = fy / 18;
        int32_t a = fx / 18;
        while (b >= 2)
            b -= 2;
        if (a > 1)
            a -= 2;
        x0 = i - a;
        y0 = j - b;
        if (!wu_in_array(w, x0, y0))
            return WR_UNIMP(sim, 2333, "2x2 light origin off the map");
        return wr_shift_block(sim, x0, y0, 2, 2, 0, wu_frame_x(w, x0, y0) > 0 ? -36 : 36, 1);
    }
    case 34: {
        /* ToggleChandelier Wiring.cs:2438. */
        int32_t b = fy / 18;
        int32_t a = fx % 108 / 18;
        while (b >= 3)
            b -= 3;
        if (a > 2)
            a -= 3;
        x0 = i - a;
        y0 = j - b;
        if (!wu_in_array(w, x0, y0))
            return WR_UNIMP(sim, 2438, "chandelier origin off the map");
        return wr_shift_block(sim, x0, y0, 3, 3, 0,
                              wu_frame_x(w, x0, y0) % 108 > 0 ? -54 : 54, 1);
    }
    case 429: {
        /* Wire bulb Wiring.cs:1337: the lit bit of the current wire color. */
        int32_t k = fx / 18;
        int on = 0;
        int32_t step = 0;
        switch (sim->world.wiring_current_wire_color) {
        case 1:
            step = 18;
            on = !(k % 2 >= 1);
            break;
        case 2:
            step = 72;
            on = !(k % 8 >= 4);
            break;
        case 3:
            step = 36;
            on = !(k % 4 >= 2);
            break;
        case 4:
            step = 144;
            on = !(k % 16 >= 8);
            break;
        default:
            break;
        }
        wu_set_frame_x(w, i, j, (int16_t)(on ? fx + step : fx - step));
        return TR_TICK_OK;
    }
    case 425: {
        /* Announcement Box Wiring.cs:1022: SkipWire the 2x2; the sign text
         * goes to chat only (no sim state). */
        x0 = i - fx % 36 / 18;
        y0 = j - fy % 36 / 18;
        return wr_shift_block(sim, x0, y0, 2, 2, 0, 0, 1);
    }
    default:
        return 1;
    }
}


/* NPC.MechSpawn NPC.cs:1666: false when 3 of the statue's kind are within
 * 200 px, 6 within 600, or 10 anywhere. */
static int wr_npc_mech_spawn(const tr_tick_sim_t *sim, float x, float y, int32_t type)
{
    int32_t num = 0;
    int32_t num2 = 0;
    int32_t num3 = 0;
    int32_t i;
    for (i = 0; i < 200; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        int32_t t;
        int flag = 0;
        if (!n->active)
            continue;
        t = n->type;
        if (t == type)
            flag = 1;
        else if (type == 74 || type == 297 || type == 298)
            flag = t == 74 || t == 297 || t == 298;
        else if (type == 46 || type == 540 || type == 303 || type == 337)
            flag = t == 46 || t == 540 || t == 303 || t == 337;
        else if (type == 362 || type == 364)
            flag = t == 362 || t == 363 || t == 364 || t == 365;
        else if (type == 602)
            flag = t == 602 || t == 603;
        else if (type == 608)
            flag = t == 608 || t == 609;
        else if (type == 616 || type == 617)
            flag = t == 616 || t == 617;
        else if (type == 55 && t == 230)
            flag = 1;
        else if (tr_npc_sets_is_dragonfly(type) && tr_npc_sets_is_dragonfly(t))
            flag = 1;
        if (flag) {
            float dx = n->position.x - x;
            float dy = n->position.y - y;
            float d = sqrtf(dx * dx + dy * dy);
            num++;
            if (d < 200.0f)
                num2++;
            if (d < 600.0f)
                num3++;
        }
    }
    return !(num2 >= 3 || num3 >= 6 || num >= 10);
}

/* Item.MechSpawn Item.cs:48910 (the first 200 item slots). */
static int wr_item_mech_spawn(const tr_tick_sim_t *sim, float x, float y, int32_t type)
{
    int32_t num = 0;
    int32_t num2 = 0;
    int32_t num3 = 0;
    int32_t i;
    for (i = 0; i < 200; i++) {
        const tr_tick_item_t *it = &sim->items[i];
        if (it->active && it->type == type) {
            float dx = it->position.x - x;
            float dy = it->position.y - y;
            float d = sqrtf(dx * dx + dy * dy);
            num++;
            if (d < 300.0f)
                num2++;
            if (d < 800.0f)
                num3++;
        }
    }
    return !(num2 >= 3 || num3 >= 6 || num >= 10);
}

static int wr_solid_tiles(tr_tick_sim_t *sim, int32_t x0, int32_t x1, int32_t y0,
                          int32_t y1, int *out)
{
    tr_collision_query_t cq;
    tr_collision_query_init(&cq, wu_w(sim));
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    if (tr_collision_solid_tiles(&cq, x0, x1, y0, y1, out) != 0)
        return WR_UNIMP(sim, 2472, "Collision.SolidTiles threw");
    return TR_TICK_OK;
}

static int16_t wr_pick(tr_tick_sim_t *sim, const int16_t *a, int32_t n)
{
    /* Utils.SelectRandom: a[Main.rand.Next(n)]. */
    return a[wu_main(sim, n, 1855u)];
}

/* Wiring.cs 1827-2222: statues (tile 105). */
static int wr_statue(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    static const int16_t k51[] = { 299, 538 }, k54[] = { 355, 358 }, k55[] = { 367, 366 },
        k56[] = { 359, 359, 359, 359, 360 }, k59[] = { 364, 362 }, k62[] = { 487, 486, 485 },
        k71[] = { 170, 180, 171 }, k78[] = { 595, 596, 599, 597, 600, 598 },
        k79[] = { 616, 617 }, k80[] = { 671, 672 }, k82[] = { 674, 675 },
        k28[] = { 74, 297, 298 };
    tr_world_t *w = wu_w(sim);
    int32_t fx = wu_frame_x(w, i, j);
    int32_t fy = wu_frame_y(w, i, j);
    int32_t x0 = i - fx % 36 / 18;
    int32_t y0 = j - fy % 54 / 18;
    int32_t style = fx / 36 + (fy / 54) % 3 * 55;
    int32_t px = x0 * 16 + 16;
    int32_t py = (y0 + 3) * 16;
    int32_t npc = -1;
    int32_t ntype = -1;
    int flag11 = 1;
    int flag12 = 0;
    int solid = 0;
    int rc;
    int32_t slot;

    rc = wr_shift_block(sim, x0, y0, 2, 3, 0, 0, 1);
    if (rc != TR_TICK_OK)
        return rc;
    switch (style) {
    case 5: ntype = 73; break;
    case 13: ntype = 24; break;
    case 30: ntype = 6; break;
    case 35: ntype = 2; break;
    case 51: ntype = wr_pick(sim, k51, 2); break;
    case 52: ntype = 356; break;
    case 53: ntype = 357; break;
    case 54: ntype = wr_pick(sim, k54, 2); break;
    case 55: ntype = wr_pick(sim, k55, 2); break;
    case 56: ntype = wr_pick(sim, k56, 5); break;
    case 57: ntype = 377; break;
    case 58: ntype = 300; break;
    case 59: ntype = wr_pick(sim, k59, 2); break;
    case 60: ntype = 148; break;
    case 61: ntype = 361; break;
    case 62: ntype = wr_pick(sim, k62, 3); break;
    case 63:
        ntype = 164;
        flag11 &= wr_npc_mech_spawn(sim, (float)px, (float)py, 165);
        break;
    case 64: ntype = 86; flag12 = 1; break;
    case 65: ntype = 490; break;
    case 66: ntype = 82; break;
    case 67: ntype = 449; break;
    case 68: ntype = 167; break;
    case 69: ntype = 480; break;
    case 70: ntype = 48; break;
    case 71: ntype = wr_pick(sim, k71, 3); flag12 = 1; break;
    case 72: ntype = 481; break;
    case 73: ntype = 482; break;
    case 74: ntype = 430; break;
    case 75: ntype = 489; break;
    case 76: ntype = 611; break;
    case 77: ntype = 602; break;
    case 78: ntype = wr_pick(sim, k78, 6); break;
    case 79: ntype = wr_pick(sim, k79, 2); break;
    case 80: ntype = wr_pick(sim, k80, 2); break;
    case 81: ntype = 673; break;
    case 82: ntype = wr_pick(sim, k82, 2); break;
    default: break;
    }
    if (ntype != -1 && wr_check_mech(sim, x0, y0, 30)
        && wr_npc_mech_spawn(sim, (float)px, (float)py, ntype) && flag11) {
        if (flag12) {
            rc = wr_solid_tiles(sim, x0 - 2, x0 + 3, y0, y0 + 2, &solid);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (!flag12 || !solid) {
            rc = tr_npc_new(sim, px, py, ntype, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &npc);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            /* Wiring.cs 2015-2017: blocked statue spawn. */
            rc = tr_npc_poof_of_smoke(sim, (float)(px - 4) - 10.0f, (float)(py - 22) - 10.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (npc <= -1) {
        /* Second switch: fixed NPC offsets, items, king/queen statues. */
        int32_t t = -1;
        int32_t dx = 0;
        int32_t dy = -12;
        switch (style) {
        case 4: t = 1; break;
        case 7: t = 49; dx = -4; dy = -6; break;
        case 8: t = 55; break;
        case 9:
            /* Wiring.cs 2033-2035: BirthdayParty.PartyIsUp gives 540. */
            t = (sim->world.birthday_party_genuine_party || sim->world.birthday_party_manual_party)
                ? 540 : 46;
            break;
        case 10: t = 21; dy = 0; break;
        case 18: t = 67; break;
        case 23: t = 63; break;
        case 27: t = 85; dx = -9; dy = 0; break;
        case 42: t = 58; break;
        case 16:
        case 50:
        case 28:
            break;
        case 37:
        case 2:
        case 17: {
            int32_t item = style == 37 ? 58 : style == 2 ? 184 : 166;
            int ok;
            if (!wr_check_mech(sim, x0, y0, 600))
                return TR_TICK_OK;
            ok = wr_item_mech_spawn(sim, (float)px, (float)py, item);
            if (ok && style == 37)
                ok = wr_item_mech_spawn(sim, (float)px, (float)py, 1734)
                     && wr_item_mech_spawn(sim, (float)px, (float)py, 1867);
            else if (ok && style == 2)
                ok = wr_item_mech_spawn(sim, (float)px, (float)py, 1735)
                     && wr_item_mech_spawn(sim, (float)px, (float)py, 1868);
            if (ok)
                return tr_item_new_item(sim, px, py - (style == 17 ? 20 : 16), 0, 0, item, 1,
                                        0, &slot);
            return TR_TICK_OK;
        }
        case 34: {
            /* Wiring.cs 2082-2096: the statue becomes a 349 (mushroom
             * statue, frameX 216 + 18 x). Animation.NewTemporaryAnimation
             * only feeds the tile drawer (Animation.GetTemporaryFrame); it
             * is outside the tick schema and not modeled. */
            int32_t ax;
            int32_t ay;
            for (ax = 0; ax < 2; ax++) {
                for (ay = 0; ay < 3; ay++) {
                    if (!wu_in_array(w, x0 + ax, y0 + ay))
                        return WR_UNIMP(sim, 2085, "statue 34 off the map");
                    wu_set_type(w, x0 + ax, y0 + ay, 349);
                    wu_set_frame_x(w, x0 + ax, y0 + ay, (int16_t)(ax * 18 + 216));
                    wu_set_frame_y(w, x0 + ax, y0 + ay, (int16_t)(ay * 18));
                }
            }
            return TR_TICK_OK;
        }
        case 40:
        case 41: {
            /* King (40) and Queen (41) statues Wiring.cs 2126-2222: a
             * random eligible town NPC moves onto the statue
             * (NPCLoader.CanGoToStatue is null for vanilla). */
            static const int16_t k_king[] = { 17, 19, 22, 38, 54, 107, 108, 142, 160, 207,
                                              209, 227, 228, 229, 368, 369, 550, 441, 588 };
            static const int16_t k_queen[] = { 18, 20, 124, 178, 208, 353, 633, 663 };
            const int16_t *ks = style == 40 ? k_king : k_queen;
            int32_t kn = style == 40 ? (int32_t)(sizeof(k_king) / sizeof(k_king[0]))
                                     : (int32_t)(sizeof(k_queen) / sizeof(k_queen[0]));
            int32_t cand[200];
            int32_t nc = 0;
            int32_t q;
            int32_t r;
            if (!wr_check_mech(sim, x0, y0, 300))
                return TR_TICK_OK;
            for (q = 0; q < 200; q++) {
                const tr_tick_npc_t *n = &sim->npcs[q];
                if (!n->active)
                    continue;
                for (r = 0; r < kn; r++) {
                    if (n->type == ks[r]) {
                        cand[nc++] = q;
                        break;
                    }
                }
            }
            if (nc > 0) {
                tr_tick_npc_t *n = &sim->npcs[cand[wu_main(sim, nc, 2155u)]];
                n->position.x = (float)(px - n->width / 2);
                n->position.y = (float)(py - n->height - 1);
            }
            return TR_TICK_OK;
        }
        default:
            break;
        }
        if (t != -1) {
            if (wr_check_mech(sim, x0, y0, 30) && wr_npc_mech_spawn(sim, (float)px, (float)py, t)) {
                rc = tr_npc_new(sim, px + dx, py + dy, t, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &npc);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (style == 16 || style == 50) {
            int32_t nt = style == 16 ? 42 : 65;
            if (wr_check_mech(sim, x0, y0, 30) && wr_npc_mech_spawn(sim, (float)px, (float)py, nt)) {
                if (style == 16)
                    rc = wr_solid_tiles(sim, x0 - 1, x0 + 1, y0, y0 + 1, &solid);
                else
                    rc = wr_solid_tiles(sim, x0 - 2, x0 + 3, y0, y0 + 2, &solid);
                if (rc != TR_TICK_OK)
                    return rc;
                if (solid) {
                    /* Wiring.cs 2056-2058 / 2113-2115. */
                    rc = tr_npc_poof_of_smoke(sim, (float)(px - 4) - 10.0f,
                                              (float)(py - 22) - 10.0f);
                } else {
                    rc = tr_npc_new(sim, px, py - 12, nt, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &npc);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (style == 28) {
            if (wr_check_mech(sim, x0, y0, 30) && wr_npc_mech_spawn(sim, (float)px, (float)py, 74)) {
                rc = tr_npc_new(sim, px, py - 12, wr_pick(sim, k28, 3), 0, 0.0f, 0.0f, 0.0f,
                                0.0f, 255, &npc);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (npc >= 0 && npc < 200) {
        tr_tick_npc_t *n = &sim->npcs[npc];
        n->value = 0.0f;
        n->npc_slots = 0.0f;
        n->spawned_from_statue = 1;
        n->can_be_replaced_by_other_npcs = 1;
    }
    return TR_TICK_OK;
}


int tr_world_bunny_cannon_can_fire(const tr_tick_sim_t *sim)
{
    /* WorldGen.BunnyCannonCanFire WorldGen.cs 35830-35850: free NPC slots among the
     * first 100, minus active bunnies (281), must stay >= 1. */
    int32_t num2 = 0;
    int32_t i;

    for (i = 0; i < 100; i++) {
        if (i >= sim->npc_count || !sim->npcs[i].active)
            num2++;
    }
    for (i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        if (sim->projectiles[i].active && sim->projectiles[i].type == 281) {
            num2--;
            if (num2 <= 0)
                return 0;
        }
    }
    return num2 >= 1;
}

/* WorldGen.ShootFromCannon WorldGen.cs:35722-35828 (fromWire). */
static int wr_shoot_from_cannon(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t angle,
                                int32_t ammo, int32_t damage, float knock, int32_t owner)
{
    static const float k_vx[9] = { 10.f, 7.5f, 5.f, 2.75f, 0.f, -2.75f, -5.f, -7.5f, -10.f };
    static const float k_vy[9] = { 0.f, -2.5f, -5.f, -6.f, -10.f, -6.f, -5.f, -2.5f, 0.f };
    float num = 14.0f;
    float num6 = 0.0f;
    float num7 = 0.0f;
    float num8;
    float vx;
    float vy;
    int32_t type = 162;
    int32_t num4 = 0;
    int32_t num5 = 0;
    int32_t slot = -1;
    int rc;

    if (ammo == 2)
        type = 281;
    if (ammo == 3)
        type = 178;
    if (ammo == 4 || ammo == 5) {
        type = 601;
        num = 3.0f;
    }
    if (ammo == 5)
        num4 = 1;
    if (ammo == 2)
        num5 = owner + 1;
    if (angle >= 0 && angle <= 8) {
        num6 = k_vx[angle];
        num7 = k_vy[angle];
    }
    vx = (float)((x + 2) * 16);
    vy = (float)((y + 2) * 16);
    num8 = sqrtf(num6 * num6 + num7 * num7);
    if (ammo == 4 || ammo == 5) {
        if (angle == 4)
            vx += 5.0f;
        vy += 5.0f;
    }
    if (ammo == 2 && !tr_world_bunny_cannon_can_fire(sim))
        return TR_TICK_OK;
    num8 = num / num8;
    num6 *= num8;
    num7 *= num8;
    if (sim->world.my_player != owner && sim->world.net_mode == 2 && (ammo == 4 || ammo == 5))
        return TR_TICK_OK;
    if (sim->world.net_mode == 2)
        owner = sim->world.my_player;
    rc = tr_projectile_new(sim, vx, vy, num6, num7, type, damage, knock, owner,
                           (float)num4, (float)num5, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot >= 0)
        sim->projectiles[slot].originated_from_activable_tile = 1;
    return TR_TICK_OK;
}

/* Cannon (209) Wiring.cs:1069-1131 and Snowball Launcher (212)
 * Wiring.cs:1132-1196. */
static int wr_cannon(tr_tick_sim_t *sim, int32_t i, int32_t j, uint16_t type)
{
    tr_world_t *w = wu_w(sim);
    int32_t fx = wu_frame_x(w, i, j);
    int32_t fy = wu_frame_y(w, i, j);
    int rc;

    if (type == 209) {
        int32_t num39 = fx % 72 / 18;
        int32_t num40 = fy % 54 / 18;
        int32_t x0 = i - num39;
        int32_t y0 = j - num40;
        int32_t num43 = fy / 54;
        int32_t num44 = fx / 72;
        int32_t num45 = -1;
        int32_t num46 = 0;
        if (num39 == 1 || num39 == 2)
            num45 = num40;
        if (num39 == 3)
            num46 = -54;
        if (num39 == 0)
            num46 = 54;
        if (num43 >= 8 && num46 > 0)
            num46 = 0;
        if (num43 == 0 && num46 < 0)
            num46 = 0;
        if (num46 != 0) {
            rc = wr_shift_block(sim, x0, y0, 4, 3, 1, num46, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if ((num44 == 3 || num44 == 4) && (num45 == 0 || num45 == 1)) {
            rc = wr_shift_block(sim, x0, y0, 4, 3, 0, num44 == 3 ? 72 : -72, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (num45 != -1) {
            int flag2 = !((num44 == 3 || num44 == 4) && num45 < 2);
            if (wr_check_mech(sim, x0, y0, 30) && flag2)
                return wr_shoot_from_cannon(sim, x0, y0, num43, num44 + 1, 0, 0.0f,
                                            sim->world.wiring_current_user);
        }
        return TR_TICK_OK;
    } else {
        int32_t num51 = fx % 54 / 18;
        int32_t num52 = fy % 54 / 18;
        int32_t x0 = i - num51;
        int32_t y0 = j - num52;
        int32_t num55 = fx / 54;
        int32_t num56 = -1;
        int32_t num57 = 0;
        if (num51 == 1)
            num56 = num52;
        if (num51 == 0)
            num57 = -54;
        if (num51 == 2)
            num57 = 54;
        if (num55 >= 1 && num57 > 0)
            num57 = 0;
        if (num55 == 0 && num57 < 0)
            num57 = 0;
        if (num57 != 0) {
            rc = wr_shift_block(sim, x0, y0, 3, 3, 0, num57, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (num56 != -1 && wr_check_mech(sim, x0, y0, 10)) {
            float num60 = 12.0f + (float)wu_main(sim, 450, 1170u) * 0.01f;
            float num61 = (float)wu_main_range(sim, 85, 105, 1171u);
            float num62 = (float)wu_main_range(sim, -35, 11, 1172u);
            float px = (float)((x0 + 2) * 16 - 8);
            float py = (float)((y0 + 2) * 16 - 8);
            float num65;
            int32_t slot = -1;
            /* tile is the hit piece: its frameX after the shift above. */
            if (wu_frame_x(w, i, j) / 54 == 0) {
                num61 *= -1.0f;
                px -= 12.0f;
            } else {
                px += 12.0f;
            }
            num65 = sqrtf(num61 * num61 + num62 * num62);
            num65 = num60 / num65;
            return tr_projectile_new(sim, px, py, num61 * num65, num62 * num65, 166, 0, 0.0f,
                                     sim->world.wiring_current_user, 0.0f, 0.0f, 0.0f, &slot);
        }
        return TR_TICK_OK;
    }
}


/* Rockets and fireworks: WorldGen.LaunchRocket WorldGen.cs:45034,
 * LaunchRocketSmall 45057, Firework Fountain Wiring.cs:1291, toilets
 * Wiring.cs:1257. Returns 1 when TYPE is none of them. */
static int wr_rockets(tr_tick_sim_t *sim, int32_t i, int32_t j, uint16_t type)
{
    tr_world_t *w = wu_w(sim);
    int32_t fx = wu_frame_x(w, i, j);
    int32_t fy = wu_frame_y(w, i, j);
    int32_t slot = -1;
    int rc;

    if (type == 216) {
        int32_t num = fy;
        int32_t num2 = 0;
        int32_t y = j;
        while (num >= 40) {
            num -= 40;
            num2++;
        }
        if (num == 18)
            y--;
        rc = tr_projectile_new(sim, (float)(i * 16 + 8), (float)(y * 16 + 4) + 2.0f, 0.0f, -8.0f,
                               167 + num2, 150, 7.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f,
                               &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0)
            sim->projectiles[slot].originated_from_activable_tile = 1;
        if (!wu_in_array(w, i, y) || !wu_in_array(w, i, y + 1))
            return WR_UNIMP(sim, 45051, "LaunchRocket tiles off the map");
        wu_set_active(w, i, y, 0);
        wu_set_active(w, i, y + 1, 0);
        /* Wiring.cs:1250 SkipWire(i, j) after the launch. */
        return wr_skip(sim, i, j);
    }
    if (type == 497 || (type == 15 && (fy / 40 == 1 || fy / 40 == 20))) {
        int32_t y0 = j - fy % 40 / 18;
        rc = wr_skip(sim, i, y0);
        if (rc == TR_TICK_OK)
            rc = wr_skip(sim, i, y0 + 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (wr_check_mech(sim, i, y0, 60))
            return tr_projectile_new(sim, (float)(i * 16 + 8), (float)(y0 * 16 + 12), 0.0f, 0.0f,
                                     733, 0, 0.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
        return TR_TICK_OK;
    }
    if (type == 15)
        return TR_TICK_OK; /* other chairs: no wire action */
    if (type == 335) {
        int32_t y0 = j - fy / 18;
        int32_t x0 = i - fx / 18;
        rc = wr_shift_block(sim, x0, y0, 2, 2, 0, 0, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (wr_check_mech(sim, x0, y0, 30)) {
            int32_t x = x0;
            int32_t y = y0;
            if (wu_frame_x(w, x, y) == 18)
                x--;
            if (wu_frame_y(w, x, y) == 18)
                y--;
            rc = tr_projectile_new(sim, (float)(x * 16 + 16), (float)(y * 16) + 2.0f, 0.0f, -8.0f,
                                   415 + wu_main(sim, 4, 45065u), 0, 0.0f, sim->world.my_player,
                                   0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0)
                sim->projectiles[slot].originated_from_activable_tile = 1;
        }
        return TR_TICK_OK;
    }
    if (type == 338) {
        int32_t y0 = j - fy / 18;
        int32_t x0 = i - fx / 18;
        int32_t k;
        rc = wr_skip(sim, x0, y0);
        if (rc == TR_TICK_OK)
            rc = wr_skip(sim, x0, y0 + 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (!wr_check_mech(sim, x0, y0, 30))
            return TR_TICK_OK;
        for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
            const tr_tick_projectile_t *pr = &sim->projectiles[k];
            if (pr->active && pr->ai_style == 73 && pr->ai[0] == (float)x0
                && pr->ai[1] == (float)y0)
                return TR_TICK_OK;
        }
        return tr_projectile_new(sim, (float)(x0 * 16 + 8), (float)(y0 * 16 + 2), 0.0f, 0.0f,
                                 419 + wu_main(sim, 4, 1308u), 0, 0.0f, sim->world.my_player,
                                 (float)x0, (float)y0, 0.0f, &slot);
    }
    return 1;
}


/* Wiring.TeleporterHitboxIntersects Wiring.cs 2602-2609: Rectangle.Union fits. */
static int wr_tp_hit(int32_t tx, int32_t ty, int32_t tw, int32_t th, int32_t ex, int32_t ey,
                     int32_t ew, int32_t eh)
{
    int32_t l = tx < ex ? tx : ex;
    int32_t t = ty < ey ? ty : ey;
    int32_t r = tx + tw > ex + ew ? tx + tw : ex + ew;
    int32_t b = ty + th > ey + eh ? ty + th : ey + eh;
    if (r - l <= tw + ew)
        return b - t <= th + eh;
    return 0;
}

/* Wiring.Teleport Wiring.cs 2548-2600: swap players (and NPCs: fail closed) between
 * the two teleporters' 3x3 hitboxes. */
static int wr_teleport(tr_tick_sim_t *sim)
{
    tr_tick_vec2_t *tp = sim->world.wiring_teleport;
    int32_t ax[2];
    int32_t ay[2];
    int32_t n;
    int32_t k;
    int i;
    int rc;

    if (tp[0].x < tp[1].x + 3.0f && tp[0].x > tp[1].x - 3.0f && tp[0].y > tp[1].y - 3.0f
        && tp[0].y < tp[1].y)
        return TR_TICK_OK;
    for (i = 0; i < 2; i++) {
        ax[i] = (int32_t)(tp[i].x * 16.0f);
        ay[i] = (int32_t)(tp[i].y * 16.0f - 48.0f);
    }
    n = sim->player_count;
    for (i = 0; i < 2; i++) {
        float vx = (float)(i == 0 ? ax[1] - ax[0] : ax[0] - ax[1]);
        float vy = (float)(i == 0 ? ay[1] - ay[0] : ay[0] - ay[1]);
        if (!sim->world.wiring_block_player_teleportation_for_one_iteration) {
            for (k = 0; k < n; k++) {
                tr_tick_player_t *p = &sim->players[k];
                if (p->active && !p->dead && !p->teleporting
                    && wr_tp_hit(ax[i], ay[i], 48, 48, (int32_t)p->position.x,
                                 (int32_t)p->position.y, p->width, p->height)) {
                    float nx = p->position.x + vx;
                    float ny = p->position.y + vy;
                    p->teleporting = 1;
                    rc = tr_player_teleport(sim, p, nx, ny, 0);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        for (k = 0; k < 200; k++) {
            tr_tick_npc_t *npc = &sim->npcs[k];
            if (npc->active && !npc->teleporting && npc->life_max > 5 && !npc->boss
                && !npc->no_tile_collide && !tr_npc_sets_teleportation_immune(npc->type)
                && wr_tp_hit(ax[i], ay[i], 48, 48, (int32_t)npc->position.x,
                             (int32_t)npc->position.y, npc->width, npc->height)) {
                /* Wiring.cs 2585-2586. */
                npc->teleporting = 1;
                rc = tr_npc_teleport(sim, npc, npc->position.x + vx, npc->position.y + vy, 0, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    for (k = 0; k < n; k++)
        sim->players[k].teleporting = 0;
    for (k = 0; k < 200; k++)
        sim->npcs[k].teleporting = 0;
    return TR_TICK_OK;
}

/* Pumps, mushroom/arms/fountains toggles, volcanoes: the HitWireSingle
 * switch arms of Wiring.cs 1750-2290 that write only tiles and wiring
 * state. Animation.NewTemporaryAnimation feeds the tile drawer only and is
 * not modeled. Returns 1 when TYPE is none of them. */
static int wr_misc(tr_tick_sim_t *sim, int32_t i, int32_t j, uint16_t type)
{
    tr_world_t *w = wu_w(sim);
    int32_t fx = wu_frame_x(w, i, j);
    int32_t fy = wu_frame_y(w, i, j);
    int32_t x0;
    int32_t y0;
    int32_t k;
    int rc;

    switch (type) {
    case 142:
    case 143: {
        /* Inlet (142) and outlet (143) pumps, Wiring.cs 1750-1826. */
        static const int8_t ox[4] = { 0, 1, 0, 1 };
        static const int8_t oy[4] = { 1, 1, 0, 0 };
        int32_t a = fx / 18;
        int32_t *n = type == 142 ? &sim->world.wiring_num_in_pump : &sim->world.wiring_num_out_pump;
        int32_t *px = type == 142 ? sim->world.wiring_in_pump_x : sim->world.wiring_out_pump_x;
        int32_t *py = type == 142 ? sim->world.wiring_in_pump_y : sim->world.wiring_out_pump_y;
        y0 = j - fy / 18;
        if (a > 1)
            a -= 2;
        x0 = i - a;
        rc = wr_shift_block(sim, x0, y0, 2, 2, 0, 0, 1);
        if (rc != TR_TICK_OK)
            return rc;
        for (k = 0; k < 4; k++) {
            if (*n >= 19)
                break;
            px[*n] = x0 + ox[k];
            py[*n] = y0 + oy[k];
            (*n)++;
        }
        return TR_TICK_OK;
    }
    case 349:
    case 506: {
        /* Mushroom statue (349, Wiring.cs 2224) and Sharpening/arms (506,
         * Wiring.cs 2252): 2x3, frameX +-216 / +-72. */
        int32_t a = fx / 18;
        while (a >= 2)
            a -= 2;
        y0 = j - fy / 18 % 3;
        x0 = i - a;
        if (!wu_in_array(w, x0, y0))
            return WR_UNIMP(sim, 2224, "2x3 toggle origin off the map");
        if (type == 349)
            k = wu_frame_x(w, x0, y0) != 0 ? -216 : 216;
        else
            k = wu_frame_x(w, x0, y0) >= 72 ? -72 : 72;
        return wr_shift_block(sim, x0, y0, 2, 3, 0, k, 1);
    }
    case 546:
    case 557:
        /* Wiring.cs 2279-2288. */
        wu_set_type(w, i, j, type == 546 ? 557 : 546);
        return tr_tick_square_tile_frame(sim, i, j);
    case 593:
        /* Small volcano Wiring.cs 1438. */
        rc = wr_skip(sim, i, j);
        if (rc != TR_TICK_OK)
            return rc;
        wu_set_frame_x(w, i, j, (int16_t)(fx + (fx != 0 ? -18 : 18)));
        return TR_TICK_OK;
    case 594: {
        /* Large volcano Wiring.cs 1450. */
        int32_t b = fy / 18;
        int32_t a = fx / 18;
        while (b >= 2)
            b -= 2;
        if (a > 1)
            a -= 2;
        y0 = j - b;
        x0 = i - a;
        if (!wu_in_array(w, x0, y0))
            return WR_UNIMP(sim, 1450, "volcano origin off the map");
        k = wu_frame_x(w, x0, y0) != 0 ? -36 : 36;
        return wr_shift_block(sim, x0, y0, 2, 2, 0, k, 1);
    }
    default:
        return 1;
    }
}

static int wr_switch_block(tr_tick_sim_t *sim, int32_t i, int32_t j, uint16_t type);

int tr_world_switch_block(tr_tick_sim_t *sim, int32_t i, int32_t j, uint16_t type)
{
    return wr_switch_block(sim, i, j, type);
}

/* WorldGen.SwitchMB (WorldGen.cs 36042-36078), WorldGen.SwitchMonolith
 * (WorldGen.cs 36080-36148) and WorldGen.SwitchFountain
 * (WorldGen.cs 36150-36190): frame toggles over the block, then SkipWire
 * while Wiring.running (SendTileSquare is a netMode 0 no-op). */
static int wr_switch_block(tr_tick_sim_t *sim, int32_t i, int32_t j, uint16_t type)
{
    tr_world_t *w = wu_w(sim);
    int32_t num, num2, bw, bh, k, l, q;

    if (type == 35 || type == 139) {
        for (q = wu_frame_y(w, i, j) / 18; q >= 2; q -= 2)
            ;
        num2 = j - q;
        q = wu_frame_x(w, i, j) / 18;
        if (q >= 2)
            q -= 2;
        num = i - q;
        bw = 2;
        bh = 2;
    } else if (type == 207) {
        for (q = wu_frame_x(w, i, j) / 18; q >= 2; q -= 2)
            ;
        num = i - q;
        q = wu_frame_y(w, i, j) / 18;
        if (q >= 4)
            q -= 4;
        num2 = j - q;
        bw = 2;
        bh = 4;
    } else {
        for (q = wu_frame_x(w, i, j) / 18; q >= 2; q -= 2)
            ;
        num = i - q;
        for (q = wu_frame_y(w, i, j) / 18; q >= 3; q -= 3)
            ;
        num2 = j - q;
        bw = 2;
        bh = 3;
    }
    for (k = num; k < num + bw; k++)
        for (l = num2; l < num2 + bh; l++) {
            uint16_t t;
            int32_t fx, fy;
            if (!wu_in_array(w, k, l))
                return WR_UNIMP(sim, 36390, "switch block off the map");
            if (!wu_active(w, k, l))
                continue;
            t = wu_type(w, k, l);
            fx = wu_frame_x(w, k, l);
            fy = wu_frame_y(w, k, l);
            if (type == 35 || type == 139) {
                if (t == 139 || t == 35)
                    wu_set_frame_x(w, k, l, (int16_t)(fx < 36 ? fx + 36 : fx - 36));
            } else if (type == 207) {
                if (t == 207)
                    wu_set_frame_y(w, k, l, (int16_t)(fy < 72 ? fy + 72 : fy - 72));
            } else if (t == 410) {
                wu_set_frame_y(w, k, l, (int16_t)(fy < 56 ? fy + 56 : fy - 56));
            } else if (t == 480 || t == 509 || t == 657) {
                wu_set_frame_y(w, k, l, (int16_t)(fy < 54 ? fy + 54 : fy - 54));
            } else if (t == 658) {
                int16_t nf = (int16_t)(fy + 54);
                if (nf >= 162)
                    nf = (int16_t)(nf - 162);
                wu_set_frame_y(w, k, l, nf);
            }
        }
    if (sim->world.wiring_running) {
        /* SkipWire order: column by column for the fountain and monolith,
         * the music box's four corners as written. */
        if (type == 35 || type == 139) {
            int rc = wr_skip(sim, num, num2);
            if (rc == TR_TICK_OK) rc = wr_skip(sim, num + 1, num2);
            if (rc == TR_TICK_OK) rc = wr_skip(sim, num, num2 + 1);
            if (rc == TR_TICK_OK) rc = wr_skip(sim, num + 1, num2 + 1);
            return rc;
        }
        for (k = 0; k < bw; k++)
            for (l = 0; l < bh; l++) {
                int rc = wr_skip(sim, num + k, num2 + l);
                if (rc != TR_TICK_OK)
                    return rc;
            }
    }
    return TR_TICK_OK;
}

static int wr_hit_wire_single(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    /* Wiring.HitWireSingle Wiring.cs:859. */
    tr_world_t *w = wu_w(sim);
    uint16_t type;
    int rc;
    int opened;
    int32_t dir;
    int32_t above;

    if (!wu_in_array(w, i, j))
        return TR_TICK_OK;
    if ((w->state[wu_id(w, i, j)].bits & TR_STATE_ACTUATOR) != 0) {
        rc = wr_actuate_forced(sim, i, j);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!wu_active(w, i, j))
        return TR_TICK_OK;
    type = wu_type(w, i, j);
    /* TileLoader.PreHitWire: vanilla hooks empty, returns true. */
    switch (type) {
    case 144:
        rc = tr_wiring_hit_switch(sim, i, j);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_tick_square_tile_frame(sim, i, j);
    case 421:
    case 422:
        /* Conveyor belts Wiring.cs:880: swap direction unless actuated.
         * C# breaks out of the switch; no later branch matches 421/422. */
        if ((w->state[wu_id(w, i, j)].bits & TR_STATE_ACTUATOR) == 0) {
            wu_set_type(w, i, j, type == 421 ? 422 : 421);
            return tr_tick_square_tile_frame(sim, i, j);
        }
        return TR_TICK_OK;
    default:
        break;
    }
    if (type >= 255 && type <= 268) {
        /* Gemspark on/off Wiring.cs:896. */
        if ((w->state[wu_id(w, i, j)].bits & TR_STATE_ACTUATOR) == 0) {
            wu_set_type(w, i, j, (uint16_t)(type >= 262 ? type - 7 : type + 7));
            return tr_tick_square_tile_frame(sim, i, j);
        }
        return TR_TICK_OK;
    }
    if (type == 419) {
        /* Logic gate lamp Wiring.cs:910: toggle on/off (faulty 36 stays),
         * then queue the lamp for LogicGatePass. */
        int32_t fx419 = wu_frame_x(w, i, j);
        int32_t d419 = fx419 >= 18 ? -18 : 18;
        if (fx419 == 36)
            d419 = 0;
        rc = wr_skip(sim, i, j);
        if (rc != TR_TICK_OK)
            return rc;
        wu_set_frame_x(w, i, j, (int16_t)(fx419 + d419));
        rc = tr_tick_square_tile_frame(sim, i, j);
        if (rc != TR_TICK_OK)
            return rc;
        return wr_enqueue_lamp(sim, i, j);
    }
    if (type == 356 || type == 663) {
        /* Sundial / Moondial: SkipWire the 2x3, then Main.Sundialing /
         * Moondialing (Main.cs 5621-5633, 5635).
         * Wiring.HitWireSingle type 356 Wiring.cs 986-1003,
         * type 663 Wiring.cs 1004-1021. */
        int32_t sx0 = i - wu_frame_x(w, i, j) % 36 / 18;
        int32_t sy0 = j - wu_frame_y(w, i, j) % 54 / 18;
        rc = wr_shift_block(sim, sx0, sy0, 2, 3, 0, 0, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (type == 356) {
            if (!sim->world.fast_forward_time_to_dawn && sim->world.sundial_cooldown == 0) {
                sim->world.fast_forward_time_to_dawn = 1;
                sim->world.sundial_cooldown = 8;
            }
        } else if (!sim->world.fast_forward_time_to_dusk && sim->world.moondial_cooldown == 0) {
            sim->world.fast_forward_time_to_dusk = 1;
            sim->world.moondial_cooldown = 8;
        }
        return TR_TICK_OK;
    }
    if (type == 209 || type == 212)
        return wr_cannon(sim, i, j, type);
    rc = wr_toggle(sim, i, j, type);
    if (rc != 1)
        return rc;
    if (type == 130) {
        /* Wiring.cs:1203. Chest above blocks the convert. */
        if (wu_in_array(w, i, j - 1) && wu_active(w, i, j - 1)) {
            above = (int32_t)wu_type(w, i, j - 1);
            if (tr_tile_sets_basic_chest(above)
                || tr_tile_sets_basic_chest_fake(above) || above == 88)
                return TR_TICK_OK;
        }
        wu_set_type(w, i, j, 131);
        return tr_tick_square_tile_frame(sim, i, j);
    }
    if (type == 131) {
        wu_set_type(w, i, j, 130);
        return tr_tick_square_tile_frame(sim, i, j);
    }
    if (type == 387 || type == 386) {
        /* Wiring.cs:1220: try playerAbove true, then false. */
        int sh = 0;
        rc = tr_world_shift_trapdoor(sim, i, j, 1, -1, &sh);
        if (rc == TR_TICK_OK && !sh)
            rc = tr_world_shift_trapdoor(sim, i, j, 0, -1, &sh);
        return rc;
    }
    if (type == 389 || type == 388) {
        /* Wiring.cs:1231: ShiftTallGate(i, j, closing: type == 389). */
        int sh = 0;
        return tr_world_shift_tall_gate(sim, i, j, type == 389, 0, &sh);
    }
    if (wr_close_door_id(w, i, j) >= 0) {
        /* WorldGen.CloseDoor(i, j, forced: true). Wiring.cs:1239. */
        int closed = 0;
        return tr_world_close_door(sim, i, j, 1, &closed);
    }
    if (wr_open_door_id(w, i, j) >= 0) {
        dir = 1;
        if (wu_main(sim, 2, 1248u) == 0)
            dir = -1;
        opened = wr_open_door(sim, i, j, dir);
        if (opened != 0 && opened != 1)
            return opened;
        if (!opened) {
            opened = wr_open_door(sim, i, j, -dir);
            if (opened != 0 && opened != 1)
                return opened;
        }
        return TR_TICK_OK;
    }
    if (tr_tile_sets_torch((int32_t)type)) {
        wr_toggle_torch(w, i, j);
        return TR_TICK_OK;
    }
    if (type == 137)
        return wr_dart_trap(sim, i, j);
    if (type == 105)
        return wr_statue(sim, i, j);
    if (type == 235) {
        /* Teleporter Wiring.cs:1314: record the pad (Lihzahrd-wall pads
         * before Plantera stay quiet). */
        int32_t x0 = i - wu_frame_x(w, i, j) / 18;
        tr_tick_vec2_t *tp = sim->world.wiring_teleport;
        int k2;
        if (wu_wall(w, i, j) == 87 && (double)j > sim->world.world_surface
            && !sim->world.npc_downed_plant_boss)
            return TR_TICK_OK;
        k2 = tp[0].x == -1.0f ? 0
             : (tp[0].x != (float)x0 || tp[0].y != (float)j) ? 1 : -1;
        if (k2 >= 0) {
            tp[k2].x = (float)x0;
            tp[k2].y = (float)j;
            if (wu_half(w, i, j))
                tp[k2].y += 0.5f;
        }
        return TR_TICK_OK;
    }
    rc = wr_rockets(sim, i, j, type);
    if (rc != 1)
        return rc;
    rc = wr_misc(sim, i, j, type);
    if (rc != 1)
        return rc;
    switch (type) {
    case 35:
    case 139:
    case 207:
    case 410:
    case 480:
    case 509:
    case 657:
    case 658:
        /* Wiring.cs 1723-1736. */
        return wr_switch_block(sim, i, j, type);
    case 141: {
        /* Explosives. Wiring.cs 1741-1744: KillTile(noItem), projectile 108. */
        int32_t slot = -1;
        rc = tr_tick_kill_tile_noitem(sim, i, j);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_projectile_new(sim, (float)(i * 16 + 8), (float)(j * 16 + 8), 0.0f, 0.0f,
                                 108, 500, 10.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    }
    case 210: {
        /* WorldGen.ExplodeMine WorldGen.cs 19513-19519 (fromWiring): KillTile noItem,
         * projectile 164. */
        int32_t slot = -1;
        rc = tr_tick_kill_tile_noitem(sim, i, j);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_projectile_new(sim, (float)(i * 16 + 8), (float)(j * 16 + 8), 0.0f, 0.0f,
                                 164, 250, 10.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    }
    case 443:
        return wr_geyser_trap(sim, i, j);
    case 531: {
        /* Boulder trap. Wiring.cs 1706-1721: projectile 99 under CheckMech 900. */
        int32_t n126 = wu_frame_x(w, i, j) / 36;
        int32_t n127 = wu_frame_y(w, i, j) / 54;
        int32_t n128 = i - (wu_frame_x(w, i, j) - n126 * 36) / 18;
        int32_t n129 = j - (wu_frame_y(w, i, j) - n127 * 54) / 18;
        int32_t slot = -1;
        float vx, vy;
        if (!wr_check_mech(sim, n128, n129, 900))
            return TR_TICK_OK;
        vx = (float)(n128 + 1) * 16.0f;
        vy = (float)n129 * 16.0f + 28.0f;
        return tr_projectile_new(sim, (float)(int32_t)vx, (float)(int32_t)vy, 0.0f, 0.0f,
                                 99, 70, 10.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    }
    case 455:
        /* BirthdayParty.ToggleManualParty Wiring.cs 1738 (netMode 0). */
        sim->world.birthday_party_manual_party = sim->world.birthday_party_manual_party ? 0 : 1;
        return TR_TICK_OK;
    case 314:
        /* Wiring.cs 1483-1486. */
        if (wr_check_mech(sim, i, j, 5))
            return tr_tick_minecart_flip_switch_track(sim, i, j);
        return TR_TICK_OK;
    default:
        /* Dirt, stone, and other non-mechanism tiles: no-op, then
         * TileLoader.HitWire which is empty for vanilla. */
        return TR_TICK_OK;
    }
}

static int wr_hit_wire(tr_tick_sim_t *sim, int wire_type)
{
    /* Wiring.HitWire Wiring.cs:723. */
    wr_deq_t *next = &s_wire_list;
    wr_pt_t pt;
    int32_t i;
    int32_t seed_n;

    deq_clear(&s_wire_dir);
    seed_n = next->n;
    for (i = 0; i < seed_n; i++) {
        if (deq_pop_front(next, &pt) != 0)
            return WR_UNIMP(sim, 727, "HitWire empty seed");
        if (wr_skip_wire(pt.x, pt.y) != 0)
            return WR_UNIMP(sim, 728, "HitWire SkipWire overflow");
        if (map_add(&s_to_process, pt.x, pt.y, 4) != 0)
            return WR_UNIMP(sim, 729, "HitWire _toProcess Add");
        if (deq_push_back(next, pt.x, pt.y) != 0)
            return WR_UNIMP(sim, 730, "HitWire PushBack overflow");
        if (deq_push_back(&s_wire_dir, 0, 0) != 0)
            return WR_UNIMP(sim, 731, "HitWire dir PushBack overflow");
    }
    sim->world.wiring_current_wire_color = wire_type;
    while (next->n > 0) {
        wr_pt_t key;
        wr_pt_t dirpt;
        int32_t num;
        int32_t x;
        int32_t y;
        int32_t jd;
        int rc;
        if (deq_pop_front(next, &key) != 0)
            return WR_UNIMP(sim, 736, "HitWire PopFront");
        if (deq_pop_front(&s_wire_dir, &dirpt) != 0)
            return WR_UNIMP(sim, 737, "HitWire dir PopFront");
        num = dirpt.x;
        x = key.x;
        y = key.y;
        if (!map_contains(&s_wire_skip, key.x, key.y)) {
            rc = wr_hit_wire_single(sim, x, y);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (jd = 0; jd < 4; jd++) {
            int32_t num2;
            int32_t num3;
            int32_t idx;
            uint8_t b;
            uint16_t t2;
            wr_pt_t point2;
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
            /* Wiring.cs 781-812: a junction or pixel box neighbor is not
             * counted in _toProcess; a junction passes the signal straight
             * (frame 0) or turns it (frames 1, 2); a pixel box passes it
             * straight and records the axis for PixelBoxPass. The
             * activeness of the tile does not matter (C# reads type only). */
            t2 = wu_type(wu_wc(sim), x, y);
            b = 3;
            {
                uint16_t tn = wu_type(wu_wc(sim), num2, num3);
                if (tn == 424 || tn == 445)
                    b = 0;
            }
            if (t2 == 424) {
                int32_t jf = wu_frame_x(wu_wc(sim), x, y) / 18;
                if (jf == 0 && jd != num)
                    continue;
                if (jf == 1 && !((num == 0 && jd == 3) || (num == 3 && jd == 0)
                                 || (num == 1 && jd == 2) || (num == 2 && jd == 1)))
                    continue;
                if (jf == 2 && !((num == 0 && jd == 2) || (num == 2 && jd == 0)
                                 || (num == 1 && jd == 3) || (num == 3 && jd == 1)))
                    continue;
            }
            if (t2 == 445) {
                int32_t pi;
                uint8_t bit;
                if (jd != num)
                    continue;
                bit = (uint8_t)((jd == 0 || jd == 1) ? 2 : 1);
                pi = map_find(&s_pixel, key.x, key.y);
                if (pi >= 0)
                    s_pixel.val[pi] = (uint8_t)(s_pixel.val[pi] | bit);
                else if (map_add(&s_pixel, key.x, key.y, bit) != 0)
                    return WR_UNIMP(sim, 801, "_PixelBoxTriggers overflow");
            }
            if (!wr_wire_bit(wu_wc(sim), num2, num3, wire_type))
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
                return WR_UNIMP(sim, 844, "HitWire next overflow");
            if (deq_push_back(&s_wire_dir, (int16_t)jd, 0) != 0)
                return WR_UNIMP(sim, 845, "HitWire dir overflow");
            if (b > 0 && map_add(&s_to_process, point2.x, point2.y, b) != 0)
                return WR_UNIMP(sim, 847, "HitWire _toProcess Add neighbor");
        }
    }
    map_clear(&s_wire_skip);
    map_clear(&s_to_process);
    return TR_TICK_OK;
}

/* Logic gate queues (Wiring._LampsToCheck, _GatesNext, _GatesCurrent,
 * _GatesDone). They drain inside one LogicGatePass, so they are empty at
 * every tick boundary; the sim keeps their counts for the checkpoint.
 * _GatesNext is s_gates[s_gates_next_i], _GatesCurrent the other one (the
 * pass swaps them). Per thread, like the HitWire scratch above. */
static _Thread_local wr_deq_t s_lamps;
static _Thread_local wr_deq_t s_gates[2];
static _Thread_local int s_gates_next_i;
static _Thread_local wr_map_t s_gates_done;

static wr_deq_t *gates_next(void)
{
    return &s_gates[s_gates_next_i];
}

static wr_deq_t *gates_cur(void)
{
    return &s_gates[1 - s_gates_next_i];
}

/* Wiring's queues, maps and teleport slots are per HitWire / LogicGatePass
 * scratch whose C# statics are empty between ticks; a sim load clears
 * them. */
void tr_wiring_reset_process_state(void)
{
    deq_clear(&s_wire_list);
    deq_clear(&s_wire_dir);
    map_clear(&s_wire_skip);
    map_clear(&s_to_process);
    map_clear(&s_pixel);
    memset(s_teleport_save, 0, sizeof(s_teleport_save));
    deq_clear(&s_lamps);
    deq_clear(&s_gates[0]);
    deq_clear(&s_gates[1]);
    s_gates_next_i = 0;
    map_clear(&s_gates_done);
}

static void wr_sync_gate_counts(tr_tick_sim_t *sim)
{
    sim->world.wiring_lamps_to_check = s_lamps.n;
    sim->world.wiring_gates_next = gates_next()->n;
    sim->world.wiring_gates_current = gates_cur()->n;
}

static int wr_enqueue_lamp(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (deq_push_back(&s_lamps, (int16_t)x, (int16_t)y) != 0)
        return WR_UNIMP(sim, 920, "_LampsToCheck overflow");
    wr_sync_gate_counts(sim);
    return TR_TICK_OK;
}

static int wr_front(const wr_deq_t *d, wr_pt_t *out)
{
    if (d->n <= 0)
        return -1;
    *out = d->pts[d->head];
    return 0;
}

/* Wiring.CheckLogicGate Wiring.cs:618. */
static int wr_check_logic_gate(tr_tick_sim_t *sim, int32_t lx, int32_t ly)
{
    tr_world_t *w = wu_w(sim);
    int32_t i;

    if (!wr_in_world(sim, lx, ly, 1))
        return TR_TICK_OK;
    for (i = ly; i < sim->world.max_tiles_y; i++) {
        uint16_t t;
        if (!wu_in_array(w, lx, i) || !wu_active(w, lx, i))
            break;
        t = wu_type(w, lx, i);
        if (t == 420) {
            int32_t di = map_find(&s_gates_done, (int16_t)lx, (int16_t)i);
            int value = di >= 0 && s_gates_done.val[di] != 0;
            int32_t num = wu_frame_y(w, lx, i) / 18;
            int flag = wu_frame_x(w, lx, i) == 18;
            int flag2 = wu_frame_x(w, lx, i) == 36;
            int32_t num2 = 0;
            int32_t num3 = 0;
            int flag3 = 0;
            int flag4;
            int flag5;
            int flag6 = 0;
            int flag7;
            int32_t k;
            int rc;
            if (num < 0)
                break;
            for (k = i - 1; k > 0; k--) {
                if (!wu_in_array(w, lx, k) || !wu_active(w, lx, k) || wu_type(w, lx, k) != 419)
                    break;
                if (wu_frame_x(w, lx, k) == 36) {
                    flag3 = 1;
                    break;
                }
                num2++;
                num3 += wu_frame_x(w, lx, k) == 18;
            }
            switch (num) {
            case 0: flag4 = num2 == num3; break;
            case 2: flag4 = num2 != num3; break;
            case 1: flag4 = num3 > 0; break;
            case 3: flag4 = num3 == 0; break;
            case 4: flag4 = num3 == 1; break;
            case 5: flag4 = num3 != 1; break;
            default: return TR_TICK_OK;
            }
            flag5 = !flag3 && flag2;
            /* Framing.GetTileSafely(lampX, lampY).frameX == 36. */
            if (flag3 && wu_in_array(w, lx, ly) && wu_frame_x(w, lx, ly) == 36)
                flag6 = 1;
            if (!(flag4 != flag || flag5 || flag6))
                break;
            wu_set_frame_x(w, lx, i, (int16_t)(18 * flag4));
            if (flag3)
                wu_set_frame_x(w, lx, i, 36);
            rc = wr_skip(sim, lx, i);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_tick_square_tile_frame(sim, lx, i);
            if (rc != TR_TICK_OK)
                return rc;
            flag7 = !flag3 || flag6;
            if (flag6)
                flag7 = (float)tr_rng_next_double(&sim->main_rand, 682u)
                        < (float)num3 / (float)num2;
            if (flag5)
                flag7 = 0;
            if (flag7) {
                if (!value) {
                    if (deq_push_back(gates_next(), (int16_t)lx, (int16_t)i) != 0)
                        return WR_UNIMP(sim, 692, "_GatesNext overflow");
                    wr_sync_gate_counts(sim);
                    break;
                }
                /* Wiring.cs 710-712: a gate that would re-fire puffs. */
                rc = tr_npc_poof_of_smoke(sim, (float)lx * 16.0f - 10.0f,
                                          (float)i * 16.0f - 10.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            break;
        }
        if (t != 419)
            break;
    }
    return TR_TICK_OK;
}

static int wr_logic_gate_pass(tr_tick_sim_t *sim)
{
    /* Wiring.LogicGatePass Wiring.cs:585. */
    wr_pt_t pt;
    int rc;

    if (gates_cur()->n != 0)
        return TR_TICK_OK;
    map_clear(&s_gates_done);
    while (s_lamps.n > 0) {
        while (s_lamps.n > 0) {
            if (deq_pop_front(&s_lamps, &pt) != 0)
                return WR_UNIMP(sim, 594, "_LampsToCheck Dequeue");
            wr_sync_gate_counts(sim);
            rc = wr_check_logic_gate(sim, pt.x, pt.y);
            if (rc != TR_TICK_OK)
                return rc;
        }
        while (gates_next()->n > 0) {
            wr_deq_t *cur;
            s_gates_next_i = 1 - s_gates_next_i;
            cur = gates_cur();
            wr_sync_gate_counts(sim);
            while (cur->n > 0) {
                int32_t di;
                if (wr_front(cur, &pt) != 0)
                    return WR_UNIMP(sim, 602, "_GatesCurrent Peek");
                di = map_find(&s_gates_done, pt.x, pt.y);
                if (di >= 0 && s_gates_done.val[di]) {
                    (void)deq_pop_front(cur, &pt);
                    wr_sync_gate_counts(sim);
                    continue;
                }
                if (map_add(&s_gates_done, pt.x, pt.y, 1) != 0)
                    return WR_UNIMP(sim, 608, "_GatesDone overflow");
                rc = wr_trip_wire(sim, pt.x, pt.y, 1, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                (void)deq_pop_front(cur, &pt);
                wr_sync_gate_counts(sim);
            }
        }
    }
    map_clear(&s_gates_done);
    if (sim->world.wiring_block_player_teleportation_for_one_iteration)
        sim->world.wiring_block_player_teleportation_for_one_iteration = 0;
    return TR_TICK_OK;
}

/* Wiring.XferWater Wiring.cs 404-445. */
static void wr_set_liq(tr_world_t *w, int32_t x, int32_t y, int amount, int type)
{
    tr_liquid_t *l = &w->liquid[wu_id(w, x, y)];
    if (amount >= 0)
        l->amount = (uint8_t)amount;
    if (type >= 0)
        l->flags = (uint8_t)((l->flags & (uint8_t)~TR_LIQUID_TYPE_MASK) | (uint8_t)type);
    tr_tick_dirty_xy(x, y);
}

static int wr_xfer_water(tr_tick_sim_t *sim)
{
    tr_world_t *w = wu_w(sim);
    int32_t i;
    int32_t k;
    int rc;
    for (i = 0; i < sim->world.wiring_num_in_pump; i++) {
        int32_t ix = sim->world.wiring_in_pump_x[i];
        int32_t iy = sim->world.wiring_in_pump_y[i];
        int liquid;
        int b;
        if (!wu_in_array(w, ix, iy))
            return WR_UNIMP(sim, 408, "XferWater in pump off the map");
        liquid = wu_liq(w, ix, iy);
        if (liquid <= 0)
            continue;
        b = wu_liq_type(w, ix, iy);
        for (k = 0; k < sim->world.wiring_num_out_pump; k++) {
            int32_t ox = sim->world.wiring_out_pump_x[k];
            int32_t oy = sim->world.wiring_out_pump_y[k];
            int liquid2;
            int b2;
            if (!wu_in_array(w, ox, oy))
                return WR_UNIMP(sim, 416, "XferWater out pump off the map");
            liquid2 = wu_liq(w, ox, oy);
            if (liquid2 >= 255)
                continue;
            b2 = wu_liq_type(w, ox, oy);
            if (liquid2 == 0)
                b2 = b;
            if (b2 == b) {
                int num5 = liquid;
                if (num5 + liquid2 > 255)
                    num5 = 255 - liquid2;
                wr_set_liq(w, ox, oy, (uint8_t)(liquid2 + num5), -1);
                wr_set_liq(w, ix, iy, (uint8_t)(wu_liq(w, ix, iy) - num5), -1);
                liquid = wu_liq(w, ix, iy);
                wr_set_liq(w, ox, oy, -1, b);
                rc = tr_tick_square_tile_frame(sim, ox, oy);
                if (rc != TR_TICK_OK)
                    return rc;
                if (wu_liq(w, ix, iy) == 0) {
                    wr_set_liq(w, ix, iy, -1, 0);
                    rc = tr_tick_square_tile_frame(sim, ix, iy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    break;
                }
            }
        }
        rc = tr_tick_square_tile_frame(sim, ix, iy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int wr_trip_wire(tr_tick_sim_t *sim, int32_t left, int32_t top,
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
                if (wr_wire_bit(wu_wc(sim), i, j, color)) {
                    if (deq_push_back(&s_wire_list, (int16_t)i, (int16_t)j) != 0)
                        return WR_UNIMP(sim, 473, "TripWire seed overflow");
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
            rc = wr_hit_wire(sim, color);
            if (rc != TR_TICK_OK)
                return rc;
            if (sim->world.wiring_num_in_pump > 0
                && sim->world.wiring_num_out_pump > 0) {
                rc = wr_xfer_water(sim);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        s_teleport_save[nsave++] = sim->world.wiring_teleport[0];
        s_teleport_save[nsave++] = sim->world.wiring_teleport[1];
    }
    sim->world.wiring_running = 0;
    for (i = 0; i < 8; i += 2) {
        sim->world.wiring_teleport[0] = s_teleport_save[i];
        sim->world.wiring_teleport[1] = s_teleport_save[i + 1];
        if (sim->world.wiring_teleport[0].x >= 0.f
            && sim->world.wiring_teleport[1].x >= 0.f) {
            rc = wr_teleport(sim);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* Wiring.PixelBoxPass Wiring.cs 572: a box hit on both axes flips. */
    for (i = 0; i < s_pixel.n; i++) {
        if (s_pixel.val[i] == 3) {
            int32_t px = s_pixel.pts[i].x;
            int32_t py = s_pixel.pts[i].y;
            wu_set_frame_x(wu_w(sim), px, py, (int16_t)(wu_frame_x(wu_wc(sim), px, py) != 18 ? 18 : 0));
        }
    }
    map_clear(&s_pixel);
    rc = wr_logic_gate_pass(sim);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static int wr_timer_period(int32_t frame_x)
{
    /* Wiring.cs:141. frameX / 18 selects the delay. */
    int32_t num4 = frame_x / 18;
    switch (num4) {
    case 0:
        return 60;
    case 1:
        return 180;
    case 2:
        return 300;
    case 3:
        return 30;
    case 4:
        return 15;
    default:
        return num4;
    }
}

int tr_wiring_update_mech(tr_tick_sim_t *sim)
{
    /* Wiring.UpdateMech Wiring.cs:120. */
    int32_t num;
    int rc;

    if (!sim)
        return TR_TICK_ERR_ARG;
    wr_set_current_user(sim);
    for (num = sim->world.wiring_num_mechs - 1; num >= 0; num--) {
        int32_t num2;
        int32_t num3;
        const tr_world_t *w;
        if (num >= TR_WR_MECH_MAX)
            return WR_UNIMP(sim, 123, "UpdateMech index %d", num);
        sim->world.wiring_mech_time[num]--;
        num2 = sim->world.wiring_mech_x[num];
        num3 = sim->world.wiring_mech_y[num];
        if (!wr_in_world(sim, num2, num3, 1)) {
            sim->world.wiring_num_mechs--;
            continue;
        }
        w = wu_wc(sim);
        if (!wu_in_array(w, num2, num3)) {
            sim->world.wiring_num_mechs--;
            continue;
        }
        if (wu_active(w, num2, num3) && wu_type(w, num2, num3) == 144) {
            if (wu_frame_y(w, num2, num3) == 0) {
                sim->world.wiring_mech_time[num] = 0;
            } else {
                int32_t period = wr_timer_period(wu_frame_x(w, num2, num3));
                if (remainder((double)sim->world.wiring_mech_time[num],
                              (double)period) == 0.0) {
                    sim->world.wiring_mech_time[num] = 18000;
                    rc = wr_trip_wire(sim, num2, num3, 1, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        if (sim->world.wiring_mech_time[num] <= 0) {
            int32_t k;
            w = wu_wc(sim);
            if (wu_active(w, num2, num3) && wu_type(w, num2, num3) == 144)
                wu_set_frame_y(wu_w(sim), num2, num3, 0);
            if (wu_active(wu_wc(sim), num2, num3)
                && wu_type(wu_wc(sim), num2, num3) == 411) {
                /* Wiring.cs 173-191: the detonator pops back up. */
                tr_world_t *ww = wu_w(sim);
                int32_t num7 = num2 - wu_frame_x(ww, num2, num3) % 36 / 18;
                int32_t num8 = num3 - wu_frame_y(ww, num2, num3) % 36 / 18;
                int32_t num9 = 36;
                int32_t ii, jj;
                if (wu_frame_x(ww, num7, num8) >= 36)
                    num9 = -36;
                for (ii = num7; ii < num7 + 2; ii++)
                    for (jj = num8; jj < num8 + 2; jj++)
                        if (wr_in_world(sim, ii, jj, 1))
                            wu_set_frame_x(ww, ii, jj,
                                           (int16_t)(wu_frame_x(ww, ii, jj) + num9));
            }
            for (k = num; k < sim->world.wiring_num_mechs; k++) {
                if (k + 1 >= TR_WR_MECH_MAX)
                    break;
                sim->world.wiring_mech_x[k] = sim->world.wiring_mech_x[k + 1];
                sim->world.wiring_mech_y[k] = sim->world.wiring_mech_y[k + 1];
                sim->world.wiring_mech_time[k] = sim->world.wiring_mech_time[k + 1];
            }
            sim->world.wiring_num_mechs--;
        }
    }
    return TR_TICK_OK;
}

/* libhellstone packs src/world without src/player; the strong definition in
 * player/recall.c wins when the tick driver is linked. */
__attribute__((weak)) int tr_player_teleport(tr_tick_sim_t *sim, tr_tick_player_t *p, float x,
                                             float y, int32_t style)
{
    (void)p;
    (void)x;
    (void)y;
    (void)style;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Player.Teleport outside the tick driver");
}

__attribute__((weak)) int tr_npc_teleport(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float x,
                                          float y, int32_t style, int32_t extra_info)
{
    (void)npc;
    (void)x;
    (void)y;
    (void)style;
    (void)extra_info;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED NPC.Teleport outside the tick driver");
}

int tr_wiring_poke_logic_gate(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Wiring.PokeLogicGate Wiring.cs 317-323 (netMode != 1). */
    int rc = wr_enqueue_lamp(sim, x, y);
    if (rc != TR_TICK_OK)
        return rc;
    return wr_logic_gate_pass(sim);
}

int tr_world_shoot_from_cannon(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t angle,
                               int32_t ammo, int32_t damage, float knock, int32_t owner)
{
    /* WorldGen.ShootFromCannon, fromWire false (Player.ShootFromCannon);
     * only the entity source differs. */
    return wr_shoot_from_cannon(sim, x, y, angle, ammo, damage, knock, owner);
}

/* WorldGen.ToggleGemLock WorldGen.cs 31576-31628. */
int tr_world_toggle_gem_lock(tr_tick_sim_t *sim, int32_t i, int32_t j, int on)
{
    static const int16_t k_gem[7] = { 1526, 1524, 1525, 1523, 1522, 1527, 3643 };
    tr_world_t *w = wu_w(sim);
    int32_t num, num2, num3, num4, k, l;
    int flag;
    int rc;

    if (!wu_in_array(w, i, j) || !wu_active(w, i, j) || wu_type(w, i, j) != 440
        || (wu_frame_y(w, i, j) < 54 && !on))
        return TR_TICK_OK;
    flag = wu_frame_y(w, i, j) >= 54;
    num2 = wu_frame_x(w, i, j) / 54;
    num3 = wu_frame_x(w, i, j) % 54 / 18;
    num4 = wu_frame_y(w, i, j) % 54 / 18;
    num = num2 >= 0 && num2 < 7 ? k_gem[num2] : -1;
    for (k = i - num3; k < i - num3 + 3; k++)
        for (l = j - num4; l < j - num4 + 3; l++) {
            if (!wu_in_array(w, k, l))
                return WR_UNIMP(sim, 31615, "ToggleGemLock off the map");
            wu_set_frame_y(w, k, l, (int16_t)((on ? 54 : 0) + (l - j + num4) * 18));
        }
    if (num != -1 && flag) {
        int32_t slot = -1;
        rc = tr_item_new_item(sim, i * 16, j * 16, 32, 32, num, 1, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = tr_tick_square_tile_frame(sim, i, j);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_wiring_hit_switch(sim, i - num3, j - num4);
}

/* Wiring.MassWireOperationStep Wiring.cs 2722-2799 (placement arms). The
 * tool mode is WiresUI.Settings.ToolMode (a UI static, Red by default and
 * never changed on a tape); the Cutter arm drops items and dust and fails
 * closed. Returns 1 (true), 0 (false: out of wire), -1 (null). */
static int wr_mass_wire_step(tr_tick_sim_t *sim, const tr_tick_player_t *user, int32_t x,
                             int32_t y, int mode, int32_t *wires, int32_t *actuators,
                             int *out)
{
    tr_world_t *w = wu_w(sim);
    static const struct { int flag; uint32_t bit; } k_place[4] = {
        /* Red, Green (wire3), Blue (wire2), Yellow (wire4), in the
         * order Wiring.cs 2734-2768 tests them. */
        {1, TR_STATE_WIRE_RED}, {2, TR_STATE_WIRE_GREEN}, {4, TR_STATE_WIRE_BLUE},
        {8, TR_STATE_WIRE_YELLOW},
    };
    uint32_t *bits;
    int k;

    *out = -1;
    if (!wu_in_world(w, x, y, 1))
        return TR_TICK_OK;
    /* Player.CanDoWireStuffHere Player.cs 39206-39215. */
    if (user) {
        if (!wu_in_world(w, x, y, 0))
            return TR_TICK_OK;
        if (!sim->world.npc_downed_golem_boss && w->wall_type[wu_id(w, x, y)] == 87)
            return TR_TICK_OK;
    }
    if (mode & 32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MassWireOperationStep Cutter Wiring.cs:2771");
    bits = &w->state[wu_id(w, x, y)].bits;
    for (k = 0; k < 4; k++) {
        if ((mode & k_place[k].flag) && (*bits & k_place[k].bit) == 0) {
            if (*wires <= 0) {
                *out = 0;
                return TR_TICK_OK;
            }
            (*wires)--;
            /* WorldGen.PlaceWire*: the bit; the sound is dedServ-silent. */
            *bits |= k_place[k].bit;
            tr_tick_dirty_xy(x, y);
        }
    }
    if ((mode & 16) && (*bits & TR_STATE_ACTUATOR) == 0) {
        if (*actuators <= 0) {
            *out = 0;
            return TR_TICK_OK;
        }
        (*actuators)--;
        *bits |= TR_STATE_ACTUATOR;
        tr_tick_dirty_xy(x, y);
    }
    *out = 1;
    return TR_TICK_OK;
}

static int wr_sign(int32_t v)
{
    return (v > 0) - (v < 0);
}

int tr_wiring_mass_wire_operation(tr_tick_sim_t *sim, int32_t psx, int32_t psy, int32_t pex,
                                  int32_t pey, tr_tick_player_t *master, int mode)
{
    /* Wiring.MassWireOperation Wiring.cs 347-376 and
     * Wiring.MassWireOperationInner Wiring.cs 2636-2720. */
    int32_t wires = 0, actuators = 0, used_w, used_a;
    int32_t num = wr_sign(pex - psx), num2 = wr_sign(pey - psy);
    int32_t ptx = 0, pty = 0, a, b, step, i;
    int dir = master->direction == 1;
    int stop = 0, r;
    int32_t *cache = sim->world.item_cached_item_spawns_by_type;

    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "MassWireOperation without a world");
    for (i = 0; i < 58; i++) {
        if (master->inventory[i].type == 530)
            wires += master->inventory[i].stack;
        if (master->inventory[i].type == 849)
            actuators += master->inventory[i].stack;
    }
    used_w = wires;
    used_a = actuators;
    /* Item.StartCachingType(530 / 849) Item.cs 921-925. */
    if (cache[530] == -1)
        cache[530] = 0;
    if (cache[849] == -1)
        cache[849] = 0;
    if (dir) {
        ptx = psx;
        a = psy;
        b = pey;
        step = num2;
    } else {
        pty = psy;
        a = psx;
        b = pex;
        step = num;
    }
    for (i = a; i != b; i += step) {
        if (dir)
            pty = i;
        else
            ptx = i;
        TR_TRY(wr_mass_wire_step(sim, master, ptx, pty, mode, &wires, &actuators, &r));
        if (r == 0) {
            stop = 1;
            break;
        }
    }
    if (dir) {
        pty = pey;
        a = psx;
        b = pex;
        step = num;
    } else {
        ptx = pex;
        a = psy;
        b = pey;
        step = num2;
    }
    for (i = a; !stop && i != b; i += step) {
        if (!dir)
            pty = i;
        else
            ptx = i;
        TR_TRY(wr_mass_wire_step(sim, master, ptx, pty, mode, &wires, &actuators, &r));
        if (r == 0) {
            stop = 1;
            break;
        }
    }
    if (!stop)
        TR_TRY(wr_mass_wire_step(sim, master, pex, pey, mode, &wires, &actuators, &r));
    /* Item.DropCache Item.cs 936-953: only the Cutter arm caches drops. */
    if (cache[530] > 0 || cache[849] > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MassWireOperation DropCache Item.cs:936");
    cache[530] = -1;
    cache[849] = -1;
    /* Player.ConsumeItem(530 / 849) per wire and actuator used (Wiring.cs 370-376,
     * Player.cs 7400-7421): the first stack each time. */
    used_w -= wires;
    used_a -= actuators;
    for (i = 0; i < used_w + used_a; i++) {
        int32_t t = i < used_w ? 530 : 849, s;
        for (s = 0; s < 58; s++) {
            if (master->inventory[s].stack > 0 && master->inventory[s].type == t) {
                master->inventory[s].stack--;
                if (master->inventory[s].stack <= 0) {
                    /* Item.SetDefaults() (Player.cs 7417), then Item.cs 48331-48334
                     * 's reservation for the local player. */
                    TR_TRY(tr_item_set_defaults_in_place(sim,&master->inventory[s], 0));
                    master->inventory[s].player_index_the_item_is_reserved_for =
                        (sim->world.net_mode == 1 || sim->world.net_mode == 2)
                            ? 255 : sim->world.my_player;
                }
                break;
            }
        }
    }
    return TR_TICK_OK;
}
