/* Exact port of the inline aiStyle 89 body (Mothron Egg).
 * Oracle: NPC.cs 29717-29752. Census type 478. Hatch is NPC.Transform(479)
 * (NPC.cs 65472-65545), not NewNPC. TransformVisuals 478->479 is NPC.cs
 * 65397-65407. Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"

#include <math.h>
#include <string.h>

static const int32_t k_style89_types[] = {
    478
};

int tr_npc_style89_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style89_types) / sizeof(k_style89_types[0]); i++) {
        if (k_style89_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name) return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name) return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static void set_bool(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v;
}

static void set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = v;
}

static void set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (f && f->kind == TR_CK_KIND_U8)
        f->u8v = v;
}

static void set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

/* Dust.NewDust screen-cull. Dust.cs 144-165. Returns 1 if the call is a
 * no-op with no RNG. */
static int dust_newdust_culled(const tr_tick_sim_t *sim, float px, float py)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen)
        return 1;
    if (sim->world.net_mode == 2)
        return 1;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(px);
    vy = tr_f32_to_i32(py);
    return !rect_intersects(rx, ry, rw, rh, vx, vy, 10, 10);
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

static int dust_set_nogravity(tr_tick_sim_t *sim)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int rc;

    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "noGravity");
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = 1u;
    return TR_TICK_OK;
}

/* Gore.NewGore. Gore.cs 1092-1260. ChildSafety.Disabled is true, so the
 * DangerousGore remap is skipped. Main.gore is a skipped other_section
 * array; write through the collections tree when present. */
static int gore_newgore(tr_tick_sim_t *sim, float px, float py,
                        float vx, float vy, int32_t type, float scale)
{
    int32_t dy;
    int32_t dx;
    float out_vx;
    float out_vy;
    int sec;
    tr_ck_value_t *gores;
    tr_ck_value_t *slot;
    tr_ck_value_t *frame;
    int32_t i;

    if (sim->world.net_mode == 2 || sim->world.game_paused || sim->world.world_gen_gen)
        return TR_TICK_OK;

    dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    out_vy = vy - (float)dy * 0.1f;
    out_vx = vx + (float)dx * 0.1f;

    if (!sim->ck)
        return TR_TICK_OK;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return TR_TICK_OK;
    gores = ck_named(&sim->ck->bin_section[sec], "Main.gore");
    if (!gores)
        return TR_TICK_OK;
    if (gores->kind != TR_CK_KIND_ARRAY && gores->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.gore kind");
    if (!gores->u.seq.items)
        return TR_TICK_OK;
    slot = NULL;
    for (i = 0; i < gores->n && i < 600; i++) {
        tr_ck_value_t *active = ck_obj_field(&gores->u.seq.items[i], "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            slot = &gores->u.seq.items[i];
            break;
        }
    }
    if (!slot)
        return TR_TICK_OK;

    frame = ck_obj_field(slot, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        set_u8(frame, "ColumnCount", 1);
        set_i32(frame, "PaddingX", 2);
        set_i32(frame, "PaddingY", 2);
        set_u8(frame, "RowCount", 1);
        set_u8(frame, "_currentColumn", 0);
        set_u8(frame, "_currentRow", 0);
    }
    set_u8(slot, "frameCounter", 0);
    set_bool(slot, "behindTiles", 0);
    set_f32(slot, "light", 0.0f);
    set_vec2(slot, "position", px, py);
    set_vec2(slot, "velocity", out_vx, out_vy);
    set_i32(slot, "type", type);
    set_bool(slot, "active", 1);
    set_i32(slot, "alpha", 0);
    set_f32(slot, "rotation", 0.0f);
    set_f32(slot, "scale", scale);
    set_bool(slot, "sticky", 1);
    set_i32(slot, "timeLeft", sim->world.gore_gore_time);
    set_i32(slot, "realType", 0);
    set_vec2(slot, "drawOffset", 0.0f, 0.0f);
    return TR_TICK_OK;
}

/* TransformVisuals 478->479. NPC.cs 65397-65407. Dust.NewDust is
 * screen-culled with no RNG; Next(2) still runs. Gore.NewGore draws. */
static int transform_visuals_egg(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int i;
    int rc;
    int32_t gore_type;

    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    for (i = 0; i < 30; i++) {
        if (!dust_newdust_culled(sim, npc->position.x, npc->position.y)) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust TransformVisuals NPC.cs 65399");
        }
        if (tr_rng_next_max(&sim->main_rand, 2, 65400u) == 0) {
            rc = dust_set_nogravity(sim);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
        }
    }
    rc = gore_newgore(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 684, npc->scale);
    if (rc != TR_TICK_OK) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
    rc = gore_newgore(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 685, npc->scale);
    if (rc != TR_TICK_OK) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
    rc = gore_newgore(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 686, npc->scale);
    if (rc != TR_TICK_OK) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
    gore_type = 684 + tr_rng_next_max(&sim->main_rand, 3, 65407u);
    rc = gore_newgore(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, gore_type, npc->scale);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}

