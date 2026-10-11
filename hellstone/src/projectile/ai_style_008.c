/* Exact port of Projectile.VanillaAI aiStyle 8 (ProjAIStyleID.Bounce).
 * Oracle: Projectile.cs 18031-18116 inline body, OnTileCollide 14985-15014.
 * Census ai_styles.json projectile style=8 types 15, 27, 95, 96, 253, 258, 502.
 *
 * Supported types: 15 (Ball of Fire), 27 (Water Bolt). Other Bounce types
 * fail closed. Dust, lighting, and sound are presentation; dedServ plus the
 * Dust.NewDust screen cull skip them before RNG. Type 27's Main.rand.Next(5)
 * sits before NewDust and still runs.
 */

#include "terraria/dust_cull.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <string.h>

static const int32_t k_style8_types[] = { 15, 27, 95, 96, 253, 258 };

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

/* Culled Dust.NewDust returns 6000; later field writes still hit that slot. */
static int dust_dummy(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for dummy write Dust.cs 100");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_dummy_mul_vel(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x *= scale;
    v->u.vec2.y *= scale;
    return 0;
}

static int dust_dummy_add_vel(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
    return 0;
}

static int dust_dummy_add_pos(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
    return 0;
}

static int dust_dummy_nogravity(tr_tick_sim_t *sim)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc = dust_dummy(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    return TR_TICK_OK;
}

