/* Exact port of the inline aiStyle 94 body (celestial pillars).
 * Oracle: NPC.cs 30240-30576. Census ai_styles.json style=94 CelestialPillar.
 * Types: 422 Vortex Pillar, 493 Stardust Pillar, 507 Nebula Pillar,
 * 517 Solar Pillar. Unknown types fail closed.
 * FindFrame: no VanillaFindFrame case for these types. NPC.cs 50535-50547
 * and 58637-58685. Death (ai[2]==1), HitEffect, and the per-pillar spawn
 * sites stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/checkpoint.h"
#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style94_types[] = {
    422, 493, 507, 517
};

int tr_npc_style94_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style94_types) / sizeof(k_style94_types[0]); i++) {
        if (k_style94_types[i] == type)
            return 1;
    }
    return 0;
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-77. width/2 is integer division. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_distance(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static float next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void rot_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = x * c - y * s;
    *oy = x * s + y * c;
}

static void rot_by_random(tr_tick_sim_t *sim, float x, float y, double max_radians,
                          uint32_t site, float *ox, float *oy)
{
    /* Utils.RotatedByRandom. Utils.cs 988. */
    double rad;

    rad = tr_rng_next_double(&sim->main_rand, site) * max_radians
        - tr_rng_next_double(&sim->main_rand, site) * max_radians;
    rot_by(x, y, rad, ox, oy);
}

static float mathhelper_clamp(float value, float minv, float maxv)
{
    /* FNA MathHelper.Clamp. max first, then min. */
    if (value > maxv)
        value = maxv;
    if (value < minv)
        value = minv;
    return value;
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue. Utils.cs 198-218. */
    if (clamped) {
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
    }
    return (t - from) / (to - from);
}

