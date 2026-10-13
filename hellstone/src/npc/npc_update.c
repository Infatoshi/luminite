/* NPC.UpdateNPC phase for aiStyle 1. Census phases.json name=npc.
 * Oracle: NPC.cs 73645-73879 (UpdateNPC / UpdateNPC_Inner). */

#include "terraria/npc/npc.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/light.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"

#include <math.h>
#include <string.h>

static const int32_t k_style1_types[] = {
    1, 16, 59, 71, 81, 138, 141, 147, 183, 184, 204, 225, 244, 302, 304,
    333, 334, 335, 336, 377, 446, 535, 537, 658, 659, 667, 676, 685
};

static const int32_t k_style3_types[] = {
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

int tr_npc_style1_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style1_types) / sizeof(k_style1_types[0]); i++) {
        if (k_style1_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_npc_style3_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style3_types) / sizeof(k_style3_types[0]); i++) {
        if (k_style3_types[i] == type)
            return 1;
    }
    return 0;
}

static int vec2_nonzero(tr_tick_vec2_t v)
{
    return v.x != 0.0f || v.y != 0.0f;
}

static float vec2_length(tr_tick_vec2_t v)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static void vec2_normalize(tr_tick_vec2_t *v)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. */
    float val = 1.0f / (float)sqrt((double)(v->x * v->x + v->y * v->y));

    v->x *= val;
    v->y *= val;
}



int tr_npc_target_closest(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int face_target)
{
    float distance = 0.0f;
    float real_dist = 0.0f;
    int t = 0;
    int32_t tank_target = -1;
    int32_t j;
    int32_t n;
    /* NPC.TargetClosest. NPC.cs 59018-59116. */
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    for (j = 0; j < n && j < 255; j++) {
        tr_tick_player_t *pl = &sim->players[j];
        float num;
        float cx;
        float cy;
        if (!pl->active || pl->dead || pl->ghost)
            continue;
        cx = pl->position.x + (float)(pl->width / 2);
        cy = pl->position.y + (float)(pl->height / 2);
        num = fabsf(cx - npc->position.x + (float)(npc->width / 2))
            + fabsf(cy - npc->position.y + (float)(npc->height / 2));
        num -= (float)pl->aggro;
        if (npc->type >= 0 && npc->type < 688 && pl->npc_type_no_aggro[npc->type]
            && npc->direction != 0)
            num += 1000.0f;
        if (!t || num < distance) {
            t = 1;
            tank_target = -1;
            real_dist = fabsf(cx - npc->position.x + (float)(npc->width / 2))
                + fabsf(cy - npc->position.y + (float)(npc->height / 2));
            distance = num;
            npc->target = j;
        }
        if (pl->tank_pet >= 0 && !(npc->type >= 0 && npc->type < 688
                                   && pl->npc_type_no_aggro[npc->type])) {
            /* TryTrackingTarget tankPet. NPC.cs 59061-59066. */
            int32_t tank_pet = pl->tank_pet;
            tr_tick_projectile_t *proj;
            float num2;
            float pcx;
            float pcy;
            float ncx;
            float ncy;
            tr_collision_query_t cq;
            int hit;

            if (tank_pet < 0 || tank_pet >= TR_TICK_SIM_PROJECTILE_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "tankPet slot NPC.cs 59062");
            proj = &sim->projectiles[tank_pet];
            pcx = proj->position.x + (float)(proj->width / 2);
            pcy = proj->position.y + (float)(proj->height / 2);
            num2 = fabsf(pcx - npc->position.x + (float)(npc->width / 2))
                + fabsf(pcy - npc->position.y + (float)(npc->height / 2));
            num2 -= 200.0f;
            ncx = npc->position.x + (float)(npc->width / 2);
            ncy = npc->position.y + (float)(npc->height / 2);
            if (!sim->ck)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "tankPet CanHit has no world NPC.cs 59065");
            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            hit = tr_collision_can_hit(&cq, ncx, ncy, 1, 1, pcx, pcy, 1, 1);
            if (num2 < distance && num2 < 200.0f && hit)
                tank_target = tank_pet;
        }
    }
    (void)real_dist;
    if (tank_target >= 0) {
        /* SetTargetTrackingValues tankTarget. NPC.cs 59072-59080. */
        tr_tick_projectile_t *proj;

        if (tank_target >= TR_TICK_SIM_PROJECTILE_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "tankTarget slot NPC.cs 59073");
        proj = &sim->projectiles[tank_target];
        npc->target_rect.x = tr_f32_to_i32(proj->position.x);
        npc->target_rect.y = tr_f32_to_i32(proj->position.y);
        npc->target_rect.w = proj->width;
        npc->target_rect.h = proj->height;
        npc->direction = 1;
        if ((float)(npc->target_rect.x + npc->target_rect.w / 2)
            < npc->position.x + (float)(npc->width / 2))
            npc->direction = -1;
        npc->direction_y = 1;
        if ((float)(npc->target_rect.y + npc->target_rect.h / 2)
            < npc->position.y + (float)(npc->height / 2))
            npc->direction_y = -1;
    } else {
    if (npc->target < 0 || npc->target >= 255)
        npc->target = 0;
    {
        tr_tick_player_t *pl;
        int32_t ti = npc->target;
        int face = face_target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        pl = &sim->players[ti];
        npc->target_rect.x = tr_f32_to_i32(pl->position.x);
        npc->target_rect.y = tr_f32_to_i32(pl->position.y);
        npc->target_rect.w = pl->width;
        npc->target_rect.h = pl->height;
        if (pl->dead)
            face = 0;
        if (npc->type >= 0 && npc->type < 688 && pl->npc_type_no_aggro[npc->type]
            && npc->direction != 0)
            face = 0;
        if (face) {
            int flag = npc->old_target >= 0 && npc->old_target <= 254;
            int num = (pl->item_animation == 0 && pl->aggro < 0) ? 1 : 0;
            int flag2 = npc->boss ? 0 : 1;
            if (!(num && flag && flag2)) {
                npc->direction = 1;
                if ((float)(npc->target_rect.x + npc->target_rect.w / 2)
                    < npc->position.x + (float)(npc->width / 2))
                    npc->direction = -1;
                npc->direction_y = 1;
                if ((float)(npc->target_rect.y + npc->target_rect.h / 2)
                    < npc->position.y + (float)(npc->height / 2))
                    npc->direction_y = -1;
            }
        }
    }
    }
    if (npc->confused)
        npc->direction *= -1;
    if ((npc->direction != npc->old_direction || npc->direction_y != npc->old_direction_y
         || npc->target != npc->old_target)
        && !npc->collide_x && !npc->collide_y)
        npc->net_update = 1;
    return TR_TICK_OK;
}

static int slime_find_frame(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num, int num2)
{
    int32_t type = npc->type;
    int32_t count;
    /* VanillaFindFrame slime cases. NPC.cs 53805-53841 and 55189, 55448, 53921. */
    if (type == 302 || type == 304)
        npc->sprite_direction = npc->direction;
    if (type == 377 || type == 446) {
        if (npc->is_a_bestiary_icon_dummy) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 4.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y > num)
                npc->frame.y = 0;
        } else if (npc->velocity.y != 0.0f) {
            npc->frame.y = num;
        } else {
            npc->frame.y = 0;
        }
        npc->sprite_direction = npc->direction;
        return TR_TICK_OK;
    }
    if (type == 141) {
        npc->sprite_direction = npc->direction;
        if (npc->velocity.y != 0.0f) {
            npc->frame.y = num * 2;
            return TR_TICK_OK;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 8.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y > num)
            npc->frame.y = 0;
        return TR_TICK_OK;
    }
    if (type == 685)
        return TR_TICK_OK;
    npc->frame_counter += 1.0;
    if (num2 > 0)
        npc->frame_counter += 1.0;
    if (num2 == 4)
        npc->frame_counter += 1.0;
    if (npc->frame_counter >= 8.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 53839");
    count = sim->world.npc_frame_count[type];
    if (npc->frame.y >= num * count)
        npc->frame.y = 0;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style1(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int num2 = 0;
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            return frc;
        }
    }
    if (npc->ai_action == 0)
        num2 = ((npc->velocity.y < 0.0f) ? 2
                : ((npc->velocity.y > 0.0f) ? 3
                   : ((npc->velocity.x != 0.0f) ? 1 : 0)));
    else if (npc->ai_action == 1)
        num2 = 4;
    {
        int rc = slime_find_frame(sim, npc, num, num2);
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
}

int tr_npc_find_frame_style2(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;
    int rc;
    /* VanillaFindFrame flying-eye cases. NPC.cs 56208-56266.
     * dedServ keeps frame height 1. NPC.cs 50537-50544. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    type = npc->type;
    if (type != 2 && type != 190 && type != 191 && type != 192 && type != 193
        && type != 194 && type != 317 && type != 318) {
        rc = tr_npc_find_frame_style2_extra(sim, npc, num);
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
    if (npc->velocity.x > 0.0f) {
        npc->sprite_direction = 1;
        npc->rotation = (float)atan2((double)npc->velocity.y, (double)npc->velocity.x);
    }
    if (npc->velocity.x < 0.0f) {
        npc->sprite_direction = -1;
        npc->rotation = (float)atan2((double)npc->velocity.y, (double)npc->velocity.x)
            + 3.14f;
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 8.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (type < 0 || type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 56263");
    }
    count = sim->world.npc_frame_count[type];
    if (npc->frame.y >= num * count)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

static int zombie_find_frame(tr_tick_npc_t *npc, int32_t num)
{
    /* VanillaFindFrame zombie family. NPC.cs 57903-57953. */
    if (npc->velocity.y == 0.0f) {
        if (npc->direction == 1)
            npc->sprite_direction = 1;
        if (npc->direction == -1)
            npc->sprite_direction = -1;
    }
    if (npc->velocity.y != 0.0f
        || (npc->direction == -1 && npc->velocity.x > 0.0f)
        || (npc->direction == 1 && npc->velocity.x < 0.0f)) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 2;
        return TR_TICK_OK;
    }
    if (npc->velocity.x == 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = 0;
        return TR_TICK_OK;
    }
    npc->frame_counter += (double)fabsf(npc->velocity.x);
    if (npc->frame_counter < 8.0)
        npc->frame.y = 0;
    else if (npc->frame_counter < 16.0)
        npc->frame.y = num;
    else if (npc->frame_counter < 24.0)
        npc->frame.y = num * 2;
    else if (npc->frame_counter < 32.0)
        npc->frame.y = num;
    else
        npc->frame_counter = 0.0;
    return TR_TICK_OK;
}

static int spider_ground_find_frame(tr_tick_npc_t *npc, int32_t num)
{
    /* VanillaFindFrame types 164/236/239/530. NPC.cs 55523-55544. */
    if (npc->velocity.y != 0.0f) {
        npc->frame_counter = 0.0;
        if (npc->velocity.y < 0.0f)
            npc->frame.y = num * 4;
        else
            npc->frame.y = 0;
        return TR_TICK_OK;
    }
    npc->sprite_direction = npc->direction;
    npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.1f);
    while (npc->frame_counter >= 6.0) {
        npc->frame_counter -= 6.0;
        npc->frame.y += num;
        if (npc->frame.y > num * 3)
            npc->frame.y = 0;
    }
    return TR_TICK_OK;
}

static int bunny_find_frame(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    /* VanillaFindFrame bunny family. NPC.cs 58329-58375. */
    int32_t count;

    if (npc->velocity.y == 0.0f) {
        if (npc->direction == 1)
            npc->sprite_direction = 1;
        if (npc->direction == -1)
            npc->sprite_direction = -1;
        if (npc->velocity.x == 0.0f) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
            return TR_TICK_OK;
        }
        npc->frame_counter += (double)fabsf(npc->velocity.x) * 1.0;
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        count = 0;
        if (npc->type >= 0 && npc->type < 688)
            count = sim->world.npc_frame_count[npc->type];
        if (num != 0 && npc->frame.y / num >= count)
            npc->frame.y = 0;
        return TR_TICK_OK;
    }
    if (npc->velocity.y < 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 4;
    } else if (npc->velocity.y > 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 6;
    }
    return TR_TICK_OK;
}

