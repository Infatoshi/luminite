/* Exact port of the inline aiStyle 48 body (free Golem head).
 * Oracle: NPC.cs 22262-22469. Census type 249. Unknown types fail closed.
 * FindFrame: NPC.cs 55440-55447. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static const int32_t k_style48_types[] = {
    249
};

int tr_npc_style48_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style48_types) / sizeof(k_style48_types[0]); i++) {
        if (k_style48_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    if (i >= sim->npc_count)
        return NULL;
    return &sim->npcs[i];
}

/* Entity.Center. Entity.cs 75-77. Integer width/2. */
static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

/* Entity.Bottom. Entity.cs 129-132. */
static float entity_bottom_x(float pos_x, int32_t width)
{
    return pos_x + (float)(width / 2);
}

static float entity_bottom_y(float pos_y, int32_t height)
{
    return pos_y + (float)height;
}

static void fill_can_hit(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int style48_can_hit_centers(tr_tick_sim_t *sim,
                                   float ax, float ay, int32_t aw, int32_t ah,
                                   float bx, float by, int32_t bw, int32_t bh)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq, ax, ay, aw, ah, bx, by, bw, bh);
}

static int style48_solid_tiles(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;
    int32_t start_x;
    int32_t end_x;
    int32_t start_y;
    int32_t end_y;
    int out;
    int rc;

    /* Collision.SolidTiles(Vector2, width, height). Collision.cs 2470. */
    fill_can_hit(sim, &cq);
    start_x = tr_f32_to_i32(npc->position.x / 16.0f);
    end_x = tr_f32_to_i32((npc->position.x + (float)npc->width) / 16.0f);
    start_y = tr_f32_to_i32(npc->position.y / 16.0f);
    end_y = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    rc = tr_collision_solid_tiles(&cq, start_x, end_x, start_y, end_y, &out);
    if (rc != TR_CQ_OK)
        return -1;
    return out;
}

static float get_my_balance(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.GetMyBalance. NPC.cs 11791-11797. */
    if (npc->stats_are_scaled_for_this_many_players <= 1)
        return 1.0f;
    (void)sim;
    return -1.0f;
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
    /* Item.NPCtoBanner. Item.cs 1897-2640. Type 249 has no banner. */
    if (id == 249)
        return 0;
    return -1;
}

static int style48_fire(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        float x, float y, float vx, float vy,
                        int32_t proj_type, int32_t damage, int set_time_left,
                        int32_t line)
{
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *proj;

    /* Nested Main.netMode != 1. NPC.cs 22353 / 22446. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    rc = tr_projectile_new(sim, x, y, vx, vy, proj_type, damage, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_048 NewProjectile slot %d NPC.cs %d",
                                (int)slot, (int)line);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource. Projectile.TML.cs 121. */
    proj->original_damage = damage;
    banner = npc_to_banner(npc_banner_id(npc));
    if (banner < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                (int)npc_banner_id(npc));
    proj->banner_id_to_respond_to = banner;
    if (set_time_left)
        proj->time_left = 300;
    return TR_TICK_OK;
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

static int dust_slot_6000(tr_tick_sim_t *sim, tr_ck_value_t **out)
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

    /* Dust.NewDust. Dust.cs 145-165. netMode 2, paused, gen, and the
     * screen rectangle return 6000 with no RNG. */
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
                            "unimplemented Dust.NewDust on-screen NPC.cs 22457");
}

static int dust_perfect_write(tr_ck_value_t *slot, float px, float py,
                              float vx, float vy)
{
    tr_ck_value_t *f;

    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "position");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = px;
        f->u.vec2.y = py;
    }
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = vx;
        f->u.vec2.y = vy;
    }
    return TR_TICK_OK;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float rng_next_float_direction(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloatDirection. Utils.cs 755. */
    return (float)tr_rng_next_double(&sim->main_rand, site) * 2.0f - 1.0f;
}

