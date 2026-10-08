/* arena_player_full.h: the composed, oracle-verified Player.Update
 * (hellstone src/player/player_update_full.c, sim->player_update_full) on
 * the slim sim.
 *
 * Most of it is lifted unchanged from the hellstone sources by gen_device.py
 * (SIM_LIFT, arena_player_gen.inc): the tick types are mapped onto the slim
 * ones below, so the lifted text reads and writes tg_sim_t fields of the
 * same names, and any field the slim does not keep is a compile error. This
 * file provides what the lift skips: calls into the slim's own ports (item
 * check, grab items), checkpoint-tree code (the oracle's object tree has no
 * slim counterpart), and presentation-only state, each with the reason and
 * a fail-closed guard where the arena could leave the ported path.
 */
#ifndef TG_ARENA_PLAYER_FULL_H
#define TG_ARENA_PLAYER_FULL_H

#include "arena_dev.h"
#include "arena_combat.h"

/* ---- tick type compatibility for the lifted text ------------------------ */

#define tr_tick_sim_t tg_sim_t
#define tr_tick_player_t tg_player_t
#define tr_tick_npc_t tg_npc_t
#define tr_tick_item_t tg_item_t
#define tr_tick_projectile_t tg_projectile_t
#define TR_TICK_OK TG_OK
#define TR_TICK_ERR_UNIMPLEMENTED TG_ERR_UNPORTED
#define TR_TICK_ERR_STATE TG_ERR_UNPORTED
#define TR_TICK_ERR_ARG TG_ERR_UNPORTED
#define TR_TICK_ERR_SLOT TG_ERR_UNPORTED
#define TR_TICK_SIM_PLAYER_CAP 1
#define TR_TICK_SIM_NPC_CAP TG_NPC_CAP
#define TR_TICK_SIM_PROJECTILE_CAP TG_PROJECTILE_CAP
#define TR_TICK_SIM_ITEM_CAP TG_ITEM_CAP
#define TR_TICK_CS_MAX_PLAYERS 255
#define TR_TICK_CS_MAX_PROJECTILES 1000
#define TR_TICK_BIN_SECTION_COUNT 6

/* tr_tick_sim_fail on a lifted fail-closed site: record the hellstone
 * source line as the unported site. */
TG_HD static inline int tg_sim_fail_at(const tg_sim_t *sim, uint32_t line)
{
    return tg_fail((tg_sim_t *)sim, TG_ERR_UNPORTED, line);
}
#define TG_SIM_FAIL(line, sim, code, ...) tg_sim_fail_at((sim), (line))
/* A fail site inside a macro of the lifted file (set_back_color.inc's
 * SB_DONT_STARVE) keeps the hellstone name. */
#define tr_tick_sim_fail(sim, code, ...) tg_sim_fail_at((sim), 0)

/* libc string helpers for the lifted text (device code has none). */
TG_HD static inline int tg_strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

TG_HD static inline int tg_strncmp(const char *a, const char *b, size_t n)
{
    for (; n > 0; n--, a++, b++) {
        if (*a != *b || !*a)
            return (int)(unsigned char)*a - (int)(unsigned char)*b;
    }
    return 0;
}

TG_HD static inline size_t tg_strlen(const char *a)
{
    size_t n = 0;
    while (a[n])
        n++;
    return n;
}

TG_HD static inline int tg_memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = (const unsigned char *)a;
    const unsigned char *y = (const unsigned char *)b;
    for (; n > 0; n--, x++, y++) {
        if (*x != *y)
            return (int)*x - (int)*y;
    }
    return 0;
}

/* ---- what the lift skips ------------------------------------------------ */

/* Mounts (mount.c). The arena never mounts: every lifted mount arm is
 * behind mount.active, and an active mount fails closed. */
TG_HD static inline int tr_mount_supported(int32_t type)
{
    (void)type;
    return 0;
}

TG_HD static inline int tr_mount_is_cart(int32_t type)
{
    (void)type;
    return 0;
}

/* tr_mount_try_apply_jump_height, mount.c 2239 (Player.cs:16543). */
TG_HD static int tr_mount_try_apply_jump_height(tg_sim_t *sim, tg_player_t *p, int *applied)
{
    *applied = 0;
    if (!p->mount.active)
        return TG_OK;
    return TG_UNPORTED(sim, 16543);
}

/* Mount property getters (mount.c 2263-2345, height boost 160): with no
 * mount, mount_data(-1) is NULL and each returns 0, as here. Mounting
 * fails closed (tr_tick_player_quick_mount). */
TG_HD static inline int tr_mount_can_fly(const tg_player_t *p) { (void)p; return 0; }
TG_HD static inline int tr_mount_can_hover(const tg_player_t *p) { (void)p; return 0; }
TG_HD static inline float tr_mount_fall_damage(const tg_player_t *p) { (void)p; return 0.0f; }
TG_HD static inline int tr_mount_block_extra_jumps(const tg_player_t *p) { (void)p; return 0; }
TG_HD static inline int32_t tr_mount_body_frame(const tg_player_t *p) { (void)p; return 0; }
TG_HD static inline float tr_mount_run_speed(const tg_player_t *p, int *ok)
{
    (void)p;
    *ok = 0;
    return 0.0f;
}
TG_HD static inline float tr_mount_dash_speed(const tg_player_t *p) { (void)p; return 0.0f; }
TG_HD static inline float tr_mount_acceleration(const tg_player_t *p) { (void)p; return 0.0f; }
TG_HD static inline int32_t tr_mount_flight_time_max(const tg_player_t *p) { (void)p; return 0; }
TG_HD static inline int32_t tr_mount_height_boost(const tg_player_t *p) { (void)p; return 0; }

/* Mount.CheckMountBuff (ResetEffects, only with a mount type set),
 * UpdateFrame, UpdateEffects and the run-speed block (only with a mount
 * active), QuickMount (the mount key, never pressed by the arena). */
TG_HD static int tr_mount_check_buff(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 4010);
}
TG_HD static int tr_mount_update_frame(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 29886);
}
TG_HD static int tr_mount_update_effects(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 21420);
}
TG_HD static int tr_mount_run_speeds(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 22209);
}
TG_HD static int tr_tick_player_quick_mount(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20633);
}

/* ExtraJumpLoader.JumpVisuals (extra_jumps.c tr_player_extra_jump_visuals):
 * only an active extra jump has visuals, and the arena loadout enables
 * none. */
TG_HD static int tr_player_extra_jump_visuals(tg_sim_t *sim, tg_player_t *p)
{
    int i;
    for (i = 0; i < (int)(sizeof(p->extra_jumps) / sizeof(p->extra_jumps[0])); i++) {
        const tr_tick_extra_jump_state_t *st = &p->extra_jumps[i];
        if (st->enabled && !st->disabled && st->active)
            return TG_UNPORTED(sim, 134);
    }
    return TG_OK;
}

/* Extra jumps (extra_jumps.c ProcessExtraJumps): no extra jump is ever
 * enabled on the arena loadout (refresh_or_consume_jumps fails closed when
 * one is). */
TG_HD static int tr_player_process_extra_jumps(tg_sim_t *sim, tg_player_t *p)
{
    (void)p;
    return TG_UNPORTED(sim, 17544);
}

/* The empty checkpoint tree (gen_slim.py tg_ck_section_t). */
typedef tg_ck_section_t tr_ck_section_t;

/* ---- buffs (debuffs.c / buffs.c) ------------------------------------------ */

/* Player.DelBuff Player.cs:3850 (debuffs.c tr_player_del_buff, verbatim). */
TG_HD static void tr_player_del_buff(tg_player_t *p, int32_t b)
{
    int32_t i;
    int32_t num;
    const int32_t cap = (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0]));
    if (!p || b < 0 || b >= cap)
        return;
    p->buff_time[b] = 0;
    p->buff_type[b] = 0;
    num = 0;
    for (i = 0; i < cap - 1; i++) {
        if (p->buff_time[i] != 0 && p->buff_type[i] != 0) {
            if (num < i) {
                p->buff_time[num] = p->buff_time[i];
                p->buff_type[num] = p->buff_type[i];
                p->buff_time[i] = 0;
                p->buff_type[i] = 0;
            }
            num++;
        }
    }
}

