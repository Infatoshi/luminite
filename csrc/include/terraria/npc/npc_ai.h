#ifndef TERRARIA_NPC_NPC_AI_H
#define TERRARIA_NPC_NPC_AI_H

#include "terraria/collision_tile.h"
#include "terraria/tick_sim.h"

/*
 * VanillaAI_Inner dispatch for aiStyle 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 99, 100, 101, 102, 103, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, and 125.
 * Census: out/cs/tick/census-v1/ai_styles.json
 * style=0 method=AI_000_TransformBoundNPC NPC.cs 12960-13047 / 33097-33104
 * style=1 method=AI_001_Slimes NPC.cs 13050-13052 / 45835-46424
 * style=2 method=AI_002_FloatingEye NPC.cs 13054-13057 / 39439-39758
 * style=3 method=AI_003_Fighters NPC.cs 13059-13062 / 42405-45796
 * style=4 method=inline NPC.cs 13064-13775
 * style=5 method=AI_005_EaterOfSouls NPC.cs 13776-13779 / 37702-38257
 * style=6 method=AI_006_Worms NPC.cs 13781-13784 / 38311-39437
 * style=7 method=AI_007_TownEntities NPC.cs 13787-13789 / 39955-42169
 * style=8 method=inline NPC.cs 13791-14188
 * style=9 method=inline NPC.cs 14190-14354
 * style=10 method=inline NPC.cs 14356-14473
 * style=11 method=inline NPC.cs 14474-14754
 * style=12 method=inline NPC.cs 14756-14971
 * style=13 method=inline NPC.cs 14973-15203
 * style=14 method=inline NPC.cs 15205-15672
 * style=15 method=inline NPC.cs 15674-15979
 * style=16 method=inline swim NPC.cs 15981-16306
 * style=17 method=inline NPC.cs 16309-16404
 * style=18 method=inline NPC.cs 16406-16608
 * style=19 method=inline NPC.cs 16611-16703
 * style=20 method=inline NPC.cs 16705-16775
 * style=21 method=inline NPC.cs 16775-16821
 * style=22 method=inline NPC.cs 16821-17254
 * style=23 method=inline NPC.cs 17255-17321
 * style=24 method=inline NPC.cs 17322-17477
 * style=25 method=inline NPC.cs 17478-17554
 * style=26 method=AI_026_Unicorns NPC.cs 17554-17556 / 46910-47345
 * style=30 method=inline NPC.cs 18197-18712
 * style=31 method=inline NPC.cs 18712-19221
 * style=32 method=inline NPC.cs 19221-19470
 * style=37 method=AI_037_Destroyer NPC.cs 20327-20329 / 37314-37700
 * style=33 method=inline NPC.cs 19471-19718
 * style=34 method=inline NPC.cs 19718-19941
 * style=36 method=inline NPC.cs 20134-20326
 * style=35 method=inline NPC.cs 19941-20134
 * style=28 method=inline NPC.cs 17902-18042
 * style=29 method=inline NPC.cs 18043-18197
 * style=27 method=inline NPC.cs 17557-17902
 * style=38 method=inline NPC.cs 20329-20452
 * style=39 method=inline NPC.cs 20453-20881
 * style=40 method=inline NPC.cs 20882-21067
 * style=41 method=inline NPC.cs 21068-21286
 * style=42 method=inline NPC.cs 21286-21309
 * style=43 method=inline NPC.cs 21309-21861
 * style=44 method=inline NPC.cs 21861-22070
 * style=45 method=AI_045_Golem NPC.cs 22070-22073 / 12711-12920
 * style=46 method=inline NPC.cs 22073-22259
 * style=48 method=inline NPC.cs 22262-22469
 * style=47 method=AI_047_GolemFist NPC.cs 22259-22262 / 12493-12709
 * style=49 method=inline NPC.cs 22470-22519
 * style=50 method=inline NPC.cs 22520-22571
 * style=54 method=inline NPC.cs 23130-23377
 * style=55 method=inline NPC.cs 23377-23454
 * style=51 method=inline NPC.cs 22571-22883
 * style=52 method=inline NPC.cs 22883-23024
 * style=53 method=inline NPC.cs 23025-23130
 * style=56 method=inline NPC.cs 23454-23475
 * style=57 method=inline NPC.cs 23475-23732
 * style=58 method=inline NPC.cs 23732-23858
 * style=60 method=inline NPC.cs 23999-24254
 * style=61 method=inline NPC.cs 24254-24458
 * style=59 method=inline NPC.cs 23858-23999
 * style=62 method=inline NPC.cs 24458-24508
 * style=63 method=inline NPC.cs 24508-24551
 * style=64 method=inline NPC.cs 24551-24738
 * style=65 method=AI_065_Butterflies NPC.cs 24739-24740 / 33106-33302
 * style=66 method=inline NPC.cs 24741-24819
 * style=67 method=inline NPC.cs 24819-25046
 * style=68 method=inline NPC.cs 25046-25244
 * style=70 method=inline NPC.cs 25248-25314
 * style=69 method=AI_069_DukeFishron NPC.cs 25245-25247 / 36488-37312
 * style=71 method=inline NPC.cs 25314-25412
 * style=72 method=inline NPC.cs 25413-25431
 * style=74 method=inline NPC.cs 25536-25803
 * style=75 method=inline NPC.cs 25804-26299
 * style=76 method=inline NPC.cs 26299-26674
 * style=78 method=inline NPC.cs 27029-27464
 * style=77 method=inline NPC.cs 26674-27028
 * style=79 method=inline NPC.cs 27464-27814
 * style=80 method=inline NPC.cs 27815-27892
 * style=82 method=inline NPC.cs 28260-28371
 * style=83 method=inline NPC.cs 28371-28520
 * style=84 method=AI_084_LunaticCultist NPC.cs 28520-28522 / 48587-49453
 * style=81 method=inline NPC.cs 27892-28260
 * style=85 method=inline NPC.cs 28523-28759
 * style=86 method=inline NPC.cs 28759-28973
 * style=87 method=inline NPC.cs 28974-29271
 * style=88 method=inline NPC.cs 29271-29717
 * style=89 method=inline NPC.cs 29717-29752
 * style=90 method=inline NPC.cs 29752-29942
 * style=91 method=inline NPC.cs 29942-30103
 * style=92 method=inline NPC.cs 30103-30141
 * style=93 method=inline NPC.cs 30142-30239
 * style=94 method=inline NPC.cs 30240-30576
 * style=96 method=inline NPC.cs 30620-30657
 * style=97 method=inline NPC.cs 30658-30794
 * style=99 method=inline NPC.cs 31038-31097
 * style=100 method=inline NPC.cs 31097-31165
 * style=101 method=inline NPC.cs 31166-31238
 * style=102 method=inline NPC.cs 31238-31560
 * style=103 method=inline NPC.cs 31560-31709
 * style=105 method=inline NPC.cs 31712-31922
 * style=106 method=inline NPC.cs 31922-31987
 * style=107 method=AI_107_ImprovedWalkers NPC.cs 31989-31990 / 47347-48585
 * style=108 method=AI_108_DivingFlyer NPC.cs 31991-31993 / 49455-49798
 * style=109 method=AI_109_DarkMage NPC.cs 31994-31997 / 49800-50122
 * style=110 method=AI_110_Betsy NPC.cs 31997-31999 / 46511-46908
 * style=111 method=AI_111_DD2LightningBug NPC.cs 32001-32002 / 50124-50297
 * style=112 method=AI_112_FairyCritter NPC.cs 32004-32006 / 35917-36383
 * style=113 method=AI_113_WindyBalloon NPC.cs 32007-32009 / 35753-35915
 * style=114 method=AI_114_Dragonflies NPC.cs 32009-32012 / 35603-35751
 * style=115 method=AI_115_LadyBugs NPC.cs 32012-32015 / 35489-35601
 * style=116 method=AI_116_WaterStriders NPC.cs 32015-32018 / 35439-35487
 * style=117 method=AI_117_BloodNautilus NPC.cs 32018-32021 / 35087-35400
 * style=118 method=AI_118_Seahorses NPC.cs 32022-32023 / 35039-35085
 * style=119 method=AI_119_Dandelion NPC.cs 32025-32027 / 34965-35037
 * style=121 method=AI_121_QueenSlime NPC.cs 32031-32032 / 33374-33939
 * style=120 method=AI_120_HallowBoss NPC.cs 32028-32030 / 34066-34929
 * style=122 method=AI_122_PirateGhost NPC.cs 32033-32036 / 33059-33095
 * style=123 method=AI_123_Deerclops NPC.cs 32036-32038 / 32326-32937
 * style=125 method=AI_125_ClumsySlimeBalloon NPC.cs 32042-32044 / 32053-32157
 */

