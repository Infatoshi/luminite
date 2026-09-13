/* Exact port of NPC.AI_069_DukeFishron for census type 370.
 * Oracle: NPC.cs 25245-25247 / 36488-37312. Census ai_styles.json style=69.
 * Ported: spawn-in (ai[0] == -1), approach (0), charge (1/6/11), bubble
 * (2/7), sharknado (3/8), 50% and 15% phase switches (4/9), phase-2/3
 * hover (5/10), teleport (12), spin (13), out-of-ocean enrage (36572),
 * and player-dead despawn (36561). Unknown types and unknown ai[0] stay
 * fail-closed. Dust.NewDust is screen-culled under netMode 0 (Dust.cs
 * 144-165); Main.rand draws before NewDust still run. SoundEngine is
 * presentation under dedServ. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style69_types[] = {
    370
};

int tr_npc_style69_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style69_types) / sizeof(k_style69_types[0]); i++) {
        if (k_style69_types[i] == type)
            return 1;
    }
    return 0;
}

static const float k_pi_f = (float)3.14159265358979323846;
static const double k_pi_d = 3.14159265358979323846;

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-78. width/2 is integer division. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. Vector2.cs 186-191. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * val;
    *out_y = y * val;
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

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. Classic fixtures are false. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int style69_solid(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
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

static void steer_xy(float *vx, float *vy, float tx, float ty, float acc)
{
    /* NPC.cs 36717-36737 / 36846-36866. X then Y, each in source order. */
    if (*vx < tx) {
        *vx += acc;
        if (*vx < 0.0f && tx > 0.0f)
            *vx += acc;
    } else if (*vx > tx) {
        *vx -= acc;
        if (*vx > 0.0f && tx < 0.0f)
            *vx -= acc;
    }
    if (*vy < ty) {
        *vy += acc;
        if (*vy < 0.0f && ty > 0.0f)
            *vy += acc;
    } else if (*vy > ty) {
        *vy -= acc;
        if (*vy > 0.0f && ty < 0.0f)
            *vy -= acc;
    }
}

static void simple_fly_movement(tr_tick_npc_t *npc, float dx, float dy,
                                float move_speed)
{
    /* NPC.SimpleFlyMovement. NPC.cs 58701-58724. */
    steer_xy(&npc->velocity.x, &npc->velocity.y, dx, dy, move_speed);
}

static float mathhelper_lerp(float a, float b, float t)
{
    /* Microsoft.Xna.Framework.MathHelper.Lerp. */
    return a + (b - a) * t;
}

static void vec_rotated_by(float x, float y, double radians,
                           float *out_x, float *out_y)
{
    /* Utils.RotatedBy, default center (0,0). Utils.cs 966-974. */
    float c;
    float s;

    c = (float)cos(radians);
    s = (float)sin(radians);
    *out_x = x * c - y * s;
    *out_y = x * s + y * c;
}

static void zero_old_pos(tr_tick_npc_t *npc)
{
    int32_t i;

    /* NPC.oldPos default length 10. NPC.cs 141 / NPCID.Sets.TrailCacheLength. */
    for (i = 0; i < 10; i++) {
        npc->old_pos[i].x = 0.0f;
        npc->old_pos[i].y = 0.0f;
    }
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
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

static int dust_slot6000(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_value_t *dusts;
    int sec;

    *out = NULL;
    if (!sim->ck)
        return TR_TICK_OK;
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
    *out = &dusts->u.seq.items[6000];
    return TR_TICK_OK;
}

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs 36826");
}

static int write_charge_dust6000(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int rc;

    /* Callers write Main.dust[6000] even when NewDust is culled. NPC.cs 36827-36829. */
    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "noGravity");
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = 1u;
    f = ck_obj_field(slot, "noLight");
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = 1u;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x /= 4.0f;
        f->u.vec2.y /= 4.0f;
        f->u.vec2.x -= npc->velocity.x;
        f->u.vec2.y -= npc->velocity.y;
    }
    return TR_TICK_OK;
}

