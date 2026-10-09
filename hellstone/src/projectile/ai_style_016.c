/* Exact port of Projectile.AI_016 for Explosive (ProjAIStyleID.Explosive).
 * Oracle: Projectile.cs 18857-18859 dispatch, body 33572-34081.
 * Census ai_styles.json projectile style=16.
 *
 * Supported types: Bomb 28, Dynamite 29, Grenade 30, Sticky Bomb 37,
 * Explosives 108.
 * Other AI_016 types fail closed. Dust.NewDust is screen-culled before RNG;
 * Main.rand draws that sit before or after NewDust still run. SoundEngine
 * is skipped under Main.dedServ.
 */

#include "terraria/dust_cull.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style16_types[] = { 28, 29, 30, 37, 102, 108, 164, 681 };

int tr_projectile_style16_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style16_types) / sizeof(k_style16_types[0]); i++) {
        if (k_style16_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive_at(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int keep_damage_type(int32_t type)
{
    /* Projectile.cs 33796. Types that do not zero damage while the fuse
     * is still counting. */
    if (type == 30 || type == 75 || type == 517 || type == 681 || type == 588
        || type == 397 || type == 108 || type == 1002 || type == 164
        || type == 303)
        return 1;
    if (type >= 133 && type <= 144)
        return 1;
    if (type >= 338 && type <= 341)
        return 1;
    if (type >= 776 && type <= 801)
        return 1;
    if (type >= 803 && type <= 810)
        return 1;
    if (type == 862 || type == 863 || type == 930)
        return 1;
    return 0;
}

static int grenade_family(int32_t type)
{
    /* Projectile.cs 34057 first arm. */
    return type == 30 || type == 397 || type == 517 || type == 681
        || type == 588 || type == 779 || type == 783 || type == 862
        || type == 863;
}

static int skip_default_gravity_type(int32_t type)
{
    /* Negation list in Projectile.cs 34057 second arm. */
    return type == 30 || type == 397 || type == 517 || type == 588
        || type == 779 || type == 783 || type == 862 || type == 863;
}

static int rocket_rot_type(int32_t type)
{
    /* Types that take a non-default rotation arm. Projectile.cs 34026-34080. */
    if (type == 338 || type == 339 || type == 340 || type == 341
        || type == 803 || type == 804 || type == 808 || type == 809
        || type == 810 || type == 805 || type == 806 || type == 807
        || type == 930)
        return 1;
    if (type == 134 || type == 137 || type == 140 || type == 143
        || type == 303 || type == 776 || type == 780 || type == 793
        || type == 796 || type == 799 || type == 784 || type == 787
        || type == 790)
        return 1;
    if (type == 135 || type == 138 || type == 141 || type == 144
        || type == 778 || type == 782 || type == 795 || type == 798
        || type == 801 || type == 786 || type == 789 || type == 792)
        return 1;
    if (type == 133 || type == 136 || type == 139 || type == 142
        || type == 777 || type == 781 || type == 794 || type == 797
        || type == 800 || type == 785 || type == 788 || type == 791)
        return 1;
    if (type == 519)
        return 1;
    return 0;
}

static int fuse_dust_skip_type(int32_t type)
{
    /* Projectile.cs 33990 exclusion list before Next(2). */
    return type == 30 || type == 517 || type == 681 || type == 397
        || type == 519 || type == 588 || type == 779 || type == 783
        || type == 862 || type == 863;
}

static int sticky_type(int32_t type)
{
    /* Projectile.cs 33610. */
    return type == 37 || type == 397 || type == 470 || type == 519
        || type == 773 || type == 911;
}

void tr_projectile_resize(tr_tick_projectile_t *proj, int32_t nw, int32_t nh)
{
    /* Projectile.Resize. Projectile.cs 16596-16602. */
    float cx;
    float cy;
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    proj->width = nw;
    proj->height = nh;
    proj->position.x = cx - (float)(nw / 2);
    proj->position.y = cy - (float)(nh / 2);
}

int tr_projectile_prepare_bomb_to_blow(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.PrepareBombToBlow. Projectile.cs 33513-33570. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "PrepareBombToBlow has no sim");
    proj->tile_collide = 0;
    if (proj->type < TR_PROJ_SETS_COUNT)
        proj->ai[1] = 0.0f;
    proj->alpha = 255;
    if (proj->type == 28 || proj->type == 37 || proj->type == 516
        || proj->type == 519) {
        tr_projectile_resize(proj, 128, 128);
        proj->damage = 100;
        proj->knock_back = 8.0f;
    } else if (proj->type == 29 || proj->type == 470 || proj->type == 637) {
        tr_projectile_resize(proj, 250, 250);
        proj->damage = 250;
        proj->knock_back = 10.0f;
    } else if (proj->type == 30 || proj->type == 397 || proj->type == 517
               || proj->type == 588) {
        tr_projectile_resize(proj, 128, 128);
        proj->knock_back = 8.0f;
    } else if (proj->type == 681) {
        tr_projectile_resize(proj, 80, 80);
        proj->knock_back = 8.0f;
    } else if (proj->type == 108 || proj->type == 102 || proj->type == 164) {
        /* Projectile.cs 33513-33570. Types 108, 102 and 164 match no resize arm. */
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented PrepareBombToBlow type=%d Projectile.cs 33519",
                                (int)proj->type);
    }
    /* ProjectileLoader.PrepareBombToBlow is a no-op without mods. */
    return TR_TICK_OK;
}

static int sticky_branch(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int *flag)
{
    const tr_world_t *w;
    int32_t num3, num4, num5, num6, j, k;
    float vx, vy;

    /* Projectile.cs 33609-33657. try/catch: OOB is skipped. */
    *flag = 0;
    if (!sticky_type(proj->type))
        return TR_TICK_OK;
    if (proj->type != 37)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_016 sticky type=%d Projectile.cs 33610",
                                (int)proj->type);
    w = &sim->ck->world;
    num3 = tr_f32_to_i32(proj->position.x / 16.0f) - 1;
    num4 = tr_f32_to_i32((proj->position.x + (float)proj->width) / 16.0f) + 2;
    num5 = tr_f32_to_i32(proj->position.y / 16.0f) - 1;
    num6 = tr_f32_to_i32((proj->position.y + (float)proj->height) / 16.0f) + 2;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_x)
        num4 = sim->world.max_tiles_x;
    if (num5 < 0)
        num5 = 0;
    if (num6 > sim->world.max_tiles_y)
        num6 = sim->world.max_tiles_y;
    for (j = num3; j < num4; j++) {
        for (k = num5; k < num6; k++) {
            uint16_t t;
            if (!tile_nactive_at(w, j, k))
                continue;
            t = tile_type_at(w, j, k);
            if (!tr_tile_sets_main_tile_solid((int32_t)t)
                || tr_tile_sets_main_tile_solid_top((int32_t)t))
                continue;
            vx = (float)(j * 16);
            vy = (float)(k * 16);
            if (!(proj->position.x + (float)proj->width - 4.0f > vx)
                || !(proj->position.x + 4.0f < vx + 16.0f)
                || !(proj->position.y + (float)proj->height - 4.0f > vy)
                || !(proj->position.y + 4.0f < vy + 16.0f))
                continue;
            proj->velocity.x = 0.0f;
            proj->velocity.y = -0.2f;
            *flag = 1;
        }
    }
    return TR_TICK_OK;
}


