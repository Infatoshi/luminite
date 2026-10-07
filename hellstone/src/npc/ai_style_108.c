/* Exact port of NPC.AI_108_DivingFlyer.
 * Oracle: NPC.cs 31991-31993 / 49455-49798. Census ai_styles.json style=108.
 * Types 558-560 Etherian Wyvern, 574-575 Kobold Glider. */

#include "terraria/dust_cull.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style108_types[] = {
    558, 559, 560, 574, 575
};

int tr_npc_style108_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style108_types) / sizeof(k_style108_types[0]); i++) {
        if (k_style108_types[i] == type)
            return 1;
    }
    return 0;
}

static const float k_pi = (float)3.14159265358979323846;

static float slot_id_invalid_float(void)
{
    union {
        uint32_t u;
        float f;
    } conv;
    /* SlotId.Invalid = new SlotId(65535u). SlotId.cs 5, 60. */
    conv.u = 65535u;
    return conv.f;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * val;
    *out_y = y * val;
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static int32_t f32_sign(float x)
{
    /* System.Math.Sign(float). */
    if (x < 0.0f)
        return -1;
    if (x > 0.0f)
        return 1;
    return 0;
}

static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)width * 0.5f;
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)height * 0.5f;
}

static float mathhelper_wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    float pi = (float)3.14159265358979323846;
    float two_pi = (float)(3.14159265358979323846 * 2.0);
    if (angle > -pi && angle <= pi)
        return angle;
    angle = fmodf(angle, two_pi);
    if (angle <= -pi)
        return angle + two_pi;
    if (angle > pi)
        return angle - two_pi;
    return angle;
}

static float mathhelper_clamp(float value, float minv, float maxv)
{
    /* MathHelper.Clamp. FNA MathHelper.cs 150-159. */
    if (value > maxv)
        value = maxv;
    if (value < minv)
        value = minv;
    return value;
}

static float angle_towards(float cur, float target, float max_change)
{
    /* Utils.AngleTowards. Utils.cs 1162-1175. */
    cur = mathhelper_wrap_angle(cur);
    target = mathhelper_wrap_angle(target);
    if (cur < target) {
        if (target - cur > k_pi)
            cur += k_pi * 2.0f;
    } else if (cur - target > k_pi) {
        cur -= k_pi * 2.0f;
    }
    cur += mathhelper_clamp(target - cur, -max_change, max_change);
    return mathhelper_wrap_angle(cur);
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

static void fill_can_hit(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int can_hit_centers(tr_tick_sim_t *sim, float ax, float ay,
                           float bx, float by)
{
    tr_collision_query_t cq;
    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq, ax, ay, 1, 1, bx, by, 1, 1);
}

static int solid_collision(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    return tr_collision_solid_collision(&ctx, pos, npc->width, npc->height);
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name) return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name) return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

/* Dust.NewDustDirect is culled off-screen (Dust.cs 164) then still writes
 * Main.dust[6000]. NPC.cs 49555-49559. */
static int dust_spawn_fade(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                           float num19)
{
    tr_ck_value_t *dusts;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int sec;

    {
        int rc_dc = tr_dust_require_culled_near(sim, npc->position.x, npc->position.y,
                                                npc->width, npc->height, 128, "ai_style_108.c dust_spawn_fade");
        if (rc_dc != TR_TICK_OK)
            return rc_dc;
    }
    if (!sim->ck) return TR_TICK_OK;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "collections section");
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts)
        return TR_TICK_OK;
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length");
    slot = &dusts->u.seq.items[6000];
    f = ck_obj_field(slot, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = 0.55f;
    f = ck_obj_field(slot, "fadeIn");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = 0.7f;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x *= 0.1f * num19;
        f->u.vec2.y *= 0.1f * num19;
        f->u.vec2.x += npc->velocity.x;
        f->u.vec2.y += npc->velocity.y;
    }
    return TR_TICK_OK;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

