/* NPC slot lifecycle: GetAvailableNPCSlot, EncourageDespawn, CheckActive.
 * Oracle: NPC.cs 1439-1453, 59120-59351, 65284-65305. */

#include "terraria/npc/npc.h"

#include "terraria/numeric.h"
#include "terraria/tables/npc_sets.h"

#include <math.h>

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static int doesnt_despawn_to_inactivity(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.DoesntDespawnToInactivity. NPC.cs 59120-59219. */
    switch (type) {
    case 8:
    case 9:
    case 11:
    case 12:
    case 14:
    case 15:
    case 36:
    case 40:
    case 41:
    case 88:
    case 89:
    case 90:
    case 91:
    case 92:
    case 96:
    case 97:
    case 99:
    case 100:
    case 113:
    case 114:
    case 115:
    case 118:
    case 119:
    case 128:
    case 129:
    case 130:
    case 131:
    case 134:
    case 135:
    case 136:
    case 246:
    case 247:
    case 248:
    case 249:
    case 263:
    case 267:
    case 328:
    case 379:
    case 380:
    case 392:
    case 393:
    case 394:
    case 396:
    case 397:
    case 398:
    case 400:
    case 422:
    case 437:
    case 438:
    case 439:
    case 440:
    case 488:
    case 492:
    case 493:
    case 507:
    case 517:
    case 548:
    case 549:
    case 551:
    case 564:
    case 565:
        return 1;
    case 139:
        return (type >= 0 && type < 688 && sim->world.npc_npcs_found_for_check_active[134])
            ? 1 : 0;
    case 552:
    case 553:
    case 554:
    case 555:
    case 556:
    case 557:
    case 558:
    case 559:
    case 560:
    case 561:
    case 562:
    case 563:
    case 566:
    case 567:
    case 568:
    case 569:
    case 570:
    case 571:
    case 572:
    case 573:
    case 574:
    case 575:
    case 576:
    case 577:
    case 578:
        return (sim->world.npc_npcs_found_for_check_active[548]) ? 1 : 0;
    default:
        return 0;
    }
}

