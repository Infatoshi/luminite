/* Exact port of Projectile.VanillaAI aiStyle 111 (ProjAIStyleID.DryadWard).
 * Oracle: Projectile.cs 26320-26321 dispatch, AI_111_DryadsWard 29011-29098.
 * Census ai_styles.json projectile style=111. Type 586 DryadsWardCircle.
 *
 * Supported type: 586. Unknown types fail closed. Dust.NewDust screen-culls
 * before RNG; culled writes land on Main.dust[6000]. Lighting and sound are
 * skipped under Main.dedServ / netMode 0.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/buff.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

enum {
    TR_STYLE111_TYPE = 586,
    TR_STYLE111_DRYAD = 20,
    TR_STYLE111_DUMMY = 488,
    TR_STYLE111_BUFF_WARD = 165,
    TR_STYLE111_BUFF_BANE = 186,
    TR_STYLE111_PLAYER_BUFFS = 44,
    TR_STYLE111_NPC_BUFFS = 20,
    TR_STYLE111_BUFF_CAP = 355
};

int tr_projectile_style111_supported_type(int32_t type)
{
    return type == TR_STYLE111_TYPE;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 29019. */
    return (float)3.14159265358979323846;
}

static float lerp_f(float a, float b, float t)
{
    /* MathHelper.Lerp. Projectile.cs 29027. */
    return a + (b - a) * t;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static float vec2_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    /* FNA Vector2.Distance. Entity.Distance. */
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return (float)sqrt((double)((dx * dx) + (dy * dy)));
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * inv;
    *oy = y * inv;
}

static int f32_mod_eq0(float x, float m)
{
    /* C# float % with trunc toward zero. Projectile.cs 29084. */
    return fmodf(x, m) == 0.0f;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any RNG. */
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_dummy_write(tr_tick_sim_t *sim, float px, float py,
                            float vx, float vy, int add_scale)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Projectile.cs 29051");
    v->b = 1;
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].position Projectile.cs 29052");
    v->u.vec2.x = px;
    v->u.vec2.y = py;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs 29054");
    v->u.vec2.x = vx;
    v->u.vec2.y = vy;
    if (add_scale) {
        v = ck_obj_field(slot, "scale");
        if (!v || v->kind != TR_CK_KIND_F32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 29055");
        v->u.f32 += 0.5f;
    }
    return TR_TICK_OK;
}

static int main_debuff(int32_t type)
{
    int row;

    row = tr_buff_find(type);
    if (row < 0)
        return 0;
    return tr_buff_main_debuff(row) ? 1 : 0;
}

static int buff_immune(const uint8_t *immune, int32_t type)
{
    if (type < 0 || type >= TR_STYLE111_BUFF_CAP)
        return 0;
    return immune[type] ? 1 : 0;
}

static int player_find_buff(const tr_tick_player_t *pl, int32_t type)
{
    int32_t i;

    /* Player.FindBuffIndex. Player.cs 3690-3700. */
    if (buff_immune(pl->buff_immune, type))
        return -1;
    for (i = 0; i < TR_STYLE111_PLAYER_BUFFS; i++) {
        if (pl->buff_time[i] >= 1 && pl->buff_type[i] == type)
            return i;
    }
    return -1;
}

static int npc_find_buff(const tr_tick_npc_t *npc, int32_t type)
{
    int32_t i;

    /* NPC.FindBuffIndex. NPC.cs 73366-73376. */
    if (buff_immune(npc->buff_immune, type))
        return -1;
    for (i = 0; i < TR_STYLE111_NPC_BUFFS; i++) {
        if (npc->buff_time[i] >= 1 && npc->buff_type[i] == type)
            return i;
    }
    return -1;
}

static void player_del_buff(tr_tick_player_t *pl, int32_t b)
{
    int32_t i;
    int32_t num;

    /* Player.DelBuff. Player.cs 3850-3866. */
    pl->buff_time[b] = 0;
    pl->buff_type[b] = 0;
    num = 0;
    for (i = 0; i < TR_STYLE111_PLAYER_BUFFS - 1; i++) {
        if (pl->buff_time[i] != 0 && pl->buff_type[i] != 0) {
            if (num < i) {
                pl->buff_time[num] = pl->buff_time[i];
                pl->buff_type[num] = pl->buff_type[i];
                pl->buff_time[i] = 0;
                pl->buff_type[i] = 0;
            }
            num++;
        }
    }
}

static void npc_del_buff(tr_tick_npc_t *npc, int32_t buff_index)
{
    int32_t i;
    int32_t j;

    /* NPC.DelBuff. NPC.cs 73461-73474. netMode is 0 so SendData is skipped. */
    npc->buff_time[buff_index] = 0;
    npc->buff_type[buff_index] = 0;
    for (i = 0; i < TR_STYLE111_NPC_BUFFS - 1; i++) {
        if (npc->buff_time[i] == 0 || npc->buff_type[i] == 0) {
            for (j = i + 1; j < TR_STYLE111_NPC_BUFFS; j++) {
                npc->buff_time[j - 1] = npc->buff_time[j];
                npc->buff_type[j - 1] = npc->buff_type[j];
                npc->buff_time[j] = 0;
                npc->buff_type[j] = 0;
            }
        }
    }
}

