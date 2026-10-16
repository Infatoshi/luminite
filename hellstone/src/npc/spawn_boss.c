/* NPC.SpawnOnPlayer and NPC.SpawnBoss for Eye of Cthulhu (4), King Slime
 * (50), Eater (13), Brain (266), mechanical bosses (125/126/127/134),
 * Deerclops (668), Plantera (262), Golem (245), Duke Fishron (370), and
 * Moon Lord (398). Oracle: NPC.cs 64951-65221. npc-spawn-boss owns the
 * early types; world-boss-night-spawn adds the mech and Deerclops types;
 * npc-spawn-on-player-bosses owns 245/262/370; world-pylon-moonlord adds
 * type 398. Announcements (Main.NewText / NetMessage) are culled at
 * netMode 0: NewText is chat plus PlaySound, and dedServ PlaySound
 * returns before RNG.
 */

#include "terraria/npc/npc.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <string.h>

enum {
    TR_NPC_SLOTS = 200,
    TR_PROJ_SLOTS = 1000,
    TR_NPC_EYE = 4,
    TR_NPC_EATER = 13,
    TR_NPC_KING_SLIME = 50,
    TR_NPC_RETINAZER = 125,
    TR_NPC_SPAZMATISM = 126,
    TR_NPC_PRIME = 127,
    TR_NPC_DESTROYER = 134,
    TR_NPC_GOLEM = 245,
    TR_NPC_PLANTERA = 262,
    TR_NPC_BRAIN = 266,
    TR_NPC_DUKE = 370,
    TR_NPC_DEERCLOPS = 668,
    TR_TILE_LIHZAHRD_ALTAR = 237
};

static const tr_world_t *tiles(const tr_tick_sim_t *sim)
{
    if (!sim || !sim->ck || !sim->ck->world_owned)
        return NULL;
    return &sim->ck->world;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->wall_type || !w->state)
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

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int16_t tile_frame_x_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_x;
}

static int16_t tile_frame_y_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_y;
}

static int any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n;

    /* NPC.AnyNPCs NPC.cs 73327. */
    n = sim->npc_count;
    if (n > TR_NPC_SLOTS)
        n = TR_NPC_SLOTS;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}

