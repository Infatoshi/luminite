/* Exact port of Projectile.VanillaAI aiStyle 155 (ProjAIStyleID.SnakeCoil).
 * Oracle: Projectile.cs 28698-28700 dispatch and AI_155_MysticSnakeCoil at
 * 36530-36680. Helpers AI_155_RemoveRope 36682-36693 and AI_155_SpawnRopeIn
 * 36695-36714. Census ai_styles.json projectile style=155 type 754 (Mystic
 * Snake Coil). Unknown types fail closed.
 *
 * Dust.NewDust screen-culls before RNG; SoundEngine is skipped under
 * Main.dedServ. Gore.NewGore is not netMode-2 culled, so SpawnRopeIn stays
 * fail-closed when a type-504 tile is present. PlaceTile 504 goes through
 * the worldgen tile core.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <string.h>

static const int32_t k_style155_types[] = { 754 };

int tr_projectile_style155_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style155_types) / sizeof(k_style155_types[0]); i++) {
        if (k_style155_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_empty_at(const tr_world_t *w, int32_t x, int32_t y)
{
    /* WorldGen.TileEmpty. WorldGen.cs 51871-51876. OOB is empty. */
    uint32_t bits;
    if (!tile_in_world(w, x, y))
        return 1;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 1;
    return (bits & TR_STATE_ACTUATED) != 0;
}

static int in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t fluff)
{
    return tr_worldgen_in_world(x, y, fluff, sim->world.max_tiles_x,
                                sim->world.max_tiles_y);
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, float px, float py)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any NewDust RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    return rect_intersects(tr_f32_to_i32(px), tr_f32_to_i32(py), 10, 10,
                           rx, ry, rw, rh);
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_value_t *dust_dummy(tr_tick_sim_t *sim)
{
    tr_ck_field_t *f;
    int32_t i;

    /* Dust.NewDust cull returns 6000; later writes still land. Dust.cs 164. */
    if (!sim || !sim->ck)
        return NULL;
    f = NULL;
    for (i = 0; i < sim->ck->bin_section[3].field_count; i++) {
        if (sim->ck->bin_section[3].fields[i].name
            && strcmp(sim->ck->bin_section[3].fields[i].name, "Main.dust") == 0) {
            f = &sim->ck->bin_section[3].fields[i];
            break;
        }
    }
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return NULL;
    if (f->value.n < 6001)
        return NULL;
    return &f->value.u.seq.items[6000];
}

static void dummy_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v ? 1u : 0u;
}

static void dummy_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void dummy_mul_vel_x(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2)
        vel->u.vec2.x *= s;
}

static void dummy_set_vel(tr_ck_value_t *obj, float x, float y)
{
    tr_ck_value_t *vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x = x;
        vel->u.vec2.y = y;
    }
}

static void dummy_set_vel_y(tr_ck_value_t *obj, float y)
{
    tr_ck_value_t *vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2)
        vel->u.vec2.y = y;
}

static float dummy_vel_y(tr_ck_value_t *obj)
{
    tr_ck_value_t *vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2)
        return vel->u.vec2.y;
    return 0.0f;
}

static void dummy_add_pos_x(tr_ck_value_t *obj, float dx)
{
    tr_ck_value_t *pos = ck_obj_field(obj, "position");
    if (pos && pos->kind == TR_CK_KIND_VEC2)
        pos->u.vec2.x += dx;
}

static float get_lerp_value(float from, float to, float t)
{
    /* Utils.GetLerpValue clamped: true. Utils.cs 198-218. */
    if (from < to) {
        if (t < from)
            return 0.0f;
        if (t > to)
            return 1.0f;
    } else {
        if (t < to)
            return 1.0f;
        if (t > from)
            return 0.0f;
    }
    return (t - from) / (to - from);
}

static float remap_clamped(float v, float from_min, float from_max,
                           float to_min, float to_max)
{
    /* Utils.Remap clamped default true. Utils.cs 224. */
    float t = get_lerp_value(from_min, from_max, v);
    return to_min + (to_max - to_min) * t;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float rng_next_float_direction(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloatDirection. Utils.cs 755. */
    return rng_next_float(sim, site) * 2.0f - 1.0f;
}

static int clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    /* Utils.Clamp. Utils.cs 116-124. Compare max first. */
    if (v > hi)
        return hi;
    if (v < lo)
        return lo;
    return v;
}

