/* Exact port of NPC.AI_111_DD2LightningBug.
 * Oracle: NPC.cs 32001-32002 / 50124-50297. Census ai_styles.json style=111.
 * Type 578 Etherian Lightning Bug. Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style111_types[] = {
    578
};

int tr_npc_style111_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style111_types) / sizeof(k_style111_types[0]); i++) {
        if (k_style111_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_111 NPC.cs %d", (int)line);
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-78. width/2 is integer. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. float mul then double sqrt. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static float vec2_dist_sq(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.DistanceSquared. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (v1 * v1) + (v2 * v2);
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* Vector2.Normalize: multiply by 1/Length. */
    float inv = 1.0f / vec2_len(x, y);
    *ox = x * inv;
    *oy = y * inv;
}

static void vec2_safe_normalize(float x, float y, float defx, float defy,
                                float *ox, float *oy)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    if ((x == 0.0f && y == 0.0f) || vec2_has_nans(x, y)) {
        *ox = defx;
        *oy = defy;
        return;
    }
    vec2_normalize(x, y, ox, oy);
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
    return &sim->npcs[i];
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}

static int main_tile_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid_top[type] != 0;
}

static int worldgen_solid_tile_obj(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(Tile). WorldGen.cs 51856-51868.
     * Null is handled by the caller. OOB/catch is false. */
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;
    int solid;
    int solid_top;

    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tid(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)w->tile_type[tid(w, x, y)];
    solid = main_tile_solid(sim, type);
    if (solid < 0)
        return -1;
    if (!solid)
        return 0;
    solid_top = main_tile_solid_top(sim, type);
    if (solid_top < 0)
        return -1;
    if (solid_top)
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static int in_world_fluff(const tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t fluff)
{
    /* WorldGen.InWorld. WorldGen.cs 5069-5075. */
    if (x < fluff || x >= sim->world.max_tiles_x - fluff)
        return 0;
    if (y < fluff || y >= sim->world.max_tiles_y - fluff)
        return 0;
    return 1;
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

static int can_hit_centers(tr_tick_sim_t *sim, float x1, float y1, float x2, float y2)
{
    /* Collision.CanHit(Center, 1, 1, target.Center, 1, 1). NPC.cs 50244. */
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq, x1, y1, 1, 1, x2, y2, 1, 1);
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
    return tr_ck_obj_field_fast(obj, name);
}

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y, int32_t line)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10)
        return TR_TICK_OK;
    return fail_line(sim, line);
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

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int32_t npc_to_banner(int32_t id)
{
    /* Item.NPCtoBanner. Item.cs 1897. Type 578 -> 266. */
    if (id == 578)
        return 266;
    return -1;
}

static int fire_proj(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                    float x, float y, float vx, float vy)
{
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *proj;

    /* Projectile.NewProjectile type 682. NPC.cs 50271.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    rc = tr_projectile_new(sim, x, y, vx, vy, 682, 50, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_111 NewProjectile slot %d NPC.cs 50271",
                                (int)slot);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource. Projectile.TML.cs 121. */
    proj->original_damage = proj->damage;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9388. */
    banner = npc_to_banner(npc_banner_id(npc));
    if (banner < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                (int)npc_banner_id(npc));
    proj->banner_id_to_respond_to = banner;
    /* NetMessage.SendData skipped at netMode 0. Projectile.cs 9375. */
    return TR_TICK_OK;
}

enum {
    k_tgt_none = 0,
    k_tgt_npc = 1,
    k_tgt_player = 2,
    k_tgt_tank = 3
};

static int only_crystal(const tr_tick_npc_t *n)
{
    /* NPCUtils.SearchFilters.OnlyCrystal. NPCUtils.cs 14-19. */
    if (n->type == 548)
        return !n->dont_take_damage_from_hostiles;
    return 0;
}