/* The buffs an arena player can carry: Battle (13, tick_env --battle) and
 * the SceneMetrics environment buffs (Player.cs:21305-21330: water candle
 * 86, campfire 87, heart lantern 89, sunflower 146, peace candle 157, star
 * in a bottle 158, Bast 215, shadow candle 350). None is a pet, a minion,
 * a melee buff, a fed state or has BuffID.Sets.TimeLeftDoesNotDecrease;
 * the environment buffs are Main.debuff (tg_buff_debuff). parity.c checks
 * these against the hellstone buff table at start. Any other buff fails
 * closed. */
TG_HD static inline int tg_buff_arena(int32_t t)
{
    return t == 13 || t == 86 || t == 87 || t == 89 || t == 146 || t == 157 || t == 158
        || t == 215 || t == 350;
}

/* Main.debuff for an empty slot (type 0) or an arena buff. */
TG_HD static inline int tg_buff_debuff(int32_t t)
{
    return t != 0 && t != 13;
}

/* Player.AddBuff Player.cs:3711 (debuffs.c tr_player_add_buff) for the
 * arena's buffs: no fed-state, expert-time (LongerExpertDebuff is false
 * for them), pet or melee arm applies. */
TG_HD static int tr_player_add_buff(tg_sim_t *sim, tg_player_t *p, int32_t type,
                                    int32_t time_to_add, int quiet)
{
    int32_t i;
    const int32_t cap = (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0]));
    (void)quiet;
    if (!tg_buff_arena(type))
        return TG_UNPORTED(sim, 3711);
    if (p->buff_immune[type])
        return TG_OK;
    /* AddBuff_TryUpdatingExistingBuffTime Player.cs:3801. */
    for (i = 0; i < cap; i++) {
        if (p->buff_type[i] != type)
            continue;
        if (p->buff_time[i] < time_to_add)
            p->buff_time[i] = time_to_add;
        return TG_OK;
    }
    for (i = 0; i < cap; i++) {
        if (p->buff_type[i] != 0 && !tg_buff_arena(p->buff_type[i]))
            return TG_UNPORTED(sim, 3739); /* Main.debuff of another buff */
    }
    /* AddBuff_ActuallyTryToAddTheBuff Player.cs:3739 (debuffs.c
     * add_buff_actually_try). */
    for (;;) {
        int32_t num2 = -1;
        int32_t num = -1;
        for (i = 0; i < cap; i++) {
            if (!tg_buff_debuff(p->buff_type[i])) {
                num2 = i;
                break;
            }
        }
        if (num2 == -1)
            return TG_OK;
        for (i = num2; i < cap; i++) {
            if (p->buff_type[i] == 0) {
                num = i;
                break;
            }
        }
        if (num != -1) {
            p->buff_type[num] = type;
            p->buff_time[num] = time_to_add;
            return TG_OK;
        }
        tr_player_del_buff(p, num2);
    }
}

/* ---- per-tick effects: ResetEffects, UpdateDyes, UpdateBuffs, UpdateEquips,
 * UpdateArmorSets, UpdateManaRegen, visible accessories ------------------ */

/* ResetEffects is lifted (reset_effects.c). What it resets, UpdateEquips,
 * UpdateArmorSets and UpdateBuffs would rebuild from the equipment and
 * buffs. The arena player's equipment never changes (no equip action;
 * armor and accessory slots are empty on the base-v2 loadout, so those
 * phases add nothing) and its buffs are tg_buff_arena's: the slim runs
 * their timers and effects (UpdateBuffs, Player.cs:8117) and fails closed
 * on any other buff. */
TG_HD static int tg_full_guard_buffs(tg_sim_t *sim, const tg_player_t *p)
{
    int32_t b;
    const int32_t cap = (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0]));
    for (b = 0; b < cap; b++) {
        if (p->buff_type[b] > 0 && p->buff_time[b] > 0 && !tg_buff_arena(p->buff_type[b]))
            return TG_UNPORTED(sim, 8140);
    }
    return TG_OK;
}

TG_HD static int tr_tick_player_update_dyes(tg_sim_t *sim, int32_t slot)
{
    /* Presentation (dye shaders); the arena keeps no dye state. */
    (void)sim;
    (void)slot;
    return TG_OK;
}

/* Player.UpdateBuffs Player.cs:8117 (buffs.c tr_tick_player_update_buffs
 * and the debuffs.c arms) for the arena's buffs. */
TG_HD static int tr_tick_player_update_buffs(tg_sim_t *sim, int32_t slot)
{
    tg_player_t *p = &sim->players[slot];
    int32_t j;
    const int32_t cap = (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0]));
    if (p->soul_drain > 0 && p->who_am_i == sim->world.my_player)
        return TG_UNPORTED(sim, 8124); /* AddBuff(151) */
    if (sim->world.dont_starve_world)
        return TG_UNPORTED(sim, 8127);
    for (j = 0; j < cap; j++) {
        if (p->buff_type[j] <= 0 || p->buff_time[j] <= 0)
            continue;
        if (!tg_buff_arena(p->buff_type[j]))
            return TG_UNPORTED(sim, 8140);
        if (p->who_am_i == sim->world.my_player)
            p->buff_time[j]--;
        switch (p->buff_type[j]) {
        case 13: /* Battle Player.cs:8217 */
            p->enemy_spawns = 1;
            break;
        case 146: /* Happy! Player.cs:9055 */
            p->move_speed += 0.1f;
            p->move_speed *= 1.1f;
            p->sunflower = 1;
            break;
        case 158: /* Star in a Bottle Player.cs:8150 */
            p->mana_regen_delay_bonus += 0.5f;
            p->mana_regen_bonus += 10;
            break;
        case 215: /* Bast Defense Player.cs:8288: defense.c tr_player_defense_add(5) */
            sim->player_defense[0].positive += 5;
            break;
        default: /* 86 87 89 157 350: no UpdateBuffs arm */
            break;
        }
    }
    /* UpdateHungerBuffs Player.cs:9886: no fed state. */
    if (p->who_am_i == sim->world.my_player && p->luck_potion != p->old_luck_potion) {
        p->luck_needs_sync = 1;
        p->old_luck_potion = p->luck_potion;
    }
    return TG_OK;
}

TG_HD static int tr_tick_player_reset_visible_accessories(tg_sim_t *sim, int32_t slot)
{
    (void)sim;
    (void)slot;
    return TG_OK; /* presentation */
}

TG_HD static int tr_tick_player_update_visible_accessories(tg_sim_t *sim, int32_t slot)
{
    (void)sim;
    (void)slot;
    return TG_OK; /* presentation */
}

TG_HD static int tr_tick_player_update_equips(tg_sim_t *sim, int32_t slot)
{
    (void)sim;
    (void)slot;
    return TG_OK; /* constant on the arena loadout, see above */
}

TG_HD static int tr_tick_player_update_armor_sets(tg_sim_t *sim, int32_t slot)
{
    (void)sim;
    (void)slot;
    return TG_OK; /* no armor on the arena loadout */
}

TG_HD static int tr_tick_player_update_dead(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20524); /* the episode ends on death */
}

/* ---- Collision queries (collision_query.c) --------------------------------
 * collision_query.c keeps the active query in a file static (s_cq), which a
 * GPU thread cannot share, so the one query the arena path runs,
 * DrownCollision, is ported here with the query passed down. The others
 * are only reached on paths the arena does not take. */
TG_HD static void tr_collision_query_init(tr_collision_query_t *cq, const tr_world_t *world)
{
    /* collision_query.c 179, verbatim. */
    cq->world = world;
    cq->max_tiles_x = (world != NULL) ? world->width : 0;
    cq->max_tiles_y = (world != NULL) ? world->height : 0;
    cq->up = 0;
    cq->down = 0;
    cq->players = NULL;
    cq->player_count = 0;
    cq->npcs = NULL;
    cq->npc_count = 0;
    cq->tile_solid = NULL;
    cq->tile_solid_len = 0;
    cq->tile_solid_top = NULL;
    cq->tile_solid_top_len = 0;
}

/* Collision.DrownCollision, collision_query.c 765 (s_cq = cq inlined into
 * the table reads; the arena caller, water.c init_drown_query, always
 * passes the live tileSolid tables). */
