/* Player wing flight block inside Player.Update.
 * Oracle: Player.cs:18387 WingMovement, 23880 WingAirLogicTweaks,
 * 24019 WingFrame, 24719 WingAirVisuals, 22090-22347 / 22772-22789
 * Update bookkeeping. Stats: WingStatsInitializer.cs:11.
 *
 * Isolated type-B phases player.Wings (Update-inline block) and
 * player.WingMovement (the method). Full Player.Update still returns at
 * UpdateBiomes (Player.cs:14188); this block is not reached from phase
 * player. Dust.NewDust screen-culls / netMode 2 before RNG (Dust.cs:158).
 * SoundEngine.PlaySound returns before work under Main.dedServ
 * (SoundEngine.cs:87). ItemLoader wing hooks are no-ops without mods.
 */

#include "terraria/light.h"
#include "terraria/player/player.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

typedef struct {
    int32_t fly_time;
    float acc_run_speed_override;
    float acc_run_acceleration_mult;
    uint8_t has_down_hover;
    float down_hover_speed_override;
    float down_hover_acceleration_mult;
} tr_wing_stats_t;

enum { TR_WING_STATS_COUNT = 47 };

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

static int trying_to_hover_up(const tr_tick_player_t *p)
{
    /* Player.TryingToHoverUp Player.cs:2740. */
    return p->control_up || p->try_keeping_hovering_up;
}

static int trying_to_hover_down(const tr_tick_player_t *p)
{
    /* Player.TryingToHoverDown Player.cs:2749. */
    return p->control_down || p->try_keeping_hovering_down;
}

static void wing_stats_zero(tr_wing_stats_t *s)
{
    memset(s, 0, sizeof(*s));
}

static void wing_stats_basic(tr_wing_stats_t *s, int32_t fly, float speed)
{
    /* WingStats ctor defaults: accel 1, no hover, hoverSpeed -1, hoverAccel 1.
     * WingStats.cs:45. */
    s->fly_time = fly;
    s->acc_run_speed_override = speed;
    s->acc_run_acceleration_mult = 1.0f;
    s->has_down_hover = 0;
    s->down_hover_speed_override = -1.0f;
    s->down_hover_acceleration_mult = 1.0f;
}

static void get_wing_stats(int32_t wing_id, tr_wing_stats_t *s)
{
    /* Player.GetWingStats Player.cs:11869. ArmorIDs.Wing.Sets.Stats from
     * WingStatsInitializer.Load WingStatsInitializer.cs:11-61. Unassigned
     * slots are default(WingStats) = zeros. */
    wing_stats_zero(s);
    if (wing_id <= 0 || wing_id >= TR_WING_STATS_COUNT)
        return;
    switch (wing_id) {
    case 46:
        wing_stats_basic(s, 25, 3.0f);
        return;
    case 1:
    case 2:
        wing_stats_basic(s, 100, 6.25f);
        return;
    case 25:
    case 7:
    case 6:
    case 10:
        wing_stats_basic(s, 130, 6.75f);
        return;
    case 4:
        wing_stats_basic(s, 150, 6.5f);
        return;
    case 15:
    case 5:
    case 14:
    case 9:
    case 13:
        wing_stats_basic(s, 160, 7.5f);
        return;
    case 11:
    case 8:
    case 27:
    case 24:
        wing_stats_basic(s, 170, 7.5f);
        return;
    case 22:
        s->fly_time = 170;
        s->acc_run_speed_override = 6.5f;
        s->acc_run_acceleration_mult = 1.0f;
        s->has_down_hover = 1;
        s->down_hover_speed_override = 10.0f;
        s->down_hover_acceleration_mult = 10.0f;
        return;
    case 21:
    case 20:
    case 12:
    case 23:
        wing_stats_basic(s, 180, 7.5f);
        return;
    case 26:
        s->fly_time = 180;
        s->acc_run_speed_override = 8.0f;
        s->acc_run_acceleration_mult = 2.0f;
        s->has_down_hover = 0;
        s->down_hover_speed_override = -1.0f;
        s->down_hover_acceleration_mult = 1.0f;
        return;
    case 45:
        s->fly_time = 180;
        s->acc_run_speed_override = 8.0f;
        s->acc_run_acceleration_mult = 4.5f;
        s->has_down_hover = 1;
        s->down_hover_speed_override = 16.0f;
        s->down_hover_acceleration_mult = 16.0f;
        return;
    case 37:
        s->fly_time = 150;
        s->acc_run_speed_override = 7.0f;
        s->acc_run_acceleration_mult = 2.5f;
        s->has_down_hover = 1;
        s->down_hover_speed_override = 12.0f;
        s->down_hover_acceleration_mult = 12.0f;
        return;
    case 44:
        s->fly_time = 150;
        s->acc_run_speed_override = 8.0f;
        s->acc_run_acceleration_mult = 2.0f;
        s->has_down_hover = 0;
        s->down_hover_speed_override = -1.0f;
        s->down_hover_acceleration_mult = 1.0f;
        return;
    case 29:
    case 32:
        s->fly_time = 180;
        s->acc_run_speed_override = 9.0f;
        s->acc_run_acceleration_mult = 2.5f;
        s->has_down_hover = 0;
        s->down_hover_speed_override = -1.0f;
        s->down_hover_acceleration_mult = 1.0f;
        return;
    case 30:
    case 31:
        s->fly_time = 180;
        s->acc_run_speed_override = 6.5f;
        s->acc_run_acceleration_mult = 1.5f;
        s->has_down_hover = 1;
        s->down_hover_speed_override = 12.0f;
        s->down_hover_acceleration_mult = 12.0f;
        return;
    case 3:
    case 16:
    case 17:
    case 18:
    case 19:
    case 28:
    case 33:
    case 34:
    case 35:
    case 36:
    case 38:
    case 39:
    case 40:
    case 41:
    case 42:
    case 43:
        wing_stats_basic(s, 150, 7.0f);
        return;
    default:
        return;
    }
}

static void wing_air_logic_tweaks(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_wing_stats_t st;
    int flag;

    /* Player.WingAirLogicTweaks Player.cs:23880. */
    if (p->wings_logic < 1)
        return;
    get_wing_stats(p->wings_logic, &st);
    flag = trying_to_hover_down(p) && p->control_jump && p->wing_time > 0.0f;
    if (st.has_down_hover && flag) {
        if (st.down_hover_speed_override != -1.0f)
            p->acc_run_speed = st.down_hover_speed_override;
        p->run_acceleration *= st.down_hover_acceleration_mult;
    } else {
        if (st.acc_run_speed_override != -1.0f
            && st.acc_run_speed_override > p->acc_run_speed)
            p->acc_run_speed = st.acc_run_speed_override;
        p->run_acceleration *= st.acc_run_acceleration_mult;
    }
    if (p->wings_logic == 45 && (float)p->time_since_last_dash_started >= 60.0f)
        p->run_slowdown *= 6.0f;
    /* ItemLoader.HorizontalWingSpeeds: vanilla EquipTexture is null. */
    (void)sim;
}

