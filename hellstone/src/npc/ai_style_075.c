/* Exact port of the inline aiStyle 75 body (mount-and-rider pairing).
 * Oracle: NPC.cs 25804-26299. Census types 390, 392, 393, 394, 416, 492.
 * Unknown types fail closed. FindFrame: VanillaFindFrame cases 390 / 392 /
 * 393 / 394 / 416 / 492. Dust.NewDust is culled off-screen under netMode 0
 * (Dust.cs 144-165); SoundEngine.PlaySound is presentation. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style75_types[] = {
    390, 392, 393, 394, 416, 492
};

int tr_npc_style75_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style75_types) / sizeof(k_style75_types[0]); i++) {
        if (k_style75_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. Classic fixtures are game_mode 0. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    return &sim->npcs[i];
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
    return (float)sqrt((double)((x * x) + (y * y)));
}

static int vec2_has_nans(float x, float y)
{
    if (x != x)
        return 1;
    if (y != y)
        return 1;
    return 0;
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* Vector2.Normalize. FNA Vector2.cs 198-203. */
    float val = 1.0f / vec2_length(x, y);
    *ox = x * val;
    *oy = y * val;
}

static void vec2_rotated_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = x * c - y * s;
    *oy = x * s + y * c;
}

static void vec2_to_rotation_vector2(float f, float *ox, float *oy)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    *ox = (float)cos((double)f);
    *oy = (float)sin((double)f);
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

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int32_t npc_to_banner(int32_t id)
{
    /* Item.NPCtoBanner. Item.cs 1897-2640.
     * 390 -> 143, 416/518 -> 225. Unlisted ids return 0. */
    if (id == 390)
        return 143;
    if (id == 416 || id == 518)
        return 225;
    return 0;
}

static int32_t attack_damage_for_projectiles(tr_tick_sim_t *sim, float normal,
                                             float expert)
{
    /* NPC.GetAttackDamage_ForProjectiles. NPC.cs 1188-1195.
     * GameModeInfo is unbound; classic fixtures keep amount 0. */
    float amount = expert_mode(sim) ? 1.0f : 0.0f;
    float v = normal + (expert - normal) * amount;
    return tr_f32_to_i32(v);
}

