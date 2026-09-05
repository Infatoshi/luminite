/* Projectile.Update phase. Census phases.json name=projectile.
 * Oracle: Projectile.cs 12986-13500 (Update), 13510-13616
 * (UpdateEnchantmentVisuals / EmitEnchantmentVisualsAt), VanillaAI at 16716,
 * AI_001 at 38211, HandleMovement at 13654, Kill at 50708.
 */

#include "terraria/projectile/projectile.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum { TR_PROJ_MAX = 1000 };

static int proj_type_ok(int32_t type)
{
    return type >= 0 && type < TR_PROJ_SETS_COUNT;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static int vec_eq(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    return a.x == b.x && a.y == b.y;
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v)
{
    tr_tick_vec2_t z;
    float len;
    z.x = 0.0f;
    z.y = 0.0f;
    if (v.x == 0.0f && v.y == 0.0f)
        return z;
    if (v.x != v.x || v.y != v.y)
        return z;
    len = vec_len(v);
    z.x = v.x / len;
    z.y = v.y / len;
    return z;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_wall_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y) || !w->wall_type)
        return 0;
    return w->wall_type[tr_tile_id(w, x, y)];
}

static int16_t tile_frame_x_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_x;
}

/* Match C# `new Projectile()` field initializers. Projectile.cs 67-418,
 * Entity.cs 21-68. LuminiteTickPhases.cs 289-290 ignoreErrors catch. */
static void construct_new(tr_tick_projectile_t *p)
{
    memset(p, 0, sizeof(*p));
    p->direction = 1;
    p->sprite_direction = 1;
    p->scale = 1.0f;
    p->step_speed = 1.0f;
    p->owner = 255;
    p->owner_hit_check_distance = 1000.0f;
    p->penetrate = 1;
    p->max_penetrate = 1;
    p->proj_u_uid = -1;
    p->local_npc_hit_cooldown = -2;
    p->id_static_npc_hit_cooldown = -1;
    p->name_override = -1;
    p->misc_text = -1;
}

static int vanilla_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.VanillaAI. Projectile.cs 16716. */
    if (proj->ai_style == 1)
        return tr_projectile_ai_style_001(sim, proj);
    if (proj->ai_style == 2)
        return tr_projectile_ai_style_002(sim, proj);
    if (proj->ai_style == 3)
        return tr_projectile_ai_style_003(sim, proj);
    if (proj->ai_style == 10)
        return tr_projectile_ai_style_010(sim, proj);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented VanillaAI aiStyle=%d Projectile.cs 16716",
                            (int)proj->ai_style);
}

static int projectile_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.AI -> ProjectileLoader.ProjectileAI. Projectile.cs 16711,
     * ProjectileLoader.cs 142-157. No mods: PreAI is true, VanillaAI runs. */
    return vanilla_ai(sim, proj);
}

static int emit_enchantment_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;

    /* CombinedHooks.EmitEnchantmentVisualsAt. CombinedHooks.cs 133-139.
     * TryGetOwner uses Main.player[owner]; owner 255 is the dummy slot and
     * is inactive, so PlayerLoader is skipped. ProjectileLoader is a no-op
     * without GlobalProjectile hooks. */

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented EmitEnchantmentVisualsAt owner=%d Projectile.cs 13543",
                                (int)owner);
    pl = &sim->players[owner];

    /* Projectile.cs 13545. frostBurn short-circuits; melee is not read. */
    if (pl->frost_burn) {
        /* melee getter would NRE the same way as 13552. */
        construct_new(proj);
        return TR_TICK_OK;
    }

    /* Projectile.cs 13552: `if (melee && player.magmaStone ...)`.
     * melee -> CountsAsClass(DamageClass.Melee) -> DamageType.Type.
     * Checkpoint restore uses GetUninitializedObject (LuminiteTickCheckpoint.cs
     * 1134); DamageType is an unbound class reference and stays null, so the
     * getter throws. Main.ignoreErrors is true; LuminiteTickPhases.cs 285-291
     * replaces the slot with `new Projectile()`. */
    (void)pl;
    construct_new(proj);
    return TR_TICK_OK;
}

static int update_enchantment_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.UpdateEnchantmentVisuals. Projectile.cs 13510-13533. */
    if (proj->npc_proj)
        return TR_TICK_OK;
    if (!proj_type_ok(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateEnchantmentVisuals type=%d Projectile.cs 13524",
                                (int)proj->type);
    }
    if (tr_proj_sets_is_awhip(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented whip UpdateEnchantmentVisuals Projectile.cs 13524");
    }
    return emit_enchantment_visuals(sim, proj);
}

