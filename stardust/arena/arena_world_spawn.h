/* arena_world_spawn.h: the "spawn_npc" phase (NPC.SpawnNPC NPC.cs
 * 61360-64500, src/npc/spawn_npc.c) on the arena's paths: spawn rate and
 * max spawns, the per-tick roll (61826), the spawn tile search, ChooseSpawn
 * (62194), the day-surface table (63862-64075) and the lucky-slime roll
 * (64490). NPC.NewNPC / GetAvailableNPCSlot / SetDefaults
 * (src/npc/npc_new.c, src/npc/npc_slots.c) use the generated rows in
 * arena_world_npcdefs.h. Every other spawn table fails closed, like the C
 * port's UNIMPLEMENTED sites, and so does NewNPC for a net id without a
 * generated row. Owner: world lane. */
#ifndef TG_ARENA_WORLD_SPAWN_H
#define TG_ARENA_WORLD_SPAWN_H

#include "arena_dev.h"
#include "arena_world_npcdefs.h"
#include "arena_world_player.h"

/* ---- tile access (spawn_npc.c helpers) ---- */

TG_HD static inline const tr_world_t *tg_sp_tiles(const tg_sim_t *sim)
{
    return &sim->tiles.world;
}

TG_HD static inline int tg_sp_tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->wall_type || !w->liquid || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

TG_HD static inline int tg_sp_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tg_sp_tile_in(w, x, y))
        return 0;
    bits = tg_rd_state(w, tr_tile_id(w, x, y)).bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

TG_HD static inline int tg_sp_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tg_sp_tile_in(w, x, y))
        return 0;
    return (tg_rd_state(w, tr_tile_id(w, x, y)).bits & TR_STATE_ACTIVE) != 0;
}

TG_HD static inline uint16_t tg_sp_type(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tg_sp_tile_in(w, x, y))
        return 0;
    return tg_rd_tile_type(w, tr_tile_id(w, x, y));
}

TG_HD static inline uint16_t tg_sp_wall(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tg_sp_tile_in(w, x, y))
        return 0;
    return tg_rd_wall_type(w, tr_tile_id(w, x, y));
}

TG_HD static inline uint8_t tg_sp_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tg_sp_tile_in(w, x, y))
        return 0;
    return tg_rd_liquid(w, tr_tile_id(w, x, y)).amount;
}

TG_HD static inline uint8_t tg_sp_liq_type(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tg_sp_tile_in(w, x, y))
        return 0;
    return (uint8_t)(tg_rd_liquid(w, tr_tile_id(w, x, y)).flags & TR_LIQUID_TYPE_MASK);
}

TG_HD static inline int tg_sp_lava(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tg_sp_tile_in(w, x, y))
        return 0;
    return tr_worldgen_tile_lava(w, tr_tile_id(w, x, y));
}

TG_HD static inline int16_t tg_sp_frame_x(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tg_sp_tile_in(w, x, y))
        return 0;
    return tg_rd_state(w, tr_tile_id(w, x, y)).frame_x;
}

TG_HD static inline int tg_sp_solid(const tg_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid[type] != 0;
}

TG_HD static inline int tg_sp_solid_top(const tg_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid_top[type] != 0;
}

TG_HD static inline int32_t tg_mul_f32(int32_t a, float f)
{
    return tr_f32_to_i32((float)a * f);
}

TG_HD static inline int32_t tg_mul_f64(int32_t a, double d)
{
    return tr_f64_to_i32((double)a * d);
}

TG_HD static TG_FN int tg_count_npcs(const tg_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t c = 0;
    for (i = 0; i < sim->npc_count; i++)
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            c++;
    return c;
}

TG_HD static inline int tg_party_is_up(const tg_sim_t *sim)
{
    /* BirthdayParty.PartyIsUp BirthdayParty.cs:19. */
    return sim->world.birthday_party_genuine_party || sim->world.birthday_party_manual_party;
}

/* Player.RollLuck Player.cs:15501. luck == 0 is Next(range); the caller
 * fails closed on a negative result like the C port. */
TG_HD static TG_FN int tg_roll_luck(tg_sim_t *sim, const tg_player_t *p, int32_t range, uint32_t site)
{
    if (p->luck != 0.0f)
        return -1;
    if (range <= 0)
        return -2;
    return tr_rng_next_max(&sim->main_rand, range, site);
}

/* ---- NPC.NewNPC / SetDefaults (src/npc/npc_new.c) ---- */

/* apply_set_defaults: memset, generated row, field initializers. */
TG_HD static TG_FN int tg_apply_set_defaults(tg_sim_t *sim, tg_npc_t *npc, int32_t type, int32_t *flags)
{
    memset(npc, 0, sizeof(*npc));
    *flags = 0;
    if (!tg_npcdef_apply(npc, type, flags))
        /* SetDefaults net id without a row: site 2649xxxx, xxxx = id + 1000. */
        return TG_UNPORTED(sim, 26490000u + (uint32_t)(type + 1000));
    /* SetDefaults frame NPC.cs 11395-11401 (npc_new.c): default under
     * dedServ, else the first texture frame of the base type (the row's
     * type column for a net id). */
    if (!sim->world.ded_serv) {
        int32_t tw;
        int32_t th;
        int32_t fh;
        int frc;
        if (!tr_npc_texture_size(npc->type, &tw, &th))
            return TG_UNPORTED(sim, 11401);
        frc = tg_npc_frame_height(sim, npc->type, &fh);
        if (frc != TG_OK)
            return frc;
        npc->frame.w = tw;
        npc->frame.h = fh;
    }
    /* GivenName intern is a string id outside the slim sim. NPC.cs 112, 462. */
    TG_ND(npc, direction_y, 1);
    TG_ND(npc, last_interaction, 255);
    return TG_OK;
}

/* npc_new.c apply_live_scale: NPC.ScaleStats NPC.cs 11690-11733 with the
 * world's GameModeData, NormalMode for a classic world (every enemy
 * multiplier 1, GameModeData.cs 9-37); expert and getGoodWorld fail
 * closed. Net-id variants -65..-11 (but -14, -15) rescale the base row by
 * `scale` (SetDefaultsFromNetId, NPC.cs 1903-2584). */
TG_HD static TG_FN int tg_apply_live_scale(tg_sim_t *sim, tg_npc_t *npc)
{
    int t = npc->type;
    int flags_t = (t >= 0 && t < 688) ? TG_T(tg_npcdump_flags)[t] : 0;
    int projectile_npc = t >= 0 && (flags_t & 4);

    if (!(t >= 0 && (flags_t & 2))
        && (npc->life_max <= 5 || npc->damage == 0 || npc->friendly || npc->town_npc))
        return TG_OK;
    if (sim->world.override_for_expert_mode || sim->world.get_good_world)
        return TG_UNPORTED(sim, 11706);
    if (npc->net_id >= -65 && npc->net_id <= -11 && npc->net_id != -14 && npc->net_id != -15
        && t >= 0 && t < 688 && (flags_t & 1)) {
        int32_t l0 = (int32_t)((float)TG_T(tg_npcdump_lifemax)[t] * 1.0f);
        int32_t d0 = (int32_t)((float)TG_T(tg_npcdump_damage)[t] * 1.0f);
        float v0 = (float)(int32_t)(TG_T(tg_npcdump_value)[t] * 1.0f);
        if (l0 < 6)
            l0 = 6;
        npc->life_max = (int32_t)((float)l0 * npc->scale);
        npc->damage = (int32_t)((float)d0 * npc->scale);
        npc->value = (float)(int32_t)(v0 * npc->scale);
        npc->knock_back_resist *= 1.0f;
        npc->life = npc->life_max;
        npc->def_damage = npc->damage;
        npc->def_defense = npc->defense;
        return TG_OK;
    }
    if (!projectile_npc) {
        npc->value = (float)(int32_t)(npc->value * 1.0f);
        npc->life_max = (int32_t)((float)npc->life_max * 1.0f);
    }
    npc->damage = (int32_t)((float)npc->damage * 1.0f);
    npc->knock_back_resist *= 1.0f;
    if (!projectile_npc && npc->life_max < 6)
        npc->life_max = 6;
    npc->life = npc->life_max;
    npc->def_damage = npc->damage;
    npc->def_defense = npc->defense;
    return TG_OK;
}

/* tr_npc_new (NPC.NewNPC NPC.cs 65240). Slots past TG_NPC_CAP fail with
 * TG_ERR_CAP: the real GetAvailableNPCSlot would return the first one. */
