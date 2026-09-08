/* Exact port of Projectile.VanillaAI aiStyle 184 (ProjAIStyleID.TorchGod).
 * Oracle: Projectile.cs 28786-28788 dispatch and AI_184_BadTorchLuck at
 * 30165-30194. Kill visuals at Projectile.cs 50785-50801. Census
 * ai_styles.json projectile style=184 type 949 (Torch God flame). Unknown
 * types fail closed.
 *
 * Dust.NewDust screen-culls before RNG (Dust.cs 161-165). Writes after a
 * culled NewDust still land on Main.dust[6000]. Main.rand.Next(3) runs
 * after NewDust. PlaySound is skipped under Main.dedServ. Rainbow dust
 * type 66 (Disco color) stays fail-closed until a fixture reaches it.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style184_types[] = { 949 };

int tr_projectile_style184_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style184_types) / sizeof(k_style184_types[0]); i++) {
        if (k_style184_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any RNG. */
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
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    /* Culled NewDust returns 6000; caller writes still land on the dummy. */
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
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
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static float vel_len(tr_tick_vec2_t v)
{
    /* Vector2.Length. FNA Math.Sqrt of X*X+Y*Y. */
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static int style184_one_dust(tr_tick_sim_t *sim, tr_tick_vec2_t dust_pos,
                             float vel_mul, int32_t dust_type, uint32_t site)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int32_t r;
    int rc;

    if (dust_on_screen(sim, dust_pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    /* Dust.cs 145-165. netMode is 0 so the dedicated-server early return is
     * skipped; off-screen culls before NewDust RNG. Next(3) is after. */
    r = tr_rng_next_max(&sim->main_rand, 3, site);
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (r != 0) {
        v = ck_obj_field(slot, "noGravity");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity");
        v->b = 1;
    }
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity");
    v->u.vec2.x *= vel_mul;
    v->u.vec2.y *= vel_mul;
    if (dust_type == 66) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_184 rainbow dust 66 Projectile.cs %u",
                                (unsigned)site);
    }
    return TR_TICK_OK;
}

static int style184_dust_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int times, float step, float vel_mul,
                              uint32_t site)
{
    int32_t dust_type;
    int i;
    int rc;
    tr_tick_vec2_t dust_pos;

    dust_type = tr_f32_to_i32(proj->ai[0]);
    for (i = 0; i < times; i++) {
        /* Projectile.cs 30183: position + velocity / num2 * num3.
         * Kill 50789-50790 uses position with no velocity offset (step=0). */
        dust_pos.x = proj->position.x + proj->velocity.x / 4.0f * (float)i * step;
        dust_pos.y = proj->position.y + proj->velocity.y / 4.0f * (float)i * step;
        rc = style184_one_dust(sim, dust_pos, vel_mul, dust_type, site);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_184_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 184 Kill has no sim");
    if (!tr_projectile_style184_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 184 type=%d Projectile.cs 50785",
                                (int)proj->type);
    }

    /* Projectile.cs 50785-50801. PlaySound skipped under dedServ.
     * 20 NewDust calls at position; off-screen culls before RNG.
     * Dummy slot: Next(3) may set noGravity, then velocity *= 0.8. */
    return style184_dust_loop(sim, proj, 20, 0.0f, 0.8f, 50792u);
}

int tr_projectile_ai_style_184(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t my;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 184 has no sim");
    if (!tr_projectile_style184_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 184 type=%d Projectile.cs 30165",
                                (int)proj->type);
    }

    /* Projectile.cs 30167. */
    proj->owner = 255;

    /* Projectile.cs 30168-30169. */
    my = sim->world.my_player;
    if (my < 0 || my >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_184 myPlayer=%d Projectile.cs 30168",
                                (int)my);
    }
    if (sim->players[my].unlocked_biome_torches)
        proj->damage = 0;

    /* Projectile.cs 30171-30174. PlaySound skipped under Main.dedServ. */
    if (proj->local_ai[0] == 0.0f)
        proj->local_ai[0] = 1.0f;

    /* Projectile.cs 30176-30179. */
    if (proj->ai[1] > 0.0f)
        proj->ai[1] -= vel_len(proj->velocity);
    else
        proj->tile_collide = 1;

    /* Projectile.cs 30181-30193. Four NewDust steps along velocity. */
    rc = style184_dust_loop(sim, proj, 4, 1.0f, 0.3f, 30186u);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}
