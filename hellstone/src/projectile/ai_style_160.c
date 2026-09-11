/* Exact port of Projectile.VanillaAI aiStyle 160 (ProjAIStyleID.Kite).
 * Oracle: Projectile.cs 28714-28716 dispatch and AI_160_Kites at 34469-34649.
 * Census ai_styles.json projectile style=160 types 766-771, 822-824, 826-830,
 * 838-840, 843-846, 850, 852-853 (24 types). Unknown types fail closed.
 * Main.rand.Next site: 34633 (wind-frame kites 824/839/840/853).
 * Dust and sound are absent from this body. Shimmer Kill for this style is
 * Projectile.Shimmer at 16672. HandleMovement kite collide boxes are
 * Projectile.cs 13737-13764.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/world.h"

#include <math.h>

enum { TR_PLAYER_INVENTORY = 59 };

static const int32_t k_style160_types[] = {
    766, 767, 768, 769, 770, 771,
    822, 823, 824, 826, 827, 828, 829, 830,
    838, 839, 840, 843, 844, 845, 846, 850, 852, 853
};

int tr_projectile_style160_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style160_types) / sizeof(k_style160_types[0]); i++) {
        if (k_style160_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 34589-34591. */
    return (float)3.14159265358979323846;
}

static float vec_len(tr_tick_vec2_t v)
{
    /* Vector2.Length. FNA Vector2.cs. */
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static int vec_has_nans(tr_tick_vec2_t v)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(v.x))
        return isnan(v.y) ? 1 : 0;
    return 1;
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* Vector2.Normalize. FNA Vector2.cs. Reciprocal then multiply. */
    float inv;
    tr_tick_vec2_t o;

    inv = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    o.x = v.x * inv;
    o.y = v.y * inv;
    return o;
}

static tr_tick_vec2_t vec_safe_normalize(tr_tick_vec2_t v, tr_tick_vec2_t def)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    if ((v.x == 0.0f && v.y == 0.0f) || vec_has_nans(v))
        return def;
    return vec_normalize(v);
}

static float get_lerp_value(float from, float to, float t)
{
    /* Utils.GetLerpValue clamped: true. Utils.cs 198-218. */
    if (from < to) {
        if (t < from)
            return 0.0f;
        if (t > to)
            return 1.0f;
    } else {
        if (t < to)
            return 1.0f;
        if (t > from)
            return 0.0f;
    }
    return (t - from) / (to - from);
}

static float math_helper_clamp(float v, float lo, float hi)
{
    /* MathHelper.Clamp. FNA MathHelper.cs. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static float math_helper_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 235-238. */
    return a + (b - a) * t;
}

static tr_tick_vec2_t vec_lerp(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    /* Vector2.Lerp. FNA Vector2.cs. */
    tr_tick_vec2_t o;
    o.x = a.x + (b.x - a.x) * t;
    o.y = a.y + (b.y - a.y) * t;
    return o;
}

static float to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static float proj_center_x(const tr_tick_projectile_t *proj)
{
    return proj->position.x + (float)(proj->width / 2);
}

static float proj_center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static tr_tick_vec2_t mounted_center(const tr_tick_player_t *pl)
{
    /* Player.MountedCenter. Player.cs 2304-2307. HeightOffsetHitboxCenter
     * is 0 without a mount or portable stool. */
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + 21.0f;
    return c;
}

static int player_cced(const tr_tick_player_t *pl)
{
    /* Player.CCed. Player.cs 2321-2327. */
    if (!pl->frozen && !pl->webbed && !pl->custom_c_ced)
        return pl->stoned ? 1 : 0;
    return 1;
}

static void set_proj_center(tr_tick_projectile_t *proj, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-81. Integer half-size. */
    proj->position.x = cx - (float)(proj->width / 2);
    proj->position.y = cy - (float)(proj->height / 2);
}

