/* Exact port of the inline aiStyle 78 body (Moon Lord Hand).
 * Oracle: NPC.cs 27029-27464. Census ai_styles.json style=78 type 397.
 * InitializeMoonLordAttacks (NPC.cs 994-1105) is a static table rewrite with
 * no RNG; the result is hardcoded. SoundEngine and dust are presentation
 * under dedServ. Projectile spawns, HitEffect on a missing core, enrage
 * (ai[0]==-2), phaser (ai[0]==3), and the death-eye sweep (ai[0]==2 shot
 * sites) stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"

#include <math.h>

static const int32_t k_style78_types[] = {
    397
};

/* MoonLordAttacksArray after InitializeMoonLordAttacks. NPC.cs 1013-1102.
 * Layout [coreAi2][arm][kind][slot]: kind 0 is attack id, kind 1 is duration.
 * Arm 0 is the left hand (ai[2]==0), arm 1 is the right hand (ai[2]==1). */
static const int k_moon_lord_attacks[3][3][2][5] = {
    {
        { { 0, 1, 2, 0, 3 }, { 50, 70, 330, 60, 90 } },
        { { 1, 0, 3, 0, 2 }, { 70, 50, 90, 60, 330 } },
        { { 3, 0, 2, 3, 1 }, { 180, 30, 435, 180, 375 } }
    },
    {
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } },
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } },
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } }
    },
    {
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } },
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } },
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } }
    }
};

int tr_npc_style78_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style78_types) / sizeof(k_style78_types[0]); i++) {
        if (k_style78_types[i] == type)
            return 1;
    }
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

