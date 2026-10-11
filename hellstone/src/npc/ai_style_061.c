/* Exact port of the inline aiStyle 61 body (Santa-NK1).
 * Oracle: NPC.cs 24254-24458. Census ai_styles.json style=61.
 * Types: 346 Santa-NK1. Fixtures reach type 346. Unknown types fail closed.
 * FindFrame: VanillaFindFrame case 346 at NPC.cs 54995-55029.
 * Lighting.AddLight is presentation. Day despawn stays fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/light.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static const int32_t k_style61_types[] = {
    346
};

int tr_npc_style61_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style61_types) / sizeof(k_style61_types[0]); i++) {
        if (k_style61_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

/* Entity.Center. Entity.cs 75-78. */
static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

/* Item.NPCtoBanner. Item.cs 1897-2640. Full switch lives in loot.c
 * (tr_item_npc_to_banner): named negative ids, table for vanilla ids,
 * default 0. */
static int32_t npc_to_banner(int32_t id)
{
    return tr_item_npc_to_banner(id);
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int style61_fire(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        float x, float y, float vx, float vy,
                        int32_t type, int32_t damage, uint32_t site)
{
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *proj;

    /* Projectile.NewProjectile. GetSpawnSource_ForProjectile is
     * EntitySource_Parent(this). NPC.cs 24317 / 24354 / 24376 / 24400. */
    rc = tr_projectile_new(sim, x, y, vx, vy, type, damage, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_061 NewProjectile slot %d NPC.cs %u",
                                (int)slot, site);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource. Projectile.TML.cs 121. originalDamage = damage. */
    proj->original_damage = damage;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9387. */
    banner = npc_to_banner(npc_banner_id(npc));
    if (banner < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                (int)npc_banner_id(npc));
    proj->banner_id_to_respond_to = banner;
    return TR_TICK_OK;
}

static int solid_collision(tr_tick_sim_t *sim, tr_vec2_t pos,
                           int32_t width, int32_t height)
{
    tr_collision_ctx_t ctx;

    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    return tr_collision_solid_collision(&ctx, pos, width, height);
}

int tr_npc_ai_style_061(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    float num966;
    int flag47;
    tr_tick_player_t *pl;
    int32_t num967;
    float vector127_x;
    float vector127_y;
    float num968;
    float num969;
    float num970;
    float num971;
    int32_t num973;
    int32_t num974;
    int32_t num975;
    float vector128_x;
    float vector128_y;
    float num976;
    float num977;
    float num978;
    float num979;
    int32_t num981;
    float vector129_x;
    float vector129_y;
    float num982;
    float num983;
    float num984;
    float num985;
    int32_t num987;
    float vector130_x;
    float vector130_y;
    float num988;
    float num989;
    float num990;
    float num991;
    int32_t num993;
    int32_t num994;
    tr_vec2_t vector131;
    int flag48;
    float npc_cx;
    float npc_cy;
    float pl_cx;
    float pl_cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_061 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_061 has no checkpoint");
    if (!tr_npc_style61_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=61 NPC.cs 24254",
                                (int)npc->type);

    /* NPC.cs 24256-24258. */
    num966 = 2.0f;
    npc->no_gravity = 1;
    npc->no_tile_collide = 1;

    /* NPC.cs 24259-24260. */
    if (!sim->world.day_time) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    pl = player_at(sim, npc->target);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_061 missing player NPC.cs 24305");

    flag47 = 0;
    /* NPC.cs 24262-24270. */
    if ((double)npc->life < (double)npc->life_max * 0.75)
        num966 = 3.0f;
    if ((double)npc->life < (double)npc->life_max * 0.5)
        num966 = 4.0f;
    if ((double)npc->life < (double)npc->life_max * 0.25)
        num966 = 5.0f;

    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);
    pl_cx = entity_center_x(pl->position.x, pl->width);
    pl_cy = entity_center_y(pl->position.y, pl->height);

    {
        /* NPC.cs 24272-24275: AddLight(Center) when the centre tile is in
         * the world and not WorldGen.SolidTile (WorldGen.cs 51917). */
        const tr_world_t *w = &sim->ck->world;
        int32_t tx = (int32_t)(npc_cx / 16.0f), ty = (int32_t)(npc_cy / 16.0f);
        if (tr_worldgen_in_world(tx, ty, 0, sim->world.max_tiles_x, sim->world.max_tiles_y)) {
            size_t id = tr_tile_id(w, tx, ty);
            uint32_t bits = w->state[id].bits;
            uint16_t t = w->tile_type[id];
            int solid = (bits & TR_STATE_ACTIVE) && t < 699 && sim->world.tile_solid[t]
                && !sim->world.tile_solid_top[t] && !(bits & TR_STATE_HALF_BLOCK)
                && !(bits & TR_STATE_SLOPE_MASK) && !(bits & TR_STATE_ACTUATED);
            if (!solid) {
                int lrc = tr_light_add_pos(sim, npc_cx, npc_cy, 0.3f, 0.26f, 0.05f);
                if (lrc != TR_TICK_OK)
                    return lrc;
            }
        }
    }

    /* NPC.cs 24277-24323. */
    if (sim->world.day_time) {
        tr_npc_encourage_despawn(npc, 10);
        num966 = 8.0f;
        if (npc->velocity.x == 0.0f)
            npc->velocity.x = 0.1f;
    } else if (npc->ai[0] == 0.0f) {
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 300.0f && sim->world.net_mode != 1) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                pl = player_at(sim, 0);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_061 missing player NPC.cs 24286");
            pl_cx = entity_center_x(pl->position.x, pl->width);
            pl_cy = entity_center_y(pl->position.y, pl->height);
            npc->ai[1] = 0.0f;
            npc->ai[0] = 1.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 1.0f) {
        npc->ai[1] += 1.0f;
        flag47 = 1;
        num967 = 16;
        if ((double)npc->life < (double)npc->life_max * 0.25)
            num967 = 8;
        else if ((double)npc->life < (double)npc->life_max * 0.5)
            num967 = 11;
        else if ((double)npc->life < (double)npc->life_max * 0.75)
            num967 = 14;

        if (fmodf(npc->ai[1], (float)num967) == 0.0f) {
            /* NPC.cs 24304-24317. Presents (type 180). */
            vector127_x = npc_cx + (float)(npc->direction * 50);
            vector127_y = npc_cy
                + (float)tr_rng_next_range(&sim->main_rand, 15, 36, 24304u);
            num968 = pl->position.x + (float)pl->width * 0.5f - vector127_x;
            num969 = pl_cy - vector127_y;
            num968 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 24307u);
            num969 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 24308u);
            num970 = (float)sqrt((double)(num968 * num968 + num969 * num969));
            num971 = 15.0f;
            num970 = num971 / num970;
            num968 *= num970;
            num969 *= num970;
            num968 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 24314u)
                * 0.015f;
            num969 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 24315u)
                * 0.015f;
            rc = style61_fire(sim, npc, vector127_x, vector127_y,
                              num968, num969, 180, 36, 24317u);
            if (rc != TR_TICK_OK)
                return rc;
        }

        if (npc->ai[1] > 240.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
        }
    }

    /* NPC.cs 24325-24406. */
    if (sim->world.net_mode != 1) {
        num973 = 600;
        num974 = 1200;
        num975 = 2700;
        if ((double)npc->life < (double)npc->life_max * 0.25) {
            num973 = (int32_t)((double)num973 * 0.5);
            num974 = (int32_t)((double)num974 * 0.5);
            num975 = (int32_t)((double)num975 * 0.5);
        } else if ((double)npc->life < (double)npc->life_max * 0.5) {
            num973 = (int32_t)((double)num973 * 0.75);
            num974 = (int32_t)((double)num974 * 0.75);
            num975 = (int32_t)((double)num975 * 0.75);
        } else if ((double)npc->life < (double)npc->life_max * 0.75) {
            num973 = (int32_t)((double)num973 * 0.9);
            num974 = (int32_t)((double)num974 * 0.9);
            num975 = (int32_t)((double)num975 * 0.9);
        }

        if (tr_rng_next_max(&sim->main_rand, num973, 24345u) == 0) {
            /* NPC.cs 24346-24354. Rockets (type 352). */
            vector128_x = npc_cx - (float)(npc->direction * 24);
            vector128_y = npc_cy - 64.0f;
            num976 = (float)(tr_rng_next_range(&sim->main_rand, 1, 100, 24347u)
                             * npc->direction);
            num977 = 1.0f;
            num978 = (float)sqrt((double)(num976 * num976 + num977 * num977));
            num979 = 1.0f;
            num978 = num979 / num978;
            num976 *= num978;
            num977 *= num978;
            rc = style61_fire(sim, npc, vector128_x, vector128_y,
                              num976, num977, 352, 80, 24354u);
            if (rc != TR_TICK_OK)
                return rc;
        }

        if (tr_rng_next_max(&sim->main_rand, num974, 24357u) == 0)
            npc->local_ai[1] = 1.0f;

        if (npc->local_ai[1] >= 1.0f) {
            npc->local_ai[1] += 1.0f;
            num981 = 12;
            if (fmodf(npc->local_ai[1], (float)num981) == 0.0f) {
                /* NPC.cs 24364-24376. Missiles (type 350). */
                vector129_x = npc_cx - (float)(npc->direction * 24);
                vector129_y = npc_cy - 64.0f;
                num982 = pl->position.x + (float)pl->width * 0.5f - vector129_x;
                num983 = pl_cy - vector129_y;
                num982 += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 24367u);
                num983 += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 24368u);
                num984 = (float)sqrt((double)(num982 * num982 + num983 * num983));
                num985 = 12.5f;
                num984 = num985 / num984;
                num982 *= num984;
                num983 *= num984;
                num982 *= 1.0f
                    + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 24374u)
                    * 0.015f;
                num983 *= 1.0f
                    + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 24375u)
                    * 0.015f;
                rc = style61_fire(sim, npc, vector129_x, vector129_y,
                                  num982, num983, 350, 42, 24376u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (npc->local_ai[1] >= 100.0f)
                npc->local_ai[1] = 0.0f;
        }

        if (tr_rng_next_max(&sim->main_rand, num975, 24383u) == 0)
            npc->local_ai[2] = 2.0f;

        if (npc->local_ai[2] > 0.0f) {
            npc->local_ai[2] += 1.0f;
            num987 = 9;
            if (fmodf(npc->local_ai[2], (float)num987) == 0.0f) {
                /* NPC.cs 24390-24400. Upward presents (type 351). */
                vector130_x = npc_cx - (float)(npc->direction * 24);
                vector130_y = npc_cy - 64.0f;
                num988 = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 24391u);
                num989 = -300.0f;
                num990 = (float)sqrt((double)(num988 * num988 + num989 * num989));
                num991 = 11.0f;
                num990 = num991 / num990;
                num988 *= num990;
                num989 *= num990;
                num988 *= 1.0f
                    + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 24398u)
                    * 0.01f;
                num989 *= 1.0f
                    + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 24399u)
                    * 0.01f;
                rc = style61_fire(sim, npc, vector130_x, vector130_y,
                                  num988, num989, 351, 50, 24400u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (npc->local_ai[2] >= 100.0f)
                npc->local_ai[2] = 0.0f;
        }
    }

    /* NPC.cs 24408-24422. */
    if (fabsf(npc_cx - pl_cx) < 50.0f)
        flag47 = 1;

    if (flag47) {
        npc->velocity.x *= 0.9f;
        if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
            npc->velocity.x = 0.0f;
    } else {
        if (npc->direction > 0)
            npc->velocity.x = (npc->velocity.x * 20.0f + num966) / 21.0f;
        if (npc->direction < 0)
            npc->velocity.x = (npc->velocity.x * 20.0f - num966) / 21.0f;
    }

    /* NPC.cs 24424-24457. */
    num993 = 80;
    num994 = 20;
    vector131.x = npc_cx - (float)(num993 / 2);
    vector131.y = npc->position.y + (float)npc->height - (float)num994;
    flag48 = 0;
    if (npc->position.x < pl->position.x
        && npc->position.x + (float)npc->width
            > pl->position.x + (float)pl->width
        && npc->position.y + (float)npc->height
            < pl->position.y + (float)pl->height - 16.0f)
        flag48 = 1;

    if (flag48) {
        npc->velocity.y += 0.5f;
    } else if (solid_collision(sim, vector131, num993, num994)) {
        if (npc->velocity.y > 0.0f)
            npc->velocity.y = 0.0f;
        if ((double)npc->velocity.y > -0.2)
            npc->velocity.y -= 0.025f;
        else
            npc->velocity.y -= 0.2f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
    } else {
        if (npc->velocity.y < 0.0f)
            npc->velocity.y = 0.0f;
        if ((double)npc->velocity.y < 0.1)
            npc->velocity.y += 0.025f;
        else
            npc->velocity.y += 0.5f;
    }

    if (npc->velocity.y > 10.0f)
        npc->velocity.y = 10.0f;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style61(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 346. NPC.cs 54995-55029. */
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
    if (npc->type != 346) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-61 type NPC.cs 54995");
    }
    if (npc->ai[0] == 1.0f) {
        npc->sprite_direction = npc->direction;
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 2.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y > num * 8)
            npc->frame.y = num * 6;
        if (npc->frame.y < num * 6)
            npc->frame.y = num * 6;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (npc->velocity.x == 0.0f) {
        npc->frame_counter = 0.0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->sprite_direction = npc->direction;
    npc->frame_counter += 1.0;
    npc->frame_counter += (double)(fabsf(npc->velocity.x) / 2.0f);
    if (npc->frame_counter > 4.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (npc->frame.y > num * 5)
        npc->frame.y = num;
    if (npc->frame.y < num)
        npc->frame.y = num;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
