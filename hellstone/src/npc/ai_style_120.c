/* Exact port of NPC.AI_120_HallowBoss.
 * Oracle: NPC.cs 32028-32030 / 34066-34929. Census ai_styles.json style=120.
 * Types: 636 Empress of Light. Unknown types fail closed.
 * Fixtures reach spawn-in (ai[0]==0 first tick), hover DashTo (ai[0]==1),
 * and the case-1 tick that writes the first attack. Other attacks, enrage,
 * and despawn stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style120_types[] = {
    636
};

int tr_npc_style120_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style120_types) / sizeof(k_style120_types[0]); i++) {
        if (k_style120_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. Classic fixtures are game_mode 0. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center.X. Entity.cs 75-78. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. Vector2.cs 387-390. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. Vector2.cs 712-717. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * val;
    *out_y = y * val;
}

static void vec2_safe_normalize(float x, float y, float def_x, float def_y,
                                float *out_x, float *out_y)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    if ((x == 0.0f && y == 0.0f) || vec2_has_nans(x, y)) {
        *out_x = def_x;
        *out_y = def_y;
        return;
    }
    vec2_normalize(x, y, out_x, out_y);
}

static float math_clamp(float value, float min, float max)
{
    /* MathHelper.Clamp. MathHelper.cs 150-160. */
    value = (value > max) ? max : value;
    value = (value < min) ? min : value;
    return value;
}

static int32_t clamp_i32(int32_t value, int32_t lo, int32_t hi)
{
    /* Utils.Clamp<T>. Utils.cs 116-125. */
    if (value > hi)
        return hi;
    if (value < lo)
        return lo;
    return value;
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue. Utils.cs 198-217. */
    if (clamped) {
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
    }
    return (t - from) / (to - from);
}

static float math_lerp(float value1, float value2, float amount)
{
    /* MathHelper.Lerp. MathHelper.cs 235-238. */
    return value1 + (value2 - value1) * amount;
}

static void set_opacity(tr_tick_npc_t *npc, float value)
{
    /* NPC.Opacity setter. NPC.cs 937-943. */
    npc->alpha = tr_f32_to_i32(math_clamp((1.0f - value) * 255.0f, 0.0f, 255.0f));
}

static int is_phase2(const tr_tick_npc_t *npc)
{
    /* AI_120_HallowBoss_IsInPhase2. NPC.cs 33941-33947. */
    if (npc->ai[3] != 1.0f)
        return npc->ai[3] == 3.0f;
    return 1;
}

static int is_genuinely_enraged(const tr_tick_npc_t *npc)
{
    /* AI_120_HallowBoss_IsGenuinelyEnraged. NPC.cs 33949-33955. */
    if (npc->ai[3] != 2.0f)
        return npc->ai[3] == 3.0f;
    return 1;
}

static int should_empress_be_enraged(tr_tick_sim_t *sim)
{
    /* ShouldEmpressBeEnraged. NPC.cs 34040-34063. */
    if (sim->world.remix_world)
        return -1;
    return sim->world.day_time ? 1 : 0;
}