static int world_solid_tile(const tr_tick_sim_t *sim, const tr_world_t *w,
                            int32_t x, int32_t y)
{
    uint32_t bits;
    uint16_t t;
    int32_t slope;

    /* WorldGen.SolidTile WorldGen.cs 51917. noDoors false. OOB catch false. */
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if (t >= 699)
        return 0;
    if (!sim->world.tile_solid[t] || sim->world.tile_solid_top[t])
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    slope = (int32_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
    if (slope != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static int spawn_golem(tr_tick_sim_t *sim, int32_t plr)
{
    const tr_world_t *w;
    const tr_tick_player_t *p;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int32_t j;
    int32_t k;
    int32_t l;
    int rc;
    tr_tick_npc_t *npc;
    float cx;
    float cy;

    /* NPC.SpawnOnPlayer case 245 NPC.cs 64957-65006. The C# arm is wrapped
     * in try/catch; OOB tile access is a silent return. */
    if (any_npcs(sim, TR_NPC_GOLEM))
        return TR_TICK_OK;
    if (plr < 0 || plr >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "SpawnOnPlayer Golem plr %d NPC.cs:64961",
                                (int)plr);
    p = &sim->players[plr];
    w = tiles(sim);
    if (!w)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "SpawnOnPlayer Golem missing tiles NPC.cs:64961");
    cx = p->position.x + (float)(p->width / 2);
    cy = p->position.y + (float)(p->height / 2);
    num2 = tr_f32_to_i32(cx) / 16;
    num3 = tr_f32_to_i32(cy) / 16;
    num4 = 0;
    num5 = 0;
    for (j = num2 - 20; j < num2 + 20; j++) {
        for (k = num3 - 20; k < num3 + 20; k++) {
            if (tile_in(w, j, k) && tile_active_at(w, j, k)
                && (int32_t)tile_type_at(w, j, k) == TR_TILE_LIHZAHRD_ALTAR
                && tile_frame_x_at(w, j, k) == 18
                && tile_frame_y_at(w, j, k) == 0) {
                num4 = j;
                num5 = k;
            }
        }
    }
    if (num4 <= 0 || num5 <= 0)
        return TR_TICK_OK;
    num6 = num5 - 15;
    num7 = num5 - 15;
    for (num8 = num5; num8 > num5 - 50; num8--) {
        if (world_solid_tile(sim, w, num4, num8)) {
            num6 = num8;
            break;
        }
    }
    for (l = num5; l < num5 + 50; l++) {
        if (world_solid_tile(sim, w, num4, l)) {
            num7 = l;
            break;
        }
    }
    num5 = (num6 + num6 + num7) / 3;
    rc = tr_npc_new(sim, num4 * 16 + 8, num5 * 16, TR_NPC_GOLEM, 0,
                    0.0f, 0.0f, 0.0f, 0.0f, 255, &num9);
    if (rc != TR_TICK_OK)
        return rc;
    if (num9 == 200)
        return TR_TICK_OK;
    if (num9 < 0 || num9 >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "SpawnOnPlayer Golem slot %d NPC.cs:64994",
                                (int)num9);
    npc = &sim->npcs[num9];
    npc->target = plr;
    /* netMode 0 Main.NewText HasAwoken NPC.cs 64997. Chat plus PlaySound;
     * dedServ PlaySound returns before RNG. Culled. netMode 2
     * BroadcastChatMessage culled. */
    (void)npc;
    return TR_TICK_OK;
}

static int spawn_duke(tr_tick_sim_t *sim, int32_t plr)
{
    const tr_tick_player_t *p;
    const tr_tick_projectile_t *projectile;
    int32_t i;
    int32_t n;
    int32_t num;
    int32_t cx;
    int32_t cy;
    int rc;

    /* NPC.SpawnOnPlayer case 370 NPC.cs 65008-65026. */
    if (plr < 0 || plr >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "SpawnOnPlayer Duke plr %d NPC.cs:65009",
                                (int)plr);
    p = &sim->players[plr];
    if (!p->active || p->dead)
        return TR_TICK_OK;
    n = sim->projectile_count;
    if (n > TR_PROJ_SLOTS)
        n = TR_PROJ_SLOTS;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < 1000; i++) {
        if (i >= n)
            continue;
        projectile = &sim->projectiles[i];
        if (!projectile->active || !projectile->bobber
            || projectile->owner != plr)
            continue;
        cx = tr_f32_to_i32(projectile->position.x
                           + (float)(projectile->width / 2));
        cy = tr_f32_to_i32(projectile->position.y
                           + (float)(projectile->height / 2));
        rc = tr_npc_new(sim, cx, cy + 100, TR_NPC_DUKE, 0,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &num);
        if (rc != TR_TICK_OK)
            return rc;
        /* TypeName + NewText HasAwoken NPC.cs 65016-65020. Culled. */
        break;
    }
    return TR_TICK_OK;
}

static int tile_solid_id(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid[type] != 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    /* Microsoft.Xna.Framework.Rectangle.Intersects. */
    return (bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh);
}

int tr_npc_summon_item_check(const tr_tick_sim_t *sim, int32_t item_type)
{
    int32_t i;
    int32_t n;
    const tr_tick_npc_t *npc;

    /* Player.SummonItemCheck Player.cs 35161. */
    if (!sim)
        return 1;
    n = sim->npc_count;
    if (n > TR_NPC_SLOTS)
        n = TR_NPC_SLOTS;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        npc = &sim->npcs[i];
        if (!npc->active)
            continue;
        if ((item_type == 43 && npc->type == 4)
            || (item_type == 70 && npc->type == 13)
            || (item_type == 560 && npc->type == 50)
            || (item_type == 544 && npc->type == 125)
            || (item_type == 544 && npc->type == 126)
            || (item_type == 556 && npc->type == 134)
            || (item_type == 557 && npc->type == 127)
            || (item_type == 1133 && npc->type == 222)
            || (item_type == 1331 && npc->type == 266)
            || (item_type == 4988 && npc->type == 657)
            || (item_type == 5120 && npc->type == 668))
            return 0;
    }
    return 1;
}

