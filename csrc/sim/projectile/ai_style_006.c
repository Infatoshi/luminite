/* Exact port of Projectile.VanillaAI aiStyle 6 (powders and sprays).
 * Oracle: Projectile.cs 17868-18027 inline body. Census ai_styles.json
 * projectile style=6 types 10 (Purification Powder), 11 (Vile Powder),
 * 463 (Vicious Powder), 1019 (Fertilizer). This lane names 10 and 11.
 *
 * Dust.NewDust screen-culls before RNG (Dust.cs 161-165). Types 10 and 11
 * do not write dummy dust[6000] fields after a culled spawn. TileLoader
 * Convert(PurificationPowder=8) is a vanilla fallback no-op that restores
 * the original type, so type 10 uses the inline remaps plus SquareTileFrame.
 * Type 11 calls WorldGen.Convert(..., 1, 1); 463 converts with 4. Fertilizer
 * 1019 grows saplings (WorldGen.AttemptToGrowTreeFromSapling).
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_worldgen.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style6_types[] = { 10, 11, 463, 1019 };

int tr_projectile_style6_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style6_types) / sizeof(k_style6_types[0]); i++) {
        if (k_style6_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int remap_and_frame(tr_tick_sim_t *sim, int32_t x, int32_t y,
                           uint16_t new_type)
{
    tr_world_t *w;

    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return TR_TICK_OK;
    w->tile_type[tr_tile_id(w, x, y)] = new_type;
    /* WorldGen.SquareTileFrame. Projectile.cs 17945. netMode 1 send skipped. */
    return tr_tick_square_tile_frame(sim, x, y);
}