static void set_center(tr_tick_npc_t *npc, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-81. */
    npc->position.x = cx - (float)(npc->width / 2);
    npc->position.y = cy - (float)(npc->height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static int vec2_is_zero(float x, float y)
{
    return x == 0.0f && y == 0.0f;
}

static void vec2_normalize(float *x, float *y)
{
    /* Vector2.Normalize: multiply by 1/Length. FNA Vector2.cs 198-203. */
    float val = 1.0f / vec2_len(*x, *y);
    *x *= val;
    *y *= val;
}

static void simple_fly_movement(tr_tick_npc_t *npc, float dx, float dy,
                                float move_speed)
{
    /* NPC.SimpleFlyMovement. NPC.cs 58701-58724. */
    if (npc->velocity.x < dx) {
        npc->velocity.x += move_speed;
        if (npc->velocity.x < 0.0f && dx > 0.0f)
            npc->velocity.x += move_speed;
    } else if (npc->velocity.x > dx) {
        npc->velocity.x -= move_speed;
        if (npc->velocity.x > 0.0f && dx < 0.0f)
            npc->velocity.x -= move_speed;
    }
    if (npc->velocity.y < dy) {
        npc->velocity.y += move_speed;
        if (npc->velocity.y < 0.0f && dy > 0.0f)
            npc->velocity.y += move_speed;
    } else if (npc->velocity.y > dy) {
        npc->velocity.y -= move_speed;
        if (npc->velocity.y > 0.0f && dy < 0.0f)
            npc->velocity.y -= move_speed;
    }
}

static float vec2_lerp(float a, float b, float t)
{
    /* Vector2.Lerp / MathHelper.Lerp component. */
    return a + (b - a) * t;
}

static float fclamp(float v, float lo, float hi)
{
    /* MathHelper.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static float to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static const tr_tick_npc_t *parent_npc(const tr_tick_sim_t *sim, float ai3)
{
    int32_t i;

    i = tr_f32_to_i32(ai3);
    if (i < 0 || i >= 200 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    if (i >= sim->npc_count)
        return NULL;
    return &sim->npcs[i];
}

static int parent_is_core(const tr_tick_npc_t *parent)
{
    return parent && parent->active && parent->type == 398;
}

static int attack_at(int core_ai2, int arm, int kind, int slot)
{
    if (core_ai2 < 0 || core_ai2 > 2)
        core_ai2 = 0;
    if (arm < 0 || arm > 2)
        arm = 0;
    if (kind < 0 || kind > 1)
        kind = 0;
    if (slot < 0 || slot > 4)
        slot = 0;
    return k_moon_lord_attacks[core_ai2][arm][kind][slot];
}

static int fly_to_hover(tr_tick_npc_t *npc, float target_x, float target_y)
{
    float dx;
    float dy;
    float old_vx;
    float old_vy;

    /* NPC.cs 27107-27118 and 27089-27099. */
    dx = target_x - npc_center_x(npc);
    dy = target_y - npc_center_y(npc);
    if (vec2_len(dx, dy) > 20.0f) {
        vec2_normalize(&dx, &dy);
        dx *= 6.0f;
        dy *= 6.0f;
        old_vx = npc->velocity.x;
        old_vy = npc->velocity.y;
        if (!vec2_is_zero(dx, dy))
            simple_fly_movement(npc, dx, dy, 0.3f);
        npc->velocity.x = vec2_lerp(old_vx, npc->velocity.x, 0.5f);
        npc->velocity.y = vec2_lerp(old_vy, npc->velocity.y, 0.5f);
    }
    return TR_TICK_OK;
}

static int pop_attached_projectiles(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    int32_t i;
    int32_t n;
    int32_t my;

    /* NPC.PopAllAttachedProjectilesAndTakeDamageForThem. NPC.cs 12330-12338. */
    my = sim->world.my_player;
    n = sim->projectile_count;
    if (n > 1000)
        n = 1000;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < n; i++) {
        const tr_tick_projectile_t *p = &sim->projectiles[i];
        if (!p->active)
            continue;
        if (p->owner != my)
            continue;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented PopAllAttachedProjectiles NPC.cs 12335");
    }
    (void)npc;
    return TR_TICK_OK;
}

static int ai_attack_eye(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         float num1219, float num1218, int *num1221)
{
    int num1227 = 7;
    int num1228 = 4;
    int span = num1227 * num1228;
    float local0;
    float ang;

    /* NPC.cs 27120-27153. */
    *num1221 = 0;
    if (num1219 >= (float)(span * 2)) {
        npc->local_ai[1] -= 0.07f;
        if (npc->local_ai[1] < 0.0f)
            npc->local_ai[1] = 0.0f;
        return TR_TICK_OK;
    }
    if (num1219 >= (float)span) {
        npc->local_ai[1] += 0.05f;
        if (npc->local_ai[1] > 0.75f)
            npc->local_ai[1] = 0.75f;
        ang = (float)3.14159265358979323846 * 2.0f
            * (float)fmod((double)num1219, (double)span) / (float)span
            - (float)3.14159265358979323846 / 2.0f;
        local0 = to_rotation((float)cos((double)ang) * 30.0f,
                             (float)sin((double)ang) * 66.0f);
        npc->local_ai[0] = local0;
        if (fmod((double)num1219, (double)num1228) == 0.0) {
            (void)num1218;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented NewProjectile 452 NPC.cs 27142");
        }
        return TR_TICK_OK;
    }
    npc->local_ai[1] += 0.02f;
    if (npc->local_ai[1] > 0.75f)
        npc->local_ai[1] = 0.75f;
    ang = (float)3.14159265358979323846 * 2.0f
        * (float)fmod((double)num1219, (double)span) / (float)span
        - (float)3.14159265358979323846 / 2.0f;
    npc->local_ai[0] = to_rotation((float)cos((double)ang) * 30.0f,
                                   (float)sin((double)ang) * 66.0f);
    return TR_TICK_OK;
}

int tr_npc_ai_style_078(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const tr_tick_npc_t *parent;
    int flag79;
    float num1218;
    float num1219 = 0.0f;
    int num1221 = 0;
    int rc;
    int flag80 = 1;
    float pcx;
    float pcy;
    int num1236;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_078 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_078 has no checkpoint");
    if (!tr_npc_style78_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=78 NPC.cs 27029",
                                (int)npc->type);

    /* InitializeMoonLordAttacks. NPC.cs 27030 / 994-1105. No RNG. */

    parent = parent_npc(sim, npc->ai[3]);
    if (!parent_is_core(parent)) {
        /* NPC.cs 27031-27035. HitEffect stays fail-closed. */
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented missing-core HitEffect NPC.cs 27033");
    }

    flag79 = (npc->ai[2] == 0.0f) ? 1 : 0;
    /* -flag79.ToDirectionInt. NPC.cs 27038. */
    num1218 = flag79 ? -1.0f : 1.0f;
    npc->sprite_direction = tr_f32_to_i32(num1218);

    if (npc->frame_counter == 19.0 && !npc->dont_take_damage) {
        rc = pop_attached_projectiles(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    npc->dont_take_damage = (npc->frame_counter >= 21.0) ? 1 : 0;

    if (npc->ai[0] != -2.0f) {
        float num1222 = npc->ai[0];
        int num1223;
        int num1224;
        int num1225 = 0;
        int num1226 = 0;
        float num1220;

        /* NPC.cs 27049-27074. */
        npc->ai[1] += 1.0f;
        num1223 = tr_f32_to_i32(parent->ai[2]);
        num1224 = flag79 ? 0 : 1;
        for (; num1225 < 5; num1225++) {
            num1220 = (float)attack_at(num1223, num1224, 1, num1225);
            if (!(num1220 + (float)num1226 <= npc->ai[1]))
                break;
            num1226 += tr_f32_to_i32(num1220);
        }
        if (num1225 == 5) {
            num1225 = 0;
            npc->ai[1] = 0.0f;
            num1220 = (float)attack_at(num1223, num1224, 1, num1225);
            num1226 = 0;
        }
        npc->ai[0] = (float)attack_at(num1223, num1224, 0, num1225);
        num1219 = (float)(tr_f32_to_i32(npc->ai[1]) - num1226);
        if (npc->ai[0] != num1222)
            npc->net_update = 1;
    }

    if (npc->ai[0] == -2.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Moon Lord hand enrage NPC.cs 27077");
    }
    if (npc->ai[0] == 0.0f) {
        /* NPC.cs 27101-27118. */
        num1221 = 3;
        npc->local_ai[1] -= 0.05f;
        if (npc->local_ai[1] < 0.0f)
            npc->local_ai[1] = 0.0f;
        pcx = npc_center_x(parent);
        pcy = npc_center_y(parent);
        rc = fly_to_hover(npc, pcx + 350.0f * num1218, pcy - 100.0f);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 1.0f) {
        rc = ai_attack_eye(sim, npc, num1219, num1218, &num1221);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 2.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Moon Lord hand death-eye NPC.cs 27154");
    } else if (npc->ai[0] == 3.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Moon Lord hand phaser NPC.cs 27239");
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Moon Lord hand ai[0]=%g NPC.cs 27077",
                                (double)npc->ai[0]);
    }

    if (flag80) {
        float vector193x;
        float vector193y;
        float minx;
        float miny;
        float maxx;
        float maxy;
        float tmp;
        float wantx;
        float wanty;
        float clx;
        float cly;

        /* NPC.cs 27261-27275. */
        pcx = npc_center_x(parent);
        pcy = npc_center_y(parent);
        vector193x = 220.0f * num1218 + pcx;
        vector193y = -60.0f + pcy;
        minx = vector193x + num1218 * 110.0f;
        miny = vector193y - 150.0f;
        maxx = minx + num1218 * 370.0f;
        maxy = miny + 150.0f;
        if (minx > maxx) {
            tmp = minx;
            minx = maxx;
            maxx = tmp;
        }
        if (miny > maxy) {
            tmp = miny;
            miny = maxy;
            maxy = tmp;
        }
        wantx = npc_center_x(npc) + npc->velocity.x;
        wanty = npc_center_y(npc) + npc->velocity.y;
        clx = fclamp(wantx, minx, maxx);
        cly = fclamp(wanty, miny, maxy);
        if (clx != wantx || cly != wanty)
            set_center(npc, clx - npc->velocity.x, cly - npc->velocity.y);
    }

    num1236 = num1221 * 7;
    if ((double)num1236 > npc->frame_counter)
        npc->frame_counter += 1.0;
    if ((double)num1236 < npc->frame_counter)
        npc->frame_counter -= 1.0;
    if (npc->frame_counter < 0.0)
        npc->frame_counter = 0.0;
    if (npc->frame_counter > 21.0)
        npc->frame_counter = 21.0;

    /* num1237 is always 0. NPC.cs 27290-27292. switch is a no-op. */
    return TR_TICK_OK;
}

int tr_npc_find_frame_style78(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num48;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 397. NPC.cs 54689-54693. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style78_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-78 type NPC.cs 54689");
    }
    num48 = tr_f64_to_i32(npc->frame_counter) / 7;
    npc->frame.y = num * num48;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