int tr_npc_spawn_boss(tr_tick_sim_t *sim, int32_t spawn_x, int32_t spawn_y,
                      int32_t type, int32_t target)
{
    int32_t num;
    int rc;
    tr_tick_npc_t *npc;

    /* NPC.SpawnBoss NPC.cs 65168. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (type == 127 && sim->world.npc_mech_queen != -1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SpawnBoss mechQueen NPC.cs:65171");
    rc = tr_npc_new(sim, spawn_x, spawn_y, type, 1, 0.0f, 0.0f, 0.0f, 0.0f,
                    255, &num);
    if (rc != TR_TICK_OK)
        return rc;
    if (num == 200)
        return TR_TICK_OK;
    if (num < 0 || num >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "SpawnBoss slot %d NPC.cs:65182", (int)num);
    npc = &sim->npcs[num];
    npc->target = target;
    npc->time_left = (int32_t)((uint32_t)npc->time_left * 20u);
    /* netMode 2 SendData culled. NPC.cs 65185.
     * AchievementsHelper.CheckMechaMayhem for 134/127/126/125. NPC.cs:65189.
     * Static mayhem flags are not in the tick schema and there is no RNG. */
    if (type == 127 && sim->world.npc_mech_queen == num)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SpawnBoss mechQueen text NPC.cs:65191");
    switch (type) {
    case 125:
        /* NewText Lang.misc[48] culled. NPC.cs 65201. */
        return TR_TICK_OK;
    case 50:
    case 82:
    case 126:
    case 316:
    case 398:
    case 551:
    case 662:
        /* No HasAwoken here; type 50 already announced in NewNPC. NPC.cs 65207. */
        return TR_TICK_OK;
    default:
        break;
    }
    /* netMode 0 Main.NewText HasAwoken. NPC.cs 65217. Chat plus PlaySound;
     * dedServ PlaySound returns before RNG. Culled. */
    (void)npc;
    return TR_TICK_OK;
}

