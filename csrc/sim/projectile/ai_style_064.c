/* Exact port of Projectile.VanillaAI aiStyle 64 (ProjAIStyleID.Nado).
 * Oracle: Projectile.cs 22310-22409 inline body. Census ai_styles.json
 * projectile style=64 types 384 Sharknado and 386 Cthulhunado.
 *
 * Kill dust at Projectile.cs 53598-53606 is not reached by these fixtures
 * (timeLeft 540/840). Unknown types fail closed. PlaySound and lighting
 * are skipped under Main.dedServ. There is no Main.rand in the AI body;
 * NewProjectile / NewNPC RNG is inside those helpers.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>
#include <string.h>

static const int32_t k_style64_types[] = { 384, 386 };

int tr_projectile_style64_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style64_types) / sizeof(k_style64_types[0]); i++) {
        if (k_style64_types[i] == type)
            return 1;
    }
    return 0;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static float entity_center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float entity_center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static int math_sign_f32(float v)
{
    /* Math.Sign(float). */
    if (v < 0.0f)
        return -1;
    if (v > 0.0f)
        return 1;
    return 0;
}

static void nado_params(int32_t type, int32_t *num535, int32_t *num536,
                        float *num537, int32_t *num538, int32_t *num539)
{
    /* Projectile.cs 22312-22321. */
    *num535 = 10;
    *num536 = 15;
    *num537 = 1.0f;
    *num538 = 150;
    *num539 = 42;
    if (type == 386) {
        *num535 = 16;
        *num536 = 16;
        *num537 = 1.5f;
    }
}

static float nado_scale(int32_t num535, int32_t num536, float num537, float ai1)
{
    /* Projectile.cs 22339 / 22348. */
    return ((float)(num535 + num536) - ai1) * num537
        / (float)(num536 + num535);
}

static int spawn_nado_child(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            float x, float y)
{
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *child;

    /* Projectile.cs 22378. GetProjectileSource_FromThis is EntitySource_Parent. */
    banner = proj->banner_id_to_respond_to;
    rc = tr_projectile_new(sim, x, y, proj->velocity.x, proj->velocity.y,
                           proj->type, proj->damage, proj->knock_back,
                           proj->owner, 10.0f, proj->ai[1] - 1.0f, 0.0f,
                           &slot);
    if (rc != TR_TICK_OK)
        return rc;
    child = &sim->projectiles[slot];
    /* FindBannerToAssociateTo. Projectile.cs 9381-9385. */
    child->banner_id_to_respond_to = banner;
    /* ApplyStatsFromSource parent-projectile branch. Projectile.TML.cs 145-159. */
    child->original_damage = child->damage;
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    return TR_TICK_OK;
}

static int spawn_shark_npc(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           float x, float y)
{
    int32_t npc_type;
    int32_t slot;
    int32_t nx;
    int32_t ny;
    int rc;
    tr_tick_npc_t *npc;

    /* Projectile.cs 22381-22393. */
    npc_type = 372;
    if (proj->type == 386)
        npc_type = 373;
    nx = tr_f32_to_i32(x);
    ny = tr_f32_to_i32(y);
    rc = tr_npc_new(sim, nx, ny, npc_type, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                    &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP)
        return TR_TICK_OK;
    npc = &sim->npcs[slot];
    npc->velocity = proj->velocity;
    npc->net_update = 1;
    if (proj->type == 386) {
        npc->ai[2] = (float)proj->width;
        npc->ai[3] = -1.5f;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_064(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num535;
    int32_t num536;
    float num537;
    int32_t num538;
    int32_t num539;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 64 has no sim");
    if (!tr_projectile_style64_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 64 type=%d Projectile.cs 22310",
                                (int)proj->type);
    }

    nado_params(proj->type, &num535, &num536, &num537, &num538, &num539);

    /* Projectile.cs 22323-22324. */
    if (proj->velocity.x != 0.0f) {
        int32_t s = -math_sign_f32(proj->velocity.x);
        proj->sprite_direction = s;
        proj->direction = s;
    }

    /* Projectile.cs 22326-22333. */
    proj->frame_counter++;
    if (proj->frame_counter > 2) {
        proj->frame++;
        proj->frame_counter = 0;
    }
    if (proj->frame >= 6)
        proj->frame = 0;

    /* Projectile.cs 22335-22345. */
    if (proj->local_ai[0] == 0.0f && sim->world.my_player == proj->owner) {
        float scale;
        proj->local_ai[0] = 1.0f;
        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        scale = nado_scale(num535, num536, num537, proj->ai[1]);
        proj->scale = scale;
        proj->width = tr_f32_to_i32((float)num538 * scale);
        proj->height = tr_f32_to_i32((float)num539 * scale);
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        proj->net_update = 1;
    }

    /* Projectile.cs 22347-22351. Does not recenter. */
    if (proj->ai[1] != -1.0f) {
        float scale = nado_scale(num535, num536, num537, proj->ai[1]);
        proj->scale = scale;
        proj->width = tr_f32_to_i32((float)num538 * scale);
        proj->height = tr_f32_to_i32((float)num539 * scale);
    }

    /* Projectile.cs 22353-22365. */
    fill_ctx(sim, &ctx);
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    if (!tr_collision_solid_collision(&ctx, pos, proj->width, proj->height)) {
        proj->alpha -= 30;
        if (proj->alpha < 60)
            proj->alpha = 60;
        if (proj->type == 386 && proj->alpha < 100)
            proj->alpha = 100;
    } else {
        proj->alpha += 30;
        if (proj->alpha > 150)
            proj->alpha = 150;
    }

    /* Projectile.cs 22367-22368. */
    if (proj->ai[0] > 0.0f)
        proj->ai[0]--;

    /* Projectile.cs 22370-22395. */
    if (proj->ai[0] == 1.0f && proj->ai[1] > 0.0f
        && proj->owner == sim->world.my_player) {
        float cx;
        float cy;
        float num540;
        int32_t num541;

        proj->net_update = 1;
        cx = entity_center_x(proj);
        cy = entity_center_y(proj);
        cy -= (float)num539 * proj->scale / 2.0f;
        num540 = ((float)(num535 + num536) - proj->ai[1] + 1.0f) * num537
            / (float)(num536 + num535);
        cy -= (float)num539 * num540 / 2.0f;
        cy += 2.0f;
        rc = spawn_nado_child(sim, proj, cx, cy);
        if (rc != TR_TICK_OK)
            return rc;

        num541 = 4;
        if (proj->type == 386)
            num541 = 2;
        if (tr_f32_to_i32(proj->ai[1]) % num541 == 0 && proj->ai[1] != 0.0f) {
            rc = spawn_shark_npc(sim, proj, cx, cy);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 22397-22408. (float)Math.PI / 30f. */
    if (proj->ai[0] <= 0.0f) {
        float num544 = (float)3.141592653589793 / 30.0f;
        float num545 = (float)proj->width / 5.0f;
        float num546;
        float arg;

        if (proj->type == 386)
            num545 *= 2.0f;
        arg = num544 * (0.0f - proj->ai[0]);
        num546 = (float)(cos((double)arg) - 0.5) * num545;
        proj->position.x -= num546 * (float)(-proj->direction);
        proj->ai[0]--;
        arg = num544 * (0.0f - proj->ai[0]);
        num546 = (float)(cos((double)arg) - 0.5) * num545;
        proj->position.x += num546 * (float)(-proj->direction);
    }

    return TR_TICK_OK;
}
