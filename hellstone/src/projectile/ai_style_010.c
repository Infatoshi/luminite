/* Exact port of Projectile.AI_010 for falling sand / dungeon debris.
 * Oracle: Projectile.cs 18120-18122 dispatch, body 41243-41434.
 * Census ai_styles.json projectile style=10.
 *
 * Supported types: 17, 31, 39, 40, 42, 56, 65, 67, 68, 71, 109, 179, 241,
 * 354, 411, 412, 413, 414, 736, 737, 738, 812. Unknown types fail closed.
 * Dust.NewDust screen-culls before RNG (Dust.cs 161-165); SoundEngine is
 * skipped under Main.dedServ. Types 736-738 (falling cracked bricks):
 * pf-cracked.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/tick_worldgen.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include "terraria/npc/combat.h"
#include <math.h>
#include <string.h>

static const int32_t k_style10_types[] = {
    17, 31, 39, 40, 42, 56, 65, 67, 68, 71, 109, 179, 241, 354,
    411, 412, 413, 414, 736, 737, 738, 812
};

int tr_projectile_style10_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style10_types) / sizeof(k_style10_types[0]); i++) {
        if (k_style10_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    return tr_ck_section_field_fast(sec, name);
}

static int dust_sentinel_mul_vel(tr_tick_sim_t *sim, float sx, float sy,
                                 int no_gravity)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    tr_ck_value_t *ng;

    /* Dust.NewDust cull returns 6000; later writes still land. Dust.cs 164. */
    if (!sim->ck)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    if (f->value.n < 6001)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[6000];
    if (no_gravity) {
        ng = ck_obj_field(obj, "noGravity");
        if (ng && ng->kind == TR_CK_KIND_BOOL)
            ng->b = 1u;
    }
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= sx;
        vel->u.vec2.y *= sy;
    }
    return TR_TICK_OK;
}

static int dust_sentinel_sub_vel(tr_tick_sim_t *sim, float dx, float dy,
                                 int no_gravity)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    tr_ck_value_t *ng;

    if (!sim->ck)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    if (f->value.n < 6001)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[6000];
    if (no_gravity) {
        ng = ck_obj_field(obj, "noGravity");
        if (ng && ng->kind == TR_CK_KIND_BOOL)
            ng->b = 1u;
    }
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x -= dx;
        vel->u.vec2.y -= dy;
    }
    return TR_TICK_OK;
}

static int style10_dust_next2(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              uint32_t site, int32_t dtype, float speed_y,
                              int both)
{
    int32_t ds = 6000;
    int rc;

    /* Projectile.cs 41244-41311. Next(2) always runs; Dust.NewDust culls
     * off-screen to slot 6000, which still takes the velocity write. */
    if (tr_rng_next_max(&sim->main_rand, 2, site) != 0)
        return TR_TICK_OK;
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                         proj->height, dtype, 0.0f, speed_y, 0, 0, 0, 0, 0, 1.0f,
                         &ds);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_dust_scale_velocity(sim, ds, 0.4f, both ? 0.4f : 1.0f);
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

static uint32_t tile_bits_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].bits;
}

