/* Player.ItemCheck melee swing (useStyle 1) plus consume/shoot/place/tools.
 * Oracle: Player.cs ItemCheck 35545, ItemCheck_Inner 35553,
 * ItemCheck_StartActualUse 42426, ItemCheck_ApplyUseStyle_Inner 41822,
 * ItemCheck_GetMeleeHitbox 37609, ItemCheck_MeleeHitNPCs 36820,
 * ProcessHitAgainstNPC 36840. Consume helpers live in item_consume.c.
 * UseMiningTools lives in item_tools.c.
 * Dedicated-server netMode 0.
 */

#include "terraria/player/player.h"
#include "terraria/player/fishing.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_NPC_SLOTS = 200
};

static int32_t cs_math_round(double x)
{
    /* System.Math.Round MidpointRounding.ToEven. */
    double floor_v;
    double diff;
    int64_t n;

    floor_v = floor(x);
    diff = x - floor_v;
    if (diff > 0.5)
        return (int32_t)(floor_v + 1.0);
    if (diff < 0.5)
        return (int32_t)floor_v;
    n = (int64_t)floor_v;
    if ((n % 2) == 0)
        return (int32_t)n;
    return (int32_t)(n + 1);
}

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

static int cced(const tr_tick_player_t *p)
{
    /* Player.CCed Player.cs 2321. */
    if (!p->frozen && !p->webbed)
        return p->stoned ? 1 : 0;
    return 1;
}

static int item_is_air(const tr_tick_item_t *it)
{
    /* Item.IsAir Item.cs 875. */
    if (it->type > 0)
        return it->stack <= 0 ? 1 : 0;
    return 1;
}

static int item_not_same(const tr_tick_item_t *a, const tr_tick_item_t *b)
{
    /* Item.IsNotTheSameAs Item.cs 50709. */
    if (a->net_id == b->net_id && a->stack == b->stack)
        return a->prefix != b->prefix ? 1 : 0;
    return 1;
}

static int32_t get_weapon_damage(const tr_tick_item_t *it)
{
    /* Player.GetWeaponDamage Player.cs 43705. Default StatModifier. */
    int32_t v;

    v = tr_f32_to_i32((float)it->damage + 5.0e-6f);
    if (v < 0)
        v = 0;
    return v;
}

static int32_t get_weapon_crit(const tr_tick_item_t *it)
{
    /* Player.GetWeaponCrit Player.cs 43684. Melee class crit is 4. */
    float crit;

    crit = (float)it->crit + 4.0f;
    return tr_f32_to_i32(crit + 5.0e-6f);
}

static float get_weapon_knockback(const tr_tick_item_t *it)
{
    /* Player.GetWeaponKnockback Player.cs 43657. Default modifier. */
    if (it->knock_back < 0.0f)
        return 0.0f;
    return it->knock_back;
}

static int32_t total_animation_time(const tr_tick_item_t *it, float multiplier)
{
    /* CombinedHooks.TotalAnimationTime CombinedHooks.cs 265 with
     * TotalUseSpeedMultiplier 1, then times tileSpeed/wallSpeed. */
    int32_t use_time;
    int32_t use_anim;
    int32_t multiplied;
    int32_t relative;
    float result;

    use_time = it->use_time;
    use_anim = it->use_animation;
    if (use_time < 1)
        use_time = 1;
    if (use_anim < 1)
        use_anim = 1;
    multiplied = use_time;
    if (multiplied < 1)
        multiplied = 1;
    relative = multiplied * use_anim / use_time;
    if (relative < 1)
        relative = 1;
    result = (float)relative / (float)use_anim;
    use_anim = tr_f32_to_i32((float)it->use_animation * multiplier * result);
    if (use_anim < 1)
        use_anim = 1;
    return use_anim;
}

static int32_t damage_var(tr_tick_sim_t *sim, float dmg, int32_t percent)
{
    /* Main.DamageVar Main.cs 57325. luck == 0 skips reroll. */
    int32_t roll;
    float num;

    roll = tr_rng_next_range(&sim->main_rand, -percent, percent + 1, 57327u);
    num = dmg * (1.0f + (float)roll * 0.01f);
    return cs_math_round((double)num);
}

static int can_auto_reuse(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                          const tr_tick_item_t *it, int *out)
{
    /* Player.CanAutoReuseItem Player.cs 43267. */
    *out = 0;
    if (it->auto_reuse) {
        *out = 1;
        return TR_TICK_OK;
    }
    if (p->auto_reuse_glove)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CanAutoReuseItem glove Player.cs:43276");
    if (p->auto_reuse_all_weapons && it->damage > 0
        && (!it->channel || !p->channel))
        *out = 1;
    return TR_TICK_OK;
}

