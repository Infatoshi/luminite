/* Exact port of Projectile.VanillaAI aiStyle 22 (ProjAIStyleID.IceRod).
 * Oracle: Projectile.cs 19038-19237 inline body. Census ai_styles.json
 * projectile style=22, type 80 IceBlock. Other types fail closed.
 *
 * Dust.NewDust is screen-culled before RNG; SoundEngine is skipped under
 * Main.dedServ. PlaceTile type 127 goes through the worldgen tile core.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style22_types[] = { 80 };

int tr_projectile_style22_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style22_types) / sizeof(k_style22_types[0]); i++) {
        if (k_style22_types[i] == type)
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

static int tile_nactive_at(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static uint8_t tile_liquid_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y) || !w->liquid)
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static uint8_t tile_liquid_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y) || !w->liquid)
        return 0;
    return (uint8_t)(w->liquid[tr_tile_id(w, x, y)].flags & TR_LIQUID_TYPE_MASK);
}

static int in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return tr_worldgen_in_world(x, y, 0, sim->world.max_tiles_x,
                                sim->world.max_tiles_y);
}

/* WorldGen.SolidTile(i, j). Null tile is true; OOB catch is false.
 * WorldGen.cs 51917-51933. */
static int solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t t;
    uint32_t bits;

    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if (!tr_tile_sets_main_tile_solid((int32_t)t)
        || tr_tile_sets_main_tile_solid_top((int32_t)t))
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if (((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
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
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static int dust_sentinel_mul_vel(tr_tick_sim_t *sim, float sx, float sy,
                                 int no_gravity)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    tr_ck_value_t *ng;
    int32_t i;

    /* Dust.NewDust cull returns 6000; later writes still land. Dust.cs 164. */
    if (!sim->ck)
        return TR_TICK_OK;
    f = NULL;
    for (i = 0; i < sim->ck->bin_section[3].field_count; i++) {
        if (sim->ck->bin_section[3].fields[i].name
            && strcmp(sim->ck->bin_section[3].fields[i].name, "Main.dust") == 0) {
            f = &sim->ck->bin_section[3].fields[i];
            break;
        }
    }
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

static int ice_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float vel_mul,
                    int line)
{
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %d",
                                line);
    }
    return dust_sentinel_mul_vel(sim, vel_mul, vel_mul, 1);
}