static int has_valid_player_target(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    int32_t ti;
    tr_tick_player_t *pl;

    /* NPC.HasValidTarget / HasPlayerTarget. NPC.cs 795-815. */
    if (npc->target < 0 || npc->target >= 255)
        return 0;
    ti = npc->target;
    if (ti >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    pl = &sim->players[ti];
    if (!pl->active || pl->dead || pl->ghost)
        return 0;
    return 1;
}

static int get_aimed_player_center(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                   float *out_x, float *out_y, int *out_valid)
{
    tr_tick_player_t *pl;
    int32_t ti;

    /* GetTargetData Player. NPC.cs 983-991 / NPCAimedTarget.cs 15-17, 31-37. */
    *out_valid = 0;
    if (npc->target >= 300)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_120 NPC target GetTargetData NPC.cs 988");
    if (!has_valid_player_target(sim, npc))
        return TR_TICK_OK;
    ti = npc->target;
    pl = &sim->players[ti];
    /* NPCAimedTarget.Center = Position + Size / 2f. NPCAimedTarget.cs 17-19.
     * FNA Vector2 / float uses 1/divider. Vector2.cs 1171-1176. */
    *out_x = pl->position.x + (float)pl->width * 0.5f;
    *out_y = pl->position.y + (float)pl->height * 0.5f;
    *out_valid = 1;
    return TR_TICK_OK;
}

static void dash_to(tr_tick_npc_t *npc, float target_x, float target_y)
{
    float cx;
    float cy;
    float vx;
    float vy;
    float len;
    float lerp;
    float num;
    float nx;
    float ny;
    float a_x;
    float a_y;
    float b_x;
    float b_y;
    float factor;

    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    /* DirectionTo is discarded. NPC.cs 34933 / Entity.cs 181. */
    target_y += -300.0f;
    /* Entity.Distance. Entity uses Vector2.Distance(Center, other). */
    if (vec2_dist(cx, cy, target_x, target_y) > 200.0f) {
        vec2_normalize(target_x - cx, target_y - cy, &nx, &ny);
        target_x -= nx * 100.0f;
        target_y -= ny * 100.0f;
    }
    vx = target_x - cx;
    vy = target_y - cy;
    len = vec2_len(vx, vy);
    lerp = get_lerp_value(100.0f, 600.0f, len, 1);
    num = vec2_len(vx, vy);
    if (num > 18.0f)
        num = 18.0f;
    vec2_safe_normalize(vx, vy, 0.0f, 0.0f, &nx, &ny);
    a_x = nx * num;
    a_y = ny * num;
    factor = 1.0f / 6.0f;
    b_x = vx * factor;
    b_y = vy * factor;
    npc->velocity.x = math_lerp(a_x, b_x, lerp);
    npc->velocity.y = math_lerp(a_y, b_y, lerp);
}

static int spawn_type874(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t slot;
    tr_tick_projectile_t *proj;
    int rc;
    float ox;
    float oy;

    ox = npc_center_x(npc);
    oy = npc_center_y(npc) + -80.0f;
    /* Projectile.NewProjectile type 874. NPC.cs 34137.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 73997.
     * NPCtoBanner(636) is 0. Item.cs 2636-2640. */
    rc = tr_projectile_new(sim, ox, oy, 0.0f, 0.0f, 874, 0, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_120 NewProjectile slot %d NPC.cs 34137",
                                (int)slot);
    proj = &sim->projectiles[slot];
    proj->original_damage = proj->damage;
    proj->banner_id_to_respond_to = 0;
    return TR_TICK_OK;
}

static int select_phase1_attack(int32_t num35)
{
    /* NPC.cs 34211-34253. */
    int32_t num36 = 2;
    int32_t num37 = 0;
    int32_t num38 = num37++;
    int32_t num39 = num37++;
    int32_t num40 = num37++;
    int32_t num41 = num37++;
    int32_t num42 = num37++;
    int32_t num43 = num37++;
    int32_t num44 = num37++;
    int32_t num45 = num37++;
    int32_t num46 = num37++;
    int32_t num47 = num37++;

    if (num35 % num37 == num38)
        num36 = 2;
    if (num35 % num37 == num39)
        num36 = 8;
    if (num35 % num37 == num40)
        num36 = 6;
    if (num35 % num37 == num41)
        num36 = 8;
    if (num35 % num37 == num42)
        num36 = 5;
    if (num35 % num37 == num43)
        num36 = 2;
    if (num35 % num37 == num44)
        num36 = 8;
    if (num35 % num37 == num45)
        num36 = 4;
    if (num35 % num37 == num46)
        num36 = 8;
    if (num35 % num37 == num47)
        num36 = 5;
    return num36;
}

int tr_npc_ai_style_120(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num4 = 6400.0f;
    int flag;
    int flag2;
    int flag4;
    int flag5 = 1;
    int flag6 = 1;
    int32_t ai0;
    int enrage;
    float num16;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_120 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_120 has no checkpoint");
    if (!tr_npc_style120_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=120 NPC.cs 34066",
                                (int)npc->type);

    flag = is_phase2(npc);
    flag2 = expert_mode(sim);
    enrage = should_empress_be_enraged(sim);
    if (enrage < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented remix ShouldEmpressBeEnraged NPC.cs 34042");
    flag4 = enrage;
    if (flag4)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Empress enrage NPC.cs 34086");
    if (npc->life == npc->life_max && flag4 && !is_genuinely_enraged(npc))
        npc->ai[3] += 2.0f;

    /* GetAttackDamage_ForProjectiles locals are unused until an attack case
     * that this lane does not fixture. NPC.cs 34109-34113. */
    num16 = flag2 ? 0.3f : 1.0f;

    ai0 = tr_f32_to_i32(npc->ai[0]);
    switch (ai0) {
    case 0:
        if (npc->ai[1] == 0.0f) {
            npc->velocity.x = 0.0f;
            npc->velocity.y = 5.0f;
            if (sim->world.net_mode == 1)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented client NewProjectile NPC.cs 34136");
            rc = spawn_type874(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* SoundEngine.PlaySound at ai[1]==10 is a TML no-op. SoundEngine.TML.cs 36-38. */
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
        if (npc->ai[1] > 10.0f && npc->ai[1] < 150.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented spawn-in dust RNG NPC.cs 34142");
        npc->ai[1] += 1.0f;
        flag5 = 0;
        flag6 = 0;
        set_opacity(npc, math_clamp(npc->ai[1] / 180.0f, 0.0f, 1.0f));
        if (npc->ai[1] >= 180.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented spawn-in complete NPC.cs 34166");
        break;
    case 1: {
        float num34 = flag ? 20.0f : 45.0f;
        float tgt_x;
        float tgt_y;
        int32_t num35;
        int32_t num36;
        int valid;
        int flag12;

        if (sim->world.get_good_world)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented getGoodWorld hover NPC.cs 34178");
        if (npc->ai[1] <= 10.0f) {
            if (npc->ai[1] == 0.0f) {
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = get_aimed_player_center(sim, npc, &tgt_x, &tgt_y, &valid);
            if (rc != TR_TICK_OK)
                return rc;
            if (!valid)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Empress despawn Invalid NPC.cs 34186");
            dash_to(npc, tgt_x, tgt_y);
            npc->net_update = 1;
        }
        if (vec2_len(npc->velocity.x, npc->velocity.y) > 16.0f
            && npc->ai[1] > 10.0f) {
            float factor = 1.0f / 2.0f;
            npc->velocity.x *= factor;
            npc->velocity.y *= factor;
        }
        npc->velocity.x *= 0.92f;
        npc->velocity.y *= 0.92f;
        npc->ai[1] += 1.0f;
        if (!(npc->ai[1] >= num34))
            break;

        num35 = tr_f32_to_i32(npc->ai[2]);
        num36 = 2;
        if (flag)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Empress phase 2 attacks NPC.cs 34256");
        num36 = select_phase1_attack(num35);
        if ((float)npc->life / (float)npc->life_max <= 0.5f)
            num36 = 10;

        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        rc = get_aimed_player_center(sim, npc, &tgt_x, &tgt_y, &valid);
        if (rc != TR_TICK_OK)
            return rc;
        flag12 = 0;
        if (is_genuinely_enraged(npc))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Empress genuinely enraged NPC.cs 34307");
        if (!valid || vec2_dist(npc_center_x(npc), npc_center_y(npc),
                                tgt_x, tgt_y) > num4 || flag12)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Empress despawn attack NPC.cs 34315");
        if (num36 == 8 && tgt_x > npc_center_x(npc))
            num36 = 9;
        if (flag2 && num36 != 5 && num36 != 12)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented expert hover velocity NPC.cs 34321");
        npc->ai[0] = (float)num36;
        npc->ai[1] = 0.0f;
        npc->ai[2] += 1.0f;
        npc->net_update = 1;
        break;
    }
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_120 ai[0]=%d NPC.cs 34132",
                                (int)ai0);
    }

    npc->dont_take_damage = flag6 ? 0 : 1;
    if (expert_mode(sim))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented expert GetAttackDamage_ScaledByStrength NPC.cs 1168");
    npc->damage = tr_f32_to_i32((float)npc->def_damage * num16
                                * 1.0f * npc->strength_multiplier);
    if (flag4)
        npc->damage = 9999;
    if (flag)
        npc->defense = tr_f32_to_i32((float)npc->def_defense * 1.2f);
    else
        npc->defense = npc->def_defense;
    npc->local_ai[0] += 1.0f;
    if (npc->local_ai[0] >= 44.0f)
        npc->local_ai[0] = 0.0f;
    if (flag5)
        npc->alpha = clamp_i32(npc->alpha - 5, 0, 255);
    /* Lighting.AddLight is presentation. NPC.cs 34928. */
    return TR_TICK_OK;
}

int tr_npc_find_frame_style120(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 636. NPC.cs 50795-50797. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (npc->type != 636) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-120 type NPC.cs 50795");
    }
    npc->frame.y = is_phase2(npc) ? num : 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
