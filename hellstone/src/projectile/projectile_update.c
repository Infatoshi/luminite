/* Projectile.Update phase. Census phases.json name=projectile.
 * Oracle: Projectile.cs 12986-13500 (Update), 13510-13616
 * (UpdateEnchantmentVisuals / EmitEnchantmentVisualsAt), VanillaAI at 16716,
 * AI_001 at 38211, HandleMovement at 13654, Kill at 50708.
 */

#include "terraria/projectile/projectile.h"

#include "terraria/player/fishing.h"
#include "terraria/collision_tile.h"
#include "terraria/tile_collision.h"
#include "terraria/item/item.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum { TR_PROJ_MAX = 1000 };

static int proj_type_ok(int32_t type)
{
    return type >= 0 && type < TR_PROJ_SETS_COUNT;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static int vec_eq(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    return a.x == b.x && a.y == b.y;
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v)
{
    tr_tick_vec2_t z;
    float len;
    z.x = 0.0f;
    z.y = 0.0f;
    if (v.x == 0.0f && v.y == 0.0f)
        return z;
    if (v.x != v.x || v.y != v.y)
        return z;
    len = vec_len(v);
    z.x = v.x / len;
    z.y = v.y / len;
    return z;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_wall_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y) || !w->wall_type)
        return 0;
    return w->wall_type[tr_tile_id(w, x, y)];
}

static int16_t tile_frame_x_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_x;
}

static int tile_nactive_at(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static int tile_half_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static uint32_t tile_slope_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_SLOPE_MASK)
        >> TR_STATE_SLOPE_SHIFT;
}

/* Match C# `new Projectile()` field initializers. Projectile.cs 67-418,
 * Entity.cs 21-68. LuminiteTickPhases.cs 289-290 ignoreErrors catch. */
static void construct_new(tr_tick_projectile_t *p)
{
    memset(p, 0, sizeof(*p));
    p->direction = 1;
    p->sprite_direction = 1;
    p->scale = 1.0f;
    p->step_speed = 1.0f;
    p->owner = 255;
    p->owner_hit_check_distance = 1000.0f;
    p->penetrate = 1;
    p->max_penetrate = 1;
    p->proj_u_uid = -1;
    p->local_npc_hit_cooldown = -2;
    p->id_static_npc_hit_cooldown = -1;
    p->name_override = -1;
    p->misc_text = -1;
}

static int vanilla_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.VanillaAI. Projectile.cs 16716. */
    if (proj->ai_style == 1)
        return tr_projectile_ai_style_001(sim, proj);
    if (proj->ai_style == 2)
        return tr_projectile_ai_style_002(sim, proj);
    if (proj->ai_style == 3)
        return tr_projectile_ai_style_003(sim, proj);
    if (proj->ai_style == 4)
        return tr_projectile_ai_style_004(sim, proj);
    if (proj->ai_style == 5)
        return tr_projectile_ai_style_005(sim, proj);
    if (proj->ai_style == 6)
        return tr_projectile_ai_style_006(sim, proj);
    if (proj->ai_style == 7)
        return tr_projectile_ai_style_007(sim, proj);
    if (proj->ai_style == 8)
        return tr_projectile_ai_style_008(sim, proj);
    if (proj->ai_style == 9)
        return tr_projectile_ai_style_009(sim, proj);
    if (proj->ai_style == 10)
        return tr_projectile_ai_style_010(sim, proj);
    if (proj->ai_style == 11)
        return tr_projectile_ai_style_011(sim, proj);
    if (proj->ai_style == 12)
        return tr_projectile_ai_style_012(sim, proj);
    if (proj->ai_style == 13)
        return tr_projectile_ai_style_013(sim, proj);
    if (proj->ai_style == 14) {
        if (proj->type == 870)
            return tr_projectile_ai_style_170_from_style14(sim, proj);
        return tr_projectile_ai_style_014(sim, proj);
    }
    if (proj->ai_style == 15)
        return tr_projectile_ai_style_015(sim, proj);
    if (proj->ai_style == 16)
        return tr_projectile_ai_style_016(sim, proj);
    if (proj->ai_style == 17)
        return tr_projectile_ai_style_017(sim, proj);
    if (proj->ai_style == 18)
        return tr_projectile_ai_style_018(sim, proj);
    if (proj->ai_style == 19)
        return tr_projectile_ai_style_019(sim, proj);
    if (proj->ai_style == 20)
        return tr_projectile_ai_style_020(sim, proj);
    if (proj->ai_style == 21)
        return tr_projectile_ai_style_021(sim, proj);
    if (proj->ai_style == 22)
        return tr_projectile_ai_style_022(sim, proj);
    if (proj->ai_style == 23)
        return tr_projectile_ai_style_023(sim, proj);
    if (proj->ai_style == 24)
        return tr_projectile_ai_style_024(sim, proj);
    if (proj->ai_style == 25)
        return tr_projectile_ai_style_025(sim, proj);
    if (proj->ai_style == 26)
        return tr_projectile_ai_style_026(sim, proj);
    if (proj->ai_style == 27)
        return tr_projectile_ai_style_027(sim, proj);
    if (proj->ai_style == 28)
        return tr_projectile_ai_style_028(sim, proj);
    if (proj->ai_style == 29)
        return tr_projectile_ai_style_029(sim, proj);
    if (proj->ai_style == 30)
        return tr_projectile_ai_style_030(sim, proj);
    if (proj->ai_style == 31)
        return tr_projectile_ai_style_031(sim, proj);
    if (proj->ai_style == 32)
        return tr_projectile_ai_style_032(sim, proj);
    if (proj->ai_style == 33)
        return tr_projectile_ai_style_033(sim, proj);
    if (proj->ai_style == 34)
        return tr_projectile_ai_style_034(sim, proj);
    if (proj->ai_style == 35)
        return tr_projectile_ai_style_035(sim, proj);
    if (proj->ai_style == 36)
        return tr_projectile_ai_style_036(sim, proj);
    if (proj->ai_style == 40)
        return tr_projectile_ai_style_040(sim, proj);
    if (proj->ai_style == 41)
        return tr_projectile_ai_style_041(sim, proj);
    if (proj->ai_style == 42)
        return tr_projectile_ai_style_042(sim, proj);
    if (proj->ai_style == 43)
        return tr_projectile_ai_style_043(sim, proj);
    if (proj->ai_style == 44)
        return tr_projectile_ai_style_044(sim, proj);
    if (proj->ai_style == 45)
        return tr_projectile_ai_style_045(sim, proj);
    if (proj->ai_style == 46)
        return tr_projectile_ai_style_046(sim, proj);
    if (proj->ai_style == 48)
        return tr_projectile_ai_style_048(sim, proj);
    if (proj->ai_style == 49)
        return tr_projectile_ai_style_049(sim, proj);
    if (proj->ai_style == 50)
        return tr_projectile_ai_style_050(sim, proj);
    if (proj->ai_style == 51)
        return tr_projectile_ai_style_051(sim, proj);
    if (proj->ai_style == 52)
        return tr_projectile_ai_style_052(sim, proj);
    if (proj->ai_style == 53)
        return tr_projectile_ai_style_053(sim, proj);
    if (proj->ai_style == 54)
        return tr_projectile_ai_style_054(sim, proj);
    if (proj->ai_style == 55)
        return tr_projectile_ai_style_055(sim, proj);
    if (proj->ai_style == 57)
        return tr_projectile_ai_style_057(sim, proj);
    if (proj->ai_style == 58)
        return tr_projectile_ai_style_058(sim, proj);
    if (proj->ai_style == 59)
        return tr_projectile_ai_style_059(sim, proj);
    if (proj->ai_style == 61)
        return tr_player_fishing_bobber_ai(sim, proj);
    if (proj->ai_style == 62)
        return tr_projectile_ai_style_062(sim, proj);
    if (proj->ai_style == 63)
        return tr_projectile_ai_style_063(sim, proj);
    if (proj->ai_style == 64)
        return tr_projectile_ai_style_064(sim, proj);
    if (proj->ai_style == 65)
        return tr_projectile_ai_style_065(sim, proj);
    if (proj->ai_style == 67)
        return tr_projectile_ai_style_067(sim, proj);
    if (proj->ai_style == 68)
        return tr_projectile_ai_style_068(sim, proj);
    if (proj->ai_style == 70)
        return tr_projectile_ai_style_070(sim, proj);
    if (proj->ai_style == 71)
        return tr_projectile_ai_style_071(sim, proj);
    if (proj->ai_style == 72)
        return tr_projectile_ai_style_072(sim, proj);
    if (proj->ai_style == 75)
        return tr_projectile_ai_style_075(sim, proj);
    if (proj->ai_style == 76)
        return tr_projectile_ai_style_076(sim, proj);
    if (proj->ai_style == 77)
        return tr_projectile_ai_style_077(sim, proj);
    if (proj->ai_style == 78)
        return tr_projectile_ai_style_078(sim, proj);
    if (proj->ai_style == 80)
        return tr_projectile_ai_style_080(sim, proj);
    if (proj->ai_style == 84)
        return tr_projectile_ai_style_084(sim, proj);
    if (proj->ai_style == 86)
        return tr_projectile_ai_style_086(sim, proj);
    if (proj->ai_style == 87)
        return tr_projectile_ai_style_087(sim, proj);
    if (proj->ai_style == 91)
        return tr_projectile_ai_style_091(sim, proj);
    if (proj->ai_style == 93)
        return tr_projectile_ai_style_093(sim, proj);
    if (proj->ai_style == 95)
        return tr_projectile_ai_style_095(sim, proj);
    if (proj->ai_style == 96)
        return tr_projectile_ai_style_096(sim, proj);
    if (proj->ai_style == 99)
        return tr_projectile_ai_style_099(sim, proj);
    if (proj->ai_style == 100)
        return tr_projectile_ai_style_100(sim, proj);
    if (proj->ai_style == 111)
        return tr_projectile_ai_style_111(sim, proj);
    if (proj->ai_style == 113)
        return tr_projectile_ai_style_113(sim, proj);
    if (proj->ai_style == 120)
        return tr_projectile_ai_style_120(sim, proj);
    if (proj->ai_style == 121)
        return tr_projectile_ai_style_121(sim, proj);
    if (proj->ai_style == 124)
        return tr_projectile_ai_style_124(sim, proj);
    if (proj->ai_style == 130)
        return tr_projectile_ai_style_130(sim, proj);
    if (proj->ai_style == 131)
        return tr_projectile_ai_style_131(sim, proj);
    if (proj->ai_style == 134)
        return tr_projectile_ai_style_134(sim, proj);
    if (proj->ai_style == 137)
        return tr_projectile_ai_style_137(sim, proj);
    if (proj->ai_style == 139)
        return tr_projectile_ai_style_139(sim, proj);
    if (proj->ai_style == 161)
        return tr_projectile_ai_style_161(sim, proj);
    if (proj->ai_style == 138)
        return tr_projectile_ai_style_138(sim, proj);
    if (proj->ai_style == 157)
        return tr_projectile_ai_style_157(sim, proj);
    if (proj->ai_style == 163)
        return tr_projectile_ai_style_163(sim, proj);
    if (proj->ai_style == 147)
        return tr_projectile_ai_style_147(sim, proj);
    if (proj->ai_style == 148)
        return tr_projectile_ai_style_148(sim, proj);
    if (proj->ai_style == 159)
        return tr_projectile_ai_style_159(sim, proj);
    if (proj->ai_style == 153)
        return tr_projectile_ai_style_153(sim, proj);
    if (proj->ai_style == 149)
        return tr_projectile_ai_style_149(sim, proj);
    if (proj->ai_style == 189)
        return tr_projectile_ai_style_189(sim, proj);
    if (proj->ai_style == 194)
        return tr_projectile_ai_style_194(sim, proj);
    if (proj->ai_style == 145)
        return tr_projectile_ai_style_145(sim, proj);
    if (proj->ai_style == 152)
        return tr_projectile_ai_style_152(sim, proj);
    if (proj->ai_style == 154)
        return tr_projectile_ai_style_154(sim, proj);
    if (proj->ai_style == 167)
        return tr_projectile_ai_style_167(sim, proj);
    if (proj->ai_style == 175)
        return tr_projectile_ai_style_175(sim, proj);
    if (proj->ai_style == 178)
        return tr_projectile_ai_style_178(sim, proj);
    if (proj->ai_style == 179)
        return tr_projectile_ai_style_179(sim, proj);
    if (proj->ai_style == 180)
        return tr_projectile_ai_style_180(sim, proj);
    if (proj->ai_style == 155)
        return tr_projectile_ai_style_155(sim, proj);
    if (proj->ai_style == 166)
        return tr_projectile_ai_style_166(sim, proj);
    if (proj->ai_style == 176)
        return tr_projectile_ai_style_176(sim, proj);
    if (proj->ai_style == 181)
        return tr_projectile_ai_style_181(sim, proj);
    if (proj->ai_style == 185)
        return tr_projectile_ai_style_185(sim, proj);
    if (proj->ai_style == 186)
        return tr_projectile_ai_style_186(sim, proj);
    if (proj->ai_style == 177)
        return tr_projectile_ai_style_177(sim, proj);
    if (proj->ai_style == 184)
        return tr_projectile_ai_style_184(sim, proj);
    if (proj->ai_style == 169)
        return tr_projectile_ai_style_169(sim, proj);
    if (proj->ai_style == 172)
        return tr_projectile_ai_style_172(sim, proj);
    if (proj->ai_style == 173)
        return tr_projectile_ai_style_173(sim, proj);
    if (proj->ai_style == 188)
        return tr_projectile_ai_style_188(sim, proj);
    if (proj->ai_style == 192)
        return tr_projectile_ai_style_192(sim, proj);
    if (proj->ai_style == 171)
        return tr_projectile_ai_style_171(sim, proj);
    if (proj->ai_style == 193)
        return tr_projectile_ai_style_193(sim, proj);
    if (proj->ai_style == 195)
        return tr_projectile_ai_style_195(sim, proj);
    if (proj->ai_style == 174)
        return tr_projectile_ai_style_174(sim, proj);
    if (proj->ai_style == 156)
        return tr_projectile_ai_style_156(sim, proj);
    if (proj->ai_style == 158)
        return tr_projectile_ai_style_158(sim, proj);
    if (proj->ai_style == 164)
        return tr_projectile_ai_style_164(sim, proj);
    if (proj->ai_style == 162)
        return tr_projectile_ai_style_162(sim, proj);
    if (proj->ai_style == 168)
        return tr_projectile_ai_style_168(sim, proj);
    if (proj->ai_style == 183)
        return tr_projectile_ai_style_183(sim, proj);
    if (proj->ai_style == 187)
        return tr_projectile_ai_style_187(sim, proj);
    if (proj->ai_style == 190)
        return tr_projectile_ai_style_190(sim, proj);
    if (proj->ai_style == 191)
        return tr_projectile_ai_style_191(sim, proj);
    if (proj->ai_style == 182)
        return tr_projectile_ai_style_182(sim, proj);
    if (proj->ai_style == 165)
        return tr_projectile_ai_style_165(sim, proj);
    if (proj->ai_style == 170)
        return tr_projectile_ai_style_170(sim, proj);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented VanillaAI aiStyle=%d Projectile.cs 16716",
                            (int)proj->ai_style);
}

static int projectile_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.AI -> ProjectileLoader.ProjectileAI. Projectile.cs 16711,
     * ProjectileLoader.cs 142-157. No mods: PreAI is true, VanillaAI runs. */
    return vanilla_ai(sim, proj);
}

static int emit_enchantment_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;

    /* CombinedHooks.EmitEnchantmentVisualsAt. CombinedHooks.cs 133-139.
     * TryGetOwner uses Main.player[owner]; owner 255 is the dummy slot and
     * is inactive, so PlayerLoader is skipped. ProjectileLoader is a no-op
     * without GlobalProjectile hooks. */

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented EmitEnchantmentVisualsAt owner=%d Projectile.cs 13543",
                                (int)owner);
    pl = &sim->players[owner];

    /* Projectile.cs 13545. frostBurn short-circuits; melee is not read. */
    if (pl->frost_burn) {
        /* melee getter would NRE the same way as 13552. */
        construct_new(proj);
        return TR_TICK_OK;
    }

    /* Projectile.cs 13552: `if (melee && player.magmaStone ...)`.
     * melee -> CountsAsClass(DamageClass.Melee) -> DamageType.Type.
     * Checkpoint restore uses GetUninitializedObject (LuminiteTickCheckpoint.cs
     * 1134); DamageType is an unbound class reference and stays null, so the
     * getter throws. Main.ignoreErrors is true; LuminiteTickPhases.cs 285-291
     * replaces the slot with `new Projectile()`. */
    (void)pl;
    construct_new(proj);
    return TR_TICK_OK;
}

static int update_enchantment_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.UpdateEnchantmentVisuals. Projectile.cs 13510-13533. */
    if (proj->npc_proj)
        return TR_TICK_OK;
    if (!proj_type_ok(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateEnchantmentVisuals type=%d Projectile.cs 13524",
                                (int)proj->type);
    }
    if (tr_proj_sets_is_awhip(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented whip UpdateEnchantmentVisuals Projectile.cs 13524");
    }
    return emit_enchantment_visuals(sim, proj);
}

static int try_cancel_channel(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;

    /* Player.TryCancelChannel. Player.cs 43340-43344. */
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_OK;
    pl = &sim->players[owner];
    if (pl->channel_shot_cache.projectile_type_expected == proj->type
        && pl->channel_shot_cache.projectile_index_expected == proj->who_am_i)
        pl->channel = 0;
    return TR_TICK_OK;
}

int tr_projectile_hit_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Collision.HitTiles. Collision.cs 2100-2136. effectOnly KillTile is
     * dust; Dust.NewDust is culled off-screen before RNG. Special KillTile
     * furniture branches before effectOnly fail closed. */
    const tr_world_t *w;
    int32_t num, num2, num3, num4, i, j;
    tr_tick_vec2_t vector;

    w = &sim->ck->world;
    vector.x = proj->position.x + proj->velocity.x;
    vector.y = proj->position.y + proj->velocity.y;
    num = tr_f32_to_i32(proj->position.x / 16.0f) - 1;
    num2 = tr_f32_to_i32((proj->position.x + (float)proj->width) / 16.0f) + 2;
    num3 = tr_f32_to_i32(proj->position.y / 16.0f) - 1;
    num4 = tr_f32_to_i32((proj->position.y + (float)proj->height) / 16.0f) + 2;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            uint16_t t;
            float vx, vy;
            int32_t num5;
            if (!tile_in_world(w, i, j) || !tile_active_at(w, i, j))
                continue;
            if (w->state[tr_tile_id(w, i, j)].bits & TR_STATE_ACTUATED)
                continue;
            t = tile_type_at(w, i, j);
            if (!tr_tile_sets_main_tile_solid((int32_t)t)
                && !(tr_tile_sets_main_tile_solid_top((int32_t)t)
                     && w->state[tr_tile_id(w, i, j)].frame_y == 0))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num5 = 16;
            if (w->state[tr_tile_id(w, i, j)].bits & TR_STATE_HALF_BLOCK) {
                vy += 8.0f;
                num5 -= 8;
            }
            if (vector.x + (float)proj->width < vx || vector.x > vx + 16.0f
                || vector.y + (float)proj->height < vy
                || vector.y > vy + (float)num5)
                continue;
            if (t == 128 || t == 269 || t == 334 || t == 395 || t == 471
                || t == 520 || t == 470 || t == 475) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HitTiles KillTile type=%d Projectile.cs 55113",
                                        (int)t);
            }
            /* WorldGen.KillTile fail+effectOnly: dust only. */
        }
    }
    return TR_TICK_OK;
}