int tr_npc_style0_supported_type(int32_t type);

int tr_npc_ai_style_000(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_ai_style_001(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_ai_style_002(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_ai_style_003(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_ai_style_005(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_ai_style_006(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style4_supported_type(int32_t type);

int tr_npc_ai_style_004(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style4(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style7_supported_type(int32_t type);

int tr_npc_ai_style_007(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

/* Town NPC combat. hellstone/src/npc/town_attack.c. NPC.cs 40334-42150. */
int tr_npc_town_attack_supported_type(int32_t type);

/* Utils.PlotTileLine with DelegateMethods.SearchAvoidedByNPCs. Utils.cs 1334. */
int tr_npc_plot_tile_line_avoided(tr_tick_sim_t *sim, float sx, float sy,
                                  float ex, float ey, float width);

int tr_npc_ai_007_search_hostiles(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                  float danger_range, int32_t floor_x, int *flag13, int *flag14,
                                  int32_t *num11, int32_t *num12, int32_t *num13);

/* AI_007_TownEntities_GetWalkPrediction. ai_style_007.c. NPC.cs 42279. */
int tr_npc_ai_007_walk_prediction(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                  int32_t my_tile_x, int32_t home_floor_x,
                                  int can_breathe, int drowning,
                                  int32_t tile_x, int32_t tile_y,
                                  int *keepwalking, int *avoid_falling);

/* Utils.PlotTileLine(Top, Bottom, width, SearchAvoidedByNPCs). town_attack.c. */
int tr_npc_ai_007_plot_avoided(tr_tick_sim_t *sim, const tr_tick_npc_t *npc);

int tr_npc_ai_007_attack_state(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                               float num2, int flag13, int32_t num11,
                               int32_t num12, int32_t num13);

int tr_npc_ai_007_social_attack(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                int flag3, int flag13, int flag14,
                                int32_t sit_chance, int32_t num11,
                                int32_t num12, int32_t num13);

int tr_npc_style8_supported_type(int32_t type);

int tr_npc_ai_style_008(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style9_supported_type(int32_t type);

int tr_npc_ai_style_009(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style10_supported_type(int32_t type);

int tr_npc_ai_style_010(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style11_supported_type(int32_t type);

int tr_npc_ai_style_011(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style12_supported_type(int32_t type);

int tr_npc_ai_style_012(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style13_supported_type(int32_t type);

int tr_npc_ai_style_013(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style14_supported_type(int32_t type);

int tr_npc_ai_style_014(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style15_supported_type(int32_t type);

int tr_npc_ai_style_015(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style16_supported_type(int32_t type);

int tr_npc_ai_style_016(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style17_supported_type(int32_t type);

int tr_npc_ai_style_017(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style18_supported_type(int32_t type);

int tr_npc_ai_style_018(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style19_supported_type(int32_t type);

int tr_npc_ai_style_019(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style20_supported_type(int32_t type);

int tr_npc_ai_style_020(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style21_supported_type(int32_t type);

int tr_npc_ai_style_021(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style22_supported_type(int32_t type);

int tr_npc_ai_style_022(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style23_supported_type(int32_t type);

int tr_npc_ai_style_023(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style24_supported_type(int32_t type);

int tr_npc_ai_style_024(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style25_supported_type(int32_t type);

int tr_npc_ai_style_025(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style26_supported_type(int32_t type);

int tr_npc_ai_style_026(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style30_supported_type(int32_t type);

int tr_npc_ai_style_030(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style31_supported_type(int32_t type);

int tr_npc_ai_style_031(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style31(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style32_supported_type(int32_t type);

int tr_npc_ai_style_032(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style37_supported_type(int32_t type);

int tr_npc_ai_style_037(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style33_supported_type(int32_t type);

int tr_npc_ai_style_033(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style34_supported_type(int32_t type);

int tr_npc_ai_style_034(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style36_supported_type(int32_t type);

int tr_npc_ai_style_036(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style36(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style35_supported_type(int32_t type);

int tr_npc_ai_style_035(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style28_supported_type(int32_t type);

int tr_npc_ai_style_028(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style29_supported_type(int32_t type);

int tr_npc_ai_style_029(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style29(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style27_supported_type(int32_t type);

int tr_npc_ai_style_027(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style38_supported_type(int32_t type);

int tr_npc_ai_style_038(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style39_supported_type(int32_t type);

int tr_npc_ai_style_039(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style40_supported_type(int32_t type);

int tr_npc_ai_style_040(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style41_supported_type(int32_t type);

int tr_npc_ai_style_041(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style42_supported_type(int32_t type);

int tr_npc_ai_style_042(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style43_supported_type(int32_t type);

int tr_npc_ai_style_043(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style44_supported_type(int32_t type);

int tr_npc_ai_style_044(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style45_supported_type(int32_t type);

int tr_npc_ai_style_045(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style45(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style46_supported_type(int32_t type);
int tr_npc_ai_style_046(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style46(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style48_supported_type(int32_t type);
int tr_npc_ai_style_048(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style48(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style47_supported_type(int32_t type);
int tr_npc_ai_style_047(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style47(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style49_supported_type(int32_t type);

int tr_npc_ai_style_049(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style49(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style50_supported_type(int32_t type);

int tr_npc_ai_style_050(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style50(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style54_supported_type(int32_t type);

int tr_npc_ai_style_054(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style54(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style55_supported_type(int32_t type);

int tr_npc_ai_style_055(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style55(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style51_supported_type(int32_t type);

int tr_npc_ai_style_051(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style51(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style52_supported_type(int32_t type);

int tr_npc_ai_style_052(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style52(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style53_supported_type(int32_t type);

int tr_npc_ai_style_053(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style53(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style56_supported_type(int32_t type);

int tr_npc_ai_style_056(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style56(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style57_supported_type(int32_t type);

int tr_npc_ai_style_057(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style57(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style58_supported_type(int32_t type);

int tr_npc_ai_style_058(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style58(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style60_supported_type(int32_t type);

int tr_npc_ai_style_060(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style60(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style61_supported_type(int32_t type);

int tr_npc_ai_style_061(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style61(tr_tick_sim_t *sim, tr_tick_npc_t *npc);



int tr_npc_style59_supported_type(int32_t type);

int tr_npc_ai_style_059(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style59(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style62_supported_type(int32_t type);

int tr_npc_ai_style_062(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style62(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style63_supported_type(int32_t type);

int tr_npc_ai_style_063(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style63(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style64_supported_type(int32_t type);

int tr_npc_ai_style_064(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style64(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style65_supported_type(int32_t type);

int tr_npc_ai_style_065(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style66_supported_type(int32_t type);

int tr_npc_ai_style_066(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style66(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style67_supported_type(int32_t type);

int tr_npc_ai_style_067(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style67(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style68_supported_type(int32_t type);

int tr_npc_ai_style_068(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style68(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style70_supported_type(int32_t type);

int tr_npc_ai_style_070(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style70(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style69_supported_type(int32_t type);
int tr_npc_ai_style_069(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_find_frame_style69(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style71_supported_type(int32_t type);

int tr_npc_ai_style_071(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style71(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style72_supported_type(int32_t type);

int tr_npc_ai_style_072(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style72(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style73_supported_type(int32_t type);

int tr_npc_ai_style_073(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style73(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style74_supported_type(int32_t type);

int tr_npc_ai_style_074(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style74(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style75_supported_type(int32_t type);

int tr_npc_ai_style_075(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style75(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style76_supported_type(int32_t type);

int tr_npc_ai_style_076(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style76(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style78_supported_type(int32_t type);

int tr_npc_ai_style_078(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style78(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style77_supported_type(int32_t type);
/* MoonlordDeathDrama.ThrowPieces into the captured _pieces list. */
int tr_npc_moonlord_throw_pieces(tr_tick_sim_t *sim, float cx, float cy, int32_t seed);
/* MoonlordDeathDrama.Update, once per client frame (Main.cs 14750). */
int tr_moonlord_death_drama_update(tr_tick_sim_t *sim);

int tr_npc_ai_style_077(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style77(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style79_supported_type(int32_t type);

int tr_npc_ai_style_079(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style79(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style80_supported_type(int32_t type);

int tr_npc_ai_style_080(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style80(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style82_supported_type(int32_t type);

int tr_npc_ai_style_082(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style82(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style83_supported_type(int32_t type);

int tr_npc_ai_style_083(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style83(tr_tick_sim_t *sim, tr_tick_npc_t *npc);



int tr_npc_style84_supported_type(int32_t type);

int tr_npc_ai_style_084(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style84(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style81_supported_type(int32_t type);

int tr_npc_ai_style_081(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style81(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style85_supported_type(int32_t type);

int tr_npc_ai_style_085(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style85(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style86_supported_type(int32_t type);

int tr_npc_ai_style_086(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style86(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style87_supported_type(int32_t type);

int tr_npc_ai_style_087(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style87(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style88_supported_type(int32_t type);

int tr_npc_ai_style_088(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style88(tr_tick_sim_t *sim, tr_tick_npc_t *npc);




int tr_npc_style89_supported_type(int32_t type);

int tr_npc_ai_style_089(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style89(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style90_supported_type(int32_t type);

int tr_npc_ai_style_090(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style90(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style91_supported_type(int32_t type);

int tr_npc_ai_style_091(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style91(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style92_supported_type(int32_t type);

int tr_npc_ai_style_092(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style92(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style93_supported_type(int32_t type);

int tr_npc_ai_style_093(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style93(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style94_supported_type(int32_t type);

int tr_npc_ai_style_094(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style94(tr_tick_sim_t *sim, tr_tick_npc_t *npc);



int tr_npc_style95_supported_type(int32_t type);

int tr_npc_ai_style_095(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style95(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style96_supported_type(int32_t type);

int tr_npc_ai_style_096(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style96(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style97_supported_type(int32_t type);

int tr_npc_ai_style_097(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style97(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style99_supported_type(int32_t type);

int tr_npc_ai_style_099(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style99(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style100_supported_type(int32_t type);

int tr_npc_ai_style_100(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style100(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style101_supported_type(int32_t type);

int tr_npc_ai_style_101(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style101(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style102_supported_type(int32_t type);

int tr_npc_ai_style_102(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style102(tr_tick_sim_t *sim, tr_tick_npc_t *npc);


int tr_npc_style103_supported_type(int32_t type);

int tr_npc_ai_style_103(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style103(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style104_supported_type(int32_t type);

int tr_npc_ai_style_104(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style104(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style105_supported_type(int32_t type);

int tr_npc_ai_style_105(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style105(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style106_supported_type(int32_t type);

int tr_npc_ai_style_106(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style106(tr_tick_sim_t *sim, tr_tick_npc_t *npc);



int tr_npc_style107_supported_type(int32_t type);
/* DD2Event (ai_style_105.c). DD2Event.cs. */
int tr_dd2_get_invasion_status(tr_tick_sim_t *sim, int32_t *wave, int32_t *required,
                               int32_t *current, int in_check, int *victory);
void tr_dd2_report_loss(tr_tick_sim_t *sim);
int tr_dd2_stop_invasion(tr_tick_sim_t *sim, int win);
int tr_dd2_spawn_timer_tick(tr_tick_sim_t *sim);
int tr_dd2_update_time(tr_tick_sim_t *sim);
void tr_dd2_find_arena_hitbox(tr_tick_sim_t *sim);
void tr_dd2_clear_dead_goblin_spots(tr_tick_sim_t *sim);
int tr_dd2_announce_goblin_death(tr_tick_sim_t *sim, const tr_tick_npc_t *n);
int tr_dd2_should_drop_crystals(tr_tick_sim_t *sim, int *out);
int tr_dd2_can_raise_goblins_here(tr_tick_sim_t *sim, float x, float y);
int tr_dd2_raise_goblins(tr_tick_sim_t *sim, float sx, float sy);
int tr_dd2_drop_medals(tr_tick_sim_t *sim, int32_t n);
/* DD2Event.CheckProgress (loot.c). */
int tr_npc_dd2_check_progress(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
/* NPCUtils.TargetClosestOldOnesInvasion. NPCUtils.cs 224-232 (ai_style_107.c). */
int tr_npc_target_closest_old_ones(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int face);
/* Kobold blast dust and gores (ai_style_107.c). NPC.cs 47590-47624. */
int tr_npc_dd2_kobold_blast_visuals(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_ai_style_107(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style108_supported_type(int32_t type);

int tr_npc_ai_style_108(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style108(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style109_supported_type(int32_t type);

int tr_npc_ai_style_109(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style110_supported_type(int32_t type);

int tr_npc_ai_style_110(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style111_supported_type(int32_t type);

int tr_npc_ai_style_111(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style112_supported_type(int32_t type);

int tr_npc_ai_style_112(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style113_supported_type(int32_t type);

int tr_npc_ai_style_113(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style113(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style114_supported_type(int32_t type);

int tr_npc_ai_style_114(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style115_supported_type(int32_t type);

int tr_npc_ai_style_115(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style116_supported_type(int32_t type);

int tr_npc_ai_style_116(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style117_supported_type(int32_t type);

int tr_npc_ai_style_117(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style118_supported_type(int32_t type);

int tr_npc_ai_style_118(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style118(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style119_supported_type(int32_t type);

int tr_npc_ai_style_119(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style121_supported_type(int32_t type);

int tr_npc_ai_style_121(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style121(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
int tr_npc_style120_supported_type(int32_t type);
int tr_npc_ai_style_120(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style122_supported_type(int32_t type);

int tr_npc_ai_style_122(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style123_supported_type(int32_t type);

int tr_npc_ai_style_123(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style123(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_style125_supported_type(int32_t type);

int tr_npc_ai_style_125(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_find_frame_style125(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
/* NPC.SpawnStardustMark_StardustTower / _StardustWorm (critters lane). */
int tr_npc_stardust_mark(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int worm);
/* CultistRitual.CheckFloor(Center). CultistRitual.cs 74-100. */
int tr_npc_cultist_check_floor_at(tr_tick_sim_t *sim, float cx, float cy, int *ok);
/* NPC.GetTileCollisionParameters. NPC.cs 75682-75746 (npc_collision.c). */
void tr_npc_tile_collision_params(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                  tr_vec2_t *cpos, int32_t *cwidth, int32_t *cheight);

#endif
