/* Exact port of Projectile.VanillaAI aiStyle 45 (ProjAIStyleID.RainCloud).
 * Oracle: Projectile.cs 20901-21026 inline body. Census ai_styles.json
 * projectile style=45 types 237, 238, 239, 243, 244, 245, 264.
 *
 * Kill: 237/243 spawn the parked cloud (238/244) at Projectile.cs 54070-54075;
 * 239/245/264 write culled rain-drop dust at 54016-54053. Sound and lighting
 * are skipped under Main.dedServ. Other style-45 types fail closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style45_types[] = { 237, 238, 239, 243, 244, 245, 264 };

int tr_projectile_style45_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style45_types) / sizeof(k_style45_types[0]); i++) {
        if (k_style45_types[i] == type)
            return 1;
    }
    return 0;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int solid_tiles(tr_tick_sim_t *sim, int32_t start_x, int32_t end_x,
                       int32_t start_y, int32_t end_y)
{
    const tr_world_t *w;
    int32_t i;
    int32_t j;

    /* Collision.SolidTiles. Collision.cs 2472-2496. */
    if (start_x < 0)
        return 1;
    if (end_x >= sim->world.max_tiles_x)
        return 1;
    if (start_y < 0)
        return 1;
    if (end_y >= sim->world.max_tiles_y)
        return 1;
    w = &sim->ck->world;
    for (i = start_x; i < end_x + 1; i++) {
        for (j = start_y; j < end_y + 1; j++) {
            uint16_t t;
            uint32_t bits;
            if (!tile_in_world(w, i, j))
                return 0;
            bits = w->state[tr_tile_id(w, i, j)].bits;
            if ((bits & TR_STATE_ACTIVE) == 0)
                continue;
            if (bits & TR_STATE_ACTUATED)
                continue;
            t = w->tile_type[tr_tile_id(w, i, j)];
            if (!tr_tile_sets_main_tile_solid((int32_t)t))
                continue;
            if (tr_tile_sets_main_tile_solid_top((int32_t)t))
                continue;
            return 1;
        }
    }
    return 0;
}

static int solid_tiles_px(tr_tick_sim_t *sim, float x, float y, int32_t width,
                          int32_t height)
{
    int32_t start_x;
    int32_t end_x;
    int32_t start_y;
    int32_t end_y;

    /* Collision.SolidTiles(Vector2, width, height). Collision.cs 2470. */
    start_x = tr_f32_to_i32(x / 16.0f);
    end_x = tr_f32_to_i32((x + (float)width) / 16.0f);
    start_y = tr_f32_to_i32(y / 16.0f);
    end_y = tr_f32_to_i32((y + (float)height) / 16.0f);
    return solid_tiles(sim, start_x, end_x, start_y, end_y);
}

static int in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.InWorld(x, y). WorldGen.cs 5069-5074. fluff defaults to 0. */
    return tr_worldgen_in_world(x, y, 0, sim->world.max_tiles_x,
                                sim->world.max_tiles_y);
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

