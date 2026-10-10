/* Exact port of Projectile.VanillaAI aiStyle 80 (Martian rocket).
 * Oracle: Projectile.cs 23591-23674 inline body. Census ai_styles.json
 * projectile style=80 types=[448]. Kill explosion at Projectile.cs 53313-53343.
 *
 * Supported type: Martian Rocket 448. Unknown types fail closed.
 * Dust.NewDust is real (netMode is 0 so the dedicated-server
 * early return is skipped). SoundEngine.PlaySound is skipped under Main.dedServ.
 * Gore.NewGore runs at netMode 0.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style80_types[] = { 448 };

int tr_projectile_style80_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style80_types) / sizeof(k_style80_types[0]); i++) {
        if (k_style80_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    return (float)3.14159265358979323846;
}

static double pi_d(void)
{
    return 3.14159265358979323846;
}

static tr_tick_vec2_t vec2(float x, float y)
{
    tr_tick_vec2_t v;
    v.x = x;
    v.y = y;
    return v;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    /* Entity.Center. Entity.cs 75-78. Integer width/height halves. */
    return vec2(pos.x + (float)(w / 2), pos.y + (float)(h / 2));
}

static float vec2_len(tr_tick_vec2_t v)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
}

static tr_tick_vec2_t vec2_normalize(tr_tick_vec2_t v)
{
    /* FNA Vector2.Normalize(Vector2). */
    float inv;
    tr_tick_vec2_t r;
    inv = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    r.x = v.x * inv;
    r.y = v.y * inv;
    return r;
}

static float vec2_to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t vec2_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center defaults to (0,0). */
    float c;
    float s;
    tr_tick_vec2_t r;
    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = 0.0f + (p.x * c - p.y * s); /* center (0, 0) + ...: -0 becomes +0 */
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    return tr_ck_section_field_fast(sec, name);
}

static int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int ck_set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || (f->kind != TR_CK_KIND_U8 && f->kind != TR_CK_KIND_I8))
        return -1;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else
        f->i8v = (int8_t)v;
    return 0;
}

static int ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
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

static int d80(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type,
               int32_t alpha, float scale, int32_t *ds)
{
    *ds = 6000;
    return tr_npc_dust_new(sim, x, y, w, h, type, 0.0f, 0.0f, alpha, 0, 0, 0, 0, scale, ds);
}

static int style80_ring_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int count,
                             float ry)
{
    /* Projectile.cs 23602-23611 (8, ry 8) and 23639-23649 (4, ry 4). */
    int i;
    int rc;
    tr_tick_vec2_t center;
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t unit_y;
    float ang;

    center = entity_center(proj->position, proj->width, proj->height);
    for (i = 0; i < count; i++) {
        int32_t ds;

        spinning = vec2(-8.0f, 0.0f);
        ang = (float)i * pi_f() / 4.0f;
        unit_y = vec2_rotated_by(vec2(0.0f, 1.0f), (double)ang);
        spinning.x += (-unit_y.x) * 2.0f;
        spinning.y += (-unit_y.y) * ry;
        spinning = vec2_rotated_by(spinning, (double)(proj->rotation - pi_f() / 2.0f));
        rc = d80(sim, center.x, center.y, 0, 0, 228, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", center.x + spinning.x,
                                      center.y + spinning.y);
        /* velocity * 0f keeps the sign of zero. */
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * 0.0f,
                                      proj->velocity.y * 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style80_arm_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    return style80_ring_dust(sim, proj, 8, 8.0f);
}

static int style80_homing_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    return style80_ring_dust(sim, proj, 4, 4.0f);
}

