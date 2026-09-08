/* Exact port of the inline aiStyle 38 snowman body.
 * Oracle: NPC.cs 20329-20452. Census ai_styles.json style=38.
 * Types: 143 Mister Stabby, 144 Snowman Gangsta, 145 Snow Balla.
 * FindFrame: NPC.cs 55650-55721. Projectile.NewProjectile at 20354 / 20406. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style38_types[] = {
    143, 144, 145
};

int tr_npc_style38_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style38_types) / sizeof(k_style38_types[0]); i++) {
        if (k_style38_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_038 NPC.cs %d", line);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int32_t npc_to_banner(int32_t type)
{
    /* Item.NPCtoBanner. Item.cs 1897. Style-38 Frost Legion banners. */
    if (type == 143)
        return 170;
    if (type == 144)
        return 145;
    if (type == 145)
        return 169;
    return 0;
}

static int fire_proj(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                    float x, float y, float vx, float vy,
                    int32_t proj_type, int32_t damage)
{
    int32_t slot;
    tr_tick_projectile_t *proj;
    int rc;

    /* Nested Main.netMode != 1. NPC.cs 20347 / 20351 / 20403. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    rc = tr_projectile_new(sim, x, y, vx, vy, proj_type, damage, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_038 NewProjectile slot %d NPC.cs 20354",
                                (int)slot);
    proj = &sim->projectiles[slot];
    proj->ai[0] = 2.0f;
    proj->time_left = 300;
    proj->friendly = 0;
    /* ApplyStatsFromSource. Projectile.TML.cs 121. NPC parent copies damage. */
    proj->original_damage = damage;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9387. */
    proj->banner_id_to_respond_to = npc_to_banner(npc->type);
    /* NetMessage.SendData skipped at netMode 0. NPC.cs 20358 / 20410. */
    npc->net_update = 1;
    return TR_TICK_OK;
}

