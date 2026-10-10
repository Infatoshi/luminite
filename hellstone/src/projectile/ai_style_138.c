/* Exact port of Projectile.AI_138_ExplosiveTrap.
 * Oracle: Projectile.cs 28647-28649 dispatch, body 49720-49766.
 * Census ai_styles.json projectile style=138 types 691, 692, 693.
 *
 * Lighting.AddLight is presentation. SoundEngine.PlayTrackedSound is
 * skipped under Main.dedServ before any RNG. Unknown types fail closed.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

static const int32_t k_style138_types[] = { 691, 692, 693 };

int tr_projectile_style138_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style138_types) / sizeof(k_style138_types[0]); i++) {
        if (k_style138_types[i] == type)
            return 1;
    }
    return 0;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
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

static int32_t explosive_trap_cooldown(const tr_tick_player_t *pl)
{
    /* Projectile.GetExplosiveTrapCooldown. Projectile.cs 49768-49777. */
    int32_t result = 90;
    if (pl->set_huntress_t2)
        result = 60;
    if (pl->set_huntress_t3)
        result = 30;
    return result;
}

static int spawn_explosion(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           int32_t type, float x, float y)
{
    int32_t slot;
    int rc;
    tr_tick_projectile_t *child;

    /* Projectile.cs 49760. GetProjectileSource_FromThis is EntitySource_Parent.
     * FindBannerToAssociateTo copies bannerIdToRespondTo. Projectile.cs 9381.
     * ApplyStatsFromSource stacks parent crit / armorPenetration. */
    rc = tr_projectile_new(sim, x, y, 0.0f, 0.0f, type, proj->damage,
                           proj->knock_back, proj->owner, 0.0f, 0.0f, 0.0f,
                           &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 138 NewProjectile slot %d Projectile.cs 49760",
                                (int)slot);
    child = &sim->projectiles[slot];
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_138_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    /* Projectile.cs 14190-14193. Seat on the clipped velocity. */
    (void)sim;
    (void)last;
    proj->position.x += proj->velocity.x;
    proj->position.y += proj->velocity.y;
    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_138(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t expl;
    int32_t num2;
    int32_t cooldown;
    int32_t owner;
    int32_t frames;
    int32_t i;
    int flag;
    float cx;
    float cy;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;

    if (!tr_projectile_style138_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_138 type=%d Projectile.cs 49720",
                                (int)proj->type);
    }

    /* Projectile.cs 49722. spriteDirection = (direction = 1). */
    proj->direction = 1;
    proj->sprite_direction = 1;

    expl = 694;
    num2 = 48;
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_138 owner=%d Projectile.cs 49725", (int)owner);
    cooldown = explosive_trap_cooldown(&sim->players[owner]);
    switch (proj->type) {
    case 692:
        expl = 695;
        break;
    case 693:
        expl = 696;
        break;
    default:
        break;
    }

    /* Lighting.AddLight(Center, 0.6, 0.5, 0.3). Projectile.cs 49735. */
    {
        int lrc = tr_light_add_pos(sim, proj->position.x + (float)(proj->width / 2),
                                   proj->position.y + (float)(proj->height / 2), 0.6f, 0.5f,
                                   0.3f);

        if (lrc != TR_TICK_OK)
            return lrc;
    }

    proj->frame_counter += 1;
    if (proj->frame_counter >= 12) {
        proj->frame_counter = 0;
        proj->frame += 1;
        if (proj->type < 0 || proj->type >= 1022)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_138 projFrames type=%d Projectile.cs 49738",
                                    (int)proj->type);
        frames = sim->world.proj_frames[proj->type];
        if (proj->frame >= frames)
            proj->frame = 0;
    }

    if (proj->local_ai[0] > 0.0f)
        proj->local_ai[0] -= 1.0f;

    if (proj->local_ai[0] <= 0.0f && owner == sim->world.my_player) {
        proj->local_ai[0] = 3.0f;
        flag = 0;
        cx = center_x(proj);
        cy = center_y(proj) - (float)num2;
        /* Utils.CenteredRectangle. Utils.cs 559. Vector2(num2 * 3) is (144, 144). */
        rx = tr_f32_to_i32(cx - (float)(num2 * 3) / 2.0f);
        ry = tr_f32_to_i32(cy - (float)(num2 * 3) / 2.0f);
        rw = num2 * 3;
        rh = num2 * 3;
        for (i = 0; i < 200; i++) {
            tr_tick_npc_t *npc;
            int32_t nx;
            int32_t ny;
            if (i >= sim->npc_count)
                break;
            npc = &sim->npcs[i];
            if (!npc_can_be_chased(npc))
                continue;
            nx = tr_f32_to_i32(npc->position.x);
            ny = tr_f32_to_i32(npc->position.y);
            if (rect_intersects(rx, ry, rw, rh, nx, ny, npc->width, npc->height)) {
                flag = 1;
                break;
            }
        }
        if (flag) {
            int rc;
            /* SoundEngine.PlayTrackedSound skipped under Main.dedServ.
             * SoundEngine.cs 101-104. Projectile.cs 49758. */
            proj->local_ai[0] = (float)cooldown;
            rc = spawn_explosion(sim, proj, expl, cx, cy);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    proj->tile_collide = 1;
    proj->velocity.y += 0.2f;
    return TR_TICK_OK;
}
