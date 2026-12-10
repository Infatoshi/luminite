/* Exact port of NPC.AI_084_LunaticCultist.
 * Oracle: NPC.cs 28520 call / 48587-49453 body. Census types 439, 440.
 * Classic mode (critters lane): spawn-in, the attack cycle (dash, ice mist,
 * fireballs, lightning orb, ancient lights), the ritual with its clones,
 * clone deaths and despawn; expert timings, clone cap and Ancient Doom
 * (ai[0] 8), covered by fk-cultist-expert.
 * SoundEngine.PlaySound is presentation under dedServ; Next still runs. */

#include "terraria/rotate.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"
#include "terraria/collision_query.h"

static const int32_t k_style84_types[] = {
    439, 440
};

int tr_npc_style84_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style84_types) / sizeof(k_style84_types[0]); i++) {
        if (k_style84_types[i] == type)
            return 1;
    }
    return 0;
}

static int identity_game_mode(const tr_tick_sim_t *sim)
{
    /* identity.game_mode is the oracle's Main.GameMode. */
    const tr_ck_json_t *id;
    int32_t i;
    if (!sim || !sim->ck || !sim->ck->identity.json)
        return 0;
    id = sim->ck->identity.json;
    if (id->kind != TR_CK_JSON_OBJECT)
        return 0;
    for (i = 0; i < id->count; i++)
        if (id->keys[i] && strcmp(id->keys[i], "game_mode") == 0
            && id->items[i].kind == TR_CK_JSON_I64)
            return (int)id->items[i].i64;
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673: the override, then getGoodWorld,
     * then GameModeData.IsExpertMode (expert 1 and master 2). The override
     * is a bool? the schema flattens; a set override wins. */
    int mode;
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    mode = identity_game_mode(sim);
    return mode == 1 || mode == 2;
}

static int collision_solid_tiles(tr_tick_sim_t *sim, int32_t x0, int32_t x1,
                                 int32_t y0, int32_t y1, int *out)
{
    /* Collision.SolidTiles. Collision.cs 2472-2496. */
    tr_collision_query_t cq;
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_solid_tiles(&cq, x0, x1, y0, y1, out) == TR_CQ_OK ? 0 : -1;
}

static int32_t count_npcs_type(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.CountNPCS. */
    int32_t k, n = 0;
    for (k = 0; k < 200 && k < sim->npc_count; k++)
        if (sim->npcs[k].active && sim->npcs[k].type == type)
            n++;
    return n;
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

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-78. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length: Sqrt((double)X * (double)X + (double)Y * (double)Y). */
    return (float)sqrt((double)(x * x + y * y));
}

static float vec2_distance(float x1, float y1, float x2, float y2)
{
    /* FNA Vector2.Distance. */
    return vec2_len(x1 - x2, y1 - y2);
}

static int math_sign_f(float v)
{
    /* System.Math.Sign(float). */
    if (v < 0.0f)
        return -1;
    if (v > 0.0f)
        return 1;
    return 0;
}

