/* Exact port of the inline aiStyle 100 body (ancient light).
 * Oracle: NPC.cs 31097-31165. Census ai_styles.json style=100 AncientLight.
 * Type 522 only. Unknown types fail closed. Dust.NewDust is screen-culled
 * under the dedicated-server fixtures (Dust.cs 164) so those calls do not
 * consume RNG; callers still write Main.dust[6000]. HitEffect on the
 * despawn tick stays fail-closed until a fixture reaches ai[1] >= 5. */

#include "terraria/dust_cull.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style100_types[] = {
    522
};

int tr_npc_style100_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style100_types) / sizeof(k_style100_types[0]); i++) {
        if (k_style100_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize: num = 1f / Length(); X *= num; Y *= num. */
    float inv = 1.0f / vec2_len(x, y);
    *ox = x * inv;
    *oy = y * inv;
}

static void vec2_rotated_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Cos/Sin of double, then float. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}



/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Callers still
 * write Main.dust[6000]. Dust.cs 164. */




static int dust_launch_write(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.cs 31126-31133 (real dust, critters lane). */
    int i, rc;
    for (i = 0; i < 13; i++) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 261,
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

static int dust_flight_write(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.cs 31138-31151 (real dust, critters lane). */
    int32_t ds = 6000;
    float px, py, vx, vy, nx, ny, len;
    int rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 261,
                             npc->velocity.x * 0.5f, npc->velocity.y * 0.5f, 90, 0, 0, 0, 0,
                             2.5f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.4f);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_rng_next_max(&sim->main_rand, 6, 31143u) == 0) {
        rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        return rc;
    }
    rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc != TR_TICK_OK)
        return rc;
    len = vec2_len(vx, vy);
    vec2_normalize(npc->position.x + (float)(npc->width / 2) - px,
                   npc->position.y + (float)(npc->height / 2) - py, &nx, &ny);
    return tr_npc_dust_set_vec2(sim, ds, "velocity", nx * len, ny * len);
}

int tr_npc_ai_style_100(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t n1543;
    float len;
    float min7;
    int32_t next_max;
    float rx;
    float ry;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_100 has no sim");
    if (!tr_npc_style100_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=100 NPC.cs 31097",
                                (int)npc->type);

    /* NPC.cs 31098-31104. velocity.Y == 0 is the grounded / stopped hit. */
    if (npc->velocity.y == 0.0f && npc->ai[0] >= 0.0f) {
        npc->ai[0] = -1.0f;
        npc->ai[1] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }

    /* NPC.cs 31106-31116. */
    if (npc->ai[0] == -1.0f) {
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

    /* NPC.cs 31118. ToRotation then (float)Math.PI / 2f. Utils.cs 963. */
    npc->rotation = (float)atan2((double)npc->velocity.y, (double)npc->velocity.x)
        - ((float)3.14159265358979323846 / 2.0f);
    if (npc->type != 522)
        return TR_TICK_OK;

    /* NPC.cs 31122-31134. */
    if (npc->local_ai[0] == 0.0f) {
        npc->local_ai[0] = 1.0f;
        npc->velocity.x = npc->ai[2];
        npc->velocity.y = npc->ai[3];
        rc = dust_launch_write(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 31136-31152. Next always runs; NewDust is culled. */
    for (n1543 = 0; n1543 < 2; n1543++) {
        len = vec2_len(npc->velocity.x, npc->velocity.y);
        min7 = (7.0f < len) ? 7.0f : len;
        next_max = 10 - tr_f32_to_i32(min7);
        if (tr_rng_next_max(&sim->main_rand, next_max, 31137u) < 1) {
            rc = dust_flight_write(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* NPC.cs 31154-31164. */
    if (npc->ai[0] >= 0.0f) {
        npc->ai[0] += 1.0f;
        if (npc->ai[0] > 60.0f) {
            vec2_rotated_by(npc->velocity.x, npc->velocity.y, (double)npc->ai[1],
                            &rx, &ry);
            npc->velocity.x = rx;
            npc->velocity.y = ry;
        }
        if (npc->ai[0] > 120.0f) {
            npc->velocity.x *= 0.98f;
            npc->velocity.y *= 0.98f;
        }
        if (vec2_len(npc->velocity.x, npc->velocity.y) < 0.2f) {
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style100(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 522 has no VanillaFindFrame case. NPC.cs 50557 switch. */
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
    if (!tr_npc_style100_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-100 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
