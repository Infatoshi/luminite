/* NPC.SpawnNPC night surface, underground, and cavern type tables.
 * Oracle: NPC.cs 64080-64483. Rate math and the spawn-tile search stay in
 * spawn_npc.c. Unreached biomes stay fail-closed. */

#include "terraria/npc/npc_spawn.h"

#include "terraria/npc/npc.h"
#include "terraria/rng_stream.h"

#define UNIMP(sim, line, msg) \
    tr_tick_sim_fail((sim), TR_TICK_ERR_UNIMPLEMENTED, \
                     "UNIMPLEMENTED " msg " NPC.cs:%d", (line))

static int spawn_expert(const tr_tick_sim_t *sim)
{
    /* Main.expertMode (Main.cs 2645-2653): the override, which the world
     * binding fills from the game mode; getGoodWorld fails closed upstream. */
    return tr_npc_expert_mode(sim);
}

static int zone_bit(tr_tick_bits_byte_t z, int bit)
{
    return (z.value & (uint8_t)(1u << bit)) != 0;
}

static int count_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n;
    int32_t c = 0;

    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            c++;
    }
    return c;
}

static int any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    return count_npcs(sim, type) > 0;
}

static int spawn_new(tr_tick_sim_t *sim, int32_t tile_x, int32_t tile_y, int32_t type,
                     int32_t start, int32_t *out_slot)
{
    return tr_npc_new(sim, tile_x * 16 + 8, tile_y * 16, type, start,
                      0.0f, 0.0f, 0.0f, 0.0f, 255, out_slot);
}

static int apply_variant(tr_tick_sim_t *sim, int32_t slot, int32_t net_id)
{
    if (slot < 0 || slot >= 200 || slot >= sim->npc_count)
        return TR_TICK_OK;
    if (!sim->npcs[slot].active)
        return TR_TICK_OK;
    return tr_npc_set_defaults_keep_place(sim, &sim->npcs[slot], net_id);
}