static int target_closest_old_ones(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPCUtils.TargetClosestOldOnesInvasion. NPCUtils.cs 224-233.
     * SearchForTarget(All, OnlyPlayersInCertainDistance(Center, 200), OnlyCrystal). */
    float best_npc_d2 = 3.402823466e+38f;
    int32_t best_npc = -1;
    float best_adj = 3.402823466e+38f;
    float best_tank_d = 3.402823466e+38f;
    int32_t best_tank = -1;
    int tank_kind = k_tgt_player;
    int32_t i;
    int32_t n;
    int32_t cap;
    float cx;
    float cy;
    int nearest_kind;
    int32_t nearest_index;
    tr_tick_player_t *owner;

    cx = npc_center_x(npc);
    cy = npc_center_y(npc);

    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    cap = 200;
    if (cap > TR_TICK_SIM_NPC_CAP)
        cap = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < cap; i++) {
        tr_tick_npc_t *other;
        float d2;
        if (i == npc->who_am_i)
            continue;
        if (i >= n)
            continue;
        other = &sim->npcs[i];
        if (!other->active)
            continue;
        if (!only_crystal(other))
            continue;
        d2 = vec2_dist_sq(cx, cy, npc_center_x(other), npc_center_y(other));
        if (d2 < best_npc_d2) {
            best_npc = i;
            best_npc_d2 = d2;
        }
    }

    n = sim->player_count;
    if (n > 255)
        n = 255;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    cap = 255;
    if (cap > TR_TICK_SIM_PLAYER_CAP)
        cap = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < cap; i++) {
        tr_tick_player_t *pl;
        float dist;
        float adj;
        int no_aggro;
        if (i >= n)
            continue;
        pl = &sim->players[i];
        if (!pl->active || pl->dead || pl->ghost)
            continue;
        /* SearchFilters.OnlyPlayersInCertainDistance. NPCUtils.cs 22. */
        if (vec2_dist(player_center_x(pl), player_center_y(pl), cx, cy) > 200.0f)
            continue;
        dist = vec2_dist(cx, cy, player_center_x(pl), player_center_y(pl));
        adj = dist - (float)pl->aggro;
        no_aggro = 0;
        if (npc->type >= 0 && npc->type < 688)
            no_aggro = pl->npc_type_no_aggro[npc->type] ? 1 : 0;
        if (no_aggro && npc->direction == 0)
            adj += 1000.0f;
        if (adj < best_adj) {
            best_tank = i;
            best_adj = adj;
            best_tank_d = dist;
            tank_kind = k_tgt_player;
        }
        if (pl->tank_pet >= 0 && !no_aggro)
            return fail_line(sim, 207);
    }

    nearest_kind = k_tgt_none;
    nearest_index = -1;
    if (best_npc != -1 && best_tank != -1) {
        float npc_d = (float)sqrt((double)best_npc_d2);
        if (npc_d < best_adj)
            nearest_kind = k_tgt_npc;
        else
            nearest_kind = tank_kind;
    } else if (best_npc != -1) {
        nearest_kind = k_tgt_npc;
    } else if (best_tank != -1) {
        nearest_kind = tank_kind;
    }
    if (nearest_kind == k_tgt_none)
        return TR_TICK_OK;

    if (nearest_kind == k_tgt_npc) {
        tr_tick_npc_t *crystal = npc_at(sim, best_npc);
        if (!crystal)
            return fail_line(sim, 69);
        nearest_index = crystal->who_am_i + 300;
        npc->target = nearest_index;
        npc->target_rect.x = tr_f32_to_i32(crystal->position.x);
        npc->target_rect.y = tr_f32_to_i32(crystal->position.y);
        npc->target_rect.w = crystal->width;
        npc->target_rect.h = crystal->height;
    } else if (nearest_kind == k_tgt_player) {
        tr_tick_player_t *pl = player_at(sim, best_tank);
        if (!pl)
            return fail_line(sim, 80);
        nearest_index = best_tank;
        npc->target = nearest_index;
        npc->target_rect.x = tr_f32_to_i32(pl->position.x);
        npc->target_rect.y = tr_f32_to_i32(pl->position.y);
        npc->target_rect.w = pl->width;
        npc->target_rect.h = pl->height;
    } else {
        return fail_line(sim, 82);
    }

    /* ShouldFaceTarget + FaceTarget. NPC.cs 58884-58922 / NPCUtils.cs 230-231. */
    if (nearest_kind == k_tgt_npc || nearest_kind == k_tgt_tank) {
        npc->direction = (!((float)(npc->target_rect.x + npc->target_rect.w / 2)
                            < npc_center_x(npc))) ? 1 : -1;
        npc->direction_y = (!((float)(npc->target_rect.y + npc->target_rect.h / 2)
                              < npc_center_y(npc))) ? 1 : -1;
        return TR_TICK_OK;
    }
    owner = player_at(sim, best_tank);
    if (!owner)
        return fail_line(sim, 58896);
    if (owner->dead || ((npc->type >= 0 && npc->type < 688
                         && owner->npc_type_no_aggro[npc->type])
                        && npc->direction != 0))
        return TR_TICK_OK;
    {
        float num = (float)(owner->width + owner->height + npc->width + npc->height)
            / 4.0f + 800.0f;
        if (owner->item_animation == 0 && owner->aggro < 0 && best_tank_d > num) {
            int face;
            if (npc->old_target >= 0)
                face = npc->old_target >= 255;
            else
                face = 1;
            if (!face)
                return TR_TICK_OK;
        }
    }
    npc->direction = (!((float)(npc->target_rect.x + npc->target_rect.w / 2)
                        < npc_center_x(npc))) ? 1 : -1;
    npc->direction_y = (!((float)(npc->target_rect.y + npc->target_rect.h / 2)
                          < npc_center_y(npc))) ? 1 : -1;
    return TR_TICK_OK;
}

