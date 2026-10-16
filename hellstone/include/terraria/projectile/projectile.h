#ifndef TERRARIA_PROJECTILE_PROJECTILE_H
#define TERRARIA_PROJECTILE_PROJECTILE_H

#include "terraria/tick_sim.h"

/*
 * Projectile.Update phase for Type B tick fixtures.
 * Census: out/cs/tick/census-v1/phases.json name=projectile, Main.cs 15376-15392,
 * body Projectile.Update at Projectile.cs 12986-13500.
 *
 * Lane projectile-update owns restored vanilla projectiles that this
 * fixture reaches. Unknown types or aiStyles fail closed.
 */

int tr_tick_phase_projectile(tr_tick_sim_t *sim, int32_t slot);

int tr_projectile_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

int tr_projectile_style0_supported_type(int32_t type);

int tr_projectile_style1_supported_type(int32_t type);

int tr_projectile_style2_supported_type(int32_t type);

int tr_projectile_style3_supported_type(int32_t type);

int tr_projectile_style4_supported_type(int32_t type);

int tr_projectile_style5_supported_type(int32_t type);

int tr_projectile_style6_supported_type(int32_t type);

int tr_projectile_style7_supported_type(int32_t type);

int tr_projectile_style8_supported_type(int32_t type);

int tr_projectile_style9_supported_type(int32_t type);

int tr_projectile_style10_supported_type(int32_t type);

int tr_projectile_style11_supported_type(int32_t type);

int tr_projectile_style12_supported_type(int32_t type);

int tr_projectile_style13_supported_type(int32_t type);

int tr_projectile_style14_supported_type(int32_t type);

int tr_projectile_style15_supported_type(int32_t type);

int tr_projectile_style16_supported_type(int32_t type);

int tr_projectile_style17_supported_type(int32_t type);

int tr_projectile_style18_supported_type(int32_t type);

int tr_projectile_style19_supported_type(int32_t type);

int tr_projectile_style20_supported_type(int32_t type);

int tr_projectile_style21_supported_type(int32_t type);

int tr_projectile_style22_supported_type(int32_t type);

int tr_projectile_style23_supported_type(int32_t type);

int tr_projectile_style24_supported_type(int32_t type);

int tr_projectile_style25_supported_type(int32_t type);

int tr_projectile_style26_supported_type(int32_t type);

int tr_projectile_style27_supported_type(int32_t type);

int tr_projectile_style28_supported_type(int32_t type);

int tr_projectile_style29_supported_type(int32_t type);

int tr_projectile_style30_supported_type(int32_t type);

int tr_projectile_style31_supported_type(int32_t type);

int tr_projectile_style32_supported_type(int32_t type);

int tr_projectile_style33_supported_type(int32_t type);

int tr_projectile_style34_supported_type(int32_t type);

int tr_projectile_style35_supported_type(int32_t type);

int tr_projectile_style36_supported_type(int32_t type);
int tr_projectile_style39_supported_type(int32_t type);
int tr_projectile_style122_supported_type(int32_t type);
int tr_projectile_style140_supported_type(int32_t type);
int tr_projectile_style114_supported_type(int32_t type);
int tr_projectile_style142_supported_type(int32_t type);
int tr_projectile_style123_supported_type(int32_t type);
int tr_projectile_style126_supported_type(int32_t type);

int tr_projectile_style40_supported_type(int32_t type);

int tr_projectile_style41_supported_type(int32_t type);

int tr_projectile_style42_supported_type(int32_t type);

int tr_projectile_style43_supported_type(int32_t type);

int tr_projectile_style44_supported_type(int32_t type);

int tr_projectile_style45_supported_type(int32_t type);

int tr_projectile_style46_supported_type(int32_t type);

int tr_projectile_style48_supported_type(int32_t type);

int tr_projectile_style49_supported_type(int32_t type);

int tr_projectile_style50_supported_type(int32_t type);

int tr_projectile_style150_supported_type(int32_t type);
int tr_projectile_style90_supported_type(int32_t type);

int tr_projectile_style101_supported_type(int32_t type);

int tr_projectile_style47_supported_type(int32_t type);

int tr_projectile_style51_supported_type(int32_t type);

int tr_projectile_style52_supported_type(int32_t type);

int tr_projectile_style53_supported_type(int32_t type);

int tr_projectile_style54_supported_type(int32_t type);

int tr_projectile_style55_supported_type(int32_t type);

int tr_projectile_style57_supported_type(int32_t type);

int tr_projectile_style58_supported_type(int32_t type);

int tr_projectile_style59_supported_type(int32_t type);

int tr_projectile_style61_supported_type(int32_t type);

int tr_projectile_style62_supported_type(int32_t type);

int tr_projectile_style63_supported_type(int32_t type);

