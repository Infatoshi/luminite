#ifndef TERRARIA_NPC_NPC_H
#define TERRARIA_NPC_NPC_H

#include "terraria/tick_sim.h"

/*
 * NPC.UpdateNPC phase shell for Type B tick fixtures.
 * Census: out/cs/tick/census-v1/phases.json name=npc, Main.cs 15332-15346,
 * body NPC.UpdateNPC / UpdateNPC_Inner at NPC.cs 73645-73879.
 *
 * Lane npc_style0 owns aiStyle 0 (bound NPCs). Lane npc_style1 owns
 * aiStyle 1. Lane npc_style2 owns aiStyle 2.
 * Lane npc_style3 owns aiStyle 3 (AI_003_Fighters). Lane npc_style4 owns
 * aiStyle 4 (Eye of Cthulhu, type 4). Lane npc_style5 owns
 * aiStyle 5 (AI_005_EaterOfSouls). Lane npc_style6 owns
 * aiStyle 6 (AI_006_Worms). Lane npc_style7 owns type 37 / aiStyle 7.
 * Lane npc_style8 owns aiStyle 8 (casters). Lane npc_style9 owns
 * aiStyle 9 (spell projectiles as NPCs). Lane npc_style10 owns
 * aiStyle 10, 11, 12, 34, and 289(cursed skulls, types 34 and 289). Lane npc_style11 owns
 * aiStyle 11 (Skeletron head, types 35 and 68). Lane npc_style13 owns
 * aiStyle 12 (Skeletron hand, type 36). Lane npc_style13 owns
 * aiStyle 13 (anchored plants). Lane npc_style14 owns
 * aiStyle 14 (bats). Lane npc_style15 owns
 * aiStyle 15 King Slime (type 50). Lane npc_style16 owns
 * aiStyle 16 (swim). Lane npc_style17 owns
 * aiStyle 17 (perching birds). Lane npc_style18 owns
 * aiStyle 18 (jellyfish). Lane npc_style19 owns
 * aiStyle 19 (Antlion). Lane npc_style20 owns
 * aiStyle 20 (Spike Ball, type 70). Lane npc_style21 owns
 * aiStyle 21 blazing wheel (type 72). Lane npc_style22 owns
 * aiStyle 22 (hovering fighters). Lane npc_style23 owns aiStyle 23 flying
 * weapons. Lane npc_style24 owns aiStyle 24 birds.
 * Lane npc_style25 owns aiStyle 25 mimics.
 * Lane npc_style26 owns aiStyle 26 (AI_026_Unicorns). Lane npc_style30 owns
 * aiStyle 30 Retinazer (type 125). Lane npc_style31 owns
 * aiStyle 31 (Spazmatism, type 126). Lane npc_style38 owns
 * aiStyle 38 (snowmen 143/144/145). Lane
 * Lane npc_style26 owns aiStyle 26 (AI_026_Unicorns). Lane
 * npc_style32 owns aiStyle 27, 28, 29, 32, 33, 34, 35, 36, 37, 113, 114, 115, 127, 128, 129, 130, 131, 134, 135, and 136Skeletron Prime head (type 127). Lane
 * npc_style38 owns aiStyle 38 (snowmen 143/144/145). Lane
 * npc_style39 owns aiStyle 39 (tortoise/shelly). Lane
 * npc_style40 owns aiStyle 40 wall-crawling spiders. Lane npc_style41 owns
 * aiStyle 41 herplings and derplings. Lane npc_style42 owns
 * aiStyle 42, 43, 44, and 195lost girl (type 195). Lane npc_style43 owns
 * aiStyle 43 Queen Bee (type 222). Lane npc_style44 owns
 * aiStyle 44 (flying fish). Lane npc_style49 owns
 * aiStyle 44 (flying fish). Lane npc_style45 owns
 * aiStyle 45 (AI_045_Golem, type 245). Lane npc_style49 owns
 * aiStyle 42 lost girl (type 195). Lane npc_style44 owns
 * aiStyle 44 (flying fish). Lane npc_style46 owns
 * aiStyle 46 Golem head (type 246). Lane npc_style49 owns
 * aiStyle 44 (flying fish). Lane npc_style48 owns
 * aiStyle 48 free Golem head (type 249). Lane npc_style49 owns
 * aiStyle 44 (flying fish). Lane npc_style47 owns
 * aiStyle 47 Golem fists (types 247, 248). Lane npc_style49 owns
 * aiStyle 49 Angry Nimbus (type 250). Lane npc_style50 owns
 * aiStyle 50 spores (types 261, 265). Lane npc_style54 owns
 * aiStyle 54 Brain of Cthulhu (type 266). Lane npc_style55 owns
 * aiStyle 55 Creeper (type 267). Lane npc_style56 owns
 * aiStyle 56 dungeon spirit (type 288). Lane npc_style57 owns
 * aiStyle 57 Mourning Wood / Everscream (types 325, 344). Lane npc_style58 owns
 * aiStyle 58 Pumpking (type 327). Lane npc_style60 owns
 * aiStyle 60 Ice Queen (type 345). Lane npc_style61 owns
 * aiStyle 61 Santa-NK1 (type 346). Lane npc_style62 owns
 * aiStyle 50 spores (types 261, 265). Lane npc_style51 owns
 * aiStyle 51 Plantera (type 262). Lane npc_style56 owns
 * aiStyle 50 spores (types 261, 265). Lane npc_style52 owns
 * aiStyle 52 Plantera hook (type 263). Lane npc_style56 owns
 * aiStyle 56 dungeon spirit (type 288). Lane npc_style62 owns
 * aiStyle 50 spores (types 261, 265). Lane npc_style56 owns
 * aiStyle 56 dungeon spirit (type 288). Lane npc_style59 owns
 * aiStyle 59 Pumpking scythe (type 328). Lane npc_style62 owns
 * aiStyle 62 Elf Copter (type 347). Lane npc_style63 owns
 * aiStyle 63 Flocko (type 352). Lane npc_style64 owns
 * aiStyle 64 fireflies (types 355, 358, 654, 677). Lane npc_style65
 * owns aiStyle 65 (AI_065_Butterflies). Lane
 * npc_style66 owns aiStyle 66 critter worms. Lane npc_style67 owns
 * aiStyle 67 snails (types 359, 360, 655). Lane npc_style68 owns
 * aiStyle 68 ducks (types 363, 365, 603, 609). Lane npc_style70 owns
 * aiStyle 70 detonating bubble (type 371). Lane npc_style71 owns
 * aiStyle 71 sharkrons (types 372, 373). Lane npc_style72 owns
 * aiStyle 72 bubble shield (type 384). Lane npc_style73 owns
 * aiStyle 68 ducks (types 363, 365, 603, 609). Lane npc_style69 owns
 * aiStyle 69 Duke Fishron (type 370). Lane npc_style71 owns
 * aiStyle 71 sharkrons (types 372, 373). Lane npc_style73 owns
 * aiStyle 73 Tesla Turret (type 387). Lane npc_style74 owns
 * aiStyle 74 corites (types 388, 418). Lane npc_style75 owns
 * aiStyle 75 riders (types 390, 392, 393, 394, 416, 492). Lane npc_style80 owns
 * aiStyle 80 Martian Probe (type 399). Lane npc_style82 owns
 * aiStyle 82 Moon Leech Clot (type 401). Lane npc_style83 owns
 * aiStyle 83 lunatic devotee (types 437, 438). Lane npc_style85 owns
 * aiStyle 85 star cells (types 405, 421, 467). Lane npc_style86 owns
 * aiStyle 86 ancient vision (types 472, 521). Lane npc_style87 owns
 * aiStyle 87 biome mimics (types 473, 474, 475, 476). Lane npc_style88 owns
 * aiStyle 88 mothron (type 477). Lane npc_style89 owns
 * aiStyle 89 mothron egg (type 478). Lane npc_style90 owns
 * aiStyle 90 baby mothron (type 479). Lane npc_style91 owns
 * aiStyle 74 corites (types 388, 418). Lane npc_style80 owns
 * aiStyle 80 Martian Probe (type 399). Lane npc_style84 owns
 * aiStyle 84 Lunatic Cultist (types 439, 440). Lane npc_style85 owns
 * aiStyle 74 corites (types 388, 418). Lane npc_style76 owns
 * aiStyle 76 Martian Saucer (type 395). Lane npc_style80 owns
 * aiStyle 74 corites (types 388, 418). Lane npc_style78 owns
 * aiStyle 78 Moon Lord Hand (type 397). Lane npc_style80 owns
 * aiStyle 74 corites (types 388, 418). Lane npc_style77 owns
 * aiStyle 77 Moon Lord core (type 398). Lane npc_style80 owns
 * aiStyle 74 corites (types 388, 418). Lane npc_style79 owns
 * aiStyle 79 Moon Lord head (type 396). Lane npc_style80 owns
 * aiStyle 80 Martian Probe (type 399). Lane npc_style85 owns
 * aiStyle 80 Martian Probe (type 399). Lane npc_style81 owns
 * aiStyle 81 True Eye of Cthulhu (type 400). Lane npc_style85 owns
 * aiStyle 85 star cells (types 405, 421, 467). Lane npc_style89 owns
 * aiStyle 89 mothron egg (type 478). Lane npc_style91 owns
 * aiStyle 91 granite elemental (type 483). Lane npc_style92 owns
 * aiStyle 92 target dummy (type 488). Lane npc_style93 owns
 * aiStyle 93 flying dutchman (type 491). Lane npc_style94 owns
 * aiStyle 94 celestial pillars (types 422, 493, 507, 517). Lane npc_style95 owns
 * aiStyle 95 small star cell (type 406). Lane npc_style96 owns
 * aiStyle 96 Flow Invader (type 407). Lane npc_style97 owns
 * aiStyle 97 nebula floater (type 420). Lane npc_style99 owns
 * aiStyle 99 solar fragment (type 519). Lane npc_style100 owns
 * aiStyle 100 ancient light (type 522). Lane npc_style101 owns
 * aiStyle 101 ancient doom (type 523). Lane npc_style102 owns
 * aiStyle 102 Sand Elemental (type 541). Lane npc_style103 owns
 * aiStyle 103 sand sharks (types 542-545). Lane npc_style105 owns
 * aiStyle 105 Eternia Crystal (type 548). Lane npc_style106 owns
 * aiStyle 106 Mysterious Portal (type 549). Lane npc_style107 owns
 * aiStyle 107 Old One's Army walkers (types 552-557, 561-563, 566-573,
 * 576, 577, 620). Lane npc_style108 owns
 * aiStyle 108 DD2 diving flyers (types 558, 559, 560, 574, 575).
 * Lane npc_style109 owns
 * aiStyle 109 Dark Mage (types 564, 565). Lane npc_style110 owns
 * aiStyle 110 Betsy (type 551). Lane npc_style111 owns
 * aiStyle 111 Etherian lightning bug (type 578). Lane npc_style112 owns
 * aiStyle 112 fairy critters (types 583-585). Lane npc_style113 owns
 * aiStyle 113 windy balloon (type 594). Lane npc_style114 owns
 * aiStyle 114 dragonflies (types 595-601). Lane npc_style115 owns
 * aiStyle 115 ladybugs (types 604, 605, 669). Lane npc_style116 owns
 * aiStyle 116 water striders (types 612, 613). Lane npc_style117 owns
 * aiStyle 117 Dreadnautilus (type 618). Lane npc_style118 owns
 * aiStyle 118 seahorses (types 626, 627). Lane npc_style119 owns
 * aiStyle 119, 120, 121, and 628gry dandelion (type 628). Lane npc_style121 owns
 * aiStyle 121 Queen Slime (type 657). Lane npc_style122 owns
 * aiStyle 120 Empress of Light (type 636). Lane npc_style122 owns
 * aiStyle 122 Pirate's Curse (type 662). Lane npc_style125 owns
 * aiStyle 119 angry dandelion (type 628). Lane npc_style122 owns
 * aiStyle 122 Pirate's Curse (type 662). Lane npc_style123 owns
 * aiStyle 123 Deerclops (type 668). Lane npc_style125 owns
 * aiStyle 125 clumsy slime balloon (type 686).
 * Unknown type or aiStyle fail closed.
 */

