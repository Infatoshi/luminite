/* Exact port of the inline aiStyle 71 body (sharkron).
 * Oracle: NPC.cs 25314-25412. Census ai_styles.json style=71.
 * Types 372 Sharkron and 373 Sharkron2. Tile-hit death (HitEffect) stays
 * fail-closed until a death fixture. SoundEngine is presentation. */

#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"

#include <math.h>
#include <string.h>

static const int32_t k_style71_types[] = {
    372, 373
};

int tr_npc_style71_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style71_types) / sizeof(k_style71_types[0]); i++) {
        if (k_style71_types[i] == type)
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
    /* Entity.Center. Entity.cs 75-78. width/2 is integer division. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * val;
    *out_y = y * val;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static int style71_solid(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    return tr_collision_solid_collision(&ctx, pos, npc->width, npc->height);
}

int tr_npc_ai_style_071(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t num1063;
    int need_target;
    int rc;
    int32_t ti;
    tr_tick_player_t *pl;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_071 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_071 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style71_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=71 NPC.cs 25314",
                                (int)type);

    /* NPC.cs 25316. */
    npc->no_tile_collide = 1;
    num1063 = 90;

    /* NPC.cs 25318-25322. */
    need_target = 0;
    ti = npc->target;
    if (ti < 0 || ti == 255)
        need_target = 1;
    else {
        pl = player_at(sim, ti);
        if (!pl || pl->dead)
            need_target = 1;
    }
    if (need_target) {
        rc = tr_npc_target_closest(sim, npc, 0);
        if (rc != TR_TICK_OK)
            return rc;
        npc->direction = 1;
        npc->net_update = 1;
    }

    if (npc->ai[0] == 0.0f) {
        float num1064;
        float num1065;
        float num1066;
        double c;
        float vx;
        float vy;
        float nx;
        float ny;

        /* NPC.cs 25324-25330. `_ = type; _ = 372;` is a discarded compare. */
        npc->ai[1] += 1.0f;
        npc->no_gravity = 1;
        npc->dont_take_damage = 1;
        npc->velocity.y = npc->ai[3];
        if (type == 373) {
            /* NPC.cs 25331-25351. */
            num1064 = (float)3.14159265358979323846 / 30.0f;
            num1065 = npc->ai[2];
            num1066 = (float)(cos((double)(num1064 * npc->local_ai[1])) - 0.5)
                * num1065;
            npc->position.x -= num1066 * (float)(-npc->direction);
            npc->local_ai[1] += 1.0f;
            num1066 = (float)(cos((double)(num1064 * npc->local_ai[1])) - 0.5)
                * num1065;
            npc->position.x += num1066 * (float)(-npc->direction);
            c = cos((double)(num1064 * npc->local_ai[1]));
            if (fabs(c - 0.5) > 0.25)
                npc->sprite_direction = (!(c - 0.5 >= 0.0)) ? 1 : (-1);
            npc->rotation = npc->velocity.y * (float)npc->sprite_direction * 0.1f;
            if ((double)npc->rotation < -0.2)
                npc->rotation = -0.2f;
            if ((double)npc->rotation > 0.2)
                npc->rotation = 0.2f;
            npc->alpha -= 6;
            if (npc->alpha < 0)
                npc->alpha = 0;
        }

        if (npc->ai[1] >= (float)num1063) {
            /* NPC.cs 25354-25370. PlaySound is presentation. NPC.cs 25360. */
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            if (!style71_solid(sim, npc))
                npc->ai[1] = 1.0f;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->sprite_direction = npc->direction;
            ti = npc->target;
            pl = player_at(sim, ti);
            if (!pl)
                pl = player_at(sim, 0);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_071 missing player NPC.cs 25363");
            vx = entity_center_x(pl->position.x, pl->width)
                - entity_center_x(npc->position.x, npc->width);
            vy = entity_center_y(pl->position.y, pl->height)
                - entity_center_y(npc->position.y, npc->height);
            vec2_normalize(vx, vy, &nx, &ny);
            npc->velocity.x = nx * 16.0f;
            npc->velocity.y = ny * 16.0f;
            npc->rotation = vec2_to_rotation(npc->velocity.x, npc->velocity.y);
            if (npc->direction == -1)
                npc->rotation += (float)3.14159265358979323846;
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }

    /* NPC.cs 25373-25375. */
    if (npc->ai[0] != 1.0f)
        return TR_TICK_OK;

    /* NPC.cs 25377-25411. */
    npc->no_gravity = 1;
    if (!style71_solid(sim, npc)) {
        if (npc->ai[1] < 1.0f)
            npc->ai[1] = 1.0f;
    } else {
        npc->alpha -= 15;
        if (npc->alpha < 150)
            npc->alpha = 150;
    }

    if (npc->ai[1] >= 1.0f) {
        npc->alpha -= 60;
        if (npc->alpha < 0)
            npc->alpha = 0;
        npc->dont_take_damage = 0;
        npc->ai[1] += 1.0f;
        if (style71_solid(sim, npc)) {
            /* PlaySound is presentation. NPC.cs 25396-25397.
             * HitEffect type 372/373. NPC.cs 25399 / 68320-68337. */
            int hrc;

            npc->life = 0;
            hrc = tr_npc_combat_hit_effect(sim, npc);
            if (hrc != TR_TICK_OK)
                return hrc;
            npc->active = 0;
            return TR_TICK_OK;
        }
    }

    if (npc->ai[1] >= 60.0f)
        npc->no_gravity = 0;

    npc->rotation = vec2_to_rotation(npc->velocity.x, npc->velocity.y);
    if (npc->direction == -1)
        npc->rotation += (float)3.14159265358979323846;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style71(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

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
    if (!tr_npc_style71_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-71 type NPC.cs 54824");
    }
    /* VanillaFindFrame types 371/372/373. NPC.cs 54823-54827. */
    npc->frame.y = num;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
