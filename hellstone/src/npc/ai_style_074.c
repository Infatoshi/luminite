/* Exact port of the inline aiStyle 74 body (corites).
 * Oracle: NPC.cs 25536-25803. Census ai_styles.json style=74.
 * Types: 388 Corite, 418 Vortexian. Unknown types fail closed. */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style74_types[] = {
    388, 418
};

int tr_npc_style74_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style74_types) / sizeof(k_style74_types[0]); i++) {
        if (k_style74_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int player_dead_or_ghost(const tr_tick_player_t *pl)
{
    /* Player.DeadOrGhost. Player.cs 2731-2736. */
    if (!pl)
        return 1;
    if (pl->dead)
        return 1;
    return pl->ghost ? 1 : 0;
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-78. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_length(float x, float y)
{
    /* Vector2.Length. float mul then double sqrt. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static int vec2_is_zero(float x, float y)
{
    return x == 0.0f && y == 0.0f;
}

static int vec2_has_nans(float x, float y)
{
    /* Vector2.HasNaNs. */
    if (x != x)
        return 1;
    if (y != y)
        return 1;
    return 0;
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* Vector2.Normalize: multiply by 1/Length, not divide. */
    float inv = 1.0f / vec2_length(x, y);
    *ox = x * inv;
    *oy = y * inv;
}

static void vec2_safe_normalize(float x, float y, float defx, float defy,
                                float *ox, float *oy)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1051. */
    if (vec2_is_zero(x, y) || vec2_has_nans(x, y)) {
        *ox = defx;
        *oy = defy;
        return;
    }
    vec2_normalize(x, y, ox, oy);
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static int fsign(float x)
{
    /* Math.Sign(float). */
    if (x > 0.0f)
        return 1;
    if (x < 0.0f)
        return -1;
    return 0;
}

static void fill_can_hit(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

/* Collision.CanHit(base.Center, 1, 1, player.Center, 1, 1). NPC.cs 25635. */
static int style74_can_hit_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                   const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                entity_center_x(npc->position.x, npc->width),
                                entity_center_y(npc->position.y, npc->height),
                                1, 1,
                                entity_center_x(pl->position.x, pl->width),
                                entity_center_y(pl->position.y, pl->height),
                                1, 1);
}

static int style74_solid_collision(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    return tr_collision_solid_collision(&ctx, pos, npc->width, npc->height);
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
/* Dust.NewDust through the shared pool; *out is Main.dust[slot] (6000 when
 * culled). Critters lane. */
static int dust_real(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type,
                     float sx, float sy, int32_t alpha, float scale, tr_ck_value_t **out,
                     int32_t *out_ds)
{
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, x, y, w, h, type, sx, sy, alpha, 0, 0, 0, 0, scale, &ds);
    *out = tr_npc_dust_obj(sim, ds);
    *out_ds = ds;
    return rc;
}


static int dust_slot6000(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_value_t *dusts;
    int sec;

    *out = NULL;
    if (!sim->ck)
        return TR_TICK_OK;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "collections section");
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts)
        return TR_TICK_OK;
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length");
    *out = &dusts->u.seq.items[6000];
    return TR_TICK_OK;
}

static void dust_set_bool(tr_ck_value_t *slot, const char *name, uint8_t v)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v;
}

static void dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void dust_mul_velocity(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x *= scale;
        f->u.vec2.y *= scale;
    }
}

static void dust_set_velocity(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static void dust_get_velocity(tr_ck_value_t *slot, float *x, float *y)
{
    tr_ck_value_t *f;
    *x = 0.0f;
    *y = 0.0f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        *x = f->u.vec2.x;
        *y = f->u.vec2.y;
    }
}

static void dust_get_position(tr_ck_value_t *slot, float *x, float *y)
{
    tr_ck_value_t *f;
    *x = 0.0f;
    *y = 0.0f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "position");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        *x = f->u.vec2.x;
        *y = f->u.vec2.y;
    }
}

static void dust_set_position(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "position");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static void rot_by(float x, float y, float radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c = (float)cos((double)radians);
    float s = (float)sin((double)radians);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static void to_rotation_vector2(float ang, float *ox, float *oy)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    *ox = (float)cos((double)ang);
    *oy = (float)sin((double)ang);
}