/* NPC.Transform 478->479. NPC.cs 65472-65545. */
static int style89_transform(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t new_type)
{
    int32_t extra;
    int value_zero;
    int32_t buff_type[20];
    int32_t buff_time[20];
    uint8_t player_interaction[256];
    float shimmer;
    int32_t old_height;
    int32_t old_type;
    int32_t life;
    int32_t life_max;
    tr_tick_vec2_t velocity;
    float px;
    float py;
    int32_t sprite_direction;
    uint8_t spawned_from_statue;
    int32_t who;
    int32_t old_direction_y;
    float gfx_off_y;
    float vanilla_gravity;
    float vanilla_max_fall_speed;
    int rc;
    int i;

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    extra = npc->extra_value;
    value_zero = (npc->value == 0.0f) ? 1 : 0;
    memcpy(buff_type, npc->buff_type, sizeof(buff_type));
    memcpy(buff_time, npc->buff_time, sizeof(buff_time));
    memcpy(player_interaction, npc->player_interaction, sizeof(player_interaction));
    shimmer = npc->shimmer_transparency;
    old_height = npc->height;
    old_type = npc->type;
    life = npc->life;
    life_max = npc->life_max;
    velocity = npc->velocity;
    px = npc->position.x;
    py = npc->position.y + (float)old_height;
    sprite_direction = npc->sprite_direction;
    spawned_from_statue = npc->spawned_from_statue;
    who = npc->who_am_i;
    old_direction_y = npc->old_direction_y;
    gfx_off_y = npc->gfx_off_y;
    vanilla_gravity = npc->vanilla_gravity;
    vanilla_max_fall_speed = npc->vanilla_max_fall_speed;

    rc = tr_npc_set_defaults_keep_place(sim, npc, new_type);
    if (rc != TR_TICK_OK)
        return rc;
    memcpy(npc->player_interaction, player_interaction, sizeof(player_interaction));
    npc->spawned_from_statue = spawned_from_statue;
    npc->sprite_direction = sprite_direction;
    npc->who_am_i = who;
    npc->old_direction_y = old_direction_y;
    npc->gfx_off_y = gfx_off_y;
    npc->vanilla_gravity = vanilla_gravity;
    npc->vanilla_max_fall_speed = vanilla_max_fall_speed;
    npc->position.x = px;
    npc->position.y = py;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    npc->velocity = velocity;
    npc->position.y -= (float)npc->height;
    for (i = 0; i < 20; i++) {
        npc->buff_type[i] = buff_type[i];
        npc->buff_time[i] = buff_time[i];
    }
    if (value_zero)
        npc->value = 0.0f;
    if (npc->life_max == life_max)
        npc->life = life;
    npc->shimmer_transparency = shimmer;
    npc->extra_value = extra;

    if (old_type == 478 && new_type == 479) {
        rc = transform_visuals_egg(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (old_type != new_type) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented TransformVisuals %d->%d NPC.cs 65385",
                                (int)old_type, (int)new_type);
    }

    if (npc->town_npc || (new_type >= 0 && tr_npc_sets_spawns_with_custom_name(new_type))
        || (new_type >= 0 && tr_npc_sets_acts_like_town_npc(new_type))) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GiveTownUniqueDataToNPCsThatNeedIt NPC.cs 65538");
    }
    if (npc->town_npc) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Transform townNPC NPC.cs 65539");
    }
    npc->alt_texture = 0;
    if (sim->world.net_mode == 2)
        npc->net_update = 1;
    return TR_TICK_OK;
}

int tr_npc_ai_style_089(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t num1427;
    float num1428;
    float hop_scale;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_089 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_089 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style89_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=89 NPC.cs 29717",
                                (int)type);

    /* NPC.cs 29719-29726. */
    if (npc->velocity.y == 0.0f) {
        npc->velocity.x *= 0.9f;
        npc->rotation += npc->velocity.x * 0.02f;
    } else {
        npc->velocity.x *= 0.99f;
        npc->rotation += npc->velocity.x * 0.04f;
    }

    /* NPC.cs 29728-29730. */
    num1427 = 900;
    if (expert_mode(sim))
        num1427 = 600;

    /* NPC.cs 29732-29736. */
    if (npc->just_hit) {
        npc->ai[0] -= (float)tr_rng_next_range(&sim->main_rand, 10, 21, 29733u);
        if (!expert_mode(sim))
            npc->ai[0] -= (float)tr_rng_next_range(&sim->main_rand, 10, 21, 29735u);
    }

    /* NPC.cs 29738-29740. */
    npc->ai[0] += 1.0f;
    if (npc->ai[0] >= (float)num1427) {
        rc = style89_transform(sim, npc, 479);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 29742-29750. */
    if (sim->world.net_mode != 1 && npc->velocity.y == 0.0f
        && (double)fabsf(npc->velocity.x) < 0.2
        && (double)npc->ai[0] >= (double)num1427 * 0.75) {
        num1428 = npc->ai[0] - (float)num1427 * 0.75f;
        num1428 /= (float)num1427 * 0.25f;
        if ((float)tr_rng_next_range(&sim->main_rand, -10, 120, 29745u)
            < num1428 * 100.0f) {
            npc->velocity.y -= (float)tr_rng_next_range(&sim->main_rand, 20, 40, 29746u)
                * 0.025f;
            npc->velocity.x += (float)tr_rng_next_range(&sim->main_rand, -20, 20, 29747u)
                * 0.025f;
            hop_scale = 1.0f + num1428 * 2.0f;
            npc->velocity.x *= hop_scale;
            npc->velocity.y *= hop_scale;
            npc->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style89(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num62;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 478 has no VanillaFindFrame case. Type 479 is NPC.cs 54218-54232. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (npc->type == 478) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (npc->type != 479) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-89 type NPC.cs 50549");
    }
    /* VanillaFindFrame type 479. NPC.cs 54218-54232. */
    npc->frame_counter += 1.0;
    num62 = 4;
    if (npc->frame_counter < (double)num62)
        npc->frame.y = 0;
    else if (npc->frame_counter < (double)(num62 * 2))
        npc->frame.y = num;
    else if (npc->frame_counter < (double)(num62 * 3))
        npc->frame.y = num * 2;
    else if (npc->frame_counter < (double)(num62 * 4 - 1))
        npc->frame.y = num;
    else
        npc->frame_counter = 0.0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
