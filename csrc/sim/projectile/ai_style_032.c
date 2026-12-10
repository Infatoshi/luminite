/* Exact port of Projectile.VanillaAI aiStyle 32 (ProjAIStyleID.BeachBall).
 * Oracle: Projectile.cs 19997-20095 inline body, OnTileCollide 14569-14584.
 * Census ai_styles.json projectile style=32 types 155.
 *
 * Supported type: Beach Ball (155). Unknown types fail closed. Dust, gore,
 * sound, and Main.NewText are presentation; dedServ plus the Dust.NewDust
 * screen cull skip them before RNG. The player/projectile kick loop has no
 * RNG. Kill drops item 859 when velocity hits zero.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style32_types[] = { 155 };

int tr_projectile_style32_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style32_types) / sizeof(k_style32_types[0]); i++) {
        if (k_style32_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v)
{
    /* Vector2.SafeNormalize(Vector2.Zero). */
    tr_tick_vec2_t z;
    float len;

    z.x = 0.0f;
    z.y = 0.0f;
    if (v.x == 0.0f && v.y == 0.0f)
        return z;
    if (v.x != v.x || v.y != v.y)
        return z;
    len = vec_len(v);
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    z.x = v.x * (1.0f / len);
    z.y = v.y * (1.0f / len);
    return z;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    /* Rectangle.Intersects. Entity.Hitbox is (int)position, width, height. */
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static void kick_from_entity(tr_tick_projectile_t *proj, int32_t dir,
                             tr_tick_vec2_t ent_vel)
{
    tr_tick_vec2_t n;

    /* Projectile.cs 20006-20028 and 20037-20058. */
    proj->ai[0] = 0.0f;
    proj->velocity.y = -4.5f;
    if (proj->velocity.x > 2.0f)
        proj->velocity.x = 2.0f;
    if (proj->velocity.x < -2.0f)
        proj->velocity.x = -2.0f;
    proj->velocity.x = (proj->velocity.x + (float)dir * 1.75f) / 2.0f;
    proj->velocity.x += ent_vel.x * 3.0f;
    proj->velocity.y += ent_vel.y;
    if (proj->velocity.x > 6.0f)
        proj->velocity.x = 6.0f;
    if (proj->velocity.x < -6.0f)
        proj->velocity.x = -6.0f;
    if (vec_len(proj->velocity) > 16.0f) {
        n = vec_safe_norm(proj->velocity);
        proj->velocity.x = n.x * 16.0f;
        proj->velocity.y = n.y * 16.0f;
    }
    proj->net_update = 1;
    proj->ai[1] += 1.0f;
}

int tr_projectile_ai_style_032(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t rx;
    int32_t ry;
    int32_t i;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 32 has no sim");
    if (!tr_projectile_style32_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 32 type=%d Projectile.cs 19997",
                                (int)proj->type);
    }

    /* Projectile.cs 19998-19999. */
    proj->time_left = 10;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 20.0f) {
        /* Projectile.cs 20001-20002. */
        proj->ai[0] = 18.0f;
        rx = tr_f32_to_i32(proj->position.x);
        ry = tr_f32_to_i32(proj->position.y);
        /* Projectile.cs 20003-20029. Main.player length is 255. */
        for (i = 0; i < 255; i++) {
            tr_tick_player_t *pl;
            if (i >= sim->player_count)
                continue;
            pl = &sim->players[i];
            if (!pl->active)
                continue;
            if (rect_intersects(rx, ry, proj->width, proj->height,
                                tr_f32_to_i32(pl->position.x),
                                tr_f32_to_i32(pl->position.y),
                                pl->width, pl->height))
                kick_from_entity(proj, pl->direction, pl->velocity);
        }
        /* Projectile.cs 20031-20060. Main.projectile length is 1000. */
        for (i = 0; i < 1000; i++) {
            tr_tick_projectile_t *other;
            if (i == proj->who_am_i)
                continue;
            if (i >= sim->projectile_count)
                continue;
            other = &sim->projectiles[i];
            if (!other->active)
                continue;
            if (rect_intersects(rx, ry, proj->width, proj->height,
                                tr_f32_to_i32(other->position.x),
                                tr_f32_to_i32(other->position.y),
                                other->width, other->height))
                kick_from_entity(proj, other->direction, other->velocity);
        }
    }

    /* Projectile.cs 20063-20064. */
    if (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 20066. */
    proj->rotation += 0.02f * proj->velocity.x;
    if (proj->velocity.y == 0.0f)
        proj->velocity.x *= 0.98f;
    else if (proj->wet)
        proj->velocity.x *= 0.99f;
    else
        proj->velocity.x *= 0.995f;

    /* Projectile.cs 20074-20075. Double compare matches the oracle. */
    if ((double)proj->velocity.x > -0.03 && (double)proj->velocity.x < 0.03)
        proj->velocity.x = 0.0f;

    if (proj->wet) {
        /* Projectile.cs 20077-20087. */
        proj->ai[1] = 0.0f;
        if (proj->velocity.y > 0.0f)
            proj->velocity.y *= 0.95f;
        proj->velocity.y -= 0.1f;
        if (proj->velocity.y < -4.0f)
            proj->velocity.y = -4.0f;
        if (proj->velocity.x == 0.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        /* Projectile.cs 20090. */
        proj->velocity.y += 0.1f;
    }

    /* Projectile.cs 20093-20094. */
    if (proj->velocity.y > 10.0f)
        proj->velocity.y = 10.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_032_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "aiStyle 32 collide has no sim");
    if (!tr_projectile_style32_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 32 type=%d Projectile.cs 14569",
                                (int)proj->type);
    }

    /* Projectile.cs 14570-14576. Main.NewText / BroadcastChatMessage are
     * presentation and consume no RNG. Fixtures keep ai[1] <= 10. */
    if (proj->ai[1] > 10.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented BallBounceResult chat Projectile.cs 14570");
    }

    /* Projectile.cs 14578-14583. */
    proj->ai[1] = 0.0f;
    if (proj->velocity.x != last.x)
        proj->velocity.x = last.x * -0.6f;
    if (proj->velocity.y != last.y && last.y > 2.0f)
        proj->velocity.y = last.y * -0.6f;
    return TR_TICK_OK;
}
