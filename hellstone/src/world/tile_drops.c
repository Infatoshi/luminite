/* WorldGen.KillTile_GetItemDrops / KillWall_GetItemDrops.
 * Oracle: WorldGen.cs 46605-48643 and 43730-44388.
 * includeLargeObjectDrops is false on WorldGen.KillTile_DropItems.
 */

#include "terraria/world/tile_drops.h"

#include "world_update_priv.h"

#include "terraria/item/item.h"
#include "terraria/npc/npc.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/tile_sets.h"

static int32_t player_for_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Player.FindClosest Player.cs:3342. Manhattan from tile center. */
    int32_t result = 0;
    int32_t i;
    float best = -1.0f;
    float cx = (float)(x * 16 + 8);
    float cy = (float)(y * 16 + 8);

    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        if (sim->players[i].active) {
            result = i;
            break;
        }
    }
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        float d;
        if (!p->active || p->dead)
            continue;
        d = (p->position.x + (float)(p->width / 2) - cx);
        if (d < 0.0f)
            d = -d;
        {
            float dy = p->position.y + (float)(p->height / 2) - cy;
            if (dy < 0.0f)
                dy = -dy;
            d += dy;
        }
        if (best < 0.0f || d < best) {
            best = d;
            result = i;
        }
    }
    return result;
}

static int harvestable_herb_with_seed(const tr_tick_sim_t *sim, int32_t type,
                                      int32_t style)
{
    /* WorldGen.IsHarvestableHerbWithSeed WorldGen.cs 48662-48691. */
    int result = 0;

    if (type != 83 && type != 84)
        return 0;
    if (type == 84)
        result = 1;
    if (style == 0 && sim->world.day_time)
        result = 1;
    if (style == 1 && !sim->world.day_time)
        result = 1;
    if (style == 3 && !sim->world.day_time
        && (sim->world.blood_moon || sim->world.moon_phase == 0))
        result = 1;
    if (style == 4 && (sim->world.raining || sim->world.cloud_alpha > 0.0f))
        result = 1;
    if (style == 5 && !sim->world.raining && sim->world.day_time
        && sim->world.time > 40500.0)
        result = 1;
    return result;
}

static int should_drop_seeds(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.KillTile_ShouldDropSeeds WorldGen.cs 48695-48708. */
    int32_t slot;
    int32_t i;

    if (wu_main(sim, 2, 48697u) != 0)
        return 0;
    slot = player_for_tile(sim, x, y);
    if (slot < 0 || slot >= sim->player_count || slot >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    for (i = 0; i < 58; i++) {
        int32_t itype = sim->players[slot].inventory[i].type;

        if (sim->players[slot].inventory[i].stack > 0
            && tr_item_sets_drop_seeds_if_in_inventory(itype))
            return 1;
    }
    return 0;
}

static void set_gem_tree_drops(tr_tick_sim_t *sim, int32_t gem_type,
                               int32_t seed_type, int32_t frame_x,
                               int32_t frame_y, int32_t *drop_item,
                               int32_t *secondary_item)
{
    /* WorldGen.SetGemTreeDrops WorldGen.cs 48645-48653. */
    if (wu_main(sim, 10, 48647u) == 0)
        *drop_item = gem_type;
    else
        *drop_item = 3;
    if (frame_x >= 22 && frame_y >= 198 && wu_main(sim, 2, 48652u) == 0)
        *secondary_item = seed_type;
}

static int tree_drops(tr_tick_sim_t *sim, int32_t x, int32_t y,
                      int32_t frame_x, int32_t frame_y, int32_t *drop_item,
                      int32_t *drop_stack, int32_t *secondary_item)
{
    /* KillTile_GetTreeDrops WorldGen.cs 48710. */
    int32_t bx = x;
    int32_t by = y;
    int32_t fx = frame_x / 22;
    int32_t fy = frame_y / 22;
    int32_t axe;
    int32_t slot;
    int bonus = 0;
    uint16_t gtype;

    if (frame_x >= 22 && frame_y >= 198) {
        if (sim->world.net_mode != 1) {
            if (wu_gen(sim, 2, 48715u) == 0) {
                int32_t k;

                for (k = y; wu_in_array(wu_wc(sim), x, k)
                     && (!wu_active(wu_wc(sim), x, k)
                         || !sim->world.tile_solid[wu_type(wu_wc(sim), x, k)]
                         || sim->world.tile_solid_top[wu_type(wu_wc(sim), x, k)]);
                     k++)
                    ;
                *drop_item = 9;
                if (wu_in_array(wu_wc(sim), x, k) && wu_active(wu_wc(sim), x, k)) {
                    gtype = wu_type(wu_wc(sim), x, k);
                    if (gtype == 2 || gtype == 109 || gtype == 477
                        || gtype == 492 || gtype == 147 || gtype == 199
                        || gtype == 23 || gtype == 633)
                        *secondary_item = 27;
                }
            } else {
                *drop_item = 9;
            }
        }
    } else {
        *drop_item = 9;
    }
    if (*drop_item != 9)
        return TR_TICK_OK;
    if (fx == 3 && fy <= 2)
        bx++;
    else if (fx == 4 && fy >= 3 && fy <= 5)
        bx--;
    else if (fx == 1 && fy >= 6 && fy <= 8)
        bx--;
    else if (fx == 2 && fy >= 6 && fy <= 8)
        bx++;
    else if (fx == 2 && fy >= 9)
        bx++;
    else if (fx == 3 && fy >= 9)
        bx--;
    while (by < sim->world.max_tiles_y - 50
           && (!wu_active(wu_wc(sim), bx, by)
               || tr_tile_sets_is_atree_trunk((int32_t)wu_type(wu_wc(sim), bx, by))
               || wu_type(wu_wc(sim), bx, by) == 72))
        by++;
    if (wu_active(wu_wc(sim), bx, by)) {
        gtype = wu_type(wu_wc(sim), bx, by);
        switch (gtype) {
        case 633:
            *drop_item = 5215;
            break;
        case 23:
        case 661:
            *drop_item = 619;
            break;
        case 199:
        case 662:
            *drop_item = 911;
            break;
        case 60:
            *drop_item = 620;
            break;
        case 109:
        case 492:
            *drop_item = 621;
            break;
        case 70:
            if (wu_gen(sim, 2, 48769u) == 0)
                *drop_item = 183;
            else
                *drop_item = 0;
            break;
        case 147:
            *drop_item = 2503;
            break;
        default:
            break;
        }
    }
    slot = player_for_tile(sim, bx, by);
    axe = 0;
    if (slot >= 0 && slot < sim->player_count
        && slot < TR_TICK_SIM_PLAYER_CAP) {
        int32_t sel = sim->players[slot].selected_item;

        if (sel >= 0 && sel < 59)
            axe = sim->players[slot].inventory[sel].axe;
    }
    if (wu_gen(sim, 100, 48785u) < axe || wu_main(sim, 3, 48785u) == 0)
        bonus = 1;
    if (bonus)
        (*drop_stack)++;
    return TR_TICK_OK;
}

/* WorldGen.dropXmasTree WorldGen.cs 28590-28665. */
static int drop_xmas_tree(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t obj)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t num = x, num2 = y, fy, v[4], base[4] = { 1874, 1878, 1884, 1895 };
    int32_t slot = -1;

    if (wu_frame_x(w, x, y) < 10) {
        num -= wu_frame_x(w, x, y);
        num2 -= wu_frame_y(w, x, y);
    }
    fy = (uint16_t)wu_frame_y(w, num, num2);
    v[0] = fy & 7;
    v[1] = (fy >> 3) & 7;
    v[2] = (fy >> 6) & 15;
    v[3] = (fy >> 10) & 15;
    if (v[obj] <= 0)
        return TR_TICK_OK;
    return tr_item_new_item(sim, x * 16, y * 16, 16, 16, base[obj] + v[obj] - 1, 1, 0, &slot);
}