static int wing_movement(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    float num;
    float num2;
    float num3;
    float num4;
    float num5;
    float jump_speed;

    /* Player.WingMovement Player.cs:18387. */
    jump_speed = sim->world.player_jump_speed;
    if (p->wings_logic == 4 && trying_to_hover_up(p)) {
        p->velocity.y -= 0.2f * p->grav_dir;
        if (p->grav_dir == 1.0f) {
            if (p->velocity.y > 0.0f)
                p->velocity.y -= 1.0f;
            else if (p->velocity.y > 0.0f - jump_speed)
                p->velocity.y -= 0.2f;
            if (p->velocity.y < (0.0f - jump_speed) * 3.0f)
                p->velocity.y = (0.0f - jump_speed) * 3.0f;
        } else {
            if (p->velocity.y < 0.0f)
                p->velocity.y += 1.0f;
            else if (p->velocity.y < jump_speed)
                p->velocity.y += 0.2f;
            if (p->velocity.y > jump_speed * 3.0f)
                p->velocity.y = jump_speed * 3.0f;
        }
        p->wing_time -= 2.0f;
    } else {
        num = 0.1f;
        num2 = 0.5f;
        num3 = 1.5f;
        num4 = 0.5f;
        num5 = 0.1f;
        if (p->wings_logic == 26) {
            num2 = 0.75f;
            num5 = 0.15f;
            num4 = 1.0f;
            num3 = 2.5f;
            num = 0.125f;
        }
        if (p->wings_logic == 8 || p->wings_logic == 11 || p->wings_logic == 24
            || p->wings_logic == 27 || p->wings_logic == 22)
            num3 = 1.66f;
        if (p->wings_logic == 21 || p->wings_logic == 12 || p->wings_logic == 20
            || p->wings_logic == 23)
            num3 = 1.805f;
        if (p->wings_logic == 37) {
            num2 = 0.75f;
            num5 = 0.15f;
            num4 = 1.0f;
            num3 = 2.5f;
            num = 0.125f;
        }
        if (p->wings_logic == 44) {
            num2 = 0.85f;
            num5 = 0.15f;
            num4 = 1.0f;
            num3 = 2.75f;
            num = 0.125f;
            if (trying_to_hover_up(p)) {
                p->velocity.y -= 0.4f * p->grav_dir;
                if (p->grav_dir == 1.0f) {
                    if (p->velocity.y > 0.0f)
                        p->velocity.y -= 1.0f;
                    else if (p->velocity.y > 0.0f - jump_speed)
                        p->velocity.y -= 0.2f;
                    if (p->velocity.y < (0.0f - jump_speed) * 3.0f)
                        p->velocity.y = (0.0f - jump_speed) * 3.0f;
                } else {
                    if (p->velocity.y < 0.0f)
                        p->velocity.y += 1.0f;
                    else if (p->velocity.y < jump_speed)
                        p->velocity.y += 0.2f;
                    if (p->velocity.y > jump_speed * 3.0f)
                        p->velocity.y = jump_speed * 3.0f;
                }
            }
            if (trying_to_hover_down(p) && !p->control_jump && p->velocity.y != 0.0f)
                p->velocity.y += 0.4f;
        }
        if (p->wings_logic == 45) {
            num2 = 0.95f;
            num5 = 0.15f;
            num4 = 1.0f;
            num3 = 4.5f;
            if (trying_to_hover_up(p)) {
                p->velocity.y -= 0.4f * p->grav_dir;
                if (p->grav_dir == 1.0f) {
                    if (p->velocity.y > 0.0f)
                        p->velocity.y -= 1.0f;
                    else if (p->velocity.y > 0.0f - jump_speed)
                        p->velocity.y -= 0.2f;
                    if (p->velocity.y < (0.0f - jump_speed) * 3.0f)
                        p->velocity.y = (0.0f - jump_speed) * 3.0f;
                } else {
                    if (p->velocity.y < 0.0f)
                        p->velocity.y += 1.0f;
                    else if (p->velocity.y < jump_speed)
                        p->velocity.y += 0.2f;
                    if (p->velocity.y > jump_speed * 3.0f)
                        p->velocity.y = jump_speed * 3.0f;
                }
            }
            if (trying_to_hover_down(p) && !p->control_jump && p->velocity.y != 0.0f)
                p->velocity.y += 0.4f;
        }
        if (p->wings_logic == 29 || p->wings_logic == 32) {
            num2 = 0.85f;
            num5 = 0.15f;
            num4 = 1.0f;
            num3 = 3.0f;
            num = 0.135f;
        }
        if (p->wings_logic == 30 || p->wings_logic == 31) {
            num4 = 1.0f;
            num3 = 2.45f;
            if (!trying_to_hover_down(p))
                num = 0.15f;
        }
        /* ItemLoader.VerticalWingSpeeds Player.cs:18519. Vanilla no-op. */

        p->velocity.y -= num * p->grav_dir;
        if (p->grav_dir == 1.0f) {
            if (p->velocity.y > 0.0f)
                p->velocity.y -= num2;
            else if (p->velocity.y > (0.0f - jump_speed) * num4)
                p->velocity.y -= num5;
            if (p->velocity.y < (0.0f - jump_speed) * num3)
                p->velocity.y = (0.0f - jump_speed) * num3;
        } else {
            if (p->velocity.y < 0.0f)
                p->velocity.y += num2;
            else if (p->velocity.y < jump_speed * num4)
                p->velocity.y += num5;
            if (p->velocity.y > jump_speed * num3)
                p->velocity.y = jump_speed * num3;
        }

        if ((p->wings_logic == 22 || p->wings_logic == 28 || p->wings_logic == 30
             || p->wings_logic == 31 || p->wings_logic == 37
             || p->wings_logic == 45)
            && trying_to_hover_down(p) && !p->control_left && !p->control_right)
            p->wing_time -= 0.5f;
        else
            p->wing_time -= 1.0f;
    }

    if (p->empress_brooch && p->wing_time != 0.0f)
        p->wing_time = (float)p->wing_time_max;
    return TR_TICK_OK;
}

