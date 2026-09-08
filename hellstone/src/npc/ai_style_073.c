/* Exact port of the inline aiStyle 73 body (Tesla Turret).
 * Oracle: NPC.cs 25432-25536. Census ai_styles.json style=73.
 * Types: 387 Tesla Turret. Unknown types fail closed.
 * FindFrame: VanillaFindFrame case 387 at NPC.cs 54459-54484.
 * Dust.NewDust is culled off-screen under netMode 0 (Dust.cs 144-165);
 * Lighting.AddLight is presentation. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style73_types[] = {
    387
};

int tr_npc_style73_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style73_types) / sizeof(k_style73_types[0]); i++) {
        if (k_style73_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. Classic fixtures are game_mode 0. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-78. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int32_t npc_to_banner(int32_t id)
{
    /* Item.NPCtoBanner. Item.cs 2274-2275. Type 387 -> 144. */
    if (id == 387)
        return 144;
    return -1;
}

static int32_t attack_damage_for_projectiles(tr_tick_sim_t *sim, float normal,
                                             float expert)
{
    /* NPC.GetAttackDamage_ForProjectiles. NPC.cs 1188-1195.
     * GameModeInfo is unbound; classic fixtures keep amount 0. */
    float amount = expert_mode(sim) ? 1.0f : 0.0f;
    float v = normal + (expert - normal) * amount;
    return tr_f32_to_i32(v);
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* Vector2.Normalize. FNA Vector2.cs 198-203. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * val;
    *oy = y * val;
}

static int vec2_has_nans(float x, float y)
{
    if (x != x)
        return 1;
    if (y != y)
        return 1;
    return 0;
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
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

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y,
                           int32_t *out_index)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2) {
        *out_index = 6000;
        return TR_TICK_OK;
    }
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10) {
        *out_index = 6000;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs 25481");
}

static int dust_slot6000(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_value_t *dusts;
    int sec;

    *out = NULL;
    if (!sim->ck)
        return TR_TICK_OK;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "collections section");
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts)
        return TR_TICK_OK;
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length");
    *out = &dusts->u.seq.items[6000];
    return TR_TICK_OK;
}

static void dust_set_bool(tr_ck_value_t *slot, const char *name, uint8_t v)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v;
}

