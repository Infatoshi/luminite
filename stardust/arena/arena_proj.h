/* arena_proj.h: the slim side of the lifted projectile code
 * (gen_device.py SIM_LIFT projectile_update.c, ai_style_010.c,
 * ai_style_161.c, projectile_new.c). Included by arena_player_gen.inc after
 * the prototypes, before the bodies.
 *
 * The real port writes a culled Dust.NewDust's later field writes to the
 * dummy Main.dust[6000], and gores and long trails to the checkpoint tree.
 * The slim keeps none of those (presentation; the dust pool is
 * arena_dust.h), so the writes are no-ops here. Gores and trails past the
 * inline arrays fail closed: no arena projectile reaches them. */
#ifndef TG_ARENA_PROJ_H
#define TG_ARENA_PROJ_H

/* combat.c / item_new.c / npc_new.c / mount.c entry points on the slim
 * (arena_combat.h, arena_dust.h, arena_world_spawn.h). */
TG_HD static inline int tr_npc_combat_projectile_damage_npcs(tg_sim_t *sim, tg_projectile_t *proj)
{
    return tg_c_projectile_damage_npcs(sim, proj);
}
/* dust.position = (dust.position + Center) / 2f (combat.c). */
TG_HD static inline int tr_npc_dust_mid_center(tg_sim_t *sim, int32_t slot, float cx, float cy)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    if (d) {
        d->px = (d->px + cx) / 2.0f;
        d->py = (d->py + cy) / 2.0f;
    }
    return TG_OK;
}
TG_HD static inline int tr_npc_dust_set_i32(tg_sim_t *sim, int32_t slot, const char *name, int32_t v)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    if (!d)
        return TG_OK;
    if (!tg_strcmp(name, "alpha"))
        d->alpha = (int16_t)v;
    else
        return TG_UNPORTED(sim, 168);
    return TG_OK;
}
/* Gore.NewGore: the slim keeps the count (arena_combat.h tg_gore_new); a
 * gore's slot, velocity and scale are presentation. */
TG_HD static inline int tr_npc_gore_new(tg_sim_t *sim, float x, float y, float vx, float vy,
                                        int32_t type, float scale, int32_t *out_slot)
{
    (void)vx; (void)vy; (void)scale;
    if (out_slot)
        *out_slot = 600;
    return tg_gore_new(sim, x, y, type);
}
TG_HD static inline int tr_npc_new(tg_sim_t *sim, int32_t x, int32_t y, int32_t type, int32_t start,
                                   float ai0, float ai1, float ai2, float ai3, int32_t target,
                                   int32_t *out_slot)
{
    return tg_npc_new(sim, x, y, type, start, ai0, ai1, ai2, ai3, target, out_slot);
}
TG_HD static inline int tr_item_new_item(tg_sim_t *sim, int32_t x, int32_t y, int32_t width, int32_t height,
                                         int32_t type, int32_t stack, int32_t pfix, int32_t *out_slot)
{
    return tg_item_new_item(sim, x, y, width, height, type, stack, pfix, out_slot);
}
/* Mount.PlayerOffset (mount.c): the arena player never mounts. */
TG_HD static inline int32_t tr_mount_player_offset(const tg_player_t *p)
{
    (void)p;
    return 0;
}
/* Mount.PlayerOffsetHitbox (mount.c): the arena player never mounts. */
TG_HD static inline int32_t tr_mount_player_offset_hitbox(const tg_player_t *p)
{
    (void)p;
    return 0;
}

/* tick_worldgen.c tr_tick_wg_copy_players (Collision.EmptyTile's player
 * loop) from the env's tick. */
TG_HD static inline int32_t tg_wg_copy_players(const tg_wg_t *wg, tr_cq_entity_t *dst, int32_t cap)
{
    const tg_player_t *p = &wg->tick->players[0];
    if (cap <= 0 || wg->tick->player_count <= 0)
        return 0;
    dst[0].active = p->active ? 1 : 0;
    dst[0].dead = p->dead ? 1 : 0;
    dst[0].ghost = p->ghost ? 1 : 0;
    dst[0].x = tr_f32_to_i32(p->position.x);
    dst[0].y = tr_f32_to_i32(p->position.y);
    dst[0].width = p->width;
    dst[0].height = p->height;
    return 1;
}

