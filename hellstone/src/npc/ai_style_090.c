/* Exact port of the inline aiStyle 90 body (baby mothron).
 * Oracle: NPC.cs 29752-29942. Census ai_styles.json style=90 type 479.
 * FindFrame: VanillaFindFrame case 479. NPC.cs 54218-54232.
 * Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"

#include <math.h>
#include <string.h>

static const int32_t k_style90_types[] = {
    479
};

int tr_npc_style90_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style90_types) / sizeof(k_style90_types[0]); i++) {
        if (k_style90_types[i] == type)
            return 1;
    }
    return 0;
}

static void fill_solid(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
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

static float vec2_length(float x, float y)
{
    /* FNA Vector2.Length: float mul, then (float)Sqrt. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize: 1f / (float)Sqrt, then *=. Vector2.cs 198-203. */
    float inv = 1.0f / vec2_length(x, y);
    *ox = x * inv;
    *oy = y * inv;
}

static void vec2_div_scalar(float *x, float *y, float divider)
{
    /* FNA Vector2 operator / (scalar): factor = 1 / divider; *= factor. */
    float factor = 1.0f / divider;
    *x *= factor;
    *y *= factor;
}

static void vec2_lerp_toward(float *vx, float *vy, float tx, float ty, float n)
{
    /* (velocity * (n - 1f) + target) / n. FNA * then + then /. */
    float scale = n - 1.0f;
    *vx *= scale;
    *vy *= scale;
    *vx += tx;
    *vy += ty;
    vec2_div_scalar(vx, vy, n);
}

static int style90_solid(tr_tick_sim_t *sim, float x, float y,
                         int32_t width, int32_t height)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    fill_solid(sim, &ctx);
    pos.x = x;
    pos.y = y;
    return tr_collision_solid_collision(&ctx, pos, width, height);
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

static int player_dead_or_inactive(const tr_tick_player_t *pl)
{
    if (!pl)
        return 1;
    if (pl->dead)
        return 1;
    if (!pl->active)
        return 1;
    return 0;
}

static void separate_same_type(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 29768-29780. Loop 200 slots. */
    int32_t i;
    float npc_cx;
    float npc_cy;
    float limit;

    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);
    limit = (float)(npc->width + npc->height);
    for (i = 0; i < 200; i++) {
        tr_tick_npc_t *other;
        float ox;
        float oy;
        float dx;
        float dy;
        float nx;
        float ny;

        if (i == npc->who_am_i)
            continue;
        if (i >= sim->npc_count || i >= TR_TICK_SIM_NPC_CAP)
            continue;
        other = &sim->npcs[i];
        if (!other->active || other->type != npc->type)
            continue;
        ox = entity_center_x(other->position.x, other->width);
        oy = entity_center_y(other->position.y, other->height);
        dx = ox - npc_cx;
        dy = oy - npc_cy;
        if (vec2_length(dx, dy) < limit) {
            vec2_normalize(dx, dy, &nx, &ny);
            nx *= -0.1f;
            ny *= -0.1f;
            npc->velocity.x += nx;
            npc->velocity.y += ny;
            other->velocity.x -= nx;
            other->velocity.y -= ny;
        }
    }
}