static void rot_by(float x, float y, float rot, float *ox, float *oy)
{
    /* Utils.RotatedBy (Utils.cs 966-975) about the origin: cos and sin are
     * cast to float and the rotation runs in float. */
    float c = (float)cos((double)rot);
    float s = (float)sin((double)rot);
    float vx = x - 0.0f;
    float vy = y - 0.0f;
    float rx = 0.0f;
    float ry = 0.0f;
    rx += vx * c - vy * s;
    ry += vx * s + vy * c;
    *ox = rx;
    *oy = ry;
}


static int fuse_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 33990-34016 (critters lane: real Dust.NewDust; off-screen
     * returns the dummy 6000, which takes the field writes). */
    int32_t ds;
    int rc;
    float cx, cy, ox, oy;

    if (fuse_dust_skip_type(proj->type))
        return TR_TICK_OK;
    if (tr_rng_next_max(&sim->main_rand, 2, 33990u) != 0)
        return TR_TICK_OK;
    if (proj->type == 773 || proj->type == 903 || proj->type == 904
        || proj->type == 905 || proj->type == 910 || proj->type == 911)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_016 fuse dust type=%d Projectile.cs 33997",
                                (int)proj->type);
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    ds = 6000;
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                         31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                 0.1f + (float)tr_rng_next_max(&sim->main_rand, 5, 33992u) * 0.1f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                 1.5f + (float)tr_rng_next_max(&sim->main_rand, 5, 33993u) * 0.1f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    rot_by(0.0f, (float)(-(proj->height / 2)), proj->rotation, &ox, &oy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + ox * 1.1f, cy + oy * 1.1f);
    if (rc != TR_TICK_OK)
        return rc;
    ds = 6000;
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                         6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                 1.0f + (float)tr_rng_next_max(&sim->main_rand, 5, 34013u) * 0.1f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    rot_by(0.0f, (float)(-(proj->height / 2) - 6), proj->rotation, &ox, &oy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + ox * 1.1f, cy + oy * 1.1f);
    return rc;
}