/* tick_worldgen.c tr_tick_place_tile_result: WorldGen.PlaceTile on the
 * env's tiles. The worldgen sim is bound per call the way
 * tr_tick_wg_attach / sync_rng_in bind tick_worldgen.c's s_wg (no liquid
 * queue: a path that adds water fails closed), and the streams and
 * WorldGen statics go back as sync_rng_out / detach write them. */
TG_HD static inline void tg_wg_bind(tg_sim_t *sim, tg_wg_t *wg)
{
    const tg_world_t *g = &sim->world;
    memset(wg, 0, sizeof(*wg));
    wg->world = &sim->tiles.world;
    wg->identity.max_tiles_x = g->max_tiles_x;
    wg->identity.max_tiles_y = g->max_tiles_y;
    wg->identity.dedicated_server = true;
    wg->identity.remix = g->remix_world ? true : false;
    wg->identity.drunk = g->drunk_world ? true : false;
    wg->identity.dont_starve = g->dont_starve_world ? true : false;
    wg->identity.tenth_anniversary = g->tenth_anniversary_world ? true : false;
    wg->identity.not_the_bees = g->not_the_bees_world ? true : false;
    wg->identity.for_the_worthy = g->get_good_world ? true : false;
    wg->identity.zenith = g->zenith_world ? true : false;
    wg->gen = g->world_gen_gen ? true : false;
    wg->no_tile_actions = g->world_gen_no_tile_actions ? true : false;
    wg->generating_world = g->world_gen_generating_world ? true : false;
    wg->skip_framing_during_gen = g->world_gen_skip_framing_during_gen ? true : false;
    wg->destroy_object = g->world_gen_destroy_object ? true : false;
    wg->merge_up = g->world_gen_merge_up ? true : false;
    wg->merge_down = g->world_gen_merge_down ? true : false;
    wg->merge_left = g->world_gen_merge_left ? true : false;
    wg->merge_right = g->world_gen_merge_right ? true : false;
    wg->crimson = g->world_gen_crimson ? true : false;
    wg->main_halloween = g->halloween ? true : false;
    wg->main_hard_mode = g->hard_mode ? true : false;
    wg->main_world_surface = g->world_surface;
    wg->main_rock_layer = g->rock_layer;
    wg->tile_solid = g->tile_solid;
    wg->tile_solid_len = 699;
    wg->tile_solid_top = g->tile_solid_top;
    wg->tile_solid_top_len = 699;
    wg->gen_rand = sim->gen_rand;
    wg->main_rand = sim->main_rand;
    wg->tick = sim;
}

TG_HD static inline void tg_wg_unbind(tg_sim_t *sim, const tg_wg_t *wg)
{
    tg_world_t *g = &sim->world;
    sim->gen_rand = wg->gen_rand;
    sim->main_rand = wg->main_rand;
    g->world_gen_destroy_object = wg->destroy_object ? 1u : 0u;
    g->world_gen_no_tile_actions = wg->no_tile_actions ? 1u : 0u;
    g->world_gen_merge_up = wg->merge_up ? 1u : 0u;
    g->world_gen_merge_down = wg->merge_down ? 1u : 0u;
    g->world_gen_merge_left = wg->merge_left ? 1u : 0u;
    g->world_gen_merge_right = wg->merge_right ? 1u : 0u;
}

TG_HD static TG_FN int tr_tick_place_tile_result(tg_sim_t *sim, int32_t i, int32_t j, int32_t type, int mute,
                                           int forced, int32_t plr, int32_t style, int *placed)
{
    tg_wg_t wg;
    int rc;
    if (placed)
        *placed = 0;
    tg_wg_bind(sim, &wg);
    /* tick_worldgen.c 4022-4024. */
    wg.place_player_direction = (plr >= 0 && plr < 1) ? sim->players[plr].direction : 0;
    rc = tgl_wg::tr_worldgen_place_tile(&wg, i, j, type, mute ? true : false, forced ? true : false, plr,
                                        style);
    tg_wg_unbind(sim, &wg);
    if (sim->err)
        return sim->err; /* a lifted tick callee failed closed */
    if (rc < 0)
        return TG_UNPORTED(sim, rc == TR_WG_ERR_UNIMPLEMENTED ? 42916u : 42917u); /* WorldGen.PlaceTile */
    if (placed)
        *placed = rc ? 1 : 0;
    return TG_OK;
}


