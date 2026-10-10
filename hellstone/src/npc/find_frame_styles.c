/* Remaining NPC.VanillaFindFrame arms for this lane.
 * Oracle: NPC.cs 50539-58430. Unreached inner branches stay fail-closed. */

#include "terraria/npc/npc.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"

#include <math.h>
#include <stdint.h>

int tr_npc_find_frame_is_town_like_type(int32_t type)
{
    /* VanillaFindFrame shared town/fighter case. NPC.cs 52064-52153. */
    switch (type) {
    case 17:
    case 18:
    case 19:
    case 20:
    case 21:
    case 22:
    case 26:
    case 27:
    case 28:
    case 31:
    case 37:
    case 38:
    case 44:
    case 54:
    case 73:
    case 77:
    case 78:
    case 79:
    case 80:
    case 104:
    case 107:
    case 108:
    case 120:
    case 124:
    case 140:
    case 142:
    case 159:
    case 160:
    case 162:
    case 167:
    case 178:
    case 181:
    case 185:
    case 196:
    case 197:
    case 198:
    case 201:
    case 202:
    case 203:
    case 207:
    case 208:
    case 209:
    case 212:
    case 213:
    case 227:
    case 228:
    case 229:
    case 287:
    case 294:
    case 295:
    case 296:
    case 310:
    case 311:
    case 312:
    case 313:
    case 314:
    case 322:
    case 323:
    case 324:
    case 326:
    case 338:
    case 339:
    case 340:
    case 353:
    case 368:
    case 369:
    case 441:
    case 453:
    case 460:
    case 462:
    case 463:
    case 489:
    case 534:
    case 550:
    case 588:
    case 630:
    case 632:
    case 633:
    case 635:
    case 637:
    case 638:
    case 656:
    case 663:
    case 670:
    case 678:
    case 679:
    case 680:
    case 681:
    case 682:
    case 683:
    case 684:
        return 1;
    default:
        return 0;
    }
}

static int is_like_town(const tr_tick_npc_t *npc)
{
    if (tr_npc_sets_acts_like_town_npc(npc->type))
        return 1;
    return npc->town_npc ? 1 : 0;
}

static int can_talk(const tr_tick_npc_t *npc)
{
    /* NPC.CanTalk. NPC.cs 773-778. */
    if (is_like_town(npc) && npc->ai_style == 7 && npc->velocity.y == 0.0f)
        return tr_npc_sets_is_town_pet(npc->type) ? 0 : 1;
    return 0;
}