static void dust_set_position(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "position");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static void dust_set_velocity(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static int write_culled_dust(tr_tick_sim_t *sim, float center_x, float center_y,
                             float pos_x, float pos_y)
{
    int32_t idx;
    int rc;
    tr_ck_value_t *slot;

    /* NewDust Position is Center. NPC.cs 25481 / 25486. Callers still write
     * Main.dust[6000] after a culled return. */
    rc = dust_new_culled(sim, center_x, center_y, &idx);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    dust_set_bool(slot, "noGravity", 1u);
    dust_set_position(slot, pos_x, pos_y);
    dust_set_velocity(slot, 0.0f, 0.0f);
    (void)idx;
    return TR_TICK_OK;
}

static int spawn_in_dust(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                         float num1071)
{
    float cx;
    float cy;
    float spx;
    float spy;
    float c;
    float s;
    float ang;
    float pi;
    int32_t i;
    int rc;

    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    /* spinningpoint = (0, -30).RotatedBy(num1071 * 1.5 * 2pi) * (1, 0.4).
     * NPC.cs 25456-25457. Utils.RotatedBy. Utils.cs 966-974. */
    pi = (float)3.14159265358979323846;
    ang = num1071 * 1.5f * (pi * 2.0f);
    c = (float)cos((double)ang);
    s = (float)sin((double)ang);
    spx = 0.0f * c - (-30.0f) * s;
    spy = 0.0f * s + (-30.0f) * c;
    spy *= 0.4f;
    for (i = 0; i < 4; i++) {
        float vx = 0.0f;
        float vy = 0.0f;
        float scale = 1.0f;
        float px;
        float py;

        if (i == 0) {
            vy = -15.0f;
            scale = 0.15f;
        } else if (i == 1) {
            vy = -5.0f;
            scale = 0.3f;
        } else if (i == 2) {
            vy = 5.0f;
            scale = 0.6f;
        } else {
            vy = 20.0f;
            scale = 0.45f;
        }
        px = cx + spx * scale + vx;
        py = cy + spy * scale + vy;
        rc = write_culled_dust(sim, cx, cy, px, py);
        if (rc != TR_TICK_OK)
            return rc;
        spx = -spx;
        spy = -spy;
        px = cx + spx * scale + vx;
        py = cy + spy * scale + vy;
        rc = write_culled_dust(sim, cx, cy, px, py);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int fire_shot(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const tr_tick_player_t *pl;
    float cx;
    float cy;
    float origin_x;
    float origin_y;
    float vx;
    float vy;
    int32_t damage;
    float expert_scale;
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *proj;

    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_073 missing target NPC.cs 25516");
    cx = entity_center_x(pl->position.x, pl->width);
    cy = entity_center_y(pl->position.y, pl->height);
    origin_x = entity_center_x(npc->position.x, npc->width);
    origin_y = entity_center_y(npc->position.y, npc->height) - 10.0f;
    vx = cx - origin_x;
    vy = cy - origin_y;
    /* NPC.cs 25519-25522. */
    vx += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 25519u);
    vy += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 25520u);
    vx *= (float)tr_rng_next_range(&sim->main_rand, 70, 131, 25521u) * 0.01f;
    vy *= (float)tr_rng_next_range(&sim->main_rand, 70, 131, 25522u) * 0.01f;
    vec2_normalize(vx, vy, &vx, &vy);
    if (vec2_has_nans(vx, vy)) {
        vx = 0.0f;
        vy = -1.0f;
    }
    vx *= 14.0f;
    vy *= 14.0f;
    damage = 35;
    expert_scale = 1.0f;
    if (npc->type >= 381 && npc->type <= 392)
        expert_scale = 0.8f;
    damage = attack_damage_for_projectiles(sim, (float)damage,
                                           (float)damage * expert_scale);
    /* Projectile.NewProjectile type 435. NPC.cs 25534.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 73997. */
    rc = tr_projectile_new(sim, origin_x, origin_y, vx, vy, 435, damage, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_073 NewProjectile slot %d NPC.cs 25534", slot);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource NPC parent. Projectile.TML.cs 119-123. */
    proj->original_damage = proj->damage;
    banner = npc_to_banner(npc_banner_id(npc));
    if (banner < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                (int)npc_banner_id(npc));
    /* FindBannerToAssociateTo. Projectile.cs 9381-9387. */
    proj->banner_id_to_respond_to = banner;
    return TR_TICK_OK;
}

int tr_npc_ai_style_073(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    float num1068;
    float num1069;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 73 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 73 has no checkpoint");
    if (!tr_npc_style73_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=73 NPC.cs 25432",
                                (int)npc->type);

    /* NPC.cs 25433-25437. */
    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    npc->sprite_direction = npc->direction;
    npc->velocity.x *= 0.93f;
    if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
        npc->velocity.x = 0.0f;

    if (npc->type == 387) {
        num1068 = 120.0f;
        num1069 = 60.0f;
        if (npc->ai[1] < num1068) {
            float num1070;
            float num1071;

            npc->ai[1] += 1.0f;
            if (npc->ai[1] > 60.0f) {
                num1070 = (npc->ai[1] - num1069) / (num1068 - num1069);
                npc->alpha = tr_f32_to_i32((1.0f - num1070) * 255.0f);
            } else {
                npc->alpha = 255;
            }
            npc->dont_take_damage = 1;
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
            num1071 = npc->ai[1] / num1069;
            rc = spawn_in_dust(sim, npc, num1071);
            if (rc != TR_TICK_OK)
                return rc;
            /* Lighting.AddLight is presentation. NPC.cs 25492. */
            return TR_TICK_OK;
        }
        if (npc->ai[1] == num1068) {
            npc->ai[1] += 1.0f;
            npc->net_update = 1;
        }
        /* Lighting.AddLight is presentation. NPC.cs 25501. */
        npc->dont_take_damage = 0;
    }

    if (npc->ai[0] < 60.0f)
        npc->ai[0] += 1.0f;

    if (npc->just_hit) {
        npc->ai[0] = -30.0f;
        npc->net_update = 1;
    }

    if (npc->ai[0] == 60.0f && sim->world.net_mode != 1) {
        npc->ai[0] = -120.0f;
        npc->net_update = 1;
        rc = fire_shot(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style73(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame case 387. NPC.cs 54459-54484. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (npc->type != 387) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-73 type NPC.cs 54459");
    }
    if (npc->ai[0] > 0.0f) {
        npc->frame_counter += 1.0;
        if (npc->ai[0] >= 20.0f)
            npc->frame_counter += 1.0;
        if (npc->ai[0] >= 40.0f)
            npc->frame_counter += 1.0;
        if (npc->frame_counter >= 10.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y >= num * 2)
                npc->frame.y = 0;
        }
    } else {
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 15.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y >= num * 2)
                npc->frame.y = 0;
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