static int try_cancel_channel(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;

    /* Player.TryCancelChannel. Player.cs 43340-43344. */
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_OK;
    pl = &sim->players[owner];
    if (pl->channel_shot_cache.projectile_type_expected == proj->type
        && pl->channel_shot_cache.projectile_index_expected == proj->who_am_i)
        pl->channel = 0;
    return TR_TICK_OK;
}

static int hit_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Collision.HitTiles. Collision.cs 2100-2136. effectOnly KillTile is
     * dust; Dust.NewDust is culled off-screen before RNG. Special KillTile
     * furniture branches before effectOnly fail closed. */
    const tr_world_t *w;
    int32_t num, num2, num3, num4, i, j;
    tr_tick_vec2_t vector;

    w = &sim->ck->world;
    vector.x = proj->position.x + proj->velocity.x;
    vector.y = proj->position.y + proj->velocity.y;
    num = tr_f32_to_i32(proj->position.x / 16.0f) - 1;
    num2 = tr_f32_to_i32((proj->position.x + (float)proj->width) / 16.0f) + 2;
    num3 = tr_f32_to_i32(proj->position.y / 16.0f) - 1;
    num4 = tr_f32_to_i32((proj->position.y + (float)proj->height) / 16.0f) + 2;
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
            uint16_t t;
            float vx, vy;
            int32_t num5;
            if (!tile_in_world(w, i, j) || !tile_active_at(w, i, j))
                continue;
            if (w->state[tr_tile_id(w, i, j)].bits & TR_STATE_ACTUATED)
                continue;
            t = tile_type_at(w, i, j);
            if (!tr_tile_sets_main_tile_solid((int32_t)t)
                && !(tr_tile_sets_main_tile_solid_top((int32_t)t)
                     && w->state[tr_tile_id(w, i, j)].frame_y == 0))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num5 = 16;
            if (w->state[tr_tile_id(w, i, j)].bits & TR_STATE_HALF_BLOCK) {
                vy += 8.0f;
                num5 -= 8;
            }
            if (vector.x + (float)proj->width < vx || vector.x > vx + 16.0f
                || vector.y + (float)proj->height < vy
                || vector.y > vy + (float)num5)
                continue;
            if (t == 128 || t == 269 || t == 334 || t == 395 || t == 471
                || t == 520 || t == 470 || t == 475) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HitTiles KillTile type=%d Projectile.cs 55113",
                                        (int)t);
            }
            /* WorldGen.KillTile fail+effectOnly: dust only. */
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag;
    int rc;

    /* Projectile.Kill. Projectile.cs 50708-57404. */
    if (!proj->active)
        return TR_TICK_OK;
    if (proj->owner >= 0 && proj->owner < 256
        && proj->identity >= 0 && proj->identity < 1001)
        sim->world.projectile_identity[proj->owner][proj->identity] = -1;
    proj->time_left = 0;
    flag = 1;
    if (proj_type_ok(proj->type)
        && tr_proj_sets_dont_cancel_channel_on_kill(proj->type))
        flag = 0;
    if (proj->owner == sim->world.my_player && flag) {
        rc = try_cancel_channel(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.get_good_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill getGoodWorld Projectile.cs 50728");
    }
    if (proj->type == 14) {
        /* Projectile.cs 55112-55114. Sound skipped under dedServ. */
        rc = hit_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 3 || proj->type == 48) {
        /* Projectile.cs 54789-54793. Sound skipped under dedServ.
         * Dust.NewDust is culled off-screen before RNG. */
    } else if (proj->type != 1 && !tr_projectile_style3_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=%d Projectile.cs 50708",
                                (int)proj->type);
    }
    proj->active = 0;
    return TR_TICK_OK;
}

static int cut_ignore(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t t)
{
    tr_tick_player_t *pl;
    int32_t owner;

    /* Player.GetTileCutIgnorance. Player.cs 37202-37211. */
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tile_sets_tile_cut_ignore_none(t);
    pl = &sim->players[owner];
    if (!proj->trap && pl->dont_hurt_nature)
        return tr_tile_sets_tile_cut_ignore_ignore_dont_hurt_nature(t);
    return tr_tile_sets_tile_cut_ignore_none(t);
}

static int can_cut_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t below;
    uint16_t t;

    /* WorldGen.CanCutTile. WorldGen.cs 65105-65115. */
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y + 1))
        return 0;
    below = tile_type_at(w, x, y + 1);
    if (below == 78 || below == 380 || below == 579)
        return 0;
    t = tile_type_at(w, x, y);
    if (t == 254)
        return tile_frame_x_at(w, x, y) >= 144;
    return 1;
}