static int32_t i32_abs(int32_t v)
{
    if (v < 0)
        return -v;
    return v;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int cond_is_solid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t t;

    /* Conditions.IsSolid. WorldBuilding/Conditions.cs 43-54. */
    if (!tr_worldgen_in_world(x, y, 10, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return 0;
    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    if ((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if ((int32_t)t >= 699)
        return -1;
    return sim->world.tile_solid[t] != 0;
}

static int search_down_solid(tr_tick_sim_t *sim, int32_t ox, int32_t oy,
                             int32_t max_distance, int32_t *rx, int32_t *ry)
{
    /* Searches.Down.Find + IsSolid. Searches.cs 47-64 / Chain 111. */
    int32_t i;

    for (i = 0; i < max_distance && oy + i < sim->world.max_tiles_y; i++) {
        int solid = cond_is_solid(sim, ox, oy + i);
        if (solid < 0)
            return -1;
        if (solid) {
            *rx = ox;
            *ry = oy + i;
            return 1;
        }
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    if (i >= sim->player_count)
        return NULL;
    return &sim->players[i];
}

static int32_t count_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.CountNPCS. NPC.cs 58955-58965. */
    int32_t n = 0;
    int32_t i;
    int32_t cap = sim->npc_count;

    if (cap > 200)
        cap = 200;
    if (cap > TR_TICK_SIM_NPC_CAP)
        cap = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < 200 && i < cap; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            n++;
    }
    return n;
}

static int can_hit_line_centers(tr_tick_sim_t *sim, float ax, float ay,
                                float bx, float by)
{
    tr_collision_query_t cq;

    /* Collision.CanHitLine(Center, 0, 0, Center, 0, 0). NPC.cs 30485. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit_line(&cq, ax, ay, 0, 0, bx, by, 0, 0);
}

static int32_t shield_for_type(const tr_tick_sim_t *sim, int32_t type)
{
    switch (type) {
    case 517:
        return sim->world.npc_shield_strength_tower_solar;
    case 422:
        return sim->world.npc_shield_strength_tower_vortex;
    case 507:
        return sim->world.npc_shield_strength_tower_nebula;
    case 493:
        return sim->world.npc_shield_strength_tower_stardust;
    default:
        return 0;
    }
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

static void dust_set_vec2(tr_ck_value_t *slot, const char *name, float x, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static void dust_set_color(tr_ck_value_t *slot, uint8_t r, uint8_t g, uint8_t b,
                           uint8_t a)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "color");
    if (f && f->kind == TR_CK_KIND_COLOR) {
        f->u.color.r = r;
        f->u.color.g = g;
        f->u.color.b = b;
        f->u.color.a = a;
    }
}

static float dust_get_vy(tr_ck_value_t *slot)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0.0f;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2)
        return f->u.vec2.y;
    return 0.0f;
}

static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y,
                           int32_t line)
{
    /* Dust.NewDust. Dust.cs 145-165. netMode 2, paused, gen, menu, and the
     * screen rectangle return 6000 with no RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs %d",
                            (int)line);
}

static int pillar_idle_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                            int32_t plume_type, int black, int32_t line_first,
                            int32_t line_loop)
{
    /* Shared idle dust for types 422/493/507/517. NPC.cs 30416-30563. */
    float cx;
    float cy;
    float left_x;
    float left_y;
    tr_ck_value_t *slot;
    int32_t n;
    int rc;

    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    left_x = npc->position.x;
    left_y = npc->position.y + (float)(npc->height / 2);
    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;

    if (tr_rng_next_max(&sim->main_rand, 5, (uint32_t)line_first) == 0) {
        float rx;
        float ry;
        float sc;
        float px;
        float py;
        float old_vy;

        rc = dust_new_culled(sim, left_x, left_y, line_first);
        if (rc != TR_TICK_OK)
            return rc;
        rot_by_random(sim, 0.0f, 1.0f, 2.094395160675049, (uint32_t)line_first,
                      &rx, &ry);
        sc = 0.8f + next_float(sim, (uint32_t)line_first) * 0.2f;
        px = cx + rx * (float)(npc->width / 2) * sc;
        py = cy + ry * (float)(npc->height / 2) * sc;
        dust_set_vec2(slot, "position", px, py);
        old_vy = dust_get_vy(slot);
        dust_set_vec2(slot, "velocity", 0.0f, fabsf(old_vy) * 0.25f);
    }

    for (n = 0; n < 3; n++) {
        if (tr_rng_next_max(&sim->main_rand, 5, (uint32_t)line_loop) == 0) {
            float ox;
            float oy;
            float old_vy;
            float inner;

            ox = (float)(-npc->width) * (0.33f - 0.11f * (float)n);
            oy = -20.0f;
            rc = dust_new_culled(sim,
                                 entity_center_x(npc->position.x, npc->width) + ox,
                                 npc->position.y + oy, line_loop);
            if (rc != TR_TICK_OK)
                return rc;
            old_vy = dust_get_vy(slot);
            inner = old_vy - (float)n + npc->velocity.y - 4.0f;
            dust_set_vec2(slot, "velocity", 0.0f, (0.0f - fabsf(inner)) * 1.0f);
            dust_set_bool(slot, "noGravity", 1u);
            dust_set_f32(slot, "fadeIn", 1.0f);
            if (black)
                dust_set_color(slot, 0u, 0u, 0u, 255u);
            dust_set_f32(slot, "scale",
                         1.0f + next_float(sim, (uint32_t)line_loop)
                             + (float)n * 0.3f);
        }
    }
    return TR_TICK_OK;
}

static int hover_height(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 30387-30407. */
    int32_t origin_x;
    int32_t origin_y;
    int32_t rx = 0;
    int32_t ry = 0;
    int found;
    float bottom_y;

    origin_x = tr_f32_to_i32(entity_center_x(npc->position.x, npc->width)) >> 4;
    origin_y = tr_f32_to_i32(npc->position.y + (float)npc->height) >> 4;
    if (tr_worldgen_in_world(origin_x, origin_y, 20, sim->world.max_tiles_x,
                             sim->world.max_tiles_y)
        && tile_in(&sim->ck->world, origin_x, origin_y)) {
        found = search_down_solid(sim, origin_x, origin_y, 10, &rx, &ry);
        if (found < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented IsSolid tile type NPC.cs 30393");
        if (found) {
            float num1473 = 1.0f
                - (float)i32_abs(origin_y - ry) / 10.0f;
            npc->position.y -= 1.5f * num1473;
        } else {
            found = search_down_solid(sim, origin_x, origin_y, 20, &rx, &ry);
            if (found < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented IsSolid tile type NPC.cs 30397");
            if (!found) {
                float num1474 = 1.0f;
                found = search_down_solid(sim, origin_x, origin_y, 30, &rx, &ry);
                if (found < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented IsSolid tile type NPC.cs 30399");
                if (found)
                    num1474 = get_lerp_value(20.0f, 30.0f,
                                             (float)i32_abs(origin_y - ry), 1);
                npc->position.y += 1.5f * num1474;
            }
        }
    }

    bottom_y = npc->position.y + (float)npc->height;
    if (!sim->world.remix_world && !sim->world.get_good_world
        && (double)bottom_y > sim->world.world_surface * 16.0 - 100.0)
        npc->position.y = (float)sim->world.world_surface * 16.0f
            - (float)npc->height - 100.0f;
    return TR_TICK_OK;
}

static int spawn_stardust(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          const tr_tick_player_t *pl)
{
    float cx;
    float cy;
    float pcx;
    float pcy;
    float dist;

    /* NPC.cs 30434-30438. */
    if (npc->ai[1] > 0.0f)
        npc->ai[1] -= 1.0f;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (npc->ai[1] > 0.0f)
        return TR_TICK_OK;
    if (!pl->active || pl->dead)
        return TR_TICK_OK;
    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    pcx = entity_center_x(pl->position.x, pl->width);
    pcy = entity_center_y(pl->position.y, pl->height);
    dist = vec2_distance(cx, cy, pcx, pcy);
    if (dist < 1080.0f && pl->position.y - npc->position.y < 400.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SpawnStardustMark_StardustTower NPC.cs 30438");
    return TR_TICK_OK;
}

static int spawn_vortex(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        const tr_tick_player_t *pl)
{
    float cx;
    float cy;
    float pcx;
    float pcy;
    float dist;
    int hit;

    /* NPC.cs 30482-30541. */
    if (npc->ai[1] > 0.0f)
        npc->ai[1] -= 1.0f;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (!pl->active || pl->dead)
        return TR_TICK_OK;
    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    pcx = entity_center_x(pl->position.x, pl->width);
    pcy = entity_center_y(pl->position.y, pl->height);
    dist = vec2_distance(cx, cy, pcx, pcy);
    if (npc->ai[1] <= 0.0f && dist < 3240.0f) {
        hit = can_hit_line_centers(sim, cx, cy, pcx, pcy);
        if (!hit)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented NewProjectile 578/579 NPC.cs 30485");
    }
    if (npc->ai[1] <= 0.0f && dist < 1080.0f
        && pl->position.y - npc->position.y < 400.0f
        && count_npcs(sim, 427) + count_npcs(sim, 426) * 3 + count_npcs(sim, 428) < 20)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NewProjectile 579 spawn loop NPC.cs 30505");
    return TR_TICK_OK;
}

static int spawn_solar(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                       const tr_tick_player_t *pl)
{
    float cx;
    float cy;
    float pcx;
    float pcy;
    float dist;

    /* NPC.cs 30565-30575. */
    if (npc->ai[1] > 0.0f)
        npc->ai[1] -= 1.0f;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (npc->ai[1] > 0.0f)
        return TR_TICK_OK;
    if (!pl->active || pl->dead)
        return TR_TICK_OK;
    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    pcx = entity_center_x(pl->position.x, pl->width);
    pcy = entity_center_y(pl->position.y, pl->height);
    dist = vec2_distance(cx, cy, pcx, pcy);
    if (dist < 1080.0f && pl->position.y - npc->position.y < 700.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NewNPC 519 Solar Fragment NPC.cs 30571");
    return TR_TICK_OK;
}

int tr_npc_ai_style_094(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    float ang;
    tr_tick_player_t *pl;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_094 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_094 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style94_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=94 NPC.cs 30240",
                                (int)type);

    /* Death / shield-break visual. NPC.cs 30241-30330. */
    if (npc->ai[2] == 1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented pillar ai[2]==1 death NPC.cs 30241");

    /* NPC.cs 30332-30357. PlaySound is presentation and has no RNG. */
    if (npc->ai[3] > 0.0f) {
        npc->ai[3] += 1.0f;
        if (npc->ai[3] > 120.0f)
            npc->ai[3] = 0.0f;
    }

    /* NPC.cs 30359-30372. */
    npc->dont_take_damage = (shield_for_type(sim, type) != 0) ? 1u : 0u;

    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_094 missing target NPC.cs 30375");

    /* NPC.cs 30375-30385. */
    if (vec2_distance(entity_center_x(pl->position.x, pl->width),
                      entity_center_y(pl->position.y, pl->height),
                      entity_center_x(npc->position.x, npc->width),
                      entity_center_y(npc->position.y, npc->height)) > 2000.0f)
        npc->local_ai[0] += 1.0f;
    if (npc->local_ai[0] >= 60.0f && sim->world.net_mode != 1) {
        npc->local_ai[0] = 0.0f;
        npc->net_update = 1;
        npc->life = tr_f32_to_i32(mathhelper_clamp((float)(npc->life + 200),
                                                   0.0f, (float)npc->life_max));
    } else {
        npc->local_ai[0] = 0.0f;
    }

    /* NPC.cs 30387. (float)Math.PI * 2f * ai[0] / 300f then Sin then * 0.5f. */
    ang = ((float)3.14159265358979323846 * 2.0f * npc->ai[0]) / 300.0f;
    npc->velocity.x = 0.0f;
    npc->velocity.y = (float)sin((double)ang) * 0.5f;

    rc = hover_height(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;

    npc->ai[0] += 1.0f;
    if (npc->ai[0] >= 300.0f) {
        npc->ai[0] = 0.0f;
        npc->net_update = 1;
    }

    if (type == 493) {
        rc = pillar_idle_dust(sim, npc, 135, 0, 30416, 30424);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spawn_stardust(sim, npc, pl);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (type == 507) {
        rc = pillar_idle_dust(sim, npc, 242, 1, 30442, 30450);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (type == 422) {
        rc = pillar_idle_dust(sim, npc, 229, 1, 30463, 30471);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spawn_vortex(sim, npc, pl);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (type != 517)
        return TR_TICK_OK;

    rc = pillar_idle_dust(sim, npc, 6, 0, 30547, 30555);
    if (rc != TR_TICK_OK)
        return rc;
    rc = spawn_solar(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style94(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Types 422/493/507/517 have no VanillaFindFrame case. NPC.cs 58637. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style94_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-94 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
