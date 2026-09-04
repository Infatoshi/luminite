#include <stdio.h>

#include "terraria/npc/npc.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/tick_driver.h"

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

int main(void)
{
    static const int32_t types[] = {
        3, 21, 26, 27, 28, 31, 44, 47, 52, 53, 67, 73, 77, 78, 79, 80, 104,
        109, 110, 111, 120, 132, 140, 159, 161, 162, 163, 164, 166, 167, 168,
        181, 185, 186, 187, 188, 189, 196, 197, 198, 199, 200, 201, 202, 203,
        206, 212, 213, 214, 215, 216, 217, 218, 219, 220, 223, 236, 239, 243,
        251, 254, 255, 257, 258, 269, 270, 271, 272, 273, 274, 275, 276, 277,
        278, 279, 280, 287, 290, 291, 292, 293, 294, 295, 296, 305, 306, 307,
        308, 309, 310, 311, 312, 313, 314, 319, 320, 321, 322, 323, 324, 326,
        331, 332, 338, 339, 340, 342, 343, 348, 349, 350, 351, 379, 380, 381,
        382, 383, 385, 386, 389, 391, 409, 411, 415, 419, 424, 425, 426, 427,
        428, 429, 430, 431, 432, 433, 434, 435, 436, 449, 450, 451, 452, 460,
        461, 462, 463, 464, 466, 468, 469, 470, 471, 480, 481, 482, 489, 494,
        495, 498, 499, 500, 501, 502, 503, 504, 505, 506, 508, 518, 520, 524,
        525, 526, 527, 528, 529, 530, 532, 534, 536, 580, 582, 586, 590, 591,
        624, 630, 631, 632, 635
    };
    size_t i;
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    check(sizeof(types) / sizeof(types[0]) == 190, "census style-3 type count");
    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        check(tr_npc_style3_supported_type(types[i]), "supported type");
    check(!tr_npc_style3_supported_type(0), "type 0 closed");
    check(!tr_npc_style3_supported_type(1), "type 1 closed");
    check(!tr_npc_style3_supported_type(37), "type 37 closed");
    check(!tr_npc_style3_supported_type(687), "type 687 closed");
    check(!tr_npc_style3_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "npc body");
    rc = tr_tick_phase_run(NULL, "npc[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_style3_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_style3_test types=190\n");
    return 0;
}