static int wall_creeper_ground_find_frame(tr_tick_npc_t *npc, int32_t num)
{
    /* VanillaFindFrame type 163. NPC.cs 55625-55648. */
    if (npc->velocity.y != 0.0f) {
        npc->frame_counter = -12.0;
        if (npc->velocity.y < 0.0f)
            npc->frame.y = num * 5;
        else
            npc->frame.y = num * 6;
        return TR_TICK_OK;
    }
    npc->sprite_direction = npc->direction;
    npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.1f);
    if (npc->frame_counter < -6.0)
        npc->frame.y = num * 6;
    else if (npc->frame_counter < 0.0)
        npc->frame.y = num * 7;
    else if (npc->frame_counter < 6.0)
        npc->frame.y = num;
    else if (npc->frame_counter < 12.0)
        npc->frame.y = num * 2;
    else if (npc->frame_counter < 18.0)
        npc->frame.y = num * 3;
    else
        npc->frame_counter = 0.0;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style3(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int rc;
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    type = npc->type;
    switch (type) {
    case 3:
    case 52:
    case 53:
    case 132:
    case 161:
    case 186:
    case 187:
    case 188:
    case 189:
    case 200:
    case 223:
    case 251:
    case 254:
    case 255:
    case 319:
    case 320:
    case 321:
    case 331:
    case 332:
    case 342:
    case 536:
    case 590:
        rc = zombie_find_frame(npc, num);
        break;
    case 163:
        rc = wall_creeper_ground_find_frame(npc, num);
        break;
    case 164:
    case 236:
    case 239:
    case 530:
        rc = spider_ground_find_frame(npc, num);
        break;
    case 47:
    case 464:
        rc = bunny_find_frame(sim, npc, num);
        break;
    case 508:
    case 532:
    case 580:
    case 582:
        /* VanillaFindFrame antlion chargers. NPC.cs 53238-53262. */
        rc = TR_TICK_OK;
        if (npc->velocity.y != 0.0f) {
            npc->frame.y = num;
            break;
        }
        if (npc->velocity.x == 0.0f) {
            npc->frame.y = 0;
            break;
        }
        if (npc->direction < 0 && npc->velocity.x < 0.0f)
            npc->sprite_direction = -1;
        if (npc->direction > 0 && npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        if (npc->frame.y / num < 2)
            npc->frame.y = num * 2;
        npc->frame_counter += (double)(1.0f + fabsf(npc->velocity.x) / 2.0f);
        if (npc->frame_counter > 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y / num >= sim->world.npc_frame_count[type])
            npc->frame.y = num * 2;
        break;
    case 482: {
        /* VanillaFindFrame Granite Golem. NPC.cs case 482. */
        int32_t cnt = sim->world.npc_frame_count[type];

        rc = TR_TICK_OK;
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] < 0.0f) {
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 3.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y >= cnt * num)
                    npc->frame.y = num * 11;
                else if (npc->frame.y < num * 11)
                    npc->frame.y = num * 11;
            } else if (npc->velocity.x == 0.0f) {
                npc->frame_counter += 1.0;
                npc->frame.y = 0;
            } else {
                npc->frame_counter += (double)(0.2f + fabsf(npc->velocity.x));
                if (npc->frame_counter > 8.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= cnt - 10)
                    npc->frame.y = num * 2;
                else if (npc->frame.y / num < 2)
                    npc->frame.y = num * 2;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        break;
    }
    case 166:
        /* VanillaFindFrame Swamp Thing. NPC.cs case 166. */
        rc = TR_TICK_OK;
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->velocity.x == 0.0f) {
                npc->frame_counter += 2.0;
                if (npc->frame_counter > 7.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num > 5)
                    npc->frame.y = 0;
                break;
            }
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 9.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num > 12)
                npc->frame.y = num * 7;
            if (npc->frame.y / num < 7)
                npc->frame.y = num * 7;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 6;
        }
        break;
    case 466:
        /* VanillaFindFrame Psycho. NPC.cs case 466 (never a bestiary dummy
         * in the tick). */
        rc = TR_TICK_OK;
        if (npc->ai[2] <= 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] == 0.0f)
                npc->frame.y = 0;
            else if (npc->ai[2] < -8.0f)
                npc->frame.y = num;
            else
                npc->frame.y = num * 2;
        } else if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = num * 2;
                npc->frame_counter = 0.0;
                break;
            }
            if (npc->frame.y / num < 4)
                npc->frame.y = num * 4;
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 7.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num > 17)
                npc->frame.y = num * 4;
            if (npc->frame.y / num < 4)
                npc->frame.y = num * 4;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 3;
        }
        break;
    case 468:
        /* VanillaFindFrame Dr. Man Fly. NPC.cs 54345-54389. */
        rc = TR_TICK_OK;
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] > 0.0f) {
                int32_t num44 = 0;

                npc->sprite_direction = npc->direction;
                if (npc->ai[1] < 22.0f)
                    num44 = -15;
                else if (npc->ai[1] < 28.0f)
                    num44 = 3;
                else if (npc->ai[1] < 34.0f)
                    num44 = 2;
                else if (npc->ai[1] < 40.0f)
                    num44 = 1;
                npc->frame.y = num * (15 + num44);
                npc->frame_counter = 0.0;
            } else if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
            } else {
                if (npc->frame.y < num * 2)
                    npc->frame.y = num * 2;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= 15)
                    npc->frame.y = num * 2;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        break;
    case 469:
        /* VanillaFindFrame The Possessed. NPC.cs case 469. */
        rc = TR_TICK_OK;
        if (npc->ai[2] == 1.0f) {
            npc->rotation = (float)atan2((double)npc->velocity.y, (double)npc->velocity.x)
                + 1.57f;
            if (npc->velocity.x < 0.0f)
                npc->direction = -1;
            if (npc->velocity.x > 0.0f)
                npc->direction = 1;
            npc->sprite_direction = npc->direction;
            npc->frame_counter += (double)fabsf(sqrtf(npc->velocity.x * npc->velocity.x
                                                      + npc->velocity.y * npc->velocity.y));
            if (npc->frame_counter > 11.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num > 5)
                npc->frame.y = num * 2;
            if (npc->frame.y / num < 2)
                npc->frame.y = num * 2;
            break;
        }
        npc->rotation = 0.0f;
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->velocity.x == 0.0f) {
                npc->frame_counter = 0.0;
                npc->frame.y = 0;
                break;
            }
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 9.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num > 11)
                npc->frame.y = num * 6;
            if (npc->frame.y / num < 6)
                npc->frame.y = num * 6;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        break;
    case 461:
        /* VanillaFindFrame Creature from the Deep. NPC.cs case 461. */
        rc = TR_TICK_OK;
        if (npc->wet) {
            float num234;

            if (npc->velocity.x < 0.0f)
                npc->direction = -1;
            if (npc->velocity.x > 0.0f)
                npc->direction = 1;
            if (npc->sprite_direction != npc->direction) {
                npc->rotation *= -1.0f;
                npc->sprite_direction = npc->direction;
            }
            num234 = (float)atan2((double)(npc->velocity.y * (float)npc->direction),
                                  (double)(npc->velocity.x * (float)npc->direction));
            if ((double)fabsf(npc->rotation - num234) >= 3.14) {
                if (num234 < npc->rotation)
                    npc->rotation -= 6.28f;
                else
                    npc->rotation += 6.28f;
            }
            npc->rotation = (npc->rotation * 4.0f + num234) / 5.0f;
            npc->frame_counter += (double)fabsf(sqrtf(npc->velocity.x * npc->velocity.x
                                                      + npc->velocity.y * npc->velocity.y));
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 8.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num > 20)
                npc->frame.y = num * 16;
            else if (npc->frame.y / num < 16)
                npc->frame.y = num * 19;
            break;
        }
        if ((double)npc->rotation > 3.14)
            npc->rotation -= 6.28f;
        if ((double)npc->rotation > -0.01 && (double)npc->rotation < 0.01)
            npc->rotation = 0.0f;
        else
            npc->rotation *= 0.9f;
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
                break;
            }
            if (npc->frame.y < num * 2)
                npc->frame.y = num * 2;
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 6.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num > 15)
                npc->frame.y = num * 2;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        break;
    case 220:
        /* VanillaFindFrame Sea Snail. NPC.cs 56613-56622. */
        if (npc->velocity.y == 0.0f)
            npc->sprite_direction = npc->direction;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 10.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                npc->frame.y = 0;
        }
        rc = TR_TICK_OK;
        break;
    case 257:
    case 258: {
        /* VanillaFindFrame Anomura Fungus / Mushi Ladybug. NPC.cs 57803-57864. */
        int turning;

        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
        }
        turning = npc->velocity.y != 0.0f
            || (npc->direction == -1 && npc->velocity.x > 0.0f)
            || (npc->direction == 1 && npc->velocity.x < 0.0f);
        rc = TR_TICK_OK;
        if (type == 257) {
            if (turning) {
                npc->frame_counter = 0.0;
                npc->frame.y = num * 4;
                break;
            }
            if (npc->velocity.x == 0.0f) {
                npc->frame_counter = 0.0;
                npc->frame.y = 0;
                break;
            }
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            if (npc->frame_counter < 8.0)
                npc->frame.y = 0;
            else if (npc->frame_counter < 16.0)
                npc->frame.y = num;
            else if (npc->frame_counter < 24.0)
                npc->frame.y = num * 2;
            else if (npc->frame_counter < 32.0)
                npc->frame.y = num * 3;
            else
                npc->frame_counter = 0.0;
            break;
        }
        if (turning) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 1.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y > num * 5 || npc->frame.y < num * 3)
                npc->frame.y = num * 3;
        } else if (npc->velocity.x == 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        } else {
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            if (npc->frame_counter < 8.0)
                npc->frame.y = 0;
            else if (npc->frame_counter < 16.0)
                npc->frame.y = num;
            else if (npc->frame_counter < 24.0)
                npc->frame.y = num * 2;
            else
                npc->frame_counter = 0.0;
        }
        break;
    }
    case 168:
    case 470:
        /* Corrupt / Crimson penguin share the penguin frames. NPC.cs 57954. */
        rc = tr_npc_find_frame_critter(sim, npc, num);
        break;
    case 243:
        /* VanillaFindFrame Ice Golem. NPC.cs 55462-55497. */
        if (npc->frame_counter < 0.0) {
            if (npc->velocity.y == 0.0f) {
                npc->frame_counter += 1.0;
                if (npc->frame_counter < -12.0) {
                    if (npc->frame.y > num * 9)
                        npc->frame.y = num * 11;
                } else if (npc->frame_counter < -6.0) {
                    if (npc->frame.y > num * 9)
                        npc->frame.y = num * 12;
                } else if (npc->frame_counter < 0.0) {
                    npc->frame_counter = 0.0;
                    if (npc->frame.y > num * 9)
                        npc->frame.y = num * 11;
                }
            } else {
                npc->frame_counter = -18.0;
                npc->frame.y = npc->velocity.y < 0.0f ? num * 14 : num * 13;
            }
        } else {
            npc->sprite_direction = npc->direction;
            npc->frame_counter += (double)fabsf(npc->velocity.x * 1.1f);
            if (npc->frame_counter >= 6.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y > num * 9)
                    npc->frame.y = 0;
            }
            if (npc->velocity.y < -2.0f || npc->velocity.y > 5.0f)
                npc->frame_counter = -18.0;
        }
        rc = TR_TICK_OK;
        break;
    case 498: case 499: case 500: case 501: case 502:
    case 503: case 504: case 505: case 506:
        /* Salamanders. NPC.cs 53077-53120 (critters lane). */
        rc = TR_TICK_OK;
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] > 0.0f) {
                npc->sprite_direction = npc->direction;
                if (npc->ai[1] < 12.0f)
                    npc->frame.y = num * 8;
                else if (npc->ai[1] < 34.0f)
                    npc->frame.y = num * 9;
                else
                    npc->frame.y = num * 8;
                npc->frame_counter = 0.0;
                break;
            }
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                break;
            }
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
            if (npc->frame_counter > 4.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y > num * 7)
                npc->frame.y = 0;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 10;
        }
        break;
    case 480:
        /* VanillaFindFrame Medusa. NPC.cs 56938-56986. */
        if (npc->velocity.y == 0.0f) {
            int32_t count = sim->world.npc_frame_count[type];

            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] < 0.0f) {
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 3.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y >= count * num)
                    npc->frame.y = num * 21;
                else if (npc->frame.y < num * 21)
                    npc->frame.y = num * 21;
            } else if (npc->velocity.x == 0.0f) {
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 4.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num > 7)
                    npc->frame.y = 0;
            } else {
                npc->frame_counter += (double)(1.0f + fabsf(npc->velocity.x));
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= count - 4)
                    npc->frame.y = num * 10;
                else if (npc->frame.y / num < 10)
                    npc->frame.y = num * 10;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 8;
        }
        rc = TR_TICK_OK;
        break;
    case 471:
        /* VanillaFindFrame Goblin Summoner. NPC.cs 57268-57340. */
        if (npc->ai[3] < 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            npc->frame_counter += (double)(fabsf(sqrtf(npc->velocity.x * npc->velocity.x
                                                       + npc->velocity.y * npc->velocity.y))
                                           * 0.5f);
            npc->frame_counter += 1.0;
            if (npc->frame_counter < 6.0) {
                npc->frame.y = num * 17;
            } else if (npc->frame_counter < 12.0) {
                npc->frame.y = num * 18;
            } else if (npc->frame_counter < 18.0) {
                npc->frame.y = num * 19;
            } else if (npc->frame_counter < 23.0) {
                npc->frame.y = num * 18;
            } else {
                npc->frame.y = num * 18;
                npc->frame_counter = 0.0;
            }
        } else if (npc->ai[3] == 1.0f) {
            npc->frame.y = num * 16;
            npc->frame_counter = 0.0;
        } else if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            } else {
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 7.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num > 15)
                    npc->frame.y = num * 2;
                if (npc->frame.y / num < 2)
                    npc->frame.y = num * 2;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 110:
    case 206:
    case 214:
    case 215:
    case 216:
    case 293:
        /* VanillaFindFrame Skeleton Archer family and Icy Merman (same body).
         * NPC.cs 57665-57733. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] > 0.0f) {
                npc->sprite_direction = npc->direction;
                npc->frame.y = num * (int32_t)npc->ai[2];
                npc->frame_counter = 0.0;
            } else {
                if (npc->frame.y < num * 6)
                    npc->frame.y = num * 6;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
                npc->frame_counter += (double)npc->velocity.x;
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                    npc->frame.y = num * 6;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        }
        rc = TR_TICK_OK;
        break;
    case 290:
        /* Skeleton Sniper. NPC.cs 57623-57662. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] > 0.0f) {
                if (npc->ai[1] < 10.0f)
                    npc->frame.y = num * 11;
                else if (npc->ai[1] < 20.0f)
                    npc->frame.y = num * 10;
                else
                    npc->frame.y = num * 9;
            } else if (npc->velocity.x == 0.0f) {
                npc->frame_counter = 0.0;
                npc->frame.y = 0;
            } else {
                if (npc->frame.y < num * 2)
                    npc->frame.y = num * 2;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y > num * 8)
                    npc->frame.y = num * 2;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 449:
    case 450:
    case 451:
    case 452:
        /* Skeleton mages / bone-type casters. NPC.cs 54252-54298. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] > 0.0f) {
                int32_t num177 = sim->world.npc_frame_count[type] - 5, num179 = 7;
                int32_t num176 = npc->ai[1] >= 50.0f ? 1
                    : npc->ai[1] >= (float)(50 - num179) ? 2
                    : npc->ai[1] >= (float)(50 - num179 * 2) ? 3
                    : npc->ai[1] >= (float)(50 - num179 * 3) ? 4 : 0;

                npc->sprite_direction = npc->direction;
                npc->frame.y = num * (num177 + num176);
                npc->frame_counter = 0.0;
            } else if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
            } else {
                if (npc->frame.y < num * 2)
                    npc->frame.y = num * 2;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= 15)
                    npc->frame.y = num * 2;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 291:
    case 292:
    case 111:
        /* VanillaFindFrame Goblin Archer / Tactical Skeleton / Skeleton
         * Commando share the arm. NPC.cs 57768-57801. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] > 0.0f) {
                npc->sprite_direction = npc->direction;
                npc->frame.y = num * ((int32_t)npc->ai[2] - 1);
                npc->frame_counter = 0.0;
            } else {
                if (npc->frame.y < num * 7)
                    npc->frame.y = num * 7;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
                npc->frame_counter += (double)(npc->velocity.x * 1.3f);
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                    npc->frame.y = num * 7;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 6;
        }
        rc = TR_TICK_OK;
        break;
    case 481:
        /* VanillaFindFrame Greek Skeleton. NPC.cs 54300-54343. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] > 0.0f) {
                int32_t num69 = 0;

                npc->sprite_direction = npc->direction;
                if (npc->ai[1] < 22.0f)
                    num69 = -14;
                else if (npc->ai[1] < 28.0f)
                    num69 = 3;
                else if (npc->ai[1] < 34.0f)
                    num69 = 2;
                else if (npc->ai[1] < 40.0f)
                    num69 = 1;
                npc->frame.y = num * (15 + num69);
                npc->frame_counter = 0.0;
            } else if (npc->velocity.x == 0.0f) {
                npc->frame.y = num;
            } else {
                if (npc->frame.y < num * 2)
                    npc->frame.y = num * 2;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= 15)
                    npc->frame.y = num * 2;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        }
        rc = TR_TICK_OK;
        break;
    case 624:
        /* VanillaFindFrame gnome. NPC.cs 58524-58549. */
        if (npc->velocity.y == 0.0f)
            npc->sprite_direction = npc->direction;
        if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        } else if (npc->velocity.y < 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 9 * num;
        } else if (npc->velocity.y > 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 10 * num;
        } else {
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            if (npc->frame_counter > 8.0) {
                int32_t num55 = npc->frame.y / num;
                npc->frame_counter -= 8.0;
                num55++;
                if (num55 > 8)
                    num55 = 1;
                npc->frame.y = num55 * num;
            }
        }
        rc = TR_TICK_OK;
        break;
    case 409:
        /* Twinkle Popper. NPC.cs 53720-53734 (critters lane). */
        if (npc->velocity.y == 0.0f && npc->ai[1] <= 30.0f && npc->ai[1] > 0.0f) {
            npc->frame.y = num * (sim->world.npc_frame_count[type] - 1);
            npc->frame_counter = 0.0;
        } else {
            if (npc->velocity.y == 0.0f)
                npc->sprite_direction = npc->direction;
            if ((npc->frame_counter += 1.0) >= 6.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y / num >= sim->world.npc_frame_count[type] - 2)
                    npc->frame.y = 0;
            }
        }
        rc = TR_TICK_OK;
        break;
    case 424:
        /* Nebula Soldier. NPC.cs 53644-53677 (critters lane). */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction != 0)
                npc->sprite_direction = -npc->direction;
            if (npc->ai[2] > 0.0f) {
                npc->frame.y = num * (npc->ai[1] > 90.0f ? sim->world.npc_frame_count[type] - 2
                                                         : sim->world.npc_frame_count[type] - 1);
                npc->frame_counter = 0.0;
            } else if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
            } else {
                if (npc->frame.y < num * 2)
                    npc->frame.y = num * 2;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
                npc->frame_counter += (double)(npc->velocity.x * 1.3f);
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= sim->world.npc_frame_count[type] - 2)
                    npc->frame.y = num * 2;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 425:
        /* Storm Diver. NPC.cs 53443-53474 (critters lane). */
        if (npc->direction != 0)
            npc->sprite_direction = -npc->direction;
        if (npc->ai[2] == 1.0f) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter >= 3.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y > num * 12 || npc->frame.y < num * 10)
                npc->frame.y = num * 10;
        } else if (npc->velocity.y != 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        } else if (npc->velocity.x == 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        } else {
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            if (npc->frame_counter >= 8.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y > num * 9 || npc->frame.y < num * 2)
                npc->frame.y = num * 2;
        }
        rc = TR_TICK_OK;
        break;
    case 427:
        /* Alien Hornet. NPC.cs 53475-53502 (critters lane). */
        if (npc->direction != 0)
            npc->sprite_direction = npc->direction;
        if (npc->velocity.y != 0.0f) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter >= 2.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y >= num * 9 || npc->frame.y < num * 6)
                npc->frame.y = num * 6;
        } else if (npc->velocity.x == 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        } else {
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            if (npc->frame_counter >= 8.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y > num * 5 || npc->frame.y < num)
                npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 426:
        /* Alien Queen. NPC.cs 53503-53545 (critters lane). */
        if (npc->direction != 0)
            npc->sprite_direction = npc->direction;
        if (npc->ai[1] >= 45.0f) {
            if (npc->velocity.y == 0.0f) {
                npc->frame.y = num * 8;
            } else {
                npc->frame_counter += 1.0;
                if (npc->frame_counter >= 2.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y >= num * 15 || npc->frame.y < num * 12)
                    npc->frame.y = num * 12;
            }
        } else if (npc->velocity.y != 0.0f) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter >= 2.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y >= num * 12 || npc->frame.y < num * 9)
                npc->frame.y = num * 9;
        } else if (npc->velocity.x == 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        } else {
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            if (npc->frame_counter >= 10.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y > num * 7 || npc->frame.y < num)
                npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 429:
        /* Vortexian. NPC.cs 53546-53574 (critters lane). */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction != 0)
                npc->sprite_direction = npc->direction;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            } else {
                if (npc->frame.y < num * 2)
                    npc->frame.y = num * 2;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                    npc->frame.y = num * 2;
            }
        } else {
            npc->frame.y = num;
            npc->frame_counter = 0.0;
        }
        rc = TR_TICK_OK;
        break;
    case 428:
        /* Alien Larva. NPC.cs 53575-53604 (critters lane). */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction != 0)
                npc->sprite_direction = npc->direction;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            } else {
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
                if ((npc->frame_counter += 1.0) > 10.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= sim->world.npc_frame_count[type] - 1)
                    npc->frame.y = 0;
            }
        } else if (npc->frame.y / num != 4) {
            if (npc->frame_counter > 0.0)
                npc->frame_counter = 0.0;
            if ((npc->frame_counter -= 1.0) < -10.0 || npc->velocity.y > 0.6f) {
                npc->frame.y = num * 4;
                npc->frame_counter = 0.0;
            }
        }
        rc = TR_TICK_OK;
        break;
    case 518:
        /* Solar Spearman. NPC.cs 53361-53389 (critters lane). */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction != 0)
                npc->sprite_direction = npc->direction;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            } else {
                if (npc->frame.y < num * 2)
                    npc->frame.y = num * 2;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                    npc->frame.y = num * 2;
            }
        } else {
            npc->frame.y = num;
            npc->frame_counter = 0.0;
        }
        rc = TR_TICK_OK;
        break;
    case 415:
        /* Drakomire. NPC.cs 53275-53317 (critters lane). */
        if (npc->ai[2] < 0.0f) {
            int32_t num163 = 0;
            const int32_t num164 = 18, num165 = 4;
            if (npc->frame.y / num != 8 && npc->frame.y / num != 9 && npc->frame.y / num != 0)
                npc->frame_counter = 0.0;
            npc->frame_counter += 1.0;
            if (npc->frame_counter > (double)(num164 - num165 * 2))
                num163 = 8 + (int32_t)npc->frame_counter / 4 % 2;
            if (npc->frame_counter > (double)(num164 + num165 * 6)) {
                num163 = 0;
                npc->frame_counter = 0.0;
            }
            npc->frame.y = num * num163;
        } else if (npc->velocity.y == 0.0f) {
            if (npc->direction != 0)
                npc->sprite_direction = npc->direction;
            if (npc->frame.y < num * 2)
                npc->frame.y = num * 2;
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 0.5f);
            if (npc->frame_counter >= 8.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= sim->world.npc_frame_count[type] - 2)
                npc->frame.y = num * 2;
            if (npc->velocity.x == 0.0f)
                npc->frame.y = 0;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 419:
        /* Selenian. NPC.cs 53390-53442 (critters lane). */
        if (npc->ai[2] < 0.0f) {
            const int32_t num61 = 1;
            if (npc->direction != 0)
                npc->sprite_direction = npc->direction;
            if (npc->frame.y / num >= 9) {
                npc->frame.y = num * 2;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num < 2) {
                npc->frame.y = num * 2;
                npc->frame_counter = 0.0;
            }
            npc->frame_counter += 1.0;
            if (npc->frame_counter >= (double)(num61 * 4 + 6))
                npc->frame_counter = 8.0;
            if (npc->frame_counter < 6.0)
                npc->frame.y = num * (int32_t)(2.0 + npc->frame_counter / 3.0);
            else
                npc->frame.y = num * (int32_t)(4.0 + (npc->frame_counter - 6.0) / (double)num61);
        } else if (npc->velocity.y == 0.0f) {
            if (npc->direction != 0)
                npc->sprite_direction = npc->direction;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            } else {
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                    npc->frame.y = num * 9;
                if (npc->frame.y / num < 9)
                    npc->frame.y = num * 9;
            }
        } else {
            npc->frame.y = num;
            npc->frame_counter = 0.0;
        }
        rc = TR_TICK_OK;
        break;
    case 631: {
        /* Bone thrower. NPC.cs 57056-57097. */
        const int32_t num51 = 100, num52 = 32, num53 = 8;
        if (npc->velocity.y == 0.0f) {
            npc->sprite_direction = npc->direction;
            if (npc->ai[2] != 0.0f && npc->ai[2] < (float)num51) {
                float amount = (npc->ai[2] - (float)(num51 - num52)) / (float)num52;
                int32_t ti = npc->target;
                const tr_tick_player_t *pl = (ti >= 0 && ti < TR_TICK_SIM_PLAYER_CAP)
                    ? &sim->players[ti] : NULL;
                float ncx = npc->position.x + (float)(npc->width / 2);
                int flag3 = pl && ((pl->position.x + (float)(pl->width / 2) < ncx)
                                   ? (npc->direction == -1) : (npc->direction == 1));
                int flag4 = pl && tr_f32_to_i32(pl->position.x) < tr_f32_to_i32(npc->position.x) + npc->width
                    && tr_f32_to_i32(npc->position.x) < tr_f32_to_i32(pl->position.x) + pl->width
                    && tr_f32_to_i32(pl->position.y) < tr_f32_to_i32(npc->position.y) + npc->height
                    && tr_f32_to_i32(npc->position.y) < tr_f32_to_i32(pl->position.y) + pl->height;
                int canhit = 0;
                if (pl && flag3 && !flag4) {
                    tr_collision_query_t cq;
                    tr_collision_query_init(&cq, &sim->ck->world);
                    cq.max_tiles_x = sim->world.max_tiles_x;
                    cq.max_tiles_y = sim->world.max_tiles_y;
                    cq.tile_solid = sim->world.tile_solid;
                    cq.tile_solid_len = 699;
                    cq.tile_solid_top = sim->world.tile_solid_top;
                    cq.tile_solid_top_len = 699;
                    canhit = tr_collision_can_hit(&cq, pl->position.x, pl->position.y, pl->width,
                                                  pl->height, npc->position.x, npc->position.y,
                                                  npc->width, npc->height);
                }
                if (pl && flag3 && !flag4 && canhit)
                    npc->frame.y = (int32_t)(15.0f + ((float)sim->world.npc_frame_count[type] - 15.0f)
                                                         * amount) * num;
                else if (flag3 && flag4)
                    npc->frame.y = (int32_t)(10.0f + (15.0f - 10.0f) * amount) * num;
                else
                    npc->frame.y = 0;
            } else if (npc->velocity.x == 0.0f) {
                npc->frame_counter = 0.0;
                npc->frame.y = 0;
            } else {
                npc->frame_counter += (double)(0.2f + fabsf(npc->velocity.x));
                if (npc->frame_counter > 8.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y >= num53 * num)
                    npc->frame.y = num;
                else if (npc->frame.y / num < 1)
                    npc->frame.y = num;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        }
        rc = TR_TICK_OK;
        break;
    }
    case 586:
        /* NPC.cs 57172-57217. */
        if (npc->wet) {
            if (npc->velocity.x < 0.0f)
                npc->direction = -1;
            if (npc->velocity.x > 0.0f)
                npc->direction = 1;
            npc->sprite_direction = npc->direction;
            npc->frame_counter += (double)fabsf((float)sqrt((double)(npc->velocity.x * npc->velocity.x
                                                                     + npc->velocity.y * npc->velocity.y)));
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 60.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num > 1)
                npc->frame.y = 0;
            else if (npc->frame.y / num < 0)
                npc->frame.y = 0;
            rc = TR_TICK_OK;
            break;
        }
        if (npc->velocity.y == 0.0f)
            npc->sprite_direction = npc->direction;
        if (npc->velocity.x == 0.0f) {
            npc->frame.y = num;
            npc->frame_counter = 0.0;
            rc = TR_TICK_OK;
            break;
        }
        npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
        npc->frame_counter += 0.5;
        if (npc->frame_counter > 8.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y / num >= sim->world.npc_frame_count[type])
            npc->frame.y = 0;
        rc = TR_TICK_OK;
        break;
    case 386:
        /* Martian Engineer. NPC.cs 54489-54510. */
        if (npc->ai[2] > 0.0f) {
            int32_t num71 = (int32_t)npc->ai[2] / 12;
            npc->frame.y = num * (9 + num71 % 2);
        } else if (npc->velocity.y == 0.0f) {
            npc->sprite_direction = npc->direction;
            if (npc->frame.y < num * 2)
                npc->frame.y = num * 2;
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
            if (npc->frame_counter > 6.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= 9)
                npc->frame.y = num * 2;
            if (npc->velocity.x == 0.0f)
                npc->frame.y = 0;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 109:
        /* Clown. NPC.cs 56624-56633. */
        if (npc->velocity.y == 0.0f && ((npc->velocity.x <= 0.0f && npc->direction < 0)
                                        || (npc->velocity.x >= 0.0f && npc->direction > 0)))
            npc->sprite_direction = npc->direction;
        npc->frame_counter += (double)fabsf(npc->velocity.x);
        if (npc->frame_counter >= 7.0) {
            npc->frame_counter -= 7.0;
            npc->frame.y += num;
            if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                npc->frame.y = 0;
        }
        rc = TR_TICK_OK;
        break;
    case 199:
        /* Lihzahrd (wall-crawling form's ground twin). NPC.cs 56882-56907. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
        }
        if (npc->frame.y < num * 3) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 6.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
        } else if (npc->velocity.y == 0.0f) {
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            if (npc->frame_counter > 12.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y > num * 7)
                    npc->frame.y = num * 3;
            }
        }
        rc = TR_TICK_OK;
        break;
    case 269: case 270: case 271: case 272: case 273: case 274:
    case 275: case 276: case 277: case 278: case 279: case 280:
        /* Dungeon armored skeletons. NPC.cs 57509-57557. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
                rc = TR_TICK_OK;
                break;
            }
            if (npc->frame.y < num * 2)
                npc->frame.y = num * 2;
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 6.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                npc->frame.y = num * 2;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        }
        rc = TR_TICK_OK;
        break;
    case 430: case 431: case 432: case 433: case 434: case 435: case 436: case 591:
    case 494: case 495: {
        /* Arm-swinging zombies (NPC.cs 53867-53915) and skeletons 494/495
         * (52931-52987). */
        int sk = type == 494 || type == 495;
        if (npc->ai[2] > 0.0f) {
            if (!sk) {
                if (npc->ai[2] < 5.0f)
                    npc->frame.y = num * 3;
                else if (npc->ai[2] < 10.0f)
                    npc->frame.y = num * 4;
                else if (npc->ai[2] < 15.0f)
                    npc->frame.y = num * 5;
                else
                    npc->frame.y = num * 6;
            } else {
                if (npc->ai[2] < 7.0f)
                    npc->frame.y = num * 5;
                else if (npc->ai[2] < 14.0f)
                    npc->frame.y = num * 6;
                else if (npc->ai[2] < 20.0f)
                    npc->frame.y = num * 7;
            }
            rc = TR_TICK_OK;
            break;
        }
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
        }
        if (npc->velocity.y != 0.0f || (npc->direction == -1 && npc->velocity.x > 0.0f)
            || (npc->direction == 1 && npc->velocity.x < 0.0f)) {
            npc->frame_counter = 0.0;
            if (!sk)
                npc->frame.y = num * 2;
            else
                npc->frame.y = npc->velocity.y < 0.0f ? num * 2 : num * 3;
            rc = TR_TICK_OK;
            break;
        }
        if (npc->velocity.x == 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
            rc = TR_TICK_OK;
            break;
        }
        npc->frame_counter += (double)fabsf(npc->velocity.x);
        if (!sk) {
            if (npc->frame_counter < 8.0)
                npc->frame.y = 0;
            else if (npc->frame_counter < 16.0)
                npc->frame.y = num;
            else if (npc->frame_counter < 24.0)
                npc->frame.y = num * 2;
            else if (npc->frame_counter < 32.0)
                npc->frame.y = num;
            else
                npc->frame_counter = 0.0;
        } else {
            if (npc->frame_counter < 8.0)
                npc->frame.y = 0;
            else if (npc->frame_counter < 16.0)
                npc->frame.y = num;
            else if (npc->frame_counter < 24.0)
                npc->frame.y = num * 2;
            else if (npc->frame_counter < 32.0)
                npc->frame.y = num * 3;
            else if (npc->frame_counter < 39.0)
                npc->frame.y = num * 4;
            else {
                npc->frame.y = num * 4;
                npc->frame_counter = 0.0;
            }
        }
        rc = TR_TICK_OK;
        break;
    }
    case 520:
        /* Martian Walker. NPC.cs 54637-54661. */
        if (npc->velocity.y == 0.0f) {
            npc->sprite_direction = npc->direction;
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
            if (npc->frame_counter > 6.0) {
                if (fabsf(npc->velocity.x) < 0.2f) {
                    npc->frame.y = 0;
                    npc->frame_counter = 0.0;
                } else {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
            }
            if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                npc->frame.y = num;
            if (npc->velocity.x == 0.0f)
                npc->frame.y = 0;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 381:
    case 382:
    case 383:
    case 385:
    case 389:
        /* Martians and Gigazapper. NPC.cs 54428-54457. */
        if (npc->velocity.y == 0.0f) {
            npc->sprite_direction = npc->direction;
            if (npc->frame.y < num * 2)
                npc->frame.y = num * 2;
            if (type == 389 || type == 385)
                npc->frame_counter += (double)fabsf(npc->velocity.x) * 1.2;
            else
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
            if (npc->frame_counter > 6.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                npc->frame.y = num * 2;
            if (npc->velocity.x == 0.0f)
                npc->frame.y = 0;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 391:
        /* Scutlix. NPC.cs 54524-54550. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = -1;
            if (npc->direction == -1)
                npc->sprite_direction = 1;
            if (npc->frame.y < num)
                npc->frame.y = num;
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 0.5f);
            if (npc->frame_counter > 6.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                npc->frame.y = num;
            if (npc->velocity.x == 0.0f)
                npc->frame.y = 0;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        }
        rc = TR_TICK_OK;
        break;
    case 390:
        /* Scutlix Gunner. NPC.cs 54552-54567; not a bestiary dummy. */
        if (npc->direction != 0)
            npc->sprite_direction = -npc->direction;
        if (npc->ai[2] > 0.0f)
            npc->frame.y = num * ((int32_t)npc->ai[2] - 1);
        else
            npc->frame.y = num * 2;
        rc = TR_TICK_OK;
        break;
    case 524:
    case 525:
    case 526:
    case 527:
        /* Ghouls. NPC.cs 53125-53153. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction != 0)
                npc->sprite_direction = npc->direction;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
                rc = TR_TICK_OK;
                break;
            }
            if (npc->frame.y <= num)
                npc->frame.y = num * 2;
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 9.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                npc->frame.y = num * 2;
        } else {
            npc->frame.y = num;
            npc->frame_counter = 0.0;
        }
        rc = TR_TICK_OK;
        break;
    case 528:
    case 529:
        /* Lamias. NPC.cs 53157-53183. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction != 0)
                npc->sprite_direction = npc->direction;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
                rc = TR_TICK_OK;
                break;
            }
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 9.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= sim->world.npc_frame_count[type] - 1)
                npc->frame.y = num;
        } else {
            npc->frame.y = num * (sim->world.npc_frame_count[type] - 1);
            npc->frame_counter = 0.0;
        }
        rc = TR_TICK_OK;
        break;
    case 379:
    case 380:
        /* Cultist Archers. NPC.cs 54389-54424 (critters lane). */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] > 0.0f) {
                npc->sprite_direction = npc->direction;
                npc->frame.y = num * ((int32_t)npc->ai[2] - 1 + 2);
                npc->frame_counter = 0.0;
            } else if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
            } else {
                if (npc->frame.y < num * 7)
                    npc->frame.y = num * 7;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                    npc->frame.y = num * 7;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 411:
        /* VanillaFindFrame Stardust Soldier. NPC.cs 53686-53718: the last
         * frame while aiming (ai[1] in [120, 240)), else walk frames 2..n-2. */
        if (npc->ai[1] >= 120.0f && npc->ai[1] < 240.0f) {
            npc->sprite_direction = -npc->direction;
            npc->frame.y = num * (sim->world.npc_frame_count[type] - 1);
            npc->frame_counter = 0.0;
        } else if (npc->velocity.y == 0.0f) {
            if (npc->direction != 0)
                npc->sprite_direction = -npc->direction;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            } else {
                if (npc->frame.y < num * 2)
                    npc->frame.y = num * 2;
                npc->frame_counter += (double)fabsf(npc->velocity.x) * 1.0;
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 6.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= sim->world.npc_frame_count[type] - 1)
                    npc->frame.y = num * 2;
            }
        } else {
            npc->frame.y = num;
            npc->frame_counter = 0.0;
        }
        rc = TR_TICK_OK;
        break;
    case 67:
    case 217:
    case 218:
    case 219:
        /* VanillaFindFrame crab / beetles. NPC.cs 56599-56610. */
        if (npc->velocity.y == 0.0f)
            npc->sprite_direction = npc->direction;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 6.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                npc->frame.y = 0;
        }
        rc = TR_TICK_OK;
        break;
    case 305:
    case 306:
    case 307:
    case 308:
    case 309:
        /* Hopping scarecrows. NPC.cs 55154-55170. */
        if (npc->velocity.y == 0.0f)
            npc->sprite_direction = npc->direction;
        if (npc->velocity.y < -3.0f)
            npc->frame.y = num * 5;
        else if (npc->velocity.y <= 0.0f)
            npc->frame.y = 0;
        else if (npc->velocity.y < 2.0f)
            npc->frame.y = num * 3;
        else
            npc->frame.y = num;
        npc->rotation = npc->velocity.x * 0.1f;
        rc = TR_TICK_OK;
        break;
    case 343:
    case 351:
        /* Yeti 343 (NPC.cs 57470-57501) and Krampus 351 (57437-57468). */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = type == 343 ? num * 2 : 0;
                npc->frame_counter = 0.0;
            } else {
                if (npc->frame.y < num * 2)
                    npc->frame.y = num * 2;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
                npc->frame_counter += 1.0;
                if (npc->frame_counter > (type == 343 ? 6.0 : 8.0)) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                    npc->frame.y = num * 2;
            }
        } else {
            if (npc->velocity.y < 0.0f)
                npc->frame.y = type == 343 ? 0 : num;
            else
                npc->frame.y = num;
            npc->frame_counter = 0.0;
        }
        rc = TR_TICK_OK;
        break;
    case 348:
        /* Nutcracker. NPC.cs 57867-57892. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
        }
        if (npc->velocity.y != 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 8;
        } else if (npc->velocity.x == 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        } else {
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 6.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y > num * 7)
                npc->frame.y = num;
        }
        rc = TR_TICK_OK;
        break;
    case 349:
        /* Nutcracker (spinning). NPC.cs 57894-57901. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 3.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y > num * 7)
            npc->frame.y = 0;
        rc = TR_TICK_OK;
        break;
    case 350:
        /* Elf Archer. NPC.cs 57735-57767. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->ai[2] > 0.0f) {
                npc->sprite_direction = npc->direction;
                npc->frame.y = num * (tr_f32_to_i32(npc->ai[2]) - 1);
                npc->frame_counter = 0.0;
            } else {
                if (npc->frame.y < num * 7)
                    npc->frame.y = num * 7;
                npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
                npc->frame_counter += (double)(npc->velocity.x * 1.3f);
                if (npc->frame_counter > 4.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                    npc->frame.y = num * 7;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 5;
        }
        rc = TR_TICK_OK;
        break;
    default:
        if (tr_npc_find_frame_is_town_like_type(type)) {
            rc = tr_npc_find_frame_town_like(sim, npc, num);
            break;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame fighter type NPC.cs 57903");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name) return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name) return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

/* Dust.NewDust off-screen / netMode cull returns 6000 without RNG.
 * FindFrame still writes Main.dust[6000]. NPC.cs 56220-56224. Dust.cs 164. */