static int tile_top_slope_at(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t slope;

    /* Tile.topSlope. Tile.cs 342-348. slope() == 1 or 2. */
    slope = (tile_bits_at(w, x, y) & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT;
    return slope == 1u || slope == 2u;
}

static int overlap_break_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_world_t *w;
    int32_t i;
    int32_t j;
    int32_t i0;
    int32_t i1;
    int32_t j0;
    int32_t j1;
    uint16_t t;

    /* Projectile.cs 41394-41416. owner == myPlayer && tileCollide. */
    if (proj->owner != sim->world.my_player || !proj->tile_collide)
        return TR_TICK_OK;
    w = &sim->ck->world;
    /* C# re-reads position in both loop headers each pass; SlopeTile moves
     * position.Y up 16 inside the loop. */
    (void)i1;
    (void)j1;
    i0 = tr_f32_to_i32(proj->position.x / 16.0f);
    for (i = i0; i <= tr_f32_to_i32((proj->position.x + (float)proj->width) / 16.0f); i++) {
        j0 = tr_f32_to_i32(proj->position.y / 16.0f);
        for (j = j0; j <= tr_f32_to_i32((proj->position.y + (float)proj->height) / 16.0f); j++) {
            if (!tr_worldgen_in_world(i, j, 0, sim->world.max_tiles_x,
                                      sim->world.max_tiles_y))
                continue;
            if (!tile_in_world(w, i, j) || !tile_active_at(w, i, j))
                continue;
            t = tile_type_at(w, i, j);
            if ((t >= 185 && t <= 187) || t == 165 || t == 12 || t == 665
                || t == 639 || t == 105 || t == 178) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_010 KillTile type=%d Projectile.cs 41405",
                                        (int)t);
            }
            if (tile_top_slope_at(w, i, j)
                && !tr_tile_sets_platforms((int32_t)t)) {
                /* WorldGen.SlopeTile(i, j) flattens it. Projectile.cs 41408-41412. */
                int rc = tr_tick_slope_tile(sim, i, j);

                if (rc != TR_TICK_OK)
                    return rc;
                proj->position.y -= 16.0f;
            }
        }
    }
    return TR_TICK_OK;
}