static int check_can_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                         const tr_tick_item_t *it, int *out)
{
    /* Player.ItemCheck_CheckCanUse Player.cs 42657. */
    return tr_player_item_check_can_use(sim, p, it, out);
}

static int emit_held_item_light(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *it)
{
    int32_t max_value;
    int32_t draw;

    /* ItemCheck_EmitHeldItemLight Player.cs 41164. Dust.NewDust is
     * presentation; the Next(maxValue) gate still runs on netMode 0. */
    if (!((tr_item_sets_torches(it->type) && !p->wet)
          || tr_item_sets_water_torches(it->type)))
        return TR_TICK_OK;
    if (p->pulley || p->happy_fun_torch_time)
        return TR_TICK_OK;
    max_value = 30;
    if (p->item_animation > 0)
        max_value = 7;
    draw = tr_rng_next_max(&sim->main_rand, max_value, 41221u);
    if (draw == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitHeldItemLight Dust Player.cs:41222");
    return TR_TICK_OK;
}

static int start_actual_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    int32_t i;
    int32_t frames;
    float multiplier;

    /* Player.ItemCheck_StartActualUse Player.cs 42426. */
    if (it->pick > 0 || it->axe > 0 || it->hammer > 0 || it->type == 4711)
        p->tool_time = 1;
    if (p->grappling[0] > -1) {
        p->pulley = 0;
        p->pulley_dir = 1;
    }
    if (p->grappling[0] > -1
        || tr_item_defaults_use_turn_on_animation_start((uint32_t)it->type)) {
        if (p->control_right)
            p->direction = 1;
        else if (p->control_left)
            p->direction = -1;
    }
    /* StartChanneling Player.cs 43325. */
    if (it->channel) {
        p->channel = 1;
        p->channel_shot_cache.projectile_type_expected = it->shoot;
    }
    p->attack_cd = 0;
    /* ResetMeleeHitCooldowns Player.cs 36795. */
    if (sim->world.my_player == p->who_am_i) {
        for (i = 0; i < TR_NPC_SLOTS; i++)
            p->melee_npc_hit_cooldown[i] = 0;
    }
    /* ApplyItemAnimation Player.cs 3109 / 3140. */
    if (it->create_tile >= 0)
        multiplier = p->tile_speed;
    else if (it->create_wall >= 0)
        multiplier = p->wall_speed;
    else
        multiplier = 1.0f;
    frames = total_animation_time(it, multiplier);
    p->item_animation = frames;
    p->item_animation_max = frames;
    p->reuse_delay = it->reuse_delay;
    /* UseSound PlaySound is culled under Main.dedServ SoundEngine.cs 87. */
    (void)tr_item_sets_skips_initial_use_sound;
    return TR_TICK_OK;
}

