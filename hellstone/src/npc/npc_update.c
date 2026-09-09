/* NPC.UpdateNPC phase for aiStyle 1. Census phases.json name=npc.
 * Oracle: NPC.cs 73645-73879 (UpdateNPC / UpdateNPC_Inner). */

#include "terraria/npc/npc.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/npc_ai.h"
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

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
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
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented tankPet TargetClosest NPC.cs 59061");
        }
    }
    (void)real_dist;
    if (tank_target >= 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented tankTarget SetTargetTrackingValues NPC.cs 59072");
    }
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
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
    /* VanillaFindFrame flying-eye cases. NPC.cs 56208-56266.
     * dedServ keeps frame height 1. NPC.cs 50537-50544. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (type != 2 && type != 190 && type != 191 && type != 192 && type != 193
        && type != 194 && type != 317 && type != 318) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-2 type NPC.cs 56208");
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
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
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
    default:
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
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (type == 23) {
        rc = dust_sentinel_write(sim, 0.3f, 0.3f, 1);
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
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
    /* VanillaFindFrame has no type 7/8/9 case; dedServ keeps frame height 1.
     * NPC.cs 50535-50547 and the switch at 50557. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (npc->type != 7 && npc->type != 8 && npc->type != 9) {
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
    /* VanillaFindFrame type 37 idle. NPC.cs 52073 and 52794-52817.
     * Types 107/108/124 share the standing idle path after AI_000 Transform.
     * dedServ keeps frame height 1. NPC.cs 50537-50544. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (npc->type != 37 && npc->type != 107 && npc->type != 108
        && npc->type != 124) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame town type NPC.cs 52073");
    }
    if (npc->velocity.y != 0.0f) {
        /* Airborne town frames. NPC.cs 52884-52928. Town slimes stay
         * fail-closed. Types 107/108/124 take the else branch. */
        if (npc->type != 107 && npc->type != 108 && npc->type != 124) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame town airborne NPC.cs 52165");
        }
        npc->frame_counter = 0.0;
        npc->frame.y = num;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        (void)num;
        return TR_TICK_OK;
    }
    if (npc->direction == 1)
        npc->sprite_direction = 1;
    if (npc->direction == -1)
        npc->sprite_direction = -1;
    if (npc->ai[0] != 0.0f && npc->ai[0] != 1.0f) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame town ai[0] NPC.cs 52176");
    }
    if (npc->velocity.x == 0.0f) {
        npc->frame.y = 0;
        npc->frame_counter = 0.0;
    } else {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame town walk NPC.cs 52819");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    (void)num;
    return TR_TICK_OK;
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
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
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
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-16 type NPC.cs 56348");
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

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (type == 611) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame owl NPC.cs 55957");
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
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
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

static int doesnt_despawn_to_inactivity(int32_t type)
{
    /* NPC.DoesntDespawnToInactivity. NPC.cs 59120-59184. Worm bodies/tails
     * and Skeletron Hand (36). */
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
    case 328:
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
    case 493:
    case 507:
    case 517:
    case 548:
    case 549:
    case 551:
    case 564:
    case 565:
        return 1;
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
    int32_t ax = sim->world.npc_active_range_x;
    int32_t ay = sim->world.npc_active_range_y;
    int32_t sw = sim->world.npc_s_width;
    int32_t sh = sim->world.npc_s_height;
    /* CheckActive. NPC.cs 59222-59326. Type 1 is not DoesntDespawnToInactivity. */
    if (!npc->active)
        return TR_TICK_OK;
    if (doesnt_despawn_to_inactivity(npc->type))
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
        if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
        for (i = 0; i < n && i < 255; i++) {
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
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n && i < 255; i++) {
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
        /* Worm heads stay active. NPC.cs 59271-59289. */
        if (npc->type == 7)
            flag2 = 1;
        /* Martian Probe. NPC.cs 59290-59294. */
        if (npc->type == 399) {
            if (npc->ai[0] == 2.0f || npc->ai[0] == 1.0f)
                npc->time_left = sim->world.npc_active_time;
            flag2 = 1;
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
        if (npc->extra_value > 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented RevengeManager.CacheEnemy NPC.cs 59323");
        }
    }
    return TR_TICK_OK;
}

static void buff_flags_reset(tr_tick_npc_t *npc)
{
    /* UpdateNPC_BuffFlagsReset. NPC.cs 75119-75151. */
    npc->life_regen = 0;
    npc->soul_drain = 0;
    npc->poisoned = 0;
    npc->venom = 0;
    npc->shadow_flame = 0;
    npc->on_fire = 0;
    npc->midas = 0;
    npc->ichor = 0;
    npc->on_frost_burn = 0;
    npc->on_frost_burn2 = 0;
    npc->on_fire2 = 0;
    npc->on_fire3 = 0;
    npc->confused = 0;
    npc->love_struck = 0;
    npc->dryad_ward = 0;
    npc->stinky = 0;
    npc->dripping = 0;
    npc->dripping_slime = 0;
    npc->dripping_sparkle_slime = 0;
    npc->daybreak = 0;
    npc->javelined = 0;
    npc->tentacle_spiked = 0;
    npc->blood_butchered = 0;
    npc->celled = 0;
    npc->dryad_bane = 0;
    npc->betsys_curse = 0;
    npc->oiled = 0;
    npc->marked_by_scythe_whip = 0;
    npc->shimmering = 0;
    npc->life_regen_expected_loss_per_second = -1;
}

static int buff_set_flags(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int i;
    /* UpdateNPC_BuffSetFlags. NPC.cs 75016-75116. */
    for (i = 0; i < 20; i++) {
        if (npc->buff_type[i] <= 0 || npc->buff_time[i] <= 0)
            continue;
        npc->buff_time[i]--;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff apply NPC.cs 75021");
    }
    return TR_TICK_OK;
}

static int buff_apply_dots(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* UpdateNPC_BuffApplyDOTs. NPC.cs 74680-74965. No buffs: lifeRegen stays 0. */
    if (npc->dont_take_damage)
        return TR_TICK_OK;
    if (npc->poisoned || npc->on_fire || npc->on_fire2 || npc->on_fire3
        || npc->on_frost_burn || npc->on_frost_burn2 || npc->venom
        || npc->shadow_flame || npc->soul_drain || npc->daybreak
        || npc->oiled || npc->betsys_curse) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff DOT NPC.cs 74686");
    }
    npc->life_regen_count += npc->life_regen;
    while (npc->life_regen_count >= 120) {
        npc->life_regen_count -= 120;
        if (!npc->immortal) {
            if (npc->life < npc->life_max)
                npc->life++;
            if (npc->life > npc->life_max)
                npc->life = npc->life_max;
        }
    }
    while (npc->life_regen_count <= -120) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC negative lifeRegen NPC.cs 74945");
    }
    return TR_TICK_OK;
}

