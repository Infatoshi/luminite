/* Exact port of Projectile.AI_120_StardustGuardian.
 * Oracle: Projectile.cs 27138-27140 dispatch, body 31711-31983,
 * AI_120_StardustGuardian_FindTarget 31985-31999.
 * Census type: 623 Stardust Guardian. Unknown style-120 ids fail closed.
 *
 * Lighting.AddLight returns under TerraRL_Headless before work. Dust.NewDust
 * spawn/teleport loops (alpha==255 and ai[0]==3) stay fail-closed until a
 * fixture reaches them. SoundEngine is not used. Rest-target states ai[0]==1
 * and ai[0]==3 stay fail-closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style120_types[] = { 623 };

int tr_projectile_style120_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style120_types) / sizeof(k_style120_types[0]); i++) {
        if (k_style120_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    /* Entity.Center get. Entity.cs 75-77. Integer half-width/height. */
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static void set_center(tr_tick_vec2_t *pos, int32_t w, int32_t h, tr_tick_vec2_t c)
{
    /* Entity.Center set. Entity.cs 78-80. */
    pos->x = c.x - (float)(w / 2);
    pos->y = c.y - (float)(h / 2);
}

static tr_tick_vec2_t entity_bottom(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    /* Entity.Bottom get. Entity.cs 129-131. */
    tr_tick_vec2_t b;
    b.x = pos.x + (float)(w / 2);
    b.y = pos.y + (float)h;
    return b;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static float vec_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    /* Vector2.Distance. */
    tr_tick_vec2_t d;
    d.x = a.x - b.x;
    d.y = a.y - b.y;
    return vec_len(d);
}

static tr_tick_vec2_t vec_lerp(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    /* Vector2.Lerp via MathHelper.Lerp. */
    tr_tick_vec2_t o;
    o.x = a.x + (b.x - a.x) * t;
    o.y = a.y + (b.y - a.y) * t;
    return o;
}

static float f32_abs(float x)
{
    return x < 0.0f ? -x : x;
}

static int to_direction_int(int cond)
{
    /* Utils.ToDirectionInt(bool). */
    return cond ? 1 : -1;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage)
        return 0;
    if (npc->friendly)
        return 0;
    return !npc->immortal;
}

static float get_lerp_value(float from, float to, float t)
{
    /* Utils.GetLerpValue clamped. Utils.cs 198-217. */
    if (from < to) {
        if (t < from)
            return 0.0f;
        if (t > to)
            return 1.0f;
    } else {
        if (t < to)
            return 1.0f;
        if (t > from)
            return 0.0f;
    }
    return (t - from) / (to - from);
}

static float remap(float from_value, float from_min, float from_max,
                   float to_min, float to_max)
{
    /* Utils.Remap clamped. Utils.cs 224. */
    float amount = get_lerp_value(from_min, from_max, from_value);
    return to_min + (to_max - to_min) * amount;
}

static int vec_has_nans(tr_tick_vec2_t v)
{
    return v.x != v.x || v.y != v.y;
}

static int vec_is_zero(tr_tick_vec2_t v)
{
    return v.x == 0.0f && v.y == 0.0f;
}

static tr_tick_vec2_t vec_safe_normalize(tr_tick_vec2_t v)
{
    /* Utils.SafeNormalize default Vector2.Zero. Utils.cs 1046-1052.
     * Vector2.Normalize multiplies by 1/sqrt, it does not divide. */
    tr_tick_vec2_t z;
    float inv;
    z.x = 0.0f;
    z.y = 0.0f;
    if (vec_is_zero(v) || vec_has_nans(v))
        return z;
    inv = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    z.x = v.x * inv;
    z.y = v.y * inv;
    return z;
}

static tr_tick_vec2_t vec_move_towards(tr_tick_vec2_t cur, tr_tick_vec2_t target,
                                       float max_move)
{
    /* Utils.MoveTowards. Utils.cs 1022-1028. */
    tr_tick_vec2_t v;
    tr_tick_vec2_t n;
    v.x = target.x - cur.x;
    v.y = target.y - cur.y;
    if (vec_len(v) < max_move)
        return target;
    n = vec_safe_normalize(v);
    v.x = cur.x + n.x * max_move;
    v.y = cur.y + n.y * max_move;
    return v;
}