TG_HD static TG_FN int tg_npc_new(tg_sim_t *sim, int32_t x, int32_t y, int32_t type, int32_t start,
                            float ai0, float ai1, float ai2, float ai3, int32_t target,
                            int32_t *out_slot)
{
    int32_t slot = -1;
    int32_t i;
    int32_t flags;
    tg_npc_t *npc;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int wet;
    int rc;

    if (sim->world.get_good_world)
        return TG_UNPORTED(sim, 65245); /* getGoodWorld NewNPC remap */
    /* GetAvailableNPCSlot NPC.cs 65284. SpawnFromLastEmptySlot types have
     * no row flagged here (fail closed below). */
    for (i = start; i < TG_NPC_CAP; i++) {
        if (i < 0)
            break;
        if (i >= sim->npc_count || !sim->npcs[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0)
        return tg_fail(sim, TG_ERR_CAP, 65284);
    if (slot >= sim->npc_count)
        sim->npc_count = slot + 1;
    npc = &sim->npcs[slot];
    rc = tg_apply_set_defaults(sim, npc, type, &flags);
    if (rc)
        return rc;
    if (flags & 2)
        return TG_UNPORTED(sim, 65286); /* SpawnFromLastEmptySlot */
    rc = tg_apply_live_scale(sim, npc);
    if (rc)
        return rc;
    npc->who_am_i = slot;
    if (flags & 1)
        return TG_UNPORTED(sim, 65313); /* GiveTownUniqueData */
    npc->position.x = (float)x - (float)(npc->width / 2);
    npc->position.y = (float)y - (float)npc->height;
    npc->active = 1;
    npc->time_left = (int32_t)((double)sim->world.npc_active_time * 1.25);
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = (tr_world_t *)&sim->tiles.world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    wet = tr_collision_wet_collision(&ctx, pos, npc->width, npc->height);
    if (wet < 0)
        return TG_UNPORTED(sim, 65263);
    npc->wet = wet ? 1u : 0u;
    npc->ai[0] = ai0;
    npc->ai[1] = ai1;
    npc->ai[2] = ai2;
    npc->ai[3] = ai3;
    npc->target = target;
    *out_slot = slot;
    return TG_OK;
}

/* tr_npc_set_defaults_keep_place (net-id variants). */
TG_HD static TG_FN int tg_npc_set_defaults_keep_place(tg_sim_t *sim, tg_npc_t *npc, int32_t type)
{
    float px = npc->position.x;
    float py = npc->position.y;
    int32_t who = npc->who_am_i;
    int32_t old_w = npc->width;
    int32_t old_h = npc->height;
    int32_t flags;
    int rc = tg_apply_set_defaults(sim, npc, type, &flags);
    if (rc)
        return rc;
    rc = tg_apply_live_scale(sim, npc);
    if (rc)
        return rc;
    /* SetDefaults_ForNetId passes sizeScaleOverride, which recenters from
     * the base type's own hitbox (width * scale after the base SetDefaults
     * reset). NPC.cs 11405-11417 (npc_new.c keep_place). */
    if (type < 0) {
        int32_t base = npc->type;
        int32_t bw = old_w;
        int32_t bh = old_h;
        if (base >= 0 && base < 688 && (TG_T(tg_npcdump_flags)[base] & 1)) {
            float bs = TG_T(tg_npcdump_scale)[base];
            bw = (int32_t)((float)TG_T(tg_npcdump_width)[base] * bs);
            bh = (int32_t)((float)TG_T(tg_npcdump_height)[base] * bs);
        }
        npc->position.x = px + (float)(bw / 2) - (float)(npc->width / 2);
        npc->position.y = py + (float)bh - (float)npc->height;
    } else {
        npc->position.x = px;
        npc->position.y = py;
    }
    npc->who_am_i = who;
    npc->active = 1;
    return TG_OK;
}

TG_HD static TG_FN int tg_spawn_new(tg_sim_t *sim, int32_t tile_x, int32_t tile_y, int32_t type,
                              int32_t start, int32_t *out_slot)
{
    return tg_npc_new(sim, tile_x * 16 + 8, tile_y * 16, type, start, 0.0f, 0.0f, 0.0f, 0.0f,
                      255, out_slot);
}

TG_HD static TG_FN int tg_apply_variant(tg_sim_t *sim, int32_t slot, int32_t net_id)
{
    if (slot < 0 || slot >= 200 || slot >= sim->npc_count)
        return TG_OK;
    if (!sim->npcs[slot].active)
        return TG_OK;
    return tg_npc_set_defaults_keep_place(sim, &sim->npcs[slot], net_id);
}

/* ---- spawn_npc.c helpers ---- */

TG_HD static TG_FN int tg_valid_ground_tile(const tg_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t type;
    /* NPC.IsValidSpawningGroundTile NPC.cs:64635. */
    if (!tg_sp_nactive(w, x, y))
        return 0;
    type = (int32_t)tg_sp_type(w, x, y);
    if (!tg_sp_solid(sim, type) || tg_sp_solid_top(sim, type))
        return 0;
    if (tr_tile_sets_is_skipped_for_npcspawning_ground_type_check(type))
        return 0;
    return 1;
}

TG_HD static TG_FN int32_t tg_proper_ground_type(const tg_sim_t *sim, const tr_world_t *w,
                                           int32_t spawn_tile_type, int32_t x, int32_t y)
{
    int32_t i;
    /* NPC.SpawnNPC_TryFindingProperGroundTileType NPC.cs:64623. */
    if (!tg_valid_ground_tile(sim, w, x, y)) {
        for (i = y + 1; i < y + 30; i++)
            if (tg_valid_ground_tile(sim, w, x, i))
                return (int32_t)tg_sp_type(w, x, i);
    }
    return spawn_tile_type;
}

TG_HD static inline int tg_rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

TG_HD static TG_FN int tg_lucky_slime(tg_sim_t *sim, tg_player_t *p, int32_t slot)
{
    int rl;
    /* NPC.cs:64490. type==1 after NewNPC/SetDefaults. */
    if (slot < 0 || slot >= 200 || slot >= sim->npc_count)
        return TG_OK;
    if (!sim->npcs[slot].active || sim->npcs[slot].type != 1)
        return TG_OK;
    rl = tg_roll_luck(sim, p, 180, 64490u);
    if (rl < 0)
        return TG_UNPORTED(sim, 64490);
    if (rl == 0)
        return tg_apply_variant(sim, slot, -4);
    if (sim->world.tenth_anniversary_world) {
        rl = tg_roll_luck(sim, p, 180, 64493u);
        if (rl < 0)
            return TG_UNPORTED(sim, 64493);
        if (rl == 0)
            return tg_apply_variant(sim, slot, 667);
    }
    return TG_OK;
}

TG_HD static TG_FN int tg_find_cattail_top(tg_sim_t *sim, const tr_world_t *w, int32_t land_x,
                                     int32_t land_y, int32_t *cattail_x, int32_t *cattail_y)
{
    int32_t i;
    int32_t j;
    int32_t num = 1;
    /* NPC.FindCattailTop NPC.cs:64650. */
    *cattail_x = land_x;
    *cattail_y = land_y;
    if (!tr_worldgen_in_world(land_x, land_y, 31, sim->world.max_tiles_x, sim->world.max_tiles_y))
        return 0;
    for (i = land_x - 30; i <= land_x + 30; i++) {
        for (j = land_y - 20; j <= land_y + 20; j++) {
            if (tg_sp_active(w, i, j) && tg_sp_type(w, i, j) == 519 && tg_sp_frame_x(w, i, j) >= 180
                && tr_rng_next_max(&sim->main_rand, num, 64661u) == 0) {
                *cattail_x = i;
                *cattail_y = j;
                num++;
            }
        }
    }
    return (*cattail_x != land_x || *cattail_y != land_y);
}

TG_HD static TG_FN int32_t tg_roll_dragonfly(tg_sim_t *sim, int32_t tile_type)
{
    /* NPC.RollDragonflyType NPC.cs:61309. */
    int32_t i = tr_rng_next_max(&sim->main_rand, 3, 61312u);
    if (i < 0)
        i = 0;
    if (i > 2)
        i = 2;
    if (tile_type == 53)
        return i == 0 ? 595 : (i == 1 ? 598 : 600);
    return i == 0 ? 596 : (i == 1 ? 597 : 599);
}

TG_HD static TG_FN int tg_sandstone_check(tg_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t num = 0;
    int32_t i;
    int32_t j;
    /* NPC.Spawning_SandstoneCheck NPC.cs:61257. */
    if (!tr_worldgen_in_world(x, y, 10, sim->world.max_tiles_x, sim->world.max_tiles_y))
        return 0;
    for (i = 0; i < 8; i++) {
        if (!tg_sp_active(w, x, y + i)
            || !tr_tile_sets_conversion_sand((int32_t)tg_sp_type(w, x, y + i)))
            break;
        num++;
        for (j = 1; j <= 4; j++) {
            if (!tg_sp_active(w, x + j, y + i)
                || !tr_tile_sets_conversion_sand((int32_t)tg_sp_type(w, x + j, y + i)))
                break;
            num++;
        }
        for (j = 1; j <= 4; j++) {
            if (!tg_sp_active(w, x - j, y + i)
                || !tr_tile_sets_conversion_sand((int32_t)tg_sp_type(w, x - j, y + i)))
                break;
            num++;
        }
    }
    if (sim->world.remix_world)
        return num >= 10;
    return num >= 40;
}

/* spawn_npc.c spawn_day_surface (NPC.cs:63862 day surface table). */
TG_HD static TG_FN int tg_spawn_day_surface(tg_sim_t *sim, tg_player_t *p, int32_t num, int32_t num2,
                                      int32_t num3, int32_t num49, int32_t num50, int flag7,
                                      int flag15, int flag19, int flag20, int too_windy,
                                      int happy_windy, int32_t *new_npc)
{
    int32_t num100;
    int32_t slot;
    int32_t extra;
    int32_t cattail_x;
    int32_t cattail_y;
    int32_t beach = 380;
    int rc = TG_OK;
    int rl;
    const tr_world_t *w = tg_sp_tiles(sim);

    num100 = num - sim->world.spawn_tile_x;
    if (num100 < 0)
        num100 = -num100;
    if (!flag7 && num100 < sim->world.max_tiles_x / 2
        && tr_rng_next_max(&sim->main_rand, 15, 63864u) == 0
        && (num49 == 2 || num49 == 477 || num49 == 109 || num49 == 492 || num49 == 147
            || num49 == 161)) {
        if (num49 == 147 || num49 == 161)
            return tg_spawn_new(sim, num, num2,
                                tr_rng_next_max(&sim->main_rand, 2, 63866u) == 0 ? 148 : 149, 0,
                                &slot);
        if (!too_windy && !sim->world.raining && sim->world.day_time && flag20) {
            /* UnifiedRandom.Next(0) returns 0. NPC.cs:63871. */
            if (tr_rng_next_max(&sim->main_rand, sim->world.npc_stink_bug_chance, 63871u) == 0) {
                rc = tg_spawn_new(sim, num, num2, 669, 0, &slot);
                if (rc)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 4, 63873u) == 0) {
                    rc = tg_spawn_new(sim, num - 1, num2, 669, 0, &extra);
                    if (rc)
                        return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 4, 63876u) == 0) {
                    rc = tg_spawn_new(sim, num + 1, num2, 669, 0, &extra);
                    if (rc)
                        return rc;
                }
                return TG_OK;
            }
        }
        if (!too_windy && !sim->world.raining && sim->world.day_time && flag20) {
            if (tr_rng_next_max(&sim->main_rand, sim->world.npc_butterfly_chance, 63879u) == 0) {
                rl = tg_roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63880u);
                if (rl < 0)
                    return TG_UNPORTED(sim, 63880);
                rc = tg_spawn_new(sim, num, num2, rl == 0 ? 444 : 356, 0, &slot);
                if (rc)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 4, 63885u) == 0) {
                    rc = tg_spawn_new(sim, num - 1, num2, 356, 0, &extra);
                    if (rc)
                        return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 4, 63888u) == 0) {
                    rc = tg_spawn_new(sim, num + 1, num2, 356, 0, &extra);
                    if (rc)
                        return rc;
                }
                return TG_OK;
            }
        }
        if (too_windy && !sim->world.raining && sim->world.day_time && flag20) {
            if (tr_rng_next_max(&sim->main_rand, sim->world.npc_butterfly_chance / 2, 63891u) == 0) {
                rl = tg_roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63892u);
                if (rl < 0)
                    return TG_UNPORTED(sim, 63892);
                rc = tg_spawn_new(sim, num, num2, rl == 0 ? 605 : 604, 0, &slot);
                if (rc)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 3, 63897u) != 0) {
                    rc = tg_spawn_new(sim, num, num2, 604, 0, &extra);
                    if (rc)
                        return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 2, 63900u) == 0) {
                    rc = tg_spawn_new(sim, num, num2, 604, 0, &extra);
                    if (rc)
                        return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 3, 63903u) == 0) {
                    rc = tg_spawn_new(sim, num, num2, 604, 0, &extra);
                    if (rc)
                        return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 4, 63906u) == 0) {
                    rc = tg_spawn_new(sim, num, num2, 604, 0, &extra);
                    if (rc)
                        return rc;
                }
                return TG_OK;
            }
        }
        rl = tg_roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63909u);
        if (rl < 0)
            return TG_UNPORTED(sim, 63909);
        if (rl == 0)
            return tg_spawn_new(sim, num, num2, 443, 0, &slot);
        rl = tg_roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63912u);
        if (rl < 0)
            return TG_UNPORTED(sim, 63912);
        if (rl == 0 && (double)num2 <= sim->world.world_surface)
            return tg_spawn_new(sim, num, num2, 539, 0, &slot);
        if (sim->world.halloween && tr_rng_next_max(&sim->main_rand, 3, 63915u) != 0)
            return tg_spawn_new(sim, num, num2, 303, 0, &slot);
        if (sim->world.x_mas && tr_rng_next_max(&sim->main_rand, 3, 63918u) != 0)
            return tg_spawn_new(sim, num, num2, 337, 0, &slot);
        if (tg_party_is_up(sim) && tr_rng_next_max(&sim->main_rand, 3, 63921u) != 0)
            return tg_spawn_new(sim, num, num2, 540, 0, &slot);
        if (tr_rng_next_max(&sim->main_rand, 3, 63924u) == 0
            && (double)num2 <= sim->world.world_surface)
            /* Utils.SelectRandom short[2] {299, 538}. Utils.cs:1441. */
            return tg_spawn_new(sim, num, num2,
                                tr_rng_next_max(&sim->main_rand, 2, 63925u) == 0 ? 299 : 538, 0,
                                &slot);
        return tg_spawn_new(sim, num, num2, 46, 0, &slot);
    }
    if (!flag7 && num > beach && num < sim->world.max_tiles_x - beach
        && tr_rng_next_max(&sim->main_rand, 12, 63934u) == 0 && num49 == 53)
        return tg_spawn_new(sim, num, num2, tr_rng_next_range(&sim->main_rand, 366, 368, 63935u), 0,
                            &slot);
    if ((num49 == 2 || num49 == 477 || num49 == 53) && !too_windy && !sim->world.raining
        && sim->world.day_time && tr_rng_next_max(&sim->main_rand, 3, 63937u) != 0
        && ((double)num2 <= sim->world.world_surface || sim->world.remix_world)
        && tg_find_cattail_top(sim, w, num, num2, &cattail_x, &cattail_y)) {
        rl = tg_roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63938u);
        if (rl < 0)
            return TG_UNPORTED(sim, 63938);
        rc = tg_spawn_new(sim, cattail_x, cattail_y, rl == 0 ? 601 : tg_roll_dragonfly(sim, num49), 0,
                          &slot);
        if (rc)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, 63943u) == 0) {
            rc = tg_spawn_new(sim, cattail_x - 1, cattail_y, tg_roll_dragonfly(sim, num49), 0, &extra);
            if (rc)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 63946u) == 0) {
            rc = tg_spawn_new(sim, cattail_x + 1, cattail_y, tg_roll_dragonfly(sim, num49), 0, &extra);
            if (rc)
                return rc;
        }
        return TG_OK;
    }
    if (!flag7 && num100 < sim->world.max_tiles_x / 3 && sim->world.day_time
        && sim->world.time < 18000.0
        && (num49 == 2 || num49 == 477 || num49 == 109 || num49 == 492)
        && tr_rng_next_max(&sim->main_rand, 4, 63949u) == 0
        && (double)num2 <= sim->world.world_surface
        && tg_count_npcs(sim, 74) + tg_count_npcs(sim, 297) + tg_count_npcs(sim, 298) < 6) {
        int32_t num101 = tr_rng_next_max(&sim->main_rand, 4, 63950u);
        rl = tg_roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63951u);
        if (rl < 0)
            return TG_UNPORTED(sim, 63951);
        if (rl == 0)
            return tg_spawn_new(sim, num, num2, 442, 0, &slot);
        if (num101 == 0)
            return tg_spawn_new(sim, num, num2, 297, 0, &slot);
        if (num101 == 1)
            return tg_spawn_new(sim, num, num2, 298, 0, &slot);
        return tg_spawn_new(sim, num, num2, 74, 0, &slot);
    }
    if (!flag7 && num100 < sim->world.max_tiles_x / 3
        && tr_rng_next_max(&sim->main_rand, 15, 63968u) == 0
        && (num49 == 2 || num49 == 477 || num49 == 109 || num49 == 492 || num49 == 147)) {
        int32_t num102 = tr_rng_next_max(&sim->main_rand, 4, 63969u);
        rl = tg_roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63970u);
        if (rl < 0)
            return TG_UNPORTED(sim, 63970);
        if (rl == 0)
            return tg_spawn_new(sim, num, num2, 442, 0, &slot);
        if (num102 == 0)
            return tg_spawn_new(sim, num, num2, 297, 0, &slot);
        if (num102 == 1)
            return tg_spawn_new(sim, num, num2, 298, 0, &slot);
        return tg_spawn_new(sim, num, num2, 74, 0, &slot);
    }
    if (!flag7 && num100 > sim->world.max_tiles_x / 3 && num49 == 2
        && tr_rng_next_max(&sim->main_rand, 300, 63987u) == 0 && !tg_count_npcs(sim, 50))
        return TG_UNPORTED(sim, 63988); /* King Slime SpawnOnPlayer */
    if (!flag15 && num49 == 53 && (num < beach || num > sim->world.max_tiles_x - beach)) {
        if (!flag7 && tr_rng_next_max(&sim->main_rand, 10, 63991u) == 0)
            return tg_spawn_new(sim, num, num2, 602, 0, &slot);
        if (flag7)
            return TG_UNPORTED(sim, 63994); /* beach water critter */
        return TG_OK;
    }
    if (!flag7 && num49 == 53 && tr_rng_next_max(&sim->main_rand, 5, 64036u) == 0
        && tg_sandstone_check(sim, w, num, num2) && !flag7) {
        rc = tg_spawn_new(sim, num, num2, 69, 0, &slot);
        if (rc)
            return rc;
        *new_npc = slot;
        return TG_OK;
    }
    if (num49 == 53 && !flag7) {
        rc = tg_spawn_new(sim, num, num2, 61, 0, &slot);
        if (rc)
            return rc;
        *new_npc = slot;
        return TG_OK;
    }
    if (!flag7 && (num100 > sim->world.max_tiles_x / 3 || sim->world.remix_world)
        && (tr_rng_next_max(&sim->main_rand, 15, 64042u) == 0
            || (!sim->world.npc_downed_goblins && sim->world.world_gen_shadow_orb_smashed
                && tr_rng_next_max(&sim->main_rand, 7, 64042u) == 0))) {
        rc = tg_spawn_new(sim, num, num2, 73, 0, &slot);
        if (rc)
            return rc;
        *new_npc = slot;
        return TG_OK;
    }
    if (sim->world.raining && tr_rng_next_max(&sim->main_rand, 4, 64045u) == 0) {
        rc = tg_spawn_new(sim, num, num2, 224, 0, &slot);
        if (rc)
            return rc;
        *new_npc = slot;
        return TG_OK;
    }
    if (!flag7 && sim->world.raining && tr_rng_next_max(&sim->main_rand, 2, 64048u) == 0) {
        rc = tg_spawn_new(sim, num, num2, 225, 0, &slot);
        if (rc)
            return rc;
        *new_npc = slot;
        return TG_OK;
    }
    if (!flag7 && num50 == 0 && happy_windy && flag19
        && tr_rng_next_max(&sim->main_rand, 3, 64051u) != 0) {
        rc = tg_spawn_new(sim, num, num2, 594, 0, &slot);
        if (rc)
            return rc;
        *new_npc = slot;
        return TG_OK;
    }
    if (!flag7 && num50 == 0 && (num3 == 2 || num3 == 477) && happy_windy && flag19
        && tr_rng_next_max(&sim->main_rand, 10, 64054u) != 0) {
        rc = tg_spawn_new(sim, num, num2, 628, 0, &slot);
        if (rc)
            return rc;
        *new_npc = slot;
        return TG_OK;
    }
    if (!flag7) {
        rc = tg_spawn_new(sim, num, num2, 1, 0, &slot);
        if (rc)
            return rc;
        *new_npc = slot;
        switch (num49) {
        case 60:
            rc = tg_apply_variant(sim, slot, -10);
            break;
        case 147:
        case 161:
            rc = tg_apply_variant(sim, slot, 147);
            break;
        default:
            if (sim->world.halloween && tr_rng_next_max(&sim->main_rand, 3, 64068u) != 0) {
                rc = tg_apply_variant(sim, slot, 302);
            } else if (sim->world.x_mas && tr_rng_next_max(&sim->main_rand, 3, 64070u) != 0) {
                rc = tg_apply_variant(sim, slot,
                                      tr_rng_next_range(&sim->main_rand, 333, 337, 64071u));
            } else if (tr_rng_next_max(&sim->main_rand, 3, 64072u) == 0
                       || (num100 < 200 && !tg_expert_mode(sim))) {
                rc = tg_apply_variant(sim, slot, -3);
            } else if (tr_rng_next_max(&sim->main_rand, 10, 64074u) == 0
                       && (num100 > 400 || tg_expert_mode(sim))) {
                rc = tg_apply_variant(sim, slot, -7);
            }
            break;
        }
        return rc;
    }
    return TG_OK;
}

