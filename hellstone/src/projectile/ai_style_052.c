/* Exact port of Projectile.VanillaAI aiStyle 52 (heal bolt).
 * Oracle: Projectile.cs 21460-21513 inline body. Census ai_styles.json
 * projectile style=52. Kill has no type-local visual for 298/305.
 *
 * Supported types: Spectre Heal (298), Vampire Heal (305). Unknown types
 * fail closed. Dust.NewDust screen-culls before RNG; culled writes land on
 * Main.dust[6000]. HealEffect CombatText is schema-skipped presentation
 * but still draws Main.rand. Sound and NetMessage are skipped under
 * Main.dedServ / netMode 0. extraUpdates lives in the Update shell.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style52_types[] = { 298, 305 };

int tr_projectile_style52_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style52_types) / sizeof(k_style52_types[0]); i++) {
        if (k_style52_types[i] == type)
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

static int style52_dust_write(tr_tick_sim_t *sim, float ox, float oy)
{
    /* Projectile.cs 21494-21510. noGravity, velocity *= 0, position -= offset. */
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x *= 0.0f;
    v->u.vec2.y *= 0.0f;
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    v->u.vec2.x -= ox;
    v->u.vec2.y -= oy;
    return TR_TICK_OK;
}

static int style52_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int n;
    int i;
    int rc;
    float factor;
    int32_t line;

    /* Projectile.cs 21489-21512. Type 305 uses 3 dusts at 0.334; else 5 at 0.2. */
    if (proj->type == 305) {
        n = 3;
        factor = 0.334f;
        line = 21494;
    } else {
        n = 5;
        factor = 0.2f;
        line = 21505;
    }
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 52 Dust.NewDust on-screen Projectile.cs %d",
                                (int)line);
    }
    for (i = 0; i < n; i++) {
        float ox = proj->velocity.x * factor * (float)i;
        float oy = (0.0f - proj->velocity.y * factor) * (float)i;
        rc = style52_dust_write(sim, ox, oy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style52_heal_effect(tr_tick_sim_t *sim, const tr_tick_player_t *pl)
{
    /* Player.HealEffect. Player.cs 3173-3178 then CombatText.NewText
     * CombatText.cs 42-98. combatText is schema-skipped presentation; the
     * two Main.rand.Next draws still run because netMode is 0. */
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    xmin = -tr_f64_to_i32((double)pl->width * 0.5);
    xmax = tr_f64_to_i32((double)pl->width * 0.5) + 1;
    ymin = -tr_f64_to_i32((double)pl->height * 0.5);
    ymax = tr_f64_to_i32((double)pl->height * 0.5) + 1;
    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, 67u);
    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, 68u);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_052(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num415;
    float num416;
    float num417;
    float num418;
    float num419;
    tr_tick_player_t *target;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 52 has no sim");
    if (!tr_projectile_style52_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 52 type=%d Projectile.cs 21461",
                                (int)proj->type);
    }

    /* Projectile.cs 21462-21468. */
    num415 = tr_f32_to_i32(proj->ai[0]);
    if (num415 < 0 || num415 >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 52 player index=%d Projectile.cs 21466",
                                (int)num415);
    }
    target = &sim->players[num415];
    num416 = 4.0f;
    num417 = (target->position.x + (float)(target->width / 2))
        - (proj->position.x + (float)proj->width * 0.5f);
    num418 = (target->position.y + (float)(target->height / 2))
        - (proj->position.y + (float)proj->height * 0.5f);
    num419 = (float)sqrt((double)(num417 * num417 + num418 * num418));

    /* Projectile.cs 21469-21482. AABB overlap with the target player. */
    if (num419 < 50.0f
        && proj->position.x < target->position.x + (float)target->width
        && proj->position.x + (float)proj->width > target->position.x
        && proj->position.y < target->position.y + (float)target->height
        && proj->position.y + (float)proj->height > target->position.y) {
        if (proj->owner == sim->world.my_player) {
            int32_t my = sim->world.my_player;
            if (my < 0 || my >= TR_TICK_SIM_PLAYER_CAP) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented aiStyle 52 myPlayer Projectile.cs 21470");
            }
            if (!sim->players[my].moon_leech) {
                int32_t num421 = tr_f32_to_i32(proj->ai[1]);
                rc = style52_heal_effect(sim, target);
                if (rc != TR_TICK_OK)
                    return rc;
                target->stat_life += num421;
                if (target->stat_life > target->stat_life_max2)
                    target->stat_life = target->stat_life_max2;
                /* NetMessage.SendData 66 is net-only. Projectile.cs 21478. */
            }
        }
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 21484-21488. Speed 4 toward the player, 15/16 lerp.
     * Runs even after Kill(). */
    num419 = num416 / num419;
    num417 *= num419;
    num418 *= num419;
    proj->velocity.x = (proj->velocity.x * 15.0f + num417) / 16.0f;
    proj->velocity.y = (proj->velocity.y * 15.0f + num418) / 16.0f;
    return style52_dust(sim, proj);
}