int tr_projectile_ai_style_016(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag = 0;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_016 has no sim");
    if (!tr_projectile_style16_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_016 type=%d Projectile.cs 33572",
                                (int)proj->type);
    }

    /* Projectile.cs 33574. Firework wet fuse. Supported types skip. */
    /* Projectile.cs 33577-33581. Type 108 increments ai[0] then maybe Kill.
     * Kill does not return from AI_016. */
    if (proj->type == 108 || proj->type == 164) {
        proj->ai[0] += 1.0f;
        if (proj->ai[0] > 3.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->type == 102) {
        /* Prime's bomb dies on platforms and planter boxes. Projectile.cs
         * 33583-33592 (critters lane). Center uses (float)(width / 2). */
        const tr_world_t *w = &sim->ck->world;
        int32_t tx = tr_f32_to_i32((proj->position.x + (float)(proj->width / 2)) / 16.0f);
        int32_t ty = tr_f32_to_i32((proj->position.y + (float)(proj->height / 2)) / 16.0f);
        if (tx >= 0 && ty >= 0 && tx < sim->world.max_tiles_x && ty < sim->world.max_tiles_y
            && (w->state[tr_tile_id(w, tx, ty)].bits & TR_STATE_ACTIVE) != 0) {
            /* tile.active(), actuated or not. */
            uint16_t t = tile_type_at(w, tx, ty);
            if (tr_tile_sets_platforms((int32_t)t) || t == 380)
                return tr_projectile_kill(sim, proj);
        }
    }

    rc = sticky_branch(sim, proj, &flag);
    if (rc != TR_TICK_OK)
        return rc;
    (void)flag;

    if (proj->type == 681 && proj->local_ai[1] == 0.0f)
        proj->local_ai[1] = 1.0f; /* Projectile.cs 33738. */

    if (proj->type == 102) {
        /* Projectile.cs 33751-33781 (critters lane). Sound is presentation. */
        if (proj->velocity.y > 10.0f)
            proj->velocity.y = 10.0f;
        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        proj->frame_counter++;
        if (proj->frame_counter > 3) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame > 1)
            proj->frame = 0;
        if (proj->velocity.y == 0.0f) {
            proj->position.x += (float)(proj->width / 2);
            proj->position.y += (float)(proj->height / 2);
            proj->width = 128;
            proj->height = 128;
            proj->position.x -= (float)(proj->width / 2);
            proj->position.y -= (float)(proj->height / 2);
            proj->damage = 40;
            proj->knock_back = 8.0f;
            proj->time_left = 3;
            proj->net_update = 1;
        }
    }

    /* Projectile.cs 33792-33793. */
    if (proj->owner == sim->world.my_player && proj->time_left <= 3) {
        rc = tr_projectile_prepare_bomb_to_blow(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        if (!keep_damage_type(proj->type))
            proj->damage = 0;
        /* Projectile.cs 33799-33989. Rocket/smoke arms. Supported types skip. */
        rc = fuse_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->type == 681) {
            /* Projectile.cs 34017-34022: NewDustDirect on the returned slot. */
            int32_t ds = 6000;
            float ox, oy;
            int sx = proj->velocity.x > 0.0f ? 1 : proj->velocity.x < 0.0f ? -1 : 0;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.0f + (float)tr_rng_next_max(&sim->main_rand, 5,
                                                                       34019u) * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            rot_by((float)(6 * sx), (float)(-(proj->height / 2) - 6), proj->rotation, &ox, &oy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                          proj->position.x + (float)(proj->width / 2) + ox * 1.1f,
                                          proj->position.y + (float)(proj->height / 2) + oy * 1.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 34025. */
    proj->ai[0] += 1.0f;

    if (rocket_rot_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_016 rotation type=%d Projectile.cs 34026",
                                (int)proj->type);
    }

    /* Projectile.cs 34057-34075. Default bomb/grenade gravity. */
    if ((grenade_family(proj->type) && proj->ai[0] > 10.0f)
        || (!skip_default_gravity_type(proj->type) && proj->ai[0] > 5.0f)) {
        proj->ai[0] = 10.0f;
        if (proj->velocity.y == 0.0f && proj->velocity.x != 0.0f) {
            proj->velocity.x *= 0.97f;
            if (proj->type == 29 || proj->type == 470 || proj->type == 637)
                proj->velocity.x *= 0.99f;
            if ((double)proj->velocity.x > -0.01
                && (double)proj->velocity.x < 0.01) {
                proj->velocity.x = 0.0f;
                proj->net_update = 1;
            }
        }
        proj->velocity.y += 0.2f;
        if (proj->type == 911) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_016 type=911 clamp Projectile.cs 34071");
        }
    }

    /* Projectile.cs 34077-34080. Default spin. */
    if (proj->type == 519) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_016 type=519 rotation Projectile.cs 34077");
    }
    if (proj->type != 134 && proj->type != 137 && proj->type != 140
        && proj->type != 143 && proj->type != 303
        && (proj->type < 338 || proj->type > 341) && proj->type != 776
        && proj->type != 780 && proj->type != 793 && proj->type != 796
        && proj->type != 799 && proj->type != 784 && proj->type != 787
        && proj->type != 790 && proj->type != 803 && proj->type != 804
        && proj->type != 808 && proj->type != 809 && proj->type != 810
        && proj->type != 805 && proj->type != 806 && proj->type != 807
        && proj->type != 930)
        proj->rotation += proj->velocity.x * 0.1f;
    return TR_TICK_OK;
}
