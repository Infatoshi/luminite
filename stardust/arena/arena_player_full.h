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
#define TR_TICK_CS_MAX_NPCS 200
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
TG_HD static TG_FN int tr_mount_try_apply_jump_height(tg_sim_t *sim, tg_player_t *p, int *applied)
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
TG_HD static TG_FN int tr_mount_check_buff(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 4010);
}
TG_HD static TG_FN int tr_mount_update_frame(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 29886);
}
TG_HD static TG_FN int tr_mount_update_effects(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 21420);
}
TG_HD static TG_FN int tr_mount_run_speeds(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 22209);
}
TG_HD static TG_FN int tr_tick_player_quick_mount(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20633);
}

/* ExtraJumpLoader.JumpVisuals (extra_jumps.c tr_player_extra_jump_visuals):
 * only an active extra jump has visuals, and the arena loadout enables
 * none. */
TG_HD static TG_FN int tr_player_extra_jump_visuals(tg_sim_t *sim, tg_player_t *p)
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
TG_HD static TG_FN int tr_player_process_extra_jumps(tg_sim_t *sim, tg_player_t *p)
{
    (void)p;
    return TG_UNPORTED(sim, 17544);
}

/* The empty checkpoint tree (gen_slim.py tg_ck_section_t). */
typedef tg_ck_section_t tr_ck_section_t;

/* ---- buffs (debuffs.c / buffs.c) ------------------------------------------ */

/* Player.DelBuff Player.cs:3850 (debuffs.c tr_player_del_buff, verbatim). */
TG_HD static TG_FN void tr_player_del_buff(tg_player_t *p, int32_t b)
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
        || t == 215 || t == 350
        || t == 33  /* Weak, from Vile Spit (step 4); LongerExpertDebuff, normal mode only */
        || t == 194; /* Wind Pushed: ZoneSandstorm outside a back wall (Player.cs:21332) */
}

/* Main.debuff for an empty slot (type 0) or an arena buff. */
TG_HD static inline int tg_buff_debuff(int32_t t)
{
    return t != 0 && t != 13;
}

/* Player.AddBuff Player.cs:3711 (debuffs.c tr_player_add_buff) for the
 * arena's buffs: no fed-state, expert-time (LongerExpertDebuff is false
 * for them), pet or melee arm applies. */
TG_HD static TG_FN int tr_player_add_buff(tg_sim_t *sim, tg_player_t *p, int32_t type,
                                    int32_t time_to_add, int quiet)
{
    int32_t i;
    const int32_t cap = (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0]));
    (void)quiet;
    if (!tg_buff_arena(type))
        return TG_UNPORTED(sim, 3711);
    /* BuffID.Sets.LongerExpertDebuff (Weak): only expert mode scales the time. */
    if (type == 33 && (sim->world.get_good_world || sim->world.override_for_expert_mode
                       || sim->tgs_game_mode == 1 || sim->tgs_game_mode == 2))
        return TG_UNPORTED(sim, 3715);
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
TG_HD static TG_FN int tg_full_guard_buffs(tg_sim_t *sim, const tg_player_t *p)
{
    int32_t b;
    const int32_t cap = (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0]));
    for (b = 0; b < cap; b++) {
        if (p->buff_type[b] > 0 && p->buff_time[b] > 0 && !tg_buff_arena(p->buff_type[b]))
            return TG_UNPORTED(sim, 8140);
    }
    return TG_OK;
}

TG_HD static TG_FN int tr_tick_player_update_dyes(tg_sim_t *sim, int32_t slot)
{
    /* Presentation (dye shaders); the arena keeps no dye state. */
    (void)sim;
    (void)slot;
    return TG_OK;
}

/* The lifted stat helpers the Weak arm calls (defense.c, attack_speed.c). */
namespace tgl_defense {
TG_HD TG_LIFT_PUB void tr_player_defense_add(tg_sim_t *sim, const tg_player_t *p, int32_t add);
}
namespace tgl_attack_speed {
TG_HD TG_LIFT_PUB void tr_player_damage_add(tg_sim_t *sim, const tg_player_t *p, int32_t dc, float add);
TG_HD TG_LIFT_PUB void tr_player_attack_speed_add(tg_sim_t *sim, const tg_player_t *p, int32_t dc,
                                                  float delta);
}

/* Player.UpdateBuffs Player.cs:8117 (buffs.c tr_tick_player_update_buffs
 * and the debuffs.c arms) for the arena's buffs. */
TG_HD static TG_FN int tr_tick_player_update_buffs(tg_sim_t *sim, int32_t slot)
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
        case 33: /* Weak Player.cs:9715-9718 (debuffs.c case 33) */
            tgl_attack_speed::tr_player_damage_add(sim, p, 2, -0.051f);
            tgl_defense::tr_player_defense_add(sim, p, -4);
            tgl_attack_speed::tr_player_attack_speed_add(sim, p, 2, -0.051f);
            p->move_speed -= 0.1f;
            break;
        case 194: /* Wind Pushed Player.cs:9655 (debuffs.c case 194) */
            p->wind_pushed = 1;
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

TG_HD static TG_FN int tr_tick_player_reset_visible_accessories(tg_sim_t *sim, int32_t slot)
{
    (void)sim;
    (void)slot;
    return TG_OK; /* presentation */
}

TG_HD static TG_FN int tr_tick_player_update_visible_accessories(tg_sim_t *sim, int32_t slot)
{
    (void)sim;
    (void)slot;
    return TG_OK; /* presentation */
}

TG_HD static TG_FN int tr_tick_player_update_equips(tg_sim_t *sim, int32_t slot)
{
    (void)sim;
    (void)slot;
    return TG_OK; /* constant on the arena loadout, see above */
}

TG_HD static TG_FN int tr_tick_player_update_armor_sets(tg_sim_t *sim, int32_t slot)
{
    (void)sim;
    (void)slot;
    return TG_OK; /* no armor on the arena loadout */
}

TG_HD static TG_FN int tr_tick_player_update_dead(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20524); /* the episode ends on death */
}

/* ---- Collision queries (collision_query.c) --------------------------------
 * collision_query.c keeps the active query in a file static (s_cq), which a
 * GPU thread cannot share, so the one query the arena path runs,
 * DrownCollision, is ported here with the query passed down. The others
 * are only reached on paths the arena does not take. */
TG_HD static TG_FN void tr_collision_query_init(tr_collision_query_t *cq, const tr_world_t *world)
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
TG_HD static TG_FN int tr_collision_drown_collision(const tr_collision_query_t *cq, float x, float y,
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

TG_HD static TG_FN int tr_collision_can_hit(const tr_collision_query_t *cq, float x1, float y1,
                                      int32_t w1, int32_t h1, float x2, float y2, int32_t w2,
                                      int32_t h2)
{
    (void)cq; (void)x1; (void)y1; (void)w1; (void)h1; (void)x2; (void)y2; (void)w2; (void)h2;
    return -1; /* not on the arena path; callers treat it as a throw */
}
TG_HD static TG_FN int tr_collision_can_hit_line(const tr_collision_query_t *cq, float x1, float y1,
                                           int32_t w1, int32_t h1, float x2, float y2,
                                           int32_t w2, int32_t h2)
{
    (void)cq; (void)x1; (void)y1; (void)w1; (void)h1; (void)x2; (void)y2; (void)w2; (void)h2;
    return -1;
}
TG_HD static TG_FN int tr_collision_empty_tile(const tr_collision_query_t *cq, int32_t i, int32_t j,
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
TG_HD static TG_FN int tr_tick_player_quick_heal(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20564);
}
TG_HD static TG_FN int tr_tick_player_quick_mana(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20565);
}
TG_HD static TG_FN int tr_tick_player_quick_buff(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20566);
}
TG_HD static TG_FN int tr_tick_player_drop_item_check(tg_sim_t *sim, int32_t slot)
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

