/* arena_world_npcdefs_gen.h: generator (C source) for arena_world_npcdefs.h.
 *
 * Not included by the arena. It prints NPC SetDefaults rows for the net
 * ids the arena spawns, read through the same tr_npc_defaults_* accessors
 * hellstone's apply_set_defaults (src/npc/npc_new.c) uses, in the same
 * field order and with the same conversions, plus the per-type tables
 * apply_live_scale reads. Rebuild on a host with built tick objects:
 *
 *   cp arena_world_npcdefs_gen.h /tmp/g.c && cc -std=c11 -DTG_NPCDEFS_GEN \
 *     -I../../hellstone/include /tmp/g.c <tick objects> -lm -o /tmp/g \
 *     && /tmp/g > arena_world_npcdefs.h
 *
 * Values print as hex literals so floats are bit-exact. Each assignment goes
 * through a setter that compiles to nothing when the slim tg_npc_t lacks
 * the member (C++ SFINAE), so the table does not depend on which NPC fields
 * slim_fields.py keeps. Fields SetDefaults leaves 0 are set by the memset.
 */
#ifdef TG_NPCDEFS_GEN
#define _POSIX_C_SOURCE 200809L
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "terraria/tables/npc_defaults.h"
#include "terraria/tables/npc_sets.h"

static const int32_t k_ids[] = {
    1, -3, -4, -7,                     /* blue slime and its net-id variants */
    4, 5, 50,                          /* Eye of Cthulhu, Servant, King Slime */
    2, 190, 191, 192, 193, 194,        /* demon eyes */
    -38, -39, -40, -41, -42, -43,
    3, 132, 186, 187, 188, 189, 200, 590, 591, /* zombies */
    53, 536,                           /* The Groom, The Bride (night rare) */
    223, -54, -55,                     /* Raincoat Zombie (night rain) and its net ids */
    13, 14, 15, 112,                   /* Eater of Worlds head / body / tail, Vile Spit */
    -26, -27, -28, -29, -30, -31, -32, -33, -34, -35, -36, -37, -44, -45,
    46, 74, 297, 298, 299, 538, 442,   /* day surface critters */
    443, 539, 356, 444, 669, 604, 605,
    148, 149, 303, 337, 540, 595, 596,  /* day surface table, other arms */
    597, 598, 599, 600, 601, 366, 367,
    602, 69, 61, 73, 224, 225, 594, 628,
    -10, 147, 302, 333, 334, 335, 336, /* slime variants (jungle, ice, */
    667, 624, 357, 448, 300, 447, 359, /* events, 10th anniversary) and */
                                       /* the fairy / underground critters */
    55, 592, 362, 364, 616, 608, 607,  /* SpawnNPC water chain: critters, */
    57, 465, 58, 63,                   /* corrupt / crimson goldfish, piranha, jellyfish */
    6, -11, -12, 7, 8, 9,              /* corruption surface: Eater of Souls (and its */
                                       /* net ids), Devourer head / body / tail */
};

static const char *k_names[512];
static int k_nnames;

static void note(const char *n)
{
    int i;
    for (i = 0; i < k_nnames; i++)
        if (!strcmp(k_names[i], n))
            return;
    k_names[k_nnames++] = n;
}

static int32_t i32_sat(int64_t v)
{
    if (v > 2147483647LL) return 2147483647;
    if (v < (-2147483647LL - 1)) return (int32_t)(-2147483647LL - 1);
    return (int32_t)v;
}

