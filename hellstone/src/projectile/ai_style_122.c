/* Exact port of Projectile.VanillaAI aiStyle 122.
 * Oracle: Projectile.cs 27145-27206. Type 629, the lunar shield drain that
 * flies from a dead enemy to its pillar (critters lane). Type 631 fails
 * closed. Kill (Projectile.cs 52645-52672) lowers the pillar's shield.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

int tr_projectile_style122_supported_type(int32_t type)
{
    return type == 629;
}

int tr_projectile_ai_style_122(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t n = (int32_t)proj->ai[0], ds = 6000;
    const tr_tick_npc_t *t;
    float cx, cy, dx, dy, inv;
    int32_t px, py, nx, ny;
    int rc;

    if (!tr_projectile_style122_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_122 type=%d Projectile.cs 27145",
                                (int)proj->type);
    if (n == -1 || n < 0 || n >= 200 || !sim->npcs[n].active)
        return tr_projectile_kill(sim, proj);
    t = &sim->npcs[n];
    px = (int32_t)proj->position.x;
    py = (int32_t)proj->position.y;
    nx = (int32_t)t->position.x;
    ny = (int32_t)t->position.y;
    if (px < nx + t->width && nx < px + proj->width && py < ny + t->height
        && ny < py + proj->height)
        return tr_projectile_kill(sim, proj);
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    dx = t->position.x + (float)(t->width / 2) - cx;
    dy = t->position.y + (float)(t->height / 2) - cy;
    inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
    proj->velocity.x = dx * inv * 5.0f;
    proj->velocity.y = dy * inv * 5.0f;
    /* Dust.QuickDust(Center, Color.Red). Dust.cs 342-352. */
    rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 267, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_color(sim, ds, "color", 255, 0, 0, 255);
    return rc;
}

int tr_projectile_ai_style_122_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 52645-52672. NetMessage is presentation. */
    int32_t n = (int32_t)proj->ai[0], mx;
    int32_t *sh = NULL;
    if (proj->type != 629 || sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (n < 0 || n >= 200)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "629 Kill Main.npc[%d] Projectile.cs 52646",
                                (int)n);
    switch (sim->npcs[n].type) {
    case 517: sh = &sim->world.npc_shield_strength_tower_solar; break;
    case 422: sh = &sim->world.npc_shield_strength_tower_vortex; break;
    case 507: sh = &sim->world.npc_shield_strength_tower_nebula; break;
    case 493: sh = &sim->world.npc_shield_strength_tower_stardust; break;
    default: break;
    }
    if (sh) {
        /* NPC.ShieldStrengthTowerMax. NPC.cs 915-923. */
        mx = sim->world.npc_lunar_shield_power_normal;
        if (sim->world.npc_downed_moonlord)
            mx /= 2;
        if (*sh != 0)
            sim->npcs[n].ai[3] = 1.0f;
        *sh = *sh - 1 < 0 ? 0 : (*sh - 1 > mx ? mx : *sh - 1);
    }
    sim->npcs[n].net_update = 1;
    return TR_TICK_OK;
}
