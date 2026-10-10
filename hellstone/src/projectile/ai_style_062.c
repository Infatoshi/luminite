/* Exact port of Projectile.AI_062 (hornet-style minions).
 * Oracle: Projectile.cs 22232-22233 dispatch, body 46537-47432.
 * Census types: 373 Hornet, 375 Imp, 407 Tempest, 423 UFO, 613 Stardust Cell.
 * Type 963 Abigail and any other style-62 id fail closed.
 *
 * Dust.NewDust screen-culls before its own RNG (Dust.cs 161-165); writes after
 * a culled call land on Main.dust[6000]. Lighting.AddLight and PlaySound are
 * skipped under Main.dedServ. NewProjectile uses src/projectile/projectile_new.c.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style62_types[] = { 373, 375, 407, 423, 613, 963 };

int tr_projectile_style62_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style62_types) / sizeof(k_style62_types[0]); i++) {
        if (k_style62_types[i] == type)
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
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any NewDust RNG. */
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_dummy_post_minion(tr_tick_sim_t *sim, float vel_mul)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity");
    v->u.vec2.x *= vel_mul;
    v->u.vec2.y *= vel_mul;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity");
    v->b = 1;
    v = ck_obj_field(slot, "noLight");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noLight");
    v->b = 1;
    return TR_TICK_OK;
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

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static float vec_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static float vec_length(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static int vec_is_zero(tr_tick_vec2_t v)
{
    return v.x == 0.0f && v.y == 0.0f;
}

static int vec_has_nans(tr_tick_vec2_t v)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(v.x))
        return isnan(v.y) ? 1 : 0;
    return 1;
}

static tr_tick_vec2_t vec_safe_normalize(tr_tick_vec2_t v, tr_tick_vec2_t def)
{
    /* Utils.SafeNormalize -> Vector2.Normalize. FNA Vector2.cs 712-717. */
    float val;
    tr_tick_vec2_t o;
    if (vec_is_zero(v) || vec_has_nans(v))
        return def;
    val = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    o.x = v.x * val;
    o.y = v.y * val;
    return o;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73495. */
    if (npc->active && npc->chaseable && npc->life_max > 5
        && !npc->dont_take_damage && !npc->friendly)
        return !npc->immortal ? 1 : 0;
    return 0;
}

static void fill_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int can_hit_line(tr_tick_sim_t *sim,
                        tr_tick_vec2_t a, int32_t aw, int32_t ah,
                        tr_tick_vec2_t b, int32_t bw, int32_t bh)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    return tr_collision_can_hit_line(&cq, a.x, a.y, aw, ah, b.x, b.y, bw, bh);
}

static int solid_collision(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                           int32_t w, int32_t h)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t p;
    fill_ctx(sim, &ctx);
    p.x = pos.x;
    p.y = pos.y;
    return tr_collision_solid_collision(&ctx, p, w, h);
}

static int tile_blocks_hover(tr_tick_sim_t *sim, int32_t tx, int32_t ty)
{
    const tr_world_t *w;
    uint16_t t;

    /* Projectile.cs 46924-46929 / 46957-46962. tile != null && active &&
     * tileSolid && !tileSolidTop. OOB is a null tile. */
    w = &sim->ck->world;
    if (!tile_in_world(w, tx, ty))
        return 0;
    if (!tile_active_at(w, tx, ty))
        return 0;
    t = tile_type_at(w, tx, ty);
    if (t >= 699)
        return 0;
    if (!sim->world.tile_solid[t])
        return 0;
    if (sim->world.tile_solid_top[t])
        return 0;
    return 1;
}

static tr_tick_player_t *owner_player(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    int32_t owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[owner];
}

static int minion_keep_alive(tr_tick_player_t *pl, uint8_t *flag, int32_t *time_left)
{
    /* Player.dead clears the minion flag; a live flag refreshes timeLeft. */
    if (pl->dead)
        *flag = 0;
    if (*flag)
        *time_left = 2;
    return TR_TICK_OK;
}