static int style8_dust_type27(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    int num98;
    int rc;

    {
        int rc_dc = tr_dust_require_culled_near(sim, proj->position.x, proj->position.y,
                                                proj->width, proj->height, 128, "ai_style_008.c style8_dust_type27");
        if (rc_dc != TR_TICK_OK)
            return rc_dc;
    }
    /* Projectile.cs 18042-18064. Five dummy writes, then Next(5), optional sixth. */
    for (num98 = 0; num98 < 5; num98++) {
        float num99 = proj->velocity.x / 3.0f * (float)num98;
        float num100 = proj->velocity.y / 3.0f * (float)num98;
        rc = dust_dummy(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_dummy_mul_vel(slot, 0.1f) != 0
            || dust_dummy_add_vel(slot, proj->velocity.x * 0.1f, proj->velocity.y * 0.1f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
        if (dust_dummy_add_pos(slot, -num99, -num100) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    }
    if (tr_rng_next_max(&sim->main_rand, 5, 18057u) == 0) {
        rc = dust_dummy(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_dummy_mul_vel(slot, 0.25f) != 0
            || dust_dummy_add_vel(slot, proj->velocity.x * 0.5f, proj->velocity.y * 0.5f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    }
    return TR_TICK_OK;
}

int tr_projectile_style8_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style8_types) / sizeof(k_style8_types[0]); i++) {
        if (k_style8_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_008(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 8 has no sim");
    if (!tr_projectile_style8_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 8 type=%d Projectile.cs 18031",
                                (int)proj->type);
    }

    /* Projectile.cs 18032-18040: type 258/96 localAI sound. Types 15 and 27
     * skip them. SoundEngine is skipped under Main.dedServ. */

    /* Projectile.cs 18042-18097. Dust.NewDust screen-culls before RNG;
     * writes to Main.dust[returned] still land on dummy slot 6000. */
    if (proj->type == 27) {
        int rc = style8_dust_type27(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 95 || proj->type == 96) {
        /* Cursed Flames 95 / Cursed Flame 96. Projectile.cs 18037-18040 (96
         * sound flag only) and 18075-18078: one dust 75 at position + velocity. */
        int32_t ds = 6000;
        int rc;
        if (proj->type == 96 && proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        rc = tr_npc_dust_new(sim, proj->position.x + proj->velocity.x,
                             proj->position.y + proj->velocity.y, proj->width, proj->height,
                             75, proj->velocity.x, proj->velocity.y, 100, 0, 0, 0, 0,
                             3.0f * proj->scale, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 253) {
        /* Flower of Frost. Projectile.cs 18079-18086. */
        int k;
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 135, proj->velocity.x * 0.2f,
                                     proj->velocity.y * 0.2f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 15 || proj->type == 258) {
        /* Projectile.cs 18032-18035 (258 sound) and 18086-18097 (critters
         * lane: real Dust.NewDust; culled calls write Main.dust[6000]). */
        int k;
        if (proj->type == 258 && proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 6, proj->velocity.x * 0.2f,
                                     proj->velocity.y * 0.2f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK && proj->type == 258 && sim->world.get_good_world)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 18099-18100. Type 27 does not accumulate gravity. */
    if (proj->type != 27 && proj->type != 96 && proj->type != 258)
        proj->ai[1] += 1.0f;

    /* Projectile.cs 18102-18103. */
    if (proj->ai[1] >= 20.0f)
        proj->velocity.y += 0.2f;

    /* Projectile.cs 18105-18112. Type 502 uses ToRotation; 15 and 27 spin. */
    proj->rotation += 0.3f * (float)proj->direction;

    /* Projectile.cs 18114-18115. */
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_008_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int32_t num49;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 8 collide has no sim");
    if (!tr_projectile_style8_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 8 type=%d Projectile.cs 14985",
                                (int)proj->type);
    }
    /* Projectile.cs 14985: `aiStyle == 8 && type != 96`; type 96 falls to
     * the final arm, position += velocity then Kill (15123-15126). */
    if (proj->type == 96) {
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
        return tr_projectile_kill(sim, proj);
    }

    /* Projectile.cs 14986. SoundEngine skipped under Main.dedServ. */
    proj->ai[0] += 1.0f;
    num49 = 5;
    switch (proj->type) {
    case 15:
        num49 = 6;
        break;
    case 253:
        num49 = 8;
        break;
    default:
        break;
    }

    if (proj->ai[0] >= (float)num49) {
        /* Projectile.cs 14998-15000. UpdatePosition still adds velocity. */
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
        return tr_projectile_kill(sim, proj);
    }

    /* Projectile.cs 15003-15012. 0f - v, not unary minus. */
    if (proj->type == 15 && proj->velocity.y > 4.0f) {
        if (proj->velocity.y != last.y)
            proj->velocity.y = (0.0f - last.y) * 0.8f;
    } else if (proj->velocity.y != last.y) {
        proj->velocity.y = 0.0f - last.y;
    }
    if (proj->velocity.x != last.x)
        proj->velocity.x = 0.0f - last.x;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_008_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    int i;
    int rc;

    if (proj && proj->type == 258)
        return TR_TICK_OK; /* No Kill visual arm for 258 (Projectile.cs 55000-55400). */
    if (proj && (proj->type == 95 || proj->type == 96)) {
        /* Cursed Flames / Cursed Flame. Projectile.cs 55234-55245 (critters lane: real
         * Dust.NewDust; culled calls land on Main.dust[6000]). */
        for (i = 0; i < 20; i++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 75, (0.0f - proj->velocity.x) * 0.2f,
                                 (0.0f - proj->velocity.y) * 0.2f, 100, 0, 0, 0, 0,
                                 2.0f * proj->scale, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 75, (0.0f - proj->velocity.x) * 0.2f,
                                 (0.0f - proj->velocity.y) * 0.2f, 100, 0, 0, 0, 0,
                                 1.0f * proj->scale, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 8 kill visuals has no sim");
    if (!tr_projectile_style8_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=%d Projectile.cs 55210",
                                (int)proj->type);
    }
    (void)slot;
    /* SoundEngine skipped under Main.dedServ. Real Dust.NewDust; off-screen
     * the dummy 6000 takes the writes. */
    if (proj->type == 15 || proj->type == 253) {
        /* Projectile.cs 55210-55220 (15: dust 6) and 55222-55232 (253: dust 135). */
        int32_t dt = proj->type == 15 ? 6 : 135;

        for (i = 0; i < 20; i++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, (0.0f - proj->velocity.x) * 0.2f,
                                 (0.0f - proj->velocity.y) * 0.2f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, (0.0f - proj->velocity.x) * 0.2f,
                                 (0.0f - proj->velocity.y) * 0.2f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    /* Projectile.cs 55338-55344. Type 27. */
    for (i = 0; i < 30; i++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             172, proj->velocity.x * 0.1f, proj->velocity.y * 0.1f, 100, 0, 0,
                             0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             172, proj->velocity.x * 0.1f, proj->velocity.y * 0.1f, 100, 0, 0,
                             0, 0, 0.5f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