int tr_npc_spawn_on_player(tr_tick_sim_t *sim, int32_t plr, int32_t type)
{
    const tr_world_t *w;
    const tr_tick_player_t *p;
    int32_t num10;
    int32_t num11;
    int32_t num12;
    int32_t num13;
    int32_t num14;
    int32_t num15;
    int32_t num16;
    int32_t num17;
    int32_t num18;
    int32_t num19;
    int32_t spawn_range_x;
    int32_t spawn_range_y;
    int32_t safe_range_x;
    int32_t safe_range_y;
    int32_t spawn_space_x;
    int32_t spawn_space_y;
    int32_t sw;
    int32_t sh;
    int32_t m;
    int32_t n;
    int flag;
    int rc;

    /* NPC.SpawnOnPlayer NPC.cs 64951. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (type == TR_NPC_PLANTERA && any_npcs(sim, TR_NPC_PLANTERA))
        return TR_TICK_OK;
    if (type == TR_NPC_GOLEM)
        return spawn_golem(sim, plr);
    if (type == TR_NPC_DUKE)
        return spawn_duke(sim, plr);
    if (type == 398) {
        int32_t i;
        int32_t npc_n;
        int32_t cx;
        int32_t cy;
        int32_t slot;

        /* NPC.SpawnOnPlayer case 398. NPC.cs 65028-65037. */
        if (plr < 0 || plr >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "SpawnOnPlayer plr %d NPC.cs:65030", (int)plr);
        npc_n = sim->npc_count;
        if (npc_n > TR_NPC_SLOTS)
            npc_n = TR_NPC_SLOTS;
        if (npc_n > TR_TICK_SIM_NPC_CAP)
            npc_n = TR_TICK_SIM_NPC_CAP;
        for (i = 0; i < npc_n; i++) {
            if (sim->npcs[i].active && sim->npcs[i].type == 398)
                return TR_TICK_OK;
        }
        p = &sim->players[plr];
        cx = (int32_t)(p->position.x + (float)(p->width / 2));
        cy = (int32_t)(p->position.y + (float)(p->height / 2));
        rc = tr_npc_new(sim, cx, cy - 150, 398, 0, 0.0f, 0.0f, 0.0f, 0.0f,
                        255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        /* netMode 0 NewText HasAwoken Enemies.MoonLord. NPC.cs 65032-65035.
         * Chat plus PlaySound; dedServ PlaySound returns before RNG. Culled. */
        return TR_TICK_OK;
    }
    /* NPC.cs 65040-65163: every other type takes the generic search. */
    if (plr < 0 || plr >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "SpawnOnPlayer plr %d NPC.cs:65043", (int)plr);
    p = &sim->players[plr];
    w = tiles(sim);
    if (!w)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "SpawnOnPlayer missing tiles NPC.cs:65067");
    spawn_range_x = sim->world.npc_spawn_range_x;
    spawn_range_y = sim->world.npc_spawn_range_y;
    safe_range_x = sim->world.npc_safe_range_x;
    safe_range_y = sim->world.npc_safe_range_y;
    spawn_space_x = sim->world.npc_spawn_space_x;
    spawn_space_y = sim->world.npc_spawn_space_y;
    sw = sim->world.npc_s_width;
    sh = sim->world.npc_s_height;
    flag = 0;
    num10 = 0;
    num11 = 0;
    num12 = tr_f32_to_i32(p->position.x / 16.0f) - spawn_range_x * 2;
    num13 = tr_f32_to_i32(p->position.x / 16.0f) + spawn_range_x * 2;
    num14 = tr_f32_to_i32(p->position.y / 16.0f) - spawn_range_y * 2;
    num15 = tr_f32_to_i32(p->position.y / 16.0f) + spawn_range_y * 2;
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
    for (m = 0; m < 1000; m++) {
        for (n = 0; n < 100; n++) {
            int32_t num20;
            int32_t num21;
            int32_t ttype;

            if (num12 >= num13 || num14 >= num15)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "SpawnOnPlayer empty range NPC.cs:65065");
            num20 = tr_rng_next_range(&sim->main_rand, num12, num13, 65065u);
            num21 = tr_rng_next_range(&sim->main_rand, num14, num15, 65066u);
            ttype = (int32_t)tile_type_at(w, num20, num21);
            if (!tile_nactive(w, num20, num21) || !tile_solid_id(sim, ttype)) {
                /* Vanilla indexes wall as tile[num21, num21]. NPC.cs 65069. */
                if ((tr_wall_sets_main_wall_house((int32_t)tile_wall_at(w, num20, num21))
                     && m < 999)
                    || (type == TR_NPC_KING_SLIME && m < 500
                        && tile_wall_at(w, num21, num21) > 0))
                    continue;
                {
                    int32_t num22;

                    for (num22 = num21; num22 < sim->world.max_tiles_y; num22++) {
                        int32_t st = (int32_t)tile_type_at(w, num20, num22);

                        if (tile_nactive(w, num20, num22) && tile_solid_id(sim, st)) {
                            if ((num20 < num16 || num20 > num17
                                 || num22 < num18 || num22 > num19 || m == 999)
                                && ((num20 >= num12 && num20 <= num13
                                     && num22 >= num14 && num22 <= num15)
                                    || m == 999)) {
                                num10 = num20;
                                num11 = num22;
                                flag = 1;
                            }
                            break;
                        }
                    }
                }
                if (flag && type == TR_NPC_KING_SLIME && m < 900) {
                    tr_collision_query_t cq;
                    int hit_a;
                    int hit_b;
                    float pcx;
                    float pcy;

                    tr_collision_query_init(&cq, &sim->ck->world);
                    cq.max_tiles_x = sim->world.max_tiles_x;
                    cq.max_tiles_y = sim->world.max_tiles_y;
                    pcx = p->position.x + (float)(p->width / 2);
                    pcy = p->position.y + (float)(p->height / 2);
                    hit_a = tr_collision_can_hit(&cq,
                                                 (float)num10 * 16.0f,
                                                 (float)(num11 - 1) * 16.0f,
                                                 16, 16,
                                                 (float)num10 * 16.0f,
                                                 (float)(num11 - 1 - 20) * 16.0f,
                                                 16, 16);
                    hit_b = tr_collision_can_hit(&cq,
                                                 (float)num10 * 16.0f,
                                                 (float)(num11 - 1 - 20) * 16.0f,
                                                 16, 16,
                                                 pcx, pcy, 0, 0);
                    if (!hit_a || !hit_b) {
                        num10 = 0;
                        num11 = 0;
                        flag = 0;
                    }
                }
                if (flag && m < 999) {
                    int32_t num24 = num10 - spawn_space_x / 2;
                    int32_t num25 = num10 + spawn_space_x / 2;
                    int32_t num26 = num11 - spawn_space_y;
                    int32_t num27 = num11;

                    if (num24 < 0)
                        flag = 0;
                    if (num25 > sim->world.max_tiles_x)
                        flag = 0;
                    if (num26 < 0)
                        flag = 0;
                    if (num27 > sim->world.max_tiles_y)
                        flag = 0;
                    if (flag) {
                        int32_t ax;
                        int32_t ay;
                        int stop = 0;

                        for (ax = num24; ax < num25 && !stop; ax++) {
                            for (ay = num26; ay < num27; ay++) {
                                int32_t at = (int32_t)tile_type_at(w, ax, ay);

                                if (tile_nactive(w, ax, ay) && tile_solid_id(sim, at)) {
                                    flag = 0;
                                    stop = 1;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            if (flag)
                break;
        }
        if (flag && m < 999) {
            int32_t num30;
            int32_t pc;

            pc = sim->player_count;
            if (pc > TR_TICK_SIM_PLAYER_CAP)
                pc = TR_TICK_SIM_PLAYER_CAP;
            if (pc > 255)
                pc = 255;
            for (num30 = 0; num30 < 255; num30++) {
                const tr_tick_player_t *pl;
                int32_t rx;
                int32_t ry;
                int32_t rw;
                int32_t rh;

                if (num30 >= pc)
                    continue;
                pl = &sim->players[num30];
                if (!pl->active)
                    continue;
                rx = tr_f32_to_i32(pl->position.x + (float)(pl->width / 2)
                                   - (float)(sw / 2) - (float)safe_range_x);
                ry = tr_f32_to_i32(pl->position.y + (float)(pl->height / 2)
                                   - (float)(sh / 2) - (float)safe_range_y);
                rw = sw + safe_range_x * 2;
                rh = sh + safe_range_y * 2;
                if (rect_intersects(num10 * 16, num11 * 16, 16, 16, rx, ry, rw, rh))
                    flag = 0;
            }
        }
        if (flag)
            break;
    }
    if (flag) {
        rc = tr_npc_spawn_boss(sim, num10 * 16 + 8, num11 * 16, type, plr);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int wof_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51934: out of range
     * throws into the catch and reads false. */
    const tr_world_t *w = &sim->ck->world;
    uint32_t bits;
    int32_t type;

    if (!w->state || !w->tile_type || x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    type = (int32_t)w->tile_type[tr_tile_id(w, x, y)];
    if (!(bits & TR_STATE_ACTIVE) || (bits & TR_STATE_ACTUATED) || (bits & TR_STATE_HALF_BLOCK)
        || ((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT) != 0)
        return 0;
    if (type < 0 || type >= 699 || !sim->world.tile_solid[type] || sim->world.tile_solid_top[type])
        return 0;
    return 1;
}

static int wof_in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t fluff)
{
    /* WorldGen.InWorld(x, y, fluff). */
    return x >= fluff && x < sim->world.max_tiles_x - fluff && y >= fluff
        && y < sim->world.max_tiles_y - fluff;
}

static int32_t wof_liquid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;

    if (!w->liquid || x < 0 || y < 0 || x >= w->width || y >= w->height)
        return -1;
    return (int32_t)w->liquid[tr_tile_id(w, x, y)].amount;
}

int tr_npc_spawn_wof(tr_tick_sim_t *sim, float pos_x, float pos_y)
{
    /* NPC.SpawnWOF. NPC.cs 64764-64837. NewText is presentation. */
    int32_t num = 1, num2, num3, num4, num5, num6 = 0, num7 = 1000, num8, num9, i, slot = -1;
    int flag = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (pos_y / 16.0f < (float)(sim->world.max_tiles_y - 205) || sim->world.wof_npc_index >= 0
        || sim->world.net_mode == 1)
        return TR_TICK_OK;
    for (i = 0; i < 200 && i < sim->npc_count; i++)
        if (sim->npcs[i].active && sim->npcs[i].type == 113)
            return TR_TICK_OK;
    /* Player.FindClosest(pos, 16, 16): its result is unused. */
    if (pos_x / 16.0f > (float)(sim->world.max_tiles_x / 2))
        num = -1;
    num2 = (int32_t)pos_x;
    while (!flag) {
        flag = 1;
        for (i = 0; i < 255 && i < TR_TICK_SIM_PLAYER_CAP; i++) {
            const tr_tick_player_t *p = &sim->players[i];

            if (p->active && p->position.x > (float)(num2 - 1200)
                && p->position.x < (float)(num2 + 1200)) {
                num2 -= num * 16;
                flag = 0;
            }
        }
        if (num2 / 16 < 20 || num2 / 16 > sim->world.max_tiles_x - 20)
            flag = 1;
    }
    num3 = (int32_t)pos_y;
    num4 = num2 / 16;
    num5 = num3 / 16;
    {
        int32_t liq0 = wof_liquid(sim, num4, num5 - num6);

        if (!wof_in_world(sim, num4, num5, 2) || wof_solid_tile(sim, num4, num5)
            || liq0 >= 100) {
            while (1) {
                int32_t la, lb;

                num7--;
                if (num7 <= 0)
                    break;
                la = wof_liquid(sim, num4, num5 - num6);
                if (wof_in_world(sim, num4, num5 - num6, 2) && !wof_solid_tile(sim, num4, num5 - num6)
                    && la >= 0 && la < 100) {
                    num5 -= num6;
                    break;
                }
                lb = wof_liquid(sim, num4, num5 + num6);
                if (wof_in_world(sim, num4, num5 + num6, 2) && !wof_solid_tile(sim, num4, num5 + num6)
                    && lb >= 0 && lb < 100) {
                    num5 += num6;
                    break;
                }
                num6++;
            }
        }
    }
    num8 = (sim->world.max_tiles_y - 200) + 10; /* Main.UnderworldLayer + 10 */
    num9 = num8 + 70;
    if (num5 < num8)
        num5 = num8;
    if (num5 > num9)
        num5 = num9;
    num3 = num5 * 16;
    return tr_npc_new(sim, num2, num3, 113, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
}
