/* ocean/luminite/prog_aim.c - feet-anchored aim table for prog_teacher.h.
 *
 * hellstone/tests/prog_teacher.h (the scripted progression teacher used by the
 * dagger_path online DAgger collector in luminite.h) calls
 * tr_prog_aim_offset(), which libhellstone_env.so builds -fvisibility=hidden
 * and does not export. This is a verbatim copy of k_pg_aim and
 * tr_prog_aim_offset from hellstone/src/tick/prog_env.c; the env itself still
 * decodes act[3] with its own copy, so a drift here would only mislabel aims
 * (keep the two tables identical). */
#include <stdint.h>

#include "terraria/prog_env.h"

_Static_assert(TR_PROG_AIM_COUNT == 16, "prog_env.h aim table size changed: resync prog_aim.c");

static const int8_t k_lum_pg_aim[TR_PROG_AIM_COUNT][2] = {
    { 1, -1}, { 2, -1}, {-1, -1}, {-2, -1},
    { 0,  0}, { 1,  0}, {-1,  0},
    { 1, -2}, {-1, -2}, { 2, -2}, {-2, -2},
    { 0, -4}, { 1, -3}, {-1, -3},
    { 3, -1}, {-3, -1}
};

void tr_prog_aim_offset(int32_t aim, int32_t *dx, int32_t *dy)
{
    if (aim < 0)
        aim = 0;
    if (aim >= TR_PROG_AIM_COUNT)
        aim = TR_PROG_AIM_COUNT - 1;
    if (dx)
        *dx = k_lum_pg_aim[aim][0];
    if (dy)
        *dy = k_lum_pg_aim[aim][1];
}