int tr_npc_spawn_night_surface(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t k,
                               int32_t num, int32_t num2, int32_t num3, int32_t num49,
                               int too_windy, int32_t *new_npc)
{
    int32_t slot;
    int rc;

    /* NPC.cs:64080 night surface table. */
    if (!zone_bit(p->zone4, 6) && !too_windy
        && (num49 == 2 || num49 == 477 || num49 == 109 || num49 == 492)
        && !sim->world.raining && (double)num2 <= sim->world.world_surface) {
        /* Firefly, 358 on jungle grass, plus up to four neighbours.
         * NPC.cs 64091-64108. NewNPC's result is not kept in newNPC. */
        int32_t num108;
        if (sim->world.npc_fire_fly_chance <= 0)
            return UNIMP(sim, 64091, "fireFlyChance<=0");
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_chance, 64091u) != 0)
            goto firefly_miss;
        if (sim->world.npc_fire_fly_multiple <= 0)
            return UNIMP(sim, 64097, "fireFlyMultiple<=0");
        num108 = num49 == 109 ? 358 : 355;
        rc = spawn_new(sim, num, num2, num108, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 64097u) == 0) {
            rc = spawn_new(sim, num - 1, num2, num108, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 64100u) == 0) {
            rc = spawn_new(sim, num + 1, num2, num108, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 64103u) == 0) {
            rc = spawn_new(sim, num, num2 - 1, num108, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 64106u) == 0) {
            rc = spawn_new(sim, num, num2 + 1, num108, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        goto done;
    }
firefly_miss:
    if ((sim->world.halloween || zone_bit(p->zone4, 6))
        && tr_rng_next_max(&sim->main_rand, 12, 64099u) == 0) {
        rc = spawn_new(sim, num, num2, 301, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        goto done;
    }
    if (zone_bit(p->zone4, 6) && tr_rng_next_max(&sim->main_rand, 30, 64102u) == 0) {
        rc = spawn_new(sim, num, num2, 316, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        goto done;
    }
    if (zone_bit(p->zone4, 6) && sim->world.hard_mode
        && (double)num2 <= sim->world.world_surface
        && tr_rng_next_max(&sim->main_rand, 10, 64105u) == 0)
        return UNIMP(sim, 64105, "hardMode graveyard");
    if (tr_rng_next_max(&sim->main_rand, 6, 64108u) == 0
        || (sim->world.moon_phase == 4
            && tr_rng_next_max(&sim->main_rand, 2, 64108u) == 0)) {
        if (sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 3, 64109u) == 0) {
            rc = spawn_new(sim, num, num2, 133, 0, &slot);
        } else if (sim->world.halloween && tr_rng_next_max(&sim->main_rand, 2, 64112u) == 0) {
            rc = spawn_new(sim, num, num2,
                           tr_rng_next_range(&sim->main_rand, 317, 319, 64113u), 0, &slot);
        } else if (tr_rng_next_max(&sim->main_rand, 2, 64115u) == 0) {
            rc = spawn_new(sim, num, num2, 2, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            *new_npc = slot;
            if (tr_rng_next_max(&sim->main_rand, 4, 64117u) == 0) {
                rc = apply_variant(sim, slot, -43);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            goto done;
        } else {
            switch (tr_rng_next_max(&sim->main_rand, 5, 64121u)) {
            case 0:
                rc = spawn_new(sim, num, num2, 190, 0, &slot);
                if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 64124u) == 0)
                    rc = apply_variant(sim, slot, -38);
                break;
            case 1:
                rc = spawn_new(sim, num, num2, 191, 0, &slot);
                if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 64129u) == 0)
                    rc = apply_variant(sim, slot, -39);
                break;
            case 2:
                rc = spawn_new(sim, num, num2, 192, 0, &slot);
                if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 64134u) == 0)
                    rc = apply_variant(sim, slot, -40);
                break;
            case 3:
                rc = spawn_new(sim, num, num2, 193, 0, &slot);
                if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 64139u) == 0)
                    rc = apply_variant(sim, slot, -41);
                break;
            default:
                rc = spawn_new(sim, num, num2, 194, 0, &slot);
                if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 64144u) == 0)
                    rc = apply_variant(sim, slot, -42);
                break;
            }
            if (rc != TR_TICK_OK)
                return rc;
            *new_npc = slot;
            goto done;
        }
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        goto done;
    }
    if (sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 50, 64150u) == 0
        && sim->world.blood_moon && !any_npcs(sim, 109)) {
        /* Clown. NPC.cs 64150-64151: NewNPC's result is not kept in newNPC
         * (critters lane). */
        rc = spawn_new(sim, num, num2, 109, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        goto done;
    }
    if (tr_rng_next_max(&sim->main_rand, 250, 64153u) == 0
        && (sim->world.blood_moon || zone_bit(p->zone4, 6))) {
        /* NPC.cs 64153: NewNPC's result is not kept in newNPC. */
        rc = spawn_new(sim, num, num2, 53, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        goto done;
    }
    if (tr_rng_next_max(&sim->main_rand, 250, 64156u) == 0
        && (sim->world.blood_moon || zone_bit(p->zone4, 6))) {
        /* NPC.cs 64156: NewNPC's result is not kept in newNPC. */
        rc = spawn_new(sim, num, num2, 536, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        goto done;
    }
    {
        /* Werewolf on a full moon, else Possessed Armor. NPC.cs 64159-64164
         * (critters lane). */
        int32_t t = -1;
        if (!sim->world.day_time && sim->world.moon_phase == 0 && sim->world.hard_mode
            && tr_rng_next_max(&sim->main_rand, 3, 64159u) != 0)
            t = 104;
        else if (!sim->world.day_time && sim->world.hard_mode
                 && tr_rng_next_max(&sim->main_rand, 3, 64162u) == 0)
            t = 140;
        if (t >= 0) {
            rc = spawn_new(sim, num, num2, t, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            *new_npc = slot;
            goto done;
        }
    }
    if (sim->world.blood_moon && tr_rng_next_max(&sim->main_rand, 5, 64165u) < 2) {
        /* NPC.cs:64166. Next(2) != 0 is Drippler 490, else Blood Zombie 489. */
        int32_t bt = tr_rng_next_max(&sim->main_rand, 2, 64166u) != 0 ? 490 : 489;

        rc = spawn_new(sim, num, num2, bt, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        goto done;
    }
    if (num3 == 147 || num3 == 161 || num3 == 163 || num3 == 164 || num3 == 162) {
        /* NPC.cs:64169. Hard-mode arms short-circuit before their rolls;
         * the last arm is 161, or 431 on half of expert spawns. */
        int32_t st = 161;

        if (!zone_bit(p->zone4, 6) && sim->world.hard_mode
            && tr_rng_next_max(&sim->main_rand, 4, 64169u) == 0)
            st = 169;
        else if (!zone_bit(p->zone4, 6) && sim->world.hard_mode
                 && tr_rng_next_max(&sim->main_rand, 3, 64169u) == 0)
            st = 155;
        else if (spawn_expert(sim) && tr_rng_next_max(&sim->main_rand, 2, 64169u) == 0)
            st = 431;
        rc = spawn_new(sim, num, num2, st, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        goto done;
    }
    if (sim->world.raining && tr_rng_next_max(&sim->main_rand, 2, 64171u) == 0) {
        /* NPC.cs:64172-64178. Umbrella / rain zombie and its two variants. */
        rc = spawn_new(sim, num, num2, 223, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        if (tr_rng_next_max(&sim->main_rand, 3, 64173u) == 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 64174u) == 0)
                rc = apply_variant(sim, slot, -54);
            else
                rc = apply_variant(sim, slot, -55);
            if (rc != TR_TICK_OK)
                return rc;
        }
        goto done;
    }
    {
        int32_t num109 = tr_rng_next_max(&sim->main_rand, 7, 64181u);
        int32_t num110 = 12;
        int32_t max_value4 = 20;

        if (p->consumed_life_crystals == 0) {
            num110 = 5;
            /* Main.CurrentFrameFlags.ActivePlayersCount / 2. Isolated
             * fixtures have 0 or 1 active players, so this is 0. NPC.cs:64190. */
            num110 -= 1 / 2;
            if (num110 < 2)
                num110 = 2;
        }
        if (zone_bit(p->zone4, 6)
            && tr_rng_next_max(&sim->main_rand, max_value4, 64195u) == 0) {
            rc = spawn_new(sim, num, num2, 632, 0, &slot);
        } else if (tr_rng_next_max(&sim->main_rand, num110, 64198u) == 0) {
            /* NPC.cs:64199: 591 on half of expert spawns. */
            int32_t tt = 590;

            if (spawn_expert(sim) && tr_rng_next_max(&sim->main_rand, 2, 64199u) == 0)
                tt = 591;
            rc = spawn_new(sim, num, num2, tt, 0, &slot);
        } else if (sim->world.halloween
                   && tr_rng_next_max(&sim->main_rand, 2, 64201u) == 0) {
            rc = spawn_new(sim, num, num2,
                           tr_rng_next_range(&sim->main_rand, 319, 322, 64202u),
                           0, &slot);
        } else if (sim->world.x_mas
                   && tr_rng_next_max(&sim->main_rand, 2, 64204u) == 0) {
            rc = spawn_new(sim, num, num2,
                           tr_rng_next_range(&sim->main_rand, 331, 333, 64205u),
                           0, &slot);
        } else if (num109 != 1 && spawn_expert(sim)
                   && tr_rng_next_max(&sim->main_rand, 3, 64207u) == 0) {
            /* NPC.cs:64207-64224: expert armed zombies 430, 432-436 (none for
             * num109 == 1). */
            static const int32_t armed[7] = { 430, 0, 432, 433, 434, 435, 436 };

            rc = spawn_new(sim, num, num2, armed[num109], 0, &slot);
        } else {
            int32_t ztype = 3;
            int32_t v0 = -26;
            int32_t v1 = -27;

            switch (num109) {
            case 0: ztype = 3; v0 = -26; v1 = -27; break;
            case 1: ztype = 132; v0 = -28; v1 = -29; break;
            case 2: ztype = 186; v0 = -30; v1 = -31; break;
            case 3: ztype = 187; v0 = -32; v1 = -33; break;
            case 4: ztype = 188; v0 = -34; v1 = -35; break;
            case 5: ztype = 189; v0 = -36; v1 = -37; break;
            default: ztype = 200; v0 = -44; v1 = -45; break;
            }
            rc = spawn_new(sim, num, num2, ztype, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            *new_npc = slot;
            if (tr_rng_next_max(&sim->main_rand, 3, 64229u) == 0) {
                if (tr_rng_next_max(&sim->main_rand, 2, 64230u) == 0)
                    rc = apply_variant(sim, slot, v0);
                else
                    rc = apply_variant(sim, slot, v1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            goto done;
        }
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        goto done;
    }

done:
    /* NPC.cs:64294. Graveyard retargets the just-spawned NPC. */
    if (zone_bit(p->zone4, 6) && *new_npc >= 0 && *new_npc < 200
        && *new_npc < sim->npc_count && sim->npcs[*new_npc].active)
        sim->npcs[*new_npc].target = k;
    return TR_TICK_OK;
}

int tr_npc_spawn_underground(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t num, int32_t num2, int32_t num49,
                             int flag5, int32_t *new_npc)
{
    int32_t slot;
    int rc;

    (void)num2;
    /* NPC.cs:64299 underground / dirt-layer table. flag17 && !flag20. */
    if (!flag5 && tr_rng_next_max(&sim->main_rand, 50, 64299u) == 0
        && !zone_bit(p->zone1, 5)) {
        /* Giant Worm, or Digger in hardmode 2 times in 3. NPC.cs 64300. */
        int32_t wt = 10;
        if (sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 3, 64300u) != 0)
            wt = 95;
        rc = spawn_new(sim, num, num2, wt, 1, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (sim->world.hard_mode) {
        /* Possessed Armor / Toxic Sludge. NPC.cs 64302-64306 (critters lane). */
        int32_t ht = -1;
        if (tr_rng_next_max(&sim->main_rand, 3, 64302u) == 0)
            ht = 140;
        else if (tr_rng_next_max(&sim->main_rand, 4, 64305u) != 0)
            ht = 141;
        if (ht >= 0) {
            rc = spawn_new(sim, num, num2, ht, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            *new_npc = slot;
            return TR_TICK_OK;
        }
    }
    if (sim->world.remix_world)
        return UNIMP(sim, 64308, "remix underground");
    if (num49 == 147 || num49 == 161 || zone_bit(p->zone1, 5)) {
        rc = spawn_new(sim, num, num2, 147, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    rc = spawn_new(sim, num, num2, 1, 0, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    *new_npc = slot;
    if (tr_rng_next_max(&sim->main_rand, 5, 64325u) == 0)
        rc = apply_variant(sim, slot, -9);
    else if (tr_rng_next_max(&sim->main_rand, 2, 64327u) == 0)
        rc = apply_variant(sim, slot, 1);
    else
        rc = apply_variant(sim, slot, -8);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static int cav_put(tr_tick_sim_t *sim, int32_t num, int32_t num2, int32_t type,
                   int32_t start, int32_t *new_npc)
{
    int32_t slot;
    int rc = spawn_new(sim, num, num2, type, start, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    *new_npc = slot;
    return TR_TICK_OK;
}

int tr_npc_spawn_cavern(tr_tick_sim_t *sim, tr_tick_player_t *p,
                        int32_t num, int32_t num2, int32_t num3, int32_t num49,
                        int flag5, int flag9, int flag10, int32_t *new_npc)
{
    int32_t slot;
    int rc;

    const int hm = sim->world.hard_mode;
    const int snow = zone_bit(p->zone1, 5);
    const int hallow = zone_bit(p->zone1, 2);
    const int ice = num3 == 147 || num3 == 161 || num3 == 162;
    const int deep = (double)num2 > (sim->world.rock_layer + (double)sim->world.max_tiles_y) / 2.0;

    /* Cavern table NPC.cs:64336. Rock golem check NPC.cs 64561: hardMode,
     * stone or moss, not snow, Next(60), three tiles above clear. */
    if (hm && (num49 == 1 || num49 == 179 || num49 == 180 || num49 == 181 || num49 == 182
               || num49 == 183 || num49 == 381 || num49 == 534 || num49 == 536
               || num49 == 539 || num49 == 625 || num49 == 627)
        && !snow && tr_rng_next_max(&sim->main_rand, 60, 64566u) == 0
        && !tr_npc_spawn_solid_tile(sim, num - 1, num2 - 4)
        && !tr_npc_spawn_solid_tile(sim, num, num2 - 4)
        && !tr_npc_spawn_solid_tile(sim, num + 1, num2 - 4))
        return cav_put(sim, num, num2, 631, 0, new_npc);
    if (tr_rng_next_max(&sim->main_rand, 60, 64339u) == 0)
        return cav_put(sim, num, num2, snow ? 218 : 217, 0, new_npc);
    /* Chaos Elemental on pearl tiles. NPC.cs 64342. */
    if ((num49 == 116 || num49 == 117 || num49 == 164) && hm && !flag5
        && tr_rng_next_max(&sim->main_rand, 8, 64342u) == 0)
        return cav_put(sim, num, num2, 120, 0, new_npc);
    /* Pigrons on ice. NPC.cs 64345-64352. */
    if ((ice || num3 == 163 || num3 == 164 || num3 == 200) && !flag5 && hm) {
        if (zone_bit(p->zone1, 1) && tr_rng_next_max(&sim->main_rand, 30, 64345u) == 0)
            return cav_put(sim, num, num2, 170, 0, new_npc);
        if (hallow && tr_rng_next_max(&sim->main_rand, 30, 64348u) == 0)
            return cav_put(sim, num, num2, 171, 0, new_npc);
        if (zone_bit(p->zone1, 6) && tr_rng_next_max(&sim->main_rand, 30, 64351u) == 0)
            return cav_put(sim, num, num2, 180, 0, new_npc);
    }
    if (hm && snow && tr_rng_next_max(&sim->main_rand, 10, 64354u) == 0)
        return cav_put(sim, num, num2, 154, 0, new_npc);
    if (!flag5 && tr_rng_next_max(&sim->main_rand, 100, 64357u) == 0 && !hallow) {
        if (hm)
            return cav_put(sim, num, num2, 95, 1, new_npc);
        if (snow)
            return cav_put(sim, num, num2, 185, 0, new_npc);
        return cav_put(sim, num, num2, 10, 1, new_npc);
    }
    if (snow && tr_rng_next_max(&sim->main_rand, 20, 64360u) == 0)
        return cav_put(sim, num, num2, 185, 0, new_npc);
    if (tr_rng_next_max(&sim->main_rand, hm ? 20 : 10, 64363u) == 0) {
        if (snow) {
            rc = spawn_new(sim, num, num2, 184, 0, &slot);
        } else if (tr_rng_next_max(&sim->main_rand, 3, 64367u) == 0) {
            rc = spawn_new(sim, num, num2, 1, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            *new_npc = slot;
            rc = apply_variant(sim, slot, -6);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        } else {
            rc = spawn_new(sim, num, num2, 16, 0, &slot);
        }
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (!hm && tr_rng_next_max(&sim->main_rand, 4, 64375u) == 0) {
        rc = spawn_new(sim, num, num2, 1, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        if (zone_bit(p->zone1, 4))
            rc = apply_variant(sim, slot, -10);
        else if (snow)
            rc = apply_variant(sim, slot, 184);
        else
            rc = apply_variant(sim, slot, -6);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if (tr_rng_next_max(&sim->main_rand, 2, 64384u) != 0) {
        /* NPC.cs 64385; ZoneHallow & Next(2) is a non-short-circuit and. */
        if (hm) {
            int r2 = tr_rng_next_max(&sim->main_rand, 2, 64385u) == 0;
            if (hallow && r2)
                return cav_put(sim, num, num2, 138, 0, new_npc);
        }
        if (zone_bit(p->zone1, 4))
            return cav_put(sim, num, num2, 51, 0, new_npc);
        if (zone_bit(p->zone2, 6) && (num3 == 70 || num3 == 190))
            return cav_put(sim, num, num2, 634, 0, new_npc); /* NPC.cs 64385. */
        if (hm && hallow)
            return cav_put(sim, num, num2, 137, 0, new_npc);
        if (hm && tr_rng_next_max(&sim->main_rand, 6, 64385u) > 0) {
            if (tr_rng_next_max(&sim->main_rand, 3, 64385u) != 0 || !ice)
                return cav_put(sim, num, num2, 93, 0, new_npc);
            return cav_put(sim, num, num2, 150, 0, new_npc);
        }
        if (!ice)
            return cav_put(sim, num, num2, 49, 0, new_npc);
        return cav_put(sim, num, num2, hm ? 169 : 150, 0, new_npc);
    }
    if (tr_rng_next_max(&sim->main_rand, 35, 64387u) == 0 && count_npcs(sim, 453) == 0)
        return cav_put(sim, num, num2, 453, 0, new_npc);
    if (tr_rng_next_max(&sim->main_rand, 80, 64390u) == 0)
        return cav_put(sim, num, num2, 195, 0, new_npc);
    /* Rune Wizard NPC.cs 64393, then Tim 64397: Next(200), then Next(50)
     * only when that fails. */
    if (hm && deep && tr_rng_next_max(&sim->main_rand, 200, 64393u) == 0)
        return cav_put(sim, num, num2, 172, 0, new_npc);
    if (deep) {
        if (tr_rng_next_max(&sim->main_rand, 200, 64397u) == 0)
            return cav_put(sim, num, num2, 45, 0, new_npc);
        if (tr_rng_next_max(&sim->main_rand, 50, 64397u) == 0 && p->has_gem_robe)
            return UNIMP(sim, 64397, "Tim gem robe armor[0]");
    }
    if (flag10 && tr_rng_next_max(&sim->main_rand, 4, 64400u) != 0) {
        /* NPC.cs:64400. Pre-hardmode always 481. */
        int32_t mtype = 481;
        if (!(tr_rng_next_max(&sim->main_rand, 6, 64401u) == 0
              || any_npcs(sim, 480) || !sim->world.hard_mode))
            mtype = 480;
        rc = spawn_new(sim, num, num2, mtype, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (flag9 && tr_rng_next_max(&sim->main_rand, 5, 64403u) != 0) {
        int32_t gtype = (tr_rng_next_max(&sim->main_rand, 6, 64404u) == 0
                         || any_npcs(sim, 483)) ? 482 : 483;
        rc = spawn_new(sim, num, num2, gtype, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    /* NPC.cs 64405-64416. */
    if (hm && tr_rng_next_max(&sim->main_rand, 10, 64405u) != 0) {
        if (tr_rng_next_max(&sim->main_rand, 2, 64406u) != 0)
            return cav_put(sim, num, num2, snow ? 206 : 110, 0, new_npc);
        if (snow)
            return cav_put(sim, num, num2, 197, 0, new_npc);
        rc = spawn_new(sim, num, num2, 77, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        if (deep && tr_rng_next_max(&sim->main_rand, 5, 64414u) == 0)
            rc = apply_variant(sim, slot, -15);
        return rc;
    }
    if (!flag5 && (sim->world.halloween || zone_bit(p->zone4, 6))
        && tr_rng_next_max(&sim->main_rand, 30, 64419u) == 0) {
        rc = spawn_new(sim, num, num2, 316, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (tr_rng_next_max(&sim->main_rand, 20, 64422u) == 0) {
        rc = spawn_new(sim, num, num2, 44, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (num3 == 147 || num3 == 161 || num3 == 162) {
        rc = spawn_new(sim, num, num2,
                       tr_rng_next_max(&sim->main_rand, 15, 64426u) != 0 ? 167 : 185,
                       0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (zone_bit(p->zone1, 5)) {
        rc = spawn_new(sim, num, num2, 185, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (tr_rng_next_max(&sim->main_rand, 3, 64431u) == 0) {
        int32_t a = tr_rng_next_max(&sim->main_rand, 2, 64432u);
        int32_t b = tr_rng_next_max(&sim->main_rand, 3, 64432u);
        rc = spawn_new(sim, num, num2, sim->world.npc_cavern_monster_type[a][b], 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (zone_bit(p->zone2, 6) && (num3 == 70 || num3 == 190)) {
        /* Glowing mushroom biome cavern type 635. NPC.cs 64434 (critters lane). */
        rc = spawn_new(sim, num, num2, 635, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (sim->world.halloween && tr_rng_next_max(&sim->main_rand, 2, 64437u) == 0) {
        rc = spawn_new(sim, num, num2,
                       tr_rng_next_range(&sim->main_rand, 322, 325, 64438u), 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (spawn_expert(sim) && tr_rng_next_max(&sim->main_rand, 3, 64440u) == 0) {
        /* NPC.cs:64440-64443: num111 == 0 gives 449, else 452 (the 450/451
         * arms are unreachable). */
        int32_t num111 = tr_rng_next_max(&sim->main_rand, 4, 64441u);

        rc = spawn_new(sim, num, num2, num111 == 0 ? 449 : 452, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    switch (tr_rng_next_max(&sim->main_rand, 4, 64445u)) {
    case 0:
        rc = spawn_new(sim, num, num2, 21, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        if (tr_rng_next_max(&sim->main_rand, 3, 64448u) == 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 64449u) == 0)
                rc = apply_variant(sim, slot, -47);
            else
                rc = apply_variant(sim, slot, -46);
        }
        break;
    case 1:
        rc = spawn_new(sim, num, num2, 201, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        if (tr_rng_next_max(&sim->main_rand, 3, 64457u) == 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 64458u) == 0)
                rc = apply_variant(sim, slot, -49);
            else
                rc = apply_variant(sim, slot, -48);
        }
        break;
    case 2:
        rc = spawn_new(sim, num, num2, 202, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        if (tr_rng_next_max(&sim->main_rand, 3, 64465u) == 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 64466u) == 0)
                rc = apply_variant(sim, slot, -51);
            else
                rc = apply_variant(sim, slot, -50);
        }
        break;
    default:
        rc = spawn_new(sim, num, num2, 203, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        if (tr_rng_next_max(&sim->main_rand, 3, 64473u) == 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 64474u) == 0)
                rc = apply_variant(sim, slot, -53);
            else
                rc = apply_variant(sim, slot, -52);
        }
        break;
    }
    if (rc != TR_TICK_OK)
        return rc;
    (void)num49;
    return TR_TICK_OK;
}
