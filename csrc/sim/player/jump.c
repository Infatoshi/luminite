/* Player.UpdateJumpHeight and Player.JumpMovement.
 * Oracle: Player.cs:16541 UpdateJumpHeight, Player.cs:17368 JumpMovement,
 * ExtraJumpLoader.cs:145 ProcessJumps / 157 RefreshJumps,
 * VanillaExtraJumps.cs:383 CloudInABottleJump.OnStarted.
 *
 * Isolated type-B phases player.UpdateJumpHeight and player.JumpMovement.
 * Full Player.Update still returns at UpdateBiomes (Player.cs:14188).
 * Mounted, merman, sliding extra-jump visuals, and extra-jump types other
 * than Cloud in a Bottle stay fail-closed. Dust.NewDust screen-culls before
 * RNG (Dust.cs:161). Gore.NewGore runs at netMode 0 (Gore.cs:1092).
 */

#include "terraria/player/player.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

enum {
    TR_EXTRA_JUMP_FLIPPER = 0,
    TR_EXTRA_JUMP_BASILISK = 1,
    TR_EXTRA_JUMP_GOAT = 2,
    TR_EXTRA_JUMP_SANTANK = 3,
    TR_EXTRA_JUMP_UNICORN = 4,
    TR_EXTRA_JUMP_SANDSTORM = 5,
    TR_EXTRA_JUMP_BLIZZARD = 6,
    TR_EXTRA_JUMP_FART = 7,
    TR_EXTRA_JUMP_TSUNAMI = 8,
    TR_EXTRA_JUMP_CLOUD = 9
};

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

static int extra_jump_n(const tr_tick_player_t *p)
{
    return (int)(sizeof(p->extra_jumps) / sizeof(p->extra_jumps[0]));
}

static int extra_enabled(const tr_tick_extra_jump_state_t *st)
{
    /* ExtraJumpState.Enabled ExtraJumpState.cs:29. */
    return st->enabled && !st->disabled;
}

static int extra_available(const tr_tick_extra_jump_state_t *st)
{
    /* ExtraJumpState.Available ExtraJumpState.cs:38. */
    return extra_enabled(st) && st->available;
}

static int extra_can_start(const tr_tick_player_t *p, int idx)
{
    /* ExtraJump.CanStart ExtraJump.cs:107. FlipperJump.CanStart
     * VanillaExtraJumps.cs:22. */
    if (idx == TR_EXTRA_JUMP_FLIPPER)
        return p->wet;
    (void)p;
    return 1;
}

static int any_extra_jump_usable(const tr_tick_player_t *p)
{
    int i;
    int n;

    /* Player.AnyExtraJumpUsable Player.TML.cs:645. */
    if (p->block_extra_jumps)
        return 0;
    n = extra_jump_n(p);
    for (i = 0; i < n; i++) {
        if (extra_available(&p->extra_jumps[i]) && extra_can_start(p, i))
            return 1;
    }
    return 0;
}

static void refresh_extra_jumps(tr_tick_player_t *p)
{
    int i;
    int n;

    /* ExtraJumpLoader.RefreshJumps ExtraJumpLoader.cs:157.
     * Vanilla OnRefreshed is empty. PlayerLoader.OnExtraJumpRefreshed is
     * empty without mods. */
    n = extra_jump_n(p);
    for (i = 0; i < n; i++) {
        if (extra_enabled(&p->extra_jumps[i]))
            p->extra_jumps[i].available = 1;
    }
}