static int cut_tiles_at(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                        tr_tick_vec2_t box, int32_t box_w, int32_t box_h)
{
    const tr_world_t *w;
    int32_t num, num2, num3, num4, i, j;

    /* Projectile.CutTilesAt. Projectile.cs 12107-12138. */
    w = &sim->ck->world;
    num = tr_f32_to_i32(box.x / 16.0f);
    num2 = tr_f32_to_i32((box.x + (float)box_w) / 16.0f) + 1;
    num3 = tr_f32_to_i32(box.y / 16.0f);
    num4 = tr_f32_to_i32((box.y + (float)box_h) / 16.0f) + 1;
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
            uint16_t t;
            if (!tile_in_world(w, i, j) || !tile_active_at(w, i, j))
                continue;
            t = tile_type_at(w, i, j);
            if (t >= 699 || !sim->world.tile_cut[t])
                continue;
            if (cut_ignore(sim, proj, (int32_t)t))
                continue;
            if (!can_cut_tile(sim, i, j))
                continue;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented CutTilesAt tile=%d Projectile.cs 12128",
                                    (int)t);
        }
    }
    return TR_TICK_OK;
}

static int can_cut_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.CanCutTiles. Projectile.cs 12140-12148. */
    (void)sim;
    if (proj->ai_style == 45 || proj->ai_style == 137 || proj->ai_style == 92
        || proj->ai_style == 105 || proj->ai_style == 106)
        return 0;
    if (!proj_type_ok(proj->type))
        return 0;
    if (tr_proj_sets_is_agolf_ball(proj->type))
        return 0;
    if (proj->type == 463 || proj->type == 69 || proj->type == 70
        || proj->type == 621 || proj->type == 10 || proj->type == 11
        || proj->type == 379 || proj->type == 407 || proj->type == 476
        || proj->type == 623 || proj->type == 833 || proj->type == 834
        || proj->type == 835 || proj->type == 818 || proj->type == 831
        || proj->type == 820 || proj->type == 864 || proj->type == 970
        || proj->type == 995 || proj->type == 908)
        return 0;
    if (proj->type >= 625 && proj->type <= 628)
        return 0;
    return proj->type != 1020;
}

static int cut_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t box;

    /* Projectile.CutTiles. Projectile.cs 12046-12105. */
    if (!can_cut_tiles(sim, proj))
        return TR_TICK_OK;
    box = proj->position;
    return cut_tiles_at(sim, proj, box, proj->width, proj->height);
}

static int projectile_damage(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    /* Projectile.Damage. Projectile.cs 10185-11720. Types 1 and 14 are not
     * in the vanillaCanDamage=false list. */
    if (proj->friendly && proj->owner == sim->world.my_player && !proj->npc_proj) {
        /* BombsHurtPlayers: aiStyle 16 / Explosive only. Projectile.cs 11903. */
        if (proj->ai_style == 16 || (proj_type_ok(proj->type)
                                     && tr_proj_sets_explosive(proj->type))) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented BombsHurtPlayers Projectile.cs 11901");
        }
        if (!proj->minion) {
            rc = cut_tiles(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->owner == sim->world.my_player && proj->damage > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage NPC loop Projectile.cs 10313");
    }
    return TR_TICK_OK;
}

static int apply_slope_sized(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             tr_vec2_t *vector2, int32_t num2, int32_t num3,
                             int *flag)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t vel;
    tr_vec4_t slope;
    tr_tick_vec2_t vector7;

    if (proj->ai_style == 137) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HandleMovement aiStyle 137 Projectile.cs 13933");
    }
    fill_ctx(sim, &ctx);
    vel.x = proj->velocity.x;
    vel.y = proj->velocity.y;
    slope = tr_collision_slope_collision(&ctx, *vector2, vel, num2, num3,
                                         0.0f, 1);
    vector7.x = proj->position.x - vector2->x;
    vector7.y = proj->position.y - vector2->y;
    if (vector2->x != slope.x)
        *flag = 1;
    if (vector2->y != slope.y)
        *flag = 1;
    if (proj->velocity.x != slope.z)
        *flag = 1;
    if (proj->velocity.y != slope.w)
        *flag = 1;
    vector2->x = slope.x;
    vector2->y = slope.y;
    proj->position.x = vector2->x + vector7.x;
    proj->position.y = vector2->y + vector7.y;
    proj->velocity.x = slope.z;
    proj->velocity.y = slope.w;
    return TR_TICK_OK;
}

static int switch_tiles_proj(tr_tick_sim_t *sim, tr_vec2_t pos, int32_t w,
                             int32_t h, tr_vec2_t old, int32_t obj)
{
    tr_collision_ctx_t ctx;
    int hit;

    fill_ctx(sim, &ctx);
    hit = tr_collision_switch_tiles(&ctx, pos, w, h, old, obj);
    if (hit) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Collision.SwitchTiles Projectile.cs 14038");
    }
    return TR_TICK_OK;
}