static tr_ck_value_t *dummy_dust_obj(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (!sim || !sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return NULL;
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return NULL;
    return &arr->u.seq.items[6000];
}

static int rain_drop_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int no_gravity)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *v;
    tr_tick_vec2_t pos;

    /* Projectile.cs 54016-54053. NewDust is screen-culled before RNG. */
    pos.x = proj->position.x;
    pos.y = proj->position.y + (float)proj->height - 2.0f;
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen type=%d Projectile.cs 54016",
                                (int)proj->type);
    }
    obj = dummy_dust_obj(sim);
    if (!obj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for culled NewDust Dust.cs 165");
    if (no_gravity) {
        v = ck_obj_field(obj, "noGravity");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 54031");
        v->b = 1u;
    }
    v = ck_obj_field(obj, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].position Projectile.cs 54019");
    v->u.vec2.x -= 2.0f;
    v = ck_obj_field(obj, "alpha");
    if (!v || v->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].alpha Projectile.cs 54020");
    v->u.i32 = 38;
    v = ck_obj_field(obj, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs 54022");
    v->u.vec2.x *= 0.1f;
    v->u.vec2.y *= 0.1f;
    v->u.vec2.x += (0.0f - proj->old_velocity.x) * 0.25f;
    v->u.vec2.y += (0.0f - proj->old_velocity.y) * 0.25f;
    v = ck_obj_field(obj, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].scale Projectile.cs 54025");
    v->u.f32 = 0.95f;
    return TR_TICK_OK;
}

static int style45_new_child(tr_tick_sim_t *sim, const tr_tick_projectile_t *parent,
                             float x, float y, float vx, float vy, int32_t type,
                             float knock_back, uint32_t line)
{
    int32_t slot;
    int rc;
    tr_tick_projectile_t *child;

    /* Projectile.NewProjectile. Projectile.cs 9159.
     * GetProjectileSource_FromThis is EntitySource_Parent. Projectile.cs 16486.
     * ApplyStatsFromSource stacks parent crit / armorPenetration. */
    rc = tr_projectile_new(sim, x, y, vx, vy, type, parent->damage, knock_back,
                           parent->owner, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 45 NewProjectile slot %d Projectile.cs %u",
                                (int)slot, line);
    child = &sim->projectiles[slot];
    child->crit += parent->crit;
    child->armor_penetration += parent->armor_penetration;
    child->banner_id_to_respond_to = parent->banner_id_to_respond_to;
    return TR_TICK_OK;
}

int tr_projectile_style45_kill_visuals(tr_tick_sim_t *sim,
                                       tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 45 Kill has no sim");
    if (!tr_projectile_style45_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 45 type=%d Projectile.cs 54016",
                                (int)proj->type);
    }
    if (proj->type == 239) {
        if (proj->velocity.y > 0.0f)
            return rain_drop_dust(sim, proj, 0);
        return TR_TICK_OK;
    }
    if (proj->type == 245) {
        if (proj->velocity.y > 0.0f)
            return rain_drop_dust(sim, proj, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 264) {
        if (proj->velocity.y > 0.0f)
            return rain_drop_dust(sim, proj, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 237 && proj->owner == sim->world.my_player) {
        return style45_new_child(sim, proj, center_x(proj), center_y(proj),
                                 0.0f, 0.0f, 238, proj->knock_back, 54071u);
    }
    if (proj->type == 243 && proj->owner == sim->world.my_player) {
        return style45_new_child(sim, proj, center_x(proj), center_y(proj),
                                 0.0f, 0.0f, 244, proj->knock_back, 54074u);
    }
    return TR_TICK_OK;
}

static int moving_cloud(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num350;
    float num351;
    int flag16;
    int flag17;

    /* Projectile.cs 20903-20930. */
    num350 = proj->ai[0];
    num351 = proj->ai[1];
    if (num350 != 0.0f && num351 != 0.0f) {
        flag16 = 0;
        flag17 = 0;
        if (proj->velocity.x == 0.0f
            || (proj->velocity.x < 0.0f && center_x(proj) < num350)
            || (proj->velocity.x > 0.0f && center_x(proj) > num350)) {
            proj->velocity.x = 0.0f;
            flag16 = 1;
        }
        if (proj->velocity.y == 0.0f
            || (proj->velocity.y < 0.0f && center_y(proj) < num351)
            || (proj->velocity.y > 0.0f && center_y(proj) > num351)) {
            proj->velocity.y = 0.0f;
            flag17 = 1;
        }
        if (proj->owner == sim->world.my_player && flag16 && flag17) {
            int rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* Kill does not return; animation still runs. Projectile.cs 20919-20930. */
    proj->rotation += proj->velocity.x * 0.02f;
    proj->frame_counter++;
    if (proj->frame_counter > 4) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame > 3)
            proj->frame = 0;
    }
    return TR_TICK_OK;
}

static int parked_cloud(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag18;
    int32_t num352;
    int32_t num353;
    int32_t num354;
    int32_t num355;
    float num356;
    int32_t num357;
    int32_t num358;
    int32_t n;
    int rc;

    /* Projectile.cs 20932-21010. */
    flag18 = 1;
    num352 = tr_f32_to_i32(center_x(proj));
    num353 = tr_f32_to_i32(proj->position.y + (float)proj->height);
    if (solid_tiles_px(sim, (float)num352, (float)num353, 2, 20))
        flag18 = 0;

    proj->frame_counter++;
    if (proj->frame_counter > 8) {
        proj->frame_counter = 0;
        proj->frame++;
        if ((!flag18 && proj->frame > 2) || proj->frame > 5)
            proj->frame = 0;
    }

    proj->ai[1] += 1.0f;
    if (proj->type == 244 && proj->ai[1] >= 18000.0f) {
        proj->alpha += 5;
        if (proj->alpha > 255) {
            proj->alpha = 255;
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 238 && proj->ai[1] >= 18000.0f) {
        proj->alpha += 5;
        if (proj->alpha > 255) {
            proj->alpha = 255;
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (flag18) {
        proj->ai[0] += 1.0f;
        if (proj->type == 244) {
            if (proj->ai[0] > 10.0f) {
                proj->ai[0] = 0.0f;
                if (proj->owner == sim->world.my_player) {
                    num352 += tr_rng_next_range(&sim->main_rand, -14, 15, 20968u);
                    rc = style45_new_child(sim, proj, (float)num352, (float)num353,
                                           0.0f, 5.0f, 245, 0.0f, 20969u);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        } else if (proj->ai[0] > 8.0f) {
            proj->ai[0] = 0.0f;
            if (proj->owner == sim->world.my_player) {
                num352 += tr_rng_next_range(&sim->main_rand, -14, 15, 20976u);
                rc = style45_new_child(sim, proj, (float)num352, (float)num353,
                                       0.0f, 5.0f, 239, 0.0f, 20977u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    proj->local_ai[0] += 1.0f;
    if (!(proj->local_ai[0] >= 10.0f))
        return TR_TICK_OK;

    proj->local_ai[0] = 0.0f;
    num354 = 0;
    num355 = 0;
    num356 = 0.0f;
    num357 = proj->type;
    n = sim->projectile_count;
    if (n > 1000)
        n = 1000;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (num358 = 0; num358 < 1000 && num358 < n; num358++) {
        tr_tick_projectile_t *other = &sim->projectiles[num358];
        if (other->active && other->owner == proj->owner && other->type == num357
            && other->ai[1] < 18000.0f) {
            num354++;
            if (other->ai[1] > num356) {
                num355 = num358;
                num356 = other->ai[1];
            }
        }
    }
    if (proj->type == 244) {
        if (num354 > 1) {
            sim->projectiles[num355].net_update = 1;
            sim->projectiles[num355].ai[1] = 18000.0f;
        }
    } else if (num354 > 2) {
        sim->projectiles[num355].net_update = 1;
        sim->projectiles[num355].ai[1] = 18000.0f;
    }
    return TR_TICK_OK;
}

static int rain_drop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num359;
    int32_t num360;
    const tr_world_t *w;

    /* Projectile.cs 21012-21025. */
    num359 = tr_f32_to_i32(center_x(proj) / 16.0f);
    num360 = tr_f32_to_i32((proj->position.y + (float)proj->height) / 16.0f);
    w = &sim->ck->world;
    if (in_world(sim, num359, num360) && tile_in_world(w, num359, num360)
        && tile_liquid_at(w, num359, num360) == 255
        && tile_liquid_type_at(w, num359, num360) == (uint8_t)TR_LIQUID_SHIMMER
        && proj->velocity.y > 0.0f) {
        proj->velocity.y *= -1.0f;
        proj->net_update = 1;
    }
    if (proj->type == 239)
        proj->alpha = 50;
    else if (proj->type == 245)
        proj->alpha = 100;
    else if (proj->type == 264)
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            + 1.57f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_045(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 45 has no sim");
    if (!tr_projectile_style45_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 45 type=%d Projectile.cs 20902",
                                (int)proj->type);
    }
    if (proj->type == 237 || proj->type == 243)
        return moving_cloud(sim, proj);
    if (proj->type == 238 || proj->type == 244)
        return parked_cloud(sim, proj);
    if (proj->type == 239 || proj->type == 245 || proj->type == 264)
        return rain_drop(sim, proj);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented aiStyle 45 type=%d Projectile.cs 20902",
                            (int)proj->type);
}
