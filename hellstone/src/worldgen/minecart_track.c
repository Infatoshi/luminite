/* Minecart.Initialize / PlaceTrack / FrameTrack. Minecart.cs 57-482, 840-1019,
 * 1021-1043, 1313-1332, 1452-1464. */

#include "terraria/worldgen_minecart.h"

#include <pthread.h>
#include <string.h>

#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"

enum { TR_MINECART_FRAMES = 36, TR_MINECART_LOOKUPS = 64 };

/* Minecart.Initialize tables: built once from constants under g_once
 * (thread-safe), then read only; identical in every run. */
static pthread_once_t g_once = PTHREAD_ONCE_INIT;
static int g_left[TR_MINECART_FRAMES];
static int g_right[TR_MINECART_FRAMES];
static int g_track_type[TR_MINECART_FRAMES];
static int g_boost_left[TR_MINECART_FRAMES];
static int g_switch_len[TR_MINECART_LOOKUPS];
static int g_switch[TR_MINECART_LOOKUPS][TR_MINECART_FRAMES];
static int16_t g_first_pressure;
static int16_t g_first_left_boost;
static int16_t g_first_right_boost;

static void minecart_build(void)
{
    int num;
    int num23;
    int num24;
    int num25;
    int num26;
    int num27;
    int num28;
    int num29;
    int num30;
    int num31;
    int array3[TR_MINECART_FRAMES];

    memset(g_left, 0, sizeof(g_left));
    memset(g_right, 0, sizeof(g_right));
    memset(g_track_type, 0, sizeof(g_track_type));
    memset(g_boost_left, 0, sizeof(g_boost_left));
    memset(g_switch_len, 0, sizeof(g_switch_len));
    num = 0;
    g_left[num] = -1;
    g_right[num] = -1;
    num++;
    g_left[num] = 1;
    g_right[num] = 1;
    num++;
    g_left[num] = -1;
    g_right[num] = 1;
    num++;
    g_left[num] = 1;
    g_right[num] = -1;
    num++;
    g_left[num] = 2;
    g_right[num] = 1;
    num++;
    g_left[num] = 1;
    g_right[num] = 2;
    num++;
    g_left[num] = 1;
    g_right[num] = 0;
    num++;
    g_left[num] = 0;
    g_right[num] = 1;
    num++;
    g_left[num] = 0;
    g_right[num] = 2;
    num++;
    g_left[num] = 2;
    g_right[num] = 0;
    num++;
    g_left[num] = 2;
    g_right[num] = -1;
    num++;
    g_left[num] = -1;
    g_right[num] = 2;
    num++;
    g_left[num] = 0;
    g_right[num] = -1;
    num++;
    g_left[num] = -1;
    g_right[num] = 0;
    num++;
    g_left[num] = -1;
    g_right[num] = 1;
    num++;
    g_left[num] = 1;
    g_right[num] = -1;
    num++;
    g_left[num] = 2;
    g_right[num] = -1;
    num++;
    g_left[num] = -1;
    g_right[num] = 2;
    num++;
    g_left[num] = 0;
    g_right[num] = -1;
    num++;
    g_left[num] = -1;
    g_right[num] = 0;
    num++;
    g_left[num] = -1;
    g_right[num] = -1;
    g_track_type[num] = 1;
    num++;
    g_left[num] = 1;
    g_right[num] = 1;
    g_track_type[num] = 1;
    num++;
    g_left[num] = -1;
    g_right[num] = 1;
    g_track_type[num] = 1;
    num++;
    g_left[num] = 1;
    g_right[num] = -1;
    g_track_type[num] = 1;
    num++;
    g_left[num] = -1;
    g_right[num] = 1;
    num++;
    g_left[num] = 1;
    g_right[num] = -1;
    num++;
    g_left[num] = 2;
    g_right[num] = -1;
    num++;
    g_left[num] = -1;
    g_right[num] = 2;
    num++;
    g_left[num] = 0;
    g_right[num] = -1;
    num++;
    g_left[num] = -1;
    g_right[num] = 0;
    num++;
    g_left[num] = 1;
    g_right[num] = 1;
    g_track_type[num] = 2;
    g_boost_left[num] = 0;
    num++;
    g_left[num] = 1;
    g_right[num] = 1;
    g_track_type[num] = 2;
    g_boost_left[num] = 1;
    num++;
    g_left[num] = 0;
    g_right[num] = 2;
    g_track_type[num] = 2;
    g_boost_left[num] = 0;
    num++;
    g_left[num] = 2;
    g_right[num] = 0;
    g_track_type[num] = 2;
    g_boost_left[num] = 1;
    num++;
    g_left[num] = 0;
    g_right[num] = 2;
    g_track_type[num] = 2;
    g_boost_left[num] = 1;
    num++;
    g_left[num] = 2;
    g_right[num] = 0;
    g_track_type[num] = 2;
    g_boost_left[num] = 0;
    num++;
    (void)num;

    for (num23 = 0; num23 < TR_MINECART_LOOKUPS; num23++) {
        num24 = 0;
        for (num25 = 1; num25 < 256; num25 <<= 1) {
            if ((num23 & num25) == num25)
                num24++;
        }
        num26 = 0;
        for (num27 = 0; num27 < TR_MINECART_FRAMES; num27++) {
            array3[num27] = -1;
            num28 = 0;
            switch (g_left[num27]) {
            case 0:
                num28 |= 1;
                break;
            case 1:
                num28 |= 2;
                break;
            case 2:
                num28 |= 4;
                break;
            default:
                break;
            }
            switch (g_right[num27]) {
            case 0:
                num28 |= 8;
                break;
            case 1:
                num28 |= 0x10;
                break;
            case 2:
                num28 |= 0x20;
                break;
            default:
                break;
            }
            if (num24 < 2) {
                if (num23 != num28)
                    continue;
            } else if (num28 == 0 || (num23 & num28) != num28) {
                continue;
            }
            array3[num27] = num27;
            num26++;
        }
        if (num26 == 0)
            continue;
        num29 = 0;
        for (num30 = 0; num30 < TR_MINECART_FRAMES; num30++) {
            if (array3[num30] != -1) {
                g_switch[num23][num29] = array3[num30];
                num29++;
            }
        }
        g_switch_len[num23] = num26;
    }

    g_first_pressure = -1;
    g_first_left_boost = -1;
    g_first_right_boost = -1;
    for (num31 = 0; num31 < TR_MINECART_FRAMES; num31++) {
        switch (g_track_type[num31]) {
        case 1:
            if (g_first_pressure == -1)
                g_first_pressure = (int16_t)num31;
            break;
        case 2:
            if (g_boost_left[num31]) {
                if (g_first_left_boost == -1)
                    g_first_left_boost = (int16_t)num31;
            } else if (g_first_right_boost == -1) {
                g_first_right_boost = (int16_t)num31;
            }
            break;
        default:
            break;
        }
    }
}

