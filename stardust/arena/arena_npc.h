/* arena_npc.h: one NPC slot update (tr_tick_phase_run(sim, "npc", slot):
 * NPC.UpdateNPC, AI_001_Slimes, tile collision, despawn) on the arena
 * scenario's paths. Owner: NPC lane.
 *
 * Ported from hellstone/src/npc/npc_update.c (tr_tick_phase_npc,
 * update_inner, update_gravity, gfx_off, tr_npc_target_closest),
 * ai_style_001.c, buffs.c (flags reset / set flags / clear expired /
 * DOTs / VFX), npc_shell.c (blood moon, idle sounds, extra value dust,
 * switch tiles), npc_collision.c (tr_npc_update_collision and its
 * helpers), find_frame.c (type 1 FindFrame) and despawn.c
 * (tr_npc_check_active). The arena only runs NPC type 1 with aiStyle 1,
 * so tg_phase_npc fails closed on any other type and type-specific
 * branches for other types are dropped; every other unported branch that
 * a type 1 slime could reach returns TG_UNPORTED(sim, <NPC.cs line>).
 * Comments keep the oracle lines of the C original. */
#ifndef TG_ARENA_NPC_H
#define TG_ARENA_NPC_H

#include "arena_dev.h"

/* ---- npc_update.c helpers ---- */

TG_HD static inline int tg_npc_vec2_nonzero(tr_tick_vec2_t v)
{
    return v.x != 0.0f || v.y != 0.0f;
}

TG_HD static inline int tg_npc_rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                                               int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

/* tr_npc_target_closest. NPC.TargetClosest. NPC.cs 59018-59116. The arena
 * has one player (slot 0); a target past it fails closed. */
TG_HD static TG_FN int tg_npc_target_closest(tg_sim_t *sim, tg_npc_t *npc, int face_target)
{
    float distance = 0.0f;
    int t = 0;
    int32_t j;
    int32_t n;
    n = sim->player_count;
    for (j = 0; j < n && j < 255; j++) {
        tg_player_t *pl = &sim->players[j];
        float num;
        float cx;
        float cy;
        if (!pl->active || pl->dead || pl->ghost)
            continue;
        cx = pl->position.x + (float)(pl->width / 2);
        cy = pl->position.y + (float)(pl->height / 2);
        num = fabsf(cx - npc->position.x + (float)(npc->width / 2))
            + fabsf(cy - npc->position.y + (float)(npc->height / 2));
        num -= (float)pl->aggro;
        if (npc->type >= 0 && npc->type < 688 && pl->npc_type_no_aggro[npc->type]
            && npc->direction != 0)
            num += 1000.0f;
        if (!t || num < distance) {
            t = 1;
            distance = num;
            npc->target = j;
        }
        if (pl->tank_pet >= 0 && !(npc->type >= 0 && npc->type < 688
                                   && pl->npc_type_no_aggro[npc->type])) {
            /* TryTrackingTarget tankPet. NPC.cs 59061-59066. */
            return TG_UNPORTED(sim, 59061);
        }
    }
    if (npc->target < 0 || npc->target >= 255)
        npc->target = 0;
    {
        tg_player_t *pl;
        int32_t ti = npc->target;
        int face = face_target;
        if (ti >= sim->player_count || ti >= 1)
            return TG_UNPORTED(sim, 59084); /* target past the arena's one player */
        pl = &sim->players[ti];
        npc->target_rect.x = tr_f32_to_i32(pl->position.x);
        npc->target_rect.y = tr_f32_to_i32(pl->position.y);
        npc->target_rect.w = pl->width;
        npc->target_rect.h = pl->height;
        if (pl->dead)
            face = 0;
        if (npc->type >= 0 && npc->type < 688 && pl->npc_type_no_aggro[npc->type]
            && npc->direction != 0)
            face = 0;
        if (face) {
            int flag = npc->old_target >= 0 && npc->old_target <= 254;
            int num = (pl->item_animation == 0 && pl->aggro < 0) ? 1 : 0;
            int flag2 = npc->boss ? 0 : 1;
            if (!(num && flag && flag2)) {
                npc->direction = 1;
                if ((float)(npc->target_rect.x + npc->target_rect.w / 2)
                    < npc->position.x + (float)(npc->width / 2))
                    npc->direction = -1;
                npc->direction_y = 1;
                if ((float)(npc->target_rect.y + npc->target_rect.h / 2)
                    < npc->position.y + (float)(npc->height / 2))
                    npc->direction_y = -1;
            }
        }
    }
    if (npc->confused)
        npc->direction *= -1;
    if ((npc->direction != npc->old_direction || npc->direction_y != npc->old_direction_y
         || npc->target != npc->old_target)
        && !npc->collide_x && !npc->collide_y)
        npc->net_update = 1;
    return TG_OK;
}

/* update_gravity. UpdateNPC_UpdateGravity. NPC.cs 74121-74195. The
 * type-specific gravity overrides (541, 258, 425, ...) are not type 1. */
TG_HD static TG_FN void tg_npc_update_gravity(tg_sim_t *sim, tg_npc_t *npc, float *gravity,
                                        float *max_fall)
{
    float num;
    float num2;
    *max_fall = 10.0f;
    *gravity = 0.3f;
    npc->vanilla_max_fall_speed = 10.0f;
    npc->vanilla_gravity = 0.3f;
    if (!npc->gravity_ignores_space) {
        num = (float)sim->world.max_tiles_x / 4200.0f;
        num *= num;
        num2 = (float)((double)(npc->position.y / 16.0f - (60.0f + 10.0f * num))
                       / (sim->world.world_surface / 6.0));
        if ((double)num2 < 0.25)
            num2 = 0.25f;
        if (num2 > 1.0f)
            num2 = 1.0f;
        *gravity *= num2;
        npc->vanilla_gravity = *gravity;
    }
    if (npc->gravity_ignores_liquid)
        return;
    if (npc->wet) {
        if (npc->shimmer_wet) {
            *gravity = 0.15f;
            *max_fall = 5.5f;
        } else if (npc->honey_wet) {
            *gravity = 0.1f;
            *max_fall = 4.0f;
        } else {
            *gravity = 0.2f;
            *max_fall = 7.0f;
        }
        npc->vanilla_gravity = *gravity;
        npc->vanilla_max_fall_speed = *max_fall;
    }
}

TG_HD static TG_FN void tg_npc_gfx_off(tg_npc_t *npc)
{
    float num6 = 1.0f + fabsf(npc->velocity.x) / 3.0f;
    if (npc->gfx_off_y > 0.0f) {
        npc->gfx_off_y -= num6 * npc->step_speed;
        if (npc->gfx_off_y < 0.0f)
            npc->gfx_off_y = 0.0f;
    } else if (npc->gfx_off_y < 0.0f) {
        npc->gfx_off_y += num6 * npc->step_speed;
        if (npc->gfx_off_y > 0.0f)
            npc->gfx_off_y = 0.0f;
    }
    if (npc->gfx_off_y > 16.0f)
        npc->gfx_off_y = 16.0f;
    if (npc->gfx_off_y < -16.0f)
        npc->gfx_off_y = -16.0f;
}

/* ---- buffs.c ---- */

/* tr_npc_buff_flags_reset. UpdateNPC_BuffFlagsReset NPC.cs 75119-75151.
 * Only the flags the slim NPC keeps; tg_npc_buff_set_flags fails closed
 * on any live buff, so every flag is clear on this path. */
TG_HD static TG_FN void tg_npc_buff_flags_reset(tg_npc_t *npc)
{
    npc->life_regen = 0;
    npc->soul_drain = 0;
    npc->on_fire = 0;
    npc->confused = 0;
    npc->dryad_ward = 0;
    npc->shimmering = 0;
    npc->life_regen_expected_loss_per_second = -1;
}

/* tr_npc_buff_set_flags. UpdateNPC_BuffSetFlags NPC.cs 75016-75116. */
TG_HD static TG_FN int tg_npc_buff_set_flags(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t i;
    for (i = 0; i < 20; i++) {
        if (npc->buff_type[i] <= 0 || npc->buff_time[i] <= 0)
            continue;
        return TG_UNPORTED(sim, 75016); /* NPC buffs are not in the arena */
    }
    return TG_OK;
}

/* tr_npc_buff_clear_expired. UpdateNPC_BuffClearExpiredBuffs NPC.cs 74967-74978. */
TG_HD static TG_FN int tg_npc_buff_clear_expired(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t i;
    if (sim->world.net_mode == 1)
        return TG_OK;
    for (i = 0; i < 20; i++) {
        if (npc->buff_type[i] > 0 && npc->buff_time[i] <= 0)
            return TG_UNPORTED(sim, 74970); /* DelBuff */
    }
    return TG_OK;
}

/* tr_npc_buff_apply_dots. UpdateNPC_BuffApplyDOTs NPC.cs 74680-74965.
 * Every DOT flag is clear (set flags fails closed), so only the regen
 * bookkeeping runs. */
TG_HD static TG_FN int tg_npc_buff_apply_dots(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t num;
    if (npc->dont_take_damage)
        return TG_OK;
    num = npc->life_regen_expected_loss_per_second;
    if (npc->soul_drain)
        return TG_UNPORTED(sim, 74893);
    if (npc->life_regen <= -240 && num < 2)
        num = 2;
    npc->life_regen_count += npc->life_regen;
    while (npc->life_regen_count >= 120) {
        npc->life_regen_count -= 120;
        if (!npc->immortal) {
            if (npc->life < npc->life_max)
                npc->life++;
            if (npc->life > npc->life_max)
                npc->life = npc->life_max;
        }
    }
    if (num > 0) {
        if (npc->life_regen_count <= -120 * num)
            return TG_UNPORTED(sim, 74922); /* dot_apply_loss */
        return TG_OK;
    }
    if (npc->life_regen_count <= -120)
        return TG_UNPORTED(sim, 74946); /* dot_apply_loss */
    return TG_OK;
}

/* tr_npc_buff_apply_vfx. UpdateNPC_BuffApplyVFX NPC.cs 74322-74618. No
 * buff flag is set, so no dust RNG runs. */
TG_HD static TG_FN int tg_npc_buff_apply_vfx(tg_sim_t *sim, tg_npc_t *npc)
{
    if (!npc->can_display_buffs)
        return TG_OK;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    npc->net_shimmer = 0;
    if (npc->shimmering) {
        return TG_UNPORTED(sim, 74597);
    } else if (npc->shimmer_transparency > 0.0f) {
        return TG_UNPORTED(sim, 74605);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TG_OK;
}

/* ---- npc_collision.c ---- */

TG_HD static TG_FN int tg_npc_tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state) return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return 0;
    return 1;
}

TG_HD static TG_FN int tg_npc_tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tg_npc_tile_in(w, x, y)) return 0;
    bits = tg_rd_state(w, tr_tile_id(w, x, y)).bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

TG_HD static TG_FN uint8_t tg_npc_tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tg_npc_tile_in(w, x, y)) return 0;
    bits = tg_rd_state(w, tr_tile_id(w, x, y)).bits;
    return (uint8_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

TG_HD static TG_FN int tg_npc_tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tg_npc_tile_in(w, x, y)) return 0;
    return (tg_rd_state(w, tr_tile_id(w, x, y)).bits & TR_STATE_HALF_BLOCK) != 0;
}

TG_HD static TG_FN uint16_t tg_npc_tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tg_npc_tile_in(w, x, y)) return 0;
    return tg_rd_tile_type(w, tr_tile_id(w, x, y));
}

TG_HD static TG_FN int32_t tg_npc_clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

