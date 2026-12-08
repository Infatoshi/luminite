/* Exact port of the inline aiStyle 82 body (Moon Leech Clot).
 * Oracle: NPC.cs 28260-28371. Census ai_styles.json style=82 type 401.
 * Unknown types fail closed. Heal-and-despawn at ai[2] >= 90 stays
 * fail-closed until a fixture reaches NPC.cs 28274. Dust.NewDust is
 * screen-culled with no RNG (Dust.cs 144-165). HitEffect type 401 has
 * no type-specific body. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style82_types[] = {
    401
};

int tr_npc_style82_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style82_types) / sizeof(k_style82_types[0]); i++) {
        if (k_style82_types[i] == type)
            return 1;
    }
    return 0;
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-77. width/2 is integer division. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}


/* Dust.NewDust screen-cull. Dust.cs 144-165. Returns 1 if the call is a
 * no-op with no RNG. */

static void rot_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static int hit_effect_type401(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* VanillaHitEffect. NPC.cs 66064. Type 401 has no type-specific body. */
    if (!npc->active)
        return TR_TICK_OK;
    if (npc->town_npc && npc->life <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect townNPC NPC.cs 66069");
    if (npc->daybreak && npc->life <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect daybreak NPC.cs 66142");
    return TR_TICK_OK;
}



/* Dust.NewDust screen-cull returns 6000; callers still write Main.dust[6000]. */




static int style82_dust_ring(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                             float spin_x, float spin_y, int32_t count,
                             int first_ring, uint32_t site)
{
    /* NPC.cs 28354-28369 (real dust, critters lane). */
    int32_t i;
    float cx = entity_center_x(npc->position.x, npc->width);
    float cy = entity_center_y(npc->position.y, npc->height);
    (void)site;
    for (i = 0; i < count; i++) {
        float rx, ry, ang = (float)i * ((float)3.14159265358979323846 * 2.0f) / 6.0f;
        int32_t ds = 6000;
        int rc;
        rot_by(spin_x, spin_y, (double)ang, &rx, &ry);
        rc = tr_npc_dust_new(sim, cx - 1.0f * 4.0f + rx, cy - 1.0f * 4.0f + ry, 0, 0, 229, 0.0f,
                             first_ring ? 0.0f : -2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (first_ring) {
            /* -Vector2.UnitY: unary minus of +0 is -0. */
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", -0.0f, -1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.7f);
        } else {
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
        }
        if (rc != TR_TICK_OK)
            return rc;
        tr_world_dust_custom_set_npc(sim, ds, npc->who_am_i);
    }
    return TR_TICK_OK;
}

static void heal_part(tr_tick_sim_t *sim, int32_t idx, int32_t lost, int32_t *budget)
{
    /* One heal step of NPC.cs 28296-28344; HealEffect is CombatText
     * (CombatText.cs 42-88: two position draws, netMode 0). */
    int32_t add;
    if (!(lost > 0 && *budget > 0))
        return;
    add = lost - *budget;
    if (add > 0)
        add = 0;
    add = *budget + add;
    *budget -= add;
    sim->npcs[idx].life += add;
    if (!tr_tick_cosmetic_server(sim)) { /* CombatText.cs 44; oracle 0123 */
        (void)tr_rng_next_range(&sim->main_rand, -25, 26, 67u);
        (void)tr_rng_next_range(&sim->main_rand, -25, 26, 68u);
    }
}

int tr_npc_ai_style_082(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num1308 = 90.0f;
    float vector240_y = 216.0f;
    int32_t num1309;
    int32_t num1310;
    const tr_tick_npc_t *parent;
    const tr_tick_projectile_t *proj;
    float t;
    float ax;
    float ay;
    float bx;
    float by;
    float cx;
    float cy;
    float spin_x;
    float spin_y;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_082 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_082 has no checkpoint");
    if (!tr_npc_style82_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=82 NPC.cs 28261",
                                (int)npc->type);

    /* NPC.cs 28262-28270. (int)Math.Abs(ai[0]) - 1. When ai[0] == 0 (standalone
     * unlinked clot, so num1309 == -1), Main.npc[-1] throws IndexOutOfRangeException
     * in C# (caught by Main.ignoreErrors at Main.cs 15338-15346); treat an
     * out-of-range parent index as missing/inactive, matching ai_style_081.c. */
    num1309 = tr_f32_to_i32(fabsf(npc->ai[0])) - 1;
    num1310 = tr_f32_to_i32(npc->ai[1]);
    if (num1309 < 0 || num1309 >= TR_TICK_SIM_NPC_CAP || num1309 >= sim->npc_count) {
        npc->life = 0;
        rc = hit_effect_type401(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
        return TR_TICK_OK;
    }
    parent = &sim->npcs[num1309];
    /* NPC.cs 28266-28270. */
    if (!parent->active || parent->type != 396) {
        npc->life = 0;
        rc = hit_effect_type401(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
        return TR_TICK_OK;
    }

    /* NPC.cs 28273-28274. */
    npc->ai[2] += 1.0f;
    if (npc->ai[2] >= num1308) {
        /* Heal the core, hands and head. NPC.cs 28274-28349 (critters lane). */
        if (sim->world.net_mode != 1) {
            int32_t num1311 = tr_f32_to_i32(parent->ai[3]), num1312 = -1, num1313 = -1;
            int32_t num1314 = num1309, k, budget = 1000;
            for (k = 0; k < 200 && k < sim->npc_count; k++) {
                const tr_tick_npc_t *o = &sim->npcs[k];
                if (o->active && o->ai[3] == (float)num1311) {
                    if (num1312 == -1 && o->type == 397 && o->ai[2] == 0.0f)
                        num1312 = k;
                    if (num1313 == -1 && o->type == 397 && o->ai[2] == 1.0f)
                        num1313 = k;
                    if (num1312 != -1 && num1313 != -1 && num1314 != -1)
                        break;
                }
            }
            if (num1311 < 0 || num1311 >= 200 || num1312 < 0 || num1313 < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_082 Moon Lord parts missing NPC.cs 28293");
            {
                int32_t l1317 = sim->npcs[num1311].life_max - sim->npcs[num1311].life;
                int32_t l1318 = sim->npcs[num1312].life_max - sim->npcs[num1312].life;
                int32_t l1319 = sim->npcs[num1313].life_max - sim->npcs[num1313].life;
                int32_t l1320 = sim->npcs[num1314].life_max - sim->npcs[num1314].life;
                heal_part(sim, num1314, l1320, &budget);
                heal_part(sim, num1311, l1317, &budget);
                heal_part(sim, num1312, l1318, &budget);
                heal_part(sim, num1313, l1319, &budget);
            }
        }
        npc->life = 0;
        rc = hit_effect_type401(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
        return TR_TICK_OK;
    }

    /* NPC.cs 28351-28353. velocity = Zero, then Center = Lerp. */
    npc->velocity.x = 0.0f;
    npc->velocity.y = 0.0f;
    if (num1310 < 0 || num1310 >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_082 projectile index NPC.cs 28353");
    proj = &sim->projectiles[num1310];
    ax = entity_center_x(proj->position.x, proj->width);
    ay = entity_center_y(proj->position.y, proj->height);
    bx = entity_center_x(parent->position.x, parent->width);
    by = entity_center_y(parent->position.y, parent->height) + vector240_y;
    t = npc->ai[2] / num1308;
    /* MathHelper.Lerp. FNA MathHelper.cs 237. */
    cx = ax + (bx - ax) * t;
    cy = ay + (by - ay) * t;
    /* Entity.Center set. Entity.cs 79-82. width/2 integer division. */
    npc->position.x = cx - (float)(npc->width / 2);
    npc->position.y = cy - (float)(npc->height / 2);

    /* NPC.cs 28354-28361. UnitY * -height / 2f, six dusts. */
    spin_x = 0.0f;
    spin_y = (float)(-npc->height) / 2.0f;
    rc = style82_dust_ring(sim, npc, spin_x, spin_y, 6, 1, 28356u);
    if (rc != TR_TICK_OK)
        return rc;
    /* NPC.cs 28363-28369. UnitY * -height / 6f, three dusts. */
    spin_y = (float)(-npc->height) / 6.0f;
    rc = style82_dust_ring(sim, npc, spin_x, spin_y, 3, 0, 28365u);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style82(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame has no type 401 case; only netOffset add/sub. */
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
    if (!tr_npc_style82_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-82 type NPC.cs 50557");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