static void vec2_rotated_by(float x, float y, double radians,
                            float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center defaults to 0. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static int32_t attack_damage_for_projectiles(tr_tick_sim_t *sim, float normal,
                                             float expert)
{
    /* NPC.GetAttackDamage_ForProjectiles. NPC.cs 1188-1195.
     * Journey IsJourneyMode is false on classic fixtures. */
    float amount = expert_mode(sim) ? 1.0f : 0.0f;
    float v = normal + (expert - normal) * amount;
    return tr_f32_to_i32(v);
}

static int retarget_if_needed(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              float npc_cx, float npc_cy,
                              tr_tick_player_t **player_io)
{
    tr_tick_player_t *pl;
    int need;
    int rc;

    pl = *player_io;
    need = 0;
    if (npc->target < 0 || npc->target == 255)
        need = 1;
    else if (!pl || pl->dead || !pl->active)
        need = 1;
    else if (vec2_distance(entity_center_x(pl->position.x, pl->width),
                           entity_center_y(pl->position.y, pl->height),
                           npc_cx, npc_cy) > 5600.0f)
        need = 1;
    if (!need)
        return TR_TICK_OK;
    /* NPC.cs 48709-48711. */
    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    *player_io = player_at(sim, npc->target);
    npc->net_update = 1;
    return TR_TICK_OK;
}

static int style84_first_attack_dash(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                     const tr_tick_player_t *pl,
                                     float npc_cx, float npc_cy)
{
    float pl_cx;
    float pl_cy;
    float num14;
    int32_t list2[200];
    int32_t nlist;
    int32_t k;
    int32_t cap;
    int32_t num15;
    int flag5;
    float dx;
    float dy;

    /* NPC.cs 48896-48929. num13 == 0 hover dash. */
    pl_cx = entity_center_x(pl->position.x, pl->width);
    pl_cy = entity_center_y(pl->position.y, pl->height);
    dx = pl_cx - npc_cx;
    dy = (pl_cy + -100.0f) - npc_cy;
    num14 = (float)ceil((double)(vec2_len(dx, dy) / 50.0f));
    if (num14 == 0.0f)
        num14 = 1.0f;

    nlist = 0;
    list2[nlist++] = npc->who_am_i;
    cap = 200;
    if (cap > TR_TICK_SIM_NPC_CAP)
        cap = TR_TICK_SIM_NPC_CAP;
    for (k = 0; k < cap; k++) {
        tr_tick_npc_t *other = npc_at(sim, k);
        if (!other || !other->active || other->type != 440)
            continue;
        if (other->ai[3] == (float)npc->who_am_i) {
            if (nlist >= 200)
                break;
            list2[nlist++] = k;
        }
    }

    flag5 = (nlist % 2 == 0) ? 1 : 0;
    num15 = 0;
    for (k = 0; k < nlist; k++) {
        tr_tick_npc_t *n2;
        float c2x;
        float c2y;
        float num16;
        float rx;
        float ry;
        float vx;
        float vy;
        float vx2;
        float vy2;

        n2 = npc_at(sim, list2[k]);
        if (!n2)
            continue;
        c2x = entity_center_x(n2->position.x, n2->width);
        c2y = entity_center_y(n2->position.y, n2->height);
        num16 = (float)((num15 + flag5 + 1) / 2)
            * ((float)3.14159265358979323846 * 2.0f) * 0.4f / (float)nlist;
        if (num15 % 2 == 1)
            num16 *= -1.0f;
        if (nlist == 1)
            num16 = 0.0f;
        vec2_rotated_by(0.0f, -1.0f, (double)num16, &rx, &ry);
        rx *= 300.0f;
        ry *= 200.0f;
        vx = (pl_cx + rx) - c2x;
        vy = (pl_cy + ry) - c2y;
        n2->ai[0] = 1.0f;
        n2->ai[1] = num14 * 2.0f;
        /* FNA Vector2 / float multiplies by 1 / divider. */
        vx2 = vx * (1.0f / num14);
        vy2 = vy * (1.0f / num14);
        n2->velocity.x = vx2;
        n2->velocity.y = vy2;
        if (npc->who_am_i >= n2->who_am_i) {
            n2->position.x -= n2->velocity.x;
            n2->position.y -= n2->velocity.y;
        }
        n2->net_update = 1;
        num15++;
    }
    return TR_TICK_OK;
}

static int fail84(tr_tick_sim_t *sim, int32_t line, const char *what)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_084 %s NPC.cs %d", what, (int)line);
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize: multiply by 1 / length. */
    float val = 1.0f / (float)sqrt((double)(x * x + y * y));
    *ox = x * val;
    *oy = y * val;
}

static int has_nans(float x, float y)
{
    return x != x || y != y;
}

/* Utils.RotatedByRandom: RotatedBy(NextDouble * max - NextDouble * max).
 * Utils.cs 988. */
static void rotated_by_random(tr_tick_sim_t *sim, float x, float y, double max, uint32_t site,
                              float *ox, float *oy)
{
    /* Utils.RotatedByRandom. Utils.cs 988 (include/terraria/rotate.h). */
    tr_tick_vec2_t r = tr_rotated_by_random(sim, x, y, max, site);

    *ox = r.x;
    *oy = r.y;
}

/* Kill a clone or the boss in place: life = 0; HitEffect(); active = false. */
static int kill_in_place(tr_tick_sim_t *sim, tr_tick_npc_t *n)
{
    int rc;
    n->life = 0;
    rc = tr_npc_combat_hit_effect(sim, n);
    if (rc != TR_TICK_OK)
        return rc;
    n->active = 0;
    return TR_TICK_OK;
}

