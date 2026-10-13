/* Exact port of Projectile.AI_153_ToiletPop.
 * Oracle: Projectile.cs 28692-28694 dispatch and body 36753-36788.
 * Census ai_styles.json projectile style=153 type 733 (ToiletEffect).
 *
 * Supported type: 733. Unknown types fail closed. Dust.NewDust screen-culls
 * before RNG (Dust.cs 161-165); culled NewDustDirect still writes dummy
 * slot 6000. Gore.NewGore runs at netMode 0. PlaySound / Lighting are
 * absent from this body. Kill has no type-733 visual arm.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static float f32_neg_abs(float x)
{
    /* C# `0f - Math.Abs(x)`. 0-0 is +0; unary-minus of +0 is -0. */
    float a = fabsf(x);
    float ny;
    uint32_t bits;

    ny = 0.0f - a;
    memcpy(&bits, &ny, sizeof(bits));
    if (bits == 0x80000000u) {
        bits = 0;
        memcpy(&ny, &bits, sizeof(ny));
    }
    return ny;
}

static const int32_t k_style153_types[] = { 733 };

int tr_projectile_style153_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style153_types) / sizeof(k_style153_types[0]); i++) {
        if (k_style153_types[i] == type)
            return 1;
    }
    return 0;
}



static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float hw, float hh,
                                            uint32_t site)
{
    /* Utils.NextVector2Circular. Utils.cs 762-763. */
    float two_pi;
    float ang;
    float mag;
    double rad;
    tr_tick_vec2_t v;

    two_pi = (float)3.14159265358979323846 * 2.0f;
    ang = two_pi * rng_next_float(sim, site);
    mag = rng_next_float(sim, site);
    rad = (double)ang;
    v.x = (float)cos(rad) * hw * mag;
    v.y = (float)sin(rad) * hh * mag;
    return v;
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 73-74. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}



static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_index)
{
    tr_tick_gore_t *g;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;
    int32_t tx;
    int32_t ty;

    /* Gore.NewGore. Gore.cs 1092-1260. netMode 2 returns 600 before RNG;
     * identity netMode is 0, so the body runs. ChildSafety.Disabled is true. */
    if (out_index)
        *out_index = 600;
    if (tr_tick_cosmetic_server(sim)) /* Gore.cs 1094; abort tapes, oracle 0123 */
        return TR_TICK_OK;
    if (type <= 0)
        return TR_TICK_OK;
    num = 600;
    for (i = 0; i < 600; i++) {
        /* First inactive slot, read from the typed sim->gores pool. */
        if (!sim->gores[i].active) {
            num = i;
            break;
        }
    }
    if (num == 600) {
        if (out_index)
            *out_index = 600;
        return TR_TICK_OK;
    }
    g = tr_tick_gore_slot(sim, num);
    g->frame_padding_x = 2;
    g->frame_padding_y = 2;
    g->frame_column_count = 1;
    g->frame_row_count = 1;
    g->frame_current_column = 0;
    g->frame_current_row = 0;
    g->frame_counter = 0;
    g->behind_tiles = 0;
    g->light = 0.0f;
    g->position[0] = x;
    g->position[1] = y;
    dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    vy -= (float)dy * 0.1f;
    vx += (float)dx * 0.1f;
    g->velocity[0] = vx;
    g->velocity[1] = vy;
    g->type = type;
    g->active = 1;
    g->alpha = 0;
    g->rotation = 0.0f;
    g->scale = scale;
    /* Gore.cs 1141-1151. Types 580-582 take the sticky/timeLeft arm. */
    if (type == 61 || type == 62 || type == 63) {
        g->sticky = 0;
    } else {
        g->sticky = 1;
        g->time_left = 600;
    }
    g->draw_offset[0] = 0.0f;
    g->draw_offset[1] = 0.0f;
    g->real_type = 0;

    /* Gore.DeactivateIfOutsideOfWorld. Gore.cs 245-258.
     * ToTileCoordinates is (int)x >> 4. Utils.cs 1035. */
    tx = tr_f32_to_i32(x) >> 4;
    ty = tr_f32_to_i32(y) >> 4;
    if (tx < 0 || ty < 0 || tx >= sim->world.max_tiles_x
        || ty >= sim->world.max_tiles_y) {
        g->active = 0;
        if (out_index)
            *out_index = 600;
        return TR_TICK_OK;
    }
    if (out_index)
        *out_index = num;
    return TR_TICK_OK;
}

static int gore_abs_y(tr_tick_sim_t *sim, int32_t index)
{
    /* Projectile.cs 36786. 0f - Math.Abs so +0 stays +0. */
    tr_tick_gore_t *g;

    g = tr_tick_gore_slot(sim, index);
    if (!g)
        return TR_TICK_OK;
    g->velocity[1] = f32_neg_abs(g->velocity[1]);
    return TR_TICK_OK;
}

static int toilet_dust(tr_tick_sim_t *sim, tr_tick_vec2_t center, int32_t times)
{
    int i;
    int rc;

    /* Projectile.cs 36776-36782. Dust.NewDustDirect(center, 3, 6, 216, 0,
     * speedY -2); a culled dust writes the Main.dust[6000] dummy. */
    for (i = 0; i < times; i++) {
        int32_t ds = 6000;
        float vx = 0.0f, vy = 0.0f, px = 0.0f, py = 0.0f;

        rc = tr_npc_dust_new(sim, center.x, center.y, 3, 6, 216, 0.0f, -2.0f, 0, 0, 0, 0, 0,
                             1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc != TR_TICK_OK)
            return rc;
        vx *= 0.5f;
        vy = f32_neg_abs(vy);
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", px - vx, py - vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int toilet_gore(tr_tick_sim_t *sim, tr_tick_vec2_t center)
{
    tr_tick_vec2_t circ;
    int32_t type;
    int32_t idx;
    int rc;

    /* Projectile.cs 36785. Args evaluate left to right: NextVector2Circular
     * then Next(580, 583), then NewGore. */
    circ = next_vector2_circular(sim, 1.0f, 1.0f, 36785u);
    type = tr_rng_next_range(&sim->main_rand, 580, 583, 36785u);
    idx = 600;
    rc = gore_new(sim, center.x, center.y, circ.x, -3.0f + circ.y, type, 1.0f,
                  &idx);
    if (rc != TR_TICK_OK)
        return rc;
    return gore_abs_y(sim, idx);
}

int tr_projectile_ai_style_153(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t center;
    int32_t num;
    int32_t num2;
    int32_t j;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 153 has no sim");
    if (!tr_projectile_style153_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_153 type=%d Projectile.cs 36753",
                                (int)proj->type);
    }

    /* Projectile.cs 36755-36773. */
    center = proj_center(proj);
    num = 0;
    num2 = 0;
    if (proj->ai[0] == 0.0f) {
        num = 6;
        num2 = 1;
    } else {
        if (!(proj->ai[0] <= 10.0f))
            return tr_projectile_kill(sim, proj);
        if (tr_rng_next_max(&sim->main_rand, 5, 36769u) == 0)
            num2 = 1;
        num = 2;
    }

    /* Projectile.cs 36775-36787. */
    proj->ai[0] += 1.0f;
    rc = toilet_dust(sim, center, num);
    if (rc != TR_TICK_OK)
        return rc;
    for (j = 0; j < num2; j++) {
        rc = toilet_gore(sim, center);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