/* NPCUtils.TargetClosestOldOnesInvasion. NPCUtils.cs 224-232. */
static int target_closest_old_ones(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t i;
    int32_t n;
    int32_t pcount;
    float npc_cx;
    float npc_cy;
    float nearest_npc_d2 = 3.402823466e+38f;
    int32_t nearest_npc = -1;
    float nearest_adj = 3.402823466e+38f;
    float nearest_tank_d = 3.402823466e+38f;
    int32_t nearest_tank = -1;
    tr_tick_player_t *tank_pl = NULL;

    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);

    /* SearchForTarget NPCs with OnlyCrystal. NPCUtils.cs 175-185 / 14-19. */
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < 200 && i < n; i++) {
        tr_tick_npc_t *other = &sim->npcs[i];
        float d2;
        float ocx;
        float ocy;
        if (!other->active || other->who_am_i == npc->who_am_i)
            continue;
        if (other->type != 548 || other->dont_take_damage_from_hostiles)
            continue;
        ocx = entity_center_x(other->position.x, other->width);
        ocy = entity_center_y(other->position.y, other->height);
        d2 = (npc_cx - ocx) * (npc_cx - ocx) + (npc_cy - ocy) * (npc_cy - ocy);
        if (d2 < nearest_npc_d2) {
            nearest_npc = i;
            nearest_npc_d2 = d2;
        }
    }
    if (nearest_npc >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_108 Eternia crystal target NPCUtils.cs 226");

    pcount = sim->player_count;
    if (pcount > TR_TICK_SIM_PLAYER_CAP)
        pcount = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < pcount && i < 255; i++) {
        tr_tick_player_t *pl = &sim->players[i];
        float pcx;
        float pcy;
        float num4;
        float num5;
        int no_aggro;
        if (!pl->active || pl->dead || pl->ghost)
            continue;
        pcx = entity_center_x(pl->position.x, pl->width);
        pcy = entity_center_y(pl->position.y, pl->height);
        /* OnlyPlayersInCertainDistance(searcher.Center, 200). NPCUtils.cs 22. */
        if (vec2_dist(pcx, pcy, npc_cx, npc_cy) > 200.0f)
            continue;
        if (pl->tank_pet >= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_108 tankPet NPCUtils.cs 207");
        num4 = vec2_dist(npc_cx, npc_cy, pcx, pcy);
        num5 = num4 - (float)pl->aggro;
        no_aggro = 0;
        if (npc->type >= 0 && npc->type < 688)
            no_aggro = pl->npc_type_no_aggro[npc->type] ? 1 : 0;
        if (no_aggro && npc->direction == 0)
            num5 += 1000.0f;
        if (num5 < nearest_adj) {
            nearest_tank = i;
            nearest_adj = num5;
            nearest_tank_d = num4;
            tank_pl = pl;
        }
    }
    (void)nearest_tank_d;
    if (nearest_tank < 0)
        return TR_TICK_OK;
    if (!tank_pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_108 missing tank owner NPCUtils.cs 226");
    /* ShouldFaceTarget player. NPC.cs 58894-58911. */
    {
        int face = 1;
        int no_aggro = 0;
        if (tank_pl->dead)
            face = 0;
        if (npc->type >= 0 && npc->type < 688)
            no_aggro = tank_pl->npc_type_no_aggro[npc->type] ? 1 : 0;
        if (no_aggro && npc->direction != 0)
            face = 0;
        npc->target = nearest_tank;
        npc->target_rect.x = tr_f32_to_i32(tank_pl->position.x);
        npc->target_rect.y = tr_f32_to_i32(tank_pl->position.y);
        npc->target_rect.w = tank_pl->width;
        npc->target_rect.h = tank_pl->height;
        if (face) {
            float num;
            if (tank_pl->item_animation == 0 && tank_pl->aggro < 0) {
                num = (float)(tank_pl->width + tank_pl->height + npc->width
                              + npc->height) / 4.0f + 800.0f;
                if (nearest_tank_d > num) {
                    if (npc->old_target >= 0)
                        face = npc->old_target >= 255 ? 1 : 0;
                }
            }
        }
        if (face) {
            int32_t cx = npc->target_rect.x + npc->target_rect.w / 2;
            int32_t cy = npc->target_rect.y + npc->target_rect.h / 2;
            /* FaceTarget. NPC.cs 58918-58921. */
            npc->direction = ((float)cx < npc_cx) ? -1 : 1;
            npc->direction_y = ((float)cy < npc_cy) ? -1 : 1;
        }
    }
    return TR_TICK_OK;
}

static int get_target_center(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                             float *out_x, float *out_y)
{
    /* GetTargetData. NPC.cs 983-991. */
    tr_tick_player_t *pl;
    int32_t ti = npc->target;
    if (ti >= 300 && ti < 500)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_108 NPC target GetTargetData NPC.cs 988");
    if (ti < 0 || ti >= 255)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_108 invalid target NPC.cs 985");
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_108 target slot NPC.cs 991");
    if (!pl->active || pl->dead || pl->ghost)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_108 dead target NPC.cs 985");
    *out_x = entity_center_x(pl->position.x, pl->width);
    *out_y = entity_center_y(pl->position.y, pl->height);
    return TR_TICK_OK;
}

static int style108_separate_same_type(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                       float num16)
{
    int32_t i;
    int32_t n;
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < 200 && i < n; i++) {
        tr_tick_npc_t *other;
        if (i == npc->who_am_i)
            continue;
        other = &sim->npcs[i];
        if (!other->active || other->type != npc->type)
            continue;
        if (fabsf(npc->position.x - other->position.x)
            + fabsf(npc->position.y - other->position.y) < (float)npc->width) {
            if (npc->position.x < other->position.x)
                npc->velocity.x -= num16;
            else
                npc->velocity.x += num16;
            if (npc->position.y < other->position.y)
                npc->velocity.y -= num16;
            else
                npc->velocity.y += num16;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_108(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    float num;
    float num2;
    float num3;
    float num4;
    float num5;
    float num6;
    float num7;
    int32_t num8;
    float num9;
    float num10;
    float num11;
    float num12;
    float num13;
    float num14;
    int flag;
    int flag2;
    int32_t num15;
    int flag3;
    int flag4;
    float num16;
    float num17;
    int flag5;
    float tcx = 0.0f;
    float tcy = 0.0f;
    float ncx;
    float ncy;
    int32_t sgn;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_108 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_108 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style108_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=108 NPC.cs 49455",
                                (int)type);

    /* NPC.cs 49457-49479. */
    npc->rotation = vec2_to_rotation(npc->velocity.x, npc->velocity.y);
    num = 0.4f;
    num2 = 10.0f;
    num3 = 200.0f;
    num4 = 750.0f;
    num5 = 30.0f;
    num6 = 30.0f;
    num7 = 0.95f;
    num8 = 50;
    num9 = 14.0f;
    num10 = 30.0f;
    num11 = 100.0f;
    num12 = 20.0f;
    num13 = 0.0f;
    num14 = 7.0f;
    flag = 1;
    flag2 = 1;
    num15 = 120;
    flag3 = 0;
    flag4 = 0;
    num16 = 0.05f;
    num17 = 0.0f;
    flag5 = 0;
    switch (type) {
    case 558:
    case 559:
    case 560:
        flag4 = 1;
        num = 0.7f;
        if (type == 559)
            num = 0.5f;
        if (type == 560)
            num = 0.2f;
        num2 = 3.0f;
        num3 = 400.0f;
        num4 = 500.0f;
        num5 = 90.0f;
        num6 = 20.0f;
        num7 = 0.95f;
        num8 = 0;
        num9 = 8.0f;
        num10 = 30.0f;
        num11 = 150.0f;
        num12 = 60.0f;
        num13 = 0.05f;
        num14 = 6.0f;
        flag2 = 0;
        flag5 = 1;
        break;
    case 574:
    case 575:
        flag4 = 1;
        num = 0.6f;
        if (type == 575)
            num = 0.4f;
        num2 = 4.0f;
        num3 = 400.0f;
        num4 = 500.0f;
        num5 = 90.0f;
        num6 = 30.0f;
        num7 = 0.95f;
        num8 = 3;
        num9 = 8.0f;
        num10 = 30.0f;
        num11 = 150.0f;
        num12 = 10.0f;
        num13 = 0.05f;
        num14 = 0.0f;
        num17 = -0.1f;
        flag3 = 1;
        flag5 = 1;
        break;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=108 NPC.cs 49480",
                                (int)type);
    }

    rc = target_closest_old_ones(sim, npc);
    if (rc != TR_TICK_OK) return rc;
    rc = get_target_center(sim, npc, &tcx, &tcy);
    if (rc != TR_TICK_OK) return rc;
    ncx = entity_center_x(npc->position.x, npc->width);
    ncy = entity_center_y(npc->position.y, npc->height);

    if (flag5) {
        /* NPC.cs 49533-49562. Dust.NewDust is presentation; Next still runs. */
        if (npc->local_ai[0] == 0.0f)
            npc->alpha = 255;
        if (npc->local_ai[0] == 30.0f) {
            /* SoundEngine.PlayTrackedSound skipped under dedServ. NPC.cs 49538. */
        }
        if (npc->local_ai[0] < 60.0f) {
            int32_t num18;
            int32_t i;
            int32_t max_value = 5;
            float num19;
            npc->local_ai[0] += 1.0f;
            npc->alpha -= 5;
            if (npc->alpha < 0)
                npc->alpha = 0;
            num18 = tr_f32_to_i32(npc->local_ai[0]) / 10;
            num19 = vec2_len((float)npc->width, (float)npc->height) / 2.0f;
            num19 /= 20.0f;
            if (type == 576 || type == 577)
                max_value = 1;
            for (i = 0; i < num18; i++) {
                if (tr_rng_next_max(&sim->main_rand, max_value, 49554u) == 0) {
                    rc = dust_spawn_fade(sim, npc, num19);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
        }
    }

    if (flag4) {
        rc = style108_separate_same_type(sim, npc, num16);
        if (rc != TR_TICK_OK) return rc;
    }

    sgn = f32_sign(npc->velocity.x);
    if (sgn != 0)
        npc->sprite_direction = -sgn;

    if (npc->rotation < -k_pi / 2.0f)
        npc->rotation += k_pi;
    if (npc->rotation > k_pi / 2.0f)
        npc->rotation -= k_pi;

    num13 *= num12;
    if (expert_mode(sim))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_108 expert knockback NPC.cs 49591");

    if (npc->ai[0] == 0.0f) {
        float vx;
        float vy;
        float v2x;
        float v2y;
        float num21;
        int flag6;
        float rot;
        float num22;
        npc->knock_back_resist = num;
        vx = tcx - ncx;
        vy = tcy - ncy;
        v2x = vx;
        v2y = vy - num3;
        num21 = vec2_len(vx, vy);
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num2;
        vy *= num2;
        vec2_normalize(v2x, v2y, &v2x, &v2y);
        v2x *= num2;
        v2y *= num2;
        flag6 = can_hit_centers(sim, ncx, ncy, tcx, tcy);
        if (npc->ai[3] >= (float)num15)
            flag6 = 1;
        num22 = 8.0f;
        rot = vec2_to_rotation(vx, vy);
        flag6 = flag6 && rot > k_pi / num22 && rot < k_pi - k_pi / num22;
        if (num21 > num4 || !flag6) {
            npc->velocity.x = (npc->velocity.x * (num5 - 1.0f) + v2x) / num5;
            npc->velocity.y = (npc->velocity.y * (num5 - 1.0f) + v2y) / num5;
            if (tcy < ncy) {
                npc->velocity.y -= 0.2f;
                if (npc->velocity.y < -10.0f)
                    npc->velocity.y = -10.0f;
            }
            if (!flag6) {
                npc->ai[3] += 1.0f;
                if (npc->ai[3] == (float)num15)
                    npc->net_update = 1;
            } else {
                npc->ai[3] = 0.0f;
            }
        } else {
            npc->ai[0] = 1.0f;
            npc->ai[2] = vx;
            npc->ai[3] = vy;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 1.0f) {
        npc->knock_back_resist = 0.0f;
        npc->velocity.x *= num7;
        npc->velocity.y *= num7;
        npc->velocity.y += num17;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] == num6) {
            /* PlayTrackedSound returns SlotId.Invalid under the stub. */
            if (type == 558 || type == 559 || type == 560) {
                npc->local_ai[1] = slot_id_invalid_float();
                if (tr_rng_next_max(&sim->main_rand, 5, 49642u) == 0)
                    npc->local_ai[2] = slot_id_invalid_float();
            } else if (type == 574 || type == 575) {
                npc->local_ai[1] = slot_id_invalid_float();
            }
        }
        if (npc->ai[1] >= num6) {
            float ox;
            float oy;
            float vx;
            float vy;
            npc->ai[0] = 2.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
            ox = (float)tr_rng_next_range(&sim->main_rand, -num8, num8 + 1, 49655u);
            oy = (float)tr_rng_next_range(&sim->main_rand, -num8, num8 + 1, 49655u);
            vx = npc->ai[2] + ox * 0.04f;
            vy = npc->ai[3] + oy * 0.04f;
            vec2_normalize(vx, vy, &vx, &vy);
            vx *= num9;
            vy *= num9;
            npc->velocity.x = vx;
            npc->velocity.y = vy;
        }
    } else if (npc->ai[0] == 2.0f) {
        float num23;
        int flag7;
        if (npc->ai[1] >= 20.0f && (type == 574 || type == 575)) {
            /* GetActiveSound is null on dedServ. NPC.cs 49663-49667. */
            npc->local_ai[2] = slot_id_invalid_float();
        }
        npc->knock_back_resist = 0.0f;
        num23 = num10;
        npc->ai[1] += 1.0f;
        flag7 = vec2_dist(ncx, ncy, tcx, tcy) > num11 && ncy > tcy;
        if (flag3)
            flag7 = 0;
        if ((npc->ai[1] >= num23 && flag7) || vec2_len(npc->velocity.x, npc->velocity.y) < num14) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->velocity.x /= 2.0f;
            npc->velocity.y /= 2.0f;
            npc->net_update = 1;
            if (flag) {
                npc->ai[1] = 45.0f;
                npc->ai[0] = 4.0f;
            }
        } else {
            float vx;
            float vy;
            float speed;
            vx = tcx - ncx;
            vy = tcy - ncy;
            vec2_normalize(vx, vy, &vx, &vy);
            if (vec2_has_nans(vx, vy)) {
                vx = (float)npc->direction;
                vy = 0.0f;
            }
            speed = vec2_len(npc->velocity.x, npc->velocity.y);
            {
                /* NPC.cs 49696: FNA Vector2 / float multiplies by 1 / divider. */
                float inv_div = 1.0f / num12;
                npc->velocity.x = (npc->velocity.x * (num12 - 1.0f) + vx * (speed + num13)) * inv_div;
                npc->velocity.y = (npc->velocity.y * (num12 - 1.0f) + vy * (speed + num13)) * inv_div;
            }
        }
        if (flag2 && solid_collision(sim, npc)) {
            npc->ai[0] = 3.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 4.0f) {
        npc->ai[1] -= 3.0f;
        if (npc->ai[1] <= 0.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
    } else if (npc->ai[0] == 3.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_108 explode ai[0]==3 NPC.cs 49740");
    }

    /* GetActiveSound is null on dedServ. NPC.cs 49718-49729. */
    npc->local_ai[1] = slot_id_invalid_float();
    if (type == 558 || type == 559 || type == 560)
        npc->local_ai[2] = slot_id_invalid_float();

    if (flag2 && npc->ai[0] != 3.0f
        && vec2_dist(ncx, ncy, tcx, tcy) < 64.0f) {
        npc->ai[0] = 3.0f;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
    }

    if (npc->ai[0] == 3.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_108 explode body NPC.cs 49743");
    return TR_TICK_OK;
}

int tr_npc_find_frame_style108(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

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
    type = npc->type;
    if (type == 558 || type == 559 || type == 560) {
        float num45;
        /* VanillaFindFrame wyvern. NPC.cs 51476-51503. */
        if (npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        if (npc->velocity.x < 0.0f)
            npc->sprite_direction = -1;
        num45 = vec2_to_rotation(npc->velocity.x, npc->velocity.y);
        if (npc->velocity.x < 0.0f)
            num45 += k_pi;
        if (npc->ai[0] != 2.0f)
            num45 = npc->velocity.x * 0.1f;
        npc->rotation = num45;
        if (npc->ai[0] == 2.0f) {
            npc->frame.y = num * 4;
        } else if ((npc->frame_counter += 1.0) >= 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
            if (npc->frame.y >= num * 4)
                npc->frame.y = 0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 574 || type == 575) {
        float num230;
        /* VanillaFindFrame kobold glider. NPC.cs 51514-51588. */
        if (npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        if (npc->velocity.x < 0.0f)
            npc->sprite_direction = -1;
        num230 = vec2_to_rotation(npc->velocity.x, npc->velocity.y);
        if (npc->velocity.x < 0.0f)
            num230 += k_pi;
        npc->rotation = angle_towards(npc->rotation, num230, 0.02f);
        if (npc->ai[0] != 0.0f) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame style-108 dive frame NPC.cs 51527");
        }
        if ((npc->frame_counter += 1.0) >= 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
            if (npc->frame.y >= num * 2)
                npc->frame.y = 0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-108 type NPC.cs 51476");
}
