/* Player.UpdateBuffs. Named type-B phase.
 * UpdateLifeRegen / UpdateManaRegen live in regen.c.
 * UpdateImmunity lives in immunity.c. Oracle: Player.cs.
 */

#include "terraria/player/player.h"
#include "terraria/light.h"
#include "terraria/npc/npc.h"
#include "terraria/tables/npc_sets.h"

#include "terraria/tables/buff.h"

#include <math.h>
#include <stddef.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44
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

static void extra_jump_enable_flipper(tr_tick_player_t *p)
{
    /* accFlipper setter Player.cs:1856. ExtraJumpState.Enable + Available. */
    p->extra_jumps[0].enabled = 1;
    p->extra_jumps[0].available = 1;
}

static int apply_buff_type(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t *j)
{
    int32_t type;
    int32_t idx;
    int row;

    idx = *j;
    type = p->buff_type[idx];
    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateBuffs unknown buffType %d Player.cs:8140",
                                (int)type);

    /* Player.cs:8140. Type 1 Obsidian Skin is before the mount table. */
    if (type == 1) {
        /* Obsidian Skin Player.cs:8140-8143. */
        p->lava_immune = 1;
        p->fire_walk = 1;
        p->buff_immune[24] = 1;
        return TR_TICK_OK;
    }
    if (!tr_buff_sets_basic_mount_data_is_null(row)) {
        int32_t mount_id;
        int rc;

        /* Player.cs:8145. Rudolph/Bunny/Slime use the explicit arms below;
         * BasicMountData is the minecart table. */
        mount_id = tr_buff_sets_basic_mount_data_mount_id(row);
        if (!tr_mount_supported(mount_id))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateBuffs BasicMountData buffType %d Player.cs:8145",
                                    (int)type);
        rc = tr_mount_set(sim, p, mount_id,
                          tr_buff_sets_basic_mount_data_face_left(row) ? 1 : 0);
        if (rc != TR_TICK_OK)
            return rc;
        p->buff_time[idx] = 10;
        return TR_TICK_OK;
    }

    switch (type) {
    case 165:
        /* Dryad's Blessing Player.cs:8435-8441 (npc-combat lane). */
        p->life_regen += 6;
        tr_player_defense_add(sim, p, 8);
        p->dryad_ward = 1;
        if (p->thorns < 1.0f)
            p->thorns += 0.5f;
        return TR_TICK_OK;
    /* Flag and stat buffs, Player.cs UpdateBuffs (line of each arm). */
    case 4: p->gills = 1; return TR_TICK_OK;                      /* 8187 */
    case 17: p->detect_creature = 1; return TR_TICK_OK;           /* 8233 */
    case 43: p->defended_by_paladin = 1; return TR_TICK_OK;       /* 9691 */
    case 58: p->palladium_regen = 1; return TR_TICK_OK;           /* 8279 */
    case 88: p->chaos_state = 1; return TR_TICK_OK;               /* 8285 */
    case 103: p->dripping = 1; return TR_TICK_OK;                 /* 9586 */
    case 104: p->pick_speed -= 0.25f; return TR_TICK_OK;          /* 8306 */
    case 105: p->life_magnet = 1; return TR_TICK_OK;              /* 8309 */
    case 106: p->calmed = 1; return TR_TICK_OK;                   /* 8312 */
    case 107:                                                     /* 8324 */
        p->tile_speed += 0.25f;
        p->wall_speed += 0.25f;
        p->block_range++;
        return TR_TICK_OK;
    case 109:                                                     /* 8332 */
        p->ignore_water = 1;
        extra_jump_enable_flipper(p);
        return TR_TICK_OK;
    case 110: p->max_minions++; return TR_TICK_OK;                /* 8336 */
    case 111: p->danger_sense = 1; return TR_TICK_OK;             /* 8345 */
    case 112: p->ammo_potion = 1; return TR_TICK_OK;              /* 8348 */
    case 113:                                                     /* 8351-8354 Lifeforce */
        p->life_force = 1;
        p->stat_life_max2 += p->stat_life_max / 5 / 20 * 20;
        return TR_TICK_OK;
    case 114: p->endurance += 0.1f; return TR_TICK_OK;            /* 8355 */
    case 115: tr_player_crit_add(sim, p, 1, 10.0f); return TR_TICK_OK; /* 8358 allCrit */
    case 119: p->love_struck = 1; return TR_TICK_OK;              /* 8416 */
    case 257:                                                     /* 8425-8433 */
        if (sim->world.my_player == p->who_am_i) {
            if (p->buff_time[idx] > 36000)
                p->luck_potion = 3;
            else if (p->buff_time[idx] > 18000)
                p->luck_potion = 2;
            else
                p->luck_potion = 1;
        }
        return TR_TICK_OK;
    case 116: {
        /* Inferno Player.cs:8366-8406. */
        float cx = p->position.x + (float)(p->width / 2);
        float cy = p->position.y + (float)(p->height / 2);
        int flag = p->inferno_counter % 60 == 0;
        int32_t k;
        int rc;

        p->inferno = 1;
        rc = tr_light_add(sim, (int32_t)(cx / 16.0f), (int32_t)(cy / 16.0f), 0.65f, 0.4f, 0.1f);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->who_am_i != sim->world.my_player)
            return TR_TICK_OK;
        for (k = 0; k < 200 && k < sim->npc_count; k++) {
            tr_tick_npc_t *n = &sim->npcs[k];
            float dx;
            float dy;
            int32_t b;
            int has = 0;
            if (!n->active || n->friendly || n->damage <= 0 || n->dont_take_damage
                || n->buff_immune[323])
                continue;
            /* CanNPCBeHitByPlayerOrPlayerProjectile Player.cs:17359. */
            if (p->dont_hurt_critters && tr_npc_sets_counts_as_critter(n->type))
                continue;
            dx = cx - (n->position.x + (float)(n->width / 2));
            dy = cy - (n->position.y + (float)(n->height / 2));
            if (!((float)sqrt((double)(dx * dx + dy * dy)) <= 200.0f))
                continue;
            for (b = 0; b < 20; b++) {
                if (n->buff_time[b] >= 1 && n->buff_type[b] == 323) {
                    has = 1;
                    break;
                }
            }
            if (!has) {
                rc = tr_npc_add_buff(sim, n, 323, 120, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (flag) {
                rc = tr_player_apply_damage_to_npc(sim, p, k, 20, 0.0f, 0, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (p->hostile)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Inferno hostile players Player.cs:8390");
        return TR_TICK_OK;
    }
    case 121: p->fishing_skill += 15; return TR_TICK_OK;          /* 8315 */
    case 122: p->sonar_potion = 1; return TR_TICK_OK;             /* 8318 */
    case 123: p->crate_potion = 1; return TR_TICK_OK;             /* 8321 */
    case 124: p->resist_cold = 1; return TR_TICK_OK;              /* 8422 */
    case 137: p->dripping_slime = 1; return TR_TICK_OK;           /* 9589 */
    case 149:                                                     /* 9676-9690 */
        p->webbed = 1;
        if (p->velocity.y != 0.0f) {
            p->velocity.x = 0.0f;
            p->velocity.y = 1E-06f;
        } else {
            p->velocity.x = 0.0f;
            p->velocity.y = 0.0f;
        }
        sim->world.player_jump_height = 0;
        p->gravity = 0.0f;
        p->move_speed = 0.0f;
        p->dash = 0;
        p->dash_type = 0;
        p->no_knockback = 1;
        return tr_player_remove_all_grappling_hooks(sim, p);
    case 197: p->slow_ogre_spit = 1; return TR_TICK_OK;           /* 9667 */
    case 198: p->parry_damage_buff = 1; return TR_TICK_OK;        /* 9670 */
    case 205: p->ballista_panic = 1; return TR_TICK_OK;           /* 9661 */
    case 312: p->cool_whip_buff = 1; return TR_TICK_OK;           /* 8300 */
    case 320: p->dripping_sparkle_slime = 1; return TR_TICK_OK;   /* 9592 */
    case 336: p->hearty_meal = 1; return TR_TICK_OK;              /* 9831 */
    case 343: p->biome_sight = 1; return TR_TICK_OK;              /* 8205 */
    case 159:                                                     /* 8161-8166 Sharpened */
        tr_player_armor_pen_add(sim, p, 2, 12.0f);
        return TR_TICK_OK;
    /* Weapon imbues: meleeEnchant 1-8, Player.cs 9834-9856. */
    case 71: p->melee_enchant = 1; return TR_TICK_OK;
    case 73: p->melee_enchant = 2; return TR_TICK_OK;
    case 74: p->melee_enchant = 3; return TR_TICK_OK;
    case 75: p->melee_enchant = 4; return TR_TICK_OK;
    case 76: p->melee_enchant = 5; return TR_TICK_OK;
    case 77: p->melee_enchant = 6; return TR_TICK_OK;
    case 78: p->melee_enchant = 7; return TR_TICK_OK;
    case 79: p->melee_enchant = 8; return TR_TICK_OK;
    case 2:
        /* Regeneration Player.cs:8181. */
        p->life_regen += 4;
        return TR_TICK_OK;
    case 3:
        /* Swiftness Player.cs:8184. */
        p->move_speed += 0.25f;
        return TR_TICK_OK;
    case 8:
        /* Featherfall Player.cs:8199. */
        p->slow_fall = 1;
        return TR_TICK_OK;
    case 9:
        /* Spelunker Player.cs:8202. */
        p->find_treasure = 1;
        return TR_TICK_OK;
    case 11:
        /* Shine Player.cs:8211. */
        return tr_light_add(sim, (int32_t)(p->position.x + (float)(p->width / 2)) / 16,
                            (int32_t)(p->position.y + (float)(p->height / 2)) / 16, 0.8f,
                            0.95f, 1.0f);
    case 12:
        /* Night Owl Player.cs:8214. */
        p->night_vision = 1;
        return TR_TICK_OK;
    case 15:
        /* Water Walking Player.cs:8224. */
        p->water_walk = 1;
        return TR_TICK_OK;
    case 18:
        /* Gravitation Player.cs:8236. */
        p->grav_control = 1;
        return TR_TICK_OK;
    case 6:
        /* Mana Regeneration Player.cs:8193. */
        p->mana_regen_buff = 1;
        return TR_TICK_OK;
    case 13:
        /* Battle Player.cs:8217. */
        p->enemy_spawns = 1;
        return TR_TICK_OK;
    case 90: {
        int rc;

        /* Rudolph Player.cs:8922. */
        rc = tr_mount_set(sim, p, 0, 0);
        if (rc != TR_TICK_OK)
            return rc;
        p->buff_time[idx] = 10;
        return TR_TICK_OK;
    }
    case 128: {
        int rc;

        /* Bunny Player.cs:8926. */
        rc = tr_mount_set(sim, p, 1, 0);
        if (rc != TR_TICK_OK)
            return rc;
        p->buff_time[idx] = 10;
        return TR_TICK_OK;
    }
    case 130: {
        int rc;

        /* Slime Player.cs:8934. */
        rc = tr_mount_set(sim, p, 3, 0);
        if (rc != TR_TICK_OK)
            return rc;
        p->buff_time[idx] = 10;
        return TR_TICK_OK;
    }
    case 129:
    case 131:
    case 132:
    case 141:
    case 142:
    case 143:
    case 162:
    case 168:
    case 193:
    case 212:
    case 230:
    case 265:
    case 275:
    case 276:
    case 277:
    case 278:
    case 279:
    case 280:
    case 281:
    case 282:
    case 283:
    case 305:
    case 318:
    case 342: {
        int rc;
        int32_t mount_id = -1;

        /* Remaining mount buffs Player.cs:8930-9038. */
        switch (type) {
        case 129: mount_id = 2; break;
        case 131: mount_id = 4; p->ignore_water = 1;
            extra_jump_enable_flipper(p); break;
        case 132: mount_id = 5; break;
        case 141: mount_id = 7; break;
        case 142: mount_id = 8; break;
        case 143: mount_id = 9; break;
        case 162: mount_id = 10; break;
        case 168: mount_id = 12; p->ignore_water = 1;
            extra_jump_enable_flipper(p); break;
        case 193: mount_id = 14; break;
        case 212: mount_id = 17; break;
        case 230: mount_id = 23; break;
        case 265: mount_id = 37; p->can_float_in_water = 1;
            extra_jump_enable_flipper(p); break;
        case 275: mount_id = 40; break;
        case 276: mount_id = 41; break;
        case 277: mount_id = 42; break;
        case 278: mount_id = 43; break;
        case 279: mount_id = 44; p->ignore_water = 1;
            extra_jump_enable_flipper(p); break;
        case 280: mount_id = 45; break;
        case 281: mount_id = 46; break;
        case 282: mount_id = 47; break;
        case 283: mount_id = 48; break;
        case 305: mount_id = 49; p->ignore_water = 1; p->lava_immune = 1;
            extra_jump_enable_flipper(p); break;
        case 318: mount_id = 50; break;
        case 342: mount_id = 52; break;
        default: break;
        }
        rc = tr_mount_set(sim, p, mount_id, 0);
        if (rc != TR_TICK_OK)
            return rc;
        p->buff_time[idx] = 10;
        return TR_TICK_OK;
    }
    case 321:
        /* Player.cs 8171-8180. */
        tr_player_crit_add(sim, p, 1, 10.0f); /* allCrit */
        tr_player_damage_add(sim, p, 6, 10.0f / 100.0f); /* minionDamage */
        return TR_TICK_OK;
    case 7:
        /* Magic Power Player.cs:8196. */
        tr_player_damage_add(sim, p, 5, 0.2f);
        return TR_TICK_OK;
    case 16:
        /* Archery Player.cs 8227-8231. */
        p->archery = 1;
        tr_player_ammo_damage_mul(sim, p, 0, 1.1f);
        return TR_TICK_OK;
    case 95: case 96: case 97:     /* Beetle Endurance Player.cs:8450-8476 */
    case 98: case 99: case 100:    /* Beetle Might Player.cs:8502-8531 */
    case 170: case 171: case 172: { /* Solar Shield Player.cs:8478-8500 */
        int32_t base = type <= 97 ? 95 : type <= 100 ? 98 : 170;
        int32_t lv = 1 + type - base;
        int32_t *cur = base == 170 ? &p->solar_shields : &p->beetle_orbs;
        int on = base == 95 ? p->beetle_defense : base == 98 ? p->beetle_offense : p->set_solar;
        int32_t m;

        if (base != 98)
            p->buff_time[idx] = 5;
        if (*cur > 0 && *cur != lv) {
            if (*cur > lv) {
                tr_player_del_buff(p, idx);
                (*j)--;
            } else {
                for (m = 0; m < TR_PLAYER_MAX_BUFFS; m++) {
                    if (p->buff_type[m] >= base && p->buff_type[m] <= base + lv - 1) {
                        tr_player_del_buff(p, m);
                        m--;
                    }
                }
            }
        }
        *cur = lv;
        if (base == 98) {
            tr_player_damage_add(sim, p, 2, 0.1f * (float)p->beetle_orbs);
            tr_player_attack_speed_add(sim, p, 2, 0.1f * (float)p->beetle_orbs);
        }
        if (!on) {
            *cur = 0;
            if (*j < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED orb buff DelBuff(-1) Player.cs:8470");
            tr_player_del_buff(p, *j);
            (*j)--;
        } else if (base != 170) {
            p->beetle_buff = 1;
        }
        return TR_TICK_OK;
    }
    case 173: case 174: case 175:  /* Life Nebula Player.cs:8558-8583 */
    case 176: case 177: case 178:  /* Mana Nebula Player.cs:8534-8556 */
    case 179: case 180: case 181: { /* Damage Nebula Player.cs:8585-8608 */
        int32_t base = type <= 175 ? 173 : type <= 178 ? 176 : 179;
        int32_t *lvl = base == 173 ? &p->nebula_level_life
                     : base == 176 ? &p->nebula_level_mana : &p->nebula_level_damage;
        int32_t num9 = 1 + type - base;
        int32_t m;
        if (*lvl > 0 && *lvl != num9) {
            if (*lvl > num9) {
                tr_player_del_buff(p, idx);
                (*j)--;
            } else {
                for (m = 0; m < TR_PLAYER_MAX_BUFFS; m++) {
                    /* The upper bound is base + 2 + num9 - 1, as in C#. */
                    if (p->buff_type[m] >= base && p->buff_type[m] <= base + 2 + num9 - 1) {
                        tr_player_del_buff(p, m);
                        m--;
                    }
                }
            }
        }
        *lvl = num9;
        if (*j < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED nebula buffTime[-1] Player.cs:8551");
        if (p->buff_time[*j] == 2 && *lvl > 1) {
            (*lvl)--;
            p->buff_type[*j]--;
            p->buff_time[*j] = 480;
        }
        if (base == 173)
            p->life_regen += 6 * *lvl;
        else if (base == 179)
            tr_player_damage_add(sim, p, 1, 0.15f * (float)*lvl);
        return TR_TICK_OK;
    }
    case 117:
        /* Wrath Player.cs:8407. */
        tr_player_damage_add(sim, p, 1, 0.1f);
        return TR_TICK_OK;
    case 148: {
        /* Feral Bite Player.cs 9277-9303. */
        p->rabid = 1;
        if (tr_rng_next_max(&sim->main_rand, 1200, 9279u) == 0) {
            static const int32_t k_buff[6] = { 22, 23, 31, 32, 33, 35 };
            static const float k_mul[6] = { 3.0f, 0.75f, 1.5f, 3.5f, 5.0f, 1.0f };
            int32_t num22 = tr_rng_next_max(&sim->main_rand, 6, 9280u);
            float num23 = (float)tr_rng_next_range(&sim->main_rand, 60, 100, 9281u) * 0.01f;
            int rc = tr_player_add_buff(sim, p, k_buff[num22],
                                        (int32_t)(60.0f * num23 * k_mul[num22]), 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        tr_player_damage_add(sim, p, 1, 0.2f);
        return TR_TICK_OK;
    }
    case 29:
        /* Clairvoyance Player.cs 9694-9698. */
        tr_player_crit_add(sim, p, 5, 2.0f);
        tr_player_damage_add(sim, p, 5, 0.05f);
        p->stat_mana_max2 += 20;
        p->mana_cost -= 0.02f;
        return TR_TICK_OK;
    case 28:
        /* Werewolf Player.cs 9700-9713. */
        if (!sim->world.day_time && p->wolf_acc && !p->merman) {
            p->life_regen++;
            p->were_wolf = 1;
            tr_player_crit_add(sim, p, 2, 2.0f);
            tr_player_damage_add(sim, p, 2, 0.051f);
            tr_player_attack_speed_add(sim, p, 2, 0.051f);
            tr_player_defense_add(sim, p, 3);
            p->move_speed += 0.05f;
        } else {
            tr_player_del_buff(p, idx);
            (*j)--;
        }
        return TR_TICK_OK;
    case 25:
        /* Tipsy Player.cs 9721-9726. */
        p->tipsy = 1;
        tr_player_defense_add(sim, p, -4);
        tr_player_crit_add(sim, p, 2, 2.0f);
        tr_player_damage_add(sim, p, 2, 0.1f);
        tr_player_attack_speed_add(sim, p, 2, 0.1f);
        return TR_TICK_OK;
    case 26:
    case 206:
    case 207: {
        /* Well Fed / Plenty Satisfied / Exquisitely Stuffed Player.cs
         * 9728-9789. minionKB is GetKnockback(Summon).Base. */
        int32_t lv = type == 26 ? 0 : (type == 206 ? 1 : 2);
        static const int32_t k_def[3] = { 2, 3, 4 };
        static const float k_crit[3] = { 2.0f, 3.0f, 4.0f };
        static const float k_dmg[3] = { 0.05f, 0.075f, 0.1f };
        static const float k_move[3] = { 0.2f, 0.3f, 0.4f };
        static const float k_pick[3] = { 0.05f, 0.1f, 0.15f };
        static const float k_kb[3] = { 0.5f, 0.75f, 1.0f };
        p->well_fed = 1;
        tr_player_defense_add(sim, p, k_def[lv]);
        tr_player_crit_add(sim, p, 1, k_crit[lv]);
        tr_player_damage_add(sim, p, 1, k_dmg[lv]);
        tr_player_attack_speed_add(sim, p, 2, k_dmg[lv]);
        p->move_speed += k_move[lv];
        p->pick_speed -= k_pick[lv];
        tr_player_knockback_base_add(sim, p, 6, k_kb[lv]);
        return TR_TICK_OK;
    }
    case 332:
        /* Peckish (dontStarve hunger stage 0) has no UpdateBuffs arm
         * (Player.cs 9728-9830 test 26, 206, 207, 333, 334 only);
         * UpdateHungerBuffs Player.cs:9891 handles it. */
        return TR_TICK_OK;
    case 333:
    case 334: {
        /* Hungry / Starving Player.cs 9791-9830. */
        int lv = type == 334;
        if (lv)
            p->starving = 1;
        else
            p->hungry = 1;
        tr_player_defense_add(sim, p, lv ? -4 : -2);
        tr_player_crit_add(sim, p, 1, lv ? -4.0f : -2.0f);
        tr_player_damage_add(sim, p, 1, lv ? -0.1f : -0.05f);
        tr_player_attack_speed_add(sim, p, 2, lv ? -0.1f : -0.05f);
        p->pick_speed += lv ? 0.15f : 0.05f;
        tr_player_knockback_base_add(sim, p, 6, lv ? -1.0f : -0.5f);
        return TR_TICK_OK;
    }
    case 94:
        /* Mana Sickness Player.cs:8446. */
        p->mana_sick = 1;
        p->mana_sick_reduction = sim->world.player_mana_sick_less_dmg
            * ((float)p->buff_time[idx] / (float)sim->world.player_mana_sick_time);
        return TR_TICK_OK;
    default:
        /* Debuff arms live in debuffs.c. */
        return tr_player_apply_debuff_buff(sim, p, j);
    }
}

static int update_hunger_buffs(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;

    /* Player.UpdateHungerBuffs Player.cs:9886. */
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] <= 0 || p->buff_time[i] <= 0)
            continue;
        if (p->buff_type[i] == 332 || p->buff_type[i] == 333) {
            /* Player.cs 9891-9915. The AddBuff of the next stage comes with
             * EmoteBubble.MakeLocalPlayerEmote, which stays fail-closed. */
            if (p->buff_time[i] <= 2 && p->who_am_i == sim->world.my_player)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED UpdateHungerBuffs stage change emote Player.cs:9897");
            if (!sim->world.dont_starve_world)
                p->buff_time[i] = 0;
        } else if (p->buff_type[i] == 334 && !sim->world.dont_starve_world) {
            p->buff_time[i] = 0;
        }
    }
    return TR_TICK_OK;
}

int tr_tick_player_update_buffs(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int32_t j;
    int row;
    int rc;

    /* Player.UpdateBuffs Player.cs:8117. Parameter i is unused; whoAmI is. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    if (p->soul_drain > 0 && p->who_am_i == sim->world.my_player) {
        /* Player.cs 8124-8125: Life Drain (Soul Drain item 3006). */
        rc = tr_player_add_buff(sim, p, 151, 2, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.dont_starve_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateStarvingState Player.cs:8127");
    }

    for (j = 0; j < TR_PLAYER_MAX_BUFFS; j++) {
        if (p->buff_type[j] <= 0 || p->buff_time[j] <= 0)
            continue;
        row = tr_buff_find(p->buff_type[j]);
        if (row < 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateBuffs TimeLeftDoesNotDecrease type %d Player.cs:8134",
                                    (int)p->buff_type[j]);
        }
        if (p->who_am_i == sim->world.my_player
            && !tr_buff_sets_time_left_does_not_decrease(row))
            p->buff_time[j]--;
        /* originalIndex = j; BuffLoader.Update is a no-op with no ModBuff.
         * DelBuff in a debuff arm may decrement j so the compacted slot is
         * visited on the next increment. Player.cs:9859. */
        rc = tr_player_apply_minion_pet_buff(sim, p, &j);
        if (rc == TR_PLAYER_BUFF_HANDLED)
            continue;
        if (rc != TR_TICK_OK)
            return rc;
        rc = apply_buff_type(sim, p, &j);
        if (rc != TR_TICK_OK)
            return rc;
    }

    rc = update_hunger_buffs(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->who_am_i == sim->world.my_player && p->luck_potion != p->old_luck_potion) {
        p->luck_needs_sync = 1;
        p->old_luck_potion = p->luck_potion;
    }
    return TR_TICK_OK;
}
