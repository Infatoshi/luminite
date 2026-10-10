/* Projectile aiStyle 125: the Grand Design's wire kite (651).
 * Oracle: Projectile.cs 27938-28050. The two tile walks after the
 * repositioning only read tiles (the preview), so they are not ported. */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/player/player.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

static int player_change_dir(tr_tick_sim_t *sim, tr_tick_player_t *pl, int32_t dir)
{
    float mcx;

    /* Player.ChangeDir. Player.cs 35073-35102. */
    if (dir == pl->direction)
        return TR_TICK_OK;
    if (pl->pulley && pl->pulley_dir == 2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ChangeDir pulleyDir=2 Player.cs 35079");
    pl->direction = dir;
    pl->composite_back_arm.rotation *= -1.0f;
    pl->composite_front_arm.rotation *= -1.0f;
    pl->item_rotation *= -1.0f;
    mcx = pl->position.x + (float)(pl->width / 2);
    pl->item_location.x = mcx + (mcx - pl->item_location.x);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_125(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t dir;

    if (proj->owner < 0 || proj->owner >= sim->player_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "aiStyle 125 owner %d", (int)proj->owner);
    pl = &sim->players[proj->owner];
    if (sim->world.my_player == proj->owner) {
        /* Projectile.cs 27941-27942. */
        if (proj->local_ai[1] > 0.0f)
            proj->local_ai[1] -= 1.0f;
        if (pl->no_items || pl->frozen || pl->webbed || pl->stoned || pl->dead) {
            TR_TRY(tr_projectile_kill(sim, proj));
        } else if (sim->world.mouse_right && sim->world.mouse_right_release) {
            TR_TRY(tr_projectile_kill(sim, proj));
            pl->mouse_interface = 1;
            sim->world.block_mouse = 1;
        } else if (!pl->channel) {
            /* Projectile.cs 27952-27956: localAI[0] = 1 makes Kill run the
             * mass wire operation. */
            if (proj->local_ai[0] == 0.0f)
                proj->local_ai[0] = 1.0f;
            TR_TRY(tr_projectile_kill(sim, proj));
        } else if (proj->local_ai[1] == 0.0f) {
            /* Projectile.cs 27957-27973. */
            float vx = sim->world.screen_position.x + (float)sim->world.mouse_x;
            float vy = sim->world.screen_position.y + (float)sim->world.mouse_y;
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);

            if (pl->grav_dir == -1.0f)
                vy = (float)(sim->world.screen_height - sim->world.mouse_y)
                    + sim->world.screen_position.y;
            if (vx != cx || vy != cy) {
                proj->net_update = 1;
                proj->position.x = vx - (float)(proj->width / 2);
                proj->position.y = vy - (float)(proj->height / 2);
                proj->local_ai[1] = 1.0f;
            }
            if (proj->ai[0] == 0.0f && proj->ai[1] == 0.0f) {
                cx = proj->position.x + (float)(proj->width / 2);
                cy = proj->position.y + (float)(proj->height / 2);
                proj->ai[0] = (float)(tr_f32_to_i32(cx) / 16);
                proj->ai[1] = (float)(tr_f32_to_i32(cy) / 16);
                proj->net_update = 1;
                proj->velocity.x = 0.0f;
                proj->velocity.y = 0.0f;
            }
        }
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
    }
    /* Projectile.cs 28044-28050. */
    dir = (pl->velocity.x > 0.0f) - (pl->velocity.x < 0.0f);
    if (dir != 0)
        TR_TRY(player_change_dir(sim, pl, dir));
    pl->held_proj = proj->who_am_i;
    /* Player.SetDummyItemTime(2). Player.cs 3096-3100. */
    pl->item_animation = 2;
    pl->item_time = 2;
    pl->item_time_max = 3;
    pl->item_rotation = 0.0f;
    return TR_TICK_OK;
}
