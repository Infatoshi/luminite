/* Exact port of Projectile.VanillaAI aiStyle 40 (Leaf).
 * Oracle: Projectile.cs 20707-20745 inline body. Kill visuals at
 * Projectile.cs 54054-54058. Census ai_styles.json projectile style=40.
 *
 * Supported type: 206 (Leaf). Other types fail closed. Dust.NewDust
 * screen-culls before RNG; PlaySound is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style40_types[] = { 206 };

int tr_projectile_style40_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style40_types) / sizeof(k_style40_types[0]); i++) {
        if (k_style40_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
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

int tr_projectile_ai_style_040(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float speed;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 40 has no sim");
    if (!tr_projectile_style40_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 40 type=%d Projectile.cs 20707",
                                (int)proj->type);
    }

    /* Projectile.cs 20708-20714. */
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] > 3.0f) {
        proj->local_ai[0] = 100.0f;
        proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }

    /* Projectile.cs 20716-20723. */
    proj->frame_counter++;
    if (proj->frame_counter >= 3) {
        proj->frame++;
        proj->frame_counter = 0;
    }
    if (proj->frame >= 5)
        proj->frame = 0;

    /* Projectile.cs 20725-20732. */
    proj->velocity.x += proj->ai[0];
    proj->velocity.y += proj->ai[1];
    proj->local_ai[1] += 1.0f;
    if (proj->local_ai[1] == 50.0f) {
        int32_t n;
        proj->local_ai[1] = 51.0f;
        n = tr_rng_next_range(&sim->main_rand, -100, 101, 20730u);
        proj->ai[0] = (float)n * 6e-05f;
        n = tr_rng_next_range(&sim->main_rand, -100, 101, 20731u);
        proj->ai[1] = (float)n * 6e-05f;
    }

    /* Projectile.cs 20734-20742. Two independent clamps, not else-if. */
    speed = fabsf(proj->velocity.x) + fabsf(proj->velocity.y);
    if (speed > 16.0f) {
        proj->velocity.x *= 0.95f;
        proj->velocity.y *= 0.95f;
    }
    speed = fabsf(proj->velocity.x) + fabsf(proj->velocity.y);
    if (speed < 12.0f) {
        proj->velocity.x *= 1.05f;
        proj->velocity.y *= 1.05f;
    }

    /* Projectile.cs 20744. 3.14f is the source literal, not PI. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + 3.14f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_040_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    /* Projectile.cs 54054-54058. PlaySound skipped under Main.dedServ.
     * Five NewDust(type 40) with no post-writes. Off-screen culls before
     * RNG; on-screen is fail-closed. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 40 Kill has no sim");
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen Projectile.cs 54057");
    }
    return TR_TICK_OK;
}