static int style48_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num765;
    int32_t idx;
    float scale;
    float pi;
    float ang;
    float mag;
    float px;
    float py;
    float vx;
    float vy;
    float bottom_x;
    float bottom_y;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int rc;

    /* NPC.cs 22453-22467. Argument RNG runs before NewDust. */
    if (sim->world.get_good_world)
        return TR_TICK_OK;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    scale = npc->scale;
    pi = (float)3.14159265358979323846;
    num765 = tr_rng_next_max(&sim->main_rand, 2, 22455u) * 2 - 1;
    bottom_x = entity_bottom_x(npc->position.x, npc->width);
    bottom_y = entity_bottom_y(npc->position.y, npc->height);
    px = bottom_x + (float)(num765 * 22) * scale;
    py = bottom_y + -22.0f * scale;
    ang = pi / 2.0f + -(pi / 2.0f) * (float)num765
        + rng_next_float_direction(sim, 22457u) * (pi / 4.0f);
    mag = 2.0f + rng_next_float(sim, 22457u);
    vx = (float)cos((double)ang) * mag;
    vy = (float)sin((double)ang) * mag;
    rc = dust_new_culled(sim, px, py, &idx);
    if (rc != TR_TICK_OK) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
    rc = dust_slot_6000(sim, &slot);
    if (rc != TR_TICK_OK) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
    dust_perfect_write(slot, px, py, vx, vy);
    if (slot) {
        f = ck_obj_field(slot, "velocity");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            f->u.vec2.x += npc->velocity.x;
            f->u.vec2.y += npc->velocity.y;
        }
        f = ck_obj_field(slot, "noGravity");
        if (f && f->kind == TR_CK_KIND_BOOL)
            f->b = 1u;
    }
    px = bottom_x + rng_next_float_direction(sim, 22461u) * 6.0f * scale;
    py = bottom_y + (rng_next_float(sim, 22461u) * -4.0f - 8.0f) * scale;
    vx = 0.0f;
    vy = 2.0f + rng_next_float(sim, 22461u);
    rc = dust_new_culled(sim, px, py, &idx);
    if (rc != TR_TICK_OK) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
    rc = dust_slot_6000(sim, &slot);
    if (rc != TR_TICK_OK) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return rc;
    }
    dust_perfect_write(slot, px, py, vx, vy);
    if (slot) {
        f = ck_obj_field(slot, "fadeIn");
        if (f && f->kind == TR_CK_KIND_F32)
            f->u.f32 = 0.0f;
        f = ck_obj_field(slot, "scale");
        if (f && f->kind == TR_CK_KIND_F32)
            f->u.f32 = 0.7f + rng_next_float(sim, 22463u) * 0.5f;
        else
            (void)rng_next_float(sim, 22463u);
        f = ck_obj_field(slot, "noGravity");
        if (f && f->kind == TR_CK_KIND_BOOL)
            f->b = 1u;
        f = ck_obj_field(slot, "velocity");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            f->u.vec2.x += npc->velocity.x;
            f->u.vec2.y += npc->velocity.y;
        }
    } else {
        (void)rng_next_float(sim, 22463u);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    (void)idx;
    return TR_TICK_OK;
}