/* spawn_npc.c wg_solid_tile: WorldGen.SolidTile. */
TG_HD static TG_FN int tg_sp_wg_solid_tile(const tg_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = tg_sp_tiles(sim);
    int32_t type;
    uint32_t b;
    if (!tg_sp_tile_in(w, x, y) || !tg_sp_active(w, x, y))
        return 0;
    type = (int32_t)tg_sp_type(w, x, y);
    b = tg_rd_state(w, tr_tile_id(w, x, y)).bits;
    return tg_sp_solid(sim, type) && !tg_sp_solid_top(sim, type)
        && (b & TR_STATE_HALF_BLOCK) == 0 && (b & TR_STATE_SLOPE_MASK) == 0
        && (b & TR_STATE_ACTUATED) == 0;
}

/* spawn_npc.c water_surface_above (NPC.cs 62529-62538). */
TG_HD static TG_FN int32_t tg_sp_water_surface_above(const tg_sim_t *sim, int32_t num, int32_t num2)
{
    const tr_world_t *w = tg_sp_tiles(sim);
    int32_t n;
    for (n = num2 - 1; n > num2 - 50; n--) {
        if (tg_sp_liquid(w, num, n) == 0 && !tg_sp_wg_solid_tile(sim, num, n)
            && !tg_sp_wg_solid_tile(sim, num, n + 1) && !tg_sp_wg_solid_tile(sim, num, n + 2))
            return n + 2;
    }
    return -1;
}