static int wav_dust(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type,
                    int32_t alpha, float scale, int32_t *slot)
{
    *slot = 6000;
    return tr_npc_dust_new(sim, x, y, w, h, type, 0.0f, 0.0f, alpha, 0, 0, 0, 0, scale, slot);
}

static int wav_side(tr_tick_sim_t *sim, const tr_tick_player_t *p, float x, float y, int32_t w,
                    int32_t h, int32_t type, float scale, float vdiv)
{
    /* noGravity, noLight, velocity /= 4, velocity -= player.velocity / vdiv. */
    int32_t slot;
    int rc = wav_dust(sim, x, y, w, h, type, 100, scale, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
    TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLight", 1));
    TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.25f, 0.25f));
    if (vdiv == 1.0f)
        TR_TRY(tr_npc_dust_add_velocity(sim, slot, -p->velocity.x, -p->velocity.y));
    else
        TR_TRY(tr_npc_dust_add_velocity(sim, slot, -(p->velocity.x / vdiv), -(p->velocity.y / vdiv)));
    return TR_TICK_OK;
}

static int wing_air_visuals(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* Player.WingAirVisuals Player.cs:24719-24880. Shader writes are
     * presentation; type 55 never comes out of SelectRandom(31, 31, 31). */
    int nle = p->wings_logic != p->wings;
    float cx = p->position.x + (float)(p->width / 2);
    float cy = p->position.y + (float)(p->height / 2) - 15.0f;
    int32_t slot;
    int rc;

    if (p->wings == 10 && tr_rng_next_max(&sim->main_rand, 2, 24722u) == 0) {
        rc = wav_dust(sim, cx + (float)(p->direction == 1 ? -40 : 4), cy, 30, 30, 76, 50, 0.6f,
                      &slot);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 1.1f));
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLight", 1));
        TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
    }
    if (p->wings == 34 && tr_rng_next_max(&sim->main_rand, 2, 24735u) == 0) {
        rc = wav_dust(sim, cx + (float)(p->direction == 1 ? -40 : 4), cy, 30, 30, 261, 50, 0.6f,
                      &slot);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 1.1f));
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLight", 1));
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLightEmittence", nle));
        TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
    }
    if (p->wings == 9 && tr_rng_next_max(&sim->main_rand, 2, 24753u) == 0) {
        rc = wav_dust(sim, cx + (float)(p->direction == 1 ? -40 : 4), cy, 30, 30, 6, 200, 2.0f,
                      &slot);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLightEmittence", nle));
        TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
    }
    if (p->wings == 6 && tr_rng_next_max(&sim->main_rand, 4, 24764u) == 0) {
        rc = wav_dust(sim, cx + (float)(p->direction == 1 ? -40 : 4), cy, 30, 30, 55, 200, 1.0f,
                      &slot);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLightEmittence", nle));
    }
    if (p->wings == 5 && tr_rng_next_max(&sim->main_rand, 3, 24774u) == 0) {
        rc = wav_dust(sim, cx + (float)(p->direction == 1 ? -30 : 6), p->position.y, 18,
                      p->height, 58, 255, 1.2f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLightEmittence", nle));
        TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
    }
    if (p->wings == 26 || p->wings == 37) {
        int is37 = p->wings == 37;
        float y2;
        if (is37)
            (void)tr_rng_next_max(&sim->main_rand, 3, 24818u); /* SelectRandom */
        rc = wav_side(sim, p, cx + (float)(p->direction == 1 ? -30 : 6), p->position.y,
                      is37 ? 24 : 18, p->height, is37 ? 31 : 217, is37 ? 1.0f : 1.4f,
                      is37 ? 2.0f : 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, is37 ? 3 : 2, 24800u) == 0) {
            y2 = p->position.y;
            if (p->grav_dir == -1.0f)
                y2 += (float)(p->height / 2);
            if (is37)
                (void)tr_rng_next_max(&sim->main_rand, 3, 24838u);
            rc = wav_side(sim, p, cx + (float)(p->direction == 1 ? 12 : -24), y2, is37 ? 16 : 12,
                          p->height / 2, is37 ? 31 : 217, is37 ? 1.0f : 1.4f,
                          is37 ? 2.0f : 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (p->wings == 29 && tr_rng_next_max(&sim->main_rand, 3, 24856u) == 0) {
        rc = wav_dust(sim, cx + (float)(p->direction == 1 ? -40 : 4), cy, 30, 30, 6, 100, 2.4f,
                      &slot);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
        TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.3f, 0.3f));
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLightEmittence", nle));
        if (tr_rng_next_max(&sim->main_rand, 10, 24864u) == 0)
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 2.0f));
    }
    if (p->wings != 31)
        return TR_TICK_OK;
    {
        /* Player.cs:24870-24936. */
        float bx = p->position.x + (float)(p->width / 2);
        float by = p->position.y + (float)(p->height / 2) - 15.0f;
        float sx = bx + (float)(p->direction == 1 ? 12 : -24);
        float sy = p->position.y + (p->grav_dir == -1.0f ? (float)(p->height / 2) : 0.0f);
        float off = (float)(p->direction == 1 ? -40 : 4);
        if (tr_rng_next_max(&sim->main_rand, 6, 24873u) == 0) {
            TR_TRY(wav_dust(sim, bx + off, by, 30, 30, 86, 0, 1.0f, &slot));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "scale", 1.0f));
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 1.2f));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.2f, 0.2f));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLight", 1));
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 24886u) == 0) {
            TR_TRY(wav_dust(sim, bx + off, by, 30, 30, 240, 0, 1.0f, &slot));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "scale", 1.2f));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.2f, 0.2f));
            TR_TRY(tr_npc_dust_set_i32(sim, slot, "alpha", 200));
        }
        if (tr_rng_next_max(&sim->main_rand, 2, 24899u) != 0)
            return TR_TICK_OK;
        if (tr_rng_next_max(&sim->main_rand, 6, 24902u) == 0) {
            TR_TRY(wav_dust(sim, sx, sy, 12, p->height / 2, 86, 0, 1.0f, &slot));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "scale", 1.0f));
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "fadeIn", 1.2f));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.2f, 0.2f));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noLight", 1));
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 24921u) == 0) {
            TR_TRY(wav_dust(sim, sx, sy, 12, p->height / 2, 240, 0, 1.0f, &slot));
            TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, slot, "scale", 1.2f));
            TR_TRY(tr_npc_dust_scale_velocity(sim, slot, 0.2f, 0.2f));
            TR_TRY(tr_npc_dust_set_i32(sim, slot, "alpha", 200));
        }
    }
    return TR_TICK_OK;
}