static int has_player_target(const tr_tick_npc_t *npc)
{
    if (npc->target >= 0)
        return npc->target < 255;
    return 0;
}

static int has_npc_target(const tr_tick_npc_t *npc)
{
    if (npc->target >= 300)
        return npc->target < 500;
    return 0;
}

static int has_valid_target(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.HasValidTarget. NPC.cs 795-805. Type 578 uses new targeting. */
    tr_tick_player_t *pl;
    tr_tick_npc_t *other;
    int32_t idx;

    if (!has_player_target(npc)) {
        if (has_npc_target(npc)) {
            idx = npc->target - 300;
            other = npc_at(sim, idx);
            if (!other)
                return 0;
            return other->active ? 1 : 0;
        }
        return 0;
    }
    pl = player_at(sim, npc->target);
    if (!pl || !pl->active || pl->dead || pl->ghost) {
        if (has_npc_target(npc)) {
            idx = npc->target - 300;
            other = npc_at(sim, idx);
            if (!other)
                return 0;
            return other->active ? 1 : 0;
        }
        return 0;
    }
    return 1;
}

static int get_target_center(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                             float *out_x, float *out_y)
{
    /* NPC.GetTargetData. NPC.cs 983-991. NPCAimedTarget.Center uses Size/2f. */
    tr_tick_player_t *pl;
    tr_tick_npc_t *other;
    int32_t idx;

    if (!has_valid_target(sim, npc)) {
        *out_x = 0.0f;
        *out_y = 0.0f;
        return TR_TICK_OK;
    }
    if (has_npc_target(npc)) {
        idx = npc->target - 300;
        other = npc_at(sim, idx);
        if (!other)
            return fail_line(sim, 988);
        *out_x = other->position.x + (float)other->width * 0.5f;
        *out_y = other->position.y + (float)other->height * 0.5f;
        return TR_TICK_OK;
    }
    pl = player_at(sim, npc->target);
    if (!pl)
        return fail_line(sim, 991);
    *out_x = pl->position.x + (float)pl->width * 0.5f;
    *out_y = pl->position.y + (float)pl->height * 0.5f;
    return TR_TICK_OK;
}