/* spawn_npc.c water_and_beach_chain (NPC.cs 62516-62729), run on every
 * spawn attempt: hardmode water, ocean, the sleeping Angler, frogs and
 * piranha, deep water, water critters (the arena despawns critters right
 * after the spawn) and the bound town NPCs. The ocean, the beach Angler,
 * jungle-water frogs and ducks and every bound-NPC roll fail closed.
 * *matched is 1 when a branch condition held. */
TG_HD static TG_FN int tg_water_chain(tg_sim_t *sim, tg_player_t *p, int32_t num, int32_t num2,
                                int32_t num3, int32_t num49, int flag7, int flag15, int flag20,
                                int too_windy, int *matched)
{
    const tr_world_t *w = tg_sp_tiles(sim);
    int32_t mx = sim->world.max_tiles_x;
    const int32_t ocean = 250, beach = 380; /* WorldGen.cs 785-786 */
    double ocean_level = (sim->world.world_surface + sim->world.rock_layer) / 2.0 + 40.0;
    int sand = tr_tile_sets_main_tile_sand(num49);
    int flag21 = (double)num2 >= sim->world.rock_layer;
    int flag22;
    int32_t slot;
    int rl;

    (void)w;
    *matched = 0;
    if (sim->world.remix_world)
        return TG_UNPORTED(sim, 62130);
    flag22 = ((num < ocean || num > mx - ocean) && sand && (double)num2 < sim->world.rock_layer)
        || (num3 == 53 && !((double)num2 > ocean_level) && (num < beach || num > mx - beach));
    if (sim->world.hard_mode && flag7)
        return TG_UNPORTED(sim, 62516); /* hardmode water */
    if (flag7 && flag22)
        return TG_UNPORTED(sim, 62525); /* ocean */
    if (!flag7 && !sim->world.npc_saved_angler && !tg_count_npcs(sim, 376)
        && (num < beach || num > mx - beach) && sand
        && (double)num2 < sim->world.world_surface)
        return TG_UNPORTED(sim, 62612); /* sleeping Angler */
    /* Frogs and piranha. NPC.cs 62615-62650. */
    if (flag7 && ((flag21 && tr_rng_next_max(&sim->main_rand, 2, 62615u) == 0) || num49 == 60)) {
        *matched = 1;
        if (num49 == 60 && flag20 && num2 > 50
            && tr_rng_next_max(&sim->main_rand, 3, 62617u) == 0 && sim->world.day_time)
            return TG_UNPORTED(sim, 62617); /* jungle water frogs and ducks */
        return tg_spawn_new(sim, num, num2, 58, 0, &slot);
    }
    /* Deep water. NPC.cs 62652-62657. */
    if (flag7 && (double)num2 > sim->world.world_surface
        && tr_rng_next_max(&sim->main_rand, 3, 62652u) == 0) {
        *matched = 1;
        return tg_spawn_new(sim, num, num2, 63, 0, &slot);
    }
    /* Water critters. NPC.cs 62658-62720. */
    if (flag7 && tr_rng_next_max(&sim->main_rand, 4, 62658u) == 0
        && ((num > ocean && num < mx - ocean) || (double)num2 > sim->world.world_surface + 50.0)) {
        *matched = 1;
        if (tg_zone_bit(p->zone1, 1))
            return tg_spawn_new(sim, num, num2, 57, 0, &slot);
        if (tg_zone_bit(p->zone1, 6))
            return tg_spawn_new(sim, num, num2, 465, 0, &slot);
        if ((double)num2 < sim->world.world_surface && num2 > 50
            && tr_rng_next_max(&sim->main_rand, 3, 62665u) != 0 && sim->world.day_time) {
            int32_t num74 = tg_sp_water_surface_above(sim, num, num2);
            if (num74 > num2)
                num74 = num2;
            if (num74 > 0 && !flag15) {
                if (tr_rng_next_max(&sim->main_rand, 5, 62679u) == 0 && (num3 == 2 || num3 == 477))
                    return tg_spawn_new(sim, num, num74, 616, 0, &slot);
                if (num3 == 53) {
                    if (tr_rng_next_max(&sim->main_rand, 2, 62683u) == 0 && !too_windy
                        && sim->world.cloud_alpha == 0.0f)
                        return TG_UNPORTED(sim, 62684); /* duck flock */
                    return tg_spawn_new(sim, num, num74, 608, 0, &slot);
                }
                if (tr_rng_next_max(&sim->main_rand, 2, 62696u) == 0)
                    return tg_spawn_new(sim, num, num74, 362, 0, &slot);
                return tg_spawn_new(sim, num, num74, 364, 0, &slot);
            }
            if (num3 == 53 && num > beach && num < mx - beach)
                return tg_spawn_new(sim, num, num74, 607, 0, &slot);
        } else if (num3 == 53 && num > beach && num < mx - beach) {
            return tg_spawn_new(sim, num, num2, 607, 0, &slot);
        }
        rl = tg_roll_luck(sim, p, sim->world.npc_gold_critter_chance, 62713u);
        if (rl < 0)
            return TG_UNPORTED(sim, 62713);
        return tg_spawn_new(sim, num, num2, rl == 0 ? 592 : 55, 0, &slot);
    }
    /* Bound Goblin, Wizard, Old Man slime. NPC.cs 62721-62729. */
    if (sim->world.npc_downed_goblins)
        return TG_UNPORTED(sim, 62721);
    if (sim->world.hard_mode)
        return TG_UNPORTED(sim, 62724);
    if (sim->world.npc_downed_boss3)
        return TG_UNPORTED(sim, 62727);
    return TG_OK;
}