static int town_talk_frames(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num,
                            int32_t num237)
{
    int32_t type = npc->type;
    int32_t num267;
    int32_t num17;
    int flag12;
    int32_t num268 = 0;
    int32_t num269 = 0;
    uint32_t u1;
    uint32_t u2;

    /* Talking frames. NPC.cs 52589-52643. EmoteBubble is unreached on a
     * 1-tick capture with frameCounter near 0 and stays fail-closed. */
    npc->frame_counter += 1.0;
    num267 = npc->frame.y / num;
    num17 = num237 - num267;
    u1 = (uint32_t)(num17 - 1);
    u2 = (uint32_t)(num17 - 4);
    if (u1 > 1u && u2 > 1u && num267 != 0) {
        npc->frame.y = 0;
        npc->frame_counter = 0.0;
    }
    flag12 = (npc->ai[0] == 3.0f) ? 1 : 0;
    if (npc->frame_counter == 216.0 && sim->world.net_mode != 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame talk emote NPC.cs 52613");
    if (npc->frame_counter == 320.0 && sim->world.net_mode != 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame talk emote NPC.cs 52619");
    if (npc->frame_counter == 70.0 && sim->world.net_mode != 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame talk emote NPC.cs 52626");
    if (npc->frame_counter < 10.0)
        num268 = 0;
    else if (npc->frame_counter < 16.0)
        num268 = num237 - 5;
    else if (npc->frame_counter < 46.0)
        num268 = num237 - 4;
    else if (npc->frame_counter < 60.0)
        num268 = num237 - 5;
    else if (npc->frame_counter < 216.0)
        num268 = 0;
    else if (npc->frame_counter < 286.0)
        num268 = ((fmod(npc->frame_counter, 12.0) < 6.0) ? (num237 - 2) : 0);
    else if (npc->frame_counter < 320.0)
        num268 = 0;
    else
        num268 = ((npc->frame_counter < 420.0)
                  ? ((fmod(npc->frame_counter, 16.0) < 8.0) ? (num237 - 2) : 0)
                  : 0);

    if (npc->frame_counter < 70.0)
        num269 = 0;
    else if (npc->frame_counter < 160.0)
        num269 = ((fmod(npc->frame_counter, 16.0) < 8.0) ? (num237 - 2) : 0);
    else if (npc->frame_counter < 166.0)
        num269 = num237 - 5;
    else if (npc->frame_counter < 186.0)
        num269 = num237 - 4;
    else if (npc->frame_counter < 200.0)
        num269 = num237 - 5;
    else if (npc->frame_counter < 320.0)
        num269 = 0;
    else if (npc->frame_counter < 326.0)
        num269 = num237 - 1;
    else
        num269 = 0;

    (void)type;
    npc->frame.y = num * (flag12 ? num268 : num269);
    if (npc->frame_counter >= 420.0)
        npc->frame_counter = 0.0;
    return TR_TICK_OK;
}

static int town_walk_frames(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num,
                            int32_t num236)
{
    int32_t type = npc->type;
    int32_t num287 = 6;
    int32_t num288;
    int32_t count;

    /* Walk frame counter. NPC.cs 52819-52868. */
    if (type == 632)
        num287 = 12;
    if (type == 534)
        num287 = 12;
    if (type == 638)
        num287 = 12;
    if (type == 656)
        num287 = 12;
    if (tr_npc_sets_is_town_slime(type))
        num287 = 12;
    if (type == 489) {
        num287 = 8;
        npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
        npc->frame_counter += 0.5;
    } else {
        npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
        npc->frame_counter += 1.0;
    }
    if (type == 462)
        num287 = 9;
    num288 = num * 2;
    if (type == 638)
        num288 = num * 9;
    if (type == 656)
        num288 = num;
    if (tr_npc_sets_is_town_slime(type))
        num288 = num;
    if (npc->frame.y < num288)
        npc->frame.y = num288;
    if (npc->frame_counter > (double)num287) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame town walk type NPC.cs 52867");
    count = sim->world.npc_frame_count[type];
    if (npc->frame.y / num >= count - num236)
        npc->frame.y = num288;
    return TR_TICK_OK;
}

static int town_shooting_frame(int32_t type, float circle_y)
{
    /* NPC.GetShootingFrame. NPC.cs 50352-50376. Town-attack Guide/Arms Dealer. */
    int32_t n = -4;
    if (circle_y < -0.3f)
        n = 1;
    if (circle_y < -0.1f)
        n = 0;
    if (circle_y > 0.1f)
        n = 2;
    if (circle_y > 0.3f)
        n = 3;
    if (type == 228 || type == 229 || type == 209 || type == 22 || type == 368) {
        if (n == -4)
            n = 1;
        if (circle_y >= -0.1f)
            n++;
    }
    return n;
}

int tr_npc_find_frame_town_like(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type;
    int32_t num236;
    int32_t num237;
    int32_t count;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "town-like FindFrame");
    type = npc->type;
    if (!tr_npc_find_frame_is_town_like_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame town type NPC.cs 52073");
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame town type NPC.cs 52073");
    /* Client TownNPCProfiles texture arm is `false && !dedServ`. NPC.cs 52156. */
    num236 = is_like_town(npc) ? tr_npc_sets_extra_frames_count(type) : 0;
    if (npc->velocity.y == 0.0f) {
        if (npc->direction == 1)
            npc->sprite_direction = 1;
        if (npc->direction == -1)
            npc->sprite_direction = -1;
        /* NPC.cs 52172-52173. Town slimes face the other way. */
        if (tr_npc_sets_is_town_slime(type))
            npc->sprite_direction *= -1;
        count = sim->world.npc_frame_count[type];
        num237 = count - tr_npc_sets_attack_frame_count(type);
        if (npc->ai[0] == 23.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame town ai[0]=23 NPC.cs 52176");
        if (npc->ai[0] >= 20.0f && npc->ai[0] <= 22.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame town ai[0] 20-22 NPC.cs 52192");
        if (npc->ai[0] == 2.0f) {
            /* NPC.cs 52354-52368. */
            npc->frame_counter += 1.0;
            if (npc->frame.y / num == num237 - 1 && npc->frame_counter >= 5.0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            } else if (npc->frame.y / num == 0 && npc->frame_counter >= 40.0) {
                npc->frame.y = num * (num237 - 1);
                npc->frame_counter = 0.0;
            } else if (npc->frame.y != 0 && npc->frame.y != num * (num237 - 1)) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 11.0f) {
            /* Pirate anim. NPC.cs 52369-52404. Dust/Gore/Emote are presentation. */
            int32_t fy = npc->frame.y / num;
            npc->frame_counter += 1.0;
            if (fy == num237 - 1 && npc->frame_counter >= 50.0) {
                if (npc->frame_counter == 50.0) {
                    (void)tr_rng_next_max(&sim->main_rand, 4, 52373u);
                    if (tr_rng_next_max(&sim->main_rand, 30, 52381u) == 0)
                        (void)tr_rng_next_range(&sim->main_rand, 580, 583, 52382u);
                }
                if (npc->frame_counter >= 100.0
                    && tr_rng_next_max(&sim->main_rand, 20, 52390u) == 0) {
                    npc->frame.y = 0;
                    npc->frame_counter = 0.0;
                }
            } else if (fy == 0 && npc->frame_counter >= 20.0) {
                npc->frame.y = num * (num237 - 1);
                npc->frame_counter = 0.0;
            } else if (npc->frame.y != 0
                       && npc->frame.y != num * (num237 - 1)) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 5.0f) {
            /* Sitting. NPC.cs 52405-52410. */
            npc->frame.y = num * (num237 - 3);
            if (type == 637)
                npc->frame.y = num * 19;
            npc->frame_counter = 0.0;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 6.0f) {
            /* Party player frames. NPC.cs 52412-52439. Dust is presentation. */
            int32_t num245 = npc->frame.y / num;
            int32_t num17 = num237 - num245;
            int32_t num246;
            npc->frame_counter += 1.0;
            if ((uint32_t)(num17 - 1) > 1u && (uint32_t)(num17 - 4) > 1u
                && num245 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            if (npc->frame_counter < 10.0)
                num246 = 0;
            else if (npc->frame_counter < 16.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 46.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 60.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 66.0)
                num246 = 0;
            else if (npc->frame_counter < 72.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 102.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 108.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 114.0)
                num246 = 0;
            else if (npc->frame_counter < 120.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 150.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 156.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 162.0)
                num246 = 0;
            else if (npc->frame_counter < 168.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 198.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 204.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 210.0)
                num246 = 0;
            else if (npc->frame_counter < 216.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 246.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 252.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 258.0)
                num246 = 0;
            else if (npc->frame_counter < 264.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 294.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 300.0)
                num246 = num237 - 5;
            else
                num246 = 0;
            npc->frame.y = num * num246;
            if (npc->frame_counter >= 300.0)
                npc->frame_counter = 0.0;
            return TR_TICK_OK;
        }
        if ((npc->ai[0] == 7.0f || npc->ai[0] == 19.0f)
            && !tr_npc_sets_is_town_pet(type)) {
            /* Look-at-player. NPC.cs 52441-52467. EmoteBubble is presentation. */
            int32_t num249 = npc->frame.y / num;
            int32_t num17 = num237 - num249;
            int32_t num250 = 0;
            npc->frame_counter += 1.0;
            if ((uint32_t)(num17 - 1) > 1u && (uint32_t)(num17 - 4) > 1u
                && num249 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            if (npc->frame_counter < 16.0)
                num250 = 0;
            else if (npc->frame_counter == 16.0)
                num250 = 0;
            else if (npc->frame_counter < 128.0)
                num250 = (fmod(npc->frame_counter, 16.0) < 8.0)
                    ? (num237 - 2) : 0;
            else if (npc->frame_counter < 160.0)
                num250 = 0;
            else if (npc->frame_counter != 160.0)
                num250 = (npc->frame_counter < 220.0)
                    ? ((fmod(npc->frame_counter, 12.0) < 6.0)
                       ? (num237 - 2) : 0)
                    : 0;
            npc->frame.y = num * num250;
            if (npc->frame_counter >= 220.0)
                npc->frame_counter = 0.0;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 9.0f) {
            /* PlotTileLine interact. NPC.cs 52468-52486. */
            int32_t num251 = npc->frame.y / num;
            int32_t num17 = num237 - num251;
            int32_t num252;
            npc->frame_counter += 1.0;
            if ((uint32_t)(num17 - 1) > 1u && (uint32_t)(num17 - 4) > 1u
                && num251 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            if (npc->frame_counter < 10.0)
                num252 = 0;
            else if (npc->frame_counter < 16.0)
                num252 = num237 - 5;
            else
                num252 = num237 - 4;
            if (npc->ai[1] < 16.0f)
                num252 = num237 - 5;
            if (npc->ai[1] < 10.0f)
                num252 = 0;
            npc->frame.y = num * num252;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 18.0f) {
            /* Tavernkeep player. NPC.cs 52487-52512. */
            int32_t num253 = npc->frame.y / num;
            int32_t num17 = num237 - num253;
            int32_t num254 = 0;
            npc->frame_counter += 1.0;
            if ((uint32_t)(num17 - 1) > 1u && (uint32_t)(num17 - 4) > 1u
                && num253 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            if (npc->frame_counter < 10.0)
                num254 = 0;
            else if (npc->frame_counter < 16.0)
                num254 = num237 - 1;
            else
                num254 = num237 - 2;
            if (npc->ai[1] < 16.0f)
                num254 = num237 - 1;
            if (npc->ai[1] < 10.0f)
                num254 = 0;
            num254 = count - 2;
            npc->frame.y = num * num254;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 10.0f || npc->ai[0] == 13.0f) {
            /* Thrown / nurse heal frames. NPC.cs 52513-52532. */
            int32_t num255;
            int32_t num17;
            int32_t num256 = 10;
            int32_t num257 = 6;
            int32_t num258;
            npc->frame_counter += 1.0;
            num255 = npc->frame.y / num;
            num17 = num255 - num237;
            if ((uint32_t)num17 > 3u && num255 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            if (type == 633) {
                num256 = 0;
                num257 = 2;
            }
            if (npc->frame_counter < (double)num256)
                num258 = 0;
            else if (npc->frame_counter < (double)(num256 + num257))
                num258 = num237;
            else if (npc->frame_counter < (double)(num256 + num257 * 2))
                num258 = num237 + 1;
            else if (npc->frame_counter < (double)(num256 + num257 * 3))
                num258 = num237 + 2;
            else if (npc->frame_counter < (double)(num256 + num257 * 4))
                num258 = num237 + 3;
            else
                num258 = 0;
            npc->frame.y = num * num258;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 15.0f) {
            /* Melee swing frames. NPC.cs 52533-52545. */
            int32_t num259;
            int32_t num17;
            float num260;
            int32_t num261;
            int32_t atk = tr_npc_sets_attack_time(type);
            npc->frame_counter += 1.0;
            num259 = npc->frame.y / num;
            num17 = num259 - num237;
            if ((uint32_t)num17 > 3u && num259 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            num260 = (atk == 0) ? 0.0f : (npc->ai[1] / (float)atk);
            if (num260 > 0.65f)
                num261 = num237;
            else if (num260 > 0.5f)
                num261 = num237 + 1;
            else if (num260 > 0.35f)
                num261 = num237 + 2;
            else if (num260 > 0.0f)
                num261 = num237 + 3;
            else
                num261 = 0;
            npc->frame.y = num * num261;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 25.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame town ai[0]=25 NPC.cs 52547");
        if (npc->ai[0] == 12.0f) {
            /* Shooting frames. NPC.cs 52550-52560. Town-attack Guide/Arms Dealer. */
            int32_t num262;
            int32_t num17;
            int32_t num263;
            npc->frame_counter += 1.0;
            num262 = npc->frame.y / num;
            num17 = num262 - num237;
            if ((uint32_t)num17 > 4u && num262 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            num263 = num237 + town_shooting_frame(type, npc->ai[2]);
            npc->frame.y = num * num263;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 14.0f || npc->ai[0] == 24.0f) {
            /* Magic aura frames. NPC.cs 52562-52583. EmoteBubble is presentation. */
            int32_t num264;
            int32_t num17;
            int32_t num265 = 12;
            int32_t num266;
            npc->frame_counter += 1.0;
            num264 = npc->frame.y / num;
            num17 = num264 - num237;
            if ((uint32_t)num17 > 1u && num264 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            num266 = (fmod(npc->frame_counter, (double)num265) * 2.0
                      < (double)num265) ? num237 : (num237 + 1);
            npc->frame.y = num * num266;
            if (npc->ai[0] == 24.0f && npc->frame_counter >= 240.0)
                npc->frame.y = 0;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 1001.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame town ai[0]=1001 NPC.cs 52585");
        if (can_talk(npc) && (npc->ai[0] == 3.0f || npc->ai[0] == 4.0f))
            return town_talk_frames(sim, npc, num, num237);
        if (can_talk(npc) && (npc->ai[0] == 16.0f || npc->ai[0] == 17.0f))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame town ai[0]=16 NPC.cs 52644");
        if (npc->velocity.x == 0.0f) {
            /* Idle. NPC.cs 52794-52817. */
            if (type == 638)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented FindFrame type 638 idle NPC.cs 52795");
            if (type == 140 || type == 489) {
                npc->frame.y = num;
                npc->frame_counter = 0.0;
            } else {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            return TR_TICK_OK;
        }
        return town_walk_frames(sim, npc, num, num236);
    }

    /* Airborne. NPC.cs 52874-52928. */
    if (type == 462) {
        /* Fritz mid-air. NPC.cs 52874-52881. */
        npc->frame_counter = 0.0;
        npc->frame.y = npc->velocity.y < 0.0f ? num : num * 2;
        return TR_TICK_OK;
    }
    if (tr_npc_sets_is_town_slime(type)) {
        /* Slime hop frames. NPC.cs 52884-52919. */
        int32_t num289 = npc->frame.y / num;
        npc->sprite_direction = -npc->direction;
        if (npc->velocity.y < 0.0f) {
            if (num289 < 2 || num289 > 3) {
                num289 = 2;
                npc->frame_counter = -1.0;
            }
            if ((npc->frame_counter += 1.0) >= 4.0) {
                npc->frame_counter = 0.0;
                num289++;
                if (num289 >= 3)
                    num289 = 3;
            }
            npc->frame.y = num289 * num;
        } else if (npc->velocity.y > 0.0f) {
            if (num289 < 3 || num289 > 6) {
                num289 = 3;
                npc->frame_counter = -1.0;
            }
            if ((npc->frame_counter += 1.0) >= 4.0) {
                npc->frame_counter = 0.0;
                num289++;
                if (num289 >= 6)
                    num289 = 6;
            }
            npc->frame.y = num289 * num;
        }
    } else {
        npc->frame_counter = 0.0;
        npc->frame.y = num;
    }
    if (type == 489 || type == 21 || type == 31 || type == 294 || type == 326
        || type == 295 || type == 296 || type == 44 || type == 77 || type == 120
        || type == 140 || type == 159 || type == 167 || type == 197
        || type == 201 || type == 202)
        npc->frame.y = 0;
    if (type == 638)
        npc->frame.y = num * 8;
    return TR_TICK_OK;
}

int tr_npc_find_frame_owl(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type;
    int32_t count;
    int32_t num57;
    int32_t num58;
    int32_t num59;
    int32_t num60;
    int32_t fc;

    /* Owl. NPC.cs 55957-56006. */
    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "owl FindFrame");
    type = npc->type;
    npc->sprite_direction = -npc->direction;
    npc->rotation = npc->velocity.x * 0.1f;
    if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
        num57 = npc->frame.y / num;
        if (num57 < 0 || num57 >= 8)
            npc->frame.y = 0;
        fc = tr_f64_to_i32(npc->frame_counter);
        if (fc % 40 != 0
            || tr_rng_next_max(&sim->main_rand, 80, 55965u) == 0)
            npc->frame_counter += 1.0;
        {
            double fc1 = npc->frame_counter + 1.0;
            double rem = fc1 - 40.0 * (double)tr_f64_to_i32(fc1 / 40.0);
            if (rem == 39.0)
                npc->frame_counter = (double)(40 * tr_rng_next_max(&sim->main_rand,
                                                                   3, 55969u));
        }
        fc = tr_f64_to_i32(npc->frame_counter);
        num58 = (fc % 40) / 10;
        num59 = fc / 40;
        num60 = 0;
        switch (num59) {
        case 0:
            if (num58 == 3)
                num58 = 1;
            num60 = num58;
            break;
        case 1:
            if (num58 == 3)
                num58 = 1;
            num60 = 0;
            if (num58 != 0)
                num60 = 2 + num58;
            break;
        case 2:
            num60 = 0;
            if (num58 != 0)
                num60 = 4 + num58;
            break;
        default:
            break;
        }
        npc->frame.y = num * num60;
        return TR_TICK_OK;
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 5.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame owl type NPC.cs 56003");
    count = sim->world.npc_frame_count[type];
    if (npc->frame.y >= num * count || npc->frame.y < num * 8)
        npc->frame.y = num * 8;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style2_extra(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type;
    int32_t count;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "style-2 extra FindFrame");
    type = npc->type;
    if (type == 133) {
        /* NPC.cs 56268-56288. */
        if (npc->velocity.x > 0.0f) {
            npc->sprite_direction = 1;
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x);
        }
        if (npc->velocity.x < 0.0f) {
            npc->sprite_direction = -1;
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x)
                + 3.14f;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 8.0)
            npc->frame.y = num;
        else
            npc->frame.y = 0;
        if (npc->frame_counter >= 16.0) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
        }
        if ((double)npc->life < (double)npc->life_max * 0.5)
            npc->frame.y += num * 2;
        return TR_TICK_OK;
    }
    if (type == 116) {
        /* NPC.cs 56289-56305. */
        if (npc->velocity.x > 0.0f) {
            npc->sprite_direction = 1;
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x);
        }
        if (npc->velocity.x < 0.0f) {
            npc->sprite_direction = -1;
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x)
                + 3.14f;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 5.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (type < 0 || type >= 688)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 56303");
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
        return TR_TICK_OK;
    }
    if (type == 170 || type == 171 || type == 180) {
        /* NPC.cs 55750-55761. */
        npc->sprite_direction = npc->direction;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * 14)
            npc->frame.y = 0;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-2 type NPC.cs 56208");
}

int tr_npc_find_frame_style16_extra(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type;
    int32_t count;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "style-16 extra FindFrame");
    type = npc->type;
    if (type != 615)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-16 type NPC.cs 56348");
    /* NPC.cs 56380-56391. */
    npc->sprite_direction = npc->direction;
    if (!npc->wet && npc->ai[2] == 1.0f) {
        npc->frame.y = 4 * num;
        return TR_TICK_OK;
    }
    if (!npc->wet)
        npc->frame_counter += 1.0;
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 56348");
    count = sim->world.npc_frame_count[type];
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= (double)(7 * (count - 1)))
        npc->frame_counter = 0.0;
    npc->frame.y = tr_f64_to_i32(npc->frame_counter / 7.0) * num;
    return TR_TICK_OK;
}

static int32_t frame_count_of(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 688)
        return 0;
    return sim->world.npc_frame_count[type];
}

static void face_on_ground(tr_tick_npc_t *npc)
{
    if (npc->direction == 1)
        npc->sprite_direction = 1;
    if (npc->direction == -1)
        npc->sprite_direction = -1;
}

int tr_npc_find_frame_critter_supported(int32_t type)
{
    switch (type) {
    case 46: case 303: case 337: case 443: case 540: case 614:
    case 646: case 647: case 648: case 649: case 650: case 651: case 652:
    case 299: case 538: case 539:
    case 639: case 640: case 641: case 642: case 643: case 644: case 645:
    case 148: case 149:
    case 300: case 447: case 610:
    case 361: case 445: case 687:
        return 1;
    default:
        return 0;
    }
}

int tr_npc_find_frame_critter(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type = npc->type;
    int32_t count = frame_count_of(sim, type);

    switch (type) {
    case 46: case 303: case 337: case 443: case 540: case 614:
    case 646: case 647: case 648: case 649: case 650: case 651: case 652:
        /* Bunny family. NPC.cs 58329-58375. */
        if (npc->velocity.y == 0.0f) {
            face_on_ground(npc);
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
                return TR_TICK_OK;
            }
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 6.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= count)
                npc->frame.y = 0;
        } else if (npc->velocity.y < 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 4;
        } else if (npc->velocity.y > 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 6;
        }
        return TR_TICK_OK;
    case 299: case 538: case 539:
    case 639: case 640: case 641: case 642: case 643: case 644: case 645:
        /* Squirrel family. NPC.cs 58012-58053. */
        if (npc->velocity.y == 0.0f) {
            face_on_ground(npc);
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
                return TR_TICK_OK;
            }
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 0.5f);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 6.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= count - 1)
                npc->frame.y = num;
        } else if (npc->velocity.y < 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 2;
        } else if (npc->velocity.y > 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 4;
        }
        return TR_TICK_OK;
    case 148: case 149: case 168: case 470: {
        /* Penguins. NPC.cs 57954-58011. */
        int32_t num50 = 0;
        if (npc->local_ai[0] == 2.0f) num50 = 3;
        if (npc->local_ai[0] == 3.0f) num50 = 6;
        if (npc->local_ai[0] == 4.0f) num50 = 9;
        num50 *= num;
        if (npc->velocity.y == 0.0f) {
            face_on_ground(npc);
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = num50;
                npc->frame_counter = 0.0;
                return TR_TICK_OK;
            }
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
            if (npc->frame_counter < 6.0) {
                npc->frame.y = num50;
                return TR_TICK_OK;
            }
            if (npc->frame_counter < 12.0) {
                npc->frame.y = num + num50;
                return TR_TICK_OK;
            }
            if (npc->frame_counter < 15.0) {
                npc->frame.y = num * 2 + num50;
                return TR_TICK_OK;
            }
            npc->frame_counter = 0.0;
            npc->frame.y = num * 2 + num50;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 2 + num50;
        }
        return TR_TICK_OK;
    }
    case 300: case 447: case 610:
        /* Mouse and rat. NPC.cs 58054-58140 (identical arms). */
        if (npc->velocity.y == 0.0f) {
            face_on_ground(npc);
            if (npc->velocity.x == 0.0f) {
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 8.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num > 1)
                    npc->frame.y = 0;
                return TR_TICK_OK;
            }
        }
        npc->frame_counter += (double)(fabsf(npc->velocity.x) * 0.5f);
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y / num >= count)
            npc->frame.y = num * 2;
        return TR_TICK_OK;
    case 361: case 445: case 687:
        /* Frogs. NPC.cs 58141-58195. */
        npc->sprite_direction = npc->direction;
        if (npc->wet) {
            npc->frame_counter = 0.0;
            if (npc->velocity.x > 0.25f || npc->velocity.x < -0.25f)
                npc->frame.y = num * 10;
            else if (npc->velocity.x > 0.15f || npc->velocity.x < -0.15f)
                npc->frame.y = num * 11;
            else
                npc->frame.y = num * 12;
        } else if (npc->velocity.y == 0.0f) {
            if (npc->velocity.x == 0.0f) {
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 6.0) {
                    npc->frame_counter = 0.0;
                    npc->frame.y += num;
                }
                if (npc->frame.y > num * 5)
                    npc->frame.y = 0;
                return TR_TICK_OK;
            }
            npc->frame_counter += 1.0;
            if (npc->frame_counter < 6.0) {
                npc->frame.y = 0;
                return TR_TICK_OK;
            }
            if (npc->frame_counter < 12.0) {
                npc->frame.y = num * 6;
                return TR_TICK_OK;
            }
            if (npc->frame_counter < 18.0) {
                npc->frame.y = num * 8;
                return TR_TICK_OK;
            }
            npc->frame.y = num * 9;
            if (npc->frame_counter >= 23.0)
                npc->frame_counter = 0.0;
        } else if (npc->velocity.y > 0.0f) {
            npc->frame.y = num * 9;
        } else {
            npc->frame.y = num * 8;
        }
        return TR_TICK_OK;
    case 366: case 367:
        /* Scorpions. NPC.cs 58306-58325. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
        }
        if (npc->velocity.x == 0.0f) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
            return TR_TICK_OK;
        }
        npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y / num >= count)
            npc->frame.y = 0;
        return TR_TICK_OK;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented critter FindFrame type=%d NPC.cs 50557",
                                (int)type);
    }
}