static void coil_column(const tr_tick_projectile_t *proj, int32_t *x,
                        int32_t *end_y, int32_t *start_y)
{
    float cx = proj->position.x + (float)(proj->width / 2);
    int32_t px = tr_f32_to_i32(cx) >> 4;

    /* Center.ToTileCoordinates for X; (int)position.Y/16 and (int)ai[0]/16
     * for the Y pair. Projectile.cs 36592-36594 / 36635-36637. */
    *x = px;
    *end_y = tr_f32_to_i32(proj->position.y) / 16;
    *start_y = tr_f32_to_i32(proj->ai[0]) / 16;
}

static int growth_dust(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                       int burst)
{
    tr_ck_value_t *obj;
    float px = proj->position.x - 6.0f;
    float py = proj->position.y;

    /* Projectile.cs 36558-36569 and 36573-36580. TopLeft + (-6,0), 24x16. */
    if (dust_on_screen(sim, px, py)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %d",
                                burst ? 36559 : 36574);
    }
    obj = dust_dummy(sim);
    /* velocity *= 1f is a no-op. */
    dummy_mul_vel_x(obj, 0.5f);
    dummy_set_vel_y(obj, -3.0f);
    dummy_set_f32(obj, "fadeIn", 1.2f);
    dummy_set_bool(obj, "noGravity", 1);
    if (burst) {
        float mag;
        float vy;

        dummy_add_pos_x(obj, rng_next_float_direction(sim, 36565u) * 8.0f);
        /* RotatedBy(pi/4 * NextFloatDirection * 0) is identity. Projectile.cs 36566. */
        (void)rng_next_float_direction(sim, 36566u);
        mag = rng_next_float_direction(sim, 36566u) * 9.0f;
        dummy_set_vel(obj, 0.0f, -1.0f * mag);
        vy = dummy_vel_y(obj);
        if (vy < 0.0f)
            dummy_set_vel_y(obj, vy * (1.0f + rng_next_float(sim, 36568u) * 3.0f));
    }
    return TR_TICK_OK;
}

static int grown_dust(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    tr_ck_value_t *obj;
    float px = (float)(x * 16 - 6);
    float py = (float)(y * 16);

    /* Projectile.cs 36651-36656. */
    if (dust_on_screen(sim, px, py)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 36651");
    }
    obj = dust_dummy(sim);
    dummy_set_vel(obj, 0.0f, dummy_vel_y(obj));
    dummy_set_f32(obj, "fadeIn", 1.2f);
    dummy_set_bool(obj, "noGravity", 1);
    return TR_TICK_OK;
}