TG_HD static TG_FN void tg_npc_fill_ctx(tg_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = (tr_world_t *)&sim->tiles.world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

/* dust_on_screen (npc_collision.c). Dust.NewDust screen cull. */
TG_HD static TG_FN int tg_npc_dust_on_screen(const tg_sim_t *sim, float pos_x, float pos_y)
{
    int32_t num;
    int32_t rx, ry, rw, rh;
    int32_t vx, vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return 0;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    return !(vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10);
}

/* splash_dust_writes (npc_collision.c 472): Collision_WaterCollision
 * splashes, NPC.cs 75926-75996 / 76007-76077. NewDust on the slim pool
 * (arena_dust.h; lava, honey and shimmer dust fail closed on screen),
 * then the slot writes; the culled dummy's writes are presentation. */
TG_HD static TG_FN int tg_npc_splash(tg_sim_t *sim, const tg_npc_t *npc, int lava, int leaving)
{
    int32_t i, n, dtype;
    int shimmer = npc->shimmer_wet ? 1 : 0;
    int honey = npc->honey_wet ? 1 : 0;
    float px = npc->position.x - 6.0f;
    float py = npc->position.y + (float)(npc->height / 2) - 8.0f;
    if (leaving)
        lava = npc->lava_wet ? 1 : 0;
    if (!lava && (shimmer || !honey)
        && (npc->type == 617 || npc->type == 616 || npc->type == 625))
        return TG_OK;
    if (lava) {
        dtype = 35;
        n = 10;
    } else if (shimmer) {
        dtype = 308;
        n = 30;
    } else if (honey) {
        dtype = 152;
        n = 10;
    } else {
        /* Dust.dustWater Dust.cs 375-404. */
        switch (sim->world.water_style) {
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
        n = 30;
    }
    for (i = 0; i < n; i++) {
        int32_t ds = TG_DUST_DUMMY;
        tg_dust_t *d;
        int rc = tg_dust_new(sim, px, py, npc->width + 12, 24, dtype, 0.0f, 0.0f, 0, 1.0f, &ds);
        if (rc)
            return rc;
        d = tg_dust_at(sim, ds);
        if (!lava && shimmer) {
            if (d)
                return TG_UNPORTED(sim, 75937); /* shimmer splash on screen */
            (void)tr_rng_next_max(&sim->main_rand, 6, 75937u); /* color */
        } else if (d && !lava && !honey) {
            d->vy -= 4.0f;
            d->vx *= 2.5f;
            d->scale *= 0.8f;
            d->alpha = 100;
            d->no_gravity = 1;
        }
    }
    return TG_OK;
}

/* walk_down_slope. Collision.WalkDownSlope. Collision.cs 1235-1320. */
TG_HD static TG_FN void tg_npc_walk_down_slope(tg_sim_t *sim, tg_npc_t *npc, float gravity)
{
    const tr_world_t *w;
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t i;
    int32_t j;
    float num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t width = npc->width;
    int32_t height = npc->height;

    if (npc->velocity.y != gravity)
        return;

    w = &sim->tiles.world;
    value = tr_f32_to_i32(npc->position.x / 16.0f);
    value2 = tr_f32_to_i32((npc->position.x + (float)width) / 16.0f);
    value3 = tr_f32_to_i32((npc->position.y + (float)height + 4.0f) / 16.0f);
    value = tg_npc_clamp_i32(value, 0, sim->world.max_tiles_x - 1);
    value2 = tg_npc_clamp_i32(value2, 0, sim->world.max_tiles_x - 1);
    value3 = tg_npc_clamp_i32(value3, 0, sim->world.max_tiles_y - 3);
    num = (float)((value3 + 3) * 16);
    num2 = -1;
    num3 = -1;
    num4 = 1;
    if (npc->velocity.x < 0.0f)
        num4 = 2;

    for (i = value; i <= value2; i++) {
        for (j = value3; j <= value3 + 1; j++) {
            int32_t type;
            int32_t num5;
            if (!tg_npc_tile_nactive(w, i, j))
                continue;
            type = (int32_t)tg_npc_tile_type_at(w, i, j);
            if (!tr_worldgen_tbl_solid(type) && !tr_worldgen_tbl_solid_top(type))
                continue;
            num5 = j * 16;
            if (tg_npc_tile_half(w, i, j))
                num5 += 8;
            if (!tg_npc_rect_intersects(i * 16, j * 16 - 17, 16, 16,
                                        tr_f32_to_i32(npc->position.x),
                                        tr_f32_to_i32(npc->position.y),
                                        width, height))
                continue;
            if (!((float)num5 <= num))
                continue;
            if (num == (float)num5) {
                if (tg_npc_tile_slope(w, i, j) == 0)
                    continue;
                if (num2 != -1 && num3 != -1 && tg_npc_tile_in(w, num2, num3)
                    && tg_npc_tile_slope(w, num2, num3) != 0) {
                    if ((int32_t)tg_npc_tile_slope(w, i, j) == num4) {
                        num = (float)num5;
                        num2 = i;
                        num3 = j;
                    }
                } else {
                    num = (float)num5;
                    num2 = i;
                    num3 = j;
                }
            } else {
                num = (float)num5;
                num2 = i;
                num3 = j;
            }
        }
    }

    if (num2 != -1 && num3 != -1 && tg_npc_tile_in(w, num2, num3)
        && tg_npc_tile_slope(w, num2, num3) > 0) {
        int32_t num8 = (int32_t)tg_npc_tile_slope(w, num2, num3);
        float vx = (float)(num2 * 16);
        float vy = (float)(num3 * 16);
        if (num8 == 2) {
            float num9 = vx + 16.0f - (npc->position.x + (float)width);
            if (npc->position.y + (float)height >= vy + num9
                && npc->velocity.x < 0.0f)
                npc->velocity.y += fabsf(npc->velocity.x);
        } else if (num8 == 1) {
            float num9 = npc->position.x - vx;
            if (npc->position.y + (float)height >= vy + num9
                && npc->velocity.x > 0.0f)
                npc->velocity.y += fabsf(npc->velocity.x);
        }
    }
}

/* water_collision. Collision_WaterCollision. NPC.cs 75896-76082. Type 1
 * is not in the early-out type list. */
TG_HD static TG_FN int tg_npc_water_collision(tg_sim_t *sim, tg_npc_t *npc, tr_collision_ctx_t *ctx,
                                        int lava)
{
    int flag;
    int rc;
    int32_t i;
    tr_vec2_t pos;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    flag = tr_collision_wet_collision(ctx, pos, npc->width, npc->height);
    if (ctx->honey)
        npc->honey_wet = 1;
    if (ctx->shimmer) {
        npc->shimmer_wet = 1;
        return TG_UNPORTED(sim, 75912); /* AddBuff shimmer */
    }
    if (flag) {
        if (npc->on_fire && !npc->lava_wet && sim->world.net_mode != 1) {
            /* NPC.cs 75919-75923. */
            for (i = 0; i < 20; i++) {
                if (npc->buff_type[i] == 24)
                    return TG_UNPORTED(sim, 75921); /* DelBuff */
            }
        }
        if (!npc->wet && npc->wet_count == 0) {
            npc->wet_count = 10;
            rc = tg_npc_splash(sim, npc, lava, 0);
            if (rc)
                return rc;
        }
        npc->wet = 1;
    } else if (npc->wet) {
        npc->velocity.x *= 0.5f;
        npc->wet = 0;
        if (npc->wet_count == 0) {
            npc->wet_count = 10;
            rc = tg_npc_splash(sim, npc, lava, 1);
            if (rc)
                return rc;
        }
    }
    return TG_OK;
}

/* lava_collision. Collision_LavaCollision. NPC.cs 76084-76102. */
TG_HD static TG_FN int tg_npc_lava_collision(tg_sim_t *sim, tg_npc_t *npc, tr_collision_ctx_t *ctx,
                                       int *lava_out)
{
    tr_vec2_t pos;
    int flag;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    flag = tr_collision_lava_collision(ctx, pos, npc->width, npc->height);
    if (flag) {
        npc->lava_wet = 1;
        if (!npc->lava_immune && !npc->dont_take_damage && sim->world.net_mode != 1
            && npc->immune[255] == 0) {
            *lava_out = flag;
            return TG_UNPORTED(sim, 76092); /* lava strike */
        }
    }
    *lava_out = flag;
    return TG_OK;
}

/* move_while_dry. Collision_MoveWhileDry. NPC.cs 75506-75520. */
TG_HD static TG_FN void tg_npc_move_while_dry(tg_npc_t *npc, const tr_collision_ctx_t *ctx)
{
    if (ctx->up)
        npc->velocity.y = 0.01f;
    if (npc->old_velocity.x != npc->velocity.x)
        npc->collide_x = 1;
    if (npc->old_velocity.y != npc->velocity.y)
        npc->collide_y = 1;
    npc->old_position = npc->position;
    npc->old_direction = npc->direction;
    npc->position.x += npc->velocity.x;
    npc->position.y += npc->velocity.y;
}

/* move_while_wet. Collision_MoveWhileWet. NPC.cs 75661-75680. */
TG_HD static TG_FN void tg_npc_move_while_wet(tg_npc_t *npc, const tr_collision_ctx_t *ctx,
                                        tr_vec2_t old_dry, float slowdown)
{
    tr_vec2_t vector;
    if (ctx->up)
        npc->velocity.y = 0.01f;
    vector.x = npc->velocity.x * slowdown;
    vector.y = npc->velocity.y * slowdown;
    if (npc->velocity.x != old_dry.x) {
        vector.x = npc->velocity.x;
        npc->collide_x = 1;
    }
    if (npc->velocity.y != old_dry.y) {
        vector.y = npc->velocity.y;
        npc->collide_y = 1;
    }
    npc->old_position = npc->position;
    npc->old_direction = npc->direction;
    npc->position.x += vector.x;
    npc->position.y += vector.y;
}

/* move_slopes_and_stair. Collision_MoveSlopesAndStairFall. NPC.cs
 * 75536-75589 (the aiStyle 7 stair block is not style 1). */
TG_HD static TG_FN void tg_npc_move_slopes_and_stair(tg_npc_t *npc, tr_collision_ctx_t *ctx, int fall,
                                               float gravity)
{
    tr_vec2_t cpos;
    tr_vec2_t vel;
    tr_vec4_t v4;
    tr_vec2_t vector;
    int32_t cwidth;
    int32_t cheight;
    if (fall)
        npc->stair_fall = 1;
    cpos.x = npc->position.x;
    cpos.y = npc->position.y;
    cwidth = npc->width;
    cheight = npc->height;
    vector.x = npc->position.x - cpos.x;
    vector.y = npc->position.y - cpos.y;
    vel.x = npc->velocity.x;
    vel.y = npc->velocity.y;
    v4 = tr_collision_slope_collision(ctx, cpos, vel, cwidth, cheight, gravity,
                                      npc->stair_fall ? 1 : 0);
    if (ctx->stair_fall)
        npc->stair_fall = 1;
    else if (!fall)
        npc->stair_fall = 0;
    if (ctx->stair && fabsf(v4.y - npc->position.y) > 8.0f) {
        npc->gfx_off_y -= v4.y - npc->position.y;
        npc->step_speed = 2.0f;
    }
    npc->position.x = v4.x;
    npc->position.y = v4.y;
    npc->velocity.x = v4.z;
    npc->velocity.y = v4.w;
    npc->position.x += vector.x;
    npc->position.y += vector.y;
}

/* npc_collision.c decide_fall_through, lifted (gen_device.py). */
namespace tgl_npc_fall {
TG_HD TG_LIFT_PUB int decide_fall_through(const tg_sim_t *sim, const tg_npc_t *npc);
}

/* tr_npc_update_collision. NPC.UpdateCollision. NPC.cs 75460-75612 for
 * type 1: Collision_MoveNormal, no fall-through, no type transforms. */
TG_HD static TG_FN int tg_npc_update_collision(tg_sim_t *sim, tg_npc_t *npc, float gravity)
{
    tr_collision_ctx_t ctx;
    int lava = 0;
    int fall;
    int rc;
    tr_vec2_t cpos;
    tr_vec2_t vel;
    tr_vec2_t old_dry;

    tg_npc_fill_ctx(sim, &ctx);
    tg_npc_walk_down_slope(sim, npc, gravity);
    rc = tg_npc_lava_collision(sim, npc, &ctx, &lava);
    if (rc)
        return rc;
    rc = tg_npc_water_collision(sim, npc, &ctx, lava);
    if (rc)
        return rc;
    /* WetCollision writes Collision.honey / Collision.shimmer. Collision.cs 1139. */
    sim->world.collision_honey = ctx.honey ? 1u : 0u;
    sim->world.collision_shimmer = ctx.shimmer ? 1u : 0u;
    if (!npc->wet) {
        npc->lava_wet = 0;
        npc->honey_wet = 0;
        npc->shimmer_wet = 0;
    }
    if (npc->wet_count > 0)
        npc->wet_count = (uint8_t)(npc->wet_count - 1u);

    /* Collision_DecideFallThroughPlatforms. NPC.cs 75790-75893
     * (npc_collision.c decide_fall_through): of the covered NPCs the
     * flying fish (aiStyle 44) falls through platforms, and King Slime
     * (50) while its target's top is below its bottom (fall_target: a
     * target past the arena's player reads player 0). */
    fall = tgl_npc_fall::decide_fall_through(sim, npc);
    npc->old_velocity = npc->velocity;
    npc->collide_x = 0;
    npc->collide_y = 0;
    cpos.x = npc->position.x;
    cpos.y = npc->position.y;
    old_dry.x = npc->velocity.x;
    old_dry.y = npc->velocity.y;
    vel.x = npc->velocity.x;
    vel.y = npc->velocity.y;
    /* Collision_MoveNormal. NPC.cs 75609-75612. */
    vel = tr_collision_tile_collision(&ctx, cpos, vel, npc->width, npc->height, fall, fall, 1);
    npc->velocity.x = vel.x;
    npc->velocity.y = vel.y;
    if (npc->wet) {
        float slow;
        if (npc->shimmer_wet)
            slow = npc->shimmer_movement_speed;
        else if (npc->honey_wet)
            slow = npc->honey_movement_speed;
        else if (npc->lava_wet)
            slow = npc->lava_movement_speed;
        else
            slow = npc->water_movement_speed;
        tg_npc_move_while_wet(npc, &ctx, old_dry, slow);
    } else {
        tg_npc_move_while_dry(npc, &ctx);
    }
    tg_npc_move_slopes_and_stair(npc, &ctx, fall, gravity);
    return TG_OK;
}

/* ---- npc_shell.c ---- */

/* tr_npc_switch_tiles. Collision.SwitchTiles objType 2. NPC.cs 73868 /
 * Collision.cs 2250. Any switch hit fails closed (HitSwitch). */
TG_HD static TG_FN int tg_npc_switch_tiles(tg_sim_t *sim, tg_npc_t *npc)
{
    tr_vec2_t pos;
    tr_vec2_t oldp;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    int32_t obj_type;
    float fw;
    float fh;
    const tr_world_t *w = &sim->tiles.world;

    if (sim->world.net_mode == 1 || npc->no_tile_collide || npc->life_max <= 1)
        return TG_OK;
    obj_type = 2;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    oldp.x = npc->old_position.x;
    oldp.y = npc->old_position.y;
    fw = (float)npc->width;
    fh = (float)npc->height;
    num = tr_f32_to_i32(pos.x / 16.0f) - 1;
    num2 = tr_f32_to_i32((pos.x + fw) / 16.0f) + 2;
    num3 = tr_f32_to_i32(pos.y / 16.0f) - 1;
    num4 = tr_f32_to_i32((pos.y + fh) / 16.0f) + 2;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            int32_t type;
            int32_t plate;
            float vx;
            float vy;
            int flag;
            int32_t num5;
            int flag2;

            if (!tg_npc_tile_in(w, i, j))
                continue;
            if ((tg_rd_state(w, tr_tile_id(w, i, j)).bits & TR_STATE_ACTIVE) == 0)
                continue;
            type = (int32_t)tg_rd_tile_type(w, tr_tile_id(w, i, j));
            plate = tr_collision_tbl_pressure_plate(type);
            if ((plate == -1 || plate == -3) && type != 210 && type != 443)
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16 + 12);
            flag = 0;
            if (plate == -4)
                flag = 1;
            if (flag || !(pos.x + fw > vx) || !(pos.x < vx + 16.0f)
                || !(pos.y + fh > vy) || !((double)pos.y < (double)vy + 4.01))
                continue;
            if (type == 210)
                return TG_UNPORTED(sim, 2332); /* Collision.cs ExplodeMine */
            if (oldp.x + fw > vx && oldp.x < vx + 16.0f && oldp.y + fh > vy
                && (double)oldp.y < (double)vy + 16.01)
                continue;
            if (type == 443)
                continue;
            num5 = (int32_t)tg_rd_state(w, tr_tile_id(w, i, j)).frame_y / 18;
            if (plate >= 0)
                num5 = plate;
            flag2 = 1;
            if ((num5 == 4 || num5 == 2 || num5 == 3 || num5 == 6 || num5 == 7)
                && obj_type != 1)
                flag2 = 0;
            if (num5 == 5 && (obj_type == 1 || obj_type == 4))
                flag2 = 0;
            if (!flag2)
                continue;
            return TG_UNPORTED(sim, 2350); /* Collision.cs Wiring.HitSwitch */
        }
    }
    return TG_OK;
}

