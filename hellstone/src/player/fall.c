/* Player.Update fall-damage block Player.cs:21104-21171.
 * Isolated type-B phase player.Fall. Full Player.Update still returns at
 * UpdateBiomes (Player.cs:14188); this block is not reached from phase
 * player. Hurt overlaps player-npc-collision hurt.c (Player.cs:31431 /
 * 31761). equippedWings is a skipped entity reference; the sim keeps its
 * item type (0 after a type-B restore).
 *
 * SoundEngine.PlaySound is a no-op under Main.dedServ (SoundEngine.cs:87).
 * Dust.NewDust screen-culls / netMode 2 before its own RNG (Dust.cs:158);
 * the NextFloat in the NewDust argument still runs. combatText is
 * schema-skipped presentation.
 */

#include "terraria/player/player.h"

#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"

#include <stdint.h>

enum {
    TR_PLAYER_HURT_COMBAT_X_SITE = 31767u,
    TR_PLAYER_HURT_COMBAT_Y_SITE = 31768u,
    TR_PLAYER_HURT_DUST_SITE = 31951u,
    TR_PLAYER_EYE_JUST_TOOK_DAMAGE = 3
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

static int player_hurt(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t damage,
                       int32_t hit_direction, int32_t cooldown_counter,
                       int dodgeable)
{
    /* Player.Hurt Player.cs:31431 then Hurt(HurtInfo) Player.cs:31761.
     * Fall calls Hurt(ByOther(0|5), damage, 0): hitDirection 0, the default
     * cooldownCounter -1 and dodgeable. ByOther has no source NPC or
     * projectile, so hurt.c's Hurt runs with no ModifyHurt multipliers. */
    return tr_player_hurt(sim, p, damage, hit_direction, cooldown_counter, dodgeable, NULL);
}

static float gravity_scale_num5(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* Player.Update Player.cs:20471-20480. Isolated Fall recomputes num5
     * for the wet / slowFall / space reset at 21169. */
    float num4;
    float num5;

    num4 = (float)sim->world.max_tiles_x / 4200.0f;
    num4 *= num4;
    num5 = (float)((double)(p->position.y / 16.0f - (60.0f + 10.0f * num4))
                   / (sim->world.world_surface / 6.0));
    if (sim->world.remix_world)
        num5 = (float)((double)(p->position.y / 16.0f - (60.0f + 10.0f * num4))
                       / (sim->world.world_surface / 1.0));
    if (sim->world.remix_world) {
        if ((double)num5 < 0.1)
            num5 = 0.1f;
    } else if ((double)num5 < 0.25) {
        num5 = 0.25f;
    }
    if (num5 > 1.0f)
        num5 = 1.0f;
    return num5;
}

static int tile_negates_fall(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;

    if (!sim || !sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!sim->ck->world_owned || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    return tr_tile_sets_negates_fall_damage((int32_t)w->tile_type[id]);
}

int tr_player_fall(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    float num5;
    int32_t num17;
    int32_t num18;
    int32_t num19;
    int32_t num20;
    int32_t num21;
    int32_t num22;
    int32_t num24;
    int32_t num25;
    int flag11;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    /* Player.Update Player.cs:21104. i is the Update slot argument. */
    if (slot != sim->world.my_player)
        return TR_TICK_OK;

    num5 = gravity_scale_num5(sim, p);

    if (p->velocity.y <= 0.0f)
        p->fall_start2 = tr_f32_to_i32(p->position.y / 16.0f);

    if (p->velocity.y == 0.0f) {
        num17 = 25;
        num17 += p->extra_fall;
        num18 = tr_f32_to_i32(p->position.y / 16.0f) - p->fall_start;

        /* Mount.CanFly Mount.cs:2229 and Cart Mount.cs:347. Inactive
         * mounts return false before reading _data. Active mounts need
         * unbound Mount._data (flightTimeMax / Minecart). */
        if (tr_mount_can_fly(p))
            num18 = 0;
        if (p->mount.active && tr_mount_is_cart(p->mount.type)
            && tr_minecart_on_track(sim, p->position.x, p->position.y, p->width, p->height))
            num18 = 0; /* Player.cs:21119 */

        if (p->mount.type == 1)
            num18 = 0;

        if (num18 > 0 || (p->grav_dir == -1.0f && num18 < 0)) {
            num19 = tr_f32_to_i32(p->position.x / 16.0f);
            num20 = tr_f32_to_i32((p->position.x + (float)p->width) / 16.0f);
            num21 = tr_f32_to_i32((p->position.y + (float)p->height + 1.0f)
                                  / 16.0f);
            if (p->grav_dir == -1.0f)
                num21 = tr_f32_to_i32((p->position.y - 1.0f) / 16.0f);
            for (num22 = num19; num22 <= num20; num22++) {
                if (tile_negates_fall(sim, num22, num21)) {
                    num18 = 0;
                    break;
                }
            }
        }

        /* flag11 = equippedWings != null Player.cs:21150 (sim, equips.c). */
        flag11 = sim->player_equipped_wings[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] != 0;

        if (p->stoned) {
            num24 = tr_f32_to_i32(((float)num18 * p->grav_dir - 2.0f) * 20.0f);
            if (num24 > 0) {
                /* PlayerDeathReason.ByOther(5) Player.cs:21151. */
                sim->death_other_reason_plus1 = 6;
                rc = player_hurt(sim, p, num24, 0, -1, 1);
                sim->death_other_reason_plus1 = 0;
                if (rc != TR_TICK_OK)
                    return rc;
                p->immune = 0;
            }
        } else if (((p->grav_dir == 1.0f && num18 > num17)
                    || (p->grav_dir == -1.0f && num18 < -num17))
                   && !p->no_fall_dmg && !flag11) {
            p->immune = 0;
            num25 = tr_f32_to_i32((float)num18 * p->grav_dir - (float)num17) * 10;
            if (p->mount.active)
                num25 = tr_f32_to_i32((float)num25 * tr_mount_fall_damage(p));
            /* PlayerDeathReason.ByOther(0) Player.cs:21159. */
            sim->death_other_reason_plus1 = 1;
            rc = player_hurt(sim, p, num25, 0, -1, 1);
            sim->death_other_reason_plus1 = 0;
            if (rc != TR_TICK_OK)
                return rc;
            /* AchievementsHelper.HandleSpecialEvent Player.cs:21163 is
             * presentation. LUCKY_BREAK fires at statLife <= max/10; the
             * dedicated oracle may NRE and ignoreErrors swallows it. */
        }

        p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);
    }

    if (p->jump > 0 || p->rocket_delay > 0 || p->wet || p->slow_fall
        || (double)num5 < 0.8 || p->tongued)
        p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);

    return TR_TICK_OK;
}
