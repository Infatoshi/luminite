/* Exact port of Projectile.VanillaAI aiStyle 19 (ProjAIStyleID.Spear).
 * Oracle: Projectile.cs 18936-18939 dispatch, AI_019_Spears 32770-33011.
 * Census ai_styles.json projectile style=19.
 *
 * Supported types: 46, 47, 49, 64, 66, 97, 105, 130, 153, 212, 215, 218,
 * 222, 342, 367, 368, 730, 877, 878, 879. Unknown types fail closed.
 * Dust.NewDust screen-culls before RNG; later writes still land on the
 * dummy slot 6000. SoundEngine and Lighting.AddLight are presentation.
 * NewProjectile child spawns stay fail-closed until a fixture reaches them.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static const int32_t k_style19_types[] = {
    46, 47, 49, 64, 66, 97, 105, 130, 153, 212, 215, 218, 222, 342, 367, 368,
    730, 877, 878, 879
};

int tr_projectile_style19_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style19_types) / sizeof(k_style19_types[0]); i++) {
        if (k_style19_types[i] == type)
            return 1;
    }
    return 0;
}

static int type_speeds(int32_t type, float *num4, float *num5, float *num6,
                       int *flag2)
{
    /* Projectile.cs 32789-32871. */
    *num4 = 0.0f;
    *num5 = 0.0f;
    *num6 = 0.0f;
    *flag2 = 0;
    switch (type) {
    case 46:
        *num4 = 3.0f;
        *num6 = 1.6f;
        *num5 = 1.4f;
        return 0;
    case 105:
        *num4 = 3.0f;
        *num6 = 2.4f;
        *num5 = 2.1f;
        return 0;
    case 367:
        *num4 = 3.0f;
        *num6 = 1.6f;
        *num5 = 1.5f;
        return 0;
    case 368:
        *num4 = 3.0f;
        *num6 = 1.5f;
        *num5 = 1.4f;
        return 0;
    case 222:
        *num4 = 3.0f;
        *num6 = 2.4f;
        *num5 = 2.1f;
        return 0;
    case 342:
        *num4 = 3.0f;
        *num6 = 2.4f;
        *num5 = 2.1f;
        return 0;
    case 47:
        *num4 = 4.0f;
        *num6 = 1.2f;
        *num5 = 0.9f;
        return 0;
    case 153:
        *num4 = 4.0f;
        *num6 = 1.5f;
        *num5 = 1.3f;
        return 0;
    case 49:
        *num4 = 4.0f;
        *num6 = 1.1f;
        *num5 = 0.85f;
        return 0;
    case 730:
        *num4 = 8.0f;
        *num6 = 1.5f;
        *num5 = 1.2f;
        return 0;
    case 877:
    case 878:
    case 879:
        *num4 = 28.0f;
        *num6 = 0.4f;
        *num5 = 0.4f;
        *flag2 = 1;
        return 0;
    case 64:
    case 215:
        *num4 = 3.0f;
        *num6 = 1.9f;
        *num5 = 1.7f;
        return 0;
    case 66:
    case 97:
    case 212:
    case 218:
        *num4 = 3.0f;
        *num6 = 2.1f;
        *num5 = 1.9f;
        return 0;
    case 130:
        *num4 = 3.0f;
        *num6 = 1.3f;
        *num5 = 1.0f;
        return 0;
    default:
        return -1;
    }
}

static int owner_center(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                        tr_tick_vec2_t *out)
{
    tr_tick_vec2_t pos;
    int rc;

    /* Player.MountedCenter. Player.cs 2304-2307. HeightOffsetHitboxCenter
     * is 0 without a mount or portable stool. */
    pos.x = pl->position.x + (float)(pl->width / 2);
    pos.y = pl->position.y + 21.0f;

    /* Player.RotatedRelativePoint. Player.cs 2941-2963. Defaults:
     * reverseRotation=false, addGfxOffY=true. A rotating mount takes the
     * general path (item_check.c). */
    if (pl->full_rotation != 0.0f) {
        rc = tr_player_mounted_center(sim, pl, &pos.x, &pos.y);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_player_rotated_relative_point(sim, pl, &pos.x, &pos.y, 1);
    }
    if (pl->sleeping.is_sleeping) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_019 RotatedRelativePoint sleeping Player.cs 2944");
    }
    if (pl->sitting.is_sitting) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_019 RotatedRelativePoint sitting Player.cs 2959");
    }
    pos.y += pl->gfx_off_y;
    /* mount.PlayerOffset is 0 when the mount is inactive, so vector2 is 0
     * and a zero rotation is identity. */
    *out = pos;
    return TR_TICK_OK;
}

