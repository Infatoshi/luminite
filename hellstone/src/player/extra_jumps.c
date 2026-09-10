/* ExtraJump arms of Player.JumpMovement and ExtraJumpLoader.
 * Oracle: Player.cs:17368 JumpMovement, ExtraJumpLoader.cs:145 ProcessJumps
 * / 157 RefreshJumps / 125 UpdateHorizontalSpeeds / 209 PerformJump,
 * ExtraJumpState.cs:29 Enabled / 38 Available / 64 Start,
 * VanillaExtraJumps.cs:195 Sandstorm / 227 Blizzard / 383 Cloud,
 * Player.TML.cs:645 AnyExtraJumpUsable, Player.cs:18996 RefreshDoubleJumps.
 *
 * Isolated type-B phase player.JumpMovement. Full Player.Update still
 * returns at UpdateBiomes (Player.cs:14188). Mounted, merman, sliding
 * stool, Flipper, Fart, Tsunami, and mount extra jumps stay fail-closed.
 * Dust.NewDust screen-culls before RNG (Dust.cs:161). Gore.NewGore runs
 * at netMode 0 (Gore.cs:1092). SoundEngine.PlaySound is a no-op on
 * dedicated server.
 *
 * Overlap: the jump-height lane (wave 42) owns Player.UpdateJumpHeight
 * and a Cloud-only JumpMovement body in jump.c. This file is the extra
 * jumps owner and ports Cloud, Blizzard, and Sandstorm.
 */

#include "terraria/player/player.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

enum {
    TR_EXTRA_JUMP_FLIPPER = 0,
    TR_EXTRA_JUMP_BASILISK = 1,
    TR_EXTRA_JUMP_GOAT = 2,
    TR_EXTRA_JUMP_SANTANK = 3,
    TR_EXTRA_JUMP_UNICORN = 4,
    TR_EXTRA_JUMP_SANDSTORM = 5,
    TR_EXTRA_JUMP_BLIZZARD = 6,
    TR_EXTRA_JUMP_FART = 7,
    TR_EXTRA_JUMP_TSUNAMI = 8,
    TR_EXTRA_JUMP_CLOUD = 9
};

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

static int extra_jump_n(const tr_tick_player_t *p)
{
    return (int)(sizeof(p->extra_jumps) / sizeof(p->extra_jumps[0]));
}

static int extra_enabled(const tr_tick_extra_jump_state_t *st)
{
    /* ExtraJumpState.Enabled ExtraJumpState.cs:29. */
    return st->enabled && !st->disabled;
}

static int extra_available(const tr_tick_extra_jump_state_t *st)
{
    /* ExtraJumpState.Available ExtraJumpState.cs:38. */
    return extra_enabled(st) && st->available;
}

static int extra_active(const tr_tick_extra_jump_state_t *st)
{
    /* ExtraJumpState.Active ExtraJumpState.cs:48. */
    return extra_enabled(st) && st->active;
}

static int extra_can_start(const tr_tick_player_t *p, int idx)
{
    /* ExtraJump.CanStart ExtraJump.cs:107. FlipperJump.CanStart
     * VanillaExtraJumps.cs:22. */
    if (idx == TR_EXTRA_JUMP_FLIPPER)
        return p->wet;
    (void)p;
    return 1;
}

static int any_extra_jump_usable(const tr_tick_player_t *p)
{
    int i;
    int n;

    /* Player.AnyExtraJumpUsable Player.TML.cs:645. */
    if (p->block_extra_jumps)
        return 0;
    n = extra_jump_n(p);
    for (i = 0; i < n; i++) {
        if (extra_available(&p->extra_jumps[i]) && extra_can_start(p, i))
            return 1;
    }
    return 0;
}

