/* Exact port of Projectile.VanillaAI aiStyle 61 (ProjAIStyleID.Bobber).
 * Oracle: Projectile.cs 22229-22230 dispatch and AI_061_FishingBobber at
 * 37913-38078, GetWaterLine 38080-38106, DoASplash 38108-38120.
 * Census bobber types: 360-366, 381, 382, 760, 775, 986-993. Unknown
 * types fail closed. Dust and SoundEngine are skipped under Main.dedServ
 * or culled off-screen before RNG.
 *
 * FishingCheck entry (Projectile.cs 15272-15347) is the overlap with the
 * wave-42 fishing-catch lane: this file ports pond state, GetFishingConditions,
 * luck, and the Next(100) miss return. Catch-table arms
 * (FishingCheck_RollDropLevels / ProbeForQuestFish / RollEnemySpawns /
 * RollItemDrop / CatchFish) stay fail-closed with a cite.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static const int32_t k_style61_types[] = {
    360, 361, 362, 363, 364, 365, 366, 381, 382, 760, 775,
    986, 987, 988, 989, 990, 991, 992, 993
};

int tr_projectile_style61_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style61_types) / sizeof(k_style61_types[0]); i++) {
        if (k_style61_types[i] == type)
            return 1;
    }
    return 0;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 75-78. Integer half-size. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static float player_center_x(const tr_tick_player_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static float player_center_y(const tr_tick_player_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static int player_cced(const tr_tick_player_t *p)
{
    /* Player.CCed Player.cs 2321. */
    if (!p->frozen && !p->webbed)
        return p->stoned ? 1 : 0;
    return 1;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint8_t tile_liquid_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y) || !w->liquid)
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static int tile_liquid_type(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y) || !w->liquid)
        return 0;
    return (int)(w->liquid[tr_tile_id(w, x, y)].flags & TR_LIQUID_TYPE_MASK);
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_actuated_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTUATED) != 0;
}

static int tile_half_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int tile_slope_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (int)((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_SLOPE_MASK)
                 >> TR_STATE_SLOPE_SHIFT);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int worldgen_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j, noDoors=false). WorldGen.cs 51917-51933.
     * OOB / missing tile: catch returns false. Null tile returns true; the
     * tick world always has a cell. */
    const tr_world_t *w;
    uint16_t t;

    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    if (!tile_active_at(w, x, y))
        return 0;
    t = tile_type_at(w, x, y);
    if (t >= 699)
        return 0;
    if (!sim->world.tile_solid[t] || sim->world.tile_solid_top[t])
        return 0;
    if (tile_half_at(w, x, y) || tile_slope_at(w, x, y) != 0)
        return 0;
    if (tile_actuated_at(w, x, y))
        return 0;
    return 1;
}

static float fishing_bobber_get_water_line(const tr_tick_projectile_t *proj,
                                           const tr_world_t *w, int32_t x,
                                           int32_t y)
{
    /* Projectile.AI_061_FishingBobber_GetWaterLine. Projectile.cs 38080-38106. */
    float result;
    uint8_t liq;

    result = proj->position.y + (float)proj->height;
    liq = tile_liquid_at(w, x, y - 1);
    if (liq > 0) {
        result = (float)(y * 16);
        result -= (float)((int)liq / 16);
        return result;
    }
    liq = tile_liquid_at(w, x, y);
    if (liq > 0) {
        result = (float)((y + 1) * 16);
        result -= (float)((int)liq / 16);
        return result;
    }
    liq = tile_liquid_at(w, x, y + 1);
    if (liq > 0) {
        result = (float)((y + 2) * 16);
        result -= (float)((int)liq / 16);
    }
    return result;
}

typedef struct {
    int32_t pole_power;
    int32_t pole_item_type;
    int32_t bait_power;
    int32_t bait_item_type;
    int32_t final_level;
} fishing_cond_t;

static int find_buff_index(const tr_tick_player_t *p, int32_t type)
{
    /* Player.FindBuffIndex. Player.cs 3690-3700. */
    int32_t i;
    for (i = 0; i < 44; i++) {
        if (p->buff_type[i] == type)
            return (int)i;
    }
    return -1;
}