static int apply_use_style_1(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             const tr_tick_item_t *it, int32_t frame_w,
                             int32_t frame_h, float mount_offset)
{
    float num;
    int claw;

    /* ItemCheck_ApplyUseStyle_Inner Player.cs 41822. */
    if (sim->world.ded_serv)
        return TR_TICK_OK;
    if (it->use_style != 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyUseStyle useStyle %d Player.cs:41827",
                                (int)it->use_style);
    claw = 0;
    if (it->type > -1 && it->type < 5546)
        claw = sim->world.item_claw[it->type] ? 1 : 0;
    if (claw)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyUseStyle claw Player.cs:41828");
    if ((double)p->item_animation < (double)p->item_animation_max * 0.333) {
        num = 10.0f;
        if (frame_w > 32)
            num = 14.0f;
        if (frame_w >= 52)
            num = 24.0f;
        if (frame_w >= 64)
            num = 28.0f;
        if (frame_w >= 92)
            num = 38.0f;
        if (it->type == 2330 || it->type == 2320 || it->type == 2341)
            num += 8.0f;
        if (it->type == 671)
            num += 12.0f;
        p->item_location.x = p->position.x + (float)p->width * 0.5f
            + ((float)frame_w * 0.5f - num) * (float)p->direction;
        p->item_location.y = p->position.y + 24.0f + mount_offset;
    } else if ((double)p->item_animation
               < (double)p->item_animation_max * 0.666) {
        num = 10.0f;
        if (frame_w > 32)
            num = 18.0f;
        if (frame_w >= 52)
            num = 24.0f;
        if (frame_w >= 64)
            num = 28.0f;
        if (frame_w >= 92)
            num = 38.0f;
        if (it->type == 2330 || it->type == 2320 || it->type == 2341)
            num += 4.0f;
        if (it->type == 671)
            num += 6.0f;
        p->item_location.x = p->position.x + (float)p->width * 0.5f
            + ((float)frame_w * 0.5f - num) * (float)p->direction;
        num = 10.0f;
        if (frame_h > 32)
            num = 8.0f;
        if (frame_h > 52)
            num = 12.0f;
        if (frame_h > 64)
            num = 14.0f;
        if (it->type == 2330 || it->type == 2320 || it->type == 2341)
            num += 4.0f;
        if (it->type == 671)
            num += 10.0f;
        p->item_location.y = p->position.y + num + mount_offset;
    } else {
        num = 6.0f;
        if (frame_w > 32)
            num = 14.0f;
        if (frame_w >= 48)
            num = 18.0f;
        if (frame_w >= 52)
            num = 24.0f;
        if (frame_w >= 64)
            num = 28.0f;
        if (frame_w >= 92)
            num = 38.0f;
        if (it->type == 2330 || it->type == 2320 || it->type == 2341)
            num += 4.0f;
        if (it->type == 671)
            num += 8.0f;
        p->item_location.x = p->position.x + (float)p->width * 0.5f
            - ((float)frame_w * 0.5f - num) * (float)p->direction;
        num = 10.0f;
        if (frame_h > 32)
            num = 10.0f;
        if (frame_h > 52)
            num = 12.0f;
        if (frame_h > 64)
            num = 14.0f;
        if (it->type == 2330 || it->type == 2320 || it->type == 2341)
            num += 4.0f;
        if (it->type == 671)
            num += 8.0f;
        p->item_location.y = p->position.y + num + mount_offset;
    }
    if (it->type > -1 && tr_item_sets_uses_better_melee_item_location(it->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UsesBetterMeleeItemLocation Player.cs:41959");
    p->item_rotation = ((float)p->item_animation / (float)p->item_animation_max
                        - 0.5f)
        * (float)(-p->direction) * 3.5f
        - (float)p->direction * 0.3f;
    if (p->grav_dir == -1.0f) {
        p->item_rotation = 0.0f - p->item_rotation;
        p->item_location.y = p->position.y + (float)p->height
            + (p->position.y - p->item_location.y);
    }
    return TR_TICK_OK;
}

static float adjusted_item_scale(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                 const tr_tick_item_t *it)
{
    /* Player.GetAdjustedItemScale Player.cs 35518. */
    (void)sim;
    if (p->melee_scale_glove)
        return it->scale * 1.1f;
    return it->scale;
}

static int get_melee_hitbox(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            const tr_tick_item_t *it, int *dont_attack,
                            int32_t *rx, int32_t *ry, int32_t *rw, int32_t *rh)
{
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    float scale;

    /* ItemCheck_GetMeleeHitbox Player.cs 37609. */
    *dont_attack = 0;
    x = tr_f32_to_i32(p->item_location.x);
    y = tr_f32_to_i32(p->item_location.y);
    w = 32;
    h = 32;
    if (!sim->world.ded_serv)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED GetMeleeHitbox client frame Player.cs:37613");
    scale = adjusted_item_scale(sim, p, it);
    w = tr_f32_to_i32((float)w * scale);
    h = tr_f32_to_i32((float)h * scale);
    if (p->direction == -1)
        x -= w;
    if (p->grav_dir == 1.0f)
        y -= h;
    if (it->use_style == 1) {
        if ((double)p->item_animation
            < (double)p->item_animation_max * 0.333) {
            if (p->direction == -1)
                x -= tr_f64_to_i32((double)w * 1.4 - (double)w);
            w = tr_f64_to_i32((double)w * 1.4);
            y += tr_f64_to_i32((double)h * 0.5 * (double)p->grav_dir);
            h = tr_f64_to_i32((double)h * 1.1);
        } else if (!((double)p->item_animation
                     < (double)p->item_animation_max * 0.666)) {
            if (p->direction == 1)
                x -= tr_f64_to_i32((double)w * 1.2);
            w *= 2;
            y -= tr_f64_to_i32(((double)h * 1.4 - (double)h)
                               * (double)p->grav_dir);
            h = tr_f64_to_i32((double)h * 1.4);
        }
    } else if (it->use_style == 3) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED GetMeleeHitbox useStyle 3 Player.cs:37665");
    }
    if (it->type == 1450)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED GetMeleeHitbox 1450 Player.cs:37687");
    if (it->type == 3542)
        *dont_attack = 1;
    if (it->type == 3779)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED GetMeleeHitbox 3779 Player.cs:37711");
    *rx = x;
    *ry = y;
    *rw = w;
    *rh = h;
    return TR_TICK_OK;
}

static int cut_tiles(tr_tick_sim_t *sim, const tr_tick_item_t *it,
                     int32_t rx, int32_t ry, int32_t rw, int32_t rh)
{
    int32_t min_x;
    int32_t max_x;
    int32_t min_y;
    int32_t max_y;
    int32_t i;
    int32_t j;
    uint16_t type;
    uint16_t wall;
    int active;
    const tr_world_t *w;
    size_t id;

    /* ItemCheck_CutTiles Player.cs 37214. */
    (void)it;
    min_x = rx / 16;
    max_x = (rx + rw) / 16 + 1;
    min_y = ry / 16;
    max_y = (ry + rh) / 16 + 1;
    if (!sim->ck || !sim->ck->world_owned)
        return TR_TICK_OK;
    w = &sim->ck->world;
    if (min_x < 0)
        min_x = 0;
    if (min_y < 0)
        min_y = 0;
    if (max_x > w->width)
        max_x = w->width;
    if (max_y > w->height)
        max_y = w->height;
    for (i = min_x; i < max_x; i++) {
        for (j = min_y; j < max_y; j++) {
            if (!w->tile_type || !w->state)
                continue;
            id = tr_tile_id(w, i, j);
            type = w->tile_type[id];
            wall = w->wall_type ? w->wall_type[id] : 0;
            (void)wall;
            active = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
            if (!active)
                continue;
            if (!tr_tile_sets_main_tile_cut((int32_t)type))
                continue;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ItemCheck_CutTiles Player.cs:37223");
        }
    }
    return TR_TICK_OK;
}

static int player_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                              const tr_tick_npc_t *n)
{
    tr_collision_query_t cq;
    float pcx;
    float pcy;
    float ncx;
    float ncy;
    int hit;

    /* Player.CanHit Player.cs 35486. */
    if (!sim->ck)
        return 1;
    tr_collision_query_init(&cq, &sim->ck->world);
    hit = tr_collision_can_hit(&cq, p->position.x, p->position.y, p->width,
                               p->height, n->position.x, n->position.y,
                               n->width, n->height);
    if (hit)
        return 1;
    pcx = p->position.x + (float)p->width * 0.5f
        + (float)(p->direction * p->width / 2);
    pcy = p->position.y + (float)p->height * 0.5f
        + p->grav_dir * (float)(-p->height) / 3.0f;
    ncx = n->position.x + (float)n->width * 0.5f;
    ncy = n->position.y + (float)n->height * 0.5f - (float)(n->height / 3);
    if (tr_collision_can_hit_line(&cq, pcx, pcy, 0, 0, ncx, ncy, 0, 0))
        return 1;
    ncy = n->position.y + (float)n->height * 0.5f;
    if (tr_collision_can_hit_line(&cq, pcx, pcy, 0, 0, ncx, ncy, 0, 0))
        return 1;
    pcy = p->position.y + (float)p->height * 0.5f;
    ncy = n->position.y + (float)n->height * 0.5f + (float)(n->height / 3);
    if (tr_collision_can_hit_line(&cq, pcx, pcy, 0, 0, ncx, ncy, 0, 0))
        return 1;
    return 0;
}

