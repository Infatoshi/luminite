/* Exact port of Projectile.VanillaAI aiStyle 11 (ProjAIStyleID.FloatFollow).
 * Oracle: Projectile.cs 18122-18223 inline body.
 * Census ai_styles.json projectile style=11 types 18, 72, 86, 87.
 *
 * Supported types: 18 (Shadow Orb), 72 (Blue Fairy), 86 (Red Fairy), 87
 * (Green Fairy). Other style-11 types fail closed. Lighting.AddLight is
 * ProjLight in Update (presentation). Dust.NewDust screen-culls before RNG;
 * Main.rand.Next(6) at Projectile.cs 18141 still runs for fairy types.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style11_types[] = { 18, 72, 86, 87 };

int tr_projectile_style11_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style11_types) / sizeof(k_style11_types[0]); i++) {
        if (k_style11_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    /* Microsoft.Xna.Framework.Rectangle.Intersects. */
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1051. */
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

int tr_projectile_ai_style_011(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag5;
    tr_tick_player_t *pl;
    float num115;
    float num116;
    float num117;
    int32_t num118;
    int32_t num119;
    float num120;
    float num121;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 11 has no sim");
    if (!tr_projectile_style11_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 11 type=%d Projectile.cs 18122",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 11 owner=%d Projectile.cs 18159",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];

    /* Projectile.cs 18124. */
    flag5 = proj->type == 72 || proj->type == 86 || proj->type == 87;
    if (flag5) {
        /* Projectile.cs 18125-18152. */
        if (proj->velocity.x > 0.0f)
            proj->sprite_direction = -1;
        else if (proj->velocity.x < 0.0f)
            proj->sprite_direction = 1;

        proj->rotation = proj->velocity.x * 0.1f;
        proj->frame_counter++;
        if (proj->frame_counter >= 4) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame >= 4)
            proj->frame = 0;

        if (tr_rng_next_max(&sim->main_rand, 6, 18141u) == 0) {
            /* Dust.NewDust is presentation; screen-cull before RNG.
             * Shader.GetSecondaryShader is presentation. Projectile.cs
             * 18148-18151. */
            if (dust_on_screen(sim, proj->position)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented aiStyle 11 Dust.NewDust on-screen Projectile.cs 18148");
            }
        }
    } else {
        /* Projectile.cs 18154-18156. Type 18. */
        proj->rotation += 0.02f;
    }

    /* Projectile.cs 18158-18172. Refresh timeLeft while the matching
     * light-pet flag is set. */
    if (proj->type == 72) {
        if (pl->blue_fairy)
            proj->time_left = 2;
    } else if (proj->type == 86) {
        if (pl->red_fairy)
            proj->time_left = 2;
    } else if (proj->type == 87) {
        if (pl->green_fairy)
            proj->time_left = 2;
    } else if (proj->type == 18 && pl->light_orb) {
        proj->time_left = 2;
    }

    if (!pl->dead) {
        /* Projectile.cs 18174-18218. */
        num115 = 3.0f;
        if (flag5)
            num115 = 6.0f;

        num116 = pl->position.x + (float)(pl->width / 2)
            - (proj->position.x + (float)proj->width * 0.5f);
        num117 = pl->position.y + (float)(pl->height / 2)
            - (proj->position.y + (float)proj->height * 0.5f);
        num118 = 800;
        num119 = 70;
        if (proj->type == 18) {
            if (pl->control_up) {
                num117 = pl->position.y - 40.0f
                    - (proj->position.y + (float)proj->height * 0.5f);
                num116 -= 6.0f;
                num119 = 4;
            } else if (pl->control_down) {
                num117 = pl->position.y + (float)pl->height + 40.0f
                    - (proj->position.y + (float)proj->height * 0.5f);
                num116 -= 6.0f;
                num119 = 4;
            }
        }
        if (flag5)
            num119 = 50;

        /* Projectile.cs 18200-18201. Duplicate Sqrt. */
        num120 = (float)sqrt((double)(num116 * num116 + num117 * num117));
        num120 = (float)sqrt((double)(num116 * num116 + num117 * num117));
        if (num120 > (float)num118) {
            proj->position.x = pl->position.x + (float)(pl->width / 2)
                - (float)(proj->width / 2);
            proj->position.y = pl->position.y + (float)(pl->height / 2)
                - (float)(proj->height / 2);
        } else if (num120 > (float)num119) {
            num121 = num120 - (float)num119;
            num120 = num115 / num120;
            num116 *= num120;
            num117 *= num120;
            proj->velocity.x = num116;
            proj->velocity.y = num117;
            if (flag5 && vec_len(proj->velocity) > num121) {
                tr_tick_vec2_t n = vec_safe_norm(proj->velocity);
                proj->velocity.x = n.x * num121;
                proj->velocity.y = n.y * num121;
            }
        } else {
            proj->velocity.x = 0.0f;
            proj->velocity.y = 0.0f;
        }
    } else {
        /* Projectile.cs 18220-18221. Kill does not return from VanillaAI. */
        return tr_projectile_kill(sim, proj);
    }
    return TR_TICK_OK;
}
