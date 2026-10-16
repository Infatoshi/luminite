/* Exact port of Projectile.VanillaAI aiStyle 100 (ProjAIStyleID.MedusaRay).
 * Oracle: Projectile.cs 25386-25387 dispatch, AI_100_Medusa 31583-31709.
 * Census ai_styles.json projectile style=100 types 535.
 *
 * Type 535 is the Medusa Head held projectile; its rays are 536
 * (aiStyle 101, ai_style_101.c). SoundEngine.PlaySound and Lighting.AddLight
 * are skipped under Main.dedServ. Unknown types fail closed.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/projectile/projectile.h"

#include <math.h>
#include <string.h>

static const int32_t k_style100_types[] = { 535 };

int tr_projectile_style100_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style100_types) / sizeof(k_style100_types[0]); i++) {
        if (k_style100_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 31697. */
    return (float)3.14159265358979323846;
}

static float math_sign_f(float v)
{
    /* Math.Sign(float) then convert to float. Projectile.cs 31623. */
    if (v < 0.0f)
        return -1.0f;
    if (v > 0.0f)
        return 1.0f;
    return 0.0f;
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float proj_center_x(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static float proj_center_y(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static float npc_center_x(const tr_tick_npc_t *n)
{
    return n->position.x + (float)(n->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *n)
{
    return n->position.y + (float)(n->height / 2);
}

static float vec2_distance(float ax, float ay, float bx, float by)
{
    /* Vector2.Distance. Entity.Distance. Entity.cs 179. */
    float dx = ax - bx;
    float dy = ay - by;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static void set_proj_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-81. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

static int change_dir(tr_tick_sim_t *sim, tr_tick_player_t *pl, int32_t dir)
{
    float mounted_x;

    /* Player.ChangeDir. Player.cs 35069-35101. */
    if (dir == pl->direction)
        return TR_TICK_OK;
    if (pl->pulley && pl->pulley_dir == 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ChangeDir pulleyDir=2 Player.cs 35078");
    }
    pl->direction = dir;
    pl->composite_back_arm.rotation *= -1.0f;
    pl->composite_front_arm.rotation *= -1.0f;
    pl->item_rotation *= -1.0f;
    mounted_x = pl->position.x + (float)(pl->width / 2);
    pl->item_location.x = mounted_x + (mounted_x - pl->item_location.x);
    return TR_TICK_OK;
}

static void set_dummy_item_time(tr_tick_player_t *pl, int32_t frames)
{
    /* Player.SetDummyItemTime. Player.cs 3096-3100. */
    pl->item_animation = frames;
    pl->item_time = frames;
    pl->item_time_max = frames + 1;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void medusa_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int npc_chaseable(const tr_tick_npc_t *n)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73495. */
    return n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage && !n->friendly
        && !n->immortal;
}

static int medusa_target_ok(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                            const tr_tick_npc_t *n, float px, float py, float *dist)
{
    tr_collision_query_t cq;

    *dist = vec2_distance(proj_center_x(proj), proj_center_y(proj), npc_center_x(n),
                          npc_center_y(n));
    if (!(n->active && *dist < 320.0f && npc_chaseable(n)))
        return 0;
    medusa_cq(sim, &cq);
    return tr_collision_can_hit_line(&cq, n->position.x, n->position.y, n->width, n->height,
                                     px, py, 0, 0);
}

static int spawn_ray(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float x, float y, float vx,
                     float vy, int32_t *out)
{
    /* NewProjectile(source, x, y, vx, vy, 536, 0, 0f, owner, whoAmI). */
    int32_t slot = -1;
    tr_tick_projectile_t *child;
    int rc = tr_projectile_new(sim, x, y, vx, vy, 536, 0, 0.0f, proj->owner,
                               (float)proj->who_am_i, 0.0f, 0.0f, &slot);

    if (rc != TR_TICK_OK)
        return rc;
    child = &sim->projectiles[slot];
    child->who_am_i = slot;
    /* ApplyStatsFromSource, parent projectile (Projectile.TML.cs 119-160). */
    child->original_damage = child->damage;
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    *out = slot;
    return TR_TICK_OK;
}

/* Projectile._medusaHeadTargetList lives in the checkpoint tree (world
 * globals); its elements are written here from static storage, as
 * pylon_system.c does for TeleportPylonsSystem._pylons. */
/* Per-sim pool 26 (tr_tick_sim_pool; npc-combat id table in npc_shell.c). */
typedef struct {
    tr_ck_value_t items[200];
    tr_ck_value_t tup[200][2];
} medusa_pool_t;

static tr_ck_value_t *medusa_list_field(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    int32_t i;

    if (!sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[0];
    for (i = 0; i < sec->field_count; i++)
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Projectile._medusaHeadTargetList") == 0)
            return &sec->fields[i].value;
    return NULL;
}

static int tuple_type_from_list(const tr_ck_value_t *list, const char **name, int32_t *len)
{
    /* The element AssemblyQualifiedName is List`1[[ <element> ]], ... */
    const char *t = list->u.seq.type_name;
    int32_t n = list->u.seq.type_len, i, start, depth = 0;

    if (!t || n <= 0)
        return -1;
    for (i = 0; i + 1 < n; i++)
        if (t[i] == '[' && t[i + 1] == '[')
            break;
    if (i + 1 >= n)
        return -1;
    start = i + 2;
    for (i = start; i < n; i++) {
        if (t[i] == '[')
            depth++;
        else if (t[i] == ']') {
            if (depth == 0)
                break;
            depth--;
        }
    }
    if (i >= n)
        return -1;
    *name = t + start;
    *len = i - start;
    return 0;
}

static int medusa_list_store(tr_tick_sim_t *sim, const int32_t *idx, const float *dst, int32_t cnt)
{
    /* _medusaHeadTargetList.Clear() then Add(Tuple.Create(j, num4)) and Sort. */
    tr_ck_value_t *v = medusa_list_field(sim);
    medusa_pool_t *mp = tr_tick_sim_pool(sim, 26, sizeof(medusa_pool_t));
    tr_ck_value_t *s_med_items = mp ? mp->items : NULL;
    tr_ck_value_t (*s_med_tup)[2] = mp ? mp->tup : NULL;
    const char *tname = NULL;
    int32_t tlen = 0, i;

    if (!v || v->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Projectile._medusaHeadTargetList missing Projectile.cs 31656");
    if (!mp)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "medusa list pool");
    if (cnt > 0 && tuple_type_from_list(v, &tname, &tlen) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "medusa list element type Projectile.cs 31661");
    for (i = 0; i < cnt; i++) {
        tr_ck_value_t *e = &s_med_items[i];

        memset(e, 0, sizeof(*e));
        memset(s_med_tup[i], 0, sizeof(s_med_tup[i]));
        e->kind = TR_CK_KIND_TUPLE2;
        e->n = 2;
        e->u.seq.type_name = tname;
        e->u.seq.type_len = tlen;
        e->u.seq.rank = 1;
        e->u.seq.items = s_med_tup[i];
        s_med_tup[i][0].kind = TR_CK_KIND_I32;
        s_med_tup[i][0].u.i32 = idx[i];
        s_med_tup[i][1].kind = TR_CK_KIND_F32;
        s_med_tup[i][1].u.f32 = dst[i];
    }
    v->n = cnt;
    v->u.seq.items = cnt > 0 ? s_med_items : NULL;
    sim->world.projectile_medusa_head_target_list = cnt;
    return TR_TICK_OK;
}

static int medusa_attack(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, tr_tick_player_t *pl,
                         float px, float py)
{
    /* Projectile.cs 31639-31690. flag is true for 535. */
    int32_t i, j, k, l;
    int flag3 = 0, ok = 0;
    float dist;

    for (i = 0; i < 200 && i < sim->npc_count; i++) {
        if (medusa_target_ok(sim, proj, &sim->npcs[i], px, py, &dist)) {
            flag3 = 1;
            break;
        }
    }
    if (!flag3)
        return TR_TICK_OK;
    {
        /* Player.CheckMana(inventory[selectedItem], pay: true). Player.TML.cs 559-589. */
        const tr_tick_item_t *it;
        float mult = 1.0f;
        int32_t amount;

        if (pl->selected_item < 0 || pl->selected_item >= 59)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "AI_100 selectedItem Projectile.cs 31651");
        it = &pl->inventory[pl->selected_item];
        if (pl->space_gun && tr_item_sets_is_space_gun(it->type))
            mult = 0.0f;
        if (it->type == 3006 && pl->alt_function_use == 2)
            mult = 2.0f;
        amount = tr_f32_to_i32((float)it->mana * pl->mana_cost * mult);
        if (amount < 0)
            amount = 0;
        if (pl->stat_mana >= amount) {
            pl->stat_mana -= amount;
            ok = 1;
        } else if (pl->mana_flower) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented CheckMana QuickMana Player.TML.cs 577");
        }
    }
    if (!ok)
        return TR_TICK_OK;
    {
        int32_t num = proj->damage, num2 = 0, cnt = 0;
        float num3 = 0.0f;
        int32_t idx[200];
        float dst[200];
        float cx = proj_center_x(proj), cy = proj_center_y(proj);
        int rc;

        for (j = 0; j < 200 && j < sim->npc_count; j++) {
            if (medusa_target_ok(sim, proj, &sim->npcs[j], cx, cy, &dist)) {
                idx[cnt] = j;
                dst[cnt] = dist;
                cnt++;
            }
        }
        if (cnt > 16)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_100 List.Sort introsort over 16 Projectile.cs 31664");
        /* List.Sort: insertion sort below 17 elements (ArraySortHelper). */
        for (j = 1; j < cnt; j++) {
            int32_t ti = idx[j];
            float td = dst[j];

            k = j - 1;
            while (k >= 0 && td < dst[k]) {
                idx[k + 1] = idx[k];
                dst[k + 1] = dst[k];
                k--;
            }
            idx[k + 1] = ti;
            dst[k + 1] = td;
        }
        rc = medusa_list_store(sim, idx, dst, cnt);
        if (rc != TR_TICK_OK)
            return rc;
        for (k = 0; k < cnt && k < 3; k++) {
            tr_tick_npc_t *n3 = &sim->npcs[idx[k]];
            float vx = npc_center_x(n3) - cx, vy = npc_center_y(n3) - cy;
            int32_t num5 = -1;
            tr_tick_projectile_t *ray;

            num3 += (float)atan2((double)vy, (double)vx);
            num2++;
            rc = spawn_ray(sim, proj, cx, cy, vx, vy, &num5);
            if (rc != TR_TICK_OK)
                return rc;
            ray = &sim->projectiles[num5];
            set_proj_center(ray, npc_center_x(n3), npc_center_y(n3));
            ray->damage = num;
            rc = tr_projectile_damage(sim, ray);
            if (rc != TR_TICK_OK)
                return rc;
            ray->damage = 0;
            set_proj_center(ray, cx, cy);
            proj->ai[0] = 180.0f;
        }
        num3 = num2 == 0 ? (pl->direction == 1 ? 0.0f : k_pi()) : num3 / (float)num2;
        for (l = 0; l < 4; l++) {
            float zx, zy, c, s, m, ox, oy;
            int32_t dummy;

            if (tr_rng_next_max(&sim->main_rand, 4, 31683u) == 0) {
                /* Vector2.UnitX.RotatedByRandom(2pi): NextDouble * max - NextDouble
                 * * max (Utils.cs 988), radians stay double. */
                double d1 = tr_rng_next_double(&sim->main_rand, 31683u);
                double d2 = tr_rng_next_double(&sim->main_rand, 31683u);
                double rr = d1 * 6.2831854820251465 - d2 * 6.2831854820251465;

                c = (float)cos(rr);
                s = (float)sin(rr);
                ox = 0.0f + (1.0f * c - 0.0f * s);
                oy = 0.0f + (1.0f * s + 0.0f * c);
            } else {
                double d1 = tr_rng_next_double(&sim->main_rand, 31683u);
                double d2 = tr_rng_next_double(&sim->main_rand, 31683u);
                double rr = d1 * 3.1415927410125732 - d2 * 3.1415927410125732;
                float ax, ay;

                c = (float)cos(rr);
                s = (float)sin(rr);
                ax = 0.0f + (1.0f * c - 0.0f * s);
                ay = 0.0f + (1.0f * s + 0.0f * c);
                /* .RotatedBy(num3) */
                c = (float)cos((double)num3);
                s = (float)sin((double)num3);
                ox = 0.0f + (ax * c - ay * s);
                oy = 0.0f + (ax * s + ay * c);
            }
            m = rng_next_float(sim, 31683u) * 0.7f + 0.3f;
            zx = ox * 200.0f * m;
            zy = oy * 50.0f * m;
            rc = spawn_ray(sim, proj, cx, cy, zx, zy, &dummy);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->ai[0] = 60.0f;
        proj->net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_100(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    float zero_x;
    float zero_y;
    int flag;
    int flag2;
    int rc;
    float vector_x;
    float vector_y;
    float vector2_x;
    float vector2_y;
    int32_t onhand;
    float vector3_x;
    float vector3_y;
    float cx;
    float cy;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 100 has no sim");
    if (!tr_projectile_style100_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 100 type=%d Projectile.cs 31585",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_100_Medusa owner=%d Projectile.cs 31585",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];

    /* Projectile.cs 31585-31587. */
    zero_x = 0.0f;
    zero_y = 0.0f;
    if (proj->type == 535) {
        zero_x = (float)pl->direction * 6.0f;
        zero_y = pl->grav_dir * -14.0f;
        flag = 1;
        flag2 = proj->ai[0] > 0.0f;
        if (!pl->dead)
            proj->time_left = 3;

        if (proj->ai[0] > 0.0f)
            proj->ai[0] -= 1.0f;

        if (flag2) {
            if (proj->frame < 8)
                proj->frame = 8;
            if (proj->frame >= 12)
                proj->frame = 8;
            proj->frame_counter++;
            if (++proj->frame_counter >= 5) {
                proj->frame_counter = 0;
                if (++proj->frame >= 12)
                    proj->frame = 8;
            }
        } else if (++proj->frame_counter >= 5) {
            proj->frame_counter = 0;
            if (++proj->frame >= 8)
                proj->frame = 0;
        }

        /* Projectile.cs 31618-31627. */
        vector_x = sim->world.screen_position.x + (float)sim->world.mouse_x
            - player_center_x(pl);
        vector_y = sim->world.screen_position.y + (float)sim->world.mouse_y
            - player_center_y(pl);
        if (pl->grav_dir == -1.0f)
            vector_y = (float)(sim->world.screen_height - sim->world.mouse_y)
                + sim->world.screen_position.y - player_center_y(pl);
        vector2_x = math_sign_f((vector_x == 0.0f) ? (float)pl->direction
                                                   : vector_x);
        vector2_y = 0.0f;
        (void)vector_y;
        if (vector2_x != proj->velocity.x || vector2_y != proj->velocity.y)
            proj->net_update = 1;
        proj->velocity.x = vector2_x;
        proj->velocity.y = vector2_y;

        /* Projectile.cs 31628-31631. PlaySound skipped under Main.dedServ. */
        proj->sound_delay = flag2 ? 4 : 0;

        /* Projectile.cs 31632-31691. Identity myPlayer is 0. */
        if (sim->world.my_player == proj->owner) {
            float scan_x;
            float scan_y;
            scan_x = player_center_x(pl) + (float)(pl->direction * 4);
            scan_y = player_center_y(pl) + pl->grav_dir * 2.0f;
            if (!pl->channel) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                return TR_TICK_OK;
            }
            if (!flag2 || fmodf(proj->ai[0], 15.0f) == 0.0f) {
                rc = medusa_attack(sim, proj, pl, scan_x, scan_y);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            (void)flag;
        }

        {
            /* Projectile.cs 31694. */
            int lrc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.9f, 0.75f, 0.1f);
            if (lrc != TR_TICK_OK)
                return lrc;
        }
    }

    /* Projectile.cs 31697-31708. */
    proj->rotation = (pl->grav_dir == 1.0f) ? 0.0f : k_pi();
    proj->sprite_direction = proj->direction;
    proj->time_left = 2;
    onhand = pl->body_frame.y / 56;
    if (onhand < 0 || onhand >= 20) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_100_Medusa OffsetsPlayerOnhand index=%d Projectile.cs 31700",
                                (int)onhand);
    }
    vector3_x = sim->world.offsets_player_onhand[onhand].x * 2.0f;
    vector3_y = sim->world.offsets_player_onhand[onhand].y * 2.0f;
    if (pl->direction != 1)
        vector3_x = (float)pl->body_frame.w - vector3_x;
    vector3_x -= ((float)pl->body_frame.w - (float)pl->width) / 2.0f;
    vector3_y -= ((float)pl->body_frame.h - 42.0f) / 2.0f;
    cx = pl->position.x + vector3_x + zero_x - proj->velocity.x;
    cy = pl->position.y + vector3_y + zero_y - proj->velocity.y;
    cx = (float)floor((double)cx);
    cy = (float)floor((double)cy);
    set_proj_center(proj, cx, cy);
    rc = change_dir(sim, pl, proj->direction);
    if (rc != TR_TICK_OK)
        return rc;
    pl->held_proj = proj->who_am_i;
    set_dummy_item_time(pl, 2);
    return TR_TICK_OK;
}