int tr_world_kill_tile_get_item_drops(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                      int32_t type, int32_t frame_x,
                                      int32_t frame_y, int32_t *drop_item,
                                      int32_t *drop_stack,
                                      int32_t *secondary_item,
                                      int32_t *secondary_stack)
{
    int32_t num;

    /* KillTile_GetItemDrops WorldGen.cs 46605. */
    *drop_item = 0;
    *drop_stack = 1;
    *secondary_item = 0;
    *secondary_stack = 1;
    switch (type) {
    case 668:
        *drop_item = 5400;
        return TR_TICK_OK;
    case 659:
        *drop_item = 5349;
        return TR_TICK_OK;
    case 667:
        *drop_item = 5398;
        return TR_TICK_OK;
    case 179:
    case 180:
    case 181:
    case 182:
    case 183:
    case 381:
    case 534:
    case 536:
    case 539:
    case 625:
    case 627:
        *drop_item = 3;
        return TR_TICK_OK;
    case 512:
    case 513:
    case 514:
    case 515:
    case 516:
    case 517:
    case 535:
    case 537:
    case 540:
    case 626:
    case 628:
        *drop_item = 129;
        return TR_TICK_OK;
    case 0:
    case 2:
    case 109:
    case 199:
    case 477:
    case 492:
        *drop_item = 2;
        return TR_TICK_OK;
    case 633:
        *drop_item = 172;
        return TR_TICK_OK;
    case 426:
        *drop_item = 3621;
        return TR_TICK_OK;
    case 430:
        *drop_item = 3633;
        return TR_TICK_OK;
    case 431:
        *drop_item = 3634;
        return TR_TICK_OK;
    case 432:
        *drop_item = 3635;
        return TR_TICK_OK;
    case 433:
        *drop_item = 3636;
        return TR_TICK_OK;
    case 434:
        *drop_item = 3637;
        return TR_TICK_OK;
    case 427:
        *drop_item = 3622;
        return TR_TICK_OK;
    case 435:
        *drop_item = 3638;
        return TR_TICK_OK;
    case 436:
        *drop_item = 3639;
        return TR_TICK_OK;
    case 437:
        *drop_item = 3640;
        return TR_TICK_OK;
    case 438:
        *drop_item = 3641;
        return TR_TICK_OK;
    case 439:
        *drop_item = 3642;
        return TR_TICK_OK;
    case 446:
        *drop_item = 3736;
        return TR_TICK_OK;
    case 447:
        *drop_item = 3737;
        return TR_TICK_OK;
    case 448:
        *drop_item = 3738;
        return TR_TICK_OK;
    case 449:
        *drop_item = 3739;
        return TR_TICK_OK;
    case 450:
        *drop_item = 3740;
        return TR_TICK_OK;
    case 451:
        *drop_item = 3741;
        return TR_TICK_OK;
    case 368:
        *drop_item = 3086;
        return TR_TICK_OK;
    case 369:
        *drop_item = 3087;
        return TR_TICK_OK;
    case 367:
        *drop_item = 3081;
        return TR_TICK_OK;
    case 379:
        *drop_item = 3214;
        return TR_TICK_OK;
    case 353:
        *drop_item = 2996;
        return TR_TICK_OK;
    case 365:
        *drop_item = 3077;
        return TR_TICK_OK;
    case 366:
        *drop_item = 3078;
        return TR_TICK_OK;
    case 357:
        *drop_item = 3066;
        return TR_TICK_OK;
    case 1:
        *drop_item = 3;
        return TR_TICK_OK;
    case 442:
        *drop_item = 3707;
        return TR_TICK_OK;
    case 383:
        *drop_item = 620;
        return TR_TICK_OK;
    case 315:
        *drop_item = 2435;
        return TR_TICK_OK;
    case 641:
        *drop_item = 5306;
        return TR_TICK_OK;
    case 330:
        *drop_item = 71;
        return TR_TICK_OK;
    case 331:
        *drop_item = 72;
        return TR_TICK_OK;
    case 332:
        *drop_item = 73;
        return TR_TICK_OK;
    case 333:
        *drop_item = 74;
        return TR_TICK_OK;
    case 408:
        *drop_item = 3460;
        return TR_TICK_OK;
    case 409:
        *drop_item = 3461;
        return TR_TICK_OK;
    case 669:
        *drop_item = 5401;
        return TR_TICK_OK;
    case 670:
        *drop_item = 5402;
        return TR_TICK_OK;
    case 671:
        *drop_item = 5403;
        return TR_TICK_OK;
    case 672:
        *drop_item = 5404;
        return TR_TICK_OK;
    case 673:
        *drop_item = 5405;
        return TR_TICK_OK;
    case 674:
        *drop_item = 5406;
        return TR_TICK_OK;
    case 675:
        *drop_item = 5407;
        return TR_TICK_OK;
    case 676:
        *drop_item = 5408;
        return TR_TICK_OK;
    case 677:
        *drop_item = 5417;
        return TR_TICK_OK;
    case 678:
        *drop_item = 5419;
        return TR_TICK_OK;
    case 679:
        *drop_item = 5421;
        return TR_TICK_OK;
    case 680:
        *drop_item = 5423;
        return TR_TICK_OK;
    case 681:
        *drop_item = 5425;
        return TR_TICK_OK;
    case 682:
        *drop_item = 5427;
        return TR_TICK_OK;
    case 683:
        *drop_item = 5433;
        return TR_TICK_OK;
    case 684:
        *drop_item = 5435;
        return TR_TICK_OK;
    case 685:
        *drop_item = 5429;
        return TR_TICK_OK;
    case 686:
        *drop_item = 5431;
        return TR_TICK_OK;
    case 687:
        *drop_item = 5439;
        return TR_TICK_OK;
    case 688:
        *drop_item = 5440;
        return TR_TICK_OK;
    case 689:
        *drop_item = 5441;
        return TR_TICK_OK;
    case 690:
        *drop_item = 5442;
        return TR_TICK_OK;
    case 691:
        *drop_item = 5443;
        return TR_TICK_OK;
    case 692:
        *drop_item = 5444;
        return TR_TICK_OK;
    case 666:
        *drop_item = 5395;
        return TR_TICK_OK;
    case 415:
        *drop_item = 3573;
        return TR_TICK_OK;
    case 416:
        *drop_item = 3574;
        return TR_TICK_OK;
    case 417:
        *drop_item = 3575;
        return TR_TICK_OK;
    case 418:
        *drop_item = 3576;
        return TR_TICK_OK;
    case 421:
        *drop_item = 3609;
        return TR_TICK_OK;
    case 422:
        *drop_item = 3610;
        return TR_TICK_OK;
    case 498:
        *drop_item = 4139;
        return TR_TICK_OK;
    case 424:
        *drop_item = 3616;
        return TR_TICK_OK;
    case 445:
        *drop_item = 3725;
        return TR_TICK_OK;
    case 429:
        *drop_item = 3629;
        return TR_TICK_OK;
    case 272:
        *drop_item = 1344;
        return TR_TICK_OK;
    case 273:
        *drop_item = 2119;
        return TR_TICK_OK;
    case 274:
        *drop_item = 2120;
        return TR_TICK_OK;
    case 618:
        *drop_item = 4962;
        return TR_TICK_OK;
    case 460:
        *drop_item = 3756;
        return TR_TICK_OK;
    case 541:
        *drop_item = 4392;
        return TR_TICK_OK;
    case 630:
        *drop_item = 5137;
        return TR_TICK_OK;
    case 631:
        *drop_item = 5138;
        return TR_TICK_OK;
    case 472:
        *drop_item = 3951;
        return TR_TICK_OK;
    case 473:
        *drop_item = 3953;
        return TR_TICK_OK;
    case 474:
        *drop_item = 3955;
        return TR_TICK_OK;
    case 478:
        *drop_item = 4050;
        return TR_TICK_OK;
    case 479:
        *drop_item = 4051;
        return TR_TICK_OK;
    case 496:
        *drop_item = 4091;
        return TR_TICK_OK;
    case 495:
        *drop_item = 4090;
        return TR_TICK_OK;
    case 346:
        *drop_item = 2792;
        return TR_TICK_OK;
    case 347:
        *drop_item = 2793;
        return TR_TICK_OK;
    case 348:
        *drop_item = 2794;
        return TR_TICK_OK;
    case 350:
        *drop_item = 2860;
        return TR_TICK_OK;
    case 336:
        *drop_item = 2701;
        return TR_TICK_OK;
    case 340:
        *drop_item = 2751;
        return TR_TICK_OK;
    case 341:
        *drop_item = 2752;
        return TR_TICK_OK;
    case 342:
        *drop_item = 2753;
        return TR_TICK_OK;
    case 343:
        *drop_item = 2754;
        return TR_TICK_OK;
    case 344:
        *drop_item = 2755;
        return TR_TICK_OK;
    case 351:
        *drop_item = 2868;
        return TR_TICK_OK;
    case 500:
        *drop_item = 4229;
        return TR_TICK_OK;
    case 501:
        *drop_item = 4230;
        return TR_TICK_OK;
    case 502:
        *drop_item = 4231;
        return TR_TICK_OK;
    case 503:
        *drop_item = 4232;
        return TR_TICK_OK;
    case 546:
    case 557:
        *drop_item = 4422;
        return TR_TICK_OK;
    case 561:
        *drop_item = 4554;
        return TR_TICK_OK;
    case 574:
        *drop_item = 4717;
        return TR_TICK_OK;
    case 575:
        *drop_item = 4718;
        return TR_TICK_OK;
    case 576:
        *drop_item = 4719;
        return TR_TICK_OK;
    case 577:
        *drop_item = 4720;
        return TR_TICK_OK;
    case 578:
        *drop_item = 4721;
        return TR_TICK_OK;
    case 562:
        *drop_item = 4564;
        return TR_TICK_OK;
    case 563:
        *drop_item = 4547;
        return TR_TICK_OK;
    case 251:
        *drop_item = 1725;
        return TR_TICK_OK;
    case 252:
        *drop_item = 1727;
        return TR_TICK_OK;
    case 253:
        *drop_item = 1729;
        return TR_TICK_OK;
    case 325:
        *drop_item = 2692;
        return TR_TICK_OK;
    case 370:
        *drop_item = 3100;
        return TR_TICK_OK;
    case 396:
        *drop_item = 3271;
        return TR_TICK_OK;
    case 400:
        *drop_item = 3276;
        return TR_TICK_OK;
    case 401:
        *drop_item = 3277;
        return TR_TICK_OK;
    case 403:
        *drop_item = 3339;
        return TR_TICK_OK;
    case 397:
        *drop_item = 3272;
        return TR_TICK_OK;
    case 398:
        *drop_item = 3274;
        return TR_TICK_OK;
    case 399:
        *drop_item = 3275;
        return TR_TICK_OK;
    case 402:
        *drop_item = 3338;
        return TR_TICK_OK;
    case 404:
        *drop_item = 3347;
        return TR_TICK_OK;
    case 407:
        *drop_item = 3380;
        return TR_TICK_OK;
    case 579:
        *drop_item = 4761;
        return TR_TICK_OK;
    case 593:
        *drop_item = 4868;
        return TR_TICK_OK;
    case 624:
        *drop_item = 5114;
        return TR_TICK_OK;
    case 656:
        *drop_item = 5333;
        return TR_TICK_OK;
    case 170:
        *drop_item = 1872;
        return TR_TICK_OK;
    case 284:
        *drop_item = 2173;
        return TR_TICK_OK;
    case 214:
        *drop_item = 85;
        return TR_TICK_OK;
    case 213:
        *drop_item = 965;
        return TR_TICK_OK;
    case 211:
        *drop_item = 947;
        return TR_TICK_OK;
    case 6:
        *drop_item = 11;
        return TR_TICK_OK;
    case 7:
        *drop_item = 12;
        return TR_TICK_OK;
    case 8:
        *drop_item = 13;
        return TR_TICK_OK;
    case 9:
        *drop_item = 14;
        return TR_TICK_OK;
    case 202:
        *drop_item = 824;
        return TR_TICK_OK;
    case 234:
        *drop_item = 1246;
        return TR_TICK_OK;
    case 226:
        *drop_item = 1101;
        return TR_TICK_OK;
    case 224:
        *drop_item = 1103;
        return TR_TICK_OK;
    case 36:
        *drop_item = 1869;
        return TR_TICK_OK;
    case 311:
        *drop_item = 2260;
        return TR_TICK_OK;
    case 312:
        *drop_item = 2261;
        return TR_TICK_OK;
    case 313:
        *drop_item = 2262;
        return TR_TICK_OK;
    case 229:
        *drop_item = 1125;
        return TR_TICK_OK;
    case 230:
        *drop_item = 1127;
        return TR_TICK_OK;
    case 221:
        *drop_item = 1104;
        return TR_TICK_OK;
    case 222:
        *drop_item = 1105;
        return TR_TICK_OK;
    case 223:
        *drop_item = 1106;
        return TR_TICK_OK;
    case 248:
        *drop_item = 1589;
        return TR_TICK_OK;
    case 249:
        *drop_item = 1591;
        return TR_TICK_OK;
    case 250:
        *drop_item = 1593;
        return TR_TICK_OK;
    case 191:
        *drop_item = 9;
        return TR_TICK_OK;
    case 203:
        *drop_item = 836;
        return TR_TICK_OK;
    case 204:
        *drop_item = 880;
        return TR_TICK_OK;
    case 166:
        *drop_item = 699;
        return TR_TICK_OK;
    case 167:
        *drop_item = 700;
        return TR_TICK_OK;
    case 168:
        *drop_item = 701;
        return TR_TICK_OK;
    case 169:
        *drop_item = 702;
        return TR_TICK_OK;
    case 123:
        *drop_item = 424;
        return TR_TICK_OK;
    case 124:
        *drop_item = 480;
        return TR_TICK_OK;
    case 157:
        *drop_item = 619;
        return TR_TICK_OK;
    case 158:
        *drop_item = 620;
        return TR_TICK_OK;
    case 159:
        *drop_item = 621;
        return TR_TICK_OK;
    case 161:
        *drop_item = 664;
        return TR_TICK_OK;
    case 206:
        *drop_item = 883;
        return TR_TICK_OK;
    case 232:
        *drop_item = 1150;
        return TR_TICK_OK;
    case 198:
        *drop_item = 775;
        return TR_TICK_OK;
    case 189:
        *drop_item = 751;
        return TR_TICK_OK;
    case 195:
        *drop_item = 763;
        return TR_TICK_OK;
    case 194:
        *drop_item = 154;
        return TR_TICK_OK;
    case 193:
        *drop_item = 762;
        return TR_TICK_OK;
    case 196:
        *drop_item = 765;
        return TR_TICK_OK;
    case 197:
        *drop_item = 767;
        return TR_TICK_OK;
    case 22:
        *drop_item = 56;
        return TR_TICK_OK;
    case 140:
        *drop_item = 577;
        return TR_TICK_OK;
    case 23:
        *drop_item = 2;
        return TR_TICK_OK;
    case 25:
        *drop_item = 61;
        return TR_TICK_OK;
    case 30:
        *drop_item = 9;
        return TR_TICK_OK;
    case 208:
        *drop_item = 911;
        return TR_TICK_OK;
    case 372:
        *drop_item = 3117;
        return TR_TICK_OK;
    case 646:
        *drop_item = 5322;
        return TR_TICK_OK;
    case 371:
        *drop_item = 3113;
        return TR_TICK_OK;
    case 174:
        *drop_item = 713;
        return TR_TICK_OK;
    case 37:
        *drop_item = 116;
        return TR_TICK_OK;
    case 38:
        *drop_item = 129;
        return TR_TICK_OK;
    case 39:
        *drop_item = 131;
        return TR_TICK_OK;
    case 40:
        *drop_item = 133;
        return TR_TICK_OK;
    case 41:
        *drop_item = 134;
        return TR_TICK_OK;
    case 43:
        *drop_item = 137;
        return TR_TICK_OK;
    case 44:
        *drop_item = 139;
        return TR_TICK_OK;
    case 45:
        *drop_item = 141;
        return TR_TICK_OK;
    case 46:
        *drop_item = 143;
        return TR_TICK_OK;
    case 47:
        *drop_item = 145;
        return TR_TICK_OK;
    case 48:
        *drop_item = 147;
        return TR_TICK_OK;
    case 49:
        *drop_item = 148;
        return TR_TICK_OK;
    case 51:
        *drop_item = 150;
        return TR_TICK_OK;
    case 53:
        *drop_item = 169;
        return TR_TICK_OK;
    case 151:
        *drop_item = 607;
        return TR_TICK_OK;
    case 152:
        *drop_item = 609;
        return TR_TICK_OK;
    case 56:
        *drop_item = 173;
        return TR_TICK_OK;
    case 57:
        *drop_item = 172;
        return TR_TICK_OK;
    case 58:
        *drop_item = 174;
        return TR_TICK_OK;
    case 70:
        *drop_item = 176;
        return TR_TICK_OK;
    case 75:
        *drop_item = 192;
        return TR_TICK_OK;
    case 76:
        *drop_item = 214;
        return TR_TICK_OK;
    case 78:
        *drop_item = 222;
        return TR_TICK_OK;
    case 81:
        *drop_item = 275;
        return TR_TICK_OK;
    case 80:
        *drop_item = 276;
        return TR_TICK_OK;
    case 188:
        *drop_item = 276;
        return TR_TICK_OK;
    case 107:
        *drop_item = 364;
        return TR_TICK_OK;
    case 108:
        *drop_item = 365;
        return TR_TICK_OK;
    case 111:
        *drop_item = 366;
        return TR_TICK_OK;
    case 150:
        *drop_item = 604;
        return TR_TICK_OK;
    case 112:
        *drop_item = 370;
        return TR_TICK_OK;
    case 116:
        *drop_item = 408;
        return TR_TICK_OK;
    case 117:
        *drop_item = 409;
        return TR_TICK_OK;
    case 118:
        *drop_item = 412;
        return TR_TICK_OK;
    case 119:
        *drop_item = 413;
        return TR_TICK_OK;
    case 120:
        *drop_item = 414;
        return TR_TICK_OK;
    case 121:
        *drop_item = 415;
        return TR_TICK_OK;
    case 122:
        *drop_item = 416;
        return TR_TICK_OK;
    case 136:
        *drop_item = 538;
        return TR_TICK_OK;
    case 385:
        *drop_item = 3234;
        return TR_TICK_OK;
    case 141:
        *drop_item = 580;
        return TR_TICK_OK;
    case 145:
        *drop_item = 586;
        return TR_TICK_OK;
    case 146:
        *drop_item = 591;
        return TR_TICK_OK;
    case 147:
        *drop_item = 593;
        return TR_TICK_OK;
    case 148:
        *drop_item = 594;
        return TR_TICK_OK;
    case 153:
        *drop_item = 611;
        return TR_TICK_OK;
    case 154:
        *drop_item = 612;
        return TR_TICK_OK;
    case 155:
        *drop_item = 613;
        return TR_TICK_OK;
    case 156:
        *drop_item = 614;
        return TR_TICK_OK;
    case 160:
        *drop_item = 662;
        return TR_TICK_OK;
    case 175:
        *drop_item = 717;
        return TR_TICK_OK;
    case 176:
        *drop_item = 718;
        return TR_TICK_OK;
    case 177:
        *drop_item = 719;
        return TR_TICK_OK;
    case 163:
        *drop_item = 833;
        return TR_TICK_OK;
    case 164:
        *drop_item = 834;
        return TR_TICK_OK;
    case 200:
        *drop_item = 835;
        return TR_TICK_OK;
    case 210:
        *drop_item = 937;
        return TR_TICK_OK;
    case 130:
        *drop_item = 511;
        return TR_TICK_OK;
    case 131:
        *drop_item = 512;
        return TR_TICK_OK;
    case 321:
        *drop_item = 2503;
        return TR_TICK_OK;
    case 322:
        *drop_item = 2504;
        return TR_TICK_OK;
    case 635:
        *drop_item = 5215;
        return TR_TICK_OK;
    case 54:
        *drop_item = 170;
        return TR_TICK_OK;
    case 326:
        *drop_item = 2693;
        return TR_TICK_OK;
    case 327:
        *drop_item = 2694;
        return TR_TICK_OK;
    case 458:
        *drop_item = 3754;
        return TR_TICK_OK;
    case 459:
        *drop_item = 3755;
        return TR_TICK_OK;
    case 345:
        *drop_item = 2787;
        return TR_TICK_OK;
    case 328:
        *drop_item = 2695;
        return TR_TICK_OK;
    case 329:
        *drop_item = 2697;
        return TR_TICK_OK;
    case 507:
        *drop_item = 4277;
        return TR_TICK_OK;
    case 508:
        *drop_item = 4278;
        return TR_TICK_OK;
    case 59:
    case 60:
    case 661:
    case 662:
        *drop_item = 176;
        return TR_TICK_OK;
    case 190:
        *drop_item = 183;
        return TR_TICK_OK;
    case 566:
        *drop_item = 999;
        return TR_TICK_OK;
    case 476:
        *drop_item = 4040;
        return TR_TICK_OK;
    case 494:
        *drop_item = 4089;
        return TR_TICK_OK;
    case 520:
        *drop_item = 4326;
        return TR_TICK_OK;

    case 571:
        /* WorldGen.cs 47009-47010. */
        *drop_item = 4564;
        *drop_stack = wu_gen_range(sim, 1, 3, 47010u);
        return TR_TICK_OK;
    case 314: {
        int32_t track;

        /* Minecart.GetTrackItem Minecart.cs 1334. */
        if (frame_x < 0 || frame_x >= 36)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED KillTile_GetItemDrops minecart frameX=%d WorldGen.cs:47195",
                                    (int)frame_x);
        track = sim->world.minecart_track_type[frame_x];
        if (track == 0)
            *drop_item = 2340;
        else if (track == 1)
            *drop_item = 2492;
        else if (track == 2)
            *drop_item = 2739;
        else
            *drop_item = 0;
        return TR_TICK_OK;
    }
    case 255:
    case 256:
    case 257:
    case 258:
    case 259:
    case 260:
    case 261:
        *drop_item = 1970 + type - 255;
        return TR_TICK_OK;
    case 262:
    case 263:
    case 264:
    case 265:
    case 266:
    case 267:
    case 268:
        *drop_item = 1970 + type - 262;
        return TR_TICK_OK;
    case 63:
    case 64:
    case 65:
    case 66:
    case 67:
    case 68:
        *drop_item = type - 63 + 177;
        return TR_TICK_OK;
    case 637:
        /* WorldGen.cs 47499-47501. */
        if (wu_main(sim, 100, 47500u) == 0)
            *drop_item = 5214;
        return TR_TICK_OK;
    case 129:
        if (frame_x >= 324)
            *drop_item = 4988;
        else
            *drop_item = 502;
        return TR_TICK_OK;
    case 3:
        if (frame_x == 144)
            *drop_item = 5;
        else if (should_drop_seeds(sim, x, y))
            *drop_item = 283;
        return TR_TICK_OK;
    case 519:
        if (frame_y == 90 && wu_gen(sim, 2, 47517u) == 0)
            *drop_item = 183;
        return TR_TICK_OK;
    case 528:
        if (wu_gen(sim, 2, 47520u) == 0)
            *drop_item = 183;
        return TR_TICK_OK;
    case 110:
        if (frame_x == 144)
            *drop_item = 5;
        return TR_TICK_OK;
    case 24:
        if (frame_x == 144)
            *drop_item = 60;
        return TR_TICK_OK;
    case 201:
        if (frame_x == 270)
            *drop_item = 2887;
        return TR_TICK_OK;
    case 73:
        if (should_drop_seeds(sim, x, y))
            *drop_item = 283;
        return TR_TICK_OK;
    case 52:
    case 62:
    case 382: {
        int32_t slot;

        /* WorldGen.cs 47540-47544. Next(2) is always drawn. */
        if (wu_main(sim, 2, 47543u) != 0)
            return TR_TICK_OK;
        slot = player_for_tile(sim, x, y);
        if (slot >= 0 && slot < sim->player_count
            && slot < TR_TICK_SIM_PLAYER_CAP
            && sim->players[slot].cordage)
            *drop_item = 2996;
        return TR_TICK_OK;
    }
    case 227:
        num = frame_x / 34;
        *drop_item = 1107 + num;
        if (num >= 8 && num <= 11)
            *drop_item = 3385 + num - 8;
        return TR_TICK_OK;
    case 4:
        num = frame_y / 22;
        switch (num) {
        case 0:
            *drop_item = 8;
            break;
        case 8:
            *drop_item = 523;
            break;
        case 9:
            *drop_item = 974;
            break;
        case 10:
            *drop_item = 1245;
            break;
        case 11:
            *drop_item = 1333;
            break;
        case 12:
            *drop_item = 2274;
            break;
        case 13:
            *drop_item = 3004;
            break;
        case 14:
            *drop_item = 3045;
            break;
        case 15:
            *drop_item = 3114;
            break;
        case 16:
            *drop_item = 4383;
            break;
        case 17:
            *drop_item = 4384;
            break;
        case 18:
            *drop_item = 4385;
            break;
        case 19:
            *drop_item = 4386;
            break;
        case 20:
            *drop_item = 4387;
            break;
        case 21:
            *drop_item = 4388;
            break;
        case 22:
            *drop_item = 5293;
            break;
        case 23:
            *drop_item = 5353;
            break;
        default:
            *drop_item = 426 + num;
            break;
        }
        return TR_TICK_OK;
    case 239:
        num = frame_x / 18;
        if (num == 0)
            *drop_item = 20;
        if (num == 1)
            *drop_item = 703;
        if (num == 2)
            *drop_item = 22;
        if (num == 3)
            *drop_item = 704;
        if (num == 4)
            *drop_item = 21;
        if (num == 5)
            *drop_item = 705;
        if (num == 6)
            *drop_item = 19;
        if (num == 7)
            *drop_item = 706;
        if (num == 8)
            *drop_item = 57;
        if (num == 9)
            *drop_item = 117;
        if (num == 10)
            *drop_item = 175;
        if (num == 11)
            *drop_item = 381;
        if (num == 12)
            *drop_item = 1184;
        if (num == 13)
            *drop_item = 382;
        if (num == 14)
            *drop_item = 1191;
        if (num == 15)
            *drop_item = 391;
        if (num == 16)
            *drop_item = 1198;
        if (num == 17)
            *drop_item = 1006;
        if (num == 18)
            *drop_item = 1225;
        if (num == 19)
            *drop_item = 1257;
        if (num == 20)
            *drop_item = 1552;
        if (num == 21)
            *drop_item = 3261;
        if (num == 22)
            *drop_item = 3467;
        return TR_TICK_OK;
    case 380:
        num = frame_y / 18;
        *drop_item = 3215 + num;
        return TR_TICK_OK;
    case 5:
    case 596:
    case 616:
    case 634:
        return tree_drops(sim, x, y, frame_x, frame_y, drop_item, drop_stack,
                          secondary_item);
    case 323: {
        int32_t j;

        /* WorldGen.cs 47674-47704. */
        *drop_item = 2504;
        if (sim->world.tenth_anniversary_world)
            *drop_stack += wu_gen_range(sim, 2, 5, 47677u);
        if (frame_x <= 132 && frame_x >= 88)
            *secondary_item = 27;
        for (j = y; wu_in_array(wu_wc(sim), x, j)
             && (!wu_active(wu_wc(sim), x, j)
                 || !sim->world.tile_solid[wu_type(wu_wc(sim), x, j)]); j++)
            ;
        if (wu_in_array(wu_wc(sim), x, j) && wu_active(wu_wc(sim), x, j)) {
            switch (wu_type(wu_wc(sim), x, j)) {
            case 234:
                *drop_item = 911;
                break;
            case 116:
                *drop_item = 621;
                break;
            case 112:
                *drop_item = 619;
                break;
            default:
                break;
            }
        }
        return TR_TICK_OK;
    }
    case 171:
        /* dropXmasTree x4, WorldGen.cs 47706-47712 / 28590-28665: only
         * the origin cell (frameX >= 10) carries the decoration bits. */
        if (frame_x >= 10) {
            int32_t obj;
            for (obj = 0; obj < 4; obj++) {
                int rc = drop_xmas_tree(sim, x, y, obj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    case 324:
        switch (frame_y / 22) {
        case 0:
            *drop_item = 2625;
            break;
        case 1:
            *drop_item = 2626;
            break;
        case 2:
            *drop_item = 4072;
            break;
        case 3:
            *drop_item = 4073;
            break;
        case 4:
            *drop_item = 4071;
            break;
        default:
            break;
        }
        return TR_TICK_OK;
    case 419:
        switch (frame_x / 18) {
        case 0:
            *drop_item = 3602;
            break;
        case 1:
            *drop_item = 3618;
            break;
        case 2:
            *drop_item = 3663;
            break;
        default:
            break;
        }
        return TR_TICK_OK;
    case 428: {
        /* Weighted pressure plates, WorldGen.cs 47746-47761. DestroyPlate
         * (PressurePlateHelper.cs 82-88) only acts on a pressed plate; that
         * arm (PokeLocation) fails closed. */
        static const int32_t k_plate[4] = { 3630, 3632, 3631, 3626 };
        int32_t sct, i;
        if (frame_y / 18 >= 0 && frame_y / 18 < 4)
            *drop_item = k_plate[frame_y / 18];
        for (sct = 0; sct < TR_TICK_BIN_SECTION_COUNT; sct++) {
            const tr_ck_section_t *sec = &sim->ck->bin_section[sct];
            for (i = 0; i < sec->field_count; i++) {
                const tr_ck_value_t *d;
                int32_t k;
                if (!sec->fields[i].name
                    || strcmp(sec->fields[i].name,
                              "Terraria.GameContent.PressurePlateHelper.PressurePlatesPressed") != 0)
                    continue;
                d = &sec->fields[i].value;
                if (d->kind != TR_CK_KIND_DICT)
                    continue;
                for (k = 0; k < d->n; k++) {
                    const tr_ck_value_t *key = &d->u.dict.keys[k];
                    if (key->kind == TR_CK_KIND_POINT && key->u.point.x == x
                        && key->u.point.y == y)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED PressurePlateHelper.DestroyPlate pressed plate PressurePlateHelper.cs:84");
                }
            }
        }
        return TR_TICK_OK;
    }
    case 420:
        switch (frame_y / 18) {
        case 0:
            *drop_item = 3603;
            break;
        case 1:
            *drop_item = 3604;
            break;
        case 2:
            *drop_item = 3605;
            break;
        case 3:
            *drop_item = 3606;
            break;
        case 4:
            *drop_item = 3607;
            break;
        case 5:
            *drop_item = 3608;
            break;
        default:
            break;
        }
        return TR_TICK_OK;
    case 650:
        num = frame_x / 18;
        if (num < 6)
            *drop_item = 3;
        else if (num < 12)
            *drop_item = 2;
        else if (num < 20)
            *drop_item = 154;
        else if (num < 28)
            *drop_item = 154;
        else if (num < 36)
            *drop_item = 9;
        else if (num < 42)
            *drop_item = 593;
        else if (num < 48)
            *drop_item = 664;
        else if (num < 54)
            *drop_item = 150;
        else if (num < 60)
            *drop_item = 3271;
        else if (num < 66)
            *drop_item = 3086;
        else if (num < 72)
            *drop_item = 3081;
        else if (num < 73)
            *drop_item = 62;
        else if (num < 77)
            *drop_item = 169;
        return TR_TICK_OK;
    case 423: {
        /* WorldGen.cs 47821-47845: TELogicSensor.Kill, then the item by
         * sensor kind. */
        static const int32_t k_sensor[7] = { 3613, 3614, 3615, 3726, 3727, 3728, 3729 };
        int rc = tr_world_logic_sensor_kill(sim, x, y);
        if (rc != TR_TICK_OK)
            return rc;
        if (frame_y / 18 >= 0 && frame_y / 18 < 7)
            *drop_item = k_sensor[frame_y / 18];
        return TR_TICK_OK;
    }
    case 225: {
        /* Hive, WorldGen.cs 47850-47868: a third of breaks leave honey;
         * otherwise item 1124 and, half the time, one or two bees. */
        tr_world_t *w = wu_w(sim);
        if (tr_rng_next_max(&sim->main_rand, 3, 47851u) == 0) {
            wu_set_liq_type(w, x, y, 2);
            wu_set_liq(w, x, y, 255);
            return TR_TICK_OK;
        }
        *drop_item = 1124;
        if (sim->world.net_mode != 1 && tr_rng_next_max(&sim->main_rand, 2, 47857u) == 0) {
            int32_t num3 = 1, i;
            if (tr_rng_next_max(&sim->main_rand, 3, 47859u) == 0)
                num3 = 2;
            for (i = 0; i < num3; i++) {
                int32_t btype = tr_rng_next_range(&sim->main_rand, 210, 212, 47861u);
                int32_t slot = -1;
                int rc = tr_npc_new(sim, x * 16 + 8, y * 16 + 15, btype, 1, 0.0f, 0.0f,
                                    0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
                    tr_tick_npc_t *n = &sim->npcs[slot];
                    n->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -200, 201, 47863u)
                        * 0.002f;
                    n->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -200, 201, 47864u)
                        * 0.002f;
                    n->net_update = 1;
                }
            }
        }
        return TR_TICK_OK;
    }
    case 178:
        switch (frame_x / 18) {
        case 0:
            *drop_item = 181;
            break;
        case 1:
            *drop_item = 180;
            break;
        case 2:
            *drop_item = 177;
            break;
        case 3:
            *drop_item = 179;
            break;
        case 4:
            *drop_item = 178;
            break;
        case 5:
            *drop_item = 182;
            break;
        case 6:
            *drop_item = 999;
            break;
        default:
            break;
        }
        return TR_TICK_OK;
    case 149:
        if (frame_x == 0 || frame_x == 54)
            *drop_item = 596;
        else if (frame_x == 18 || frame_x == 72)
            *drop_item = 597;
        else if (frame_x == 36 || frame_x == 90)
            *drop_item = 598;
        return TR_TICK_OK;
    case 13:
        switch (frame_x / 18) {
        case 1:
            *drop_item = 28;
            break;
        case 2:
            *drop_item = 110;
            break;
        case 3:
            *drop_item = 350;
            break;
        case 4:
            *drop_item = 351;
            break;
        case 5:
            *drop_item = 2234;
            break;
        case 6:
            *drop_item = 2244;
            break;
        case 7:
            *drop_item = 2257;
            break;
        case 8:
            *drop_item = 2258;
            break;
        default:
            *drop_item = 31;
            break;
        }
        return TR_TICK_OK;
    case 19:
        num = frame_y / 18;
        switch (num) {
        case 0:
            *drop_item = 94;
            break;
        case 1:
            *drop_item = 631;
            break;
        case 2:
            *drop_item = 632;
            break;
        case 3:
            *drop_item = 633;
            break;
        case 4:
            *drop_item = 634;
            break;
        case 5:
            *drop_item = 913;
            break;
        case 6:
            *drop_item = 1384;
            break;
        case 7:
            *drop_item = 1385;
            break;
        case 8:
            *drop_item = 1386;
            break;
        case 9:
            *drop_item = 1387;
            break;
        case 10:
            *drop_item = 1388;
            break;
        case 11:
            *drop_item = 1389;
            break;
        case 12:
            *drop_item = 1418;
            break;
        case 13:
            *drop_item = 1457;
            break;
        case 14:
            *drop_item = 1702;
            break;
        case 15:
            *drop_item = 1796;
            break;
        case 16:
            *drop_item = 1818;
            break;
        case 17:
            *drop_item = 2518;
            break;
        case 18:
            *drop_item = 2549;
            break;
        case 19:
            *drop_item = 2566;
            break;
        case 20:
            *drop_item = 2581;
            break;
        case 21:
            *drop_item = 2627;
            break;
        case 22:
            *drop_item = 2628;
            break;
        case 23:
            *drop_item = 2629;
            break;
        case 24:
            *drop_item = 2630;
            break;
        case 25:
            *drop_item = 2744;
            break;
        case 26:
            *drop_item = 2822;
            break;
        case 27:
            *drop_item = 3144;
            break;
        case 28:
            *drop_item = 3146;
            break;
        case 29:
            *drop_item = 3145;
            break;
        case 30:
        case 31:
        case 32:
        case 33:
        case 34:
        case 35:
            *drop_item = 3903 + num - 30;
            break;
        default:
            switch (num) {
            case 36:
                *drop_item = 3945;
                break;
            case 37:
                *drop_item = 3957;
                break;
            case 38:
                *drop_item = 4159;
                break;
            case 39:
                *drop_item = 4180;
                break;
            case 40:
                *drop_item = 4201;
                break;
            case 41:
                *drop_item = 4222;
                break;
            case 42:
                *drop_item = 4311;
                break;
            case 43:
                *drop_item = 4416;
                break;
            case 44:
                *drop_item = 4580;
                break;
            case 45:
                *drop_item = 5162;
                break;
            case 46:
                *drop_item = 5183;
                break;
            case 47:
                *drop_item = 5204;
                break;
            case 48:
                *drop_item = 5292;
                break;
            default:
                break;
            }
            break;
        }
        return TR_TICK_OK;
    case 33:
        num = frame_y / 22;
        *drop_item = 105;
        switch (num) {
        case 1:
            *drop_item = 1405;
            break;
        case 2:
            *drop_item = 1406;
            break;
        case 3:
            *drop_item = 1407;
            break;
        case 4:
        case 5:
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
        case 12:
        case 13:
            *drop_item = 2045 + num - 4;
            break;
        default:
            if (num >= 14 && num <= 16) {
                *drop_item = 2153 + num - 14;
                break;
            }
            switch (num) {
            case 17:
                *drop_item = 2236;
                break;
            case 18:
                *drop_item = 2523;
                break;
            case 19:
                *drop_item = 2542;
                break;
            case 20:
                *drop_item = 2556;
                break;
            case 21:
                *drop_item = 2571;
                break;
            case 22:
                *drop_item = 2648;
                break;
            case 23:
                *drop_item = 2649;
                break;
            case 24:
                *drop_item = 2650;
                break;
            case 25:
                *drop_item = 2651;
                break;
            case 26:
                *drop_item = 2818;
                break;
            case 27:
                *drop_item = 3171;
                break;
            case 28:
                *drop_item = 3173;
                break;
            case 29:
                *drop_item = 3172;
                break;
            case 30:
                *drop_item = 3890;
                break;
            case 31:
                *drop_item = 3936;
                break;
            case 32:
                *drop_item = 3962;
                break;
            case 33:
                *drop_item = 4150;
                break;
            case 34:
                *drop_item = 4171;
                break;
            case 35:
                *drop_item = 4192;
                break;
            case 36:
                *drop_item = 4213;
                break;
            case 37:
                *drop_item = 4303;
                break;
            case 38:
                *drop_item = 4571;
                break;
            case 39:
                *drop_item = 5153;
                break;
            case 40:
                *drop_item = 5174;
                break;
            case 41:
                *drop_item = 5195;
                break;
            default:
                break;
            }
            break;
        }
        return TR_TICK_OK;
    case 137:
        num = frame_y / 18;
        if (num == 0)
            *drop_item = 539;
        if (num == 1)
            *drop_item = 1146;
        if (num == 2)
            *drop_item = 1147;
        if (num == 3)
            *drop_item = 1148;
        if (num == 4)
            *drop_item = 1149;
        if (num == 5)
            *drop_item = 5135;
        return TR_TICK_OK;
    case 135:
        num = frame_y / 18;
        if (num == 0)
            *drop_item = 529;
        if (num == 1)
            *drop_item = 541;
        if (num == 2)
            *drop_item = 542;
        if (num == 3)
            *drop_item = 543;
        if (num == 4)
            *drop_item = 852;
        if (num == 5)
            *drop_item = 853;
        if (num == 6)
            *drop_item = 1151;
        return TR_TICK_OK;
    case 144:
        if (frame_x == 0)
            *drop_item = 583;
        if (frame_x == 18)
            *drop_item = 584;
        if (frame_x == 36)
            *drop_item = 585;
        if (frame_x == 54)
            *drop_item = 4484;
        if (frame_x == 72)
            *drop_item = 4485;
        return TR_TICK_OK;
    case 61:
    case 74:
        if (frame_x == 144 && type == 61) {
            *drop_item = 331;
            *drop_stack = wu_main_range(sim, 2, 4, 48238u);
        } else if (frame_x == 162 && type == 61) {
            *drop_item = 223;
        } else if (frame_x >= 108 && frame_x <= 126 && type == 61
                   && wu_main(sim, 20, 48243u) == 0) {
            *drop_item = 208;
        } else if (wu_main(sim, 100, 48246u) == 0) {
            *drop_item = 195;
        }
        return TR_TICK_OK;
    case 71:
    case 72:
        if (wu_main(sim, 40, 48252u) == 0)
            *drop_item = 194;
        else if (wu_main(sim, 2, 48254u) == 0)
            *drop_item = 183;
        return TR_TICK_OK;
    case 50:
        if (frame_x == 90)
            *drop_item = 165;
        else
            *drop_item = 149;
        return TR_TICK_OK;
    case 83:
    case 84: {
        int32_t style = frame_x / 18;
        int32_t seed = 307 + style;
        int32_t slot;
        int32_t held = 0;

        *drop_item = 313 + style;
        if (style == 6) {
            *drop_item = 2358;
            seed = 2357;
        }
        slot = player_for_tile(sim, x, y);
        if (slot >= 0 && slot < sim->player_count
            && slot < TR_TICK_SIM_PLAYER_CAP) {
            int32_t sel = sim->players[slot].selected_item;

            if (sel >= 0 && sel < 59)
                held = sim->players[slot].inventory[sel].type;
        }
        if (held == 213 || held == 5295) {
            *drop_stack = wu_main_range(sim, 1, 3, 48276u);
            *secondary_item = seed;
            *secondary_stack = wu_main_range(sim, 1, 6, 48278u);
        } else if (harvestable_herb_with_seed(sim, type, style)) {
            *secondary_item = seed;
            *secondary_stack = wu_main_range(sim, 1, 4, 48282u);
        }
        return TR_TICK_OK;
    }
    case 589:
        set_gem_tree_drops(sim, 999, 4857, frame_x, frame_y, drop_item,
                           secondary_item);
        if (*drop_item == 3)
            *drop_stack = wu_main_range(sim, 1, 3, 48290u);
        return TR_TICK_OK;
    case 584:
        set_gem_tree_drops(sim, 181, 4852, frame_x, frame_y, drop_item,
                           secondary_item);
        if (*drop_item == 3)
            *drop_stack = wu_main_range(sim, 1, 3, 48295u);
        return TR_TICK_OK;
    case 583:
        set_gem_tree_drops(sim, 180, 4851, frame_x, frame_y, drop_item,
                           secondary_item);
        if (*drop_item == 3)
            *drop_stack = wu_main_range(sim, 1, 3, 48300u);
        return TR_TICK_OK;
    case 586:
        set_gem_tree_drops(sim, 179, 4854, frame_x, frame_y, drop_item,
                           secondary_item);
        if (*drop_item == 3)
            *drop_stack = wu_main_range(sim, 1, 3, 48305u);
        return TR_TICK_OK;
    case 585:
        set_gem_tree_drops(sim, 177, 4853, frame_x, frame_y, drop_item,
                           secondary_item);
        if (*drop_item == 3)
            *drop_stack = wu_main_range(sim, 1, 3, 48310u);
        return TR_TICK_OK;
    case 587:
        set_gem_tree_drops(sim, 178, 4855, frame_x, frame_y, drop_item,
                           secondary_item);
        if (*drop_item == 3)
            *drop_stack = wu_main_range(sim, 1, 3, 48315u);
        return TR_TICK_OK;
    case 588:
        set_gem_tree_drops(sim, 182, 4856, frame_x, frame_y, drop_item,
                           secondary_item);
        if (*drop_item == 3)
            *drop_stack = wu_main_range(sim, 1, 3, 48320u);
        return TR_TICK_OK;

    case 10:
    case 11:
    case 12:
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:
    case 20:
    case 21:
    case 26:
    case 27:
    case 28:
    case 29:
    case 31:
    case 32:
    case 34:
    case 35:
    case 42:
    case 55:
    case 69:
    case 77:
    case 79:
    case 82:
    case 85:
    case 86:
    case 87:
    case 88:
    case 89:
    case 90:
    case 91:
    case 92:
    case 93:
    case 94:
    case 95:
    case 96:
    case 97:
    case 98:
    case 99:
    case 100:
    case 101:
    case 102:
    case 103:
    case 104:
    case 105:
    case 106:
    case 113:
    case 114:
    case 115:
    case 125:
    case 126:
    case 127:
    case 128:
    case 132:
    case 133:
    case 134:
    case 138:
    case 139:
    case 142:
    case 143:
    case 162:
    case 165:
    case 172:
    case 173:
    case 184:
    case 185:
    case 186:
    case 187:
    case 192:
    case 205:
    case 207:
    case 209:
    case 212:
    case 215:
    case 216:
    case 217:
    case 218:
    case 219:
    case 220:
    case 228:
    case 231:
    case 233:
    case 235:
    case 236:
    case 237:
    case 238:
    case 240:
    case 241:
    case 242:
    case 243:
    case 244:
    case 245:
    case 246:
    case 247:
    case 254:
    case 269:
    case 270:
    case 271:
    case 275:
    case 276:
    case 277:
    case 278:
    case 279:
    case 280:
    case 281:
    case 282:
    case 283:
    case 285:
    case 286:
    case 287:
    case 288:
    case 289:
    case 290:
    case 291:
    case 292:
    case 293:
    case 294:
    case 295:
    case 296:
    case 297:
    case 298:
    case 299:
    case 300:
    case 301:
    case 302:
    case 303:
    case 304:
    case 305:
    case 306:
    case 307:
    case 308:
    case 309:
    case 310:
    case 316:
    case 317:
    case 318:
    case 319:
    case 320:
    case 334:
    case 335:
    case 337:
    case 338:
    case 339:
    case 349:
    case 352:
    case 354:
    case 355:
    case 356:
    case 358:
    case 359:
    case 360:
    case 361:
    case 362:
    case 363:
    case 364:
    case 373:
    case 374:
    case 375:
    case 376:
    case 377:
    case 378:
    case 384:
    case 386:
    case 387:
    case 388:
    case 389:
    case 390:
    case 391:
    case 392:
    case 393:
    case 394:
    case 395:
    case 405:
    case 406:
    case 410:
    case 411:
    case 412:
    case 413:
    case 414:
    case 425:
    case 440:
    case 441:
    case 443:
    case 444:
    case 452:
    case 453:
    case 454:
    case 455:
    case 456:
    case 457:
    case 461:
    case 462:
    case 463:
    case 464:
    case 465:
    case 466:
    case 467:
    case 468:
    case 469:
    case 470:
    case 471:
    case 475:
    case 480:
    case 481:
    case 482:
    case 483:
    case 484:
    case 485:
    case 486:
    case 487:
    case 488:
    case 489:
    case 490:
    case 491:
    case 493:
    case 497:
    case 499:
    case 504:
    case 505:
    case 506:
    case 509:
    case 510:
    case 511:
    case 518:
    case 521:
    case 522:
    case 523:
    case 524:
    case 525:
    case 526:
    case 527:
    case 529:
    case 530:
    case 531:
    case 532:
    case 533:
    case 538:
    case 542:
    case 543:
    case 544:
    case 545:
    case 547:
    case 548:
    case 549:
    case 550:
    case 551:
    case 552:
    case 553:
    case 554:
    case 555:
    case 556:
    case 558:
    case 559:
    case 560:
    case 564:
    case 565:
    case 567:
    case 568:
    case 569:
    case 570:
    case 572:
    case 573:
    case 580:
    case 581:
    case 582:
    case 590:
    case 591:
    case 592:
    case 594:
    case 595:
    case 597:
    case 598:
    case 599:
    case 600:
    case 601:
    case 602:
    case 603:
    case 604:
    case 605:
    case 606:
    case 607:
    case 608:
    case 609:
    case 610:
    case 611:
    case 612:
    case 613:
    case 614:
    case 615:
    case 617:
    case 619:
    case 620:
    case 621:
    case 622:
    case 623:
    case 629:
    case 632:
    case 636:
    case 638:
    case 639:
    case 640:
    case 642:
    case 643:
    case 644:
    case 645:
    case 647:
    case 648:
    case 649:
    case 651:
    case 652:
    case 653:
    case 654:
    case 655:
    case 657:
    case 658:
    case 660:
    case 663:
    case 664:
    case 665:
        /* 1x1 KillTile drops nothing. WorldGen.cs 48322-48641. */
        return TR_TICK_OK;
    default:
        /* C# unmatched types keep dropItem = 0. */
        return TR_TICK_OK;
    }
}