static int player_try_add_buff(tr_tick_sim_t *sim, tr_tick_player_t *pl,
                               int32_t type, int32_t time)
{
    int32_t num;
    int32_t num2;
    int32_t i;
    int32_t j;

    /* Player.AddBuff_ActuallyTryToAddTheBuff. Player.cs 3739-3767. */
    (void)sim;
    num = -1;
    while (num == -1) {
        num2 = -1;
        for (i = 0; i < TR_STYLE111_PLAYER_BUFFS; i++) {
            if (!main_debuff(pl->buff_type[i])) {
                num2 = i;
                break;
            }
        }
        if (num2 == -1)
            return 0;
        for (j = num2; j < TR_STYLE111_PLAYER_BUFFS; j++) {
            if (pl->buff_type[j] == 0) {
                num = j;
                break;
            }
        }
        if (num == -1)
            player_del_buff(pl, num2);
    }
    pl->buff_type[num] = type;
    pl->buff_time[num] = time;
    return 1;
}

static int player_add_buff(tr_tick_sim_t *sim, tr_tick_player_t *pl,
                           int32_t type, int32_t time_to_add)
{
    int32_t i;
    int32_t num;
    int row;

    /* Player.AddBuff quiet=true. Player.cs 3711-3736. */
    if (type < 0 || type >= TR_STYLE111_BUFF_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AddBuff type=%d Player.cs 3713",
                                (int)type);
    if (buff_immune(pl->buff_immune, type))
        return TR_TICK_OK;
    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AddBuff unknown type=%d Player.cs 3711",
                                (int)type);
    if (tr_buff_sets_is_fed_state(row)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AddBuff IsFedState Player.cs 3717");
    }
    num = time_to_add;
    if (tr_buff_sets_longer_expert_debuff(row)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AddBuff LongerExpertDebuff Player.cs 3831");
    }
    for (i = 0; i < TR_STYLE111_PLAYER_BUFFS; i++) {
        if (pl->buff_type[i] != type)
            continue;
        if (type == 94) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AddBuff mana sickness Player.cs 3809");
        }
        if (pl->buff_time[i] < num)
            pl->buff_time[i] = num;
        return TR_TICK_OK;
    }
    if (tr_buff_main_light_pet(row) || tr_buff_main_vanity_pet(row)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AddBuff pet replace Player.cs 3783");
    }
    if (tr_buff_main_melee_buff(row)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AddBuff melee replace Player.cs 3770");
    }
    (void)player_try_add_buff(sim, pl, type, num);
    return TR_TICK_OK;
}

static int npc_add_buff(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        int32_t type, int32_t time)
{
    int32_t i;
    int32_t num;
    int32_t num2;
    int32_t j;
    int32_t k;

    /* NPC.AddBuff quiet=false. NPC.cs 73387-73436. netMode is 0. */
    if (type < 0 || type >= TR_STYLE111_BUFF_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC.AddBuff type=%d NPC.cs 73389",
                                (int)type);
    if (buff_immune(npc->buff_immune, type))
        return TR_TICK_OK;
    if (sim->world.net_mode == 1 || sim->world.net_mode == 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC.AddBuff netMode NPC.cs 73392");
    }
    for (i = 0; i < TR_STYLE111_NPC_BUFFS; i++) {
        if (npc->buff_type[i] == type) {
            if (npc->buff_time[i] < time)
                npc->buff_time[i] = time;
            return TR_TICK_OK;
        }
    }
    num = -1;
    while (num == -1) {
        num2 = -1;
        for (j = 0; j < TR_STYLE111_NPC_BUFFS; j++) {
            if (!main_debuff(npc->buff_type[j])) {
                num2 = j;
                break;
            }
        }
        if (num2 == -1)
            return TR_TICK_OK;
        for (k = num2; k < TR_STYLE111_NPC_BUFFS; k++) {
            if (npc->buff_type[k] == 0) {
                num = k;
                break;
            }
        }
        if (num == -1)
            npc_del_buff(npc, num2);
    }
    npc->buff_type[num] = type;
    npc->buff_time[num] = time;
    return TR_TICK_OK;
}

static int style111_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                                const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;
    tr_tick_vec2_t center;

    /* Collision.CanHit(base.Center, 1, 1, nPC.position, ...).
     * Projectile.cs 29090. */
    center = entity_center(proj->position, proj->width, proj->height);
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq, center.x, center.y, 1, 1,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height);
}