static int style19_dust_46(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Dark Lance dust. Projectile.cs 32953-32961, real Dust.NewDust. */
    int rc;
    int32_t ds;

    if (tr_rng_next_max(&sim->main_rand, 5, 32954u) == 0) {
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             14, 0.0f, 0.0f, 150, 0, 0, 0, 0, 1.4f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    ds = 6000;
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height, 27,
                         proj->velocity.x * 0.2f + (float)(proj->direction * 3),
                         proj->velocity.y * 0.2f, 100, 0, 0, 0, 0, 1.2f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f); /* velocity /= 2f */
    if (rc != TR_TICK_OK)
        return rc;
    ds = 6000;
    rc = tr_npc_dust_new(sim, proj->position.x - proj->velocity.x * 2.0f,
                         proj->position.y - proj->velocity.y * 2.0f, proj->width, proj->height,
                         27, 0.0f, 0.0f, 150, 0, 0, 0, 0, 1.4f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f / 5.0f, 1.0f / 5.0f); /* velocity /= 5f */
    return rc;
}

static int style19_type_extras(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               tr_tick_player_t *pl, int flag)
{
    int rc;

    /* Projectile.cs 32877-32908. */
    switch (proj->type) {
    case 47:
        if (pl->wet) {
            if (tr_rng_next_max(&sim->main_rand, 2, 32879u) == 0) {
                /* Projectile.cs 32880-32881. Trident water dust. */
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, pl->position.x, pl->position.y, pl->width, pl->height,
                                     15, 0.0f, 0.0f, 100, 0, 0, 0, 0, 0.8f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    case 130:
    case 730: {
        /* Projectile.cs 32884-32894: Mushroom Spear 130 drops a spore 131
         * every 4 ticks to 24; Ghastly Glaive 730 fires 732 once. */
        float la = proj->local_ai[0];
        int fire = 0;
        int32_t ps = -1, pk = (int32_t)(proj - sim->projectiles);
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        if (proj->type == 130) {
            fire = (la == 0.0f || la == 4.0f || la == 8.0f || la == 12.0f || la == 16.0f
                    || la == 20.0f || la == 24.0f)
                && proj->owner == sim->world.my_player;
            rc = TR_TICK_OK;
            if (fire)
                rc = tr_projectile_new(sim, cx, cy, proj->velocity.x, proj->velocity.y, 131,
                                       proj->damage / 3, 0.0f, proj->owner, 0.0f, 0.0f, 0.0f,
                                       &ps);
        } else {
            fire = la == 0.0f && sim->world.my_player == proj->owner;
            rc = TR_TICK_OK;
            if (fire) {
                proj->local_ai[0] = 1.0f;
                rc = tr_projectile_new(sim, cx, cy, proj->velocity.x * 4.0f,
                                       proj->velocity.y * 4.0f, 732,
                                       (int32_t)((double)proj->damage * 1.5),
                                       proj->knock_back * 0.5f, proj->owner, 0.0f, 0.0f, 0.0f,
                                       &ps);
            }
        }
        if (rc != TR_TICK_OK)
            return rc;
        if (fire && ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
            /* GetProjectileSource_FromThis (Projectile.TML.cs 143-159). */
            sim->projectiles[ps].crit += proj->crit;
            sim->projectiles[ps].armor_penetration += proj->armor_penetration;
            sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
            sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
        }
        if (proj->type == 130)
            proj->local_ai[0] += 1.0f;
        return TR_TICK_OK;
    }
    case 342:
    case 222:
        if (flag && proj->local_ai[0] == 0.0f
            && sim->world.my_player == proj->owner) {
            /* Projectile.cs 32895-32907. North Pole 342 fires 343 when the
             * owner can see the spear; Chlorophyte Partisan 222 fires 228. */
            int32_t pk = (int32_t)(proj - sim->projectiles);
            int32_t ps = -1;
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);

            proj->local_ai[0] = 1.0f;
            if (proj->type == 342) {
                tr_collision_query_t cq;

                tr_collision_query_init(&cq, &sim->ck->world);
                cq.max_tiles_x = sim->world.max_tiles_x;
                cq.max_tiles_y = sim->world.max_tiles_y;
                cq.tile_solid = sim->world.tile_solid;
                cq.tile_solid_len = 699;
                cq.tile_solid_top = sim->world.tile_solid_top;
                cq.tile_solid_top_len = 699;
                if (!tr_collision_can_hit(&cq, pl->position.x, pl->position.y, pl->width,
                                          pl->height, proj->position.x, proj->position.y,
                                          proj->width, proj->height))
                    return TR_TICK_OK;
                rc = tr_projectile_new(sim, cx, cy, proj->velocity.x * 2.4f,
                                       proj->velocity.y * 2.4f, 343, proj->damage,
                                       proj->knock_back * 0.85f, proj->owner, 0.0f, 0.0f,
                                       0.0f, &ps);
            } else {
                rc = tr_projectile_new(sim, cx, cy, proj->velocity.x, proj->velocity.y, 228,
                                       proj->damage, proj->knock_back, proj->owner, 0.0f,
                                       0.0f, 0.0f, &ps);
            }
            if (rc != TR_TICK_OK)
                return rc;
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                /* GetProjectileSource_FromThis (Projectile.TML.cs 143-159). */
                sim->projectiles[ps].crit += proj->crit;
                sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
            }
        }
        return TR_TICK_OK;
    default:
        return TR_TICK_OK;
    }
}

