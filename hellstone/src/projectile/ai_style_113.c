/* Exact port of Projectile.VanillaAI aiStyle 113 (ProjAIStyleID.StickProjectile).
 * Oracle: Projectile.cs 26543-26685 inline body. Kill visuals 53626-53662
 * (598), 51855-51862 (614), 53643-53658 (971). Census ai_styles.json
 * projectile style=113.
 *
 * Supported types: 598 (Bone Javelin), 614 (Bone Thrower javelin),
 * 636 (Daybreak), 971, 975. Other types fail closed. Dust.NewDust
 * is real. Lighting.AddLight and PlaySound are skipped under
 * Main.dedServ. Type 636 TrailingMode 0 uses a 20-long oldPos; the typed
 * sim binds 10, so a full Update of 636 fail-closes in post-AI.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style113_types[] = { 598, 614, 636, 971, 975 };

int tr_projectile_style113_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style113_types) / sizeof(k_style113_types[0]); i++) {
        if (k_style113_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    /* (float)Math.PI. Projectile.cs 26587. */
    return (float)3.14159265358979323846;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static tr_tick_vec2_t vec_norm(tr_tick_vec2_t v)
{
    float len = vec_len(v);
    tr_tick_vec2_t o;
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    o.x = v.x * (1.0f / len);
    o.y = v.y * (1.0f / len);
    return o;
}

static tr_tick_vec2_t rot_vec2(float ang)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    tr_tick_vec2_t v;
    v.x = (float)cos((double)ang);
    v.y = (float)sin((double)ang);
    return v;
}

static float to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static void set_center(tr_tick_vec2_t *pos, int32_t w, int32_t h, tr_tick_vec2_t c)
{
    pos->x = c.x - (float)(w / 2);
    pos->y = c.y - (float)(h / 2);
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. attacker unused, ignoreDontTakeDamage false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage || npc->friendly || npc->immortal)
        return 0;
    return 1;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static int dust_set_nogravity(tr_ck_value_t *slot)
{
    tr_ck_value_t *v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return -1;
    v->b = 1;
    return 0;
}

static int dust_mul_vel(tr_ck_value_t *slot, float s)
{
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x *= s;
    v->u.vec2.y *= s;
    return 0;
}

static int dust_add_vel(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
    return 0;
}

static int dust_real(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type,
                     float scale, tr_ck_value_t **out, int32_t *out_ds)
{
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, x, y, w, h, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, scale, &ds);

    *out = rc == TR_TICK_OK ? tr_npc_dust_obj(sim, ds) : NULL;
    *out_ds = ds;
    return rc;
}

static int dust_blend_pos_center(tr_ck_value_t *slot, tr_tick_vec2_t center)
{
    tr_ck_value_t *v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x = (v->u.vec2.x + center.x) / 2.0f;
    v->u.vec2.y = (v->u.vec2.y + center.y) / 2.0f;
    return 0;
}

static int dust_set_pos_vel(tr_ck_value_t *slot, tr_tick_vec2_t pos, tr_tick_vec2_t vel)
{
    tr_ck_value_t *p = ck_obj_field(slot, "position");
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!p || p->kind != TR_CK_KIND_VEC2 || !v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    p->u.vec2.x = pos.x;
    p->u.vec2.y = pos.y;
    v->u.vec2.x = vel.x;
    v->u.vec2.y = vel.y;
    return 0;
}

static int dust_set_scale(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 = scale;
    return 0;
}

static int dust_set_color(tr_ck_value_t *slot, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    tr_ck_value_t *v = ck_obj_field(slot, "color");
    if (!v || v->kind != TR_CK_KIND_COLOR)
        return -1;
    v->u.color.r = r;
    v->u.color.g = g;
    v->u.color.b = b;
    v->u.color.a = a;
    return 0;
}

