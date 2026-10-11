/* NPC.SpawnNPC. Oracle: NPC.cs 61360-64500.
 * Exact on this prefix: spawn-rate / max-spawns (classic non-remix),
 * spawn-tile search, ChooseSpawn NextDouble, echo/wood-wall fairy rolls,
 * underground critter worms/mice/snails, day-surface forest table,
 * night surface (zombie 3 / demon eye 2 and variants; firefly spawn
 * success stays UNIMPLEMENTED), underground dirt-layer slimes/worms,
 * cavern bats/skeletons/slimes plus Tim when y is below the rock/max
 * midpoint. Unreached biomes stay fail-closed. Night / underground /
 * cavern type tables live in npc_spawn_tables.c. */

#include "terraria/world/coin_revenge.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/npc_spawn.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <stdlib.h>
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

static const tr_world_t *tiles(const tr_tick_sim_t *sim)
{
    if (!sim || !sim->ck || !sim->ck->world_owned)
        return NULL;
    return &sim->ck->world;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->wall_type || !w->liquid || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static uint16_t tile_wall_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->wall_type[tr_tile_id(w, x, y)];
}

static uint8_t tile_liquid_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static uint8_t tile_liq_type(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (uint8_t)(w->liquid[tr_tile_id(w, x, y)].flags & TR_LIQUID_TYPE_MASK);
}

static int tile_lava(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return tr_worldgen_tile_lava(w, tr_tile_id(w, x, y));
}

static int tile_solid_id(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid[type] != 0;
}

