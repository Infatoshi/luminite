/* arena_dust.h: Main.dust on the slim sim (Dust.NewDust Dust.cs 144-273,
 * Dust.UpdateDust Dust.cs 406-2016).
 *
 * On a dedicated server every NewDust is culled before its draws. On the
 * 0083 client (sim->client.on) the camera follows the player, so dust
 * near the player is live: NewDust draws Main.rand and fills the first
 * inactive slot, and UpdateDust moves it each tick until it fades or
 * falls off the bottom of the screen. Slot order matters (NewDust takes
 * the first free slot and its draws depend on the slot index past half of
 * maxDustToDraw), so the slim keeps the pool's first TG_DUST_CAP slots in
 * the same order and fails closed past them.
 *
 * The slim keeps the fields the arena's dust types read or that decide
 * when a slot frees (position, velocity, scale, noGravity, type). The
 * arena's dust types are dirt and grass (0, 2: a sloped tile's KillTile dust), the slime
 * splatter (4), blood (5), sand (32),
 * drowning bubbles (34), antlion splatter (250) and water (33, 98-105);
 * only 32, 34 and water have UpdateDust arms, and only 34 draws Main.rand
 * there. NewDust of any
 * other type fails closed, as does a field write the slim does not keep.
 * Alpha, color, rotation and frame are presentation.
 *
 * The hellstone ports keep three copies of NewDust (npc/combat.c,
 * player/hurt.c, player/lava_honey.c); tg_dust_new is all three. */
#ifndef TG_ARENA_DUST_H
#define TG_ARENA_DUST_H

/* Dust.NewDust's screen cull, Dust.cs 161-165 (combat.c dust_on_screen):
 * a 10x10 box at the position against the screen grown by
 * 400 * (1 - dCount). */
TG_HD static TG_FN int tg_dust_on_screen(const tg_sim_t *sim, float px, float py)
{
    int32_t num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    int32_t rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    int32_t ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    int32_t rw = sim->world.screen_width + num * 2;
    int32_t rh = sim->world.screen_height + num * 2;
    int32_t vx = tr_f32_to_i32(px);
    int32_t vy = tr_f32_to_i32(py);
    return vx < rx + rw && rx < vx + 10 && vy < ry + rh && ry < vy + 10;
}

/* Water splash dust: Dust.dustWater types (33, 98-105) share their
 * NewDust and UpdateDust arms. */
TG_HD static inline int tg_dust_is_water(int32_t type)
{
    return type == 33 || (type >= 98 && type <= 105);
}

/* Dust collision tests (dust_update.c solid_coll, wet_coll), defined after
 * the lifted tile collision (arena_player_full.h). */
TG_HD static TG_FN int tg_dust_solid_coll(tg_sim_t *sim, float x, float y, int32_t w, int32_t h);
TG_HD static TG_FN int tg_dust_wet_coll(tg_sim_t *sim, float x, float y, int32_t w, int32_t h);
/* Lighting.AddLight(int, int, r, g, b) for the torch dust (defined after
 * tr_light_add in arena_player_full.h). */
TG_HD static TG_FN int tg_dust_light(tg_sim_t *sim, float px, float py, float r, float g, float b);

/* Dust types with no NewDust / UpdateDust arm (gen_dust_plain.py). */
#include "arena_dust_plain.inc"

/* The dust types the slim ports (see the header comment): the ones with an
 * arm ported below, and every type with no arm at all. */
TG_HD static inline int tg_dust_type_ported(int32_t type)
{
    if (type >= 0 && type < 324 && (TG_T(k_tg_dust_plain)[type >> 3] >> (type & 7)) & 1)
        return 1;
    return type == 0 || type == 1 || type == 2 || type == 4 || type == 5 || type == 6 || type == 14 || type == 17
        || type == 18
        || type == 32
        || type == 34 || type == 250 || tg_dust_is_water(type);
}

enum { TG_DUST_DUMMY = 6000 };

/* Dust.NewDust Dust.cs 144-273 (combat.c dust_new + dust_fill_slot). The
 * returned slot is TG_DUST_DUMMY when the dust was culled; color and alpha
 * are presentation. */
