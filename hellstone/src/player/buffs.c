/* Player.UpdateBuffs. Named type-B phase.
 * UpdateLifeRegen / UpdateManaRegen live in regen.c.
 * UpdateImmunity lives in immunity.c. Oracle: Player.cs.
 */

#include "terraria/player/player.h"
#include "terraria/light.h"

#include "terraria/tables/buff.h"

#include <math.h>
#include <stddef.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44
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

static void extra_jump_enable_flipper(tr_tick_player_t *p)
{
    /* accFlipper setter Player.cs:1856. ExtraJumpState.Enable + Available. */
    p->extra_jumps[0].enabled = 1;
    p->extra_jumps[0].available = 1;
}

static int apply_buff_type(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t *j)
{
    int32_t type;
    int32_t idx;
    int row;

    idx = *j;
    type = p->buff_type[idx];
    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateBuffs unknown buffType %d Player.cs:8140",
                                (int)type);

    /* Player.cs:8140. Type 1 Obsidian Skin is before the mount table. */
    if (type == 1) {
        /* Obsidian Skin Player.cs:8140-8143. */
        p->lava_immune = 1;
        p->fire_walk = 1;
        p->buff_immune[24] = 1;
        return TR_TICK_OK;
    }
    if (!tr_buff_sets_basic_mount_data_is_null(row)) {
        int32_t mount_id;
        int rc;

        /* Player.cs:8145. Rudolph/Bunny/Slime use the explicit arms below;
         * BasicMountData is the minecart table. */
        mount_id = tr_buff_sets_basic_mount_data_mount_id(row);
        if (!tr_mount_supported(mount_id))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateBuffs BasicMountData buffType %d Player.cs:8145",
                                    (int)type);
        rc = tr_mount_set(sim, p, mount_id,
                          tr_buff_sets_basic_mount_data_face_left(row) ? 1 : 0);
        if (rc != TR_TICK_OK)
            return rc;
        p->buff_time[idx] = 10;
        return TR_TICK_OK;
    }

    switch (type) {
    case 2:
        /* Regeneration Player.cs:8181. */
        p->life_regen += 4;
        return TR_TICK_OK;
    case 3:
        /* Swiftness Player.cs:8184. */
        p->move_speed += 0.25f;
        return TR_TICK_OK;
    case 8:
        /* Featherfall Player.cs:8199. */
        p->slow_fall = 1;
        return TR_TICK_OK;
    case 9:
        /* Spelunker Player.cs:8202. */
        p->find_treasure = 1;
        return TR_TICK_OK;
    case 11:
        /* Shine Player.cs:8211. */
        return tr_light_add(sim, (int32_t)(p->position.x + (float)(p->width / 2)) / 16,
                            (int32_t)(p->position.y + (float)(p->height / 2)) / 16, 0.8f,
                            0.95f, 1.0f);
    case 12:
        /* Night Owl Player.cs:8214. */
        p->night_vision = 1;
        return TR_TICK_OK;
    case 15:
        /* Water Walking Player.cs:8224. */
        p->water_walk = 1;
        return TR_TICK_OK;
    case 18:
        /* Gravitation Player.cs:8236. */
        p->grav_control = 1;
        return TR_TICK_OK;
    case 6:
        /* Mana Regeneration Player.cs:8193. */
        p->mana_regen_buff = 1;
        return TR_TICK_OK;
    case 90: {
        int rc;

        /* Rudolph Player.cs:8922. */
        rc = tr_mount_set(sim, p, 0, 0);
        if (rc != TR_TICK_OK)
            return rc;
        p->buff_time[idx] = 10;
        return TR_TICK_OK;
    }
    case 128: {
        int rc;

        /* Bunny Player.cs:8926. */
        rc = tr_mount_set(sim, p, 1, 0);
        if (rc != TR_TICK_OK)
            return rc;
        p->buff_time[idx] = 10;
        return TR_TICK_OK;
    }
    case 130: {
        int rc;

        /* Slime Player.cs:8934. */
        rc = tr_mount_set(sim, p, 3, 0);
        if (rc != TR_TICK_OK)
            return rc;
        p->buff_time[idx] = 10;
        return TR_TICK_OK;
    }
    case 129:
    case 131:
    case 132:
    case 141:
    case 142:
    case 143:
    case 162:
    case 168:
    case 193:
    case 212:
    case 230:
    case 265:
    case 275:
    case 276:
    case 277:
    case 278:
    case 279:
    case 280:
    case 281:
    case 282:
    case 283:
    case 305:
    case 318:
    case 342: {
        int rc;
        int32_t mount_id = -1;

        /* Remaining mount buffs Player.cs:8930-9038. */
        switch (type) {
        case 129: mount_id = 2; break;
        case 131: mount_id = 4; p->ignore_water = 1;
            extra_jump_enable_flipper(p); break;
        case 132: mount_id = 5; break;
        case 141: mount_id = 7; break;
        case 142: mount_id = 8; break;
        case 143: mount_id = 9; break;
        case 162: mount_id = 10; break;
        case 168: mount_id = 12; p->ignore_water = 1;
            extra_jump_enable_flipper(p); break;
        case 193: mount_id = 14; break;
        case 212: mount_id = 17; break;
        case 230: mount_id = 23; break;
        case 265: mount_id = 37; p->can_float_in_water = 1;
            extra_jump_enable_flipper(p); break;
        case 275: mount_id = 40; break;
        case 276: mount_id = 41; break;
        case 277: mount_id = 42; break;
        case 278: mount_id = 43; break;
        case 279: mount_id = 44; p->ignore_water = 1;
            extra_jump_enable_flipper(p); break;
        case 280: mount_id = 45; break;
        case 281: mount_id = 46; break;
        case 282: mount_id = 47; break;
        case 283: mount_id = 48; break;
        case 305: mount_id = 49; p->ignore_water = 1; p->lava_immune = 1;
            extra_jump_enable_flipper(p); break;
        case 318: mount_id = 50; break;
        case 342: mount_id = 52; break;
        default: break;
        }
        rc = tr_mount_set(sim, p, mount_id, 0);
        if (rc != TR_TICK_OK)
            return rc;
        p->buff_time[idx] = 10;
        return TR_TICK_OK;
    }
    case 9:
        /* Spelunker Player.cs:8202 (the glow is drawn, TileDrawing). */
        p->find_treasure = 1;
        return TR_TICK_OK;
    case 11:
        /* Shine Player.cs:8211. */
        return tr_light_add(sim, (int32_t)(p->position.x + (float)(p->width / 2)) / 16,
                            (int32_t)(p->position.y + (float)(p->height / 2)) / 16, 0.8f, 0.95f, 1.0f);
    case 12:
        /* Night Owl Player.cs:8214 (light decay, light.c). */
        p->night_vision = 1;
        return TR_TICK_OK;
    case 94:
        /* Mana Sickness Player.cs:8446. */
        p->mana_sick = 1;
        p->mana_sick_reduction = sim->world.player_mana_sick_less_dmg
            * ((float)p->buff_time[idx] / (float)sim->world.player_mana_sick_time);
        return TR_TICK_OK;
    default:
        /* Debuff arms live in debuffs.c. */
        return tr_player_apply_debuff_buff(sim, p, j);
    }
}

