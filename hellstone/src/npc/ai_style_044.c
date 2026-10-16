/* Exact port of the inline aiStyle 44 body (flying fish).
 * Oracle: NPC.cs 21861-22070. Census ai_styles.json style=44.
 * Fixtures reach type 224 (Flying Fish) and type 581 (Antlion Swarmer).
 * Type 587 (Eyeball Flying Fish) is ported in full. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style44_types[] = {
    224, 509, 581, 587
};

int tr_npc_style44_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style44_types) / sizeof(k_style44_types[0]); i++) {
        if (k_style44_types[i] == type)
            return 1;
    }
    return 0;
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

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)width * 0.5f;
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)height * 0.5f;
}

/* Collision.CanHit(base.Center, 1, 1, player.Center, 1, 1). NPC.cs 21929. */
static int style44_can_hit_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                   const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                entity_center_x(npc->position.x, npc->width),
                                entity_center_y(npc->position.y, npc->height),
                                1, 1,
                                entity_center_x(pl->position.x, pl->width),
                                entity_center_y(pl->position.y, pl->height),
                                1, 1);
}

/* NPC.cs 21958-21970 and 21981-21993. */
static void style44_separate_same_type(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t n;
    int32_t i;
    int32_t cap;

    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    cap = 200;
    if (cap > TR_TICK_SIM_NPC_CAP)
        cap = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < cap; i++) {
        tr_tick_npc_t *other;
        if (i == npc->who_am_i)
            continue;
        if (i >= n)
            continue;
        other = &sim->npcs[i];
        if (!other->active || other->type != npc->type)
            continue;
        if (fabsf(npc->position.x - other->position.x)
            + fabsf(npc->position.y - other->position.y) < (float)npc->width) {
            if (npc->position.x < other->position.x)
                npc->velocity.x -= 0.05f;
            else
                npc->velocity.x += 0.05f;
            if (npc->position.y < other->position.y)
                npc->velocity.y -= 0.05f;
            else
                npc->velocity.y += 0.05f;
        }
    }
}

