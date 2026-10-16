/* Exact port of Projectile.AI_195_JimsDrone (ProjAIStyleID.JimsDrone).
 * Oracle: Projectile.cs 28819-28820 dispatch and body 28824-28955.
 * Census ai_styles.json projectile style=195 type 1020 (Jim's Drone).
 * Unknown types fail closed. SoundEngine.PlayTrackedLoopedSound is the
 * TML stub that returns SlotId.Invalid; GetActiveSound is null under
 * Main.dedServ, so only the localAI[2] write from Invalid.ToFloat runs.
 * Lighting.AddLight, DroneCameraTracker.Track, and RemoteClient are
 * presentation or netMode==2. Dust.NewDust screen-culls before RNG.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum { TR_STYLE195_JIMS_DRONE = 1020 };
enum { TR_STYLE195_HELD_ITEM = 5451 };

int tr_projectile_style195_supported_type(int32_t type)
{
    return type == TR_STYLE195_JIMS_DRONE;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 28899 / 28905. */
    return (float)3.14159265358979323846;
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    float pi = k_pi();
    float two_pi = pi * 2.0f;
    if (angle > -pi && angle <= pi)
        return angle;
    angle = fmodf(angle, two_pi);
    if (angle <= -pi)
        return angle + two_pi;
    if (angle > pi)
        return angle - two_pi;
    return angle;
}

static float math_helper_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 235-238. */
    return a + (b - a) * t;
}

static float math_helper_max(float a, float b)
{
    /* MathHelper.Max. FNA MathHelper.cs 245-249. */
    return a > b ? a : b;
}

static float utils_clamp(float v, float lo, float hi)
{
    /* Utils.Clamp. Utils.cs 116-124. CompareTo max then min. */
    if (v > hi)
        return hi;
    if (v < lo)
        return lo;
    return v;
}

static float get_lerp_value(float from, float to, float t)
{
    /* Utils.GetLerpValue clamped: true. Utils.cs 198-218. */
    if (from < to) {
        if (t < from)
            return 0.0f;
        if (t > to)
            return 1.0f;
    } else {
        if (t < to)
            return 1.0f;
        if (t > from)
            return 0.0f;
    }
    return (t - from) / (to - from);
}

static float utils_remap(float v, float from_min, float from_max,
                         float to_min, float to_max)
{
    /* Utils.Remap clamped default. Utils.cs 224. */
    return math_helper_lerp(to_min, to_max,
                            get_lerp_value(from_min, from_max, v));
}