static int type578_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    float px;
    float py;

    /* NPC.cs 50161-50186. Next(15) and Next(80) always run. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (tr_rng_next_max(&sim->main_rand, 15, 50161u) == 0) {
        px = npc->position.x;
        py = npc->position.y;
        if (npc->direction == -1)
            px += (float)(npc->width / 2);
        rc = dust_new_culled(sim, px, py, 50166);
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
        rc = dust_slot6000(sim, &slot);
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
        if (slot) {
            f = ck_obj_field(slot, "velocity");
            if (f && f->kind == TR_CK_KIND_VEC2 && vec2_has_nans(f->u.vec2.x, f->u.vec2.y)) {
                f->u.vec2.x = 0.0f;
                f->u.vec2.y = 0.0f;
            }
            f = ck_obj_field(slot, "scale");
            if (f && f->kind == TR_CK_KIND_F32)
                f->u.f32 = 0.65f;
            f = ck_obj_field(slot, "velocity");
            if (f && f->kind == TR_CK_KIND_VEC2) {
                f->u.vec2.y -= 0.8f;
                if (f->u.vec2.x * (float)npc->direction > 0.0f)
                    f->u.vec2.x *= -1.0f;
                if (f->u.vec2.y > 0.0f) {
                    f->u.vec2.x *= -0.5f;
                    f->u.vec2.y *= -0.5f;
                }
            }
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 80, 50176u) == 0) {
        float ang;
        float vx;
        float vy;
        float k_pi = (float)3.14159265358979323846 * 2.0f;
        /* Utils.NextFloat then ToRotationVector2. Utils.cs 754 / 963. */
        ang = (float)tr_rng_next_double(&sim->main_rand, 50177u) * k_pi;
        vx = (float)cos((double)ang);
        vy = (float)sin((double)ang);
        rc = dust_new_culled(sim, npc_center_x(npc), npc_center_y(npc), 50178);
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
        rc = dust_new_culled(sim, npc_center_x(npc), npc_center_y(npc), 50182);
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
        rc = dust_slot6000(sim, &slot);
        if (rc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return rc;
        }
        if (slot) {
            f = ck_obj_field(slot, "position");
            if (f && f->kind == TR_CK_KIND_VEC2) {
                f->u.vec2.x = npc_center_x(npc);
                f->u.vec2.y = npc_center_y(npc);
            }
            f = ck_obj_field(slot, "velocity");
            if (f && f->kind == TR_CK_KIND_VEC2) {
                f->u.vec2.x = vx * 1.5f;
                f->u.vec2.y = vy * 1.5f;
            }
            f = ck_obj_field(slot, "noGravity");
            if (f && f->kind == TR_CK_KIND_BOOL)
                f->b = 1u;
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

static int type578_fade_in(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num15;
    int32_t i;
    int32_t max_value;
    int rc;

    /* NPC.cs 50191-50220. PlayTrackedSound at 30 is presentation. */
    if (npc->local_ai[1] == 0.0f)
        npc->alpha = 255;
    if (npc->local_ai[1] < 60.0f) {
        npc->local_ai[1] += 1.0f;
        npc->alpha -= 5;
        if (npc->alpha < 0)
            npc->alpha = 0;
        num15 = tr_f32_to_i32(npc->local_ai[1]) / 10;
        max_value = 5;
        for (i = 0; i < num15; i++) {
            if (tr_rng_next_max(&sim->main_rand, max_value, 50212u) == 0) {
                /* NPC.cs 50213-50217: the culled NewDustDirect returns the
                 * Main.dust[6000] dummy, and the writes still land on it. */
                tr_ck_value_t *slot;
                tr_ck_value_t *f;
                float num16 = (float)sqrt((double)((float)npc->width * (float)npc->width
                                                   + (float)npc->height * (float)npc->height))
                    / 2.0f / 20.0f;

                rc = dust_new_culled(sim, npc->position.x, npc->position.y, 50213);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_slot6000(sim, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot) {
                    f = ck_obj_field(slot, "velocity");
                    if (f && f->kind == TR_CK_KIND_VEC2 && vec2_has_nans(f->u.vec2.x, f->u.vec2.y)) {
                        f->u.vec2.x = 0.0f;
                        f->u.vec2.y = 0.0f;
                    }
                    f = ck_obj_field(slot, "scale");
                    if (f && f->kind == TR_CK_KIND_F32)
                        f->u.f32 = 0.55f;
                    f = ck_obj_field(slot, "fadeIn");
                    if (f && f->kind == TR_CK_KIND_F32)
                        f->u.f32 = 0.7f;
                    f = ck_obj_field(slot, "velocity");
                    if (f && f->kind == TR_CK_KIND_VEC2) {
                        f->u.vec2.x *= 0.1f * num16;
                        f->u.vec2.y *= 0.1f * num16;
                        f->u.vec2.x += npc->velocity.x;
                        f->u.vec2.y += npc->velocity.y;
                    }
                }
            }
        }
    }
    return TR_TICK_OK;
}

static void separate_same_type(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float push)
{
    int32_t n;
    int32_t i;
    int32_t cap;

    /* NPC.cs 50223-50237. */
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    cap = 200;
    if (cap > TR_TICK_SIM_NPC_CAP)
        cap = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < cap; i++) {
        tr_tick_npc_t *other;
        if (i == npc->who_am_i)
            continue;
        if (i >= n)
            continue;
        other = &sim->npcs[i];
        if (!other->active || other->type != npc->type)
            continue;
        if (fabsf(npc->position.x - other->position.x)
            + fabsf(npc->position.y - other->position.y) < (float)npc->width) {
            if (npc->position.x < other->position.x)
                npc->velocity.x -= push;
            else
                npc->velocity.x += push;
            if (npc->position.y < other->position.y)
                npc->velocity.y -= push;
            else
                npc->velocity.y += push;
        }
    }
}