static int new_proj84(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float x, float y, float vx,
                      float vy, int32_t type, int32_t dmg, float ai0, float ai1, int32_t *out)
{
    int32_t slot = -1;
    int rc = tr_projectile_new(sim, x, y, vx, vy, type, dmg, 0.0f, sim->world.my_player, ai0,
                               ai1, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (out)
        *out = slot;
    return tr_npc_projectile_from_npc(sim, npc, slot);
}

/* Each live clone (type 440 with ai[3] == whoAmI) faces the player and
 * fires `count` shadow fireballs (468). NPC.cs 48986-49004 and siblings. */
static int clones_fire(tr_tick_sim_t *sim, tr_tick_npc_t *npc, const tr_tick_player_t *pl,
                       int count, double spread, uint32_t site)
{
    int32_t k;
    float pcx = entity_center_x(pl->position.x, pl->width);
    float pcy = entity_center_y(pl->position.y, pl->height);
    for (k = 0; k < 200 && k < sim->npc_count; k++) {
        tr_tick_npc_t *c = &sim->npcs[k];
        float cx, cy, vx, vy, sx, sy;
        int32_t s, m;
        if (!c->active || c->type != 440 || c->ai[3] != (float)npc->who_am_i)
            continue;
        cx = entity_center_x(c->position.x, c->width);
        cy = entity_center_y(c->position.y, c->height);
        s = math_sign_f(pcx - cx);
        if (s != 0) {
            c->direction = s;
            c->sprite_direction = s;
        }
        vec2_normalize(pcx - cx + pl->velocity.x * 20.0f, pcy - cy + pl->velocity.y * 20.0f,
                       &vx, &vy);
        if (has_nans(vx, vy)) {
            vx = (float)npc->direction;
            vy = 0.0f;
        }
        for (m = 0; m < count; m++) {
            float mag = 6.0f + (float)tr_rng_next_double(&sim->main_rand, site) * 4.0f;
            int rc;
            rotated_by_random(sim, vx * mag, vy * mag, spread, site, &sx, &sy);
            rc = new_proj84(sim, npc, cx + (float)(npc->direction * 30), cy + 12.0f, sx, sy, 468,
                            18, 0.0f, 0.0f, NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

/* The boss's aim at the player's lead, or (direction, 0). */
static void boss_aim(const tr_tick_npc_t *npc, const tr_tick_player_t *pl, float cx, float cy,
                     float *vx, float *vy)
{
    vec2_normalize(entity_center_x(pl->position.x, pl->width) - cx + pl->velocity.x * 20.0f,
                   entity_center_y(pl->position.y, pl->height) - cy + pl->velocity.y * 20.0f,
                   vx, vy);
    if (has_nans(*vx, *vy)) {
        *vx = (float)npc->direction;
        *vy = 0.0f;
    }
}

/* localAI[2] and facing from a vector toward the ritual. NPC.cs 49214-49226. */
static void face_ritual(tr_tick_npc_t *npc, float dx, float dy)
{
    float nx, ny;
    int32_t s;
    if (dx == 0.0f && dy == 0.0f) {
        dx = -0.0f;
        dy = -1.0f;
    }
    vec2_normalize(dx, dy, &nx, &ny);
    if (fabsf(ny) < 0.77f)
        npc->local_ai[2] = 11.0f;
    else if (ny < 0.0f)
        npc->local_ai[2] = 12.0f;
    else
        npc->local_ai[2] = 10.0f;
    s = math_sign_f(nx);
    if (s != 0) {
        npc->direction = s;
        npc->sprite_direction = s;
    }
}

static int ritual_center(tr_tick_sim_t *sim, int32_t pi, float *x, float *y)
{
    tr_tick_projectile_t *p;
    if (pi < 0 || pi >= TR_TICK_SIM_PROJECTILE_CAP)
        return fail84(sim, 49209, "ritual projectile index");
    p = &sim->projectiles[pi];
    *x = p->position.x + (float)(p->width / 2);
    *y = p->position.y + (float)(p->height / 2);
    return TR_TICK_OK;
}

int tr_npc_ai_style_084(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 120, num2 = 18, num3 = 3, num4 = 80, num5 = 20, num6 = 2;
    const int32_t num7 = 20, num8 = 3;
    int expert;
    int32_t dmg1, dmg2, dmg3;
    int flag, flag2, flag3 = 0, flag4 = 0, rc;
    float cx, cy, num11;
    tr_tick_player_t *pl;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_084 has no sim");
    if (!tr_npc_style84_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=84 NPC.cs 48587",
                                (int)npc->type);
    if (sim->world.net_mode == 1)
        return fail84(sim, 48587, "client");
    /* NPC.cs 48589-48590: the sound's Next(88, 92) argument still draws. */
    if (npc->ai[0] != -1.0f && tr_rng_next_max(&sim->main_rand, 1000, 48589u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 88, 92, 48590u);
    /* NPC.cs 48592-48631: expert and getGoodWorld timings (critters lane). */
    expert = expert_mode(sim);
    if (expert)
        num = 90;
    if (sim->world.get_good_world)
        num -= 30;
    if (expert) {
        num2 = 12;
        num3 = 4;
    }
    if (sim->world.get_good_world) {
        num2 = 10;
        num3 = 5;
    }
    if (expert)
        num4 = 40;
    if (sim->world.get_good_world)
        num4 -= 20;
    if (expert) {
        num5 = 30;
        num6 = 2;
    }
    flag = npc->life <= npc->life_max / 2;
    dmg1 = attack_damage_for_projectiles(sim, 35.0f, 25.0f);
    dmg2 = attack_damage_for_projectiles(sim, 30.0f, 20.0f);
    dmg3 = attack_damage_for_projectiles(sim, 45.0f, 30.0f);
    flag2 = npc->type == 439;
    if (flag)
        npc->defense = (int32_t)((float)npc->def_defense * 0.65f);

    if (!flag2) {
        /* Clone. NPC.cs 48636-48663. */
        int32_t pi = (int32_t)npc->ai[3];
        tr_tick_npc_t *par = npc->ai[3] < 0.0f ? NULL : npc_at(sim, pi);
        if (!par || !par->active || par->type != 439)
            return kill_in_place(sim, npc);
        npc->ai[0] = par->ai[0];
        npc->ai[1] = par->ai[1];
        if (npc->ai[0] == 5.0f) {
            if (npc->just_hit) {
                rc = kill_in_place(sim, npc);
                if (rc != TR_TICK_OK)
                    return rc;
                par->ai[0] = 6.0f;
                par->ai[1] = 0.0f;
                par->net_update = 1;
            }
        } else {
            flag3 = 1;
            flag4 = 1;
        }
    } else if (npc->ai[0] == 5.0f && npc->ai[1] >= 120.0f && npc->ai[1] < 420.0f
               && npc->just_hit) {
        /* Hit the real cultist during the ritual. NPC.cs 48664-48699. */
        int32_t k, num9 = expert_mode(sim) ? 3 : 10; /* NPC.cs 48679-48681. */
        npc->ai[0] = 0.0f;
        npc->ai[1] = 0.0f;
        npc->ai[3] += 1.0f;
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->net_update = 1;
        for (k = 0; k < 200 && k < sim->npc_count; k++) {
            tr_tick_npc_t *c = &sim->npcs[k];
            if (!c->active || c->type != 440 || c->ai[3] != (float)npc->who_am_i)
                continue;
            if (num9 > 0) {
                num9--;
                rc = kill_in_place(sim, c);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        {
            int32_t pi = (int32_t)npc->ai[2];
            if (pi < 0 || pi >= TR_TICK_SIM_PROJECTILE_CAP)
                return fail84(sim, 48697, "ritual projectile index");
            sim->projectiles[pi].ai[1] = -1.0f;
            sim->projectiles[pi].net_update = 1;
        }
    }

    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    pl = player_at(sim, npc->target);
    rc = retarget_if_needed(sim, npc, cx, cy, &pl);
    if (rc != TR_TICK_OK)
        return rc;
    if (!pl)
        return fail84(sim, 48710, "target");
    if (pl->dead || !pl->active
        || vec2_distance(entity_center_x(pl->position.x, pl->width),
                         entity_center_y(pl->position.y, pl->height), cx, cy) > 5600.0f) {
        /* Despawn with the clones. NPC.cs 48713-48729. */
        int32_t k;
        rc = kill_in_place(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        for (k = 0; k < 200 && k < sim->npc_count; k++) {
            tr_tick_npc_t *c = &sim->npcs[k];
            if (c->active && c->type == 440 && c->ai[3] == (float)npc->who_am_i) {
                rc = kill_in_place(sim, c);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    num11 = npc->ai[3];
    if (npc->local_ai[0] == 0.0f) {
        npc->local_ai[0] = 1.0f;
        npc->alpha = 255;
        npc->rotation = 0.0f;
        npc->ai[0] = -1.0f;
        npc->net_update = 1;
    }
    if (npc->ai[0] == -1.0f) {
        /* Spawn-in. NPC.cs 48742-48772. */
        npc->alpha -= 5;
        if (npc->alpha < 0)
            npc->alpha = 0;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 420.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        } else if (npc->ai[1] > 360.0f) {
            npc->velocity.x *= 0.95f;
            npc->velocity.y *= 0.95f;
            npc->local_ai[2] = 13.0f;
        } else if (npc->ai[1] > 300.0f) {
            npc->velocity.x = -0.0f;
            npc->velocity.y = -1.0f;
            npc->local_ai[2] = 10.0f;
        } else if (npc->ai[1] > 120.0f) {
            npc->local_ai[2] = 1.0f;
        } else {
            npc->local_ai[2] = 0.0f;
        }
        flag3 = 1;
        flag4 = 1;
    }

    if (npc->ai[0] == 0.0f) {
        /* Choose the next attack. NPC.cs 48774-48961. */
        int32_t num12;
        if (npc->ai[1] == 0.0f) {
            rc = tr_npc_target_closest(sim, npc, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->local_ai[2] = 10.0f;
        num12 = math_sign_f(entity_center_x(pl->position.x, pl->width) - cx);
        if (num12 != 0) {
            npc->direction = num12;
            npc->sprite_direction = num12;
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 40.0f && flag2) {
            int32_t num13 = 0, a3 = (int32_t)npc->ai[3];
            if (flag) {
                static const int8_t t1[13] = { 0, 1, 0, 5, 0, 3, 0, 5, 0, 2, 0, 3, 0 };
                if (a3 >= 0 && a3 <= 12) {
                    num13 = t1[a3];
                } else if (a3 == 13) {
                    num13 = 4;
                    npc->ai[3] = -1.0f;
                } else {
                    npc->ai[3] = -1.0f;
                }
            } else {
                static const int8_t t0[11] = { 0, 1, 0, 2, 0, 3, 0, 1, 0, 2, 0 };
                if (a3 >= 0 && a3 <= 10) {
                    num13 = t0[a3];
                } else if (a3 == 11) {
                    num13 = 4;
                    npc->ai[3] = -1.0f;
                } else {
                    npc->ai[3] = -1.0f;
                }
            }
            {
                /* Ancient Doom roll. NPC.cs 48885-48893. */
                int32_t max_value = 6;
                if (npc->life < npc->life_max / 3)
                    max_value = 4;
                if (npc->life < npc->life_max / 4)
                    max_value = 3;
                if (expert && flag && tr_rng_next_max(&sim->main_rand, max_value, 48892u) == 0
                    && num13 != 0 && num13 != 4 && num13 != 5 && count_npcs_type(sim, 523) < 10)
                    num13 = 6;
            }
            if (num13 == 0) {
                rc = style84_first_attack_dash(sim, npc, pl, cx, cy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            switch (num13) {
            case 1: npc->ai[0] = 3.0f; npc->ai[1] = 0.0f; break;
            case 2: npc->ai[0] = 2.0f; npc->ai[1] = 0.0f; break;
            case 3: npc->ai[0] = 4.0f; npc->ai[1] = 0.0f; break;
            case 4: npc->ai[0] = 5.0f; npc->ai[1] = 0.0f; break;
            case 5: npc->ai[0] = 7.0f; npc->ai[1] = 0.0f; break;
            case 6: npc->ai[0] = 8.0f; npc->ai[1] = 0.0f; break;
            default: break;
            }
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 1.0f) {
        /* Dash flight. NPC.cs 48963-48977. */
        flag3 = 1;
        npc->local_ai[2] = 10.0f;
        if (fmodf((float)(int32_t)npc->ai[1], 2.0f) != 0.0f && npc->ai[1] != 1.0f) {
            npc->position.x -= npc->velocity.x;
            npc->position.y -= npc->velocity.y;
        }
        npc->ai[1] -= 1.0f;
        if (npc->ai[1] <= 0.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[3] += 1.0f;
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 2.0f) {
        /* Ice mist. NPC.cs 48978-49035. */
        npc->local_ai[2] = 11.0f;
        if (npc->ai[1] >= 4.0f && flag2 && (int32_t)(npc->ai[1] - 4.0f) % num == 0) {
            float vx, vy;
            rc = clones_fire(sim, npc, pl, 1, 0.5235987901687622, 48997u);
            if (rc != TR_TICK_OK)
                return rc;
            boss_aim(npc, pl, cx, cy, &vx, &vy);
            rc = new_proj84(sim, npc, entity_center_x(npc->position.x, npc->width)
                                + (float)(npc->direction * 30),
                            entity_center_y(npc->position.y, npc->height) + 12.0f, vx * 4.0f,
                            vy * 4.0f, 464, dmg1, 0.0f, 1.0f, NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= (float)(4 + num)) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[3] += 1.0f;
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 3.0f || npc->ai[0] == 7.0f) {
        /* Fireballs (3) and ancient lights (7). NPC.cs 49036-49100 and
         * NPC.cs 49319-49385. */
        int is7 = npc->ai[0] == 7.0f;
        int32_t per = is7 ? num5 : num2, reps = is7 ? num6 : num3;
        npc->local_ai[2] = 11.0f;
        if (npc->ai[1] >= 4.0f && flag2 && (int32_t)(npc->ai[1] - 4.0f) % per == 0) {
            int32_t s;
            float vx, vy, ox, oy;
            if ((int32_t)(npc->ai[1] - 4.0f) / per == 2) {
                rc = is7 ? clones_fire(sim, npc, pl, 5, 1.2566370964050293, 49343u)
                         : clones_fire(sim, npc, pl, 1, 0.5235987901687622, 49065u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            s = math_sign_f(entity_center_x(pl->position.x, pl->width) - cx);
            if (s != 0) {
                npc->direction = s;
                npc->sprite_direction = s;
            }
            boss_aim(npc, pl, cx, cy, &vx, &vy);
            ox = entity_center_x(npc->position.x, npc->width) + (float)(npc->direction * 30);
            oy = entity_center_y(npc->position.y, npc->height) + 12.0f;
            if (!is7) {
                float mag = 6.0f + (float)tr_rng_next_double(&sim->main_rand, 49090u) * 4.0f, sx, sy;
                rotated_by_random(sim, vx * mag, vy * mag, 0.5235987901687622, 49091u, &sx, &sy);
                rc = new_proj84(sim, npc, ox, oy, sx, sy, 467, dmg2, 0.0f, 0.0f, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                const float num46 = 8.0f, num47 = 6.2831855f / 25.0f;
                int32_t m;
                for (m = 0; (float)m < 5.0f; m++) {
                    float sx, sy, aiv;
                    int32_t slot = -1;
                    vec2_rotated_by(vx * num46, vy * num46,
                                    (double)(num47 * (float)m - (6.2831855f / 5.0f - num47) / 2.0f),
                                    &sx, &sy);
                    aiv = ((float)tr_rng_next_double(&sim->main_rand, 49372u) - 0.5f) * 0.3f
                        * 6.2831855f / 60.0f;
                    rc = tr_npc_new(sim, (int32_t)ox, (int32_t)oy + 7, 522, 0, 0.0f, aiv, sx, sy,
                                    255, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    if (slot < 0 || slot >= 200)
                        return fail84(sim, 49373, "NewNPC 522 slot");
                    sim->npcs[slot].velocity.x = sx;
                    sim->npcs[slot].velocity.y = sy;
                    sim->npcs[slot].net_update = 1;
                }
            }
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= (float)(4 + per * reps)) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[3] += 1.0f;
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 4.0f) {
        /* Lightning orb. NPC.cs 49101-49147. */
        npc->local_ai[2] = flag2 ? 12.0f : 11.0f;
        if (npc->ai[1] == 20.0f && flag2) {
            rc = clones_fire(sim, npc, pl, 1, 0.5235987901687622, 49125u);
            if (rc != TR_TICK_OK)
                return rc;
            if ((int32_t)(npc->ai[1] - 20.0f) % num4 == 0) {
                rc = new_proj84(sim, npc, entity_center_x(npc->position.x, npc->width),
                                entity_center_y(npc->position.y, npc->height) - 100.0f, 0.0f,
                                0.0f, 465, dmg3, 0.0f, 0.0f, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= (float)(20 + num4)) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[3] += 1.0f;
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 5.0f) {
        /* Ritual. NPC.cs 49148-49306. */
        npc->local_ai[2] = 10.0f;
        if (npc->ai[1] >= 0.0f && npc->ai[1] < 30.0f) {
            flag3 = 1;
            flag4 = 1;
            npc->alpha = (int32_t)((npc->ai[1] - 0.0f) / 30.0f * 255.0f);
        } else if (npc->ai[1] >= 30.0f && npc->ai[1] < 90.0f) {
            if (npc->ai[1] == 30.0f && flag2) {
                const float spx = 180.0f, spy = 0.0f;
                int32_t list6[200], n6 = 0, k, num28, num29, num31 = 0, num33, rslot = -1;
                float arr[16];
                npc->local_ai[1] += 1.0f;
                for (k = 0; k < 200 && k < sim->npc_count; k++) {
                    tr_tick_npc_t *c = &sim->npcs[k];
                    if (c->active && c->type == 440 && c->ai[3] == (float)npc->who_am_i)
                        list6[n6++] = k;
                }
                num28 = 6 - n6;
                if (num28 > 2)
                    num28 = 2;
                num29 = n6 + num28 + 1;
                if (num29 < 1 || num29 > 16)
                    return fail84(sim, 49172, "ritual circle size");
                for (k = 0; k < num29; k++) {
                    float rx, ry;
                    vec2_rotated_by(spx, spy,
                                    (double)((float)k * 6.2831855f / (float)num29 - 1.5707964f),
                                    &rx, &ry);
                    arr[k] = vec2_distance(entity_center_x(npc->position.x, npc->width) + rx,
                                           entity_center_y(npc->position.y, npc->height) + ry,
                                           entity_center_x(pl->position.x, pl->width),
                                           entity_center_y(pl->position.y, pl->height));
                }
                for (k = 1; k < num29; k++)
                    if (arr[num31] > arr[k])
                        num31 = k;
                num31 = (num31 >= num29 / 2) ? (num31 - num29 / 2) : (num31 + num29 / 2);
                num33 = num28;
                for (k = 0; k < num29; k++) {
                    float rx, ry, c6x, c6y;
                    if (num31 == k)
                        continue;
                    vec2_rotated_by(spx, spy,
                                    (double)((float)k * 6.2831855f / (float)num29 - 1.5707964f),
                                    &rx, &ry);
                    c6x = entity_center_x(npc->position.x, npc->width) + rx;
                    c6y = entity_center_y(npc->position.y, npc->height) + ry;
                    if (num33-- > 0) {
                        int32_t slot = -1;
                        rc = tr_npc_new(sim, (int32_t)c6x, (int32_t)c6y + npc->height / 2, 440,
                                        npc->who_am_i, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                        if (rc != TR_TICK_OK)
                            return rc;
                        if (slot >= 0 && slot < 200) {
                            sim->npcs[slot].ai[3] = (float)npc->who_am_i;
                            sim->npcs[slot].net_update = 1;
                            sim->npcs[slot].local_ai[1] = npc->local_ai[1];
                        }
                    } else {
                        int32_t idx = -num33 - 1;
                        tr_tick_npc_t *c;
                        if (idx < 0 || idx >= n6)
                            return fail84(sim, 49199, "ritual clone index");
                        c = &sim->npcs[list6[idx]];
                        c->position.x = c6x - (float)(c->width / 2);
                        c->position.y = c6y - (float)(c->height / 2);
                    }
                }
                rc = new_proj84(sim, npc, entity_center_x(npc->position.x, npc->width),
                                entity_center_y(npc->position.y, npc->height), 0.0f, 0.0f, 490, 0,
                                0.0f, (float)npc->who_am_i, &rslot);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->ai[2] = (float)rslot;
                {
                    float rx, ry;
                    vec2_rotated_by(spx, spy,
                                    (double)((float)num31 * 6.2831855f / (float)num29 - 1.5707964f),
                                    &rx, &ry);
                    npc->position.x += rx;
                    npc->position.y += ry;
                }
                npc->net_update = 1;
            }
            flag3 = 1;
            flag4 = 1;
            npc->alpha = 255;
        } else if (npc->ai[1] >= 90.0f && npc->ai[1] < 120.0f) {
            flag3 = 1;
            flag4 = 1;
            npc->alpha = 255 - (int32_t)((npc->ai[1] - 90.0f) / 30.0f * 255.0f);
        } else if (npc->ai[1] >= 120.0f && npc->ai[1] < 420.0f) {
            flag4 = 1;
            npc->alpha = 0;
        }
        if (npc->ai[1] >= 30.0f && npc->ai[1] < 420.0f && !(npc->ai[1] >= 90.0f && npc->ai[1] < 120.0f)) {
            /* Face the ritual. NPC.cs 49206-49236 and 49244-49274. */
            float rx = 0.0f, ry = 0.0f;
            int32_t pi;
            if (flag2) {
                pi = (int32_t)npc->ai[2];
            } else {
                tr_tick_npc_t *par = npc_at(sim, (int32_t)npc->ai[3]);
                if (!par)
                    return fail84(sim, 49224, "ritual parent");
                pi = (int32_t)par->ai[2];
            }
            rc = ritual_center(sim, pi, &rx, &ry);
            if (rc != TR_TICK_OK)
                return rc;
            face_ritual(npc, rx - entity_center_x(npc->position.x, npc->width),
                        ry - entity_center_y(npc->position.y, npc->height));
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 420.0f) {
            flag4 = 1;
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[3] += 1.0f;
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 6.0f) {
        /* NPC.cs 49308-49317. */
        npc->local_ai[2] = 13.0f;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 120.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[3] += 1.0f;
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 8.0f) {
        /* Ancient Doom. NPC.cs 49387-49445 (critters lane). */
        npc->local_ai[2] = 13.0f;
        if (npc->ai[1] >= 4.0f && flag2 && (int32_t)(npc->ai[1] - 4.0f) % num7 == 0) {
            int32_t num51 = 1, k, num52;
            for (k = 0; k < 200 && k < sim->npc_count; k++)
                if (sim->npcs[k].active && sim->npcs[k].type == 440
                    && sim->npcs[k].ai[3] == (float)npc->who_am_i)
                    num51++;
            if (num51 > 3)
                num51 = 3;
            num52 = math_sign_f(entity_center_x(pl->position.x, pl->width) - cx);
            if (num52 != 0) {
                npc->direction = num52;
                npc->sprite_direction = num52;
            }
            if (sim->world.net_mode != 1) {
                int32_t num53;
                for (num53 = 0; num53 < num51; num53++) {
                    tr_tick_player_t *tp = player_at(sim, npc->target);
                    int32_t px, py, p2x, p2y, num58 = 0;
                    float dx, dy;
                    int flag6 = 0;
                    if (!tp)
                        return fail84(sim, 49405, "target");
                    px = tr_f32_to_i32(cx / 16.0f);
                    py = tr_f32_to_i32(cy / 16.0f);
                    p2x = tr_f32_to_i32(entity_center_x(tp->position.x, tp->width) / 16.0f);
                    p2y = tr_f32_to_i32(entity_center_y(tp->position.y, tp->height) / 16.0f);
                    dx = entity_center_x(tp->position.x, tp->width) - cx;
                    dy = entity_center_y(tp->position.y, tp->height) - cy;
                    if ((float)sqrt((double)(dx * dx + dy * dy)) > 2000.0f)
                        flag6 = 1;
                    while (!flag6 && num58 < 100) {
                        int32_t num59, num60;
                        num58++;
                        num59 = tr_rng_next_range(&sim->main_rand, p2x - 20, p2x + 20 + 1, 49416u);
                        num60 = tr_rng_next_range(&sim->main_rand, p2y - 20, p2y + 20 + 1, 49417u);
                        if ((num60 < p2y - 7 || num60 > p2y + 7 || num59 < p2x - 7 || num59 > p2x + 7)
                            && (num60 < py - 3 || num60 > py + 3 || num59 < px - 3 || num59 > px + 3)) {
                            int solid = 0, slot = -1;
                            const tr_world_t *w = &sim->ck->world;
                            uint32_t b;
                            if (num59 < 0 || num60 < 0 || num59 >= w->width || num60 >= w->height)
                                return fail84(sim, 49418, "Main.tile index");
                            b = w->state[tr_tile_id(w, num59, num60)].bits;
                            if ((b & TR_STATE_ACTIVE) && !(b & TR_STATE_ACTUATED))
                                continue;
                            if (collision_solid_tiles(sim, num59 - 2, num59 + 2, num60 - 2, num60 + 2,
                                                      &solid) < 0)
                                return fail84(sim, 49421, "SolidTiles");
                            if (solid)
                                continue;
                            rc = tr_npc_new(sim, num59 * 16 + 8, num60 * 16 + 8, 523, 0,
                                            (float)npc->who_am_i, 0.0f, 0.0f, 0.0f, 255, &slot);
                            if (rc != TR_TICK_OK)
                                return rc;
                            flag6 = 1;
                            break;
                        }
                    }
                }
            }
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= (float)(4 + num7 * num8)) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[3] += 1.0f;
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            npc->net_update = 1;
        }
    }

    if (!flag2)
        npc->ai[3] = num11;
    npc->dont_take_damage = flag3 ? 1 : 0;
    npc->chaseable = flag4 ? 0 : 1;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style84(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num43;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame types 439/440. NPC.cs 54733-54798. */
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
    if (type != 439 && type != 440) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-84 type NPC.cs 54733");
    }
    num43 = tr_f32_to_i32(npc->local_ai[2]);
    if (npc->is_a_bestiary_icon_dummy) {
        if (npc->frame_counter > 5.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
        if (npc->frame.y < num * 4 || npc->frame.y > num * 6)
            npc->frame.y = num * 4;
    } else {
        switch (num43) {
        case 0:
            if (npc->frame_counter >= 15.0) {
                npc->frame_counter = 0.0;
                npc->frame.y = 0;
            } else if (npc->frame.y != 0) {
                npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 4) * num;
            }
            break;
        case 10:
            if (npc->frame_counter >= 15.0)
                npc->frame_counter = 0.0;
            npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 4) * num;
            break;
        case 1:
            if (npc->frame_counter >= 15.0) {
                npc->frame_counter = 0.0;
                npc->frame.y = num;
            } else if (npc->frame.y != num) {
                npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 10) * num;
            }
            break;
        case 11:
            if (npc->frame_counter >= 15.0)
                npc->frame_counter = 0.0;
            npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 10) * num;
            break;
        case 2:
            if (npc->frame_counter >= 15.0) {
                npc->frame_counter = 0.0;
                npc->frame.y = num * 2;
            } else if (npc->frame.y != num * 2) {
                npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 7) * num;
            }
            break;
        case 12:
            if (npc->frame_counter >= 15.0)
                npc->frame_counter = 0.0;
            npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 7) * num;
            break;
        case 13:
            if (npc->frame_counter >= 15.0)
                npc->frame_counter = 0.0;
            npc->frame.y = (tr_f64_to_i32(npc->frame_counter) / 5 + 13) * num;
            break;
        default:
            break;
        }
    }
    npc->frame_counter += 1.0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
