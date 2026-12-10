/* Exact port of Projectile.VanillaAI aiStyle 33 (ProjAIStyleID.Flare).
 * Oracle: Projectile.cs 20095-20178 inline body, OnTileCollide 14585-14594.
 * Census ai_styles.json projectile style=33 types 163, 310, 1008-1011.
 *
 * Supported types: Flare 163, Blue Flare 310, Spelunker Flare 1008,
 * Cursed Flare 1009, Rainbow Flare 1010, Shimmer Flare 1011. Unknown
 * types fail closed. The trail Dust.NewDust is ported for real; a
 * screen-culled call still lands its field writes on Main.dust[6000].
 * Lighting.AddLight is skipped under TerraRL headless / netMode 2. Type
 * 1008's SpelunkerProjectileHelper.CheckSpot draws Main.rand before
 * NewDust and stays fail-closed. Type 1010's hslToRgb writes the dust
 * color (Projectile.cs 20142-20147).
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style33_types[] = { 163, 310, 1008, 1009, 1010, 1011 };

int tr_projectile_style33_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style33_types) / sizeof(k_style33_types[0]); i++) {
        if (k_style33_types[i] == type)
            return 1;
    }
    return 0;
}

static int flare_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                      float num282, float num283)
{
    /* Projectile.cs 20116-20134: num285 per flare type; only the six
     * supported types reach here, default 127. */
    int32_t num285 = 127;
    int32_t ds = 6000;
    float px, py, vx, vy;
    int rc;

    if (proj->type == 310)
        num285 = 187;
    else if (proj->type == 1008)
        num285 = 169;
    else if (proj->type == 1009)
        num285 = 75;
    else if (proj->type == 1010)
        num285 = 66;
    else if (proj->type == 1011)
        num285 = 310;

    /* Projectile.cs 20136. NewDust is screen-culled before any fill RNG
     * (Dust.cs 146-165); culled calls return the 6000 dummy and the field
     * writes still land on it. */
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y - 2.0f, 6, 6,
                         num285, proj->velocity.x, proj->velocity.y, 100,
                         0, 0, 0, 0, 1.6f, &ds);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 20137-20141. */
    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_dust_set_vec2(sim, ds, "position", px - num282 * 1.0f,
                              py - num283 * 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx - num282, vy - num283);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 20142-20147. hslToRgb keeps alpha 255. */
    if (proj->type == 1010) {
        uint8_t r, g, b;

        tr_projectile_hsl_full_sat_half_lum(
            fmodf(sim->world.global_time_wrapped_hourly * 0.6f, 1.0f), &r, &g, &b);
        rc = tr_npc_dust_set_color(sim, ds, "color", r, g, b, 255);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_scale_mul(sim, ds, 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.75f, 0.75f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

/* Main.instance.SpelunkerProjectileHelper (GameContent/SpelunkerProjectileHelper.cs
 * 3-56). Runtime-only state: _frameCounter and _positionsChecked in the sim,
 * _tilesChecked as the per-sim pool 32 bitmap (one bit per map tile). Only the
 * helper's dust and RNG draws reach the digest. */

static int tile_spelunkable(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Main.IsTileSpelunkable Main.cs 18698-18713. No mods. */
    const tr_world_t *w = &sim->ck->world;
    size_t id = tr_tile_id(w, x, y);
    uint16_t t = w->tile_type[id];
    int16_t fx = w->state[id].frame_x;
    int16_t fy = w->state[id].frame_y;

    if (t < 699 && sim->world.tile_spelunker[t])
        return 1;
    if (t == 185 && fy == 18 && fx >= 576 && fx <= 882)
        return 1;
    if (t == 186 && fx >= 864 && fx <= 1170)
        return 1;
    return 0;
}

static int32_t clamp_box(int32_t v, int32_t lo, int32_t hi)
{
    /* Utils.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int spelunker_check_spot(tr_tick_sim_t *sim, float center_x, float center_y)
{
    /* CheckSpot, SpelunkerProjectileHelper.cs 24-53. _clampBox is
     * Rectangle(2, 2, maxTilesX - 2, maxTilesY - 2): Left/Top 2, Right/Bottom
     * maxTilesX/maxTilesY. */
    const tr_world_t *w = &sim->ck->world;
    int32_t num = tr_f32_to_i32(center_x) / 16;
    int32_t num2 = tr_f32_to_i32(center_y) / 16;
    int32_t num3 = clamp_box(num - 30, 2, sim->world.max_tiles_x);
    int32_t num4 = clamp_box(num + 30, 2, sim->world.max_tiles_x);
    int32_t num5 = clamp_box(num2 - 30, 2, sim->world.max_tiles_y);
    int32_t num6 = clamp_box(num2 + 30, 2, sim->world.max_tiles_y);
    uint8_t *checked;
    int32_t i, j;
    size_t bytes;

    if (sim->world.max_tiles_x <= 0 || sim->world.max_tiles_y <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Spelunker helper empty map");
    bytes = ((size_t)sim->world.max_tiles_x * (size_t)sim->world.max_tiles_y + 7) / 8;
    checked = tr_tick_sim_pool(sim, 32, bytes);
    if (!checked)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Spelunker helper tile bitmap");
    for (i = num3; i <= num4; i++) {
        for (j = num5; j <= num6; j++) {
            float lx = (float)(num - i);
            float ly = (float)(num2 - j);
            size_t bit;
            int32_t ds;

            /* Main.tile[i, j] is null outside the tile array. */
            if (i < 0 || j < 0 || i >= w->width || j >= w->height)
                continue;
            if ((w->state[tr_tile_id(w, i, j)].bits & TR_STATE_ACTIVE) == 0)
                continue;
            if (!tile_spelunkable(sim, i, j))
                continue;
            if ((float)sqrt((double)(lx * lx + ly * ly)) > 30.0f)
                continue;
            bit = (size_t)i + (size_t)j * (size_t)sim->world.max_tiles_x;
            if (checked[bit >> 3] & (uint8_t)(1u << (bit & 7u)))
                continue; /* _tilesChecked.Add returned false. */
            checked[bit >> 3] |= (uint8_t)(1u << (bit & 7u));
            if (tr_rng_next_max(&sim->main_rand, 4, 45u) != 0)
                continue; /* SpelunkerProjectileHelper.cs 45. */
            if (tr_npc_dust_new(sim, (float)(i * 16), (float)(j * 16), 16, 16, 204,
                                0.0f, 0.0f, 150, 0, 0, 0, 0, 0.3f, &ds) != TR_TICK_OK)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Spelunker helper dust");
            /* NewDustDirect then fadeIn = 0.75f, velocity *= 0.1f,
             * noLight = true (SpelunkerProjectileHelper.cs 46-50). */
            if (tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.75f) != TR_TICK_OK
                || tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f) != TR_TICK_OK
                || tr_npc_dust_set_bool(sim, ds, "noLight", 1) != TR_TICK_OK)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Spelunker helper dust fields");
        }
    }
    return TR_TICK_OK;
}

static int spelunker_add_spot(tr_tick_sim_t *sim, float center_x, float center_y)
{
    /* AddSpotToCheck, SpelunkerProjectileHelper.cs 24-53. HashSet<Vector2>
     * equality is exact float equality; the set is small (one entry per
     * distinct stuck position per 10-frame window). */
    int32_t k;

    for (k = 0; k < sim->spelunker_helper.positions_n; k++) {
        if (sim->spelunker_helper.positions[k].x == center_x
            && sim->spelunker_helper.positions[k].y == center_y)
            return TR_TICK_OK;
    }
    if (sim->spelunker_helper.positions_n >= (int32_t)(
            sizeof(sim->spelunker_helper.positions) / sizeof(sim->spelunker_helper.positions[0])))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Spelunker helper positions full");
    sim->spelunker_helper.positions[sim->spelunker_helper.positions_n].x = center_x;
    sim->spelunker_helper.positions[sim->spelunker_helper.positions_n].y = center_y;
    sim->spelunker_helper.positions_n++;
    return spelunker_check_spot(sim, center_x, center_y);
}

int tr_projectile_spelunker_helper_pre_update(tr_tick_sim_t *sim)
{
    /* OnPreUpdateAllProjectiles, SpelunkerProjectileHelper.cs 15-22; called
     * from Main.PreUpdateAllProjectiles (Main.cs 15068). */
    if (!sim)
        return TR_TICK_ERR_ARG;
    sim->spelunker_helper.frame_counter++;
    if (sim->spelunker_helper.frame_counter >= 10) {
        sim->spelunker_helper.frame_counter = 0;
        sim->spelunker_helper.positions_n = 0;
        /* The bitmap exists once a projectile checked tiles (CheckSpot
         * above); until then there is nothing to clear. */
        if (sim->world.max_tiles_x > 0 && sim->world.max_tiles_y > 0 && sim->pool_ptr[32]) {
            size_t bytes = ((size_t)sim->world.max_tiles_x * (size_t)sim->world.max_tiles_y + 7) / 8;
            uint8_t *bits = tr_tick_sim_pool(sim, 32, bytes);

            if (!bits)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Spelunker helper tile bitmap");
            memset(bits, 0, bytes);
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_spelunker_helper_add_spot(tr_tick_sim_t *sim, float center_x,
                                            float center_y)
{
    /* Exported for Player.cs 41388 (held Spelunker Glowstick 3002). */
    if (!sim)
        return TR_TICK_ERR_ARG;
    return spelunker_add_spot(sim, center_x, center_y);
}

int tr_projectile_ai_style_033(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num281;
    float num282;
    float num283;
    float num284;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 33 has no sim");
    if (!tr_projectile_style33_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 33 type=%d Projectile.cs 20095",
                                (int)proj->type);
    }

    /* Projectile.cs 20097-20100. */
    if (proj->alpha > 0) {
        proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }

    /* Projectile.cs 20103-20112. */
    num281 = 4.0f;
    num282 = proj->ai[0];
    num283 = proj->ai[1];
    if (num282 == 0.0f && num283 == 0.0f)
        num282 = 1.0f;
    num284 = (float)sqrt((double)(num282 * num282 + num283 * num283));
    num284 = num281 / num284;
    num282 *= num284;
    num283 *= num284;

    /* Projectile.cs 20113-20148. Dust.NewDust screen-culls before RNG. */
    if (proj->alpha < 70) {
        int rc = flare_dust(sim, proj, num282, num283);

        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 20151-20173. */
    if (proj->local_ai[0] == 0.0f) {
        proj->ai[0] = proj->velocity.x;
        proj->ai[1] = proj->velocity.y;
        proj->local_ai[1] += 1.0f;
        if (proj->local_ai[1] >= 30.0f) {
            proj->velocity.y += 0.09f;
            proj->local_ai[1] = 30.0f;
        }
    } else {
        tr_collision_ctx_t ctx;
        tr_vec2_t pos;

        fill_ctx(sim, &ctx);
        pos.x = proj->position.x;
        pos.y = proj->position.y;
        if (!tr_collision_solid_collision(&ctx, pos, proj->width, proj->height)) {
            proj->local_ai[0] = 0.0f;
            proj->local_ai[1] = 30.0f;
        }

        if (proj->type == 1008 && sim->world.net_mode != 2) {
            /* Projectile.cs 20164-20170. num287 = 30. */
            int32_t num287 = 30;
            const tr_tick_player_t *me;
            float dx, dy;

            if (sim->world.my_player < 0 || sim->world.my_player >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "aiStyle 33 myPlayer Projectile.cs 20166");
            me = &sim->players[sim->world.my_player];
            dx = (proj->position.x + (float)(proj->width / 2))
                - (me->position.x + (float)(me->width / 2));
            dy = (proj->position.y + (float)(proj->height / 2))
                - (me->position.y + (float)(me->height / 2));
            if ((float)sqrt((double)(dx * dx + dy * dy))
                < (float)(sim->world.screen_width + num287 * 16)) {
                int rc = spelunker_add_spot(sim, proj->position.x + (float)(proj->width / 2),
                                            proj->position.y + (float)(proj->height / 2));
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }

        proj->damage = 0;
    }

    /* Projectile.cs 20175-20177. 1.57f is the C# literal, not PI/2. */
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;
    proj->rotation = (float)atan2((double)proj->ai[1], (double)proj->ai[0])
        + 1.57f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_033_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 33 collide has no sim");
    if (!tr_projectile_style33_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 33 type=%d Projectile.cs 14585",
                                (int)proj->type);
    }

    /* Projectile.cs 14586-14593. Stick: embed by lastVelocity, zero vel. */
    if (proj->local_ai[0] == 0.0f) {
        if (proj->wet) {
            proj->position.x += last.x / 2.0f;
            proj->position.y += last.y / 2.0f;
        } else {
            proj->position.x += last.x;
            proj->position.y += last.y;
        }
        proj->velocity.x *= 0.0f;
        proj->velocity.y *= 0.0f;
        proj->local_ai[0] = 1.0f;
    }
    return TR_TICK_OK;
}
