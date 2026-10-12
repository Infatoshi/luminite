#ifndef TERRARIA_NPC_COMBAT_H
#define TERRARIA_NPC_COMBAT_H

#include "terraria/tick_sim.h"

/*
 * NPC combat lifecycle, hit side (GOAL.md N5).
 * Projectile.Damage NPC loop, StrikeNPC, HitEffect, knockback, immunity.
 * Death / checkDead when life <= 0 stays fail-closed (npc-death-loot lane).
 */

int tr_npc_combat_projectile_damage_npcs(tr_tick_sim_t *sim,
                                         tr_tick_projectile_t *proj);

/* Shared with loot.c so StrikeNPC / HitEffect / PlayerInteraction exist once. */
int tr_npc_combat_player_interaction(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                     int32_t player);
int tr_npc_combat_hit_effect(tr_tick_sim_t *sim, tr_tick_npc_t *npc);
/* VanillaHitEffect arms for the probe-3 fight types (hit_effect_more.c);
 * *handled is 0 for a type it does not cover. */
int tr_npc_hit_effect_more(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t hit_direction,
                           double dmg, int *handled);
/* Crystal Dart 477 retarget (Projectile.cs 11100-11124, 14610-14634). */
int tr_projectile_crystal_dart_retarget(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                        int32_t skip);
/* NPC.ReflectProjectiles (NPC.cs 50299-50306) over the active projectiles. */
int tr_npc_reflect_projectiles(tr_tick_sim_t *sim, const tr_tick_npc_t *npc);
/* NPC.HitEffect(hitDirection, dmg); dmg 9999 is the instant kill. */
int tr_npc_combat_hit_effect_dmg(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t hit_direction,
                                 double dmg);

/* Dust.NewDust (Dust.cs 144-273) with the screen cull; *out_slot is 6000
 * when culled. tr_npc_dust_scale_velocity multiplies Main.dust[slot]
 * velocity per axis (6000 is the shared dummy slot). */
/* Collision.CheckAABBvLineCollision width overload. Collision.cs 224-310. */
int tr_collision_aabb_v_line_width(float ox, float oy, float ow, float oh, float lsx, float lsy,
                                   float lex, float ley, float line_width);
int tr_npc_dust_new(tr_tick_sim_t *sim, float x, float y, int32_t width,
                    int32_t height, int32_t type, float speed_x, float speed_y,
                    int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb,
                    uint8_t ca, float scale, int32_t *out_slot);
int tr_npc_dust_scale_velocity(tr_tick_sim_t *sim, int32_t slot, float mx,
                               float my);
/* Source bookkeeping after NewProjectile from an NPC: originalDamage and
 * bannerIdToRespondTo. */
int tr_npc_projectile_from_npc(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                               int32_t slot);
int tr_npc_dust_mid_center(tr_tick_sim_t *sim, int32_t slot, float cx,
                           float cy);
int tr_npc_dust_get_vec2(tr_tick_sim_t *sim, int32_t slot, const char *name,
                         float *x, float *y);
int tr_npc_dust_set_color(tr_tick_sim_t *sim, int32_t slot, const char *name,
                          uint8_t r, uint8_t g, uint8_t b, uint8_t a);
int tr_npc_dust_set_vec2(tr_tick_sim_t *sim, int32_t slot, const char *name,
                         float x, float y);
int tr_npc_dust_set_i32(tr_tick_sim_t *sim, int32_t slot, const char *name,
                        int32_t v);
int tr_npc_dust_set_frame_y(tr_tick_sim_t *sim, int32_t slot, int32_t y);
int tr_npc_dust_set_f32(tr_tick_sim_t *sim, int32_t slot, const char *name,
                        float v);
int tr_npc_dust_scale_plus(tr_tick_sim_t *sim, int32_t slot, float add);
int tr_npc_dust_scale_mul(tr_tick_sim_t *sim, int32_t slot, float mul);
/* Main.dust[slot] in the checkpoint (6000 is the shared dummy). */
struct tr_ck_value *tr_npc_dust_obj(tr_tick_sim_t *sim, int32_t slot);
/* Main.gore[slot] in the checkpoint (600 is the shared dummy). */
struct tr_ck_value *tr_npc_gore_obj(tr_tick_sim_t *sim, int32_t slot);

int tr_npc_gore_new_slot(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                         int32_t type, float scale, int32_t *out_slot);
int tr_npc_gore_set_i32(tr_tick_sim_t *sim, int32_t slot, const char *name, int32_t v);
int tr_npc_gore_get_vec2(tr_tick_sim_t *sim, int32_t slot, const char *name, float *x,
                         float *y);
int tr_npc_gore_set_vec2(tr_tick_sim_t *sim, int32_t slot, const char *name, float x,
                         float y);
int tr_npc_gore_new_smoke(tr_tick_sim_t *sim, float x, float y, int32_t type,
                          float dpx, float dpy, float scale, float avx, float avy,
                          float mul);
int tr_npc_gore_new_muladd(tr_tick_sim_t *sim, float x, float y, int32_t type,
                           float mul, float dvx, float dvy);
/* Projectile 501 Kill gore (Projectile.cs 52594-52614). */
int tr_npc_gore_new_flask(tr_tick_sim_t *sim, float x, float y, int32_t type,
                          float dvx, float dvy);
float tr_npc_dust_get_scale(tr_tick_sim_t *sim, int32_t slot);
/* Main.dust[slot].type (6000 is the shared dummy slot). */
int32_t tr_npc_dust_get_type(tr_tick_sim_t *sim, int32_t slot);
/* Dust.CloneDust(int). Dust.cs 278-302. Returns the clone slot in *out
 * (the source itself when it is the 6000 dummy). */
int tr_npc_dust_clone(tr_tick_sim_t *sim, int32_t src, int32_t *out);
/* NPC.AI_121_QueenSlime_GetDustColor (two NextFloat draws). */
void tr_npc_queen_slime_dust_color(tr_tick_sim_t *sim, uint8_t *r, uint8_t *g, uint8_t *b);
/* Main.dust[slot].noGravity (6000 is the shared dummy slot). */
int tr_npc_dust_get_no_gravity(tr_tick_sim_t *sim, int32_t slot);
int tr_npc_dust_add_velocity(tr_tick_sim_t *sim, int32_t slot, float ax,
                             float ay);
int tr_npc_dust_add_position(tr_tick_sim_t *sim, int32_t slot, float ax,
                             float ay);
int tr_npc_dust_set_bool(tr_tick_sim_t *sim, int32_t slot, const char *name,
                         int v);

/* Gore.NewGore followed by velocity *= vel_mul on the new slot. */
int tr_npc_gore_new_scaled_vel(tr_tick_sim_t *sim, float x, float y, float vx,
                               float vy, int32_t type, float scale,
                               float vel_mul);

/* Main.DoUpdateInWorld gore loop (Main.cs 15354). slot < 0 runs all 600. */
int tr_npc_gore_update(tr_tick_sim_t *sim, int32_t slot);

/* Gore.NewGore (Gore.cs 1092-1260). *out_slot gets the slot or 600. */
/* Gore.NewGorePerfect (Gore.cs 1063-1069). */
int tr_npc_gore_new_perfect(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                            int32_t type, float scale);
int tr_npc_gore_new_perfect_slot(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                                 int32_t type, float scale, int32_t *out_slot);
int tr_npc_gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_slot);

/* Utils.PoofOfSmoke (Utils.cs 644-658). */
int tr_npc_poof_of_smoke(tr_tick_sim_t *sim, float px, float py);

#endif
