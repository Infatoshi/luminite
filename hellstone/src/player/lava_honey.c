/* Player.Update lava/honey/shimmer flags and HoneyCollision.
 * Isolated phases because phase player still aborts in UpdateBiomes
 * (Player.cs:14188). CheckDrowning is owned by player-water-breath
 * (hellstone/src/player/water.c).
 *
 * Oracle: Player.cs:22995-23276 LavaCollision / WetCollision / honey /
 * shimmer flags, 19545 HoneyCollision. Dust.NewDust culls off-screen
 * (Dust.cs:164) and fills a live slot on-screen (Dust.cs:167-272).
 * SoundEngine is a no-op under dedServ. CombatText is schema-skipped;
 * its Main.rand draws still run (CombatText.cs:67-68). Hurt and AddBuff
 * route to hurt.c / debuffs.c.
 */

#include "terraria/player/player.h"
#include "terraria/world/dust_update.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <string.h>

enum {
    TR_PLAYER_BUFF_CAP = 44,
    TR_PLAYER_DUST_DUMMY = 6000,
    TR_PLAYER_DUST_CAP = 6001,
    TR_PLAYER_HURT_LAVA = 4,
    TR_PLAYER_DUST_NEW_SITE = 161u,
    TR_PLAYER_MAX_LIQUID_TYPES = 15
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

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int zone_snow(const tr_tick_player_t *p)
{
    /* BitsByte zone1 bit 5 is ZoneSnow. */
    return (p->zone1.value & (1u << 5)) != 0;
}

static void init_collision_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    return w && w->liquid && x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static uint8_t tile_liquid_type(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (uint8_t)(w->liquid[tr_tile_id(w, x, y)].flags & 3u);
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    return tr_ck_section_field_fast(sec, name);
}

static int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int ck_set_rect(tr_ck_value_t *obj, const char *name, int32_t x, int32_t y,
                       int32_t w, int32_t h)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_RECT)
        return -1;
    f->u.rect.x = x;
    f->u.rect.y = y;
    f->u.rect.w = w;
    f->u.rect.h = h;
    return 0;
}