int tr_tick_phase_npc(tr_tick_sim_t *sim, int32_t slot);

/* NPC.StrikeNPC HitInfo. Melee ItemCheck. Body lives in combat.c. */
typedef struct {
    int32_t source_damage;
    int32_t damage;
    int crit;
    float knockback;
    int32_t hit_direction;
    int instant_kill;
    int hide_combat_text;
} tr_npc_hit_info_t;

int tr_npc_strike_npc_hit(tr_tick_sim_t *sim, int32_t npc_slot,
                          const tr_npc_hit_info_t *hit, int from_net,
                          int no_player_interaction, int32_t *dmg_done);
/* NPC buff block. Lane npc-buffs owns hellstone/src/npc/buffs.c. */
void tr_npc_buff_flags_reset(tr_tick_npc_t *npc);
int tr_npc_buff_set_flags(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int lower_buff_time);
int tr_npc_buff_clear_expired(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_buff_apply_dots(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_buff_apply_vfx(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_add_buff(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type,
                    int32_t time, int quiet);
int tr_npc_del_buff(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t buff_index);

int tr_tick_phase_spawn_npc(tr_tick_sim_t *sim, int32_t slot);
/* NPC.SpawnFaelings NPC.cs 64885 (Player.TrySpawningFaelings). */
int tr_npc_spawn_faelings(tr_tick_sim_t *sim, int32_t plr);

int tr_npc_style0_supported_type(int32_t type);

int tr_npc_style1_supported_type(int32_t type);

int tr_npc_style2_supported_type(int32_t type);

int tr_npc_style3_supported_type(int32_t type);


int tr_npc_style4_supported_type(int32_t type);

int tr_npc_style5_supported_type(int32_t type);

int tr_npc_style6_supported_type(int32_t type);

int tr_npc_style8_supported_type(int32_t type);

int tr_npc_style9_supported_type(int32_t type);

int tr_npc_style10_supported_type(int32_t type);


int tr_npc_style11_supported_type(int32_t type);
int tr_npc_style12_supported_type(int32_t type);

int tr_npc_style13_supported_type(int32_t type);

int tr_npc_style14_supported_type(int32_t type);


int tr_npc_style15_supported_type(int32_t type);

int tr_npc_style16_supported_type(int32_t type);

int tr_npc_style17_supported_type(int32_t type);

int tr_npc_style18_supported_type(int32_t type);

int tr_npc_style19_supported_type(int32_t type);

int tr_npc_style20_supported_type(int32_t type);

int tr_npc_style21_supported_type(int32_t type);

int tr_npc_style22_supported_type(int32_t type);

int tr_npc_style23_supported_type(int32_t type);

int tr_npc_style24_supported_type(int32_t type);

int tr_npc_style25_supported_type(int32_t type);

int tr_npc_style26_supported_type(int32_t type);



int tr_npc_style30_supported_type(int32_t type);

int tr_npc_style31_supported_type(int32_t type);
int tr_npc_style32_supported_type(int32_t type);
int tr_npc_style37_supported_type(int32_t type);
int tr_npc_style33_supported_type(int32_t type);
int tr_npc_style34_supported_type(int32_t type);
int tr_npc_style35_supported_type(int32_t type);
int tr_npc_style36_supported_type(int32_t type);
int tr_npc_style28_supported_type(int32_t type);
int tr_npc_style29_supported_type(int32_t type);
int tr_npc_style27_supported_type(int32_t type);

int tr_npc_style38_supported_type(int32_t type);

int tr_npc_style39_supported_type(int32_t type);

int tr_npc_style40_supported_type(int32_t type);

int tr_npc_style41_supported_type(int32_t type);

int tr_npc_style42_supported_type(int32_t type);


int tr_npc_style43_supported_type(int32_t type);

int tr_npc_style44_supported_type(int32_t type);

int tr_npc_style45_supported_type(int32_t type);
int tr_npc_style46_supported_type(int32_t type);
int tr_npc_style47_supported_type(int32_t type);
int tr_npc_style48_supported_type(int32_t type);

int tr_npc_style49_supported_type(int32_t type);

int tr_npc_style50_supported_type(int32_t type);

int tr_npc_style54_supported_type(int32_t type);

int tr_npc_style55_supported_type(int32_t type);
int tr_npc_style51_supported_type(int32_t type);
int tr_npc_style52_supported_type(int32_t type);
int tr_npc_style53_supported_type(int32_t type);

int tr_npc_style56_supported_type(int32_t type);


int tr_npc_style57_supported_type(int32_t type);



int tr_npc_style58_supported_type(int32_t type);


int tr_npc_style60_supported_type(int32_t type);

int tr_npc_style61_supported_type(int32_t type);
int tr_npc_style59_supported_type(int32_t type);

int tr_npc_style62_supported_type(int32_t type);

int tr_npc_style63_supported_type(int32_t type);

int tr_npc_style64_supported_type(int32_t type);

int tr_npc_style65_supported_type(int32_t type);

int tr_npc_style66_supported_type(int32_t type);

int tr_npc_style67_supported_type(int32_t type);

int tr_npc_style68_supported_type(int32_t type);

int tr_npc_style70_supported_type(int32_t type);
int tr_npc_style69_supported_type(int32_t type);

int tr_npc_style71_supported_type(int32_t type);


int tr_npc_style72_supported_type(int32_t type);

int tr_npc_style73_supported_type(int32_t type);

int tr_npc_style74_supported_type(int32_t type);


int tr_npc_style75_supported_type(int32_t type);
int tr_npc_style76_supported_type(int32_t type);
int tr_npc_style77_supported_type(int32_t type);
int tr_npc_style78_supported_type(int32_t type);
int tr_npc_style79_supported_type(int32_t type);

int tr_npc_style80_supported_type(int32_t type);


int tr_npc_style82_supported_type(int32_t type);


int tr_npc_style83_supported_type(int32_t type);
int tr_npc_style84_supported_type(int32_t type);
int tr_npc_style81_supported_type(int32_t type);

int tr_npc_style85_supported_type(int32_t type);


int tr_npc_style86_supported_type(int32_t type);


int tr_npc_style87_supported_type(int32_t type);


int tr_npc_style88_supported_type(int32_t type);

int tr_npc_style89_supported_type(int32_t type);


int tr_npc_style90_supported_type(int32_t type);

int tr_npc_style91_supported_type(int32_t type);

int tr_npc_style92_supported_type(int32_t type);


int tr_npc_style93_supported_type(int32_t type);


int tr_npc_style94_supported_type(int32_t type);

int tr_npc_style95_supported_type(int32_t type);

int tr_npc_style96_supported_type(int32_t type);

int tr_npc_style97_supported_type(int32_t type);

int tr_npc_style99_supported_type(int32_t type);

int tr_npc_style100_supported_type(int32_t type);

int tr_npc_style101_supported_type(int32_t type);


int tr_npc_style102_supported_type(int32_t type);

int tr_npc_style103_supported_type(int32_t type);

int tr_npc_style104_supported_type(int32_t type);


int tr_npc_style105_supported_type(int32_t type);


int tr_npc_style106_supported_type(int32_t type);

int tr_npc_style108_supported_type(int32_t type);

int tr_npc_style109_supported_type(int32_t type);

int tr_npc_style110_supported_type(int32_t type);

int tr_npc_style111_supported_type(int32_t type);

int tr_npc_style112_supported_type(int32_t type);

int tr_npc_style113_supported_type(int32_t type);

int tr_npc_style114_supported_type(int32_t type);

int tr_npc_style115_supported_type(int32_t type);

int tr_npc_style116_supported_type(int32_t type);

int tr_npc_style117_supported_type(int32_t type);

int tr_npc_style118_supported_type(int32_t type);

int tr_npc_style119_supported_type(int32_t type);

int tr_npc_style121_supported_type(int32_t type);
int tr_npc_style120_supported_type(int32_t type);

int tr_npc_style122_supported_type(int32_t type);

int tr_npc_style123_supported_type(int32_t type);

int tr_npc_style125_supported_type(int32_t type);

int tr_npc_target_closest(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int face_target);

/* NPC.oldPos[j] including the unbound tail; -1 past oldPos.Length. */
int tr_npc_old_pos_at(tr_tick_sim_t *sim, int32_t slot, int32_t j, float *x, float *y);
int tr_npc_new(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type, int32_t start,
               float ai0, float ai1, float ai2, float ai3, int32_t target,
               int32_t *out_slot);

/* NPC.CanReleaseNPCs. NPC.cs 61111. 1 if a release is allowed. */
/* Main.GameModeInfo.EnemyDamageMultiplier. GameModeData.cs 9-48. */
float tr_npc_enemy_damage_multiplier(const tr_tick_sim_t *sim);
float tr_npc_town_damage_multiplier(const tr_tick_sim_t *sim);
/* Main.GameModeInfo.KnockbackToEnemiesMultiplier. GameModeData.cs 11-45. */
float tr_npc_knockback_to_enemies_multiplier(const tr_tick_sim_t *sim);
/* Main.expertMode. Main.cs 2661-2673. */
int tr_npc_expert_mode(const tr_tick_sim_t *sim);
/* Main.masterMode (Main.cs 2644-2656): override, getGoodWorld in an expert
 * game mode, then game mode 2. */
int tr_npc_master_mode(const tr_tick_sim_t *sim);

int tr_npc_can_release_npcs(const tr_tick_sim_t *sim, int32_t who);

int32_t tr_npc_get_available_slot(tr_tick_sim_t *sim, int32_t type, int32_t start_index);

void tr_npc_encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time);

void tr_npc_discourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time);
/* NPC.SpawnOnPlayer / SpawnBoss. Lane npc-spawn-boss owns spawn_boss.c;
 * npc-spawn-on-player-bosses adds Plantera 262, Golem 245, Duke 370. */
int tr_npc_summon_item_check(const tr_tick_sim_t *sim, int32_t item_type);
int tr_npc_spawn_on_player(tr_tick_sim_t *sim, int32_t plr, int32_t type);
int tr_npc_spawn_boss(tr_tick_sim_t *sim, int32_t spawn_x, int32_t spawn_y,
                      int32_t type, int32_t target);

int tr_npc_set_defaults_keep_place(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type);
/* Zero Main.npc[slot].oldPos / oldRot in the checkpoint collections. */
void tr_npc_trail_reset_ck(tr_tick_sim_t *sim, int32_t slot);
/* NPC.SetDefaults trail resize to TrailCacheLength (NPC.cs 2702-2709). */
int tr_npc_trail_resize_ck(tr_tick_sim_t *sim, int32_t slot, int32_t want);
/* NPC.AI_AttemptToFindTeleportSpot (NPC.cs 12340-12400), fluff 1. */
int tr_npc_attempt_teleport_spot(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 int32_t target_tile_x, int32_t target_tile_y,
                                 int32_t range, int32_t telefrag,
                                 float *out_x, float *out_y, int *found);

int tr_npc_update_collision(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float gravity);

/* FindFrame frame height (NPC.cs 50539); 1 under dedServ. find_frame.c. */
int tr_npc_frame_height(tr_tick_sim_t *sim, int32_t type, int32_t *num);
int tr_npc_find_frame_owned(int32_t type);

int tr_npc_find_frame(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style0(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style1(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style2(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style3(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style4(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style5(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style6(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style7(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_is_town_like_type(int32_t type);
/* NPC.Transform. NPC.cs 65472. */
int tr_npc_transform(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t new_type);
int tr_npc_reroll_variation_for_type(tr_tick_sim_t *sim, int32_t type, int *changed);
int tr_npc_transform_copper_slime(tr_tick_sim_t *sim, int32_t npc_index);
int tr_npc_find_frame_town_like(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num);
int tr_npc_find_frame_owl(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num);
/* Town critter VanillaFindFrame arms. find_frame_styles.c. */
int tr_npc_find_frame_critter_supported(int32_t type);
int tr_npc_find_frame_critter(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num);
int tr_npc_find_frame_style2_extra(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num);
int tr_npc_find_frame_style16_extra(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num);

int tr_npc_find_frame_style8(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style9(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style10(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style11(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style12(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style13(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style14(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style15(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style16(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style17(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style18(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style19(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style20(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style21(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style22(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style23(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style24(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style25(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style26(tr_tick_sim_t *sim, tr_tick_npc_t *npc);



int tr_npc_find_frame_style30(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style31(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style32(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style37(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style33(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style34(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style35(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style36(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style28(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style29(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style27(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style38(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style39(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style40(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style41(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style42(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style43(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style44(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style45(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style46(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style48(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style47(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style49(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style50(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style51(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style52(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style53(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style56(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style58(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style59(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style62(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style63(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style64(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style65(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style66(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style67(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style68(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style70(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style69(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style71(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style73(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style74(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style76(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style77(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style78(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style79(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style80(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style83(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style84(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style81(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style85(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style87(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style88(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style89(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style90(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style91(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style92(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style93(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style94(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style96(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style99(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style100(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style101(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style103(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style104(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style105(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_find_frame_style106(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style107(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style108(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style109(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style110(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style111(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style112(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style113(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style114(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style115(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style116(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style117(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style118(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style119(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style121(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style120(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style122(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style123(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style125(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

/* NPC.CheckActive. NPC.cs 59222-59326. Lane npc-despawn owns despawn.c. */
int tr_npc_check_active(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

/* NPC.UpdateNPC shell residues (IdleSounds, CheckDrowning, BloodMoon,
 * BeHurtByOtherNPC, extraValue, SwitchTiles, portal jump). npc_shell.c. */
int tr_npc_shell_supported_type(int32_t type);
int tr_npc_idle_sounds(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_check_drowning(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_blood_moon_transformations(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_get_hurt_by_other_npcs(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                  int hurting_bees);
int tr_npc_extra_value_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_switch_tiles(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_try_portal_jumping(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_soul_drain_debuff(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

/* NPC.checkDead / NPCLoot. NPC.cs 59362 / 60119.
 * Projectile.Damage NPC loop is tr_npc_combat_projectile_damage_npcs in
 * combat.c; tr_npc_projectile_try_hit routes to that helper. */
int tr_npc_check_dead(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_loot(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_do_death_events(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           tr_tick_player_t *pl);
/* Item.NPCtoBanner / BannerToItem. Item.cs 1897 / 1850. */
int32_t tr_item_npc_to_banner(int32_t npc_id);
int32_t tr_item_banner_to_item(int32_t banner);
/* StrikeNPCNoInteraction(9999, 0, 0): an InstantKill hit. */
/* NPC.SpawnWOF. NPC.cs 64764-64837. */
int tr_npc_spawn_wof(tr_tick_sim_t *sim, float pos_x, float pos_y);
int tr_npc_strike_no_interaction_kill(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
/* NPC.LadyBugKilled NPC.cs 65969 at (pos_x, pos_y); body in src/player/fishing.c. */
int tr_npc_lady_bug_killed(tr_tick_sim_t *sim, float pos_x, float pos_y, int gold);
int tr_npc_strike_npc(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t damage,
                      int hit_direction, int crit, float knockback,
                      int no_player_interaction);
int tr_npc_projectile_try_hit(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int32_t npc_slot, int *stop_loop);

/* Main.BestiaryTracker (src/npc/bestiary.c). */
int tr_bestiary_register_kill(tr_tick_sim_t *sim, const tr_tick_npc_t *npc);
int tr_bestiary_register_chat(tr_tick_sim_t *sim, const tr_tick_npc_t *npc);
int tr_bestiary_scan_world_for_finds(tr_tick_sim_t *sim);
/* 16 hex chars of the oracle aux hash of the tracker's encoding. */
int tr_bestiary_aux_hash(const tr_tick_sim_t *sim, char hex[17]);

/* NPC.GiveTownUniqueDataToNPCsThatNeedIt NPC.cs 65318-65332 (npc_new.c). */
int tr_npc_give_town_unique_data(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type);

#endif
