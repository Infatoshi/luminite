/* Player minion and pet bookkeeping for type-B player phases.
 * Oracle: Player.UpdateMinionTarget Player.cs:47487, UpdateProjectileCaches
 * Player.cs:9947, UpdateBuffs pet/minion arms Player.cs:8636-9276,
 * DelBuff Player.cs:3850. Dedicated-server netMode 0.
 */

#include "terraria/tables/proj_sets.h"
#include "terraria/player/player.h"

#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"

#include <math.h>
#include <stddef.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_PLAYER_OWNED_PROJ_COUNTS = 1022,
    TR_BUFF_PET_BUNNY = 40,
    TR_BUFF_BABY_SLIME = 64,
    TR_PROJ_BUNNY_PET = 111,
    TR_PROJ_BABY_SLIME = 266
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

static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_distance(float ax, float ay, float bx, float by)
{
    float dx = ax - bx;
    float dy = ay - by;
    return sqrtf(dx * dx + dy * dy);
}

/* Utils.FloatIntersect Utils.cs:577. */
static int float_intersect(float r1x, float r1y, float r1w, float r1h,
                           float r2x, float r2y, float r2w, float r2h)
{
    if (r1x > r2x + r2w || r1y > r2y + r2h || r1x + r1w < r2x || r1y + r1h < r2y)
        return 0;
    return 1;
}

/* Utils.Distance(Rectangle, Vector2) Utils.cs:869. Hitbox uses (int)position. */
static float rect_distance(int32_t left, int32_t top, int32_t width, int32_t height,
                           float px, float py)
{
    int32_t right = left + width;
    int32_t bottom = top + height;

    if (float_intersect((float)left, (float)top, (float)width, (float)height,
                        px, py, 0.0f, 0.0f))
        return 0.0f;
    if (px >= (float)left && px <= (float)right) {
        if (py < (float)top)
            return (float)top - py;
        return py - (float)bottom;
    }
    if (py >= (float)top && py <= (float)bottom) {
        if (px < (float)left)
            return (float)left - px;
        return px - (float)right;
    }
    if (px < (float)left) {
        if (py < (float)top)
            return vec2_distance(px, py, (float)left, (float)top);
        return vec2_distance(px, py, (float)left, (float)bottom);
    }
    if (py < (float)top)
        return vec2_distance(px, py, (float)right, (float)top);
    return vec2_distance(px, py, (float)right, (float)bottom);
}

/* NPC.CanBeChasedBy NPC.cs:73489. ignoreDontTakeDamage is false here. */
static int npc_can_be_chased(const tr_tick_npc_t *n)
{
    if (!n->active || !n->chaseable || n->life_max <= 5)
        return 0;
    if (n->dont_take_damage)
        return 0;
    if (n->friendly)
        return 0;
    if (n->immortal)
        return 0;
    return 1;
}

static int32_t owned_count(const tr_tick_player_t *p, int32_t type)
{
    if (type < 0 || type >= TR_PLAYER_OWNED_PROJ_COUNTS)
        return -1;
    return p->owned_projectile_counts[type];
}

