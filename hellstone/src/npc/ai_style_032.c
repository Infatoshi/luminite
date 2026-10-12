/* Exact port of the inline aiStyle 32 body (Skeletron Prime head).
 * Oracle: NPC.cs 19221-19470. Census ai_styles.json style=32.
 * Type 127 Skeletron Prime. Unknown types fail closed.
 * Fixtures reach first-tick limb NewNPC (types 128-131), hover, the
 * player on the other side, the ai[2] 600 flip into spin, and one
 * spin tick. Mech-queen, expert-only distance ramps, daytime enrage
 * chase, and despawn stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"

#include <math.h>

static const int32_t k_style32_types[] = {
    127
};

static const float k_pi = (float)3.14159265358979323846;

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, k_pi * 2.0f);
    if (angle <= -k_pi)
        return angle + k_pi * 2.0f;
    if (angle > k_pi)
        return angle - k_pi * 2.0f;
    return angle;
}

static float angle_lerp(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1160. */
    float angle, num;

    if (target < cur) {
        num = target + k_pi * 2.0f;
        angle = (num - cur > cur - target) ? cur + (target - cur) * amount
                                            : cur + (num - cur) * amount;
    } else {
        if (!(target > cur))
            return cur;
        num = target - k_pi * 2.0f;
        angle = (target - cur > cur - num) ? cur + (num - cur) * amount
                                            : cur + (target - cur) * amount;
    }
    return wrap_angle(angle);
}

static int any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.AnyNPCs NPC.cs 73327. */
    int32_t i;
    int32_t n = sim->npc_count;

    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}

static int find_first_npc(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.FindFirstNPC NPC.cs 73352-73360. */
    int32_t i;
    for (i = 0; i < 200 && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return i;
    }
    return -1;
}