int tr_npc_ai_style_111(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num;
    float num3;
    float num4;
    float num5;
    int32_t num6;
    int32_t num7;
    float num8;
    float num11;
    float num12;
    float num13;
    float center_x;
    float center_y;
    float tx;
    float ty;
    float v4x;
    float v4y;
    float v5x;
    float v5y;
    int flag4;
    int flag5;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_111 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_111 has no checkpoint");
    if (!tr_npc_style111_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=111 NPC.cs 50124",
                                (int)npc->type);

    /* Type 578 overrides. NPC.cs 50146-50159. */
    num = 4.0f;
    num3 = 20.0f;
    num4 = 1.0f;
    num5 = 0.96f;
    num6 = 5;
    num7 = 30;
    num8 = 200.0f;
    num11 = 10.0f;
    num12 = 50.0f;
    num13 = 0.1f;

    center_x = npc_center_x(npc);
    center_y = npc_center_y(npc);
    rc = target_closest_old_ones(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    rc = get_target_center(sim, npc, &tx, &ty);
    if (rc != TR_TICK_OK)
        return rc;

    center_x += (float)(-npc->sprite_direction * 20);
    center_y += 10.0f;
    rc = type578_dust(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    rc = type578_fade_in(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    separate_same_type(sim, npc, num13);

    /* NPC.cs 50239-50240. */
    npc->rotation = fabsf(npc->velocity.x) * (float)npc->direction * 0.1f;
    npc->sprite_direction = npc->direction;
    v4x = tx - center_x;
    v4y = ty - center_y;
    vec2_safe_normalize(v4x, v4y, 0.0f, 1.0f, &v5x, &v5y);
    v5x *= num;
    v5y *= num;
    flag4 = can_hit_centers(sim, npc_center_x(npc), npc_center_y(npc), tx, ty);
    if (npc->local_ai[0] < 0.0f)
        npc->local_ai[0] += 1.0f;

    if (vec2_len(v4x, v4y) > num8 || !flag4) {
        {
            /* NPC.cs 50253: FNA Vector2 / float multiplies by 1 / divider. */
            float inv_div = 1.0f / num3;
            npc->velocity.x = (npc->velocity.x * (num3 - 1.0f) + v5x) * inv_div;
            npc->velocity.y = (npc->velocity.y * (num3 - 1.0f) + v5y) * inv_div;
        }
    } else if (v4y < num12) {
        npc->velocity.y -= 0.03f;
    } else if (npc->local_ai[0] >= 0.0f) {
        npc->velocity.x *= num5;
        npc->velocity.y *= num5;
        if (vec2_len(npc->velocity.x, npc->velocity.y) < num4
            && sim->world.net_mode != 1) {
            npc->local_ai[0] += 1.0f;
            if (npc->local_ai[0] >= (float)num6) {
                float sx;
                float sy;
                npc->local_ai[0] = -(float)num7;
                npc->direction = (v5x > 0.0f) ? 1 : -1;
                npc->sprite_direction = npc->direction;
                sx = v4x + ((25.0f - (-25.0f))
                            * (float)tr_rng_next_double(&sim->main_rand, 50266u)
                            + (-25.0f));
                sy = v4y + ((25.0f - (-25.0f))
                            * (float)tr_rng_next_double(&sim->main_rand, 50266u)
                            + (-25.0f));
                sx *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 50267u)
                    * 0.005f;
                sy *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 50267u)
                    * 0.005f;
                vec2_safe_normalize(sx, sy, 0.0f, 1.0f, &sx, &sy);
                sx *= num11;
                sy *= num11;
                sx *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 50269u)
                    * (1.0f / 160.0f);
                sy *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 50269u)
                    * (1.0f / 160.0f);
                rc = fire_proj(sim, npc, center_x, center_y, sx, sy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* NPC.cs 50279-50296. flag is always true. */
    flag5 = 0;
    if (ty < npc_center_y(npc))
        flag5 = 1;
    if (!flag5) {
        int32_t px = tr_f32_to_i32(npc_center_x(npc)) >> 4;
        int32_t py = tr_f32_to_i32(npc_center_y(npc)) >> 4;
        if (in_world_fluff(sim, px, py, 2)) {
            int solid;
            uint32_t bits;
            const tr_world_t *w = &sim->ck->world;
            if (tile_in(w, px, py)) {
                bits = w->state[tid(w, px, py)].bits;
                if ((bits & TR_STATE_ACTIVE) != 0) {
                    solid = worldgen_solid_tile_obj(sim, px, py);
                    if (solid < 0)
                        return fail_line(sim, 50287);
                    if (solid)
                        flag5 = 1;
                }
            }
        }
    }
    if (flag5) {
        npc->velocity.y -= 0.2f;
        if (npc->velocity.y < -10.0f)
            npc->velocity.y = -10.0f;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style111(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 578. NPC.cs 51505-51513. */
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
    if (!tr_npc_style111_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-111 type NPC.cs 51505");
    }
    npc->rotation = npc->velocity.x * 0.1f;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 4.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
        if (npc->frame.y >= num * 4)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