/* player.h: propagate a failure from a helper. */
#ifndef TR_TRY
#define TR_TRY(expr) \
    do { \
        int tr_try_rc_ = (expr); \
        if (tr_try_rc_ != TR_TICK_OK) \
            return tr_try_rc_; \
    } while (0)
#endif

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
    /* VisualScanArea results: the arena has no clock, fountain or monolith
     * in range (the real scan fails closed on a switched-on one). */
    int has_clock;
    int32_t active_fountain_color, active_monolith_type;
    int blood_moon_monolith, echo_monolith;
    int32_t shimmer_monolith_state;
} tr_scene_env_t;

TG_HD static TG_FN int tr_scene_env_get(const tg_sim_t *sim, tr_scene_env_t *out)
{
    memset(out, 0, sizeof(*out));
    out->active_fountain_color = -1;
    out->active_monolith_type = -1;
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
TG_HD static TG_FN int tr_tick_tile_frame_ex(tg_sim_t *sim, int32_t i, int32_t j, int reset)
{
    (void)i;
    (void)j;
    (void)reset;
    return TG_UNPORTED(sim, 1);
}
TG_HD static TG_FN int tr_tick_kill_tile(tg_sim_t *sim, int32_t i, int32_t j)
{
    (void)i;
    (void)j;
    return TG_UNPORTED(sim, 2);
}
TG_HD static TG_FN int tr_wiring_hit_switch(tg_sim_t *sim, int32_t i, int32_t j)
{
    (void)i;
    (void)j;
    return TG_UNPORTED(sim, 3);
}
TG_HD static TG_FN int tr_mount_dismount(tg_sim_t *sim, tg_player_t *p)
{
    (void)p;
    return TG_UNPORTED(sim, 6);
}

/* combat.c dust and gore helpers on the slim pool (statelog 0091/0092
 * callers). A culled dust's writes land on the dummy (presentation); its
 * scale reads 0. Gore velocity is presentation (arena_combat.h tg_gore_new). */
TG_HD static TG_FN int tr_npc_dust_add_position(tg_sim_t *sim, int32_t slot, float ax, float ay)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    if (d) {
        d->px += ax;
        d->py += ay;
    }
    return TG_OK;
}
TG_HD static TG_FN float tr_npc_dust_get_scale(tg_sim_t *sim, int32_t slot)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    return d ? d->scale : 0.0f;
}
TG_HD static TG_FN int tr_npc_gore_new_flask(tg_sim_t *sim, float x, float y, int32_t type, float dvx, float dvy)
{
    (void)dvx; (void)dvy;
    return tg_gore_new(sim, x, y, type);
}
TG_HD static TG_FN int tr_npc_gore_new_muladd(tg_sim_t *sim, float x, float y, int32_t type, float mul, float dvx,
                                        float dvy)
{
    (void)mul; (void)dvx; (void)dvy;
    return tg_gore_new(sim, x, y, type);
}
/* statelog 88aa84c combat.c dust / gore helpers on the slim pool. */
TG_HD static int tr_npc_dust_get_vec2(tg_sim_t *sim, int32_t slot, const char *name, float *x, float *y)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    *x = *y = 0.0f;
    if (!d)
        return TG_OK; /* the culled dummy: presentation */
    if (!tg_strcmp(name, "position")) {
        *x = d->px;
        *y = d->py;
    } else if (!tg_strcmp(name, "velocity")) {
        *x = d->vx;
        *y = d->vy;
    } else {
        return TG_UNPORTED(sim, 169);
    }
    return TG_OK;
}
TG_HD static int tr_npc_dust_set_color(tg_sim_t *sim, int32_t slot, const char *name, uint8_t r, uint8_t g,
                                       uint8_t b, uint8_t a)
{
    (void)sim; (void)slot; (void)name; (void)r; (void)g; (void)b; (void)a;
    return TG_OK; /* colour is presentation */
}
TG_HD static int tr_npc_dust_scale_plus(tg_sim_t *sim, int32_t slot, float add)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    if (d)
        d->scale += add;
    return TG_OK;
}
TG_HD static int tr_npc_dust_scale_mul(tg_sim_t *sim, int32_t slot, float mul)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    if (d)
        d->scale *= mul;
    return TG_OK;
}
TG_HD static int32_t tr_npc_dust_get_type(tg_sim_t *sim, int32_t slot)
{
    tg_dust_t *d = tg_dust_at(sim, slot);
    return d ? d->type : 0;
}
TG_HD static tr_ck_value_t *tr_npc_dust_obj(tg_sim_t *sim, int32_t slot)
{
    (void)sim; (void)slot;
    return NULL; /* the slim has no checkpoint tree */
}
TG_HD static int tr_npc_dust_clone(tg_sim_t *sim, int32_t src, int32_t *out)
{
    *out = src;
    if (src == TG_DUST_DUMMY)
        return TG_OK;
    return TG_UNPORTED(sim, 280); /* Dust.CloneDust of a live slot */
}
/* NPC.AI_121_QueenSlime_GetDustColor: the two draws; the colour is
 * presentation. */
TG_HD static void tr_npc_queen_slime_dust_color(tg_sim_t *sim, uint8_t *r, uint8_t *g, uint8_t *b)
{
    (void)tr_rng_next_double(&sim->main_rand, 33307u);
    (void)tr_rng_next_double(&sim->main_rand, 33308u);
    *r = *g = *b = 0;
}
TG_HD static int tr_npc_gore_new_slot(tg_sim_t *sim, float x, float y, float vx, float vy, int32_t type,
                                      float scale, int32_t *out_slot)
{
    (void)vx; (void)vy; (void)scale;
    if (out_slot)
        *out_slot = 600; /* gore slots are presentation (arena_combat.h tg_gore_new) */
    return tg_gore_new(sim, x, y, type);
}
TG_HD static int tr_npc_gore_get_vec2(tg_sim_t *sim, int32_t slot, const char *name, float *x, float *y)
{
    (void)sim; (void)slot; (void)name;
    *x = *y = 0.0f;
    return TG_OK;
}
TG_HD static int tr_npc_gore_set_vec2(tg_sim_t *sim, int32_t slot, const char *name, float x, float y)
{
    (void)sim; (void)slot; (void)name; (void)x; (void)y;
    return TG_OK;
}
TG_HD static tr_ck_field_t *tr_ck_section_field_fast(tr_ck_section_t *sec, const char *name)
{
    (void)sec; (void)name;
    return NULL;
}
/* DD2Event.FindArenaHitbox: the Old One's Army never runs in the arena. */
TG_HD static void tr_dd2_find_arena_hitbox(tg_sim_t *sim)
{
    tg_fail(sim, TG_ERR_UNPORTED, 1186u);
}
TG_HD static tr_ck_value_t *tr_ck_obj_field_fast(tr_ck_value_t *obj, const char *name)
{
    (void)obj; (void)name;
    return NULL;
}

