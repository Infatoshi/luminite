/* Player.UpdateTeleportVisuals. Called every Player.Update tick while
 * teleportTime > 0 after Player.Teleport (style 0 teleporter / default,
 * style 1 Rod of Discord, style 2/3 potion arms). Oracle: Player.cs 13869.
 *
 * Dedicated-server netMode 0. Dust.NewDust screen-culls before any of its
 * own RNG (Dust.cs 144-165); the Next(100) at each style arm still runs.
 * Culled NewDust returns 6000 and the caller still writes Main.dust[6000].
 * SoundEngine is skipped under dedServ. Styles 4 and 9 stay fail-closed.
 */

#include "terraria/player/player.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <string.h>

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;

    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static int dust_on_screen(const tr_tick_sim_t *sim, int32_t px, int32_t py)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any NewDust RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    return rect_intersects(px, py, 10, 10, rx, ry, rw, rh);
}

static int dust_dummy_style01(tr_tick_sim_t *sim, float scale)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int32_t i;

    /* Culled Dust.NewDust returns 6000; callers still write scale,
     * noGravity, and velocity *= 1.1. Player.cs 13876-13879 / 13884-13887. */
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for culled NewDust Dust.cs:165");
    slot = &arr->u.seq.items[6000];
    if (slot->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");
    v->u.f32 = scale;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x *= 1.1f;
    v->u.vec2.y *= 1.1f;
    return TR_TICK_OK;
}

static int dust_new_dust_style01(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                 float scale)
{
    int32_t px;
    int32_t py;

    /* Dust.NewDust Dust.cs 144-165. gameMenu / gamePaused / WorldGen.gen /
     * netMode 2 return 6000 before RNG. Off-screen also returns 6000. */
    if (sim->world.game_menu || sim->world.game_paused
        || sim->world.world_gen_gen || sim->world.net_mode == 2)
        return dust_dummy_style01(sim, scale);
    px = tr_f32_to_i32(p->position.x);
    py = tr_f32_to_i32(p->position.y);
    if (dust_on_screen(sim, px, py))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Dust.NewDust on-screen Dust.cs:168");
    return dust_dummy_style01(sim, scale);
}

int tr_player_update_teleport_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int rc;
    int32_t roll;

    /* Player.UpdateTeleportVisuals Player.cs:13869. */
    if (!(p->teleport_time > 0.0f))
        return TR_TICK_OK;

    if (p->teleport_style == 0) {
        /* Player.cs:13875. Next(100) always; Dust only when the roll hits. */
        roll = tr_rng_next_max(&sim->main_rand, 100, 13875u);
        if ((float)roll <= 100.0f * p->teleport_time * 2.0f) {
            rc = dust_new_dust_style01(sim, p, p->teleport_time * 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (p->teleport_style == 1) {
        /* Player.cs:13883. */
        roll = tr_rng_next_max(&sim->main_rand, 100, 13883u);
        if ((float)roll <= 100.0f * p->teleport_time) {
            rc = dust_new_dust_style01(sim, p, p->teleport_time * 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (p->teleport_style == 2) {
        /* Player.cs:13891. */
        p->teleport_time = 0.005f;
    } else if (p->teleport_style == 3) {
        /* Player.cs:13894. */
        p->teleport_time = 0.005f;
    } else if (p->teleport_style == 4) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateTeleportVisuals teleportStyle 4 Player.cs:13896");
    } else if (p->teleport_style == 9) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateTeleportVisuals teleportStyle 9 Player.cs:13907");
    }

    p->teleport_time -= 0.005f;
    return TR_TICK_OK;
}
