/* Exact port of Projectile.VanillaAI aiStyle 84 (ProjAIStyleID.ThickLaser).
 * Oracle: Projectile.cs 23963-24321 inline body.
 * Census ai_styles.json projectile style=84 types 455, 461, 537, 632, 642.
 *
 * Parent anchors: 455 -> NPC 396/400, 537 -> NPC 411, 461 -> projectile 460,
 * 632 -> projectile 633, 642 -> projectile 641. Unknown types fail closed.
 * Dust.NewDust screen-culls before its own RNG (Dust.cs 161-165); callers
 * still write Main.dust[6000]. Sound and Lighting.AddLight are skipped
 * under Main.dedServ. Type 632's GetLastPrismHue / WaterShaderData tail
 * (Projectile.cs 24268-24320) is fail-closed if scale and localAI[1] enter
 * it; fixtures keep parent 633 at ai[0]=0 so scale stays 0 and the tail
 * does not run.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style84_types[] = { 455, 461, 537, 632, 642 };

int tr_projectile_style84_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style84_types) / sizeof(k_style84_types[0]); i++) {
        if (k_style84_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 23963. */
    return (float)3.14159265358979323846;
}

static int vec2_has_nans(float x, float y)
{
    /* Vector2.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static float vec2_len(float x, float y)
{
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * inv;
    *oy = y * inv;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static void to_rotation_vector2(float f, float *ox, float *oy)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    *ox = (float)cos((double)f);
    *oy = (float)sin((double)f);
}

static void vec2_rotated_by(float x, float y, double radians, float *ox, float *oy)
{
    /* FNA Vector2.RotatedBy(double). */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = x * c - y * s;
    *oy = x * s + y * c;
}

static float math_helper_lerp(float a, float b, float amount)
{
    return a + (b - a) * amount;
}

static float math_helper_clamp(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_helper_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static float center_x(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)p->width * 0.5f;
}

static float center_y(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)p->height * 0.5f;
}

static float npc_center_x(const tr_tick_npc_t *n)
{
    return n->position.x + (float)n->width * 0.5f;
}

static float npc_center_y(const tr_tick_npc_t *n)
{
    return n->position.y + (float)n->height * 0.5f;
}

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    p->position.x = cx - (float)p->width * 0.5f;
    p->position.y = cy - (float)p->height * 0.5f;
}