/* spawn_npc.c select_and_spawn: ChooseSpawn and the table order of NPC.cs
 * 62194-64333 up to the day-surface table; other tables fail closed. */
namespace tgl_spawn_night {
TG_HD TG_LIFT_PUB int tr_npc_spawn_night_surface(tg_sim_t *sim, tg_player_t *p, int32_t k, int32_t num,
                                            int32_t num2, int32_t num3, int32_t num49, int too_windy,
                                            int32_t *new_npc);
}

TG_HD static TG_FN int tg_select_and_spawn(tg_sim_t *sim, tg_player_t *p, int32_t num, int32_t num2,
                                     int32_t num3, int32_t num49, int32_t num50, int32_t num8,
                                     int32_t num9, int flag3, int flag6, int flag7, int flag11,
                                     int flag13, int flag15, int too_windy, int flag17, int flag20,
                                     int flag19, int happy_windy)
{
    int32_t new_npc = 200;
    int32_t slot;
    int rc;
    int rl;
    const tr_world_t *w = tg_sp_tiles(sim);

    /* NPCLoader.ChooseSpawn NPCLoader.cs:1044. One NextDouble. */
    (void)tr_rng_next_double(&sim->main_rand, 62194u);

    if (tg_zone_bit(p->zone2, 3) || tg_zone_bit(p->zone2, 2) || tg_zone_bit(p->zone2, 4)
        || tg_zone_bit(p->zone2, 1))
        return TG_UNPORTED(sim, 62202); /* celestial tower table */
    if (flag3)
        return TG_UNPORTED(sim, 62264); /* sky table */
    if (flag6)
        return TG_UNPORTED(sim, 62291); /* invasion tables */
    if (num50 == 244 && !sim->world.remix_world)
        return TG_UNPORTED(sim, 62377); /* echo wall table */
    if (!sim->world.npc_saved_bartender && sim->world.npc_downed_boss2 && !tg_count_npcs(sim, 579)
        && !flag7) {
        if (tr_rng_next_max(&sim->main_rand, 80, 62430u) == 0)
            return TG_UNPORTED(sim, 62430); /* bartender */
    }
    if (tg_sp_wall(w, num, num2) == 62 || flag11)
        return TG_UNPORTED(sim, 62433); /* spider cave */
    if (flag13)
        return TG_UNPORTED(sim, 62445); /* desert cave */
    {
        int matched = 0;
        rc = tg_water_chain(sim, p, num, num2, num3, num49, flag7, flag15, flag20, too_windy,
                            &matched);
        if (rc)
            return rc;
        if (matched)
            goto done;
    }
    /* flag12 (town critters) is never set on this path. */
    if (sim->world.npc_fairy_log)
        return TG_UNPORTED(sim, 63384); /* underground fairy */
    if (!sim->world.remix_world && !flag7
        && (!sim->world.day_time || tg_sp_wall(w, num, num2) > 0)
        && tg_sp_wall(w, num8, num9) == 244 && !sim->world.eclipse && !sim->world.blood_moon) {
        rl = tg_roll_luck(sim, p, 30, 63394u);
        if (rl < 0)
            return TG_UNPORTED(sim, 63394);
        if (rl == 0 && tg_count_npcs(sim, 624) <= tr_rng_next_max(&sim->main_rand, 3, 63394u)) {
            rc = tg_spawn_new(sim, num, num2, 624, 0, &slot);
            if (rc)
                return rc;
            new_npc = slot;
            goto done;
        }
    }
    if (!tg_zone_bit(p->zone1, 1) && !tg_zone_bit(p->zone1, 6) && !flag7 && !sim->world.eclipse
        && !sim->world.blood_moon) {
        int32_t range = sim->world.remix_world ? 5 : 10;
        int32_t wall_n;
        int y_ok;
        rl = tg_roll_luck(sim, p, range, 63397u);
        if (rl < 0)
            return TG_UNPORTED(sim, 63397);
        y_ok = (!sim->world.remix_world
                && (double)num2 >= sim->world.world_surface * 0.800000011920929
                && (double)num2 < sim->world.world_surface * 1.100000023841858)
            || (sim->world.remix_world && (double)num2 > sim->world.rock_layer
                && num2 < sim->world.max_tiles_y - 350);
        wall_n = (int32_t)tg_sp_wall(w, num, num2);
        if (rl == 0 && y_ok
            && tg_count_npcs(sim, 624) <= tr_rng_next_max(&sim->main_rand, 3, 63397u)
            && (!sim->world.day_time || wall_n > 0)
            && (wall_n == 63 || wall_n == 2 || wall_n == 196 || wall_n == 197 || wall_n == 198
                || wall_n == 199)) {
            rc = tg_spawn_new(sim, num, num2, 624, 0, &slot);
            if (rc)
                return rc;
            new_npc = slot;
            goto done;
        }
    }
    if (sim->world.hard_mode)
        return TG_UNPORTED(sim, 63400); /* hardMode table */
    if (num3 == 70 && (double)num2 <= sim->world.world_surface
        && tr_rng_next_max(&sim->main_rand, 3, 63403u) != 0)
        return TG_UNPORTED(sim, 63403); /* surface mushroom */
    if (sim->world.halloween)
        return TG_UNPORTED(sim, 63464); /* halloween table */
    if (num49 == 60) {
        rl = tg_roll_luck(sim, p, 500, 63467u);
        if (rl < 0)
            return TG_UNPORTED(sim, 63467);
        if (rl == 0)
            return TG_UNPORTED(sim, 63467); /* Doctor Bones */
        if ((double)num2 > sim->world.world_surface
            && tr_rng_next_max(&sim->main_rand, 60, 63470u) == 0)
            return TG_UNPORTED(sim, 63470); /* jungle bat */
    }
    if ((double)num2 > sim->world.world_surface && num2 < sim->world.max_tiles_y - 210
        && !tg_zone_bit(p->zone1, 5) && !tg_zone_bit(p->zone1, 6) && !tg_zone_bit(p->zone1, 1)
        && !tg_zone_bit(p->zone1, 4) && !tg_zone_bit(p->zone1, 2)
        && tr_rng_next_max(&sim->main_rand, 8, 63473u) == 0) {
        rl = tg_roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63474u);
        if (rl < 0)
            return TG_UNPORTED(sim, 63474);
        rc = tg_spawn_new(sim, num, num2, rl == 0 ? 448 : 357, 0, &slot);
        if (rc)
            return rc;
        new_npc = slot;
        goto done;
    }
    if ((double)num2 > sim->world.world_surface && num2 < sim->world.max_tiles_y - 210
        && !tg_zone_bit(p->zone1, 5) && !tg_zone_bit(p->zone1, 6) && !tg_zone_bit(p->zone1, 1)
        && !tg_zone_bit(p->zone1, 4) && !tg_zone_bit(p->zone1, 2)
        && tr_rng_next_max(&sim->main_rand, 13, 63479u) == 0) {
        rl = tg_roll_luck(sim, p, sim->world.npc_gold_critter_chance, 63480u);
        if (rl < 0)
            return TG_UNPORTED(sim, 63480);
        rc = tg_spawn_new(sim, num, num2, rl == 0 ? 447 : 300, 0, &slot);
        if (rc)
            return rc;
        new_npc = slot;
        goto done;
    }
    if ((double)num2 > sim->world.world_surface
        && (double)num2 < (sim->world.rock_layer + (double)sim->world.max_tiles_y) / 2.0
        && !tg_zone_bit(p->zone1, 5) && !tg_zone_bit(p->zone1, 6) && !tg_zone_bit(p->zone1, 1)
        && !tg_zone_bit(p->zone1, 2) && tr_rng_next_max(&sim->main_rand, 13, 63485u) == 0) {
        rc = tg_spawn_new(sim, num, num2, 359, 0, &slot);
        if (rc)
            return rc;
        new_npc = slot;
        goto done;
    }
    if (flag20 && tg_zone_bit(p->zone1, 4) && !tg_zone_bit(p->zone1, 6) && !tg_zone_bit(p->zone1, 1))
        return TG_UNPORTED(sim, 63488); /* surface jungle table */
    if (flag20) {
        if (tg_zone_bit(p->zone4, 6) && !flag7 && (num3 == 2 || num3 == 477)
            && tr_rng_next_max(&sim->main_rand, 10, 63847u) == 0)
            return TG_UNPORTED(sim, 63847); /* graveyard maggot */
        if (sim->world.hard_mode)
            return TG_UNPORTED(sim, 63853);
        if (!tg_zone_bit(p->zone4, 6) && sim->world.day_time) {
            rc = tg_spawn_day_surface(sim, p, num, num2, num3, num49, num50, flag7, flag15, flag19,
                                      flag20, too_windy, happy_windy, &new_npc);
            if (rc)
                return rc;
            goto done;
        }
        /* NPC.cs:64080 night surface table, lifted (npc_spawn_tables.c);
         * the arena's one player is slot 0. */
        rc = tgl_spawn_night::tr_npc_spawn_night_surface(sim, p, 0, num, num2, num3, num49, too_windy,
                                                         &new_npc);
        if (rc)
            return rc;
        goto done;
    }
    if (flag17)
        return TG_UNPORTED(sim, 64200); /* underground table */
    return TG_UNPORTED(sim, 64333); /* cavern / underworld tables */
