#ifndef TERRARIA_PROJECTILE_PROJECTILE_AI_H
#define TERRARIA_PROJECTILE_PROJECTILE_AI_H

#include "terraria/tick_sim.h"

/*
 * VanillaAI dispatch for aiStyle 0 (no AI body).
 * Census / projectile_defaults.c types 0, 457, 458, 832, 874, 924, 925.
 * Projectile.VanillaAI (Projectile.cs 16716-28822) has no `aiStyle == 0`
 * arm; the if/else chain starts at 1 and ends at 195. Type 0 is None and
 * cannot spawn. Unknown types fail closed.
 */
int tr_projectile_ai_style_000(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 10 (falling sand / dungeon debris).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=10
 * method=AI_010. Projectile.cs 18120-18122 and body 41243-41434.
 */

int tr_projectile_ai_style_010(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_010_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 13 (ProjAIStyleID.Harpoon).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=13
 * method=inline. Projectile.cs 18312-18419 and OnTileCollide 14959-14983.
 * This lane names Harpoon (23), Golem Fist (262), Boxing Glove (271),
 * Chain Knife (273), and Chain Guillotines (481).
 */
int tr_projectile_ai_style_013(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 1 (ProjAIStyleID.Arrow).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=1
 * method=AI_001. Projectile.cs 16718-16719 and body 38211-41241.
 * This lane names wooden arrow (1) and musket ball (14).
 */
int tr_projectile_ai_style_001(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 2 (ProjAIStyleID.ThrownProjectile).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=2
 * method=inline. Projectile.cs 16721-17154.
 * This lane names Shuriken (3) and Throwing Knife (48).
 */
int tr_projectile_ai_style_002(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 3 (ProjAIStyleID.Boomerang).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=3
 * method=inline. Projectile.cs 17154-17593.
 * This lane names Wooden Boomerang (6), Enchanted Boomerang (19), and the
 * other census types that share the default outgoing timer and return.
 */
int tr_projectile_ai_style_003(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 4 (ProjAIStyleID.Vilethorn).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=4
 * method=inline. Projectile.cs 17594-17707.
 * This lane names Vilethorn (7, 8), Nettle Burst (150, 151, 152), and
 * Crystal Vile Shard (493, 494).
 */
int tr_projectile_ai_style_004(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 5 (ProjAIStyleID.FallingStar).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=5
 * method=inline. Projectile.cs 17707-17867.
 * This lane names Falling Star (12) and Starfury star (9).
 */
int tr_projectile_ai_style_005(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 6 (ProjAIStyleID.Powder).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=6
 * method=inline. Projectile.cs 17868-18027.
 * This lane names Purification Powder (10) and Vile Powder (11).
 */
int tr_projectile_ai_style_006(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 7 (ProjAIStyleID.Hook).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=7
 * method=AI_007_GrapplingHooks. Projectile.cs 18027-18029 and body
 * 36931-37241. This lane names Grappling Hook (13), Ivy Whip (32), Dual
 * Hook (73), and the other census hook types that share the same body.
 */
int tr_projectile_ai_style_007(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 12 (ProjAIStyleID.WaterStream).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=12
 * method=inline. Projectile.cs 18223-18311.
 * This lane names Water Stream (22), Golden Shower (280), Venom Stream (288).
 */
int tr_projectile_ai_style_012(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 14 (ProjAIStyleID.GroundProjectile).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=14
 * method=inline. Projectile.cs 18420-18853 and OnTileCollide 15022-15089.
 * This lane names Spiky Ball (24) and Glowstick (50).
 */
int tr_projectile_ai_style_014(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* Boulder of Earth 261 Kill dust. Projectile.cs 53982-53999. */
int tr_projectile_ai_style_014_kill_261(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* Projectile.CreateGroundExplosion. Projectile.cs 37705-37759 (ai_style_147.c). */
int tr_projectile_create_ground_explosion(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                                          float max_spread, int32_t fluff, int32_t dist_fluff,
                                          int32_t layer_start, int32_t layer_end,
                                          int32_t layer_jump);
int tr_projectile_ai_style_014_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 15 (ProjAIStyleID.Flail).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=15
 * method=AI_015_Flails. Projectile.cs 18854-18856, body 30990-31318,
 * HandleMovementCollision 30925-30981.
 * This lane names Ball O' Hurt (25), Blue Moon (26), Sunfury (35),
 * Dao of Pow (63), Flower Pow (154), Flairon (247), Solar Eruption (757),
 * and Cool Whip (947, 948).
 */
int tr_projectile_ai_style_015(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_015_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 8 (ProjAIStyleID.Bounce).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=8
 * method=inline. Projectile.cs 18031-18116 and OnTileCollide 14985-15014.
 * This lane names Ball of Fire (15) and Water Bolt (27).
 */
int tr_projectile_ai_style_008(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_008_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);
int tr_projectile_ai_style_008_on_tile_collide_502(tr_tick_sim_t *sim,
                                                   tr_tick_projectile_t *proj,
                                                   tr_tick_vec2_t last);
int tr_projectile_ai_style_008_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 9 (ProjAIStyleID.MagicMissile).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=9
 * method=AI_009_MagicMissiles. Projectile.cs 18116-18118 and body
 * 30525-30721. OnTileCollide 14922-14937. Kill 50966-51203.
 * This lane names Magic Missile (16), Flamelash (34), and Rainbow Rod (79).
 * Type 491 (Flying Knife) stays fail-closed on the old AI.
 */
int tr_projectile_ai_style_009(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_009_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);
/* ParticleOrchestrator.Spawn_RainbowRodHit RNG plus its 12 dust 267. */
int tr_projectile_rainbow_rod_hit(tr_tick_sim_t *sim, float px, float py, float mx, float my);
/* ParticleOrchestrator.Spawn_StardustPunch (623 hit, Projectile.cs 11604-11609). */
int tr_projectile_stardust_punch(tr_tick_sim_t *sim, float px, float py, float mx, float my);
int tr_projectile_ai_style_009_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 11 (ProjAIStyleID.FloatFollow).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=11
 * method=inline. Projectile.cs 18122-18223.
 * This lane names Shadow Orb (18) and Blue/Red/Green Fairy (72, 86, 87).
 */
int tr_projectile_ai_style_011(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 16 (ProjAIStyleID.Explosive).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=16
 * method=AI_016. Projectile.cs 18857-18859 and body 33572-34081.
 * This lane names Bomb (28), Dynamite (29), Grenade (30), Sticky Bomb (37).
 */
int tr_projectile_ai_style_016(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 17 (ProjAIStyleID.GraveMarker).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=17
 * method=inline. Projectile.cs 18859-18901 and OnTileCollide 14912-14917.
 * This lane names Tombstone (43) and the other grave markers 201-205,
 * 527-531.
 */
int tr_projectile_ai_style_017(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_017_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 18 (ProjAIStyleID.Sickle).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=18
 * method=inline. Projectile.cs 18903-18936.
 * This lane names Demon Scythe (44, 45), Ice Sickle (263), Death Sickle (274).
 */
int tr_projectile_ai_style_018(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 19 (ProjAIStyleID.Spear).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=19
 * method=AI_019_Spears. Projectile.cs 18936-18939 and body 32770-33011.
 * This lane names Spear (46), Trident (49), Dark Lance (64), and the other
 * census spear types. Unknown types fail closed.
 */
int tr_projectile_ai_style_019(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 20 (drills and chainsaws).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=20
 * method=inline. Projectile.cs 18939-19021.
 * This lane names Copper Drill (57), Mythril Drill / chainsaw (60),
 * Hamdrax (107), and the other census types that share the held-tool body.
 */
int tr_projectile_ai_style_020(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 21 (ProjAIStyleID.MusicNote).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=21
 * method=inline. Projectile.cs 19022-19036, OnTileCollide 14905-14910,
 * Kill 54717-54721.
 * This lane names Magical Harp notes 76, 77, and 78.
 */
int tr_projectile_ai_style_021(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_021_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);
int tr_projectile_style21_kill_visual(tr_tick_sim_t *sim,
                                      tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 22 (ProjAIStyleID.IceRod).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=22
 * method=inline. Projectile.cs 19038-19237.
 * This lane names IceBlock (80).
 */
int tr_projectile_ai_style_022(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 23 (ProjAIStyleID.Flames).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=23
 * method=inline. Projectile.cs 19239-19305.
 * This lane names Flamethrower flame (101) and Elf Melter flame (188).
 */
int tr_projectile_ai_style_023(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 24 (ProjAIStyleID.CrystalShard).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=24
 * method=inline. Projectile.cs 19305-19340 and OnTileCollide 14638-14643.
 * This lane names Crystal Shard (90) and Crystal Storm (94).
 */
int tr_projectile_ai_style_024(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_024_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 25 (ProjAIStyleID.Boulder).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=25
 * method=inline. Projectile.cs 19340-19441 and OnTileCollide 14766-14888.
 * This lane names Boulder (99), 655, 727, 1005, 1013, 1014, and 1021.
 */
int tr_projectile_ai_style_025(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_025_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 26 (ProjAIStyleID.Pet).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=26
 * method=AI_026. Projectile.cs 19442-19443 and body 41436-46524.
 * This lane names Bunny (111), Penguin (112), Turtle (127), Baby Eater (175).
 */
int tr_projectile_ai_style_026(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 27 (ProjAIStyleID.Beam).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=27
 * method=inline. Projectile.cs 19444-19549 and Kill 56910-56996.
 * This lane names Crystal Storm (114, 115), Light Beam (116, 132, 156),
 * Night Beam (157), and Chlorophyte Saber (173).
 */
int tr_projectile_ai_style_027(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_027_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 28 (cold bolts).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=28
 * method=inline. Projectile.cs 19549-19631.
 * This lane names types 118, 119, 128, 129, 177, 309, 359, 967.
 */
int tr_projectile_ai_style_028(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 29 (ProjAIStyleID.GemStaffBolt).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=29
 * method=inline. Projectile.cs 19631-19812 and Kill 54648-54658.
 * This lane names Amethyst Bolt (121) through Diamond Bolt (126).
 */
int tr_projectile_ai_style_029(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_029_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 30 (mushroom spores).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=30
 * method=inline. Projectile.cs 19812-19906 and Kill 53846-53854.
 * This lane names Mushroom Spore (131) and Flower Petal (335).
 */
int tr_projectile_ai_style_030(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_030_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 31 (ProjAIStyleID.ColorSpray).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=31
 * method=inline. Projectile.cs 19907-19996.
 * This lane names Pure Spray (145) through Crimson Spray (149).
 */
int tr_projectile_ai_style_031(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 32 (ProjAIStyleID.BeachBall).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=32
 * method=inline. Projectile.cs 19997-20095 and OnTileCollide 14569-14584.
 * This lane names Beach Ball (155).
 */
int tr_projectile_ai_style_032(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_032_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 33 (ProjAIStyleID.Flare).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=33
 * method=inline. Projectile.cs 20095-20178 and OnTileCollide 14585-14594.
 * This lane names Flare (163), Blue Flare (310), Spelunker Flare (1008),
 * Cursed Flare (1009), Rainbow Flare (1010), and Shimmer Flare (1011).
 */
int tr_projectile_ai_style_033(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_033_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);
/* Main.instance.SpelunkerProjectileHelper.OnPreUpdateAllProjectiles
 * (SpelunkerProjectileHelper.cs 15-22), from Main.PreUpdateAllProjectiles
 * (Main.cs 15068) before the projectile loop. */
int tr_projectile_spelunker_helper_pre_update(tr_tick_sim_t *sim);
/* AddSpotToCheck (SpelunkerProjectileHelper.cs 24-53), also from
 * Player.cs 41388 while a Spelunker Glowstick (3002) is held. */
int tr_projectile_spelunker_helper_add_spot(tr_tick_sim_t *sim, float center_x,
                                            float center_y);

/*
 * VanillaAI dispatch for aiStyle 34 (ProjAIStyleID.FireWork).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=34
 * method=inline. Projectile.cs 20179-20233 and Kill 55522-55904.
 * This lane names RocketFirework 167-170 and RocketFireworksBox 415-418.
 */
int tr_projectile_ai_style_034(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_034_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 35 (ProjAIStyleID.RopeCoil).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=35
 * method=inline. Projectile.cs 20233-20319 and Kill 54148-54248 / 57315-57356.
 * This lane names Rope Coil 171, Web Rope Coil 475, Silk Rope Coil 505,
 * and Vine Rope Coil 506.
 */
int tr_projectile_ai_style_035(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_035_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 36 (ProjAIStyleID.SmallFlying).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=36
 * method=inline. Projectile.cs 20320-20467 and Kill 53881 / 54087.
 * This lane names Bee (181), Wasp (189), Tiny Eater (307), Bat (316),
 * Giant Bee (566).
 */
int tr_projectile_ai_style_036(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_036_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 39 (chained chomper). Projectile.cs 20503-20706.
 * This lane names Piranha Gun (190).
 */
int tr_projectile_ai_style_039(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/* VanillaAI aiStyle 123 (Lunar Portal 641, Rainbow Crystal 643 sentries).
 * Projectile.cs 27207-27382; Kill 51788-51803. */
int tr_projectile_ai_style_140(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* Portal Gun (portal.c): 602 aiStyle 114, 601 TryPlacingPortal and Kill. */
int tr_projectile_ai_style_114(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_try_placing_portal(tr_tick_sim_t *sim, tr_tick_projectile_t *bolt, float vx,
                                     float vy);
int tr_projectile_kill_601(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* PortalHelper.TryGoingThroughPortals for an NPC. PortalHelper.cs 84-158. */
int tr_projectile_portal_try_npc(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
/* Player.TryPortalJumping. Player.cs 47255-47259. */
int tr_projectile_portal_try_player(tr_tick_sim_t *sim, tr_tick_player_t *p);
/* Projectile.CreateImpactExplosion (Projectile.cs 49994-50031) over the
 * tile rectangle [sx..ex] x [sy..ey]; ai_style_015.c. */
int tr_projectile_impact_explosion(tr_tick_sim_t *sim, int32_t mult, float ox, float oy,
                                   int32_t sx, int32_t sy, int32_t ex, int32_t ey, int32_t range,
                                   int *caused);
/* AI_141 Sleepy Octopod ground explosion 698. Projectile.cs 49977-49991. */
int tr_projectile_style141_supported_type(int32_t type);
int tr_projectile_ai_style_141(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* AI_142 (699) and AI_143 (700); SummonMonkGhast from the 699 hit. */
int tr_projectile_ai_style_142(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_summon_monk_ghast(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* AI_075 held-projectile helpers shared with AI_140. */
int tr_projectile_held_point(tr_tick_sim_t *sim, const tr_tick_player_t *pl, tr_tick_vec2_t *out);
float tr_projectile_wrap_angle(float angle);
tr_tick_vec2_t tr_projectile_mouse_world(const tr_tick_sim_t *sim, const tr_tick_player_t *pl);
int tr_projectile_ai_style_123(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_123_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* VanillaAI aiStyle 126 (geyser jet 654). Projectile.cs 28053-28219. */
int tr_projectile_ai_style_126(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* Rainbow Crystal blast 644 Kill: explosion dust and Damage. Projectile.cs 51864. */
int tr_projectile_ai_style_112_kill644(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/* Main.hslToRgb(hue, 1f, 0.5f) RGB. Main.cs 41242-41267. */
void tr_projectile_hsl_full_sat_half_lum(float hue, uint8_t *r, uint8_t *g, uint8_t *b);
void tr_projectile_hsl_to_rgb(float hue, float sat, float lum, uint8_t *r, uint8_t *g,
                              uint8_t *b);

/* ParticleOrchestrator Spawn_PrincessWeapon (RNG + dust). For callers
 * outside AI_186, e.g. Player.ItemCheck_ApplyUseStyle_Inner Player.cs 42231. */
int tr_projectile_spawn_princess_weapon(tr_tick_sim_t *sim, float x, float y, float mx,
                                        float my);

/* Projectile.FindTargetWithLineOfSight(800f). Projectile.cs 32574-32594. */
int tr_projectile_find_target_los(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                  int32_t *out);

/*
 * VanillaAI dispatch for aiStyle 40 (Leaf).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=40
 * method=inline. Projectile.cs 20707-20745 and Kill 54054-54058.
 * This lane names Leaf (206).
 */
int tr_projectile_ai_style_040(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_040_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 41 (ProjAIStyleID.FlowerPetal).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=41
 * method=inline. Projectile.cs 20745-20753.
 * This lane names Flower Petal (221).
 */
int tr_projectile_ai_style_041(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 42 (ProjAIStyleID.CrystalLeaf).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=42
 * method=inline. Projectile.cs 20753-20814.
 * This lane names Crystal Leaf (226). Shot type 227 is spawned through
 * NewProjectile; its AI is style 43.
 */
int tr_projectile_ai_style_042(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 43 (crystal leaf shot).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=43
 * method=inline. Projectile.cs 20816-20859 and Kill 54060-54068.
 * This lane names Crystal Leaf shot (227).
 */
int tr_projectile_ai_style_043(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_043_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 44 (short movers).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=44
 * method=inline. Projectile.cs 20860-20900, Kill 53187-53197 / 54007-54014.
 * This lane names Chlorophyte Orb 228, Chlorophyte Jackhammer 229, and 732.
 */
int tr_projectile_ai_style_044(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_044_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 45 (ProjAIStyleID.RainCloud).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=45
 * method=inline. Projectile.cs 20901-21026, Kill 54016-54075.
 * This lane names rain-cloud types 237, 238, 239, 243, 244, 245, 264.
 */
int tr_projectile_ai_style_045(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style45_kill_visuals(tr_tick_sim_t *sim,
                                       tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 46 (rainbow rod trail).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=46
 * method=inline. Projectile.cs 21027-21107.
 * This lane names Rainbow Front (250) and Rainbow Back (251).
 */
int tr_projectile_ai_style_046(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 48 (ProjAIStyleID.Ray).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=48
 * method=inline. Projectile.cs 21110-21205 and OnTileCollide 14736-14745.
 * This lane names Crystal Vile Shard (255), Heat Ray (260), Shadowbeam
 * hostile (290), Shadowbeam friendly (294), and Nebula Arcanum (433).
 */
int tr_projectile_ai_style_048(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_048_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 49 (ProjAIStyleID.ExplosiveBunny).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=49
 * method=inline. Projectile.cs 21206-21284 and OnTileCollide 14712-14734.
 * Kill 54886-54943. This lane names Explosive Bunny (281).
 */
int tr_projectile_ai_style_049(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_049_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 50 (inferno).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=50
 * method=inline. Projectile.cs 21284-21372 and Kill 53902-53908.
 * This lane names Inferno Fork bolt (291), Inferno Fork blast (292),
 * Inferno Bolt (295), and Inferno Blast (296).
 */
int tr_projectile_ai_style_050(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style50_kill_visuals(tr_tick_sim_t *sim,
                                       tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 51 (lost souls).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=51
 * method=inline. Projectile.cs 21372-21459.
 * This lane names Lost Soul 293 and Lost Soul 297.
 */
int tr_projectile_ai_style_051(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 52 (heal bolt).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=52
 * method=inline. Projectile.cs 21460-21513.
 * This lane names Spectre Heal (298) and Vampire Heal (305).
 */
int tr_projectile_ai_style_052(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 53 (frost hydra sentries).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=53
 * method=inline. Projectile.cs 21513-21725.
 * This lane names Frost Hydra (308), Houndius Shootius (377), and type 966.
 */
int tr_projectile_ai_style_053(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style53_kill_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 54 (raven minion).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=54
 * method=inline. Projectile.cs 21726-21897 and OnTileCollide 14401-14407.
 * This lane names Raven (317).
 */
int tr_projectile_ai_style_054(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_054_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 55 (ProjAIStyleID.FlamingJack).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=55
 * method=inline. Projectile.cs 21897-21961 and Kill 55210-55220.
 * This lane names Flaming Jack (321).
 */
int tr_projectile_ai_style_055(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_055_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 57 (ProjAIStyleID.NorthPoleSpear).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=57
 * method=inline. Projectile.cs 21978-22010 and Kill 53761-53771.
 * This lane names North Pole spear (343). Snowflake shards (344) are
 * spawned through Projectile.NewProjectile; they use aiStyle 1.
 */
int tr_projectile_ai_style_057(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_057_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 58 (ProjAIStyleID.Present).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=58
 * method=inline. Projectile.cs 22010-22036.
 * This lane names Present (351).
 */
int tr_projectile_ai_style_058(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 59 (Spectre Wrath bolt).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=59
 * method=inline. Projectile.cs 22036-22092.
 * This lane names Spectre Wrath (356).
 */
int tr_projectile_ai_style_059(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 61 (ProjAIStyleID.Bobber).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=61
 * method=AI_061_FishingBobber. Projectile.cs 22229-22230 and body
 * 37913-38078. OnTileCollide 15015-15020. Kill bobber tail 51702-51715.
 * This lane names Wooden Bobber (360) and the other census bobbers
 * 361-366, 381, 382, 760, 775, 986-993. Unknown types fail closed.
 */
int tr_projectile_ai_style_061(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_061_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 62 (ProjAIStyleID.Hornet).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=62
 * method=AI_062. Projectile.cs 22232-22233 and body 46537-47432.
 * This lane names Hornet 373, Imp 375, Tempest 407, UFO 423, Stardust Cell 613.
 */
int tr_projectile_ai_style_062(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 63 (ProjAIStyleID.BabySpider).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=63
 * method=inline. Projectile.cs 22235-22310, OnTileCollide 14460-14466,
 * Kill 54691-54699. This lane names Baby Spider 379.
 */
int tr_projectile_ai_style_063(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_063_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);
int tr_projectile_ai_style_063_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 64 (ProjAIStyleID.Nado).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=64
 * method=inline. Projectile.cs 22310-22409.
 * This lane names Sharknado (384) and Cthulhunado (386).
 */
int tr_projectile_ai_style_064(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 65 (ProjAIStyleID.SharknadoBolt).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=65
 * method=inline. Projectile.cs 22410-22472 and Kill 53466-53516.
 * This lane names Sharknado bolt (385).
 */
int tr_projectile_ai_style_065(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style65_kill_visuals(tr_tick_sim_t *sim,
                                       tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 67 (ProjAIStyleID.CommonFollow).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=67
 * method=AI_067_FreakingPirates. Projectile.cs 22936-22937 and body
 * 34997-36038. This lane names Pirate Minion 393, 394, and 395.
 */
int tr_projectile_ai_style_067(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 89 (Moon Lord's Eye). Census:
 * out/cs/tick/census-v1/ai_styles.json projectile style=89 method=inline.
 * Projectile.cs 24749-24848. This lane names Moon Lord's Eye 490.
 */
int tr_projectile_ai_style_089(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 68 (ProjAIStyleID.MolotovCocktail).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=68
 * method=inline. Projectile.cs 22938-23004, OnTileCollide 15110-15115,
 * Kill 51682-51700 / 53566-53596.
 * This lane names Molotov Cocktail (399) and type 669.
 */
int tr_projectile_ai_style_068(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_068_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 70 (ProjAIStyleID.FlaironBubble).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=70
 * method=inline. Projectile.cs 23063-23106 and Kill 52555-52573.
 * This lane names Flairon Bubble (405).
 */
int tr_projectile_ai_style_070(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_070_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 71 (ProjAIStyleID.Typhoon).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=71
 * method=inline. Projectile.cs 23106-23200 and OnTileCollide 14503-14508.
 * This lane names Typhoon (409).
 */
int tr_projectile_ai_style_071(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_071_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 72 (ProjAIStyleID.Bubble).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=72
 * method=inline. Projectile.cs 23200-23222 and Kill 52624-52643.
 * This lane names Bubble (410).
 */
int tr_projectile_ai_style_072(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_072_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 75 (ProjAIStyleID.HeldProjectile).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=75
 * method=AI_075. Projectile.cs 23365-23366 and body 47434-48510.
 * Census types: 439, 445, 460, 595, 600, 611, 615, 630, 633, 705, 714, 735, 927.
 */
int tr_projectile_ai_style_075(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 76 (Scutlix / Drill crosshair).
 * Census ai_styles.json projectile style=76 method=inline.
 * Projectile.cs 23367-23410. This lane names Crosshair (441) and
 * DrillCrosshair (453).
 */
int tr_projectile_ai_style_076(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 77 (Electrosphere).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=77
 * method=inline. Projectile.cs 23410-23493.
 * This lane names Electrosphere (443).
 */
int tr_projectile_ai_style_077(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 78 (ProjAIStyleID.Xenopopper).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=78
 * method=inline. Projectile.cs 23494-23516, OnTileCollide 14350-14358,
 * Kill 53106-53125. This lane names Xenopopper (444).
 */
int tr_projectile_ai_style_078(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 69 Flairon 404. Projectile.cs 23005-23056. */
int tr_projectile_style69_supported_type(int32_t type);
/* aiStyle 115 Terrarian beam 604. Projectile.cs 26724-26741. */
int tr_projectile_style115_supported_type(int32_t type);
int tr_projectile_ai_style_115(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 60 Water Gun 358 / Slime Gun 406. Projectile.cs 22093-22227. */
int tr_projectile_style60_supported_type(int32_t type);
int tr_projectile_ai_style_060(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style60_kill_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_069(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 129 Spirit Flame 659. Projectile.cs 28381-28467. */
int tr_projectile_style129_supported_type(int32_t type);
int tr_projectile_ai_style_129(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 79 Martian Saucer deathray 447. Projectile.cs 23517-23590. */
int tr_projectile_style79_supported_type(int32_t type);
int tr_projectile_ai_style_079(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_078_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);
int tr_projectile_ai_style_078_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 80 (Martian rocket).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=80
 * method=inline. Projectile.cs 23591-23674 and Kill 53313-53343.
 * This lane names Martian Rocket (448).
 */
int tr_projectile_ai_style_080(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_080_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 84 (ProjAIStyleID.ThickLaser).
 * Census ai_styles.json projectile style=84 method=inline.
 * Projectile.cs 23963-24321. This lane names Charged Blaster laser (461),
 * Stardust Cell laser (537), Last Prism laser (632), and Lunar Portal
 * laser (642). Moon Lord death ray (455) is supported when NPC 396/400
 * is the ai[1] parent.
 */
int tr_projectile_ai_style_084(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 86 (Ice Mist).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=86
 * method=inline. Projectile.cs 24374-24437.
 * This lane names Ice Mist (464).
 */
int tr_projectile_ai_style_086(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 87 (ProjAIStyleID.CursedFlameWall).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=87
 * method=inline. Projectile.cs 24438-24467.
 * This lane names Clinger Staff wall (482).
 */
int tr_projectile_ai_style_087(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 91 (ProjAIStyleID.ShadowFlame).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=91
 * method=inline. Projectile.cs 24951-24990.
 * This lane names Shadowflame (496). Unknown types fail closed.
 */
int tr_projectile_ai_style_091(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 73 (firework fountain).
 * Census: projectile_defaults.aiStyle types 419, 420, 421, 422.
 * method=inline. Projectile.cs 23223-23356. Kill has no type-local arm.
 */
int tr_projectile_ai_style_073(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 92 (toxic cloud / gas trap).
 * Census: projectile_defaults.aiStyle types 511, 512, 513, 1007.
 * method=inline. Projectile.cs 24991-25103.
 */
int tr_projectile_ai_style_092(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 117 (daybreak / solar explosion /
 * stardust cell / helfire). Census types 608, 612, 624, 953.
 * method=inline. Projectile.cs 26762-26918 and Kill type 608 at 51885.
 */
int tr_projectile_ai_style_117(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_117_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 144 (DD2 pets).
 * Census: projectile_defaults.aiStyle types 701, 702, 703, 764.
 * method=AI_144_DD2Pet. Projectile.cs 28666-28667 and body 50303-50470.
 */
int tr_projectile_ai_style_144(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 93 (Nail).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=93
 * method=inline. Projectile.cs 25103-25156, OnTileCollide 14700-14710,
 * Kill 55396-55429. This lane names Nail (514).
 */
int tr_projectile_ai_style_093(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_093_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);
int tr_projectile_ai_style_093_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 95 (ProjAIStyleID.ToxicBubble).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=95
 * method=inline. Projectile.cs 25224-25255 and Kill 52967-52978.
 * This lane names Toxic Bubble (523).
 */
int tr_projectile_ai_style_094(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_095(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_095_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 96 (ProjAIStyleID.IchorSplash).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=96
 * method=inline. Projectile.cs 25256-25280 and OnTileCollide 14692-14699.
 * This lane names Ichor Splash (524).
 */
int tr_projectile_ai_style_096(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_096_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 99 (ProjAIStyleID.Yoyo).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=99
 * method=AI_099_2. Projectile.cs 25383-25384 and body 48749-48997.
 * Counterweights 556-561 dispatch to AI_099_1 (48512) and fail closed.
 * This lane names Wood Yoyo (541) and Rally (548); other AI_099_2 census
 * types share the same body and are registered.
 */
int tr_projectile_ai_style_099(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_099_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 100 (ProjAIStyleID.MedusaRay).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=100
 * method=AI_100_Medusa. Projectile.cs 25386-25387 and body 31583-31709.
 * This lane names Medusa Head (535). Child ray 536 is aiStyle 101.
 */
int tr_projectile_ai_style_100(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 113 (ProjAIStyleID.StickProjectile).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=113
 * method=inline. Projectile.cs 26543-26685 and Kill 53626-53662 / 51855-51862.
 * This lane names Bone Javelin (598), Bone Thrower javelin (614), Daybreak
 * (636), 971, and 975.
 */
int tr_projectile_ai_style_113(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_113_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 111 (ProjAIStyleID.DryadWard).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=111
 * method=AI_111_DryadsWard. Projectile.cs 26320-26321 and body 29011-29098.
 * This lane names DryadsWardCircle (586).
 */
int tr_projectile_ai_style_111(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 109: Mechanic wrench 582 (critters lane). */
int tr_projectile_style109_supported_type(int32_t type);
int tr_projectile_ai_style_109(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 110: Nurse heal bolt 584 (critters lane). */
int tr_projectile_style110_supported_type(int32_t type);
int tr_projectile_ai_style_110(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 127 sandnado 657 and 128 Sand Elemental marker 658 (critters lane). */
int tr_projectile_style127_supported_type(int32_t type);
int tr_projectile_style128_supported_type(int32_t type);
int tr_projectile_ai_style_127(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_128(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 120 (ProjAIStyleID.StardustGuardian).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=120
 * method=AI_120_StardustGuardian. Projectile.cs 27138-27140 and body
 * 31711-31983, FindTarget 31985-31999.
 * This lane names Stardust Guardian (623). Unknown types fail closed.
 */
int tr_projectile_ai_style_120(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 121 (ProjAIStyleID.StardustDragon).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=121
 * method=AI_121_StardustDragon. Projectile.cs 27142-27143 and body
 * 30196-30418. This lane names Stardust Dragon head/body/tail 625-628.
 */
int tr_projectile_ai_style_121(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 124 (ProjAIStyleID.FloatInFrontPet).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=124
 * method=inline. Projectile.cs 27382-27937.
 * This lane names types 650, 882, 888, 895, 896, 898, 957.
 */
int tr_projectile_ai_style_124(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* Grand Design wire kite (651). Projectile.cs 27938-28050. */
/* AI_150 golf club helper (722). Projectile.cs 36790. */
/* AI_019_Spears_GetExtensionHitbox. Projectile.cs 33013. 1 with the box, else 0. */
int tr_projectile_spear_extension_hitbox(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                                         int32_t *rx, int32_t *ry, int32_t *rw, int32_t *rh);
int tr_projectile_ai_style_101(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_047(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_150(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* Magic Lantern 492. Projectile.cs 24849-24940. */
int tr_projectile_ai_style_090(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* Boss summon portal 490. Projectile.cs 24749-24857. */
int tr_projectile_ai_style_089(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_125(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 130 (ProjAIStyleID.DD2FlameBurst).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=130
 * method=AI_130_FlameBurstTower. Projectile.cs 28477-28478 and body
 * 48999-49201. FindTarget at 49203-49237.
 * This lane names Flameburst Rod (663), Cane (665), and Staff (667).
 */
int tr_projectile_ai_style_130(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 131 (DD2 FlameBurst shot).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=131
 * method=AI_131_FlameBurstShot. Projectile.cs 28480-28482 and body
 * 49277-49313. Kill explosion 51541-51623.
 * This lane names Flameburst T1/T2/T3 shots 664, 666, and 668.
 */
int tr_projectile_ai_style_131(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_131_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 134 (ProjAIStyleID.DD2Ballista).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=134
 * method=AI_134_Ballista. Projectile.cs 28635-28637 and body 49315-49411.
 * This lane names Ballista Rod (677), Ballista Cane (678), and Ballista
 * Staff (679). The bolt is type 680.
 */
/* new Projectile() field initializers (ignoreErrors catch). projectile_update.c. */
void tr_projectile_construct_new(tr_tick_projectile_t *p);
/* aiStyle 132 Old One's Army defeat scene (672). ai_style_132.c. */
int tr_projectile_style132_supported_type(int32_t type);
int tr_projectile_ai_style_132(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 133 Dark Mage spell marks (673, 674). ai_style_133.c. */
int tr_projectile_style133_supported_type(int32_t type);
int tr_projectile_ai_style_133(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_146(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_134(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 135 (AI_135_OgreStomp). Projectile.cs 28638-28640
 * and body 49428-49526. Critters lane: type 922 (Queen Slime
 * stomp) only.
 */
int tr_projectile_style135_supported_type(int32_t type);
/* aiStyle 98, tablet spark 526. Projectile.cs 25360-25378 (critters lane). */
int tr_projectile_style098_supported_type(int32_t type);
int tr_projectile_ai_style_098(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 82 Phantasmal Eye 452 (critters lane). */
int tr_projectile_style082_supported_type(int32_t type);
/* The 619/620 / 521/522 shard dust burst (Projectile.cs 52112-52153), shared
 * by the 618 Kill (ai_style_029.c). */
int tr_projectile_style29_shard_burst(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t dtype,
                                      int big);
/* aiStyle 118 / 119, Nebula Arcanum 617 and its bolt 618 (ai_style_118.c). */
int tr_projectile_style118_supported_type(int32_t type);
int tr_projectile_ai_style_118(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_118_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 97, Money Trough 525 (ai_style_097.c). */
int tr_projectile_style097_supported_type(int32_t type);
int tr_projectile_ai_style_097(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 81, Influx Waver blade 451 (ai_style_081.c). */
int tr_projectile_style081_supported_type(int32_t type);
int tr_projectile_ai_style_081(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_082(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_082_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 83 Phantasmal Sphere 454 (critters lane). */
int tr_projectile_style083_supported_type(int32_t type);
int tr_projectile_ai_style_083(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_083_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 85 Moon Leech tongue 456 (critters lane). */
int tr_projectile_style085_supported_type(int32_t type);
int tr_projectile_ai_style_085(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 122: lunar shield drain 629 (critters lane), Phantasm arrow 631. */
int tr_projectile_style122_supported_type(int32_t type);
int tr_projectile_ai_style_122(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_122_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 103 stardust marks (critters lane). */
int tr_projectile_style103_supported_type(int32_t type);
int tr_projectile_ai_style_103(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/* aiStyle 107 homing spheres (critters lane). */
int tr_projectile_style107_supported_type(int32_t type);
int tr_projectile_ai_style_107(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_135(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/* aiStyle 194 Headless Horseman's pumpkin (1001). ai_style_194.c. */
int tr_projectile_style194_supported_type(int32_t type);
int tr_projectile_ai_style_194(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/* aiStyle 56 Pumpking's flaming scythe (329). ai_style_056.c. */
int tr_projectile_style56_supported_type(int32_t type);
int tr_projectile_ai_style_056(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/* aiStyle 136 Betsy's flame breath (687). ai_style_136.c. */
int tr_projectile_style136_supported_type(int32_t type);
int tr_projectile_ai_style_136(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 139 (ProjAIStyleID.DD2ExplosiveTrapExplosion).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=139
 * method=AI_139_ExplosiveTrapExplosion. Projectile.cs 28650-28653 and
 * body 49780-49801. This lane names Explosive Trap explosions 694, 695,
 * and 696.
 */
int tr_projectile_ai_style_139(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 159 (ProjAIStyleID.PaperPlane).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=159
 * method=AI_159_PaperAirplanes. Projectile.cs 28711-28712 and body
 * 34651-34704. This lane names Paper Airplane (761) and White Paper
 * Airplane (762).
 */
int tr_projectile_ai_style_159(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 160 (ProjAIStyleID.Kite).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=160
 * method=AI_160_Kites. Projectile.cs 28714-28716 and body 34469-34649.
 * This lane names kites 766-771, 822-824, 826-830, 838-840, 843-846,
 * 850, 852-853.
 */
int tr_projectile_ai_style_160(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 149 (ProjAIStyleID.GolfBall).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=149
 * method=AI_149_GolfBall. Projectile.cs 28680-28682 and body 15160-15195.
 * This lane names Golf Ball 721 and dyed balls 739-752.
 */
int tr_projectile_ai_style_149(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 145 (ProjAIStyleID.WisdomWhirlwind).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=145
 * method=AI_145_BookStaffStorm. Projectile.cs 28669-28670 and body
 * 50472-50595. Kill sound stop at 51356-51361.
 * This lane names Book Staff whirlwind (704).
 */
int tr_projectile_ai_style_145(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 155 (ProjAIStyleID.SnakeCoil).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=155
 * method=AI_155_MysticSnakeCoil. Projectile.cs 28698-28700 and body
 * 36530-36680. This lane names Mystic Snake Coil (754).
 */
int tr_projectile_ai_style_155(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 161 (ProjAIStyleID.ShortSword).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=161
 * method=AI_161_RapierStabs. Projectile.cs 28716-28718 and body 34144-34157.
 * This lane names Copper Shortsword (802), Terragrim (842), and ore
 * shortswords 938-945.
 */
int tr_projectile_ai_style_161(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 137 (Lightning Aura).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=137
 * method=AI_137_LightningAura. Projectile.cs 28644-28646 and body
 * 49591-49718. This lane names types 688, 689, and 690.
 */
int tr_projectile_ai_style_137(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 138 (explosive trap sentries).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=138
 * method=AI_138_ExplosiveTrap. Projectile.cs 28647-28649 and body
 * 49720-49766. OnTileCollide 14190-14193.
 * This lane names Explosive Trap 691, 692, and 693. Explosions 694/695/696
 * are spawned through NewProjectile. Unknown types fail closed.
 */
int tr_projectile_ai_style_138(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_138_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 157 (ProjAIStyleID.SharpTears).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=157
 * method=AI_157_SharpTears. Projectile.cs 28704-28706 and body 36040-36118.
 * Kill dust 50859-50877. This lane names Blood Thorn (756) and Deerclops
 * ice spike (961).
 */
int tr_projectile_ai_style_157(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_157_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 163 (ProjAIStyleID.Chum).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=163
 * method=AI_163_Chum. Projectile.cs 28722-28724 and body 37767-37867.
 * This lane names Chum Bucket (820).
 */
int tr_projectile_ai_style_163(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 147 (CelebrationMk2Shots).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=147
 * method=AI_147_Celeb2Rocket. Projectile.cs 28674-28676 and body
 * 37243-37416. Kill 53344-53354. Explosion 37447-37702.
 * This lane names Celebration Mk2 rockets 715, 716, 717, and 718.
 */
int tr_projectile_ai_style_147(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_147_explosion(tr_tick_sim_t *sim,
                                         tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 148 (star spawner).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=148
 * method=AI_148_StarSpawner. Projectile.cs 28677-28679 and body 37418-37445.
 * This lane names FallingStarAnimation (720).
 */
int tr_projectile_ai_style_148(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 153 (ProjAIStyleID.ToiletEffect).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=153
 * method=AI_153_ToiletPop. Projectile.cs 28692-28694 and body 36753-36788.
 * This lane names ToiletEffect (733).
 */
int tr_projectile_ai_style_153(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 189 (Volcano).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=189
 * method=AI_189_Volcano. Projectile.cs 28800-28802 and body 29755-29821.
 * This lane names Volcano eruption (978).
 */
int tr_projectile_ai_style_189(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 194 (HorsemanPumpkin).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=194
 * method=AI_194_HorsemanPumpkin. Projectile.cs 28816-28818 and body
 * 29145-29181. This lane names Horseman's Blade pumpkin (1001).
 */
int tr_projectile_ai_style_194(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 151 (ProjAIStyleID.SuperStar).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=151
 * method=AI_151_SuperStar. Projectile.cs 28687-28689 and body 16433-16466.
 * Kill 54442-54462. This lane names Empress star (728). Only 728.
 */
int tr_projectile_ai_style_151(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_151_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 152 (ProjAIStyleID.SuperStarBeam).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=152
 * method=AI_152_SuperStarSlash. Projectile.cs 28690-28691 and body
 * 16509-16591. Kill 54463-54469.
 * This lane names Super Star Cannon beam (729). Types 976 and 977 fail
 * closed.
 */
int tr_projectile_ai_style_152(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_152_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 154 (ProjAIStyleID.VoidBag).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=154
 * method=AI_154_VoidLens. Projectile.cs 28695-28698 and body 36716-36751.
 * This lane names Void Lens / Void Bag portal (734).
 */
int tr_projectile_ai_style_154(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 167 (Stellar Tune / SparkleGuitar).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=167
 * method=AI_167_SparkleGuitar. Projectile.cs 28734-28736 and body
 * 33330-33350. Kill 51315-51345. This lane names type 856.
 */
int tr_projectile_ai_style_167(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_167_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 175 (ProjAIStyleID.TitaniumShard).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=175
 * method=AI_175_TitaniumStormShards. Projectile.cs 28758-28760 and body
 * 32295-32319. This lane names Titanium Storm shard (908).
 */
int tr_projectile_ai_style_175(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 178 (FireCracker).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=178
 * method=AI_178_FireExplosion. Projectile.cs 28768-28770 and body
 * 32246-32293. This lane names Firecracker whip explosion (918).
 */
int tr_projectile_ai_style_178(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 179 (ProjAIStyleID.EtherealLance).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=179
 * method=AI_179_FairyQueenLance. Projectile.cs 28770-28772 and body
 * 32043-32066. This lane names Fairy Queen lance (919).
 */
int tr_projectile_ai_style_179(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 180 (FairyQueenSunDance).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=180
 * method=AI_180_FairyQueenSunDance. Projectile.cs 28773-28776 and body
 * 32001-32041. This lane names Sun Dance beam (923).
 */
int tr_projectile_ai_style_180(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 166 (ProjAIStyleID.ReleasedProjectile).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=166
 * method=AI_166_Dove. Projectile.cs 28731-28733 and body 34083-34141.
 * This lane names Released Dove (851) and Released Lavafly (855).
 */
int tr_projectile_ai_style_166(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 176 (ProjAIStyleID.Reaping).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=176
 * method=AI_176_EdgyLightning. Projectile.cs 28762-28763 and body
 * 32068-32101. This lane names Reaping (916).
 */
int tr_projectile_ai_style_176(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 181 (TwilightLance).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=181
 * method=AI_181_FairyQueenRangedItemShot. Projectile.cs 28776-28778 and
 * body 30509-30523. Kill 50888-50925. This lane names Twilight Lance (932).
 */
int tr_projectile_ai_style_181(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_181_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 185 (ProjAIStyleID.LifeDrain).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=185
 * method=AI_185_LifeDrain. Projectile.cs 28788-28790 and body 30024-30053.
 * This lane names Life Drain beam (476).
 */
int tr_projectile_ai_style_185(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 186 (PrincessWeapon).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=186
 * method=AI_186_PrincessWeapon. Projectile.cs 28791-28793 and body
 * 30055-30163. This lane names Resonance Scepter bolt (950).
 */
int tr_projectile_ai_style_186(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 177 (IceWhipSlicer).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=177
 * method=AI_177_IceWhipSlicer. Projectile.cs 28765-28766 and body
 * 32122-32244. This lane names Cool Whip snowflake (917) and type 969.
 * Type 969 branches stay fail-closed.
 */
int tr_projectile_ai_style_177(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 184 (ProjAIStyleID.TorchGod).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=184
 * method=AI_184_BadTorchLuck. Projectile.cs 28786-28788 and body
 * 30165-30194. Kill 50785-50801. This lane names Torch God flame (949).
 */
int tr_projectile_ai_style_184(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_184_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 169 (ProjAIStyleID.EnchantedDagger).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=169
 * method=AI_169_Smolstars. Projectile.cs 28740-28742 and body 32646-32768.
 * This lane names Enchanted Dagger / Smolstar (864).
 */
int tr_projectile_ai_style_169(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 172 (ProjAIStyleID.SplitShotCore).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=172
 * method=AI_172_HallowBossRainbowPelletStorm. Projectile.cs 28749-28751
 * and body 32516-32547. This lane names HallowBossSplitShotCore (871).
 */
int tr_projectile_ai_style_172(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 173 (HallowBossRainbowTrail).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=173
 * method=AI_173_HallowBossRainbowTrail. Projectile.cs 28752-28755 and
 * body 32394-32404. This lane names Everlasting Rainbow (872).
 */
int tr_projectile_ai_style_173(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 188 (LightsBane).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=188
 * method=AI_188_LightsBane. Projectile.cs 28797-28799 and body 29724-29753.
 * This lane names Light's Bane swing (974).
 */
int tr_projectile_ai_style_188(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 192 (JuminoAnimation).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=192
 * method=AI_192_JuminoAnimation. Projectile.cs 28809-28812 and body
 * 29333-29444. This lane names Jumino (995).
 */
int tr_projectile_ai_style_192(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 171 (HallowBossRainbowStreak).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=171
 * method=AI_171_HallowBossRainbowStreak. Projectile.cs 28746-28748 and
 * body 32416-32504. Kill 50926-50964 / 51205-51232.
 * This lane names Empress rainbow streak (873) and Nightglow (931).
 */
int tr_projectile_ai_style_171(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_171_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 193 (Flamethrower).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=193
 * method=AI_193_Flamethrower. Projectile.cs 28812-28814 and body
 * 29183-29232. This lane names Flamethrower flame (85).
 */
int tr_projectile_ai_style_193(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
/*
 * VanillaAI dispatch for aiStyle 195 (ProjAIStyleID.JimsDrone).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=195
 * method=AI_195_JimsDrone. Projectile.cs 28819-28820 and body 28824-28955.
 * This lane names Jim's Drone (1020).
 */
int tr_projectile_ai_style_195(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style195_fall_through_platforms(float rotation);

/*
 * VanillaAI dispatch for aiStyle 174 (ProjAIStyleID.WormPet).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=174
 * method=AI_174_MultisegmentPet. Projectile.cs 28756-28758 and body
 * 32321-32392. This lane names Eater of Worlds pet (883), Destroyer pet
 * (887), and Lunatic Cultist pet (893).
 */
int tr_projectile_ai_style_174(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 156 (ProjAIStyleID.BatOfLight / Terraprisma).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=156
 * method=AI_156_BatOfLight. Projectile.cs 28703 and body 36137-36528.
 * This lane names Terraprisma (755). Type 946 stays fail-closed.
 */
int tr_projectile_ai_style_156(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 158 (ProjAIStyleID.Finch).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=158
 * method=AI_158_BabyBird. Projectile.cs 28708-28709 and body 34706-34847.
 * This lane names Baby Finch (759).
 */
int tr_projectile_ai_style_158(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 164 (ProjAIStyleID.DesertTigerBall).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=164
 * method=AI_164_StormTigerGem. Projectile.cs 28725-28727 and body
 * 33352-33393. This lane names Storm Tiger Gem (831) and Abigail (970).
 */
int tr_projectile_ai_style_164(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 162 (ProjAIStyleID.TigerPounce).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=162
 * method=AI_162_TigerPounce. Projectile.cs 28719-28721 and body 33446-33507.
 * This lane names WhiteTigerPounce (818).
 */
int tr_projectile_ai_style_162(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 168 (ProjAIStyleID.FirstFractal).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=168
 * method=AI_168_FirstFractal. Projectile.cs 28737-28739 and body
 * 33297-33328. This lane names First Fractal (857).
 */
int tr_projectile_ai_style_168(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 183 (ProjAIStyleID.ZoologistStike).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=183
 * method=AI_183_ZoologistStrike. Projectile.cs 28782-28785 and body
 * 30431-30442. This lane names ZoologistStrikeGreen (880) and
 * ZoologistStrikeRed (929).
 */
int tr_projectile_ai_style_183(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 187 (ShadowHand).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=187
 * method=AI_187_ShadowHand. Projectile.cs 28794-28796 and body
 * 29907-29984. This lane names Insanity Shadow (964) and hostile
 * Shadow Hand (965). Unknown types fail closed.
 */
int tr_projectile_ai_style_187(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 190 (Night's Edge swing).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=190
 * method=AI_190_NightsEdge. Projectile.cs 28803-28806 and body
 * 29600-29721. This lane names Night's Edge (972) and Terra Blade (982).
 * Types 983, 984, and 997 stay fail-closed.
 */
int tr_projectile_ai_style_190(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 191 (True Night's Edge swing).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=191
 * method=AI_191_TrueNightsEdge. Projectile.cs 28807-28809 and body
 * 29446-29598. This lane names True Night's Edge (973) and Terra Blade
 * shot (985).
 */
int tr_projectile_ai_style_191(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

int tr_projectile_ai_style_191_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 182 (Zenith / FinalFractal).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=182
 * method=AI_182_FinalFractal. Projectile.cs 28779-28782 and body
 * 30444-30507. This lane names FinalFractal (933).
 */
int tr_projectile_ai_style_182(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 165 (whips).
 * Census: ProjectileID.Sets.IsAWhip; DefaultToWhip Projectile.cs 9089-9105.
 * method=AI_165_Whip. Projectile.cs 28729-28730 and body 34159-34368.
 * FillWhipControlPoints 34370-34420, GetWhipSettings 34422-34426.
 * This lane names Leather Whip (841), Firecracker (847), Cool Whip (848),
 * Durendal (849), Snapthorn (912), Kaleidoscope (913), Spinal Tap (914),
 * Morning Star (915), and Dark Harvest (952).
 */
int tr_projectile_ai_style_165(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style165_fill_whip_control_points(tr_tick_sim_t *sim,
                                                    tr_tick_projectile_t *proj,
                                                    tr_tick_vec2_t *out_pts,
                                                    int32_t cap, int32_t *out_n);

/*
 * VanillaAI dispatch for aiStyle 170 (ProjAIStyleID.FairyGlowStick).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=170
 * method=AI_170_FairyGlowstick. Projectile.cs 28744-28746 and body
 * 32596-32644. Type 870 SetDefaults as aiStyle 14 and switches at
 * Projectile.cs 18421-18422. OnTileCollide 15050-15054 and 15116-15121.
 * This lane names Fairy Glowstick (870). Unknown types fail closed.
 */
int tr_projectile_ai_style_170(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_170_from_style14(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj);
int tr_projectile_ai_style_170_style14_on_tile_collide(tr_tick_sim_t *sim,
                                                       tr_tick_projectile_t *proj,
                                                       tr_tick_vec2_t last);
int tr_projectile_ai_style_170_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);

/*
 * VanillaAI dispatch for aiStyle 66 (Optic Staff twins / Deadly Sphere).
 * Census: Retanimini 387, Spazmamini 388, DeadlySphere 533.
 * Oracle: Projectile.cs 22473-22935 and AI_066_TryInterceptingTarget
 * 29823-29854.
 */
int tr_projectile_ai_style_066(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 88 (cultist / vortex lightning).
 * Census: CultistBossLightningOrb 465, CultistBossLightningOrbArc 466,
 * VortexLightning 580. Oracle: Projectile.cs 24468-24747.
 */
int tr_projectile_ai_style_088(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_ai_style_088_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last);
/* TrailingMode 1 shift dust for 466 and 580 (Projectile.cs 13385-13401). */
int tr_projectile_ai_style_088_trailing_mode1_dust(tr_tick_sim_t *sim,
                                                   tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 102 (stardust jellyfish / nebula).
 * Census: StardustJellyfishSmall 539, NebulaBolt 573, NebulaEye 574.
 * Oracle: Projectile.cs 25436-25640.
 */
int tr_projectile_ai_style_102(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 105 (spore minion).
 * Census: SporeTrap 567, SporeTrap2 568 (Player.SporeSac). Shared arm.
 * Oracle: Projectile.cs 25690-25808.
 */
int tr_projectile_ai_style_105(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 106 (spore gas).
 * Census: SporeGas 569, SporeGas2 570, SporeGas3 571. Shared arm.
 * Oracle: Projectile.cs 25809-25833.
 */
int tr_projectile_ai_style_106(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 108 (vortex portal / blood nautilus).
 * Census: VortexVortexLightning 578, VortexVortexPortal 579,
 * BloodNautilusTears 813. Oracle: Projectile.cs 25934-26247.
 */
int tr_projectile_ai_style_108(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 112 (truffle spore / rainbow crystal /
 * dandelion seed). Census: TruffleSpore 590, RainbowCrystalExplosion 644,
 * DandelionSeed 836. Oracle: Projectile.cs 26323-26541.
 */
int tr_projectile_ai_style_112(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/* Utils.PlotTileLine (Utils.cs 1334-1347) with a TileActionAttempt: the
 * callback returns 1 to continue, 0 to stop, <0 on error. projectile_update.c. */
typedef int (*tr_tile_plot_fn)(tr_tick_sim_t *sim, void *ctx, int32_t x, int32_t y);
int tr_plot_tile_line(tr_tick_sim_t *sim, double sx, double sy, double ex, double ey,
                      double width, tr_tile_plot_fn fn, void *ctx);
/* PlotTileLine(start, end, width, DelegateMethods.CastLight (open 0) or
 * CastLightOpen (open 1)) with v3_1 = (r, g, b). */
int tr_cast_light_line(tr_tick_sim_t *sim, float sx, float sy, float ex, float ey, float width,
                       float r, float g, float b, int open);
/* CastLightOpen lines Center..Center + v * vel_mul (width w_line) and
 * Left..Right (width w_lr) for an entity at (px, py) of size w x h. */
int tr_cast_light_entity(tr_tick_sim_t *sim, float px, float py, int32_t w, int32_t h, float vx,
                         float vy, float vel_mul, float w_line, float w_lr, float r, float g,
                         float b);
/* DelegateMethods.CastLight[Open](x, y) called directly. */
int tr_cast_light_point(tr_tick_sim_t *sim, int32_t x, int32_t y, float r, float g, float b,
                        int open);

/* Light Disc NPC-hit bounce dust (Projectile.cs 10815-10816, 15147-15157).
 * projectile_update.c. */
int tr_projectile_light_disc_bounce_hit(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/* VanillaAI dispatch for aiStyle 37 (trap blade 186). Projectile.cs
 * 20468-20493. Unknown types fail closed. */
int tr_projectile_ai_style_037(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style37_supported_type(int32_t type);

/* VanillaAI dispatch for aiStyle 38 (flame trap 187, spits 188 every 6
 * ticks). Projectile.cs 20494-20505. Unknown types fail closed. */
int tr_projectile_ai_style_038(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style38_supported_type(int32_t type);

/* VanillaAI dispatch for aiStyle 74 (Magical Harp 434).
 * Projectile.cs 23357-23366. Unknown types fail closed. */
int tr_projectile_ai_style_074(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style74_supported_type(int32_t type);

/* VanillaAI dispatch for aiStyle 104 (Ancient Doom 565).
 * Projectile.cs 25663-25694. Unknown types fail closed. */
int tr_projectile_ai_style_104(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style104_supported_type(int32_t type);

/* VanillaAI dispatch for aiStyle 116 (Solar Eruption pillar 607).
 * Projectile.cs 26742-26766. Unknown types fail closed. */
int tr_projectile_ai_style_116(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_style116_supported_type(int32_t type);
#endif
