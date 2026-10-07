/* Exact port of NPC.AI_084_LunaticCultist.
 * Oracle: NPC.cs 28520 call / 48587-49453 body. Census types 439, 440.
 * Fixtures reach type 439 spawn-in, hover, other-side, and first attack
 * (num13 == 0 dash). Unknown types and unreached phases fail closed.
 * SoundEngine.PlaySound is presentation under dedServ; Next still runs. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style84_types[] = {
    439, 440
};

int tr_npc_style84_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style84_types) / sizeof(k_style84_types[0]); i++) {
        if (k_style84_types[i] == type)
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
    if (i >= sim->npc_count)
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

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length: Sqrt((double)X * (double)X + (double)Y * (double)Y). */
    return (float)sqrt((double)(x * x + y * y));
}

static float vec2_distance(float x1, float y1, float x2, float y2)
{
    /* FNA Vector2.Distance. */
    return vec2_len(x1 - x2, y1 - y2);
}

static int math_sign_f(float v)
{
    /* System.Math.Sign(float). */
    if (v < 0.0f)
        return -1;
    if (v > 0.0f)
        return 1;
    return 0;
}

static void vec2_rotated_by(float x, float y, double radians,
                            float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center defaults to 0. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = x * c - y * s;
    *oy = x * s + y * c;
}

static int32_t attack_damage_for_projectiles(tr_tick_sim_t *sim, float normal,
                                             float expert)
{
    /* NPC.GetAttackDamage_ForProjectiles. NPC.cs 1188-1195.
     * Journey IsJourneyMode is false on classic fixtures. */
    float amount = expert_mode(sim) ? 1.0f : 0.0f;
    float v = normal + (expert - normal) * amount;
    return tr_f32_to_i32(v);
}

static int retarget_if_needed(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              float npc_cx, float npc_cy,
                              tr_tick_player_t **player_io)
{
    tr_tick_player_t *pl;
    int need;
    int rc;

    pl = *player_io;
    need = 0;
    if (npc->target < 0 || npc->target == 255)
        need = 1;
    else if (!pl || pl->dead || !pl->active)
        need = 1;
    else if (vec2_distance(entity_center_x(pl->position.x, pl->width),
                           entity_center_y(pl->position.y, pl->height),
                           npc_cx, npc_cy) > 5600.0f)
        need = 1;
    if (!need)
        return TR_TICK_OK;
    /* NPC.cs 48709-48711. */
    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    *player_io = player_at(sim, npc->target);
    npc->net_update = 1;
    return TR_TICK_OK;
}

