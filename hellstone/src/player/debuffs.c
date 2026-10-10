/* Player.UpdateBuffs debuff arms, Player.DelBuff, Player.AddBuff.
 * Oracle: Player.cs. Dedicated-server netMode 0. Owned by this lane.
 */

#include "terraria/player/player.h"
#include "terraria/light.h"

#include "terraria/tables/buff.h"
#include "terraria/numeric.h"
#include "terraria/world.h"

#include <string.h>

enum {
    TR_PLAYER_BUFF_CAP = 44
};

static int identity_game_mode(const tr_tick_sim_t *sim)
{
    const tr_ck_json_t *id;
    int32_t i;

    /* identity.game_mode is the live Main.GameMode the oracle captured.
     * GameModeData is an empty schema layout, so restore leaves
     * GameModeInfo unbound; the identity integer is the stand-in. */
    if (!sim || !sim->ck || !sim->ck->identity.json)
        return 0;
    id = sim->ck->identity.json;
    if (id->kind != TR_CK_JSON_OBJECT)
        return 0;
    for (i = 0; i < id->count; i++) {
        if (!id->keys[i] || strcmp(id->keys[i], "game_mode") != 0)
            continue;
        if (id->items[i].kind == TR_CK_JSON_I64)
            return (int)id->items[i].i64;
        return 0;
    }
    return 0;
}

void tr_player_del_buff(tr_tick_player_t *p, int32_t b)
{
    int32_t i;
    int32_t num;

    /* Player.DelBuff Player.cs:3850. */
    if (!p || b < 0 || b >= TR_PLAYER_BUFF_CAP)
        return;
    p->buff_time[b] = 0;
    p->buff_type[b] = 0;
    num = 0;
    for (i = 0; i < TR_PLAYER_BUFF_CAP - 1; i++) {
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

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    if (identity_game_mode(sim) >= 1)
        return 1;
    return 0;
}

static int buff_row_or_fail(tr_tick_sim_t *sim, int32_t type, const char *site)
{
    int row;

    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED %s unknown buffType %d",
                                site, (int)type);
    return row;
}

static int main_debuff_type(tr_tick_sim_t *sim, int32_t type)
{
    int row;

    if (type <= 0)
        return 0;
    row = buff_row_or_fail(sim, type, "Main.debuff");
    if (row < 0)
        return -1;
    return tr_buff_main_debuff(row) ? 1 : 0;
}

static int add_buff_remove_old_melee(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                     int32_t type)
{
    int row;
    int32_t i;

    /* Player.AddBuff_RemoveOldMeleeBuffsOfMatchingType Player.cs:3770. */
    row = buff_row_or_fail(sim, type, "AddBuff meleeBuff");
    if (row < 0)
        return row;
    if (!tr_buff_main_melee_buff(row))
        return TR_TICK_OK;
    for (i = 0; i < TR_PLAYER_BUFF_CAP; i++) {
        int existing;

        if (p->buff_type[i] == type)
            continue;
        if (p->buff_type[i] <= 0)
            continue;
        existing = tr_buff_find(p->buff_type[i]);
        if (existing < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AddBuff meleeBuff scan type %d Player.cs:3776",
                                    (int)p->buff_type[i]);
        if (tr_buff_main_melee_buff(existing)) {
            tr_player_del_buff(p, i);
            i--;
        }
    }
    return TR_TICK_OK;
}

static int add_buff_remove_old_pets(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                    int32_t type)
{
    int row;
    int32_t i;

    /* Player.AddBuff_RemoveOldPetBuffsOfMatchingType Player.cs:3783. */
    row = buff_row_or_fail(sim, type, "AddBuff pet");
    if (row < 0)
        return row;
    if (tr_buff_main_light_pet(row)) {
        for (i = 0; i < TR_PLAYER_BUFF_CAP; i++) {
            int existing;

            if (p->buff_type[i] <= 0)
                continue;
            existing = tr_buff_find(p->buff_type[i]);
            if (existing < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED AddBuff lightPet scan type %d Player.cs:3787",
                                        (int)p->buff_type[i]);
            if (tr_buff_main_light_pet(existing))
                tr_player_del_buff(p, i);
        }
    }
    if (!tr_buff_main_vanity_pet(row))
        return TR_TICK_OK;
    for (i = 0; i < TR_PLAYER_BUFF_CAP; i++) {
        int existing;

        if (p->buff_type[i] <= 0)
            continue;
        existing = tr_buff_find(p->buff_type[i]);
        if (existing < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AddBuff vanityPet scan type %d Player.cs:3796",
                                    (int)p->buff_type[i]);
        if (tr_buff_main_vanity_pet(existing))
            tr_player_del_buff(p, i);
    }
    return TR_TICK_OK;
}

