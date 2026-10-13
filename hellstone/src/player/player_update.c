/* Player.* tick phase shell and Player.Update for type-B phase "player".
 * Census: out/cs/tick/census-v1/phases.json Player.Update method entries.
 * Movement sub-phases live in movement.c. UpdateBiomes lives in biomes.c.
 *
 * Dedicated-server step-v1/player aborts inside UpdateBiomes at
 * ManageSpecialBiomeVisuals (Player.cs:14188) because SkyManager/Filters are
 * not initialized. Main.ignoreErrors swallows the NRE. This body ports every
 * reached section in source order and returns at that site so the captured
 * after-state matches. The fall-damage block (Player.cs:21104-21171) is
 * isolated in fall.c as phase player.Fall.
 * after-state matches.
 *
 * The dead early path (Player.cs:20525 UpdateDead) and KillMe (Player.cs:32033)
 * are therefore never reached from phase player. They live in death.c as
 * named phases player.UpdateDead and player.KillMe.
 */

#include "terraria/checkpoint.h"
#include "terraria/npc/combat.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/world/door.h"
#include "terraria/world/pressure_plate.h"

#include <string.h>

enum {
    TR_PLAYER_HAIR_DYE_SITE = 20225u,
    TR_PLAYER_STAR_CLOAK_SITE = 20444u
};


/* Item.TurnToAir(fullReset: false). Item.cs:50735. */
static void purge_turn_to_air(tr_tick_item_t *it)
{
    it->type = 0;
    it->stack = 0;
    it->prefix = 0;
    it->net_id = 0;
    it->dye = 0;
    it->shoot = 0;
    it->mount_type = -1;
    it->active = 0;
}

static tr_ck_value_t *purge_unwrap(tr_ck_value_t *v)
{
    while (v && v->kind == TR_CK_KIND_NULLABLE)
        v = v->u.inner;
    return v && v->kind == TR_CK_KIND_OBJECT ? v : NULL;
}