static int purify_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t t;
    int rc;

    /* Projectile.cs 17940-17990. Sequential ifs re-read the live type. */
    w = &sim->ck->world;
    t = tile_type_at(w, x, y);
    if (t == 23 || t == 199) {
        rc = remap_and_frame(sim, x, y, 2);
        if (rc != TR_TICK_OK)
            return rc;
    }
    t = tile_type_at(w, x, y);
    if (t == 25 || t == 203) {
        rc = remap_and_frame(sim, x, y, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    t = tile_type_at(w, x, y);
    if (t == 112 || t == 234) {
        rc = remap_and_frame(sim, x, y, 53);
        if (rc != TR_TICK_OK)
            return rc;
    }
    t = tile_type_at(w, x, y);
    if (t == 163 || t == 200) {
        rc = remap_and_frame(sim, x, y, 161);
        if (rc != TR_TICK_OK)
            return rc;
    }
    t = tile_type_at(w, x, y);
    if (t == 400 || t == 401) {
        rc = remap_and_frame(sim, x, y, 396);
        if (rc != TR_TICK_OK)
            return rc;
    }
    t = tile_type_at(w, x, y);
    if (t == 398 || t == 399) {
        rc = remap_and_frame(sim, x, y, 397);
        if (rc != TR_TICK_OK)
            return rc;
    }
    t = tile_type_at(w, x, y);
    if (t == 661 || t == 662) {
        rc = remap_and_frame(sim, x, y, 60);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int convert_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num92;
    int32_t num93;
    int32_t num94;
    int32_t num95;
    int32_t num96;
    int32_t num97;
    float vx;
    float vy;
    const tr_world_t *w;
    int rc;

    /* Projectile.cs 17914-18022. */
    num92 = tr_f32_to_i32(proj->position.x / 16.0f) - 1;
    num93 = tr_f32_to_i32((proj->position.x + (float)proj->width) / 16.0f) + 2;
    num94 = tr_f32_to_i32(proj->position.y / 16.0f) - 1;
    num95 = tr_f32_to_i32((proj->position.y + (float)proj->height) / 16.0f) + 2;
    if (num92 < 0)
        num92 = 0;
    if (num93 > sim->world.max_tiles_x)
        num93 = sim->world.max_tiles_x;
    if (num94 < 0)
        num94 = 0;
    if (num95 > sim->world.max_tiles_y)
        num95 = sim->world.max_tiles_y;

    w = &sim->ck->world;
    for (num96 = num92; num96 < num93; num96++) {
        for (num97 = num94; num97 < num95; num97++) {
            vx = (float)(num96 * 16);
            vy = (float)(num97 * 16);
            if (!(proj->position.x + (float)proj->width > vx)
                || !(proj->position.x < vx + 16.0f)
                || !(proj->position.y + (float)proj->height > vy)
                || !(proj->position.y < vy + 16.0f)
                || !tile_active_at(w, num96, num97))
                continue;

            /* TileLoader.Convert(PurificationPowder) is a vanilla no-op.
             * Projectile.cs 17941-17942. */
            if (proj->type == 10) {
                rc = purify_tile(sim, num96, num97);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (proj->type == 11 || proj->type == 463) {
                /* Projectile.cs 17993-17999. conversionType 1 (11) or 4
                 * (463), size 1. */
                rc = tr_tick_worldgen_convert(sim, num96, num97, proj->type == 11 ? 1 : 4, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            /* SkipPurificationConversion: type 10 OnTileConverted / OnWallConverted
             * are empty-mod no-ops. Projectile.cs 18001-18010. */
            /* Projectile.cs 18011-18021: Fertilizer grows CommonSapling tiles
             * (TileID.cs 175: 20, 590, 595, 615). */
            if (proj->type == 1019) {
                uint16_t tt = w->tile_type[tr_tile_id(w, num96, num97)];

                if (tt == 20 || tt == 590 || tt == 595 || tt == 615) {
                    if (sim->world.remix_world
                        && num97 >= (int32_t)sim->world.world_surface - 1
                        && num97 < sim->world.max_tiles_y - 20) {
                        rc = tr_tick_attempt_grow_tree_from_sapling(sim, num96, num97, 0);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    rc = tr_tick_attempt_grow_tree_from_sapling(
                        sim, num96, num97,
                        num97 > (int32_t)sim->world.world_surface - 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_006(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag3;
    int flag4;
    int32_t num90;
    int32_t num91;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 6 has no sim");
    if (!tr_projectile_style6_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 6 type=%d Projectile.cs 17868",
                                (int)proj->type);
    }

    /* Projectile.cs 17870-17874. */
    flag3 = (proj->type == 1019);
    proj->velocity.x *= 0.95f;
    proj->velocity.y *= 0.95f;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] == 180.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 17876-17907. First-tick dust. */
    if (proj->ai[1] == 0.0f) {
        proj->ai[1] = 1.0f;
        num90 = 30;
        if (flag3)
            num90 = 40;
        for (num91 = 0; num91 < num90; num91++) {
            /* Projectile.cs 17889: NewDust(position, w, h, 10 + type, velocity,
             * alpha 50); 463 uses 231 and 1019 uses dust 0. */
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height,
                                 flag3 ? 0 : (proj->type == 463 ? 231 : 10 + proj->type),
                                 proj->velocity.x,
                                 proj->velocity.y, 50, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (flag3) {
                /* Projectile.cs 17890-17904. */
                int ng = (num91 % 3) != 0;

                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", ng);
                if (rc == TR_TICK_OK && !ng) {
                    rc = tr_npc_dust_scale_mul(sim, ds, 1.25f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -2.2f);
                } else if (rc == TR_TICK_OK) {
                    rc = tr_npc_dust_scale_mul(sim, ds, 1.75f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.65f,
                                                      proj->velocity.y * 0.65f);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* Projectile.cs 17909-17913. */
    flag4 = (proj->owner == sim->world.my_player);
    if (flag3)
        flag4 = (sim->world.net_mode != 1);
    if (flag4 && (proj->type == 10 || proj->type == 11 || proj->type == 463
                  || flag3)) {
        rc = convert_loop(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 18025-18026: Vector2.Length is a float sqrt. */
    if (flag3 && (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                      + proj->velocity.y * proj->velocity.y)) < 0.5f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
