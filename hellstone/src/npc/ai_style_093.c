/* Exact port of the inline aiStyle 93 body (Flying Dutchman).
 * Oracle: NPC.cs 30142-30239. Census ai_styles.json style=93 type 491.
 * FindFrame: type 491 has no VanillaFindFrame case. NPC.cs 50557 switch.
 * Unknown types fail closed. Pirate dump (NPC.cs 30173) and all-cannon
 * StrikeNPCNoInteraction (NPC.cs 30168) stay fail-closed until a fixture
 * reaches them. Dust.NewDust is screen-culled under the dedicated-server
 * fixtures (Dust.cs 158-165); Next(2)/NextFloat still run. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style93_types[] = {
    491
};

int tr_npc_style93_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style93_types) / sizeof(k_style93_types[0]); i++) {
        if (k_style93_types[i] == type)
            return 1;
    }
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-77. width/2 is integer division. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static int32_t math_sign_f32(float v)
{
    /* System.Math.Sign(float). */
    if (v > 0.0f)
        return 1;
    if (v < 0.0f)
        return -1;
    return 0;
}

static float mathhelper_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 237. */
    return a + (b - a) * t;
}

static void vec2_rotated_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = x * c - y * s;
    *oy = x * s + y * c;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_ground_solid(tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    uint16_t typ;
    if (!tile_nactive(w, x, y))
        return 0;
    typ = tile_type_at(w, x, y);
    if (typ >= 699)
        return -1;
    if (!sim->world.tile_solid[typ])
        return 0;
    if (sim->world.tile_solid_top[typ])
        return 0;
    return 1;
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    return &sim->npcs[i];
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static int dust_newdust_culled(const tr_tick_sim_t *sim, float px, float py)
{
    /* Dust.NewDust. Dust.cs 145-165. Returns 1 if the call is a no-op
     * with no RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen)
        return 1;
    if (sim->world.net_mode == 2)
        return 1;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(px);
    vy = tr_f32_to_i32(py);
    return !rect_intersects(rx, ry, rw, rh, vx, vy, 10, 10);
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
        f->b = v ? 1u : 0u;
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

static int spawn_cannons(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num1452;
    int32_t nx;
    int32_t ny;
    int32_t slot;
    int rc;
    tr_tick_npc_t *cannon;
    float cx;
    float cy;

    /* NPC.cs 30144-30154. netMode != 1. */
    npc->local_ai[0] = 1.0f;
    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    for (num1452 = 0; num1452 < 4; num1452++) {
        nx = tr_f32_to_i32(cx) + num1452 * 40 - 150;
        ny = tr_f32_to_i32(cy);
        rc = tr_npc_new(sim, nx, ny, 492, npc->who_am_i,
                        (float)npc->who_am_i, (float)num1452, 0.0f,
                        (float)(60 * num1452), 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= 200)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_093 NewNPC slot %d NPC.cs 30147", slot);
        cannon = npc_at(sim, slot);
        if (!cannon)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_093 NewNPC slot %d NPC.cs 30147", slot);
        rc = tr_npc_target_closest(sim, cannon, 0);
        if (rc != TR_TICK_OK)
            return rc;
        cannon->time_left = 600;
        cannon->net_update = 1;
        npc->ai[num1452] = (float)slot;
    }
    npc->net_update = 1;
    return TR_TICK_OK;
}

static int check_cannons(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *all_dead)
{
    int32_t i;
    int32_t idx;
    tr_tick_npc_t *other;
    int flag87 = 1;

    /* NPC.cs 30157-30166. */
    for (i = 0; i < 4; i++) {
        if (npc->ai[i] >= 0.0f) {
            idx = tr_f32_to_i32(npc->ai[i]);
            if (idx < 0 || idx >= 200)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_093 cannon index NPC.cs 30159");
            other = npc_at(sim, idx);
            if (!other)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_093 cannon slot NPC.cs 30159");
            if (!other->active || other->type != 492) {
                npc->ai[i] = -1.0f;
                npc->net_update = 1;
            } else {
                flag87 = 0;
            }
        }
    }
    *all_dead = flag87;
    return TR_TICK_OK;
}

static int hover_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num1464;
    float cx;
    float cy;
    float vx;
    float vy;
    float rx;
    float ry;
    tr_ck_value_t *slot;
    int rc;

    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    /* NPC.cs 30227-30238. Next(2) always; NextFloat pair then NewDust. */
    for (num1464 = 0; num1464 < 2; num1464++) {
        if (tr_rng_next_max(&sim->main_rand, 2, 30228u) == 0)
            continue;
        vx = ((float)tr_rng_next_double(&sim->main_rand, 30229u) - 0.5f)
            * (float)(npc->width - 70);
        vy = ((float)tr_rng_next_double(&sim->main_rand, 30229u) - 0.5f) * 20.0f
            + (float)(npc->height / 2) + 10.0f;
        vec2_rotated_by(vx, vy, (double)npc->rotation, &rx, &ry);
        if (!dust_newdust_culled(sim, cx, cy))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust on-screen NPC.cs 30230");
        rc = dust_slot6000(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        dust_set_vec2(slot, "position", cx + rx, cy + ry);
        dust_set_vec2(slot, "velocity", 0.0f, 0.0f);
        dust_set_bool(slot, "noGravity", 1);
        dust_set_bool(slot, "noLight", 1);
        dust_set_f32(slot, "fadeIn", 1.5f);
        dust_set_f32(slot, "scale", 0.5f);
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_093(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int all_dead = 0;
    int32_t num1456;
    int32_t num1457;
    int32_t num1458;
    int32_t max_y;
    float num1460;
    float num1463;
    const tr_world_t *w;
    tr_tick_player_t *pl;
    int ground;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_093 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_093 has no checkpoint");
    if (!tr_npc_style93_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=93 NPC.cs 30142",
                                (int)npc->type);

    /* NPC.cs 30144-30155. */
    if (sim->world.net_mode != 1 && npc->local_ai[0] == 0.0f) {
        rc = spawn_cannons(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    rc = check_cannons(sim, npc, &all_dead);
    if (rc != TR_TICK_OK)
        return rc;
    if (all_dead)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StrikeNPCNoInteraction AI_093 NPC.cs 30168");

    /* NPC.cs 30173-30180. */
    if (sim->world.net_mode != 1
        && tr_rng_next_max(&sim->main_rand, 300, 30173u) == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented pirate dump NewNPC AI_093 NPC.cs 30173");

    /* NPC.cs 30182-30183. */
    npc->local_ai[3] += 1.0f;
    if (npc->local_ai[3] >= 64.0f)
        npc->local_ai[3] = 0.0f;

    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    /* NPC.cs 30186-30199. (int)Center.X / 16 is trunc then integer / 16. */
    num1456 = tr_f32_to_i32(npc_center_x(npc)) / 16
        + math_sign_f32(npc->velocity.x) * 10;
    num1457 = tr_f32_to_i32(npc->position.y + (float)npc->height) / 16;
    num1458 = 0;
    w = &sim->ck->world;
    max_y = sim->world.max_tiles_y;
    ground = tile_ground_solid(sim, w, num1456, num1457);
    if (ground < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_093 tileSolid type NPC.cs 30189");
    if (ground) {
        num1458 = 1;
    } else {
        for (; num1458 < 150 && num1457 + num1458 < max_y; num1458++) {
            int32_t num1459 = num1457 + num1458;
            ground = tile_ground_solid(sim, w, num1456, num1459);
            if (ground < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_093 tileSolid type NPC.cs 30195");
            if (ground) {
                num1458--;
                break;
            }
        }
    }

    /* NPC.cs 30202-30219. */
    num1460 = (float)(num1458 * 16);
    if (num1460 < 350.0f) {
        float num1461 = num1460 - 350.0f;
        if (num1461 < -4.0f)
            num1461 = -4.0f;
        npc->velocity.y = mathhelper_lerp(npc->velocity.y, num1461, 0.05f);
    } else if (num1460 > 450.0f) {
        float num1462 = num1460 - 350.0f;
        if (num1462 > 4.0f)
            num1462 = 4.0f;
        npc->velocity.y = mathhelper_lerp(npc->velocity.y, num1462, 0.05f);
    } else {
        npc->velocity.y *= 0.95f;
    }

    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_093 target NPC.cs 30221");
    num1463 = player_center_x(pl) - npc_center_x(npc);
    if (fabsf(num1463) >= 300.0f
        && (fabsf(npc->velocity.x) < 6.0f
            || math_sign_f32(npc->velocity.x) != npc->direction))
        npc->velocity.x += (float)npc->direction * 0.06f;

    /* NPC.cs 30225-30226. */
    npc->rotation = npc->velocity.x * 0.025f;
    npc->sprite_direction = -math_sign_f32(npc->velocity.x);
    return hover_dust(sim, npc);
}

int tr_npc_find_frame_style93(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 491 has no VanillaFindFrame case. NPC.cs 50557 switch. */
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
    if (!tr_npc_style93_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-93 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