static float fishing_power_multiplier(const tr_tick_sim_t *sim)
{
    /* Player.Fishing_GetPowerMultiplier. Player.cs 35211-35245.
     * Main.cloudBGAlpha is schema-skipped presentation and treated as 0.
     * PlayerLoader.GetFishingLevel is a no-op without ModPlayer. */
    float num = 1.0f;
    if (sim->world.raining)
        num *= 1.2f;
    if (sim->world.day_time
        && (sim->world.time < 5400.0 || sim->world.time > 48600.0))
        num *= 1.3f;
    if (sim->world.day_time && sim->world.time > 16200.0
        && sim->world.time < 37800.0)
        num *= 0.8f;
    if (!sim->world.day_time && sim->world.time > 6480.0
        && sim->world.time < 25920.0)
        num *= 0.8f;
    if (sim->world.moon_phase == 0)
        num *= 1.1f;
    if (sim->world.moon_phase == 1 || sim->world.moon_phase == 7)
        num *= 1.05f;
    if (sim->world.moon_phase == 3 || sim->world.moon_phase == 5)
        num *= 0.95f;
    if (sim->world.moon_phase == 4)
        num *= 0.9f;
    if (sim->world.blood_moon)
        num *= 1.1f;
    return num;
}

static int get_fishing_conditions(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                  fishing_cond_t *out)
{
    /* Player.GetFishingConditions. Player.cs 35173-35206. */
    const tr_tick_item_t *pole;
    const tr_tick_item_t *bait;
    int32_t i;
    int32_t num;
    int32_t num2;
    int32_t sel;

    memset(out, 0, sizeof(*out));
    sel = p->selected_item;
    if (sel < 0 || sel >= 59)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "selectedItem out of range Player.cs 35277");
    pole = &p->inventory[sel];
    if (pole->fishing_pole == 0) {
        for (i = 0; i < 58; i++) {
            if (p->inventory[i].fishing_pole > pole->fishing_pole)
                pole = &p->inventory[i];
        }
    }
    bait = NULL;
    for (i = 54; i < 58; i++) {
        if (p->inventory[i].stack > 0 && p->inventory[i].bait > 0) {
            bait = &p->inventory[i];
            break;
        }
    }
    if (!bait) {
        for (i = 0; i < 50; i++) {
            if (p->inventory[i].stack > 0 && p->inventory[i].bait > 0) {
                bait = &p->inventory[i];
                break;
            }
        }
    }
    out->pole_power = pole->fishing_pole;
    out->pole_item_type = pole->type;
    if (bait) {
        out->bait_power = bait->bait;
        out->bait_item_type = bait->type;
    }
    if (out->bait_item_type == 2673)
        return TR_TICK_OK;
    if (out->bait_power == 0 || out->pole_power == 0)
        return TR_TICK_OK;
    num = 0;
    if (find_buff_index(p, 25) != -1)
        num += 5;
    if (p->can_float_in_water && p->wet)
        num += 5;
    if (p->sitting.is_sitting) {
        if (!p->sitting.details.is_a_toilet)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented TryGetSittingBlock Player.cs 35199");
        num += 5;
    }
    num2 = out->bait_power + out->pole_power + p->fishing_skill + num;
    out->final_level = tr_f32_to_i32((float)num2 * fishing_power_multiplier(sim));
    return TR_TICK_OK;
}

static int intern_fishing_text(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               const char *s)
{
    int32_t n;
    if (!s)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "displayedFishingInfo text Projectile.cs 15317");
    n = (int32_t)strlen(s);
    if (tr_tick_sim_intern(sim, s, n, &p->displayed_fishing_info) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "displayedFishingInfo intern Projectile.cs 15317");
    return TR_TICK_OK;
}

