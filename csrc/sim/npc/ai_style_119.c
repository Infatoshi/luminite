/* Exact port of NPC.AI_119_Dandelion.
 * Oracle: NPC.cs 32025-32027 / 34965-35037. Census ai_styles.json style=119.
 * Types: 628 Angry Dandelion. Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <float.h>
#include <math.h>

static const int32_t k_style119_types[] = {
    628
};

int tr_npc_style119_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style119_types) / sizeof(k_style119_types[0]); i++) {
        if (k_style119_types[i] == type)
            return 1;
    }
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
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

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. Vector2.cs 387-390. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static int32_t rect_center_x(int32_t x, int32_t w)
{
    /* XNA Rectangle.Center.X. Rectangle.cs 88. */
    return x + w / 2;
}

static int32_t rect_center_y(int32_t y, int32_t h)
{
    return y + h / 2;
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

/* Item.NPCtoBanner. Item.cs 1897-2640. Full switch lives in loot.c
 * (tr_item_npc_to_banner): named negative ids, table for vanilla ids,
 * default 0. */
static int32_t npc_to_banner(int32_t id)
{
    return tr_item_npc_to_banner(id);
}

static int player_downwind(const tr_tick_npc_t *npc, const tr_tick_player_t *pl,
                           float wind, float max_dx)
{
    /* NPCUtils.SearchFilters.DownwindFromNPC. NPCUtils.cs 32-40. */
    float dx;
    float adx;
    float ady;

    if (!pl->active || pl->dead)
        return 0;
    dx = player_center_x(pl) - npc_center_x(npc);
    adx = fabsf(dx);
    ady = fabsf(player_center_y(pl) - npc_center_y(npc));
    if (!(ady < 100.0f) || !(adx < max_dx))
        return 0;
    if ((dx > 0.0f && wind > 0.0f) || (dx < 0.0f && wind < 0.0f))
        return 1;
    return 0;
}

static int should_face_player(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                              const tr_tick_player_t *pl, float tank_dist)
{
    /* NPC.ShouldFaceTarget Player case. NPC.cs 58894-58911. */
    float num;

    if (pl->dead)
        return 0;
    if (npc->type >= 0 && npc->type < 688 && pl->npc_type_no_aggro[npc->type]
        && npc->direction != 0)
        return 0;
    num = (float)(pl->width + pl->height + npc->width + npc->height) / 4.0f + 800.0f;
    if (pl->item_animation == 0 && pl->aggro < 0 && tank_dist > num) {
        if (npc->old_target >= 0)
            return npc->old_target >= 255;
        return 1;
    }
    return 1;
}

static int target_closest_downwind(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPCUtils.TargetClosestDownwindFromNPC. NPCUtils.cs 246-254.
     * SearchForTarget Players + DownwindFromNPC. NPCUtils.cs 167-220. */
    float best_adj = FLT_MAX;
    float best_dist = FLT_MAX;
    int32_t best = -1;
    float wind;
    int32_t j;
    int32_t n;
    int32_t hx;
    int32_t hy;
    const tr_tick_player_t *pl;

    wind = sim->world.wind_speed_current;
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    for (j = 0; j < 255; j++) {
        float dist;
        float adj;
        int no_aggro;

        if (j >= n)
            continue;
        pl = &sim->players[j];
        if (!pl->active || pl->dead || pl->ghost)
            continue;
        if (!player_downwind(npc, pl, wind, 600.0f))
            continue;
        dist = vec2_dist(npc_center_x(npc), npc_center_y(npc),
                         player_center_x(pl), player_center_y(pl));
        adj = dist - (float)pl->aggro;
        no_aggro = (npc->type >= 0 && npc->type < 688
                    && pl->npc_type_no_aggro[npc->type]) ? 1 : 0;
        if (no_aggro && npc->direction == 0)
            adj += 1000.0f;
        if (adj < best_adj) {
            best = j;
            best_adj = adj;
            best_dist = dist;
        }
        if (pl->tank_pet >= 0 && !no_aggro)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented tankPet SearchForTarget NPCUtils.cs 207");
    }
    if (best < 0)
        return TR_TICK_OK;

    pl = &sim->players[best];
    npc->target = best;
    hx = tr_f32_to_i32(pl->position.x);
    hy = tr_f32_to_i32(pl->position.y);
    npc->target_rect.x = hx;
    npc->target_rect.y = hy;
    npc->target_rect.w = pl->width;
    npc->target_rect.h = pl->height;
    if (!should_face_player(sim, npc, pl, best_dist))
        return TR_TICK_OK;
    /* NPC.FaceTarget. NPC.cs 58918-58921. */
    npc->direction = (!((float)rect_center_x(npc->target_rect.x, npc->target_rect.w)
                        < npc_center_x(npc))) ? 1 : -1;
    npc->direction_y = (!((float)rect_center_y(npc->target_rect.y, npc->target_rect.h)
                          < npc_center_y(npc))) ? 1 : -1;
    return TR_TICK_OK;
}

static int get_player_target_hitbox(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                    int32_t *hx, int32_t *hy, int32_t *hw, int32_t *hh)
{
    /* NPC.GetTargetData. NPC.cs 983-991. UsesNewTargetting excludes 628. */
    const tr_tick_player_t *pl;
    int32_t t;

    t = npc->target;
    if (t < 0 || t >= 255)
        return 0;
    if (t >= TR_TICK_SIM_PLAYER_CAP || t >= sim->player_count)
        return 0;
    pl = &sim->players[t];
    if (!pl->active || pl->dead || pl->ghost)
        return 0;
    *hx = tr_f32_to_i32(pl->position.x);
    *hy = tr_f32_to_i32(pl->position.y);
    *hw = pl->width;
    *hh = pl->height;
    return 1;
}

static int fire_seed(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                     float x, float y, float vx, float vy)
{
    int32_t slot;
    int32_t banner;
    tr_tick_projectile_t *proj;
    int rc;

    /* Projectile.NewProjectile type 836. NPC.cs 35022.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 73997. */
    rc = tr_projectile_new(sim, x, y, vx, vy, 836, 7, 1.0f,
                           sim->world.my_player, 0.0f, (float)npc->target, 0.0f,
                           &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_119 NewProjectile slot %d NPC.cs 35022", slot);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource NPC parent. Projectile.TML.cs 119-123. */
    proj->original_damage = proj->damage;
    banner = npc_to_banner(npc_banner_id(npc));
    if (banner < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                (int)npc_banner_id(npc));
    /* FindBannerToAssociateTo. Projectile.cs 9381-9387. */
    proj->banner_id_to_respond_to = banner;
    return TR_TICK_OK;
}

static int shoot_seeds(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num)
{
    int32_t i;
    int32_t num3;
    int rc;

    /* NPC.cs 35008-35025. The for-condition redraws Next(3) every iteration. */
    for (i = 0; i < 1 + tr_rng_next_max(&sim->main_rand, 3, 35008u); i++) {
        float vx;
        float vy;
        float px;
        float py;
        int32_t rx;
        int32_t ry;

        num3 = -1;
        if (num > 0.0f)
            num3 = 1;
        rx = tr_rng_next_range(&sim->main_rand, -2, 10, 35013u);
        ry = tr_rng_next_range(&sim->main_rand, -6, 6, 35013u);
        vx = 2.0f * (float)num3 + (float)(num3 * rx) * 0.25f;
        vy = -2.0f + (float)(10 + ry) * 0.25f;
        if (vy > -3.0f)
            vy = -3.0f;
        px = npc_center_x(npc) + (float)(num3 * rx);
        py = npc_center_y(npc) + (float)(10 + ry);
        px += (float)(num3 * 6);
        rc = fire_seed(sim, npc, px, py, vx, vy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    npc->net_update = 1;
    return TR_TICK_OK;
}

int tr_npc_ai_style_119(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag;
    float num;
    float num2;
    int rc;
    int32_t hx;
    int32_t hy;
    int32_t hw;
    int32_t hh;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_119 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_119 has no checkpoint");
    if (!tr_npc_style119_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=119 NPC.cs 34965",
                                (int)npc->type);

    /* NPC.cs 34967-34968. IsItAHappyWindyDay is _shouldUseWindyDayMusic. */
    if (!sim->world.should_use_windy_day_music && npc->time_left > 10)
        npc->time_left = 10;

    flag = 0;
    num = 0.0f;
    num2 = 0.0f;
    rc = target_closest_downwind(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;

    /* NPC.cs 34974-34981. GetTargetData Player hitbox. */
    if (get_player_target_hitbox(sim, npc, &hx, &hy, &hw, &hh)) {
        float wind = sim->world.wind_speed_current;
        num = (float)rect_center_x(hx, hw) - npc_center_x(npc);
        num2 = fabsf(num);
        flag = (fabsf((float)rect_center_y(hy, hh) - npc_center_y(npc)) < 100.0f
                && num2 < 600.0f
                && ((num > 0.0f && wind > 0.0f) || (num < 0.0f && wind < 0.0f)))
            ? 1 : 0;
    }

    if (npc->ai[0] == 1.0f) {
        npc->local_ai[0] = 0.0f;
        if (num2 < 500.0f)
            npc->local_ai[0] = 1.0f;
        if (sim->world.net_mode == 1)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented client AI_119 NPC.cs 34988");
        if (!flag) {
            npc->ai[0] = 0.0f;
            npc->net_update = 1;
        } else {
            if (npc->local_ai[0] != 1.0f)
                return TR_TICK_OK;
            npc->local_ai[1] += 1.0f;
            if (npc->local_ai[1] > 80.0f) {
                npc->ai[0] = 0.0f;
                npc->net_update = 1;
            } else {
                if (npc->local_ai[1] != 40.0f)
                    return TR_TICK_OK;
                rc = shoot_seeds(sim, npc, num);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (npc->ai[0] == 0.0f) {
        npc->local_ai[0] = 0.0f;
        npc->local_ai[1] = 0.0f;
        if (sim->world.net_mode != 1 && flag) {
            npc->ai[0] = 1.0f;
            npc->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style119(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    float wind;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 628. NPC.cs 58553-58636. */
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
    if (npc->type != 628) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-119 type NPC.cs 58553");
    }

    /* Main.WindForVisuals is windSpeedCurrent. Main.cs 2753. */
    wind = sim->world.wind_speed_current;
    npc->sprite_direction = (!(wind > 0.0f)) ? 1 : -1;
    if (npc->is_a_bestiary_icon_dummy) {
        int32_t num3 = npc->frame.y / num;
        int32_t num4 = 5;
        npc->sprite_direction = 1;
        npc->frame_counter += 1.0;
        if (npc->frame_counter > (double)num4) {
            npc->frame_counter -= (double)num4;
            num3++;
            if (num3 > 5)
                num3 = 0;
            npc->frame.y = num3 * num;
        }
    } else if (npc->ai[0] == 0.0f) {
        num5 = npc->frame.y / num;
        num6 = 8;
        if (num5 == 6) {
            npc->frame_counter += (double)(1.0f + 0.5f * fabsf(wind));
            if (npc->frame_counter > (double)num6) {
                npc->frame_counter -= (double)num6;
                num5 = 0;
                npc->frame.y = num5 * num;
            }
        } else if (num5 > 5) {
            num5 = 6;
            npc->frame_counter = 0.0;
            npc->frame.y = num5 * num;
        } else {
            npc->frame_counter += (double)(1.0f + 0.5f * fabsf(wind));
            if (npc->frame_counter > (double)num6) {
                npc->frame_counter -= (double)num6;
                num5++;
                if (num5 > 5)
                    num5 = 0;
                npc->frame.y = num5 * num;
            }
        }
    } else if (npc->local_ai[0] == 0.0f) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 4.0) {
            npc->frame_counter = 0.0;
            num7 = npc->frame.y / num;
            if (num7 == 6)
                num7 = 7;
            else if (num7 < 7)
                num7 = 6;
            else {
                num7++;
                if (num7 > 10)
                    num7 = 7;
            }
            npc->frame.y = num7 * num;
        }
    } else if (npc->local_ai[0] == 1.0f) {
        num8 = npc->frame.y / num;
        /* MathHelper.Lerp. FNA MathHelper.cs 237. */
        num8 = tr_f32_to_i32(7.0f + (20.0f - 7.0f)
                             * ((float)npc->frame_counter / 80.0f));
        if (num8 > 19)
            num8 = 19;
        if (num8 > 16)
            num8 -= 9;
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 80.0)
            npc->frame_counter = 0.0;
        npc->frame.y = num8 * num;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