TG_HD static int tr_collision_drown_collision(const tr_collision_query_t *cq, float x, float y,
                                              int32_t width, int32_t height, float grav_dir,
                                              int include_slopes, int *out)
{
    int32_t num = 10;
    int32_t num2 = 12;
    float vec_x;
    float vec_y;
    int32_t value, value2, value3, value4, num3, max_x_m1, max_y_m1, num4, i, j;

    if (cq == NULL || cq->world == NULL || out == NULL || cq->tile_solid == NULL
        || cq->tile_solid_top == NULL)
        return TR_CQ_THREW;
    vec_x = x + (float)(width / 2);
    vec_y = y + (float)(height / 2);
    if (num > width)
        num = width;
    if (num2 > height)
        num2 = height;
    vec_x = vec_x - (float)(num / 2);
    vec_y = y + -2.0f;
    if (grav_dir == -1.0f)
        vec_y += (float)(int32_t)((uint32_t)(height / 2) - 6u);
    value = (int32_t)((uint32_t)tr_f32_to_i32(x / 16.0f) - 1u);
    value2 = (int32_t)((uint32_t)tr_f32_to_i32((x + (float)width) / 16.0f) + 2u);
    value3 = (int32_t)((uint32_t)tr_f32_to_i32(y / 16.0f) - 1u);
    value4 = (int32_t)((uint32_t)tr_f32_to_i32((y + (float)height) / 16.0f) + 2u);
    max_x_m1 = (int32_t)((uint32_t)cq->max_tiles_x - 1u);
    max_y_m1 = (int32_t)((uint32_t)cq->max_tiles_y - 1u);
    num3 = value > max_x_m1 ? max_x_m1 : (value < 0 ? 0 : value);
    value2 = value2 > max_x_m1 ? max_x_m1 : (value2 < 0 ? 0 : value2);
    value3 = value3 > max_y_m1 ? max_y_m1 : (value3 < 0 ? 0 : value3);
    value4 = value4 > max_y_m1 ? max_y_m1 : (value4 < 0 ? 0 : value4);
    num4 = (grav_dir == 1.0f) ? value3 : (int32_t)((uint32_t)value4 - 1u);
    for (i = num3; i < value2; i++) {
        for (j = value3; j < value4; j++) {
            size_t id;
            uint8_t amount;
            uint8_t ltype;
            int allow;
            float vector2_x;
            float vector2_y;
            int32_t num5;
            float num6;
            if (i < 0 || j < 0 || i >= cq->max_tiles_x || j >= cq->max_tiles_y)
                return TR_CQ_THREW;
            id = tr_tile_id(cq->world, i, j);
            amount = tg_rd_liquid(cq->world, id).amount;
            if (amount == 0)
                continue;
            ltype = (uint8_t)(tg_rd_liquid(cq->world, id).flags & TR_LIQUID_TYPE_MASK);
            if (ltype == 1u || ltype == 3u) /* lava, shimmer */
                continue;
            allow = 1;
            if (j == num4) {
                int active = (tg_rd_state(cq->world, id).bits & TR_STATE_ACTIVE) != 0;
                int32_t type = (int32_t)tg_rd_tile_type(cq->world, id);
                uint32_t bits = tg_rd_state(cq->world, id).bits;
                int block = (bits & TR_STATE_HALF_BLOCK) ? 1
                    : (((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT) > 0
                       ? (int)(((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT) + 1) : 0);
                int solid;
                int solid_top;
                if (type < 0 || type >= cq->tile_solid_len || type >= cq->tile_solid_top_len)
                    return TR_CQ_THREW;
                solid = cq->tile_solid[type] != 0;
                solid_top = cq->tile_solid_top[type] != 0;
                if (active && solid && !solid_top && !(include_slopes && block != 0))
                    allow = 0;
            }
            if (!allow)
                continue;
            vector2_x = (float)(int32_t)((uint32_t)i * 16u);
            vector2_y = (float)(int32_t)((uint32_t)j * 16u);
            num5 = 16;
            num6 = (float)(256 - (int)amount);
            num6 /= 32.0f;
            vector2_y += num6 * 2.0f;
            num5 = (int32_t)((uint32_t)num5 - (uint32_t)tr_f32_to_i32(num6 * 2.0f));
            if (vec_x + (float)num > vector2_x && vec_x < vector2_x + 16.0f
                && vec_y + (float)num2 > vector2_y && vec_y < vector2_y + (float)num5) {
                *out = 1;
                return TR_CQ_OK;
            }
        }
    }
    *out = 0;
    return TR_CQ_OK;
}

TG_HD static int tr_collision_can_hit(const tr_collision_query_t *cq, float x1, float y1,
                                      int32_t w1, int32_t h1, float x2, float y2, int32_t w2,
                                      int32_t h2)
{
    (void)cq; (void)x1; (void)y1; (void)w1; (void)h1; (void)x2; (void)y2; (void)w2; (void)h2;
    return -1; /* not on the arena path; callers treat it as a throw */
}
TG_HD static int tr_collision_can_hit_line(const tr_collision_query_t *cq, float x1, float y1,
                                           int32_t w1, int32_t h1, float x2, float y2,
                                           int32_t w2, int32_t h2)
{
    (void)cq; (void)x1; (void)y1; (void)w1; (void)h1; (void)x2; (void)y2; (void)w2; (void)h2;
    return -1;
}
TG_HD static int tr_collision_empty_tile(const tr_collision_query_t *cq, int32_t i, int32_t j,
                                         int ignore_tiles, int *out)
{
    (void)cq; (void)i; (void)j; (void)ignore_tiles; (void)out;
    return TR_CQ_THREW;
}

/* ---- the slim's own item check and pickups ------------------------------- */
TG_HD static inline int tr_tick_player_item_check(tg_sim_t *sim, int32_t slot)
{
    return tg_item_check(sim, slot);
}

TG_HD static inline int tr_tick_player_grab_items(tg_sim_t *sim, int32_t slot)
{
    return tg_grab_items(sim, slot);
}

/* Recipe.FindRecipes: the UI recipe list only. */
TG_HD static inline int tr_recipe_find_recipes(tg_sim_t *sim, tg_player_t *p)
{
    (void)sim;
    (void)p;
    return TG_OK;
}

/* Quick heal / mana / buff and the drop-item key come from tape keys
 * (film_quick_keys) the arena never sets. */
TG_HD static int tr_tick_player_quick_heal(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20564);
}
TG_HD static int tr_tick_player_quick_mana(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20565);
}
TG_HD static int tr_tick_player_quick_buff(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20566);
}
TG_HD static int tr_tick_player_drop_item_check(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20600);
}

/* String pool (GivenName, chat text, set bonus): not in the slim sim. */
TG_HD static inline int tr_tick_sim_intern(tg_sim_t *sim, const char *s, int32_t n, int32_t *out)
{
    (void)sim;
    (void)s;
    (void)n;
    (void)out;
    return TG_OK;
}

TG_HD static inline int tr_tick_sim_intern_empty(tg_sim_t *sim, int32_t *slot)
{
    (void)sim;
    (void)slot;
    return TG_OK;
}

/* biomes.c tr_scene_env_get: the skipped SceneMetrics environment values
 * of the last persisted scan (tg_scene_lighting_step). */
typedef struct {
    int32_t water_candle;
    int32_t peace_candle;
    int32_t shadow_candle;
    int has_campfire;
    int has_cat_bast;
    int has_heart_lantern;
    int has_star_in_bottle;
    int32_t evil_tiles, blood_tiles, jungle_tiles, mushroom_tiles, holy_tiles;
} tr_scene_env_t;

TG_HD static int tr_scene_env_get(const tg_sim_t *sim, tr_scene_env_t *out)
{
    memset(out, 0, sizeof(*out));
    if (!sim->tgs_scene_valid)
        return 0;
    out->water_candle = sim->tgs_scene.water_candle;
    out->peace_candle = sim->tgs_scene.peace_candle;
    out->shadow_candle = sim->tgs_scene.shadow_candle;
    out->has_campfire = sim->tgs_scene.has_campfire;
    out->has_cat_bast = sim->tgs_scene.has_cat_bast;
    out->has_heart_lantern = sim->tgs_scene.has_heart_lantern;
    out->has_star_in_bottle = sim->tgs_scene.has_star_in_bottle;
    out->evil_tiles = sim->tgs_scene.evil_tiles;
    out->blood_tiles = sim->tgs_scene.blood_tiles;
    out->jungle_tiles = sim->tgs_scene.jungle_tiles;
    out->mushroom_tiles = sim->tgs_scene.mushroom_tiles;
    out->holy_tiles = sim->tgs_scene.holy_tiles;
    return 1;
}