done:
    return tg_lucky_slime(sim, p, new_npc);
}

/* spawn_npc.c spawn_one_player. */
TG_HD static TG_FN int tg_spawn_one_player(tg_sim_t *sim, int32_t k, int32_t num4)
{
    tg_player_t *p = &sim->players[k];
    int32_t spawn_rate;
    int32_t max_spawns;
    int32_t num8;
    int32_t num9;
    int flag4 = 0;
    int flag5 = 0;
    int flag6 = 0;
    int32_t sh = sim->world.npc_s_height;
    uint16_t wall = 0;
    const tr_world_t *w = tg_sp_tiles(sim);
    int32_t i;

    if (!p->active || p->dead)
        return TG_OK;
    /* NPC.cs:61408 Moon Lord exclusion; isNearFairy below. The
     * npcsFoundForCheckActive filter is not kept: fail closed when one of
     * those types is alive. */
    for (i = 0; i < sim->npc_count; i++) {
        int32_t t = sim->npcs[i].type;
        if (sim->npcs[i].active && (t == 398 || t == 583 || t == 584 || t == 585))
            return TG_UNPORTED(sim, 61408);
    }
    if (sim->world.slime_rain)
        return TG_UNPORTED(sim, 61411); /* SlimeRainSpawns */
    /* NPC.cs:61427 invasion band. */
    if (sim->world.invasion_type > 0 && sim->world.invasion_delay == 0
        && sim->world.invasion_size > 0
        && ((double)p->position.y < sim->world.world_surface * 16.0 + (double)sh
            || sim->world.remix_world))
        return TG_UNPORTED(sim, 61427);
    if (tg_zone_bit(p->zone2, 1) || tg_zone_bit(p->zone2, 2) || tg_zone_bit(p->zone2, 3)
        || tg_zone_bit(p->zone2, 4))
        flag6 = 1;

    num8 = tr_f32_to_i32((p->position.x + (float)(p->width / 2)) / 16.0f);
    num9 = tr_f32_to_i32((p->position.y + (float)(p->height / 2)) / 16.0f);
    if (w->tile_type && w->wall_type && w->state && num8 >= 0 && num9 >= 0 && num8 < w->width
        && num9 < w->height) {
        wall = tg_rd_wall_type(w, tr_tile_id(w, num8, num9));
        if (tr_wall_sets_main_wall_house((int32_t)wall))
            flag5 = 1;
        if (wall == 87)
            flag4 = 1;
    }

    spawn_rate = sim->world.npc_default_spawn_rate;
    max_spawns = sim->world.npc_default_max_spawns;
    if (sim->world.hard_mode) {
        spawn_rate = tg_mul_f64(sim->world.npc_default_spawn_rate, 0.9);
        max_spawns = sim->world.npc_default_max_spawns + 1;
    }
    if (p->position.y > (float)(tg_underworld_layer(sim) * 16)) {
        max_spawns = tg_mul_f32(max_spawns, 2.0f);
    } else if ((double)p->position.y > sim->world.rock_layer * 16.0 + (double)sh) {
        if (sim->world.remix_world)
            return TG_UNPORTED(sim, 61470);
        spawn_rate = tg_mul_f64(spawn_rate, 0.4);
        max_spawns = tg_mul_f32(max_spawns, 1.9f);
    } else if ((double)p->position.y > sim->world.world_surface * 16.0 + (double)sh) {
        if (sim->world.remix_world)
            return TG_UNPORTED(sim, 61486);
        if (sim->world.hard_mode) {
            spawn_rate = tg_mul_f64(spawn_rate, 0.45);
            max_spawns = tg_mul_f32(max_spawns, 1.8f);
        } else {
            spawn_rate = tg_mul_f64(spawn_rate, 0.5);
            max_spawns = tg_mul_f32(max_spawns, 1.7f);
        }
    } else if (sim->world.remix_world) {
        return TG_UNPORTED(sim, 61499);
    } else if (!sim->world.day_time) {
        spawn_rate = tg_mul_f64(spawn_rate, 0.6);
        max_spawns = tg_mul_f32(max_spawns, 1.3f);
        if (sim->world.blood_moon)
            return TG_UNPORTED(sim, 61508);
        if ((sim->world.pumpkin_moon || sim->world.snow_moon)
            && (double)p->position.y < sim->world.world_surface * 16.0)
            return TG_UNPORTED(sim, 61513);
    } else if (sim->world.day_time && sim->world.eclipse) {
        return TG_UNPORTED(sim, 61518);
    }
    if (tg_zone_bit(p->zone1, 5) && (double)(p->position.y / 16.0f) < sim->world.world_surface) {
        max_spawns = tr_f32_to_i32((float)max_spawns + (float)max_spawns * sim->world.cloud_alpha);
        spawn_rate = tr_f32_to_i32((float)spawn_rate * (1.0f - sim->world.cloud_alpha + 1.0f) / 2.0f);
    }
    if (sim->world.drunk_world && wall == 86)
        return TG_UNPORTED(sim, 61550);
    if (tg_zone_bit(p->zone1, 0)) {
        spawn_rate = tg_mul_f64(spawn_rate, 0.3);
        max_spawns = tg_mul_f32(max_spawns, 1.8f);
    } else if (tg_zone_bit(p->zone3, 7)) {
        spawn_rate = tg_mul_f32(spawn_rate, sim->world.hard_mode ? 0.4f : 0.9f);
        max_spawns = tg_mul_f32(max_spawns, sim->world.hard_mode ? 1.5f : 1.2f);
    } else if (tg_zone_bit(p->zone2, 7)) {
        spawn_rate = tg_mul_f32(spawn_rate, 0.2f);
        max_spawns = tg_mul_f32(max_spawns, 3.0f);
    } else if (tg_zone_bit(p->zone1, 4)) {
        return TG_UNPORTED(sim, 61567); /* ZoneJungle spawnRate */
    } else if (tg_zone_bit(p->zone1, 1) || tg_zone_bit(p->zone1, 6)) {
        spawn_rate = tg_mul_f64(spawn_rate, 0.65);
        max_spawns = tg_mul_f32(max_spawns, 1.3f);
    } else if (tg_zone_bit(p->zone1, 3)) {
        spawn_rate = tg_mul_f64(spawn_rate, 0.4);
        max_spawns = tg_mul_f32(max_spawns, 1.1f);
    }
    if (flag4) {
        spawn_rate = tg_mul_f32(spawn_rate, 0.8f);
        max_spawns = tg_mul_f32(max_spawns, 1.2f);
        if (sim->world.remix_world)
            return TG_UNPORTED(sim, 61597);
    }
    if (sim->world.remix_world && (tg_zone_bit(p->zone1, 1) || tg_zone_bit(p->zone1, 6))
        && (double)(p->position.y / 16.0f) < sim->world.world_surface)
        return TG_UNPORTED(sim, 61603);
    if (tg_zone_bit(p->zone1, 2) && (double)p->position.y > sim->world.rock_layer * 16.0 + (double)sh) {
        spawn_rate = tg_mul_f64(spawn_rate, 0.65);
        max_spawns = tg_mul_f32(max_spawns, 1.3f);
    }
    if (sim->world.wof_npc_index >= 0 && p->position.y > (float)(tg_underworld_layer(sim) * 16)) {
        max_spawns = tg_mul_f32(max_spawns, 0.3f);
        spawn_rate *= 3;
    }
    if ((double)p->nearby_active_npcs < (double)max_spawns * 0.2)
        spawn_rate = tg_mul_f32(spawn_rate, 0.6f);
    else if ((double)p->nearby_active_npcs < (double)max_spawns * 0.4)
        spawn_rate = tg_mul_f32(spawn_rate, 0.7f);
    else if ((double)p->nearby_active_npcs < (double)max_spawns * 0.6)
        spawn_rate = tg_mul_f32(spawn_rate, 0.8f);
    else if ((double)p->nearby_active_npcs < (double)max_spawns * 0.8)
        spawn_rate = tg_mul_f32(spawn_rate, 0.9f);
    if ((double)(p->position.y / 16.0f) > (sim->world.world_surface + sim->world.rock_layer) / 2.0
        || tg_zone_bit(p->zone1, 1) || tg_zone_bit(p->zone1, 6)) {
        if ((double)p->nearby_active_npcs < (double)max_spawns * 0.2)
            spawn_rate = tg_mul_f32(spawn_rate, 0.7f);
        else if ((double)p->nearby_active_npcs < (double)max_spawns * 0.4)
            spawn_rate = tg_mul_f32(spawn_rate, 0.9f);
    }
    if (sim->world.remix_world && (double)(p->position.y / 16.0f) < sim->world.world_surface
        && (tg_zone_bit(p->zone1, 1) || tg_zone_bit(p->zone1, 6)))
        return TG_UNPORTED(sim, 61635);
    if (p->invis) {
        spawn_rate = tg_mul_f32(spawn_rate, 1.2f);
        max_spawns = tg_mul_f32(max_spawns, 0.8f);
    }
    if (p->calmed) {
        spawn_rate = tg_mul_f32(spawn_rate, 1.65f);
        max_spawns = tg_mul_f32(max_spawns, 0.6f);
    }
    if (p->sunflower) {
        spawn_rate = tg_mul_f32(spawn_rate, 1.2f);
        max_spawns = tg_mul_f32(max_spawns, 0.8f);
    }
    if (p->angler_set_spawn_reduction) {
        spawn_rate = tg_mul_f32(spawn_rate, 1.3f);
        max_spawns = tg_mul_f32(max_spawns, 0.7f);
    }
    if (p->enemy_spawns) {
        spawn_rate = tg_mul_f64(spawn_rate, 0.5);
        max_spawns = tg_mul_f32(max_spawns, 2.0f);
    }
    /* Copper loadout: selected item is never 148/3117/5322 (NPC.cs:61666). */
    if (tg_zone_bit(p->zone1, 7)) {
        if (!tg_zone_bit(p->zone2, 0)) {
            spawn_rate = tg_mul_f64(spawn_rate, 0.75);
            max_spawns = tg_mul_f32(max_spawns, 1.5f);
        }
    } else if (tg_zone_bit(p->zone2, 0)) {
        spawn_rate = tg_mul_f64(spawn_rate, 1.3);
        max_spawns = tg_mul_f32(max_spawns, 0.7f);
    }
    if (tg_zone_bit(p->zone4, 7))
        p->town_npcs = 0.0f;
    if (tg_zone_bit(p->zone1, 7)
        && (double)(p->position.y / 16.0f) < sim->world.world_surface * 0.3499999940395355)
        spawn_rate = tg_mul_f64(spawn_rate, 0.5);
    /* isNearFairy: no fairy alive (checked above). */
    if ((double)spawn_rate < (double)sim->world.npc_default_spawn_rate * 0.1)
        spawn_rate = tg_mul_f64(sim->world.npc_default_spawn_rate, 0.1);
    if (max_spawns > sim->world.npc_default_max_spawns * 3)
        max_spawns = sim->world.npc_default_max_spawns * 3;
    if (sim->world.get_good_world) {
        spawn_rate = tg_mul_f32(spawn_rate, 0.8f);
        max_spawns = tg_mul_f32(max_spawns, 1.2f);
    }
    /* Oracle strip 0112 arena.spawns = 0 (spawn_npc.c, sim->arena_no_spawns):
     * the per-player loop's continue before the IsJourneyMode block. */
    if (sim->arena_no_spawns) {
        sim->world.npc_spawn_rate = spawn_rate;
        sim->world.npc_max_spawns = max_spawns;
        return TG_OK;
    }
    if ((sim->world.pumpkin_moon || sim->world.snow_moon)
        && (sim->world.remix_world || (double)p->position.y < sim->world.world_surface * 16.0))
        return TG_UNPORTED(sim, 61712);
    if (sim->world.dd2_event_ongoing && tg_zone_bit(p->zone4, 0)) {
        max_spawns = sim->world.npc_default_max_spawns;
        spawn_rate = sim->world.npc_default_spawn_rate;
    }
    if (flag6) {
        max_spawns = tr_f64_to_i32((double)sim->world.npc_default_max_spawns * (2.0 + 0.3 * (double)num4));
        spawn_rate = 20;
    }
    if (tg_zone_bit(p->zone1, 0) && !sim->world.npc_downed_boss3)
        spawn_rate = 10;
    if (!flag6
        && ((!sim->world.blood_moon && !sim->world.pumpkin_moon && !sim->world.snow_moon)
            || sim->world.day_time)
        && (!sim->world.eclipse || !sim->world.day_time) && !tg_zone_bit(p->zone1, 0)
        && !tg_zone_bit(p->zone1, 1) && !tg_zone_bit(p->zone1, 6) && !tg_zone_bit(p->zone1, 3)
        && !tg_zone_bit(p->zone4, 0)) {
        if (p->town_npcs == 1.0f || p->town_npcs == 2.0f || p->town_npcs >= 3.0f)
            return TG_UNPORTED(sim, 61769); /* townNPC spawnRate rand (61732 underworld) */
    }
    if (spawn_rate <= 0)
        return TG_UNPORTED(sim, 61826);
    sim->world.npc_spawn_rate = spawn_rate;
    sim->world.npc_max_spawns = max_spawns;

    if (p->active && !p->dead && p->nearby_active_npcs < (float)max_spawns
        && tr_rng_next_max(&sim->main_rand, spawn_rate, 61826u) == 0) {
        int32_t spawn_range_x, spawn_range_y, safe_range_x, safe_range_y;
        int32_t num12, num13, num14, num15, num16, num17, num18, num19;
        int32_t m;
        int32_t num = 0;
        int32_t num2 = 0;
        int32_t num3 = 0;
        int flag2 = 0, flag3 = 0, flag7 = 0, flag8 = 0, flag9 = 0, flag10 = 0, flag11 = 0;
        int flag13 = 0, flag15 = 0;
        int32_t sw = sim->world.npc_s_width;
        int32_t spawn_space_x = sim->world.npc_spawn_space_x;
        int32_t spawn_space_y = sim->world.npc_spawn_space_y;
        int too_windy, flag17, flag18, flag19, flag20, happy_windy;
        int32_t num49, num50;
        const tr_world_t *tw = w;

        if (p->scope)
            return TG_UNPORTED(sim, 61832);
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
        if (num12 >= num13 || num14 >= num15)
            return TG_OK;

        for (m = 0; m < 50; m++) {
            int32_t num20 = tr_rng_next_range(&sim->main_rand, num12, num13, 61872u);
            int32_t num21 = tr_rng_next_range(&sim->main_rand, num14, num15, 61873u);
            int32_t ttype = (int32_t)tg_sp_type(tw, num20, num21);
            if (tg_sp_nactive(tw, num20, num21) && tg_sp_solid(sim, ttype))
                continue;
            if (tr_wall_sets_main_wall_house((int32_t)tg_sp_wall(tw, num20, num21)))
                continue;
            if (!flag6 && (double)num21 < sim->world.world_surface * 0.3499999940395355
                && ((double)num20 < (double)sim->world.max_tiles_x * 0.45
                    || (double)num20 > (double)sim->world.max_tiles_x * 0.55 || sim->world.hard_mode)) {
                num3 = ttype;
                num = num20;
                num2 = num21;
                flag2 = 1;
                flag3 = 1;
            } else if (!flag6 && (double)num21 < sim->world.world_surface * 0.44999998807907104
                       && sim->world.hard_mode
                       && tr_rng_next_max(&sim->main_rand, 10, 61886u) == 0) {
                num3 = ttype;
                num = num20;
                num2 = num21;
                flag2 = 1;
                flag3 = 1;
            } else {
                int32_t n;
                for (n = num21; n < sim->world.max_tiles_y && n < num15; n++) {
                    int32_t nt = (int32_t)tg_sp_type(tw, num20, n);
                    if (tg_sp_nactive(tw, num20, n) && tg_sp_solid(sim, nt)) {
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
            if (tg_zone_bit(p->zone4, 7))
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
                            int32_t at = (int32_t)tg_sp_type(tw, ax, ay);
                            if (tg_sp_nactive(tw, ax, ay) && tg_sp_solid(sim, at)) {
                                flag2 = 0;
                                break;
                            }
                            if (tg_sp_lava(tw, ax, ay)) {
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
        (void)flag5;

        if (flag2) {
            int32_t pi;
            int32_t rx = num * 16;
            int32_t ry = num2 * 16;
            for (pi = 0; pi < sim->player_count; pi++) {
                const tg_player_t *op = &sim->players[pi];
                int32_t bx, by, bw, bh;
                if (!op->active)
                    continue;
                bx = tr_f32_to_i32(op->position.x + (float)(op->width / 2) - (float)(sw / 2)
                                   - (float)safe_range_x);
                by = tr_f32_to_i32(op->position.y + (float)(op->height / 2) - (float)(sh / 2)
                                   - (float)safe_range_y);
                bw = sw + safe_range_x * 2;
                bh = sh + safe_range_y * 2;
                if (tg_rect_intersects(rx, ry, 16, 16, bx, by, bw, bh))
                    flag2 = 0;
            }
        }
        if (flag2) {
            if (tg_zone_bit(p->zone1, 0)) {
                int32_t gt = (int32_t)tg_sp_type(tw, num, num2);
                if (!sim->world.tile_dungeon[gt] || tg_sp_wall(tw, num, num2 - 1) == 0)
                    flag2 = 0;
            }
            if (tg_sp_liquid(tw, num, num2 - 1) > 0 && tg_sp_liquid(tw, num, num2 - 2) > 0
                && !tg_sp_lava(tw, num, num2 - 1)) {
                uint8_t lt = tg_sp_liq_type(tw, num, num2 - 1);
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
                int32_t gt = (int32_t)tg_sp_type(tw, num, num2);
                int32_t ft = (int32_t)tg_sp_type(tw, num29, num30);
                if (gt == 367)
                    flag10 = 1;
                else if (gt == 368)
                    flag9 = 1;
                else if (ft == 367)
                    flag10 = 1;
                else if (ft == 368)
                    flag9 = 1;
                else {
                    int32_t num31 = tr_rng_next_range(&sim->main_rand, 20, 31, 62008u);
                    int32_t num32 = tr_rng_next_range(&sim->main_rand, 1, 4, 62009u);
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
                        int32_t num34 = tr_rng_next_range(&sim->main_rand, 1, 4, 62023u);
                        for (num35 = num2 - num31; num35 <= num2 + num31; num35 += num34) {
                            int32_t tt = (int32_t)tg_sp_type(tw, num33, num35);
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
                            int32_t tt = (int32_t)tg_sp_type(tw, num33, num35);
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
            if ((num3 == 477 || num3 == 492) && !sim->world.blood_moon && !sim->world.eclipse
                && sim->world.invasion_type <= 0 && !sim->world.pumpkin_moon
                && !sim->world.snow_moon && !sim->world.slime_rain
                && tr_rng_next_max(&sim->main_rand, 100, 62061u) < 10)
                flag2 = 0;
        }
        (void)flag9;
        (void)flag10;
        if (!flag2)
            return TG_OK;
        if (sim->world.remix_world)
            return TG_UNPORTED(sim, 62068);

        flag17 = (double)num2 <= sim->world.rock_layer;
        flag18 = (double)num2 > sim->world.rock_layer && num2 < tg_underworld_layer(sim);
        if (sim->world.dont_starve_world)
            flag18 = num2 < tg_underworld_layer(sim);
        if (flag18 && !tg_zone_bit(p->zone1, 0) && !flag6) {
            if (tr_rng_next_max(&sim->main_rand, 3, 62080u) == 0) {
                int32_t num39 = tr_rng_next_range(&sim->main_rand, 5, 15, 62081u);
                int32_t x, y;
                if (num - num39 >= 0 && num + num39 < sim->world.max_tiles_x) {
                    for (x = num - num39; x < num + num39; x++)
                        for (y = num2 - num39; y < num2 + num39; y++)
                            if (tg_sp_wall(tw, x, y) == 62)
                                flag11 = 1;
                }
            } else {
                int32_t num42 = tr_f32_to_i32(p->position.x / 16.0f);
                int32_t num43 = tr_f32_to_i32(p->position.y / 16.0f);
                if (tg_sp_wall(tw, num42, num43) == 62)
                    flag11 = 1;
            }
        }
        if ((double)num2 < sim->world.rock_layer && num2 > 200 && !tg_zone_bit(p->zone1, 0) && !flag6) {
            if (tr_rng_next_max(&sim->main_rand, 3, 62101u) == 0) {
                int32_t num44 = tr_rng_next_range(&sim->main_rand, 5, 15, 62103u);
                int32_t x, y;
                if (num - num44 >= 0 && num + num44 < sim->world.max_tiles_x) {
                    for (x = num - num44; x < num + num44; x++)
                        for (y = num2 - num44; y < num2 + num44; y++)
                            if (tr_wall_sets_allows_underground_desert_enemies_to_spawn(
                                    (int32_t)tg_sp_wall(tw, x, y)))
                                flag13 = 1;
                }
            } else {
                int32_t num47 = tr_f32_to_i32(p->position.x / 16.0f);
                int32_t num48 = tr_f32_to_i32(p->position.y / 16.0f);
                if (tr_wall_sets_allows_underground_desert_enemies_to_spawn(
                        (int32_t)tg_sp_wall(tw, num47, num48)))
                    flag13 = 1;
            }
        }
        num49 = (int32_t)tg_sp_type(tw, num, num2);
        num50 = (int32_t)tg_sp_wall(tw, num, num2 - 1);
        if (tg_sp_wall(tw, num, num2 - 2) == 244 || tg_sp_wall(tw, num, num2) == 244)
            num50 = 244;
        flag20 = (double)num2 <= sim->world.world_surface;
        too_windy = fabsf(sim->world.wind_speed_target) >= 0.4f;
        /* NPC.cs:62127-62132. */
        flag19 = ((float)(num8 - num) * sim->world.wind_speed_target) > 0.0f;
        happy_windy = sim->world.should_use_windy_day_music ? 1 : 0;
        num49 = tg_proper_ground_type(sim, tw, num49, num, num2);
        return tg_select_and_spawn(sim, p, num, num2, num3, num49, num50, num8, num9, flag3, flag6,
                                   flag7, flag11, flag13, flag15, too_windy, flag17, flag20, flag19,
                                   happy_windy);
    }
    return TG_OK;
}

/* tr_tick_phase_spawn_npc (NPC.SpawnNPC NPC.cs:61360). */
TG_HD static TG_FN int tg_world_phase_spawn(tg_sim_t *sim)
{
    int32_t i;
    int32_t num4 = 0;
    int rc;
    if (sim->world.npc_no_spawn_cycle) {
        sim->world.npc_no_spawn_cycle = 0;
        return TG_OK;
    }
    for (i = 0; i < sim->player_count; i++)
        if (sim->players[i].active)
            num4++;
    /* num5 sums npcSlots of pillar/event types (unused on this prefix);
     * those types never live in the arena. */
    for (i = 0; i < sim->player_count; i++) {
        rc = tg_spawn_one_player(sim, i, num4);
        if (rc)
            return rc;
    }
    return TG_OK;
}

#endif