static float vec_len(tr_tick_vec2_t v)
{
    /* Vector2.Length. FNA Vector2.cs 181-184. */
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static float slot_id_invalid_float(void)
{
    /* SlotId.Invalid.ToFloat. ReLogic SlotId.cs 5, 60 and
     * ReinterpretCast.UIntAsFloat of 65535u. */
    uint32_t bits = 65535u;
    float v;
    memcpy(&v, &bits, sizeof(v));
    return v;
}

static int held_item_type(tr_tick_sim_t *sim, int32_t owner, int32_t selected,
                          int32_t *out)
{

    /* Player.HeldItem -> inventory[selectedItem].type. Player.cs 1154. */
    if (!out)
        return -1;
    if (owner < 0 || owner >= sim->player_count)
        return -1;
    /* Player.inventory is typed (the checkpoint copy is only repacked for the state log). */
    if (selected < 0 || selected >= 59)
        return -1;
    *out = sim->players[owner].inventory[selected].type;
    return 0;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

int tr_projectile_style195_fall_through_platforms(float rotation)
{
    /* Projectile.cs 13727-13730. HandleMovement type 1020 flag6. */
    float num = wrap_angle(rotation);
    float half_pi = k_pi() / 2.0f;
    return num >= half_pi || num < -half_pi;
}

int tr_projectile_ai_style_195(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    int flag;
    int rc;
    uint8_t bits;
    int flag3;
    int flag4;
    int flag5;
    int flag6;
    int32_t num2;
    float num3;
    float num4;
    float num5;
    float num6;
    int32_t num7;

    if (!tr_projectile_style195_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_195 type=%d Projectile.cs 28824",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_195 owner=%d Projectile.cs 28826",
                                (int)owner);
    }
    pl = &sim->players[owner];

    /* Projectile.cs 28827-28829. */
    flag = 0;
    if (pl->dead)
        flag = 1;

    if (owner == sim->world.my_player) {
        int32_t held;
        int flag2;
        uint8_t enc;
        float num;

        /* Projectile.cs 28832-28835. 16 * offScreenRange / 2 is int math. */
        if (proj->position.y - (float)proj->height
            <= (float)(16 * sim->world.off_screen_range / 2)) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }

        /* Projectile.cs 28837-28838. HeldItem.type. */
        if (held_item_type(sim, owner, pl->selected_item, &held) != 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_195 HeldItem inventory Projectile.cs 28837");
        }
        if (held != TR_STYLE195_HELD_ITEM)
            flag = 1;

        /* Projectile.cs 28840-28851. gravDir == -1f XOR on left/right. */
        flag2 = pl->grav_dir == -1.0f;
        enc = 0;
        if ((pl->local_input_cache.control_left != 0) ^ flag2)
            enc = (uint8_t)(enc | 1u);
        if ((pl->local_input_cache.control_right != 0) ^ flag2)
            enc = (uint8_t)(enc | 2u);
        if (pl->local_input_cache.control_up)
            enc = (uint8_t)(enc | 4u);
        if (pl->local_input_cache.control_down)
            enc = (uint8_t)(enc | 8u);
        num = (float)(int)enc;
        if (proj->ai[0] != num) {
            proj->ai[0] = num;
            proj->net_update = 1;
        }
        /* Main.DroneCameraTracker.Track. Presentation. Projectile.cs 28853. */
    }

    if (flag) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 28861-28866. (byte)ai[0] then BitsByte indexers. */
    bits = (uint8_t)tr_f32_to_i32(proj->ai[0]);
    proj->rotation = proj->ai[1];
    flag3 = (bits & 1u) != 0;
    flag4 = (bits & 2u) != 0;
    flag5 = (bits & 4u) != 0;
    /* bits[3] (down) is discarded. Projectile.cs 28866. */

    proj->local_ai[0] += 1.0f;
    if (!flag3 && !flag4)
        proj->local_ai[0] = 0.0f;

    flag6 = proj->velocity.y == 0.0f;
    num2 = 0;
    if (!flag6)
        num2 = 10;
    if (flag5)
        num2 = 100;

    proj->local_ai[1] = math_helper_lerp(proj->local_ai[1], (float)num2, 0.2f);
    num3 = utils_remap(proj->local_ai[0], 0.0f, 5.0f, 0.0f, 1.0f)
        * utils_remap(proj->local_ai[0], 5.0f, 15.0f, 1.0f, 0.0f);
    num4 = utils_clamp(math_helper_max(
                           utils_remap(proj->local_ai[1], 0.0f, 100.0f, 0.0f, 25.0f),
                           num3 * 12.0f),
                       0.0f, 100.0f);

    /* Projectile.cs 28882-28892. GetActiveSound is null under dedServ.
     * PlayTrackedLoopedSound is the TML stub (SlotId.Invalid). */
    if (num4 != 0.0f)
        proj->local_ai[2] = slot_id_invalid_float();

    num5 = 0.15f;
    if (flag6) {
        proj->rotation = wrap_angle(proj->rotation) * 0.7f;
        proj->velocity.x *= 0.97f;
        if (flag5) {
            float ang = proj->rotation - k_pi() / 2.0f;
            tr_tick_vec2_t vector;
            vector.x = (float)cos((double)ang);
            vector.y = (float)sin((double)ang);
            proj->velocity.x += vector.x * 0.5f;
            proj->velocity.y += vector.y * 0.5f;
            num5 = 0.05f;
        }
    } else {
        num6 = k_pi() / 15.0f;
        num6 = utils_remap(proj->local_ai[0], 0.0f, 10.0f, num6 * 0.1f, num6);
        /* Utils.ToInt: 1 if true, 0 if false. Utils.cs 1134-1138. */
        num7 = (flag4 ? 1 : 0) - (flag3 ? 1 : 0);
        proj->rotation += (float)num7 * num6;
        if (flag5) {
            float ang = proj->rotation - k_pi() / 2.0f;
            tr_tick_vec2_t vector2;
            vector2.x = (float)cos((double)ang);
            vector2.y = (float)sin((double)ang);
            proj->velocity.x *= 0.97f;
            proj->velocity.x += vector2.x * 0.5f;
            proj->velocity.y += vector2.y * 0.5f;
        }
    }

    proj->velocity.y += num5;
    proj->ai[1] = proj->rotation;
    if (!flag5 && proj->velocity.y > 12.0f)
        proj->velocity.y *= 0.95f;

    {
        float len = vec_len(proj->velocity);
        if (len > 16.0f) {
            float s = 16.0f / len;
            proj->velocity.x *= s;
            proj->velocity.y *= s;
        }
    }

    {
        /* Lighting.AddLight(Center, Vector3.One * 0.3). Projectile.cs 28924. */
        int lrc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.3f, 0.3f, 0.3f);
        if (lrc != TR_TICK_OK)
            return lrc;
    }
    proj->time_left = 2;

    if (!flag6) {
        tr_collision_ctx_t ctx;
        tr_vec2_t vector3;
        tr_vec2_t vector4;
        float num8;
        int32_t num9;
        int32_t num10;
        int32_t i;

        /* Projectile.cs 28926-28950. Three 16px TileCollision probes. */
        fill_ctx(sim, &ctx);
        vector3.x = proj->position.x;
        vector3.y = proj->position.y;
        num8 = 0.0f;
        num9 = 3;
        num10 = 16 * num9;
        vector4.x = 0.0f;
        vector4.y = 16.0f;
        for (i = 0; i < num9; i++) {
            tr_vec2_t pos;
            tr_vec2_t hit;
            pos.x = vector3.x + vector4.x * (float)i;
            pos.y = vector3.y + vector4.y * (float)i;
            hit = tr_collision_tile_collision(&ctx, pos, vector4, proj->width,
                                              proj->height, 0, 0, 1);
            num8 += hit.y;
            if (hit.x != vector4.x || hit.y != vector4.y)
                break;
        }
        if (num8 != (float)num10) {
            /* Landing dust. Projectile.cs 28939-28950. */
            int32_t j;

            for (j = 0; j < 2; j++) {
                float px, py, a, vx, vy;
                int32_t dtype, ds = 6000;

                if ((float)tr_rng_next_double(&sim->main_rand, 28941u) < 0.66f)
                    continue;
                px = vector3.x + 0.0f + (float)proj->width / 2.0f;
                py = vector3.y + num8 + (float)proj->height;
                /* NextVector2CircularEdge(2.5, 1) * 0.5. Utils.cs 762-764. */
                a = 0.0f + 6.2831855f * (float)tr_rng_next_double(&sim->main_rand, 28943u);
                vx = (float)cos((double)a) * 2.5f * 0.5f;
                vy = (float)sin((double)a) * 1.0f * 0.5f;
                if (vy > 0.0f)
                    vy *= -1.0f;
                dtype = tr_rng_next_max(&sim->main_rand, 2, 28947u) == 0 ? 31 : 16;
                rc = tr_npc_dust_new(sim, px, py, 0, 0, dtype, 0.0f, 0.0f, 127, 0, 0, 0, 0, 1.0f,
                                     &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* Projectile.cs 28953-28954. netMode is 0; CheckSection skipped. */
    return TR_TICK_OK;
}