static int explode_dust_ring(tr_tick_sim_t *sim, tr_ck_value_t *slot,
                             float center_x, float center_y, uint32_t site)
{
    float ang;
    float rad;
    float ux;
    float uy;
    float pi2;

    /* NPC.cs 25768 / 25776 / 25783 / 25791. */
    pi2 = (float)3.14159265358979323846 * 2.0f;
    ang = (float)tr_rng_next_double(&sim->main_rand, site) * pi2;
    rad = (float)tr_rng_next_double(&sim->main_rand, site) * 96.0f;
    to_rotation_vector2(ang, &ux, &uy);
    dust_set_position(slot, ux * rad + center_x, uy * rad + center_y);
    return TR_TICK_OK;
}

static int explode_dust_steer(tr_tick_sim_t *sim, tr_ck_value_t *slot,
                              float center_x, float center_y, uint32_t site)
{
    float px;
    float py;
    float vx;
    float vy;
    float nx;
    float ny;
    int rc;

    rc = explode_dust_ring(sim, slot, center_x, center_y, site);
    if (rc != TR_TICK_OK)
        return rc;
    dust_get_position(slot, &px, &py);
    dust_get_velocity(slot, &vx, &vy);
    vec2_normalize(px - center_x, py - center_y, &nx, &ny);
    dust_set_velocity(slot, vx * (1.0f / 2.0f) + nx,
                      vy * (1.0f / 2.0f) + ny);
    return TR_TICK_OK;
}