/* ---- ai_style_001.c: NPC.AI_001_Slimes for type 1. NPC.cs 45835-46424. ---- */

/* NPC.AI_001_Slimes_GenerateItemInsideBody NPC.cs 46435-46508
 * (ai_style_001.c slime_item_inside), netMode 0. */
TG_HD static TG_FN int32_t tg_slime_item_inside(tg_sim_t *sim, int ballooned)
{
    const int32_t ores[8] = {12, 699, 11, 700, 14, 701, 13, 702};
    int32_t num = tr_rng_next_max(&sim->main_rand, 4, 46437u);
    if (ballooned) {
        switch (tr_rng_next_max(&sim->main_rand, 13, 46439u)) {
        case 1: return 4368;
        case 2: return 4369;
        case 3: return 4370;
        case 4: return 4371;
        case 5: return 4612;
        case 6: return 4674;
        case 7: case 8: case 9: return 4343;
        case 10: case 11: case 12: return 4344;
        default: return 4367;
        }
    }
    switch (num) {
    case 0:
        switch (tr_rng_next_max(&sim->main_rand, 7, 46467u)) {
        case 0: return 290;
        case 1: return 292;
        case 2: return 296;
        case 3: return 2322;
        default: return 2350;
        }
    case 1:
        switch (tr_rng_next_max(&sim->main_rand, 4, 46482u)) {
        case 0: return 8;
        case 1: return 166;
        case 2: return 965;
        default: return 58;
        }
    case 2:
        return ores[tr_rng_next_max(&sim->main_rand, 8, 46493u)];
    default:
        switch (tr_rng_next_max(&sim->main_rand, 3, 46500u)) {
        case 0: return 71;
        case 1: return 72;
        default: return 73;
        }
    }
}

TG_HD static TG_FN int tg_npc_ai_style_001(tg_sim_t *sim, tg_npc_t *npc)
{
    int flag;
    tr_collision_ctx_t ctx;

    /* NPC.cs 45837-45838. The type-1 arms (ai_style_001.c 159-188): the
     * umbrella slime (225) has no type arm in AI_001. */
    if (npc->type == 1 && (npc->ai[1] == 1.0f || npc->ai[1] == 2.0f || npc->ai[1] == 3.0f))
        npc->ai[1] = -1.0f;

    /* NPC.cs 45852-45863 */
    if (npc->type == 1 && npc->ai[1] == 0.0f && sim->world.net_mode != 1 && npc->value > 0.0f) {
        npc->ai[1] = -1.0f;
        if (sim->world.remix_world && npc->ai[0] != -999.0f) {
            if (tr_rng_next_max(&sim->main_rand, 3, 45854u) == 0) {
                npc->ai[1] = 75.0f;
                npc->net_update = 1;
            } else if (tr_rng_next_max(&sim->main_rand, 20, 45858u) == 0) {
                npc->ai[1] = (float)tg_slime_item_inside(sim, npc->ai[0] == -999.0f);
                npc->net_update = 1;
            }
        } else if (tr_rng_next_max(&sim->main_rand, 20, 45858u) == 0) {
            npc->ai[1] = (float)tg_slime_item_inside(sim, npc->ai[0] == -999.0f);
            npc->net_update = 1;
        }
    }

    if (npc->type == 1 && npc->ai[0] == -999.0f) {
        npc->frame.y = 0;
        npc->frame_counter = 0.0;
        npc->rotation = 0.0f;
        return TG_OK;
    }

    flag = 0;
    if (!sim->world.day_time || npc->life != npc->life_max
        || (double)npc->position.y > sim->world.world_surface * 16.0
        || sim->world.slime_rain)
        flag = 1;

    if (npc->ai[2] > 1.0f)
        npc->ai[2] -= 1.0f;

    if (npc->wet) {
        if (npc->collide_y)
            npc->velocity.y = -2.0f;
        if (npc->velocity.y < 0.0f && npc->ai[3] == npc->position.x) {
            npc->direction *= -1;
            npc->ai[2] = 200.0f;
        }
        if (npc->velocity.y > 0.0f)
            npc->ai[3] = npc->position.x;
        if (npc->velocity.y > 2.0f)
            npc->velocity.y *= 0.9f;
        npc->velocity.y -= 0.5f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
        if (npc->ai[2] == 1.0f && flag) {
            int rc = tg_npc_target_closest(sim, npc, 1);
            if (rc)
                return rc;
        }
    }

    npc->ai_action = 0;
    if (npc->ai[2] == 0.0f) {
        npc->ai[0] = -100.0f;
        npc->ai[2] = 1.0f;
        {
            int rc = tg_npc_target_closest(sim, npc, 1);
            if (rc)
                return rc;
        }
    }

    if (npc->velocity.y == 0.0f) {
        if (npc->collide_y && npc->old_velocity.y != 0.0f) {
            tr_vec2_t pos;
            pos.x = npc->position.x;
            pos.y = npc->position.y;
            tg_npc_fill_ctx(sim, &ctx);
            if (tr_collision_solid_collision(&ctx, pos, npc->width, npc->height))
                npc->position.x -= npc->velocity.x + (float)npc->direction;
        }
        if (npc->ai[3] == npc->position.x) {
            npc->direction *= -1;
            npc->ai[2] = 200.0f;
        }
        npc->ai[3] = 0.0f;
        npc->velocity.x *= 0.8f;
        if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
            npc->velocity.x = 0.0f;
        if (flag)
            npc->ai[0] += 1.0f;
        npc->ai[0] += 1.0f;
        {
            float num33 = -1000.0f;
            int num34 = 0;
            if (npc->ai[0] >= 0.0f)
                num34 = 1;
            if (npc->ai[0] >= num33 && npc->ai[0] <= num33 * 0.5f)
                num34 = 2;
            if (npc->ai[0] >= num33 * 2.0f && npc->ai[0] <= num33 * 1.5f)
                num34 = 3;
            if (num34 > 0) {
                npc->net_update = 1;
                if (flag && npc->ai[2] == 1.0f) {
                    int rc = tg_npc_target_closest(sim, npc, 1);
                    if (rc)
                        return rc;
                }
                if (num34 == 3) {
                    npc->velocity.y = -8.0f;
                    npc->velocity.x += (float)(3 * npc->direction);
                    npc->ai[0] = -200.0f;
                    npc->ai[3] = npc->position.x;
                } else {
                    npc->velocity.y = -6.0f;
                    npc->velocity.x += (float)(2 * npc->direction);
                    npc->ai[0] = -120.0f;
                    if (num34 == 1)
                        npc->ai[0] += num33;
                    else
                        npc->ai[0] += num33 * 2.0f;
                }
            } else if (npc->ai[0] >= -30.0f) {
                npc->ai_action = 1;
            }
        }
    } else if (npc->target < 255
               && ((npc->direction == 1 && npc->velocity.x < 3.0f)
                   || (npc->direction == -1 && npc->velocity.x > -3.0f))) {
        if (npc->collide_x && fabsf(npc->velocity.x) == 0.2f)
            npc->position.x -= 1.4f * (float)npc->direction;
        if (npc->collide_y && npc->old_velocity.y != 0.0f) {
            tr_vec2_t pos;
            pos.x = npc->position.x;
            pos.y = npc->position.y;
            tg_npc_fill_ctx(sim, &ctx);
            if (tr_collision_solid_collision(&ctx, pos, npc->width, npc->height))
                npc->position.x -= npc->velocity.x + (float)npc->direction;
        }
        if ((npc->direction == -1 && (double)npc->velocity.x < 0.01)
            || (npc->direction == 1 && (double)npc->velocity.x > -0.01))
            npc->velocity.x += 0.2f * (float)npc->direction;
        else
            npc->velocity.x *= 0.93f;
    }
    return TG_OK;
}

/* ---- find_frame.c: FindFrame for type 1. NPC.cs 50535-50555, 53805-53841. ---- */