int tr_tick_player_update_minion_target(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    float cx;
    float cy;
    float dist;
    int32_t idx;
    int rc;

    /* Player.UpdateMinionTarget Player.cs:47487. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;

    cx = entity_center_x(p->position.x, p->width);
    cy = entity_center_y(p->position.y, p->height);
    dist = vec2_distance(cx, cy, p->minion_rest_target_point.x,
                         p->minion_rest_target_point.y);
    if (dist > 1000.0f) {
        p->minion_rest_target_point.x = 0.0f;
        p->minion_rest_target_point.y = 0.0f;
    }

    idx = p->minion_attack_target_npc;
    if (idx != -1) {
        const tr_tick_npc_t *n;
        float hit_dist;
        int32_t hx;
        int32_t hy;

        if (idx < 0 || idx >= TR_TICK_SIM_NPC_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateMinionTarget NPC index %d Player.cs:47495",
                                    (int)idx);
        n = &sim->npcs[idx];
        hx = (int32_t)n->position.x;
        hy = (int32_t)n->position.y;
        hit_dist = rect_distance(hx, hy, n->width, n->height, cx, cy);
        if (!npc_can_be_chased(n) || hit_dist > 3000.0f)
            p->minion_attack_target_npc = -1;
    }

    if (p->stardust_guardian
        && (p->minion_rest_target_point.x != 0.0f
            || p->minion_rest_target_point.y != 0.0f)) {
        /* Player.cs:47498-47517. Three dust 135 at MinionRestTargetPoint,
         * evenly phased by miscCounter. The trailing
         * shader = GameShaders.Armor.GetSecondaryShader(cPet, this) is
         * presentation and has no dust schema field. */
        float num = (float)p->misc_counter / 150.0f;
        float num2 = 3.14159274f * 2.0f / 3.0f;
        int i;
        for (i = 0; i < 3; i++) {
            float theta = num * (3.14159274f * 2.0f) + num2 * (float)i;
            int32_t dslot = 6000;
            rc = tr_npc_dust_new(sim, p->minion_rest_target_point.x,
                                 p->minion_rest_target_point.y, 0, 0, 135, 0.0f,
                                 0.0f, 100, 0, 0, 0, 0, 1.5f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_set_bool(sim, dslot, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_set_vec2(sim, dslot, "velocity", 0.0f, 0.0f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_set_bool(sim, dslot, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_set_vec2(sim, dslot, "position",
                                      p->minion_rest_target_point.x + cosf(theta) * 4.0f,
                                      p->minion_rest_target_point.y + sinf(theta) * 4.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_tick_player_update_projectile_caches(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int32_t j;
    int32_t n;
    int32_t type;
    int rc;

    /* Player.UpdateProjectileCaches Player.cs:9947. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    n = sim->projectile_count;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (j = 0; j < 1000; j++) {
        const tr_tick_projectile_t *proj;
        if (j >= n)
            continue;
        proj = &sim->projectiles[j];
        if (!proj->active || proj->owner != slot)
            continue;
        type = proj->type;
        if (type < 0 || type >= TR_PLAYER_OWNED_PROJ_COUNTS)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateProjectileCaches type %d Player.cs:9953",
                                    (int)type);
        p->owned_projectile_counts[type]++;
        switch (type) {
        case 831:
            if (p->highest_storm_tiger_gem_original_damage < proj->original_damage)
                p->highest_storm_tiger_gem_original_damage = proj->original_damage;
            break;
        case 970:
            if (p->highest_abigail_counter_original_damage < proj->original_damage)
                p->highest_abigail_counter_original_damage = proj->original_damage;
            break;
        default:
            break;
        }
    }
    return TR_TICK_OK;
}

static int spawn_pet_if_needed(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t j,
                               uint8_t *flag, int32_t proj)
{
    /* Player.BuffHandle_SpawnPetIfNeededAndSetTime Player.cs 9586. */
    int32_t count;
    int32_t slot;
    p->buff_time[j] = 18000;
    *flag = 1;
    count = owned_count(p, proj);
    if (count < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateBuffs ownedProjectileCounts type %d",
                                (int)proj);
    if (count == 0 && p->who_am_i == sim->world.my_player)
        return tr_projectile_new(sim, entity_center_x(p->position.x, p->width),
                                 entity_center_y(p->position.y, p->height), 0.0f, 0.0f, proj, 0,
                                 0.0f, p->who_am_i, 0.0f, 0.0f, 0.0f, &slot);
    return TR_TICK_OK;
}

int tr_player_apply_minion_pet_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t *j)
{
    int32_t type;
    int32_t count;
    int32_t slot;
    int rc;

    if (!sim || !p || !j)
        return TR_TICK_ERR_ARG;
    if (*j < 0 || *j >= TR_PLAYER_MAX_BUFFS)
        return TR_TICK_ERR_ARG;
    type = p->buff_type[*j];
    if (type == 341) {
        /* Slime royals pet Player.cs 9203-9206: King Slime and Queen Slime. */
        rc = spawn_pet_if_needed(sim, p, *j, &p->pet_flag_king_slime_pet, 881);
        if (rc == TR_TICK_OK)
            rc = spawn_pet_if_needed(sim, p, *j, &p->pet_flag_queen_slime_pet, 934);
        return rc == TR_TICK_OK ? TR_PLAYER_BUFF_HANDLED : rc;
    }
    if (type == 216) {
        /* Bird Staff minion Player.cs 8794-8820. */
        int keep = 1;
        int32_t c = owned_count(p, 759);
        if (c < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateBuffs ownedProjectileCounts type 759");
        if (c > 0) {
            p->baby_bird = 1;
        } else if (p->who_am_i == sim->world.my_player) {
            if (p->num_minions < p->max_minions) {
                /* FindItem(4281) scans inventory[0..57] on netID
                 * (Player.cs:46276-46284); the found staff respawns the baby
                 * bird at base.Top with its shoot/damage/knockBack
                 * (Player.cs:8803-8810). */
                int32_t k;
                for (k = 0; k < 58; k++) {
                    if (p->inventory[k].net_id == 4281 && p->inventory[k].stack > 0)
                        break;
                }
                if (k < 58) {
                    const tr_tick_item_t *item = &p->inventory[k];
                    int32_t pslot = -1;
                    rc = tr_projectile_new(sim,
                                           p->position.x + (float)(p->width / 2),
                                           p->position.y, 0.0f, 0.0f, item->shoot,
                                           item->damage, item->knock_back,
                                           p->who_am_i, 0.0f, 0.0f, 0.0f, &pslot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    sim->projectiles[pslot].original_damage = item->damage;
                    p->baby_bird = 1;
                }
            }
            if (!p->baby_bird) {
                tr_player_del_buff(p, *j);
                (*j)--;
                keep = 0;
            }
        }
        if (keep)
            p->buff_time[*j] = 18000;
        return TR_PLAYER_BUFF_HANDLED;
    }
    if (type == TR_BUFF_PET_BUNNY) {
        /* Player.cs:9267. */
        p->buff_time[*j] = 18000;
        p->bunny = 1;
        count = owned_count(p, TR_PROJ_BUNNY_PET);
        if (count < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateBuffs ownedProjectileCounts type %d Player.cs:9271",
                                    TR_PROJ_BUNNY_PET);
        if (count == 0 && p->who_am_i == sim->world.my_player) {
            rc = tr_projectile_new(sim,
                                   entity_center_x(p->position.x, p->width),
                                   entity_center_y(p->position.y, p->height),
                                   0.0f, 0.0f, TR_PROJ_BUNNY_PET, 0, 0.0f,
                                   p->who_am_i, 0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_PLAYER_BUFF_HANDLED;
    }
    {
        /* Pet buffs: buffTime = 18000, the pet flag, and the pet projectile
         * when the player owns none; 341 (two pets) is not listed (Player.cs 9095-9520,
         * BuffHandle_SpawnPetIfNeeded Player.cs 9586). */
        uint8_t *flag = NULL;
        int32_t proj = -1;
        switch (type) {
        case 45: flag = &p->eater; proj = 175; break; /* Player.cs 9408-9416 */
        case 41: flag = &p->penguin; proj = 112; break;
        case 42: flag = &p->turtle; proj = 127; break;
        case 56: flag = &p->sapling; proj = 210; break;
        case 81: flag = &p->spider; proj = 313; break;
        case 82: flag = &p->squashling; proj = 314; break;
        case 84: flag = &p->black_cat; proj = 319; break;
        case 85: flag = &p->c_sapling; proj = 324; break;
        case 91: flag = &p->puppy; proj = 334; break;
        case 92: flag = &p->grinch; proj = 353; break;
        case 154: flag = &p->baby_face_monster; proj = 499; break;
        case 155: flag = &p->crimson_heart; proj = 500; break;
        case 191: flag = &p->companion_cube; proj = 653; break;
        case 354: flag = &p->pet_flag_dirtiest_block; proj = 1018; break;
        /* BuffHandle_SpawnPetIfNeededAndSetTime callers, Player.cs 9081-9229. */
        case 202: flag = &p->pet_flag_dd2_dragon; proj = 701; break;
        case 217: flag = &p->pet_flag_upbeat_star; proj = 764; break;
        case 219: flag = &p->pet_flag_baby_shark; proj = 774; break;
        case 258: flag = &p->pet_flag_lil_harpy; proj = 815; break;
        case 260: flag = &p->pet_flag_glittery_butterfly; proj = 817; break;
        case 262: flag = &p->pet_flag_baby_red_panda; proj = 825; break;
        case 267: flag = &p->pet_flag_baby_werewolf; proj = 859; break;
        case 268: flag = &p->pet_flag_shadow_mimic; proj = 860; break;
        case 274: flag = &p->pet_flag_volt_bunny; proj = 875; break;
        case 284: flag = &p->pet_flag_king_slime_pet; proj = 881; break;
        case 285: flag = &p->pet_flag_eye_of_cthulhu_pet; proj = 882; break;
        case 286: flag = &p->pet_flag_eater_of_worlds_pet; proj = 883; break;
        case 287: flag = &p->pet_flag_brain_of_cthulhu_pet; proj = 884; break;
        case 288: flag = &p->pet_flag_skeletron_pet; proj = 885; break;
        case 289: flag = &p->pet_flag_queen_bee_pet; proj = 886; break;
        case 290: flag = &p->pet_flag_destroyer_pet; proj = 887; break;
        case 291: flag = &p->pet_flag_twins_pet; proj = 888; break;
        case 292: flag = &p->pet_flag_skeletron_prime_pet; proj = 889; break;
        case 293: flag = &p->pet_flag_plantera_pet; proj = 890; break;
        case 294: flag = &p->pet_flag_golem_pet; proj = 891; break;
        case 295: flag = &p->pet_flag_duke_fishron_pet; proj = 892; break;
        case 296: flag = &p->pet_flag_lunatic_cultist_pet; proj = 893; break;
        case 297: flag = &p->pet_flag_moon_lord_pet; proj = 894; break;
        case 298: flag = &p->pet_flag_fairy_queen_pet; proj = 895; break;
        case 299: flag = &p->pet_flag_pumpking_pet; proj = 896; break;
        case 300: flag = &p->pet_flag_everscream_pet; proj = 897; break;
        case 301: flag = &p->pet_flag_ice_queen_pet; proj = 898; break;
        case 302: flag = &p->pet_flag_martian_pet; proj = 899; break;
        case 303: flag = &p->pet_flag_dd2_ogre_pet; proj = 900; break;
        case 304: flag = &p->pet_flag_dd2_betsy_pet; proj = 901; break;
        case 317: flag = &p->pet_flag_queen_slime_pet; proj = 934; break;
        case 327: flag = &p->pet_flag_bernie_pet; proj = 956; break;
        case 328: flag = &p->pet_flag_glommer_pet; proj = 957; break;
        case 329: flag = &p->pet_flag_deerclops_pet; proj = 958; break;
        case 330: flag = &p->pet_flag_pig_pet; proj = 959; break;
        case 345: flag = &p->pet_flag_junimo_pet; proj = 994; break;
        case 349: flag = &p->pet_flag_blue_chicken_pet; proj = 998; break;
        case 352: flag = &p->pet_flag_caveling; proj = 1004; break;
        case 200: flag = &p->pet_flag_dd2_gato; proj = 703; break;
        case 201: flag = &p->pet_flag_dd2_ghost; proj = 702; break;
        case 218: flag = &p->pet_flag_sugar_glider; proj = 765; break;
        case 259: flag = &p->pet_flag_fennec_fox; proj = 816; break;
        case 261: flag = &p->pet_flag_baby_imp; proj = 821; break;
        case 264: flag = &p->pet_flag_plantero; proj = 854; break;
        case 266: flag = &p->pet_flag_dynamite_kitten; proj = 858; break;
        case 331: flag = &p->pet_flag_chester_pet; proj = 960; break;
        case 351: flag = &p->pet_flag_spiffo; proj = 1003; break;
        /* Player.cs 9418 (50), 9428 (51), 9438 (52), 9518 (57), 9544 (127). */
        case 50: flag = &p->skeletron; proj = 197; break;
        case 51: flag = &p->hornet; proj = 198; break;
        case 52: flag = &p->tiki; proj = 199; break;
        case 57: flag = &p->wisp; proj = 211; break;
        case 127: flag = &p->zephyrfish; proj = 380; break;
        /* Player.cs 9448 (53), 9458 (54), 9468 (55), 9358 (61), 9378 (65),
         * 9388 (66), 9554 (136). */
        case 53: flag = &p->lizard; proj = 200; break;
        case 54: flag = &p->parrot; proj = 208; break;
        case 55: flag = &p->truffle; proj = 209; break;
        case 61: flag = &p->dino; proj = 236; break;
        case 65: flag = &p->eye_spring; proj = 268; break;
        case 66: flag = &p->snowman; proj = 269; break;
        case 136: flag = &p->mini_minotaur; proj = 398; break;
        /* Player.cs 9060 (19), 9231 (190), 9267 (40), 9322 (152,
         * ownedProjectileCounts == 0); 45 is above. */
        case 19: flag = &p->light_orb; proj = 18; break;
        case 190: flag = &p->suspiciouslooking_tentacle; proj = 650; break;
        case 40: flag = &p->bunny; proj = 111; break;
        case 152: flag = &p->magic_lantern; proj = 492; break;
        /* Fairies Player.cs 9241-9264: the Fairy set (head 45, body 26,
         * legs 25) always summons the blue fairy 72. */
        case 27: flag = &p->blue_fairy; proj = 72; break;
        case 101: flag = &p->red_fairy; proj = 86; break;
        case 102: flag = &p->green_fairy; proj = 87; break;
        default: break;
        }
        if ((type == 27 || type == 101 || type == 102) && p->head == 45 && p->body == 26
            && p->legs == 25)
            proj = 72;
        if (flag) {
            p->buff_time[*j] = 18000;
            *flag = 1;
            count = owned_count(p, proj);
            if (count < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED UpdateBuffs ownedProjectileCounts type %d",
                                        (int)proj);
            if (count == 0 && p->who_am_i == sim->world.my_player) {
                rc = tr_projectile_new(sim, entity_center_x(p->position.x, p->width),
                                       entity_center_y(p->position.y, p->height), 0.0f, 0.0f,
                                       proj, 0, 0.0f, p->who_am_i, 0.0f, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_PLAYER_BUFF_HANDLED;
        }
    }
    {
        /* Minion buffs of the form: flag when the player owns one of the
         * projectiles, else DelBuff; buffTime = 18000 (Player.cs 8650-8910;
         * 64 Baby Slime is handled below). */
        uint8_t *flag = NULL;
        int32_t projs[3] = { -1, -1, -1 };
        switch (type) {
        case 83: flag = &p->raven; projs[0] = 317; break;
        case 125: flag = &p->hornet_minion; projs[0] = 373; break;
        case 126: flag = &p->imp_minion; projs[0] = 375; break;
        case 133: flag = &p->spider_minion; projs[0] = 390; projs[1] = 391; projs[2] = 392; break;
        case 134: flag = &p->twins_minion; projs[0] = 387; projs[1] = 388; break;
        case 135: flag = &p->pirate_minion; projs[0] = 393; projs[1] = 394; projs[2] = 395; break;
        case 214: flag = &p->vampire_frog; projs[0] = 758; break;
        case 139: flag = &p->sharknado_minion; projs[0] = 407; break;
        case 140: flag = &p->ufo_minion; projs[0] = 423; break;
        case 182: flag = &p->stardust_minion; projs[0] = 613; break;
        case 213: flag = &p->bats_of_light; projs[0] = 755; break;
        case 325: flag = &p->flinx_minion; projs[0] = 951; break;
        case 271: flag = &p->smolstar; projs[0] = 864; break;
        case 322: flag = &p->empress_blade; projs[0] = 946; break;
        case 187: flag = &p->stardust_guardian; projs[0] = 623; break;
        case 188: flag = &p->stardust_dragon; projs[0] = 625; break;
        case 161: flag = &p->deadly_sphere_minion; projs[0] = 533; break;
        default: break;
        }
        if (flag) {
            int32_t k;
            for (k = 0; k < 3 && projs[k] >= 0; k++) {
                count = owned_count(p, projs[k]);
                if (count < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED UpdateBuffs ownedProjectileCounts type %d",
                                            (int)projs[k]);
                if (count > 0)
                    *flag = 1;
            }
            if (!*flag) {
                tr_player_del_buff(p, *j);
                (*j)--;
            } else {
                p->buff_time[*j] = 18000;
            }
            return TR_PLAYER_BUFF_HANDLED;
        }
    }
    if (type == 335 || type == 263) {
        /* Abigail (335) and Desert Tiger (263). Player.cs 8832-8861;
         * UpdateAbigailStatus / UpdateStormTigerStatus run for myPlayer. */
        int is_abigail = type == 335;
        int32_t src = is_abigail ? 970 : 831;
        uint8_t *flag = is_abigail ? &p->abigail_minion : &p->storm_tiger;
        int32_t k;

        if (owned_count(p, src) > 0)
            *flag = 1;
        if (!*flag) {
            tr_player_del_buff(p, *j);
            (*j)--;
        } else {
            p->buff_time[*j] = 18000;
        }
        if (p->who_am_i != sim->world.my_player)
            return TR_PLAYER_BUFF_HANDLED;
        if (is_abigail) {
            /* UpdateAbigailStatus Player.cs 10016-10029: Abigail 963 at Center. */
            if (owned_count(p, 970) < 1) {
                for (k = 0; k < sim->projectile_count && k < 1000; k++) {
                    tr_tick_projectile_t *q = &sim->projectiles[k];
                    if (q->active && q->owner == p->who_am_i && q->type == 963) {
                        rc = tr_projectile_kill(sim, q);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            } else if (owned_count(p, 963) < 1) {
                rc = tr_projectile_new(sim, entity_center_x(p->position.x, p->width),
                                       entity_center_y(p->position.y, p->height), 0.0f, 0.0f,
                                       963, 0, 0.0f, p->who_am_i, 0.0f, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            /* UpdateStormTigerStatus Player.cs 10031-10072 and
             * GetDesiredStormTigerMinionRank 10074-10088. */
            int32_t n = owned_count(p, 831);
            int32_t rank = 0;
            int32_t want;
            int kill_others = 0;

            if (n > 0)
                rank = 1;
            if (n > 3)
                rank = 2;
            if (n > 6)
                rank = 3;
            want = rank == 1 ? 833 : (rank == 2 ? 834 : (rank == 3 ? 835 : -1));
            if (want == -1)
                kill_others = 1;
            for (k = 833; k <= 835; k++) {
                if (k != want && owned_count(p, k) >= 1) {
                    kill_others = 1;
                    break;
                }
            }
            if (kill_others) {
                for (k = 0; k < sim->projectile_count && k < 1000; k++) {
                    tr_tick_projectile_t *q = &sim->projectiles[k];
                    if (q->active && q->owner == p->who_am_i && q->type != want
                        && tr_proj_sets_storm_tiger(q->type)) {
                        rc = tr_projectile_kill(sim, q);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            } else if (owned_count(p, want) < 1) {
                rc = tr_projectile_new(sim, entity_center_x(p->position.x, p->width),
                                       entity_center_y(p->position.y, p->height), 0.0f, 0.0f,
                                       want, 0, 0.0f, p->who_am_i, 0.0f, 1.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                sim->projectiles[slot].local_ai[0] = 60.0f;
            }
        }
        return TR_PLAYER_BUFF_HANDLED;
    }
    if (type == 49) {
        /* Pygmy buff. Player.cs:8636-8648. */
        int32_t num18;

        for (num18 = 191; num18 <= 194; num18++) {
            count = owned_count(p, num18);
            if (count < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED UpdateBuffs ownedProjectileCounts type %d Player.cs:8638",
                                        (int)num18);
            if (count > 0)
                p->pygmy = 1;
        }
        if (!p->pygmy) {
            tr_player_del_buff(p, *j);
            (*j)--;
        } else {
            p->buff_time[*j] = 18000;
        }
        return TR_PLAYER_BUFF_HANDLED;
    }
    if (type == 60) {
        /* Crystal Leaf Player.cs:9528-9543: one leaf 226 per owner; extra
         * leaves are killed. */
        int first = 1;
        int32_t k;
        p->buff_time[*j] = 18000;
        p->crystal_leaf = 1;
        for (k = 0; k < sim->projectile_count && k < 1000; k++) {
            tr_tick_projectile_t *q = &sim->projectiles[k];
            if (q->active && q->owner == p->who_am_i && q->type == 226) {
                if (!first) {
                    rc = tr_projectile_kill(sim, q);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                first = 0;
            }
        }
        if (first && p->who_am_i == sim->world.my_player) {
            rc = tr_projectile_new(sim, entity_center_x(p->position.x, p->width),
                                   entity_center_y(p->position.y, p->height), 0.0f, 0.0f, 226,
                                   0, 0.0f, p->who_am_i, 0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_PLAYER_BUFF_HANDLED;
    }
    if (type == TR_BUFF_BABY_SLIME) {
        /* Player.cs:8662. */
        count = owned_count(p, TR_PROJ_BABY_SLIME);
        if (count < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateBuffs ownedProjectileCounts type %d Player.cs:8663",
                                    TR_PROJ_BABY_SLIME);
        if (count > 0)
            p->slime = 1;
        if (!p->slime) {
            tr_player_del_buff(p, *j);
            (*j)--;
        } else {
            p->buff_time[*j] = 18000;
        }
        return TR_PLAYER_BUFF_HANDLED;
    }
    return 0;
}

static int turret_should_persist(const tr_tick_sim_t *sim, int32_t type)
{
    /* Projectile.TurretShouldPersist Projectile.cs 510-528. */
    switch (type) {
    case 663: case 665: case 667: case 677: case 678: case 679:
    case 688: case 689: case 690: case 691: case 692: case 693:
        return sim->world.dd2_event_ongoing ? 1 : 0;
    default:
        return 0;
    }
}

int tr_player_update_max_turrets(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.UpdateMaxTurrets Player.cs 43430-43451. WipableTurret
     * (Projectile.cs 443-449) does not test active: killed sentries still
     * count until list.Remove drops them. */
    int32_t list[1000];
    int32_t cnt = 0;
    int32_t i;
    int32_t num = 0;
    int rc;

    if (sim->world.my_player != p->who_am_i)
        return TR_TICK_OK;
    for (i = 0; i < 1000 && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *q = &sim->projectiles[i];
        if (q->owner == sim->world.my_player && q->sentry
            && !turret_should_persist(sim, q->type))
            list[cnt++] = i;
    }
    while (cnt > p->max_turrets && ++num < 1000) {
        int32_t best = 0;
        int32_t j;
        for (j = 1; j < cnt; j++) {
            if (sim->projectiles[list[j]].time_left < sim->projectiles[list[best]].time_left)
                best = j;
        }
        rc = tr_projectile_kill(sim, &sim->projectiles[list[best]]);
        if (rc != TR_TICK_OK)
            return rc;
        for (j = best; j + 1 < cnt; j++)
            list[j] = list[j + 1];
        cnt--;
    }
    return TR_TICK_OK;
}
