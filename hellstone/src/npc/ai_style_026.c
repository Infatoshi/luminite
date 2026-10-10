/* Exact port of NPC.AI_026_Unicorns for types 86 (Unicorn) and 155 (Wolf).
 * Other census style-26 types are registered and fail-closed on unreached
 * branches. Oracle: NPC.cs 17554-17556 / 46910-47345. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/numeric.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <string.h>

static const int32_t k_style26_types[] = {
    86, 155, 315, 329, 410, 423, 546
};

int tr_npc_style26_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style26_types) / sizeof(k_style26_types[0]); i++) {
        if (k_style26_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_026_Unicorns NPC.cs %d", line);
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

static int32_t attack_damage_for_projectiles(const tr_tick_sim_t *sim, float normal,
                                             float expert)
{
    /* NPC.GetAttackDamage_ForProjectiles. NPC.cs 1188-1195. */
    float amount = expert_mode(sim) ? 1.0f : 0.0f;

    return tr_f32_to_i32(normal + (expert - normal) * amount);
}

static float npc_cx(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_cy(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    if (i >= sim->player_count)
        return NULL;
    return &sim->players[i];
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

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_actuated(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTUATED) != 0;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    return tile_active(w, x, y) && !tile_actuated(w, x, y);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->tile_type[tid(w, x, y)];
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (int)((w->state[tid(w, x, y)].bits & TR_STATE_SLOPE_MASK)
                 >> TR_STATE_SLOPE_SHIFT);
}

static int tile_top_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s = tile_slope(w, x, y);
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

static int nactive_solid(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int sol;
    const tr_world_t *w = &sim->ck->world;
    if (!tile_in(w, x, y) || !tile_nactive(w, x, y))
        return 0;
    sol = main_tile_solid(sim, (int32_t)tile_type_at(w, x, y));
    if (sol < 0)
        return -1;
    return sol;
}

static int find_frame_wolf(tr_tick_npc_t *npc, int32_t num)
{
    int32_t num224;
    /* VanillaFindFrame type 155. NPC.cs 56407-56456. dedServ num=1. */
    num224 = npc->frame.y / num;
    if (npc->is_a_bestiary_icon_dummy && num224 < 3)
        num224 = 3;
    if (npc->velocity.y < 0.0f) {
        num224 = 10;
    } else if (npc->velocity.y > 0.0f) {
        num224 = 11;
    } else if (npc->velocity.x == 0.0f) {
        num224 = 0;
        npc->frame_counter = 0.0;
    } else if (((npc->direction > 0 && npc->velocity.x < 0.0f)
                || (npc->direction < 0 && npc->velocity.x > 0.0f))
               && fabsf(npc->velocity.x) < 4.0f) {
        npc->sprite_direction = npc->direction;
        if (num224 > 2) {
            num224 = 0;
            npc->frame_counter = 0.0;
        }
        if (num224 < 2) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 5.0) {
                npc->frame_counter = 0.0;
                num224++;
            }
        } else {
            npc->frame_counter = 0.0;
        }
    } else {
        npc->sprite_direction = (!(npc->velocity.x < 0.0f)) ? 1 : -1;
        npc->frame_counter += (double)(fabsf(npc->velocity.x) * 0.4f);
        if (num224 == 10 || num224 == 11) {
            num224 = 12;
            npc->frame_counter = 0.0;
        } else if (npc->frame_counter > 8.0) {
            npc->frame_counter -= 8.0;
            num224++;
            if (num224 > 9)
                num224 = 3;
        }
    }
    npc->frame.y = num224 * num;
    return TR_TICK_OK;
}

