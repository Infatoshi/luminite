/* ExtraJump arms of Player.JumpMovement and ExtraJumpLoader.
 * Oracle: Player.cs:17368 JumpMovement, ExtraJumpLoader.cs:145 ProcessJumps
 * / 157 RefreshJumps / 125 UpdateHorizontalSpeeds / 209 PerformJump,
 * ExtraJumpState.cs:29 Enabled / 38 Available / 64 Start,
 * VanillaExtraJumps.cs:195 Sandstorm / 227 Blizzard / 383 Cloud,
 * Player.TML.cs:645 AnyExtraJumpUsable, Player.cs:18996 RefreshDoubleJumps.
 *
 * Isolated type-B phase player.JumpMovement. Full Player.Update still
 * returns at UpdateBiomes (Player.cs:14188). Mounted, merman, sliding
 * stool, Flipper and mount extra jumps stay fail-closed.
 * Dust.NewDust screen-culls before RNG (Dust.cs:161). Gore.NewGore runs
 * at netMode 0 (Gore.cs:1092). SoundEngine.PlaySound is a no-op on
 * dedicated server.
 *
 * Overlap: the jump-height lane (wave 42) owns Player.UpdateJumpHeight
 * and a Cloud-only JumpMovement body in jump.c. This file is the extra
 * jumps owner and ports Cloud, Blizzard, and Sandstorm.
 */

#include "terraria/player/player.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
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
        return (!p->mount.active || !tr_mount_is_cart(p->mount.type)) && p->wet;
    (void)p;
    return 1;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    return tr_ck_section_field_fast(sec, name);
}

static int ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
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
    for (n = 0; n < 10; n++) {
        /* VanillaExtraJumps.cs:394-396: NewDust(102x32, type 16, alpha 100,
         * scale 1.5), then velocity = velocity * 0.5 - player velocity. */
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, dust_x, dust_y, 102, 32, 16, (0.0f - p->velocity.x) * 0.5f,
                             p->velocity.y * 0.5f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, -(p->velocity.x * 0.1f),
                                          -(p->velocity.y * 0.3f));
        if (rc != TR_TICK_OK)
            return rc;
    }

    gx = p->position.x + (float)(p->width / 2) - 16.0f;
    gy = p->position.y + (float)num22 - 16.0f;
    gt = tr_rng_next_range(&sim->main_rand, 11, 14, 399u);
    rc = tr_npc_gore_new(sim, gx, gy, -p->velocity.x, -p->velocity.y, gt, 1.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    rc = gore_patch_cloud(sim, slot, p->velocity.x, p->velocity.y);
    if (rc != TR_TICK_OK)
        return rc;

    gx = p->position.x - 36.0f;
    gy = p->position.y + (float)num22 - 16.0f;
    gt = tr_rng_next_range(&sim->main_rand, 11, 14, 402u);
    rc = tr_npc_gore_new(sim, gx, gy, -p->velocity.x, -p->velocity.y, gt, 1.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    rc = gore_patch_cloud(sim, slot, p->velocity.x, p->velocity.y);
    if (rc != TR_TICK_OK)
        return rc;

    gx = p->position.x + (float)p->width + 4.0f;
    gy = p->position.y + (float)num22 - 16.0f;
    gt = tr_rng_next_range(&sim->main_rand, 11, 14, 405u);
    rc = tr_npc_gore_new(sim, gx, gy, -p->velocity.x, -p->velocity.y, gt, 1.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    return gore_patch_cloud(sim, slot, p->velocity.x, p->velocity.y);
}

static int mount_ring_on_started(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t dust_type)
{
    /* GoatMountJump / BasiliskMountJump / UnicornMountJump.OnStarted
     * VanillaExtraJumps.cs 45-62, 76-93, 158-175: five rings of 14 dusts.
     * dust_type < 0 is the unicorn's SelectRandom(176, 177, 179). */
    static const int32_t k_unicorn[3] = { 176, 177, 179 };
    float cx = p->position.x + (float)(p->width / 2);
    float cy = p->position.y + (float)(p->height / 2);
    float num12 = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 47u);
    int n;
    float num13;
    int rc;

    for (n = 0; n < 5; n++) {
        for (num13 = 0.0f; num13 < 14.0f; num13 += 1.0f) {
            int32_t ds = 6000;
            int32_t type = dust_type >= 0
                ? dust_type : k_unicorn[tr_rng_next_max(&sim->main_rand, 3, 164u)];
            double ang = (double)(num13 * 6.28318548f / 14.0f + num12);
            float c = (float)cos(ang);
            float sn = (float)sin(ang);
            float vx = 0.0f + (0.0f * c - 1.0f * sn);
            float vy = 0.0f + (0.0f * sn + 1.0f * c);
            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            vx *= 0.2f * (float)n;
            vy *= 0.2f * (float)n;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", cx + vx * 50.0f, cy + vy * 20.0f));
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx + 0.0f, vy + p->grav_dir * 4.0f));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale",
                                       1.0f + (float)tr_rng_next_double(&sim->main_rand, 58u) * 0.8f));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                       (float)tr_rng_next_double(&sim->main_rand, 59u) * 2.0f));
            /* shader = GetSecondaryShader(cMount): no RNG. */
        }
    }
    return TR_TICK_OK;
}