static uint8_t u8_from_i64(int64_t v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

static float fbits(uint32_t b)
{
    float f;
    memcpy(&f, &b, 4);
    return f;
}

static void ei(const char *n, int64_t v)
{
    note(n);
    if (v != 0)
        printf("    TG_ND(npc, %s, (int64_t)%" PRId64 "LL);\n", n, v);
}

static void ef(const char *n, float v)
{
    note(n);
    if (v != 0.0f || 1.0f / v < 0.0f)
        printf("    TG_ND(npc, %s, %af);\n", n, (double)v);
}

static void ed(const char *n, double v)
{
    note(n);
    if (v != 0.0)
        printf("    TG_ND(npc, %s, %a);\n", n, v);
}

static void eai(const char *n, int i, int64_t v)
{
    note(n);
    if (v != 0)
        printf("    TG_NDA(npc, %s, %d, (int64_t)%" PRId64 "LL);\n", n, i, v);
}

static void eaf(const char *n, int i, float v)
{
    note(n);
    if (v != 0.0f)
        printf("    TG_NDA(npc, %s, %d, %af);\n", n, i, (double)v);
}

#define B(f, g) ei(#f, tr_npc_defaults_##g(t) ? 1 : 0)
#define I(f, g) ei(#f, i32_sat(tr_npc_defaults_##g(t)))
#define F(f, g) ef(#f, tr_npc_defaults_##g(t))

static void row(int32_t t)
{
    tr_npc_color_t col;
    tr_npc_vec2_t vec;
    tr_npc_rect_t r;
    uint32_t i, n;
    printf("    case %d:\n", (int)t);
    B(active, active);
    B(can_be_replaced_by_other_npcs, CanBeReplacedByOtherNPCs);
    B(force_party_hat_on, ForcePartyHatOn);
    B(gravity_ignores_liquid, GravityIgnoresLiquid);
    B(gravity_ignores_space, GravityIgnoresSpace);
    B(gravity_ignores_type, GravityIgnoresType);
    B(is_a_bestiary_icon_dummy, IsABestiaryIconDummy);
    B(spawned_from_statue, SpawnedFromStatue);
    I(ai_action, aiAction);
    I(ai_style, aiStyle);
    I(alpha, alpha);
    I(alt_texture, altTexture);
    B(behind_tiles, behindTiles);
    B(betsys_curse, betsysCurse);
    B(blood_butchered, bloodButchered);
    B(boss, boss);
    I(breath, breath);
    I(breath_counter, breathCounter);
    B(can_display_buffs, canDisplayBuffs);
    B(can_ghost_heal, canGhostHeal);
    I(catch_item, catchItem);
    B(catchable_npc_originally_friendly, catchableNPCOriginallyFriendly);
    I(catchable_npc_temp_immunity_counter, catchableNPCTempImmunityCounter);
    B(celled, celled);
    B(chaseable, chaseable);
    B(close_door, closeDoor);
    B(cold_damage, coldDamage);
    B(collide_x, collideX);
    B(collide_y, collideY);
    col = tr_npc_defaults_color(t);
    ei("color_r", u8_from_i64(col.r));
    ei("color_g", u8_from_i64(col.g));
    ei("color_b", u8_from_i64(col.b));
    ei("color_a", u8_from_i64(col.a));
    B(confused, confused);
    I(damage, damage);
    B(daybreak, daybreak);
    I(def_damage, defDamage);
    I(def_defense, defDefense);
    I(defense, defense);
    B(despawn_encouraged, despawnEncouraged);
    I(direction, direction);
    I(direction_y, directionY);
    B(dont_count_me, dontCountMe);
    B(dont_take_damage, dontTakeDamage);
    B(dont_take_damage_from_hostiles, dontTakeDamageFromHostiles);
    I(door_x, doorX);
    I(door_y, doorY);
    B(dripping, dripping);
    B(dripping_slime, drippingSlime);
    B(dripping_sparkle_slime, drippingSparkleSlime);
    B(dryad_bane, dryadBane);
    B(dryad_ward, dryadWard);
    ei("entity_id", tr_npc_defaults_entityId(t));
    I(extra_value, extraValue);
    ed("frame_counter", tr_npc_defaults_frameCounter(t));
    B(friendly, friendly);
    I(friendly_regen, friendlyRegen);
    F(gfx_off_y, gfxOffY);
    I(height, height);
    B(hide, hide);
    I(home_tile_x, homeTileX);
    I(home_tile_y, homeTileY);
    B(homeless, homeless);
    F(honey_movement_speed, honeyMovementSpeed);
    B(honey_wet, honeyWet);
    I(housing_category, housingCategory);
    B(ichor, ichor);
    B(immortal, immortal);
    B(javelined, javelined);
    B(just_hit, justHit);
    F(knock_back_resist, knockBackResist);
    I(last_interaction, lastInteraction);
    I(last_portal_color_index, lastPortalColorIndex);
    B(lava_immune, lavaImmune);
    F(lava_movement_speed, lavaMovementSpeed);
    B(lava_wet, lavaWet);
    I(life, life);
    I(life_max, lifeMax);
    I(life_regen, lifeRegen);
    I(life_regen_count, lifeRegenCount);
    I(life_regen_expected_loss_per_second, lifeRegenExpectedLossPerSecond);
    B(love_struck, loveStruck);
    B(marked_by_scythe_whip, markedByScytheWhip);
    B(midas, midas);
    F(name_over, nameOver);
    B(needs_unique_info_update, needsUniqueInfoUpdate);
    B(net_always, netAlways);
    I(net_id, netID);
    vec = tr_npc_defaults_netOffset(t);
    ef("net_offset_x", fbits(vec.x.bits));
    ef("net_offset_y", fbits(vec.y.bits));
    B(net_shimmer, netShimmer);
    I(net_skip, netSkip);
    I(net_spam, netSpam);
    I(net_stream, netStream);
    B(net_update, netUpdate);
    B(net_update2, netUpdate2);
    B(no_gravity, noGravity);
    B(no_tile_collide, noTileCollide);
    F(npc_slots, npcSlots);
    B(oiled, oiled);
    I(old_direction, oldDirection);
    I(old_direction_y, oldDirectionY);
    I(old_home_tile_x, oldHomeTileX);
    I(old_home_tile_y, oldHomeTileY);
    B(old_homeless, oldHomeless);
    I(old_target, oldTarget);
    vec = tr_npc_defaults_oldPosition(t);
    ef("old_position_x", fbits(vec.x.bits));
    ef("old_position_y", fbits(vec.y.bits));
    vec = tr_npc_defaults_oldVelocity(t);
    ef("old_velocity_x", fbits(vec.x.bits));
    ef("old_velocity_y", fbits(vec.y.bits));
    B(on_fire, onFire);
    B(on_fire2, onFire2);
    B(on_fire3, onFire3);
    B(on_frost_burn, onFrostBurn);
    B(on_frost_burn2, onFrostBurn2);
    B(poisoned, poisoned);
    vec = tr_npc_defaults_position(t);
    ef("position_x", fbits(vec.x.bits));
    ef("position_y", fbits(vec.y.bits));
    I(rarity, rarity);
    I(real_life, realLife);
    B(reflects_projectiles, reflectsProjectiles);
    ei("release_owner", (int16_t)i32_sat(tr_npc_defaults_releaseOwner(t)));
    F(rotation, rotation);
    F(scale, scale);
    B(set_frame_size, setFrameSize);
    B(shadow_flame, shadowFlame);
    F(shimmer_movement_speed, shimmerMovementSpeed);
    F(shimmer_transparency, shimmerTransparency);
    B(shimmer_wet, shimmerWet);
    B(shimmering, shimmering);
    B(soul_drain, soulDrain);
    I(sound_delay, soundDelay);
    I(sprite_direction, spriteDirection);
    B(stair_fall, stairFall);
    I(stats_are_scaled_for_this_many_players, statsAreScaledForThisManyPlayers);
    F(step_speed, stepSpeed);
    B(stinky, stinky);
    F(strength_multiplier, strengthMultiplier);
    F(taken_damage_multiplier, takenDamageMultiplier);
    I(target, target);
    r = tr_npc_defaults_targetRect(t);
    ei("target_rect_x", i32_sat(r.x));
    ei("target_rect_y", i32_sat(r.y));
    ei("target_rect_w", i32_sat(r.width));
    ei("target_rect_h", i32_sat(r.height));
    I(teleport_style, teleportStyle);
    F(teleport_time, teleportTime);
    B(teleporting, teleporting);
    B(tentacle_spiked, tentacleSpiked);
    I(time_left, timeLeft);
    B(town_npc, townNPC);
    I(town_npc_variation_index, townNpcVariationIndex);
    B(trap_immune, trapImmune);
    I(type, type);
    F(value, value);
    F(vanilla_gravity, vanillaGravity);
    F(vanilla_max_fall_speed, vanillaMaxFallSpeed);
    vec = tr_npc_defaults_velocity(t);
    ef("velocity_x", fbits(vec.x.bits));
    ef("velocity_y", fbits(vec.y.bits));
    B(venom, venom);
    F(water_movement_speed, waterMovementSpeed);
    B(wet, wet);
    ei("wet_count", u8_from_i64(tr_npc_defaults_wetCount(t)));
    I(who_am_i, whoAmI);
    I(width, width);
    n = tr_npc_defaults_ai_count(t); if (n > 4) n = 4;
    for (i = 0; i < n; i++) eaf("ai", (int)i, tr_npc_defaults_ai_at(t, i));
    n = tr_npc_defaults_localAI_count(t); if (n > 4) n = 4;
    for (i = 0; i < n; i++) eaf("local_ai", (int)i, tr_npc_defaults_localAI_at(t, i));
    n = tr_npc_defaults_buffImmune_count(t); if (n > 355) n = 355;
    for (i = 0; i < n; i++) eai("buff_immune", (int)i, tr_npc_defaults_buffImmune_at(t, i) ? 1 : 0);
    n = tr_npc_defaults_buffTime_count(t); if (n > 20) n = 20;
    for (i = 0; i < n; i++) eai("buff_time", (int)i, i32_sat(tr_npc_defaults_buffTime_at(t, i)));
    n = tr_npc_defaults_buffType_count(t); if (n > 20) n = 20;
    for (i = 0; i < n; i++) eai("buff_type", (int)i, i32_sat(tr_npc_defaults_buffType_at(t, i)));
    n = tr_npc_defaults_immune_count(t); if (n > 256) n = 256;
    for (i = 0; i < n; i++) eai("immune", (int)i, i32_sat(tr_npc_defaults_immune_at(t, i)));
    n = tr_npc_defaults_oldPos_count(t); if (n > 10) n = 10;
    for (i = 0; i < n; i++) {
        vec = tr_npc_defaults_oldPos_at(t, i);
        eaf("old_pos_x", (int)i, fbits(vec.x.bits));
        eaf("old_pos_y", (int)i, fbits(vec.y.bits));
    }
    n = tr_npc_defaults_oldRot_count(t); if (n > 10) n = 10;
    for (i = 0; i < n; i++) eaf("old_rot", (int)i, tr_npc_defaults_oldRot_at(t, i));
    n = tr_npc_defaults_playerInteraction_count(t); if (n > 256) n = 256;
    for (i = 0; i < n; i++)
        eai("player_interaction", (int)i, tr_npc_defaults_playerInteraction_at(t, i) ? 1 : 0);
    n = tr_npc_defaults_streamPlayer_count(t); if (n > 255) n = 255;
    for (i = 0; i < n; i++) eai("stream_player", (int)i, i32_sat(tr_npc_defaults_streamPlayer_at(t, i)));
    /* GiveTownUniqueData and GetAvailableNPCSlot inputs: fail closed. */
    printf("    *flags = %d;\n",
           ((tr_npc_defaults_townNPC(t) || tr_npc_sets_spawns_with_custom_name(t)
             || tr_npc_sets_acts_like_town_npc(t)) ? 1 : 0)
           | (tr_npc_sets_spawn_from_last_empty_slot(t) ? 2 : 0));
    printf("    return 1;\n");
}

/* Setter for member path p under name n. */
static const char *path_of(const char *n, char *buf)
{
    static const char *const pairs[][2] = {
        {"color_r", "color.r"}, {"color_g", "color.g"}, {"color_b", "color.b"},
        {"color_a", "color.a"}, {"net_offset_x", "net_offset.x"},
        {"net_offset_y", "net_offset.y"}, {"old_position_x", "old_position.x"},
        {"old_position_y", "old_position.y"}, {"old_velocity_x", "old_velocity.x"},
        {"old_velocity_y", "old_velocity.y"}, {"position_x", "position.x"},
        {"position_y", "position.y"}, {"target_rect_x", "target_rect.x"},
        {"target_rect_y", "target_rect.y"}, {"target_rect_w", "target_rect.w"},
        {"target_rect_h", "target_rect.h"}, {"velocity_x", "velocity.x"},
        {"velocity_y", "velocity.y"},
    };
    size_t i;
    for (i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++)
        if (!strcmp(pairs[i][0], n))
            return pairs[i][1];
    strcpy(buf, n);
    return buf;
}

int main(void)
{
    size_t k;
    int t;
    int i;
    static const char *const arrays[] = {"ai", "local_ai", "buff_immune", "buff_time", "buff_type",
                                         "immune", "old_rot", "player_interaction", "stream_player"};
    printf("/* Generated by arena_world_npcdefs_gen.h from hellstone npc_defaults /\n"
           " * npc_sets (dump %s). Do not hand-edit. */\n", TR_NPC_DEFAULTS_DUMP_SHA256);
    printf("#ifndef TG_ARENA_WORLD_NPCDEFS_H\n#define TG_ARENA_WORLD_NPCDEFS_H\n\n");
    /* Rows first into a buffer so every field name is known for setters. */
    {
        char *buf = NULL;
        size_t len = 0;
        FILE *old = stdout;
        FILE *mem = open_memstream(&buf, &len);
        stdout = mem;
        for (k = 0; k < sizeof(k_ids) / sizeof(k_ids[0]); k++)
            row(k_ids[k]);
        fflush(mem);
        stdout = old;
        fclose(mem);
        for (i = 0; i < k_nnames; i++) {
            char tmp[128];
            int is_arr = 0;
            size_t a;
            const char *p;
            for (a = 0; a < sizeof(arrays) / sizeof(arrays[0]); a++)
                if (!strcmp(arrays[a], k_names[i]))
                    is_arr = 1;
            if (!strcmp(k_names[i], "old_pos_x") || !strcmp(k_names[i], "old_pos_y")) {
                printf("template <class T, class V> TG_HD static inline auto tg_nda_%s(T *n, int i, V v, int)"
                       " -> decltype((void)(n->old_pos[i].%c = v)) { n->old_pos[i].%c = v; }\n",
                       k_names[i], k_names[i][8], k_names[i][8]);
                printf("template <class T, class V> TG_HD static inline void tg_nda_%s(T *, int, V, long) {}\n",
                       k_names[i]);
                continue;
            }
            if (is_arr) {
                printf("template <class T, class V> TG_HD static inline auto tg_nda_%s(T *n, int i, V v, int)"
                       " -> decltype((void)(n->%s[i] = v)) { n->%s[i] = v; }\n",
                       k_names[i], k_names[i], k_names[i]);
                printf("template <class T, class V> TG_HD static inline void tg_nda_%s(T *, int, V, long) {}\n",
                       k_names[i]);
                continue;
            }
            p = path_of(k_names[i], tmp);
            printf("template <class T, class V> TG_HD static inline auto tg_nd_%s(T *n, V v, int)"
                   " -> decltype((void)(n->%s = v)) { n->%s = v; }\n", k_names[i], p, p);
            printf("template <class T, class V> TG_HD static inline void tg_nd_%s(T *, V, long) {}\n",
                   k_names[i]);
        }
        printf("\n#define TG_ND(n, f, v) tg_nd_##f((n), (v), 0)\n");
        printf("#define TG_NDA(n, f, i, v) tg_nda_##f((n), (i), (v), 0)\n\n");
        printf("/* apply_set_defaults (src/npc/npc_new.c) after the memset, for the\n"
               " * supported net ids. Returns 0 for an unsupported id. flags: 1 town /\n"
               " * custom name (GiveTownUniqueData), 2 SpawnFromLastEmptySlot. */\n");
        printf("template <class N>\nTG_HD static int tg_npcdef_apply(N *npc, int32_t type, int32_t *flags)\n{\n");
        printf("    switch (type) {\n");
        fwrite(buf, 1, len, stdout);
        printf("    default:\n        break;\n    }\n    return 0;\n}\n\n");
    }
    /* Per-type tables for apply_live_scale (positive types). */
    printf("/* apply_live_scale inputs per positive type: dump row present, dump\n"
           " * damage / value / knockBackResist, NeedsExpertScaling, ProjectileNPC. */\n");
    printf("static const uint8_t tg_npcdump_flags[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%d", t ? "," : "", t % 32 ? "" : "\n    ",
               (tr_npc_defaults_index(t) >= 0 ? 1 : 0) | (tr_npc_sets_needs_expert_scaling(t) ? 2 : 0)
               | (tr_npc_sets_projectile_npc(t) ? 4 : 0));
    printf("\n};\nstatic const int32_t tg_npcdump_damage[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%d", t ? "," : "", t % 16 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (int)tr_npc_defaults_damage(t) : 0);
    printf("\n};\nstatic const float tg_npcdump_value[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%af", t ? "," : "", t % 8 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (double)tr_npc_defaults_value(t) : 0.0);
    printf("\n};\nstatic const float tg_npcdump_knock[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%af", t ? "," : "", t % 8 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (double)tr_npc_defaults_knockBackResist(t) : 0.0);
    printf("\n};\nstatic const int32_t tg_npcdump_lifemax[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%d", t ? "," : "", t % 16 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (int)tr_npc_defaults_lifeMax(t) : 0);
    printf("\n};\nstatic const int32_t tg_npcdump_width[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%d", t ? "," : "", t % 16 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (int)tr_npc_defaults_width(t) : 0);
    printf("\n};\nstatic const int32_t tg_npcdump_height[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%d", t ? "," : "", t % 16 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (int)tr_npc_defaults_height(t) : 0);
    printf("\n};\nstatic const float tg_npcdump_scale[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%af", t ? "," : "", t % 8 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (double)tr_npc_defaults_scale(t) : 0.0);
    printf("\n};\n#ifdef __CUDACC__\n");
    printf("__device__ static const uint8_t tg_npcdump_flags_d[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%d", t ? "," : "", t % 32 ? "" : "\n    ",
               (tr_npc_defaults_index(t) >= 0 ? 1 : 0) | (tr_npc_sets_needs_expert_scaling(t) ? 2 : 0)
               | (tr_npc_sets_projectile_npc(t) ? 4 : 0));
    printf("\n};\n__device__ static const int32_t tg_npcdump_damage_d[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%d", t ? "," : "", t % 16 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (int)tr_npc_defaults_damage(t) : 0);
    printf("\n};\n__device__ static const float tg_npcdump_value_d[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%af", t ? "," : "", t % 8 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (double)tr_npc_defaults_value(t) : 0.0);
    printf("\n};\n__device__ static const float tg_npcdump_knock_d[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%af", t ? "," : "", t % 8 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (double)tr_npc_defaults_knockBackResist(t) : 0.0);
    printf("\n};\n__device__ static const int32_t tg_npcdump_lifemax_d[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%d", t ? "," : "", t % 16 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (int)tr_npc_defaults_lifeMax(t) : 0);
    printf("\n};\n__device__ static const int32_t tg_npcdump_width_d[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%d", t ? "," : "", t % 16 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (int)tr_npc_defaults_width(t) : 0);
    printf("\n};\n__device__ static const int32_t tg_npcdump_height_d[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%d", t ? "," : "", t % 16 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (int)tr_npc_defaults_height(t) : 0);
    printf("\n};\n__device__ static const float tg_npcdump_scale_d[688] = {");
    for (t = 0; t < 688; t++)
        printf("%s%s%af", t ? "," : "", t % 8 ? "" : "\n    ",
               tr_npc_defaults_index(t) >= 0 ? (double)tr_npc_defaults_scale(t) : 0.0);
    printf("\n};\n#endif\n\n#endif\n");
    return 0;
}
#endif