static int lady_bug_luck(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t plr, int gold)
{
    /* NPC.LadyBugLuck. NPC.cs 65997-66018. */
    tr_tick_player_t *pl;
    float dx;
    float dy;
    float len;
    double x;
    int32_t num2;
    const int32_t good = 43200;

    if (npc->release_owner != 255)
        return TR_TICK_OK;
    if (plr < 0 || plr >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_OK;
    pl = &sim->players[plr];
    if (pl->lady_bug_luck_time_left < 0.0)
        return TR_TICK_OK;
    dx = npc->position.x + (float)(npc->width / 2) - (pl->position.x + (float)(pl->width / 2));
    dy = npc->position.y + (float)(npc->height / 2) - (pl->position.y + (float)(pl->height / 2));
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    len = (float)sqrt((double)((dx * dx) + (dy * dy)));
    if (!(len < 800.0f))
        return TR_TICK_OK;
    if (len < 30.0f) {
        dx = 0.0f;
        dy = 0.0f;
        len = 0.0f;
    } else {
        len = (float)sqrt((double)((dx * dx) + (dy * dy)));
    }
    x = 1.0 - (double)len / 800.0;
    x = pow(x, 6.0);
    num2 = tr_f64_to_i32((double)good * x);
    if (gold)
        num2 *= 2;
    if ((double)num2 > pl->lady_bug_luck_time_left) {
        pl->lady_bug_luck_time_left = (double)num2;
        pl->luck_needs_sync = 1;
    }
    return TR_TICK_OK;
}

static void check_active_worm_segments(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num;
    int32_t guard;

    /* NPC.CheckActive_WormSegments. NPC.cs 59329-59351. */
    if (npc->ai_style != 6)
        return;
    num = tr_f32_to_i32(npc->ai[0]);
    guard = 0;
    while (num != npc->who_am_i && num > 0 && num < TR_TICK_CS_MAX_NPCS
           && guard < TR_TICK_CS_MAX_NPCS) {
        tr_tick_npc_t *seg;

        guard++;
        if (num >= sim->npc_count || num >= TR_TICK_SIM_NPC_CAP)
            break;
        seg = &sim->npcs[num];
        if (seg->active && seg->ai_style == 6) {
            seg->active = 0;
            if (sim->world.net_mode == 2) {
                seg->life = 0;
                seg->net_skip = -1;
            }
            num = tr_f32_to_i32(seg->ai[0]);
            continue;
        }
        break;
    }
}

void tr_npc_encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (!npc)
        return;
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

void tr_npc_discourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.DiscourageDespawn. NPC.cs 1447-1453. */
    if (!npc)
        return;
    if (npc->time_left < despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 0;
}

int32_t tr_npc_get_available_slot(tr_tick_sim_t *sim, int32_t type, int32_t start_index)
{
    int from_last;
    int32_t t;
    int32_t num2;
    int32_t i;

    /* NPC.GetAvailableNPCSlot. NPC.cs 65284-65305. Main.maxNPCs is 200. */
    if (!sim)
        return -1;
    from_last = (type >= 0 && tr_npc_sets_spawn_from_last_empty_slot(type)) ? 1 : 0;
    t = TR_TICK_CS_MAX_NPCS;
    num2 = 1;
    if (from_last) {
        int32_t tmp;
        t--;
        tmp = start_index;
        start_index = t;
        t = tmp;
        num2 = -1;
    }
    for (i = start_index; i != t; i += num2) {
        if (i < 0 || i >= TR_TICK_CS_MAX_NPCS || i >= TR_TICK_SIM_NPC_CAP)
            break;
        if (i >= sim->npc_count || !sim->npcs[i].active)
            return i;
    }
    for (i = start_index; i != t; i += num2) {
        if (i < 0 || i >= TR_TICK_CS_MAX_NPCS || i >= TR_TICK_SIM_NPC_CAP)
            break;
        if (i < sim->npc_count && sim->npcs[i].can_be_replaced_by_other_npcs)
            return i;
    }
    return -1;
}

int tr_npc_check_active(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag;
    int flag2 = 0;
    int32_t i;
    int32_t n;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t r2x;
    int32_t r2y;
    int32_t r2w;
    int32_t r2h;
    int32_t ax;
    int32_t ay;
    int32_t sw;
    int32_t sh;

    /* CheckActive. NPC.cs 59222-59326. */
    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "CheckActive has no sim");
    if (!npc->active)
        return TR_TICK_OK;
    if (doesnt_despawn_to_inactivity(sim, npc->type))
        return TR_TICK_OK;
    if (npc->town_npc) {
        /* AddIntoPlayersTownNPCSlots. NPC.cs 59353-59359. */
        rx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)
                           - (float)sim->world.npc_town_range_x);
        ry = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)
                           - (float)sim->world.npc_town_range_y);
        rw = sim->world.npc_town_range_x * 2;
        rh = sim->world.npc_town_range_y * 2;
        n = sim->player_count;
        if (n > TR_TICK_SIM_PLAYER_CAP)
            n = TR_TICK_SIM_PLAYER_CAP;
        for (i = 0; i < n && i < TR_TICK_CS_MAX_PLAYERS; i++) {
            tr_tick_player_t *pl = &sim->players[i];
            int32_t hx;
            int32_t hy;
            if (!pl->active)
                continue;
            hx = tr_f32_to_i32(pl->position.x);
            hy = tr_f32_to_i32(pl->position.y);
            if (rect_intersects(rx, ry, rw, rh, hx, hy, pl->width, pl->height))
                pl->town_npcs += npc->npc_slots;
        }
        return TR_TICK_OK;
    }
    ax = sim->world.npc_active_range_x;
    ay = sim->world.npc_active_range_y;
    sw = sim->world.npc_s_width;
    sh = sim->world.npc_s_height;
    flag = tr_npc_sets_doesnt_despawn_to_inactivity_and_counts_npcslots(npc->type);
    rx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2) - (float)ax);
    ry = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2) - (float)ay);
    rw = ax * 2;
    rh = ay * 2;
    r2x = tr_f32_to_i32((float)((double)(npc->position.x + (float)(npc->width / 2))
                                - (double)sw * 0.5 - (double)npc->width));
    r2y = tr_f32_to_i32((float)((double)(npc->position.y + (float)(npc->height / 2))
                                - (double)sh * 0.5 - (double)npc->height));
    r2w = sw + npc->width * 2;
    r2h = sh + npc->height * 2;
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n && i < TR_TICK_CS_MAX_PLAYERS; i++) {
        tr_tick_player_t *pl = &sim->players[i];
        int32_t hx;
        int32_t hy;
        if (!pl->active)
            continue;
        hx = tr_f32_to_i32(pl->position.x);
        hy = tr_f32_to_i32(pl->position.y);
        if (rect_intersects(rx, ry, rw, rh, hx, hy, pl->width, pl->height)) {
            flag2 = 1;
            if (npc->type != 25 && npc->type != 30 && npc->type != 33
                && npc->release_owner == 255 && npc->life_max > 0) {
                if (sim->world.slime_rain && npc->type >= 0 && npc->type < 688
                    && sim->world.slime_rain_npc[npc->type])
                    pl->nearby_active_npcs += npc->npc_slots * sim->world.slime_rain_npc_slots;
                else
                    pl->nearby_active_npcs += npc->npc_slots;
            }
        }
        if (flag)
            continue;
        if (rect_intersects(r2x, r2y, r2w, r2h, hx, hy, pl->width, pl->height)) {
            npc->time_left = sim->world.npc_active_time;
            npc->despawn_encouraged = 0;
            /* NPC.cs 59263-59264. Local player luck from nearby ladybugs. */
            if (i == sim->world.my_player && (npc->type == 604 || npc->type == 605)) {
                int rc = lady_bug_luck(sim, npc, i, npc->type == 605);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (npc->boss)
            flag2 = 1;
        /* Worm heads and multi-segment bosses stay active. NPC.cs 59271-59289. */
        switch (npc->type) {
        case 7:
        case 10:
        case 13:
        case 35:
        case 36:
        case 39:
        case 87:
        case 127:
        case 128:
        case 129:
        case 130:
        case 131:
        case 392:
        case 393:
        case 394:
        case 491:
        case 492:
            flag2 = 1;
            break;
        case 399:
            /* Martian Probe. NPC.cs 59290-59294. */
            if (npc->ai[0] == 2.0f || npc->ai[0] == 1.0f)
                npc->time_left = sim->world.npc_active_time;
            flag2 = 1;
            break;
        case 583:
        case 584:
        case 585:
            /* Fairies at night. NPC.cs 59295-59302. */
            if (!sim->world.day_time && npc->ai[2] == 0.0f) {
                flag2 = 1;
                npc->time_left = sim->world.npc_active_time;
            }
            break;
        default:
            break;
        }
    }
    if (flag)
        return TR_TICK_OK;
    npc->time_left--;
    if (npc->time_left <= 0)
        flag2 = 0;
    if (!flag2 && sim->world.net_mode != 1) {
        sim->world.npc_no_spawn_cycle = 1;
        npc->active = 0;
        if (sim->world.net_mode == 2) {
            npc->net_skip = -1;
            npc->life = 0;
        }
        if (npc->extra_value > 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented RevengeManager.CacheEnemy NPC.cs 59323");
        }
        check_active_worm_segments(sim, npc);
    }
    return TR_TICK_OK;
}