static float f32_from_bits(uint32_t bits)
{
    float v;
    memcpy(&v, &bits, sizeof(v));
    return v;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static int star_screen_intersects(const tr_tick_sim_t *sim,
                                  const tr_tick_projectile_t *proj)
{
    float cx;
    float cy;
    float sx;
    float sy;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t hx;
    int32_t hy;

    cx = sim->world.screen_position.x + (float)sim->world.screen_width * 0.5f;
    cy = sim->world.screen_position.y + (float)sim->world.screen_height * 0.5f;
    sx = (float)sim->world.screen_width + 400.0f;
    sy = (float)sim->world.screen_height + 400.0f;
    rx = tr_f32_to_i32(cx - sx / 2.0f);
    ry = tr_f32_to_i32(cy - sy / 2.0f);
    rw = tr_f32_to_i32(sx);
    rh = tr_f32_to_i32(sy);
    hx = tr_f32_to_i32(proj->position.x);
    hy = tr_f32_to_i32(proj->position.y);
    return rect_intersects(hx, hy, proj->width, proj->height, rx, ry, rw, rh);
}

static void gore_new_rng(tr_tick_sim_t *sim, uint32_t site)
{
    /* Gore.cs 1127-1128. ChildSafety.Disabled is true. */
    (void)tr_rng_next_range(&sim->main_rand, 10, 31, site);
    (void)tr_rng_next_range(&sim->main_rand, -20, 21, site);
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static int shift_extra_trail(tr_tick_sim_t *sim, int32_t slot,
                             tr_tick_vec2_t pos9, float rot9, int32_t dir9)
{
    /* TrailingMode 2/0 with TrailCacheLength > 10. Bind cap is 10; extra
     * oldPos/oldRot/oldSpriteDirection slots stay in the checkpoint tree
     * and must shift with the prefix. Projectile.cs 13405-13414. */
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *old_pos;
    tr_ck_value_t *old_rot;
    tr_ck_value_t *old_dir;
    int32_t i;
    int32_t n;

    if (!sim->ck)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.projectile");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    if (slot < 0 || slot >= f->value.n)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[slot];
    if (obj->kind != TR_CK_KIND_OBJECT)
        return TR_TICK_OK;
    old_pos = ck_obj_field(obj, "oldPos");
    old_rot = ck_obj_field(obj, "oldRot");
    old_dir = ck_obj_field(obj, "oldSpriteDirection");
    if (!old_pos || (old_pos->kind != TR_CK_KIND_ARRAY && old_pos->kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    n = old_pos->n;
    if (n <= 10)
        return TR_TICK_OK;
    for (i = n - 1; i > 10; i--) {
        if (old_pos->u.seq.items[i].kind == TR_CK_KIND_VEC2
            && old_pos->u.seq.items[i - 1].kind == TR_CK_KIND_VEC2) {
            old_pos->u.seq.items[i].u.vec2.x = old_pos->u.seq.items[i - 1].u.vec2.x;
            old_pos->u.seq.items[i].u.vec2.y = old_pos->u.seq.items[i - 1].u.vec2.y;
        }
        if (old_rot && (old_rot->kind == TR_CK_KIND_ARRAY || old_rot->kind == TR_CK_KIND_LIST)
            && i < old_rot->n
            && old_rot->u.seq.items[i].kind == TR_CK_KIND_F32
            && old_rot->u.seq.items[i - 1].kind == TR_CK_KIND_F32)
            old_rot->u.seq.items[i].u.f32 = old_rot->u.seq.items[i - 1].u.f32;
        if (old_dir && (old_dir->kind == TR_CK_KIND_ARRAY || old_dir->kind == TR_CK_KIND_LIST)
            && i < old_dir->n
            && old_dir->u.seq.items[i].kind == TR_CK_KIND_I32
            && old_dir->u.seq.items[i - 1].kind == TR_CK_KIND_I32)
            old_dir->u.seq.items[i].u.i32 = old_dir->u.seq.items[i - 1].u.i32;
    }
    if (old_pos->u.seq.items[10].kind == TR_CK_KIND_VEC2) {
        old_pos->u.seq.items[10].u.vec2.x = pos9.x;
        old_pos->u.seq.items[10].u.vec2.y = pos9.y;
    }
    if (old_rot && old_rot->n > 10 && old_rot->u.seq.items[10].kind == TR_CK_KIND_F32)
        old_rot->u.seq.items[10].u.f32 = rot9;
    if (old_dir && old_dir->n > 10 && old_dir->u.seq.items[10].kind == TR_CK_KIND_I32)
        old_dir->u.seq.items[10].u.i32 = dir9;
    return TR_TICK_OK;
}

static void gore_mul_scale(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *scale;

    if (!obj)
        return;
    scale = ck_obj_field(obj, "scale");
    if (scale && scale->kind == TR_CK_KIND_F32)
        scale->u.f32 *= s;

}

/* TrailCacheLength can exceed the harvested bind cap of 10. Shift the
 * unbound tail in the checkpoint tree so store's prefix write matches a
 * full-length oldPos/oldRot/oldSpriteDirection rotate. Projectile.cs 13405. */
static int shift_ck_array_tail(tr_ck_value_t *arr, int32_t bound)
{
    int32_t i;
    if (!arr)
        return -1;
    if (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        return -1;
    if (arr->n <= bound)
        return 0;
    for (i = arr->n - 1; i >= bound; i--)
        arr->u.seq.items[i] = arr->u.seq.items[i - 1];
    return 0;
}

static int shift_extra_proj_trail(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *field;
    const char *names[3] = { "oldPos", "oldRot", "oldSpriteDirection" };
    int i;

    if (!sim || !sim->ck || slot < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "trail tail has no sim");
    f = ck_find_field(&sim->ck->bin_section[3], "Main.projectile");
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.projectile missing for trail tail Projectile.cs 13439");
    arr = &f->value;
    if ((arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || slot >= arr->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.projectile slot for trail tail Projectile.cs 13439");
    obj = &arr->u.seq.items[slot];
    if (obj->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.projectile[%d] not an object Projectile.cs 13439",
                                (int)slot);
    for (i = 0; i < 3; i++) {
        field = ck_obj_field(obj, names[i]);
        if (!field)
            continue;
        /* Bound 11: extra[11..] copy extra-to-extra. extra[10] is filled
         * from sim.old_*[9] so a second extraUpdates pass does not reread
         * a stale checkpoint prefix. Projectile.cs 13439. */
        if (shift_ck_array_tail(field, 11) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.projectile[%d].%s trail tail Projectile.cs 13439",
                                    (int)slot, names[i]);
    }
    return TR_TICK_OK;
}

static int link_extra_proj_trail_from_sim(tr_tick_sim_t *sim, int32_t slot,
                                          const tr_tick_projectile_t *proj)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *field;
    tr_ck_value_t *v;

    if (!sim || !sim->ck || !proj || slot < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "trail link has no sim");
    f = ck_find_field(&sim->ck->bin_section[3], "Main.projectile");
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.projectile missing for trail link Projectile.cs 13439");
    arr = &f->value;
    if ((arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || slot >= arr->n)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[slot];
    if (obj->kind != TR_CK_KIND_OBJECT)
        return TR_TICK_OK;
    field = ck_obj_field(obj, "oldPos");
    if (field && (field->kind == TR_CK_KIND_ARRAY || field->kind == TR_CK_KIND_LIST)
        && field->n > 10) {
        v = &field->u.seq.items[10];
        if (v->kind == TR_CK_KIND_VEC2) {
            v->u.vec2.x = proj->old_pos[9].x;
            v->u.vec2.y = proj->old_pos[9].y;
        }
    }
    field = ck_obj_field(obj, "oldRot");
    if (field && (field->kind == TR_CK_KIND_ARRAY || field->kind == TR_CK_KIND_LIST)
        && field->n > 10) {
        v = &field->u.seq.items[10];
        if (v->kind == TR_CK_KIND_F32)
            v->u.f32 = proj->old_rot[9];
    }
    field = ck_obj_field(obj, "oldSpriteDirection");
    if (field && (field->kind == TR_CK_KIND_ARRAY || field->kind == TR_CK_KIND_LIST)
        && field->n > 10) {
        v = &field->u.seq.items[10];
        if (v->kind == TR_CK_KIND_I32)
            v->u.i32 = proj->old_sprite_direction[9];
    }
    return TR_TICK_OK;
}

static int add_extra_proj_trail_pos(tr_tick_sim_t *sim, int32_t slot,
                                    float dx, float dy)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *field;
    int32_t i;

    /* TrailingMode 4 player-follow add on unbound oldPos[10..]. Projectile.cs 13445. */
    if (dx == 0.0f && dy == 0.0f)
        return TR_TICK_OK;
    if (!sim || !sim->ck || slot < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "trail add has no sim");
    f = ck_find_field(&sim->ck->bin_section[3], "Main.projectile");
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.projectile missing for trail add Projectile.cs 13445");
    arr = &f->value;
    if ((arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || slot >= arr->n)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[slot];
    if (obj->kind != TR_CK_KIND_OBJECT)
        return TR_TICK_OK;
    field = ck_obj_field(obj, "oldPos");
    if (!field
        || (field->kind != TR_CK_KIND_ARRAY && field->kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    for (i = 10; i < field->n; i++) {
        tr_ck_value_t *v = &field->u.seq.items[i];
        if (v->kind != TR_CK_KIND_VEC2)
            continue;
        if (v->u.vec2.x == 0.0f && v->u.vec2.y == 0.0f)
            continue;
        v->u.vec2.x += dx;
        v->u.vec2.y += dy;
    }
    return TR_TICK_OK;
}

static int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int ck_set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || (f->kind != TR_CK_KIND_U8 && f->kind != TR_CK_KIND_I8))
        return -1;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else
        f->i8v = (int8_t)v;
    return 0;
}

static int ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int dust_sentinel_mul_scale(tr_tick_sim_t *sim, float s)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *scale;

    /* Dust.NewDust cull returns 6000; later writes still land. Dust.cs 164. */
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    if (f->value.n < 6001)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[6000];
    scale = ck_obj_field(obj, "scale");
    if (scale && scale->kind == TR_CK_KIND_F32)
        scale->u.f32 *= s;
    return TR_TICK_OK;
}

static int dust_sentinel_mul_vel(tr_tick_sim_t *sim, float sx, float sy, int no_gravity)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    tr_ck_value_t *ng;

    /* Dust.NewDust cull returns 6000; later writes still land. Dust.cs 164. */
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    if (f->value.n < 6001)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[6000];
    if (no_gravity) {
        ng = ck_obj_field(obj, "noGravity");
        if (ng && ng->kind == TR_CK_KIND_BOOL)
            ng->b = 1u;
    }
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= sx;
        vel->u.vec2.y *= sy;
    }
    return TR_TICK_OK;
}

static int dust_sentinel_set_vel(tr_tick_sim_t *sim, float x, float y)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;

    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    if (f->value.n < 6001)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[6000];
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x = x;
        vel->u.vec2.y = y;
    }
    return TR_TICK_OK;
}

static int dust_sentinel_add_vel(tr_tick_sim_t *sim, float dx, float dy)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;

    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    if (f->value.n < 6001)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[6000];
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x += dx;
        vel->u.vec2.y += dy;
    }
    return TR_TICK_OK;
}

static int dust_sentinel_no_gravity(tr_tick_sim_t *sim)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *ng;

    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return TR_TICK_OK;
    if (f->value.n < 6001)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[6000];
    ng = ck_obj_field(obj, "noGravity");
    if (ng && ng->kind == TR_CK_KIND_BOOL)
        ng->b = 1u;
    return TR_TICK_OK;
}

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float hw, float hh,
                                            uint32_t site)
{
    /* Utils.NextVector2Circular. Utils.cs 762-763. */
    float two_pi;
    float ang;
    float mag;
    double rad;
    tr_tick_vec2_t v;

    two_pi = (float)3.14159265358979323846 * 2.0f;
    ang = two_pi * rng_next_float(sim, site);
    mag = rng_next_float(sim, site);
    rad = (double)ang;
    v.x = (float)cos(rad) * hw * mag;
    v.y = (float)sin(rad) * hh * mag;
    return v;
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_slot)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;

    /* Gore.NewGore. Gore.cs 1092-1151. netMode 2 returns 600 before RNG;
     * identity netMode is 0, so the body runs. ChildSafety.Disabled is true. */
    if (out_slot)
        *out_slot = 600;
    if (type <= 0)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 56772");
    arr = &f->value;
    num = 600;
    for (i = 0; i < arr->n && i < 600; i++) {
        tr_ck_value_t *active;
        obj = &arr->u.seq.items[i];
        active = ck_obj_field(obj, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (out_slot)
        *out_slot = num;
    if (num == 600)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        ck_set_u8(frame, "ColumnCount", 1);
        ck_set_u8(frame, "RowCount", 1);
        ck_set_u8(frame, "_currentColumn", 0);
        ck_set_u8(frame, "_currentRow", 0);
    }
    ck_set_u8(obj, "frameCounter", 0);
    ck_set_bool(obj, "behindTiles", 0);
    ck_set_f32(obj, "light", 0.0f);
    ck_set_vec2(obj, "position", x, y);
    dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    vy -= (float)dy * 0.1f;
    vx += (float)dx * 0.1f;
    ck_set_vec2(obj, "velocity", vx, vy);
    ck_set_i32(obj, "type", type);
    ck_set_bool(obj, "active", 1);
    ck_set_i32(obj, "alpha", 0);
    ck_set_f32(obj, "rotation", 0.0f);
    ck_set_f32(obj, "scale", scale);
    if (sim->world.gore_gore_time == 0 || type == 11 || type == 12
        || type == 13 || type == 16 || type == 17 || type == 61
        || type == 62 || type == 63 || type == 99 || type == 220
        || type == 221 || type == 222 || type == 435 || type == 436
        || type == 437 || (type >= 861 && type <= 862)) {
        ck_set_bool(obj, "sticky", 0);
    } else if (type >= 375 && type <= 377) {
        ck_set_bool(obj, "sticky", 0);
        ck_set_i32(obj, "alpha", 100);
    } else {
        ck_set_bool(obj, "sticky", 1);
        ck_set_i32(obj, "timeLeft", sim->world.gore_gore_time);
    }
    return TR_TICK_OK;
}

static tr_ck_value_t *gore_slot_obj(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_field_t *f;

    if (slot < 0 || slot >= 600)
        return NULL;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || slot >= f->value.n)
        return NULL;
    return &f->value.u.seq.items[slot];
}

static void gore_add_vel(tr_ck_value_t *obj, float dx, float dy)
{
    tr_ck_value_t *vel;

    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x += dx;
        vel->u.vec2.y += dy;
    }
}

static void gore_mul_vel(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *vel;

    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= s;
        vel->u.vec2.y *= s;
    }
}


static int dust_dummy_perfect(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                              tr_tick_vec2_t vel)
{
    /* NewDustPerfect writes Main.dust[6000] after a culled NewDust.
     * Dust.cs 98-105. Unbound Main.dust stays in collections. */
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int32_t i;

    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDustPerfect Dust.cs 100");
    slot = &arr->u.seq.items[6000];
    if (slot->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    v->u.vec2.x = pos.x;
    v->u.vec2.y = pos.y;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x = vel.x;
    v->u.vec2.y = vel.y;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    return TR_TICK_OK;
}

int tr_projectile_dust_dummy_no_gravity(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int32_t i;

    /* Culled Dust.NewDust returns 6000; callers still write noGravity. */
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for culled NewDust Dust.cs 165");
    slot = &arr->u.seq.items[6000];
    if (slot->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    return TR_TICK_OK;
}

static int dust_dummy_scale_velocity(tr_tick_sim_t *sim, float scale)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int32_t i;

    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for culled NewDust Dust.cs 165");
    slot = &arr->u.seq.items[6000];
    if (slot->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x *= scale;
    v->u.vec2.y *= scale;
    return TR_TICK_OK;
}

static int new_dust_perfect_unity_y(tr_tick_sim_t *sim, tr_tick_vec2_t center,
                                    float turns, float mag0, float mag_span,
                                    uint32_t site)
{
    /* Projectile.cs 54839-54845. UnitY.RotatedBy(turns*2pi + NextFloat*0.5)
     * * (mag0 + NextFloat*mag_span). Utils.cs 966-974. */
    float two_pi;
    float ang;
    float mag;
    double rad;
    float c;
    float s;
    tr_tick_vec2_t vel;
    int rc;

    two_pi = (float)3.14159265358979323846 * 2.0f;
    ang = turns * two_pi + rng_next_float(sim, site) * 0.5f;
    mag = mag0 + rng_next_float(sim, site) * mag_span;
    rad = (double)ang;
    c = (float)cos(rad);
    s = (float)sin(rad);
    vel.x = -s * mag;
    vel.y = c * mag;
    rc = dust_dummy_perfect(sim, center, vel);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static int item_apply_defaults(tr_tick_item_t *it, uint32_t id)
{
    /* Item.SetDefaults dump. Item.cs 48324. Prefix(0) is a no-op. */
    memset(it, 0, sizeof(*it));
    it->active = tr_item_defaults_active(id) ? 1 : 0;
    it->direction = tr_item_defaults_direction(id);
    it->entity_id = tr_item_defaults_entity_id(id);
    it->height = tr_item_defaults_height(id);
    it->honey_wet = tr_item_defaults_honey_wet(id) ? 1 : 0;
    it->lava_wet = tr_item_defaults_lava_wet(id) ? 1 : 0;
    it->old_direction = tr_item_defaults_old_direction(id);
    it->old_position.x = f32_from_bits(tr_item_defaults_old_position_x_bits(id));
    it->old_position.y = f32_from_bits(tr_item_defaults_old_position_y_bits(id));
    it->old_velocity.x = f32_from_bits(tr_item_defaults_old_velocity_x_bits(id));
    it->old_velocity.y = f32_from_bits(tr_item_defaults_old_velocity_y_bits(id));
    it->position.x = f32_from_bits(tr_item_defaults_position_x_bits(id));
    it->position.y = f32_from_bits(tr_item_defaults_position_y_bits(id));
    it->shimmer_wet = tr_item_defaults_shimmer_wet(id) ? 1 : 0;
    it->velocity.x = f32_from_bits(tr_item_defaults_velocity_x_bits(id));
    it->velocity.y = f32_from_bits(tr_item_defaults_velocity_y_bits(id));
    it->wet = tr_item_defaults_wet(id) ? 1 : 0;
    it->wet_count = (uint8_t)tr_item_defaults_wet_count(id);
    it->who_am_i = tr_item_defaults_who_am_i(id);
    it->width = tr_item_defaults_width(id);
    it->bestiary_notes = -1;
    it->dd2_summon = tr_item_defaults_dd2_summon(id) ? 1 : 0;
    it->armor_penetration = tr_item_defaults_armor_penetration(id);
    it->name_override = -1;
    it->accessory = tr_item_defaults_accessory(id) ? 1 : 0;
    it->alpha = tr_item_defaults_alpha(id);
    it->ammo = tr_item_defaults_ammo(id);
    it->auto_reuse = tr_item_defaults_auto_reuse(id) ? 1 : 0;
    it->axe = tr_item_defaults_axe(id);
    it->back_slot = tr_item_defaults_back_slot(id);
    it->bait = tr_item_defaults_bait(id);
    it->balloon_slot = tr_item_defaults_balloon_slot(id);
    it->beard_slot = tr_item_defaults_beard_slot(id);
    it->being_grabbed = tr_item_defaults_being_grabbed(id) ? 1 : 0;
    it->body_slot = tr_item_defaults_body_slot(id);
    it->buff_time = (int32_t)tr_item_defaults_buff_time(id);
    it->buff_type = tr_item_defaults_buff_type(id);
    it->buy = tr_item_defaults_buy(id) ? 1 : 0;
    it->buy_once = tr_item_defaults_buy_once(id) ? 1 : 0;
    it->cart_track = tr_item_defaults_cart_track(id) ? 1 : 0;
    it->channel = tr_item_defaults_channel(id) ? 1 : 0;
    it->chlorophyte_extractinator_consumable =
        tr_item_defaults_chlorophyte_extractinator_consumable(id) ? 1 : 0;
    it->color.r = (uint8_t)tr_item_defaults_color_r(id);
    it->color.g = (uint8_t)tr_item_defaults_color_g(id);
    it->color.b = (uint8_t)tr_item_defaults_color_b(id);
    it->color.a = (uint8_t)tr_item_defaults_color_a(id);
    it->consumable = tr_item_defaults_consumable(id) ? 1 : 0;
    it->create_tile = tr_item_defaults_create_tile(id);
    it->create_wall = tr_item_defaults_create_wall(id);
    it->crit = tr_item_defaults_crit(id);
    it->current_use_animation_compensation =
        tr_item_defaults_current_use_animation_compensation(id);
    it->damage = tr_item_defaults_damage(id);
    it->defense = tr_item_defaults_defense(id);
    it->dungeon_price = (int32_t)tr_item_defaults_dungeon_price(id);
    it->dye = tr_item_defaults_dye(id);
    it->eclipse_mothron_price = (int32_t)tr_item_defaults_eclipse_mothron_price(id);
    it->eclipse_post_plantera_price =
        (int32_t)tr_item_defaults_eclipse_post_plantera_price(id);
    it->eclipse_price = (int32_t)tr_item_defaults_eclipse_price(id);
    it->expert = tr_item_defaults_expert(id) ? 1 : 0;
    it->expert_only = tr_item_defaults_expert_only(id) ? 1 : 0;
    it->face_slot = tr_item_defaults_face_slot(id);
    it->favorited = tr_item_defaults_favorited(id) ? 1 : 0;
    it->fishing_pole = tr_item_defaults_fishing_pole(id);
    it->flame = tr_item_defaults_flame(id) ? 1 : 0;
    it->front_slot = tr_item_defaults_front_slot(id);
    it->glow_mask = tr_i32_to_i16(tr_item_defaults_glow_mask(id));
    it->hair_dye = tr_item_defaults_hair_dye(id);
    it->hammer = tr_item_defaults_hammer(id);
    it->hand_off_slot = tr_item_defaults_hand_off_slot(id);
    it->hand_on_slot = tr_item_defaults_hand_on_slot(id);
    it->has_vanity_effects = tr_item_defaults_has_vanity_effects(id) ? 1 : 0;
    it->head_slot = tr_item_defaults_head_slot(id);
    it->heal_life = tr_item_defaults_heal_life(id);
    it->heal_mana = tr_item_defaults_heal_mana(id);
    it->hell_price = (int32_t)tr_item_defaults_hell_price(id);
    it->hold_style = tr_item_defaults_hold_style(id);
    it->instanced = tr_item_defaults_instanced(id) ? 1 : 0;
    it->keep_time = tr_item_defaults_keep_time(id);
    it->knock_back = f32_from_bits(tr_item_defaults_knock_back_bits(id));
    it->leg_slot = tr_item_defaults_leg_slot(id);
    it->life_regen = tr_item_defaults_life_regen(id);
    it->make_npc = tr_item_defaults_make_npc(id);
    it->mana = tr_item_defaults_mana(id);
    it->mana_increase = tr_item_defaults_mana_increase(id);
    it->master = tr_item_defaults_master(id) ? 1 : 0;
    it->master_only = tr_item_defaults_master_only(id) ? 1 : 0;
    it->material = tr_item_defaults_material(id) ? 1 : 0;
    it->max_stack = tr_item_defaults_max_stack(id);
    it->mech = tr_item_defaults_mech(id) ? 1 : 0;
    it->mount_type = tr_item_defaults_mount_type(id);
    it->neck_slot = tr_item_defaults_neck_slot(id);
    it->net_id = tr_item_defaults_net_id(id);
    it->new_and_shiny = tr_item_defaults_new_and_shiny(id) ? 1 : 0;
    it->no_grab_delay = tr_item_defaults_no_grab_delay(id);
    it->no_melee = tr_item_defaults_no_melee(id) ? 1 : 0;
    it->no_use_graphic = tr_item_defaults_no_use_graphic(id) ? 1 : 0;
    it->no_wet = tr_item_defaults_no_wet(id) ? 1 : 0;
    it->not_ammo = tr_item_defaults_not_ammo(id) ? 1 : 0;
    it->own_ignore = tr_item_defaults_own_ignore(id);
    it->own_time = tr_item_defaults_own_time(id);
    it->paint = (uint8_t)tr_item_defaults_paint(id);
    it->paint_coating = (uint8_t)tr_item_defaults_paint_coating(id);
    it->pick = tr_item_defaults_pick(id);
    it->place_style = tr_item_defaults_place_style(id);
    it->player_index_the_item_is_reserved_for =
        tr_item_defaults_player_index_the_item_is_reserved_for(id);
    it->potion = tr_item_defaults_potion(id) ? 1 : 0;
    it->prefix = tr_item_defaults_prefix(id);
    it->queen_bee_price = (int32_t)tr_item_defaults_queen_bee_price(id);
    it->quest_item = tr_item_defaults_quest_item(id) ? 1 : 0;
    it->rare = tr_item_defaults_rare(id);
    it->reuse_delay = tr_item_defaults_reuse_delay(id);
    it->scale = f32_from_bits(tr_item_defaults_scale_bits(id));
    it->sentry = tr_item_defaults_sentry(id) ? 1 : 0;
    it->shadow_orb_price = (int32_t)tr_item_defaults_shadow_orb_price(id);
    it->shield_slot = tr_item_defaults_shield_slot(id);
    it->shimmer_time = f32_from_bits(tr_item_defaults_shimmer_time_bits(id));
    it->shimmered = tr_item_defaults_shimmered(id) ? 1 : 0;
    it->shoe_slot = tr_item_defaults_shoe_slot(id);
    it->shoot = tr_item_defaults_shoot(id);
    it->shoot_speed = f32_from_bits(tr_item_defaults_shoot_speed_bits(id));
    it->shoots_every_use = tr_item_defaults_shoots_every_use(id) ? 1 : 0;
    it->shop_custom_price = 0;
    it->shop_special_currency = tr_item_defaults_shop_special_currency(id);
    it->social = tr_item_defaults_social(id) ? 1 : 0;
    it->stack = tr_item_defaults_stack(id);
    it->string_color = tr_item_defaults_string_color(id);
    it->tile_boost = tr_item_defaults_tile_boost(id);
    it->tile_wand = tr_item_defaults_tile_wand(id);
    it->time_left_in_which_the_item_cannot_be_taken_by_enemies =
        tr_item_defaults_time_left_in_which_the_item_cannot_be_taken_by_enemies(id);
    it->time_since_item_spawned = tr_item_defaults_time_since_item_spawned(id);
    it->time_since_the_item_has_been_reserved_for_someone =
        tr_item_defaults_time_since_the_item_has_been_reserved_for_someone(id);
    it->tooltip_context = tr_item_defaults_tooltip_context(id);
    it->type = tr_item_defaults_type(id);
    it->unique_stack = tr_item_defaults_unique_stack(id) ? 1 : 0;
    it->use_ammo = tr_item_defaults_use_ammo(id);
    it->use_animation = tr_item_defaults_use_animation(id);
    it->use_style = tr_item_defaults_use_style(id);
    it->use_time = tr_item_defaults_use_time(id);
    it->use_turn = tr_item_defaults_use_turn(id) ? 1 : 0;
    it->value = (int32_t)tr_item_defaults_value(id);
    it->vanity = tr_item_defaults_vanity(id) ? 1 : 0;
    it->waist_slot = tr_item_defaults_waist_slot(id);
    it->wing_slot = tr_item_defaults_wing_slot(id);
    it->worn_armor = tr_item_defaults_worn_armor(id) ? 1 : 0;
    return TR_TICK_OK;
}

static void construct_new_item(tr_tick_item_t *it);

static int item_new_item(tr_tick_sim_t *sim, int32_t x, int32_t y,
                         int32_t width, int32_t height, int32_t type,
                         int32_t stack, int clear_grab)
{
    tr_tick_item_t *it;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int32_t slot;
    int32_t n;
    int found;

    /* Item.NewItem_Inner Item.cs 50476-50572. Prefix(0) returns false. */
    if (sim->world.item_new_item_disabled)
        return TR_TICK_OK;
    if (type <= 0 || type >= TR_ITEM_DEFAULTS_COUNT) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.NewItem type=%d Item.cs 50470",
                                (int)type);
    }
    if (sim->world.item_cached_item_spawns_by_type[type] != -1) {
        sim->world.item_cached_item_spawns_by_type[type] += stack;
        return TR_TICK_OK;
    }
    /* Item.cs 50525. Dummy slot is replaced with `new Item()` first. */
    if (sim->item_count > 400)
        construct_new_item(&sim->items[400]);
    n = sim->item_count;
    if (n > 400)
        n = 400;
    found = 0;
    for (slot = 0; slot < n; slot++) {
        if (!sim->items[slot].active
            && sim->world.time_item_slot_cannot_be_reused_for[slot] == 0) {
            found = 1;
            break;
        }
    }
    if (!found) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.NewItem no free slot Item.cs 50575");
    }
    sim->world.time_item_slot_cannot_be_reused_for[slot] = 0;
    it = &sim->items[slot];
    item_apply_defaults(it, (uint32_t)type);
    /* ResetStats leftovers SetDefaults dump does not always capture.
     * Item.cs 48573-48632. */
    it->tooltip_context = -1;
    it->bestiary_notes = -1;
    it->name_override = -1;
    it->shop_special_currency = -1;
    it->hair_dye = -1;
    it->tile_wand = -1;
    it->mount_type = -1;
    it->own_ignore = -1;
    it->who_am_i = 0;
    it->stack = stack;
    it->position.x = (float)(x + width / 2 - it->width / 2);
    it->position.y = (float)(y + height / 2 - it->height / 2);
    fill_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    it->wet = tr_collision_wet_collision(&ctx, pos, it->width, it->height)
        ? 1 : 0;
    it->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 50549u)
        * 0.1f;
    it->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -40, -15, 50550u)
        * 0.1f;
    it->active = 1;
    it->time_since_item_spawned = tr_item_sets_overflow_protection_time_offset(type);
    sim->world.item_number_of_new_items++;
    if (clear_grab && !tr_item_sets_never_appears_as_new_in_inventory(type))
        it->new_and_shiny = 1;
    if (sim->world.net_mode == 0)
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
    if (clear_grab)
        it->no_grab_delay = 0;
    return TR_TICK_OK;
}