static int rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                  tr_tick_vec2_t pos, tr_tick_vec2_t *out)
{
    /* Player.RotatedRelativePoint(pos, reverseRotation: false,
     * addGfxOffY: true). Player.cs 2941-2964. fullRotation 0 makes
     * RotatedBy a no-op and the mount offset pair cancel. */
    if (pl->full_rotation != 0.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint fullRotation Projectile.cs 34471");
    }
    if (pl->sleeping.is_sleeping) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sleeping Projectile.cs 34471");
    }
    if (pl->sitting.is_sitting) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sitting Projectile.cs 34471");
    }
    if (pl->portable_stool_info.is_in_use) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint stool Projectile.cs 34471");
    }
    if (pl->mount.active) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint mount Projectile.cs 34471");
    }
    /* addGfxOffY true: pos.Y += gfxOffY, then identity rotate. */
    pos.y += pl->gfx_off_y;
    *out = pos;
    return TR_TICK_OK;
}

static int change_dir(tr_tick_sim_t *sim, tr_tick_player_t *pl, int32_t dir)
{
    /* Player.ChangeDir. Player.cs 35069-35101. */
    if (dir == pl->direction)
        return TR_TICK_OK;
    if (pl->pulley) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ChangeDir pulley Player.cs 35075");
    }
    pl->direction = dir;
    /* TML 1.4.5 forward-port. Player.cs 35098-35101. 0 * -1 is -0. */
    pl->composite_back_arm.rotation *= -1.0f;
    pl->composite_front_arm.rotation *= -1.0f;
    pl->item_rotation *= -1.0f;
    pl->item_location.x = mounted_center(pl).x
        + (mounted_center(pl).x - pl->item_location.x);
    return TR_TICK_OK;
}

