/* NPC.DoDeathEvents plus the checkDead / NPCLoot prefix those events need.
 * Oracle: NPC.cs 59362-59588 (checkDead), 60119-60156 (NPCLoot),
 * 60414-60683 (DoDeathEvents), 60197-60282 (boss potions / celebrate),
 * 60307-60332 (dungeon spirit / slime rain), VanillaHitEffect for the
 * fixture types, GameContent/ItemDropRules, Item.NewItem_Inner Item.cs 50475,
 * Projectile.Damage NPC loop Projectile.cs 10313-11620.
 *
 * Overlap with npc-death-loot loot.c: tr_npc_check_dead, tr_npc_loot,
 * drop tables, DropMoney / DropHeals. Overlap with npc-combat-strike
 * combat.c: tr_npc_strike_npc and tr_npc_projectile_try_hit. Integrator
 * keeps one copy of those symbols. WorldGen.StartHardmode stays
 * fail-closed. */

#include "terraria/npc/npc.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/npc_drops.h"
#include "terraria/tables/npc_sets.h"

#include <math.h>
#include <string.h>

enum {
    DROP_DOESNT_FILL = 0,
    DROP_FAILED_ROLL = 1,
    DROP_SUCCESS = 2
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

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. */
    int32_t num;
    int32_t rx, ry, rw, rh;
    int32_t vx, vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs 2661-2672. Classic fixtures: false. */
    if (sim->world.get_good_world)
        return 1;
    if (sim->world.override_for_expert_mode)
        return 1;
    return 0;
}

static int master_mode(const tr_tick_sim_t *sim)
{
    /* Main.masterMode. Classic fixtures: false. */
    if (sim->world.override_for_master_mode)
        return 1;
    return 0;
}

static int npc_to_banner(int32_t id)
{
    /* Item.NPCtoBanner Item.cs 1897. Unlisted ids return 0. */
    if (id == 1 || id == 302 || id == 333 || id == 334 || id == 335
        || id == 336)
        return 69;
    if (id == 4 || id == 13 || id == 14 || id == 15 || id == 35
        || id == 50 || id == 266)
        return 0;
    return -1;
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

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    int32_t i;

    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static void ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v ? 1u : 0u;
}

static void ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = v;
}

static void ck_set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f)
        return;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else if (f->kind == TR_CK_KIND_I8)
        f->i8v = (int8_t)v;
}

static void ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;
    int32_t tx;
    int32_t ty;

    /* Gore.NewGore Gore.cs 1092-1260. netMode 2 returns 600 before RNG;
     * identity netMode is 0. ChildSafety.Disabled is true. Main.gore is
     * other_section; collections always-repack writes the mutated slots. */
    if (sim->world.net_mode == 2 || sim->world.game_paused
        || sim->world.world_gen_gen)
        return TR_TICK_OK;
    if (type <= 0)
        return TR_TICK_OK;
    /* GoreID.Sets.SpecialAI / LiquidDroplet extra RNG. GoreID.cs 23,
     * GoreID.TML.cs 18. Fixture types 2/7/9/10/54/55/396-401/734 are 0. */
    if (type == 860 || type == 892 || type == 893 || type == 825
        || type == 826 || type == 827 || type == 1014 || type == 1015
        || type == 1016 || (type >= 910 && type <= 925)
        || (type >= 1113 && type <= 1121)
        || (type >= 1248 && type <= 1255) || type == 1257 || type == 1278
        || type == 1007 || type == 1008 || (type >= 1087 && type <= 1093)
        || (type >= 1202 && type <= 1204) || type == 1225
        || (type >= 706 && type <= 717) || type == 943 || type == 1147
        || (type >= 1160 && type <= 1162) || (type >= 411 && type <= 430)
        || (type >= 907 && type <= 909) || type == 1201 || type == 1208
        || type == 1217 || type == 1218)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Gore.NewGore extra type=%d Gore.cs 1153",
                                (int)type);
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Gore.cs 1110");
    arr = &f->value;
    num = 600;
    for (i = 0; i < arr->n && i < 600; i++) {
        tr_ck_value_t *active;

        obj = &arr->u.seq.items[i];
        active = ck_obj_field(obj, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (num == 600)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        ck_set_u8(frame, "ColumnCount", 1);
        ck_set_u8(frame, "RowCount", 1);
        ck_set_u8(frame, "_currentColumn", 0);
        ck_set_u8(frame, "_currentRow", 0);
    }
    ck_set_u8(obj, "frameCounter", 0);
    ck_set_bool(obj, "behindTiles", 0);
    ck_set_f32(obj, "light", 0.0f);
    ck_set_vec2(obj, "position", x, y);
    {
        float orig_vx = vx;
        float orig_vy = vy;

        dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
        dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
        vy -= (float)dy * 0.1f;
        vx += (float)dx * 0.1f;
        ck_set_vec2(obj, "velocity", vx, vy);
        if (type >= 570 && type <= 572)
            ck_set_vec2(obj, "velocity", orig_vx, orig_vy);
    }
    ck_set_i32(obj, "type", type);
    ck_set_bool(obj, "active", 1);
    ck_set_i32(obj, "alpha", 0);
    ck_set_f32(obj, "rotation", 0.0f);
    ck_set_f32(obj, "scale", scale);
    if (sim->world.gore_gore_time == 0 || type == 11 || type == 12
        || type == 13 || type == 16 || type == 17 || type == 61
        || type == 62 || type == 63 || type == 99 || type == 220
        || type == 221 || type == 222 || type == 435 || type == 436
        || type == 437 || (type >= 861 && type <= 862)) {
        ck_set_bool(obj, "sticky", 0);
    } else if (type >= 375 && type <= 377) {
        ck_set_bool(obj, "sticky", 0);
        ck_set_i32(obj, "alpha", 100);
    } else {
        ck_set_bool(obj, "sticky", 1);
        ck_set_i32(obj, "timeLeft", sim->world.gore_gore_time);
    }
    if (type == 16 || type == 17) {
        ck_set_i32(obj, "alpha", 100);
        ck_set_f32(obj, "scale", 0.7f);
        ck_set_f32(obj, "light", 1.0f);
    }
    ck_set_i32(obj, "realType", 0);
    ck_set_vec2(obj, "drawOffset", 0.0f, 0.0f);
    /* DeactivateIfOutsideOfWorld Gore.cs 245-258. */
    tx = (int32_t)(x / 16.0f);
    ty = (int32_t)(y / 16.0f);
    if (tx < 0 || ty < 0 || tx >= sim->world.max_tiles_x
        || ty >= sim->world.max_tiles_y)
        ck_set_bool(obj, "active", 0);
    return TR_TICK_OK;
}

static void set_event_flag_cleared(tr_tick_sim_t *sim, uint8_t *flag,
                                   int32_t game_event_id)
{
    /* NPC.SetEventFlagCleared NPC.cs 60087-60093. */
    uint8_t was = *flag;

    *flag = 1;
    if (*flag != was) {
        /* OnGameEventClearedForTheFirstTime NPC.cs 60095-60116.
         * gameEventId 13/14/15/11 hit the default lantern-night arm. */
        (void)game_event_id;
        sim->world.lantern_night_next_night_is_lantern_night = 1;
    }
}