int tr_npc_ai_style_044(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int32_t num694;
    int32_t num695;
    int retarget;
    tr_tick_player_t *pl;
    float num696;
    float num697;
    float num698;
    float num699;
    float num700;
    float num701;
    float num702;
    float num703;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_044 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_044 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style44_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=44 NPC.cs 21861",
                                (int)type);

    /* NPC.cs 21863. */
    npc->no_gravity = 1;
    if (npc->collide_x) {
        if (npc->old_velocity.x > 0.0f)
            npc->direction = -1;
        else
            npc->direction = 1;
        npc->velocity.x = (float)npc->direction;
    }
    if (npc->collide_y) {
        if (npc->old_velocity.y > 0.0f)
            npc->direction_y = -1;
        else
            npc->direction_y = 1;
        npc->velocity.y = (float)npc->direction_y;
    }

    if (type == 587) {
        /* Type 587 entry burst and blood dust.
         * NPC.cs 21881-21925. */
        int k;
        int drc = TR_TICK_OK;
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        if (npc->alpha == 255) {
            npc->velocity.y = -6.0f;
            npc->net_update = 1;
            for (k = 0; k < 15 && drc == TR_TICK_OK; k++) {
                int32_t ds = 6000;
                drc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                      npc->height, 5, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (drc == TR_TICK_OK)
                    drc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                if (drc == TR_TICK_OK)
                    drc = tr_npc_dust_set_f32(sim, ds, "scale",
                        1.0f + (float)tr_rng_next_double(&sim->main_rand, 21890u) * 0.5f);
                if (drc == TR_TICK_OK)
                    drc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                        1.5f + (float)tr_rng_next_double(&sim->main_rand, 21891u) * 0.5f);
                if (drc == TR_TICK_OK)
                    drc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.5f,
                                                   npc->velocity.y * 0.5f);
            }
        }
        npc->alpha -= 15;
        if (npc->alpha < 0)
            npc->alpha = 0;
        for (k = 0; k < (npc->alpha != 0 ? 2 : 0) && drc == TR_TICK_OK; k++) {
            int32_t ds = 6000;
            drc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                  npc->height, 5, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_f32(sim, ds, "scale",
                    1.0f + (float)tr_rng_next_double(&sim->main_rand, 21907u) * 0.5f);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                    1.5f + (float)tr_rng_next_double(&sim->main_rand, 21908u) * 0.5f);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.3f,
                                               npc->velocity.y * 0.3f);
        }
        if (drc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 21914u) == 0) {
            int32_t ds = 6000;
            drc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                  npc->height, 5, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_i32(sim, ds, "alpha", 120);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_f32(sim, ds, "scale",
                    0.7f + (float)tr_rng_next_double(&sim->main_rand, 21919u) * 0.5f);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.3f,
                                               npc->velocity.y * 0.3f);
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        if (drc != TR_TICK_OK)
            return drc;
    }

    num694 = npc->target;
    num695 = npc->direction;
    retarget = 0;
    /* NPC.cs 21929. target == 255 short-circuits the player reads. */
    if (npc->target == 255) {
        retarget = 1;
    } else {
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_044 target NPC.cs 21929");
        if ((type != 587 && pl->wet) || pl->dead)
            retarget = 1;
        else if (style44_can_hit_centers(sim, npc, pl))
            retarget = 1;
    }
    if (retarget) {
        npc->ai[0] = 90.0f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    } else if (npc->ai[0] > 0.0f) {
        npc->ai[0] -= 1.0f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    }

    if (npc->net_update && num694 == npc->target && num695 == npc->direction)
        npc->net_update = 0;

    num696 = 0.05f;
    num697 = 0.01f;
    num698 = 3.0f;
    num699 = 1.0f;
    num700 = 30.0f;
    num701 = 100.0f;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_044 steer target NPC.cs 21947");
    num702 = fabsf(npc->position.x + (float)(npc->width / 2)
                   - (pl->position.x + (float)(pl->width / 2)));
    num703 = pl->position.y - (float)(npc->height / 2);
    if (type == 509) {
        num696 = 0.08f;
        num697 = 0.03f;
        num698 = 4.5f;
        num699 = 2.0f;
        num700 = 40.0f;
        num701 = 150.0f;
        num703 = entity_center_y(pl->position.y, pl->height)
            - (float)(npc->height / 2);
        npc->rotation = npc->velocity.x * 0.1f;
        style44_separate_same_type(sim, npc);
    } else if (type == 581) {
        num696 = 0.06f;
        num697 = 0.02f;
        num698 = 4.0f;
        num699 = 2.0f;
        num700 = 40.0f;
        num701 = 150.0f;
        num703 = entity_center_y(pl->position.y, pl->height)
            - (float)(npc->height / 2);
        npc->rotation = npc->velocity.x * 0.1f;
        style44_separate_same_type(sim, npc);
    } else if (type == 587) {
        /* NPC.cs 21995-22007. */
        num696 = 0.13f;
        num697 = 0.09f;
        num698 = 6.5f;
        num699 = 3.5f;
        num700 = 0.0f;
        num701 = 250.0f;
        num703 = pl->position.y;
        if (sim->world.day_time) {
            num703 = 0.0f;
            npc->direction *= -1;
        }
    }

    if (npc->ai[0] <= 0.0f) {
        num698 *= 0.8f;
        num696 *= 0.7f;
        num703 = entity_center_y(npc->position.y, npc->height)
            + (float)(npc->direction_y * 1000);
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else if (npc->velocity.x > 0.0f || npc->direction == 0)
            npc->direction = 1;
    }

    if (num702 > num700) {
        if (npc->direction == -1 && npc->velocity.x > 0.0f - num698) {
            npc->velocity.x -= num696;
            if (npc->velocity.x > num698)
                npc->velocity.x -= num696;
            else if (npc->velocity.x > 0.0f)
                npc->velocity.x -= num696 / 2.0f;
            if (npc->velocity.x < 0.0f - num698)
                npc->velocity.x = 0.0f - num698;
        } else if (npc->direction == 1 && npc->velocity.x < num698) {
            npc->velocity.x += num696;
            if (npc->velocity.x < 0.0f - num698)
                npc->velocity.x += num696;
            else if (npc->velocity.x < 0.0f)
                npc->velocity.x += num696 / 2.0f;
            if (npc->velocity.x > num698)
                npc->velocity.x = num698;
        }
    }

    if (num702 > num701)
        num703 -= num701 / 2.0f;

    if (npc->position.y < num703) {
        npc->velocity.y += num697;
        if (npc->velocity.y < 0.0f)
            npc->velocity.y += num697;
    } else {
        npc->velocity.y -= num697;
        if (npc->velocity.y > 0.0f)
            npc->velocity.y -= num697;
    }

    if (npc->velocity.y < 0.0f - num699)
        npc->velocity.y = 0.0f - num699;
    if (npc->velocity.y > num699)
        npc->velocity.y = num699;

    if (type != 587 && npc->wet) {
        if (npc->velocity.y > 0.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.y -= 0.5f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style44(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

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
    if (type == 224 || type == 587) {
        /* VanillaFindFrame flying fish. NPC.cs 56686-56703. */
        if (npc->velocity.x > 0.0f) {
            npc->sprite_direction = 1;
            npc->rotation = npc->velocity.y * 0.2f;
        }
        if (npc->velocity.x < 0.0f) {
            npc->sprite_direction = -1;
            npc->rotation = (0.0f - npc->velocity.y) * 0.2f;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * 4)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 509 || type == 581) {
        /* VanillaFindFrame antlion swarmers. NPC.cs 53264-53274. */
        if ((npc->velocity.x > 0.0f && npc->direction > 0)
            || (npc->velocity.x < 0.0f && npc->direction < 0))
            npc->sprite_direction = npc->direction;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 3.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (type < 0 || type >= 688) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented FindFrame type NPC.cs 53271");
            }
            count = sim->world.npc_frame_count[type];
            if (npc->frame.y / num >= count)
                npc->frame.y = 0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-44 type NPC.cs 56686");
}