int tr_projectile_style64_supported_type(int32_t type);

int tr_projectile_style65_supported_type(int32_t type);

int tr_projectile_style089_supported_type(int32_t type);

int tr_projectile_style67_supported_type(int32_t type);

int tr_projectile_style68_supported_type(int32_t type);

int tr_projectile_style70_supported_type(int32_t type);

int tr_projectile_style71_supported_type(int32_t type);

int tr_projectile_style72_supported_type(int32_t type);

int tr_projectile_style75_supported_type(int32_t type);

int tr_projectile_style76_supported_type(int32_t type);
/* Mount.AimAbility / UseAbility / StopAbilityCharge (Mount.cs 4069, 2513,
 * 2277) for mounts 8, 9 and 46. */
int tr_mount_aim_ability(tr_tick_sim_t *sim, tr_tick_player_t *pl, float mx, float my);
int tr_mount_use_ability(tr_tick_sim_t *sim, tr_tick_player_t *pl, float mx, float my,
                         int toggle_on);
int tr_mount_stop_ability_charge(tr_tick_sim_t *sim, tr_tick_player_t *pl);
/* ApplyStatsFromSource for a player source with no item (EntitySource_Mount). */
void tr_projectile_apply_player_source_stats(tr_tick_sim_t *sim, int32_t slot,
                                             const tr_tick_player_t *pl);

int tr_projectile_style76_kill_mount(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

int tr_projectile_style77_supported_type(int32_t type);

int tr_projectile_style78_supported_type(int32_t type);

int tr_projectile_style80_supported_type(int32_t type);

int tr_projectile_style84_supported_type(int32_t type);

int tr_projectile_style86_supported_type(int32_t type);

int tr_projectile_style87_supported_type(int32_t type);

int tr_projectile_style91_supported_type(int32_t type);

int tr_projectile_style93_supported_type(int32_t type);

int tr_projectile_style94_supported_type(int32_t type);
int tr_projectile_style95_supported_type(int32_t type);

int tr_projectile_style96_supported_type(int32_t type);

int tr_projectile_style99_supported_type(int32_t type);

int tr_projectile_style100_supported_type(int32_t type);

int tr_projectile_style113_supported_type(int32_t type);

int tr_projectile_style111_supported_type(int32_t type);

int tr_projectile_style120_supported_type(int32_t type);

int tr_projectile_style121_supported_type(int32_t type);

int tr_projectile_style124_supported_type(int32_t type);

int tr_projectile_style130_supported_type(int32_t type);

int tr_projectile_style131_supported_type(int32_t type);

int tr_projectile_style134_supported_type(int32_t type);
/* Projectile.oldRot[j], unbound tail included; -1 past oldRot.Length. */
int tr_projectile_old_rot_at(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t j,
                             float *out);
/* Projectile.oldPos[j], unbound tail included; -1 past oldPos.Length. */
int tr_projectile_old_pos_at(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t j,
                             tr_tick_vec2_t *out);

int tr_projectile_style139_supported_type(int32_t type);
int tr_projectile_style156_supported_type(int32_t type);
int tr_projectile_style158_supported_type(int32_t type);
int tr_projectile_style159_supported_type(int32_t type);
int tr_projectile_style160_supported_type(int32_t type);
int tr_projectile_style149_supported_type(int32_t type);
int tr_projectile_style145_supported_type(int32_t type);
int tr_projectile_style154_supported_type(int32_t type);
int tr_projectile_style155_supported_type(int32_t type);

int tr_projectile_style161_supported_type(int32_t type);

int tr_projectile_style137_supported_type(int32_t type);

int tr_projectile_style138_supported_type(int32_t type);

int tr_projectile_style157_supported_type(int32_t type);

int tr_projectile_style162_supported_type(int32_t type);

int tr_projectile_style163_supported_type(int32_t type);
int tr_projectile_style147_supported_type(int32_t type);
int tr_projectile_style148_supported_type(int32_t type);
int tr_projectile_style153_supported_type(int32_t type);
int tr_projectile_style164_supported_type(int32_t type);
int tr_projectile_style168_supported_type(int32_t type);
int tr_projectile_style174_supported_type(int32_t type);
int tr_projectile_style183_supported_type(int32_t type);
int tr_projectile_style187_supported_type(int32_t type);
int tr_projectile_style189_supported_type(int32_t type);
int tr_projectile_style190_supported_type(int32_t type);
int tr_projectile_style194_supported_type(int32_t type);
int tr_projectile_style151_supported_type(int32_t type);
int tr_projectile_style152_supported_type(int32_t type);
int tr_projectile_style37_supported_type(int32_t type);
int tr_projectile_style38_supported_type(int32_t type);
int tr_projectile_style74_supported_type(int32_t type);
int tr_projectile_style104_supported_type(int32_t type);
int tr_projectile_style116_supported_type(int32_t type);
int tr_projectile_style089_supported_type(int32_t type);
int tr_projectile_style167_supported_type(int32_t type);
int tr_projectile_style175_supported_type(int32_t type);
int tr_projectile_style178_supported_type(int32_t type);
int tr_projectile_style179_supported_type(int32_t type);
int tr_projectile_style180_supported_type(int32_t type);
int tr_projectile_style166_supported_type(int32_t type);
int tr_projectile_style176_supported_type(int32_t type);
int tr_projectile_style181_supported_type(int32_t type);
int tr_projectile_style185_supported_type(int32_t type);
int tr_projectile_style186_supported_type(int32_t type);
int tr_projectile_style177_supported_type(int32_t type);
int tr_projectile_style184_supported_type(int32_t type);
int tr_projectile_style169_supported_type(int32_t type);
int tr_projectile_style172_supported_type(int32_t type);
int tr_projectile_style173_supported_type(int32_t type);
int tr_projectile_style188_supported_type(int32_t type);
int tr_projectile_style192_supported_type(int32_t type);
int tr_projectile_style171_supported_type(int32_t type);
int tr_projectile_style193_supported_type(int32_t type);

int tr_projectile_style193_trail_tail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                      tr_tick_vec2_t saved_pos9, float saved_rot9,
                                      int32_t saved_dir9);