static int update_hunger_buffs(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;

    /* Player.UpdateHungerBuffs Player.cs:9886. */
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] <= 0 || p->buff_time[i] <= 0)
            continue;
        if (p->buff_type[i] == 332 || p->buff_type[i] == 333
            || p->buff_type[i] == 334) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateHungerBuffs buffType %d Player.cs:9891",
                                    (int)p->buff_type[i]);
        }
    }
    return TR_TICK_OK;
}

int tr_tick_player_update_buffs(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int32_t j;
    int row;
    int rc;

    /* Player.UpdateBuffs Player.cs:8117. Parameter i is unused; whoAmI is. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    if (p->soul_drain > 0 && p->who_am_i == sim->world.my_player) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateBuffs soulDrain AddBuff Player.cs:8124");
    }
    if (sim->world.dont_starve_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateStarvingState Player.cs:8127");
    }

    for (j = 0; j < TR_PLAYER_MAX_BUFFS; j++) {
        if (p->buff_type[j] <= 0 || p->buff_time[j] <= 0)
            continue;
        row = tr_buff_find(p->buff_type[j]);
        if (row < 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateBuffs TimeLeftDoesNotDecrease type %d Player.cs:8134",
                                    (int)p->buff_type[j]);
        }
        if (p->who_am_i == sim->world.my_player
            && !tr_buff_sets_time_left_does_not_decrease(row))
            p->buff_time[j]--;
        /* originalIndex = j; BuffLoader.Update is a no-op with no ModBuff.
         * DelBuff in a debuff arm may decrement j so the compacted slot is
         * visited on the next increment. Player.cs:9859. */
        rc = tr_player_apply_minion_pet_buff(sim, p, &j);
        if (rc < 0)
            return rc;
        if (rc > 0)
            continue;
        rc = apply_buff_type(sim, p, &j);
        if (rc != TR_TICK_OK)
            return rc;
    }

    rc = update_hunger_buffs(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->who_am_i == sim->world.my_player && p->luck_potion != p->old_luck_potion) {
        p->luck_needs_sync = 1;
        p->old_luck_potion = p->luck_potion;
    }
    return TR_TICK_OK;
}