static int fire_minion_shot(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            tr_tick_vec2_t vel, int32_t shot_type, int32_t ai1_npc,
                            int set_time_left, int recoil)
{
    tr_tick_player_t *pl;
    tr_tick_projectile_t *child;
    tr_tick_vec2_t center;
    int32_t slot;
    int32_t owner;
    int rc;

    /* Projectile.cs 47379-47429. Owner of the shot is Main.myPlayer. */
    owner = sim->world.my_player;
    pl = owner_player(sim, proj);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_062 NewProjectile owner Projectile.cs 47383");
    center = entity_center(proj->position, proj->width, proj->height);
    rc = tr_projectile_new(sim, center.x, center.y, vel.x, vel.y, shot_type,
                           proj->damage, proj->knock_back, owner, 0.0f,
                           (float)ai1_npc, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    child = &sim->projectiles[slot];
    /* Pool whoAmI survives SetDefaults. Projectile.cs 559 does not write it. */
    child->who_am_i = slot;
    /* ApplyStatsFromSource. Projectile.TML.cs 119-160. Parent projectile. */
    child->original_damage = child->damage;
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    /* Player.TryUpdateChannel. Player.cs 43335-43337. */
    if (pl->channel_shot_cache.projectile_type_expected == child->type)
        pl->channel_shot_cache.projectile_index_expected = child->who_am_i;
    if (set_time_left)
        child->time_left = 300;
    child->net_update = 1;
    if (recoil) {
        /* velocity -= v / 3f: FNA Vector2 / float is a reciprocal multiply. */
        proj->velocity.x -= vel.x * (1.0f / 3.0f);
        proj->velocity.y -= vel.y * (1.0f / 3.0f);
    }
    proj->net_update = 1;
    return TR_TICK_OK;
}

static float center_now(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static int can_hit_center(tr_tick_sim_t *sim, tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    /* Collision.CanHit(a, 1, 1, b, 1, 1). */
    tr_collision_query_t cq;

    fill_cq(sim, &cq);
    return tr_collision_can_hit(&cq, a.x, a.y, 1, 1, b.x, b.y, 1, 1);
}

static int abigail_frames(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 47169-47219. frameCounter++ already ran. */
    if (proj->ai[0] >= 2.0f) {
        int32_t num35 = 12;

        if (proj->frame < 8)
            proj->frame_counter = 0;
        proj->frame_counter++;
        proj->frame = proj->frame_counter / num35;
        if (proj->frame > 6) {
            proj->frame_counter = 0;
            proj->frame = 5;
        }
        switch (proj->frame) {
        case 0: case 1: case 2: proj->frame = 8 + proj->frame; break;
        case 3: case 5: case 7: proj->frame = 11; break;
        default: proj->frame = 12; break;
        }
        if (tr_rng_next_max(&sim->main_rand, 2, 47195u) == 0) {
            float num36 = 1.1f + (float)tr_rng_next_double(&sim->main_rand, 47196u) * 0.3f;
            float num37 = 1.4f + (float)tr_rng_next_double(&sim->main_rand, 47197u) * 0.4f;
            /* NextVector2CircularEdge(w * num36, -h * 0.25 * num36). Utils.cs 762-764. */
            float a = 0.0f + 6.2831855f * (float)tr_rng_next_double(&sim->main_rand, 47198u);
            float ex = (float)cos((double)a) * ((float)proj->width * num36);
            float ey = (float)sin((double)a) * ((0.0f - (float)proj->height) * 0.25f * num36);
            float num38 = (float)atan2((double)ey, (double)ex) + (float)3.14159265358979323846 / 2.0f;
            float bx = proj->position.x + (float)(proj->width / 2);
            float by = proj->position.y + (float)proj->height;
            int32_t ds = 6000;
            int rc;
            float c = (float)cos((double)num38), sn = (float)sin((double)num38);

            rc = tr_npc_dust_new(sim, bx + ex, by + ey, 1, 1, 303, 0.0f, 0.0f, 50, 248, 248, 255,
                                 255, num37, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          ex * 0.0125f + (0.0f + (1.0f * c - 0.0f * sn)),
                                          ey * 0.0125f + (0.0f + (1.0f * sn + 0.0f * c)));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        if (proj->frame > 7) {
            proj->frame = 0;
            proj->frame_counter = 0;
        }
        if (proj->frame_counter > 6) {
            proj->frame_counter = 0;
            proj->frame++;
            if (proj->frame > 7)
                proj->frame = 0;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_062(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t zero;
    float num;
    float num2;
    float num3;
    float num4;
    float num5;
    float num10;
    float num11;
    float num12;
    int flag;
    int32_t num13;
    int32_t num21;
    int flag4;
    int flag5;
    int32_t m;
    int32_t n;
    int rc;
    int32_t nproj;

    zero.x = 0.0f;
    zero.y = 0.0f;
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 62 has no sim");
    if (!tr_projectile_style62_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 62 type=%d Projectile.cs 46537",
                                (int)proj->type);
    }
    pl = owner_player(sim, proj);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "unimplemented AI_062 owner=%d Projectile.cs 46545",
                                (int)proj->owner);

    num = 0.0f;
    num2 = 0.0f;
    num3 = 20.0f;
    num4 = 40.0f;
    num5 = 0.69f;
    if (proj->type == 963) {
        /* Abigail. Projectile.cs 46544-46557. */
        minion_keep_alive(pl, &pl->abigail_minion, &proj->time_left);
        proj->original_damage = pl->highest_abigail_counter_original_damage;
        num2 = (float)(pl->owned_projectile_counts[970] - 1);
        num3 = fmaxf(4.0f, 18.0f - num2 * 1.75f);
        num = 1.4f;
        num4 = fmaxf(5.0f, num4 - num2 * 4.0f);
        num5 = fminf(1.0f, num5 + num2 * 0.03f);
    }

    if (proj->type == 423)
        num4 = 5.0f;

    if (proj->type == 373)
        minion_keep_alive(pl, &pl->hornet_minion, &proj->time_left);
    if (proj->type == 375)
        minion_keep_alive(pl, &pl->imp_minion, &proj->time_left);
    if (proj->type == 407)
        minion_keep_alive(pl, &pl->sharknado_minion, &proj->time_left);
    if (proj->type == 423)
        minion_keep_alive(pl, &pl->ufo_minion, &proj->time_left);
    if (proj->type == 613) {
        minion_keep_alive(pl, &pl->stardust_minion, &proj->time_left);
        /* Lighting.AddLight. Projectile.cs 46601. Presentation. */
        if (proj->local_ai[1] > 0.0f)
            proj->local_ai[1] -= 1.0f;
    }

    if (proj->type == 423) {
        if (proj->ai[0] == 2.0f) {
            /* UFO dash. Projectile.cs 46606-46631. */
            proj->ai[1] -= 1.0f;
            proj->tile_collide = 0;
            if (proj->ai[1] > 3.0f) {
                int32_t dt = 220 + tr_rng_next_max(&sim->main_rand, 2, 46610u), ds = 6000;
                rc = tr_npc_dust_new(sim, proj->position.x + (float)(proj->width / 2),
                                         proj->position.y + (float)(proj->height / 2), 0, 0, dt,
                                         proj->velocity.x, proj->velocity.y, 100, 0, 0, 0, 0,
                                         1.0f, &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                             0.5f + (float)tr_rng_next_double(&sim->main_rand,
                                                                              46611u) * 0.3f);
                if (rc == TR_TICK_OK) /* velocity /= 2.5f: reciprocal multiply. */
                    rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f / 2.5f, 1.0f / 2.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_frame_y(sim, ds, 80);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (proj->ai[1] != 0.0f)
                return TR_TICK_OK;
            proj->ai[1] = 30.0f;
            proj->ai[0] = 0.0f;
            proj->velocity.x *= 1.0f / 5.0f;
            proj->velocity.y *= 1.0f / 5.0f;
            proj->velocity.y = 0.0f;
            proj->extra_updates = 0;
            proj->num_updates = 0;
            proj->net_update = 1;
        }
        if (proj->extra_updates > 1)
            proj->extra_updates = 0;
        if (proj->num_updates > 1)
            proj->num_updates = 0;
    }
    if (proj->type == 613) {
        if (proj->ai[0] == 2.0f) {
            /* Stardust Cell dash. Projectile.cs 46640-46710. */
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);
            int32_t k;

            proj->ai[1] -= 1.0f;
            proj->tile_collide = 0;
            if (proj->ai[1] > 3.0f) {
                float num7, num8 = 2.0f;

                if (proj->num_updates < 20) {
                    for (k = 0; k < 3; k++) {
                        int32_t ds = 6000;

                        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                             proj->width, proj->height, 229, 0.0f, 0.0f, 0, 0,
                                             0, 0, 0, 1.0f, &ds);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 3.0f,
                                                          proj->velocity.y * 3.0f);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
                num7 = 2.0f - (float)proj->num_updates / 30.0f;
                if (proj->scale > 0.0f) {
                    for (k = 0; (float)k < num8; k++) {
                        int32_t ds = 6000;
                        double r = (double)((float)proj->num_updates * (3.14159274f / 30.0f)
                                            + (float)proj->who_am_i * (3.14159274f / 4.0f)
                                            + 3.14159274f / 2.0f);
                        float c = (float)cos(r), sn = (float)sin(r);
                        /* UnitY.RotatedBy(r) * (height / 2) - velocity * (j / num8). */
                        float ux = 0.0f + (0.0f * c - 1.0f * sn), uy = 0.0f + (0.0f * sn + 1.0f * c);
                        float hh = (float)(proj->height / 2), f = (float)k / num8;

                        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                             proj->width, proj->height, 229, 0.0f, 0.0f, 0, 0,
                                             0, 0, 0, 1.0f, &ds);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                                      cx + ux * hh - proj->velocity.x * f,
                                                      cy + uy * hh - proj->velocity.y * f);
                        if (rc == TR_TICK_OK) /* velocity / 3f: reciprocal multiply. */
                            rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                                      proj->velocity.x * (1.0f / 3.0f),
                                                      proj->velocity.y * (1.0f / 3.0f));
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", num7 / 2.0f);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_f32(sim, ds, "scale", num7);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            }
            if (proj->ai[1] != 0.0f)
                return TR_TICK_OK;
            proj->ai[1] = 30.0f;
            proj->ai[0] = 0.0f;
            proj->velocity.x *= 1.0f / 5.0f;
            proj->velocity.y *= 1.0f / 5.0f;
            proj->velocity.y = 0.0f;
            proj->extra_updates = 0;
            proj->num_updates = 0;
            proj->net_update = 1;
            for (k = 0; k < 30; k++) {
                /* Two loops of num9 = 15: Center - velocity * 5, then Center. */
                int32_t ds = 6000;
                int first = k < 15;
                float px = first ? cx - proj->velocity.x * 5.0f : cx;
                float py = first ? cy - proj->velocity.y * 5.0f : cy;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 229, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 3.0f,
                                                  proj->velocity.y * 3.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 3, 46687u) != 0) {
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 2.0f);
                    if (rc == TR_TICK_OK) /* velocity /= 8f. */
                        rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f / 8.0f, 1.0f / 8.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            proj->extra_updates = 0;
            proj->num_updates = 0;
        }
        if (proj->extra_updates > 1)
            proj->extra_updates = 0;
        if (proj->num_updates > 1)
            proj->num_updates = 0;
    }

    if (proj->type == 423 && proj->local_ai[0] > 0.0f)
        proj->local_ai[0] -= 1.0f;
    if (proj->type == 613 && proj->local_ai[0] > 0.0f)
        proj->local_ai[0] -= 1.0f;

    num10 = 0.05f;
    num11 = (float)proj->width;
    if (proj->type == 407) {
        num10 = 0.1f;
        num11 *= 2.0f;
    }

    nproj = sim->projectile_count;
    if (nproj > 1000)
        nproj = 1000;
    if (nproj > TR_TICK_SIM_PROJECTILE_CAP)
        nproj = TR_TICK_SIM_PROJECTILE_CAP;
    for (m = 0; m < 1000 && m < nproj; m++) {
        tr_tick_projectile_t *other = &sim->projectiles[m];
        if (m != proj->who_am_i && other->active && other->owner == proj->owner
            && other->type == proj->type
            && fabsf(proj->position.x - other->position.x)
                   + fabsf(proj->position.y - other->position.y) < num11) {
            if (proj->position.x < other->position.x)
                proj->velocity.x -= num10;
            else
                proj->velocity.x += num10;
            if (proj->position.y < other->position.y)
                proj->velocity.y -= num10;
            else
                proj->velocity.y += num10;
        }
    }

    vector = proj->position;
    num12 = 400.0f;
    if (proj->type == 423)
        num12 = 300.0f;
    if (proj->type == 613)
        num12 = 300.0f;
    num12 = 2000.0f;
    if (proj->type == 963)
        num12 = 700.0f;
    flag = 0;
    num13 = -1;
    proj->tile_collide = 1;
    if (proj->type == 963)
        proj->tile_collide = 0;
    center = entity_center(proj->position, proj->width, proj->height);

    if (proj->type == 407) {
        proj->tile_collide = 0;
        if (solid_collision(sim, proj->position, proj->width, proj->height)) {
            proj->alpha += 20;
            if (proj->alpha > 150)
                proj->alpha = 150;
        } else {
            proj->alpha -= 50;
            if (proj->alpha < 60)
                proj->alpha = 60;
        }
    }

    if (proj->type == 407 || proj->type == 613 || proj->type == 423) {
        tr_tick_vec2_t pcenter = entity_center(pl->position, pl->width, pl->height);
        tr_tick_vec2_t vector2;
        int32_t target;
        vector2.x = 0.5f;
        vector2.y = 0.5f;
        if (proj->type == 423)
            vector2.y = 0.0f;
        target = pl->minion_attack_target_npc;
        if (target >= 0 && target < 200 && target < sim->npc_count) {
            tr_tick_npc_t *tnpc = &sim->npcs[target];
            if (npc_can_be_chased(tnpc)) {
                tr_tick_vec2_t vector3;
                float num14;
                float num15;
                vector3.x = tnpc->position.x + (float)tnpc->width * vector2.x;
                vector3.y = tnpc->position.y + (float)tnpc->height * vector2.y;
                num14 = num12 * 3.0f;
                num15 = vec_dist(vector3, pcenter);
                if (num15 < num14 && !flag
                    && can_hit_line(sim, proj->position, proj->width, proj->height,
                                    tnpc->position, tnpc->width, tnpc->height)) {
                    num12 = num15;
                    vector = vector3;
                    flag = 1;
                    num13 = tnpc->who_am_i;
                }
            }
        }
        if (!flag) {
            int32_t nn = sim->npc_count;
            if (nn > 200)
                nn = 200;
            for (n = 0; n < 200 && n < nn; n++) {
                tr_tick_npc_t *nPC = &sim->npcs[n];
                if (npc_can_be_chased(nPC)) {
                    tr_tick_vec2_t vector4;
                    float num16;
                    vector4.x = nPC->position.x + (float)nPC->width * vector2.x;
                    vector4.y = nPC->position.y + (float)nPC->height * vector2.y;
                    num16 = vec_dist(vector4, pcenter);
                    if (!(num16 >= num12)
                        && can_hit_line(sim, proj->position, proj->width,
                                        proj->height, nPC->position, nPC->width,
                                        nPC->height)) {
                        num12 = num16;
                        vector = vector4;
                        flag = 1;
                        num13 = n;
                    }
                }
            }
        }
    } else {
        int32_t target = pl->minion_attack_target_npc;
        if (target >= 0 && target < 200 && target < sim->npc_count) {
            tr_tick_npc_t *tnpc = &sim->npcs[target];
            if (npc_can_be_chased(tnpc)) {
                tr_tick_vec2_t tcenter = entity_center(tnpc->position, tnpc->width,
                                                       tnpc->height);
                float num17 = vec_dist(tcenter, center);
                float num18 = num12 * 3.0f;
                if (num17 < num18 && !flag) {
                    if (proj->type != 963
                            ? can_hit_line(sim, proj->position, proj->width, proj->height,
                                           tnpc->position, tnpc->width, tnpc->height)
                            : can_hit_center(sim, center, tcenter)) {
                        num12 = num17;
                        vector = tcenter;
                        flag = 1;
                        num13 = tnpc->who_am_i;
                    }
                }
            }
        }
        if (!flag) {
            int32_t nn = sim->npc_count;
            if (nn > 200)
                nn = 200;
            for (n = 0; n < 200 && n < nn; n++) {
                tr_tick_npc_t *nPC2 = &sim->npcs[n];
                float num20;
                tr_tick_vec2_t tcenter;
                if (!npc_can_be_chased(nPC2))
                    continue;
                tcenter = entity_center(nPC2->position, nPC2->width, nPC2->height);
                num20 = vec_dist(tcenter, center);
                if (!(num20 >= num12)) {
                    if (proj->type != 963
                            ? can_hit_line(sim, proj->position, proj->width, proj->height,
                                           nPC2->position, nPC2->width, nPC2->height)
                            : can_hit_center(sim, center, tcenter)) {
                        num12 = num20;
                        vector = tcenter;
                        flag = 1;
                        num13 = n;
                    }
                }
            }
        }
    }

    num21 = 500;
    if (proj->type == 963)
        num21 = 800;
    if (flag)
        num21 = 1000;
    if (flag && proj->type == 423)
        num21 = 1200;
    if (flag && proj->type == 613)
        num21 = 1350;

    {
        tr_tick_vec2_t pcenter = entity_center(pl->position, pl->width, pl->height);
        if (vec_dist(pcenter, center) > (float)num21) {
            proj->ai[0] = 1.0f;
            proj->net_update = 1;
        }
    }

    if (proj->ai[0] == 1.0f)
        proj->tile_collide = 0;

    flag4 = proj->type == 963;
    if (flag4) {
        /* Projectile.cs 46876-46884. Utils.Clamp. */
        if (proj->ai[0] <= 1.0f && proj->local_ai[1] <= 0.0f) {
            proj->local_ai[1] = -1.0f;
        } else {
            float v = proj->local_ai[1] + 0.05f;

            proj->local_ai[1] = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
            if (proj->local_ai[1] == 1.0f)
                proj->local_ai[1] = -1.0f;
        }
    }
    if (proj->type == 963 && vec_length(proj->velocity) > 0.1f)
        (void)tr_rng_next_max(&sim->main_rand, 1500, 46887u); /* AbigailCry sound. */

    flag5 = 0;
    if (proj->type == 423 || proj->type == 407)
        flag5 = 1;

    if (proj->ai[0] >= 2.0f) {
        proj->ai[0] += 1.0f;
        if (flag4)
            proj->local_ai[1] = proj->ai[0] / num4;
        if (!flag)
            proj->ai[0] += 1.0f;
        if (proj->ai[0] > num4) {
            proj->ai[0] = 0.0f;
            proj->net_update = 1;
            if (flag && proj->type == 963) {
                float dx = vector.x - center.x, dy = vector.y - center.y;

                if ((float)sqrt((double)(dx * dx + dy * dy)) < 50.0f)
                    proj->ai[0] = 2.0f;
            }
        }
        proj->velocity.x *= num5;
        proj->velocity.y *= num5;
    } else if (flag && (flag5 || proj->ai[0] == 0.0f)) {
        tr_tick_vec2_t v;
        float num22;
        v.x = vector.x - center.x;
        v.y = vector.y - center.y;
        num22 = vec_length(v);
        v = vec_safe_normalize(v, zero);
        if (proj->type == 423) {
            int32_t num23;
            int32_t tx;
            v.x = vector.x;
            v.y = vector.y - 80.0f;
            num23 = tr_f32_to_i32(v.y) / 16;
            if (num23 < 0)
                num23 = 0;
            tx = tr_f32_to_i32(v.x) / 16;
            if (tile_blocks_hover(sim, tx, num23)) {
                v.y += 16.0f;
                if (tile_blocks_hover(sim, tr_f32_to_i32(v.x) / 16,
                                      tr_f32_to_i32(v.y) / 16))
                    v.y += 16.0f;
            }
            v.x -= center.x;
            v.y -= center.y;
            num22 = vec_length(v);
            v = vec_safe_normalize(v, zero);
            if (num22 > 300.0f && num22 <= 800.0f && proj->local_ai[0] == 0.0f) {
                proj->ai[0] = 2.0f;
                proj->ai[1] = (float)tr_f32_to_i32(num22 / 10.0f);
                proj->extra_updates = tr_f32_to_i32(proj->ai[1]);
                proj->velocity.x = v.x * 10.0f;
                proj->velocity.y = v.y * 10.0f;
                proj->local_ai[0] = 60.0f;
                return TR_TICK_OK;
            }
        }
        if (proj->type == 613) {
            tr_tick_vec2_t vector5;
            int32_t num24;
            int32_t tx;
            v = vector;
            vector5.x = center.x - v.x;
            vector5.y = center.y - v.y;
            if (vec_is_zero(vector5)) {
                vector5.x = 0.0f;
                vector5.y = -1.0f;
            }
            vector5 = vec_safe_normalize(vector5, zero);
            v.x += vector5.x * 60.0f;
            v.y += vector5.y * 60.0f;
            num24 = tr_f32_to_i32(v.y) / 16;
            if (num24 < 0)
                num24 = 0;
            tx = tr_f32_to_i32(v.x) / 16;
            if (tile_blocks_hover(sim, tx, num24)) {
                v.y += 16.0f;
                if (tile_blocks_hover(sim, tr_f32_to_i32(v.x) / 16,
                                      tr_f32_to_i32(v.y) / 16))
                    v.y += 16.0f;
            }
            v.x -= center.x;
            v.y -= center.y;
            num22 = vec_length(v);
            v = vec_safe_normalize(v, zero);
            if (num22 > 400.0f && num22 <= 800.0f && proj->local_ai[0] == 0.0f) {
                proj->ai[0] = 2.0f;
                proj->ai[1] = (float)tr_f32_to_i32(num22 / 10.0f);
                proj->extra_updates = tr_f32_to_i32(proj->ai[1]);
                proj->velocity.x = v.x * 10.0f;
                proj->velocity.y = v.y * 10.0f;
                proj->local_ai[0] = 60.0f;
                return TR_TICK_OK;
            }
        }
        if (proj->type == 407) {
            if (num22 > 400.0f) {
                float num25 = 3.0f;
                v.x *= num25;
                v.y *= num25;
                {
                    /* velocity = (velocity * 20f + v) / 21f (Projectile.cs 46982-47128):
                     * FNA Vector2 / float multiplies by 1 / divider. */
                    float inv_div = 1.0f / 21.0f;
                    proj->velocity.x = (proj->velocity.x * 20.0f + v.x) * inv_div;
                    proj->velocity.y = (proj->velocity.y * 20.0f + v.y) * inv_div;
                }
            } else {
                proj->velocity.x *= 0.96f;
                proj->velocity.y *= 0.96f;
            }
        }
        if (num22 > 200.0f) {
            float num26 = 6.0f + num2 * num;
            float num27 = num3 * 2.0f;
            v.x *= num26;
            v.y *= num26;
            proj->velocity.x = (proj->velocity.x * num27 + v.x) / (num27 + 1.0f);
            proj->velocity.y = (proj->velocity.y * num27 + v.y) / (num27 + 1.0f);
        } else if (proj->type == 963) {
            /* Projectile.cs 46996-47007. */
            if (num22 < 50.0f) {
                proj->velocity.x *= 0.5f;
                proj->velocity.y *= 0.5f;
                proj->ai[0] = 2.0f;
                proj->net_update = 1;
            } else {
                float num28 = 4.0f + num2 * num;
                float inv = 1.0f / (num3 + 1.0f);

                v.x *= num28;
                v.y *= num28;
                proj->velocity.x = (proj->velocity.x * num3 + v.x) * inv;
                proj->velocity.y = (proj->velocity.y * num3 + v.y) * inv;
            }
        } else if (proj->type == 423 || proj->type == 613) {
            if (num22 > 70.0f && num22 < 130.0f) {
                float num29 = 7.0f;
                if (num22 < 100.0f)
                    num29 = -3.0f;
                v.x *= num29;
                v.y *= num29;
                {
                    /* velocity = (velocity * 20f + v) / 21f (Projectile.cs 46982-47128):
                     * FNA Vector2 / float multiplies by 1 / divider. */
                    float inv_div = 1.0f / 21.0f;
                    proj->velocity.x = (proj->velocity.x * 20.0f + v.x) * inv_div;
                    proj->velocity.y = (proj->velocity.y * 20.0f + v.y) * inv_div;
                }
                if (fabsf(v.x) > fabsf(v.y))
                    proj->velocity.x = (proj->velocity.x * 10.0f + v.x) / 11.0f;
            } else {
                proj->velocity.x *= 0.97f;
                proj->velocity.y *= 0.97f;
            }
        } else if (proj->type == 375) {
            if (num22 < 150.0f) {
                float num30 = 4.0f;
                v.x *= 0.0f - num30;
                v.y *= 0.0f - num30;
                proj->velocity.x = (proj->velocity.x * 40.0f + v.x) / 41.0f;
                proj->velocity.y = (proj->velocity.y * 40.0f + v.y) / 41.0f;
            } else {
                proj->velocity.x *= 0.97f;
                proj->velocity.y *= 0.97f;
            }
        } else if (proj->velocity.y > -1.0f) {
            proj->velocity.y -= 0.1f;
        }
    } else {
        float num31 = 6.0f;
        tr_tick_vec2_t center2;
        tr_tick_vec2_t v2;
        tr_tick_vec2_t pcenter;
        float num34;
        if (proj->type != 963
            && !can_hit_line(sim, center, 1, 1,
                             entity_center(pl->position, pl->width, pl->height),
                             1, 1))
            proj->ai[0] = 1.0f;
        if (proj->ai[0] == 1.0f)
            num31 = 15.0f;
        if (proj->type == 407)
            num31 = 9.0f;
        if (proj->type == 963)
            num31 *= 0.8f;
        center2 = center;
        pcenter = entity_center(pl->position, pl->width, pl->height);
        v2.x = pcenter.x - center2.x + 0.0f;
        v2.y = pcenter.y - center2.y + -60.0f;
        if (proj->type == 407) {
            v2.x += 0.0f;
            v2.y += 40.0f;
        }
        if (proj->type == 963) {
            v2.x += (float)(-40 * pl->direction);
            v2.y += 40.0f;
        }
        if (proj->type == 375) {
            int32_t num32 = 1;
            int32_t num33;
            proj->ai[1] = 80.0f;
            proj->net_update = 1;
            v2.x = pcenter.x - center2.x;
            v2.y = pcenter.y - center2.y;
            for (num33 = 0; num33 < proj->who_am_i && num33 < nproj; num33++) {
                tr_tick_projectile_t *sib = &sim->projectiles[num33];
                if (sib->active && sib->owner == proj->owner && sib->type == proj->type)
                    num32++;
            }
            v2.x -= (float)(10 * pl->direction);
            v2.x -= (float)(num32 * 40 * pl->direction);
            v2.y -= 10.0f;
        }
        num34 = vec_length(v2);
        if (num34 > 200.0f && num31 < 9.0f)
            num31 = 9.0f;
        if ((proj->type == 423 || proj->type == 407) && num34 > 300.0f
            && num31 < 12.0f)
            num31 = 12.0f;
        if (proj->type == 375)
            num31 = (float)tr_f64_to_i32((double)num31 * 0.75);
        if (num34 < 100.0f && proj->ai[0] == 1.0f
            && !solid_collision(sim, proj->position, proj->width, proj->height)) {
            proj->ai[0] = 0.0f;
            proj->net_update = 1;
        }
        if (num34 > 2000.0f) {
            proj->position.x = pcenter.x - (float)(proj->width / 2);
            proj->position.y = pcenter.y - (float)(proj->width / 2);
        }
        if (proj->type == 375 || proj->type == 963) {
            if (num34 > 10.0f) {
                v2 = vec_safe_normalize(v2, zero);
                if (num34 < 50.0f)
                    num31 /= 2.0f;
                v2.x *= num31;
                v2.y *= num31;
                {
                    /* velocity = (velocity * 20f + v) / 21f (Projectile.cs 46982-47128):
                     * FNA Vector2 / float multiplies by 1 / divider. */
                    float inv_div = 1.0f / 21.0f;
                    proj->velocity.x = (proj->velocity.x * 20.0f + v2.x) * inv_div;
                    proj->velocity.y = (proj->velocity.y * 20.0f + v2.y) * inv_div;
                }
            } else {
                proj->direction = pl->direction;
                proj->velocity.x *= 0.9f;
                proj->velocity.y *= 0.9f;
            }
        } else if (proj->type == 407) {
            if (fabsf(v2.x) > 40.0f || fabsf(v2.y) > 10.0f) {
                v2 = vec_safe_normalize(v2, zero);
                v2.x *= num31;
                v2.y *= num31;
                v2.x *= 1.25f;
                v2.y *= 0.65f;
                {
                    /* velocity = (velocity * 20f + v) / 21f (Projectile.cs 46982-47128):
                     * FNA Vector2 / float multiplies by 1 / divider. */
                    float inv_div = 1.0f / 21.0f;
                    proj->velocity.x = (proj->velocity.x * 20.0f + v2.x) * inv_div;
                    proj->velocity.y = (proj->velocity.y * 20.0f + v2.y) * inv_div;
                }
            } else {
                if (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f) {
                    proj->velocity.x = -0.15f;
                    proj->velocity.y = -0.05f;
                }
                proj->velocity.x *= 1.01f;
                proj->velocity.y *= 1.01f;
            }
        } else if (num34 > 70.0f) {
            v2 = vec_safe_normalize(v2, zero);
            v2.x *= num31;
            v2.y *= num31;
            {
                /* velocity = (velocity * 20f + v) / 21f (Projectile.cs 46982-47128):
                 * FNA Vector2 / float multiplies by 1 / divider. */
                float inv_div = 1.0f / 21.0f;
                proj->velocity.x = (proj->velocity.x * 20.0f + v2.x) * inv_div;
                proj->velocity.y = (proj->velocity.y * 20.0f + v2.y) * inv_div;
            }
        } else {
            if (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f) {
                proj->velocity.x = -0.15f;
                proj->velocity.y = -0.05f;
            }
            proj->velocity.x *= 1.01f;
            proj->velocity.y *= 1.01f;
        }
        if (num34 > 250.0f && (proj->type == 423 || proj->type == 407)) {
            float x = pl->velocity.x;
            float y = pl->velocity.y;
            if ((proj->velocity.x < 0.0f && x >= 0.0f)
                || (proj->velocity.x >= 0.0f && x < 0.0f))
                proj->velocity.x *= 0.95f;
            else
                proj->velocity.x += x * 0.125f;
            if ((proj->velocity.y < 0.0f && y >= 0.0f)
                || (proj->velocity.y >= 0.0f && y < 0.0f))
                proj->velocity.y *= 0.95f;
            else
                proj->velocity.y += y * 0.125f;
            if (vec_length(proj->velocity) > num31) {
                tr_tick_vec2_t nrm = vec_safe_normalize(proj->velocity, zero);
                proj->velocity.x = nrm.x * num31;
                proj->velocity.y = nrm.y * num31;
            }
        }
    }

    proj->rotation = proj->velocity.x * 0.05f;
    proj->frame_counter++;
    if (proj->type == 373) {
        if (proj->frame_counter > 1) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame > 2)
            proj->frame = 0;
    }
    if (proj->type == 963) {
        rc = abigail_frames(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 375) {
        if (proj->frame_counter >= 16)
            proj->frame_counter = 0;
        proj->frame = proj->frame_counter / 4;
        if (proj->ai[1] > 0.0f && proj->ai[1] < 16.0f)
            proj->frame += 4;
        if (tr_rng_next_max(&sim->main_rand, 6, 47231u) == 0) {
            /* Imp fire dust. Projectile.cs 47232-47235. */
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 407) {
        int32_t num41 = 2;
        if (proj->frame_counter >= 6 * num41)
            proj->frame_counter = 0;
        proj->frame = proj->frame_counter / num41;
        if (tr_rng_next_max(&sim->main_rand, 5, 47245u) == 0) {
            if (dust_on_screen(sim, proj->position)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Dust.NewDust on-screen Projectile.cs 47246");
            }
            rc = dust_dummy_post_minion(sim, 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 423 || proj->type == 613) {
        int32_t num43 = 3;
        if (proj->frame_counter >= 4 * num43)
            proj->frame_counter = 0;
        proj->frame = proj->frame_counter / num43;
    }

    if (proj->velocity.x > 0.0f)
        proj->sprite_direction = (proj->direction = -1);
    else if (proj->velocity.x < 0.0f)
        proj->sprite_direction = (proj->direction = 1);
    if (proj->type == 963) {
        /* Projectile.cs 47266-47270. */
        proj->direction *= -1;
        proj->sprite_direction = proj->direction;
        if (!flag && fabsf(proj->velocity.x) < 0.1f)
            proj->sprite_direction =
                entity_center(pl->position, pl->width, pl->height).x > center_now(proj) ? 1 : -1;
    }

    if (proj->type == 373) {
        if (proj->ai[1] > 0.0f)
            proj->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 1, 4, 47274u);
        {
            int32_t num44 = 90;
            if (pl->strong_bees)
                num44 = 70;
            if (proj->ai[1] > (float)num44) {
                proj->ai[1] = 0.0f;
                proj->net_update = 1;
            }
        }
    } else if (proj->type == 375) {
        if (proj->ai[1] > 0.0f) {
            proj->ai[1] += 1.0f;
            if (tr_rng_next_max(&sim->main_rand, 3, 47288u) == 0)
                proj->ai[1] += 1.0f;
        }
        if (proj->ai[1] > 90.0f) {
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
    } else if (proj->type == 407) {
        if (proj->ai[1] > 0.0f) {
            proj->ai[1] += 1.0f;
            if (tr_rng_next_max(&sim->main_rand, 3, 47300u) != 0)
                proj->ai[1] += 1.0f;
        }
        if (proj->ai[1] > 50.0f) {
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
    } else if (proj->type == 423) {
        if (proj->ai[1] > 0.0f) {
            proj->ai[1] += 1.0f;
            if (tr_rng_next_max(&sim->main_rand, 3, 47312u) != 0)
                proj->ai[1] += 1.0f;
        }
        if (proj->ai[1] > 40.0f) {
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
    } else if (proj->type == 613) {
        if (proj->ai[1] > 0.0f) {
            proj->ai[1] += 1.0f;
            if (tr_rng_next_max(&sim->main_rand, 3, 47324u) != 0)
                proj->ai[1] += 1.0f;
        }
        if (proj->ai[1] > 60.0f) {
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
    }

    if (!flag5 && proj->ai[0] != 0.0f)
        return TR_TICK_OK;

    center = entity_center(proj->position, proj->width, proj->height);
    {
        float num45 = 0.0f;
        int32_t num46 = 0;
        if (proj->type == 373) {
            num45 = 10.0f;
            num46 = 374;
        } else if (proj->type == 375) {
            num45 = 11.0f;
            num46 = 376;
        } else if (proj->type == 407) {
            num45 = 20.0f;
            num46 = 408;
        } else if (proj->type == 423) {
            num45 = 4.0f;
            num46 = 433;
        } else if (proj->type == 613) {
            num45 = 14.0f;
            num46 = 614;
        }
        if (!flag)
            return TR_TICK_OK;
        if (proj->type == 375) {
            float dx = vector.x - center.x;
            if (dx > 0.0f)
                proj->sprite_direction = (proj->direction = -1);
            else if (dx < 0.0f)
                proj->sprite_direction = (proj->direction = 1);
        }
        if (proj->type == 407
            && solid_collision(sim, proj->position, proj->width, proj->height))
            return TR_TICK_OK;
        if (proj->type == 423) {
            tr_tick_vec2_t delta;
            float rot;
            float half_pi = (float)(3.14159265358979323846 * 0.5);
            float quarter_pi = (float)(3.14159265358979323846 * 0.25);
            delta.x = vector.x - center.x;
            delta.y = vector.y - center.y;
            rot = (float)atan2((double)delta.y, (double)delta.x);
            if (fabsf(rot - half_pi) > quarter_pi) {
                tr_tick_vec2_t aim;
                aim.x = vector.x - center.x;
                aim.y = vector.y - 80.0f - center.y;
                aim = vec_safe_normalize(aim, zero);
                proj->velocity.x += aim.x;
                proj->velocity.y += aim.y;
            }
            if (!(vec_length(delta) > 400.0f) && proj->ai[1] == 0.0f) {
                tr_tick_vec2_t v3;
                proj->ai[1] += 1.0f;
                if (sim->world.my_player == proj->owner) {
                    v3 = vec_safe_normalize(delta, zero);
                    v3.x *= num45;
                    v3.y *= num45;
                    rc = fire_minion_shot(sim, proj, v3, num46, 0, 0, 0);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        } else if (proj->ai[1] == 0.0f && proj->type == 613) {
            tr_tick_vec2_t delta;
            delta.x = vector.x - center.x;
            delta.y = vector.y - center.y;
            if (vec_length(delta) > 500.0f || proj->ai[1] != 0.0f)
                return TR_TICK_OK;
            proj->ai[1] += 1.0f;
            if (sim->world.my_player == proj->owner) {
                tr_tick_vec2_t v4 = vec_safe_normalize(delta, zero);
                v4.x *= num45;
                v4.y *= num45;
                rc = fire_minion_shot(sim, proj, v4, num46, num13, 1, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            {
                /* Projectile.cs 47404-47418. */
                int32_t num48, num49 = proj->width / 4;

                for (num48 = 0; num48 < 5; num48++) {
                    int32_t ds = 6000;
                    float cx = proj->position.x + (float)(proj->width / 2);
                    float cy = proj->position.y + (float)(proj->height / 2);
                    float dpx = 0.0f, dpy = 0.0f, dvx = 0.0f, dvy = 0.0f, nx = 0.0f, ny = 0.0f, len;

                    /* Discarded ToRotationVector2() * Next(24, 41) / 8f. */
                    (void)tr_rng_next_double(&sim->main_rand, 47406u);
                    (void)tr_rng_next_range(&sim->main_rand, 24, 41, 47406u);
                    rc = tr_npc_dust_new(sim, cx - (float)num49, cy - (float)num49, num49 * 2,
                                         num49 * 2, 88, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "position", &dpx, &dpy);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    dpx -= cx;
                    dpy -= cy;
                    if (!(dpx == 0.0f && dpy == 0.0f) && !isnan(dpx) && !isnan(dpy)) {
                        float inv = 1.0f / (float)sqrt((double)(dpx * dpx + dpy * dpy));

                        nx = dpx * inv;
                        ny = dpy * inv;
                    }
                    len = (float)sqrt((double)(dvx * dvx + dvy * dvy));
                    rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                              cx + nx * (float)num49 * proj->scale - 4.0f,
                                              cy + ny * (float)num49 * proj->scale - 4.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx * len * 2.0f,
                                                  ny * len * 2.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                                 0.7f + (float)tr_rng_next_double(&sim->main_rand,
                                                                                  47417u));
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            return TR_TICK_OK;
        } else if (proj->ai[1] == 0.0f) {
            tr_tick_vec2_t v5;
            v5.x = vector.x - center.x;
            v5.y = vector.y - center.y;
            proj->ai[1] += 1.0f;
            if (sim->world.my_player == proj->owner) {
                v5 = vec_safe_normalize(v5, zero);
                v5.x *= num45;
                v5.y *= num45;
                rc = fire_minion_shot(sim, proj, v5, num46, 0, 1, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}
