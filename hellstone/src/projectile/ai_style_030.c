/* Exact port of Projectile.VanillaAI aiStyle 30 (mushroom spores).
 * Oracle: Projectile.cs 19812-19906 inline body. Census ai_styles.json
 * projectile style=30. Kill visuals at Projectile.cs 53846-53854 (type 335).
 *
 * Supported types: 131 (Mushroom Spore), 335 (Flower Petal). Type 907
 * (Daybreak shard) fail-closed. Dust.NewDust is real;
 * PlaySound is skipped under Main.dedServ. Type 131 has tileCollide false
 * and expires via alpha; type 335 collides and kills through the Update
 * shell default OnTileCollide.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style30_types[] = { 131, 335 };

int tr_projectile_style30_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style30_types) / sizeof(k_style30_types[0]); i++) {
        if (k_style30_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

int tr_projectile_ai_style_030_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int n;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 30 Kill has no sim");
    if (!tr_projectile_style30_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 30 type=%d Projectile.cs 53846",
                                (int)proj->type);
    }

    /* Type 131 has no Kill visual branch. Projectile.cs 50708. */
    if (proj->type == 131)
        return TR_TICK_OK;

    /* Projectile.cs 53846-53854. PlaySound skipped under dedServ. */
    for (n = 0; n < 20; n++) {
        int32_t ds;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 90 - tr_f32_to_i32(proj->ai[1]), 0.0f, 0.0f, 0, 0, 0,
                             0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style30_type335(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num269;
    int32_t n_next;
    int32_t len_i;
    int rc;
    float len;

    /* Projectile.cs 19851-19897. */
    num269 = tr_f32_to_i32(proj->ai[1]);
    proj->frame = num269;
    if (proj->ai[0] < 0.0f) {
        proj->velocity.y += 0.25f;
        if (proj->velocity.y > 14.0f)
            proj->velocity.y = 14.0f;
    } else {
        len = vec_len(proj->velocity);
        len_i = tr_f32_to_i32(len);
        n_next = 8 - len_i;
        if (n_next < 4)
            n_next = 4;
        if (tr_rng_next_max(&sim->main_rand, n_next, 19859u) == 0) {
            /* Projectile.cs 19860-19878. */
            uint8_t cr = 255, cg = 255, cb = 255;
            int32_t ds;

            if (num269 == 0) {
                cg = 100;
                cb = 100;
            } else if (num269 == 1) {
                cr = 100;
                cb = 100;
            } else if (num269 == 2) {
                cr = 100;
                cg = 100;
            } else if (num269 == 3) {
                cb = 100;
            }
            rc = tr_npc_dust_new(sim, proj->position.x + 5.0f, proj->position.y + 5.0f,
                                 proj->width - 10, proj->height - 10, 43, 0.0f, 0.0f, 254, cr,
                                 cg, cb, 255, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * 0.75f,
                                          proj->velocity.y * 0.75f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->velocity.x *= 0.95f;
        proj->velocity.y *= 0.95f;
    }

    len = vec_len(proj->velocity);
    if (proj->ai[0] >= 0.0f && len < 0.25f) {
        if (proj->velocity.x != 0.0f || proj->velocity.y != 0.0f) {
            proj->velocity.x = 0.0f;
            proj->velocity.y = 0.0f;
            if (sim->world.net_mode != 1) {
                proj->ai[0] = 50.0f;
                proj->net_update = 1;
            }
        }
        proj->ai[0] -= 1.0f;
    }

    proj->local_ai[0] += 1.0f;
    proj->rotation = (float)sin((double)(proj->local_ai[0] / 10.0f));
    return TR_TICK_OK;
}

int tr_projectile_ai_style_030(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 30 has no sim");
    if (!tr_projectile_style30_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 30 type=%d Projectile.cs 19812",
                                (int)proj->type);
    }

    if (proj->type == 907) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 30 type=907 Projectile.cs 19814");
    }
    if (proj->type == 335)
        return style30_type335(sim, proj);

    /* Projectile.cs 19899-19905. Mushroom Spore 131 default arm. */
    proj->velocity.x *= 0.8f;
    proj->velocity.y *= 0.8f;
    proj->rotation += 0.2f;
    proj->alpha += 4;
    if (proj->alpha >= 255) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
