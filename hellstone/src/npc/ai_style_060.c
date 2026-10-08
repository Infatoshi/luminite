/* Exact port of the inline aiStyle 60 body (Ice Queen).
 * Oracle: NPC.cs 23999-24254. Census ai_styles.json style=60.
 * Types: 345 Ice Queen. Fixtures reach type 345. Unknown types fail closed.
 * All modes are ported (fm-w16 and the frost moon waves reach them). */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

#include <math.h>

static const int32_t k_style60_types[] = {
    345
};

int tr_npc_style60_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style60_types) / sizeof(k_style60_types[0]); i++) {
        if (k_style60_types[i] == type)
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

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tid(w, x, y)];
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}

static int main_tile_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid_top[type] != 0;
}

static int worldgen_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. OOB catch is false. */
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;
    int solid;
    int solid_top;

    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tid(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)tile_type_at(w, x, y);
    solid = main_tile_solid(sim, type);
    if (solid < 0)
        return -1;
    if (!solid)
        return 0;
    solid_top = main_tile_solid_top(sim, type);
    if (solid_top < 0)
        return -1;
    if (solid_top)
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

/* Item.NPCtoBanner. Item.cs 1897. Type 345 is not in the switch; default 0. */
static int32_t npc_to_banner(int32_t id)
{
    if (id == 345)
        return 0;
    return -1;
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int style60_fire(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        float x, float y, float vx, float vy,
                        int32_t type, int32_t damage, float ai0, uint32_t site)
{
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *proj;

    rc = tr_projectile_new(sim, x, y, vx, vy, type, damage, 0.0f,
                           sim->world.my_player, ai0, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_060 NewProjectile slot %d NPC.cs %u",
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

static int style60_mode0(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         tr_tick_player_t *pl)
{
    int rc;
    float num943;
    float num944;
    float num945;
    float num946;
    int32_t num942;
    int32_t num947;
    float vector124_x;
    float vector124_y;
    float num948;
    float num949;
    float num950;
    float num951;

    /* NPC.cs 24011-24017. */
    if (npc->ai[2] == 0.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            pl = player_at(sim, 0);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_060 missing player NPC.cs 24013");
        if (entity_center_x(npc->position.x, npc->width)
            < entity_center_x(pl->position.x, pl->width))
            npc->ai[2] = 1.0f;
        else
            npc->ai[2] = -1.0f;
    }

    /* NPC.cs 24019. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    pl = player_at(sim, npc->target);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_060 missing player NPC.cs 24019");

    /* NPC.cs 24021-24026. */
    num942 = 800;
    num943 = fabsf(entity_center_x(npc->position.x, npc->width)
                   - entity_center_x(pl->position.x, pl->width));
    if (entity_center_x(npc->position.x, npc->width)
            < entity_center_x(pl->position.x, pl->width)
        && npc->ai[2] < 0.0f && num943 > (float)num942)
        npc->ai[2] = 0.0f;
    if (entity_center_x(npc->position.x, npc->width)
            > entity_center_x(pl->position.x, pl->width)
        && npc->ai[2] > 0.0f && num943 > (float)num942)
        npc->ai[2] = 0.0f;

    /* NPC.cs 24028-24043. */
    num944 = 0.45f;
    num945 = 7.0f;
    if ((double)npc->life < (double)npc->life_max * 0.75) {
        num944 = 0.55f;
        num945 = 8.0f;
    }
    if ((double)npc->life < (double)npc->life_max * 0.5) {
        num944 = 0.7f;
        num945 = 10.0f;
    }
    if ((double)npc->life < (double)npc->life_max * 0.25) {
        num944 = 0.8f;
        num945 = 11.0f;
    }

    /* NPC.cs 24045-24063. */
    npc->velocity.x += npc->ai[2] * num944;
    if (npc->velocity.x > num945)
        npc->velocity.x = num945;
    if (npc->velocity.x < 0.0f - num945)
        npc->velocity.x = 0.0f - num945;
    num946 = pl->position.y - (npc->position.y + (float)npc->height);
    if (num946 < 150.0f)
        npc->velocity.y -= 0.2f;
    if (num946 > 200.0f)
        npc->velocity.y += 0.2f;
    if (npc->velocity.y > 8.0f)
        npc->velocity.y = 8.0f;
    if (npc->velocity.y < -8.0f)
        npc->velocity.y = -8.0f;
    npc->rotation = npc->velocity.x * 0.05f;

    /* NPC.cs 24066-24106. */
    if ((num943 < 500.0f || npc->ai[3] < 0.0f)
        && npc->position.y < pl->position.y) {
        npc->ai[3] += 1.0f;
        num947 = 13;
        if ((double)npc->life < (double)npc->life_max * 0.75)
            num947 = 12;
        if ((double)npc->life < (double)npc->life_max * 0.5)
            num947 = 11;
        if ((double)npc->life < (double)npc->life_max * 0.25)
            num947 = 10;
        num947++;
        if (npc->ai[3] > (float)num947)
            npc->ai[3] = -(float)num947;
        if (npc->ai[3] == 0.0f && sim->world.net_mode != 1) {
            vector124_x = entity_center_x(npc->position.x, npc->width);
            vector124_y = entity_center_y(npc->position.y, npc->height);
            vector124_x += npc->velocity.x * 7.0f;
            num948 = pl->position.x + (float)pl->width * 0.5f - vector124_x;
            num949 = entity_center_y(pl->position.y, pl->height) - vector124_y;
            num950 = (float)sqrt((double)(num948 * num948 + num949 * num949));
            num951 = 6.0f;
            if ((double)npc->life < (double)npc->life_max * 0.75)
                num951 = 7.0f;
            if ((double)npc->life < (double)npc->life_max * 0.5)
                num951 = 8.0f;
            if ((double)npc->life < (double)npc->life_max * 0.25)
                num951 = 9.0f;
            num950 = num951 / num950;
            num948 *= num950;
            num949 *= num950;
            /* Projectile.NewProjectile type 348 ice bolt. NPC.cs 24101. */
            rc = style60_fire(sim, npc, vector124_x, vector124_y,
                              num948, num949, 348, 42, 0.0f, 24101u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (npc->ai[3] < 0.0f) {
        npc->ai[3] += 1.0f;
    }

    /* NPC.cs 24108-24111. */
    if (sim->world.net_mode != 1) {
        npc->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 1, 4, 24109u);
        if (npc->ai[1] > 800.0f && num943 < 600.0f)
            npc->ai[0] = -1.0f;
    }
    return TR_TICK_OK;
}

static int style60_mode1(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         tr_tick_player_t *pl)
{
    int rc;
    float num953;
    float num954;
    float num955;
    int32_t num956;
    float vector125_x;
    float vector125_y;
    int32_t i2;
    int32_t j2;
    int solid;
    float num957;
    float speed_x2;
    float ai0;

    /* NPC.cs 24115. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    pl = player_at(sim, npc->target);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_060 missing player NPC.cs 24115");

    /* NPC.cs 24116-24134. */
    num953 = 0.15f;
    num954 = 7.0f;
    if ((double)npc->life < (double)npc->life_max * 0.75) {
        num953 = 0.17f;
        num954 = 8.0f;
    }
    if ((double)npc->life < (double)npc->life_max * 0.5) {
        num953 = 0.2f;
        num954 = 9.0f;
    }
    if ((double)npc->life < (double)npc->life_max * 0.25) {
        num953 = 0.25f;
        num954 = 10.0f;
    }
    num953 -= 0.05f;
    num954 -= 1.0f;

    /* NPC.cs 24135-24161. */
    if (entity_center_x(npc->position.x, npc->width)
        < entity_center_x(pl->position.x, pl->width)) {
        npc->velocity.x += num953;
        if (npc->velocity.x < 0.0f)
            npc->velocity.x *= 0.98f;
    }
    if (entity_center_x(npc->position.x, npc->width)
        > entity_center_x(pl->position.x, pl->width)) {
        npc->velocity.x -= num953;
        if (npc->velocity.x > 0.0f)
            npc->velocity.x *= 0.98f;
    }
    if (npc->velocity.x > num954 || npc->velocity.x < 0.0f - num954)
        npc->velocity.x *= 0.95f;
    num955 = pl->position.y - (npc->position.y + (float)npc->height);
    if (num955 < 180.0f)
        npc->velocity.y -= 0.1f;
    if (num955 > 200.0f)
        npc->velocity.y += 0.1f;
    if (npc->velocity.y > 6.0f)
        npc->velocity.y = 6.0f;
    if (npc->velocity.y < -6.0f)
        npc->velocity.y = -6.0f;
    npc->rotation = npc->velocity.x * 0.01f;

    /* NPC.cs 24164-24194. */
    if (sim->world.net_mode != 1) {
        npc->ai[3] += 1.0f;
        num956 = 15;
        if ((double)npc->life < (double)npc->life_max * 0.75)
            num956 = 14;
        if ((double)npc->life < (double)npc->life_max * 0.5)
            num956 = 12;
        if ((double)npc->life < (double)npc->life_max * 0.25)
            num956 = 10;
        if ((double)npc->life < (double)npc->life_max * 0.1)
            num956 = 8;
        num956 += 3;
        if (npc->ai[3] >= (float)num956) {
            npc->ai[3] = 0.0f;
            vector125_x = entity_center_x(npc->position.x, npc->width);
            vector125_y = npc->position.y + (float)npc->height - 14.0f;
            i2 = tr_f32_to_i32(vector125_x / 16.0f);
            j2 = tr_f32_to_i32(vector125_y / 16.0f);
            solid = worldgen_solid_tile(sim, i2, j2);
            if (solid < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented SolidTile type NPC.cs 24185");
            if (!solid) {
                num957 = npc->velocity.y;
                if (num957 < 0.0f)
                    num957 = 0.0f;
                num957 += 3.0f;
                speed_x2 = npc->velocity.x * 0.25f;
                ai0 = (float)tr_rng_next_max(&sim->main_rand, 5, 24192u);
                /* Projectile.NewProjectile type 349 frost wave. NPC.cs 24192. */
                rc = style60_fire(sim, npc, vector125_x, vector125_y,
                                  speed_x2, num957, 349, 37, ai0, 24192u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* NPC.cs 24197-24200. */
    if (sim->world.net_mode != 1) {
        npc->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 1, 4, 24198u);
        if (npc->ai[1] > 600.0f)
            npc->ai[0] = -1.0f;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_060(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    tr_tick_player_t *pl;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_060 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_060 has no checkpoint");
    if (!tr_npc_style60_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=60 NPC.cs 23999",
                                (int)npc->type);

    pl = player_at(sim, npc->target);
    if (!pl)
        pl = player_at(sim, 0);

    if (sim->world.day_time) {
        /* NPC.cs 24001-24009. Daytime fly-away. */
        if (npc->velocity.x > 0.0f)
            npc->velocity.x += 0.25f;
        else
            npc->velocity.x -= 0.25f;
        npc->velocity.y -= 0.1f;
        npc->rotation = npc->velocity.x * 0.05f;
    } else if (npc->ai[0] == 0.0f) {
        rc = style60_mode0(sim, npc, pl);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 1.0f) {
        rc = style60_mode1(sim, npc, pl);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 2.0f) {
        /* NPC.cs 24203-24240. Spin frost-wave spray. */
        float v6x, v6y, a, b, d;
        int32_t num963 = 7;

        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        v6x = entity_center_x(npc->position.x, npc->width);
        v6y = npc->position.y + (float)(npc->height / 2) - 20.0f;
        a = (float)tr_rng_next_range(&sim->main_rand, -1000, 1001, 24206u);
        b = (float)tr_rng_next_range(&sim->main_rand, -1000, 1001, 24207u);
        d = (float)sqrt((double)(a * a + b * b));
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
        d = 15.0f / d;
        a *= d;
        b *= d;
        npc->rotation += 0.2f;
        v6x += a * 4.0f;
        v6y += b * 4.0f;
        npc->ai[3] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.75)
            num963--;
        if ((double)npc->life < (double)npc->life_max * 0.5)
            num963 -= 2;
        if ((double)npc->life < (double)npc->life_max * 0.25)
            num963 -= 3;
        if ((double)npc->life < (double)npc->life_max * 0.1)
            num963 -= 4;
        if (npc->ai[3] > (float)num963) {
            npc->ai[3] = 0.0f;
            rc = style60_fire(sim, npc, v6x, v6y, a, b, 349, 35, 0.0f, 24234u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.net_mode != 1) {
            npc->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 1, 4, 24237u);
            if (npc->ai[1] > 500.0f)
                npc->ai[0] = -1.0f;
        }
    } else if (npc->ai[0] != -1.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED aiStyle=60 ai[0]=%g NPC.cs 24000",
                                (double)npc->ai[0]);
    }

    /* NPC.cs 24243-24253. Mode pick after a timer trip. */
    if (npc->ai[0] == -1.0f) {
        /* NPC.cs 24243-24253. */
        int32_t num965 = tr_rng_next_max(&sim->main_rand, 3, 24244u);
        const tr_tick_player_t *tp;

        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        tp = player_at(sim, npc->target);
        if (!tp)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_060 target NPC.cs 24246");
        if (fabsf(entity_center_x(npc->position.x, npc->width)
                  - entity_center_x(tp->position.x, tp->width)) > 1000.0f)
            num965 = 0;
        npc->ai[0] = (float)num965;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style60(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 345. NPC.cs 55039-55063. */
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
    if (npc->type != 345) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-60 type NPC.cs 55039");
    }
    if (npc->ai[0] == 0.0f) {
        if (npc->ai[3] >= 0.0f)
            npc->frame.y = 0;
        else if (npc->velocity.x < 0.0f)
            npc->frame.y = num;
        else
            npc->frame.y = num * 2;
    } else if (npc->ai[0] == 1.0f) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 5.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
        if (npc->frame.y > num * 4)
            npc->frame.y = num * 3;
        if (npc->frame.y < num * 3)
            npc->frame.y = num * 3;
    } else if (npc->ai[0] == 2.0f) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame ai[0]==2 NPC.cs 55061");
    } else if (npc->ai[0] != -1.0f) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame ai[0]=%g NPC.cs 55039",
                                (double)npc->ai[0]);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