static int spawn_rope_in(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Projectile.AI_155_SpawnRopeIn. Projectile.cs 36695-36714. */
    float vx = (float)(x * 16 + 8), vy = (float)(y * 16 + 8);
    int i;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, 4, 36698u) != 0) {
        int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 36699u);
        int32_t gs = 600;
        float a, k, gx, gy;

        rc = tr_npc_gore_new_slot(sim, vx, vy, 0.0f, 0.0f, gt, 1.0f, &gs);
        if (rc != TR_TICK_OK)
            return rc;
        /* NextVector2Circular(1.5, 0.8): unit(NextFloat * 2pi) * (1.5, 0.8) * NextFloat. */
        a = 0.0f + 6.2831855f * (float)tr_rng_next_double(&sim->main_rand, 36700u);
        gx = (float)cos((double)a) * 1.5f;
        gy = (float)sin((double)a) * 0.8f;
        k = (float)tr_rng_next_double(&sim->main_rand, 36700u);
        gx *= k;
        gy *= k;
        gx += 0.1f * (float)(gx > 0.0f ? 1 : -1);
        rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gx, gy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_set_vec2(sim, gs, "position", vx - 16.0f, vy - 16.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_set_i32(sim, gs, "alpha", 170);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < 5; i++) {
        int32_t ds;

        if (tr_rng_next_max(&sim->main_rand, 8, 36707u) == 0) {
            ds = 6000;
            rc = tr_npc_dust_new(sim, vx - 8.0f, vy - 8.0f, 16, 16, 31, 0.0f, 0.0f, 100, 0, 0, 0,
                                 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.4f, 0.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        ds = 6000;
        rc = tr_npc_dust_new(sim, vx - 8.0f, vy - 8.0f, 16, 16, 27, 0.0f, 0.0f, 100, 0, 0, 0, 0,
                             1.7f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int remove_rope(tr_tick_sim_t *sim, int32_t x, int32_t start_y,
                       int32_t end_y)
{
    const tr_world_t *w;
    int32_t num;
    int rc;

    /* AI_155_RemoveRope. Projectile.cs 36682-36693. netMode 0 skips SendData. */
    w = &sim->ck->world;
    tr_tick_dirty_bind(sim);
    for (num = start_y; num >= end_y; num--) {
        if (!tile_in_world(w, x, num)) {
            tr_tick_dirty_unbind();
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_155_RemoveRope OOB Projectile.cs 36685");
        }
        if (tile_active_at(w, x, num) && tile_type_at(w, x, num) == 504) {
            rc = tr_tick_kill_tile(sim, x, num);
            if (rc != TR_TICK_OK) {
                tr_tick_dirty_unbind();
                return rc;
            }
        }
    }
    tr_tick_dirty_unbind();
    return TR_TICK_OK;
}

static int grown_body(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_world_t *w;
    int32_t x;
    int32_t end_y;
    int32_t start_y;
    int32_t num;
    int rc;

    /* Projectile.cs 36628-36679. */
    proj->alpha = 0;
    coil_column(proj, &x, &end_y, &start_y);
    w = &sim->ck->world;

    if (proj->local_ai[0] == 0.0f) {
        proj->local_ai[0] = 1.0f;
        for (num = start_y; num >= end_y; num--) {
            if (!tile_in_world(w, x, num)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_155 tile OOB Projectile.cs 36642");
            }
            if (tile_active_at(w, x, num) && tile_type_at(w, x, num) == 504) {
                rc = spawn_rope_in(sim, x, num);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else {
        for (num = start_y; num >= end_y; num--) {
            if (!tile_in_world(w, x, num)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_155 tile OOB Projectile.cs 36648");
            }
            if (tile_active_at(w, x, num) && tile_type_at(w, x, num) == 504
                && tr_rng_next_max(&sim->main_rand, 80, 36650u) == 0) {
                rc = grown_dust(sim, x, num);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    if (proj->time_left == 4) {
        for (num = start_y; num >= end_y; num--) {
            if (!tile_in_world(w, x, num)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_155 tile OOB Projectile.cs 36661");
            }
            if (tile_active_at(w, x, num) && tile_type_at(w, x, num) == 504) {
                rc = spawn_rope_in(sim, x, num);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    if (proj->time_left > 4)
        return TR_TICK_OK;

    if (!in_world(sim, x, end_y, 20) || !in_world(sim, x, start_y, 20))
        return tr_projectile_kill(sim, proj);

    if (sim->world.my_player == proj->owner) {
        rc = remove_rope(sim, x, start_y, end_y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return tr_projectile_kill(sim, proj);
}

static int growth_place(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                        int32_t x, int32_t end_y, int32_t start_y)
{
    const tr_world_t *w;
    int32_t num7;
    int32_t num9;
    int flag2;
    int placed;
    int rc;
    uint16_t t;

    /* Projectile.cs 36589-36625. netMode 0 skips SendData. */
    if (sim->world.my_player != proj->owner)
        return TR_TICK_OK;

    w = &sim->ck->world;
    flag2 = (start_y - end_y >= 100);
    if (!in_world(sim, x, end_y, 40) || !in_world(sim, x, start_y, 40))
        flag2 = 1;

    if (!flag2) {
        for (num7 = start_y; num7 >= end_y; num7--) {
            if (!tile_in_world(w, x, num7)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_155 tile OOB Projectile.cs 36601");
            }
            if (tile_active_at(w, x, num7)) {
                t = tile_type_at(w, x, num7);
                if (!tr_tile_sets_main_tile_cut((int32_t)t) && t != 504) {
                    flag2 = 1;
                    break;
                }
            }
        }
    }

    if (!flag2)
        return TR_TICK_OK;

    tr_tick_dirty_bind(sim);
    for (num9 = start_y; num9 > end_y; num9--) {
        int empty;
        int cut;

        if (!tile_in_world(w, x, num9)) {
            tr_tick_dirty_unbind();
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_155 PlaceTile OOB Projectile.cs 36611");
        }
        empty = tile_empty_at(w, x, num9);
        cut = 0;
        if (!empty)
            cut = tr_tile_sets_main_tile_cut((int32_t)tile_type_at(w, x, num9));
        if (empty || cut) {
            placed = 0;
            /* PlaceTile mute false, forced false, plr = owner. Projectile.cs 36612. */
            rc = tr_tick_place_tile_result(sim, x, num9, 504, 0, 0,
                                           proj->owner, 0, &placed);
            if (rc != TR_TICK_OK) {
                tr_tick_dirty_unbind();
                return rc;
            }
        }
    }
    tr_tick_dirty_unbind();

    proj->time_left = 1800;
    proj->ai[1] = 2.0f;
    proj->net_update = 1;
    /* Entity.Top setter. Entity.cs 106-108. */
    proj->position.x = (float)(x * 16 + 8) - (float)(proj->width / 2);
    proj->position.y = (float)(end_y * 16 + 16);
    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_155(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    int32_t i;
    int32_t num5;
    int flag;
    int rc;
    float num4;
    float pcx;
    float ccx;
    int32_t x;
    int32_t end_y;
    int32_t start_y;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 155 has no sim");
    if (!tr_projectile_style155_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 155 type=%d Projectile.cs 36530",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_155 owner=%d Projectile.cs 36532",
                                (int)owner);
    }
    pl = &sim->players[owner];

    /* Projectile.cs 36532-36540. netMode 0 is not client. */
    if (sim->world.net_mode != 1 && !pl->active) {
        coil_column(proj, &x, &end_y, &start_y);
        rc = remove_rope(sim, x, start_y, end_y);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_projectile_kill(sim, proj);
    }

    if (proj->ai[1] == 0.0f) {
        pcx = pl->position.x + (float)(pl->width / 2);
        ccx = proj->position.x + (float)(proj->width / 2);
        /* Projectile.cs 36546. */
        proj->sprite_direction = (pcx > ccx) ? -1 : 1;
        proj->ai[1] = 1.0f;
        proj->velocity.y = -5.0f;
    }

    if (proj->ai[1] == 1.0f) {
        proj->local_ai[1] += 1.0f;
        num4 = remap_clamped(proj->local_ai[1], 15.0f, 30.0f, 0.0f, 1.0f);
        num5 = (proj->local_ai[1] >= 60.0f) ? 1 : 0;
        proj->velocity.y = -3.0f * (1.0f - num4) + (float)(-32 * num5);
        proj->velocity.y = (float)tr_f32_to_i32(proj->velocity.y);

        if (proj->local_ai[1] == 60.0f) {
            for (i = 0; i < 30; i++) {
                rc = growth_dust(sim, proj, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }

        flag = (num4 > 0.0f && num5 <= 0);
        /* Next(6) is always drawn; && !flag gates the dust. Projectile.cs 36573. */
        if ((tr_rng_next_max(&sim->main_rand, 6, 36573u) == 0 || num5 > 0)
            && !flag) {
            rc = growth_dust(sim, proj, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }

        proj->alpha = clamp_i32(proj->alpha - 5, 0, 255);
        proj->frame_counter += 1;
        if (proj->frame_counter >= 12) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame >= 4)
                proj->frame = 0;
        }

        coil_column(proj, &x, &end_y, &start_y);
        rc = growth_place(sim, proj, x, end_y, start_y);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->ai[1] != 2.0f)
        return TR_TICK_OK;
    return grown_body(sim, proj);
}