/* chest.c: Main.chest lookups; the arena has no chests in reach. */
TG_HD static TG_FN int tr_player_chest_xy(tg_sim_t *sim, int32_t index, int32_t *x, int32_t *y)
{
    (void)index; (void)x; (void)y;
    return TG_UNPORTED(sim, 990300u);
}
TG_HD static TG_FN int tr_player_big_mimic_check(tg_sim_t *sim, int32_t x, int32_t y, int *summon)
{
    (void)x; (void)y; (void)summon;
    return TG_UNPORTED(sim, 990301u);
}

/* world_update_priv.h tile accessors, on the env's tiles. */
TG_HD static inline const tr_world_t *wu_wc(const tg_sim_t *sim) { return &sim->tiles.world; }
TG_HD static inline int wu_in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return w && x >= 0 && y >= 0 && x < w->width && y < w->height;
}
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
TG_HD static inline int wu_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return wu_in_array(w, x, y) && (tg_rd_state(w, tr_tile_id(w, x, y)).bits & TR_STATE_ACTIVE) != 0;
}
TG_HD static inline int wu_inactive(const tr_world_t *w, int32_t x, int32_t y)
{
    return wu_in_array(w, x, y) && (tg_rd_state(w, tr_tile_id(w, x, y)).bits & TR_STATE_ACTUATED) != 0;
}
TG_HD static inline uint16_t wu_type(const tr_world_t *w, int32_t x, int32_t y)
{
    return wu_in_array(w, x, y) ? tg_rd_tile_type(w, tr_tile_id(w, x, y)) : 0;
}
TG_HD static inline int wu_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    return (int)((tg_rd_state(w, tr_tile_id(w, x, y)).bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}
TG_HD static inline int wu_half(const tr_world_t *w, int32_t x, int32_t y)
{
    return (tg_rd_state(w, tr_tile_id(w, x, y)).bits & TR_STATE_HALF_BLOCK) != 0;
}

/* tick_worldgen.c tile digest marks (the slim keeps no tile digests). */
TG_HD static inline void tr_tick_dirty_bind(tg_sim_t *sim) { (void)sim; }
TG_HD static inline void tr_tick_dirty_unbind(void) {}
TG_HD static inline void tr_tick_dirty_xy(int32_t x, int32_t y) { (void)x; (void)y; }
/* Tile interactions under the cursor (door.c callees): containers, beds
 * and the Lihzahrd altar set cursor icons on hover and open on use; the
 * arena fails closed when the cursor tile is one of them. */
TG_HD static TG_FN int tg_cursor_tile_is(const tg_sim_t *sim, int32_t x, int32_t y, int a, int b, int c)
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
TG_HD static TG_FN int tr_player_chest_mouse_over(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y)
{
    (void)p;
    return tg_cursor_tile_is(sim, x, y, 21, 467, 21) ? TG_UNPORTED(sim, 27460) : TG_OK;
}
TG_HD static TG_FN int tr_player_bed_mouse_over(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y)
{
    (void)p;
    return tg_cursor_tile_is(sim, x, y, 79, 79, 79) ? TG_UNPORTED(sim, 27480) : TG_OK;
}
/* chest.c tr_player_dresser_mouse_over (Player.cs:27493-27521): no
 * dresser in the arena. */
TG_HD static TG_FN int tr_player_dresser_mouse_over(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y,
                                                    int long_distance)
{
    (void)p; (void)x; (void)y; (void)long_distance;
    return TG_UNPORTED(sim, 27493);
}
TG_HD static TG_FN int read_sign_no_create(tg_sim_t *sim, int32_t x, int32_t y, int32_t *out);
/* chest.c tr_player_sign_mouse_over (TileInteractionsMouseOver sign arm,
 * Player.cs:28396-28414): the long-distance hover without the tileTarget
 * test, on the env's sign table. */
TG_HD static TG_FN int tr_player_sign_mouse_over(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->tiles.world;
    tr_tile_state_t st = tg_rd_state(w, tr_tile_id(w, x, y));
    int32_t num24 = x - ((int32_t)st.frame_x / 18) % 2;
    int32_t num25 = y - (int32_t)st.frame_y / 18;
    int32_t num26 = -1;
    int rc;
    p->no_throw = 2;
    sim->world.sign_bubble = 1;
    sim->world.sign_x = num24 * 16 + 16;
    sim->world.sign_y = num25 * 16;
    rc = read_sign_no_create(sim, num24, num25, &num26);
    if (rc != TG_OK)
        return rc;
    if (num26 != -1) {
        sim->world.sign_hover = num26;
        p->cursor_item_icon_enabled = 0;
        p->cursor_item_icon_id = -1;
    }
    return TG_OK;
}
TG_HD static TG_FN int tr_player_altar_mouse_over(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y)
{
    (void)p;
    return tg_cursor_tile_is(sim, x, y, 237, 237, 237) ? TG_UNPORTED(sim, 28417) : TG_OK;
}
TG_HD static TG_FN int read_sign_no_create(tg_sim_t *sim, int32_t x, int32_t y, int32_t *out);
/* chest.c tr_player_chest_check_long (Player.TileInteractionsCheckLongDistance
 * for chests and signs, Player.cs 25920-25975): the sign hover is ported
 * (critters lane's chest.c arm, Sign.ReadSign on the env's sign table);
 * a chest or dresser fails closed. */
TG_HD static TG_FN int tr_player_chest_check_long(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->tiles.world;
    tr_tile_state_t st;
    int32_t type, num5, num6, num7 = -1, tx, ty;
    int rc;
    if (x < 10 || y < 10 || x >= sim->world.max_tiles_x - 10 || y >= sim->world.max_tiles_y - 10)
        return TG_OK;
    if (x >= w->width || y >= w->height)
        return TG_OK;
    st = tg_rd_state(w, tr_tile_id(w, x, y));
    if (!(st.bits & TR_STATE_ACTIVE))
        return TG_OK;
    type = (int32_t)tg_rd_tile_type(w, tr_tile_id(w, x, y));
    if (type < 693 && tr_tile_sets_basic_chest(type)) {
        /* chest.c mouse_over_containers (Player.MouseOver_Containers,
         * Player.cs 28600-28640) then the long-distance reset: a world
         * chest is in Main.chest at its top-left with an empty name
         * (parity.c tg_check_chests refuses a sim where one is not), so
         * the icon text is the empty string and the long-distance arm
         * clears the icon. */
        int32_t style = (int32_t)st.frame_x / 36;
        if (type != 21 && type != 467)
            return TG_UNPORTED(sim, 28607);
        if (style < 0 || style >= (type == 467 ? 17 : 52))
            return TG_UNPORTED(sim, 28634);
        p->no_throw = 2;
        p->cursor_item_icon_enabled = 0;
        p->cursor_item_icon_id = 0;
        return TG_OK;
    }
    if (type >= 693 || !tr_tile_sets_main_tile_sign(type))
        return TG_UNPORTED(sim, 25920);
    num5 = x - ((int32_t)st.frame_x / 18) % 2;
    num6 = y - (int32_t)st.frame_y / 18;
    p->no_throw = 2;
    sim->world.sign_bubble = 1;
    sim->world.sign_x = num5 * 16 + 16;
    sim->world.sign_y = num6 * 16;
    rc = read_sign_no_create(sim, num5, num6, &num7);
    if (rc != TG_OK)
        return rc;
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (num7 != -1 && tx >= num5 && ty >= num6 && tx <= num5 + 1 && ty <= num6 + 1) {
        sim->world.sign_hover = num7;
        p->cursor_item_icon_enabled = 0;
        p->cursor_item_icon_id = -1;
    }
    return TG_OK;
}
TG_HD static TG_FN int tr_player_chest_tile_use(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y,
                                          int *flag2)
{
    (void)p; (void)x; (void)y; (void)flag2;
    return TG_UNPORTED(sim, 26600);
}
TG_HD static TG_FN int tr_player_bed_tile_use(tg_sim_t *sim, tg_player_t *p, int32_t slot, int32_t x,
                                        int32_t y, int *flag2)
{
    (void)p; (void)slot; (void)x; (void)y; (void)flag2;
    return TG_UNPORTED(sim, 26601);
}
TG_HD static TG_FN int tr_player_altar_tile_use(tg_sim_t *sim, tg_player_t *p, int32_t x, int32_t y,
                                          int *flag2)
{
    (void)p; (void)x; (void)y; (void)flag2;
    return TG_UNPORTED(sim, 26602);
}

/* Thorns / cactus damage back to the NPC (hurt.c apply_damage_to_npc):
 * the arena player has neither. */
TG_HD static TG_FN int apply_damage_to_npc(tg_sim_t *sim, tg_player_t *p, tg_npc_t *npc,
                                     int32_t npc_slot, int32_t damage, float knockback,
                                     int32_t direction)
{
    (void)p; (void)npc; (void)npc_slot; (void)damage; (void)knockback; (void)direction;
    return TG_UNPORTED(sim, 17262);
}

/* Dash hits on NPCs (dash.c apply_damage_to_npc): no dash on the loadout. */
TG_HD static TG_FN int apply_damage_to_npc(tg_sim_t *sim, tg_player_t *p, tg_npc_t *npc,
                                     int32_t npc_slot, int32_t raw_damage, float knockback,
                                     int32_t hit_dir, int crit)
{
    (void)p; (void)npc; (void)npc_slot; (void)raw_damage; (void)knockback; (void)hit_dir;
    (void)crit;
    return TG_UNPORTED(sim, 17880);
}

/* dash.c collections_array: a checkpoint collections lookup (empty tree). */
TG_HD static TG_FN tr_ck_value_t *collections_array(tg_sim_t *sim, const char *name)
{
    (void)sim;
    (void)name;
    return NULL;
}

/* Player.TileInteractionsUse Player.cs:25984 (door.c tile_interactions_use):
 * only reached with controlUseTile, which the arena never presses. */
TG_HD static TG_FN int tile_interactions_use(tg_sim_t *sim, tg_player_t *p, int32_t slot, int32_t my_x,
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

/* Sign.ReadSign(i, j, CreateIfMissing: false) Sign.cs 18-55 (door.c
 * read_sign_no_create) on the env's sign table (sim->sign_*, imported
 * from Main.sign). KillSign (the anchor is not a sign) fails closed. */
TG_HD static TG_FN int read_sign_no_create(tg_sim_t *sim, int32_t x, int32_t y, int32_t *out)
{
    const tr_world_t *w = &sim->tiles.world;
    tr_tile_state_t st;
    int32_t ax, ay, t, k;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return TG_UNPORTED(sim, 20);
    st = tg_rd_state(w, tr_tile_id(w, x, y));
    ax = x - ((int32_t)st.frame_x / 18) % 2;
    ay = y - (int32_t)st.frame_y / 18;
    if (ax < 0 || ay < 0 || ax >= w->width || ay >= w->height)
        return TG_UNPORTED(sim, 20);
    t = (int32_t)tg_rd_tile_type(w, tr_tile_id(w, ax, ay));
    if (t >= 693 || !tr_tile_sets_main_tile_sign(t))
        return TG_UNPORTED(sim, 26);
    *out = -1;
    for (k = 0; k < sim->sign_n; k++) {
        if (sim->sign_xy[k][0] == ax && sim->sign_xy[k][1] == ay) {
            *out = sim->sign_k[k];
            break;
        }
    }
    return TG_OK;
}

/* Collision.SwitchTiles Collision.cs:2250 (pressure_plate.c
 * tr_world_switch_tiles) for the player: the same tile rectangle; a
 * pressure plate or switch in it fails closed (wiring is not ported). */
TG_HD static TG_FN int tr_world_switch_tiles(tg_sim_t *sim, tr_tick_vec2_t pos, int32_t width,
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
TG_HD static TG_FN int store_touched_tiles(tg_sim_t *sim, int32_t slot, const void *pts, int32_t n)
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
TG_HD static TG_FN int tr_player_kill_me(tg_sim_t *sim, int32_t slot, int hit_direction)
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
TG_HD static TG_FN int splash_particles(tg_sim_t *sim, float x, float y, int32_t width, int32_t height,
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
TG_HD static TG_FN int tr_npc_dust_new(tg_sim_t *sim, float x, float y, int32_t width, int32_t height,
                                 int32_t type, float speed_x, float speed_y, int32_t alpha,
                                 uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca, float scale,
                                 int32_t *out_slot)
{
    (void)cr; (void)cg; (void)cb; (void)ca;
    return tg_dust_new(sim, x, y, width, height, type, speed_x, speed_y, alpha, scale, out_slot);
}

TG_HD static TG_FN int tr_npc_dust_scale_velocity(tg_sim_t *sim, int32_t slot, float mx, float my)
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
TG_HD static TG_FN int tr_npc_dust_set_bool(tg_sim_t *sim, int32_t slot, const char *name, int v)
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

TG_HD static TG_FN int tr_npc_dust_set_f32(tg_sim_t *sim, int32_t slot, const char *name, float v)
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

TG_HD static TG_FN int tr_npc_dust_set_vec2(tg_sim_t *sim, int32_t slot, const char *name, float x, float y)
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

TG_HD static TG_FN int tr_npc_dust_add_velocity(tg_sim_t *sim, int32_t slot, float ax, float ay)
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
TG_HD static inline int tr_light_add_center(tg_sim_t *sim, float px, float py, int32_t w, int32_t h,
                                            float r, float g, float b)
{
    (void)sim; (void)px; (void)py; (void)w; (void)h; (void)r; (void)g; (void)b;
    return TG_OK;
}
#else
namespace tgl_light {
TG_HD TG_LIFT_PUB int tr_light_add(tg_sim_t *sim, int32_t i, int32_t j, float r, float g, float b);
TG_HD TG_LIFT_PUB int tr_light_add_pos(tg_sim_t *sim, float px, float py, float r, float g, float b);
TG_HD TG_LIFT_PUB int tr_light_add_torch(tg_sim_t *sim, int32_t i, int32_t j, int32_t torch_id,
                                    float amount);
TG_HD TG_LIFT_PUB void tr_light_torch_color(const tg_sim_t *sim, int32_t id, float *r, float *g,
                                       float *b);
}
using tgl_light::tr_light_add;
using tgl_light::tr_light_add_pos;
using tgl_light::tr_light_add_torch;
using tgl_light::tr_light_torch_color;
TG_HD static inline int tr_light_add_center(tg_sim_t *sim, float px, float py, int32_t w, int32_t h,
                                            float r, float g, float b)
{
    /* light.c tr_light_add_center (statelog 491b4943). */
    return tr_light_add_pos(sim, px + (float)(w / 2), py + (float)(h / 2), r, g, b);
}
#endif

/* PressurePlateHelper.PlayerLastPosition (pressure_plate.c, statelog
 * 491b4943) for the one arena player; Zero until the first in-world tick.
 * Stepping onto or off a weighted pressure plate (MoveInto / MoveAwayFrom,
 * a wiring HitSwitch) fails closed: the arena has no plates. */
TG_HD static inline int tr_world_pplate_last_position(tg_sim_t *sim, int32_t who, float *x, float *y)
{
    *x = 0.0f;
    *y = 0.0f;
    if (who != 0)
        return TG_OK;
    *x = sim->pplate_last_x;
    *y = sim->pplate_last_y;
    return TG_OK;
}
TG_HD static inline int tr_world_pplate_set_last_position(tg_sim_t *sim, int32_t who, float x, float y)
{
    if (who != 0)
        return TG_OK;
    sim->pplate_last_x = x;
    sim->pplate_last_y = y;
    return TG_OK;
}
TG_HD static inline int tr_world_pplate_move_into(tg_sim_t *sim, int32_t x, int32_t y, int32_t player)
{
    (void)x; (void)y; (void)player;
    return TG_UNPORTED(sim, 990254);
}
TG_HD static inline int tr_world_pplate_move_away_from(tg_sim_t *sim, int32_t x, int32_t y, int32_t player)
{
    (void)x; (void)y; (void)player;
    return TG_UNPORTED(sim, 990254);
}

TG_HD static TG_FN int tg_dust_light(tg_sim_t *sim, float px, float py, float r, float g, float b)
{
    return tr_light_add(sim, (int32_t)(px / 16.0f), (int32_t)(py / 16.0f), r, g, b);
}

/* hurt.c tr_player_dust_new on the slim pool. */
TG_HD static TG_FN int tr_player_dust_new(tg_sim_t *sim, tr_tick_vec2_t pos, int32_t width, int32_t height,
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
TG_HD static TG_FN int dust_new(tg_sim_t *sim, tr_tick_vec2_t pos, int32_t width, int32_t height,
                          int32_t type, float speed_x, float speed_y, int32_t alpha, float scale,
                          int32_t *out_slot)
{
    return tg_dust_new(sim, pos.x, pos.y, width, height, type, speed_x, speed_y, alpha, scale,
                       out_slot);
}
}

namespace tgl_player_update_full {
TG_HD static TG_FN int update_touching_and_bounce(tg_sim_t *sim, tg_player_t *p, int32_t i,
                                            int falling);
TG_HD static TG_FN int step_conveyor_belt(tg_sim_t *sim, tg_player_t *p);
TG_HD static TG_FN int make_floor_dust(tg_sim_t *sim, tg_player_t *p, int falling, int32_t type,
                                 int32_t paint_color);
TG_HD static TG_FN int movement_cache_copy_from(tg_sim_t *sim, tg_player_t *p);
TG_HD static TG_FN int movement_cache_paste_into(tg_sim_t *sim, tg_player_t *p);
/* Player.Yoraiz0rEye (player_update_full.c yoraiz0r_eye, statelog 491b4943):
 * the eye accessory's light line and dust trail; the arena loadout has no
 * Yoraiz0r's Spell, so it fails closed. */
TG_HD static inline int yoraiz0r_eye(tg_sim_t *sim, tg_player_t *p)
{
    (void)p;
    return TG_UNPORTED(sim, 990252);
}
/* Player.QuickGrapple Player.cs:4398 (player_update_full.c quick_grapple):
 * the hook key, which the arena never presses. */
TG_HD static TG_FN int quick_grapple(tg_sim_t *sim, tg_player_t *p)
{
    (void)p;
    return TG_UNPORTED(sim, 4398);
}
}

/* Player.ClearGrapplingBlacklist Player.cs:4342 (player_update_full.c):
 * the HashSet lives in the checkpoint tree (empty here); its count field is
 * kept. */
TG_HD static TG_FN void tr_player_grapple_blacklist_clear(tg_sim_t *sim, tg_player_t *p)
{
    (void)sim;
    p->black_listed_tile_coords_for_grappling = 0;
}

/* ---- NPC helpers for the lifted King Slime AI (ai_style_015.c) ---------- */

/* NPC.TargetClosest (npc_update.c tr_npc_target_closest): arena_npc.h. */
TG_HD static TG_FN int tr_npc_target_closest(tg_sim_t *sim, tg_npc_t *npc, int face_target)
{
    return tg_npc_target_closest(sim, npc, face_target);
}

/* combat.c tr_npc_gore_obj: Main.gore[slot] in the checkpoint tree. The
 * slim keeps only the live gore count, so a gore's position and velocity
 * writes are presentation (none is read back before the gore phase resets
 * it, tg_phase_gore). */
TG_HD static inline tr_ck_value_t *tr_npc_gore_obj(tg_sim_t *sim, int32_t slot)
{
    (void)sim;
    (void)slot;
    return NULL;
}

/* MoonlordDeathDrama.Update (ai_style_077.c, the 0104 client frame): the
 * piece, explosion and light-source lists live in the checkpoint tree and
 * are empty in the arena (their counts are kept; a nonzero count fails
 * closed), so only the whitening fade runs. */
TG_HD static TG_FN int tr_moonlord_death_drama_update(tg_sim_t *sim)
{
    float req;
    float *wh = &sim->world.moonlord_death_drama_whitening;
    if (sim->world.moonlord_death_drama_pieces || sim->world.moonlord_death_drama_explosions
        || sim->world.moonlord_death_drama_light_sources)
        return TG_UNPORTED(sim, 990225);
    sim->world.moonlord_death_drama_light_sources = 0;
    sim->world.moonlord_death_drama_requested_light = 0.0f; /* no light source in range */
    req = sim->world.moonlord_death_drama_requested_light;
    if (req != *wh) {
        if (fabsf(req - *wh) < 0.02f)
            *wh = req;
        else
            *wh += (float)(req - *wh > 0.0f ? 1 : -1) * 0.02f;
    }
    sim->world.moonlord_death_drama_requested_light = 0.0f;
    return TG_OK;
}

/* tick_worldgen.c tr_tick_te_item_type_at (an item frame's or weapons
 * rack's held item, TileEntity.ByPosition): no tile entities in the slim;
 * the hover fails closed. */
TG_HD static inline int tr_tick_te_item_type_at(int32_t x, int32_t y, uint8_t te_type, int32_t *item_type)
{
    (void)x; (void)y; (void)te_type; (void)item_type;
    return -1;
}

/* sitting.c (statelog 3d950a0e): PlayerSittingHelper. The arena player
 * never sits down (no chair or toilet use), so UpdateSitting returns at
 * its first test; a sitting player fails closed. SitUp is verbatim. */
TG_HD static TG_FN int tr_player_update_sitting(tg_sim_t *sim, int32_t slot)
{
    if (slot < 0 || slot >= sim->player_count)
        return TG_UNPORTED(sim, 21795);
    if (!sim->players[slot].sitting.is_sitting)
        return TG_OK;
    return TG_UNPORTED(sim, 21795);
}
TG_HD static TG_FN void tr_player_sit_up(tg_player_t *p)
{
    if (!p->sitting.is_sitting)
        return;
    p->sitting.is_sitting = 0;
    p->sitting.offset_for_seat.x = 0.0f;
    p->sitting.offset_for_seat.y = 0.0f;
    p->sitting.sitting_index = -1;
    p->sitting.details.is_a_toilet = 0;
}

/* hurt.c tr_player_apply_damage_to_npc (a minecart running over an NPC,
 * player_update_full.c): the arena player never mounts. */
TG_HD static TG_FN int tr_player_apply_damage_to_npc(tg_sim_t *sim, tg_player_t *p, int32_t npc_slot,
                                               int32_t damage, float knockback, int32_t dir, int crit)
{
    (void)p; (void)npc_slot; (void)damage; (void)knockback; (void)dir; (void)crit;
    return TG_UNPORTED(sim, 23866);
}
/* hurt.c tr_player_apply_damage_to_npc_dc (mount_stomp, statelog 7b49eac3):
 * the same mounted path with a damage class. */
TG_HD static TG_FN int tr_player_apply_damage_to_npc_dc(tg_sim_t *sim, tg_player_t *p, int32_t npc_slot,
                                                  int32_t damage, float knockback, int32_t dir, int crit,
                                                  int32_t damage_class)
{
    (void)p; (void)npc_slot; (void)damage; (void)knockback; (void)dir; (void)crit; (void)damage_class;
    return TG_UNPORTED(sim, 23866);
}

/* waterfall.c (statelog 3d950a0e): off unless sim->waterfall_lights, which
 * parity.c requires to be 0 at import (oracle strip 0108 turns it on). */
/* WaterfallManager.FindWaterfalls (waterfall.c find_waterfalls) as a
 * guard: the same 30-frame cadence and window, its half-block test on the
 * env's tiles for every half block in the window (sim->ck->wf_src). The
 * slim has no waterfall walk, so a found fall fails closed; with none the
 * light-only Draw does nothing. */
TG_HD static TG_FN int tg_wf_solid_tile(const tg_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id = tr_tile_id(w, x, y);
    tr_tile_state_t st = tg_rd_state(w, id);
    int32_t t = (int32_t)tg_rd_tile_type(w, id);
    if (!(st.bits & TR_STATE_ACTIVE) || t < 0 || t >= 699)
        return 0;
    return sim->world.tile_solid[t] && !sim->world.tile_solid_top[t] && !(st.bits & TR_STATE_HALF_BLOCK)
        && ((st.bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT) == 0 && !(st.bits & TR_STATE_ACTUATED);
}

TG_HD static TG_FN int tr_waterfall_find(tg_sim_t *sim)
{
    tg_world_t *g = &sim->world;
    const tr_world_t *w = &sim->tiles.world;
    int32_t dist, num, num2, num3, num4, lo, hi, k;
    if (!sim->tgs_waterfall_lights || !sim->client.on || g->game_menu)
        return TG_OK;
    if (++sim->tgs_wf_find_count < 30)
        return TG_OK;
    sim->tgs_wf_find_count = 0;
    dist = (int32_t)(75.0f * g->gfx_quality) + 25;
    num = (int32_t)(g->screen_position.x / 16.0f - 1.0f) - dist;
    num2 = (int32_t)((g->screen_position.x + (float)g->screen_width) / 16.0f) + 2 + dist;
    num3 = (int32_t)(g->screen_position.y / 16.0f - 1.0f) - dist;
    num4 = (int32_t)((g->screen_position.y + (float)g->screen_height) / 16.0f) + 2 + 20;
    if (num < 0) num = 0;
    if (num2 > g->max_tiles_x) num2 = g->max_tiles_x;
    if (num3 < 0) num3 = 0;
    if (num4 > g->max_tiles_y) num4 = g->max_tiles_y;
    if (!sim->ck->wf_src)
        return TG_UNPORTED(sim, 990231); /* no source list bound */
    lo = 0;
    hi = sim->ck->wf_src_n;
    while (lo < hi) {
        int32_t mid = (lo + hi) / 2;
        if (sim->ck->wf_src[mid] < num * 2048)
            lo = mid + 1;
        else
            hi = mid;
    }
    for (k = lo; k < sim->ck->wf_src_n && sim->ck->wf_src[k] < num2 * 2048; k++) {
        int32_t i = sim->ck->wf_src[k] / 2048, j = sim->ck->wf_src[k] % 2048;
        uint8_t l3, l4, la;
        if (j < num3 || j >= num4)
            continue;
        if (!(tg_rd_state(w, tr_tile_id(w, i, j)).bits & TR_STATE_ACTIVE)
            || !(tg_rd_state(w, tr_tile_id(w, i, j)).bits & TR_STATE_HALF_BLOCK))
            continue;
        if (i < 1 || j < 1 || i + 1 >= w->width)
            return TG_UNPORTED(sim, 990232); /* FindWaterfalls world edge */
        la = tg_rd_liquid(w, tr_tile_id(w, i, j - 1)).amount;
        if (!(la < 16 || tg_wf_solid_tile(sim, w, i, j - 1)))
            continue;
        l3 = tg_rd_liquid(w, tr_tile_id(w, i - 1, j)).amount;
        l4 = tg_rd_liquid(w, tr_tile_id(w, i + 1, j)).amount;
        if ((l3 > 160 || l4 > 160)
            && ((l3 == 0 && !tg_wf_solid_tile(sim, w, i - 1, j)
                 && ((tg_rd_state(w, tr_tile_id(w, i - 1, j)).bits & TR_STATE_SLOPE_MASK) == 0))
                || (l4 == 0 && !tg_wf_solid_tile(sim, w, i + 1, j)
                    && ((tg_rd_state(w, tr_tile_id(w, i + 1, j)).bits & TR_STATE_SLOPE_MASK) == 0))))
            return TG_UNPORTED(sim, 990230); /* a waterfall: the slim has no walk */
    }
    return TG_OK;
}
TG_HD static inline int tr_waterfall_draw(tg_sim_t *sim) { (void)sim; return TG_OK; }

/* worldgen_tile_core.c tr_worldgen_get_item_drop_chair: a chair hover
 * (door.c); the arena world's chairs are outside the fence. */
TG_HD static inline int32_t tr_worldgen_get_item_drop_chair(int32_t style)
{
    (void)style;
    return -1;
}

/* client_skies.c tr_client_skies_update (strip 0107): SkyManager.Update
 * fades the active skies; a sky activates only for the pillar zones, Moon
 * Lord or a monolith, none of which the arena reaches (its scene scan has
 * no monolith count), so the list stays empty and the update is a no-op. */
TG_HD static inline void tr_client_skies_update(tg_sim_t *sim)
{
    (void)sim;
}

/* game_mode.c tr_main_game_mode: Main.GameMode from the checkpoint
 * identity, imported (sim->tgs_game_mode). */
TG_HD static inline int32_t tr_main_game_mode(const tg_sim_t *sim)
{
    return sim->tgs_game_mode;
}

/* sitting.c PlayerSleepingHelper.UpdateState: the arena player never lies
 * down, so only the not-sleeping arm runs; a sleeping player fails closed. */
TG_HD static TG_FN int tr_player_update_sleeping_state(tg_sim_t *sim, tg_player_t *p)
{
    if (!p->sleeping.is_sleeping) {
        p->sleeping.time_sleeping = 0;
        return TG_OK;
    }
    return TG_UNPORTED(sim, 21792);
}

/* sitting.c Player.StopVanityActions / StopSleeping, verbatim. */
TG_HD static TG_FN void tr_player_stop_vanity_actions(tg_player_t *p)
{
    p->is_petting_animal = 0;
    p->is_the_animal_being_pet_small = 0;
    tr_player_sit_up(p);
    if (p->sleeping.is_sleeping) {
        p->sleeping.is_sleeping = 0;
        p->full_rotation = 0.0f;
        p->sleeping.visual_offset_of_bed_base.x = 0.0f;
        p->sleeping.visual_offset_of_bed_base.y = 0.0f;
        p->sleeping.time_sleeping = 0;
        p->sleeping.sleeping_index = -1;
    }
}

/* client_skies.c: CheckMonoliths activates a monolith sky (none in the
 * arena: fail closed on one); ProcessTileColor runs the active skies'
 * OnTileColor (the list stays empty, tr_client_skies_update). */
TG_HD static TG_FN void tr_client_skies_check_monoliths(tg_sim_t *sim, int32_t active_monolith_type)
{
    if (active_monolith_type > 0)
        (void)TG_UNPORTED(sim, 53289);
}
TG_HD static inline void tr_client_skies_process_tile_color(tg_sim_t *sim, tr_tick_color_t *c)
{
    (void)sim;
    (void)c;
}

/* npc_update.c dust_sentinel_write (the type 23 meteor head's light in
 * FindFrame style 5): not a covered type. */
TG_HD static TG_FN int dust_sentinel_write(tg_sim_t *sim, float r, float g, int lit)
{
    (void)r; (void)g; (void)lit;
    return TG_UNPORTED(sim, 56208);
}

/* npc_slots.c NPC.EncourageDespawn, verbatim. */
TG_HD static inline void tr_npc_encourage_despawn(tg_npc_t *npc, int32_t despawn_time)
{
    if (!npc)
        return;
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

/* combat.c tr_npc_projectile_from_npc: an NPC's projectile (hornet
 * stingers and other aiStyle 5 types); the Servant of Cthulhu shoots none. */
TG_HD static TG_FN int tr_npc_projectile_from_npc(tg_sim_t *sim, const tg_npc_t *npc, int32_t slot)
{
    (void)npc; (void)slot;
    return TG_UNPORTED(sim, 9174);
}

/* npc_new.c tr_npc_enemy_damage_multiplier: GameModeData
 * EnemyDamageMultiplier (normal 1, expert 2, master 3, journey 1) from the
 * imported game mode. */
TG_HD static inline float tr_npc_enemy_damage_multiplier(const tg_sim_t *sim)
{
    int32_t mode = sim->tgs_game_mode;
    return mode == 1 ? 2.0f : (mode == 2 ? 3.0f : 1.0f);
}

/* npc_new.c tr_npc_knockback_to_enemies_multiplier: GameModeData
 * KnockbackToEnemiesMultiplier (normal 1, expert 0.9, master 0.8, journey 1). */
TG_HD static inline float tr_npc_knockback_to_enemies_multiplier(const tg_sim_t *sim)
{
    int32_t mode = sim->tgs_game_mode;
    return mode == 1 ? 0.9f : (mode == 2 ? 0.8f : 1.0f);
}

/* biomes.c tr_tick_ocean_depths: arena_world_player.h tg_ocean_depths. */
TG_HD static inline int tr_tick_ocean_depths(const tg_sim_t *sim, int32_t x, int32_t y)
{
    return tg_ocean_depths(sim, x, y);
}

/* item_new.c tr_item_set_defaults_in_place on an inventory item (the
 * Shellphone mode switch in player_update_full.c): not an arena item. */
TG_HD static inline int tr_item_set_defaults_in_place(tg_item_t *it, uint32_t type)
{
    (void)it;
    (void)type;
    return TG_ERR_UNPORTED;
}

/* player_update_full.c torch_attack / relight_torches: the Torch God event
 * (happyFunTorchTime, 100+ torches near the player underground) never
 * starts in the arena; both fail closed. */
TG_HD static TG_FN int torch_attack(tg_sim_t *sim, tg_player_t *p)
{
    (void)p;
    return TG_UNPORTED(sim, 15429);
}
TG_HD static TG_FN void relight_torches(tg_sim_t *sim, tg_player_t *p)
{
    if (p->number_of_torch_attacks_made > 0)
        (void)TG_UNPORTED(sim, 15201);
    p->torch_god_cooldown = 3600;
}

/* dust_update.c tr_world_dust_custom_set_player (Dust.customData = a
 * player): reached only after NewDust of types the slim pool does not
 * port (Nebula Arcanum 242, wing dusts), which fail closed first. */
TG_HD static inline void tr_world_dust_custom_set_player(tg_sim_t *sim, int32_t slot, int32_t who)
{
    (void)sim;
    (void)slot;
    (void)who;
}

/* dust_update.c tr_world_dust_custom_set_npc (Dust.customData = an NPC):
 * after NewDust of types the slim pool does not port (229), which fail
 * closed first. */
TG_HD static inline void tr_world_dust_custom_set_npc(tg_sim_t *sim, int32_t slot, int32_t who)
{
    (void)sim;
    (void)slot;
    (void)who;
}

/* ai_style_003.c vx_chase (Utils.GetChaseResults for the Vortex fighters):
 * not a covered type; no interception. */
TG_HD static inline int vx_chase(float cx, float cy, float speed, float rx, float ry, float rvx, float rvy,
                                 float *ovx, float *ovy, float *otime)
{
    (void)cx; (void)cy; (void)speed; (void)rx; (void)ry; (void)rvx; (void)rvy;
    *ovx = 0.0f;
    *ovy = 0.0f;
    *otime = 0.0f;
    return 0;
}

/* tick_sim.h tr_tick_cosmetic_server (Gore.NewGore / CombatText.NewText's
 * netMode == 2 return): the arena runs full-mode client frames, where
 * server_cosmetics (abort tapes only) is 0; parity.c checks it at import. */
TG_HD static inline int tr_tick_cosmetic_server(const tg_sim_t *sim)
{
    return sim->world.net_mode == 2;
}

/* draw_writes.c tr_tick_draw_writes and dust_update.c tr_world_draw_dust_kill
 * (oracle strip 0125's draw-time writes): off unless the tape sets
 * draw_writes_0125 / draw_dust_kill; parity.c refuses a sim with either. */
TG_HD static inline int tr_tick_draw_writes(tg_sim_t *sim)
{
    (void)sim;
    return TG_OK;
}
TG_HD static inline int tr_world_draw_dust_kill(tg_sim_t *sim)
{
    (void)sim;
    return TG_OK;
}

/* tick_sim.h tr_tick_particle_server (ParticleOrchestrator's netMode != 2
 * gate): server_particles is an abort-tape mode; parity.c refuses it. */
TG_HD static inline int tr_tick_particle_server(const tg_sim_t *sim)
{
    return sim->world.net_mode == 2;
}

/* projectile_ai.h tr_tile_plot_fn (Utils.PlotTileLine callbacks). */
typedef int (*tr_tile_plot_fn)(tg_sim_t *sim, void *ctx, int32_t x, int32_t y);

/* npc_new.c tr_npc_expert_mode (Main.expertMode, Main.cs 2661-2673): the
 * override, getGoodWorld, then the imported game mode (expert 1, master 2). */
TG_HD static inline int tr_npc_expert_mode(const tg_sim_t *sim)
{
    return sim->world.override_for_expert_mode || sim->world.get_good_world
        || sim->tgs_game_mode == 1 || sim->tgs_game_mode == 2;
}

/* tick_sim.c tr_tick_sim_pool: per-sim scratch blocks. The slim's one user,
 * player_update_full.c puf_vals (the _projectilesToInteractWith items),
 * writes checkpoint-tree values the slim never reads back (there is no
 * tree), so one shared scratch block stands in, as the function static did
 * before the port moved it into the pool. A larger request fails closed
 * (NULL). */
TG_HD static inline void *tr_tick_sim_pool(tg_sim_t *sim, int id, size_t size)
{
    static double scratch[8192];
    (void)sim;
    (void)id;
    return size <= sizeof(scratch) ? (void *)scratch : (void *)0;
}

/* dash.c tr_player_double_tap (strip 0119 FilmDoubleTap): only for a tape
 * that sets film_double_tap; the arena never does. */
TG_HD static inline int tr_player_double_tap(tg_sim_t *sim, int32_t slot)
{
    (void)slot;
    return TG_UNPORTED(sim, 20733);
}

/* lava_honey.c tr_player_shimmer_collision (Player.ShimmerCollision
 * Player.cs:19526): no shimmer in the arena. */
TG_HD static inline int tr_player_shimmer_collision(tg_sim_t *sim, int32_t slot, int fall_through,
                                                    int ignore_plats, int no_collision)
{
    (void)slot; (void)fall_through; (void)ignore_plats; (void)no_collision;
    return TG_UNPORTED(sim, 19526);
}

/* find_frame_styles.c tr_npc_find_frame_is_town_like_type: no covered
 * fighter (zombies) is town-like. */
TG_HD static inline int tr_npc_find_frame_is_town_like_type(int32_t type)
{
    (void)type;
    return 0;
}

/* AI_015's per-tick slime dust (ai_style_015.c style15_slime_dust, NPC.cs
 * 15932-15935): NewDust 4, then noGravity and velocity * 0.5. */
TG_HD static TG_FN int style15_slime_dust(tg_sim_t *sim, tg_npc_t *npc)
{
    int32_t idx = TG_DUST_DUMMY;
    int rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 4,
                         npc->velocity.x, npc->velocity.y, 255, npc->scale * 1.2f, &idx);
    tg_dust_t *d;
    if (rc != TG_OK)
        return rc;
    d = tg_dust_at(sim, idx);
    if (d) {
        d->no_gravity = 1;
        d->vx *= 0.5f;
        d->vy *= 0.5f;
    }
    return TG_OK;
}

/* AI_015's Collision.CanHitLine(Center, 0, 0, player.Center, 0, 0)
 * (ai_style_015.c can_hit_line_centers, NPC.cs 15790) on the slim's
 * CanHitLine (arena_combat_cq.h: the same live tileSolid tables fill_cq
 * binds). */
TG_HD static TG_FN int can_hit_line_centers(tg_sim_t *sim, const tg_npc_t *npc, const tg_player_t *pl)
{
    float nx = npc->position.x + (float)(npc->width / 2);
    float ny = npc->position.y + (float)(npc->height / 2);
    float px = pl->position.x + (float)(pl->width / 2);
    float py = pl->position.y + (float)(pl->height / 2);
    return tg_collision_can_hit_line(sim, nx, ny, 0, 0, px, py, 0, 0);
}

TG_HD static TG_FN int tr_npc_set_defaults_keep_place(tg_sim_t *sim, tg_npc_t *npc, int32_t type)
{
    return tg_npc_set_defaults_keep_place(sim, npc, type);
}

TG_HD static TG_FN int tr_npc_frame_height(tg_sim_t *sim, int32_t type, int32_t *num)
{
    return tg_npc_frame_height(sim, type, num);
}

/* npc.h tr_npc_hit_info_t (NPC.StrikeNPC HitInfo), for the stubbed
 * tr_npc_strike_npc_hit's prototype. */
#ifndef TR_NPC_HIT_INFO_T_DEFINED
#define TR_NPC_HIT_INFO_T_DEFINED
typedef struct {
    int32_t source_damage;
    int32_t damage;
    int crit;
    float knockback;
    int32_t hit_direction;
    int instant_kill;
    int hide_combat_text;
} tr_npc_hit_info_t;
#endif

/* ai_style_006.c worm_die (NPC.cs 38717-38781: life = 0, HitEffect(),
 * checkDead(), active = false) and worm_retype (NPC.cs 38797-38823: an EoW
 * body becomes a head or a tail through SetDefaultsKeepPlayerInteraction,
 * life scaled) on the slim record. */
namespace tgl_npc_ai006 {
/* copy_interactions (a split's new head / tail keeps the hit history). */
TG_HD static inline void copy_interactions(tg_npc_t *dst, const tg_npc_t *src)
{
    dst->player_interaction = src->player_interaction;
    dst->last_interaction = src->last_interaction;
}
TG_HD static TG_FN int worm_die(tg_sim_t *sim, tg_npc_t *npc, int32_t line)
{
    int rc;
    (void)line;
    npc->life = 0;
    rc = tg_c_hit_effect(sim, npc, 0, 10.0); /* HitEffect() defaults, NPC.cs 66043 */
    if (rc != TG_OK)
        return rc;
    rc = tg_c_check_dead(sim, npc);
    if (rc != TG_OK)
        return rc;
    npc->active = 0;
    return TG_OK;
}
TG_HD static TG_FN int worm_retype(tg_sim_t *sim, tg_npc_t *npc, int32_t new_type, int keep_ai0)
{
    float frac = (float)npc->life / (float)npc->life_max;
    float keep_ai = keep_ai0 ? npc->ai[0] : npc->ai[1];
    int32_t who = npc->who_am_i;
    int rc;
    tg_npc_t before = *npc;
    rc = tg_npc_set_defaults_keep_place(sim, npc, new_type);
    if (rc != TG_OK)
        return rc;
    npc->player_interaction = before.player_interaction;
    npc->velocity = before.velocity;
    npc->old_velocity = before.old_velocity;
    npc->old_position = before.old_position;
    npc->direction_y = before.direction_y;
    npc->old_direction_y = before.old_direction_y;
    npc->frame = before.frame;
    npc->last_interaction = before.last_interaction;
    npc->immune = before.immune;
    npc->life = (int32_t)((float)npc->life_max * frac);
    if (keep_ai0)
        npc->ai[0] = keep_ai;
    else
        npc->ai[1] = keep_ai;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TG_OK)
        return rc;
    npc->net_update = 1;
    npc->who_am_i = who;
    npc->alpha = 0;
    return TG_OK;
}
}
/* ai_style_009.c's checkDead (Vile Spit's instant kill): the slim's. */
namespace tgl_npc_ai009 {
TG_HD static TG_FN int tr_npc_check_dead(tg_sim_t *sim, tg_npc_t *npc)
{
    return tg_c_check_dead(sim, npc);
}
}

#include "arena_wg.h"
#include "arena_player_gen.inc"

/* ---- dust collision tests (arena_dust.h) ----------------------------------- */

/* dust_update.c solid_coll: Collision.SolidCollision on a fresh context. */
TG_HD static TG_FN int tg_dust_solid_coll(tg_sim_t *sim, float x, float y, int32_t w, int32_t h)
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
TG_HD static TG_FN int tg_dust_wet_coll(tg_sim_t *sim, float x, float y, int32_t w, int32_t h)
{
    tr_vec2_t pos;
    pos.x = x;
    pos.y = y;
    return tr_tick_wet_collision(sim, pos, w, h);
}

/* Replacements for skipped helpers that call a lift's private functions
 * (arena_player_post.h): after the bodies; in -rdc builds, in the lift's
 * own unit (build_rdc.sh). */
#ifndef TG_RDC
#include "arena_player_post.h"
#endif

#endif
