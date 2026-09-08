/* Exact port of NPC.AI_109_DarkMage.
 * Oracle: NPC.cs 31994-31997 / 49800-50122. Census ai_styles.json style=109.
 * Types 564 (Dark Mage) and 565 (Hardmode Dark Mage). Fixtures cover
 * approach, in-range cast timer, the type-675 bolt tick, and type 565.
 * Skeleton raise, heal, and other unreached branches stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style109_types[] = {
    564, 565
};

int tr_npc_style109_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style109_types) / sizeof(k_style109_types[0]); i++) {
        if (k_style109_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_109 NPC.cs %d", line);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * inv;
    *out_y = y * inv;
}

static void vec2_safe_normalize(float x, float y, float def_x, float def_y,
                                float *out_x, float *out_y)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    if ((x == 0.0f && y == 0.0f) || vec2_has_nans(x, y)) {
        *out_x = def_x;
        *out_y = def_y;
        return;
    }
    vec2_normalize(x, y, out_x, out_y);
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-78. */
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

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tid(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tid(w, x, y)];
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y) || !w->liquid)
        return 0;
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

    /* Empty new Tile: not nactive, liquid 0. NPC.cs 50009-50012. */
    if (!tile_in(w, tx, ty)) {
        *out = 0;
        return TR_TICK_OK;
    }
    sol = main_tile_solid(sim, (int32_t)tile_type_at(w, tx, ty));
    if (sol < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_109 tileSolid OOB NPC.cs 50012");
    *out = (tile_nactive(w, tx, ty) && sol) || tile_liquid(w, tx, ty) > 0;
    return TR_TICK_OK;
}