static int32_t to_tile_coord(float v)
{
    /* Utils.ToTileCoordinates. Utils.cs 1035. (int)v >> 4. */
    return tr_f32_to_i32(v) >> 4;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->wall_type || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int in_a_place_with_wind(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* WorldGen.InAPlaceWithWind(position, width, height). WorldGen.cs
     * 65117-65150. */
    const tr_world_t *w;
    int32_t px;
    int32_t py;
    int32_t qx;
    int32_t qy;
    int32_t tw;
    int32_t th;
    int32_t i;
    int32_t j;
    int wind_height;

    w = &sim->ck->world;
    px = to_tile_coord(proj->position.x);
    py = to_tile_coord(proj->position.y);
    qx = to_tile_coord(proj->position.x + (float)proj->width);
    qy = to_tile_coord(proj->position.y + (float)proj->height);
    tw = 1 + qx - px;
    th = 1 + qy - py;

    /* DoesWindBlowAtThisHeight. WorldGen.cs 65124-65130. */
    wind_height = ((double)py < sim->world.world_surface) ? 1 : 0;
    if (sim->world.remix_world)
        wind_height = wind_height ? 0 : 1;
    if (!wind_height)
        return 0;

    for (i = 0; i < tw; i++) {
        for (j = 0; j < th; j++) {
            int32_t tx = px + i;
            int32_t ty = py + j;
            uint16_t wall;
            if (!tile_in_world(w, tx, ty))
                return 0;
            if (w->liquid[tr_tile_id(w, tx, ty)].amount > 0)
                return 0;
            wall = w->wall_type[tr_tile_id(w, tx, ty)];
            if (wall > 0 && !tr_wall_sets_allows_wind((int32_t)wall))
                return 0;
        }
    }
    return 1;
}

static int style160_frames(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           float num8, float num15)
{
    /* Projectile.cs 34597-34646. */
    switch (proj->type) {
    case 771:
    case 822:
    case 823:
    case 827:
    case 830:
    case 838:
    case 843:
    case 844:
    case 845:
    case 846:
    case 850:
    case 852:
        proj->frame = 0;
        break;
    case 828:
    case 829:
        if (num15 < 6.0f)
            proj->frame = 1;
        else
            proj->frame = 0;
        break;
    case 826:
        proj->frame = tr_f32_to_i32(proj->ai[1]);
        break;
    case 824:
    case 839:
    case 840:
    case 853:
        if (num8 < 0.15f) {
            proj->frame = 0;
            break;
        }
        proj->frame_counter++;
        if ((float)proj->frame_counter > (1.0f - num8) * 10.0f) {
            proj->frame_counter = 0;
            proj->frame = tr_rng_next_max(&sim->main_rand, 4, 34633u);
        }
        break;
    default:
        if (num15 < 3.0f)
            proj->frame = 0;
        else if (num15 < 5.0f)
            proj->frame = 1;
        else if (num15 < 7.0f)
            proj->frame = 2;
        else
            proj->frame = 3;
        break;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_160(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    tr_tick_vec2_t mounted;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t zero;
    int flag;
    int rc;
    float num;
    float num2;
    float num3;
    int num6;
    float cloud_alpha;
    float num7;
    float num8;

    vector.x = 0.0f;
    vector.y = 0.0f;
    zero.x = 0.0f;
    zero.y = 0.0f;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 160 has no sim");
    if (!tr_projectile_style160_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_160 type=%d Projectile.cs 34469",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_160 owner=%d Projectile.cs 34471",
                                (int)owner);
    }
    pl = &sim->players[owner];

    /* Projectile.cs 34471. RotatedRelativePoint(MountedCenter). */
    mounted = mounted_center(pl);
    rc = rotated_relative_point(sim, pl, mounted, &vector);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 34472-34485. */
    proj->time_left = 60;
    flag = 0;
    if (player_cced(pl) || pl->no_items)
        flag = 1;
    else {
        if (pl->selected_item < 0 || pl->selected_item >= TR_PLAYER_INVENTORY) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "selectedItem out of range Projectile.cs 34477");
        }
        if (pl->inventory[pl->selected_item].shoot != proj->type)
            flag = 1;
        else if (pl->pulley)
            flag = 1;
        else if (pl->dead)
            flag = 1;
    }
    if (!flag) {
        tr_tick_vec2_t d;
        d.x = player_center_x(pl) - proj_center_x(proj);
        d.y = player_center_y(pl) - proj_center_y(proj);
        if (vec_len(d) > 2000.0f)
            flag = 1;
    }
    if (flag) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 34492-34513. */
    num = 4.0f;
    num2 = 500.0f;
    num3 = num2 / 2.0f;
    if (owner == sim->world.my_player && proj->extra_updates == 0) {
        float num4 = proj->ai[0];
        float num5;
        if (proj->ai[0] == 0.0f)
            proj->ai[0] = num3;
        num5 = proj->ai[0];
        if (sim->world.mouse_right)
            num5 -= 5.0f;
        if (sim->world.mouse_left)
            num5 += 5.0f;
        proj->ai[0] = math_helper_clamp(num5, num, num2);
        if (num4 != num5)
            proj->net_update = 1;
    }
    if (proj->num_updates == 1)
        proj->extra_updates = 0;

    /* Projectile.cs 34515-34521. num6 is hardcoded 0 so case 1 is dead. */
    num6 = 0;
    cloud_alpha = sim->world.cloud_alpha;
    num7 = 0.0f;
    if (in_a_place_with_wind(sim, proj))
        num7 = sim->world.wind_speed_current;
    num8 = get_lerp_value(0.2f, 0.5f, fabsf(num7)) * 0.5f;

    if (num6 == 0) {
        /* Projectile.cs 34523-34563. */
        tr_tick_vec2_t mouse_world;
        tr_tick_vec2_t v;
        float num9;
        float lerp_value;
        float y;
        float num10;
        float num11;

        mouse_world.x = proj_center_x(proj);
        mouse_world.y = proj_center_y(proj);
        mouse_world.x += num7 * 25.0f;
        mouse_world.y += ((float)sin((double)sim->world.global_time_wrapped_hourly)
                          + cloud_alpha * 5.0f)
            * 25.0f;
        v.x = mouse_world.x - proj_center_x(proj);
        v.y = mouse_world.y - proj_center_y(proj);
        v = vec_safe_normalize(v, zero);
        v.x *= 3.0f + cloud_alpha * 7.0f;
        v.y *= 3.0f + cloud_alpha * 7.0f;
        if (num8 == 0.0f)
            v = proj->velocity;

        {
            tr_tick_vec2_t d;
            d.x = mouse_world.x - proj_center_x(proj);
            d.y = mouse_world.y - proj_center_y(proj);
            num9 = vec_len(d);
        }
        lerp_value = get_lerp_value(5.0f, 10.0f, num9);
        y = proj->velocity.y;
        if (num9 > 10.0f)
            proj->velocity = vec_lerp(proj->velocity, v, 0.075f * lerp_value);
        proj->velocity.y = y;
        proj->velocity.y -= num8;
        proj->velocity.y += 0.02f + num8 * 0.25f;
        proj->velocity.y = math_helper_clamp(proj->velocity.y, -2.0f, 2.0f);
        if (proj_center_y(proj) + proj->velocity.y < mouse_world.y)
            proj->velocity.y = math_helper_lerp(proj->velocity.y,
                                                proj->velocity.y + num8 + 0.01f,
                                                0.75f);
        proj->velocity.x *= 0.98f;

        {
            tr_tick_vec2_t d;
            d.x = vector.x - proj_center_x(proj);
            d.y = vector.y - proj_center_y(proj);
            num10 = vec_len(d);
        }
        num11 = proj->ai[0];
        if (num10 > num11) {
            tr_tick_vec2_t vector3;
            tr_tick_vec2_t delta;
            float num12;
            int num13;

            delta.x = vector.x - proj_center_x(proj);
            delta.y = vector.y - proj_center_y(proj);
            vector3 = vec_normalize(delta);
            num12 = num10 - num11;
            set_proj_center(proj,
                            proj_center_x(proj) + vector3.x * num12,
                            proj_center_y(proj) + vector3.y * num12);
            /* Vector2.Dot(vector3, UnitY) is vector3.Y. */
            num13 = (vector3.y < 0.8f || num8 > 0.0f) ? 1 : 0;
            proj->velocity.y += vector3.y * 0.05f;
            if (num13)
                proj->velocity.y -= 0.15f;
            proj->velocity.x += vector3.x * 0.2f;
            if (num11 == num && owner == sim->world.my_player) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                return TR_TICK_OK;
            }
        }
    } else if (num6 == 1) {
        /* Projectile.cs 34565-34574. num6 is 0; kept for source order. */
        tr_tick_vec2_t vector2;
        tr_tick_vec2_t delta;
        tr_tick_vec2_t scaled;
        float dist;

        delta.x = vector.x - proj_center_x(proj);
        delta.y = vector.y - proj_center_y(proj);
        vector2 = vec_normalize(delta);
        scaled.x = vector2.x * 16.0f;
        scaled.y = vector2.y * 16.0f;
        proj->velocity = vec_lerp(proj->velocity, scaled, 1.0f);
        dist = vec_len(delta);
        if (dist < 10.0f && owner == sim->world.my_player) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
    }

    /* Projectile.cs 34578-34648. */
    proj->time_left = 2;
    {
        tr_tick_vec2_t vector4;
        tr_tick_vec2_t vector5;
        tr_tick_vec2_t delta;
        int32_t dir;
        float num15;

        vector4.x = proj_center_x(proj) - vector.x;
        vector4.y = proj_center_y(proj) - vector.y;
        dir = (vector4.x > 0.0f) ? 1 : (-1);
        if (fabsf(vector4.x) > fabsf(vector4.y) / 2.0f) {
            rc = change_dir(sim, pl, dir);
            if (rc != TR_TICK_OK)
                return rc;
        }
        delta.x = vector.x - proj_center_x(proj);
        delta.y = vector.y - proj_center_y(proj);
        vector5 = vec_normalize(delta);
        vector5 = vec_safe_normalize(vector5, zero);
        if (num8 == 0.0f && proj->velocity.y > -0.02f) {
            proj->rotation *= 0.95f;
        } else {
            tr_tick_vec2_t neg;
            float num14;
            neg.x = -vector5.x;
            neg.y = -vector5.y;
            num14 = to_rotation(neg) + k_pi() / 4.0f;
            if (proj->sprite_direction == -1)
                num14 -= k_pi() / 2.0f * (float)pl->direction;
            proj->rotation = num14 + proj->velocity.x * 0.05f;
        }
        num15 = vec_len(proj->velocity);
        rc = style160_frames(sim, proj, num8, num15);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->sprite_direction = pl->direction;
    return TR_TICK_OK;
}