TG_HD static TG_FN int tg_npc_find_frame(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t num = 1;
    int num2 = 0;
    int32_t count;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tg_npc_frame_height(sim, npc->type, &num);
        if (frc != TG_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    /* VanillaFindFrame. NPC.cs 50551-50555. */
    if (npc->ai_action == 0)
        num2 = ((npc->velocity.y < 0.0f) ? 2
                : ((npc->velocity.y > 0.0f) ? 3
                   : ((npc->velocity.x != 0.0f) ? 1 : 0)));
    else if (npc->ai_action == 1)
        num2 = 4;
    /* frame_slime, type 1. */
    npc->frame_counter += 1.0;
    if (num2 > 0)
        npc->frame_counter += 1.0;
    if (num2 == 4)
        npc->frame_counter += 1.0;
    if (npc->frame_counter >= 8.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    count = sim->world.npc_frame_count[npc->type];
    if (npc->frame.y >= num * count)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TG_OK;
}

/* ---- despawn.c: tr_npc_check_active. CheckActive. NPC.cs 59222-59326. ---- */

/* Type 1: not DoesntDespawnToInactivity, not
 * DoesntDespawnToInactivityAndCountsNPCSlots, no worm or boss segment
 * case, not SavesAndLoads, not aiStyle 6. */
TG_HD static TG_FN int tg_npc_check_active(tg_sim_t *sim, tg_npc_t *npc)
{
    int flag2 = 0;
    int32_t i;
    int32_t n;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t r2x;
    int32_t r2y;
    int32_t r2w;
    int32_t r2h;
    int32_t ax;
    int32_t ay;
    int32_t sw;
    int32_t sh;

    ax = sim->world.npc_active_range_x;
    ay = sim->world.npc_active_range_y;
    sw = sim->world.npc_s_width;
    sh = sim->world.npc_s_height;
    if (!npc->active)
        return TG_OK;
    if (npc->town_npc)
        return TG_UNPORTED(sim, 59234); /* AddIntoPlayersTownNPCSlots */

    rx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2) - (float)ax);
    ry = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2) - (float)ay);
    rw = ax * 2;
    rh = ay * 2;
    r2x = tr_f32_to_i32((float)((double)(npc->position.x + (float)(npc->width / 2))
                                - (double)sw * 0.5 - (double)npc->width));
    r2y = tr_f32_to_i32((float)((double)(npc->position.y + (float)(npc->height / 2))
                                - (double)sh * 0.5 - (double)npc->height));
    r2w = sw + npc->width * 2;
    r2h = sh + npc->height * 2;
    n = sim->player_count;
    for (i = 0; i < n && i < 255; i++) {
        tg_player_t *pl = &sim->players[i];
        int32_t hx;
        int32_t hy;
        if (!pl->active)
            continue;
        hx = tr_f32_to_i32(pl->position.x);
        hy = tr_f32_to_i32(pl->position.y);
        if (tg_npc_rect_intersects(rx, ry, rw, rh, hx, hy, pl->width, pl->height)) {
            flag2 = 1;
            if (npc->release_owner == 255 && npc->life_max > 0) {
                if (sim->world.slime_rain && sim->world.slime_rain_npc[npc->type])
                    pl->nearby_active_npcs += npc->npc_slots * sim->world.slime_rain_npc_slots;
                else
                    pl->nearby_active_npcs += npc->npc_slots;
            }
        }
        if (tg_npc_rect_intersects(r2x, r2y, r2w, r2h, hx, hy, pl->width, pl->height)) {
            npc->time_left = sim->world.npc_active_time;
            npc->despawn_encouraged = 0;
        }
        if (npc->boss)
            flag2 = 1;
    }
    npc->time_left--;
    if (npc->time_left <= 0)
        flag2 = 0;
    if (!flag2 && sim->world.net_mode != 1) {
        if (sim->world.net_mode == 2)
            return TG_UNPORTED(sim, 59316); /* netSkip */
        if (npc->extra_value > 0)
            return TG_UNPORTED(sim, 59323); /* RevengeManager.CacheEnemy */
        sim->world.npc_no_spawn_cycle = 1;
        npc->active = 0;
    }
    return TG_OK;
}

/* ---- critters the arena spawns and despawns in the same tick ---- */

/* The arena despawns catchable critters at the end of the tick they spawn
 * in (tick_env critter despawn), but the real tick still runs one
 * UpdateNPC for them, so their AI, sounds and despawn RNG are ported. */

TG_HD static TG_FN int tg_npc_is_bird(int32_t type)
{
    return type == 74 || type == 297 || type == 298 || type == 442;
}

/* Types and AI styles this port covers. */
TG_HD static TG_FN int tg_npc_supported(int32_t type, int32_t ai_style)
{
    if ((type == 1 || type == 225) && ai_style == 1)
        return 1; /* green slime and its net ids, umbrella slime */
    if (ai_style == 24 && tg_npc_is_bird(type))
        return 1;
    if (ai_style == 115 && type == 669)
        return 1;
    if (ai_style == 17 && type == 61)
        return 1;
    if (ai_style == 19 && type == 69)
        return 1;
    if (ai_style == 44 && type == 224)
        return 1;
    if (ai_style == 15 && type == 50)
        return 1; /* King Slime (arena-ks), AI lifted from ai_style_015.c */
    if (ai_style == 2 && (type == 2 || (type >= 190 && type <= 194)))
        return 1; /* demon eyes (night surface), ai_style_002.c lifted */
    if (ai_style == 3 && (type == 3 || type == 132 || (type >= 186 && type <= 189) || type == 200
                          || type == 590 || type == 53 || type == 536 || type == 223))
        return 1; /* zombies (night surface), ai_style_003.c lifted */
    if (ai_style == 4 && type == 4)
        return 1; /* Eye of Cthulhu (arena-eoc), ai_style_004.c lifted */
    if (ai_style == 5 && type == 5)
        return 1; /* Servant of Cthulhu, ai_style_005.c lifted */
    return 0;
}

TG_HD static TG_FN int tg_npc_tile_in_liq(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid) return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return 0;
    return 1;
}

TG_HD static TG_FN int tg_npc_tile_nactive_liq(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tg_npc_tile_in_liq(w, x, y)) return 0;
    bits = tg_rd_state(w, tr_tile_id(w, x, y)).bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

TG_HD static TG_FN uint8_t tg_npc_tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tg_npc_tile_in_liq(w, x, y)) return 0;
    return tg_rd_liquid(w, tr_tile_id(w, x, y)).amount;
}

TG_HD static TG_FN int tg_npc_main_tile_solid(const tg_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}

/* tr_worldgen_in_world (worldgen/tile_query.c). */
TG_HD static TG_FN int tg_npc_in_world(int32_t x, int32_t y, int32_t fluff, int32_t max_tiles_x,
                                 int32_t max_tiles_y)
{
    int32_t x_hi = (int32_t)((uint32_t)max_tiles_x - (uint32_t)fluff);
    int32_t y_hi = (int32_t)((uint32_t)max_tiles_y - (uint32_t)fluff);
    if (x < fluff || x >= x_hi || y < fluff || y >= y_hi)
        return 0;
    return 1;
}

/* AI player lookup (player_at in ai_style_024.c / ai_style_115.c). The
 * arena keeps player 0 only. */
TG_HD static TG_FN tg_player_t *tg_npc_player_at(tg_sim_t *sim, int32_t i)
{
    if (i < 0 || i >= sim->player_count || i >= 1)
        return NULL;
    return &sim->players[i];
}

/* update_critter_sounds. UpdateNPC_CritterSounds. NPC.cs 75195-75271.
 * Only the bird arm can fire for the covered types. */
TG_HD static TG_FN int tg_npc_critter_sounds(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t type = npc->type;
    if (sim->world.net_mode == 2)
        return TG_OK;
    if (type == 74 || type == 297 || type == 298 || type == 442) {
        if (!sim->world.day_time || !(sim->world.time < 18000.0))
            return TG_OK;
        if (tr_rng_next_max(&sim->main_rand, 400, 75219u) != 0)
            return TG_OK;
        if (type == 74)
            (void)tr_rng_next_max(&sim->main_rand, 3, 75223u);
        if (type == 298)
            (void)tr_rng_next_max(&sim->main_rand, 3, 75233u);
        if (type == 442)
            (void)tr_rng_next_max(&sim->main_rand, 5, 75249u);
    }
    return TG_OK;
}

/* check_life_regen. CheckLifeRegen. NPC.cs 75433-75446. */
TG_HD static TG_FN void tg_npc_check_life_regen(tg_npc_t *npc)
{
    if (npc->life < npc->life_max) {
        npc->friendly_regen++;
        if (npc->dryad_ward)
            npc->friendly_regen += 10;
        if (npc->friendly_regen > 180) {
            npc->friendly_regen = 0;
            npc->life++;
            npc->net_update = 1;
        }
    }
}

/* tr_npc_get_hurt_by_other_npcs(hurting_bees = 0). GetHurtByOtherNPCs.
 * NPC.cs 75350-75375. Every covered type is in NPCID.Sets.AllNPCs and
 * keeps its Hitbox in GetMeleeCollisionData; a hit (BeHurtByOtherNPC,
 * StrikeNPC) fails closed. */
TG_HD static TG_FN int tg_npc_get_hurt_by_other_npcs(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t i;
    int32_t n;
    int32_t hx;
    int32_t hy;
    int32_t hw;
    int32_t hh;

    if (npc->dont_take_damage || npc->dont_take_damage_from_hostiles || npc->immortal)
        return TG_OK;
    if (npc->immune[255] != 0)
        return TG_OK;
    hx = tr_f32_to_i32(npc->position.x);
    hy = tr_f32_to_i32(npc->position.y);
    hw = npc->width;
    hh = npc->height;
    n = sim->npc_count;
    for (i = 0; i < n && i < 200; i++) {
        tg_npc_t *other = &sim->npcs[i];
        if (other->type < 0 || other->type >= 688)
            continue;
        if (!tg_npc_supported(other->type, other->ai_style)) {
            if (other->active)
                return TG_UNPORTED(sim, 75361); /* Sets.AllNPCs for an unported type */
            continue;
        }
        if (!other->active || other->friendly || other->damage <= 0)
            continue;
        if (!tg_npc_rect_intersects(hx, hy, hw, hh, tr_f32_to_i32(other->position.x),
                                    tr_f32_to_i32(other->position.y), other->width,
                                    other->height))
            continue;
        return TG_UNPORTED(sim, 75377); /* BeHurtByOtherNPC */
    }
    return TG_OK;
}

/* tr_npc_ai_style_024 (ai_style_024.c). Inline aiStyle 24 birds.
 * NPC.cs 17322-17477 (types 74, 297, 298, 442; owl 611 and seagulls are
 * not covered). */