/* ---- world edits and other entities: never reached on the arena path ---- */
TG_HD static inline void tr_tick_mark_tile_dirty(void *ck, int32_t x, int32_t y)
{
    (void)ck;
    (void)x;
    (void)y;
}
TG_HD static int tr_tick_tile_frame_ex(tg_sim_t *sim, int32_t i, int32_t j, int reset)
{
    (void)i;
    (void)j;
    (void)reset;
    return TG_UNPORTED(sim, 1);
}
TG_HD static int tr_tick_kill_tile(tg_sim_t *sim, int32_t i, int32_t j)
{
    (void)i;
    (void)j;
    return TG_UNPORTED(sim, 2);
}
TG_HD static int tr_wiring_hit_switch(tg_sim_t *sim, int32_t i, int32_t j)
{
    (void)i;
    (void)j;
    return TG_UNPORTED(sim, 3);
}
TG_HD static int tr_mount_dismount(tg_sim_t *sim, tg_player_t *p)
{
    (void)p;
    return TG_UNPORTED(sim, 6);
}

/* combat.c dust and gore helpers on the slim pool (statelog 0091/0092
 * callers). A culled dust's writes land on the dummy (presentation); its
 * scale reads 0. Gore velocity is presentation (arena_combat.h tg_gore_new). */
TG_HD static int tr_npc_dust_add_position(tg_sim_t *sim, int32_t slot, float ax, float ay)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    if (d) {
        d->px += ax;
        d->py += ay;
    }
    return TG_OK;
}
TG_HD static float tr_npc_dust_get_scale(tg_sim_t *sim, int32_t slot)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    return d ? d->scale : 0.0f;
}
TG_HD static int tr_npc_gore_new_flask(tg_sim_t *sim, float x, float y, int32_t type, float dvx, float dvy)
{
    (void)dvx; (void)dvy;
    return tg_gore_new(sim, x, y, type);
}
TG_HD static int tr_npc_gore_new_muladd(tg_sim_t *sim, float x, float y, int32_t type, float mul, float dvx,
                                        float dvy)
{
    (void)mul; (void)dvx; (void)dvy;
    return tg_gore_new(sim, x, y, type);
}
/* chest.c: Main.chest lookups; the arena has no chests in reach. */
TG_HD static int tr_player_chest_xy(tg_sim_t *sim, int32_t index, int32_t *x, int32_t *y)
{
    (void)index; (void)x; (void)y;
    return TG_UNPORTED(sim, 990300u);
}
TG_HD static int tr_player_big_mimic_check(tg_sim_t *sim, int32_t x, int32_t y, int *summon)
{
    (void)x; (void)y; (void)summon;
    return TG_UNPORTED(sim, 990301u);
}

/* tick_worldgen.c tile digest marks (the slim keeps no tile digests). */
TG_HD static inline void tr_tick_dirty_bind(tg_sim_t *sim) { (void)sim; }
TG_HD static inline void tr_tick_dirty_unbind(void) {}
TG_HD static inline void tr_tick_dirty_xy(int32_t x, int32_t y) { (void)x; (void)y; }
/* Tile interactions under the cursor (door.c callees): containers, beds
 * and the Lihzahrd altar set cursor icons on hover and open on use; the
 * arena fails closed when the cursor tile is one of them. */
TG_HD static int tg_cursor_tile_is(const tg_sim_t *sim, int32_t x, int32_t y, int a, int b, int c)
{
    const tr_world_t *w = &sim->tiles.world;
    size_t id;
    uint16_t t;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    if (!(tg_rd_state(w, id).bits & TR_STATE_ACTIVE))
        return 0;
    t = tg_rd_tile_type(w, id);
    return t == a || t == b || t == c;
}
TG_HD static int tr_player_chest_mouse_over(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y)
{
    (void)p;
    return tg_cursor_tile_is(sim, x, y, 21, 467, 21) ? TG_UNPORTED(sim, 27460) : TG_OK;
}
TG_HD static int tr_player_bed_mouse_over(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y)
{
    (void)p;
    return tg_cursor_tile_is(sim, x, y, 79, 79, 79) ? TG_UNPORTED(sim, 27480) : TG_OK;
}
TG_HD static int tr_player_altar_mouse_over(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y)
{
    (void)p;
    return tg_cursor_tile_is(sim, x, y, 237, 237, 237) ? TG_UNPORTED(sim, 28417) : TG_OK;
}
TG_HD static int tr_player_chest_check_long(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y)
{
    (void)p; (void)x; (void)y;
    return TG_UNPORTED(sim, 25920);
}
TG_HD static int tr_player_chest_tile_use(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y,
                                          int *flag2)
{
    (void)p; (void)x; (void)y; (void)flag2;
    return TG_UNPORTED(sim, 26600);
}
TG_HD static int tr_player_bed_tile_use(tg_sim_t *sim, tg_player_t *p, int32_t slot, int32_t x,
                                        int32_t y, int *flag2)
{
    (void)p; (void)slot; (void)x; (void)y; (void)flag2;
    return TG_UNPORTED(sim, 26601);
}
TG_HD static int tr_player_altar_tile_use(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y,
                                          int *flag2)
{
    (void)p; (void)x; (void)y; (void)flag2;
    return TG_UNPORTED(sim, 26602);
}

/* Thorns / cactus damage back to the NPC (hurt.c apply_damage_to_npc):
 * the arena player has neither. */
TG_HD static int apply_damage_to_npc(tg_sim_t *sim, tg_player_t *p, tg_npc_t *npc,
                                     int32_t npc_slot, int32_t damage, float knockback,
                                     int32_t direction)
{
    (void)p; (void)npc; (void)npc_slot; (void)damage; (void)knockback; (void)direction;
    return TG_UNPORTED(sim, 17262);
}

/* Dash hits on NPCs (dash.c apply_damage_to_npc): no dash on the loadout. */
TG_HD static int apply_damage_to_npc(tg_sim_t *sim, tg_player_t *p, tg_npc_t *npc,
                                     int32_t npc_slot, int32_t raw_damage, float knockback,
                                     int32_t hit_dir, int crit)
{
    (void)p; (void)npc; (void)npc_slot; (void)raw_damage; (void)knockback; (void)hit_dir;
    (void)crit;
    return TG_UNPORTED(sim, 17880);
}

/* dash.c collections_array: a checkpoint collections lookup (empty tree). */
TG_HD static tr_ck_value_t *collections_array(tg_sim_t *sim, const char *name)
{
    (void)sim;
    (void)name;
    return NULL;
}

/* Player.TileInteractionsUse Player.cs:25984 (door.c tile_interactions_use):
 * only reached with controlUseTile, which the arena never presses. */
TG_HD static int tile_interactions_use(tg_sim_t *sim, tg_player_t *p, int32_t slot, int32_t my_x,
                                       int32_t my_y)
{
    (void)slot;
    (void)my_x;
    (void)my_y;
    if (p->owned_projectile_counts[651] > 0)
        return TG_OK;
    if (!p->tile_interact_attempted)
        return TG_OK;
    return TG_UNPORTED(sim, 25984);
}

/* Collision.SwitchTiles Collision.cs:2250 (pressure_plate.c
 * tr_world_switch_tiles) for the player: the same tile rectangle; a
 * pressure plate or switch in it fails closed (wiring is not ported). */