static int style35_kill_drop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t coil;
    int32_t leftover;
    int32_t x;
    int32_t y;
    int32_t stack;

    /* Projectile.cs 57315-57356. */
    coil = 0;
    leftover = 0;
    if (proj->type == 171) {
        coil = 985;
        leftover = 965;
    } else if (proj->type == 475) {
        coil = 3005;
        leftover = 2996;
    } else if (proj->type == 505) {
        coil = 3079;
        leftover = 3077;
    } else if (proj->type == 506) {
        coil = 3080;
        leftover = 3078;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill drop type=%d Projectile.cs 57315",
                                (int)proj->type);
    }
    x = tr_f32_to_i32(proj->position.x);
    y = tr_f32_to_i32(proj->position.y);
    if (proj->ai[1] == 0.0f)
        return item_new_item(sim, x, y, proj->width, proj->height, coil, 1, 1);
    if (proj->ai[1] < 10.0f) {
        stack = tr_f32_to_i32(10.0f - proj->ai[1]);
        if (stack < 1)
            stack = 1;
        return item_new_item(sim, x, y, proj->width, proj->height, leftover,
                             stack, 1);
    }
    return TR_TICK_OK;
}

static int kill_star_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int i;
    int rc;
    float f;

    /* Projectile.cs 54826-54884. Sound skipped under dedServ. */
    if (proj->type == 12) {
        tr_tick_vec2_t center;

        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Kill Dust.NewDust on-screen Projectile.cs 54836");
        }
        center.x = proj->position.x + (float)(proj->width / 2);
        center.y = proj->position.y + (float)(proj->height / 2);
        /* NewDustPerfect argument RNG plus dummy-slot writes. Projectile.cs 54839-54845. */
        for (f = 0.0f; f < 1.0f; f += 0.125f) {
            rc = new_dust_perfect_unity_y(sim, center, f, 4.0f, 4.0f, 54840u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (f = 0.0f; f < 1.0f; f += 0.25f) {
            rc = new_dust_perfect_unity_y(sim, center, f, 2.0f, 3.0f, 54844u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (star_screen_intersects(sim, proj)) {
            for (i = 0; i < 7; i++) {
                /* NextVector2CircularEdge: NextFloat then SelectRandom Next(8). */
                (void)rng_next_float(sim, 54850u);
                (void)tr_rng_next_max(&sim->main_rand, 8, 54850u);
                gore_new_rng(sim, 54850u);
            }
        }
    } else if (proj->type == 9) {
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Kill Dust.NewDust on-screen Projectile.cs 54864");
        }
        for (i = 0; i < 3; i++) {
            (void)tr_rng_next_range(&sim->main_rand, 16, 18, 54868u);
            gore_new_rng(sim, 54872u);
        }
    }
    return TR_TICK_OK;
}

static void construct_new_item(tr_tick_item_t *it)
{
    /* `new Item()` field initializers. Entity.cs 16-68, Item.cs 156-705.
     * Not SetDefaults(0): ResetStats is not run. */
    memset(it, 0, sizeof(*it));
    it->direction = 1;
    it->own_ignore = -1;
    it->hair_dye = -1;
    it->tile_wand = -1;
    it->tooltip_context = -1;
    it->mount_type = -1;
    it->shop_special_currency = -1;
    it->player_index_the_item_is_reserved_for = 255;
    it->bestiary_notes = -1;
    it->name_override = -1;
    it->create_tile = -1;
    it->create_wall = -1;
    it->head_slot = -1;
    it->body_slot = -1;
    it->leg_slot = -1;
    it->hand_on_slot = -1;
    it->hand_off_slot = -1;
    it->back_slot = -1;
    it->front_slot = -1;
    it->shoe_slot = -1;
    it->waist_slot = -1;
    it->wing_slot = -1;
    it->shield_slot = -1;
    it->neck_slot = -1;
    it->face_slot = -1;
    it->balloon_slot = -1;
    it->beard_slot = -1;
    it->fishing_pole = 1;
    it->scale = 1.0f;
    /* sellPrice(plat, gold, silver, copper) * 5. Item.cs 36-42, 48948. */
    it->shadow_orb_price = 75000;
    it->dungeon_price = 87500;
    it->queen_bee_price = 100000;
    it->hell_price = 125000;
    it->eclipse_price = 375000;
    it->eclipse_post_plantera_price = 500000;
    it->eclipse_mothron_price = 625000;
}

static int item_new(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t w, int32_t h,
                    int32_t type, int32_t stack)
{
    tr_tick_item_t *it;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int32_t slot;
    int32_t i;
    int rc;
    int32_t n;
    int32_t rx;
    int32_t ry;

    /* Item.NewItem. Item.cs 50480-50572. Prefix(-1) returns false for
     * stackable items before any RNG. Item.cs 1028-1029. */
    if (type <= 0)
        return TR_TICK_OK;
    /* Item.cs 50525. Dummy slot is replaced with `new Item()` first. */
    if (sim->item_count > 400)
        construct_new_item(&sim->items[400]);
    n = sim->item_count;
    if (n > 400)
        n = 400;
    slot = 400;
    for (i = 0; i < n; i++) {
        if (!sim->items[i].active && sim->world.time_item_slot_cannot_be_reused_for[i] == 0) {
            slot = i;
            break;
        }
    }
    if (slot >= 400 || slot >= n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.NewItem full Projectile.cs 46593");
    it = &sim->items[slot];
    rc = item_apply_defaults(it, (uint32_t)type);
    if (rc != TR_TICK_OK)
        return rc;
    it->stack = stack;
    it->who_am_i = 0;
    it->position.x = (float)(x + w / 2 - it->width / 2);
    it->position.y = (float)(y + h / 2 - it->height / 2);
    fill_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    it->wet = tr_collision_wet_collision(&ctx, pos, it->width, it->height) ? 1u : 0u;
    rx = tr_rng_next_range(&sim->main_rand, -30, 31, 50549u);
    ry = tr_rng_next_range(&sim->main_rand, -40, -15, 50550u);
    it->velocity.x = (float)rx * 0.1f;
    it->velocity.y = (float)ry * 0.1f;
    it->active = 1;
    it->time_since_item_spawned = tr_item_sets_overflow_protection_time_offset(type);
    sim->world.item_number_of_new_items += 1;
    if (!tr_item_sets_never_appears_as_new_in_inventory(type))
        it->new_and_shiny = 1;
    it->player_index_the_item_is_reserved_for = sim->world.my_player;
    /* TryCombiningIntoNearbyItems. Item.cs 49524. Dirt is not a coin. */
    if (it->player_index_the_item_is_reserved_for == sim->world.my_player
        && !tr_item_is_a_coin(it->type)
        && !tr_item_sets_nebula_pickup(it->type)) {
        int32_t j;
        for (j = slot + 1; j < n; j++) {
            tr_tick_item_t *other = &sim->items[j];
            float dist;
            int32_t num2;
            int32_t transfer;
            if (!other->active || other->type != it->type
                || other->shimmered != it->shimmered || other->stack <= 0
                || other->player_index_the_item_is_reserved_for
                   != it->player_index_the_item_is_reserved_for)
                continue;
            if (!tr_item_can_combine_stack_in_world(it)
                || it->stack >= it->max_stack)
                break;
            dist = fabsf(it->position.x + (float)(it->width / 2)
                         - (other->position.x + (float)(other->width / 2)))
                + fabsf(it->position.y + (float)(it->height / 2)
                        - (other->position.y + (float)(other->height / 2)));
            num2 = 30;
            if ((double)sim->world.item_number_of_new_items > 40.0)
                num2 *= 2;
            if ((double)sim->world.item_number_of_new_items > 80.0)
                num2 *= 2;
            if ((double)sim->world.item_number_of_new_items > 120.0)
                num2 *= 2;
            if ((double)sim->world.item_number_of_new_items > 160.0)
                num2 *= 2;
            if ((double)sim->world.item_number_of_new_items > 200.0)
                num2 *= 2;
            if ((double)sim->world.item_number_of_new_items > 240.0)
                num2 *= 2;
            if (!(dist < (float)num2))
                continue;
            if (it->prefix != other->prefix)
                continue;
            it->position.x = (it->position.x + other->position.x) / 2.0f;
            it->position.y = (it->position.y + other->position.y) / 2.0f;
            it->velocity.x = (it->velocity.x + other->velocity.x) / 2.0f;
            it->velocity.y = (it->velocity.y + other->velocity.y) / 2.0f;
            transfer = other->stack;
            if (transfer > it->max_stack - it->stack)
                transfer = it->max_stack - it->stack;
            it->stack += transfer;
            other->stack -= transfer;
            if (other->stack <= 0)
                other->active = 0;
        }
    }
    return TR_TICK_OK;
}

static int drop_for_tile(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type)
{
    int32_t drop = 0;

    /* KillTile_GetItemDrops. WorldGen.cs 46605-46672. Dirt and stone only. */
    if (type == 0 || type == 2 || type == 109 || type == 199 || type == 477
        || type == 492)
        drop = 2;
    else if (type == 1)
        drop = 3;
    else if (type >= 63 && type <= 68)
        drop = type - 63 + 177;
    else
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented KillTile drop type=%d WorldGen.cs 46629",
                                (int)type);
    if (drop <= 0)
        return TR_TICK_OK;
    return item_new(sim, x * 16, y * 16, 16, 16, drop, 1);
}

static int can_explode_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    uint16_t t;

    /* Projectile.CanExplodeTile. Projectile.cs 57513-57560. */
    if (!tile_in_world(w, x, y) || !tile_active_at(w, x, y))
        return 1;
    t = tile_type_at(w, x, y);
    if (t < 699 && sim->world.tile_dungeon[t])
        return 0;
    if (t < 699 && sim->world.tile_container[t])
        return 0;
    switch (t) {
    case 26:
    case 88:
    case 107:
    case 108:
    case 111:
    case 211:
    case 221:
    case 222:
    case 223:
    case 226:
    case 237:
    case 470:
    case 475:
        return 0;
    case 37:
    case 58:
        if (!sim->world.hard_mode)
            return 0;
        break;
    case 77:
        if (!sim->world.hard_mode
            && y >= sim->world.max_tiles_y - 200)
            return 0;
        break;
    case 48:
    case 232:
        if (sim->world.get_good_world)
            return 0;
        break;
    case 137:
        if (!sim->world.npc_downed_golem_boss) {
            int32_t num = tile_frame_x_at(w, x, y) / 18;
            if ((uint32_t)(num - 1) <= 3u)
                return 0;
        }
        break;
    default:
        break;
    }
    return 1;
}

static int should_wall_explode(tr_tick_sim_t *sim, float cx, float cy, int32_t radius,
                               int32_t min_i, int32_t max_i, int32_t min_j, int32_t max_j)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t i, j;

    /* Projectile.ShouldWallExplode. Projectile.cs 57490-57505. */
    for (i = min_i; i <= max_i; i++) {
        for (j = min_j; j <= max_j; j++) {
            float num = fabsf((float)i - cx / 16.0f);
            float num2 = fabsf((float)j - cy / 16.0f);
            if (sqrt((double)(num * num + num2 * num2)) < (double)radius
                && tile_in_world(w, i, j) && tile_wall_at(w, i, j) == 0)
                return 1;
        }
    }
    return 0;
}

static int explode_tiles(tr_tick_sim_t *sim, float cx, float cy, int32_t radius,
                         int32_t min_i, int32_t max_i, int32_t min_j, int32_t max_j,
                         int wall_splode)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t i, j;
    int rc;

    /* Projectile.ExplodeTiles. Projectile.cs 57566-57606. */
    for (i = min_i; i <= max_i; i++) {
        for (j = min_j; j <= max_j; j++) {
            float num = fabsf((float)i - cx / 16.0f);
            float num2 = fabsf((float)j - cy / 16.0f);
            int flag = 1;
            uint16_t t;
            if (sqrt((double)(num * num + num2 * num2)) >= (double)radius)
                continue;
            if (tile_in_world(w, i, j) && tile_active_at(w, i, j)) {
                flag = can_explode_tile(sim, i, j);
                if (flag) {
                    t = tile_type_at(w, i, j);
                    /* Dirt and stone: drop then KillTile noItem. Dust for
                     * these types has no genRand; NewDust is culled. */
                    if (t != 0 && t != 1 && !(t >= 63 && t <= 68)) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "unimplemented ExplodeTiles KillTile type=%d Projectile.cs 57580",
                                                (int)t);
                    }
                    rc = drop_for_tile(sim, i, j, (int32_t)t);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = tr_tick_kill_tile_noitem(sim, i, j);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            if (!flag)
                continue;
            if (wall_splode) {
                int32_t k, l;
                for (k = i - 1; k <= i + 1; k++) {
                    for (l = j - 1; l <= j + 1; l++) {
                        if (tile_in_world(w, k, l) && tile_wall_at(w, k, l) > 0) {
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "unimplemented ExplodeTiles KillWall Projectile.cs 57596");
                        }
                    }
                }
            }
        }
    }
    return TR_TICK_OK;
}

static int explode_cracked_tiles(tr_tick_sim_t *sim, float cx, float cy,
                                 int32_t radius, int32_t min_i, int32_t max_i,
                                 int32_t min_j, int32_t max_j)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t i, j;

    /* Projectile.ExplodeCrackedTiles. Projectile.cs 57608-57623. */
    for (i = min_i; i <= max_i; i++) {
        for (j = min_j; j <= max_j; j++) {
            float num = fabsf((float)i - cx / 16.0f);
            float num2 = fabsf((float)j - cy / 16.0f);
            if (sqrt((double)(num * num + num2 * num2)) >= (double)radius)
                continue;
            if (!tile_in_world(w, i, j) || !tile_active_at(w, i, j))
                continue;
            if (tile_type_at(w, i, j) < 699 && sim->world.tile_cracked[tile_type_at(w, i, j)]) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented ExplodeCrackedTiles KillTile Projectile.cs 57616");
            }
        }
    }
    return TR_TICK_OK;
}

