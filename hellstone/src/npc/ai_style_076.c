/* Exact port of the inline aiStyle 76 body (Martian Saucer).
 * Oracle: NPC.cs 26299-26674. Census type 395.
 * Ported: part spawn, hover phases 0-5 and despawn (critters lane). The
 * parts-dead states ai[0] 1/2/3 stay fail-closed until a fixture kills
 * the saucer's parts.
 * SoundEngine.PlaySound is presentation under dedServ with no RNG. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style76_types[] = {
    395
};

int tr_npc_style76_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style76_types) / sizeof(k_style76_types[0]); i++) {
        if (k_style76_types[i] == type)
            return 1;
    }
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-78. width/2 is integer division. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    return &sim->npcs[i];
}

static int32_t math_sign_f32(float v)
{
    /* System.Math.Sign(float). */
    if (v > 0.0f)
        return 1;
    if (v < 0.0f)
        return -1;
    return 0;
}

static float vec2_length(float x, float y)
{
    /* FNA Vector2.Length. float mul then double sqrt. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float math_helper_lerp(float a, float b, float t)
{
    /* Microsoft.Xna.Framework.MathHelper.Lerp. */
    return a + (b - a) * t;
}

static int hover_phase(float ai3)
{
    /* NPC.cs 26375-26386 and 26393-26404. */
    if (ai3 >= 580.0f)
        return 0;
    if (ai3 >= 440.0f)
        return 5;
    if (ai3 >= 420.0f)
        return 4;
    if (ai3 >= 280.0f)
        return 3;
    if (ai3 >= 260.0f)
        return 2;
    if (ai3 >= 20.0f)
        return 1;
    return 0;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

/* Tile.nactive && tileSolid && !tileSolidTop. NPC.cs 26437. */
static int tile_nactive_solid(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;
    size_t id;

    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    type = (int32_t)w->tile_type[id];
    if (type < 0 || type >= 699)
        return -1;
    if (!sim->world.tile_solid[type])
        return 0;
    if (sim->world.tile_solid_top[type])
        return 0;
    return 1;
}

static int ground_scan(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, int32_t *out_tiles)
{
    /* NPC.cs 26434-26448. Center.X/16 then bottom Y/16, scan down. */
    int32_t num1160;
    int32_t num1161;
    int32_t num1162;
    int solid;

    num1160 = tr_f32_to_i32(npc_center_x(npc)) / 16;
    num1161 = tr_f32_to_i32(npc->position.y + (float)npc->height) / 16;
    num1162 = 0;
    solid = tile_nactive_solid(sim, num1160, num1161);
    if (solid < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented tileSolid type NPC.cs 26437");
    if (solid) {
        num1162 = 1;
    } else {
        for (; num1162 < 150 && num1161 + num1162 < sim->world.max_tiles_y; num1162++) {
            int32_t num1163 = num1161 + num1162;
            solid = tile_nactive_solid(sim, num1160, num1163);
            if (solid < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented tileSolid type NPC.cs 26443");
            if (solid) {
                num1162--;
                break;
            }
        }
    }
    *out_tiles = num1162;
    return TR_TICK_OK;
}

static int spawn_saucer_parts(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 26301-26328. netMode != 1, type 395, localAI[3]==0. */
    int32_t array4[4];
    int32_t num1149 = 0;
    int32_t cx_i;
    int32_t cy_i;
    int32_t num1150;
    int32_t slot;
    int32_t num1155;
    int rc;
    tr_tick_npc_t *child;

    cx_i = tr_f32_to_i32(npc_center_x(npc));
    cy_i = tr_f32_to_i32(npc_center_y(npc));
    npc->local_ai[3] = 1.0f;

    for (num1150 = 0; num1150 < 2; num1150++) {
        rc = tr_npc_new(sim, cx_i + num1150 * 300 - 150, cy_i, 393, npc->who_am_i,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP || slot >= 200)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_076 NewNPC turret slot %d NPC.cs 26307", slot);
        child = npc_at(sim, slot);
        if (!child)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_076 NewNPC turret slot %d NPC.cs 26307", slot);
        child->ai[1] = (float)num1150;
        child->net_update = 1;
        array4[num1149++] = slot;
    }

    for (num1150 = 0; num1150 < 2; num1150++) {
        rc = tr_npc_new(sim, cx_i + num1150 * 300 - 150, cy_i, 394, npc->who_am_i,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP || slot >= 200)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_076 NewNPC cannon slot %d NPC.cs 26313", slot);
        child = npc_at(sim, slot);
        if (!child)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_076 NewNPC cannon slot %d NPC.cs 26313", slot);
        child->ai[1] = (float)num1150;
        child->net_update = 1;
        array4[num1149++] = slot;
    }

    rc = tr_npc_new(sim, cx_i, cy_i, 392, npc->who_am_i,
                    0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP || slot >= 200)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_076 NewNPC core slot %d NPC.cs 26319", slot);
    child = npc_at(sim, slot);
    if (!child)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_076 NewNPC core slot %d NPC.cs 26319", slot);
    child->ai[0] = (float)npc->who_am_i;
    child->net_update = 1;
    for (num1155 = 0; num1155 < 4; num1155++) {
        tr_tick_npc_t *part = npc_at(sim, array4[num1155]);
        if (!part)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_076 part slot %d NPC.cs 26323", array4[num1155]);
        part->ai[0] = (float)npc->who_am_i;
    }
    for (num1155 = 0; num1155 < 4; num1155++)
        child->local_ai[num1155] = (float)array4[num1155];
    return TR_TICK_OK;
}

static int hover_ai0(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                     const tr_tick_player_t *player8, float center_x, float center_y)
{
    int num1158;
    int num1159;
    int rc;

    /* NPC.cs 26372-26553. */
    num1158 = hover_phase(npc->ai[3]);
    npc->ai[3] += 1.0f;
    if (npc->ai[3] >= 600.0f)
        npc->ai[3] = 0.0f;
    num1159 = num1158;
    num1158 = hover_phase(npc->ai[3]);
    if (num1158 != num1159) {
        if (num1158 == 0)
            npc->ai[2] = 0.0f;
        if (num1158 == 1) {
            float dx = player_center_x(player8) - center_x;
            npc->ai[2] = (math_sign_f32(dx) == 1) ? 1.0f : -1.0f;
        }
        if (num1158 == 2)
            npc->ai[2] = 0.0f;
        npc->net_update = 1;
    }

    if (num1158 == 0) {
        float dx;
        float dy;
        float len;

        if (npc->ai[2] == 0.0f)
            npc->ai[2] = (float)(-600 * math_sign_f32(center_x - player_center_x(player8)));
        /* player.Center + (ai[2], -250) - center. NPC.cs 26423. */
        dx = (player_center_x(player8) + npc->ai[2]) - center_x;
        dy = (player_center_y(player8) + (-250.0f)) - center_y;
        len = vec2_length(dx, dy);
        if (len < 50.0f) {
            npc->ai[3] = 19.0f;
        } else {
            float inv;
            float tx;
            float ty;
            inv = 1.0f / len;
            tx = (dx * inv) * 16.0f;
            ty = (dy * inv) * 16.0f;
            /* Vector2.Lerp(velocity, vector158 * 16, 0.1). X then Y. */
            npc->velocity.x = math_helper_lerp(npc->velocity.x, tx, 0.1f);
            npc->velocity.y = math_helper_lerp(npc->velocity.y, ty, 0.1f);
        }
        return TR_TICK_OK;
    }

    if (num1158 == 1) {
        int32_t num1162 = 0;
        float num1164;
        const float num1165 = 250.0f;

        rc = ground_scan(sim, npc, &num1162);
        if (rc != TR_TICK_OK)
            return rc;
        num1164 = (float)(num1162 * 16);
        if (num1164 < num1165) {
            float num1166 = -4.0f;
            if ((0.0f - num1166) > num1164)
                num1166 = 0.0f - num1164;
            npc->velocity.y = math_helper_lerp(npc->velocity.y, num1166, 0.05f);
        } else {
            npc->velocity.y *= 0.95f;
        }
        npc->velocity.x = 3.5f * npc->ai[2];
        return TR_TICK_OK;
    }

    if (num1158 == 2) {
        /* NPC.cs 26467-26500. */
        int32_t num1177 = 0;
        float dx, dy, len, num1179;
        if (npc->ai[2] == 0.0f)
            npc->ai[2] = (float)(300 * math_sign_f32(center_x - player_center_x(player8)));
        dx = (player_center_x(player8) + npc->ai[2]) - center_x;
        dy = (player_center_y(player8) + (-170.0f)) - center_y;
        rc = ground_scan(sim, npc, &num1177);
        if (rc != TR_TICK_OK)
            return rc;
        num1179 = (float)(num1177 * 16);
        if (num1179 < 170.0f)
            dy -= 170.0f - num1179;
        len = vec2_length(dx, dy);
        if (len < 70.0f) {
            npc->ai[3] = 279.0f;
        } else {
            float inv = 1.0f / len;
            npc->velocity.x = math_helper_lerp(npc->velocity.x, dx * inv * 20.0f, 0.1f);
            npc->velocity.y = math_helper_lerp(npc->velocity.y, dy * inv * 20.0f, 0.1f);
        }
    } else if (num1158 == 3) {
        /* NPC.cs 26501-26532. */
        const float num1167 = 0.85f;
        int32_t num1170 = 0;
        float num1172;
        rc = ground_scan(sim, npc, &num1170);
        if (rc != TR_TICK_OK)
            return rc;
        num1172 = (float)(num1170 * 16);
        if (num1172 < 170.0f) {
            float num1174 = -4.0f;
            if ((0.0f - num1174) > num1172)
                num1174 = 0.0f - num1172;
            npc->velocity.y = math_helper_lerp(npc->velocity.y, num1174, 0.05f);
        } else {
            npc->velocity.y *= num1167;
        }
        npc->velocity.x *= num1167;
    }
    if (num1158 == 4) {
        /* NPC.cs 26537-26546. */
        float dx = (player_center_x(player8) + 0.0f) - center_x;
        float dy = (player_center_y(player8) + (-250.0f)) - center_y;
        float len = vec2_length(dx, dy);
        if (len < 50.0f) {
            npc->ai[3] = 439.0f;
        } else {
            float inv = 1.0f / len;
            npc->velocity.x = math_helper_lerp(npc->velocity.x, dx * inv * 16.0f, 0.1f);
            npc->velocity.y = math_helper_lerp(npc->velocity.y, dy * inv * 16.0f, 0.1f);
        }
    } else if (num1158 == 5) {
        npc->velocity.x *= 0.85f; /* NPC.cs 26547-26549 */
        npc->velocity.y *= 0.85f;
    }
    return TR_TICK_OK;
}

static void clamp_in_world(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 26656-26673. */
    int flag72 = 0;
    float max_x;
    float max_y;

    if (npc->position.y < -100.0f)
        flag72 = 1;
    if (npc->position.x < -100.0f)
        flag72 = 1;
    if (npc->position.y > (float)(sim->world.max_tiles_y * 16 + 100))
        flag72 = 1;
    if (npc->position.x > (float)(sim->world.max_tiles_x * 16 + 100))
        flag72 = 1;
    if (!flag72)
        return;
    max_x = 100.0f + (float)sim->world.max_tiles_x * 16.0f;
    max_y = 100.0f + (float)sim->world.max_tiles_y * 16.0f;
    if (npc->position.x < -100.0f)
        npc->position.x = -100.0f;
    if (npc->position.x > max_x)
        npc->position.x = max_x;
    if (npc->position.y < -100.0f)
        npc->position.y = -100.0f;
    if (npc->position.y > max_y)
        npc->position.y = max_y;
    npc->active = 0;
    npc->net_update = 1;
}

int tr_npc_ai_style_076(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float center_x;
    float center_y;
    tr_tick_player_t *player8;
    int32_t target;
    int rc;
    const float num1157 = 5600.0f;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_076 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_076 has no checkpoint");
    if (!tr_npc_style76_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=76 NPC.cs 26300",
                                (int)npc->type);

    if (npc->local_ai[3] == 0.0f && sim->world.net_mode != 1 && npc->type == 395) {
        rc = spawn_saucer_parts(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->ai[0] == 3.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StrikeNPCNoInteraction AI_076 NPC.cs 26332");

    center_x = npc_center_x(npc);
    center_y = npc_center_y(npc);
    target = npc->target;
    player8 = player_at(sim, target);
    if (target < 0 || target == 255 || !player8 || player8->dead || !player8->active
        || vec2_length(player_center_x(player8) - center_x,
                       player_center_y(player8) - center_y) > num1157) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        player8 = player_at(sim, npc->target);
        npc->net_update = 1;
    }
    if (!player8)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_076 target player NPC.cs 26337");

    if ((player8->dead || !player8->active
         || vec2_length(player_center_x(player8) - center_x,
                        player_center_y(player8) - center_y) > num1157)
        && npc->ai[0] != 1.0f) {
        if (npc->ai[0] == 0.0f)
            npc->ai[0] = -1.0f;
        if (npc->ai[0] == 2.0f)
            npc->ai[0] = -2.0f;
        npc->net_update = 1;
    }

    if (npc->ai[0] == -1.0f || npc->ai[0] == -2.0f) {
        /* NPC.cs 26355-26370. */
        npc->velocity.y -= 0.4f;
        tr_npc_encourage_despawn(npc, 10);
        if (!player8->dead) {
            npc->time_left = 300;
            if (npc->ai[0] == -2.0f)
                npc->ai[0] = 2.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 0.0f) {
        rc = hover_ai0(sim, npc, player8, center_x, center_y);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 1.0f) {
        /* No fixture reaches the parts-dead wind-up yet. */
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_076 ai[0]==1 NPC.cs 26555");
    } else if (npc->ai[0] == 2.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_076 ai[0]==2 deathray NPC.cs 26579");
    }

    clamp_in_world(sim, npc);
    return TR_TICK_OK;
}

int tr_npc_find_frame_style76(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num159;
    int flag9;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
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
    if (!tr_npc_style76_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-76 type NPC.cs 54598");
    }
    /* VanillaFindFrame type 395. NPC.cs 54598-54615. */
    flag9 = (npc->ai[3] >= 20.0f && npc->ai[3] < 260.0f) ? 1 : 0;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 66.0)
        npc->frame_counter = 0.0;
    if (flag9) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 54.0 || npc->frame_counter < 36.0)
            npc->frame_counter = 36.0;
    }
    num159 = tr_f64_to_i32(npc->frame_counter) % 66;
    num159 /= 6;
    npc->frame.y = num * num159;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