TG_HD static int tr_world_switch_tiles(tg_sim_t *sim, tr_tick_vec2_t pos, int32_t width,
                                       int32_t height, tr_tick_vec2_t old_pos, int32_t obj_type)
{
    const tr_world_t *w = &sim->tiles.world;
    int32_t num = tr_f32_to_i32(pos.x / 16.0f) - 1;
    int32_t num2 = tr_f32_to_i32((pos.x + (float)width) / 16.0f) + 2;
    int32_t num3 = tr_f32_to_i32(pos.y / 16.0f) - 1;
    int32_t num4 = tr_f32_to_i32((pos.y + (float)height) / 16.0f) + 2;
    int32_t i;
    int32_t j;
    (void)old_pos;
    (void)obj_type;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            size_t id;
            int32_t type;
            int32_t plate;
            if (i >= w->width || j >= w->height)
                continue;
            id = tr_tile_id(w, i, j);
            type = (int32_t)tg_rd_tile_type(w, id);
            plate = tr_tile_sets_pressure_plate(type);
            if (!(tg_rd_state(w, id).bits & TR_STATE_ACTIVE)
                || ((plate == -1 || plate == -3) && type != 210 && type != 443))
                continue;
            return TG_UNPORTED(sim, 2275);
        }
    }
    return TG_OK;
}

/* touch.c store_touched_tiles writes Player.TouchedTiles into the
 * checkpoint tree; the only arena reader is TryBouncingBlocks
 * (update_touching_and_bounce below), so the slim keeps whether any
 * touched tile is bouncy. pts is touch.c's {x, y} int32 pair list. */
TG_HD static int store_touched_tiles(tg_sim_t *sim, int32_t slot, const void *pts, int32_t n)
{
    const int32_t *xy = (const int32_t *)pts;
    const tr_world_t *w = &sim->tiles.world;
    int32_t k;
    (void)slot;
    sim->tgs_touched_bouncy = 0;
    for (k = 0; k < n; k++) {
        int32_t tx = xy[2 * k];
        int32_t ty = xy[2 * k + 1];
        size_t id;
        uint16_t type;
        if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
            continue;
        id = tr_tile_id(w, tx, ty);
        type = tg_rd_tile_type(w, id);
        if ((tg_rd_state(w, id).bits & TR_STATE_ACTIVE) && !(tg_rd_state(w, id).bits & TR_STATE_ACTUATED)
            && type < 699 && sim->world.tile_bouncy[type])
            sim->tgs_touched_bouncy = 1;
    }
    return TG_OK;
}

/* Player.KillMe Player.cs:32033. The arena episode ends on the tick the
 * player dies, and nothing after KillMe reaches the policy, so the slim
 * records the death (dead, statLife 0) and stops; parity compares that
 * tick's player life and death flag only (parity.c). */
TG_HD static int tr_player_kill_me(tg_sim_t *sim, int32_t slot, int hit_direction)
{
    tg_player_t *p = &sim->players[slot];
    (void)hit_direction;
    if (p->creative_god_mode || p->dead)
        return TG_OK;
    p->dead = 1;
    p->stat_life = 0;
    return TG_OK;
}

/* Defined after the lift (they call lifted helpers). */
namespace tgl_lava_honey {
TG_HD static int splash_particles(tg_sim_t *sim, float x, float y, int32_t width, int32_t height,
                                  int32_t type, int loops, float dy, int scale_assign,
                                  float scale_value, int set_alpha, int shimmer,
                                  uint32_t shimmer_site);
}
/* Player.GetAdjustedItemScale Player.cs 35517 (item_check.c
 * tr_player_adjusted_item_scale): meleeScaleGlove comes from an accessory,
 * and the arena loadout has none (equips are constant, see above). */
TG_HD static inline float tr_player_adjusted_item_scale(const tg_player_t *p, const tg_item_t *it)
{
    (void)p;
    return it->scale;
}

/* ---- the 0083 client frame (client_frame.c, client_frame_world.c) ------- */

#define tr_tick_world_t tg_world_t
#define tr_rng_stream_t tg_rng_t
#define tr_client_frame_t tg_client_t
#define tr_tick_sim tg_sim_s /* struct tr_tick_sim in client_frame.h prototypes */
#ifndef TERRARIA_CLIENT_FRAME_H
enum {
    TR_CLIENT_SCREEN_WIDTH = 1152,
    TR_CLIENT_SCREEN_HEIGHT = 864
};
enum {
    TR_LIGHT_MINIMAP_UPDATE = 0,
    TR_LIGHT_EXPORT_METRICS = 1,
    TR_LIGHT_SCAN = 2,
    TR_LIGHT_BLUR = 3
};
#endif

/* The cursor text intern (client_frame.c) tests the string pool, which
 * the slim does not keep: with no strings the test is true before it
 * reads a length, and the intern stub above leaves the index alone. */
#define TG_STR_N_NONE 0
#define tg_str_len_none ((const int32_t *)0)

/* SceneMetrics.ScanAndExportToMain in the ExportMetrics lighting state. */
TG_HD static inline int tr_scene_metrics_lighting_step(tg_sim_t *sim)
{
    return tg_scene_lighting_step(sim);
}

/* Liquid's static work fields (world_update_priv.h wu_work_*): the client
 * frame's quality block sets Liquid.cycles and curMaxLiquid, which only
 * Liquid.UpdateLiquid reads; the slim treats liquid as frozen
 * (arena_phase_world.h tg_phase_world), so they are not kept. */
#ifndef TR_WU_FLD_MAX_LIQUID
enum {
    TR_WU_FLD_CUR_MAX = 2,
    TR_WU_FLD_CYCLES = 3,
    TR_WU_FLD_MAX_LIQUID = 4,
    TR_WU_FLD_QUICK_SETTLE = 10
};
#endif
TG_HD static inline int32_t wu_work_i32(tg_sim_t *sim, int idx)
{
    (void)sim;
    (void)idx;
    return 0;
}
TG_HD static inline int wu_work_bool(tg_sim_t *sim, int idx)
{
    (void)sim;
    (void)idx;
    return 0;
}
TG_HD static inline int wu_set_work_i32(tg_sim_t *sim, int idx, int32_t x)
{
    (void)sim;
    (void)idx;
    (void)x;
    return 0;
}

/* The light map (oracle strips 0088/0089, src/tick/light.c): the scan, blur
 * and present at the lighting counter's phases and the light sources. Only
 * the pixel observation (arena_obs_px.h) and dust colour arms the slim pool
 * does not port read it, so a training build keeps none of it (no-ops
 * below); a TG_LIGHT_OBS build lifts light.c and keeps sim->light (about
 * 0.5 MB per env), checked against the real map by parity.c. */
#ifndef TG_LIGHT_OBS
TG_HD static inline void tr_light_reset(tg_sim_t *sim) { (void)sim; }
TG_HD static inline int tr_light_scan(tg_sim_t *sim, int32_t x, int32_t y, int32_t w, int32_t h)
{
    (void)sim; (void)x; (void)y; (void)w; (void)h;
    return TG_OK;
}
TG_HD static inline int tr_light_blur_present(tg_sim_t *sim) { (void)sim; return TG_OK; }
TG_HD static inline void tr_light_update_global_brightness(tg_sim_t *sim) { (void)sim; }
#else
/* TG_LIGHT_OBS: light.c is lifted in two parts (arena_player_gen.inc,
 * gen_device.py): the per-frame lights, decays and blur on the slim
 * tg_light_t, and the tile scan on a recorded Scan state. The engine's
 * states and the reads are arena_light.h. */
typedef tg_light_t tr_light_t;
#define TR_LIGHT_CAP_PER_FRAME TG_LIGHT_LIGHTS
/* light.h tr_light_map_t with the colour and mask arrays as pointers (the
 * observation's scratch); the lifted blur indexes them the same way. */
typedef struct {
    tr_light_vec3_t *colors;
    uint8_t *mask;
    int32_t width, height;
    int32_t non_visible_padding;
    float decay_air, decay_solid;
    tr_light_vec3_t decay_water, decay_honey;
    tr_fast_random_t random;
} tr_light_map_t;
TG_HD static inline void tr_light_reset(tg_sim_t *sim);
TG_HD static inline int tr_light_scan(tg_sim_t *sim, int32_t x, int32_t y, int32_t w, int32_t h);
TG_HD static inline int tr_light_blur_present(tg_sim_t *sim);
/* Its world accessors (world_update_priv.h) and the light_log statelog
 * hooks: */
