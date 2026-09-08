/* Exact port of Projectile.VanillaAI aiStyle 20 (drills and chainsaws).
 * Oracle: Projectile.cs 18939-19021 inline body. Census ai_styles.json
 * projectile style=20.
 *
 * Supported types: 57-62, 107, 213, 214, 216, 217, 219, 220, 223, 224,
 * 252, 369, 427-432, 509, 609, 610. Unknown types fail closed.
 * PlaySound is skipped under Main.dedServ. Dust.NewDust screen-culls
 * before RNG; the Next(6,10) argument and later dummy-slot writes still
 * run. PickTile is not in this AI body (Player.ItemCheck).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static const int32_t k_style20_types[] = {
    57, 58, 59, 60, 61, 62, 107, 213, 214, 216, 217, 219, 220, 223, 224,
    252, 369, 427, 428, 429, 430, 431, 432, 509, 609, 610
};

int tr_projectile_style20_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style20_types) / sizeof(k_style20_types[0]); i++) {
        if (k_style20_types[i] == type)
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
    /* Dust.NewDust Dust.cs 161-165. */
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

static int dummy_dust_style20(tr_tick_sim_t *sim, float vel_y)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    tr_ck_value_t *slot;
    tr_ck_value_t *pos;
    tr_ck_value_t *vel;
    tr_ck_value_t *ng;
    int32_t i;

    /* Culled NewDust returns 6000; later writes still land. Dust.cs 164. */
    if (!sim || !sim->ck)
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
                                "Main.dust missing for culled NewDust Dust.cs 165");
    slot = &arr->u.seq.items[6000];
    if (slot->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    pos = ck_obj_field(slot, "position");
    if (pos && pos->kind == TR_CK_KIND_VEC2)
        pos->u.vec2.x -= 4.0f;
    ng = ck_obj_field(slot, "noGravity");
    if (ng && ng->kind == TR_CK_KIND_BOOL)
        ng->b = 1u;
    vel = ck_obj_field(slot, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= 0.2f;
        vel->u.vec2.y *= 0.2f;
        vel->u.vec2.y = vel_y;
    }
    return TR_TICK_OK;
}

static int held_shoot_speed(tr_tick_sim_t *sim, int32_t owner, int32_t selected,
                            float *out)
{
    tr_ck_value_t *pl;
    tr_ck_value_t *inv;
    tr_ck_value_t *item;
    tr_ck_value_t *ss;

    /* Player.inventory is captured but not flattened into the typed sim. */
    if (!out)
        return -1;
    if (!sim->ck || !sim->ck->players.objects)
        return -1;
    if (owner < 0 || owner >= sim->player_count)
        return -1;
    pl = &sim->ck->players.objects[owner];
    inv = ck_obj_field(pl, "inventory");
    if (!inv || (inv->kind != TR_CK_KIND_ARRAY && inv->kind != TR_CK_KIND_LIST))
        return -1;
    if (selected < 0 || selected >= inv->n)
        return -1;
    item = &inv->u.seq.items[selected];
    ss = ck_obj_field(item, "shootSpeed");
    if (!ss || ss->kind != TR_CK_KIND_F32)
        return -1;
    *out = ss->u.f32;
    return 0;
}

static tr_tick_vec2_t mounted_center(const tr_tick_player_t *pl)
{
    /* Player.MountedCenter. Player.cs 2304-2306. HeightOffsetHitboxCenter
     * is 0 with mount inactive and stool unused. */
    tr_tick_vec2_t v;
    v.x = pl->position.x + (float)(pl->width / 2);
    v.y = pl->position.y + 21.0f;
    return v;
}

