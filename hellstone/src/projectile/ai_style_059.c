/* Exact port of Projectile.VanillaAI aiStyle 59 (Spectre Wrath bolt).
 * Oracle: Projectile.cs 22036-22092 inline body. Census ai_styles.json
 * projectile style=59, type 356. Kill has no type-356 visual arm.
 *
 * Supported type: 356 Spectre Wrath. Other types fail closed.
 * Dust.NewDust screen-culls before RNG (Dust.cs 161-165); caller writes
 * still land on Main.dust[6000]. Sound and light are skipped under
 * Main.dedServ. Rotation is not set in this body.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style59_types[] = { 356 };

int tr_projectile_style59_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style59_types) / sizeof(k_style59_types[0]); i++) {
        if (k_style59_types[i] == type)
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
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any NewDust RNG. */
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
    if (!arr)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage)
        return 0;
    if (npc->friendly)
        return 0;
    return !npc->immortal;
}

static int style59_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num508;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;

    /* Projectile.cs 22082-22091. Five NewDust(175) then dummy writes.
     * netMode is 0 so the dedicated-server early return is skipped;
     * off-screen culls before RNG. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 22085");
    }
    for (num508 = 0; num508 < 5; num508++) {
        float num509 = proj->velocity.x * 0.2f * (float)num508;
        float num510 = (0.0f - proj->velocity.y * 0.2f) * (float)num508;

        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        v = ck_obj_field(slot, "noGravity");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 22086");
        v->b = 1;
        v = ck_obj_field(slot, "velocity");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 22088");
        v->u.vec2.x *= 0.0f;
        v->u.vec2.y *= 0.0f;
        v = ck_obj_field(slot, "position");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 22089");
        v->u.vec2.x -= num509;
        v->u.vec2.y -= num510;
    }
    return TR_TICK_OK;
}

static int style59_home(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t num498)
{
    const tr_tick_npc_t *npc;
    float num502;
    float vector40_x;
    float vector40_y;
    float num503;
    float num504;
    float num505;
    float num506;
    int32_t num507;

    /* Projectile.cs 22066-22078. */
    if (num498 < 0 || num498 >= sim->npc_count || num498 >= TR_TICK_SIM_NPC_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 59 npc index=%d Projectile.cs 22068",
                                (int)num498);
    }
    npc = &sim->npcs[num498];
    num502 = 4.0f;
    vector40_x = proj->position.x + (float)proj->width * 0.5f;
    vector40_y = proj->position.y + (float)proj->height * 0.5f;
    num503 = npc->position.x + (float)(npc->width / 2) - vector40_x;
    num504 = npc->position.y + (float)(npc->height / 2) - vector40_y;
    num505 = (float)sqrt((double)(num503 * num503 + num504 * num504));
    num506 = num505;
    (void)num506;
    num505 = num502 / num505;
    num503 *= num505;
    num504 *= num505;
    num507 = 30;
    proj->velocity.x = (proj->velocity.x * (float)(num507 - 1) + num503)
        / (float)num507;
    proj->velocity.y = (proj->velocity.y * (float)(num507 - 1) + num504)
        / (float)num507;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_059(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num498;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 59 has no sim");
    if (!tr_projectile_style59_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 59 type=%d Projectile.cs 22036",
                                (int)proj->type);
    }

    /* Projectile.cs 22038-22080. */
    proj->ai[1] += 1.0f;
    if (proj->ai[1] >= 60.0f) {
        int chased;

        proj->friendly = 1;
        num498 = tr_f32_to_i32(proj->ai[0]);
        chased = 0;
        if (num498 != -1) {
            if (num498 < 0 || num498 >= sim->npc_count
                || num498 >= TR_TICK_SIM_NPC_CAP) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented aiStyle 59 chase index=%d Projectile.cs 22042",
                                        (int)num498);
            }
            chased = npc_can_be_chased(&sim->npcs[num498]);
        }
        if (sim->world.my_player == proj->owner && (num498 == -1 || !chased)) {
            int32_t array[200];
            int32_t num499;
            int32_t num500;

            num498 = -1;
            num499 = 0;
            for (num500 = 0; num500 < 200; num500++) {
                const tr_tick_npc_t *npc;
                float num501;

                if (num500 >= sim->npc_count)
                    break;
                npc = &sim->npcs[num500];
                if (!npc_can_be_chased(npc))
                    continue;
                /* Projectile.cs 22048. Operator order is not Center-to-Center. */
                num501 = fabsf(npc->position.x + (float)(npc->width / 2)
                               - proj->position.x + (float)(proj->width / 2))
                    + fabsf(npc->position.y + (float)(npc->height / 2)
                            - proj->position.y + (float)(proj->height / 2));
                if (num501 < 800.0f) {
                    array[num499] = num500;
                    num499++;
                }
            }
            if (num499 == 0) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                return TR_TICK_OK;
            }
            num498 = array[tr_rng_next_max(&sim->main_rand, num499, 22061u)];
            proj->ai[0] = (float)num498;
            proj->net_update = 1;
        }

        if (num498 != -1) {
            rc = style59_home(sim, proj, num498);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    return style59_dust(sim, proj);
}