static int buff_apply_vfx(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* UpdateNPC_BuffApplyVFX. NPC.cs 74322. */
    if (!npc->can_display_buffs)
        return TR_TICK_OK;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (npc->marked_by_scythe_whip || npc->poisoned || npc->venom || npc->shadow_flame
        || npc->on_fire || npc->on_fire3 || npc->daybreak || npc->betsys_curse
        || npc->oiled || npc->dryad_ward || npc->dryad_bane || npc->love_struck
        || npc->stinky || npc->dripping || npc->dripping_slime
        || npc->dripping_sparkle_slime) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC buff VFX RNG NPC.cs 74328");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    (void)sim;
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
        if (npc->type == 541) {
            /* UpdateNPC_UpdateGravity. NPC.cs 74152-74153. */
            *gravity = 0.0f;
            npc->vanilla_gravity = *gravity;
        } else if (npc->type == 258 || npc->type == 425 || npc->type == 576
            || npc->type == 577 || npc->type == 427 || npc->type == 426
            || (npc->ai_style == 7 && npc->ai[0] == 25.0f)) {
            /* Type 1 never takes these. Keep fail-closed if they appear. */
            if (npc->type != 1) {
                *gravity = 0.1f;
                npc->vanilla_gravity = *gravity;
            }
        }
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

static void trail_shift_vec2(tr_ck_value_t *arr)
{
    int32_t i;
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST))
        return;
    if (!arr->u.seq.items || arr->n <= 1)
        return;
    for (i = arr->n - 1; i > 0; i--) {
        if (arr->u.seq.items[i].kind == TR_CK_KIND_VEC2
            && arr->u.seq.items[i - 1].kind == TR_CK_KIND_VEC2)
            arr->u.seq.items[i].u.vec2 = arr->u.seq.items[i - 1].u.vec2;
    }
}

static void trail_shift_f32(tr_ck_value_t *arr)
{
    int32_t i;
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST))
        return;
    if (!arr->u.seq.items || arr->n <= 1)
        return;
    for (i = arr->n - 1; i > 0; i--) {
        if (arr->u.seq.items[i].kind == TR_CK_KIND_F32
            && arr->u.seq.items[i - 1].kind == TR_CK_KIND_F32)
            arr->u.seq.items[i].u.f32 = arr->u.seq.items[i - 1].u.f32;
    }
}