static void get_fishing_pond_width(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                                   int32_t *min_x, int32_t *max_x)
{
    /* Projectile.GetFishingPondWidth. Projectile.cs 15965-15976. */
    const tr_world_t *w = &sim->ck->world;
    *min_x = x;
    *max_x = x;
    while (*min_x > 10 && tile_in_world(w, *min_x, y)
           && tile_liquid_at(w, *min_x, y) > 0
           && !worldgen_solid_tile(sim, *min_x, y)) {
        (*min_x)--;
    }
    while (*max_x < sim->world.max_tiles_x - 10
           && tile_in_world(w, *max_x, y)
           && tile_liquid_at(w, *max_x, y) > 0
           && !worldgen_solid_tile(sim, *max_x, y)) {
        (*max_x)++;
    }
}

static int get_fishing_pond_state(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                  int *in_lava, int *in_honey,
                                  int32_t *num_waters, int32_t *chum_count)
{
    /* Projectile.GetFishingPondState. Projectile.cs 15937-15963.
     * ChumBucketProjectileHelper is unbound; GetChumsInLocation is 0 when
     * no type-820 chum has been recorded. Active chum 820 stays fail-closed. */
    const tr_world_t *w = &sim->ck->world;
    int32_t min_x;
    int32_t max_x;
    int32_t i;
    int32_t p;

    *in_lava = 0;
    *in_honey = 0;
    *num_waters = 0;
    *chum_count = 0;
    for (p = 0; p < sim->projectile_count && p < 1000; p++) {
        tr_tick_projectile_t *other = &sim->projectiles[p];
        if (other->active && other->type == 820 && other->time_left > 60)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented GetChumsInLocation Projectile.cs 15957");
    }
    get_fishing_pond_width(sim, x, y, &min_x, &max_x);
    for (i = min_x; i <= max_x; i++) {
        int32_t num = y;
        while (tile_in_world(w, i, num) && tile_liquid_at(w, i, num) > 0
               && !worldgen_solid_tile(sim, i, num)
               && num < sim->world.max_tiles_y - 10) {
            (*num_waters)++;
            num++;
            if (tile_in_world(w, i, num)) {
                int lt = tile_liquid_type(w, i, num);
                if (lt == 1)
                    *in_lava = 1;
                else if (lt == 2)
                    *in_honey = 1;
            }
        }
    }
    if (*in_honey)
        *num_waters = (int32_t)((double)(*num_waters) * 1.5);
    return TR_TICK_OK;
}