static int add_buff_try_existing(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 int32_t type, int32_t time, int *updated)
{
    int32_t i;

    /* Player.AddBuff_TryUpdatingExistingBuffTime Player.cs:3801.
     * BuffLoader.ReApply is a no-op with no ModBuff. */
    *updated = 0;
    for (i = 0; i < TR_PLAYER_BUFF_CAP; i++) {
        if (p->buff_type[i] != type)
            continue;
        if (type == 94) {
            p->buff_time[i] += time;
            if (p->buff_time[i] > sim->world.player_mana_sick_time_max)
                p->buff_time[i] = sim->world.player_mana_sick_time_max;
        } else if (p->buff_time[i] < time) {
            p->buff_time[i] = time;
        }
        *updated = 1;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int add_buff_determine_time(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   int32_t type, int32_t time1, int32_t *out)
{
    int row;

    /* Player.AddBuff_DetermineBuffTimeToAdd Player.cs:3825. */
    *out = time1;
    row = buff_row_or_fail(sim, type, "AddBuff LongerExpertDebuff");
    if (row < 0)
        return row;
    if (expert_mode(sim) && p->who_am_i == sim->world.my_player
        && tr_buff_sets_longer_expert_debuff(row)) {
        int gm;
        float mul;

        gm = identity_game_mode(sim);
        if (gm == 3)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AddBuff LongerExpertDebuff journey Player.cs:3833");
        if (gm == 2)
            mul = 2.5f;
        else if (gm == 1)
            mul = 2.0f;
        else
            mul = 1.0f;
        *out = (int32_t)(mul * (float)time1);
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int add_buff_actually_try(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 int32_t type, int32_t time)
{
    int32_t num;
    int32_t num2;
    int32_t i;
    int32_t j;
    int is_debuff;

    /* Player.AddBuff_ActuallyTryToAddTheBuff Player.cs:3739. */
    num = -1;
    while (num == -1) {
        num2 = -1;
        for (i = 0; i < TR_PLAYER_BUFF_CAP; i++) {
            is_debuff = main_debuff_type(sim, p->buff_type[i]);
            if (is_debuff < 0)
                return is_debuff;
            if (!is_debuff) {
                num2 = i;
                break;
            }
        }
        if (num2 == -1)
            return TR_TICK_OK;
        for (j = num2; j < TR_PLAYER_BUFF_CAP; j++) {
            if (p->buff_type[j] == 0) {
                num = j;
                break;
            }
        }
        if (num == -1)
            tr_player_del_buff(p, num2);
    }
    p->buff_type[num] = type;
    p->buff_time[num] = time;
    return TR_TICK_OK;
}

int tr_player_add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                       int32_t time_to_add, int quiet)
{
    int row;
    int32_t i;
    int32_t num;
    int updated;
    int rc;
    int flag;

    /* Player.AddBuff Player.cs:3711. */
    if (!sim || !p)
        return TR_TICK_ERR_ARG;
    if (type < 0 || type >= (int32_t)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff buffImmune type %d Player.cs:3713",
                                (int)type);
    if (p->buff_immune[type])
        return TR_TICK_OK;

    flag = (!quiet && sim->world.net_mode == 1
            && p->who_am_i != sim->world.my_player);
    if (flag) {
        row = buff_row_or_fail(sim, type, "AddBuff pvpBuff");
        if (row < 0)
            return row;
        if (!tr_buff_main_pvp_buff(row))
            flag = 0;
        else
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AddBuff pvp netMode 1 Player.cs:3716");
    }

    row = buff_row_or_fail(sim, type, "AddBuff IsFedState");
    if (row < 0)
        return row;
    if (!flag && tr_buff_sets_is_fed_state(row)) {
        for (i = 0; i < TR_PLAYER_BUFF_CAP; i++) {
            int existing;

            if (p->buff_type[i] <= 0)
                continue;
            existing = tr_buff_find(p->buff_type[i]);
            if (existing < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED AddBuff IsFedState scan type %d Player.cs:3719",
                                        (int)p->buff_type[i]);
            if (tr_buff_sets_is_fed_state(existing))
                tr_player_del_buff(p, i);
        }
    }

    rc = add_buff_determine_time(sim, p, type, time_to_add, &num);
    if (rc != TR_TICK_OK)
        return rc;
    rc = add_buff_try_existing(sim, p, type, num, &updated);
    if (rc != TR_TICK_OK)
        return rc;
    if (updated)
        return TR_TICK_OK;

    if (!quiet && sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff NetMessage.SendData Player.cs:3728");

    rc = add_buff_remove_old_pets(sim, p, type);
    if (rc != TR_TICK_OK)
        return rc;
    rc = add_buff_remove_old_melee(sim, p, type);
    if (rc != TR_TICK_OK)
        return rc;
    return add_buff_actually_try(sim, p, type, num);
}

int tr_player_apply_debuff_buff(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                int32_t *j)
{
    int32_t type;
    int32_t idx;

    /* Player.UpdateBuffs per-slot else-if chain. Player.cs:8140. */
    if (!sim || !p || !j)
        return TR_TICK_ERR_ARG;
    idx = *j;
    if (idx < 0 || idx >= TR_PLAYER_BUFF_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "UpdateBuffs buff index %d", (int)idx);
    type = p->buff_type[idx];

    switch (type) {
    case 20:
        /* Poisoned Player.cs:9567. */
        p->poisoned = 1;
        return TR_TICK_OK;
    case 21:
        /* Potion Sickness Player.cs:9570. */
        p->potion_delay = p->buff_time[idx];
        return TR_TICK_OK;
    case 22:
        /* Darkness Player.cs:9573. */
        p->blind = 1;
        return TR_TICK_OK;
    case 23:
        /* Cursed Player.cs:9579. */
        p->no_items = 1;
        p->cursed = 1;
        return TR_TICK_OK;
    case 24:
        /* On Fire! Player.cs:9583. */
        p->on_fire = 1;
        return TR_TICK_OK;
    case 30:
        /* Bleeding Player.cs:8239. */
        p->bleed = 1;
        return TR_TICK_OK;
    case 31:
        /* Confused Player.cs:8242. */
        p->confused = 1;
        return TR_TICK_OK;
    case 32:
        /* Slow Player.cs:8245. */
        p->slow = 1;
        return TR_TICK_OK;
    case 33:
        /* Weak Player.cs:9715-9718. */
        tr_player_damage_add(sim, p, 2, -0.051f); /* meleeDamage -= 0.051f */
        tr_player_defense_add(sim, p, -4);
        tr_player_attack_speed_add(sim, p, 2, -0.051f); /* meleeSpeed */
        p->move_speed -= 0.1f;
        return TR_TICK_OK;
    case 35:
        /* Silenced Player.cs:8248. */
        p->silence = 1;
        return TR_TICK_OK;
    case 36:
        /* Broken Armor Player.cs:8267. */
        p->broken_armor = 1;
        return TR_TICK_OK;
    case 37:
        /* Horrified Player.cs:9041. */
        if (sim->world.wof_npc_index >= 0) {
            int32_t wof;

            wof = sim->world.wof_npc_index;
            if (wof >= TR_TICK_SIM_NPC_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED UpdateBuffs wofNPCIndex %d Player.cs:9042",
                                        (int)wof);
            if (sim->npcs[wof].type == 113) {
                p->gross = 1;
                p->buff_time[idx] = 10;
                return TR_TICK_OK;
            }
        }
        tr_player_del_buff(p, idx);
        (*j)--;
        return TR_TICK_OK;
    case 39:
        /* Cursed Inferno Player.cs:9601. */
        p->on_fire2 = 1;
        return TR_TICK_OK;
    case 44:
        /* Frostburn Player.cs:9607. */
        p->on_frost_burn = 1;
        return TR_TICK_OK;
    case 46:
        /* Chilled Player.cs:8254. */
        p->chilled = 1;
        return TR_TICK_OK;
    case 47:
        /* Frozen Player.cs:8257. */
        p->frozen = 1;
        return TR_TICK_OK;
    case 67:
        /* Burning Player.cs:9595. */
        p->burned = 1;
        return TR_TICK_OK;
    case 68:
        /* Suffocation Player.cs:9598. */
        p->suffocating = 1;
        return TR_TICK_OK;
    case 69:
        /* Ichor Player.cs:8263. */
        p->ichor = 1;
        tr_player_defense_add(sim, p, -15);
        return TR_TICK_OK;
    case 70:
        /* Venom Player.cs:9564. */
        p->venom = 1;
        return TR_TICK_OK;
    case 156:
        /* Stoned Player.cs:8260. */
        p->stoned = 1;
        return TR_TICK_OK;
    case 160:
        /* Dazed Player.cs:8251. */
        p->dazed = 1;
        return TR_TICK_OK;
    case 323:
        /* Hellfire Player.cs:9604. */
        p->on_fire3 = 1;
        return TR_TICK_OK;
    case 5:
        /* Ironskin Player.cs:8190. */
        tr_player_defense_add(sim, p, 8);
        return TR_TICK_OK;
    case 62:
        /* Ice Barrier (Frozen Turtle Shell) Player.cs:8618-8634. */
        if ((double)p->stat_life <= (double)p->stat_life_max2 * 0.5) {
            int rc62 = tr_light_add(sim, (int32_t)((p->position.x + (float)(p->width / 2)) / 16.0f),
                                    (int32_t)((p->position.y + (float)(p->height / 2)) / 16.0f),
                                    0.1f, 0.2f, 0.45f);
            if (rc62 != TR_TICK_OK)
                return rc62;
            p->ice_barrier = 1;
            p->endurance += 0.25f;
            p->ice_barrier_frame_counter++;
            if (p->ice_barrier_frame_counter > 2) {
                p->ice_barrier_frame_counter = 0;
                p->ice_barrier_frame++;
                if (p->ice_barrier_frame >= 12)
                    p->ice_barrier_frame = 0;
            }
        } else {
            tr_player_del_buff(p, idx);
            (*j)--;
        }
        return TR_TICK_OK;
    case 48:
        /* Honey Player.cs:8270. */
        p->honey = 1;
        return TR_TICK_OK;
    case 145:
        /* Moon Leech Player.cs:9673-9675 (critters lane). */
        p->moon_leech = 1;
        return TR_TICK_OK;
    case 163:
        /* Obstructed Player.cs:9648-9651 (critters lane). */
        p->headcovered = 1;
        p->bleed = 1;
        return TR_TICK_OK;
    case 308:
    case 311:
    case 314:
        /* Whip speed buffs Player.cs:8291-8299: summonerWeaponSpeedBonus. */
        tr_player_attack_speed_add(sim, p, 7, type == 311 ? 0.35f : (type == 308 ? 0.25f : 0.12f));
        return TR_TICK_OK;
    case 194:
        /* Wind Pushed Player.cs:9655. */
        p->wind_pushed = 1;
        return TR_TICK_OK;
    case 146:
        /* Happy! (sunflower) Player.cs:9055. */
        p->move_speed += 0.1f;
        p->move_speed *= 1.1f;
        p->sunflower = 1;
        return TR_TICK_OK;
    case 72: case 153: case 169: case 183: case 186: case 189: case 203: case 204:
    case 307: case 309: case 310: case 313: case 315: case 316: case 319: case 326:
    case 337: case 340: case 344:
        /* NPC debuffs (Midas, Shadowflame, the whip tags, ...): no
         * UpdateBuffs arm and no player-side reader (NPC.cs 75034-75097). */
        return TR_TICK_OK;
    case 86: case 87: case 89: case 147: case 157: case 350: case 199: case 151: case 34:
        /* Water/Peace/Shadow Candle, Cozy Fire, Heart Lamp, Monster Banner,
         * Creative Shock (199, the DD2 arena build block), Life Drain (151, from
         * soulDrain), Merfolk (34, set from accMerman): no UpdateBuffs arm (Player.cs:8140-9620); their effects read
         * SceneMetrics directly (regen, spawn zones, banner modifiers). */
        return TR_TICK_OK;
    case 38:
        /* The Tongue Player.cs:9051-9054 (critters lane, Wall of Flesh). */
        p->buff_time[idx] = 10;
        p->tongued = 1;
        return TR_TICK_OK;
    case 158:
        /* Star in a Bottle Player.cs:8150. */
        p->mana_regen_delay_bonus += 0.5f;
        p->mana_regen_bonus += 10;
        return TR_TICK_OK;
    case 215:
        /* Bast Defense Player.cs:8288. */
        tr_player_defense_add(sim, p, 5);
        return TR_TICK_OK;
    case 144:
        /* Electrified Player.cs 8442-8445. */
        p->electrified = 1;
        return tr_light_add(sim, (int32_t)(p->position.x + (float)(p->width / 2)) / 16,
                            (int32_t)(p->position.y + (float)(p->height / 2)) / 16, 0.3f, 0.8f, 1.1f);
    case 306:
        /* Titanium Barrier Player.cs 8282-8284. */
        p->has_titanium_storm_buff = 1;
        return TR_TICK_OK;
    case 14:
        /* Thorns Player.cs 8220-8223. */
        if (p->thorns < 1.0f)
            p->thorns = 1.0f;
        return TR_TICK_OK;
    case 93:
        /* Ammo Box Player.cs 8276-8278. */
        p->ammo_box = 1;
        return TR_TICK_OK;
    case 150:
        /* Bewitched Player.cs 8339-8341. */
        p->max_minions++;
        return TR_TICK_OK;
    case 348:
        /* Strategist Player.cs 8342-8344. */
        p->max_turrets++;
        return TR_TICK_OK;
    case 192:
        /* Sugar Rush Player.cs 8167-8170. */
        p->pick_speed -= 0.2f;
        p->move_speed += 0.2f;
        return TR_TICK_OK;
    case 324:
        /* Frostbite Player.cs:9610. */
        p->on_frost_burn2 = 1;
        return TR_TICK_OK;
    case 353: {
        /* Shimmering Player.cs:9613-9646. */
        int32_t x;
        int32_t y;
        int flag32 = 0;
        const tr_world_t *w = sim->ck ? &sim->ck->world : NULL;
        p->shimmering = 1;
        p->frozen = 1;
        p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);
        if (sim->world.my_player != p->who_am_i)
            return TR_TICK_OK;
        if (p->position.y / 16.0f > (float)(sim->world.max_tiles_y - 200)) {
            tr_player_del_buff(p, idx);
            (*j)--;
            return TR_TICK_OK;
        }
        if (p->shimmer_wet) {
            p->buff_time[idx] = 60;
            return TR_TICK_OK;
        }
        if (!w || !w->state)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Shimmering tiles Player.cs:9633");
        for (x = tr_f32_to_i32(p->position.x / 16.0f);
             (float)x <= (p->position.x + (float)p->width) / 16.0f; x++) {
            for (y = tr_f32_to_i32(p->position.y / 16.0f);
                 (float)y <= (p->position.y + (float)p->height) / 16.0f; y++) {
                /* WorldGen.SolidTile3 WorldGen.cs:52112 (InWorld fluff 1). */
                size_t id;
                if (x < 1 || y < 1 || x >= sim->world.max_tiles_x - 1
                    || y >= sim->world.max_tiles_y - 1 || x >= w->width || y >= w->height)
                    continue;
                id = tr_tile_id(w, x, y);
                if ((w->state[id].bits & TR_STATE_ACTIVE)
                    && !(w->state[id].bits & TR_STATE_ACTUATED)
                    && w->tile_type[id] < 699 && sim->world.tile_solid[w->tile_type[id]]
                    && !sim->world.tile_solid_top[w->tile_type[id]])
                    flag32 = 1;
            }
        }
        if (flag32) {
            p->buff_time[idx] = 6;
        } else {
            tr_player_del_buff(p, idx);
            (*j)--;
        }
        return TR_TICK_OK;
    }
    case 164:
        /* Distorted Player.cs:9652-9654. */
        p->vortex_debuff = 1;
        return TR_TICK_OK;
    case 195:
        /* Withered Armor Player.cs:9658-9660. */
        p->withered_armor = 1;
        return TR_TICK_OK;
    case 196:
        /* Withered Weapon Player.cs:9664-9666. */
        p->withered_weapon = 1;
        return TR_TICK_OK;
    case 59:
        /* Shadow Dodge Player.cs:8273-8275. */
        p->shadow_dodge = 1;
        return TR_TICK_OK;
    case 120:
        /* Stinky Player.cs:8419-8421. */
        p->stinky = 1;
        return TR_TICK_OK;
    case 108:
        /* Titan Player.cs:8329-8331. */
        p->kb_buff = 1;
        return TR_TICK_OK;
    case 10:
        /* Invisibility Player.cs:8208-8210. */
        p->invis = 1;
        return TR_TICK_OK;
    case 63:
        /* Panic! Player.cs:8303-8305. */
        p->move_speed += 1.0f;
        return TR_TICK_OK;
    case 80:
        /* Blackout Player.cs:9576. */
        p->blackout = 1;
        return TR_TICK_OK;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateBuffs buffType %d Player.cs:8140",
                                (int)type);
    }
}