TG_HD static TG_FN int tg_npc_ai_style_024(tg_sim_t *sim, tg_npc_t *npc)
{
    int rc;
    tg_player_t *pl;
    int32_t ti;

    /* NPC.cs 17323. */
    npc->no_gravity = 1;

    if (npc->ai[0] == 0.0f) {
        /* NPC.cs 17351-17372. */
        npc->no_gravity = 0;
        rc = tg_npc_target_closest(sim, npc, 1);
        if (rc)
            return rc;
        if (sim->world.net_mode != 1) {
            if (npc->release_owner != 255 || npc->velocity.x != 0.0f
                || npc->velocity.y < 0.0f || (double)npc->velocity.y > 0.3) {
                npc->ai[0] = 1.0f;
                npc->net_update = 1;
                npc->direction = -npc->direction;
            } else {
                int32_t px, py, pw, ph;
                int32_t rx, ry, rw, rh;
                ti = npc->target;
                pl = tg_npc_player_at(sim, ti);
                if (!pl)
                    return TG_UNPORTED(sim, 17364);
                px = tr_f32_to_i32(pl->position.x);
                py = tr_f32_to_i32(pl->position.y);
                pw = pl->width;
                ph = pl->height;
                rx = tr_f32_to_i32(npc->position.x) - 100;
                ry = tr_f32_to_i32(npc->position.y) - 100;
                rw = npc->width + 200;
                rh = npc->height + 200;
                if (tg_npc_rect_intersects(rx, ry, rw, rh, px, py, pw, ph)
                    || npc->life < npc->life_max) {
                    npc->ai[0] = 1.0f;
                    npc->velocity.y -= 6.0f;
                    npc->net_update = 1;
                    npc->direction = -npc->direction;
                }
            }
        }
    } else if (npc->ai[0] == 2.0f) {
        /* NPC.cs 17374-17384. Owl landing. */
        npc->velocity.x *= 0.98f;
        if (npc->velocity.y == 0.0f) {
            npc->ai[0] = 0.0f;
            npc->velocity.x = 0.0f;
        }
        npc->velocity.y += 0.05f;
        if (npc->velocity.y > 2.0f)
            npc->velocity.y = 2.0f;
    } else {
        ti = npc->target;
        pl = tg_npc_player_at(sim, ti);
        if (!pl)
            return TG_UNPORTED(sim, 17385);
        if (!pl->dead) {
            float num343 = 3.0f;
            int32_t num344;
            int32_t num345;
            int flag23 = 1;
            int32_t num346 = 15;
            int flag24 = 0;
            int32_t num347;
            const tr_world_t *w;

            /* NPC.cs 17386-17463. */
            if (npc->collide_x) {
                npc->direction *= -1;
                npc->velocity.x = npc->old_velocity.x * -0.5f;
                if (npc->direction == -1 && npc->velocity.x > 0.0f
                    && npc->velocity.x < num343 - 1.0f)
                    npc->velocity.x = num343 - 1.0f;
                if (npc->direction == 1 && npc->velocity.x < 0.0f
                    && npc->velocity.x > 0.0f - num343 + 1.0f)
                    npc->velocity.x = 0.0f - num343 + 1.0f;
            }

            if (npc->collide_y) {
                npc->velocity.y = npc->old_velocity.y * -0.5f;
                if (npc->velocity.y > 0.0f && npc->velocity.y < 1.0f)
                    npc->velocity.y = 1.0f;
                if (npc->velocity.y < 0.0f && npc->velocity.y > -1.0f)
                    npc->velocity.y = -1.0f;
            }

            if (npc->direction == -1 && npc->velocity.x > 0.0f - num343) {
                npc->velocity.x -= 0.1f;
                if (npc->velocity.x > num343)
                    npc->velocity.x -= 0.1f;
                else if (npc->velocity.x > 0.0f)
                    npc->velocity.x -= 0.05f;
                if (npc->velocity.x < 0.0f - num343)
                    npc->velocity.x = 0.0f - num343;
            } else if (npc->direction == 1 && npc->velocity.x < num343) {
                npc->velocity.x += 0.1f;
                if (npc->velocity.x < 0.0f - num343)
                    npc->velocity.x += 0.1f;
                else if (npc->velocity.x < 0.0f)
                    npc->velocity.x += 0.05f;
                if (npc->velocity.x > num343)
                    npc->velocity.x = num343;
            }

            num344 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f)
                + npc->direction;
            num345 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
            w = &sim->tiles.world;
            for (num347 = num345; num347 < num345 + num346; num347++) {
                int sol;
                if (!tg_npc_in_world(num344, num347, 0, sim->world.max_tiles_x,
                                     sim->world.max_tiles_y))
                    continue;
                sol = 0;
                if (tg_npc_tile_nactive_liq(w, num344, num347)) {
                    sol = tg_npc_main_tile_solid(sim, (int32_t)tg_npc_tile_type_at(w, num344, num347));
                    if (sol < 0)
                        return TG_UNPORTED(sim, 17442);
                }
                if (sol || tg_npc_tile_liquid(w, num344, num347) > 0) {
                    if (num347 < num345 + 5)
                        flag24 = 1;
                    flag23 = 0;
                    break;
                }
            }

            if (flag23)
                npc->velocity.y += 0.05f;
            else
                npc->velocity.y -= 0.1f;
            if (flag24)
                npc->velocity.y -= 0.2f;
            if (npc->velocity.y > 2.0f)
                npc->velocity.y = 2.0f;
            if (npc->velocity.y < -4.0f)
                npc->velocity.y = -4.0f;
        }
    }

    if (npc->wet) {
        /* NPC.cs 17466-17476. */
        npc->ai[1] = 0.0f;
        if (npc->velocity.y > 0.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.y -= 0.5f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
        rc = tg_npc_target_closest(sim, npc, 1);
        if (rc)
            return rc;
    }
    return TG_OK;
}

/* ---- ai_style_115.c: NPC.AI_115_LadyBugs, type 669. NPC.cs 35489-35601. ---- */

#define TG_NPC_PI_F ((float)3.14159265358979323846)

TG_HD static TG_FN float tg_npc_rng_next_float(tg_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

TG_HD static TG_FN float tg_npc_rng_next_float_direction(tg_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloatDirection. Utils.cs 755. */
    return (float)tr_rng_next_double(&sim->main_rand, site) * 2.0f - 1.0f;
}

TG_HD static TG_FN float tg_npc_lerp_f32(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 237. */
    return a + (b - a) * t;
}

TG_HD static TG_FN int tg_npc_ai115_heading(tg_sim_t *sim, tg_npc_t *npc, float ang_scale,
                                      float ang_bias, uint32_t ang_site, uint32_t dir_site)
{
    /* apply_heading. NPC.cs 35508-35510 / 35517-35519 / 35576-35577. */
    tg_player_t *pl;
    int32_t ti;
    float dist;
    float pcx;
    float pcy;
    float ncx;
    float ncy;

    npc->ai[0] = tg_npc_rng_next_float(sim, ang_site) * ang_scale + ang_bias;
    ti = npc->target;
    if (ti < 0 || ti >= 255)
        ti = 0;
    pl = tg_npc_player_at(sim, ti);
    if (!pl)
        return TG_UNPORTED(sim, 35509);
    pcx = pl->position.x + (float)(pl->width / 2);
    pcy = pl->position.y + (float)(pl->height / 2);
    ncx = npc->position.x + (float)(npc->width / 2);
    ncy = npc->position.y + (float)(npc->height / 2);
    {
        /* Entity.Distance / FNA Vector2.Distance. */
        float v1 = ncx - pcx;
        float v2 = ncy - pcy;
        dist = (float)sqrt((double)((v1 * v1) + (v2 * v2)));
    }
    if (dist > 700.0f) {
        /* Entity.AngleTo. Entity.cs 177. */
        float ang = (float)atan2((double)(pcy - ncy), (double)(pcx - ncx));
        npc->ai[0] = ang + tg_npc_rng_next_float_direction(sim, dir_site) * 0.3f;
    }
    return TG_OK;
}

TG_HD static TG_FN int tg_npc_ai115_solid_or_liquid(tg_sim_t *sim, int32_t x, int32_t y, uint32_t site)
{
    const tr_world_t *w = &sim->tiles.world;
    int sol;
    if (!tg_npc_tile_in_liq(w, x, y))
        return 0;
    sol = 0;
    if (tg_npc_tile_nactive_liq(w, x, y)) {
        sol = tg_npc_main_tile_solid(sim, (int32_t)tg_npc_tile_type_at(w, x, y));
        if (sol < 0)
            return -TG_UNPORTED(sim, site);
    }
    if (sol || tg_npc_tile_liquid(w, x, y) > 0)
        return 1;
    return 0;
}

TG_HD static TG_FN int tg_npc_ai115_flight(tg_sim_t *sim, tg_npc_t *npc)
{
    /* flight_state. NPC.cs 35526-35564. */
    float value_x;
    float value_y;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int hit;

    value_x = (float)cos((double)npc->ai[0]) * 1.0f;
    value_y = (float)sin((double)npc->ai[0]) * 1.0f;
    value_x += sim->world.wind_speed_target * 0.8f;
    npc->velocity.x = tg_npc_lerp_f32(npc->velocity.x, value_x, 0.0125f);
    npc->velocity.y = tg_npc_lerp_f32(npc->velocity.y, value_y, 0.0125f);

    if (npc->velocity.y > 0.0f) {
        num2 = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
        num3 = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) / 16;
        for (i = num3; i < num3 + 4; i++) {
            hit = tg_npc_ai115_solid_or_liquid(sim, num2, i, 35535u);
            if (hit < 0)
                return -hit;
            if (hit) {
                npc->ai[0] = 0.0f - npc->ai[0];
                if (npc->velocity.y > 0.0f)
                    npc->velocity.y *= 0.9f;
            }
        }
    }

    if (npc->velocity.y < 0.0f) {
        int flag = 0;
        int32_t j;
        num2 = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
        num3 = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) / 16;
        for (j = num3; j < num3 + 30; j++) {
            hit = tg_npc_ai115_solid_or_liquid(sim, num2, j, 35549u);
            if (hit < 0)
                return -hit;
            if (hit)
                flag = 1;
        }
        if (!flag) {
            npc->ai[0] = 0.0f - npc->ai[0];
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.9f;
        }
    }

    if (npc->collide_x) {
        npc->ai[0] = 0.0f - npc->ai[0] + TG_NPC_PI_F;
        npc->velocity.x *= -0.2f;
    }
    return TG_OK;
}

TG_HD static TG_FN int tg_npc_ai115_walk(tg_sim_t *sim, tg_npc_t *npc, int *early_return)
{
    /* walk_state. NPC.cs 35565-35597. */
    const tr_world_t *w;
    int32_t num8;
    int32_t num9;
    int32_t k;
    int rc;

    *early_return = 0;
    if (npc->velocity.y > 0.0f) {
        num8 = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16 + npc->direction;
        num9 = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) / 16;
        w = &sim->tiles.world;
        for (k = num9; k < num9 + 4; k++) {
            if (!tg_npc_tile_in_liq(w, num8, k))
                continue;
            if (tg_npc_tile_liquid(w, num8, k) > 0) {
                rc = tg_npc_target_closest(sim, npc, 1);
                if (rc)
                    return rc;
                npc->velocity.y = -1.0f;
                npc->ai[2] = 0.0f;
                rc = tg_npc_ai115_heading(sim, npc, TG_NPC_PI_F / 4.0f,
                                          0.0f - TG_NPC_PI_F / 2.0f, 35576u, 35577u);
                if (rc)
                    return rc;
                npc->net_update = 1;
                *early_return = 1;
                return TG_OK;
            }
        }
    }

    if (npc->velocity.y != 0.0f) {
        npc->velocity.x *= 0.98f;
        npc->velocity.y = tg_npc_lerp_f32(npc->velocity.y, 2.0f, 0.005f);
    } else {
        float dest_x = (float)npc->direction;
        npc->velocity.x = tg_npc_lerp_f32(npc->velocity.x, dest_x, 0.05f);
        npc->velocity.y = tg_npc_lerp_f32(npc->velocity.y, 0.0f, 0.05f);
        npc->velocity.y += 0.2f;
        if (npc->collide_x) {
            npc->direction *= -1;
            npc->velocity.x *= -0.2f;
            npc->net_update = 1;
        }
    }
    return TG_OK;
}

TG_HD static TG_FN int tg_npc_ai_style_115(tg_sim_t *sim, tg_npc_t *npc)
{
    int rc;
    int early;

    /* NPC.cs 35491-35523. */
    if (sim->world.net_mode != 1) {
        if (npc->ai[1] == 0.0f) {
            npc->ai[1] = tg_npc_rng_next_float(sim, 35493u) * 0.2f + 0.7f;
            npc->net_update = 1;
        }
        npc->local_ai[0] -= 1.0f;
        if (npc->local_ai[0] <= 0.0f) {
            npc->local_ai[0] = (float)tr_rng_next_range(&sim->main_rand, 60, 181, 35498u);
            if (tr_rng_next_max(&sim->main_rand, 5, 35499u) == 0) {
                if (npc->ai[2] == 0.0f) {
                    npc->ai[2] = 1.0f;
                    npc->ai[0] = 0.0f;
                    npc->net_update = 1;
                } else if (npc->ai[2] == 1.0f) {
                    rc = tg_npc_target_closest(sim, npc, 1);
                    if (rc)
                        return rc;
                    npc->ai[2] = 0.0f;
                    rc = tg_npc_ai115_heading(sim, npc, TG_NPC_PI_F * 2.0f, 0.0f, 35508u, 35510u);
                    if (rc)
                        return rc;
                    npc->net_update = 1;
                }
            }
            rc = tg_npc_target_closest(sim, npc, 1);
            if (rc)
                return rc;
            rc = tg_npc_ai115_heading(sim, npc, TG_NPC_PI_F * 2.0f, 0.0f, 35517u, 35519u);
            if (rc)
                return rc;
            npc->net_update = 1;
        }
    }

    npc->scale = npc->ai[1];
    if (npc->ai[2] == 0.0f) {
        rc = tg_npc_ai115_flight(sim, npc);
        if (rc)
            return rc;
    } else {
        rc = tg_npc_ai115_walk(sim, npc, &early);
        if (rc)
            return rc;
        if (early)
            return TG_OK;
    }

    npc->direction = (npc->velocity.x > 0.0f) ? 1 : -1;
    return TG_OK;
}