static int kill_style16_visual(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    int32_t gt;

    /* Projectile.cs 56744-56791 and 56815-56867. Sound skipped. NewDust
     * culled. Gore.NewGore runs at netMode 0. */
    if (proj->type == 28 || proj->type == 30 || proj->type == 37) {
        tr_projectile_resize(proj, 22, 22);
        /* Projectile.cs 56756-56770. NewDust is culled; velocity/noGravity
         * writes still land on dust[6000]. */
        for (n = 0; n < 20; n++) {
            rc = dust_sentinel_mul_vel(sim, 1.4f, 1.4f, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 10; n++) {
            rc = dust_sentinel_mul_vel(sim, 5.0f, 5.0f, 1);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_sentinel_mul_vel(sim, 3.0f, 3.0f, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 4; n++) {
            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56772u);
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f,
                          gt, 1.0f, NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* Velocity *= 0.4 then +/- 1 on X/Y is presentation on the gore
         * object already written; gore_new stored the post-Next velocity.
         * C# applies *0.4 and +/-1 after NewGore. Patch those fields. */
        {
            tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
            int32_t gi;
            int32_t found = 0;
            if (f && f->value.kind == TR_CK_KIND_ARRAY) {
                for (gi = 0; gi < f->value.n && found < 4; gi++) {
                    tr_ck_value_t *obj = &f->value.u.seq.items[gi];
                    tr_ck_value_t *active = ck_obj_field(obj, "active");
                    tr_ck_value_t *vel;
                    if (!active || active->kind != TR_CK_KIND_BOOL || !active->b)
                        continue;
                    vel = ck_obj_field(obj, "velocity");
                    if (!vel || vel->kind != TR_CK_KIND_VEC2)
                        continue;
                    vel->u.vec2.x *= 0.4f;
                    vel->u.vec2.y *= 0.4f;
                    if (found == 0) {
                        vel->u.vec2.x += 1.0f;
                        vel->u.vec2.y += 1.0f;
                    } else if (found == 1) {
                        vel->u.vec2.x -= 1.0f;
                        vel->u.vec2.y += 1.0f;
                    } else if (found == 2) {
                        vel->u.vec2.x += 1.0f;
                        vel->u.vec2.y -= 1.0f;
                    } else {
                        vel->u.vec2.x -= 1.0f;
                        vel->u.vec2.y -= 1.0f;
                    }
                    found++;
                }
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 29) {
        tr_projectile_resize(proj, 200, 200);
        for (n = 0; n < 8; n++) {
            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 56843u);
            rc = gore_new(sim, proj->position.x + (float)(proj->width / 2) - 24.0f,
                          proj->position.y + (float)(proj->height / 2) - 24.0f,
                          0.0f, 0.0f, gt, 1.5f, NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
        tr_projectile_resize(proj, 10, 10);
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Kill visual type=%d Projectile.cs 56744",
                            (int)proj->type);
}

static int kill_style49_visual(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    int32_t gt;
    int32_t slot;
    int32_t slots[4];
    float ivx;
    float ivy;
    tr_ck_value_t *obj;

    /* Projectile.cs 54886-54943. Sound skipped under dedServ. Dust.NewDust
     * screen-culls before RNG. Gore.NewGore runs at netMode 0. */
    if (proj->ai[0] == -3.0f)
        return TR_TICK_OK;
    /* SoundEngine.PlaySound(4, ...) then Item14. SoundEngine.cs 87. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen Projectile.cs 54897");
    }
    ivx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 54889u) * 0.2f;
    ivy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 54889u) * 0.2f;
    rc = gore_new(sim, proj->position.x, proj->position.y, ivx, ivy, 76, 1.0f,
                  &slot);
    if (rc != TR_TICK_OK)
        return rc;
    gore_add_vel(gore_slot_obj(sim, slot),
                 -(proj->velocity.x * 0.5f), -(proj->velocity.y * 0.5f));
    ivx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 54892u) * 0.2f;
    ivy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 54892u) * 0.2f;
    rc = gore_new(sim, proj->position.x, proj->position.y, ivx, ivy, 77, 1.0f,
                  &slot);
    if (rc != TR_TICK_OK)
        return rc;
    gore_add_vel(gore_slot_obj(sim, slot),
                 -(proj->velocity.x * 0.5f), -(proj->velocity.y * 0.5f));
    for (n = 0; n < 20; n++) {
        rc = dust_sentinel_mul_vel(sim, 1.4f, 1.4f, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 10; n++) {
        rc = dust_sentinel_mul_vel(sim, 5.0f, 5.0f, 1);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_sentinel_mul_vel(sim, 3.0f, 3.0f, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 4; n++) {
        gt = tr_rng_next_range(&sim->main_rand, 61, 64, 54912u);
        rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f, gt,
                      1.0f, &slots[n]);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 4; n++) {
        obj = gore_slot_obj(sim, slots[n]);
        gore_mul_vel(obj, 0.4f);
        if (n == 0)
            gore_add_vel(obj, 1.0f, 1.0f);
        else if (n == 1)
            gore_add_vel(obj, -1.0f, 1.0f);
        else if (n == 2)
            gore_add_vel(obj, 1.0f, -1.0f);
        else
            gore_add_vel(obj, -1.0f, -1.0f);
    }
    if (proj->damage > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type 281 Damage Projectile.cs 54932");
    }
    return TR_TICK_OK;
}

static int kill_explode_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t radius;
    int32_t min_i, max_i, min_j, max_j;
    float cx, cy;
    int wall;

    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;
    if (proj->type == 30 || proj->type == 517 || proj->type == 397
        || proj->type == 588) {
        /* Projectile.cs 57067-57086. */
        radius = 4;
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        min_i = tr_f32_to_i32(cx / 16.0f - (float)radius);
        max_i = tr_f32_to_i32(cx / 16.0f + (float)radius);
        min_j = tr_f32_to_i32(cy / 16.0f - (float)radius);
        max_j = tr_f32_to_i32(cy / 16.0f + (float)radius);
        if (min_i < 0)
            min_i = 0;
        if (max_i > sim->world.max_tiles_x)
            max_i = sim->world.max_tiles_x;
        if (min_j < 0)
            min_j = 0;
        if (max_j > sim->world.max_tiles_y)
            max_j = sim->world.max_tiles_y;
        return explode_cracked_tiles(sim, cx, cy, radius, min_i, max_i, min_j, max_j);
    }
    if (proj->type == 28 || proj->type == 29 || proj->type == 37) {
        /* Projectile.cs 57089-57138. */
        radius = 3;
        if (proj->type == 28 || proj->type == 37)
            radius = 4;
        if (proj->type == 29)
            radius = 7;
        cx = proj->position.x;
        cy = proj->position.y;
        min_i = tr_f32_to_i32(cx / 16.0f - (float)radius);
        max_i = tr_f32_to_i32(cx / 16.0f + (float)radius);
        min_j = tr_f32_to_i32(cy / 16.0f - (float)radius);
        max_j = tr_f32_to_i32(cy / 16.0f + (float)radius);
        if (min_i < 0)
            min_i = 0;
        if (max_i > sim->world.max_tiles_x)
            max_i = sim->world.max_tiles_x;
        if (min_j < 0)
            min_j = 0;
        if (max_j > sim->world.max_tiles_y)
            max_j = sim->world.max_tiles_y;
        wall = should_wall_explode(sim, cx, cy, radius, min_i, max_i, min_j, max_j);
        rc = explode_tiles(sim, cx, cy, radius, min_i, max_i, min_j, max_j, wall);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_style18_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int i;
    int rc;

    /* Projectile.cs 53973-53980 (263) and 55351-55357 (44/45).
     * PlaySound skipped under dedServ. Dust.NewDust screen-culls. */
    if (proj->type == 274)
        return TR_TICK_OK;
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen type=%d Projectile.cs %d",
                                (int)proj->type, proj->type == 263 ? 53976 : 55353);
    }
    if (proj->type == 263) {
        for (i = 0; i < 15; i++) {
            /* NewDust Alpha and Scale args draw before the cull. */
            (void)tr_rng_next_range(&sim->main_rand, 0, 101, 53976u);
            (void)tr_rng_next_max(&sim->main_rand, 40, 53976u);
            rc = tr_projectile_dust_dummy_no_gravity(sim);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_scale_velocity(sim, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (i = 0; i < 30; i++) {
        rc = tr_projectile_dust_dummy_no_gravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        /* Second NewDust return is unused. Projectile.cs 55356. */
    }
    return TR_TICK_OK;
}

static int kill_style25_visual(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int n;
    int count;
    float scale_mul;
    float vel_mul;
    int rc;

    /* Projectile.cs 54319-54440. Sound skipped under dedServ. NewDust is
     * culled off-screen before RNG; Next(2) and dummy-slot scale writes
     * still run. velocity *= factor is the projectile field. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented on-screen Kill dust type=%d Projectile.cs 54319",
                                (int)proj->type);
    }
    if (proj->type == 1005) {
        count = 10;
        scale_mul = 1.1f;
        vel_mul = 1.6f;
    } else if (proj->type == 99 || proj->type == 1013 || proj->type == 727
               || proj->type == 1014 || proj->type == 1021) {
        count = 30;
        scale_mul = 1.4f;
        vel_mul = 1.9f;
    } else if (proj->type == 655) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type 655 NPC spawn Projectile.cs 54409");
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=%d Projectile.cs 54319",
                                (int)proj->type);
    }
    for (n = 0; n < count; n++) {
        if (tr_rng_next_max(&sim->main_rand, 2, 54342u) == 0) {
            rc = dust_sentinel_mul_scale(sim, scale_mul);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->velocity.x *= vel_mul;
        proj->velocity.y *= vel_mul;
    }
    if (proj->type == 1014 && proj->owner == sim->world.my_player) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type 1014 Item.NewItem Projectile.cs 54350");
    }
    return TR_TICK_OK;
}

static int kill_style28_visual(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int n;
    int rc;
    int n_dust;
    int32_t r;
    tr_tick_vec2_t circ;

    /* Projectile.cs 54570-54635. Sound skipped under dedServ. */
    if (proj->type == 129)
        return TR_TICK_OK;
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen Projectile.cs 54573");
    }
    if (proj->type == 967) {
        for (n = 0; n < 20; n++) {
            (void)tr_rng_next_range(&sim->main_rand, -20, 40, 54573u);
            rc = dust_sentinel_no_gravity(sim);
            if (rc != TR_TICK_OK)
                return rc;
            circ = next_vector2_circular(sim, 6.0f, 6.0f, 54575u);
            rc = dust_sentinel_set_vel(sim, circ.x, circ.y);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 177) {
        for (n = 0; n < 20; n++) {
            (void)tr_rng_next_range(&sim->main_rand, 0, 101, 54587u);
            (void)tr_rng_next_range(&sim->main_rand, -20, 40, 54587u);
            rc = dust_sentinel_add_vel(sim, -(proj->old_velocity.x * 0.2f),
                                       -(proj->old_velocity.y * 0.2f));
            if (rc != TR_TICK_OK)
                return rc;
            r = tr_rng_next_max(&sim->main_rand, 3, 54590u);
            if (r == 0) {
                rc = dust_sentinel_mul_scale(sim, 0.8f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_sentinel_mul_vel(sim, 0.5f, 0.5f, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                rc = dust_sentinel_no_gravity(sim);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 119 || proj->type == 118 || proj->type == 128
        || proj->type == 359) {
        n_dust = 10;
        if (proj->type == 119 || proj->type == 359)
            n_dust = 20;
        for (n = 0; n < n_dust; n++) {
            r = tr_rng_next_max(&sim->main_rand, 3, 54609u);
            if (r != 0) {
                rc = dust_sentinel_mul_vel(sim, 2.0f, 2.0f, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_sentinel_mul_scale(sim, 1.75f);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                rc = dust_sentinel_mul_scale(sim, 0.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 309) {
        for (n = 0; n < 10; n++) {
            r = tr_rng_next_max(&sim->main_rand, 2, 54627u);
            if (r == 0) {
                rc = dust_sentinel_mul_vel(sim, 2.0f, 2.0f, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_sentinel_mul_scale(sim, 1.75f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Kill visual type=%d Projectile.cs 54570",
                            (int)proj->type);
}

static int projectile_damage(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

static int block_below_makes_sand_fall(const tr_tick_sim_t *sim, int32_t i,
                                       int32_t j)
{
    const tr_world_t *w;
    uint16_t t;
    int nactive2;
    int solid;

    /* WorldGen.BlockBelowMakesSandFall. WorldGen.cs 64893-64911. */
    if (j >= sim->world.max_tiles_y - 1)
        return 0;
    w = &sim->ck->world;
    if (!tile_in_world(w, i, j + 1))
        return 0;
    if (!tile_nactive_at(w, i, j + 1))
        return 1;
    if (tile_in_world(w, i, j + 2))
        nactive2 = tile_nactive_at(w, i, j + 2);
    else
        nactive2 = 0;
    t = tile_type_at(w, i, j + 1);
    solid = 0;
    if (t < 699)
        solid = sim->world.tile_solid[t] ? 1 : 0;
    if (!nactive2 && (!tile_active_at(w, i, j + 1) || !solid))
        return 1;
    if (tile_active_at(w, i, j + 1) && t == 165)
        return 1;
    return 0;
}

static int kill_style10_place(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_world_t *w;
    int32_t num1022;
    int32_t num1023;
    int32_t num1024;
    int32_t num1025;
    int flag5;
    int flag6;
    int placed;
    int rc;

    /* Projectile.Kill aiStyle 10. Projectile.cs 57160-57312. */
    if (proj->type >= 736 && proj->type <= 738) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill dungeon debris Projectile.cs 57146");
    }
    if (proj->type == 109) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type 109 FindClosest Projectile.cs 57268");
    }
    w = &sim->ck->world;
    num1022 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
    num1023 = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) / 16;
    num1024 = 0;
    num1025 = 2;
    if (proj_type_ok(proj->type)
        && !tr_proj_sets_falling_block_tile_item_is_null(proj->type)) {
        num1024 = tr_proj_sets_falling_block_tile_item_tile_type(proj->type);
        num1025 = tr_proj_sets_falling_block_tile_item_item_type(proj->type);
    }
    if (proj->type == 31 && proj->ai[0] == 2.0f)
        num1025 = 0;
    if (!tile_in_world(w, num1022, num1023)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 10 OOB Projectile.cs 57276");
    }
    if (tile_nactive_at(w, num1022, num1023) && tile_half_at(w, num1022, num1023)
        && proj->velocity.y > 0.0f
        && fabsf(proj->velocity.y) > fabsf(proj->velocity.x))
        num1023--;
    if (!tile_in_world(w, num1022, num1023)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 10 OOB Projectile.cs 57276");
    }
    if (!tile_active_at(w, num1022, num1023) && num1024 >= 0) {
        flag5 = 0;
        flag6 = 0;
        if (num1023 < sim->world.max_tiles_y - 2) {
            if (tile_in_world(w, num1022, num1023 + 1)
                && tile_active_at(w, num1022, num1023 + 1)) {
                if (tile_type_at(w, num1022, num1023 + 1) == 314)
                    flag6 = 1;
                if (block_below_makes_sand_fall(sim, num1022, num1023))
                    flag6 = 1;
            }
        }
        if (sim->world.tenth_anniversary_world && !sim->world.remix_world
            && (num1024 == 53 || num1024 == 396 || num1024 == 397)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented PlaceTile sand color Projectile.cs 43607");
        }
        if (!flag6) {
            tr_tick_dirty_bind(sim);
            rc = tr_tick_place_tile_result(sim, num1022, num1023, num1024, 0, 1,
                                           -1, 0, &placed);
            tr_tick_dirty_unbind();
            if (rc != TR_TICK_OK)
                return rc;
            flag5 = placed;
        }
        if (!flag6 && tile_active_at(w, num1022, num1023)
            && (int32_t)tile_type_at(w, num1022, num1023) == num1024) {
            if (tile_in_world(w, num1022, num1023 + 1)
                && (tile_half_at(w, num1022, num1023 + 1)
                    || tile_slope_at(w, num1022, num1023 + 1) != 0)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Kill SlopeTile Projectile.cs 57298");
            }
        } else if (!flag5 && num1025 > 0) {
            rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                               tr_f32_to_i32(proj->position.y),
                               proj->width, proj->height, num1025, 1, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (num1025 > 0) {
        rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                           tr_f32_to_i32(proj->position.y),
                           proj->width, proj->height, num1025, 1, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_style195_visual(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    int l;
    int m;
    int32_t gt;
    int32_t slot;
    tr_ck_value_t *obj;
    tr_ck_value_t *fade;

    /* Projectile.cs 50739-50783. Sound skipped under dedServ. Achievements
     * only when Y is at or above 16*offScreenRange; that branch stays
     * fail-closed. NewDust is culled off-screen before RNG. Gore.NewGore
     * runs at netMode 0. */
    if (proj->position.y - (float)proj->height
        <= (float)(16 * sim->world.off_screen_range)
        && proj->owner == sim->world.my_player) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Achievements TO_INFINITY_AND_BEYOND Projectile.cs 50740");
    }
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen Projectile.cs 50747");
    }
    for (n = 0; n < 15; n++) {
        /* fadeIn = 0; velocity *= 0.5. Projectile.cs 50747-50750. */
        fade = NULL;
        {
            tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
            if (f && (f->value.kind == TR_CK_KIND_ARRAY || f->value.kind == TR_CK_KIND_LIST)
                && f->value.n >= 6001) {
                fade = ck_obj_field(&f->value.u.seq.items[6000], "fadeIn");
                if (fade && fade->kind == TR_CK_KIND_F32)
                    fade->u.f32 = 0.0f;
            }
        }
        rc = dust_sentinel_mul_vel(sim, 0.5f, 0.5f, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 5; n++) {
        rc = dust_sentinel_mul_vel(sim, 2.5f, 2.5f, 1);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_sentinel_mul_vel(sim, 2.0f, 2.0f, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 3; n++) {
        rc = dust_sentinel_mul_vel(sim, 2.0f, 2.0f, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (l = -1; l <= 1; l += 2) {
        for (m = -1; m <= 1; m += 2) {
            if (tr_rng_next_max(&sim->main_rand, 5, 50773u) != 0)
                continue;
            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 50774u);
            rc = gore_new(sim, proj->position.x, proj->position.y, 0.0f, 0.0f,
                          gt, 1.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            obj = gore_slot_obj(sim, slot);
            gore_mul_vel(obj, 0.2f);
            gore_mul_scale(obj, 0.65f);
            gore_add_vel(obj, (float)l * 0.5f, (float)m * 0.5f);
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag;
    int rc;

    /* Projectile.Kill. Projectile.cs 50708-57404. */
    if (!proj->active)
        return TR_TICK_OK;
    if (proj->owner >= 0 && proj->owner < 256
        && proj->identity >= 0 && proj->identity < 1001)
        sim->world.projectile_identity[proj->owner][proj->identity] = -1;
    proj->time_left = 0;
    flag = 1;
    if (proj_type_ok(proj->type)
        && tr_proj_sets_dont_cancel_channel_on_kill(proj->type))
        flag = 0;
    if (proj->owner == sim->world.my_player && flag) {
        rc = try_cancel_channel(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.get_good_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill getGoodWorld Projectile.cs 50728");
    }
    if (proj->type == 14) {
        /* Projectile.cs 55112-55114. Sound skipped under dedServ. */
        rc = tr_projectile_hit_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style16_supported_type(proj->type)) {
        rc = kill_style16_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        rc = kill_explode_tiles(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 3 || proj->type == 48) {
        /* Projectile.cs 54789-54793. Sound skipped under dedServ.
         * Dust.NewDust is culled off-screen before RNG. */
    } else if (proj->type == 9 || proj->type == 12) {
        rc = kill_star_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style8_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_008_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style9_supported_type(proj->type)) {
        /* Projectile.cs 50966-51203. Resize, Damage, Resize, then dust. */
        {
            int32_t ow = proj->width;
            int32_t oh = proj->height;
            int32_t nw = (proj->type == 34) ? 96 : 128;
            tr_projectile_resize(proj, nw, nw);
            proj->max_penetrate = -1;
            proj->penetrate = -1;
            rc = projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            tr_projectile_resize(proj, ow, oh);
        }
        rc = tr_projectile_ai_style_009_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style11_supported_type(proj->type)) {
        /* No Kill visuals. Projectile.cs 50708. */
    } else if (tr_projectile_style18_supported_type(proj->type)) {
        rc = kill_style18_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style19_supported_type(proj->type)) {
        /* Projectile.Kill has no spear visual arm for the census types.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style20_supported_type(proj->type)) {
        /* Projectile.cs 18939-19021 Kill from !channel has no type-local
         * dust or gore. Sound skipped under dedServ. */
    } else if (tr_projectile_style21_supported_type(proj->type)) {
        rc = tr_projectile_style21_kill_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 80) {
        /* Projectile.cs 54701-54716. Sound skipped under dedServ. */
        if (proj->ai[0] >= 0.0f) {
            if (dust_on_screen(sim, proj->position)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Kill Dust.NewDust on-screen Projectile.cs 54705");
            }
            /* 10 culled NewDust calls; no RNG and no extra writes. */
        }
        {
            int32_t tx = tr_f32_to_i32(proj->position.x) / 16;
            int32_t ty = tr_f32_to_i32(proj->position.y) / 16;
            if (tile_in_world(&sim->ck->world, tx, ty)
                && tile_active_at(&sim->ck->world, tx, ty)
                && tile_type_at(&sim->ck->world, tx, ty) == 127) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Kill KillTile 127 Projectile.cs 54715");
            }
        }
    } else if (tr_projectile_style25_supported_type(proj->type)) {
        rc = kill_style25_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style27_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_027_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style28_supported_type(proj->type)) {
        rc = kill_style28_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style29_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_029_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style6_supported_type(proj->type)) {
        /* No Kill visuals for powders. Projectile.cs 50708. */
    } else if (tr_projectile_style30_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_030_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style31_supported_type(proj->type)) {
        /* No Kill visuals for Clentaminator sprays. Projectile.cs 50708. */
    } else if (tr_projectile_style32_supported_type(proj->type)) {
        /* No Kill visuals. Drop is item 859 at Projectile.cs 57362. */
    } else if (tr_projectile_style34_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_034_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style35_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_035_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style36_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_036_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style40_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_040_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style41_supported_type(proj->type)) {
        /* Projectile.cs 50708. Type 221 has no Kill visual arm.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style42_supported_type(proj->type)) {
        /* Projectile.cs 50708. Type 226 has no Kill visual arm. Sound
         * skipped under Main.dedServ. */
    } else if (tr_projectile_style43_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_043_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style44_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_044_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style45_supported_type(proj->type)) {
        rc = tr_projectile_style45_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style46_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Projectile.cs 50708. */
    } else if (tr_projectile_style50_supported_type(proj->type)) {
        rc = tr_projectile_style50_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style53_supported_type(proj->type)) {
        rc = tr_projectile_style53_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style54_supported_type(proj->type)) {
        /* Main.projPet[317]; Kill skips the visual arm. Projectile.cs 54307. */
    } else if (tr_projectile_style55_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_055_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style57_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_057_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style59_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Projectile.cs 50708. */
    } else if (tr_projectile_style63_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_063_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style72_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_072_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style77_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Sound skipped under dedServ. */
    } else if (tr_projectile_style78_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_078_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style80_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_080_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style84_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Sound skipped under dedServ. */
    } else if (tr_projectile_style86_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Sound skipped under dedServ. */
    } else if (tr_projectile_style87_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Projectile.cs 50708-57042. */
    } else if (tr_projectile_style100_supported_type(proj->type)) {
        /* Projectile.cs 50708. Type 535 has no Kill visual arm.
         * Sound skipped under Main.dedServ. */
    } else if (tr_projectile_style113_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_113_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style111_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Projectile.cs 50708. */
    } else if (tr_projectile_style121_supported_type(proj->type)) {
        /* Projectile.cs 50708. No type-625/628 Kill visual body. */
    } else if (tr_projectile_style124_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-124 Kill visual body. */
    } else if (tr_projectile_style10_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_010_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style130_supported_type(proj->type)) {
        /* Projectile.cs 50708. Flameburst towers have no Kill dust arm.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style139_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-139 Kill visual body.
         * Sound skipped under dedServ. */
    } else if (tr_projectile_style24_supported_type(proj->type)) {
        /* No type-90/94 Kill visual body. Sound skipped under dedServ. */
    } else if (tr_projectile_style49_supported_type(proj->type)) {
        rc = kill_style49_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style51_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-293/297 Kill visual body.
         * Sound skipped under dedServ. */
    } else if (tr_projectile_style52_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-52 Kill visual body. */
    } else if (tr_projectile_style58_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 351 Present has no Kill visual
         * arm. SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style65_supported_type(proj->type)) {
        rc = tr_projectile_style65_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style68_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_068_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style70_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_070_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style75_supported_type(proj->type)) {
        /* Projectile.cs 50708. No type-specific Kill visuals for 460/615. */
    } else if (tr_projectile_style76_supported_type(proj->type)) {
        /* Projectile.cs 53100-53104. No type-local dust. Sound skipped. */
        rc = tr_projectile_style76_kill_mount(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style91_supported_type(proj->type)) {
        /* No type-496 Kill visual body. Sound skipped under dedServ. */
    } else if (tr_projectile_style93_supported_type(proj->type)) {
        /* Projectile.cs 55396-55429. Culled dust then explosion Damage. */
        rc = tr_projectile_ai_style_093_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->owner == sim->world.my_player) {
            proj->penetrate = -1;
            tr_projectile_resize(proj, 112, 112);
            proj->ai[0] = 2.0f;
            rc = projectile_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (tr_projectile_style95_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_095_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style131_supported_type(proj->type)) {
        /* Projectile.cs 51541-51623. Resize, Damage, then dust/gore. */
        int32_t num102 = 6;
        int32_t owner = proj->owner;
        if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP
            && sim->players[owner].set_apprentice_t3)
            num102 += 7;
        tr_projectile_resize(proj, 16 * num102, 16 * num102);
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_projectile_ai_style_131_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style134_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-134 Kill visual body. */
    } else if (tr_projectile_style161_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-161 Kill visual body. */
    } else if (tr_projectile_style165_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-165 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style170_supported_type(proj->type)) {
        /* Projectile.cs 50708-57404. No type-870 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style137_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Sound skipped under dedServ. */
    } else if (tr_projectile_style138_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Sound skipped under Main.dedServ. */
    } else if (tr_projectile_style157_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_157_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style163_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-820 Kill visual body. */

    } else if (tr_projectile_style147_supported_type(proj->type)) {
        /* Projectile.cs 53344-53354. PlaySound skipped under Main.dedServ.
         * Resize, Damage, then AI_147_Explosion. */
        {
            int32_t nw = 128;
            if (proj->type == 717 || proj->type == 718)
                nw = 240;
            tr_projectile_resize(proj, nw, nw);
        }
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_projectile_ai_style_147_explosion(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style148_supported_type(proj->type)) {
        /* No type-specific Kill visuals. Projectile.cs 50708. */

    } else if (tr_projectile_style159_supported_type(proj->type)) {
        /* Projectile.cs 55155-55166. PlaySound skipped under Main.dedServ. */
        if (proj->owner == sim->world.my_player && !proj->no_drop_item) {
            int32_t drop = (proj->type == 762) ? 4344 : 4343;
            rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                               tr_f32_to_i32(proj->position.y),
                               proj->width, proj->height, drop, 1, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }

    } else if (tr_projectile_style153_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-733 Kill visual body. */

    } else if (tr_projectile_style189_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-978 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style194_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-1001 Kill visual body. */

    } else if (tr_projectile_style145_supported_type(proj->type)) {
        /* Projectile.cs 51356-51361. GetActiveSound skipped under dedServ. */

    } else if (proj->type == 729) {
        rc = tr_projectile_ai_style_152_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style152_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=%d Projectile.cs 54463",
                                (int)proj->type);

    } else if (tr_projectile_style154_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 734 has no Kill visual body. */

    } else if (tr_projectile_style167_supported_type(proj->type)) {
        /* Projectile.cs 51315-51345. Dust/particle then resize+Damage. */
        rc = tr_projectile_ai_style_167_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        tr_projectile_resize(proj, 128, 128);
        proj->max_penetrate = -1;
        proj->penetrate = -1;
        rc = projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style175_supported_type(proj->type)) {
        /* Projectile.cs 50708. Type 908 has no Kill visual arm. Sound
         * skipped under Main.dedServ. */

    } else if (tr_projectile_style178_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-918 Kill visual body.
         * First-tick dust/gore live in AI_178. Sound skipped under dedServ. */

    } else if (tr_projectile_style179_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 919 has no Kill visual arm.
         * Dust and sound stay skipped under Main.dedServ. */

    } else if (tr_projectile_style180_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-923 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style155_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-754 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style166_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-166 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style176_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-916 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style181_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_181_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style185_supported_type(proj->type)) {
        /* Projectile.cs 50708. Type 476 has no Kill visual arm.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style186_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-950 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style177_supported_type(proj->type)) {
        /* Type 917 has no Kill visual arm. Type 969 only stops a tracked
         * sound; SoundEngine is skipped under Main.dedServ.
         * Projectile.cs 54578-54584. */

    } else if (tr_projectile_style184_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_184_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style169_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-864 Kill visual body.
         * Sound skipped under Main.dedServ. */

    } else if (tr_projectile_style172_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 871 has no Kill visual body.
         * SoundEngine and Dust are skipped under Main.dedServ. */

    } else if (tr_projectile_style173_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-872 Kill visual body.
         * SoundEngine and Dust are skipped under Main.dedServ. */

    } else if (tr_projectile_style188_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 974 has no Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style192_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 995 has no Kill visual arm.
         * Sound skipped under Main.dedServ. */

    } else if (tr_projectile_style171_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_171_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style193_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 85 has no Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */

    } else if (tr_projectile_style195_supported_type(proj->type)) {
        rc = kill_style195_visual(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (tr_projectile_style158_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 759 has no Kill visual body.
         * Dust and sound are skipped under Main.dedServ. */
    } else if (tr_projectile_style164_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-831/970 Kill visual body. */
    } else if (tr_projectile_style162_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type 818 Projectile.cs 51305");
    } else if (tr_projectile_style168_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 857 has no Kill visual arm.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style183_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-183 Kill visual body.
         * GetAlpha is presentation. Sound skipped under Main.dedServ. */
    } else if (tr_projectile_style187_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-187 Kill visual body.
         * SoundEngine is skipped under Main.dedServ. */
    } else if (tr_projectile_style190_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. No type-190 Kill visual body. */
    } else if (tr_projectile_style191_supported_type(proj->type)) {
        rc = tr_projectile_ai_style_191_kill_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_projectile_style182_supported_type(proj->type)) {
        /* Projectile.cs 50708-57042. Type 933 has no Kill visual body. */
    } else if (proj->bobber || proj->ai_style == 61) {
        /* Projectile.cs 51702. PlaySound/PopupText skipped under dedServ. */
        rc = tr_player_fishing_bobber_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

    } else if (proj->type != 1 && proj->type != 24 && proj->type != 50
               && !tr_projectile_style3_supported_type(proj->type)
               && !tr_projectile_style4_supported_type(proj->type)
               && !tr_projectile_style7_supported_type(proj->type)
               && !tr_projectile_style12_supported_type(proj->type)
               && !tr_projectile_style13_supported_type(proj->type)
               && !tr_projectile_style15_supported_type(proj->type)
               && !tr_projectile_style17_supported_type(proj->type)
               && !tr_projectile_style23_supported_type(proj->type)
               && !tr_projectile_style24_supported_type(proj->type)
               && !tr_projectile_style26_supported_type(proj->type)
               && !tr_projectile_style33_supported_type(proj->type)
               && !tr_projectile_style48_supported_type(proj->type)
               && !tr_projectile_style62_supported_type(proj->type)
                   && !tr_projectile_style63_supported_type(proj->type)
                   && !tr_projectile_style67_supported_type(proj->type)
                   && !tr_projectile_style71_supported_type(proj->type)
                   && !tr_projectile_style76_supported_type(proj->type)
                   && !tr_projectile_style96_supported_type(proj->type)
                   && !tr_projectile_style99_supported_type(proj->type)
                   && !tr_projectile_style100_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=%d Projectile.cs 50708",
                                (int)proj->type);
    }
    if (proj->owner == sim->world.my_player) {
        /* Projectile.cs 57066-57370. Type 12 fallen-star drop. */
        if (proj->type == 12 && proj->damage > 500 && !sim->world.remix_world) {
            rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                               tr_f32_to_i32(proj->position.y),
                               proj->width, proj->height, 75, 1, 0);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (tr_projectile_style35_supported_type(proj->type)) {
            rc = style35_kill_drop(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (proj->type == 155) {
            /* Projectile.cs 57362. Beach Ball item 859. */
            rc = item_new_item(sim, tr_f32_to_i32(proj->position.x),
                               tr_f32_to_i32(proj->position.y),
                               proj->width, proj->height, 859, 1, 0);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (tr_projectile_style10_supported_type(proj->type)) {
            /* Projectile.cs 57144-57312. noDropItem false. */
            if (!proj->no_drop_item) {
                rc = kill_style10_place(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (proj->type != 1 && proj->type != 9 && proj->type != 12
                   && proj->type != 14 && proj->type != 3 && proj->type != 48
                   && proj->type != 24 && proj->type != 50 && proj->type != 80
                   && !tr_projectile_style3_supported_type(proj->type)
                   && !tr_projectile_style4_supported_type(proj->type)
                   && !tr_projectile_style7_supported_type(proj->type)
                   && !tr_projectile_style8_supported_type(proj->type)
                   && !tr_projectile_style9_supported_type(proj->type)
                   && !tr_projectile_style11_supported_type(proj->type)
                   && !tr_projectile_style12_supported_type(proj->type)
                   && !tr_projectile_style13_supported_type(proj->type)
                   && !tr_projectile_style15_supported_type(proj->type)
                   && !tr_projectile_style16_supported_type(proj->type)
                   && !tr_projectile_style17_supported_type(proj->type)
                   && !tr_projectile_style18_supported_type(proj->type)
                   && !tr_projectile_style19_supported_type(proj->type)
                   && !tr_projectile_style20_supported_type(proj->type)
                   && !tr_projectile_style21_supported_type(proj->type)
                   && !tr_projectile_style23_supported_type(proj->type)
                   && !tr_projectile_style24_supported_type(proj->type)
                   && !tr_projectile_style25_supported_type(proj->type)
                   && !tr_projectile_style26_supported_type(proj->type)
                   && !tr_projectile_style27_supported_type(proj->type)
                   && !tr_projectile_style28_supported_type(proj->type)
                   && !tr_projectile_style29_supported_type(proj->type)
                   && !tr_projectile_style6_supported_type(proj->type)
                   && !tr_projectile_style30_supported_type(proj->type)
                   && !tr_projectile_style31_supported_type(proj->type)
                   && !tr_projectile_style32_supported_type(proj->type)
                   && !tr_projectile_style33_supported_type(proj->type)
                   && !tr_projectile_style34_supported_type(proj->type)
                   && !tr_projectile_style36_supported_type(proj->type)
                   && !tr_projectile_style40_supported_type(proj->type)
                   && !tr_projectile_style41_supported_type(proj->type)
                   && !tr_projectile_style42_supported_type(proj->type)
                   && !tr_projectile_style43_supported_type(proj->type)
                   && !tr_projectile_style44_supported_type(proj->type)
                   && !tr_projectile_style45_supported_type(proj->type)
                   && !tr_projectile_style46_supported_type(proj->type)
                   && !tr_projectile_style48_supported_type(proj->type)
                   && !tr_projectile_style49_supported_type(proj->type)
                   && !tr_projectile_style50_supported_type(proj->type)
                   && !tr_projectile_style51_supported_type(proj->type)
                   && !tr_projectile_style52_supported_type(proj->type)
                   && !tr_projectile_style53_supported_type(proj->type)
                   && !tr_projectile_style54_supported_type(proj->type)
                   && !tr_projectile_style55_supported_type(proj->type)
                   && !tr_projectile_style57_supported_type(proj->type)
                   && !tr_projectile_style59_supported_type(proj->type)
                   && !tr_projectile_style62_supported_type(proj->type)
                   && !tr_projectile_style63_supported_type(proj->type)
                   && !tr_projectile_style65_supported_type(proj->type)
                   && !tr_projectile_style67_supported_type(proj->type)
                   && !tr_projectile_style68_supported_type(proj->type)
                   && !tr_projectile_style70_supported_type(proj->type)
                   && !tr_projectile_style71_supported_type(proj->type)
                   && !tr_projectile_style72_supported_type(proj->type)
                   && !tr_projectile_style77_supported_type(proj->type)
                   && !tr_projectile_style80_supported_type(proj->type)
                   && !tr_projectile_style76_supported_type(proj->type)
                   && !tr_projectile_style78_supported_type(proj->type)
                   && !tr_projectile_style84_supported_type(proj->type)
                   && !tr_projectile_style86_supported_type(proj->type)
                   && !tr_projectile_style87_supported_type(proj->type)
                   && !tr_projectile_style93_supported_type(proj->type)
                   && !tr_projectile_style96_supported_type(proj->type)
                   && !tr_projectile_style95_supported_type(proj->type)
                   && !tr_projectile_style99_supported_type(proj->type)
                   && !tr_projectile_style100_supported_type(proj->type)
                   && !tr_projectile_style113_supported_type(proj->type)
                   && !tr_projectile_style10_supported_type(proj->type)
                   && !tr_projectile_style58_supported_type(proj->type)
                   && !tr_projectile_style124_supported_type(proj->type)
                   && !tr_projectile_style139_supported_type(proj->type)
                   && !tr_projectile_style75_supported_type(proj->type)
                   && !tr_projectile_style91_supported_type(proj->type)
                   && !tr_projectile_style111_supported_type(proj->type)
                   && !tr_projectile_style121_supported_type(proj->type)
                   && !tr_projectile_style124_supported_type(proj->type)
                   && !tr_projectile_style130_supported_type(proj->type)
                   && !tr_projectile_style131_supported_type(proj->type)
                   && !tr_projectile_style134_supported_type(proj->type)
                   && !tr_projectile_style137_supported_type(proj->type)
                   && !tr_projectile_style138_supported_type(proj->type)
                   && !tr_projectile_style157_supported_type(proj->type)
                   && !tr_projectile_style161_supported_type(proj->type)
                   && !tr_projectile_style163_supported_type(proj->type)
                   && !tr_projectile_style147_supported_type(proj->type)
                   && !tr_projectile_style148_supported_type(proj->type)
                   && !tr_projectile_style159_supported_type(proj->type)
                   && !tr_projectile_style153_supported_type(proj->type)
                   && !tr_projectile_style149_supported_type(proj->type)
                   && !tr_projectile_style189_supported_type(proj->type)
                   && !tr_projectile_style194_supported_type(proj->type)
                   && !tr_projectile_style145_supported_type(proj->type)
                   && !tr_projectile_style152_supported_type(proj->type)
                   && !tr_projectile_style154_supported_type(proj->type)
                   && !tr_projectile_style167_supported_type(proj->type)
                   && !tr_projectile_style175_supported_type(proj->type)
                   && !tr_projectile_style178_supported_type(proj->type)
                   && !tr_projectile_style179_supported_type(proj->type)
                   && !tr_projectile_style180_supported_type(proj->type)
                   && !tr_projectile_style155_supported_type(proj->type)
                   && !tr_projectile_style166_supported_type(proj->type)
                   && !tr_projectile_style176_supported_type(proj->type)
                   && !tr_projectile_style181_supported_type(proj->type)
                   && !tr_projectile_style185_supported_type(proj->type)
                   && !tr_projectile_style186_supported_type(proj->type)
                   && !tr_projectile_style177_supported_type(proj->type)
                   && !tr_projectile_style184_supported_type(proj->type)
                   && !tr_projectile_style169_supported_type(proj->type)
                   && !tr_projectile_style172_supported_type(proj->type)
                   && !tr_projectile_style173_supported_type(proj->type)
                   && !tr_projectile_style188_supported_type(proj->type)
                   && !tr_projectile_style192_supported_type(proj->type)
                   && !tr_projectile_style171_supported_type(proj->type)
                   && !tr_projectile_style193_supported_type(proj->type)
                   && !tr_projectile_style195_supported_type(proj->type)
                   && !tr_projectile_style156_supported_type(proj->type)
                   && !tr_projectile_style158_supported_type(proj->type)
                   && !tr_projectile_style162_supported_type(proj->type)
                   && !tr_projectile_style164_supported_type(proj->type)
                   && !tr_projectile_style168_supported_type(proj->type)
                   && !tr_projectile_style174_supported_type(proj->type)
                   && !tr_projectile_style183_supported_type(proj->type)
                   && !tr_projectile_style187_supported_type(proj->type)
                   && !tr_projectile_style190_supported_type(proj->type)
                   && !tr_projectile_style191_supported_type(proj->type)
                   && !tr_projectile_style182_supported_type(proj->type)
                   && !tr_projectile_style58_supported_type(proj->type)
                   && !tr_projectile_style165_supported_type(proj->type)
                   && !tr_projectile_style170_supported_type(proj->type)
                   && !proj->bobber) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Kill owner drop type=%d Projectile.cs 57066",
                                    (int)proj->type);
        } else if (tr_projectile_style147_supported_type(proj->type)
                   && (proj->type == 716 || proj->type == 718)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Kill ExplodeTiles type=%d Projectile.cs 57089",
                                    (int)proj->type);
        }
    }
    proj->active = 0;
    return TR_TICK_OK;
}

static int cut_ignore(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t t)
{
    tr_tick_player_t *pl;
    int32_t owner;

    /* Player.GetTileCutIgnorance. Player.cs 37202-37211. */
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tile_sets_tile_cut_ignore_none(t);
    pl = &sim->players[owner];
    if (!proj->trap && pl->dont_hurt_nature)
        return tr_tile_sets_tile_cut_ignore_ignore_dont_hurt_nature(t);
    return tr_tile_sets_tile_cut_ignore_none(t);
}

static int can_cut_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t below;
    uint16_t t;

    /* WorldGen.CanCutTile. WorldGen.cs 65105-65115. */
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y + 1))
        return 0;
    below = tile_type_at(w, x, y + 1);
    if (below == 78 || below == 380 || below == 579)
        return 0;
    t = tile_type_at(w, x, y);
    if (t == 254)
        return tile_frame_x_at(w, x, y) >= 144;
    return 1;
}

static int cut_neighborhood(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            int want_484, int want_cracked, int32_t line)
{
    const tr_world_t *w;
    int32_t num9, num10, num11, num12, i, j;

    /* Projectile.cs 14132-14157 and 14161-14186. */
    w = &sim->ck->world;
    num9 = tr_f32_to_i32(proj->position.x + proj->velocity.x - 1.0f) / 16;
    num10 = tr_f32_to_i32((proj->position.x + (float)proj->width
                           + proj->velocity.x + 1.0f) / 16.0f)
        + 1;
    num11 = tr_f32_to_i32(proj->position.y + proj->velocity.y - 1.0f) / 16;
    num12 = tr_f32_to_i32((proj->position.y + (float)proj->height
                           + proj->velocity.y + 1.0f) / 16.0f)
        + 1;
    if (num9 < 0)
        num9 = 0;
    if (num10 > sim->world.max_tiles_x)
        num10 = sim->world.max_tiles_x;
    if (num11 < 0)
        num11 = 0;
    if (num12 > sim->world.max_tiles_y)
        num12 = sim->world.max_tiles_y;
    for (i = num9; i < num10; i++) {
        for (j = num11; j < num12; j++) {
            uint16_t t;
            if (!tile_in_world(w, i, j))
                continue;
            t = tile_type_at(w, i, j);
            if (cut_ignore(sim, proj, (int32_t)t))
                continue;
            if (want_484 && t == 484 && can_cut_tile(sim, i, j)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HandleMovement KillTile 484 Projectile.cs %d",
                                        (int)line);
            }
            if (want_cracked && tr_tile_sets_cracked_bricks((int32_t)t)
                && can_cut_tile(sim, i, j)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HandleMovement cut cracked brick Projectile.cs 14160");
            }
        }
    }
    return TR_TICK_OK;
}

static int cut_tile_id(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                       int32_t type, int32_t line)
{
    (void)type;
    return cut_neighborhood(sim, proj, 1, 0, line);
}

static int cut_cracked_bricks(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    return cut_neighborhood(sim, proj, 0, 1, 14160);
}

static int cut_tiles_at(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                        tr_tick_vec2_t box, int32_t box_w, int32_t box_h)
{
    const tr_world_t *w;
    int32_t num, num2, num3, num4, i, j;

    /* Projectile.CutTilesAt. Projectile.cs 12107-12138. */
    w = &sim->ck->world;
    num = tr_f32_to_i32(box.x / 16.0f);
    num2 = tr_f32_to_i32((box.x + (float)box_w) / 16.0f) + 1;
    num3 = tr_f32_to_i32(box.y / 16.0f);
    num4 = tr_f32_to_i32((box.y + (float)box_h) / 16.0f) + 1;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            uint16_t t;
            if (!tile_in_world(w, i, j) || !tile_active_at(w, i, j))
                continue;
            t = tile_type_at(w, i, j);
            if (t >= 699 || !sim->world.tile_cut[t])
                continue;
            if (cut_ignore(sim, proj, (int32_t)t))
                continue;
            if (!can_cut_tile(sim, i, j))
                continue;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented CutTilesAt tile=%d Projectile.cs 12128",
                                    (int)t);
        }
    }
    return TR_TICK_OK;
}

static int can_cut_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.CanCutTiles. Projectile.cs 12140-12148. */
    (void)sim;
    if (proj->ai_style == 45 || proj->ai_style == 137 || proj->ai_style == 92
        || proj->ai_style == 105 || proj->ai_style == 106)
        return 0;
    if (!proj_type_ok(proj->type))
        return 0;
    if (tr_proj_sets_is_agolf_ball(proj->type))
        return 0;
    if (proj->type == 463 || proj->type == 69 || proj->type == 70
        || proj->type == 621 || proj->type == 10 || proj->type == 11
        || proj->type == 379 || proj->type == 407 || proj->type == 476
        || proj->type == 623 || proj->type == 833 || proj->type == 834
        || proj->type == 835 || proj->type == 818 || proj->type == 831
        || proj->type == 820 || proj->type == 864 || proj->type == 970
        || proj->type == 995 || proj->type == 908)
        return 0;
    if (proj->type >= 625 && proj->type <= 628)
        return 0;
    return proj->type != 1020;
}

static void swap_i32(int32_t *a, int32_t *b)
{
    int32_t t = *a;
    *a = *b;
    *b = t;
}

static int32_t abs_i32(int32_t x)
{
    if (x >= 0)
        return x;
    return (int32_t)(0u - (uint32_t)x);
}

static int to_tile_coord_d(double v)
{
    /* Vector2D.ToTileCoordinates. Utils.cs 1036. */
    return tr_f64_to_i32(v) >> 4;
}

static int plot_cut_one(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                        int32_t x, int32_t y)
{
    /* DelegateMethods.CutTiles. DelegateMethods.cs 630-650.
     * Returns 1 continue, 0 stop PlotLine, -1 would KillTile. */
    const tr_world_t *w;
    uint16_t t;

    if (x < 1 || y < 1 || x >= sim->world.max_tiles_x - 1
        || y >= sim->world.max_tiles_y - 1)
        return 0;
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    t = tile_type_at(w, x, y);
    if (t >= 699 || !sim->world.tile_cut[t])
        return 1;
    if (cut_ignore(sim, proj, (int32_t)t))
        return 1;
    if (!can_cut_tile(sim, x, y))
        return 1;
    return -1;
}

static int plot_line_cut(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                         int jump)
{
    /* Utils.PlotLine. Utils.cs 1260-1304. */
    int flag;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t i;
    int pr;

    if (x0 == x1 && y0 == y1)
        return plot_cut_one(sim, proj, x0, y0);

    flag = abs_i32(y1 - y0) > abs_i32(x1 - x0);
    if (flag) {
        swap_i32(&x0, &y0);
        swap_i32(&x1, &y1);
    }
    num = abs_i32(x1 - x0);
    num2 = abs_i32(y1 - y0);
    num3 = num / 2;
    num4 = y0;
    num5 = (x0 < x1) ? 1 : -1;
    num6 = (y0 < y1) ? 1 : -1;
    for (i = x0; i != x1; i += num5) {
        if (flag)
            pr = plot_cut_one(sim, proj, num4, i);
        else
            pr = plot_cut_one(sim, proj, i, num4);
        if (pr <= 0)
            return pr;
        num3 -= num2;
        if (num3 >= 0)
            continue;
        num4 += num6;
        if (!jump) {
            if (flag)
                pr = plot_cut_one(sim, proj, num4, i);
            else
                pr = plot_cut_one(sim, proj, i, num4);
            if (pr <= 0)
                return pr;
        }
        num3 += num;
    }
    return 1;
}

static int plot_tile_line_seg(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              double sx, double sy, double ex, double ey,
                              double width)
{
    /* Utils.PlotTileLine. Utils.cs 1334-1347. */
    double num;
    double dx;
    double dy;
    double len;
    double ux;
    double uy;
    double px;
    double py;
    int32_t p0x;
    int32_t p0y;
    int32_t p1x;
    int32_t p1y;
    int32_t p2x;
    int32_t p2y;
    int32_t p3x;
    int32_t p3y;
    int32_t minx;
    int32_t miny;
    int32_t maxx;
    int32_t maxy;
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;
    int flag;
    int32_t n;
    int32_t n2;
    int32_t n3;
    int32_t n4;
    int32_t n5;
    int32_t n6;
    int32_t i;
    int pr;

    num = width / 2.0;
    dx = ex - sx;
    dy = ey - sy;
    len = sqrt(dx * dx + dy * dy);
    if (!(len > 0.0) || len != len) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented PlotTileLine zero length Projectile.cs 12057");
    }
    ux = dx / len;
    uy = dy / len;
    px = (0.0 - uy) * num;
    py = ux * num;
    p0x = to_tile_coord_d(sx - px);
    p0y = to_tile_coord_d(sy - py);
    p1x = to_tile_coord_d(sx + px);
    p1y = to_tile_coord_d(sy + py);
    p2x = to_tile_coord_d(sx);
    p2y = to_tile_coord_d(sy);
    p3x = to_tile_coord_d(ex);
    p3y = to_tile_coord_d(ey);
    minx = p0x - p2x;
    miny = p0y - p2y;
    maxx = p1x - p2x;
    maxy = p1y - p2y;

    x0 = p2x;
    y0 = p2y;
    x1 = p3x;
    y1 = p3y;
    if (x0 == x1 && y0 == y1) {
        pr = plot_line_cut(sim, proj, x0 + minx, y0 + miny, x0 + maxx,
                           y0 + maxy, 0);
        if (pr < 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented CutTiles KillTile Projectile.cs 12057");
        }
        return TR_TICK_OK;
    }
    flag = abs_i32(y1 - y0) > abs_i32(x1 - x0);
    if (flag) {
        swap_i32(&x0, &y0);
        swap_i32(&x1, &y1);
    }
    n = abs_i32(x1 - x0);
    n2 = abs_i32(y1 - y0);
    n3 = n / 2;
    n4 = y0;
    n5 = (x0 < x1) ? 1 : -1;
    n6 = (y0 < y1) ? 1 : -1;
    for (i = x0; i != x1; i += n5) {
        int32_t px0;
        int32_t py0;
        if (flag) {
            px0 = n4;
            py0 = i;
        } else {
            px0 = i;
            py0 = n4;
        }
        pr = plot_line_cut(sim, proj, px0 + minx, py0 + miny, px0 + maxx,
                           py0 + maxy, 0);
        if (pr < 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented CutTiles KillTile Projectile.cs 12057");
        }
        if (pr == 0)
            return TR_TICK_OK;
        n3 -= n2;
        if (n3 >= 0)
            continue;
        n4 += n6;
        n3 += n;
    }
    return TR_TICK_OK;
}

static int plot_tile_line_cut(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Utils.PlotTileLine along Center -> Center + velocity * localAI[1].
     * Projectile.cs 12057. Width is (float)width * scale. */
    double sx;
    double sy;
    double ex;
    double ey;
    double width;

    sx = (double)(proj->position.x + (float)proj->width * 0.5f);
    sy = (double)(proj->position.y + (float)proj->height * 0.5f);
    ex = sx + (double)(proj->velocity.x * proj->local_ai[1]);
    ey = sy + (double)(proj->velocity.y * proj->local_ai[1]);
    width = (double)((float)proj->width * proj->scale);
    return plot_tile_line_seg(sim, proj, sx, sy, ex, ey, width);
}

static int cut_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t box;
    int rc;

    /* Projectile.CutTiles. Projectile.cs 12046-12105. */
    if (!can_cut_tiles(sim, proj))
        return TR_TICK_OK;
    if (proj->type == 461 || proj->type == 632 || proj->type == 642) {
        rc = plot_tile_line_cut(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj_type_ok(proj->type) && tr_proj_sets_is_awhip(proj->type)) {
        /* Projectile.cs 12060-12067. flag stays false, skip CutTilesAt. */
        tr_tick_vec2_t pts[64];
        int32_t n;
        int32_t i;
        float half_w;
        float line_w;

        n = 0;
        rc = tr_projectile_style165_fill_whip_control_points(sim, proj, pts,
                                                             64, &n);
        if (rc != TR_TICK_OK)
            return rc;
        half_w = (float)proj->width * proj->scale / 2.0f;
        line_w = (float)proj->height * proj->scale;
        for (i = 0; i < n; i++) {
            rc = plot_tile_line_seg(sim, proj,
                                    (double)(pts[i].x - half_w),
                                    (double)pts[i].y,
                                    (double)(pts[i].x + half_w),
                                    (double)pts[i].y,
                                    (double)line_w);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    box = proj->position;
    return cut_tiles_at(sim, proj, box, proj->width, proj->height);
}

static int bombs_hurt_players(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t j;
    int32_t px, py;

    /* Projectile.BombsHurtPlayers. Projectile.cs 11901-11937.
     * Damage() always calls this for friendly owner projectiles; the
     * aiStyle/timeLeft guard is inside the body. */
    if (!(proj->ai_style == 16
          || (proj_type_ok(proj->type) && tr_proj_sets_explosive(proj->type))))
        return TR_TICK_OK;
    if (proj_type_ok(proj->type) && tr_proj_sets_rockets_skip_damage_for_players(proj->type))
        return TR_TICK_OK;
    if (proj->time_left > 1 && proj->type != 108 && proj->type != 164
        && proj->type != 1002)
        return TR_TICK_OK;
    j = proj->owner;
    if (j < 0 || j >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_OK;
    pl = &sim->players[j];
    if (!pl->active || pl->dead || pl->immune)
        return TR_TICK_OK;
    if (proj->owner_hit_check) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented BombsHurtPlayers ownerHitCheck Projectile.cs 11903");
    }
    px = tr_f32_to_i32(pl->position.x);
    py = tr_f32_to_i32(pl->position.y);
    if (!rect_intersects(tr_f32_to_i32(proj->position.x), tr_f32_to_i32(proj->position.y),
                  proj->width, proj->height, px, py, pl->width, pl->height))
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented BombsHurtPlayers Hurt Projectile.cs 11929");
}

static int projectile_damage(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    /* Projectile.Damage. Projectile.cs 10185-11720. Types 1 and 14 are not
     * in the vanillaCanDamage=false list. Type 188 is while localAI[0] < 5.
     * Types 18/72/86/87 (aiStyle 11 light pets) are in the skip list.
     * Projectile.cs 10188. */
    if (tr_projectile_style11_supported_type(proj->type))
        return TR_TICK_OK;
    if (proj->type == 444)
        return TR_TICK_OK;
    if (proj->type == 188 && proj->local_ai[0] < 5.0f)
        return TR_TICK_OK;
    if (proj->type == 919 && proj->local_ai[0] <= 60.0f)
        return TR_TICK_OK;
    if (proj->type == 85 && proj->local_ai[0] >= 54.0f)
        return TR_TICK_OK;
    if (tr_projectile_style124_supported_type(proj->type))
        return TR_TICK_OK;
    if (tr_projectile_style174_supported_type(proj->type))
        return TR_TICK_OK;
    if (proj->ai_style == 32)
        return TR_TICK_OK;
    if (tr_projectile_style42_supported_type(proj->type))
        return TR_TICK_OK;
    if (proj->ai_style == 93 && proj->ai[0] != 0.0f && proj->ai[0] != 2.0f)
        return TR_TICK_OK;
    if (tr_projectile_style100_supported_type(proj->type))
        return TR_TICK_OK;
    /* Projectile.cs 10188. Stuck nail (ai[0] != 0 and != 2) cannot damage. */
    if (proj->ai_style == 137 && proj->ai[0] != 0.0f)
        return TR_TICK_OK;
    if (proj->ai_style == 138)
        return TR_TICK_OK;
    /* vanillaCanDamage=false when ai[0] != 0. Projectile.cs 10188. */
    /* vanillaCanDamage=false. Projectile.cs 10188. Type 460 is on that list;
     * type 615 is not and still runs CutTiles. */
    if (proj->type == 460)
        return TR_TICK_OK;
    /* vanillaCanDamage=false while ai[0] < 1. Projectile.cs 10188. */
    if (proj->type == 818 && proj->ai[0] < 1.0f)
        return TR_TICK_OK;
    if (proj->friendly && proj->owner == sim->world.my_player && !proj->npc_proj) {
        rc = bombs_hurt_players(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        if (!proj->minion) {
            rc = cut_tiles(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->owner == sim->world.my_player && proj->damage > 0) {
        /* Projectile.cs 10313-11724. NPC loop, StrikeNPC, immunity.
         * Death / checkDead is loot.c via combat.c. PvP is fail-closed
         * inside tr_npc_combat_projectile_damage_npcs. */
        rc = tr_npc_combat_projectile_damage_npcs(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Hostile player-hit arm. Projectile.cs 11767-11874. */
    return tr_projectile_damage_hostile_player(sim, proj);
}

static int apply_slope_sized(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             tr_vec2_t *vector2, int32_t num2, int32_t num3,
                             int *flag)
{
    tr_vec2_t vel;
    tr_vec4_t slope;
    tr_tick_vec2_t vector7;

    vel.x = proj->velocity.x;
    vel.y = proj->velocity.y;
    slope = tr_tick_slope_collision(sim, *vector2, vel, num2, num3,
                                    0.0f, 1);
    vector7.x = proj->position.x - vector2->x;
    vector7.y = proj->position.y - vector2->y;
    if (proj->ai_style == 137) {
        /* Projectile.cs 13933-13942. Y-only slope apply. */
        if (vector2->y != slope.y)
            *flag = 1;
        if (proj->velocity.y != slope.w)
            *flag = 1;
        vector2->y = slope.y;
        proj->position.y = vector2->y + vector7.y;
        proj->velocity.y = slope.w;
        return TR_TICK_OK;
    }
    if (vector2->x != slope.x)
        *flag = 1;
    if (vector2->y != slope.y)
        *flag = 1;
    if (proj->velocity.x != slope.z)
        *flag = 1;
    if (proj->velocity.y != slope.w)
        *flag = 1;
    vector2->x = slope.x;
    vector2->y = slope.y;
    proj->position.x = vector2->x + vector7.x;
    proj->position.y = vector2->y + vector7.y;
    proj->velocity.x = slope.z;
    proj->velocity.y = slope.w;
    return TR_TICK_OK;
}

static int switch_tiles_proj(tr_tick_sim_t *sim, tr_vec2_t pos, int32_t w,
                             int32_t h, tr_vec2_t old, int32_t obj)
{
    tr_collision_ctx_t ctx;
    int hit;

    fill_ctx(sim, &ctx);
    hit = tr_collision_switch_tiles(&ctx, pos, w, h, old, obj);
    if (hit) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Collision.SwitchTiles Projectile.cs 14038");
    }
    return TR_TICK_OK;
}

static int handle_movement(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_vec2_t wet_velocity)
{
    int flag = 0;
    int override_width = -1;
    int override_height = -1;
    int flag2 = 0;
    int flag4 = 0;
    int flag5 = 0;
    int flag6 = 1;
    int rc;
    tr_tick_vec2_t last_velocity;
    tr_vec2_t vector2;
    int32_t num2;
    int32_t num3;
    tr_vec2_t vel;
    tr_vec2_t clipped;

    /* Projectile.HandleMovement. Projectile.cs 13654-15145. */
    if (proj_type_ok(proj->type)
        && !tr_proj_sets_force_plate_detection_is_null(proj->type)) {
        if (!tr_proj_sets_force_plate_detection(proj->type))
            flag4 = 1;
        else
            flag5 = 1;
    }

    if (proj->tile_collide) {
        last_velocity = proj->velocity;
        if (proj_type_ok(proj->type) && tr_proj_sets_main_proj_pet(proj->type)) {
            /* Projectile.cs 13667-13671. Pets fall through platforms only
             * when the owner is below the pet. aiStyle 62 overwrites flag6
             * at 13685-13695 after this test. */
            tr_tick_player_t *pl;
            int32_t owner;
            flag6 = 0;
            owner = proj->owner;
            if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HandleMovement projPet owner Projectile.cs 13669");
            }
            pl = &sim->players[owner];
            if (pl->position.y + (float)pl->height - 12.0f
                > proj->position.y + (float)proj->height)
                flag6 = 1;
        }
        if (proj->type == 500 || proj->type == 653) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HandleMovement type Projectile.cs 13673");
        }
        if (proj->type == 668) {
            /* Projectile.cs 13679-13683. Platforms only when the owner is
             * below the shot. */
            tr_tick_player_t *pl;
            int32_t owner;
            flag6 = 0;
            owner = proj->owner;
            if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HandleMovement type 668 owner Projectile.cs 13681");
            }
            pl = &sim->players[owner];
            if (pl->position.y + (float)pl->height
                > proj->position.y + (float)proj->height + 4.0f)
                flag6 = 1;
        }
        if (proj->ai_style == 62 || proj->ai_style == 66 || proj->ai_style == 53)
            flag6 = (proj->ai_style != 53);
        if (proj->type == 317)
            flag6 = 1;
        if (proj->type == 9 || proj->type == 12 || proj->type == 15
            || proj->type == 13)
            flag6 = 0;
        if (proj->ai_style == 10 && proj_type_ok(proj->type)
            && tr_proj_sets_falling_block_does_not_fall_through_platforms(
                proj->type))
            flag6 = 0;
        if (proj->type == 24)
            flag6 = 0;
        if (proj->type == 1020) {
            /* Projectile.cs 13727-13730. WrapAngle then fall through when
             * the drone is inverted past +/- PI/2. */
            flag6 = tr_projectile_style195_fall_through_platforms(proj->rotation);
        }
        if (proj->type == 663 || proj->type == 665 || proj->type == 667)
            flag6 = 0;
        if (proj->type == 688 || proj->type == 689 || proj->type == 690)
            flag6 = 0;
        if (proj->type == 691 || proj->type == 692 || proj->type == 693)
            flag6 = 0;
        if (proj->decides_manual_fall_through)
            flag6 = proj->should_fall_through ? 1 : 0;

        /* Projectile.cs 13766-13836. Collision hitbox override. */
        if (proj->ai_style == 29 || proj->type == 28 || proj->ai_style == 49
            || proj->type == 906 || proj->type == 903 || proj->type == 904
            || proj->type == 910) {
            override_width = proj->width - 8;
            override_height = proj->height - 8;
        } else if (proj->ai_style == 27) {
            /* Projectile.cs 13815-13818. Beams use a 4x4 (16-12) collide box. */
            override_width = proj->width - 12;
            override_height = proj->height - 12;
        } else if (proj->type == 3 || proj->type == 250 || proj->type == 297) {
            /* Projectile.cs 13770-13773. Shuriken, type 250 Rainbow Front,
             * and type 297 use a 6x6 collide box. */
            override_width = 6;
            override_height = 6;
        } else if (proj->type == 308) {
            /* Projectile.cs 13774-13777. Frost Hydra uses a 26-wide collide box. */
            override_width = 26;
            override_height = proj->height;
        } else if (proj->type == 663 || proj->type == 665 || proj->type == 667) {
            /* Projectile.cs 13778-13780. Flameburst towers use a 16-wide box. */
            override_width = 16;
            override_height = proj->height;
        } else if (proj->type == 688 || proj->type == 689 || proj->type == 690) {
            /* Projectile.cs 13782-13785. 16-wide box, hitboxCenterFrac (0.5, 1). */
            override_width = 16;
            override_height = proj->height;
        } else if (proj->type == 691 || proj->type == 692 || proj->type == 693) {
            /* Projectile.cs 13778-13781. Explosive trap uses a 16-wide collide box. */
            override_width = 16;
            override_height = proj->height;
        } else if (proj->type == 6 || proj->type == 19 || proj->type == 52
            || proj->type == 106 || proj->type == 113 || proj->type == 262
            || proj->type == 271 || proj->type == 272 || proj->type == 273
            || proj->type == 280 || proj->type == 288
            || proj->type == 301 || proj->type == 320 || proj->type == 333
            || proj->type == 335 || proj->type == 343
            || proj->type == 481 || proj->type == 523 || proj->type == 598
            || proj->type == 636
            || proj->type == 867 || proj->type == 971 || proj->type == 975
            || proj->type == 1000 || proj->type == 496) {
            /* Projectile.cs 13795-13836. Collision hitbox override. */
            override_width = 10;
            override_height = 10;
        } else if (proj->type == 182 || proj->type == 33 || proj->type == 866
            || proj->type == 229 || proj->type == 237 || proj->type == 243) {
            /* Projectile.cs 13811. Type 229/237/243 use width-20 collide box. */
            override_width = proj->width - 20;
            override_height = proj->height - 20;
        } else if (proj->type == 902) {
            override_width = 8;
            override_height = 8;
        } else if (proj->type == 669) {
            /* Projectile.cs 13787-13789. Type 706 shares this 10x10 box. */
            override_width = 10;
            override_height = 10;
        } else if (proj->type == 514) {
            /* Projectile.cs 13799-13802. Nail uses a 4x4 collide box. */
            override_width = 4;
            override_height = 4;
        } else if (proj->ai_style == 18) {
            /* Projectile.cs 13807-13809. Type 274 is tileCollide=false. */
            override_width = proj->width - 36;
            override_height = proj->height - 36;
        } else if (proj->ai_style == 9) {
            /* Projectile.cs 13846-13848. Magic missiles use a 4x4 collide box. */
            override_width = 4;
            override_height = 4;
        } else if (proj->type == 677 || proj->type == 678 || proj->type == 679) {
            /* Projectile.cs 13778-13781. Ballista uses a 16-wide collide box. */
            override_width = 16;
            override_height = proj->height;
        } else if (proj->type == 931) {
            /* Projectile.cs 13850-13852. Nightglow uses a 4x4 collide box. */
            override_width = 4;
            override_height = 4;
        }

        num2 = (override_width != -1) ? override_width : proj->width;
        num3 = (override_height != -1) ? override_height : proj->height;
        /* hitboxCenterFrac default (0.5, 0.5) => vector2 == position when
         * override equals width/height. Type 3 uses a smaller box. */
        vector2.x = proj->position.x + (float)proj->width * 0.5f
            - (float)num2 * 0.5f;
        vector2.y = proj->position.y + (float)proj->height * 0.5f
            - (float)num3 * 0.5f;
        if (proj->type == 688 || proj->type == 689 || proj->type == 690) {
            /* Center - (num2, num3) * (0.5, 1). Projectile.cs 13785 / 13895. */
            vector2.x = proj->position.x + (float)(proj->width / 2)
                - (float)num2 * 0.5f;
            vector2.y = proj->position.y + (float)(proj->height / 2)
                - (float)num3;
        }

        if ((proj->type == 440 || proj->type == 449 || proj->type == 606)
            && proj->ai[1] == 1.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HandleMovement type 440 Projectile.cs 13860");
        }
        if (proj->ai_style == 10) {
            /* Projectile.cs 13865-13869. Style 10 uses TileCollision only;
             * no SlopeCollision and no wet/stepped path. */
            vel.x = proj->velocity.x;
            vel.y = proj->velocity.y;
            clipped = tr_tick_tile_collision(sim, vector2, vel, num2,
                                             num3, flag6, flag6, 1);
            proj->velocity.x = clipped.x;
            proj->velocity.y = clipped.y;
            if (proj->type >= 411 && proj->type <= 414) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AnyCollisionWithSpecificTiles Projectile.cs 13868");
            }
        } else if (proj->wet) {
            tr_tick_vec2_t before = proj->velocity;
            vel.x = proj->velocity.x;
            vel.y = proj->velocity.y;
            clipped = tr_tick_tile_collision(sim, vector2, vel, num2, num3,
                                             flag6, flag6, 1);
            proj->velocity.x = clipped.x;
            proj->velocity.y = clipped.y;
            if (proj->shimmer_wet) {
                wet_velocity.x = proj->velocity.x * 0.375f;
                wet_velocity.y = proj->velocity.y * 0.375f;
            } else if (proj->honey_wet) {
                wet_velocity.x = proj->velocity.x * 0.25f;
                wet_velocity.y = proj->velocity.y * 0.25f;
            } else {
                wet_velocity.x = proj->velocity.x * 0.5f;
                wet_velocity.y = proj->velocity.y * 0.5f;
            }
            if (proj->velocity.x != before.x)
                wet_velocity.x = proj->velocity.x;
            if (proj->velocity.y != before.y)
                wet_velocity.y = proj->velocity.y;
            if (!(proj_type_ok(proj->type) && tr_proj_sets_main_proj_pet(proj->type))) {
                rc = apply_slope_sized(sim, proj, &vector2, num2, num3, &flag);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            int32_t num4 = num2 < num3 ? num2 : num3;
            if (num4 < 3)
                num4 = 3;
            if (num4 > 16)
                num4 = 16;
            if (vec_len(proj->velocity) > (float)num4) {
                tr_tick_vec2_t vector9;
                tr_tick_vec2_t zero;
                tr_vec2_t vector10;
                float num5;
                float num6;
                int num7;

                vel.x = proj->velocity.x;
                vel.y = proj->velocity.y;
                clipped = tr_tick_tile_collision(sim, vector2, vel, num2,
                                                 num3, flag6, flag6, 1);
                num5 = vec_len(proj->velocity);
                num6 = (float)num4;
                vector9 = vec_safe_norm(proj->velocity);
                if (clipped.y == 0.0f)
                    vector9.y = 0.0f;
                zero.x = 0.0f;
                zero.y = 0.0f;
                vector10 = vector2;
                num7 = 0;
                while (num5 > 0.0f) {
                    float num8;
                    tr_vec2_t vector11;
                    tr_vec2_t vector12;
                    num7++;
                    if (num7 > 300)
                        break;
                    vector10 = vector2;
                    num8 = num5;
                    if (num8 > num6)
                        num8 = num6;
                    num5 -= num8;
                    vector11.x = vector9.x * num8;
                    vector11.y = vector9.y * num8;
                    vector12 = tr_tick_tile_collision(sim, vector2, vector11,
                                                      num2, num3, flag6, flag6,
                                                      1);
                    vector2.x += vector12.x;
                    vector2.y += vector12.y;
                    proj->velocity.x = vector12.x;
                    proj->velocity.y = vector12.y;
                    if (!(proj_type_ok(proj->type)
                          && tr_proj_sets_main_proj_pet(proj->type))) {
                        rc = apply_slope_sized(sim, proj, &vector2, num2, num3,
                                               &flag);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    flag2 = 1;
                    if (proj->owner == sim->world.my_player
                        && (vector2.x != vector10.x || vector2.y != vector10.y)
                        && !flag4) {
                        rc = switch_tiles_proj(sim, vector2, num2, num3, vector10,
                                               4);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    vector12.x = proj->velocity.x;
                    vector12.y = proj->velocity.y;
                    zero.x += vector12.x;
                    zero.y += vector12.y;
                }
                proj->velocity = zero;
                if (fabsf(proj->velocity.x - last_velocity.x) < 0.0001f)
                    proj->velocity.x = last_velocity.x;
                if (fabsf(proj->velocity.y - last_velocity.y) < 0.0001f)
                    proj->velocity.y = last_velocity.y;
                if (!(proj_type_ok(proj->type)
                      && tr_proj_sets_main_proj_pet(proj->type))) {
                    rc = apply_slope_sized(sim, proj, &vector2, num2, num3, &flag);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else {
                vel.x = proj->velocity.x;
                vel.y = proj->velocity.y;
                clipped = tr_tick_tile_collision(sim, vector2, vel, num2,
                                                 num3, flag6, flag6, 1);
                proj->velocity.x = clipped.x;
                proj->velocity.y = clipped.y;
                if (!(proj_type_ok(proj->type)
                      && tr_proj_sets_main_proj_pet(proj->type))) {
                    rc = apply_slope_sized(sim, proj, &vector2, num2, num3, &flag);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }

        if (!vec_eq(last_velocity, proj->velocity))
            flag = 1;

        if (flag) {
            if (proj->owner == sim->world.my_player && can_cut_tiles(sim, proj)
                && (proj->friendly || proj->hostile) && proj->damage > 0) {
                rc = cut_tile_id(sim, proj, 484, 14131);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            /* Next(3) is evaluated first. Projectile.cs 14160. */
            if (tr_rng_next_max(&sim->main_rand, 3, 14160u) == 0
                && proj->owner == sim->world.my_player && can_cut_tiles(sim, proj)
                && (proj->friendly || proj->hostile) && proj->damage > 0) {
                rc = cut_cracked_bricks(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (proj->type == 691 || proj->type == 692 || proj->type == 693) {
                /* Projectile.cs 14190-14193. Seat; do not Kill. */
                rc = tr_projectile_ai_style_138_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 677 || proj->type == 678
                       || proj->type == 679) {
                /* Projectile.cs 14190-14193. Seat on the collided tile. */
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                proj->velocity.x = 0.0f;
                proj->velocity.y = 0.0f;
            } else if (proj->type == 663 || proj->type == 665
                       || proj->type == 667) {
                /* Projectile.cs 14190-14192. Seat on the tile; do not Kill. */
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                proj->velocity.x = 0.0f;
                proj->velocity.y = 0.0f;
            } else if (proj->type == 688 || proj->type == 689
                       || proj->type == 690) {
                /* Projectile.cs 14190-14192. */
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                proj->velocity.x = 0.0f;
                proj->velocity.y = 0.0f;
            } else if (proj->type == 85) {
                /* Projectile.cs 14373-14376. */
                proj->velocity.x = last_velocity.x * 0.95f;
                proj->velocity.y = last_velocity.y * 0.95f;
                proj->position.x -= proj->velocity.x;
                proj->position.y -= proj->velocity.y;
            } else if (proj->type == 1020) {
                /* Projectile.cs 14198-14203. Bounce 0.25 on the hit axis. */
                if (proj->velocity.x != last_velocity.x
                    && fabsf(last_velocity.x) > 1.0f)
                    proj->velocity.x = (0.0f - last_velocity.x) * 0.25f;
                if (proj->velocity.y != last_velocity.y
                    && fabsf(last_velocity.y) > 1.0f)
                    proj->velocity.y = (0.0f - last_velocity.y) * 0.25f;
            } else if (proj->type == 434
                       || proj->type == 601
                       || proj->type == 985 || proj->type == 451
                       || proj->type == 645
                       || proj->type == 584 || proj->type == 532
                       || proj->type == 533
                       || proj->type == 502 || proj->type == 617
                       || proj->type == 440 || proj->type == 449
                       || proj->type == 606
                       || proj->type == 466
                       || proj->type == 580
                       || proj->type == 640 || proj->type == 851
                       || proj->type == 855) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented OnTileCollide type=%d Projectile.cs 14189",
                                        (int)proj->type);
            } else if (proj->ai_style == 54) {
                /* Projectile.cs 14401-14407, before the projPet skip at 14427. */
                rc = tr_projectile_ai_style_054_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if ((proj_type_ok(proj->type) && tr_proj_sets_main_proj_pet(proj->type))
                       || proj->type == 820) {
                /* Projectile.cs 14427: pets and type 820 (Chum) skip default
                 * OnTileCollide Kill. Velocity is already clipped. */
            } else if (proj->ai_style == 3) {
                /* Projectile.cs 14959-14983. Sound skipped under dedServ. */
                if (proj->type == 106) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented LightDisc_Bounce Projectile.cs 14960");
                }
                rc = tr_projectile_hit_tiles(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                if (proj->type == 33 || proj->type == 106 || proj->type == 866) {
                    if (proj->velocity.x != last_velocity.x)
                        proj->velocity.x = 0.0f - last_velocity.x;
                    if (proj->velocity.y != last_velocity.y)
                        proj->velocity.y = 0.0f - last_velocity.y;
                } else {
                    proj->ai[0] = 1.0f;
                    if (proj->type != 383) {
                        /* 0f - v, not unary minus: +0 stays +0. Projectile.cs 14977. */
                        proj->velocity.x = 0.0f - last_velocity.x;
                        proj->velocity.y = 0.0f - last_velocity.y;
                    }
                }
                proj->net_update = 1;
            } else if (proj->ai_style == 13) {
                /* Projectile.cs 14959-14983. Sound skipped under dedServ.
                 * Style 13 does not reverse velocity. */
                rc = tr_projectile_hit_tiles(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                proj->ai[0] = 1.0f;
                proj->net_update = 1;
            } else if (proj->ai_style == 8) {
                rc = tr_projectile_ai_style_008_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 9) {
                rc = tr_projectile_ai_style_009_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 14) {
                if (proj->type == 870) {
                    rc = tr_projectile_ai_style_170_style14_on_tile_collide(
                        sim, proj, last_velocity);
                } else {
                    rc = tr_projectile_ai_style_014_on_tile_collide(sim, proj,
                                                                    last_velocity);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 15) {
                rc = tr_projectile_ai_style_015_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 25) {
                rc = tr_projectile_ai_style_025_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 16
                       || (proj_type_ok(proj->type)
                           && tr_proj_sets_explosive(proj->type))) {
                /* Projectile.cs 15091-15108. */
                if (proj->velocity.x != last_velocity.x) {
                    proj->velocity.x = last_velocity.x * -0.4f;
                    if (proj->type == 29)
                        proj->velocity.x *= 0.8f;
                }
                if (proj->velocity.y != last_velocity.y
                    && (double)last_velocity.y > 0.7 && proj->type != 102) {
                    proj->velocity.y = last_velocity.y * -0.4f;
                    if (proj->type == 29)
                        proj->velocity.y *= 0.8f;
                }
                if (proj->type == 134 || proj->type == 137 || proj->type == 140
                    || proj->type == 143 || proj->type == 303
                    || (proj->type >= 338 && proj->type <= 341)
                    || proj->type == 776 || proj->type == 780
                    || proj->type == 793 || proj->type == 796
                    || proj->type == 799 || proj->type == 784
                    || proj->type == 787 || proj->type == 790
                    || proj->type == 803 || proj->type == 804
                    || proj->type == 808 || proj->type == 809
                    || proj->type == 810 || proj->type == 805
                    || proj->type == 806 || proj->type == 807
                    || proj->type == 930) {
                    proj->velocity.x *= 0.0f;
                    proj->velocity.y *= 0.0f;
                    proj->alpha = 255;
                    proj->time_left = 3;
                }
            } else if (proj->ai_style == 17) {
                rc = tr_projectile_ai_style_017_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 21) {
                rc = tr_projectile_ai_style_021_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 32) {
                rc = tr_projectile_ai_style_032_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 33) {
                rc = tr_projectile_ai_style_033_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 48) {
                rc = tr_projectile_ai_style_048_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 24) {
                rc = tr_projectile_ai_style_024_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 49) {
                rc = tr_projectile_ai_style_049_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if ((proj->type == 181 || proj->type == 189
                        || proj->type == 566) && proj->penetrate > 0) {
                /* Projectile.cs 14747-14756. Type 357 damage scale is not
                 * in this lane. */
                proj->penetrate--;
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = 0.0f - last_velocity.x;
                if (proj->velocity.y != last_velocity.y)
                    proj->velocity.y = 0.0f - last_velocity.y;
            } else if (proj->type == 307 && proj->ai[1] < 5.0f) {
                /* Projectile.cs 14758-14764. */
                proj->ai[1] += 1.0f;
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = 0.0f - last_velocity.x;
                if (proj->velocity.y != last_velocity.y)
                    proj->velocity.y = 0.0f - last_velocity.y;
            } else if (proj->ai_style == 68) {
                /* Projectile.cs 15110-15115. */
                proj->velocity.x = 0.0f;
                proj->velocity.y = 0.0f;
                proj->alpha = 255;
                proj->time_left = 3;
                proj->net_update = 1;
            } else if (proj->ai_style == 96) {
                rc = tr_projectile_ai_style_096_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 99) {
                rc = tr_projectile_ai_style_099_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 496) {
                /* Projectile.cs 14645-14658. Bounce when the clipped axis is
                 * under 1; otherwise Kill. Kill does not skip the other axis. */
                if (proj->velocity.x != last_velocity.x) {
                    if (fabsf(proj->velocity.x) < 1.0f)
                        proj->velocity.x = 0.0f - last_velocity.x;
                    else {
                        rc = tr_projectile_kill(sim, proj);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
                if (proj->velocity.y != last_velocity.y) {
                    if (fabsf(proj->velocity.y) < 1.0f)
                        proj->velocity.y = 0.0f - last_velocity.y;
                    else {
                        rc = tr_projectile_kill(sim, proj);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            } else if (proj->type == 379) {
                rc = tr_projectile_ai_style_063_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 409) {
                rc = tr_projectile_ai_style_071_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 444) {
                rc = tr_projectile_ai_style_078_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 93) {
                rc = tr_projectile_ai_style_093_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 61) {
                rc = tr_player_fishing_bobber_on_tile_collide(sim, proj,
                                                              last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->ai_style == 69 || proj->ai_style == 109) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented OnTileCollide aiStyle=%d Projectile.cs 14401",
                                        (int)proj->ai_style);
            } else if (proj->type == 931) {
                /* Projectile.cs 14562-14567. */
                if (proj->velocity.x != last_velocity.x)
                    proj->velocity.x = last_velocity.x * -1.0f;
                if (proj->velocity.y != last_velocity.y)
                    proj->velocity.y = last_velocity.y * -1.0f;
            } else if (proj->type == 870) {
                /* Projectile.cs 15116-15121. After aiStyle 68, before Kill. */
                rc = tr_projectile_ai_style_170_on_tile_collide(sim, proj,
                                                                last_velocity);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                /* Default: position += velocity; Kill(). Projectile.cs 15123-15126. */
                proj->position.x += proj->velocity.x;
                proj->position.y += proj->velocity.y;
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* UpdatePosition. Projectile.cs 15236-15269. aiStyle 4 and 84
     * return without adding velocity. Style 84 is re-anchored in VanillaAI.
     * Types 756 and 961 (Sharp Tears) also skip. Type 933 (Zenith) is in the
     * same UpdatePosition skip list. Projectile.cs 15238. */
    if (proj->ai_style == 4 || proj->ai_style == 84 || proj->ai_style == 148) {
        /* Style 4, 84, and 148 do not add velocity. Projectile.cs 15238. */
    } else if (proj->type == 818) {
        /* Type 818 skips velocity add. Projectile.cs 15238. */
    } else if (proj->type == 756 || proj->type == 961 || proj->type == 933) {
        /* Sharp tears stay tile-anchored. Type 933 (Zenith) skips velocity. */
    } else if (proj->ai_style == 38) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdatePosition aiStyle Projectile.cs 15238");
    } else if (proj->ai_style == 7 && proj->ai[0] == 2.0f) {
        /* Latched grappling hook skips velocity add. Projectile.cs 15238. */
    } else if (proj_type_ok(proj->type) && tr_proj_sets_is_agolf_ball(proj->type)) {
        /* Golf balls skip UpdatePosition. Projectile.cs 15238. */
    } else if (proj->type == 856) {
        /* Stellar Tune note skips velocity add. Projectile.cs 15238. */
    } else if (proj->ai_style == 93 && proj->ai[0] < 0.0f) {
        /* Stuck nail follows the NPC; skip velocity add. Projectile.cs 15238. */
    } else if (proj->wet) {
        proj->position.x += wet_velocity.x;
        proj->position.y += wet_velocity.y;
    } else {
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
    }

    if (proj_type_ok(proj->type) && tr_proj_sets_main_proj_pet(proj->type)
        && proj->tile_collide) {
        /* Projectile.UpdatePosition. Projectile.cs 15249-15268. */
        int fall = 0;
        tr_vec2_t ppos;
        tr_vec2_t pvel;
        tr_vec4_t slope;
        if (proj->ai_style == 62)
            fall = 1;
        if (proj->type == 317 || proj->type == 387 || proj->type == 388
            || proj->type == 533 || proj->type == 759)
            fall = 1;
        ppos.x = proj->position.x;
        ppos.y = proj->position.y;
        pvel.x = proj->velocity.x;
        pvel.y = proj->velocity.y;
        slope = tr_tick_slope_collision(sim, ppos, pvel, proj->width,
                                        proj->height, 0.0f, fall);
        proj->position.x = slope.x;
        proj->position.y = slope.y;
        proj->velocity.x = slope.z;
        proj->velocity.y = slope.w;
    }

    if (!flag2 && !flag4 && proj->owner == sim->world.my_player
        && (proj->tile_collide || flag5)
        && !vec_eq(proj->position, proj->old_position)) {
        tr_vec2_t cur;
        tr_vec2_t oldp;
        int32_t sw = (override_width != -1) ? override_width : proj->width;
        int32_t sh = (override_height != -1) ? override_height : proj->height;
        cur.x = proj->position.x;
        cur.y = proj->position.y;
        oldp.x = proj->old_position.x;
        oldp.y = proj->old_position.y;
        /* Projectile.cs 15136-15141. Integer half-width when overridden. */
        if (override_width != -1 || override_height != -1) {
            cur.x = proj->position.x + (float)(proj->width / 2)
                - (float)(sw / 2);
            cur.y = proj->position.y + (float)(proj->height / 2)
                - (float)(sh / 2);
            oldp.x = proj->old_position.x + (float)(proj->width / 2)
                - (float)(sw / 2);
            oldp.y = proj->old_position.y + (float)(proj->height / 2)
                - (float)(sh / 2);
        }
        rc = switch_tiles_proj(sim, cur, sw, sh, oldp, 4);
        if (rc != TR_TICK_OK)
            return rc;
    }
    (void)override_width;
    (void)override_height;
    return TR_TICK_OK;
}

static int should_use_wind(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.ShouldUseWindPhysics. Projectile.cs 16398-16430. */
    if (!sim->world.wind_physics)
        return 0;
    if (proj_type_ok(proj->type)
        && !tr_proj_sets_wind_physics_immunity_is_null(proj->type))
        return !tr_proj_sets_wind_physics_immunity(proj->type);
    switch (proj->ai_style) {
    case 1:
    case 2:
    case 8:
    case 10:
    case 14:
    case 16:
    case 17:
    case 21:
    case 24:
    case 28:
    case 29:
    case 32:
    case 33:
    case 34:
    case 35:
    case 49:
    case 72:
    case 93:
    case 96:
    case 106:
        return 1;
    default:
        return 0;
    }
}

static int automatically_changes_direction(const tr_tick_projectile_t *proj)
{
    /* Projectile.AutomaticallyChangesDirection. Projectile.cs 13502-13508. */
    if ((proj->ai_style == 3 && proj->ai[0] == 1.0f)
        || (proj->ai_style == 7 && proj->ai[0] == 1.0f)
        || (proj->ai_style == 13 && proj->ai[0] == 1.0f)
        || proj->ai_style == 65 || proj->ai_style == 69
        || proj->ai_style == 114 || proj->ai_style == 123
        || proj->ai_style == 112 || proj->manual_direction_change
        || proj->ai_style == 67 || proj->ai_style == 26
        || proj->ai_style == 15)
        return 0;
    return proj->ai_style != 150;
}

static int splash_dummy_writes(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               int lava, int honey, uint32_t site)
{
    /* Culled NewDust plus dummy writes. Projectile.cs 13149-13211 / 13221-13285.
     * SoundEngine is skipped under Main.dedServ. */
    tr_tick_vec2_t splash_pos;
    int n;
    float dy;

    splash_pos.x = proj->position.x - 6.0f;
    splash_pos.y = proj->position.y + (float)(proj->height / 2) - 8.0f;
    if (site == 13263u)
        splash_pos.y = proj->position.y + (float)(proj->height / 2);
    if (dust_on_screen(sim, splash_pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented splash Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    if (lava)
        dy = 1.5f;
    else if (honey)
        dy = 1.0f;
    else
        dy = 4.0f;
    for (n = 0; n < 10; n++) {
        tr_ck_field_t *f;
        tr_ck_value_t *obj;
        tr_ck_value_t *vel;
        tr_ck_value_t *sc;
        tr_ck_value_t *al;
        tr_ck_value_t *ng;
        f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
        if (!f || (f->value.kind != TR_CK_KIND_ARRAY
                   && f->value.kind != TR_CK_KIND_LIST)
            || f->value.n < 6001)
            continue;
        obj = &f->value.u.seq.items[6000];
        vel = ck_obj_field(obj, "velocity");
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.y -= dy;
            vel->u.vec2.x *= 2.5f;
        }
        sc = ck_obj_field(obj, "scale");
        if (sc && sc->kind == TR_CK_KIND_F32)
            sc->u.f32 = 1.3f;
        al = ck_obj_field(obj, "alpha");
        if (al && al->kind == TR_CK_KIND_I32)
            al->u.i32 = 100;
        ng = ck_obj_field(obj, "noGravity");
        if (ng && ng->kind == TR_CK_KIND_BOOL)
            ng->b = 1u;
    }
    return TR_TICK_OK;
}

static int wet_section(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_vec2_t pos;
    int flag;
    int flag2;
    int rc;

    /* Projectile.cs 13102-13297. */
    if (proj->ignore_water)
        return TR_TICK_OK;
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    flag = tr_tick_lava_collision(sim, pos, proj->width, proj->height);
    flag2 = tr_tick_wet_collision(sim, pos, proj->width, proj->height);
    if (flag)
        proj->lava_wet = 1;
    if (sim->world.collision_honey)
        proj->honey_wet = 1;
    if (sim->world.collision_shimmer)
        proj->shimmer_wet = 1;
    if (proj->wet && !proj->lava_wet) {
        if (proj->type == 85 || proj->type == 15 || proj->type == 188) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 2) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented wet type 2 Projectile.cs 13126");
        }
    }
    if (proj->type == 34) {
        /* Projectile.cs 13132-13137. Flamelash dies in water, not lava. */
        if (proj->wet && !proj->lava_wet) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->lava_wet) {
            proj->lava_wet = 0;
            proj->wet = 0;
            flag2 = 0;
        }
    }
    if (proj->type == 80) {
        /* Projectile.cs 13140-13145. */
        flag2 = 0;
        proj->wet = 0;
        if (flag && proj->ai[0] >= 0.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (flag2) {
        if (proj->type != 155 && proj->wet_count == 0 && !proj->wet) {
            if (proj->shimmer_wet) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented shimmer splash Projectile.cs 13150");
            }
            rc = splash_dummy_writes(sim, proj, flag, proj->honey_wet, 13188u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->wet = 1;
    } else if (proj->wet) {
        proj->wet = 0;
        if (proj->type == 155) {
            proj->velocity.y *= 0.5f;
        } else if (proj->wet_count == 0) {
            proj->wet_count = 10;
            if (proj->shimmer_wet) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented shimmer leave splash Projectile.cs 13224");
            }
            rc = splash_dummy_writes(sim, proj, proj->lava_wet, proj->honey_wet,
                                     proj->lava_wet ? 13276u : 13263u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (!proj->wet) {
        proj->lava_wet = 0;
        proj->honey_wet = 0;
        proj->shimmer_wet = 0;
    }
    if (proj->wet_count > 0)
        proj->wet_count--;
    return TR_TICK_OK;
}

static int post_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                   tr_tick_vec2_t wet_velocity, int32_t slot, int *stop_update)
{
    int rc;
    int32_t cx;
    int32_t cy;
    const tr_world_t *w;
    float absx;

    *stop_update = 0;
    /* Projectile.cs 13091-13497. */
    if (should_use_wind(sim, proj)) {
        float center_x = proj->position.x + (float)(proj->width / 2);
        float center_y = proj->position.y + (float)(proj->height / 2);
        w = &sim->ck->world;
        cx = tr_f32_to_i32(center_x / 16.0f);
        cy = tr_f32_to_i32(center_y / 16.0f);
        if ((double)center_y < sim->world.world_surface * 16.0
            && tile_in_world(w, cx, cy)
            && tile_wall_at(w, cx, cy) == 0) {
            int wind_opp = (proj->velocity.x > 0.0f
                            && sim->world.wind_speed_current < 0.0f)
                || (proj->velocity.x < 0.0f
                    && sim->world.wind_speed_current > 0.0f);
            absx = fabsf(proj->velocity.x);
            if ((wind_opp
                 || absx < fabsf(sim->world.wind_speed_current
                                 * sim->world.wind_physics_strength) * 180.0f)
                && absx < 16.0f) {
                proj->velocity.x += sim->world.wind_speed_current
                    * sim->world.wind_physics_strength;
            }
        }
    }

    if (proj->owner < 255) {
        int32_t owner = proj->owner;
        if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP
            && !sim->players[owner].active) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->type == 242 || proj->type == 302 || proj->type == 638)
        proj->wet = 0;

    rc = wet_section(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->shimmer_wet) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Projectile.Shimmer Projectile.cs 13299");
    }

    proj->old_position = proj->position;
    proj->old_direction = proj->direction;
    rc = handle_movement(sim, proj, wet_velocity);
    if (rc != TR_TICK_OK)
        return rc;

    if (automatically_changes_direction(proj)) {
        if (proj->velocity.x < 0.0f)
            proj->direction = -1;
        else
            proj->direction = 1;
    }

    if (!proj->active) {
        *stop_update = 1;
        return TR_TICK_OK;
    }

    /* ProjLight is Lighting.AddLight. Presentation. Projectile.cs 13314. */

    if (!proj->npc_proj && proj->friendly) {
        int32_t owner = proj->owner;
        if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP
            && sim->players[owner].magic_quiver && proj->extra_updates < 1
            && proj->arrow)
            proj->extra_updates = 1;
    }

    if (proj->type == 2 || proj->type == 82 || proj->type == 172
        || proj->type == 103 || proj->type == 278 || proj->type == 4
        || proj->type == 5) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Update dust type=%d Projectile.cs 13319",
                                (int)proj->type);
    }

    rc = projectile_damage(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->type == 434 && proj->local_ai[0] == 0.0f && proj->num_updates == 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented type 434 extraUpdates Projectile.cs 13361");
    }

    if (sim->world.net_mode != 1
        && (proj->type == 99 || proj->type == 1013 || proj->type == 655
            || proj->type == 727 || proj->type == 1014 || proj->type == 1021)) {
        tr_vec2_t pos;
        tr_vec2_t oldp;
        /* Projectile.cs 13369. objType 3. Plate hits fail closed. */
        pos.x = proj->position.x;
        pos.y = proj->position.y;
        oldp.x = proj->old_position.x;
        oldp.y = proj->old_position.y;
        rc = switch_tiles_proj(sim, pos, proj->width, proj->height, oldp, 3);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj_type_ok(proj->type)) {
        int32_t mode = tr_proj_sets_trailing_mode(proj->type);
        if (mode == 0) {
            int32_t ti;
            tr_tick_vec2_t saved_pos9;
            /* Projectile.cs 13372-13377. oldPos.Length is TrailCacheLength.
             * Style 174 extra slots live past the typed bind cap of 10. */
            saved_pos9 = proj->old_pos[9];
            for (ti = 9; ti > 0; ti--)
                proj->old_pos[ti] = proj->old_pos[ti - 1];
            proj->old_pos[0] = proj->position;
            if (tr_projectile_style174_supported_type(proj->type)) {
                rc = shift_extra_trail(sim, slot, saved_pos9, proj->old_rot[9],
                                       proj->old_sprite_direction[9]);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (mode == 2) {
            int32_t ti;
            tr_tick_vec2_t saved_pos9;
            float saved_rot9;
            int32_t saved_dir9;
            /* Projectile.cs 13405-13414. Bind cap is 10; extra TrailCacheLength
             * slots (type 715 is 20) stay in the checkpoint tree. */
            saved_pos9 = proj->old_pos[9];
            saved_rot9 = proj->old_rot[9];
            saved_dir9 = proj->old_sprite_direction[9];
            for (ti = 9; ti > 0; ti--) {
                proj->old_pos[ti] = proj->old_pos[ti - 1];
                proj->old_rot[ti] = proj->old_rot[ti - 1];
                proj->old_sprite_direction[ti] = proj->old_sprite_direction[ti - 1];
            }
            proj->old_pos[0] = proj->position;
            proj->old_rot[0] = proj->rotation;
            proj->old_sprite_direction[0] = proj->sprite_direction;
            rc = shift_extra_trail(sim, slot, saved_pos9, saved_rot9, saved_dir9);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (mode == 3) {
            int32_t ti;
            int32_t n32;
            float amount;
            tr_tick_vec2_t saved_p9;
            float saved_r9;
            int32_t saved_d9;
            /* Projectile.cs 13416-13437. Bind cap is 10; extra TrailCacheLength
             * slots stay zero in the checkpoint prefix-truncated copy. */
            saved_p9 = proj->old_pos[9];
            saved_r9 = proj->old_rot[9];
            saved_d9 = proj->old_sprite_direction[9];
            for (ti = 9; ti > 0; ti--) {
                proj->old_pos[ti] = proj->old_pos[ti - 1];
                proj->old_rot[ti] = proj->old_rot[ti - 1];
                proj->old_sprite_direction[ti] = proj->old_sprite_direction[ti - 1];
            }
            proj->old_pos[0] = proj->position;
            proj->old_rot[0] = proj->rotation;
            proj->old_sprite_direction[0] = proj->sprite_direction;
            if (tr_projectile_style193_supported_type(proj->type)) {
                rc = tr_projectile_style193_trail_tail(sim, proj, saved_p9,
                                                       saved_r9, saved_d9);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            amount = 0.65f;
            for (n32 = 9; n32 > 0; n32--) {
                tr_tick_vec2_t a;
                tr_tick_vec2_t b;
                tr_tick_vec2_t d;
                float len;
                if (proj->old_pos[n32].x == 0.0f && proj->old_pos[n32].y == 0.0f)
                    continue;
                a = proj->old_pos[n32];
                b = proj->old_pos[n32 - 1];
                d.x = a.x - b.x;
                d.y = a.y - b.y;
                len = vec_len(d);
                if (len > 2.0f) {
                    proj->old_pos[n32].x = a.x + (b.x - a.x) * amount;
                    proj->old_pos[n32].y = a.y + (b.y - a.y) * amount;
                }
                d.x = b.x - proj->old_pos[n32].x;
                d.y = b.y - proj->old_pos[n32].y;
                if (d.x == 0.0f && d.y == 0.0f) {
                    proj->old_rot[n32] = 0.0f;
                } else {
                    len = vec_len(d);
                    if (len == 0.0f || len != len)
                        proj->old_rot[n32] = 0.0f;
                    else
                        proj->old_rot[n32] = (float)atan2((double)(d.y / len),
                                                          (double)(d.x / len));
                }
            }
        } else if (mode == 4) {
            int32_t ti;
            tr_tick_vec2_t delta;
            int32_t owner;
            /* Projectile.cs 13439-13451. Bind cap is 10; extra TrailCacheLength
             * slots stay in the checkpoint tree and rotate in place. */
            rc = shift_extra_proj_trail(sim, slot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = link_extra_proj_trail_from_sim(sim, slot, proj);
            if (rc != TR_TICK_OK)
                return rc;
            delta.x = 0.0f;
            delta.y = 0.0f;
            owner = proj->owner;
            if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP) {
                delta.x = sim->players[owner].position.x
                    - sim->players[owner].old_position.x;
                delta.y = sim->players[owner].position.y
                    - sim->players[owner].old_position.y;
            }
            if (proj->num_updates == 0) {
                rc = add_extra_proj_trail_pos(sim, slot, delta.x, delta.y);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (ti = 9; ti > 0; ti--) {
                proj->old_pos[ti] = proj->old_pos[ti - 1];
                proj->old_rot[ti] = proj->old_rot[ti - 1];
                proj->old_sprite_direction[ti] = proj->old_sprite_direction[ti - 1];
                if (proj->num_updates == 0
                    && (proj->old_pos[ti].x != 0.0f
                        || proj->old_pos[ti].y != 0.0f)) {
                    proj->old_pos[ti].x += delta.x;
                    proj->old_pos[ti].y += delta.y;
                }
            }
            proj->old_pos[0] = proj->position;
            proj->old_rot[0] = proj->rotation;
            proj->old_sprite_direction[0] = proj->sprite_direction;
        } else if (mode == 1 || mode == 5) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented TrailingMode=%d Projectile.cs 13372",
                                    (int)mode);
        }
    }

    if (proj_type_ok(proj->type) && tr_proj_sets_is_add2_turret(proj->type)
        && sim->world.dd2_event_ongoing)
        proj->time_left++;

    proj->time_left--;
    if (proj->time_left <= 0) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->penetrate == 0) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (!proj->active || proj->owner != sim->world.my_player)
        return TR_TICK_OK;

    if (proj->net_update2)
        proj->net_update = 1;
    if (!proj->active)
        proj->net_spam = 0;
    if (proj->net_update) {
        if (proj->net_spam < 60) {
            proj->net_spam += 5;
            /* NetMessage.SendData is net-only. */
            proj->net_update2 = 0;
        } else {
            proj->net_update2 = 1;
        }
    }
    if (proj->net_spam > 0)
        proj->net_spam--;
    (void)slot;
    return TR_TICK_OK;
}

static int update_one(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t slot)
{
    int rc;

    /* Projectile.Update. Projectile.cs 12986-13500. */
    if (!proj->active)
        return TR_TICK_OK;

    if (sim->world.net_mode == 1 && proj_type_ok(proj->type)
        && (tr_proj_sets_is_agolf_ball(proj->type) || proj->type == 820)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client golf section load Projectile.cs 12991");
    }

    proj->num_updates = proj->extra_updates;
    while (proj->num_updates >= 0) {
        tr_tick_vec2_t wet_velocity;
        int j;
        proj->num_updates--;
        if (proj->type == 640 && proj->ai[1] > 0.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented type 640 extra-update skip Projectile.cs 13001");
        }

        if (proj->position.x <= sim->world.left_world
            || proj->position.x + (float)proj->width >= sim->world.right_world
            || proj->position.y <= sim->world.top_world
            || proj->position.y + (float)proj->height >= sim->world.bottom_world) {
            proj->active = 0;
            return TR_TICK_OK;
        }

        if (!proj->no_enchantment_visuals) {
            rc = update_enchantment_visuals(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            /* ignoreErrors catch rebuilt the slot; Update does not continue. */
            if (!proj->active && proj->type == 0)
                return TR_TICK_OK;
        }

        if (proj->minion || proj->sentry) {
            tr_tick_player_t *owner_pl;
            int32_t owner;
            /* Projectile.cs 13016-13026. DamageType is a TML class and is
             * null after GetUninitializedObject restore; the step harness
             * assigns DamageClass.Default. A copper-loadout player has no
             * class bonuses, so GetTotalDamage.ApplyTo(x) == x and
             * GetTotalCritChance / GetTotalArmorPenetration are 0. */
            owner = proj->owner;
            if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "minion damage owner=%d Projectile.cs 13018",
                                        (int)owner);
            owner_pl = &sim->players[owner];
            (void)owner_pl;
            proj->damage = tr_f32_to_i32((float)proj->original_damage);
            proj->crit = tr_f32_to_i32(5.0e-6f);
            proj->armor_penetration = tr_f32_to_i32(5.0e-6f);
        }

        if (proj->minion && proj->num_updates == -1 && proj->type != 625
            && proj->type != 628) {
            tr_tick_player_t *owner_pl;
            int32_t owner;
            /* Projectile.cs 13028-13050. */
            owner = proj->owner;
            if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "minion slots owner=%d Projectile.cs 13029",
                                        (int)owner);
            owner_pl = &sim->players[owner];
            proj->minion_pos = owner_pl->num_minions;
            if (owner_pl->slots_minions + proj->minion_slots
                    > (float)owner_pl->max_minions
                && owner == sim->world.my_player) {
                if (proj->type == 627 || proj->type == 626) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented stardust dragon minion cap Projectile.cs 13031");
                }
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                owner_pl->num_minions++;
                owner_pl->slots_minions += proj->minion_slots;
            }
        }

        {
            float num3 = 1.0f + (proj->velocity.x < 0.0f ? -proj->velocity.x
                                                         : proj->velocity.x) / 3.0f;
            if (proj->gfx_off_y > 0.0f) {
                proj->gfx_off_y -= num3 * proj->step_speed;
                if (proj->gfx_off_y < 0.0f)
                    proj->gfx_off_y = 0.0f;
            } else if (proj->gfx_off_y < 0.0f) {
                proj->gfx_off_y += num3 * proj->step_speed;
                if (proj->gfx_off_y > 0.0f)
                    proj->gfx_off_y = 0.0f;
            }
            if (proj->gfx_off_y > 16.0f)
                proj->gfx_off_y = 16.0f;
            if (proj->gfx_off_y < -16.0f)
                proj->gfx_off_y = -16.0f;
        }

        wet_velocity = proj->velocity;
        proj->old_velocity = proj->velocity;
        proj->who_am_i = slot;
        if (proj->sound_delay > 0)
            proj->sound_delay--;
        proj->net_update = 0;
        for (j = 0; j < 255; j++) {
            if (proj->player_immune[j] > 0)
                proj->player_immune[j]--;
        }
        if (proj->uses_local_npc_immunity) {
            int k;
            for (k = 0; k < 200; k++) {
                if (proj->local_npc_immunity[k] > 0)
                    proj->local_npc_immunity[k]--;
            }
        }

        rc = projectile_ai(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

        {
            int stop_update = 0;
            rc = post_ai(sim, proj, wet_velocity, slot, &stop_update);
            if (rc != TR_TICK_OK)
                return rc;
            if (stop_update)
                return TR_TICK_OK;
        }
    }
    proj->net_update = 0;
    return TR_TICK_OK;
}

int tr_tick_phase_projectile(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_projectile_t *proj;
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "projectile phase has no sim");
    if (slot < 0 || slot >= TR_PROJ_MAX)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "projectile slot %d", (int)slot);
    if (slot >= sim->projectile_count)
        return TR_TICK_OK;
    proj = &sim->projectiles[slot];
    /* LuminiteTickPhases.cs 283-284: headless skips inactive slots. */
    if (!proj->active)
        return TR_TICK_OK;
    return update_one(sim, proj, slot);
}