static int style19_late_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             tr_tick_player_t *pl)
{
    float speed;

    /* Projectile.cs 32919-32950. 878/879 trail only when the owner is
     * moving faster than 6. Stationary fixtures skip the draws. */
    if (proj->type == 878 || proj->type == 879) {
        speed = (float)sqrt((double)(pl->velocity.x * pl->velocity.x
                                     + pl->velocity.y * pl->velocity.y));
        if (speed > 6.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 19 type=%d trail dust Projectile.cs 32924",
                                    (int)proj->type);
        }
    }

    if (proj->type == 46)
        return style19_dust_46(sim, proj);

    if (proj->type == 730) {
        /* Projectile.cs 32963-32971. */
        int32_t ds;
        int rc = TR_TICK_OK;

        if (tr_rng_next_max(&sim->main_rand, 5, 32964u) == 0) {
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 226, 0.0f, 0.0f, 150, 0, 0, 0, 0, 0.7f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 5, 32970u) == 0) {
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 226, 0.0f, 0.0f, 150, 0, 0, 0, 0, 0.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 105) {
        /* Projectile.cs 32973-32985. */
        int32_t ds;
        int rc;

        if (tr_rng_next_max(&sim->main_rand, 3, 32974u) == 0) {
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 57, proj->velocity.x * 0.2f,
                                 proj->velocity.y * 0.2f, 200, 0, 0, 0, 0, 1.2f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.3f,
                                              proj->velocity.y * 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 4, 32980u) == 0) {
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 43, 0.0f, 0.0f, 254, 0, 0, 0, 0, 0.3f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.5f,
                                              proj->velocity.y * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 153) {
        /* Projectile.cs 32987-32992. */
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x - proj->velocity.x * 3.0f,
                                 proj->position.y - proj->velocity.y * 3.0f, proj->width,
                                 proj->height, 115, proj->velocity.x * 0.4f,
                                 proj->velocity.y * 0.4f, 140, 0, 0, 0, 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.25f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 342) {
        /* Projectile.cs 32995. Dust on even timeLeft. */
        int lrc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.65f, 0.9f, 1.0f);
        if (lrc != TR_TICK_OK)
            return lrc;
        if ((proj->time_left % 2) == 0) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x - proj->velocity.x * 3.0f - 10.0f,
                                     proj->position.y - proj->velocity.y * 3.0f - 10.0f,
                                     proj->width + 20, proj->height + 20, 135,
                                     proj->velocity.x * 0.4f, proj->velocity.y * 0.4f, 50, 0,
                                     0, 0, 0, 1.2f, &ds);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.25f,
                                              proj->velocity.y * 0.25f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_019(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    tr_tick_vec2_t center;
    int rc;
    int flag;
    int flag2;
    int flag3;
    int32_t item_animation_max;
    int32_t item_animation;
    int32_t num;
    float num2;
    float num3;
    float num4;
    float num5;
    float num6;
    float num7;
    float num8;
    float num9;
    float pi;

    center.x = 0.0f;
    center.y = 0.0f;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 19 has no sim");
    if (!tr_projectile_style19_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 19 type=%d Projectile.cs 32770",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_019 owner=%d Projectile.cs 32772",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];

    /* Projectile.cs 32772-32777. */
    rc = owner_center(sim, pl, &center);
    if (rc != TR_TICK_OK)
        return rc;
    proj->direction = pl->direction;
    pl->held_proj = proj->who_am_i;
    pl->item_time = pl->item_animation;
    proj->position.x = center.x - (float)(proj->width / 2);
    proj->position.y = center.y - (float)(proj->height / 2);

    flag = pl->item_animation < pl->item_animation_max / 3;
    item_animation_max = pl->item_animation_max;
    item_animation = pl->item_animation;
    num = pl->item_animation_max / 3;
    /* MathHelper.Min(int, int) then convert to float. */
    num2 = (float)(item_animation < num ? item_animation : num);
    num3 = (float)item_animation - num2;
    flag2 = 0;
    proj->sprite_direction = -proj->direction;

    if (type_speeds(proj->type, &num4, &num5, &num6, &flag2) != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 19 type=%d Projectile.cs 32789",
                                (int)proj->type);
    }
    if (proj->type == 877 || proj->type == 878 || proj->type == 879) {
        /* Projectile.cs 32843-32845. */
        proj->alpha -= 40;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    if (proj->type == 64 || proj->type == 215)
        proj->sprite_direction = -proj->direction;

    /* Projectile.cs 32873-32876. */
    num7 = (float)(item_animation_max - num) - num3;
    num8 = (float)num - num2;
    num9 = num4 + num5 * num7 - num6 * num8;
    proj->position.x += proj->velocity.x * num9;
    proj->position.y += proj->velocity.y * num9;

    rc = style19_type_extras(sim, proj, pl, flag);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 32911-32912. */
    if (flag2 && pl->channel && pl->item_animation < num) {
        /* Player.SetDummyItemTime. Player.cs 3096-3100. */
        pl->item_animation = num;
        pl->item_time = num;
        pl->item_time_max = num + 1;
    }

    /* Projectile.cs 32914-32916. (float)Math.PI. */
    pi = (float)3.14159265358979323846;
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + pi / 2.0f + pi / 4.0f;
    if (proj->sprite_direction == -1)
        proj->rotation -= pi / 2.0f;

    /* AI_019_Spears_GetExtensionHitbox(out var _). Result discarded;
     * Remap / inverseMeleeSpeed are reads. Projectile.cs 32918. */

    rc = style19_late_dust(sim, proj, pl);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 33004-33010. */
    proj->ai[0] += 1.0f;
    flag3 = proj->ai[0] >= (float)item_animation_max;
    if (flag2)
        flag3 = flag3 && !pl->channel;
    if (flag3) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_spear_extension_hitbox(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                                         int32_t *rx, int32_t *ry, int32_t *rw, int32_t *rh)
{
    /* Projectile.AI_019_Spears_GetExtensionHitbox. Projectile.cs 33013-33055. */
    const tr_tick_player_t *pl;
    int32_t iam, ia, num;
    float num2, num3 = 10.0f, num4 = 30.0f, num5 = 10.0f, num6 = 10.0f, num7, num8, f, cx, cy, t;

    if (!sim || !proj || proj->owner < 0 || proj->owner >= sim->player_count)
        return 0;
    pl = &sim->players[proj->owner];
    if (pl->item_animation < pl->item_animation_max / 3)
        return 0;
    iam = pl->item_animation_max;
    ia = pl->item_animation;
    num = pl->item_animation_max / 3;
    switch (proj->type) {
    case 105: num4 = 50.0f; num6 = 20.0f; break;
    case 46: num4 = 50.0f; num6 = 15.0f; break;
    case 153: num4 = 40.0f; num6 = 10.0f; break;
    default: return 0;
    }
    /* Utils.Remap(ia, iam, num, 0, 1): Lerp(0, 1, GetLerpValue(iam, num, ia, true)). */
    {
        float from = (float)iam, to = (float)num, v = (float)ia;

        if (from < to) {
            t = v < from ? 0.0f : (v > to ? 1.0f : (v - from) / (to - from));
        } else {
            t = v < to ? 1.0f : (v > from ? 0.0f : (v - from) / (to - from));
        }
        num2 = 0.0f + (1.0f - 0.0f) * t;
    }
    num4 *= 1.0f / tr_player_inverse_melee_speed(sim, pl);
    num7 = num3 + num4 * num2;
    num8 = num5 + num6 * num2;
    f = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
    cx = proj->position.x + (float)(proj->width / 2) + (float)cos((double)f) * num7;
    cy = proj->position.y + (float)(proj->height / 2) + (float)sin((double)f) * num7;
    /* Utils.CenteredRectangle (Utils.cs 559). */
    *rx = (int32_t)(cx - num8 / 2.0f);
    *ry = (int32_t)(cy - num8 / 2.0f);
    *rw = (int32_t)num8;
    *rh = (int32_t)num8;
    return 1;
}
