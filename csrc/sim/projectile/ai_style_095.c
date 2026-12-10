/* Exact port of Projectile.VanillaAI aiStyle 95 (ProjAIStyleID.ToxicBubble).
 * Oracle: Projectile.cs 25224-25255 inline body. Census ai_styles.json
 * projectile style=95. Kill visuals at Projectile.cs 52967-52978.
 *
 * Supported type: 523 (Toxic Bubble). Unknown types fail closed.
 * Dust.NewDust screen-culls before RNG; PlaySound is skipped under
 * Main.dedServ. Dummy-slot writes after a culled NewDust still run, as
 * do the Main.rand draws that build the dummy velocity. Tile Kill uses
 * the Update shell default OnTileCollide (10x10 collide box at
 * Projectile.cs 13795).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style95_types[] = { 523 };

int tr_projectile_style95_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style95_types) / sizeof(k_style95_types[0]); i++) {
        if (k_style95_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* Vector2.Normalize. FNA Vector2.cs 198-203. Zero becomes NaN. */
    float val = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    v.x *= val;
    v.y *= val;
    return v;
}

int tr_projectile_ai_style_095_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int n;
    tr_tick_vec2_t vel;
    float mag;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 95 Kill has no sim");
    if (!tr_projectile_style95_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 95 type=%d Projectile.cs 52967",
                                (int)proj->type);
    }

    /* Projectile.cs 52967-52978. PlaySound skipped under Main.dedServ. */
    for (n = 0; n < 25; n++) {
        int32_t ds = 6000;
        float px = 0.0f, py = 0.0f;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 256, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", (px + proj->position.x) / 2.0f,
                                      (py + proj->position.y) / 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
        vel.x = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52973u);
        vel.y = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52973u);
        vel = vec_normalize(vel);
        mag = (float)tr_rng_next_range(&sim->main_rand, 1, 30, 52976u) * 0.1f;
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vel.x * mag, vel.y * mag);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_i32(sim, ds, "alpha", proj->alpha);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_095(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 95 has no sim");
    if (!tr_projectile_style95_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 95 type=%d Projectile.cs 25225",
                                (int)proj->type);
    }

    /* Projectile.cs 25226-25233. */
    if (proj->local_ai[0] > 2.0f) {
        proj->alpha -= 20;
        if (proj->alpha < 100)
            proj->alpha = 100;
    } else {
        proj->local_ai[0] += 1.0f;
    }

    /* Projectile.cs 25235-25243. */
    if (proj->ai[0] > 30.0f) {
        if (proj->velocity.y > -8.0f)
            proj->velocity.y -= 0.05f;
        proj->velocity.x *= 0.98f;
    } else {
        proj->ai[0] += 1.0f;
    }

    /* Projectile.cs 25245-25254. */
    proj->rotation = proj->velocity.x * 0.1f;
    if (proj->wet) {
        if (proj->velocity.y > 0.0f)
            proj->velocity.y *= 0.98f;
        if (proj->velocity.y > -8.0f)
            proj->velocity.y -= 0.2f;
        proj->velocity.x *= 0.94f;
    }
    return TR_TICK_OK;
}
