/* Exact port of the inline aiStyle 39 tortoise/shelly body.
 * Oracle: NPC.cs 20453-20881. Census ai_styles.json style=39.
 * Types: 153 Giant Tortoise, 154 Ice Tortoise, 417 Solar Sroller,
 * 496 Giant Shelly, 497 Giant Shelly 2.
 * Fixtures reach 153 walk/wind-up/roll/cooldown and 154 walk.
 * Type 417 unique branches and 496/497 FindFrame stay fail-closed. */

#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style39_types[] = {
    153, 154, 417, 496, 497
};

int tr_npc_style39_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style39_types) / sizeof(k_style39_types[0]); i++) {
        if (k_style39_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state) return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y)) return 0;
    bits = w->state[tid(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_safe(const tr_world_t *w, int32_t x, int32_t y)
{
    /* Framing.GetTileSafely. Framing.cs 411-423. OOB is a new Tile (type 0). */
    if (!tile_in(w, x, y)) return 0;
    return w->tile_type[tid(w, x, y)];
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int tile_top_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s;
    if (!tile_in(w, x, y)) return 0;
    s = (int)((w->state[tid(w, x, y)].bits & TR_STATE_SLOPE_MASK)
              >> TR_STATE_SLOPE_SHIFT);
    return s == 1 || s == 2;
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}

static int main_tile_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid_top[type] != 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int style39_can_hit_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;
    const tr_tick_player_t *pl;
    int32_t ti;

    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = &sim->players[ti];
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}






static int style39_type154_walk_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    /* NPC.cs 20504-20514. Next(10) after netOffset. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (tr_rng_next_max(&sim->main_rand, 10, 20506u) != 0) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    {
        /* NewDust(position, w, h, 67, v * 0.5, 90, default, 1.5f), noGravity,
         * velocity *= 0.2. NPC.cs 20507. */
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                             npc->height, 67, npc->velocity.x * 0.5f,
                             npc->velocity.y * 0.5f, 90, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}

static int style39_type154_roll_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    /* NPC.cs 20665-20672. Next(3) before netOffset. */
    if (tr_rng_next_max(&sim->main_rand, 3, 20665u) >= 2)
        return TR_TICK_OK;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    {
        /* NewDust(position, w, h, 67, v * 0.5, 90, default, 1.5f), noGravity,
         * velocity *= 0.2. NPC.cs 20667. */
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                             npc->height, 67, npc->velocity.x * 0.5f,
                             npc->velocity.y * 0.5f, 90, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}