static int wings_always_animated(const tr_tick_player_t *p)
{
    /* Player.ShouldDrawWingsThatAreAlwaysAnimated; ShouldFloatInWater
     * Player.cs:2700. */
    int floats = p->can_float_in_water && !p->control_down
        && (!p->mount.active || p->mount.type == 37);
    if ((p->velocity.y != 0.0f || p->grappling[0] != -1) && (!p->wet || !floats))
        return !p->mount.active;
    return 0;
}

static int wing_frame_4(tr_tick_sim_t *sim, tr_tick_player_t *p, int wing_flap)
{
    /* Player.cs:24022-24083 (rocket wings). PlaySound is presentation. */
    if (wing_flap || p->jump > 0) {
        int32_t num;
        int32_t i;
        p->rocket_delay2--;
        if (p->rocket_delay2 <= 0)
            p->rocket_delay2 = 60;
        num = (p->control_up || p->try_keeping_hovering_up) ? 4 : 2;
        for (i = 0; i < num; i++) {
            int32_t ds = 6000;
            float x = p->position.x + (float)(p->width / 2) + 16.0f;
            float num2 = p->position.y + (float)p->height - 18.0f;
            float vx;
            float vy;
            if (p->direction > 0)
                x = p->position.x + (float)(p->width / 2) - 26.0f;
            if (i == 1 || i == 3) {
                x = p->position.x + (float)(p->width / 2) + 8.0f;
                if (p->direction > 0)
                    x = p->position.x + (float)(p->width / 2) - 20.0f;
                num2 += 6.0f;
            }
            if (i > 1)
                num2 += p->velocity.y;
            TR_TRY(tr_npc_dust_new(sim, x, num2, 8, 8, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.75f,
                                   &ds));
            TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy));
            vx *= 0.1f;
            vy = vy * 1.0f + 2.0f * p->grav_dir - p->velocity.y * 0.3f;
            if (num == 4)
                vy += 6.0f;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence",
                                        p->wings_logic != p->wings));
        }
        p->wing_frame_counter++;
        if (p->wing_frame_counter > 4) {
            p->wing_frame++;
            p->wing_frame_counter = 0;
            if (p->wing_frame >= 3)
                p->wing_frame = 0;
        }
    } else if (!p->control_jump || p->velocity.y == 0.0f) {
        p->wing_frame = 3;
    }
    return TR_TICK_OK;
}

static int wing_frame_12(tr_tick_player_t *p, int wing_flap)
{
    /* Player.cs:24198-24231. */
    if (wing_flap || p->jump > 0) {
        int32_t num8 = 5;
        p->wing_frame_counter++;
        if (p->wing_frame_counter < num8) { p->wing_frame = 1; return TR_TICK_OK; }
        if (p->wing_frame_counter < num8 * 2) { p->wing_frame = 2; return TR_TICK_OK; }
        if (p->wing_frame_counter < num8 * 3) { p->wing_frame = 3; return TR_TICK_OK; }
        if (p->wing_frame_counter < num8 * 4 - 1) { p->wing_frame = 2; return TR_TICK_OK; }
        p->wing_frame = 2;
        p->wing_frame_counter = 0;
    } else if (p->velocity.y != 0.0f) {
        p->wing_frame = 2;
    } else {
        p->wing_frame = 0;
    }
    return TR_TICK_OK;
}

static void wing_cycle_123(tr_tick_player_t *p, int32_t n)
{
    /* The wings 24 cycle: 1, 2, 3, then 2 until n * 4 - 1. */
    p->wing_frame_counter++;
    if (p->wing_frame_counter < n) { p->wing_frame = 1; return; }
    if (p->wing_frame_counter < n * 2) { p->wing_frame = 2; return; }
    if (p->wing_frame_counter < n * 3) { p->wing_frame = 3; return; }
    p->wing_frame = 2;
    if (p->wing_frame_counter >= n * 4 - 1)
        p->wing_frame_counter = 0;
}

static int wing_frame_24(tr_tick_player_t *p, int wing_flap)
{
    /* Player.cs:24233-24292. */
    if (wing_flap || p->jump > 0)
        wing_cycle_123(p, 1);
    else if (p->velocity.y != 0.0f) {
        if (p->control_jump)
            wing_cycle_123(p, 3);
        else
            p->wing_frame = p->wing_time == 0.0f ? 0 : 1;
    } else {
        p->wing_frame = 0;
    }
    return TR_TICK_OK;
}

static tr_tick_vec2_t wing_center(const tr_tick_player_t *p)
{
    tr_tick_vec2_t c;
    c.x = p->position.x + (float)(p->width / 2);
    c.y = p->position.y + (float)(p->height / 2);
    return c;
}

static int wing_frame_30(tr_tick_sim_t *sim, tr_tick_player_t *p, int wing_flap)
{
    /* Player.cs:24294-24365. */
    int flag2 = 0;
    int nle = p->wings_logic != p->wings;
    int32_t j;
    tr_tick_vec2_t c = wing_center(p);
    if (wing_flap || p->jump > 0 || (p->velocity.y != 0.0f && p->control_jump)) {
        p->wing_frame_counter++;
        if (p->wing_frame_counter >= 2 * 3)
            p->wing_frame_counter = 0;
        p->wing_frame = 1 + p->wing_frame_counter / 2;
        flag2 = 1;
    } else {
        p->wing_frame = 0;
    }
    if (!flag2)
        return TR_TICK_OK;
    for (j = 0; j < 4; j++) {
        if (tr_rng_next_max(&sim->main_rand, 4, 24329u) == 0) {
            int32_t ds = 6000;
            float a = -0.74539816f + 3.14159274f / 8.0f * (float)j + 0.03f * (float)j;
            float vx = (float)cos((double)a) * (float)(-p->direction * 20);
            float vy = (float)sin((double)a) * 20.0f;
            float px;
            float py;
            float dx;
            float dy;
            float inv;
            TR_TRY(tr_npc_dust_new(sim, c.x, c.y, 0, 0, 229, 0.0f, 0.0f, 100, 255, 255, 255, 255,
                                   0.8f, &ds));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", nle));
            px = c.x + vx;
            py = c.y + vy;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", px, py));
            /* Entity.DirectionTo: Vector2.Normalize(destination - Center). */
            dx = px - c.x;
            dy = py - c.y;
            inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", dx * inv * 2.0f, dy * inv * 2.0f));
            if (tr_rng_next_max(&sim->main_rand, 10, 24337u) != 0)
                tr_world_dust_custom_set_player(sim, ds, p->who_am_i);
            else
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f));
        }
    }
    for (j = 0; j < 4; j++) {
        if (tr_rng_next_max(&sim->main_rand, 8, 24346u) == 0) {
            int32_t ds = 6000;
            float a = -0.7053982f + 3.14159274f / 8.0f * (float)j + 0.03f * (float)j;
            float vx = (float)cos((double)a) * (float)(p->direction * 20)
                + (float)(-p->direction) * 16.0f;
            float vy = (float)sin((double)a) * 24.0f + 0.0f;
            float px;
            float py;
            float dx;
            float dy;
            float inv;
            float nvx;
            float nvy;
            TR_TRY(tr_npc_dust_new(sim, c.x, c.y, 0, 0, 229, 0.0f, 0.0f, 100, 255, 255, 255, 255,
                                   0.5f, &ds));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", nle));
            px = c.x + vx;
            py = c.y + vy;
            dx = px - c.x - (float)(-p->direction) * 16.0f;
            dy = py - c.y - 0.0f;
            inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
            nvx = dx * inv * 2.0f;
            nvy = dy * inv * 2.0f;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", nvx, nvy));
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", px + nvx * 5.0f, py + nvy * 5.0f));
            if (tr_rng_next_max(&sim->main_rand, 10, 24354u) != 0)
                tr_world_dust_custom_set_player(sim, ds, p->who_am_i);
            else
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f));
        }
    }
    return TR_TICK_OK;
}