/* tick_worldgen.c tr_worldgen_tile_dust: the per-tile KillTile dust on the
 * tick, with the streams carried across like the real wrapper. */
TG_HD static int tr_worldgen_tile_dust(tg_wg_t *wg, int32_t x, int32_t y, int32_t type, int32_t frame_x,
                                       int32_t frame_y, int32_t liquid)
{
    tg_sim_t *sim = wg->tick;
    int rc;
    sim->gen_rand = wg->gen_rand;
    sim->main_rand = wg->main_rand;
    rc = tr_world_make_tile_dust(sim, x, y, type, frame_x, frame_y, liquid);
    wg->gen_rand = sim->gen_rand;
    wg->main_rand = sim->main_rand;
    if (rc == TG_OK)
        return 0;
    return TR_WG_ERR_UNIMPLEMENTED;
}

/* tick_worldgen.c kill_tile_fail_ex(effect_only = 1): WorldGen.KillTile
 * (fail: true, effectOnly: true), WorldGen.cs 46387-46407, on the env's
 * tiles. */
TG_HD static int tg_kill_tile_effect_only(tg_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->tiles.world;
    tg_wg_t wg;
    int32_t type;
    int rc;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height
        || !(tg_rd_state(w, tr_tile_id(w, x, y)).bits & TR_STATE_ACTIVE))
        return TG_OK;
    tg_wg_bind(sim, &wg);
    if (y >= 1) {
        int32_t br = 0;
        rc = tgl_p15::tr_worldgen_check_tile_breakability(&wg, x, y, &br);
        if (rc < 0) {
            tg_wg_unbind(sim, &wg);
            return sim->err ? sim->err : TG_UNPORTED(sim, 46224u);
        }
        if (br == 2) {
            tg_wg_unbind(sim, &wg);
            return TG_OK;
        }
    }
    type = (int32_t)tg_rd_tile_type(w, tr_tile_id(w, x, y));
    if (type == 334 || type == 128 || type == 269 || type == 470 || type == 475 || type == 31
        || type == 395 || type == 471 || type == 520) {
        /* weapon rack, mannequins, orbs, held-item frames, food platter: not
         * ported */
        tg_wg_unbind(sim, &wg);
        return TG_UNPORTED(sim, 46248u);
    }
    rc = tgl_p15::tr_worldgen_kill_tile_dust_rolls(&wg, x, y, 1);
    tg_wg_unbind(sim, &wg);
    if (sim->err)
        return sim->err;
    if (rc < 0)
        return TG_UNPORTED(sim, 46380u);
    return TG_OK;
}

/* tick_worldgen.c tr_tick_kill_tile_effect_only (the Eater of Worlds'
 * digging, ai_style_006.c): tg_kill_tile_effect_only. */
TG_HD static int tr_tick_kill_tile_effect_only(tg_sim_t *sim, int32_t x, int32_t y)
{
    return tg_kill_tile_effect_only(sim, x, y);
}

/* tick_worldgen.c tr_tick_slope_tile (WorldGen.SlopeTile, WorldGen.cs
 * 59808-59833, default slope 0) on the env's tiles. */
TG_HD static int tr_tick_slope_tile(tg_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = &sim->tiles.world;
    tg_wg_t wg;
    int can, rc, k;
    size_t id;
    int32_t rx, ry;
    tg_wg_bind(sim, &wg);
    can = tgl_wg::tr_worldgen_can_pound_tile(&wg, i, j);
    tg_wg_unbind(sim, &wg);
    if (can < 0)
        return sim->err ? sim->err : TG_UNPORTED(sim, 59808u);
    if (!can)
        return TG_OK;
    if (i < 0 || j < 0 || i >= w->width || j >= w->height)
        return TG_UNPORTED(sim, 59809u);
    id = tr_tile_id(w, i, j);
    tg_wr_state(w, id).bits &= ~TR_STATE_HALF_BLOCK;
    tg_wr_state(w, id).bits &= ~TR_STATE_SLOPE_MASK;
    if (!sim->world.world_gen_gen) {
        rc = tg_kill_tile_effect_only(sim, i, j);
        if (rc != TG_OK)
            return rc;
    }
    tg_wg_bind(sim, &wg);
    rc = tgl_wg::tr_worldgen_square_tile_frame(&wg, i, j, 1);
    tg_wg_unbind(sim, &wg);
    if (sim->err)
        return sim->err;
    if (rc != TR_WG_OK)
        return TG_UNPORTED(sim, 59820u);
    rx = i * 16;
    ry = j * 16;
    for (k = 0; k < sim->player_count && k < 1; k++) {
        tg_player_t *pl = &sim->players[k];
        int32_t px, py;
        if (!pl->active || pl->dead)
            continue;
        px = tr_f32_to_i32(pl->position.x);
        py = tr_f32_to_i32(pl->position.y);
        if (px >= rx + 16 || rx >= px + pl->width || py >= ry + 16 || ry >= py + pl->height)
            continue;
        pl->gfx_off_y += pl->position.y + (float)pl->height - (float)ry;
        pl->position.y = (float)ry - (float)pl->height;
    }
    return TG_OK;
}