static int charge_dust_rng(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                           float center_x, float center_y, uint32_t site)
{
    int32_t j;
    int32_t num28 = 7;
    float nx;
    float ny;

    /* NPC.cs 36821-36830 / 37044-37053 / 37225-37234. NextDouble and
     * Next(3,8) run before Dust.NewDust. */
    vec2_normalize(npc->velocity.x, npc->velocity.y, &nx, &ny);
    for (j = 0; j < num28; j++) {
        double radians;
        float v4x;
        float v4y;
        float rx;
        float ry;
        float ang;
        float t2x;
        float t2y;
        int32_t mag;
        int rc;

        v4x = nx * ((float)(npc->width + 50) / 2.0f) * 0.75f;
        v4y = ny * (float)npc->height * 0.75f;
        radians = (double)(j - (num28 / 2 - 1)) * k_pi_d / (double)(float)num28;
        vec_rotated_by(v4x, v4y, radians, &rx, &ry);
        v4x = rx + center_x;
        v4y = ry + center_y;
        ang = (float)(tr_rng_next_double(&sim->main_rand, site) * 3.1415927410125732)
            - (k_pi_f / 2.0f);
        t2x = (float)cos((double)ang);
        t2y = (float)sin((double)ang);
        mag = tr_rng_next_range(&sim->main_rand, 3, 8, site);
        t2x *= (float)mag;
        t2y *= (float)mag;
        rc = dust_new_culled(sim, v4x + t2x, v4y + t2y);
        if (rc != TR_TICK_OK)
            return rc;
        rc = write_charge_dust6000(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int spawn_sharknado_pair(tr_tick_sim_t *sim, float x, float y,
                                int32_t direction)
{
    int32_t slot;
    int rc;

    /* NPC.cs 36905-36906. netMode != 1. */
    rc = tr_projectile_new(sim, x, y, (float)(direction * 2), 8.0f, 385, 0,
                           0.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_projectile_new(sim, x, y, (float)(-direction * 2), 8.0f, 385, 0,
                           0.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    return rc;
}

int tr_npc_ai_style_069(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int expert;
    int flag;
    int flag2;
    int flag3;
    int flag4;
    int flag5;
    int flag6;
    int flag7;
    int rc;
    int32_t num2;
    float num3;
    float num4;
    int32_t num5;
    float num6;
    int32_t num7;
    int32_t num8;
    float num9;
    float num10;
    int32_t num11;
    int32_t num12;
    int32_t num13;
    int32_t num14;
    int32_t num15;
    int32_t num16;
    float num17;
    float num18;
    float num19;
    int32_t num20;
    float center_x;
    float center_y;
    int32_t ti;
    tr_tick_player_t *pl;
    float player_cx;
    float player_cy;
    int need_target;
    float dist;
    float num21;
    float num22;
    float two_pi;
    int32_t num23;
    int32_t num26;
    int32_t num27;
    float nx;
    float ny;
    float vec_x;
    float vec_y;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_069 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_069 has no checkpoint");
    if (!tr_npc_style69_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=69 NPC.cs 36488",
                                (int)npc->type);

    /* NPC.cs 36490-36508. */
    expert = expert_mode(sim);
    flag = ((double)npc->life <= (double)npc->life_max * 0.5);
    flag2 = (expert && (double)npc->life <= (double)npc->life_max * 0.15);
    flag3 = (npc->ai[0] > 4.0f);
    flag4 = (npc->ai[0] > 9.0f);
    flag5 = (npc->ai[3] < 10.0f);
    if (flag4) {
        npc->damage = (int32_t)((float)npc->def_damage * 1.1f * (expert ? 1.2f : 1.0f));
        npc->defense = 0;
    } else if (flag3) {
        npc->damage = (int32_t)((float)npc->def_damage * 1.2f * (expert ? 1.2f : 1.0f));
        npc->defense = (int32_t)((float)npc->def_defense * 0.8f);
    } else {
        npc->damage = npc->def_damage;
        npc->defense = npc->def_defense;
    }

    /* NPC.cs 36510-36525. */
    num2 = expert ? 40 : 60;
    num3 = expert ? 0.55f : 0.45f;
    num4 = expert ? 8.5f : 7.5f;
    if (flag4) {
        num3 = 0.7f;
        num4 = 12.0f;
        num2 = 30;
    } else if (flag3 && flag5) {
        num3 = expert ? 0.6f : 0.5f;
        num4 = expert ? 10.0f : 8.0f;
        num2 = expert ? 40 : 20;
    } else if (flag5 && !flag3 && !flag4) {
        num2 = 30;
    }

    /* NPC.cs 36527-36537. Charge duration and speed. */
    num5 = expert ? 28 : 30;
    num6 = expert ? 17.0f : 16.0f;
    if (flag4) {
        num5 = 25;
        num6 = 27.0f;
    } else if (flag5 && flag3) {
        num5 = expert ? 27 : 30;
        if (expert)
            num6 = 21.0f;
    }

    /* NPC.cs 36539-36551. */
    num7 = 80;
    num8 = 4;
    num9 = 0.3f;
    num10 = 5.0f;
    num11 = 90;
    num12 = 180;
    num13 = 180;
    num14 = 30;
    num15 = 120;
    num16 = 4;
    num17 = 6.0f;
    num18 = 20.0f;
    num19 = k_pi_f * 2.0f / (float)(num15 / 2);

    num20 = 75;
    two_pi = k_pi_f * 2.0f;

    /* NPC.cs 36553-36559. */
    center_x = entity_center_x(npc->position.x, npc->width);
    center_y = entity_center_y(npc->position.y, npc->height);
    ti = npc->target;
    pl = player_at(sim, ti);
    need_target = 0;
    if (ti < 0 || ti == 255)
        need_target = 1;
    else if (!pl || pl->dead || !pl->active)
        need_target = 1;
    else if (vec2_dist(entity_center_x(pl->position.x, pl->width),
                       entity_center_y(pl->position.y, pl->height),
                       center_x, center_y) > 5600.0f)
        need_target = 1;
    if (need_target) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        npc->net_update = 1;
    }
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_069 missing target player NPC.cs 36554");

    player_cx = entity_center_x(pl->position.x, pl->width);
    player_cy = entity_center_y(pl->position.y, pl->height);
    dist = vec2_dist(player_cx, player_cy, center_x, center_y);

    /* NPC.cs 36561-36570. */
    if (pl->dead || dist > 5600.0f) {
        npc->velocity.y -= 0.4f;
        tr_npc_encourage_despawn(npc, 10);
        if (npc->ai[0] > 4.0f)
            npc->ai[0] = 5.0f;
        else
            npc->ai[0] = 0.0f;
        npc->ai[2] = 0.0f;
    }

    /* NPC.cs 36572-36578. Enrage (not ocean / too high / underground). */
    flag6 = 0;
    if (pl->position.y < 800.0f)
        flag6 = 1;
    else if ((double)pl->position.y > sim->world.world_surface * 16.0)
        flag6 = 1;
    else if (pl->position.x > 6400.0f
             && pl->position.x < (float)(sim->world.max_tiles_x * 16 - 6400))
        flag6 = 1;
    if (flag6) {
        num2 = 10;
        npc->damage = npc->def_damage * 2;
        npc->defense = npc->def_defense * 2;
        num6 += 6.0f;
    }

    /* NPC.cs 36580-36588. */
    flag7 = 1;
    if (npc->local_ai[0] == 0.0f) {
        npc->local_ai[0] = 1.0f;
        npc->alpha = 255;
        npc->rotation = 0.0f;
        if (sim->world.net_mode != 1) {
            npc->ai[0] = -1.0f;
            npc->net_update = 1;
        }
    }

    /* NPC.cs 36590-36653. Rotation lerp. */
    num21 = (float)atan2((double)(player_cy - center_y),
                         (double)(player_cx - center_x));
    if (npc->sprite_direction == 1)
        num21 += k_pi_f;
    if (num21 < 0.0f)
        num21 += two_pi;
    if (num21 > two_pi)
        num21 -= two_pi;
    if (npc->ai[0] == -1.0f)
        num21 = 0.0f;
    if (npc->ai[0] == 3.0f)
        num21 = 0.0f;
    if (npc->ai[0] == 4.0f)
        num21 = 0.0f;
    if (npc->ai[0] == 8.0f)
        num21 = 0.0f;
    num22 = 0.04f;
    if (npc->ai[0] == 1.0f || npc->ai[0] == 6.0f)
        num22 = 0.0f;
    if (npc->ai[0] == 7.0f)
        num22 = 0.0f;
    if (npc->ai[0] == 3.0f)
        num22 = 0.01f;
    if (npc->ai[0] == 4.0f)
        num22 = 0.01f;
    if (npc->ai[0] == 8.0f)
        num22 = 0.01f;
    if (npc->rotation < num21) {
        if ((double)(num21 - npc->rotation) > k_pi_d)
            npc->rotation -= num22;
        else
            npc->rotation += num22;
    }
    if (npc->rotation > num21) {
        if ((double)(npc->rotation - num21) > k_pi_d)
            npc->rotation += num22;
        else
            npc->rotation -= num22;
    }
    if (npc->rotation > num21 - num22 && npc->rotation < num21 + num22)
        npc->rotation = num21;
    if (npc->rotation < 0.0f)
        npc->rotation += two_pi;
    if (npc->rotation > two_pi)
        npc->rotation -= two_pi;
    if (npc->rotation > num21 - num22 && npc->rotation < num21 + num22)
        npc->rotation = num21;

    /* NPC.cs 36655-36666. */
    if (npc->ai[0] != -1.0f && npc->ai[0] < 9.0f) {
        if (style69_solid(sim, npc))
            npc->alpha += 15;
        else
            npc->alpha -= 15;
        if (npc->alpha < 0)
            npc->alpha = 0;
        if (npc->alpha > 150)
            npc->alpha = 150;
    }

    if (npc->ai[0] == -1.0f) {
        /* Spawn-in rise. NPC.cs 36668-36710. */
        flag7 = 0;
        npc->velocity.x *= 0.98f;
        npc->velocity.y *= 0.98f;
        num23 = f32_sign(player_cx - center_x);
        if (num23 != 0) {
            npc->direction = num23;
            npc->sprite_direction = -npc->direction;
        }
        if (npc->ai[2] > 20.0f) {
            npc->velocity.y = -2.0f;
            npc->alpha -= 5;
            if (style69_solid(sim, npc))
                npc->alpha += 15;
            if (npc->alpha < 0)
                npc->alpha = 0;
            if (npc->alpha > 150)
                npc->alpha = 150;
        }
        /* NPC.cs 36690-36702. Dust.NewDust and PlaySound are presentation. */
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num20) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 0.0f && !pl->dead) {
        /* Flying approach. NPC.cs 36712-36818. */
        if (npc->ai[1] == 0.0f)
            npc->ai[1] = (float)(300 * f32_sign(center_x - player_cx));
        vec_x = player_cx + npc->ai[1] - center_x - npc->velocity.x;
        vec_y = player_cy + (-200.0f) - center_y - npc->velocity.y;
        vec2_normalize(vec_x, vec_y, &nx, &ny);
        nx *= num4;
        ny *= num4;
        steer_xy(&npc->velocity.x, &npc->velocity.y, nx, ny, num3);

        num26 = f32_sign(player_cx - center_x);
        if (num26 != 0) {
            if (npc->ai[2] == 0.0f && num26 != npc->direction)
                npc->rotation += k_pi_f;
            npc->direction = num26;
            if (npc->sprite_direction != -npc->direction)
                npc->rotation += k_pi_f;
            npc->sprite_direction = -npc->direction;
        }

        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num2) {
            num27 = 0;
            switch ((int)npc->ai[3]) {
            case 0:
            case 1:
            case 2:
            case 3:
            case 4:
            case 5:
            case 6:
            case 7:
            case 8:
            case 9:
                num27 = 1;
                break;
            case 10:
                npc->ai[3] = 1.0f;
                num27 = 2;
                break;
            case 11:
                npc->ai[3] = 0.0f;
                num27 = 3;
                break;
            }
            if (flag6 && num27 == 2)
                num27 = 3;
            if (flag)
                num27 = 4;
            switch (num27) {
            case 1:
                /* First charge starts. NPC.cs 36784-36797. */
                npc->ai[0] = 1.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                vec2_normalize(player_cx - center_x, player_cy - center_y, &nx, &ny);
                npc->velocity.x = nx * num6;
                npc->velocity.y = ny * num6;
                npc->rotation = (float)atan2((double)npc->velocity.y,
                                             (double)npc->velocity.x);
                if (num26 != 0) {
                    npc->direction = num26;
                    if (npc->sprite_direction == 1)
                        npc->rotation += k_pi_f;
                    npc->sprite_direction = -npc->direction;
                }
                break;
            case 2:
                /* NPC.cs 36798-36802. */
                npc->ai[0] = 2.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                break;
            case 3:
                /* NPC.cs 36803-36808. */
                npc->ai[0] = 3.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                if (flag6)
                    npc->ai[2] = (float)(num11 - 40);
                break;
            case 4:
                /* NPC.cs 36810-36814. */
                npc->ai[0] = 4.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                break;
            default:
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented DukeFishron attack pick NPC.cs 36783");
            }
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 1.0f) {
        /* Charge body. NPC.cs 36820-36839. */
        rc = charge_dust_rng(sim, npc, center_x, center_y, 36824u);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num5) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] += 2.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 2.0f) {
        /* Bubble hover and Detonating Bubble spawn. NPC.cs 36841-36894. */
        if (npc->ai[1] == 0.0f)
            npc->ai[1] = (float)(300 * f32_sign(center_x - player_cx));
        vec_x = player_cx + npc->ai[1] - center_x - npc->velocity.x;
        vec_y = player_cy + (-200.0f) - center_y - npc->velocity.y;
        vec2_normalize(vec_x, vec_y, &nx, &ny);
        nx *= num10;
        ny *= num10;
        steer_xy(&npc->velocity.x, &npc->velocity.y, nx, ny, num9);
        /* SoundEngine.PlaySound is presentation under dedServ. NPC.cs 36868-36872. */
        if (fmodf(npc->ai[2], (float)num8) == 0.0f) {
            if (sim->world.net_mode != 1) {
                int32_t slot;
                float bx;
                float by;

                vec2_normalize(player_cx - center_x, player_cy - center_y, &nx, &ny);
                bx = nx * (float)(npc->width + 20) / 2.0f + center_x;
                by = ny * (float)(npc->width + 20) / 2.0f + center_y;
                rc = tr_npc_new(sim, tr_f32_to_i32(bx), tr_f32_to_i32(by) + 45,
                                371, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        num26 = f32_sign(player_cx - center_x);
        if (num26 != 0) {
            npc->direction = num26;
            if (npc->sprite_direction != -npc->direction)
                npc->rotation += k_pi_f;
            npc->sprite_direction = -npc->direction;
        }
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num7) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 3.0f) {
        /* Sharknado bolt pair. NPC.cs 36896-36914. */
        npc->velocity.x *= 0.98f;
        npc->velocity.y *= 0.98f;
        npc->velocity.y = mathhelper_lerp(npc->velocity.y, 0.0f, 0.02f);
        /* SoundEngine.PlaySound is presentation. NPC.cs 36899. */
        if (sim->world.net_mode != 1 && npc->ai[2] == (float)(num11 - 30)) {
            float ang_c;
            float ang_s;
            float vx;
            float vy;
            float sx;
            float sy;

            ang_c = (float)cos((double)npc->rotation);
            ang_s = (float)sin((double)npc->rotation);
            /* rotation.ToRotationVector2() * (UnitX * direction) * (width+20)/2 + center.
             * NPC.cs 36903. */
            vx = ang_c * (float)npc->direction;
            vy = ang_s * (float)npc->direction;
            sx = vx * (float)(npc->width + 20) / 2.0f + center_x;
            sy = vy * (float)(npc->width + 20) / 2.0f + center_y;
            rc = spawn_sharknado_pair(sim, sx, sy, npc->direction);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num11) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 4.0f) {
        /* 50% phase transition. NPC.cs 36916-36930. */
        flag7 = 0;
        npc->velocity.x *= 0.98f;
        npc->velocity.y *= 0.98f;
        npc->velocity.y = mathhelper_lerp(npc->velocity.y, 0.0f, 0.02f);
        /* SoundEngine.PlaySound is presentation. NPC.cs 36920. */
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num12) {
            npc->ai[0] = 5.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 5.0f && !pl->dead) {
        /* Phase-2 hover. NPC.cs 36932-37041. */
        int32_t num31;
        int32_t num32;

        if (npc->ai[1] == 0.0f)
            npc->ai[1] = (float)(300 * f32_sign(center_x - player_cx));
        vec_x = player_cx + npc->ai[1] - center_x - npc->velocity.x;
        vec_y = player_cy + (-200.0f) - center_y - npc->velocity.y;
        vec2_normalize(vec_x, vec_y, &nx, &ny);
        nx *= num4;
        ny *= num4;
        steer_xy(&npc->velocity.x, &npc->velocity.y, nx, ny, num3);
        num31 = f32_sign(player_cx - center_x);
        if (num31 != 0) {
            if (npc->ai[2] == 0.0f && num31 != npc->direction)
                npc->rotation += k_pi_f;
            npc->direction = num31;
            if (npc->sprite_direction != -npc->direction)
                npc->rotation += k_pi_f;
            npc->sprite_direction = -npc->direction;
        }
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num2) {
            num32 = 0;
            switch ((int)npc->ai[3]) {
            case 0:
            case 1:
            case 2:
            case 3:
            case 4:
            case 5:
                num32 = 1;
                break;
            case 6:
                npc->ai[3] = 1.0f;
                num32 = 2;
                break;
            case 7:
                npc->ai[3] = 0.0f;
                num32 = 3;
                break;
            }
            if (flag2)
                num32 = 4;
            if (flag6 && num32 == 2)
                num32 = 3;
            switch (num32) {
            case 1:
                npc->ai[0] = 6.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                vec2_normalize(player_cx - center_x, player_cy - center_y, &nx, &ny);
                npc->velocity.x = nx * num6;
                npc->velocity.y = ny * num6;
                npc->rotation = (float)atan2((double)npc->velocity.y,
                                             (double)npc->velocity.x);
                if (num31 != 0) {
                    npc->direction = num31;
                    if (npc->sprite_direction == 1)
                        npc->rotation += k_pi_f;
                    npc->sprite_direction = -npc->direction;
                }
                break;
            case 2:
                vec2_normalize(player_cx - center_x, player_cy - center_y, &nx, &ny);
                npc->velocity.x = nx * num18;
                npc->velocity.y = ny * num18;
                npc->rotation = (float)atan2((double)npc->velocity.y,
                                             (double)npc->velocity.x);
                if (num31 != 0) {
                    npc->direction = num31;
                    if (npc->sprite_direction == 1)
                        npc->rotation += k_pi_f;
                    npc->sprite_direction = -npc->direction;
                }
                npc->ai[0] = 7.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                break;
            case 3:
                npc->ai[0] = 8.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                break;
            case 4:
                npc->ai[0] = 9.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                break;
            default:
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented DukeFishron phase-2 pick NPC.cs 36999");
            }
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 6.0f) {
        /* Phase-2 charge. NPC.cs 37043-37062. */
        rc = charge_dust_rng(sim, npc, center_x, center_y, 37047u);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num5) {
            npc->ai[0] = 5.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] += 2.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 7.0f) {
        /* Phase-2 spinning Detonating Bubbles. NPC.cs 37064-37088. */
        /* SoundEngine.PlaySound is presentation. NPC.cs 37065-37069. */
        if (fmodf(npc->ai[2], (float)num16) == 0.0f) {
            if (sim->world.net_mode != 1) {
                int32_t slot;
                float bx;
                float by;
                tr_tick_npc_t *bub;

                vec2_normalize(npc->velocity.x, npc->velocity.y, &nx, &ny);
                bx = nx * (float)(npc->width + 20) / 2.0f + center_x;
                by = ny * (float)(npc->width + 20) / 2.0f + center_y;
                rc = tr_npc_new(sim, tr_f32_to_i32(bx), tr_f32_to_i32(by) + 45,
                                371, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP
                    && slot < TR_TICK_CS_MAX_NPCS) {
                    float rvx;
                    float rvy;

                    bub = &sim->npcs[slot];
                    bub->target = npc->target;
                    vec_rotated_by(nx, ny,
                                   (double)((k_pi_f / 2.0f) * (float)npc->direction),
                                   &rvx, &rvy);
                    bub->velocity.x = rvx * num17;
                    bub->velocity.y = rvy * num17;
                    bub->net_update = 1;
                    bub->ai[3] = (float)tr_rng_next_range(&sim->main_rand, 80, 121,
                                                          37076u)
                        / 100.0f;
                }
            }
        }
        vec_rotated_by(npc->velocity.x, npc->velocity.y,
                       (double)((0.0f - num19) * (float)npc->direction),
                       &npc->velocity.x, &npc->velocity.y);
        npc->rotation -= num19 * (float)npc->direction;
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num15) {
            npc->ai[0] = 5.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 8.0f) {
        /* Phase-2 Cthulhunado. NPC.cs 37090-37105. */
        npc->velocity.x *= 0.98f;
        npc->velocity.y *= 0.98f;
        npc->velocity.y = mathhelper_lerp(npc->velocity.y, 0.0f, 0.02f);
        /* SoundEngine.PlaySound is presentation. NPC.cs 37093. */
        if (sim->world.net_mode != 1 && npc->ai[2] == (float)(num11 - 30)) {
            int32_t slot;

            rc = tr_projectile_new(sim, center_x, center_y, 0.0f, 0.0f, 385, 0,
                                   0.0f, sim->world.my_player, 1.0f,
                                   (float)(npc->target + 1), flag6 ? 1.0f : 0.0f,
                                   &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num11) {
            npc->ai[0] = 5.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 9.0f) {
        /* 15% phase transition. NPC.cs 37107-37139. */
        flag7 = 0;
        if (npc->ai[2] < (float)(num13 - 90)) {
            if (style69_solid(sim, npc))
                npc->alpha += 15;
            else
                npc->alpha -= 15;
            if (npc->alpha < 0)
                npc->alpha = 0;
            if (npc->alpha > 150)
                npc->alpha = 150;
        } else if (npc->alpha < 255) {
            npc->alpha += 4;
            if (npc->alpha > 255)
                npc->alpha = 255;
        }
        npc->velocity.x *= 0.98f;
        npc->velocity.y *= 0.98f;
        npc->velocity.y = mathhelper_lerp(npc->velocity.y, 0.0f, 0.02f);
        /* SoundEngine.PlaySound is presentation. NPC.cs 37129. */
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num13) {
            npc->ai[0] = 10.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 10.0f && !pl->dead) {
        /* Phase-3 hover. NPC.cs 37141-37217. */
        int32_t num36;
        int32_t num37;
        float dx;
        float dy;

        npc->chaseable = 0;
        if (npc->alpha < 255) {
            npc->alpha += 25;
            if (npc->alpha > 255)
                npc->alpha = 255;
        }
        if (npc->ai[1] == 0.0f)
            npc->ai[1] = (float)(360 * f32_sign(center_x - player_cx));
        vec_x = player_cx + npc->ai[1] - center_x - npc->velocity.x;
        vec_y = player_cy + (-200.0f) - center_y - npc->velocity.y;
        vec2_normalize(vec_x, vec_y, &nx, &ny);
        dx = nx * num4;
        dy = ny * num4;
        simple_fly_movement(npc, dx, dy, num3);
        num36 = f32_sign(player_cx - center_x);
        if (num36 != 0) {
            if (npc->ai[2] == 0.0f && num36 != npc->direction) {
                npc->rotation += k_pi_f;
                zero_old_pos(npc);
            }
            npc->direction = num36;
            if (npc->sprite_direction != -npc->direction)
                npc->rotation += k_pi_f;
            npc->sprite_direction = -npc->direction;
        }
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num2) {
            num37 = 0;
            switch ((int)npc->ai[3]) {
            case 0:
            case 2:
            case 3:
            case 5:
            case 6:
            case 7:
                num37 = 1;
                break;
            case 1:
            case 4:
            case 8:
                num37 = 2;
                break;
            }
            switch (num37) {
            case 1:
                npc->ai[0] = 11.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                vec2_normalize(player_cx - center_x, player_cy - center_y, &nx, &ny);
                npc->velocity.x = nx * num6;
                npc->velocity.y = ny * num6;
                npc->rotation = (float)atan2((double)npc->velocity.y,
                                             (double)npc->velocity.x);
                if (num36 != 0) {
                    npc->direction = num36;
                    if (npc->sprite_direction == 1)
                        npc->rotation += k_pi_f;
                    npc->sprite_direction = -npc->direction;
                }
                break;
            case 2:
                npc->ai[0] = 12.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                break;
            case 3:
                npc->ai[0] = 13.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                break;
            default:
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented DukeFishron phase-3 pick NPC.cs 37189");
            }
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 11.0f) {
        /* Phase-3 charge. NPC.cs 37219-37243. */
        npc->chaseable = 1;
        npc->alpha -= 25;
        if (npc->alpha < 0)
            npc->alpha = 0;
        rc = charge_dust_rng(sim, npc, center_x, center_y, 37228u);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num5) {
            npc->ai[0] = 10.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] += 1.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 12.0f) {
        /* Phase-3 teleport. NPC.cs 37245-37293. */
        flag7 = 0;
        npc->chaseable = 0;
        if (npc->alpha < 255) {
            npc->alpha += 17;
            if (npc->alpha > 255)
                npc->alpha = 255;
        }
        npc->velocity.x *= 0.98f;
        npc->velocity.y *= 0.98f;
        npc->velocity.y = mathhelper_lerp(npc->velocity.y, 0.0f, 0.02f);
        /* SoundEngine.PlaySound is presentation. NPC.cs 37256. */
        if (sim->world.net_mode != 1 && npc->ai[2] == (float)(num14 / 2)) {
            float dest_x;
            float dest_y;
            int32_t num40;

            if (npc->ai[1] == 0.0f)
                npc->ai[1] = (float)(300 * f32_sign(center_x - player_cx));
            dest_x = player_cx + (0.0f - npc->ai[1]);
            dest_y = player_cy + (-200.0f);
            npc->position.x = dest_x - (float)(npc->width / 2);
            npc->position.y = dest_y - (float)(npc->height / 2);
            center_x = dest_x;
            center_y = dest_y;
            num40 = f32_sign(player_cx - center_x);
            if (num40 != 0) {
                if (npc->ai[2] == 0.0f && num40 != npc->direction) {
                    npc->rotation += k_pi_f;
                    zero_old_pos(npc);
                }
                npc->direction = num40;
                if (npc->sprite_direction != -npc->direction)
                    npc->rotation += k_pi_f;
                npc->sprite_direction = -npc->direction;
            }
        }
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num14) {
            npc->ai[0] = 10.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] += 1.0f;
            if (npc->ai[3] >= 9.0f)
                npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 13.0f) {
        /* Phase-3 spin. NPC.cs 37295-37308. */
        /* SoundEngine.PlaySound is presentation. NPC.cs 37296. */
        vec_rotated_by(npc->velocity.x, npc->velocity.y,
                       (double)((0.0f - num19) * (float)npc->direction),
                       &npc->velocity.x, &npc->velocity.y);
        npc->rotation -= num19 * (float)npc->direction;
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= (float)num15) {
            npc->ai[0] = 10.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] += 1.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 0.0f || npc->ai[0] == 5.0f || npc->ai[0] == 10.0f) {
        /* Player-dead fall-through after despawn reset. NPC.cs 36712 / 36932 / 37141. */
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DukeFishron ai[0]=%g NPC.cs 36488",
                                (double)npc->ai[0]);
    }

    /* NPC.cs 37311. */
    npc->dont_take_damage = flag7 ? 0 : 1;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style69(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num73;
    int32_t num74;
    int32_t num75;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 370. NPC.cs 54828-54897. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style69_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-69 type NPC.cs 54828");
    }

    if (npc->ai[0] == 0.0f || npc->ai[0] == 5.0f) {
        num73 = 5;
        if (npc->ai[0] == 5.0f)
            num73 = 4;
        npc->frame_counter += 1.0;
        if (npc->frame_counter > (double)num73) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
        if (npc->frame.y >= num * 6)
            npc->frame.y = 0;
    }
    if (npc->ai[0] == 1.0f || npc->ai[0] == 6.0f) {
        if (npc->ai[2] < 10.0f)
            npc->frame.y = num * 6;
        else
            npc->frame.y = num * 7;
    }
    if (npc->ai[0] == 2.0f || npc->ai[0] == 7.0f) {
        if (npc->ai[2] < 10.0f)
            npc->frame.y = num * 6;
        else
            npc->frame.y = num * 7;
    }
    if (npc->ai[0] == 3.0f || npc->ai[0] == 8.0f || npc->ai[0] == -1.0f) {
        num74 = 90;
        if (npc->ai[2] < (float)(num74 - 30) || npc->ai[2] > (float)(num74 - 10)) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 5.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y >= num * 6)
                npc->frame.y = 0;
        } else {
            npc->frame.y = num * 6;
            if (npc->ai[2] > (float)(num74 - 20) && npc->ai[2] < (float)(num74 - 15))
                npc->frame.y = num * 7;
        }
    }
    if (npc->ai[0] == 4.0f || npc->ai[0] == 9.0f) {
        num75 = 180;
        if (npc->ai[2] < (float)(num75 - 60) || npc->ai[2] > (float)(num75 - 20)) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 5.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y >= num * 6)
                npc->frame.y = 0;
        } else {
            npc->frame.y = num * 6;
            if (npc->ai[2] > (float)(num75 - 50) && npc->ai[2] < (float)(num75 - 25))
                npc->frame.y = num * 7;
        }
    }

    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