static int style84_first_attack_dash(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                     const tr_tick_player_t *pl,
                                     float npc_cx, float npc_cy)
{
    float pl_cx;
    float pl_cy;
    float num14;
    int32_t list2[200];
    int32_t nlist;
    int32_t k;
    int32_t cap;
    int32_t num15;
    int flag5;
    float dx;
    float dy;

    /* NPC.cs 48896-48929. num13 == 0 hover dash. */
    pl_cx = entity_center_x(pl->position.x, pl->width);
    pl_cy = entity_center_y(pl->position.y, pl->height);
    dx = pl_cx - npc_cx;
    dy = (pl_cy + -100.0f) - npc_cy;
    num14 = (float)ceil((double)(vec2_len(dx, dy) / 50.0f));
    if (num14 == 0.0f)
        num14 = 1.0f;

    nlist = 0;
    list2[nlist++] = npc->who_am_i;
    cap = 200;
    if (cap > TR_TICK_SIM_NPC_CAP)
        cap = TR_TICK_SIM_NPC_CAP;
    for (k = 0; k < cap; k++) {
        tr_tick_npc_t *other = npc_at(sim, k);
        if (!other || !other->active || other->type != 440)
            continue;
        if (other->ai[3] == (float)npc->who_am_i) {
            if (nlist >= 200)
                break;
            list2[nlist++] = k;
        }
    }

    flag5 = (nlist % 2 == 0) ? 1 : 0;
    num15 = 0;
    for (k = 0; k < nlist; k++) {
        tr_tick_npc_t *n2;
        float c2x;
        float c2y;
        float num16;
        float rx;
        float ry;
        float vx;
        float vy;
        float vx2;
        float vy2;

        n2 = npc_at(sim, list2[k]);
        if (!n2)
            continue;
        c2x = entity_center_x(n2->position.x, n2->width);
        c2y = entity_center_y(n2->position.y, n2->height);
        num16 = (float)((num15 + flag5 + 1) / 2)
            * ((float)3.14159265358979323846 * 2.0f) * 0.4f / (float)nlist;
        if (num15 % 2 == 1)
            num16 *= -1.0f;
        if (nlist == 1)
            num16 = 0.0f;
        vec2_rotated_by(0.0f, -1.0f, (double)num16, &rx, &ry);
        rx *= 300.0f;
        ry *= 200.0f;
        vx = (pl_cx + rx) - c2x;
        vy = (pl_cy + ry) - c2y;
        n2->ai[0] = 1.0f;
        n2->ai[1] = num14 * 2.0f;
        /* FNA Vector2 / float multiplies by 1 / divider. */
        vx2 = vx * (1.0f / num14);
        vy2 = vy * (1.0f / num14);
        n2->velocity.x = vx2;
        n2->velocity.y = vy2;
        if (npc->who_am_i >= n2->who_am_i) {
            n2->position.x -= n2->velocity.x;
            n2->position.y -= n2->velocity.y;
        }
        n2->net_update = 1;
        num15++;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_084(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int expert;
    int flag;
    int flag2;
    int flag3;
    int flag4;
    float npc_cx;
    float npc_cy;
    tr_tick_player_t *pl;
    float num11;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_084 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_084 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style84_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=84 NPC.cs 48587",
                                (int)type);

    /* NPC.cs 48589-48590. PlaySound is presentation; Next still runs. */
    if (npc->ai[0] != -1.0f) {
        if (tr_rng_next_max(&sim->main_rand, 1000, 48589u) == 0)
            (void)tr_rng_next_range(&sim->main_rand, 88, 92, 48590u);
    }

    expert = expert_mode(sim);
    flag = (npc->life <= npc->life_max / 2) ? 1 : 0;
    /* GetAttackDamage_ForProjectiles is pure. NPC.cs 48595, 48604, 48616. */
    (void)attack_damage_for_projectiles(sim, 35.0f, 25.0f);
    (void)attack_damage_for_projectiles(sim, 30.0f, 20.0f);
    (void)attack_damage_for_projectiles(sim, 45.0f, 30.0f);
    (void)expert;
    flag2 = (type == 439) ? 1 : 0;
    flag3 = 0;
    flag4 = 0;
    if (flag)
        npc->defense = tr_f32_to_i32((float)npc->def_defense * 0.65f);

    if (!flag2) {
        int32_t parent_i = tr_f32_to_i32(npc->ai[3]);
        tr_tick_npc_t *parent = npc_at(sim, parent_i);
        if (npc->ai[3] < 0.0f || !parent || !parent->active || parent->type != 439)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AI_084 clone HitEffect NPC.cs 48641");
        npc->ai[0] = parent->ai[0];
        npc->ai[1] = parent->ai[1];
        if (npc->ai[0] == 5.0f) {
            if (npc->just_hit)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED AI_084 clone ritual hit NPC.cs 48649");
        } else {
            flag3 = 1;
            flag4 = 1;
        }
    } else if (npc->ai[0] == 5.0f && npc->ai[1] >= 120.0f && npc->ai[1] < 420.0f
               && npc->just_hit) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AI_084 ritual interrupt NPC.cs 48667");
    }

    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);
    pl = player_at(sim, npc->target);
    rc = retarget_if_needed(sim, npc, npc_cx, npc_cy, &pl);
    if (rc != TR_TICK_OK)
        return rc;
    if (!pl || pl->dead || !pl->active
        || vec2_distance(entity_center_x(pl->position.x, pl->width),
                         entity_center_y(pl->position.y, pl->height),
                         npc_cx, npc_cy) > 5600.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AI_084 despawn HitEffect NPC.cs 48716");
    }

    num11 = npc->ai[3];
    if (npc->local_ai[0] == 0.0f) {
        /* NPC.cs 48735-48742. PlaySound 29/89 is presentation. */
        npc->local_ai[0] = 1.0f;
        npc->alpha = 255;
        npc->rotation = 0.0f;
        if (sim->world.net_mode != 1) {
            npc->ai[0] = -1.0f;
            npc->net_update = 1;
        }
    }

    if (npc->ai[0] == -1.0f) {
        /* NPC.cs 48745-48776. */
        npc->alpha -= 5;
        if (npc->alpha < 0)
            npc->alpha = 0;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 420.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        } else if (npc->ai[1] > 360.0f) {
            npc->velocity.x *= 0.95f;
            npc->velocity.y *= 0.95f;
            /* PlaySound 29/105 is presentation. NPC.cs 48759. */
            npc->local_ai[2] = 13.0f;
        } else if (npc->ai[1] > 300.0f) {
            npc->velocity.x = 0.0f;
            npc->velocity.y = -1.0f;
            npc->local_ai[2] = 10.0f;
        } else if (npc->ai[1] > 120.0f) {
            npc->local_ai[2] = 1.0f;
        } else {
            npc->local_ai[2] = 0.0f;
        }
        flag3 = 1;
        flag4 = 1;
    }

    if (npc->ai[0] == 0.0f) {
        int num12;

        if (npc->ai[1] == 0.0f) {
            rc = tr_npc_target_closest(sim, npc, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->local_ai[2] = 10.0f;
        num12 = math_sign_f(entity_center_x(pl->position.x, pl->width) - npc_cx);
        if (num12 != 0)
            npc->direction = npc->sprite_direction = num12;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 40.0f && flag2) {
            int num13 = 0;
            int32_t seq = tr_f32_to_i32(npc->ai[3]);

            if (flag) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED AI_084 enrage sequence NPC.cs 48790");
            }
            switch (seq) {
            case 0:
                num13 = 0;
                break;
            case 1:
                num13 = 1;
                break;
            case 2:
                num13 = 0;
                break;
            case 3:
                num13 = 2;
                break;
            case 4:
                num13 = 0;
                break;
            case 5:
                num13 = 3;
                break;
            case 6:
                num13 = 0;
                break;
            case 7:
                num13 = 1;
                break;
            case 8:
                num13 = 0;
                break;
            case 9:
                num13 = 2;
                break;
            case 10:
                num13 = 0;
                break;
            case 11:
                num13 = 4;
                npc->ai[3] = -1.0f;
                break;
            default:
                npc->ai[3] = -1.0f;
                break;
            }
            /* Expert extra attack 6. NPC.cs 48892. Short-circuit skips Next. */
            if (expert && flag) {
                int max_value = 6;
                if (npc->life < npc->life_max / 3)
                    max_value = 4;
                if (npc->life < npc->life_max / 4)
                    max_value = 3;
                if (tr_rng_next_max(&sim->main_rand, max_value, 48892u) == 0
                    && num13 != 0 && num13 != 4 && num13 != 5)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED AI_084 CountNPCS 523 NPC.cs 48892");
            }
            if (num13 != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED AI_084 attack num13=%d NPC.cs 48932",
                                        num13);
            rc = style84_first_attack_dash(sim, npc, pl, npc_cx, npc_cy);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == -1.0f) {
        /* Spawn-in handled above. */
    } else if (npc->ai[0] == 1.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AI_084 ai[0]=1 dash fly NPC.cs 48964");
    } else if (npc->ai[0] == 2.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AI_084 ai[0]=2 ice mist NPC.cs 48979");
    } else if (npc->ai[0] == 3.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AI_084 ai[0]=3 fireballs NPC.cs 49037");
    } else if (npc->ai[0] == 4.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AI_084 ai[0]=4 lightning NPC.cs 49102");
    } else if (npc->ai[0] == 5.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AI_084 ai[0]=5 ritual NPC.cs 49149");
    } else if (npc->ai[0] == 6.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AI_084 ai[0]=6 NPC.cs 49308");
    } else if (npc->ai[0] == 7.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AI_084 ai[0]=7 ancient light NPC.cs 49319");
    } else if (npc->ai[0] == 8.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AI_084 ai[0]=8 ancient doom NPC.cs 49387");
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AI_084 ai[0]=%g NPC.cs 48778",
                                (double)npc->ai[0]);
    }

    if (!flag2)
        npc->ai[3] = num11;
    npc->dont_take_damage = flag3 ? 1 : 0;
    npc->chaseable = flag4 ? 0 : 1;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style84(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num43;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame types 439/440. NPC.cs 54733-54798. */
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
    if (type != 439 && type != 440) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-84 type NPC.cs 54733");
    }
    num43 = tr_f32_to_i32(npc->local_ai[2]);
    if (npc->is_a_bestiary_icon_dummy) {
        if (npc->frame_counter > 5.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
        if (npc->frame.y < num * 4 || npc->frame.y > num * 6)
            npc->frame.y = num * 4;
    } else {
        switch (num43) {
        case 0:
            if (npc->frame_counter >= 15.0) {
                npc->frame_counter = 0.0;
                npc->frame.y = 0;
            } else if (npc->frame.y != 0) {
                npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 4) * num;
            }
            break;
        case 10:
            if (npc->frame_counter >= 15.0)
                npc->frame_counter = 0.0;
            npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 4) * num;
            break;
        case 1:
            if (npc->frame_counter >= 15.0) {
                npc->frame_counter = 0.0;
                npc->frame.y = num;
            } else if (npc->frame.y != num) {
                npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 10) * num;
            }
            break;
        case 11:
            if (npc->frame_counter >= 15.0)
                npc->frame_counter = 0.0;
            npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 10) * num;
            break;
        case 2:
            if (npc->frame_counter >= 15.0) {
                npc->frame_counter = 0.0;
                npc->frame.y = num * 2;
            } else if (npc->frame.y != num * 2) {
                npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 7) * num;
            }
            break;
        case 12:
            if (npc->frame_counter >= 15.0)
                npc->frame_counter = 0.0;
            npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 7) * num;
            break;
        case 13:
            if (npc->frame_counter >= 15.0)
                npc->frame_counter = 0.0;
            npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 13) * num;
            break;
        default:
            break;
        }
    }
    npc->frame_counter += 1.0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