int tr_npc_style32_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style32_types) / sizeof(k_style32_types[0]); i++) {
        if (k_style32_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    if (i >= sim->npc_count)
        return NULL;
    return &sim->npcs[i];
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    if (i >= sim->player_count)
        return NULL;
    return &sim->players[i];
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static int is_it_day(const tr_tick_sim_t *sim)
{
    /* Main.IsItDay. Main.cs 54525-54530. */
    if (sim->world.remix_world)
        return 0;
    return sim->world.day_time ? 1 : 0;
}

static int is_mech_queen_up(tr_tick_sim_t *sim)
{
    int32_t q;
    tr_tick_npc_t *head;

    /* NPC.IsMechQueenUp. NPC.cs 958-969. */
    q = sim->world.npc_mech_queen;
    if (q >= 0 && q < 200) {
        if (q < sim->npc_count && q < TR_TICK_SIM_NPC_CAP) {
            head = &sim->npcs[q];
            if (head->active && head->type == 127)
                return 1;
        }
        sim->world.npc_mech_queen = -1;
        return 0;
    }
    return 0;
}

static int player_dead_or_far(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                              int32_t ti)
{
    tr_tick_player_t *pl;

    /* NPC.cs 19256 / 19258. A missing player slot matches a default
     * Player at the origin (dead false, position 0). */
    pl = player_at(sim, ti);
    if (!pl) {
        if (fabsf(npc->position.x) > 6000.0f)
            return 1;
        if (fabsf(npc->position.y) > 6000.0f)
            return 1;
        return 0;
    }
    if (pl->dead)
        return 1;
    if (fabsf(npc->position.x - pl->position.x) > 6000.0f)
        return 1;
    if (fabsf(npc->position.y - pl->position.y) > 6000.0f)
        return 1;
    return 0;
}

static int spawn_limb(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type,
                      float ai0, float ai3, int32_t line)
{
    int32_t nx;
    int32_t ny;
    int32_t slot;
    int rc;
    tr_tick_npc_t *child;

    /* NPC.cs 19232-19253. X is (int)(position.X + (float)(width / 2)).
     * Y is (int)position.Y + height / 2. start = whoAmI. */
    nx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2));
    ny = tr_f32_to_i32(npc->position.y) + npc->height / 2;
    rc = tr_npc_new(sim, nx, ny, type, npc->who_am_i,
                    ai0, (float)npc->who_am_i, 0.0f, ai3, npc->target, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    child = npc_at(sim, slot);
    if (!child)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_032 NewNPC slot %d NPC.cs %d", slot, line);
    child->net_update = 1;
    return TR_TICK_OK;
}

int tr_npc_ai_style_032(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    tr_tick_player_t *pl;
    int32_t ti;
    float num496;
    float num497;
    float num498;
    float num499;
    int32_t num500;
    int32_t num501;
    float num502;
    int32_t num503;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_032 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_032 has no checkpoint");
    if (!tr_npc_style32_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=32 NPC.cs 19221",
                                (int)npc->type);

    /* NPC.cs 19223-19228. */
    npc->damage = npc->def_damage;
    npc->defense = npc->def_defense;
    if (npc->ai[3] != 0.0f)
        sim->world.npc_mech_queen = npc->who_am_i;
    npc->reflects_projectiles = 0;

    /* NPC.cs 19229-19254. Limb NewNPC on the first tick. */
    if (npc->ai[0] == 0.0f && sim->world.net_mode != 1) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[0] = 1.0f;
        rc = spawn_limb(sim, npc, 128, -1.0f, 0.0f, 19232);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spawn_limb(sim, npc, 129, 1.0f, 0.0f, 19237);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spawn_limb(sim, npc, 130, -1.0f, 150.0f, 19242);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spawn_limb(sim, npc, 131, 1.0f, 150.0f, 19248);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 19256-19260. */
    if (player_dead_or_far(sim, npc, npc->target)) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (player_dead_or_far(sim, npc, npc->target))
            npc->ai[1] = 3.0f;
    }

    /* NPC.cs 19262-19265. PlaySound is presentation under dedServ. */
    if (is_it_day(sim) && npc->ai[1] != 3.0f && npc->ai[1] != 2.0f) {
        npc->ai[1] = 2.0f;
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_032 missing player NPC.cs 19267");

    if (npc->ai[1] == 0.0f) {
        /* NPC.cs 19267-19336. Hover. */
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 600.0f) {
            npc->ai[2] = 0.0f;
            npc->ai[1] = 1.0f;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
            pl = player_at(sim, npc->target);
            if (!pl)
                pl = player_at(sim, 0);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_032 missing player NPC.cs 19272");
        }

        if (is_mech_queen_up(sim))
            /* NPC.cs 19276-19277. */
            npc->rotation = angle_lerp(npc->rotation, npc->velocity.x / 15.0f * 0.5f, 0.75f);
        else
            npc->rotation = npc->velocity.x / 15.0f;

        num496 = 0.1f;
        num497 = 2.0f;
        num498 = 0.1f;
        num499 = 8.0f;
        num500 = 200;
        num501 = 500;
        num502 = 0.0f;
        /* NPC.cs 19288. */
        num503 = (!(pl->position.x + (float)(pl->width / 2)
                    < npc->position.x + (float)(npc->width / 2))) ? 1 : -1;
        (void)num503;
        if (is_mech_queen_up(sim)) {
            /* NPC.cs 19293-19296. */
            num502 = -450.0f * (float)num503;
            num500 = 300;
            num501 = 350;
        }
        if (expert_mode(sim)) {
            num496 = 0.03f;
            num497 = 4.0f;
            num498 = 0.07f;
            num499 = 9.5f;
        }

        if (npc->position.y > pl->position.y - (float)num500) {
            if (npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.98f;
            npc->velocity.y -= num496;
            if (npc->velocity.y > num497)
                npc->velocity.y = num497;
        } else if (npc->position.y < pl->position.y - (float)num501) {
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.98f;
            npc->velocity.y += num496;
            if (npc->velocity.y < 0.0f - num497)
                npc->velocity.y = 0.0f - num497;
        }

        if (npc->position.x + (float)(npc->width / 2)
            > pl->position.x + (float)(pl->width / 2) + 100.0f + num502) {
            if (npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.98f;
            npc->velocity.x -= num498;
            if (npc->velocity.x > num499)
                npc->velocity.x = num499;
        }

        if (npc->position.x + (float)(npc->width / 2)
            < pl->position.x + (float)(pl->width / 2) - 100.0f + num502) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.98f;
            npc->velocity.x += num498;
            if (npc->velocity.x < 0.0f - num499)
                npc->velocity.x = 0.0f - num499;
        }
        return TR_TICK_OK;
    }

    if (npc->ai[1] == 1.0f) {
        float vector54_x;
        float vector54_y;
        float num504;
        float num505;
        float num506;
        float num507;

        /* NPC.cs 19337-19407. Spin. PlaySound at ai[2]==2 is presentation. */
        npc->defense *= 2;
        npc->damage *= 2;
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 400.0f) {
            npc->ai[2] = 0.0f;
            npc->ai[1] = 0.0f;
        }

        if (is_mech_queen_up(sim))
            /* NPC.cs 19349-19350. */
            npc->rotation = angle_lerp(npc->rotation, npc->velocity.x / 15.0f * 0.5f, 0.75f);
        else
            npc->rotation += (float)npc->direction * 0.3f;

        vector54_x = npc->position.x + (float)npc->width * 0.5f;
        vector54_y = npc->position.y + (float)npc->height * 0.5f;
        num504 = pl->position.x + (float)(pl->width / 2) - vector54_x;
        num505 = pl->position.y + (float)(pl->height / 2) - vector54_y;
        num506 = (float)sqrt((double)(num504 * num504 + num505 * num505));
        num507 = 2.0f;
        if (expert_mode(sim)) {
            /* NPC.cs 19359-19390 (critters lane). */
            static const float k_steps[10] = { 150.0f, 200.0f, 250.0f, 300.0f, 350.0f,
                                               400.0f, 450.0f, 500.0f, 550.0f, 600.0f };
            int k;
            num507 = 6.0f;
            for (k = 0; k < 10; k++) {
                if (num506 > k_steps[k])
                    num507 *= k == 0 ? 1.05f : 1.1f;
            }
        }
        if (is_mech_queen_up(sim)) {
            /* Main.npcsFoundForCheckActive[135]. NPC.cs 19392-19395. */
            float num508 = sim->world.npc_npcs_found_for_check_active[135] ? 0.6f : 0.75f;
            num507 *= num508;
        }
        num506 = num507 / num506;
        npc->velocity.x = num504 * num506;
        npc->velocity.y = num505 * num506;
        if (is_mech_queen_up(sim)) {
            /* NPC.cs 19400-19407. SafeNormalize(Vector2.Zero):
             * zero/NaN falls back to (0, 0). Utils.cs 1046-1052. */
            float cx = npc->position.x + (float)(npc->width / 2);
            float cy = npc->position.y + (float)(npc->height / 2);
            float num509 = (float)sqrt((double)
                ((pl->position.x + (float)(pl->width / 2) - cx)
                 * (pl->position.x + (float)(pl->width / 2) - cx)
                 + (pl->position.y + (float)(pl->height / 2) - cy)
                 * (pl->position.y + (float)(pl->height / 2) - cy)));
            if (num509 < 0.1f)
                num509 = 0.0f;
            if (num509 < num507) {
                float vx = npc->velocity.x;
                float vy = npc->velocity.y;
                float len = (float)sqrt((double)(vx * vx + vy * vy));
                if (vx != 0.0f || vy != 0.0f) {
                    npc->velocity.x = vx / len * num509;
                    npc->velocity.y = vy / len * num509;
                } else {
                    npc->velocity.x = 0.0f;
                    npc->velocity.y = 0.0f;
                }
            }
        }
        return TR_TICK_OK;
    }

    if (npc->ai[1] == 2.0f) {
        /* Daytime rage. NPC.cs 19409-19432 (critters lane). */
        float vx, vy, dx, dy, len, spd;
        npc->damage = 1000;
        npc->defense = 9999;
        if (is_mech_queen_up(sim))
            /* NPC.cs 19412-19413. */
            npc->rotation = angle_lerp(npc->rotation, npc->velocity.x / 15.0f * 0.5f, 0.75f);
        else
            npc->rotation += (float)npc->direction * 0.3f;
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        dx = pl->position.x + (float)(pl->width / 2) - vx;
        dy = pl->position.y + (float)(pl->height / 2) - vy;
        len = (float)sqrt((double)(dx * dx + dy * dy));
        spd = 10.0f;
        spd += len / 100.0f;
        if (spd < 8.0f)
            spd = 8.0f;
        if (spd > 32.0f)
            spd = 32.0f;
        len = spd / len;
        npc->velocity.x = dx * len;
        npc->velocity.y = dy * len;
        return TR_TICK_OK;
    }

    if (npc->ai[1] != 3.0f)
        return TR_TICK_OK;
    if (is_mech_queen_up(sim)) {
        /* NPC.cs 19437-19454. */
        int num514 = find_first_npc(sim, 125);
        if (num514 >= 0)
            tr_npc_encourage_despawn(&sim->npcs[num514], 5);
        num514 = find_first_npc(sim, 126);
        if (num514 >= 0)
            tr_npc_encourage_despawn(&sim->npcs[num514], 5);
        if (!any_npcs(sim, 125) && !any_npcs(sim, 126)) {
            num514 = find_first_npc(sim, 134);
            if (num514 >= 0) {
                int rc6 = tr_npc_transform(sim, &sim->npcs[num514], 136);
                if (rc6 != TR_TICK_OK)
                    return rc6;
            }
            tr_npc_encourage_despawn(npc, 5);
        }
        npc->velocity.y += 0.1f;
        if (npc->velocity.y < 0.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.x *= 0.95f;
        if (npc->velocity.y > 13.0f)
            npc->velocity.y = 13.0f;
    } else {
        /* Despawn drift. NPC.cs 19455-19467 (critters lane). */
        if (npc->time_left > 500)
            npc->time_left = 500;
        npc->despawn_encouraged = 1;
        npc->velocity.y += 0.1f;
        if (npc->velocity.y < 0.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.x *= 0.95f;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style32(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* VanillaFindFrame type 127. NPC.cs 56547-56576.
     * dedServ keeps frame height 1. NPC.cs 50537-50544. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style32_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-32 type NPC.cs 56547");
    }
    if (is_mech_queen_up(sim)) {
        if (npc->ai[1] == 0.0f) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter >= 12.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y / num >= 5)
                    npc->frame.y = num * 3;
            }
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 5;
        }
    } else if (npc->ai[1] == 0.0f) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 12.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y / num >= 2)
                npc->frame.y = 0;
        }
    } else {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 2;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