static void vec2_from_elipse(float ang_x, float ang_y, float sz_x, float sz_y,
                             float *ox, float *oy)
{
    /* Utils.Vector2FromElipse. Utils.cs 561-575. */
    float nx;
    float ny;
    float vx;
    float vy;

    if (sz_x == 0.0f && sz_y == 0.0f) {
        *ox = 0.0f;
        *oy = 0.0f;
        return;
    }
    if (ang_x == 0.0f && ang_y == 0.0f) {
        *ox = 0.0f;
        *oy = 0.0f;
        return;
    }
    vec2_normalize(ang_x, ang_y, &ang_x, &ang_y);
    vec2_normalize(sz_x, sz_y, &vx, &vy);
    vx = 1.0f / vx;
    vy = 1.0f / vy;
    ang_x *= vx;
    ang_y *= vy;
    vec2_normalize(ang_x, ang_y, &nx, &ny);
    *ox = nx * sz_x / 2.0f;
    *oy = ny * sz_y / 2.0f;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, float px, float py)
{
    /* Dust.NewDust Dust.cs 161-165. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(px);
    vy = tr_f32_to_i32(py);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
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

static tr_ck_value_t *dummy_dust_obj(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (!sim || !sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || arr->n < 6001)
        return NULL;
    return &arr->u.seq.items[6000];
}

static int dummy_set_nogravity_scale(tr_tick_sim_t *sim, float scale)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *ng;
    tr_ck_value_t *sc;

    obj = dummy_dust_obj(sim);
    if (!obj || obj->kind != TR_CK_KIND_OBJECT) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] missing Projectile.cs 24179");
    }
    ng = ck_obj_field(obj, "noGravity");
    if (ng && ng->kind == TR_CK_KIND_BOOL)
        ng->b = 1u;
    sc = ck_obj_field(obj, "scale");
    if (sc && sc->kind == TR_CK_KIND_F32)
        sc->u.f32 = scale;
    return TR_TICK_OK;
}

static int dummy_mul_vel_abs_y(tr_tick_sim_t *sim)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;

    obj = dummy_dust_obj(sim);
    if (!obj || obj->kind != TR_CK_KIND_OBJECT) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] missing Projectile.cs 24187");
    }
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= 0.5f;
        vel->u.vec2.y *= 0.5f;
        if (vel->u.vec2.y < 0.0f)
            vel->u.vec2.y = 0.0f - vel->u.vec2.y;
        vel->u.vec2.y = 0.0f - vel->u.vec2.y;
    }
    return TR_TICK_OK;
}

static int culled_newdust(tr_tick_sim_t *sim, float px, float py, uint32_t site)
{
    /* Dust.NewDust Dust.cs 145-165. netMode is 0; off-screen culls
     * before RNG. */
    if (dust_on_screen(sim, px, py)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    return TR_TICK_OK;
}

static int spray_dust_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           float tip_x, float tip_y, int times, float dbl_mul,
                           float dbl_add, float dust_scale, uint32_t site)
{
    int i;
    int rc;
    float rot;
    int32_t side;

    for (i = 0; i < times; i++) {
        /* Projectile.cs 24175-24180 / 24219-24225. Next(2) then NextDouble
         * feed Cos/Sin; NewDust is culled before its RNG. */
        rot = vec2_to_rotation(proj->velocity.x, proj->velocity.y);
        side = tr_rng_next_max(&sim->main_rand, 2, site);
        if (side == 1)
            rot += -1.0f * (k_pi() / 2.0f);
        else
            rot += 1.0f * (k_pi() / 2.0f);
        (void)((float)tr_rng_next_double(&sim->main_rand, site) * dbl_mul
               + dbl_add);
        (void)rot;
        rc = culled_newdust(sim, tip_x, tip_y, site);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_set_nogravity_scale(sim, dust_scale);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int smoke_dust_maybe(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            float tip_x, float tip_y, int32_t max_exclusive,
                            uint32_t site)
{
    int rc;
    float t;
    float rx;
    float ry;
    float px;
    float py;

    if (tr_rng_next_max(&sim->main_rand, max_exclusive, site) != 0)
        return TR_TICK_OK;
    t = (float)tr_rng_next_double(&sim->main_rand, site) - 0.5f;
    vec2_rotated_by(proj->velocity.x, proj->velocity.y, 1.5707963705062866,
                    &rx, &ry);
    rx *= t * (float)proj->width;
    ry *= t * (float)proj->width;
    px = tip_x + rx - 4.0f;
    py = tip_y + ry - 4.0f;
    rc = culled_newdust(sim, px, py, site);
    if (rc != TR_TICK_OK)
        return rc;
    return dummy_mul_vel_abs_y(sim);
}

static int beam_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                     float tip_x, float tip_y, int times, float dbl_mul,
                     float dbl_add, float dust_scale, uint32_t site)
{
    int rc;

    rc = spray_dust_loop(sim, proj, tip_x, tip_y, times, dbl_mul, dbl_add,
                         dust_scale, site);
    if (rc != TR_TICK_OK)
        return rc;
    return smoke_dust_maybe(sim, proj, tip_x, tip_y, 5, site);
}

static void fill_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int parent_idx(float ai1)
{
    return tr_f32_to_i32(ai1);
}

static int style84_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    return tr_projectile_kill(sim, proj);
}