static int style10_ai_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t t = proj->type;

    /* Projectile.cs 41245-41322. Exclusive if/else-if chain. */
    if (t == 31 && proj->ai[0] != 2.0f) {
        return style10_dust_next2(sim, proj, 41246u, 32, proj->velocity.y / 2.0f, 0);
    } else if (t == 39) {
        return style10_dust_next2(sim, proj, 41252u, 38, proj->velocity.y / 2.0f, 0);
    } else if (t >= 411 && t <= 414) {
        if (tr_rng_next_max(&sim->main_rand, 3, 41258u) != 0)
            return TR_TICK_OK;
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_010 Dust.NewDust on-screen Projectile.cs 41266");
        }
        return dust_sentinel_sub_vel(sim, proj->velocity.x * 0.5f,
                                     proj->velocity.y * 0.5f, 1);
    } else if (t == 40) {
        return style10_dust_next2(sim, proj, 41272u, 36, proj->velocity.y / 2.0f, 1);
    } else if (t == 42 || t == 31) {
        return style10_dust_next2(sim, proj, 41278u, 32, 0.0f, 0);
    } else if (t == 56 || t == 65) {
        return style10_dust_next2(sim, proj, 41284u, 14, 0.0f, 0);
    } else if (t == 67 || t == 68) {
        return style10_dust_next2(sim, proj, 41290u, 51, 0.0f, 0);
    } else if (t == 71) {
        return style10_dust_next2(sim, proj, 41296u, 53, 0.0f, 0);
    } else if (t == 179) {
        return style10_dust_next2(sim, proj, 41302u, 149, 0.0f, 0);
    } else if (t == 241 || t == 354) {
        return style10_dust_next2(sim, proj, 41308u, 36, 0.0f, 0);
    } else if (t >= 736 && t <= 738) {
        /* Projectile.cs 41313-41318. */
        if (tr_rng_next_max(&sim->main_rand, 40, 41314u) == 0) {
            int32_t ds = 6000;
            float vx, vy;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, t - 736 + 275, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                                     1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy) == TR_TICK_OK) {
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          vx * 0.5f + proj->velocity.x * 0.5f,
                                          vy * 0.5f + proj->velocity.y * 0.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    } else if (t != 109) {
        if (tr_rng_next_max(&sim->main_rand, 20, 41320u) != 0)
            return TR_TICK_OK;
        {
            int32_t ds = 6000;

            /* Projectile.cs 41321: no post-write. */
            return tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                   proj->width, proj->height, 0, 0.0f, 0.0f, 0,
                                   0, 0, 0, 0, 1.0f, &ds);
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_010_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int n;
    int rc;
    int32_t t;

    /* Projectile.Kill visuals. Projectile.cs 55246-55314. Sound skipped
     * under Main.dedServ. Types without a visual arm are a no-op. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_010 Kill has no sim");
    t = proj->type;
    if (t == 17 || t == 31 || t == 42) {
        /* Projectile.cs 55246-55258: five dusts (0 for 17, 32 for sand
         * balls with velocity * 0.6). */
        for (n = 0; n < 5; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                 proj->width, proj->height, t == 17 ? 0 : 32,
                                 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK && t != 17)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.6f, 0.6f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (t == 39 || t == 71 || t == 179 || t == 40 || t == 109) {
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Kill Dust.NewDust on-screen Projectile.cs 55255");
        }
        for (n = 0; n < 5; n++) {
            rc = dust_sentinel_mul_vel(sim, 0.6f, 0.6f, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (t >= 411 && t <= 414) {
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Kill Dust.NewDust on-screen Projectile.cs 55269");
        }
        for (n = 0; n < 5; n++) {
            rc = dust_sentinel_sub_vel(sim, proj->velocity.x * 0.5f,
                                       proj->velocity.y * 0.5f, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_010(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int rc;
    int32_t owner;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_010 has no sim");
    if (!tr_projectile_style10_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_010 type=%d Projectile.cs 41243",
                                (int)proj->type);
    }

    rc = style10_ai_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->type >= 736 && proj->type <= 738) {
        /* Projectile.cs 41324-41331. */
        if (proj->local_ai[0] == 0.0f) {
            proj->frame = tr_rng_next_max(&sim->main_rand, 3, 41326u);
            proj->scale = 1.0f - (float)tr_rng_next_max(&sim->main_rand, 30, 41327u) * 0.01f;
        }
        proj->local_ai[0] += 1.0f;
    }

    /* Projectile.cs 41333-41334. */
    proj->tile_collide = 1;
    proj->local_ai[1] = 0.0f;

    owner = proj->owner;
    if (sim->world.my_player == owner && proj->ai[0] == 0.0f) {
        /* Projectile.cs 41335-41369. */
        proj->tile_collide = 0;
        if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_010 hold owner=%d Projectile.cs 41337",
                                    (int)owner);
        }
        pl = &sim->players[owner];
        if (pl->channel && (proj->type < 736 || proj->type > 738)
            && proj->type != 40) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_010 channel hold Projectile.cs 41337");
        }
        proj->ai[0] = 1.0f;
        proj->net_update = 1;
    }

    if (proj->ai[0] == 1.0f && proj->type != 109) {
        /* Projectile.cs 41372-41382. */
        if (proj->type == 42 || proj->type == 65 || proj->type == 68
            || proj->type == 354) {
            proj->ai[1] += 1.0f;
            if (proj->ai[1] >= 60.0f) {
                proj->ai[1] = 60.0f;
                proj->velocity.y += 0.2f;
            }
        } else {
            proj->velocity.y += 0.41f;
        }
    } else if (proj->ai[0] == 2.0f && proj->type != 109) {
        /* Projectile.cs 41384-41391. Antlion sand. */
        proj->velocity.y += 0.2f;
        if ((double)proj->velocity.x < -0.04)
            proj->velocity.x += 0.04f;
        else if ((double)proj->velocity.x > 0.04)
            proj->velocity.x -= 0.04f;
        else
            proj->velocity.x = 0.0f;
    }

    rc = overlap_break_tiles(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 41418-41433. */
    if (proj->type >= 736 && proj->type <= 738) {
        if (proj->frame == 0)
            proj->rotation -= 0.1f;
        else if (proj->frame == 1)
            proj->rotation += 0.1f;
        else
            proj->rotation += 0.15f;
        if (proj->velocity.y > 10.0f)
            proj->velocity.y = 10.0f;
        return TR_TICK_OK;
    }
    proj->rotation += 0.1f;
    if (proj->velocity.y > 10.0f)
        proj->velocity.y = 10.0f;
    return TR_TICK_OK;
}
