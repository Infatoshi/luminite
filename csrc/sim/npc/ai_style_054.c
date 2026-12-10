/* Exact port of the inline aiStyle 54 Brain of Cthulhu body.
 * Oracle: NPC.cs 23130-23377. Census type 266. Unknown types fail closed.
 * FindFrame: NPC.cs 55120-55136. Creeper spawn, far despawn, first-hit
 * gore/dust, and the crimson-leave enrage path stay fail-closed until a
 * fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

#include <math.h>

static const int32_t k_style54_types[] = {
    266
};

int tr_npc_style54_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style54_types) / sizeof(k_style54_types[0]); i++) {
        if (k_style54_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_054 NPC.cs %d", line);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int zone_crimson(const tr_tick_player_t *pl)
{
    /* Player.ZoneCrimson. Player.cs 2401-2403. zone1 bit 6. */
    return (pl->zone1.value & (uint8_t)(1u << 6)) != 0;
}

static void entity_center(float pos_x, float pos_y, int32_t w, int32_t h,
                          float *cx, float *cy)
{
    /* Entity.Center. Entity.cs 75-78. */
    *cx = pos_x + (float)(w / 2);
    *cy = pos_y + (float)(h / 2);
}

static int vec2_is_zero(float x, float y)
{
    return x == 0.0f && y == 0.0f;
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y) ? 1 : 0;
    return 1;
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. Vector2.cs 712-716. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * inv;
    *out_y = y * inv;
}

static void vec2_safe_normalize(float x, float y, float defx, float defy,
                                float *ox, float *oy)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    if (vec2_is_zero(x, y) || vec2_has_nans(x, y)) {
        *ox = defx;
        *oy = defy;
        return;
    }
    vec2_normalize(x, y, ox, oy);
}