int tr_projectile_style195_supported_type(int32_t type);
int tr_projectile_style191_supported_type(int32_t type);
int tr_projectile_style182_supported_type(int32_t type);
int tr_projectile_style165_supported_type(int32_t type);

int tr_projectile_style170_supported_type(int32_t type);

int tr_projectile_style73_supported_type(int32_t type);
int tr_projectile_style92_supported_type(int32_t type);
int tr_projectile_style117_supported_type(int32_t type);
int tr_projectile_style144_supported_type(int32_t type);

int tr_projectile_style066_supported_type(int32_t type);
int tr_projectile_style088_supported_type(int32_t type);
int tr_projectile_style102_supported_type(int32_t type);
int tr_projectile_style105_supported_type(int32_t type);
int tr_projectile_style106_supported_type(int32_t type);
int tr_projectile_style108_supported_type(int32_t type);
int tr_projectile_style112_supported_type(int32_t type);

int tr_projectile_dust_dummy_no_gravity(tr_tick_sim_t *sim);

int tr_projectile_hit_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/* Projectile.AI_158_GetHomeLocation (Projectile.cs 34849-34887). */
int tr_projectile_ai158_home_location(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                      int32_t stacked_index, tr_tick_vec2_t *out);

/* Oracle strip 0125: DoDraw's spike-ball rotation, baby-bird and Stardust
 * Dragon draw-cache writes, and DrawProj's itemRotation
 * (src/projectile/draw_writes.c). No-op unless sim->draw_writes_0125. */
int tr_tick_draw_writes(tr_tick_sim_t *sim);

/* Player.FindClosest (Player.cs 3342-3363). */
int32_t tr_projectile_find_closest_player(const tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                          int32_t width, int32_t height);

/* Projectile.CutTiles / CutTilesAt / HandleMovement KillTile of cuttable
 * tiles. Projectile.cs 12057-12128 and 14131-14186. Cracked dungeon bricks
 * 481-483 spawn debris projectiles and stay fail-closed. */
int tr_projectile_tiles_kill_cut(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.SlopeTile from Projectile.Kill aiStyle 10. Projectile.cs 57298. */
int tr_projectile_tiles_slope(tr_tick_sim_t *sim, int32_t x, int32_t y);

int tr_projectile_new_supported_type(int32_t type);

int tr_projectile_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                      int32_t type, int32_t damage, float knock_back,
                      int32_t owner, float ai0, float ai1, float ai2,
                      int32_t *out_slot);

int tr_projectile_find_oldest(const tr_tick_sim_t *sim);

int tr_projectile_status_player(tr_tick_sim_t *sim, tr_tick_player_t *pl,
                                const tr_tick_projectile_t *proj);
int tr_projectile_damage_hostile_player(tr_tick_sim_t *sim,
                                        tr_tick_projectile_t *proj);
int tr_projectile_damage_hostile(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_projectile_damage(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

void tr_projectile_resize(tr_tick_projectile_t *proj, int32_t nw, int32_t nh);
/* Projectile.GetScarabBombDigDirectionSnap8. Projectile.cs 50622-50633. */
void tr_projectile_scarab_dig_snap8(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                                    int32_t *sx, int32_t *sy);

int tr_projectile_prepare_bomb_to_blow(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

#endif