int tr_player_update_jump_height(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    /* Player.UpdateJumpHeight Player.cs:16541. */
    {
        int applied = 0;

        rc = tr_mount_try_apply_jump_height(sim, p, &applied);
        if (rc != TR_TICK_OK)
            return rc;
        if (applied)
            goto jump_height_sticky;
    }

    if (p->jump_boost) {
        sim->world.player_jump_height = 20;
        sim->world.player_jump_speed = 6.51f;
    }

    if (p->empress_brooch)
        p->jump_speed_boost += 1.8f;

    if (p->frog_leg_jump_boost) {
        p->jump_speed_boost += 2.4f;
        p->extra_fall += 15;
    }

    if (p->moon_lord_legs) {
        p->jump_speed_boost += 1.8f;
        p->extra_fall += 10;
        sim->world.player_jump_height++;
    }

    if (p->were_wolf) {
        sim->world.player_jump_height += 2;
        sim->world.player_jump_speed += 0.2f;
    }

    if (p->portable_stool_info.is_in_use)
        sim->world.player_jump_height += 5;

    sim->world.player_jump_speed += p->jump_speed_boost;

jump_height_sticky:
    if (p->sticky) {
        sim->world.player_jump_height /= 10;
        sim->world.player_jump_speed /= 5.0f;
    }

    if (p->dazed) {
        sim->world.player_jump_height /= 5;
        sim->world.player_jump_speed /= 2.0f;
    }
    return TR_TICK_OK;
}

static void stomp_give_immune(tr_tick_player_t *p, int32_t time)
{
    /* Player.GiveImmuneTimeForCollisionAttack Player.cs:17344. */
    if (p->time_since_last_immune_get <= 20)
        p->immune_strikes++;
    else
        p->immune_strikes = 1;
    p->time_since_last_immune_get = 0;
    if (p->immune_strikes < 3 && (!p->immune || p->immune_time <= time)) {
        p->immune = 1;
        p->immune_no_blink = 1;
        p->immune_time = time;
    }
}

static int mount_stomp(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot, int32_t damage,
                       int32_t npc_immune, int32_t player_immune, int bounce)
{
    /* getRect().Offset(0, height - 1), Height = 2, Inflate(12, 6), then the
     * first NPC that intersects and noTileCollide || Collision.CanHit. */
    int32_t rx = tr_f32_to_i32(p->position.x) - 12;
    int32_t ry = tr_f32_to_i32(p->position.y) + p->height - 1 - 6;
    int32_t rw = p->width + 24;
    int32_t rh = 2 + 12;
    int32_t n;
    int32_t cap = sim->npc_count < TR_TICK_SIM_NPC_CAP ? sim->npc_count : TR_TICK_SIM_NPC_CAP;
    tr_collision_query_t cq;

    tr_collision_query_init(&cq, sim->ck ? &sim->ck->world : NULL);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    for (n = 0; n < cap && n < 200; n++) {
        tr_tick_npc_t *npc = &sim->npcs[n];
        int32_t nx;
        int32_t ny;
        int32_t dir;
        if (!npc->active || npc->dont_take_damage || npc->friendly
            || npc->immune[slot] != 0)
            continue;
        /* CanNPCBeHitByPlayerOrPlayerProjectile Player.cs:17359. */
        if (p->dont_hurt_critters && tr_npc_sets_counts_as_critter(npc->type))
            continue;
        nx = tr_f32_to_i32(npc->position.x);
        ny = tr_f32_to_i32(npc->position.y);
        if (!(rx < nx + npc->width && nx < rx + rw && ry < ny + npc->height && ny < ry + rh))
            continue;
        if (!npc->no_tile_collide
            && !tr_collision_can_hit(&cq, p->position.x, p->position.y, p->width, p->height,
                                     npc->position.x, npc->position.y, npc->width,
                                     npc->height))
            continue;
        dir = p->direction;
        if (p->velocity.x < 0.0f)
            dir = -1;
        if (p->velocity.x > 0.0f)
            dir = 1;
        /* Slime mount (bounce) passes DamageClass.Summon Player.cs:17392;
         * the UFO stomp none (Generic) Player.cs:17424. */
        if (p->who_am_i == sim->world.my_player)
            TR_TRY(tr_player_apply_damage_to_npc_dc(sim, p, n, damage, 5.0f, dir, 0,
                                                    bounce ? 6 : 1));
        npc->immune[slot] = npc_immune;
        if (bounce)
            p->velocity.y = -10.0f;
        stomp_give_immune(p, player_immune);
        break;
    }
    return TR_TICK_OK;
}

