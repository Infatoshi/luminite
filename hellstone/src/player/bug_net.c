/* Critter catching: Player.ItemCheck CatchingTool arm, ItemCheck_CatchCritters,
 * NPC.CheckCatchNPC, NPC.CatchNPC. This lane owns this file.
 *
 * Overlap: player-item-swing item_check.c ports ItemCheck_Inner / melee and
 * fail-closes at CatchCritters Player.cs:36364. Integrator should keep that
 * ItemCheck, call tr_player_item_check_catch_critters there, and drop
 * tr_tick_player_item_check from this file. CatchNPC uses Item.NewItem
 * (item_new.c); GetItem is the item-pickup lane and is not called from
 * CatchNPC (inventory fill happens on a later GrabItems).
 *
 * Oracle: Player.cs 35545 ItemCheck, 35553 Inner, 36234 OwnerOnlyCode,
 * 36351 CatchingTool gate, 36364 CatchCritters, 37267 CatchCritters body,
 * NPC.TML.cs 138 CheckCatchNPC, NPC.cs 60969 CatchNPC.
 */

#include "terraria/player/player.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>
#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_NPC_SLOTS = 200
};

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

static int32_t total_animation_time(const tr_tick_item_t *it)
{
    /* CombinedHooks.TotalAnimationTime CombinedHooks.cs 265 with
     * TotalUseSpeedMultiplier 1. */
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
    use_anim = tr_f32_to_i32((float)it->use_animation * result);
    if (use_anim < 1)
        use_anim = 1;
    return use_anim;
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

static int check_can_use(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                         const tr_tick_item_t *it, int *out)
{
    /* Player.ItemCheck_CheckCanUse Player.cs 42657. */
    *out = 0;
    if (item_is_air(it))
        return TR_TICK_OK;
    if (it->type == 3335)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse 3335 Player.cs:42669");
    if (p->pulley && it->fishing_pole > 0)
        return TR_TICK_OK;
    if (p->pulley && tr_item_sets_is_akite(it->type))
        return TR_TICK_OK;
    if (p->no_items)
        return TR_TICK_OK;
    if (it->mana > 0 && p->silence)
        return TR_TICK_OK;
    if (it->potion && p->potion_delay > 0)
        return TR_TICK_OK;
    if (it->shoot > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse shoot Player.cs:42749");
    *out = 1;
    return TR_TICK_OK;
}

static int start_actual_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    int32_t i;
    int32_t frames;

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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyItemAnimation tile Player.cs:3131");
    if (it->create_wall >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyItemAnimation wall Player.cs:3133");
    frames = total_animation_time(it);
    p->item_animation = frames;
    p->item_animation_max = frames;
    p->reuse_delay = it->reuse_delay;
    /* UseSound PlaySound is culled under Main.dedServ SoundEngine.cs 87. */
    (void)tr_item_sets_skips_initial_use_sound;
    return TR_TICK_OK;
}

static int apply_use_style(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           const tr_tick_item_t *it)
{
    /* ItemCheck_ApplyUseStyle_Inner Player.cs 41822. */
    (void)p;
    (void)it;
    if (sim->world.ded_serv)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED ApplyUseStyle client Player.cs:41824");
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

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    /* Microsoft.Xna.Framework.Rectangle.Intersects. */
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

int tr_npc_catch_npc(tr_tick_sim_t *sim, int32_t npc_slot, int32_t player_slot)
{
    tr_tick_npc_t *n;
    tr_tick_player_t *p;
    int32_t cx;
    int32_t cy;
    int32_t item_slot = 0;
    int rc;

    /* NPC.CatchNPC NPC.cs 60969. Dedicated-server netMode 0. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (npc_slot < 0 || npc_slot >= TR_NPC_SLOTS
        || npc_slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "CatchNPC npc slot %d NPC.cs:60969",
                                (int)npc_slot);
    n = &sim->npcs[npc_slot];
    if (!n->active)
        return TR_TICK_OK;
    if (player_slot < 0)
        player_slot = sim->world.my_player;
    if (player_slot < 0 || player_slot >= TR_TICK_SIM_PLAYER_CAP
        || player_slot >= sim->player_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "CatchNPC player slot %d NPC.cs:60974",
                                (int)player_slot);
    p = &sim->players[player_slot];
    if (sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CatchNPC netMode 1 NPC.cs:60977");
    if (n->catch_item <= 0)
        return TR_TICK_OK;
    if (n->type == 687)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CatchNPC mystic frog NPC.cs:60982");
    if (n->spawned_from_statue)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CatchNPC SpawnedFromStatue PoofOfSmoke NPC.cs:60985");
    /* Item.NewItem NPC.cs 60997. noBroadcast and noGrabDelay only affect
     * netMode 2 SendData; netMode 0 reserves the item for myPlayer. */
    cx = tr_f32_to_i32(p->position.x + (float)(p->width / 2));
    cy = tr_f32_to_i32(p->position.y + (float)(p->height / 2));
    rc = tr_item_new_item(sim, cx, cy, 0, 0, n->catch_item, 1, 0, &item_slot);
    if (rc != TR_TICK_OK)
        return rc;
    /* NetMessage.SendData SyncItem NPC.cs 60999 culled on netMode 0. */
    n->active = 0;
    /* NetMessage.SendData 23 NPC.cs 61002 culled on netMode 0. */
    (void)item_slot;
    return TR_TICK_OK;
}

static int check_catch_npc(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           tr_tick_item_t *item, int32_t npc_slot,
                           int32_t rx, int32_t ry, int32_t rw, int32_t rh)
{
    tr_tick_npc_t *n;
    int32_t nx;
    int32_t ny;
    int lava_proof;

    /* NPC.CheckCatchNPC NPC.TML.cs 138. CombinedHooks.CanCatchNPC is null
     * with no mods. */
    n = &sim->npcs[npc_slot];
    nx = tr_f32_to_i32(n->position.x);
    ny = tr_f32_to_i32(n->position.y);
    if (!rect_intersects(rx, ry, rw, rh, nx, ny, n->width, n->height))
        return TR_TICK_OK;
    lava_proof = tr_item_sets_lavaproof_catching_tool(item->type);
    if (!lava_proof && tr_item_sets_is_lava_bait(n->catch_item))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCatchNPC lava bait Hurt NPC.TML.cs:153");
    if (n->type == 585 || n->type == 583 || n->type == 584)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCatchNPC fairy ai[2] NPC.TML.cs:161");
    /* CombinedHooks.OnCatchNPC is a no-op with no mods. */
    return tr_npc_catch_npc(sim, npc_slot, p->who_am_i);
}

int tr_player_item_check_catch_critters(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                        tr_tick_item_t *item,
                                        int32_t rx, int32_t ry, int32_t rw,
                                        int32_t rh)
{
    int32_t i;
    int rc;

    /* Player.ItemCheck_CatchCritters Player.cs 37267. */
    for (i = 0; i < TR_NPC_SLOTS; i++) {
        if (i >= sim->npc_count)
            break;
        if (!sim->npcs[i].active || sim->npcs[i].catch_item <= 0)
            continue;
        rc = check_catch_npc(sim, p, item, i, rx, ry, rw, rh);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Oracle loops i < 200. Remaining slots above npc_count are inactive. */
    for (; i < TR_NPC_SLOTS && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (!sim->npcs[i].active || sim->npcs[i].catch_item <= 0)
            continue;
        rc = check_catch_npc(sim, p, item, i, rx, ry, rw, rh);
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
    int rc;

    /* ItemCheck_OwnerOnlyCode Player.cs 36234. */
    (void)weapon_damage;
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
    if (it->shoot > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ItemCheck_Shoot Player.cs:36292");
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
        if (p->item_animation > 0 && !p->mouse_interface) {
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
    if (it->pick > 0 || it->axe > 0 || it->hammer > 0 || it->type == 4711)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseMiningTools Player.cs:38092");
    if (it->type == 1326 || it->type == 5335)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseTeleportRod Player.cs:38011");
    if (it->create_tile >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlaceThing createTile Player.cs:32716");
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
    /* ItemCheck_EmitUseVisuals Player.cs 37312. Bug nets 1991/3183/4821
     * miss every type/dust/enchant branch. CombinedHooks.MeleeEffects is
     * a no-op with no mods. */
    if (sim->world.my_player == p->who_am_i
        && tr_item_sets_catching_tool(it->type)) {
        rc = tr_player_item_check_catch_critters(sim, p, it, rx, ry, rw, rh);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 3183 || it->type == 4821)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CutTiles bug net Player.cs:36367");
    if (it->damage > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CatchingTool melee damage Player.cs:36372");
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
    (void)mount_offset;
    /* PlayerInput.ShouldFastUseItem is false on the dedicated step. */
    if (item->fishing_pole > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED fishing cursor icon Player.cs:35571");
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
    if (item->fishing_pole > 0 || tr_item_sets_is_akite(item->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED HackHoldStyles Player.cs:43210");
    if (p->item_animation < 0)
        p->item_animation = 0;
    if (p->item_time < 0)
        p->item_time = 0;
    if (p->item_animation == 0 && p->reuse_delay > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyReuseDelay Player.cs:35778");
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
        if (item->potion && can_use)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyPotionDelay Player.cs:35697");
        if (item->mana > 0 && can_use)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED item mana buff Player.cs:35699");
        if (item->shoot > 0
            && tr_proj_sets_minion_targetting_feature(item->shoot)
            && p->alt_function_use == 2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED minion targeting Player.cs:35702");
        if (item->buff_type != 0 && item->buff_time != 0
            && item->mana <= 0 && item->shoot <= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyPetBuffs Player.cs:43450");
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
        if (item->mana > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyManaRegenDelay Player.cs:35727");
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
        rc = apply_use_style(sim, p, item2);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (p->is_petting_animal) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyHoldStyle petting Player.cs:41487");
    }
    if (!p->just_dropped_an_item) {
        if (tr_item_sets_torches(item->type)
            || tr_item_sets_water_torches(item->type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED EmitHeldItemLight torch Player.cs:41167");
        if (tr_item_sets_is_food(item->type) && p->item_animation >= 1)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED EmitFoodParticles Player.cs:36397");
        rc = owner_only_code(sim, p, item, weapon_damage);
        if (rc != TR_TICK_OK)
            return rc;
        if (item->hair_dye >= 0 && p->item_time == 0 && p->item_animation > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED hairDye Player.cs:35789");
        if ((item->heal_life > 0 || item->heal_mana > 0)
            && p->item_time == 0 && p->item_animation > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED heal item Player.cs:35797");
        if (item->buff_type > 0 && p->item_time == 0 && p->item_animation > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED buff item Player.cs:35804");
        if (item->type == 678 || item->type == 50 || item->type == 3124
            || item->type == 3199 || item->type == 5358 || item->type == 4263
            || item->type == 5360 || item->type == 4819 || item->type == 5361
            || item->type == 5359 || item->type == 2350 || item->type == 4870
            || item->type == 2351 || item->type == 2756)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED recall/conch item Player.cs:35811");
        if (p->who_am_i == sim->world.my_player) {
            if ((p->item_time_max != 0 && p->item_time == p->item_time_max)
                || (!item_is_air(item)
                    && item_not_same(item, &p->last_visualized_selected_item)))
                p->last_visualized_selected_item = *item;
        } else {
            p->last_visualized_selected_item = *item;
        }
        if (item->consumable)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED consumable stack Player.cs:36142");
        if (item->stack <= 0 && p->item_animation == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED empty inventory slot Player.cs:36185");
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
