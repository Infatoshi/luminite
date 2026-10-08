/* Exact port of the inline aiStyle 77 body (Moon Lord core).
 * Oracle: NPC.cs 26674-27028. Census type 398. Unknown types fail closed.
 * Fixtures reach the localAI[3] intro, the ai[1]==60 NewNPC of types 397/396,
 * and the ai[0]==0 hover. Enrage, death, despawn, and HitEffect stay
 * fail-closed. SoundEngine.PlaySound is culled under Main.dedServ after
 * argument evaluation. MoonlordDeathDrama.RequestLight writes captured
 * _lightSources and requestedLight. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style77_types[] = {
    398
};

int tr_npc_style77_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style77_types) / sizeof(k_style77_types[0]); i++) {
        if (k_style77_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_077 NPC.cs %d", (int)line);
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
    /* Entity.Center.X. Entity.cs 77. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float *x, float *y)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. */
    float val = 1.0f / vec2_len(*x, *y);
    *x *= val;
    *y *= val;
}

static void simple_fly_movement(tr_tick_npc_t *npc, float dx, float dy,
                                float move_speed)
{
    /* NPC.SimpleFlyMovement. NPC.cs 58701-58724. */
    if (npc->velocity.x < dx) {
        npc->velocity.x += move_speed;
        if (npc->velocity.x < 0.0f && dx > 0.0f)
            npc->velocity.x += move_speed;
    } else if (npc->velocity.x > dx) {
        npc->velocity.x -= move_speed;
        if (npc->velocity.x > 0.0f && dx < 0.0f)
            npc->velocity.x -= move_speed;
    }
    if (npc->velocity.y < dy) {
        npc->velocity.y += move_speed;
        if (npc->velocity.y < 0.0f && dy > 0.0f)
            npc->velocity.y += move_speed;
    } else if (npc->velocity.y > dy) {
        npc->velocity.y -= move_speed;
        if (npc->velocity.y > 0.0f && dy < 0.0f)
            npc->velocity.y -= move_speed;
    }
}

