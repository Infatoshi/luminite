/* Exact port of Projectile.VanillaAI aiStyle 164 (ProjAIStyleID.DesertTigerBall).
 * Oracle: Projectile.cs 28725-28727 dispatch and AI_164_StormTigerGem at
 * 33352-33393, AI_164_GetHomeLocation at 33395-33444, group index at
 * 36490-36503. Census ai_styles.json projectile style=164 types 831, 970.
 * Unknown types fail closed. SoundEngine.PlaySound is skipped under
 * Main.dedServ before RNG. No dust or light in this body. Kill visuals are
 * empty for these types.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

enum { TR_STYLE164_PROJ_CAP = 1000 };

static const int32_t k_style164_types[] = { 831, 970 };

int tr_projectile_style164_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style164_types) / sizeof(k_style164_types[0]); i++) {
        if (k_style164_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_two_pi(void)
{
    /* (float)Math.PI * 2f. Projectile.cs 33437. */
    return (float)3.14159265358979323846 * 2.0f;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center defaults to 0. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = 0.0f + (p.x * c - p.y * s); /* center (0, 0) + ...: -0 becomes +0 */
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
}

static tr_tick_vec2_t vec_floor(tr_tick_vec2_t v)
{
    /* Utils.Floor. Utils.cs 990-995. (int) truncates toward zero. */
    tr_tick_vec2_t o;
    o.x = (float)tr_f32_to_i32(v.x);
    o.y = (float)tr_f32_to_i32(v.y);
    return o;
}

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-80. Integer half-size. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

/* Player.MountedCenter. Player.cs 2304-2307. HeightOffsetHitboxCenter is 0
 * without a mount or stool. */
static int mounted_center(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                          tr_tick_vec2_t *out)
{
    if (pl->portable_stool_info.is_in_use) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented MountedCenter stool Projectile.cs 33439");
    }
    out->x = pl->position.x + (float)(pl->width / 2);
    out->y = pl->position.y + 21.0f;
    return TR_TICK_OK;
}

static void group_index(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                        int32_t *index, int32_t *total)
{
    int32_t i;

    /* Projectile.AI_GetMyGroupIndexAndFillBlackList. Projectile.cs 36490-36503.
     * blackListedTargets is unused after Clear. */
    *index = 0;
    *total = 0;
    for (i = 0; i < TR_STYLE164_PROJ_CAP; i++) {
        const tr_tick_projectile_t *other;
        if (i >= sim->projectile_count)
            continue;
        other = &sim->projectiles[i];
        if (!other->active)
            continue;
        if (other->owner != proj->owner)
            continue;
        if (other->type != proj->type)
            continue;
        if (other->type == 759) {
            int32_t frames;
            frames = 1;
            if (other->type >= 0 && other->type < 1022)
                frames = sim->world.proj_frames[other->type];
            if (other->frame != frames - 1)
                continue;
        }
        if (proj->who_am_i > i)
            (*index)++;
        (*total)++;
    }
}

static int home_location(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                         int32_t stacked_index, int32_t total_indexes,
                         tr_tick_vec2_t *out)
{
    int32_t num;
    int32_t head_index;
    tr_tick_vec2_t vector;
    float num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    float num7;
    tr_tick_vec2_t vector2;
    tr_tick_vec2_t mounted;
    tr_tick_vec2_t vec;
    int rc;

    mounted.x = 0.0f;
    mounted.y = 0.0f;

    /* Projectile.AI_164_GetHomeLocation. Projectile.cs 33395-33444. */
    num = pl->body_frame.h;
    if (num == 0)
        num = 1;
    head_index = pl->body_frame.y / num;
    if (head_index < 0 || head_index >= 20) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OffsetsPlayerHeadgear index=%d Projectile.cs 33401",
                                (int)head_index);
    }
    vector = sim->world.offsets_player_headgear[head_index];
    vector.y -= 2.0f;
    num2 = (float)pl->misc_counter / 300.0f * 2.0f;
    num3 = stacked_index / 4;
    num4 = total_indexes / 4;
    if (total_indexes % 4 > 0)
        num4++;
    num5 = (total_indexes - num3 * 4) % 4;
    if (num5 == 0)
        num5 = 4;
    if (num4 - 1 != num3)
        num5 = 4;
    num6 = stacked_index % num5;
    num7 = (float)num6 / (float)num5;
    num2 += (float)num3 / 8.0f;
    if (stacked_index >= (num4 - 1) * 4 && num3 > 0) {
        num2 = 0.0f;
        switch (num5) {
        case 1:
            num7 = 0.0f;
            break;
        case 2:
            num7 = 0.25f + (float)num6 * 0.5f;
            break;
        case 3:
            num7 = (float)(num6 - 1) / 6.0f;
            break;
        case 4:
            num7 = ((float)num6 - 1.5f) / 6.0f;
            break;
        default:
            break;
        }
    }
    vector2.x = 0.0f;
    vector2.y = (float)(-8 - 12 * num3);
    vector2 = vec_rotated_by(vector2, (double)((num2 + num7) * k_two_pi()));
    vector.x += vector2.x;
    vector.y += vector2.y + pl->grav_dir * -40.0f;
    rc = mounted_center(sim, pl, &mounted);
    if (rc != TR_TICK_OK)
        return rc;
    vec.x = mounted.x + vector.x;
    vec.y = mounted.y + pl->grav_dir * -21.0f + vector.y;
    vec.y += pl->gfx_off_y;
    *out = vec_floor(vec);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_164(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    int32_t index;
    int32_t total;
    tr_tick_vec2_t center;
    int rc;

    center.x = 0.0f;
    center.y = 0.0f;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 164 has no sim");
    if (!tr_projectile_style164_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_164 type=%d Projectile.cs 33352",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_164 owner=%d Projectile.cs 33354",
                                (int)owner);
    }
    pl = &sim->players[owner];

    if (proj->type == 831) {
        /* Projectile.cs 33355-33366. */
        if (pl->dead)
            pl->storm_tiger = 0;
        if (pl->storm_tiger)
            proj->time_left = 2;
        proj->frame_counter += 1;
        if (proj->frame_counter >= 4) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame >= 6)
                proj->frame = 0;
        }
    }

    if (proj->type == 970) {
        /* Projectile.cs 33369-33385. PlaySound skipped under Main.dedServ. */
        if (proj->type >= 0 && proj->type < 1022
            && pl->owned_projectile_counts[proj->type] > 1
            && proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        if (pl->dead)
            pl->abigail_minion = 0;
        if (pl->abigail_minion)
            proj->time_left = 2;
        proj->frame_counter += 1;
        if (proj->frame_counter >= 4) {
            proj->frame_counter = 0;
            proj->frame += 1;
            if (proj->frame >= 6)
                proj->frame = 0;
        }
    }

    /* Projectile.cs 33388-33389. Static list starts empty in these fixtures. */
    sim->world.projectile_ai164_blacklisted_targets = 0;
    group_index(sim, proj, &index, &total);
    rc = home_location(sim, pl, index, total, &center);
    if (rc != TR_TICK_OK)
        return rc;
    set_center(proj, center.x, center.y);
    return TR_TICK_OK;
}