int32_t tr_world_kill_wall_get_item_drops(int32_t wall)
{
    /* WorldGen.KillWall_GetItemDrops WorldGen.cs 43730-44388. */
    int32_t result;

    switch (wall) {
    case 237:
        return 4233;
    case 238:
        return 4234;
    case 239:
        return 4235;
    case 240:
        return 4236;
    case 246:
        return 4486;
    case 247:
        return 4487;
    case 248:
        return 4488;
    case 249:
        return 4489;
    case 250:
        return 4490;
    case 251:
        return 4491;
    case 252:
        return 4492;
    case 253:
        return 4493;
    case 254:
        return 4494;
    case 255:
        return 4495;
    case 314:
        return 4647;
    case 256:
        return 4496;
    case 257:
        return 4497;
    case 258:
        return 4498;
    case 259:
        return 4499;
    case 260:
        return 4500;
    case 261:
        return 4501;
    case 262:
        return 4502;
    case 263:
        return 4503;
    case 264:
        return 4504;
    case 265:
        return 4505;
    case 266:
        return 4506;
    case 267:
        return 4507;
    case 268:
        return 4508;
    case 269:
        return 4509;
    case 270:
        return 4510;
    case 271:
        return 4511;
    case 274:
        return 4512;
    case 275:
        return 3273;
    case 276:
        return 4513;
    case 277:
        return 4514;
    case 278:
        return 4515;
    case 279:
        return 4516;
    case 280:
        return 4517;
    case 281:
        return 4518;
    case 282:
        return 4519;
    case 283:
        return 4520;
    case 284:
        return 4521;
    case 285:
        return 4522;
    case 286:
        return 4523;
    case 287:
        return 4524;
    case 288:
        return 4525;
    case 289:
        return 4526;
    case 290:
        return 4527;
    case 291:
        return 4528;
    case 292:
        return 4529;
    case 293:
        return 4530;
    case 294:
        return 4531;
    case 295:
        return 4532;
    case 296:
        return 4533;
    case 297:
        return 4534;
    case 298:
        return 4535;
    case 299:
        return 4536;
    case 300:
        return 4537;
    case 301:
        return 4538;
    case 302:
        return 4539;
    case 303:
        return 4540;
    case 304:
        return 3340;
    case 305:
        return 3341;
    case 306:
        return 3342;
    case 307:
        return 3343;
    case 308:
        return 3344;
    case 309:
        return 3345;
    case 310:
        return 3346;
    case 311:
        return 3348;
    default:
        result = 0;
        if (wall == 168)
            result = 2696;
        if (wall == 169)
            result = 2698;
        if (wall == 226)
            result = 3752;
        if (wall == 227)
            result = 3753;
        if (wall == 228)
            result = 3760;
        if (wall == 229)
            result = 3761;
        if (wall == 230)
            result = 3762;
        if (wall == 142)
            result = 2263;
        if (wall == 143)
            result = 2264;
        if (wall == 144)
            result = 2271;
        if (wall == 149)
            result = 2505;
        if (wall == 150)
            result = 2507;
        if (wall == 151)
            result = 2506;
        if (wall == 152)
            result = 2508;
        if (wall == 316)
            result = 5216;
        if (wall == 317)
            result = 5217;
        if (wall == 245)
            result = 4424;
        if (wall == 315)
            result = 4667;
        if (wall == 1)
            result = 26;
        if (wall == 4)
            result = 93;
        if (wall == 5)
            result = 130;
        if (wall == 6)
            result = 132;
        if (wall == 7)
            result = 135;
        if (wall == 8)
            result = 138;
        if (wall == 9)
            result = 140;
        if (wall == 10)
            result = 142;
        if (wall == 11)
            result = 144;
        if (wall == 12)
            result = 146;
        if (wall == 14)
            result = 330;
        if (wall == 224)
            result = 3472;
        if (wall == 323)
            result = 5409;
        if (wall == 324)
            result = 5410;
        if (wall == 325)
            result = 5411;
        if (wall == 326)
            result = 5412;
        if (wall == 327)
            result = 5413;
        if (wall == 328)
            result = 5414;
        if (wall == 329)
            result = 5415;
        if (wall == 330)
            result = 5416;
        if (wall == 331)
            result = 5418;
        if (wall == 332)
            result = 5420;
        if (wall == 333)
            result = 5422;
        if (wall == 334)
            result = 5424;
        if (wall == 335)
            result = 5426;
        if (wall == 336)
            result = 5428;
        if (wall == 337)
            result = 5434;
        if (wall == 338)
            result = 5436;
        if (wall == 339)
            result = 5430;
        if (wall == 340)
            result = 5432;
        if (wall == 341)
            result = 5445;
        if (wall == 342)
            result = 5446;
        if (wall == 343)
            result = 5447;
        if (wall == 344)
            result = 5448;
        if (wall == 345)
            result = 5449;
        if (wall == 346)
            result = 5450;
        if (wall == 177)
            result = 3067;
        if (wall == 167)
            result = 2691;
        if (wall == 60)
            result = 3584;
        if (wall == 231)
            result = 3952;
        if (wall == 232)
            result = 3954;
        if (wall == 225)
            result = 3751;
        if (wall == 233)
            result = 3956;
        if (wall == 234)
            result = 4052;
        if (wall == 235)
            result = 4053;
        if (wall == 236)
            result = 4140;
        if (wall == 312)
            result = 4565;
        if (wall == 313)
            result = 4548;
        if (wall == 319)
            result = 5307;
        if (wall == 318)
            result = 5291;
        if (wall == 179)
            result = 3083;
        if (wall == 183)
            result = 3082;
        if (wall == 321)
            result = 5397;
        if (wall == 322)
            result = 5399;
        if (wall == 181)
            result = 3089;
        if (wall == 184)
            result = 3088;
        if (wall == 186)
            result = 3238;
        if (wall == 320)
            result = 5396;
        if (wall >= 153 && wall <= 166) {
            switch (wall) {
            }
        }
        if (wall == 136)
            result = 2169;
        if (wall == 137)
            result = 2170;
        if (wall == 172)
            result = 2788;
        if (wall == 242)
            result = 4279;
        if (wall == 243)
            result = 4280;
        if (wall == 145)
            result = 2333;
        if (wall == 16)
            result = 30;
        if (wall == 17)
            result = 135;
        if (wall == 18)
            result = 138;
        if (wall == 19)
            result = 140;
        if (wall == 20)
            result = 330;
        if (wall == 21)
            result = 392;
        if (wall == 86 || wall == 108)
            result = 1126;
        if (wall == 173)
            result = 2789;
        if (wall == 174)
            result = 2790;
        if (wall == 175)
            result = 2791;
        if (wall == 176)
            result = 2861;
        if (wall == 182)
            result = 3101;
        if (wall == 133)
            result = 2158;
        if (wall == 134)
            result = 2159;
        if (wall == 135)
            result = 2160;
        else if (wall == 113)
            result = 1726;
        else if (wall == 114)
            result = 1728;
        else if (wall == 115)
            result = 1730;
        else if (wall == 146)
            result = 2432;
        else if (wall == 147)
            result = 2433;
        else if (wall == 148)
            result = 2434;
        if (wall >= 116 && wall <= 125)
            result = 1948 + wall - 116;
        if (wall >= 126 && wall <= 132)
            result = 2008 + wall - 126;
        if (wall == 22)
            result = 417;
        if (wall == 23)
            result = 418;
        if (wall == 24)
            result = 419;
        if (wall == 25)
            result = 420;
        if (wall == 26)
            result = 421;
        if (wall == 29)
            result = 587;
        if (wall == 30)
            result = 592;
        if (wall == 31)
            result = 595;
        if (wall == 32)
            result = 605;
        if (wall == 33)
            result = 606;
        if (wall == 34)
            result = 608;
        if (wall == 35)
            result = 610;
        if (wall == 36)
            result = 615;
        if (wall == 37)
            result = 616;
        if (wall == 38)
            result = 617;
        if (wall == 39)
            result = 618;
        if (wall == 41)
            result = 622;
        if (wall == 42)
            result = 623;
        if (wall == 43)
            result = 624;
        if (wall == 44)
            result = 663;
        if (wall == 45)
            result = 720;
        if (wall == 46)
            result = 721;
        if (wall == 47)
            result = 722;
        if (wall == 66)
            result = 745;
        if (wall == 67)
            result = 746;
        if (wall == 68)
            result = 747;
        if (wall == 84)
            result = 884;
        if (wall == 72)
            result = 750;
        if (wall == 73)
            result = 752;
        if (wall == 74)
            result = 764;
        if (wall == 85)
            result = 927;
        if (wall == 75)
            result = 768;
        if (wall == 76)
            result = 769;
        if (wall == 77)
            result = 770;
        if (wall == 82)
            result = 825;
        if (wall == 27)
            result = 479;
        if (wall == 106)
            result = 1447;
        if (wall == 107)
            result = 1448;
        if (wall == 109)
            result = 1590;
        if (wall == 110)
            result = 1592;
        if (wall == 111)
            result = 1594;
        if (wall == 78)
            result = 1723;
        if (wall == 87 || wall == 112)
            result = 1102;
        if (wall == 94 || wall == 100)
            result = 1378;
        if (wall == 95 || wall == 101)
            result = 1379;
        if (wall == 96 || wall == 102)
            result = 1380;
        if (wall == 97 || wall == 103)
            result = 1381;
        if (wall == 98 || wall == 104)
            result = 1382;
        if (wall == 99 || wall == 105)
            result = 1383;
        if (wall == 241)
            result = 4260;
        if (wall >= 88 && wall <= 93)
            result = 1267 + wall - 88;
        if (wall >= 138 && wall <= 141)
            result = 2210 + wall - 138;
        return result;
    }
}