static void vec2_lerp(float *x, float *y, float x2, float y2, float amount)
{
    /* FNA Vector2.Lerp. Vector2.cs 274-277. */
    *x = *x + (x2 - *x) * amount;
    *y = *y + (y2 - *y) * amount;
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

static int request_light(tr_tick_sim_t *sim, float light, float spot_x, float spot_y)
{
    /* MoonlordDeathDrama.RequestLight. MoonlordDeathDrama.cs 211-218. */
    /* _lightSources is only cleared by the client's MoonlordDeathDrama.Update
     * (Main.cs 14750), so on a server it grows by one per call (critters lane). */
    enum { CAP = 8192 };
    static tr_ck_value_t extra[CAP];
    tr_ck_value_t *list;
    int32_t n;

    list = ck_named(&sim->ck->bin_section[0],
                    "Terraria.GameContent.Events.MoonlordDeathDrama._lightSources");
    if (!list)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "missing MoonlordDeathDrama._lightSources NPC.cs 26712");
    if (list->kind == TR_CK_KIND_NULL) {
        list->kind = TR_CK_KIND_LIST;
        list->n = 0;
        list->u.seq.items = NULL;
        list->u.seq.type_name = NULL;
        list->u.seq.type_len = 0;
        list->u.seq.rank = 0;
        list->u.seq.lengths = NULL;
    }
    if (list->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "MoonlordDeathDrama._lightSources kind NPC.cs 26712");
    n = (int32_t)list->n;
    if (n + 1 > CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RequestLight list past %d NPC.cs 26712", CAP);
    if (n > 0 && list->u.seq.items != extra)
        memmove(extra, list->u.seq.items, (size_t)n * sizeof(extra[0]));
    memset(&extra[n], 0, sizeof(extra[0]));
    extra[n].kind = TR_CK_KIND_VEC2;
    extra[n].u.vec2.x = spot_x;
    extra[n].u.vec2.y = spot_y;
    list->n = n + 1;
    list->u.seq.items = extra;
    sim->world.moonlord_death_drama_light_sources = n + 1;
    if (light > 1.0f)
        light = 1.0f;
    if (sim->world.moonlord_death_drama_requested_light < light)
        sim->world.moonlord_death_drama_requested_light = light;
    return TR_TICK_OK;
}

static int spawn_head_and_hands(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 26717-26739. */
    int32_t array5[3];
    int32_t num1195 = 0;
    int32_t num1196;
    int32_t cx;
    int32_t cy;
    int32_t slot;
    int rc;
    tr_tick_npc_t *child;

    (void)tr_rng_next_max(&sim->main_rand, 3, 26718u);
    npc->ai[2] = 0.0f;
    npc->net_update = 1;
    cx = tr_f32_to_i32(entity_center_x(npc->position.x, npc->width));
    cy = tr_f32_to_i32(entity_center_y(npc->position.y, npc->height));
    for (num1196 = 0; num1196 < 2; num1196++) {
        rc = tr_npc_new(sim, cx + num1196 * 800 - 400, cy - 100, 397, npc->who_am_i,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= 200)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_077 hand NewNPC slot %d NPC.cs 26724", slot);
        child = npc_at(sim, slot);
        if (!child)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_077 hand NewNPC slot %d NPC.cs 26724", slot);
        child->ai[2] = (float)num1196;
        child->net_update = 1;
        array5[num1195++] = slot;
    }
    rc = tr_npc_new(sim, cx, cy - 400, 396, npc->who_am_i,
                    0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= 200)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_077 head NewNPC slot %d NPC.cs 26730", slot);
    child = npc_at(sim, slot);
    if (!child)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_077 head NewNPC slot %d NPC.cs 26730", slot);
    child->net_update = 1;
    array5[num1195++] = slot;
    for (num1196 = 0; num1196 < 3; num1196++) {
        child = npc_at(sim, array5[num1196]);
        if (!child)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_077 part slot %d NPC.cs 26734", array5[num1196]);
        child->ai[3] = (float)npc->who_am_i;
    }
    for (num1196 = 0; num1196 < 3; num1196++)
        npc->local_ai[num1196] = (float)array5[num1196];
    return TR_TICK_OK;
}

static int hover_toward_player(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t line)
{
    tr_tick_player_t *pl;
    float vx;
    float vy;
    float old_x;
    float old_y;
    int rc;

    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_077 missing target NPC.cs %d", (int)line);
    vx = entity_center_x(pl->position.x, pl->width)
        - entity_center_x(npc->position.x, npc->width);
    vy = entity_center_y(pl->position.y, pl->height)
        - entity_center_y(npc->position.y, npc->height) + 130.0f;
    if (vec2_len(vx, vy) > 20.0f) {
        vx -= npc->velocity.x;
        vy -= npc->velocity.y;
        vec2_normalize(&vx, &vy);
        vx *= 8.0f;
        vy *= 8.0f;
        old_x = npc->velocity.x;
        old_y = npc->velocity.y;
        simple_fly_movement(npc, vx, vy, 0.5f);
        vec2_lerp(&npc->velocity.x, &npc->velocity.y, old_x, old_y, 0.5f);
    }
    return TR_TICK_OK;
}

static int parts_missing(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.cs 26756-26764. */
    int32_t i0;
    int32_t i1;
    int32_t i2;
    tr_tick_npc_t *a;
    tr_tick_npc_t *b;
    tr_tick_npc_t *c;

    if (npc->local_ai[0] < 0.0f || npc->local_ai[1] < 0.0f || npc->local_ai[2] < 0.0f)
        return 1;
    i0 = tr_f32_to_i32(npc->local_ai[0]);
    i1 = tr_f32_to_i32(npc->local_ai[1]);
    i2 = tr_f32_to_i32(npc->local_ai[2]);
    a = npc_at(sim, i0);
    b = npc_at(sim, i1);
    c = npc_at(sim, i2);
    if (!a || !a->active || a->type != 397)
        return 1;
    if (!b || !b->active || b->type != 397)
        return 1;
    if (!c || !c->active || c->type != 396)
        return 1;
    return 0;
}

static int all_parts_ai0_neg2(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.cs 26772-26780. */
    int32_t i0 = tr_f32_to_i32(npc->local_ai[0]);
    int32_t i1 = tr_f32_to_i32(npc->local_ai[1]);
    int32_t i2 = tr_f32_to_i32(npc->local_ai[2]);
    tr_tick_npc_t *a = npc_at(sim, i0);
    tr_tick_npc_t *b = npc_at(sim, i1);
    tr_tick_npc_t *c = npc_at(sim, i2);

    if (!a || a->ai[0] != -2.0f)
        return 0;
    if (!b || b->ai[0] != -2.0f)
        return 0;
    if (!c || c->ai[0] != -2.0f)
        return 0;
    return 1;
}

static int player_alive_flag(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.cs 26973-26987. */
    tr_tick_player_t *pl;
    int32_t i;
    int32_t n;

    if (npc->ai[0] == -2.0f || npc->ai[0] == -1.0f
        || npc->ai[0] == 2.0f || npc->ai[0] == 3.0f)
        return 1;
    pl = player_at(sim, npc->target);
    if (pl && pl->active && !pl->dead)
        return 1;
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    if (n > 255)
        n = 255;
    for (i = 0; i < n; i++) {
        pl = &sim->players[i];
        if (pl->active && !pl->dead)
            return 1;
    }
    return 0;
}

static float distance_to_target_center(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* Entity.Distance / Vector2.Distance. Entity.cs 247, Vector2.cs 155. */
    tr_tick_player_t *pl;
    float dx;
    float dy;

    pl = player_at(sim, npc->target);
    if (!pl)
        return 0.0f;
    dx = entity_center_x(npc->position.x, npc->width)
        - entity_center_x(pl->position.x, pl->width);
    dy = entity_center_y(npc->position.y, npc->height)
        - entity_center_y(pl->position.y, pl->height);
    return vec2_len(dx, dy);
}

static int core_despawn(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float cx, float cy, int *gone)
{
    /* Despawn when no player is left. NPC.cs 26918-26970 (critters lane).
     * NetMessage is presentation. */
    int32_t k;
    int rc;
    *gone = 0;
    npc->dont_take_damage = 1;
    /* Vector2.Lerp(velocity, (direction, -0.5), 0.98). */
    npc->velocity.x = npc->velocity.x + ((float)npc->direction - npc->velocity.x) * 0.98f;
    npc->velocity.y = npc->velocity.y + (-0.5f - npc->velocity.y) * 0.98f;
    npc->ai[1] += 1.0f;
    if (npc->ai[1] < 60.0f) {
        rc = request_light(sim, npc->ai[1] / 40.0f, cx, cy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->ai[1] == 40.0f) {
        for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
            tr_tick_projectile_t *pr = &sim->projectiles[k];
            if (pr->active && (pr->type == 456 || pr->type == 462 || pr->type == 455
                               || pr->type == 452 || pr->type == 454))
                pr->active = 0;
        }
        for (k = 0; k < 200 && k < sim->npc_count; k++)
            if (sim->npcs[k].active && sim->npcs[k].type == 400)
                sim->npcs[k].active = 0;
        for (k = 0; k < 600; k++) {
            tr_ck_value_t *g = tr_npc_gore_obj(sim, k);
            tr_ck_value_t *ga = g ? tr_ck_obj_field_fast(g, "active") : NULL;
            tr_ck_value_t *gt = g ? tr_ck_obj_field_fast(g, "type") : NULL;
            if (ga && gt && ga->kind == TR_CK_KIND_BOOL && gt->kind == TR_CK_KIND_I32 && ga->b
                && gt->u.i32 >= 619 && gt->u.i32 <= 622)
                ga->b = 0;
        }
    }
    if (npc->ai[1] >= 60.0f) {
        for (k = 0; k < 200 && k < sim->npc_count; k++) {
            int32_t t = sim->npcs[k].type;
            if (sim->npcs[k].active && (t == 400 || t == 397 || t == 396))
                sim->npcs[k].active = 0;
        }
        npc->active = 0;
        sim->world.npc_lunar_apocalypse_is_up = 0;
        *gone = 1;
    }
    return TR_TICK_OK;
}

static void core_teleport(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Too far from the target: snap the body to it. NPC.cs 26995-27027. */
    const tr_tick_player_t *pl = player_at(sim, npc->target);
    float dx, dy;
    int32_t k, idx[3];
    npc->ai[0] = -2.0f;
    npc->net_update = 1;
    dx = entity_center_x(pl->position.x, pl->width) - 0.0f * 150.0f
        - entity_center_x(npc->position.x, npc->width);
    dy = entity_center_y(pl->position.y, pl->height) - 1.0f * 150.0f
        - entity_center_y(npc->position.y, npc->height);
    npc->position.x += dx;
    npc->position.y += dy;
    idx[0] = tr_f32_to_i32(npc->local_ai[0]);
    idx[1] = tr_f32_to_i32(npc->local_ai[1]);
    idx[2] = tr_f32_to_i32(npc->local_ai[2]);
    for (k = 0; k < 3; k++) {
        tr_tick_npc_t *o = npc_at(sim, idx[k]);
        if (o && o->active) {
            o->position.x += dx;
            o->position.y += dy;
            o->net_update = 1;
        }
    }
    for (k = 0; k < 200 && k < sim->npc_count; k++) {
        tr_tick_npc_t *o = &sim->npcs[k];
        if (o->active && o->type == 400) {
            o->position.x += dx;
            o->position.y += dy;
            o->net_update = 1;
        }
    }
}

int tr_npc_ai_style_077(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    float cx;
    float cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_077 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_077 has no checkpoint");
    if (!tr_npc_style77_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=77 NPC.cs 26674",
                                (int)npc->type);

    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);

    /* NPC.cs 26676-26677. Next(93,100) is an argument, so it draws even
     * though PlaySound returns under dedServ. SoundEngine.cs 85-87. */
    if (npc->ai[0] != -1.0f && npc->ai[0] != 2.0f
        && tr_rng_next_max(&sim->main_rand, 200, 26676u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 93, 100, 26677u);

    /* NPC.cs 26679-26683. */
    if (npc->local_ai[3] == 0.0f) {
        npc->net_update = 1;
        npc->local_ai[3] = 1.0f;
        npc->ai[0] = -1.0f;
    }

    if (npc->ai[0] == -2.0f) {
        /* Re-summon after a teleport. NPC.cs 26685-26703 (critters lane). */
        npc->dont_take_damage = 1;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] < 60.0f) {
            rc = request_light(sim, npc->ai[1] / 30.0f, cx, cy);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[1] == 60.0f) {
            npc->ai[1] = 0.0f;
            npc->ai[0] = 0.0f;
            if (sim->world.net_mode != 1 && npc->type == 398) {
                npc->ai[2] = (float)tr_rng_next_max(&sim->main_rand, 3, 26698u);
                npc->ai[2] = 0.0f;
                npc->net_update = 1;
            }
        }
    }

    if (npc->ai[0] == -1.0f) {
        npc->dont_take_damage = 1;
        npc->ai[1] += 1.0f;
        /* PlaySound 29 style 92. NPC.cs 26708-26709. No extra RNG. */
        if (npc->ai[1] < 60.0f) {
            rc = request_light(sim, npc->ai[1] / 30.0f, cx, cy);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[1] == 60.0f) {
            npc->ai[1] = 0.0f;
            npc->ai[0] = 0.0f;
            if (sim->world.net_mode != 1 && npc->type == 398) {
                rc = spawn_head_and_hands(sim, npc);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    if (npc->ai[0] == 0.0f) {
        npc->dont_take_damage = 1;
        rc = hover_toward_player(sim, npc, 26747);
        if (rc != TR_TICK_OK)
            return rc;
        if (sim->world.net_mode != 1) {
            if (parts_missing(sim, npc)) {
                /* NPC.cs 26766-26770. A negative index would throw in C#
                 * before the flag74 reads, so it stays fail-closed. */
                if (npc->local_ai[0] < 0.0f || npc->local_ai[1] < 0.0f
                    || npc->local_ai[2] < 0.0f)
                    return fail_line(sim, 26772);
                npc->life = 0;
                rc = tr_npc_combat_hit_effect(sim, npc);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->active = 0;
            }
            if (all_parts_ai0_neg2(sim, npc)) {
                /* NPC.cs 26781-26785 (critters lane). */
                npc->ai[0] = 1.0f;
                npc->dont_take_damage = 0;
                npc->net_update = 1;
            }
        }
    } else if (npc->ai[0] == 1.0f) {
        /* NPC.cs 26789-26798 (critters lane). */
        npc->dont_take_damage = 0;
        rc = hover_toward_player(sim, npc, 26791);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 2.0f) {
        return fail_line(sim, 26800);
    } else if (npc->ai[0] == 3.0f) {
        int gone = 0;
        rc = core_despawn(sim, npc, cx, cy, &gone);
        if (rc != TR_TICK_OK || gone)
            return rc;
    }

    if (!player_alive_flag(sim, npc)) {
        /* NPC.cs 26989-26993 (critters lane). */
        npc->ai[0] = 3.0f;
        npc->ai[1] = 0.0f;
        npc->net_update = 1;
    }

    /* NPC.cs 26995-27027 (critters lane). */
    if (npc->ai[0] >= 0.0f && npc->ai[0] < 2.0f && sim->world.net_mode != 1
        && distance_to_target_center(sim, npc) > 2400.0f)
        core_teleport(sim, npc);

    return TR_TICK_OK;
}

int tr_npc_find_frame_style77(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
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
    if (!tr_npc_style77_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-77 type NPC.cs 54663");
    }
    /* VanillaFindFrame type 398. NPC.cs 54663-54687. */
    if (npc->ai[0] <= 0.0f) {
        npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (npc->frame.y == 0) {
        /* The core opens. NPC.cs 54669-54679 (critters lane). */
        static const float off[4][2] = { { -10.0f, -15.0f }, { 10.0f, -15.0f },
                                         { -10.0f, 15.0f }, { 10.0f, 15.0f } };
        int k, rc;
        for (k = 0; k < 4; k++) {
            int32_t gs = 600;
            rc = tr_npc_gore_new(sim, npc->position.x + off[k][0], npc->position.y + off[k][1],
                                 npc->velocity.x, npc->velocity.y, 619 + k, 1.0f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 50; k++) {
            int32_t ds = 6000;
            npc->frame.y = num;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 209, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 30.0)
        npc->frame_counter = 6.0;
    npc->frame.y = num * (((int32_t)npc->frame_counter % 30) / 6);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