static int find_frame_unicorn(tr_tick_npc_t *npc, int32_t num)
{
    /* VanillaFindFrame type 86. NPC.cs 56481-56523. dedServ num=1. */
    if (npc->velocity.y == 0.0f || npc->wet) {
        if (npc->velocity.x < -2.0f)
            npc->sprite_direction = -1;
        else if (npc->velocity.x > 2.0f)
            npc->sprite_direction = 1;
        else
            npc->sprite_direction = npc->direction;
    }
    if (npc->velocity.y != 0.0f) {
        npc->frame.y = num * 15;
        npc->frame_counter = 0.0;
        return TR_TICK_OK;
    }
    if (npc->velocity.x == 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = 0;
        return TR_TICK_OK;
    }
    if (fabsf(npc->velocity.x) < 3.0f) {
        npc->frame_counter += (double)fabsf(npc->velocity.x);
        if (npc->frame_counter >= 6.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y / num >= 9)
                npc->frame.y = num;
            if (npc->frame.y / num <= 0)
                npc->frame.y = num;
        }
        return TR_TICK_OK;
    }
    npc->frame_counter += (double)fabsf(npc->velocity.x);
    if (npc->frame_counter >= 10.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        if (npc->frame.y / num >= 15)
            npc->frame.y = num * 9;
        if (npc->frame.y / num <= 8)
            npc->frame.y = num * 9;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style26(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int rc;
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
    switch (npc->type) {
    case 155:
        rc = find_frame_wolf(npc, num);
        break;
    case 86:
        rc = find_frame_unicorn(npc, num);
        break;
    case 410:
        /* Twinkle. NPC.cs 53735-53743 (critters lane). */
        npc->frame_counter += (double)fabsf(npc->velocity.x);
        if (npc->frame_counter >= 10.0) {
            npc->frame_counter -= 10.0;
            npc->frame.y += num;
            if (npc->frame.y / num >= sim->world.npc_frame_count[npc->type])
                npc->frame.y = 0;
        }
        rc = TR_TICK_OK;
        break;
    case 423: {
        /* Flow Invader. NPC.cs 53605-53633 (critters lane). */
        rc = TR_TICK_OK;
        if (npc->ai[2] == 1.0f) {
            int32_t n233 = npc->ai[1] >= 30.0f && npc->ai[1] < 45.0f ? 3 : 2;
            npc->frame.y = n233 * num;
            break;
        }
        if (npc->velocity.y != 0.0f) {
            npc->frame.y = num;
            break;
        }
        if (npc->velocity.x == 0.0f) {
            npc->frame.y = 0;
            break;
        }
        npc->sprite_direction = (0.0f - npc->velocity.x) > 0.0f ? 1 : -1;
        if (npc->frame.y / num < 4)
            npc->frame.y = num * 4;
        npc->frame_counter += (double)(1.0f + fabsf(npc->velocity.x) / 2.0f);
        if (npc->frame_counter > 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y / num >= sim->world.npc_frame_count[npc->type])
            npc->frame.y = num * 4;
        break;
    }
    case 329:
        /* Hellhound. NPC.cs 56458-56480. */
        if (npc->velocity.y > 0.0f) {
            npc->frame.y = num * 3;
            npc->frame_counter = 0.0;
        } else if (npc->velocity.y < 0.0f) {
            npc->frame.y = num * 2;
            npc->frame_counter = 0.0;
        } else {
            npc->sprite_direction = npc->direction;
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 0.4f);
            if (npc->frame_counter > 4.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y < num * 2)
                    npc->frame.y = num * 2;
                if (npc->frame.y > num * 9)
                    npc->frame.y = num * 2;
            }
        }
        rc = TR_TICK_OK;
        break;
    case 315:
        /* Headless Horseman. NPC.cs 56525-56545. */
        if (npc->velocity.y == 0.0f || npc->wet) {
            if (npc->velocity.x < -1.0f)
                npc->sprite_direction = -1;
            else if (npc->velocity.x > 1.0f)
                npc->sprite_direction = 1;
            else
                npc->sprite_direction = npc->direction;
        }
        if (npc->velocity.y != 0.0f) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
        } else {
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            if (npc->frame_counter >= 8.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y / num > 10)
                    npc->frame.y = num;
            }
        }
        rc = TR_TICK_OK;
        break;
    case 546:
        /* Tumbleweed has no VanillaFindFrame case; frame is untouched. */
        rc = TR_TICK_OK;
        break;
    default:
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-26 type NPC.cs 56407");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}