static int fishing_check(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         tr_tick_player_t *player)
{
    /* Projectile.FishingCheck. Projectile.cs 15272-15447.
     * Catch-table arms stay fail-closed. Overlap with wave-42 fishing catch. */
    fishing_cond_t cond;
    int32_t fx;
    int32_t fy;
    int in_lava = 0;
    int in_honey = 0;
    int32_t water_tiles = 0;
    int32_t chums = 0;
    int32_t fishing_level;
    int32_t water_needed;
    float atmo;
    float water_quality;
    float num;
    int32_t num2;
    int rc;
    char buf[64];

    if (player->wet) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FishingCheck owner wet Projectile.cs 15275");
    }
    fx = tr_f32_to_i32(center_x(proj) / 16.0f);
    fy = tr_f32_to_i32(center_y(proj) / 16.0f);
    rc = get_fishing_pond_state(sim, fx, fy, &in_lava, &in_honey,
                                &water_tiles, &chums);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.not_the_bees_world) {
        if (tr_rng_next_max(&sim->main_rand, 2, 15282u) == 0)
            in_honey = 0;
    }
    if (water_tiles < 75) {
        return intern_fishing_text(sim, player, "Not Enough Water!");
    }
    rc = get_fishing_conditions(sim, player, &cond);
    if (rc != TR_TICK_OK)
        return rc;
    if (cond.bait_item_type == 2673) {
        rc = intern_fishing_text(sim, player, "Warning!");
        if (rc != TR_TICK_OK)
            return rc;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FishingCheck truffle worm Projectile.cs 15292");
    }
    fishing_level = cond.final_level;
    if (fishing_level == 0)
        return TR_TICK_OK;
    if (chums > 0)
        fishing_level += 11;
    if (chums > 1)
        fishing_level += 6;
    if (chums > 2)
        fishing_level += 3;
    {
        int n = snprintf(buf, sizeof(buf), "%d Fishing Power", (int)fishing_level);
        if (n < 0 || n >= (int)sizeof(buf))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "FishingPower format Projectile.cs 15317");
        rc = intern_fishing_text(sim, player, buf);
        if (rc != TR_TICK_OK)
            return rc;
    }
    water_needed = 300;
    num = (float)sim->world.max_tiles_x / 4200.0f;
    num *= num;
    atmo = (float)((double)(proj->position.y / 16.0f - (60.0f + 10.0f * num))
                   / (sim->world.world_surface / 6.0));
    if ((double)atmo < 0.25)
        atmo = 0.25f;
    if (atmo > 1.0f)
        atmo = 1.0f;
    water_needed = tr_f32_to_i32((float)water_needed * atmo);
    water_quality = (float)water_tiles / (float)water_needed;
    if (water_quality < 1.0f)
        fishing_level = tr_f32_to_i32((float)fishing_level * water_quality);
    water_quality = 1.0f - water_quality;
    if (water_tiles < water_needed) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GameUI.FullFishingPower Projectile.cs 15335");
    }
    if (player->luck < 0.0f) {
        if ((float)tr_rng_next_double(&sim->main_rand, 15338u) < (0.0f - player->luck)) {
            fishing_level = tr_f64_to_i32(
                (double)fishing_level
                * (0.9 - tr_rng_next_double(&sim->main_rand, 15339u) * 0.3));
        }
    } else if ((float)tr_rng_next_double(&sim->main_rand, 15341u) < player->luck) {
        fishing_level = tr_f64_to_i32(
            (double)fishing_level
            * (1.1 + tr_rng_next_double(&sim->main_rand, 15342u) * 0.3));
    }
    num2 = (fishing_level + 75) / 2;
    if (tr_rng_next_max(&sim->main_rand, 100, 15346u) > num2)
        return TR_TICK_OK;
    if (sim->world.remix_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FishingCheck remix height Projectile.cs 15350");
    }
    /* heightLevel is assigned with no RNG on the standard path. The next
     * arm is the catch table. Wave-42 fishing catch owns those rolls. */
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FishingCheck_RollDropLevels Projectile.cs 15381");
}

static int reduce_remaining_chums(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.ReduceRemainingChumsInPool. Projectile.cs 37869-37910. */
    int32_t x;
    int32_t num;
    int32_t i;
    int32_t found = 0;
    int32_t min_x;
    int32_t max_x;
    int32_t j;
    int32_t idx[16];
    int32_t nidx = 0;
    const tr_world_t *w;

    x = tr_f32_to_i32(center_x(proj)) / 16;
    num = tr_f32_to_i32(center_y(proj)) / 16;
    for (i = 0; i < 1000 && i < sim->projectile_count; i++) {
        tr_tick_projectile_t *other = &sim->projectiles[i];
        if (other->active && other->owner == sim->world.my_player
            && other->time_left > 60 && other->type == 820)
            found++;
    }
    if (found == 0)
        return TR_TICK_OK;
    w = &sim->ck->world;
    get_fishing_pond_width(sim, x, num, &min_x, &max_x);
    for (j = min_x; j <= max_x; j++) {
        int32_t num2 = num;
        while (tile_in_world(w, j, num2) && tile_liquid_at(w, j, num2) > 0
               && !worldgen_solid_tile(sim, j, num2)
               && num2 < sim->world.max_tiles_y - 10) {
            int32_t py;
            num2++;
            py = num2;
            for (i = 0; i < 1000 && i < sim->projectile_count; i++) {
                tr_tick_projectile_t *other = &sim->projectiles[i];
                int32_t tx;
                int32_t ty;
                if (!other->active || other->owner != sim->world.my_player
                    || other->time_left <= 60 || other->type != 820)
                    continue;
                tx = tr_f32_to_i32((center_x(other) + 0.0f) / 16.0f);
                ty = tr_f32_to_i32((center_y(other) + 16.0f) / 16.0f);
                if (tx == j && ty == py) {
                    if (nidx < 16)
                        idx[nidx++] = i;
                }
            }
        }
    }
    for (i = 0; i < nidx; i++) {
        sim->projectiles[idx[i]].ai[0] += 1.0f;
        sim->projectiles[idx[i]].net_update = 1;
    }
    return TR_TICK_OK;
}

