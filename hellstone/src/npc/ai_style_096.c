/* Exact port of the inline aiStyle 96 body (Flow Invader).
 * Oracle: NPC.cs 30620-30657. Census ai_styles.json style=96.
 * Fixtures reach type 407. Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style96_types[] = {
    407
};

int tr_npc_style96_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style96_types) / sizeof(k_style96_types[0]); i++) {
        if (k_style96_types[i] == type)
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

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center.X. Entity.cs 77. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float *x, float *y)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. */
    float val = 1.0f / vec2_len(*x, *y);
    *x *= val;
    *y *= val;
}

static void simple_fly_movement(tr_tick_npc_t *npc, float dx, float dy,
                                float move_speed)
{
    /* NPC.SimpleFlyMovement. NPC.cs 58701-58724. */
    if (npc->velocity.x < dx) {
        npc->velocity.x += move_speed;
        if (npc->velocity.x < 0.0f && dx > 0.0f)
            npc->velocity.x += move_speed;
    } else if (npc->velocity.x > dx) {
        npc->velocity.x -= move_speed;
        if (npc->velocity.x > 0.0f && dx < 0.0f)
            npc->velocity.x -= move_speed;
    }
    if (npc->velocity.y < dy) {
        npc->velocity.y += move_speed;
        if (npc->velocity.y < 0.0f && dy > 0.0f)
            npc->velocity.y += move_speed;
    } else if (npc->velocity.y > dy) {
        npc->velocity.y -= move_speed;
        if (npc->velocity.y > 0.0f && dy < 0.0f)
            npc->velocity.y -= move_speed;
    }
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int32_t npc_to_banner(int32_t id)
{
    /* Item.NPCtoBanner. Item.cs 1897 / 2467-2468. Type 407 -> 218. */
    if (id == 407)
        return 218;
    return -1;
}

static void rotated_by_random_unit_y(tr_tick_sim_t *sim, float *x, float *y)
{
    /* Vector2.UnitY.RotatedByRandom(1.5707963705062866). Utils.cs 988 / 966-974. */
    double max_radians = 1.5707963705062866;
    double rad;
    float c;
    float s;

    rad = tr_rng_next_double(&sim->main_rand, 30652u) * max_radians
        - tr_rng_next_double(&sim->main_rand, 30652u) * max_radians;
    c = (float)cos(rad);
    s = (float)sin(rad);
    /* UnitY (0, 1) rotated about origin. */
    *x = 0.0f * c - 1.0f * s;
    *y = 0.0f * s + 1.0f * c;
}

static int fire_stardust_javelin(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 float vx, float vy)
{
    int32_t slot;
    int32_t banner;
    tr_tick_projectile_t *proj;
    int rc;
    float cx;
    float cy;

    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    /* Projectile.NewProjectile type 539. NPC.cs 30655.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 73997. */
    rc = tr_projectile_new(sim, cx, cy, vx, vy, 539, 60, 0.0f,
                           sim->world.my_player, 0.0f, (float)npc->who_am_i, 0.0f,
                           &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_096 NewProjectile slot %d NPC.cs 30655", slot);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource NPC parent. Projectile.TML.cs 119-123. */
    proj->original_damage = proj->damage;
    banner = npc_to_banner(npc_banner_id(npc));
    if (banner < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                (int)npc_banner_id(npc));
    /* FindBannerToAssociateTo. Projectile.cs 9381-9387. */
    proj->banner_id_to_respond_to = banner;
    return TR_TICK_OK;
}

int tr_npc_ai_style_096(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num1495;
    float move_speed;
    tr_tick_player_t *pl;
    float desired_x;
    float desired_y;
    float num1496;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_096 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_096 has no checkpoint");
    if (!tr_npc_style96_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=96 NPC.cs 30620",
                                (int)npc->type);

    /* NPC.cs 30622-30624. */
    num1495 = 5.0f;
    move_speed = 0.15f;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_096 target NPC.cs 30625");
    desired_x = entity_center_x(pl->position.x, pl->width)
        - entity_center_x(npc->position.x, npc->width);
    desired_y = entity_center_y(pl->position.y, pl->height)
        - entity_center_y(npc->position.y, npc->height) - 250.0f;
    num1496 = vec2_len(desired_x, desired_y);
    if (num1496 < 20.0f) {
        desired_x = npc->velocity.x;
        desired_y = npc->velocity.y;
    } else if (num1496 < 40.0f) {
        vec2_normalize(&desired_x, &desired_y);
        desired_x *= num1495 * 0.35f;
        desired_y *= num1495 * 0.35f;
    } else if (num1496 < 80.0f) {
        vec2_normalize(&desired_x, &desired_y);
        desired_x *= num1495 * 0.65f;
        desired_y *= num1495 * 0.65f;
    } else {
        vec2_normalize(&desired_x, &desired_y);
        desired_x *= num1495;
        desired_y *= num1495;
    }

    simple_fly_movement(npc, desired_x, desired_y, move_speed);
    npc->rotation = npc->velocity.x * 0.1f;
    npc->ai[0] += 1.0f;
    if (!(npc->ai[0] >= 70.0f))
        return TR_TICK_OK;

    npc->ai[0] = 0.0f;
    if (sim->world.net_mode != 1) {
        float vx = 0.0f;
        float vy = 0.0f;
        /* NPC.cs 30650-30653. Component-wise * (5, 3). Vector2.cs 1119-1123. */
        while (fabsf(vx) < 1.5f) {
            rotated_by_random_unit_y(sim, &vx, &vy);
            vx *= 5.0f;
            vy *= 3.0f;
        }
        rc = fire_stardust_javelin(sim, npc, vx, vy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style96(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 407. NPC.cs 53744-53750. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (type != 407) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-96 type NPC.cs 53744");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 6.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 53748");
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y / num >= count)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