static tr_tick_vec2_t next_vec2_circular_edge(tr_tick_sim_t *sim, float hw, float hh,
                                              uint32_t site)
{
    /* Utils.NextVector2CircularEdge via NextVector2Unit. Utils.cs 762-765. */
    float range = pi_f() * 2.0f;
    float ang = range * (float)tr_rng_next_double(&sim->main_rand, site);
    tr_tick_vec2_t u = rot_vec2(ang);
    tr_tick_vec2_t v;
    v.x = u.x * hw;
    v.y = u.y * hh;
    return v;
}

static int style113_stuck_dust_975_spawn(tr_tick_sim_t *sim, tr_tick_vec2_t center)
{
    int i;
    int rc;
    int32_t ds;
    tr_ck_value_t *slot;
    tr_tick_vec2_t zero;

    /* Projectile.cs 26669-26675. NextVector2CircularEdge before NewDustPerfect. */
    zero.x = 0.0f;
    zero.y = 0.0f;
    for (i = 0; i < 10; i++) {
        tr_tick_vec2_t vel = next_vec2_circular_edge(sim, 4.0f, 4.0f, 26670u);
        rc = dust_real(sim, center.x, center.y, 0, 0, 5, 1.5f, &slot, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        if (dust_set_pos_vel(slot, center, zero) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] pos/vel");
        if (dust_set_scale(slot, 1.5f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");
        if (dust_set_pos_vel(slot, center, vel) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
        if (dust_set_nogravity(slot) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
        /* The tree pool is still the live copy; mirror the slot into
         * sim->dust[] for the typed readers landing later. */
        rc = tr_world_dust_typed_sync_slot(sim, ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_113(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num901;
    int32_t num907;
    int32_t num908;
    int flag52;
    int flag53;
    tr_tick_vec2_t center17;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 113 has no sim");
    if (!tr_projectile_style113_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 113 type=%d Projectile.cs 26543",
                                (int)proj->type);
    }

    /* Projectile.cs 26544-26552. */
    num901 = 25;
    if (proj->type == 614)
        num901 = 63;
    if (proj->alpha > 0)
        proj->alpha -= num901;
    if (proj->alpha < 0)
        proj->alpha = 0;

    /* Projectile.cs 26554-26589. */
    if (proj->ai[0] == 0.0f) {
        if (proj->type == 614) {
            int32_t idx = (int32_t)proj->ai[1];
            const tr_tick_npc_t *npc;
            tr_tick_vec2_t vector137;
            tr_tick_vec2_t pc;
            tr_tick_vec2_t nc;
            float num904;

            if (idx < 0 || idx >= sim->npc_count || idx >= TR_TICK_CS_MAX_NPCS)
                npc = NULL;
            else
                npc = &sim->npcs[idx];
            if (!npc || !npc_can_be_chased(npc))
                return tr_projectile_kill(sim, proj);

            pc = entity_center(proj->position, proj->width, proj->height);
            nc = entity_center(npc->position, npc->width, npc->height);
            vector137.x = nc.x - pc.x;
            vector137.y = nc.y - pc.y;
            if (vector137.x != 0.0f || vector137.y != 0.0f) {
                vector137 = vec_norm(vector137);
                vector137.x *= 14.0f;
                vector137.y *= 14.0f;
            }
            num904 = 5.0f;
            {
                /* Projectile.cs vector137 blend: FNA Vector2 / float multiplies by 1 / divider. */
                float inv_div = 1.0f / num904;
                proj->velocity.x = (proj->velocity.x * (num904 - 1.0f) + vector137.x) * inv_div;
                proj->velocity.y = (proj->velocity.y * (num904 - 1.0f) + vector137.y) * inv_div;
            }
        } else {
            proj->ai[1] += 1.0f;
            if (proj->ai[1] >= 45.0f) {
                float num905 = 0.98f;
                float num906 = 0.35f;
                if (proj->type == 636) {
                    num905 = 0.995f;
                    num906 = 0.15f;
                }
                proj->ai[1] = 45.0f;
                proj->velocity.x *= num905;
                proj->velocity.y += num906;
            }
            proj->rotation = to_rotation(proj->velocity) + pi_f() / 2.0f;
        }
    }

    /* Projectile.cs 26591-26678. Stick-in-NPC. */
    if (proj->ai[0] == 1.0f) {
        center17 = entity_center(proj->position, proj->width, proj->height);
        proj->ignore_water = 1;
        proj->tile_collide = 0;
        num907 = 15;
        if (proj->type == 636)
            num907 = 5 * (proj->extra_updates + 1);
        if (proj->type == 971)
            num907 = 9 * (proj->extra_updates + 1);
        if (proj->type == 975)
            num907 = 9 * (proj->extra_updates + 1);

        flag52 = 0;
        flag53 = 0;
        proj->local_ai[0] += 1.0f;
        if (fmodf(proj->local_ai[0], 30.0f) == 0.0f)
            flag53 = 1;

        num908 = (int32_t)proj->ai[1];
        if (proj->local_ai[0] >= (float)(60 * num907)) {
            flag52 = 1;
        } else if (num908 < 0 || num908 >= 200) {
            flag52 = 1;
        } else if (num908 < sim->npc_count && sim->npcs[num908].active
                   && !sim->npcs[num908].dont_take_damage) {
            tr_tick_vec2_t nc;
            tr_tick_vec2_t stuck;
            nc = entity_center(sim->npcs[num908].position,
                               sim->npcs[num908].width,
                               sim->npcs[num908].height);
            stuck.x = nc.x - proj->velocity.x * 2.0f;
            stuck.y = nc.y - proj->velocity.y * 2.0f;
            set_center(&proj->position, proj->width, proj->height, stuck);
            proj->gfx_off_y = sim->npcs[num908].gfx_off_y;
            if (flag53) {
                /* Main.npc[num908].HitEffect(0, 1.0). Projectile.cs 26622. */
                int hrc = tr_npc_combat_hit_effect_dmg(sim, &sim->npcs[num908], 0, 1.0);

                if (hrc != TR_TICK_OK)
                    return hrc;
            }
        } else {
            flag52 = 1;
        }

        if (flag52) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }

        if (!flag52 && proj->type == 971) {
            if (num908 > 0 && num908 < 200 && (proj->time_left % 2) == 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented aiStyle 113 type 971 stuck dust Projectile.cs 26632");
            }
            if (proj->local_ai[1] == 0.0f) {
                proj->local_ai[1] = 1.0f;
                proj->rotation = to_rotation(proj->velocity) + pi_f() / 2.0f;
            }
        }

        if (!flag52 && proj->type == 975) {
            if (num908 > 0 && num908 < 200 && (proj->time_left % 2) == 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented aiStyle 113 type 975 stuck dust Projectile.cs 26647");
            }
            if (proj->local_ai[1] == 0.0f) {
                proj->local_ai[1] = 1.0f;
                proj->rotation = to_rotation(proj->velocity) + pi_f() / 2.0f;
                rc = style113_stuck_dust_975_spawn(sim, center17);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* Projectile.cs 26680-26684. */
    if (proj->type == 614)
        return tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.2f, 0.6f, 0.7f);
    if (proj->type == 636)
        return tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.8f, 0.7f, 0.4f);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_113_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int i;
    int rc;
    int32_t ds;
    tr_ck_value_t *slot;
    tr_tick_vec2_t center;
    tr_tick_vec2_t dir;
    tr_tick_vec2_t pos;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 113 Kill has no sim");
    if (!tr_projectile_style113_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 113 type=%d Projectile.cs 50708",
                                (int)proj->type);
    }

    center = entity_center(proj->position, proj->width, proj->height);

    if (proj->type == 636) {
        /* Daybreak. Projectile.cs 51834-51853. */
        static const int32_t k_dt[3] = { 6, 259, 158 };
        int32_t j, k, rc2;

        for (j = 0; j < 6; j += 3) {
            tr_tick_vec2_t op;
            float hx, hy;

            if (tr_projectile_old_pos_at(sim, proj, j, &op) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Kill 636 oldPos[%d] Projectile.cs 51837", (int)j);
            hx = (float)tr_f32_to_i32(op.x);
            hy = (float)tr_f32_to_i32(op.y);
            for (k = 0; k < 5; k++) {
                int32_t dt = k_dt[tr_rng_next_max(&sim->main_rand, 3, 51840u)];
                rc2 = tr_npc_dust_new(sim, hx, hy, proj->width, proj->height, dt,
                                      2.5f * (float)proj->direction, -2.5f, 0, 0, 0, 0, 0, 1.0f,
                                      &ds);
                if (rc2 == TR_TICK_OK)
                    rc2 = tr_npc_dust_set_i32(sim, ds, "alpha", 200);
                if (rc2 == TR_TICK_OK)
                    rc2 = tr_npc_dust_scale_velocity(sim, ds, 2.4f, 2.4f);
                if (rc2 == TR_TICK_OK)
                    rc2 = tr_npc_dust_scale_plus(sim, ds,
                                                 (float)tr_rng_next_double(&sim->main_rand, 51846u));
                if (rc2 != TR_TICK_OK)
                    return rc2;
            }
        }
        if (sim->world.my_player == proj->owner) {
            int32_t pk = (int32_t)(proj - sim->projectiles), ps = -1;
            float a1 = 0.85f + (float)tr_rng_next_double(&sim->main_rand, 51851u) * 1.15f;

            rc2 = tr_projectile_new(sim, proj->position.x + (float)(proj->width / 2),
                                    proj->position.y + (float)(proj->height / 2), 0.0f, 0.0f, 953,
                                    proj->damage, 10.0f, proj->owner, 0.0f, a1, 0.0f, &ps);
            if (rc2 != TR_TICK_OK)
                return rc2;
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                /* GetProjectileSource_FromThis, then CritChance = 0 (Fix #4161). */
                sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
                sim->projectiles[ps].crit = 0;
            }
        }
        return TR_TICK_OK;
    }

    if (proj->type == 598) {
        /* Projectile.cs 53626-53641. PlaySound skipped under dedServ. */
        dir = rot_vec2(proj->rotation - pi_f() / 2.0f);
        pos = proj->position;
        pos.x += dir.x * 16.0f;
        pos.y += dir.y * 16.0f;
        for (i = 0; i < 20; i++) {
            rc = dust_real(sim, pos.x, pos.y, proj->width, proj->height, 81, 1.0f, &slot, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (!slot)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust missing");
            if (dust_blend_pos_center(slot, center) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
            if (dust_add_vel(slot, dir.x * 2.0f, dir.y * 2.0f) != 0
                || dust_mul_vel(slot, 0.5f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
            if (dust_set_nogravity(slot) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
            pos.x -= dir.x * 8.0f;
            pos.y -= dir.y * 8.0f;
        }
        return TR_TICK_OK;
    }

    if (proj->type == 971) {
        /* Projectile.cs 53643-53658. */
        dir = rot_vec2(proj->rotation - pi_f() / 2.0f);
        pos = proj->position;
        pos.x += dir.x * 8.0f;
        pos.y += dir.y * 8.0f;
        for (i = 0; i < 6; i++) {
            rc = dust_real(sim, pos.x, pos.y, proj->width, proj->height, 4, 1.0f, &slot, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (!slot)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust missing");
            if (dust_set_color(slot, 10, 10, 10, 150) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].color");
            if (dust_blend_pos_center(slot, center) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
            if (dust_add_vel(slot, dir.x, dir.y) != 0 || dust_mul_vel(slot, 0.5f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
            if (dust_set_nogravity(slot) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
            pos.x -= dir.x * 4.0f;
            pos.y -= dir.y * 4.0f;
        }
        return TR_TICK_OK;
    }

    if (proj->type == 614) {
        /* Projectile.cs 51855-51862. */
        for (i = 0; i < 10; i++) {
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 229, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    /* Type 975 has no dedicated Kill visual arm. */
    return TR_TICK_OK;
}