static int unicorn_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* UnicornMountJump.ShowVisuals VanillaExtraJumps.cs:177-185. */
    static const int32_t k_unicorn[3] = { 176, 177, 179 };
    int32_t ds = 6000;
    int32_t type = k_unicorn[tr_rng_next_max(&sim->main_rand, 3, 179u)];
    int rc = tr_npc_dust_new(sim, p->position.x, p->position.y, p->width, p->height, type,
                             0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f));
    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
    TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale",
                               0.5f + (float)tr_rng_next_double(&sim->main_rand, 182u) * 0.8f));
    TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn",
                               1.0f + (float)tr_rng_next_double(&sim->main_rand, 183u) * 2.0f));
    return TR_TICK_OK;
}

static int fart_on_started(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* FartInAJarJump.OnStarted VanillaExtraJumps.cs:280-304. */
    int32_t num7 = p->grav_dir == -1.0f ? 0 : p->height;
    float gx[3];
    int n;
    int rc;
    int32_t slot;

    for (n = 0; n < 10; n++) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, p->position.x - 34.0f, p->position.y + (float)num7 - 16.0f,
                             102, 32, 188, (0.0f - p->velocity.x) * 0.5f, p->velocity.y * 0.5f,
                             100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, -(p->velocity.x * 0.1f),
                                          -(p->velocity.y * 0.3f));
        if (rc != TR_TICK_OK)
            return rc;
    }
    gx[0] = p->position.x + (float)(p->width / 2) - 16.0f;
    gx[1] = p->position.x - 36.0f;
    gx[2] = p->position.x + (float)p->width + 4.0f;
    for (n = 0; n < 3; n++) {
        int32_t gt = tr_rng_next_range(&sim->main_rand, 435, 438, 296u);
        rc = tr_npc_gore_new(sim, gx[n], p->position.y + (float)num7 - 16.0f, -p->velocity.x,
                             -p->velocity.y, gt, 1.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_patch_cloud(sim, slot, p->velocity.x, p->velocity.y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static void tsunami_vector_rng(tr_tick_sim_t *sim)
{
    /* new Vector2(Next(-100, 101), Next(-100, 101)), Normalize, then
     * *= Next(81) * 0.1f: rng only, the vector is unused. */
    (void)tr_rng_next_range(&sim->main_rand, -100, 101, 344u);
    (void)tr_rng_next_range(&sim->main_rand, -100, 101, 344u);
    (void)tr_rng_next_max(&sim->main_rand, 81, 346u);
}

static int tsunami_on_started(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* TsunamiInABottleJump.OnStarted VanillaExtraJumps.cs:329-349. */
    int32_t num5 = p->grav_dir == -1.0f ? 0 : p->height;
    int k;
    int rc;

    for (k = 0; k < 30; k++) {
        int32_t ds = 6000;
        float sc;
        rc = tr_npc_dust_new(sim, p->position.x, p->position.y + (float)num5, p->width, 12, 253,
                             p->velocity.x * 0.3f, p->velocity.y * 0.3f, 100, 0, 0, 0, 0, 1.5f,
                             &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (k % 2 == 0)
            TR_TRY(tr_npc_dust_add_velocity(
                sim, ds, (float)tr_rng_next_range(&sim->main_rand, 30, 71, 336u) * 0.1f, 0.0f));
        else
            TR_TRY(tr_npc_dust_add_velocity(
                sim, ds, -((float)tr_rng_next_range(&sim->main_rand, 30, 71, 338u) * 0.1f), 0.0f));
        TR_TRY(tr_npc_dust_add_velocity(
            sim, ds, 0.0f, (float)tr_rng_next_range(&sim->main_rand, -10, 31, 340u) * 0.1f));
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
        TR_TRY(tr_npc_dust_scale_plus(
            sim, ds, (float)tr_rng_next_range(&sim->main_rand, -10, 41, 342u) * 0.01f));
        sc = tr_npc_dust_get_scale(sim, ds) * 0.7f;
        TR_TRY(tr_npc_dust_scale_velocity(sim, ds, sc, sc));
        tsunami_vector_rng(sim);
    }
    return TR_TICK_OK;
}

static int fart_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* FartInAJarJump.ShowVisuals VanillaExtraJumps.cs:306-316. */
    int32_t num7 = p->grav_dir == -1.0f ? -6 : p->height;
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, p->position.x - 4.0f, p->position.y + (float)num7,
                             p->width + 8, 4, 188, (0.0f - p->velocity.x) * 0.5f,
                             p->velocity.y * 0.5f, 100, 0, 0, 0, 0, 1.5f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f));
    TR_TRY(tr_npc_dust_add_velocity(sim, ds, -(p->velocity.x * 0.1f), -(p->velocity.y * 0.3f)));
    TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f));
    return TR_TICK_OK;
}