static void find_target(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                        float lookup_range, int *target_npc_index,
                        float *distance_to_closest)
{
    /* AI_120_StardustGuardian_FindTarget. Projectile.cs 31985-31999. */
    tr_tick_vec2_t center;
    int32_t i;
    int32_t n;

    center = entity_center(pl->position, pl->width, pl->height);
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        tr_tick_npc_t *npc = &sim->npcs[i];
        if (npc_can_be_chased(npc)) {
            tr_tick_vec2_t npc_c = entity_center(npc->position, npc->width,
                                                 npc->height);
            float num = vec_dist(center, npc_c);
            if (num < lookup_range) {
                *target_npc_index = (int)i;
                *distance_to_closest = num;
                lookup_range = num;
            }
        }
    }
}

int tr_projectile_ai_style_120(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    int flag;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t pc;
    tr_tick_vec2_t cc;
    float num;
    float num2;
    float num3;
    float num4;
    int flag2;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 120 has no sim");
    if (!tr_projectile_style120_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 120 type=%d Projectile.cs 31719",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 120 owner=%d Projectile.cs 31713",
                                (int)owner);
    pl = &sim->players[owner];

    /* Projectile.cs 31713-31716. */
    if (!pl->active) {
        proj->active = 0;
        return TR_TICK_OK;
    }

    flag = (proj->type == 623);
    pc = entity_center(pl->position, pl->width, pl->height);
    vector = pc;
    num = 100.0f;
    num2 = 500.0f;
    num3 = 500.0f;
    num4 = 100.0f;
    flag2 = 1;

    if (flag) {
        /* Projectile.cs 31726-31750. Lighting.AddLight is a no-op under
         * TerraRL_Headless (Lighting.cs 178-179). */
        if (pl->dead)
            pl->stardust_guardian = 0;
        if (pl->stardust_guardian)
            proj->time_left = 2;
        num = 150.0f;
        vector.x -= (float)((5 + pl->width / 2) * pl->direction);
        vector.y -= 25.0f;
        if (proj->ai[0] != 3.0f && proj->alpha == 255) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_120 spawn dust Projectile.cs 31737");
        }
    }

    /* Projectile.cs 31753-31756. */
    if (proj->ai[0] != 0.0f) {
        pl->tank_pet = proj->who_am_i;
        pl->tank_pet_reset = 0;
    }

    if (proj->ai[0] == 0.0f) {
        /* Projectile.cs 31758-31800. */
        cc = entity_center(proj->position, proj->width, proj->height);
        set_center(&proj->position, proj->width, proj->height,
                   vec_lerp(cc, vector, 0.05f));
        proj->velocity.x *= 0.5f;
        proj->velocity.y *= 0.5f;
        proj->sprite_direction = pl->direction;
        proj->direction = proj->sprite_direction;
        if (flag) {
            proj->frame_counter++;
            if (proj->frame_counter >= 9) {
                proj->frame_counter = 0;
                proj->frame++;
                if (proj->frame >= 8)
                    proj->frame = 0;
            }
        }

        {
            int target_npc_index = -1;
            float distance_to_closest = num2;
            int flag3 = flag2;
            cc = entity_center(proj->position, proj->width, proj->height);
            if (flag && f32_abs(cc.x - vector.x) > num + 20.0f)
                flag3 = 0;
            if (flag3)
                find_target(sim, pl, num2, &target_npc_index,
                            &distance_to_closest);
            if (target_npc_index != -1) {
                tr_tick_npc_t *npc;
                tr_tick_vec2_t npc_c;
                tr_tick_vec2_t bottom;
                float num6;
                float num7;
                float num8;
                float num9;
                float num10;
                if (target_npc_index < 0 || target_npc_index >= sim->npc_count)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "AI_120 idle target Projectile.cs 31778");
                npc = &sim->npcs[target_npc_index];
                cc = entity_center(proj->position, proj->width, proj->height);
                npc_c = entity_center(npc->position, npc->width, npc->height);
                bottom = entity_bottom(proj->position, proj->width, proj->height);
                proj->sprite_direction = to_direction_int(npc_c.x > cc.x);
                proj->direction = proj->sprite_direction;
                num6 = f32_abs(vector.x - cc.x);
                num7 = f32_abs(npc_c.x - cc.x);
                num8 = f32_abs(vector.y - cc.y);
                num9 = f32_abs(npc_c.y - bottom.y);
                num10 = (float)to_direction_int(npc_c.y > bottom.y);
                if ((num6 < num || (vector.x - cc.x) * (float)proj->direction < 0.0f)
                    && num7 > 20.0f && num7 < num - num6 + 100.0f)
                    proj->velocity.x += 0.1f * (float)proj->direction;
                else
                    proj->velocity.x *= 0.7f;
                if ((num8 < num4 || (vector.y - bottom.y) * num10 < 0.0f)
                    && num9 > 10.0f && num9 < num4 - num8 + 10.0f)
                    proj->velocity.y += 0.1f * num10;
                else
                    proj->velocity.y *= 0.7f;
                if (owner == sim->world.my_player && num7 < num3) {
                    proj->ai[0] = 2.0f;
                    proj->ai[1] = (float)target_npc_index;
                    proj->net_update = 1;
                }
            }
        }
    } else if (proj->ai[0] == 1.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_120 rest-target idle Projectile.cs 31802");
    } else if (proj->ai[0] == 2.0f) {
        /* Projectile.cs 31876-31929. */
        int flag5;
        tr_tick_npc_t *npc3;
        int32_t num17;

        if (flag) {
            int num16 = 3;
            if (proj->frame < 12)
                proj->frame = 12;
            if (proj->frame == 12 || proj->frame == 13)
                num16 = 8;
            proj->frame_counter++;
            if (proj->frame_counter >= num16) {
                proj->frame_counter = 0;
                proj->frame++;
                if (proj->frame >= 19)
                    proj->frame = 14;
            }
        }

        flag5 = 0;
        cc = entity_center(proj->position, proj->width, proj->height);
        if (flag2)
            flag5 = vec_dist(cc, pc) < num2;

        npc3 = NULL;
        num17 = tr_f32_to_i32(proj->ai[1]);
        /* Utils.IndexInRange. Utils.cs 1425-1429. Main.npc length is 201. */
        if (num17 >= 0 && num17 < 201 && num17 < sim->npc_count) {
            npc3 = &sim->npcs[num17];
            cc = entity_center(proj->position, proj->width, proj->height);
            if (!npc_can_be_chased(npc3)
                || vec_dist(cc, entity_center(npc3->position, npc3->width,
                                              npc3->height)) > num3)
                npc3 = NULL;
        }

        if (!flag5 || npc3 == NULL) {
            proj->ai[1] = 0.0f;
            proj->ai[0] = 0.0f;
            proj->net_update = 1;
            if (proj->frame < 18)
                proj->frame = 18;
        } else {
            tr_tick_vec2_t npc_c;
            tr_tick_vec2_t target_position;
            tr_tick_vec2_t target_position2;
            tr_tick_vec2_t zero;
            float max_move;
            int num18;
            int num19;
            float old_local;

            npc_c = entity_center(npc3->position, npc3->width, npc3->height);
            cc = entity_center(proj->position, proj->width, proj->height);
            num18 = ((npc_c.x - pc.x) > 1.0f) ? 1 : -1;
            target_position.x = npc_c.x
                + (float)(-num18) * ((float)npc3->width * 0.5f + 70.0f)
                - cc.x;
            target_position.y = npc_c.y + -10.0f - cc.y;
            max_move = 6.0f * remap(vec_len(target_position), 50.0f, 400.0f,
                                    1.0f, 4.0f);
            num19 = 32;
            zero.x = 0.0f;
            zero.y = 0.0f;
            target_position2 = vec_move_towards(zero, target_position, max_move);
            proj->velocity = vec_move_towards(proj->velocity, target_position2,
                                              (float)num19);
            proj->sprite_direction = num18;
            proj->direction = proj->sprite_direction;
            old_local = proj->local_ai[0];
            proj->local_ai[0] = old_local + 1.0f;
            if (old_local >= 3.0f) {
                int target_npc_index3 = -1;
                float distance_to_closest3 = -1.0f;
                proj->local_ai[0] = 0.0f;
                find_target(sim, pl, num2, &target_npc_index3,
                            &distance_to_closest3);
                if (target_npc_index3 != -1) {
                    proj->ai[1] = (float)target_npc_index3;
                    proj->net_update = 1;
                }
            }
        }
    } else if (proj->ai[0] == 3.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_120 teleport Projectile.cs 31936");
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_120 ai[0]=%g Projectile.cs 31931",
                                (double)proj->ai[0]);
    }

    /* Projectile.cs 31936-31937. ai[0]==3 is fail-closed above. */
    return TR_TICK_OK;
}