static int wing_frame_44(tr_tick_player_t *p, int wing_flap)
{
    /* Player.cs:24444-24469. */
    int32_t num18 = 5;
    if (wing_flap || p->jump > 0 || p->velocity.y == 0.0f) {
        p->wing_frame_counter++;
        if (p->wing_frame_counter >= num18 * 6)
            p->wing_frame_counter = 0;
        p->wing_frame = 1 + p->wing_frame_counter / num18;
    } else if (p->control_jump) {
        p->wing_frame = 2;
    } else if (p->can_float_in_water && !p->control_down
               && (!p->mount.active || p->mount.type == 37) && p->wet) {
        p->wing_frame = 0;
    } else {
        p->wing_frame = 3;
    }
    return TR_TICK_OK;
}

static int wing_frame_39(tr_tick_sim_t *sim, tr_tick_player_t *p, int wing_flap)
{
    /* Player.cs:24471-24517. */
    int32_t per;
    int32_t num23;
    int32_t l;
    float cx;
    float cy;
    int32_t rx;
    int32_t ry;
    if (wing_flap || p->jump > 0)
        per = 4;
    else if (p->velocity.y != 0.0f)
        per = p->control_jump ? 9 : 6;
    else
        per = 4;
    p->wing_frame_counter++;
    if (p->wing_frame_counter >= per * 6)
        p->wing_frame_counter = 0;
    p->wing_frame = p->wing_frame_counter / per;
    num23 = p->wing_frame == 3 ? 5 : 1;
    if (p->velocity.y == 0.0f)
        num23 = 0;
    /* Utils.CenteredRectangle(Bottom + (0, -10) or Top + (0, 10), (50, 20)). */
    cx = p->position.x + (float)(p->width / 2);
    cy = p->grav_dir == 1.0f ? p->position.y + (float)p->height + -10.0f
                             : p->position.y + 10.0f;
    rx = tr_f32_to_i32(cx - 25.0f);
    ry = tr_f32_to_i32(cy - 10.0f);
    for (l = 0; l < num23; l++) {
        int32_t ds = 6000;
        float vx;
        float vy;
        TR_TRY(tr_npc_dust_new(sim, (float)rx, (float)ry, 50, 20, 31, 0.0f, 0.0f, 0, 0, 0, 0,
                               255, 1.0f, &ds));
        TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 0.7f));
        TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy));
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 0.4f,
                                    vy * 0.4f + p->grav_dir * 0.5f));
    }
    return TR_TICK_OK;
}

static tr_tick_vec2_t rotated_by(float x, float y, double radians)
{
    /* Utils.RotatedBy (center zero). */
    tr_tick_vec2_t r;
    float c = (float)cos(radians);
    float sn = (float)sin(radians);
    r.x = x * c - y * sn;
    r.y = x * sn + y * c;
    return r;
}

static int wing_frame_38(tr_tick_sim_t *sim, tr_tick_player_t *p, int wing_flap)
{
    /* Player.cs:24563-24642. */
    int flag4 = 0;
    int nle = p->wings_logic != p->wings;
    tr_tick_vec2_t c = wing_center(p);
    float d3x;
    float d3y;
    float valx;
    float valy;
    int32_t num26;
    int32_t n;
    if (wing_flap || p->jump > 0 || (p->velocity.y != 0.0f && p->control_jump)) {
        p->wing_frame_counter++;
        if (p->wing_frame_counter >= 32)
            p->wing_frame_counter = 0;
        p->wing_frame = 1 + p->wing_frame_counter / 8;
        if (p->wing_frame == 4)
            p->wing_frame = 2;
        flag4 = 1;
    } else {
        p->wing_frame = 0;
    }
    if (!flag4)
        return TR_TICK_OK;
    d3x = (float)p->direction;
    d3y = p->grav_dir;
    valx = p->velocity.x * 0.5f;
    valy = p->velocity.y * 0.5f;
    num26 = p->misc_counter * p->direction;
    for (n = 0; n < 3; n++) {
        static const float k_off[3][2] = { { -39.0f, 6.0f }, { -23.0f, 2.0f }, { -31.0f, -6.0f } };
        static const float k_scale[3] = { 0.47f, 0.35f, 0.49f };
        static const float k_div[3] = { -15.0f, -15.0f, -20.0f };
        float v4x = 0.0f;
        float v4y = 0.0f;
        int32_t k;
        if (n == 1) {
            v4x = p->velocity.x * -0.33f;
            v4y = p->velocity.y * -0.33f;
        } else if (n == 2) {
            v4x = p->velocity.x * -0.66f;
            v4y = p->velocity.y * -0.66f;
        }
        for (k = 0; k < 3; k++) {
            int32_t ds = 6000;
            tr_tick_vec2_t rot = rotated_by(2.0f, 0.0f,
                                            (double)((float)num26 / k_div[k]
                                                     * (3.14159274f * 2.0f)));
            float v5x = k_off[k][0] * d3x + rot.x;
            float v5y = k_off[k][1] * d3y + rot.y;
            float px = c.x + v5x + v4x;
            float py = c.y + v5y + v4y;
            /* Dust.NewDustPerfect(pos, 267, value, 0, underShirtColor). */
            TR_TRY(tr_npc_dust_new(sim, px, py, 0, 0, 267, 0.0f, 0.0f, 0,
                                   p->under_shirt_color.r, p->under_shirt_color.g,
                                   p->under_shirt_color.b, p->under_shirt_color.a, 1.0f, &ds));
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", px, py));
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", valx, valy));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", nle));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", k_scale[k]));
        }
    }
    return TR_TICK_OK;
}