int tr_npc_ai_style_090(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    float npc_cx;
    float npc_cy;
    float pl_cx;
    float pl_cy;
    float vx;
    float vy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_090 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_090 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style90_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=90 NPC.cs 29752",
                                (int)type);

    /* NPC.cs 29754-29757.
     * Main.GameModeInfo is an empty schema layout, so restore leaves the
     * default struct (KnockbackToEnemiesMultiplier = 0). */
    npc->no_tile_collide = 0;
    npc->knock_back_resist = 0.4f * 0.0f;
    npc->no_gravity = 1;
    npc->rotation = (npc->rotation * 9.0f + npc->velocity.x * 0.1f) / 10.0f;

    /* NPC.cs 29758-29765. Dust/sound absent. */
    if (!sim->world.eclipse) {
        encourage_despawn(npc, 5);
        npc->velocity.y -= 0.2f;
        if (npc->velocity.y < -8.0f)
            npc->velocity.y = -8.0f;
        npc->no_tile_collide = 1;
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 0.0f || npc->ai[0] == 1.0f)
        separate_same_type(sim, npc);

    /* NPC.cs 29783-29793. */
    pl = player_at(sim, npc->target);
    if (npc->target < 0 || player_dead_or_inactive(pl)) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_090 target NPC.cs 29785");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        if (pl->dead || vec2_length(vx, vy) > 3000.0f)
            npc->ai[0] = -1.0f;
    } else {
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        if (npc->ai[0] > 1.0f && vec2_length(vx, vy) > 1000.0f)
            npc->ai[0] = 1.0f;
    }

    if (npc->ai[0] == -1.0f) {
        /* NPC.cs 29795-29799. FNA (velocity * 9f + (0,-8)) / 10f. */
        float tvx = npc->velocity.x;
        float tvy = npc->velocity.y;
        tvx *= 9.0f;
        tvy *= 9.0f;
        tvx += 0.0f;
        tvy += -8.0f;
        vec2_div_scalar(&tvx, &tvy, 10.0f);
        npc->velocity.x = tvx;
        npc->velocity.y = tvy;
        npc->no_tile_collide = 1;
        npc->dont_take_damage = 1;
    } else if (npc->ai[0] == 0.0f) {
        float len;

        /* NPC.cs 29801-29847. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->sprite_direction = npc->direction;
        if (npc->collide_x) {
            npc->velocity.x *= (0.0f - npc->old_velocity.x) * 0.5f;
            if (npc->velocity.x > 4.0f)
                npc->velocity.x = 4.0f;
            if (npc->velocity.x < -4.0f)
                npc->velocity.x = -4.0f;
        }
        if (npc->collide_y) {
            npc->velocity.y *= (0.0f - npc->old_velocity.y) * 0.5f;
            if (npc->velocity.y > 4.0f)
                npc->velocity.y = 4.0f;
            if (npc->velocity.y < -4.0f)
                npc->velocity.y = -4.0f;
        }

        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_090 target NPC.cs 29822");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        len = vec2_length(vx, vy);
        if (len > 800.0f) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
        } else if (vec2_length(vx, vy) > 200.0f) {
            float num1430;
            float num1431;
            float nx;
            float ny;

            num1430 = 5.5f + vec2_length(vx, vy) / 100.0f + npc->ai[1] / 15.0f;
            num1431 = 40.0f;
            vec2_normalize(vx, vy, &nx, &ny);
            nx *= num1430;
            ny *= num1430;
            vec2_lerp_toward(&npc->velocity.x, &npc->velocity.y, nx, ny, num1431);
        } else if (vec2_length(npc->velocity.x, npc->velocity.y) > 2.0f) {
            npc->velocity.x *= 0.95f;
            npc->velocity.y *= 0.95f;
        } else if (vec2_length(npc->velocity.x, npc->velocity.y) < 1.0f) {
            npc->velocity.x *= 1.05f;
            npc->velocity.y *= 1.05f;
        }

        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 90.0f) {
            npc->ai[1] = 0.0f;
            npc->ai[0] = 2.0f;
        }
    } else if (npc->ai[0] == 1.0f) {
        float num1432;
        float num1433;
        float nx;
        float ny;

        /* NPC.cs 29849-29877. Rest of the body still runs after a 0f reset. */
        npc->collide_x = 0;
        npc->collide_y = 0;
        npc->no_tile_collide = 1;
        npc->knock_back_resist = 0.0f;
        pl = player_at(sim, npc->target);
        if (npc->target < 0 || player_dead_or_inactive(pl)) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            pl = player_at(sim, npc->target);
        }
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_090 target NPC.cs 29854");
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        npc->rotation = (npc->rotation * 9.0f + npc->velocity.x * 0.08f) / 10.0f;
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        if (vec2_length(vx, vy) < 300.0f
            && !style90_solid(sim, npc->position.x, npc->position.y,
                              npc->width, npc->height)) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
        }

        npc->ai[2] += 1.0f / 60.0f;
        num1432 = 5.5f + npc->ai[2] + vec2_length(vx, vy) / 150.0f;
        num1433 = 35.0f;
        vec2_normalize(vx, vy, &nx, &ny);
        nx *= num1432;
        ny *= num1432;
        vec2_lerp_toward(&npc->velocity.x, &npc->velocity.y, nx, ny, num1433);
    } else if (npc->ai[0] == 2.0f) {
        float num1434;
        float num1435;
        float nx;
        float ny;

        /* NPC.cs 29879-29912. */
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        npc->rotation = (npc->rotation * 7.0f + npc->velocity.x * 0.1f) / 8.0f;
        npc->knock_back_resist = 0.0f;
        npc->no_tile_collide = 1;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_090 target NPC.cs 29889");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        vy -= 8.0f;
        num1434 = 9.0f;
        num1435 = 8.0f;
        vec2_normalize(vx, vy, &nx, &ny);
        nx *= num1434;
        ny *= num1434;
        vec2_lerp_toward(&npc->velocity.x, &npc->velocity.y, nx, ny, num1435);
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] > 10.0f) {
            npc->velocity.x = nx;
            npc->velocity.y = ny;
            if (npc->velocity.x < 0.0f)
                npc->direction = -1;
            else
                npc->direction = 1;
            npc->ai[0] = 2.1f;
            npc->ai[1] = 0.0f;
        }
    } else {
        int32_t num1436;

        if (npc->ai[0] != 2.1f)
            return TR_TICK_OK;

        /* NPC.cs 29918-29940. */
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        npc->velocity.x *= 1.01f;
        npc->velocity.y *= 1.01f;
        npc->knock_back_resist = 0.0f;
        npc->no_tile_collide = 1;
        npc->ai[1] += 1.0f;
        num1436 = 45;
        if (npc->ai[1] > (float)num1436) {
            if (!style90_solid(sim, npc->position.x, npc->position.y,
                               npc->width, npc->height)) {
                npc->ai[0] = 0.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
            } else if (npc->ai[1] > (float)(num1436 * 2)) {
                npc->ai[0] = 1.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style90(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num62;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (npc->type != 479) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-90 type NPC.cs 54218");
    }
    /* VanillaFindFrame baby mothron. NPC.cs 54218-54232. */
    npc->frame_counter += 1.0;
    num62 = 4;
    if (npc->frame_counter < (double)num62)
        npc->frame.y = 0;
    else if (npc->frame_counter < (double)(num62 * 2))
        npc->frame.y = num;
    else if (npc->frame_counter < (double)(num62 * 3))
        npc->frame.y = num * 2;
    else if (npc->frame_counter < (double)(num62 * 4 - 1))
        npc->frame.y = num;
    else
        npc->frame_counter = 0.0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