static int32_t find_closest(const tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                            int32_t width, int32_t height)
{
    /* Player.FindClosest Player.cs 3342-3363. */
    int32_t result = 0;
    int32_t i;
    int32_t n;
    float best = -1.0f;
    float cx = pos.x + (float)(width / 2);
    float cy = pos.y + (float)(height / 2);

    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n && i < 255; i++) {
        if (sim->players[i].active) {
            result = i;
            break;
        }
    }
    for (i = 0; i < n && i < 255; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        float d;
        float dy;
        if (!p->active || p->dead)
            continue;
        d = p->position.x + (float)(p->width / 2) - cx;
        if (d < 0.0f)
            d = -d;
        dy = p->position.y + (float)(p->height / 2) - cy;
        if (dy < 0.0f)
            dy = -dy;
        d += dy;
        if (best < 0.0f || d < best) {
            best = d;
            result = i;
        }
    }
    return result;
}

static int roll_luck(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                     int32_t range, uint32_t site, int32_t *out)
{
    /* Player.RollLuck Player.cs 15501-15509. luck==0 is Next(range). */
    if (pl->luck != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RollLuck luck Player.cs 15503");
    *out = tr_rng_next_max(&sim->main_rand, range, site);
    return TR_TICK_OK;
}

static int any_interactions(const tr_tick_npc_t *npc, int32_t my_player)
{
    /* NPC.AnyInteractions NPC.cs 60058. netMode 0 reads myPlayer only. */
    if (my_player >= 0 && my_player < 256)
        return npc->player_interaction[my_player] ? 1 : 0;
    return 0;
}

static int player_interaction(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t player)
{
    /* NPC.PlayerInteraction / ApplyInteraction NPC.cs 61029-61107. */
    if (npc->real_life >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented realLife PlayerInteraction NPC.cs 61032");
    if (npc->last_interaction == player)
        return TR_TICK_OK;
    if (npc->type == 13 || npc->type == 14 || npc->type == 15
        || npc->type == 134 || npc->type == 135 || npc->type == 136
        || npc->type == 113 || npc->type == 114
        || (npc->type >= 127 && npc->type <= 131)
        || (npc->type >= 245 && npc->type <= 249)
        || npc->type == 396 || npc->type == 397
        || npc->type == 393 || npc->type == 394
        || npc->type == 492 || npc->type == 125 || npc->type == 126)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented multi-segment PlayerInteraction NPC.cs 61035");
    if (npc->type == 35 || npc->type == 36) {
        int32_t k;
        int32_t n;
        /* NPC.cs 61049-61054. ApplyInteraction on other Skeletron parts. */
        n = sim->npc_count;
        if (n > TR_TICK_SIM_NPC_CAP)
            n = TR_TICK_SIM_NPC_CAP;
        for (k = 0; k < n && k < 200; k++) {
            tr_tick_npc_t *other = &sim->npcs[k];
            if (k == npc->who_am_i)
                continue;
            if (!other->active || (other->type != 35 && other->type != 36))
                continue;
            if (player < 0 || player >= 256)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented PlayerInteraction player NPC.cs 61096");
            other->player_interaction[player] = 1;
            if (player < 255)
                other->last_interaction = player;
        }
    }
    if (player < 0 || player >= 256)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented PlayerInteraction player NPC.cs 61096");
    npc->player_interaction[player] = 1;
    if (player < 255)
        npc->last_interaction = player;
    return TR_TICK_OK;
}

static int drop_item_box(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         int32_t x, int32_t y, int32_t w, int32_t h,
                         int32_t type, int32_t stack, int32_t pfix,
                         int32_t *out_slot)
{
    int rc;
    int32_t slot = -1;

    rc = tr_item_new_item(sim, x, y, w, h, type, stack, pfix, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    /* CommonCode.ModifyItemDropFromNPC ItemDropRules/CommonCode.cs 112. */
    if (type == 23 && npc->type == 1 && npc->net_id != -1 && npc->net_id != -2
        && npc->net_id != -5 && npc->net_id != -6) {
        if (slot >= 0 && slot < TR_TICK_SIM_ITEM_CAP) {
            sim->items[slot].color = npc->color;
        }
    }
    if (out_slot)
        *out_slot = slot;
    return TR_TICK_OK;
}

static int drop_item_from_npc(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t type, int32_t stack)
{
    /* CommonCode.DropItem / _DropItemFromNPC. Center of Hitbox, pfix -1.
     * Item.TML.cs 226-227, CommonCode.cs 38-66. */
    int32_t x;
    int32_t y;

    x = tr_f32_to_i32(npc->position.x + (float)npc->width / 2.0f);
    y = tr_f32_to_i32(npc->position.y + (float)npc->height / 2.0f);
    return drop_item_box(sim, npc, x, y, 0, 0, type, stack, -1, NULL);
}

static int drop_item_npc_rect(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t type, int32_t stack)
{
    /* Item.NewItem(GetItemSource_Loot(), (int)position.X, (int)position.Y,
     * width, height, type, stack). NPCLoot_DropMoney NPC.cs 60772. */
    return drop_item_box(sim, npc, tr_f32_to_i32(npc->position.x),
                         tr_f32_to_i32(npc->position.y), npc->width, npc->height,
                         type, stack, 0, NULL);
}

static int condition_can_drop(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              const tr_tick_player_t *pl, int32_t rule,
                              int *can)
{
    const char *cls;

    cls = tr_npc_drops_rule_condition_class(rule);
    if (!cls)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented drop condition class NPC.cs 60187");
    /* Conditions.cs. Unreached true-arms stay fail-closed. */
    if (strcmp(cls, "Conditions.HalloweenWeapons") == 0
        || strcmp(cls, "Conditions.JungleKeyCondition") == 0
        || strcmp(cls, "Conditions.CorruptKeyCondition") == 0
        || strcmp(cls, "Conditions.CrimsonKeyCondition") == 0
        || strcmp(cls, "Conditions.HallowKeyCondition") == 0
        || strcmp(cls, "Conditions.FrozenKeyCondition") == 0
        || strcmp(cls, "Conditions.DesertKeyCondition") == 0
        || strcmp(cls, "Conditions.HalloweenGoodieBagDrop") == 0
        || strcmp(cls, "Conditions.XmasPresentDrop") == 0
        || strcmp(cls, "Conditions.LivingFlames") == 0
        || strcmp(cls, "Conditions.PirateMap") == 0
        || strcmp(cls, "Conditions.YoyoCascade") == 0
        || strcmp(cls, "Conditions.YoyosAmarok") == 0
        || strcmp(cls, "Conditions.YoyosYelets") == 0
        || strcmp(cls, "Conditions.YoyosKraken") == 0
        || strcmp(cls, "Conditions.YoyosHelFire") == 0) {
        if (sim->world.halloween && strcmp(cls, "Conditions.HalloweenWeapons") == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HalloweenWeapons CanDrop Conditions.cs 447");
        if (sim->world.halloween && strcmp(cls, "Conditions.HalloweenGoodieBagDrop") == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HalloweenGoodieBag CanDrop Conditions.cs 500");
        if (sim->world.x_mas && strcmp(cls, "Conditions.XmasPresentDrop") == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented XmasPresent CanDrop Conditions.cs 514");
        if (sim->world.hard_mode)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented hardMode drop condition %s Conditions.cs",
                                    cls);
        *can = 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.SoulOfLight") == 0
        || strcmp(cls, "Conditions.SoulOfNight") == 0) {
        /* SoulOfWhateverConditionCanDrop Conditions.cs 804-830. */
        if (npc->boss || tr_npc_sets_cannot_drop_souls(npc->type)) {
            *can = 0;
            return TR_TICK_OK;
        }
        if (sim->world.remix_world)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented remix SoulOfWhatever Conditions.cs 822");
        if (!sim->world.hard_mode || npc->life_max <= 1 || npc->friendly
            || npc->value < 1.0f) {
            *can = 0;
            return TR_TICK_OK;
        }
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SoulOfWhatever CanDrop Conditions.cs 821");
    }
    if (strcmp(cls, "Conditions.LegacyHack_IsABoss") == 0) {
        /* Conditions.cs 356-358. */
        *can = npc->boss ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.NotExpert") == 0) {
        /* Conditions.cs 254. */
        *can = expert_mode(sim) ? 0 : 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsMasterMode") == 0) {
        /* Conditions.cs 379. */
        *can = master_mode(sim) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsCrimsonAndNotExpert") == 0) {
        /* Conditions.cs 400-405. */
        *can = (sim->world.world_gen_crimson && !expert_mode(sim)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsCorruptionAndNotExpert") == 0) {
        /* Conditions.cs 422-425. */
        *can = (!sim->world.world_gen_crimson && !expert_mode(sim)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.LegacyHack_IsBossAndNotExpert") == 0) {
        /* Conditions.cs 345-349. */
        *can = (npc->boss && !expert_mode(sim)) ? 1 : 0;
        return TR_TICK_OK;
    }
    (void)pl;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented drop condition %s Conditions.cs",
                            cls);
}

static int resolve_rule(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        const tr_tick_player_t *pl, int32_t rule, int *state);

static int try_common_drop(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           const tr_tick_player_t *pl, int32_t rule,
                           int scale_luck, int *state)
{
    int32_t den;
    int32_t num;
    int32_t amin;
    int32_t amax;
    int32_t item;
    int32_t roll = 0;
    int32_t stack;
    int rc;

    /* CommonDrop.TryDroppingItem CommonDrop.cs 32 / NotScaling 15. */
    den = tr_npc_drops_rule_chance_denominator(rule);
    num = tr_npc_drops_rule_chance_numerator(rule);
    amin = tr_npc_drops_rule_amount_dropped_minimum(rule);
    amax = tr_npc_drops_rule_amount_dropped_maximum(rule);
    item = tr_npc_drops_rule_item_id(rule);
    if (den <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented CommonDrop denominator CommonDrop.cs 35");
    if (scale_luck) {
        rc = roll_luck(sim, pl, den, 35u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        roll = tr_rng_next_max(&sim->main_rand, den, 18u);
    }
    if (roll < num) {
        stack = tr_rng_next_range(&sim->main_rand, amin, amax + 1, 36u);
        rc = drop_item_from_npc(sim, npc, item, stack);
        if (rc != TR_TICK_OK)
            return rc;
        *state = DROP_SUCCESS;
        return TR_TICK_OK;
    }
    *state = DROP_FAILED_ROLL;
    return TR_TICK_OK;
}

static int try_one_from_options(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                const tr_tick_player_t *pl, int32_t rule,
                                int *state)
{
    int32_t den;
    int32_t num;
    int32_t nids;
    int32_t roll = 0;
    int32_t pick;
    int32_t item;
    int rc;

    /* OneFromOptionsDropRule.TryDroppingItem OneFromOptionsDropRule.cs 23. */
    den = tr_npc_drops_rule_chance_denominator(rule);
    num = tr_npc_drops_rule_chance_numerator(rule);
    nids = tr_npc_drops_rule_drop_ids_count(rule);
    if (den <= 0 || nids <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OneFromOptions den OneFromOptionsDropRule.cs 26");
    rc = roll_luck(sim, pl, den, 26u, &roll);
    if (rc != TR_TICK_OK)
        return rc;
    if (roll < num) {
        pick = tr_rng_next_max(&sim->main_rand, nids, 27u);
        item = tr_npc_drops_rule_drop_ids_at(rule, pick);
        rc = drop_item_from_npc(sim, npc, item, 1);
        if (rc != TR_TICK_OK)
            return rc;
        *state = DROP_SUCCESS;
        return TR_TICK_OK;
    }
    *state = DROP_FAILED_ROLL;
    return TR_TICK_OK;
}

static int resolve_chains(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          const tr_tick_player_t *pl, int32_t rule, int parent)
{
    int n;
    int i;
    int rc;
    int child_state = DROP_DOESNT_FILL;

    n = tr_npc_drops_rule_chained_count(rule);
    for (i = 0; i < n; i++) {
        const char *kind;
        int32_t child;
        int fire = 0;

        kind = tr_npc_drops_rule_chained_kind(rule, i);
        child = tr_npc_drops_rule_chained_rule(rule, i);
        if (!kind)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented chain kind ItemDropResolver.cs 54");
        if (strcmp(kind, "Chains.TryIfFailedRandomRoll") == 0)
            fire = (parent == DROP_FAILED_ROLL);
        else if (strcmp(kind, "Chains.TryIfSucceeded") == 0)
            fire = (parent == DROP_SUCCESS);
        else if (strcmp(kind, "Chains.TryIfDoesntFillConditions") == 0)
            fire = (parent == DROP_DOESNT_FILL);
        else
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented chain %s Chains.cs", kind);
        if (!fire)
            continue;
        rc = resolve_rule(sim, npc, pl, child, &child_state);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int resolve_rule(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        const tr_tick_player_t *pl, int32_t rule, int *state)
{
    const char *cls;
    int rc;
    int can = 1;

    /* ItemDropResolver.ResolveRule ItemDropResolver.cs 29. */
    if (!tr_npc_drops_rule_ok(rule))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented drop rule index ItemDropResolver.cs 29");
    cls = tr_npc_drops_rule_class(rule);
    if (!cls)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented drop rule class ItemDropResolver.cs 29");
    if (strcmp(cls, "ItemDropWithConditionRule") == 0) {
        rc = condition_can_drop(sim, npc, pl, rule, &can);
        if (rc != TR_TICK_OK)
            return rc;
        if (!can) {
            *state = DROP_DOESNT_FILL;
            return resolve_chains(sim, npc, pl, rule, *state);
        }
        rc = try_common_drop(sim, npc, pl, rule, 1, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "MechBossSpawnersDropRule") == 0) {
        /* MechBossSpawnersDropRule.CanDrop MechBossSpawnersDropRule.cs 16. */
        if (npc->value > 0.0f && sim->world.hard_mode
            && (!sim->world.npc_downed_mech_boss1
                || !sim->world.npc_downed_mech_boss2
                || !sim->world.npc_downed_mech_boss3))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented MechBossSpawners TryDropping MechBossSpawnersDropRule.cs 24");
        *state = DROP_DOESNT_FILL;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "SlimeBodyItemDropRule") == 0) {
        /* SlimeBodyItemDropRule.CanDrop SlimeBodyItemDropRule.cs 15. */
        if (npc->type == 1 && npc->ai[1] > 0.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented SlimeBodyItemDropRule TryDropping SlimeBodyItemDropRule.cs 23");
        *state = DROP_DOESNT_FILL;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "CommonDrop") == 0) {
        rc = try_common_drop(sim, npc, pl, rule, 1, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "CommonDropNotScalingWithLuck") == 0) {
        /* CommonDropNotScalingWithLuck.TryDroppingItem uses Next, not
         * RollLuck. CommonDropNotScalingWithLuck.cs 18. */
        rc = try_common_drop(sim, npc, pl, rule, 0, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "OneFromOptionsDropRule") == 0) {
        rc = try_one_from_options(sim, npc, pl, rule, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "DropNothing") == 0) {
        /* DropNothing.CanDrop is false. DropNothing.cs 14. */
        *state = DROP_DOESNT_FILL;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "LeadingConditionRule") == 0) {
        /* LeadingConditionRule.cs 21-33. CanDrop is the condition;
         * TryDroppingItem is Success with no item. */
        rc = condition_can_drop(sim, npc, pl, rule, &can);
        if (rc != TR_TICK_OK)
            return rc;
        if (!can) {
            *state = DROP_DOESNT_FILL;
            return resolve_chains(sim, npc, pl, rule, *state);
        }
        *state = DROP_SUCCESS;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "DropBasedOnExpertMode") == 0) {
        int32_t child;

        /* DropBasedOnExpertMode INestedItemDropRule DropBasedOnExpertMode.cs 34.
         * Parent CanDrop is the child's CanDrop; DropNothing short-circuits. */
        if (expert_mode(sim))
            child = tr_npc_drops_rule_rule_for_expert_mode(rule);
        else
            child = tr_npc_drops_rule_rule_for_normal_mode(rule);
        if (child < 0)
            child = expert_mode(sim)
                ? tr_npc_drops_rule_rule_for_expertmode(rule)
                : child;
        rc = resolve_rule(sim, npc, pl, child, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "DropBasedOnMasterMode") == 0) {
        int32_t child;

        /* DropBasedOnMasterMode.cs 35-39. */
        if (master_mode(sim))
            child = tr_npc_drops_rule_rule_for_master_mode(rule);
        else
            child = tr_npc_drops_rule_rule_for_default(rule);
        rc = resolve_rule(sim, npc, pl, child, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented drop rule %s ItemDropResolver.cs 29",
                            cls);
}

static int drop_items(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                      const tr_tick_player_t *pl)
{
    int row;
    int n;
    int i;
    int rc;
    int state = DROP_DOESNT_FILL;

    /* NPCLoot_DropItems NPC.cs 60177. GetRulesForNPCID includeGlobalDrops. */
    if (npc->type < 0 || npc->type >= TR_NPC_DROPS_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCLoot type=%d NPC.cs 60187",
                                (int)npc->type);
    row = npc->type;
    if (tr_npc_drops_id(row) != npc->type)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented drops row type NPC.cs 60187");
    n = tr_npc_drops_rules_count(row);
    for (i = 0; i < n; i++) {
        int32_t rule = tr_npc_drops_rules_at(row, i);
        rc = resolve_rule(sim, npc, pl, rule, &state);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int drop_money(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                      const tr_tick_player_t *pl)
{
    float num = 0.0f;
    float luck;
    int num2 = 1;
    int i;
    int rc;

    /* NPCLoot_DropMoney NPC.cs 60712-60814. */
    luck = pl->luck;
    if ((float)tr_rng_next_double(&sim->main_rand, 60716u) < fabsf(luck))
        num2 = 2;
    for (i = 0; i < num2; i++) {
        float num3 = npc->value;
        if (npc->midas) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented midas DropMoney NPC.cs 60723");
        }
        num3 *= 1.0f
            + (float)tr_rng_next_range(&sim->main_rand, -20, 76, 60725u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 2, 60726u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 5, 11, 60727u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 4, 60729u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 10, 21, 60730u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 8, 60732u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 15, 31, 60733u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 16, 60735u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 20, 41, 60736u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 32, 60738u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 25, 51, 60739u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 64, 60741u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 50, 101, 60742u) * 0.01f;
        if (sim->world.blood_moon)
            num3 *= 1.0f
                + (float)tr_rng_next_max(&sim->main_rand, 101, 60745u) * 0.01f;
        if (i == 0)
            num = num3;
        else if (luck < 0.0f) {
            if (num3 < num)
                num = num3;
        } else if (num3 > num) {
            num = num3;
        }
    }
    num += (float)npc->extra_value;
    while (tr_f32_to_i32(num) > 0) {
        if (num > 1000000.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DropMoney platinum NPC.cs 60761");
        }
        if (num > 10000.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DropMoney gold NPC.cs 60778");
        }
        if (num > 100.0f) {
            int32_t num7 = tr_f32_to_i32(num / 100.0f);
            if (num7 > 50 && tr_rng_next_max(&sim->main_rand, 5, 60791u) == 0)
                num7 /= tr_rng_next_max(&sim->main_rand, 3, 60791u) + 1;
            if (tr_rng_next_max(&sim->main_rand, 5, 60794u) == 0)
                num7 /= tr_rng_next_max(&sim->main_rand, 3, 60795u) + 1;
            num -= (float)(100 * num7);
            rc = drop_item_npc_rect(sim, npc, 72, num7);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            int32_t num8 = tr_f32_to_i32(num);
            if (num8 > 50 && tr_rng_next_max(&sim->main_rand, 5, 60802u) == 0)
                num8 /= tr_rng_next_max(&sim->main_rand, 3, 60803u) + 1;
            if (tr_rng_next_max(&sim->main_rand, 5, 60806u) == 0)
                num8 /= tr_rng_next_max(&sim->main_rand, 4, 60807u) + 1;
            if (num8 < 1)
                num8 = 1;
            num -= (float)num8;
            rc = drop_item_npc_rect(sim, npc, 71, num8);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int drop_heals(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                      const tr_tick_player_t *pl)
{
    int rc;
    int32_t roll = 0;

    /* NPCLoot_DropCommonLifeAndMana NPC.cs 60699-60709. */
    if (!tr_npc_sets_never_drops_resource_pickups(npc->type)) {
        rc = roll_luck(sim, pl, 6, 60701u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        if (roll == 0 && npc->life_max > 1 && npc->damage > 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 60702u) == 0
                && pl->stat_mana < pl->stat_mana_max2) {
                rc = drop_item_npc_rect(sim, npc, 184, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (tr_rng_next_max(&sim->main_rand, 2, 60705u) == 0
                       && pl->stat_life < pl->stat_life_max2) {
                rc = drop_item_npc_rect(sim, npc, 58, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        rc = roll_luck(sim, pl, 2, 60708u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        if (roll == 0 && npc->life_max > 1 && npc->damage > 0
            && pl->stat_mana < pl->stat_mana_max2) {
            rc = drop_item_npc_rect(sim, npc, 184, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    switch (npc->type) {
    case 305: case 306: case 307: case 308: case 309:
    case 310: case 311: case 312: case 313: case 314:
    case 315: case 325: case 326: case 327: case 329:
    case 330: case 338: case 339: case 340: case 341:
    case 342: case 344: case 345: case 346:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DropHeals type NPC.cs 60338");
    default:
        break;
    }
    return TR_TICK_OK;
}

static int drop_boss_potions_and_hearts(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t stack;
    int32_t num;
    int32_t num2;
    int32_t i;
    int rc;

    /* DoDeathEvents_DropBossPotionsAndHearts NPC.cs 60197-60243. */
    stack = tr_rng_next_range(&sim->main_rand, 5, 16, 60199u);
    num = 28;
    if (npc->type == 113)
        num = 188;
    else if (npc->type == 35)
        num = 188;
    else if (npc->type == 668)
        num = 188;
    else if (npc->type == 222)
        num = 1134;
    else if (npc->type == 657)
        num = 499;
    else if (npc->type > 113 && npc->type < 222)
        num = 499;
    else if (npc->type == 636)
        num = 499;
    else if (npc->type == 245 || npc->type == 262)
        num = 499;
    else if (npc->type == 370)
        num = 499;
    else if (npc->type == 395)
        num = 499;
    else if (npc->type == 439)
        num = 499;
    else if (npc->type == 398)
        num = 3544;
    rc = drop_item_npc_rect(sim, npc, num, stack);
    if (rc != TR_TICK_OK)
        return rc;
    num2 = tr_rng_next_max(&sim->main_rand, 5, 60229u) + 5;
    for (i = 0; i < num2; i++) {
        rc = drop_item_npc_rect(sim, npc, 58, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->type == 4)
        sim->world.npc_eo_c_killed_today = 1;
    else if (npc->type == 113)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented WoFKilledToday NPC.cs 60237");
    if (sim->world.npc_eo_c_killed_today && npc->type == 113)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented BadgerHat drop NPC.cs 60239");
    return TR_TICK_OK;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float half_w,
                                            float half_h, uint32_t site)
{
    /* Utils.NextVector2Circular. Utils.cs 762-763. */
    float theta;
    float mag;
    tr_tick_vec2_t unit;

    theta = 0.0f + (float)3.14159265358979323846 * 2.0f * rng_next_float(sim, site);
    unit.x = (float)cos((double)theta) * half_w;
    unit.y = (float)sin((double)theta) * half_h;
    mag = rng_next_float(sim, site);
    unit.x *= mag;
    unit.y *= mag;
    return unit;
}

static int dust_dummy_perfect(tr_tick_sim_t *sim, float px, float py,
                              float vx, float vy)
{
    /* NewDustPerfect writes Main.dust[6000] after a culled NewDust.
     * Dust.cs 98-105. */
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;

    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || f->value.n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing NewDustPerfect Dust.cs 100");
    arr = &f->value;
    slot = &arr->u.seq.items[6000];
    if (slot->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    v->u.vec2.x = px;
    v->u.vec2.y = py;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x = vx;
    v->u.vec2.y = vy;
    return TR_TICK_OK;
}

static int nerdy_slime_effect(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                              tr_tick_vec2_t movement)
{
    int i;
    int rc;
    float last_vx = 0.0f;
    float last_vy = 0.0f;

    /* ParticleOrchestrator.NerdySlimeEffect ParticleOrchestrator.cs 370-376.
     * netMode 0 runs SpawnParticlesDirect. Dust.NewDust is screen-culled
     * (10x10 at Center) so only argument RNG and the dummy slot remain. */
    if (dust_on_screen(sim, pos))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NerdySlimeEffect Dust on-screen ParticleOrchestrator.cs 374");
    for (i = 0; i < 60; i++) {
        tr_tick_vec2_t circ;
        float mag;

        circ = next_vector2_circular(sim, 6.0f, 6.0f, 374u);
        mag = rng_next_float(sim, 374u);
        last_vx = (movement.x * 0.75f + circ.x) * mag;
        last_vy = (movement.y * 0.75f + circ.y) * mag;
        (void)rng_next_float(sim, 374u);
        rc = dust_dummy_perfect(sim, pos.x, pos.y, last_vx, last_vy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int violently_spawn_nerdy_slime(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t slot = -1;
    int32_t x;
    int32_t y;
    float dir;
    int rc;
    tr_tick_vec2_t center;
    tr_tick_vec2_t movement;

    /* ViolentlySpawnNerdySlime NPC.cs 60685-60697.
     * CheckAchievement_RealEstateAndTownSlimes is a no-op. */
    center.x = npc->position.x + (float)(npc->width / 2);
    center.y = npc->position.y + (float)(npc->height / 2);
    x = tr_f32_to_i32(center.x) - 10;
    y = tr_f32_to_i32(center.y);
    rc = tr_npc_new(sim, x, y, 670, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP || slot >= 200)
        return TR_TICK_OK;
    /* NextFloatDirection Utils.cs 755. */
    dir = rng_next_float(sim, 60689u) * 2.0f - 1.0f;
    sim->npcs[slot].velocity.x = dir * 3.0f;
    sim->npcs[slot].velocity.y = -10.0f;
    sim->npcs[slot].net_update = 1;
    movement.x = sim->npcs[slot].velocity.x;
    movement.y = sim->npcs[slot].velocity.y;
    return nerdy_slime_effect(sim, center, movement);
}

static int do_death_events(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           tr_tick_player_t *pl)
{
    int rc;

    /* DoDeathEvents NPC.cs 60414-60683. */
    (void)pl;
    /* DoDeathEvents_AdvanceSlimeRain NPC.cs 60319. */
    if (sim->world.slime_rain)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented slimeRain DoDeathEvents NPC.cs 60321");
    /* DoDeathEvents_SummonDungeonSpirit NPC.cs 60307. */
    if (sim->world.hard_mode)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented hardMode DungeonSpirit NPC.cs 60309");
    if (sim->world.remix_world)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented remix DoDeathEvents NPC.cs 60418");
    switch (npc->type) {
    case 4:
        /* NPC.cs 60616-60618. */
        set_event_flag_cleared(sim, &sim->world.npc_downed_boss1, 13);
        break;
    case 13:
    case 14:
    case 15:
    case 266:
        /* NPC.cs 60619-60628. */
        if (npc->boss) {
            if (!sim->world.npc_downed_boss2
                || tr_rng_next_max(&sim->main_rand, 2, 60624u) == 0)
                sim->world.world_gen_spawn_meteor = 1;
            set_event_flag_cleared(sim, &sim->world.npc_downed_boss2, 14);
        }
        break;
    case 35:
        /* NPC.cs 60630-60633. */
        if (npc->boss)
            set_event_flag_cleared(sim, &sim->world.npc_downed_boss3, 15);
        break;
    case 50:
        /* NPC.cs 60584-60596. slimeRain already fail-closed above. */
        if (sim->world.net_mode != 1
            && !sim->world.npc_unlocked_slime_blue_spawn) {
            sim->world.npc_unlocked_slime_blue_spawn = 1;
            rc = violently_spawn_nerdy_slime(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        set_event_flag_cleared(sim, &sim->world.npc_downed_slime_king, 11);
        break;
    case 222:
        set_event_flag_cleared(sim, &sim->world.npc_downed_queen_bee, 8);
        break;
    case 668:
        set_event_flag_cleared(sim, &sim->world.npc_downed_deerclops, 25);
        break;
    case 113:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented WorldGen.StartHardmode NPC.cs 60652");
    default:
        /* Unreached switch arms stay fail-closed. Types with no case
         * (Blue Slime 1) fall through. */
        if (npc->type == 216 || npc->type == 327 || npc->type == 325
            || npc->type == 344 || npc->type == 345 || npc->type == 346
            || npc->type == 245 || npc->type == 370 || npc->type == 636
            || npc->type == 657 || npc->type == 109 || npc->type == 439
            || npc->type == 398 || npc->type == 125 || npc->type == 126
            || npc->type == 262 || npc->type == 127 || npc->type == 134
            || npc->type == 661)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DoDeathEvents type=%d NPC.cs 60421",
                                    (int)npc->type);
        break;
    }
    if (npc->boss) {
        rc = drop_boss_potions_and_hearts(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        /* DoDeathEvents_CelebrateBossDeath NPC.cs 60246 is NewText. */
    }
    return TR_TICK_OK;
}

int tr_npc_loot(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    int32_t closest;
    int rc;

    /* NPCLoot NPC.cs 60119-60156. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (sim->world.get_good_world
        && !sim->world.npc_downed_boss3
        && (npc->type == 31 || npc->type == 294 || npc->type == 296
            || npc->type == 295 || npc->type == 32 || npc->type == 34
            || npc->type == 71))
        return TR_TICK_OK;
    closest = find_closest(sim, npc->position, npc->width, npc->height);
    if (closest < 0 || closest >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "FindClosest out of range NPC.cs 60124");
    pl = &sim->players[closest];
    /* CountKillForAchievements NPC.cs 60916 is AchievementsHelper.Notify
     * (presentation). BestiaryTracker.Kills.RegisterKill is schema-skipped
     * presentation. */
    if (any_interactions(npc, sim->world.my_player)) {
        int32_t banner_id;
        int32_t banner;
        /* CountKillForBannersAndDropThem NPC.cs 60868. */
        if (npc->real_life >= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented realLife banners NPC.cs 60910");
        if (npc->net_id >= -10)
            banner_id = npc->net_id;
        else
            banner_id = npc->type;
        banner = npc_to_banner(banner_id);
        if (banner < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                    (int)banner_id);
        if (banner > 0
            && !tr_npc_sets_positive_npctypes_excluded_from_death_tally(banner_id)
            && !tr_npc_sets_projectile_npc(banner_id)) {
            int32_t need;
            sim->world.npc_kill_count[banner]++;
            need = tr_item_sets_kills_to_banner(1615 + banner - 1);
            if (need > 0 && sim->world.npc_kill_count[banner] % need == 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented banner item drop NPC.cs 60879");
        }
    }
    if ((npc->type == 23 && sim->world.hard_mode)
        || (npc->spawned_from_statue
            && tr_npc_sets_no_earlymode_loot_when_spawned_from_statue(npc->type)
            && !sim->world.hard_mode))
        return TR_TICK_OK;
    if (npc->spawned_from_statue)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented statue loot NPC.cs 60135");
    if (npc->type == 125 || npc->type == 126)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented twins BeforeLoot NPC.cs 60171");
    rc = drop_items(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    rc = do_death_events(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    rc = drop_money(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    return drop_heals(sim, npc, pl);
}

int tr_npc_check_dead(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    /* NPC.checkDead NPC.cs 59362-59588. */
    if (!npc->active)
        return TR_TICK_OK;
    if (npc->real_life >= 0 && npc->real_life != npc->who_am_i)
        return TR_TICK_OK;
    if (npc->life > 0)
        return TR_TICK_OK;
    if (npc->type == 604 || npc->type == 605
        || npc->type == 397 || npc->type == 396 || npc->type == 398
        || npc->type == 517 || npc->type == 422 || npc->type == 507
        || npc->type == 493 || npc->type == 548)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented checkDead special type NPC.cs 59367");
    if (sim->world.get_good_world)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented getGoodWorld checkDead NPC.cs 59412");
    if (npc->town_npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented townNPC checkDead NPC.cs 59449");
    sim->world.npc_no_spawn_cycle = 1;
    /* DeathSound is presentation; PlaySound is a no-op under dedServ. */
    if (npc->type == 13 || npc->type == 14 || npc->type == 15
        || npc->type == 134)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented EoW/Destroyer loot NPC.cs 59518");
    rc = tr_npc_loot(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    npc->active = 0;
    if (sim->world.get_good_world && npc->type == 631)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented type 631 death proj NPC.cs 59545");
    if (sim->world.dd2_event_ongoing)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DD2Event.CheckProgress NPC.cs 59548");
    if (sim->world.snow_moon)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented CheckProgressFrostMoon NPC.cs 59549");
    if (sim->world.pumpkin_moon)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented CheckProgressPumpkinMoon NPC.cs 59550");
    if (tr_npc_sets_belongs_to_invasion_goblin_army(npc->type)
        || tr_npc_sets_belongs_to_invasion_frost_legion(npc->type)
        || tr_npc_sets_belongs_to_invasion_pirate(npc->type)
        || tr_npc_sets_belongs_to_invasion_martian_madness(npc->type)
        || tr_npc_sets_belongs_to_invasion_old_ones_army(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented invasion death NPC.cs 59551");
    return TR_TICK_OK;
}

static int hit_effect_type1(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* VanillaHitEffect type 1/16/71/244/535 NPC.cs 68741-68767.
     * Dust.NewDust is screen-culled before RNG. */
    if (dust_on_screen(sim, npc->position))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect Dust on-screen NPC.cs 68744");
    if (npc->life <= 0 && npc->type == 16)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect type 16 babies NPC.cs 68752");
    return TR_TICK_OK;
}

static int hit_effect_eoc(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int i;
    int rc;

    /* VanillaHitEffect type 4 NPC.cs 70863-70883. Dust is screen-culled. */
    if (dust_on_screen(sim, npc->position))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect Dust on-screen NPC.cs 70866");
    if (npc->life > 0)
        return TR_TICK_OK;
    for (i = 0; i < 2; i++) {
        float vx;
        float vy;

        vx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70877u) * 0.2f;
        vy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70877u) * 0.2f;
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy, 2, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        vx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70878u) * 0.2f;
        vy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70878u) * 0.2f;
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy, 7, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        vx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70879u) * 0.2f;
        vy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70879u) * 0.2f;
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy, 9, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        vx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70881u) * 0.2f;
        vy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70881u) * 0.2f;
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy, 10, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        /* SoundEngine.PlaySound is presentation. */
    }
    return TR_TICK_OK;
}

static int hit_effect_boc(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int i;
    int rc;
    static const int32_t gore_ids[] = { 396, 397, 398, 399, 400, 401 };

    /* VanillaHitEffect type 266 NPC.cs 70828-70846. Dust is screen-culled. */
    if (dust_on_screen(sim, npc->position))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect Dust on-screen NPC.cs 70831");
    if (npc->life > 0)
        return TR_TICK_OK;
    for (i = 0; i < 6; i++) {
        float vx;
        float vy;

        vx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70841u) * 0.2f;
        vy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70841u) * 0.2f;
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy,
                      gore_ids[i], 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int hit_effect_skeletron(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    /* VanillaHitEffect type 35/36 NPC.cs 72654-72677. Dust is screen-culled. */
    if (dust_on_screen(sim, npc->position))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect Dust on-screen NPC.cs 72657");
    if (npc->life > 0)
        return TR_TICK_OK;
    if (npc->type == 35) {
        rc = gore_new(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 54, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x, npc->position.y,
                        npc->velocity.x, npc->velocity.y, 55, 1.0f);
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented HitEffect type 36 NPC.cs 72673");
}

static int hit_effect_king_slime(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t n;
    int32_t i;
    int32_t slot;

    /* VanillaHitEffect type 50 NPC.cs 69476-69505. Dust is screen-culled. */
    if (dust_on_screen(sim, npc->position))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect Dust on-screen NPC.cs 69479");
    if (npc->life > 0)
        return TR_TICK_OK;
    /* Gore.NewGore(Center + (-40, -height/2), velocity, 734). NPC.cs 69489. */
    rc = gore_new(sim,
                  npc->position.x + (float)(npc->width / 2) - 40.0f,
                  npc->position.y,
                  npc->velocity.x, npc->velocity.y, 734, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    n = tr_rng_next_max(&sim->main_rand, 4, 69493u) + 4;
    for (i = 0; i < n; i++) {
        int32_t x;
        int32_t y;

        x = tr_f32_to_i32(npc->position.x)
            + tr_rng_next_max(&sim->main_rand, npc->width - 32, 69495u);
        y = tr_f32_to_i32(npc->position.y)
            + tr_rng_next_max(&sim->main_rand, npc->height - 32, 69496u);
        slot = -1;
        rc = tr_npc_new(sim, x, y, 1, npc->who_am_i + 1,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP || slot >= 200)
            continue;
        /* HitEffect calls SetDefaults(1) again. NPC.cs 69498. That
         * restores timeLeft = activeTime (750) after NewNPC's 1.25x. */
        rc = tr_npc_set_defaults_keep_place(sim, &sim->npcs[slot], 1);
        if (rc != TR_TICK_OK)
            return rc;
        /* Velocity / ai overwrite NPC.cs 69499-69502. */
        sim->npcs[slot].velocity.x =
            (float)tr_rng_next_range(&sim->main_rand, -15, 16, 69499u) * 0.1f;
        sim->npcs[slot].velocity.y =
            (float)tr_rng_next_range(&sim->main_rand, -30, 1, 69500u) * 0.1f;
        sim->npcs[slot].ai[0] =
            (float)(-1000 * tr_rng_next_max(&sim->main_rand, 3, 69501u));
        sim->npcs[slot].ai[1] = 0.0f;
    }
    return TR_TICK_OK;
}

static int hit_effect(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    if (npc->type == 1 || npc->type == 16 || npc->type == 71
        || npc->type == 244 || npc->type == 535)
        return hit_effect_type1(sim, npc);
    if (npc->type == 4)
        return hit_effect_eoc(sim, npc);
    if (npc->type == 50)
        return hit_effect_king_slime(sim, npc);
    if (npc->type == 35 || npc->type == 36)
        return hit_effect_skeletron(sim, npc);
    if (npc->type == 266)
        return hit_effect_boc(sim, npc);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented HitEffect type=%d NPC.cs 66064",
                            (int)npc->type);
}

static void apply_knockback(tr_tick_npc_t *npc, float knockback, int hit_direction,
                            int32_t dealt)
{
    float num3;
    int32_t num8;

    /* StrikeNPC knockback NPC.cs 65849-65921. No RNG. */
    if (knockback <= 0.0f)
        return;
    num3 = knockback;
    if (num3 > 8.0f) {
        float num4 = num3 - 8.0f;
        num4 *= 0.9f;
        num3 = 8.0f + num4;
    }
    if (num3 > 10.0f) {
        float num5 = num3 - 10.0f;
        num5 *= 0.8f;
        num3 = 10.0f + num5;
    }
    if (num3 > 12.0f) {
        float num6 = num3 - 12.0f;
        num6 *= 0.7f;
        num3 = 12.0f + num6;
    }
    if (num3 > 14.0f) {
        float num7 = num3 - 14.0f;
        num7 *= 0.6f;
        num3 = 14.0f + num7;
    }
    if (num3 > 16.0f)
        num3 = 16.0f;
    num8 = dealt * 10;
    if (num8 > npc->life_max) {
        if (hit_direction < 0 && npc->velocity.x > 0.0f - num3) {
            if (npc->velocity.x > 0.0f)
                npc->velocity.x -= num3;
            npc->velocity.x -= num3;
            if (npc->velocity.x < 0.0f - num3)
                npc->velocity.x = 0.0f - num3;
        } else if (hit_direction > 0 && npc->velocity.x < num3) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x += num3;
            npc->velocity.x += num3;
            if (npc->velocity.x > num3)
                npc->velocity.x = num3;
        }
        num3 = npc->no_gravity ? (num3 * -0.5f) : (num3 * -0.75f);
        if (npc->velocity.y > num3) {
            npc->velocity.y += num3;
            if (npc->velocity.y < num3)
                npc->velocity.y = num3;
        }
    } else {
        if (!npc->no_gravity)
            npc->velocity.y = (0.0f - num3) * 0.75f * npc->knock_back_resist;
        else
            npc->velocity.y = (0.0f - num3) * 0.5f * npc->knock_back_resist;
        npc->velocity.x = num3 * (float)hit_direction * npc->knock_back_resist;
    }
}

static int32_t damage_var(tr_tick_sim_t *sim, float dmg, int32_t percent,
                          float luck)
{
    /* Main.DamageVar Main.cs 57325-57341. */
    float num;

    num = dmg * (1.0f
        + (float)tr_rng_next_range(&sim->main_rand, -percent, percent + 1, 57327u)
            * 0.01f);
    if (luck > 0.0f) {
        if ((float)tr_rng_next_double(&sim->main_rand, 57329u) < luck) {
            float num2 = dmg * (1.0f
                + (float)tr_rng_next_range(&sim->main_rand, -percent,
                                           percent + 1, 57330u) * 0.01f);
            if (num2 > num)
                num = num2;
        }
    } else if (luck < 0.0f
               && (float)tr_rng_next_double(&sim->main_rand, 57335u) < -luck) {
        float num3 = dmg * (1.0f
            + (float)tr_rng_next_range(&sim->main_rand, -percent,
                                       percent + 1, 57336u) * 0.01f);
        if (num3 < num)
            num = num3;
    }
    return cs_math_round((double)num);
}

int tr_npc_strike_npc(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t damage,
                      int hit_direction, int crit, float knockback,
                      int no_player_interaction)
{
    int rc;
    int32_t num;
    int flag;

    /* NPC.StrikeNPC NPC.cs 65709-65945. */
    if (!npc->active || npc->life <= 0)
        return TR_TICK_OK;
    num = damage;
    flag = (sim->world.net_mode == 0) && !no_player_interaction;
    if (crit)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented crit StrikeNPC NPC.cs 65724");
    if (npc->life_max > 1) {
        int32_t hw;
        int32_t hh;
        /* CombatText.NewText CombatText.cs 42-68. Slot writes are
         * presentation (schema-skipped); Next draws still run. */
        hw = (int32_t)((double)npc->width * 0.5);
        hh = (int32_t)((double)npc->height * 0.5);
        (void)tr_rng_next_range(&sim->main_rand, -hw, hw + 1, 67u);
        (void)tr_rng_next_range(&sim->main_rand, -hh, hh + 1, 68u);
    }
    if ((double)num < 1.0)
        return TR_TICK_OK;
    if (flag) {
        rc = player_interaction(sim, npc, sim->world.my_player);
        if (rc != TR_TICK_OK)
            return rc;
    }
    npc->just_hit = 1;
    if (npc->type == 438 || npc->type == 379)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented type 438/379 StrikeNPC NPC.cs 65759");
    if (npc->town_npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented town StrikeNPC NPC.cs 65765");
    if (npc->ai_style == 8 || npc->ai_style == 97)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle StrikeNPC NPC.cs 65786");
    if (npc->type == 371 || npc->type == 346 || npc->type == 184
        || npc->type == 535 || npc->type == 185)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented type StrikeNPC NPC.cs 65814");
    if (!npc->immortal) {
        if (npc->real_life >= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented realLife StrikeNPC NPC.cs 65834");
        npc->life -= num;
    }
    apply_knockback(npc, knockback, hit_direction, num);
    if (npc->type == 113 || npc->type == 114)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented WoF HitEffect NPC.cs 65924");
    if (npc->daybreak && npc->life <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented daybreak HitEffect NPC.cs 66142");
    rc = hit_effect(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    /* HitSound is presentation; PlaySound is a no-op under dedServ. */
    if (npc->real_life >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented realLife checkDead NPC.cs 65937");
    return tr_npc_check_dead(sim, npc);
}

int tr_npc_projectile_try_hit(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int32_t npc_slot, int *stop_loop)
{
    tr_tick_npc_t *npc;
    tr_tick_player_t *owner_pl;
    int32_t px, py, nx, ny;
    int32_t hit_dir;
    int32_t varied;
    int32_t dealt;
    float luck;
    int rc;
    int crit = 0;

    /* Projectile.Damage NPC loop Projectile.cs 10313-11620. Minimal type-1
     * wooden arrow vs type-1 Blue Slime path. */
    if (stop_loop)
        *stop_loop = 0;
    if (npc_slot < 0 || npc_slot >= TR_TICK_SIM_NPC_CAP)
        return TR_TICK_OK;
    npc = &sim->npcs[npc_slot];
    if (!npc->active)
        return TR_TICK_OK;
    if (proj->uses_local_npc_immunity || proj->uses_id_static_npc_immunity)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented local/idStatic immunity Projectile.cs 10326");
    if (proj->uses_owner_melee_hit_cd)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented owner melee hit CD Projectile.cs 10327");
    if (npc->dont_take_damage)
        return TR_TICK_OK;
    if (tr_npc_sets_zapping_jellyfish(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ZappingJellyfish Projectile.cs 10330");
    if (npc->ai_style == 112 && npc->ai[2] > 1.0f)
        return TR_TICK_OK;
    if (npc->net_offset.x != 0.0f || npc->net_offset.y != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented netOffset Damage Projectile.cs 10341");
    if (npc->friendly)
        return TR_TICK_OK;
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "Damage owner Projectile.cs 10347");
    owner_pl = &sim->players[proj->owner];
    if (tr_npc_sets_counts_as_critter(npc->type) && owner_pl->dont_hurt_critters)
        return TR_TICK_OK;
    if (!proj->friendly)
        return TR_TICK_OK;
    if (npc->trap_immune && proj->trap)
        return TR_TICK_OK;
    if (npc->immortal && proj->npc_proj)
        return TR_TICK_OK;
    if (proj->owner_hit_check)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ownerHitCheck Projectile.cs 10370");
    px = tr_f32_to_i32(proj->position.x);
    py = tr_f32_to_i32(proj->position.y);
    nx = tr_f32_to_i32(npc->position.x);
    ny = tr_f32_to_i32(npc->position.y);
    if (!rect_intersects(px, py, proj->width, proj->height,
                         nx, ny, npc->width, npc->height))
        return TR_TICK_OK;
    if (proj->type != 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage proj type=%d Projectile.cs 10385",
                                (int)proj->type);
    if (npc->type != 1 && npc->type != 4 && npc->type != 35
        && npc->type != 50 && npc->type != 266)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage npc type=%d Projectile.cs 10385",
                                (int)npc->type);
    if (npc->reflects_projectiles)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented reflectsProjectiles Projectile.cs 10470");
    /* CritChance is 0 for a spawned wooden arrow (not minion). Projectile.cs
     * 567 / 10628. Next(100) still runs. */
    if (tr_rng_next_max(&sim->main_rand, 100, 10628u) < proj->crit)
        crit = 1;
    /* ParticleOrchestraSettings for swords. Type 1 is not in the switch, but
     * NextVector2FromRectangle still runs. Projectile.cs 10768 / Utils.cs 761. */
    (void)tr_rng_next_double(&sim->main_rand, 10769u);
    (void)tr_rng_next_double(&sim->main_rand, 10769u);
    luck = owner_pl->luck;
    varied = damage_var(sim, (float)proj->damage, 15, luck);
    {
        float def = (float)npc->defense;
        float dmg;
        if (npc->ichor || npc->betsys_curse)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented armor debuff GetDamage NPC.TML.Hit.cs 226");
        if (def < 0.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented negative defense NPC.cs 65620");
        dmg = (float)varied;
        dmg = dmg - def * 0.5f;
        if (dmg < 1.0f)
            dmg = 1.0f;
        if (crit)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented crit GetDamage NPC.TML.Hit.cs 228");
        dmg *= npc->taken_damage_multiplier;
        dealt = tr_f32_to_i32(dmg);
        if (dealt < 1)
            dealt = 1;
    }
    hit_dir = proj->direction;
    rc = tr_npc_strike_npc(sim, npc, dealt, hit_dir, crit, proj->knock_back, 0);
    if (rc != TR_TICK_OK)
        return rc;
    if (owner_pl->has_lucky_coin && npc->value > 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented lucky coin Projectile.cs 11232");
    if (owner_pl->acc_dream_catcher)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented addDPS Projectile.cs 11212");
    /* lastCreatureHit. Item.NPCtoBanner. Projectile.cs 10977. */
    {
        int32_t bid = npc_to_banner(npc->net_id >= -10 ? npc->net_id : npc->type);
        if (bid < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented lastCreatureHit banner Projectile.cs 10977");
        owner_pl->last_creature_hit = bid;
    }
    /* penetrate != 1 is false for wooden arrows, so immune[owner] is not
     * written. Projectile.cs 11477. */
    if (proj->penetrate != 1 || proj->applies_immunity_time_on_single_hits)
        npc->immune[proj->owner] = 10;
    proj->num_hits++;
    if (proj->penetrate > 0) {
        proj->penetrate--;
        if (proj->penetrate == 0 && stop_loop)
            *stop_loop = 1;
    }
    return TR_TICK_OK;
}