static int dust_sentinel_write(tr_tick_sim_t *sim, float vx_scale, float vy_scale,
                               int no_gravity)
{
    tr_ck_value_t *dusts;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int sec;

    if (!sim->ck) return TR_TICK_OK;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "collections section");
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts)
        return TR_TICK_OK;
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length");
    slot = &dusts->u.seq.items[6000];
    if (no_gravity) {
        f = ck_obj_field(slot, "noGravity");
        if (f && f->kind == TR_CK_KIND_BOOL)
            f->b = 1u;
    }
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x *= vx_scale;
        f->u.vec2.y *= vy_scale;
    }
    /* The tree pool is still the live copy; mirror the written slot into
     * sim->dust[] for the typed readers and the store write-back. */
    return tr_world_dust_typed_sync_slot(sim, 6000);
}



static int should_bestiary_girl_be_lycantrope(const tr_tick_sim_t *sim)
{
    /* NPC.ShouldBestiaryGirlBeLycantrope. NPC.cs 76426-76435. */
    if (!sim->world.blood_moon || sim->world.day_time) {
        if (sim->world.moon_phase == 0)
            return sim->world.day_time ? 0 : 1;
        return 0;
    }
    return 1;
}

static int make_transition_effects(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                   int32_t old_alt, int32_t current)
{
    int i;

    /* MakeTransitionEffectsForTextureChanges. NPC.cs 73612-73633. */
    if (old_alt == 0 && current == 1) {
        for (i = 0; i < 20; i++) {
            int32_t ds = 6000;
            int32_t dt = 139 + tr_rng_next_max(&sim->main_rand, 4, 73616u);
            int rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y,
                                     npc->width, npc->height / 4, dt, 0.0f, -2.0f,
                                     0, 0, 0, 0, 0, 1.0f, &ds);

            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (old_alt == 1 && current == 0) {
        int rc = tr_npc_poof_of_smoke(sim, npc->position.x, npc->position.y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->type != 633)
        return TR_TICK_OK;
    if ((old_alt == 0 && current == 2) || (old_alt == 2 && current == 0)) {
        for (i = 0; i < 20; i++) {
            {
                int32_t ds = 6000;
                int rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y,
                                         npc->width, npc->height, 262, 0.0f, -2.0f,
                                         0, 0, 0, 0, 0, 1.0f, &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 2.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style5(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;
    int rc;
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 6 / 173: VanillaFindFrame NPC.cs 58423-58432.
     * Type 23: VanillaFindFrame NPC.cs 56208-56266. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    type = npc->type;
    if (type == 23) {
        rc = dust_sentinel_write(sim, 0.3f, 0.3f, 1);
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
    } else if (type == 42 || (type >= 231 && type <= 235)) {
        /* Hornets. NPC.cs 56805-56822 (critters lane). */
        npc->frame_counter += 1.0;
        if (npc->frame_counter < 2.0)
            npc->frame.y = 0;
        else if (npc->frame_counter < 4.0)
            npc->frame.y = num;
        else if (npc->frame_counter < 6.0)
            npc->frame.y = num * 2;
        else if (npc->frame_counter < 8.0)
            npc->frame.y = num;
        else
            npc->frame_counter = 0.0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    } else if (type == 94) {
        /* Corruptor. NPC.cs 58405-58421 (critters lane). */
        npc->frame_counter += 1.0;
        if (npc->frame_counter < 6.0)
            npc->frame.y = 0;
        else if (npc->frame_counter < 12.0)
            npc->frame.y = num;
        else if (npc->frame_counter < 18.0)
            npc->frame.y = num * 2;
        else {
            npc->frame.y = num;
            if (npc->frame_counter >= 23.0)
                npc->frame_counter = 0.0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    } else if (type == 252) {
        /* Parrot. VanillaFindFrame case 252/301. */
        if ((double)npc->velocity.x > 0.5)
            npc->sprite_direction = 1;
        if ((double)npc->velocity.x < -0.5)
            npc->sprite_direction = -1;
        npc->rotation = npc->velocity.x * 0.1f;
        if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
        } else {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 4.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y > num * 4 || npc->frame.y == 0)
                npc->frame.y = num;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    } else if (type == 176) {
        /* Moss Hornet. VanillaFindFrame case 176. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y > num)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    } else if (type == 210 || type == 211) {
        /* Bees. NPC.cs 56743-56786 (critters lane): no dust arm for bees. */
        if (npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        if (npc->velocity.x < 0.0f)
            npc->sprite_direction = -1;
        npc->rotation = npc->velocity.x * 0.1f;
        npc->frame_counter += 1.0;
        npc->rotation = npc->velocity.x * 0.2f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    } else if (type == 205) {
        /* Moth. NPC.cs 56823-56834. */
        npc->frame_counter += 0.5;
        if (npc->frame_counter < 2.0)
            npc->frame.y = 0;
        else if (npc->frame_counter < 4.0)
            npc->frame.y = num;
        else if (npc->frame_counter < 6.0)
            npc->frame.y = num * 2;
        else if (npc->frame_counter < 8.0)
            npc->frame.y = num;
        else
            npc->frame_counter = 0.0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    } else if (type == 619) {
        /* Blood Squid. NPC.cs 50787-50793. */
        if ((npc->frame_counter += 1.0) >= 6.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                npc->frame.y = 0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    } else if (type == 139) {
        /* Probe: VanillaFindFrame has no case 139 (NPC.cs 50549). */
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    } else if (type != 6 && type != 173 && type != 5) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-5 type NPC.cs 58423");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 8.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (type < 0 || type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 58430");
    }
    count = sim->world.npc_frame_count[type];
    if (npc->frame.y >= num * count)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style6(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* VanillaFindFrame has no worm-type case; dedServ keeps frame height 1.
     * NPC.cs 50535-50547 and the switch at 50557. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style6_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame worm type NPC.cs 50557");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style7(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int rc;
    /* VanillaFindFrame town arms. NPC.cs 52073-52819.
     * Shooting frames (ai[0]==12) live in tr_npc_find_frame_town_like.
     * dedServ keeps frame height 1. NPC.cs 50537-50544. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    /* Explosive Bunny 614 shares the bunny frames (NPC.cs 58329-58375)
     * without being a TownCritter. */
    if (npc->type >= 0 && (tr_npc_sets_town_critter(npc->type) || npc->type == 614))
        rc = tr_npc_find_frame_critter(sim, npc, num);
    else
        rc = tr_npc_find_frame_town_like(sim, npc, num);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}

int tr_npc_find_frame_style16(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    /* VanillaFindFrame swim cases. NPC.cs 56320-56391 and 56660-56675.
     * dedServ keeps frame height 1. NPC.cs 50537-50544. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    type = npc->type;
    if (type == 157) {
        npc->sprite_direction = npc->direction;
        npc->frame_counter += 1.0;
        if (!npc->wet)
            npc->frame_counter += 1.0;
        {
            int num56 = 5;
            if (npc->frame_counter < (double)num56)
                npc->frame.y = 0;
            else if (npc->frame_counter < (double)(num56 * 2))
                npc->frame.y = num;
            else if (npc->frame_counter < (double)(num56 * 3))
                npc->frame.y = num * 2;
            else if (npc->frame_counter < (double)(num56 * 4))
                npc->frame.y = num;
            else if (npc->frame_counter < (double)(num56 * 5))
                npc->frame.y = num * 3;
            else if (npc->frame_counter < (double)(num56 * 6))
                npc->frame.y = num * 4;
            else if (npc->frame_counter < (double)(num56 * 7))
                npc->frame.y = num * 5;
            else if (npc->frame_counter < (double)(num56 * 8))
                npc->frame.y = num * 4;
            else
                npc->frame_counter = 0.0;
        }
    } else if (type == 55 || type == 57 || type == 58 || type == 102
               || type == 241 || type == 465 || type == 592 || type == 607) {
        npc->sprite_direction = npc->direction;
        npc->frame_counter += 1.0;
        if (npc->wet) {
            if (npc->frame_counter < 6.0)
                npc->frame.y = 0;
            else if (npc->frame_counter < 12.0)
                npc->frame.y = num;
            else if (npc->frame_counter < 18.0)
                npc->frame.y = num * 2;
            else if (npc->frame_counter < 24.0)
                npc->frame.y = num * 3;
            else
                npc->frame_counter = 0.0;
        } else if (npc->frame_counter < 6.0) {
            npc->frame.y = num * 4;
        } else if (npc->frame_counter < 12.0) {
            npc->frame.y = num * 5;
        } else {
            npc->frame_counter = 0.0;
        }
    } else if (type == 65) {
        npc->sprite_direction = npc->direction;
        npc->frame_counter += 1.0;
        if (npc->wet && type == 65) {
            if (npc->frame_counter < 6.0)
                npc->frame.y = 0;
            else if (npc->frame_counter < 12.0)
                npc->frame.y = num;
            else if (npc->frame_counter < 18.0)
                npc->frame.y = num * 2;
            else if (npc->frame_counter < 24.0)
                npc->frame.y = num * 3;
            else
                npc->frame_counter = 0.0;
        }
    } else {
        {
            int rc = tr_npc_find_frame_style16_extra(sim, npc, num);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
        }
    }
    if (type < 0 || type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 56348");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style24(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;
    int rc;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    type = npc->type;
    if (type == 611) {
        rc = tr_npc_find_frame_owl(sim, npc, num);
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
    if (type == 74 || type == 297 || type == 298 || type == 442) {
        /* VanillaFindFrame birds. NPC.cs 55908-55930. */
        npc->sprite_direction = npc->direction;
        npc->rotation = npc->velocity.x * 0.1f;
        if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
            npc->frame.y = num * 4;
            npc->frame_counter = 0.0;
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return TR_TICK_OK;
        }
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 55920");
        }
        count = sim->world.npc_frame_count[type] - 1;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 671 || type == 672 || type == 673 || type == 674 || type == 675) {
        /* VanillaFindFrame seagulls. NPC.cs 55932-55955. */
        npc->sprite_direction = npc->direction;
        npc->rotation = npc->velocity.x * 0.1f;
        if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return TR_TICK_OK;
        }
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 55945");
        }
        count = sim->world.npc_frame_count[type];
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 4.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
        if (npc->frame.y >= num * count)
            npc->frame.y = num;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-24 type NPC.cs 55908");
}

int tr_npc_find_frame_style65(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t num183;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    type = npc->type;
    if (type != 356 && type != 444 && type != 653 && type != 661) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-65 type NPC.cs 55268");
    }
    /* VanillaFindFrame butterflies. NPC.cs 55268-55294. */
    num183 = 7;
    npc->rotation = npc->velocity.x * 0.3f;
    npc->sprite_direction = npc->direction;
    npc->frame_counter = npc->frame_counter + 1.0
        + (double)((fabsf(npc->velocity.x) + fabsf(npc->velocity.y)) / 2.0f);
    if (npc->frame_counter < (double)num183) {
        npc->frame.y = 0;
    } else if (npc->frame_counter < (double)(num183 * 2)) {
        npc->frame.y = num;
    } else if (npc->frame_counter < (double)(num183 * 3)) {
        npc->frame.y = num * 2;
    } else {
        npc->frame.y = num;
        if (npc->frame_counter >= (double)(num183 * 4 - 1))
            npc->frame_counter = 0.0;
    }
    if (type != 444 && type != 653 && type != 661)
        npc->frame.y += tr_f32_to_i32((float)(num * 3) * (npc->ai[2] - 1.0f));
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

static void update_gravity(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           float *gravity, float *max_fall)
{
    float num;
    float num2;
    /* UpdateNPC_UpdateGravity. NPC.cs 74121-74195. Setter writes vanilla*. */
    *max_fall = 10.0f;
    *gravity = 0.3f;
    npc->vanilla_max_fall_speed = 10.0f;
    npc->vanilla_gravity = 0.3f;
    if (!npc->gravity_ignores_type) {
        /* UpdateNPC_UpdateGravity type arms. NPC.cs 74129-74159. */
        int32_t t = npc->type;

        if (t == 258) {
            *gravity = 0.1f;
            if (npc->velocity.y > 3.0f)
                npc->velocity.y = 3.0f;
        } else if (t == 425 && npc->ai[2] == 1.0f) {
            *gravity = 0.1f;
        } else if ((t == 576 || t == 577) && npc->ai[0] > 0.0f && npc->ai[1] == 2.0f) {
            *gravity = 0.45f;
            if (npc->velocity.y > 32.0f)
                npc->velocity.y = 32.0f;
        } else if (t == 427 && npc->ai[2] == 1.0f) {
            *gravity = 0.1f;
            if (npc->velocity.y > 4.0f)
                npc->velocity.y = 4.0f;
        } else if (t == 426) {
            *gravity = 0.1f;
            if (npc->velocity.y > 3.0f)
                npc->velocity.y = 3.0f;
        } else if (t == 541) {
            *gravity = 0.0f;
        } else if (npc->ai_style == 7 && npc->ai[0] == 25.0f) {
            *gravity = 0.0f;
        }
        npc->vanilla_gravity = *gravity;
    }
    if (!npc->gravity_ignores_space) {
        num = (float)sim->world.max_tiles_x / 4200.0f;
        num *= num;
        num2 = (float)((double)(npc->position.y / 16.0f - (60.0f + 10.0f * num))
                       / (sim->world.world_surface / 6.0));
        if ((double)num2 < 0.25)
            num2 = 0.25f;
        if (num2 > 1.0f)
            num2 = 1.0f;
        *gravity *= num2;
        npc->vanilla_gravity = *gravity;
    }
    if (npc->gravity_ignores_liquid)
        return;
    if (npc->wet) {
        if (npc->shimmer_wet) {
            *gravity = 0.15f;
            *max_fall = 5.5f;
        } else if (npc->honey_wet) {
            *gravity = 0.1f;
            *max_fall = 4.0f;
        } else {
            *gravity = 0.2f;
            *max_fall = 7.0f;
        }
        npc->vanilla_gravity = *gravity;
        npc->vanilla_max_fall_speed = *max_fall;
    }
}

static void gfx_off(tr_tick_npc_t *npc)
{
    float num6 = 1.0f + fabsf(npc->velocity.x) / 3.0f;
    if (npc->gfx_off_y > 0.0f) {
        npc->gfx_off_y -= num6 * npc->step_speed;
        if (npc->gfx_off_y < 0.0f)
            npc->gfx_off_y = 0.0f;
    } else if (npc->gfx_off_y < 0.0f) {
        npc->gfx_off_y += num6 * npc->step_speed;
        if (npc->gfx_off_y > 0.0f)
            npc->gfx_off_y = 0.0f;
    }
    if (npc->gfx_off_y > 16.0f)
        npc->gfx_off_y = 16.0f;
    if (npc->gfx_off_y < -16.0f)
        npc->gfx_off_y = -16.0f;
}

static tr_ck_value_t *npc_ck_slot(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_value_t *npcs;
    int sec;

    if (!sim || !sim->ck || slot < 0)
        return NULL;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return NULL;
    npcs = ck_named(&sim->ck->bin_section[sec], "Main.npc");
    if (!npcs)
        return NULL;
    if (npcs->kind != TR_CK_KIND_ARRAY && npcs->kind != TR_CK_KIND_LIST)
        return NULL;
    if (!npcs->u.seq.items || slot >= npcs->n)
        return NULL;
    return &npcs->u.seq.items[slot];
}

int tr_npc_old_pos_at(tr_tick_sim_t *sim, int32_t slot, int32_t j, float *x, float *y)
{
    /* NPC.oldPos[j]; the tail past the bind cap of 10 lives in the
     * checkpoint tree (critters lane). -1 past oldPos.Length. */
    tr_ck_value_t *obj, *arr;
    if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP || j < 0)
        return -1;
    if (j < 10) {
        *x = sim->npcs[slot].old_pos[j].x;
        *y = sim->npcs[slot].old_pos[j].y;
        return 0;
    }
    obj = npc_ck_slot(sim, slot);
    arr = obj ? ck_obj_field(obj, "oldPos") : NULL;
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || !arr->u.seq.items || j >= arr->n || arr->u.seq.items[j].kind != TR_CK_KIND_VEC2)
        return -1;
    *x = arr->u.seq.items[j].u.vec2.x;
    *y = arr->u.seq.items[j].u.vec2.y;
    return 0;
}

/* Grown NPC trail arrays, one buffer per NPC slot (oldPos, oldRot). The
 * longest TrailCacheLength is 60 (type 677). Critters lane. */
enum { TR_NPC_TRAIL_MAX = 64 };
typedef tr_ck_value_t npc_trail_rows_t[2][TR_NPC_TRAIL_MAX];
/* Per-sim pool 28 (tr_tick_sim_pool; npc-combat id table in npc_shell.c). */

static int npc_trail_resize(tr_tick_sim_t *sim, tr_ck_value_t *arr, uint8_t kind, int32_t want, int32_t slot,
                            int which)
{
    int32_t i;
    tr_ck_value_t *dst;
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST))
        return 0;
    if (want < 0 || want > TR_NPC_TRAIL_MAX)
        return -1;
    if (arr->n == want)
        return 0;
    if (want < arr->n) {
        arr->n = want;
        if (arr->u.seq.lengths)
            arr->u.seq.lengths[0] = want;
        return 0;
    }
    {
        npc_trail_rows_t *s_npc_trail_buf =
            tr_tick_sim_pool(sim, 28, sizeof(npc_trail_rows_t) * TR_TICK_SIM_NPC_CAP);

        if (!s_npc_trail_buf)
            return -1;
        dst = s_npc_trail_buf[slot][which];
    }
    for (i = 0; i < want; i++) {
        if (i < arr->n && arr->u.seq.items)
            dst[i] = arr->u.seq.items[i];
        else {
            memset(&dst[i], 0, sizeof(dst[i]));
            dst[i].kind = kind;
        }
    }
    arr->u.seq.items = dst;
    arr->n = want;
    if (arr->u.seq.lengths)
        arr->u.seq.lengths[0] = want;
    return 0;
}