TG_HD static TG_FN int tg_dust_new(tg_sim_t *sim, float x, float y, int32_t width, int32_t height,
                             int32_t type, float speed_x, float speed_y, int32_t alpha,
                             float scale, int32_t *out_slot)
{
    int32_t i;
    int32_t maxd;
    int32_t num2 = width < 5 ? 5 : width;
    int32_t num3 = height < 5 ? 5 : height;
    int32_t fx;
    int32_t fy;
    tg_dust_t *d;

    if (out_slot)
        *out_slot = TG_DUST_DUMMY;
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TG_OK;
    if (!tg_dust_on_screen(sim, x, y))
        return TG_OK;
    maxd = sim->world.max_dust_to_draw;
    for (i = 0; i < TG_DUST_CAP; i++)
        if (!sim->dust[i].active)
            break;
    if (i == TG_DUST_CAP)
        return tg_fail(sim, TG_ERR_CAP, 197u); /* more live dust than the slim keeps */
    if (maxd > 0 && (double)i > (double)maxd * 0.5)
        return TG_UNPORTED(sim, 180u); /* the crowded-pool draws, Dust.cs 180-196 */
    sim->world.dust_d_count = 0.0f;
    if (!tg_dust_type_ported(type))
        return TG_UNPORTED(sim, 900000u + (uint32_t)type);
    /* Dust.cs 197-272 for a type with no NewDust arm. */
    d = &sim->dust[i];
    d->active = 1;
    d->type = (int16_t)type;
    d->no_gravity = 0;
    fx = tr_rng_next_max(&sim->main_rand, num2 - 4, 161u);
    fy = tr_rng_next_max(&sim->main_rand, num3 - 4, 161u);
    d->px = x + (float)fx + 4.0f;
    d->py = y + (float)fy + 4.0f;
    d->vx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 161u) * 0.1f + speed_x;
    d->vy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 161u) * 0.1f + speed_y;
    (void)tr_rng_next_max(&sim->main_rand, 3, 161u); /* frame row */
    d->scale = (1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 161u) * 0.01f) * scale;
    d->alpha = (int16_t)alpha;
    if (type == 6) {
        /* Dust.cs 235-239: the torch group (combat.c dust_fill_slot). */
        d->vy = (float)tr_rng_next_range(&sim->main_rand, -10, 6, 161u) * 0.1f;
        d->vx *= 0.3f;
        d->scale *= 0.7f;
    }
    if (type == 34) {
        /* Dust.cs 265-270 (combat.c dust_fill_slot): drowning bubbles die
         * at once out of water. */
        d->vx *= 0.1f;
        d->vy *= 0.1f;
        d->vy = -0.5f;
        if (!tg_dust_wet_coll(sim, d->px, d->py - 8.0f, 4, 4))
            d->active = 0;
    }
    if (tg_dust_is_water(type)) {
        /* Dust.cs 252-256 (combat.c dust_fill_slot). */
        d->alpha = 170;
        d->vx *= 0.5f;
        d->vy = d->vy * 0.5f + 1.0f;
    }
    if (i + 1 > sim->dust_hi)
        sim->dust_hi = i + 1;
    if (out_slot)
        *out_slot = i;
    return TG_OK;
}

/* A live slot, or NULL for the culled dummy (whose writes land in
 * Main.dust[6000], presentation). */
TG_HD static inline tg_dust_t *tg_dust_at(tg_sim_t *sim, int32_t slot)
{
    if (slot < 0 || slot >= TG_DUST_CAP)
        return NULL;
    return &sim->dust[slot];
}

/* Dust.UpdateDust Dust.cs 406-2016 for the ported types: the main and
 * second chains fall through to their default arms (gravity, drag, the
 * 0.01 fade, the noGravity damping), then the off-screen and fade kills. */
