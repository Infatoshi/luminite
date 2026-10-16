/* Exact port of the inline aiStyle 99 body (solar fragment).
 * Oracle: NPC.cs 31038-31097. Census ai_styles.json style=99 SolarFragment.
 * Type 519 Solar Fragment. Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style99_types[] = {
    519
};

int tr_npc_style99_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style99_types) / sizeof(k_style99_types[0]); i++) {
        if (k_style99_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static float vec2_length(float x, float y)
{
    /* Vector2.Length. FNA Vector2.cs 180. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* Vector2.Normalize. FNA Vector2.cs 712-717. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * val;
    *oy = y * val;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center.X. Entity.cs 75-77. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}



/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */








static int style99_spawn_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 31067-31077 (real dust, critters lane). */
    int k, rc;
    npc->local_ai[0] = 1.0f;
    for (k = 0; k < 13; k++) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 6,
                             npc->velocity.x * 0.5f, npc->velocity.y * 0.5f, 90, 0, 0, 0, 0,
                             2.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 4.0f, 4.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style99_trail_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 31079-31096 (real dust, critters lane). */
    int k, rc;
    for (k = 0; k < 3; k++) {
        int32_t ds = 6000;
        if (!(tr_rng_next_max(&sim->main_rand, 3, 31080u) < 2))
            continue;
        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 6,
                             npc->velocity.x * 0.5f, npc->velocity.y * 0.5f, 90, 0, 0, 0, 0,
                             2.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 6, 31086u) == 0) {
            rc = tr_npc_dust_scale_velocity(sim, ds, 30.0f, 30.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 0);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        } else {
            /* DirectionFrom(position) * velocity.Length(). Entity.cs 182. */
            float px, py, vx, vy, nx, ny, len;
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc != TR_TICK_OK)
                return rc;
            vec2_normalize(npc_center_x(npc) - px, npc_center_y(npc) - py, &nx, &ny);
            len = vec2_length(vx, vy);
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx * len, ny * len);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_099(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_099 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_099 has no checkpoint");

    if (!tr_npc_style99_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=99 NPC.cs 31039",
                                (int)npc->type);

    /* NPC.cs 31040-31045. Grounded fragment starts the 5-tick kill. */
    if (npc->velocity.y == 0.0f && npc->ai[0] == 0.0f) {
        npc->ai[0] = 1.0f;
        npc->ai[1] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }

    /* NPC.cs 31047-31056. */
    if (npc->ai[0] == 1.0f) {
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->position = npc->old_position;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 5.0f) {
            rc = tr_npc_combat_hit_effect_dmg(sim, npc, 0, 9999.0);
            if (rc != TR_TICK_OK)
                return rc;
            npc->active = 0;
        }
        return TR_TICK_OK;
    }

    /* NPC.cs 31059-31063. noGravity is true; this is the style's gravity. */
    npc->velocity.y += 0.2f;
    if (npc->velocity.y > 12.0f)
        npc->velocity.y = 12.0f;

    npc->rotation = vec2_to_rotation(npc->velocity.x, npc->velocity.y)
        - ((float)3.14159265358979323846 / 2.0f);
    if (npc->type != 519)
        return TR_TICK_OK;

    if (npc->local_ai[0] == 0.0f) {
        rc = style99_spawn_dust(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return style99_trail_dust(sim, npc);
}

int tr_npc_find_frame_style99(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 519 has no VanillaFindFrame case. NPC.cs 58637-58685. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style99_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-99 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