TG_HD static inline const tr_world_t *wu_wc(const tg_sim_t *sim) { return &sim->tiles.world; }
TG_HD static inline int wu_in_world(const tr_world_t *w, int32_t x, int32_t y, int32_t fluff)
{
    if (!w)
        return 0;
    if (x < fluff || y < fluff)
        return 0;
    return !(x >= w->width - fluff || y >= w->height - fluff);
}
TG_HD static inline uint8_t wu_liq(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return tg_rd_liquid(w, tr_tile_id(w, x, y)).amount;
}
namespace tgl_light {
TG_HD static inline int light_log_map(tg_sim_t *sim, char stage, const tr_client_rect_t *a,
                                      const tr_light_map_t *m, int with_mask)
{
    (void)sim; (void)stage; (void)a; (void)m; (void)with_mask;
    return TG_OK;
}
TG_HD static inline int light_log_lights(tg_sim_t *sim) { (void)sim; return TG_OK; }
}
#endif
TG_HD static inline int tr_light_log_scan(tg_sim_t *sim) { (void)sim; return TG_OK; }
TG_HD static inline int tr_light_log_present(tg_sim_t *sim) { (void)sim; return TG_OK; }

namespace tgl_client_frame {

/* Main.cs:14756-14758 tile and wall animation: Main.tileFrame /
 * wallFrame on the animation stream, presentation for the arena. */
TG_HD static inline void animate_walls(tg_world_t *w) { (void)w; }
TG_HD static inline void animate_tiles(tg_world_t *w, uint8_t *anim)
{
    (void)w;
    (void)anim;
}
}

/* combat.c tr_npc_dust_new / tr_npc_dust_scale_velocity on the slim pool
 * (color and alpha are presentation). */
TG_HD static int tr_npc_dust_new(tg_sim_t *sim, float x, float y, int32_t width, int32_t height,
                                 int32_t type, float speed_x, float speed_y, int32_t alpha,
                                 uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca, float scale,
                                 int32_t *out_slot)
{
    (void)cr; (void)cg; (void)cb; (void)ca;
    return tg_dust_new(sim, x, y, width, height, type, speed_x, speed_y, alpha, scale, out_slot);
}

TG_HD static int tr_npc_dust_scale_velocity(tg_sim_t *sim, int32_t slot, float mx, float my)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    (void)sim;
    if (d) {
        d->vx *= mx;
        d->vy *= my;
    }
    return TG_OK;
}

/* combat.c Main.dust field writes on a NewDust slot (the culled dummy's are
 * presentation). The slim pool keeps position, velocity, scale and
 * noGravity; noLight / noLightEmittence are lighting presentation; a
 * nonzero fadeIn or another field fails closed on a live slot. */
TG_HD static int tr_npc_dust_set_bool(tg_sim_t *sim, int32_t slot, const char *name, int v)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    if (!d)
        return TG_OK;
    if (!tg_strcmp(name, "noGravity"))
        d->no_gravity = (uint8_t)(v != 0);
    else if (tg_strcmp(name, "noLight") && tg_strcmp(name, "noLightEmittence"))
        return TG_UNPORTED(sim, 165);
    return TG_OK;
}

TG_HD static int tr_npc_dust_set_f32(tg_sim_t *sim, int32_t slot, const char *name, float v)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    if (!d)
        return TG_OK;
    if (!tg_strcmp(name, "scale"))
        d->scale = v;
    else if (!tg_strcmp(name, "fadeIn") && v == 0.0f)
        ;
    else
        return TG_UNPORTED(sim, 166);
    return TG_OK;
}

TG_HD static int tr_npc_dust_set_vec2(tg_sim_t *sim, int32_t slot, const char *name, float x, float y)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    if (!d)
        return TG_OK;
    if (!tg_strcmp(name, "position")) {
        d->px = x;
        d->py = y;
    } else if (!tg_strcmp(name, "velocity")) {
        d->vx = x;
        d->vy = y;
    } else {
        return TG_UNPORTED(sim, 167);
    }
    return TG_OK;
}

TG_HD static int tr_npc_dust_add_velocity(tg_sim_t *sim, int32_t slot, float ax, float ay)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    if (d) {
        d->vx += ax;
        d->vy += ay;
    }
    return TG_OK;
}

#ifndef TG_LIGHT_OBS
/* Lighting.AddLight (light.c): the light map is presentation here. */
TG_HD static inline int tr_light_add(tg_sim_t *sim, int32_t i, int32_t j, float r, float g, float b)
{
    (void)sim; (void)i; (void)j; (void)r; (void)g; (void)b;
    return TG_OK;
}
TG_HD static inline int tr_light_add_pos(tg_sim_t *sim, float px, float py, float r, float g, float b)
{
    (void)sim; (void)px; (void)py; (void)r; (void)g; (void)b;
    return TG_OK;
}
TG_HD static inline int tr_light_add_torch(tg_sim_t *sim, int32_t i, int32_t j, int32_t t, float a)
{
    (void)sim; (void)i; (void)j; (void)t; (void)a;
    return TG_OK;
}
TG_HD static inline void tr_light_torch_color(const tg_sim_t *sim, int32_t id, float *r, float *g,
                                              float *b)
{
    (void)sim; (void)id;
    *r = *g = *b = 0.0f;
}
#else
namespace tgl_light {
TG_HD static int tr_light_add(tg_sim_t *sim, int32_t i, int32_t j, float r, float g, float b);
TG_HD static int tr_light_add_pos(tg_sim_t *sim, float px, float py, float r, float g, float b);
TG_HD static int tr_light_add_torch(tg_sim_t *sim, int32_t i, int32_t j, int32_t torch_id,
                                    float amount);
TG_HD static void tr_light_torch_color(const tg_sim_t *sim, int32_t id, float *r, float *g,
                                       float *b);
}
using tgl_light::tr_light_add;
using tgl_light::tr_light_add_pos;
using tgl_light::tr_light_add_torch;
using tgl_light::tr_light_torch_color;
#endif

/* hurt.c tr_player_dust_new on the slim pool. */
TG_HD static int tr_player_dust_new(tg_sim_t *sim, tr_tick_vec2_t pos, int32_t width, int32_t height,
                                    int32_t type, float speed_x, float speed_y, int32_t alpha,
                                    float scale, int32_t *out_slot)
{
    return tg_dust_new(sim, pos.x, pos.y, width, height, type, speed_x, speed_y, alpha, scale,
                       out_slot);
}

/* terraria/player/defense.h (header-only reads of sim->player_defense). */
TG_HD static inline int32_t tr_player_stat_defense(const tg_sim_t *sim, const tg_player_t *p)
{
    float v = ((float)sim->player_defense[0].positive
               * (1.0f + sim->player_defense[0].additive_bonus)
               - (float)sim->player_defense[0].negative)
        * sim->player_defense[0].final_multiplier;
    int32_t out = (int32_t)nearbyint((double)v);
    (void)p;
    return out < 0 ? 0 : out;
}

TG_HD static inline float tr_player_defense_effectiveness(const tg_sim_t *sim, const tg_player_t *p)
{
    (void)p;
    return sim->player_defense[0].effectiveness;
}

/* hurt.c dust_new (Dust.NewDust, Player.Hurt's blood and the dodge
 * puffs) on the slim pool; alpha is presentation. */
namespace tgl_hurt {
TG_HD static int dust_new(tg_sim_t *sim, tr_tick_vec2_t pos, int32_t width, int32_t height,
                          int32_t type, float speed_x, float speed_y, int32_t alpha, float scale,
                          int32_t *out_slot)
{
    return tg_dust_new(sim, pos.x, pos.y, width, height, type, speed_x, speed_y, alpha, scale,
                       out_slot);
}
}

namespace tgl_player_update_full {
TG_HD static int update_touching_and_bounce(tg_sim_t *sim, tg_player_t *p, int32_t i,
                                            int falling);
TG_HD static int step_conveyor_belt(tg_sim_t *sim, tg_player_t *p);
TG_HD static int make_floor_dust(tg_sim_t *sim, tg_player_t *p, int falling, int32_t type);
TG_HD static int movement_cache_copy_from(tg_sim_t *sim, tg_player_t *p);
TG_HD static int movement_cache_paste_into(tg_sim_t *sim, tg_player_t *p);
/* Player.QuickGrapple Player.cs:4398 (player_update_full.c quick_grapple):
 * the hook key, which the arena never presses. */
TG_HD static int quick_grapple(tg_sim_t *sim, tg_player_t *p)
{
    (void)p;
    return TG_UNPORTED(sim, 4398);
}
}