static int rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                  tr_tick_vec2_t pos, tr_tick_vec2_t *out)
{
    /* Player.RotatedRelativePoint. Player.cs 2941-2964. reverseRotation
     * false, addGfxOffY true. */
    if (pl->sleeping.is_sleeping)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sleeping Player.cs 2944");
    if (pl->sitting.is_sitting)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sitting Player.cs 2959");
    if (pl->full_rotation != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint fullRotation Player.cs 2943");
    pos.y += pl->gfx_off_y;
    /* mount.PlayerOffset is 0 when inactive; vector2 cancels to (0,0). */
    *out = pos;
    return TR_TICK_OK;
}

static int player_change_dir(tr_tick_sim_t *sim, tr_tick_player_t *pl, int32_t dir)
{
    float mcx;

    /* Player.ChangeDir. Player.cs 35069-35102. */
    if (dir == pl->direction)
        return TR_TICK_OK;
    if (pl->pulley && pl->pulley_dir == 2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ChangeDir pulleyDir=2 Player.cs 35075");
    pl->direction = dir;
    pl->composite_back_arm.rotation *= -1.0f;
    pl->composite_front_arm.rotation *= -1.0f;
    pl->item_rotation *= -1.0f;
    mcx = pl->position.x + (float)(pl->width / 2);
    pl->item_location.x = mcx + (mcx - pl->item_location.x);
    return TR_TICK_OK;
}

static int style20_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t n;
    int32_t vy;
    tr_tick_vec2_t dust_pos;
    float dust_vy;

    /* Projectile.cs 19012-19020. */
    n = tr_rng_next_range(&sim->main_rand, -3, 4, 19012u);
    proj->velocity.x *= 1.0f + (float)n * 0.01f;
    if (tr_rng_next_max(&sim->main_rand, 6, 19013u) != 0)
        return TR_TICK_OK;
    n = tr_rng_next_range(&sim->main_rand, 6, 10, 19014u);
    dust_pos.x = proj->position.x + proj->velocity.x * (float)n * 0.1f;
    dust_pos.y = proj->position.y + proj->velocity.y * (float)n * 0.1f;
    if (dust_on_screen(sim, dust_pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 20 NewDust on-screen Projectile.cs 19014");
    }
    vy = tr_rng_next_range(&sim->main_rand, 7, 13, 19019u);
    dust_vy = (float)(-vy) * 0.15f;
    return dummy_dust_style20(sim, dust_vy);
}

int tr_projectile_ai_style_020(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    tr_tick_vec2_t mounted;
    tr_tick_vec2_t vector21;
    float item_rot;
    int rc;

    vector21.x = 0.0f;
    vector21.y = 0.0f;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 20 has no sim");
    if (!tr_projectile_style20_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 20 type=%d Projectile.cs 18939",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP
        || proj->owner >= sim->player_count) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 20 owner=%d Projectile.cs 18969",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];

    /* Projectile.cs 18941. */
    proj->time_left = 60;

    /* Projectile.cs 18942-18962. */
    if (proj->type == 252) {
        proj->frame_counter++;
        if (proj->frame_counter >= 4) {
            proj->frame_counter = 0;
            proj->frame++;
        }
        if (proj->frame > 3)
            proj->frame = 0;
    }
    if (proj->type == 509) {
        proj->frame_counter++;
        if (proj->frame_counter >= 2) {
            proj->frame_counter = 0;
            proj->frame++;
        }
        if (proj->frame > 1)
            proj->frame = 0;
    }

    /* Projectile.cs 18964-18967. PlaySound skipped under Main.dedServ. */
    if (proj->sound_delay <= 0)
        proj->sound_delay = 30;

    mounted = mounted_center(pl);
    rc = rotated_relative_point(sim, pl, mounted, &vector21);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 18970-18993. Identity myPlayer is 0. */
    if (sim->world.my_player == proj->owner) {
        if (pl->channel) {
            float shoot_speed;
            float num178;
            float num179;
            float num180;
            float num181;

            if (held_shoot_speed(sim, proj->owner, pl->selected_item, &shoot_speed) != 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented aiStyle 20 inventory shootSpeed Projectile.cs 18972");
            }
            num178 = shoot_speed * proj->scale;
            num179 = (float)sim->world.mouse_x + sim->world.screen_position.x
                - vector21.x;
            num180 = (float)sim->world.mouse_y + sim->world.screen_position.y
                - vector21.y;
            if (pl->grav_dir == -1.0f)
                num180 = (float)(sim->world.screen_height - sim->world.mouse_y)
                    + sim->world.screen_position.y - vector21.y;
            num181 = (float)sqrt((double)(num179 * num179 + num180 * num180));
            num181 = (float)sqrt((double)(num179 * num179 + num180 * num180));
            num181 = num178 / num181;
            num179 *= num181;
            num180 *= num181;
            if (num179 != proj->velocity.x || num180 != proj->velocity.y)
                proj->net_update = 1;
            proj->velocity.x = num179;
            proj->velocity.y = num180;
        } else {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 18995-19010. Both itemRotation branches are identical. */
    if (proj->velocity.x > 0.0f) {
        rc = player_change_dir(sim, pl, 1);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->velocity.x < 0.0f) {
        rc = player_change_dir(sim, pl, -1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->sprite_direction = proj->direction;
    rc = player_change_dir(sim, pl, proj->direction);
    if (rc != TR_TICK_OK)
        return rc;
    pl->held_proj = proj->who_am_i;
    /* Player.SetDummyItemTime(2). Player.cs 3096-3100. */
    pl->item_animation = 2;
    pl->item_time = 2;
    pl->item_time_max = 3;
    proj->position.x = vector21.x - (float)(proj->width / 2);
    proj->position.y = vector21.y - (float)(proj->height / 2);
    proj->rotation = (float)(atan2((double)proj->velocity.y,
                                   (double)proj->velocity.x)
                             + 1.5700000524520874);
    item_rot = (float)atan2((double)(proj->velocity.y * (float)proj->direction),
                            (double)(proj->velocity.x * (float)proj->direction));
    pl->item_rotation = item_rot;

    return style20_dust(sim, proj);
}