/* tr_npc_find_frame_style24, birds 74/297/298/442. NPC.cs 55908-55930. */
TG_HD static TG_FN int tg_npc_find_frame_style24(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t num = 1;
    int32_t count;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tg_npc_frame_height(sim, npc->type, &num);
        if (frc != TG_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    npc->sprite_direction = npc->direction;
    npc->rotation = npc->velocity.x * 0.1f;
    if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
        npc->frame.y = num * 4;
        npc->frame_counter = 0.0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TG_OK;
    }
    count = sim->world.npc_frame_count[npc->type] - 1;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 4.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (npc->frame.y >= num * count)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TG_OK;
}

/* tr_npc_find_frame_style115, type 669. NPC.cs 50765-50777. */
TG_HD static TG_FN int tg_npc_find_frame_style115(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t num = 1;
    int32_t num155 = 2;
    int32_t num156 = 4;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tg_npc_frame_height(sim, npc->type, &num);
        if (frc != TG_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    npc->sprite_direction = npc->direction;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= (double)(num156 * num155))
        npc->frame_counter = 0.0;
    if (npc->velocity.y == 0.0f)
        npc->frame.y = num * (tr_f64_to_i32(npc->frame_counter) / num155);
    else
        npc->frame.y = num * (4 + tr_f64_to_i32(npc->frame_counter) / num155);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TG_OK;
}

/* ---- ai_style_017.c: inline aiStyle 17, type 61 Vulture. NPC.cs 16309-16404. ---- */

TG_HD static TG_FN int tg_npc_ai_style_017(tg_sim_t *sim, tg_npc_t *npc)
{
    int rc;
    tg_player_t *pl;
    int32_t ti;

    /* NPC.cs 16310. */
    npc->no_gravity = 1;
    if (npc->ai[0] == 0.0f) {
        /* NPC.cs 16311-16327. */
        npc->no_gravity = 0;
        rc = tg_npc_target_closest(sim, npc, 1);
        if (rc)
            return rc;
        if (sim->world.net_mode != 1) {
            if (npc->velocity.x != 0.0f || npc->velocity.y < 0.0f
                || (double)npc->velocity.y > 0.3) {
                npc->ai[0] = 1.0f;
                npc->net_update = 1;
            } else {
                int32_t px, py, pw, ph;
                int32_t rx, ry, rw, rh;
                ti = npc->target;
                pl = tg_npc_player_at(sim, ti);
                if (!pl)
                    return TG_UNPORTED(sim, 16320);
                px = tr_f32_to_i32(pl->position.x);
                py = tr_f32_to_i32(pl->position.y);
                pw = pl->width;
                ph = pl->height;
                rx = tr_f32_to_i32(npc->position.x) - 100;
                ry = tr_f32_to_i32(npc->position.y) - 100;
                rw = npc->width + 200;
                rh = npc->height + 200;
                if (tg_npc_rect_intersects(rx, ry, rw, rh, px, py, pw, ph)
                    || npc->life < npc->life_max) {
                    npc->ai[0] = 1.0f;
                    npc->velocity.y -= 6.0f;
                    npc->net_update = 1;
                }
            }
        }
    } else {
        ti = npc->target;
        pl = tg_npc_player_at(sim, ti);
        if (!pl)
            return TG_UNPORTED(sim, 16329);
        if (!pl->dead) {
            /* NPC.cs 16329-16390. */
            if (npc->collide_x) {
                npc->velocity.x = npc->old_velocity.x * -0.5f;
                if (npc->direction == -1 && npc->velocity.x > 0.0f
                    && npc->velocity.x < 2.0f)
                    npc->velocity.x = 2.0f;
                if (npc->direction == 1 && npc->velocity.x < 0.0f
                    && npc->velocity.x > -2.0f)
                    npc->velocity.x = -2.0f;
            }

            if (npc->collide_y) {
                npc->velocity.y = npc->old_velocity.y * -0.5f;
                if (npc->velocity.y > 0.0f && npc->velocity.y < 1.0f)
                    npc->velocity.y = 1.0f;
                if (npc->velocity.y < 0.0f && npc->velocity.y > -1.0f)
                    npc->velocity.y = -1.0f;
            }

            rc = tg_npc_target_closest(sim, npc, 1);
            if (rc)
                return rc;
            if (npc->direction == -1 && npc->velocity.x > -3.0f) {
                npc->velocity.x -= 0.1f;
                if (npc->velocity.x > 3.0f)
                    npc->velocity.x -= 0.1f;
                else if (npc->velocity.x > 0.0f)
                    npc->velocity.x -= 0.05f;
                if (npc->velocity.x < -3.0f)
                    npc->velocity.x = -3.0f;
            } else if (npc->direction == 1 && npc->velocity.x < 3.0f) {
                npc->velocity.x += 0.1f;
                if (npc->velocity.x < -3.0f)
                    npc->velocity.x += 0.1f;
                else if (npc->velocity.x < 0.0f)
                    npc->velocity.x += 0.05f;
                if (npc->velocity.x > 3.0f)
                    npc->velocity.x = 3.0f;
            }

            {
                float num269;
                float num270;
                ti = npc->target;
                pl = tg_npc_player_at(sim, ti);
                if (!pl)
                    return TG_UNPORTED(sim, 16370);
                num269 = fabsf(npc->position.x + (float)(npc->width / 2)
                               - (pl->position.x + (float)(pl->width / 2)));
                num270 = pl->position.y - (float)(npc->height / 2);
                if (num269 > 50.0f)
                    num270 -= 100.0f;
                if (npc->position.y < num270) {
                    npc->velocity.y += 0.05f;
                    if (npc->velocity.y < 0.0f)
                        npc->velocity.y += 0.01f;
                } else {
                    npc->velocity.y -= 0.05f;
                    if (npc->velocity.y > 0.0f)
                        npc->velocity.y -= 0.01f;
                }
                if (npc->velocity.y < -3.0f)
                    npc->velocity.y = -3.0f;
                if (npc->velocity.y > 3.0f)
                    npc->velocity.y = 3.0f;
            }
        }
    }

    if (npc->wet)
        return TG_UNPORTED(sim, 16393); /* AI_017 wet */
    return TG_OK;
}

/* tr_npc_find_frame_style17, type 61. NPC.cs 55837-55854. */
TG_HD static TG_FN int tg_npc_find_frame_style17(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t num = 1;
    int32_t num167 = 5;
    int32_t num168 = 5;
    int32_t num169;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tg_npc_frame_height(sim, npc->type, &num);
        if (frc != TG_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    npc->sprite_direction = npc->direction;
    npc->rotation = npc->velocity.x * 0.1f;
    if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
        npc->frame.y = 0;
        npc->frame_counter = 0.0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TG_OK;
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= (double)(num167 * num168))
        npc->frame_counter = 0.0;
    num169 = (int32_t)(npc->frame_counter / (double)num167);
    npc->frame.y = (num169 + 1) * num;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TG_OK;
}

/* ---- ai_style_019.c: inline aiStyle 19, type 69 Antlion. NPC.cs 16611-16703. ---- */

/* collision_query.c blocks_core / blocks_flat with the live Main.tileSolid
 * and tileSolidTop tables (699 entries), as style19_can_hit_player binds
 * them. Returns -1 where the C# indexer would throw. */
TG_HD static TG_FN int tg_npc_cq_blocks_core(const tg_sim_t *sim, const tr_world_t *w, size_t id)
{
    uint32_t bits = tg_rd_state(w, id).bits;
    int32_t type;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)tg_rd_tile_type(w, id);
    if (type < 0 || type >= 699)
        return -1;
    if (!sim->world.tile_solid[type])
        return 0;
    if (sim->world.tile_solid_top[type])
        return 0;
    return 1;
}

TG_HD static TG_FN int tg_npc_cq_blocks_flat(const tg_sim_t *sim, const tr_world_t *w, size_t id)
{
    uint32_t bits;
    int core = tg_npc_cq_blocks_core(sim, w, id);
    if (core <= 0)
        return core;
    bits = tg_rd_state(w, id).bits;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    return 1;
}

TG_HD static TG_FN int tg_npc_cq_index(const tg_sim_t *sim, int32_t x, int32_t y, size_t *id)
{
    if (x < 0 || y < 0 || x >= sim->world.max_tiles_x || y >= sim->world.max_tiles_y)
        return 0;
    *id = tr_tile_id(&sim->tiles.world, x, y);
    return 1;
}

TG_HD static TG_FN int32_t tg_npc_cq_clamp(int32_t v, int32_t max_tiles)
{
    if (v <= 1)
        v = 1;
    if (v >= max_tiles)
        v = (int32_t)((uint32_t)max_tiles - 1u);
    return v;
}

/* tr_collision_can_hit (collision_query.c). Collision.CanHit. */
TG_HD static TG_FN int tg_npc_can_hit(const tg_sim_t *sim, float x1, float y1, int32_t w1, int32_t h1,
                                float x2, float y2, int32_t w2, int32_t h2)
{
    const tr_world_t *w = &sim->tiles.world;
    int32_t p1x = tr_f32_to_i32(x1);
    int32_t p1y = tr_f32_to_i32(y1);
    int32_t p2x = tr_f32_to_i32(x2);
    int32_t p2y = tr_f32_to_i32(y2);
    int32_t num = (int32_t)((uint32_t)p1x + (uint32_t)(w1 / 2)) / 16;
    int32_t num2 = (int32_t)((uint32_t)p1y + (uint32_t)(h1 / 2)) / 16;
    int32_t num3 = (int32_t)((uint32_t)p2x + (uint32_t)(w2 / 2)) / 16;
    int32_t num4 = (int32_t)((uint32_t)p2y + (uint32_t)(h2 / 2)) / 16;

    num = tg_npc_cq_clamp(num, sim->world.max_tiles_x);
    num3 = tg_npc_cq_clamp(num3, sim->world.max_tiles_x);
    num2 = tg_npc_cq_clamp(num2, sim->world.max_tiles_y);
    num4 = tg_npc_cq_clamp(num4, sim->world.max_tiles_y);
    for (;;) {
        int32_t d5 = num - num3;
        int32_t d6 = num2 - num4;
        int32_t num5 = d5 >= 0 ? d5 : -d5;
        int32_t num6 = d6 >= 0 ? d6 : -d6;
        size_t id;
        int blk;

        if (num == num3 && num2 == num4)
            return 1;
        if (num5 > num6) {
            size_t id_up;
            size_t id_dn;
            int a;
            int b;
            num = (num >= num3) ? num - 1 : num + 1;
            if (!tg_npc_cq_index(sim, num, num2 - 1, &id_up))
                return 0;
            if (!tg_npc_cq_index(sim, num, num2 + 1, &id_dn))
                return 0;
            a = tg_npc_cq_blocks_flat(sim, w, id_up);
            if (a < 0)
                return 0;
            b = tg_npc_cq_blocks_flat(sim, w, id_dn);
            if (b < 0)
                return 0;
            if (a && b)
                return 0;
        } else {
            size_t id_l;
            size_t id_r;
            int a;
            int b;
            num2 = (num2 >= num4) ? num2 - 1 : num2 + 1;
            if (!tg_npc_cq_index(sim, num - 1, num2, &id_l))
                return 0;
            if (!tg_npc_cq_index(sim, num + 1, num2, &id_r))
                return 0;
            a = tg_npc_cq_blocks_flat(sim, w, id_l);
            if (a < 0)
                return 0;
            b = tg_npc_cq_blocks_flat(sim, w, id_r);
            if (b < 0)
                return 0;
            if (a && b)
                return 0;
        }
        if (!tg_npc_cq_index(sim, num, num2, &id))
            return 0;
        blk = tg_npc_cq_blocks_core(sim, w, id);
        if (blk < 0)
            return 0;
        if (blk)
            return 0;
    }
}

/* feet_solid (ai_style_019.c): nactive && Main.tileSolid[type]; -1 where
 * the C# indexer would throw. */
TG_HD static TG_FN int tg_npc_feet_solid(const tg_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    int sol;
    if (!tg_npc_tile_in(w, x, y))
        return -1;
    sol = tg_npc_main_tile_solid(sim, (int32_t)tg_npc_tile_type_at(w, x, y));
    if (sol < 0)
        return -1;
    return (tg_npc_tile_nactive(w, x, y) && sol) ? 1 : 0;
}