/* Projectile.Update / Kill: Main.dust[6000] and the checkpoint tree. */
namespace tgl_projectile_update {
/* The checkpoint gore object's sticky flag (a slim gore has none). */
TG_HD static inline int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    (void)obj;
    (void)name;
    (void)v;
    return 0;
}
TG_HD static inline tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    (void)sec;
    (void)name;
    return NULL;
}
TG_HD static inline tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    (void)obj;
    (void)name;
    return NULL;
}

TG_HD static inline int dust_sentinel_mul_scale(tg_sim_t *sim, float s)
{
    (void)sim; (void)s;
    return TG_OK;
}
TG_HD static inline int dust_sentinel_mul_vel(tg_sim_t *sim, float sx, float sy, int no_gravity)
{
    (void)sim; (void)sx; (void)sy; (void)no_gravity;
    return TG_OK;
}
TG_HD static inline int dust_sentinel_set_vel(tg_sim_t *sim, float x, float y)
{
    (void)sim; (void)x; (void)y;
    return TG_OK;
}
TG_HD static inline int dust_sentinel_add_vel(tg_sim_t *sim, float dx, float dy)
{
    (void)sim; (void)dx; (void)dy;
    return TG_OK;
}
TG_HD static inline int dust_sentinel_no_gravity(tg_sim_t *sim)
{
    (void)sim;
    return TG_OK;
}
TG_HD static inline int dust_dummy_perfect(tg_sim_t *sim, tr_tick_vec2_t pos, tr_tick_vec2_t vel)
{
    (void)sim; (void)pos; (void)vel;
    return TG_OK;
}
TG_HD static inline int tr_projectile_dust_dummy_no_gravity(tg_sim_t *sim)
{
    (void)sim;
    return TG_OK;
}
TG_HD static inline int dust_dummy_scale_velocity(tg_sim_t *sim, float scale)
{
    (void)sim; (void)scale;
    return TG_OK;
}
/* projectile_update.c splash_dummy_writes (Projectile.cs 13149-13211 /
 * 13221-13285): ten Dust.NewDust on the slim pool and their field writes
 * (the culled ones land on the dummy and are dropped). */