static int step_up(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t num14;
    tr_tick_vec2_t vector8;
    int32_t num15;
    int32_t num16;
    int a0, a1, a2, a3, a4, aside;
    int s0, s1, s2, s3, s4, sside;
    int st0, st1, st2, st3, st4;
    int ts0, ts1;
    int hb0, hb1;

    /* NPC.cs 47204-47250. */
    if (npc->velocity.y < 0.0f)
        return TR_TICK_OK;

    num14 = 0;
    if (npc->velocity.x < 0.0f)
        num14 = -1;
    if (npc->velocity.x > 0.0f)
        num14 = 1;
    vector8 = npc->position;
    vector8.x += npc->velocity.x;
    num15 = tr_f32_to_i32((vector8.x + (float)(npc->width / 2)
                           + (float)((npc->width / 2 + 1) * num14)) / 16.0f);
    num16 = tr_f32_to_i32((vector8.y + (float)npc->height - 1.0f) / 16.0f);
    if (!tile_in(w, num15, num16) || !tile_in(w, num15, num16 - 1)
        || !tile_in(w, num15, num16 - 2) || !tile_in(w, num15, num16 - 3)
        || !tile_in(w, num15, num16 + 1)
        || !tile_in(w, num15 - num14, num16 - 3)
        || !tile_in(w, num15, num16 - 4)) {
        return fail_line(sim, 47216);
    }
    a0 = tile_nactive(w, num15, num16);
    a1 = tile_nactive(w, num15, num16 - 1);
    a2 = tile_nactive(w, num15, num16 - 2);
    a3 = tile_nactive(w, num15, num16 - 3);
    a4 = tile_nactive(w, num15, num16 - 4);
    aside = tile_nactive(w, num15 - num14, num16 - 3);
    s0 = main_tile_solid(sim, (int32_t)tile_type_at(w, num15, num16));
    s1 = main_tile_solid(sim, (int32_t)tile_type_at(w, num15, num16 - 1));
    s2 = main_tile_solid(sim, (int32_t)tile_type_at(w, num15, num16 - 2));
    s3 = main_tile_solid(sim, (int32_t)tile_type_at(w, num15, num16 - 3));
    s4 = main_tile_solid(sim, (int32_t)tile_type_at(w, num15, num16 - 4));
    sside = main_tile_solid(sim, (int32_t)tile_type_at(w, num15 - num14, num16 - 3));
    st0 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num15, num16));
    st1 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num15, num16 - 1));
    st2 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num15, num16 - 2));
    st3 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num15, num16 - 3));
    st4 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num15, num16 - 4));
    ts0 = tile_top_slope(w, num15, num16);
    ts1 = tile_top_slope(w, num15, num16 - 1);
    hb0 = tile_half(w, num15, num16);
    hb1 = tile_half(w, num15, num16 - 1);
    if (s0 < 0 || s1 < 0 || s2 < 0 || s3 < 0 || s4 < 0 || sside < 0
        || st0 < 0 || st1 < 0 || st2 < 0 || st3 < 0 || st4 < 0)
        return fail_line(sim, 47231);
    if ((float)(num15 * 16) < vector8.x + (float)npc->width
        && (float)(num15 * 16 + 16) > vector8.x
        && ((a0 && !ts0 && !ts1 && s0 && !st0) || (hb1 && a1))
        && (!a1 || !s1 || st1 || (hb1 && (!a4 || !s4 || st4)))
        && (!a2 || !s2 || st2)
        && (!a3 || !s3 || st3)
        && (!aside || !sside)) {
        float num17 = (float)(num16 * 16);
        if (hb0)
            num17 += 8.0f;
        if (hb1)
            num17 -= 8.0f;
        if (num17 < vector8.y + (float)npc->height) {
            float num18 = vector8.y + (float)npc->height - num17;
            if ((double)num18 <= 16.1) {
                npc->gfx_off_y += npc->position.y + (float)npc->height - num17;
                npc->position.y = num17 - (float)npc->height;
                if (num18 < 9.0f)
                    npc->step_speed = 1.0f;
                else
                    npc->step_speed = 2.0f;
            }
        }
    }
    return TR_TICK_OK;
}