static double wf_hue2rgb(double c, double t1, double t2)
{
    /* Main.hue2rgb Main.cs:41270. */
    if (c < 0.0) c += 1.0;
    if (c > 1.0) c -= 1.0;
    if (6.0 * c < 1.0) return t1 + (t2 - t1) * 6.0 * c;
    if (2.0 * c < 1.0) return t2;
    if (3.0 * c < 2.0) return t1 + (t2 - t1) * (2.0 / 3.0 - c) * 6.0;
    return t1;
}

static float wf_rgb_hue(tr_tick_color_t c)
{
    /* Main.rgbToHsl(c).X Main.cs:41290. */
    float r = (float)(int)c.r / 255.0f;
    float g = (float)(int)c.g / 255.0f;
    float b = (float)(int)c.b / 255.0f;
    float mx = r > g ? r : g;
    float mn = r < g ? r : g;
    float h = 0.0f;
    float d;
    mx = mx > b ? mx : b;
    mn = mn < b ? mn : b;
    if (mx == mn)
        return 0.0f;
    d = mx - mn;
    if (mx == r)
        h = (g - b) / d + (float)(g < b ? 6 : 0);
    if (mx == g)
        h = (b - r) / d + 2.0f;
    if (mx == b)
        h = (r - g) / d + 4.0f;
    return h / 6.0f;
}

static int wing_frame_33(tr_tick_sim_t *sim, tr_tick_player_t *p, int wing_flap)
{
    /* Player.cs:24519-24561. The frame is left alone. */
    int nle = p->wings_logic != p->wings;
    double hue;
    double num2;
    double t;
    uint8_t cr;
    uint8_t cg;
    uint8_t cb;
    int32_t num24;
    int32_t num25;
    int32_t m;
    if (!(wing_flap || p->jump > 0 || (p->velocity.y != 0.0f && p->control_jump)))
        return TR_TICK_OK;
    /* Main.hslToRgb(hue, 1, 0.5) Main.cs:41242. */
    hue = (double)wf_rgb_hue(p->eye_color);
    num2 = (double)(0.5f + 1.0f - 0.5f * 1.0f);
    t = 2.0 * 0.5 - num2;
    cr = (uint8_t)rint(wf_hue2rgb(hue + 1.0 / 3.0, t, num2) * 255.0);
    cg = (uint8_t)rint(wf_hue2rgb(hue, t, num2) * 255.0);
    cb = (uint8_t)rint(wf_hue2rgb(hue - 1.0 / 3.0, t, num2) * 255.0);
    num24 = p->direction != 1 ? -4 : 0;
    num25 = p->grav_dir == 1.0f ? p->height : 0;
    for (m = 0; m < 2; m++) {
        int32_t ds = 6000;
        float vx;
        float vy;
        TR_TRY(tr_npc_dust_new(sim, p->position.x, p->position.y, p->width, p->height, 182,
                               p->velocity.x, p->velocity.y, 127, cr, cg, cb, 255, 1.0f, &ds));
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
        TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f));
        TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 1.0f));
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", nle));
        TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy));
        if (m == 0) {
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", p->position.x + (float)num24,
                                        p->position.y + (float)num25));
            vx = vx * 1.0f - 2.0f - p->velocity.x * 0.3f;
        } else {
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position",
                                        p->position.x + (float)p->width + (float)num24,
                                        p->position.y + (float)num25));
            vx = vx * 1.0f + 2.0f - p->velocity.x * 0.3f;
        }
        vy = vy * 1.0f + 2.0f * p->grav_dir - p->velocity.y * 0.3f;
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy));
        if (ds != 6000) {
            int32_t cl = 6000;
            TR_TRY(tr_npc_dust_clone(sim, ds, &cl));
            TR_TRY(tr_npc_dust_set_f32(sim, cl, "scale", tr_npc_dust_get_scale(sim, cl) * 0.65f));
            /* The clone copies fadeIn 1 from dust5. */
            TR_TRY(tr_npc_dust_set_f32(sim, cl, "fadeIn", 1.0f * 0.65f));
            TR_TRY(tr_npc_dust_set_color(sim, cl, "color", 255, 255, 255, 255));
        }
    }
    return TR_TICK_OK;
}

