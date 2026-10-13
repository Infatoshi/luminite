/* Exact port of the inline aiStyle 93 body (Flying Dutchman).
 * Oracle: NPC.cs 30142-30239. Census ai_styles.json style=93 type 491.
 * FindFrame: type 491 has no VanillaFindFrame case. NPC.cs 50557 switch.
 * Unknown types fail closed. Pirate dump (NPC.cs 30173) and all-cannon
 * StrikeNPCNoInteraction (NPC.cs 30168) stay fail-closed until a fixture
 * reaches them. Dust.NewDust is screen-culled under the dedicated-server
 * fixtures (Dust.cs 158-165); Next(2)/NextFloat still run. */

#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"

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
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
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




static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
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
    int32_t idx;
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
        {
            idx = 6000;

            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 228, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                                 1.0f, &idx);
            if (rc != TR_TICK_OK)
                return rc;
            slot = tr_npc_dust_obj(sim, idx);
        }
        dust_set_vec2(slot, "position", cx + rx, cy + ry);
        dust_set_vec2(slot, "velocity", 0.0f, 0.0f);
        dust_set_bool(slot, "noGravity", 1);
        dust_set_bool(slot, "noLight", 1);
        dust_set_f32(slot, "fadeIn", 1.5f);
        dust_set_f32(slot, "scale", 0.5f);
        /* The tree pool is still the live copy; mirror the slot into
         * sim->dust[] for the typed readers landing later. */
        rc = tr_world_dust_typed_sync_slot(sim, idx);
        if (rc != TR_TICK_OK)
            return rc;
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
    if (all_dead) {
        /* StrikeNPCNoInteraction(9999, 0f, 0): InstantKill. NPC.cs 30168,
         * 65569-65587. */
        tr_npc_hit_info_t hit;
        int32_t dealt = 0;

        memset(&hit, 0, sizeof(hit));
        hit.instant_kill = 1;
        return tr_npc_strike_npc_hit(sim, npc->who_am_i, &hit, 0, 1, &dealt);
    }

    /* NPC.cs 30173-30180. */
    if (sim->world.net_mode != 1
        && tr_rng_next_max(&sim->main_rand, 300, 30173u) == 0) {
        /* A pirate jumps overboard. */
        static const int32_t k_pirates[4] = { 213, 215, 214, 212 };
        float vx = ((float)tr_rng_next_double(&sim->main_rand, 30174u) - 0.5f)
            * (float)(npc->width - 70);
        float vy = ((float)tr_rng_next_double(&sim->main_rand, 30174u) - 0.5f) * 20.0f
            - (float)(npc->height / 2) - 20.0f;
        float rx, ry;
        int32_t pt, slot = 200;

        vec2_rotated_by(vx, vy, (double)npc->rotation, &rx, &ry);
        rx += npc_center_x(npc);
        ry += npc_center_y(npc);
        pt = k_pirates[tr_rng_next_max(&sim->main_rand, 4, 30176u)];
        rc = tr_npc_new(sim, tr_f32_to_i32(rx), tr_f32_to_i32(ry), pt, 0, 0.0f, 0.0f,
                        0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        {
            float nvx = ((float)tr_rng_next_double(&sim->main_rand, 30177u) - 0.5f) * 5.0f;

            if (slot >= 0 && slot < sim->npc_count) {
                tr_tick_npc_t *p = &sim->npcs[slot];

                p->velocity.x = nvx + npc->velocity.x;
                p->velocity.y = -8.01f + npc->velocity.y;
                p->net_update = 1;
                p->time_left = 600;
            }
        }
    }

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