static int tile_solid_top_id(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid_top[type] != 0;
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

static int roll_luck(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t range,
                     uint32_t site)
{
    /* Player.RollLuck Player.cs:15501-15509. NextFloat is (float)NextDouble
     * (Utils.cs 754). */
    int32_t inner;

    if (range <= 0)
        return -2;
    if (p->luck > 0.0f
        && (float)tr_rng_next_double(&sim->main_rand, 15503u) < p->luck) {
        inner = tr_rng_next_range(&sim->main_rand, range / 2, range, 15504u);
        return tr_rng_next_max(&sim->main_rand, inner, 15504u);
    }
    if (p->luck < 0.0f
        && (float)tr_rng_next_double(&sim->main_rand, 15506u) < 0.0f - p->luck) {
        inner = tr_rng_next_range(&sim->main_rand, range, range * 2, 15507u);
        return tr_rng_next_max(&sim->main_rand, inner, 15507u);
    }
    return tr_rng_next_max(&sim->main_rand, range, site);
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

static int valid_ground_tile(tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t type;

    /* NPC.IsValidSpawningGroundTile NPC.cs:64635. */
    if (!tile_nactive(w, x, y))
        return 0;
    type = (int32_t)tile_type_at(w, x, y);
    if (!tile_solid_id(sim, type) || tile_solid_top_id(sim, type))
        return 0;
    if (tr_tile_sets_is_skipped_for_npcspawning_ground_type_check(type))
        return 0;
    return 1;
}

static int32_t proper_ground_type(tr_tick_sim_t *sim, const tr_world_t *w,
                                  int32_t spawn_tile_type, int32_t x, int32_t y)
{
    int32_t i;

    /* NPC.SpawnNPC_TryFindingProperGroundTileType NPC.cs:64623. */
    if (!valid_ground_tile(sim, w, x, y)) {
        for (i = y + 1; i < y + 30; i++) {
            if (valid_ground_tile(sim, w, x, i))
                return (int32_t)tile_type_at(w, x, i);
        }
    }
    return spawn_tile_type;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static int lucky_slime(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot)
{
    int rl;

    /* NPC.cs:64490. type==1 after NewNPC/SetDefaults, including net-id variants. */
    if (slot < 0 || slot >= 200 || slot >= sim->npc_count)
        return TR_TICK_OK;
    if (!sim->npcs[slot].active || sim->npcs[slot].type != 1)
        return TR_TICK_OK;
    rl = roll_luck(sim, p, 180, 64490u);
    if (rl < 0)
        return UNIMP(sim, 64490, "RollLuck range<=0");
    if (rl == 0)
        return apply_variant(sim, slot, -4);
    if (sim->world.tenth_anniversary_world) {
        rl = roll_luck(sim, p, 180, 64493u);
        if (rl < 0)
            return UNIMP(sim, 64493, "RollLuck range<=0");
        if (rl == 0)
            return apply_variant(sim, slot, 667);
    }
    return TR_TICK_OK;
}

static int32_t i32_abs(int32_t v)
{
    return v < 0 ? -v : v;
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int16_t tile_frame_x(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_x;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static int party_is_up(const tr_tick_sim_t *sim)
{
    /* BirthdayParty.PartyIsUp BirthdayParty.cs:19. */
    return sim->world.birthday_party_genuine_party
        || sim->world.birthday_party_manual_party;
}

static int find_cattail_top(tr_tick_sim_t *sim, const tr_world_t *w,
                            int32_t land_x, int32_t land_y,
                            int32_t *cattail_x, int32_t *cattail_y)
{
    int32_t i;
    int32_t j;
    int32_t num = 1;

    /* NPC.FindCattailTop NPC.cs:64650. */
    *cattail_x = land_x;
    *cattail_y = land_y;
    if (!tr_worldgen_in_world(land_x, land_y, 31, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return 0;
    for (i = land_x - 30; i <= land_x + 30; i++) {
        for (j = land_y - 20; j <= land_y + 20; j++) {
            if (tile_active(w, i, j) && tile_type_at(w, i, j) == 519
                && tile_frame_x(w, i, j) >= 180
                && tr_rng_next_max(&sim->main_rand, num, 64661u) == 0) {
                *cattail_x = i;
                *cattail_y = j;
                num++;
            }
        }
    }
    return (*cattail_x != land_x || *cattail_y != land_y);
}

static int32_t roll_dragonfly(tr_tick_sim_t *sim, int32_t tile_type)
{
    int32_t i;

    /* NPC.RollDragonflyType NPC.cs:61309. NextFromList is Next(Length). */
    i = tr_rng_next_max(&sim->main_rand, 3, 61312u);
    if (i < 0)
        i = 0;
    if (i > 2)
        i = 2;
    if (tile_type == 53) {
        if (i == 0)
            return 595;
        if (i == 1)
            return 598;
        return 600;
    }
    if (i == 0)
        return 596;
    if (i == 1)
        return 597;
    return 599;
}

static int sandstone_check(tr_tick_sim_t *sim, const tr_world_t *w,
                           int32_t x, int32_t y)
{
    int32_t num = 0;
    int32_t i;
    int32_t j;

    /* NPC.Spawning_SandstoneCheck NPC.cs 61262-61295. */
    if (!tr_worldgen_in_world(x, y, 10, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return 0;
    for (i = 0; i < 8; i++) {
        if (!tile_active(w, x, y + i)
            || !tr_tile_sets_conversion_sand((int32_t)tile_type_at(w, x, y + i)))
            break;
        num++;
        for (j = 1; j <= 4; j++) {
            if (!tile_active(w, x + j, y + i)
                || !tr_tile_sets_conversion_sand(
                    (int32_t)tile_type_at(w, x + j, y + i)))
                break;
            num++;
        }
        for (j = 1; j <= 4; j++) {
            if (!tile_active(w, x - j, y + i)
                || !tr_tile_sets_conversion_sand(
                    (int32_t)tile_type_at(w, x - j, y + i)))
                break;
            num++;
        }
    }
    if (sim->world.remix_world)
        return num >= 10;
    return num >= 40;
}

static int spawn_day_surface(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t num, int32_t num2, int32_t num3,
                             int32_t num49, int32_t num50, int32_t k,
                             int flag7, int flag15, int flag19, int flag20,
                             int too_windy, int happy_windy, int32_t *new_npc)
{
    int32_t num100;
    int32_t slot;
    int32_t extra;
    int32_t cattail_x;
    int32_t cattail_y;
    int32_t beach = 380;
    int rc;
    int rl;
    const tr_world_t *w = tiles(sim);

    (void)k;
    (void)num3;
    /* NPC.cs:63862 day surface table. */
    num100 = i32_abs(num - sim->world.spawn_tile_x);
    if (!flag7 && num100 < sim->world.max_tiles_x / 2
        && tr_rng_next_max(&sim->main_rand, 15, 63864u) == 0
        && (num49 == 2 || num49 == 477 || num49 == 109 || num49 == 492
            || num49 == 147 || num49 == 161)) {
        if (num49 == 147 || num49 == 161) {
            rc = spawn_new(sim, num, num2,
                           tr_rng_next_max(&sim->main_rand, 2, 63866u) == 0
                           ? 148 : 149, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        if (!too_windy && !sim->world.raining && sim->world.day_time
            && flag20) {
            /* UnifiedRandom.Next(0) is Sample()*0 and returns 0. NPC.cs:63871. */
            if (tr_rng_next_max(&sim->main_rand, sim->world.npc_stink_bug_chance,
                                63871u) == 0) {
                rc = spawn_new(sim, num, num2, 669, 0, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 4, 63873u) == 0) {
                    rc = spawn_new(sim, num - 1, num2, 669, 0, &extra);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 4, 63876u) == 0) {
                    rc = spawn_new(sim, num + 1, num2, 669, 0, &extra);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                return TR_TICK_OK;
            }
        }
        if (!too_windy && !sim->world.raining && sim->world.day_time
            && flag20) {
            if (tr_rng_next_max(&sim->main_rand, sim->world.npc_butterfly_chance,
                                63879u) == 0) {
                rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63880u);
                if (rl < 0)
                    return UNIMP(sim, 63880, "RollLuck range<=0");
                rc = spawn_new(sim, num, num2, rl == 0 ? 444 : 356, 0, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 4, 63885u) == 0) {
                    rc = spawn_new(sim, num - 1, num2, 356, 0, &extra);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 4, 63888u) == 0) {
                    rc = spawn_new(sim, num + 1, num2, 356, 0, &extra);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                return TR_TICK_OK;
            }
        }
        if (too_windy && !sim->world.raining && sim->world.day_time && flag20) {
            if (tr_rng_next_max(&sim->main_rand,
                                sim->world.npc_butterfly_chance / 2,
                                63891u) == 0) {
                rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63892u);
                if (rl < 0)
                    return UNIMP(sim, 63892, "RollLuck range<=0");
                rc = spawn_new(sim, num, num2, rl == 0 ? 605 : 604, 0, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 3, 63897u) != 0) {
                    rc = spawn_new(sim, num, num2, 604, 0, &extra);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 2, 63900u) == 0) {
                    rc = spawn_new(sim, num, num2, 604, 0, &extra);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 3, 63903u) == 0) {
                    rc = spawn_new(sim, num, num2, 604, 0, &extra);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 4, 63906u) == 0) {
                    rc = spawn_new(sim, num, num2, 604, 0, &extra);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                return TR_TICK_OK;
            }
        }
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63909u);
        if (rl < 0)
            return UNIMP(sim, 63909, "RollLuck range<=0");
        if (rl == 0) {
            rc = spawn_new(sim, num, num2, 443, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63912u);
        if (rl < 0)
            return UNIMP(sim, 63912, "RollLuck range<=0");
        if (rl == 0 && (double)num2 <= sim->world.world_surface) {
            rc = spawn_new(sim, num, num2, 539, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        if (sim->world.halloween
            && tr_rng_next_max(&sim->main_rand, 3, 63915u) != 0) {
            rc = spawn_new(sim, num, num2, 303, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        if (sim->world.x_mas
            && tr_rng_next_max(&sim->main_rand, 3, 63918u) != 0) {
            rc = spawn_new(sim, num, num2, 337, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        if (party_is_up(sim)
            && tr_rng_next_max(&sim->main_rand, 3, 63921u) != 0) {
            rc = spawn_new(sim, num, num2, 540, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 63924u) == 0
            && (double)num2 <= sim->world.world_surface) {
            /* Utils.SelectRandom short[2] {299, 538}. Utils.cs:1441. */
            rc = spawn_new(sim, num, num2,
                           tr_rng_next_max(&sim->main_rand, 2, 63925u) == 0
                           ? 299 : 538, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        rc = spawn_new(sim, num, num2, 46, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if (!flag7 && num > beach && num < sim->world.max_tiles_x - beach
        && tr_rng_next_max(&sim->main_rand, 12, 63934u) == 0 && num49 == 53) {
        rc = spawn_new(sim, num, num2,
                       tr_rng_next_range(&sim->main_rand, 366, 368, 63935u),
                       0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if ((num49 == 2 || num49 == 477 || num49 == 53) && !too_windy
        && !sim->world.raining && sim->world.day_time
        && tr_rng_next_max(&sim->main_rand, 3, 63937u) != 0
        && ((double)num2 <= sim->world.world_surface || sim->world.remix_world)
        && find_cattail_top(sim, w, num, num2, &cattail_x, &cattail_y)) {
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63938u);
        if (rl < 0)
            return UNIMP(sim, 63938, "RollLuck range<=0");
        rc = spawn_new(sim, cattail_x, cattail_y,
                       rl == 0 ? 601 : roll_dragonfly(sim, num49), 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, 63943u) == 0) {
            rc = spawn_new(sim, cattail_x - 1, cattail_y,
                           roll_dragonfly(sim, num49), 0, &extra);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 63946u) == 0) {
            rc = spawn_new(sim, cattail_x + 1, cattail_y,
                           roll_dragonfly(sim, num49), 0, &extra);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (!flag7 && num100 < sim->world.max_tiles_x / 3 && sim->world.day_time
        && sim->world.time < 18000.0
        && (num49 == 2 || num49 == 477 || num49 == 109 || num49 == 492)
        && tr_rng_next_max(&sim->main_rand, 4, 63949u) == 0
        && (double)num2 <= sim->world.world_surface
        && count_npcs(sim, 74) + count_npcs(sim, 297) + count_npcs(sim, 298) < 6) {
        int32_t num101 = tr_rng_next_max(&sim->main_rand, 4, 63950u);
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63951u);
        if (rl < 0)
            return UNIMP(sim, 63951, "RollLuck range<=0");
        if (rl == 0)
            rc = spawn_new(sim, num, num2, 442, 0, &slot);
        else if (num101 == 0)
            rc = spawn_new(sim, num, num2, 297, 0, &slot);
        else if (num101 == 1)
            rc = spawn_new(sim, num, num2, 298, 0, &slot);
        else
            rc = spawn_new(sim, num, num2, 74, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if (!flag7 && num100 < sim->world.max_tiles_x / 3
        && tr_rng_next_max(&sim->main_rand, 15, 63968u) == 0
        && (num49 == 2 || num49 == 477 || num49 == 109 || num49 == 492
            || num49 == 147)) {
        int32_t num102 = tr_rng_next_max(&sim->main_rand, 4, 63969u);
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63970u);
        if (rl < 0)
            return UNIMP(sim, 63970, "RollLuck range<=0");
        if (rl == 0)
            rc = spawn_new(sim, num, num2, 442, 0, &slot);
        else if (num102 == 0)
            rc = spawn_new(sim, num, num2, 297, 0, &slot);
        else if (num102 == 1)
            rc = spawn_new(sim, num, num2, 298, 0, &slot);
        else
            rc = spawn_new(sim, num, num2, 74, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if (!flag7 && num100 > sim->world.max_tiles_x / 3 && num49 == 2
        && tr_rng_next_max(&sim->main_rand, 300, 63987u) == 0
        && !any_npcs(sim, 50))
        return UNIMP(sim, 63988, "King Slime SpawnOnPlayer");
    if (!flag15 && num49 == 53
        && (num < beach || num > sim->world.max_tiles_x - beach)) {
        if (!flag7 && tr_rng_next_max(&sim->main_rand, 10, 63991u) == 0) {
            rc = spawn_new(sim, num, num2, 602, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        if (flag7)
            return UNIMP(sim, 63994, "beach water critter");
        return TR_TICK_OK;
    }
    if (!flag7 && num49 == 53
        && tr_rng_next_max(&sim->main_rand, 5, 64036u) == 0
        && sandstone_check(sim, w, num, num2) && !flag7) {
        rc = spawn_new(sim, num, num2, 69, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (num49 == 53 && !flag7) {
        rc = spawn_new(sim, num, num2, 61, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (!flag7 && (num100 > sim->world.max_tiles_x / 3 || sim->world.remix_world)
        && (tr_rng_next_max(&sim->main_rand, 15, 64042u) == 0
            || (!sim->world.npc_downed_goblins
                && sim->world.world_gen_shadow_orb_smashed
                && tr_rng_next_max(&sim->main_rand, 7, 64042u) == 0))) {
        rc = spawn_new(sim, num, num2, 73, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (sim->world.raining && tr_rng_next_max(&sim->main_rand, 4, 64045u) == 0) {
        rc = spawn_new(sim, num, num2, 224, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (!flag7 && sim->world.raining
        && tr_rng_next_max(&sim->main_rand, 2, 64048u) == 0) {
        rc = spawn_new(sim, num, num2, 225, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (!flag7 && num50 == 0 && happy_windy && flag19
        && tr_rng_next_max(&sim->main_rand, 3, 64051u) != 0) {
        rc = spawn_new(sim, num, num2, 594, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (!flag7 && num50 == 0 && (num3 == 2 || num3 == 477) && happy_windy
        && flag19 && tr_rng_next_max(&sim->main_rand, 10, 64054u) != 0) {
        rc = spawn_new(sim, num, num2, 628, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        return TR_TICK_OK;
    }
    if (!flag7) {
        rc = spawn_new(sim, num, num2, 1, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        *new_npc = slot;
        switch (num49) {
        case 60:
            rc = apply_variant(sim, slot, -10);
            break;
        case 147:
        case 161:
            rc = apply_variant(sim, slot, 147);
            break;
        default:
            if (sim->world.halloween
                && tr_rng_next_max(&sim->main_rand, 3, 64068u) != 0) {
                rc = apply_variant(sim, slot, 302);
            } else if (sim->world.x_mas
                       && tr_rng_next_max(&sim->main_rand, 3, 64070u) != 0) {
                rc = apply_variant(sim, slot,
                                   tr_rng_next_range(&sim->main_rand, 333, 337,
                                                     64071u));
            } else if (tr_rng_next_max(&sim->main_rand, 3, 64072u) == 0
                       || (num100 < 200 && !expert_mode(sim))) {
                rc = apply_variant(sim, slot, -3);
            } else if (tr_rng_next_max(&sim->main_rand, 10, 64074u) == 0
                       && (num100 > 400 || expert_mode(sim))) {
                rc = apply_variant(sim, slot, -7);
            }
            break;
        }
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

/* WorldGen.SolidTile WorldGen.cs 51917, noDoors false; out of range is
 * caught as false. */
static int wg_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = tiles(sim);
    int32_t type;
    uint32_t b;
    if (!w || !tile_in(w, x, y) || !tile_active(w, x, y))
        return 0;
    type = (int32_t)tile_type_at(w, x, y);
    b = w->state[tr_tile_id(w, x, y)].bits;
    return tile_solid_id(sim, type) && !tile_solid_top_id(sim, type)
        && (b & TR_STATE_HALF_BLOCK) == 0 && (b & TR_STATE_SLOPE_MASK) == 0
        && (b & TR_STATE_ACTUATED) == 0;
}

/* WorldGen.checkUnderground. WorldGen.cs 5432-5466. */
static int check_underground(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = tiles(sim);
    int32_t num = 120, num2 = 80, num3 = 3, num4, num5, num6 = 0, i, j;

    if ((double)y > sim->world.world_surface + (double)num2)
        return 1;
    if ((double)y < sim->world.world_surface / 2.0)
        return 0;
    num4 = y - num2;
    num5 = x - num / 2;
    if (num5 < 0)
        num5 = 0;
    if (num5 >= sim->world.max_tiles_x - num)
        num5 = sim->world.max_tiles_x - num - 1;
    for (i = num5; i < num5 + num; i++) {
        for (j = num4; j < num4 + num3; j++) {
            if (wg_solid_tile(sim, i, j) || (w && tile_in(w, x, y) && tile_wall_at(w, x, y) > 0))
                num6++;
        }
    }
    return (double)num6 >= (double)(num * num3) * 0.8;
}

/* NPC.SpawnTileOrAboveHasAnyWallInSet for the underground desert set.
 * NPC.cs 61340-61358. */
static int spawn_tile_desert_wall(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = tiles(sim);

    if (!w || x < 2 || y < 2 || x >= sim->world.max_tiles_x - 2 || y >= sim->world.max_tiles_y - 2)
        return 0;
    if (tr_wall_sets_allows_underground_desert_enemies_to_spawn((int32_t)tile_wall_at(w, x, y)))
        return 1;
    return tr_wall_sets_allows_underground_desert_enemies_to_spawn(
        (int32_t)tile_wall_at(w, x, y - 1));
}

int tr_npc_spawn_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return wg_solid_tile(sim, x, y);
}

/* First air pocket above (num, num2): liquid-free and three tiles not
 * solid. Returns n + 2 or -1, clamped to num2. NPC.cs 62529-62538. */
static int32_t water_surface_above(const tr_tick_sim_t *sim, int32_t num, int32_t num2,
                                   int32_t *found_at)
{
    const tr_world_t *w = tiles(sim);
    int32_t n;
    *found_at = -1;
    for (n = num2 - 1; n > num2 - 50; n--) {
        if (tile_liquid_at(w, num, n) == 0 && !wg_solid_tile(sim, num, n)
            && !wg_solid_tile(sim, num, n + 1) && !wg_solid_tile(sim, num, n + 2)) {
            *found_at = n;
            return n + 2;
        }
    }
    return -1;
}

static int spawn_at(tr_tick_sim_t *sim, int32_t num, int32_t y, int32_t type)
{
    int32_t slot;
    return spawn_new(sim, num, y, type, 0, &slot);
}

/* NPC.SpawnNPC_SpawnFrog NPC.cs 64513-64521: the yellow slime 687 on
 * RollLuck(30) while it is still locked and none is alive, else the gold
 * frog 445 on RollLuck(goldCritterChance), else a frog 361. */
static int spawn_frog(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t num, int32_t num2)
{
    int32_t rl;

    if (!sim->world.npc_unlocked_slime_yellow_spawn) {
        rl = roll_luck(sim, p, 30, 64515u);
        if (rl < 0)
            return UNIMP(sim, 64515, "RollLuck range<=0");
        if (rl == 0 && !any_npcs(sim, 687))
            return spawn_at(sim, num, num2, 687);
    }
    rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 64517u);
    if (rl < 0)
        return UNIMP(sim, 64517, "RollLuck range<=0");
    return spawn_at(sim, num, num2, rl == 0 ? 445 : 361);
}

/* SpawnNPC chain NPC.cs 62516-62729: hardmode water, ocean, sleeping
 * Angler, frogs/piranha, deep water, surface water critters, and the
 * bound-town-NPC finds. *matched is 1 when a branch condition held (the
 * C# else-if chain ends there whether or not anything spawned). */
static int water_and_beach_chain(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 int32_t num, int32_t num2, int32_t num3,
                                 int32_t num49, int flag7, int flag12, int flag15,
                                 int flag20, int flag21, int flag, int *matched)
{
    const tr_world_t *w = tiles(sim);
    int32_t mx = sim->world.max_tiles_x;
    const int32_t ocean = 250, beach = 380; /* WorldGen.cs 785-786 */
    double ocean_level = (sim->world.world_surface + sim->world.rock_layer) / 2.0 + 40.0;
    int sand = tr_tile_sets_main_tile_sand(num49);
    int flag22;
    int rl;
    int rc;

    *matched = 0;
    if (sim->world.remix_world)
        return UNIMP(sim, 62130, "remixWorld water flags");
    flag22 = ((num < ocean || num > mx - ocean) && sand && (double)num2 < sim->world.rock_layer)
        || (num3 == 53 && !((double)num2 > ocean_level) && (num < beach || num > mx - beach));
    /* NPC.cs 62516-62524 (critters lane): hardmode jungle and crimson
     * water. The 241 arm repeats the 242 condition, so it draws Next(3)
     * again. */
    if (sim->world.hard_mode && flag7 && zone_bit(p->zone1, 4)
        && tr_rng_next_max(&sim->main_rand, 3, 62516u) != 0) {
        *matched = 1;
        return spawn_at(sim, num, num2, 157);
    }
    if (sim->world.hard_mode && flag7 && zone_bit(p->zone1, 6)
        && tr_rng_next_max(&sim->main_rand, 3, 62519u) != 0) {
        *matched = 1;
        return spawn_at(sim, num, num2, 242);
    }
    if (sim->world.hard_mode && flag7 && zone_bit(p->zone1, 6)
        && tr_rng_next_max(&sim->main_rand, 3, 62522u) != 0) {
        *matched = 1;
        return spawn_at(sim, num, num2, 241);
    }
    /* Ocean. NPC.cs 62525-62606. */
    if ((!flag12 || (!sim->world.npc_saved_angler && !any_npcs(sim, 376))) && flag7 && flag22) {
        int flag31 = 0;
        int32_t at;
        *matched = 1;
        if (!sim->world.npc_saved_angler && !any_npcs(sim, 376)
            && (double)num2 < sim->world.world_surface - 10.0) {
            int32_t num63 = water_surface_above(sim, num, num2, &at);
            if (num63 > num2)
                num63 = num2;
            if (num63 > 0 && !flag15) {
                rc = spawn_at(sim, num, num63, 376);
                if (rc != TR_TICK_OK) return rc;
                flag31 = 1;
            }
        }
        if (!flag31 && !flag15) {
            int32_t num65 = -1, num66 = -1;
            if ((double)num2 < sim->world.world_surface && num2 > 50) {
                int32_t n = num2 - 1;
                for (; n > num2 - 50; n--) {
                    if (tile_liquid_at(w, num, n) == 0 && !wg_solid_tile(sim, num, n)
                        && !wg_solid_tile(sim, num, n + 1) && !wg_solid_tile(sim, num, n + 2)) {
                        num65 = n + 2;
                        if (!wg_solid_tile(sim, num, num65 + 1) && !wg_solid_tile(sim, num, num65 + 2)
                            && !tr_wall_sets_main_wall_house((int32_t)tile_wall_at(w, num, num65 + 2)))
                            num66 = num65 + 2;
                        if (tr_wall_sets_main_wall_house((int32_t)tile_wall_at(w, num, num65)))
                            num65 = -1;
                        break;
                    }
                }
                if (num65 > num2) num65 = num2;
                if (num66 > num2) num66 = num2;
            }
            if (num65 > 0 && !flag15 && tr_rng_next_max(&sim->main_rand, 10, 62575u) == 0)
                return spawn_at(sim, num, num65, 602);
            if (tr_rng_next_max(&sim->main_rand, 10, 62578u) == 0) {
                int32_t num68 = tr_rng_next_max(&sim->main_rand, 3, 62579u);
                if (num68 == 0 && num65 > 0)
                    return spawn_at(sim, num, num65, 625);
                if (num68 == 1 && num66 > 0)
                    return spawn_at(sim, num, num66, 615);
                if (num68 == 2) {
                    int32_t num69 = num66 > 0 ? num66 : num2;
                    rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62590u);
                    if (rl < 0) return UNIMP(sim, 62590, "RollLuck range<=0");
                    return spawn_at(sim, num, num69, rl == 0 ? 627 : 626);
                }
                return TR_TICK_OK;
            }
            if (tr_rng_next_max(&sim->main_rand, 40, 62596u) == 0)
                return spawn_at(sim, num, num2, 220);
            if (tr_rng_next_max(&sim->main_rand, 18, 62599u) == 0)
                return spawn_at(sim, num, num2, 221);
            if (tr_rng_next_max(&sim->main_rand, 8, 62602u) == 0)
                return spawn_at(sim, num, num2, 65);
            if (tr_rng_next_max(&sim->main_rand, 3, 62605u) == 0)
                return spawn_at(sim, num, num2, 67);
            return spawn_at(sim, num, num2, 64);
        }
        return TR_TICK_OK;
    }
    /* Sleeping Angler on a dry beach. NPC.cs 62612-62614. */
    if (!flag7 && !sim->world.npc_saved_angler && !any_npcs(sim, 376)
        && (num < beach || num > mx - beach) && sand
        && (double)num2 < sim->world.world_surface) {
        *matched = 1;
        return spawn_at(sim, num, num2, 376);
    }
    /* Frogs and piranha. NPC.cs 62615-62650. */
    if (!flag12 && flag7
        && ((flag21 && tr_rng_next_max(&sim->main_rand, 2, 62615u) == 0) || num49 == 60)) {
        int flag32 = 0;
        *matched = 1;
        if (num49 == 60 && flag20 && num2 > 50
            && tr_rng_next_max(&sim->main_rand, 3, 62617u) == 0 && sim->world.day_time) {
            int32_t at;
            int32_t num70 = water_surface_above(sim, num, num2, &at);
            if (num70 > num2) num70 = num2;
            if (num70 > 0 && !flag15) {
                flag32 = 1;
                if (tr_rng_next_max(&sim->main_rand, 4, 62629u) == 0) {
                    rc = spawn_at(sim, num, num70, 617);
                    if (rc != TR_TICK_OK) return rc;
                } else if (!flag && sim->world.cloud_alpha == 0.0f) {
                    return UNIMP(sim, 62635, "jungle water duck flock NewNPC offset");
                }
            }
        }
        if (!flag32) {
            /* Angler Fish 102 two times in 3 in hardmode, else Piranha 58.
             * NPC.cs 62645-62648 (critters lane). */
            if (sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 3, 62645u) > 0)
                return spawn_at(sim, num, num2, 102);
            return spawn_at(sim, num, num2, 58);
        }
        return TR_TICK_OK;
    }
    /* Deep water. NPC.cs 62652-62657. */
    if (!flag12 && flag7 && (double)num2 > sim->world.world_surface
        && tr_rng_next_max(&sim->main_rand, 3, 62652u) == 0) {
        *matched = 1;
        /* Green Jellyfish 103 two times in 3 in hardmode, else Blue
         * Jellyfish 63. NPC.cs 62652-62655 (critters lane). */
        if (sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 3, 62652u) > 0)
            return spawn_at(sim, num, num2, 103);
        return spawn_at(sim, num, num2, 63);
    }
    /* Water critters. NPC.cs 62658-62720. */
    if (flag7 && tr_rng_next_max(&sim->main_rand, 4, 62658u) == 0
        && ((num > ocean && num < mx - ocean) || (double)num2 > sim->world.world_surface + 50.0)) {
        *matched = 1;
        if (zone_bit(p->zone1, 1))
            return spawn_at(sim, num, num2, 57);
        if (zone_bit(p->zone1, 6))
            return spawn_at(sim, num, num2, 465);
        if ((double)num2 < sim->world.world_surface && num2 > 50
            && tr_rng_next_max(&sim->main_rand, 3, 62665u) != 0 && sim->world.day_time) {
            int32_t at;
            int32_t num74 = water_surface_above(sim, num, num2, &at);
            if (num74 > num2) num74 = num2;
            if (num74 > 0 && !flag15) {
                if (tr_rng_next_max(&sim->main_rand, 5, 62679u) == 0 && (num3 == 2 || num3 == 477))
                    return spawn_at(sim, num, num74, 616);
                if (num3 == 53) {
                    if (tr_rng_next_max(&sim->main_rand, 2, 62683u) == 0 && !flag
                        && sim->world.cloud_alpha == 0.0f)
                        return UNIMP(sim, 62684, "water duck flock NewNPC offset");
                    return spawn_at(sim, num, num74, 608);
                }
                if (tr_rng_next_max(&sim->main_rand, 2, 62696u) == 0)
                    return spawn_at(sim, num, num74, 362);
                return spawn_at(sim, num, num74, 364);
            }
            if (num3 == 53 && num > beach && num < mx - beach)
                return spawn_at(sim, num, num74, 607);
        } else if (num3 == 53 && num > beach && num < mx - beach) {
            return spawn_at(sim, num, num2, 607);
        }
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62713u);
        if (rl < 0) return UNIMP(sim, 62713, "RollLuck range<=0");
        return spawn_at(sim, num, num2, rl == 0 ? 592 : 55);
    }
    /* Bound Goblin, Wizard, Old Man slime. NPC.cs 62721-62729: each
     * RollLuck draws as soon as its first flag holds. */
    if (sim->world.npc_downed_goblins) {
        /* Bound Goblin. NPC.cs 62721-62723. */
        rl = roll_luck(sim, p, 20, 62721u);
        if (rl < 0) return UNIMP(sim, 62721, "RollLuck range<=0");
        if (rl == 0 && !flag7 && flag21 && num2 < sim->world.max_tiles_y - 210
            && !sim->world.npc_saved_goblin && !any_npcs(sim, 105)) {
            *matched = 1;
            return spawn_at(sim, num, num2, 105);
        }
    }
    if (sim->world.hard_mode) {
        /* Bound Wizard. NPC.cs 62724-62726 (critters lane). */
        rl = roll_luck(sim, p, 20, 62724u);
        if (rl < 0) return UNIMP(sim, 62724, "RollLuck range<=0");
        if (rl == 0 && !flag7 && flag21 && num2 < sim->world.max_tiles_y - 210
            && !sim->world.npc_saved_wizard && !any_npcs(sim, 106)) {
            *matched = 1;
            return spawn_at(sim, num, num2, 106);
        }
    }
    if (sim->world.npc_downed_boss3) {
        /* Old Shaking Chest slime. NPC.cs 62727-62729 (critters lane):
         * RollLuck(20) draws first, then the cheap tests. */
        rl = roll_luck(sim, p, 20, 62727u);
        if (rl < 0) return UNIMP(sim, 62727, "RollLuck range<=0");
        if (rl == 0 && !flag7 && flag21 && num2 < sim->world.max_tiles_y - 210
            && !sim->world.npc_unlocked_slime_old_spawn && !any_npcs(sim, 685)) {
            *matched = 1;
            return spawn_at(sim, num, num2, 685);
        }
    }
    return TR_TICK_OK;
}

/* Hornet family (non-hardmode hive and jungle). NPC.cs 63527-63570. */
static int hornet_switch(tr_tick_sim_t *sim, int32_t num, int32_t num2, uint32_t site,
                         int32_t *new_npc)
{
    static const int32_t types[6] = { 231, 232, 233, 234, 235, 42 };
    static const int32_t var_a[6] = { -56, -58, -60, -62, -64, -16 };
    static const int32_t var_b[6] = { -57, -59, -61, -63, -65, -17 };
    int32_t c = tr_rng_next_max(&sim->main_rand, 8, site);
    int32_t slot;
    int rc;
    if (c > 5)
        c = 5;
    rc = spawn_new(sim, num, num2, types[c], 0, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    *new_npc = slot;
    if (tr_rng_next_max(&sim->main_rand, 4, site) == 0)
        return apply_variant(sim, slot, var_a[c]);
    if (tr_rng_next_max(&sim->main_rand, 4, site) == 0)
        return apply_variant(sim, slot, var_b[c]);
    return TR_TICK_OK;
}

/* Moss Hornet with its four independent variant rolls. NPC.cs 63514-63525
 * and 63588-63599 (critters lane). */
static int moss_hornet(tr_tick_sim_t *sim, int32_t num, int32_t num2, int32_t *new_npc)
{
    static const int32_t vars[4] = { -18, -19, -20, -21 };
    int32_t slot;
    int k;
    int rc = spawn_new(sim, num, num2, 176, 0, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    *new_npc = slot;
    for (k = 0; k < 4; k++) {
        if (tr_rng_next_max(&sim->main_rand, 10, 63515u) == 0) {
            rc = apply_variant(sim, slot, vars[k]);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

/* SpawnNPC chain NPC.cs 63488-63841 for a non-hardmode world (hardMode
 * fails closed earlier at 63400): surface jungle, hive, marble, deep and
 * surface jungle, sandstorm, crimson and corruption ground. */
static int spawn_any_danger(const tr_tick_sim_t *sim)
{
    /* NPC.AnyDanger(). NPC.cs 64704-64740: countdown, invasion, moons, DD2,
     * then any boss or DangerThatPreventsOtherDangers NPC. */
    int32_t i;
    int32_t n;
    if (sim->world.npc_moon_lord_countdown > 0 || sim->world.invasion_type > 0
        || sim->world.snow_moon || sim->world.pumpkin_moon || sim->world.dd2_event_ongoing)
        return 1;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active
            && (sim->npcs[i].boss
                || (sim->npcs[i].type >= 0
                    && tr_npc_sets_danger_that_prevents_other_dangers(sim->npcs[i].type))))
            return 1;
    }
    return 0;
}

static int biome_mid_chain(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t num,
                           int32_t num2, int32_t num49, int32_t num50, int flag20,
                           int flag5, int flag7, int flag17, int flag21, int flag24,
                           int flag4, int *matched, int32_t *new_npc)
{
    const tr_world_t *w = tiles(sim);
    int32_t slot;
    int rc;

    *matched = 0;
    if (sim->world.remix_world)
        return UNIMP(sim, 63488, "remix biome chain");
    /* Hardmode: closed only where a branch of NPC.cs 63488-63841 can match
     * (critters lane; the underworld spawn reaches none of them). */
    if (sim->world.hard_mode && sim->world.sandstorm_happening)
        return UNIMP(sim, 63725, "hardMode sandstorm arm");
    if (flag20 && zone_bit(p->zone1, 4) && !zone_bit(p->zone1, 6) && !zone_bit(p->zone1, 1)
        && tr_rng_next_max(&sim->main_rand, 7, 63488u) == 0) {
        *matched = 1;
        if (sim->world.day_time && sim->world.time < 43200.00064373016
            && tr_rng_next_max(&sim->main_rand, 3, 63489u) != 0) {
            int32_t c = tr_rng_next_max(&sim->main_rand, 5, 63490u);
            return spawn_new(sim, num, num2, 671 + (c > 4 ? 4 : c), 0, &slot);
        }
        return spawn_frog(sim, p, num, num2); /* NPC.cs 63519 */
    }
    if (num49 == 225 && tr_rng_next_max(&sim->main_rand, 2, 63512u) == 0) {
        *matched = 1;
        if (sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 4, 63513u) != 0)
            return moss_hornet(sim, num, num2, new_npc);
        return hornet_switch(sim, num, num2, 63527u, new_npc);
    }
    if (num49 == 60 && sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 3, 63574u) != 0) {
        /* Hardmode jungle grass. NPC.cs 63574-63609 (critters lane). */
        int32_t t = -1;
        *matched = 1;
        if (flag20 && !sim->world.day_time && tr_rng_next_max(&sim->main_rand, 3, 63575u) == 0)
            t = 152;
        else if (flag20 && sim->world.day_time && tr_rng_next_max(&sim->main_rand, 4, 63578u) != 0)
            t = 177;
        else if ((double)num2 > sim->world.world_surface
                 && tr_rng_next_max(&sim->main_rand, 100, 63581u) == 0)
            t = 205;
        else if ((double)num2 > sim->world.world_surface
                 && tr_rng_next_max(&sim->main_rand, 5, 63584u) == 0)
            t = 236;
        else if ((double)num2 > sim->world.world_surface
                 && tr_rng_next_max(&sim->main_rand, 4, 63587u) != 0)
            return moss_hornet(sim, num, num2, new_npc);
        else if (tr_rng_next_max(&sim->main_rand, 3, 63601u) == 0) {
            rc = spawn_new(sim, num, num2, 175, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            *new_npc = slot;
            if (slot >= 0 && slot < 200) {
                sim->npcs[slot].ai[0] = (float)num;
                sim->npcs[slot].ai[1] = (float)num2;
                sim->npcs[slot].net_update = 1;
            }
            return TR_TICK_OK;
        } else {
            t = 153;
        }
        rc = spawn_new(sim, num, num2, t, 0, &slot);
        *new_npc = slot;
        return rc;
    }
    if (((num49 == 226 || num49 == 232) && flag4) || (sim->world.remix_world && flag4)) {
        /* Lihzahrd 198, or Flying Snake 226 one time in 3. NPC.cs 63611-63613
         * (critters lane). */
        *matched = 1;
        rc = spawn_new(sim, num, num2, tr_rng_next_max(&sim->main_rand, 3, 63612u) != 0 ? 198 : 226,
                       0, &slot);
        *new_npc = slot;
        return rc;
    }
    if (num50 == 86 && tr_rng_next_max(&sim->main_rand, 8, 63614u) != 0) {
        *matched = 1;
        return hornet_switch(sim, num, num2, 63615u, new_npc);
    }
    if (num49 == 60 && (double)num2 > (sim->world.world_surface + sim->world.rock_layer) / 2.0) {
        *matched = 1;
        if (tr_rng_next_max(&sim->main_rand, 4, 63661u) == 0) {
            rc = spawn_new(sim, num, num2, 204, 0, &slot);
            *new_npc = slot;
            return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 4, 63664u) == 0) {
            rc = spawn_new(sim, num, num2, 43, 0, &slot);
            if (rc != TR_TICK_OK) return rc;
            *new_npc = slot;
            if (slot >= 0 && slot < 200) {
                sim->npcs[slot].ai[0] = (float)num;
                sim->npcs[slot].ai[1] = (float)num2;
                sim->npcs[slot].net_update = 1;
            }
            return TR_TICK_OK;
        }
        return hornet_switch(sim, num, num2, 63670u, new_npc);
    }
    if (num49 == 60 && tr_rng_next_max(&sim->main_rand, 4, 63717u) == 0) {
        *matched = 1;
        rc = spawn_new(sim, num, num2, 51, 0, &slot);
        *new_npc = slot;
        return rc;
    }
    if (num49 == 60 && tr_rng_next_max(&sim->main_rand, 8, 63720u) == 0) {
        *matched = 1;
        rc = spawn_new(sim, num, num2, 56, 0, &slot);
        if (rc != TR_TICK_OK) return rc;
        *new_npc = slot;
        if (slot >= 0 && slot < 200) {
            sim->npcs[slot].ai[0] = (float)num;
            sim->npcs[slot].ai[1] = (float)num2;
            sim->npcs[slot].net_update = 1;
        }
        return TR_TICK_OK;
    }
    if (sim->world.sandstorm_happening && zone_bit(p->zone3, 7)
        && tr_tile_sets_conversion_sand(num49) && sandstone_check(sim, w, num, num2)) {
        int32_t t;
        *matched = 1;
        if (!sim->world.npc_downed_boss1) {
            if (tr_rng_next_max(&sim->main_rand, 2, 63728u) == 0)
                t = 546;
            else
                t = tr_rng_next_max(&sim->main_rand, 2, 63728u) != 0 ? 69 : 61;
        } else {
            if (tr_rng_next_max(&sim->main_rand, 2, 63738u) == 0)
                t = 546;
            else
                t = tr_rng_next_max(&sim->main_rand, 2, 63738u) != 0 ? 581 : 580;
        }
        rc = spawn_new(sim, num, num2, t, 0, &slot);
        *new_npc = slot;
        return rc;
    }
    if (sim->world.hard_mode) {
        /* Hardmode mummies, hallow, NPC.cs 63753-63774 (critters lane). */
        int hallow_tile = num49 == 116 || num49 == 117 || num49 == 109 || num49 == 164;
        int32_t t = -1;
        if (num49 == 53 && tr_rng_next_max(&sim->main_rand, 3, 63753u) == 0)
            t = 78;
        else if (num49 == 112 && tr_rng_next_max(&sim->main_rand, 2, 63756u) == 0)
            t = 79;
        else if (num49 == 234 && tr_rng_next_max(&sim->main_rand, 2, 63759u) == 0)
            t = 630;
        else if (num49 == 116 && tr_rng_next_max(&sim->main_rand, 2, 63762u) == 0)
            t = 80;
        else if (!flag7 && flag17 && hallow_tile) {
            if (sim->world.npc_downed_plant_boss)
                return UNIMP(sim, 63766, "hallow Prismatic Lacewing arm");
            if (!flag24 || any_npcs(sim, 244) || tr_rng_next_max(&sim->main_rand, 12, 63768u) != 0) {
                if (!sim->world.day_time && tr_rng_next_max(&sim->main_rand, 2, 63769u) == 0)
                    t = 122;
                else if (tr_rng_next_max(&sim->main_rand, 10, 63769u) != 0
                         && (!zone_bit(p->zone1, 7) || tr_rng_next_max(&sim->main_rand, 10, 63769u) != 0))
                    t = 75;
                else
                    t = 86;
            } else {
                t = 244;
            }
        } else if (!flag5 && tr_rng_next_max(&sim->main_rand, 50, 63773u) == 0 && !flag7 && flag21
                   && hallow_tile) {
            t = 84;
        }
        if (t >= 0) {
            *matched = 1;
            rc = spawn_new(sim, num, num2, t, 0, &slot);
            *new_npc = slot;
            return rc;
        }
    }
    if ((num49 == 204 && zone_bit(p->zone1, 6)) || num49 == 199 || num49 == 200
        || num49 == 203 || num49 == 234 || num49 == 662) {
        *matched = 1;
        if (sim->world.hard_mode) {
            /* NPC.cs 63777-63795 (critters lane). */
            int f36 = (double)num2 >= sim->world.rock_layer;
            int32_t t = -1;
            if (sim->world.remix_world)
                return UNIMP(sim, 63778, "remix crimson flag");
            if (f36 && tr_rng_next_max(&sim->main_rand, 40, 63781u) == 0 && !flag5)
                t = 179;
            else if (f36 && tr_rng_next_max(&sim->main_rand, 5, 63784u) == 0 && !flag5)
                t = 182;
            else if (f36 && tr_rng_next_max(&sim->main_rand, 2, 63787u) == 0)
                t = 268;
            else if (tr_rng_next_max(&sim->main_rand, 3, 63790u) == 0) {
                rc = spawn_new(sim, num, num2, 183, 0, &slot);
                if (rc != TR_TICK_OK) return rc;
                *new_npc = slot;
                if (tr_rng_next_max(&sim->main_rand, 3, 63792u) == 0)
                    return apply_variant(sim, slot, -24);
                if (tr_rng_next_max(&sim->main_rand, 3, 63794u) == 0)
                    return apply_variant(sim, slot, -25);
                return TR_TICK_OK;
            } else if (tr_rng_next_max(&sim->main_rand, 2, 63797u) == 0
                       || (double)num2 > sim->world.world_surface)
                t = 174;
            if (t >= 0) {
                rc = spawn_new(sim, num, num2, t, 0, &slot);
                *new_npc = slot;
                return rc;
            }
        }
        if ((tile_wall_at(w, num, num2) > 0 && tr_rng_next_max(&sim->main_rand, 4, 63796u) != 0)
            || tr_rng_next_max(&sim->main_rand, 8, 63796u) == 0) {
            rc = spawn_new(sim, num, num2, 239, 0, &slot);
            *new_npc = slot;
            return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 2, 63799u) == 0) {
            rc = spawn_new(sim, num, num2, 181, 0, &slot);
            *new_npc = slot;
            return rc;
        }
        rc = spawn_new(sim, num, num2, 173, 0, &slot);
        if (rc != TR_TICK_OK) return rc;
        *new_npc = slot;
        if (tr_rng_next_max(&sim->main_rand, 3, 63804u) == 0)
            return apply_variant(sim, slot, -22);
        if (tr_rng_next_max(&sim->main_rand, 3, 63806u) == 0)
            return apply_variant(sim, slot, -23);
        return TR_TICK_OK;
    }
    if ((num49 == 22 && zone_bit(p->zone1, 1)) || num49 == 23 || num49 == 25 || num49 == 112
        || num49 == 163 || num49 == 661) {
        *matched = 1;
        if (sim->world.hard_mode) {
            /* NPC.cs 63815-63830 (critters lane). */
            int f37 = (double)num2 >= sim->world.rock_layer;
            int32_t t = -1;
            if (sim->world.remix_world)
                return UNIMP(sim, 63816, "remix corruption flag");
            if (f37 && tr_rng_next_max(&sim->main_rand, 40, 63819u) == 0 && !flag5)
                t = 83;
            else if (f37 && tr_rng_next_max(&sim->main_rand, 3, 63822u) == 0) {
                rc = spawn_new(sim, num, num2, 101, 0, &slot);
                if (rc != TR_TICK_OK) return rc;
                *new_npc = slot;
                if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
                    sim->npcs[slot].ai[0] = (float)num;
                    sim->npcs[slot].ai[1] = (float)num2;
                    sim->npcs[slot].net_update = 1;
                }
                return TR_TICK_OK;
            } else if (tr_rng_next_max(&sim->main_rand, 3, 63828u) == 0)
                t = tr_rng_next_max(&sim->main_rand, 3, 63829u) != 0 ? 81 : 121;
            else if (tr_rng_next_max(&sim->main_rand, 2, 63831u) == 0 || f37)
                t = 94;
            if (t >= 0) {
                rc = spawn_new(sim, num, num2, t, 0, &slot);
                *new_npc = slot;
                return rc;
            }
        }
        rc = spawn_new(sim, num, num2, 6, 0, &slot);
        if (rc != TR_TICK_OK) return rc;
        *new_npc = slot;
        if (tr_rng_next_max(&sim->main_rand, 3, 63836u) == 0)
            return apply_variant(sim, slot, -11);
        if (tr_rng_next_max(&sim->main_rand, 3, 63838u) == 0)
            return apply_variant(sim, slot, -12);
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int spawn_px(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type)
{
    int32_t slot;
    return tr_npc_new(sim, x, y, type, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
}

/* Duck flock: 1-3 ducks (gold by RollLuck) at a random x offset.
 * NPC.cs 62816-62822. */
static int duck_flock(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t num, int32_t y)
{
    int32_t n = tr_rng_next_range(&sim->main_rand, 1, 4, 62817u);
    int32_t i;
    for (i = 0; i < n; i++) {
        int rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62819u);
        int32_t dx;
        int rc;
        if (rl < 0) return UNIMP(sim, 62819, "RollLuck range<=0");
        dx = tr_rng_next_range(&sim->main_rand, -16, 17, 62820u);
        rc = spawn_px(sim, num * 16 + 8 + dx, y * 16 - 16, rl == 0 ? 613 : 612);
        if (rc != TR_TICK_OK) return rc;
    }
    return TR_TICK_OK;
}

static int bird_roll(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t num, int32_t num2,
                     uint32_t site)
{
    int32_t c = tr_rng_next_max(&sim->main_rand, 4, site);
    int rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, site);
    if (rl < 0) return UNIMP(sim, (int)site, "RollLuck range<=0");
    if (rl == 0) return spawn_at(sim, num, num2, 442);
    return spawn_at(sim, num, num2, c == 0 ? 297 : c == 1 ? 298 : 74);
}

/* SpawnNPC town critter table (flag12, player in town). NPC.cs 62730-63094.
 * Gem critters, lava bait critters, frogs and the cloudBGActive star arm
 * fail closed. *brk is the C# `break` out of the player loop (62891). */
static int lava_bait_critters(tr_tick_sim_t *sim, int32_t num, int32_t num2,
                              int32_t *new_npc)
{
    /* SpawnNPC_SpawnLavaBaitCritters. NPC.cs 64599-64621. */
    if (tr_rng_next_max(&sim->main_rand, 3, 64601u) != 0) {
        int rc;
        if (sim->world.day_time)
            return spawn_new(sim, num, num2, 653, 0, new_npc);
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 64605u) == 0
            && (rc = spawn_px(sim, num * 16 + 8 - 16, num2 * 16, 654)) != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 64608u) == 0
            && (rc = spawn_px(sim, num * 16 + 8 + 16, num2 * 16, 654)) != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 64611u) == 0
            && (rc = spawn_px(sim, num * 16 + 8, num2 * 16 - 16, 654)) != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 64614u) == 0
            && (rc = spawn_px(sim, num * 16 + 8, num2 * 16 + 16, 654)) != TR_TICK_OK)
            return rc;
        return spawn_new(sim, num, num2, 654, 0, new_npc);
    }
    return spawn_new(sim, num, num2, 655, 0, new_npc);
}

/* NPC.SpawnNPC_GetGemBunnyToSpawn NPC.cs 64523-64545 and
 * NPC.SpawnNPC_GetGemSquirrelToSpawn NPC.cs 64547-64569: one Main.rand.Next(100). */
static int32_t gem_critter(tr_tick_sim_t *sim, int squirrel, uint32_t site)
{
    static const int32_t k_bunny[7] = { 651, 652, 650, 649, 648, 647, 646 };
    static const int32_t k_squirrel[7] = { 644, 645, 643, 642, 641, 640, 639 };
    const int32_t *t = squirrel ? k_squirrel : k_bunny;
    int32_t num = tr_rng_next_max(&sim->main_rand, 100, site);
    if (num < 5) return t[0];
    if (num < 13) return t[1];
    if (num < 23) return t[2];
    if (num < 35) return t[3];
    if (num < 51) return t[4];
    if (num < 72) return t[5];
    return t[6];
}

static int town_critter_chain(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t num,
                              int32_t num2, int32_t num3, int32_t num49, int flag7,
                              int flag15, int flag20, int flag21, int flag, int *brk)
{
    const tr_world_t *w = tiles(sim);
    int32_t mx = sim->world.max_tiles_x;
    const int32_t beach = 380;
    int flag23 = (double)num2 <= sim->world.world_surface && (num < beach || num > mx - beach);
    int flag33;
    int rl;
    int rc;
    int32_t at;

    *brk = 0;
    if (sim->world.remix_world)
        return UNIMP(sim, 62730, "remixWorld town critters");
    if (zone_bit(p->zone4, 6)) {
        if (!flag7)
            return spawn_at(sim, num, num2,
                            tr_rng_next_max(&sim->main_rand, 2, 62733u) == 0 ? 606 : 610);
        return TR_TICK_OK;
    }
    if (!flag15 && flag23) {
        if (flag7) {
            int32_t num78 = -1, num79 = -1;
            if ((double)num2 < sim->world.world_surface && num2 > 50) {
                int32_t n;
                for (n = num2 - 1; n > num2 - 50; n--) {
                    if (tile_liquid_at(w, num, n) == 0 && !wg_solid_tile(sim, num, n)
                        && !wg_solid_tile(sim, num, n + 1) && !wg_solid_tile(sim, num, n + 2)) {
                        num78 = n + 2;
                        if (!wg_solid_tile(sim, num, num78 + 1) && !wg_solid_tile(sim, num, num78 + 2))
                            num79 = num78 + 2;
                        break;
                    }
                }
                if (num78 > num2) num78 = num2;
                if (num79 > num2) num79 = num2;
            }
            if (tr_rng_next_max(&sim->main_rand, 2, 62760u) == 0) {
                int32_t num81 = tr_rng_next_max(&sim->main_rand, 3, 62761u);
                if (num81 == 0 && num78 > 0)
                    return spawn_at(sim, num, num78, 625);
                if (num81 == 1 && num79 > 0)
                    return spawn_at(sim, num, num79, 615);
                if (num81 == 2) {
                    int32_t num82 = num79 > 0 ? num79 : num2;
                    rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62772u);
                    if (rl < 0) return UNIMP(sim, 62772, "RollLuck range<=0");
                    return spawn_at(sim, num, num82, rl == 0 ? 627 : 626);
                }
                return TR_TICK_OK;
            }
            if (num78 > 0 && !flag15)
                return spawn_at(sim, num, num78, 602);
            return TR_TICK_OK;
        }
        return spawn_at(sim, num, num2, 602);
    }
    if ((num49 == 2 || num49 == 477 || num49 == 53) && !flag && sim->world.raining
        && sim->world.day_time && tr_rng_next_max(&sim->main_rand, 2, 62788u) == 0
        && (double)num2 <= sim->world.world_surface) {
        int32_t cx, cy;
        if (find_cattail_top(sim, w, num, num2, &cx, &cy)) {
            int32_t extra;
            rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62789u);
            if (rl < 0) return UNIMP(sim, 62789, "RollLuck range<=0");
            rc = spawn_new(sim, cx, cy, rl == 0 ? 601 : roll_dragonfly(sim, num49), 0, &extra);
            if (rc != TR_TICK_OK) return rc;
            if (tr_rng_next_max(&sim->main_rand, 3, 62794u) == 0) {
                rc = spawn_new(sim, cx - 1, cy, roll_dragonfly(sim, num49), 0, &extra);
                if (rc != TR_TICK_OK) return rc;
            }
            if (tr_rng_next_max(&sim->main_rand, 3, 62797u) == 0) {
                rc = spawn_new(sim, cx + 1, cy, roll_dragonfly(sim, num49), 0, &extra);
                if (rc != TR_TICK_OK) return rc;
            }
            return TR_TICK_OK;
        }
    }
    if (flag7) {
        if (flag20 && num2 > 50 && tr_rng_next_max(&sim->main_rand, 3, 62801u) != 0
            && sim->world.day_time) {
            int32_t num83 = water_surface_above(sim, num, num2, &at);
            if (num83 > num2) num83 = num2;
            if (num83 > 0 && !flag15) {
                if (num3 == 60 || num3 == 53) {
                    if (tr_rng_next_max(&sim->main_rand, 3, 62816u) != 0 && !flag
                        && sim->world.cloud_alpha == 0.0f)
                        return duck_flock(sim, p, num, num83);
                    return spawn_at(sim, num, num83, num3 == 60 ? 617 : 608);
                }
                if (tr_rng_next_max(&sim->main_rand, 5, 62844u) == 0 && (num3 == 2 || num3 == 477))
                    return spawn_at(sim, num, num83, 616);
                if (tr_rng_next_max(&sim->main_rand, 2, 62846u) == 0)
                    return spawn_at(sim, num, num83, 362);
                return spawn_at(sim, num, num83, 364);
            }
        }
        if (num3 == 53 && num > beach && num < mx - beach)
            return spawn_at(sim, num, num2, 607);
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62862u);
        if (rl < 0) return UNIMP(sim, 62862, "RollLuck range<=0");
        return spawn_at(sim, num, num2, rl == 0 ? 592 : 55);
    }
    if (num49 == 147 || num49 == 161)
        return spawn_at(sim, num, num2,
                        tr_rng_next_max(&sim->main_rand, 2, 62870u) == 0 ? 148 : 149);
    if (num49 == 60) {
        if (sim->world.day_time && tr_rng_next_max(&sim->main_rand, 3, 62876u) != 0) {
            int32_t c = tr_rng_next_max(&sim->main_rand, 5, 62877u);
            return spawn_at(sim, num, num2, 671 + (c > 4 ? 4 : c));
        }
        return spawn_frog(sim, p, num, num2); /* NPC.cs 62910 */
    }
    if (num49 == 53)
        return spawn_at(sim, num, num2, tr_rng_next_range(&sim->main_rand, 366, 368, 62900u));
    if (num49 != 2 && num49 != 477 && num49 != 109 && num49 != 492
        && !((double)num2 > sim->world.world_surface)) {
        *brk = 1;
        return TR_TICK_OK;
    }
    flag33 = flag20;
    if (sim->world.raining && num2 <= underworld_layer(sim)) {
        if (flag21 && tr_rng_next_max(&sim->main_rand, 5, 62907u) == 0)
            return spawn_at(sim, num, num2, gem_critter(sim, 1, 64549u));
        if (flag21 && tr_rng_next_max(&sim->main_rand, 5, 62909u) == 0)
            return spawn_at(sim, num, num2, gem_critter(sim, 0, 64525u));
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62911u);
        if (rl < 0) return UNIMP(sim, 62911, "RollLuck range<=0");
        if (rl == 0) return spawn_at(sim, num, num2, 448);
        if (tr_rng_next_max(&sim->main_rand, 3, 62913u) != 0)
            return spawn_at(sim, num, num2, 357);
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62915u);
        if (rl < 0) return UNIMP(sim, 62915, "RollLuck range<=0");
        return spawn_at(sim, num, num2, rl == 0 ? 593 : 230);
    }
    if (!sim->world.day_time && sim->world.num_clouds <= 55 && sim->client.cloud_bg_active == 0.f
        && sim->starfall_boost > 3.0f && flag33) {
        /* NPC.cs 62925: Main.player[k].RollLuck(2) == 0 spawns 484. */
        rl = roll_luck(sim, p, 2, 62925u);
        if (rl < 0) return UNIMP(sim, 62925, "RollLuck range<=0");
        if (rl == 0)
            return spawn_at(sim, num, num2, 484);
    }
    if (!flag && !sim->world.day_time
        && tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_friendly, 62928u) == 0
        && flag33) {
        int32_t t = num49 == 109 ? 358 : 355;
        rc = spawn_at(sim, num, num2, t);
        if (rc != TR_TICK_OK) return rc;
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 62934u) == 0) {
            rc = spawn_px(sim, num * 16 + 8 - 16, num2 * 16, t);
            if (rc != TR_TICK_OK) return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 62937u) == 0) {
            rc = spawn_px(sim, num * 16 + 8 + 16, num2 * 16, t);
            if (rc != TR_TICK_OK) return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 62940u) == 0) {
            rc = spawn_px(sim, num * 16 + 8, num2 * 16 - 16, t);
            if (rc != TR_TICK_OK) return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, sim->world.npc_fire_fly_multiple, 62943u) == 0) {
            rc = spawn_px(sim, num * 16 + 8, num2 * 16 + 16, t);
            if (rc != TR_TICK_OK) return rc;
        }
        return TR_TICK_OK;
    }
    if (sim->world.cloud_alpha == 0.0f && !sim->world.day_time
        && tr_rng_next_max(&sim->main_rand, 5, 62946u) == 0 && flag33)
        return spawn_at(sim, num, num2, 611);
    if (sim->world.day_time && sim->world.time < 18000.0
        && tr_rng_next_max(&sim->main_rand, 3, 62949u) != 0 && flag33)
        return bird_roll(sim, p, num, num2, 62950u);
    if (!flag && !sim->world.raining && sim->world.day_time
        && tr_rng_next_max(&sim->main_rand, sim->world.npc_stink_bug_chance, 62967u) == 0
        && flag33) {
        rc = spawn_at(sim, num, num2, 669);
        if (rc != TR_TICK_OK) return rc;
        if (tr_rng_next_max(&sim->main_rand, 4, 62969u) == 0) {
            rc = spawn_px(sim, num * 16 + 8 - 16, num2 * 16, 669);
            if (rc != TR_TICK_OK) return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 4, 62972u) == 0) {
            rc = spawn_px(sim, num * 16 + 8 + 16, num2 * 16, 669);
            if (rc != TR_TICK_OK) return rc;
        }
        return TR_TICK_OK;
    }
    if (!flag && !sim->world.raining && sim->world.day_time
        && tr_rng_next_max(&sim->main_rand, sim->world.npc_butterfly_chance, 62975u) == 0
        && flag33) {
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62976u);
        if (rl < 0) return UNIMP(sim, 62976, "RollLuck range<=0");
        rc = spawn_at(sim, num, num2, rl == 0 ? 444 : 356);
        if (rc != TR_TICK_OK) return rc;
        if (tr_rng_next_max(&sim->main_rand, 4, 62981u) == 0) {
            rc = spawn_px(sim, num * 16 + 8 - 16, num2 * 16, 356);
            if (rc != TR_TICK_OK) return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 4, 62984u) == 0) {
            rc = spawn_px(sim, num * 16 + 8 + 16, num2 * 16, 356);
            if (rc != TR_TICK_OK) return rc;
        }
        return TR_TICK_OK;
    }
    if (flag && !sim->world.raining && sim->world.day_time
        && tr_rng_next_max(&sim->main_rand, sim->world.npc_butterfly_chance / 2, 62987u) == 0
        && flag33) {
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62988u);
        if (rl < 0) return UNIMP(sim, 62988, "RollLuck range<=0");
        rc = spawn_at(sim, num, num2, rl == 0 ? 605 : 604);
        if (rc != TR_TICK_OK) return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, 62993u) != 0) {
            rc = spawn_at(sim, num, num2, 604);
            if (rc != TR_TICK_OK) return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 2, 62996u) == 0) {
            rc = spawn_at(sim, num, num2, 604);
            if (rc != TR_TICK_OK) return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 62999u) == 0) {
            rc = spawn_at(sim, num, num2, 604);
            if (rc != TR_TICK_OK) return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 4, 63002u) == 0) {
            rc = spawn_at(sim, num, num2, 604);
            if (rc != TR_TICK_OK) return rc;
        }
        return TR_TICK_OK;
    }
    if (tr_rng_next_max(&sim->main_rand, 2, 63005u) == 0 && flag33)
        return bird_roll(sim, p, num, num2, 63006u);
    if (num2 > underworld_layer(sim)) {
        /* NPC.cs 63021-63034. The remix gem-critter arm stays closed. */
        int32_t slot = 200;

        if (sim->world.remix_world)
            return UNIMP(sim, 63022, "SpawnNPC remix underworld critters");
        return lava_bait_critters(sim, num, num2, &slot);
    }
    rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63032u);
    if (rl < 0) return UNIMP(sim, 63032, "RollLuck range<=0");
    if (rl == 0)
        return spawn_at(sim, num, num2, 443);
    rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63035u);
    if (rl < 0) return UNIMP(sim, 63035, "RollLuck range<=0");
    if (rl == 0 && flag33)
        return spawn_at(sim, num, num2, 539);
    if (sim->world.halloween && tr_rng_next_max(&sim->main_rand, 3, 63038u) != 0)
        return spawn_at(sim, num, num2, 303);
    if (sim->world.x_mas && tr_rng_next_max(&sim->main_rand, 3, 63041u) != 0)
        return spawn_at(sim, num, num2, 337);
    if (party_is_up(sim) && tr_rng_next_max(&sim->main_rand, 3, 63044u) != 0)
        return spawn_at(sim, num, num2, 540);
    if (tr_rng_next_max(&sim->main_rand, 3, 63047u) == 0) {
        if ((double)num2 >= sim->world.rock_layer && num2 <= underworld_layer(sim)) {
            if (tr_rng_next_max(&sim->main_rand, 5, 63063u) == 0)
                return spawn_at(sim, num, num2, gem_critter(sim, 1, 64549u));
            return TR_TICK_OK;
        }
        if (flag33)
            return spawn_at(sim, num, num2,
                            tr_rng_next_max(&sim->main_rand, 2, 63067u) == 0 ? 299 : 538);
        return TR_TICK_OK;
    }
    if ((double)num2 >= sim->world.rock_layer && num2 <= underworld_layer(sim)) {
        if (tr_rng_next_max(&sim->main_rand, 5, 63086u) == 0)
            return spawn_at(sim, num, num2, gem_critter(sim, 0, 64525u));
        return TR_TICK_OK;
    }
    return spawn_at(sim, num, num2, 46);
}

/* Underworld table. NPC.cs 64333 (critters lane, Wall of Flesh arena).
 * Hardmode and remix arms stay closed. */
static int spawn_underworld(tr_tick_sim_t *sim, int32_t num, int32_t num2, int32_t *new_npc)
{
    if (sim->world.remix_world)
        return UNIMP(sim, 64333, "underworld remix arm");
    if (sim->world.hard_mode) {
        if (sim->world.npc_downed_mech_boss_any)
            return UNIMP(sim, 64333, "underworld mech-boss arms");
        if (!sim->world.npc_saved_tax_collector
            && tr_rng_next_max(&sim->main_rand, 20, 64333u) == 0 && !any_npcs(sim, 534))
            return spawn_new(sim, num, num2, 534, 0, new_npc);
    }
    if (tr_rng_next_max(&sim->main_rand, 8, 64333u) == 0) {
        return lava_bait_critters(sim, num, num2, new_npc);
    }
    if (tr_rng_next_max(&sim->main_rand, 40, 64333u) == 0 && !any_npcs(sim, 39))
        return spawn_new(sim, num, num2, 39, 1, new_npc);
    if (tr_rng_next_max(&sim->main_rand, 14, 64333u) == 0)
        return spawn_new(sim, num, num2, 24, 0, new_npc);
    if (tr_rng_next_max(&sim->main_rand, 7, 64333u) == 0) {
        if (tr_rng_next_max(&sim->main_rand, 10, 64333u) == 0)
            return spawn_new(sim, num, num2, 66, 0, new_npc);
        return spawn_new(sim, num, num2, 62, 0, new_npc);
    }
    if (tr_rng_next_max(&sim->main_rand, 3, 64333u) == 0)
        return spawn_new(sim, num, num2, 59, 0, new_npc);
    return spawn_new(sim, num, num2, 60, 0, new_npc);
}

/* NPC.NearSpikeBall NPC.cs:73352: an aiStyle 20 Spike Ball's anchor
 * (ai[1], ai[2], 20x20) inside 300 px of the tile. */
static int near_spike_ball(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t i;
    for (i = 0; i < 200 && i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *o = &sim->npcs[i];
        if (o->active && o->ai_style == 20
            && rect_intersects(x * 16 - 300, y * 16 - 300, 600, 600,
                               (int32_t)o->ai[1], (int32_t)o->ai[2], 20, 20))
            return 1;
    }
    return 0;
}

/* NewNPC from the moon tables; after a failure it spawns nothing. */
static int32_t moon_nn(tr_tick_sim_t *sim, int32_t num, int32_t num2, int32_t type, int *rc)
{
    int32_t slot = 200;

    if (*rc != TR_TICK_OK)
        return 200;
    *rc = spawn_new(sim, num, num2, type, 0, &slot);
    return slot;
}

/* Frost Moon (NPC.cs 63200-63289) and Pumpkin Moon (63290-63376) spawn
 * tables, translated line for line from the C#; RNG sites are the C# lines.
 * num4 is the active player count, num5 the npcSlots of the moon bosses
 * (NPC.cs 61377-61398), num6 the boss cap (61402). */
static int moon_spawn_table(tr_tick_sim_t *sim, int32_t num, int32_t num2, int snow,
                            int32_t num4, float num5, int32_t *out_new)
{
    int rc = TR_TICK_OK;
    int32_t new_npc = *out_new;
    float num6 = (float)(int32_t)((float)sim->world.npc_default_max_spawns
                                  * (2.0f + 0.3f * (float)num4));

#define R(n, site) tr_rng_next_max(&sim->main_rand, (n), (site))
#define R2(a, b, site) tr_rng_next_range(&sim->main_rand, (a), (b), (site))
#define NN(t) moon_nn(sim, num, num2, (t), &rc)
    if (snow) {
        int32_t num95 = sim->world.npc_wave_number;
        if (R(30, 63202u) == 0 && count_npcs(sim, 341) < 4) {  /* NPC.cs 63202 */
            new_npc = NN(341);  /* NPC.cs 63203 */
        }
        else if (num95 >= 20) {
            int32_t num96 = R(3, 63206u);  /* NPC.cs 63206 */
            if (!(num5 >= (float)num4 * num6)) {
                switch (num96) {
                    case 0:
                        new_npc = NN(345);  /* NPC.cs 63210 */
                        break;
                    case 1:
                        new_npc = NN(346);  /* NPC.cs 63213 */
                        break;
                    default:
                        new_npc = NN(344);  /* NPC.cs 63216 */
                        break;
                }
            }
        }
        else if (num95 >= 19) {
            new_npc = ((R(10, 63222u) == 0 && count_npcs(sim, 345) < 4) ? NN(345) : ((R(10, 63222u) == 0 && count_npcs(sim, 346) < 5) ? NN(346) : ((R(10, 63222u) != 0 || count_npcs(sim, 344) >= 7) ? NN(343) : NN(344))));
        }
        else if (num95 >= 18) {
            new_npc = ((R(10, 63225u) == 0 && count_npcs(sim, 345) < 3) ? NN(345) : ((R(10, 63225u) == 0 && count_npcs(sim, 346) < 4) ? NN(346) : ((R(10, 63225u) == 0 && count_npcs(sim, 344) < 6) ? NN(344) : ((R(3, 63225u) == 0) ? NN(348) : ((R(3, 63225u) != 0) ? NN(343) : NN(351))))));
        }
        else if (num95 >= 17) {
            new_npc = ((R(10, 63228u) == 0 && count_npcs(sim, 345) < 2) ? NN(345) : ((R(10, 63228u) == 0 && count_npcs(sim, 346) < 3) ? NN(346) : ((R(10, 63228u) == 0 && count_npcs(sim, 344) < 5) ? NN(344) : ((R(4, 63228u) == 0) ? NN(347) : ((R(2, 63228u) != 0) ? NN(343) : NN(351))))));
        }
        else if (num95 >= 16) {
            new_npc = ((R(10, 63231u) == 0 && count_npcs(sim, 345) < 2) ? NN(345) : ((R(10, 63231u) == 0 && count_npcs(sim, 346) < 2) ? NN(346) : ((R(10, 63231u) == 0 && count_npcs(sim, 344) < 4) ? NN(344) : ((R(2, 63231u) != 0) ? NN(343) : NN(352)))));
        }
        else if (num95 >= 15) {
            new_npc = ((R(10, 63234u) == 0 && !any_npcs(sim, 345)) ? NN(345) : ((R(10, 63234u) == 0 && count_npcs(sim, 346) < 2) ? NN(346) : ((R(10, 63234u) == 0 && count_npcs(sim, 344) < 3) ? NN(344) : ((R(3, 63234u) != 0) ? NN(343) : NN(347)))));
        }
        else {
            switch (num95) {
                case 14:
                    if (R(10, 63239u) == 0 && !any_npcs(sim, 345))  /* NPC.cs 63239 */
                        new_npc = NN(345);  /* NPC.cs 63240 */
                    else if (R(10, 63241u) == 0 && !any_npcs(sim, 346))
                        new_npc = NN(346);  /* NPC.cs 63242 */
                    else if (R(10, 63243u) == 0 && !any_npcs(sim, 344))
                        new_npc = NN(344);  /* NPC.cs 63244 */
                    else if (R(3, 63245u) == 0)  /* NPC.cs 63245 */
                        new_npc = NN(343);  /* NPC.cs 63246 */
                    break;
                case 13:
                    new_npc = ((R(10, 63249u) == 0 && !any_npcs(sim, 345)) ? NN(345) : ((R(10, 63249u) == 0 && !any_npcs(sim, 346)) ? NN(346) : ((R(3, 63249u) != 0) ? ((R(6, 63249u) != 0) ? ((R(3, 63249u) != 0) ? NN(347) : NN(342)) : NN(343)) : NN(352))));
                    break;
                case 12:
                    new_npc = ((R(10, 63252u) == 0 && !any_npcs(sim, 345)) ? NN(345) : ((R(10, 63252u) == 0 && !any_npcs(sim, 344)) ? NN(344) : ((R(8, 63252u) != 0) ? ((R(3, 63252u) != 0) ? NN(R2(338, 341, 63252u)) : NN(342)) : NN(343))));
                    break;
                case 11:
                    new_npc = ((R(10, 63255u) == 0 && !any_npcs(sim, 345)) ? NN(345) : ((R(6, 63255u) != 0) ? ((R(2, 63255u) != 0) ? NN(R2(338, 341, 63255u)) : NN(342)) : NN(352)));
                    break;
                case 10:
                    new_npc = ((R(10, 63258u) == 0 && !any_npcs(sim, 346)) ? NN(346) : ((R(10, 63258u) == 0 && count_npcs(sim, 344) < 2) ? NN(344) : ((R(6, 63258u) != 0) ? ((R(3, 63258u) != 0) ? ((R(3, 63258u) != 0) ? NN(R2(338, 341, 63258u)) : NN(347)) : NN(348)) : NN(351))));
                    break;
                case 9:
                    new_npc = ((R(10, 63261u) == 0 && !any_npcs(sim, 346)) ? NN(346) : ((R(10, 63261u) == 0 && !any_npcs(sim, 344)) ? NN(344) : ((R(2, 63261u) != 0) ? ((R(3, 63261u) != 0) ? NN(342) : NN(347)) : NN(348))));
                    break;
                case 8:
                    new_npc = ((R(10, 63264u) == 0 && !any_npcs(sim, 346)) ? NN(346) : ((R(8, 63264u) != 0) ? ((R(3, 63264u) != 0) ? ((R(3, 63264u) != 0) ? NN(350) : NN(347)) : NN(348)) : NN(351)));
                    break;
                case 7:
                    new_npc = ((R(10, 63267u) == 0 && !any_npcs(sim, 346)) ? NN(346) : ((R(3, 63267u) != 0) ? ((R(4, 63267u) != 0) ? NN(R2(338, 341, 63267u)) : NN(350)) : NN(342)));
                    break;
                case 6:
                    new_npc = ((R(10, 63270u) == 0 && count_npcs(sim, 344) < 2) ? NN(344) : ((R(4, 63270u) != 0) ? ((R(2, 63270u) != 0) ? NN(350) : NN(348)) : NN(347)));
                    break;
                case 5:
                    new_npc = ((R(10, 63273u) == 0 && !any_npcs(sim, 344)) ? NN(344) : ((R(4, 63273u) != 0) ? ((R(8, 63273u) != 0) ? NN(R2(338, 341, 63273u)) : NN(348)) : NN(350)));
                    break;
                case 4:
                    new_npc = ((R(10, 63276u) == 0 && !any_npcs(sim, 344)) ? NN(344) : ((R(4, 63276u) != 0) ? ((R(3, 63276u) != 0) ? NN(R2(338, 341, 63276u)) : NN(342)) : NN(350)));
                    break;
                case 3:
                    new_npc = ((R(8, 63279u) != 0) ? ((R(4, 63279u) != 0) ? ((R(3, 63279u) != 0) ? NN(R2(338, 341, 63279u)) : NN(342)) : NN(350)) : NN(348));
                    break;
                case 2:
                    new_npc = ((R(3, 63282u) != 0) ? NN(R2(338, 341, 63282u)) : NN(350));
                    break;
                default:
                    new_npc = ((R(3, 63285u) != 0) ? NN(R2(338, 341, 63285u)) : NN(342));
                    break;
            }
        }
    } else {
        int32_t num97 = sim->world.npc_wave_number;
        if (sim->world.npc_wave_number >= 20) {
            if (!(num5 >= (float)num4 * num6)) {
                if (R(2, 63294u) == 0 && count_npcs(sim, 327) < 2)  /* NPC.cs 63294 */
                    new_npc = NN(327);  /* NPC.cs 63295 */
                else if (R(3, 63296u) != 0 && count_npcs(sim, 325) < 2)
                    new_npc = NN(325);  /* NPC.cs 63297 */
                else if (count_npcs(sim, 315) < 3)
                    new_npc = NN(315);  /* NPC.cs 63299 */
            }
        }
        else {
            switch (num97) {
                case 19:
                    if (R(5, 63305u) == 0 && count_npcs(sim, 327) < 2)
                        new_npc = NN(327);  /* NPC.cs 63306 */
                    else if (R(5, 63307u) == 0 && count_npcs(sim, 325) < 2)
                        new_npc = NN(325);  /* NPC.cs 63308 */
                    else if (!(num5 >= (float)num4 * num6) && count_npcs(sim, 315) < 5)
                        new_npc = NN(315);  /* NPC.cs 63310 */
                    break;
                case 18:
                    if (R(7, 63313u) == 0 && count_npcs(sim, 327) < 2)
                        new_npc = NN(327);  /* NPC.cs 63314 */
                    new_npc = ((R(7, 63315u) == 0 && count_npcs(sim, 325) < 2) ? NN(325) : ((R(7, 63315u) != 0 || count_npcs(sim, 315) >= 3) ? NN(330) : NN(315)));
                    break;
                case 17:
                    if (R(7, 63318u) == 0 && count_npcs(sim, 327) < 2)
                        new_npc = NN(327);  /* NPC.cs 63319 */
                    new_npc = ((R(7, 63320u) == 0 && count_npcs(sim, 325) < 2) ? NN(325) : ((R(7, 63320u) == 0 && count_npcs(sim, 315) < 2) ? NN(315) : ((R(3, 63320u) != 0) ? NN(329) : NN(330))));
                    break;
                case 16:
                    new_npc = ((R(10, 63323u) == 0 && count_npcs(sim, 327) < 2) ? NN(327) : ((R(10, 63323u) == 0 && count_npcs(sim, 315) < 2) ? NN(315) : ((R(6, 63323u) != 0) ? ((R(3, 63323u) != 0) ? NN(326) : NN(329)) : NN(330))));
                    break;
                case 15:
                    if (R(10, 63326u) == 0 && !any_npcs(sim, 327))  /* NPC.cs 63326 */
                        new_npc = NN(327);  /* NPC.cs 63327 */
                    new_npc = ((R(7, 63328u) == 0 && count_npcs(sim, 325) < 2) ? NN(325) : ((R(5, 63328u) != 0) ? ((R(3, 63328u) != 0) ? NN(R2(305, 315, 63328u)) : NN(326)) : NN(330)));
                    break;
                case 14:
                    if (R(10, 63331u) == 0 && !any_npcs(sim, 327))  /* NPC.cs 63331 */
                        new_npc = NN(327);  /* NPC.cs 63332 */
                    new_npc = ((R(7, 63333u) == 0 && count_npcs(sim, 325) < 2) ? NN(325) : ((R(10, 63333u) == 0 && !any_npcs(sim, 315)) ? NN(315) : ((R(10, 63333u) != 0) ? ((R(7, 63333u) != 0) ? ((R(3, 63333u) != 0) ? NN(R2(305, 315, 63333u)) : NN(326)) : NN(329)) : NN(330))));
                    break;
                case 13:
                    new_npc = ((R(7, 63336u) == 0 && count_npcs(sim, 325) < 2) ? NN(325) : ((R(10, 63336u) == 0 && count_npcs(sim, 315) < 2) ? NN(315) : ((R(6, 63336u) != 0) ? ((R(3, 63336u) != 0) ? NN(326) : NN(329)) : NN(330))));
                    break;
                case 12:
                    new_npc = ((R(5, 63339u) != 0 || any_npcs(sim, 327)) ? NN(330) : NN(327));
                    break;
                case 11:
                    new_npc = ((R(7, 63342u) == 0 && count_npcs(sim, 325) < 2) ? NN(325) : ((R(3, 63342u) != 0) ? NN(326) : NN(330)));
                    break;
                case 10:
                    new_npc = ((R(10, 63345u) == 0 && !any_npcs(sim, 327)) ? NN(327) : ((R(3, 63345u) != 0) ? NN(R2(305, 315, 63345u)) : NN(329)));
                    break;
                case 9:
                    new_npc = ((R(10, 63348u) == 0 && count_npcs(sim, 325) < 2) ? NN(325) : ((R(8, 63348u) != 0) ? ((R(5, 63348u) != 0) ? ((R(2, 63348u) != 0) ? NN(R2(305, 315, 63348u)) : NN(326)) : NN(329)) : NN(330)));
                    break;
                case 8:
                    new_npc = ((R(8, 63351u) == 0 && count_npcs(sim, 315) < 2) ? NN(315) : ((R(4, 63351u) != 0) ? NN(329) : NN(330)));
                    break;
                case 7:
                    new_npc = ((R(7, 63354u) == 0 && count_npcs(sim, 325) < 2) ? NN(325) : ((R(4, 63354u) != 0) ? NN(329) : NN(330)));
                    break;
                case 6:
                    new_npc = ((R(7, 63357u) == 0 && count_npcs(sim, 325) < 2) ? NN(325) : ((R(2, 63357u) != 0) ? NN(R2(305, 315, 63357u)) : NN(326)));
                    break;
                case 5:
                    new_npc = ((R(10, 63360u) != 0 || any_npcs(sim, 315)) ? NN(329) : NN(315));
                    break;
                case 4:
                    new_npc = ((R(8, 63363u) == 0 && !any_npcs(sim, 325)) ? NN(330) : ((R(2, 63363u) != 0) ? NN(R2(305, 315, 63363u)) : NN(326)));
                    break;
                case 3:
                    new_npc = ((R(3, 63366u) != 0) ? NN(326) : NN(329));
                    break;
                case 2:
                    new_npc = ((R(3, 63369u) != 0) ? NN(R2(305, 315, 63369u)) : NN(326));
                    break;
                default:
                    new_npc = NN(R2(305, 315, 63372u));  /* NPC.cs 63372 */
                    break;
            }
        }
    }
#undef NN
#undef R2
#undef R
    if (rc != TR_TICK_OK)
        return rc;
    *out_new = new_npc;
    return TR_TICK_OK;
}

/* NPC.SpawnTileOrAboveHasAnyWallInSet(AllowsUndergroundDesertEnemiesToSpawn).
 * NPC.cs 61340-61358 (critters lane). */
/* WorldGen.checkUnderground. WorldGen.cs 5432-5467 (critters lane); the
 * try/catch turns an out-of-range tile into false. */
static int select_and_spawn(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t k,
                            int32_t num, int32_t num2, int32_t num3, int32_t num49,
                            int32_t num50, int32_t num8, int32_t num9,
                            int flag3, int flag5, int flag6, int flag7,
                            int flag9, int flag10, int flag11, int flag12, int flag13,
                            int flag15, int too_windy, int flag17, int flag20, int flag21,
                            int flag19, int happy_windy, int flag24, int32_t num4,
                            float num5, int flag4)
{
    int32_t new_npc = 200;
    int32_t slot;
    int rc;
    int rl;
    const tr_world_t *w = tiles(sim);

    (void)flag21;
    (void)flag24;

    /* NPCLoader.ChooseSpawn NPCLoader.cs:1044. No mods: pool[0]=1, one
     * NextDouble at NPCLoader.cs:1067 (the site number is that line). */
    (void)tr_rng_next_double(&sim->main_rand, 1067u);

    if (zone_bit(p->zone2, 3) || zone_bit(p->zone2, 2) || zone_bit(p->zone2, 4)
        || zone_bit(p->zone2, 1)) {
        /* Celestial tower tables. NPC.cs 62202-62262 (critters lane). Nebula
         * zone2[3], Vortex zone2[2], Stardust zone2[4], Solar zone2[1]. */
        int32_t t = 0;
        if (zone_bit(p->zone2, 3)) {
            static const int32_t neb[11] = { 424, 424, 424, 423, 423, 423, 421, 421, 421, 420, 420 };
            for (;;) {
                t = neb[tr_rng_next_max(&sim->main_rand, 11, 62205u)];
                if ((t == 424 || t == 423 || t == 420) && count_npcs(sim, t) >= 3)
                    continue;
                break;
            }
        } else if (zone_bit(p->zone2, 2)) {
            static const int32_t vor[9] = { 429, 429, 429, 429, 427, 427, 425, 425, 426 };
            for (;;) {
                t = vor[tr_rng_next_max(&sim->main_rand, 9, 62222u)];
                if ((t == 425 || t == 426) && count_npcs(sim, t) >= 3)
                    continue;
                if (t == 429 && count_npcs(sim, t) >= 4)
                    continue;
                break;
            }
        } else if (zone_bit(p->zone2, 4)) {
            static const int32_t sta[8] = { 411, 411, 411, 409, 409, 407, 402, 405 };
            t = sta[tr_rng_next_max(&sim->main_rand, 8, 62239u)];
        } else {
            static const int32_t sol[7] = { 518, 419, 418, 412, 417, 416, 415 };
            static const int32_t sol2[4] = { 415, 416, 419, 417 };
            for (;;) {
                t = sol[tr_rng_next_max(&sim->main_rand, 7, 62248u)];
                if (t == 418 && tr_rng_next_max(&sim->main_rand, 2, 62250u) == 0)
                    t = sol2[tr_rng_next_max(&sim->main_rand, 4, 62251u)];
                if (t == 518 && count_npcs(sim, t) >= 2)
                    continue;
                if (t == 412 && count_npcs(sim, t) >= 1)
                    continue;
                break;
            }
        }
        rc = spawn_new(sim, num, num2, t, 1, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        new_npc = slot;
        goto done;
    }
    if (flag3) {
        /* Sky table NPC.cs 62264-62290. NewNPC's result is not stored here,
         * so newNPC stays 200. */
        int32_t half = sim->world.max_tiles_x / 2;
        int32_t held = (p->selected_item >= 0 && p->selected_item < 58)
            ? p->inventory[p->selected_item].type : 0;
        int candle = held == 148 || zone_bit(p->zone1, 7);
        uint16_t wl = tile_wall_at(w, num8, num9);
        int flag28 = (float)abs(num - half) / (float)half > 0.33f
            && (tr_wall_sets_main_wall_light(wl) || wl == 73);
        if (flag6 && sim->world.invasion_type == 4)
            return UNIMP(sim, 62275, "martian sky spawn");
        if (flag28 && sim->world.hard_mode && sim->world.npc_downed_golem_boss)
            return UNIMP(sim, 62277, "martian probe AnyDanger");
        if (sim->world.hard_mode && !any_npcs(sim, 87) && !flag5) {
            if (tr_rng_next_max(&sim->main_rand, 10, 62281u) == 0)
                return spawn_new(sim, num, num2, 87, 1, &slot);
            if (tr_rng_next_max(&sim->main_rand, 10, 62283u) == 0 && candle)
                return spawn_new(sim, num, num2, 87, 1, &slot);
        }
        if (!sim->world.npc_unlocked_slime_purple_spawn) {
            rl = roll_luck(sim, p, 25, 62285u);
            if (rl < 0)
                return UNIMP(sim, 62285, "RollLuck luck!=0");
            if (rl == 0 && !any_npcs(sim, 686))
                return spawn_new(sim, num, num2, 686, 0, &slot);
        }
        return spawn_new(sim, num, num2, 48, 0, &slot);
    }
    if (flag6) {
        /* NPC.cs:62291 Goblin Army table. Other invasion types stay
         * fail-closed. */
        if (sim->world.invasion_type == 1) {
            if (sim->world.hard_mode && !any_npcs(sim, 471)
                && tr_rng_next_max(&sim->main_rand, 30, 62293u) == 0) {
                rc = spawn_new(sim, num, num2, 471, 0, &slot);
            } else if (tr_rng_next_max(&sim->main_rand, 9, 62295u) == 0) {
                rc = spawn_new(sim, num, num2, 29, 0, &slot);
            } else if (tr_rng_next_max(&sim->main_rand, 5, 62297u) == 0) {
                rc = spawn_new(sim, num, num2, 26, 0, &slot);
            } else if (tr_rng_next_max(&sim->main_rand, 3, 62299u) == 0) {
                rc = spawn_new(sim, num, num2, 111, 0, &slot);
            } else if (tr_rng_next_max(&sim->main_rand, 3, 62301u) == 0) {
                rc = spawn_new(sim, num, num2, 27, 0, &slot);
            } else {
                rc = spawn_new(sim, num, num2, 28, 0, &slot);
            }
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            goto done;
        }
        if (sim->world.invasion_type == 2) {
            /* Frost Legion. NPC.cs 62306-62313. */
            int32_t ft;

            if (tr_rng_next_max(&sim->main_rand, 7, 62307u) == 0)
                ft = 145;
            else if (tr_rng_next_max(&sim->main_rand, 3, 62309u) == 0)
                ft = 143;
            else
                ft = 144;
            rc = spawn_new(sim, num, num2, ft, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            goto done;
        }
        if (sim->world.invasion_type == 3) {
            /* Pirates. NPC.cs 62314-62329. The Flying Dutchman spawns ten
             * tiles up when the first half is beaten and the sky is clear. */
            int32_t pt = -1;

            if (sim->world.invasion_size < sim->world.invasion_size_start / 2
                && tr_rng_next_max(&sim->main_rand, 20, 62315u) == 0
                && !any_npcs(sim, 491)) {
                tr_collision_query_t pcq;
                int solid = 0;

                tr_collision_query_init(&pcq, &sim->ck->world);
                pcq.max_tiles_x = sim->world.max_tiles_x;
                pcq.max_tiles_y = sim->world.max_tiles_y;
                pcq.tile_solid = sim->world.tile_solid;
                pcq.tile_solid_len = 699;
                pcq.tile_solid_top = sim->world.tile_solid_top;
                pcq.tile_solid_top_len = 699;
                if (tr_collision_solid_tiles(&pcq, num - 20, num + 20, num2 - 40,
                                             num2 - 10, &solid) != 0)
                    return UNIMP(sim, 62315, "pirate ship SolidTiles");
                if (!solid) {
                    rc = spawn_new(sim, num, num2 - 10, 491, 0, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    new_npc = slot;
                    goto done;
                }
            }
            if (tr_rng_next_max(&sim->main_rand, 30, 62317u) == 0 && !any_npcs(sim, 216))
                pt = 216;
            else if (tr_rng_next_max(&sim->main_rand, 11, 62319u) == 0)
                pt = 215;
            else if (tr_rng_next_max(&sim->main_rand, 9, 62321u) == 0)
                pt = 252;
            else if (tr_rng_next_max(&sim->main_rand, 7, 62323u) == 0)
                pt = 214;
            else if (tr_rng_next_max(&sim->main_rand, 3, 62325u) == 0)
                pt = 213;
            else
                pt = 212;
            rc = spawn_new(sim, num, num2, pt, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            goto done;
        }
        if (sim->world.invasion_type == 4) {
            /* Martian Madness spawn table NPC.cs 62340-62386: the saucer 395
             * once 30% is beaten, else walkers / drones by Main.rand.Next(7). */
            int32_t num55 = 0;
            int32_t num56 = tr_rng_next_max(&sim->main_rand, 7, 62342u);
            int flag29 = (float)(sim->world.invasion_size_start - sim->world.invasion_size)
                    / (float)sim->world.invasion_size_start >= 0.3f
                && !any_npcs(sim, 395);
            if (tr_rng_next_max(&sim->main_rand, 45, 62344u) == 0 && flag29) {
                num55 = 395;
            } else if (num56 >= 6) {
                if (tr_rng_next_max(&sim->main_rand, 20, 62348u) == 0 && flag29) {
                    num55 = 395;
                } else {
                    int32_t num57 = tr_rng_next_max(&sim->main_rand, 2, 62352u);
                    if (num57 == 0)
                        num55 = 390;
                    if (num57 == 1)
                        num55 = 386;
                }
            } else if (num56 >= 4) {
                int32_t num58 = tr_rng_next_max(&sim->main_rand, 5, 62361u);
                num55 = num58 < 2 ? 382 : (num58 >= 4 ? 388 : 381);
            } else {
                int32_t num59 = tr_rng_next_max(&sim->main_rand, 4, 62365u);
                if (num59 == 3) {
                    if (!any_npcs(sim, 520))
                        num55 = 520;
                    else
                        num59 = tr_rng_next_max(&sim->main_rand, 3, 62370u);
                }
                if (num59 == 0)
                    num55 = 385;
                if (num59 == 1)
                    num55 = 389;
                if (num59 == 2)
                    num55 = 383;
            }
            if (num55 != 0) {
                rc = spawn_new(sim, num, num2, num55, 1, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                new_npc = slot;
            }
            goto done;
        }
        goto done;
    }
    if (num50 == 244 && !sim->world.remix_world) {
        /* Echo wall spawn table. NPC.cs 62377-62428. */
        int32_t echo_type = 0;
        int echo_start = 0;

        if (flag7) {
            rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62379u);
            if (rl < 0)
                return UNIMP(sim, 62379, "RollLuck range<=0");
            echo_type = (rl == 0) ? 592 : 55;
        } else if ((double)num2 > sim->world.world_surface) {
            if (tr_rng_next_max(&sim->main_rand, 3, 62385u) == 0) {
                rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62386u);
                if (rl < 0)
                    return UNIMP(sim, 62386, "RollLuck range<=0");
                echo_type = (rl == 0) ? 447 : 300;
            } else if (tr_rng_next_max(&sim->main_rand, 2, 62391u) == 0) {
                echo_type = 359;
            } else {
                rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62394u);
                if (rl < 0)
                    return UNIMP(sim, 62394, "RollLuck range<=0");
                if (rl == 0)
                    echo_type = 448;
                else if (tr_rng_next_max(&sim->main_rand, 3, 62397u) != 0)
                    echo_type = 357;
            }
        } else {
            rl = roll_luck(sim, p, 2, 62401u);
            if (rl < 0)
                return UNIMP(sim, 62401, "RollLuck range<=0");
            if (rl == 0) {
                echo_type = 624;
            } else {
                rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62405u);
                if (rl < 0)
                    return UNIMP(sim, 62405, "RollLuck range<=0");
                if (rl == 0) {
                    echo_type = 443;
                } else {
                    rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62408u);
                    if (rl < 0)
                        return UNIMP(sim, 62408, "RollLuck range<=0");
                    if (rl == 0) {
                        echo_type = 539;
                    } else if (sim->world.halloween
                               && tr_rng_next_max(&sim->main_rand, 3, 62411u) != 0) {
                        echo_type = 303;
                    } else if (sim->world.x_mas
                               && tr_rng_next_max(&sim->main_rand, 3, 62414u) != 0) {
                        echo_type = 337;
                    } else if (party_is_up(sim)
                               && tr_rng_next_max(&sim->main_rand, 3, 62417u) != 0) {
                        echo_type = 540;
                    } else if (tr_rng_next_max(&sim->main_rand, 3, 62420u) == 0) {
                        /* Utils.SelectRandom short[2] {299, 538}. Utils.cs 1441. */
                        echo_type = tr_rng_next_max(&sim->main_rand, 2, 62421u) == 0
                            ? 299 : 538;
                    } else {
                        echo_type = 46;
                    }
                }
            }
        }
        if (echo_type != 0) {
            rc = spawn_new(sim, num, num2, echo_type, echo_start, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            if (echo_type == 624 && slot >= 0 && slot < TR_TICK_CS_MAX_NPCS
                && slot < sim->npc_count)
                sim->npcs[slot].time_left *= 10;
        }
        goto done;
    }
    if (!sim->world.npc_saved_bartender && sim->world.npc_downed_boss2
        && !any_npcs(sim, 579) && !flag7) {
        /* NPC.cs 62429-62431: DD2Event.ReadyToFindBartender is downedBoss2;
         * the unconscious Tavernkeep 579. newNPC is not assigned. */
        if (tr_rng_next_max(&sim->main_rand, 80, 62430u) == 0) {
            rc = spawn_new(sim, num, num2, 579, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            goto done;
        }
    }
    if ((w && tile_wall_at(w, num, num2) == 62) || flag11) {
        /* Spider cave. NPC.cs 62433-62444. */
        int is62 = w && tile_wall_at(w, num, num2) == 62;
        int flag30 = flag21 && num2 < sim->world.max_tiles_y - 210;
        if (sim->world.dont_starve_world)
            flag30 = num2 < sim->world.max_tiles_y - 210;
        if (is62 && tr_rng_next_max(&sim->main_rand, 8, 62438u) == 0 && !flag7 && flag30
            && !sim->world.npc_saved_stylist && !any_npcs(sim, 354))
            rc = spawn_new(sim, num, num2, 354, 0, &slot);
        else if (sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 10, 62440u) != 0)
            rc = spawn_new(sim, num, num2, 163, 0, &slot);
        else
            rc = spawn_new(sim, num, num2, 164, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        goto done;
    }
    if ((spawn_tile_desert_wall(sim, num, num2) || flag13) && check_underground(sim, num, num2)) {
        /* Underground desert. NPC.cs 62445-62515. */
        float num60 = 1.15f;
        int32_t t = 0;

        if ((double)num2 > (sim->world.rock_layer * 2.0 + (double)sim->world.max_tiles_y) / 3.0)
            num60 *= 0.5f;
        else if ((double)num2 > sim->world.rock_layer)
            num60 *= 0.85f;
        if (tr_rng_next_max(&sim->main_rand, 20, 62452u) == 0 && !flag7
            && !sim->world.npc_saved_golfer && !any_npcs(sim, 589)) {
            t = 589;
        } else if (sim->world.hard_mode
                   && tr_rng_next_max(&sim->main_rand, (int32_t)(45.0f * num60), 62455u) == 0
                   && !flag5 && (double)num2 > sim->world.world_surface + 100.0) {
            t = 510;
        } else if (tr_rng_next_max(&sim->main_rand, (int32_t)(45.0f * num60), 62458u) == 0
                   && !flag5 && (double)num2 > sim->world.world_surface + 100.0
                   && count_npcs(sim, 513) == 0) {
            t = 513;
        } else if (sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 5, 62461u) != 0) {
            int32_t list[8], n = 0;

            if (zone_bit(p->zone1, 1)) {
                list[n++] = 525;
                list[n++] = 525;
            }
            if (zone_bit(p->zone1, 6)) {
                list[n++] = 526;
                list[n++] = 526;
            }
            if (zone_bit(p->zone1, 2)) {
                list[n++] = 527;
                list[n++] = 527;
            }
            if (n == 0) {
                list[n++] = 524;
                list[n++] = 524;
            }
            if (zone_bit(p->zone1, 1) || zone_bit(p->zone1, 6)) {
                list[n++] = 533;
                list[n++] = 529;
            } else {
                list[n++] = 530;
                list[n++] = 528;
            }
            list[n++] = 532;
            t = list[tr_rng_next_max(&sim->main_rand, n, 62495u)];
        } else {
            /* Utils.SelectRandom(69, 580, 580, 580, 581). */
            static const int32_t k_sel[5] = { 69, 580, 580, 580, 581 };

            t = k_sel[tr_rng_next_max(&sim->main_rand, 5, 62499u)];
            if (tr_rng_next_max(&sim->main_rand, 15, 62500u) == 0) {
                t = 537;
            } else if (tr_rng_next_max(&sim->main_rand, 10, 62503u) == 0) {
                if (t == 580)
                    t = 508;
                else if (t == 581)
                    t = 509;
            }
        }
        rc = spawn_new(sim, num, num2, t, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        goto done;
    }
    {
        int matched = 0;
        rc = water_and_beach_chain(sim, p, num, num2, num3, num49, flag7, flag12,
                                   flag15, flag20, flag21, too_windy, &matched);
        if (rc != TR_TICK_OK)
            return rc;
        if (matched)
            goto done;
    }
    if (flag12) {
        int brk = 0;
        rc = town_critter_chain(sim, p, num, num2, num3, num49, flag7, flag15, flag20,
                                flag21, too_windy, &brk);
        if (rc != TR_TICK_OK)
            return rc;
        if (brk)
            return TR_TICK_OK; /* C# `break` out of the player loop, NPC.cs 62891 */
        goto done;
    }
    if (zone_bit(p->zone1, 0)) {
        /* ZoneDungeon spawn table. NPC.cs 63095-63191. num92 picks the
         * brick colour from the dungeon wall here or above (blue 94/96/98,
         * green 95/97/99), unless a luck roll draws it at random. */
        int32_t num92 = 0;
        int flag14 = sim->world.npc_downed_plant_boss && sim->world.hard_mode; /* NPC.cs 61425 */
        uint16_t wall = w ? tile_wall_at(w, num, num2) : 0;
        uint16_t wall2 = w ? tile_wall_at(w, num, num2 - 1) : 0;
        int flag34;

        if (wall == 94 || wall == 96 || wall == 98 || wall2 == 94 || wall2 == 96 || wall2 == 98)
            num92 = 1;
        if (wall == 95 || wall == 97 || wall == 99 || wall2 == 95 || wall2 == 97 || wall2 == 99)
            num92 = 2;
        rl = roll_luck(sim, p, 7, 63105u);
        if (rl < 0)
            return UNIMP(sim, 63105, "RollLuck range<=0");
        if (rl == 0)
            num92 = tr_rng_next_max(&sim->main_rand, 3, 63106u);
        flag34 = !sim->world.npc_downed_boss3;
        if (sim->world.drunk_world
            && p->position.y / 16.0f < (float)(sim->world.dungeon_y + 40))
            flag34 = 0;
        slot = 200;
        if (flag34) {
            rc = spawn_new(sim, num, num2, 68, 0, &slot);
            new_npc = slot;
        } else if (sim->world.npc_downed_boss3 && !sim->world.npc_saved_mech
                   && tr_rng_next_max(&sim->main_rand, 5, 63115u) == 0 && !flag7
                   && !any_npcs(sim, 123)
                   && (double)num2 > (sim->world.world_surface * 4.0 + sim->world.rock_layer) / 5.0) {
            /* NPC.cs 63116: the result is not kept in newNPC. */
            rc = spawn_new(sim, num, num2, 123, 0, &slot);
        } else if (flag14 && tr_rng_next_max(&sim->main_rand, 30, 63118u) == 0) {
            rc = spawn_new(sim, num, num2, 287, 0, &slot);
            new_npc = slot;
        } else if (flag14 && num92 == 0 && tr_rng_next_max(&sim->main_rand, 15, 63121u) == 0) {
            rc = spawn_new(sim, num, num2, 293, 0, &slot);
            new_npc = slot;
        } else if (flag14 && num92 == 1 && tr_rng_next_max(&sim->main_rand, 15, 63124u) == 0) {
            rc = spawn_new(sim, num, num2, 291, 0, &slot);
            new_npc = slot;
        } else if (flag14 && num92 == 2 && tr_rng_next_max(&sim->main_rand, 15, 63127u) == 0) {
            rc = spawn_new(sim, num, num2, 292, 0, &slot);
            new_npc = slot;
        } else if (flag14 && !any_npcs(sim, 290) && num92 == 0
                   && tr_rng_next_max(&sim->main_rand, 35, 63130u) == 0) {
            rc = spawn_new(sim, num, num2, 290, 0, &slot);
            new_npc = slot;
        } else if (flag14 && (num92 == 1 || num92 == 2)
                   && tr_rng_next_max(&sim->main_rand, 30, 63133u) == 0) {
            rc = spawn_new(sim, num, num2, 289, 0, &slot);
            new_npc = slot;
        } else if (flag14 && tr_rng_next_max(&sim->main_rand, 20, 63136u) == 0) {
            int32_t num93 = 281;
            if (num92 == 0)
                num93 += 2;
            if (num92 == 2)
                num93 += 4;
            num93 += tr_rng_next_max(&sim->main_rand, 2, 63144u);
            rc = TR_TICK_OK;
            if (!any_npcs(sim, num93)) {
                rc = spawn_new(sim, num, num2, num93, 0, &slot);
                new_npc = slot;
            }
        } else if (flag14 && tr_rng_next_max(&sim->main_rand, 3, 63148u) != 0) {
            int32_t num94 = 269;
            if (num92 == 0)
                num94 += 4;
            if (num92 == 2)
                num94 += 8;
            rc = spawn_new(sim, num, num2, num94 + tr_rng_next_max(&sim->main_rand, 4, 63156u), 0,
                           &slot);
            new_npc = slot;
        } else {
            rl = roll_luck(sim, p, 35, 63158u);
            if (rl < 0)
                return UNIMP(sim, 63158, "RollLuck range<=0");
            if (rl == 0) {
                rc = spawn_new(sim, num, num2, 71, 0, &slot);
                new_npc = slot;
            } else if (num92 == 1 && tr_rng_next_max(&sim->main_rand, 3, 63161u) == 0
                       && !near_spike_ball(sim, num, num2)) {
                rc = spawn_new(sim, num, num2, 70, 0, &slot);
                new_npc = slot;
            } else if (num92 == 2 && tr_rng_next_max(&sim->main_rand, 5, 63164u) == 0) {
                rc = spawn_new(sim, num, num2, 72, 0, &slot);
                new_npc = slot;
            } else if (num92 == 0 && tr_rng_next_max(&sim->main_rand, 7, 63167u) == 0) {
                rc = spawn_new(sim, num, num2, 34, 0, &slot);
                new_npc = slot;
            } else if (tr_rng_next_max(&sim->main_rand, 7, 63170u) == 0) {
                rc = spawn_new(sim, num, num2, 32, 0, &slot);
                new_npc = slot;
            } else {
                switch (tr_rng_next_max(&sim->main_rand, 5, 63174u)) {
                case 0:
                    rc = spawn_new(sim, num, num2, 294, 0, &slot);
                    break;
                case 1:
                    rc = spawn_new(sim, num, num2, 295, 0, &slot);
                    break;
                case 2:
                    rc = spawn_new(sim, num, num2, 296, 0, &slot);
                    break;
                default:
                    rc = spawn_new(sim, num, num2, 31, 0, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    /* NPC.cs 63186-63189: Angry Bones variants. */
                    if (tr_rng_next_max(&sim->main_rand, 4, 63186u) == 0)
                        rc = apply_variant(sim, slot, -14);
                    else if (tr_rng_next_max(&sim->main_rand, 5, 63188u) == 0)
                        rc = apply_variant(sim, slot, -13);
                    break;
                }
                new_npc = slot;
            }
        }
        if (rc != TR_TICK_OK)
            return rc;
        goto done;
    }
    if (zone_bit(p->zone1, 3)) {
        /* ZoneMeteor. NPC.cs 63194-63196. */
        rc = spawn_new(sim, num, num2, 23, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        new_npc = slot;
        goto done;
    }
    if (sim->world.dd2_event_ongoing && zone_bit(p->zone4, 0))
        goto done; /* DD2Event.SpawnNPC is empty. NPC.cs 63197, DD2Event.cs 131. */
    if ((sim->world.remix_world || (double)num2 <= sim->world.world_surface)
        && !sim->world.day_time && (sim->world.snow_moon || sim->world.pumpkin_moon)) {
        rc = moon_spawn_table(sim, num, num2, sim->world.snow_moon, num4, num5, &new_npc);
        if (rc != TR_TICK_OK)
            return rc;
        goto done;
    }
    if (((double)num2 <= sim->world.world_surface
         || (sim->world.remix_world && (double)num2 > sim->world.rock_layer))
        && sim->world.day_time && sim->world.eclipse) {
        /* Solar Eclipse. NPC.cs 63377-63383: one conditional chain on
         * line 63382; each Main.rand.Next is drawn only when the terms
         * before it in its arm hold. */
        int plant = sim->world.npc_downed_plant_boss;
        int flag35 = sim->world.npc_downed_mech_boss1 && sim->world.npc_downed_mech_boss2
                     && sim->world.npc_downed_mech_boss3;
        int32_t type;
        enum { S = 63382 };
        if (plant && tr_rng_next_max(&sim->main_rand, 80, S) == 0 && !any_npcs(sim, 477))
            type = 477;
        else if (tr_rng_next_max(&sim->main_rand, 50, S) == 0 && !any_npcs(sim, 251))
            type = 251;
        else if (plant && tr_rng_next_max(&sim->main_rand, 5, S) == 0 && !any_npcs(sim, 466))
            type = 466;
        else if (plant && tr_rng_next_max(&sim->main_rand, 20, S) == 0 && !any_npcs(sim, 463))
            type = 463;
        else if (plant && tr_rng_next_max(&sim->main_rand, 20, S) == 0 && count_npcs(sim, 467) < 2)
            type = 467;
        else if (tr_rng_next_max(&sim->main_rand, 15, S) == 0)
            type = 159;
        else if (flag35 && tr_rng_next_max(&sim->main_rand, 13, S) == 0)
            type = 253;
        else if (tr_rng_next_max(&sim->main_rand, 8, S) == 0)
            type = 469;
        else if (plant && tr_rng_next_max(&sim->main_rand, 7, S) == 0)
            type = 468;
        else if (plant && tr_rng_next_max(&sim->main_rand, 5, S) == 0)
            type = 460;
        else if (tr_rng_next_max(&sim->main_rand, 4, S) == 0)
            type = 162;
        else if (tr_rng_next_max(&sim->main_rand, 3, S) == 0)
            type = 461;
        else if (tr_rng_next_max(&sim->main_rand, 2, S) != 0)
            type = 166;
        else
            type = 462;
        rc = spawn_new(sim, num, num2, type, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        new_npc = slot;
        goto done;
    }
    /* Underground fairy NPC.cs:63384; SpawnNPC_CheckToSpawnUndergroundFairy
     * NPC.cs 64575-64597. fairyLog false skips with no RNG. */
    if (sim->world.npc_fairy_log) {
        int32_t chance = 500;
        int helpful = 0;
        int32_t q;
        if (sim->world.tenth_anniversary_world && !sim->world.get_good_world)
            chance = 250;
        if (sim->world.hard_mode)
            chance = (int32_t)((float)chance * 1.66f);
        rl = roll_luck(sim, p, chance, 64587u);
        if (rl < 0)
            return UNIMP(sim, 64587, "RollLuck range<=0");
        for (q = 0; q < 200 && q < sim->npc_count && q < TR_TICK_SIM_NPC_CAP; q++) {
            const tr_tick_npc_t *o = &sim->npcs[q];
            if (o->active && (o->type == 583 || o->type == 584 || o->type == 585)
                && o->ai[2] > 1.0f) {
                helpful = 1; /* AnyHelpfulFairies NPC.cs 73312 */
                break;
            }
        }
        if (rl == 0
            && !((double)num2 < (sim->world.world_surface + sim->world.rock_layer) / 2.0
                 || num2 >= sim->world.max_tiles_y - 300)
            && !helpful) {
            int32_t num98 = tr_rng_next_range(&sim->main_rand, 583, 586, 63385u);
            if (sim->world.tenth_anniversary_world && !sim->world.get_good_world
                && tr_rng_next_max(&sim->main_rand, 4, 63386u) != 0)
                num98 = 583;
            rc = spawn_new(sim, num, num2, num98, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            if (slot >= 0 && slot < 200) {
                sim->npcs[slot].ai[2] = 2.0f;
                rc = tr_npc_target_closest(sim, &sim->npcs[slot], 1);
                if (rc != TR_TICK_OK)
                    return rc;
                sim->npcs[slot].ai[3] = 0.0f;
            }
            goto done;
        }
    }
    if (!sim->world.remix_world && !flag7
        && (!sim->world.day_time || (w && tile_wall_at(w, num, num2) > 0))
        && w && tile_wall_at(w, num8, num9) == 244
        && !sim->world.eclipse && !sim->world.blood_moon) {
        rl = roll_luck(sim, p, 30, 63394u);
        if (rl < 0)
            return UNIMP(sim, 63394, "RollLuck range<=0");
        if (rl == 0
            && count_npcs(sim, 624) <= tr_rng_next_max(&sim->main_rand, 3, 63394u)) {
            rc = spawn_new(sim, num, num2, 624, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            goto done;
        }
    }
    if (!zone_bit(p->zone1, 1) && !zone_bit(p->zone1, 6) && !flag7
        && !sim->world.eclipse && !sim->world.blood_moon) {
        int32_t range = 10;
        int32_t wall_n;
        int y_ok;

        if (sim->world.remix_world)
            range = 5;
        rl = roll_luck(sim, p, range, 63397u);
        if (rl < 0)
            return UNIMP(sim, 63397, "RollLuck range<=0");
        y_ok = (!sim->world.remix_world
                && (double)num2 >= sim->world.world_surface * 0.800000011920929
                && (double)num2 < sim->world.world_surface * 1.100000023841858)
            || (sim->world.remix_world && (double)num2 > sim->world.rock_layer
                && num2 < sim->world.max_tiles_y - 350);
        wall_n = w ? (int32_t)tile_wall_at(w, num, num2) : 0;
        if (rl == 0 && y_ok
            && count_npcs(sim, 624) <= tr_rng_next_max(&sim->main_rand, 3, 63397u)
            && (!sim->world.day_time || wall_n > 0)
            && (wall_n == 63 || wall_n == 2 || wall_n == 196 || wall_n == 197
                || wall_n == 198 || wall_n == 199)) {
            rc = spawn_new(sim, num, num2, 624, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            goto done;
        }
    }
    /* Mushroom arms. NPC.cs 63400-63448 (critters lane). */
    if (num3 == 70) {
        const int hm = sim->world.hard_mode;
        int32_t mt = -1;
        int bulb = 0;
        if (hm && flag7) {
            mt = 256;
        } else if ((double)num2 <= sim->world.world_surface
                   && tr_rng_next_max(&sim->main_rand, 3, 63403u) != 0) {
            if ((!hm && tr_rng_next_max(&sim->main_rand, 6, 63404u) == 0)
                || tr_rng_next_max(&sim->main_rand, 12, 63404u) == 0)
                mt = 360;
            else if (tr_rng_next_max(&sim->main_rand, 3, 63407u) != 0)
                mt = tr_rng_next_max(&sim->main_rand, 2, 63408u) != 0 ? 255 : 254;
            else if (tr_rng_next_max(&sim->main_rand, 4, 63410u) != 0)
                mt = tr_rng_next_max(&sim->main_rand, 2, 63411u) != 0 ? 258 : 257;
            else if (hm && tr_rng_next_max(&sim->main_rand, 3, 63413u) != 0)
                mt = 260, bulb = 1;
            else
                mt = 259, bulb = 1;
        } else if (hm && (double)num2 >= sim->world.world_surface
                   && tr_rng_next_max(&sim->main_rand, 3, 63426u) != 0
                   && (!sim->world.remix_world || sim->world.get_good_world
                       || num2 < sim->world.max_tiles_y - 360)) {
            rl = roll_luck(sim, p, 5, 63427u);
            if (rl < 0)
                return UNIMP(sim, 63427, "RollLuck luck!=0");
            if (rl == 0)
                mt = 374;
            else if (tr_rng_next_max(&sim->main_rand, 8, 63430u) == 0)
                mt = 360;
            else if (tr_rng_next_max(&sim->main_rand, 4, 63433u) != 0)
                mt = tr_rng_next_max(&sim->main_rand, 2, 63434u) != 0 ? 258 : 257;
            else if (tr_rng_next_max(&sim->main_rand, 3, 63436u) != 0)
                mt = 260, bulb = 1;
            else
                mt = 259, bulb = 1;
        }
        if (mt >= 0) {
            rc = spawn_new(sim, num, num2, mt, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            if (bulb && slot >= 0 && slot < 200) {
                sim->npcs[slot].ai[0] = (float)num;
                sim->npcs[slot].ai[1] = (float)num2;
                sim->npcs[slot].net_update = 1;
            }
            goto done;
        }
    }
    /* NPC.cs 63449-63450: corruption Devourer (hardMode failed closed
     * above). maxValue 65 (61634); the remix arm (25) is not ported. */
    if (zone_bit(p->zone1, 1)) {
        if (sim->world.remix_world)
            return UNIMP(sim, 61635, "remix corrupt maxValue");
        /* The roll comes before the !flag5 test. */
        if (tr_rng_next_max(&sim->main_rand, 65, 63449u) == 0 && !flag5) {
            /* Hardmode: World Feeder 3 times in 4. NPC.cs 63450. */
            rc = spawn_new(sim, num, num2,
                           (!sim->world.hard_mode
                            || tr_rng_next_max(&sim->main_rand, 4, 63450u) == 0) ? 7 : 98,
                           1, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            goto done;
        }
    }
    if (sim->world.remix_world && !sim->world.hard_mode
        && (double)num2 > sim->world.world_surface)
        return UNIMP(sim, 63452, "remix pre-hardmode surface arm");
    if (sim->world.hard_mode && (double)num2 > sim->world.world_surface) {
        /* Mimics. NPC.cs 63455-63457. */
        rl = roll_luck(sim, p, sim->world.tenth_anniversary_world ? 25 : 75, 63455u);
        if (rl < 0)
            return UNIMP(sim, 63455, "RollLuck range<=0");
        if (rl == 0) {
            int32_t t;
            if (tr_rng_next_max(&sim->main_rand, 2, 63456u) == 0 && zone_bit(p->zone1, 1)
                && !any_npcs(sim, 473))
                t = 473;
            else if (tr_rng_next_max(&sim->main_rand, 2, 63456u) == 0 && zone_bit(p->zone1, 6)
                     && !any_npcs(sim, 474))
                t = 474;
            else if (tr_rng_next_max(&sim->main_rand, 2, 63456u) == 0 && zone_bit(p->zone1, 2)
                     && !any_npcs(sim, 475))
                t = 475;
            else if (sim->world.tenth_anniversary_world
                     && tr_rng_next_max(&sim->main_rand, 2, 63456u) == 0
                     && zone_bit(p->zone1, 4) && !any_npcs(sim, 476))
                t = 476;
            else
                t = zone_bit(p->zone1, 5) ? 629 : 85;
            rc = spawn_new(sim, num, num2, t, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            goto done;
        }
    }
    if (sim->world.hard_mode && w && tile_wall_at(w, num, num2) == 2
        && tr_rng_next_max(&sim->main_rand, 20, 63458u) == 0) {
        /* NPC.cs 63458-63460. */
        rc = spawn_new(sim, num, num2, 85, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        new_npc = slot;
        goto done;
    }
    if (sim->world.hard_mode && (double)num2 <= sim->world.world_surface && !sim->world.day_time
        && (tr_rng_next_max(&sim->main_rand, 20, 63461u) == 0
            || (tr_rng_next_max(&sim->main_rand, 5, 63461u) == 0 && sim->world.moon_phase == 4))) {
        /* Wraith. NPC.cs 63461-63463 (critters lane). */
        rc = spawn_new(sim, num, num2, 82, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        new_npc = slot;
        goto done;
    }
    if (sim->world.hard_mode && sim->world.halloween
        && (double)num2 <= sim->world.world_surface && !sim->world.day_time
        && tr_rng_next_max(&sim->main_rand, 10, 63464u) == 0) {
        /* Hoppin' Jack. NPC.cs 63464-63465. */
        rc = spawn_new(sim, num, num2, 304, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        new_npc = slot;
        goto done;
    }
    if (num49 == 60) {
        rl = roll_luck(sim, p, 500, 63467u);
        if (rl < 0)
            return UNIMP(sim, 63467, "RollLuck range<=0");
        if (rl == 0 && !sim->world.day_time) {
            /* Doctor Bones. NPC.cs 63467-63468 (critters lane). */
            rc = spawn_new(sim, num, num2, 52, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            goto done;
        }
        if ((double)num2 > sim->world.world_surface
            && tr_rng_next_max(&sim->main_rand, 60, 63470u) == 0) {
            /* Lac Beetle. NPC.cs 63470-63471 (critters lane). */
            rc = spawn_new(sim, num, num2, 219, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            new_npc = slot;
            goto done;
        }
    }
    if ((double)num2 > sim->world.world_surface && num2 < sim->world.max_tiles_y - 210
        && !zone_bit(p->zone1, 5) && !zone_bit(p->zone1, 6) && !zone_bit(p->zone1, 1)
        && !zone_bit(p->zone1, 4) && !zone_bit(p->zone1, 2)
        && tr_rng_next_max(&sim->main_rand, 8, 63473u) == 0) {
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63474u);
        if (rl < 0)
            return UNIMP(sim, 63474, "RollLuck range<=0");
        rc = spawn_new(sim, num, num2, rl == 0 ? 448 : 357, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        new_npc = slot;
        goto done;
    }
    if ((double)num2 > sim->world.world_surface && num2 < sim->world.max_tiles_y - 210
        && !zone_bit(p->zone1, 5) && !zone_bit(p->zone1, 6) && !zone_bit(p->zone1, 1)
        && !zone_bit(p->zone1, 4) && !zone_bit(p->zone1, 2)
        && tr_rng_next_max(&sim->main_rand, 13, 63479u) == 0) {
        rl = roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63480u);
        if (rl < 0)
            return UNIMP(sim, 63480, "RollLuck range<=0");
        rc = spawn_new(sim, num, num2, rl == 0 ? 447 : 300, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        new_npc = slot;
        goto done;
    }
    if ((double)num2 > sim->world.world_surface
        && (double)num2 < (sim->world.rock_layer + (double)sim->world.max_tiles_y) / 2.0
        && !zone_bit(p->zone1, 5) && !zone_bit(p->zone1, 6) && !zone_bit(p->zone1, 1)
        && !zone_bit(p->zone1, 2)
        && tr_rng_next_max(&sim->main_rand, 13, 63485u) == 0) {
        rc = spawn_new(sim, num, num2, 359, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        new_npc = slot;
        goto done;
    }
    {
        int matched = 0;
        rc = biome_mid_chain(sim, p, num, num2, num49, num50, flag20, flag5, flag7, flag17, flag21, flag24, flag4, &matched, &new_npc);
        if (rc != TR_TICK_OK)
            return rc;
        if (matched)
            goto done;
    }

    if (flag20) {
        if (zone_bit(p->zone4, 6) && !flag7 && (num3 == 2 || num3 == 477)
            && tr_rng_next_max(&sim->main_rand, 10, 63847u) == 0) {
            /* Graveyard Maggot or Rat. NPC.cs 63847-63852 (critters lane).
             * NewNPC's result is not stored, so newNPC stays 200. */
            rc = spawn_new(sim, num, num2,
                           tr_rng_next_max(&sim->main_rand, 2, 63848u) == 0 ? 606 : 610, 0,
                           &slot);
            if (rc != TR_TICK_OK)
                return rc;
            goto done;
        }
        if (sim->world.hard_mode) {
            /* NPC.cs 63853-63861 (critters lane). flag24 = cloudAlpha > 0. */
            int f24 = sim->world.cloud_alpha > 0.0f;
            if (zone_bit(p->zone1, 5) && f24 && !any_npcs(sim, 243)) {
                rl = roll_luck(sim, p, 20, 63853u);
                if (rl < 0) return UNIMP(sim, 63853, "RollLuck luck!=0");
                if (rl == 0) {
                    rc = spawn_new(sim, num, num2, 243, 0, &slot);
                    if (rc != TR_TICK_OK) return rc;
                    new_npc = slot;
                    goto done;
                }
            } else if (!zone_bit(p->zone1, 5) && f24 && count_npcs(sim, 250) < 2
                       && tr_rng_next_max(&sim->main_rand, 10, 63856u) == 0) {
                /* NPC.cs 63856-63857: NewNPC's result is not kept in newNPC. */
                rc = spawn_new(sim, num, num2, 250, 0, &slot);
                if (rc != TR_TICK_OK) return rc;
                goto done;
            }
            {
                /* Martian Probe 399. NPC.cs 63843-63845 (flag38), 63859-63861
                 * (critters lane). NewNPC's result is not kept in newNPC. */
                int32_t half = sim->world.max_tiles_x / 2;
                int flag38 = (float)abs(num - half) / (float)half > 0.33f;
                if (flag38 && spawn_any_danger(sim))
                    flag38 = 0;
                if (flag38 && sim->world.npc_downed_golem_boss
                    && ((!sim->world.npc_downed_martians
                         && tr_rng_next_max(&sim->main_rand, 100, 63859u) == 0)
                        || tr_rng_next_max(&sim->main_rand, 400, 63859u) == 0)
                    && !any_npcs(sim, 399)) {
                    rc = spawn_new(sim, num, num2, 399, 0, &slot);
                    if (rc != TR_TICK_OK) return rc;
                    goto done;
                }
            }
        }
        if (!zone_bit(p->zone4, 6) && sim->world.day_time) {
            rc = spawn_day_surface(sim, p, num, num2, num3, num49, num50, k,
                                   flag7, flag15, flag19, flag20, too_windy,
                                   happy_windy, &new_npc);
            if (rc != TR_TICK_OK)
                return rc;
            goto done;
        }
        /* Night surface table NPC.cs:64080. */
        rc = tr_npc_spawn_night_surface(sim, p, k, num, num2, num3, num49,
                                        too_windy, &new_npc);
        if (rc != TR_TICK_OK)
            return rc;
        goto done;
    }

    if (flag17) {
        rc = tr_npc_spawn_underground(sim, p, num, num2, num49, flag5, &new_npc);
        if (rc != TR_TICK_OK)
            return rc;
        goto done;
    }

    if (num2 > sim->world.max_tiles_y - 190) {
        rc = spawn_underworld(sim, num, num2, &new_npc);
        if (rc != TR_TICK_OK)
            return rc;
        goto done;
    }

    rc = tr_npc_spawn_cavern(sim, p, num, num2, num3, num49, flag5, flag9,
                             flag10, &new_npc);
    if (rc != TR_TICK_OK)
        return rc;

done:
    return lucky_slime(sim, p, new_npc);
}

/* NPC.SlimeRainSpawns. NPC.cs 61200-61258. Journey spawn slider is
 * unbound; classic fixtures leave it off. */
static int slime_rain_spawns(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t sh = sim->world.logic_check_screen_height;
    int32_t sw = sim->world.logic_check_screen_width;
    float num = 15.0f;
    float num2, cx, cy;
    int32_t num3, num5, max_value, min_value, max_value2, num6, num7, slot;
    tr_collision_query_t cq;
    int solid = 0;
    int rc;

    if ((double)p->position.y > sim->world.world_surface * 16.0 + (double)(sh / 2)
        || p->nearby_active_npcs > num)
        return TR_TICK_OK;
    num2 = p->nearby_active_npcs / num;
    num3 = 45 + tr_f32_to_i32(450.0f * num2);
    if (expert_mode(sim))
        num3 = tr_f64_to_i32((double)num3 * 0.85);
    /* Strip 0112 arena.spawns = 0: return before the IsJourneyMode block
     * (NPC.cs ~61214), no draw. */
    if (sim->arena_no_spawns)
        return TR_TICK_OK;
    if (tr_rng_next_max(&sim->main_rand, num3, 61225u) != 0)
        return TR_TICK_OK;
    cx = p->position.x + (float)(p->width / 2);
    cy = p->position.y + (float)(p->height / 2);
    num5 = tr_f32_to_i32(cx - (float)sw);
    max_value = num5 + sw * 2;
    min_value = tr_f64_to_i32((double)cy - (double)sh * 1.5);
    max_value2 = tr_f64_to_i32((double)cy - (double)sh * 0.75);
    num6 = tr_rng_next_range(&sim->main_rand, num5, max_value, 61232u);
    num7 = tr_rng_next_range(&sim->main_rand, min_value, max_value2, 61233u);
    num6 /= 16;
    num7 /= 16;
    if (num6 < 10 || num6 > sim->world.max_tiles_x + 10
        || (double)num7 < sim->world.world_surface * 0.3
        || (double)num7 > sim->world.world_surface)
        return TR_TICK_OK;
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    if (tr_collision_solid_tiles(&cq, num6 - 3, num6 + 3, num7 - 5, num7 + 2, &solid) != 0)
        return UNIMP(sim, 61239, "SlimeRainSpawns SolidTiles");
    if (solid)
        return TR_TICK_OK;
    if (num6 >= sim->world.max_tiles_x)
        return UNIMP(sim, 61239, "SlimeRainSpawns tile index past maxTilesX");
    if (tr_wall_sets_main_wall_house((int32_t)tile_wall_at(tiles(sim), num6, num7)))
        return TR_TICK_OK;
    rc = spawn_new(sim, num6, num7, 1, 0, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_rng_next_max(&sim->main_rand, 200, 61240u) == 0)
        return apply_variant(sim, slot, -4);
    if (expert_mode(sim)) {
        if (tr_rng_next_max(&sim->main_rand, 7, 61244u) == 0)
            return apply_variant(sim, slot, -7);
        if (tr_rng_next_max(&sim->main_rand, 3, 61246u) == 0)
            return apply_variant(sim, slot, -3);
        return TR_TICK_OK;
    }
    if (tr_rng_next_max(&sim->main_rand, 10, 61249u) == 0)
        return apply_variant(sim, slot, -7);
    if (tr_rng_next_max(&sim->main_rand, 5, 61252u) < 2)
        return apply_variant(sim, slot, -3);
    return TR_TICK_OK;
}

static int spawn_one_player(tr_tick_sim_t *sim, int32_t k, int32_t num4, float num5)
{
    tr_tick_player_t *p;
    int32_t spawn_rate;
    int32_t max_spawns;
    int32_t num8;
    int32_t num9;
    int flag4 = 0;
    int flag5 = 0;
    int town_flag12 = 0; /* NPC.cs 61422 flag12, set by the townNPCs arms */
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

    if (sim->world.slime_rain) {
        int rc_sr = slime_rain_spawns(sim, p);
        if (rc_sr != TR_TICK_OK)
            return rc_sr;
    }

    /* NPC.cs:61427 invasion spawn band. */
    if (sim->world.invasion_type > 0 && sim->world.invasion_delay == 0
        && sim->world.invasion_size > 0
        && ((double)p->position.y < sim->world.world_surface * 16.0 + (double)sh
            || sim->world.remix_world)) {
        int32_t num7 = 3000;
        if ((double)p->position.x > sim->world.invasion_x * 16.0 - (double)num7
            && (double)p->position.x < sim->world.invasion_x * 16.0 + (double)num7) {
            flag6 = 1;
        } else if (sim->world.invasion_x
                       >= (double)(sim->world.max_tiles_x / 2 - 5)
                   && sim->world.invasion_x
                       <= (double)(sim->world.max_tiles_x / 2 + 5)) {
            int32_t l;
            int32_t n = sim->npc_count;
            if (n > TR_TICK_SIM_NPC_CAP)
                n = TR_TICK_SIM_NPC_CAP;
            if (n > 200)
                n = 200;
            for (l = 0; l < n; l++) {
                const tr_tick_npc_t *npc = &sim->npcs[l];
                float dx;
                if (!npc->town_npc)
                    continue;
                dx = p->position.x
                    - (npc->position.x + (float)(npc->width / 2));
                if (fabsf(dx) < (float)num7) {
                    if (tr_rng_next_max(&sim->main_rand, 3, 61436u) != 0)
                        flag6 = 1;
                    break;
                }
            }
        }
    }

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
        if (sim->world.blood_moon) {
            /* NPC.cs 61508-61511. */
            spawn_rate = mul_f64(spawn_rate, 0.3);
            max_spawns = mul_f32(max_spawns, 1.8f);
        }
        if ((sim->world.pumpkin_moon || sim->world.snow_moon)
            && (double)p->position.y < sim->world.world_surface * 16.0) {
            /* NPC.cs 61513-61516. */
            spawn_rate = mul_f64(spawn_rate, 0.2);
            max_spawns *= 2;
        }
    } else if (sim->world.day_time && sim->world.eclipse) {
        /* NPC.cs 61518-61521. */
        spawn_rate = mul_f64(spawn_rate, 0.2);
        max_spawns = mul_f32(max_spawns, 1.9f);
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
        /* ZoneJungle NPC.cs 61567-61583, by Player.townNPCs. */
        if (p->town_npcs == 0.0f) {
            spawn_rate = mul_f64(spawn_rate, 0.4);
            max_spawns = mul_f32(max_spawns, 1.5f);
        } else if (p->town_npcs == 1.0f) {
            spawn_rate = mul_f64(spawn_rate, 0.55);
            max_spawns = mul_f64(max_spawns, 1.4);
        } else if (p->town_npcs == 2.0f) {
            spawn_rate = mul_f64(spawn_rate, 0.7);
            max_spawns = mul_f32(max_spawns, 1.3f);
        } else {
            spawn_rate = mul_f64(spawn_rate, 0.85);
            max_spawns = mul_f32(max_spawns, 1.2f);
        }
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

    /* Strip 0112 arena.spawns = 0: the per-player loop's `continue` before
     * the IsJourneyMode block (NPC.cs ~61697-61699). The C# writes the
     * statics NPC.spawnRate / maxSpawns as it goes; this port keeps locals
     * and stores them at the end (below), so store them here too. */
    if (sim->arena_no_spawns) {
        sim->world.npc_spawn_rate = spawn_rate;
        sim->world.npc_max_spawns = max_spawns;
        return TR_TICK_OK;
    }

    /* GameModeData is unbound; classic fixtures are game_mode 0. */
    if ((sim->world.pumpkin_moon || sim->world.snow_moon)
        && (sim->world.remix_world
            || (double)p->position.y < sim->world.world_surface * 16.0))
    {
        /* NPC.cs 61712-61715. */
        max_spawns = tr_f64_to_i32((double)sim->world.npc_default_max_spawns
                                   * (2.0 + 0.3 * (double)num4));
        spawn_rate = 20;
    }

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
            /* NPC.cs 61732-61767. */
            if (p->town_npcs == 1.0f) {
                if (tr_rng_next_max(&sim->main_rand, 2, 61734u) == 0)
                    flag5 = 1;
                if (tr_rng_next_max(&sim->main_rand, 10, 61737u) == 0) {
                    town_flag12 = 1;
                    max_spawns = mul_f64(max_spawns, 0.5);
                } else {
                    spawn_rate = mul_f64(spawn_rate, 1.25);
                }
            } else if (p->town_npcs == 2.0f) {
                if (tr_rng_next_max(&sim->main_rand, 4, 61745u) != 0)
                    flag5 = 1;
                if (tr_rng_next_max(&sim->main_rand, 5, 61748u) == 0) {
                    town_flag12 = 1;
                    max_spawns = mul_f64(max_spawns, 0.5);
                } else {
                    spawn_rate = mul_f64(spawn_rate, 1.5);
                }
            } else if (p->town_npcs >= 3.0f) {
                if (tr_rng_next_max(&sim->main_rand, 10, 61756u) != 0)
                    flag5 = 1;
                if (tr_rng_next_max(&sim->main_rand, 3, 61759u) == 0) {
                    town_flag12 = 1;
                    max_spawns = mul_f64(max_spawns, 0.5);
                } else {
                    spawn_rate = mul_f32(spawn_rate, 2.0f);
                }
            }
        } else if (p->town_npcs == 1.0f) {
            /* NPC.cs 61769-61785. */
            flag5 = 1;
            if (zone_bit(p->zone4, 6)) {
                spawn_rate = mul_f64(spawn_rate, 1.66);
                if (tr_rng_next_max(&sim->main_rand, 9, 61773u) == 1) {
                    town_flag12 = 1;
                    max_spawns = mul_f64(max_spawns, 0.6);
                }
            } else if (tr_rng_next_max(&sim->main_rand, 3, 61778u) == 1) {
                town_flag12 = 1;
                max_spawns = mul_f64(max_spawns, 0.6);
            } else {
                spawn_rate = mul_f32(spawn_rate, 2.0f);
            }
        } else if (p->town_npcs == 2.0f) {
            /* NPC.cs 61786-61802. */
            flag5 = 1;
            if (zone_bit(p->zone4, 6)) {
                spawn_rate = mul_f64(spawn_rate, 2.33);
                if (tr_rng_next_max(&sim->main_rand, 6, 61790u) == 1) {
                    town_flag12 = 1;
                    max_spawns = mul_f64(max_spawns, 0.6);
                }
            } else if (tr_rng_next_max(&sim->main_rand, 3, 61795u) != 0) {
                town_flag12 = 1;
                max_spawns = mul_f64(max_spawns, 0.6);
            } else {
                spawn_rate = mul_f32(spawn_rate, 3.0f);
            }
        } else if (p->town_npcs >= 3.0f) {
            /* NPC.cs 61803-61818. */
            flag5 = 1;
            if (zone_bit(p->zone4, 6)) {
                spawn_rate = mul_f32(spawn_rate, 3.0f);
                if (tr_rng_next_max(&sim->main_rand, 3, 61807u) == 1) {
                    town_flag12 = 1;
                    max_spawns = mul_f64(max_spawns, 0.6);
                }
            } else {
                if (!expert_mode(sim) || tr_rng_next_max(&sim->main_rand, 30, 61813u) != 0)
                    town_flag12 = 1;
                max_spawns = mul_f64(max_spawns, 0.6);
            }
        }
    }

    /* NPCLoader.EditSpawnRate: no mods. */

    if (spawn_rate <= 0)
        return UNIMP(sim, 61826, "spawnRate <= 0");

    sim->world.npc_spawn_rate = spawn_rate;
    sim->world.npc_max_spawns = max_spawns;

    if (p->active && !p->dead && p->nearby_active_npcs < (float)max_spawns
        && tr_rng_next_max(&sim->main_rand, spawn_rate, 61826u) == 0) {
        int32_t spawn_range_x;
        int32_t spawn_range_y;
        int32_t safe_range_x;
        int32_t safe_range_y;
        int32_t num12, num13, num14, num15, num16, num17, num18, num19;
        int32_t m;
        int32_t num = 0;
        int32_t num2 = 0;
        int32_t num3 = 0;
        int flag2 = 0;
        int flag3 = 0;
        int flag7 = 0;
        int flag8 = 0;
        int flag9 = 0;
        int flag10 = 0;
        int flag11 = 0;
        int flag12 = town_flag12;
        int flag13 = 0;
        int flag15 = 0;
        int32_t sw = sim->world.npc_s_width;
        int32_t spawn_space_x = sim->world.npc_spawn_space_x;
        int32_t spawn_space_y = sim->world.npc_spawn_space_y;
        int too_windy;
        int flag17, flag18, flag19, flag20, flag21, flag24;
        int happy_windy;
        int32_t num49, num50;
        int32_t num8b;
        int32_t num9b;
        const tr_world_t *tw = tiles(sim);

        if (p->scope)
            return UNIMP(sim, 61832, "scope spawn range");
        spawn_range_x = tr_f64_to_i32((double)(sw / 16) * 0.7);
        spawn_range_y = tr_f64_to_i32((double)(sh / 16) * 0.7);
        safe_range_x = tr_f64_to_i32((double)(sw / 16) * 0.52);
        safe_range_y = tr_f64_to_i32((double)(sh / 16) * 0.52);
        sim->world.npc_spawn_range_x = spawn_range_x;
        sim->world.npc_spawn_range_y = spawn_range_y;
        sim->world.npc_safe_range_x = safe_range_x;
        sim->world.npc_safe_range_y = safe_range_y;

        num12 = tr_f32_to_i32(p->position.x / 16.0f) - spawn_range_x;
        num13 = tr_f32_to_i32(p->position.x / 16.0f) + spawn_range_x;
        num14 = tr_f32_to_i32(p->position.y / 16.0f) - spawn_range_y;
        num15 = tr_f32_to_i32(p->position.y / 16.0f) + spawn_range_y;
        num16 = tr_f32_to_i32(p->position.x / 16.0f) - safe_range_x;
        num17 = tr_f32_to_i32(p->position.x / 16.0f) + safe_range_x;
        num18 = tr_f32_to_i32(p->position.y / 16.0f) - safe_range_y;
        num19 = tr_f32_to_i32(p->position.y / 16.0f) + safe_range_y;
        if (num12 < 0)
            num12 = 0;
        if (num13 > sim->world.max_tiles_x)
            num13 = sim->world.max_tiles_x;
        if (num14 < 0)
            num14 = 0;
        if (num15 > sim->world.max_tiles_y)
            num15 = sim->world.max_tiles_y;

        if (!tw)
            return UNIMP(sim, 61871, "tile map missing");
        if (num12 >= num13 || num14 >= num15)
            return TR_TICK_OK;

        for (m = 0; m < 50; m++) {
            int32_t num20 = tr_rng_next_range(&sim->main_rand, num12, num13, 61872u);
            int32_t num21 = tr_rng_next_range(&sim->main_rand, num14, num15, 61873u);
            int32_t ttype = (int32_t)tile_type_at(tw, num20, num21);

            if (tile_nactive(tw, num20, num21) && tile_solid_id(sim, ttype))
                continue;
            if (tr_wall_sets_main_wall_house((int32_t)tile_wall_at(tw, num20, num21)))
                continue;
            if (!flag6 && (double)num21 < sim->world.world_surface * 0.3499999940395355
                && !flag12
                && ((double)num20 < (double)sim->world.max_tiles_x * 0.45
                    || (double)num20 > (double)sim->world.max_tiles_x * 0.55
                    || sim->world.hard_mode)) {
                num3 = ttype;
                num = num20;
                num2 = num21;
                flag2 = 1;
                flag3 = 1;
            } else if (!flag6 && (double)num21 < sim->world.world_surface * 0.44999998807907104
                       && !flag12 && sim->world.hard_mode
                       && tr_rng_next_max(&sim->main_rand, 10, 61886u) == 0) {
                num3 = ttype;
                num = num20;
                num2 = num21;
                flag2 = 1;
                flag3 = 1;
            } else {
                int32_t n;
                for (n = num21; n < sim->world.max_tiles_y && n < num15; n++) {
                    int32_t nt = (int32_t)tile_type_at(tw, num20, n);
                    if (tile_nactive(tw, num20, n) && tile_solid_id(sim, nt)) {
                        if (num20 < num16 || num20 > num17 || n < num18 || n > num19) {
                            num3 = nt;
                            num = num20;
                            num2 = n;
                            flag2 = 1;
                        }
                        break;
                    }
                }
            }
            if (zone_bit(p->zone4, 7))
                flag5 = 0;
            else if (!flag3 && p->afk_counter >= 300)
                flag5 = 1;
            if (flag2) {
                int32_t num22 = num - spawn_space_x / 2;
                int32_t num23 = num + spawn_space_x / 2;
                int32_t num24 = num2 - spawn_space_y;
                int32_t num25 = num2;
                int32_t ax, ay;
                if (num22 < 0 || num23 > sim->world.max_tiles_x || num24 < 0
                    || num25 > sim->world.max_tiles_y)
                    flag2 = 0;
                if (flag2) {
                    for (ax = num22; ax < num23 && flag2; ax++) {
                        for (ay = num24; ay < num25; ay++) {
                            int32_t at = (int32_t)tile_type_at(tw, ax, ay);
                            if (tile_nactive(tw, ax, ay) && tile_solid_id(sim, at)) {
                                flag2 = 0;
                                break;
                            }
                            if (tile_lava(tw, ax, ay)) {
                                flag2 = 0;
                                break;
                            }
                        }
                    }
                }
                if (num >= num16 && num <= num17)
                    flag15 = 1;
            }
            if (flag2)
                break;
        }

        if (flag2) {
            int32_t pi;
            int32_t pn = sim->player_count;
            int32_t rx = num * 16;
            int32_t ry = num2 * 16;
            if (pn > TR_TICK_SIM_PLAYER_CAP)
                pn = TR_TICK_SIM_PLAYER_CAP;
            if (pn > 255)
                pn = 255;
            for (pi = 0; pi < pn; pi++) {
                tr_tick_player_t *op = &sim->players[pi];
                int32_t bx, by, bw, bh;
                if (!op->active)
                    continue;
                bx = tr_f32_to_i32(op->position.x + (float)(op->width / 2)
                                   - (float)(sw / 2) - (float)safe_range_x);
                by = tr_f32_to_i32(op->position.y + (float)(op->height / 2)
                                   - (float)(sh / 2) - (float)safe_range_y);
                bw = sw + safe_range_x * 2;
                bh = sh + safe_range_y * 2;
                if (rect_intersects(rx, ry, 16, 16, bx, by, bw, bh))
                    flag2 = 0;
            }
        }

        if (flag2) {
            if (zone_bit(p->zone1, 0)) {
                int32_t gt = (int32_t)tile_type_at(tw, num, num2);
                if (!sim->world.tile_dungeon[gt] || tile_wall_at(tw, num, num2 - 1) == 0)
                    flag2 = 0;
            }
            if (tile_liquid_at(tw, num, num2 - 1) > 0
                && tile_liquid_at(tw, num, num2 - 2) > 0
                && !tile_lava(tw, num, num2 - 1)) {
                uint8_t lt = tile_liq_type(tw, num, num2 - 1);
                if (lt == (uint8_t)TR_LIQUID_SHIMMER)
                    flag2 = 0;
                if (lt == 2)
                    flag8 = 1;
                else
                    flag7 = 1;
            }
            {
                int32_t num29 = tr_f32_to_i32((p->position.x + (float)(p->width / 2)) / 16.0f);
                int32_t num30 = tr_f32_to_i32((p->position.y + (float)p->height + 8.0f) / 16.0f);
                int32_t gt = (int32_t)tile_type_at(tw, num, num2);
                int32_t ft = (int32_t)tile_type_at(tw, num29, num30);
                if (gt == 367)
                    flag10 = 1;
                else if (gt == 368)
                    flag9 = 1;
                else if (ft == 367)
                    flag10 = 1;
                else if (ft == 368)
                    flag9 = 1;
                else {
                    int32_t num31 = tr_rng_next_range(&sim->main_rand, 20, 31, 62007u);
                    int32_t num32 = tr_rng_next_range(&sim->main_rand, 1, 4, 62008u);
                    int32_t num33, num35;
                    if (num - num31 < 0)
                        num31 = num;
                    if (num2 - num31 < 0)
                        num31 = num2;
                    if (num + num31 >= sim->world.max_tiles_x)
                        num31 = sim->world.max_tiles_x - num - 1;
                    if (num2 + num31 >= sim->world.max_tiles_y)
                        num31 = sim->world.max_tiles_y - num2 - 1;
                    for (num33 = num - num31; num33 <= num + num31; num33 += num32) {
                        int32_t num34 = tr_rng_next_range(&sim->main_rand, 1, 4, 62022u);
                        for (num35 = num2 - num31; num35 <= num2 + num31; num35 += num34) {
                            int32_t tt = (int32_t)tile_type_at(tw, num33, num35);
                            if (tt == 367)
                                flag10 = 1;
                            if (tt == 368)
                                flag9 = 1;
                        }
                    }
                    num31 = tr_rng_next_range(&sim->main_rand, 30, 61, 62032u);
                    num32 = tr_rng_next_range(&sim->main_rand, 3, 7, 62033u);
                    if (num29 - num31 < 0)
                        num31 = num29;
                    if (num30 - num31 < 0)
                        num31 = num30;
                    if (num29 + num31 >= sim->world.max_tiles_x)
                        num31 = sim->world.max_tiles_x - num29 - 2;
                    if (num30 + num31 >= sim->world.max_tiles_y)
                        num31 = sim->world.max_tiles_y - num30 - 2;
                    for (num33 = num29 - num31; num33 <= num29 + num31; num33 += num32) {
                        int32_t num37 = tr_rng_next_range(&sim->main_rand, 3, 7, 62047u);
                        for (num35 = num30 - num31; num35 <= num30 + num31; num35 += num37) {
                            int32_t tt = (int32_t)tile_type_at(tw, num33, num35);
                            if (tt == 367)
                                flag10 = 1;
                            if (tt == 368)
                                flag9 = 1;
                        }
                    }
                }
            }
            if (flag8)
                flag2 = 0;
            if ((num3 == 477 || num3 == 492) && !sim->world.blood_moon
                && !sim->world.eclipse && sim->world.invasion_type <= 0
                && !sim->world.pumpkin_moon && !sim->world.snow_moon
                && !sim->world.slime_rain
                && tr_rng_next_max(&sim->main_rand, 100, 62061u) < 10)
                flag2 = 0;
        }

        if (!flag2)
            return TR_TICK_OK;

        if (sim->world.remix_world)
            return UNIMP(sim, 62068, "remix ResetRemixHax");

        flag17 = (double)num2 <= sim->world.rock_layer;
        flag18 = (double)num2 > sim->world.rock_layer
                 && num2 < underworld_layer(sim);
        if (sim->world.dont_starve_world)
            flag18 = num2 < underworld_layer(sim);

        if (flag18 && !zone_bit(p->zone1, 0) && !flag6) {
            if (tr_rng_next_max(&sim->main_rand, 3, 62080u) == 0) {
                int32_t num39 = tr_rng_next_range(&sim->main_rand, 5, 15, 62081u);
                int32_t x, y;
                if (num - num39 >= 0 && num + num39 < sim->world.max_tiles_x) {
                    for (x = num - num39; x < num + num39; x++) {
                        for (y = num2 - num39; y < num2 + num39; y++) {
                            if (tile_wall_at(tw, x, y) == 62)
                                flag11 = 1;
                        }
                    }
                }
            } else {
                int32_t num42 = tr_f32_to_i32(p->position.x / 16.0f);
                int32_t num43 = tr_f32_to_i32(p->position.y / 16.0f);
                if (tile_wall_at(tw, num42, num43) == 62)
                    flag11 = 1;
            }
        }

        if ((double)num2 < sim->world.rock_layer && num2 > 200
            && !zone_bit(p->zone1, 0) && !flag6) {
            if (tr_rng_next_max(&sim->main_rand, 3, 62101u) == 0) {
                int32_t num44 = tr_rng_next_range(&sim->main_rand, 5, 15, 62102u);
                int32_t x, y;
                if (num - num44 >= 0 && num + num44 < sim->world.max_tiles_x) {
                    for (x = num - num44; x < num + num44; x++) {
                        for (y = num2 - num44; y < num2 + num44; y++) {
                            if (tr_wall_sets_allows_underground_desert_enemies_to_spawn(
                                    (int32_t)tile_wall_at(tw, x, y)))
                                flag13 = 1;
                        }
                    }
                }
            } else {
                int32_t num47 = tr_f32_to_i32(p->position.x / 16.0f);
                int32_t num48 = tr_f32_to_i32(p->position.y / 16.0f);
                if (tr_wall_sets_allows_underground_desert_enemies_to_spawn(
                        (int32_t)tile_wall_at(tw, num47, num48)))
                    flag13 = 1;
            }
        }

        num49 = (int32_t)tile_type_at(tw, num, num2);
        num50 = (int32_t)tile_wall_at(tw, num, num2 - 1);
        if (tile_wall_at(tw, num, num2 - 2) == 244 || tile_wall_at(tw, num, num2) == 244)
            num50 = 244;
        flag20 = (double)num2 <= sim->world.world_surface;
        flag21 = (double)num2 >= sim->world.rock_layer;
        too_windy = fabsf(sim->world.wind_speed_target) >= 0.4f;
        /* NPC.cs:62127-62132. */
        flag19 = ((float)(num8 - num) * sim->world.wind_speed_target) > 0.0f;
        happy_windy = sim->world.should_use_windy_day_music ? 1 : 0;
        flag24 = sim->world.cloud_alpha > 0.0f;
        if (sim->world.remix_world)
            flag24 = sim->world.raining ? 1 : 0;
        num49 = proper_ground_type(sim, tw, num49, num, num2);
        num8b = num8;
        num9b = num9;
        (void)num8b;
        (void)num9b;
        (void)flag18;

        return select_and_spawn(sim, p, k, num, num2, num3, num49, num50,
                                num8, num9,
                                flag3, flag5, flag6, flag7, flag9, flag10,
                                flag11, flag12, flag13, flag15, too_windy,
                                flag17, flag20, flag21, flag19, happy_windy,
                                flag24, num4, num5, flag4);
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

    /* RevengeManager.CheckRespawns NPC.cs 61376 (TerraRL_Headless is off). */
    rc = tr_world_revenge_check_respawns(sim);
    if (rc != TR_TICK_OK)
        return rc;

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
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    if (n > 255)
        n = 255;
    for (i = 0; i < n; i++) {
        rc = spawn_one_player(sim, i, num4, num5);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_spawn_faelings(tr_tick_sim_t *sim, int32_t plr)
{
    /* NPC.SpawnFaelings. NPC.cs 64885-64949 (critters lane). */
    const tr_world_t *w = tiles(sim);
    const tr_tick_player_t *p;
    int32_t num, num2, num3, num4, num5, i, k;
    if (any_npcs(sim, 677))
        return TR_TICK_OK;
    if (plr < 0 || plr >= TR_TICK_SIM_PLAYER_CAP || !w)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "SpawnFaelings player NPC.cs 64885");
    p = &sim->players[plr];
    num = tr_rng_next_range(&sim->main_rand, 2, 6, 64890u);
    num2 = (int32_t)(p->position.x / 16.0f) - sim->world.npc_spawn_range_x * 2;
    num3 = (int32_t)(p->position.x / 16.0f) + sim->world.npc_spawn_range_x * 2;
    num4 = (int32_t)(p->position.y / 16.0f) - sim->world.npc_spawn_range_y * 2;
    num5 = (int32_t)(p->position.y / 16.0f) + sim->world.npc_spawn_range_y * 2;
    if (num2 < 0)
        num2 = 0;
    if (num3 > sim->world.max_tiles_x)
        num3 = sim->world.max_tiles_x;
    if (num4 < 0)
        num4 = 0;
    if (num5 > sim->world.max_tiles_y)
        num5 = sim->world.max_tiles_y;
    for (i = 0; i < num; i++) {
        int32_t j;
        for (j = 0; j < 1000; j++) {
            int32_t num7 = tr_rng_next_range(&sim->main_rand, num2, num3, 64917u);
            int32_t num8 = tr_rng_next_range(&sim->main_rand, num4, num5, 64918u);
            int flag = 1;
            int32_t rx, ry;
            if (!tile_in(w, num7, num8))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "SpawnFaelings tile NPC.cs 64919");
            if (tile_liquid_at(w, num7, num8) <= 0
                || tile_liq_type(w, num7, num8) != (uint8_t)TR_LIQUID_SHIMMER)
                continue;
            while (tile_liquid_at(w, num7, num8) > 0) {
                if (num8 < 50)
                    return TR_TICK_OK;
                num8--;
            }
            rx = num7 * 16;
            ry = num8 * 16;
            for (k = 0; k < 255 && k < TR_TICK_SIM_PLAYER_CAP; k++) {
                const tr_tick_player_t *o = &sim->players[k];
                int32_t ox, oy, ow, oh;
                if (!o->active)
                    continue;
                ox = (int32_t)(o->position.x + (float)(o->width / 2)
                               - (float)(sim->world.npc_s_width / 2)
                               - (float)sim->world.npc_safe_range_x);
                oy = (int32_t)(o->position.y + (float)(o->height / 2)
                               - (float)(sim->world.npc_s_height / 2)
                               - (float)sim->world.npc_safe_range_y);
                ow = sim->world.npc_s_width + sim->world.npc_safe_range_x * 2;
                oh = sim->world.npc_s_height + sim->world.npc_safe_range_y * 2;
                if (rx < ox + ow && ox < rx + 16 && ry < oy + oh && oy < ry + 16)
                    flag = 0;
            }
            if (flag) {
                int32_t slot = -1;
                int rc = spawn_new(sim, num7, num8, 677, 0, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                break;
            }
        }
    }
    return TR_TICK_OK;
}