int tr_npc_ai_style_038(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num573;
    float num574;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_038 has no sim");
    if (!tr_npc_style38_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=38 NPC.cs 20330",
                                (int)npc->type);

    /* NPC.cs 20331-20341. */
    num573 = 4.0f;
    num574 = 1.0f;
    if (npc->type == 143) {
        num573 = 3.0f;
        num574 = 0.7f;
    }
    if (npc->type == 145) {
        num573 = 3.5f;
        num574 = 0.8f;
    }

    if (npc->type == 143) {
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 120.0f) {
            float vx;
            float x;
            float y;

            npc->ai[2] = 0.0f;
            x = npc->position.x + (float)npc->width * 0.5f
                - (float)(npc->direction * 12);
            y = npc->position.y + (float)npc->height * 0.5f;
            vx = (float)(12 * npc->sprite_direction);
            rc = fire_proj(sim, npc, x, y, vx, 0.0f, 110, 25);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (npc->type == 144 && npc->ai[1] >= 3.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->sprite_direction = npc->direction;
        if (npc->velocity.y == 0.0f) {
            npc->velocity.x *= 0.9f;
            npc->ai[2] += 1.0f;
            if ((double)npc->velocity.x > -0.3
                && (double)npc->velocity.x < 0.3)
                npc->velocity.x = 0.0f;
            if (npc->ai[2] >= 200.0f) {
                npc->ai[2] = 0.0f;
                npc->ai[1] = 0.0f;
            }
        }
    } else if (npc->type == 145 && npc->ai[1] >= 3.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->velocity.y == 0.0f) {
            npc->velocity.x *= 0.9f;
            npc->ai[2] += 1.0f;
            if ((double)npc->velocity.x > -0.3
                && (double)npc->velocity.x < 0.3)
                npc->velocity.x = 0.0f;
            if (npc->ai[2] >= 16.0f) {
                npc->ai[2] = 0.0f;
                npc->ai[1] = 0.0f;
            }
        }
        if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f
            && npc->ai[2] == 8.0f) {
            float num578 = 10.0f;
            float x;
            float y;
            float num579;
            float num580;
            float num581;
            const tr_tick_player_t *pl;

            x = npc->position.x + (float)npc->width * 0.5f
                - (float)(npc->direction * 12);
            y = npc->position.y + (float)npc->height * 0.25f;
            pl = player_at(sim, npc->target);
            if (!pl)
                return fail_line(sim, 20397);
            num579 = pl->position.x + (float)(pl->width / 2) - x;
            num580 = pl->position.y - y;
            num581 = (float)sqrt((double)(num579 * num579 + num580 * num580));
            num581 = num578 / num581;
            num579 *= num581;
            num580 *= num581;
            rc = fire_proj(sim, npc, x, y, num579, num580, 109, 35);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        if (npc->velocity.y == 0.0f) {
            if (npc->local_ai[2] == npc->position.x) {
                npc->direction *= -1;
                npc->ai[3] = 60.0f;
            }
            npc->local_ai[2] = npc->position.x;
            if (npc->ai[3] == 0.0f) {
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            npc->ai[0] += 1.0f;
            if (npc->ai[0] > 2.0f) {
                npc->ai[0] = 0.0f;
                npc->ai[1] += 1.0f;
                npc->velocity.y = -8.2f;
                npc->velocity.x += (float)npc->direction * num574 * 1.1f;
            } else {
                npc->velocity.y = -6.0f;
                npc->velocity.x += (float)npc->direction * num574 * 0.9f;
            }
            npc->sprite_direction = npc->direction;
        }
        npc->velocity.x += (float)npc->direction * num574 * 0.01f;
    }

    if (npc->ai[3] > 0.0f)
        npc->ai[3] -= 1.0f;
    if (npc->velocity.x > num573 && npc->direction > 0)
        npc->velocity.x = num573;
    if (npc->velocity.x < 0.0f - num573 && npc->direction < 0)
        npc->velocity.x = 0.0f - num573;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style38(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame cases 143/144/145. NPC.cs 55650-55721. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (type == 143) {
        if (npc->velocity.y > 0.0f)
            npc->frame_counter += 1.0;
        else if (npc->velocity.y < 0.0f)
            npc->frame_counter -= 1.0;
        if (npc->frame_counter < 6.0)
            npc->frame.y = num;
        else if (npc->frame_counter < 12.0)
            npc->frame.y = num * 2;
        else if (npc->frame_counter < 18.0)
            npc->frame.y = num * 3;
        if (npc->frame_counter < 0.0)
            npc->frame_counter = 0.0;
        if (npc->frame_counter > 17.0)
            npc->frame_counter = 17.0;
    } else if (type == 144) {
        if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
            npc->local_ai[3] += 1.0f;
            if (npc->local_ai[3] < 6.0f)
                npc->frame.y = 0;
            else if (npc->local_ai[3] < 12.0f)
                npc->frame.y = num;
            if (npc->local_ai[3] >= 11.0f)
                npc->local_ai[3] = 0.0f;
        } else {
            if (npc->velocity.y > 0.0f)
                npc->frame_counter += 1.0;
            else if (npc->velocity.y < 0.0f)
                npc->frame_counter -= 1.0;
            if (npc->frame_counter < 6.0)
                npc->frame.y = num * 2;
            else if (npc->frame_counter < 12.0)
                npc->frame.y = num * 3;
            else if (npc->frame_counter < 18.0)
                npc->frame.y = num * 4;
            if (npc->frame_counter < 0.0)
                npc->frame_counter = 0.0;
            if (npc->frame_counter > 17.0)
                npc->frame_counter = 17.0;
        }
    } else if (type == 145) {
        if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
            if (npc->ai[2] < 4.0f)
                npc->frame.y = 0;
            else if (npc->ai[2] < 8.0f)
                npc->frame.y = num;
            else if (npc->ai[2] < 12.0f)
                npc->frame.y = num * 2;
            else if (npc->ai[2] < 16.0f)
                npc->frame.y = num * 3;
        } else {
            if (npc->velocity.y > 0.0f)
                npc->frame_counter += 1.0;
            else if (npc->velocity.y < 0.0f)
                npc->frame_counter -= 1.0;
            if (npc->frame_counter < 6.0)
                npc->frame.y = num * 4;
            else if (npc->frame_counter < 12.0)
                npc->frame.y = num * 5;
            else if (npc->frame_counter < 18.0)
                npc->frame.y = num * 6;
            if (npc->frame_counter < 0.0)
                npc->frame_counter = 0.0;
            if (npc->frame_counter > 17.0)
                npc->frame_counter = 17.0;
        }
    } else {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-38 type NPC.cs 55650");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
