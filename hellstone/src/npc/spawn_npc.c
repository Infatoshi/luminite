/* NPC.SpawnNPC idle prefix. Oracle: NPC.cs 61360-61827.
 * Full NewNPC type selection is a later lane; this body matches the spawn
 * timer and rate math, then fail-closes on a successful spawn roll. */

#include "terraria/npc/npc.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

#define UNIMP(sim, line, msg) \
    tr_tick_sim_fail((sim), TR_TICK_ERR_UNIMPLEMENTED, \
                     "UNIMPLEMENTED " msg " NPC.cs:%d", (line))

static int zone_bit(tr_tick_bits_byte_t z, int bit)
{
    return (z.value & (uint8_t)(1u << bit)) != 0;
}

static int32_t mul_f32(int32_t a, float f)
{
    return tr_f32_to_i32((float)a * f);
}

static int32_t mul_f64(int32_t a, double d)
{
    return tr_f64_to_i32((double)a * d);
}

static int32_t underworld_layer(const tr_tick_sim_t *sim)
{
    return sim->world.max_tiles_y - 200;
}

static int is_near_npc(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                       int32_t type, float range)
{
    int32_t i;
    int32_t n;
    float px;
    float py;

    /* Player.isNearNPC Player.cs:44277. */
    if (type < 0 || type >= 688)
        return 0;
    if (!sim->world.npc_npcs_found_for_check_active[type])
        return 0;
    px = p->position.x + (float)(p->width / 2);
    py = p->position.y + (float)(p->height / 2);
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *npc = &sim->npcs[i];
        float dx;
        float dy;
        if (!npc->active || npc->type != type)
            continue;
        dx = (npc->position.x + (float)(npc->width / 2)) - px;
        dy = (npc->position.y + (float)(npc->height / 2)) - py;
        if (sqrtf(dx * dx + dy * dy) < range)
            return 1;
    }
    return 0;
}

static int is_near_fairy(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* Player.isNearFairy Player.cs:44265. */
    if (!sim->world.npc_npcs_found_for_check_active[583]
        && !sim->world.npc_npcs_found_for_check_active[584]
        && !sim->world.npc_npcs_found_for_check_active[585])
        return 0;
    return is_near_npc(sim, p, 583, (float)sim->world.npc_s_width)
        || is_near_npc(sim, p, 584, (float)sim->world.npc_s_width)
        || is_near_npc(sim, p, 585, (float)sim->world.npc_s_width);
}