static int handle_movement(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_vec2_t wet_velocity)
{
    int flag = 0;
    int override_width = -1;
    int override_height = -1;
    int flag2 = 0;
    int flag4 = 0;
    int flag5 = 0;
    int flag6 = 1;
    int rc;
    tr_tick_vec2_t last_velocity;
    tr_vec2_t vector2;
    int32_t num2;
    int32_t num3;
    tr_collision_ctx_t ctx;
    tr_vec2_t vel;
    tr_vec2_t clipped;

    /* Projectile.HandleMovement. Projectile.cs 13654-15145. */
    if (proj_type_ok(proj->type)
        && !tr_proj_sets_force_plate_detection_is_null(proj->type)) {
        if (!tr_proj_sets_force_plate_detection(proj->type))
            flag4 = 1;
        else
            flag5 = 1;
    }

    if (proj->tile_collide) {
        last_velocity = proj->velocity;
        if (proj_type_ok(proj->type) && tr_proj_sets_main_proj_pet(proj->type)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HandleMovement projPet Projectile.cs 13667");
        }
        if (proj->type == 500 || proj->type == 653 || proj->type == 668) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HandleMovement type Projectile.cs 13673");
        }
        if (proj->ai_style == 62 || proj->ai_style == 66 || proj->ai_style == 53)
            flag6 = (proj->ai_style != 53);
        if (proj->type == 9 || proj->type == 12 || proj->type == 15
            || proj->type == 13)
            flag6 = 0;
        if (proj->decides_manual_fall_through)
            flag6 = proj->should_fall_through ? 1 : 0;

        if (proj->type == 3) {
            /* Projectile.cs 13770-13773. Shuriken uses a 6x6 collide box. */
            override_width = 6;
            override_height = 6;
        } else if (proj->type == 6 || proj->type == 19 || proj->type == 52
            || proj->type == 106 || proj->type == 113 || proj->type == 272
            || proj->type == 301 || proj->type == 320 || proj->type == 333
            || proj->type == 867 || proj->type == 1000) {
            /* Projectile.cs 13795-13836. Collision hitbox override. */
            override_width = 10;
            override_height = 10;
        } else if (proj->type == 182 || proj->type == 33 || proj->type == 866) {
            override_width = proj->width - 20;
            override_height = proj->height - 20;
        } else if (proj->type == 902) {
            override_width = 8;
            override_height = 8;
        }

        num2 = (override_width != -1) ? override_width : proj->width;
        num3 = (override_height != -1) ? override_height : proj->height;
        /* hitboxCenterFrac default (0.5, 0.5) => vector2 == position when
         * override equals width/height. Type 3 uses a smaller box. */
        vector2.x = proj->position.x + (float)proj->width * 0.5f
            - (float)num2 * 0.5f;
        vector2.y = proj->position.y + (float)proj->height * 0.5f
            - (float)num3 * 0.5f;

        if ((proj->type == 440 || proj->type == 449 || proj->type == 606)
            && proj->ai[1] == 1.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HandleMovement type 440 Projectile.cs 13860");
        }
        if (proj->ai_style == 10) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HandleMovement aiStyle 10 Projectile.cs 13866");
        }

        if (proj->wet) {
            tr_tick_vec2_t before = proj->velocity;
            fill_ctx(sim, &ctx);
            vel.x = proj->velocity.x;
            vel.y = proj->velocity.y;
            clipped = tr_collision_tile_collision(&ctx, vector2, vel, num2, num3,
                                                  flag6, flag6, 1);
            proj->velocity.x = clipped.x;
            proj->velocity.y = clipped.y;
            if (proj->shimmer_wet) {
                wet_velocity.x = proj->velocity.x * 0.375f;
                wet_velocity.y = proj->velocity.y * 0.375f;
            } else if (proj->honey_wet) {
                wet_velocity.x = proj->velocity.x * 0.25f;
                wet_velocity.y = proj->velocity.y * 0.25f;
            } else {
                wet_velocity.x = proj->velocity.x * 0.5f;
                wet_velocity.y = proj->velocity.y * 0.5f;
            }
            if (proj->velocity.x != before.x)
                wet_velocity.x = proj->velocity.x;
            if (proj->velocity.y != before.y)
                wet_velocity.y = proj->velocity.y;
            if (proj_type_ok(proj->type) && tr_proj_sets_main_proj_pet(proj->type)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented wet projPet Projectile.cs 13930");
            }
            rc = apply_slope_sized(sim, proj, &vector2, num2, num3, &flag);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            int32_t num4 = num2 < num3 ? num2 : num3;
            if (num4 < 3)
                num4 = 3;
            if (num4 > 16)
                num4 = 16;
            if (vec_len(proj->velocity) > (float)num4) {
                tr_tick_vec2_t vector9;
                tr_tick_vec2_t zero;
                tr_vec2_t vector10;
                float num5;
                float num6;
                int num7;

                fill_ctx(sim, &ctx);
                vel.x = proj->velocity.x;
                vel.y = proj->velocity.y;
                clipped = tr_collision_tile_collision(&ctx, vector2, vel, num2,
                                                      num3, flag6, flag6, 1);
                num5 = vec_len(proj->velocity);
                num6 = (float)num4;
                vector9 = vec_safe_norm(proj->velocity);
                if (clipped.y == 0.0f)
                    vector9.y = 0.0f;
                zero.x = 0.0f;
                zero.y = 0.0f;
                vector10 = vector2;
                num7 = 0;
                while (num5 > 0.0f) {
                    float num8;
                    tr_vec2_t vector11;
                    tr_vec2_t vector12;
                    num7++;
                    if (num7 > 300)
                        break;
                    vector10 = vector2;
                    num8 = num5;
                    if (num8 > num6)
                        num8 = num6;
                    num5 -= num8;
                    vector11.x = vector9.x * num8;
                    vector11.y = vector9.y * num8;
                    fill_ctx(sim, &ctx);
                    vector12 = tr_collision_tile_collision(&ctx, vector2, vector11,
                                                           num2, num3, flag6, flag6,
                                                           1);
                    vector2.x += vector12.x;
                    vector2.y += vector12.y;
                    proj->velocity.x = vector12.x;
                    proj->velocity.y = vector12.y;
                    if (!(proj_type_ok(proj->type)
                          && tr_proj_sets_main_proj_pet(proj->type))) {
                        rc = apply_slope_sized(sim, proj, &vector2, num2, num3,
                                               &flag);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    flag2 = 1;
                    if (proj->owner == sim->world.my_player
                        && (vector2.x != vector10.x || vector2.y != vector10.y)
                        && !flag4) {
                        rc = switch_tiles_proj(sim, vector2, num2, num3, vector10,
                                               4);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    vector12.x = proj->velocity.x;
                    vector12.y = proj->velocity.y;
                    zero.x += vector12.x;
                    zero.y += vector12.y;
                }
                proj->velocity = zero;
                if (fabsf(proj->velocity.x - last_velocity.x) < 0.0001f)
                    proj->velocity.x = last_velocity.x;
                if (fabsf(proj->velocity.y - last_velocity.y) < 0.0001f)
                    proj->velocity.y = last_velocity.y;
                if (!(proj_type_ok(proj->type)
                      && tr_proj_sets_main_proj_pet(proj->type))) {
                    rc = apply_slope_sized(sim, proj, &vector2, num2, num3, &flag);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else {
                fill_ctx(sim, &ctx);
                vel.x = proj->velocity.x;
                vel.y = proj->velocity.y;
                clipped = tr_collision_tile_collision(&ctx, vector2, vel, num2,
                                                      num3, flag6, flag6, 1);
                proj->velocity.x = clipped.x;
                proj->velocity.y = clipped.y;
                if (!(proj_type_ok(proj->type)
                      && tr_proj_sets_main_proj_pet(proj->type))) {
                    rc = apply_slope_sized(sim, proj, &vector2, num2, num3, &flag);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }

        if (!vec_eq(last_velocity, proj->velocity))
            flag = 1;

        if (flag) {
            if (proj->owner == sim->world.my_player && can_cut_tiles(sim, proj)
                && (proj->friendly || proj->hostile) && proj->damage > 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HandleMovement cut tile 484 Projectile.cs 14131");
            }
            /* Next(3) is evaluated first. Projectile.cs 14160. */
            if (tr_rng_next_max(&sim->main_rand, 3, 14160u) == 0
                && proj->owner == sim->world.my_player && can_cut_tiles(sim, proj)
                && (proj->friendly || proj->hostile) && proj->damage > 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HandleMovement cut cracked brick Projectile.cs 14160");
            }
            if (proj->type == 663 || proj->type == 665 || proj->type == 667
                || proj->type == 434 || proj->type == 1020 || proj->type == 601
                || proj->type == 985 || proj->type == 451 || proj->type == 645
                || proj->type == 584 || proj->type == 532 || proj->type == 533
                || proj->type == 502 || proj->type == 444 || proj->type == 617
                || proj->type == 440 || proj->type == 449 || proj->type == 606
                || proj->type == 85 || proj->type == 466 || proj->type == 580
                || proj->type == 640 || proj->type == 851 || proj->type == 855) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented OnTileCollide type=%d Projectile.cs 14189",
                                        (int)proj->type);
            }
            if (proj_type_ok(proj->type) && tr_proj_sets_main_proj_pet(proj->type)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented OnTileCollide projPet Projectile.cs 14427");
            }
            if (proj->ai_style == 3) {
                /* Projectile.cs 14959-14983. Sound skipped under dedServ. */
                if (proj->type == 106) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented LightDisc_Bounce Projectile.cs 14960");
                }
                rc = hit_tiles(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                if (proj->type == 33 || proj->type == 106 || proj->type == 866) {
                    if (proj->velocity.x != last_velocity.x)
                        proj->velocity.x = 0.0f - last_velocity.x;
                    if (proj->velocity.y != last_velocity.y)
                        proj->velocity.y = 0.0f - last_velocity.y;
                } else {
                    proj->ai[0] = 1.0f;
                    if (proj->type != 383) {
                        /* 0f - v, not unary minus: +0 stays +0. Projectile.cs 14977. */
                        proj->velocity.x = 0.0f - last_velocity.x;
                        proj->velocity.y = 0.0f - last_velocity.y;
                    }
                }
                proj->net_update = 1;
            } else if (proj->ai_style == 99 || proj->ai_style == 54
                || proj->ai_style == 33 || proj->ai_style == 8
                || proj->ai_style == 61 || proj->ai_style == 14
                || proj->ai_style == 16 || proj->ai_style == 68
                || proj->ai_style == 13 || proj->ai_style == 69
                || proj->ai_style == 109) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented OnTileCollide aiStyle=%d Projectile.cs 14401",
                                        (int)proj->ai_style);
            } else {
                /* Default: position += velocity; Kill(). Projectile.cs 15123-15126. */
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* UpdatePosition. Projectile.cs 15236-15269. */
    if (proj->ai_style == 4 || proj->ai_style == 38 || proj->ai_style == 84
        || proj->ai_style == 148) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdatePosition aiStyle Projectile.cs 15238");
    }
    if (proj->wet) {
        proj->position.x += wet_velocity.x;
        proj->position.y += wet_velocity.y;
    } else {
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
    }

    if (!flag2 && !flag4 && proj->owner == sim->world.my_player
        && (proj->tile_collide || flag5)
        && !vec_eq(proj->position, proj->old_position)) {
        tr_vec2_t cur;
        tr_vec2_t oldp;
        int32_t sw = (override_width != -1) ? override_width : proj->width;
        int32_t sh = (override_height != -1) ? override_height : proj->height;
        cur.x = proj->position.x;
        cur.y = proj->position.y;
        oldp.x = proj->old_position.x;
        oldp.y = proj->old_position.y;
        /* Projectile.cs 15136-15141. Integer half-width when overridden. */
        if (override_width != -1 || override_height != -1) {
            cur.x = proj->position.x + (float)(proj->width / 2)
                - (float)(sw / 2);
            cur.y = proj->position.y + (float)(proj->height / 2)
                - (float)(sh / 2);
            oldp.x = proj->old_position.x + (float)(proj->width / 2)
                - (float)(sw / 2);
            oldp.y = proj->old_position.y + (float)(proj->height / 2)
                - (float)(sh / 2);
        }
        rc = switch_tiles_proj(sim, cur, sw, sh, oldp, 4);
        if (rc != TR_TICK_OK)
            return rc;
    }
    (void)override_width;
    (void)override_height;
    return TR_TICK_OK;
}

static int should_use_wind(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.ShouldUseWindPhysics. Projectile.cs 16398-16430. */
    if (!sim->world.wind_physics)
        return 0;
    if (proj_type_ok(proj->type)
        && !tr_proj_sets_wind_physics_immunity_is_null(proj->type))
        return !tr_proj_sets_wind_physics_immunity(proj->type);
    switch (proj->ai_style) {
    case 1:
    case 2:
    case 8:
    case 10:
    case 14:
    case 16:
    case 17:
    case 21:
    case 24:
    case 28:
    case 29:
    case 32:
    case 33:
    case 34:
    case 35:
    case 49:
    case 72:
    case 93:
    case 96:
    case 106:
        return 1;
    default:
        return 0;
    }
}

static int automatically_changes_direction(const tr_tick_projectile_t *proj)
{
    /* Projectile.AutomaticallyChangesDirection. Projectile.cs 13502-13508. */
    if ((proj->ai_style == 3 && proj->ai[0] == 1.0f)
        || (proj->ai_style == 7 && proj->ai[0] == 1.0f)
        || (proj->ai_style == 13 && proj->ai[0] == 1.0f)
        || proj->ai_style == 65 || proj->ai_style == 69
        || proj->ai_style == 114 || proj->ai_style == 123
        || proj->ai_style == 112 || proj->manual_direction_change
        || proj->ai_style == 67 || proj->ai_style == 26
        || proj->ai_style == 15)
        return 0;
    return proj->ai_style != 150;
}

static int wet_section(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int flag;
    int flag2;
    int rc;

    /* Projectile.cs 13102-13297. */
    if (proj->ignore_water)
        return TR_TICK_OK;
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    fill_ctx(sim, &ctx);
    flag = tr_collision_lava_collision(&ctx, pos, proj->width, proj->height);
    fill_ctx(sim, &ctx);
    flag2 = tr_collision_wet_collision(&ctx, pos, proj->width, proj->height);
    if (flag)
        proj->lava_wet = 1;
    if (ctx.honey)
        proj->honey_wet = 1;
    if (ctx.shimmer)
        proj->shimmer_wet = 1;
    if (proj->wet && !proj->lava_wet) {
        if (proj->type == 85 || proj->type == 15 || proj->type == 188) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 2) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented wet type 2 Projectile.cs 13126");
        }
    }
    if (proj->type == 34 || proj->type == 80) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented wet type Projectile.cs 13132");
    }
    if (flag2) {
        if (proj->type != 155 && proj->wet_count == 0 && !proj->wet) {
            /* Splash dust/sound. Dust culled off-screen; sound skipped. */
        }
        proj->wet = 1;
    } else if (proj->wet) {
        proj->wet = 0;
        if (proj->type == 155) {
            proj->velocity.y *= 0.5f;
        } else if (proj->wet_count == 0) {
            proj->wet_count = 10;
            /* Leave splash: presentation. */
        }
    }
    if (!proj->wet) {
        proj->lava_wet = 0;
        proj->honey_wet = 0;
        proj->shimmer_wet = 0;
    }
    if (proj->wet_count > 0)
        proj->wet_count--;
    return TR_TICK_OK;
}