/* The 40-slot loop over Chest.item, Player.cs:25360-25393. */
static int purge_container(tr_tick_sim_t *sim, tr_ck_value_t *box)
{
    tr_ck_value_t *items = box ? tr_ck_obj_field_fast(box, "item") : NULL;
    int32_t k;
    int rc;

    if (!items || items->kind != TR_CK_KIND_ARRAY || items->n < 40)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PurgeDD2EnergyCrystals container Player.cs:25360");
    for (k = 0; k < 40; k++) {
        tr_ck_value_t *io = purge_unwrap(&items->u.seq.items[k]);
        tr_tick_item_t it;

        if (!io)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED PurgeDD2EnergyCrystals chest item Player.cs:25360");
        rc = tr_tick_sim_load_item_object(sim, io, &it);
        if (rc != TR_TICK_OK)
            return rc;
        if (it.stack > 0 && it.type == 3822) {
            purge_turn_to_air(&it);
            rc = tr_tick_sim_store_item_object(sim, &it, io);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

/* Player.PurgeDD2EnergyCrystals. Player.cs:25343-25395: Etherian Mana
 * (3822) in the trash, the mouse item, the inventory and the open bank or
 * chest turns to air. Banks 1-3 and world chests are read from the
 * checkpoint tree. */
static int purge_dd2_energy_crystals(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot)
{
    tr_ck_value_t *trash = NULL;
    int32_t k;
    int rc;

    if (sim->ck && sim->ck->players.objects && slot >= 0 && slot < sim->player_count) {
        tr_ck_value_t *ty;

        trash = purge_unwrap(tr_ck_obj_field_fast(&sim->ck->players.objects[slot], "trashItem"));
        ty = trash ? tr_ck_obj_field_fast(trash, "type") : NULL;
        if (!ty || ty->kind != TR_CK_KIND_I32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED PurgeDD2EnergyCrystals trashItem Player.cs:25345");
        if (ty->u.i32 == 3822) {
            tr_tick_item_t t;

            rc = tr_tick_sim_load_item_object(sim, trash, &t);
            if (rc != TR_TICK_OK)
                return rc;
            purge_turn_to_air(&t);
            rc = tr_tick_sim_store_item_object(sim, &t, trash);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (sim->world.my_player == p->who_am_i && sim->world.mouse_item.type == 3822)
        purge_turn_to_air(&sim->world.mouse_item);
    for (k = 0; k < 59; k++) {
        if (p->inventory[k].stack > 0 && p->inventory[k].type == 3822)
            purge_turn_to_air(&p->inventory[k]);
    }
    if (p->chest == -5) {
        for (k = 0; k < 40; k++) {
            if (p->bank4_item[k].stack > 0 && p->bank4_item[k].type == 3822)
                purge_turn_to_air(&p->bank4_item[k]);
        }
    } else if (p->chest == -2 || p->chest == -3 || p->chest == -4 || p->chest > -1) {
        tr_ck_value_t *box = NULL;

        if (p->chest < 0) {
            const char *name = p->chest == -2 ? "bank" : p->chest == -3 ? "bank2" : "bank3";

            if (sim->ck && sim->ck->players.objects && slot >= 0 && slot < sim->player_count)
                box = purge_unwrap(tr_ck_obj_field_fast(&sim->ck->players.objects[slot], name));
        } else if (sim->ck) {
            int32_t f;

            for (f = 0; f < sim->ck->bin_section[3].field_count; f++) {
                tr_ck_field_t *fl = &sim->ck->bin_section[3].fields[f];

                if (fl->name && strcmp(fl->name, "Main.chest") == 0) {
                    if (fl->value.kind == TR_CK_KIND_ARRAY && p->chest < fl->value.n)
                        box = purge_unwrap(&fl->value.u.seq.items[p->chest]);
                    break;
                }
            }
        }
        rc = purge_container(sim, box);
        if (rc != TR_TICK_OK)
            return rc;
        if (box && p->chest > -1) {
            /* Tree write mirrors into the typed copy (chest lane). */
            rc = tr_tick_sim_chest_recapture(sim, p->chest);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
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

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static void bits_set(tr_tick_bits_byte_t *b, int bit, int on)
{
    uint8_t mask = (uint8_t)(1u << bit);
    if (on)
        b->value = (uint8_t)(b->value | mask);
    else
        b->value = (uint8_t)(b->value & (uint8_t)~mask);
}

static int update_hair_dye_dust(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.UpdateHairDyeDust Player.cs:20222-20239. TeamDyeShaderIndex is
     * ContentSamples.cs:24 GetShaderIdFromItemId(1984): hair shaders bind in
     * DyeInitializer.cs:170-380 order and 1984 is the 9th BindShader call
     * (HairShaderDataSet.cs:25 assigns ++_shaderDataCount), so the match is
     * hairDye == 9. */
    if (sim->world.net_mode != 2 && !sim->world.game_paused && !p->dead
        && !p->ghost && !p->stoned && !p->frozen && p->hair_dye == 9) {
        int rc;
        if (tr_rng_next_max(&sim->main_rand, 45, TR_PLAYER_HAIR_DYE_SITE) == 0) {
            int32_t type = tr_rng_next_range(&sim->main_rand, 139, 143,
                                             TR_PLAYER_HAIR_DYE_SITE);
            int32_t dslot = 6000;
            float fx;
            float fy;
            rc = tr_npc_dust_new(sim, p->position.x, p->position.y, p->width, 8,
                                 type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.2f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
            /* Player.cs:20230-20238. */
            fx = 1.0f + (float)tr_rng_next_range(&sim->main_rand, -50, 51,
                                                 TR_PLAYER_HAIR_DYE_SITE) * 0.01f;
            rc = tr_npc_dust_scale_velocity(sim, dslot, fx, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
            fy = 1.0f + (float)tr_rng_next_range(&sim->main_rand, -50, 51,
                                                 TR_PLAYER_HAIR_DYE_SITE) * 0.01f;
            rc = tr_npc_dust_scale_velocity(sim, dslot, 1.0f, fy);
            if (rc != TR_TICK_OK)
                return rc;
            fx = (float)tr_rng_next_range(&sim->main_rand, -50, 51,
                                          TR_PLAYER_HAIR_DYE_SITE) * 0.01f;
            fy = (float)tr_rng_next_range(&sim->main_rand, -50, 51,
                                          TR_PLAYER_HAIR_DYE_SITE) * 0.01f;
            rc = tr_npc_dust_add_velocity(sim, dslot, fx, fy);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_add_velocity(sim, dslot, 0.0f, -1.0f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_scale_mul(sim, dslot, 0.7f
                + (float)tr_rng_next_range(&sim->main_rand, -30, 31,
                                           TR_PLAYER_HAIR_DYE_SITE) * 0.01f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_add_velocity(sim, dslot, p->velocity.x * 0.2f,
                                          p->velocity.y * 0.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static void update_misc_counter(tr_tick_player_t *p)
{
    /* Player.UpdateMiscCounter Player.cs:23873. */
    p->misc_counter++;
    if (p->misc_counter >= 300)
        p->misc_counter = 0;
}

static void update_social_shadow(tr_tick_player_t *p)
{
    /* Player.UpdateSocialShadow Player.cs:13842. */
    p->shadow_direction[2] = p->shadow_direction[1];
    p->shadow_direction[1] = p->shadow_direction[0];
    p->shadow_direction[0] = p->direction;
    p->shadow_count++;
    if (p->shadow_count == 1) {
        p->shadow_pos[2] = p->shadow_pos[1];
        p->shadow_rotation[2] = p->shadow_rotation[1];
        p->shadow_origin[2] = p->shadow_origin[1];
    } else if (p->shadow_count == 2) {
        p->shadow_pos[1] = p->shadow_pos[0];
        p->shadow_rotation[1] = p->shadow_rotation[0];
        p->shadow_origin[1] = p->shadow_origin[0];
    } else if (p->shadow_count >= 3) {
        p->shadow_count = 0;
        p->shadow_pos[0] = p->position;
        p->shadow_pos[0].y += p->gfx_off_y;
        p->shadow_rotation[0] = p->full_rotation;
        p->shadow_origin[0] = p->full_rotation_origin;
    }
}

static int player_update(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int flag = 0;
    float num4;
    float num5;

    rc = require_slot(sim, i, &p);
    if (rc != TR_TICK_OK)
        return rc;

    /* Player.Update Player.cs:20251. CurrentPlayerOverride disposes even
     * when UpdateBiomes throws, so _currentPlayerOverride is unchanged. */

    if (i == sim->world.my_player && sim->world.net_mode != 2) {
        /* LockOnHelper.Update Player.cs:20256. No captured field writes. */
    }

    if (i == sim->world.my_player && sim->world.dont_starve_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DontStarveDarknessDamageDealer Player.cs:20260");
    }

    p->max_fall_speed = 10.0f;
    p->gravity = sim->world.player_default_gravity;
    sim->world.player_jump_height = 15;
    sim->world.player_jump_speed = 5.01f;
    p->max_run_speed = 3.0f;
    p->run_acceleration = 0.08f;
    p->run_slowdown = 0.2f;
    p->acc_run_speed = p->max_run_speed;
    /* Player.cs:20270. Cart mounts skip clearing onWrongGround. */
    if (!p->mount.active || !tr_mount_is_cart(p->mount.type))
        p->on_wrong_ground = 0;

    p->held_proj = -1;
    p->instant_movement_accumulated_this_frame.x = 0.0f;
    p->instant_movement_accumulated_this_frame.y = 0.0f;
    /* PortalPhysicsEnabled: _portalPhysicsTime > 0 && !mount.Active.
     * Player.cs 2825-2831, 20275-20276. */
    if (p->portal_physics_time > 0 && !p->mount.active)
        p->max_fall_speed = 35.0f;

    if (p->shimmer_wet || p->shimmering) {
        /* Player.cs:20278-20287. */
        if (p->shimmering) {
            p->gravity *= 0.9f;
            p->max_fall_speed *= 0.9f;
        } else {
            p->gravity = 0.15f;
            sim->world.player_jump_height = 23;
            sim->world.player_jump_speed = 5.51f;
        }
    } else if (p->wet) {
        /* Player.cs:20289. Honey / merman / trident / water gravity. */
        if (p->honey_wet) {
            p->gravity = 0.1f;
            p->max_fall_speed = 3.0f;
        } else if (p->merman) {
            p->gravity = 0.3f;
            p->max_fall_speed = 7.0f;
        } else if (p->trident && !p->lava_wet) {
            /* Player.cs:20298-20307. */
            p->gravity = 0.25f;
            p->max_fall_speed = 6.0f;
            sim->world.player_jump_height = 25;
            sim->world.player_jump_speed = 5.51f;
            if (p->control_up) {
                p->gravity = 0.1f;
                p->max_fall_speed = 2.0f;
            }
        } else {
            p->gravity = 0.2f;
            p->max_fall_speed = 5.0f;
            sim->world.player_jump_height = 30;
            sim->world.player_jump_speed = 6.01f;
        }
    }
    if (p->vortex_debuff)
        p->gravity = 0.0f;

    p->max_fall_speed += 0.01f;

    if (sim->world.my_player == i) {
        if (sim->world.map_fullscreen)
            p->quick_grapple_cooldown = 3; /* GamepadEnableGrappleCooldown Player.cs:20130. */
        else if (p->quick_grapple_cooldown > 0)
            p->quick_grapple_cooldown--;

        /* TileObject.objectPreview.Reset Player.cs:20327
         * (TileObjectPreviewData.cs:138), _data included. */
        rc = tr_player_object_preview_reset(sim);
        if (rc != TR_TICK_OK)
            return rc;

        if (sim->world.dd2_event_downed_invasion_t1
            || sim->world.dd2_event_downed_invasion_t2
            || sim->world.dd2_event_downed_invasion_t3)
            p->downed_dd2_event_any_difficulty = 1;

        p->auto_reuse_all_weapons = sim->world.settings_enabled_auto_reuse_all_items;
    }

    if (sim->world.npc_free_cake) {
        /* Player.cs 20334-20338: a talk with the Party Girl hands out a
         * Slice of Cake (3750). talkNPC lives in sim->player_talk_npc
         * (schema-skipped). */
        int32_t who = p->who_am_i >= 0 && p->who_am_i < TR_TICK_SIM_PLAYER_CAP
            ? sim->player_talk_npc[p->who_am_i] : -1;
        if (who >= 0 && who < TR_TICK_SIM_NPC_CAP && sim->npcs[who].type == 208) {
            int32_t new_slot = 400;
            sim->world.npc_free_cake = 0;
            if (sim->world.net_mode != 1) {
                rc = tr_item_new_item(sim, (int32_t)p->position.x,
                                      (int32_t)p->position.y, p->width, p->height,
                                      3750, 1, 0, &new_slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    if (p->emote_time > 0)
        p->emote_time--;

    if (p->ghost_dmg > 0.0f)
        p->ghost_dmg -= 6.6666665f;
    if (p->ghost_dmg < 0.0f)
        p->ghost_dmg = 0.0f;

    if (expert_mode(sim)) {
        if (p->life_steal < 70.0f)
            p->life_steal += 0.5f;
        if (p->life_steal > 70.0f)
            p->life_steal = 70.0f;
    } else {
        if (p->life_steal < 80.0f)
            p->life_steal += 0.6f;
        if (p->life_steal > 80.0f)
            p->life_steal = 80.0f;
    }

    /* ResizeHitbox Player.cs:23806. HeightOffsetBoost is mount.HeightBoost
     * when mount.Active (Player.cs:2260). */
    if (p->mount.active && !tr_mount_supported(p->mount.type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ResizeHitbox mount type %d Player.cs:23809",
                                (int)p->mount.type);
    }
    p->position.y += (float)p->height;
    /* HeightOffsetBoost Player.cs:2260: the mount, else the stool in use. */
    p->height = 42 + (p->mount.active ? tr_mount_height_boost(p)
                      : (p->portable_stool_info.is_in_use
                             ? p->portable_stool_info.height_boost : 0));
    p->position.y -= (float)p->height;
    if (p->mount.active && p->mount.type == 0) {
        /* Player.cs:20365-20370. */
        int32_t num = (int32_t)(p->position.x + (float)(p->width / 2)) / 16;
        int32_t lj = (int32_t)(p->position.y + (float)(p->height / 2) - 14.0f) / 16;
        int rcl = tr_light_add(sim, num, lj, 0.5f, 0.2f, 0.05f);
        if (rcl == TR_TICK_OK)
            rcl = tr_light_add(sim, num + p->direction, lj, 0.5f, 0.2f, 0.05f);
        if (rcl == TR_TICK_OK)
            rcl = tr_light_add(sim, num + p->direction * 2, lj, 0.5f, 0.2f, 0.05f);
        if (rcl != TR_TICK_OK)
            return rcl;
    }

    p->out_of_range = 0;
    if (p->who_am_i != sim->world.my_player) {
        if (sim->world.net_mode == 1) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED remote section load Player.cs:20391");
        }
        if (flag) {
            p->out_of_range = 1;
            p->num_minions = 0;
            p->slots_minions = 0.0f;
            p->item_animation = 0;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED outOfRange UpdateBuffs Player.cs:20399");
        }
    }

    if (p->tank_pet >= 0) {
        if (!p->tank_pet_reset)
            p->tank_pet_reset = 1;
        else
            p->tank_pet = -1;
    }

    if (i == sim->world.my_player) {
        /* IsVoidVaultEnabled = HasItem(4131) Player.cs:20412; HasItem
         * Player.cs:46199 scans inventory[0..57]. */
        int32_t vb;
        int has = 0;
        for (vb = 0; vb < 58; vb++) {
            if (p->inventory[vb].type == 4131 && p->inventory[vb].stack > 0) {
                has = 1;
                break;
            }
        }
        bits_set(&p->void_vault_info, 0, has);
    }

    if (p->chat_overhead.time_left > 0)
        p->chat_overhead.time_left--;

    if (p->snow_ball_launcher_interaction_cooldown > 0)
        p->snow_ball_launcher_interaction_cooldown--;

    /* Math.Max(0, environmentBuffImmunityTimer - 1) Player.cs:20420. */
    if (p->environment_buff_immunity_timer > 0)
        p->environment_buff_immunity_timer--;
    else
        p->environment_buff_immunity_timer = 0;

    if (flag)
        return TR_TICK_OK;

    rc = update_hair_dye_dust(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    update_misc_counter(p);

    /* PlayerLoader.PreUpdate: no ModPlayer hooks. */

    p->inferno_counter++;
    if (p->inferno_counter >= 180)
        p->inferno_counter = 0;

    p->time_since_last_dash_started++;
    if (p->time_since_last_dash_started >= 300)
        p->time_since_last_dash_started = 300;

    p->frames_left_eligible_for_deadmans_chest_death_achievement--;
    if (p->frames_left_eligible_for_deadmans_chest_death_achievement < 0)
        p->frames_left_eligible_for_deadmans_chest_death_achievement = 0;

    if (p->titanium_storm_cooldown > 0)
        p->titanium_storm_cooldown--;

    if (p->star_cloak_cooldown > 0) {
        /* Player.cs:20440-20458. The Next(5) dust gate and the two
         * NewDustDirect calls (Next(20,26) scale before each NewDust). The
         * trailing PlaySound(25) is presentation. */
        p->star_cloak_cooldown--;
        if (tr_rng_next_max(&sim->main_rand, 5, TR_PLAYER_STAR_CLOAK_SITE) == 0) {
            int k;
            for (k = 0; k < 2; k++) {
                float scale = (float)tr_rng_next_range(&sim->main_rand, 20, 26,
                                                       TR_PLAYER_STAR_CLOAK_SITE) * 0.1f;
                float vx;
                float vy;
                int32_t dslot = 6000;
                rc = tr_npc_dust_new(sim, p->position.x, p->position.y, p->width,
                                     p->height, 45, 0.0f, 0.0f, 255, 0, 0, 0, 0,
                                     scale, &dslot);
                if (rc != TR_TICK_OK)
                    return rc;
                /* NewDustDirect velocity NaN guard never fires. */
                rc = tr_npc_dust_set_bool(sim, dslot, "noLight", 1);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = tr_npc_dust_set_bool(sim, dslot, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = tr_npc_dust_scale_velocity(sim, dslot, 0.5f, 0.5f);
                if (rc != TR_TICK_OK)
                    return rc;
                /* velocity.X = 0f; velocity.Y -= 0.5f. */
                rc = tr_npc_dust_get_vec2(sim, dslot, "velocity", &vx, &vy);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = tr_npc_dust_set_vec2(sim, dslot, "velocity", 0.0f, vy - 0.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    p->time_since_last_immune_get++;
    if (p->time_since_last_immune_get >= 10000)
        p->time_since_last_immune_get = 10000;

    num4 = (float)sim->world.max_tiles_x / 4200.0f;
    num4 *= num4;
    num5 = (float)((double)(p->position.y / 16.0f - (60.0f + 10.0f * num4))
                   / (sim->world.world_surface / 6.0));
    if (sim->world.remix_world)
        num5 = (float)((double)(p->position.y / 16.0f - (60.0f + 10.0f * num4))
                       / (sim->world.world_surface / 1.0));
    if (sim->world.remix_world) {
        if ((double)num5 < 0.1)
            num5 = 0.1f;
    } else if ((double)num5 < 0.25) {
        num5 = 0.25f;
    }
    if (num5 > 1.0f)
        num5 = 1.0f;
    p->gravity *= num5;
    p->max_regen_delay = (1.0f - (float)p->stat_mana / (float)p->stat_mana_max2) * 60.0f * 4.0f
        + 45.0f;
    p->max_regen_delay *= 0.7f;

    update_social_shadow(p);
    rc = tr_player_update_teleport_visuals(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    p->who_am_i = i;
    if (p->who_am_i == sim->world.my_player) {
        /* Player.cs:20489-20490. */
        if (!sim->world.dd2_event_ongoing) {
            rc = purge_dd2_energy_crystals(sim, p, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* TryPortalJumping Player.cs:20492 (npc-combat lane, portal.c). */
        rc = tr_projectile_portal_try_player(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        /* doorHelper.Update Player.cs:20494, in-world ticks only (the
         * isolated step fixtures carry no door state). */
        if (sim->in_world_tick) {
            rc = tr_player_door_helper_update(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (p->run_sound_delay > 0)
        p->run_sound_delay--;
    if (p->attack_cd > 0)
        p->attack_cd--;
    if (p->item_animation == 0)
        p->attack_cd = 0;
    if (p->potion_delay > 0)
        p->potion_delay--;

    if (i == sim->world.my_player) {
        /* trashItem is unbound. Empty trash (type 0) takes neither branch.
         * Player.cs:20510. */
        rc = tr_player_update_biomes(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        /* ManageSpecialBiomeVisuals throws; ignoreErrors aborts Update.
         * UpdateMinionTarget, the controlQuickHeal/Mana/Mount block
         * (Player.cs:20579), and the rest of Player.Update do not run.
         * The quick-action block is unreached, not a no-op port and not
         * fail-closed at that site. Isolated phases player.QuickHeal /
         * QuickMana / QuickBuff / QuickActions cover it. */
        return TR_TICK_OK;
    }

    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Player.Update remote slot Player.cs:20518");
}

int tr_player_update(tr_tick_sim_t *sim, int32_t slot)
{
    return player_update(sim, slot);
}

int tr_tick_phase_player(tr_tick_sim_t *sim, int32_t slot)
{
    int32_t start;
    int32_t end;
    int32_t i;
    int rc;

    if (!sim)
        return TR_TICK_ERR_ARG;
    /* LuminiteTickPhases.InvokePlayer LuminiteTickPhases.cs:204. */
    start = slot >= 0 ? slot : 0;
    end = slot >= 0 ? slot + 1 : sim->player_count;
    if (end > TR_TICK_SIM_PLAYER_CAP)
        end = TR_TICK_SIM_PLAYER_CAP;
    if (end > sim->player_count)
        end = sim->player_count;
    for (i = start; i < end; i++) {
        if (!sim->players[i].active)
            continue;
        rc = player_update(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_player_phase(tr_tick_sim_t *sim, const char *name, int32_t slot)
{
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!name || name[0] == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNKNOWN_PHASE, "unknown phase");
    if (strcmp(name, "player") == 0)
        return tr_tick_phase_player(sim, slot);
    if (strcmp(name, "player.UpdateState") == 0)
        return tr_player_update_state(sim, slot);
    if (strcmp(name, "player.UpdateHorizontalSpeeds") == 0)
        return tr_player_update_horizontal_speeds(sim, slot);
    if (strcmp(name, "player.UpdatePlayerPosition") == 0)
        return tr_player_update_player_position(sim, slot);
    if (strcmp(name, "player.UpdateSitting") == 0)
        return tr_player_update_sitting(sim, slot);
    if (strcmp(name, "player.ResetEffects") == 0)
        return tr_tick_player_reset_effects(sim, slot);
    if (strcmp(name, "player.Rope") == 0)
        return tr_player_update_rope(sim, slot);
    if (strcmp(name, "player.SwitchTiles") == 0)
        return tr_player_switch_tiles(sim, slot);
    if (strcmp(name, "player.UpdateBuffs") == 0)
        return tr_tick_player_update_buffs(sim, slot);
    if (strcmp(name, "player.UpdateLifeRegen") == 0)
        return tr_tick_player_update_life_regen(sim, slot);
    if (strcmp(name, "player.UpdateManaRegen") == 0)
        return tr_tick_player_update_mana_regen(sim, slot);
    if (strcmp(name, "player.UpdateImmunity") == 0)
        return tr_tick_player_update_immunity(sim, slot);
    if (strcmp(name, "player.UpdateEffects") == 0)
        return tr_mount_update_effects(sim, slot);
    if (strcmp(name, "player.UpdateFrame") == 0)
        return tr_mount_update_frame(sim, slot);
    if (strcmp(name, "player.MountRunSpeeds") == 0)
        return tr_mount_run_speeds(sim, slot);
    if (strcmp(name, "player.CheckMountBuff") == 0)
        return tr_mount_check_buff(sim, slot);
    if (strcmp(name, "player.UpdateJumpHeight") == 0)
        return tr_player_update_jump_height(sim, slot);
    if (strcmp(name, "player.JumpMovement") == 0)
        return tr_player_jump_movement(sim, slot);
    if (strcmp(name, "player.UpdateDead") == 0)
        return tr_tick_player_update_dead(sim, slot);
    if (strcmp(name, "player.Update_NPCCollision") == 0)
        return tr_tick_player_update_npc_collision(sim, slot);
    if (strcmp(name, "player.GrappleMovement") == 0)
        return tr_tick_player_grapple_movement(sim, slot);
    if (strcmp(name, "player.GrabItems") == 0)
        return tr_tick_player_grab_items(sim, slot);
    if (strcmp(name, "player.ItemCheck") == 0)
        return tr_tick_player_item_check(sim, slot);
    if (strcmp(name, "player.UpdateTouchingTiles") == 0)
        return tr_tick_player_update_touching_tiles(sim, slot);
    if (strcmp(name, "player.ApplyTouchDamage") == 0)
        return tr_tick_player_apply_touch_damage(sim, slot);
    if (strcmp(name, "player.StickyMovement") == 0)
        return tr_tick_player_sticky_movement(sim, slot);
    if (strcmp(name, "player.UpdateBiomes") == 0)
        return tr_tick_player_update_biomes(sim, slot);
    if (strcmp(name, "player.UpdateEquips") == 0)
        return tr_tick_player_update_equips(sim, slot);
    if (strcmp(name, "player.UpdateArmorSets") == 0)
        return tr_tick_player_update_armor_sets(sim, slot);
    if (strcmp(name, "player.WingMovement") == 0)
        return tr_player_wing_movement(sim, slot);
    if (strcmp(name, "player.Wings") == 0)
        return tr_player_wings(sim, slot);
    if (strcmp(name, "player.UpdateMinionTarget") == 0)
        return tr_tick_player_update_minion_target(sim, slot);
    if (strcmp(name, "player.UpdateProjectileCaches") == 0)
        return tr_tick_player_update_projectile_caches(sim, slot);
    if (strcmp(name, "player.UpdateDyes") == 0)
        return tr_tick_player_update_dyes(sim, slot);
    if (strcmp(name, "player.UpdateVisibleAccessories") == 0)
        return tr_tick_player_update_visible_accessories(sim, slot);
    if (strcmp(name, "player.ResetVisibleAccessories") == 0)
        return tr_tick_player_reset_visible_accessories(sim, slot);
    if (strcmp(name, "player.LavaHoney") == 0)
        return tr_player_lava_honey(sim, slot);
    if (strcmp(name, "player.HoneyCollision") == 0)
        return tr_player_honey_collision(sim, slot);
    if (strcmp(name, "player.Fall") == 0)
        return tr_player_fall(sim, slot);
    if (strcmp(name, "player.CheckDrowning") == 0)
        return tr_player_check_drowning(sim, slot);
    if (strcmp(name, "player.Water") == 0)
        return tr_player_water(sim, slot);
    if (strcmp(name, "player.WaterCollision") == 0)
        return tr_player_water_collision(sim, slot);
    if (strcmp(name, "player.QuickHeal") == 0)
        return tr_tick_player_quick_heal(sim, slot);
    if (strcmp(name, "player.QuickMana") == 0)
        return tr_tick_player_quick_mana(sim, slot);
    if (strcmp(name, "player.QuickBuff") == 0)
        return tr_tick_player_quick_buff(sim, slot);
    if (strcmp(name, "player.QuickMount") == 0)
        return tr_tick_player_quick_mount(sim, slot);
    if (strcmp(name, "player.QuickActions") == 0)
        return tr_tick_player_quick_actions(sim, slot);
    if (strcmp(name, "player.Craft") == 0)
        return tr_tick_player_craft(sim, slot);
    if (strcmp(name, "player.FindRecipes") == 0)
        return tr_tick_player_find_recipes(sim, slot);
    if (strcmp(name, "player.LookForTileInteractions") == 0)
        return tr_tick_player_look_for_tile_interactions(sim, slot);
    if (strcmp(name, "player.HandleBeingInChestRange") == 0)
        return tr_tick_player_handle_being_in_chest_range(sim, slot);
    if (strcmp(name, "player.KillMe") == 0)
        return tr_tick_player_kill_me(sim, slot);
    if (strcmp(name, "player.dropItemCheck") == 0)
        return tr_tick_player_drop_item_check(sim, slot);
    if (strcmp(name, "player.DashMovement") == 0)
        return tr_player_dash_movement(sim, slot);
    if (strcmp(name, "player.DoubleTap") == 0)
        return tr_player_double_tap(sim, slot);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED phase=%s (Player.cs census player.*)",
                            name);
}

int tr_tick_player_update_state(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdateState", slot);
}

int tr_tick_player_update_horizontal_speeds(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdateHorizontalSpeeds", slot);
}

int tr_tick_player_update_player_position(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdatePlayerPosition", slot);
}

int tr_tick_player_update_sitting(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdateSitting", slot);
}