int tr_projectile_ai_style_084(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int has_sample;
    float sample_x;
    float sample_y;
    int pidx;
    int rc;
    float num715;
    float num716;
    float num717;
    float samples[3];
    float num718;
    float amount;
    tr_collision_query_t cq;
    int i;
    float sampling_point_x;
    float sampling_point_y;
    float tip_x;
    float tip_y;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 84 has no sim");
    if (!tr_projectile_style84_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 84 type=%d Projectile.cs 23963",
                                (int)proj->type);
    }

    has_sample = 0;
    sample_x = 0.0f;
    sample_y = 0.0f;

    /* Projectile.cs 23966-23967. */
    if (vec2_has_nans(proj->velocity.x, proj->velocity.y)
        || (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f)) {
        proj->velocity.x = 0.0f;
        proj->velocity.y = -1.0f;
    }

    pidx = parent_idx(proj->ai[1]);

    if (proj->type == 455) {
        tr_tick_npc_t *npc;
        if (pidx < 0 || pidx >= TR_TICK_SIM_NPC_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 84 type 455 npc index Projectile.cs 23969");
        }
        npc = &sim->npcs[pidx];
        if (npc->active && npc->type == 396) {
            float ang_x;
            float ang_y;
            float vx;
            float vy;
            if (npc->ai[0] == -2.0f)
                return style84_kill(sim, proj);
            to_rotation_vector2(npc->local_ai[0], &ang_x, &ang_y);
            vec2_from_elipse(ang_x, ang_y, 27.0f * npc->local_ai[1],
                             59.0f * npc->local_ai[1], &vx, &vy);
            proj->position.x = npc_center_x(npc) + vx
                - (float)proj->width / 2.0f;
            proj->position.y = npc_center_y(npc) + vy
                - (float)proj->height / 2.0f;
        } else if (npc->active && npc->type == 400) {
            float ang_x;
            float ang_y;
            float vx;
            float vy;
            to_rotation_vector2(npc->local_ai[0], &ang_x, &ang_y);
            vec2_from_elipse(ang_x, ang_y, 30.0f * npc->local_ai[1],
                             30.0f * npc->local_ai[1], &vx, &vy);
            proj->position.x = npc_center_x(npc) + vx
                - (float)proj->width / 2.0f;
            proj->position.y = npc_center_y(npc) + vy
                - (float)proj->height / 2.0f;
        } else {
            return style84_kill(sim, proj);
        }
    } else if (proj->type == 537) {
        tr_tick_npc_t *npc;
        if (pidx < 0 || pidx >= TR_TICK_SIM_NPC_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 84 type 537 npc index Projectile.cs 23982");
        }
        npc = &sim->npcs[pidx];
        if (!(npc->active && npc->type == 411))
            return style84_kill(sim, proj);
        proj->position.x = npc_center_x(npc) + (float)(npc->direction * 6)
            - (float)proj->width / 2.0f;
        proj->position.y = npc_center_y(npc) + -4.0f
            - (float)proj->height / 2.0f + (0.0f - npc->gfx_off_y);
    } else if (proj->type == 461) {
        tr_tick_projectile_t *parent;
        float nx;
        float ny;
        if (pidx < 0 || pidx >= TR_TICK_SIM_PROJECTILE_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 84 type 461 parent index Projectile.cs 23986");
        }
        parent = &sim->projectiles[pidx];
        if (!(parent->active && parent->type == 460))
            return style84_kill(sim, proj);
        vec2_normalize(parent->velocity.x, parent->velocity.y, &nx, &ny);
        proj->position.x = center_x(parent) + nx * 16.0f
            - (float)proj->width / 2.0f;
        proj->position.y = center_y(parent) + ny * 16.0f
            - (float)proj->height / 2.0f + (0.0f - parent->gfx_off_y);
        proj->velocity.x = nx;
        proj->velocity.y = ny;
    } else if (proj->type == 642) {
        tr_tick_projectile_t *parent;
        float vx;
        float vy;
        float rx;
        float ry;
        float ang;
        if (pidx < 0 || pidx >= TR_TICK_SIM_PROJECTILE_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 84 type 642 parent index Projectile.cs 23991");
        }
        parent = &sim->projectiles[pidx];
        if (!(parent->active && parent->type == 641))
            return style84_kill(sim, proj);
        set_center(proj, center_x(parent), center_y(parent));
        to_rotation_vector2(proj->ai[0], &vx, &vy);
        ang = (float)(-parent->direction) * (k_pi() / 3.0f) / 50.0f;
        vec2_rotated_by(vx, vy, (double)ang, &rx, &ry);
        proj->ai[0] = vec2_to_rotation(rx, ry);
        vec2_normalize(rx, ry, &proj->velocity.x, &proj->velocity.y);
    } else {
        tr_tick_projectile_t *parent;
        float num705;
        float nx;
        float ny;
        float num706;
        float num707;
        float zero2x;
        float zero2y;
        float num708;
        float num709;
        float num710;
        float num711;
        float uyx;
        float uyy;
        float zsx;
        float zsy;
        float prot;
        float prx;
        float pry;
        tr_tick_player_t *pl;
        int hit;

        if (proj->type != 632)
            return style84_kill(sim, proj);
        if (pidx < 0 || pidx >= TR_TICK_SIM_PROJECTILE_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 84 type 632 parent index Projectile.cs 23999");
        }
        parent = &sim->projectiles[pidx];
        if (!(parent->active && parent->type == 633))
            return style84_kill(sim, proj);

        /* Projectile.cs 24004-24053. */
        num705 = (float)tr_f32_to_i32(proj->ai[0]) - 2.5f;
        vec2_normalize(parent->velocity.x, parent->velocity.y, &nx, &ny);
        num706 = num705 * (k_pi() / 6.0f);
        num707 = 20.0f;
        zero2x = 0.0f;
        zero2y = 0.0f;
        num708 = 1.0f;
        num709 = 15.0f;
        num710 = -2.0f;
        if (parent->ai[0] < 180.0f) {
            num708 = 1.0f - parent->ai[0] / 180.0f;
            num709 = 20.0f - parent->ai[0] / 180.0f * 14.0f;
            if (parent->ai[0] < 120.0f) {
                num707 = 20.0f - 4.0f * (parent->ai[0] / 120.0f);
                set_opacity(proj, parent->ai[0] / 120.0f * 0.4f);
            } else {
                num707 = 16.0f - 10.0f * ((parent->ai[0] - 120.0f) / 60.0f);
                set_opacity(proj, 0.4f + (parent->ai[0] - 120.0f) / 60.0f * 0.6f);
            }
            num710 = -22.0f + parent->ai[0] / 180.0f * 20.0f;
        } else {
            num708 = 0.0f;
            num707 = 1.75f;
            num709 = 6.0f;
            set_opacity(proj, 1.0f);
            num710 = -2.0f;
        }
        num711 = (parent->ai[0] + num705 * num707) / (num707 * 6.0f)
            * (k_pi() * 2.0f);
        vec2_rotated_by(0.0f, 1.0f, (double)num711, &uyx, &uyy);
        num706 = uyy * (k_pi() / 6.0f) * num708;
        zsx = uyx * 4.0f;
        zsy = uyy * num709;
        prot = vec2_to_rotation(parent->velocity.x, parent->velocity.y);
        vec2_rotated_by(zsx, zsy, (double)prot, &zero2x, &zero2y);
        proj->position.x = center_x(parent) + nx * 16.0f
            - (float)proj->width / 2.0f;
        proj->position.y = center_y(parent) + ny * 16.0f
            - (float)proj->height / 2.0f + (0.0f - parent->gfx_off_y);
        to_rotation_vector2(prot, &prx, &pry);
        proj->position.x += prx * num710;
        proj->position.y += pry * num710;
        proj->position.x += zero2x;
        proj->position.y += zero2y;
        vec2_rotated_by(nx, ny, (double)num706, &proj->velocity.x,
                        &proj->velocity.y);
        proj->scale = 1.4f * (1.0f - num708);
        proj->damage = parent->damage;
        if (parent->ai[0] >= 180.0f) {
            proj->damage *= 3;
            has_sample = 1;
            sample_x = center_x(parent);
            sample_y = center_y(parent);
        }
        if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented type 632 owner Projectile.cs 24049");
        }
        pl = &sim->players[proj->owner];
        fill_cq(sim, &cq);
        hit = tr_collision_can_hit_line(&cq,
                                        pl->position.x + (float)pl->width * 0.5f,
                                        pl->position.y + (float)pl->height * 0.5f,
                                        0, 0,
                                        center_x(parent), center_y(parent),
                                        0, 0);
        if (!hit) {
            has_sample = 1;
            sample_x = pl->position.x + (float)pl->width * 0.5f;
            sample_y = pl->position.y + (float)pl->height * 0.5f;
        }
        proj->friendly = parent->ai[0] > 30.0f ? 1u : 0u;
    }

    /* Projectile.cs 24055-24056. */
    if (vec2_has_nans(proj->velocity.x, proj->velocity.y)
        || (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f)) {
        proj->velocity.x = 0.0f;
        proj->velocity.y = -1.0f;
    }

    if (proj->type == 461) {
        float s;
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 300.0f)
            return style84_kill(sim, proj);
        s = (float)sin((double)(proj->ai[0] * k_pi() / 300.0f)) * 10.0f;
        proj->scale = s;
        if (proj->scale > 1.0f)
            proj->scale = 1.0f;
    }

    if (proj->type == 455) {
        float num712;
        float s;
        if (proj->local_ai[0] == 0.0f) {
            /* SoundEngine.PlaySound skipped under Main.dedServ. */
        }
        num712 = 1.0f;
        pidx = parent_idx(proj->ai[1]);
        if (pidx >= 0 && pidx < TR_TICK_SIM_NPC_CAP
            && sim->npcs[pidx].type == 400)
            num712 = 0.4f;
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 180.0f)
            return style84_kill(sim, proj);
        s = (float)sin((double)(proj->local_ai[0] * k_pi() / 180.0f)) * 10.0f
            * num712;
        proj->scale = s;
        if (proj->scale > num712)
            proj->scale = num712;
    }

    if (proj->type == 642) {
        float s;
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 50.0f)
            return style84_kill(sim, proj);
        s = (float)sin((double)(proj->local_ai[0] * k_pi() / 50.0f)) * 10.0f
            * 1.0f;
        proj->scale = s;
        if (proj->scale > 1.0f)
            proj->scale = 1.0f;
    }

    if (proj->type == 537) {
        float s;
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 90.0f)
            return style84_kill(sim, proj);
        s = (float)sin((double)(proj->local_ai[0] * k_pi() / 90.0f)) * 10.0f
            * 0.8f;
        proj->scale = s;
        if (proj->scale > 0.8f)
            proj->scale = 0.8f;
    }

    /* Projectile.cs 24115-24120. */
    num715 = vec2_to_rotation(proj->velocity.x, proj->velocity.y);
    if (proj->type == 455)
        num715 += proj->ai[0];
    proj->rotation = num715 - k_pi() / 2.0f;
    to_rotation_vector2(num715, &proj->velocity.x, &proj->velocity.y);

    num716 = 0.0f;
    num717 = 0.0f;
    sampling_point_x = center_x(proj);
    sampling_point_y = center_y(proj);
    if (has_sample) {
        sampling_point_x = sample_x;
        sampling_point_y = sample_y;
    }
    if (proj->type == 455) {
        num716 = 3.0f;
        num717 = (float)proj->width;
    } else if (proj->type == 461) {
        num716 = 2.0f;
        num717 = 0.0f;
    } else if (proj->type == 642) {
        num716 = 2.0f;
        num717 = 0.0f;
    } else if (proj->type == 632) {
        num716 = 2.0f;
        num717 = 0.0f;
    } else if (proj->type == 537) {
        num716 = 2.0f;
        num717 = 0.0f;
    }

    /* Collision.LaserScan. Collision.cs 3102. Width 0 makes every sample
     * identical, so the 3-sample helper matches a 2-sample average. */
    samples[0] = 0.0f;
    samples[1] = 0.0f;
    samples[2] = 0.0f;
    fill_cq(sim, &cq);
    if (tr_collision_laser_scan(&cq, sampling_point_x, sampling_point_y,
                                proj->velocity.x, proj->velocity.y,
                                num717 * proj->scale, 2400.0f, samples)
        != TR_CQ_OK) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "LaserScan threw Projectile.cs 24149");
    }
    num718 = 0.0f;
    {
        int32_t nscan = tr_f32_to_i32(num716);
        if (nscan < 1)
            nscan = 1;
        if (nscan > 3)
            nscan = 3;
        for (i = 0; i < nscan; i++)
            num718 += samples[i];
        num718 /= num716;
    }

    amount = 0.5f;
    if (proj->type == 455) {
        tr_tick_npc_t *npc;
        pidx = parent_idx(proj->ai[1]);
        if (pidx >= 0 && pidx < TR_TICK_SIM_NPC_CAP) {
            npc = &sim->npcs[pidx];
            if (npc->type == 396) {
                tr_tick_player_t *pl;
                int32_t t = npc->target;
                int hit;
                if (t < 0 || t >= TR_TICK_SIM_PLAYER_CAP) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented type 455 target Projectile.cs 24160");
                }
                pl = &sim->players[t];
                fill_cq(sim, &cq);
                hit = tr_collision_can_hit_line(&cq, npc->position.x,
                                                npc->position.y, npc->width,
                                                npc->height, pl->position.x,
                                                pl->position.y, pl->width,
                                                pl->height);
                if (!hit) {
                    float dx = npc_center_x(npc)
                        - (pl->position.x + (float)pl->width * 0.5f);
                    float dy = npc_center_y(npc)
                        - (pl->position.y + (float)pl->height * 0.5f);
                    float dist = vec2_len(dx, dy) + 150.0f;
                    if (dist < 2400.0f)
                        num718 = dist;
                    else
                        num718 = 2400.0f;
                    amount = 0.75f;
                }
            }
        }
    }
    if (proj->type == 632)
        amount = 0.75f;

    proj->local_ai[1] = math_helper_lerp(proj->local_ai[1], num718, amount);

    if (proj->type == 455) {
        tip_x = center_x(proj) + proj->velocity.x * (proj->local_ai[1] - 14.0f);
        tip_y = center_y(proj) + proj->velocity.y * (proj->local_ai[1] - 14.0f);
        rc = beam_dust(sim, proj, tip_x, tip_y, 2, 2.0f, 2.0f, 1.7f, 24176u);
        if (rc != TR_TICK_OK)
            return rc;
        /* PlotTileLine CastLight is Lighting.AddLight. Presentation. */
    } else if (proj->type == 642) {
        tip_x = center_x(proj) + proj->velocity.x * (proj->local_ai[1] - 14.0f);
        tip_y = center_y(proj) + proj->velocity.y * (proj->local_ai[1] - 14.0f);
        rc = beam_dust(sim, proj, tip_x, tip_y, 2, 2.0f, 2.0f, 1.7f, 24197u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type == 461) {
        tip_x = center_x(proj) + proj->velocity.x * (proj->local_ai[1] - 8.0f);
        tip_y = center_y(proj) + proj->velocity.y * (proj->local_ai[1] - 8.0f);
        rc = beam_dust(sim, proj, tip_x, tip_y, 2, 0.8f, 1.0f, 1.2f, 24220u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type == 537) {
        float num735;
        int32_t num736;
        int32_t max_value2;
        num735 = math_helper_clamp(math_helper_lerp(0.0f, 1.0f,
                                                    proj->local_ai[0] / 30.0f),
                                   0.0f, 1.0f);
        tip_x = center_x(proj) + proj->velocity.x * (proj->local_ai[1] - 8.0f);
        tip_y = center_y(proj) + proj->velocity.y * (proj->local_ai[1] - 8.0f);
        num736 = tr_f32_to_i32(2.0f * num735);
        if (num736 > 0) {
            rc = spray_dust_loop(sim, proj, tip_x, tip_y, num736, 0.8f, 1.0f,
                                 1.2f, 24247u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        max_value2 = 5 + tr_f32_to_i32((1.0f - num735) * 5.0f);
        rc = smoke_dust_maybe(sim, proj, tip_x, tip_y, max_value2, 24256u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 24268-24269. Math.Abs(localAI[1] - num718). */
    {
        float ad = proj->local_ai[1] - num718;
        if (ad < 0.0f)
            ad = 0.0f - ad;
        if (proj->type != 632 || !(ad < 100.0f) || !(proj->scale > 0.15f))
            return TR_TICK_OK;
    }

    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Last Prism dust/shader Projectile.cs 24268");
}
