/* Exact port of Projectile.VanillaAI aiStyle 31 (ProjAIStyleID.Spear / Clentaminator).
 * Oracle: Projectile.cs 19907-19996 inline body. Census ai_styles.json
 * projectile style=31. Kill has no type-specific visuals for 145-149.
 *
 * Supported types: 145-149 (Pure, Hallow, Corrupt, Mushroom, Crimson Spray)
 * and 1015-1017 (Sand, Snow, Dirt Spray). Dust.NewDust
 * is real (off-screen it returns the dummy slot 6000). WorldGen.Convert runs when owner == Main.myPlayer.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_worldgen.h"

#include <string.h>

static const int32_t k_style31_types[] = { 145, 146, 147, 148, 149, 1015, 1016, 1017 };

int tr_projectile_style31_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style31_types) / sizeof(k_style31_types[0]); i++) {
        if (k_style31_types[i] == type)
            return 1;
    }
    return 0;
}

static int conversion_type_for(int32_t type, int32_t *out)
{
    /* Projectile.cs 19911-19944. Default arm is Pure Spray (0). */
    switch (type) {
    case 145:
        *out = 0;
        return 0;
    case 147:
        *out = 1;
        return 0;
    case 146:
        *out = 2;
        return 0;
    case 148:
        *out = 3;
        return 0;
    case 149:
        *out = 4;
        return 0;
    case 1015:
        *out = 5;
        return 0;
    case 1016:
        *out = 6;
        return 0;
    case 1017:
        *out = 7;
        return 0;
    default:
        return -1;
    }
}

int tr_projectile_ai_style_031(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag11;
    int32_t num273;
    int32_t size;
    int32_t num274;
    int32_t num276;
    float num275;
    float cx;
    float cy;
    int32_t tx;
    int32_t ty;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 31 has no sim");
    if (!tr_projectile_style31_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 31 type=%d Projectile.cs 19907",
                                (int)proj->type);
    }

    /* Projectile.cs 19908-19944. Dust type num272 is picked at the spray. */
    flag11 = (proj->ai[1] == 1.0f);
    if (conversion_type_for(proj->type, &num273) != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 31 type=%d Projectile.cs 19911",
                                (int)proj->type);
    }

    /* Projectile.cs 19946-19953. */
    if (proj->owner == sim->world.my_player) {
        size = 2;
        if (flag11)
            size = 3;
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        tx = tr_f32_to_i32(cx / 16.0f);
        ty = tr_f32_to_i32(cy / 16.0f);
        rc = tr_tick_worldgen_convert(sim, tx, ty, num273, size);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 19955-19956. */
    if (proj->time_left > 133)
        proj->time_left = 133;

    /* Projectile.cs 19958-19993. */
    num274 = 7;
    if (flag11)
        num274 = 3;
    if (proj->ai[0] > (float)num274) {
        num275 = 1.0f;
        if (proj->ai[0] == (float)(num274 + 1))
            num275 = 0.2f;
        else if (proj->ai[0] == (float)(num274 + 2))
            num275 = 0.4f;
        else if (proj->ai[0] == (float)(num274 + 3))
            num275 = 0.6f;
        else if (proj->ai[0] == (float)(num274 + 4))
            num275 = 0.8f;
        num276 = 0;
        if (flag11) {
            num275 *= 1.2f;
            num276 = tr_f32_to_i32(12.0f * num275);
        }
        proj->ai[0] += 1.0f;
        /* for (num277 = 0; num277 < 1; num277++). Projectile.cs 19980. */
        {
            int32_t num272 = proj->type == 147 ? 112 : proj->type == 146 ? 111
                             : proj->type == 148 ? 113 : proj->type == 149 ? 114
                             : proj->type == 1015 ? 311
                             : proj->type == 1016 ? 312
                             : proj->type == 1017 ? 313 : 110;
            int32_t ds;

            rc = tr_npc_dust_new(sim, proj->position.x - (float)num276,
                                 proj->position.y - (float)num276, proj->width + num276 * 2,
                                 proj->height + num276 * 2, num272, proj->velocity.x * 0.2f,
                                 proj->velocity.y * 0.2f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds, 1.75f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds, num275);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        proj->ai[0] += 1.0f;
    }

    /* Projectile.cs 19995. */
    proj->rotation += 0.3f * (float)proj->direction;
    return TR_TICK_OK;
}
