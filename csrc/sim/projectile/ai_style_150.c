/* Exact port of Projectile.AI_150_GolfClubHelper (golf club swing helper).
 * Oracle: Projectile.cs 36790-36906; SetDefaults type 722 at 7111-7118.
 *
 * Supported type: 722. Golf ball shots (GolfHelper.ValidateShot /
 * CalculateShotStrength / HitGolfBall) and tee placement
 * (Player.TryPlacingAGolfBallNearANearbyTee, Player.cs 41031) fail closed
 * whenever they would act: an owned golf ball is active, or a golf tee
 * (tile 494) is within the 5x5 scan. Sound is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

int tr_projectile_style150_supported_type(int32_t type)
{
    return type == 722;
}

static void set_dummy_item_time(tr_tick_player_t *pl, int32_t frames)
{
    /* Player.SetDummyItemTime. Player.cs 3096-3101. */
    pl->item_animation = frames;
    pl->item_time = frames;
    pl->item_time_max = frames + 1;
}

static tr_tick_vec2_t player_center(const tr_tick_player_t *pl)
{
    /* Entity.Center. Entity.cs 75-77. */
    tr_tick_vec2_t c;

    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + (float)(pl->height / 2);
    return c;
}

static int any_owned_golf_ball(const tr_tick_sim_t *sim, int32_t owner)
{
    int32_t i;

    for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *p = &sim->projectiles[i];

        if (p->active && p->owner == owner && tr_proj_sets_is_agolf_ball(p->type))
            return 1;
    }
    return 0;
}

static int tee_near(tr_tick_sim_t *sim, tr_tick_vec2_t place)
{
    /* Player.TryPlacingAGolfBallNearANearbyTee tee scan. Player.cs 41046-41059:
     * any active tile 494 inside the 5x5 around placePosition.ToTileCoordinates
     * with WorldGen.InWorld(x, y, 1). An empty list returns false with no
     * side effects (the screen and mouse reads feed nothing). */
    const tr_world_t *w = &sim->ck->world;
    int32_t px = (int32_t)place.x >> 4, py = (int32_t)place.y >> 4; /* Utils.cs 1035 */
    int32_t i, j;

    for (i = -2; i <= 2; i++) {
        for (j = -2; j <= 2; j++) {
            int32_t x = px + i, y = py + j;
            size_t id;

            if (x < 1 || y < 1 || x >= sim->world.max_tiles_x - 1
                || y >= sim->world.max_tiles_y - 1)
                continue;
            if (!w->state || !w->tile_type || x >= w->width || y >= w->height)
                return -1;
            id = tr_tile_id(w, x, y);
            if ((w->state[id].bits & TR_STATE_ACTIVE) != 0 && w->tile_type[id] == 494)
                return 1;
        }
    }
    return 0;
}

static int held_use_animation(tr_tick_sim_t *sim, const tr_tick_player_t *pl, int32_t *out)
{
    /* Player.HeldItem => inventory[selectedItem]. Player.cs 2684. */
    if (pl->selected_item < 0 || pl->selected_item >= 59)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_150 selectedItem=%d Projectile.cs 36850",
                                (int)pl->selected_item);
    *out = pl->inventory[pl->selected_item].use_animation;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_150(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t use_anim = 0;
    int mine;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 150 has no sim");
    if (!tr_projectile_style150_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 150 type=%d Projectile.cs 36790",
                                (int)proj->type);
    if (proj->owner < 0 || proj->owner >= sim->player_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "AI_150 owner=%d Projectile.cs 36792",
                                (int)proj->owner);
    pl = &sim->players[proj->owner];
    mine = sim->world.my_player == proj->owner;

    /* Projectile.cs 36793-36802. */
    if (!pl->active)
        return tr_projectile_kill(sim, proj);
    if (pl->grav_dir == -1.0f) {
        set_dummy_item_time(pl, 0);
        return tr_projectile_kill(sim, proj);
    }

    /* Projectile.cs 36804-36833: the golf ball scan, tee placement and the
     * shot loop only act when an owned golf ball exists or a tee is near. */
    if (any_owned_golf_ball(sim, proj->owner))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_150 golf ball shot GolfHelper Projectile.cs 36820");
    if (mine && proj->ai[0] == 0.0f) {
        rc = tee_near(sim, player_center(pl));
        if (rc < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_150 tee scan has no tiles");
        if (rc > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented TryPlacingAGolfBallNearANearbyTee Player.cs 41063");
    }

    if (!pl->channel && proj->ai[0] == 0.0f) {
        /* Projectile.cs 36817-36841; no golf ball passes the loop filter. */
        proj->ai[0] = 1.0f;
        proj->ai[1] = 0.0f;
        proj->net_update = 1;
    }

    if (proj->ai[0] == 1.0f) {
        /* Projectile.cs 36843-36858. */
        float num3;
        int32_t num4;

        proj->ai[1] += 1.0f;
        rc = held_use_animation(sim, pl, &use_anim);
        if (rc != TR_TICK_OK)
            return rc;
        num3 = (float)(use_anim + 30);
        if (proj->ai[1] >= num3)
            return tr_projectile_kill(sim, proj);
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        rc = tr_player_change_dir(sim, pl, proj->direction);
        if (rc != TR_TICK_OK)
            return rc;
        pl->held_proj = proj->who_am_i;
        num4 = use_anim - (int32_t)proj->ai[1];
        if (num4 < 2)
            num4 = 2;
        set_dummy_item_time(pl, num4);
    }

    if (proj->ai[0] != 0.0f)
        return TR_TICK_OK;

    if (mine) {
        /* Projectile.cs 36863-36881. */
        tr_tick_vec2_t mw = tr_projectile_mouse_world(sim, pl);
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        if (mw.x != cx || mw.y != cy) {
            proj->net_update = 1;
            proj->position.x = mw.x - (float)(proj->width / 2);
            proj->position.y = mw.y - (float)(proj->height / 2);
        }
        if (sim->world.mouse_right && sim->world.mouse_right_release) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            pl->mouse_interface = 1;
            sim->world.block_mouse = 1;
            /* SetItemTime(0), Player.cs 3058-3062. */
            pl->item_time = 0;
            pl->item_time_max = 0;
            pl->item_animation = 0;
            pl->item_animation_max = 0;
            pl->reuse_delay = 0;
            return TR_TICK_OK;
        }
    }

    /* Projectile.cs 36884-36905. */
    if (proj->position.x != proj->old_position.x || proj->position.y != proj->old_position.y) {
        float cx = proj->position.x + (float)(proj->width / 2);

        proj->direction = (cx - player_center(pl).x > 0.0f) ? 1 : -1;
    }
    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    rc = tr_player_change_dir(sim, pl, proj->direction);
    if (rc != TR_TICK_OK)
        return rc;
    pl->held_proj = proj->who_am_i;
    proj->ai[1] += 1.0f;
    rc = held_use_animation(sim, pl, &use_anim);
    if (rc != TR_TICK_OK)
        return rc;
    {
        int32_t num5 = use_anim * 4;
        int32_t num6;
        int32_t a1;

        if (proj->ai[1] > (float)(num5 * 3))
            proj->ai[1] = (float)num5;
        a1 = (int32_t)proj->ai[1];
        num6 = use_anim + (num5 < a1 ? num5 : a1);
        if (num6 < 2)
            num6 = 2;
        set_dummy_item_time(pl, num6);
    }
    return TR_TICK_OK;
}