static int post_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                   tr_tick_vec2_t wet_velocity, int32_t slot, int *stop_update)
{
    int rc;
    int32_t cx;
    int32_t cy;
    const tr_world_t *w;
    float absx;

    *stop_update = 0;
    /* Projectile.cs 13091-13497. */
    if (should_use_wind(sim, proj)) {
        float center_x = proj->position.x + (float)(proj->width / 2);
        float center_y = proj->position.y + (float)(proj->height / 2);
        w = &sim->ck->world;
        cx = tr_f32_to_i32(center_x / 16.0f);
        cy = tr_f32_to_i32(center_y / 16.0f);
        if ((double)center_y < sim->world.world_surface * 16.0
            && tile_in_world(w, cx, cy)
            && tile_wall_at(w, cx, cy) == 0) {
            int wind_opp = (proj->velocity.x > 0.0f
                            && sim->world.wind_speed_current < 0.0f)
                || (proj->velocity.x < 0.0f
                    && sim->world.wind_speed_current > 0.0f);
            absx = fabsf(proj->velocity.x);
            if ((wind_opp
                 || absx < fabsf(sim->world.wind_speed_current
                                 * sim->world.wind_physics_strength) * 180.0f)
                && absx < 16.0f) {
                proj->velocity.x += sim->world.wind_speed_current
                    * sim->world.wind_physics_strength;
            }
        }
    }

    if (proj->owner < 255) {
        int32_t owner = proj->owner;
        if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP
            && !sim->players[owner].active) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->type == 242 || proj->type == 302 || proj->type == 638)
        proj->wet = 0;

    rc = wet_section(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->shimmer_wet) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Projectile.Shimmer Projectile.cs 13299");
    }

    proj->old_position = proj->position;
    proj->old_direction = proj->direction;
    rc = handle_movement(sim, proj, wet_velocity);
    if (rc != TR_TICK_OK)
        return rc;

    if (automatically_changes_direction(proj)) {
        if (proj->velocity.x < 0.0f)
            proj->direction = -1;
        else
            proj->direction = 1;
    }

    if (!proj->active) {
        *stop_update = 1;
        return TR_TICK_OK;
    }

    /* ProjLight is Lighting.AddLight. Presentation. Projectile.cs 13314. */

    if (!proj->npc_proj && proj->friendly) {
        int32_t owner = proj->owner;
        if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP
            && sim->players[owner].magic_quiver && proj->extra_updates < 1
            && proj->arrow)
            proj->extra_updates = 1;
    }

    if (proj->type == 2 || proj->type == 82 || proj->type == 172
        || proj->type == 103 || proj->type == 278 || proj->type == 4
        || proj->type == 5) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Update dust type=%d Projectile.cs 13319",
                                (int)proj->type);
    }

    rc = projectile_damage(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->type == 434 && proj->local_ai[0] == 0.0f && proj->num_updates == 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented type 434 extraUpdates Projectile.cs 13361");
    }

    if (sim->world.net_mode != 1
        && (proj->type == 99 || proj->type == 1013 || proj->type == 655
            || proj->type == 727 || proj->type == 1014 || proj->type == 1021)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SwitchTiles boulder Projectile.cs 13369");
    }

    if (proj_type_ok(proj->type)) {
        int32_t mode = tr_proj_sets_trailing_mode(proj->type);
        if (mode == 0 || mode == 1 || mode == 2 || mode == 3 || mode == 4
            || mode == 5) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented TrailingMode=%d Projectile.cs 13372",
                                    (int)mode);
        }
    }

    if (proj_type_ok(proj->type) && tr_proj_sets_is_add2_turret(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented IsADD2Turret timeLeft Projectile.cs 13465");
    }

    proj->time_left--;
    if (proj->time_left <= 0) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->penetrate == 0) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (!proj->active || proj->owner != sim->world.my_player)
        return TR_TICK_OK;

    if (proj->net_update2)
        proj->net_update = 1;
    if (!proj->active)
        proj->net_spam = 0;
    if (proj->net_update) {
        if (proj->net_spam < 60) {
            proj->net_spam += 5;
            /* NetMessage.SendData is net-only. */
            proj->net_update2 = 0;
        } else {
            proj->net_update2 = 1;
        }
    }
    if (proj->net_spam > 0)
        proj->net_spam--;
    (void)slot;
    return TR_TICK_OK;
}

