/* Exact port of the inline aiStyle 19 body (burrowing ambushers).
 * Oracle: NPC.cs 16611-16703. Census ai_styles.json style=19.
 * Types: 69 Antlion. Fixtures reach type 69. Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style19_types[] = {
    69
};

int tr_npc_style19_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style19_types) / sizeof(k_style19_types[0]); i++) {
        if (k_style19_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}

/* nactive && Main.tileSolid[type]. -1 means the C# indexer would throw. */
static int feet_solid(tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    int sol;
    if (!tile_in(w, x, y))
        return -1;
    sol = main_tile_solid(sim, (int32_t)tile_type_at(w, x, y));
    if (sol < 0)
        return -1;
    return (tile_nactive(w, x, y) && sol) ? 1 : 0;
}

static const tr_tick_player_t *player_at(const tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return &sim->players[0];
    return &sim->players[i];
}

static int style19_can_hit_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;
    const tr_tick_player_t *pl;
    int32_t ti;

    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = &sim->players[ti];
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

/* Item.NPCtoBanner. Item.cs 1897. Type 69 -> 4. Other ids stay fail-closed. */
static int32_t npc_to_banner(int32_t id)
{
    if (id == 69)
        return 4;
    return -1;
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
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
                            "unimplemented Dust.NewDust on-screen NPC.cs 16687");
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

static int style19_air_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t idx;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;

    /* NPC.cs 16685-16696. Outer Next(2) always runs. NewDust is culled
     * off-screen; callers still write Main.dust[6000]. */
    if (tr_rng_next_max(&sim->main_rand, 2, 16685u) != 0)
        return TR_TICK_OK;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    rc = dust_new_culled(sim,
                         npc->position.x - 4.0f,
                         npc->position.y + (float)npc->height - 8.0f,
                         &idx);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot) {
        f = ck_obj_field(slot, "velocity");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            f->u.vec2.x *= 0.4f;
            f->u.vec2.y *= -1.0f;
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 2, 16690u) == 0) {
        if (slot) {
            f = ck_obj_field(slot, "noGravity");
            if (f && f->kind == TR_CK_KIND_BOOL)
                f->b = 1u;
            f = ck_obj_field(slot, "scale");
            if (f && f->kind == TR_CK_KIND_F32)
                f->u.f32 += 0.2f;
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    (void)idx;
    return TR_TICK_OK;
}

static int style19_fire(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        float cx, float cy, float vx, float vy)
{
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *proj;

    /* Projectile.NewProjectile type 31 (Sand Ball). NPC.cs 16648-16655.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). */
    rc = tr_projectile_new(sim, cx, cy, vx, vy, 31, 10, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_019 NewProjectile slot %d NPC.cs 16650", slot);
    proj = &sim->projectiles[slot];
    proj->who_am_i = slot;
    /* ApplyStatsFromSource for an NPC parent. Projectile.TML.cs 119-123. */
    proj->original_damage = proj->damage;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9388. */
    banner = npc_to_banner(npc_banner_id(npc));
    if (banner < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                (int)npc_banner_id(npc));
    proj->banner_id_to_respond_to = banner;
    proj->ai[0] = 2.0f;
    proj->time_left = 300;
    proj->friendly = 0;
    /* NetMessage.SendData is netMode 2 only. NPC.cs 16654. */
    npc->net_update = 1;
    return TR_TICK_OK;
}

int tr_npc_ai_style_019(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    float num281;
    float vx;
    float vy;
    float num282;
    float num283;
    float num284;
    int flag14;
    const tr_tick_player_t *pl;
    int32_t num288;
    int32_t num289;
    int32_t num290;
    int32_t num291;
    int flag15;
    int a;
    int b;
    int c;
    const tr_world_t *w;

    if (!sim || !npc || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 19 has no sim");
    if (!tr_npc_style19_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_019 type=%d NPC.cs 16611",
                                (int)npc->type);

    /* NPC.cs 16612. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    pl = player_at(sim, npc->target);
    num281 = 12.0f;
    vx = npc->position.x + (float)npc->width * 0.5f;
    vy = npc->position.y + (float)npc->height * 0.5f;
    num282 = pl->position.x + (float)(pl->width / 2) - vx;
    num283 = pl->position.y - vy;
    num284 = (float)sqrt((double)(num282 * num282 + num283 * num283));
    num284 = num281 / num284;
    num282 *= num284;
    num283 *= num284;
    flag14 = 0;

    /* NPC.cs 16622-16637. */
    if (npc->direction_y < 0) {
        npc->rotation = (float)(atan2((double)num283, (double)num282) + 1.57);
        flag14 = (!((double)npc->rotation < -1.2)
                  && !((double)npc->rotation > 1.2)) ? 1 : 0;
        if ((double)npc->rotation < -0.8)
            npc->rotation = -0.8f;
        else if ((double)npc->rotation > 0.8)
            npc->rotation = 0.8f;
        if (npc->velocity.x != 0.0f) {
            npc->velocity.x *= 0.9f;
            if ((double)npc->velocity.x > -0.1 || (double)npc->velocity.x < 0.1) {
                npc->net_update = 1;
                npc->velocity.x = 0.0f;
            }
        }
    }

    /* NPC.cs 16639-16644. PlaySound is a no-op under dedServ. */
    if (npc->ai[0] > 0.0f) {
        if (npc->ai[0] == 200.0f)
            (void)0;
        npc->ai[0] -= 1.0f;
    }

    /* NPC.cs 16646-16656. */
    if (sim->world.net_mode != 1 && flag14 && npc->ai[0] == 0.0f
        && style19_can_hit_player(sim, npc)) {
        npc->ai[0] = 200.0f;
        rc = style19_fire(sim, npc, vx, vy, num282, num283);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 16658-16703. Null-tile allocations are no-ops on a packed map.
     * Indexer throws leave the try and return. NPC.cs 16701-16703. */
    w = &sim->ck->world;
    num288 = tr_f32_to_i32(npc->position.x) / 16;
    num289 = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
    num290 = tr_f32_to_i32(npc->position.x + (float)npc->width) / 16;
    num291 = tr_f32_to_i32(npc->position.y + (float)npc->height) / 16;
    a = feet_solid(sim, w, num288, num291);
    b = feet_solid(sim, w, num289, num291);
    c = feet_solid(sim, w, num290, num291);
    if (a < 0 || b < 0 || c < 0)
        return TR_TICK_OK;
    flag15 = (a || b || c) ? 1 : 0;
    if (flag15) {
        npc->no_gravity = 1;
        npc->no_tile_collide = 1;
        npc->velocity.y = -0.2f;
        return TR_TICK_OK;
    }

    npc->no_gravity = 0;
    npc->no_tile_collide = 0;
    return style19_air_dust(sim, npc);
}

int tr_npc_find_frame_style19(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 69. NPC.cs 56392-56406. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (npc->type != 69) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-19 type NPC.cs 56392");
    }
    if (npc->ai[0] < 190.0f) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 6.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            count = sim->world.npc_frame_count[npc->type];
            if (npc->frame.y / num >= count - 1)
                npc->frame.y = 0;
        }
    } else {
        count = sim->world.npc_frame_count[npc->type];
        npc->frame_counter = 0.0;
        npc->frame.y = num * (count - 1);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
