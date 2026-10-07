/* Exact port of the inline aiStyle 13 body (anchored plants).
 * Oracle: NPC.cs 14973-15203. Census ai_styles.json style=13.
 * Types: 43 Man Eater, 56 Snatcher, 101 Fungi Bulb, 175 Angry Trapper,
 * 259 Fungi Bulb (plantera tentacle), 260 Plantera's Tentacle.
 * Fixtures reach type 56. Other registered types fail closed at the first
 * unreached branch. */

#include "terraria/collision_tile.h"
#include "terraria/collision_query.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style13_types[] = {
    43, 56, 101, 175, 259, 260
};

int tr_npc_style13_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style13_types) / sizeof(k_style13_types[0]); i++) {
        if (k_style13_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int player_dead_or_ghost(const tr_tick_player_t *pl)
{
    /* Player.DeadOrGhost. Player.cs 2731-2736. */
    if (!pl)
        return 1;
    if (pl->dead)
        return 1;
    return pl->ghost ? 1 : 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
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

/* Gore.NewGore for type 72/227/228. Gore.cs 1092-1260. Main.gore is a skipped
 * other_section array; write through the collections tree when present. */
static int gore_newgore_plant(tr_tick_sim_t *sim, float px, float py,
                              float vx, float vy, int32_t type)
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
    set_f32(slot, "scale", 1.0f);
    set_bool(slot, "sticky", 1);
    set_i32(slot, "timeLeft", sim->world.gore_gore_time);
    set_i32(slot, "realType", 0);
    set_vec2(slot, "drawOffset", 0.0f, 0.0f);
    return TR_TICK_OK;
}

/* VanillaHitEffect death branch for types 43/56/175. NPC.cs 73208-73238.
 * Dust is screen-culled with no RNG. Gore.NewGore still draws Main.rand. */
static int hit_effect_plant(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int i;
    int rc;
    int32_t gore0;
    int32_t gore1;

    if (npc->life > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect living NPC.cs 73209");
    }
    for (i = 0; i < 50; i++) {
        if (!dust_newdust_culled(sim, npc->position.x, npc->position.y)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust HitEffect NPC.cs 73217");
        }
    }
    if (npc->type == 175) {
        gore0 = 227;
        gore1 = 228;
    } else {
        gore0 = 72;
        gore1 = 72;
    }
    rc = gore_newgore_plant(sim, npc->position.x, npc->position.y,
                            npc->velocity.x, npc->velocity.y, gore0);
    if (rc != TR_TICK_OK) return rc;
    rc = gore_newgore_plant(sim, npc->position.x, npc->position.y,
                            npc->velocity.x, npc->velocity.y, gore1);
    if (rc != TR_TICK_OK) return rc;
    return TR_TICK_OK;
}

int tr_npc_ai_style_013(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t tx;
    int32_t ty;
    int rc;
    int32_t ti;
    const tr_tick_player_t *pl;
    float num190;
    float num191;
    float max_tiles_x;
    float vector25_x;
    float vector25_y;
    float num192;
    float num193;
    float num194;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_013 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_013 has no checkpoint");

    type = npc->type;

    /* NPC.cs 14975-14976. Vanilla compares ai[1] against maxTilesX. */
    max_tiles_x = (float)sim->world.max_tiles_x;
    if (npc->ai[0] < 0.0f || npc->ai[0] >= max_tiles_x
        || npc->ai[1] < 0.0f || npc->ai[1] >= max_tiles_x)
        return TR_TICK_OK;

    tx = tr_f32_to_i32(npc->ai[0]);
    ty = tr_f32_to_i32(npc->ai[1]);
    /* Main.tile is never null in the packed checkpoint. NPC.cs 14977-14978. */
    if (!tile_in_world(&sim->ck->world, tx, ty)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_013 tile indexer NPC.cs 14981");
    }
    if (!tile_active_at(&sim->ck->world, tx, ty)) {
        /* NPC.cs 14981-14985. */
        npc->life = -1;
        if (type == 43 || type == 56 || type == 175)
            rc = hit_effect_plant(sim, npc);
        else
            rc = tr_npc_combat_hit_effect(sim, npc);
        if (rc != TR_TICK_OK) return rc;
        npc->active = 0;
        return TR_TICK_OK;
    }

    /* FixExploitManEaters.ProtectSpot. NPC.cs 14988.
     * IndexesProtected is not in the tick schema; it is cleared each tick
     * in Main.DoUpdateInWorld (Main.cs 15301) and does not change captured
     * state. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK) return rc;

    num190 = 0.035f;
    num191 = 150.0f;
    if (type == 43)
        num191 = sim->world.get_good_world ? 350.0f : 250.0f;
    if (type == 101)
        num191 = 175.0f;
    if (type == 259)
        num191 = 100.0f;
    if (type == 175) {
        num191 = 500.0f;
        num190 = 0.05f;
    }
    if (type == 260) {
        num191 = 350.0f;
        num190 = 0.15f;
    }

    npc->ai[2] += 1.0f;
    if (npc->ai[2] > 300.0f) {
        num191 = (float)tr_f64_to_i32((double)num191 * 1.3);
        if (npc->ai[2] > 450.0f)
            npc->ai[2] = 0.0f;
    }

    vector25_x = npc->ai[0] * 16.0f + 8.0f;
    vector25_y = npc->ai[1] * 16.0f + 8.0f;
    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = &sim->players[ti];
    num192 = pl->position.x + (float)(pl->width / 2) - (float)(npc->width / 2)
        - vector25_x;
    num193 = pl->position.y + (float)(pl->height / 2) - (float)(npc->height / 2)
        - vector25_y;
    num194 = (float)sqrt((double)(num192 * num192 + num193 * num193));
    if (num194 > num191) {
        num194 = num191 / num194;
        num192 *= num194;
        num193 *= num194;
    }

    if (npc->position.x < npc->ai[0] * 16.0f + 8.0f + num192) {
        npc->velocity.x += num190;
        if (npc->velocity.x < 0.0f && num192 > 0.0f)
            npc->velocity.x += num190 * 1.5f;
    } else if (npc->position.x > npc->ai[0] * 16.0f + 8.0f + num192) {
        npc->velocity.x -= num190;
        if (npc->velocity.x > 0.0f && num192 < 0.0f)
            npc->velocity.x -= num190 * 1.5f;
    }

    if (npc->position.y < npc->ai[1] * 16.0f + 8.0f + num193) {
        npc->velocity.y += num190;
        if (npc->velocity.y < 0.0f && num193 > 0.0f)
            npc->velocity.y += num190 * 1.5f;
    } else if (npc->position.y > npc->ai[1] * 16.0f + 8.0f + num193) {
        npc->velocity.y -= num190;
        if (npc->velocity.y > 0.0f && num193 < 0.0f)
            npc->velocity.y -= num190 * 1.5f;
    }

    if (type == 43) {
        if (sim->world.get_good_world) {
            if ((double)npc->velocity.x > 3.5)
                npc->velocity.x = 3.5f;
            if ((double)npc->velocity.x < -3.5)
                npc->velocity.x = -3.5f;
            if ((double)npc->velocity.y > 3.5)
                npc->velocity.y = 3.5f;
            if ((double)npc->velocity.y < -3.5)
                npc->velocity.y = -3.5f;
        } else {
            if (npc->velocity.x > 3.0f)
                npc->velocity.x = 3.0f;
            if (npc->velocity.x < -3.0f)
                npc->velocity.x = -3.0f;
            if (npc->velocity.y > 3.0f)
                npc->velocity.y = 3.0f;
            if (npc->velocity.y < -3.0f)
                npc->velocity.y = -3.0f;
        }
    } else if (type == 175) {
        if (npc->velocity.x > 4.0f)
            npc->velocity.x = 4.0f;
        if (npc->velocity.x < -4.0f)
            npc->velocity.x = -4.0f;
        if (npc->velocity.y > 4.0f)
            npc->velocity.y = 4.0f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
    } else {
        if (npc->velocity.x > 2.0f)
            npc->velocity.x = 2.0f;
        if (npc->velocity.x < -2.0f)
            npc->velocity.x = -2.0f;
        if (npc->velocity.y > 2.0f)
            npc->velocity.y = 2.0f;
        if (npc->velocity.y < -2.0f)
            npc->velocity.y = -2.0f;
    }

    if (type == 259 || type == 260) {
        npc->rotation = (float)atan2((double)num193, (double)num192) + 1.57f;
    } else {
        if (num192 > 0.0f) {
            npc->sprite_direction = 1;
            npc->rotation = (float)atan2((double)num193, (double)num192);
        }
        if (num192 < 0.0f) {
            npc->sprite_direction = -1;
            npc->rotation = (float)atan2((double)num193, (double)num192) + 3.14f;
        }
    }

    if (npc->collide_x) {
        npc->net_update = 1;
        npc->velocity.x = npc->old_velocity.x * -0.7f;
        if (npc->velocity.x > 0.0f && npc->velocity.x < 2.0f)
            npc->velocity.x = 2.0f;
        if (npc->velocity.x < 0.0f && npc->velocity.x > -2.0f)
            npc->velocity.x = -2.0f;
    }
    if (npc->collide_y) {
        npc->net_update = 1;
        npc->velocity.y = npc->old_velocity.y * -0.7f;
        if (npc->velocity.y > 0.0f && npc->velocity.y < 2.0f)
            npc->velocity.y = 2.0f;
        if (npc->velocity.y < 0.0f && npc->velocity.y > -2.0f)
            npc->velocity.y = -2.0f;
    }

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    if (type == 101 && !player_dead_or_ghost(pl)) {
        /* Clinger cursed flame. NPC.cs 15143-15167 (critters lane). */
        if (npc->just_hit)
            npc->local_ai[0] = 0.0f;
        npc->local_ai[0] += 1.0f;
        if (npc->local_ai[0] >= 120.0f) {
            tr_collision_ctx_t ctx;
            tr_collision_query_t cq;
            int hit;
            memset(&ctx, 0, sizeof(ctx));
            ctx.world = &sim->ck->world;
            ctx.max_tiles_x = sim->world.max_tiles_x;
            ctx.max_tiles_y = sim->world.max_tiles_y;
            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            hit = !tr_collision_solid_collision(&ctx, (tr_vec2_t){ npc->position.x, npc->position.y },
                                                npc->width, npc->height)
                && tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                        npc->height, pl->position.x, pl->position.y,
                                        pl->width, pl->height);
            if (hit) {
                float cx = npc->position.x + (float)npc->width * 0.5f;
                float cy = npc->position.y + (float)npc->height * 0.5f;
                float dx = pl->position.x + (float)pl->width * 0.5f - cx
                    + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 15150u);
                float dy = pl->position.y + (float)pl->height * 0.5f - cy
                    + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 15151u);
                float len = (float)sqrt((double)(dx * dx + dy * dy));
                /* GetAttackDamage_ForProjectiles(22, 17.6). NPC.cs 1188. */
                int32_t dmg = tr_f32_to_i32((sim->world.override_for_expert_mode
                                              || sim->world.get_good_world) ? 17.6f : 22.0f);
                int32_t slot = -1;
                int rc2;
                len = 10.0f / len;
                dx *= len;
                dy *= len;
                rc2 = tr_projectile_new(sim, cx, cy, dx, dy, 96, dmg, 0.0f,
                                        sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                rc2 = tr_npc_projectile_from_npc(sim, npc, slot);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
                    sim->projectiles[slot].time_left = 300;
                npc->local_ai[0] = 0.0f;
            } else {
                npc->local_ai[0] = 100.0f;
            }
        }
    }

    if (type != 260 || player_dead_or_ghost(pl))
        return TR_TICK_OK;

    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_013 type 260 spawn NPC.cs 15170");
}

int tr_npc_find_frame_style13(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame always subtracts netOffset. NPC.cs 58685. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    type = npc->type;
    switch (type) {
    case 43:
    case 56:
    case 175:
        /* VanillaFindFrame. NPC.cs 56845-56858. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter < 6.0)
            npc->frame.y = 0;
        else if (npc->frame_counter < 12.0)
            npc->frame.y = num;
        else if (npc->frame_counter < 18.0)
            npc->frame.y = num * 2;
        else if (npc->frame_counter < 24.0)
            npc->frame.y = num;
        if (npc->frame_counter == 23.0)
            npc->frame_counter = 0.0;
        break;
    case 101:
        /* VanillaFindFrame. NPC.cs 56873-56880. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 6.0) {
            npc->frame.y += num * 2;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y > num * 2)
            npc->frame.y = 0;
        break;
    case 259:
    case 260:
        /* No VanillaFindFrame case. NPC.cs 50557 switch falls through. */
        break;
    default:
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-13 type NPC.cs 56845");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