static int ck_set_color(tr_ck_value_t *obj, const char *name, uint8_t r, uint8_t g,
                        uint8_t b, uint8_t a)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_COLOR)
        return -1;
    f->u.color.r = r;
    f->u.color.g = g;
    f->u.color.b = b;
    f->u.color.a = a;
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, float x, float y)
{
    /* Dust.NewDust Dust.cs:161-165. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.net_mode == 2)
        return 0;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(x);
    vy = tr_f32_to_i32(y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static tr_ck_value_t *dust_array_item(tr_tick_sim_t *sim, int32_t index)
{
    tr_ck_field_t *f;

    if (!sim->ck)
        return NULL;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST)
        || !f->value.u.seq.items)
        return NULL;
    if (index < 0 || index >= f->value.n)
        return NULL;
    if (f->value.u.seq.items[index].kind != TR_CK_KIND_OBJECT)
        return NULL;
    return &f->value.u.seq.items[index];
}

static int dust_is_active(tr_ck_value_t *obj)
{
    tr_ck_value_t *f = ck_obj_field(obj, "active");

    return f && f->kind == TR_CK_KIND_BOOL && f->b;
}

static int dust_fill_slot(tr_tick_sim_t *sim, tr_ck_value_t *dust, int32_t index,
                          float pos_x, float pos_y, int32_t width, int32_t height,
                          int32_t type, float speed_x, float speed_y,
                          int32_t alpha, float scale)
{
    /* Dust.NewDust Dust.cs:197-272. */
    int32_t num2 = width;
    int32_t num3 = height;
    int32_t num4;
    int32_t fx;
    int32_t fy;
    float vx;
    float vy;
    float sc;
    tr_ck_value_t *vel;
    tr_ck_value_t *scf;

    if (num2 < 5)
        num2 = 5;
    if (num3 < 5)
        num3 = 5;
    ck_set_f32(dust, "fadeIn", 0.0f);
    ck_set_bool(dust, "active", 1);
    ck_set_i32(dust, "type", type);
    ck_set_bool(dust, "noGravity", 0);
    ck_set_color(dust, "color", 0, 0, 0, 0);
    ck_set_i32(dust, "alpha", alpha);
    fx = tr_rng_next_max(&sim->main_rand, num2 - 4, TR_PLAYER_DUST_NEW_SITE);
    fy = tr_rng_next_max(&sim->main_rand, num3 - 4, TR_PLAYER_DUST_NEW_SITE);
    ck_set_vec2(dust, "position", pos_x + (float)fx + 4.0f, pos_y + (float)fy + 4.0f);
    vx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_PLAYER_DUST_NEW_SITE) * 0.1f
        + speed_x;
    vy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_PLAYER_DUST_NEW_SITE) * 0.1f
        + speed_y;
    ck_set_vec2(dust, "velocity", vx, vy);
    fy = 10 * tr_rng_next_max(&sim->main_rand, 3, TR_PLAYER_DUST_NEW_SITE);
    fx = 10 * type;
    num4 = type;
    while (num4 >= 100) {
        num4 -= 100;
        fx -= 1000;
        fy += 30;
    }
    ck_set_rect(dust, "frame", fx, fy, 8, 8);
    ck_set_bool(dust, "noLightEmittence", 0);
    ck_set_f32(dust, "rotation", 0.0f);
    sc = 1.0f
        + (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_PLAYER_DUST_NEW_SITE)
            * 0.01f;
    sc *= scale;
    ck_set_f32(dust, "scale", sc);
    ck_set_bool(dust, "noLight", 0);
    ck_set_bool(dust, "firstFrame", 1);
    ck_set_i32(dust, "dustIndex", index);
    if (type == 228 || type == 279 || type == 269 || type == 135 || type == 6
        || type == 242 || type == 75 || type == 169 || type == 29
        || (type >= 59 && type <= 65) || type == 158 || type == 293 || type == 294
        || type == 295 || type == 296 || type == 297 || type == 298 || type == 302
        || type == 307 || type == 310) {
        vy = (float)tr_rng_next_range(&sim->main_rand, -10, 6, TR_PLAYER_DUST_NEW_SITE)
            * 0.1f;
        vel = ck_obj_field(dust, "velocity");
        scf = ck_obj_field(dust, "scale");
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.3f;
            vel->u.vec2.y = vy;
        }
        if (scf && scf->kind == TR_CK_KIND_F32)
            scf->u.f32 *= 0.7f;
    }
    if (type == 127 || type == 187) {
        vel = ck_obj_field(dust, "velocity");
        scf = ck_obj_field(dust, "scale");
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.3f;
            vel->u.vec2.y *= 0.3f;
        }
        if (scf && scf->kind == TR_CK_KIND_F32)
            scf->u.f32 *= 0.7f;
    }
    if (type == 308) {
        vel = ck_obj_field(dust, "velocity");
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 33 || type == 52 || type == 266 || (type >= 98 && type <= 105)) {
        vel = ck_obj_field(dust, "velocity");
        ck_set_i32(dust, "alpha", 170);
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 41)
        ck_set_vec2(dust, "velocity", 0.0f, 0.0f);
    if (type == 80)
        ck_set_i32(dust, "alpha", 50);
    if (type == 34 || type == 35 || type == 152) {
        vel = ck_obj_field(dust, "velocity");
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.1f;
            vel->u.vec2.y *= 0.1f;
            vel->u.vec2.y = -0.5f;
        }
        if (type == 34) {
            tr_collision_ctx_t ctx;
            tr_vec2_t probe;
            tr_ck_value_t *posf = ck_obj_field(dust, "position");

            /* Dust.cs:268 Collision.WetCollision 4x4 one tile above. */
            if (!posf || posf->kind != TR_CK_KIND_VEC2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Dust.position missing Dust.cs:268");
            init_collision_ctx(sim, &ctx);
            probe.x = posf->u.vec2.x;
            probe.y = posf->u.vec2.y - 8.0f;
            if (!tr_collision_wet_collision(&ctx, probe, 4, 4))
                ck_set_bool(dust, "active", 0);
        }
    }
    /* The tree pool is still the live copy; mirror the filled slot into
     * sim->dust[] for the typed readers landing later. */
    return tr_world_dust_typed_sync_slot(sim, index);
}