static int tsunami_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* TsunamiInABottleJump.ShowVisuals VanillaExtraJumps.cs:351-374. */
    int num9 = p->jump > 0 ? 2 : 1;
    int32_t num10 = p->grav_dir == -1.0f ? 6 : p->height - 6;
    int j;
    int rc;

    for (j = 0; j < num9; j++) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, p->position.x, p->position.y + (float)num10, p->width, 12, 253,
                             p->velocity.x * 0.3f, p->velocity.y * 0.3f, 100, 0, 0, 0, 0, 1.5f,
                             &ds);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_scale_plus(
            sim, ds, (float)tr_rng_next_range(&sim->main_rand, -5, 3, 361u) * 0.1f));
        if (p->jump <= 0)
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", tr_npc_dust_get_scale(sim, ds) * 0.8f));
        else
            /* FNA Vector2 / float multiplies by 1 / divider. */
            TR_TRY(tr_npc_dust_add_velocity(sim, ds, -(p->velocity.x * (1.0f / 5.0f)),
                                           -(p->velocity.y * (1.0f / 5.0f))));
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
        tsunami_vector_rng(sim);
    }
    return TR_TICK_OK;
}

static void next_vec2_circular(tr_tick_sim_t *sim, float hw, float hh,
                               uint32_t site, float *ox, float *oy)
{
    /* Utils.NextVector2Circular Utils.cs:763: NextVector2Unit (0 + 2pi *
     * NextFloat).ToRotationVector2() * (hw, hh) * NextFloat. */
    float a = 0.0f + 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, site);
    float m;
    *ox = (float)cos((double)a) * hw;
    *oy = (float)sin((double)a) * hh;
    m = (float)tr_rng_next_double(&sim->main_rand, site);
    *ox *= m;
    *oy *= m;
}

