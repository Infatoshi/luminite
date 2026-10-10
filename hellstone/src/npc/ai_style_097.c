/* Exact port of the inline aiStyle 97 body (Nebula Floater).
 * Oracle: NPC.cs 30658-30794 plus AI_AttemptToFindTeleportSpot at 12340-12400.
 * Census type 420. Unknown types fail closed.
 * FindFrame: VanillaFindFrame case 420 at NPC.cs 53678-53685.
 * Projectile.NewProjectile type 574 (NebulaEye) at NPC.cs 30671. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <stdlib.h>

static const int32_t k_style97_types[] = {
    420
};

int tr_npc_style97_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style97_types) / sizeof(k_style97_types[0]); i++) {
        if (k_style97_types[i] == type)
            return 1;
    }
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center.X. Entity.cs 77. */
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

static float vec2_length(float x, float y)
{
    /* Vector2.Length. FNA Vector2.cs 180. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* Vector2.Normalize. FNA Vector2.cs 712-717. */
    float val = 1.0f / vec2_length(x, y);
    *ox = x * val;
    *oy = y * val;
}

static void rot_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static void rot_by_random(tr_tick_sim_t *sim, float x, float y, double max_radians,
                          uint32_t site, float *ox, float *oy)
{
    /* Utils.RotatedByRandom. Utils.cs 988. */
    double rad;

    rad = tr_rng_next_double(&sim->main_rand, site) * max_radians;
    /* C# evaluates the two draws left to right; C does not promise that. */
    rad -= tr_rng_next_double(&sim->main_rand, site) * max_radians;
    rot_by(x, y, rad, ox, oy);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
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

/* Collision.CanHit(base.Center, 1, 1, player.Center, 1, 1). NPC.cs 30695. */
static int style97_can_hit_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                   const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                npc_center_x(npc), npc_center_y(npc), 1, 1,
                                player_center_x(pl), player_center_y(pl), 1, 1);
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->wall_type || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_lava(const tr_world_t *w, int32_t x, int32_t y)
{
    /* Tile.lava: (bTileHeader & 0x60) == 32. Tile.cs 400. Packed as type 1. */
    if (!tile_in(w, x, y))
        return 0;
    return (w->liquid[tr_tile_id(w, x, y)].flags & 3u) == (uint8_t)TR_LIQUID_LAVA;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static void rect_union(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                       int32_t bx, int32_t by, int32_t bw, int32_t bh,
                       int32_t *ox, int32_t *oy, int32_t *ow, int32_t *oh)
{
    int32_t x1 = ax < bx ? ax : bx;
    int32_t y1 = ay < by ? ay : by;
    int32_t x2 = (ax + aw) > (bx + bw) ? (ax + aw) : (bx + bw);
    int32_t y2 = (ay + ah) > (by + bh) ? (ay + ah) : (by + bh);
    *ox = x1;
    *oy = y1;
    *ow = x2 - x1;
    *oh = y2 - y1;
}

/* Item.NPCtoBanner. Item.cs 2497. Type 420 -> 230. */
static int32_t npc_to_banner(int32_t id)
{
    if (id == 420)
        return 230;
    return -1;
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int fire_nebula_eye(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           float vx, float vy)
{
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *proj;

    /* Projectile.NewProjectile type 574. NPC.cs 30671.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 73997. */
    rc = tr_projectile_new(sim, npc_center_x(npc), npc_center_y(npc), vx, vy,
                           574, 0, 0.0f, sim->world.my_player,
                           0.0f, (float)npc->who_am_i, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_097 NewProjectile slot %d NPC.cs 30671",
                                (int)slot);
    proj = &sim->projectiles[slot];
    proj->original_damage = proj->damage;
    banner = npc_to_banner(npc_banner_id(npc));
    if (banner < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                (int)npc_banner_id(npc));
    proj->banner_id_to_respond_to = banner;
    return TR_TICK_OK;
}

/* NPC.AI_AttemptToFindTeleportSpot. NPC.cs 12340-12400.
 * Style 97 calls with range 20, telefrag 12, fluff 1, centered, in-air. */
static int attempt_teleport_spot(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 int32_t target_tile_x, int32_t target_tile_y,
                                 float *out_x, float *out_y, int *found)
{
    const tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3 = 0;
    int flag = 0;
    float num4 = 20.0f;
    int32_t range = 20;
    int32_t fluff = 1;
    int32_t telefrag = 12;

    w = &sim->ck->world;
    num = tr_f32_to_i32(npc_center_x(npc)) / 16;
    num2 = tr_f32_to_i32(npc_center_y(npc)) / 16;
    *found = 0;
    *out_x = 0.0f;
    *out_y = 0.0f;
    if (abs(num * 16 - target_tile_x * 16) + abs(num2 * 16 - target_tile_y * 16)
        > 2000) {
        num3 = 100;
        flag = 0;
    }
    while (!flag && num3 < 100) {
        int32_t num5;
        int32_t i;
        int32_t i_end;

        num3++;
        num5 = tr_rng_next_range(&sim->main_rand, target_tile_x - range,
                                 target_tile_x + range + 1, 12354u);
        i = tr_rng_next_range(&sim->main_rand, target_tile_y - range,
                              target_tile_y + range + 1, 12355u);
        i_end = target_tile_y + range;
        for (; i < i_end; i++) {
            int flag2;
            int solid;
            int cq;
            int32_t j;
            int32_t npl;
            int32_t rx;
            int32_t ry;
            int32_t rw;
            int32_t rh;

            /* teleportInAir skips the nactive filter. NPC.cs 12356. */
            if (i >= num2 - 1 && i <= num2 + 1 && num5 >= num - 1
                && num5 <= num + 1)
                continue;
            if (!tile_in(w, num5, i - 1))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "teleport tile OOB NPC.cs 12364");

            flag2 = 1;
            if (tile_lava(w, num5, i - 1))
                flag2 = 0;

            /* teleportInAir skips the tileSolid filter. NPC.cs 12368. */
            if (!flag2)
                continue;

            {
                tr_collision_query_t cqctx;

                fill_can_hit(sim, &cqctx);
                /* solidTileCheckCentered: SolidTiles(x+/-fluff, y+/-fluff).
                 * NPC.cs 12372. */
                cq = tr_collision_solid_tiles(&cqctx, num5 - fluff, num5 + fluff,
                                              i - fluff, i + fluff, &solid);
                if (cq != TR_CQ_OK)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "SolidTiles teleport NPC.cs 12372");
                if (solid)
                    continue;
            }

            rx = num5 * 16 - telefrag * 16;
            ry = i * 16 - telefrag * 16;
            rw = 16 + telefrag * 16 * 2;
            rh = 16 + telefrag * 16 * 2;
            npl = sim->player_count;
            if (npl > TR_TICK_SIM_PLAYER_CAP)
                npl = TR_TICK_SIM_PLAYER_CAP;
            for (j = 0; j < npl; j++) {
                const tr_tick_player_t *pl = &sim->players[j];
                int32_t hx;
                int32_t hy;
                int32_t mx;
                int32_t my;
                int32_t ux;
                int32_t uy;
                int32_t uw;
                int32_t uh;

                if (!pl->active || pl->dead || pl->ghost)
                    continue;
                hx = tr_f32_to_i32(pl->position.x);
                hy = tr_f32_to_i32(pl->position.y);
                mx = hx + tr_f32_to_i32(pl->velocity.x * num4);
                my = hy + tr_f32_to_i32(pl->velocity.y * num4);
                rect_union(mx, my, pl->width, pl->height, hx, hy, pl->width,
                           pl->height, &ux, &uy, &uw, &uh);
                if (rect_intersects(rx, ry, rw, rh, ux, uy, uw, uh)) {
                    flag2 = 0;
                    flag = 0;
                    break;
                }
            }
            if (flag2) {
                *out_x = (float)num5;
                *out_y = (float)i;
                flag = 1;
            }
            break;
        }
    }
    *found = flag;
    return TR_TICK_OK;
}