static int overlap_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                        int nactive_only)
{
    const tr_world_t *w;
    int32_t num184;
    int32_t num185;
    int32_t num186;
    int32_t num187;
    int32_t num188;
    int32_t num189;
    int32_t num190;
    int32_t num191;
    int rc;

    /* Projectile.cs 19052-19079 (ai[1]<0, active) and 19121-19148
     * (flight, nactive). */
    w = &sim->ck->world;
    num184 = tr_f32_to_i32(proj->position.x / 16.0f) - 1;
    num185 = tr_f32_to_i32((proj->position.x + (float)proj->width) / 16.0f) + 2;
    num186 = tr_f32_to_i32(proj->position.y / 16.0f) - 1;
    num187 = tr_f32_to_i32((proj->position.y + (float)proj->height) / 16.0f) + 2;
    if (num184 < 0)
        num184 = 0;
    if (num185 > sim->world.max_tiles_x)
        num185 = sim->world.max_tiles_x;
    if (num186 < 0)
        num186 = 0;
    if (num187 > sim->world.max_tiles_y)
        num187 = sim->world.max_tiles_y;
    num188 = tr_f32_to_i32(proj->position.x) + 4;
    num189 = tr_f32_to_i32(proj->position.y) + 4;
    for (num190 = num184; num190 < num185; num190++) {
        for (num191 = num186; num191 < num187; num191++) {
            uint16_t t;
            float vx;
            float vy;
            int live;

            if (nactive_only)
                live = tile_nactive_at(w, num190, num191);
            else
                live = tile_active_at(w, num190, num191);
            if (!live)
                continue;
            t = tile_type_at(w, num190, num191);
            if (t == 127)
                continue;
            if (!tr_tile_sets_main_tile_solid((int32_t)t)
                || tr_tile_sets_main_tile_solid_top((int32_t)t))
                continue;
            vx = (float)(num190 * 16);
            vy = (float)(num191 * 16);
            if ((float)(num188 + 8) > vx && (float)num188 < vx + 16.0f
                && (float)(num189 + 8) > vy && (float)num189 < vy + 16.0f) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

static void nudge_target(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                         int32_t *num209, int32_t *num210)
{
    int32_t x = *num209;
    int32_t y = *num210;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);

    /* Projectile.cs 19168-19200. */
    if (!in_world(sim, x, y) || !solid_tile(sim, x, y))
        return;
    if (fabsf(proj->velocity.x) > fabsf(proj->velocity.y)) {
        if (cy < (float)(y * 16 + 8) && in_world(sim, x, y - 1)
            && !solid_tile(sim, x, y - 1))
            y--;
        else if (in_world(sim, x, y + 1) && !solid_tile(sim, x, y + 1))
            y++;
        else if (in_world(sim, x, y - 1) && !solid_tile(sim, x, y - 1))
            y--;
        else if (cx < (float)(x * 16 + 8) && in_world(sim, x - 1, y)
                 && !solid_tile(sim, x - 1, y))
            x--;
        else if (in_world(sim, x + 1, y) && !solid_tile(sim, x + 1, y))
            x++;
        else if (in_world(sim, x - 1, y) && !solid_tile(sim, x - 1, y))
            x--;
    } else if (cx < (float)(x * 16 + 8) && in_world(sim, x - 1, y)
               && !solid_tile(sim, x - 1, y)) {
        x--;
    } else if (in_world(sim, x + 1, y) && !solid_tile(sim, x + 1, y)) {
        x++;
    } else if (in_world(sim, x - 1, y) && !solid_tile(sim, x - 1, y)) {
        x--;
    } else if (cy < (float)(y * 16 + 8) && in_world(sim, x, y - 1)
               && !solid_tile(sim, x, y - 1)) {
        y--;
    } else if (in_world(sim, x, y + 1) && !solid_tile(sim, x, y + 1)) {
        y++;
    } else if (in_world(sim, x, y - 1) && !solid_tile(sim, x, y - 1)) {
        y--;
    }
    *num209 = x;
    *num210 = y;
}

int tr_projectile_ai_style_022(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_world_t *w;
    int rc;
    int32_t num196;
    int32_t num197;
    int32_t num206;
    int32_t num207;
    int32_t num209;
    int32_t num210;
    int32_t num211;
    int32_t num212;
    int flag8;
    int placed;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 22 has no sim");
    if (!tr_projectile_style22_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 22 type=%d Projectile.cs 19038",
                                (int)proj->type);
    }
    w = &sim->ck->world;

    /* Projectile.cs 19039-19040. */
    if (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f)
        proj->alpha = 255;

    if (proj->ai[1] < 0.0f) {
        /* Projectile.cs 19043-19086. */
        if (proj->time_left > 60)
            proj->time_left = 60;
        if (proj->velocity.x > 0.0f)
            proj->rotation += 0.3f;
        else
            proj->rotation -= 0.3f;
        rc = overlap_kill(sim, proj, 0);
        if (rc != TR_TICK_OK)
            return rc;
        rc = ice_dust(sim, proj, 0.3f, 19082);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    if (proj->ai[0] < 0.0f) {
        /* Projectile.cs 19089-19118. Dust skipped under screen cull;
         * Main.rand.Next(30) only runs on the else-if arm. */
        if (proj->ai[0] == -1.0f) {
            int i;
            for (i = 0; i < 10; i++) {
                rc = ice_dust(sim, proj, 1.3f, 19092);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (tr_rng_next_max(&sim->main_rand, 30, 19098u) == 0) {
            rc = ice_dust(sim, proj, 0.2f, 19099);
            if (rc != TR_TICK_OK)
                return rc;
        }
        num196 = tr_f32_to_i32(proj->position.x) / 16;
        num197 = tr_f32_to_i32(proj->position.y) / 16;
        if (!tile_in_world(w, num196, num197) || !tile_active_at(w, num196, num197)) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->ai[0] -= 1.0f;
        if (proj->ai[0] <= -900.0f
            && (sim->world.my_player == proj->owner || sim->world.net_mode == 2)
            && tile_in_world(w, num196, num197)
            && tile_active_at(w, num196, num197)
            && tile_type_at(w, num196, num197) == 127) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 22 KillTile 127 Projectile.cs 19111");
        }
        return TR_TICK_OK;
    }

    rc = overlap_kill(sim, proj, 1);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 19151. */
    if (proj->lava_wet) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    num206 = tr_f32_to_i32((proj->position.x + (float)(proj->width / 2)) / 16.0f);
    num207 = tr_f32_to_i32((proj->position.y + (float)(proj->height / 2)) / 16.0f);
    if (in_world(sim, num206, num207) && tile_in_world(w, num206, num207)
        && tile_liquid_at(w, num206, num207) > 0
        && tile_liquid_type_at(w, num206, num207) == (uint8_t)TR_LIQUID_SHIMMER) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 19159. */
    if (!proj->active)
        return TR_TICK_OK;

    rc = ice_dust(sim, proj, 0.3f, 19162);
    if (rc != TR_TICK_OK)
        return rc;

    num209 = tr_f32_to_i32(proj->ai[0]);
    num210 = tr_f32_to_i32(proj->ai[1]);
    nudge_target(sim, proj, &num209, &num210);

    if (proj->velocity.x > 0.0f)
        proj->rotation += 0.3f;
    else
        proj->rotation -= 0.3f;

    /* Projectile.cs 19208. */
    if (sim->world.my_player != proj->owner)
        return TR_TICK_OK;

    num211 = tr_f32_to_i32((proj->position.x + (float)(proj->width / 2)) / 16.0f);
    num212 = tr_f32_to_i32((proj->position.y + (float)(proj->height / 2)) / 16.0f);
    flag8 = 0;
    if (num211 == num209 && num212 == num210)
        flag8 = 1;
    if (((proj->velocity.x <= 0.0f && num211 <= num209)
         || (proj->velocity.x >= 0.0f && num211 >= num209))
        && ((proj->velocity.y <= 0.0f && num212 <= num210)
            || (proj->velocity.y >= 0.0f && num212 >= num210)))
        flag8 = 1;
    if (!flag8)
        return TR_TICK_OK;

    /* Projectile.cs 19223. mute false, forced false, plr = owner. */
    tr_tick_dirty_bind(sim);
    rc = tr_tick_place_tile_result(sim, num209, num210, 127, 0, 0,
                                   proj->owner, 0, &placed);
    tr_tick_dirty_unbind();
    if (rc != TR_TICK_OK)
        return rc;
    if (placed) {
        proj->damage = 0;
        proj->ai[0] = -1.0f;
        proj->velocity.x *= 0.0f;
        proj->velocity.y *= 0.0f;
        proj->alpha = 255;
        proj->position.x = (float)(num209 * 16);
        proj->position.y = (float)(num210 * 16);
        proj->net_update = 1;
    } else {
        proj->ai[1] = -1.0f;
    }
    return TR_TICK_OK;
}