static int santank_on_started(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* SantankMountJump.OnStarted VanillaExtraJumps.cs:109-146. */
    int32_t num17 = p->height;
    int n;
    int rc;
    int32_t slot;
    float gy;

    if (p->grav_dir == -1.0f)
        num17 = 0;
    for (n = 0; n < 15; n++) {
        int32_t ds = 6000;
        /* VanillaExtraJumps.cs:111-117: NewDust(102x32, type 4, alpha 100,
         * Color(250,230,230,150), scale 1.5), then velocity = velocity *
         * 0.5 - player velocity, noGravity. */
        rc = tr_npc_dust_new(sim, p->position.x - 34.0f,
                             p->position.y + (float)num17 - 16.0f, 102, 32, 4,
                             (0.0f - p->velocity.x) * 0.5f, p->velocity.y * 0.5f,
                             100, 250, 230, 230, 150, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, -(p->velocity.x * 0.1f),
                                          -(p->velocity.y * 0.3f));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        ds = 6000;
        /* VanillaExtraJumps.cs:118-122: NewDust(102x32, type 6, alpha 20,
         * default color, scale 1.5), velocity.Y -= 1, fadeIn every other
         * iteration. */
        rc = tr_npc_dust_new(sim, p->position.x - 34.0f,
                             p->position.y + (float)num17 - 16.0f, 102, 32, 6,
                             (0.0f - p->velocity.x) * 0.5f, p->velocity.y * 0.5f,
                             20, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        if (n % 2 == 0) {
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                     (float)tr_rng_next_double(&sim->main_rand, 570u) * 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* VanillaExtraJumps.cs:125-145: three gores at Bottom.Y - 22
     * (Center.X - 16 / position.X - 36 / Right.X + 4), type
     * Main.rand.Next(61, 63), velocity *= 0.1 - player velocity, then
     * += NextVector2Circular(1, 1) * 0.5. */
    gy = p->position.y + (float)p->height - 22.0f;
    for (n = 0; n < 3; n++) {
        float gx[3];
        float cx;
        float cy;
        float vx;
        float vy;
        int32_t gt;
        gx[0] = p->position.x + (float)(p->width / 2) - 16.0f;
        gx[1] = p->position.x - 36.0f;
        gx[2] = p->position.x + (float)p->width + 4.0f;
        gt = tr_rng_next_range(&sim->main_rand, 61, 63, 571u);
        rc = tr_npc_gore_new(sim, gx[n], gy, -p->velocity.x, -p->velocity.y, gt,
                             1.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_patch_cloud(sim, slot, p->velocity.x, p->velocity.y);
        if (rc != TR_TICK_OK)
            return rc;
        next_vec2_circular(sim, 1.0f, 1.0f, 572u, &cx, &cy);
        cx *= 0.5f;
        cy *= 0.5f;
        rc = tr_npc_gore_get_vec2(sim, slot, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_gore_set_vec2(sim, slot, "velocity", vx + cx, vy + cy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int extra_on_started(tr_tick_sim_t *sim, tr_tick_player_t *p, int idx)
{
    /* ExtraJump.OnStarted ExtraJump.cs:118. Blizzard and Sandstorm are
     * empty. Cloud writes dust/gore. PlayerLoader.OnExtraJumpStarted is
     * empty without mods. SoundEngine.PlaySound is a no-op on dedServ. */
    if (idx == TR_EXTRA_JUMP_CLOUD)
        return cloud_on_started(sim, p);
    if (idx == TR_EXTRA_JUMP_SANTANK)
        return santank_on_started(sim, p);
    if (idx == TR_EXTRA_JUMP_FART)
        return fart_on_started(sim, p);
    if (idx == TR_EXTRA_JUMP_TSUNAMI)
        return tsunami_on_started(sim, p);
    if (idx == TR_EXTRA_JUMP_BLIZZARD || idx == TR_EXTRA_JUMP_SANDSTORM)
        return TR_TICK_OK;
    if (idx == TR_EXTRA_JUMP_GOAT)
        return mount_ring_on_started(sim, p, 6);
    if (idx == TR_EXTRA_JUMP_BASILISK)
        return mount_ring_on_started(sim, p, 31);
    if (idx == TR_EXTRA_JUMP_UNICORN)
        return mount_ring_on_started(sim, p, -1);
    if (idx == TR_EXTRA_JUMP_FLIPPER) {
        /* FlipperJump.OnStarted VanillaExtraJumps.cs 27-38. */
        if (p->swim_time == 0)
            p->swim_time = 30;
        if (p->sliding)
            p->velocity.x = (float)(3 * -p->slide_dir);
        p->extra_jumps[TR_EXTRA_JUMP_FLIPPER].available = 1;
        return TR_TICK_OK;
    }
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
    if (idx == TR_EXTRA_JUMP_FART)
        return 2.0f;
    if (idx == TR_EXTRA_JUMP_TSUNAMI)
        return 1.25f;
    if (idx == TR_EXTRA_JUMP_FLIPPER)
        return 1.0f;
    if (idx == TR_EXTRA_JUMP_GOAT || idx == TR_EXTRA_JUMP_SANTANK || idx == TR_EXTRA_JUMP_UNICORN)
        return 2.0f;
    if (idx == TR_EXTRA_JUMP_BASILISK)
        return 0.75f;
    return 0.0f;
}

int tr_player_process_extra_jumps(tr_tick_sim_t *sim, tr_tick_player_t *p)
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
            && i != TR_EXTRA_JUMP_SANDSTORM && i != TR_EXTRA_JUMP_FART
            && i != TR_EXTRA_JUMP_TSUNAMI && i != TR_EXTRA_JUMP_FLIPPER
            && i != TR_EXTRA_JUMP_GOAT && i != TR_EXTRA_JUMP_BASILISK
            && i != TR_EXTRA_JUMP_SANTANK && i != TR_EXTRA_JUMP_UNICORN) {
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
        if (i == TR_EXTRA_JUMP_CLOUD || i == TR_EXTRA_JUMP_FLIPPER) {
            /* CloudInABottleJump and FlipperJump keep the empty
             * UpdateHorizontalSpeeds (VanillaExtraJumps.cs 18-39). */
            continue;
        }
        if (i == TR_EXTRA_JUMP_GOAT || i == TR_EXTRA_JUMP_BASILISK
            || i == TR_EXTRA_JUMP_SANTANK || i == TR_EXTRA_JUMP_UNICORN) {
            /* Mount jumps VanillaExtraJumps.cs 64-68, 95-99, 146-150, 187-191. */
            p->run_acceleration *= 3.0f;
            p->max_run_speed *= 1.5f;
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
        if (i == TR_EXTRA_JUMP_FART) {
            /* VanillaExtraJumps.cs:318. */
            p->run_acceleration *= 3.0f;
            p->max_run_speed *= 1.75f;
            continue;
        }
        if (i == TR_EXTRA_JUMP_TSUNAMI) {
            /* VanillaExtraJumps.cs:376. */
            p->run_acceleration *= 1.5f;
            p->max_run_speed *= 1.25f;
            continue;
        }
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ExtraJump.UpdateHorizontalSpeeds type %d ExtraJumpLoader.cs:130",
                                i);
    }
    return TR_TICK_OK;
}


static int gore_set_vel_alpha(tr_tick_sim_t *sim, int32_t slot, float vx, float vy, int32_t alpha)
{
    tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    tr_ck_value_t *obj;
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.gore missing");
    if (slot < 0 || slot >= f->value.n)
        return TR_TICK_OK; /* slot 600: Main.gore[600] is the spare entry */
    obj = &f->value.u.seq.items[slot];
    ck_set_vec2(obj, "velocity", vx, vy);
    ck_set_i32(obj, "alpha", alpha);
    return TR_TICK_OK;
}

static int sandstorm_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* SandstormInABottleJump.ShowVisuals VanillaExtraJumps.cs:199-217. */
    int32_t num3 = p->grav_dir == -1.0f ? -6 : p->height;
    float num4 = ((float)p->jump / 75.0f + 1.0f) / 2.0f;
    int i;
    int rc;
    for (i = 0; i < 3; i++) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, p->position.x, p->position.y + (float)(num3 / 2), p->width, 32,
                             124, p->velocity.x * 0.3f, p->velocity.y * 0.3f, 150, 0, 0, 0, 0,
                             1.0f * num4, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f * num4, 0.5f * num4);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f * num4);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->sand_storm_logic_enabled = 1; /* sandStorm = true */
    if (p->misc_counter % 3 == 0) {
        int32_t gt = tr_rng_next_range(&sim->main_rand, 220, 223, 214u);
        int32_t slot = 600;
        rc = tr_npc_gore_new(sim, p->position.x + (float)(p->width / 2) - 18.0f,
                             p->position.y + (float)(num3 / 2), 0.0f - p->velocity.x,
                             0.0f - p->velocity.y, gt, num4, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_set_vel_alpha(sim, slot, p->velocity.x * 0.3f * num4,
                                  p->velocity.y * 0.3f * num4, 100);
    }
    return TR_TICK_OK;
}

static int blizzard_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* BlizzardInABottleJump.ShowVisuals VanillaExtraJumps.cs:231-266. */
    int32_t num12 = p->grav_dir == -1.0f ? 6 : p->height - 6;
    float bx = p->position.x;
    float by = p->position.y + (float)num12;
    int k;
    int rc;
    for (k = 0; k < 8; k++) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, bx, by, p->width, 12, 76, p->velocity.x * 0.3f,
                             p->velocity.y * 0.3f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (k < 2) {
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
            if (rc == TR_TICK_OK && k == 0)
                rc = tr_npc_dust_add_velocity(sim, ds, p->velocity.x * 0.03f, p->velocity.y * 0.03f);
            if (rc == TR_TICK_OK && k == 1)
                rc = tr_npc_dust_add_velocity(sim, ds, -(p->velocity.x * 0.03f), -(p->velocity.y * 0.03f));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(p->velocity.x * 0.1f), -(p->velocity.y * 0.1f));
        } else {
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.6f, 0.6f);
            if (rc == TR_TICK_OK && k < 5)
                rc = tr_npc_dust_add_velocity(sim, ds, p->velocity.x * 0.8f, p->velocity.y * 0.8f);
            if (rc == TR_TICK_OK && k >= 5)
                rc = tr_npc_dust_add_velocity(sim, ds, -(p->velocity.x * 0.8f), -(p->velocity.y * 0.8f));
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int cloud_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* CloudInABottleJump.ShowVisuals VanillaExtraJumps.cs:411-419. */
    int32_t num = p->grav_dir == -1.0f ? -6 : p->height;
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, p->position.x - 4.0f, p->position.y + (float)num, p->width + 8, 4,
                             16, (0.0f - p->velocity.x) * 0.5f, p->velocity.y * 0.5f, 100, 0, 0,
                             0, 0, 1.5f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_add_velocity(sim, ds, -(p->velocity.x * 0.1f), -(p->velocity.y * 0.3f));
    return rc;
}

int tr_player_extra_jump_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* ExtraJumpLoader.JumpVisuals ExtraJumpLoader.cs:134: every active jump
     * whose CanShowVisuals holds (ExtraJump.cs:80). */
    int i;
    int rc;
    int show = (p->grav_dir == 1.0f && p->velocity.y < 0.0f)
        || (p->grav_dir == -1.0f && p->velocity.y > 0.0f);
    for (i = 0; i < extra_jump_n(p); i++) {
        if (!extra_active(&p->extra_jumps[i]) || !show)
            continue;
        switch (i) {
        case TR_EXTRA_JUMP_SANDSTORM: rc = sandstorm_visuals(sim, p); break;
        case TR_EXTRA_JUMP_BLIZZARD: rc = blizzard_visuals(sim, p); break;
        case TR_EXTRA_JUMP_CLOUD: rc = cloud_visuals(sim, p); break;
        case TR_EXTRA_JUMP_FART: rc = fart_visuals(sim, p); break;
        case TR_EXTRA_JUMP_TSUNAMI: rc = tsunami_visuals(sim, p); break;
        case TR_EXTRA_JUMP_FLIPPER: rc = TR_TICK_OK; break; /* no ShowVisuals */
        case TR_EXTRA_JUMP_GOAT:
        case TR_EXTRA_JUMP_BASILISK:
        case TR_EXTRA_JUMP_SANTANK: rc = TR_TICK_OK; break; /* no ShowVisuals */
        case TR_EXTRA_JUMP_UNICORN: rc = unicorn_visuals(sim, p); break;
        default:
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ExtraJump %d ShowVisuals VanillaExtraJumps.cs", i);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