static int style80_trail_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 23659-23665. */
    int num670;
    int rc;
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector55;

    center = entity_center(proj->position, proj->width, proj->height);
    for (num670 = 0; (float)num670 < 1.0f + proj->ai[0]; num670++) {
        int32_t ds;

        vector55 = vec2_rotated_by(vec2(0.0f, 1.0f), (double)proj->rotation);
        vector55.x = vector55.x * 8.0f * (float)(num670 + 1);
        vector55.y = vector55.y * 8.0f * (float)(num670 + 1);
        rc = d80(sim, center.x, center.y, 0, 0, 228, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", center.x + vector55.x,
                                      center.y + vector55.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;

    /* Gore.NewGore. Gore.cs 1092-1151. netMode 2 returns 600 before RNG;
     * identity netMode is 0, so the body runs. ChildSafety.Disabled is true. */
    if (tr_tick_cosmetic_server(sim)) /* Gore.cs 1094; abort tapes, oracle 0123 */
        return TR_TICK_OK;
    if (type <= 0)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 53335");
    arr = &f->value;
    num = 600;
    for (i = 0; i < arr->n && i < 600; i++) {
        tr_ck_value_t *active;
        obj = &arr->u.seq.items[i];
        active = ck_obj_field(obj, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (num == 600)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        ck_set_u8(frame, "ColumnCount", 1);
        ck_set_u8(frame, "RowCount", 1);
        ck_set_u8(frame, "_currentColumn", 0);
        ck_set_u8(frame, "_currentRow", 0);
    }
    ck_set_u8(obj, "frameCounter", 0);
    ck_set_bool(obj, "behindTiles", 0);
    ck_set_f32(obj, "light", 0.0f);
    ck_set_vec2(obj, "position", x, y);
    dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    vy -= (float)dy * 0.1f;
    vx += (float)dx * 0.1f;
    ck_set_vec2(obj, "velocity", vx, vy);
    ck_set_i32(obj, "type", type);
    ck_set_bool(obj, "active", 1);
    ck_set_i32(obj, "alpha", 0);
    ck_set_f32(obj, "rotation", 0.0f);
    ck_set_f32(obj, "scale", scale);
    if (type == 61 || type == 62 || type == 63)
        ck_set_bool(obj, "sticky", 0);
    return TR_TICK_OK;
}

static int gore_patch_kill_vel(tr_tick_sim_t *sim)
{
    /* Projectile.cs 53336-53339. After NewGore: velocity *= 0.3 then jitter. */
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *active;
    tr_ck_value_t *vel;
    int32_t gi;
    int32_t dx;
    int32_t dy;

    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return TR_TICK_OK;
    for (gi = 0; gi < f->value.n && gi < 600; gi++) {
        obj = &f->value.u.seq.items[gi];
        active = ck_obj_field(obj, "active");
        if (!active || active->kind != TR_CK_KIND_BOOL || !active->b)
            continue;
        vel = ck_obj_field(obj, "velocity");
        if (!vel || vel->kind != TR_CK_KIND_VEC2)
            continue;
        vel->u.vec2.x *= 0.3f;
        vel->u.vec2.y *= 0.3f;
        dx = tr_rng_next_range(&sim->main_rand, -10, 11, 53338u);
        dy = tr_rng_next_range(&sim->main_rand, -10, 11, 53339u);
        vel->u.vec2.x += (float)dx * 0.05f;
        vel->u.vec2.y += (float)dy * 0.05f;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static uint8_t player_find_closest(const tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                   int32_t width, int32_t height)
{
    /* Player.FindClosest. Player.cs 3342-3363. */
    uint8_t result;
    int32_t i;
    float num;
    float num2;
    const tr_tick_player_t *pl;

    result = 0;
    for (i = 0; i < 255; i++) {
        pl = &sim->players[i];
        if (pl->active) {
            result = (uint8_t)i;
            break;
        }
    }
    num = -1.0f;
    for (i = 0; i < 255; i++) {
        pl = &sim->players[i];
        if (!pl->active || pl->dead)
            continue;
        num2 = fabsf(pl->position.x + (float)(pl->width / 2)
                     - (pos.x + (float)(width / 2)))
            + fabsf(pl->position.y + (float)(pl->height / 2)
                    - (pos.y + (float)(height / 2)));
        if (num == -1.0f || num2 < num) {
            num = num2;
            result = (uint8_t)i;
        }
    }
    return result;
}

int tr_projectile_ai_style_080_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    int32_t gt;
    float gx;
    float gy;
    int32_t nx;
    int32_t ny;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 80 Kill has no sim");
    if (!tr_projectile_style80_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 80 type=%d Projectile.cs 53313",
                                (int)proj->type);
    }

    /* Projectile.cs 53313-53342. PlaySound skipped under dedServ.
     * position = Center; width = height = 112; then recentre. */
    tr_projectile_resize(proj, 112, 112);

    /* Projectile.cs 53319-53332. */
    for (n = 0; n < 4; n++) {
        int32_t ds;

        rc = d80(sim, proj->position.x, proj->position.y, proj->width, proj->height, 31, 100,
                 1.5f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 40; n++) {
        int32_t ds;

        rc = d80(sim, proj->position.x, proj->position.y, proj->width, proj->height, 228, 0,
                 2.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = d80(sim, proj->position.x, proj->position.y, proj->width, proj->height, 228, 100,
                 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 53334-53340. Argument RNG then NewGore then jitter. */
    nx = tr_rng_next_max(&sim->main_rand, 100, 53335u);
    ny = tr_rng_next_max(&sim->main_rand, 100, 53335u);
    gt = tr_rng_next_range(&sim->main_rand, 61, 64, 53335u);
    gx = proj->position.x + (float)(proj->width * nx) / 100.0f - 10.0f;
    gy = proj->position.y + (float)(proj->height * ny) / 100.0f - 10.0f;
    rc = gore_new(sim, gx, gy, 0.0f, 0.0f, gt, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    rc = gore_patch_kill_vel(sim);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_080(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t num672;
    tr_tick_vec2_t center;
    tr_tick_vec2_t pcenter;
    float dist;
    float num659;
    float num665;
    float num666;
    double num667;
    const tr_tick_player_t *pl;
    int32_t idx;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 80 has no sim");
    if (!tr_projectile_style80_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 80 type=%d Projectile.cs 23591",
                                (int)proj->type);
    }

    /* Projectile.cs 23593-23650. */
    if (proj->ai[0] == 0.0f && proj->ai[1] > 0.0f) {
        proj->ai[1] -= 1.0f;
    } else if (proj->ai[0] == 0.0f && proj->ai[1] == 0.0f) {
        proj->ai[0] = 1.0f;
        proj->ai[1] = (float)(int)player_find_closest(sim, proj->position,
                                                      proj->width, proj->height);
        proj->net_update = 1;
        num659 = vec2_len(proj->velocity);
        {
            tr_tick_vec2_t n = vec2_normalize(proj->velocity);
            float boost = num659 + 4.0f;
            proj->velocity.x = n.x * boost;
            proj->velocity.y = n.y * boost;
        }
        rc = style80_arm_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->ai[0] == 1.0f) {
        proj->tile_collide = 1;
        proj->local_ai[1] += 1.0f;
        /* num662 = 180f, num663 = 0f, num664 = 30f. Projectile.cs 23616-23636. */
        if (proj->local_ai[1] == 180.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        if (proj->local_ai[1] >= 0.0f && proj->local_ai[1] < 30.0f) {
            idx = (int32_t)proj->ai[1];
            if (idx < 0 || idx >= 255)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented style 80 ai[1] player index Projectile.cs 23625");
            pl = &sim->players[idx];
            center = entity_center(proj->position, proj->width, proj->height);
            pcenter = entity_center(pl->position, pl->width, pl->height);
            num665 = vec2_to_rotation(proj->velocity);
            num666 = vec2_to_rotation(vec2(pcenter.x - center.x,
                                           pcenter.y - center.y));
            /* float subtract, then widen. Projectile.cs 23628. */
            num667 = (double)(num666 - num665);
            if (num667 > pi_d())
                num667 -= pi_d() * 2.0;
            if (num667 < -pi_d())
                num667 += pi_d() * 2.0;
            proj->velocity = vec2_rotated_by(proj->velocity,
                                             num667 * 0.20000000298023224);
        }
        if (fmodf(proj->local_ai[1], 5.0f) == 0.0f) {
            rc = style80_homing_dust(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 23652-23657. */
    proj->rotation = vec2_to_rotation(proj->velocity) + pi_f() / 2.0f;
    proj->frame_counter += 1;
    if (proj->frame_counter >= 3) {
        proj->frame_counter = 0;
        proj->frame += 1;
        if (proj->frame >= 3)
            proj->frame = 0;
    }

    rc = style80_trail_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 23667-23673. */
    center = entity_center(proj->position, proj->width, proj->height);
    for (num672 = 0; num672 < 255; num672++) {
        pl = &sim->players[num672];
        if (!pl->active || pl->dead)
            continue;
        pcenter = entity_center(pl->position, pl->width, pl->height);
        dist = vec2_len(vec2(pcenter.x - center.x, pcenter.y - center.y));
        if (dist <= 42.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        }
    }
    return TR_TICK_OK;
}