TG_HD static TG_FN int tg_dust_update(tg_sim_t *sim)
{
    int32_t i;
    int32_t hi = 0;
    if (sim->world.net_mode == 2)
        return TG_OK;
    /* Dust.cs 410-414. */
    sim->world.dust_lava_bubbles = 0;
    sim->world.snow_dust = 0;
    sim->world.dust_sand_storm_count = 0;
    for (i = 0; i < sim->dust_hi; i++) {
        tg_dust_t *d = &sim->dust[i];
        if (!d->active)
            continue;
        if (i >= sim->world.max_dust_to_draw) {
            d->active = 0;
            continue;
        }
        if (d->scale > 10.0f)
            d->active = 0;
        d->px += d->vx;
        d->py += d->vy;
        if (d->type == 32) {
            /* Dust.cs main chain, dust_update.c 419 */
            d->scale -= 0.01f;
            d->vx *= 0.96f;
            if (!d->no_gravity)
                d->vy += 0.1f;
        } else if (d->type == 14) {
            /* Main chain arm for 14/16/31/46/124/186/188/303, Dust.cs 1149:
             * drag only (31's and 303's customData / noGravity arms are not
             * 14's). */
            d->vy *= 0.98f;
            d->vx *= 0.98f;
        } else if (d->type == 6) {
            /* Main chain torch arm, Dust.cs 810-958 (dust_update.c 552):
             * customData is null, noLight and noLightEmittence false. */
            float num56 = d->scale * 1.4f;
            int rc;
            if (!d->no_gravity)
                d->vy += 0.05f;
            if (num56 > 0.6f)
                num56 = 0.6f;
            rc = tg_dust_light(sim, d->px, d->py, num56, num56 * 0.65f, num56 * 0.4f);
            if (rc != TG_OK)
                return rc;
        } else if (!d->no_gravity) {
            d->vy += 0.1f; /* main chain default, Dust.cs 1575 */
        }
        if (d->type == 5)
            d->scale -= 0.04f; /* Dust.cs 1581 */
        if (tg_dust_is_water(d->type)) {
            /* dust_update.c 554-580 (Dust.cs 1583-1620); rotation is
             * presentation. */
            if (d->vx == 0.0f) {
                if (tg_dust_solid_coll(sim, d->px, d->py, 2, 2))
                    d->scale = 0.0f;
                d->scale -= 0.01f;
            }
            if (tg_dust_wet_coll(sim, d->px, d->py, 4, 4)) {
                d->alpha += 20;
                d->scale -= 0.1f;
            }
            d->alpha += 2;
            d->scale -= 0.005f;
            if (d->alpha > 255)
                d->scale = 0.0f;
            if (d->vy > 4.0f)
                d->vy = 4.0f;
            if (d->no_gravity) {
                d->scale += 0.03f;
                d->vx *= 1.05f;
                d->vy += 0.15f;
            }
        }
        if (d->type == 34) {
            /* dust_update.c 584-605 (Dust.cs 1680-1700). */
            if (!tg_dust_wet_coll(sim, d->px, d->py - 8.0f, 4, 4)) {
                d->scale = 0.0f;
            } else {
                d->alpha = (int16_t)(d->alpha + tr_rng_next_max(&sim->main_rand, 2, 1682u));
                if (d->alpha > 255)
                    d->scale = 0.0f;
                d->vy = -0.5f;
                d->scale += 0.005f;
                d->vx += (float)tr_rng_next_range(&sim->main_rand, -10, 10, 1694u) * 0.002f;
                if ((double)d->vx < -0.25)
                    d->vx = -0.25f;
                if ((double)d->vx > 0.25)
                    d->vx = 0.25f;
            }
        }
        d->vx *= 0.99f; /* Dust.cs 1770 */
        d->scale -= 0.01f; /* fadeIn 0, Dust.cs 1812 */
        if (d->no_gravity) {
            /* second chain default, Dust.cs 1950-1955 */
            d->vx *= 0.92f;
            d->vy *= 0.92f;
            d->scale -= 0.04f;
        }
        if (d->py > sim->world.screen_position.y + (float)sim->world.screen_height)
            d->active = 0;
        if (d->scale < 0.1f)
            d->active = 0;
        if (d->active)
            hi = i + 1;
    }
    sim->dust_hi = hi;
    /* Dust.cs 2002-2014: dCount ends at 0. */
    sim->world.dust_d_count = 0.0f;
    return TG_OK;
}

#endif