int tr_npc_ai_style_074(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    int32_t ti;
    int s;
    float pi;
    float num1077;
    float num1078;
    float num1079;
    float num1080;
    float num1081;
    float num1082;
    float num1083;
    float num1084;
    float num1085;
    int32_t num1086;
    float num1087;
    float num1088;
    float num1089;
    float num1090;
    float num1091;
    float num1092;
    int flag57;
    float cx;
    float cy;
    tr_ck_value_t *dust;
    int32_t ds;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_074 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_074 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style74_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=74 NPC.cs 25536",
                                (int)type);

    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;

    pi = (float)3.14159265358979323846;
    npc->rotation = vec2_to_rotation(npc->velocity.x, npc->velocity.y);
    if (npc->rotation < -pi / 2.0f)
        npc->rotation += pi;
    if (npc->rotation > pi / 2.0f)
        npc->rotation -= pi;

    s = fsign(npc->velocity.x);
    if (s != 0)
        npc->sprite_direction = -s;
    if (type == 418)
        npc->sprite_direction = s;

    num1077 = 0.4f;
    num1078 = 10.0f;
    num1079 = 200.0f;
    num1080 = 0.0f;
    num1081 = 750.0f;
    num1082 = 0.0f;
    num1083 = 30.0f;
    num1084 = 30.0f;
    num1085 = 0.95f;
    num1086 = 50;
    num1087 = 14.0f;
    num1088 = 30.0f;
    num1089 = 100.0f;
    num1090 = 20.0f;
    num1091 = 0.0f;
    num1092 = 7.0f;
    flag57 = 1;
    if (type == 418) {
        num1077 = 0.3f;
        num1078 = 8.0f;
        num1079 = 175.0f;
        num1080 = 175.0f;
        num1081 = 600.0f;
        num1082 = 80.0f;
        num1083 = 60.0f;
        num1084 = 20.0f;
        num1085 = 0.75f;
        num1086 = 0;
        num1087 = 9.0f;
        num1088 = 30.0f;
        num1089 = 150.0f;
        num1090 = 60.0f;
        num1091 = 4.0f / 15.0f;
        num1092 = 7.0f;
        flag57 = 0;
    }

    num1091 *= num1090;
    /* NPC.cs 25590-25591. */
    if (expert_mode(sim))
        num1077 *= tr_npc_knockback_to_enemies_multiplier(sim);

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_074 missing player NPC.cs 25538");

    if (type == 388 && npc->ai[0] != 3.0f) {
        float sx;
        float sy;
        float px;
        float py;

        /* NPC.cs 25593-25605. NewDust is culled off-screen; callers still
         * write Main.dust[6000]. Dust.cs 164. */
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        rc = dust_real(sim, npc->position.x, npc->position.y, npc->width, npc->height, 226, 0.0f, 0.0f, 100, 0.5f, &dust, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        dust_set_bool(dust, "noGravity", 1u);
        /* Vector2 operator/(float) multiplies by 1/divider. */
        dust_set_velocity(dust, npc->velocity.x * (1.0f / 5.0f),
                          npc->velocity.y * (1.0f / 5.0f));
        sx = -10.0f;
        sy = 10.0f;
        if (npc->sprite_direction == 1)
            sx *= -1.0f;
        rot_by(sx, sy, npc->rotation, &px, &py);
        dust_set_position(dust,
                          entity_center_x(npc->position.x, npc->width) + px,
                          entity_center_y(npc->position.y, npc->height) + py);
        /* The tree pool is still the live copy; mirror the slot into
         * sim->dust[] for the typed readers landing later. */
        rc = tr_world_dust_typed_sync_slot(sim, ds);
        if (rc != TR_TICK_OK)
            return rc;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    }

    if (type == 418) {
        int32_t num1094 = (npc->ai[0] != 2.0f) ? 1 : 2;
        int32_t num1095 = (npc->ai[0] == 2.0f) ? 30 : 20;
        int32_t n;

        /* NPC.cs 25607-25621. Next(3) always runs. NewDust is culled. */
        for (n = 0; n < 2; n++) {
            if (tr_rng_next_max(&sim->main_rand, 3, 25611u) < num1094) {
                float dust_x;
                float dust_y;

                npc->position.x += npc->net_offset.x;
                npc->position.y += npc->net_offset.y;
                dust_x = entity_center_x(npc->position.x, npc->width)
                    - (float)num1095;
                dust_y = entity_center_y(npc->position.y, npc->height)
                    - (float)num1095;
                rc = dust_real(sim, dust_x, dust_y, num1095 * 2, num1095 * 2, 6, npc->velocity.x * 0.5f, npc->velocity.y * 0.5f, 90, 1.5f, &dust, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                dust_set_bool(dust, "noGravity", 1u);
                dust_mul_velocity(dust, 0.2f);
                dust_set_f32(dust, "fadeIn", 1.0f);
                /* The tree pool is still the live copy; mirror the slot into
                 * sim->dust[] for the typed readers landing later. */
                rc = tr_world_dust_typed_sync_slot(sim, ds);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
            }
        }
    }

    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);

    if (npc->ai[0] == 0.0f) {
        float pcx;
        float pcy;
        float v140x;
        float v140y;
        float v141x;
        float v141y;
        float num1099;
        float n140x;
        float n140y;
        float n141x;
        float n141y;
        int flag58;
        int flag59;
        int flag60;
        float num1100;
        float rot;

        npc->knock_back_resist = num1077;
        pcx = entity_center_x(pl->position.x, pl->width);
        pcy = entity_center_y(pl->position.y, pl->height);
        v140x = pcx - cx;
        v140y = pcy - cy;
        v141x = v140x;
        v141y = v140y - num1079;
        v141x += (v140x < 0.0f) ? num1080 : (0.0f - num1080);
        num1099 = vec2_length(v140x, v140y);
        vec2_normalize(v140x, v140y, &n140x, &n140y);
        n140x *= num1078;
        n140y *= num1078;
        vec2_normalize(v141x, v141y, &n141x, &n141y);
        n141x *= num1078;
        n141y *= num1078;
        flag58 = style74_can_hit_centers(sim, npc, pl);
        if (npc->ai[3] >= 120.0f)
            flag58 = 1;
        num1100 = 8.0f;
        rot = vec2_to_rotation(n140x, n140y);
        flag58 = flag58 && rot > pi / num1100 && rot < pi - pi / num1100;
        flag59 = num1099 < num1082;
        flag60 = num1099 > num1081;
        if (flag59 || flag60 || !flag58) {
            npc->velocity.x = (npc->velocity.x * (num1083 - 1.0f) + n141x)
                / num1083;
            npc->velocity.y = (npc->velocity.y * (num1083 - 1.0f) + n141y)
                / num1083;
            if (!flag58) {
                if (!flag59 && !flag60)
                    npc->ai[3] += 1.0f;
                if (npc->ai[3] == 120.0f)
                    npc->net_update = 1;
            } else {
                npc->ai[3] = 0.0f;
            }
        } else {
            npc->ai[0] = 1.0f;
            npc->ai[2] = n140x;
            npc->ai[3] = n140y;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 1.0f) {
        int flag61 = 1;

        npc->knock_back_resist = 0.0f;
        if (type == 418) {
            flag61 = vec2_length(npc->velocity.x, npc->velocity.y) > 2.0f;
            if (!flag61 && npc->target >= 0 && !player_dead_or_ghost(pl)) {
                float dx;
                float dy;
                float nx;
                float ny;
                float vx;
                float vy;

                dx = entity_center_x(pl->position.x, pl->width) - cx;
                dy = entity_center_y(pl->position.y, pl->height) - cy;
                vec2_safe_normalize(dx, dy, 0.0f, 0.0f, &nx, &ny);
                vx = nx * 0.1f;
                vy = ny * 0.1f;
                /* Vector2.Lerp(velocity, value, 0.25). */
                npc->velocity.x = npc->velocity.x
                    + (vx - npc->velocity.x) * 0.25f;
                npc->velocity.y = npc->velocity.y
                    + (vy - npc->velocity.y) * 0.25f;
            }
        }
        if (flag61) {
            npc->velocity.x *= num1085;
            npc->velocity.y *= num1085;
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= num1084) {
            float vx;
            float vy;
            float nx;
            float ny;
            int32_t rx;
            int32_t ry;

            npc->ai[0] = 2.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
            rx = tr_rng_next_range(&sim->main_rand, -num1086, num1086 + 1,
                                   25682u);
            ry = tr_rng_next_range(&sim->main_rand, -num1086, num1086 + 1,
                                   25682u);
            vx = npc->ai[2] + (float)rx * 0.04f;
            vy = npc->ai[3] + (float)ry * 0.04f;
            vec2_normalize(vx, vy, &nx, &ny);
            npc->velocity.x = nx * num1087;
            npc->velocity.y = ny * num1087;
        }
        if (type == 388 && tr_rng_next_max(&sim->main_rand, 4, 25688u) == 0) {
            float px;
            float py;
            float vx;
            float vy;
            float nx;
            float ny;
            float ccx;
            float ccy;

            npc->position.x += npc->net_offset.x;
            npc->position.y += npc->net_offset.y;
            rc = dust_real(sim, npc->position.x, npc->position.y, npc->width, npc->height, 226, 0.0f, 0.0f, 100, 0.5f, &dust, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_set_bool(dust, "noGravity", 1u);
            dust_mul_velocity(dust, 2.0f);
            dust_get_velocity(dust, &vx, &vy);
            dust_get_position(dust, &px, &py);
            ccx = entity_center_x(npc->position.x, npc->width);
            ccy = entity_center_y(npc->position.y, npc->height);
            vec2_normalize(px - ccx, py - ccy, &nx, &ny);
            dust_set_velocity(dust, vx * (1.0f / 2.0f) + nx,
                              vy * (1.0f / 2.0f) + ny);
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
        }
    } else if (npc->ai[0] == 2.0f) {
        float num1102;
        int flag62;
        float dist;
        float pcx;
        float pcy;
        float len;

        npc->knock_back_resist = 0.0f;
        num1102 = num1088;
        npc->ai[1] += 1.0f;
        pcx = entity_center_x(pl->position.x, pl->width);
        pcy = entity_center_y(pl->position.y, pl->height);
        dist = vec2_length(cx - pcx, cy - pcy);
        flag62 = dist > num1089 && cy > pcy;
        len = vec2_length(npc->velocity.x, npc->velocity.y);
        if ((npc->ai[1] >= num1102 && flag62) || len < num1092) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->velocity.x *= 1.0f / 2.0f;
            npc->velocity.y *= 1.0f / 2.0f;
            npc->net_update = 1;
            if (type == 418) {
                npc->ai[1] = 45.0f;
                npc->ai[0] = 4.0f;
            }
        } else {
            float v143x;
            float v143y;
            float nx;
            float ny;
            float add;

            v143x = pcx - cx;
            v143y = pcy - cy;
            vec2_normalize(v143x, v143y, &nx, &ny);
            if (vec2_has_nans(nx, ny)) {
                nx = (float)npc->direction;
                ny = 0.0f;
            }
            add = len + num1091;
            /* Vector2 operator/(float) multiplies by 1/divider. NPC.cs 25723. */
            {
                float inv = 1.0f / num1090;
                npc->velocity.x = (npc->velocity.x * (num1090 - 1.0f)
                    + nx * add) * inv;
                npc->velocity.y = (npc->velocity.y * (num1090 - 1.0f)
                    + ny * add) * inv;
            }
        }
        if (flag57 && style74_solid_collision(sim, npc)) {
            npc->ai[0] = 3.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 4.0f) {
        npc->ai[1] -= 3.0f;
        if (npc->ai[1] <= 0.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
    }

    if (flag57 && npc->ai[0] != 3.0f) {
        float pcx = entity_center_x(pl->position.x, pl->width);
        float pcy = entity_center_y(pl->position.y, pl->height);
        if (vec2_length(cx - pcx, cy - pcy) < 64.0f) {
            npc->ai[0] = 3.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
    }

    if (npc->ai[0] != 3.0f)
        return TR_TICK_OK;

    {
        float old_cx;
        float old_cy;
        int32_t i;
        int rc2;

        old_cx = entity_center_x(npc->position.x, npc->width);
        old_cy = entity_center_y(npc->position.y, npc->height);
        npc->position.x = old_cx;
        npc->position.y = old_cy;
        npc->width = 192;
        npc->height = 192;
        npc->position.x -= (float)(npc->width / 2);
        npc->position.y -= (float)(npc->height / 2);
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        /* GetAttackDamage_ScaledByStrength. NPC.cs 1168 / 25761.
         * NormalMode EnemyDamageMultiplier is 1 (oracle patch 0081). */
        npc->damage = tr_f32_to_i32(80.0f * tr_npc_enemy_damage_multiplier(sim) * npc->strength_multiplier);
        npc->alpha = 255;
        {
            /* NPC.cs 25763. */
            int lrc = tr_light_add(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16, (int32_t)(npc->position.y + (float)(npc->height / 2) + 0.0f) / 16, 0.2f, 0.7f, 1.1f);
            if (lrc != TR_TICK_OK)
                return lrc;
        }
        cx = entity_center_x(npc->position.x, npc->width);
        cy = entity_center_y(npc->position.y, npc->height);
        rc2 = dust_slot6000(sim, &dust);
        if (rc2 != TR_TICK_OK)
            return rc2;
        for (i = 0; i < 10; i++) {
            rc2 = dust_real(sim, npc->position.x, npc->position.y, npc->width, npc->height, 31, 0.0f, 0.0f, 100, 1.5f, &dust, &ds);
            if (rc2 != TR_TICK_OK)
                return rc2;
            dust_mul_velocity(dust, 1.4f);
            rc2 = explode_dust_ring(sim, dust, cx, cy, 25768u);
            if (rc2 != TR_TICK_OK)
                return rc2;
            rc2 = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc2 != TR_TICK_OK)
                return rc2;
        }
        for (i = 0; i < 40; i++) {
            rc2 = dust_real(sim, npc->position.x, npc->position.y, npc->width, npc->height, 226, 0.0f, 0.0f, 100, 0.5f, &dust, &ds);
            if (rc2 != TR_TICK_OK)
                return rc2;
            dust_set_bool(dust, "noGravity", 1u);
            dust_mul_velocity(dust, 2.0f);
            rc2 = explode_dust_steer(sim, dust, cx, cy, 25776u);
            if (rc2 != TR_TICK_OK)
                return rc2;
            rc2 = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc2 != TR_TICK_OK)
                return rc2;
            if (tr_rng_next_max(&sim->main_rand, 2, 25778u) == 0) {
                rc2 = dust_real(sim, npc->position.x, npc->position.y, npc->width, npc->height, 226, 0.0f, 0.0f, 100, 0.9f, &dust, &ds);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                dust_set_bool(dust, "noGravity", 1u);
                dust_mul_velocity(dust, 1.2f);
                rc2 = explode_dust_steer(sim, dust, cx, cy, 25783u);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                rc2 = tr_world_dust_typed_sync_slot(sim, ds);
                if (rc2 != TR_TICK_OK)
                    return rc2;
            }
            if (tr_rng_next_max(&sim->main_rand, 4, 25787u) == 0) {
                rc2 = dust_real(sim, npc->position.x, npc->position.y, npc->width, npc->height, 226, 0.0f, 0.0f, 100, 0.7f, &dust, &ds);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                dust_mul_velocity(dust, 1.2f);
                rc2 = explode_dust_steer(sim, dust, cx, cy, 25791u);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                rc2 = tr_world_dust_typed_sync_slot(sim, ds);
                if (rc2 != TR_TICK_OK)
                    return rc2;
            }
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 3.0f) {
            /* NPC.cs 25797-25802. PlaySound is presentation. */
            int hrc;
            npc->life = 0;
            hrc = tr_npc_combat_hit_effect(sim, npc);
            npc->active = 0;
            if (hrc != TR_TICK_OK)
                return hrc;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style74(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    type = npc->type;
    if (type == 388) {
        /* VanillaFindFrame Corite. NPC.cs 54512-54522. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 6.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y >= num * 2)
                npc->frame.y = 0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 418) {
        /* VanillaFindFrame Vortexian. NPC.cs 53775-53804. */
        if (npc->ai[0] == 0.0f || npc->ai[0] == 1.0f || npc->ai[0] == -1.0f) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 6.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y > num * 4)
                npc->frame.y = 0;
        } else if (npc->ai[0] == 2.0f) {
            if (npc->ai[1] < 10.0f)
                npc->frame.y = num * 5;
            else if (npc->ai[1] < 20.0f)
                npc->frame.y = num * 6;
            else
                npc->frame.y = num * 7;
        } else if (npc->ai[0] == -2.0f) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 12.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y > num * 7)
                npc->frame.y = num * 5;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-74 type NPC.cs 54512");
}