void tr_worldgen_minecart_init(void)
{
    pthread_once(&g_once, minecart_build);
}

/* Minecart.PlaceTrack Minecart.cs 1313-1332 */
int tr_worldgen_minecart_place_track(tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y, int32_t style)
{
    tr_world_t *w;
    size_t id;

    tr_worldgen_minecart_init();
    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = 314;
    w->state[id].frame_y = -1;
    switch (style) {
    case 0:
        w->state[id].frame_x = -1;
        break;
    case 1:
        w->state[id].frame_x = g_first_pressure;
        break;
    case 2:
        w->state[id].frame_x = g_first_left_boost;
        break;
    case 3:
        w->state[id].frame_x = g_first_right_boost;
        break;
    default:
        w->state[id].frame_x = -1;
        break;
    }
    return TR_WG_OK;
}

/* Minecart.GetNearbyTilesSetLookupIndex Minecart.cs 1021-1043 */
static int nearby_lookup(const tr_world_t *w, int32_t i, int32_t j)
{
    int num = 0;

    if (tr_worldgen_tile_in_array(w, i - 1, j - 1)
        && w->tile_type[tr_tile_id(w, i - 1, j - 1)] == 314)
        num++;
    if (tr_worldgen_tile_in_array(w, i - 1, j)
        && w->tile_type[tr_tile_id(w, i - 1, j)] == 314)
        num += 2;
    if (tr_worldgen_tile_in_array(w, i - 1, j + 1)
        && w->tile_type[tr_tile_id(w, i - 1, j + 1)] == 314)
        num += 4;
    if (tr_worldgen_tile_in_array(w, i + 1, j - 1)
        && w->tile_type[tr_tile_id(w, i + 1, j - 1)] == 314)
        num += 8;
    if (tr_worldgen_tile_in_array(w, i + 1, j)
        && w->tile_type[tr_tile_id(w, i + 1, j)] == 314)
        num += 16;
    if (tr_worldgen_tile_in_array(w, i + 1, j + 1)
        && w->tile_type[tr_tile_id(w, i + 1, j + 1)] == 314)
        num += 32;
    return num;
}

int tr_worldgen_minecart_track_type(int32_t frame)
{
    tr_worldgen_minecart_init();
    if (frame < 0 || frame >= TR_MINECART_FRAMES)
        return -1;
    return g_track_type[frame];
}

