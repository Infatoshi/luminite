/* Exact port of the inline aiStyle 22 body (hovering fighters).
 * Oracle: NPC.cs 16821-17254. Census ai_styles.json style=22.
 * Fixtures reach type 82 (Wraith) and type 122 (Gastropod collide).
 * Other registered types fail closed at the first unreached branch. */

#include "terraria/npc/npc_ai.h"

#include "terraria/checkpoint.h"
#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/light.h"
#include "terraria/projectile/projectile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <string.h>

static const int32_t k_style22_types[] = {
    75, 82, 122, 169, 182, 253, 268, 316, 330, 490
};

int tr_npc_style22_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style22_types) / sizeof(k_style22_types[0]); i++) {
        if (k_style22_types[i] == type)
            return 1;
    }
    return 0;
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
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

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->tile_type[tid(w, x, y)];
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y) || !w->liquid) return 0;
    return w->liquid[tid(w, x, y)].amount;
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}

static int hover_blocked(tr_tick_sim_t *sim, int32_t tx, int32_t ty, int *out)
{
    int sol;
    const tr_world_t *w = &sim->ck->world;

    /* Empty new Tile: not nactive, liquid 0. NPC.cs 17068-17071. */
    if (!tile_in(w, tx, ty)) {
        *out = 0;
        return TR_TICK_OK;
    }
    sol = main_tile_solid(sim, (int32_t)tile_type_at(w, tx, ty));
    if (sol < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_022 tileSolid OOB NPC.cs 17071");
    *out = (tile_nactive(w, tx, ty) && sol) || tile_liquid(w, tx, ty) > 0;
    return TR_TICK_OK;
}

static const tr_tick_player_t *player_at(const tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return &sim->players[0];
    return &sim->players[i];
}

static int style22_can_hit_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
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





int tr_npc_ai_style_022(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int flag16;
    int flag17;
    int flag18;
    int flag19;
    int flag20;
    int flag21;
    int32_t num298;
    int32_t num299;
    int32_t num300;
    int32_t num301;
    int32_t num331;
    int blocked;
    float num334;
    const tr_tick_player_t *pl;
    int32_t ti;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_022 has no sim");

    type = npc->type;
    if (!tr_npc_style22_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=22 NPC.cs 16822",
                                (int)type);

    flag16 = 0;
    /* NPC.cs 16824-16829. */
    flag17 = (type == 330 && !sim->world.pumpkin_moon) ? 1 : 0;
    if (type == 253 && !sim->world.eclipse)
        flag17 = 1;
    if (type == 490 && sim->world.day_time)
        flag17 = 1;

    if (npc->just_hit)
        npc->ai[2] = 0.0f;

    if (type == 316) {
        /* Ghost loses a dead or far target. NPC.cs 16834-16841. */
        int k;

        for (k = 0; k < 2; k++) {
            float dx;
            float dy;

            pl = player_at(sim, npc->target);
            dx = npc->position.x + (float)(npc->width / 2)
                - (pl->position.x + (float)(pl->width / 2));
            dy = npc->position.y + (float)(npc->height / 2)
                - (pl->position.y + (float)(pl->height / 2));
            if (!pl->dead && sqrtf(dx * dx + dy * dy) <= 3000.0f)
                break;
            if (k == 0) {
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                continue;
            }
            /* EncourageDespawn(10). NPC.cs 1439-1445. */
            if (npc->time_left > 10)
                npc->time_left = 10;
            npc->despawn_encouraged = 1;
            flag16 = 1;
            flag17 = 1;
        }
    }

    if (flag17) {
        /* NPC.cs 16843-16847. Next(-1, 2) when velocity.X == 0. */
        if (npc->velocity.x == 0.0f) {
            /* NPC.cs 16845-16846. */
            npc->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -1, 2,
                                                       16845u) * 1.5f;
            npc->net_update = 1;
        }
    } else if (npc->ai[2] >= 0.0f) {
        num298 = 16;
        flag18 = 0;
        flag19 = 0;
        if (npc->position.x > npc->ai[0] - (float)num298
            && npc->position.x < npc->ai[0] + (float)num298)
            flag18 = 1;
        else if ((npc->velocity.x < 0.0f && npc->direction > 0)
                 || (npc->velocity.x > 0.0f && npc->direction < 0))
            flag18 = 1;

        num298 += 24;
        if (npc->position.y > npc->ai[1] - (float)num298
            && npc->position.y < npc->ai[1] + (float)num298)
            flag19 = 1;

        if (flag18 && flag19) {
            npc->ai[2] += 1.0f;
            if (npc->ai[2] >= 30.0f && num298 == 16)
                flag16 = 1;
            if (npc->ai[2] >= 60.0f) {
                npc->ai[2] = -200.0f;
                npc->direction *= -1;
                npc->velocity.x *= -1.0f;
                npc->collide_x = 0;
            }
        } else {
            npc->ai[0] = npc->position.x;
            npc->ai[1] = npc->position.y;
            npc->ai[2] = 0.0f;
        }

        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    } else if (type == 253) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        npc->ai[2] += 2.0f;
    } else {
        if (type == 330)
            npc->ai[2] += 0.1f;
        else
            npc->ai[2] += 1.0f;

        ti = npc->target;
        pl = player_at(sim, ti);
        if (pl->position.x + (float)(pl->width / 2)
            > npc->position.x + (float)(npc->width / 2))
            npc->direction = -1;
        else
            npc->direction = 1;
    }

    num299 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f)
        + npc->direction * 2;
    num300 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    flag20 = 1;
    flag21 = 0;
    num301 = 3;

    if (type == 122) {
        /* NPC.cs 16903-16942. */
        if (npc->just_hit) {
            npc->ai[3] = 0.0f;
            npc->local_ai[1] = 0.0f;
        }
        ti = npc->target;
        pl = player_at(sim, ti);
        if (sim->world.net_mode != 1 && npc->ai[3] == 32.0f
            && !(npc->type >= 0 && npc->type < 688
                 && pl->npc_type_no_aggro[npc->type])) {
            /* Gastropod pink laser. NPC.cs 16909-16925 (critters lane). */
            float vx = npc->position.x + (float)npc->width * 0.5f;
            float vy = npc->position.y + (float)npc->height * 0.5f;
            float n303 = pl->position.x + (float)(pl->width / 2) - vx;
            float n304 = pl->position.y + (float)(pl->height / 2) - vy;
            float n305 = (float)sqrt((double)(n303 * n303 + n304 * n304));
            double maxr;
            double ang;
            float c, sn, rx, ry;
            int32_t slot = -1;
            n305 = 7.0f / n305;
            n303 *= n305;
            n304 *= n305;
            maxr = (double)(0.0125f * (3.14159274f * 2.0f));
            ang = tr_rng_next_double(&sim->main_rand, 16919u) * maxr;
            ang -= tr_rng_next_double(&sim->main_rand, 16919u) * maxr;
            c = (float)cos(ang);
            sn = (float)sin(ang);
            rx = 0.0f + (n303 * c - n304 * sn);
            ry = 0.0f + (n303 * sn + n304 * c);
            rc = tr_projectile_new(sim, vx, vy, rx, ry, 84, 25, 0.0f, sim->world.my_player,
                                   0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_projectile_from_npc(sim, npc, slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        num301 = 8;
        if (npc->ai[3] > 0.0f) {
            npc->ai[3] += 1.0f;
            if (npc->ai[3] >= 64.0f)
                npc->ai[3] = 0.0f;
        }
        if (sim->world.net_mode != 1 && npc->ai[3] == 0.0f) {
            npc->local_ai[1] += 1.0f;
            if (npc->local_ai[1] > 120.0f
                && style22_can_hit_player(sim, npc)
                && !(npc->type >= 0 && npc->type < 688
                     && pl->npc_type_no_aggro[npc->type])) {
                npc->local_ai[1] = 0.0f;
                npc->ai[3] = 1.0f;
                npc->net_update = 1;
            }
        }
    } else if (type == 75) {
        /* NPC.cs 16944-16956. Next(6) and Next(40) always. Dust is
         * presentation; off-screen NewDust returns 6000 with no extra RNG. */
        num301 = 4;
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        if (tr_rng_next_max(&sim->main_rand, 6, 16947u) == 0) {
            /* Pixie dust. NPC.cs 16948-16950 (critters lane: real NewDust). */
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                 npc->height, 55, 0.0f, 0.0f, 200, npc->color.r, npc->color.g,
                                 npc->color.b, npc->color.a, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
        }
        (void)tr_rng_next_max(&sim->main_rand, 40, 16953u);
        /* PlaySound is presentation. */
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    } else if (type == 169) {
        /* Ice Elemental. NPC.cs 16958-17015. */
        float vx, vy, n314, n315, n316;
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        rc = tr_light_add(sim, (int32_t)((npc->position.x + (float)(npc->width / 2)) / 16.0f),
                          (int32_t)((npc->position.y + (float)(npc->height / 2)) / 16.0f),
                          0.0f, 0.6f, 0.75f);
        npc->alpha = 30;
        if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 16962u) == 0) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                 npc->height, 92, 0.0f, 0.0f, 200, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->just_hit) {
            npc->ai[3] = 0.0f;
            npc->local_ai[1] = 0.0f;
        }
        ti = npc->target;
        pl = player_at(sim, ti);
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        n314 = pl->position.x + (float)(pl->width / 2) - vx;
        n315 = pl->position.y + (float)(pl->height / 2) - vy;
        n316 = (float)sqrt((double)(n314 * n314 + n315 * n315));
        n316 = 5.0f / n316;
        n314 *= n316;
        n315 *= n316;
        npc->direction = n314 > 0.0f ? 1 : -1;
        npc->sprite_direction = npc->direction;
        if (npc->direction < 0)
            npc->rotation = (float)atan2((double)(0.0f - n315), (double)(0.0f - n314));
        else
            npc->rotation = (float)atan2((double)n315, (double)n314);
        if (sim->world.net_mode != 1 && npc->ai[3] == 16.0f) {
            int32_t slot = -1;
            rc = tr_projectile_new(sim, vx, vy, n314, n315, 128, 45, 0.0f,
                                   sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_projectile_from_npc(sim, npc, slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        num301 = 10;
        if (npc->ai[3] > 0.0f) {
            npc->ai[3] += 1.0f;
            if (npc->ai[3] >= 64.0f)
                npc->ai[3] = 0.0f;
        }
        if (sim->world.net_mode != 1 && npc->ai[3] == 0.0f) {
            npc->local_ai[1] += 1.0f;
            if (npc->local_ai[1] > 120.0f && style22_can_hit_player(sim, npc)) {
                npc->local_ai[1] = 0.0f;
                npc->ai[3] = 1.0f;
                npc->net_update = 1;
            }
        }
    } else if (type == 268) {
        /* Ichor Sticker. NPC.cs 17017-17046 (critters lane). */
        ti = npc->target;
        pl = player_at(sim, ti);
        npc->rotation = npc->velocity.x * 0.1f;
        num301 = (pl->position.y + (float)(pl->height / 2)
                  < npc->position.y + (float)(npc->height / 2)) ? 12 : 6;
        if (sim->world.net_mode != 1 && !npc->confused) {
            npc->ai[3] += 1.0f;
            if (npc->just_hit) {
                npc->ai[3] = -45.0f;
                npc->local_ai[1] = 0.0f;
            }
            if (npc->ai[3] >= (float)(60 + tr_rng_next_max(&sim->main_rand, 60, 17027u))) {
                npc->ai[3] = 0.0f;
                if (style22_can_hit_player(sim, npc)) {
                    float vx = npc->position.x + (float)npc->width * 0.5f - 4.0f;
                    float vy = npc->position.y + (float)npc->height * 0.7f;
                    float n322 = pl->position.x + (float)(pl->width / 2) - vx;
                    float n323 = fabsf(n322) * 0.1f;
                    float n324 = pl->position.y + (float)(pl->height / 2) - vy - n323;
                    float n325;
                    int32_t slot = -1;
                    n322 += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 17035u);
                    n324 += (float)tr_rng_next_range(&sim->main_rand, -30, 21, 17036u);
                    n325 = (float)sqrt((double)(n322 * n322 + n324 * n324));
                    n325 = 10.0f / n325;
                    n322 *= n325;
                    n324 *= n325;
                    rc = tr_projectile_new(sim, vx, vy, n322, n324, 288, 40, 0.0f,
                                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = tr_npc_projectile_from_npc(sim, npc, slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }

    if (type == 490) {
        num301 = 4;
        if (npc->target >= 0) {
            float num330;
            ti = npc->target;
            pl = player_at(sim, ti);
            num330 = (pl->position.x + (float)(pl->width / 2)
                      - (npc->position.x + (float)(npc->width / 2)));
            {
                float dy = (pl->position.y + (float)(pl->height / 2)
                            - (npc->position.y + (float)(npc->height / 2)));
                num330 = sqrtf(num330 * num330 + dy * dy);
            }
            num330 /= 70.0f;
            if (num330 > 8.0f)
                num330 = 8.0f;
            num301 += tr_f32_to_i32(num330);
        }
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (npc->position.y + (float)npc->height > pl->position.y) {
        if (type == 330) {
            flag20 = 0;
        } else {
            for (num331 = num300; num331 < num300 + num301; num331++) {
                rc = hover_blocked(sim, num299, num331, &blocked);
                if (rc != TR_TICK_OK) return rc;
                if (blocked) {
                    if (num331 <= num300 + 1)
                        flag21 = 1;
                    flag20 = 0;
                    break;
                }
            }
        }
    }

    if (npc->type >= 0 && npc->type < 688 && pl->npc_type_no_aggro[npc->type]) {
        int flag22 = 0;
        for (num331 = num300; num331 < num300 + num301 - 2; num331++) {
            rc = hover_blocked(sim, num299, num331, &blocked);
            if (rc != TR_TICK_OK) return rc;
            if (blocked) {
                flag22 = 1;
                break;
            }
        }
        /* (!flag22).ToDirectionInt. NPC.cs 17094. */
        npc->direction_y = flag22 ? -1 : 1;
    }

    if (type == 169 || type == 268) {
        /* Ceiling check. NPC.cs 17097-17108 (critters lane). */
        const tr_world_t *cw = &sim->ck->world;
        for (num331 = num300 - 3; num331 < num300; num331++) {
            int32_t tt;
            int sol;
            if (!tile_in(cw, num299, num331))
                continue;
            tt = (int32_t)tile_type_at(cw, num299, num331);
            sol = main_tile_solid(sim, tt);
            if (sol < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_022 tileSolid OOB NPC.cs 17102");
            if ((tile_nactive(cw, num299, num331) && sol && !tr_tile_sets_platforms(tt))
                || tile_liquid(cw, num299, num331) > 0) {
                flag21 = 0;
                flag16 = 1;
                break;
            }
        }
    }

    if (flag16) {
        flag21 = 0;
        flag20 = 1;
        if (type == 268)
            npc->velocity.y += 2.0f;
    }

    if (flag20) {
        if (type == 75 || type == 169) {
            npc->velocity.y += 0.2f;
            if (npc->velocity.y > 2.0f)
                npc->velocity.y = 2.0f;
        } else if (type == 490) {
            npc->velocity.y += 0.03f;
            if ((double)npc->velocity.y > 0.75)
                npc->velocity.y = 0.75f;
        } else {
            npc->velocity.y += 0.1f;
            if (type == 316 && flag17) {
                npc->velocity.y -= 0.05f;
                if (npc->velocity.y > 6.0f)
                    npc->velocity.y = 6.0f;
            } else if (npc->velocity.y > 3.0f) {
                npc->velocity.y = 3.0f;
            }
        }
    } else {
        if (type == 75 || type == 169) {
            if ((npc->direction_y < 0 && npc->velocity.y > 0.0f) || flag21)
                npc->velocity.y -= 0.2f;
        } else if (type == 490) {
            if ((npc->direction_y < 0 && npc->velocity.y > 0.0f) || flag21)
                npc->velocity.y -= 0.075f;
            if (npc->velocity.y < -0.75f)
                npc->velocity.y = -0.75f;
        } else if (npc->direction_y < 0 && npc->velocity.y > 0.0f) {
            npc->velocity.y -= 0.1f;
        }
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
    }

    if (type == 75 && npc->wet) {
        npc->velocity.y -= 0.2f;
        if (npc->velocity.y < -2.0f)
            npc->velocity.y = -2.0f;
    }

    if (npc->collide_x) {
        npc->velocity.x = npc->old_velocity.x * -0.4f;
        if (npc->direction == -1 && npc->velocity.x > 0.0f && npc->velocity.x < 1.0f)
            npc->velocity.x = 1.0f;
        if (npc->direction == 1 && npc->velocity.x < 0.0f && npc->velocity.x > -1.0f)
            npc->velocity.x = -1.0f;
    }

    if (npc->collide_y) {
        npc->velocity.y = npc->old_velocity.y * -0.25f;
        if (npc->velocity.y > 0.0f && npc->velocity.y < 1.0f)
            npc->velocity.y = 1.0f;
        if (npc->velocity.y < 0.0f && npc->velocity.y > -1.0f)
            npc->velocity.y = -1.0f;
    }

    num334 = 2.0f;
    if (type == 75)
        num334 = 3.0f;
    if (type == 253)
        num334 = 4.0f;
    if (type == 490)
        num334 = 1.5f;
    if (type == 330) {
        npc->alpha = 0;
        num334 = 4.0f;
        if (!flag17) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
        } else {
            encourage_despawn(npc, 10);
        }
        if (npc->direction < 0 && npc->velocity.x > 0.0f)
            npc->velocity.x *= 0.9f;
        if (npc->direction > 0 && npc->velocity.x < 0.0f)
            npc->velocity.x *= 0.9f;
    }

    if (npc->direction == -1 && npc->velocity.x > 0.0f - num334) {
        npc->velocity.x -= 0.1f;
        if (npc->velocity.x > num334)
            npc->velocity.x -= 0.1f;
        else if (npc->velocity.x > 0.0f)
            npc->velocity.x += 0.05f;
        if (npc->velocity.x < 0.0f - num334)
            npc->velocity.x = 0.0f - num334;
    } else if (npc->direction == 1 && npc->velocity.x < num334) {
        npc->velocity.x += 0.1f;
        if (npc->velocity.x < 0.0f - num334)
            npc->velocity.x += 0.1f;
        else if (npc->velocity.x < 0.0f)
            npc->velocity.x -= 0.05f;
        if (npc->velocity.x > num334)
            npc->velocity.x = num334;
    }

    num334 = (type != 490) ? 1.5f : 1.0f;
    if (npc->direction_y == -1 && npc->velocity.y > 0.0f - num334) {
        npc->velocity.y -= 0.04f;
        if (npc->velocity.y > num334)
            npc->velocity.y -= 0.05f;
        else if (npc->velocity.y > 0.0f)
            npc->velocity.y += 0.03f;
        if (npc->velocity.y < 0.0f - num334)
            npc->velocity.y = 0.0f - num334;
    } else if (npc->direction_y == 1 && npc->velocity.y < num334) {
        npc->velocity.y += 0.04f;
        if (npc->velocity.y < 0.0f - num334)
            npc->velocity.y += 0.05f;
        else if (npc->velocity.y < 0.0f)
            npc->velocity.y -= 0.03f;
        if (npc->velocity.y > num334)
            npc->velocity.y = num334;
    }

    /* NPC.cs 17252-17253. */
    if (npc->type == 122)
        return tr_light_add(sim, (int32_t)npc->position.x / 16, (int32_t)npc->position.y / 16,
                            0.4f, 0.0f, 0.25f);
    return TR_TICK_OK;
}

int tr_npc_find_frame_style22(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;
    int32_t num292;
    int32_t num293;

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
    switch (type) {
    case 75:
        /* VanillaFindFrame pixie. NPC.cs 56306-56319. */
        if (npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        else
            npc->sprite_direction = -1;
        npc->rotation = npc->velocity.x * 0.1f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 56317");
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    case 122:
        /* VanillaFindFrame gastropod. NPC.cs 55891-55907. */
        npc->sprite_direction = npc->direction;
        npc->rotation = npc->velocity.x * 0.05f;
        if (npc->ai[3] > 0.0f) {
            int32_t num143 = tr_f32_to_i32(npc->ai[3] / 8.0f);
            npc->frame_counter = 0.0;
            npc->frame.y = (num143 + 3) * num;
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return TR_TICK_OK;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 8.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * 3)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    case 82:
    case 182:
    case 253:
    case 316: {
        /* VanillaFindFrame bat/wraith group. NPC.cs 56733-56789. */
        if (npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        if (npc->velocity.x < 0.0f)
            npc->sprite_direction = -1;
        npc->rotation = npc->velocity.x * 0.1f;
        npc->frame_counter += 1.0;
        num292 = 6;
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 56774");
        }
        count = sim->world.npc_frame_count[type];
        num293 = count;
        if (npc->frame_counter >= (double)num292) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * num293)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    case 268:
        /* VanillaFindFrame Ichor Sticker. NPC.cs 55390-55398 (critters lane). */
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    case 330:
        /* VanillaFindFrame Poltergeist. NPC.cs 56791-56803. */
        if (npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        if (npc->velocity.x < 0.0f)
            npc->sprite_direction = -1;
        npc->rotation = npc->velocity.x * 0.15f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 8.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    case 169:
        /* Ice Elemental: the 2/23/121 group, no rotation arm. NPC.cs 56211-56264. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 8.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    case 490:
        /* VanillaFindFrame Drippler. NPC.cs 55110-55118. */
        npc->rotation = npc->velocity.x * 0.15f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 6.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    default:
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-22 type NPC.cs 56737");
    }
}