static void refresh_extra_jumps(tr_tick_player_t *p)
{
    int i;
    int n;

    /* ExtraJumpLoader.RefreshJumps ExtraJumpLoader.cs:157.
     * Vanilla OnRefreshed is empty. PlayerLoader.OnExtraJumpRefreshed is
     * empty without mods. */
    n = extra_jump_n(p);
    for (i = 0; i < n; i++) {
        if (extra_enabled(&p->extra_jumps[i]))
            p->extra_jumps[i].available = 1;
    }
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, float x, float y)
{
    /* Dust.NewDust Dust.cs:161-165. Screen cull before any NewDust RNG. */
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
    return rect_intersects(tr_f32_to_i32(x), tr_f32_to_i32(y), 10, 10,
                           rx, ry, rw, rh);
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

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int ck_set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || (f->kind != TR_CK_KIND_U8 && f->kind != TR_CK_KIND_I8))
        return -1;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else
        f->i8v = (int8_t)v;
    return 0;
}

static int ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs:165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_slot)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;

    /* Gore.NewGore Gore.cs:1092-1151. netMode 2 returns 600 before RNG;
     * identity netMode is 0. ChildSafety.Disabled is true. */
    if (out_slot)
        *out_slot = 600;
    if (type <= 0)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Gore.cs:1092");
    arr = &f->value;
    num = 600;
    for (i = 0; i < arr->n && i < 600; i++) {
        tr_ck_value_t *active;
        obj = &arr->u.seq.items[i];
        active = ck_obj_field(obj, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (out_slot)
        *out_slot = num;
    /* Gore.cs:1118. Full pool returns 600 before any RNG or field writes. */
    if (num == 600)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        ck_set_u8(frame, "ColumnCount", 1);
        ck_set_u8(frame, "RowCount", 1);
        ck_set_u8(frame, "_currentColumn", 0);
        ck_set_u8(frame, "_currentRow", 0);
    }
    ck_set_u8(obj, "frameCounter", 0);
    ck_set_bool(obj, "behindTiles", 0);
    ck_set_f32(obj, "light", 0.0f);
    ck_set_vec2(obj, "position", x, y);
    dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    vy -= (float)dy * 0.1f;
    vx += (float)dx * 0.1f;
    ck_set_vec2(obj, "velocity", vx, vy);
    ck_set_i32(obj, "type", type);
    ck_set_bool(obj, "active", 1);
    ck_set_i32(obj, "alpha", 0);
    ck_set_f32(obj, "rotation", 0.0f);
    ck_set_f32(obj, "scale", scale);
    /* Gore.cs:1141. Types 11-13 are not sticky. */
    if (type == 11 || type == 12 || type == 13 || type == 16 || type == 17
        || type == 61 || type == 62 || type == 63)
        ck_set_bool(obj, "sticky", 0);
    return TR_TICK_OK;
}

static int gore_patch_cloud(tr_tick_sim_t *sim, int32_t slot,
                            float vx, float vy)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;

    /* VanillaExtraJumps.cs:400-401 / 403-404 / 406-407. */
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing VanillaExtraJumps.cs:400");
    if (slot < 0 || slot >= f->value.n)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[slot];
    vel = ck_obj_field(obj, "velocity");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore[%d].velocity VanillaExtraJumps.cs:400",
                                (int)slot);
    vel->u.vec2.x = vel->u.vec2.x * 0.1f - vx * 0.1f;
    vel->u.vec2.y = vel->u.vec2.y * 0.1f - vy * 0.05f;
    return TR_TICK_OK;
}