static int has_valid_player_target(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.HasValidTarget player branch. NPC.cs 795-804. */
    int32_t t = npc->target;
    const tr_tick_player_t *pl;

    if (t < 0 || t >= 255 || t >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    pl = &sim->players[t];
    if (!pl->active || pl->dead || pl->ghost)
        return 0;
    return 1;
}

static void get_target_center(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                              float *out_x, float *out_y)
{
    /* GetTargetData. NPC.cs 983-991 / NPCAimedTarget.cs 15-17. */
    const tr_tick_player_t *pl;

    *out_x = 0.0f;
    *out_y = 0.0f;
    if (npc->target >= 300)
        return;
    if (!has_valid_player_target(sim, npc))
        return;
    pl = &sim->players[npc->target];
    /* NPCAimedTarget.Center is Position + Size/2f. Even widths match
     * Entity.Center integer half. */
    *out_x = player_center_x(pl);
    *out_y = player_center_y(pl);
}

static int can_hit_line_centers(tr_tick_sim_t *sim, float ax, float ay,
                                float bx, float by)
{
    tr_collision_query_t cq;

    /* Collision.CanHitLine(Center, 0, 0, Center, 0, 0). NPC.cs 49901. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit_line(&cq, ax, ay, 0, 0, bx, by, 0, 0);
}

static int should_face_player(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                              int32_t player_index, float tank_dist)
{
    const tr_tick_player_t *pl;
    float num;

    /* NPC.ShouldFaceTarget Player case. NPC.cs 58894-58911. */
    if (player_index < 0 || player_index >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    pl = &sim->players[player_index];
    if (pl->dead)
        return 0;
    if (npc->type >= 0 && npc->type < 688 && pl->npc_type_no_aggro[npc->type]
        && npc->direction != 0)
        return 0;
    num = (float)(pl->width + pl->height + npc->width + npc->height) / 4.0f
        + 800.0f;
    if (pl->item_animation == 0 && pl->aggro < 0 && tank_dist > num) {
        if (npc->old_target >= 0)
            return npc->old_target >= 255;
        return 1;
    }
    return 1;
}

static int target_closest_old_ones(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPCUtils.TargetClosestOldOnesInvasion. NPCUtils.cs 224-233.
     * SearchForTarget All, OnlyPlayersInCertainDistance 200, OnlyCrystal. */
    int32_t i;
    int32_t n;
    int32_t nearest_npc = -1;
    int32_t nearest_tank = -1;
    float nearest_npc_d2 = 3.402823466e+38f;
    float nearest_tank_adj = 3.402823466e+38f;
    float nearest_tank_dist = 3.402823466e+38f;
    float cx;
    float cy;
    int32_t pc;

    cx = npc_center_x(npc);
    cy = npc_center_y(npc);

    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *other = &sim->npcs[i];
        float dx;
        float dy;
        float d2;

        if (!other->active || i == npc->who_am_i)
            continue;
        /* SearchFilters.OnlyCrystal. NPCUtils.cs 14-19. */
        if (other->type != 548)
            continue;
        if (other->dont_take_damage_from_hostiles)
            continue;
        dx = cx - npc_center_x(other);
        dy = cy - npc_center_y(other);
        d2 = dx * dx + dy * dy;
        if (d2 < nearest_npc_d2) {
            nearest_npc = i;
            nearest_npc_d2 = d2;
        }
    }

    pc = sim->player_count;
    if (pc > TR_TICK_SIM_PLAYER_CAP)
        pc = TR_TICK_SIM_PLAYER_CAP;
    if (pc > 255)
        pc = 255;
    for (i = 0; i < pc; i++) {
        const tr_tick_player_t *pl = &sim->players[i];
        float px;
        float py;
        float dist;
        float adj;
        int no_aggro;

        if (!pl->active || pl->dead || pl->ghost)
            continue;
        px = player_center_x(pl);
        py = player_center_y(pl);
        dist = vec2_dist(px, py, cx, cy);
        /* OnlyPlayersInCertainDistance(searcher.Center, 200). NPCUtils.cs 22. */
        if (dist > 200.0f)
            continue;
        adj = dist - (float)pl->aggro;
        no_aggro = (npc->type >= 0 && npc->type < 688
                    && pl->npc_type_no_aggro[npc->type]) ? 1 : 0;
        if (no_aggro && npc->direction == 0)
            adj += 1000.0f;
        if (adj < nearest_tank_adj) {
            nearest_tank = i;
            nearest_tank_adj = adj;
            nearest_tank_dist = dist;
        }
        if (pl->tank_pet >= 0 && !no_aggro)
            return fail_line(sim, 49891);
    }

    if (nearest_npc < 0 && nearest_tank < 0)
        return TR_TICK_OK;
    if (nearest_npc >= 0 && nearest_tank >= 0) {
        float npc_d = (float)sqrt((double)nearest_npc_d2);
        if (npc_d < nearest_tank_adj)
            return fail_line(sim, 49891);
    }
    if (nearest_npc >= 0 && nearest_tank < 0)
        return fail_line(sim, 49891);

    /* Player target. NPCUtils.cs 228-231 / FaceTarget NPC.cs 58918-58921. */
    npc->target = nearest_tank;
    {
        const tr_tick_player_t *pl = &sim->players[nearest_tank];
        npc->target_rect.x = tr_f32_to_i32(pl->position.x);
        npc->target_rect.y = tr_f32_to_i32(pl->position.y);
        npc->target_rect.w = pl->width;
        npc->target_rect.h = pl->height;
    }
    if (should_face_player(sim, npc, nearest_tank, nearest_tank_dist)) {
        int32_t rcx = npc->target_rect.x + npc->target_rect.w / 2;
        int32_t rcy = npc->target_rect.y + npc->target_rect.h / 2;
        npc->direction = (!((float)rcx < npc_center_x(npc))) ? 1 : -1;
        npc->direction_y = (!((float)rcy < npc_center_y(npc))) ? 1 : -1;
    }
    return TR_TICK_OK;
}

static int fire_dark_bolt(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          float tx, float ty)
{
    float ox;
    float oy;
    float nx;
    float ny;
    float vx;
    float vy;
    int32_t slot;
    int rc;
    tr_tick_projectile_t *proj;

    /* NPC.cs 49854-49858. netMode != 1. Projectile type 675. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    ox = npc_center_x(npc) + (float)(npc->direction * 10);
    oy = npc_center_y(npc) - 16.0f;
    vec2_safe_normalize(tx - ox, ty - oy, 0.0f, 1.0f, &nx, &ny);
    vx = nx * 14.0f;
    vy = ny * 14.0f;
    npc->direction = (vx > 0.0f) ? 1 : -1;
    ox = npc_center_x(npc) + (float)(npc->direction * 10);
    oy = npc_center_y(npc) - 16.0f;
    rc = tr_projectile_new(sim, ox, oy, vx, vy, 675, 40, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_109 NewProjectile slot %d NPC.cs 49858",
                                (int)slot);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource NPC parent. Projectile.TML.cs 121.
     * FindBannerToAssociateTo: NPCtoBanner(564/565) default 0. Item.cs 2636. */
    proj->original_damage = 40;
    proj->banner_id_to_respond_to = 0;
    return TR_TICK_OK;
}

static int spawn_dust_loop(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num15)
{
    int32_t j;
    int32_t max_value = 5;

    /* NPC.cs 49934-49950. Type 576/577 is not 564/565. */
    if (npc->type == 576 || npc->type == 577)
        max_value = 1;
    for (j = 0; j < num15; j++) {
        if (tr_rng_next_max(&sim->main_rand, max_value, 49942u) == 0)
            return fail_line(sim, 49943);
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_109(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag = 0;
    int flag2 = 0;
    int flag3 = 1;
    int flag4 = 0;
    int32_t num = 4;
    int32_t num2 = 3;
    int32_t num3 = 0;
    float num4 = 0.2f;
    float num5 = 2.0f;
    float num6 = -0.2f;
    float num7 = -4.0f;
    int flag5 = 1;
    float num8 = 2.0f;
    float num9 = 0.1f;
    float num10 = 1.0f;
    float num11 = 0.04f;
    int flag6 = 0;
    float num12 = 0.96f;
    int flag7 = 1;
    float target_x;
    float target_y;
    int32_t num18;
    int32_t num19;
    int32_t num20;
    int32_t num21;
    int32_t k;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_109 has no sim");
    if (!tr_npc_style109_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=109 NPC.cs 31996",
                                (int)npc->type);

    /* GetTargetData. NPC.cs 49821 / 983-991. */
    if (npc->target >= 300)
        return fail_line(sim, 49821);
    get_target_center(sim, npc, &target_x, &target_y);

    /* NPC.cs 49822-49951. */
    flag5 = 0;
    (void)num2;
    npc->rotation = npc->velocity.x * 0.04f;
    npc->sprite_direction = (npc->direction > 0) ? 1 : -1;
    num3 = 2;
    num6 = -0.05f;
    num7 = -0.4f;
    num4 = 0.05f;
    num5 = 0.2f;
    num10 = 0.5f;
    num11 = 0.02f;
    num8 = 0.5f;
    num9 = 0.1f;
    npc->local_ai[2] = 0.0f;
    /* DelegateMethods.v3_1 and PlotTileLine CastLightOpen are lighting.
     * Lighting is presentation and not in the tick sim. NPC.cs 49836-49837. */

    if (npc->ai[0] < 0.0f) {
        npc->ai[0] += 1.0f;
        if (npc->ai[0] > 0.0f)
            npc->ai[0] = 0.0f;
    }

    if (npc->ai[0] > 0.0f) {
        flag7 = 0;
        flag6 = 1;
        num12 = 0.9f;
        npc->ai[0] -= 1.0f;
        /* PlayTrackedSound is presentation. NPC.cs 49846-49847 / 49861. */
        if (npc->ai[1] == 2.0f && npc->ai[0] == 64.0f && sim->world.net_mode != 1)
            return fail_line(sim, 49850);
        if (npc->ai[1] == 0.0f && npc->ai[0] == 32.0f) {
            rc = fire_dark_bolt(sim, npc, target_x, target_y);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[1] == 1.0f && sim->world.net_mode != 1
            && (npc->ai[0] == 40.0f || npc->ai[0] == 48.0f
                || npc->ai[0] == 56.0f))
            return fail_line(sim, 49864);
        if (npc->ai[0] <= 0.0f) {
            float num13 = npc->ai[1];
            npc->ai[1] += 1.0f;
            if (npc->ai[1] >= 3.0f)
                npc->ai[1] = 0.0f;
            npc->ai[0] = -120.0f;
            if (num13 == 0.0f)
                npc->ai[0] = -20.0f;
            npc->net_update = 1;
        }
    }

    if (npc->ai[0] == 0.0f && npc->local_ai[3] >= 60.0f) {
        int flag8 = 0;
        float min_x = npc_center_x(npc) - 600.0f;
        float min_y = npc_center_y(npc) - 200.0f;
        float max_x = npc_center_x(npc) + 600.0f;
        float max_y = npc_center_y(npc) + 200.0f;
        int32_t num14 = 0;
        int32_t i;
        int32_t n;
        int flag9;

        n = sim->npc_count;
        if (n > TR_TICK_SIM_NPC_CAP)
            n = TR_TICK_SIM_NPC_CAP;
        if (n > 200)
            n = 200;
        for (i = 0; i < n; i++) {
            const tr_tick_npc_t *other = &sim->npcs[i];
            float ocx;
            float ocy;
            if (!other->active || other->life_max == other->life)
                continue;
            ocx = npc_center_x(other);
            ocy = npc_center_y(other);
            /* Vector2.Between. Utils.cs 1005-1010. */
            if (ocx >= min_x && ocx <= max_x && ocy >= min_y && ocy <= max_y) {
                num14++;
                if (num14 >= 2) {
                    flag8 = 1;
                    break;
                }
            }
        }
        if (!flag8)
            npc->ai[1] = 2.0f;
        if (npc->ai[1] == 2.0f) {
            /* DD2Event.CanRaiseGoblinsHere. DD2Event.cs 564-575.
             * Count is bound; elements stay in the checkpoint tree. */
            if (sim->world.dd2_event_dead_goblin_spots != 0)
                return fail_line(sim, 49897);
            npc->ai[1] = 0.0f;
        }
        flag9 = 1;
        if (npc->ai[1] == 0.0f) {
            float dist = vec2_dist(npc_center_x(npc), npc_center_y(npc),
                                   target_x, target_y);
            if (dist >= 1000.0f
                || !can_hit_line_centers(sim, npc_center_x(npc),
                                         npc_center_y(npc), target_x, target_y))
                flag9 = 0;
        }
        if (flag9) {
            int32_t kind = tr_f32_to_i32(npc->ai[1]);
            switch (kind) {
            case 0:
                npc->ai[0] = 97.0f;
                break;
            case 1:
                npc->ai[0] = 127.0f;
                break;
            case 2:
                npc->ai[0] = 183.0f;
                break;
            default:
                break;
            }
            npc->net_update = 1;
            flag6 = 1;
        }
    }

    if (npc->local_ai[3] == 0.0f)
        npc->alpha = 255;
    /* PlayTrackedSound is presentation. NPC.cs 49925. */
    if (npc->local_ai[3] < 60.0f) {
        int32_t num15;
        npc->local_ai[3] += 1.0f;
        npc->alpha -= 5;
        if (npc->alpha < 0)
            npc->alpha = 0;
        num15 = tr_f32_to_i32(npc->local_ai[3]) / 10;
        rc = spawn_dust_loop(sim, npc, num15);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->just_hit)
        npc->local_ai[2] = 0.0f;

    if (!flag2) {
        if (npc->local_ai[2] >= 0.0f) {
            float num17 = 16.0f;
            int flag10 = 0;
            int flag11 = 0;
            if (npc->position.x > npc->local_ai[0] - num17
                && npc->position.x < npc->local_ai[0] + num17) {
                flag10 = 1;
            } else if ((npc->velocity.x < 0.0f && npc->direction > 0)
                       || (npc->velocity.x > 0.0f && npc->direction < 0)) {
                flag10 = 1;
                num17 += 24.0f;
            }
            if (npc->position.y > npc->local_ai[1] - num17
                && npc->position.y < npc->local_ai[1] + num17)
                flag11 = 1;
            if (flag10 && flag11) {
                npc->local_ai[2] += 1.0f;
                if (npc->local_ai[2] >= 30.0f && num17 == 16.0f)
                    flag = 1;
                if (npc->local_ai[2] >= 60.0f) {
                    npc->local_ai[2] = -180.0f;
                    npc->direction *= -1;
                    npc->velocity.x *= -1.0f;
                    npc->collide_x = 0;
                }
            } else {
                npc->local_ai[0] = npc->position.x;
                npc->local_ai[1] = npc->position.y;
                npc->local_ai[2] = 0.0f;
            }
            if (flag7) {
                rc = target_closest_old_ones(sim, npc);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            npc->local_ai[2] += 1.0f;
            npc->direction = (target_x > npc_center_x(npc)) ? 1 : -1;
        }
    }

    num18 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f)
        + npc->direction * 2;
    num19 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    num20 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    num21 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f);
    if (flag6) {
        npc->velocity.x *= num12;
        npc->velocity.y *= num12;
        return TR_TICK_OK;
    }

    for (k = num19; k < num19 + num; k++) {
        int blocked = 0;
        rc = hover_blocked(sim, num18, k, &blocked);
        if (rc != TR_TICK_OK)
            return rc;
        if (blocked) {
            if (k <= num19 + 1)
                flag4 = 1;
            flag3 = 0;
            break;
        }
    }

    for (k = num20; k < num20 + num3; k++) {
        int blocked = 0;
        rc = hover_blocked(sim, num21, k, &blocked);
        if (rc != TR_TICK_OK)
            return rc;
        if (blocked) {
            flag4 = 1;
            flag3 = 0;
            break;
        }
    }

    if (flag5) {
        for (k = num19 - num2; k < num19; k++) {
            int blocked = 0;
            rc = hover_blocked(sim, num18, k, &blocked);
            if (rc != TR_TICK_OK)
                return rc;
            if (blocked) {
                flag4 = 0;
                flag = 1;
                break;
            }
        }
    }

    if (flag) {
        flag4 = 0;
        flag3 = 1;
    }

    if (flag3) {
        npc->velocity.y += num4;
        if (npc->velocity.y > num5)
            npc->velocity.y = num5;
    } else {
        if ((npc->direction_y < 0 && npc->velocity.y > 0.0f) || flag4)
            npc->velocity.y += num6;
        if (npc->velocity.y < num7)
            npc->velocity.y = num7;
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

    if (npc->direction == -1 && npc->velocity.x > 0.0f - num8) {
        npc->velocity.x -= num9;
        if (npc->velocity.x > num8)
            npc->velocity.x -= num9;
        else if (npc->velocity.x > 0.0f)
            npc->velocity.x += num9 / 2.0f;
        if (npc->velocity.x < 0.0f - num8)
            npc->velocity.x = 0.0f - num8;
    } else if (npc->direction == 1 && npc->velocity.x < num8) {
        npc->velocity.x += num9;
        if (npc->velocity.x < 0.0f - num8)
            npc->velocity.x += num9;
        else if (npc->velocity.x < 0.0f)
            npc->velocity.x -= num9 / 2.0f;
        if (npc->velocity.x > num8)
            npc->velocity.x = num8;
    }

    if (npc->direction_y == -1 && npc->velocity.y > 0.0f - num10) {
        npc->velocity.y -= num11;
        if (npc->velocity.y > num10)
            npc->velocity.y -= num11 * 1.25f;
        else if (npc->velocity.y > 0.0f)
            npc->velocity.y += num11 * 0.75f;
        /* Oracle writes 0f - num8, not num10. NPC.cs 50110. */
        if (npc->velocity.y < 0.0f - num10)
            npc->velocity.y = 0.0f - num8;
    } else if (npc->direction_y == 1 && npc->velocity.y < num10) {
        npc->velocity.y += num11;
        if (npc->velocity.y < 0.0f - num10)
            npc->velocity.y += num11 * 1.25f;
        else if (npc->velocity.y < 0.0f)
            npc->velocity.y -= num11 * 0.75f;
        if (npc->velocity.y > num10)
            npc->velocity.y = num10;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style109(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t y;
    static const int32_t k_atk0[14] = {
        6, 7, 5, 6, 7, 5, 6, 7, 8, 9, 10, 11, 12, 5
    };

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame types 564/565. NPC.cs 51606-51968. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style109_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-109 type NPC.cs 51606");
    }
    y = npc->frame.y;
    npc->frame.w = 80;
    npc->frame.h = 80;
    if (npc->ai[0] > 0.0f && npc->ai[1] == 0.0f) {
        int32_t i;
        npc->sprite_direction = npc->direction;
        if (y < 5 || y > 13)
            npc->frame_counter = 0.0;
        y = 5;
        npc->frame_counter += 1.0;
        for (i = 1; i <= 14; i++) {
            if (npc->frame_counter >= (double)(7 * i)) {
                y = k_atk0[i - 1];
                if (i == 14)
                    npc->frame_counter = 0.0;
            }
        }
    } else if (npc->ai[0] > 0.0f && npc->ai[1] == 1.0f) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame DarkMage heal NPC.cs 51705");
    } else if (npc->ai[0] > 0.0f && npc->ai[1] == 2.0f) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame DarkMage raise NPC.cs 51811");
    } else {
        npc->frame_counter = npc->frame_counter
            + (double)(vec2_len(npc->velocity.x, npc->velocity.y) * 0.1f)
            + 1.0;
        if (npc->frame_counter >= 40.0 || npc->frame_counter < 0.0)
            npc->frame_counter = 0.0;
        y = tr_f64_to_i32(npc->frame_counter / 8.0);
    }
    npc->frame.y = y;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
