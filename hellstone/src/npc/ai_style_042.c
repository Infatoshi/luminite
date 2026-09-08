/* Exact port of the inline aiStyle 42 body (Lost Girl).
 * Oracle: NPC.cs 21286-21309. Census ai_styles.json style=42 LostGirl.
 * Type 195 Lost Girl. Transform(196) Nymph uses NPC.Transform 65472-65545.
 * TransformVisuals 195->196 has no dust/gore/RNG. NPC.cs 65385-65447. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/tables/npc_sets.h"

#include <math.h>
#include <string.h>

static const int32_t k_style42_types[] = {
    195
};

int tr_npc_style42_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style42_types) / sizeof(k_style42_types[0]); i++) {
        if (k_style42_types[i] == type)
            return 1;
    }
    return 0;
}

static const tr_tick_player_t *player_at(const tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static void fill_can_hit(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int style42_can_hit_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                  const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;

    /* Collision.CanHit(position, width, height, player.position, ...).
     * NPC.cs 21295. */
    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

/* NPC.Transform for Lost Girl -> Nymph. NPC.cs 65472-65545. */
static int style42_transform(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t new_type)
{
    int32_t extra;
    int value_zero;
    int32_t buff_type[20];
    int32_t buff_time[20];
    uint8_t player_interaction[256];
    float shimmer;
    int32_t old_height;
    int32_t old_type;
    int32_t life;
    int32_t life_max;
    tr_tick_vec2_t velocity;
    float px;
    float py;
    int32_t sprite_direction;
    uint8_t spawned_from_statue;
    int32_t who;
    int32_t old_direction_y;
    float gfx_off_y;
    float vanilla_gravity;
    float vanilla_max_fall_speed;
    int rc;
    int i;

    /* Transform is a no-op on clients. NPC.cs 65474. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    extra = npc->extra_value;
    value_zero = (npc->value == 0.0f) ? 1 : 0;
    memcpy(buff_type, npc->buff_type, sizeof(buff_type));
    memcpy(buff_time, npc->buff_time, sizeof(buff_time));
    memcpy(player_interaction, npc->player_interaction, sizeof(player_interaction));
    shimmer = npc->shimmer_transparency;
    old_height = npc->height;
    old_type = npc->type;
    life = npc->life;
    life_max = npc->life_max;
    velocity = npc->velocity;
    px = npc->position.x;
    py = npc->position.y + (float)old_height;
    sprite_direction = npc->sprite_direction;
    spawned_from_statue = npc->spawned_from_statue;
    who = npc->who_am_i;
    old_direction_y = npc->old_direction_y;
    gfx_off_y = npc->gfx_off_y;
    vanilla_gravity = npc->vanilla_gravity;
    vanilla_max_fall_speed = npc->vanilla_max_fall_speed;

    rc = tr_npc_set_defaults_keep_place(sim, npc, new_type);
    if (rc != TR_TICK_OK)
        return rc;
    memcpy(npc->player_interaction, player_interaction, sizeof(player_interaction));
    npc->spawned_from_statue = spawned_from_statue;
    npc->sprite_direction = sprite_direction;
    npc->who_am_i = who;
    npc->old_direction_y = old_direction_y;
    npc->gfx_off_y = gfx_off_y;
    npc->vanilla_gravity = vanilla_gravity;
    npc->vanilla_max_fall_speed = vanilla_max_fall_speed;
    npc->position.x = px;
    npc->position.y = py;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    npc->velocity = velocity;
    npc->position.y -= (float)npc->height;
    for (i = 0; i < 20; i++) {
        npc->buff_type[i] = buff_type[i];
        npc->buff_time[i] = buff_time[i];
    }
    if (value_zero)
        npc->value = 0.0f;
    if (npc->life_max == life_max)
        npc->life = life;
    npc->shimmer_transparency = shimmer;

    switch (new_type) {
    case 107:
    case 108:
    case 124:
    case 353:
    case 369:
    case 550:
    case 588:
    case 679:
    case 680:
    case 683:
    case 684:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Transform UpdateHomeTileState NPC.cs 65514");
    default:
        break;
    }

    npc->extra_value = extra;

    /* TransformVisuals. NPC.cs 65385-65447. 195->196 has no dust/gore. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if ((old_type == 158 && new_type == 159)
        || (old_type == 159 && new_type == 158)
        || (old_type == 478 && new_type == 479)
        || (old_type == 406 && new_type == 405)
        || (old_type == 428 && new_type == 427)
        || (old_type == 427 && new_type == 426)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented TransformVisuals %d->%d NPC.cs 65385",
                                (int)old_type, (int)new_type);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;

    if (npc->town_npc || (new_type >= 0 && tr_npc_sets_spawns_with_custom_name(new_type))
        || (new_type >= 0 && tr_npc_sets_acts_like_town_npc(new_type))) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GiveTownUniqueDataToNPCsThatNeedIt NPC.cs 65538");
    }
    if (npc->town_npc) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Transform townNPC NPC.cs 65539");
    }
    npc->alt_texture = 0;
    if (sim->world.net_mode == 2)
        npc->net_update = 1;
    return TR_TICK_OK;
}

int tr_npc_ai_style_042(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    const tr_tick_player_t *pl;
    int rc;
    float num640;
    float num641;
    float num642;
    float cx;
    float cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_042 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_042 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style42_supported_type(type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=42 NPC.cs 21286",
                                (int)type);
    }

    /* NPC.cs 21288. TargetClosest writes direction toward the player. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    if (npc->ai[0] == 0.0f) {
        /* NPC.cs 21289-21300. Stand-still idle until the player is close. */
        if (npc->target >= 0) {
            pl = player_at(sim, npc->target);
            if (!pl) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_042 idle target NPC.cs 21291");
            }
            cx = npc->position.x + (float)npc->width * 0.5f;
            cy = npc->position.y + (float)npc->height * 0.5f;
            num640 = pl->position.x + (float)pl->width * 0.5f - cx;
            num641 = pl->position.y - cy;
            num642 = (float)sqrt((double)(num640 * num640 + num641 * num641));
            if (num642 < 200.0f
                && style42_can_hit_player(sim, npc, pl))
                npc->ai[0] = 1.0f;
        }

        if (npc->velocity.x != 0.0f || npc->velocity.y < 0.0f
            || npc->velocity.y > 2.0f || npc->life != npc->life_max)
            npc->ai[0] = 1.0f;
    } else {
        /* NPC.cs 21302-21307. Countdown then Transform into Nymph 196. */
        npc->ai[0] += 1.0f;
        if (npc->ai[0] >= 21.0f) {
            npc->ai[0] = 21.0f;
            rc = style42_transform(sim, npc, 196);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style42(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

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
    case 195:
        /* VanillaFindFrame type 195. NPC.cs 55568-55581. */
        if (npc->ai[0] < 3.0f)
            npc->frame.y = 0;
        else if (npc->ai[0] < 6.0f)
            npc->frame.y = num;
        else if (npc->ai[0] < 9.0f)
            npc->frame.y = num * 2;
        else if (npc->ai[0] < 12.0f)
            npc->frame.y = num * 3;
        else if (npc->ai[0] < 15.0f)
            npc->frame.y = num * 4;
        else
            npc->frame.y = num * 5;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    case 196:
        /* VanillaFindFrame type 196 shares the humanoid switch. NPC.cs 52096
         * and 52165-52928. Fixtures reach idle and airborne after Transform. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (tr_npc_sets_is_town_slime(type))
                npc->sprite_direction *= -1;
            if (npc->ai[0] != 0.0f && npc->ai[0] != 1.0f) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented FindFrame type 196 ai[0] NPC.cs 52176");
            }
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            } else {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented FindFrame type 196 walk NPC.cs 52819");
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    default:
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-42 type NPC.cs 55568");
    }
}