int tr_worldgen_minecart_frame_track(tr_worldgen_sim_t *sim, int32_t i,
                                     int32_t j, int pound, int mute)
{
    tr_world_t *w;
    size_t id;
    int nearby;
    int num;
    int num2;
    int num3;
    int num4;
    int num5;
    int k;
    int *array;
    int alen;
    int num6;
    int num7;
    int flag;
    int num8;
    int flag2;
    int flag3;
    int flag4;
    int m;
    int rc;

    tr_worldgen_minecart_init();
    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (!tr_worldgen_tile_in_array(w, i, j))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, i, j);
    if (mute && w->tile_type[id] != 314)
        return 0;
    nearby = nearby_lookup(w, i, j);
    num = (int)w->state[id].frame_x;
    num2 = (int)w->state[id].frame_y;
    num3 = (num >= 0 && num < TR_MINECART_FRAMES) ? g_track_type[num] : 0;
    num4 = -1;
    num5 = -1;
    if (g_switch_len[nearby] == 0) {
        if (pound)
            return 0;
        w->state[id].frame_x = 0;
        w->state[id].frame_y = -1;
        return 0;
    }
    array = g_switch[nearby];
    alen = g_switch_len[nearby];
    if (!pound) {
        num6 = -1;
        num7 = -1;
        flag = 0;
        for (k = 0; k < alen; k++) {
            num8 = array[k];
            if (num2 == array[k])
                num5 = k;
            if (g_track_type[num8] != num3)
                continue;
            if (g_left[num8] == -1 || g_right[num8] == -1) {
                if (num == array[k]) {
                    num4 = k;
                    flag = 1;
                }
                if (num6 == -1)
                    num6 = k;
            } else {
                if (num == array[k]) {
                    num4 = k;
                    flag = 0;
                }
                if (num7 == -1)
                    num7 = k;
            }
        }
        if (num7 != -1) {
            if (num4 == -1 || flag)
                num4 = num7;
        } else {
            if (num4 == -1) {
                switch (num3) {
                case 2:
                    return 0;
                case 1:
                    return 0;
                default:
                    break;
                }
                num4 = num6;
            }
            num5 = -1;
        }
    } else {
        for (k = 0; k < alen; k++) {
            if (num == array[k])
                num4 = k;
            if (num2 == array[k])
                num5 = k;
        }
        {
            int num9 = 0;
            int num10 = 0;

            for (m = 0; m < alen; m++) {
                if (g_track_type[array[m]] == num3) {
                    if (g_left[array[m]] == -1 || g_right[array[m]] == -1)
                        num10++;
                    else
                        num9++;
                }
            }
            if (num9 < 2 && num10 < 2)
                return 0;
            flag2 = num9 == 0;
            flag3 = 0;
            if (!flag2) {
                while (!flag3) {
                    num5++;
                    if (num5 >= alen) {
                        num5 = -1;
                        break;
                    }
                    if ((g_left[array[num5]] != g_left[array[num4]]
                         || g_right[array[num5]] != g_right[array[num4]])
                        && g_track_type[array[num5]] == num3
                        && g_left[array[num5]] != -1
                        && g_right[array[num5]] != -1)
                        flag3 = 1;
                }
            }
            if (!flag3) {
                do {
                    num4++;
                    if (num4 >= alen) {
                        num4 = -1;
                        do {
                            num4++;
                        } while (g_track_type[array[num4]] != num3
                                 || (g_left[array[num4]] == -1
                                     || g_right[array[num4]] == -1) != flag2);
                        break;
                    }
                } while (g_track_type[array[num4]] != num3
                         || (g_left[array[num4]] == -1
                             || g_right[array[num4]] == -1) != flag2);
            }
        }
    }

    flag4 = 0;
    switch (num4) {
    case -2:
        if ((int)w->state[id].frame_x != (int)g_first_pressure)
            flag4 = 1;
        break;
    case -1:
        if ((int)w->state[id].frame_x != 0)
            flag4 = 1;
        break;
    default:
        if ((int)w->state[id].frame_x != array[num4])
            flag4 = 1;
        break;
    }
    if (num5 == -1) {
        if ((int)w->state[id].frame_y != -1)
            flag4 = 1;
    } else if ((int)w->state[id].frame_y != array[num5]) {
        flag4 = 1;
    }
    switch (num4) {
    case -2:
        w->state[id].frame_x = g_first_pressure;
        break;
    case -1:
        w->state[id].frame_x = 0;
        break;
    default:
        w->state[id].frame_x = (int16_t)array[num4];
        break;
    }
    if (num5 == -1)
        w->state[id].frame_y = -1;
    else
        w->state[id].frame_y = (int16_t)array[num5];
    if (pound && flag4 && !mute) {
        rc = tr_worldgen_kill_tile_basic(sim, i, j);
        if (rc < 0)
            return rc;
    }
    return 1;
}