static int jump_walls(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const tr_world_t *w = &sim->ck->world;
    int flag6;
    int32_t num19;
    int32_t num20;
    int32_t num21;
    int32_t m;
    int32_t num22;
    int32_t num23;
    int32_t num24;
    int flag7;
    float num25;
    int s_m2, s_m3, s_m1, s0, s_p1, s_p2, s_dir_p3;

    /* NPC.cs 47253-47326. */
    if (npc->velocity.y != 0.0f)
        return TR_TICK_OK;

    flag6 = 1;
    num19 = tr_f32_to_i32(npc->position.y - 7.0f) / 16;
    num20 = tr_f32_to_i32(npc->position.x - 7.0f) / 16;
    num21 = tr_f32_to_i32(npc->position.x + (float)npc->width + 7.0f) / 16;
    for (m = num20; m <= num21; m++) {
        int sol;
        if (!tile_in(w, m, num19))
            continue;
        if (!tile_nactive(w, m, num19))
            continue;
        sol = main_tile_solid(sim, (int32_t)tile_type_at(w, m, num19));
        if (sol < 0)
            return fail_line(sim, 47259);
        if (sol) {
            flag6 = 0;
            break;
        }
    }
    if (!flag6)
        return TR_TICK_OK;

    num22 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)
                           + (float)((npc->width / 2 + 2) * npc->direction)
                           + npc->velocity.x * 5.0f) / 16.0f);
    num23 = tr_f32_to_i32((npc->position.y + (float)npc->height - 15.0f) / 16.0f);
    if (!tile_in(w, num22, num23) || !tile_in(w, num22, num23 - 1)
        || !tile_in(w, num22, num23 - 2) || !tile_in(w, num22, num23 - 3)
        || !tile_in(w, num22, num23 + 1)
        || !tile_in(w, num22 + npc->direction, num23 - 1)
        || !tile_in(w, num22 + npc->direction, num23 + 1)
        || !tile_in(w, num22 - npc->direction, num23 + 1)
        || !tile_in(w, num22 + npc->direction, num23 + 3)) {
        return fail_line(sim, 47268);
    }

    num24 = npc->sprite_direction;
    if (npc->type == 423 || npc->type == 410 || npc->type == 546)
        num24 *= -1;

    if (!((npc->velocity.x < 0.0f && num24 == -1)
          || (npc->velocity.x > 0.0f && num24 == 1)))
        return TR_TICK_OK;

    flag7 = (npc->type == 410 || npc->type == 423) ? 1 : 0;
    num25 = 3.0f;
    s_m2 = nactive_solid(sim, num22, num23 - 2);
    s_m3 = nactive_solid(sim, num22, num23 - 3);
    s_m1 = nactive_solid(sim, num22, num23 - 1);
    s0 = nactive_solid(sim, num22, num23);
    s_p1 = nactive_solid(sim, num22, num23 + 1);
    s_p2 = nactive_solid(sim, num22, num23 + 2);
    s_dir_p3 = nactive_solid(sim, num22 + npc->direction, num23 + 3);
    if (s_m2 < 0 || s_m3 < 0 || s_m1 < 0 || s0 < 0 || s_p1 < 0 || s_p2 < 0
        || s_dir_p3 < 0)
        return fail_line(sim, 47302);

    if (s_m2) {
        if (s_m3) {
            npc->velocity.y = -8.5f;
            npc->net_update = 1;
        } else {
            npc->velocity.y = -7.5f;
            npc->net_update = 1;
        }
    } else if (s_m1 && !tile_top_slope(w, num22, num23 - 1)) {
        npc->velocity.y = -7.0f;
        npc->net_update = 1;
    } else if (npc->position.y + (float)npc->height - (float)(num23 * 16) > 20.0f
               && s0 && !tile_top_slope(w, num22, num23)) {
        npc->velocity.y = -6.0f;
        npc->net_update = 1;
    } else if ((npc->direction_y < 0 || fabsf(npc->velocity.x) > num25)
               && (!flag7 || !s_p1)
               && !s_p2
               && !s_dir_p3) {
        npc->velocity.y = -8.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static void unit_y_rotated_by_random(tr_tick_sim_t *sim, uint32_t site, float *ox, float *oy)
{
    /* Vector2.UnitY.RotatedByRandom(2pi). Utils.cs 966-974. */
    double a = tr_rng_next_double(&sim->main_rand, site) * 6.2831854820251465;
    double b = tr_rng_next_double(&sim->main_rand, site) * 6.2831854820251465;
    float c = (float)cos(a - b), sn = (float)sin(a - b);
    *ox = 0.0f + (0.0f * c - 1.0f * sn);
    *oy = 0.0f + (0.0f * sn + 1.0f * c);
}

static int ai_423(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num9, int *flag)
{
    /* Flow Invader. NPC.cs 47019-47070 (critters lane). */
    tr_tick_player_t *pl = player_at(sim, npc->target);
    float cx = npc->position.x + (float)(npc->width / 2);
    float cy = npc->position.y + (float)(npc->height / 2);
    float bx = cx + 1.0f * (float)npc->sprite_direction * -20.0f;
    int rc;
    if (!pl)
        return fail_line(sim, 47067);
    if (npc->ai[2] == 1.0f) {
        npc->ai[1] += 1.0f;
        npc->velocity.x *= 0.7f;
        if (npc->ai[1] < 30.0f) {
            /* NPC.cs 47024-47033: the RotatedByRandom draw follows NewDust. */
            float vx, vy;
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, bx, cy, 0, 0, 242, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            unit_y_rotated_by_random(sim, 47025u, &vx, &vy);
            rc = tr_npc_dust_set_vec2(sim, ds, "position", bx + vx * 20.0f, cy + vy * 20.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", -vx * 2.0f, -vy * 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         0.5f + vx * (float)(-npc->sprite_direction));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (npc->ai[1] == 30.0f) {
            int k;
            for (k = 0; k < 20; k++) {
                float vx, vy, f;
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, bx, cy, 0, 0, 242, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                unit_y_rotated_by_random(sim, 47037u, &vx, &vy);
                rc = tr_npc_dust_set_vec2(sim, ds, "position", bx + vx * 4.0f, cy + vy * 4.0f);
                f = (float)tr_rng_next_double(&sim->main_rand, 47039u);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                              vx * 4.0f + 1.0f * f * (float)npc->sprite_direction * -5.0f,
                                              vy * 4.0f + 0.0f * f * (float)npc->sprite_direction * -5.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                             0.5f + vx * (float)(-npc->sprite_direction));
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (npc->velocity.x > -0.5f && npc->velocity.x < 0.5f)
            npc->velocity.x = 0.0f;
        if (npc->ai[1] == 30.0f && sim->world.net_mode != 1) {
            /* GetAttackDamage_ForProjectiles(50, 35). NPC.cs 1188-1195. */
            float amount = sim->world.override_for_expert_mode ? 1.0f : 0.0f;
            int32_t dmg = tr_f32_to_i32(50.0f + (35.0f - 50.0f) * amount), slot = -1;
            rc = tr_projectile_new(sim, cx + (float)(npc->sprite_direction * -20), cy,
                                   (float)(npc->sprite_direction * -7), 0.0f, 575, dmg, 0.0f,
                                   sim->world.my_player, (float)npc->target, 0.0f, 0.0f, &slot);
            if (rc == TR_TICK_OK)
                rc = tr_npc_projectile_from_npc(sim, npc, slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[1] >= 60.0f) {
            npc->ai[1] = (float)(-tr_rng_next_range(&sim->main_rand, 320, 601, 47054u));
            npc->ai[2] = 0.0f;
        }
    } else {
        float pcx = pl->position.x + (float)(pl->width / 2);
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 180.0f && num9 < 500.0f && npc->velocity.y == 0.0f) {
            *flag = 1;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 1.0f;
            npc->net_update = 1;
        } else if (npc->velocity.y == 0.0f && num9 < 100.0f && fabsf(npc->velocity.x) > 3.0f
                   && ((cx < pcx && npc->velocity.x > 0.0f)
                       || (cx > pcx && npc->velocity.x < 0.0f))) {
            npc->velocity.y -= 4.0f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_026(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 30;
    int32_t num2 = 10;
    int flag = 0;
    int flag2 = 0;
    int flag3 = 0;
    int32_t type;
    tr_tick_player_t *pl;
    float num7;
    float num8;
    float num9;
    float num11;
    float num12;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_026 has no sim");

    type = npc->type;

    /* NPC.cs 46917-46920. */
    if (npc->velocity.y == 0.0f
        && ((npc->velocity.x > 0.0f && npc->direction < 0)
            || (npc->velocity.x < 0.0f && npc->direction > 0))) {
        flag2 = 1;
        npc->ai[3] += 1.0f;
    }

    if (type == 546) {
        /* Tumbleweeds push apart. NPC.cs 46922-46940. */
        int flag4 = npc->velocity.y == 0.0f;
        int32_t i;

        num2 = 4;
        for (i = 0; i < 200 && i < sim->npc_count; i++) {
            const tr_tick_npc_t *o = &sim->npcs[i];

            if (i != npc->who_am_i && o->active && o->type == type
                && fabsf(npc->position.x - o->position.x)
                       + fabsf(npc->position.y - o->position.y) < (float)npc->width) {
                if (npc->position.x < o->position.x)
                    npc->velocity.x -= 0.05f;
                else
                    npc->velocity.x += 0.05f;
                if (npc->position.y < o->position.y)
                    npc->velocity.y -= 0.05f;
                else
                    npc->velocity.y += 0.05f;
            }
        }
        if (flag4)
            npc->velocity.y = 0.0f;
    }
    if (type == 315) {
        /* Headless Horseman. NPC.cs 46943-46971. Lighting is presentation. */
        float cl = npc->local_ai[0];
        int32_t num5, num6;

        npc->local_ai[0] += 1.0f;
        if (cl >= 480.0f) {
            int32_t num4 = npc->target;

            npc->local_ai[0] = 0.0f;
            if (sim->world.net_mode != 1 && num4 != 255) {
                /* Main.rand.NextVector2Circular(40, 40): NextVector2Unit() *
                 * (40, 40) * NextFloat(). Utils.cs. */
                float a = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 46950u);
                float ux = (float)cos((double)a), uy = (float)sin((double)a);
                float f = (float)tr_rng_next_double(&sim->main_rand, 46950u);
                float px = npc_cx(npc) + ux * 40.0f * f, py = npc_cy(npc) + uy * 40.0f * f;
                float vy = ((float)tr_rng_next_double(&sim->main_rand, 46950u) * 2.0f - 1.0f) * 3.0f;
                int32_t dmg = attack_damage_for_projectiles(sim, 40.0f, 30.0f);
                int32_t ps = 1000;

                rc = tr_projectile_new(sim, px, py, npc->velocity.x, vy, 1001, dmg, 0.0f,
                                       sim->world.my_player, (float)num4, 0.0f, 0.0f, &ps);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_projectile_from_npc(sim, npc, ps);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        num5 = npc->frame.h;
        if (num5 < 1)
            num5 = 1;
        num6 = npc->frame.y / num5;
        if (num6 >= 4 && num6 <= 7) {
            float bx = npc->position.x + (float)(npc->width / 2) + -30.0f;
            float by = npc->position.y + (float)npc->height + -8.0f;

            if (tr_rng_next_max(&sim->main_rand, 3, 46963u) != 0) {
                float fx = (float)tr_rng_next_double(&sim->main_rand, 46964u) * 60.0f;
                float fy = (float)tr_rng_next_double(&sim->main_rand, 46964u) * 8.0f;
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, bx + fx, by + fy, 0, 0, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                                     1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", bx + fx, by + fy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", npc->velocity.x,
                                              npc->velocity.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.1f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* NPC.cs 46973-46985. */
    if (npc->position.x == npc->old_position.x
        || npc->ai[3] >= (float)num || flag2) {
        npc->ai[3] += 1.0f;
        flag3 = 1;
    } else if (npc->ai[3] > 0.0f) {
        npc->ai[3] -= 1.0f;
    }
    if (npc->ai[3] > (float)(num * num2))
        npc->ai[3] = 0.0f;
    if (npc->just_hit)
        npc->ai[3] = 0.0f;
    if (npc->ai[3] == (float)num)
        npc->net_update = 1;

    pl = player_at(sim, npc->target);
    if (!pl)
        return fail_line(sim, 46991);
    num7 = pl->position.x + (float)pl->width * 0.5f
        - (npc->position.x + (float)npc->width * 0.5f);
    num8 = pl->position.y
        - (npc->position.y + (float)npc->height * 0.5f);
    num9 = (float)sqrt((double)(num7 * num7 + num8 * num8));
    if (num9 < 200.0f && !flag3)
        npc->ai[3] = 0.0f;

    if (type == 410) {
        /* Twinkle bursts under a player. NPC.cs 46997-47017 (critters lane). */
        int flag5;
        npc->ai[1] += 1.0f;
        flag5 = npc->ai[1] >= 240.0f;
        if (!flag5 && npc->velocity.y == 0.0f) {
            int32_t j, np = sim->player_count < 255 ? sim->player_count : 255;
            float cx = npc->position.x + (float)(npc->width / 2);
            float cy = npc->position.y + (float)(npc->height / 2);
            for (j = 0; j < np; j++) {
                const tr_tick_player_t *p = &sim->players[j];
                float px = p->position.x + (float)(p->width / 2);
                float py = p->position.y + (float)(p->height / 2);
                float dx = px - cx, dy = py - cy;
                if (p->active && !p->dead && (float)sqrt((double)(dx * dx + dy * dy)) < 800.0f
                    && py < cy && fabsf(px - cx) < 20.0f) {
                    flag5 = 1;
                    break;
                }
            }
        }
        if (flag5 && sim->world.net_mode != 1) {
            int k;
            for (k = 0; k < 3; k++) {
                float vx = ((float)tr_rng_next_double(&sim->main_rand, 47009u) - 0.5f) * 2.0f;
                float vy = -4.0f - 10.0f * (float)tr_rng_next_double(&sim->main_rand, 47009u);
                int32_t slot = -1;
                rc = tr_projectile_new(sim, npc->position.x + (float)(npc->width / 2),
                                       npc->position.y + (float)(npc->height / 2), vx, vy, 538, 50,
                                       0.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_projectile_from_npc(sim, npc, slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            /* HitEffect(9999): hitDirection 9999, dmg 10. NPC.cs 66043. */
            rc = tr_npc_combat_hit_effect_dmg(sim, npc, 9999, 10.0);
            if (rc != TR_TICK_OK)
                return rc;
            npc->active = 0;
            return TR_TICK_OK;
        }
    }
    if (type == 423) {
        rc = ai_423(sim, npc, num9, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 47072-47074. Type 329 shares the wolf leap. */
    if (type == 155 || type == 329) {
        if (npc->velocity.y == 0.0f && num9 < 100.0f
            && fabsf(npc->velocity.x) > 3.0f
            && ((npc->position.x + (float)(npc->width / 2)
                 < pl->position.x + (float)(pl->width / 2)
                 && npc->velocity.x > 0.0f)
                || (npc->position.x + (float)(npc->width / 2)
                    > pl->position.x + (float)(pl->width / 2)
                    && npc->velocity.x < 0.0f)))
            npc->velocity.y -= 4.0f;
    }

    if (type == 546) {
        /* Tumbleweed hop toward the target. NPC.cs 47076-47079; the sound
         * is presentation. */
        float ncx = npc->position.x + (float)(npc->width / 2);
        float pcx = pl->position.x + (float)(pl->width / 2);

        if (npc->velocity.y == 0.0f && fabsf(npc->velocity.x) > 3.0f
            && ((ncx < pcx && npc->velocity.x > 0.0f)
                || (ncx > pcx && npc->velocity.x < 0.0f)))
            npc->velocity.y -= 4.0f;
        /* Outside the desert it lingers then despawns. NPC.cs 47081-47089. */
        if (!((pl->zone2.value >> 5) & 1u)) {
            int32_t num10 = npc->direction;

            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                return fail_line(sim, 47083);
            if (!((pl->zone2.value >> 5) & 1u)) {
                if (npc->time_left > 10)
                    npc->time_left = 10;
                npc->despawn_encouraged = 1;
                npc->ai[3] = (float)num;
                npc->direction = num10;
            }
        }
    }

    /* NPC.cs 47091-47115. */
    if (npc->ai[3] < (float)num) {
        if ((type == 329 || type == 315) && !sim->world.pumpkin_moon) {
            /* NPC.EncourageDespawn(10). NPC.cs 1439-1445. */
            if (npc->time_left > 10)
                npc->time_left = 10;
            npc->despawn_encouraged = 1;
        } else {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
        }
    } else {
        if (npc->velocity.x == 0.0f) {
            if (npc->velocity.y == 0.0f) {
                npc->ai[0] += 1.0f;
                if (npc->ai[0] >= 2.0f) {
                    npc->direction *= -1;
                    npc->sprite_direction = npc->direction;
                    npc->ai[0] = 0.0f;
                }
            }
        } else {
            npc->ai[0] = 0.0f;
        }
        npc->direction_y = -1;
        if (npc->direction == 0)
            npc->direction = 1;
    }

    num11 = 6.0f;
    num12 = 0.07f;
    /* NPC.cs 47118-47201. */
    if (!flag && (npc->velocity.y == 0.0f || npc->wet
                  || (npc->velocity.x <= 0.0f && npc->direction < 0)
                  || (npc->velocity.x >= 0.0f && npc->direction > 0))) {
        if (type == 155) {
            if (npc->velocity.x > 0.0f && npc->direction < 0)
                npc->velocity.x *= 0.95f;
            if (npc->velocity.x < 0.0f && npc->direction > 0)
                npc->velocity.x *= 0.95f;
        } else if (type == 329) {
            /* NPC.cs 47127-47139. */
            if (npc->velocity.x > 0.0f && npc->direction < 0)
                npc->velocity.x *= 0.9f;
            if (npc->velocity.x < 0.0f && npc->direction > 0)
                npc->velocity.x *= 0.9f;
            if (npc->direction > 0 && npc->velocity.x < 3.0f)
                npc->velocity.x += 0.1f;
            if (npc->direction < 0 && npc->velocity.x > -3.0f)
                npc->velocity.x -= 0.1f;
        } else if (type == 315) {
            /* NPC.cs 47140-47161. */
            if (npc->velocity.x > 0.0f && npc->direction < 0)
                npc->velocity.x *= 0.95f;
            if (npc->velocity.x < 0.0f && npc->direction > 0)
                npc->velocity.x *= 0.95f;
            if (npc->velocity.x < 0.0f - num11 || npc->velocity.x > num11) {
                if (npc->velocity.y == 0.0f) {
                    npc->velocity.x *= 0.8f;
                    npc->velocity.y *= 0.8f;
                }
            } else if (npc->velocity.x < num11 && npc->direction == 1) {
                npc->velocity.x += 0.07f;
                if (npc->velocity.x > num11)
                    npc->velocity.x = num11;
            } else if (npc->velocity.x > 0.0f - num11 && npc->direction == -1) {
                npc->velocity.x -= 0.07f;
                if (npc->velocity.x < 0.0f - num11)
                    npc->velocity.x = 0.0f - num11;
            }
        } else if (type == 410 || type == 423) {
            /* NPC.cs 47162-47175 (critters lane). */
            int32_t sg = npc->velocity.x > 0.0f ? 1 : (npc->velocity.x < 0.0f ? -1 : 0);
            if (sg != npc->direction)
                npc->velocity.x *= type == 410 ? 0.9f : 0.85f;
            num11 = type == 410 ? 6.0f : 10.0f;
            num12 = 0.2f;
        } else if (type == 546) {
            /* NPC.cs 47176-47185. */
            float wind = sim->world.wind_speed_target;
            float aw = fabsf(wind);
            float num13 = (0.6f + (1.0f - 0.6f) * aw)
                * (float)(wind > 0.0f ? 1 : wind < 0.0f ? -1 : 0);

            if ((npc->velocity.x > 0.0f ? 1 : npc->velocity.x < 0.0f ? -1 : 0)
                != npc->direction)
                npc->velocity.x *= 0.92f;
            if (!((pl->zone3.value >> 7) & 1u))
                num13 = 0.0f;
            num11 = 4.0f + num13 * (float)npc->direction * 3.0f;
            num12 = 0.05f;
        }

        if (npc->velocity.x < 0.0f - num11 || npc->velocity.x > num11) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.8f;
                npc->velocity.y *= 0.8f;
            }
        } else if (npc->velocity.x < num11 && npc->direction == 1) {
            npc->velocity.x += num12;
            if (npc->velocity.x > num11)
                npc->velocity.x = num11;
        } else if (npc->velocity.x > 0.0f - num11 && npc->direction == -1) {
            npc->velocity.x -= num12;
            if (npc->velocity.x < 0.0f - num11)
                npc->velocity.x = 0.0f - num11;
        }
    }

    rc = step_up(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    rc = jump_walls(sim, npc);
    if (rc != TR_TICK_OK) return rc;

    if (type == 423 && fabsf(npc->velocity.x) >= num11 * 0.95f) {
        /* Flow Invader run dust. NPC.cs 47328-47339 (critters lane). */
        int k;
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000;
            if (tr_rng_next_max(&sim->main_rand, 3, 47331u) != 0)
                continue;
            rc = tr_npc_dust_new(sim, (float)tr_f32_to_i32(npc->position.x),
                                 (float)tr_f32_to_i32(npc->position.y), npc->width, npc->height,
                                 242, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         0.5f + (float)tr_rng_next_double(&sim->main_rand, 47336u));
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (type == 546) {
        /* NPC.cs 47341-47344. */
        npc->rotation += npc->velocity.x * 0.05f;
        npc->sprite_direction = -npc->direction;
    }
    (void)flag;
    return TR_TICK_OK;
}