static int cloud_on_started(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t num22;
    int n;
    int rc;
    tr_ck_value_t *dust;
    tr_ck_value_t *vel;
    float dust_x;
    float dust_y;
    int32_t gt;
    int32_t slot;
    float gx;
    float gy;

    /* CloudInABottleJump.OnStarted VanillaExtraJumps.cs:387. */
    num22 = p->height;
    if (p->grav_dir == -1.0f)
        num22 = 0;
    dust_x = p->position.x - 34.0f;
    dust_y = p->position.y + (float)num22 - 16.0f;
    if (dust_on_screen(sim, dust_x, dust_y)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Cloud OnStarted Dust.NewDust on-screen VanillaExtraJumps.cs:394");
    }
    rc = dust_dummy_slot(sim, &dust);
    if (rc != TR_TICK_OK)
        return rc;
    for (n = 0; n < 10; n++) {
        /* Culled NewDust returns 6000; caller still writes dummy velocity.
         * VanillaExtraJumps.cs:394-396. Dummy velocity compounds. */
        if (!dust)
            continue;
        vel = ck_obj_field(dust, "velocity");
        if (!vel || vel->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity VanillaExtraJumps.cs:395");
        vel->u.vec2.x = vel->u.vec2.x * 0.5f - p->velocity.x * 0.1f;
        vel->u.vec2.y = vel->u.vec2.y * 0.5f - p->velocity.y * 0.3f;
    }

    gx = p->position.x + (float)(p->width / 2) - 16.0f;
    gy = p->position.y + (float)num22 - 16.0f;
    gt = tr_rng_next_range(&sim->main_rand, 11, 14, 399u);
    rc = gore_new(sim, gx, gy, -p->velocity.x, -p->velocity.y, gt, 1.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    rc = gore_patch_cloud(sim, slot, p->velocity.x, p->velocity.y);
    if (rc != TR_TICK_OK)
        return rc;

    gx = p->position.x - 36.0f;
    gy = p->position.y + (float)num22 - 16.0f;
    gt = tr_rng_next_range(&sim->main_rand, 11, 14, 402u);
    rc = gore_new(sim, gx, gy, -p->velocity.x, -p->velocity.y, gt, 1.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    rc = gore_patch_cloud(sim, slot, p->velocity.x, p->velocity.y);
    if (rc != TR_TICK_OK)
        return rc;

    gx = p->position.x + (float)p->width + 4.0f;
    gy = p->position.y + (float)num22 - 16.0f;
    gt = tr_rng_next_range(&sim->main_rand, 11, 14, 405u);
    rc = gore_new(sim, gx, gy, -p->velocity.x, -p->velocity.y, gt, 1.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    return gore_patch_cloud(sim, slot, p->velocity.x, p->velocity.y);
}

static int extra_on_started(tr_tick_sim_t *sim, tr_tick_player_t *p, int idx)
{
    /* ExtraJump.OnStarted ExtraJump.cs:118. Blizzard and Sandstorm are
     * empty. Cloud writes dust/gore. PlayerLoader.OnExtraJumpStarted is
     * empty without mods. SoundEngine.PlaySound is a no-op on dedServ. */
    if (idx == TR_EXTRA_JUMP_CLOUD)
        return cloud_on_started(sim, p);
    if (idx == TR_EXTRA_JUMP_BLIZZARD || idx == TR_EXTRA_JUMP_SANDSTORM)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED ExtraJump.OnStarted type %d ExtraJump.cs:118",
                            idx);
}

static float extra_duration(int idx)
{
    /* VanillaExtraJumps GetDurationMultiplier. */
    if (idx == TR_EXTRA_JUMP_CLOUD)
        return 0.75f;
    if (idx == TR_EXTRA_JUMP_BLIZZARD)
        return 1.5f;
    if (idx == TR_EXTRA_JUMP_SANDSTORM)
        return 3.0f;
    return 0.0f;
}

static int process_jumps(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int i;
    int n;
    float duration;

    /* ExtraJumpLoader.ProcessJumps ExtraJumpLoader.cs:145. */
    n = extra_jump_n(p);
    for (i = 0; i < n; i++) {
        if (!extra_available(&p->extra_jumps[i]) || !extra_can_start(p, i))
            continue;
        if (i != TR_EXTRA_JUMP_CLOUD && i != TR_EXTRA_JUMP_BLIZZARD
            && i != TR_EXTRA_JUMP_SANDSTORM) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ExtraJumpLoader.ProcessJumps type %d ExtraJumpLoader.cs:149",
                                    i);
        }
        /* ExtraJumpState.Start ExtraJumpState.cs:64. */
        p->extra_jumps[i].available = 0;
        p->extra_jumps[i].active = 1;
        /* ExtraJumpLoader.PerformJump ExtraJumpLoader.cs:209. */
        duration = extra_duration(i);
        p->velocity.y = (0.0f - sim->world.player_jump_speed) * p->grav_dir;
        p->jump = (int32_t)((float)sim->world.player_jump_height * duration);
        return extra_on_started(sim, p, i);
    }
    return TR_TICK_OK;
}

int tr_player_extra_jump_horizontal_speeds(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int i;
    int n;

    /* ExtraJumpLoader.UpdateHorizontalSpeeds ExtraJumpLoader.cs:125. */
    if (!sim || !p)
        return TR_TICK_ERR_ARG;
    n = extra_jump_n(p);
    for (i = 0; i < n; i++) {
        if (!extra_active(&p->extra_jumps[i]))
            continue;
        if (i == TR_EXTRA_JUMP_CLOUD) {
            /* CloudInABottleJump.UpdateHorizontalSpeeds is empty. */
            continue;
        }
        if (i == TR_EXTRA_JUMP_BLIZZARD) {
            /* VanillaExtraJumps.cs:271. */
            p->run_acceleration *= 3.0f;
            p->max_run_speed *= 1.5f;
            continue;
        }
        if (i == TR_EXTRA_JUMP_SANDSTORM) {
            /* VanillaExtraJumps.cs:222. */
            p->run_acceleration *= 1.5f;
            p->max_run_speed *= 2.0f;
            continue;
        }
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ExtraJump.UpdateHorizontalSpeeds type %d ExtraJumpLoader.cs:130",
                                i);
    }
    return TR_TICK_OK;
}