int tr_player_jump_movement(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int flag;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    /* Player.JumpMovement Player.cs:17368. */
    if (p->mount.active && !tr_mount_supported(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED mount.Active JumpMovement type %d Player.cs:17370",
                                (int)p->mount.type);
    if (p->mount.active && (p->mount.type == 3 || p->mount.type == 50)
        && p->wet_slime == 0 && p->velocity.y > 0.0f) {
        /* Player.cs:17370-17399: slime mount stomp, GetTotalDamage(Summon)
         * of 40, knockback 5, immune 10, bounce -10, collision immunity 6. */
        rc = mount_stomp(sim, p, slot,
                         tr_f32_to_i32(tr_player_total_damage_apply(sim, p, 6, 40.0f)), 10,
                         6, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->mount.active && p->mount.type == 17 && p->velocity.y > 0.0f) {
        /* Player.cs:17401-17425: 40 damage, immune 12, collision immunity 12. */
        rc = mount_stomp(sim, p, slot, 40, 12, 12, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (p->control_jump) {
        if (p->sliding)
            p->auto_jump = 0;

        flag = 0;
        if (p->mount.active && (p->mount.type == 3 || p->mount.type == 50)
            && p->wet_slime > 0) {
            p->wet_slime = 0;
            flag = 1;
        }
        if (p->mount.active && p->mount.type == 43 && p->release_jump
            && p->velocity.y != 0.0f)
            p->is_performing_pogostick_tricks = 1; /* Player.cs 17447-17448 */

        if (p->jump > 0) {
            if (p->velocity.y == 0.0f) {
                p->jump = 0;
            } else {
                p->velocity.y = (0.0f - sim->world.player_jump_speed) * p->grav_dir;
                if (p->merman && (!p->mount.active || !tr_mount_is_cart(p->mount.type))) {
                    /* Player.cs 17456-17458. */
                    if (p->swim_time <= 10)
                        p->swim_time = 30;
                } else {
                    p->jump--;
                }
            }
        } else if ((p->sliding || p->velocity.y == 0.0f || flag
                    || any_extra_jump_usable(p))
                   && (p->release_jump
                       || (p->auto_jump && (p->velocity.y == 0.0f || p->sliding)))) {
            if (p->mount.active && tr_mount_is_cart(p->mount.type))
                p->position.y -= 0.001f;
            if (p->sliding || p->velocity.y == 0.0f)
                p->just_jumped = 1;

            p->can_rocket = 0;
            p->rocket_release = 0;
            if (p->velocity.y == 0.0f || p->sliding
                || (p->auto_jump && p->just_jumped))
                refresh_extra_jumps(p);

            if (p->velocity.y == 0.0f || p->sliding || flag) {
                /* Pogo stick jump sound (Player.cs:17538) is skipped on dedServ. */
                p->velocity.y = (0.0f - sim->world.player_jump_speed) * p->grav_dir;
                p->jump = sim->world.player_jump_height;
                if (p->portable_stool_info.is_in_use) {
                    /* Player.cs:17543-17546. */
                    p->position.y -= (float)p->portable_stool_info.height_boost;
                    p->gfx_off_y += (float)p->portable_stool_info.height_boost;
                }
                if (p->sliding)
                    p->velocity.x = (float)(3 * -p->slide_dir);
            } else if (!flag && !p->block_extra_jumps) {
                rc = tr_player_process_extra_jumps(sim, p);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        p->release_jump = 0;
    } else {
        p->jump = 0;
        p->release_jump = 1;
        p->rocket_release = 1;
    }
    return TR_TICK_OK;
}

int tr_tick_player_update_jump_height(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_update_jump_height(sim, slot);
}

int tr_tick_player_jump_movement(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_jump_movement(sim, slot);
}
