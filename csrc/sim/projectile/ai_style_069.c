/* Exact port of Projectile.VanillaAI aiStyle 69 (Flairon).
 * Oracle: Projectile.cs 23005-23056. Census ai_styles.json projectile
 * style=69 type 404. Tile collide shares the aiStyle 13 arm (14959-14983);
 * NPC hits set ai[0] = 1 (11513). No Kill visual arm.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/rotate.h"

#include <math.h>

int tr_projectile_style69_supported_type(int32_t type)
{
    return type == 404;
}

static void change_dir(tr_tick_player_t *pl, int32_t dir)
{
    /* Player.ChangeDir. Player.cs 35069-35101. */
    float mcx;

    if (dir == pl->direction)
        return;
    pl->direction = dir;
    pl->composite_back_arm.rotation *= -1.0f;
    pl->composite_front_arm.rotation *= -1.0f;
    pl->item_rotation *= -1.0f;
    mcx = pl->position.x + (float)(pl->width / 2);
    pl->item_location.x = mcx + (mcx - pl->item_location.x);
}

int tr_projectile_ai_style_069(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    float vx, vy, len;
    int32_t pk = (int32_t)(proj - sim->projectiles);

    if (!tr_projectile_style69_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 69 type=%d Projectile.cs 23005",
                                (int)proj->type);
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "aiStyle 69 owner out of range Projectile.cs 23006");
    pl = &sim->players[proj->owner];
    if (pl->pulley)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ChangeDir pulleyDir=2 Player.cs 35075");
    vx = pl->position.x + (float)(pl->width / 2)
        - (proj->position.x + (float)(proj->width / 2));
    vy = pl->position.y + (float)(pl->height / 2)
        - (proj->position.y + (float)(proj->height / 2));
    proj->rotation = (float)atan2((double)vy, (double)vx) - 1.57f;
    if (pl->dead)
        return tr_projectile_kill(sim, proj);
    /* Player.SetDummyItemTime(10). Player.cs 3096-3100. */
    pl->item_animation = 10;
    pl->item_time = 10;
    pl->item_time_max = 11;
    if (vx < 0.0f) {
        change_dir(pl, 1);
        proj->direction = 1;
    } else {
        change_dir(pl, -1);
        proj->direction = -1;
    }
    {
        /* (vector49 * -1f * direction).ToRotation(). */
        float d = (float)proj->direction;
        float ix = vx * -1.0f * d, iy = vy * -1.0f * d;

        pl->item_rotation = (float)atan2((double)iy, (double)ix);
    }
    proj->sprite_direction = !(vx > 0.0f) ? 1 : -1;
    len = sqrtf(vx * vx + vy * vy);
    if (proj->ai[0] == 0.0f && len > 400.0f)
        proj->ai[0] = 1.0f;
    if (proj->ai[0] == 1.0f || proj->ai[0] == 2.0f) {
        float num597, inv;

        if (len > 1500.0f)
            return tr_projectile_kill(sim, proj);
        if (len > 600.0f)
            proj->ai[0] = 2.0f;
        proj->tile_collide = 0;
        num597 = proj->ai[0] == 2.0f ? 40.0f : 20.0f;
        inv = 1.0f / len;
        proj->velocity.x = vx * inv * num597;
        proj->velocity.y = vy * inv * num597;
        if (len < num597)
            return tr_projectile_kill(sim, proj);
    }
    proj->ai[1] += 1.0f;
    if (proj->ai[1] > 5.0f)
        proj->alpha = 0;
    if ((int32_t)proj->ai[1] % 4 == 0 && proj->owner == sim->world.my_player) {
        /* Projectile.cs 23047-23054: a 405 bubble backward. */
        float sx = vx * -1.0f, sy = vy * -1.0f, inv = 1.0f / sqrtf(sx * sx + sy * sy), m;
        double rot;
        tr_tick_vec2_t r;
        int32_t ps = -1;
        int rc;

        sx *= inv;
        sy *= inv;
        m = (float)tr_rng_next_range(&sim->main_rand, 45, 65, 23050u) * 0.1f;
        sx *= m;
        sy *= m;
        rot = (tr_rng_next_double(&sim->main_rand, 23051u) - 0.5) * 1.5707963705062866;
        r = tr_rotated_by(sx, sy, rot);
        rc = tr_projectile_new(sim, proj->position.x + (float)(proj->width / 2),
                               proj->position.y + (float)(proj->height / 2), r.x, r.y, 405,
                               proj->damage, proj->knock_back, proj->owner, -10.0f, 0.0f, 0.0f,
                               &ps);
        if (rc != TR_TICK_OK)
            return rc;
        if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
            sim->projectiles[ps].crit += proj->crit;
            sim->projectiles[ps].armor_penetration += proj->armor_penetration;
            sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
            sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
        }
    }
    return TR_TICK_OK;
}