int tr_npc_trail_resize_ck(tr_tick_sim_t *sim, int32_t slot, int32_t want)
{
    /* NPC.SetDefaults: Array.Resize(oldPos/oldRot, TrailCacheLength).
     * NPC.cs 2702-2709 (critters lane). */
    tr_ck_value_t *obj = npc_ck_slot(sim, slot);
    if (!obj || slot < 0 || slot >= TR_TICK_SIM_NPC_CAP)
        return TR_TICK_OK;
    if (npc_trail_resize(sim, ck_obj_field(obj, "oldPos"), TR_CK_KIND_VEC2, want, slot, 0) != 0
        || npc_trail_resize(sim, ck_obj_field(obj, "oldRot"), TR_CK_KIND_F32, want, slot, 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "NPC TrailCacheLength %d NPC.cs 2706",
                                (int)want);
    return TR_TICK_OK;
}

void tr_npc_trail_reset_ck(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_value_t *obj = npc_ck_slot(sim, slot);
    tr_ck_value_t *arr;
    int32_t i;
    if (!obj)
        return;
    arr = ck_obj_field(obj, "oldPos");
    if (arr && (arr->kind == TR_CK_KIND_ARRAY || arr->kind == TR_CK_KIND_LIST)
        && arr->u.seq.items) {
        for (i = 0; i < arr->n; i++) {
            if (arr->u.seq.items[i].kind == TR_CK_KIND_VEC2) {
                arr->u.seq.items[i].u.vec2.x = 0.0f;
                arr->u.seq.items[i].u.vec2.y = 0.0f;
            }
        }
    }
    arr = ck_obj_field(obj, "oldRot");
    if (arr && (arr->kind == TR_CK_KIND_ARRAY || arr->kind == TR_CK_KIND_LIST)
        && arr->u.seq.items) {
        for (i = 0; i < arr->n; i++) {
            if (arr->u.seq.items[i].kind == TR_CK_KIND_F32)
                arr->u.seq.items[i].u.f32 = 0.0f;
        }
    }
}

/* Trailing modes 4-7 keep TrailCacheLength positions, which can exceed the
 * typed old_pos[10] / old_rot[10]. The typed fields own entries 0-9 and the
 * checkpoint array owns only the tail (10 and up): its copy of the prefix
 * is refreshed from the typed fields only when the sim is stored, so it is
 * stale between stores (tick_tape ck_poison). Shift the tail from the typed
 * prefix, then shift the prefix. */
static void trail_shift_long(tr_tick_npc_t *npc, tr_ck_value_t *old_pos,
                             tr_ck_value_t *old_rot, int rot, float hx, float hy)
{
    int32_t i;

    if (old_pos && (old_pos->kind == TR_CK_KIND_ARRAY || old_pos->kind == TR_CK_KIND_LIST)
        && old_pos->u.seq.items) {
        for (i = old_pos->n - 1; i >= 10; i--) {
            if (old_pos->u.seq.items[i].kind != TR_CK_KIND_VEC2)
                continue;
            if (i - 1 >= 10) {
                if (old_pos->u.seq.items[i - 1].kind == TR_CK_KIND_VEC2)
                    old_pos->u.seq.items[i].u.vec2 = old_pos->u.seq.items[i - 1].u.vec2;
            } else {
                old_pos->u.seq.items[i].u.vec2.x = npc->old_pos[i - 1].x;
                old_pos->u.seq.items[i].u.vec2.y = npc->old_pos[i - 1].y;
            }
        }
    }
    if (rot && old_rot && (old_rot->kind == TR_CK_KIND_ARRAY || old_rot->kind == TR_CK_KIND_LIST)
        && old_rot->u.seq.items) {
        for (i = old_rot->n - 1; i >= 10; i--) {
            if (old_rot->u.seq.items[i].kind != TR_CK_KIND_F32)
                continue;
            if (i - 1 >= 10) {
                if (old_rot->u.seq.items[i - 1].kind == TR_CK_KIND_F32)
                    old_rot->u.seq.items[i].u.f32 = old_rot->u.seq.items[i - 1].u.f32;
            } else {
                old_rot->u.seq.items[i].u.f32 = npc->old_rot[i - 1];
            }
        }
    }
    for (i = 9; i > 0; i--) {
        npc->old_pos[i] = npc->old_pos[i - 1];
        if (rot)
            npc->old_rot[i] = npc->old_rot[i - 1];
    }
    npc->old_pos[0].x = hx;
    npc->old_pos[0].y = hy;
    if (rot)
        npc->old_rot[0] = npc->rotation;
}

static int update_trails(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num;
    int32_t i;
    tr_ck_value_t *obj;
    tr_ck_value_t *old_pos;
    tr_ck_value_t *old_rot;
    float hx;
    float hy;

    if (npc->type < 0 || npc->type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented TrailingMode type NPC.cs 74024");
    num = tr_npc_sets_trailing_mode(npc->type);
    if (num < 0)
        return TR_TICK_OK;
    hx = npc->position.x + npc->net_offset.x;
    hy = npc->position.y + npc->net_offset.y;
    obj = npc_ck_slot(sim, npc->who_am_i);
    old_pos = obj ? ck_obj_field(obj, "oldPos") : NULL;
    old_rot = obj ? ck_obj_field(obj, "oldRot") : NULL;
    if (num == 0) {
        /* UpdateNPC_UpdateTrails trailing mode 0. NPC.cs 74025-74035.
         * Types 439/440. localAI[3] is the two-tick stride. */
        if (npc->local_ai[3] <= 0.0f) {
            npc->local_ai[3] = 2.0f;
            for (i = 9; i > 0; i--)
                npc->old_pos[i] = npc->old_pos[i - 1];
            npc->old_pos[0].x = hx;
            npc->old_pos[0].y = hy;
        }
        npc->local_ai[3] -= 1.0f;
        return TR_TICK_OK;
    }
    if (num == 1) {
        /* UpdateNPC_UpdateTrails trailing mode 1. NPC.cs 74038-74044. */
        for (i = 9; i > 0; i--)
            npc->old_pos[i] = npc->old_pos[i - 1];
        npc->old_pos[0].x = hx;
        npc->old_pos[0].y = hy;
        return TR_TICK_OK;
    }
    if (num == 2) {
        /* UpdateNPC_UpdateTrails trailing mode 2. NPC.cs 74046-74061.
         * (int)ai[0] == 4 also matches 4.1f. TrailCacheLength is 10. */
        if (tr_f32_to_i32(npc->ai[0]) == 4 || npc->ai[0] == 5.0f
            || npc->ai[0] == 6.0f) {
            for (i = 9; i > 0; i--) {
                npc->old_pos[i] = npc->old_pos[i - 1];
                npc->old_rot[i] = npc->old_rot[i - 1];
            }
            npc->old_pos[0].x = hx;
            npc->old_pos[0].y = hy;
            npc->old_rot[0] = npc->rotation;
        } else {
            for (i = 9; i >= 0; i--) {
                npc->old_pos[i].x = hx;
                npc->old_pos[i].y = hy;
                npc->old_rot[i] = npc->rotation;
            }
        }
        return TR_TICK_OK;
    }
    if (num == 3) {
        /* UpdateNPC_UpdateTrails trailing mode 3. NPC.cs 74064-74071. */
        for (i = 9; i > 0; i--) {
            npc->old_pos[i] = npc->old_pos[i - 1];
            npc->old_rot[i] = npc->old_rot[i - 1];
        }
        npc->old_pos[0].x = hx;
        npc->old_pos[0].y = hy;
        npc->old_rot[0] = npc->rotation;
        return TR_TICK_OK;
    }
    if (num == 4) {
        /* UpdateNPC_UpdateTrails trailing mode 4. NPC.cs 74075-74082: one
         * Lighting.AddLight at the NPC's position tile per shifted oldPos
         * entry (oldPos.Length - 1 calls). */
        {
            int32_t n = (old_pos && old_pos->n > 0) ? old_pos->n : 10;
            int32_t lx = (int32_t)npc->position.x / 16, ly = (int32_t)npc->position.y / 16;
            for (i = n - 1; i > 0; i--) {
                int lrc = tr_light_add(sim, lx, ly, 0.3f, 0.0f, 0.2f);
                if (lrc != TR_TICK_OK)
                    return lrc;
            }
        }
        if (old_pos && old_pos->n > 0) {
            trail_shift_long(npc, old_pos, NULL, 0, hx, hy);
            return TR_TICK_OK;
        }
        for (i = 9; i > 0; i--)
            npc->old_pos[i] = npc->old_pos[i - 1];
        npc->old_pos[0].x = hx;
        npc->old_pos[0].y = hy;
        return TR_TICK_OK;
    }
    if (num == 5 || num == 6) {
        /* UpdateNPC_UpdateTrails trailing modes 5 and 6 (same body).
         * NPC.cs 74084-74098; mode 5 added by the critters lane.
         * TrailCacheLength can exceed the typed bind cap of 10. */
        if (old_pos && old_pos->n > 0) {
            trail_shift_long(npc, old_pos, NULL, 0, hx, hy);
            return TR_TICK_OK;
        }
        for (i = 9; i > 0; i--)
            npc->old_pos[i] = npc->old_pos[i - 1];
        npc->old_pos[0].x = hx;
        npc->old_pos[0].y = hy;
        return TR_TICK_OK;
    }
    if (num == 7) {
        /* UpdateNPC_UpdateTrails mode 7. NPC.cs 74100-74108. Type 522 uses
         * TrailCacheLength 20, so the checkpoint array is longer than the
         * typed old_pos[10] prefix. */
        if (old_pos && old_pos->n > 0) {
            trail_shift_long(npc, old_pos, old_rot, 1, hx, hy);
            return TR_TICK_OK;
        }
        for (i = 9; i > 0; i--) {
            npc->old_pos[i] = npc->old_pos[i - 1];
            npc->old_rot[i] = npc->old_rot[i - 1];
        }
        npc->old_pos[0].x = hx;
        npc->old_pos[0].y = hy;
        npc->old_rot[0] = npc->rotation;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented UpdateNPC_UpdateTrails NPC.cs 74022");
}

static int update_critter_sounds(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type = npc->type;

    /* UpdateNPC_CritterSounds. NPC.cs 75195-75271.
     * PlaySound is presentation; Next still runs (GOAL.md D2). */
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (type == 611 && !sim->world.day_time) {
        if (tr_rng_next_max(&sim->main_rand, 700, 75200u) == 0) {
            /* SoundEngine.PlaySound skipped under dedServ. */
        }
    }
    /* Gold duck. NPC.cs 75203. PlaySound is presentation. */
    if (type >= 602 && type <= 603 && sim->world.day_time)
        (void)tr_rng_next_max(&sim->main_rand, 1200, 75203u);
    /* Duck / mallard, frogs, birds, mice: one else-if chain, NPC.cs
     * 75206-75270. PlaySound is presentation; Next still runs. */
    if (type >= 362 && type <= 365) {
        if (sim->world.day_time)
            (void)tr_rng_next_max(&sim->main_rand, 200, 75207u);
    } else if (type == 361 || type == 445 || type == 687) {
        if ((double)fabsf(npc->velocity.x) < 0.5
            && (!sim->world.day_time
                || (double)npc->position.y > sim->world.world_surface * 16.0))
            (void)tr_rng_next_max(&sim->main_rand, 200, 75211u);
    } else if (type == 74 || type == 297 || type == 298 || type == 442
               || type == 671 || type == 672 || type == 673 || type == 674
               || type == 675) {
        if (!sim->world.day_time || !(sim->world.time < 18000.0))
            return TR_TICK_OK;
        if (tr_rng_next_max(&sim->main_rand, 400, 75219u) != 0)
            return TR_TICK_OK;
        if (type == 74)
            (void)tr_rng_next_max(&sim->main_rand, 3, 75223u);
        if (type == 298)
            (void)tr_rng_next_max(&sim->main_rand, 3, 75233u);
        if (type == 442)
            (void)tr_rng_next_max(&sim->main_rand, 5, 75249u);
    } else if (type == 300 || type == 447 || type == 610) {
        (void)tr_rng_next_max(&sim->main_rand, 1800, 75268u);
    }
    return TR_TICK_OK;
}

static int check_life_regen(tr_tick_npc_t *npc)
{
    /* CheckLifeRegen. NPC.cs 75433-75446. */
    if (npc->life < npc->life_max) {
        npc->friendly_regen++;
        if (npc->dryad_ward)
            npc->friendly_regen += 10;
        if (npc->friendly_regen > 180) {
            npc->friendly_regen = 0;
            npc->life++;
            npc->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

static int update_inner(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t slot)
{
    float gravity;
    float max_fall;
    int rc;
    int i;

    if (sim->world.npc_off_set_delay_time > 0) {
        npc->net_offset.x = 0.0f;
        npc->net_offset.y = 0.0f;
    } else if (sim->world.net_mode == 2) {
        npc->net_offset.x = 0.0f;
        npc->net_offset.y = 0.0f;
    } else if (sim->world.multiplayer_npc_smoothing_range <= 0) {
        npc->net_offset.x = 0.0f;
        npc->net_offset.y = 0.0f;
    } else if (vec2_nonzero(npc->net_offset)) {
        /* UpdateNPC_Inner netOffset smoothing. NPC.cs 73666-73698. */
        if (tr_npc_sets_no_multiplayer_smoothing_by_type(npc->type)) {
            npc->net_offset.x = 0.0f;
            npc->net_offset.y = 0.0f;
        } else if (npc->ai_style >= 0 && npc->ai_style < 688
                   && tr_npc_sets_no_multiplayer_smoothing_by_ai(npc->ai_style)) {
            npc->net_offset.x = 0.0f;
            npc->net_offset.y = 0.0f;
        } else {
            float num = 2.0f;
            float num2 = (float)sim->world.multiplayer_npc_smoothing_range;
            float num3;
            tr_tick_vec2_t vector;

            num3 = vec2_length(npc->net_offset);
            if (num3 > num2) {
                vec2_normalize(&npc->net_offset);
                npc->net_offset.x *= num2;
                npc->net_offset.y *= num2;
                num3 = vec2_length(npc->net_offset);
            }
            num += num3 / num2 * num;
            vector = npc->net_offset;
            vec2_normalize(&vector);
            vector.x *= num;
            vector.y *= num;
            npc->net_offset.x -= vector.x;
            npc->net_offset.y -= vector.y;
            if (vec2_length(npc->net_offset) < num) {
                npc->net_offset.x = 0.0f;
                npc->net_offset.y = 0.0f;
            }
            if (npc->town_npc) {
                float hx = (float)(npc->home_tile_x * 16 + 8 - npc->width / 2);
                float hy = (float)(npc->home_tile_y * 16 - npc->height) - 0.1f;
                float dx = npc->position.x - hx;
                float dy = npc->position.y - hy;
                if ((float)sqrt((double)(dx * dx + dy * dy)) < 1.0f) {
                    npc->net_offset.x = 0.0f;
                    npc->net_offset.y = 0.0f;
                }
                if (npc->ai[0] == 25.0f) {
                    npc->net_offset.x = 0.0f;
                    npc->net_offset.y = 0.0f;
                }
            }
        }
    }

    /* UpdateAltTexture. NPC.cs 73592-73609. */
    if (npc->town_npc) {
        int32_t old_alt = npc->alt_texture;
        int party = (sim->world.birthday_party_genuine_party
                     || sim->world.birthday_party_manual_party
                     || npc->force_party_hat_on) ? 1 : 0;
        if (npc->type == 441 || npc->type == 453 || npc->type == 633)
            party = 0;
        npc->alt_texture = 0;
        if (party)
            npc->alt_texture = 1;
        if (npc->type == 633 && should_bestiary_girl_be_lycantrope(sim))
            npc->alt_texture = 2;
        if (!npc->force_party_hat_on) {
            rc = make_transition_effects(sim, npc, old_alt, npc->alt_texture);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (npc->type == 368)
        sim->world.npc_travel_npc = 1;
    if (sim->world.net_mode != 2) {
        /* UpdateNPC_CastLights. NPC.cs 75273-75348. Lighting.AddLight is
         * presentation. Gold critters sparkle by Lighting.GetColor at the
         * centre (zero off the light map, as on dedServ). */
        if ((npc->type >= 442 && npc->type <= 448) || npc->type == 539
            || npc->type == 592 || npc->type == 593 || npc->type == 601
            || npc->type == 605 || npc->type == 627) {
            uint8_t cr, cg, cb;

            npc->position.x += npc->net_offset.x;
            npc->position.y += npc->net_offset.y;
            tr_light_get_color_rgb(sim,
                                   tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16,
                                   tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) / 16,
                                   &cr, &cg, &cb);
            if (cr > 20 || cb > 20 || cg > 20) {
                int32_t num = cr;

                if (cg > num)
                    num = cg;
                if (cb > num)
                    num = cb;
                num /= 30;
                if (tr_rng_next_max(&sim->main_rand, 300, 75287u) < num) {
                    /* NPC.cs 75288-75289. */
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                         npc->height, 43, 0.0f, 0.0f, 254, 255, 255, 0, 255,
                                         0.5f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
        }
        {
            int32_t lx = (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16;
            int32_t ly = (int32_t)(npc->position.y + (float)(npc->height / 2)) / 16;
            float mt = (float)(270 - (int32_t)sim->world.mouse_text_color) / 500.0f;

            if (npc->type == 160) {
                /* Truffle glow. NPC.cs 75295-75311. */
                float n3 = (float)tr_rng_next_range(&sim->main_rand, 28, 42, 75296u) * 0.005f + mt;
                float n4 = 0.1f, n5 = 0.3f + n3 / 2.0f, n6 = 0.6f + n3;
                if (npc->town_npc_variation_index == 1) {
                    float t = n4;
                    n4 = n6;
                    n6 = t;
                }
                rc = tr_light_add(sim, lx, ly, n4 * 0.35f, n5 * 0.35f, n6 * 0.35f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if ((npc->type >= 254 && npc->type <= 261) || npc->type == 634
                || npc->type == 635) {
                /* Glowing mushroom enemies. NPC.cs 75313-75327. */
                float n9 = (float)tr_rng_next_range(&sim->main_rand, 28, 42, 75316u) * 0.005f + mt;
                float n13 = npc->type == 634 ? 0.65f : 0.35f;
                rc = tr_light_add(sim, lx, ly, 0.1f * n13, (0.3f + n9 / 2.0f) * n13,
                                  (0.6f + n9) * n13);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (npc->type == 209) {
                /* Cyborg. NPC.cs 75341-75353. */
                float n14 = (float)tr_rng_next_range(&sim->main_rand, 28, 42, 75330u) * 0.005f + mt;
                rc = tr_light_add(sim, lx, ly, 0.1f * 0.35f, (0.3f + n14 / 2.0f) * 0.35f,
                                  (0.4f + n14 / 2.0f) * 0.35f);
                if (rc == TR_TICK_OK && npc->ai[0] == 12.0f)
                    rc = tr_light_add_pos(sim, npc->position.x + (float)(npc->width / 2),
                                          npc->position.y, 0.3f, 0.1f, 0.1f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (npc->type == 44) {
                /* Undead Miner's lamp. NPC.cs 75356-75357. */
                rc = tr_light_add(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16,
                                  (int32_t)(npc->position.y + 4.0f) / 16, 0.9f, 0.75f, 0.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (npc->teleport_time > 0.0f) {
        /* UpdateNPC_TeleportVisuals. NPC.cs 75153-75192. */
        if (npc->teleport_style == 0) {
            int32_t roll = tr_rng_next_max(&sim->main_rand, 100, 75159u);

            if ((float)roll <= 100.0f * npc->teleport_time * 2.0f) {
                /* NPC.cs 75160-75163 on getRect(). */
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, (float)tr_f32_to_i32(npc->position.x),
                                     (float)tr_f32_to_i32(npc->position.y),
                                     npc->width, npc->height, 159, 0.0f, 0.0f, 0, 0,
                                     0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", npc->teleport_time * 1.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 1.1f, 1.1f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (npc->teleport_style == 4) {
            /* NPC.cs 75166-75176. */
            npc->teleport_time -= 0.02f;
            if ((float)tr_rng_next_max(&sim->main_rand, 100, 75168u)
                <= 100.0f * npc->teleport_time) {
                int32_t ds = 6000;
                uint8_t c[4];

                tr_portal_color(npc->last_portal_color_index, c);
                rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                     npc->height, 263, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_color(sim, ds, "color", c[0], c[1], c[2], c[3]);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.4f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (npc->teleport_style == 12) {
            /* NPC.cs 75177-75187: dust 263 on position, the visual-effects
             * clock's hue, alpha 0. */
            npc->teleport_time -= 0.02f;
            if ((float)tr_rng_next_max(&sim->main_rand, 100, 75179u)
                <= 100.0f * npc->teleport_time) {
                int32_t ds = 6000;
                uint8_t cr, cg, cb;
                float hue = fmodf((float)(sim->world.time_for_visual_effects / 60.0), 1.0f);

                tr_projectile_hsl_to_rgb(hue, 1.0f, 0.75f, &cr, &cg, &cb);
                rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                     npc->height, 263, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_color(sim, ds, "color", cr, cg, cb, 0);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.4f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (npc->teleport_style == 13) {
            /* NPC.cs 75188-75190. */
            npc->teleport_time = 0.0f;
        }
        {
            float t = npc->teleport_time - 0.005f;

            npc->teleport_time = (t < 0.0f) ? 0.0f : t;
        }
    }
    rc = update_critter_sounds(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    if (npc->ai_style == 7 && npc->position.y > sim->world.bottom_world - 640.0f
        + (float)npc->height && sim->world.net_mode != 1 && !sim->world.x_mas) {
        /* StrikeNPCNoInteraction(9999, 0f, 0) InstantKill. NPC.cs 73711. */
        tr_npc_hit_info_t hit;
        int32_t dealt = 0;

        memset(&hit, 0, sizeof(hit));
        hit.instant_kill = 1;
        rc = tr_npc_strike_npc_hit(sim, slot, &hit, 0, 1, &dealt);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.net_mode == 1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client section load NPC.cs 73717");
    }

    tr_npc_buff_flags_reset(npc);
    update_gravity(sim, npc, &gravity, &max_fall);
    rc = tr_npc_buff_set_flags(sim, npc, 1);
    if (rc != TR_TICK_OK) return rc;
    rc = tr_npc_soul_drain_debuff(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    rc = tr_npc_buff_clear_expired(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    rc = tr_npc_buff_apply_dots(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    rc = tr_npc_buff_apply_vfx(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    rc = tr_npc_blood_moon_transformations(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    if (npc->sound_delay > 0)
        npc->sound_delay--;
    if (npc->life <= 0) {
        npc->active = 0;
        npc->net_update = 0;
        npc->just_hit = 0;
        return TR_TICK_OK;
    }

    npc->old_target = npc->target;
    npc->old_direction = npc->direction;
    npc->old_direction_y = npc->direction_y;
    gfx_off(npc);
    rc = tr_npc_try_portal_jumping(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    rc = tr_npc_idle_sounds(sim, npc);
    if (rc != TR_TICK_OK) return rc;

    if (npc->ai_style == 0)
        rc = tr_npc_ai_style_000(sim, npc);
    else if (npc->ai_style == 1)
        rc = tr_npc_ai_style_001(sim, npc);
    else if (npc->ai_style == 2)
        rc = tr_npc_ai_style_002(sim, npc);
    else if (npc->ai_style == 3)
        rc = tr_npc_ai_style_003(sim, npc);
    else if (npc->ai_style == 4)
        rc = tr_npc_ai_style_004(sim, npc);
    else if (npc->ai_style == 5)
        rc = tr_npc_ai_style_005(sim, npc);
    else if (npc->ai_style == 6)
        rc = tr_npc_ai_style_006(sim, npc);
    else if (npc->ai_style == 7)
        rc = tr_npc_ai_style_007(sim, npc);
    else if (npc->ai_style == 8)
        rc = tr_npc_ai_style_008(sim, npc);
    else if (npc->ai_style == 9)
        rc = tr_npc_ai_style_009(sim, npc);
    else if (npc->ai_style == 10)
        rc = tr_npc_ai_style_010(sim, npc);
    else if (npc->ai_style == 11)
        rc = tr_npc_ai_style_011(sim, npc);
    else if (npc->ai_style == 12)
        rc = tr_npc_ai_style_012(sim, npc);
    else if (npc->ai_style == 13)
        rc = tr_npc_ai_style_013(sim, npc);
    else if (npc->ai_style == 14)
        rc = tr_npc_ai_style_014(sim, npc);
    else if (npc->ai_style == 15)
        rc = tr_npc_ai_style_015(sim, npc);
    else if (npc->ai_style == 16)
        rc = tr_npc_ai_style_016(sim, npc);
    else if (npc->ai_style == 17)
        rc = tr_npc_ai_style_017(sim, npc);
    else if (npc->ai_style == 18)
        rc = tr_npc_ai_style_018(sim, npc);
    else if (npc->ai_style == 19)
        rc = tr_npc_ai_style_019(sim, npc);
    else if (npc->ai_style == 20)
        rc = tr_npc_ai_style_020(sim, npc);
    else if (npc->ai_style == 21)
        rc = tr_npc_ai_style_021(sim, npc);
    else if (npc->ai_style == 22)
        rc = tr_npc_ai_style_022(sim, npc);
    else if (npc->ai_style == 23)
        rc = tr_npc_ai_style_023(sim, npc);
    else if (npc->ai_style == 24)
        rc = tr_npc_ai_style_024(sim, npc);
    else if (npc->ai_style == 25)
        rc = tr_npc_ai_style_025(sim, npc);
    else if (npc->ai_style == 26)
        rc = tr_npc_ai_style_026(sim, npc);
    else if (npc->ai_style == 30)
        rc = tr_npc_ai_style_030(sim, npc);
    else if (npc->ai_style == 31)
        rc = tr_npc_ai_style_031(sim, npc);
    else if (npc->ai_style == 32)
        rc = tr_npc_ai_style_032(sim, npc);
    else if (npc->ai_style == 37)
        rc = tr_npc_ai_style_037(sim, npc);
    else if (npc->ai_style == 33)
        rc = tr_npc_ai_style_033(sim, npc);
    else if (npc->ai_style == 34)
        rc = tr_npc_ai_style_034(sim, npc);
    else if (npc->ai_style == 36)
        rc = tr_npc_ai_style_036(sim, npc);
    else if (npc->ai_style == 35)
        rc = tr_npc_ai_style_035(sim, npc);
    else if (npc->ai_style == 28)
        rc = tr_npc_ai_style_028(sim, npc);
    else if (npc->ai_style == 29)
        rc = tr_npc_ai_style_029(sim, npc);
    else if (npc->ai_style == 27)
        rc = tr_npc_ai_style_027(sim, npc);
    else if (npc->ai_style == 38)
        rc = tr_npc_ai_style_038(sim, npc);
    else if (npc->ai_style == 39)
        rc = tr_npc_ai_style_039(sim, npc);
    else if (npc->ai_style == 40)
        rc = tr_npc_ai_style_040(sim, npc);
    else if (npc->ai_style == 41)
        rc = tr_npc_ai_style_041(sim, npc);
    else if (npc->ai_style == 42)
        rc = tr_npc_ai_style_042(sim, npc);
    else if (npc->ai_style == 43)
        rc = tr_npc_ai_style_043(sim, npc);
    else if (npc->ai_style == 44)
        rc = tr_npc_ai_style_044(sim, npc);
    else if (npc->ai_style == 45)
        rc = tr_npc_ai_style_045(sim, npc);
    else if (npc->ai_style == 46)
        rc = tr_npc_ai_style_046(sim, npc);
    else if (npc->ai_style == 48)
        rc = tr_npc_ai_style_048(sim, npc);
    else if (npc->ai_style == 47)
        rc = tr_npc_ai_style_047(sim, npc);
    else if (npc->ai_style == 49)
        rc = tr_npc_ai_style_049(sim, npc);
    else if (npc->ai_style == 50)
        rc = tr_npc_ai_style_050(sim, npc);
    else if (npc->ai_style == 54)
        rc = tr_npc_ai_style_054(sim, npc);
    else if (npc->ai_style == 55)
        rc = tr_npc_ai_style_055(sim, npc);
    else if (npc->ai_style == 51)
        rc = tr_npc_ai_style_051(sim, npc);
    else if (npc->ai_style == 52)
        rc = tr_npc_ai_style_052(sim, npc);
    else if (npc->ai_style == 53)
        rc = tr_npc_ai_style_053(sim, npc);
    else if (npc->ai_style == 56)
        rc = tr_npc_ai_style_056(sim, npc);
    else if (npc->ai_style == 57)
        rc = tr_npc_ai_style_057(sim, npc);
    else if (npc->ai_style == 58)
        rc = tr_npc_ai_style_058(sim, npc);
    else if (npc->ai_style == 60)
        rc = tr_npc_ai_style_060(sim, npc);
    else if (npc->ai_style == 61)
        rc = tr_npc_ai_style_061(sim, npc);
    else if (npc->ai_style == 59)
        rc = tr_npc_ai_style_059(sim, npc);
    else if (npc->ai_style == 62)
        rc = tr_npc_ai_style_062(sim, npc);
    else if (npc->ai_style == 63)
        rc = tr_npc_ai_style_063(sim, npc);
    else if (npc->ai_style == 64)
        rc = tr_npc_ai_style_064(sim, npc);
    else if (npc->ai_style == 65)
        rc = tr_npc_ai_style_065(sim, npc);
    else if (npc->ai_style == 66)
        rc = tr_npc_ai_style_066(sim, npc);
    else if (npc->ai_style == 67)
        rc = tr_npc_ai_style_067(sim, npc);
    else if (npc->ai_style == 68)
        rc = tr_npc_ai_style_068(sim, npc);
    else if (npc->ai_style == 70)
        rc = tr_npc_ai_style_070(sim, npc);
    else if (npc->ai_style == 69)
        rc = tr_npc_ai_style_069(sim, npc);
    else if (npc->ai_style == 71)
        rc = tr_npc_ai_style_071(sim, npc);
    else if (npc->ai_style == 72)
        rc = tr_npc_ai_style_072(sim, npc);
    else if (npc->ai_style == 73)
        rc = tr_npc_ai_style_073(sim, npc);
    else if (npc->ai_style == 74)
        rc = tr_npc_ai_style_074(sim, npc);
    else if (npc->ai_style == 75)
        rc = tr_npc_ai_style_075(sim, npc);
    else if (npc->ai_style == 76)
        rc = tr_npc_ai_style_076(sim, npc);
    else if (npc->ai_style == 78)
        rc = tr_npc_ai_style_078(sim, npc);
    else if (npc->ai_style == 77)
        rc = tr_npc_ai_style_077(sim, npc);
    else if (npc->ai_style == 79)
        rc = tr_npc_ai_style_079(sim, npc);
    else if (npc->ai_style == 80)
        rc = tr_npc_ai_style_080(sim, npc);
    else if (npc->ai_style == 82)
        rc = tr_npc_ai_style_082(sim, npc);
    else if (npc->ai_style == 83)
        rc = tr_npc_ai_style_083(sim, npc);
    else if (npc->ai_style == 84)
        rc = tr_npc_ai_style_084(sim, npc);
    else if (npc->ai_style == 81)
        rc = tr_npc_ai_style_081(sim, npc);
    else if (npc->ai_style == 85)
        rc = tr_npc_ai_style_085(sim, npc);
    else if (npc->ai_style == 86)
        rc = tr_npc_ai_style_086(sim, npc);
    else if (npc->ai_style == 87)
        rc = tr_npc_ai_style_087(sim, npc);
    else if (npc->ai_style == 88)
        rc = tr_npc_ai_style_088(sim, npc);
    else if (npc->ai_style == 89)
        rc = tr_npc_ai_style_089(sim, npc);
    else if (npc->ai_style == 90)
        rc = tr_npc_ai_style_090(sim, npc);
    else if (npc->ai_style == 91)
        rc = tr_npc_ai_style_091(sim, npc);
    else if (npc->ai_style == 92)
        rc = tr_npc_ai_style_092(sim, npc);
    else if (npc->ai_style == 93)
        rc = tr_npc_ai_style_093(sim, npc);
    else if (npc->ai_style == 94)
        rc = tr_npc_ai_style_094(sim, npc);
    else if (npc->ai_style == 95)
        rc = tr_npc_ai_style_095(sim, npc);
    else if (npc->ai_style == 96)
        rc = tr_npc_ai_style_096(sim, npc);
    else if (npc->ai_style == 97)
        rc = tr_npc_ai_style_097(sim, npc);
    else if (npc->ai_style == 99)
        rc = tr_npc_ai_style_099(sim, npc);
    else if (npc->ai_style == 100)
        rc = tr_npc_ai_style_100(sim, npc);
    else if (npc->ai_style == 101)
        rc = tr_npc_ai_style_101(sim, npc);
    else if (npc->ai_style == 102)
        rc = tr_npc_ai_style_102(sim, npc);
    else if (npc->ai_style == 103)
        rc = tr_npc_ai_style_103(sim, npc);
    else if (npc->ai_style == 104)
        rc = tr_npc_ai_style_104(sim, npc);
    else if (npc->ai_style == 105)
        rc = tr_npc_ai_style_105(sim, npc);
    else if (npc->ai_style == 106)
        rc = tr_npc_ai_style_106(sim, npc);
    else if (npc->ai_style == 107)
        rc = tr_npc_ai_style_107(sim, npc);
    else if (npc->ai_style == 108)
        rc = tr_npc_ai_style_108(sim, npc);
    else if (npc->ai_style == 109)
        rc = tr_npc_ai_style_109(sim, npc);
    else if (npc->ai_style == 110)
        rc = tr_npc_ai_style_110(sim, npc);
    else if (npc->ai_style == 111)
        rc = tr_npc_ai_style_111(sim, npc);
    else if (npc->ai_style == 112)
        rc = tr_npc_ai_style_112(sim, npc);
    else if (npc->ai_style == 113)
        rc = tr_npc_ai_style_113(sim, npc);
    else if (npc->ai_style == 114)
        rc = tr_npc_ai_style_114(sim, npc);
    else if (npc->ai_style == 115)
        rc = tr_npc_ai_style_115(sim, npc);
    else if (npc->ai_style == 116)
        rc = tr_npc_ai_style_116(sim, npc);
    else if (npc->ai_style == 117)
        rc = tr_npc_ai_style_117(sim, npc);
    else if (npc->ai_style == 118)
        rc = tr_npc_ai_style_118(sim, npc);
    else if (npc->ai_style == 119)
        rc = tr_npc_ai_style_119(sim, npc);
    else if (npc->ai_style == 121)
        rc = tr_npc_ai_style_121(sim, npc);
    else if (npc->ai_style == 120)
        rc = tr_npc_ai_style_120(sim, npc);
    else if (npc->ai_style == 122)
        rc = tr_npc_ai_style_122(sim, npc);
    else if (npc->ai_style == 123)
        rc = tr_npc_ai_style_123(sim, npc);
    else if (npc->ai_style == 125)
        rc = tr_npc_ai_style_125(sim, npc);
    else
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=%d NPC.cs 13050",
                                (int)npc->type, (int)npc->ai_style);
    if (rc != TR_TICK_OK) return rc;

    /* SubAI_HandleTemporaryCatchableNPCPlayerInvulnerability. NPC.cs 73883-73901. */
    if (npc->type >= 0 && npc->catchable_npc_temp_immunity_counter > 0) {
        int num_friendly;
        if (npc->release_owner != 255 || npc->spawned_from_statue)
            npc->catchable_npc_temp_immunity_counter = 0;
        num_friendly = npc->friendly ? 1 : 0;
        npc->catchable_npc_temp_immunity_counter--;
        if (npc->catchable_npc_temp_immunity_counter > 0)
            npc->friendly = 1;
        else
            npc->friendly = npc->catchable_npc_originally_friendly;
        if (num_friendly != (npc->friendly ? 1 : 0))
            npc->net_update = 1;
    }
    rc = tr_npc_extra_value_dust(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    for (i = 0; i < 256; i++) {
        if (npc->immune[i] > 0)
            npc->immune[i]--;
    }

    if (!npc->no_gravity && !npc->no_tile_collide) {
        int32_t tx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
        int32_t ty = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) / 16;
        /* Main.tile is never null in the packed checkpoint. */
        (void)tx;
        (void)ty;
    }
    if (!npc->no_gravity) {
        npc->velocity.y += gravity;
        if (npc->velocity.y > max_fall)
            npc->velocity.y = max_fall;
    }
    if ((double)npc->velocity.x < 0.005 && (double)npc->velocity.x > -0.005)
        npc->velocity.x = 0.0f;

    if (sim->world.net_mode != 1 && npc->type != 37
        && (npc->friendly
            || tr_npc_sets_takes_damage_from_hostiles_without_being_friendly(npc->type))) {
        /* NPC.cs 73842-73848. CheckDrowning is townNPC-only; CheckLifeRegen
         * and GetHurtByOtherNPCs still run. */
        if (npc->town_npc) {
            rc = tr_npc_check_drowning(sim, npc);
            if (rc != TR_TICK_OK) return rc;
        }
        rc = check_life_regen(npc);
        if (rc != TR_TICK_OK) return rc;
        rc = tr_npc_get_hurt_by_other_npcs(sim, npc, 0);
        if (rc != TR_TICK_OK) return rc;
    }
    if (sim->world.net_mode != 1
        && (sim->world.npc_npcs_found_for_check_active[210]
            || sim->world.npc_npcs_found_for_check_active[211])
        && !tr_npc_sets_hurting_bees(npc->type)) {
        rc = tr_npc_get_hurt_by_other_npcs(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    }

    if (!npc->no_tile_collide) {
        rc = tr_npc_update_collision(sim, npc, gravity);
        if (rc != TR_TICK_OK) return rc;
    } else {
        npc->old_position = npc->position;
        npc->old_direction = npc->direction;
        npc->position.x += npc->velocity.x;
        npc->position.y += npc->velocity.y;
    }

    rc = tr_npc_switch_tiles(sim, npc);
    if (rc != TR_TICK_OK) return rc;

    if (tr_npc_find_frame_owned(npc->type))
        rc = tr_npc_find_frame(sim, npc);
    else if (npc->ai_style == 0)
        rc = tr_npc_find_frame_style0(sim, npc);
    else if (npc->ai_style == 4)
        rc = tr_npc_find_frame_style4(sim, npc);
    else if (npc->ai_style == 7)
        rc = tr_npc_find_frame_style7(sim, npc);
    else if (npc->ai_style == 5)
        rc = tr_npc_find_frame_style5(sim, npc);
    else if (npc->ai_style == 6)
        rc = tr_npc_find_frame_style6(sim, npc);
    else if (npc->ai_style == 2)
        rc = tr_npc_find_frame_style2(sim, npc);
    else if (npc->ai_style == 3 && npc->type == 196)
        rc = tr_npc_find_frame_style42(sim, npc);
    else if (npc->ai_style == 3)
        rc = tr_npc_find_frame_style3(sim, npc);
    else if (npc->ai_style == 8)
        rc = tr_npc_find_frame_style8(sim, npc);
    else if (npc->ai_style == 9)
        rc = tr_npc_find_frame_style9(sim, npc);
    else if (npc->ai_style == 10)
        rc = tr_npc_find_frame_style10(sim, npc);
    else if (npc->ai_style == 11)
        rc = tr_npc_find_frame_style11(sim, npc);
    else if (npc->ai_style == 12)
        rc = tr_npc_find_frame_style12(sim, npc);
    else if (npc->ai_style == 13)
        rc = tr_npc_find_frame_style13(sim, npc);
    else if (npc->ai_style == 14)
        rc = tr_npc_find_frame_style14(sim, npc);
    else if (npc->ai_style == 15)
        rc = tr_npc_find_frame_style15(sim, npc);
    else if (npc->ai_style == 16)
        rc = tr_npc_find_frame_style16(sim, npc);
    else if (npc->ai_style == 17)
        rc = tr_npc_find_frame_style17(sim, npc);
    else if (npc->ai_style == 18)
        rc = tr_npc_find_frame_style18(sim, npc);
    else if (npc->ai_style == 19)
        rc = tr_npc_find_frame_style19(sim, npc);
    else if (npc->ai_style == 20)
        rc = tr_npc_find_frame_style20(sim, npc);
    else if (npc->ai_style == 21)
        rc = tr_npc_find_frame_style21(sim, npc);
    else if (npc->ai_style == 22)
        rc = tr_npc_find_frame_style22(sim, npc);
    else if (npc->ai_style == 23)
        rc = tr_npc_find_frame_style23(sim, npc);
    else if (npc->ai_style == 24)
        rc = tr_npc_find_frame_style24(sim, npc);
    else if (npc->ai_style == 25)
        rc = tr_npc_find_frame_style25(sim, npc);
    else if (npc->ai_style == 26)
        rc = tr_npc_find_frame_style26(sim, npc);
    else if (npc->ai_style == 30)
        rc = tr_npc_find_frame_style30(sim, npc);
    else if (npc->ai_style == 31)
        rc = tr_npc_find_frame_style31(sim, npc);
    else if (npc->ai_style == 32)
        rc = tr_npc_find_frame_style32(sim, npc);
    else if (npc->ai_style == 37)
        rc = tr_npc_find_frame_style37(sim, npc);
    else if (npc->ai_style == 33)
        rc = tr_npc_find_frame_style33(sim, npc);
    else if (npc->ai_style == 34)
        rc = tr_npc_find_frame_style34(sim, npc);
    else if (npc->ai_style == 36)
        rc = tr_npc_find_frame_style36(sim, npc);
    else if (npc->ai_style == 35)
        rc = tr_npc_find_frame_style35(sim, npc);
    else if (npc->ai_style == 28)
        rc = tr_npc_find_frame_style28(sim, npc);
    else if (npc->ai_style == 29)
        rc = tr_npc_find_frame_style29(sim, npc);
    else if (npc->ai_style == 27)
        rc = tr_npc_find_frame_style27(sim, npc);
    else if (npc->ai_style == 38)
        rc = tr_npc_find_frame_style38(sim, npc);
    else if (npc->ai_style == 39)
        rc = tr_npc_find_frame_style39(sim, npc);
    else if (npc->ai_style == 40)
        rc = tr_npc_find_frame_style40(sim, npc);
    else if (npc->ai_style == 41)
        rc = tr_npc_find_frame_style41(sim, npc);
    else if (npc->ai_style == 42)
        rc = tr_npc_find_frame_style42(sim, npc);
    else if (npc->ai_style == 43)
        rc = tr_npc_find_frame_style43(sim, npc);
    else if (npc->ai_style == 44)
        rc = tr_npc_find_frame_style44(sim, npc);
    else if (npc->ai_style == 45)
        rc = tr_npc_find_frame_style45(sim, npc);
    else if (npc->ai_style == 46)
        rc = tr_npc_find_frame_style46(sim, npc);
    else if (npc->ai_style == 48)
        rc = tr_npc_find_frame_style48(sim, npc);
    else if (npc->ai_style == 47)
        rc = tr_npc_find_frame_style47(sim, npc);
    else if (npc->ai_style == 49)
        rc = tr_npc_find_frame_style49(sim, npc);
    else if (npc->ai_style == 50)
        rc = tr_npc_find_frame_style50(sim, npc);
    else if (npc->ai_style == 54)
        rc = tr_npc_find_frame_style54(sim, npc);
    else if (npc->ai_style == 55)
        rc = tr_npc_find_frame_style55(sim, npc);
    else if (npc->ai_style == 51)
        rc = tr_npc_find_frame_style51(sim, npc);
    else if (npc->ai_style == 52)
        rc = tr_npc_find_frame_style52(sim, npc);
    else if (npc->ai_style == 53)
        rc = tr_npc_find_frame_style53(sim, npc);
    else if (npc->ai_style == 56)
        rc = tr_npc_find_frame_style56(sim, npc);
    else if (npc->ai_style == 57)
        rc = tr_npc_find_frame_style57(sim, npc);
    else if (npc->ai_style == 58)
        rc = tr_npc_find_frame_style58(sim, npc);
    else if (npc->ai_style == 60)
        rc = tr_npc_find_frame_style60(sim, npc);
    else if (npc->ai_style == 61)
        rc = tr_npc_find_frame_style61(sim, npc);
    else if (npc->ai_style == 59)
        rc = tr_npc_find_frame_style59(sim, npc);
    else if (npc->ai_style == 62)
        rc = tr_npc_find_frame_style62(sim, npc);
    else if (npc->ai_style == 63)
        rc = tr_npc_find_frame_style63(sim, npc);
    else if (npc->ai_style == 64)
        rc = tr_npc_find_frame_style64(sim, npc);
    else if (npc->ai_style == 65)
        rc = tr_npc_find_frame_style65(sim, npc);
    else if (npc->ai_style == 66)
        rc = tr_npc_find_frame_style66(sim, npc);
    else if (npc->ai_style == 67)
        rc = tr_npc_find_frame_style67(sim, npc);
    else if (npc->ai_style == 68)
        rc = tr_npc_find_frame_style68(sim, npc);
    else if (npc->ai_style == 70)
        rc = tr_npc_find_frame_style70(sim, npc);
    else if (npc->ai_style == 69)
        rc = tr_npc_find_frame_style69(sim, npc);
    else if (npc->ai_style == 71)
        rc = tr_npc_find_frame_style71(sim, npc);
    else if (npc->ai_style == 72)
        rc = tr_npc_find_frame_style72(sim, npc);
    else if (npc->ai_style == 73)
        rc = tr_npc_find_frame_style73(sim, npc);
    else if (npc->ai_style == 74)
        rc = tr_npc_find_frame_style74(sim, npc);
    else if (npc->ai_style == 75)
        rc = tr_npc_find_frame_style75(sim, npc);
    else if (npc->ai_style == 76)
        rc = tr_npc_find_frame_style76(sim, npc);
    else if (npc->ai_style == 78)
        rc = tr_npc_find_frame_style78(sim, npc);
    else if (npc->ai_style == 77)
        rc = tr_npc_find_frame_style77(sim, npc);
    else if (npc->ai_style == 79)
        rc = tr_npc_find_frame_style79(sim, npc);
    else if (npc->ai_style == 80)
        rc = tr_npc_find_frame_style80(sim, npc);
    else if (npc->ai_style == 82)
        rc = tr_npc_find_frame_style82(sim, npc);
    else if (npc->ai_style == 83)
        rc = tr_npc_find_frame_style83(sim, npc);
    else if (npc->ai_style == 84)
        rc = tr_npc_find_frame_style84(sim, npc);
    else if (npc->ai_style == 81)
        rc = tr_npc_find_frame_style81(sim, npc);
    else if (npc->ai_style == 85)
        rc = tr_npc_find_frame_style85(sim, npc);
    else if (npc->ai_style == 86)
        rc = tr_npc_find_frame_style86(sim, npc);
    else if (npc->ai_style == 87)
        rc = tr_npc_find_frame_style87(sim, npc);
    else if (npc->ai_style == 88)
        rc = tr_npc_find_frame_style88(sim, npc);
    else if (npc->ai_style == 89)
        rc = tr_npc_find_frame_style89(sim, npc);
    else if (npc->type == 479 && npc->ai_style == 90)
        rc = tr_npc_find_frame_style89(sim, npc);
    else if (npc->ai_style == 90)
        rc = tr_npc_find_frame_style90(sim, npc);
    else if (npc->ai_style == 91)
        rc = tr_npc_find_frame_style91(sim, npc);
    else if (npc->ai_style == 92)
        rc = tr_npc_find_frame_style92(sim, npc);
    else if (npc->ai_style == 93)
        rc = tr_npc_find_frame_style93(sim, npc);
    else if (npc->ai_style == 94)
        rc = tr_npc_find_frame_style94(sim, npc);
    else if (npc->ai_style == 95)
        rc = tr_npc_find_frame_style95(sim, npc);
    else if (npc->ai_style == 96)
        rc = tr_npc_find_frame_style96(sim, npc);
    else if (npc->ai_style == 97)
        rc = tr_npc_find_frame_style97(sim, npc);
    else if (npc->ai_style == 99)
        rc = tr_npc_find_frame_style99(sim, npc);
    else if (npc->ai_style == 100)
        rc = tr_npc_find_frame_style100(sim, npc);
    else if (npc->ai_style == 101)
        rc = tr_npc_find_frame_style101(sim, npc);
    else if (npc->ai_style == 102)
        rc = tr_npc_find_frame_style102(sim, npc);
    else if (npc->ai_style == 103)
        rc = tr_npc_find_frame_style103(sim, npc);
    else if (npc->ai_style == 104)
        rc = tr_npc_find_frame_style104(sim, npc);
    else if (npc->ai_style == 105)
        rc = tr_npc_find_frame_style105(sim, npc);
    else if (npc->ai_style == 106)
        rc = tr_npc_find_frame_style106(sim, npc);
    else if (npc->ai_style == 107)
        rc = tr_npc_find_frame_style107(sim, npc);
    else if (npc->ai_style == 108)
        rc = tr_npc_find_frame_style108(sim, npc);
    else if (npc->ai_style == 109)
        rc = tr_npc_find_frame_style109(sim, npc);
    else if (npc->ai_style == 110)
        rc = tr_npc_find_frame_style110(sim, npc);
    else if (npc->ai_style == 111)
        rc = tr_npc_find_frame_style111(sim, npc);
    else if (npc->ai_style == 112)
        rc = tr_npc_find_frame_style112(sim, npc);
    else if (npc->ai_style == 113)
        rc = tr_npc_find_frame_style113(sim, npc);
    else if (npc->ai_style == 114)
        rc = tr_npc_find_frame_style114(sim, npc);
    else if (npc->ai_style == 115)
        rc = tr_npc_find_frame_style115(sim, npc);
    else if (npc->ai_style == 116)
        rc = tr_npc_find_frame_style116(sim, npc);
    else if (npc->ai_style == 117)
        rc = tr_npc_find_frame_style117(sim, npc);
    else if (npc->ai_style == 118)
        rc = tr_npc_find_frame_style118(sim, npc);
    else if (npc->ai_style == 119)
        rc = tr_npc_find_frame_style119(sim, npc);
    else if (npc->ai_style == 121)
        rc = tr_npc_find_frame_style121(sim, npc);
    else if (npc->ai_style == 120)
        rc = tr_npc_find_frame_style120(sim, npc);
    else if (npc->ai_style == 122)
        rc = tr_npc_find_frame_style122(sim, npc);
    else if (npc->ai_style == 123)
        rc = tr_npc_find_frame_style123(sim, npc);
    else if (npc->ai_style == 125)
        rc = tr_npc_find_frame_style125(sim, npc);
    else
        rc = tr_npc_find_frame_style1(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    /* UpdateNPC_UpdateTrails. NPC.cs 74022-74108. Writes oldPos/oldRot
     * (simulation). TrailingMode < 0 is a no-op. */
    rc = update_trails(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    /* UpdateNetworkCode: netMode != 2 returns after inactive netUpdate. NPC.cs 73912. */
    if (!npc->active)
        npc->net_update = 1;
    rc = tr_npc_check_active(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    npc->net_update = 0;
    npc->just_hit = 0;
    (void)slot;
    return TR_TICK_OK;
}

int tr_tick_phase_npc(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_npc_t *npc;
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "npc phase has no sim");
    if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "npc slot %d", slot);
    if (slot >= sim->npc_count)
        return TR_TICK_OK;
    npc = &sim->npcs[slot];
    npc->who_am_i = slot;
    if (!npc->active)
        return TR_TICK_OK;
    if (tr_npc_style0_supported_type(npc->type) && npc->ai_style == 0)
        return update_inner(sim, npc, slot);
    if (tr_npc_style1_supported_type(npc->type) && npc->ai_style == 1)
        return update_inner(sim, npc, slot);
    if (tr_npc_style2_supported_type(npc->type) && npc->ai_style == 2)
        return update_inner(sim, npc, slot);
    if (tr_npc_style3_supported_type(npc->type) && npc->ai_style == 3)
        return update_inner(sim, npc, slot);
    if (tr_npc_style4_supported_type(npc->type) && npc->ai_style == 4)
        return update_inner(sim, npc, slot);
    if (tr_npc_style5_supported_type(npc->type) && npc->ai_style == 5)
        return update_inner(sim, npc, slot);
    if (tr_npc_style6_supported_type(npc->type) && npc->ai_style == 6)
        return update_inner(sim, npc, slot);
    if (tr_npc_style7_supported_type(npc->type) && npc->ai_style == 7)
        return update_inner(sim, npc, slot);
    if (tr_npc_town_attack_supported_type(npc->type) && npc->ai_style == 7)
        return update_inner(sim, npc, slot);
    if (npc->type == 22 && npc->ai_style == 7)
        return update_inner(sim, npc, slot);
    if (npc->type == 633 && npc->ai_style == 7)
        return update_inner(sim, npc, slot);
    if (tr_npc_shell_supported_type(npc->type))
        return update_inner(sim, npc, slot);
    if (tr_npc_style8_supported_type(npc->type) && npc->ai_style == 8)
        return update_inner(sim, npc, slot);
    if (tr_npc_style9_supported_type(npc->type) && npc->ai_style == 9)
        return update_inner(sim, npc, slot);
    if (tr_npc_style10_supported_type(npc->type) && npc->ai_style == 10)
        return update_inner(sim, npc, slot);
    if (tr_npc_style11_supported_type(npc->type) && npc->ai_style == 11)
        return update_inner(sim, npc, slot);
    if (tr_npc_style12_supported_type(npc->type) && npc->ai_style == 12)
        return update_inner(sim, npc, slot);
    if (tr_npc_style13_supported_type(npc->type) && npc->ai_style == 13)
        return update_inner(sim, npc, slot);
    if (tr_npc_style14_supported_type(npc->type) && npc->ai_style == 14)
        return update_inner(sim, npc, slot);
    if (tr_npc_style15_supported_type(npc->type) && npc->ai_style == 15)
        return update_inner(sim, npc, slot);
    if (tr_npc_style16_supported_type(npc->type) && npc->ai_style == 16)
        return update_inner(sim, npc, slot);
    if (tr_npc_style17_supported_type(npc->type) && npc->ai_style == 17)
        return update_inner(sim, npc, slot);
    if (tr_npc_style18_supported_type(npc->type) && npc->ai_style == 18)
        return update_inner(sim, npc, slot);
    if (tr_npc_style19_supported_type(npc->type) && npc->ai_style == 19)
        return update_inner(sim, npc, slot);
    if (tr_npc_style20_supported_type(npc->type) && npc->ai_style == 20)
        return update_inner(sim, npc, slot);
    if (tr_npc_style21_supported_type(npc->type) && npc->ai_style == 21)
        return update_inner(sim, npc, slot);
    if (tr_npc_style22_supported_type(npc->type) && npc->ai_style == 22)
        return update_inner(sim, npc, slot);
    if (tr_npc_style23_supported_type(npc->type) && npc->ai_style == 23)
        return update_inner(sim, npc, slot);
    if (tr_npc_style24_supported_type(npc->type) && npc->ai_style == 24)
        return update_inner(sim, npc, slot);
    if (tr_npc_style25_supported_type(npc->type) && npc->ai_style == 25)
        return update_inner(sim, npc, slot);
    if (tr_npc_style26_supported_type(npc->type) && npc->ai_style == 26)
        return update_inner(sim, npc, slot);
    if (tr_npc_style30_supported_type(npc->type) && npc->ai_style == 30)
        return update_inner(sim, npc, slot);
    if (tr_npc_style31_supported_type(npc->type) && npc->ai_style == 31)
        return update_inner(sim, npc, slot);
    if (tr_npc_style32_supported_type(npc->type) && npc->ai_style == 32)
        return update_inner(sim, npc, slot);
    if (tr_npc_style37_supported_type(npc->type) && npc->ai_style == 37)
        return update_inner(sim, npc, slot);
    if (tr_npc_style33_supported_type(npc->type) && npc->ai_style == 33)
        return update_inner(sim, npc, slot);
    if (tr_npc_style34_supported_type(npc->type) && npc->ai_style == 34)
        return update_inner(sim, npc, slot);
    if (tr_npc_style36_supported_type(npc->type) && npc->ai_style == 36)
        return update_inner(sim, npc, slot);
    if (tr_npc_style35_supported_type(npc->type) && npc->ai_style == 35)
        return update_inner(sim, npc, slot);
    if (tr_npc_style28_supported_type(npc->type) && npc->ai_style == 28)
        return update_inner(sim, npc, slot);
    if (tr_npc_style29_supported_type(npc->type) && npc->ai_style == 29)
        return update_inner(sim, npc, slot);
    if (tr_npc_style27_supported_type(npc->type) && npc->ai_style == 27)
        return update_inner(sim, npc, slot);
    if (tr_npc_style38_supported_type(npc->type) && npc->ai_style == 38)
        return update_inner(sim, npc, slot);
    if (tr_npc_style39_supported_type(npc->type) && npc->ai_style == 39)
        return update_inner(sim, npc, slot);
    if (tr_npc_style40_supported_type(npc->type) && npc->ai_style == 40)
        return update_inner(sim, npc, slot);
    if (tr_npc_style41_supported_type(npc->type) && npc->ai_style == 41)
        return update_inner(sim, npc, slot);
    if (tr_npc_style42_supported_type(npc->type) && npc->ai_style == 42)
        return update_inner(sim, npc, slot);
    if (tr_npc_style43_supported_type(npc->type) && npc->ai_style == 43)
        return update_inner(sim, npc, slot);
    if (tr_npc_style44_supported_type(npc->type) && npc->ai_style == 44)
        return update_inner(sim, npc, slot);
    if (tr_npc_style45_supported_type(npc->type) && npc->ai_style == 45)
        return update_inner(sim, npc, slot);
    if (tr_npc_style46_supported_type(npc->type) && npc->ai_style == 46)
        return update_inner(sim, npc, slot);
    if (tr_npc_style48_supported_type(npc->type) && npc->ai_style == 48)
        return update_inner(sim, npc, slot);
    if (tr_npc_style47_supported_type(npc->type) && npc->ai_style == 47)
        return update_inner(sim, npc, slot);
    if (tr_npc_style49_supported_type(npc->type) && npc->ai_style == 49)
        return update_inner(sim, npc, slot);
    if (tr_npc_style50_supported_type(npc->type) && npc->ai_style == 50)
        return update_inner(sim, npc, slot);
    if (tr_npc_style54_supported_type(npc->type) && npc->ai_style == 54)
        return update_inner(sim, npc, slot);
    if (tr_npc_style55_supported_type(npc->type) && npc->ai_style == 55)
        return update_inner(sim, npc, slot);
    if (tr_npc_style51_supported_type(npc->type) && npc->ai_style == 51)
        return update_inner(sim, npc, slot);
    if (tr_npc_style52_supported_type(npc->type) && npc->ai_style == 52)
        return update_inner(sim, npc, slot);
    if (tr_npc_style53_supported_type(npc->type) && npc->ai_style == 53)
        return update_inner(sim, npc, slot);
    if (tr_npc_style56_supported_type(npc->type) && npc->ai_style == 56)
        return update_inner(sim, npc, slot);
    if (tr_npc_style57_supported_type(npc->type) && npc->ai_style == 57)
        return update_inner(sim, npc, slot);
    if (tr_npc_style58_supported_type(npc->type) && npc->ai_style == 58)
        return update_inner(sim, npc, slot);
    if (tr_npc_style60_supported_type(npc->type) && npc->ai_style == 60)
        return update_inner(sim, npc, slot);
    if (tr_npc_style61_supported_type(npc->type) && npc->ai_style == 61)
        return update_inner(sim, npc, slot);
    if (tr_npc_style59_supported_type(npc->type) && npc->ai_style == 59)
        return update_inner(sim, npc, slot);
    if (tr_npc_style62_supported_type(npc->type) && npc->ai_style == 62)
        return update_inner(sim, npc, slot);
    if (tr_npc_style63_supported_type(npc->type) && npc->ai_style == 63)
        return update_inner(sim, npc, slot);
    if (tr_npc_style64_supported_type(npc->type) && npc->ai_style == 64)
        return update_inner(sim, npc, slot);
    if (tr_npc_style65_supported_type(npc->type) && npc->ai_style == 65)
        return update_inner(sim, npc, slot);
    if (tr_npc_style66_supported_type(npc->type) && npc->ai_style == 66)
        return update_inner(sim, npc, slot);
    if (tr_npc_style67_supported_type(npc->type) && npc->ai_style == 67)
        return update_inner(sim, npc, slot);
    if (tr_npc_style68_supported_type(npc->type) && npc->ai_style == 68)
        return update_inner(sim, npc, slot);
    if (tr_npc_style70_supported_type(npc->type) && npc->ai_style == 70)
        return update_inner(sim, npc, slot);
    if (tr_npc_style69_supported_type(npc->type) && npc->ai_style == 69)
        return update_inner(sim, npc, slot);
    if (tr_npc_style71_supported_type(npc->type) && npc->ai_style == 71)
        return update_inner(sim, npc, slot);
    if (tr_npc_style72_supported_type(npc->type) && npc->ai_style == 72)
        return update_inner(sim, npc, slot);
    if (tr_npc_style73_supported_type(npc->type) && npc->ai_style == 73)
        return update_inner(sim, npc, slot);
    if (tr_npc_style74_supported_type(npc->type) && npc->ai_style == 74)
        return update_inner(sim, npc, slot);
    if (tr_npc_style75_supported_type(npc->type) && npc->ai_style == 75)
        return update_inner(sim, npc, slot);
    if (tr_npc_style76_supported_type(npc->type) && npc->ai_style == 76)
        return update_inner(sim, npc, slot);
    if (tr_npc_style78_supported_type(npc->type) && npc->ai_style == 78)
        return update_inner(sim, npc, slot);
    if (tr_npc_style77_supported_type(npc->type) && npc->ai_style == 77)
        return update_inner(sim, npc, slot);
    if (tr_npc_style79_supported_type(npc->type) && npc->ai_style == 79)
        return update_inner(sim, npc, slot);
    if (tr_npc_style80_supported_type(npc->type) && npc->ai_style == 80)
        return update_inner(sim, npc, slot);
    if (tr_npc_style82_supported_type(npc->type) && npc->ai_style == 82)
        return update_inner(sim, npc, slot);
    if (tr_npc_style83_supported_type(npc->type) && npc->ai_style == 83)
        return update_inner(sim, npc, slot);
    if (tr_npc_style84_supported_type(npc->type) && npc->ai_style == 84)
        return update_inner(sim, npc, slot);
    if (tr_npc_style81_supported_type(npc->type) && npc->ai_style == 81)
        return update_inner(sim, npc, slot);
    if (tr_npc_style85_supported_type(npc->type) && npc->ai_style == 85)
        return update_inner(sim, npc, slot);
    if (tr_npc_style86_supported_type(npc->type) && npc->ai_style == 86)
        return update_inner(sim, npc, slot);
    if (tr_npc_style87_supported_type(npc->type) && npc->ai_style == 87)
        return update_inner(sim, npc, slot);
    if (tr_npc_style88_supported_type(npc->type) && npc->ai_style == 88)
        return update_inner(sim, npc, slot);
    if (tr_npc_style89_supported_type(npc->type) && npc->ai_style == 89)
        return update_inner(sim, npc, slot);
    if (tr_npc_style90_supported_type(npc->type) && npc->ai_style == 90)
        return update_inner(sim, npc, slot);
    if (tr_npc_style91_supported_type(npc->type) && npc->ai_style == 91)
        return update_inner(sim, npc, slot);
    if (tr_npc_style92_supported_type(npc->type) && npc->ai_style == 92)
        return update_inner(sim, npc, slot);
    if (tr_npc_style93_supported_type(npc->type) && npc->ai_style == 93)
        return update_inner(sim, npc, slot);
    if (tr_npc_style94_supported_type(npc->type) && npc->ai_style == 94)
        return update_inner(sim, npc, slot);
    if (tr_npc_style95_supported_type(npc->type) && npc->ai_style == 95)
        return update_inner(sim, npc, slot);
    if (tr_npc_style96_supported_type(npc->type) && npc->ai_style == 96)
        return update_inner(sim, npc, slot);
    if (tr_npc_style97_supported_type(npc->type) && npc->ai_style == 97)
        return update_inner(sim, npc, slot);
    if (tr_npc_style99_supported_type(npc->type) && npc->ai_style == 99)
        return update_inner(sim, npc, slot);
    if (tr_npc_style100_supported_type(npc->type) && npc->ai_style == 100)
        return update_inner(sim, npc, slot);
    if (tr_npc_style101_supported_type(npc->type) && npc->ai_style == 101)
        return update_inner(sim, npc, slot);
    if (tr_npc_style102_supported_type(npc->type) && npc->ai_style == 102)
        return update_inner(sim, npc, slot);
    if (tr_npc_style103_supported_type(npc->type) && npc->ai_style == 103)
        return update_inner(sim, npc, slot);
    if (tr_npc_style104_supported_type(npc->type) && npc->ai_style == 104)
        return update_inner(sim, npc, slot);
    if (tr_npc_style105_supported_type(npc->type) && npc->ai_style == 105)
        return update_inner(sim, npc, slot);
    if (tr_npc_style106_supported_type(npc->type) && npc->ai_style == 106)
        return update_inner(sim, npc, slot);
    if (tr_npc_style107_supported_type(npc->type) && npc->ai_style == 107)
        return update_inner(sim, npc, slot);
    if (tr_npc_style108_supported_type(npc->type) && npc->ai_style == 108)
        return update_inner(sim, npc, slot);
    if (tr_npc_style109_supported_type(npc->type) && npc->ai_style == 109)
        return update_inner(sim, npc, slot);
    if (tr_npc_style110_supported_type(npc->type) && npc->ai_style == 110)
        return update_inner(sim, npc, slot);
    if (tr_npc_style111_supported_type(npc->type) && npc->ai_style == 111)
        return update_inner(sim, npc, slot);
    if (tr_npc_style112_supported_type(npc->type) && npc->ai_style == 112)
        return update_inner(sim, npc, slot);
    if (tr_npc_style113_supported_type(npc->type) && npc->ai_style == 113)
        return update_inner(sim, npc, slot);
    if (tr_npc_style114_supported_type(npc->type) && npc->ai_style == 114)
        return update_inner(sim, npc, slot);
    if (tr_npc_style115_supported_type(npc->type) && npc->ai_style == 115)
        return update_inner(sim, npc, slot);
    if (tr_npc_style116_supported_type(npc->type) && npc->ai_style == 116)
        return update_inner(sim, npc, slot);
    if (tr_npc_style117_supported_type(npc->type) && npc->ai_style == 117)
        return update_inner(sim, npc, slot);
    if (tr_npc_style118_supported_type(npc->type) && npc->ai_style == 118)
        return update_inner(sim, npc, slot);
    if (tr_npc_style119_supported_type(npc->type) && npc->ai_style == 119)
        return update_inner(sim, npc, slot);
    if (tr_npc_style121_supported_type(npc->type) && npc->ai_style == 121)
        return update_inner(sim, npc, slot);
    if (tr_npc_style120_supported_type(npc->type) && npc->ai_style == 120)
        return update_inner(sim, npc, slot);
    if (tr_npc_style122_supported_type(npc->type) && npc->ai_style == 122)
        return update_inner(sim, npc, slot);
    if (tr_npc_style123_supported_type(npc->type) && npc->ai_style == 123)
        return update_inner(sim, npc, slot);
    if (tr_npc_style125_supported_type(npc->type) && npc->ai_style == 125)
        return update_inner(sim, npc, slot);
    if (npc->type == 22 && npc->ai_style == 7)
        return update_inner(sim, npc, slot);
    /* SpawnNPC can place NPC.cavernMonsterType when that table is all 0
     * (NPC.cs 64432): NewNPC(0) makes an active type-0 NPC with life 0,
     * which UpdateNPC_Inner deactivates before AI (NPC.cs 73761-73766). */
    if (npc->type == 0 && npc->life <= 0)
        return update_inner(sim, npc, slot);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED npc type=%d aiStyle=%d NPC.cs 13050",
                            (int)npc->type, (int)npc->ai_style);
}