static int wing_frame(tr_tick_sim_t *sim, tr_tick_player_t *p, int wing_flap)
{
    int num27;
    int num28;
    int num29;
    int num4;
    int num5;
    int num6;
    int num7;

    /* Player.WingFrame Player.cs:24019. isCustomWings is false without mods. */
    if (p->wings == 33)
        return wing_frame_33(sim, p, wing_flap);
    if (p->wings == 4)
        return wing_frame_4(sim, p, wing_flap);
    if (p->wings == 12)
        return wing_frame_12(p, wing_flap);
    if (p->wings == 24)
        return wing_frame_24(p, wing_flap);
    if (p->wings == 30)
        return wing_frame_30(sim, p, wing_flap);
    if (p->wings == 44 && wings_always_animated(p))
        return wing_frame_44(p, wing_flap);
    if (p->wings == 39 && wings_always_animated(p))
        return wing_frame_39(sim, p, wing_flap);
    if (p->wings == 38)
        return wing_frame_38(sim, p, wing_flap);
    /* Player.cs:24085-24094: wings 28 always animated only lights (flag =
     * wingsLogic != wings). */
    if (p->wings == 28 && wings_always_animated(p)) {
        if (!(p->wings_logic != p->wings) && p->velocity.y != 0.0f)
            return tr_light_add_pos(sim, p->position.x + (float)(p->width / 2),
                                    p->position.y + (float)p->height, 0.3f, 0.1f, 0.4f);
        return TR_TICK_OK;
    }

    if (p->wings == 34 && wings_always_animated(p)) {
        /* Player.cs WingFrame wings 34. */
        int32_t per;
        if (wing_flap || p->jump > 0)
            per = 4;
        else if (p->velocity.y != 0.0f)
            per = p->control_jump ? 9 : 6;
        else
            per = 4;
        p->wing_frame_counter++;
        if (p->wing_frame_counter >= per * 6)
            p->wing_frame_counter = 0;
        p->wing_frame = p->wing_frame_counter / per;
        return TR_TICK_OK;
    }
    if (p->wings == 22) {
        /* Player.cs:24091. Lighting.AddLight is presentation. */
        if (!p->control_jump) {
            p->wing_frame = 0;
            p->wing_frame_counter = 0;
        } else if (p->wing_time > 0.0f) {
            if (trying_to_hover_down(p)) {
                if (p->velocity.x != 0.0f) {
                    p->wing_frame_counter++;
                    num4 = 2;
                    if (p->wing_frame_counter < num4) {
                        p->wing_frame = 1;
                        return TR_TICK_OK;
                    }
                    if (p->wing_frame_counter < num4 * 2) {
                        p->wing_frame = 2;
                        return TR_TICK_OK;
                    }
                    if (p->wing_frame_counter < num4 * 3) {
                        p->wing_frame = 3;
                        return TR_TICK_OK;
                    }
                    if (p->wing_frame_counter < num4 * 4 - 1) {
                        p->wing_frame = 2;
                        return TR_TICK_OK;
                    }
                    p->wing_frame = 2;
                    p->wing_frame_counter = 0;
                } else {
                    p->wing_frame_counter++;
                    num5 = 6;
                    if (p->wing_frame_counter < num5) {
                        p->wing_frame = 4;
                        return TR_TICK_OK;
                    }
                    if (p->wing_frame_counter < num5 * 2) {
                        p->wing_frame = 5;
                        return TR_TICK_OK;
                    }
                    if (p->wing_frame_counter < num5 * 3 - 1) {
                        p->wing_frame = 4;
                        return TR_TICK_OK;
                    }
                    p->wing_frame = 4;
                    p->wing_frame_counter = 0;
                }
            } else {
                p->wing_frame_counter++;
                num6 = 2;
                if (p->wing_frame_counter < num6) {
                    p->wing_frame = 4;
                    return TR_TICK_OK;
                }
                if (p->wing_frame_counter < num6 * 2) {
                    p->wing_frame = 5;
                    return TR_TICK_OK;
                }
                if (p->wing_frame_counter < num6 * 3) {
                    p->wing_frame = 6;
                    return TR_TICK_OK;
                }
                if (p->wing_frame_counter < num6 * 4 - 1) {
                    p->wing_frame = 5;
                    return TR_TICK_OK;
                }
                p->wing_frame = 5;
                p->wing_frame_counter = 0;
            }
        } else {
            p->wing_frame_counter++;
            num7 = 6;
            if (p->wing_frame_counter < num7) {
                p->wing_frame = 4;
                return TR_TICK_OK;
            }
            if (p->wing_frame_counter < num7 * 2) {
                p->wing_frame = 5;
                return TR_TICK_OK;
            }
            if (p->wing_frame_counter < num7 * 3 - 1) {
                p->wing_frame = 4;
                return TR_TICK_OK;
            }
            p->wing_frame = 4;
            p->wing_frame_counter = 0;
        }
        return TR_TICK_OK;
    }

    if (p->wings == 45 && wings_always_animated(p)) {
        /* Player.cs:24407-24443. PlaySound is presentation. */
        if (p->wing_time > 0.0f) {
            p->rocket_delay2--;
            if (p->rocket_delay2 <= 0)
                p->rocket_delay2 = 30;
        }
        if (p->velocity.y == 0.0f) {
            p->wing_frame_counter = 0;
            p->wing_frame = 0;
        } else {
            int32_t num17 = p->wing_time == 0.0f ? 5 : 3;
            p->wing_frame_counter++;
            if (p->wing_frame_counter >= num17 * 6)
                p->wing_frame_counter = 0;
            p->wing_frame = p->wing_frame_counter / num17;
        }
        if (tr_rng_next_max(&sim->main_rand, 8, 24432u) == 0) {
            /* Utils.CenteredRectangle(Main.ReverseGravitySupport(Bottom -
             * screenPosition) + screenPosition, (40, 24)); Color.White * 0.5. */
            int32_t ds = 6000;
            float sx = sim->world.screen_position.x;
            float sy = sim->world.screen_position.y;
            float bx = (p->position.x + (float)(p->width / 2) - sx) + sx;
            float by = (p->position.y + (float)p->height - sy) + sy;
            if (p->grav_dir != 1.0f)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED WingFrame wings=45 ReverseGravitySupport Player.cs:24433");
            TR_TRY(tr_npc_dust_new(sim, (float)tr_f32_to_i32(bx - 20.0f),
                                   (float)tr_f32_to_i32(by - 12.0f), 40, 24, 43, 0.0f, 0.0f, 0,
                                   127, 127, 127, 127, 0.2f, &ds));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.4f));
            TR_TRY(tr_npc_dust_add_velocity(sim, ds, p->velocity.x, p->velocity.y));
            TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.35f, 0.35f));
        }
        return TR_TICK_OK;
    }

    num27 = 4;
    num28 = 4;
    num29 = 0;
    if (p->wings == 43) {
        num28 = 7;
        num29 = 1;
        num27 = 3;
    }
    if (p->wings == 32)
        num27 = 3;
    if (wing_flap || p->jump > 0) {
        p->wing_frame_counter++;
        if (p->wing_frame_counter > num27) {
            p->wing_frame++;
            p->wing_frame_counter = 0;
            if (p->wing_frame >= num28)
                p->wing_frame = num29;
        }
    } else if (p->velocity.y != 0.0f) {
        p->wing_frame = 1;
        if (p->wings == 32)
            p->wing_frame = 3;
        if (p->wings == 43) {
            p->wing_frame = 2;
            /* ShouldFloatInWater Player.cs:2700. */
            if (p->can_float_in_water && !p->control_down
                && (!p->mount.active || p->mount.type == 37) && p->wet)
                p->wing_frame = 0;
        }
        if (p->wings == 29 && tr_rng_next_max(&sim->main_rand, 5, 24686u) == 0) {
            /* Player.cs:24686-24699. */
            int32_t ds = 6000;
            int32_t num30 = p->direction == 1 ? -40 : 4;
            TR_TRY(tr_npc_dust_new(sim, p->position.x + (float)(p->width / 2) + (float)num30,
                                   p->position.y + (float)(p->height / 2) - 15.0f, 30, 30, 6,
                                   0.0f, 0.0f, 100, 0, 0, 0, 0, 2.4f, &ds));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence",
                                        p->wings_logic != p->wings));
            TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f));
            if (tr_rng_next_max(&sim->main_rand, 10, 24695u) == 0)
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.0f));
        }
    } else {
        p->wing_frame = 0;
    }
    return TR_TICK_OK;
}