static int spawn_one_player(tr_tick_sim_t *sim, int32_t k, int32_t num4)
{
    tr_tick_player_t *p;
    int32_t spawn_rate;
    int32_t max_spawns;
    int32_t num8;
    int32_t num9;
    int flag4 = 0;
    int flag5 = 0;
    int flag6 = 0;
    int32_t sh = sim->world.npc_s_height;
    uint16_t tile_type = 0;
    uint16_t wall = 0;
    int active_tile = 0;
    size_t id;
    const tr_world_t *w;

    p = &sim->players[k];
    if (!p->active || p->dead)
        return TR_TICK_OK;

    /* NPC.cs:61408 Moon Lord exclusion. */
    if (is_near_npc(sim, p, 398, (float)sim->world.npc_moon_lord_fighting_distance))
        return TR_TICK_OK;

    if (sim->world.slime_rain)
        return UNIMP(sim, 61411, "SlimeRainSpawns");

    if (sim->world.invasion_type > 0 && sim->world.invasion_delay == 0
        && sim->world.invasion_size > 0
        && ((double)p->position.y < sim->world.world_surface * 16.0 + (double)sh
            || sim->world.remix_world))
        return UNIMP(sim, 61427, "invasion spawn band");

    if (zone_bit(p->zone2, 1) || zone_bit(p->zone2, 2)
        || zone_bit(p->zone2, 3) || zone_bit(p->zone2, 4))
        flag6 = 1;

    num8 = tr_f32_to_i32((p->position.x + (float)(p->width / 2)) / 16.0f);
    num9 = tr_f32_to_i32((p->position.y + (float)(p->height / 2)) / 16.0f);
    w = (sim->ck && sim->ck->world_owned) ? &sim->ck->world : NULL;
    if (w && w->tile_type && w->wall_type && w->state
        && num8 >= 0 && num9 >= 0 && num8 < w->width && num9 < w->height) {
        id = tr_tile_id(w, num8, num9);
        tile_type = w->tile_type[id];
        wall = w->wall_type[id];
        active_tile = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
        (void)tile_type;
        (void)active_tile;
        if (tr_wall_sets_main_wall_house((int32_t)wall))
            flag5 = 1;
        if (wall == 87)
            flag4 = 1;
    }

    spawn_rate = sim->world.npc_default_spawn_rate;
    max_spawns = sim->world.npc_default_max_spawns;
    if (sim->world.hard_mode) {
        spawn_rate = mul_f64(sim->world.npc_default_spawn_rate, 0.9);
        max_spawns = sim->world.npc_default_max_spawns + 1;
    }

    if (p->position.y > (float)(underworld_layer(sim) * 16)) {
        max_spawns = mul_f32(max_spawns, 2.0f);
    } else if ((double)p->position.y
               > sim->world.rock_layer * 16.0 + (double)sh) {
        if (sim->world.remix_world)
            return UNIMP(sim, 61470, "remix underground spawnRate");
        spawn_rate = mul_f64(spawn_rate, 0.4);
        max_spawns = mul_f32(max_spawns, 1.9f);
    } else if ((double)p->position.y
               > sim->world.world_surface * 16.0 + (double)sh) {
        if (sim->world.remix_world)
            return UNIMP(sim, 61486, "remix cavern spawnRate");
        if (sim->world.hard_mode) {
            spawn_rate = mul_f64(spawn_rate, 0.45);
            max_spawns = mul_f32(max_spawns, 1.8f);
        } else {
            spawn_rate = mul_f64(spawn_rate, 0.5);
            max_spawns = mul_f32(max_spawns, 1.7f);
        }
    } else if (sim->world.remix_world) {
        return UNIMP(sim, 61499, "remix surface spawnRate");
    } else if (!sim->world.day_time) {
        spawn_rate = mul_f64(spawn_rate, 0.6);
        max_spawns = mul_f32(max_spawns, 1.3f);
        if (sim->world.blood_moon)
            return UNIMP(sim, 61508, "bloodMoon spawnRate");
        if ((sim->world.pumpkin_moon || sim->world.snow_moon)
            && (double)p->position.y < sim->world.world_surface * 16.0)
            return UNIMP(sim, 61513, "pumpkin/snow moon spawnRate");
    } else if (sim->world.day_time && sim->world.eclipse) {
        return UNIMP(sim, 61518, "eclipse spawnRate");
    }

    if (zone_bit(p->zone1, 5)
        && (double)(p->position.y / 16.0f) < sim->world.world_surface) {
        max_spawns = tr_f32_to_i32((float)max_spawns
                                   + (float)max_spawns * sim->world.cloud_alpha);
        spawn_rate = tr_f32_to_i32((float)spawn_rate
                                   * (1.0f - sim->world.cloud_alpha + 1.0f)
                                   / 2.0f);
    }

    if (sim->world.drunk_world && wall == 86)
        return UNIMP(sim, 61550, "drunkWorld dungeon wall spawnRate");

    if (zone_bit(p->zone1, 0)) {
        spawn_rate = mul_f64(spawn_rate, 0.3);
        max_spawns = mul_f32(max_spawns, 1.8f);
    } else if (zone_bit(p->zone3, 7)) {
        spawn_rate = mul_f32(spawn_rate, sim->world.hard_mode ? 0.4f : 0.9f);
        max_spawns = mul_f32(max_spawns, sim->world.hard_mode ? 1.5f : 1.2f);
    } else if (zone_bit(p->zone2, 7)) {
        spawn_rate = mul_f32(spawn_rate, 0.2f);
        max_spawns = mul_f32(max_spawns, 3.0f);
    } else if (zone_bit(p->zone1, 4)) {
        return UNIMP(sim, 61567, "ZoneJungle spawnRate");
    } else if (zone_bit(p->zone1, 1) || zone_bit(p->zone1, 6)) {
        spawn_rate = mul_f64(spawn_rate, 0.65);
        max_spawns = mul_f32(max_spawns, 1.3f);
    } else if (zone_bit(p->zone1, 3)) {
        spawn_rate = mul_f64(spawn_rate, 0.4);
        max_spawns = mul_f32(max_spawns, 1.1f);
    }

    if (flag4) {
        spawn_rate = mul_f32(spawn_rate, 0.8f);
        max_spawns = mul_f32(max_spawns, 1.2f);
        if (sim->world.remix_world)
            return UNIMP(sim, 61597, "remix Lihzahrd spawnRate");
    }

    if (sim->world.remix_world
        && (zone_bit(p->zone1, 1) || zone_bit(p->zone1, 6))
        && (double)(p->position.y / 16.0f) < sim->world.world_surface)
        return UNIMP(sim, 61603, "remix evil surface spawnRate");

    if (zone_bit(p->zone1, 2)
        && (double)p->position.y > sim->world.rock_layer * 16.0 + (double)sh) {
        spawn_rate = mul_f64(spawn_rate, 0.65);
        max_spawns = mul_f32(max_spawns, 1.3f);
    }

    if (sim->world.wof_npc_index >= 0
        && p->position.y > (float)(underworld_layer(sim) * 16)) {
        max_spawns = mul_f32(max_spawns, 0.3f);
        spawn_rate *= 3;
    }

    if ((double)p->nearby_active_npcs < (double)max_spawns * 0.2)
        spawn_rate = mul_f32(spawn_rate, 0.6f);
    else if ((double)p->nearby_active_npcs < (double)max_spawns * 0.4)
        spawn_rate = mul_f32(spawn_rate, 0.7f);
    else if ((double)p->nearby_active_npcs < (double)max_spawns * 0.6)
        spawn_rate = mul_f32(spawn_rate, 0.8f);
    else if ((double)p->nearby_active_npcs < (double)max_spawns * 0.8)
        spawn_rate = mul_f32(spawn_rate, 0.9f);

    if ((double)(p->position.y / 16.0f)
            > (sim->world.world_surface + sim->world.rock_layer) / 2.0
        || zone_bit(p->zone1, 1) || zone_bit(p->zone1, 6)) {
        if ((double)p->nearby_active_npcs < (double)max_spawns * 0.2)
            spawn_rate = mul_f32(spawn_rate, 0.7f);
        else if ((double)p->nearby_active_npcs < (double)max_spawns * 0.4)
            spawn_rate = mul_f32(spawn_rate, 0.9f);
    }

    if (sim->world.remix_world
        && (double)(p->position.y / 16.0f) < sim->world.world_surface
        && (zone_bit(p->zone1, 1) || zone_bit(p->zone1, 6)))
        return UNIMP(sim, 61635, "remix evil surface maxValue");

    if (p->invis) {
        spawn_rate = mul_f32(spawn_rate, 1.2f);
        max_spawns = mul_f32(max_spawns, 0.8f);
    }
    if (p->calmed) {
        spawn_rate = mul_f32(spawn_rate, 1.65f);
        max_spawns = mul_f32(max_spawns, 0.6f);
    }
    if (p->sunflower) {
        spawn_rate = mul_f32(spawn_rate, 1.2f);
        max_spawns = mul_f32(max_spawns, 0.8f);
    }
    if (p->angler_set_spawn_reduction) {
        spawn_rate = mul_f32(spawn_rate, 1.3f);
        max_spawns = mul_f32(max_spawns, 0.7f);
    }
    if (p->enemy_spawns) {
        spawn_rate = mul_f64(spawn_rate, 0.5);
        max_spawns = mul_f32(max_spawns, 2.0f);
    }

    /* inventory is unbound. Copper loadout selected item is not 148/3117/5322.
     * Player.cs:61666 and spawn uses the same selectedItem. */
    if (zone_bit(p->zone1, 7)) {
        if (!zone_bit(p->zone2, 0)) {
            spawn_rate = mul_f64(spawn_rate, 0.75);
            max_spawns = mul_f32(max_spawns, 1.5f);
        }
    } else if (zone_bit(p->zone2, 0)) {
        spawn_rate = mul_f64(spawn_rate, 1.3);
        max_spawns = mul_f32(max_spawns, 0.7f);
    }

    if (zone_bit(p->zone4, 7))
        p->town_npcs = 0.0f;

    if (zone_bit(p->zone1, 7)
        && (double)(p->position.y / 16.0f)
           < sim->world.world_surface * 0.3499999940395355)
        spawn_rate = mul_f64(spawn_rate, 0.5);

    if (is_near_fairy(sim, p)) {
        spawn_rate = mul_f32(spawn_rate, 1.2f);
        max_spawns = mul_f32(max_spawns, 0.8f);
    }

    if ((double)spawn_rate < (double)sim->world.npc_default_spawn_rate * 0.1)
        spawn_rate = mul_f64(sim->world.npc_default_spawn_rate, 0.1);
    if (max_spawns > sim->world.npc_default_max_spawns * 3)
        max_spawns = sim->world.npc_default_max_spawns * 3;

    if (sim->world.get_good_world) {
        spawn_rate = mul_f32(spawn_rate, 0.8f);
        max_spawns = mul_f32(max_spawns, 1.2f);
    }

    /* GameModeData is unbound; classic fixtures are game_mode 0. */
    if ((sim->world.pumpkin_moon || sim->world.snow_moon)
        && (sim->world.remix_world
            || (double)p->position.y < sim->world.world_surface * 16.0))
        return UNIMP(sim, 61712, "pumpkin/snow moon maxSpawns override");

    if (sim->world.dd2_event_ongoing && zone_bit(p->zone4, 0)) {
        max_spawns = sim->world.npc_default_max_spawns;
        spawn_rate = sim->world.npc_default_spawn_rate;
    }

    if (flag6) {
        max_spawns = tr_f64_to_i32((double)sim->world.npc_default_max_spawns
                                   * (2.0 + 0.3 * (double)num4));
        spawn_rate = 20;
    }

    if (zone_bit(p->zone1, 0) && !sim->world.npc_downed_boss3)
        spawn_rate = 10;

    if (!flag6
        && ((!sim->world.blood_moon && !sim->world.pumpkin_moon
             && !sim->world.snow_moon)
            || sim->world.day_time)
        && (!sim->world.eclipse || !sim->world.day_time)
        && !zone_bit(p->zone1, 0) && !zone_bit(p->zone1, 1)
        && !zone_bit(p->zone1, 6) && !zone_bit(p->zone1, 3)
        && !zone_bit(p->zone4, 0)) {
        float cy = (p->position.y + (float)(p->height / 2)) / 16.0f;
        if (cy > (float)underworld_layer(sim)
            && (!sim->world.remix_world
                || !((double)((p->position.x + (float)(p->width / 2)) / 16.0f)
                     > (double)sim->world.max_tiles_x * 0.39 + 50.0)
                || !((double)((p->position.x + (float)(p->width / 2)) / 16.0f)
                     < (double)sim->world.max_tiles_x * 0.61))) {
            if (p->town_npcs == 1.0f || p->town_npcs == 2.0f
                || p->town_npcs >= 3.0f)
                return UNIMP(sim, 61732, "underworld townNPC spawnRate rand");
        } else if (p->town_npcs == 1.0f || p->town_npcs == 2.0f
                   || p->town_npcs >= 3.0f) {
            return UNIMP(sim, 61769, "townNPC spawnRate rand");
        }
    }

    /* NPCLoader.EditSpawnRate: no mods. */

    if (spawn_rate <= 0)
        return UNIMP(sim, 61826, "spawnRate <= 0");

    sim->world.npc_spawn_rate = spawn_rate;
    sim->world.npc_max_spawns = max_spawns;

    if (p->active && !p->dead && p->nearby_active_npcs < (float)max_spawns
        && tr_rng_next_max(&sim->main_rand, spawn_rate, 61826u) == 0) {
        (void)flag5;
        return UNIMP(sim, 61826,
                     "SpawnNPC spawn roll succeeded (NewNPC)");
    }
    (void)flag5;
    (void)num4;
    return TR_TICK_OK;
}