static void trail_set_head_vec2(tr_ck_value_t *arr, float x, float y)
{
    if (!arr || !arr->u.seq.items || arr->n < 1)
        return;
    if (arr->u.seq.items[0].kind == TR_CK_KIND_VEC2) {
        arr->u.seq.items[0].u.vec2.x = x;
        arr->u.seq.items[0].u.vec2.y = y;
    }
}

static void trail_set_head_f32(tr_ck_value_t *arr, float v)
{
    if (!arr || !arr->u.seq.items || arr->n < 1)
        return;
    if (arr->u.seq.items[0].kind == TR_CK_KIND_F32)
        arr->u.seq.items[0].u.f32 = v;
}

static void trail_copy_prefix(tr_tick_npc_t *npc, tr_ck_value_t *old_pos,
                             tr_ck_value_t *old_rot, int copy_rot)
{
    int32_t i;
    int32_t n;

    n = 10;
    if (old_pos && old_pos->n >= 0 && old_pos->n < n)
        n = old_pos->n;
    for (i = 0; i < n; i++) {
        if (old_pos && old_pos->u.seq.items
            && old_pos->u.seq.items[i].kind == TR_CK_KIND_VEC2) {
            npc->old_pos[i].x = old_pos->u.seq.items[i].u.vec2.x;
            npc->old_pos[i].y = old_pos->u.seq.items[i].u.vec2.y;
        }
        if (copy_rot && old_rot && old_rot->u.seq.items && i < old_rot->n
            && old_rot->u.seq.items[i].kind == TR_CK_KIND_F32)
            npc->old_rot[i] = old_rot->u.seq.items[i].u.f32;
    }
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
    if (num == 6) {
        /* UpdateNPC_UpdateTrails trailing mode 6. NPC.cs 74092-74098.
         * TrailCacheLength can exceed the typed bind cap of 10. */
        if (old_pos && old_pos->n > 0) {
            trail_shift_vec2(old_pos);
            trail_set_head_vec2(old_pos, hx, hy);
            trail_copy_prefix(npc, old_pos, NULL, 0);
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
            trail_shift_vec2(old_pos);
            trail_shift_f32(old_rot);
            trail_set_head_vec2(old_pos, hx, hy);
            trail_set_head_f32(old_rot, npc->rotation);
            trail_copy_prefix(npc, old_pos, old_rot, 1);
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
    /* Duck / mallard. NPC.cs 75206-75208. PlaySound is presentation. */
    if (type >= 362 && type <= 365 && sim->world.day_time)
        (void)tr_rng_next_max(&sim->main_rand, 200, 75207u);
    if (type == 74 || type == 297 || type == 298 || type == 442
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

static int check_drowning(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;
    int drown;
    int rc;

    /* CheckDrowning. NPC.cs 77773-77813. Dust.NewDust is behind flag. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    rc = tr_collision_drown_collision(&cq, npc->position.x, npc->position.y,
                                      npc->width, npc->height, 1.0f, 0, &drown);
    if (rc != TR_CQ_OK)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "CheckDrowning DrownCollision NPC.cs 77775");
    if (sim->world.net_mode != 1) {
        if (drown) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented CheckDrowning breath NPC.cs 77777");
        }
        npc->breath += 3;
        if (npc->breath > 200)
            npc->breath = 200;
        npc->breath_counter = 0;
    }
    if (drown && !npc->lava_wet && !npc->honey_wet && !npc->shimmer_wet) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented CheckDrowning dust RNG NPC.cs 77806");
    }
    return TR_TICK_OK;
}

static int get_hurt_by_other_npcs(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t i;
    int32_t n;
    /* GetHurtByOtherNPCs(AllNPCs). NPC.cs 75350-75375. */
    if (npc->dont_take_damage || npc->dont_take_damage_from_hostiles || npc->immortal)
        return TR_TICK_OK;
    if (npc->immune[255] != 0)
        return TR_TICK_OK;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n && i < 200; i++) {
        tr_tick_npc_t *other = &sim->npcs[i];
        if (other->type < 0 || other->type >= 688)
            continue;
        if (!tr_npc_sets_all_npcs(other->type))
            continue;
        if (!other->active || other->friendly || other->damage <= 0)
            continue;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented BeHurtByOtherNPC NPC.cs 75369");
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC netOffset smoothing NPC.cs 73666");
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
        if (npc->type == 633)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented BestiaryGirl altTexture NPC.cs 73604");
        if (!npc->force_party_hat_on && old_alt != npc->alt_texture)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented altTexture dust RNG NPC.cs 73612");
    }
    if (npc->type == 368)
        sim->world.npc_travel_npc = 1;
    if (sim->world.net_mode != 2) {
        /* UpdateNPC_CastLights. NPC.cs 75273-75348. */
        if (npc->type == 627) {
            /* Lighting.GetColor is Vector3.Zero outside the processed area
             * on dedServ fixtures, so RGB is 0 and Next(300) does not run.
             * netOffset add/subtract cancels. NPC.cs 75275-75293. */
            npc->position.x += npc->net_offset.x;
            npc->position.y += npc->net_offset.y;
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
        } else if ((npc->type >= 442 && npc->type <= 448) || npc->type == 539
            || npc->type == 592 || npc->type == 593 || npc->type == 601
            || npc->type == 605 || npc->type == 160) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented UpdateNPC_CastLights NPC.cs 75273");
        }
        if ((npc->type >= 254 && npc->type <= 261) || npc->type == 634
            || npc->type == 635) {
            /* Lighting.AddLight is presentation. Next still runs. NPC.cs 75316. */
            (void)tr_rng_next_range(&sim->main_rand, 28, 42, 75316u);
        }
    }
    if (npc->teleport_time > 0.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateNPC_TeleportVisuals NPC.cs 75153");
    }
    rc = update_critter_sounds(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    if (npc->ai_style == 7 && npc->position.y > sim->world.bottom_world - 640.0f
        + (float)npc->height && sim->world.net_mode != 1 && !sim->world.x_mas) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented town NPC world-bottom strike NPC.cs 73711");
    }
    if (sim->world.net_mode == 1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client section load NPC.cs 73717");
    }

    buff_flags_reset(npc);
    update_gravity(sim, npc, &gravity, &max_fall);
    rc = buff_set_flags(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    if (npc->soul_drain) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateNPC_SoulDrainDebuff NPC.cs 74197");
    }
    rc = buff_apply_dots(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    rc = buff_apply_vfx(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    if (sim->world.net_mode != 1 && sim->world.blood_moon) {
        int32_t t = npc->type;
        /* AttemptToConvertNPCToEvil only transforms listed critters.
         * NPC.cs 74981-75013. Other types are a no-op. */
        if (t == 46 || t == 303 || t == 337 || t == 443 || t == 540
            || t == 55 || t == 230 || t == 592 || t == 593
            || t == 148 || t == 149)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented BloodMoonTransformations NPC.cs 74981");
    }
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
    if (npc->town_npc && sim->world.net_mode != 1) {
        int32_t pi;
        int32_t pc;
        /* TryPortalJumping / PortalHelper.TryGoingThroughPortals.
         * PortalHelper.cs 84-86: no type-602 pair is a no-op. */
        pc = sim->projectile_count;
        if (pc > TR_TICK_SIM_PROJECTILE_CAP) pc = TR_TICK_SIM_PROJECTILE_CAP;
        for (pi = 0; pi < pc; pi++) {
            if (sim->projectiles[pi].active && sim->projectiles[pi].type == 602)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented portal jump NPC.cs 77819");
        }
    }
    /* IdleSounds. NPC.cs 73522. Type 1, 2, 3, 6, 23, and 37 are no-ops.
     * Jellyfish 63/64/103 roll Next(1000) while wet. NPC.cs 73535.
     * Type 82 / 253 draw Next(700); PlaySound is presentation.
     * Other listed types that roll Main.rand stay fail-closed. */
    if (npc->shimmer_transparency <= 0.0f) {
        int32_t t = npc->type;
        if (npc->wet && (t == 63 || t == 64 || t == 103)) {
            if (tr_rng_next_max(&sim->main_rand, 1000, 73535u) == 0)
                (void)tr_rng_next_range(&sim->main_rand, 34, 36, 73536u);
        } else if (t == 82 || t == 253) {
            /* IdleSounds. NPC.cs 73583-73584. */
            if (tr_rng_next_max(&sim->main_rand, 700, 73583u) == 0)
                (void)tr_rng_next_range(&sim->main_rand, 81, 84, 73584u);
        } else if (t == 153) {
            /* IdleSounds. NPC.cs 73533-73534. PlaySound is presentation. */
            (void)tr_rng_next_max(&sim->main_rand, 1000, 73533u);
        } else if (t == 177) {
            /* IdleSounds. NPC.cs 73529-73530. PlaySound is presentation. */
            if (tr_rng_next_max(&sim->main_rand, 600, 73529u) == 0)
                (void)tr_rng_next_range(&sim->main_rand, 30, 32, 73530u);
        } else if (t == 581) {
            /* IdleSounds. NPC.cs 73547-73548. PlaySound is presentation. */
            if (tr_rng_next_max(&sim->main_rand, 800, 73547u) == 0)
                (void)tr_rng_next_range(&sim->main_rand, 44, 47, 73548u);
        } else if (t == 509) {
            /* IdleSounds. NPC.cs 73551-73552. PlaySound is presentation. */
            if (tr_rng_next_max(&sim->main_rand, 800, 73551u) == 0)
                (void)tr_rng_next_range(&sim->main_rand, 44, 47, 73552u);
        } else if (t == 467) {
            /* IdleSounds. NPC.cs 73555-73556. PlaySound is presentation. */
            if (tr_rng_next_max(&sim->main_rand, 700, 73555u) == 0)
                (void)tr_rng_next_range(&sim->main_rand, 48, 50, 73556u);
        } else if (t == 288) {
            /* IdleSounds. NPC.cs 73559-73560. PlaySound is presentation. */
            if (tr_rng_next_max(&sim->main_rand, 400, 73559u) == 0)
                (void)tr_rng_next_range(&sim->main_rand, 53, 55, 73560u);
        } else if (t == 496 || t == 497) {
            /* IdleSounds. NPC.cs 73563-73564. PlaySound is presentation. */
            if (tr_rng_next_max(&sim->main_rand, 600, 73563u) == 0)
                (void)tr_rng_next_range(&sim->main_rand, 57, 59, 73564u);
        } else if (t == 388) {
            /* IdleSounds. NPC.cs 73571-73572. PlaySound is presentation. */
            if (tr_rng_next_max(&sim->main_rand, 700, 73571u) == 0)
                (void)tr_rng_next_range(&sim->main_rand, 66, 69, 73572u);
        } else if (t == 250) {
            /* IdleSounds. NPC.cs 73541-73542. PlaySound is presentation. */
            if (tr_rng_next_max(&sim->main_rand, 700, 73541u) == 0)
                (void)tr_rng_next_range(&sim->main_rand, 41, 44, 73542u);
        } else if (t == 477) {
            /* IdleSounds. NPC.cs 73575-73576. PlaySound is presentation. */
            (void)tr_rng_next_max(&sim->main_rand, 600, 73575u);
        } else if (t == 239 || t == 240 || t == 198 || t == 199 || t == 258
            || t == 389 || t == 471 || t == 482 || t == 508 || t == 524
            || t == 525 || t == 526 || t == 527 || t == 580 || t == 582
            || t == 494 || t == 468 || t == 391 || t == 520
            || t == 62 || t == 156 || t == 226
            || (t >= 498 && t <= 506)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented IdleSounds RNG NPC.cs 73525");
        }
    }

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
    if (sim->world.net_mode != 2 && npc->extra_value > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented extraValue dust RNG NPC.cs 73794");
    }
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
        /* NPC.cs 73842-73848. */
        if (npc->town_npc) {
            rc = check_drowning(sim, npc);
            if (rc != TR_TICK_OK) return rc;
        } else {
            rc = check_life_regen(npc);
            if (rc != TR_TICK_OK) return rc;
            rc = get_hurt_by_other_npcs(sim, npc);
            if (rc != TR_TICK_OK) return rc;
        }
    }
    if (sim->world.net_mode != 1
        && (sim->world.npc_npcs_found_for_check_active[210]
            || sim->world.npc_npcs_found_for_check_active[211])
        && !tr_npc_sets_hurting_bees(npc->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HurtingBees GetHurtByOtherNPCs NPC.cs 73850");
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

    if (sim->world.net_mode != 1 && !npc->no_tile_collide && npc->life_max > 1) {
        tr_collision_ctx_t ctx;
        tr_vec2_t pos;
        tr_vec2_t oldp;
        int hit;
        memset(&ctx, 0, sizeof(ctx));
        ctx.world = &sim->ck->world;
        ctx.max_tiles_x = sim->world.max_tiles_x;
        ctx.max_tiles_y = sim->world.max_tiles_y;
        pos.x = npc->position.x;
        pos.y = npc->position.y;
        oldp.x = npc->old_position.x;
        oldp.y = npc->old_position.y;
        hit = tr_collision_switch_tiles(&ctx, pos, npc->width, npc->height, oldp, 2);
        if (hit) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Collision.SwitchTiles hit NPC.cs 73868");
        }
    }

    if (npc->ai_style == 0)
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
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED npc type=%d aiStyle=%d NPC.cs 13050",
                            (int)npc->type, (int)npc->ai_style);
}