static void flap_sound(tr_tick_player_t *p, int flag21)
{
    int flag22;

    /* Player.cs:22351. PlaySound is skipped under Main.dedServ
     * (SoundEngine.cs:87). flapSound still writes. */
    if (!(flag21 && p->wings != 4 && p->wings != 22 && p->wings != 0
          && p->wings != 24 && p->wings != 28 && p->wings != 30
          && p->wings != 33 && p->wings != 45))
        return;
    flag22 = p->wing_frame == 3;
    if (p->wings == 43 || p->wings == 44)
        flag22 = p->wing_frame == 4;
    if (flag22)
        p->flap_sound = 1;
    else
        p->flap_sound = 0;
}

static void hover_fall(tr_tick_player_t *p)
{
    float num71;

    /* Player.cs:22772. mount.Active wingFrame=0 is fail-closed by caller. */
    if ((p->wings_logic == 22 || p->wings_logic == 28 || p->wings_logic == 30
         || p->wings_logic == 31 || p->wings_logic == 33 || p->wings_logic == 35
         || p->wings_logic == 37 || p->wings_logic == 45)
        && trying_to_hover_down(p) && p->control_jump && p->wing_time > 0.0f
        && !p->merman) {
        num71 = 0.9f;
        if (p->wings_logic == 45)
            num71 = 0.8f;
        p->velocity.y *= num71;
        if (p->velocity.y > -2.0f && p->velocity.y < 1.0f)
            p->velocity.y = 1.0e-5f;
    }
    if (p->wings_logic == 37 && trying_to_hover_down(p) && p->control_jump
        && p->wing_time > 0.0f && !p->merman) {
        p->velocity.y *= 0.92f;
        if (p->velocity.y > -2.0f && p->velocity.y < 1.0f)
            p->velocity.y = 1.0e-5f;
    }
}

static int hover_flag21(const tr_tick_player_t *p)
{
    return (p->wings_logic == 22 || p->wings_logic == 28 || p->wings_logic == 30
            || p->wings_logic == 32 || p->wings_logic == 29
            || p->wings_logic == 33 || p->wings_logic == 35
            || p->wings_logic == 37 || p->wings_logic == 45)
        && p->control_jump && trying_to_hover_down(p) && p->wing_time > 0.0f;
}

int tr_player_wing_movement(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    return wing_movement(sim, p);
}

int tr_player_wings(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int flag21;
    int is_custom;
    int k;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    /* Isolated Update wing block. Pulley takes the other arm at
     * Player.cs:22035. Grapple/tongue take the other arm at 22089. */
    if (p->pulley)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED pulley wings Player.cs:22035");
    if (p->tongued)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED tongued wings Player.cs:22089");
    if (p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED mount.Active wings Player.cs:22090");
    if (p->merman)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED merman wings Player.cs:22090");
    /* Player.cs:22321. */

    /* Player.cs:22090. */
    if (p->wings_logic > 0 && p->velocity.y != 0.0f)
        wing_air_logic_tweaks(sim, p);

    /* Player.cs:22290. */
    if (p->wings_logic == 0)
        p->wing_time = 0.0f;

    /* Player.cs:22309. mount.ResetFlightTime with !_active sets _flyTime=0
     * (Mount.cs:4005). */
    if (((p->velocity.y == 0.0f || p->sliding) && p->release_jump)
        || (p->auto_jump && p->just_jumped)) {
        p->mount.fly_time = 0;
        p->wing_time = (float)p->wing_time_max;
    }

    flag21 = 0;
    if (p->wings_logic > 0 && p->control_jump && p->wing_time > 0.0f
        && p->jump == 0 && p->velocity.y != 0.0f)
        flag21 = 1;
    if (hover_flag21(p))
        flag21 = 1;

    /* Player.cs:22321-22350. */
    if (p->frozen || p->webbed || p->stoned) {
        /* Player.cs:22322-22328. */
        if (p->mount.active) {
            rc = tr_mount_dismount(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->velocity.y += p->gravity;
        if (p->velocity.y > p->max_fall_speed)
            p->velocity.y = p->max_fall_speed;
        p->sand_storm_logic_enabled = 0;
        /* CancelAllJumpVisualEffects Player.cs:30264 -> StopActiveJump
         * ExtraJumpLoader.cs:169; vanilla OnEnded hooks are empty. */
        for (k = 0; k < 10; k++)
            p->extra_jumps[k].active = 0;
    }
    else {
        /* ItemLoader.WingUpdate Player.cs:22333. Vanilla returns false. */
        is_custom = 0;
        if (flag21) {
            rc = wing_air_visuals(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
            rc = wing_movement(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }

        rc = wing_frame(sim, p, flag21);
        if (rc != TR_TICK_OK)
            return rc;

        /* Player.cs:22340-22348. */
        if (p->wings_logic > 0 && p->rocket_boots != 0 && p->velocity.y != 0.0f
            && p->rocket_time != 0) {
            int32_t num46 = p->rocket_time * 6;
            p->wing_time += (float)num46;
            if (p->wing_time > (float)(p->wing_time_max + num46))
                p->wing_time = (float)(p->wing_time_max + num46);
            p->rocket_time = 0;
        }

        if (is_custom)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED isCustomWings Player.cs:22350");
        flap_sound(p, flag21);
    }

    /* Player.cs:22772 runs for both arms (after the frozen if/else). */
    hover_fall(p);
    return TR_TICK_OK;
}

/* Exported pieces for the composed Player.Update (player_update_full.c). */
void tr_player_wing_air_logic_tweaks_p(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    wing_air_logic_tweaks(sim, p);
}

int tr_player_wing_movement_p(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    return wing_movement(sim, p);
}

int tr_player_wing_air_visuals_p(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    return wing_air_visuals(sim, p);
}

int tr_player_wing_frame_p(tr_tick_sim_t *sim, tr_tick_player_t *p, int wing_flap)
{
    return wing_frame(sim, p, wing_flap);
}

void tr_player_wing_flap_sound_p(tr_tick_player_t *p, int flag21)
{
    flap_sound(p, flag21);
}

void tr_player_wing_hover_fall_p(tr_tick_player_t *p)
{
    hover_fall(p);
}