/* Player.ClearGrapplingBlacklist Player.cs:4342 (player_update_full.c):
 * the HashSet lives in the checkpoint tree (empty here); its count field is
 * kept. */
TG_HD static void tr_player_grapple_blacklist_clear(tg_sim_t *sim, tg_player_t *p)
{
    (void)sim;
    p->black_listed_tile_coords_for_grappling = 0;
}

#include "arena_wg.h"
#include "arena_player_gen.inc"

/* ---- dust collision tests (arena_dust.h) ----------------------------------- */

/* dust_update.c solid_coll: Collision.SolidCollision on a fresh context. */
TG_HD static int tg_dust_solid_coll(tg_sim_t *sim, float x, float y, int32_t w, int32_t h)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->tiles.world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = x;
    pos.y = y;
    return tr_collision_solid_collision(&ctx, pos, w, h);
}

/* dust_update.c wet_coll: tile_collision.c tr_tick_wet_collision (lifted;
 * it also stores the Collision wet statics). */
TG_HD static int tg_dust_wet_coll(tg_sim_t *sim, float x, float y, int32_t w, int32_t h)
{
    tr_vec2_t pos;
    pos.x = x;
    pos.y = y;
    return tr_tick_wet_collision(sim, pos, w, h);
}

/* ---- lava_honey.c splashes ------------------------------------------------ */