int tr_npc_ai_style_048(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag37;
    int flag38;
    int rc;
    int32_t ti;
    int32_t gb;
    int32_t num748;
    int32_t num750;
    int32_t num759;
    int32_t num757;
    int solid;
    float num741;
    float num742;
    float num743;
    float num744;
    float num745;
    float num746;
    float num747;
    float num749;
    float num752;
    float num753;
    float num754;
    float num756;
    float num758;
    float num761;
    float num762;
    float num763;
    float cx;
    float cy;
    float pcx;
    float pcy;
    float gcx;
    float gcy;
    tr_tick_player_t *pl;
    tr_tick_npc_t *boss;
    double boss_life;
    double boss_max;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_048 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_048 has no checkpoint");
    if (!tr_npc_style48_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=48 NPC.cs 22262",
                                (int)npc->type);

    /* NPC.cs 22264-22270. */
    flag37 = 0;
    num741 = get_my_balance(sim, npc);
    if (num741 < 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GetMyBalance scaled NPC.cs 11795");
    if (sim->world.get_good_world)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented getGoodWorld AI_048 NPC.cs 22266");
    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_048 missing player NPC.cs 22269");
    pcx = entity_center_x(pl->position.x, pl->width);
    pcy = entity_center_y(pl->position.y, pl->height);
    if (((pl->zone4.value & (uint8_t)(1u << 5)) == 0
         && (pl->zone1.value & (uint8_t)(1u << 4)) == 0)
        || (double)pcy < sim->world.world_surface * 16.0)
        num741 *= 2.0f;

    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    if (!style48_can_hit_centers(sim, cx, cy, 1, 1, pcx, pcy, 1, 1)) {
        npc->no_tile_collide = 1;
        flag37 = 1;
    } else if (npc->no_tile_collide) {
        solid = style48_solid_tiles(sim, npc);
        if (solid < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_048 SolidTiles NPC.cs 22276");
        if (solid)
            npc->no_tile_collide = 0;
    }

    /* NPC.cs 22280-22283. */
    gb = sim->world.npc_golem_boss;
    if (gb < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StrikeNPCNoInteraction AI_048 NPC.cs 22281");
    boss = npc_at(sim, gb);
    if (!boss)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_048 golemBoss slot %d NPC.cs 22319", (int)gb);

    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_048 missing player after TargetClosest NPC.cs 22289");
    pcx = entity_center_x(pl->position.x, pl->width);
    pcy = entity_center_y(pl->position.y, pl->height);

    /* NPC.cs 22286-22315. */
    num742 = 7.0f;
    num743 = 0.05f;
    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    num744 = pcx - cx;
    num745 = pcy - cy - 300.0f;
    num746 = (float)sqrt((double)(num744 * num744 + num745 * num745));
    num746 = num742 / num746;
    num744 *= num746;
    num745 *= num746;
    if (npc->velocity.x < num744) {
        npc->velocity.x += num743;
        if (npc->velocity.x < 0.0f && num744 > 0.0f)
            npc->velocity.x += num743;
    } else if (npc->velocity.x > num744) {
        npc->velocity.x -= num743;
        if (npc->velocity.x > 0.0f && num744 < 0.0f)
            npc->velocity.x -= num743;
    }
    if (npc->velocity.y < num745) {
        npc->velocity.y += num743;
        if (npc->velocity.y < 0.0f && num745 > 0.0f)
            npc->velocity.y += num743;
    } else if (npc->velocity.y > num745) {
        npc->velocity.y -= num743;
        if (npc->velocity.y > 0.0f && num745 < 0.0f)
            npc->velocity.y -= num743;
    }

    /* NPC.cs 22317-22338. */
    num747 = (num741 + 4.0f) / 5.0f;
    npc->ai[1] += num747;
    boss_life = (double)boss->life;
    boss_max = (double)boss->life_max;
    if (boss_life < boss_max * 0.8)
        npc->ai[1] += num747;
    if (boss_life < boss_max * 0.6)
        npc->ai[1] += num747;
    if (boss_life < boss_max * 0.2)
        npc->ai[1] += num747;
    if (boss_life < boss_max * 0.1)
        npc->ai[1] += num747;
    num748 = 300;
    if (npc->ai[1] < 20.0f || npc->ai[1] > (float)(num748 - 20))
        npc->local_ai[0] = 1.0f;
    else
        npc->local_ai[0] = 0.0f;
    if (flag37)
        npc->ai[1] = 20.0f;

    /* NPC.cs 22340-22356. Eye beam 258. */
    if (npc->ai[1] >= (float)num748) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[1] = 0.0f;
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            pl = player_at(sim, 0);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_048 missing player beam NPC.cs 22347");
        cx = entity_center_x(npc->position.x, npc->width);
        cy = entity_center_y(npc->position.y, npc->height) - 10.0f * npc->scale;
        num749 = 8.0f;
        num750 = 20;
        num752 = pl->position.x + (float)pl->width * 0.5f - cx;
        num753 = pl->position.y + (float)pl->height * 0.5f - cy;
        num754 = (float)sqrt((double)(num752 * num752 + num753 * num753));
        num754 = num749 / num754;
        num752 *= num754;
        num753 *= num754;
        rc = style48_fire(sim, npc, cx, cy, num752, num753, 258, num750, 0, 22354);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 22358-22450. Dual eye fire 259. */
    num756 = num741;
    npc->ai[2] += num756;
    if (boss_life < boss_max / 1.25)
        npc->ai[2] += num756;
    if (boss_life < boss_max / 1.5)
        npc->ai[2] += num756;
    if (boss->life < boss->life_max / 2)
        npc->ai[2] += num756;
    if (boss->life < boss->life_max / 3)
        npc->ai[2] += num756;
    if (boss->life < boss->life_max / 4)
        npc->ai[2] += num756;
    if (boss->life < boss->life_max / 5)
        npc->ai[2] += num756;
    if (boss->life < boss->life_max / 6)
        npc->ai[2] += num756;
    flag38 = 0;
    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_048 missing player flag38 NPC.cs 22382");
    pcx = entity_center_x(pl->position.x, pl->width);
    pcy = entity_center_y(pl->position.y, pl->height);
    gcx = entity_center_x(boss->position.x, boss->width);
    gcy = entity_center_y(boss->position.y, boss->height);
    if (!style48_can_hit_centers(sim, gcx, gcy, 1, 1, pcx, pcy, 1, 1))
        flag38 = 1;
    if (flag38)
        npc->ai[2] += num756 * 10.0f;
    if (npc->ai[2] > (float)(100 + tr_rng_next_max(&sim->main_rand, 4800, 22388u))) {
        npc->ai[2] = 0.0f;
        for (num757 = 0; num757 < 2; num757++) {
            cx = entity_center_x(npc->position.x, npc->width);
            cy = entity_center_y(npc->position.y, npc->height) - 50.0f * npc->scale;
            if (num757 == 0)
                cx -= 14.0f * npc->scale;
            else if (num757 == 1)
                cx += 14.0f * npc->scale;
            num758 = 11.0f;
            num759 = 24;
            if (boss_life < boss_max * 0.5) {
                num759++;
                num758 += 0.25f;
            }
            if (boss_life < boss_max * 0.4) {
                num759++;
                num758 += 0.25f;
            }
            if (boss_life < boss_max * 0.3) {
                num759++;
                num758 += 0.25f;
            }
            if (boss_life < boss_max * 0.2) {
                num759++;
                num758 += 0.25f;
            }
            if (boss_life < boss_max * 0.1) {
                num759++;
                num758 += 0.25f;
            }
            num761 = pl->position.x + (float)pl->width * 0.5f;
            num762 = pl->position.y + (float)pl->height * 0.5f;
            if (flag38) {
                num759 = tr_f64_to_i32((double)num759 * 1.5);
                num758 *= 2.5f;
                num761 += pl->velocity.x * rng_next_float(sim, 22434u) * 50.0f;
                num762 += pl->velocity.y * rng_next_float(sim, 22435u) * 50.0f;
            }
            num761 -= cx;
            num762 -= cy;
            num763 = (float)sqrt((double)(num761 * num761 + num762 * num762));
            num763 = num758 / num763;
            num761 *= num763;
            num762 *= num763;
            cx += num761 * 3.0f;
            cy += num762 * 3.0f;
            rc = style48_fire(sim, npc, cx, cy, num761, num762, 259, num759, 1, 22447);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    rc = style48_dust(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style48(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style48_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-48 type NPC.cs 55440");
    }
    /* VanillaFindFrame type 249. NPC.cs 55440-55447. */
    if (npc->local_ai[0] == 1.0f)
        npc->frame.y = num;
    else
        npc->frame.y = 0;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 16.0)
        npc->frame_counter = 0.0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