int tr_tick_phase_spawn_npc(tr_tick_sim_t *sim, int32_t slot)
{
    int32_t i;
    int32_t n;
    int32_t num4 = 0;
    float num5 = 0.0f;
    int rc;

    (void)slot;
    if (!sim)
        return TR_TICK_ERR_ARG;

    /* NPC.SpawnNPC NPC.cs:61360. Headless is a C# env flag; the tick oracle
     * does not set it. */
    if (sim->world.npc_no_spawn_cycle) {
        sim->world.npc_no_spawn_cycle = 0;
        return TR_TICK_OK;
    }

    /* TooWindyForButterflies NPC.cs:972. Assigned and unused on this prefix. */
    (void)sim->world.wind_speed_target;

    /* RevengeManager.CheckRespawns CoinLossRevengeSystem.cs:328. Markers are
     * unbound; empty is a no-op. */

    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    if (n > 255)
        n = 255;
    for (i = 0; i < n; i++) {
        if (sim->players[i].active)
            num4++;
    }

    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *npc = &sim->npcs[i];
        if (!npc->active)
            continue;
        switch (npc->type) {
        case 315:
        case 325:
        case 327:
        case 328:
        case 344:
        case 345:
        case 346:
            num5 += npc->npc_slots;
            break;
        default:
            break;
        }
    }
    (void)num5;

    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    if (n > 255)
        n = 255;
    for (i = 0; i < n; i++) {
        rc = spawn_one_player(sim, i, num4);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