static int process_hit_npc(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           const tr_tick_item_t *it, int32_t rx, int32_t ry,
                           int32_t rw, int32_t rh, int32_t original_damage,
                           float knock_back, int32_t npc_index)
{
    tr_tick_npc_t *n;
    int32_t nx;
    int32_t ny;
    int flag;
    int flag3;
    int32_t weapon_crit;
    int32_t banner;
    float source;
    int32_t varied;
    int32_t defense;
    float damage;
    tr_npc_hit_info_t hit;
    int32_t dmg_done;
    int rc;
    int32_t cd;

    n = &sim->npcs[npc_index];
    /* ProcessHitAgainstNPC Player.cs 36840. */
    if (n->dont_take_damage || (p->dont_hurt_critters
                                && tr_npc_sets_counts_as_critter(n->type))) {
        /* ZappingJellyfish TakeDamageFromJellyfish stays closed. */
        return TR_TICK_OK;
    }
    if (n->friendly)
        return TR_TICK_OK;
    nx = tr_f32_to_i32(n->position.x);
    ny = tr_f32_to_i32(n->position.y);
    flag = (rx < nx + n->width && rx + rw > nx && ry < ny + n->height
            && ry + rh > ny) ? 1 : 0;
    if (it->type == 121)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED volcano melee Player.cs:36865");
    if (!flag)
        return TR_TICK_OK;
    if (!n->no_tile_collide && !player_can_hit_npc(sim, p, n))
        return TR_TICK_OK;
    /* GetIncomingStrikeModifiers + standard crit Player.cs 36881. */
    flag3 = 0;
    weapon_crit = get_weapon_crit(it);
    if (tr_rng_next_range(&sim->main_rand, 1, 101, 36891u) <= weapon_crit)
        flag3 = 1;
    if (p->parry_damage_buff && it->damage > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED parryDamageBuff Player.cs:36903");
    if (it->type == 426 || it->type == 5096 || it->type == 671
        || it->type == 5129 || it->type == 3258 || it->type == 5382)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED special melee type Player.cs:36909");
    if (p->melee_enchant > 0 || p->frost_burn || p->magma_stone)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StatusToNPC enchant Player.cs:4622");
    if (n->life > 5) {
        if (p->on_hit_titanium_storm || p->on_hit_dodge || p->on_hit_regen
            || p->on_hit_petal)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED OnHit Player.cs:4905");
    }
    /* ToHitInfo GetDamage NPC.TML.Hit.cs 203. */
    source = (float)original_damage;
    if (source < 1.0f)
        source = 1.0f;
    damage = source;
    varied = damage_var(sim, damage, 15);
    damage = (float)varied;
    defense = n->defense;
    if (defense < 0)
        defense = 0;
    damage = damage - (float)defense * 0.5f;
    if (damage < 1.0f)
        damage = 1.0f;
    if (flag3)
        damage *= 2.0f;
    varied = tr_f32_to_i32(damage);
    if (varied < 1)
        varied = 1;
    memset(&hit, 0, sizeof(hit));
    hit.source_damage = tr_f32_to_i32(source);
    if (hit.source_damage < 1)
        hit.source_damage = 1;
    hit.damage = varied;
    hit.crit = flag3;
    hit.knockback = knock_back * n->knock_back_resist;
    hit.hit_direction = p->direction;
    rc = tr_npc_strike_npc_hit(sim, npc_index, &hit, 0, 0, &dmg_done);
    if (rc != TR_TICK_OK)
        return rc;
    if (it->type == 3211 || it->type == 3106 || it->type == 5094
        || it->type == 795 || it->type == 121 || it->type == 5097
        || it->type == 1123 || it->type == 155)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects Player.cs:37031");
    if (p->beetle_offense || p->has_lucky_coin)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyNPCOnHitEffects extra Player.cs:37042");
    banner = 0;
    if (n->net_id >= -10)
        banner = n->net_id;
    else
        banner = n->type;
    /* Item.NPCtoBanner Item.cs 1897. Blue Slime netID 1 -> banner 69.
     * Slime netID variants (-1..-10) fall through to default 0. */
    if (banner == 1 || banner == 302 || banner == 333 || banner == 334
        || banner == 335 || banner == 336)
        banner = 69;
    else if (n->type == 1)
        banner = 0;
    else if (banner != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED NPCtoBanner %d Item.cs:1897",
                                (int)banner);
    if (banner >= 0)
        p->last_creature_hit = banner;
    if (p->acc_dream_catcher)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED addDPS Player.cs:37009");
    /* SetMeleeHitCooldown Player.cs 36817. */
    p->melee_npc_hit_cooldown[npc_index] = p->item_animation;
    /* ApplyAttackCooldown Player.cs 37019. */
    cd = tr_f64_to_i32((double)p->item_animation_max * 0.33);
    if (cd < 1)
        cd = 1;
    p->attack_cd = cd;
    (void)dmg_done;
    return TR_TICK_OK;
}

static int melee_hit_npcs(tr_tick_sim_t *sim, tr_tick_player_t *p,
                          const tr_tick_item_t *it, int32_t rx, int32_t ry,
                          int32_t rw, int32_t rh, int32_t original_damage,
                          float knock_back)
{
    int32_t i;
    tr_tick_npc_t *n;
    int rc;

    /* ItemCheck_MeleeHitNPCs Player.cs 36820. */
    for (i = 0; i < TR_NPC_SLOTS && i < sim->npc_count; i++) {
        n = &sim->npcs[i];
        if (!n->active)
            continue;
        if (n->immune[p->who_am_i] != 0)
            continue;
        if (p->melee_npc_hit_cooldown[i] > 0)
            continue;
        if (p->attack_cd > 0)
            continue;
        n->position.x += n->net_offset.x;
        n->position.y += n->net_offset.y;
        rc = process_hit_npc(sim, p, it, rx, ry, rw, rh, original_damage,
                             knock_back, i);
        n->position.x -= n->net_offset.x;
        n->position.y -= n->net_offset.y;
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int owner_only_code(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           tr_tick_item_t *it, int32_t weapon_damage)
{
    int flag;
    int dont_attack;
    int32_t rx = 0;
    int32_t ry = 0;
    int32_t rw = 0;
    int32_t rh = 0;
    float knock_back;
    int32_t i;
    int rc;

    /* ItemCheck_OwnerOnlyCode Player.cs 36234. */
    flag = 1;
    if ((it->type == 65 || it->type == 676 || it->type == 723 || it->type == 724
         || it->type == 757 || it->type == 674 || it->type == 675
         || it->type == 989 || it->type == 1226 || it->type == 1227)
        && !(p->item_animation == p->item_animation_max && p->item_animation > 0))
        flag = 0;
    if (it->type == 5097 || it->type == 5094 || it->type == 795
        || it->type == 121 || it->type == 155)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED OwnerOnly special type Player.cs:36241");
    if (it->type == 3852 || it->type == 5451)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED OwnerOnly type %d Player.cs:36256",
                                (int)it->type);
    if (!tr_item_defaults_use_limit_per_animation_is_null((uint32_t)it->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED useLimitPerAnimation Player.cs:36283");
    if (it->shoot > 0 && tr_proj_sets_minion_targetting_feature(it->shoot)
        && p->alt_function_use == 2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MinionAltFeatureUse Player.cs:41124");
    if (it->shoot > 0 && tr_proj_sets_turret_feature(it->shoot)
        && p->alt_function_use == 2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TurretAltFeatureUse Player.cs:41135");
    {
        int flag2 = (p->item_animation > 0 && p->item_time == 0 && flag) ? 1 : 0;
        if (it->shoots_every_use)
            flag2 = (p->item_animation == p->item_animation_max
                     && p->item_animation > 0) ? 1 : 0;
        if (it->shoot > 0 && flag2) {
            rc = tr_player_item_check_shoot(sim, p, it, weapon_damage);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    if (it->type == 509 || it->type == 510 || it->type == 849 || it->type == 850
        || it->type == 851 || it->type == 3612 || it->type == 3620
        || it->type == 3625)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseWiringTools Player.cs:39046");
    if (it->type == 4049)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseLawnMower Player.cs:39213");
    /* ItemCheck_PlayInstruments Player.cs 38846. Headless early-out is
     * off; Zoom is 1 after the dedicated stub. Writes musicDist. */
    {
        float vx;
        float vy;
        float dx;
        float dy;
        float dist;
        float denom;

        vx = p->position.x + (float)p->width * 0.5f;
        vy = p->position.y + (float)p->height * 0.5f;
        dx = (float)sim->world.mouse_x + sim->world.screen_position.x - vx;
        dy = (float)sim->world.mouse_y + sim->world.screen_position.y - vy;
        dist = (float)sqrt((double)dx * (double)dx + (double)dy * (double)dy);
        denom = (float)sim->world.screen_height / 1.0f;
        dist /= denom / 2.0f;
        if (dist > 1.0f)
            dist = 1.0f;
        p->music_dist = dist;
        if (p->item_animation > 0 && p->item_time == 0
            && (it->type == 508 || it->type == 507))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED PlayInstruments harp Player.cs:38860");
        /* Player.cs 38888-38913. Sound path only if mouseLeft && mouseLeftRelease. */
        if (p->item_animation > 0 && !p->mouse_interface
            && sim->world.mouse_left && sim->world.mouse_left_release) {
            if (it->type == 1305 || it->type == 4057 || it->type == 4372
                || it->type == 4715 || it->type == 4673)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED PlayInstruments type %d Player.cs:38891",
                                        (int)it->type);
        }
    }
    if ((it->type >= 205 && it->type <= 207) || it->type == 1128
        || it->type == 3031 || it->type == 3032 || it->type == 4820
        || it->type == 4872 || it->type == 5302 || it->type == 5303
        || it->type == 5304 || it->type == 5364)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseBuckets Player.cs:38698");
    if (!p->channel)
        p->tool_time = p->item_time;
    else
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED channel toolTime Player.cs:36306");
    /* ItemCheck_TryDestroyingDrones is a no-op without a drone projectile. */
    if (it->pick > 0 || it->axe > 0 || it->hammer > 0 || it->type == 4711) {
        rc = tr_tick_player_item_check_use_mining_tools(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 1326 || it->type == 5335)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseTeleportRod Player.cs:38011");
    if (it->type == 29 || it->type == 109 || it->type == 1291) {
        rc = tr_player_item_check_use_life_mana_crystals(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 361 || it->type == 602 || it->type == 1315 || it->type == 1844
        || it->type == 1958 || it->type == 2767 || it->type == 4271)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseEventItems Player.cs:36540");
    rc = tr_player_item_check_use_boss_spawners(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    if (it->type == 4382 || it->type == 5336)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseCombatBook Player.cs:37888");
    /* PlaceThing Player.cs 32716. Dirt/torch/wall live in item_place.c. */
    rc = tr_player_place_thing(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    if (it->make_npc > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ReleaseCritter Player.cs:36332");
    if (((it->damage < 0 || it->type <= 0 || it->no_melee)
         && it->type != 1450 && !tr_item_sets_catching_tool(it->type)
         && it->type != 3542 && it->type != 3779)
        || p->item_animation <= 0)
        return TR_TICK_OK;
    rc = get_melee_hitbox(sim, p, it, &dont_attack, &rx, &ry, &rw, &rh);
    if (rc != TR_TICK_OK)
        return rc;
    if (dont_attack)
        return TR_TICK_OK;
    if (it->type == 989)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 989 Player.cs:37312");
    if (tr_item_sets_catching_tool(it->type)) {
        rc = tr_player_item_check_catch_critters(sim, p, it, rx, ry, rw, rh);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if (it->type == 3183 || it->type == 4821)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CutTiles bug net Player.cs:36367");
    if (it->damage > 0) {
        /* UpdateMeleeHitCooldowns Player.cs 36804. */
        if (sim->world.my_player == p->who_am_i) {
            for (i = 0; i < TR_NPC_SLOTS; i++)
                p->melee_npc_hit_cooldown[i]--;
        }
        knock_back = get_weapon_knockback(it);
        rc = cut_tiles(sim, it, rx, ry, rw, rh);
        if (rc != TR_TICK_OK)
            return rc;
        rc = melee_hit_npcs(sim, p, it, rx, ry, rw, rh, weapon_damage,
                            knock_back);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->hostile)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED MeleeHitPVP Player.cs:36671");
        if (it->type == 787)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED EmitHammush Player.cs:37132");
    }
    (void)flag;
    return TR_TICK_OK;
}

static int item_check_inner(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_item_t *item;
    tr_tick_item_t *item2;
    int32_t weapon_damage;
    int can_use;
    int rc;
    int auto_reuse;
    float mount_offset;

    if (cced(p)) {
        p->channel = 0;
        p->item_animation = 0;
        p->item_animation_max = 0;
        return TR_TICK_OK;
    }
    if (p->selected_item < 0 || p->selected_item >= TR_PLAYER_INVENTORY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "selectedItem out of range Player.cs:35562");
    item = &p->inventory[p->selected_item];
    mount_offset = 0.0f;
    if (p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED HeightOffsetHitboxCenter mount Player.cs:2241");
    if (p->portable_stool_info.is_in_use)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED HeightOffsetHitboxCenter stool Player.cs:2244");
    /* PlayerInput.ShouldFastUseItem is false on the dedicated step. */
    if (item->fishing_pole > 0) {
        int frc = tr_player_fishing_cursor_icon(sim, p, item);
        if (frc != TR_TICK_OK)
            return frc;
    }
    if (item->type == 779 || item->type == 5134)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ammo cursor icon Player.cs:35580");

    /* DecrementItemAnimation Player.cs 35744. TML order. */
    if (p->item_animation > 0) {
        p->item_animation--;
        /* TryEndingFastUse is presentation. */
    }
    /* DecrementItemTime Player.cs 35756. */
    if (p->item_time > 0) {
        p->item_time--;
        if (p->item_time == 0 && p->who_am_i == sim->world.my_player
            && !p->just_dropped_an_item) {
            if (item->type == 65 || item->type == 724 || item->type == 989
                || item->type == 1226)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED EmitMaxManaEffect Player.cs:35762");
        }
    }

    /* ReuseDelayAndAnimationStart Player.cs 35650. */
    if (p->item_animation == 0 && p->reuse_delay == 0
        && (!p->control_use_item || p->select_item_on_next_use))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SmartSelectLookup Player.cs:35653");
    if (p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ItemCheck_HandleMount Player.cs:43294");
    weapon_damage = get_weapon_damage(item);
    rc = can_auto_reuse(sim, p, item, &auto_reuse);
    if (rc != TR_TICK_OK)
        return rc;
    if (auto_reuse)
        p->release_use_item = 1;
    {
        int frc = tr_player_fishing_hack_hold_styles(sim, p, item);
        if (frc != TR_TICK_OK)
            return frc;
    }
    if (p->item_animation < 0)
        p->item_animation = 0;
    if (p->item_time < 0)
        p->item_time = 0;
    if (p->item_animation == 0 && p->reuse_delay > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyReuseDelay Player.cs:35778");
    /* UpdatePlacementPreview Player.cs 36201. Dirt 0 and torch 4 skip. */
    if (p->who_am_i == sim->world.my_player && p->item_animation == 0) {
        if (item->create_tile != 0 && item->create_tile != 4
            && item->create_tile >= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdatePlacementPreview Player.cs:36201");
    }
    if (p->item_animation == 0 && p->alt_function_use == 2)
        p->alt_function_use = 0;
    if (p->grav_dir == -1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED golf club gravDir Player.cs:35685");
    if (p->control_use_item && p->release_use_item && p->item_animation == 0
        && item->use_style != 0) {
        if (p->alt_function_use == 1)
            p->alt_function_use = 2;
        if (item->shoot == 0)
            p->item_rotation = 0.0f;
        rc = check_can_use(sim, p, item, &can_use);
        if (rc != TR_TICK_OK)
            return rc;
        if (item->potion && can_use) {
            rc = tr_player_item_apply_potion_delay(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (item->mana > 0 && can_use && p->who_am_i == sim->world.my_player
            && item->buff_type != 0 && item->buff_time != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED item mana buff Player.cs:35699");
        if (item->shoot > 0
            && tr_proj_sets_minion_targetting_feature(item->shoot)
            && p->alt_function_use == 2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED minion targeting Player.cs:35702");
        rc = tr_player_item_apply_pet_buffs(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->who_am_i == sim->world.my_player && p->grav_dir == 1.0f
            && item->mount_type != -1)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED mount.SetMount Player.cs:35706");
        if (item->shoot >= 0
            && (tr_proj_sets_light_pet(item->shoot)
                || tr_proj_sets_main_proj_pet(item->shoot)))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED FreeUpPetsAndMinions Player.cs:35709");
        if (can_use) {
            rc = start_actual_use(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (!p->control_use_item)
        p->channel = 0;
    item2 = (p->item_animation > 0) ? &p->last_visualized_selected_item : item;
    p->composite_front_arm.enabled = 0;
    p->composite_back_arm.enabled = 0;
    if (p->item_animation > 0) {
        if (item->mana > 0) {
            rc = tr_player_item_apply_mana_regen_delay(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.ded_serv) {
            p->item_height = item->height;
            p->item_width = item->width;
        } else {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED GetDrawHitbox client Player.cs:35735");
        }
    }
    /* ReleaseUseItem Player.cs 35752. */
    p->release_use_item = p->control_use_item ? 0 : 1;
    if (p->item_animation > 0) {
        rc = apply_use_style_1(sim, p, item2, item2->width, item2->height,
                               mount_offset);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (p->is_petting_animal) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyHoldStyle petting Player.cs:41487");
    } else if (item2->hold_style != 0) {
        int frc = tr_player_fishing_apply_hold_style(sim, p, item2, mount_offset);
        if (frc != TR_TICK_OK)
            return frc;
    }
    if (!p->just_dropped_an_item) {
        rc = emit_held_item_light(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_item_sets_is_food(item->type) && p->item_animation >= 1)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED EmitFoodParticles Player.cs:36397");
        rc = tr_player_item_emit_drink_particles(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
        rc = owner_only_code(sim, p, item, weapon_damage);
        if (rc != TR_TICK_OK)
            return rc;
        if (item->hair_dye >= 0 && p->item_time == 0 && p->item_animation > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED hairDye Player.cs:35789");
        if ((item->heal_life > 0 || item->heal_mana > 0)
            && p->item_time == 0 && p->item_animation > 0) {
            rc = tr_player_item_apply_life_and_or_mana(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
            tr_player_item_apply_item_time(item, p);
        }
        if (item->buff_type > 0 && p->item_time == 0 && p->item_animation > 0) {
            if (p->who_am_i == sim->world.my_player
                && item->buff_type != 90 && item->buff_type != 27) {
                rc = tr_player_item_add_buff(sim, p, item->buff_type,
                                             item->buff_time);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            tr_player_item_apply_item_time(item, p);
        }
        if (item->type == 678 || item->type == 50 || item->type == 3124
            || item->type == 3199 || item->type == 5358 || item->type == 4263
            || item->type == 5360 || item->type == 4819 || item->type == 5361
            || item->type == 5359 || item->type == 2350 || item->type == 4870
            || item->type == 2351 || item->type == 2756) {
            rc = tr_player_item_check_recall(sim, p, p->who_am_i, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->who_am_i == sim->world.my_player) {
            if ((p->item_time_max != 0 && p->item_time == p->item_time_max)
                || (!item_is_air(item)
                    && item_not_same(item, &p->last_visualized_selected_item)))
                p->last_visualized_selected_item = *item;
        } else {
            p->last_visualized_selected_item = *item;
        }
        rc = tr_player_item_consume_stack(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
        if (item->stack <= 0 && p->item_animation == 0)
            memset(item, 0, sizeof(*item));
        if (p->selected_item == 58 && p->item_animation != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED mouseItem clone Player.cs:36188");
    }
    if (p->item_animation == 0)
        p->just_dropped_an_item = 0;
    return TR_TICK_OK;
}

int tr_tick_player_item_check(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.ItemCheck Player.cs 35545. PlayerLoader.PreItemCheck is true. */
    return item_check_inner(sim, p);
}