TG_HD static TG_FN int splash_dummy_writes(tg_sim_t *sim, tg_projectile_t *proj, int lava, int honey,
                                     uint32_t site)
{
    float px = proj->position.x - 6.0f;
    float py = proj->position.y + (float)(proj->height / 2) - 8.0f;
    int32_t dtype;
    int n, rc;
    float dy;
    if (lava) {
        dtype = 35;
        dy = 1.5f;
    } else if (honey) {
        dtype = 152;
        dy = 1.0f;
    } else {
        switch (sim->world.water_style) { /* Dust.dustWater Dust.cs 375-404 */
        case 2: dtype = 98; break;
        case 3: dtype = 99; break;
        case 4: dtype = 100; break;
        case 5: dtype = 101; break;
        case 6: dtype = 102; break;
        case 7: dtype = 103; break;
        case 8: dtype = 104; break;
        case 9: dtype = 105; break;
        case 10: dtype = 123; break;
        case 12: dtype = 288; break;
        default: dtype = 33; break;
        }
        dy = 4.0f;
        if (site == 13263u)
            py = proj->position.y + (float)(proj->height / 2);
    }
    for (n = 0; n < 10; n++) {
        int32_t idx = TG_DUST_DUMMY;
        tg_dust_t *d;
        rc = tr_npc_dust_new(sim, px, py, proj->width + 12, 24, dtype, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &idx);
        if (rc != TG_OK)
            return rc;
        d = tg_dust_at(sim, idx);
        if (!d)
            continue;
        d->vy -= dy;
        d->vx *= 2.5f;
        d->scale = 1.3f;
        d->alpha = 100;
        d->no_gravity = 1;
    }
    return TG_OK;
}
/* Gore.NewGore from a projectile Kill (Projectile.cs 56772). */
TG_HD static inline int gore_new(tg_sim_t *sim, float x, float y, float vx, float vy, int32_t type,
                                 float scale, int32_t *out_slot)
{
    (void)x; (void)y; (void)vx; (void)vy; (void)type; (void)scale;
    *out_slot = 600;
    return TG_UNPORTED(sim, 56772);
}
TG_HD static inline tr_ck_value_t *gore_slot_obj(tg_sim_t *sim, int32_t slot)
{
    (void)sim; (void)slot;
    return NULL;
}
TG_HD static inline void gore_add_vel(tr_ck_value_t *obj, float dx, float dy)
{
    (void)obj; (void)dx; (void)dy;
}
TG_HD static inline void gore_mul_vel(tr_ck_value_t *obj, float s)
{
    (void)obj; (void)s;
}
TG_HD static inline void gore_mul_scale(tr_ck_value_t *obj, float s)
{
    (void)obj; (void)s;
}
/* ProjectileID.Sets.TrailCacheLength past the inline oldPos arrays. */
TG_HD static inline int shift_extra_trail(tg_sim_t *sim, int32_t slot, tr_tick_vec2_t pos9, float rot9,
                                          int32_t dir9)
{
    (void)slot; (void)pos9; (void)rot9; (void)dir9;
    return TG_UNPORTED(sim, 1248);
}
TG_HD static inline int shift_extra_proj_trail(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 1337);
}
TG_HD static inline int link_extra_proj_trail_from_sim(tg_sim_t *sim, int32_t slot,
                                                       const tg_projectile_t *proj)
{
    (void)slot; (void)proj;
    return TG_UNPORTED(sim, 1377);
}
TG_HD static inline int add_extra_proj_trail_pos(tg_sim_t *sim, int32_t slot, float dx, float dy)
{
    (void)slot; (void)dx; (void)dy;
    return TG_UNPORTED(sim, 1425);
}

/* Projectile.VanillaAI (projectile_update.c vanilla_ai) for the lifted
 * styles; any other aiStyle fails closed at the real dispatch's site. */
TG_HD static TG_FN int vanilla_ai(tg_sim_t *sim, tg_projectile_t *proj)
{
    if (proj->ai_style == 10)
        return tr_projectile_ai_style_010(sim, proj);
    if (proj->ai_style == 161)
        return tr_projectile_ai_style_161(sim, proj);
    return TG_UNPORTED(sim, 16716);
}
}

/* AI_010's culled-dust writes. */
namespace tgl_ai_style_010 {
TG_HD static inline int dust_sentinel_mul_vel(tg_sim_t *sim, float sx, float sy, int no_gravity)
{
    (void)sim; (void)sx; (void)sy; (void)no_gravity;
    return TG_OK;
}
TG_HD static inline int dust_sentinel_sub_vel(tg_sim_t *sim, float dx, float dy, int no_gravity)
{
    (void)sim; (void)dx; (void)dy; (void)no_gravity;
    return TG_OK;
}
}

/* NewProjectile: trails past the inline arrays live on the checkpoint
 * tree; the slim keeps the inline ones only. */
namespace tgl_projectile_new {
TG_HD static inline int apply_trail_cache_length(tg_sim_t *sim, int32_t slot, int32_t type)
{
    (void)sim; (void)slot; (void)type;
    return TG_OK;
}
}

/* time_events.c world_field (Main.UpdateTime_StartDay's
 * Main.anglerWhoFinishedToday clear): a checkpoint-tree field, none in the
 * slim; the count lives in sim->world.angler_who_finished_today. */
namespace tgl_start_day {
TG_HD static inline tr_ck_value_t *world_field(tg_sim_t *sim, const char *name)
{
    (void)sim;
    (void)name;
    return NULL;
}
}

#endif