static int update_one(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t slot)
{
    int rc;

    /* Projectile.Update. Projectile.cs 12986-13500. */
    if (!proj->active)
        return TR_TICK_OK;

    if (sim->world.net_mode == 1 && proj_type_ok(proj->type)
        && (tr_proj_sets_is_agolf_ball(proj->type) || proj->type == 820)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client golf section load Projectile.cs 12991");
    }

    proj->num_updates = proj->extra_updates;
    while (proj->num_updates >= 0) {
        tr_tick_vec2_t wet_velocity;
        int j;
        proj->num_updates--;
        if (proj->type == 640 && proj->ai[1] > 0.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented type 640 extra-update skip Projectile.cs 13001");
        }

        if (proj->position.x <= sim->world.left_world
            || proj->position.x + (float)proj->width >= sim->world.right_world
            || proj->position.y <= sim->world.top_world
            || proj->position.y + (float)proj->height >= sim->world.bottom_world) {
            proj->active = 0;
            return TR_TICK_OK;
        }

        if (!proj->no_enchantment_visuals) {
            rc = update_enchantment_visuals(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            /* ignoreErrors catch rebuilt the slot; Update does not continue. */
            if (!proj->active && proj->type == 0)
                return TR_TICK_OK;
        }

        if (proj->minion || proj->sentry) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented minion/sentry damage stats Projectile.cs 13017");
        }

        if (proj->minion && proj->num_updates == -1 && proj->type != 625
            && proj->type != 628) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented minion slot bookkeeping Projectile.cs 13028");
        }

        {
            float num3 = 1.0f + (proj->velocity.x < 0.0f ? -proj->velocity.x
                                                         : proj->velocity.x) / 3.0f;
            if (proj->gfx_off_y > 0.0f) {
                proj->gfx_off_y -= num3 * proj->step_speed;
                if (proj->gfx_off_y < 0.0f)
                    proj->gfx_off_y = 0.0f;
            } else if (proj->gfx_off_y < 0.0f) {
                proj->gfx_off_y += num3 * proj->step_speed;
                if (proj->gfx_off_y > 0.0f)
                    proj->gfx_off_y = 0.0f;
            }
            if (proj->gfx_off_y > 16.0f)
                proj->gfx_off_y = 16.0f;
            if (proj->gfx_off_y < -16.0f)
                proj->gfx_off_y = -16.0f;
        }

        wet_velocity = proj->velocity;
        proj->old_velocity = proj->velocity;
        proj->who_am_i = slot;
        if (proj->sound_delay > 0)
            proj->sound_delay--;
        proj->net_update = 0;
        for (j = 0; j < 255; j++) {
            if (proj->player_immune[j] > 0)
                proj->player_immune[j]--;
        }
        if (proj->uses_local_npc_immunity) {
            int k;
            for (k = 0; k < 200; k++) {
                if (proj->local_npc_immunity[k] > 0)
                    proj->local_npc_immunity[k]--;
            }
        }

        rc = projectile_ai(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

        {
            int stop_update = 0;
            rc = post_ai(sim, proj, wet_velocity, slot, &stop_update);
            if (rc != TR_TICK_OK)
                return rc;
            if (stop_update)
                return TR_TICK_OK;
        }
    }
    proj->net_update = 0;
    return TR_TICK_OK;
}

int tr_tick_phase_projectile(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_projectile_t *proj;
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "projectile phase has no sim");
    if (slot < 0 || slot >= TR_PROJ_MAX)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "projectile slot %d", (int)slot);
    if (slot >= sim->projectile_count)
        return TR_TICK_OK;
    proj = &sim->projectiles[slot];
    /* LuminiteTickPhases.cs 283-284: headless skips inactive slots. */
    if (!proj->active)
        return TR_TICK_OK;
    return update_one(sim, proj, slot);
}