static float vec2_length(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_dot(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Dot. */
    return ax * bx + ay * by;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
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

static int worldgen_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. OOB/null catch is false. */
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;
    int solid;
    int solid_top;
    size_t id;

    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)w->tile_type[id];
    solid = main_tile_solid(sim, type);
    if (solid < 0)
        return -1;
    if (!solid)
        return 0;
    solid_top = main_tile_solid_top(sim, type);
    if (solid_top < 0)
        return -1;
    if (solid_top)
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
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

static int style54_can_hit_player(tr_tick_sim_t *sim, int32_t tx, int32_t ty,
                                  const tr_tick_player_t *pl)
{
    /* Collision.CanHit(new Vector2(tile*16, tile*16), 1, 1, player...). NPC.cs 23334. */
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                (float)(tx * 16), (float)(ty * 16), 1, 1,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

static int count_creepers(tr_tick_sim_t *sim)
{
    /* NPC.cs 23294-23298. Main.maxNPCs is 200. */
    int32_t i;
    int32_t n;
    int count = 0;

    n = sim->npc_count;
    if (n > 200)
        n = 200;
    for (i = 0; i < 200; i++) {
        if (i >= n)
            continue;
        if (sim->npcs[i].active && sim->npcs[i].type == 267)
            count++;
    }
    return count;
}

static int apply_boost_offset(float pvx, float pvy, int32_t *ox, int32_t *oy,
                              int32_t num_off_x, int32_t num_off_y, float boost)
{
    /* NPC.cs 23218-23222 and 23328-23332. */
    float vx = (float)(num_off_x * 16);
    float vy = (float)(num_off_y * 16);
    float nvelx, nvely, nvx, nvy, nx, ny, len;

    vec2_safe_normalize(pvx, pvy, 0.0f, 1.0f, &nvelx, &nvely);
    vec2_safe_normalize(vx, vy, 0.0f, 1.0f, &nvx, &nvy);
    if (vec2_dot(nvelx, nvely, nvx, nvy) > 0.0f) {
        vec2_safe_normalize(vx, vy, 0.0f, 0.0f, &nx, &ny);
        len = vec2_length(pvx, pvy);
        vx += (nx * boost) * len;
        vy += (ny * boost) * len;
    }
    *ox += tr_f32_to_i32(vx / 16.0f);
    *oy += tr_f32_to_i32(vy / 16.0f);
    return TR_TICK_OK;
}

int tr_npc_ai_style_054(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t ti;
    tr_tick_player_t *pl;
    float ncx, ncy, pcx, pcy;
    float num841, num842, num843, num844;
    float num853, num854, num855, num856;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_054 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_054 has no checkpoint");
    if (!tr_npc_style54_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=54 NPC.cs 23130",
                                (int)npc->type);

    /* NPC.cs 23132. */
    sim->world.npc_crimson_boss = npc->who_am_i;

    /* NPC.cs 23133-23145. Creeper minion spawn. GetBrainOfCthuluCreepersCount
     * NPC.cs 38287-38293. */
    if (sim->world.net_mode != 1 && npc->local_ai[0] == 0.0f) {
        int32_t cnt = sim->world.get_good_world ? 40 : 20;
        int32_t k;

        npc->local_ai[0] = 1.0f;
        for (k = 0; k < cnt; k++) {
            float x2, y4, vx, vy;
            int32_t slot = 200;

            entity_center(npc->position.x, npc->position.y, npc->width, npc->height, &x2, &y4);
            x2 += (float)tr_rng_next_range(&sim->main_rand, -npc->width, npc->width, 23139u);
            y4 += (float)tr_rng_next_range(&sim->main_rand, -npc->height, npc->height, 23140u);
            rc = tr_npc_new(sim, tr_f32_to_i32(x2), tr_f32_to_i32(y4), 267, 0, 0.0f, 0.0f,
                            0.0f, 0.0f, 255, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            /* new Vector2(Next * 0.1f, Next * 0.1f): arguments left to right. */
            vx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 23142u) * 0.1f;
            vy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 23142u) * 0.1f;
            if (slot >= 0 && slot < 200) {
                sim->npcs[slot].velocity.x = vx;
                sim->npcs[slot].velocity.y = vy;
                sim->npcs[slot].net_update = 1;
            }
        }
    }

    if (sim->world.net_mode != 1) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        /* NPC.cs 23149-23155. Far despawn. */
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            pl = player_at(sim, 0);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_054 missing player NPC.cs 23150");
        entity_center(npc->position.x, npc->position.y, npc->width, npc->height,
                      &ncx, &ncy);
        entity_center(pl->position.x, pl->position.y, pl->width, pl->height,
                      &pcx, &pcy);
        if (fabsf(ncx - pcx) + fabsf(ncy - pcy) > 6000.0f) {
            /* NPC.cs 23150-23154. No return; SendData is netMode 2 only. */
            npc->active = 0;
            npc->life = 0;
        }
    }

    if (npc->ai[0] < 0.0f) {
        /* Phase 2. NPC.cs 23158-23270. */
        if (sim->world.get_good_world)
            sim->world.npc_brain_of_gravity = npc->who_am_i;

        /* NPC.cs 23162-23174. First-hit gore/dust. Call-site rands always run. */
        if (npc->local_ai[2] == 0.0f) {
            /* NPC.cs 23162-23173. Sounds skipped under dedServ. */
            int32_t k;

            npc->local_ai[2] = 1.0f;
            for (k = 392; k <= 395; k++) {
                float gx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 23165u) * 0.2f;
                float gy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 23165u) * 0.2f;

                rc = tr_npc_gore_new(sim, npc->position.x, npc->position.y, gx, gy, k, 1.0f,
                                     NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (k = 0; k < 20; k++) {
                float dx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 23170u) * 0.2f;
                float dy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 23170u) * 0.2f;
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                     npc->height, 5, dx, dy, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }

        npc->dont_take_damage = 0;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            pl = player_at(sim, 0);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_054 missing player NPC.cs 23178");

        /* NPC.cs 23178-23187. Velocity lerp in oracle float order. */
        entity_center(npc->position.x, npc->position.y, npc->width, npc->height,
                      &ncx, &ncy);
        entity_center(pl->position.x, pl->position.y, pl->width, pl->height,
                      &pcx, &pcy);
        num841 = pcx - ncx;
        num842 = pcy - ncy;
        num843 = (float)sqrt((double)(num841 * num841 + num842 * num842));
        num844 = 8.0f;
        num843 = num844 / num843;
        num841 *= num843;
        num842 *= num843;
        npc->velocity.x = (npc->velocity.x * 50.0f + num841) / 51.0f;
        npc->velocity.y = (npc->velocity.y * 50.0f + num842) / 51.0f;

        if (npc->ai[0] == -1.0f) {
            if (sim->world.net_mode != 1) {
                npc->local_ai[1] += 1.0f;
                if (npc->just_hit)
                    npc->local_ai[1] -= (float)tr_rng_next_max(&sim->main_rand,
                                                               5, 23192u);
                {
                    int32_t num845 = 60 + tr_rng_next_max(&sim->main_rand,
                                                          120, 23194u);
                    if (sim->world.net_mode != 0)
                        return fail_line(sim, 23195);
                    if (npc->local_ai[1] >= (float)num845) {
                        npc->local_ai[1] = 0.0f;
                        rc = tr_npc_target_closest(sim, npc, 1);
                        if (rc != TR_TICK_OK)
                            return rc;
                        ti = npc->target;
                        pl = player_at(sim, ti);
                        if (!pl)
                            pl = player_at(sim, 0);
                        if (!pl)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                    "AI_054 missing player NPC.cs 23202");
                        {
                            int32_t num846 = 0;
                            do {
                                int32_t num847;
                                int32_t num848;
                                int32_t num851;
                                int32_t num852;
                                int solid;
                                float pvx, pvy;

                                num846++;
                                entity_center(pl->position.x, pl->position.y,
                                              pl->width, pl->height, &pcx, &pcy);
                                num847 = tr_f32_to_i32(pcx) / 16;
                                num848 = tr_f32_to_i32(pcy) / 16;
                                num851 = tr_rng_next_range(&sim->main_rand,
                                                           10, 13, 23210u);
                                num852 = tr_rng_next_range(&sim->main_rand,
                                                           10, 13, 23211u);
                                if (tr_rng_next_max(&sim->main_rand, 2, 23212u) == 0)
                                    num851 *= -1;
                                if (tr_rng_next_max(&sim->main_rand, 2, 23215u) == 0)
                                    num852 *= -1;
                                pvx = pl->velocity.x;
                                pvy = pl->velocity.y;
                                rc = apply_boost_offset(pvx, pvy, &num847, &num848,
                                                        num851, num852, 16.0f);
                                if (rc != TR_TICK_OK)
                                    return rc;
                                solid = worldgen_solid_tile(sim, num847, num848);
                                if (solid < 0)
                                    return fail_line(sim, 23224);
                                if (num846 > 100 || !solid) {
                                    npc->ai[3] = 0.0f;
                                    npc->ai[0] = -2.0f;
                                    npc->ai[1] = (float)num847;
                                    npc->ai[2] = (float)num848;
                                    npc->net_update = 1;
                                    npc->net_spam = 0;
                                    break;
                                }
                            } while (num846 <= 100);
                        }
                    }
                }
            }
        } else if (npc->ai[0] == -2.0f) {
            /* NPC.cs 23237-23254. */
            npc->velocity.x *= 0.9f;
            npc->velocity.y *= 0.9f;
            if (sim->world.net_mode != 0)
                npc->ai[3] += 15.0f;
            else
                npc->ai[3] += 25.0f;
            if (npc->ai[3] >= 255.0f) {
                npc->ai[3] = 255.0f;
                npc->position.x = npc->ai[1] * 16.0f - (float)(npc->width / 2);
                npc->position.y = npc->ai[2] * 16.0f - (float)(npc->height / 2);
                /* SoundEngine.PlaySound skipped under dedServ. NPC.cs 23248. */
                npc->ai[0] = -3.0f;
                npc->net_update = 1;
                npc->net_spam = 0;
            }
            npc->alpha = tr_f32_to_i32(npc->ai[3]);
        } else if (npc->ai[0] == -3.0f) {
            /* NPC.cs 23256-23269. */
            if (sim->world.net_mode != 0)
                npc->ai[3] -= 15.0f;
            else
                npc->ai[3] -= 25.0f;
            if (npc->ai[3] <= 0.0f) {
                npc->ai[3] = 0.0f;
                npc->ai[0] = -1.0f;
                npc->net_update = 1;
                npc->net_spam = 0;
            }
            npc->alpha = tr_f32_to_i32(npc->ai[3]);
        }
    } else {
        /* Phase 1. NPC.cs 23272-23361. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            pl = player_at(sim, 0);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_054 missing player NPC.cs 23275");

        entity_center(npc->position.x, npc->position.y, npc->width, npc->height,
                      &ncx, &ncy);
        entity_center(pl->position.x, pl->position.y, pl->width, pl->height,
                      &pcx, &pcy);
        num853 = pcx - ncx;
        num854 = pcy - ncy;
        num855 = (float)sqrt((double)(num853 * num853 + num854 * num854));
        num856 = 1.0f;
        if (sim->world.get_good_world)
            num856 *= 3.0f;
        if (num855 < num856) {
            npc->velocity.x = num853;
            npc->velocity.y = num854;
        } else {
            num855 = num856 / num855;
            npc->velocity.x = num853 * num855;
            npc->velocity.y = num854 * num855;
        }

        if (npc->ai[0] == 0.0f) {
            if (sim->world.net_mode != 1) {
                int num857 = count_creepers(sim);
                if (num857 == 0) {
                    npc->ai[0] = -1.0f;
                    npc->local_ai[1] = 0.0f;
                    npc->alpha = 0;
                    npc->net_update = 1;
                }
                npc->local_ai[1] += 1.0f;
                if (npc->local_ai[1] >= (float)(120 + tr_rng_next_max(&sim->main_rand,
                                                                      300, 23308u))) {
                    npc->local_ai[1] = 0.0f;
                    rc = tr_npc_target_closest(sim, npc, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                    ti = npc->target;
                    pl = player_at(sim, ti);
                    if (!pl)
                        pl = player_at(sim, 0);
                    if (!pl)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                "AI_054 missing player NPC.cs 23312");
                    {
                        int32_t num859 = 0;
                        do {
                            int32_t num860;
                            int32_t num861;
                            int32_t num864;
                            int32_t num865;
                            int solid;
                            int can;
                            float pvx, pvy;

                            num859++;
                            entity_center(pl->position.x, pl->position.y,
                                          pl->width, pl->height, &pcx, &pcy);
                            num860 = tr_f32_to_i32(pcx) / 16;
                            num861 = tr_f32_to_i32(pcy) / 16;
                            num864 = tr_rng_next_range(&sim->main_rand,
                                                       12, 41, 23320u);
                            num865 = tr_rng_next_range(&sim->main_rand,
                                                       12, 41, 23321u);
                            if (tr_rng_next_max(&sim->main_rand, 2, 23322u) == 0)
                                num864 *= -1;
                            if (tr_rng_next_max(&sim->main_rand, 2, 23325u) == 0)
                                num865 *= -1;
                            pvx = pl->velocity.x;
                            pvy = pl->velocity.y;
                            rc = apply_boost_offset(pvx, pvy, &num860, &num861,
                                                    num864, num865, 16.0f);
                            if (rc != TR_TICK_OK)
                                return rc;
                            solid = worldgen_solid_tile(sim, num860, num861);
                            if (solid < 0)
                                return fail_line(sim, 23334);
                            can = 0;
                            if (!solid && num859 <= 75)
                                can = style54_can_hit_player(sim, num860, num861, pl);
                            if (num859 > 100
                                || (!solid && (num859 > 75 || can))) {
                                npc->ai[0] = 1.0f;
                                npc->ai[1] = (float)num860;
                                npc->ai[2] = (float)num861;
                                npc->net_update = 1;
                                break;
                            }
                        } while (num859 <= 100);
                    }
                }
            }
        } else if (npc->ai[0] == 1.0f) {
            /* NPC.cs 23345-23353. Phase 1 fade-out and teleport. */
            npc->alpha += 5;
            if (npc->alpha >= 255) {
                /* SoundEngine.PlaySound skipped under dedServ. NPC.cs 23348. */
                npc->alpha = 255;
                npc->position.x = npc->ai[1] * 16.0f - (float)(npc->width / 2);
                npc->position.y = npc->ai[2] * 16.0f - (float)(npc->height / 2);
                npc->ai[0] = 2.0f;
            }
        } else if (npc->ai[0] == 2.0f) {
            /* NPC.cs 23355-23360. Phase 1 fade-in. */
            npc->alpha -= 5;
            if (npc->alpha <= 0) {
                npc->alpha = 0;
                npc->ai[0] = 0.0f;
            }
        }
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_054 missing player NPC.cs 23364");
    /* NPC.cs 23364-23376. Enrage when the target is dead or not in crimson. */
    if (pl->dead || !zone_crimson(pl)) {
        if (npc->local_ai[3] < 120.0f)
            npc->local_ai[3] += 1.0f;
        if (npc->local_ai[3] > 60.0f)
            npc->velocity.y += (npc->local_ai[3] - 60.0f) * 0.25f;
        npc->ai[0] = 2.0f;
        npc->alpha = 10;
    } else if (npc->local_ai[3] > 0.0f) {
        npc->local_ai[3] -= 1.0f;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style54(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 266. NPC.cs 55120-55136. */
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
    if (!tr_npc_style54_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-54 type NPC.cs 55120");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter > 6.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
    }
    if (npc->ai[0] >= 0.0f) {
        if (npc->frame.y > num * 3)
            npc->frame.y = 0;
    } else {
        if (npc->frame.y < num * 4)
            npc->frame.y = num * 4;
        if (npc->frame.y > num * 7)
            npc->frame.y = num * 4;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