static int style111_dust_burst(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               float radius, uint32_t site_xy, uint32_t site_mag,
                               uint32_t site_dust, uint32_t site_boost)
{
    float vx;
    float vy;
    float nx;
    float ny;
    float num5;
    float px;
    float py;
    float velx;
    float vely;
    int boost;
    tr_tick_vec2_t center;

    /* Projectile.cs 29045-29076. Next draws sit outside NewDust. */
    vx = (float)tr_rng_next_range(&sim->main_rand, -10, 11, site_xy);
    vy = (float)tr_rng_next_range(&sim->main_rand, -10, 11, site_xy);
    num5 = (float)tr_rng_next_range(&sim->main_rand, 3, 9, site_mag);
    vec2_normalize(vx, vy, &nx, &ny);
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site_dust);
    }
    center = entity_center(proj->position, proj->width, proj->height);
    px = center.x + nx * radius;
    py = center.y + ny * radius;
    boost = tr_rng_next_max(&sim->main_rand, 8, site_boost) == 0;
    velx = nx * (0.0f - num5);
    vely = ny * (0.0f - num5);
    if (boost) {
        velx *= 3.0f;
        vely *= 3.0f;
    }
    return dust_dummy_write(sim, px, py, velx, vely, boost);
}

int tr_projectile_ai_style_111(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t idx;
    const tr_tick_npc_t *owner_npc;
    float num;
    int32_t num2;
    int32_t my;
    tr_tick_player_t *player;
    tr_tick_vec2_t center;
    int32_t i;
    int rc;

    /* Projectile.AI_111_DryadsWard. Projectile.cs 29011-29098. */
    if (!tr_projectile_style111_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=111 type=%d Projectile.cs 26321",
                                (int)proj->type);
    }

    idx = tr_f32_to_i32(proj->ai[1]);
    if (idx < 0 || idx >= TR_TICK_CS_MAX_NPCS)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_111 ai[1] slot Projectile.cs 29013");
    owner_npc = &sim->npcs[idx];
    if (!owner_npc->active || owner_npc->type != TR_STYLE111_DRYAD
        || owner_npc->ai[0] != 14.0f) {
        return tr_projectile_kill(sim, proj);
    }

    proj->ai[0] += 1.0f;
    proj->rotation += k_pi() / 300.0f;
    proj->scale = proj->ai[0] / 100.0f;
    if (proj->scale > 1.0f)
        proj->scale = 1.0f;
    proj->alpha = tr_f32_to_i32(255.0f * (1.0f - proj->scale));
    num = 300.0f;
    if (proj->ai[0] >= 100.0f)
        num = lerp_f(300.0f, 600.0f, (proj->ai[0] - 100.0f) / 200.0f);
    if (num > 600.0f)
        num = 600.0f;
    if (proj->ai[0] >= 500.0f) {
        proj->alpha = tr_f32_to_i32(lerp_f(0.0f, 255.0f,
                                           (proj->ai[0] - 500.0f) / 100.0f));
        num = lerp_f(600.0f, 1200.0f, (proj->ai[0] - 500.0f) / 100.0f);
        proj->rotation += k_pi() / 300.0f;
    }

    num2 = 163;
    if (proj->ai[2] == 1.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_111 ai[2]==1 Projectile.cs 29039");
    }
    (void)num2;

    if (tr_rng_next_max(&sim->main_rand, 4, 29045u) == 0) {
        rc = style111_dust_burst(sim, proj, num, 29047u, 29048u, 29050u, 29053u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 2, 29062u) == 0) {
        rc = style111_dust_burst(sim, proj, 30.0f, 29063u, 29064u, 29066u, 29069u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->ai[0] >= 30.0f && sim->world.net_mode != 2) {
        my = sim->world.my_player;
        if (my < 0 || my >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_111 myPlayer Projectile.cs 29079");
        player = &sim->players[my];
        center = entity_center(proj->position, proj->width, proj->height);
        if (player->active && !player->dead
            && vec2_dist(center, entity_center(player->position, player->width,
                                               player->height)) <= num
            && player_find_buff(player, TR_STYLE111_BUFF_WARD) == -1) {
            rc = player_add_buff(sim, player, TR_STYLE111_BUFF_WARD, 120);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->ai[0] >= 30.0f && f32_mod_eq0(proj->ai[0], 10.0f)
        && sim->world.net_mode != 1) {
        center = entity_center(proj->position, proj->width, proj->height);
        for (i = 0; i < TR_TICK_CS_MAX_NPCS; i++) {
            tr_tick_npc_t *nPC;
            int idx165;
            int idx186;

            nPC = &sim->npcs[i];
            /* Projectile.cs 29087-29092. */
            if (nPC->type == TR_STYLE111_DUMMY || !nPC->active)
                continue;
            if (vec2_dist(center, entity_center(nPC->position, nPC->width,
                                                nPC->height)) > num)
                continue;
            idx165 = npc_find_buff(nPC, TR_STYLE111_BUFF_WARD);
            if (nPC->town_npc && (idx165 == -1 || nPC->buff_time[idx165] <= 20)) {
                rc = npc_add_buff(sim, nPC, TR_STYLE111_BUFF_WARD, 120);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (!nPC->friendly && nPC->life_max > 5 && !nPC->dont_take_damage) {
                idx186 = npc_find_buff(nPC, TR_STYLE111_BUFF_BANE);
                if ((idx186 == -1 || nPC->buff_time[idx186] <= 20)
                    && (nPC->dryad_bane || style111_can_hit_npc(sim, proj, nPC))) {
                    rc = npc_add_buff(sim, nPC, TR_STYLE111_BUFF_BANE, 120);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }

    if (proj->ai[0] >= 570.0f)
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}