static int dust_new(tr_tick_sim_t *sim, float pos_x, float pos_y, int32_t width,
                    int32_t height, int32_t type, float speed_x, float speed_y,
                    int32_t alpha, float scale, int32_t *out_slot)
{
    /* Dust.NewDust Dust.cs:144-273. */
    int32_t i;
    int32_t maxd;
    tr_ck_value_t *dust;
    int rc;

    if (out_slot)
        *out_slot = TR_PLAYER_DUST_DUMMY;
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (!dust_on_screen(sim, pos_x, pos_y))
        return TR_TICK_OK;
    maxd = sim->world.max_dust_to_draw;
    for (i = 0; i < TR_PLAYER_DUST_DUMMY; i++) {
        dust = dust_array_item(sim, i);
        if (!dust)
            break;
        if (dust_is_active(dust))
            continue;
        if (maxd > 0 && (double)i > (double)maxd * 0.9) {
            if (tr_rng_next_max(&sim->main_rand, 4, TR_PLAYER_DUST_NEW_SITE) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.8) {
            if (tr_rng_next_max(&sim->main_rand, 3, TR_PLAYER_DUST_NEW_SITE) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.7) {
            if (tr_rng_next_max(&sim->main_rand, 2, TR_PLAYER_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.6) {
            if (tr_rng_next_max(&sim->main_rand, 4, TR_PLAYER_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.5) {
            if (tr_rng_next_max(&sim->main_rand, 5, TR_PLAYER_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else {
            sim->world.dust_d_count = 0.0f;
        }
        rc = dust_fill_slot(sim, dust, i, pos_x, pos_y, width, height, type,
                            speed_x, speed_y, alpha, scale);
        if (rc != TR_TICK_OK)
            return rc;
        if (out_slot)
            *out_slot = i;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int splash_write_slot(tr_ck_value_t *slot, float dy, int scale_assign,
                             float scale_value, int set_alpha)
{
    tr_ck_value_t *f;

    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.y -= dy;
        f->u.vec2.x *= 2.5f;
    }
    f = ck_obj_field(slot, "scale");
    if (f && f->kind == TR_CK_KIND_F32) {
        if (scale_assign)
            f->u.f32 = scale_value;
        else
            f->u.f32 *= scale_value;
    }
    if (set_alpha) {
        f = ck_obj_field(slot, "alpha");
        if (f && f->kind == TR_CK_KIND_I32)
            f->u.i32 = 100;
    }
    f = ck_obj_field(slot, "noGravity");
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = 1u;
    return TR_TICK_OK;
}

static int shimmer_dust_color(tr_tick_sim_t *sim, tr_ck_value_t *slot, uint32_t site)
{
    int32_t pick;

    pick = tr_rng_next_max(&sim->main_rand, 6, site);
    switch (pick) {
    case 0:
        return ck_set_color(slot, "color", 255, 255, 210, 255);
    case 1:
        return ck_set_color(slot, "color", 190, 245, 255, 255);
    case 2:
        return ck_set_color(slot, "color", 255, 150, 255, 255);
    default:
        return ck_set_color(slot, "color", 190, 175, 255, 255);
    }
}

static int dust_water_type(tr_tick_sim_t *sim)
{
    /* Dust.dustWater Dust.cs:375. Main.maxLiquidTypes is 15. */
    if (sim->world.water_style >= TR_PLAYER_MAX_LIQUID_TYPES)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED dustWater waterStyle %d Dust.cs:377",
                                (int)sim->world.water_style);
    switch (sim->world.water_style) {
    case 2:
        return 98;
    case 3:
        return 99;
    case 4:
        return 100;
    case 5:
        return 101;
    case 6:
        return 102;
    case 7:
        return 103;
    case 8:
        return 104;
    case 9:
        return 105;
    case 10:
        return 123;
    case 12:
        return 288;
    default:
        return 33;
    }
}

static int splash_particles(tr_tick_sim_t *sim, float x, float y, int32_t width,
                            int32_t height, int32_t type, int loops, float dy,
                            int scale_assign, float scale_value, int set_alpha,
                            int shimmer, uint32_t shimmer_site)
{
    /* Player.cs splash loops. Off-screen NewDust returns 6000 with no RNG;
     * the caller still writes Main.dust[6000]. On-screen fills a live slot. */
    tr_ck_value_t *slot;
    int32_t idx;
    int i;
    int rc;

    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for splash Player.cs:23116");
    slot = dust_array_item(sim, TR_PLAYER_DUST_DUMMY);
    if (!slot)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] missing for splash Player.cs:23116");
    for (i = 0; i < loops; i++) {
        idx = TR_PLAYER_DUST_DUMMY;
        rc = dust_new(sim, x, y, width, height, type, 0.0f, 0.0f, 0, 1.0f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        slot = dust_array_item(sim, idx);
        if (!slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[%d] missing for splash Player.cs:23116",
                                    (int)idx);
        splash_write_slot(slot, dy, scale_assign, scale_value, set_alpha);
        if (shimmer && shimmer_dust_color(sim, slot, shimmer_site) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[%d].color missing Player.cs:23097",
                                    (int)idx);
        rc = tr_world_dust_typed_sync_slot(sim, idx);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int splash_enter(tr_tick_sim_t *sim, tr_tick_player_t *p, int lava,
                        int honey)
{
    float x;
    float y;
    int32_t w;
    int dtype;

    x = p->position.x - 6.0f;
    y = p->position.y + (float)(p->height / 2) - 8.0f;
    w = p->width + 12;
    if (lava)
        return splash_particles(sim, x, y, w, 24, 35, 20, 1.5f, 1, 1.3f, 1, 0, 0);
    if (honey)
        return splash_particles(sim, x, y, w, 24, 152, 20, 1.0f, 1, 1.3f, 1, 0, 0);
    dtype = dust_water_type(sim);
    if (dtype < 0)
        return dtype;
    return splash_particles(sim, x, y, w, 24, dtype, 50, 3.0f, 1, 0.8f, 1, 0, 0);
}

static int splash_shimmer(tr_tick_sim_t *sim, tr_tick_player_t *p, int leaving)
{
    float x;
    float y;
    float scale;
    uint32_t site;

    x = p->position.x - 6.0f;
    y = p->position.y + (float)(p->height / 2);
    scale = leaving ? 0.75f : 0.8f;
    site = leaving ? 23179u : 23097u;
    return splash_particles(sim, x, y, p->width + 12, 24, 308, 50, 4.0f, 1, scale,
                            0, 1, site);
}

static int splash_leave(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    float x;
    float y;
    int32_t w;
    int dtype;

    x = p->position.x - 6.0f;
    w = p->width + 12;
    if (p->lava_wet) {
        y = p->position.y + (float)(p->height / 2) - 8.0f;
        return splash_particles(sim, x, y, w, 24, 35, 20, 1.5f, 1, 1.3f, 1, 0, 0);
    }
    if (p->shimmer_wet)
        return splash_shimmer(sim, p, 1);
    if (p->honey_wet) {
        y = p->position.y + (float)(p->height / 2) - 8.0f;
        return splash_particles(sim, x, y, w, 24, 152, 20, 1.0f, 1, 1.3f, 1, 0, 0);
    }
    y = p->position.y + (float)(p->height / 2);
    dtype = dust_water_type(sim);
    if (dtype < 0)
        return dtype;
    return splash_particles(sim, x, y, w, 24, dtype, 50, 4.0f, 1, 0.8f, 1, 0, 0);
}

static int should_float_in_water(const tr_tick_player_t *p)
{
    /* Player.ShouldFloatInWater Player.cs:2700. */
    if (!p->can_float_in_water || p->control_down)
        return 0;
    if (p->mount.active)
        return p->mount.type == 37;
    return 1;
}

static int shimmer_should_unstuck(const tr_tick_player_t *p)
{
    /* ShimmerUnstuckHelper.ShouldUnstuck ShimmerUnstuckHelper.cs:10. */
    if (p->shimmer_unstuck_helper.indefinite_protection_active)
        return 1;
    return p->shimmer_unstuck_helper.time_left_unstuck > 0;
}

static int32_t underworld_layer(const tr_tick_sim_t *sim)
{
    /* Main.UnderworldLayer Main.cs:2751. */
    return sim->world.max_tiles_y - 200;
}

static int shimmer_try_add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    const tr_world_t *w;
    int32_t num86;
    int32_t num87;

    /* Player.cs:23063-23068. */
    if (p->who_am_i != sim->world.my_player || p->shimmer_immune
        || shimmer_should_unstuck(p))
        return TR_TICK_OK;
    w = &sim->ck->world;
    num86 = tr_f32_to_i32((p->position.x + (float)(p->width / 2)) / 16.0f);
    num87 = tr_f32_to_i32((p->position.y + 1.0f) / 16.0f);
    if (!tile_in(w, num86, num87))
        return TR_TICK_OK;
    if (tile_liquid_type(w, num86, num87) != 3) /* LiquidID.Shimmer */
        return TR_TICK_OK;
    if (p->position.y / 16.0f >= (float)underworld_layer(sim))
        return TR_TICK_OK;
    return tr_player_add_buff(sim, p, 353, 60, 1);
}

static float float_epsilon(void)
{
    uint32_t bits = 1u;
    float v;

    memcpy(&v, &bits, sizeof(v));
    return v;
}

static int get_water_line(tr_tick_sim_t *sim, int32_t x, int32_t y, float *out_h)
{
    /* Collision.GetWaterLine Collision.cs:1076. */
    const tr_world_t *w;
    uint8_t liq;

    *out_h = 0.0f;
    if (!sim || !sim->ck)
        return -1;
    w = &sim->ck->world;
    if (!tile_in(w, x, y - 2) || !tile_in(w, x, y - 1)
        || !tile_in(w, x, y) || !tile_in(w, x, y + 1))
        return -1;
    if (tile_liquid(w, x, y - 2) > 0)
        return 0;
    liq = tile_liquid(w, x, y - 1);
    if (liq > 0) {
        *out_h = (float)(y * 16) - (float)((int32_t)liq / 16);
        return 1;
    }
    liq = tile_liquid(w, x, y);
    if (liq > 0) {
        *out_h = (float)((y + 1) * 16) - (float)((int32_t)liq / 16);
        return 1;
    }
    liq = tile_liquid(w, x, y + 1);
    if (liq > 0) {
        *out_h = (float)((y + 2) * 16) - (float)((int32_t)liq / 16);
        return 1;
    }
    return 0;
}

static void sit_up(tr_tick_player_t *p)
{
    /* PlayerSittingHelper.SitUp PlayerSittingHelper.cs:69. NetMessage is
     * a no-op at netMode 0. */
    if (!p->sitting.is_sitting)
        return;
    p->sitting.is_sitting = 0;
    p->sitting.offset_for_seat.x = 0.0f;
    p->sitting.offset_for_seat.y = 0.0f;
    p->sitting.sitting_index = -1;
    p->sitting.details.is_a_toilet = 0;
}

int tr_player_try_floating_in_fluid(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int have_line;
    float water_line_height;
    float num;
    float num2;
    int32_t tx;
    int32_t ty;

    /* Player.TryFloatingInFluid Player.cs:19577. */
    if (!should_float_in_water(p))
        return TR_TICK_OK;
    if (p->who_am_i == sim->world.my_player && p->sitting.is_sitting)
        sit_up(p);
    tx = tr_f32_to_i32(p->position.x + (float)(p->width / 2)) >> 4;
    ty = tr_f32_to_i32(p->position.y + (float)(p->height / 2)) >> 4;
    have_line = get_water_line(sim, tx, ty, &water_line_height);
    if (have_line < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED GetWaterLine OOB Collision.cs:1076");
    if (have_line) {
        num = p->position.y + (float)(p->height / 2);
        if (p->mount.active && p->mount.type == 37)
            num -= 6.0f;
        num2 = num + 8.0f;
        if (num2 + p->velocity.y < water_line_height)
            return TR_TICK_OK;
        if (num > water_line_height) {
            p->velocity.y -= 0.4f;
            if (p->velocity.y < -6.0f)
                p->velocity.y = -6.0f;
            return TR_TICK_OK;
        }
        p->velocity.y = water_line_height - num2;
        if (p->velocity.y < -3.0f)
            p->velocity.y = -3.0f;
        if (p->velocity.y == 0.0f)
            p->velocity.y = float_epsilon();
        return TR_TICK_OK;
    }
    p->velocity.y -= 0.4f;
    return TR_TICK_OK;
}

int tr_player_lava_honey_flags(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int32_t i)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int32_t num82;
    int flag25;
    int num85;
    int flag26;
    int shimmer;
    int num83;
    int num84;
    int32_t n;
    int32_t num89;
    int rc;
    double hurt;

    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "LavaHoney missing world tiles Player.cs:23006");

    /* Player.cs:22995. */
    if (p->grav_dir == -1.0f) {
        p->water_walk = 0;
        p->water_walk2 = 0;
    }
    num82 = p->height;
    if (p->water_walk)
        num82 -= 6;

    flag25 = 0;
    if (!p->shimmering) {
        init_collision_ctx(sim, &ctx);
        pos.x = p->position.x;
        pos.y = p->position.y;
        flag25 = tr_collision_lava_collision(&ctx, pos, p->width, num82);
    }
    if (flag25) {
        if (!p->lava_immune && sim->world.my_player == i
            && p->hurt_cooldowns[TR_PLAYER_HURT_LAVA] <= 0) {
            if (p->lava_time > 0) {
                p->lava_time--;
            } else {
                num83 = 80;
                num84 = 420;
                if (sim->world.remix_world) {
                    num83 = 200;
                    num84 = 630;
                }
                if (!p->ash_wood_bonus || !p->lava_rose) {
                    if (p->ash_wood_bonus) {
                        if (sim->world.remix_world)
                            num83 = 145;
                        num83 /= 2;
                        num84 -= 210;
                    }
                    if (p->lava_rose) {
                        num83 -= 45;
                        num84 -= 210;
                    }
                    if (num83 > 0) {
                        /* Hurt quiet:false, dodgeable true, cooldown 4.
                         * Player.cs:23036. */
                        sim->death_other_reason_plus1 = 3; /* PlayerDeathReason.ByOther(2) Player.cs:23034. */
                        rc = tr_player_hurt(sim, p, num83, 0, 4, 1, &hurt);
                        sim->death_other_reason_plus1 = 0;
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    if (num84 > 0) {
                        rc = tr_player_add_buff(sim, p, 24, num84, 1);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            }
        }
        p->lava_wet = 1;
    } else {
        p->lava_wet = 0;
        if (p->lava_time < p->lava_max)
            p->lava_time++;
    }
    if (p->lava_time > p->lava_max)
        p->lava_time = p->lava_max;

    if (p->water_walk2 && !p->water_walk)
        num82 -= 6;
    (void)num82;

    init_collision_ctx(sim, &ctx);
    pos.x = p->position.x;
    pos.y = p->position.y;
    num85 = tr_collision_wet_collision(&ctx, pos, p->width, p->height);
    sim->world.collision_honey = ctx.honey ? 1 : 0;
    sim->world.collision_shimmer = ctx.shimmer ? 1 : 0;
    flag26 = ctx.honey;
    shimmer = ctx.shimmer;

    if (shimmer) {
        p->shimmer_wet = 1;
        rc = shimmer_try_add_buff(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (flag26 && !p->shimmering) {
        rc = tr_player_add_buff(sim, p, 48, 1800, 1);
        if (rc != TR_TICK_OK)
            return rc;
        p->honey_wet = 1;
    }

    if (num85) {
        if ((p->on_fire || p->on_fire3) && !p->lava_wet) {
            for (n = 0; n < TR_PLAYER_BUFF_CAP; n++) {
                num89 = p->buff_type[n];
                if (num89 == 24 || num89 == 323)
                    tr_player_del_buff(p, n);
            }
        }
        if (!p->wet) {
            if (p->wet_count == 0) {
                p->wet_count = 10;
                if (!p->shimmering) {
                    if (!flag25) {
                        if (p->shimmer_wet) {
                            rc = splash_shimmer(sim, p, 0);
                            if (rc != TR_TICK_OK)
                                return rc;
                        } else if (p->honey_wet) {
                            rc = splash_enter(sim, p, 0, 1);
                            if (rc != TR_TICK_OK)
                                return rc;
                        } else {
                            rc = splash_enter(sim, p, 0, 0);
                            if (rc != TR_TICK_OK)
                                return rc;
                        }
                    } else {
                        rc = splash_enter(sim, p, 1, 0);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            }
            p->wet = 1;
            if (should_float_in_water(p)) {
                p->velocity.y /= 2.0f;
                if (p->velocity.y > 3.0f)
                    p->velocity.y = 3.0f;
            }
        }
    } else if (p->wet) {
        p->wet = 0;
        if (p->jump > sim->world.player_jump_height / 5 && p->wet_slime == 0)
            p->jump = sim->world.player_jump_height / 5;
        if (p->wet_count == 0) {
            p->wet_count = 10;
            if (!p->shimmering) {
                rc = splash_leave(sim, p);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    if (!flag26)
        p->honey_wet = 0;
    if (!shimmer)
        p->shimmer_wet = 0;
    if (!p->wet) {
        p->lava_wet = 0;
        p->honey_wet = 0;
        p->shimmer_wet = 0;
    }
    if (p->wet_count > 0)
        p->wet_count--;
    if (p->wet_slime > 0)
        p->wet_slime--;

    if (p->wet && p->mount.active) {
        switch (p->mount.type) {
        case 5:
        case 7:
            /* Player.cs:23259-23262. */
            if (p->who_am_i == sim->world.my_player) {
                rc = tr_mount_dismount(sim, p);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            break;
        case 3:
        case 50:
            /* Player.cs:23263-23271. */
            p->wet_slime = 30;
            if (p->velocity.y > 2.0f)
                p->velocity.y *= 0.9f;
            p->velocity.y -= 0.5f;
            if (p->velocity.y < -4.0f)
                p->velocity.y = -4.0f;
            break;
        default:
            break;
        }
    }

    if (expert_mode(sim) && zone_snow(p) && p->wet && !p->lava_wet
        && !p->honey_wet && !p->arctic_diving_gear
        && p->environment_buff_immunity_timer == 0) {
        rc = tr_player_add_buff(sim, p, 46, 150, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_player_lava_honey(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_player_lava_honey_flags(sim, p, slot);
}

int tr_player_honey_collision(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t clipped;
    tr_vec2_t vector2;
    int32_t num;
    int rc;

    /* Player.HoneyCollision Player.cs:19545. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "HoneyCollision missing world tiles Player.cs:19549");
    num = p->on_track ? (p->height - 20) : p->height;
    pos.x = p->position.x;
    pos.y = p->position.y;
    vel.x = p->velocity.x;
    vel.y = p->velocity.y;
    init_collision_ctx(sim, &ctx);
    clipped = tr_collision_tile_collision(&ctx, pos, vel, p->width, num,
                                          p->control_down ? 1 : 0, 0,
                                          tr_f32_to_i32(p->grav_dir));
    sim->world.collision_up = ctx.up ? 1 : 0;
    sim->world.collision_down = ctx.down ? 1 : 0;
    sim->world.collision_stair = ctx.stair ? 1 : 0;
    sim->world.collision_stair_fall = ctx.stair_fall ? 1 : 0;
    sim->world.collision_sloping = ctx.sloping ? 1 : 0;
    p->velocity.x = clipped.x;
    p->velocity.y = clipped.y;
    vector2.x = p->velocity.x * 0.25f;
    vector2.y = p->velocity.y * 0.25f;
    if (p->velocity.x != vel.x)
        vector2.x = p->velocity.x;
    if (p->velocity.y != vel.y)
        vector2.y = p->velocity.y;
    p->position.x += vector2.x;
    p->position.y += vector2.y;
    return tr_player_try_floating_in_fluid(sim, p);
}

int tr_player_shimmer_collision(tr_tick_sim_t *sim, int32_t slot, int fall_through,
                                int ignore_plats, int no_collision)
{
    /* Player.ShimmerCollision Player.cs:19526. */
    tr_tick_player_t *p = NULL;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t vector2;
    int32_t num;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    num = p->on_track ? (p->height - 20) : p->height;
    vel.x = p->velocity.x;
    vel.y = p->velocity.y;
    if (!no_collision) {
        tr_vec2_t clipped;
        if (!sim->ck || !sim->ck->world_owned)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "ShimmerCollision missing world tiles Player.cs:19531");
        pos.x = p->position.x;
        pos.y = p->position.y;
        init_collision_ctx(sim, &ctx);
        clipped = tr_collision_tile_collision(&ctx, pos, vel, p->width, num, fall_through,
                                              ignore_plats, tr_f32_to_i32(p->grav_dir));
        sim->world.collision_up = ctx.up ? 1 : 0;
        sim->world.collision_down = ctx.down ? 1 : 0;
        sim->world.collision_stair = ctx.stair ? 1 : 0;
        sim->world.collision_stair_fall = ctx.stair_fall ? 1 : 0;
        sim->world.collision_sloping = ctx.sloping ? 1 : 0;
        p->velocity.x = clipped.x;
        p->velocity.y = clipped.y;
    }
    vector2.x = p->velocity.x * 0.375f;
    vector2.y = p->velocity.y * 0.375f;
    if (p->velocity.x != vel.x)
        vector2.x = p->velocity.x;
    if (p->velocity.y != vel.y)
        vector2.y = p->velocity.y;
    p->position.x += vector2.x;
    p->position.y += vector2.y;
    if (p->shimmer_immune && !no_collision)
        return tr_player_try_floating_in_fluid(sim, p);
    return TR_TICK_OK;
}

int tr_tick_player_lava_honey(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_lava_honey(sim, slot);
}

int tr_tick_player_honey_collision(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_honey_collision(sim, slot);
}
