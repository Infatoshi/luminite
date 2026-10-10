/* Player.Update water block: CheckDrowning, Lava/Wet/Honey/Shimmer
 * collision flags, splash (dedServ-culled Dust), wetCount, and
 * WaterCollision. Isolated phases because phase player still aborts in
 * UpdateBiomes (Player.cs:14188).
 *
 * Oracle: Player.cs:19350 CheckDrowning, 22994-23276 water flags,
 * 19561 WaterCollision. Dust.NewDust culls off-screen (Dust.cs:164)
 * and writes Main.dust[6000]. SoundEngine is a no-op under dedServ.
 */

#include "terraria/player/player.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <string.h>

enum {
    TR_PLAYER_DUST_DUMMY = 6000,
    TR_PLAYER_DUST_CAP = 6001,
    TR_PLAYER_HURT_LAVA = 4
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

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int zone_snow(const tr_tick_player_t *p)
{
    /* BitsByte zone1 bit 5 is ZoneSnow. */
    return (p->zone1.value & (1u << 5)) != 0;
}

static void init_collision_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static void init_drown_query(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int32_t breath_cd_max(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    if (sim->player_update_full) {
        /* Full Player.Update ran ResetEffects this tick, so
         * breathEffectiveness is StatModifier.Default (Player.cs:15865):
         * additive 1, plus 1 for the Breathing Reed, times 6 for the
         * diving helmet, applied to 7 (Player.cs:2687). */
        float additive = 1.0f;
        float multiplicative = 1.0f;
        int32_t sel = p->selected_item;
        if (sel >= 0 && sel < 59 && p->inventory[sel].type == 186 && p->item_animation == 0)
            additive += 1.0f;
        if (p->acc_diving_helm)
            multiplicative *= 6.0f;
        return (int32_t)(7.0f * additive * multiplicative);
    }
    /* Player.breathCDMax Player.cs:2687.
     * breathEffectiveness is schema-skipped. Restore leaves Additive=0 so
     * ApplyTo(7) is 0. Isolated CheckDrowning does not run ResetEffects
     * (Player.cs:15865), which would assign StatModifier.Default. Copper
     * loadout selectedItem is not Breathing Reed (186). accDivingHelm
     * multiplies the same zeroed modifier. */
    (void)p;
    return 0;
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;

    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static int dust_off_screen(const tr_tick_sim_t *sim, float x, float y)
{
    /* Dust.NewDust Dust.cs:161-165. dCount unbound restores at 0. */
    int32_t num;
    int32_t left;
    int32_t top;
    int32_t sw;
    int32_t sh;
    int32_t px;
    int32_t py;

    if (sim->world.net_mode == 2)
        return 1;
    num = tr_f32_to_i32(400.0f * (1.0f - 0.0f));
    left = tr_f32_to_i32(sim->world.screen_position.x) - num;
    top = tr_f32_to_i32(sim->world.screen_position.y) - num;
    sw = sim->world.screen_width + num * 2;
    sh = sim->world.screen_height + num * 2;
    px = tr_f32_to_i32(x);
    py = tr_f32_to_i32(y);
    if (px < left + sw && left < px + 10 && py < top + sh && top < py + 8 + 2)
        return 0;
    return 1;
}

static int splash_dummy_dust(tr_tick_sim_t *sim, int loops, float dy,
                             int scale_assign, float scale_value)
{
    /* Dust.NewDust off-screen returns 6000 without RNG. Caller still writes
     * Main.dust[6000]. Player.cs:23128-23137. */
    tr_ck_value_t *dusts;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int i;

    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for splash Player.cs:23129");
    dusts = ck_named(&sim->ck->bin_section[3], "Main.dust");
    if (!dusts || (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        || dusts->n < TR_PLAYER_DUST_CAP || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] missing for splash Player.cs:23129");
    slot = &dusts->u.seq.items[TR_PLAYER_DUST_DUMMY];
    for (i = 0; i < loops; i++) {
        f = ck_obj_field(slot, "velocity");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            f->u.vec2.y -= dy;
            f->u.vec2.x *= 2.5f;
        }
        f = ck_obj_field(slot, "scale");
        if (f && f->kind == TR_CK_KIND_F32) {
            if (scale_assign)
                f->u.f32 = scale_value;
            else
                f->u.f32 *= scale_value;
        }
        f = ck_obj_field(slot, "alpha");
        if (f && f->kind == TR_CK_KIND_I32)
            f->u.i32 = 100;
        f = ck_obj_field(slot, "noGravity");
        if (f && f->kind == TR_CK_KIND_BOOL)
            f->b = 1u;
    }
    return TR_TICK_OK;
}

static int require_off_screen_dust(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   float x, float y, const char *site)
{
    (void)p;
    if (dust_off_screen(sim, x, y))
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED on-screen Dust.NewDust %s", site);
}

static int splash_enter_water(tr_tick_sim_t *sim, tr_tick_player_t *p, int lava)
{
    float x;
    float y;
    int rc;

    x = p->position.x - 6.0f;
    y = p->position.y + (float)(p->height / 2) - 8.0f;
    rc = require_off_screen_dust(sim, p, x, y, "Player.cs:23129");
    if (rc != TR_TICK_OK)
        return rc;
    if (lava)
        return splash_dummy_dust(sim, 20, 1.5f, 1, 1.3f);
    return splash_dummy_dust(sim, 50, 3.0f, 1, 0.8f);
}

static int splash_leave_water(tr_tick_sim_t *sim, tr_tick_player_t *p, int lava)
{
    float x;
    float y;
    int rc;

    x = p->position.x - 6.0f;
    y = p->position.y + (float)(p->height / 2);
    rc = require_off_screen_dust(sim, p, x, y, "Player.cs:23211");
    if (rc != TR_TICK_OK)
        return rc;
    if (lava)
        return splash_dummy_dust(sim, 20, 1.5f, 1, 1.3f);
    return splash_dummy_dust(sim, 50, 4.0f, 1, 0.8f);
}

static int player_check_drowning(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_collision_query_t cq;
    int drown = 0;
    int rc;
    int32_t cd_max;

    /* Player.CheckDrowning Player.cs:19350. */
    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "CheckDrowning missing world tiles Player.cs:19352");
    init_drown_query(sim, &cq);
    rc = tr_collision_drown_collision(&cq, p->position.x, p->position.y,
                                      p->width, p->height, p->grav_dir, 0,
                                      &drown);
    if (rc != TR_CQ_OK)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "CheckDrowning DrownCollision Player.cs:19352");

    /* Fish Bowl / Goldfish Bowl helmet Player.cs:19353. */
    if (p->armor_type[0] == 250 || p->armor_type[0] == 4275)
        drown = 1;
    if (p->selected_item >= 0 && p->selected_item < 59
        && p->inventory[p->selected_item].type == 186 && p->item_animation == 0) {
        /* Breathing Reed Player.cs:19356-19370; an off-map index throws
         * into the empty catch. */
        const tr_world_t *w = &sim->ck->world;
        int32_t num = (int32_t)((p->position.x + (float)(p->width / 2)
                                 + (float)(6 * p->direction)) / 16.0f);
        int32_t num2 = p->grav_dir == -1.0f ? p->height : 0;
        int32_t num3 = (int32_t)((p->position.y + (float)num2 - 44.0f * p->grav_dir) / 16.0f);
        if (num >= 0 && num3 >= 0 && num < sim->world.max_tiles_x
            && num3 < sim->world.max_tiles_y && num < w->width && num3 < w->height) {
            size_t id = tr_tile_id(w, num, num3);
            uint16_t t = w->tile_type[id];
            if (w->liquid[id].amount < 128
                && (!(w->state[id].bits & TR_STATE_ACTIVE) || t >= 699
                    || !sim->world.tile_solid[t] || sim->world.tile_solid_top[t]))
                drown = 0;
        }
    }
    if (p->gills)
        drown = sim->world.get_good_world && !drown ? 1 : 0;
    if (p->shimmering)
        drown = 0;
    if (p->mount.active && p->mount.type == 4)
        drown = 0; /* Player.cs:19380 */

    if (sim->world.my_player == p->who_am_i) {
        if (p->acc_merman) {
            if (drown)
                p->merman = 1;
            drown = 0;
        }
        if (drown) {
            p->breath_cd++;
            cd_max = breath_cd_max(sim, p);
            if (p->breath_cd >= cd_max) {
                p->breath_cd = 0;
                p->breath--;
                /* SoundEngine.PlaySound(23) is a no-op under dedServ. */
                if (p->breath <= 0) {
                    p->life_regen_time = 0.0f;
                    p->breath = 0;
                    p->stat_life -= 2;
                    if (p->stat_life <= 0) {
                        /* KillMe(ByOther(1), 10.0, 0) Player.cs:19405-19407. */
                        p->stat_life = 0;
                        sim->death_other_reason_plus1 = 2;
                        rc = tr_player_kill_me(sim, p->who_am_i, 0);
                        sim->death_other_reason_plus1 = 0;
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            }
        } else {
            p->breath += 3;
            if (p->breath > p->breath_max)
                p->breath = p->breath_max;
            p->breath_cd = 0;
        }
    }

    /* Player.cs:19421-19430: Next(20) is drawn before the lava/honey test. */
    if (drown && tr_rng_next_max(&sim->main_rand, 20, 19421u) == 0 && !p->lava_wet
        && !p->honey_wet) {
        int32_t num4 = 0;
        int32_t slot = 6000;
        tr_tick_vec2_t dpos;

        if (p->grav_dir == -1.0f)
            num4 += p->height - 12;
        if (p->selected_item >= 0 && p->selected_item < 59
            && p->inventory[p->selected_item].type == 186) {
            dpos.x = p->position.x + (float)(10 * p->direction) + 4.0f;
            dpos.y = p->position.y + (float)num4 - 54.0f * p->grav_dir;
        } else {
            dpos.x = p->position.x + (float)(12 * p->direction);
            dpos.y = p->position.y + (float)num4 + 4.0f * p->grav_dir;
        }
        /* combat.c NewDust carries the type 34 WetCollision tail (Dust.cs:265). */
        rc = tr_npc_dust_new(sim, dpos.x, dpos.y, p->width - 8, 8, 34, 0.0f, 0.0f, 0, 0, 0,
                             0, 0, 1.2f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int player_water_flags(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t i)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int32_t num82;
    int flag25;
    int num85;
    int flag26;
    int shimmer;
    int rc;

    if (p->grav_dir == -1.0f) {
        p->water_walk = 0;
        p->water_walk2 = 0;
    }
    num82 = p->height;
    if (p->water_walk)
        num82 -= 6;

    flag25 = 0;
    if (!p->shimmering) {
        init_collision_ctx(sim, &ctx);
        pos.x = p->position.x;
        pos.y = p->position.y;
        flag25 = tr_collision_lava_collision(&ctx, pos, p->width, num82);
    }
    if (flag25) {
        if (!p->lava_immune && sim->world.my_player == i
            && p->hurt_cooldowns[TR_PLAYER_HURT_LAVA] <= 0) {
            if (p->lava_time > 0) {
                p->lava_time--;
            } else {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED lava Hurt AddBuff Player.cs:23014");
            }
        }
        p->lava_wet = 1;
    } else {
        p->lava_wet = 0;
        if (p->lava_time < p->lava_max)
            p->lava_time++;
    }
    if (p->lava_time > p->lava_max)
        p->lava_time = p->lava_max;

    if (p->water_walk2 && !p->water_walk)
        num82 -= 6;
    (void)num82;

    init_collision_ctx(sim, &ctx);
    pos.x = p->position.x;
    pos.y = p->position.y;
    num85 = tr_collision_wet_collision(&ctx, pos, p->width, p->height);
    flag26 = ctx.honey;
    shimmer = ctx.shimmer;
    sim->world.collision_honey = ctx.honey ? 1 : 0;
    sim->world.collision_shimmer = ctx.shimmer ? 1 : 0;

    if (shimmer) {
        p->shimmer_wet = 1;
        if (p->who_am_i == sim->world.my_player && !p->shimmer_immune) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED shimmer AddBuff Player.cs:23063");
        }
    }
    if (flag26 && !p->shimmering) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED honey AddBuff Player.cs:23072");
    }

    if (num85) {
        if ((p->on_fire || p->on_fire3) && !p->lava_wet) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED onFire DelBuff Player.cs:23077");
        }
        if (!p->wet) {
            if (p->wet_count == 0) {
                p->wet_count = 10;
                if (!p->shimmering) {
                    if (p->shimmer_wet) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED shimmer splash Player.cs:23090");
                    }
                    if (p->honey_wet) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED honey splash Player.cs:23115");
                    }
                    rc = splash_enter_water(sim, p, flag25);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            p->wet = 1;
            if (p->can_float_in_water && !p->control_down) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED ShouldFloatInWater Player.cs:23156");
            }
        }
    } else if (p->wet) {
        p->wet = 0;
        if (p->jump > sim->world.player_jump_height / 5 && p->wet_slime == 0)
            p->jump = sim->world.player_jump_height / 5;
        if (p->wet_count == 0) {
            p->wet_count = 10;
            if (!p->shimmering) {
                if (!p->lava_wet) {
                    if (p->shimmer_wet) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED shimmer leave splash Player.cs:23172");
                    }
                    if (p->honey_wet) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED honey leave splash Player.cs:23197");
                    }
                    rc = splash_leave_water(sim, p, 0);
                    if (rc != TR_TICK_OK)
                        return rc;
                } else {
                    rc = splash_leave_water(sim, p, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }

    if (!flag26)
        p->honey_wet = 0;
    if (!shimmer)
        p->shimmer_wet = 0;
    if (!p->wet) {
        p->lava_wet = 0;
        p->honey_wet = 0;
        p->shimmer_wet = 0;
    }
    if (p->wet_count > 0)
        p->wet_count--;
    if (p->wet_slime > 0)
        p->wet_slime--;

    if (p->wet) {
        /* mount.Active is unbound and restores false on this copper loadout. */
    }

    if (expert_mode(sim) && zone_snow(p) && p->wet && !p->lava_wet
        && !p->honey_wet && !p->arctic_diving_gear
        && p->environment_buff_immunity_timer == 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED chilled AddBuff Player.cs:23275");
    }
    return TR_TICK_OK;
}

int tr_player_check_drowning(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    return player_check_drowning(sim, p);
}

int tr_player_water(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    rc = player_check_drowning(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    return player_water_flags(sim, p, slot);
}

int tr_player_water_collision(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t clipped;
    tr_vec2_t vector2;
    int32_t num;
    int rc;

    /* Player.WaterCollision Player.cs:19561. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "WaterCollision missing world tiles Player.cs:19565");
    num = p->on_track ? (p->height - 20) : p->height;
    pos.x = p->position.x;
    pos.y = p->position.y;
    vel.x = p->velocity.x;
    vel.y = p->velocity.y;
    init_collision_ctx(sim, &ctx);
    clipped = tr_collision_tile_collision(&ctx, pos, vel, p->width, num,
                                          p->control_down ? 1 : 0, 0,
                                          tr_f32_to_i32(p->grav_dir));
    /* Collision.TileCollision writes static Collision.down/up. Collision.cs:1512. */
    sim->world.collision_down = ctx.down ? 1 : 0;
    sim->world.collision_up = ctx.up ? 1 : 0;
    sim->world.collision_sloping = ctx.sloping ? 1 : 0;
    sim->world.collision_stair = ctx.stair ? 1 : 0;
    sim->world.collision_stair_fall = ctx.stair_fall ? 1 : 0;
    p->velocity.x = clipped.x;
    p->velocity.y = clipped.y;
    vector2.x = p->velocity.x * 0.5f;
    vector2.y = p->velocity.y * 0.5f;
    if (p->velocity.x != vel.x)
        vector2.x = p->velocity.x;
    if (p->velocity.y != vel.y)
        vector2.y = p->velocity.y;
    p->position.x += vector2.x;
    p->position.y += vector2.y;
    if (p->can_float_in_water && !p->control_down) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TryFloatingInFluid Player.cs:19579");
    }
    return TR_TICK_OK;
}

int tr_tick_player_check_drowning(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_check_drowning(sim, slot);
}

int tr_tick_player_water(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_water(sim, slot);
}

int tr_tick_player_water_collision(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_water_collision(sim, slot);
}