namespace tgl_lava_honey {

/* Player.cs:23116 splash loops (lava_honey.c splash_particles): NewDust on
 * the slim pool, then splash_write_slot's writes to the returned slot (the
 * culled dummy's are presentation). Shimmer colors fail closed. */
TG_HD static int splash_particles(tg_sim_t *sim, float x, float y, int32_t width, int32_t height,
                                  int32_t type, int loops, float dy, int scale_assign,
                                  float scale_value, int set_alpha, int shimmer,
                                  uint32_t shimmer_site)
{
    int i;
    (void)shimmer_site;
    if (shimmer)
        return TG_UNPORTED(sim, 23097);
    for (i = 0; i < loops; i++) {
        int32_t ds = TG_DUST_DUMMY;
        tg_dust_t *d;
        int rc = tg_dust_new(sim, x, y, width, height, type, 0.0f, 0.0f, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        d = tg_dust_at(sim, ds);
        if (!d)
            continue;
        d->vy -= dy;
        d->vx *= 2.5f;
        if (scale_assign)
            d->scale = scale_value;
        else
            d->scale *= scale_value;
        if (set_alpha)
            d->alpha = 100;
        d->no_gravity = 1;
    }
    return TR_TICK_OK;
}

}

/* ---- player_update_full.c pieces that write the checkpoint tree --------- */

namespace tgl_player_update_full {

/* Player.TryBouncingBlocks Player.cs:28661 and TryLandingOnDetonator 28649
 * after UpdateTouchingTiles (player_update_full.c update_touching_and_bounce;
 * TouchedTiles is kept as store_touched_tiles' bouncy flag). */
TG_HD static int update_touching_and_bounce(tg_sim_t *sim, tg_player_t *p, int32_t i,
                                            int falling)
{
    int rc;
    rc = tr_tick_player_update_touching_tiles(sim, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (!p->wet && !p->shimmering && (p->velocity.y >= 5.0f || p->velocity.y <= -5.0f)
        && sim->tgs_touched_bouncy)
        return TG_UNPORTED(sim, 28679); /* TryBouncingBlocks bounce */
    (void)falling;
    if (p->who_am_i == sim->world.my_player && p->velocity.y >= 3.0f) {
        int32_t tx = tr_f32_to_i32((p->position.x + (float)p->width * 0.5f) / 16.0f);
        int32_t ty = tr_f32_to_i32((p->position.y + (float)p->height + 0.01f) / 16.0f);
        if (t_active(sim, tx, ty) && t_type(sim, tx, ty) == 411
            && t_frame_y(sim, tx, ty) == 0 && t_frame_x(sim, tx, ty) < 36)
            return TG_UNPORTED(sim, 28654); /* Wiring.HitSwitch */
    }
    return TR_TICK_OK;
}

/* Player.MakeFloorDust Player.cs:19864, walk-dust arm (player_update_full.c
 * make_floor_dust): Dust.NewDust (Player.cs:20006) through arena_dust.h,
 * then the writes to the returned slot. A culled call returns the dummy
 * slot 6000, whose writes are presentation; the draws happen either way. */
TG_HD static int make_floor_dust(tg_sim_t *sim, tg_player_t *p, int falling, int32_t type)
{
    int32_t num2 = falling ? 20 : 1;
    int32_t k;
    if (falling && type == 666)
        return fail_line(sim, "MakeFloorDust 666 falling Player.cs:19896");
    for (k = 0; k < num2; k++) {
        int flag2 = 1;
        int32_t num3 = 76;
        float num5;
        int32_t ds = TG_DUST_DUMMY;
        tg_dust_t dummy;
        tg_dust_t *d;
        int drc;
        if (type == 666)
            return fail_line(sim, "MakeFloorDust 666 paint Player.cs:19903");
        if (type == 53) num3 = 32;
        if (type == 189) num3 = 16;
        if (type == 0) num3 = 0;
        if (type == 123) num3 = 53;
        if (type == 57) num3 = 36;
        if (type == 112) num3 = 14;
        if (type == 234) num3 = 122;
        if (type == 116) num3 = 51;
        if (type == 196) num3 = 108;
        if (type == 193) num3 = 4;
        if (type == 195 || type == 199) num3 = 5;
        if (type == 197) num3 = 4;
        if (type == 229) num3 = 153;
        if (type == 371) num3 = 243;
        if (type == 460) num3 = 108;
        if (type == 25) num3 = 37;
        if (num3 == 32 && tr_rng_next_max(&sim->main_rand, 2, 19957u) == 0)
            flag2 = 0;
        if (num3 == 14 && tr_rng_next_max(&sim->main_rand, 2, 19960u) == 0)
            flag2 = 0;
        if (num3 == 51 && tr_rng_next_max(&sim->main_rand, 2, 19963u) == 0)
            flag2 = 0;
        if (num3 == 36 && tr_rng_next_max(&sim->main_rand, 2, 19966u) == 0)
            flag2 = 0;
        if (num3 == 0 && tr_rng_next_max(&sim->main_rand, 3, 19969u) != 0)
            flag2 = 0;
        if (num3 == 53 && tr_rng_next_max(&sim->main_rand, 3, 19973u) != 0)
            flag2 = 0;
        if (!falling) {
            float num4 = fabsf(p->velocity.x) / 3.0f;
            if ((float)tr_rng_next_max(&sim->main_rand, 100, 19990u) > num4 * 100.0f)
                flag2 = 0;
        }
        if (!flag2)
            continue;
        num5 = p->velocity.x;
        if (num5 > 6.0f)
            num5 = 6.0f;
        if (num5 < -6.0f)
            num5 = -6.0f;
        if (!(p->velocity.x != 0.0f || falling))
            continue;
        drc = tg_dust_new(sim, p->position.x, p->position.y + (float)p->height - 2.0f, p->width, 6,
                          num3, 0.0f, 0.0f, 50, 1.0f, &ds);
        if (drc != TR_TICK_OK)
            return drc;
        d = tg_dust_at(sim, ds);
        if (!d) {
            memset(&dummy, 0, sizeof(dummy));
            d = &dummy;
        }
        if (p->grav_dir == -1.0f)
            d->py -= (float)(p->height + 4);
        if (num3 == 76)
            d->scale += (float)tr_rng_next_max(&sim->main_rand, 3, 20012u) * 0.1f;
        if (num3 == 16 || num3 == 108 || num3 == 153)
            d->scale += (float)tr_rng_next_max(&sim->main_rand, 6, 20017u) * 0.1f;
        if (num3 == 37)
            d->scale += 0.25f;
        if (num3 == 5)
            d->scale += (float)tr_rng_next_range(&sim->main_rand, 2, 8, 20025u) * 0.1f;
        d->no_gravity = 1;
        if (num3 == 322)
            return fail_line(sim, "MakeFloorDust 322 Player.cs:20028");
        if (num2 > 1) {
            d->vx *= 1.2f;
            d->vy *= 0.8f;
            d->vy -= 1.0f;
            d->vx *= 0.8f;
            d->vy *= 0.8f;
            d->scale += (float)tr_rng_next_max(&sim->main_rand, 3, 20043u) * 0.1f;
            d->vx = (d->px - (p->position.x + (float)(p->width / 2))) * 0.2f;
            if (d->vy > 0.0f)
                d->vy *= -1.0f;
            d->vx += num5 * 0.3f;
        } else {
            d->vx *= 0.2f;
            d->vy *= 0.2f;
        }
        d->px -= num5 * 1.0f;
        if (p->grav_dir == -1.0f)
            d->vy *= -1.0f;
    }
    return TR_TICK_OK;
}

/* PlayerMovementAccsCache.CopyFrom / PasteInto PlayerMovementAccsCache.cs:24
 * and 48 (player_update_full.c movement_cache_copy_from / paste_into).
 * canJumpAgain lives in the checkpoint tree (empty here); it is only read
 * back when a mount blocks extra jumps, and no mount is ever active. */
TG_HD static int movement_cache_copy_from(tg_sim_t *sim, tg_player_t *p)
{
    tr_tick_player_movement_accs_cache_t *c = &p->movement_abilities_cache;
    (void)sim;
    if (c->ready_to_paste)
        return TR_TICK_OK;
    c->ready_to_paste = 1;
    c->mount_prevented_flight = 1;
    c->mount_prevented_extra_jumps = tr_mount_block_extra_jumps(p) ? 1 : 0;
    c->rocket_time = p->rocket_time;
    c->rocket_delay = p->rocket_delay;
    c->rocket_delay2 = p->rocket_delay2;
    c->wing_time = p->wing_time;
    return TR_TICK_OK;
}

TG_HD static int movement_cache_paste_into(tg_sim_t *sim, tg_player_t *p)
{
    tr_tick_player_movement_accs_cache_t *c = &p->movement_abilities_cache;
    if (!c->ready_to_paste)
        return TR_TICK_OK;
    c->ready_to_paste = 0;
    if (c->mount_prevented_flight) {
        p->rocket_time = c->rocket_time;
        p->rocket_delay = c->rocket_delay;
        p->rocket_delay2 = c->rocket_delay2;
        p->wing_time = c->wing_time;
    }
    if (c->mount_prevented_extra_jumps)
        return TG_UNPORTED(sim, 48);
    return TR_TICK_OK;
}

/* Collision.CheckAABBvLineCollision2 (player_update_full.c aabb_line2,
 * verbatim). */
TG_HD static int aabb_line2(float px, float py, float w, float h, tr_vec2_t a, tr_vec2_t b)
{
    float minx = px;
    float miny = py;
    float maxx = px + w;
    float maxy = py + h;
    float dx = b.x - a.x;
    float dy = b.y - a.y;
    float t0 = 0.0f;
    float t1 = 1.0f;
    float pp[4];
    float qq[4];
    int k;
    pp[0] = -dx; qq[0] = a.x - minx;
    pp[1] = dx;  qq[1] = maxx - a.x;
    pp[2] = -dy; qq[2] = a.y - miny;
    pp[3] = dy;  qq[3] = maxy - a.y;
    for (k = 0; k < 4; k++) {
        if (pp[k] == 0.0f) {
            if (qq[k] < 0.0f)
                return 0;
        } else {
            float r = qq[k] / pp[k];
            if (pp[k] < 0.0f) {
                if (r > t1)
                    return 0;
                if (r > t0)
                    t0 = r;
            } else {
                if (r < t0)
                    return 0;
                if (r < t1)
                    t1 = r;
            }
        }
    }
    return 1;
}

TG_HD static int left_slope(int s) { return s == 2 || s == 4; }
TG_HD static int right_slope(int s) { return s == 1 || s == 3; }

/* Collision.StepConveyorBelt Collision.cs:2823 for a Player
 * (player_update_full.c step_conveyor_belt). The edge-tile list goes to
 * Collision._cacheForConveyorBelts in the checkpoint tree; the slim keeps
 * its count (world.collision_cache_for_conveyor_belts) and walks the same
 * points. A conveyor push fails closed, as in the port. */
TG_HD static int step_conveyor_belt(tg_sim_t *sim, tg_player_t *p)
{
    int32_t num, num2, num3, num4, num5, num6, i, k;
    int32_t n = 0;
    int32_t acc = 0;
    int32_t acc2 = 0;
    int flag = 0;
    int32_t bottom;
    float gd = p->grav_dir;

    if (fabsf(p->gfx_off_y) > 2.0f || p->grap_count > 0 || p->pulley)
        return TR_TICK_OK;
    p->height -= 5;
    p->position.y += 5.0f;
    bottom = tr_f32_to_i32(p->position.y) + p->height;
    num = tr_f32_to_i32(p->position.x);
    num2 = tr_f32_to_i32(p->position.y);
    num3 = tr_f32_to_i32(p->position.x + (float)p->width);
    num4 = tr_f32_to_i32(p->position.y + (float)p->height);
    if (num % 16 == 0)
        num--;
    if (num2 % 16 == 0)
        num2--;
    if (num3 % 16 == 0)
        num3++;
    if (num4 % 16 == 0)
        num4++;
    num5 = num3 / 16 - num / 16;
    num6 = num4 / 16 - num2 / 16;
    num /= 16;
    num2 /= 16;
    for (i = num; i <= num + num5; i++) {
        if (n + 2 > TR_PUF_EDGE_CAP)
            return TG_UNPORTED(sim, 2782);
        n += 2;
    }
    sim->world.collision_cache_for_conveyor_belts = n;
    for (k = 0; k < n; k++) {
        int32_t tx = num + k / 2;
        int32_t ty = (k & 1) ? num2 + num6 : num2;
        int32_t type;
        int32_t dir;
        int32_t num5d;
        int s;
        tr_vec2_t ls, ls2, le, le2;
        float px, py, w, h;
        if (!tr_worldgen_in_world(tx, ty, 0, sim->world.max_tiles_x, sim->world.max_tiles_y)
            || (p->on_track && ty < bottom))
            continue;
        if (!t_active(sim, tx, ty) || !t_nactive(sim, tx, ty))
            continue;
        type = t_type(sim, tx, ty);
        dir = tr_tile_sets_conveyor_direction(type);
        if (dir == 0)
            continue;
        ls.x = ls2.x = (float)(tx * 16);
        le.x = le2.x = (float)(tx * 16 + 16);
        s = t_slope(sim, tx, ty);
        switch (s) {
        case 1:
            ls2.y = (float)(ty * 16);
            le2.y = le.y = ls.y = (float)(ty * 16 + 16);
            break;
        case 2:
            le2.y = (float)(ty * 16);
            ls2.y = le.y = ls.y = (float)(ty * 16 + 16);
            break;
        case 3:
            le.y = ls2.y = le2.y = (float)(ty * 16);
            ls.y = (float)(ty * 16 + 16);
            break;
        case 4:
            ls.y = ls2.y = le2.y = (float)(ty * 16);
            le.y = (float)(ty * 16 + 16);
            break;
        default:
            if (t_half(sim, tx, ty))
                ls2.y = le2.y = (float)(ty * 16 + 8);
            else
                ls2.y = le2.y = (float)(ty * 16);
            ls.y = le.y = (float)(ty * 16 + 16);
            break;
        }
        px = p->position.x - 0.0001f;
        py = p->position.y - 0.0001f;
        w = (float)p->width + 0.0001f * 2.0f;
        h = (float)p->height + 0.0001f * 2.0f;
        num5d = 0;
        if (!tr_tile_sets_platforms(type) && aabb_line2(px, py, w, h, ls, le))
            num5d--;
        if (aabb_line2(px, py, w, h, ls2, le2))
            num5d++;
        if (num5d != 0) {
            flag = 1;
            acc += dir * num5d * (int32_t)gd;
            if (left_slope(s))
                acc2 += (int32_t)gd * -dir;
            if (right_slope(s))
                acc2 -= (int32_t)gd * -dir;
        }
    }
    p->height += 5;
    p->position.y -= 5.0f;
    if (flag && acc != 0)
        return TG_UNPORTED(sim, 2914); /* StepConveyorBelt push */
    (void)acc2;
    return TR_TICK_OK;
}

}

#endif