int tr_player_jump_movement(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int flag;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    /* Player.JumpMovement Player.cs:17368. */
    if (p->mount.active) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED mount.Active JumpMovement Player.cs:17370");
    }

    if (p->control_jump) {
        if (p->sliding)
            p->auto_jump = 0;

        flag = 0;
        /* wetSlime slime-mount branch skipped: mount.Active is false. */

        if (p->jump > 0) {
            if (p->velocity.y == 0.0f) {
                p->jump = 0;
            } else {
                p->velocity.y = (0.0f - sim->world.player_jump_speed) * p->grav_dir;
                if (p->merman) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED merman JumpMovement Player.cs:17456");
                }
                p->jump--;
            }
        } else if ((p->sliding || p->velocity.y == 0.0f || flag
                    || any_extra_jump_usable(p))
                   && (p->release_jump
                       || (p->auto_jump && (p->velocity.y == 0.0f || p->sliding)))) {
            if (p->sliding || p->velocity.y == 0.0f)
                p->just_jumped = 1;

            p->can_rocket = 0;
            p->rocket_release = 0;
            if (p->velocity.y == 0.0f || p->sliding
                || (p->auto_jump && p->just_jumped))
                refresh_extra_jumps(p);

            if (p->velocity.y == 0.0f || p->sliding || flag) {
                p->velocity.y = (0.0f - sim->world.player_jump_speed) * p->grav_dir;
                p->jump = sim->world.player_jump_height;
                if (p->portable_stool_info.is_in_use) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED portableStoolInfo.IsInUse JumpMovement Player.cs:17543");
                }
                if (p->sliding)
                    p->velocity.x = (float)(3 * -p->slide_dir);
            } else if (!flag && !p->block_extra_jumps) {
                rc = process_jumps(sim, p);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        p->release_jump = 0;
    } else {
        p->jump = 0;
        p->release_jump = 1;
        p->rocket_release = 1;
    }
    return TR_TICK_OK;
}

int tr_tick_player_jump_movement(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_jump_movement(sim, slot);
}