/* projectile_new.c tr_projectile_new (lifted, arena_player_gen.inc). */
namespace tgl_projectile_new {
TG_HD TG_LIFT_PUB int tr_projectile_new(tg_sim_t *sim, float x, float y, float vx, float vy, int32_t type,
                                   int32_t damage, float knock_back, int32_t owner, float ai0,
                                   float ai1, float ai2, int32_t *out_slot);
}

TG_HD static TG_FN int tg_npc_ai_style_019(tg_sim_t *sim, tg_npc_t *npc)
{
    int rc;
    float num281;
    float vx;
    float vy;
    float num282;
    float num283;
    float num284;
    int flag14;
    const tg_player_t *pl;
    int32_t num288;
    int32_t num289;
    int32_t num290;
    int32_t num291;
    int flag15;
    int a;
    int b;
    int c;
    const tr_world_t *w;

    /* NPC.cs 16612. */
    rc = tg_npc_target_closest(sim, npc, 1);
    if (rc)
        return rc;

    pl = tg_npc_player_at(sim, npc->target < 0 || npc->target >= 256 ? 0 : npc->target);
    if (!pl)
        return TG_UNPORTED(sim, 16613);
    num281 = 12.0f;
    vx = npc->position.x + (float)npc->width * 0.5f;
    vy = npc->position.y + (float)npc->height * 0.5f;
    num282 = pl->position.x + (float)(pl->width / 2) - vx;
    num283 = pl->position.y - vy;
    num284 = (float)sqrt((double)(num282 * num282 + num283 * num283));
    num284 = num281 / num284;
    num282 *= num284;
    num283 *= num284;
    flag14 = 0;

    /* NPC.cs 16622-16637. */
    if (npc->direction_y < 0) {
        npc->rotation = (float)(atan2((double)num283, (double)num282) + 1.57);
        flag14 = (!((double)npc->rotation < -1.2)
                  && !((double)npc->rotation > 1.2)) ? 1 : 0;
        if ((double)npc->rotation < -0.8)
            npc->rotation = -0.8f;
        else if ((double)npc->rotation > 0.8)
            npc->rotation = 0.8f;
        if (npc->velocity.x != 0.0f) {
            npc->velocity.x *= 0.9f;
            if ((double)npc->velocity.x > -0.1 || (double)npc->velocity.x < 0.1) {
                npc->net_update = 1;
                npc->velocity.x = 0.0f;
            }
        }
    }

    /* NPC.cs 16639-16644. PlaySound is a no-op under dedServ. */
    if (npc->ai[0] > 0.0f)
        npc->ai[0] -= 1.0f;

    /* NPC.cs 16646-16656. */
    if (sim->world.net_mode != 1 && flag14 && npc->ai[0] == 0.0f
        && tg_npc_can_hit(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                          pl->position.x, pl->position.y, pl->width, pl->height)) {
        int32_t slot;
        int32_t banner;
        tg_projectile_t *proj;
        npc->ai[0] = 200.0f;
        /* ai_style_019.c style19_fire: Projectile.NewProjectile type 31
         * (Sand Ball), NPC.cs 16648-16655; EntitySource_Parent(this). */
        rc = tgl_projectile_new::tr_projectile_new(sim, vx, vy, num282, num283, 31, 10, 0.0f,
                                                   sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
        if (rc)
            return rc;
        if (slot < 0 || slot >= TG_PROJECTILE_CAP)
            return TG_UNPORTED(sim, 16650);
        proj = &sim->projectiles[slot];
        proj->who_am_i = slot;
        /* ApplyStatsFromSource for an NPC parent (Projectile.TML.cs 119-123). */
        proj->original_damage = proj->damage;
        /* FindBannerToAssociateTo (Projectile.cs 9381-9388), NPC.BannerID. */
        banner = tr_item_npc_to_banner(npc->net_id >= -10 ? npc->net_id : npc->type);
        if (banner < 0)
            return TG_UNPORTED(sim, 1897);
        proj->banner_id_to_respond_to = banner;
        proj->ai[0] = 2.0f;
        proj->time_left = 300;
        proj->friendly = 0;
        npc->net_update = 1;
    }

    /* NPC.cs 16658-16703. */
    w = &sim->tiles.world;
    num288 = tr_f32_to_i32(npc->position.x) / 16;
    num289 = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
    num290 = tr_f32_to_i32(npc->position.x + (float)npc->width) / 16;
    num291 = tr_f32_to_i32(npc->position.y + (float)npc->height) / 16;
    a = tg_npc_feet_solid(sim, w, num288, num291);
    b = tg_npc_feet_solid(sim, w, num289, num291);
    c = tg_npc_feet_solid(sim, w, num290, num291);
    if (a < 0 || b < 0 || c < 0)
        return TG_OK;
    flag15 = (a || b || c) ? 1 : 0;
    if (flag15) {
        npc->no_gravity = 1;
        npc->no_tile_collide = 1;
        npc->velocity.y = -0.2f;
        return TG_OK;
    }

    npc->no_gravity = 0;
    npc->no_tile_collide = 0;
    /* style19_air_dust (ai_style_019.c 125). NPC.cs 16685-16696: sand dust
     * on the slim pool; the culled dummy's writes are presentation. */
    if (tr_rng_next_max(&sim->main_rand, 2, 16685u) != 0)
        return TG_OK;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    {
        int32_t ds = TG_DUST_DUMMY;
        tg_dust_t *d;
        int rc = tg_dust_new(sim, npc->position.x - 4.0f, npc->position.y + (float)npc->height - 8.0f,
                             npc->width + 8, 24, 32, 0.0f, npc->velocity.y / 2.0f, 0, 1.0f, &ds);
        if (rc)
            return rc;
        d = tg_dust_at(sim, ds);
        if (d) {
            d->vx *= 0.4f;
            d->vy *= -1.0f;
        }
        if (tr_rng_next_max(&sim->main_rand, 2, 16690u) == 0 && d) {
            d->no_gravity = 1;
            d->scale += 0.2f;
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TG_OK;
}

/* tr_npc_find_frame_style19, type 69. NPC.cs 56392-56406. */
TG_HD static TG_FN int tg_npc_find_frame_style19(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t num = 1;
    int32_t count;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tg_npc_frame_height(sim, npc->type, &num);
        if (frc != TG_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (npc->ai[0] < 190.0f) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 6.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            count = sim->world.npc_frame_count[npc->type];
            if (npc->frame.y / num >= count - 1)
                npc->frame.y = 0;
        }
    } else {
        count = sim->world.npc_frame_count[npc->type];
        npc->frame_counter = 0.0;
        npc->frame.y = num * (count - 1);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TG_OK;
}

/* ---- ai_style_044.c: the flying fish (224). NPC.cs 21861-22070. ---- */

TG_HD static TG_FN int tg_npc_ai_style_044(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t num694;
    int32_t num695;
    int retarget = 0;
    const tg_player_t *pl;
    float num696 = 0.05f;
    float num697 = 0.01f;
    float num698 = 3.0f;
    float num699 = 1.0f;
    float num700 = 30.0f;
    float num701 = 100.0f;
    float num702;
    float num703;
    int rc;

    /* NPC.cs 21863. */
    npc->no_gravity = 1;
    if (npc->collide_x) {
        npc->direction = npc->old_velocity.x > 0.0f ? -1 : 1;
        npc->velocity.x = (float)npc->direction;
    }
    if (npc->collide_y) {
        npc->direction_y = npc->old_velocity.y > 0.0f ? -1 : 1;
        npc->velocity.y = (float)npc->direction_y;
    }
    num694 = npc->target;
    num695 = npc->direction;
    /* NPC.cs 21929. target == 255 short-circuits the player reads. */
    if (npc->target == 255) {
        retarget = 1;
    } else {
        if (npc->target != 0)
            return TG_UNPORTED(sim, 21929);
        pl = &sim->players[0];
        if (pl->wet || pl->dead)
            retarget = 1;
        else if (tg_npc_can_hit(sim, npc->position.x + (float)npc->width * 0.5f,
                                npc->position.y + (float)npc->height * 0.5f, 1, 1,
                                pl->position.x + (float)pl->width * 0.5f,
                                pl->position.y + (float)pl->height * 0.5f, 1, 1))
            retarget = 1;
    }
    if (retarget) {
        npc->ai[0] = 90.0f;
        rc = tg_npc_target_closest(sim, npc, 1);
        if (rc)
            return rc;
    } else if (npc->ai[0] > 0.0f) {
        npc->ai[0] -= 1.0f;
        rc = tg_npc_target_closest(sim, npc, 1);
        if (rc)
            return rc;
    }
    if (npc->net_update && num694 == npc->target && num695 == npc->direction)
        npc->net_update = 0;
    if (npc->target != 0)
        return TG_UNPORTED(sim, 21947);
    pl = &sim->players[0];
    num702 = fabsf(npc->position.x + (float)(npc->width / 2)
                   - (pl->position.x + (float)(pl->width / 2)));
    num703 = pl->position.y - (float)(npc->height / 2);
    if (npc->ai[0] <= 0.0f) {
        num698 *= 0.8f;
        num696 *= 0.7f;
        num703 = npc->position.y + (float)npc->height * 0.5f + (float)(npc->direction_y * 1000);
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else if (npc->velocity.x > 0.0f || npc->direction == 0)
            npc->direction = 1;
    }
    if (num702 > num700) {
        if (npc->direction == -1 && npc->velocity.x > 0.0f - num698) {
            npc->velocity.x -= num696;
            if (npc->velocity.x > num698)
                npc->velocity.x -= num696;
            else if (npc->velocity.x > 0.0f)
                npc->velocity.x -= num696 / 2.0f;
            if (npc->velocity.x < 0.0f - num698)
                npc->velocity.x = 0.0f - num698;
        } else if (npc->direction == 1 && npc->velocity.x < num698) {
            npc->velocity.x += num696;
            if (npc->velocity.x < 0.0f - num698)
                npc->velocity.x += num696;
            else if (npc->velocity.x < 0.0f)
                npc->velocity.x += num696 / 2.0f;
            if (npc->velocity.x > num698)
                npc->velocity.x = num698;
        }
    }
    if (num702 > num701)
        num703 -= num701 / 2.0f;
    if (npc->position.y < num703) {
        npc->velocity.y += num697;
        if (npc->velocity.y < 0.0f)
            npc->velocity.y += num697;
    } else {
        npc->velocity.y -= num697;
        if (npc->velocity.y > 0.0f)
            npc->velocity.y -= num697;
    }
    if (npc->velocity.y < 0.0f - num699)
        npc->velocity.y = 0.0f - num699;
    if (npc->velocity.y > num699)
        npc->velocity.y = num699;
    if (npc->wet) {
        if (npc->velocity.y > 0.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.y -= 0.5f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
    }
    return TG_OK;
}

/* ai_style_044.c tr_npc_find_frame_style44 for 224 (VanillaFindFrame
 * NPC.cs 56686-56703). */
TG_HD static TG_FN int tg_npc_find_frame_style44(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t num = 1;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tg_npc_frame_height(sim, npc->type, &num);
        if (frc != TG_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (npc->velocity.x > 0.0f) {
        npc->sprite_direction = 1;
        npc->rotation = npc->velocity.y * 0.2f;
    }
    if (npc->velocity.x < 0.0f) {
        npc->sprite_direction = -1;
        npc->rotation = (0.0f - npc->velocity.y) * 0.2f;
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 6.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (npc->frame.y >= num * 4)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TG_OK;
}

/* ---- npc_update.c update_inner. UpdateNPC_Inner NPC.cs 73645-73879. ---- */

/* King Slime's AI and FindFrame, lifted (gen_device.py, ai_style_015.c). */
namespace tgl_npc_ai015 {
TG_HD TG_LIFT_PUB int tr_npc_ai_style_015(tg_sim_t *sim, tg_npc_t *npc);
TG_HD TG_LIFT_PUB int tr_npc_find_frame_style15(tg_sim_t *sim, tg_npc_t *npc);
}
namespace tgl_npc_ai002 {
TG_HD TG_LIFT_PUB int tr_npc_ai_style_002(tg_sim_t *sim, tg_npc_t *npc);
}
namespace tgl_npc_ai003 {
TG_HD TG_LIFT_PUB int tr_npc_ai_style_003(tg_sim_t *sim, tg_npc_t *npc);
}
namespace tgl_npc_ff23 {
TG_HD TG_LIFT_PUB int tr_npc_find_frame_style2(tg_sim_t *sim, tg_npc_t *npc);
TG_HD TG_LIFT_PUB int tr_npc_find_frame_style3(tg_sim_t *sim, tg_npc_t *npc);
}
namespace tgl_npc_ai004 {
TG_HD TG_LIFT_PUB int tr_npc_ai_style_004(tg_sim_t *sim, tg_npc_t *npc);
TG_HD TG_LIFT_PUB int tr_npc_find_frame_style4(tg_sim_t *sim, tg_npc_t *npc);
}
namespace tgl_npc_ai005 {
TG_HD TG_LIFT_PUB int tr_npc_ai_style_005(tg_sim_t *sim, tg_npc_t *npc);
}
namespace tgl_npc_ff5 {
TG_HD TG_LIFT_PUB int tr_npc_find_frame_style5(tg_sim_t *sim, tg_npc_t *npc);
}

TG_HD static TG_FN int tg_npc_update_inner(tg_sim_t *sim, tg_npc_t *npc, int32_t slot)
{
    float gravity;
    float max_fall;
    int rc;
    int i;
    (void)slot;

    if (sim->world.npc_off_set_delay_time > 0) {
        npc->net_offset.x = 0.0f;
        npc->net_offset.y = 0.0f;
    } else if (sim->world.net_mode == 2) {
        npc->net_offset.x = 0.0f;
        npc->net_offset.y = 0.0f;
    } else if (sim->world.multiplayer_npc_smoothing_range <= 0) {
        npc->net_offset.x = 0.0f;
        npc->net_offset.y = 0.0f;
    } else if (tg_npc_vec2_nonzero(npc->net_offset)) {
        return TG_UNPORTED(sim, 73666); /* netOffset smoothing */
    }

    /* UpdateAltTexture. NPC.cs 73592-73609. */
    if (npc->town_npc)
        return TG_UNPORTED(sim, 73592);
    if (sim->world.net_mode != 2) {
        /* UpdateNPC_CastLights. NPC.cs 75273-75348. netOffset add/subtract
         * cancels; no other covered type lights. */
        if (npc->type >= 442 && npc->type <= 448) {
            npc->position.x += npc->net_offset.x;
            npc->position.y += npc->net_offset.y;
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
        }
    }
    if (npc->teleport_time > 0.0f)
        return TG_UNPORTED(sim, 75153); /* UpdateNPC_TeleportVisuals */
    rc = tg_npc_critter_sounds(sim, npc);
    if (rc) return rc;
    if (sim->world.net_mode == 1)
        return TG_UNPORTED(sim, 73717); /* client section load */

    tg_npc_buff_flags_reset(npc);
    tg_npc_update_gravity(sim, npc, &gravity, &max_fall);
    rc = tg_npc_buff_set_flags(sim, npc);
    if (rc) return rc;
    /* tr_npc_soul_drain_debuff: soulDrain is clear. NPC.cs 74197. */
    rc = tg_npc_buff_clear_expired(sim, npc);
    if (rc) return rc;
    rc = tg_npc_buff_apply_dots(sim, npc);
    if (rc) return rc;
    rc = tg_npc_buff_apply_vfx(sim, npc);
    if (rc) return rc;
    /* UpdateNPC_BloodMoonTransformations. NPC.cs 74981-75014. */
    if (sim->world.net_mode != 1 && sim->world.blood_moon)
        return TG_UNPORTED(sim, 74981);
    if (npc->sound_delay > 0)
        npc->sound_delay--;
    if (npc->life <= 0) {
        npc->active = 0;
        npc->net_update = 0;
        npc->just_hit = 0;
        return TG_OK;
    }

    npc->old_target = npc->target;
    npc->old_direction = npc->direction;
    npc->old_direction_y = npc->direction_y;
    tg_npc_gfx_off(npc);
    /* TryPortalJumping (townNPC only) and IdleSounds (no type 1 sound)
     * draw nothing. NPC.cs 77816, 73522. */

    if (npc->ai_style == 1)
        rc = tg_npc_ai_style_001(sim, npc);
    else if (npc->ai_style == 24)
        rc = tg_npc_ai_style_024(sim, npc);
    else if (npc->ai_style == 17)
        rc = tg_npc_ai_style_017(sim, npc);
    else if (npc->ai_style == 19)
        rc = tg_npc_ai_style_019(sim, npc);
    else if (npc->ai_style == 44)
        rc = tg_npc_ai_style_044(sim, npc);
    else if (npc->ai_style == 15)
        rc = tgl_npc_ai015::tr_npc_ai_style_015(sim, npc);
    else if (npc->ai_style == 4)
        rc = tgl_npc_ai004::tr_npc_ai_style_004(sim, npc);
    else if (npc->ai_style == 2)
        rc = tgl_npc_ai002::tr_npc_ai_style_002(sim, npc);
    else if (npc->ai_style == 3)
        rc = tgl_npc_ai003::tr_npc_ai_style_003(sim, npc);
    else if (npc->ai_style == 5)
        rc = tgl_npc_ai005::tr_npc_ai_style_005(sim, npc);
    else
        rc = tg_npc_ai_style_115(sim, npc);
    if (rc) return rc;

    /* SubAI_HandleTemporaryCatchableNPCPlayerInvulnerability. NPC.cs 73883-73901. */
    if (npc->type >= 0 && npc->catchable_npc_temp_immunity_counter > 0) {
        int num_friendly;
        if (npc->release_owner != 255 || npc->spawned_from_statue)
            npc->catchable_npc_temp_immunity_counter = 0;
        num_friendly = npc->friendly ? 1 : 0;
        npc->catchable_npc_temp_immunity_counter--;
        if (npc->catchable_npc_temp_immunity_counter > 0)
            npc->friendly = 1;
        else
            npc->friendly = npc->catchable_npc_originally_friendly;
        if (num_friendly != (npc->friendly ? 1 : 0))
            npc->net_update = 1;
    }
    /* extraValue dust. NPC.cs 73794-73816. */
    if (sim->world.net_mode != 2 && npc->extra_value > 0)
        return TG_UNPORTED(sim, 73810);
    /* NPC.cs immune decay over all 256 entries. immune is sparse (slots 0
     * and 255 stored, every other index 0 by tg_sparse_ok), so decaying
     * the stored slots is the same loop. */
    for (i = 0; i < 2; i++) {
        if (npc->immune.v[i] > 0)
            npc->immune.v[i]--;
    }

    if (!npc->no_gravity) {
        npc->velocity.y += gravity;
        if (npc->velocity.y > max_fall)
            npc->velocity.y = max_fall;
    }
    if ((double)npc->velocity.x < 0.005 && (double)npc->velocity.x > -0.005)
        npc->velocity.x = 0.0f;

    /* NPC.cs 73842-73848. The birds and 669 are
     * TakesDamageFromHostilesWithoutBeingFriendly; 1, 61 and 69 are not. */
    if (sim->world.net_mode != 1
        && (npc->friendly || tg_npc_is_bird(npc->type) || npc->type == 669)) {
        if (npc->town_npc)
            return TG_UNPORTED(sim, 73844); /* CheckDrowning */
        tg_npc_check_life_regen(npc);
        rc = tg_npc_get_hurt_by_other_npcs(sim, npc);
        if (rc) return rc;
    }
    /* GetHurtByOtherNPCs hurting bees (no covered type is HurtingBees). */
    if (sim->world.net_mode != 1
        && (sim->world.npc_npcs_found_for_check_active[210]
            || sim->world.npc_npcs_found_for_check_active[211]))
        return TG_UNPORTED(sim, 75350);

    if (!npc->no_tile_collide) {
        rc = tg_npc_update_collision(sim, npc, gravity);
        if (rc) return rc;
    } else {
        npc->old_position = npc->position;
        npc->old_direction = npc->direction;
        npc->position.x += npc->velocity.x;
        npc->position.y += npc->velocity.y;
    }

    rc = tg_npc_switch_tiles(sim, npc);
    if (rc) return rc;
    if (npc->ai_style == 1)
        rc = tg_npc_find_frame(sim, npc); /* tr_npc_find_frame_style1 */
    else if (npc->ai_style == 24)
        rc = tg_npc_find_frame_style24(sim, npc);
    else if (npc->ai_style == 17)
        rc = tg_npc_find_frame_style17(sim, npc);
    else if (npc->ai_style == 19)
        rc = tg_npc_find_frame_style19(sim, npc);
    else if (npc->ai_style == 44)
        rc = tg_npc_find_frame_style44(sim, npc);
    else if (npc->ai_style == 15)
        rc = tgl_npc_ai015::tr_npc_find_frame_style15(sim, npc);
    else if (npc->ai_style == 4)
        rc = tgl_npc_ai004::tr_npc_find_frame_style4(sim, npc);
    else if (npc->ai_style == 2)
        rc = tgl_npc_ff23::tr_npc_find_frame_style2(sim, npc);
    else if (npc->ai_style == 3)
        rc = tgl_npc_ff23::tr_npc_find_frame_style3(sim, npc);
    else if (npc->ai_style == 5)
        rc = tgl_npc_ff5::tr_npc_find_frame_style5(sim, npc);
    else
        rc = tg_npc_find_frame_style115(sim, npc);
    if (rc) return rc;
    /* UpdateNPC_UpdateTrails NPC.cs 74022-74071 (npc_update.c
     * update_trails), modes 0-3; other modes fail closed. */
    {
        int32_t mode = tr_npc_sets_trailing_mode(npc->type);
        float hx = npc->position.x + npc->net_offset.x;
        float hy = npc->position.y + npc->net_offset.y;
        int32_t q;
        if (mode == 0) {
            if (npc->local_ai[3] <= 0.0f) {
                npc->local_ai[3] = 2.0f;
                for (q = 9; q > 0; q--)
                    npc->old_pos[q] = npc->old_pos[q - 1];
                npc->old_pos[0].x = hx;
                npc->old_pos[0].y = hy;
            }
            npc->local_ai[3] -= 1.0f;
        } else if (mode == 1) {
            for (q = 9; q > 0; q--)
                npc->old_pos[q] = npc->old_pos[q - 1];
            npc->old_pos[0].x = hx;
            npc->old_pos[0].y = hy;
        } else if (mode == 2) {
            if (tr_f32_to_i32(npc->ai[0]) == 4 || npc->ai[0] == 5.0f || npc->ai[0] == 6.0f) {
                for (q = 9; q > 0; q--) {
                    npc->old_pos[q] = npc->old_pos[q - 1];
                    npc->old_rot[q] = npc->old_rot[q - 1];
                }
                npc->old_pos[0].x = hx;
                npc->old_pos[0].y = hy;
                npc->old_rot[0] = npc->rotation;
            } else {
                for (q = 9; q >= 0; q--) {
                    npc->old_pos[q].x = hx;
                    npc->old_pos[q].y = hy;
                    npc->old_rot[q] = npc->rotation;
                }
            }
        } else if (mode == 3) {
            for (q = 9; q > 0; q--) {
                npc->old_pos[q] = npc->old_pos[q - 1];
                npc->old_rot[q] = npc->old_rot[q - 1];
            }
            npc->old_pos[0].x = hx;
            npc->old_pos[0].y = hy;
            npc->old_rot[0] = npc->rotation;
        } else if (mode >= 4) {
            return TG_UNPORTED(sim, 74075);
        }
    }
    /* UpdateNetworkCode. NPC.cs 73912. */
    if (!npc->active)
        npc->net_update = 1;
    rc = tg_npc_check_active(sim, npc);
    if (rc) return rc;
    npc->net_update = 0;
    npc->just_hit = 0;
    return TG_OK;
}

/* tr_tick_phase_npc (npc_update.c). */
TG_HD static TG_FN int tg_phase_npc(tg_sim_t *sim, int32_t slot)
{
    tg_npc_t *npc;
    if (slot < 0 || slot >= TG_NPC_CAP)
        return tg_fail(sim, TG_ERR_CAP, 0);
    if (slot >= sim->npc_count)
        return TG_OK;
    npc = &sim->npcs[slot];
    npc->who_am_i = slot;
    if (!npc->active)
        return TG_OK;
    if (tg_npc_supported(npc->type, npc->ai_style))
        return tg_npc_update_inner(sim, npc, slot);
    return TG_UNPORTED(sim, 13050); /* NPC type the arena port does not cover */
}

#endif
