/* Exact port of Projectile.VanillaAI aiStyle 13 (ProjAIStyleID.Harpoon).
 * Oracle: Projectile.cs 18312-18419. Census ai_styles.json projectile style=13.
 *
 * Supported types: Harpoon 23, Golem Fist 262, Boxing Glove 271, Chain Knife
 * 273, Chain Guillotines 481. Other style-13 types fail closed. Dust, gore,
 * and SoundEngine are skipped under Main.dedServ; this body has no Main.rand.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style13_types[] = { 23, 262, 271, 273, 481 };

int tr_projectile_style13_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style13_types) / sizeof(k_style13_types[0]); i++) {
        if (k_style13_types[i] == type)
            return 1;
    }
    return 0;
}

static int change_dir(tr_tick_sim_t *sim, tr_tick_player_t *pl, int32_t dir)
{
    float mcx;

    /* Player.ChangeDir. Player.cs 35069-35101. */
    if (dir == pl->direction)
        return TR_TICK_OK;
    if (pl->pulley && pl->pulley_dir == 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ChangeDir pulleyDir=2 Player.cs 35075");
    }
    pl->direction = dir;
    pl->composite_back_arm.rotation *= -1.0f;
    pl->composite_front_arm.rotation *= -1.0f;
    pl->item_rotation *= -1.0f;
    /* MountedCenter.X is position.X + (float)(width / 2). Player.cs 2306. */
    mcx = pl->position.x + (float)(pl->width / 2);
    pl->item_location.x = mcx + (mcx - pl->item_location.x);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_013(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int flag6;
    int rc;
    tr_tick_vec2_t vector17;
    float num139;
    float num140;
    float num141;
    float num142;
    float num143;
    float dx;
    float dy;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 13 has no sim");
    if (!tr_projectile_style13_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 13 type=%d Projectile.cs 18312",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 13 owner=%d Projectile.cs 18313",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];

    /* Projectile.cs 18313-18321. */
    flag6 = pl->dead ? 1 : 0;
    if (!flag6) {
        dx = (pl->position.x + (float)(pl->width / 2))
            - (proj->position.x + (float)(proj->width / 2));
        dy = (pl->position.y + (float)(pl->height / 2))
            - (proj->position.y + (float)(proj->height / 2));
        num139 = (float)sqrt((double)(dx * dx + dy * dy));
        flag6 = num139 > 2000.0f ? 1 : 0;
    }
    if (flag6) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 18324-18327. */
    if (proj->type != 481) {
        pl->item_animation = 5;
        pl->item_time = 5;
        pl->item_time_max = 6;
    }

    /* Projectile.cs 18329-18334. */
    if (proj->alpha == 0) {
        if (proj->position.x + (float)(proj->width / 2)
            > pl->position.x + (float)(pl->width / 2))
            rc = change_dir(sim, pl, 1);
        else
            rc = change_dir(sim, pl, -1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 18336-18341. */
    if (proj->type == 481) {
        if (proj->ai[0] == 0.0f)
            proj->extra_updates = 1;
        else
            proj->extra_updates = 2;
    }

    /* Projectile.cs 18343-18347. Projectile center uses width * 0.5f. */
    vector17.x = proj->position.x + (float)proj->width * 0.5f;
    vector17.y = proj->position.y + (float)proj->height * 0.5f;
    num140 = pl->position.x + (float)(pl->width / 2) - vector17.x;
    num141 = pl->position.y + (float)(pl->height / 2) - vector17.y;
    num142 = (float)sqrt((double)(num140 * num140 + num141 * num141));

    if (proj->ai[0] == 0.0f) {
        /* Projectile.cs 18348-18357. */
        if (num142 > 700.0f)
            proj->ai[0] = 1.0f;
        else if (proj->type == 262 && num142 > 500.0f)
            proj->ai[0] = 1.0f;
        else if (proj->type == 271 && num142 > 200.0f)
            proj->ai[0] = 1.0f;
        else if (proj->type == 273
                 && (sim->world.remix_world ? (num142 > 300.0f)
                                            : (num142 > 150.0f)))
            proj->ai[0] = 1.0f;
        else if (proj->type == 481 && num142 > 525.0f)
            proj->ai[0] = 1.0f;

        /* Projectile.cs 18359. 1.57f literal, not PiOver2. */
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            + 1.57f;
        proj->ai[1] += 1.0f;
        if (proj->ai[1] > 5.0f)
            proj->alpha = 0;

        /* Projectile.cs 18364-18377. Type 404 is not a census type. */
        if (proj->type == 262 && proj->ai[1] > 8.0f)
            proj->ai[1] = 8.0f;
        if (proj->type == 271 && proj->ai[1] > 8.0f)
            proj->ai[1] = 8.0f;
        if (proj->type == 273 && proj->ai[1] > 8.0f)
            proj->ai[1] = 8.0f;
        if (proj->type == 481 && proj->ai[1] > 8.0f)
            proj->ai[1] = 8.0f;

        if (proj->ai[1] >= 10.0f) {
            proj->ai[1] = 15.0f;
            proj->velocity.y += 0.3f;
        }

        /* Projectile.cs 18384-18392. */
        if (proj->type == 262 && proj->velocity.x < 0.0f)
            proj->sprite_direction = -1;
        else if (proj->type == 262)
            proj->sprite_direction = 1;
        if (proj->type == 271 && proj->velocity.x < 0.0f)
            proj->sprite_direction = -1;
        else if (proj->type == 271)
            proj->sprite_direction = 1;
    } else if (proj->ai[0] == 1.0f) {
        /* Projectile.cs 18394-18417. */
        proj->tile_collide = 0;
        proj->rotation = (float)atan2((double)num141, (double)num140) - 1.57f;
        num143 = 20.0f;
        if (proj->type == 262)
            num143 = 30.0f;

        if (num142 < 50.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }

        num142 = num143 / num142;
        num140 *= num142;
        num141 *= num142;
        proj->velocity.x = num140;
        proj->velocity.y = num141;
        if (proj->type == 262 && proj->velocity.x < 0.0f)
            proj->sprite_direction = 1;
        else if (proj->type == 262)
            proj->sprite_direction = -1;
        if (proj->type == 271 && proj->velocity.x < 0.0f)
            proj->sprite_direction = 1;
        else if (proj->type == 271)
            proj->sprite_direction = -1;
    }
    return TR_TICK_OK;
}