static int do_a_splash(tr_tick_sim_t *sim)
{
    /* Projectile.AI_061_FishingBobber_DoASplash. Projectile.cs 38108-38120.
     * Dust.NewDust at netMode 0 screen-culls before RNG; PlaySound is
     * skipped under Main.dedServ. Fixtures that reach this arm stay closed. */
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_061_FishingBobber_DoASplash Projectile.cs 38108");
}

int tr_projectile_ai_style_061_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    /* Projectile.HandleMovement aiStyle 61. Projectile.cs 15015-15020. */
    (void)sim;
    if (proj->velocity.x != last.x)
        proj->velocity.x = last.x * -0.3f;
    if (proj->velocity.y != last.y && last.y > 1.0f)
        proj->velocity.y = last.y * -0.3f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_061(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *player;
    int32_t owner;
    int flag;
    int flag2;
    int flag3;
    int rc;
    fishing_cond_t cond;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 61 has no sim");
    if (!tr_projectile_style61_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 61 type=%d Projectile.cs 37913",
                                (int)proj->type);
    }
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_061 owner=%d Projectile.cs 37915", (int)owner);
    player = &sim->players[owner];

    /* Projectile.cs 37916-37931. Fancy bobbers 986-993 skip the shoot match. */
    flag = (proj->type >= 986 && proj->type <= 993) ? 1 : 0;
    proj->time_left = 60;
    flag2 = 0;
    {
        int32_t sel = player->selected_item;
        const tr_tick_item_t *held;
        if (sel < 0 || sel >= 59)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "selectedItem Projectile.cs 37919");
        held = &player->inventory[sel];
        if (held->fishing_pole == 0 || player_cced(player) || player->no_items)
            flag2 = 1;
        else if (held->shoot != proj->type && !flag)
            flag2 = 1;
        else if (player->pulley)
            flag2 = 1;
        else if (player->dead)
            flag2 = 1;
    }
    if (flag2) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    if (proj->ai[1] > 0.0f && proj->local_ai[1] != 0.0f) {
        proj->local_ai[1] = 0.0f;
        if (!proj->lava_wet && !proj->honey_wet) {
            rc = do_a_splash(sim);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->ai[0] >= 1.0f) {
        if (proj->ai[0] == 2.0f) {
            proj->ai[0] += 1.0f;
            /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 37942. */
            if (!proj->lava_wet && !proj->honey_wet) {
                rc = do_a_splash(sim);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->local_ai[0] < 100.0f)
            proj->local_ai[0] += 1.0f;
        if (proj->frame_counter == 0) {
            proj->frame_counter = 1;
            rc = reduce_remaining_chums(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->tile_collide = 0;
        {
            int num = 10;
            float vx = center_x(proj);
            float vy = center_y(proj);
            float num2 = player_center_x(player) - vx;
            float num3 = player_center_y(player) - vy;
            float num4 = (float)sqrt((double)(num2 * num2 + num3 * num3));
            if (num4 > 3000.0f) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                return TR_TICK_OK;
            }
            num4 = 15.9f / num4;
            num2 *= num4;
            num3 *= num4;
            proj->velocity.x = (proj->velocity.x * (float)(num - 1) + num2)
                / (float)num;
            proj->velocity.y = (proj->velocity.y * (float)(num - 1) + num3)
                / (float)num;
            proj->rotation = (float)atan2((double)proj->velocity.y,
                                          (double)proj->velocity.x)
                + 1.57f;
            if (sim->world.my_player == owner) {
                int32_t ax = tr_f32_to_i32(proj->position.x);
                int32_t ay = tr_f32_to_i32(proj->position.y);
                int32_t bx = tr_f32_to_i32(player->position.x);
                int32_t by = tr_f32_to_i32(player->position.y);
                if (rect_intersects(ax, ay, proj->width, proj->height,
                                    bx, by, player->width, player->height)) {
                    rc = tr_projectile_kill(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        return TR_TICK_OK;
    }

    flag3 = 0;
    {
        float vx = center_x(proj);
        float vy = center_y(proj);
        float num5 = player_center_x(player) - vx;
        float num6 = player_center_y(player) - vy;
        proj->rotation = (float)atan2((double)num6, (double)num5) + 1.57f;
        if ((float)sqrt((double)(num5 * num5 + num6 * num6)) > 900.0f)
            proj->ai[0] = 1.0f;
    }

    if (proj->wet) {
        if (proj->shimmer_wet) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_061 shimmerWet Projectile.cs 37985");
        }
        proj->rotation = 0.0f;
        proj->velocity.x *= 0.9f;
        if (proj->velocity.y > 0.0f)
            proj->velocity.y *= 0.5f;
        {
            int32_t num7;
            int32_t num8;
            float num10;
            float cy;
            num7 = tr_f32_to_i32(center_x(proj) / 16.0f);
            num8 = tr_f32_to_i32(center_y(proj) / 16.0f);
            num10 = fishing_bobber_get_water_line(proj, &sim->ck->world, num7,
                                                  num8);
            cy = center_y(proj);
            if (cy > num10) {
                proj->velocity.y -= 0.1f;
                if (proj->velocity.y < -8.0f)
                    proj->velocity.y = -8.0f;
                if (cy + proj->velocity.y < num10)
                    proj->velocity.y = num10 - cy;
            } else {
                proj->velocity.y = num10 - cy;
            }
        }
        if ((double)proj->velocity.y >= -0.01
            && (double)proj->velocity.y <= 0.01)
            flag3 = 1;
    } else {
        if (proj->velocity.y == 0.0f)
            proj->velocity.x *= 0.95f;
        proj->velocity.x *= 0.98f;
        proj->velocity.y += 0.2f;
        if (proj->velocity.y > 15.9f)
            proj->velocity.y = 15.9f;
    }

    if (sim->world.my_player == owner) {
        rc = get_fishing_conditions(sim, player, &cond);
        if (rc != TR_TICK_OK)
            return rc;
        if (cond.bait_item_type == 2673) {
            rc = intern_fishing_text(sim, player, "Warning!");
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->ai[1] != 0.0f)
        flag3 = 1;
    if (!flag3)
        return TR_TICK_OK;

    if (proj->ai[1] == 0.0f && sim->world.my_player == owner) {
        int32_t final_fishing_level;
        rc = get_fishing_conditions(sim, player, &cond);
        if (rc != TR_TICK_OK)
            return rc;
        final_fishing_level = cond.final_level;
        if (tr_rng_next_max(&sim->main_rand, 300, 38049u) < final_fishing_level)
            proj->local_ai[1] += (float)tr_rng_next_range(&sim->main_rand, 1, 3,
                                                          38050u);
        proj->local_ai[1] += (float)(final_fishing_level / 30);
        proj->local_ai[1] += (float)tr_rng_next_range(&sim->main_rand, 1, 3,
                                                      38053u);
        if (tr_rng_next_max(&sim->main_rand, 60, 38054u) == 0)
            proj->local_ai[1] += 60.0f;
        if (proj->local_ai[1] > 660.0f) {
            proj->local_ai[1] = 0.0f;
            rc = fishing_check(sim, proj, player);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->ai[1] < 0.0f) {
        if (proj->velocity.y == 0.0f
            || (proj->honey_wet
                && fabsf(proj->velocity.y) <= 0.01f)) {
            proj->velocity.y = (float)tr_rng_next_range(&sim->main_rand, 100,
                                                        500, 38064u)
                * 0.015f;
            proj->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -100,
                                                        101, 38065u)
                * 0.015f;
            proj->wet = 0;
            proj->lava_wet = 0;
            proj->honey_wet = 0;
        }
        proj->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 1, 5, 38071u);
        if (proj->ai[1] >= 0.0f) {
            proj->ai[1] = 0.0f;
            proj->local_ai[1] = 0.0f;
            proj->net_update = 1;
        }
    }
    return TR_TICK_OK;
}