static int attack_damage_lerp(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              float normal, float expert, int32_t *out)
{
    /* NPC.GetAttackDamage_LerpBetweenFinalValues. NPC.cs 1179-1185:
     * amount = expertMode ? 1 : 0 (Journey mode reads strengthMultiplier,
     * not ported: fail closed), (int)MathHelper.Lerp(normal, expert, amount). */
    float amount = tr_npc_expert_mode(sim) ? 1.0f : 0.0f;

    if (npc->strength_multiplier != 1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented journey GetAttackDamage NPC.cs 1182");
    *out = tr_f32_to_i32(normal + (expert - normal) * amount);
    return TR_TICK_OK;
}

static int style39_step_up(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num585 = 0;
    tr_tick_vec2_t vector72;
    int32_t num586;
    int32_t num587;
    const tr_world_t *w;
    int a6, a5, a4, a3, a2, a0;
    int ts6, ts5;
    int hb6, hb5;
    int t6, t5, t4, t3, t2, t0;
    int s6, s5, s4, s3, s2, s0;
    int st6, st5, st4, st3, st2, st0;
    int inner;
    int first;
    int rest;

    /* NPC.cs 20455-20496. flag28 is always true. */
    if (npc->velocity.x < 0.0f)
        num585 = -1;
    if (npc->velocity.x > 0.0f)
        num585 = 1;
    vector72 = npc->position;
    vector72.x += npc->velocity.x;
    num586 = tr_f32_to_i32((vector72.x + (float)(npc->width / 2)
                            + (float)((npc->width / 2 + 1) * num585)) / 16.0f);
    num587 = tr_f32_to_i32((vector72.y + (float)npc->height - 1.0f) / 16.0f);
    if (!((float)(num586 * 16) < vector72.x + (float)npc->width
          && (float)(num586 * 16 + 16) > vector72.x))
        return TR_TICK_OK;

    w = &sim->ck->world;
    a6 = tile_nactive(w, num586, num587);
    a5 = tile_nactive(w, num586, num587 - 1);
    a4 = tile_nactive(w, num586, num587 - 2);
    a3 = tile_nactive(w, num586, num587 - 3);
    a2 = tile_nactive(w, num586 - num585, num587 - 3);
    a0 = tile_nactive(w, num586, num587 - 4);
    ts6 = tile_top_slope(w, num586, num587);
    ts5 = tile_top_slope(w, num586, num587 - 1);
    hb6 = tile_half(w, num586, num587);
    hb5 = tile_half(w, num586, num587 - 1);
    t6 = (int)tile_type_safe(w, num586, num587);
    t5 = (int)tile_type_safe(w, num586, num587 - 1);
    t4 = (int)tile_type_safe(w, num586, num587 - 2);
    t3 = (int)tile_type_safe(w, num586, num587 - 3);
    t2 = (int)tile_type_safe(w, num586 - num585, num587 - 3);
    t0 = (int)tile_type_safe(w, num586, num587 - 4);
    s6 = main_tile_solid(sim, t6);
    s5 = main_tile_solid(sim, t5);
    s4 = main_tile_solid(sim, t4);
    s3 = main_tile_solid(sim, t3);
    s2 = main_tile_solid(sim, t2);
    s0 = main_tile_solid(sim, t0);
    st6 = main_tile_solid_top(sim, t6);
    st5 = main_tile_solid_top(sim, t5);
    st4 = main_tile_solid_top(sim, t4);
    st3 = main_tile_solid_top(sim, t3);
    st2 = main_tile_solid_top(sim, t2);
    st0 = main_tile_solid_top(sim, t0);
    if (s6 < 0 || s5 < 0 || s4 < 0 || s3 < 0 || s2 < 0 || s0 < 0
        || st6 < 0 || st5 < 0 || st4 < 0 || st3 < 0 || st2 < 0 || st0 < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented tileSolid OOB NPC.cs 20476");

    inner = (s6 && !st6)
        || (st6 && (!s5 || !a5) && t6 != 16 && t6 != 18 && t6 != 134);
    first = (a6 && !ts6 && !ts5 && inner) || (hb5 && a5);
    rest = (!a5 || !s5 || st5 || (hb5 && (!a0 || !s0 || st0)))
        && (!a4 || !s4 || st4)
        && (!a3 || !s3 || st3)
        && (!a2 || !s2 || st2);
    if (first && rest) {
        float num588 = (float)(num587 * 16);
        if (hb6)
            num588 += 8.0f;
        if (hb5)
            num588 -= 8.0f;
        if (num588 < vector72.y + (float)npc->height) {
            float num589 = vector72.y + (float)npc->height - num588;
            if ((double)num589 <= 16.1) {
                npc->gfx_off_y += npc->position.y + (float)npc->height - num588;
                npc->position.y = num588 - (float)npc->height;
                if (num589 < 9.0f)
                    npc->step_speed = 0.75f;
                else
                    npc->step_speed = 1.5f;
            }
        }
    }
    return TR_TICK_OK;
}

static int style39_ledge_turn(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const tr_world_t *w;
    int32_t num594;
    int32_t num595;
    int32_t num596;
    int32_t num597;
    int32_t num598;
    int32_t num599;
    int flag30 = 0;

    /* NPC.cs 20562-20588. */
    if (npc->direction > 0) {
        num594 = tr_f64_to_i32(((double)npc->position.x
                                + (double)npc->width * 0.5) / 16.0);
        num595 = num594 + 3;
    } else {
        num595 = tr_f64_to_i32(((double)npc->position.x
                                + (double)npc->width * 0.5) / 16.0);
        num594 = num595 - 3;
    }
    num596 = tr_f32_to_i32((npc->position.y + (float)npc->height + 2.0f) / 16.0f)
        - 1;
    num597 = num596 + 4;
    w = &sim->ck->world;
    for (num598 = num594; num598 <= num595; num598++) {
        for (num599 = num596; num599 <= num597; num599++) {
            int sol;
            if (!tile_in(w, num598, num599))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented ledge tile OOB NPC.cs 20579");
            if (!tile_nactive(w, num598, num599))
                continue;
            sol = main_tile_solid(sim, (int32_t)tile_type_safe(w, num598, num599));
            if (sol < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented tileSolid OOB NPC.cs 20579");
            if (sol)
                flag30 = 1;
        }
    }
    if (!flag30) {
        npc->direction *= -1;
        npc->velocity.x = 0.1f * (float)npc->direction;
    }
    return TR_TICK_OK;
}

static void style39_walk_accel(tr_tick_npc_t *npc, float cap)
{
    if (npc->velocity.x < 0.0f - cap || npc->velocity.x > cap) {
        if (npc->velocity.y == 0.0f) {
            npc->velocity.x *= 0.8f;
            npc->velocity.y *= 0.8f;
        }
    } else if (npc->velocity.x < cap && npc->direction == 1) {
        npc->velocity.x += 0.07f;
        if (npc->velocity.x > cap)
            npc->velocity.x = cap;
    } else if (npc->velocity.x > 0.0f - cap && npc->direction == -1) {
        npc->velocity.x -= 0.07f;
        if (npc->velocity.x < 0.0f - cap)
            npc->velocity.x = 0.0f - cap;
    }
}

static int sroller_roll(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Solar Sroller roll. NPC.cs 20760-20853 (critters lane). */
    int32_t dmg, k;
    int rc;
    const tr_tick_player_t *pl;

    rc = attack_damage_lerp(sim, npc, (float)npc->def_damage * 1.8f,
                            (float)npc->def_damage * 1.4f, &dmg);
    if (rc != TR_TICK_OK)
        return rc;
    npc->damage = dmg;
    npc->defense = npc->def_defense * 2;
    npc->knock_back_resist = 0.0f;
    if (tr_rng_next_max(&sim->main_rand, 3, 20764u) < 2) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, npc->position.x + (float)(npc->width / 2) - 30.0f,
                             npc->position.y + (float)(npc->height / 2) - 30.0f, 60, 60, 6,
                             npc->velocity.x * 0.5f, npc->velocity.y * 0.5f, 90, 0, 0, 0, 0,
                             1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    npc->ai[1] += 1.0f;
    if (npc->ai[3] > 0.0f) {
        if (npc->ai[3] == 1.0f) {
            /* Impact burst. NPC.cs 20777-20798. */
            float bx = npc->position.x + (float)(npc->width / 2) - 50.0f;
            float by = npc->position.y + (float)(npc->height / 2) - 50.0f;
            for (k = 0; k < 32; k++) {
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, bx, by, 100, 100, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f,
                                     &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                if (rc != TR_TICK_OK)
                    return rc;
                ds = 6000;
                rc = tr_npc_dust_new(sim, bx, by, 100, 100, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f,
                                     &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (k = 0; k < 4; k++) {
                float gx = (float)(50 * tr_rng_next_max(&sim->main_rand, 100, 20791u)) / 100.0f;
                float gy = (float)(50 * tr_rng_next_max(&sim->main_rand, 100, 20791u)) / 100.0f;
                int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 20791u), gs = 600;
                rc = tr_npc_gore_new(sim, bx + gx - 1.0f * 10.0f, by + gy - 1.0f * 10.0f, 0.0f,
                                     0.0f, gt, 1.0f, &gs);
                if (rc != TR_TICK_OK)
                    return rc;
                {
                    /* velocity *= 0.3f; .X += Next * 0.05f; .Y += Next * 0.05f
                     * on Main.gore[slot] (600 is the shared dummy). */
                    struct tr_ck_value *g = tr_npc_gore_obj(sim, gs);
                    tr_ck_value_t *v = g ? tr_ck_obj_field_fast(g, "velocity") : NULL;
                    float ax, ay;
                    if (v && v->kind == TR_CK_KIND_VEC2) {
                        v->u.vec2.x *= 0.3f;
                        v->u.vec2.y *= 0.3f;
                    }
                    ax = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 20794u) * 0.05f;
                    if (v && v->kind == TR_CK_KIND_VEC2)
                        v->u.vec2.x += ax;
                    ay = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 20795u) * 0.05f;
                    if (v && v->kind == TR_CK_KIND_VEC2)
                        v->u.vec2.y += ay;
                    tr_tick_gore_slot_load(sim, gs);
                }
            }
        }
        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;
            float vx, vy, f;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc != TR_TICK_OK)
                return rc;
            f = (float)tr_rng_next_double(&sim->main_rand, 20802u);
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * f, vy * f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->ai[3] += 1.0f;
        if (npc->ai[3] >= 10.0f)
            npc->ai[3] = 0.0f;
    }
    if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_039 417 target NPC.cs 20811");
    if (npc->ai[1] == 1.0f) {
        tr_collision_query_t cq;
        float num616, vx, vy, num617, num618, num619, num620;
        int flag32;
        npc->net_update = 1;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = &sim->players[npc->target];
        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        cq.tile_solid = sim->world.tile_solid;
        cq.tile_solid_len = 699;
        cq.tile_solid_top = sim->world.tile_solid_top;
        cq.tile_solid_top_len = 699;
        flag32 = tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                      npc->height, pl->position.x, pl->position.y, pl->width,
                                      pl->height);
        num616 = flag32 ? 16.0f : 10.0f;
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        num617 = pl->position.x + (float)pl->width * 0.5f - vx;
        num618 = fabsf(num617) * 0.2f;
        if (npc->direction_y > 0)
            num618 = 0.0f;
        num619 = pl->position.y - vy - num618;
        num620 = (float)sqrt((double)(num617 * num617 + num619 * num619));
        num620 = num616 / num620;
        num617 *= num620;
        num619 *= num620;
        if (!flag32)
            num619 = -12.0f;
        npc->velocity.x = num617;
        npc->velocity.y = num619;
    } else {
        pl = &sim->players[npc->target];
        if (npc->position.x + (float)npc->width > pl->position.x
            && npc->position.x < pl->position.x + (float)pl->width
            && npc->position.y < pl->position.y + (float)pl->height) {
            npc->velocity.x *= 0.9f;
            if (npc->velocity.y < 0.0f)
                npc->velocity.y += 0.2f;
        }
        if (npc->ai[2] == 0.0f || npc->ai[1] >= 1200.0f) {
            npc->ai[1] = 0.0f;
            npc->ai[0] = 5.0f;
        }
    }
    if (npc->wet && npc->direction_y < 0)
        npc->velocity.y -= 0.3f;
    {
        /* MathHelper.Clamp(velocity.X / 10f * direction, -pi/10, pi/10). */
        float v = npc->velocity.x / 10.0f * (float)npc->direction, lim = 3.1415927f / 10.0f;
        npc->rotation += v > lim ? lim : (v < -lim ? -lim : v);
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_039(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    int32_t ti;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_039 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_039 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style39_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=39 NPC.cs 20453",
                                (int)type);

    ti = npc->target;
    pl = player_at(sim, ti);
    if (npc->target < 0 || !pl || pl->dead || npc->direction == 0) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        ti = npc->target;
        pl = player_at(sim, ti);
    }
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_039 target NPC.cs 20454");

    rc = style39_step_up(sim, npc);
    if (rc != TR_TICK_OK) return rc;

    if (npc->just_hit && type != 417) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 0.0f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_039 justHit target NPC.cs 20501");
    }

    if (type == 154) {
        rc = style39_type154_walk_dust(sim, npc);
        if (rc != TR_TICK_OK) return rc;
    }

    if (npc->ai[0] == 0.0f) {
        float num591;
        float num592;
        float num593;
        int flag29;

        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        npc->sprite_direction = npc->direction;

        num591 = pl->position.x + (float)pl->width * 0.5f
            - (npc->position.x + (float)npc->width * 0.5f);
        num592 = pl->position.y
            - (npc->position.y + (float)npc->height * 0.5f);
        num593 = (float)sqrt((double)(num591 * num591 + num592 * num592));
        flag29 = style39_can_hit_player(sim, npc);

        if (type >= 496 && type <= 497) {
            if (num593 > 200.0f && flag29)
                npc->ai[1] += 2.0f;
            if (num593 > 600.0f
                && (flag29
                    || npc->position.y + (float)npc->height
                        > pl->position.y - 200.0f))
                npc->ai[1] += 4.0f;
        } else {
            if (num593 > 200.0f && flag29)
                npc->ai[1] += 4.0f;
            if (num593 > 600.0f
                && (flag29
                    || npc->position.y + (float)npc->height
                        > pl->position.y - 200.0f))
                npc->ai[1] += 10.0f;
            if (npc->wet)
                npc->ai[1] = 1000.0f;
        }

        npc->defense = npc->def_defense;
        npc->damage = npc->def_damage;
        /* NormalMode KnockbackToEnemiesMultiplier is 1. NPC.cs 20546-20551. */
        if (type >= 496 && type <= 497)
            npc->knock_back_resist = 0.75f * 1.0f;
        else
            npc->knock_back_resist = 0.3f * 1.0f;

        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 400.0f) {
            npc->ai[1] = 0.0f;
            npc->ai[0] = 1.0f;
        }

        if (!npc->just_hit && npc->velocity.x != npc->old_velocity.x)
            npc->direction *= -1;

        if (npc->velocity.y == 0.0f
            && pl->position.y < npc->position.y + (float)npc->height) {
            rc = style39_ledge_turn(sim, npc);
            if (rc != TR_TICK_OK) return rc;
        }

        if (type >= 496 && type <= 497) {
            style39_walk_accel(npc, 0.5f);
            return TR_TICK_OK;
        }

        if (num593 < 400.0f)
            style39_walk_accel(npc, 1.0f);
        else
            style39_walk_accel(npc, 1.5f);
    } else if (npc->ai[0] == 1.0f) {
        npc->velocity.x *= 0.5f;
        if (type >= 496 && type <= 497)
            npc->ai[1] += 0.5f;
        else
            npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 30.0f) {
            npc->net_update = 1;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[0] = 3.0f;
            if (type == 417) {
                /* Curl into a ball. NPC.cs 20655-20661 (critters lane). */
                npc->position.y += (float)npc->height;
                npc->height = 32;
                npc->position.y -= (float)npc->height;
                npc->ai[0] = 6.0f;
                npc->ai[2] = (float)tr_rng_next_range(&sim->main_rand, 2, 5, 20660u);
            }
        }
    } else if (npc->ai[0] == 3.0f) {
        float num603;
        int32_t dmg = 0;

        if (type == 154) {
            rc = style39_type154_roll_dust(sim, npc);
            if (rc != TR_TICK_OK) return rc;
        }
        num603 = 2.0f;
        if (type >= 496 && type <= 497)
            num603 = 1.5f;
        rc = attack_damage_lerp(sim, npc,
                                (float)npc->def_damage * num603,
                                (float)npc->def_damage * num603 * 0.9f,
                                &dmg);
        if (rc != TR_TICK_OK) return rc;
        npc->damage = dmg;
        npc->defense = npc->def_defense * 2;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] == 1.0f) {
            int flag31;
            float num604;
            float num605;
            float num606;
            float num607;
            float num608;

            npc->net_update = 1;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            ti = npc->target;
            pl = player_at(sim, ti);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_039 roll target NPC.cs 20683");
            npc->ai[2] += 0.3f;
            npc->rotation += npc->ai[2] * (float)npc->direction;
            npc->ai[1] += 1.0f;
            flag31 = style39_can_hit_player(sim, npc);
            num604 = 10.0f;
            if (!flag31)
                num604 = 6.0f;
            if (type >= 496 && type <= 497)
                num604 *= 0.75f;
            num605 = pl->position.x + (float)pl->width * 0.5f
                - (npc->position.x + (float)npc->width * 0.5f);
            num606 = fabsf(num605) * 0.2f;
            if (npc->direction_y > 0)
                num606 = 0.0f;
            num607 = pl->position.y
                - (npc->position.y + (float)npc->height * 0.5f) - num606;
            num608 = (float)sqrt((double)(num605 * num605 + num607 * num607));
            npc->net_update = 1;
            num608 = num604 / num608;
            num605 *= num608;
            num607 *= num608;
            if (!flag31)
                num607 = -10.0f;
            npc->velocity.x = num605;
            npc->velocity.y = num607;
            npc->ai[3] = npc->velocity.x;
        } else {
            ti = npc->target;
            pl = player_at(sim, ti);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_039 roll overlap NPC.cs 20715");
            if (npc->position.x + (float)npc->width > pl->position.x
                && npc->position.x < pl->position.x + (float)pl->width
                && npc->position.y < pl->position.y + (float)pl->height) {
                npc->velocity.x *= 0.8f;
                npc->ai[3] = 0.0f;
                if (npc->velocity.y < 0.0f)
                    npc->velocity.y += 0.2f;
            }
            if (npc->ai[3] != 0.0f) {
                npc->velocity.x = npc->ai[3];
                npc->velocity.y -= 0.22f;
            }
            if (npc->ai[1] >= 90.0f) {
                npc->no_gravity = 0;
                npc->ai[1] = 0.0f;
                npc->ai[0] = 4.0f;
            }
        }
        if (npc->wet && npc->direction_y < 0)
            npc->velocity.y -= 0.3f;
        npc->rotation += npc->ai[2] * (float)npc->direction;
    } else if (npc->ai[0] == 4.0f) {
        if (npc->wet && npc->direction_y < 0)
            npc->velocity.y -= 0.3f;
        npc->velocity.x *= 0.96f;
        if (npc->ai[2] > 0.0f) {
            npc->ai[2] -= 0.01f;
            npc->rotation += npc->ai[2] * (float)npc->direction;
        } else if (npc->velocity.y >= 0.0f) {
            npc->rotation = 0.0f;
        }
        if (npc->ai[2] <= 0.0f && (npc->velocity.y == 0.0f || npc->wet)) {
            npc->net_update = 1;
            npc->rotation = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[0] = 5.0f;
        }
    } else if (npc->ai[0] == 6.0f) {
        rc = sroller_roll(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 5.0f) {
        if (type == 417) {
            /* NPC.cs 20856-20860 (critters lane). */
            npc->position.y += (float)npc->height;
            npc->height = 52;
            npc->position.y -= (float)npc->height;
        }
        npc->rotation = 0.0f;
        npc->velocity.x = 0.0f;
        if (type >= 496 && type <= 497)
            npc->ai[1] += 0.5f;
        else
            npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 30.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            npc->net_update = 1;
            npc->ai[1] = 0.0f;
            npc->ai[0] = 0.0f;
        }
        if (npc->wet) {
            npc->ai[0] = 3.0f;
            npc->ai[1] = 0.0f;
        }
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_039 ai[0] NPC.cs 20516");
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style39(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Style 39 overlay. NPC.cs 58639-58683. Types 153/154 have no
     * VanillaFindFrame switch case. */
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
    if (type == 417) {
        /* Sroller. NPC.cs 53335-53360 (critters lane). */
        if (npc->ai[0] == 0.0f) {
            npc->rotation = 0.0f;
            if (npc->velocity.y == 0.0f)
                npc->sprite_direction = npc->direction;
            else if (npc->velocity.y < 0.0f)
                npc->frame_counter = 0.0;
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.1f);
            npc->frame.y = (int32_t)(npc->frame_counter / 6.0) * num;
            if (npc->frame_counter >= 48.0)
                npc->frame_counter = 0.0;
        } else if (npc->ai[0] == 1.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * (9 + (int32_t)(npc->ai[1] / 6.0f));
        } else if (npc->ai[0] == 5.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * (13 - (int32_t)(npc->ai[1] / 6.0f));
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 14;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 496 || type == 497) {
        /* VanillaFindFrame case 496/497 NPC.cs 53194-53233; the aiStyle 39
         * overlay below then runs on top of it (58639). */
        if (npc->ai[0] == 0.0f) {
            npc->rotation = 0.0f;
            if (npc->velocity.y == 0.0f)
                npc->sprite_direction = npc->direction;
            else if (npc->velocity.y < 0.0f)
                npc->frame_counter = 0.0;
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.1f);
            if (npc->frame_counter < 6.0)
                npc->frame.y = 0;
            else if (npc->frame_counter < 12.0)
                npc->frame.y = num;
            else if (npc->frame_counter < 18.0)
                npc->frame.y = num * 2;
            else if (npc->frame_counter < 24.0)
                npc->frame.y = num * 3;
            else
                npc->frame_counter = 0.0;
        } else if (npc->ai[0] == 1.0f) {
            npc->frame_counter = 0.0;
            if (npc->ai[1] < 10.0f)
                npc->frame.y = num * 4;
            else if (npc->ai[1] < 20.0f)
                npc->frame.y = num * 5;
            else
                npc->frame.y = num * 6;
        } else if (npc->ai[0] == 5.0f) {
            npc->frame_counter = 0.0;
            if (npc->ai[1] < 10.0f)
                npc->frame.y = num * 10;
            else if (npc->ai[1] < 20.0f)
                npc->frame.y = num * 11;
            else
                npc->frame.y = num * 3;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 7;
        }
    } else if (type != 153 && type != 154) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-39 type NPC.cs 58639");
    }

    if (npc->ai[0] == 0.0f) {
        npc->rotation = 0.0f;
        if (npc->velocity.y == 0.0f)
            npc->sprite_direction = npc->direction;
        else if (npc->velocity.y < 0.0f)
            npc->frame_counter = 0.0;
        npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.1f);
        if (npc->frame_counter < 6.0)
            npc->frame.y = 0;
        else if (npc->frame_counter < 12.0)
            npc->frame.y = num;
        else if (npc->frame_counter < 18.0)
            npc->frame.y = num * 2;
        else if (npc->frame_counter < 24.0)
            npc->frame.y = num * 3;
        else if (npc->frame_counter < 32.0)
            npc->frame.y = num * 4;
        else
            npc->frame_counter = 0.0;
    } else if (npc->ai[0] == 1.0f) {
        npc->frame_counter = 0.0;
        if (npc->ai[1] < 10.0f)
            npc->frame.y = num * 5;
        else if (npc->ai[1] < 20.0f)
            npc->frame.y = num * 6;
        else
            npc->frame.y = num * 7;
    } else if (npc->ai[0] == 5.0f) {
        npc->frame_counter = 0.0;
        if (npc->ai[1] < 10.0f)
            npc->frame.y = num * 7;
        else if (npc->ai[1] < 20.0f)
            npc->frame.y = num * 6;
        else
            npc->frame.y = num * 5;
    } else {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 7;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