static int adjust_owned_eyes(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                             float subtract)
{
    int32_t i;
    int32_t n;
    int flag94 = 1;
    float who = (float)npc->who_am_i;

    n = sim->projectile_count;
    if (n > 1000)
        n = 1000;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < 1000 && i < n; i++) {
        const tr_tick_projectile_t *proj = &sim->projectiles[i];
        if (proj->active && proj->type == 574 && proj->ai[1] == who
            && !(proj->ai[0] >= 0.0f)) {
            flag94 = 0;
            break;
        }
    }
    if (!flag94)
        return TR_TICK_OK;
    for (i = 0; i < 1000 && i < n; i++) {
        tr_tick_projectile_t *proj = &sim->projectiles[i];
        if (proj->active && proj->type == 574 && proj->ai[1] == who)
            proj->ai[0] -= subtract;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_097(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num1497 = 7.0f;
    int32_t num1498 = 480;
    int32_t num1499 = 30;
    int32_t max_value6 = 6;
    int32_t ti;
    tr_tick_player_t *pl;
    float vector290_x;
    float vector290_y;
    float vector291_x;
    float vector291_y;
    int flag92;
    int flag93;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_097 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_097 has no checkpoint");
    if (!tr_npc_style97_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=97 NPC.cs 30658",
                                (int)npc->type);

    /* NPC.cs 30663-30673. */
    if (npc->local_ai[2] < 180.0f) {
        npc->local_ai[2] += 1.0f;
        if (sim->world.net_mode != 1
            && fmodf(npc->local_ai[2], 60.0f) == 0.0f) {
            float vx = 0.0f;
            float vy = 0.0f;

            while (fabsf(vx) < 1.5f) {
                float rx;
                float ry;

                rot_by_random(sim, 0.0f, 1.0f, 1.5707963705062866, 30668u,
                              &rx, &ry);
                vx = rx * 4.0f;
                vy = ry * 2.5f;
            }
            rc = fire_nebula_eye(sim, npc, vx, vy);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* NPC.cs 30675-30679. Hit sets localAI[1] = 1 at NPC.cs 65809. */
    if (npc->local_ai[1] == 1.0f) {
        npc->local_ai[1] = 0.0f;
        if (tr_rng_next_max(&sim->main_rand, max_value6, 30677u) == 0)
            npc->ai[0] = (float)num1498;
    }

    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_097 target %d NPC.cs 30682",
                                (int)ti);

    /* NPC.cs 30682-30688. */
    if (sim->world.net_mode != 1 && (!pl->active || pl->dead)) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 1.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
    }

    /* NPC.cs 30690-30691. */
    npc->rotation = fabsf(npc->velocity.x) * (float)npc->direction * 0.1f;
    npc->sprite_direction = -npc->direction;

    vector290_x = npc_center_x(npc) + (float)(npc->direction * 20);
    vector290_y = npc_center_y(npc) + 6.0f;
    vector291_x = player_center_x(pl) - vector290_x;
    vector291_y = player_center_y(pl) - vector290_y;
    flag92 = style97_can_hit_centers(sim, npc, pl);
    flag93 = 0;

    /* NPC.cs 30697-30717. Despawn after player death. */
    if (npc->ai[1] == 1.0f) {
        /* Sound is presentation (critters lane). */
        if (npc->local_ai[3] == 0.0f) {
            int k;
            npc->local_ai[3] = 1.0f;
            npc->ai[3] = 3.0f;
            for (k = 0; k < 20; k++) {
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                     npc->height, 242, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 2.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        npc->ai[3] -= 1.0f;
        if (npc->ai[3] <= 0.0f) {
            npc->active = 0;
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }

    /* NPC.cs 30719-30732. */
    if (vec2_length(vector291_x, vector291_y) > 400.0f || !flag92) {
        float vector292_x = vector291_x;
        float vector292_y = vector291_y;
        float len = vec2_length(vector292_x, vector292_y);
        int32_t num1502 = 30;

        if (len > num1497) {
            vec2_normalize(vector292_x, vector292_y, &vector292_x, &vector292_y);
            vector292_x *= num1497;
            vector292_y *= num1497;
        }
        /* Vector2 / float is *(1/divider). FNA Vector2.cs 1171-1176. */
        {
            float factor = 1.0f / (float)num1502;
            npc->velocity.x = (npc->velocity.x * (float)(num1502 - 1)
                               + vector292_x) * factor;
            npc->velocity.y = (npc->velocity.y * (float)(num1502 - 1)
                               + vector292_y) * factor;
        }
    } else {
        npc->velocity.x *= 0.98f;
        npc->velocity.y *= 0.98f;
        flag93 = 1;
    }

    /* NPC.cs 30734-30756. Apply a previously chosen teleport tile. */
    if (npc->ai[2] != 0.0f && npc->ai[3] != 0.0f) {
        /* Sounds are presentation (critters lane). */
        int pass, k;
        for (pass = 0; pass < 2; pass++) {
            if (pass == 1) {
                npc->position.x = npc->ai[2] * 16.0f - (float)(npc->width / 2);
                npc->position.y = npc->ai[3] * 16.0f - (float)(npc->height / 2);
                npc->velocity.x = 0.0f;
                npc->velocity.y = 0.0f;
                npc->ai[2] = 0.0f;
                npc->ai[3] = 0.0f;
            }
            for (k = 0; k < 20; k++) {
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                     npc->height, 242, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 2.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    npc->ai[0] += 1.0f;
    if (npc->ai[0] >= (float)num1498 && sim->world.net_mode != 1) {
        int32_t point15_x;
        int32_t point15_y;
        float chosen_x;
        float chosen_y;
        int found = 0;

        npc->ai[0] = 0.0f;
        /* Point point14 is unused. Player Center.ToTileCoordinates. Utils.cs 1035. */
        point15_x = tr_f32_to_i32(player_center_x(pl)) >> 4;
        point15_y = tr_f32_to_i32(player_center_y(pl)) >> 4;
        rc = attempt_teleport_spot(sim, npc, point15_x, point15_y,
                                   &chosen_x, &chosen_y, &found);
        if (rc != TR_TICK_OK)
            return rc;
        if (found) {
            npc->ai[1] = 20.0f;
            npc->ai[2] = chosen_x;
            npc->ai[3] = chosen_y;
            rc = adjust_owned_eyes(sim, npc, (float)num1499);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->net_update = 1;
    }

    /* NPC.cs 30789-30793. localAI[0]++ is live; the 13f compare is a no-op. */
    if (flag93 && vec2_length(npc->velocity.x, npc->velocity.y) < 2.0f
        && sim->world.net_mode != 1)
        npc->local_ai[0] += 1.0f;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style97(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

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
    if (!tr_npc_style97_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-97 type NPC.cs 53678");
    }
    if (type < 0 || type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 53678");
    }
    count = sim->world.npc_frame_count[type];
    /* VanillaFindFrame type 420. NPC.cs 53678-53685. */
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 5.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        if (count != 0 && npc->frame.y / num >= count)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