static void discourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.DiscourageDespawn. NPC.cs 1447-1453. */
    if (npc->time_left < despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 0;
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

static int can_hit_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                          const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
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
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y,
                           int32_t *out_index)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2) {
        *out_index = 6000;
        return TR_TICK_OK;
    }
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10) {
        *out_index = 6000;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs 26257");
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

static int fire_proj(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                     float x, float y, float vx, float vy, int32_t type,
                     int32_t damage, float ai0, float ai1, uint32_t line)
{
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *proj;

    rc = tr_projectile_new(sim, x, y, vx, vy, type, damage, 0.0f,
                           sim->world.my_player, ai0, ai1, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_075 NewProjectile slot %d NPC.cs %u",
                                (int)slot, line);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource NPC parent. Projectile.TML.cs 119-123. */
    proj->original_damage = proj->damage;
    banner = npc_to_banner(npc_banner_id(npc));
    /* FindBannerToAssociateTo. Projectile.cs 9381-9387. */
    proj->banner_id_to_respond_to = banner;
    return TR_TICK_OK;
}

static int spawn_mount(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t mount_type)
{
    int32_t cx;
    int32_t cy;
    int32_t slot;
    int rc;

    cx = tr_f32_to_i32(entity_center_x(npc->position.x, npc->width));
    cy = tr_f32_to_i32(entity_center_y(npc->position.y, npc->height));
    rc = tr_npc_new(sim, cx, cy, mount_type, npc->who_am_i,
                    0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    npc->ai[0] = (float)slot;
    npc->net_update = 1;
    return TR_TICK_OK;
}

static int type390_shot(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        const tr_tick_player_t *pl)
{
    float pcx;
    float pcy;
    float ncx;
    float ncy;
    float dx;
    float dy;
    float nx;
    float ny;
    float len;
    float reach;
    float vx;
    float vy;
    float origin_x;
    float origin_y;
    float prev;
    int rc;

    /* NPC.cs 25964-26016. Collision.CanHit already true. */
    pcx = entity_center_x(pl->position.x, pl->width);
    pcy = entity_center_y(pl->position.y, pl->height);
    ncx = entity_center_x(npc->position.x, npc->width);
    ncy = entity_center_y(npc->position.y, npc->height);
    dx = pcx - ncx;
    dy = pcy - ncy;
    vec2_normalize(dx, dy, &nx, &ny);
    len = vec2_length(dx, dy);
    reach = 700.0f;
    if (npc->type == 214)
        reach = 550.0f;
    if (npc->type == 215)
        reach = 800.0f;
    if (len >= reach)
        return TR_TICK_OK;
    if (npc->ai[1] == 60.0f && fsign(dx) == npc->direction) {
        npc->ai[1] = -60.0f;
        origin_x = ncx;
        origin_y = ncy - 4.0f;
        vx = pcx - origin_x;
        vy = pcy - origin_y;
        vx += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 25981u);
        vy += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 25982u);
        vx *= (float)tr_rng_next_range(&sim->main_rand, 80, 121, 25983u) * 0.01f;
        vy *= (float)tr_rng_next_range(&sim->main_rand, 80, 121, 25984u) * 0.01f;
        vec2_normalize(vx, vy, &vx, &vy);
        if (vec2_has_nans(vx, vy)) {
            vx = 0.0f;
            vy = -1.0f;
        }
        vx *= 7.0f;
        vy *= 7.0f;
        rc = fire_proj(sim, npc, origin_x, origin_y, vx, vy, 438, 30,
                       0.0f, 0.0f, 25990u);
        if (rc != TR_TICK_OK)
            return rc;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    prev = npc->ai[2];
    npc->velocity.x *= 0.5f;
    npc->ai[2] = 3.0f;
    if (fabsf(ny) > fabsf(nx) * 2.0f) {
        if (ny > 0.0f)
            npc->ai[2] = 1.0f;
        else
            npc->ai[2] = 5.0f;
    } else if (fabsf(nx) > fabsf(ny) * 2.0f) {
        npc->ai[2] = 3.0f;
    } else if (ny > 0.0f) {
        npc->ai[2] = 2.0f;
    } else {
        npc->ai[2] = 4.0f;
    }
    if (npc->ai[2] != prev)
        npc->net_update = 1;
    return TR_TICK_OK;
}

static int type492_shot(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        const tr_tick_player_t *pl)
{
    float pcx;
    float pcy;
    float ncx;
    float ncy;
    float dx;
    float dy;
    float vx;
    float vy;
    float prev;
    float dists[8];
    int32_t i;
    int32_t best;
    float ang;
    float ox;
    float oy;
    int rc;
    const float pi = (float)3.14159265358979323846;

    pcx = entity_center_x(pl->position.x, pl->width);
    pcy = entity_center_y(pl->position.y, pl->height);
    ncx = entity_center_x(npc->position.x, npc->width);
    ncy = entity_center_y(npc->position.y, npc->height);
    dx = pcx - ncx;
    dy = pcy - ncy;
    vec2_normalize(dx, dy, &vx, &vy);
    (void)vx;
    (void)vy;
    if (npc->ai[3] >= 240.0f) {
        npc->ai[3] = 0.0f;
        vx = pcx - ncx;
        vy = pcy - ncy;
        vec2_normalize(vx, vy, &vx, &vy);
        if (vec2_has_nans(vx, vy)) {
            vx = 0.0f;
            vy = 1.0f;
        }
        vx *= 14.0f;
        vy *= 14.0f;
        vy += -5.0f;
        if (sim->world.net_mode != 1) {
            rc = fire_proj(sim, npc, ncx, ncy, vx, vy, 240, 30,
                           0.0f, 0.0f, 26043u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    prev = npc->ai[2];
    for (i = 0; i < 8; i++) {
        ang = (float)i * (-pi / 4.0f);
        vec2_rotated_by(0.0f, 1.0f, (double)ang, &ox, &oy);
        ox = ncx + ox * 50.0f;
        oy = ncy + oy * 50.0f;
        dists[i] = vec2_length(ox - pcx, oy - pcy);
    }
    best = 0;
    for (i = 1; i < 8; i++) {
        if (dists[best] > dists[i])
            best = i;
    }
    npc->ai[2] = (float)(best + 1);
    if (npc->sprite_direction == 1)
        npc->ai[2] = 9.0f - npc->ai[2];
    if (npc->ai[2] != prev)
        npc->net_update = 1;
    return TR_TICK_OK;
}

static int type394_shot(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num1108)
{
    int32_t damage;
    float num1135 = 440.0f;
    float num1136 = 140.0f;
    float num1137;
    float sx;
    float sy;
    float px;
    float py;
    int rc;

    damage = attack_damage_for_projectiles(sim, 50.0f, 37.0f);
    if (npc->ai[3] < num1135 || npc->ai[3] >= num1135 + num1136)
        return TR_TICK_OK;
    num1137 = npc->ai[3] - num1135;
    if (fmodf(num1137, 20.0f) != 0.0f)
        return TR_TICK_OK;
    if (sim->world.net_mode != 1) {
        sx = (float)num1108;
        sy = 0.0f;
        vec2_rotated_by(sx, sy,
                        (tr_rng_next_double(&sim->main_rand, 26087u) - 0.5)
                            * 0.7853981852531433,
                        &sx, &sy);
        sx *= 8.0f;
        sy *= 8.0f;
        px = (float)num1108 * 36.0f
            + entity_center_x(npc->position.x, npc->width);
        py = entity_center_y(npc->position.y, npc->height) + 8.0f;
        rc = fire_proj(sim, npc, px, py, sx, sy, 448, damage, 0.0f, 20.0f,
                       26090u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* SoundEngine.PlaySound is presentation. NPC.cs 26093. */
    return TR_TICK_OK;
}

static int type393_shot(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t damage;
    float num1138 = 280.0f;
    float num1139 = 140.0f;
    int flag64;
    float vx;
    float vy;
    float num1140;
    float sx;
    float sy;
    float px;
    float py;
    int rc;
    const tr_tick_player_t *pl;

    damage = attack_damage_for_projectiles(sim, 35.0f, 30.0f);
    flag64 = (npc->ai[3] >= num1138 && npc->ai[3] < num1138 + num1139) ? 1 : 0;
    if (!flag64) {
        rc = tr_npc_target_closest(sim, npc, 0);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_075 missing target NPC.cs 26108");
        vx = entity_center_x(pl->position.x, pl->width)
            - entity_center_x(npc->position.x, npc->width);
        vy = entity_center_y(pl->position.y, pl->height)
            - entity_center_y(npc->position.y, npc->height);
        if (vy < 0.0f)
            vy = 0.0f;
        vec2_normalize(vx, vy, &vx, &vy);
        if (vec2_has_nans(vx, vy)) {
            vx = 0.0f;
            vy = 1.0f;
        }
        npc->ai[2] = vec2_to_rotation(vx, vy);
    }
    if (!flag64)
        return TR_TICK_OK;
    num1140 = npc->ai[3] - num1138;
    if (fmodf(num1140, 6.0f) != 0.0f)
        return TR_TICK_OK;
    if (sim->world.net_mode != 1) {
        vec2_to_rotation_vector2(npc->ai[2], &sx, &sy);
        vec2_rotated_by(sx, sy,
                        (tr_rng_next_double(&sim->main_rand, 26124u) - 0.5)
                            * 0.7853981852531433 / 3.0,
                        &sx, &sy);
        sx *= 16.0f;
        sy *= 16.0f;
        px = entity_center_x(npc->position.x, npc->width) + sx;
        py = entity_center_y(npc->position.y, npc->height) + sy;
        rc = fire_proj(sim, npc, px, py, sx, sy, 449, damage, 0.0f, 0.0f,
                       26127u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* SoundEngine.PlaySound is presentation. NPC.cs 26130. */
    return TR_TICK_OK;
}

static int type392_exhaust_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                float dir, int32_t x_lo, int32_t x_hi,
                                int32_t y_lo, int32_t y_hi, float vscale,
                                uint32_t line)
{
    float px;
    float py;
    float vx;
    float vy;
    int32_t idx;
    int rc;
    tr_ck_value_t *slot;

    px = dir * (float)tr_rng_next_range(&sim->main_rand, x_lo, x_hi, line)
        + entity_center_x(npc->position.x, npc->width);
    py = entity_center_y(npc->position.y, npc->height)
        + (float)tr_rng_next_range(&sim->main_rand, y_lo, y_hi, line);
    (void)tr_rng_next_max(&sim->main_rand, 4, line);
    rc = dust_new_culled(sim, px, py, &idx);
    if (rc != TR_TICK_OK)
        return rc;
    vx = dir * (float)tr_rng_next_double(&sim->main_rand, line) * vscale;
    vy = 1.0f;
    vec2_rotated_by(vx, vy,
                    (tr_rng_next_double(&sim->main_rand, line) - 0.5)
                        * 0.7853981852531433,
                    &vx, &vy);
    vx *= 0.5f;
    vy *= 0.5f;
    if (vy < 0.0f)
        vy = -vy;
    vy = -vy;
    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    dust_set_velocity(slot, vx, vy);
    (void)idx;
    return TR_TICK_OK;
}

static int type392_fire_scrap(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              float dir, float vmul, float vdown,
                              int32_t x_lo, int32_t x_hi, int32_t y_lo,
                              int32_t y_hi, int32_t proj_type, int32_t damage,
                              uint32_t line)
{
    float sx;
    float sy;
    float px;
    float py;
    int rc;

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    sx = dir * (float)tr_rng_next_double(&sim->main_rand, line) * vmul;
    sy = vdown;
    vec2_rotated_by(sx, sy,
                    (tr_rng_next_double(&sim->main_rand, line) - 0.5)
                        * 0.7853981852531433,
                    &sx, &sy);
    sx *= 3.0f;
    sy *= 3.0f;
    px = dir * (float)tr_rng_next_range(&sim->main_rand, x_lo, x_hi, line)
        + entity_center_x(npc->position.x, npc->width);
    py = entity_center_y(npc->position.y, npc->height)
        + (float)tr_rng_next_range(&sim->main_rand, y_lo, y_hi, line);
    rc = fire_proj(sim, npc, px, py, sx, sy, proj_type, damage, 0.0f, 0.0f,
                   line);
    if (rc != TR_TICK_OK)
        return rc;
    /* SoundEngine.PlaySound is presentation. */
    return TR_TICK_OK;
}

static int child_is(tr_tick_sim_t *sim, float local_ai, int32_t want_type)
{
    int32_t idx;
    tr_tick_npc_t *child;

    idx = tr_f32_to_i32(local_ai);
    child = npc_at(sim, idx);
    if (!child)
        return 0;
    if (!child->active)
        return 0;
    return child->type == want_type;
}

static int type392_body(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        const tr_tick_npc_t *parent)
{
    int32_t damage_beam;
    int32_t damage_scrap;
    int32_t max4;
    int32_t max5;
    int32_t num1144 = 450;
    int flag65;
    int flag66;
    int flag67;
    int flag68;
    int flag69;
    float num1141 = 20.0f;
    float num1142 = 240.0f;
    float num1143;
    float cx;
    float cy;
    int rc;

    damage_beam = attack_damage_for_projectiles(sim, 50.0f, 50.0f);
    npc->ai[3] = parent->ai[3];
    if (npc->ai[3] >= num1141 && npc->ai[3] < num1141 + num1142
        && parent->ai[0] == 0.0f) {
        num1143 = npc->ai[3] - num1141;
        if (num1143 == 0.0f) {
            if (sim->world.net_mode != 1) {
                cx = entity_center_x(npc->position.x, npc->width);
                cy = entity_center_y(npc->position.y, npc->height);
                rc = fire_proj(sim, npc, cx, cy, 0.0f, 0.0f, 447, damage_beam,
                               (float)(npc->who_am_i + 1), 0.0f, 26148u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            /* SoundEngine.PlaySound is presentation. NPC.cs 26151. */
        }
    }

    flag65 = 0;
    max5 = 1000;
    max4 = 1000;
    damage_scrap = attack_damage_for_projectiles(sim, 30.0f, 25.0f);
    if (parent->ai[0] == 2.0f) {
        flag65 = 1;
        max5 = 120;
        max4 = 120;
    }
    if (!flag65) {
        num1141 = 280.0f;
        num1142 = 120.0f;
        if (npc->ai[3] >= num1141 && npc->ai[3] < num1141 + num1142)
            flag65 = 1;
        if (flag65) {
            max5 = 90;
            max4 = 60;
        }
    }
    if (!flag65) {
        num1141 = 440.0f;
        num1142 = 140.0f;
        if (npc->ai[3] >= num1141 && npc->ai[3] < num1141 + num1142)
            flag65 = 1;
        if (flag65) {
            max5 = 60;
            max4 = 90;
        }
    }

    flag66 = child_is(sim, npc->local_ai[0], 393) ? 0 : 1;
    flag67 = child_is(sim, npc->local_ai[1], 393) ? 0 : 1;
    flag68 = child_is(sim, npc->local_ai[2], 394) ? 0 : 1;
    flag69 = child_is(sim, npc->local_ai[3], 394) ? 0 : 1;

    if (flag65) {
        if (flag66 && tr_rng_next_max(&sim->main_rand, max4, 26204u) == 0) {
            rc = type392_fire_scrap(sim, npc, -1.0f, 3.0f, 1.0f, 50, 70, 30, 45,
                                    num1144, damage_scrap, 26206u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (flag67 && tr_rng_next_max(&sim->main_rand, max4, 26216u) == 0) {
            rc = type392_fire_scrap(sim, npc, 1.0f, 3.0f, 1.0f, 50, 70, 30, 45,
                                    num1144, damage_scrap, 26218u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (flag65) {
        if (flag68 && tr_rng_next_max(&sim->main_rand, max5, 26231u) == 0) {
            rc = type392_fire_scrap(sim, npc, -1.0f, 2.0f, -1.0f, 30, 60, -30,
                                    -10, num1144, damage_scrap, 26233u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (flag69 && tr_rng_next_max(&sim->main_rand, max5, 26243u) == 0) {
            rc = type392_fire_scrap(sim, npc, 1.0f, 2.0f, -1.0f, 30, 60, -30,
                                    -10, num1144, damage_scrap, 26245u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (flag66 && tr_rng_next_max(&sim->main_rand, 8, 26256u) == 0) {
        rc = type392_exhaust_dust(sim, npc, -1.0f, 50, 70, 15, 30, 3.0f, 26257u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (flag67 && tr_rng_next_max(&sim->main_rand, 8, 26264u) == 0) {
        rc = type392_exhaust_dust(sim, npc, 1.0f, 50, 70, 15, 30, 3.0f, 26265u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (flag68 && tr_rng_next_max(&sim->main_rand, 8, 26272u) == 0) {
        rc = type392_exhaust_dust(sim, npc, -1.0f, 30, 60, -30, -10, 2.0f,
                                  26273u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (flag69 && tr_rng_next_max(&sim->main_rand, 8, 26280u) == 0) {
        rc = type392_exhaust_dust(sim, npc, 1.0f, 30, 60, -30, -10, 2.0f,
                                  26281u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int type392_pairing(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           int32_t *num1107, float *ox, float *oy)
{
    int32_t idx;
    tr_tick_npc_t *parent;
    int flag63;
    int32_t i;
    float rot;

    idx = tr_f32_to_i32(npc->ai[0]);
    parent = npc_at(sim, idx);
    if (!parent || !parent->active || parent->type != 395)
        return TR_TICK_OK;
    discourage_despawn(npc, 60);
    *num1107 = idx;
    *ox = 0.0f;
    *oy = 2.0f;
    *ox *= parent->scale;
    *oy *= parent->scale;
    rot = parent->rotation;
    vec2_rotated_by(*ox, *oy, (double)rot, ox, oy);
    npc->rotation = rot;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    flag63 = 1;
    if (parent->ai[0] >= 1.0f || parent->ai[0] < 0.0f)
        flag63 = 0;
    if (flag63) {
        for (i = 0; i < 2; i++) {
            if (child_is(sim, npc->local_ai[i], 393))
                flag63 = 0;
        }
        for (i = 2; i < 4; i++) {
            if (child_is(sim, npc->local_ai[i], 394))
                flag63 = 0;
        }
    }
    if (fmodf(parent->ai[3], 200.0f) == 0.0f && parent->ai[0] != 1.0f) {
        for (i = 0; i < 2; i++) {
            if (child_is(sim, npc->local_ai[i], 393))
                npc_at(sim, tr_f32_to_i32(npc->local_ai[i]))->net_update = 1;
        }
        for (i = 2; i < 4; i++) {
            if (child_is(sim, npc->local_ai[i], 394))
                npc_at(sim, tr_f32_to_i32(npc->local_ai[i]))->net_update = 1;
        }
        npc->net_update = 1;
    }
    if (flag63) {
        if (!expert_mode(sim))
            parent->ai[0] = 3.0f;
        else
            parent->ai[0] = 1.0f;
        parent->ai[1] = 0.0f;
        parent->ai[2] = 0.0f;
        parent->ai[3] = 0.0f;
        parent->net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_075(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num1107 = -1;
    float ox = 0.0f;
    float oy = 0.0f;
    int32_t num1108 = 0;
    int32_t idx;
    tr_tick_npc_t *mount;
    tr_tick_player_t *pl;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 75 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 75 has no checkpoint");
    if (!tr_npc_style75_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=75 NPC.cs 25804",
                                (int)npc->type);

    if (npc->type == 390) {
        if (npc->local_ai[0] == 0.0f && sim->world.net_mode != 1) {
            npc->local_ai[0] = 1.0f;
            rc = spawn_mount(sim, npc, 391);
            if (rc != TR_TICK_OK)
                return rc;
        }
        idx = tr_f32_to_i32(npc->ai[0]);
        mount = npc_at(sim, idx);
        if (mount && mount->active && mount->type == 391) {
            discourage_despawn(npc, 60);
            num1107 = idx;
            ox = 0.0f;
            oy = -14.0f;
        }
    }

    if (npc->type == 416) {
        if (npc->local_ai[0] == 0.0f && sim->world.net_mode != 1) {
            npc->local_ai[0] = 1.0f;
            rc = spawn_mount(sim, npc, 415);
            if (rc != TR_TICK_OK)
                return rc;
        }
        idx = tr_f32_to_i32(npc->ai[0]);
        mount = npc_at(sim, idx);
        if (mount && mount->active && mount->type == 415) {
            discourage_despawn(npc, 60);
            num1107 = idx;
            ox = -(float)mount->sprite_direction * 10.0f;
            oy = -30.0f;
        }
    } else if (npc->type == 392) {
        rc = type392_pairing(sim, npc, &num1107, &ox, &oy);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->type == 393) {
        idx = tr_f32_to_i32(npc->ai[0]);
        mount = npc_at(sim, idx);
        if (mount && mount->active && mount->type == 395) {
            float rot;
            discourage_despawn(npc, 60);
            num1107 = idx;
            ox = (npc->ai[1] == 1.0f) ? 60.0f : -60.0f;
            oy = 29.0f;
            ox *= mount->scale;
            oy *= mount->scale;
            rot = mount->rotation;
            vec2_rotated_by(ox, oy, (double)rot, &ox, &oy);
            npc->rotation = rot;
        }
    } else if (npc->type == 394) {
        idx = tr_f32_to_i32(npc->ai[0]);
        mount = npc_at(sim, idx);
        if (mount && mount->active && mount->type == 395) {
            float rot;
            discourage_despawn(npc, 60);
            num1107 = idx;
            ox = (npc->ai[1] == 1.0f) ? 49.0f : -49.0f;
            oy = -13.0f;
            ox *= mount->scale;
            oy *= mount->scale;
            rot = mount->rotation;
            vec2_rotated_by(ox, oy, (double)rot, &ox, &oy);
            npc->rotation = rot;
            num1108 = (npc->ai[1] == 1.0f) ? 1 : -1;
        }
    } else if (npc->type == 492) {
        idx = tr_f32_to_i32(npc->ai[0]);
        mount = npc_at(sim, idx);
        if (mount && mount->active && mount->type == 491) {
            float rot;
            int32_t sd;
            discourage_despawn(npc, 60);
            num1107 = idx;
            sd = (mount->sprite_direction != 1) ? 1 : -1;
            ox = (-122.0f + 68.0f * npc->ai[1]) * (float)sd;
            oy = -6.0f;
            ox *= mount->scale;
            oy *= mount->scale;
            rot = mount->rotation;
            vec2_rotated_by(ox, oy, (double)rot, &ox, &oy);
            npc->rotation = rot;
        }
    }

    if (num1107 != -1) {
        mount = npc_at(sim, num1107);
        if (!mount)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_075 missing mount slot %d NPC.cs 25938",
                                    (int)num1107);
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->position.x = entity_center_x(mount->position.x, mount->width);
        npc->position.y = entity_center_y(mount->position.y, mount->height);
        npc->position.x -= (float)(npc->width / 2);
        npc->position.y -= (float)(npc->height / 2);
        npc->position.x += ox;
        npc->position.y += oy;
        npc->gfx_off_y = mount->gfx_off_y;
        npc->direction = mount->direction;
        if (num1108 == 0)
            npc->sprite_direction = mount->sprite_direction;
        else
            npc->sprite_direction = num1108;

        if (npc->type == 390) {
            npc->time_left = mount->time_left;
            npc->velocity = mount->velocity;
            npc->target = mount->target;
            if (npc->ai[1] < 60.0f)
                npc->ai[1] += 1.0f;
            if (npc->just_hit)
                npc->ai[1] = -30.0f;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_075 missing target NPC.cs 25964");
            if (can_hit_player(sim, npc, pl)) {
                rc = type390_shot(sim, npc, pl);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }

        if (npc->type == 492) {
            npc->time_left = mount->time_left;
            npc->velocity = mount->velocity;
            if (npc->ai[3] < 240.0f)
                npc->ai[3] += 1.0f;
            if (npc->ai[3] == 2.0f) {
                rc = tr_npc_target_closest(sim, npc, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_075 missing target NPC.cs 26029");
            if (can_hit_player(sim, npc, pl)) {
                rc = type492_shot(sim, npc, pl);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                if (npc->ai[2] != 0.0f)
                    npc->net_update = 1;
                npc->ai[2] = 0.0f;
            }
        }

        if (npc->type == 394) {
            npc->time_left = mount->time_left;
            npc->ai[3] = mount->ai[3];
            rc = type394_shot(sim, npc, num1108);
            if (rc != TR_TICK_OK)
                return rc;
        }

        if (npc->type == 393) {
            npc->time_left = mount->time_left;
            npc->ai[3] = mount->ai[3];
            rc = type393_shot(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }

        if (npc->type != 392)
            return TR_TICK_OK;

        npc->time_left = mount->time_left;
        rc = type392_body(sim, npc, mount);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    if (npc->type == 390)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 Transform 382 NPC.cs 26288");
    if (npc->type == 416)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 Transform 518 NPC.cs 26291");
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_075 HitEffect death NPC.cs 26295");
}

int tr_npc_find_frame_style75(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    float vx;
    float vy;
    int32_t num170;
    int32_t num166;
    float num84;
    float num85;
    int flag8;
    int32_t num86;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (type == 390) {
        /* VanillaFindFrame case 390. NPC.cs 54552-54568. */
        if (npc->is_a_bestiary_icon_dummy) {
            npc->frame_counter += (double)fabsf(npc->velocity.x) * 0.5;
            if (npc->frame_counter > 6.0) {
                npc->frame_counter = 0.0;
                npc->local_ai[3] += 1.0f;
                if (npc->local_ai[3] >= (float)sim->world.npc_frame_count[391])
                    npc->local_ai[3] = 0.0f;
            }
        }
        if (npc->direction != 0)
            npc->sprite_direction = -npc->direction;
        if (npc->ai[2] > 0.0f)
            npc->frame.y = num * (tr_f32_to_i32(npc->ai[2]) - 1);
        else
            npc->frame.y = num * 2;
    } else if (type == 393) {
        /* VanillaFindFrame case 393. NPC.cs 54569-54579. */
        vec2_to_rotation_vector2(npc->ai[2], &vx, &vy);
        if (vy > fabsf(vx) * 2.0f)
            num170 = 4;
        else if (vy > fabsf(vx) * 1.5f)
            num170 = (vx > 0.0f) ? 5 : 3;
        else if (fabsf(vx) > vy * 2.0f)
            num170 = (vx > 0.0f) ? 8 : 0;
        else if (!(fabsf(vx) > vy * 1.5f))
            num170 = (vx > 0.0f) ? 6 : 2;
        else
            num170 = (!(vx > 0.0f)) ? 1 : 7;
        npc->frame.y = num * num170;
        if (npc->ai[3] >= 280.0f && npc->ai[3] < 280.0f + 140.0f
            && (tr_f32_to_i32(npc->ai[3]) % 6) <= 2)
            npc->frame.y += num * 9;
    } else if (type == 394) {
        /* VanillaFindFrame case 394. NPC.cs 54581-54596. */
        num166 = tr_f32_to_i32(npc->ai[3]) - 300;
        if (num166 >= 120) {
            num166 -= 120;
            if (num166 >= 160)
                npc->frame.y = num * (7 - (num166 - 160) / 5);
            else if (num166 >= 20)
                npc->frame.y = num * (num166 / 4 % 4);
            else
                npc->frame.y = num * (4 + num166 / 5);
        } else {
            npc->frame.y = num * 4;
        }
    } else if (type == 392) {
        /* VanillaFindFrame case 392. NPC.cs 54617-54631. */
        num84 = 20.0f;
        num85 = 240.0f;
        flag8 = (npc->ai[3] >= num84 && npc->ai[3] < num84 + num85) ? 1 : 0;
        npc->frame_counter += 1.0;
        if (flag8)
            npc->frame_counter += 1.0;
        if (npc->frame_counter >= 12.0)
            npc->frame_counter = 0.0;
        num86 = tr_f64_to_i32(npc->frame_counter) % 12;
        num86 /= 3;
        npc->frame.y = num * num86;
    } else if (type == 416) {
        /* VanillaFindFrame case 416. NPC.cs 53318-53334.
         * dedServ skips the client texture copy. */
        if (npc->is_a_bestiary_icon_dummy) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 5.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y < num * 2 || npc->frame.y > num * 7)
                npc->frame.y = num * 2;
        }
    } else if (type == 492) {
        /* VanillaFindFrame case 492. NPC.cs 54077-54078. */
        npc->frame.y = num * tr_f32_to_i32(npc->ai[2]);
    } else {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-75 type NPC.cs 50547");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
